// ============================================================================
//  GNSS task: core 0, low priority. Reads NMEA from the module on J10.
// ============================================================================
#include <Arduino.h>
#include <Preferences.h>
#include <sys/time.h>
#include "config.h"
#include "state.h"
#include "settings.h"
#include "logstore.h"
#include "gnss.h"
#include "nmea.h"
#include "debug.h"

static HardwareSerial gpsSer(2);
static const uint32_t BAUDS[] = {9600, 38400, 115200, 57600, 19200, 4800};

struct Geo {
  uint32_t magic;
  bool homeSet;
  double homeLat, homeLon;
  uint8_t n;
  double lat[FENCE_MAX], lon[FENCE_MAX];
};
static Geo geo;
static SemaphoreHandle_t geoMutex = nullptr;
static const uint32_t GEO_MAGIC = 0x47454F31;

struct TrackPt { float dLat, dLon; };   // offset from trackRef in degrees (float is enough near the rover)
static const int TRACK_N = 900;
static TrackPt *track = nullptr;
static int trackHead = 0, trackFill = 0;
static double trackRefLat = 0, trackRefLon = 0, lastTrackLat = 0, lastTrackLon = 0;

static void geoSave() {
  Preferences p;
  if (p.begin("geo", false)) { p.putBytes("g", &geo, sizeof(geo)); p.end(); }
}

static double distM(double la1, double lo1, double la2, double lo2) {
  const double R = 6371000.0, D = M_PI / 180.0;
  double dla = (la2 - la1) * D, dlo = (lo2 - lo1) * D;
  double a = sin(dla / 2) * sin(dla / 2) + cos(la1 * D) * cos(la2 * D) * sin(dlo / 2) * sin(dlo / 2);
  return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

static bool insidePoly(double la, double lo) {
  bool in = false;
  for (int i = 0, j = geo.n - 1; i < geo.n; j = i++) {
    if (((geo.lat[i] > la) != (geo.lat[j] > la)) &&
        (lo < (geo.lon[j] - geo.lon[i]) * (la - geo.lat[i]) / (geo.lat[j] - geo.lat[i]) + geo.lon[i]))
      in = !in;
  }
  return in;
}

void gnssInit() {
  geoMutex = xSemaphoreCreateMutex();
  memset(&geo, 0, sizeof(geo));
  Preferences p;
  if (p.begin("geo", true)) {
    if (p.getBytesLength("g") == sizeof(geo)) p.getBytes("g", &geo, sizeof(geo));
    p.end();
  }
  if (geo.magic != GEO_MAGIC || geo.n > FENCE_MAX) { memset(&geo, 0, sizeof(geo)); geo.magic = GEO_MAGIC; }
  track = (TrackPt *)ps_malloc(sizeof(TrackPt) * TRACK_N);
  Guard lk;
  g.gnss.fenceSet = geo.n >= 3;
}

static bool validPos(double lat, double lon) {
  return isfinite(lat) && isfinite(lon) && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 && !(lat == 0 && lon == 0);
}

bool gnssSetHome(double lat, double lon) {
  if (!validPos(lat, lon)) return false;
  xSemaphoreTake(geoMutex, portMAX_DELAY);
  geo.homeSet = true;
  geo.homeLat = lat;
  geo.homeLon = lon;
  geoSave();
  xSemaphoreGive(geoMutex);
  logEvent("gnss", "home set %.6f, %.6f", lat, lon);
  return true;
}

bool gnssSetHere() {
  GnssData gn;
  { Guard lk; gn = g.gnss; }
  if (!gn.active || !gn.fix || millis() - gn.ms > 3000) return false;
  gnssSetHome(gn.lat, gn.lon);
  return true;
}

void gnssClearHome() {
  xSemaphoreTake(geoMutex, portMAX_DELAY);
  geo.homeSet = false;
  geoSave();
  xSemaphoreGive(geoMutex);
  logEvent("gnss", "home cleared");
}

bool gnssSetFence(const double *lat, const double *lon, int n) {
  if (n < 0 || n > FENCE_MAX || (n > 0 && n < 3)) return false;
  for (int i = 0; i < n; i++) if (!validPos(lat[i], lon[i])) return false;
  xSemaphoreTake(geoMutex, portMAX_DELAY);
  geo.n = n;
  for (int i = 0; i < n; i++) { geo.lat[i] = lat[i]; geo.lon[i] = lon[i]; }
  geoSave();
  xSemaphoreGive(geoMutex);
  { Guard lk; g.gnss.fenceSet = n >= 3; if (n < 3) g.gnss.outside = false; }
  logEvent("gnss", n ? "geofence set, %d corners" : "geofence cleared", n);
  return true;
}

String gnssJson() {
  GnssData gn;
  uint8_t mode;
  { Guard lk; gn = g.gnss; mode = g.cfg.j10Mode; }
  uint32_t age = gn.ms ? millis() - gn.ms : 0;
  char b[420];
  snprintf(b, sizeof(b),
           "{\"enabled\":%s,\"active\":%s,\"baud\":%lu,\"fix\":%u,\"sats\":%u,\"hdop\":%.2f,\"lat\":%.8f,\"lon\":%.8f,"
           "\"alt\":%.1f,\"speed\":%.2f,\"course\":%.1f,\"age\":%lu,\"homeDist\":%.1f,\"outside\":%s",
           mode == 2 ? "true" : "false", gn.active ? "true" : "false", (unsigned long)gn.baud, gn.fix, gn.sats, gn.hdop,
           gn.lat, gn.lon, gn.alt, gn.speed, gn.course, (unsigned long)age, gn.homeDist, gn.outside ? "true" : "false");
  String o = b;
  xSemaphoreTake(geoMutex, portMAX_DELAY);
  if (geo.homeSet) {
    snprintf(b, sizeof(b), ",\"home\":[%.8f,%.8f]", geo.homeLat, geo.homeLon);
    o += b;
  } else {
    o += ",\"home\":null";
  }
  o += ",\"fence\":[";
  for (int i = 0; i < geo.n; i++) {
    snprintf(b, sizeof(b), "%s[%.8f,%.8f]", i ? "," : "", geo.lat[i], geo.lon[i]);
    o += b;
  }
  xSemaphoreGive(geoMutex);
  return o + "]}";
}

String gnssTrackJson() {
  String o = "[";
  if (!track) return "[]";
  int start = (trackHead - trackFill + TRACK_N) % TRACK_N;
  char b[48];
  for (int i = 0; i < trackFill; i++) {
    const TrackPt &p = track[(start + i) % TRACK_N];
    snprintf(b, sizeof(b), "%s[%.7f,%.7f]", i ? "," : "", trackRefLat + p.dLat, trackRefLon + p.dLon);
    o += b;
  }
  return o + "]";
}

// ------------------------------------------------------------------ NMEA --
// The parser itself is in nmea.cpp (tested on the PC).
static NmeaFix fx;

static void setClockFromGnss() {
  if (!fx.timeOk) return;
  // timegm for UTC: use mktime with TZ = UTC (the firmware never sets a timezone)
  time_t t = mktime(&fx.tmv);
  if (t < 1700000000) return;
  time_t now = time(nullptr);
  if (llabs((long long)(now - t)) > 2) {
    struct timeval tv = {t, 0};
    settimeofday(&tv, nullptr);
    bool first;
    { Guard lk; first = !g.sys.clockSet; g.sys.clockSet = true; }
    if (first) logEvent("clock", "time set from GNSS");
  }
  fx.timeOk = false;
}

// true if the J10 line goes high within 100 ms (a connected receiver idles high)
static bool j10IdleHigh() {
  pinMode(PIN_J10, INPUT);
  for (int i = 0; i < 100; i++) {
    if (digitalRead(PIN_J10) == HIGH) return true;
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  return false;
}

// ================================================================== task ==
void gnssTask(void *) {
  uint8_t mode;
  { Guard lk; mode = g.cfg.j10Mode; }
  if (mode != 2) { vTaskDelete(nullptr); return; }
  { Guard lk; g.gnss.running = true; }
  int bi = 0;
  char line[100];
  size_t len = 0;
  uint32_t lastGood = 0, baudSince = millis(), goodCount = 0, lastTrack = 0, lowSince = 0;
  bool locked = false, uartOn = false, toldLow = false;

  for (;;) {
    // A receiver's TX idles high. With nothing on J10 the carrier's 10 k
    // pull-down holds the line low, which a UART sees as an endless break:
    // a flood of receive interrupts on this core. So the UART only runs
    // while the line idles high, and stops when it stays low for 2 s.
    if (!uartOn) {
      if (!j10IdleHigh()) {
        if (!toldLow) { Con.println("GNSS: J10 line is low (no receiver connected?), waiting for one"); toldLow = true; }
        { Guard lk; g.gnss.active = false; }
        vTaskDelay(pdMS_TO_TICKS(2000));
        continue;
      }
      gpsSer.setRxBufferSize(1024);
      gpsSer.begin(BAUDS[bi], SERIAL_8N1, PIN_J10, -1);
      Con.printf("GNSS: listening on J10 at %lu baud\n", (unsigned long)BAUDS[bi]);
      uartOn = true;
      toldLow = false;
      baudSince = millis();
      lowSince = 0;
    }
    if (digitalRead(PIN_J10) == LOW) {
      if (!lowSince) lowSince = millis() | 1;
      else if (millis() - lowSince > 2000) {
        gpsSer.end();
        pinMode(PIN_J10, INPUT);
        uartOn = false;
        locked = false;
        goodCount = 0;
        if (lastGood) logEvent("gnss", "J10 line held low, receiver disconnected?");
        continue;
      }
    } else {
      lowSince = 0;
    }
    while (gpsSer.available()) {
      char ch = gpsSer.read();
      if (ch == '$') len = 0;
      if (ch == '\r' || ch == '\n') {
        if (len > 6 && line[0] == '$') {
          line[len] = 0;
          bool good = nmeaChecksum(line);
          if (dbgActive(DBG_GNSS)) dbgLine(DBG_GNSS, "%s%s", line, good ? "" : "   <- BAD CHECKSUM");
          if (good) {
            lastGood = millis();
            goodCount++;
            nmeaParse(line, fx);
          }
        }
        len = 0;
      } else if (len < sizeof(line) - 1) {
        line[len++] = ch;
      } else {
        len = 0;
      }
    }
    uint32_t now = millis();

    // baud: lock after a few good sentences, search again after 10 s of silence
    if (!locked && goodCount >= 3) {
      locked = true;
      Con.printf("GNSS: receiving at %lu baud\n", (unsigned long)BAUDS[bi]);
      logEvent("gnss", "receiver found at %lu baud", (unsigned long)BAUDS[bi]);
    }
    if ((!locked && now - baudSince > 2500) || (locked && now - lastGood > 10000)) {
      if (locked) logEvent("gnss", "receiver silent, searching again");
      locked = false;
      goodCount = 0;
      bi = (bi + 1) % (sizeof(BAUDS) / sizeof(BAUDS[0]));
      gpsSer.updateBaudRate(BAUDS[bi]);
      baudSince = now;
      dbgLine(DBG_GNSS, "-- no valid sentences, trying %lu baud", (unsigned long)BAUDS[bi]);
    }

    // publish once a GGA and an RMC of the same epoch arrived (or every GGA)
    if (fx.gga) {
      fx.gga = false;
      setClockFromGnss();
      bool fix = fx.q > 0 && !isnan(fx.lat) && !isnan(fx.lon);
      bool fenceSet, outside = false, homeSet;
      float homeDist = -1;
      xSemaphoreTake(geoMutex, portMAX_DELAY);
      fenceSet = geo.n >= 3;
      homeSet = geo.homeSet;
      if (fix && fenceSet) outside = !insidePoly(fx.lat, fx.lon);
      if (fix && geo.homeSet) homeDist = distM(fx.lat, fx.lon, geo.homeLat, geo.homeLon);
      xSemaphoreGive(geoMutex);
      {
        Guard lk;
        GnssData &gn = g.gnss;
        gn.active = locked;
        gn.baud = BAUDS[bi];
        gn.fix = fix ? fx.q : 0;
        gn.sats = fx.sats;
        gn.hdop = fx.hdop;
        if (fix) {
          gn.lat = fx.lat;
          gn.lon = fx.lon;
          gn.alt = fx.alt;
          gn.geoidSep = fx.geoidSep;
          gn.fixCount++;
          gn.speed = fx.speed;
          gn.course = fx.course;
          gn.ms = now;
        }
        gn.fenceSet = fenceSet;
        gn.homeSet = homeSet;
        gn.outside = outside;
        gn.homeDist = homeDist;
      }
      // track: a point every 2 s when moved at least 1 m
      if (fix && track && now - lastTrack >= 2000) {
        if (!trackFill) { trackRefLat = fx.lat; trackRefLon = fx.lon; lastTrackLat = 0; lastTrackLon = 0; }
        if (!trackFill || distM(fx.lat, fx.lon, lastTrackLat, lastTrackLon) >= 1.0) {
          track[trackHead] = {(float)(fx.lat - trackRefLat), (float)(fx.lon - trackRefLon)};
          trackHead = (trackHead + 1) % TRACK_N;
          if (trackFill < TRACK_N) trackFill++;
          lastTrackLat = fx.lat;
          lastTrackLon = fx.lon;
        }
        lastTrack = now;
      }
    } else if (!locked) {
      Guard lk;
      g.gnss.active = false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
