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

void gnssSetHome(double lat, double lon) {
  xSemaphoreTake(geoMutex, portMAX_DELAY);
  geo.homeSet = true;
  geo.homeLat = lat;
  geo.homeLon = lon;
  geoSave();
  xSemaphoreGive(geoMutex);
  logEvent("gnss", "home set %.6f, %.6f", lat, lon);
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
static bool nmeaChecksum(const char *s) {
  // s starts with '$', ends before CR/LF
  const char *star = strchr(s, '*');
  if (!star || strlen(star) < 3) return false;
  uint8_t c = 0;
  for (const char *p = s + 1; p < star; p++) c ^= (uint8_t)*p;
  return c == (uint8_t)strtoul(star + 1, nullptr, 16);
}

static int splitFields(char *s, char *f[], int maxF) {
  int n = 0;
  f[n++] = s;
  for (char *p = s; *p && n < maxF; p++) {
    if (*p == ',' || *p == '*') { *p = 0; f[n++] = p + 1; }
  }
  return n;
}

static double nmeaDeg(const char *v, const char *hemi) {
  if (!v[0]) return NAN;
  double x = atof(v);
  int deg = (int)(x / 100);
  double d = deg + (x - deg * 100) / 60.0;
  if (hemi[0] == 'S' || hemi[0] == 'W') d = -d;
  return d;
}

struct Fix {
  bool gga = false, rmc = false;
  uint8_t q = 0, sats = 0;
  float hdop = 99, alt = 0, speed = 0, course = 0;
  double lat = NAN, lon = NAN;
  bool timeOk = false;
  struct tm tmv;
};
static Fix fx;

static void parseSentence(char *line) {
  char *f[24];
  int n = splitFields(line, f, 24);
  if (n < 2 || strlen(f[0]) < 6) return;
  const char *type = f[0] + 3;   // skip $ and the 2-letter talker
  if (strcmp(type, "GGA") == 0 && n >= 10) {
    fx.q = atoi(f[6]);
    fx.sats = atoi(f[7]);
    fx.hdop = f[8][0] ? atof(f[8]) : 99;
    fx.alt = atof(f[9]);
    if (fx.q) { fx.lat = nmeaDeg(f[2], f[3]); fx.lon = nmeaDeg(f[4], f[5]); }
    fx.gga = true;
  } else if (strcmp(type, "RMC") == 0 && n >= 10) {
    bool valid = f[2][0] == 'A';
    if (valid) {
      fx.speed = atof(f[7]) * 0.514444f;
      if (f[8][0]) fx.course = atof(f[8]);
      if (strlen(f[1]) >= 6 && strlen(f[9]) == 6) {
        memset(&fx.tmv, 0, sizeof(fx.tmv));
        fx.tmv.tm_hour = (f[1][0] - '0') * 10 + (f[1][1] - '0');
        fx.tmv.tm_min = (f[1][2] - '0') * 10 + (f[1][3] - '0');
        fx.tmv.tm_sec = (f[1][4] - '0') * 10 + (f[1][5] - '0');
        fx.tmv.tm_mday = (f[9][0] - '0') * 10 + (f[9][1] - '0');
        fx.tmv.tm_mon = (f[9][2] - '0') * 10 + (f[9][3] - '0') - 1;
        fx.tmv.tm_year = (f[9][4] - '0') * 10 + (f[9][5] - '0') + 100;
        fx.timeOk = true;
      }
    }
    fx.rmc = true;
  }
}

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

// ================================================================== task ==
void gnssTask(void *) {
  uint8_t mode;
  { Guard lk; mode = g.cfg.j10Mode; }
  if (mode != 2) { vTaskDelete(nullptr); return; }
  { Guard lk; g.gnss.running = true; }
  int bi = 0;
  gpsSer.setRxBufferSize(1024);
  gpsSer.begin(BAUDS[bi], SERIAL_8N1, PIN_J10, -1);
  Con.printf("GNSS: listening on J10 at %lu baud\n", (unsigned long)BAUDS[bi]);
  char line[100];
  size_t len = 0;
  uint32_t lastGood = 0, baudSince = millis(), goodCount = 0, lastTrack = 0;
  bool locked = false;

  for (;;) {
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
            parseSentence(line);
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
      bool fenceSet, outside = false;
      float homeDist = -1;
      xSemaphoreTake(geoMutex, portMAX_DELAY);
      fenceSet = geo.n >= 3;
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
          gn.speed = fx.speed;
          gn.course = fx.course;
          gn.ms = now;
        }
        gn.fenceSet = fenceSet;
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
