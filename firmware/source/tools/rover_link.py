#!/usr/bin/env python3
"""
Talk to the rover ESP32 (firmware 2.6, UDP protocol v2 and v3). Standard library only,
except the gamepad command, which needs python3-evdev (sudo apt install python3-evdev).

  python3 rover_link.py monitor              # telemetry only, never drives
  python3 rover_link.py drive 0.2 0.2 -s 2   # both sides 20 % forward for 2 s
  python3 rover_link.py teleop               # keyboard driving in the terminal
  python3 rover_link.py gamepad              # any Linux gamepad (DualSense, DualShock 4, Xbox ...)
  python3 rover_link.py aux LiDAR on         # switch an aux output by its name (or channel number)
  python3 rover_link.py gnss                 # GNSS position from the rover
  python3 rover_link.py agent                # Pi shutdown agent, run as a service

Options: --ip (or ROVER_IP), --port, --secret (UDP secret, when the rover requires signed
commands), --key (API key, only used to read aux channel names over HTTP), --v2 (old firmware).

The ESP32 obeys the Pi only in Pi mode (panel switch or web UI), and by default only while the
RC transmitter is on and its arm switch is on. Test with the wheels off the ground first.

Import RoverLink from your own code or a ROS 2 node to reuse it.
"""
import argparse
import hashlib
import hmac
import json
import os
import socket
import struct
import subprocess
import sys
import time
import urllib.request

MAGIC = 0x5652
MSG_CMD, MSG_TELEM, MSG_PING = 1, 2, 3
CMD_ENABLE, CMD_SHUTDOWN_ACK = 0x01, 0x04
TF_ARMED, TF_SHUTDOWN_REQ, TF_STANDALONE = 0x01, 0x02, 0x04

CMD_FMT = "<HBBHhhBBHH"                         # v2: + crc = 18 bytes; v3: + tag[8] + crc = 26
PING_FMT = "<HBBHBB"                            # v2: + crc = 10 bytes; v3: + tag[8] + crc = 18
TELEM_FMT = "<HBBHBBBBIHhB4bBhh3h3h4h4i4hHIIH"  # first 84 bytes of telemetry
TELEM_V3_FMT = "<iihHHBBHBB"                    # GNSS and gamepad tail of v3 telemetry
TELEM_SIZE = struct.calcsize(TELEM_FMT) + 2                                   # 86
TELEM_V3_SIZE = struct.calcsize(TELEM_FMT) + struct.calcsize(TELEM_V3_FMT) + 2  # 106

STATES = ["DISARMED", "RC", "PI", "WEB", "FAILSAFE", "LOWBAT", "ESTOP", "TILT", "SHUTDOWN", "PAD"]
MODES = ["Standalone", "RC", "Pi"]
SOURCES = ["none", "RC", "Pi", "web", "pad"]
FAULTS = [
    "RC lost", "Pi lost", "Web joystick lost", "Battery low", "Battery cutoff", "Re-arm needed",
    "No battery", "Ethernet down", "E-stop", "Tilt", "Stall FL", "Stall RL", "Stall FR", "Stall RR",
    "Slip left", "Slip right", "Temp warning", "Temp limit", "Temp cutoff", "Bumper", "IMU missing",
    "Current monitor missing", "Panel missing", "ADS1115 missing", "Battery cold", "Shutting down",
    "Current limit", "J10 setting mismatch", "Outside geofence", "No GNSS fix", "Log card", "Gamepad lost",
]
DEFAULT_AUX = ["Motor contactor", "Raspberry Pi", "LiDAR", "Light bar", "Aux 1", "Aux 2"]
LIGHT_CH = 3


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def parse_telemetry(data: bytes, aux_names=DEFAULT_AUX):
    if len(data) not in (TELEM_SIZE, TELEM_V3_SIZE):
        return None
    body, (crc,) = data[:-2], struct.unpack("<H", data[-2:])
    if crc16_ccitt(body) != crc:
        return None
    n = struct.calcsize(TELEM_FMT)
    f = struct.unpack(TELEM_FMT, body[:n])
    if f[0] != MAGIC or f[1] not in (2, 3) or f[2] != MSG_TELEM:
        return None
    (_, version, _, seq, state, mode, src, flags, faults, vbat, cur, soc) = f[:12]
    temps = f[12:16]
    roll, pitch = f[17], f[18]
    accel, gyro = f[19:22], f[22:25]
    out, ticks, pps = f[25:29], f[29:33], f[33:37]
    aux, uptime, powered, last_seq = f[37:41]
    t = {
        "version": version,
        "seq": seq,
        "state": STATES[state] if state < len(STATES) else str(state),
        "mode": MODES[mode] if mode < len(MODES) else str(mode),
        "source": SOURCES[src] if src < len(SOURCES) else str(src),
        "armed": bool(flags & TF_ARMED),
        "shutdown_requested": bool(flags & TF_SHUTDOWN_REQ),
        "faults": [FAULTS[b] for b in range(len(FAULTS)) if faults & (1 << b)],
        "vbat": vbat / 1000.0,
        "current": cur / 100.0,
        "soc": None if soc == 255 else soc,
        "temps": [None if x == -128 else x for x in temps],
        "roll": roll / 100.0,
        "pitch": pitch / 100.0,
        "accel_g": [a / 1000.0 for a in accel],
        "gyro_dps": [x / 10.0 for x in gyro],
        "out": [o / 1000.0 for o in out],
        "ticks": list(ticks),
        "pps": list(pps),
        "aux": {aux_names[i]: bool(aux & (1 << i)) for i in range(6)},
        "uptime_s": uptime / 1000.0,
        "work_time_s": powered,
        "last_cmd_seq": last_seq,
    }
    if len(data) == TELEM_V3_SIZE:
        lat, lon, alt, spd, crs, fix, sats, hdop, gfl, pad = struct.unpack(TELEM_V3_FMT, body[n:])
        t["gnss"] = {"fix": fix, "lat": lat / 1e7, "lon": lon / 1e7, "alt_m": alt / 10.0, "speed_mps": spd / 100.0,
                     "course_deg": crs / 100.0, "sats": sats, "hdop": hdop / 100.0, "fence_set": bool(gfl & 1),
                     "outside_fence": bool(gfl & 2), "receiving": bool(gfl & 4)}
        t["gamepad"] = {"connected": bool(pad & 1), "deadman": bool(pad & 2), "slow": bool(pad & 4)}
    return t


def fetch_aux(ip, key=None, http_port=80):
    """Aux channel list from the rover's web API: [{"ch", "name", "pi", ...}, ...]."""
    req = urllib.request.Request(f"http://{ip}:{http_port}/api/aux")
    if key:
        req.add_header("X-Api-Key", key)
    try:
        with urllib.request.urlopen(req, timeout=2) as r:
            return json.load(r)
    except Exception:
        return None


class RoverLink:
    def __init__(self, ip="192.168.50.10", port=9000, secret=None, version=3):
        self.addr = (ip, port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("", 0))
        self.sock.setblocking(False)
        self.seq = 0
        self.telemetry = None
        self.version = version
        self.secret = bytes.fromhex(secret) if secret else None
        self.aux_names = list(DEFAULT_AUX)

    def _next(self):
        self.seq = (self.seq + 1) & 0xFFFF
        return self.seq

    def _seal(self, body: bytes) -> bytes:
        if self.version >= 3:
            tag = hmac.new(self.secret, body, hashlib.sha256).digest()[:8] if self.secret else bytes(8)
            body += tag
        return body + struct.pack("<H", crc16_ccitt(body))

    def send(self, left, right, enable=True, aux=None, shutdown_ack=False):
        """left/right in -1..1, positive = forward. aux: {channel number: True/False}."""
        l = int(max(-1.0, min(1.0, left)) * 1000)
        r = int(max(-1.0, min(1.0, right)) * 1000)
        flags = (CMD_ENABLE if enable else 0) | (CMD_SHUTDOWN_ACK if shutdown_ack else 0)
        mask = value = 0
        for ch, on in (aux or {}).items():
            if ch in (0, 1):
                raise ValueError("the Pi may not switch the motor contactor or itself")
            mask |= 1 << ch
            value |= (1 << ch) if on else 0
        body = struct.pack(CMD_FMT, MAGIC, self.version, MSG_CMD, self._next(), l, r, flags, 0, mask, value)
        self.sock.sendto(self._seal(body), self.addr)

    def ping(self, shutdown_ack=False):
        """Subscribe to telemetry without driving."""
        body = struct.pack(PING_FMT, MAGIC, self.version, MSG_PING, self._next(),
                           CMD_SHUTDOWN_ACK if shutdown_ack else 0, 0)
        self.sock.sendto(self._seal(body), self.addr)

    def poll(self):
        """Read everything waiting; returns the newest telemetry dict (or the last one)."""
        while True:
            try:
                data, _ = self.sock.recvfrom(512)
            except BlockingIOError:
                break
            t = parse_telemetry(data, self.aux_names)
            if t:
                self.telemetry = t
        return self.telemetry


def describe(t):
    if not t:
        return "no telemetry yet (check cable, IP, secret and that the ESP32 is running)"
    soc = "?" if t["soc"] is None else f"{t['soc']}%"
    faults = ", ".join(t["faults"]) or "none"
    return (f"{t['state']:<8} {t['mode']:<10} src {t['source']:<4} {t['vbat']:5.2f} V {t['current']:+6.2f} A "
            f"{soc:>4}  out {' '.join(f'{o:+.2f}' for o in t['out'])}  pps {t['pps']}  "
            f"tilt {t['roll']:+.1f}/{t['pitch']:+.1f}  faults: {faults}")


def stop(link, n=10):
    for _ in range(n):
        link.send(0, 0, enable=False)
        time.sleep(0.05)


def cmd_monitor(link, args):
    last = 0.0
    while True:
        link.ping()
        for _ in range(10):
            t = link.poll()
            if time.time() - last > 0.5:
                print(describe(t))
                last = time.time()
            time.sleep(0.05)


def cmd_drive(link, args):
    print("Toggle the enable: off, then on.")
    for _ in range(4):
        link.send(0, 0, enable=False)
        time.sleep(0.05)
    end = time.time() + args.seconds
    while time.time() < end:
        link.send(args.left, args.right, enable=True)
        link.poll()
        time.sleep(0.05)
    stop(link, 20)
    print(describe(link.poll()))


def resolve_aux(link, name):
    if name.isdigit():
        return int(name)
    for i, n in enumerate(link.aux_names):
        if n.lower() == name.lower():
            return i
    short = {"lidar": 2, "light": 3, "aux1": 4, "aux2": 5}
    if name.lower() in short:
        return short[name.lower()]
    raise SystemExit(f"no aux channel called {name!r}; channels: {', '.join(link.aux_names)}")


def cmd_aux(link, args):
    on = args.state == "on"
    ch = resolve_aux(link, args.channel)
    for _ in range(5):
        link.send(0, 0, enable=False, aux={ch: on})
        time.sleep(0.05)
    time.sleep(0.3)
    t = link.poll()
    print(describe(t))
    if t:
        print("aux:", t["aux"])
        if t["aux"].get(link.aux_names[ch]) != on:
            print(f"{link.aux_names[ch]} didn't change: is 'Pi may switch' ticked for it on the Power tab?")


def cmd_gnss(link, args):
    while True:
        link.ping()
        time.sleep(0.5)
        t = link.poll()
        if not t:
            print("no telemetry yet")
        elif "gnss" not in t:
            print("this firmware sends no GNSS data (protocol v2)")
        else:
            g = t["gnss"]
            if not g["receiving"]:
                print("no data from the GNSS module (J10 set to GNSS? wired?)")
            elif not g["fix"]:
                print(f"no fix, {g['sats']} satellites")
            else:
                print(f"fix {g['fix']}  {g['lat']:.7f} {g['lon']:.7f}  alt {g['alt_m']:.1f} m  "
                      f"{g['speed_mps']:.2f} m/s  course {g['course_deg']:.0f}  sats {g['sats']}  hdop {g['hdop']:.2f}"
                      f"{'  OUTSIDE fence' if g['outside_fence'] else ''}")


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
            link.send(left, right, enable=enable, aux={LIGHT_CH: light})
            t = link.poll()
            scr.erase()
            scr.addstr(0, 0, "e enable  w/s throttle  a/d steer  space stop  l light  q quit")
            scr.addstr(2, 0, f"enable {'ON ' if enable else 'off'}  throttle {throttle:+.1f}  steer {steer:+.1f}"
                             f"  -> left {left:+.2f} right {right:+.2f}  cap {args.max:.0%}")
            scr.addstr(4, 0, describe(t)[: curses.COLS - 1])
            scr.refresh()
            time.sleep(0.05)

    try:
        curses.wrapper(run)
    finally:
        stop(link)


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

    state = {"ly": 0.0, "rx": 0.0, "rt": 0.0, "lb": False, "a_since": None, "enable": False, "slow": False, "light": False}
    rt_code = E.ABS_RZ if E.ABS_RZ in caps else (E.ABS_GAS if E.ABS_GAS in caps else None)
    import select
    last_send = 0.0
    last_event = time.time()
    try:
        while True:
            r, _, _ = select.select([dev.fd], [], [], 0.02)
            if r:
                for ev in dev.read():
                    last_event = time.time()
                    if ev.type == E.EV_ABS:
                        if ev.code == E.ABS_Y:
                            state["ly"] = -norm(ev.code, ev.value)
                        elif ev.code == E.ABS_RX:
                            state["rx"] = norm(ev.code, ev.value)
                        elif ev.code == rt_code:
                            state["rt"] = norm(ev.code, ev.value, centered=False)
                    elif ev.type == E.EV_KEY:
                        down = ev.value != 0
                        if ev.code == E.BTN_TL:
                            state["lb"] = down
                        elif ev.code == E.BTN_SOUTH:
                            state["a_since"] = time.time() if down else None
                        elif ev.code == E.BTN_EAST and down:
                            state["enable"] = False
                        elif ev.code in (E.BTN_NORTH, E.BTN_WEST) and down:
                            # PlayStation pads report Triangle and Square swapped versus Xbox on some kernels
                            if (ev.code == E.BTN_NORTH) != args.swap_xy:
                                state["slow"] = not state["slow"]
                            else:
                                state["light"] = not state["light"]
            if state["a_since"] and time.time() - state["a_since"] > 1.0 and not state["enable"]:
                state["enable"] = True
                state["a_since"] = None
                # the rover arms on an enable flag going from off to on
                for _ in range(3):
                    link.send(0, 0, enable=False)
                    time.sleep(0.03)
            now = time.time()
            if now - last_send >= 0.04:
                last_send = now
                lim = args.slow if state["slow"] else args.max + state["rt"] * (1 - args.max)
                if state["lb"] and state["enable"]:
                    th = state["ly"] if abs(state["ly"]) > 0.06 else 0.0
                    st = state["rx"] if abs(state["rx"]) > 0.06 else 0.0
                    left, right = th + st, th - st
                    m = max(1.0, abs(left), abs(right))
                    left, right = left / m * lim, right / m * lim
                else:
                    left = right = 0.0
                link.send(left, right, enable=state["enable"], aux={LIGHT_CH: state["light"]})
                t = link.poll()
                sys.stdout.write("\r" + ("ENABLED " if state["enable"] else "off     ") +
                                 ("LB " if state["lb"] else "   ") + f"L{left:+.2f} R{right:+.2f}  " + describe(t)[:90])
                sys.stdout.flush()
    except OSError:
        print("\ngamepad disconnected, stopping")
    finally:
        stop(link)


def cmd_agent(link, args):
    """Keeps a telemetry subscription and powers the Pi off when the rover shuts down."""
    print("Shutdown agent running")
    while True:
        link.ping()
        t = link.poll()
        if t and t["shutdown_requested"]:
            print("Rover is shutting down, acknowledging and powering off")
            for _ in range(10):
                link.ping(shutdown_ack=True)
                time.sleep(0.1)
            subprocess.run(args.command.split(), check=False)
            return
        time.sleep(1.0)


def main():
    p = argparse.ArgumentParser(description="Rover ESP32 UDP link, protocol v2/v3")
    p.add_argument("--ip", default=os.environ.get("ROVER_IP", "192.168.50.10"))
    p.add_argument("--port", type=int, default=9000)
    p.add_argument("--secret", default=os.environ.get("ROVER_UDP_SECRET"), help="UDP secret (hex) for signed commands")
    p.add_argument("--key", default=os.environ.get("ROVER_API_KEY"), help="API key, to read aux names over HTTP")
    p.add_argument("--v2", action="store_true", help="speak protocol v2 (firmware before 2.6)")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("monitor", help="print telemetry, never drives")
    d = sub.add_parser("drive", help="drive both sides for a few seconds")
    d.add_argument("left", type=float)
    d.add_argument("right", type=float)
    d.add_argument("-s", "--seconds", type=float, default=2.0)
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
    sub.add_parser("gnss", help="print the GNSS position")
    ag = sub.add_parser("agent", help="power the Pi off when the rover shuts down")
    ag.add_argument("--command", default="sudo systemctl poweroff")
    args = p.parse_args()

    link = RoverLink(args.ip, args.port, secret=args.secret, version=2 if args.v2 else 3)
    aux = fetch_aux(args.ip, args.key)
    if aux:
        link.aux_names = [a["name"] for a in aux]
    handlers = {"monitor": cmd_monitor, "drive": cmd_drive, "teleop": cmd_teleop, "gamepad": cmd_gamepad,
                "aux": cmd_aux, "gnss": cmd_gnss, "agent": cmd_agent}
    try:
        handlers[args.cmd](link, args)
    except KeyboardInterrupt:
        if args.cmd in ("drive", "teleop", "gamepad"):
            stop(link)
        sys.exit(0)


if __name__ == "__main__":
    main()
