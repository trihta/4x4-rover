// ============================================================================
//  Log task: core 0, low priority, 50 Hz sampling.
//  Events (CSV text), telemetry black box (binary, 10 Hz armed / 1 Hz idle)
//  and crash captures (60 s before a fault at 50 Hz, held in PSRAM).
//  Internal flash: LittleFS on the "logs" partition, oldest files deleted
//  first. microSD: one folder per day with plain CSV files.
// ============================================================================
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <sys/time.h>
#include <esp_system.h>
#include <esp_partition.h>
#include <esp_heap_caps.h>
#include <vector>
#include "config.h"
#include "state.h"
#include "settings.h"
#include "logstore.h"
#include "logstore_int.h"
#include "sdcard.h"
#include "telrec.h"

static const size_t EV_FILE_MAX = 64 * 1024;
static const size_t TL_FILE_MAX = 256 * 1024;
// Budgets follow the size of the log area: about 15 % events, 55 % telemetry,
// the rest crash captures (186 KB each). Full 16 MB layout: 9.8 MB area.
static size_t EV_BUDGET = 1536 * 1024;
size_t TL_BUDGET = 6 * 1024 * 1024;
static int CRASH_KEEP = 10;
const char *logPart = "none";       // partition the logs live in
size_t logPartSize = 0;
static const int CRASH_HZ = 50, CRASH_S = 60, CRASH_AFTER_MS = 5000;
static const int CRASH_N = CRASH_HZ * CRASH_S;

static QueueHandle_t evQueue = nullptr;
SemaphoreHandle_t fsMutex = nullptr;

bool flashOk = false;
bool cardOk = false, cardEjected = false, cardWanted = false;

static TelRec *crashRing = nullptr;
static int crashHead = 0;
int crashFill = 0;
static const size_t TEL_BUF = 4096;
static uint8_t *telBuf = nullptr;        // in PSRAM
size_t telLen = 0;
static String evBuf;
volatile bool flushNow = false;
static uint32_t telLoopMaxUs = 0;        // worst control period since the last telemetry record

// index of the newest file in each internal folder (files are NNNNNN.ext)
uint32_t evIdx = 0, tlIdx = 0, crIdx = 0;

// ---------------------------------------------------------------- helpers --
bool clockKnown() { return time(nullptr) > 1700000000; }

String idxName(const char *dir, uint32_t i, const char *ext) {
  char b[32];
  snprintf(b, sizeof(b), "%s/%06lu.%s", dir, (unsigned long)i, ext);
  return b;
}

// lowest/highest index and total size of the numbered files in a folder
void scanDir(const char *dir, uint32_t &lo, uint32_t &hi, size_t &bytes, int &count) {
  lo = UINT32_MAX; hi = 0; bytes = 0; count = 0;
  File d = LittleFS.open(dir);
  if (!d || !d.isDirectory()) { lo = 0; return; }
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    uint32_t i = strtoul(f.name(), nullptr, 10);
    if (i < lo) lo = i;
    if (i > hi) hi = i;
    bytes += f.size();
    count++;
  }
  if (!count) lo = 0;
}

static void trimDir(const char *dir, const char *ext, size_t budget, int keepFiles) {
  uint32_t lo, hi;
  size_t bytes;
  int count;
  scanDir(dir, lo, hi, bytes, count);
  while (count > 1 && (bytes > budget || (keepFiles > 0 && count > keepFiles)) && lo < hi) {
    String p = idxName(dir, lo, ext);
    File f = LittleFS.open(p);
    size_t sz = f ? f.size() : 0;
    if (f) f.close();
    LittleFS.remove(p);
    bytes -= sz;
    count--;
    lo++;
  }
}

// Safety net under the per-folder budgets. A budget can be overshot by one
// file until that file rolls over, and LittleFS needs spare blocks to work, so
// before every write we keep at least 5 % of the area (128 KB or more) free:
// oldest telemetry goes first, then crash captures (the newest is always kept),
// then events. The file being written is never touched.
static uint32_t squeezeLogMs = 0;
static int squeezeCount = 0;
static size_t freeMin() { return logPartSize / 20 > 128 * 1024 ? logPartSize / 20 : 128 * 1024; }
static bool dropOldest(const char *dir, const char *ext, uint32_t current, int keep) {
  uint32_t lo, hi;
  size_t b;
  int n;
  scanDir(dir, lo, hi, b, n);
  if (n <= keep || lo >= current) return false;
  return LittleFS.remove(idxName(dir, lo, ext));
}
static void ensureFree(size_t need) {
  if (!flashOk) return;
  for (int guard = 0; guard < 64; guard++) {
    size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
    if (used < total && total - used >= need + freeMin()) break;
    if (!(dropOldest("/tl", "bin", tlIdx, 0) || dropOldest("/cr", "bin", UINT32_MAX, 1) ||
          dropOldest("/ev", "csv", evIdx, 0)))
      break;
    squeezeCount++;
  }
  if (squeezeCount && millis() - squeezeLogMs > 60000) {
    squeezeLogMs = millis();
    logEvent("log", "internal flash nearly full: deleted %d oldest log files", squeezeCount);
    squeezeCount = 0;
  }
}

static void ensureDir(fs::FS &fs, const char *dir) {
  if (!fs.exists(dir)) fs.mkdir(dir);
}

void appendTel(String &o, const TelRec &r) {
  char b[TEL_CSV_MAX];
  size_t n = telCsvLine(r, b, sizeof(b));
  o.concat(b, n);
}

static void appendEv(String &o, const EventMsg &e) {
  char b[EV_CSV_MAX];
  size_t n = evCsvLine(e, b, sizeof(b));
  o.concat(b, n);
}

// Reads and checks a crash file header; a damaged or foreign file is refused.
bool readCrashHead(File &f, CrashHead &h) {
  if (f.read((uint8_t *)&h, sizeof(h)) != sizeof(h)) return false;
  h.reason[sizeof(h.reason) - 1] = 0;
  return h.magic == CRASH_MAGIC && h.version == CRASH_VERSION;
}

// ------------------------------------------------------------------- events --
// The newest events, numbered from 1, for the Pi link (MSG_EVENT)
static const int EV_RING = 8;
static EventMsg evRing[EV_RING];
static uint32_t evCount = 0;
static portMUX_TYPE evMux = portMUX_INITIALIZER_UNLOCKED;

uint32_t logEventCount() {
  portENTER_CRITICAL(&evMux);
  uint32_t n = evCount;
  portEXIT_CRITICAL(&evMux);
  return n;
}

bool logEventGet(uint32_t number, EventMsg &out) {
  bool ok = false;
  portENTER_CRITICAL(&evMux);
  if (number >= 1 && number <= evCount && evCount - number < (uint32_t)EV_RING) {
    out = evRing[(number - 1) % EV_RING];
    ok = true;
  }
  portEXIT_CRITICAL(&evMux);
  return ok;
}

void logEvent(const char *type, const char *fmt, ...) {
  EventMsg e;
  e.ms = millis();
  e.unix = clockKnown() ? (uint32_t)time(nullptr) : 0;
  e.powered = g.stats.poweredS;   // plain 32-bit read, no lock: callers may hold the state lock
  strlcpy(e.type, type, sizeof(e.type));
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.text, sizeof(e.text), fmt, ap);
  va_end(ap);
  Con.printf("[%s] %s\n", e.type, e.text);
  if (evQueue) xQueueSend(evQueue, &e, 0);
  portENTER_CRITICAL(&evMux);
  evRing[evCount % EV_RING] = e;
  evCount++;
  portEXIT_CRITICAL(&evMux);
}

// ------------------------------------------------------------------ SD card --
// FAT16, FAT32 or exFAT through SdFat (sdcard.cpp). One folder per day.
static String cardDay;            // current SD folder
static uint32_t cardRetryMs = 0, cardFreeMs = 0;

static void cardFolder() {
  char d[32];
  if (clockKnown()) {
    time_t t = time(nullptr);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    strftime(d, sizeof(d), "/rover/%Y-%m-%d", &tmv);
  } else {
    uint32_t boots;
    { Guard lk; boots = g.stats.boots; }
    snprintf(d, sizeof(d), "/rover/boot-%05lu", (unsigned long)boots);
  }
  if (cardDay != d) {
    cardDay = d;
    sdMkdir(d);
  }
}

static void cardFail(const char *why) {
  if (cardOk) logEvent("log", "SD card %s, logging to internal flash", why);
  cardOk = false;
  sdUnmount();
  cardRetryMs = millis();
}

void cardTryMount() {
  if (cardOk || cardEjected) return;
  if (sdMount()) {
    cardOk = true;
    cardDay = "";
    cardFreeMs = millis();
    logEvent("log", "SD card mounted: %s, %llu MB, %llu MB free", sdFsName(),
             (unsigned long long)(sdTotalBytes() / (1024 * 1024)), (unsigned long long)(sdFreeBytes() / (1024 * 1024)));
  }
  cardRetryMs = millis();
}

void cardUnmount() {
  sdUnmount();
  cardOk = false;
}

// Over 90 % full: delete the oldest day folder (never today's).
static void cardMakeRoom() {
  if (!cardOk) return;
  uint64_t total = sdTotalBytes();
  if (!total || sdFreeBytes() > total / 10) return;
  String oldest;
  sdList("/rover", [&](const char *name, bool isDir, uint64_t) {
    if (!isDir) return;
    String p = String("/rover/") + name;
    if (p == cardDay) return;
    if (!oldest.length() || p < oldest) oldest = p;
  });
  if (!oldest.length()) return;
  sdRemoveDir(oldest.c_str());
  logEvent("log", "SD card nearly full, deleted %s", oldest.c_str());
}

static bool cardAppend(const String &file, const String &text, const char *header) {
  if (!cardOk) return false;
  cardFolder();
  String p = cardDay + "/" + file;
  if (!sdAppend(p.c_str(), header, text.c_str(), text.length())) { cardFail("write failed"); return false; }
  return true;
}

static String cardTelFile() {
  if (!clockKnown()) return "telemetry2.csv";
  time_t t = time(nullptr);
  struct tm tmv;
  gmtime_r(&t, &tmv);
  char b[24];
  strftime(b, sizeof(b), "telem-%H.csv", &tmv);   // "telem": format 2+ columns (was tel-HH.csv)
  return b;
}

// ------------------------------------------------------------------ flushes --
static bool loggingOff() { return g.cfg.logStore == 3; }   // single byte read, no lock needed

void flushEvents() {
  if (!evBuf.length()) return;
  if (loggingOff()) { evBuf = ""; return; }
  FsLock l;
  if (flashOk) {
    ensureFree(evBuf.length());
    String p = idxName("/ev", evIdx, "csv");
    File f = LittleFS.open(p, FILE_APPEND);
    if (f) {
      f.print(evBuf);
      size_t sz = f.size();
      f.close();
      if (sz > EV_FILE_MAX) { evIdx++; trimDir("/ev", "csv", EV_BUDGET, 0); }
    }
  }
  if (cardWanted) cardAppend("events.csv", evBuf, evCsvHeader());
  evBuf = "";
}

void flushTelemetry() {
  if (!telLen) return;
  FsLock l;
  uint8_t store;
  { Guard lk; store = g.cfg.logStore; }
  if (store == 3) { telLen = 0; return; }
  bool toCard = cardWanted && cardOk;
  bool toFlash = flashOk && (store != 1 || !toCard);
  if (toFlash) {
    ensureFree(telLen);
    String p = idxName("/tl", tlIdx, "bin");
    File f = LittleFS.open(p, FILE_APPEND);
    if (f) {
      f.write(telBuf, telLen);
      size_t sz = f.size();
      f.close();
      if (sz > TL_FILE_MAX) { tlIdx++; trimDir("/tl", "bin", TL_BUDGET, 0); }
    }
  }
  if (toCard) {
    String csv;
    csv.reserve(telLen * 2);
    for (size_t i = 0; i + sizeof(TelRec) <= telLen; i += sizeof(TelRec)) {
      TelRec r;
      memcpy(&r, telBuf + i, sizeof(r));
      appendTel(csv, r);
    }
    if (cardAppend(cardTelFile(), csv, telCsvHeader())) cardMakeRoom();
  }
  telLen = 0;
}

void logFlush() { flushNow = true; uint32_t t0 = millis(); while (flushNow && millis() - t0 < 1500) delay(10); }

static void writeCrash(const char *reason) {
  if (!crashRing || !crashFill || loggingOff()) return;
  FsLock l;
  CrashHead h;
  memset(&h, 0, sizeof(h));
  h.magic = CRASH_MAGIC;
  h.version = CRASH_VERSION;
  h.count = crashFill;
  h.unix = clockKnown() ? (uint32_t)time(nullptr) : 0;
  { Guard lk; h.powered = g.stats.poweredS; }
  strlcpy(h.reason, reason, sizeof(h.reason));
  int start = (crashHead - crashFill + CRASH_N) % CRASH_N;
  if (flashOk) {
    ensureFree(sizeof(h) + (size_t)crashFill * sizeof(TelRec));
    crIdx++;
    File f = LittleFS.open(idxName("/cr", crIdx, "bin"), FILE_WRITE);
    if (f) {
      f.write((const uint8_t *)&h, sizeof(h));
      for (int i = 0; i < crashFill; i++) f.write((const uint8_t *)&crashRing[(start + i) % CRASH_N], sizeof(TelRec));
      f.close();
    }
    trimDir("/cr", "bin", SIZE_MAX, CRASH_KEEP);
  }
  if (cardWanted && cardOk) {
    String csv = telCsvHeader();
    for (int i = 0; i < crashFill; i++) appendTel(csv, crashRing[(start + i) % CRASH_N]);
    char name[40];
    if (clockKnown()) {
      time_t t = time(nullptr);
      struct tm tmv;
      gmtime_r(&t, &tmv);
      strftime(name, sizeof(name), "crash-%H%M%S.csv", &tmv);
    } else {
      snprintf(name, sizeof(name), "crash-%lu.csv", (unsigned long)h.powered);
    }
    cardAppend(name, csv, nullptr);
  }
  logEvent("log", "crash capture saved: %s", reason);
}

// ================================================================== init ==
void logInit() {
  fsMutex = xSemaphoreCreateRecursiveMutex();
  evQueue = xQueueCreate(48, sizeof(EventMsg));
  conInit();
  crashRing = (TelRec *)ps_malloc(sizeof(TelRec) * CRASH_N);
  telBuf = (uint8_t *)ps_malloc(TEL_BUF);
  if (!telBuf) telBuf = (uint8_t *)malloc(TEL_BUF);
  // The 2.6 layout has a 9.8 MB "logs" area. A board updated over the web from
  // 2.5 still has the old layout: use its 1.5 MB "spiffs" area instead.
  for (const char *label : {"logs", "spiffs"}) {
    const esp_partition_t *pt = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, label);
    if (!pt) continue;
    logPart = label;
    logPartSize = pt->size;
    flashOk = LittleFS.begin(true, "/lfs", 10, label);
    break;
  }
  if (logPartSize) {
    EV_BUDGET = logPartSize * 15 / 100;
    TL_BUDGET = logPartSize * 55 / 100;   // 15 + 55 + 20 % leaves room for the file system
    CRASH_KEEP = constrain((int)(logPartSize * 20 / 100 / (sizeof(TelRec) * CRASH_N + 64)), 1, 10);
  }
  if (strcmp(logPart, "logs") != 0)
    Con.printf("Logs: the flash still has the old layout (%s). Install over USB with Erase Flash for the full 9.8 MB log area.\n",
               logPartSize ? "small log area" : "no log area");
  if (flashOk) {
    ensureDir(LittleFS, "/ev");
    ensureDir(LittleFS, "/tl");
    ensureDir(LittleFS, "/cr");
    // telemetry and crash records from older firmware have another size: clear them
    String fmt;
    if (File ff = LittleFS.open("/logfmt")) { fmt = ff.readString(); ff.close(); }
    if (fmt != TEL_FORMAT) {
      int gone = 0;
      for (const char *dir : {"/tl", "/cr"}) {
        File d = LittleFS.open(dir);
        std::vector<String> names;
        for (File f = d.openNextFile(); f; f = d.openNextFile()) names.push_back(String(dir) + "/" + f.name());
        d.close();
        for (auto &n : names) gone += LittleFS.remove(n);
      }
      if (File ff = LittleFS.open("/logfmt", FILE_WRITE)) { ff.print(TEL_FORMAT); ff.close(); }
      if (gone) logEvent("log", "telemetry format %s: %d older telemetry/crash files cleared (events kept)", TEL_FORMAT, gone);
    }
    uint32_t lo;
    size_t b;
    int n;
    scanDir("/ev", lo, evIdx, b, n);
    scanDir("/tl", lo, tlIdx, b, n);
    scanDir("/cr", lo, crIdx, b, n);
    tlIdx++;                                   // each power-up starts a new telemetry file
  }
  Con.printf("Logs: internal flash %s (%u KB free), PSRAM %u KB, crash ring %s\n", flashOk ? "ok" : "FAILED",
             flashOk ? (unsigned)((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024) : 0,
             (unsigned)(ESP.getPsramSize() / 1024), crashRing ? "ok" : "missing");
}

const char *resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brown-out (supply dipped)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_EXT: return "reset pin";
    default: return "unknown";
  }
}

// ================================================================== task ==
static const uint32_t CRASH_TRIGGERS = F_ESTOP | F_TILT | F_BAT_CUTOFF | F_TEMP_CUTOFF | (0xFu << 10) | F_GEOFENCE |
                                       F_PAD_LOST | F_RC_LOST | F_PI_LOST | F_WEB_LOST;

void logTask(void *) {
  {
    Settings c;
    { Guard lk; c = g.cfg; }
    logEvent("boot", "firmware %s started, reason: %s, J10 %s, Wi-Fi mode %u", FW_VERSION, resetReason(),
             c.j10Mode == 1 ? "Pololu" : c.j10Mode == 2 ? "GNSS" : "off", c.wifiMode);
  }
  TickType_t last = xTaskGetTickCount();
  uint32_t tick = 0;
  uint8_t pState = 0xFF, pSrc = 0xFF, pMode = 0xFF;
  uint32_t pFaults = 0;
  uint16_t pAux = 0xFFFF;
  bool pArmed = false, pPad = false, pEth = false, first = true;
  bool crashPending = false;
  uint32_t crashAt = 0, lastCrash = 0;
  char crashReason[40] = "";
  uint32_t lastEvFlush = 0;

  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000 / CRASH_HZ));
    tick++;
    uint32_t now = millis();

    SensorData sn;
    DriveData d;
    SysData sy;
    GnssData gn;
    PadInput pad;
    Settings c;
    uint32_t faults, powered;
    {
      Guard lk;
      sn = g.sens;
      d = g.drv;
      g.drv.loopPeriodMaxRecUs = 0;   // worst control period since the previous sample
      sy = g.sys;
      gn = g.gnss;
      pad = g.pad;
      c = g.cfg;
      faults = allFaults(g);
      powered = g.stats.poweredS;
    }
    cardWanted = c.logStore == 1 || c.logStore == 2;

    // ---- sample
    TelRec r;
    memset(&r, 0, sizeof(r));
    r.unix = clockKnown() ? (uint32_t)time(nullptr) : 0;
    r.powered = powered;
    r.upMs = now;
    r.vbat_cv = (uint16_t)constrain(lroundf(sn.vbat * 100), 0L, 65535L);
    r.cur_ca = (int16_t)constrain(lroundf(sn.current * 100), -32768L, 32767L);
    r.soc = sy.soc < 0 ? 255 : (uint8_t)lroundf(sy.soc);
    r.state = d.state;
    r.src = d.src;
    r.mode = d.mode;
    for (int i = 0; i < 4; i++) r.temp[i] = sn.tempOk[i] ? (int8_t)constrain(lroundf(sn.temp[i]), -127L, 127L) : -128;
    r.roll_cd = (int16_t)constrain(lroundf(sn.roll * 100), -32768L, 32767L);
    r.pitch_cd = (int16_t)constrain(lroundf(sn.pitch * 100), -32768L, 32767L);
    for (int w = 0; w < 4; w++) {
      float sign = d.sideOut[w < 2 ? 0 : 1] < 0 ? -1.0f : 1.0f;
      r.out[w] = (int16_t)lroundf(sign * d.duty[w] * 1000);
      r.pps[w] = (int16_t)constrain(lroundf(d.pps[w]), -32768L, 32767L);
    }
    r.aux = sy.auxState;
    r.faults = faults;
    bool fixNow = gn.active && gn.fix && now - gn.ms < 3000;
    if (fixNow) {
      r.lat_e7 = (int32_t)llround(gn.lat * 1e7);
      r.lon_e7 = (int32_t)llround(gn.lon * 1e7);
      r.speed_cms = (uint16_t)constrain(lroundf(gn.speed * 100), 0L, 65535L);
      r.fix = gn.fix;
      r.sats = gn.sats;
      r.alt_m = (int16_t)constrain(lroundf(gn.alt), -32768L, 32767L);
      r.hdop_d = (uint8_t)constrain(lroundf(gn.hdop * 10), 0L, 254L);
    } else {
      r.hdop_d = 255;
    }
    r.inX = d.inValid ? (int8_t)lroundf(constrain(d.inX, -1.0f, 1.0f) * 100) : -128;
    r.inY = d.inValid ? (int8_t)lroundf(constrain(d.inY, -1.0f, 1.0f) * 100) : 0;
    for (int s = 0; s < 2; s++) r.tgt[s] = (int8_t)lroundf(constrain(d.target[s], -1.0f, 1.0f) * 100);
    r.flags = (d.sideBrake[0] ? RF_BRAKE_L : 0) | (d.sideBrake[1] ? RF_BRAKE_R : 0) | (d.brakeReq ? RF_BRAKE_REQ : 0) |
              (d.cut ? RF_CUT : 0) | (d.armed ? RF_ARMED : 0) |
              (sn.magOk && c.magR > 0 && !sn.magDisturbed ? RF_HDG_OK : 0);
    r.hdg_dd = sn.magOk ? (uint16_t)lroundf(sn.heading * 10) % 3600 : 0xFFFF;
    r.yaw_ds = (int16_t)constrain(lroundf(sn.gz * 10), -32768L, 32767L);
    r.heapKB = (uint16_t)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    // control loop: the crash ring gets the worst period since the last 50 Hz
    // sample, telemetry the worst since the last telemetry record
    uint32_t loopUs = d.loopPeriodMaxRecUs;
    if (loopUs > telLoopMaxUs) telLoopMaxUs = loopUs;
    r.loop_ds = (uint16_t)min<uint32_t>(loopUs / 100, 65535);
    if (crashRing) {
      crashRing[crashHead] = r;
      crashHead = (crashHead + 1) % CRASH_N;
      if (crashFill < CRASH_N) crashFill++;
    }
    // telemetry: 10/s while armed; while parked once a second only if wanted
    int every = d.armed ? CRASH_HZ / 10 : CRASH_HZ;
    bool record = c.logStore != 3 && (d.armed || c.logIdle);
    if (record && tick % every == 0) {
      r.loop_ds = (uint16_t)min<uint32_t>(telLoopMaxUs / 100, 65535);
      telLoopMaxUs = 0;
      if (telLen + sizeof(r) > TEL_BUF) flushTelemetry();
      memcpy(telBuf + telLen, &r, sizeof(r));
      telLen += sizeof(r);
    }

    // ---- events from changes
    if (!first) {
      if (d.state != pState) logEvent("state", "%s -> %s", stateName(pState), stateName(d.state));
      if (d.src != pSrc) logEvent("source", "%s -> %s", srcName(pSrc), srcName(d.src));
      if (d.mode != pMode) logEvent("mode", "%s -> %s", modeName(pMode), modeName(d.mode));
      if (d.armed != pArmed) logEvent("arm", d.armed ? "armed (%s)" : "disarmed", srcName(d.src));
      uint32_t up = faults & ~pFaults, down = pFaults & ~faults;
      for (int b = 0; b < FAULT_COUNT; b++) {
        if (up & (1u << b)) logEvent("fault", "%s", faultName(b));
        if (down & (1u << b)) logEvent("cleared", "%s", faultName(b));
      }
      if (sy.auxState != pAux)
        for (int i = 0; i < AUX_COUNT; i++)
          if (((sy.auxState ^ pAux) >> i) & 1) logEvent("aux", "%s %s", c.auxName[i], (sy.auxState >> i) & 1 ? "on" : "off");
      if (pad.connected != pPad) logEvent("gamepad", pad.connected ? "connected %s" : "disconnected", pad.name);
      if (sy.ethUp != pEth) logEvent("network", sy.ethUp ? "Ethernet link up" : "Ethernet link down");
      // crash capture on a new serious fault or entering failsafe
      bool trig = (up & CRASH_TRIGGERS) || (d.state == ST_FAILSAFE && pState != ST_FAILSAFE);
      if (trig && !crashPending && (lastCrash == 0 || now - lastCrash > 30000)) {
        crashPending = true;
        crashAt = now + CRASH_AFTER_MS;
        int b = -1;
        for (int i = 0; i < FAULT_COUNT && b < 0; i++) if (up & CRASH_TRIGGERS & (1u << i)) b = i;
        strlcpy(crashReason, b >= 0 ? faultName(b) : stateName(d.state), sizeof(crashReason));
      }
    }
    first = false;
    pState = d.state; pSrc = d.src; pMode = d.mode; pArmed = d.armed; pFaults = faults; pAux = sy.auxState;
    pPad = pad.connected; pEth = sy.ethUp;
    if (crashPending && (int32_t)(now - crashAt) >= 0) {
      crashPending = false;
      lastCrash = now;
      writeCrash(crashReason);
    }

    // ---- drain events
    EventMsg e;
    while (xQueueReceive(evQueue, &e, 0) == pdTRUE) appendEv(evBuf, e);
    if (evBuf.length() > 2048 || (evBuf.length() && now - lastEvFlush > 1000)) {
      flushEvents();
      lastEvFlush = now;
    }

    // ---- SD card health, every 10 s
    if (cardWanted && !cardOk && !cardEjected && now - cardRetryMs > 10000) cardTryMount();
    if (!cardWanted && cardOk) cardUnmount();
    // free space on a big card is slow to count: keep a running estimate, recount every 10 min
    if (cardOk && now - cardFreeMs > 600000) { FsLock l; sdRefreshFree(); cardFreeMs = now; }
    bool cardFault = cardWanted && !cardOk;
    {
      Guard lk;
      g.sys.logCardOk = cardOk;
      if (cardFault) g.sys.faults |= F_LOG_CARD; else g.sys.faults &= ~F_LOG_CARD;
    }

    if (flushNow) {
      flushTelemetry();
      flushEvents();
      flushNow = false;
    }
  }
}

// =============================================================== commands ==
void logClear() {
  FsLock l;
  for (const char *dir : {"/ev", "/tl", "/cr"}) {
    File d = LittleFS.open(dir);
    if (!d) continue;
    std::vector<String> names;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) names.push_back(String(dir) + "/" + f.name());
    d.close();
    for (auto &n : names) LittleFS.remove(n);
  }
  evIdx = tlIdx = crIdx = 0;
  telLen = 0;
  crashFill = 0;
  logEvent("log", "logs cleared");
}

void logCardEject() {
  FsLock l;
  flushTelemetry();
  flushEvents();
  cardUnmount();
  cardEjected = true;
  logEvent("log", "SD card ejected, safe to remove");
}

void logCardMount() {
  cardEjected = false;
  FsLock l;
  cardTryMount();
}

void logSetTimeFrom(uint32_t unixTime, const char *source) {
  if (clockKnown() || unixTime < 1700000000) return;
  struct timeval tv = {(time_t)unixTime, 0};
  settimeofday(&tv, nullptr);
  { Guard lk; g.sys.clockSet = true; }
  logEvent("clock", "time set from %s", source);
}

void logSetTimeFromBrowser(uint32_t unixTime) { logSetTimeFrom(unixTime, "the browser"); }
