#include "state.h"

Shared g;
SemaphoreHandle_t gMutex = nullptr;
SemaphoreHandle_t i2cMutex = nullptr;

const char *stateName(uint8_t s) {
  static const char *n[] = {"DISARMED", "RC", "PI", "WEB", "FAILSAFE", "LOWBAT", "ESTOP", "TILT", "SHUTDOWN"};
  return s < 9 ? n[s] : "?";
}

const char *modeName(uint8_t m) {
  static const char *n[] = {"Standalone", "RC", "Pi"};
  return m < 3 ? n[m] : "?";
}

const char *srcName(uint8_t s) {
  static const char *n[] = {"none", "RC", "Pi", "web"};
  return s < 4 ? n[s] : "?";
}

const char *faultName(int bit) {
  static const char *n[] = {
    "RC lost", "Pi lost", "Web joystick lost", "Battery low", "Battery cutoff",
    "Re-arm needed", "No battery", "Ethernet down", "E-stop", "Tilt",
    "Stall FL", "Stall RL", "Stall FR", "Stall RR", "Slip left", "Slip right",
    "Temp warning", "Temp limit", "Temp cutoff", "Bumper", "IMU missing",
    "Current mon. missing", "Panel missing", "ADS1115 missing", "Battery cold", "Shutting down",
    "Current limit",
  };
  return (bit >= 0 && bit < FAULT_COUNT) ? n[bit] : "?";
}

const char *auxName(int ch) {
  static const char *n[] = {"Motors", "Pi", "LiDAR", "Light bar", "Aux 1", "Aux 2"};
  return (ch >= 0 && ch < AUX_COUNT) ? n[ch] : "?";
}
