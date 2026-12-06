#pragma once
// Small register-level drivers: INA226/INA228, MPU-6050/6500, ADS1115, MCP23017.
#include "i2cbus.h"
#include "../config.h"
#include <math.h>

// ---------------------------------------------------------- INA226 / INA228 --
// Battery current monitor. begin() detects which chip is fitted.
//  INA228: bus voltage up to 85 V (fine for 10S, 42 V full). 20-bit readings,
//          full scale +-163.84 mV across the shunt.
//  INA226: bus voltage up to 36 V, so 6S only. Never fit it on a 10S pack.
class PowerMonitor {
public:
  enum Chip : uint8_t { NONE = 0, INA226 = 1, INA228 = 2 };

  bool begin(float shuntMohm) {
    chip = NONE;
    uint16_t man, dev;
    if (i2cRead16(ADDR_INA, 0x3E, man) && man == 0x5449 && i2cRead16(ADDR_INA, 0x3F, dev) && (dev >> 4) == 0x228) {
      chip = INA228;
      i2cWrite16(ADDR_INA, 0x00, 0x8000);   // reset
      delay(2);
      i2cWrite16(ADDR_INA, 0x00, 0x0000);   // ADCRANGE 0: +-163.84 mV
      // continuous shunt + bus, 1052 us conversions, 16 averages
      i2cWrite16(ADDR_INA, 0x01, (0xB << 12) | (5 << 9) | (5 << 6) | (5 << 3) | 2);
    } else if (i2cRead16(ADDR_INA, 0xFE, man) && man == 0x5449 && i2cRead16(ADDR_INA, 0xFF, dev) && dev == 0x2260) {
      chip = INA226;
      i2cWrite16(ADDR_INA, 0x00, 0x8000);   // reset
      delay(2);
      i2cWrite16(ADDR_INA, 0x00, 0x4527);   // 16 averages, 1.1 ms, continuous
    } else {
      return false;
    }
    setShunt(shuntMohm);
    return true;
  }

  void setShunt(float shuntMohm) {
    float r = shuntMohm / 1000.0f;
    if (chip == INA228) {
      // Current LSB = full scale / 2^19, which makes SHUNT_CAL exactly 4096
      lsb = 0.16384f / r / 524288.0f;
      i2cWrite16(ADDR_INA, 0x02, 4096);
    } else if (chip == INA226) {
      lsb = 0.002f;                         // 2 mA -> up to 65 A
      float cal = 0.00512f / (lsb * r);
      i2cWrite16(ADDR_INA, 0x05, (uint16_t)constrain(lroundf(cal), 1L, 32767L));
    }
  }

  bool read(float &volts, float &amps) {
    if (chip == INA228) {
      int32_t vb, ci;
      if (!read20(0x05, vb) || !read20(0x07, ci)) return false;
      volts = vb * 195.3125e-6f;
      amps = ci * lsb;
      return true;
    }
    if (chip == INA226) {
      uint16_t vb, ci;
      if (!i2cRead16(ADDR_INA, 0x02, vb) || !i2cRead16(ADDR_INA, 0x04, ci)) return false;
      volts = vb * 0.00125f;
      amps = (int16_t)ci * lsb;
      return true;
    }
    return false;
  }

  const char *name() const { return chip == INA228 ? "INA228" : chip == INA226 ? "INA226" : "none"; }
  float maxVolts() const { return chip == INA228 ? 85.0f : 36.0f; }

private:
  Chip chip = NONE;
  float lsb = 0.002f;

  // 24-bit register, value in bits 23..4, two's complement
  static bool read20(uint8_t reg, int32_t &v) {
    uint8_t b[3];
    if (!i2cRead(ADDR_INA, reg, b, 3)) return false;
    int32_t raw = ((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2];
    if (raw & 0x800000) raw -= 0x1000000;
    v = raw >> 4;
    return true;
  }
};

// --------------------------------------------------------------- MPU-6050 --
// Accel +-4 g (8192 LSB/g), gyro +-500 deg/s (65.5 LSB/(deg/s)).
// Mount with X forward, Y left, Z up.
// QMC5883L 3-axis magnetometer (the compass on Matek M8Q-5883 and most
// "HMC5883" boards sold today). Range +-8 G, 3000 LSB/G, continuous 50 Hz.
class QMC5883L {
public:
  bool begin() {
    // A bare bus without pull-ups can ACK anything and reads 0xFF, so the
    // chip is only accepted if register writes read back.
    if (!i2cWrite8(ADDR_QMC, 0x0A, 0x80)) return false;   // soft reset
    delay(10);
    uint8_t v = 0;
    if (!i2cWrite8(ADDR_QMC, 0x0B, 0x01)) return false;   // SET/RESET period (datasheet value)
    if (!i2cRead(ADDR_QMC, 0x0B, &v, 1) || v != 0x01) return false;
    if (!i2cWrite8(ADDR_QMC, 0x09, 0x15)) return false;   // OSR 512, 8 G, 50 Hz, continuous
    if (!i2cRead(ADDR_QMC, 0x09, &v, 1) || v != 0x15) return false;
    return true;
  }
  // Field in µT on the chip's own axes.
  bool read(float &x, float &y, float &z) {
    uint8_t b[7];
    if (!i2cRead(ADDR_QMC, 0x00, b, 7)) return false;
    auto s16 = [&](int i) { return (int16_t)(b[i + 1] << 8 | b[i]); };
    const float k = 100.0f / 3000.0f;   // 1 G = 100 µT
    x = s16(0) * k;
    y = s16(2) * k;
    z = s16(4) * k;
    overflow = b[6] & 0x02;
    return true;
  }
  bool overflow = false;
};

class MPU6050 {
public:
  bool begin() {
    uint8_t who;
    if (!i2cRead(ADDR_MPU, 0x75, &who, 1)) return false;
    if (who != 0x68 && who != 0x70 && who != 0x71 && who != 0x72 && who != 0x73) return false;
    i2cWrite8(ADDR_MPU, 0x6B, 0x00);   // wake up
    delay(10);
    i2cWrite8(ADDR_MPU, 0x1A, 0x03);   // low-pass ~44 Hz
    i2cWrite8(ADDR_MPU, 0x1B, 0x08);   // gyro +-500 deg/s
    i2cWrite8(ADDR_MPU, 0x1C, 0x08);   // accel +-4 g
    return true;
  }
  bool read(float &ax, float &ay, float &az, float &gx, float &gy, float &gz) {
    uint8_t b[14];
    if (!i2cRead(ADDR_MPU, 0x3B, b, 14)) return false;
    auto s16 = [&](int i) { return (int16_t)(b[i] << 8 | b[i + 1]); };
    ax = s16(0) / 8192.0f;
    ay = s16(2) / 8192.0f;
    az = s16(4) / 8192.0f;
    temp = s16(6) / 340.0f + 36.53f;   // chip temperature, same read
    gx = s16(8) / 65.5f - bx;
    gy = s16(10) / 65.5f - by;
    gz = s16(12) / 65.5f - bz;
    return true;
  }
  float temp = NAN;                     // °C, from the last read
  float biasX() const { return bx; }
  float biasY() const { return by; }
  float biasZ() const { return bz; }
  // Average the gyro while standing still to remove its offset.
  void calibrate(int samples) {
    float sx = 0, sy = 0, sz = 0, ax, ay, az, gx, gy, gz;
    int n = 0;
    bx = by = bz = 0;
    for (int i = 0; i < samples; i++) {
      if (read(ax, ay, az, gx, gy, gz)) { sx += gx; sy += gy; sz += gz; n++; }
      delay(5);
    }
    if (n) { bx = sx / n; by = sy / n; bz = sz / n; }
  }
private:
  float bx = 0, by = 0, bz = 0;
};

// ---------------------------------------------------------------- ADS1115 --
// Single-ended, +-4.096 V range, 128 samples/s, single shot.
class ADS1115 {
public:
  explicit ADS1115(uint8_t a = ADDR_ADS1115) : addr(a) {}
  // An ACK alone isn't proof: a bus without pull-ups (bare board) can look
  // like it answers. The threshold registers keep their reset values
  // (0x8000, 0x7FFF) because the firmware never writes them.
  bool begin() {
    uint16_t lo, hi;
    return i2cProbe(addr) && i2cRead16(addr, 0x02, lo) && i2cRead16(addr, 0x03, hi) && lo == 0x8000 && hi == 0x7FFF;
  }
  bool start(int ch) {
    uint16_t cfg = 0x8000 | ((4 + ch) << 12) | (1 << 9) | (1 << 8) | (4 << 5) | 0x0003;
    return i2cWrite16(addr, 0x01, cfg);
  }
  bool readVolts(float &v) {
    uint16_t raw;
    if (!i2cRead16(addr, 0x00, raw)) return false;
    v = (int16_t)raw * 4.096f / 32768.0f;
    return true;
  }
private:
  uint8_t addr;
};

// 10 k NTC (B value from the settings, 3950 typical) to GND with 10 k to
// 3.3 V. Returns NAN when open or shorted.
inline float ntcCelsius(float v, float beta = 3950.0f) {
  if (v < 0.05f || v > 3.25f) return NAN;
  float r = 10000.0f * v / (3.3f - v);
  return 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / beta) - 273.15f;
}

// --------------------------------------------------------------- MCP23017 --
// Port A = inputs with pull-ups, except GPA7 (precharge relay output).
// Port B = outputs.
// Only address 0x20 (carrier U3) is used, so no other I2C device can be
// mistaken for the panel chip. 0x21 is the expansion chip (ExpanderIO).
inline uint8_t g_mcpAddr = 0;

// True only if a real MCP23017 answers at a: write a pattern to IPOLA and read
// it back (an ACK alone can be faked by a bus without pull-ups).
inline bool mcpVerify(uint8_t a) {
  if (!i2cProbe(a)) return false;
  uint8_t v = 0;
  bool ok = i2cWrite8(a, 0x02, 0x5A) && i2cRead(a, 0x02, &v, 1) && v == 0x5A;
  i2cWrite8(a, 0x02, 0x00);   // input polarity back to normal
  return ok;
}

class MCP23017 {
public:
  bool begin() {
    g_mcpAddr = 0;
    for (uint8_t a = ADDR_MCP23017; a <= ADDR_MCP23017; a++) {
      if (!mcpVerify(a)) continue;
      g_mcpAddr = a;
      i2cWrite8(a, 0x14, 0x00);   // OLATA all off (precharge output low)
      i2cWrite8(a, 0x00, (uint8_t)~PANEL_OUT_A_MASK);   // IODIRA: inputs, except the precharge output
      i2cWrite8(a, 0x0C, (uint8_t)~PANEL_OUT_A_MASK);   // GPPUA pull-ups on the inputs
      i2cWrite8(a, 0x15, 0x00);   // OLATB all off
      i2cWrite8(a, 0x01, 0x00);   // IODIRB outputs
      return true;
    }
    return false;
  }
  bool readA(uint8_t &v) { return g_mcpAddr && i2cRead(g_mcpAddr, 0x12, &v, 1); }
  bool writeB(uint8_t v) { return g_mcpAddr && i2cWrite8(g_mcpAddr, 0x15, v); }
  bool writeA(uint8_t v) { return g_mcpAddr && i2cWrite8(g_mcpAddr, 0x14, v & PANEL_OUT_A_MASK); }
};

// ------------------------------------------------- expansion MCP23017 (0x21) --
// 16 general-purpose pins on carrier J18 (EXP_A0-7 = bits 0-7, EXP_B0-7 = bits 8-15).
// dir bit 1 = input with pull-up (power-up default of the chip), 0 = output.
class ExpanderIO {
public:
  bool begin(uint16_t dirMask) {
    ok = mcpVerify(ADDR_MCP_EXP);
    if (!ok) return false;
    dir = dirMask & ~0x8080;                          // GPA7/GPB7 are output-only on current MCP23017 silicon
    i2cWrite8(ADDR_MCP_EXP, 0x14, 0x00);              // OLATA/B low before any pin becomes an output
    i2cWrite8(ADDR_MCP_EXP, 0x15, 0x00);
    out = 0;
    i2cWrite8(ADDR_MCP_EXP, 0x0C, dir & 0xFF);        // GPPUA/B: pull-ups on the inputs only
    i2cWrite8(ADDR_MCP_EXP, 0x0D, dir >> 8);
    i2cWrite8(ADDR_MCP_EXP, 0x00, dir & 0xFF);        // IODIRA/B
    i2cWrite8(ADDR_MCP_EXP, 0x01, dir >> 8);
    return true;
  }
  bool read(uint16_t &v) {
    uint8_t b[2];
    if (!ok || !i2cRead(ADDR_MCP_EXP, 0x12, b, 2)) return false;   // GPIOA then GPIOB
    v = b[0] | (b[1] << 8);
    return true;
  }
  bool write(uint16_t v) {
    v &= ~dir;                                         // only pins configured as outputs
    if (!ok) return false;
    if (v == out) return true;
    bool r = i2cWrite8(ADDR_MCP_EXP, 0x14, v & 0xFF) && i2cWrite8(ADDR_MCP_EXP, 0x15, v >> 8);
    if (r) out = v;
    return r;
  }
  bool ok = false;
  uint16_t dir = 0xFFFF, out = 0;
};
