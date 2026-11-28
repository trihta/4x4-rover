#pragma once
// Settings tuned on the bench and stored in flash (NVS). Edited in the web UI.
#include <Arduino.h>

struct Settings {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  // controllers
  bool invertLeft, invertRight, dirFwdHigh, brakeOnHigh, pwmInvert;
  float trim[4];
  // driving
  float maxDuty, turnCap, accel, decel, steerGain;
  // speed control
  bool speedCtl;
  float kp, ki, ppr, maxPps, wheelDiam;
  // battery
  uint8_t cells, chem;
  float capacity, cellWarn, cellCutoff, cellResume, shuntMohm, divider, maxAmps;
  // safety
  bool requireRc;
  bool stallCheck;
  float tiltLimit, stallS, tempWarn, tempLimit, tempCutoff, batTempMax;
  // power
  uint16_t motorsOffS, piWaitS;
  uint8_t auxBoot;
  uint16_t expDir;   // expansion header J18: bit 1 = input with pull-up, 0 = output
  // panel and web
  bool sh1106;
  uint8_t webMode;
  char webPass[24];
  // Wi-Fi hotspot
  bool apEnabled;
  char apSsid[24];
  char apPass[24];
};

enum SettingType : uint8_t { T_BOOL, T_FLOAT, T_U8, T_U16, T_PASS, T_STR };   // T_PASS and T_STR are char[24]

struct SettingDesc {
  const char *key;
  const char *label;
  const char *group;
  uint8_t type;
  uint16_t offset;
  float min, max;
};

extern const SettingDesc SETTINGS[];
extern const size_t SETTINGS_COUNT;

void settingsDefaults(Settings &s);
// Returns false when defaults were used (first boot or layout change).
bool settingsLoad(Settings &s);
void settingsSave(const Settings &s);
// Sets one field from text. Returns false for an unknown key.
bool settingsSetField(Settings &s, const char *key, const char *value);
// JSON array describing every setting with its current value.
String settingsJson(const Settings &s);
