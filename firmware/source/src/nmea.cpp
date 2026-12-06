#include "nmea.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

bool nmeaChecksum(const char *s) {
  if (!s || s[0] != '$') return false;
  const char *star = strchr(s, '*');
  if (!star || strlen(star) < 3) return false;
  uint8_t c = 0;
  for (const char *p = s + 1; p < star; p++) c ^= (uint8_t)*p;
  char hex[3] = {star[1], star[2], 0};
  char *end = nullptr;
  unsigned long v = strtoul(hex, &end, 16);
  if (end != hex + 2) return false;
  return c == (uint8_t)v;
}

int nmeaSplit(char *s, char *f[], int maxF) {
  if (maxF < 1) return 0;
  int n = 0;
  f[n++] = s;
  for (char *p = s; *p && n < maxF; p++) {
    if (*p == ',' || *p == '*') { *p = 0; f[n++] = p + 1; }
  }
  return n;
}

double nmeaDeg(const char *v, const char *hemi, bool latitude) {
  if (!v[0]) return NAN;
  char h = hemi[0];
  if (latitude ? (h != 'N' && h != 'S') : (h != 'E' && h != 'W')) return NAN;
  double x = atof(v);
  if (!isfinite(x) || x < 0 || x >= 18100) return NAN;   // beyond 180 deg 59 min: garbage
  int deg = (int)(x / 100);
  double min = x - deg * 100;
  if (min >= 60) return NAN;
  double d = deg + min / 60.0;
  if (d > (latitude ? 90 : 180)) return NAN;
  if (h == 'S' || h == 'W') d = -d;
  return d;
}

static bool digits(const char *s, int n) {
  for (int i = 0; i < n; i++) if (s[i] < '0' || s[i] > '9') return false;
  return true;
}
static int two(const char *s) { return (s[0] - '0') * 10 + (s[1] - '0'); }

void nmeaParse(char *line, NmeaFix &fx) {
  char *f[24];
  int n = nmeaSplit(line, f, 24);
  if (n < 2 || strlen(f[0]) < 6) return;
  const char *type = f[0] + 3;   // skip $ and the 2-letter talker
  if (strcmp(type, "GGA") == 0 && n >= 10) {
    fx.q = (uint8_t)atoi(f[6]);
    fx.sats = (uint8_t)atoi(f[7]);
    fx.hdop = f[8][0] ? (float)atof(f[8]) : 99;
    fx.alt = (float)atof(f[9]);
    fx.geoidSep = (n >= 12 && f[11][0]) ? (float)atof(f[11]) : __builtin_nanf("");
    if (fx.q) {
      fx.lat = nmeaDeg(f[2], f[3], true);
      fx.lon = nmeaDeg(f[4], f[5], false);
      if (isnan(fx.lat) || isnan(fx.lon)) fx.q = 0;   // a fix without a usable position is no fix
    }
    fx.gga = true;
  } else if (strcmp(type, "RMC") == 0 && n >= 10) {
    bool valid = f[2][0] == 'A';
    if (valid) {
      fx.speed = (float)atof(f[7]) * 0.514444f;   // knots
      if (f[8][0]) fx.course = (float)atof(f[8]);
      if (strlen(f[1]) >= 6 && strlen(f[9]) == 6 && digits(f[1], 6) && digits(f[9], 6)) {
        struct tm t = {};
        t.tm_hour = two(f[1]);
        t.tm_min = two(f[1] + 2);
        t.tm_sec = two(f[1] + 4);
        t.tm_mday = two(f[9]);
        t.tm_mon = two(f[9] + 2) - 1;
        t.tm_year = two(f[9] + 4) + 100;
        if (t.tm_hour < 24 && t.tm_min < 60 && t.tm_sec < 61 && t.tm_mday >= 1 && t.tm_mday <= 31 && t.tm_mon >= 0 &&
            t.tm_mon < 12) {
          fx.tmv = t;
          fx.timeOk = true;
        }
      }
    }
    fx.rmc = true;
  }
}
