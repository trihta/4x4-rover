#include "state.h"

Shared g;
SemaphoreHandle_t gMutex = nullptr;
SemaphoreHandle_t i2cMutex = nullptr;
volatile bool g_i2cOff = false;

const char *auxName(int ch, char *buf, size_t n) {
  if (ch < 0 || ch >= AUX_COUNT) { strlcpy(buf, "?", n); return buf; }
  Guard lk;
  strlcpy(buf, g.cfg.auxName[ch], n);
  return buf;
}
