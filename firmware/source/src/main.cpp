// ============================================================================
//  Rover controller firmware v2 (ESP32-S3 + W5500)
//  See README.md and the firmware spec for what each task does.
// ============================================================================
#include <Arduino.h>
#include <Wire.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "keys.h"
#include "debug.h"
#include <esp_heap_caps.h>

// ---- boot pin check: tells a carrier problem from a firmware one without a meter.
// Each line is read twice before anything drives it: with the internal pull-down
// (reads HIGH only if something on the board pulls it up, e.g. the carrier's
// 4.7 k I2C pull-ups or its 10 k E-stop pull-up to 3.3 V) and with the internal
// pull-up (reads LOW only if something holds it down).
struct PinProbe { const char *name; int pin; bool pd, pu; };
static PinProbe probes[] = {{"SDA (GPIO47)", PIN_SDA, 0, 0}, {"SCL (GPIO48)", PIN_SCL, 0, 0},
                            {"E-stop (GPIO21)", PIN_ESTOP, 0, 0}, {"J10 (GPIO42)", PIN_J10, 0, 0}};
static void probePins() {
  for (auto &p : probes) {
    pinMode(p.pin, INPUT_PULLDOWN); delayMicroseconds(300); p.pd = digitalRead(p.pin);
    pinMode(p.pin, INPUT_PULLUP);   delayMicroseconds(300); p.pu = digitalRead(p.pin);
    pinMode(p.pin, INPUT);
  }
}
static void reportPins() {
  for (auto &p : probes) {
    const char *what = p.pd ? "pulled up on the board"
                     : !p.pu ? "HELD LOW on the board"
                     : "nothing connected (floating)";
    Con.printf("Pin check: %-16s %s\n", p.name, what);
  }
  bool rail = probes[0].pd && probes[1].pd && probes[2].pd;
  bool none = !probes[0].pd && !probes[1].pd && !probes[2].pd && probes[0].pu && probes[1].pu && probes[2].pu;
  Con.printf("Pin check: carrier 3.3 V %s\n", rail ? "present (I2C and E-stop pull-ups seen)"
                                              : none ? "not seen (bare ESP, or the carrier's 3.3 V is missing)"
                                                     : "SUSPECT: some pull-ups missing or a line held low");
}
static void scanI2c() {
  String found;
  int n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { char b[8]; snprintf(b, sizeof b, " 0x%02X", a); found += b; n++; }
  }
  Con.printf("I2C scan: %d device%s%s\n", n, n == 1 ? "" : "s", n ? found.c_str() : " (none)");
}

void setup() {
  probePins();                         // before anything drives the lines (see above)
  // Hold the power latch first, so releasing the button doesn't switch us off.
  powerLatchInit();

  // A software, watchdog or brownout reset of the ESP32 does not reset the
  // MCP23017s (their RESET follows the EN pin only), so they keep driving
  // their latched outputs (contactor, aux) for the ~0.3 s until this point.
  // Clear the output latches before anything else. If the reset hit in the
  // middle of an I2C transfer a slave may hold SDA low, so free the bus first
  // (9 clocks + STOP), then write and check the ACK, with retries.
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SCL, HIGH);
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(5);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  }
  digitalWrite(PIN_SCL, LOW); delayMicroseconds(5);    // STOP: SCL low, SDA low, SCL high, SDA high
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SDA, LOW);  delayMicroseconds(5);
  digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  digitalWrite(PIN_SDA, HIGH); delayMicroseconds(5);
  Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
  for (uint8_t a : {(uint8_t)ADDR_MCP23017, (uint8_t)ADDR_MCP_EXP}) {
    for (int attempt = 0; attempt < 3; attempt++) {
      Wire.beginTransmission(a);
      Wire.write((uint8_t)0x14);                       // OLATA, then OLATB (sequential)
      Wire.write((uint8_t)0);
      Wire.write((uint8_t)0);
      uint8_t err = Wire.endTransmission();
      if (err == 0 || err == 2 || err == 4) break;     // done, or no chip at this address
      delay(2);
    }
  }

  Serial.begin(115200);
  delay(100);

  // Anything of 512 bytes or more that the firmware allocates goes to PSRAM
  // (8 MB), keeping the internal RAM for Wi-Fi, the network, Bluetooth and
  // the task stacks. The radio and DMA drivers ask for internal RAM themselves.
  heap_caps_malloc_extmem_enable(512);

  gMutex = xSemaphoreCreateMutex();
  i2cMutex = xSemaphoreCreateMutex();

  dbgInit();
  bool loaded = settingsLoad(g.cfg);
  controlInit();                       // motor outputs to a safe state first: brakes on, no PWM
  logInit();                           // console ring, log storage (the first start formats it, a few seconds)
  Con.printf("\nRover controller %s starting\n", FW_VERSION);
  reportPins();
  scanI2c();
  if (!loaded) {
    settingsSave(g.cfg);               // first boot or new settings layout: store the defaults
    Con.println("Settings: defaults (first start of this version)");
  }
  keysInit();
  systemInit();                        // counters, fault log, panel, buzzer
  gnssInit();
  netInit();                           // Ethernet, Wi-Fi
  if (!loaded) logEvent("settings", "settings reset to the defaults of %s", FW_VERSION);

  xTaskCreatePinnedToCore(controlTask, "control", 6144, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(sensorTask, "sensors", 7168, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(systemTask, "system", 8192, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(logTask, "log", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(gnssTask, "gnss", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(padTask, "pad", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(webTask, "web", 12288, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(wsTask, "ws", 6144, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(consoleTask, "console", 4096, nullptr, 1, nullptr, 0);
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in the tasks above
}
