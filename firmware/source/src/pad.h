#pragma once
// Xbox Wireless Controller over Bluetooth LE. One paired pad is remembered;
// others are ignored.
#include <Arduino.h>

void padPairStart();        // look for a pad in pairing mode for 30 s
void padForget();           // forget the paired pad
String padJson();
