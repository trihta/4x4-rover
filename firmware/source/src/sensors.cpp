// ============================================================================
//  Sensor task: core 0, 100 Hz.
//  IMU every tick, battery 10 Hz, panel inputs 50 Hz, temperatures ~1 Hz.
//  Missing devices are retried every 5 s, so they can be plugged in later.
// ============================================================================
#include <Arduino.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "drivers/sensors_hw.h"

void sensorTask(void *) {
  PowerMonitor ina;
  MPU6050 imu;
  ADS1115 ads;
  ADS1115 adsExp(ADDR_ADS_EXP);
  ExpanderIO exp;
  MCP23017 mcp;   // initialised by the system task; here we only read port A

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
  Con.printf("Sensors: IMU %s, current monitor %s, ADS1115 %s, panel %s\n", imuOk ? "ok" : "missing",
                inaOk ? ina.name() : "missing", adsOk ? "ok" : "missing", panelOk ? "ok" : "missing");
  Con.printf("Expansion: ADS1115 0x49 %s, MCP23017 0x21 %s\n", anOk ? "ok" : "not fitted", expOk ? "ok" : "not fitted");
  if (inaOk && c.cells * 4.2f > ina.maxVolts())
    Con.printf("WARNING: %s is rated %.0f V, a full %dS pack is %.1f V. Fit an INA228.\n",
                  ina.name(), ina.maxVolts(), c.cells, c.cells * 4.2f);

  float shunt = c.shuntMohm;
  float roll = 0, pitch = 0, ax = 0, ay = 0, az = 1, gx = 0, gy = 0, gz = 0;
  bool firstImu = true;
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
      ax = rax; ay = ray; az = raz; gx = rgx; gy = rgy; gz = rgz;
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
      s.faults = f;
    }
  }
}
