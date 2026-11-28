#!/usr/bin/env python3
"""
Talk to the rover ESP32 (firmware v2, protocol v2) over UDP. Standard library only.

  python3 rover_link.py monitor              # telemetry only, never drives
  python3 rover_link.py drive 0.2 0.2 -s 2   # both sides 20 % forward for 2 s
  python3 rover_link.py teleop               # keyboard driving in the terminal
  python3 rover_link.py aux lidar on         # switch an aux channel (lidar, light, aux1, aux2)
  python3 rover_link.py agent                # Pi shutdown agent, run as a service

The ESP32 obeys the Pi only in Pi mode (panel switch or web UI), and by default
only while the RC transmitter is on and its arm switch is on. Test with the
wheels off the ground first.

Import RoverLink from your own code or a ROS 2 node to reuse it.
"""
import argparse
import os
import socket
import struct
import subprocess
import sys
import time

MAGIC = 0x5652
VERSION = 2
MSG_CMD, MSG_TELEM, MSG_PING = 1, 2, 3
CMD_ENABLE, CMD_SHUTDOWN_ACK = 0x01, 0x04
TF_ARMED, TF_SHUTDOWN_REQ, TF_STANDALONE = 0x01, 0x02, 0x04

CMD_FMT = "<HBBHhhBBHH"                         # + crc = 18 bytes
PING_FMT = "<HBBHBB"                            # + crc = 10 bytes
TELEM_FMT = "<HBBHBBBBIHhB4bBhh3h3h4h4i4hHIIH"  # + crc = 86 bytes
TELEM_SIZE = struct.calcsize(TELEM_FMT) + 2

STATES = ["DISARMED", "RC", "PI", "WEB", "FAILSAFE", "LOWBAT", "ESTOP", "TILT", "SHUTDOWN"]
MODES = ["Standalone", "RC", "Pi"]
SOURCES = ["none", "RC", "Pi", "web"]
FAULTS = [
    "RC lost", "Pi lost", "Web joystick lost", "Battery low", "Battery cutoff", "Re-arm needed",
    "No battery", "Ethernet down", "E-stop", "Tilt", "Stall FL", "Stall RL", "Stall FR", "Stall RR",
    "Slip left", "Slip right", "Temp warning", "Temp limit", "Temp cutoff", "Bumper", "IMU missing",
    "Current monitor missing", "Panel missing", "ADS1115 missing", "Battery cold", "Shutting down",
    "Current limit",
]
AUX = {"motors": 0, "pi": 1, "lidar": 2, "light": 3, "aux1": 4, "aux2": 5}
AUX_PI_ALLOWED = {"lidar", "light", "aux1", "aux2"}


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def _seal(body: bytes) -> bytes:
    return body + struct.pack("<H", crc16_ccitt(body))


def parse_telemetry(data: bytes):
    if len(data) != TELEM_SIZE:
        return None
    body, (crc,) = data[:-2], struct.unpack("<H", data[-2:])
    if crc16_ccitt(body) != crc:
        return None
    f = struct.unpack(TELEM_FMT, body)
    if f[0] != MAGIC or f[1] != VERSION or f[2] != MSG_TELEM:
        return None
    (_, _, _, seq, state, mode, src, flags, faults, vbat, cur, soc) = f[:12]
    temps = f[12:16]
    roll, pitch = f[17], f[18]
    accel, gyro = f[19:22], f[22:25]
    out, ticks, pps = f[25:29], f[29:33], f[33:37]
    aux, uptime, powered, last_seq = f[37:41]
    return {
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
        "temps": [None if t == -128 else t for t in temps],
        "roll": roll / 100.0,
        "pitch": pitch / 100.0,
        "accel_g": [a / 1000.0 for a in accel],
        "gyro_dps": [x / 10.0 for x in gyro],
        "out": [o / 1000.0 for o in out],
        "ticks": list(ticks),
        "pps": list(pps),
        "aux": {name: bool(aux & (1 << bit)) for name, bit in AUX.items()},
        "uptime_s": uptime / 1000.0,
        "work_time_s": powered,
        "last_cmd_seq": last_seq,
    }


class RoverLink:
    def __init__(self, ip="192.168.50.10", port=9000):
        self.addr = (ip, port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("", 0))
        self.sock.setblocking(False)
        self.seq = 0
        self.telemetry = None

    def _next(self):
        self.seq = (self.seq + 1) & 0xFFFF
        return self.seq

    def send(self, left, right, enable=True, aux=None, shutdown_ack=False):
        """left/right in -1..1, positive = forward. aux: {"lidar": True, ...}."""
        l = int(max(-1.0, min(1.0, left)) * 1000)
        r = int(max(-1.0, min(1.0, right)) * 1000)
        flags = (CMD_ENABLE if enable else 0) | (CMD_SHUTDOWN_ACK if shutdown_ack else 0)
        mask = value = 0
        for name, on in (aux or {}).items():
            if name not in AUX_PI_ALLOWED:
                raise ValueError(f"the Pi may not switch {name}")
            mask |= 1 << AUX[name]
            value |= (1 << AUX[name]) if on else 0
        body = struct.pack(CMD_FMT, MAGIC, VERSION, MSG_CMD, self._next(), l, r, flags, 0, mask, value)
        self.sock.sendto(_seal(body), self.addr)

    def ping(self, shutdown_ack=False):
        """Subscribe to telemetry without driving."""
        body = struct.pack(PING_FMT, MAGIC, VERSION, MSG_PING, self._next(),
                           CMD_SHUTDOWN_ACK if shutdown_ack else 0, 0)
        self.sock.sendto(_seal(body), self.addr)

    def poll(self):
        """Read everything waiting; returns the newest telemetry dict (or the last one)."""
        while True:
            try:
                data, _ = self.sock.recvfrom(512)
            except BlockingIOError:
                break
            t = parse_telemetry(data)
            if t:
                self.telemetry = t
        return self.telemetry


def describe(t):
    if not t:
        return "no telemetry yet (check cable, IP and that the ESP32 is running)"
    soc = "?" if t["soc"] is None else f"{t['soc']}%"
    faults = ", ".join(t["faults"]) or "none"
    return (f"{t['state']:<8} {t['mode']:<10} src {t['source']:<4} {t['vbat']:5.2f} V {t['current']:+6.2f} A "
            f"{soc:>4}  out {' '.join(f'{o:+.2f}' for o in t['out'])}  pps {t['pps']}  "
            f"tilt {t['roll']:+.1f}/{t['pitch']:+.1f}  faults: {faults}")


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
    for _ in range(20):
        link.send(0, 0, enable=False)
        time.sleep(0.05)
    print(describe(link.poll()))


def cmd_aux(link, args):
    on = args.state == "on"
    for _ in range(5):
        link.send(0, 0, enable=False, aux={args.channel: on})
        time.sleep(0.05)
    time.sleep(0.3)
    t = link.poll()
    print(describe(t))
    if t:
        print("aux:", t["aux"])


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
            link.send(left, right, enable=enable, aux={"light": light})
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
        for _ in range(10):
            link.send(0, 0, enable=False)
            time.sleep(0.05)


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
    p = argparse.ArgumentParser(description="Rover ESP32 UDP link, protocol v2")
    p.add_argument("--ip", default=os.environ.get("ROVER_IP", "192.168.50.10"))
    p.add_argument("--port", type=int, default=9000)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("monitor", help="print telemetry, never drives")
    d = sub.add_parser("drive", help="drive both sides for a few seconds")
    d.add_argument("left", type=float)
    d.add_argument("right", type=float)
    d.add_argument("-s", "--seconds", type=float, default=2.0)
    t = sub.add_parser("teleop", help="keyboard driving")
    t.add_argument("--max", type=float, default=0.4, help="speed cap 0..1 (default 0.4)")
    a = sub.add_parser("aux", help="switch lidar, light, aux1 or aux2")
    a.add_argument("channel", choices=sorted(AUX_PI_ALLOWED))
    a.add_argument("state", choices=["on", "off"])
    ag = sub.add_parser("agent", help="power the Pi off when the rover shuts down")
    ag.add_argument("--command", default="sudo systemctl poweroff")
    args = p.parse_args()

    link = RoverLink(args.ip, args.port)
    handlers = {"monitor": cmd_monitor, "drive": cmd_drive, "teleop": cmd_teleop,
                "aux": cmd_aux, "agent": cmd_agent}
    try:
        handlers[args.cmd](link, args)
    except KeyboardInterrupt:
        if args.cmd in ("drive", "teleop"):
            for _ in range(10):
                link.send(0, 0, enable=False)
                time.sleep(0.05)
        sys.exit(0)


if __name__ == "__main__":
    main()
