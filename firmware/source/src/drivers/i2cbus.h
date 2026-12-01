#pragma once
// I2C helpers. Every transaction takes i2cMutex, so the sensor and system
// tasks can share the bus.
#include <Wire.h>
#include "../state.h"
#include "../debug.h"

struct I2CLock {
  I2CLock() { xSemaphoreTake(i2cMutex, portMAX_DELAY); }
  ~I2CLock() { xSemaphoreGive(i2cMutex); }
};

inline bool i2cProbe(uint8_t a) {
  if (g_i2cOff) return false;
  I2CLock l;
  Wire.beginTransmission(a);
  return Wire.endTransmission() == 0;
}

inline bool i2cWrite8(uint8_t a, uint8_t reg, uint8_t v) {
  if (g_i2cOff) return false;
  I2CLock l;
  Wire.beginTransmission(a);
  Wire.write(reg);
  Wire.write(v);
  uint8_t e = Wire.endTransmission();
  if (e) dbgI2cError(a, reg, "write", e);
  return e == 0;
}

inline bool i2cWrite16(uint8_t a, uint8_t reg, uint16_t v) {   // big-endian
  if (g_i2cOff) return false;
  I2CLock l;
  Wire.beginTransmission(a);
  Wire.write(reg);
  Wire.write((uint8_t)(v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  uint8_t e = Wire.endTransmission();
  if (e) dbgI2cError(a, reg, "write", e);
  return e == 0;
}

inline bool i2cWriteBuf(uint8_t a, uint8_t prefix, const uint8_t *buf, size_t n) {
  if (g_i2cOff) return false;
  I2CLock l;
  Wire.beginTransmission(a);
  Wire.write(prefix);
  Wire.write(buf, n);
  uint8_t e = Wire.endTransmission();
  if (e) dbgI2cError(a, prefix, "write", e);
  return e == 0;
}

inline bool i2cRead(uint8_t a, uint8_t reg, uint8_t *buf, size_t n) {
  if (g_i2cOff) return false;
  I2CLock l;
  Wire.beginTransmission(a);
  Wire.write(reg);
  uint8_t e = Wire.endTransmission(false);
  if (e) { dbgI2cError(a, reg, "read", e); return false; }
  if (Wire.requestFrom((uint16_t)a, n) != n) { dbgI2cError(a, reg, "read", -1); return false; }
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

inline bool i2cRead16(uint8_t a, uint8_t reg, uint16_t &v) {   // big-endian
  uint8_t b[2];
  if (!i2cRead(a, reg, b, 2)) return false;
  v = (uint16_t)(b[0] << 8 | b[1]);
  return true;
}
