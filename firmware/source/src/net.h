#pragma once
// Network: Ethernet, Wi-Fi, mDNS name, internet time, the Pi's UDP link.
#include <Arduino.h>
#include "settings.h"

// Try new network settings for NET_TEST_S seconds; they revert unless kept.
void netTest(const Settings &candidate);
void netKeep();                    // save the settings under test
void netRevert();                  // go back now
bool netTesting(uint32_t &secondsLeft);
// Back to the default network settings, saved (console, panel button).
void netResetDefaults();
String netStatusJson();
// UDP secret for signed commands (protocol v3). Created on first use.
String udpSecret();
String udpSecretRenew();
