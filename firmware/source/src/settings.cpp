#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <stddef.h>

static const uint32_t SETTINGS_MAGIC = 0x52565331;   // "RVS1"
static const uint16_t SETTINGS_VERSION = 4;

#define OFS(member) (uint16_t)offsetof(Settings, member)
#define TRIM(i) (uint16_t)(offsetof(Settings, trim) + sizeof(float) * (i))

const SettingDesc SETTINGS[] = {
  {"invertLeft",  "Invert left side",            "Controllers", T_BOOL,  OFS(invertLeft), 0, 1},
  {"invertRight", "Invert right side",           "Controllers", T_BOOL,  OFS(invertRight), 0, 1},
  {"dirFwdHigh",  "Direction pin high = forward", "Controllers", T_BOOL, OFS(dirFwdHigh), 0, 1},
  {"brakeOnHigh", "Brake pin high = brake on",   "Controllers", T_BOOL,  OFS(brakeOnHigh), 0, 1},
  {"trim0",       "Trim front-left",             "Controllers", T_FLOAT, TRIM(0), 0, 1},
  {"trim1",       "Trim rear-left",              "Controllers", T_FLOAT, TRIM(1), 0, 1},
  {"trim2",       "Trim front-right",            "Controllers", T_FLOAT, TRIM(2), 0, 1},
  {"trim3",       "Trim rear-right",             "Controllers", T_FLOAT, TRIM(3), 0, 1},
  {"maxDuty",     "Max duty (0-1)",              "Driving",     T_FLOAT, OFS(maxDuty), 0.05f, 1},
  {"turnCap",     "Turn-in-place cap (0-1)",     "Driving",     T_FLOAT, OFS(turnCap), 0.05f, 1},
  {"accel",       "Acceleration (per s)",        "Driving",     T_FLOAT, OFS(accel), 0.1f, 10},
  {"decel",       "Deceleration (per s)",        "Driving",     T_FLOAT, OFS(decel), 0.1f, 20},
  {"steerGain",   "RC steering gain",            "Driving",     T_FLOAT, OFS(steerGain), 0.1f, 1},
  {"speedCtl",    "Per-wheel speed control",     "Speed control", T_BOOL, OFS(speedCtl), 0, 1},
  {"kp",          "Kp",                          "Speed control", T_FLOAT, OFS(kp), 0, 5},
  {"ki",          "Ki (per s)",                  "Speed control", T_FLOAT, OFS(ki), 0, 20},
  {"ppr",         "Pulses per wheel revolution", "Speed control", T_FLOAT, OFS(ppr), 1, 10000},
  {"maxPps",      "Top speed (pulses/s)",        "Speed control", T_FLOAT, OFS(maxPps), 10, 100000},
  {"wheelDiam",   "Wheel diameter (mm)",         "Speed control", T_FLOAT, OFS(wheelDiam), 50, 1000},
  {"cells",       "Battery cells (S)",           "Battery",     T_U8,    OFS(cells), 1, 14},
  {"chem",        "Cell type (0 LiPo, 1 Li-ion)", "Battery",    T_U8,    OFS(chem), 0, 1},
  {"capacity",    "Capacity (mAh)",              "Battery",     T_FLOAT, OFS(capacity), 100, 100000},
  {"cellWarn",    "Warn per cell (V)",           "Battery",     T_FLOAT, OFS(cellWarn), 2.8f, 4.2f},
  {"cellCutoff",  "Cutoff per cell (V)",         "Battery",     T_FLOAT, OFS(cellCutoff), 2.8f, 4.0f},
  {"cellResume",  "Resume per cell (V)",         "Battery",     T_FLOAT, OFS(cellResume), 3.0f, 4.2f},
  {"shuntMohm",   "Shunt (mOhm)",                "Battery",     T_FLOAT, OFS(shuntMohm), 0.1f, 100},
  {"divider",     "Backup divider ratio",        "Battery",     T_FLOAT, OFS(divider), 1, 50},
  {"maxAmps",     "Battery current limit (A, 0 = off)", "Battery", T_FLOAT, OFS(maxAmps), 0, 100},
  {"requireRc",   "Require RC in Pi mode",       "Safety",      T_BOOL,  OFS(requireRc), 0, 1},
  {"tiltLimit",   "Tilt limit (deg)",            "Safety",      T_FLOAT, OFS(tiltLimit), 5, 80},
  {"stallCheck",  "Stall detection (needs speed wires)", "Safety", T_BOOL, OFS(stallCheck), 0, 1},
  {"stallS",      "Stall time (s)",              "Safety",      T_FLOAT, OFS(stallS), 0.2f, 10},
  {"tempWarn",    "Controller warn (C)",         "Safety",      T_FLOAT, OFS(tempWarn), 20, 120},
  {"tempLimit",   "Controller half power (C)",   "Safety",      T_FLOAT, OFS(tempLimit), 20, 120},
  {"tempCutoff",  "Controller stop (C)",         "Safety",      T_FLOAT, OFS(tempCutoff), 20, 130},
  {"batTempMax",  "Battery stop (C)",            "Safety",      T_FLOAT, OFS(batTempMax), 20, 80},
  {"motorsOffS",  "Contactor off when parked (s)", "Power",     T_U16,   OFS(motorsOffS), 10, 3600},
  {"piWaitS",     "Pi shutdown wait (s)",        "Power",       T_U16,   OFS(piWaitS), 0, 120},
  {"auxBoot",     "Aux on at boot (bit mask)",   "Power",       T_U8,    OFS(auxBoot), 0, 63},
  {"expDir",      "Expansion J18 pins as inputs (bit mask, 65535 = all inputs)", "Expansion", T_U16, OFS(expDir), 0, 65535},
  {"sh1106",      "Display is SH1106 (1.3 in)",  "Panel",       T_BOOL,  OFS(sh1106), 0, 1},
  {"webMode",     "Mode without panel (0 SA, 1 RC, 2 Pi)", "Panel", T_U8, OFS(webMode), 0, 2},
  {"webPass",     "Web password (- to remove)",  "Web",         T_PASS,  OFS(webPass), 0, 0},
  {"apEnabled",   "Wi-Fi hotspot on (applies after restart)",          "Wi-Fi",       T_BOOL,  OFS(apEnabled), 0, 1},
  {"apSsid",      "Wi-Fi name",                  "Wi-Fi",       T_STR,   OFS(apSsid), 1, 23},
  {"apPass",      "Wi-Fi password (8+ chars)",   "Wi-Fi",       T_PASS,  OFS(apPass), 8, 23},
};
const size_t SETTINGS_COUNT = sizeof(SETTINGS) / sizeof(SETTINGS[0]);

void settingsDefaults(Settings &s) {
  memset(&s, 0, sizeof(s));
  s.magic = SETTINGS_MAGIC;
  s.version = SETTINGS_VERSION;
  s.size = sizeof(Settings);
  s.invertLeft = false;
  s.invertRight = true;
  s.dirFwdHigh = true;
  s.brakeOnHigh = true;
  s.pwmInvert = false;
  for (int i = 0; i < 4; i++) s.trim[i] = 1.0f;
  s.maxDuty = 0.80f;
  s.turnCap = 0.50f;
  s.accel = 1.5f;
  s.decel = 3.0f;
  s.steerGain = 0.8f;
  s.speedCtl = false;
  s.kp = 0.4f;
  s.ki = 1.5f;
  s.ppr = 90;
  s.maxPps = 600;
  s.wheelDiam = 220;
  // 36 V (10S) Li-ion e-bike pack. For the 6S LiPo: cells 6, type 0,
  // capacity 12000, warn 3.60, cutoff 3.50, resume 3.70.
  s.cells = 10;
  s.chem = 1;
  s.capacity = 20000;
  s.cellWarn = 3.45f;
  s.cellCutoff = 3.30f;
  s.cellResume = 3.50f;
  s.shuntMohm = 1.5f;
  s.divider = 21.0f;     // 200 k / 10 k
  s.maxAmps = 30.0f;     // stay below the pack BMS rating
  s.requireRc = true;
  s.tiltLimit = 35;
  s.stallCheck = true;
  s.stallS = 1.5f;
  s.tempWarn = 70;
  s.tempLimit = 80;
  s.tempCutoff = 90;
  s.batTempMax = 55;
  s.motorsOffS = 300;
  s.piWaitS = 15;
  s.auxBoot = 1 << 1;   // Pi on
  s.expDir = 0xFFFF;    // all expansion pins inputs
  s.sh1106 = false;
  s.webMode = 1;        // RC
  s.webPass[0] = 0;
  // Wi-Fi hotspot: name from the chip ID, fixed default password (change it in Settings)
  s.apEnabled = true;
  uint32_t id = (uint32_t)ESP.getEfuseMac();
  snprintf(s.apSsid, sizeof(s.apSsid), "Rover-%04X", (unsigned)(id & 0xFFFF));
  strlcpy(s.apPass, AP_DEFAULT_PASS, sizeof(s.apPass));
}

bool settingsLoad(Settings &s) {
  Preferences p;
  bool ok = false;
  if (p.begin("rover", true)) {
    if (p.getBytesLength("cfg") == sizeof(Settings)) {
      p.getBytes("cfg", &s, sizeof(Settings));
      ok = s.magic == SETTINGS_MAGIC && s.version == SETTINGS_VERSION && s.size == sizeof(Settings);
    }
    p.end();
  }
  if (!ok) settingsDefaults(s);
  s.webPass[sizeof(s.webPass) - 1] = 0;
  s.apSsid[sizeof(s.apSsid) - 1] = 0;
  s.apPass[sizeof(s.apPass) - 1] = 0;
  return ok;
}

void settingsSave(const Settings &s) {
  Preferences p;
  if (p.begin("rover", false)) {
    p.putBytes("cfg", &s, sizeof(Settings));
    p.end();
  }
}

bool settingsSetField(Settings &s, const char *key, const char *value) {
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (strcmp(d.key, key) != 0) continue;
    uint8_t *p = (uint8_t *)&s + d.offset;
    float v = atof(value);
    switch (d.type) {
      case T_BOOL:
        *(bool *)p = (strcmp(value, "1") == 0 || strcasecmp(value, "true") == 0 || strcasecmp(value, "on") == 0);
        break;
      case T_FLOAT:
        *(float *)p = constrain(v, d.min, d.max);
        break;
      case T_U8:
        *(uint8_t *)p = (uint8_t)constrain(lroundf(v), (long)d.min, (long)d.max);
        break;
      case T_U16:
        *(uint16_t *)p = (uint16_t)constrain(lroundf(v), (long)d.min, (long)d.max);
        break;
      case T_PASS: {
        char *str = (char *)p;
        if (value[0] == 0) break;                      // empty = keep
        if (strcmp(value, "-") == 0) {                 // remove, if allowed
          if (d.min == 0) str[0] = 0;
          break;
        }
        if (strlen(value) < (size_t)d.min || strlen(value) > 23) break;   // too short or long: keep
        strlcpy(str, value, 24);
        break;
      }
      case T_STR: {
        char clean[24];
        size_t n = 0;
        for (const char *c = value; *c && n < 23; c++)
          if (*c >= 32 && *c <= 126 && *c != '"' && *c != '\\') clean[n++] = *c;
        clean[n] = 0;
        if (n >= (size_t)d.min) strlcpy((char *)p, clean, 24);
        break;
      }
    }
    return true;
  }
  return false;
}

String settingsJson(const Settings &s) {
  String out = "[";
  char buf[96];
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    const uint8_t *p = (const uint8_t *)&s + d.offset;
    if (i) out += ',';
    out += "{\"k\":\"";
    out += d.key;
    out += "\",\"l\":\"";
    out += d.label;
    out += "\",\"g\":\"";
    out += d.group;
    out += "\",";
    switch (d.type) {
      case T_BOOL:  snprintf(buf, sizeof(buf), "\"t\":\"b\",\"v\":%s", *(const bool *)p ? "true" : "false"); break;
      case T_FLOAT: snprintf(buf, sizeof(buf), "\"t\":\"f\",\"v\":%g,\"min\":%g,\"max\":%g", *(const float *)p, d.min, d.max); break;
      case T_U8:    snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint8_t *)p, d.min, d.max); break;
      case T_U16:   snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint16_t *)p, d.min, d.max); break;
      case T_PASS:  snprintf(buf, sizeof(buf), "\"t\":\"p\",\"v\":\"\",\"set\":%s", ((const char *)p)[0] ? "true" : "false"); break;
      case T_STR:   snprintf(buf, sizeof(buf), "\"t\":\"s\",\"v\":\"%s\"", (const char *)p); break;
    }
    out += buf;
    out += '}';
  }
  out += ']';
  return out;
}
