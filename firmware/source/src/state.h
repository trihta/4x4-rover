#pragma once
// Shared state between tasks. Lock with Guard{} for every read or write,
// keep the critical section short, copy out what you need.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "settings.h"

#include "types.h"
#include "names.h"


struct SensorData {
  bool imuOk = false, inaOk = false, adsOk = false, panelOk = false;
  float roll = 0, pitch = 0;            // degrees
  float ax = 0, ay = 0, az = 1;         // g
  float gx = 0, gy = 0, gz = 0;         // deg/s, bias removed
  // for the Pi link: running integrals, so the net task can average over its own interval
  double gyroInt[3] = {0, 0, 0};        // rad, integral of the gyro (bias removed) since boot
  double accInt[3] = {0, 0, 0};         // m/s, integral of the acceleration since boot
  uint32_t imuSamples = 0;              // IMU readings since boot
  int64_t imuUs = 0;                    // esp_timer time of the newest reading (0 = none yet)
  float gyroBias[3] = {0, 0, 0};        // deg/s removed (boot calibration + tracking at standstill)
  float imuTemp = NAN;                  // °C
  bool imuStationary = false;           // standstill: gyro bias being tracked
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
  int64_t magUs = 0;                    // esp_timer time of the newest compass reading
  float calSpan[2] = {0, 0};            // calibration in progress: X and Y span so far, µT
  char magMsg[96] = "";                 // result of the last calibration
  uint32_t faults = 0;
};

// Compass calibration requests from the web server to the sensor task
enum : uint8_t { MAGCMD_NONE = 0, MAGCMD_START, MAGCMD_FINISH, MAGCMD_CANCEL, MAGCMD_CLEAR };
extern volatile uint8_t g_magCmd;

struct PiInput {
  bool valid = false;
  uint32_t ms = 0;                   // last valid MSG_CMD
  uint16_t seq = 0;
  uint32_t session = 0;              // client that sent it
  uint8_t mode = 0;                  // DRIVE_NORMALIZED or DRIVE_VELOCITY
  float left = 0, right = 0;         // -1..1 or m/s
  uint8_t flags = 0;                 // CMD_*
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
  bool homeSet = false;
  float geoidSep = NAN;              // m, ellipsoid height = alt + geoidSep
  uint16_t fixCount = 0;             // +1 per new position
};

// Output test (web page, Drive tab): fixed values for the motor driver
// signals, with interlocks in the control task. The page refreshes it; it
// ends 1 s after the last refresh.
struct OutTest {
  bool active = false;
  uint32_t ms = 0;                     // last refresh from the page
  float pwm[4] = {0, 0, 0, 0};         // asked, 0..1 of the max duty (FL RL FR RR)
  bool rev[2] = {false, false};        // asked direction per side (L R): reverse
  bool brake[2] = {true, true};        // asked brake per side
  // applied by the control task
  float duty[4] = {0, 0, 0, 0};        // real PWM duty, 0..1 of full
  bool dirHigh[2] = {false, false}, brakeHigh[2] = {true, true};   // pin levels
  bool revNow[2] = {false, false};     // direction in force
  bool brakeNow[2] = {true, true};     // brake in force
  uint16_t held = 0;                   // OT_HELD_* bits
};
enum : uint16_t {
  OT_PWM_BRAKE = 1 << 0,   // bits 0-3: that wheel's PWM held at 0 because its brake is on
  OT_DIR_WAIT = 1 << 4,    // bits 4-5: that side's direction change waits until it is at rest
  OT_SAFETY = 1 << 8,      // E-stop, tilt, low battery, temperature, shutdown or update: all safe
  OT_STALL = 1 << 9,       // bits 9-12: wheel stopped, no speed pulses with a battery connected
  OT_POWER = 1 << 13,      // PWM waits: motor power (precharge, contactor) is still coming on
};

struct DriveData {
  uint8_t state = ST_DISARMED, mode = MODE_RC, src = SRC_NONE;
  bool armed = false;
  bool testActive = false;          // output test running (motor power may be on)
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
  // control loop timing (µs). Nominal period 1/CONTROL_HZ. "Late" = a cycle
  // started more than 1.5 periods after the previous one.
  uint32_t loopPeriodUs = 0, loopWorkUs = 0;          // last cycle
  uint32_t loopPeriodMaxUs = 0, loopWorkMaxUs = 0;    // worst in the last full 10 s window
  uint32_t loopPeriodMaxBootUs = 0, loopWorkMaxBootUs = 0;
  uint32_t loopLate = 0;                              // late cycles since power-up
  uint32_t loopPeriodMaxRecUs = 0;                    // worst since the recorder last took it (it resets this)
  // for the Pi link
  int64_t cycleUs = 0;              // esp_timer time of this control cycle
  uint32_t inhibit = 0;             // INH_* (protocol.h): why Pi commands don't move the rover
  uint32_t limits = 0;              // LIM_*: what changes the command now
  uint8_t sideFlags[2] = {0, 0};    // SIDE_*
  bool motorsReady = false;         // contactor closed and controllers booted
  // odometry: wheel distance + gyro yaw
  float odomX = 0, odomY = 0, odomYaw = 0;   // m, m, rad (-pi..pi)
  float odomV = 0, odomW = 0;                // m/s, rad/s
  float odomDist = 0;                        // m, sum of |distance|
  uint16_t odomResets = 0;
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
  bool clockSet = false;              // real time known (browser, internet, GNSS or the Pi)
  uint32_t bootId = 0;                // random at every start (Pi link session id)
  uint16_t shutdownLeftS = 0xFFFF;    // shutdown running: seconds until power is cut
  bool beepReq = false;               // the Pi asked for a beep (system task)
  bool odomResetReq = false;          // the Pi asked to zero the odometry (control task)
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
  OutTest otest;
};

extern Shared g;
extern SemaphoreHandle_t gMutex;
extern SemaphoreHandle_t i2cMutex;
extern volatile bool g_i2cOff;     // I2C bus faulty or switched off for a test: every helper returns false

struct Guard {
  Guard() { xSemaphoreTake(gMutex, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(gMutex); }
};

inline uint32_t allFaults(const Shared &s) {
  return s.drv.faults | s.sens.faults | s.sys.faults;
}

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
