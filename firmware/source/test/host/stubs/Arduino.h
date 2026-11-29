#pragma once
// Minimal stand-in for Arduino.h so the pure firmware modules (settings
// table, config constants) build on a PC for the unit tests.
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
class String;   // declared by settings.h for the web-side functions; never used in the tests
#ifndef constrain
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#endif
#if !defined(__GLIBC__) || (__GLIBC__ == 2 && __GLIBC_MINOR__ < 38)
#include <stdio.h>
static inline size_t strlcpy(char *d, const char *s, size_t n) {
  size_t l = strlen(s);
  if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; }
  return l;
}
#endif
// settingsNetDefaults() names the hotspot after the chip's MAC address
struct EspStub { uint64_t getEfuseMac() const { return 0x0000A1B2C3D4E5F6ULL; } };
static const EspStub ESP;
