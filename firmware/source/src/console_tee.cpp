// Console output that also goes into a 64 KB ring (support bundle) and, line
// by line, to the Debug tab's console view.
#include <Arduino.h>
#include "logstore.h"
#include "debug.h"

// ---------------------------------------------------------------- console --
static const size_t CON_RING = 64 * 1024;
static char *conRing = nullptr;   // allocated by conInit() (PSRAM)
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
// USB serial: a lone \n becomes \r\n, so terminals (PuTTY) start each line
// at the left edge instead of drawing a staircase.
static uint8_t serLast = 0;
static size_t serialOut(const uint8_t *buf, size_t n) {
  size_t start = 0;
  for (size_t i = 0; i < n; i++) {
    uint8_t prev = i ? buf[i - 1] : serLast;
    if (buf[i] == '\n' && prev != '\r') {
      if (i > start) Serial.write(buf + start, i - start);
      Serial.write('\r');
      start = i;
    }
  }
  if (n > start) Serial.write(buf + start, n - start);
  if (n) serLast = buf[n - 1];
  return n;
}
size_t ConsoleTee::write(uint8_t c) { conPut(&c, 1); conLines(&c, 1); return serialOut(&c, 1); }
size_t ConsoleTee::write(const uint8_t *buf, size_t n) { conPut(buf, n); conLines(buf, n); return serialOut(buf, n); }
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

void conInit() {
  if (!conRing) conRing = (char *)ps_malloc(CON_RING);   // no PSRAM: no ring, the rest still works
}
