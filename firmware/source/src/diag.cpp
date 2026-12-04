#include "diag.h"
#include <Preferences.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_attr.h>
#include "logstore.h"

DiagSwitches g_diag = {};
bool g_safeStart = false;
volatile bool g_statusLine = true;
uint32_t g_earlyCrashes = 0;

// Kept through software, panic and watchdog resets (not through power-off).
RTC_NOINIT_ATTR static uint32_t rtcMagic;
RTC_NOINIT_ATTR static uint32_t rtcEarlyCrashes;
static const uint32_t MAGIC = 0x5AFE2980;
static const uint32_t SAFE_AFTER = 3;          // crashed starts in a row
static const uint64_t SURVIVED_US = 30000000;  // a start that runs 30 s counts as good

static void survived(void *) { rtcEarlyCrashes = 0; }

static const struct { const char *key; bool DiagSwitches::*f; } KEYS[] = {
  {"i2coff", &DiagSwitches::i2cOff}, {"psoff", &DiagSwitches::psramOff}, {"wifioff", &DiagSwitches::wifiOff},
  {"wifilow", &DiagSwitches::wifiLow}, {"ethoff", &DiagSwitches::ethOff},
};

void diagLoad() {
  Preferences p;
  if (p.begin("diag", true)) {
    for (auto &k : KEYS) g_diag.*k.f = p.getBool(k.key, false);
    g_statusLine = p.getBool("status", true);
    p.end();
  }
  esp_reset_reason_t r = esp_reset_reason();
  bool crash = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ||
               r == ESP_RST_BROWNOUT;
  if (rtcMagic != MAGIC) { rtcMagic = MAGIC; rtcEarlyCrashes = 0; }
  rtcEarlyCrashes = crash ? rtcEarlyCrashes + 1 : 0;
  g_earlyCrashes = rtcEarlyCrashes;
  g_safeStart = rtcEarlyCrashes >= SAFE_AFTER;
  esp_timer_create_args_t a = {};
  a.callback = survived;
  a.name = "survived";
  esp_timer_handle_t t;
  if (esp_timer_create(&a, &t) == ESP_OK) esp_timer_start_once(t, SURVIVED_US);
}

static void save(const char *key, bool v) {
  Preferences p;
  if (p.begin("diag", false)) { p.putBool(key, v); p.end(); }
}

static void show() {
  Con.printf("Test switches: I2C %s, PSRAM %s, Wi-Fi %s, Ethernet %s\n", g_diag.i2cOff ? "OFF" : "on",
             g_diag.psramOff ? "OFF" : "on", g_diag.wifiOff ? "OFF" : g_diag.wifiLow ? "LOW (2 dBm)" : "on",
             g_diag.ethOff ? "OFF" : "on");
}

bool diagCommand(const String &line) {
  struct { const char *cmd; const char *key; bool v; const char *what; } C[] = {
    {"i2c off", "i2coff", true, "I2C off"},          {"i2c on", "i2coff", false, "I2C on"},
    {"psram off", "psoff", true, "PSRAM use off"},   {"psram on", "psoff", false, "PSRAM use on"},
    {"wifi off", "wifioff", true, "Wi-Fi off"},      {"wifi low", "wifilow", true, "Wi-Fi at 2 dBm"},
    {"eth off", "ethoff", true, "Ethernet off"},     {"eth on", "ethoff", false, "Ethernet on"},
  };
  if (line == "status off" || line == "status on") {
    g_statusLine = line.endsWith("on");
    save("status", g_statusLine);
    Con.printf("Status line %s (kept after restarts). \"status\" still shows it once.\n",
               g_statusLine ? "on, once a second" : "off");
    return true;
  }
  if (line == "tests") { show(); return true; }
  if (line == "tests clear") {
    for (auto &k : KEYS) { save(k.key, false); g_diag.*k.f = false; }
    Con.println("All test switches cleared from the next restart. Type restart.");
    return true;
  }
  if (line == "wifi on") {                         // clears both Wi-Fi switches
    save("wifioff", false); save("wifilow", false);
    g_diag.wifiOff = g_diag.wifiLow = false;
    Con.println("Wi-Fi on at the set power from the next restart. Type restart.");
    return true;
  }
  for (auto &c : C) {
    if (line != c.cmd) continue;
    save(c.key, c.v);
    if (!strcmp(c.key, "wifilow")) { save("wifioff", false); g_diag.wifiOff = false; }
    for (auto &k : KEYS) if (!strcmp(k.key, c.key)) g_diag.*k.f = c.v;
    Con.printf("%s from the next restart. Type restart.\n", c.what);
    return true;
  }
  return false;
}

void diagPrintBoot() {
  if (g_safeStart)
    Con.printf("SAFE START: the last %lu starts crashed within 30 s, so Wi-Fi and Ethernet stay off this time.\n"
               "  Type tests to see the test switches, restart for a normal start.\n",
               (unsigned long)g_earlyCrashes);
  if (g_diag.i2cOff) Con.println("Test switch: I2C off (\"i2c on\" to undo)");
  if (g_diag.psramOff) Con.println("Test switch: PSRAM use off (\"psram on\" to undo)");
  if (g_diag.wifiOff) Con.println("Test switch: Wi-Fi off (\"wifi on\" to undo)");
  else if (g_diag.wifiLow) Con.println("Test switch: Wi-Fi at 2 dBm (\"wifi on\" to undo)");
  if (g_diag.ethOff) Con.println("Test switch: Ethernet off (\"eth on\" to undo)");
}
