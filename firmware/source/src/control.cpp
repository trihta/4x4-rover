// ============================================================================
//  Control task: core 1, highest priority, exactly every 10 ms.
//  The only code that writes to the motor controller pins.
// ============================================================================
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include "config.h"
#include "state.h"
#include "drive_logic.h"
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

static SideState side[2];                 // ramp, direction and brake per side (drive_logic.cpp)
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
static float brakeLvl[2] = {1, 1};   // 0..1, how much of the controller brake is applied
// odometry (wheel distance + gyro yaw)
static double odomX = 0, odomY = 0;
static float odomDist = 0;
static double yawOff = 0, prevYaw = 0;   // double: the gyro integral keeps growing while the rover turns
static bool yawInit = false;
static uint16_t odomResets = 0;
// output test state
static float otDuty[4] = {0, 0, 0, 0};
static bool otRev[2] = {false, false};
static uint32_t otRestSince[2] = {0, 0};
static float otStallT[4] = {0, 0, 0, 0};
static bool otStallLatch[4] = {false, false, false, false};
static bool otWasOn = false;

// ================================================================= helpers ==
static float wrapPi(float a) {
  while (a > (float)M_PI) a -= 2 * (float)M_PI;
  while (a < -(float)M_PI) a += 2 * (float)M_PI;
  return a;
}

// metres per speed pulse and top speed (normalized 1.0) in m/s
static float metresPerTick(const Settings &c) { return (float)M_PI * c.wheelDiam / 1000.0f / c.ppr; }
static float topSpeed(const Settings &c) { return c.maxPps * metresPerTick(c); }

static float deadband(float v) {
  if (fabsf(v) < STICK_DEADBAND) return 0;
  return (v - copysignf(STICK_DEADBAND, v)) / (1.0f - STICK_DEADBAND);
}



// ================================================================== init ==
void controlInit() {
  const Settings &c = g.cfg;
  for (int s = 0; s < 2; s++) {
    pinMode(PIN_DIR[s], OUTPUT);
    // brake pins: PWM, so the brake can fade in (0 = off, full = on)
    ledcAttach(PIN_BRAKE[s], BRAKE_PWM_HZ, BRAKE_PWM_BITS);
    ledcWrite(PIN_BRAKE[s], c.brakeOnHigh ? (1 << BRAKE_PWM_BITS) - 1 : 0);   // brakes on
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
  // loop timing
  const uint32_t NOMINAL_US = 1000000 / CONTROL_HZ;
  int64_t prevStartUs = 0;
  uint32_t winStartMs = millis(), winPeriodMax = 0, winWorkMax = 0, pubPeriodMax = 0, pubWorkMax = 0;
  uint32_t bootPeriodMax = 0, bootWorkMax = 0, late = 0, lastWork = 0;

  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000 / CONTROL_HZ));
    esp_task_wdt_reset();
    int64_t startUs = esp_timer_get_time();
    uint32_t period = prevStartUs ? (uint32_t)(startUs - prevStartUs) : NOMINAL_US;
    prevStartUs = startUs;
    if (period > NOMINAL_US * 3 / 2) late++;
    if (period > winPeriodMax) winPeriodMax = period;
    if (period > bootPeriodMax) bootPeriodMax = period;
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
    OutTest ot;
    uint8_t webEvt, padEvt, webMode;
    bool odomReset;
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
      ot = g.otest;
      shutdown = g.sys.shutdownActive;
      ota = g.sys.otaActive;
      auxState = g.sys.auxState;
      motorsOnSince = g.sys.motorsOnSince;
      webMode = g.sys.webMode;
      odomReset = g.sys.odomResetReq;
      g.sys.odomResetReq = false;
    }

    // ---- wheel speed
    float mpt = metresPerTick(c);
    float dsW[4];
    for (int w = 0; w < 4; w++) {
      uint32_t cnt = pulseCount[w];
      uint32_t d = cnt - lastPulse[w];
      lastPulse[w] = cnt;
      if (d) pulsesSeen = true;
      int sign = side[w < 2 ? 0 : 1].fwd ? 1 : -1;
      ticks[w] += sign * (int32_t)d;
      pps[w] = pps[w] * 0.8f + (sign * (float)d / dt) * 0.2f;
      dsW[w] = sign * (float)d * mpt;
    }

    // ---- odometry: mean distance of the two sides, heading from the gyro
    // (skid steering slips in turns, so the wheels can't give the heading).
    // Without an IMU the heading stays where it was.
    {
      double yawNow = sn.gyroInt[2];
      if (!yawInit || odomReset) {
        if (odomReset) { odomX = odomY = 0; odomResets++; }
        yawOff = yawNow;
        prevYaw = yawNow;
        yawInit = true;
      }
      if (!sn.imuOk) yawNow = prevYaw;
      float ds = ((dsW[0] + dsW[1]) * 0.5f + (dsW[2] + dsW[3]) * 0.5f) * 0.5f;
      double mid = 0.5 * (prevYaw + yawNow) - yawOff;
      odomX += ds * cos(mid);
      odomY += ds * sin(mid);
      odomDist += fabsf(ds);
      prevYaw = yawNow;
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
    // The Pi arms with its enable flag going 0 -> 1. While its commands are
    // missing the last flag is kept, so after a link loss an enable that is
    // still 1 does not re-arm: the Pi has to send 0, then 1 again.
    bool piEn = piAlive && (pi.flags & CMD_ENABLE);
    if (piAlive) {
      if (piEn && !piEnPrev) piArmed = true;
      piEnPrev = piEn;
    }
    if (!piEn) piArmed = false;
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
    // Output test from the web page: nobody may arm while it runs.
    bool testOn = ot.active && (int32_t)(now - ot.ms) < 1000;
    if (testOn) rcArmed = piArmed = webArmed = padArmed = false;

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

    // ---- why the Pi can't drive now (for the Pi link; independent of the mode)
    uint32_t inhibit = 0, limits = 0;
    {
      bool fenceHold = (c.fenceAction != 0 && gn.fenceSet) &&
                       ((c.fenceAction == 2 && gn.outside && gn.active && gn.fix > 0 && (now - gn.ms) < 3000) ||
                        (c.fixLostStop && !(gn.active && gn.fix > 0 && (now - gn.ms) < 3000)));
      if (mode != MODE_PI) inhibit |= INH_NOT_PI_MODE;
      if (rcAlive && rcArmed && ibus.on(RC_CH_OVERRIDE)) inhibit |= INH_RC_OVERRIDE;
      if (rcAlive && !armSw) inhibit |= INH_RC_DEADMAN;
      if (!rcAlive && c.requireRc) inhibit |= INH_RC_REQUIRED;
      if (!piAlive) inhibit |= INH_LINK;
      else if (!(pi.flags & CMD_ENABLE)) inhibit |= INH_NOT_ENABLED;
      if (estop) inhibit |= INH_ESTOP;
      if (tiltLatched) inhibit |= INH_TILT;
      if (batCutoff) inhibit |= INH_BATTERY;
      if (tempStop) inhibit |= INH_TEMP;
      if (shutdown) inhibit |= INH_SHUTDOWN;
      if (ota) inhibit |= INH_UPDATE;
      if (fenceHold && !piArmed) inhibit |= INH_FENCE;
      if (testOn) inhibit |= INH_OUTPUT_TEST;
      if (!batPresent) inhibit |= INH_NO_BATTERY;
    }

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
      driveMix(inY, inX * c.steerGain, L, R);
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
        driveMix(inY, inX * c.steerGain, L, R);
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
        float l = pi.left, r = pi.right;
        if (pi.mode == DRIVE_VELOCITY) {
          float vmax = topSpeed(c);
          l /= vmax;
          r /= vmax;
        }
        // more than top speed: both sides scaled down together (the curve stays the same)
        float m = fmaxf(fabsf(l), fabsf(r));
        if (m > 1.0f) { l /= m; r /= m; limits |= LIM_SPEED_SAT; }
        L = l;
        R = r;
        if (pi.flags & CMD_BRAKE) { L = R = 0; brake = true; }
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
            driveMix(inY, inX * c.steerGain, L, R);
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
          driveMix(inY, inX * c.steerGain, L, R);
          L *= lim;
          R *= lim;
        }
      } else {
        cut = true;
      }
    }
    bool armed = src != SRC_NONE;
    if (piEn && !piArmed) inhibit |= INH_NEED_REARM;

    // ---- shaping
    if (fenceLimit) {
      float m = fmaxf(fabsf(L), fabsf(R));
      if (m > c.fenceSlow) { L *= c.fenceSlow / m; R *= c.fenceSlow / m; limits |= LIM_FENCE_SLOW; }
    }
    if (sn.bumperFront) { faults |= F_BUMPER; limits |= LIM_BUMPER_FRONT; if (L > 0) L = 0; if (R > 0) R = 0; }
    if (sn.bumperRear)  { faults |= F_BUMPER; limits |= LIM_BUMPER_REAR; if (L < 0) L = 0; if (R < 0) R = 0; }
    if (L * R < 0) {                                     // turning in place
      float m = fmaxf(fabsf(L), fabsf(R));
      if (m > c.turnCap) { L *= c.turnCap / m; R *= c.turnCap / m; limits |= LIM_TURN_CAP; }
    }
    bool motorsReady = (auxState & (1 << AUX_MOTORS)) && (now - motorsOnSince >= CONTACTOR_SETTLE_MS);
    if (!motorsReady) {
      L = R = 0;
      if (src == SRC_PI) inhibit |= INH_MOTOR_POWER;
    }

    // ---- stall latches hold a side until its command returns to zero
    float target[2] = {L, R};
    SideParams sideParams;
    sideParams.accel = c.accel;
    sideParams.decel = c.decel;
    sideParams.maxPps = c.maxPps;
    sideParams.revPauseMs = c.revPauseMs;
    sideParams.revWaitStop = c.revWaitStop;
    sideParams.softBrake = c.softBrake;
    sideParams.revMaxWaitMs = REV_MAX_WAIT_MS;
    bool sideStall[2] = {false, false};
    for (int s = 0; s < 2; s++) {
      if (fabsf(target[s]) < 0.05f) { stallLatch[2 * s] = stallLatch[2 * s + 1] = false; }
      sideStall[s] = stallLatch[2 * s] || stallLatch[2 * s + 1];
      float spd = fmaxf(fabsf(pps[2 * s]), fabsf(pps[2 * s + 1]));
      sideStep(side[s], sideStall[s] ? 0 : target[s], brake || sideStall[s], cut, dt, now, sideParams, spd, pulsesSeen);
      // the brake fades in (no jolt, less current in the windings); off at once
      if (!side[s].brake) brakeLvl[s] = 0;
      else if (c.brakeRampS <= 0) brakeLvl[s] = 1;
      else brakeLvl[s] = fminf(1.0f, brakeLvl[s] + dt / c.brakeRampS);
    }

    // ---- slip detection
    bool slip[2] = {false, false};
    for (int s = 0; s < 2; s++) {
      float a = fabsf(pps[2 * s]), b = fabsf(pps[2 * s + 1]);
      float hi = fmaxf(a, b), lo = fminf(a, b);
      slip[s] = fabsf(side[s].out) > 0.05f && hi > 30 && hi > 1.5f * lo;
      if (slip[s]) faults |= F_SLIP_L << s;
    }

    if (curScale < 0.98f) limits |= LIM_CURRENT;
    if (powerScale < 1.0f) limits |= LIM_TEMP_HALF;
    uint8_t sideFlags[2];
    for (int s = 0; s < 2; s++) {
      if (sideStall[s]) limits |= LIM_STALL_L << s;
      if (slip[s]) limits |= LIM_SLIP_L << s;
      bool rev = (target[s] > 0 && !side[s].fwd) || (target[s] < 0 && side[s].fwd);
      if (rev) limits |= LIM_REVERSE_L << s;
      sideFlags[s] = (side[s].brake ? SIDE_BRAKE : 0) | (side[s].fwd ? SIDE_FWD : 0) | (sideStall[s] ? SIDE_STALL : 0) |
                     (slip[s] ? SIDE_SLIP : 0) | (rev ? SIDE_REVERSING : 0);
    }

    // ---- per-wheel duty
    // 36 V motors on a 48 V pack: cap the average voltage at the motor rating.
    float voltCap = 1.0f;
    if (c.motorVolts > 0 && sn.vbatValid && sn.vbat > c.motorVolts) voltCap = c.motorVolts / sn.vbat;
    float maxDuty = fminf(c.maxDuty, voltCap) * powerScale * curScale;
    for (int w = 0; w < 4; w++) {
      int s = w < 2 ? 0 : 1;
      float mag = fabsf(side[s].out);
      float d;
      if (side[s].brake || mag == 0) {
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

    // ---- output test: fixed values from the web page, with interlocks.
    // Safety stops still win; a brake on holds that side's PWM at 0; a
    // direction change waits until the side is at 0 and still for 0.5 s;
    // PWM is capped at the max duty and ramped; with a battery, a wheel that
    // gets PWM but sends no speed pulses is stopped (stall).
    bool safetyStop = estop || ota || shutdown || tiltLatched || batCutoff || tempStop;
    uint16_t otHeld = 0;
    if (testOn && !otWasOn)
      for (int s = 0; s < 2; s++) otRev[s] = !side[s].fwd;   // start from the direction in force
    otWasOn = testOn;
    if (testOn) {
      if (safetyStop) otHeld |= OT_SAFETY;
      else state = ST_TEST;
      bool battery = sn.vbatValid && sn.vbat >= 5.0f;
      for (int s = 0; s < 2; s++) {
        bool br = ot.brake[s] || safetyStop;
        bool rest = otDuty[2 * s] == 0 && otDuty[2 * s + 1] == 0 && fabsf(pps[2 * s]) < 3 && fabsf(pps[2 * s + 1]) < 3;
        if (!rest) otRestSince[s] = 0;
        else if (!otRestSince[s]) otRestSince[s] = now | 1;
        bool turning = ot.rev[s] != otRev[s];
        if (turning) {
          if (rest && now - otRestSince[s] >= 500) { otRev[s] = ot.rev[s]; turning = false; }
          else otHeld |= OT_DIR_WAIT << s;
        }
        side[s].brake = br;
        side[s].fwd = !otRev[s];
        for (int k = 0; k < 2; k++) {
          int w = 2 * s + k;
          float ask = constrain(ot.pwm[w], 0.0f, 1.0f);
          if (ask == 0) otStallLatch[w] = false;              // set to 0 to clear a stall stop
          float tgt = ask * maxDuty;
          if (br && ask > 0) otHeld |= OT_PWM_BRAKE << w;
          if (battery && otDuty[w] > 0.15f && fabsf(pps[w]) < 3) otStallT[w] += dt;
          else otStallT[w] = 0;
          if (otStallT[w] > fmaxf(c.stallS, 1.0f)) otStallLatch[w] = true;
          if (otStallLatch[w]) { tgt = 0; otHeld |= OT_STALL << w; }
          if (turning) tgt = 0;
          if (!motorsReady) { tgt = 0; if (ask > 0) otHeld |= OT_POWER; }   // motor power not on yet
          float up = 0.5f * dt, down = 2.0f * dt;             // 0 to full in 2 s, back in 0.5 s
          otDuty[w] = tgt > otDuty[w] ? fminf(tgt, otDuty[w] + up) : fmaxf(tgt, otDuty[w] - down);
          if (br || safetyStop) otDuty[w] = 0;                 // never PWM against a brake
          else if (tgt == 0 && otDuty[w] < 0.002f) otDuty[w] = 0;
          duty[w] = otDuty[w];
        }
      }
    } else {
      for (int w = 0; w < 4; w++) { otDuty[w] = 0; otStallT[w] = 0; otStallLatch[w] = false; }
      for (int s = 0; s < 2; s++) { otRev[s] = false; otRestSince[s] = 0; }
    }

    // ---- outputs
    for (int s = 0; s < 2; s++) {
      bool inv = s == 0 ? c.invertLeft : c.invertRight;
      bool motorFwd = side[s].fwd != inv;
      digitalWrite(PIN_DIR[s], (motorFwd == c.dirFwdHigh) ? HIGH : LOW);
      // brake level as PWM; the output test sets it fully on or off
      float lvl = testOn ? (side[s].brake ? 1.0f : 0.0f) : brakeLvl[s];
      const int bmax = (1 << BRAKE_PWM_BITS) - 1;
      int v = lroundf(lvl * bmax);
      ledcWrite(PIN_BRAKE[s], c.brakeOnHigh ? v : bmax - v);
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
      d.testActive = testOn;
      OutTest &o = g.otest;
      if (o.active && (int32_t)(now - o.ms) >= 1000) o.active = false;   // page gone
      for (int w = 0; w < 4; w++) o.duty[w] = testOn ? otDuty[w] : 0;
      for (int s = 0; s < 2; s++) {
        bool inv = s == 0 ? c.invertLeft : c.invertRight;
        o.dirHigh[s] = ((side[s].fwd != inv) == c.dirFwdHigh);
        o.brakeHigh[s] = (side[s].brake == c.brakeOnHigh);
        o.revNow[s] = otRev[s];
        o.brakeNow[s] = side[s].brake;
      }
      o.held = otHeld;
      for (int s = 0; s < 2; s++) {
        d.sideOut[s] = side[s].out;
        d.sideBrake[s] = side[s].brake;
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
      d.loopPeriodUs = period;
      d.loopWorkUs = lastWork;
      d.loopPeriodMaxUs = pubPeriodMax;
      d.loopWorkMaxUs = pubWorkMax;
      d.loopPeriodMaxBootUs = bootPeriodMax;
      d.loopWorkMaxBootUs = bootWorkMax;
      d.loopLate = late;
      if (period > d.loopPeriodMaxRecUs) d.loopPeriodMaxRecUs = period;
      d.cycleUs = startUs;
      d.inhibit = inhibit;
      d.limits = limits;
      d.sideFlags[0] = sideFlags[0];
      d.sideFlags[1] = sideFlags[1];
      d.motorsReady = motorsReady;
      d.odomX = (float)odomX;
      d.odomY = (float)odomY;
      d.odomYaw = wrapPi((float)fmod(prevYaw - yawOff, 2 * M_PI));
      d.odomV = (pps[0] + pps[1] + pps[2] + pps[3]) * 0.25f * mpt;
      d.odomW = sn.imuOk ? sn.gz * DEG_TO_RAD : 0;
      d.odomDist = odomDist;
      d.odomResets = odomResets;
      d.faults = faults;
    }

    // ---- loop timing: work time of this cycle, 10 s windows
    lastWork = (uint32_t)(esp_timer_get_time() - startUs);
    if (lastWork > winWorkMax) winWorkMax = lastWork;
    if (lastWork > bootWorkMax) bootWorkMax = lastWork;
    if (now - winStartMs >= 10000) {
      winStartMs = now;
      pubPeriodMax = winPeriodMax;
      pubWorkMax = winWorkMax;
      winPeriodMax = winWorkMax = 0;
    }
  }
}
