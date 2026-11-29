#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <IPAddress.h>
#include <stddef.h>

static const uint32_t SETTINGS_MAGIC = 0x52565331;   // "RVS1"
static const uint16_t SETTINGS_VERSION = 8;
// Older layouts are a prefix of this one: their bytes are kept and the newer fields get defaults.
static const uint16_t SETTINGS_V5_SIZE = offsetof(Settings, revPauseMs);
static const uint16_t SETTINGS_V6_SIZE = offsetof(Settings, magMount);
static const uint16_t SETTINGS_V7_SIZE = offsetof(Settings, statusCards);

#define OFS(member) (uint16_t)offsetof(Settings, member)
#define TRIM(i) (uint16_t)(offsetof(Settings, trim) + sizeof(float) * (i))
#define AUXN(i) (uint16_t)(offsetof(Settings, auxName) + AUX_NAME_LEN * (i))

static const char *NET_ETH = "Ethernet";
static const char *NET_WIFI = "Wi-Fi";
static const char *NET_NAMES = "Name and ports";

const SettingDesc SETTINGS[] = {
  {"invertLeft",  "Invert left side",            "Controllers", T_BOOL,  OFS(invertLeft), 0, 1, 0, nullptr},
  {"invertRight", "Invert right side",           "Controllers", T_BOOL,  OFS(invertRight), 0, 1, 0, nullptr},
  {"dirFwdHigh",  "Direction pin high = forward", "Controllers", T_BOOL, OFS(dirFwdHigh), 0, 1, 0, nullptr},
  {"brakeOnHigh", "Brake pin high = brake on",   "Controllers", T_BOOL,  OFS(brakeOnHigh), 0, 1, 0, nullptr},
  {"trim0",       "Trim front-left",             "Controllers", T_FLOAT, TRIM(0), 0, 1, 0, nullptr},
  {"trim1",       "Trim rear-left",              "Controllers", T_FLOAT, TRIM(1), 0, 1, 0, nullptr},
  {"trim2",       "Trim front-right",            "Controllers", T_FLOAT, TRIM(2), 0, 1, 0, nullptr},
  {"trim3",       "Trim rear-right",             "Controllers", T_FLOAT, TRIM(3), 0, 1, 0, nullptr},
  {"maxDuty",     "Max duty (0-1)",              "Driving",     T_FLOAT, OFS(maxDuty), 0.05f, 1, 0, nullptr},
  {"motorVolts",  "Motor rated voltage (V, 0 = no cap)", "Driving", T_FLOAT, OFS(motorVolts), 0, 100, 0, nullptr},
  {"turnCap",     "Turn-in-place cap (0-1)",     "Driving",     T_FLOAT, OFS(turnCap), 0.05f, 1, 0, nullptr},
  {"accel",       "Acceleration (per s)",        "Driving",     T_FLOAT, OFS(accel), 0.1f, 10, 0, nullptr},
  {"decel",       "Deceleration (per s)",        "Driving",     T_FLOAT, OFS(decel), 0.1f, 20, 0, nullptr},
  {"revPauseMs",  "Pause before reversing (ms)", "Driving",     T_U16,   OFS(revPauseMs), 100, 3000, 0, nullptr},
  {"revWaitStop", "Reverse only once the wheels have stopped (needs wheel pulses)", "Driving", T_BOOL, OFS(revWaitStop), 0, 1, 0, nullptr},
  {"softBrake",   "Stick released: brake only once slow (needs wheel pulses)", "Driving", T_BOOL, OFS(softBrake), 0, 1, 0, nullptr},
  {"steerGain",   "RC steering gain",            "Driving",     T_FLOAT, OFS(steerGain), 0.1f, 1, 0, nullptr},
  {"speedCtl",    "Per-wheel speed control",     "Speed control", T_BOOL, OFS(speedCtl), 0, 1, 0, nullptr},
  {"kp",          "Kp",                          "Speed control", T_FLOAT, OFS(kp), 0, 5, 0, nullptr},
  {"ki",          "Ki (per s)",                  "Speed control", T_FLOAT, OFS(ki), 0, 20, 0, nullptr},
  {"ppr",         "Pulses per wheel revolution", "Speed control", T_FLOAT, OFS(ppr), 1, 10000, 0, nullptr},
  {"maxPps",      "Top speed (pulses/s)",        "Speed control", T_FLOAT, OFS(maxPps), 10, 100000, 0, nullptr},
  {"wheelDiam",   "Wheel diameter (mm)",         "Speed control", T_FLOAT, OFS(wheelDiam), 50, 1000, 0, nullptr},
  {"cells",       "Battery cells (S)",           "Battery",     T_U8,    OFS(cells), 1, 14, 0, nullptr},
  {"chem",        "Cell type",                   "Battery",     T_SEL,   OFS(chem), 0, 1, 0, "LiPo|Li-ion"},
  {"capacity",    "Capacity (mAh)",              "Battery",     T_FLOAT, OFS(capacity), 100, 100000, 0, nullptr},
  {"cellWarn",    "Warn per cell (V)",           "Battery",     T_FLOAT, OFS(cellWarn), 2.8f, 4.2f, 0, nullptr},
  {"cellCutoff",  "Cutoff per cell (V)",         "Battery",     T_FLOAT, OFS(cellCutoff), 2.8f, 4.0f, 0, nullptr},
  {"cellResume",  "Resume per cell (V)",         "Battery",     T_FLOAT, OFS(cellResume), 3.0f, 4.2f, 0, nullptr},
  {"shuntMohm",   "Shunt (mOhm)",                "Battery",     T_FLOAT, OFS(shuntMohm), 0.1f, 100, 0, nullptr},
  {"divider",     "Backup divider ratio",        "Battery",     T_FLOAT, OFS(divider), 1, 50, 0, nullptr},
  {"maxAmps",     "Battery current limit (A, 0 = off)", "Battery", T_FLOAT, OFS(maxAmps), 0, 100, 0, nullptr},
  {"ntcB",        "NTC B value (3950 if 33.6 kOhm in ice water)", "Battery", T_FLOAT, OFS(ntcB), 2000, 6000, 0, nullptr},
  {"requireRc",   "Require RC in Pi mode",       "Safety",      T_BOOL,  OFS(requireRc), 0, 1, 0, nullptr},
  {"tiltLimit",   "Tilt limit (deg)",            "Safety",      T_FLOAT, OFS(tiltLimit), 5, 80, 0, nullptr},
  {"stallCheck",  "Stall detection (needs speed wires)", "Safety", T_BOOL, OFS(stallCheck), 0, 1, 0, nullptr},
  {"stallS",      "Stall time (s)",              "Safety",      T_FLOAT, OFS(stallS), 0.2f, 10, 0, nullptr},
  {"tempWarn",    "Controller warn (C)",         "Safety",      T_FLOAT, OFS(tempWarn), 20, 120, 0, nullptr},
  {"tempLimit",   "Controller half power (C)",   "Safety",      T_FLOAT, OFS(tempLimit), 20, 120, 0, nullptr},
  {"tempCutoff",  "Controller stop (C)",         "Safety",      T_FLOAT, OFS(tempCutoff), 20, 130, 0, nullptr},
  {"batTempMax",  "Battery stop (C)",            "Safety",      T_FLOAT, OFS(batTempMax), 20, 80, 0, nullptr},
  {"motorsOffS",  "Contactor off when parked (s)", "Power",     T_U16,   OFS(motorsOffS), 10, 3600, 0, nullptr},
  {"piWaitS",     "Pi shutdown wait (s)",        "Power",       T_U16,   OFS(piWaitS), 0, 120, 0, nullptr},
  {"j10Mode",     "Carrier J10 header use",      "Power",       T_SEL,   OFS(j10Mode), 0, 2, SF_REBOOT, "Off (1-0-2 switch)|Pololu power switch|GNSS module"},
  {"auxName0",    "Name, channel 0",             "Aux",         T_STR,   AUXN(0), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxName1",    "Name, channel 1",             "Aux",         T_STR,   AUXN(1), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxName2",    "Name, channel 2",             "Aux",         T_STR,   AUXN(2), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxName3",    "Name, channel 3",             "Aux",         T_STR,   AUXN(3), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxName4",    "Name, channel 4",             "Aux",         T_STR,   AUXN(4), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxName5",    "Name, channel 5",             "Aux",         T_STR,   AUXN(5), 1, AUX_NAME_LEN - 1, SF_HIDDEN, nullptr},
  {"auxBoot",     "On at power-up (bit per channel)", "Aux",    T_U8,    OFS(auxBoot), 0, 63, SF_HIDDEN, nullptr},
  {"auxPi",       "Pi may switch (bit per channel)", "Aux",     T_U8,    OFS(auxPi), 0, 63, SF_HIDDEN, nullptr},
  {"auxLowOff",   "Off at battery cutoff (bit per channel)", "Aux", T_U8, OFS(auxLowOff), 0, 63, SF_HIDDEN, nullptr},
  {"expDir",      "Expansion J18 pins as inputs (bit mask, 65535 = all inputs)", "Expansion", T_U16, OFS(expDir), 0, 65535, 0, nullptr},
  {"sh1106",      "Display is SH1106 (1.3 in)",  "Panel",       T_BOOL,  OFS(sh1106), 0, 1, SF_REBOOT, nullptr},
  {"webMode",     "Mode without panel",          "Panel",       T_SEL,   OFS(webMode), 0, 2, 0, "Standalone|RC|Pi"},
  {"webPass",     "Web password (user admin, - to remove)", "Access", T_PASS, OFS(webPass), 0, 23, SF_HIDDEN, nullptr},
  {"udpKey",      "Pi UDP commands need the UDP secret", "Access", T_BOOL, OFS(udpKey), 0, 1, SF_HIDDEN, nullptr},
  {"logStore",    "Log storage",                 "Logging",     T_SEL,   OFS(logStore), 0, 3, 0, "Internal flash|SD card|Both|Off (nothing is written)"},
  {"logIdle",     "Record telemetry while parked (once a second)", "Logging", T_BOOL, OFS(logIdle), 0, 1, 0, nullptr},
  {"fenceAction", "Leaving the geofence",        "GNSS",        T_SEL,   OFS(fenceAction), 0, 2, 0, "Ignore|Slow down|Stop"},
  {"fenceSlow",   "Speed limit outside the geofence (0-1)", "GNSS", T_FLOAT, OFS(fenceSlow), 0.05f, 1, 0, nullptr},
  {"fixLostStop", "Stop if the fix is lost (geofence set)", "GNSS", T_BOOL, OFS(fixLostStop), 0, 1, 0, nullptr},
  {"padEnabled",  "Gamepad on",                  "Gamepad",     T_BOOL,  OFS(padEnabled), 0, 1, SF_REBOOT, nullptr},
  {"padNormal",   "Speed without boost (0-1)",   "Gamepad",     T_FLOAT, OFS(padNormal), 0.05f, 1, 0, nullptr},
  {"padSlow",     "Speed in slow mode (0-1)",    "Gamepad",     T_FLOAT, OFS(padSlow), 0.05f, 1, 0, nullptr},
  {"magMount",    "Compass mounting (arrow on the module)", "Compass", T_SEL, OFS(magMount), 0, 3, 0, "Arrow forward|Arrow right|Arrow back|Arrow left"},
  {"magFlip",     "Module mounted upside down",  "Compass",     T_BOOL,  OFS(magFlip), 0, 1, 0, nullptr},
  {"magDecl",     "Declination (degrees, east +, Slovenia about +5)", "Compass", T_FLOAT, OFS(magDecl), -30, 30, 0, nullptr},
  {"magOffX",     "Compass offset X",            "Compass",     T_FLOAT, OFS(magOffX), -2000, 2000, SF_HIDDEN, nullptr},
  {"magOffY",     "Compass offset Y",            "Compass",     T_FLOAT, OFS(magOffY), -2000, 2000, SF_HIDDEN, nullptr},
  {"magSclX",     "Compass scale X",             "Compass",     T_FLOAT, OFS(magSclX), 0.1f, 10, SF_HIDDEN, nullptr},
  {"magSclY",     "Compass scale Y",             "Compass",     T_FLOAT, OFS(magSclY), 0.1f, 10, SF_HIDDEN, nullptr},
  {"magR",        "Compass calibrated field",    "Compass",     T_FLOAT, OFS(magR), 0, 2000, SF_HIDDEN, nullptr},
  {"statusCards", "Status tab layout",           "Web page",    T_STR,   OFS(statusCards), 0, 63, SF_HIDDEN, nullptr},
  // network: changed only through the Network tab (test, then keep)
  {"ethDhcp",     "Automatic address (DHCP)",    NET_ETH,       T_BOOL,  OFS(ethDhcp), 0, 1, SF_NET, nullptr},
  {"ethIp",       "IP address",                  NET_ETH,       T_IP,    OFS(ethIp), 0, 0, SF_NET, nullptr},
  {"ethMask",     "Mask",                        NET_ETH,       T_IP,    OFS(ethMask), 0, 0, SF_NET, nullptr},
  {"ethGw",       "Gateway",                     NET_ETH,       T_IP,    OFS(ethGw), 0, 0, SF_NET, nullptr},
  {"ethDns",      "DNS server (0.0.0.0 = none)", NET_ETH,       T_IP,    OFS(ethDns), 0, 0, SF_NET, nullptr},
  {"wifiMode",    "Wi-Fi mode",                  NET_WIFI,      T_SEL,   OFS(wifiMode), 0, 3, SF_NET, "Off|Hotspot|Join a network|Join, hotspot as fallback"},
  {"apSsid",      "Hotspot name",                NET_WIFI,      T_STR,   OFS(apSsid), 1, 32, SF_NET, nullptr},
  {"apPass",      "Hotspot password (8+ characters)", NET_WIFI, T_PASS,  OFS(apPass), 8, 63, SF_NET, nullptr},
  {"apChannel",   "Hotspot channel",             NET_WIFI,      T_U8,    OFS(apChannel), 1, 13, SF_NET, nullptr},
  {"staSsid",     "Network to join",             NET_WIFI,      T_STR,   OFS(staSsid), 0, 32, SF_NET, nullptr},
  {"staPass",     "Its password (- to remove)",  NET_WIFI,      T_PASS,  OFS(staPass), 0, 63, SF_NET, nullptr},
  {"staDhcp",     "Automatic address (DHCP)",    NET_WIFI,      T_BOOL,  OFS(staDhcp), 0, 1, SF_NET, nullptr},
  {"staIp",       "IP address",                  NET_WIFI,      T_IP,    OFS(staIp), 0, 0, SF_NET, nullptr},
  {"staMask",     "Mask",                        NET_WIFI,      T_IP,    OFS(staMask), 0, 0, SF_NET, nullptr},
  {"staGw",       "Gateway",                     NET_WIFI,      T_IP,    OFS(staGw), 0, 0, SF_NET, nullptr},
  {"staDns",      "DNS server (0.0.0.0 = none)", NET_WIFI,      T_IP,    OFS(staDns), 0, 0, SF_NET, nullptr},
  {"fallbackS",   "Fallback delay (s)",          NET_WIFI,      T_U16,   OFS(fallbackS), 5, 300, SF_NET, nullptr},
  {"txPower",     "Transmit power (dBm)",        NET_WIFI,      T_U8,    OFS(txPower), 2, 20, SF_NET, nullptr},
  {"hostname",    "Device name (name.local)",    NET_NAMES,     T_STR,   OFS(hostname), 1, 23, SF_NET, nullptr},
  {"udpPort",     "Pi UDP port",                 NET_NAMES,     T_U16,   OFS(udpPort), 1024, 65535, SF_NET, nullptr},
  {"httpPort",    "Web port",                    NET_NAMES,     T_U16,   OFS(httpPort), 1, 65535, SF_NET | SF_REBOOT, nullptr},
};
const size_t SETTINGS_COUNT = sizeof(SETTINGS) / sizeof(SETTINGS[0]);

static uint32_t ip4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return (uint32_t)a | ((uint32_t)b << 8) | ((uint32_t)c << 16) | ((uint32_t)d << 24);
}

void settingsNetDefaults(Settings &s) {
  s.ethDhcp = false;
  s.ethIp = ip4(192, 168, 50, 10);
  s.ethMask = ip4(255, 255, 255, 0);
  s.ethGw = ip4(192, 168, 50, 1);
  s.ethDns = 0;
  s.wifiMode = 1;
  uint32_t id = (uint32_t)ESP.getEfuseMac();
  snprintf(s.apSsid, sizeof(s.apSsid), "Rover-%04X", (unsigned)(id & 0xFFFF));
  strlcpy(s.apPass, AP_DEFAULT_PASS, sizeof(s.apPass));
  s.apChannel = 6;
  s.staSsid[0] = 0;
  s.staPass[0] = 0;
  s.staDhcp = true;
  s.staIp = s.staMask = s.staGw = s.staDns = 0;
  s.fallbackS = 20;
  s.txPower = 20;
  strlcpy(s.hostname, "rover", sizeof(s.hostname));
  s.udpPort = 9000;
  s.httpPort = 80;
}

static void v6Defaults(Settings &s) {
  s.revPauseMs = 400;
  s.revWaitStop = true;
  s.softBrake = true;
}

static void v7Defaults(Settings &s) {
  s.magMount = 0;
  s.magFlip = false;
  s.magDecl = 5.0f;            // Slovenia, about 5° east
  s.magOffX = s.magOffY = 0;
  s.magSclX = s.magSclY = 1;
  s.magR = 0;
}

static void v8Defaults(Settings &s) {
  strlcpy(s.statusCards, "sys:w,pos,bat,drv,sen,flt", sizeof(s.statusCards));
}

void settingsDefaults(Settings &s) {
  memset(&s, 0, sizeof(s));
  s.magic = SETTINGS_MAGIC;
  s.version = SETTINGS_VERSION;
  s.size = sizeof(Settings);
  s.invertLeft = false;
  s.invertRight = true;
  s.dirFwdHigh = true;
  s.brakeOnHigh = true;
  s.logIdle = false;      // telemetry only while armed: no flash writes for a rover that stands still
  for (int i = 0; i < 4; i++) s.trim[i] = 1.0f;
  s.maxDuty = 0.60f;       // first tests on the 48 V pack
  s.motorVolts = 36.0f;    // 36 V hub motors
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
  // 48 V (13S) Li-ion e-bike pack, 17.5 Ah.
  s.cells = 13;
  s.chem = 1;
  s.capacity = 17500;
  s.cellWarn = 3.45f;
  s.cellCutoff = 3.30f;
  s.cellResume = 3.50f;
  s.shuntMohm = 1.5f;
  s.divider = 21.0f;     // 200 k / 10 k
  s.maxAmps = 24.0f;     // stay below the pack BMS rating
  s.ntcB = 3950;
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
  s.j10Mode = 0;
  s.auxBoot = 1 << 1;    // Pi on
  s.auxPi = (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5);
  s.auxLowOff = 0;
  static const char *names[6] = {"Motor contactor", "Raspberry Pi", "LiDAR", "Light bar", "Aux 1", "Aux 2"};
  for (int i = 0; i < 6; i++) strlcpy(s.auxName[i], names[i], AUX_NAME_LEN);
  s.expDir = 0xFFFF;     // all expansion pins inputs
  s.sh1106 = false;
  s.webMode = 1;         // RC
  s.webPass[0] = 0;
  s.logStore = 0;
  settingsNetDefaults(s);
  s.udpKey = false;
  s.fenceAction = 1;
  s.fenceSlow = 0.2f;
  s.fixLostStop = false;
  s.padEnabled = true;
  s.padNormal = 0.7f;
  s.padSlow = 0.35f;
  v6Defaults(s);
  v7Defaults(s);
  v8Defaults(s);
}

static void terminateStrings(Settings &s) {
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (d.type == T_STR || d.type == T_PASS) ((char *)&s + d.offset)[(int)d.max] = 0;
  }
}

bool settingsLoad(Settings &s) {
  Preferences p;
  bool migrated = false;
  bool ok = false;
  if (p.begin("rover", true)) {
    size_t len = p.getBytesLength("cfg");
    if (len == sizeof(Settings)) {
      p.getBytes("cfg", &s, sizeof(Settings));
      ok = s.magic == SETTINGS_MAGIC && s.version == SETTINGS_VERSION && s.size == sizeof(Settings);
    } else if (len == SETTINGS_V5_SIZE || len == SETTINGS_V6_SIZE || len == SETTINGS_V7_SIZE) {
      // 2.6.x (v5), 2.7.x (v6) or 2.8.x (v7) settings: keep everything, add the newer fields with their defaults
      uint16_t ver = len == SETTINGS_V5_SIZE ? 5 : len == SETTINGS_V6_SIZE ? 6 : 7;
      memset(&s, 0, sizeof(s));
      p.getBytes("cfg", &s, len);
      ok = s.magic == SETTINGS_MAGIC && s.version == ver && s.size == len;
      if (ok) {
        if (ver < 6) v6Defaults(s);
        if (ver < 7) v7Defaults(s);
        v8Defaults(s);
        s.version = SETTINGS_VERSION;
        s.size = sizeof(Settings);
        migrated = true;
      }
    }
    p.end();
  }
  if (!ok) settingsDefaults(s);
  terminateStrings(s);
  if (migrated) settingsSave(s);
  return ok;
}

void settingsSave(const Settings &s) {
  Preferences p;
  if (p.begin("rover", false)) {
    p.putBytes("cfg", &s, sizeof(Settings));
    p.end();
  }
}

const SettingDesc *settingsFind(const char *key) {
  for (size_t i = 0; i < SETTINGS_COUNT; i++)
    if (strcmp(SETTINGS[i].key, key) == 0) return &SETTINGS[i];
  return nullptr;
}

static int optionCount(const char *opts) {
  int n = 1;
  for (const char *c = opts; *c; c++) if (*c == '|') n++;
  return n;
}

bool settingsSetField(Settings &s, const char *key, const char *value) {
  const SettingDesc *dp = settingsFind(key);
  if (!dp) return false;
  const SettingDesc &d = *dp;
  uint8_t *p = (uint8_t *)&s + d.offset;
  float v = atof(value);
  size_t maxLen = (size_t)d.max;
  switch (d.type) {
    case T_BOOL:
      *(bool *)p = (strcmp(value, "1") == 0 || strcasecmp(value, "true") == 0 || strcasecmp(value, "on") == 0);
      return true;
    case T_FLOAT:
      if (!value[0] || isnan(v)) return false;
      *(float *)p = constrain(v, d.min, d.max);
      return true;
    case T_U8:
      if (!value[0]) return false;
      *(uint8_t *)p = (uint8_t)constrain(lroundf(v), (long)d.min, (long)d.max);
      return true;
    case T_U16:
      if (!value[0]) return false;
      *(uint16_t *)p = (uint16_t)constrain(lroundf(v), (long)d.min, (long)d.max);
      return true;
    case T_SEL: {
      if (!value[0]) return false;
      long n = lroundf(v);
      if (n < 0 || n >= optionCount(d.opts)) return false;
      *(uint8_t *)p = (uint8_t)n;
      return true;
    }
    case T_IP: {
      IPAddress ip;
      if (!ip.fromString(value)) return false;
      *(uint32_t *)p = (uint32_t)ip;
      return true;
    }
    case T_PASS: {
      char *str = (char *)p;
      if (value[0] == 0) return false;                 // empty = keep
      if (strcmp(value, "-") == 0) {                   // remove, if allowed
        if (d.min > 0) return false;
        str[0] = 0;
        return true;
      }
      size_t n = strlen(value);
      if (n < (size_t)d.min || n > maxLen) return false;
      strlcpy(str, value, maxLen + 1);
      return true;
    }
    case T_STR: {
      char clean[72];
      size_t n = 0;
      bool host = strcmp(key, "hostname") == 0;
      for (const char *c = value; *c && n < maxLen && n < sizeof(clean) - 1; c++) {
        char ch = *c;
        if (host) {
          ch = tolower(ch);
          if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) continue;
        } else if (ch < 32 || ch > 126 || ch == '"' || ch == '\\' || ch == '<' || ch == '>') {
          continue;
        }
        clean[n++] = ch;
      }
      clean[n] = 0;
      if (n < (size_t)d.min) return false;
      strlcpy((char *)p, clean, maxLen + 1);
      return true;
    }
  }
  return false;
}

String jsonEsc(const char *s) {
  String o;
  for (const char *c = s; *c; c++) {
    if (*c == '"' || *c == '\\') { o += '\\'; o += *c; }
    else if ((uint8_t)*c < 32) o += ' ';
    else o += *c;
  }
  return o;
}

String settingsValue(const Settings &s, const SettingDesc &d) {
  const uint8_t *p = (const uint8_t *)&s + d.offset;
  char buf[24];
  switch (d.type) {
    case T_BOOL:  return *(const bool *)p ? "1" : "0";
    case T_FLOAT: snprintf(buf, sizeof(buf), "%g", *(const float *)p); return buf;
    case T_U8:
    case T_SEL:   return String(*(const uint8_t *)p);
    case T_U16:   return String(*(const uint16_t *)p);
    case T_IP:    return IPAddress(*(const uint32_t *)p).toString();
    case T_STR:   return String((const char *)p);
    case T_PASS:  return "";
  }
  return "";
}

String settingsJson(const Settings &s) {
  String out;
  out.reserve(9000);
  out = "[";
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    const uint8_t *p = (const uint8_t *)&s + d.offset;
    if (i) out += ',';
    out += "{\"k\":\"";
    out += d.key;
    out += "\",\"l\":\"";
    out += jsonEsc(d.label);
    out += "\",\"g\":\"";
    out += d.group;
    out += "\",\"f\":";
    out += d.flags;
    out += ',';
    char buf[96];
    switch (d.type) {
      case T_BOOL:  snprintf(buf, sizeof(buf), "\"t\":\"b\",\"v\":%s", *(const bool *)p ? "true" : "false"); out += buf; break;
      case T_FLOAT: snprintf(buf, sizeof(buf), "\"t\":\"f\",\"v\":%g,\"min\":%g,\"max\":%g", *(const float *)p, d.min, d.max); out += buf; break;
      case T_U8:    snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint8_t *)p, d.min, d.max); out += buf; break;
      case T_U16:   snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint16_t *)p, d.min, d.max); out += buf; break;
      case T_PASS:  snprintf(buf, sizeof(buf), "\"t\":\"p\",\"v\":\"\",\"set\":%s,\"min\":%g,\"max\":%g", ((const char *)p)[0] ? "true" : "false", d.min, d.max); out += buf; break;
      case T_IP:    out += "\"t\":\"ip\",\"v\":\"" + IPAddress(*(const uint32_t *)p).toString() + "\""; break;
      case T_STR:
        out += "\"t\":\"s\",\"v\":\"" + jsonEsc((const char *)p) + "\",\"max\":" + String((int)d.max);
        break;
      case T_SEL: {
        out += "\"t\":\"sel\",\"v\":" + String(*(const uint8_t *)p) + ",\"o\":[\"";
        for (const char *c = d.opts; *c; c++) {
          if (*c == '|') out += "\",\"";
          else out += *c;
        }
        out += "\"]";
        break;
      }
    }
    out += '}';
  }
  out += ']';
  return out;
}

String settingsDump(const Settings &s) {
  String out = "{";
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (i) out += ',';
    out += '"';
    out += d.key;
    out += "\":";
    if (d.type == T_PASS) {
      out += ((const char *)&s + d.offset)[0] ? "\"(set)\"" : "\"\"";
    } else if (d.type == T_STR || d.type == T_IP) {
      out += "\"" + jsonEsc(settingsValue(s, d).c_str()) + "\"";
    } else {
      out += settingsValue(s, d);
    }
  }
  out += '}';
  return out;
}
