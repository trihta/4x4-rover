#pragma once
// Event log, telemetry black box and crash captures, kept in the internal
// "logs" flash area and/or on the microSD card. Downloads for the web API.
#include <Arduino.h>
#include <WebServer.h>

// Console text that also goes into a 64 KB ring kept for the support bundle.
class ConsoleTee : public Print {
public:
  size_t write(uint8_t c) override;
  size_t write(const uint8_t *buf, size_t n) override;
  void flush() override { Serial.flush(); }
  String tail(size_t maxBytes);
};
extern ConsoleTee Con;
void conInit();   // allocates the 64 KB console ring (PSRAM); logInit() calls it

struct LogStatus {
  bool flashOk;
  size_t flashUsed, flashTotal;
  bool cardWanted, cardOk, cardEjected;
  uint64_t cardUsed, cardTotal;
  const char *cardFs;          // "FAT32", "exFAT", ... or "none"
  uint32_t events, telRecords, crashes;
};
LogStatus logStatus();
String logStatusJson();

void logStreamEvents(WebServer &s, uint32_t lastN);
void logStreamTelemetry(WebServer &s, uint32_t minutes);   // 0 = all
void logStreamCrash(WebServer &s, int index);              // 0 = newest
String logCrashListJson();
String logFileListJson(bool card);
void logStreamFile(WebServer &s, const String &path, bool card);
void logStreamSupport(WebServer &s);
void logClear();
void logCardEject();
void logCardMount();
// The browser's clock, used when no better time source has set it.
void logSetTimeFromBrowser(uint32_t unixTime);
void logSetTimeFrom(uint32_t unixTime, const char *source);   // only if the clock isn't set yet
// Events for the Pi link: how many since boot, and number n (1-based) if still kept
uint32_t logEventCount();
struct EventMsg;
bool logEventGet(uint32_t number, EventMsg &out);
