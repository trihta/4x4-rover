#pragma once
// GNSS receiver on carrier J10 (GPIO 42, UART RX only), NMEA at any common
// speed. Home point, geofence (up to 16 corners) and a recent track.
#include <Arduino.h>

static const int FENCE_MAX = 16;
bool gnssSetHere();                                   // home = current position
void gnssSetHome(double lat, double lon);
void gnssClearHome();
bool gnssSetFence(const double *lat, const double *lon, int n);   // n = 0 clears
String gnssJson();                                    // position, home, fence
String gnssTrackJson();                               // recent track
