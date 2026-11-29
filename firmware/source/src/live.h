#pragma once
#include <Arduino.h>

// Live data list (Debug › Live data, GET /api/live): every value the firmware
// has, one row each: group, name, value, unit. Values are numbers, true/false,
// text, or null when the value is not available right now.
String liveJson();
