#pragma once
#include <Arduino.h>

// Internal RAM low points: each time the lowest-ever free internal RAM drops
// by 1 KB or more, note where the firmware was (boot step, web request, ...).
// The Debug tab lists them; the console prints them.
bool memDropped();              // cheap: has the low point dropped 1 KB since the last mark?
void memMark(const char *where);
void memMarkf(const char *fmt, ...);
String memMarksJson();          // [{"kb":7.1,"s":41,"at":"GET /api/settings"},...]
// Stack check of our tasks: a line on the console and in the log when one
// gets within 512 bytes of its end. Called from the system task.
void memCheckStacks();
