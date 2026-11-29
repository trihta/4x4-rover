#pragma once
// Display names for states, modes, drive sources and fault bits.
// No Arduino here: also used by the PC unit tests.
#include <stdint.h>

const char *stateName(uint8_t s);
const char *modeName(uint8_t m);
const char *srcName(uint8_t s);
const char *faultName(int bit);
