#!/usr/bin/env python3
"""
End-to-end test of the reference client (tools/rover_link.py) against the
simulated ESP32 (tools/rover_sim.py) over real UDP sockets on this computer.
Run: python3 test/proto/link_test.py
"""
import math
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", "tools"))
sys.path.insert(0, TOOLS)
import rover_proto as P  # noqa: E402
from rover_link import RoverLink  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        fails += 1


def sim(port, *extra):
    pr = subprocess.Popen([sys.executable, os.path.join(TOOLS, "rover_sim.py"), "--port", str(port), "--bind", "127.0.0.1",
                           *extra], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    time.sleep(0.6)
    return pr


def drive(link, l, r, seconds, mode=P.DRIVE_VELOCITY, enable=True):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        link.send_cmd(l, r, mode=mode, enable=enable)
        link.poll(0.02)


def main():
    secret = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
    # ---------------------------------------------------------------- unsigned
    pr = sim(9711)
    try:
        link = RoverLink("127.0.0.1", 9711)
        check(link.wait_telemetry(3), "telemetry and configuration arrive after a ping")
        c = link.config
        check(c.proto_version == 4 and c.telem_hz == 50 and abs(c.m_per_tick - math.pi * 0.22 / 90) < 1e-6,
              "configuration decoded")
        t0 = link.telem_count
        time.sleep(1.0)
        link.poll(0.05)
        rate = link.telem_count - t0
        check(40 <= rate <= 60, f"about 50 telemetry packets a second ({rate})")
        link.send_ping()
        link.poll(0.1)
        check(link.offset_us is not None and link.rtt_us is not None and link.rtt_us < 20000,
              f"clock echo works (rtt {link.rtt_us} us)")
        local = link.esp_to_local(link.telem_header.time_us)
        check(local is not None and abs(local - link.telem_rx) < 0.01, "ESP32 time maps to local time within 10 ms")
        t = link.telem
        check(t.inhibit & (1 << 4), "no command yet: inhibit has 'no command (link)'")
        drive(link, 0, 0, 0.3, enable=False)
        check(link.telem.inhibit & (1 << 5) and not link.telem.inhibit & (1 << 4), "enable off: inhibit 'enable off'")
        drive(link, 0, 0, 0.1, enable=True)            # 0 -> 1: arms
        check(link.telem.flags & P.TF_ARMED, "enable 0 -> 1 arms")
        check(link.telem.inhibit & (1 << 14), "motor power coming on is reported")
        drive(link, 0.5, 0.5, 3.0)
        t = link.telem
        check(t.inhibit == 0 and t.odom_x > 0.3 and abs(t.odom_y) < 0.05, f"drives straight (x {t.odom_x:.2f} m)")
        check(abs(t.odom_v - 0.5) < 0.05, f"reaches the asked speed ({t.odom_v:.2f} m/s)")
        check(all(x > 0 for x in t.ticks), "ticks count forward")
        drive(link, 5, 5, 0.2)
        check(link.telem.limits & 1, "asking for more than top speed sets 'speed clipped'")
        drive(link, -0.3, 0.3, 1.5)
        check(link.telem.odom_w > 0.1, f"turning left gives positive yaw rate ({link.telem.odom_w:.2f})")
        # link loss
        time.sleep(0.5)
        link.send_ping()
        link.poll(0.1)
        check(link.telem.inhibit & (1 << 4) and not link.telem.flags & P.TF_ARMED, "commands stop: link lost, disarmed")
        drive(link, 0, 0, 0.2, enable=True)
        check(link.telem.inhibit & (1 << 6), "enable still on after a loss: must go 0 then 1 again")
        drive(link, 0, 0, 0.1, enable=False)
        # actions
        check(link.action(P.ACT_BEEP) == P.ACK_DONE, "beep action answered")
        r1 = link.telem.odom_resets
        check(link.action(P.ACT_RESET_ODOM) == P.ACK_DONE, "reset odometry answered")
        link.send_ping(); link.poll(0.1)
        check(link.telem.odom_resets == r1 + 1 and abs(link.telem.odom_x) < 0.01, "odometry reset")
        check(link.action(99) == P.ACK_UNKNOWN, "unknown action")
        # events
        check(any("subscribed" in e.text for e in link.events) and any(e.text == "beep" for e in link.events),
              "events arrive")
        # restart -> reboot detected
        check(link.action(P.ACT_RESTART) == P.ACK_DONE, "restart action")
        link.wait_telemetry(2)
        check(link.reboots == 1 and link.telem.odom_dist < 0.01, "ESP32 restart detected (new boot id)")
    finally:
        pr.kill()

    # ------------------------------------------------------------------ signed
    pr = sim(9712, "--secret", secret)
    try:
        bad = RoverLink("127.0.0.1", 9712, secret="ff" * 32)
        bad.send_ping()
        bad.poll(0.3)
        check(bad.telem is None and bad.last_nack and bad.last_nack[1].reason == 6, "wrong secret: NACK signature")
        good = RoverLink("127.0.0.1", 9712, secret=secret)
        check(good.wait_telemetry(3) and good.config.signing == 1, "right secret: telemetry, signing reported")
        good.boot_id, real = 0x1234, good.boot_id
        good.send_cmd(0, 0, enable=False)
        good.poll(0.2)
        check(good.last_nack and good.last_nack[1].reason == 8, "signed command for another boot: NACK peer")
        good.boot_id = real
        time.sleep(1.1)      # NACKs are limited to 2 a second
        good.seq = (good.seq - 20) & 0xFFFF     # going back in sequence numbers looks like a replay
        good.send_cmd(0, 0, enable=False)
        good.poll(0.2)
        check(good.last_nack[1].reason == 7, f"old sequence number: NACK replay ({good.last_nack[1]})")
        good.seq = (good.seq + 100) & 0xFFFF
        drive(good, 0, 0, 0.2, enable=False)
        drive(good, 0, 0, 0.1, enable=True)
        check(good.telem.flags & P.TF_ARMED, "signed commands arm")
    finally:
        pr.kill()
    print(f"link test: {fails} failed checks")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
