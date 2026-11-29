#pragma once
// Internals shared by the log writer (logstore.cpp) and the downloads
// (logexport.cpp). Not for the rest of the firmware: use logstore.h.
#include <Arduino.h>
#include <FS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "telrec.h"

// One recursive lock for everything on the log flash area and the SD card.
extern SemaphoreHandle_t fsMutex;
struct FsLock {
  FsLock() { xSemaphoreTakeRecursive(fsMutex, portMAX_DELAY); }
  ~FsLock() { xSemaphoreGiveRecursive(fsMutex); }
};

extern bool flashOk;                          // LittleFS log area mounted
extern bool cardOk, cardEjected, cardWanted;  // SD card state
extern const char *logPart;                   // partition label in use
extern size_t logPartSize, TL_BUDGET;
extern uint32_t evIdx, tlIdx, crIdx;          // newest file index per folder
extern size_t telLen;                         // telemetry bytes waiting in RAM
extern int crashFill;
extern volatile bool flushNow;                // ask the log task to write out now

bool clockKnown();
const char *resetReason();
String idxName(const char *dir, uint32_t i, const char *ext);        // "/tl/000012.bin"
void scanDir(const char *dir, uint32_t &lo, uint32_t &hi, size_t &bytes, int &count);
bool readCrashHead(File &f, CrashHead &h);
void appendTel(String &o, const TelRec &r);
void flushTelemetry();
void flushEvents();
void cardTryMount();
void cardUnmount();
