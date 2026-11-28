#pragma once
// System view for the Debug tab: tasks with stack headroom and CPU share,
// memory, processor load per core, chip and firmware, last restart, and the
// crash dump saved by the ESP-IDF panic handler (if any).
#include <Arduino.h>
#include <WebServer.h>

String sysInfoJson();               // CPU shares are measured since the previous call
void sysStreamCoredump(WebServer &s);
bool sysEraseCoredump();
