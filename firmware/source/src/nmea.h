#pragma once
// NMEA 0183 parsing for the GNSS module: GGA (position, fix, satellites,
// HDOP, altitude) and RMC (speed, course, date and time). Pure C++ (no
// Arduino), tested on the PC with valid, damaged and random sentences.
#include <stdint.h>
#include <time.h>

struct NmeaFix {
  bool gga = false, rmc = false;      // set when a sentence of that type was parsed; the caller clears them
  uint8_t q = 0, sats = 0;            // GGA fix quality (0 none, 1 GPS, 2 DGPS/SBAS, 4/5 RTK, 6 estimated)
  float hdop = 99, alt = 0, speed = 0, course = 0;   // speed m/s, course degrees
  float geoidSep = __builtin_nanf("");                // GGA: geoid above the ellipsoid, m (NaN if not sent)
  double lat = __builtin_nan(""), lon = __builtin_nan("");   // NaN until a valid fix
  bool timeOk = false;                // tmv holds a valid UTC date and time from RMC
  struct tm tmv = {};
};

// '$...*hh' with the correct XOR checksum (s without CR/LF).
bool nmeaChecksum(const char *s);
// Splits at ',' and '*' in place; at most maxF fields. Returns the count.
int nmeaSplit(char *s, char *f[], int maxF);
// "ddmm.mmmm" + hemisphere to signed degrees. Latitude needs N or S and at
// most 90, longitude E or W and at most 180; anything else is NaN.
double nmeaDeg(const char *v, const char *hemi, bool latitude);
// Parses one sentence whose checksum was already checked. Changes the line.
void nmeaParse(char *line, NmeaFix &fx);
