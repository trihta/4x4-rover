// ============================================================================
//  Web task: core 0, lowest priority. Web page, JSON API, API docs, log
//  downloads, firmware upload.
//
//  Access: with no web password and no API keys everything is open. Otherwise
//  a request needs the web password (HTTP basic, user "admin", = admin level)
//  or an API key (header X-Api-Key or "Authorization: Bearer <key>") of at
//  least the endpoint's level: read < drive < admin.
// ============================================================================
#include <Arduino.h>
#include <WebServer.h>
#include <Update.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "memwatch.h"
#include "settings.h"
#include "keys.h"
#include "net.h"
#include "gnss.h"
#include "pad.h"
#include "ws.h"
#include "debug.h"
#include "live.h"
#include "sysinfo.h"
#include "pages_gz.h"   // web_page.h and docs_page.h, gzipped by tools/gzip_pages.py

static WebServer *srv = nullptr;
#define server (*srv)

// ------------------------------------------------------------------ access --
struct Fail { uint32_t ip; uint8_t n; uint32_t since, until; };
static Fail fails[8];

bool accessOpen() {
  bool noPass;
  { Guard lk; noPass = g.cfg.webPass[0] == 0; }
  return noPass && keysCount() == 0;
}

static Fail *failSlot(uint32_t ip, bool create) {
  Fail *oldest = &fails[0];
  for (auto &f : fails) {
    if (f.ip == ip) return &f;
    if (f.since < oldest->since) oldest = &f;
  }
  if (!create) return nullptr;
  *oldest = {ip, 0, millis(), 0};
  return oldest;
}

static bool blocked(uint32_t ip) {
  Fail *f = failSlot(ip, false);
  return f && f->until && (int32_t)(f->until - millis()) > 0;
}

static void recordFail(uint32_t ip) {
  uint32_t now = millis();
  Fail *f = failSlot(ip, true);
  if (now - f->since > 60000) { f->since = now; f->n = 0; }
  if (++f->n >= 10) {
    f->until = now + 300000;
    f->n = 0;
    logEvent("access", "%s blocked for 5 min after 10 wrong attempts", IPAddress(ip).toString().c_str());
  }
}

// Level of the current request, without sending anything. presented = the
// request carried credentials (a wrong key or password counts as a failure).
static uint8_t requestLevel(bool &presented) {
  presented = false;
  if (accessOpen()) return LVL_ADMIN;
  String key = server.header("X-Api-Key");
  String auth = server.header("Authorization");
  if (!key.length() && auth.startsWith("Bearer ")) key = auth.substring(7);
  if (key.length()) {
    presented = true;
    key.trim();
    return keysCheck(key.c_str());
  }
  if (auth.startsWith("Basic ")) {
    presented = true;
    char pass[24];
    { Guard lk; strlcpy(pass, g.cfg.webPass, sizeof(pass)); }
    if (pass[0] && server.authenticate("admin", pass)) return LVL_ADMIN;
  }
  return LVL_NONE;
}

static uint8_t lastLevel = LVL_NONE;

static bool need(uint8_t lvl) {
  uint32_t ip = (uint32_t)server.client().remoteIP();
  if (blocked(ip)) { server.send(429, "text/plain", "Too many wrong attempts. Wait 5 minutes."); return false; }
  bool presented;
  uint8_t have = requestLevel(presented);
  lastLevel = have;
  if (have >= lvl) return true;
  if (presented && have == LVL_NONE) recordFail(ip);
  if (have > LVL_NONE) {
    server.send(403, "text/plain", String("This needs the ") + levelName(lvl) + " level.");
    return false;
  }
  server.requestAuthentication(BASIC_AUTH, "Rover");
  return false;
}

static void sendJson(const String &s, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", s);
}
static void ok() { sendJson("{\"ok\":true}"); }
static void bad(const char *msg) { sendJson(String("{\"ok\":false,\"error\":\"") + msg + "\"}", 400); }

static String num(float v, int dec = 2) {
  if (isnan(v) || isinf(v)) return "null";
  return String(v, dec);
}
static const char *tf(bool b) { return b ? "true" : "false"; }

// ------------------------------------------------------------------ status --
String statusJson() {
  SensorData sn;
  DriveData d;
  SysData sy;
  Stats st;
  GnssData gn;
  PadInput pad;
  Settings c;
  uint32_t faults;
  {
    Guard lk;
    sn = g.sens;
    d = g.drv;
    sy = g.sys;
    st = g.stats;
    gn = g.gnss;
    pad = g.pad;
    c = g.cfg;
    faults = allFaults(g);
  }
  uint32_t now = millis();
  String s;
  s.reserve(2300);
  s += "{\"fw\":\"" FW_VERSION "\",\"st\":\"";
  s += stateName(d.state);
  s += "\",\"mode\":" + String(d.mode);
  s += ",\"src\":\"" + String(srcName(d.src)) + "\"";
  s += String(",\"armed\":") + tf(d.armed);
  s += String(",\"panel\":") + tf(sn.panelOk);
  s += String(",\"sd\":") + tf(sy.shutdownActive);
  s += ",\"v\":" + num(sn.vbat) + ",\"i\":" + num(sn.current) + ",\"p\":" + num(sn.power, 0);
  s += ",\"soc\":" + (sy.soc < 0 ? String("null") : num(sy.soc, 0));
  s += ",\"mah\":" + num(sy.usedMah, 0) + ",\"wh\":" + num(sy.usedWh, 1);
  s += ",\"t\":[";
  for (int i = 0; i < 4; i++) {
    if (i) s += ',';
    s += sn.tempOk[i] ? num(sn.temp[i], 1) : String("null");
  }
  s += "],\"roll\":" + num(sn.roll, 1) + ",\"pitch\":" + num(sn.pitch, 1);
  s += ",\"hdg\":" + (sn.magOk ? num(sn.heading, 1) : String("null"));
  s += String(",\"hdgOk\":") + tf(sn.magOk && c.magR > 0 && !sn.magDisturbed);
  s += ",\"side\":[" + num(d.sideOut[0]) + "," + num(d.sideOut[1]) + "]";
  s += ",\"duty\":[";
  for (int w = 0; w < 4; w++) { if (w) s += ','; s += num(d.duty[w]); }
  s += "],\"pps\":[";
  for (int w = 0; w < 4; w++) { if (w) s += ','; s += num(d.pps[w], 0); }
  s += "],\"aux\":" + String(sy.auxState) + ",\"auxw\":" + String(sy.auxWanted);
  s += String(",\"pre\":") + tf(sy.precharge);
  s += ",\"names\":[";
  for (int i = 0; i < AUX_COUNT; i++) { if (i) s += ','; s += "\"" + jsonEsc(c.auxName[i]) + "\""; }
  s += "],\"an\":";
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
  s += String(",\"off\":") + tf(sn.offBtn);
  s += String(",\"rc\":") + tf(d.rcAlive);
  s += String(",\"eth\":") + tf(sy.ethUp);
  s += String(",\"wifi\":") + tf(sy.wifiUp);
  s += ",\"up\":" + String(now / 1000);
  s += ",\"work\":" + String(st.poweredS);
  s += ",\"j10\":" + String(c.j10Mode) + ",\"j10mm\":" + tf(sy.j10Mismatch);
  s += ",\"pad\":{\"c\":" + String(tf(pad.connected)) + ",\"lb\":" + tf(pad.buttons & PAD_LB) + ",\"slow\":" + tf(pad.slow) +
       ",\"bat\":" + (pad.battery == 255 ? String("null") : String(pad.battery)) + "}";
  bool fix = gn.active && gn.fix && now - gn.ms < 3000;
  s += ",\"gnss\":{\"run\":" + String(tf(gn.running)) + ",\"a\":" + String(tf(gn.active)) + ",\"baud\":" + String(gn.baud) + ",\"fix\":" + String(fix ? gn.fix : 0) + ",\"sats\":" + String(gn.sats) +
       ",\"lat\":" + String(gn.lat, 7) + ",\"lon\":" + String(gn.lon, 7) + ",\"sp\":" + num(gn.speed) +
       ",\"alt\":" + num(gn.alt, 1) + ",\"hdop\":" + num(gn.hdop, 2) +
       ",\"age\":" + (gn.ms ? String((now - gn.ms) / 1000) : String("null")) +
       ",\"hd\":" + num(gn.homeDist, 1) + ",\"out\":" + tf(gn.outside) + ",\"fence\":" + tf(gn.fenceSet) + "}";
  // devices and links, for the status overview
  PiInput pi;
  bool padOn;
  { Guard lk; pi = g.pi; padOn = g.cfg.padEnabled; }
  s += ",\"loop\":{\"max\":" + String(d.loopPeriodMaxUs / 1000.0f, 1) + ",\"late\":" + String(d.loopLate) + "}";
  s += ",\"dev\":{\"imu\":" + String(tf(sn.imuOk)) + ",\"ina\":" + tf(sn.inaOk) + ",\"ads\":" + tf(sn.adsOk) +
       ",\"oled\":" + tf(sy.oledOk) + ",\"mag\":" + tf(sn.magOk) + ",\"magCal\":" + tf(c.magR > 0) +
       ",\"magDist\":" + tf(sn.magDisturbed) + ",\"padOn\":" + tf(padOn) +
       ",\"pi\":" + (pi.valid ? String((now - pi.ms) / 1000.0f, 1) : String("null")) + "}";
  s += String(",\"open\":") + tf(accessOpen());
  s += String(",\"clock\":") + tf(sy.clockSet);
  s += String(",\"card\":") + tf(sy.logCardOk) + ",\"store\":" + String(c.logStore);
  uint32_t left;
  s += ",\"netTest\":" + (netTesting(left) ? String(left) : String("null"));
  s += ",\"faults\":[";
  bool first = true;
  for (int b = 0; b < FAULT_COUNT; b++) {
    if (!(faults & (1u << b))) continue;
    if (!first) s += ',';
    first = false;
    s += "\"" + String(faultName(b)) + "\"";
  }
  s += "]}";
  return s;
}

static void handleStatus() {
  if (!need(LVL_READ)) return;
  sendJson(statusJson());
}

// ------------------------------------------------------------------ control --
static void handleDrive() {
  if (!need(LVL_DRIVE)) return;
  float x = server.arg("x").toFloat(), y = server.arg("y").toFloat();
  {
    Guard lk;
    g.web.x = constrain(x, -1.0f, 1.0f);
    g.web.y = constrain(y, -1.0f, 1.0f);
    g.web.brake = server.arg("b") == "1";
    g.web.ms = millis();
    g.web.valid = true;
  }
  server.send(204);
}

// Output test: on=1 starts or refreshes (the page repeats it every 300 ms),
// on=0 ends. p0..p3 PWM 0-100 (% of the max duty), r0/r1 reverse, b0/b1 brake.
// Refused while the rover is armed. Replies with what the pins really do.
static void handleOutTest() {
  if (!need(LVL_DRIVE)) return;
  bool on = server.arg("on") == "1";
  String o;
  bool refused = false;
  {
    Guard lk;
    OutTest &t = g.otest;
    if (!on) {
      t.active = false;
    } else if (g.drv.armed) {
      refused = true;
    } else {
      for (int w = 0; w < 4; w++) t.pwm[w] = constrain(server.arg("p" + String(w)).toFloat(), 0.0f, 100.0f) / 100.0f;
      for (int s = 0; s < 2; s++) {
        t.rev[s] = server.arg("r" + String(s)) == "1";
        t.brake[s] = server.arg("b" + String(s)) != "0";   // missing = brake on
      }
      t.ms = millis();
      t.active = true;
    }
    o.reserve(260);
    o = "{\"ok\":true,\"active\":";
    o += g.drv.testActive ? "true" : "false";
    o += ",\"state\":\"";
    o += stateName(g.drv.state);
    o += "\",\"duty\":[";
    for (int w = 0; w < 4; w++) { if (w) o += ','; o += String(t.duty[w] * 100.0f, 1); }
    o += "],\"dirHigh\":[";
    o += t.dirHigh[0] ? "1," : "0,"; o += t.dirHigh[1] ? "1" : "0";
    o += "],\"brakeHigh\":[";
    o += t.brakeHigh[0] ? "1," : "0,"; o += t.brakeHigh[1] ? "1" : "0";
    o += "],\"brake\":[";
    o += t.brakeNow[0] ? "1," : "0,"; o += t.brakeNow[1] ? "1" : "0";
    o += "],\"rev\":[";
    o += t.revNow[0] ? "1," : "0,"; o += t.revNow[1] ? "1" : "0";
    o += "],\"pps\":[";
    for (int w = 0; w < 4; w++) { if (w) o += ','; o += String(g.drv.pps[w], 0); }
    o += "],\"held\":" + String(t.held) + "}";
  }
  if (refused) { bad("disarm first"); return; }
  sendJson(o);
}

static void handleArm() {
  if (!need(LVL_DRIVE)) return;
  bool on = server.arg("on") == "1";
  {
    Guard lk;
    g.web.armEvent = on ? 1 : 2;
    g.web.x = g.web.y = 0;
    g.web.brake = false;
    g.web.ms = millis();
    g.web.valid = true;
  }
  ok();
}

static int auxByName(const String &name) {
  String n = name;
  n.trim();
  Guard lk;
  for (int i = 0; i < AUX_COUNT; i++)
    if (n.equalsIgnoreCase(g.cfg.auxName[i])) return i;
  return -1;
}

static void handleAuxGet() {
  if (!need(LVL_READ)) return;
  Settings c;
  uint16_t state, wanted;
  { Guard lk; c = g.cfg; state = g.sys.auxState; wanted = g.sys.auxWanted; }
  String o = "[";
  for (int i = 0; i < AUX_COUNT; i++) {
    if (i) o += ',';
    o += "{\"ch\":" + String(i) + ",\"name\":\"" + jsonEsc(c.auxName[i]) + "\",\"on\":" + tf((state >> i) & 1) +
         ",\"wanted\":" + tf((wanted >> i) & 1) + ",\"boot\":" + tf((c.auxBoot >> i) & 1) +
         ",\"pi\":" + tf(((c.auxPi & ~AUX_PROTECTED) >> i) & 1) + ",\"lowOff\":" + tf(((c.auxLowOff & ~AUX_PROTECTED) >> i) & 1) +
         ",\"protected\":" + tf((AUX_PROTECTED >> i) & 1) + "}";
  }
  sendJson(o + "]");
}

static void handleAux() {
  if (!need(LVL_DRIVE)) return;
  int ch = server.hasArg("name") ? auxByName(server.arg("name")) : (server.hasArg("ch") ? server.arg("ch").toInt() : -1);
  bool on = server.arg("on") == "1" || server.arg("on") == "true" || server.arg("on") == "on";
  if (ch < 0 || ch >= AUX_COUNT) { bad("unknown channel"); return; }
  uint8_t allowed;
  { Guard lk; allowed = g.cfg.auxPi & ~AUX_PROTECTED; }
  if (lastLevel < LVL_ADMIN && !((allowed >> ch) & 1)) { sendJson("{\"ok\":false,\"error\":\"this channel needs admin\"}", 403); return; }
  {
    Guard lk;
    if (on) g.sys.auxWanted |= 1 << ch;
    else g.sys.auxWanted &= ~(1 << ch);
  }
  ok();
}

// Expansion header J18 output: pin 0-15 (A0-A7 = 0-7, B0-B7 = 8-15), on 0/1.
static void handleExp() {
  if (!need(LVL_DRIVE)) return;
  int pin = server.arg("pin").toInt();
  bool on = server.arg("on") == "1";
  if (pin < 0 || pin > 15) { bad("bad pin"); return; }
  {
    Guard lk;
    if (on) g.sys.expWanted |= 1 << pin;
    else g.sys.expWanted &= ~(1 << pin);
  }
  ok();
}

static void handleMode() {
  if (!need(LVL_DRIVE)) return;
  int m = server.arg("mode").toInt();
  if (m < 0 || m > 2) { bad("bad mode"); return; }
  Settings saved;
  {
    Guard lk;
    if (g.sens.panelOk) { sendJson("{\"ok\":false,\"error\":\"mode is set by the panel switch\"}", 409); return; }
    g.sys.webMode = m;
    g.cfg.webMode = m;
  }
  settingsLoad(saved);
  saved.webMode = m;
  settingsSave(saved);
  ok();
}

static void handleShutdown() {
  if (!need(LVL_DRIVE)) return;
  { Guard lk; g.sys.shutdownRequest = true; }
  logEvent("power", "shutdown requested over the web");
  ok();
}

static void handleRestart() {
  if (!need(LVL_ADMIN)) return;
  ok();
  logEvent("power", "restart requested over the web");
  systemSaveNow();
  logFlush();
  delay(300);
  ESP.restart();
}

// ---------------------------------------------------------------- settings --
static void handleSettingsGet() {
  if (!need(LVL_READ)) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  sendJson(settingsJson(c));
}

// Applies the request's key=value pairs to c: network keys only (net) or all
// others. Returns the number changed, a text list for the event log and the
// keys whose values were refused.
static int applyArgs(Settings &c, bool net, String &changes, String &rejected) {
  int changed = 0;
  for (int i = 0; i < server.args(); i++) {
    String k = server.argName(i);
    const SettingDesc *d = settingsFind(k.c_str());
    if (!d) continue;
    if (((d->flags & SF_NET) != 0) != net) continue;
    String before = settingsValue(c, *d);
    Settings probe = c;
    if (!settingsSetField(probe, k.c_str(), server.arg(i).c_str())) {
      if (server.arg(i).length()) { if (rejected.length()) rejected += ", "; rejected += k; }
      continue;
    }
    bool passChanged = d->type == T_PASS && strcmp((const char *)&probe + d->offset, (const char *)&c + d->offset);
    String after = settingsValue(probe, *d);
    if (after != before || passChanged) {
      c = probe;
      changed++;
      if (changes.length() < 180) {
        if (changes.length()) changes += ", ";
        changes += k + (d->type == T_PASS ? String(" changed") : " " + before + " -> " + after);
      }
    }
  }
  return changed;
}

// Copies the non-network settings from src to dst (network ones stay).
static void copyNonNet(Settings &dst, const Settings &src) {
  Settings tmp = src;
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (!(d.flags & SF_NET)) continue;
    size_t n = d.type == T_STR || d.type == T_PASS ? (size_t)d.max + 1 : d.type == T_IP ? 4 : d.type == T_U16 ? 2 : 1;
    memcpy((uint8_t *)&tmp + d.offset, (const uint8_t *)&dst + d.offset, n);
  }
  dst = tmp;
}

static void handleSettingsPost() {
  if (!need(LVL_ADMIN)) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  String changes, rejected;
  int changed = applyArgs(c, false, changes, rejected);
  if (!c.webPass[0] && keysCount() > 0) {
    bad("delete the API keys first: without a password the web page would lock you out");
    return;
  }
  if (changed) {
    {
      Guard lk;
      copyNonNet(g.cfg, c);              // live network settings may be under test: keep them
      g.sys.webMode = g.cfg.webMode;
    }
    Settings saved;
    settingsLoad(saved);
    copyNonNet(saved, c);                // saved network settings stay as saved
    settingsSave(saved);
    logEvent("settings", "%s", changes.c_str());
  }
  sendJson("{\"ok\":true,\"changed\":" + String(changed) + ",\"rejected\":\"" + jsonEsc(rejected.c_str()) + "\"}");
}

// ----------------------------------------------------------------- network --
static void handleNetGet() {
  if (!need(LVL_READ)) return;
  sendJson(netStatusJson());
}

static void handleNetTest() {
  if (!need(LVL_ADMIN)) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  String changes, rejected;
  int changed = applyArgs(c, true, changes, rejected);
  if (rejected.length()) { sendJson("{\"ok\":false,\"error\":\"not accepted: " + jsonEsc(rejected.c_str()) + "\"}", 400); return; }
  if (c.wifiMode >= 2 && !c.staSsid[0]) { bad("give the name of the network to join"); return; }
  if (!changed) { sendJson("{\"ok\":false,\"error\":\"nothing changed\"}", 400); return; }
  sendJson("{\"ok\":true,\"changed\":" + String(changed) + ",\"seconds\":" + String(NET_TEST_S) + "}");
  delay(200);                                   // let the reply leave before the network changes
  if (changed) logEvent("network", "test: %s", changes.c_str());
  netTest(c);
}

static void handleNetKeep() { if (!need(LVL_ADMIN)) return; netKeep(); ok(); }
static void handleNetRevert() { if (!need(LVL_ADMIN)) return; ok(); delay(200); netRevert(); }

static void handleTime() {
  if (!need(LVL_READ)) return;
  logSetTimeFromBrowser((uint32_t)server.arg("t").toInt());
  ok();
}

// --------------------------------------------------------------------- log --
static void handleLog() {
  if (!need(LVL_READ)) return;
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
  s += "],\"storage\":" + logStatusJson() + ",\"crashes\":" + logCrashListJson() + "}";
  sendJson(s);
}

static void handleLogEvents() { if (!need(LVL_READ)) return; logStreamEvents(server, 0); }
static void handleLogTel() {
  if (!need(LVL_READ)) return;
  logStreamTelemetry(server, server.hasArg("minutes") ? server.arg("minutes").toInt() : 60);
}
static void handleLogCrash() { if (!need(LVL_READ)) return; logStreamCrash(server, server.arg("i").toInt()); }
static void handleLogFiles() { if (!need(LVL_READ)) return; sendJson(logFileListJson(server.arg("card") == "1")); }
static void handleLogFile() { if (!need(LVL_READ)) return; logStreamFile(server, server.arg("path"), server.arg("card") == "1"); }
static void handleSupport() { if (!need(LVL_READ)) return; logStreamSupport(server); }
static void handleLogClear() { if (!need(LVL_ADMIN)) return; logClear(); ok(); }
static void handleLogCard() {
  if (!need(LVL_ADMIN)) return;
  String a = server.arg("action");
  if (a == "eject") logCardEject();
  else if (a == "mount") logCardMount();
  else { bad("action is eject or mount"); return; }
  ok();
}

// -------------------------------------------------------------------- keys --
static void handleKeysGet() { if (!need(LVL_ADMIN)) return; sendJson(keysJson()); }
static void handleKeysCreate() {
  if (!need(LVL_ADMIN)) return;
  bool havePass;
  { Guard lk; havePass = g.cfg.webPass[0] != 0; }
  if (!havePass) { bad("set a web password first, or the web page would lock you out"); return; }
  String lv = server.arg("level");
  uint8_t level = lv == "read" ? LVL_READ : lv == "drive" ? LVL_DRIVE : lv == "admin" ? LVL_ADMIN : LVL_NONE;
  if (!level) { bad("level is read, drive or admin"); return; }
  String k = keysCreate(server.arg("name").c_str(), level);
  if (!k.length()) { bad("all 8 key slots are used"); return; }
  sendJson("{\"ok\":true,\"key\":\"" + k + "\"}");
}
static void handleKeysDelete() {
  if (!need(LVL_ADMIN)) return;
  if (!keysDelete(server.arg("i").toInt())) { bad("no such key"); return; }
  ok();
}
static void handleUdpSecret() {
  if (!need(LVL_ADMIN)) return;
  String s = server.method() == HTTP_POST ? udpSecretRenew() : udpSecret();
  sendJson("{\"secret\":\"" + s + "\"}");
}
static void handleWsToken() {
  if (!need(LVL_READ)) return;
  sendJson("{\"token\":\"" + wsNewToken() + "\",\"port\":" + String(WS_PORT) + "}");
}

// -------------------------------------------------------------------- GNSS --
static void handleGnss() { if (!need(LVL_READ)) return; sendJson(gnssJson()); }
static void handleTrack() { if (!need(LVL_READ)) return; sendJson(gnssTrackJson()); }
static void handleHome() {
  if (!need(LVL_ADMIN)) return;
  String a = server.arg("action");
  if (a == "here") { if (!gnssSetHere()) { bad("no GNSS fix"); return; } }
  else if (a == "clear") gnssClearHome();
  else if (a == "set") {
    if (!gnssSetHome(server.arg("lat").toDouble(), server.arg("lon").toDouble())) { bad("lat -90..90 and lon -180..180 needed"); return; }
  }
  else { bad("action is here, set or clear"); return; }
  ok();
}
static void handleCompass() {
  if (!need(LVL_READ)) return;
  SensorData sn;
  Settings c;
  { Guard lk; sn = g.sens; c = g.cfg; }
  char b[520];
  snprintf(b, sizeof(b),
           "{\"found\":%s,\"heading\":%.1f,\"calibrated\":%s,\"calibrating\":%s,\"disturbed\":%s,"
           "\"raw\":[%.2f,%.2f,%.2f],\"horizontal\":%.2f,\"calField\":%.2f,\"span\":[%.1f,%.1f],"
           "\"mount\":%u,\"flip\":%s,\"declination\":%.1f,\"message\":\"%s\"}",
           tf(sn.magOk), sn.heading, tf(c.magR > 0), tf(sn.magCalibrating), tf(sn.magDisturbed),
           sn.magRaw[0], sn.magRaw[1], sn.magRaw[2], sn.magH, c.magR, sn.calSpan[0], sn.calSpan[1],
           c.magMount, tf(c.magFlip), c.magDecl, jsonEsc(sn.magMsg).c_str());
  sendJson(b);
}
static void handleCompassCal() {
  if (!need(LVL_ADMIN)) return;
  String a = server.arg("action");
  bool found;
  { Guard lk; found = g.sens.magOk; }
  uint8_t cmd = a == "start" ? MAGCMD_START : a == "finish" ? MAGCMD_FINISH : a == "cancel" ? MAGCMD_CANCEL
              : a == "clear" ? MAGCMD_CLEAR : MAGCMD_NONE;
  if (!cmd) { bad("action is start, finish, cancel or clear"); return; }
  if (cmd == MAGCMD_START && !found) { sendJson("{\"ok\":false,\"error\":\"no compass found\"}", 409); return; }
  g_magCmd = cmd;
  ok();
}
static void handleFence() {
  if (!need(LVL_ADMIN)) return;
  // pts = "lat,lon;lat,lon;..." (3 to 16 corners), empty = clear
  String p = server.arg("pts");
  double la[FENCE_MAX], lo[FENCE_MAX];
  int n = 0, pos = 0;
  while (pos < (int)p.length()) {
    int semi = p.indexOf(';', pos);
    if (semi < 0) semi = p.length();
    String pt = p.substring(pos, semi);
    int comma = pt.indexOf(',');
    if (comma > 0) {
      if (n >= FENCE_MAX) { bad("at most 16 corners"); return; }
      la[n] = pt.substring(0, comma).toDouble();
      lo[n] = pt.substring(comma + 1).toDouble();
      n++;
    }
    pos = semi + 1;
  }
  if (!gnssSetFence(la, lo, n)) { bad("a geofence needs 3 to 16 corners, each lat -90..90, lon -180..180"); return; }
  ok();
}

// ------------------------------------------------------------------- debug --
// The pages are stored gzipped (about a quarter of the size) and sent as is.
// The ETag changes with the page, so the browser asks "still the same?" and
// gets a short 304 instead of the whole page again.
static void sendPage(const uint8_t *gz, size_t len, const char *etag) {
  if (!need(LVL_READ)) return;
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("ETag", etag);
  if (server.header("If-None-Match") == etag) {
    server.send(304);
    return;
  }
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html; charset=utf-8", (const char *)gz, len);
}

static void handleLive() {
  if (!need(LVL_READ)) return;
  sendJson(liveJson());
}
static void handleDebug() {
  if (!need(LVL_ADMIN)) return;
  int ch = dbgChannel(server.arg("ch"));
  if (ch < 0) { bad("ch is con, pi, gnss, i2c or rc"); return; }
  sendJson(dbgJson(ch, (uint32_t)strtoul(server.arg("since").c_str(), nullptr, 10)));
}
static void handleDebugText() {
  if (!need(LVL_ADMIN)) return;
  int ch = dbgChannel(server.arg("ch"));
  if (ch < 0) { bad("ch is con, pi, gnss, i2c or rc"); return; }
  server.sendHeader("Content-Disposition", "attachment; filename=\"rover-debug-" + server.arg("ch") + ".txt\"");
  server.send(200, "text/plain", dbgText(ch));
}
static void handleI2cScan() { if (!need(LVL_ADMIN)) return; sendJson(dbgI2cScanJson()); }
static void handleSystem() { if (!need(LVL_READ)) return; sendJson(sysInfoJson()); }
static void handleCoredump() { if (!need(LVL_ADMIN)) return; sysStreamCoredump(server); }
static void handleCoredumpErase() {
  if (!need(LVL_ADMIN)) return;
  if (!sysEraseCoredump()) { bad("nothing to erase"); return; }
  logEvent("system", "crash dump erased");
  ok();
}

// ----------------------------------------------------------------- gamepad --
static void handlePad() { if (!need(LVL_READ)) return; sendJson(padJson()); }
static void handlePadPair() { if (!need(LVL_ADMIN)) return; padPairStart(); ok(); }
static void handlePadForget() { if (!need(LVL_ADMIN)) return; padForget(); ok(); }

// ---------------------------------------------------------- firmware update --
static bool uploadDenied = false;

static void handleUpdateDone() {
  if (uploadDenied) { server.requestAuthentication(BASIC_AUTH, "Rover"); return; }
  bool good = !Update.hasError();
  sendJson(good ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"" + String(Update.errorString()) + "\"}");
  if (good) {
    logEvent("firmware", "new firmware installed, restarting");
    systemSaveNow();
    logFlush();
    delay(500);
    ESP.restart();
  }
  Guard lk;
  g.sys.otaActive = false;
}

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    bool presented;
    uploadDenied = requestLevel(presented) < LVL_ADMIN;
    if (uploadDenied) return;
    { Guard lk; g.sys.otaActive = true; }   // the control task stops the wheels
    Con.printf("Firmware upload: %s\n", up.filename.c_str());
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (uploadDenied) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    Update.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Con.printf("Firmware upload done, %u bytes\n", up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    Guard lk;
    g.sys.otaActive = false;
  }
}

// ------------------------------------------------------------ API reference --
struct Endpoint {
  const char *method, *path;
  uint8_t level;
  const char *params;   // "name|type|description;..."
  const char *summary;
};

static const Endpoint ENDPOINTS[] = {
  {"GET", "/api/status", LVL_READ, "", "Live state: mode, battery, wheels, temperatures, aux outputs, GNSS, gamepad, faults"},
  {"GET", "/api/meta", LVL_READ, "", "Code tables: states, modes, sources, fault bits, aux channels"},
  {"GET", "/api/ws-token", LVL_READ, "", "One-use token (60 s) for the live WebSocket ws://<rover>:81/ws?token=..."},
  {"POST", "/api/outtest", LVL_DRIVE, "on|integer|1 start or keep, 0 end;p0|number|PWM FL 0-100 (% of max duty);p1|number|PWM RL;p2|number|PWM FR;p3|number|PWM RR;r0|integer|left reverse;r1|integer|right reverse;b0|integer|left brake (default 1);b1|integer|right brake (default 1)",
   "Output test: fixed motor-driver outputs with interlocks. Repeat at least every second; refused while armed."},
  {"POST", "/api/drive", LVL_DRIVE, "x|number|steering -1..1 (right +);y|number|throttle -1..1 (forward +);b|integer|1 = brake held (x and y ignored)",
   "Web joystick. Repeat at least every 400 ms while driving, or the rover stops."},
  {"POST", "/api/arm", LVL_DRIVE, "on|integer|1 arm, 0 disarm", "Arm or disarm web driving (Standalone mode)"},
  {"POST", "/api/mode", LVL_DRIVE, "mode|integer|0 Standalone, 1 RC, 2 Pi", "Mode when no panel switch is fitted"},
  {"GET", "/api/aux", LVL_READ, "", "Aux outputs with names, state and permissions"},
  {"POST", "/api/aux", LVL_DRIVE, "ch|integer|channel 0-5;name|string|channel name instead of ch;on|integer|1 on, 0 off",
   "Switch an aux output. Drive keys may only switch channels marked as Pi may switch."},
  {"POST", "/api/exp", LVL_DRIVE, "pin|integer|0-15 (A0-A7, B0-B7);on|integer|1 high, 0 low", "Set an expansion pin that is an output"},
  {"POST", "/api/shutdown", LVL_DRIVE, "", "Shutdown sequence: Pi off, contactor open, safe to switch off"},
  {"POST", "/api/restart", LVL_ADMIN, "", "Restart the controller"},
  {"GET", "/api/settings", LVL_READ, "", "All settings with labels, ranges and options; passwords hidden"},
  {"POST", "/api/settings", LVL_ADMIN, "<key>|string|any setting key from GET /api/settings",
   "Change settings, saved at once. Network keys are refused here: use /api/net/test."},
  {"GET", "/api/net", LVL_READ, "", "Network status: Ethernet, Wi-Fi, name, test countdown"},
  {"POST", "/api/net/test", LVL_ADMIN, "<key>|string|network setting keys", "Try network settings for 120 s"},
  {"POST", "/api/net/keep", LVL_ADMIN, "", "Keep the network settings under test"},
  {"POST", "/api/net/revert", LVL_ADMIN, "", "Go back to the previous network settings now"},
  {"POST", "/api/time", LVL_READ, "t|integer|unix time (s)", "Set the clock if no better source has (the web page does this)"},
  {"GET", "/api/log", LVL_READ, "", "Counters, last 32 faults, storage status, crash captures"},
  {"GET", "/api/log/events.csv", LVL_READ, "", "Event log as CSV"},
  {"GET", "/api/log/telemetry.csv", LVL_READ, "minutes|integer|last N minutes of power-on time, 0 = all (default 60)",
   "Telemetry black box as CSV"},
  {"GET", "/api/log/crash.csv", LVL_READ, "i|integer|0 = newest", "One crash capture (60 s before a fault, 50 Hz) as CSV"},
  {"GET", "/api/log/files", LVL_READ, "card|integer|1 = SD card, 0 = internal", "List log files"},
  {"GET", "/api/log/file", LVL_READ, "path|string|from /api/log/files;card|integer|1 = SD card", "Download one log file"},
  {"GET", "/api/support", LVL_READ, "", "Support bundle: one JSON file with everything needed to find a problem"},
  {"POST", "/api/log/clear", LVL_ADMIN, "", "Delete the internal logs"},
  {"POST", "/api/log/card", LVL_ADMIN, "action|string|eject or mount", "Eject the SD card safely, or mount it again"},
  {"GET", "/api/keys", LVL_ADMIN, "", "List API keys (names, levels, last use; never the keys)"},
  {"POST", "/api/keys", LVL_ADMIN, "name|string|label;level|string|read, drive or admin", "Create a key; it is shown once"},
  {"POST", "/api/keys/delete", LVL_ADMIN, "i|integer|key index", "Delete a key"},
  {"GET", "/api/udp-secret", LVL_ADMIN, "", "The secret for signed UDP commands (protocol v3)"},
  {"POST", "/api/udp-secret", LVL_ADMIN, "", "Make a new UDP secret"},
  {"GET", "/api/gnss", LVL_READ, "", "Position, fix, home point and geofence"},
  {"GET", "/api/gnss/track", LVL_READ, "", "Recent track, up to 900 points"},
  {"POST", "/api/gnss/home", LVL_ADMIN, "action|string|here, set or clear;lat|number|for set;lon|number|for set", "Home point"},
  {"POST", "/api/gnss/fence", LVL_ADMIN, "pts|string|corners as lat,lon pairs separated by semicolons (3 to 16), empty clears", "Geofence"},
  {"GET", "/api/live", LVL_READ, "", "Live data: every value as rows of [group, name, value, unit]; value null = not available"},
  {"GET", "/api/compass", LVL_READ, "", "Compass: heading, raw field, calibration state"},
  {"POST", "/api/compass/cal", LVL_ADMIN, "action|string|start, finish, cancel or clear",
   "Compass calibration: start, turn the rover a full circle slowly, finish"},
  {"GET", "/api/debug", LVL_ADMIN, "ch|string|con, pi, gnss, i2c or rc;since|integer|sequence number from the last reply (0 = all)",
   "Live debug view: new lines since the last call. Pi, GNSS, I2C and RC views only record while someone polls them."},
  {"GET", "/api/debug/text", LVL_ADMIN, "ch|string|con, pi, gnss, i2c or rc", "Download a debug view's last 300 lines"},
  {"GET", "/api/debug/i2c-scan", LVL_ADMIN, "", "Scan the I2C bus: devices found, expected ones, error counts"},
  {"GET", "/api/system", LVL_READ, "",
   "System view: tasks (stack headroom, CPU share since the last call), memory, load per core, chip, last restart, crash dump"},
  {"GET", "/api/system/coredump", LVL_ADMIN, "", "Download the crash dump saved by the last panic (ELF)"},
  {"POST", "/api/system/coredump/erase", LVL_ADMIN, "", "Erase the stored crash dump"},
  {"GET", "/api/pad", LVL_READ, "", "Gamepad status"},
  {"POST", "/api/pad/pair", LVL_ADMIN, "", "Look for an Xbox controller in pairing mode for 30 s"},
  {"POST", "/api/pad/forget", LVL_ADMIN, "", "Forget the paired controller"},
  {"POST", "/api/update", LVL_ADMIN, "firmware|file|firmware .bin (multipart form)", "Install new firmware, then restart"},
};

static void handleOpenApi() {
  if (!need(LVL_READ)) return;
  String o;
  o.reserve(12000);
  o = "{\"openapi\":\"3.0.3\",\"info\":{\"title\":\"Rover controller\",\"version\":\"" FW_VERSION "\","
      "\"description\":\"Levels: read < drive < admin. Send an API key as X-Api-Key or Authorization: Bearer, "
      "or the web password as HTTP basic auth (user admin). With no password and no keys, access is open.\"},"
      "\"components\":{\"securitySchemes\":{\"apiKey\":{\"type\":\"apiKey\",\"in\":\"header\",\"name\":\"X-Api-Key\"},"
      "\"basic\":{\"type\":\"http\",\"scheme\":\"basic\"}}},\"security\":[{\"apiKey\":[]},{\"basic\":[]}],\"paths\":{";
  size_t n = sizeof(ENDPOINTS) / sizeof(ENDPOINTS[0]);
  for (size_t i = 0; i < n; i++) {
    const Endpoint &e = ENDPOINTS[i];
    bool samePath = i > 0 && strcmp(ENDPOINTS[i - 1].path, e.path) == 0;
    if (!samePath) {
      if (i) o += "},";
      o += "\"" + String(e.path) + "\":{";
    } else {
      o += ",";
    }
    String m = e.method;
    m.toLowerCase();
    o += "\"" + m + "\":{\"summary\":\"" + jsonEsc(e.summary) + "\",\"x-level\":\"" + levelName(e.level) + "\",\"parameters\":[";
    String p = e.params;
    int pos = 0, cnt = 0;
    while (pos < (int)p.length()) {
      int semi = p.indexOf(';', pos);
      if (semi < 0) semi = p.length();
      String item = p.substring(pos, semi);
      int a = item.indexOf('|'), b = item.indexOf('|', a + 1);
      if (a > 0 && b > a) {
        if (cnt++) o += ',';
        String type = item.substring(a + 1, b);
        if (type == "file") type = "string";
        o += "{\"name\":\"" + jsonEsc(item.substring(0, a).c_str()) + "\",\"in\":\"query\",\"schema\":{\"type\":\"" + type +
             "\"},\"description\":\"" + jsonEsc(item.substring(b + 1).c_str()) + "\"}";
      }
      pos = semi + 1;
    }
    o += "],\"responses\":{\"200\":{\"description\":\"OK\"},\"401\":{\"description\":\"Needs a password or key\"},"
         "\"403\":{\"description\":\"Level too low\"}}}";
  }
  o += "}}}";
  sendJson(o);
}

static void handleMeta() {
  if (!need(LVL_READ)) return;
  Settings c;
  { Guard lk; c = g.cfg; }
  String o = "{\"fw\":\"" FW_VERSION "\",\"states\":[";
  for (int i = 0; i < STATE_COUNT; i++) { if (i) o += ','; o += "\"" + String(stateName(i)) + "\""; }
  o += "],\"modes\":[\"Standalone\",\"RC\",\"Pi\"],\"sources\":[";
  for (int i = 0; i < SRC_COUNT; i++) { if (i) o += ','; o += "\"" + String(srcName(i)) + "\""; }
  o += "],\"faults\":[";
  for (int i = 0; i < FAULT_COUNT; i++) { if (i) o += ','; o += "\"" + String(faultName(i)) + "\""; }
  o += "],\"aux\":[";
  for (int i = 0; i < AUX_COUNT; i++) {
    if (i) o += ',';
    o += "{\"ch\":" + String(i) + ",\"name\":\"" + jsonEsc(c.auxName[i]) + "\",\"pi\":" +
         tf(((c.auxPi & ~AUX_PROTECTED) >> i) & 1) + "}";
  }
  o += "],\"udpPort\":" + String(c.udpPort) + ",\"udpSigned\":" + tf(c.udpKey) + ",\"wsPort\":" + String(WS_PORT) +
       ",\"httpPort\":" + String(c.httpPort) + ",\"name\":\"" + String(c.hostname) + "\"}";
  sendJson(o);
}

// ==================================================================== task ==
void webTask(void *) {
  uint16_t port;
  { Guard lk; port = g.cfg.httpPort; }
  srv = new WebServer(port);
  const char *hdrs[] = {"Authorization", "X-Api-Key", "If-None-Match"};
  server.collectHeaders(hdrs, 3);
  server.on("/", HTTP_GET, []() { sendPage(WEB_PAGE_GZ, WEB_PAGE_GZ_LEN, WEB_PAGE_ETAG); });
  server.on("/docs", HTTP_GET, []() { sendPage(DOCS_PAGE_GZ, DOCS_PAGE_GZ_LEN, DOCS_PAGE_ETAG); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/meta", HTTP_GET, handleMeta);
  server.on("/api/openapi.json", HTTP_GET, handleOpenApi);
  server.on("/api/ws-token", HTTP_GET, handleWsToken);
  server.on("/api/drive", HTTP_POST, handleDrive);
  server.on("/api/outtest", HTTP_POST, handleOutTest);
  server.on("/api/arm", HTTP_POST, handleArm);
  server.on("/api/aux", HTTP_GET, handleAuxGet);
  server.on("/api/aux", HTTP_POST, handleAux);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/exp", HTTP_POST, handleExp);
  server.on("/api/shutdown", HTTP_POST, handleShutdown);
  server.on("/api/restart", HTTP_POST, handleRestart);
  server.on("/api/settings", HTTP_GET, handleSettingsGet);
  server.on("/api/settings", HTTP_POST, handleSettingsPost);
  server.on("/api/net", HTTP_GET, handleNetGet);
  server.on("/api/net/test", HTTP_POST, handleNetTest);
  server.on("/api/net/keep", HTTP_POST, handleNetKeep);
  server.on("/api/net/revert", HTTP_POST, handleNetRevert);
  server.on("/api/time", HTTP_POST, handleTime);
  server.on("/api/log", HTTP_GET, handleLog);
  server.on("/api/log/events.csv", HTTP_GET, handleLogEvents);
  server.on("/api/log/telemetry.csv", HTTP_GET, handleLogTel);
  server.on("/api/log/crash.csv", HTTP_GET, handleLogCrash);
  server.on("/api/log/files", HTTP_GET, handleLogFiles);
  server.on("/api/log/file", HTTP_GET, handleLogFile);
  server.on("/api/log/clear", HTTP_POST, handleLogClear);
  server.on("/api/log/card", HTTP_POST, handleLogCard);
  server.on("/api/support", HTTP_GET, handleSupport);
  server.on("/api/keys", HTTP_GET, handleKeysGet);
  server.on("/api/keys", HTTP_POST, handleKeysCreate);
  server.on("/api/keys/delete", HTTP_POST, handleKeysDelete);
  server.on("/api/udp-secret", HTTP_GET, handleUdpSecret);
  server.on("/api/udp-secret", HTTP_POST, handleUdpSecret);
  server.on("/api/gnss", HTTP_GET, handleGnss);
  server.on("/api/gnss/track", HTTP_GET, handleTrack);
  server.on("/api/gnss/home", HTTP_POST, handleHome);
  server.on("/api/gnss/fence", HTTP_POST, handleFence);
  server.on("/api/live", HTTP_GET, handleLive);
  server.on("/api/compass", HTTP_GET, handleCompass);
  server.on("/api/compass/cal", HTTP_POST, handleCompassCal);
  server.on("/api/debug", HTTP_GET, handleDebug);
  server.on("/api/debug/text", HTTP_GET, handleDebugText);
  server.on("/api/debug/i2c-scan", HTTP_GET, handleI2cScan);
  server.on("/api/system", HTTP_GET, handleSystem);
  server.on("/api/system/coredump", HTTP_GET, handleCoredump);
  server.on("/api/system/coredump/erase", HTTP_POST, handleCoredumpErase);
  server.on("/api/pad", HTTP_GET, handlePad);
  server.on("/api/pad/pair", HTTP_POST, handlePadPair);
  server.on("/api/pad/forget", HTTP_POST, handlePadForget);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  // RAM low points: note which request was being served (the URI is
  // cleared once handleClient returns, so it is read here, inside the request)
  server.addMiddleware([](WebServer &s, Middleware::Callback next) {
    bool r = next();
    if (memDropped()) memMarkf("%s %s", s.method() == HTTP_GET ? "GET" : "POST", s.uri().c_str());
    return r;
  });
  server.begin();
  Con.printf("Web UI on port %u, API docs at /docs\n", port);
  for (;;) {
    server.handleClient();
    if (memDropped()) memMark("web, between requests");
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
