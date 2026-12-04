#include "names.h"
#include "types.h"

const char *stateName(uint8_t s) {
  static const char *n[] = {"DISARMED", "RC", "PI", "WEB", "FAILSAFE", "LOWBAT", "ESTOP", "TILT", "SHUTDOWN", "PAD", "TEST"};
  return s < STATE_COUNT ? n[s] : "?";
}

const char *modeName(uint8_t m) {
  static const char *n[] = {"Standalone", "RC", "Pi"};
  return m < 3 ? n[m] : "?";
}

const char *srcName(uint8_t s) {
  static const char *n[] = {"none", "RC", "Pi", "web", "pad"};
  return s < SRC_COUNT ? n[s] : "?";
}

const char *faultName(int bit) {
  static const char *n[] = {
    "RC lost", "Pi lost", "Web joystick lost", "Battery low", "Battery cutoff",
    "Re-arm needed", "No battery", "Ethernet down", "E-stop", "Tilt",
    "Stall FL", "Stall RL", "Stall FR", "Stall RR", "Slip left", "Slip right",
    "Temp warning", "Temp limit", "Temp cutoff", "Bumper", "IMU missing",
    "Current mon. missing", "Panel missing", "ADS1115 missing", "Battery cold", "Shutting down",
    "Current limit", "J10 setting mismatch", "Outside geofence", "No GNSS fix", "Log card", "Gamepad lost",
  };
  return (bit >= 0 && bit < FAULT_COUNT) ? n[bit] : "?";
}
