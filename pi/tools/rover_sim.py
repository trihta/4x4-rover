#!/usr/bin/env python3
"""
A simulated rover ESP32 speaking UDP protocol v4, for developing and testing
the Pi software without the rover. Standard library only.

  python3 rover_sim.py                     # listens on UDP 9000 (all interfaces)
  python3 rover_sim.py --port 9100 --secret 00112233...   # signed commands, like "UDP needs the secret"
  ROVER_IP=127.0.0.1 python3 rover_link.py --port 9100 monitor

What it does like the firmware: packet checks (CRC, signature, replay per
session, peer = boot id), subscriptions, 50 Hz telemetry with the echo fields,
configuration on subscribe / change / every 5 s / on request, events, actions
with ACK and de-duplication, NACK for rejected packets, the arming rule
(enable 0 -> 1), the 300 ms command timeout, motor power-up delay (2 s),
ramps (accel/decel), the turn-in-place cap, the direction-change pause, inhibit
and limit bits, odometry (wheel distance + gyro yaw), shutdown handshake.
What it simplifies: the physics (a flat field, no slip), the sensors (small
noise), RC (simulated transmitter on with its arm switch on, unless --no-rc),
no web interface. Use it to get the Pi side right; tune on the real rover.
"""
import argparse
import math
import os
import random
import socket
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rover_proto as P  # noqa: E402

INH = {n: 1 << i for i, n in enumerate(["not_pi", "rc_override", "rc_deadman", "rc_required", "link", "not_enabled",
                                        "need_rearm", "estop", "tilt", "battery", "temp", "shutdown", "update",
                                        "fence", "motor_power", "test", "no_battery"])}
LIM_SPEED_SAT, LIM_TURN_CAP, LIM_REV_L, LIM_REV_R = 1 << 0, 1 << 1, 1 << 12, 1 << 13


class Sub:
    def __init__(self, addr, session, now):
        self.addr, self.session, self.ms = addr, session, now
        self.echo_time = self.echo_rx = 0
        self.seq = 0
        self.want_config = True
        self.config_ms = 0.0


class Side:
    def __init__(self):
        self.out = 0.0      # normalized, signed
        self.fwd = True
        self.brake = True
        self.zero_since = None


class Sim:
    def __init__(self, args):
        self.a = args
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind((args.bind, args.port))
        self.sock.setblocking(False)
        self.secret = bytes.fromhex(args.secret) if args.secret else None
        self.cfg = dict(wheel_diam=0.22, ppr=90.0, max_pps=args.max_pps, accel_norm=1.5, decel_norm=3.0, turn_cap=0.5,
                        rev_pause_ms=400, aux_pi_mask=0x3C, exp_dir=0xFFF0, pi_wait_s=15, track=args.track)
        self.boot()

    # ------------------------------------------------------------------ state
    def boot(self):
        self.t0 = time.monotonic()
        self.boot_id = random.randint(1, 0xFFFFFFFF)
        self.subs = {}
        self.replay = {}
        self.events = []
        self.telem_index = 0
        self.rx_ok = self.rx_bad = 0
        self.last_reject = 0
        self.nack_win = (0.0, 0)
        self.last_act = None
        self.pi = None               # last CMD payload
        self.pi_ms = -1e9
        self.pi_seq = 0
        self.pi_armed = False
        self.en_prev = True
        self.motors_since = None
        self.shutdown_ack = False
        self.shutdown_at = None
        self.shutdown_deadline = None
        self.sides = [Side(), Side()]
        self.ticks = [0, 0, 0, 0]
        self.tick_frac = [0.0] * 4
        self.pps = [0.0] * 4
        self.x = self.y = 0.0
        self.yaw = 0.0               # true heading of the simulated rover (ENU, rad)
        self.yaw_gyro = 0.0
        self.odom = [0.0, 0.0]
        self.odom_dist = 0.0
        self.yaw_off = 0.0
        self.odom_resets = 0
        self.imu_samples = 0
        self.aux = 0x02              # Pi on
        self.exp_out = 0
        self.home = None
        self.fix_count = 0
        self.used_ah = 0.0
        self.event("boot", f"simulated firmware 2.12.0-sim started (boot id {self.boot_id:08x})")

    def us(self):
        return int((time.monotonic() - self.t0) * 1e6)

    def ms(self):
        return (time.monotonic() - self.t0) * 1000.0

    def event(self, typ, text):
        self.events.append((len(self.events) + 1, int(self.ms()), int(time.time()), typ, text))
        print(f"[{typ}] {text}")

    # --------------------------------------------------------------- receive
    def nack(self, addr, reason, h=None):
        self.rx_bad += 1
        self.last_reject = reason
        now = time.monotonic()
        start, n = self.nack_win
        if now - start >= 1.0:
            start, n = now, 0
        if n >= 2 or reason in (1, 2):
            self.nack_win = (start, n)
            return
        self.nack_win = (start, n + 1)
        pl = P.L_NACK.encode(reason=reason, rej_type=h.type if h else 0, rej_seq=h.seq if h else 0,
                             rej_session=h.session if h else 0)
        self.sock.sendto(P.seal(P.MSG_NACK, pl, 0, self.boot_id, h.session if h else 0, self.us(),
                                self.secret if self.a.secret else None), addr)

    def receive(self, data, addr):
        need = bool(self.secret)
        if len(data) < 34:
            return self.nack(addr, 1)
        h = P.L_HEADER.decode(data)
        if h.magic != P.MAGIC:
            return self.nack(addr, 2, h)
        if h.version != P.VERSION:
            return self.nack(addr, 3, h)
        if h.length != len(data):
            return self.nack(addr, 1, h)
        if P.crc16_ccitt(data[:-2]) != struct.unpack("<H", data[-2:])[0]:
            return self.nack(addr, 4, h)
        lay = {P.MSG_CMD: P.L_CMD, P.MSG_PING: P.L_PING, P.MSG_ACTION: P.L_ACTION}.get(h.type)
        if lay is None:
            return self.nack(addr, 5, h)
        if len(data) - 34 < lay.size:
            return self.nack(addr, 1, h)
        if h.session == 0:
            return self.nack(addr, 10, h)
        p = lay.decode(data[24:24 + lay.size])
        if h.type == P.MSG_CMD and (p.drive_mode > 1 or not math.isfinite(p.left) or not math.isfinite(p.right)):
            return self.nack(addr, 9, h)
        peer_ok = True
        if need:
            if P.make_tag(self.secret, data[:-10]) != data[-10:-2]:
                return self.nack(addr, 6, h)
            last = self.replay.get(h.session)
            if last is not None and not (0 < ((h.seq - last) & 0xFFFF) < 32768):
                return self.nack(addr, 7, h)
            peer_ok = h.peer == self.boot_id
            if h.type in (P.MSG_CMD, P.MSG_ACTION) and not peer_ok:
                return self.nack(addr, 8, h)
            self.replay[h.session] = h.seq
        self.rx_ok += 1
        now = self.ms()
        s = self.subs.get(addr)
        if s is None or now - s.ms > P.SUB_TIMEOUT_S * 1000 or s.session != h.session:
            if s is None:
                self.event("pi", f"UDP client {addr[0]}:{addr[1]} subscribed")
            s = self.subs[addr] = Sub(addr, h.session, now)
        s.ms, s.echo_time, s.echo_rx = now, h.time_us, self.us()
        if h.type == P.MSG_CMD:
            self.pi, self.pi_ms, self.pi_seq = p, now, h.seq
            am = p.aux_mask & self.cfg["aux_pi_mask"]
            self.aux = (self.aux & ~am) | (p.aux_value & am)
            em = p.exp_mask & ~self.cfg["exp_dir"] & 0xFFFF
            self.exp_out = (self.exp_out & ~em) | (p.exp_value & em)
            if p.flags & P.CMD_SHUTDOWN_ACK and peer_ok:
                self.shutdown_ack = True
        elif h.type == P.MSG_PING:
            if p.flags & P.PING_WANT_CONFIG:
                s.want_config = True
            if p.flags & P.PING_SHUTDOWN_ACK and peer_ok:
                self.shutdown_ack = True
        else:
            key = (h.session, p.action_id, p.action)
            if self.last_act and self.last_act[0] == key:
                res = self.last_act[1]
            else:
                res = self.do_action(p.action)
                self.last_act = (key, res)
            pl = P.L_ACK.encode(action_id=p.action_id, action=p.action, result=res)
            self.send(s, P.MSG_ACK, pl)
            if p.action == P.ACT_RESTART and res == P.ACK_DONE:
                self.event("power", "restart requested by the Pi")
                self.boot()

    def do_action(self, a):
        armed = self.pi_armed
        if a == P.ACT_SHUTDOWN:
            if self.shutdown_at is not None:
                return P.ACK_REFUSED_STATE
            self.shutdown_at = self.ms()
            self.shutdown_ack = False
            self.event("power", "shutdown requested by the Pi")
            return P.ACK_STARTED
        if a == P.ACT_RESTART:
            return P.ACK_REFUSED_ARMED if armed else P.ACK_DONE
        if a == P.ACT_BEEP:
            self.event("sim", "beep")
            return P.ACK_DONE
        if a == P.ACT_RESET_ODOM:
            self.odom = [0.0, 0.0]
            self.yaw_off = self.yaw_gyro
            self.odom_resets += 1
            return P.ACK_DONE
        if a == P.ACT_SET_HOME:
            self.home = self.latlon()
            return P.ACK_DONE
        if a == P.ACT_CLEAR_HOME:
            self.home = None
            return P.ACK_DONE
        return P.ACK_UNKNOWN

    # ------------------------------------------------------------- simulate
    def latlon(self):
        lat0, lon0 = self.a.lat, self.a.lon
        return lat0 + self.y / 111320.0, lon0 + self.x / (111320.0 * math.cos(math.radians(lat0)))

    def step(self, dt):
        now = self.ms()
        c = self.cfg
        vmax = c["max_pps"] * math.pi * c["wheel_diam"] / c["ppr"]
        rc = not self.a.no_rc
        alive = self.pi is not None and now - self.pi_ms < P.CMD_TIMEOUT_S * 1000
        en = alive and bool(self.pi.flags & P.CMD_ENABLE)
        if alive:                       # as the firmware: the flag is kept while commands are missing
            if en and not self.en_prev:
                self.pi_armed = True
            self.en_prev = en
        if not en:
            self.pi_armed = False
        shutting = self.shutdown_at is not None
        if shutting:
            self.pi_armed = False
        inhibit = limits = 0
        if not alive:
            inhibit |= INH["link"]
        elif not en:
            inhibit |= INH["not_enabled"]
        if not rc and self.a.require_rc:
            inhibit |= INH["rc_required"]
            self.pi_armed = False
        if shutting:
            inhibit |= INH["shutdown"]
        if en and not self.pi_armed:
            inhibit |= INH["need_rearm"]
        # motor power: 1.5 s precharge + 0.5 s controllers booting after arming
        if self.pi_armed and self.motors_since is None:
            self.motors_since = now
        if not self.pi_armed and self.motors_since is not None and now - self.motors_since > 300000:
            self.motors_since = None
        ready = self.motors_since is not None and now - self.motors_since >= 2000
        L = R = 0.0
        brake = True
        if self.pi_armed:
            l, r = self.pi.left, self.pi.right
            if self.pi.drive_mode == P.DRIVE_VELOCITY:
                l, r = l / vmax, r / vmax
            m = max(abs(l), abs(r))
            if m > 1:
                l, r, limits = l / m, r / m, limits | LIM_SPEED_SAT
            brake = bool(self.pi.flags & P.CMD_BRAKE)
            L, R = (0.0, 0.0) if brake else (l, r)
            if L * R < 0 and max(abs(L), abs(R)) > c["turn_cap"]:
                k = c["turn_cap"] / max(abs(L), abs(R))
                L, R, limits = L * k, R * k, limits | LIM_TURN_CAP
            if not ready:
                L = R = 0.0
                inhibit |= INH["motor_power"]
        self.state = 2 if self.pi_armed else (8 if shutting else (4 if (self.pi is not None and not alive) else 0))
        self.inhibit, self.limits, self.ready = inhibit, limits, ready
        self.target = [L, R]
        flags = []
        for s, tgt in enumerate((L, R)):
            sd = self.sides[s]
            want_fwd = sd.fwd if tgt == 0 else tgt > 0
            if want_fwd != sd.fwd:
                limits |= LIM_REV_L << s
                sd.out = approach(sd.out, 0, c["decel_norm"] * dt)
                if sd.out == 0:
                    sd.zero_since = sd.zero_since or now
                    if now - sd.zero_since >= c["rev_pause_ms"]:
                        sd.fwd, sd.zero_since = want_fwd, None
            else:
                rate = c["accel_norm"] if abs(tgt) > abs(sd.out) else c["decel_norm"]
                sd.out = approach(sd.out, tgt, rate * dt)
                sd.zero_since = (sd.zero_since or now) if sd.out == 0 else None
            sd.brake = sd.out == 0 and (brake or tgt == 0)
            flags.append((1 if sd.brake else 0) | (2 if sd.fwd else 0) | (16 if want_fwd != sd.fwd else 0))
        self.limits = limits
        self.side_flags = flags
        vl, vr = self.sides[0].out * vmax, self.sides[1].out * vmax
        mpt = math.pi * c["wheel_diam"] / c["ppr"]
        for w in range(4):
            v = vl if w < 2 else vr
            self.tick_frac[w] += v * dt / mpt
            n = int(self.tick_frac[w])
            self.tick_frac[w] -= n
            self.ticks[w] += n
            self.pps[w] = 0.8 * self.pps[w] + 0.2 * (n / dt) if dt > 0 else self.pps[w]
        v = (vl + vr) / 2
        w_rate = (vr - vl) / c["track"]
        self.yaw += w_rate * dt
        self.x += v * math.cos(self.yaw) * dt
        self.y += v * math.sin(self.yaw) * dt
        self.w_rate = w_rate + random.gauss(0, 0.002)
        prev = self.yaw_gyro
        self.yaw_gyro += self.w_rate * dt
        mid = 0.5 * (prev + self.yaw_gyro) - self.yaw_off
        self.odom[0] += v * math.cos(mid) * dt
        self.odom[1] += v * math.sin(mid) * dt
        self.odom_dist += abs(v) * dt
        self.v = v
        self.imu_samples += max(1, int(dt * 100))
        self.used_ah += abs(v) * 2.0 * dt / 3600
        self.aux = (self.aux & ~1) | (1 if self.motors_since is not None else 0)
        # shutdown: power is cut pi_wait_s after the Pi's ack, or 30 s without one
        if shutting:
            if self.shutdown_ack and self.shutdown_deadline is None:
                self.shutdown_deadline = now + c["pi_wait_s"] * 1000
            deadline = self.shutdown_deadline or (self.shutdown_at + 30000)
            self.shutdown_left = max(0, int((deadline - now) / 1000))
            if now >= deadline:
                self.event("power", "outputs off (simulated power cut); starting again in 3 s")
                self.flush_events()
                time.sleep(3)
                self.boot()

    # ---------------------------------------------------------------- send
    def send(self, s, typ, payload):
        s.seq = (s.seq + 1) & 0xFFFF
        self.sock.sendto(P.seal(typ, payload, s.seq, self.boot_id, s.session, self.us(), self.secret), s.addr)

    def config_payload(self):
        c = self.cfg
        mpt = math.pi * c["wheel_diam"] / c["ppr"]
        vmax = c["max_pps"] * mpt
        d = dict(proto_version=4, telem_hz=50, signing=1 if self.secret else 0, panel_ok=1, cmd_timeout_ms=300,
                 sub_timeout_ms=3000, fw_version="2.12.0-sim", hostname="rover-sim", build="simulator",
                 wheel_diam=c["wheel_diam"], ppr=c["ppr"], m_per_tick=mpt, max_pps=c["max_pps"], max_speed=vmax,
                 accel_norm=c["accel_norm"], decel_norm=c["decel_norm"], accel=c["accel_norm"] * vmax,
                 decel=c["decel_norm"] * vmax, turn_cap=c["turn_cap"], max_duty=0.6, motor_volts=36.0,
                 brake_ramp_s=0.5, fence_slow=0.2, tilt_limit=math.radians(35), rev_pause_ms=c["rev_pause_ms"],
                 drive_flags=0x07 | (0x08 if self.a.require_rc else 0) | 0x10, fence_action=1, stall_s=1.5, kp=0.4,
                 ki=1.5, cells=13, chem=1, j10_mode=2, capacity=17.5, cell_warn=3.45, cell_cutoff=3.3,
                 cell_resume=3.5, max_amps=24.0, temp_warn=70.0, temp_limit=80.0, temp_cutoff=90.0,
                 bat_temp_max=55.0, imu_flip=1, imu_mount=0, mag_mount=0, mag_flip=0, mag_decl=math.radians(5),
                 mag_field=22.0, aux_pi_mask=c["aux_pi_mask"], aux_boot=2, aux_low_off=0, exp_dir=c["exp_dir"],
                 aux_name=list(P.AUX_DEFAULT), trim=[1.0] * 4, motors_off_s=300, pi_wait_s=c["pi_wait_s"])
        body = P.L_CONFIG.encode(cfg_hash=0, **d)
        h = P.zlib_crc32(body[4:])
        return P.L_CONFIG.encode(cfg_hash=h, **d)

    def telem_payload(self, s, period_us):
        now = self.ms()
        lat, lon = self.latlon()
        rc = not self.a.no_rc
        alive = self.pi is not None and now - self.pi_ms < 300
        heading = (math.pi / 2 - self.yaw) % (2 * math.pi)
        flags = (P.TF_ARMED | P.TF_PI_DRIVING if self.pi_armed else 0) | P.TF_CLOCK_SET | \
                (P.TF_SIGNING if self.secret else 0) | (P.TF_MOTOR_POWER if self.ready else 0) | \
                (P.TF_SHUTDOWN if self.shutdown_at is not None else 0)
        dist = None
        if self.home:
            dist = math.hypot((lat - self.home[0]) * 111320, (lon - self.home[1]) * 111320 * math.cos(math.radians(lat)))
        mpt = math.pi * self.cfg["wheel_diam"] / self.cfg["ppr"]
        return P.L_TELEM.encode(
            telem_index=self.telem_index, uptime_ms=int(now), period_us=period_us, state=self.state, mode=2,
            src=2 if self.pi_armed else 0, flags=flags, faults=(0 if alive else 2) | (0 if rc else 1),
            inhibit=self.inhibit, limits=self.limits,
            inputs=(0x20 | 0x40) if rc else 0, shutdown_left_s=self.shutdown_left if self.shutdown_at is not None else 0xFFFF,
            echo_time_us=s.echo_time, echo_rx_us=s.echo_rx, last_cmd_seq=self.pi_seq,
            cmd_mode=self.pi.drive_mode if self.pi else 0, cmd_flags=self.pi.flags if self.pi else 0,
            cmd_age_ms=int(now - self.pi_ms) if self.pi else P.U32_NONE, side_target=self.target,
            side_out=[self.sides[0].out, self.sides[1].out], side_flags=self.side_flags, ticks=self.ticks,
            wheel_speed=[p * mpt for p in self.pps], duty=[abs(self.sides[w // 2].out) * 0.6 for w in range(4)],
            wheel_age_us=3000, odom_x=self.odom[0], odom_y=self.odom[1],
            odom_yaw=wrap(self.yaw_gyro - self.yaw_off), odom_v=self.v, odom_w=self.w_rate, odom_dist=self.odom_dist,
            odom_resets=self.odom_resets, imu_flags=1 | (2 if abs(self.v) < 1e-3 else 0), mag_flags=3,
            accel=[random.gauss(0, 0.05), random.gauss(0, 0.05), 9.80665 + random.gauss(0, 0.05)],
            gyro=[random.gauss(0, 0.002), random.gauss(0, 0.002), self.w_rate], roll=0.0, pitch=0.0,
            yaw_gyro=self.yaw_gyro, gyro_bias=[0.0, 0.0, 0.0], imu_temp=31.0, imu_samples=self.imu_samples,
            imu_age_us=4000, heading=heading, mag_yaw_enu=wrap(self.yaw), mag_h=22.0, mag_raw=[10.0, -15.0, 40.0],
            mag_age_us=20000, lat=lat, lon=lon, alt_msl=300.0, geoid_sep=46.0, gnss_speed=abs(self.v),
            gnss_course=heading, hdop=0.9, fix_age_ms=100, fix_count=self.fix_count, fix=1, sats=9,
            gnss_flags=0x07 | (0x20 if self.home else 0), home_dist=dist if dist is not None else float("nan"),
            vbat=50.4, current=2.0 + 8 * abs(self.v), power=50.4 * (2.0 + 8 * abs(self.v)), soc=0.8,
            used_ah=self.used_ah, used_wh=self.used_ah * 50, temps=[28.0, 29.0, 22.0, 18.0], cpu_temp=45.0,
            aux_state=self.aux, aux_wanted=self.aux, exp_in=0xFFFF, exp_out=self.exp_out,
            an=[float("nan")] * 4, free_heap=48000, min_heap=30000, loop_late=0, loop_max_us=10050,
            rx_ok=self.rx_ok, rx_bad=self.rx_bad, last_reject=self.last_reject,
            subscribers=len(self.subs), event_seq=len(self.events))

    def flush_events(self):
        pass

    def run(self):
        print(f"simulated rover on UDP {self.a.bind or '*'}:{self.a.port}, boot id {self.boot_id:08x}"
              f"{', signed commands required' if self.secret else ''}")
        period = 1.0 / P.TELEM_HZ
        nxt = time.monotonic()
        last = time.monotonic()
        last_fix = 0.0
        ev_sent = len(self.events)
        self.shutdown_left = 0
        self.step(0.001)
        while True:
            while True:
                try:
                    data, addr = self.sock.recvfrom(2048)
                except BlockingIOError:
                    break
                self.receive(data, addr)
            now = time.monotonic()
            if now >= nxt:
                dt = now - last
                last = now
                nxt += period
                if now - nxt > 1:
                    nxt = now + period
                boot = self.boot_id
                self.step(dt)
                if boot != self.boot_id:
                    ev_sent = 0
                    continue
                if now - last_fix >= 0.2:
                    last_fix = now
                    self.fix_count = (self.fix_count + 1) & 0xFFFF
                self.telem_index += 1
                ms = self.ms()
                for addr in [a for a, s in self.subs.items() if ms - s.ms > P.SUB_TIMEOUT_S * 1000]:
                    del self.subs[addr]
                cfg = None
                for s in self.subs.values():
                    self.send(s, P.MSG_TELEM, self.telem_payload(s, int(dt * 1e6)))
                    if s.want_config or ms - s.config_ms >= 5000:
                        cfg = cfg or self.config_payload()
                        s.want_config, s.config_ms = False, ms
                        self.send(s, P.MSG_CONFIG, cfg)
                if not self.subs:
                    ev_sent = len(self.events)
                while ev_sent < len(self.events):
                    seq, up, unix, typ, text = self.events[ev_sent]
                    ev_sent += 1
                    pl = P.L_EVENT.encode(event_seq=seq, uptime_ms=up, unix_s=unix, type=typ, text=text[:99])
                    for s in self.subs.values():
                        self.send(s, P.MSG_EVENT, pl)
            time.sleep(0.002)


def approach(cur, tgt, step):
    if cur < tgt:
        return min(tgt, cur + step)
    return max(tgt, cur - step)


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


def main():
    p = argparse.ArgumentParser(description="simulated rover ESP32, UDP protocol v4")
    p.add_argument("--bind", default="")
    p.add_argument("--port", type=int, default=9000)
    p.add_argument("--secret", help="UDP secret (hex): commands must be signed")
    p.add_argument("--no-rc", action="store_true", help="no RC transmitter (with --require-rc the Pi can't drive)")
    p.add_argument("--require-rc", action="store_true", help="'Require RC in Pi mode' setting")
    p.add_argument("--max-pps", type=float, default=150.0, help="top speed in pulses/s (150 = about 1.15 m/s)")
    p.add_argument("--track", type=float, default=0.55, help="effective track width of the simulated rover, m")
    p.add_argument("--lat", type=float, default=46.0569)
    p.add_argument("--lon", type=float, default=14.5058)
    Sim(p.parse_args()).run()


if __name__ == "__main__":
    main()
