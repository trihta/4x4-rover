// ============================================================================
//  Control task: core 1, highest priority, exactly every 10 ms.
//  The only code that writes to the motor controller pins.
// ============================================================================
#include <Arduino.h>
#include <esp_task_wdt.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "protocol.h"
#include "ibus.h"

static IBus ibus;

// ------------------------------------------------------- wheel speed pulses --
static volatile uint32_t pulseCount[4] = {0, 0, 0, 0};
static void IRAM_ATTR isr0() { pulseCount[0] = pulseCount[0] + 1; }
static void IRAM_ATTR isr1() { pulseCount[1] = pulseCount[1] + 1; }
static void IRAM_ATTR isr2() { pulseCount[2] = pulseCount[2] + 1; }
static void IRAM_ATTR isr3() { pulseCount[3] = pulseCount[3] + 1; }
static void (*const SPEED_ISR[4])() = {isr0, isr1, isr2, isr3};

// ------------------------------------------------------------- local state --
static uint32_t lastPulse[4] = {0, 0, 0, 0};
static int32_t ticks[4] = {0, 0, 0, 0};
static float pps[4] = {0, 0, 0, 0};
static float duty[4] = {0, 0, 0, 0};
static float integ[4] = {0, 0, 0, 0};
static float stallT[4] = {0, 0, 0, 0};
static bool stallLatch[4] = {false, false, false, false};

static float sideOut[2] = {0, 0};
static bool sideFwd[2] = {true, true};
static bool sideBrake[2] = {true, true};
static uint32_t sideZeroSince[2] = {0, 0};
static bool pulsesSeen = false;           // wheel pulses wired: seen at least once since power-up

static bool rcArmed = false, armSwPrev = true;
static bool piArmed = false, piEnPrev = true;
static bool webArmed = false;
static bool padArmed = false;
static uint32_t padLostMs = 0;
static bool fenceLimitPrev = false;
static uint8_t prevMode = 0xFF;
static bool batCutoff = false;
static float curScale = 1.0f;     // battery current limit, 0.25-1
static uint32_t batLowSince = 0;
static bool tiltLatched = false;
static uint32_t tiltSince = 0;
static int pwmMax = 0;

// ================================================================= helpers ==
static float approach(float cur, float tgt, float step) {
  if (cur < tgt) return (cur + step > tgt) ? tgt : cur + step;
  return (cur - step < tgt) ? tgt : cur - step;
}

static float deadband(float v) {
  if (fabsf(v) < STICK_DEADBAND) return 0;
  return (v - copysignf(STICK_DEADBAND, v)) / (1.0f - STICK_DEADBAND);
}

static void mix(float throttle, float steer, float &L, float &R) {
  L = throttle + steer;
  R = throttle - steer;
  float m = fmaxf(fabsf(L), fabsf(R));
  if (m > 1.0f) { L /= m; R /= m; }
}

// One side (two wheels) towards its target, gently.
//  - Speed changes are ramped (accel / decel per second).
//  - Reversing: slow to zero, wait the reverse pause and, when wheel pulses
//    are wired, until the wheels have actually stopped (at most
//    REV_MAX_WAIT_MS), and only then flip the direction pin. Flipping while
//    the wheels still turn is plugging: a current spike in the controller and
//    a jolt through the frame and the axle clamps.
//  - The controllers' brake shorts the motor windings, which is harsh at
//    speed. On a plain stop (stick released) it is applied only once the
//    wheels are slow (or, without wheel pulses, after the reverse pause).
//    A requested brake (failsafe, space bar, gamepad dead-man) is immediate.
static void stepSide(int s, float target, bool brakeReq, bool cut, float dt, uint32_t now,
                     const Settings &c, float spd) {
  if (cut) {
    sideOut[s] = 0;
    sideBrake[s] = true;
    sideZeroSince[s] = 0;
    return;
  }
  float out = sideOut[s];
  bool wantFwd = target > 0 ? true : (target < 0 ? false : sideFwd[s]);
  bool reversing = wantFwd != sideFwd[s];
  if (reversing) {
    out = approach(out, 0, c.decel * dt);
  } else {
    float rate = fabsf(target) > fabsf(out) ? c.accel : c.decel;
    out = approach(out, target, rate * dt);
  }
  if (out == 0) {
    if (sideZeroSince[s] == 0) sideZeroSince[s] = now ? now : 1;
  } else {
    sideZeroSince[s] = 0;
  }
  uint32_t zeroFor = sideZeroSince[s] ? now - sideZeroSince[s] : 0;
  float stopPps = fmaxf(3.0f, 0.03f * c.maxPps);
  float slowPps = fmaxf(10.0f, 0.15f * c.maxPps);
  bool slow = pulsesSeen ? spd < slowPps : zeroFor >= c.revPauseMs;
  if (reversing && out == 0) {
    bool stopped = !(c.revWaitStop && pulsesSeen) || spd < stopPps || zeroFor >= REV_MAX_WAIT_MS;
    if (zeroFor >= c.revPauseMs && stopped) {
      sideFwd[s] = wantFwd;
      sideZeroSince[s] = 0;
      reversing = false;
    }
  }
  sideOut[s] = out;
  // Hold the wheels at standstill so the rover doesn't roll on slopes.
  bool releasing = target == 0 || reversing;
  sideBrake[s] = (out == 0) && (brakeReq || (releasing && (!c.softBrake || slow)));
}

// ================================================================== init ==
void controlInit() {
  const Settings &c = g.cfg;
  for (int s = 0; s < 2; s++) {
    pinMode(PIN_DIR[s], OUTPUT);
    pinMode(PIN_BRAKE[s], OUTPUT);
    digitalWrite(PIN_BRAKE[s], c.brakeOnHigh ? HIGH : LOW);   // brakes on
  }
  pwmMax = (1 << PWM_BITS) - 1;
  for (int w = 0; w < 4; w++) {
    ledcAttach(PIN_PWM[w], PWM_FREQ_HZ, PWM_BITS);
    ledcWrite(PIN_PWM[w], 0);   // PWM low = stop (inverted PWM removed: unsafe during a reset)
    pinMode(PIN_SPEED[w], INPUT);
    attachInterrupt(digitalPinToInterrupt(PIN_SPEED[w]), SPEED_ISR[w], RISING);
  }
  pinMode(PIN_ESTOP, INPUT_PULLUP);
  ibus.begin(Serial1, PIN_IBUS_RX);
}

// ================================================================== task ==
void controlTask(void *) {
  esp_task_wdt_config_t wcfg = {};
  wcfg.timeout_ms = 1000;
  wcfg.idle_core_mask = 0;
  wcfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&wcfg) != ESP_OK) esp_task_wdt_init(&wcfg);
  esp_task_wdt_add(nullptr);

  TickType_t last = xTaskGetTickCount();
  uint32_t prevMs = millis();

  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000 / CONTROL_HZ));
    esp_task_wdt_reset();
    uint32_t now = millis();
    float dt = (now - prevMs) / 1000.0f;
    prevMs = now;
    if (dt <= 0) dt = 0.01f;
    if (dt > 0.1f) dt = 0.1f;

    ibus.update();

    // ---- snapshot of everything we need, one short lock
    Settings c;
    SensorData sn;
    PiInput pi;
    WebInput web;
    PadInput pad;
    GnssData gn;
    uint8_t webEvt, padEvt, webMode;
    bool shutdown, ota;
    uint16_t auxState;
    uint32_t motorsOnSince;
    {
      Guard lk;
      c = g.cfg;
      sn = g.sens;
      pi = g.pi;
      web = g.web;
      webEvt = g.web.armEvent;
      g.web.armEvent = 0;
      pad = g.pad;
      padEvt = g.pad.armEvent;
      g.pad.armEvent = 0;
      gn = g.gnss;
      shutdown = g.sys.shutdownActive;
      ota = g.sys.otaActive;
      auxState = g.sys.auxState;
      motorsOnSince = g.sys.motorsOnSince;
      webMode = g.sys.webMode;
    }

    // ---- wheel speed
    for (int w = 0; w < 4; w++) {
      uint32_t cnt = pulseCount[w];
      uint32_t d = cnt - lastPulse[w];
      lastPulse[w] = cnt;
      if (d) pulsesSeen = true;
      int sign = sideFwd[w < 2 ? 0 : 1] ? 1 : -1;
      ticks[w] += sign * (int32_t)d;
      pps[w] = pps[w] * 0.8f + (sign * (float)d / dt) * 0.2f;
    }

    uint32_t faults = 0;

    // ---- links and arm latches
    bool rcAlive = ibus.alive(RC_TIMEOUT_MS);
    bool armSw = rcAlive && ibus.on(RC_CH_ARM);
    if (rcAlive) {
      if (armSw && !armSwPrev) rcArmed = true;
      if (!armSw) rcArmed = false;
      armSwPrev = armSw;
    } else {
      rcArmed = false;
    }
    bool piAlive = pi.valid && (now - pi.ms) < PI_TIMEOUT_MS;
    bool piEn = piAlive && (pi.flags & CMD_ENABLE);
    if (piEn && !piEnPrev) piArmed = true;
    if (!piEn) piArmed = false;
    piEnPrev = piEn;
    bool webAlive = web.valid && (now - web.ms) < WEB_TIMEOUT_MS;
    // Gamepad: the Bluetooth link itself is the heartbeat. A lost pad is
    // reported as disconnected within the 400 ms supervision timeout.
    bool padAlive = c.padEnabled && pad.connected;
    if (webEvt == 1 && !padArmed) webArmed = true;    // standalone: first one to arm keeps it
    if (webEvt == 2) webArmed = false;
    if (padEvt == 1 && !webArmed && padAlive) padArmed = true;
    if (padEvt == 2) padArmed = false;
    if (padArmed && !padAlive) { padArmed = false; padLostMs = now; }
    if (padLostMs && now - padLostMs < 3000) faults |= F_PAD_LOST;
    if (!rcAlive) faults |= F_RC_LOST;
    if (!piAlive) faults |= F_PI_LOST;

    // ---- mode; changing it disarms everything
    uint8_t mode = sn.panelOk ? sn.panelMode : webMode;
    if (mode != prevMode) {
      rcArmed = piArmed = webArmed = padArmed = false;
      piEnPrev = true;
      prevMode = mode;
    }

    // ---- protections
    bool estop = digitalRead(PIN_ESTOP) == HIGH;

    bool batPresent = sn.vbatValid && sn.vbat >= 5.0f;
    if (!batPresent) {
      faults |= F_NO_BATTERY;
      batCutoff = false;
      batLowSince = 0;
    } else {
      float cell = sn.vbat / c.cells;
      if (cell < c.cellWarn) faults |= F_BAT_WARN;
      if (!batCutoff) {
        if (cell < c.cellCutoff) {
          if (batLowSince == 0) batLowSince = now;
          if (now - batLowSince > 2000) batCutoff = true;
        } else {
          batLowSince = 0;
        }
      } else if (cell > c.cellResume) {
        batCutoff = false;
        batLowSince = 0;
      }
    }
    if (batCutoff) faults |= F_BAT_CUTOFF;

    float powerScale = 1.0f;
    bool tempStop = false;

    // Battery current limit: if the pack current goes over the setting, all
    // four wheels are scaled back together, so the pack's BMS never trips
    // (a trip would also switch off the ESP32 and the Pi). Fast down, slow up.
    if (c.maxAmps > 0 && sn.inaOk) {
      float err = (c.maxAmps - sn.current) / c.maxAmps;
      curScale = constrain(curScale + (err < 0 ? 5.0f : 1.0f) * err * dt, 0.25f, 1.0f);
    } else {
      curScale = 1.0f;
    }
    if (curScale < 0.98f) faults |= F_CUR_LIMIT;
    float ctrlT = -100;
    for (int i = 0; i < 2; i++)
      if (sn.tempOk[i]) ctrlT = fmaxf(ctrlT, sn.temp[i]);
    if (ctrlT > c.tempWarn) faults |= F_TEMP_WARN;
    if (ctrlT > c.tempLimit) { faults |= F_TEMP_LIMIT; powerScale = 0.5f; }
    if (ctrlT > c.tempCutoff) { faults |= F_TEMP_CUTOFF; tempStop = true; }
    if (sn.tempOk[2]) {
      if (sn.temp[2] < 0) faults |= F_BAT_COLD;
      if (sn.temp[2] > c.batTempMax) { faults |= F_TEMP_CUTOFF; tempStop = true; }
    }

    bool tilted = sn.imuOk && (fabsf(sn.roll) > c.tiltLimit || fabsf(sn.pitch) > c.tiltLimit);
    if (tilted) {
      if (tiltSince == 0) tiltSince = now;
      if (now - tiltSince >= TILT_DELAY_MS) tiltLatched = true;
    } else {
      tiltSince = 0;
      if (tiltLatched && fabsf(sn.roll) < c.tiltLimit - 5 && fabsf(sn.pitch) < c.tiltLimit - 5)
        tiltLatched = false;
    }
    if (tiltLatched) faults |= F_TILT;

    // ---- decide who drives
    float L = 0, R = 0;
    bool brake = false, cut = false;
    uint8_t state = ST_DISARMED, src = SRC_NONE;
    float inX = 0, inY = 0;
    bool inValid = false;
    auto input = [&](float y, float x) { inY = y; inX = x; inValid = true; };

    // ---- geofence (GNSS): outside, or no fix when that is set to stop
    bool fenceActive = c.fenceAction != 0 && gn.fenceSet;
    bool fixOk = gn.active && gn.fix > 0 && (now - gn.ms) < 3000;
    bool fenceOutside = fenceActive && fixOk && gn.outside;
    bool fenceNoFix = fenceActive && !fixOk && c.fixLostStop;
    if (c.j10Mode == 2 && !fixOk) faults |= F_GNSS_NOFIX;
    if (fenceOutside) faults |= F_GEOFENCE;
    bool fenceLimit = fenceOutside || fenceNoFix;
    // "Stop" disarms once on the way out; after re-arming the rover may drive
    // at the fence speed limit, so it can be brought back inside.
    bool fenceStop = fenceLimit && !fenceLimitPrev && (c.fenceAction == 2 || fenceNoFix);
    fenceLimitPrev = fenceLimit;

    if (shutdown || ota || estop || tiltLatched || batCutoff || tempStop || fenceStop)
      rcArmed = piArmed = webArmed = padArmed = false;

    if (estop) {
      faults |= F_ESTOP;
      state = ST_ESTOP;
      cut = true;
    } else if (ota) {
      cut = true;
    } else if (shutdown) {
      state = ST_SHUTDOWN;
      brake = true;
    } else if (tiltLatched) {
      state = ST_TILT;
      cut = true;
    } else if (batCutoff) {
      state = ST_LOWBAT;
      brake = true;
    } else if (tempStop) {
      state = ST_FAILSAFE;
      brake = true;
    } else if (rcAlive && rcArmed && ibus.on(RC_CH_OVERRIDE)) {
      state = ST_RC;                                     // RC override, any mode
      src = SRC_RC;
      input(deadband(ibus.axis(RC_CH_THROTTLE)), deadband(ibus.axis(RC_CH_STEER)));
      mix(inY, inX * c.steerGain, L, R);
    } else if (mode == MODE_RC) {
      if (!rcAlive) {
        state = ST_FAILSAFE;
        brake = true;
      } else if (!rcArmed) {
        cut = true;
        if (armSw) faults |= F_NEED_REARM;
      } else {
        state = ST_RC;
        src = SRC_RC;
        input(deadband(ibus.axis(RC_CH_THROTTLE)), deadband(ibus.axis(RC_CH_STEER)));
        mix(inY, inX * c.steerGain, L, R);
      }
    } else if (mode == MODE_PI) {
      if (rcAlive && !armSw) {                           // RC arm switch = dead-man
        cut = true;
        piArmed = false;
      } else if (!rcAlive && c.requireRc) {
        state = ST_FAILSAFE;
        brake = true;
        piArmed = false;
      } else if (!piAlive) {
        state = ST_FAILSAFE;
        brake = true;
      } else if (!piArmed) {
        cut = true;
        if (piEn) faults |= F_NEED_REARM;
      } else {
        state = ST_PI;
        src = SRC_PI;
        L = constrain(pi.left, -1000, 1000) / 1000.0f;
        R = constrain(pi.right, -1000, 1000) / 1000.0f;
      }
    } else {                                             // standalone: web joystick or gamepad
      if (rcAlive && !armSw) {
        cut = true;
        webArmed = padArmed = false;
      } else if (webArmed) {
        if (!webAlive) {
          state = ST_FAILSAFE;
          brake = true;
          webArmed = false;
          faults |= F_WEB_LOST;
        } else {
          state = ST_WEB;
          src = SRC_WEB;
          if (web.brake) brake = true;                   // space bar / brake button held
          else {
            input(constrain(web.y, -1.0f, 1.0f), constrain(web.x, -1.0f, 1.0f));
            mix(inY, inX * c.steerGain, L, R);
          }
        }
      } else if (padArmed) {
        state = ST_PAD;
        src = SRC_PAD;
        if (!(pad.buttons & PAD_LB)) {                   // dead-man button released: brake
          brake = true;
        } else {
          float lim = pad.slow ? c.padSlow : c.padNormal + constrain(pad.rt, 0.0f, 1.0f) * (1.0f - c.padNormal);
          input(deadband(constrain(pad.ly, -1.0f, 1.0f)), deadband(constrain(pad.rx, -1.0f, 1.0f)));
          mix(inY, inX * c.steerGain, L, R);
          L *= lim;
          R *= lim;
        }
      } else {
        cut = true;
      }
    }
    bool armed = src != SRC_NONE;

    // ---- shaping
    if (fenceLimit) {
      float m = fmaxf(fabsf(L), fabsf(R));
      if (m > c.fenceSlow) { L *= c.fenceSlow / m; R *= c.fenceSlow / m; }
    }
    if (sn.bumperFront) { faults |= F_BUMPER; if (L > 0) L = 0; if (R > 0) R = 0; }
    if (sn.bumperRear)  { faults |= F_BUMPER; if (L < 0) L = 0; if (R < 0) R = 0; }
    if (L * R < 0) {                                     // turning in place
      float m = fmaxf(fabsf(L), fabsf(R));
      if (m > c.turnCap) { L *= c.turnCap / m; R *= c.turnCap / m; }
    }
    bool motorsReady = (auxState & (1 << AUX_MOTORS)) && (now - motorsOnSince >= CONTACTOR_SETTLE_MS);
    if (!motorsReady) L = R = 0;

    // ---- stall latches hold a side until its command returns to zero
    float target[2] = {L, R};
    bool sideStall[2] = {false, false};
    for (int s = 0; s < 2; s++) {
      if (fabsf(target[s]) < 0.05f) { stallLatch[2 * s] = stallLatch[2 * s + 1] = false; }
      sideStall[s] = stallLatch[2 * s] || stallLatch[2 * s + 1];
      float spd = fmaxf(fabsf(pps[2 * s]), fabsf(pps[2 * s + 1]));
      stepSide(s, sideStall[s] ? 0 : target[s], brake || sideStall[s], cut, dt, now, c, spd);
    }

    // ---- slip detection
    bool slip[2] = {false, false};
    for (int s = 0; s < 2; s++) {
      float a = fabsf(pps[2 * s]), b = fabsf(pps[2 * s + 1]);
      float hi = fmaxf(a, b), lo = fminf(a, b);
      slip[s] = fabsf(sideOut[s]) > 0.05f && hi > 30 && hi > 1.5f * lo;
      if (slip[s]) faults |= F_SLIP_L << s;
    }

    // ---- per-wheel duty
    // 36 V motors on a 48 V pack: cap the average voltage at the motor rating.
    float voltCap = 1.0f;
    if (c.motorVolts > 0 && sn.vbatValid && sn.vbat > c.motorVolts) voltCap = c.motorVolts / sn.vbat;
    float maxDuty = fminf(c.maxDuty, voltCap) * powerScale * curScale;
    for (int w = 0; w < 4; w++) {
      int s = w < 2 ? 0 : 1;
      float mag = fabsf(sideOut[s]);
      float d;
      if (sideBrake[s] || mag == 0) {
        d = 0;
        integ[w] = 0;
      } else if (!c.speedCtl) {
        d = mag * c.trim[w] * maxDuty;
      } else {
        float tgt = mag * c.trim[w] * c.maxPps;
        int partner = w ^ 1;
        float own = fabsf(pps[w]), other = fabsf(pps[partner]);
        if (slip[s] && own > other) tgt = fminf(tgt, 1.2f * other + 20);
        float e = (tgt - own) / c.maxPps;
        integ[w] = constrain(integ[w] + c.ki * e * dt, -0.3f, 0.3f);
        d = constrain(tgt / c.maxPps * maxDuty + c.kp * e + integ[w], 0.0f, maxDuty);
      }
      duty[w] = d;

      if (c.stallCheck && d > 0.25f && fabsf(pps[w]) < 5) {
        stallT[w] += dt;
        if (stallT[w] > c.stallS) stallLatch[w] = true;
      } else {
        stallT[w] = 0;
      }
      if (stallLatch[w]) faults |= F_STALL_FL << w;
    }

    // ---- outputs
    for (int s = 0; s < 2; s++) {
      bool inv = s == 0 ? c.invertLeft : c.invertRight;
      bool motorFwd = sideFwd[s] != inv;
      digitalWrite(PIN_DIR[s], (motorFwd == c.dirFwdHigh) ? HIGH : LOW);
      digitalWrite(PIN_BRAKE[s], (sideBrake[s] == c.brakeOnHigh) ? HIGH : LOW);
    }
    bool driving = false;
    for (int w = 0; w < 4; w++) {
      uint32_t v = (uint32_t)lroundf(duty[w] * pwmMax);
      ledcWrite(PIN_PWM[w], v);
      if (duty[w] > 0) driving = true;
    }

    // ---- publish
    {
      Guard lk;
      DriveData &d = g.drv;
      d.state = state;
      d.mode = mode;
      d.src = src;
      d.armed = armed;
      if (armed) d.lastArmedMs = now;
      for (int s = 0; s < 2; s++) {
        d.sideOut[s] = sideOut[s];
        d.sideBrake[s] = sideBrake[s];
      }
      for (int w = 0; w < 4; w++) {
        d.duty[w] = duty[w];
        d.pps[w] = pps[w];
        d.ticks[w] = ticks[w];
      }
      d.driving = driving;
      d.rcLight = rcAlive && ibus.on(RC_CH_LIGHT);
      d.rcAlive = rcAlive;
      d.rcFrames = ibus.frames;
      d.rcErrors = ibus.errors;
      for (int i = 0; i < 14; i++) d.rcCh[i] = ibus.ch[i];
      d.inValid = inValid;
      d.inX = inX;
      d.inY = inY;
      d.target[0] = target[0];
      d.target[1] = target[1];
      d.brakeReq = brake;
      d.cut = cut;
      d.faults = faults;
    }
  }
}
