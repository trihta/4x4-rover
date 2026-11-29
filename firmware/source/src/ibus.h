#pragma once
// FlySky i-BUS receiver parser (FS-iA6B, FS-iA10B ...).
// Frame: 32 bytes = 0x20 0x40, 14 channels x 2 bytes (LE), checksum (LE).
// IBusParser is pure C++ (tested on the PC); IBus adds the serial port.
#include <stdint.h>

class IBusParser {
public:
  static const int CHANNELS = 14;
  IBusParser() { for (int i = 0; i < CHANNELS; i++) ch[i] = 1500; }

  // One byte from the receiver. Returns true when it completed a valid frame.
  bool feed(uint8_t b) {
    if (len_ == 0) {
      if (b == 0x20) buf_[len_++] = b;
      return false;
    }
    if (len_ == 1 && b != 0x40) {
      len_ = 0;
      if (b == 0x20) buf_[len_++] = b;
      return false;
    }
    buf_[len_++] = b;
    if (len_ < 32) return false;
    len_ = 0;
    uint16_t sum = 0xFFFF;
    for (int i = 0; i < 30; i++) sum -= buf_[i];
    uint16_t rx = buf_[30] | (buf_[31] << 8);
    if (sum != rx) {
      errors++;
      return false;
    }
    for (int c = 0; c < CHANNELS; c++) ch[c] = (buf_[2 + c * 2] | (buf_[3 + c * 2] << 8)) & 0x0FFF;
    frames++;
    return true;
  }

  // Stick as -1..1 (1000..2000 us)
  float axis(int c) const {
    if (c < 0 || c >= CHANNELS) return 0;
    float v = (ch[c] - 1500) / 500.0f;
    return v > 1 ? 1 : (v < -1 ? -1 : v);
  }
  // Two-position switch
  bool on(int c) const { return c >= 0 && c < CHANNELS && ch[c] > 1700; }

  uint16_t ch[CHANNELS];
  uint32_t frames = 0, errors = 0;

private:
  uint8_t buf_[32] = {};
  int len_ = 0;
};

#ifdef ARDUINO
#include <Arduino.h>

class IBus : public IBusParser {
public:
  void begin(HardwareSerial &s, int rxPin) {
    ser_ = &s;
    s.begin(115200, SERIAL_8N1, rxPin, -1);
  }

  // Call often. Returns true when a new valid frame arrived.
  bool update() {
    bool got = false;
    while (ser_ && ser_->available()) {
      if (feed((uint8_t)ser_->read())) {
        lastMs_ = millis();
        got = true;
      }
    }
    return got;
  }

  bool alive(uint32_t timeoutMs) const {
    return lastMs_ != 0 && (millis() - lastMs_) < timeoutMs;
  }

private:
  HardwareSerial *ser_ = nullptr;
  uint32_t lastMs_ = 0;
};
#endif
