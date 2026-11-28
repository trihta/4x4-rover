#pragma once
// UDP protocol between the Raspberry Pi and the ESP32, versions 2 and 3.
// Little-endian, packed, CRC16-CCITT (init 0xFFFF) over all bytes before crc.
// Mirrored in tools/rover_link.py.
//
// The rover answers each subscriber in the version it speaks. Version 3 adds
// an 8-byte signature to commands and pings (first 8 bytes of HMAC-SHA256
// with the UDP secret over all bytes before the tag; zeros when the "UDP
// needs the secret" setting is off) and GNSS fields to telemetry.
#include <stdint.h>
#include <stddef.h>

#define PROTO_MAGIC    0x5652   // bytes 'R','V'
#define PROTO_VERSION  2
#define PROTO_V3       3

enum : uint8_t { MSG_CMD = 1, MSG_TELEM = 2, MSG_PING = 3 };

// Command / ping flags
enum : uint8_t {
  CMD_ENABLE       = 0x01,
  CMD_SHUTDOWN_ACK = 0x04,
};

// Telemetry flags
enum : uint8_t {
  TF_ARMED          = 0x01,
  TF_SHUTDOWN_REQ   = 0x02,
  TF_STANDALONE     = 0x04,
};

// Pi -> ESP32 drive command, 20-50 Hz. 18 bytes.
struct __attribute__((packed)) CmdPacket {
  uint16_t magic;
  uint8_t  version;
  uint8_t  type;       // MSG_CMD
  uint16_t seq;
  int16_t  left;       // -1000..1000, positive = forward
  int16_t  right;
  uint8_t  flags;
  uint8_t  reserved;
  uint16_t aux_mask;   // which aux channels to set
  uint16_t aux_value;  // their new state
  uint16_t crc;
};

// Pi -> ESP32 subscribe without driving, ~1 Hz. 10 bytes.
struct __attribute__((packed)) PingPacket {
  uint16_t magic;
  uint8_t  version;
  uint8_t  type;       // MSG_PING
  uint16_t seq;
  uint8_t  flags;
  uint8_t  reserved;
  uint16_t crc;
};

// ESP32 -> subscribers, TELEMETRY_HZ. 86 bytes.
struct __attribute__((packed)) TelemPacket {
  uint16_t magic;
  uint8_t  version;
  uint8_t  type;          // MSG_TELEM
  uint16_t seq;
  uint8_t  state;
  uint8_t  mode;
  uint8_t  src;
  uint8_t  flags;
  uint32_t faults;
  uint16_t vbat_mv;
  int16_t  current_ca;    // 0.01 A
  uint8_t  soc;           // %, 255 = unknown
  int8_t   temp[4];       // C, -128 = no sensor
  uint8_t  reserved;
  int16_t  roll_cd;       // 0.01 deg
  int16_t  pitch_cd;
  int16_t  accel_mg[3];
  int16_t  gyro_dds[3];   // 0.1 deg/s
  int16_t  out[4];        // -1000..1000 per wheel
  int32_t  ticks[4];
  int16_t  pps[4];
  uint16_t aux_state;
  uint32_t uptime_ms;
  uint32_t powered_s;     // lifetime work time
  uint16_t last_cmd_seq;
  uint16_t crc;
};

// ---- version 3
struct __attribute__((packed)) CmdPacketV3 {
  uint16_t magic;
  uint8_t  version;    // 3
  uint8_t  type;       // MSG_CMD
  uint16_t seq;
  int16_t  left;
  int16_t  right;
  uint8_t  flags;
  uint8_t  reserved;
  uint16_t aux_mask;
  uint16_t aux_value;
  uint8_t  tag[8];
  uint16_t crc;
};

struct __attribute__((packed)) PingPacketV3 {
  uint16_t magic;
  uint8_t  version;    // 3
  uint8_t  type;       // MSG_PING
  uint16_t seq;
  uint8_t  flags;
  uint8_t  reserved;
  uint8_t  tag[8];
  uint16_t crc;
};

struct __attribute__((packed)) TelemPacketV3 {
  uint8_t  v2[84];        // a version-2 telemetry packet without its crc (version byte = 3)
  int32_t  lat_e7;        // degrees x 1e7
  int32_t  lon_e7;
  int16_t  alt_dm;        // 0.1 m
  uint16_t speed_cms;     // cm/s
  uint16_t course_cd;     // 0.01 deg
  uint8_t  fix;           // 0 none, 1 GPS, 2 DGPS, 4 RTK fixed, 5 RTK float
  uint8_t  sats;
  uint16_t hdop_c;        // 0.01
  uint8_t  gnss_flags;    // bit 0 fence set, bit 1 outside, bit 2 data arriving
  uint8_t  pad;           // gamepad: bit 0 connected, bit 1 dead-man held, bit 2 slow mode
  uint16_t crc;
};

static_assert(sizeof(CmdPacket) == 18, "CmdPacket size");
static_assert(sizeof(CmdPacketV3) == 26, "CmdPacketV3 size");
static_assert(sizeof(PingPacketV3) == 18, "PingPacketV3 size");
static_assert(sizeof(TelemPacketV3) == 106, "TelemPacketV3 size");
static_assert(sizeof(PingPacket) == 10, "PingPacket size");
static_assert(sizeof(TelemPacket) == 86, "TelemPacket size");

static inline uint16_t crc16_ccitt(const uint8_t *d, size_t n) {
  uint16_t crc = 0xFFFF;
  while (n--) {
    crc ^= (uint16_t)(*d++) << 8;
    for (int i = 0; i < 8; i++)
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}
