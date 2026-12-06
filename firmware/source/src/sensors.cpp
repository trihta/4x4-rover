// ============================================================================
//  Sensor task: core 0, 100 Hz.
//  IMU every tick, battery 10 Hz, panel inputs 50 Hz, temperatures ~1 Hz.
//  Missing devices are retried every 5 s, so they can be plugged in later.
// ============================================================================
#include <Arduino.h>
#include <esp_timer.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "drivers/sensors_hw.h"

volatile uint8_t g_magCmd = MAGCMD_NONE;

// ---------------------------------------------------------------- compass --
// Heading from the QMC5883L, 20 times a second. Calibration: turn the rover
// (or, on the bench, the module, kept flat) slowly through at least one full
// circle; the min/max of the two horizontal axes give the hard-iron offsets
// and the soft-iron scale. No tilt compensation: on slopes the heading is off
// by roughly the tilt angle.
struct Compass {
  QMC5883L chip;
  bool ok = false, cal = false, disturbed = false;
  float raw[3] = {0, 0, 0};
  float mn[2], mx[2];
  float heading = 0, h = 0;
  char msg[96] = "";

  void command(uint8_t cmd, const Settings &c) {
    switch (cmd) {
      case MAGCMD_START:
        if (!ok) { snprintf(msg, sizeof(msg), "No compass found"); break; }
        cal = true;
        mn[0] = mn[1] = 1e9f;
        mx[0] = mx[1] = -1e9f;
        snprintf(msg, sizeof(msg), "Calibrating: turn it slowly through a full circle, then Finish");
        logEvent("compass", "calibration started");
        break;
      case MAGCMD_CANCEL:
        if (cal) snprintf(msg, sizeof(msg), "Calibration cancelled, the old one is kept");
        cal = false;
        break;
      case MAGCMD_CLEAR: {
        cal = false;
        save(0, 0, 1, 1, 0);
        snprintf(msg, sizeof(msg), "Calibration cleared");
        logEvent("compass", "calibration cleared");
        break;
      }
      case MAGCMD_FINISH: {
        if (!cal) break;
        cal = false;
        float sx = mx[0] - mn[0], sy = mx[1] - mn[1];
        if (sx < 10 || sy < 10) {
          snprintf(msg, sizeof(msg), "Not saved: turned too little (span %.0f / %.0f uT, need 10+). Try again, a full circle.", sx, sy);
          break;
        }
        if (sx / sy > 3 || sy / sx > 3) {
          snprintf(msg, sizeof(msg), "Not saved: very uneven (%.0f / %.0f uT). Keep it flat and away from steel, then try again.", sx, sy);
          break;
        }
        float r = (sx + sy) / 4;   // average radius
        save((mx[0] + mn[0]) / 2, (mx[1] + mn[1]) / 2, r / (sx / 2), r / (sy / 2), r);
        snprintf(msg, sizeof(msg), "Saved: horizontal field %.0f uT (Slovenia: about 22 uT)", r);
        logEvent("compass", "calibrated, horizontal field %.1f uT", r);
        break;
      }
    }
  }

  void save(float ox, float oy, float kx, float ky, float r) {
    // on the heap: this task's stack is small, and NVS needs some of it
    Settings *sp = (Settings *)malloc(sizeof(Settings));
    if (!sp) { snprintf(msg, sizeof(msg), "Not saved: out of memory"); return; }
    Settings &saved = *sp;
    {
      Guard lk;
      g.cfg.magOffX = ox; g.cfg.magOffY = oy;
      g.cfg.magSclX = kx; g.cfg.magSclY = ky;
      g.cfg.magR = r;
    }
    settingsLoad(saved);
    saved.magOffX = ox; saved.magOffY = oy;
    saved.magSclX = kx; saved.magSclY = ky;
    saved.magR = r;
    settingsSave(saved);
    free(sp);
  }

  void update(const Settings &c) {
    float x, y, z;
    if (!chip.read(x, y, z)) {
      ok = false;
      cal = false;
      logEvent("sensor", "compass lost");
      return;
    }
    raw[0] = x; raw[1] = y; raw[2] = z;
    if (cal) {
      for (int i = 0; i < 2; i++) {
        if (raw[i] < mn[i]) mn[i] = raw[i];
        if (raw[i] > mx[i]) mx[i] = raw[i];
      }
    }
    float cx = (x - c.magOffX) * c.magSclX;
    float cy = (y - c.magOffY) * c.magSclY;
    // chip axes -> module axes (arrow forward, Y right), as ArduPilot does for QMC5883L
    float fx = cy, fy = -cx;
    if (c.magFlip) fy = -fy;
    // module -> rover: the arrow points magMount x 90° clockwise from forward
    float a = c.magMount * (float)M_PI / 2;
    float rx = fx * cosf(a) - fy * sinf(a);
    float ry = fx * sinf(a) + fy * cosf(a);
    float hd = atan2f(-ry, rx) * 180.0f / (float)M_PI + c.magDecl;
    while (hd < 0) hd += 360;
    while (hd >= 360) hd -= 360;
    heading = hd;
    h = sqrtf(cx * cx + cy * cy);
    disturbed = c.magR > 0 && (h < 0.75f * c.magR || h > 1.25f * c.magR || chip.overflow);
  }
};

// GY-521 axes to rover axes (X forward, Y left, Z up): chip side down = 180°
// about its X axis, then its X arrow turned imuMount x 90° clockwise from forward.
static void imuToRover(const Settings &c, float &x, float &y, float &z) {
  if (c.imuFlip) { y = -y; z = -z; }
  float mx = x, my = y;
  switch (c.imuMount & 3) {
    case 1: x = my; y = -mx; break;    // arrow right
    case 2: x = -mx; y = -my; break;   // arrow back
    case 3: x = -my; y = mx; break;    // arrow left
    default: break;
  }
}

void sensorTask(void *) {
  PowerMonitor ina;
  MPU6050 imu;
  ADS1115 ads;
  ADS1115 adsExp(ADDR_ADS_EXP);
  ExpanderIO exp;
  MCP23017 mcp;   // initialised by the system task; here we only read port A
  Compass mag;

  Settings c;
  { Guard lk; c = g.cfg; }

  bool inaOk = ina.begin(c.shuntMohm);
  bool imuOk = imu.begin();
  if (imuOk) imu.calibrate(200);   // ~1 s, keep the rover still at power-up
  bool adsOk = ads.begin();
  bool anOk = adsExp.begin();
  uint16_t expDir = c.expDir;
  bool expOk = exp.begin(expDir);
  bool panelOk = g_mcpAddr && mcpVerify(g_mcpAddr);   // found by the system task
  mag.ok = mag.chip.begin();
  Con.printf("Compass: %s\n", mag.ok ? "QMC5883L ok" : "not fitted");
  Con.printf("Sensors: IMU %s, current monitor %s, ADS1115 %s, panel %s\n", imuOk ? "ok" : "missing",
                inaOk ? ina.name() : "missing", adsOk ? "ok" : "missing", panelOk ? "ok" : "missing");
  Con.printf("Expansion: ADS1115 0x49 %s, MCP23017 0x21 %s\n", anOk ? "ok" : "not fitted", expOk ? "ok" : "not fitted");
  if (inaOk && c.cells * 4.2f > ina.maxVolts())
    Con.printf("WARNING: %s is rated %.0f V, a full %dS pack is %.1f V. Fit an INA228.\n",
                  ina.name(), ina.maxVolts(), c.cells, c.cells * 4.2f);

  float shunt = c.shuntMohm;
  float roll = 0, pitch = 0, ax = 0, ay = 0, az = 1, gx = 0, gy = 0, gz = 0;
  bool firstImu = true;
  // for the Pi link: integrals, standstill bias tracking, sample time
  double gyroInt[3] = {0, 0, 0}, accInt[3] = {0, 0, 0};
  uint32_t imuSamples = 0;
  int64_t imuUs = 0, prevImuUs = 0, magUs = 0;
  float resid[3] = {0, 0, 0};          // deg/s, bias change since the boot calibration
  uint32_t stillSince = 0;
  bool stationary = false, wheelsStill = false;
  float imuTemp = NAN;
  float vbat = 0, amps = 0;
  bool vbatValid = false;
  float temps[4] = {0, 0, 0, 0};
  bool tempOk[4] = {false, false, false, false};
  int adsCh = 0;
  bool adsPending = false;
  float an[4] = {0, 0, 0, 0};
  int anCh = 0;
  bool anPending = false;
  uint16_t expIn = 0xFFFF;
  uint8_t portA = 0xFF;
  uint8_t modeRaw = MODE_RC, modeStable = MODE_RC, modeCount = 0;

  TickType_t last = xTaskGetTickCount();
  uint32_t tick = 0;

  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
    tick++;
    const float dt = 0.01f;

    // ---- IMU, complementary filter
    float rax, ray, raz, rgx, rgy, rgz;
    if (imuOk && imu.read(rax, ray, raz, rgx, rgy, rgz)) {
      int64_t tUs = esp_timer_get_time();
      ax = rax; ay = ray; az = raz; gx = rgx; gy = rgy; gz = rgz;
      imuToRover(c, ax, ay, az);
      imuToRover(c, gx, gy, gz);
      imuTemp = imu.temp;
      // Standstill (no wheel pulses, no PWM, gyro quiet, about 1 g: the MPU-6050
      // may be 0.1 g off without calibration) for 2 s: the
      // gyro should read 0, so what it reads is drift of its offset. Followed
      // slowly (20 s), so yaw doesn't creep while the rover is parked.
      float amag = sqrtf(ax * ax + ay * ay + az * az);
      bool quiet = wheelsStill && fabsf(amag - 1.0f) < 0.15f && fabsf(gx - resid[0]) < 2 && fabsf(gy - resid[1]) < 2 &&
                   fabsf(gz - resid[2]) < 2;
      uint32_t nowMs = millis();
      if (!quiet) stillSince = 0;
      else if (!stillSince) stillSince = nowMs | 1;
      stationary = stillSince && nowMs - stillSince >= 2000;
      if (stationary) {
        float k = dt / 20.0f;
        resid[0] += (gx - resid[0]) * k;
        resid[1] += (gy - resid[1]) * k;
        resid[2] += (gz - resid[2]) * k;
      }
      gx -= resid[0]; gy -= resid[1]; gz -= resid[2];
      // integrals over the real time between readings (a gap of more than 50 ms is not bridged)
      if (prevImuUs && tUs - prevImuUs < 50000) {
        float h = (tUs - prevImuUs) * 1e-6f;
        gyroInt[0] += gx * DEG_TO_RAD * h;
        gyroInt[1] += gy * DEG_TO_RAD * h;
        gyroInt[2] += gz * DEG_TO_RAD * h;
        accInt[0] += ax * 9.80665f * h;
        accInt[1] += ay * 9.80665f * h;
        accInt[2] += az * 9.80665f * h;
      }
      prevImuUs = tUs;
      imuUs = tUs;
      imuSamples++;
      float accRoll = atan2f(ay, az) * RAD_TO_DEG;
      float accPitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_TO_DEG;
      if (firstImu) {
        roll = accRoll;
        pitch = accPitch;
        firstImu = false;
      } else {
        roll = 0.98f * (roll + gx * dt) + 0.02f * accRoll;
        pitch = 0.98f * (pitch + gy * dt) + 0.02f * accPitch;
      }
    }

    // ---- battery, 10 Hz
    if (tick % 10 == 0) {
      float v, a;
      if (inaOk && ina.read(v, a)) {
        vbat = v;
        amps = a;
        vbatValid = true;
      } else {
        // backup divider, no current
        float vb = analogReadMilliVolts(PIN_VBAT) / 1000.0f * c.divider;
        vbat = vbatValid ? vbat * 0.8f + vb * 0.2f : vb;
        amps = 0;
        vbatValid = true;
      }
    }

    // ---- temperatures, one channel every 250 ms
    if (adsOk && tick % 25 == 0) {
      if (adsPending) {
        float v;
        if (ads.readVolts(v)) {
          float t = ntcCelsius(v, c.ntcB);
          tempOk[adsCh] = !isnan(t);
          if (tempOk[adsCh]) temps[adsCh] = t;
        }
        adsCh = (adsCh + 1) % 4;
      }
      adsPending = ads.start(adsCh);
    }

    // ---- panel inputs, 50 Hz, mode switch debounced 100 ms
    if (panelOk && tick % 2 == 0) {
      uint8_t a;
      if (mcp.readA(a)) {
        portA = a;
        uint8_t m = !(a & (1 << PANEL_MODE_SA_BIT)) ? MODE_STANDALONE
                  : !(a & (1 << PANEL_MODE_PI_BIT)) ? MODE_PI : MODE_RC;
        if (m == modeRaw) {
          if (modeCount < 5) modeCount++;
          if (modeCount >= 5) modeStable = m;
        } else {
          modeRaw = m;
          modeCount = 0;
        }
      } else {
        panelOk = false;
      }
    }

    // ---- second ADS1115: AN0-AN3 in volts, one channel every 100 ms
    if (anOk && tick % 10 == 5) {
      if (anPending) {
        float v;
        if (adsExp.readVolts(v)) an[anCh] = v;
        else anOk = false;
        anCh = (anCh + 1) % 4;
      }
      anPending = anOk && adsExp.start(anCh);
    }

    // ---- expansion pins, 50 Hz
    if (expOk && tick % 2 == 1) {
      uint16_t wanted;
      { Guard lk; wanted = g.sys.expWanted; }
      if (!exp.write(wanted) || !exp.read(expIn)) expOk = false;
    }

    // ---- compass, 20 Hz
    if (tick % 5 == 2) {
      uint8_t cmd = g_magCmd;
      if (cmd) { g_magCmd = MAGCMD_NONE; mag.command(cmd, c); }
      if (mag.ok) { mag.update(c); if (mag.ok) magUs = esp_timer_get_time(); }
    }

    // ---- settings that affect sensors, and retries, every second
    if (tick % 100 == 0) {
      { Guard lk; c = g.cfg; }
      if (expOk && c.expDir != expDir) { expDir = c.expDir; expOk = exp.begin(expDir); }
      if (inaOk && c.shuntMohm != shunt) { ina.setShunt(c.shuntMohm); shunt = c.shuntMohm; }
      // Missing chips are retried quietly every 5 s; a chip that appears is
      // reported once, and one that goes away is reported once too.
      if (tick % 500 == 0) {
        if (!inaOk && (inaOk = ina.begin(c.shuntMohm))) logEvent("sensor", "%s found", ina.name());
        if (!imuOk && (imuOk = imu.begin())) { firstImu = true; logEvent("sensor", "IMU found"); }
        if (!adsOk && (adsOk = ads.begin())) logEvent("sensor", "ADS1115 (temperatures) found");
        if (!anOk) { anOk = adsExp.begin(); anPending = false; if (anOk) logEvent("sensor", "ADS1115 0x49 found"); }
        if (!expOk) { expDir = c.expDir; if ((expOk = exp.begin(expDir))) logEvent("sensor", "expansion MCP23017 found"); }
        if (!panelOk && (panelOk = g_mcpAddr && mcpVerify(g_mcpAddr))) logEvent("sensor", "panel found");
        if (!mag.ok && (mag.ok = mag.chip.begin())) logEvent("sensor", "compass found");
      }
    }

    // ---- publish
    uint32_t f = 0;
    if (!imuOk) f |= F_IMU_MISSING;
    if (!inaOk) f |= F_INA_MISSING;
    if (!adsOk) f |= F_ADS_MISSING;
    if (!panelOk) f |= F_PANEL_MISSING;
    {
      Guard lk;
      SensorData &s = g.sens;
      s.imuOk = imuOk;
      s.inaOk = inaOk;
      s.adsOk = adsOk;
      s.panelOk = panelOk;
      s.roll = roll;
      s.pitch = pitch;
      s.ax = ax; s.ay = ay; s.az = az;
      s.gx = gx; s.gy = gy; s.gz = gz;
      for (int i = 0; i < 3; i++) { s.gyroInt[i] = gyroInt[i]; s.accInt[i] = accInt[i]; }
      s.imuSamples = imuSamples;
      s.imuUs = imuUs;
      {
        float bxr = imu.biasX(), byr = imu.biasY(), bzr = imu.biasZ();
        imuToRover(c, bxr, byr, bzr);
        s.gyroBias[0] = bxr + resid[0];
        s.gyroBias[1] = byr + resid[1];
        s.gyroBias[2] = bzr + resid[2];
      }
      s.imuTemp = imuOk ? imuTemp : NAN;
      s.imuStationary = imuOk && stationary;
      // wheels at rest (for the next reading's standstill test)
      wheelsStill = !g.drv.driving;
      for (int w = 0; w < 4; w++) if (fabsf(g.drv.pps[w]) >= 0.5f) wheelsStill = false;
      s.vbat = vbat;
      s.current = amps;
      s.power = vbat * amps;
      s.vbatValid = vbatValid;
      for (int i = 0; i < 4; i++) {
        s.temp[i] = temps[i];
        s.tempOk[i] = adsOk && tempOk[i];
      }
      s.btn = panelOk && !(portA & (1 << PANEL_BTN_BIT));
      s.offBtn = panelOk && !(portA & (1 << PANEL_OFF_BIT));
      s.anOk = anOk;
      for (int i = 0; i < 4; i++) s.an[i] = an[i];
      s.expOk = expOk;
      s.expIn = expIn;
      s.expDir = expDir;
      s.expOut = exp.out;
      s.panelMode = modeStable;
      s.bumperFront = panelOk && !(portA & (1 << PANEL_BUMP_FRONT_BIT));
      s.bumperRear = panelOk && !(portA & (1 << PANEL_BUMP_REAR_BIT));
      s.magOk = mag.ok;
      s.magCalibrating = mag.cal;
      for (int i = 0; i < 3; i++) s.magRaw[i] = mag.raw[i];
      s.heading = mag.heading;
      s.magH = mag.h;
      s.magDisturbed = mag.disturbed;
      s.magUs = magUs;
      s.calSpan[0] = mag.cal ? fmaxf(0, mag.mx[0] - mag.mn[0]) : 0;
      s.calSpan[1] = mag.cal ? fmaxf(0, mag.mx[1] - mag.mn[1]) : 0;
      strlcpy(s.magMsg, mag.msg, sizeof(s.magMsg));
      s.faults = f;
    }
  }
}
