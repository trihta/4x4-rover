// ============================================================================
//  USB console: type "help" in a serial terminal (115200 baud).
// ============================================================================
#include <Arduino.h>
#include <Preferences.h>
#include "config.h"
#include "state.h"
#include "settings.h"
#include "logstore.h"
#include "net.h"
#include "keys.h"

static void help() {
  Con.println("Commands:\n"
              "  status        state, battery, faults\n"
              "  net show      network settings and addresses\n"
              "  net reset     network settings back to the defaults (Ethernet 192.168.50.10, hotspot)\n"
              "  wifi          hotspot name and password\n"
              "  access reset  remove the web password and all API keys\n"
              "  restart       restart the controller\n"
              "  i2c off|on    test switch: leave the I2C bus alone (after a restart)\n"
              "  psram off|on  test switch: keep general allocations in internal RAM (after a restart)");
}

static void command(String line) {
  line.trim();
  if (!line.length()) return;
  if (line == "help" || line == "?") { help(); return; }
  if (line == "i2c off" || line == "i2c on" || line == "psram off" || line == "psram on") {
    bool off = line.endsWith("off");
    Preferences p;
    if (p.begin("diag", false)) { p.putBool(line.startsWith("i2c") ? "i2coff" : "psoff", off); p.end(); }
    Con.printf("%s %s from the next restart. Type restart.\n", line.startsWith("i2c") ? "I2C" : "PSRAM use", off ? "off" : "on");
    return;
  }
  if (line == "restart") { Con.println("Restarting"); Serial.flush(); ESP.restart(); }
  if (line == "net show" || line == "net") { Con.println(netStatusJson()); return; }
  if (line == "net reset") { netResetDefaults(); Con.println("Network settings reset to the defaults"); return; }
  if (line == "wifi") {
    Settings c;
    { Guard lk; c = g.cfg; }
    Con.printf("Wi-Fi mode %u, hotspot \"%s\", password \"%s\", join \"%s\"\n", c.wifiMode, c.apSsid, c.apPass, c.staSsid);
    return;
  }
  if (line == "access reset") {
    Settings c;
    {
      Guard lk;
      g.cfg.webPass[0] = 0;
      c = g.cfg;
    }
    settingsSave(c);
    keysDeleteAll();
    logEvent("access", "web password and API keys removed from the USB console");
    Con.println("Web password and all API keys removed. Access is open until you set them again.");
    return;
  }
  if (line == "status") {
    DriveData d;
    SensorData sn;
    uint32_t f;
    { Guard lk; d = g.drv; sn = g.sens; f = allFaults(g); }
    Con.printf("%s, %s mode, source %s, battery %.2f V %.1f A\nFaults:", stateName(d.state), modeName(d.mode),
               srcName(d.src), sn.vbat, sn.current);
    for (int b = 0; b < FAULT_COUNT; b++) if (f & (1u << b)) Con.printf(" [%s]", faultName(b));
    Con.println();
    return;
  }
  Con.printf("Unknown command \"%s\". Type help.\n", line.c_str());
}

void consoleTask(void *) {
  String line;
  for (;;) {
    while (Serial.available()) {
      char c = Serial.read();
      if (c == '\r' || c == '\n') { command(line); line = ""; }
      else if (line.length() < 80) line += c;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
