#!/usr/bin/env python3
"""
Talk to the rover ESP32 over UDP, protocol version 4 (firmware 2.12 and later).
Standard library only, except the gamepad command (python3-evdev).
The reference client for docs/PROTOCOL.md; import RoverLink from a ROS 2 node.

  python3 rover_link.py monitor              # status, never drives
  python3 rover_link.py json                 # every telemetry packet as one JSON line
  python3 rover_link.py config               # configuration the ESP32 sends
  python3 rover_link.py events               # event log lines as they happen
  python3 rover_link.py why                  # why the Pi can't drive right now
  python3 rover_link.py drive 0.3 0.3 -s 2   # both sides 0.3 m/s for 2 s (--norm: -1..1 instead)
  python3 rover_link.py teleop               # keyboard driving in the terminal
  python3 rover_link.py gamepad              # any Linux gamepad (DualSense, DualShock 4, Xbox ...)
  python3 rover_link.py aux LiDAR on         # switch an aux output by name (or channel number)
  python3 rover_link.py action beep          # shutdown, restart, beep, reset-odom, set-home, clear-home
  python3 rover_link.py gnss                 # GNSS position
  python3 rover_link.py agent                # Pi shutdown agent, run as a service

Options: --ip (or ROVER_IP), --port, --secret (UDP secret in hex, or ROVER_UDP_SECRET; needed when
the rover requires signed commands).

The ESP32 obeys the Pi only in Pi mode (panel switch or web UI), and by default only while the
RC transmitter is on and its arm switch is on. Test with the wheels off the ground first.
"""
import argparse
import collections
import json
import math
import os
import random
import select
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rover_proto as P  # noqa: E402


class RoverLink:
    """One client session with the ESP32.

    send_cmd() at 20-50 Hz while in charge of driving (also when standing still),
    send_ping() about once a second always, poll() often (it reads everything waiting).
    The newest telemetry is in .telem, the configuration in .config, events in .events.
    """

    def __init__(self, ip="192.168.50.10", port=9000, secret=None, bind=("", 0)):
        self.addr = (ip, port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(bind)
        self.sock.setblocking(False)
        self.secret = bytes.fromhex(secret) if isinstance(secret, str) and secret else secret or None
        self.session = random.randint(1, 0xFFFFFFFF)   # new id for every process start
        self.seq = 0
        self.boot_id = 0           # ESP32 boot id, learned from its packets (header.session)
        self.telem = None          # newest TELEM payload (SimpleNamespace)
        self.telem_header = None
        self.telem_rx = 0.0        # local time.monotonic() when it arrived
        self.config = None
        self.events = collections.deque(maxlen=200)
        self.acks = {}             # action_id -> result
        self.last_nack = None      # (time, payload)
        self.dropped = collections.Counter()
        self.telem_count = 0
        self.telem_lost = 0        # gaps in telem_index
        self.reboots = 0           # ESP32 restarts seen (ticks and odometry start again from 0)
        self.offset_us = None      # ESP32 clock - local monotonic clock, µs (best estimate)
        self.rtt_us = None
        self._action_id = random.randint(1, 1 << 30)
        self._prev_index = None
        self._best_rtt = None

    # ---------------------------------------------------------------- sending
    @staticmethod
    def now_us():
        return int(time.monotonic() * 1e6)

    def _send(self, msg_type, payload):
        self.seq = (self.seq + 1) & 0xFFFF
        pkt = P.seal(msg_type, payload, self.seq, self.session, self.boot_id, self.now_us(), self.secret)
        self.sock.sendto(pkt, self.addr)

    def send_cmd(self, left=0.0, right=0.0, mode=P.DRIVE_VELOCITY, enable=False, brake=False, shutdown_ack=False,
                 aux=None, exp=None):
        """left/right: m/s (mode DRIVE_VELOCITY) or -1..1 (DRIVE_NORMALIZED), forward positive.
        enable must go False -> True to arm. aux: {channel: bool}, exp: {pin: bool}."""
        flags = (P.CMD_ENABLE if enable else 0) | (P.CMD_BRAKE if brake else 0) | (P.CMD_SHUTDOWN_ACK if shutdown_ack else 0)
        am = av = em = ev = 0
        for ch, on in (aux or {}).items():
            am |= 1 << ch
            av |= (1 << ch) if on else 0
        for pin, on in (exp or {}).items():
            em |= 1 << pin
            ev |= (1 << pin) if on else 0
        self._send(P.MSG_CMD, P.L_CMD.encode(flags=flags, drive_mode=mode, aux_mask=am, aux_value=av, exp_mask=em,
                                             exp_value=ev, left=float(left), right=float(right)))

    def send_ping(self, shutdown_ack=False, want_config=False, send_time=True):
        flags = (P.PING_SHUTDOWN_ACK if shutdown_ack else 0) | (P.PING_WANT_CONFIG if want_config else 0)
        unix_s = int(time.time()) if send_time and time.time() > 1.7e9 else 0
        self._send(P.MSG_PING, P.L_PING.encode(flags=flags, unix_s=unix_s))

    def send_action(self, action, arg=0.0):
        self._action_id = (self._action_id + 1) & 0xFFFFFFFF
        aid = self._action_id
        self._send(P.MSG_ACTION, P.L_ACTION.encode(action=action, action_id=aid, arg=arg))
        return aid

    def action(self, action, timeout=1.0, tries=3):
        """Sends an action and waits for its ACK. Returns the result code (P.ACK_*) or None.
        A repeat with the same id is answered again by the ESP32, never done twice."""
        if not self.boot_id:
            self.wait_telemetry(2.0)
        self._action_id = (self._action_id + 1) & 0xFFFFFFFF
        aid = self._action_id
        for _ in range(tries):
            self._send(P.MSG_ACTION, P.L_ACTION.encode(action=action, action_id=aid, arg=0.0))
            end = time.monotonic() + timeout / tries
            while time.monotonic() < end:
                self.poll(0.02)
                if aid in self.acks:
                    return self.acks.pop(aid)
        return None

    # -------------------------------------------------------------- receiving
    def poll(self, timeout=0.0):
        """Reads every packet waiting (waits up to timeout for the first). Returns the list of
        (type, header, payload) handled."""
        got = []
        r, _, _ = select.select([self.sock], [], [], max(0.0, timeout))
        if not r:
            return got
        while True:
            try:
                data, _ = self.sock.recvfrom(2048)
            except (BlockingIOError, InterruptedError):
                break
            m = self._handle(data)
            if m:
                got.append(m)
        return got

    def _handle(self, data):
        rx = time.monotonic()
        verify = bool(self.secret) and bool(self.config and self.config.signing)
        try:
            h, p = P.unseal(data, self.secret, verify_tag=verify)
        except P.BadPacket as e:
            self.dropped[str(e)] += 1
            return None
        if h.type < 0x10:
            self.dropped["not for a client"] += 1
            return None
        if h.session != self.boot_id:
            if self.boot_id:
                self.reboots += 1
                self.config = None
                self._prev_index = None
            self.boot_id = h.session
        if h.type == P.MSG_TELEM:
            if self._prev_index is not None and p.telem_index > self._prev_index + 1:
                self.telem_lost += p.telem_index - self._prev_index - 1
            self._prev_index = p.telem_index
            self.telem, self.telem_header, self.telem_rx = p, h, rx
            self.telem_count += 1
            self._clock(h, p, rx)
        elif h.type == P.MSG_CONFIG:
            self.config = p
        elif h.type == P.MSG_EVENT:
            self.events.append(p)
        elif h.type == P.MSG_ACK:
            self.acks[p.action_id] = p.result
        elif h.type == P.MSG_NACK:
            self.last_nack = (rx, p)
        return h.type, h, p

    def _clock(self, h, p, rx):
        """NTP-style estimate from the echo of our last packet: offset = ESP32 clock - our clock."""
        if not p.echo_time_us:
            return
        t1, t2, t3, t4 = p.echo_time_us, p.echo_rx_us, h.time_us, int(rx * 1e6)
        if t1 > t4 or t3 < t2:
            return
        rtt = (t4 - t1) - (t3 - t2)
        off = ((t2 - t1) + (t3 - t4)) // 2
        # keep the estimate from the fastest round trip of the recent ones
        if self._best_rtt is None or rtt <= self._best_rtt * 1.5 or self.offset_us is None:
            self.offset_us = off if self.offset_us is None else int(0.9 * self.offset_us + 0.1 * off)
            self._best_rtt = rtt if self._best_rtt is None else min(rtt, int(self._best_rtt * 1.01) + 10)
        self.rtt_us = rtt

    def esp_to_local(self, esp_us):
        """ESP32 time (µs since its boot) -> local time.monotonic() seconds; None until synchronized."""
        if self.offset_us is None:
            return None
        return (esp_us - self.offset_us) / 1e6

    def sample_time(self, age_us):
        """Local time.monotonic() of a telemetry sample, from its age field (imu_age_us, wheel_age_us ...)."""
        if self.telem_header is None or age_us == P.U32_NONE:
            return None
        local = self.esp_to_local(self.telem_header.time_us - age_us)
        return local if local is not None else self.telem_rx - age_us / 1e6

    def wait_telemetry(self, timeout=3.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self.send_ping(want_config=self.config is None)
            self.poll(0.2)
            if self.telem is not None and self.config is not None:
                return True
        return self.telem is not None

    # ---------------------------------------------------------------- helpers
    def telem_age(self):
        return None if self.telem is None else time.monotonic() - self.telem_rx

    def aux_names(self):
        return list(self.config.aux_name) if self.config else list(P.AUX_DEFAULT)


# ===================================================================== text ==
def fmt(x, spec="+.2f", none="-"):
    return format(x, spec) if P.finite(x) else none


def describe(link):
    t = link.telem
    if t is None:
        return "no telemetry yet (cable, IP, UDP secret? is the ESP32 running?)"
    soc = "?" if not P.finite(t.soc) else f"{t.soc * 100:.0f}%"
    faults = ", ".join(P.bits(t.faults, P.FAULTS)) or "none"
    return (f"{P.name_of(t.state, P.STATES):<8} {P.name_of(t.mode, P.MODES):<10} src {P.name_of(t.src, P.SOURCES):<4} "
            f"{fmt(t.vbat, '5.2f')} V {fmt(t.current, '+6.2f')} A {soc:>4}  "
            f"v {fmt(t.odom_v)} m/s w {fmt(t.odom_w)} rad/s  odom {fmt(t.odom_x)} {fmt(t.odom_y)} "
            f"{fmt(math.degrees(t.odom_yaw), '+.0f')}°  tilt {fmt(math.degrees(t.roll), '+.1f')}/"
            f"{fmt(math.degrees(t.pitch), '+.1f')}  faults: {faults}")


def why(link):
    t = link.telem
    if t is None:
        return ["no telemetry"]
    lines = []
    inh = P.bits(t.inhibit, P.INHIBIT_NAMES)
    lines.append("Pi can drive: " + ("yes" if not inh else "no: " + ", ".join(inh)))
    lim = P.bits(t.limits, P.LIMIT_NAMES)
    if lim:
        lines.append("limited by: " + ", ".join(lim))
    lines.append(f"state {P.name_of(t.state, P.STATES)}, mode {P.name_of(t.mode, P.MODES)}, "
                 f"drive source {P.name_of(t.src, P.SOURCES)}, flags {', '.join(P.bits(t.flags, P.TF_NAMES)) or '-'}")
    lines.append("inputs: " + (", ".join(P.bits(t.inputs, P.INPUT_NAMES)) or "-"))
    if link.last_nack and time.monotonic() - link.last_nack[0] < 5:
        n = link.last_nack[1]
        lines.append(f"our packets are being REJECTED: {P.name_of(n.reason, P.REJECT_NAMES)}")
    return lines


def ns_dict(ns):
    return {k: (None if isinstance(v, float) and math.isnan(v) else v) for k, v in vars(ns).items()}


# ================================================================= commands ==
def keep_alive(link, period=1.0, _last=[0.0]):
    if time.monotonic() - _last[0] >= period:
        _last[0] = time.monotonic()
        link.send_ping(want_config=link.config is None)


def stop(link, n=10, mode=P.DRIVE_VELOCITY):
    for _ in range(n):
        link.send_cmd(0, 0, mode=mode, enable=False)
        time.sleep(0.02)


def cmd_monitor(link, args):
    last = 0.0
    while True:
        keep_alive(link)
        link.poll(0.05)
        if time.monotonic() - last > 0.5:
            last = time.monotonic()
            print(describe(link))


def cmd_json(link, args):
    while True:
        keep_alive(link)
        for typ, h, p in link.poll(0.1):
            if typ == P.MSG_TELEM or args.all:
                d = ns_dict(p)
                d["_type"] = P.MSG_NAMES.get(typ, typ)
                d["_esp_time_us"] = h.time_us
                print(json.dumps(d), flush=True)


def cmd_config(link, args):
    if not link.wait_telemetry(3.0) or not link.config:
        raise SystemExit("no configuration received")
    for k, v in ns_dict(link.config).items():
        print(f"{k:16} {v}")


def cmd_events(link, args):
    while True:
        keep_alive(link)
        for typ, h, p in link.poll(0.1):
            if typ == P.MSG_EVENT:
                print(f"#{p.event_seq} {p.uptime_ms / 1000:9.1f} s  [{p.type}] {p.text}", flush=True)


def cmd_why(link, args):
    link.wait_telemetry(2.0)
    print("\n".join(why(link)))


def arm(link, mode):
    """The rover arms when enable goes from off to on."""
    for _ in range(5):
        link.send_cmd(0, 0, mode=mode, enable=False)
        link.poll(0.02)


def cmd_drive(link, args):
    mode = P.DRIVE_NORMALIZED if args.norm else P.DRIVE_VELOCITY
    link.wait_telemetry(2.0)
    arm(link, mode)
    end = time.monotonic() + args.seconds
    while time.monotonic() < end:
        link.send_cmd(args.left, args.right, mode=mode, enable=True)
        keep_alive(link)
        link.poll(0.02)
    for _ in range(int(1.0 / 0.02)):          # ramp down with the brakes allowed, still enabled
        link.send_cmd(0, 0, mode=mode, enable=True)
        link.poll(0.02)
    stop(link, 10, mode)
    print(describe(link))
    print("\n".join(why(link)))


def resolve_aux(link, name):
    if name.isdigit():
        return int(name)
    names = link.aux_names()
    for i, n in enumerate(names):
        if n.lower() == name.lower():
            return i
    short = {"lidar": 2, "light": 3, "aux1": 4, "aux2": 5}
    if name.lower() in short:
        return short[name.lower()]
    raise SystemExit(f"no aux channel called {name!r}; channels: {', '.join(names)}")


def cmd_aux(link, args):
    link.wait_telemetry(2.0)
    on = args.state == "on"
    ch = resolve_aux(link, args.channel)
    if link.config and not (link.config.aux_pi_mask & (1 << ch)):
        print(f"warning: the Pi may not switch {link.aux_names()[ch]} (Power tab, 'Pi may switch')")
    for _ in range(5):
        link.send_cmd(0, 0, enable=False, aux={ch: on})
        link.poll(0.05)
    time.sleep(0.2)
    link.poll(0.1)
    t = link.telem
    state = bool(t.aux_state & (1 << ch)) if t else None
    print(f"{link.aux_names()[ch]}: {'on' if state else 'off'}")


def cmd_action(link, args):
    code = P.ACTIONS[args.name]
    res = link.action(code)
    print(args.name + ": " + ("no answer" if res is None else P.name_of(res, P.ACK_NAMES)))
    if res is None and link.last_nack:
        print("rejected:", P.name_of(link.last_nack[1].reason, P.REJECT_NAMES))


def cmd_gnss(link, args):
    while True:
        keep_alive(link)
        link.poll(0.5)
        t = link.telem
        if not t:
            print("no telemetry yet")
            continue
        fl = P.bits(t.gnss_flags, P.GNSS_FLAG_NAMES)
        if "enabled" not in fl:
            print("GNSS not enabled (Settings > Power > J10 = GNSS module, then restart)")
        elif "data" not in fl:
            print("no data from the GNSS module (wiring? baud?)")
        elif not t.fix:
            print(f"no fix, {t.sats} satellites")
        else:
            print(f"fix {t.fix}  {t.lat:.7f} {t.lon:.7f}  alt {t.alt_msl:.1f} m (+{fmt(t.geoid_sep, '.1f')} geoid)  "
                  f"{t.gnss_speed:.2f} m/s  course {math.degrees(t.gnss_course):.0f}°  sats {t.sats}  hdop {t.hdop:.2f}"
                  f"  age {t.fix_age_ms} ms{'  OUTSIDE fence' if 'outside' in fl else ''}")


def cmd_teleop(link, args):
    import curses

    def run(scr):
        scr.nodelay(True)
        curses.curs_set(0)
        throttle = steer = 0.0
        enable = False
        light = False
        while True:
            for _ in range(10):
                k = scr.getch()
                if k == -1:
                    break
                if k in (ord("q"), 27):
                    return
                if k in (ord("w"), curses.KEY_UP):
                    throttle = min(1.0, throttle + 0.1)
                elif k in (ord("s"), curses.KEY_DOWN):
                    throttle = max(-1.0, throttle - 0.1)
                elif k in (ord("a"), curses.KEY_LEFT):
                    steer = max(-1.0, steer - 0.1)
                elif k in (ord("d"), curses.KEY_RIGHT):
                    steer = min(1.0, steer + 0.1)
                elif k == ord(" "):
                    throttle = steer = 0.0
                elif k == ord("e"):
                    enable = not enable
                    throttle = steer = 0.0
                elif k == ord("l"):
                    light = not light
            left, right = throttle + steer, throttle - steer
            m = max(1.0, abs(left), abs(right))
            left, right = left / m * args.max, right / m * args.max
            link.send_cmd(left, right, mode=P.DRIVE_NORMALIZED, enable=enable, aux={3: light})
            keep_alive(link)
            link.poll(0.0)
            scr.erase()
            scr.addstr(0, 0, "e enable  w/s throttle  a/d steer  space stop  l light  q quit")
            scr.addstr(2, 0, f"enable {'ON ' if enable else 'off'}  throttle {throttle:+.1f}  steer {steer:+.1f}"
                             f"  -> left {left:+.2f} right {right:+.2f}  cap {args.max:.0%}")
            scr.addstr(4, 0, describe(link)[: curses.COLS - 1])
            for i, line in enumerate(why(link)[:4]):
                scr.addstr(6 + i, 0, line[: curses.COLS - 1])
            scr.refresh()
            time.sleep(0.04)

    try:
        curses.wrapper(run)
    finally:
        stop(link, mode=P.DRIVE_NORMALIZED)


def cmd_gamepad(link, args):
    """Any gamepad Linux knows (PlayStation over Bluetooth, Xbox, Switch Pro), driving through the Pi.
    Same controls as the Xbox pad on the ESP32: left stick throttle, right stick steering, hold L1/LB
    to drive, hold Cross/A 1 s to enable, Circle/B disables, Square/X light bar, Triangle/Y slow mode,
    R2/RT boost."""
    try:
        import evdev
        from evdev import ecodes as E
    except ImportError:
        raise SystemExit("needs python3-evdev: sudo apt install python3-evdev")
    import select
    devs = [evdev.InputDevice(p) for p in evdev.list_devices()]
    pads = [d for d in devs if E.EV_ABS in d.capabilities() and E.BTN_SOUTH in d.capabilities().get(E.EV_KEY, [])]
    if args.device:
        pads = [d for d in devs if d.path == args.device or args.device.lower() in d.name.lower()]
    if not pads:
        raise SystemExit("no gamepad found; pair it with bluetoothctl first, or give --device")
    dev = pads[0]
    print(f"Using {dev.name} ({dev.path}). Ctrl+C to quit.")
    caps = dict(dev.capabilities().get(E.EV_ABS, []))

    def norm(code, value, centered=True):
        info = caps.get(code)
        if not info:
            return 0.0
        lo, hi = info.min, info.max
        if centered:
            return max(-1.0, min(1.0, (value - (lo + hi) / 2) / ((hi - lo) / 2)))
        return max(0.0, min(1.0, (value - lo) / (hi - lo)))

    st = {"ly": 0.0, "rx": 0.0, "rt": 0.0, "lb": False, "a_since": None, "enable": False, "slow": False, "light": False}
    rt_code = E.ABS_RZ if E.ABS_RZ in caps else (E.ABS_GAS if E.ABS_GAS in caps else None)
    last_send = 0.0
    try:
        while True:
            r, _, _ = select.select([dev.fd], [], [], 0.02)
            if r:
                for ev in dev.read():
                    if ev.type == E.EV_ABS:
                        if ev.code == E.ABS_Y:
                            st["ly"] = -norm(ev.code, ev.value)
                        elif ev.code == E.ABS_RX:
                            st["rx"] = norm(ev.code, ev.value)
                        elif ev.code == rt_code:
                            st["rt"] = norm(ev.code, ev.value, centered=False)
                    elif ev.type == E.EV_KEY:
                        down = ev.value != 0
                        if ev.code == E.BTN_TL:
                            st["lb"] = down
                        elif ev.code == E.BTN_SOUTH:
                            st["a_since"] = time.time() if down else None
                        elif ev.code == E.BTN_EAST and down:
                            st["enable"] = False
                        elif ev.code in (E.BTN_NORTH, E.BTN_WEST) and down:
                            # PlayStation pads report Triangle and Square swapped versus Xbox on some kernels
                            if (ev.code == E.BTN_NORTH) != args.swap_xy:
                                st["slow"] = not st["slow"]
                            else:
                                st["light"] = not st["light"]
            if st["a_since"] and time.time() - st["a_since"] > 1.0 and not st["enable"]:
                st["enable"] = True
                st["a_since"] = None
                arm(link, P.DRIVE_NORMALIZED)
            now = time.time()
            if now - last_send >= 0.04:
                last_send = now
                lim = args.slow if st["slow"] else args.max + st["rt"] * (1 - args.max)
                if st["lb"] and st["enable"]:
                    th = st["ly"] if abs(st["ly"]) > 0.06 else 0.0
                    sr = st["rx"] if abs(st["rx"]) > 0.06 else 0.0
                    left, right = th + sr, th - sr
                    m = max(1.0, abs(left), abs(right))
                    left, right = left / m * lim, right / m * lim
                else:
                    left = right = 0.0
                link.send_cmd(left, right, mode=P.DRIVE_NORMALIZED, enable=st["enable"], aux={3: st["light"]})
                keep_alive(link)
                link.poll(0.0)
                sys.stdout.write("\r" + ("ENABLED " if st["enable"] else "off     ") + ("LB " if st["lb"] else "   ")
                                 + f"L{left:+.2f} R{right:+.2f}  " + describe(link)[:90])
                sys.stdout.flush()
    except OSError:
        print("\ngamepad disconnected, stopping")
    finally:
        stop(link, mode=P.DRIVE_NORMALIZED)


def cmd_agent(link, args):
    """Keeps a subscription and powers the Pi off when the rover shuts down."""
    print("Shutdown agent running")
    while True:
        keep_alive(link)
        link.poll(0.5)
        t = link.telem
        if t and (t.flags & P.TF_SHUTDOWN):
            print(f"Rover is shutting down ({t.shutdown_left_s} s left), acknowledging and powering off")
            for _ in range(10):
                link.send_ping(shutdown_ack=True)
                time.sleep(0.1)
            subprocess.run(args.command.split(), check=False)
            return


def main():
    p = argparse.ArgumentParser(description="Rover ESP32 UDP link, protocol v4")
    p.add_argument("--ip", default=os.environ.get("ROVER_IP", "192.168.50.10"))
    p.add_argument("--port", type=int, default=9000)
    p.add_argument("--secret", default=os.environ.get("ROVER_UDP_SECRET"), help="UDP secret (hex)")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("monitor", help="print status, never drives")
    j = sub.add_parser("json", help="telemetry as JSON lines")
    j.add_argument("--all", action="store_true", help="every message type, not only telemetry")
    sub.add_parser("config", help="print the configuration")
    sub.add_parser("events", help="print event log lines as they happen")
    sub.add_parser("why", help="why the Pi can't drive now")
    d = sub.add_parser("drive", help="drive both sides for a few seconds")
    d.add_argument("left", type=float)
    d.add_argument("right", type=float)
    d.add_argument("-s", "--seconds", type=float, default=2.0)
    d.add_argument("--norm", action="store_true", help="left/right are -1..1 of top speed, not m/s")
    t = sub.add_parser("teleop", help="keyboard driving")
    t.add_argument("--max", type=float, default=0.4, help="speed cap 0..1 (default 0.4)")
    gp = sub.add_parser("gamepad", help="drive with a gamepad paired to the Pi")
    gp.add_argument("--max", type=float, default=0.5, help="speed without boost 0..1 (default 0.5)")
    gp.add_argument("--slow", type=float, default=0.25, help="speed in slow mode (default 0.25)")
    gp.add_argument("--device", help="input device path or part of its name")
    gp.add_argument("--swap-xy", action="store_true", help="swap the slow-mode and light buttons")
    a = sub.add_parser("aux", help="switch an aux output by name or channel number")
    a.add_argument("channel")
    a.add_argument("state", choices=["on", "off"])
    ac = sub.add_parser("action", help="one-shot action")
    ac.add_argument("name", choices=sorted(P.ACTIONS))
    sub.add_parser("gnss", help="print the GNSS position")
    ag = sub.add_parser("agent", help="power the Pi off when the rover shuts down")
    ag.add_argument("--command", default="sudo systemctl poweroff")
    args = p.parse_args()

    link = RoverLink(args.ip, args.port, secret=args.secret)
    handlers = {"monitor": cmd_monitor, "json": cmd_json, "config": cmd_config, "events": cmd_events, "why": cmd_why,
                "drive": cmd_drive, "teleop": cmd_teleop, "gamepad": cmd_gamepad, "aux": cmd_aux,
                "action": cmd_action, "gnss": cmd_gnss, "agent": cmd_agent}
    try:
        handlers[args.cmd](link, args)
    except KeyboardInterrupt:
        if args.cmd in ("drive", "teleop", "gamepad"):
            stop(link)
        sys.exit(0)


if __name__ == "__main__":
    main()
