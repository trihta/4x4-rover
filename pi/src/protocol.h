#pragma once
// UDP protocol between the Raspberry Pi (or any client) and the ESP32,
// version 4. The full description, with every field, unit and rule, is
// docs/PROTOCOL.md; tools/rover_link.py is the reference client.
//
// Every packet: 24-byte header, payload, 8-byte signature tag, 2-byte CRC.
// Little-endian. Floats are IEEE-754 (float32, latitude and longitude
// float64), SI units (m, m/s, rad, rad/s, m/s², V, A, W, °C), NaN = unknown.
// tag = first 8 bytes of HMAC-SHA256(UDP secret, all bytes before the tag),
// all zeros when signing is off. crc = CRC-16/CCITT-FALSE over all bytes
// before the crc. A receiver accepts a packet longer than the size it knows
// for its type and ignores the extra payload bytes (fields are only ever
// appended), so the tag is always at length - 10 and the crc at length - 2.
#include <stdint.h>
#include <stddef.h>

#define PROTO_MAGIC    0x5652   // bytes 'R','V'
#define PROTO_VERSION  4

// Message types. Pi -> ESP32: 0x01-0x0F. ESP32 -> Pi: 0x10-0x1F.
enum : uint8_t {
  MSG_CMD = 0x01,      // drive command, 20-50 Hz while driving (or parked in Pi mode)
  MSG_PING = 0x02,     // subscribe / keep-alive / clock, about 1 Hz
  MSG_ACTION = 0x03,   // one-shot action, answered by MSG_ACK
  MSG_TELEM = 0x10,    // telemetry, 50 Hz to every subscriber
  MSG_CONFIG = 0x11,   // configuration: on subscribe, on change, every 5 s, on request
  MSG_EVENT = 0x12,    // event log line, when it happens
  MSG_ACK = 0x13,      // answer to MSG_ACTION
  MSG_NACK = 0x14,     // a packet from this address was rejected (at most 2 per second)
};

// Timing (also sent in MSG_CONFIG)
#define PROTO_TELEM_HZ          50
#define PROTO_CMD_TIMEOUT_MS    300    // no valid MSG_CMD for this long: Pi link lost, brakes
#define PROTO_SUB_TIMEOUT_MS    3000   // no packet from a subscriber for this long: telemetry stops
#define PROTO_CONFIG_EVERY_MS   5000
#define PROTO_MAX_SUBSCRIBERS   4

struct __attribute__((packed)) ProtoHeader {
  uint16_t magic;      // PROTO_MAGIC
  uint8_t  version;    // PROTO_VERSION
  uint8_t  type;       // MSG_*
  uint16_t length;     // whole packet, header to crc
  uint16_t seq;        // sender's counter, +1 per packet (per subscriber on the ESP32 side)
  uint32_t session;    // sender's random id: the ESP32's boot id, or the client's per-process id (non-zero)
  uint32_t peer;       // the other side's session as last seen (0 = not known yet)
  uint64_t time_us;    // sender's monotonic clock, µs (ESP32: since boot)
};
static_assert(sizeof(ProtoHeader) == 24, "header size");

#define PROTO_TRAILER 10   // tag[8] + crc

// ---------------------------------------------------------------- Pi -> ESP32
enum : uint8_t {
  CMD_ENABLE = 0x01,         // arm request: must go 0 -> 1 to arm; 0 disarms
  CMD_BRAKE = 0x02,          // hold the brakes (sides ramp to 0 first)
  CMD_SHUTDOWN_ACK = 0x04,   // the Pi is ready to lose power (answer to TF_SHUTDOWN)
};
enum : uint8_t {
  DRIVE_NORMALIZED = 0,      // left/right: -1..1 of full output (1 = top speed)
  DRIVE_VELOCITY = 1,        // left/right: side speed in m/s
};

struct __attribute__((packed)) CmdPayload {
  uint8_t  flags;            // CMD_*
  uint8_t  drive_mode;       // DRIVE_*
  uint16_t reserved;
  uint16_t aux_mask;         // aux channels (bit 0-5) to set; only those allowed for the Pi are applied
  uint16_t aux_value;
  uint16_t exp_mask;         // expansion header J18 pins (bit 0-15) to set; only pins set as outputs
  uint16_t exp_value;
  float    left;             // left side: -1..1 or m/s, forward positive
  float    right;
};

enum : uint8_t {
  PING_SHUTDOWN_ACK = 0x04,  // same meaning and bit as CMD_SHUTDOWN_ACK
  PING_WANT_CONFIG = 0x08,   // send MSG_CONFIG now
};
struct __attribute__((packed)) PingPayload {
  uint8_t  flags;            // PING_*
  uint8_t  reserved[3];
  uint32_t unix_s;           // client's UTC clock (0 = unknown); sets the ESP32 clock if it has none
};

enum : uint8_t {
  ACT_SHUTDOWN = 1,          // orderly power-off of the whole rover (TF_SHUTDOWN, then the Pi acks)
  ACT_RESTART = 2,           // restart the ESP32 (only when not armed)
  ACT_BEEP = 3,              // short beep on the panel buzzer
  ACT_RESET_ODOM = 4,        // ESP32 odometry pose back to x = y = yaw = 0
  ACT_SET_HOME = 5,          // GNSS home = current position
  ACT_CLEAR_HOME = 6,
};
struct __attribute__((packed)) ActionPayload {
  uint8_t  action;           // ACT_*
  uint8_t  reserved[3];
  uint32_t action_id;        // chosen by the client, echoed in MSG_ACK
  float    arg;              // unused so far (0)
};

// ---------------------------------------------------------------- ESP32 -> Pi
enum : uint8_t {
  ACK_DONE = 0,              // done
  ACK_STARTED = 1,           // started, runs on (shutdown)
  ACK_REFUSED_ARMED = 2,     // refused: the rover is armed or an output test runs
  ACK_REFUSED_STATE = 3,     // refused: not possible now (no GNSS fix, already shutting down)
  ACK_UNKNOWN = 4,           // unknown action
};
struct __attribute__((packed)) AckPayload {
  uint32_t action_id;
  uint8_t  action;
  uint8_t  result;           // ACK_*
  uint16_t reserved;
};

enum : uint8_t {
  REJ_NONE = 0,
  REJ_LENGTH = 1,            // shorter than the header + trailer, or than its type needs, or length field wrong
  REJ_MAGIC = 2,
  REJ_VERSION = 3,
  REJ_CRC = 4,
  REJ_TYPE = 5,              // unknown type, or an ESP32 -> Pi type
  REJ_SIGNATURE = 6,         // signing on and the tag is wrong (wrong UDP secret?)
  REJ_REPLAY = 7,            // signing on and seq not newer than the last one of this session
  REJ_PEER = 8,              // signing on and peer is not the ESP32's current boot id
  REJ_VALUE = 9,             // bad value: unknown drive mode, NaN or infinite speed
  REJ_SESSION = 10,          // session id 0
};
struct __attribute__((packed)) NackPayload {
  uint8_t  reason;           // REJ_*
  uint8_t  rej_type;         // type byte of the rejected packet (0 if unreadable)
  uint16_t rej_seq;
  uint32_t rej_session;
};

struct __attribute__((packed)) EventPayload {
  uint32_t event_seq;        // 1, 2, 3 ... since boot; a gap = missed events (see /api/log/events.csv)
  uint32_t uptime_ms;        // when it happened
  uint32_t unix_s;           // UTC, 0 = clock not set
  char     type[12];         // "power", "sensor" ... zero-terminated
  char     text[100];        // zero-terminated
};

// MSG_CONFIG: settings the client needs to turn telemetry into units and
// commands into motion. cfg_hash changes whenever any of it changes.
enum : uint8_t {
  CFGF_SPEED_CTL = 0x01, CFGF_REV_WAIT_STOP = 0x02, CFGF_SOFT_BRAKE = 0x04, CFGF_REQUIRE_RC = 0x08,
  CFGF_STALL_CHECK = 0x10, CFGF_FIX_LOST_STOP = 0x20,
};
struct __attribute__((packed)) ConfigPayload {
  uint32_t cfg_hash;         // CRC-32 of the rest of this payload
  uint8_t  proto_version;    // 4
  uint8_t  telem_hz;         // 50
  uint8_t  signing;          // 1 = commands must be signed (UDP secret)
  uint8_t  panel_ok;         // 1 = mode comes from the panel switch, 0 = from the web setting
  uint16_t cmd_timeout_ms;   // 300
  uint16_t sub_timeout_ms;   // 3000
  char     fw_version[24];   // "2.12.0" plus build variant
  char     hostname[24];
  char     build[24];        // compile date and time
  // drive
  float    wheel_diam;       // m
  float    ppr;              // speed pulses per wheel revolution
  float    m_per_tick;       // pi * wheel_diam / ppr
  float    max_pps;          // pulses/s at full output (normalized 1.0)
  float    max_speed;        // m/s at normalized 1.0 = max_pps * m_per_tick
  float    accel_norm;       // ramp up, normalized units per s
  float    decel_norm;       // ramp down
  float    accel;            // m/s² = accel_norm * max_speed
  float    decel;            // m/s²
  float    turn_cap;         // sides in opposite directions: both capped to this (normalized)
  float    max_duty;         // PWM duty cap 0..1
  float    motor_volts;      // output capped at motor_volts / battery volts (0 = off)
  float    brake_ramp_s;     // brake fade-in
  float    fence_slow;       // normalized speed cap outside the geofence
  float    tilt_limit;       // rad
  uint16_t rev_pause_ms;     // standstill pause before a side changes direction
  uint8_t  drive_flags;      // CFGF_*
  uint8_t  fence_action;     // 0 ignore, 1 slow down, 2 stop
  float    stall_s;          // stall time
  float    kp, ki;           // per-wheel speed control gains
  // battery
  uint8_t  cells;
  uint8_t  chem;             // 0 LiPo, 1 Li-ion
  uint8_t  j10_mode;         // 0 off, 1 Pololu switch, 2 GNSS
  uint8_t  reserved1;
  float    capacity;         // Ah
  float    cell_warn, cell_cutoff, cell_resume;   // V per cell
  float    max_amps;         // battery current limit, 0 = off
  float    temp_warn, temp_limit, temp_cutoff;    // controller °C
  float    bat_temp_max;     // °C
  // sensors
  uint8_t  imu_flip;         // GY-521 chip side down
  uint8_t  imu_mount;        // GY-521 X arrow: 0 forward, 1 right, 2 back, 3 left
  uint8_t  mag_mount;        // compass arrow: 0 forward, 1 right, 2 back, 3 left
  uint8_t  mag_flip;
  float    mag_decl;         // rad, east positive
  float    mag_field;        // calibrated horizontal field, µT (0 = compass not calibrated)
  // aux and expansion
  uint8_t  aux_pi_mask;      // aux channels the Pi may switch
  uint8_t  aux_boot;         // on at power-up
  uint8_t  aux_low_off;      // off at battery cutoff
  uint8_t  reserved2;
  uint16_t exp_dir;          // J18: bit = 1 input, 0 output
  uint16_t reserved3;
  char     aux_name[6][16];
  float    trim[4];          // per-wheel output trim FL RL FR RR
  uint16_t motors_off_s;     // contactor opens this long after disarming
  uint16_t pi_wait_s;        // shutdown: power is cut this long after the Pi's ack
};

// Telemetry flags
enum : uint8_t {
  TF_ARMED = 0x01,           // some source is driving (RC, Pi, web, gamepad)
  TF_SHUTDOWN = 0x02,        // shutdown running: save, then send CMD/PING_SHUTDOWN_ACK, then power off
  TF_PI_DRIVING = 0x04,      // the Pi is the drive source
  TF_CLOCK_SET = 0x08,       // the ESP32 knows the real time
  TF_UPDATE = 0x10,          // firmware update running
  TF_SIGNING = 0x20,         // commands must be signed
  TF_MOTOR_POWER = 0x40,     // contactor closed and controllers booted
  TF_PRECHARGE = 0x80,       // precharge relay on (motor power coming)
};
// Why Pi commands are not moving the rover (0 = nothing in the way)
enum : uint32_t {
  INH_NOT_PI_MODE = 1u << 0,    // mode switch / web mode is not Pi
  INH_RC_OVERRIDE = 1u << 1,    // RC override switch on: RC drives
  INH_RC_DEADMAN = 1u << 2,     // RC transmitter on, but its arm switch is off
  INH_RC_REQUIRED = 1u << 3,    // "Require RC in Pi mode" and no RC signal
  INH_LINK = 1u << 4,           // no valid MSG_CMD within PROTO_CMD_TIMEOUT_MS
  INH_NOT_ENABLED = 1u << 5,    // CMD_ENABLE is 0
  INH_NEED_REARM = 1u << 6,     // CMD_ENABLE must go 0 then 1 again
  INH_ESTOP = 1u << 7,
  INH_TILT = 1u << 8,
  INH_BATTERY = 1u << 9,        // battery cutoff
  INH_TEMP = 1u << 10,          // controller or battery too hot
  INH_SHUTDOWN = 1u << 11,
  INH_UPDATE = 1u << 12,
  INH_FENCE = 1u << 13,         // left the geofence with "stop": re-enable to drive back (slowly)
  INH_MOTOR_POWER = 1u << 14,   // motor power still coming on (about 2 s after arming)
  INH_OUTPUT_TEST = 1u << 15,   // output test running on the web page
  INH_NO_BATTERY = 1u << 16,    // no battery voltage measured
};
// What is changing the command right now
enum : uint32_t {
  LIM_SPEED_SAT = 1u << 0,      // asked for more than top speed: clipped to 1.0
  LIM_TURN_CAP = 1u << 1,       // turning in place: capped to turn_cap
  LIM_FENCE_SLOW = 1u << 2,     // outside the geofence: capped to fence_slow
  LIM_BUMPER_FRONT = 1u << 3,   // forward blocked
  LIM_BUMPER_REAR = 1u << 4,    // reverse blocked
  LIM_CURRENT = 1u << 5,        // battery current limit reduces power
  LIM_TEMP_HALF = 1u << 6,      // controller hot: half power
  LIM_STALL_L = 1u << 8,        // a left wheel stalled: left side held at 0 until its command is 0
  LIM_STALL_R = 1u << 9,
  LIM_SLIP_L = 1u << 10,        // left wheels turn at very different speeds
  LIM_SLIP_R = 1u << 11,
  LIM_REVERSE_L = 1u << 12,     // left side waiting to change direction (ramp, pause, wheels stop)
  LIM_REVERSE_R = 1u << 13,
};
enum : uint16_t {
  IN_ESTOP = 1 << 0, IN_BUMPER_FRONT = 1 << 1, IN_BUMPER_REAR = 1 << 2, IN_PANEL_BUTTON = 1 << 3,
  IN_OFF_BUTTON = 1 << 4, IN_RC_ALIVE = 1 << 5, IN_RC_ARM = 1 << 6, IN_RC_OVERRIDE = 1 << 7,
  IN_RC_LIGHT = 1 << 8, IN_PAD_CONNECTED = 1 << 9, IN_PAD_DEADMAN = 1 << 10, IN_PANEL_OK = 1 << 11,
};
enum : uint8_t { SIDE_BRAKE = 0x01, SIDE_FWD = 0x02, SIDE_STALL = 0x04, SIDE_SLIP = 0x08, SIDE_REVERSING = 0x10 };
enum : uint8_t { IMU_OK = 0x01, IMU_STATIONARY = 0x02, IMU_TILT = 0x04 };
enum : uint8_t { MAG_OK = 0x01, MAG_CALIBRATED = 0x02, MAG_DISTURBED = 0x04, MAG_CALIBRATING = 0x08 };
enum : uint8_t {
  GNSS_ENABLED = 0x01, GNSS_DATA = 0x02, GNSS_FIX_FRESH = 0x04, GNSS_FENCE_SET = 0x08,
  GNSS_OUTSIDE = 0x10, GNSS_HOME_SET = 0x20,
};

struct __attribute__((packed)) TelemPayload {
  // status
  uint32_t telem_index;      // +1 per telemetry cycle since boot (same for all subscribers)
  uint32_t uptime_ms;
  uint32_t period_us;        // time since the previous cycle (the averaging interval)
  uint8_t  state;            // RoverState
  uint8_t  mode;             // OpMode
  uint8_t  src;              // DriveSrc
  uint8_t  flags;            // TF_*
  uint32_t faults;           // F_* (types.h)
  uint32_t inhibit;          // INH_*
  uint32_t limits;           // LIM_*
  uint16_t inputs;           // IN_*
  uint16_t shutdown_left_s;  // 0xFFFF = no shutdown running
  uint64_t echo_time_us;     // header.time_us of the last packet received from this subscriber
  uint64_t echo_rx_us;       // ESP32 time when that packet arrived
  // last command from the Pi
  uint16_t last_cmd_seq;
  uint8_t  cmd_mode;         // its drive_mode
  uint8_t  cmd_flags;        // its flags
  uint32_t cmd_age_ms;       // 0xFFFFFFFF = none since boot
  float    side_target[2];   // after conversion and limits, before the ramp, normalized
  float    side_out[2];      // ramped output, normalized, signed
  uint8_t  side_flags[2];    // SIDE_*
  uint16_t reserved1;
  // wheels: FL RL FR RR
  int32_t  ticks[4];         // speed pulses since boot, signed by the commanded direction
  float    wheel_speed[4];   // m/s, filtered
  float    duty[4];          // PWM duty 0..1
  uint32_t wheel_age_us;     // age of ticks/odometry (control cycle)
  // odometry on the ESP32: wheel distance + gyro yaw, frame "odom" (x forward at start, y left)
  float    odom_x, odom_y;   // m
  float    odom_yaw;         // rad, -pi..pi
  float    odom_v;           // m/s forward
  float    odom_w;           // rad/s, counter-clockwise positive
  float    odom_dist;        // m driven since boot (sum of |distance|)
  uint16_t odom_resets;      // +1 on every ACT_RESET_ODOM
  uint8_t  imu_flags;        // IMU_*
  uint8_t  mag_flags;        // MAG_*
  // IMU, rover frame: X forward, Y left, Z up
  float    accel[3];         // m/s², mean over this cycle (gravity included: level = 0, 0, +9.81)
  float    gyro[3];          // rad/s, mean over this cycle, bias removed
  float    roll, pitch;      // rad, ESP32 filter (REP-103: roll + = left side up, pitch + = nose down)
  float    yaw_gyro;         // rad, integrated gyro Z since boot, continuous (not wrapped)
  float    gyro_bias[3];     // rad/s, bias being removed (boot calibration + tracking at standstill)
  float    imu_temp;         // °C
  uint32_t imu_samples;      // IMU readings since boot
  uint32_t imu_age_us;       // age of the newest IMU reading
  // compass
  float    heading;          // rad, from true north, clockwise (compass convention), NaN = no compass
  float    mag_yaw_enu;      // rad, same as yaw in ENU: pi/2 - heading, -pi..pi
  float    mag_h;            // horizontal field after calibration, µT
  float    mag_raw[3];       // µT, chip axes, uncorrected
  uint32_t mag_age_us;
  uint32_t reserved2;
  // GNSS
  double   lat, lon;         // degrees WGS84, NaN = never had a fix
  float    alt_msl;          // m above mean sea level
  float    geoid_sep;        // m; ellipsoid height = alt_msl + geoid_sep (NaN unknown)
  float    gnss_speed;       // m/s over ground
  float    gnss_course;      // rad, true north, clockwise
  float    hdop;
  uint32_t fix_age_ms;       // age of lat/lon, 0xFFFFFFFF = never
  uint16_t fix_count;        // +1 per new position from the receiver
  uint8_t  fix;              // 0 none, 1 GPS, 2 DGPS/SBAS, 4 RTK fixed, 5 RTK float, 6 estimated
  uint8_t  sats;
  uint8_t  gnss_flags;       // GNSS_*
  uint8_t  reserved3[3];
  float    home_dist;        // m, NaN = no home
  // battery and temperatures
  float    vbat;             // V
  float    current;          // A, positive = discharging (NaN without the current monitor)
  float    power;            // W
  float    soc;              // 0..1, NaN unknown
  float    used_ah, used_wh; // since power-up
  float    temps[4];         // °C: left controller, right controller, battery, ambient; NaN = no sensor
  float    cpu_temp;         // °C, ESP32 chip
  // outputs and inputs
  uint16_t aux_state;        // applied: bit 0 contactor, 1 Pi, 2 LiDAR, 3 light, 4 aux 1, 5 aux 2
  uint16_t aux_wanted;       // requested by settings, web and Pi
  uint16_t exp_in;           // J18 pin levels
  uint16_t exp_out;          // J18 outputs driven
  float    an[4];            // J19 AN0-AN3, V, NaN = not fitted
  // system and link
  uint32_t free_heap, min_heap;   // bytes, internal RAM
  uint32_t loop_late;        // control cycles started late since boot
  uint32_t loop_max_us;      // worst control period in the last 10 s window
  uint32_t rx_ok, rx_bad;    // client packets accepted / rejected since boot
  uint8_t  last_reject;      // REJ_* of the last rejected packet
  uint8_t  subscribers;
  uint16_t reserved4;
  uint32_t event_seq;        // number of the newest event (MSG_EVENT)
};

static_assert(sizeof(CmdPayload) == 20, "cmd payload");
static_assert(sizeof(PingPayload) == 8, "ping payload");
static_assert(sizeof(ActionPayload) == 12, "action payload");
static_assert(sizeof(AckPayload) == 8, "ack payload");
static_assert(sizeof(NackPayload) == 8, "nack payload");
static_assert(sizeof(EventPayload) == 124, "event payload");
static_assert(sizeof(ConfigPayload) == 336, "config payload");
static_assert(sizeof(TelemPayload) == 400, "telemetry payload");
static_assert((sizeof(ProtoHeader) + offsetof(TelemPayload, lat)) % 8 == 0, "lat aligned");
static_assert((sizeof(ProtoHeader) + offsetof(TelemPayload, echo_time_us)) % 8 == 0, "echo aligned");

// Whole packet sizes
#define PKT_SIZE(P) (sizeof(ProtoHeader) + sizeof(P) + PROTO_TRAILER)

static inline uint16_t crc16_ccitt(const uint8_t *d, size_t n) {
  uint16_t crc = 0xFFFF;
  while (n--) {
    crc ^= (uint16_t)(*d++) << 8;
    for (int i = 0; i < 8; i++)
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}

// CRC-32 (IEEE, as zlib.crc32) for cfg_hash
static inline uint32_t crc32_ieee(const uint8_t *d, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  while (n--) {
    c ^= *d++;
    for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
  }
  return ~c;
}
