#pragma once
// Recorder formats: the telemetry record (one per sample, binary in the
// internal flash, CSV on the SD card and in downloads), the crash file header
// and the event message. No Arduino here: also used by the PC unit tests.
#include <stddef.h>
#include <stdint.h>

struct __attribute__((packed)) TelRec {
  uint32_t unix;        // 0 = clock not set
  uint32_t powered;     // lifetime powered seconds
  uint32_t upMs;        // uptime
  uint16_t vbat_cv;     // 0.01 V
  int16_t  cur_ca;      // 0.01 A
  uint8_t  soc, state, src, mode;   // soc 255 = unknown
  int8_t   temp[4];     // C, -128 none
  int16_t  roll_cd, pitch_cd;
  int16_t  out[4];      // per mille, signed
  int16_t  pps[4];
  uint16_t aux;
  uint32_t faults;
  int32_t  lat_e7, lon_e7;
  uint16_t speed_cms;
  uint8_t  fix, sats;
  // format 2 (2.9.2): what was asked, brakes, heading, more GNSS, memory
  int8_t   inX, inY;      // driver input, percent; inX -128 = none (Pi drives by side targets)
  int8_t   tgt[2];        // side targets before ramping, percent
  uint8_t  flags;         // TF_* bits
  uint16_t hdg_dd;        // compass heading, 0.1 degree; 0xFFFF = none
  int16_t  yaw_ds;        // yaw rate, 0.1 deg/s (IMU)
  int16_t  alt_m;         // GNSS altitude, m
  uint8_t  hdop_d;        // GNSS HDOP x10, 255 = none
  uint16_t heapKB;        // free internal RAM, KB
  // format 3 (2.9.4)
  uint16_t loop_ds;       // worst control-loop period since the previous record, 0.1 ms (nominal 10 ms)
};
static_assert(sizeof(TelRec) == 78, "TelRec size");

enum : uint8_t { RF_BRAKE_L = 1, RF_BRAKE_R = 2, RF_BRAKE_REQ = 4, RF_CUT = 8, RF_ARMED = 16, RF_HDG_OK = 32 };

// Record format of the files in /tl and /cr. A different format on the flash
// (older firmware) is cleared at start-up, because the records no longer line up.
#define TEL_FORMAT "3"

struct __attribute__((packed)) CrashHead {
  uint32_t magic;       // 'RVCR'
  uint16_t version, count;
  uint32_t unix, powered;
  char reason[40];
};
static const uint32_t CRASH_MAGIC = 0x52435652;
static const uint16_t CRASH_VERSION = 3;   // matches TEL_FORMAT (record layout)

struct EventMsg {
  uint32_t ms, powered, unix;
  char type[10];
  char text[100];
};

// "YYYY-MM-DD hh:mm:ss" UTC, or "" when unix is 0.
void isoTime(uint32_t unix, char *out, size_t n);

// CSV. A line always ends with '\n'; the return value is its length, or 0 if
// it did not fit (TEL_CSV_MAX / EV_CSV_MAX are always enough).
static const size_t TEL_CSV_MAX = 512, EV_CSV_MAX = 200;
const char *telCsvHeader();
size_t telCsvLine(const TelRec &r, char *out, size_t cap);
const char *evCsvHeader();
size_t evCsvLine(const EventMsg &e, char *out, size_t cap);
