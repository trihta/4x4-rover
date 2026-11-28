// ============================================================================
//  Web task: core 0, lowest priority. Test page, JSON API, firmware upload.
// ============================================================================
#include <Arduino.h>
#include <WebServer.h>
#include <Update.h>
#include "config.h"
#include "state.h"
#include "web_page.h"

static WebServer server(HTTP_PORT);
static bool uploadDenied = false;

static bool authorized() {
  char pass[24];
  { Guard lk; strlcpy(pass, g.cfg.webPass, sizeof(pass)); }
  if (!pass[0]) return true;
  if (server.authenticate("admin", pass)) return true;
  server.requestAuthentication();
  return false;
}

static void sendJson(const String &s) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", s);
}

static void ok() { sendJson("{\"ok\":true}"); }

static String num(float v, int dec = 2) {
  if (isnan(v) || isinf(v)) return "null";
  return String(v, dec);
}

// ------------------------------------------------------------------ status --
static void handleStatus() {
  if (!authorized()) return;
  SensorData sn;
  DriveData d;
  SysData sy;
  Stats st;
  uint32_t faults;
  {
    Guard lk;
    sn = g.sens;
    d = g.drv;
    sy = g.sys;
    st = g.stats;
    faults = allFaults(g);
  }
  String s;
  s.reserve(900);
  s += "{\"fw\":\"" FW_VERSION "\",\"st\":\"";
  s += stateName(d.state);
  s += "\",\"mode\":" + String(d.mode);
  s += ",\"src\":\"" + String(srcName(d.src)) + "\"";
  s += ",\"armed\":" + String(d.armed ? "true" : "false");
  s += ",\"panel\":" + String(sn.panelOk ? "true" : "false");
  s += ",\"sd\":" + String(sy.shutdownActive ? "true" : "false");
  s += ",\"v\":" + num(sn.vbat) + ",\"i\":" + num(sn.current) + ",\"p\":" + num(sn.power, 0);
  s += ",\"soc\":" + (sy.soc < 0 ? String("null") : num(sy.soc, 0));
  s += ",\"mah\":" + num(sy.usedMah, 0) + ",\"wh\":" + num(sy.usedWh, 1);
  s += ",\"t\":[";
  for (int i = 0; i < 4; i++) {
    if (i) s += ',';
    s += sn.tempOk[i] ? num(sn.temp[i], 1) : String("null");
  }
  s += "],\"roll\":" + num(sn.roll, 1) + ",\"pitch\":" + num(sn.pitch, 1);
  s += ",\"side\":[" + num(d.sideOut[0]) + "," + num(d.sideOut[1]) + "]";
  s += ",\"duty\":[";
  for (int w = 0; w < 4; w++) { if (w) s += ','; s += num(d.duty[w]); }
  s += "],\"pps\":[";
  for (int w = 0; w < 4; w++) { if (w) s += ','; s += num(d.pps[w], 0); }
  s += "],\"aux\":" + String(sy.auxState) + ",\"auxw\":" + String(sy.auxWanted);
  s += String(",\"pre\":") + (sy.precharge ? "true" : "false");
  s += ",\"an\":";
  if (sn.anOk) {
    s += '[';
    for (int i = 0; i < 4; i++) { if (i) s += ','; s += num(sn.an[i], 3); }
    s += ']';
  } else {
    s += "null";
  }
  s += ",\"exp\":";
  if (sn.expOk) s += "{\"in\":" + String(sn.expIn) + ",\"dir\":" + String(sn.expDir) + ",\"out\":" + String(sn.expOut) + "}";
  else s += "null";
  s += String(",\"off\":") + (sn.offBtn ? "true" : "false");
  s += ",\"rc\":" + String(d.rcAlive ? "true" : "false");
  s += ",\"eth\":" + String(sy.ethUp ? "true" : "false");
  s += ",\"up\":" + String(millis() / 1000);
  s += ",\"work\":" + String(st.poweredS);
  s += ",\"faults\":[";
  bool first = true;
  for (int b = 0; b < FAULT_COUNT; b++) {
    if (!(faults & (1u << b))) continue;
    if (!first) s += ',';
    first = false;
    s += "\"" + String(faultName(b)) + "\"";
  }
  s += "]}";
  sendJson(s);
}

// ------------------------------------------------------------------ control --
static void handleDrive() {
  if (!authorized()) return;
  float x = server.arg("x").toFloat(), y = server.arg("y").toFloat();
  {
    Guard lk;
    g.web.x = constrain(x, -1.0f, 1.0f);
    g.web.y = constrain(y, -1.0f, 1.0f);
    g.web.ms = millis();
    g.web.valid = true;
  }
  server.send(204);
}

static void handleArm() {
  if (!authorized()) return;
  bool on = server.arg("on") == "1";
  {
    Guard lk;
    g.web.armEvent = on ? 1 : 2;
    g.web.x = g.web.y = 0;
    g.web.ms = millis();
    g.web.valid = true;
  }
  ok();
}

static void handleAux() {
  if (!authorized()) return;
  int ch = server.arg("ch").toInt();
  bool on = server.arg("on") == "1";
  if (ch < 0 || ch >= AUX_COUNT) { server.send(400, "text/plain", "bad channel"); return; }
  {
    Guard lk;
    if (on) g.sys.auxWanted |= 1 << ch;
    else g.sys.auxWanted &= ~(1 << ch);
  }
  ok();
}

// Expansion header J18 output: pin 0-15 (A0-A7 = 0-7, B0-B7 = 8-15), on 0/1.
// Only pins set as outputs in the expDir setting change.
static void handleExp() {
  if (!authorized()) return;
  int pin = server.arg("pin").toInt();
  bool on = server.arg("on") == "1";
  if (pin < 0 || pin > 15) { server.send(400, "text/plain", "bad pin"); return; }
  {
    Guard lk;
    if (on) g.sys.expWanted |= 1 << pin;
    else g.sys.expWanted &= ~(1 << pin);
  }
  ok();
}

static void handleMode() {
  if (!authorized()) return;
  int m = server.arg("mode").toInt();
  if (m < 0 || m > 2) { server.send(400, "text/plain", "bad mode"); return; }
  Settings c;
  {
    Guard lk;
    if (g.sens.panelOk) { server.send(409, "text/plain", "mode is set by the panel switch"); return; }
    g.sys.webMode = m;
    g.cfg.webMode = m;
    c = g.cfg;
  }
  settingsSave(c);
  ok();
}

static void handleShutdown() {
  if (!authorized()) return;
  { Guard lk; g.sys.shutdownRequest = true; }
  ok();
}

// ---------------------------------------------------------------- settings --
static void handleSettingsGet() {
  if (!authorized()) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  sendJson(settingsJson(c));
}

static void handleSettingsPost() {
  if (!authorized()) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  int changed = 0;
  for (int i = 0; i < server.args(); i++)
    if (settingsSetField(c, server.argName(i).c_str(), server.arg(i).c_str())) changed++;
  {
    Guard lk;
    g.cfg = c;
    g.sys.webMode = c.webMode;
  }
  settingsSave(c);
  sendJson("{\"ok\":true,\"changed\":" + String(changed) + "}");
}

// --------------------------------------------------------------------- log --
static void handleLog() {
  if (!authorized()) return;
  Stats st;
  FaultLog lg;
  { Guard lk; st = g.stats; lg = g.log; }
  String s = "{\"work\":" + String(st.poweredS) + ",\"drive\":" + String(st.drivingS) +
             ",\"odo\":" + String(st.odoM, 1) + ",\"wh\":" + String(st.energyWh, 1) +
             ",\"boots\":" + String(st.boots) + ",\"estops\":" + String(st.estops) + ",\"log\":[";
  for (int i = 0; i < lg.count; i++) {
    int idx = (lg.head - 1 - i + 32) % 32;   // newest first
    if (i) s += ',';
    s += "{\"at\":" + String(lg.e[idx].poweredS) + ",\"f\":\"" + faultName(lg.e[idx].bit) + "\"}";
  }
  s += "]}";
  sendJson(s);
}

// ---------------------------------------------------------- firmware update --
static void handleUpdateDone() {
  if (uploadDenied) { server.requestAuthentication(); return; }
  bool good = !Update.hasError();
  sendJson(good ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"" + String(Update.errorString()) + "\"}");
  if (good) {
    systemSaveNow();
    delay(500);
    ESP.restart();
  }
  Guard lk;
  g.sys.otaActive = false;
}

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    char pass[24];
    { Guard lk; strlcpy(pass, g.cfg.webPass, sizeof(pass)); }
    uploadDenied = pass[0] && !server.authenticate("admin", pass);
    if (uploadDenied) return;
    { Guard lk; g.sys.otaActive = true; }   // the control task stops the wheels
    Serial.printf("Firmware upload: %s\n", up.filename.c_str());
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (uploadDenied) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    Update.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Serial.printf("Firmware upload done, %u bytes\n", up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    Guard lk;
    g.sys.otaActive = false;
  }
}

// ==================================================================== task ==
void webTask(void *) {
  server.on("/", HTTP_GET, []() {
    if (!authorized()) return;
    server.send(200, "text/html", WEB_PAGE);
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/drive", HTTP_POST, handleDrive);
  server.on("/api/arm", HTTP_POST, handleArm);
  server.on("/api/aux", HTTP_POST, handleAux);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/exp", HTTP_POST, handleExp);
  server.on("/api/shutdown", HTTP_POST, handleShutdown);
  server.on("/api/settings", HTTP_GET, handleSettingsGet);
  server.on("/api/settings", HTTP_POST, handleSettingsPost);
  server.on("/api/log", HTTP_GET, handleLog);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();
  Serial.printf("Web UI on port %d\n", HTTP_PORT);
  for (;;) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
