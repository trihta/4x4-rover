// ============================================================================
//  System task: core 0, 10 Hz.
//  Aux power, front panel (button, display, LEDs, buzzer), shutdown sequence,
//  state of charge, lifetime counters and the fault log.
// ============================================================================
#include <Arduino.h>
#include <Preferences.h>
#include <ETH.h>
#include <WiFi.h>
#include "diag.h"
#include "config.h"
#include "state.h"
#include "memwatch.h"
#include "logstore.h"
#include "drivers/sensors_hw.h"
#include "drivers/oled.h"
#include "net.h"
#include "debug.h"

static const uint32_t STATS_MAGIC = 0x52565354;   // "RVST"

static MCP23017 mcp;
static bool mcpOk = false;

static void outputsOff() {        // contactor, precharge, aux and LEDs off
  if (!mcpOk) return;
  mcp.writeB(0);
  mcp.writeA(0);
}
static Oled oled;
static bool oledOk = false;

// ------------------------------------------------------- power, header J10 --
// J10 pin 2 (GPIO 42) is either the Pololu OFF line or the GNSS data input,
// chosen by the j10Mode setting. The carrier's 10 k pull-down keeps it low.
// The pin is only ever an input, except for the 100 ms Pololu OFF pulse, and
// that pulse is refused if anything is driving the line (a GNSS module's TX
// idles high), so a wrong setting can't make two outputs fight.
static bool j10Driven = false;     // something other than us pulled J10 pin 2 high

void powerLatchInit() {
  pinMode(PIN_J10, INPUT);           // low through the pull-down = Pololu stays on
}

static void j10Watch(uint8_t mode) {
  if (mode == 1 && !j10Driven && digitalRead(PIN_J10) == HIGH) {
    j10Driven = true;
    Guard lk;
    g.sys.j10Mismatch = true;
  }
}

// true = power was cut by the Pololu (or we're still running on USB)
static bool powerOff(uint8_t mode) {
  Con.println("Switching power off");
  Serial.flush();
  if (mode != 1) return false;                         // 1-0-2 switch: the user switches off
  if (j10Driven || digitalRead(PIN_J10) == HIGH) {     // GNSS on J10: never drive against it
    Con.println("J10 is driven by something else; not pulsing the Pololu OFF pin");
    return false;
  }
  pinMode(PIN_J10, OUTPUT);
  digitalWrite(PIN_J10, HIGH);       // pulse the Pololu OFF pin
  delay(100);
  digitalWrite(PIN_J10, LOW);
  pinMode(PIN_J10, INPUT);           // still running = powered over USB
  return true;
}

// ------------------------------------------------------------- persistence --
void systemSaveNow() {
  Stats st;
  FaultLog lg;
  { Guard lk; st = g.stats; lg = g.log; }
  Preferences p;
  if (p.begin("stats", false)) {
    p.putBytes("s", &st, sizeof(st));
    p.putBytes("log", &lg, sizeof(lg));
    p.end();
  }
}

static void loadStats() {
  Preferences p;
  memset(&g.stats, 0, sizeof(g.stats));
  memset(&g.log, 0, sizeof(g.log));
  if (p.begin("stats", true)) {
    if (p.getBytesLength("s") == sizeof(Stats)) p.getBytes("s", &g.stats, sizeof(Stats));
    if (p.getBytesLength("log") == sizeof(FaultLog)) p.getBytes("log", &g.log, sizeof(FaultLog));
    p.end();
  }
  if (g.stats.magic != STATS_MAGIC) {
    memset(&g.stats, 0, sizeof(g.stats));
    memset(&g.log, 0, sizeof(g.log));
    g.stats.magic = STATS_MAGIC;
  }
  if (g.log.count > 32 || g.log.head >= 32) memset(&g.log, 0, sizeof(g.log));
  g.stats.boots++;
}

static void logFault(int bit, uint32_t poweredS) {   // call with the lock held
  FaultLog &l = g.log;
  l.e[l.head].poweredS = poweredS;
  l.e[l.head].bit = bit;
  l.head = (l.head + 1) % 32;
  if (l.count < 32) l.count++;
}

// ------------------------------------------------------------------ buzzer --
struct Note { uint16_t hz; uint8_t ticks; };
static Note tune[12];
static int tuneLen = 0, tunePos = 0, tuneLeft = 0;

// Active buzzer on MCP23017 GPA6: on/off only, written with the other
// port A outputs every 100 ms. Note pitches are kept for the patterns.
static bool buzzerOn = false;
static void buzz(uint16_t hz) { buzzerOn = hz != 0; }

static void play(std::initializer_list<Note> notes) {
  tuneLen = 0;
  for (const Note &n : notes) if (tuneLen < 12) tune[tuneLen++] = n;
  tunePos = 0;
  tuneLeft = 0;
}

static void tuneStep() {
  if (tuneLeft > 0) { tuneLeft--; return; }
  if (tunePos >= tuneLen) { buzz(0); return; }
  buzz(tune[tunePos].hz);
  tuneLeft = tune[tunePos].ticks - 1;
  tunePos++;
}

// ------------------------------------------------------------ battery SoC --
// Resting cell voltage for 0, 5, ... 100 %.
static float socFromCell(float v, uint8_t chem) {
  static const float LIPO[] = {3.27f, 3.61f, 3.69f, 3.71f, 3.73f, 3.75f, 3.77f, 3.79f, 3.80f, 3.82f, 3.84f,
                               3.85f, 3.87f, 3.91f, 3.95f, 3.98f, 4.02f, 4.08f, 4.11f, 4.15f, 4.20f};
  static const float LIION[] = {3.00f, 3.30f, 3.43f, 3.50f, 3.55f, 3.59f, 3.62f, 3.65f, 3.68f, 3.71f, 3.74f,
                                3.77f, 3.81f, 3.84f, 3.88f, 3.92f, 3.96f, 4.00f, 4.05f, 4.10f, 4.18f};
  const float *V = chem == 1 ? LIION : LIPO;
  if (v <= V[0]) return 0;
  for (int i = 1; i < 21; i++)
    if (v <= V[i]) return (i - 1 + (v - V[i - 1]) / (V[i] - V[i - 1])) * 5.0f;
  return 100;
}

// ================================================================== init ==
void systemInit() {
  loadStats();
  g.sys.auxWanted = g.cfg.auxBoot & 0x3F;
  if (g.cfg.j10Mode == 1) j10Watch(1);
  g.sys.webMode = g.cfg.webMode;
  mcpOk = mcp.begin();
  oledOk = oled.begin(g.cfg.sh1106);
  { Guard lk; g.sys.oledOk = oledOk; }
  Con.printf("Panel: MCP23017 %s (0x%02X), display %s\n", mcpOk ? "ok" : "missing", g_mcpAddr, oledOk ? "ok" : "missing");
}

// ================================================================ display ==
static void line(int row, const char *fmt, ...) {
  char b[24];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  oled.text(row, 0, b);
}

static int topFault(uint32_t f) {
  static const int order[] = {8, 9, 4, 18, 28, 31, 10, 11, 12, 13, 25, 27, 0, 1, 2, 17, 26, 16, 3, 24, 19, 14, 15, 30,
                              29, 7, 5, 20, 21, 23, 22, 6};
  for (int b : order) if (f & (1u << b)) return b;
  return -1;
}

static void drawScreen(int screen, int sdPhase, uint32_t sdLeft, const Settings &c, const SensorData &sn,
                       const DriveData &d, const SysData &sy, const Stats &st, uint32_t faults, const GnssData &gn) {
  oled.clear();
  if (sdPhase == 2 && c.j10Mode == 1 && !sy.j10Mismatch) {
    oled.text(1, 0, "POWER OFF", 2);
    line(4, "Release the button");
    line(5, "or unplug USB");
  } else if (sdPhase == 2) {
    oled.text(0, 0, "SAFE TO", 2);
    oled.text(2, 0, "SWITCH OFF", 2);
    line(5, "Main switch to 0");
    line(7, "Button: start again");
  } else if (sdPhase == 1) {
    oled.text(0, 0, "SHUTDOWN", 2);
    line(3, "Waiting for the Pi");
    line(4, "%lu s left", (unsigned long)sdLeft);
  } else if (screen == 0) {
    oled.text(0, 0, stateName(d.state), 2);
    line(2, "Mode %-10s %s", modeName(d.mode), srcName(d.src));
    if (sn.vbatValid) line(3, "Bat %5.2fV %s", sn.vbat, sy.soc >= 0 ? (String((int)sy.soc) + "%").c_str() : "");
    else line(3, "Bat --");
    line(4, "%5.1fA %5.0fW", sn.current, sn.power);
    int tf = topFault(faults);
    line(5, "%s", tf >= 0 ? faultName(tf) : "No faults");
    if (sy.ethUp) line(7, "%s", ETH.localIP().toString().c_str());
    else if (sy.wifiUp) line(7, "%s", WiFi.localIP().toString().c_str());
    else if (c.wifiMode == 1 || c.wifiMode == 3) line(7, "WiFi %s", WiFi.softAPIP().toString().c_str());
  } else if (screen == 1) {
    line(0, "DRIVE  L%+4.0f R%+4.0f", d.sideOut[0] * 100, d.sideOut[1] * 100);
    static const char *nm[] = {"FL", "RL", "FR", "RR"};
    for (int w = 0; w < 4; w++)
      line(1 + w, "%s %3.0f%% %5.0fp %s", nm[w], d.duty[w] * 100, d.pps[w],
           (faults & (F_STALL_FL << w)) ? "STALL" : "");
    line(6, "Slip L:%s R:%s", (faults & F_SLIP_L) ? "yes" : "no", (faults & (F_SLIP_L << 1)) ? "yes" : "no");
    line(7, "Speed ctl %s", c.speedCtl ? "on" : "off");
  } else if (screen == 2) {
    line(0, "SYSTEM  fw %s", FW_VERSION);
    line(1, "RC %s  Pi %s", (faults & F_RC_LOST) ? "lost" : "ok", (faults & F_PI_LOST) ? "lost" : "ok");
    line(2, "Eth %s", sy.ethUp ? ETH.localIP().toString().c_str() : "down");
    char t[4][6];
    for (int i = 0; i < 4; i++) {
      if (sn.tempOk[i]) snprintf(t[i], 6, "%d", (int)lroundf(sn.temp[i]));
      else strcpy(t[i], "-");
    }
    line(3, "T L%s R%s B%s A%s", t[0], t[1], t[2], t[3]);
    line(4, "Roll %+5.1f Pit %+5.1f", sn.roll, sn.pitch);
    if (c.j10Mode == 2) {
      if (gn.active && gn.fix) line(5, "GNSS fix %u sats %u", gn.fix, gn.sats);
      else line(5, "GNSS %s", gn.active ? "no fix" : "no data");
    } else if (sy.j10Mismatch) {
      line(5, "J10 MISMATCH");
    }
    if (c.wifiMode == 1 || c.wifiMode == 3) {
      line(6, "WiFi %s", c.apSsid);
      line(7, "Pass %s", c.apPass);
    } else if (c.wifiMode == 2) {
      line(6, "WiFi %s", sy.wifiUp ? "joined" : "joining");
      line(7, "%s", c.staSsid);
    } else {
      line(6, "WiFi off");
    }
  } else if (screen == 3) {
    line(0, "AUX OUTPUTS");
    for (int i = 0; i < AUX_COUNT; i++) {
      bool on = (sy.auxState >> i) & 1;
      const char *st = (i == 0 && sy.precharge) ? "pre" : on ? "on" : "off";
      line(1 + i, "%-15.15s %s", c.auxName[i], st);
    }
  } else {
    line(0, "COUNTERS");
    line(1, "Work  %lu:%02lu h", (unsigned long)(st.poweredS / 3600), (unsigned long)(st.poweredS / 60 % 60));
    line(2, "Drive %lu:%02lu h", (unsigned long)(st.drivingS / 3600), (unsigned long)(st.drivingS / 60 % 60));
    line(3, "Odo   %.2f km", st.odoM / 1000.0);
    line(4, "Energy %.0f Wh", st.energyWh);
    line(5, "Boots %lu", (unsigned long)st.boots);
    line(6, "E-stops %lu", (unsigned long)st.estops);
    line(7, "Now %.0fmAh %.1fWh", sy.usedMah, sy.usedWh);
  }
  oled.flush();
}

// ================================================================== task ==
void systemTask(void *) {
  TickType_t last = xTaskGetTickCount();
  uint32_t tick = 0;
  int screen = 0;
  bool btnSeenUp = false, btnDown = false, longFired = false, netResetDone = false;
  uint32_t btnSince = 0;
  bool offDown = false;
  uint32_t offSince = 0;
  int sdPhase = 0;                       // 0 running, 1 waiting for Pi, 2 off
  uint32_t sdSince = 0, ackSince = 0;
  uint32_t motorsOnSince = 0;
  enum { M_OFF, M_PRECHARGE, M_ON } motorPhase = M_OFF;
  uint32_t prechargeSince = 0;
  uint32_t prevFaults = 0;
  bool prevArmed = false;
  int32_t prevTicks[4] = {0, 0, 0, 0};
  bool ticksInit = false;
  uint32_t drivingMs = 0;
  float socBase = -1, mahAtBase = 0, usedMah = 0, usedWh = 0;
  uint32_t lastSave = millis(), lastLogSave = 0, lastBatBeep = 0;
  bool logDirty = false;

  play({{2000, 1}, {0, 1}, {2700, 1}});   // hello

  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(100));
    tick++;
    uint32_t now = millis();
    const float dt = 0.1f;
    if (tick % 10 == 0) { memMark("background (Wi-Fi, Ethernet, tasks)"); memCheckStacks(); }

    Settings c;
    SensorData sn;
    DriveData d;
    SysData sy;
    Stats st;
    GnssData gn;
    uint32_t faults;
    bool ack;
    {
      Guard lk;
      c = g.cfg;
      sn = g.sens;
      d = g.drv;
      sy = g.sys;
      st = g.stats;
      gn = g.gnss;
      faults = allFaults(g);
      ack = g.pi.shutdownAck;
    }
    j10Watch(c.j10Mode);

    // ---- panel chip plugged in later
    if (!mcpOk && tick % 50 == 0) mcpOk = mcp.begin();

    // ---- held from power-up for 10 s = network settings back to the defaults
    if (!btnSeenUp && sn.btn && !netResetDone && now >= 10000) {
      netResetDone = true;
      netResetDefaults();
      play({{1500, 2}, {2000, 2}, {2700, 2}, {3000, 4}});
    }

    // ---- power button: short press = next screen, 3 s = shutdown, 10 s = forced off
    bool startShutdown = sy.shutdownRequest;
    if (sn.panelOk && !sn.btn) btnSeenUp = true;  // ignore a press held since power-up
    if (btnSeenUp) {
      if (sn.btn) {
        if (!btnDown) { btnDown = true; btnSince = now; longFired = false; }
        if (!longFired && now - btnSince >= 3000) { longFired = true; startShutdown = true; }
        if (now - btnSince >= 10000 && sdPhase != 2) {
          systemSaveNow();
          outputsOff();
          sdPhase = 2;
          logEvent("power", "forced off (button held 10 s)");
          powerOff(c.j10Mode);
        }
      } else if (btnDown) {
        btnDown = false;
        if (!longFired && now - btnSince >= 50) {
          if (sdPhase == 2) {                    // safe to switch off, but the user wants to go on
            Con.println("Restarting");
            Serial.flush();
            ESP.restart();
          }
          screen = (screen + 1) % 5;
        }
      }
    }

    // ---- OFF button: hold 1 s = orderly shutdown, 10 s = forced off
    if (sn.offBtn) {
      if (!offDown) { offDown = true; offSince = now; }
      if (now - offSince >= 1000) startShutdown = true;
      if (now - offSince >= 10000 && sdPhase != 2) {
        systemSaveNow();
        outputsOff();
        sdPhase = 2;
        logEvent("power", "forced off (OFF button held 10 s)");
        powerOff(c.j10Mode);
      }
    } else {
      offDown = false;
    }

    // ---- shutdown sequence
    if (startShutdown && sdPhase == 0) {
      sdPhase = 1;
      logEvent("power", "shutdown started");
      sdSince = now;
      ackSince = 0;
      play({{2700, 2}, {0, 1}, {2000, 2}, {0, 1}, {1500, 4}});
      Guard lk;
      g.sys.shutdownActive = true;
      g.sys.shutdownRequest = false;
      g.sys.faults |= F_SHUTDOWN;
      g.pi.shutdownAck = false;
      ack = false;
    } else if (sy.shutdownRequest) {
      Guard lk;
      g.sys.shutdownRequest = false;
    }
    uint32_t sdLeft = 0;
    if (sdPhase == 1) {
      bool piPowered = sy.auxState & (1 << AUX_PI);
      if (ack && ackSince == 0) ackSince = now;
      uint32_t deadline = ackSince ? ackSince + c.piWaitS * 1000UL : sdSince + 30000UL;
      sdLeft = now < deadline ? (deadline - now) / 1000 : 0;
      if (!piPowered || now >= deadline) {
        sdPhase = 2;
        logEvent("power", ack ? "Pi confirmed, outputs off" : "outputs off without Pi confirmation");
        systemSaveNow();
        logFlush();
        outputsOff();
        { Guard lk; g.sys.auxState = 0; g.sys.precharge = false; }
        vTaskDelay(pdMS_TO_TICKS(200));
        if (!powerOff(c.j10Mode)) play({{2700, 1}, {0, 1}, {2700, 1}});   // 1-0-2 switch: two beeps = safe
      }
    }

    {
      Guard lk;
      g.sys.shutdownLeftS = sdPhase == 1 ? (uint16_t)min<uint32_t>(sdLeft, 0xFFFE) : sdPhase == 2 ? 0 : 0xFFFF;
    }
    if (sy.beepReq) {                    // asked by the Pi (MSG_ACTION beep)
      { Guard lk; g.sys.beepReq = false; }
      play({{2700, 2}, {0, 1}, {2700, 2}});
    }

    // ---- aux outputs
    uint16_t wanted = sy.auxWanted & 0x3F;
    if (d.rcLight) wanted |= 1 << AUX_LIGHT;
    if (faults & F_BAT_CUTOFF) wanted &= ~(c.auxLowOff & ~AUX_PROTECTED);
    bool motors = (d.armed || d.testActive || (d.lastArmedMs && now - d.lastArmedMs < c.motorsOffS * 1000UL) || (wanted & 1)) &&
                  !(faults & F_ESTOP) && sdPhase == 0;
    if (sdPhase == 2) motors = false;
    // Motor power-up: precharge relay first (resistor charges the controllers'
    // capacitors, so the contactor and the battery's BMS see no inrush spike),
    // then the contactor, then precharge off.
    if (!motors) {
      motorPhase = M_OFF;
    } else if (motorPhase == M_OFF) {
      motorPhase = M_PRECHARGE;
      prechargeSince = now;
    } else if (motorPhase == M_PRECHARGE && now - prechargeSince >= PRECHARGE_MS) {
      motorPhase = M_ON;
      motorsOnSince = now;
    }
    bool contactor = motorPhase == M_ON;
    bool precharge = motorPhase == M_PRECHARGE ||
                     (motorPhase == M_ON && now - motorsOnSince < PRECHARGE_OVERLAP_MS);
    uint16_t aux = (wanted & ~1) | (contactor ? 1 : 0);
    if (sdPhase == 2) aux = 0;

    // ---- LEDs
    const uint32_t RED_SOLID = F_ESTOP | F_TILT | F_BAT_CUTOFF | F_TEMP_CUTOFF | (0xFu << 10) | F_ETH_DOWN;
    const uint32_t RED_BLINK = F_BAT_WARN | F_TEMP_WARN | F_TEMP_LIMIT | F_CUR_LIMIT | F_BAT_COLD | (0x3u << 14) | F_BUMPER |
                               F_IMU_MISSING | F_INA_MISSING | F_ADS_MISSING;
    bool blink = (tick / 5) % 2;
    bool red = (faults & RED_SOLID) || ((faults & RED_BLINK) && blink);
    bool green = d.armed ? blink : !(faults & RED_SOLID);
    if (mcpOk && sdPhase != 2) {
      mcp.writeB((aux & 0x3F) | (green << PANEL_LED_GREEN_BIT) | (red << PANEL_LED_RED_BIT));
      mcp.writeA((precharge ? (1 << PANEL_PRECHARGE_BIT) : 0) | (buzzerOn ? (1 << PANEL_BUZZER_BIT) : 0));
    } else if (mcpOk && sdPhase == 2) {
      mcp.writeB(1 << PANEL_LED_GREEN_BIT);   // all outputs off, steady green = safe to switch off
      mcp.writeA(buzzerOn ? (1 << PANEL_BUZZER_BIT) : 0);
    }

    // ---- energy and state of charge
    float soc = -1;
    uint32_t sysFaults = 0;
    if (sn.vbatValid && sn.vbat > 5.0f) {
      float cell = sn.vbat / c.cells;
      usedMah += sn.current * dt / 3.6f;
      usedWh += sn.power * dt / 3600.0f;
      if (sn.inaOk) {
        if (socBase < 0 && now > 3000 && fabsf(sn.current) < 1.0f) {
          socBase = socFromCell(cell, c.chem);
          mahAtBase = usedMah;
        }
        if (socBase >= 0) soc = constrain(socBase - (usedMah - mahAtBase) / c.capacity * 100.0f, 0.0f, 100.0f);
      } else {
        soc = socFromCell(cell, c.chem);   // rough, from voltage only
      }
      if (soc >= 0 && soc < 20) sysFaults |= F_BAT_WARN;
    }
    if (j10Driven) sysFaults |= F_J10_MISMATCH;
    if ((faults | sysFaults) & F_BAT_WARN && now - lastBatBeep > 30000) {
      lastBatBeep = now;
      play({{3000, 1}, {0, 1}, {3000, 1}, {0, 1}, {3000, 1}});
    }

    // ---- beeps on arming and e-stop
    if (d.armed && !prevArmed) play({{2700, 1}});
    if (!d.armed && prevArmed) play({{2000, 1}, {0, 1}, {2000, 1}});
    if ((faults & F_ESTOP) && !(prevFaults & F_ESTOP)) play({{1500, 6}});
    prevArmed = d.armed;
    tuneStep();

    // ---- counters and fault log
    double odoAdd = 0;
    if (ticksInit) {
      int64_t sum = 0;
      for (int w = 0; w < 4; w++) sum += llabs((int64_t)d.ticks[w] - prevTicks[w]);
      odoAdd = (double)sum / 4.0 / c.ppr * PI * c.wheelDiam / 1000.0;
    }
    for (int w = 0; w < 4; w++) prevTicks[w] = d.ticks[w];
    ticksInit = true;
    if (d.driving) drivingMs += 100;
    uint32_t newFaults = (faults | sysFaults) & ~prevFaults & F_LOGGED;
    {
      Guard lk;
      g.sys.auxState = aux;
      g.sys.precharge = precharge;
      g.sys.motorsOnSince = motorsOnSince;
      g.sys.soc = soc;
      g.sys.usedMah = usedMah;
      g.sys.usedWh = usedWh;
      g.sys.faults = (g.sys.faults & (F_ETH_DOWN | F_SHUTDOWN | F_LOG_CARD)) | sysFaults;
      Stats &s = g.stats;
      if (tick % 10 == 0) s.poweredS++;
      if (drivingMs >= 1000) { s.drivingS++; drivingMs -= 1000; }
      s.odoM += odoAdd;
      if (sn.power > 0) s.energyWh += sn.power * dt / 3600.0f;
      if ((faults & F_ESTOP) && !(prevFaults & F_ESTOP)) s.estops++;
      for (int b = 0; b < 32; b++)
        if (newFaults & (1u << b)) { logFault(b, s.poweredS); logDirty = true; }
      st = s;
    }
    prevFaults = faults | sysFaults;
    if (now - lastSave >= STATS_SAVE_S * 1000UL || (logDirty && now - lastLogSave > 10000)) {
      systemSaveNow();
      lastSave = now;
      lastLogSave = now;
      logDirty = false;
    }

    // ---- display, 5 Hz
    if (oledOk && tick % 2 == 0) {
      SysData s2 = sy;
      s2.auxState = aux;
      s2.precharge = precharge;
      s2.soc = soc;
      s2.usedMah = usedMah;
      s2.usedWh = usedWh;
      drawScreen(screen, sdPhase, sdLeft, c, sn, d, s2, st, faults | sysFaults, gn);
    }

    // ---- RC receiver view on the Debug tab, 5 Hz
    if (tick % 2 == 0 && dbgActive(DBG_RC)) {
      dbgLine(DBG_RC, "%s frames %lu errors %lu | CH1-7 %4u %4u %4u %4u %4u %4u %4u | CH8-14 %4u %4u %4u %4u %4u %4u %4u",
              d.rcAlive ? "LINK" : "LOST", (unsigned long)d.rcFrames, (unsigned long)d.rcErrors, d.rcCh[0], d.rcCh[1],
              d.rcCh[2], d.rcCh[3], d.rcCh[4], d.rcCh[5], d.rcCh[6], d.rcCh[7], d.rcCh[8], d.rcCh[9], d.rcCh[10], d.rcCh[11],
              d.rcCh[12], d.rcCh[13]);
    }

    // ---- serial status, 1 Hz
    if (tick % 10 == 0 && g_statusLine) {
      int tf = topFault(faults | sysFaults);
      Con.printf("%-8s %-10s src %-4s bat %5.2fV %5.1fA soc %3.0f%%  L%+.2f R%+.2f  aux 0x%02X  rc %lu/%lu  %s\n",
                    stateName(d.state), modeName(d.mode), srcName(d.src), sn.vbat, sn.current, soc,
                    d.sideOut[0], d.sideOut[1], aux, (unsigned long)d.rcFrames, (unsigned long)d.rcErrors,
                    tf >= 0 ? faultName(tf) : "no faults");
    }
  }
}
