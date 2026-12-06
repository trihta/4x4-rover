#pragma once
// Settings tuned on the bench and stored in flash (NVS). Edited in the web UI.
// API keys, the paired gamepad, the geofence and the UDP secret are stored
// separately, so a settings reset doesn't remove them.
#include <Arduino.h>

static const int AUX_NAME_LEN = 16;   // 15 characters + terminator

struct Settings {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  // controllers
  bool invertLeft, invertRight, dirFwdHigh, brakeOnHigh;
  bool logIdle;                // record telemetry while parked (1/s); was pwmInvert, same place in flash
  float trim[4];
  // driving
  float maxDuty, turnCap, accel, decel, steerGain;
  float motorVolts;            // motor rating; output capped at motorVolts / battery volts (0 = off)
  // speed control
  bool speedCtl;
  float kp, ki, ppr, maxPps, wheelDiam;
  // battery
  uint8_t cells, chem;
  float capacity, cellWarn, cellCutoff, cellResume, shuntMohm, divider, maxAmps;
  float ntcB;                  // NTC beta value
  // safety
  bool requireRc;
  bool stallCheck;
  float tiltLimit, stallS, tempWarn, tempLimit, tempCutoff, batTempMax;
  // power
  uint16_t motorsOffS, piWaitS;
  uint8_t j10Mode;             // carrier J10: 0 off, 1 Pololu power switch, 2 GNSS
  // aux outputs (bit per channel)
  uint8_t auxBoot, auxPi, auxLowOff;
  char auxName[6][AUX_NAME_LEN];
  uint16_t expDir;             // expansion header J18: bit 1 = input with pull-up, 0 = output
  // panel and web
  bool sh1106;
  uint8_t webMode;
  char webPass[24];
  // logging
  uint8_t logStore;            // 0 internal flash, 1 SD card, 2 both, 3 off
  // network: Ethernet
  bool ethDhcp;
  uint32_t ethIp, ethMask, ethGw, ethDns;
  // network: Wi-Fi
  uint8_t wifiMode;            // 0 off, 1 hotspot, 2 join a network, 3 join with hotspot fallback
  char apSsid[33];
  char apPass[64];
  uint8_t apChannel;
  char staSsid[33];
  char staPass[64];
  bool staDhcp;
  uint32_t staIp, staMask, staGw, staDns;
  uint16_t fallbackS;
  uint8_t txPower;             // dBm
  // network: shared
  char hostname[24];
  uint16_t udpPort, httpPort;
  bool udpKey;                 // UDP commands must carry a signature (protocol v3)
  // GNSS
  uint8_t fenceAction;         // 0 off, 1 slow down, 2 stop
  float fenceSlow;             // speed limit outside the fence (0-1)
  bool fixLostStop;
  // gamepad
  bool padEnabled;
  float padNormal, padSlow;    // speed limits without boost and in slow mode (0-1)
  // v6: reversing and stopping (appended; v5 settings are carried over)
  uint16_t revPauseMs;         // standstill pause before the direction pin flips
  bool revWaitStop;            // with wheel pulses: reverse only once the wheels have stopped
  bool softBrake;              // with wheel pulses: when the stick is released, brake only once slow
  // v7: compass (QMC5883L on the GNSS module); appended, older settings are carried over
  uint8_t magMount;            // 0 arrow forward, 1 right, 2 back, 3 left
  bool magFlip;                // module mounted upside down
  float magDecl;               // magnetic declination, degrees, east positive
  float magOffX, magOffY;      // hard-iron offsets, µT (chip axes)
  float magSclX, magSclY;      // soft-iron scale per axis
  float magR;                  // calibrated horizontal field, µT (0 = not calibrated)
  // v8: web page
  char statusCards[64];        // Status tab layout: card ids in order, ":w" = full width; missing = hidden
  // v9: IMU (GY-521 on J17) lies chip side down: turned 180 deg about its pin row
  bool imuFlip;
  // v10: controller brake fades in over this time (PWM on the brake pins); 0 = at once
  float brakeRampS;
  // v11: which way the GY-521's X arrow points on the rover (0 forward, 1 right, 2 back, 3 left)
  uint8_t imuMount;
};

// SettingType: T_STR and T_PASS are char buffers of (max + 1) bytes, min = shortest
// accepted length. T_IP is a uint32 shown as a dotted address. T_SEL is a uint8
// chosen from the '|'-separated labels in opts.
enum SettingType : uint8_t { T_BOOL, T_FLOAT, T_U8, T_U16, T_PASS, T_STR, T_IP, T_SEL };

// SettingDesc flags
enum : uint8_t {
  SF_HIDDEN = 1,     // edited elsewhere in the UI (aux table), not in the Settings tab
  SF_NET = 2,        // network: only changed through the Network tab's test-then-keep
  SF_REBOOT = 4,     // takes effect after a restart
};

struct SettingDesc {
  const char *key;
  const char *label;
  const char *group;
  uint8_t type;
  uint16_t offset;
  float min, max;
  uint8_t flags;
  const char *opts;
};

extern const SettingDesc SETTINGS[];
extern const size_t SETTINGS_COUNT;

void settingsDefaults(Settings &s);
// Network defaults only (used by the network reset).
void settingsNetDefaults(Settings &s);
// Returns false when defaults were used (first boot or layout change).
bool settingsLoad(Settings &s);
// Stored blob to settings (upgrading older layouts); false = defaults used.
bool settingsFromBlob(const void *blob, size_t len, Settings &s, bool &migrated);
void settingsTerminateStrings(Settings &s);
void settingsSave(const Settings &s);
const SettingDesc *settingsFind(const char *key);
// Sets one field from text. Returns false for an unknown key or a value that
// wasn't accepted (the field is then unchanged).
bool settingsSetField(Settings &s, const char *key, const char *value);
// Text form of one field (passwords give "" ).
String settingsValue(const Settings &s, const SettingDesc &d);
// JSON array describing every setting with its current value.
String settingsJson(const Settings &s);
// Same settings as JSON object key -> value, passwords left out (for the support bundle).
String settingsDump(const Settings &s);
// Escape text for a JSON string (no surrounding quotes).
String jsonEsc(const char *s);
