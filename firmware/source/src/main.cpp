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
#include "memwatch.h"
#include <Preferences.h>
#include "diag.h"
#include "drivers/i2cbus.h"

// ---- boot pin check: tells a carrier problem from a firmware one without a meter.
// Each line is read twice before anything drives it: with the internal pull-down
// (reads HIGH only if something on the board pulls it up, e.g. the carrier's
// 4.7 k I2C pull-ups or its 10 k E-stop pull-up to 3.3 V) and with the internal
// pull-up (reads LOW only if something holds it down).
struct PinProbe { const char *name; int pin; bool pd, pu; };
static PinProbe probes[] = {{"SDA", PIN_SDA, 0, 0}, {"SCL", PIN_SCL, 0, 0},
                            {"E-stop", PIN_ESTOP, 0, 0}, {"J10", PIN_J10, 0, 0}};
static void probePins() {
  for (auto &p : probes) {
    pinMode(p.pin, INPUT_PULLDOWN); delayMicroseconds(300); p.pd = digitalRead(p.pin);
    pinMode(p.pin, INPUT_PULLUP);   delayMicroseconds(300); p.pu = digitalRead(p.pin);
    pinMode(p.pin, INPUT);
  }
}
static void reportPins() {
  for (auto &p : probes) {
    bool isJ10 = p.pin == PIN_J10;
    const char *what = p.pd ? "pulled up on the board"
                     : !p.pu ? (isJ10 ? "pulled down on the board (normal: 10 k, nothing on J10)" : "HELD LOW on the board")
                     : "nothing connected (floating)";
    Con.printf("Pin check: %-7s GPIO%-2d %s\n", p.name, p.pin, what);
  }
  bool rail = probes[0].pd && probes[1].pd && probes[2].pd;
  bool none = !probes[0].pd && !probes[1].pd && !probes[2].pd && probes[0].pu && probes[1].pu && probes[2].pu;
  Con.printf("Pin check: carrier 3.3 V %s\n", rail ? "present (I2C and E-stop pull-ups seen)"
                                              : none ? "not seen (bare ESP, or the carrier's 3.3 V is missing)"
                                                     : "SUSPECT: some pull-ups missing or a line held low");
}

// ---- I2C bus test (only when the pull-ups were seen): finds SDA/SCL shorted
// together or stuck, and how fast each line rises (slow = heavy load).
static const char *busFault = nullptr;
static uint32_t riseUs[2] = {0, 0};
static bool busTested = false;
static uint32_t riseTime(int pin) {
  pinMode(pin, OUTPUT_OPEN_DRAIN);
  digitalWrite(pin, LOW);
  delayMicroseconds(20);
  uint32_t t0 = micros();
  pinMode(pin, INPUT);
  while (!digitalRead(pin) && micros() - t0 < 2000) {}
  return micros() - t0;
}
static void busTest() {
  if (!(probes[0].pd && probes[1].pd)) return;       // no pull-ups: bare board, nothing to test
  busTested = true;
  pinMode(PIN_SDA, INPUT);
  pinMode(PIN_SCL, INPUT);
  delayMicroseconds(50);
  if (!digitalRead(PIN_SDA) || !digitalRead(PIN_SCL)) { busFault = "a line is stuck low"; return; }
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN); digitalWrite(PIN_SCL, LOW); delayMicroseconds(20);
  bool sdaOk = digitalRead(PIN_SDA);
  pinMode(PIN_SCL, INPUT); delayMicroseconds(50);
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN); digitalWrite(PIN_SDA, LOW); delayMicroseconds(20);
  bool sclOk = digitalRead(PIN_SCL);
  pinMode(PIN_SDA, INPUT); delayMicroseconds(50);
  if (!sdaOk || !sclOk) { busFault = "SDA and SCL are shorted together"; return; }
  riseUs[0] = riseTime(PIN_SDA);
  riseUs[1] = riseTime(PIN_SCL);
  if (riseUs[0] >= 2000 || riseUs[1] >= 2000) busFault = "a line does not rise (pull-up missing or line loaded)";
}

// One pass over 0x08-0x77 on the bus as Wire is set up now.
static int scanPass(String &found, int codes[6]) {
  int n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    uint8_t e = Wire.endTransmission();
    if (e == 0) { char b[8]; snprintf(b, sizeof b, " 0x%02X", a); found += b; n++; }
    else codes[e < 6 ? e : 4]++;
  }
  return n;
}

// Scan by hand: plain GPIO bit-banging at about 10 kHz, no I2C driver involved.
// Tells "the chips don't answer" apart from "the I2C driver isn't working".
static int bbN = -1;
static String bbFound;
static bool wireOk = true;
static void bbScan() {
  auto sda = [](int v) { digitalWrite(PIN_SDA, v); };
  auto scl = [](int v) { digitalWrite(PIN_SCL, v); };
  auto dly = [] { delayMicroseconds(25); };
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN); pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);   // input stays readable
  sda(HIGH); scl(HIGH); delayMicroseconds(100);
  bbN = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    sda(LOW); dly(); scl(LOW); dly();                                  // START
    uint8_t b = a << 1;                                                // address + write
    for (int i = 7; i >= 0; i--) { sda((b >> i) & 1); dly(); scl(HIGH); dly(); dly(); scl(LOW); dly(); }
    sda(HIGH); dly(); scl(HIGH); dly();
    bool ack = digitalRead(PIN_SDA) == LOW;                            // 9th clock: ACK?
    dly(); scl(LOW); dly();
    sda(LOW); dly(); scl(HIGH); dly(); sda(HIGH); dly(); dly();        // STOP
    if (ack) { char t[8]; snprintf(t, sizeof t, " 0x%02X", a); bbFound += t; bbN++; }
  }
  pinMode(PIN_SDA, INPUT); pinMode(PIN_SCL, INPUT);
}

static int earlyN = -1;                 // scan before the motor/brake outputs are driven
static String earlyFound;

// The boot I2C report is kept so it can be shown again later: without PSRAM the
// web console only holds the last few dozen lines, and USB misses the boot.
static String i2cReport;
static void rep(const char *fmt, ...) {
  char b[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  Con.print(b);
  i2cReport += b;
}

// Can the ESP actually pull each line low? Pin must be free of the driver.
static void pullTest(int pin, const char *name) {
  pinMode(pin, OUTPUT_OPEN_DRAIN);
  digitalWrite(pin, LOW);
  delayMicroseconds(100);
  int lo = digitalRead(pin);
  digitalWrite(pin, HIGH);
  delayMicroseconds(300);
  int hi = digitalRead(pin);
  pinMode(pin, INPUT);
  Con.printf("  %s (GPIO%d): pulled low reads %s, let go reads %s\n", name, pin,
             lo ? "HIGH (the ESP can't pull it low!)" : "low (ok)", hi ? "high (ok)" : "LOW (no pull-up?)");
}

// Console "i2c hold": SDA and SCL held low for 30 s, to measure with a meter.
void i2cHoldCommand() {
  bool was = g_i2cOff;
  { I2CLock l; g_i2cOff = true; Wire.end(); }
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN); pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SDA, LOW); digitalWrite(PIN_SCL, LOW);
  Con.println("SDA and SCL held low for 30 s: measure J20 pin 4 and pin 3, and the chip legs. Both should read about 0 V.");
  for (int i = 30; i > 0; i -= 5) {
    Con.printf("  %d s left, ESP reads SDA %s, SCL %s\n", i, digitalRead(PIN_SDA) ? "HIGH" : "low",
               digitalRead(PIN_SCL) ? "HIGH" : "low");
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
  digitalWrite(PIN_SDA, HIGH); digitalWrite(PIN_SCL, HIGH);
  pinMode(PIN_SDA, INPUT); pinMode(PIN_SCL, INPUT);
  { I2CLock l; Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ); g_i2cOff = was; }
  Con.println("Released, I2C back to normal.");
}

// Console "pins": does each carrier signal reach its ESP GPIO? Every carrier
// line has a pull resistor; the internal pull the other way must lose to it.
// Run it on the carrier (and bare, to compare). Restarts afterwards, because
// it takes the pins away from the motor outputs and the I2C driver.
void pinsCommand() {
  struct P { const char *name; int gpio; int pull; };  // pull: -1 down on the carrier, +1 up
  static const P list[] = {
    {"PWM FL", PIN_PWM[0], -1}, {"PWM RL", PIN_PWM[1], -1}, {"PWM FR", PIN_PWM[2], -1}, {"PWM RR", PIN_PWM[3], -1},
    {"DIR L", PIN_DIR[0], -1}, {"DIR R", PIN_DIR[1], -1}, {"BRAKE L", PIN_BRAKE[0], -1}, {"BRAKE R", PIN_BRAKE[1], -1},
    {"SPEED FL", PIN_SPEED[0], -1}, {"SPEED RL", PIN_SPEED[1], -1}, {"SPEED FR", PIN_SPEED[2], -1},
    {"SPEED RR", PIN_SPEED[3], -1}, {"VBAT", PIN_VBAT, -1}, {"J10", PIN_J10, -1}, {"E-stop", PIN_ESTOP, +1},
    {"SDA", PIN_SDA, +1}, {"SCL", PIN_SCL, +1}};
  { I2CLock l; g_i2cOff = true; Wire.end(); }
  Con.println("Pin check (carrier pull resistors as seen from the ESP):");
  for (auto &p : list) {
    pinMode(p.gpio, INPUT_PULLUP);   delayMicroseconds(300); int up = digitalRead(p.gpio);
    pinMode(p.gpio, INPUT_PULLDOWN); delayMicroseconds(300); int dn = digitalRead(p.gpio);
    pinMode(p.gpio, INPUT);
    const char *v;
    if (up && !dn) v = "nothing attached (floating)";
    else if (!up && !dn) v = "pulled DOWN";
    else if (up && dn) v = "pulled UP";
    else v = "odd reading";
    bool ok = (p.pull < 0 && !up && !dn) || (p.pull > 0 && up && dn);
    Con.printf("  %-9s GPIO%-2d  %-28s %s\n", p.name, p.gpio, v, ok ? "ok" : "<-- not as on the carrier");
    vTaskDelay(1);
  }
#ifndef CARRIER_REV3
  Con.println("Note: GPIO47/48 also have pull-ups on the ESP board itself, so 'pulled UP' there proves nothing.");
#endif
  Con.println("Restarting in 3 s to put the pins back...");
  vTaskDelay(pdMS_TO_TICKS(3000));
  ESP.restart();
}

// Console "i2c": the boot report again, then a fresh scan both ways.
void i2cDiagCommand() {
  Con.print("--- I2C report from boot ---\n");
  Con.print(i2cReport.length() ? i2cReport : String("(none)\n"));
  if (g_i2cOff) { Con.println("--- I2C is switched off, no live scan ---"); return; }
  String f; int c[6] = {0}; int n;
  {
    I2CLock l;
    // Restart the driver first, as at boot: a scan through a driver that has
    // been in use for a while answered "found" for every other address.
    Wire.end();
    Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
    n = scanPass(f, c);
    Wire.end();
    Con.println("--- can the ESP pull the lines low? ---");
    pullTest(PIN_SDA, "SDA");
    pullTest(PIN_SCL, "SCL");
    bbFound = "";
    bbScan();
    Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
  }
  Con.printf("--- now: driver scan %d device%s%s (no answer %d, bus error %d, timeout %d); "
             "by hand %d device%s%s ---\n", n, n == 1 ? "" : "s", n ? f.c_str() : " (none)",
             c[2] + c[3], c[4] + c[1], c[5], bbN, bbN == 1 ? "" : "s", bbN ? bbFound.c_str() : " (none)");
}

static void i2cReportLater(void *) {
  vTaskDelay(pdMS_TO_TICKS(8000));
  Con.print("--- I2C report from boot (repeated; type i2c on USB for a fresh scan) ---\n");
  Con.print(i2cReport);
  vTaskDelete(nullptr);
}

static void scanI2c() {
  if (busTested)
    rep("I2C bus test: %s (rise SDA %lu us, SCL %lu us)\n", busFault ? busFault : "ok",
               (unsigned long)riseUs[0], (unsigned long)riseUs[1]);
  if (busFault) rep("I2C: bus fault, I2C switched off until the next restart so it can't disturb the rest\n");
  if (g_i2cOff) return;
  String found;
  int codes[6] = {0};
  int n = scanPass(found, codes);
  rep("I2C scan: %d device%s%s; no answer %d, bus error %d, timeout %d\n", n, n == 1 ? "" : "s",
             n ? found.c_str() : " (none)", codes[2] + codes[3], codes[4] + codes[1], codes[5]);
  if (!wireOk) rep("I2C driver: FAILED to start (Wire.begin returned false)\n");
  if (bbN >= 0)
    rep("I2C scan by hand (no driver, 10 kHz): %d device%s%s\n", bbN, bbN == 1 ? "" : "s",
               bbN ? bbFound.c_str() : " (none)");
  if (earlyN >= 0)
    rep("I2C scan before the motor outputs were set: %d device%s%s\n", earlyN, earlyN == 1 ? "" : "s",
               earlyN ? earlyFound.c_str() : " (none)");
  if (n || !busTested) return;
  // Nothing answered on a healthy bus: try slowly (heavy line load), then with
  // SDA and SCL swapped (header pins 24/25 the other way round), then restore.
  struct { int sda, scl; const char *what; } tries[] = {{PIN_SDA, PIN_SCL, "at 100 kHz"},
                                                        {PIN_SCL, PIN_SDA, "with SDA and SCL swapped"}};
  for (auto &t : tries) {
    Wire.end();
    Wire.begin(t.sda, t.scl, 100000);
    String f2;
    int c2[6] = {0};
    int n2 = scanPass(f2, c2);
    rep("I2C scan %s: %d device%s%s\n", t.what, n2, n2 == 1 ? "" : "s", n2 ? f2.c_str() : " (none)");
  }
  Wire.end();
  Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
}

void setup() {
  probePins();                         // before anything drives the lines (see above)
  busTest();
  if (busTested && !busFault) bbScan();   // before the I2C driver owns the pins
  diagLoad();                          // test switches and the crash-loop guard
  g_i2cOff = busFault || g_diag.i2cOff;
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
  wireOk = Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
  for (uint8_t a : {(uint8_t)ADDR_MCP23017, (uint8_t)ADDR_MCP_EXP}) {
    if (g_i2cOff) break;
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

  if (!g_i2cOff) { int c0[6] = {0}; earlyN = scanPass(earlyFound, c0); }

  Serial.begin(115200);
  delay(100);

  // Anything of 512 bytes or more that the firmware allocates goes to PSRAM
  // (8 MB), keeping the internal RAM for Wi-Fi, the network, Bluetooth and
  // the task stacks. The radio and DMA drivers ask for internal RAM themselves.
  if (!g_diag.psramOff) heap_caps_malloc_extmem_enable(512);

  gMutex = xSemaphoreCreateMutex();
  i2cMutex = xSemaphoreCreateMutex();

  dbgInit();
  memMark("boot: debug ring");
  bool loaded = settingsLoad(g.cfg);
  controlInit();                       // motor outputs to a safe state first: brakes on, no PWM
  logInit();                           // console ring, log storage (the first start formats it, a few seconds)
  memMark("boot: log storage");
  Con.printf("\nRover controller %s starting\n", FW_VERSION);
#ifdef CARRIER_REV3MOD
  Con.println("Pin map: carrier Rev 3 with the PSRAM mod: SDA 47, SCL 48, PWM 45/42/41/40, brakes 38/46, J10 39; PSRAM on");
#endif
#ifdef CARRIER_REV3
  Con.println("Pin map: carrier Rev 3 (J2 row mirrored): SDA 36, SCL 35, PWM 45/42/41/40, brakes 38/37, J10 39; PSRAM not used");
#endif
  diagPrintBoot();
  reportPins();
  scanI2c();
  xTaskCreatePinnedToCore(i2cReportLater, "i2crep", 4096, nullptr, 1, nullptr, 0);
  if (!loaded) {
    settingsSave(g.cfg);               // first boot or new settings layout: store the defaults
    Con.println("Settings: defaults (first start of this version)");
  }
  keysInit();
  systemInit();                        // counters, fault log, panel, buzzer
  memMark("boot: system");
  gnssInit();
  netInit();                           // Ethernet, Wi-Fi
  memMark("boot: Ethernet, Wi-Fi");
  if (!loaded) logEvent("settings", "settings reset to the defaults of %s", FW_VERSION);

  xTaskCreatePinnedToCore(controlTask, "control", 5120, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(sensorTask, "sensors", 5632, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(netTask, "net", 6144, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(systemTask, "system", 6144, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(logTask, "log", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(gnssTask, "gnss", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(padTask, "pad", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(webTask, "web", 9216, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(wsTask, "ws", 5120, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(consoleTask, "console", 4096, nullptr, 1, nullptr, 0);
  memMark("boot: tasks started");
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in the tasks above
}
