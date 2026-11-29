#pragma once
// Shared state between tasks. Lock with Guard{} for every read or write,
// keep the critical section short, copy out what you need.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "settings.h"

enum OpMode : uint8_t { MODE_STANDALONE = 0, MODE_RC = 1, MODE_PI = 2 };
enum DriveSrc : uint8_t { SRC_NONE = 0, SRC_RC = 1, SRC_PI = 2, SRC_WEB = 3, SRC_PAD = 4 };
enum RoverState : uint8_t {
  ST_DISARMED = 0, ST_RC = 1, ST_PI = 2, ST_WEB = 3, ST_FAILSAFE = 4,
  ST_LOWBAT = 5, ST_ESTOP = 6, ST_TILT = 7, ST_SHUTDOWN = 8, ST_PAD = 9,
};
static const int STATE_COUNT = 10;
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

struct SensorData {
  bool imuOk = false, inaOk = false, adsOk = false, panelOk = false;
  float roll = 0, pitch = 0;            // degrees
  float ax = 0, ay = 0, az = 1;         // g
  float gx = 0, gy = 0, gz = 0;         // deg/s
  float vbat = 0, current = 0, power = 0;
  bool vbatValid = false;
  float temp[4] = {0, 0, 0, 0};         // 0 left ctrl, 1 right ctrl, 2 battery, 3 ambient
  bool tempOk[4] = {false, false, false, false};
  bool btn = false;
  bool offBtn = false;                  // OFF button (carrier Rev 3)
  uint8_t panelMode = MODE_RC;
  bool anOk = false;                    // second ADS1115 (0x49)
  float an[4] = {0, 0, 0, 0};           // volts on J19 AN0-AN3
  bool expOk = false;                   // expansion MCP23017 (0x21)
  uint16_t expIn = 0xFFFF, expDir = 0xFFFF, expOut = 0;
  bool bumperFront = false, bumperRear = false;
  // compass
  bool magOk = false;                   // QMC5883L found
  bool magCalibrating = false;
  float magRaw[3] = {0, 0, 0};          // µT, chip axes, uncorrected
  float heading = 0;                    // degrees from true north (declination added), 0-360
  float magH = 0;                       // horizontal field after calibration, µT
  bool magDisturbed = false;            // field differs >25 % from the calibrated one: heading unreliable
  float calSpan[2] = {0, 0};            // calibration in progress: X and Y span so far, µT
  char magMsg[96] = "";                 // result of the last calibration
  uint32_t faults = 0;
};

// Compass calibration requests from the web server to the sensor task
enum : uint8_t { MAGCMD_NONE = 0, MAGCMD_START, MAGCMD_FINISH, MAGCMD_CANCEL, MAGCMD_CLEAR };
extern volatile uint8_t g_magCmd;

struct PiInput {
  bool valid = false;
  uint32_t ms = 0;
  uint16_t seq = 0;
  int16_t left = 0, right = 0;
  uint8_t flags = 0;
  bool shutdownAck = false;
};

struct WebInput {
  bool valid = false;
  uint32_t ms = 0;
  float x = 0, y = 0;
  bool brake = false;     // brake held (space bar)
  uint8_t armEvent = 0;   // 1 arm, 2 disarm; consumed by the control task
};

// Gamepad (Xbox Wireless Controller over Bluetooth LE), written by the pad task
struct PadInput {
  bool connected = false;
  uint32_t ms = 0;                   // last report
  float lx = 0, ly = 0, rx = 0, ry = 0;   // -1..1, up and right positive
  float lt = 0, rt = 0;              // 0..1
  uint32_t buttons = 0;              // PAD_* bits
  uint8_t armEvent = 0;              // 1 arm (A held 1 s), 2 disarm (B); consumed by the control task
  bool slow = false;                 // Y toggles
  uint8_t battery = 255;             // %, 255 unknown
  char name[24] = "";
};
enum : uint32_t {
  PAD_A = 1u << 0, PAD_B = 1u << 1, PAD_X = 1u << 2, PAD_Y = 1u << 3, PAD_LB = 1u << 4, PAD_RB = 1u << 5,
  PAD_VIEW = 1u << 6, PAD_MENU = 1u << 7, PAD_XBOX = 1u << 8, PAD_LS = 1u << 9, PAD_RS = 1u << 10,
  PAD_SHARE = 1u << 11,
};

// GNSS receiver on J10 (or position from the Pi later)
struct GnssData {
  bool running = false;              // GNSS reading started (J10 was set to GNSS at boot)
  bool active = false;               // J10 set to GNSS and data arriving
  uint32_t ms = 0;                   // last position
  uint32_t baud = 0;
  uint8_t fix = 0;                   // 0 none, 1 GPS, 2 DGPS, 4 RTK fixed, 5 RTK float, 6 estimated
  uint8_t sats = 0;
  float hdop = 99;
  double lat = 0, lon = 0;           // degrees
  float alt = 0;                     // m
  float speed = 0;                   // m/s
  float course = 0;                  // degrees, 0 north
  bool fenceSet = false, outside = false;
  float homeDist = -1;               // m, -1 = no home
};

struct DriveData {
  uint8_t state = ST_DISARMED, mode = MODE_RC, src = SRC_NONE;
  bool armed = false;
  uint32_t lastArmedMs = 0;
  float sideOut[2] = {0, 0};
  bool sideBrake[2] = {true, true};
  float duty[4] = {0, 0, 0, 0};
  float pps[4] = {0, 0, 0, 0};
  int32_t ticks[4] = {0, 0, 0, 0};
  bool driving = false;
  bool rcLight = false;
  bool rcAlive = false;
  uint32_t rcFrames = 0, rcErrors = 0;
  uint16_t rcCh[14] = {0};          // raw i-BUS channels (us), for the Debug tab
  // what was asked, before ramping (for the recorder and the live data list)
  bool inValid = false;             // a stick / joystick input is in use (not the Pi)
  float inX = 0, inY = 0;           // driver input, steering and throttle, -1..1
  float target[2] = {0, 0};         // side targets after mixing and limits, -1..1
  bool brakeReq = false, cut = false;
  uint32_t faults = 0;
};

struct SysData {
  uint16_t auxWanted = 0;      // requested by boot settings, web and Pi
  uint16_t auxState = 0;       // applied outputs
  uint16_t expWanted = 0;      // expansion header outputs requested by the web or the Pi
  bool precharge = false;      // precharge relay on (motor power-up)
  uint32_t motorsOnSince = 0;
  bool shutdownRequest = false;
  bool shutdownActive = false;
  bool otaActive = false;
  uint8_t webMode = MODE_RC;
  float soc = -1;              // % or -1 unknown
  float usedMah = 0, usedWh = 0;
  bool oledOk = false;         // panel display found
  bool ethUp = false;
  bool wifiUp = false;                // joined a network
  bool j10Mismatch = false;
  bool logCardOk = false;
  bool clockSet = false;              // real time known (browser, internet or GNSS)
  uint32_t faults = 0;
};

struct Stats {
  uint32_t magic;
  uint32_t poweredS, drivingS, boots, estops;
  double odoM, energyWh;
};

struct FaultEntry {
  uint32_t poweredS;
  uint8_t bit;
};

struct FaultLog {
  uint8_t count, head;
  FaultEntry e[32];
};

struct Shared {
  Settings cfg;
  SensorData sens;
  PiInput pi;
  WebInput web;
  DriveData drv;
  SysData sys;
  Stats stats;
  FaultLog log;
  PadInput pad;
  GnssData gnss;
};

extern Shared g;
extern SemaphoreHandle_t gMutex;
extern SemaphoreHandle_t i2cMutex;

struct Guard {
  Guard() { xSemaphoreTake(gMutex, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(gMutex); }
};

inline uint32_t allFaults(const Shared &s) {
  return s.drv.faults | s.sens.faults | s.sys.faults;
}

const char *stateName(uint8_t s);
const char *modeName(uint8_t m);
const char *srcName(uint8_t s);
const char *faultName(int bit);
// Aux channel name from the settings (copies into buf, returns buf)
const char *auxName(int ch, char *buf, size_t n);

// Task entry points
void controlInit();
void controlTask(void *);
void sensorTask(void *);
void netInit();
void netTask(void *);
void systemInit();
void systemTask(void *);
void systemSaveNow();
void logFlush();          // write buffered log records now (before power-off)
void powerLatchInit();
void webTask(void *);
void logInit();
void logTask(void *);
void gnssInit();
void gnssTask(void *);
void padInit();
void padTask(void *);
void wsTask(void *);
void consoleTask(void *);
// Event log (any task; never blocks, drops if the queue is full)
void logEvent(const char *type, const char *fmt, ...);
