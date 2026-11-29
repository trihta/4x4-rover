#include "debug.h"
#include "state.h"
#include "settings.h"
#include "drivers/i2cbus.h"

static const int LINES = 300, LEN = 160;
struct Ring {
  char (*text)[LEN] = nullptr;
  uint32_t seq = 0;          // sequence number of the next line
  uint32_t watchedMs = 0;
  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
};
static Ring rings[DBG_COUNT];
static uint32_t i2cErr[128];

void dbgInit() {
  for (auto &r : rings) {
    r.text = (char (*)[LEN])ps_malloc(LINES * LEN);
    if (!r.text) r.text = (char (*)[LEN])malloc(40 * LEN);   // no PSRAM: a short buffer
  }
}

bool dbgActive(uint8_t ch) {
  if (ch >= DBG_COUNT) return false;
  if (ch == DBG_CON) return true;
  uint32_t w = rings[ch].watchedMs;
  return w && millis() - w < 5000;
}

static int capacity() { return ESP.getPsramSize() ? LINES : 40; }

void dbgRaw(uint8_t ch, const char *text) {
  if (!dbgActive(ch)) return;
  Ring &r = rings[ch];
  if (!r.text) return;
  char line[LEN];
  uint32_t ms = millis();
  snprintf(line, sizeof(line), "%6lu.%03lu %s", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000), text);
  portENTER_CRITICAL(&r.mux);
  strlcpy(r.text[r.seq % capacity()], line, LEN);
  r.seq++;
  portEXIT_CRITICAL(&r.mux);
}

void dbgLine(uint8_t ch, const char *fmt, ...) {
  if (!dbgActive(ch)) return;
  char b[LEN];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  dbgRaw(ch, b);
}

static String esc(const char *s) {
  String o;
  for (const char *c = s; *c; c++) {
    if (*c == '"' || *c == '\\') { o += '\\'; o += *c; }
    else if ((uint8_t)*c < 32) o += ' ';
    else o += *c;
  }
  return o;
}

String dbgJson(uint8_t ch, uint32_t since) {
  Ring &r = rings[ch];
  r.watchedMs = millis();
  if (!r.text) return "{\"seq\":0,\"lines\":[]}";
  int cap = capacity();
  uint32_t end = r.seq;
  uint32_t start = since;
  if (end - start > (uint32_t)cap || start > end) start = end > (uint32_t)cap ? end - cap : 0;
  String o = "{\"seq\":" + String(end) + ",\"lost\":" + String(since < start ? start - since : 0) + ",\"lines\":[";
  char line[LEN];
  for (uint32_t i = start; i < end; i++) {
    portENTER_CRITICAL(&r.mux);
    strlcpy(line, r.text[i % cap], LEN);
    portEXIT_CRITICAL(&r.mux);
    if (i != start) o += ',';
    o += '"';
    o += esc(line);
    o += '"';
  }
  return o + "]}";
}

String dbgText(uint8_t ch) {
  Ring &r = rings[ch];
  if (!r.text) return "";
  int cap = capacity();
  uint32_t end = r.seq, start = end > (uint32_t)cap ? end - cap : 0;
  String o;
  char line[LEN];
  for (uint32_t i = start; i < end; i++) {
    portENTER_CRITICAL(&r.mux);
    strlcpy(line, r.text[i % cap], LEN);
    portEXIT_CRITICAL(&r.mux);
    o += line;
    o += '\n';
  }
  return o;
}

int dbgChannel(const String &n) {
  if (n == "con") return DBG_CON;
  if (n == "pi") return DBG_PI;
  if (n == "gnss") return DBG_GNSS;
  if (n == "i2c") return DBG_I2C;
  if (n == "rc") return DBG_RC;
  return -1;
}

void dbgI2cError(uint8_t addr, uint8_t reg, const char *op, int err) {
  if (addr < 128) i2cErr[addr]++;
  dbgLine(DBG_I2C, "0x%02X %s reg 0x%02X failed (error %d)", addr, op, reg, err);
}

static const char *i2cName(uint8_t a) {
  switch (a) {
    case 0x20: return "MCP23017 panel (carrier U3)";
    case 0x21: return "MCP23017 expansion (J18)";
    case 0x3C: return "OLED display";
    case 0x40: return "INA228/INA226 battery current";
    case 0x48: return "ADS1115 temperatures";
    case 0x49: return "ADS1115 analog in (J19)";
    case 0x68: return "MPU-6050/6500 IMU";
    case 0x0D: return "QMC5883L compass (GNSS module)";
    default: return "unknown";
  }
}

String dbgI2cScanJson() {
  static const uint8_t expected[] = {0x20, 0x21, 0x3C, 0x40, 0x48, 0x49, 0x68};
  bool seen[128] = {false};
  uint32_t t0 = millis();
  for (uint8_t a = 0x08; a < 0x78; a++) seen[a] = i2cProbe(a);
  String o = "{\"ms\":" + String(millis() - t0) + ",\"devices\":[";
  bool first = true;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    bool exp = false;
    for (uint8_t e : expected) if (e == a) exp = true;
    if (!seen[a] && !exp) continue;
    char b[24];
    snprintf(b, sizeof(b), "0x%02X", a);
    if (!first) o += ',';
    first = false;
    o += "{\"addr\":\"" + String(b) + "\",\"name\":\"" + i2cName(a) + "\",\"present\":" + (seen[a] ? "true" : "false") +
         ",\"expected\":" + (exp ? "true" : "false") + ",\"errors\":" + String(i2cErr[a]) + "}";
  }
  return o + "]}";
}
