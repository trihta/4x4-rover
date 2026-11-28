#pragma once
// Shared state between tasks. Lock with Guard{} for every read or write,
// keep the critical section short, copy out what you need.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "settings.h"

enum OpMode : uint8_t { MODE_STANDALONE = 0, MODE_RC = 1, MODE_PI = 2 };
enum DriveSrc : uint8_t { SRC_NONE = 0, SRC_RC = 1, SRC_PI = 2, SRC_WEB = 3 };
enum RoverState : uint8_t {
  ST_DISARMED = 0, ST_RC = 1, ST_PI = 2, ST_WEB = 3, ST_FAILSAFE = 4,
  ST_LOWBAT = 5, ST_ESTOP = 6, ST_TILT = 7, ST_SHUTDOWN = 8,
};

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
};
static const int FAULT_COUNT = 27;
// Faults written to the fault log when they appear
static const uint32_t F_LOGGED = F_BAT_CUTOFF | F_ESTOP | F_TILT | (0xFu << 10) | (0x3u << 14) |
                                 F_TEMP_LIMIT | F_TEMP_CUTOFF | F_BUMPER | F_IMU_MISSING |
                                 F_INA_MISSING | F_ADS_MISSING | F_RC_LOST | F_PI_LOST;

// Aux channels
enum : uint8_t { AUX_MOTORS = 0, AUX_PI = 1, AUX_LIDAR = 2, AUX_LIGHT = 3, AUX_1 = 4, AUX_2 = 5, AUX_COUNT = 6 };
static const uint16_t AUX_PI_ALLOWED = (1 << AUX_LIDAR) | (1 << AUX_LIGHT) | (1 << AUX_1) | (1 << AUX_2);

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
  uint32_t faults = 0;
};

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
  uint8_t armEvent = 0;   // 1 arm, 2 disarm; consumed by the control task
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
  bool ethUp = false;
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
const char *auxName(int ch);

// Task entry points
void controlInit();
void controlTask(void *);
void sensorTask(void *);
void netInit();
void netTask(void *);
void systemInit();
void systemTask(void *);
void systemSaveNow();
void powerLatchInit();
void powerOff();
void webTask(void *);
