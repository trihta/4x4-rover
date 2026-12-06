// Live data list: a snapshot of every value, like an OBD live-data screen.
// Built on request only (the Debug tab polls it about twice a second while
// open), so it costs nothing when nobody is looking.
#include "live.h"
#include <WiFi.h>
#include <esp_heap_caps.h>
#include "config.h"
#include "state.h"

namespace {

struct Rows {
  String s;
  const char *grp = "";
  bool first = true;
  void group(const char *g) { grp = g; }
  void head(const char *name) {
    s += first ? "[" : ",[";
    first = false;
    s += '"';
    s += grp;
    s += "\",\"";
    s += name;
    s += "\",";
  }
  void tail(const char *unit) {
    s += ",\"";
    s += unit;
    s += "\"]";
  }
  void num(const char *name, double v, int dec, const char *unit = "") {
    head(name);
    if (isnan(v) || isinf(v)) s += "null";
    else s += String(v, dec);
    tail(unit);
  }
  void opt(const char *name, bool ok, double v, int dec, const char *unit = "") {
    if (ok) num(name, v, dec, unit);
    else { head(name); s += "null"; tail(unit); }
  }
  void flag(const char *name, bool v) {
    head(name);
    s += v ? "true" : "false";
    tail("");
  }
  void text(const char *name, const String &v, const char *unit = "") {
    head(name);
    s += '"';
    for (char c : v) {
      if (c == '"' || c == '\\') s += '\\';
      if ((uint8_t)c >= 32) s += c;
    }
    s += '"';
    tail(unit);
  }
};

const char *const WHEEL[4] = {"front left", "rear left", "front right", "rear right"};
const char *const TEMP[4] = {"Controller left", "Controller right", "Battery", "Ambient"};

}  // namespace

String liveJson() {
  Settings c;
  SensorData sn;
  DriveData d;
  SysData sy;
  GnssData gn;
  PiInput pi;
  WebInput web;
  PadInput pad;
  Stats st;
  {
    Guard lk;
    c = g.cfg;
    sn = g.sens;
    d = g.drv;
    sy = g.sys;
    gn = g.gnss;
    pi = g.pi;
    web = g.web;
    pad = g.pad;
    st = g.stats;
  }
  uint32_t now = millis();
  uint32_t faults = sn.faults | d.faults | sy.faults;

  Rows r;
  r.s.reserve(9000);
  r.s = "{\"ms\":" + String(now) + ",\"rows\":[";

  r.group("System");
  r.text("Firmware", FW_VERSION);
  r.num("Uptime", now / 1000.0, 0, "s");
  r.text("State", stateName(d.state));
  r.text("Mode", modeName(d.mode));
  r.text("Drive source", srcName(d.src));
  r.flag("Armed", d.armed);
  String fl;
  for (int b = 0; b < FAULT_COUNT; b++)
    if (faults & (1u << b)) { if (fl.length()) fl += ", "; fl += faultName(b); }
  r.text("Faults", fl.length() ? fl : String("none"));
  r.num("Free internal RAM", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024.0, 1, "KB");
  r.num("Lowest internal RAM", heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0, 1, "KB");
  r.num("Free PSRAM", heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024.0, 0, "KB");
  r.num("Chip temperature", temperatureRead(), 1, "°C");
  r.flag("Clock set", sy.clockSet);
  r.flag("Update in progress", sy.otaActive);

  r.group("Control loop");
  r.num("Nominal period", 1000.0 / CONTROL_HZ, 1, "ms");
  r.num("Period, last", d.loopPeriodUs / 1000.0, 2, "ms");
  r.num("Period, worst (10 s)", d.loopPeriodMaxUs / 1000.0, 2, "ms");
  r.num("Period, worst since power-up", d.loopPeriodMaxBootUs / 1000.0, 2, "ms");
  r.num("Work time, last", d.loopWorkUs / 1000.0, 3, "ms");
  r.num("Work time, worst (10 s)", d.loopWorkMaxUs / 1000.0, 3, "ms");
  r.num("Work time, worst since power-up", d.loopWorkMaxBootUs / 1000.0, 3, "ms");
  r.num("Late cycles since power-up", d.loopLate, 0);

  r.group("Battery");
  r.opt("Voltage", sn.vbatValid, sn.vbat, 2, "V");
  r.opt("Per cell", sn.vbatValid && c.cells, sn.vbat / (c.cells ? c.cells : 1), 3, "V");
  r.opt("Current", sn.inaOk, sn.current, 2, "A");
  r.opt("Power", sn.inaOk, sn.power, 1, "W");
  r.opt("State of charge", sy.soc >= 0, sy.soc, 0, "%");
  r.num("Used since power-up", sy.usedMah, 0, "mAh");
  r.num("Energy since power-up", sy.usedWh, 2, "Wh");

  r.group("Driver input");
  r.opt("Steering", d.inValid, d.inX, 2);
  r.opt("Throttle", d.inValid, d.inY, 2);
  r.num("Target left", d.target[0], 2);
  r.num("Target right", d.target[1], 2);
  r.flag("Brake requested", d.brakeReq);
  r.flag("Power cut", d.cut);

  r.group("Wheels");
  for (int s = 0; s < 2; s++) {
    String n = String("Output ") + (s ? "right" : "left");
    r.num(n.c_str(), d.sideOut[s], 3);
    n = String("Brake ") + (s ? "right" : "left");
    r.flag(n.c_str(), d.sideBrake[s]);
  }
  for (int w = 0; w < 4; w++) {
    float sign = d.sideOut[w < 2 ? 0 : 1] < 0 ? -1.0f : 1.0f;
    String n = String("Duty ") + WHEEL[w];
    r.num(n.c_str(), sign * d.duty[w] * 100, 1, "%");
    n = String("Speed ") + WHEEL[w];
    r.num(n.c_str(), d.pps[w], 1, "pulses/s");
    n = String("Ticks ") + WHEEL[w];
    r.num(n.c_str(), d.ticks[w], 0);
  }
  r.flag("Precharge relay", sy.precharge);

  r.group("Temperatures");
  for (int i = 0; i < 4; i++) r.opt(TEMP[i], sn.tempOk[i], sn.temp[i], 1, "°C");

  r.group("IMU");
  r.flag("Found", sn.imuOk);
  r.opt("Roll", sn.imuOk, sn.roll, 1, "°");
  r.opt("Pitch", sn.imuOk, sn.pitch, 1, "°");
  r.opt("Accel X", sn.imuOk, sn.ax, 3, "g");
  r.opt("Accel Y", sn.imuOk, sn.ay, 3, "g");
  r.opt("Accel Z", sn.imuOk, sn.az, 3, "g");
  r.opt("Gyro X", sn.imuOk, sn.gx, 1, "°/s");
  r.opt("Gyro Y", sn.imuOk, sn.gy, 1, "°/s");
  r.opt("Gyro Z (yaw rate)", sn.imuOk, sn.gz, 1, "°/s");

  r.group("Compass");
  r.flag("Found", sn.magOk);
  r.opt("Heading", sn.magOk, sn.heading, 1, "°");
  r.flag("Calibrated", c.magR > 0);
  r.flag("Disturbed", sn.magDisturbed);
  r.opt("Field X (raw)", sn.magOk, sn.magRaw[0], 1, "µT");
  r.opt("Field Y (raw)", sn.magOk, sn.magRaw[1], 1, "µT");
  r.opt("Field Z (raw)", sn.magOk, sn.magRaw[2], 1, "µT");
  r.opt("Horizontal field", sn.magOk, sn.magH, 1, "µT");
  r.opt("Calibrated field", c.magR > 0, c.magR, 1, "µT");

  r.group("GNSS");
  bool fix = gn.active && gn.fix && now - gn.ms < 3000;
  r.flag("Reading (J10)", gn.running);
  r.flag("Data arriving", gn.active);
  r.opt("Baud rate", gn.baud > 0, gn.baud, 0);
  r.num("Fix type", fix ? gn.fix : 0, 0);
  r.num("Satellites", gn.sats, 0);
  r.opt("HDOP", fix, gn.hdop, 2);
  r.opt("Latitude", fix, gn.lat, 7, "°");
  r.opt("Longitude", fix, gn.lon, 7, "°");
  r.opt("Altitude", fix, gn.alt, 1, "m");
  r.opt("Speed", fix, gn.speed * 3.6, 2, "km/h");
  r.opt("Course", fix, gn.course, 1, "°");
  r.opt("Last position age", gn.ms > 0, (now - gn.ms) / 1000.0, 1, "s");
  r.opt("Distance from home", gn.homeDist >= 0, gn.homeDist, 1, "m");
  r.flag("Outside geofence", gn.outside);

  r.group("Safety inputs");
  r.flag("E-stop", faults & F_ESTOP);
  r.flag("Tilt", faults & F_TILT);
  r.flag("Bumper front", sn.bumperFront);
  r.flag("Bumper rear", sn.bumperRear);
  r.flag("Panel button", sn.btn);
  r.flag("OFF button", sn.offBtn);

  r.group("Aux outputs");
  for (int i = 0; i < AUX_COUNT; i++) r.flag(c.auxName[i], (sy.auxState >> i) & 1);

  r.group("RC receiver");
  r.flag("Signal", d.rcAlive);
  r.num("Frames", d.rcFrames, 0);
  r.num("Errors", d.rcErrors, 0);
  for (int i = 0; i < 14; i++) {
    String n = "Channel " + String(i + 1);
    r.opt(n.c_str(), d.rcAlive, d.rcCh[i], 0, "µs");
  }

  r.group("Pi link");
  r.opt("Last command age", pi.valid, (now - pi.ms) / 1000.0, 1, "s");
  r.opt("Sequence", pi.valid, pi.seq, 0);
  r.text("Command unit", !pi.valid ? "" : pi.mode == 1 ? "m/s" : "-1..1");
  r.opt("Left", pi.valid, pi.left, 3);
  r.opt("Right", pi.valid, pi.right, 3);
  r.flag("Enable", pi.valid && (pi.flags & 1));
  r.flag("Brake", pi.valid && (pi.flags & 2));
  {
    char hx[12];
    snprintf(hx, sizeof(hx), "0x%08lX", (unsigned long)d.inhibit);
    r.text("Blocked by (bits)", hx);
    snprintf(hx, sizeof(hx), "0x%08lX", (unsigned long)d.limits);
    r.text("Limited by (bits)", hx);
  }
  r.group("Odometry");
  r.num("X", d.odomX, 2, "m");
  r.num("Y", d.odomY, 2, "m");
  r.num("Heading (gyro)", d.odomYaw * 57.29578f, 1, "°");
  r.num("Speed", d.odomV, 2, "m/s");
  r.num("Turn rate", d.odomW * 57.29578f, 1, "°/s");
  r.num("Distance since power-up", d.odomDist, 1, "m");
  r.flag("IMU at standstill (bias tracked)", sn.imuStationary);
  r.num("Gyro offset Z", sn.gyroBias[2], 2, "°/s");
  r.opt("IMU temperature", !isnan(sn.imuTemp), sn.imuTemp, 1, "°C");

  r.group("Web driving");
  r.opt("Last command age", web.valid, (now - web.ms) / 1000.0, 1, "s");
  r.opt("Steering", web.valid, web.x, 2);
  r.opt("Throttle", web.valid, web.y, 2);
  r.flag("Brake held", web.brake);

  r.group("Gamepad");
  r.flag("Enabled", c.padEnabled);
  r.flag("Connected", pad.connected);
  r.text("Name", pad.name);
  r.opt("Battery", pad.battery != 255, pad.battery, 0, "%");
  r.opt("Left stick X", pad.connected, pad.lx, 2);
  r.opt("Left stick Y", pad.connected, pad.ly, 2);
  r.opt("Right stick X", pad.connected, pad.rx, 2);
  r.opt("Right stick Y", pad.connected, pad.ry, 2);
  r.opt("Left trigger", pad.connected, pad.lt, 2);
  r.opt("Right trigger", pad.connected, pad.rt, 2);
  char hx[12];
  snprintf(hx, sizeof(hx), "0x%04lX", (unsigned long)pad.buttons);
  r.text("Buttons", hx);
  r.flag("Slow mode", pad.slow);

  r.group("Network");
  r.flag("Ethernet link", sy.ethUp);
  r.flag("Wi-Fi joined", sy.wifiUp);
  r.opt("Wi-Fi signal", sy.wifiUp, WiFi.RSSI(), 0, "dBm");
  r.num("Hotspot clients", WiFi.softAPgetStationNum(), 0);

  r.group("Expansion");
  r.flag("Analog inputs (J19)", sn.anOk);
  for (int i = 0; i < 4; i++) {
    String n = "AN" + String(i);
    r.opt(n.c_str(), sn.anOk, sn.an[i], 3, "V");
  }
  r.flag("IO pins (J18)", sn.expOk);
  snprintf(hx, sizeof(hx), "0x%04X", sn.expIn);
  r.text("Pins in", sn.expOk ? hx : "");
  snprintf(hx, sizeof(hx), "0x%04X", sn.expOut);
  r.text("Pins out", sn.expOk ? hx : "");

  r.group("Logging");
  static const char *const STORE[] = {"Internal flash", "SD card", "Both", "Off"};
  r.text("Storage", STORE[c.logStore < 4 ? c.logStore : 3]);
  r.flag("SD card ok", sy.logCardOk);

  r.group("Lifetime");
  r.num("Odometer", st.odoM / 1000.0, 3, "km");
  r.num("Work time", st.poweredS / 3600.0, 2, "h");
  r.num("Driving time", st.drivingS / 3600.0, 2, "h");
  r.num("Energy", st.energyWh, 1, "Wh");
  r.num("Power-ups", st.boots, 0);
  r.num("E-stops", st.estops, 0);

  r.s += "]}";
  return r.s;
}
