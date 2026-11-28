#pragma once
// Live debug views for the web page's Debug tab: system console, Pi UDP
// link, GNSS sentences, I2C bus errors and the RC receiver. Each view keeps
// its last 300 lines. The busy views (Pi, GNSS, I2C, RC) only record while
// someone has them open, so they cost nothing otherwise.
#include <Arduino.h>

enum DbgCh : uint8_t { DBG_CON = 0, DBG_PI, DBG_GNSS, DBG_I2C, DBG_RC, DBG_COUNT };

void dbgInit();
bool dbgActive(uint8_t ch);                         // a viewer polled it in the last 5 s
void dbgLine(uint8_t ch, const char *fmt, ...);     // adds a line if the view is active (console: always)
void dbgRaw(uint8_t ch, const char *text);          // same, no formatting
// New lines since sequence number `since` as a JSON object {"seq":N,"lines":[...]}; marks the view active.
String dbgJson(uint8_t ch, uint32_t since);
String dbgText(uint8_t ch);                         // whole buffer, for download
int dbgChannel(const String &name);                 // "con", "pi", "gnss", "i2c", "rc"; -1 unknown
// I2C error hook, called by the bus helpers
void dbgI2cError(uint8_t addr, uint8_t reg, const char *op, int err);
String dbgI2cScanJson();                            // devices on the bus now, with names and error counts
