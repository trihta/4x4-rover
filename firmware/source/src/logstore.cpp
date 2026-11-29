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
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <sys/time.h>
#include <esp_system.h>
#include <esp_partition.h>
#include <esp_heap_caps.h>
#include <vector>
#include "config.h"
#include "state.h"
#include "settings.h"
#include "logstore.h"
#include "net.h"
#include "drivers/i2cbus.h"
#include "debug.h"

// ---------------------------------------------------------------- console --
static const size_t CON_RING = 64 * 1024;
static char *conRing = nullptr;
static size_t conHead = 0, conCount = 0;
static portMUX_TYPE conMux = portMUX_INITIALIZER_UNLOCKED;
ConsoleTee Con;

static void conPut(const uint8_t *b, size_t n) {
  if (!conRing) return;
  portENTER_CRITICAL(&conMux);
  for (size_t i = 0; i < n; i++) {
    conRing[conHead] = (char)b[i];
    conHead = (conHead + 1) % CON_RING;
    if (conCount < CON_RING) conCount++;
  }
  portEXIT_CRITICAL(&conMux);
}
// complete lines also go to the Debug tab's console view
static char conLine[150];
static size_t conLineLen = 0;
static portMUX_TYPE lineMux = portMUX_INITIALIZER_UNLOCKED;
static void conLines(const uint8_t *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    char done[150];
    bool have = false;
    portENTER_CRITICAL(&lineMux);
    if (b[i] == '\n') {
      conLine[conLineLen] = 0;
      strlcpy(done, conLine, sizeof(done));
      conLineLen = 0;
      have = true;
    } else if (b[i] != '\r' && conLineLen < sizeof(conLine) - 1) {
      conLine[conLineLen++] = (char)b[i];
    }
    portEXIT_CRITICAL(&lineMux);
    if (have && done[0]) dbgRaw(DBG_CON, done);
  }
}
size_t ConsoleTee::write(uint8_t c) { conPut(&c, 1); conLines(&c, 1); return Serial.write(c); }
size_t ConsoleTee::write(const uint8_t *buf, size_t n) { conPut(buf, n); conLines(buf, n); return Serial.write(buf, n); }
String ConsoleTee::tail(size_t maxBytes) {
  String s;
  if (!conRing) return s;
  portENTER_CRITICAL(&conMux);
  size_t n = conCount < maxBytes ? conCount : maxBytes;
  size_t start = (conHead + CON_RING - n) % CON_RING;
  portEXIT_CRITICAL(&conMux);
  s.reserve(n + 1);
  for (size_t i = 0; i < n; i++) s += conRing[(start + i) % CON_RING];
  return s;
}

// ---------------------------------------------------------------- records --
struct __attribute__((packed)) TelRec {
  uint32_t unix;        // 0 = clock not set
  uint32_t powered;     // lifetime powered seconds
  uint32_t upMs;        // uptime
  uint16_t vbat_cv;     // 0.01 V
  int16_t  cur_ca;      // 0.01 A
  uint8_t  soc, state, src, mode;
  int8_t   temp[4];     // C, -128 none
  int16_t  roll_cd, pitch_cd;
  int16_t  out[4];      // per mille, signed
  int16_t  pps[4];
  uint16_t aux;
  uint32_t faults;
  int32_t  lat_e7, lon_e7;
  uint16_t speed_cms;
  uint8_t  fix, sats;
  // format 2 (2.9.2): what was asked, brakes, heading, more GNSS, memory
  int8_t   inX, inY;      // driver input, percent; -128 = none (Pi drives by side targets)
  int8_t   tgt[2];        // side targets before ramping, percent
  uint8_t  flags;         // TF_* bits
  uint16_t hdg_dd;        // compass heading, 0.1 degree; 0xFFFF = none
  int16_t  yaw_ds;        // yaw rate, 0.1 deg/s (IMU)
  int16_t  alt_m;         // GNSS altitude, m
  uint8_t  hdop_d;        // GNSS HDOP x10, 255 = none
  uint16_t heapKB;        // free internal RAM, KB
};
static_assert(sizeof(TelRec) == 76, "TelRec size");
enum : uint8_t { TF_BRAKE_L = 1, TF_BRAKE_R = 2, TF_BRAKE_REQ = 4, TF_CUT = 8, TF_ARMED = 16, TF_HDG_OK = 32 };
// Record format of the files in /tl and /cr. A different format on the flash
// (older firmware) is cleared at start-up, because the records no longer line up.
static const char *LOG_FORMAT = "2";

struct __attribute__((packed)) CrashHead {
  uint32_t magic;       // 'RVCR'
  uint16_t version, count;
  uint32_t unix, powered;
  char reason[40];
};
static const uint32_t CRASH_MAGIC = 0x52435652;

struct EventMsg {
  uint32_t ms, powered, unix;
  char type[10];
  char text[100];
};

static const size_t EV_FILE_MAX = 64 * 1024;
static const size_t TL_FILE_MAX = 256 * 1024;
// Budgets follow the size of the log area: about 15 % events, 55 % telemetry,
// the rest crash captures (186 KB each). Full 16 MB layout: 9.8 MB area.
static size_t EV_BUDGET = 1536 * 1024, TL_BUDGET = 6 * 1024 * 1024;
static int CRASH_KEEP = 10;
static const char *logPart = "none";       // partition the logs live in
static size_t logPartSize = 0;
static const int CRASH_HZ = 50, CRASH_S = 60, CRASH_AFTER_MS = 5000;
static const int CRASH_N = CRASH_HZ * CRASH_S;

static QueueHandle_t evQueue = nullptr;
static SemaphoreHandle_t fsMutex = nullptr;
struct FsLock {
  FsLock() { xSemaphoreTakeRecursive(fsMutex, portMAX_DELAY); }
  ~FsLock() { xSemaphoreGiveRecursive(fsMutex); }
};

static bool flashOk = false;
static SPIClass sdSpi(HSPI);
static bool cardOk = false, cardEjected = false, cardWanted = false;
static uint32_t cardRetryMs = 0;
static String cardDay;            // current SD folder

static TelRec *crashRing = nullptr;
static int crashHead = 0, crashFill = 0;
static const size_t TEL_BUF = 4096;
static uint8_t *telBuf = nullptr;        // in PSRAM
static size_t telLen = 0;
static String evBuf;
static volatile bool flushNow = false;

// index of the newest file in each internal folder (files are NNNNNN.ext)
static uint32_t evIdx = 0, tlIdx = 0, crIdx = 0;

// ---------------------------------------------------------------- helpers --
static bool clockKnown() { return time(nullptr) > 1700000000; }

static void isoTime(uint32_t unix, char *out, size_t n) {
  if (!unix) { out[0] = 0; return; }
  time_t t = unix;
  struct tm tmv;
  gmtime_r(&t, &tmv);
  strftime(out, n, "%Y-%m-%d %H:%M:%S", &tmv);
}

static String idxName(const char *dir, uint32_t i, const char *ext) {
  char b[32];
  snprintf(b, sizeof(b), "%s/%06lu.%s", dir, (unsigned long)i, ext);
  return b;
}

// lowest/highest index and total size of the numbered files in a folder
static void scanDir(const char *dir, uint32_t &lo, uint32_t &hi, size_t &bytes, int &count) {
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

static String telCsvHeader() {
  return "time,powered_s,uptime_s,state,source,mode,battery_V,current_A,soc_pct,temp_left_C,temp_right_C,"
         "temp_battery_C,temp_ambient_C,roll_deg,pitch_deg,out_FL,out_RL,out_FR,out_RR,pps_FL,pps_RL,pps_FR,pps_RR,"
         "aux,faults,lat,lon,speed_mps,fix,sats,input_steer,input_throttle,target_L,target_R,brake_L,brake_R,"
         "brake_requested,power_cut,armed,heading_deg,heading_ok,yaw_rate_dps,altitude_m,hdop,free_ram_KB\n";
}

static void telCsvLine(const TelRec &r, String &o) {
  char t[24], b[360];
  isoTime(r.unix, t, sizeof(t));
  char tc[4][6];
  for (int i = 0; i < 4; i++) {
    if (r.temp[i] == -128) tc[i][0] = 0;
    else snprintf(tc[i], 6, "%d", r.temp[i]);
  }
  char pos[48] = ",";
  if (r.fix) snprintf(pos, sizeof(pos), "%.7f,%.7f", r.lat_e7 / 1e7, r.lon_e7 / 1e7);
  char in[24] = ",";
  if (r.inX != -128) snprintf(in, sizeof(in), "%.2f,%.2f", r.inX / 100.0, r.inY / 100.0);
  char hdg[12] = "";
  if (r.hdg_dd != 0xFFFF) snprintf(hdg, sizeof(hdg), "%.1f", r.hdg_dd / 10.0);
  char gx[24] = ",";
  if (r.fix) snprintf(gx, sizeof(gx), "%d,%.1f", r.alt_m, r.hdop_d / 10.0);
  char tail[160];
  snprintf(tail, sizeof(tail), ",%s,%.2f,%.2f,%u,%u,%u,%u,%u,%s,%u,%.1f,%s,%u", in, r.tgt[0] / 100.0, r.tgt[1] / 100.0,
           !!(r.flags & TF_BRAKE_L), !!(r.flags & TF_BRAKE_R), !!(r.flags & TF_BRAKE_REQ), !!(r.flags & TF_CUT),
           !!(r.flags & TF_ARMED), hdg, !!(r.flags & TF_HDG_OK), r.yaw_ds / 10.0, gx, r.heapKB);
  snprintf(b, sizeof(b),
           "%s,%lu,%.2f,%s,%s,%u,%.2f,%.2f,%s,%s,%s,%s,%s,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,0x%02X,0x%08lX,%s,%.2f,%u,%u\n",
           t, (unsigned long)r.powered, r.upMs / 1000.0, stateName(r.state), srcName(r.src), r.mode, r.vbat_cv / 100.0,
           r.cur_ca / 100.0, r.soc == 255 ? "" : String(r.soc).c_str(), tc[0], tc[1], tc[2], tc[3], r.roll_cd / 100.0,
           r.pitch_cd / 100.0, r.out[0] / 1000.0, r.out[1] / 1000.0, r.out[2] / 1000.0, r.out[3] / 1000.0, r.pps[0],
           r.pps[1], r.pps[2], r.pps[3], r.aux, (unsigned long)r.faults, pos, r.speed_cms / 100.0, r.fix, r.sats);
  size_t n = strlen(b);
  if (n && b[n - 1] == '\n') b[n - 1] = 0;   // the format-2 columns go before the line end
  o += b;
  o += tail;
  o += '\n';
}

static String evCsvHeader() { return "time,powered_s,uptime_s,type,text\n"; }

static void evCsvLine(const EventMsg &e, String &o) {
  char t[24], b[200];
  isoTime(e.unix, t, sizeof(t));
  String text = e.text;
  text.replace("\"", "'");
  snprintf(b, sizeof(b), "%s,%lu,%.1f,%s,\"%s\"\n", t, (unsigned long)e.powered, e.ms / 1000.0, e.type, text.c_str());
  o += b;
}

// ------------------------------------------------------------------- events --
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
}

// ------------------------------------------------------------------ SD card --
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
    ensureDir(SD, "/rover");
    ensureDir(SD, d);
  }
}

static void cardFail(const char *why) {
  if (cardOk) logEvent("log", "SD card %s, logging to internal flash", why);
  cardOk = false;
  SD.end();
  cardRetryMs = millis();
}

static void cardTryMount() {
  if (cardOk || cardEjected) return;
  sdSpi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (SD.begin(SD_CS, sdSpi, SD_SPI_MHZ * 1000000UL, "/sd", 5) && SD.cardType() != CARD_NONE) {
    cardOk = true;
    cardDay = "";
    logEvent("log", "SD card mounted, %llu MB", (unsigned long long)(SD.totalBytes() / (1024 * 1024)));
  } else {
    SD.end();
  }
  cardRetryMs = millis();
}

static void cardMakeRoom() {
  if (!cardOk) return;
  if (SD.usedBytes() < SD.totalBytes() / 10 * 9) return;
  File d = SD.open("/rover");
  String oldest;
  if (d && d.isDirectory()) {
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      String p = String("/rover/") + f.name();
      if (p == cardDay) continue;
      if (!oldest.length() || p < oldest) oldest = p;
    }
  }
  if (!oldest.length()) return;
  File od = SD.open(oldest);
  if (od) {
    for (File f = od.openNextFile(); f; f = od.openNextFile()) {
      String p = oldest + "/" + f.name();
      f.close();
      SD.remove(p);
    }
    od.close();
  }
  SD.rmdir(oldest);
  logEvent("log", "SD card nearly full, deleted %s", oldest.c_str());
}

static bool cardAppend(const String &file, const String &text, const String &header) {
  if (!cardOk) return false;
  cardFolder();
  String p = cardDay + "/" + file;
  bool isNew = !SD.exists(p);
  File f = SD.open(p, FILE_APPEND);
  if (!f) { cardFail("write failed"); return false; }
  size_t want = (isNew ? header.length() : 0) + text.length(), got = 0;
  if (isNew) got += f.print(header);
  got += f.print(text);
  f.close();
  if (got != want) { cardFail("write failed"); return false; }
  return true;
}

static String cardTelFile() {
  if (!clockKnown()) return "telemetry2.csv";
  time_t t = time(nullptr);
  struct tm tmv;
  gmtime_r(&t, &tmv);
  char b[24];
  strftime(b, sizeof(b), "telem-%H.csv", &tmv);   // "telem": format 2 columns (was tel-HH.csv)
  return b;
}

// ------------------------------------------------------------------ flushes --
static bool loggingOff() { return g.cfg.logStore == 3; }   // single byte read, no lock needed

static void flushEvents() {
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

static void flushTelemetry() {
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
      telCsvLine(r, csv);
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
  h.version = 2;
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
    for (int i = 0; i < crashFill; i++) telCsvLine(crashRing[(start + i) % CRASH_N], csv);
    char name[40];
    if (clockKnown()) {
      time_t t = time(nullptr);
      struct tm tmv;
      gmtime_r(&t, &tmv);
      strftime(name, sizeof(name), "crash-%H%M%S.csv", &tmv);
    } else {
      snprintf(name, sizeof(name), "crash-%lu.csv", (unsigned long)h.powered);
    }
    cardAppend(name, csv, "");
  }
  logEvent("log", "crash capture saved: %s", reason);
}

// ================================================================== init ==
void logInit() {
  fsMutex = xSemaphoreCreateRecursiveMutex();
  evQueue = xQueueCreate(48, sizeof(EventMsg));
  conRing = (char *)ps_malloc(CON_RING);   // no PSRAM: no console ring, the rest still works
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
    if (fmt != LOG_FORMAT) {
      int gone = 0;
      for (const char *dir : {"/tl", "/cr"}) {
        File d = LittleFS.open(dir);
        std::vector<String> names;
        for (File f = d.openNextFile(); f; f = d.openNextFile()) names.push_back(String(dir) + "/" + f.name());
        d.close();
        for (auto &n : names) gone += LittleFS.remove(n);
      }
      if (File ff = LittleFS.open("/logfmt", FILE_WRITE)) { ff.print(LOG_FORMAT); ff.close(); }
      if (gone) logEvent("log", "telemetry format %s: %d older telemetry/crash files cleared (events kept)", LOG_FORMAT, gone);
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

static const char *resetReason() {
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
    r.flags = (d.sideBrake[0] ? TF_BRAKE_L : 0) | (d.sideBrake[1] ? TF_BRAKE_R : 0) | (d.brakeReq ? TF_BRAKE_REQ : 0) |
              (d.cut ? TF_CUT : 0) | (d.armed ? TF_ARMED : 0) |
              (sn.magOk && c.magR > 0 && !sn.magDisturbed ? TF_HDG_OK : 0);
    r.hdg_dd = sn.magOk ? (uint16_t)lroundf(sn.heading * 10) % 3600 : 0xFFFF;
    r.yaw_ds = (int16_t)constrain(lroundf(sn.gz * 10), -32768L, 32767L);
    r.heapKB = (uint16_t)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    if (crashRing) {
      crashRing[crashHead] = r;
      crashHead = (crashHead + 1) % CRASH_N;
      if (crashFill < CRASH_N) crashFill++;
    }
    // telemetry: 10/s while armed; while parked once a second only if wanted
    int every = d.armed ? CRASH_HZ / 10 : CRASH_HZ;
    bool record = c.logStore != 3 && (d.armed || c.logIdle);
    if (record && tick % every == 0) {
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
    while (xQueueReceive(evQueue, &e, 0) == pdTRUE) evCsvLine(e, evBuf);
    if (evBuf.length() > 2048 || (evBuf.length() && now - lastEvFlush > 1000)) {
      flushEvents();
      lastEvFlush = now;
    }

    // ---- SD card health, every 10 s
    if (cardWanted && !cardOk && !cardEjected && now - cardRetryMs > 10000) cardTryMount();
    if (!cardWanted && cardOk) { SD.end(); cardOk = false; }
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
      telCsvLine(r, out);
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
    if (f.read((uint8_t *)&h, sizeof(h)) == sizeof(h) && h.magic == CRASH_MAGIC) {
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
  f.read((uint8_t *)&h, sizeof(h));
  beginStream(s, "text/csv", "rover-crash.csv");
  String out = String("# crash capture: ") + h.reason + "\n" + telCsvHeader();
  TelRec r;
  while (true) {
    size_t n;
    { FsLock l; n = f.read((uint8_t *)&r, sizeof(r)); }
    if (n != sizeof(r)) break;
    telCsvLine(r, out);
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
    File d = SD.open("/rover");
    if (d && d.isDirectory())
      for (File day = d.openNextFile(); day; day = d.openNextFile()) {
        if (!day.isDirectory()) continue;
        String dp = String("/rover/") + day.name();
        for (File f = day.openNextFile(); f; f = day.openNextFile()) add(dp + "/" + f.name(), f.size());
      }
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
  File f;
  {
    FsLock l;
    if (card) { if (cardOk) f = SD.open(path); }
    else if (flashOk) f = LittleFS.open(path);
  }
  if (!f || f.isDirectory()) { s.send(404, "text/plain", "not found"); return; }
  String name = path.substring(path.lastIndexOf('/') + 1);
  beginStream(s, name.endsWith(".csv") ? "text/csv" : "application/octet-stream", name.c_str());
  uint8_t b[1024];
  for (;;) {
    size_t n;
    { FsLock l; n = f.read(b, sizeof(b)); }
    if (!n) break;
    s.sendContent((const char *)b, n);
  }
  f.close();
  s.sendContent("");
}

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
  SD.end();
  cardOk = false;
  cardEjected = true;
  logEvent("log", "SD card ejected, safe to remove");
}

void logCardMount() {
  cardEjected = false;
  FsLock l;
  cardTryMount();
}

void logSetTimeFromBrowser(uint32_t unixTime) {
  if (clockKnown() || unixTime < 1700000000) return;
  struct timeval tv = {(time_t)unixTime, 0};
  settimeofday(&tv, nullptr);
  { Guard lk; g.sys.clockSet = true; }
  logEvent("clock", "time set from the browser");
}

LogStatus logStatus() {
  FsLock l;
  LogStatus st;
  memset(&st, 0, sizeof(st));
  st.flashOk = flashOk;
  if (flashOk) { st.flashUsed = LittleFS.usedBytes(); st.flashTotal = LittleFS.totalBytes(); }
  st.cardWanted = cardWanted;
  st.cardOk = cardOk;
  st.cardEjected = cardEjected;
  if (cardOk) { st.cardUsed = SD.usedBytes(); st.cardTotal = SD.totalBytes(); }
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
           "\"store\":%u,\"idle\":%s,\"part\":\"%s\",\"partSize\":%u,\"telMaxHours\":%.1f,\"psram\":%u}",
           st.flashOk ? "true" : "false", (unsigned)st.flashUsed, (unsigned)st.flashTotal, st.cardWanted ? "true" : "false",
           st.cardOk ? "true" : "false", st.cardEjected ? "true" : "false", (unsigned long long)st.cardUsed,
           (unsigned long long)st.cardTotal, (unsigned long)st.events, (unsigned long)st.telRecords,
           st.telRecords / 36000.0, (unsigned long)st.crashes, g.cfg.logStore, g.cfg.logIdle ? "true" : "false", logPart, (unsigned)logPartSize,
           TL_BUDGET / (double)sizeof(TelRec) / 36000.0, (unsigned)ESP.getPsramSize());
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
  o += ",\"telemetry_csv\":\"" + telCsvHeader();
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
        telCsvLine(r, line);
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
      if (f.read((uint8_t *)&h, sizeof(h)) != sizeof(h) || h.magic != CRASH_MAGIC) { f.close(); continue; }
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
        telCsvLine(r, line);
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
  o += ",\"console\":" + jsonStr(Con.tail(CON_RING));
  o += "}";
  chunk(s, o, true);
  s.sendContent("");
}
