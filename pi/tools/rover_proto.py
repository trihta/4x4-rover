"""
Rover ESP32 UDP protocol, version 4: packet layouts, encoding and decoding.
Standard library only. The firmware side is src/protocol.h; docs/PROTOCOL.md
describes every field. test/proto/ checks that this file and the firmware
agree byte for byte.

Every packet: 24-byte header, payload, 8-byte tag, 2-byte CRC, little-endian.
"""
import hashlib
import hmac
import math
import struct
import zlib
from types import SimpleNamespace

MAGIC = 0x5652
VERSION = 4
TRAILER = 10  # tag[8] + crc16

MSG_CMD, MSG_PING, MSG_ACTION = 0x01, 0x02, 0x03
MSG_TELEM, MSG_CONFIG, MSG_EVENT, MSG_ACK, MSG_NACK = 0x10, 0x11, 0x12, 0x13, 0x14
MSG_NAMES = {MSG_CMD: "CMD", MSG_PING: "PING", MSG_ACTION: "ACTION", MSG_TELEM: "TELEM", MSG_CONFIG: "CONFIG",
             MSG_EVENT: "EVENT", MSG_ACK: "ACK", MSG_NACK: "NACK"}

TELEM_HZ = 50
CMD_TIMEOUT_S = 0.300
SUB_TIMEOUT_S = 3.0

CMD_ENABLE, CMD_BRAKE, CMD_SHUTDOWN_ACK = 0x01, 0x02, 0x04
DRIVE_NORMALIZED, DRIVE_VELOCITY = 0, 1
PING_SHUTDOWN_ACK, PING_WANT_CONFIG = 0x04, 0x08

ACT_SHUTDOWN, ACT_RESTART, ACT_BEEP, ACT_RESET_ODOM, ACT_SET_HOME, ACT_CLEAR_HOME = 1, 2, 3, 4, 5, 6
ACTIONS = {"shutdown": ACT_SHUTDOWN, "restart": ACT_RESTART, "beep": ACT_BEEP, "reset-odom": ACT_RESET_ODOM,
           "set-home": ACT_SET_HOME, "clear-home": ACT_CLEAR_HOME}
ACK_DONE, ACK_STARTED, ACK_REFUSED_ARMED, ACK_REFUSED_STATE, ACK_UNKNOWN = 0, 1, 2, 3, 4
ACK_NAMES = ["done", "started", "refused: armed or output test running", "refused: not possible now", "unknown action"]

REJECT_NAMES = ["ok", "length", "magic", "version", "CRC", "type", "signature (wrong UDP secret?)",
                "replay (sequence number not newer)", "peer (not the ESP32's current boot id)",
                "value (drive mode, NaN or infinite speed)", "session 0"]

STATES = ["DISARMED", "RC", "PI", "WEB", "FAILSAFE", "LOWBAT", "ESTOP", "TILT", "SHUTDOWN", "PAD", "TEST"]
MODES = ["Standalone", "RC", "Pi"]
SOURCES = ["none", "RC", "Pi", "web", "pad"]
FAULTS = [
    "RC lost", "Pi lost", "Web joystick lost", "Battery low", "Battery cutoff", "Re-arm needed",
    "No battery", "Ethernet down", "E-stop", "Tilt", "Stall FL", "Stall RL", "Stall FR", "Stall RR",
    "Slip left", "Slip right", "Temp warning", "Temp limit", "Temp cutoff", "Bumper", "IMU missing",
    "Current monitor missing", "Panel missing", "ADS1115 missing", "Battery cold", "Shutting down",
    "Current limit", "J10 setting mismatch", "Outside geofence", "No GNSS fix", "Log card", "Gamepad lost",
]
TF_ARMED, TF_SHUTDOWN, TF_PI_DRIVING, TF_CLOCK_SET, TF_UPDATE, TF_SIGNING, TF_MOTOR_POWER, TF_PRECHARGE = (
    0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80)
TF_NAMES = ["armed", "shutdown", "pi_driving", "clock_set", "update", "signing", "motor_power", "precharge"]
INHIBIT_NAMES = ["not Pi mode", "RC override", "RC arm switch off", "RC required but off", "no command (link)",
                 "enable off", "enable must go 0 then 1", "E-stop", "tilt", "battery cutoff", "too hot", "shutdown",
                 "firmware update", "geofence stop", "motor power coming on", "output test", "no battery"]
LIMIT_NAMES = {0: "speed clipped", 1: "turn-in-place cap", 2: "geofence slow", 3: "front bumper", 4: "rear bumper",
               5: "battery current limit", 6: "controller hot: half power", 8: "left stall", 9: "right stall",
               10: "left slip", 11: "right slip", 12: "left reversing", 13: "right reversing"}
INPUT_NAMES = ["estop", "bumper_front", "bumper_rear", "panel_button", "off_button", "rc_alive", "rc_arm",
               "rc_override", "rc_light", "pad_connected", "pad_deadman", "panel_ok"]
SIDE_FLAG_NAMES = ["brake", "forward", "stall", "slip", "reversing"]
IMU_FLAG_NAMES = ["ok", "stationary", "tilt"]
MAG_FLAG_NAMES = ["ok", "calibrated", "disturbed", "calibrating"]
GNSS_FLAG_NAMES = ["enabled", "data", "fix_fresh", "fence_set", "outside", "home_set"]
CFG_FLAG_NAMES = ["speed_ctl", "rev_wait_stop", "soft_brake", "require_rc", "stall_check", "fix_lost_stop"]
AUX_DEFAULT = ["Motor contactor", "Raspberry Pi", "LiDAR", "Light bar", "Aux 1", "Aux 2"]
WHEELS = ["FL", "RL", "FR", "RR"]
U32_NONE = 0xFFFFFFFF

# ------------------------------------------------------------------ layouts --
# (name, format, unit, description). Format: a struct code, "N<code>" for an
# array (decoded to a list), "Ns" for a zero-terminated string, "6*16s" for
# six 16-byte strings. "reserved" fields are skipped when decoding.
HEADER = [
    ("magic", "H", "", "0x5652 (bytes 'R','V')"),
    ("version", "B", "", "4"),
    ("type", "B", "", "message type"),
    ("length", "H", "bytes", "whole packet, header to CRC"),
    ("seq", "H", "", "sender's packet counter, +1 per packet (ESP32: per subscriber)"),
    ("session", "I", "", "sender's random non-zero id: ESP32 boot id, or the client's per-process id"),
    ("peer", "I", "", "the other side's session as last seen, 0 = not known yet"),
    ("time_us", "Q", "µs", "sender's monotonic clock (ESP32: since boot)"),
]

CMD = [
    ("flags", "B", "", "bit 0 ENABLE, bit 1 BRAKE, bit 2 SHUTDOWN_ACK"),
    ("drive_mode", "B", "", "0 normalized (-1..1), 1 velocity (m/s per side)"),
    ("reserved", "H", "", "0"),
    ("aux_mask", "H", "", "aux channels (bit 0-5) to set"),
    ("aux_value", "H", "", "their new state"),
    ("exp_mask", "H", "", "expansion J18 pins (bit 0-15) to set"),
    ("exp_value", "H", "", "their new state"),
    ("left", "f", "1 or m/s", "left side, forward positive"),
    ("right", "f", "1 or m/s", "right side, forward positive"),
]

PING = [
    ("flags", "B", "", "bit 2 SHUTDOWN_ACK, bit 3 WANT_CONFIG"),
    ("reserved", "3s", "", "0"),
    ("unix_s", "I", "s", "client's UTC clock, 0 = unknown"),
]

ACTION = [
    ("action", "B", "", "1 shutdown, 2 restart, 3 beep, 4 reset odometry, 5 set home, 6 clear home"),
    ("reserved", "3s", "", "0"),
    ("action_id", "I", "", "chosen by the client, echoed in ACK"),
    ("arg", "f", "", "0 (unused so far)"),
]

ACK = [
    ("action_id", "I", "", "from the ACTION"),
    ("action", "B", "", "from the ACTION"),
    ("result", "B", "", "0 done, 1 started, 2 refused: armed, 3 refused: not possible now, 4 unknown"),
    ("reserved", "H", "", ""),
]

NACK = [
    ("reason", "B", "", "reject reason (REJECT_NAMES)"),
    ("rej_type", "B", "", "type byte of the rejected packet"),
    ("rej_seq", "H", "", "its seq"),
    ("rej_session", "I", "", "its session"),
]

EVENT = [
    ("event_seq", "I", "", "1, 2, 3 ... since boot"),
    ("uptime_ms", "I", "ms", "when it happened"),
    ("unix_s", "I", "s", "UTC, 0 = ESP32 clock not set"),
    ("type", "12s", "", "category: power, sensor, pi, gnss ..."),
    ("text", "100s", "", "message"),
]

CONFIG = [
    ("cfg_hash", "I", "", "CRC-32 of the rest of the payload; changes when anything changes"),
    ("proto_version", "B", "", "4"),
    ("telem_hz", "B", "Hz", "telemetry rate (50)"),
    ("signing", "B", "", "1 = commands must be signed"),
    ("panel_ok", "B", "", "1 = mode from the panel switch, 0 = from the web setting"),
    ("cmd_timeout_ms", "H", "ms", "no valid CMD for this long = link lost (300)"),
    ("sub_timeout_ms", "H", "ms", "subscription lasts this long after the last packet (3000)"),
    ("fw_version", "24s", "", "firmware version and build variant"),
    ("hostname", "24s", "", "device name (name.local)"),
    ("build", "24s", "", "compile date and time"),
    ("wheel_diam", "f", "m", "wheel diameter"),
    ("ppr", "f", "", "speed pulses per wheel revolution"),
    ("m_per_tick", "f", "m", "distance per pulse = pi * wheel_diam / ppr"),
    ("max_pps", "f", "1/s", "pulses per second at normalized 1.0"),
    ("max_speed", "f", "m/s", "speed at normalized 1.0 = max_pps * m_per_tick"),
    ("accel_norm", "f", "1/s", "ramp up, normalized units per second"),
    ("decel_norm", "f", "1/s", "ramp down"),
    ("accel", "f", "m/s²", "ramp up = accel_norm * max_speed"),
    ("decel", "f", "m/s²", "ramp down"),
    ("turn_cap", "f", "", "sides turning opposite ways: both capped to this (normalized)"),
    ("max_duty", "f", "", "PWM duty cap"),
    ("motor_volts", "f", "V", "output capped at motor_volts / battery volts (0 = off)"),
    ("brake_ramp_s", "f", "s", "brake fade-in time"),
    ("fence_slow", "f", "", "normalized speed cap outside the geofence"),
    ("tilt_limit", "f", "rad", "tilt stop"),
    ("rev_pause_ms", "H", "ms", "standstill pause before a side changes direction"),
    ("drive_flags", "B", "", "bit 0 speed_ctl, 1 rev_wait_stop, 2 soft_brake, 3 require_rc, 4 stall_check, 5 fix_lost_stop"),
    ("fence_action", "B", "", "0 ignore, 1 slow down, 2 stop"),
    ("stall_s", "f", "s", "stall detection time"),
    ("kp", "f", "", "per-wheel speed control P gain"),
    ("ki", "f", "1/s", "per-wheel speed control I gain"),
    ("cells", "B", "", "battery cells in series"),
    ("chem", "B", "", "0 LiPo, 1 Li-ion"),
    ("j10_mode", "B", "", "0 off, 1 Pololu switch, 2 GNSS"),
    ("reserved1", "B", "", ""),
    ("capacity", "f", "Ah", "battery capacity"),
    ("cell_warn", "f", "V", "warning per cell"),
    ("cell_cutoff", "f", "V", "cutoff per cell"),
    ("cell_resume", "f", "V", "resume per cell"),
    ("max_amps", "f", "A", "battery current limit (0 = off)"),
    ("temp_warn", "f", "°C", "controller warning"),
    ("temp_limit", "f", "°C", "controller half power"),
    ("temp_cutoff", "f", "°C", "controller stop"),
    ("bat_temp_max", "f", "°C", "battery stop"),
    ("imu_flip", "B", "", "GY-521 chip side down"),
    ("imu_mount", "B", "", "GY-521 X arrow: 0 forward, 1 right, 2 back, 3 left"),
    ("mag_mount", "B", "", "compass arrow: 0 forward, 1 right, 2 back, 3 left"),
    ("mag_flip", "B", "", "compass upside down"),
    ("mag_decl", "f", "rad", "magnetic declination, east positive"),
    ("mag_field", "f", "µT", "calibrated horizontal field (0 = not calibrated)"),
    ("aux_pi_mask", "B", "", "aux channels the Pi may switch"),
    ("aux_boot", "B", "", "aux channels on at power-up"),
    ("aux_low_off", "B", "", "aux channels off at battery cutoff"),
    ("reserved2", "B", "", ""),
    ("exp_dir", "H", "", "J18 pins: bit 1 = input, 0 = output"),
    ("reserved3", "H", "", ""),
    ("aux_name", "6*16s", "", "aux channel names"),
    ("trim", "4f", "", "per-wheel output trim FL RL FR RR"),
    ("motors_off_s", "H", "s", "contactor opens this long after disarming"),
    ("pi_wait_s", "H", "s", "shutdown: power is cut this long after the Pi's ack"),
]

TELEM = [
    ("telem_index", "I", "", "+1 per telemetry cycle since boot (same for all subscribers)"),
    ("uptime_ms", "I", "ms", "ESP32 uptime"),
    ("period_us", "I", "µs", "time since the previous cycle (the averaging interval)"),
    ("state", "B", "", "STATES"),
    ("mode", "B", "", "MODES"),
    ("src", "B", "", "SOURCES: who drives"),
    ("flags", "B", "", "TF_NAMES bits"),
    ("faults", "I", "", "FAULTS bits"),
    ("inhibit", "I", "", "INHIBIT_NAMES bits: why Pi commands don't move the rover (0 = nothing)"),
    ("limits", "I", "", "LIMIT_NAMES bits: what changes the command now"),
    ("inputs", "H", "", "INPUT_NAMES bits"),
    ("shutdown_left_s", "H", "s", "0xFFFF = no shutdown running"),
    ("echo_time_us", "Q", "µs", "header time_us of this client's last packet"),
    ("echo_rx_us", "Q", "µs", "ESP32 time when that packet arrived"),
    ("last_cmd_seq", "H", "", "seq of the last valid CMD (any client)"),
    ("cmd_mode", "B", "", "its drive_mode"),
    ("cmd_flags", "B", "", "its flags"),
    ("cmd_age_ms", "I", "ms", "age of the last valid CMD, 0xFFFFFFFF = none since boot"),
    ("side_target", "2f", "", "left, right: after conversion and limits, before the ramp, normalized"),
    ("side_out", "2f", "", "left, right: ramped output, normalized"),
    ("side_flags", "2B", "", "left, right: SIDE_FLAG_NAMES bits"),
    ("reserved1", "H", "", ""),
    ("ticks", "4i", "", "FL RL FR RR speed pulses since boot, signed by the commanded direction"),
    ("wheel_speed", "4f", "m/s", "FL RL FR RR, filtered"),
    ("duty", "4f", "", "FL RL FR RR PWM duty 0..1"),
    ("wheel_age_us", "I", "µs", "age of ticks and odometry at send time"),
    ("odom_x", "f", "m", "odometry x (odom frame)"),
    ("odom_y", "f", "m", "odometry y"),
    ("odom_yaw", "f", "rad", "odometry yaw, -pi..pi, from the gyro"),
    ("odom_v", "f", "m/s", "forward speed, mean of the four wheels"),
    ("odom_w", "f", "rad/s", "turn rate, gyro Z, counter-clockwise positive"),
    ("odom_dist", "f", "m", "distance driven since boot"),
    ("odom_resets", "H", "", "+1 per reset-odometry action"),
    ("imu_flags", "B", "", "IMU_FLAG_NAMES bits"),
    ("mag_flags", "B", "", "MAG_FLAG_NAMES bits"),
    ("accel", "3f", "m/s²", "X Y Z, rover frame, mean over the cycle, gravity included"),
    ("gyro", "3f", "rad/s", "X Y Z, rover frame, mean over the cycle, bias removed"),
    ("roll", "f", "rad", "ESP32 filter, left side up positive"),
    ("pitch", "f", "rad", "ESP32 filter, nose down positive"),
    ("yaw_gyro", "f", "rad", "integrated gyro Z since boot, continuous"),
    ("gyro_bias", "3f", "rad/s", "bias being removed"),
    ("imu_temp", "f", "°C", "IMU chip temperature"),
    ("imu_samples", "I", "", "IMU readings since boot"),
    ("imu_age_us", "I", "µs", "age of the newest IMU reading at send time"),
    ("heading", "f", "rad", "compass, from true north, clockwise"),
    ("mag_yaw_enu", "f", "rad", "compass as ENU yaw = pi/2 - heading"),
    ("mag_h", "f", "µT", "horizontal field after calibration"),
    ("mag_raw", "3f", "µT", "chip axes, uncorrected"),
    ("mag_age_us", "I", "µs", "age of the compass reading at send time"),
    ("reserved2", "I", "", ""),
    ("lat", "d", "°", "latitude WGS84, NaN = never had a fix"),
    ("lon", "d", "°", "longitude WGS84"),
    ("alt_msl", "f", "m", "altitude above mean sea level"),
    ("geoid_sep", "f", "m", "ellipsoid height = alt_msl + geoid_sep"),
    ("gnss_speed", "f", "m/s", "speed over ground"),
    ("gnss_course", "f", "rad", "course over ground, true north, clockwise"),
    ("hdop", "f", "", "horizontal dilution of precision"),
    ("fix_age_ms", "I", "ms", "age of lat/lon, 0xFFFFFFFF = never"),
    ("fix_count", "H", "", "+1 per new position"),
    ("fix", "B", "", "0 none, 1 GPS, 2 DGPS/SBAS, 4 RTK fixed, 5 RTK float, 6 estimated"),
    ("sats", "B", "", "satellites used"),
    ("gnss_flags", "B", "", "GNSS_FLAG_NAMES bits"),
    ("reserved3", "3s", "", ""),
    ("home_dist", "f", "m", "distance to home, NaN = no home"),
    ("vbat", "f", "V", "battery voltage"),
    ("current", "f", "A", "battery current, discharge positive"),
    ("power", "f", "W", "battery power"),
    ("soc", "f", "", "state of charge 0..1"),
    ("used_ah", "f", "Ah", "used since power-up"),
    ("used_wh", "f", "Wh", "used since power-up"),
    ("temps", "4f", "°C", "left controller, right controller, battery, ambient"),
    ("cpu_temp", "f", "°C", "ESP32 chip"),
    ("aux_state", "H", "", "applied aux outputs, bit 8 = precharge relay"),
    ("aux_wanted", "H", "", "requested aux outputs"),
    ("exp_in", "H", "", "J18 pin levels"),
    ("exp_out", "H", "", "J18 outputs driven"),
    ("an", "4f", "V", "J19 AN0-AN3"),
    ("free_heap", "I", "bytes", "free internal RAM"),
    ("min_heap", "I", "bytes", "lowest free internal RAM since boot"),
    ("loop_late", "I", "", "control cycles started late since boot"),
    ("loop_max_us", "I", "µs", "worst control period, last 10 s"),
    ("rx_ok", "I", "", "client packets accepted since boot"),
    ("rx_bad", "I", "", "client packets rejected since boot"),
    ("last_reject", "B", "", "reason of the last rejected packet"),
    ("subscribers", "B", "", "clients receiving telemetry"),
    ("reserved4", "H", "", ""),
    ("event_seq", "I", "", "number of the newest event"),
]


class Layout:
    """Compiled layout: struct format, field offsets, decode and encode."""

    def __init__(self, fields):
        self.fields = fields
        self.parts = []  # (name, fmt piece, kind, count)
        fmt = "<"
        for name, f, _unit, _desc in fields:
            if "*" in f:
                n, sub = f.split("*")
                piece, kind, count = sub * int(n), "strs", int(n)
            elif f.endswith("s"):
                piece, kind, count = f, "str", 1
            elif f[:-1].isdigit():
                piece, kind, count = f, "list", int(f[:-1])
            else:
                piece, kind, count = f, "one", 1
            self.parts.append((name, piece, kind, count))
            fmt += piece
        self.fmt = fmt
        self.size = struct.calcsize(fmt)
        self.offsets = {}
        off = 0
        for name, piece, _k, _c in self.parts:
            self.offsets[name] = off
            off += struct.calcsize("<" + piece)

    def decode(self, data: bytes) -> SimpleNamespace:
        vals = struct.unpack(self.fmt, data[: self.size])
        out = SimpleNamespace()
        i = 0
        for name, _piece, kind, count in self.parts:
            if kind == "one":
                v = vals[i]; i += 1
            elif kind == "list":
                v = list(vals[i:i + count]); i += count
            elif kind == "str":
                v = vals[i].split(b"\0", 1)[0].decode("utf-8", "replace"); i += 1
            else:
                v = [s.split(b"\0", 1)[0].decode("utf-8", "replace") for s in vals[i:i + count]]; i += count
            if not name.startswith("reserved"):
                setattr(out, name, v)
        return out

    def encode(self, **kw) -> bytes:
        vals = []
        for name, _piece, kind, count in self.parts:
            v = kw.get(name)
            if kind == "one":
                vals.append(v if v is not None else 0)
            elif kind == "list":
                vals.extend(v if v is not None else [0] * count)
            elif kind == "str":
                vals.append((v or "").encode() if not isinstance(v, bytes) else v)
            else:
                vals.extend(((s or "").encode()) for s in (v or [""] * count))
        return struct.pack(self.fmt, *vals)


L_HEADER, L_CMD, L_PING, L_ACTION = Layout(HEADER), Layout(CMD), Layout(PING), Layout(ACTION)
L_ACK, L_NACK, L_EVENT, L_CONFIG, L_TELEM = Layout(ACK), Layout(NACK), Layout(EVENT), Layout(CONFIG), Layout(TELEM)
PAYLOADS = {MSG_CMD: L_CMD, MSG_PING: L_PING, MSG_ACTION: L_ACTION, MSG_TELEM: L_TELEM, MSG_CONFIG: L_CONFIG,
            MSG_EVENT: L_EVENT, MSG_ACK: L_ACK, MSG_NACK: L_NACK}
assert L_HEADER.size == 24 and L_CMD.size == 20 and L_PING.size == 8 and L_ACTION.size == 12
assert L_TELEM.size == 400 and L_CONFIG.size == 336 and L_EVENT.size == 124 and L_ACK.size == 8 and L_NACK.size == 8


# ------------------------------------------------------------------ framing --
def crc16_ccitt(data: bytes) -> int:
    """CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final xor."""
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def make_tag(secret, body: bytes) -> bytes:
    return hmac.new(secret, body, hashlib.sha256).digest()[:8] if secret else bytes(8)


def seal(msg_type, payload: bytes, seq, session, peer, time_us, secret=None) -> bytes:
    length = 24 + len(payload) + TRAILER
    head = struct.pack("<HBBHHIIQ", MAGIC, VERSION, msg_type, length, seq & 0xFFFF, session, peer, time_us)
    body = head + payload
    body += make_tag(secret, body)
    return body + struct.pack("<H", crc16_ccitt(body))


class BadPacket(Exception):
    pass


def unseal(data: bytes, secret=None, verify_tag=False):
    """Checks a packet; returns (header, payload namespace). Raises BadPacket.
    verify_tag: the tag must be the HMAC of the secret (signing on)."""
    if len(data) < 24 + TRAILER:
        raise BadPacket("too short")
    h = L_HEADER.decode(data)
    if h.magic != MAGIC:
        raise BadPacket("magic")
    if h.version != VERSION:
        raise BadPacket(f"version {h.version}")
    if h.length != len(data):
        raise BadPacket("length")
    if crc16_ccitt(data[:-2]) != struct.unpack("<H", data[-2:])[0]:
        raise BadPacket("CRC")
    lay = PAYLOADS.get(h.type)
    if lay is None:
        raise BadPacket(f"type {h.type:#x}")
    if len(data) - 24 - TRAILER < lay.size:
        raise BadPacket("payload too short for its type")
    if verify_tag:
        body = data[:-TRAILER]
        if not secret or not hmac.compare_digest(make_tag(secret, body), data[-TRAILER:-2]):
            raise BadPacket("signature")
    return h, lay.decode(data[24:24 + lay.size])


def zlib_crc32(data: bytes) -> int:
    """CRC-32 as the firmware's crc32_ieee (cfg_hash)."""
    return zlib.crc32(data) & 0xFFFFFFFF


def bits(value, names):
    if isinstance(names, dict):
        return [n for b, n in names.items() if value & (1 << b)]
    return [n for b, n in enumerate(names) if value & (1 << b)]


def name_of(i, names):
    return names[i] if 0 <= i < len(names) else str(i)


def finite(x):
    return x is not None and not (isinstance(x, float) and (math.isnan(x) or math.isinf(x)))
