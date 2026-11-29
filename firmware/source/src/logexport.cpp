// Log downloads for the web API (events, telemetry, crash captures, files,
// support bundle) and the storage status. The writing side is logstore.cpp.
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <WebServer.h>
#include "config.h"
#include "state.h"
#include "settings.h"
#include "logstore.h"
#include "logstore_int.h"
#include "sdcard.h"
#include "telrec.h"
#include "net.h"
#include "drivers/i2cbus.h"
#include "debug.h"

// ============================================================ web access ==
static void beginStream(WebServer &s, const char *type, const char *filename) {
  if (filename) s.sendHeader("Content-Disposition", String("attachment; filename=\"") + filename + "\"");
  s.sendHeader("Cache-Control", "no-store");
  s.setContentLength(CONTENT_LENGTH_UNKNOWN);
  s.send(200, type, "");
}

static void chunk(WebServer &s, String &buf, bool force = false) {
  if (buf.length() >= 1400 || (force && buf.length())) {
    s.sendContent(buf);
    buf = "";
  }
}

void logStreamEvents(WebServer &s, uint32_t lastN) {
  flushNow = true;
  delay(60);
  beginStream(s, "text/csv", "rover-events.csv");
  String out = evCsvHeader();
  uint32_t lo, hi;
  size_t bytes;
  int count;
  { FsLock l; scanDir("/ev", lo, hi, bytes, count); }
  (void)lastN;
  for (uint32_t i = lo; count && i <= hi; i++) {
    File f;
    { FsLock l; f = LittleFS.open(idxName("/ev", i, "csv")); }
    if (!f) continue;
    char b[512];
    for (;;) {
      size_t n;
      { FsLock l; n = f.read((uint8_t *)b, sizeof(b) - 1); }
      if (!n) break;
      b[n] = 0;
      out += b;
      chunk(s, out);
    }
    f.close();
  }
  chunk(s, out, true);
  s.sendContent("");
}

void logStreamTelemetry(WebServer &s, uint32_t minutes) {
  flushNow = true;
  delay(60);
  uint32_t lo, hi;
  size_t bytes;
  int count;
  { FsLock l; scanDir("/tl", lo, hi, bytes, count); }
  // newest powered time, to work out the window
  uint32_t newest = 0;
  { Guard lk; newest = g.stats.poweredS; }
  uint32_t from = (minutes && newest > minutes * 60) ? newest - minutes * 60 : 0;
  beginStream(s, "text/csv", "rover-telemetry.csv");
  String out = telCsvHeader();
  for (uint32_t i = lo; count && i <= hi; i++) {
    File f;
    { FsLock l; f = LittleFS.open(idxName("/tl", i, "bin")); }
    if (!f) continue;
    TelRec r;
    for (;;) {
      size_t n;
      { FsLock l; n = f.read((uint8_t *)&r, sizeof(r)); }
      if (n != sizeof(r)) break;
      if (r.powered < from) continue;
      appendTel(out, r);
      chunk(s, out);
    }
    f.close();
  }
  chunk(s, out, true);
  s.sendContent("");
}

String logCrashListJson() {
  FsLock l;
  uint32_t lo, hi;
  size_t bytes;
  int count;
  scanDir("/cr", lo, hi, bytes, count);
  String o = "[";
  bool firstItem = true;
  for (uint32_t i = hi; count && i >= lo && i > 0; i--) {
    File f = LittleFS.open(idxName("/cr", i, "bin"));
    if (!f) continue;
    CrashHead h;
    if (readCrashHead(f, h)) {
      char t[24];
      isoTime(h.unix, t, sizeof(t));
      if (!firstItem) o += ',';
      firstItem = false;
      o += "{\"i\":" + String(hi - i) + ",\"time\":\"" + t + "\",\"powered\":" + String(h.powered) + ",\"reason\":\"" +
           jsonEsc(h.reason) + "\",\"n\":" + String(h.count) + "}";
    }
    f.close();
  }
  return o + "]";
}

void logStreamCrash(WebServer &s, int index) {
  uint32_t lo, hi;
  size_t bytes;
  int count;
  { FsLock l; scanDir("/cr", lo, hi, bytes, count); }
  if (!count || index < 0 || (uint32_t)index > hi - lo) { s.send(404, "text/plain", "no such crash capture"); return; }
  File f;
  { FsLock l; f = LittleFS.open(idxName("/cr", hi - index, "bin")); }
  if (!f) { s.send(404, "text/plain", "no such crash capture"); return; }
  CrashHead h;
  bool okHead;
  { FsLock l; okHead = readCrashHead(f, h); }
  if (!okHead) { f.close(); s.send(422, "text/plain", "damaged crash capture"); return; }
  beginStream(s, "text/csv", "rover-crash.csv");
  String out = String("# crash capture: ") + h.reason + "\n" + telCsvHeader();
  TelRec r;
  while (true) {
    size_t n;
    { FsLock l; n = f.read((uint8_t *)&r, sizeof(r)); }
    if (n != sizeof(r)) break;
    appendTel(out, r);
    chunk(s, out);
  }
  f.close();
  chunk(s, out, true);
  s.sendContent("");
}

String logFileListJson(bool card) {
  FsLock l;
  String o = "[";
  bool firstItem = true;
  auto add = [&](const String &path, size_t size) {
    if (!firstItem) o += ',';
    firstItem = false;
    o += "{\"p\":\"" + jsonEsc(path.c_str()) + "\",\"s\":" + String((unsigned long)size) + "}";
  };
  if (card) {
    if (!cardOk) return "[]";
    sdList("/rover", [&](const char *day, bool isDir, uint64_t) {
      if (!isDir) return;
      String dp = String("/rover/") + day;
      sdList(dp.c_str(), [&](const char *name, bool dir2, uint64_t size) { if (!dir2) add(dp + "/" + name, size); });
    });
  } else if (flashOk) {
    for (const char *dir : {"/ev", "/tl", "/cr"}) {
      File d = LittleFS.open(dir);
      if (!d) continue;
      for (File f = d.openNextFile(); f; f = d.openNextFile()) add(String(dir) + "/" + f.name(), f.size());
    }
  }
  return o + "]";
}

void logStreamFile(WebServer &s, const String &path, bool card) {
  if (path.indexOf("..") >= 0) { s.send(400, "text/plain", "bad path"); return; }
  String name = path.substring(path.lastIndexOf('/') + 1);
  const char *type = name.endsWith(".csv") ? "text/csv" : "application/octet-stream";
  uint8_t b[1024];
  if (card) {
    SdReader r;
    bool ok;
    { FsLock l; ok = cardOk && r.open(path.c_str()); }
    if (!ok) { s.send(404, "text/plain", "not found"); return; }
    beginStream(s, type, name.c_str());
    for (;;) {
      size_t n;
      { FsLock l; n = cardOk ? r.read(b, sizeof(b)) : 0; }
      if (!n) break;
      s.sendContent((const char *)b, n);
    }
    { FsLock l; r.close(); }
    s.sendContent("");
    return;
  }
  File f;
  { FsLock l; if (flashOk) f = LittleFS.open(path); }
  if (!f || f.isDirectory()) { s.send(404, "text/plain", "not found"); return; }
  beginStream(s, type, name.c_str());
  for (;;) {
    size_t n;
    { FsLock l; n = f.read(b, sizeof(b)); }
    if (!n) break;
    s.sendContent((const char *)b, n);
  }
  f.close();
  s.sendContent("");
}





LogStatus logStatus() {
  FsLock l;
  LogStatus st;
  memset(&st, 0, sizeof(st));
  st.cardFs = "none";
  st.flashOk = flashOk;
  if (flashOk) { st.flashUsed = LittleFS.usedBytes(); st.flashTotal = LittleFS.totalBytes(); }
  st.cardWanted = cardWanted;
  st.cardOk = cardOk;
  st.cardEjected = cardEjected;
  if (cardOk) {
    st.cardTotal = sdTotalBytes();
    st.cardUsed = st.cardTotal - sdFreeBytes();
    st.cardFs = sdFsName();
  }
  uint32_t lo, hi;
  size_t bytes;
  int count;
  scanDir("/ev", lo, hi, bytes, count);
  st.events = bytes;
  scanDir("/tl", lo, hi, bytes, count);
  st.telRecords = bytes / sizeof(TelRec);
  scanDir("/cr", lo, hi, bytes, count);
  st.crashes = count;
  return st;
}

String logStatusJson() {
  LogStatus st = logStatus();
  char b[520];
  snprintf(b, sizeof(b),
           "{\"flash\":%s,\"flashUsed\":%u,\"flashTotal\":%u,\"cardWanted\":%s,\"card\":%s,\"ejected\":%s,"
           "\"cardUsed\":%llu,\"cardTotal\":%llu,\"eventBytes\":%lu,\"telRecords\":%lu,\"telHours\":%.2f,\"crashes\":%lu,"
           "\"store\":%u,\"idle\":%s,\"part\":\"%s\",\"partSize\":%u,\"telMaxHours\":%.1f,\"psram\":%u,\"cardFs\":\"%s\"}",
           st.flashOk ? "true" : "false", (unsigned)st.flashUsed, (unsigned)st.flashTotal, st.cardWanted ? "true" : "false",
           st.cardOk ? "true" : "false", st.cardEjected ? "true" : "false", (unsigned long long)st.cardUsed,
           (unsigned long long)st.cardTotal, (unsigned long)st.events, (unsigned long)st.telRecords,
           st.telRecords / 36000.0, (unsigned long)st.crashes, g.cfg.logStore, g.cfg.logIdle ? "true" : "false", logPart, (unsigned)logPartSize,
           TL_BUDGET / (double)sizeof(TelRec) / 36000.0, (unsigned)ESP.getPsramSize(), st.cardFs);
  return b;
}

// ---------------------------------------------------------- support bundle --
static String jsonStr(const String &in) {
  String o;
  o.reserve(in.length() + 16);
  o += '"';
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if (c == '\r') continue;
    else if ((uint8_t)c < 32) o += ' ';
    else o += c;
  }
  o += '"';
  return o;
}

static String lastEventLines(int maxLines) {
  FsLock l;
  uint32_t lo, hi;
  size_t bytes;
  int count;
  scanDir("/ev", lo, hi, bytes, count);
  String text;
  for (uint32_t i = (hi > lo + 1 ? hi - 1 : lo); count && i <= hi; i++) {
    File f = LittleFS.open(idxName("/ev", i, "csv"));
    if (!f) continue;
    text += f.readString();
    f.close();
  }
  int lines = 0;
  int pos = text.length();
  while (pos > 0 && lines <= maxLines) {
    pos = text.lastIndexOf('\n', pos - 1);
    if (pos < 0) { pos = 0; break; }
    lines++;
  }
  return text.substring(pos ? pos + 1 : 0);
}

void logStreamSupport(WebServer &s) {
  flushNow = true;
  delay(60);
  Settings c;
  Stats st;
  FaultLog lg;
  GnssData gn;
  PadInput pad;
  SysData sy;
  uint32_t faults;
  {
    Guard lk;
    c = g.cfg;
    st = g.stats;
    lg = g.log;
    gn = g.gnss;
    pad = g.pad;
    sy = g.sys;
    faults = allFaults(g);
  }
  char fname[48];
  snprintf(fname, sizeof(fname), "rover-support-%lu.json", (unsigned long)st.poweredS);
  beginStream(s, "application/json", fname);
  String o;
  o.reserve(4096);
  o += "{\"firmware\":\"" FW_VERSION "\",\"built\":\"" __DATE__ " " __TIME__ "\"";
  o += ",\"uptime_s\":" + String(millis() / 1000) + ",\"reset\":\"" + resetReason() + "\"";
  o += ",\"heap_free\":" + String(ESP.getFreeHeap()) + ",\"heap_min\":" + String(ESP.getMinFreeHeap());
  o += ",\"psram_free\":" + String(ESP.getFreePsram()) + ",\"psram\":" + String(ESP.getPsramSize());
  o += ",\"flash\":" + String(ESP.getFlashChipSize()) + ",\"sketch\":" + String(ESP.getSketchSize());
  o += ",\"clock\":" + String(clockKnown() ? (uint32_t)time(nullptr) : 0);
  o += ",\"faults_now\":[";
  bool firstF = true;
  for (int b = 0; b < FAULT_COUNT; b++)
    if (faults & (1u << b)) { if (!firstF) o += ','; firstF = false; o += "\"" + String(faultName(b)) + "\""; }
  o += "],\"counters\":{\"powered_s\":" + String(st.poweredS) + ",\"driving_s\":" + String(st.drivingS) +
       ",\"odo_m\":" + String(st.odoM, 1) + ",\"energy_wh\":" + String(st.energyWh, 1) + ",\"boots\":" + String(st.boots) +
       ",\"estops\":" + String(st.estops) + "}";
  o += ",\"fault_log\":[";
  for (int i = 0; i < lg.count; i++) {
    int idx = (lg.head - 1 - i + 32) % 32;
    if (i) o += ',';
    o += "{\"at\":" + String(lg.e[idx].poweredS) + ",\"f\":\"" + faultName(lg.e[idx].bit) + "\"}";
  }
  o += "],\"settings\":" + settingsDump(c);
  chunk(s, o);
  // I2C devices present
  o += ",\"i2c\":[";
  bool firstA = true;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (i2cProbe(a)) {
      char b[8];
      snprintf(b, sizeof(b), "\"0x%02X\"", a);
      if (!firstA) o += ',';
      firstA = false;
      o += b;
    }
  }
  o += "],\"network\":" + netStatusJson();
  o += ",\"gnss\":{\"active\":" + String(gn.active ? "true" : "false") + ",\"baud\":" + String(gn.baud) +
       ",\"fix\":" + String(gn.fix) + ",\"sats\":" + String(gn.sats) + ",\"hdop\":" + String(gn.hdop, 2) +
       ",\"age_ms\":" + String(gn.ms ? millis() - gn.ms : 0) + ",\"fence\":" + String(gn.fenceSet ? "true" : "false") + "}";
  o += ",\"gamepad\":{\"connected\":" + String(pad.connected ? "true" : "false") + ",\"name\":\"" + jsonEsc(pad.name) +
       "\",\"battery\":" + String(pad.battery) + "}";
  o += ",\"log_storage\":" + logStatusJson();
  chunk(s, o, true);
  // events
  o += ",\"events_csv\":" + jsonStr(lastEventLines(500));
  chunk(s, o, true);
  // last 10 minutes of telemetry
  o += String(",\"telemetry_csv\":\"") + telCsvHeader();
  o.replace("\n", "\\n");
  {
    uint32_t lo, hi;
    size_t bytes;
    int count;
    { FsLock l; scanDir("/tl", lo, hi, bytes, count); }
    uint32_t from = st.poweredS > 600 ? st.poweredS - 600 : 0;
    for (uint32_t i = (hi > lo + 3 ? hi - 3 : lo); count && i <= hi; i++) {
      File f;
      { FsLock l; f = LittleFS.open(idxName("/tl", i, "bin")); }
      if (!f) continue;
      TelRec r;
      for (;;) {
        size_t n;
        { FsLock l; n = f.read((uint8_t *)&r, sizeof(r)); }
        if (n != sizeof(r)) break;
        if (r.powered < from) continue;
        String line;
        appendTel(line, r);
        line.replace("\n", "\\n");
        o += line;
        chunk(s, o);
      }
      f.close();
    }
  }
  o += "\"";
  // crash captures, decimated to 10 Hz
  o += ",\"crashes\":[";
  {
    uint32_t lo, hi;
    size_t bytes;
    int count;
    { FsLock l; scanDir("/cr", lo, hi, bytes, count); }
    bool firstC = true;
    for (uint32_t i = hi; count && i >= lo && i > 0; i--) {
      File f;
      { FsLock l; f = LittleFS.open(idxName("/cr", i, "bin")); }
      if (!f) continue;
      CrashHead h;
      if (!readCrashHead(f, h)) { f.close(); continue; }
      if (!firstC) o += ',';
      firstC = false;
      o += "{\"reason\":\"" + jsonEsc(h.reason) + "\",\"powered\":" + String(h.powered) + ",\"csv\":\"" + telCsvHeader();
      o.replace("\n", "\\n");
      TelRec r;
      for (int k = 0;; k++) {
        size_t n;
        { FsLock l; n = f.read((uint8_t *)&r, sizeof(r)); }
        if (n != sizeof(r)) break;
        if (k % 5) continue;
        String line;
        appendTel(line, r);
        line.replace("\n", "\\n");
        o += line;
        chunk(s, o);
      }
      f.close();
      o += "\"}";
    }
  }
  o += "]";
  chunk(s, o, true);
  o += ",\"console\":" + jsonStr(Con.tail(64 * 1024));
  o += "}";
  chunk(s, o, true);
  s.sendContent("");
}
