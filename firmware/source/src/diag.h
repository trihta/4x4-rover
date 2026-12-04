#pragma once
// ============================================================================
//  Bench test switches (set from the USB console, kept in NVS, read at boot)
//  and the crash-loop guard: after 3 starts in a row that crashed within
//  30 s, the next start keeps Wi-Fi and Ethernet off so the console is usable.
// ============================================================================
#include <Arduino.h>

struct DiagSwitches {
  bool i2cOff;     // leave the I2C bus alone
  bool psramOff;   // keep general allocations in internal RAM
  bool wifiOff;    // don't start Wi-Fi (radio silent)
  bool wifiLow;    // Wi-Fi at 2 dBm instead of the set power
  bool ethOff;     // don't start the W5500 Ethernet chip
};
extern DiagSwitches g_diag;
extern bool g_safeStart;
extern volatile bool g_statusLine;   // the 1 Hz status line on the console ("status off|on", kept)       // this start only: Wi-Fi and Ethernet off after a crash loop
extern uint32_t g_earlyCrashes;

void diagLoad();               // first thing in setup(): switches and the crash-loop guard
bool diagCommand(const String &line);   // console: handles the switch commands, true if it was one
void diagPrintBoot();          // one line per active switch, at boot
inline bool diagWifiOff() { return g_diag.wifiOff || g_safeStart; }
inline bool diagEthOff() { return g_diag.ethOff || g_safeStart; }
