#pragma once
// Plain enums and constants shared by the firmware and the PC unit tests.
// No Arduino or FreeRTOS here.
#include <stdint.h>

enum OpMode : uint8_t { MODE_STANDALONE = 0, MODE_RC = 1, MODE_PI = 2 };
enum DriveSrc : uint8_t { SRC_NONE = 0, SRC_RC = 1, SRC_PI = 2, SRC_WEB = 3, SRC_PAD = 4 };
enum RoverState : uint8_t {
  ST_DISARMED = 0, ST_RC = 1, ST_PI = 2, ST_WEB = 3, ST_FAILSAFE = 4,
  ST_LOWBAT = 5, ST_ESTOP = 6, ST_TILT = 7, ST_SHUTDOWN = 8, ST_PAD = 9, ST_TEST = 10,
};
static const int STATE_COUNT = 11;
static const int SRC_COUNT = 5;

// Fault bits (same numbering as the Pi protocol)
enum : uint32_t {
  F_RC_LOST      = 1u << 0,
  F_PI_LOST      = 1u << 1,
  F_WEB_LOST     = 1u << 2,
  F_BAT_WARN     = 1u << 3,
  F_BAT_CUTOFF   = 1u << 4,
  F_NEED_REARM   = 1u << 5,
  F_NO_BATTERY   = 1u << 6,
  F_ETH_DOWN     = 1u << 7,
  F_ESTOP        = 1u << 8,
  F_TILT         = 1u << 9,
  F_STALL_FL     = 1u << 10,   // + wheel index
  F_SLIP_L       = 1u << 14,   // + side index
  F_TEMP_WARN    = 1u << 16,
  F_TEMP_LIMIT   = 1u << 17,
  F_TEMP_CUTOFF  = 1u << 18,
  F_BUMPER       = 1u << 19,
  F_IMU_MISSING  = 1u << 20,
  F_INA_MISSING  = 1u << 21,
  F_PANEL_MISSING= 1u << 22,
  F_ADS_MISSING  = 1u << 23,
  F_BAT_COLD     = 1u << 24,
  F_SHUTDOWN     = 1u << 25,
  F_CUR_LIMIT    = 1u << 26,   // battery current limit is reducing power
  F_J10_MISMATCH = 1u << 27,   // J10 set to Pololu but a GNSS module is talking on it
  F_GEOFENCE     = 1u << 28,   // outside the geofence
  F_GNSS_NOFIX   = 1u << 29,   // GNSS fitted but no fix
  F_LOG_CARD     = 1u << 30,   // SD card chosen for logs but missing, full or failing
  F_PAD_LOST     = 1u << 31,   // gamepad link lost while armed
};
static const int FAULT_COUNT = 32;
// Faults written to the fault log when they appear
static const uint32_t F_LOGGED = F_BAT_CUTOFF | F_ESTOP | F_TILT | (0xFu << 10) | (0x3u << 14) |
                                 F_TEMP_LIMIT | F_TEMP_CUTOFF | F_BUMPER | F_IMU_MISSING |
                                 F_INA_MISSING | F_ADS_MISSING | F_RC_LOST | F_PI_LOST |
                                 F_J10_MISMATCH | F_GEOFENCE | F_LOG_CARD | F_PAD_LOST;

// Aux channels
enum : uint8_t { AUX_MOTORS = 0, AUX_PI = 1, AUX_LIDAR = 2, AUX_LIGHT = 3, AUX_1 = 4, AUX_2 = 5, AUX_COUNT = 6 };
// Channels the Pi or a drive-level API key may never switch, whatever auxPi says
static const uint16_t AUX_PROTECTED = (1 << AUX_MOTORS) | (1 << AUX_PI);
