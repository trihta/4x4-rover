// ============================================================================
//  Network task: core 0. Ethernet (W5500), Wi-Fi, mDNS, internet time,
//  UDP link to the Pi (protocol v4, docs/PROTOCOL.md).
// ============================================================================
#include <Arduino.h>
#include <SPI.h>
#include <ETH.h>
#include "diag.h"
#include <NetworkUdp.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_sntp.h>
#include <mbedtls/md.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "protocol.h"
#include "pkcheck.h"
#include "net.h"
#include "debug.h"
#include "gnss.h"
#include "names.h"
#include "telrec.h"

static NetworkUDP udp;
static uint16_t udpPortNow = 0;

// Network settings under test, and the ones to go back to.
static SemaphoreHandle_t netMutex = nullptr;
static Settings revertTo;
static bool testing = false;
static uint32_t testUntil = 0;
static volatile bool applyPending = false;

// Wi-Fi join with hotspot fallback
static uint32_t staStart = 0;
static bool apUp = false;
static char mdnsName[24] = "";
static bool sntpStarted = false;

// UDP secret and replay guard
static uint8_t secret[32];
static size_t secretLen = 0;

// ------------------------------------------------------------------ events --
static void onNetEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_CONNECTED:    Con.println("Ethernet link up"); break;
    case ARDUINO_EVENT_ETH_GOT_IP:       Con.printf("Ethernet IP %s\n", ETH.localIP().toString().c_str()); break;
    case ARDUINO_EVENT_ETH_DISCONNECTED: Con.println("Ethernet link down"); break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:  Con.printf("Wi-Fi joined, IP %s\n", WiFi.localIP().toString().c_str()); break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: break;
    default: break;
  }
}

static wifi_power_t txPowerEnum(uint8_t dbm) {
  static const struct { uint8_t dbm; wifi_power_t v; } T[] = {
    {20, WIFI_POWER_19_5dBm}, {19, WIFI_POWER_19dBm}, {18, WIFI_POWER_18_5dBm}, {17, WIFI_POWER_17dBm},
    {15, WIFI_POWER_15dBm}, {13, WIFI_POWER_13dBm}, {11, WIFI_POWER_11dBm}, {8, WIFI_POWER_8_5dBm},
    {7, WIFI_POWER_7dBm}, {5, WIFI_POWER_5dBm}, {2, WIFI_POWER_2dBm},
  };
  for (auto &t : T) if (dbm >= t.dbm) return t.v;
  return WIFI_POWER_2dBm;
}

static void startAp(const Settings &c, wifi_mode_t mode) {
  WiFi.mode(mode);
  WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
  apUp = WiFi.softAP(c.apSsid, c.apPass, c.apChannel, 0, AP_MAX_CLIENTS);
  if (apUp) Con.printf("Wi-Fi hotspot \"%s\", password \"%s\", at %s\n", c.apSsid, c.apPass,
                          WiFi.softAPIP().toString().c_str());
  else Con.println("Wi-Fi hotspot failed to start");
}

static void startSta(const Settings &c, wifi_mode_t mode) {
  WiFi.mode(mode);
  WiFi.setHostname(c.hostname);
  if (!c.staDhcp && c.staIp)
    WiFi.config(IPAddress(c.staIp), IPAddress(c.staGw), IPAddress(c.staMask), IPAddress(c.staDns));
  else
    WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
  WiFi.setAutoReconnect(true);
  WiFi.begin(c.staSsid, c.staPass[0] ? c.staPass : nullptr);
  staStart = millis();
  Con.printf("Wi-Fi joining \"%s\"\n", c.staSsid);
}

static void applyWifi(const Settings &c) {
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  apUp = false;
  staStart = 0;
  uint8_t mode = diagWifiOff() ? 0 : c.wifiMode;   // bench test switch or safe start
  switch (mode) {
    case 1: startAp(c, WIFI_AP); break;
    case 2:
    case 3:
      if (c.staSsid[0]) startSta(c, WIFI_STA);
      else if (c.wifiMode == 3) startAp(c, WIFI_AP);    // nothing to join: hotspot at once
      break;
    default: WiFi.mode(WIFI_OFF); Con.println(diagWifiOff() ? "Wi-Fi off (test switch or safe start)" : "Wi-Fi off"); break;
  }
  if (mode) WiFi.setTxPower(g_diag.wifiLow ? WIFI_POWER_2dBm : txPowerEnum(c.txPower));
}

static void applyEth(const Settings &c) {
  if (diagEthOff()) return;
  ETH.setHostname(c.hostname);
  if (c.ethDhcp) ETH.config();
  else ETH.config(IPAddress(c.ethIp), IPAddress(c.ethGw), IPAddress(c.ethMask), IPAddress(c.ethDns));
}

static void applyMdns(const Settings &c) {
  if (strcmp(mdnsName, c.hostname) == 0) return;
  if (mdnsName[0]) MDNS.end();
  strlcpy(mdnsName, c.hostname, sizeof(mdnsName));
  if (MDNS.begin(mdnsName)) {
    MDNS.addService("http", "tcp", c.httpPort);
    Con.printf("Name %s.local\n", mdnsName);
  }
}

static void applyUdp(const Settings &c) {
  if (udpPortNow == c.udpPort) return;
  if (udpPortNow) udp.stop();
  udp.begin(c.udpPort);
  udpPortNow = c.udpPort;
  Con.printf("UDP listening on port %u\n", c.udpPort);
}

static void applyAll(const Settings &c) {
  applyEth(c);
  applyWifi(c);
  applyMdns(c);
  applyUdp(c);
}

// --------------------------------------------------------------- test/keep --
static bool netDiffers(const Settings &a, const Settings &b) {
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (!(d.flags & SF_NET)) continue;
    if (d.type == T_PASS) {
      if (strcmp((const char *)&a + d.offset, (const char *)&b + d.offset)) return true;
    } else if (settingsValue(a, d) != settingsValue(b, d)) {
      return true;
    }
  }
  return false;
}

static void copyNet(Settings &dst, const Settings &src) {
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (!(d.flags & SF_NET)) continue;
    size_t n = 0;
    switch (d.type) {
      case T_BOOL: n = sizeof(bool); break;
      case T_U8: case T_SEL: n = 1; break;
      case T_U16: n = 2; break;
      case T_IP: n = 4; break;
      case T_STR: case T_PASS: n = (size_t)d.max + 1; break;
      default: n = 4; break;
    }
    memcpy((uint8_t *)&dst + d.offset, (const uint8_t *)&src + d.offset, n);
  }
}

void netTest(const Settings &candidate) {
  xSemaphoreTake(netMutex, portMAX_DELAY);
  Settings cur;
  { Guard lk; cur = g.cfg; }
  if (!testing) revertTo = cur;          // a second test keeps the original to go back to
  if (netDiffers(cur, candidate)) {
    Guard lk;
    copyNet(g.cfg, candidate);
  }
  testing = true;
  testUntil = millis() + NET_TEST_S * 1000UL;
  applyPending = true;
  xSemaphoreGive(netMutex);
  logEvent("network", "testing new network settings for %d s", NET_TEST_S);
}

void netKeep() {
  xSemaphoreTake(netMutex, portMAX_DELAY);
  Settings c;
  { Guard lk; c = g.cfg; }
  if (testing) {
    // only the network part comes from the test; everything else as saved now
    Settings saved;
    settingsLoad(saved);
    copyNet(saved, c);
    settingsSave(saved);
  }
  testing = false;
  xSemaphoreGive(netMutex);
  logEvent("network", "network settings kept");
}

void netRevert() {
  xSemaphoreTake(netMutex, portMAX_DELAY);
  if (testing) {
    Guard lk;
    copyNet(g.cfg, revertTo);
    testing = false;
    applyPending = true;
  }
  xSemaphoreGive(netMutex);
  logEvent("network", "network settings reverted");
}

bool netTesting(uint32_t &secondsLeft) {
  if (!testing) return false;
  uint32_t now = millis();
  secondsLeft = (int32_t)(testUntil - now) > 0 ? (testUntil - now) / 1000 : 0;
  return true;
}

void netResetDefaults() {
  Settings saved;
  settingsLoad(saved);
  settingsNetDefaults(saved);
  settingsSave(saved);
  {
    Guard lk;
    copyNet(g.cfg, saved);
  }
  testing = false;
  applyPending = true;
  logEvent("network", "network settings reset to defaults");
}

String netStatusJson() {
  Settings c;
  bool ethUp;
  { Guard lk; c = g.cfg; ethUp = g.sys.ethUp; }
  uint32_t left = 0;
  bool t = netTesting(left);
  String s = "{\"eth\":{\"link\":" + String(ethUp ? "true" : "false") + ",\"ip\":\"" + ETH.localIP().toString() +
             "\",\"mask\":\"" + ETH.subnetMask().toString() + "\",\"gw\":\"" + ETH.gatewayIP().toString() +
             "\",\"mac\":\"" + ETH.macAddress() + "\"}";
  s += ",\"wifi\":{\"mode\":" + String(c.wifiMode) + ",\"ap\":" + String(apUp ? "true" : "false") +
       ",\"apIp\":\"" + WiFi.softAPIP().toString() + "\",\"apClients\":" + String(WiFi.softAPgetStationNum()) +
       ",\"joined\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",\"ip\":\"" + WiFi.localIP().toString() +
       "\",\"rssi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0) + ",\"mac\":\"" + WiFi.macAddress() + "\"}";
  s += ",\"name\":\"" + String(c.hostname) + ".local\",\"udp\":" + String(udpPortNow) + ",\"http\":" + String(c.httpPort);
  s += ",\"testing\":" + String(t ? "true" : "false") + ",\"left\":" + String(left);
  time_t tnow = time(nullptr);
  s += ",\"time\":" + String((uint32_t)tnow) + "}";
  return s;
}

// -------------------------------------------------------------- UDP secret --
static void loadSecret() {
  Preferences p;
  secretLen = 0;
  if (p.begin("udp", true)) {
    String hex = p.getString("secret", "");
    p.end();
    if (hex.length() == 64) {
      for (int i = 0; i < 32; i++) secret[i] = strtoul(hex.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
      secretLen = 32;
    }
  }
}

static String secretHex() {
  String h;
  char b[3];
  for (size_t i = 0; i < secretLen; i++) { snprintf(b, 3, "%02x", secret[i]); h += b; }
  return h;
}

String udpSecretRenew() {
  bool had = secretLen > 0;
  for (int i = 0; i < 32; i++) secret[i] = esp_random() & 0xFF;
  secretLen = 32;
  Preferences p;
  if (p.begin("udp", false)) { p.putString("secret", secretHex()); p.end(); }
  logEvent("access", had ? "UDP secret renewed" : "UDP secret created");
  return secretHex();
}

String udpSecret() {
  if (!secretLen) return udpSecretRenew();
  return secretHex();
}

static bool tagOk(const uint8_t *buf, size_t bodyLen, const uint8_t *tag) {
  if (!secretLen) return false;
  uint8_t mac[32];
  if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), secret, secretLen, buf, bodyLen, mac) != 0)
    return false;
  uint8_t diff = 0;
  for (int i = 0; i < 8; i++) diff |= mac[i] ^ tag[i];
  return diff == 0;
}

// ---------------------------------------------------------------- UDP link --
// Protocol v4 (protocol.h, docs/PROTOCOL.md). Clients subscribe by sending
// any valid packet; each gets telemetry at PROTO_TELEM_HZ, its configuration
// and the event log, until it is silent for PROTO_SUB_TIMEOUT_MS.
struct Subscriber {
  IPAddress ip;
  uint16_t port = 0;
  uint32_t ms = 0;              // last accepted packet
  uint32_t session = 0;         // its session id
  uint64_t echoTime = 0;        // header time of its last packet
  int64_t echoRx = 0;           // our time when that arrived
  uint16_t seq = 0;             // our packet counter towards it
  bool wantConfig = false;
  uint32_t configMs = 0;        // last MSG_CONFIG sent to it
};
static Subscriber subs[PROTO_MAX_SUBSCRIBERS];
static ReplayGuard replay;
static uint32_t bootId = 0;
static uint32_t rxOk = 0, rxBad = 0;
static uint8_t lastReject = REJ_NONE;
alignas(8) static uint8_t txBuf[PKT_SIZE(TelemPayload)];
static_assert(PKT_SIZE(TelemPayload) >= PKT_SIZE(ConfigPayload) && PKT_SIZE(TelemPayload) >= PKT_SIZE(EventPayload),
              "txBuf holds every packet");

static bool signingOn() {
  bool k;
  { Guard lk; k = g.cfg.udpKey; }
  return k;
}

static void tagMake(const uint8_t *body, size_t n, uint8_t *tag, void *) {
  uint8_t mac[32];
  if (secretLen &&
      mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), secret, secretLen, body, n, mac) == 0)
    memcpy(tag, mac, 8);
}
static bool tagCheck(const uint8_t *body, size_t bodyLen, const uint8_t *tag, void *) { return tagOk(body, bodyLen, tag); }

static bool alive(const Subscriber &s, uint32_t now) { return s.port && now - s.ms <= PROTO_SUB_TIMEOUT_MS; }

static int subscriberCount(uint32_t now) {
  int n = 0;
  for (auto &s : subs) if (alive(s, now)) n++;
  return n;
}

// Sends the payload already at txBuf + header to ip:port.
static void sendRaw(const IPAddress &ip, uint16_t port, uint8_t type, size_t payloadLen, uint16_t seq, uint32_t peer,
                    bool sign) {
  size_t len = sealPacket(txBuf, type, payloadLen, seq, bootId, peer, (uint64_t)esp_timer_get_time(),
                          sign ? tagMake : nullptr, nullptr);
  udp.beginPacket(ip, port);
  udp.write(txBuf, len);
  udp.endPacket();
}
template <class P> static void sendTo(Subscriber &s, uint8_t type, const P &pl, bool sign) {
  memcpy(txBuf + sizeof(ProtoHeader), &pl, sizeof(pl));
  sendRaw(s.ip, s.port, type, sizeof(pl), ++s.seq, s.session, sign);
}

static Subscriber &subscribe(const IPAddress &ip, uint16_t port, uint32_t now, uint32_t session) {
  int slot = 0;
  for (int i = 0; i < PROTO_MAX_SUBSCRIBERS; i++) {
    Subscriber &s = subs[i];
    if (s.port == port && s.ip == ip) {
      if (s.session != session || !alive(s, now)) s.wantConfig = true;   // client restarted or came back
      s.session = session;
      s.ms = now;
      return s;
    }
    if (!alive(s, now) && alive(subs[slot], now)) slot = i;            // a free place first
    else if (alive(s, now) == alive(subs[slot], now) && s.ms < subs[slot].ms) slot = i;   // else the oldest
  }
  Subscriber &s = subs[slot];
  s = Subscriber();
  s.ip = ip;
  s.port = port;
  s.ms = now;
  s.session = session;
  s.wantConfig = true;
  logEvent("pi", "UDP client %s:%u subscribed", ip.toString().c_str(), port);
  return s;
}

// ---- configuration
static ConfigPayload cfgNow;
static uint32_t cfgHashSent = 0;

static void buildConfig(ConfigPayload &p) {
  Guard lk;   // read straight from the shared settings (a copy would cost 800 bytes of RAM)
  const Settings &c = g.cfg;
  bool panelOk = g.sens.panelOk;
  memset(&p, 0, sizeof(p));
  p.proto_version = PROTO_VERSION;
  p.telem_hz = PROTO_TELEM_HZ;
  p.signing = c.udpKey ? 1 : 0;
  p.panel_ok = panelOk ? 1 : 0;
  p.cmd_timeout_ms = PI_TIMEOUT_MS;
  p.sub_timeout_ms = PROTO_SUB_TIMEOUT_MS;
  strlcpy(p.fw_version, FW_VERSION, sizeof(p.fw_version));
  strlcpy(p.hostname, c.hostname, sizeof(p.hostname));
  strlcpy(p.build, __DATE__ " " __TIME__, sizeof(p.build));
  p.wheel_diam = c.wheelDiam / 1000.0f;
  p.ppr = c.ppr;
  p.m_per_tick = (float)M_PI * p.wheel_diam / c.ppr;
  p.max_pps = c.maxPps;
  p.max_speed = c.maxPps * p.m_per_tick;
  p.accel_norm = c.accel;
  p.decel_norm = c.decel;
  p.accel = c.accel * p.max_speed;
  p.decel = c.decel * p.max_speed;
  p.turn_cap = c.turnCap;
  p.max_duty = c.maxDuty;
  p.motor_volts = c.motorVolts;
  p.brake_ramp_s = c.brakeRampS;
  p.fence_slow = c.fenceSlow;
  p.tilt_limit = c.tiltLimit * DEG_TO_RAD;
  p.rev_pause_ms = c.revPauseMs;
  p.drive_flags = (c.speedCtl ? CFGF_SPEED_CTL : 0) | (c.revWaitStop ? CFGF_REV_WAIT_STOP : 0) |
                  (c.softBrake ? CFGF_SOFT_BRAKE : 0) | (c.requireRc ? CFGF_REQUIRE_RC : 0) |
                  (c.stallCheck ? CFGF_STALL_CHECK : 0) | (c.fixLostStop ? CFGF_FIX_LOST_STOP : 0);
  p.fence_action = c.fenceAction;
  p.stall_s = c.stallS;
  p.kp = c.kp;
  p.ki = c.ki;
  p.cells = c.cells;
  p.chem = c.chem;
  p.j10_mode = c.j10Mode;
  p.capacity = c.capacity / 1000.0f;
  p.cell_warn = c.cellWarn;
  p.cell_cutoff = c.cellCutoff;
  p.cell_resume = c.cellResume;
  p.max_amps = c.maxAmps;
  p.temp_warn = c.tempWarn;
  p.temp_limit = c.tempLimit;
  p.temp_cutoff = c.tempCutoff;
  p.bat_temp_max = c.batTempMax;
  p.imu_flip = c.imuFlip ? 1 : 0;
  p.imu_mount = c.imuMount;
  p.mag_mount = c.magMount;
  p.mag_flip = c.magFlip ? 1 : 0;
  p.mag_decl = c.magDecl * DEG_TO_RAD;
  p.mag_field = c.magR;
  p.aux_pi_mask = c.auxPi & ~AUX_PROTECTED & 0x3F;
  p.aux_boot = c.auxBoot;
  p.aux_low_off = c.auxLowOff;
  p.exp_dir = c.expDir;
  for (int i = 0; i < 6; i++) strlcpy(p.aux_name[i], c.auxName[i], sizeof(p.aux_name[i]));
  for (int i = 0; i < 4; i++) p.trim[i] = c.trim[i];
  p.motors_off_s = c.motorsOffS;
  p.pi_wait_s = c.piWaitS;
  p.cfg_hash = crc32_ieee((const uint8_t *)&p + sizeof(p.cfg_hash), sizeof(p) - sizeof(p.cfg_hash));
}

// ---- telemetry
static float nanIf(bool unknown, float v) { return unknown ? NAN : v; }
static float wrapPi(float a) {
  while (a > (float)M_PI) a -= 2 * (float)M_PI;
  while (a < -(float)M_PI) a += 2 * (float)M_PI;
  return a;
}

static void buildTelemetry(TelemPayload &t, uint32_t index, uint32_t periodUs, float cpuTemp, bool sign) {
  static double prevGyro[3] = {0, 0, 0}, prevAcc[3] = {0, 0, 0};
  static int64_t prevImuUs = 0;
  uint32_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  uint32_t minHeap = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  uint32_t events = logEventCount();
  uint32_t now = millis();
  int64_t nowUs = esp_timer_get_time();
  // Filled straight from the shared state under one short lock: copies of
  // it would cost about 1.5 KB of RAM.
  Guard lk;
  const SensorData &sn = g.sens;
  const DriveData &d = g.drv;
  const SysData &sy = g.sys;
  const GnssData &gn = g.gnss;
  const PadInput &pad = g.pad;
  const PiInput &pi = g.pi;
  uint32_t faults = allFaults(g);
  float diam = g.cfg.wheelDiam, ppr = g.cfg.ppr, magR = g.cfg.magR;
  float mpt = (float)M_PI * diam / 1000.0f / ppr;
  memset(&t, 0, sizeof(t));

  t.telem_index = index;
  t.uptime_ms = now;
  t.period_us = periodUs;
  t.state = d.state;
  t.mode = d.mode;
  t.src = d.src;
  t.flags = (d.armed ? TF_ARMED : 0) | (sy.shutdownActive ? TF_SHUTDOWN : 0) | (d.src == SRC_PI ? TF_PI_DRIVING : 0) |
            (sy.clockSet ? TF_CLOCK_SET : 0) | (sy.otaActive ? TF_UPDATE : 0) | (sign ? TF_SIGNING : 0) |
            (d.motorsReady ? TF_MOTOR_POWER : 0) | (sy.precharge ? TF_PRECHARGE : 0);
  t.faults = faults;
  t.inhibit = d.inhibit;
  t.limits = d.limits;
  bool rcArm = d.rcAlive && d.rcCh[RC_CH_ARM] > 1700;
  bool rcOverride = d.rcAlive && d.rcCh[RC_CH_OVERRIDE] > 1700;
  t.inputs = ((faults & F_ESTOP) ? IN_ESTOP : 0) | (sn.bumperFront ? IN_BUMPER_FRONT : 0) |
             (sn.bumperRear ? IN_BUMPER_REAR : 0) | (sn.btn ? IN_PANEL_BUTTON : 0) | (sn.offBtn ? IN_OFF_BUTTON : 0) |
             (d.rcAlive ? IN_RC_ALIVE : 0) | (rcArm ? IN_RC_ARM : 0) | (rcOverride ? IN_RC_OVERRIDE : 0) |
             (d.rcLight ? IN_RC_LIGHT : 0) | (pad.connected ? IN_PAD_CONNECTED : 0) |
             ((pad.connected && (pad.buttons & PAD_LB)) ? IN_PAD_DEADMAN : 0) | (sn.panelOk ? IN_PANEL_OK : 0);
  t.shutdown_left_s = sy.shutdownActive ? sy.shutdownLeftS : 0xFFFF;

  t.last_cmd_seq = pi.valid ? pi.seq : 0;
  t.cmd_mode = pi.mode;
  t.cmd_flags = pi.flags;
  t.cmd_age_ms = pi.valid ? now - pi.ms : 0xFFFFFFFFu;
  for (int s = 0; s < 2; s++) {
    t.side_target[s] = d.target[s];
    t.side_out[s] = d.sideOut[s];
    t.side_flags[s] = d.sideFlags[s];
  }
  for (int w = 0; w < 4; w++) {
    t.ticks[w] = d.ticks[w];
    t.wheel_speed[w] = d.pps[w] * mpt;
    t.duty[w] = d.duty[w];
  }
  t.wheel_age_us = d.cycleUs ? (uint32_t)(nowUs - d.cycleUs) : 0xFFFFFFFFu;
  t.odom_x = d.odomX;
  t.odom_y = d.odomY;
  t.odom_yaw = d.odomYaw;
  t.odom_v = d.odomV;
  t.odom_w = d.odomW;
  t.odom_dist = d.odomDist;
  t.odom_resets = d.odomResets;
  t.imu_flags = (sn.imuOk ? IMU_OK : 0) | (sn.imuStationary ? IMU_STATIONARY : 0) | ((faults & F_TILT) ? IMU_TILT : 0);
  t.mag_flags = (sn.magOk ? MAG_OK : 0) | (sn.magDisturbed ? MAG_DISTURBED : 0) | (sn.magCalibrating ? MAG_CALIBRATING : 0);
  if (magR > 0) t.mag_flags |= MAG_CALIBRATED;

  // IMU: means over the time since the previous telemetry, from the integrals
  bool fresh = sn.imuUs && prevImuUs && sn.imuUs != prevImuUs;
  float span = fresh ? (sn.imuUs - prevImuUs) * 1e-6f : 0;
  for (int i = 0; i < 3; i++) {
    float gi = (i == 0 ? sn.gx : i == 1 ? sn.gy : sn.gz) * DEG_TO_RAD;
    float ai = (i == 0 ? sn.ax : i == 1 ? sn.ay : sn.az) * 9.80665f;
    t.gyro[i] = fresh ? (float)((sn.gyroInt[i] - prevGyro[i]) / span) : gi;
    t.accel[i] = fresh ? (float)((sn.accInt[i] - prevAcc[i]) / span) : ai;
    if (!sn.imuOk) { t.gyro[i] = NAN; t.accel[i] = NAN; }
    prevGyro[i] = sn.gyroInt[i];
    prevAcc[i] = sn.accInt[i];
    t.gyro_bias[i] = sn.gyroBias[i] * DEG_TO_RAD;
  }
  prevImuUs = sn.imuUs;
  t.roll = nanIf(!sn.imuOk, sn.roll * DEG_TO_RAD);
  t.pitch = nanIf(!sn.imuOk, sn.pitch * DEG_TO_RAD);
  t.yaw_gyro = (float)sn.gyroInt[2];
  t.imu_temp = sn.imuTemp;
  t.imu_samples = sn.imuSamples;
  t.imu_age_us = sn.imuUs ? (uint32_t)(nowUs - sn.imuUs) : 0xFFFFFFFFu;

  t.heading = nanIf(!sn.magOk, sn.heading * DEG_TO_RAD);
  t.mag_yaw_enu = sn.magOk ? wrapPi((float)M_PI / 2 - t.heading) : NAN;
  t.mag_h = nanIf(!sn.magOk, sn.magH);
  for (int i = 0; i < 3; i++) t.mag_raw[i] = nanIf(!sn.magOk, sn.magRaw[i]);
  t.mag_age_us = sn.magUs ? (uint32_t)(nowUs - sn.magUs) : 0xFFFFFFFFu;

  bool everFix = gn.ms != 0;
  bool fixFresh = gn.active && gn.fix > 0 && everFix && now - gn.ms < 3000;
  t.lat = everFix ? gn.lat : NAN;
  t.lon = everFix ? gn.lon : NAN;
  t.alt_msl = nanIf(!everFix, gn.alt);
  t.geoid_sep = everFix ? gn.geoidSep : NAN;
  t.gnss_speed = nanIf(!everFix, gn.speed);
  t.gnss_course = nanIf(!everFix, gn.course * DEG_TO_RAD);
  t.hdop = gn.hdop;
  t.fix_age_ms = everFix ? now - gn.ms : 0xFFFFFFFFu;
  t.fix_count = gn.fixCount;
  t.fix = fixFresh ? gn.fix : 0;
  t.sats = gn.sats;
  t.gnss_flags = (gn.running ? GNSS_ENABLED : 0) | (gn.active ? GNSS_DATA : 0) | (fixFresh ? GNSS_FIX_FRESH : 0) |
                 (gn.fenceSet ? GNSS_FENCE_SET : 0) | (gn.outside ? GNSS_OUTSIDE : 0) | (gn.homeSet ? GNSS_HOME_SET : 0);
  t.home_dist = gn.homeDist >= 0 ? gn.homeDist : NAN;

  t.vbat = nanIf(!sn.vbatValid, sn.vbat);
  t.current = nanIf(!sn.inaOk, sn.current);
  t.power = nanIf(!sn.inaOk, sn.power);
  t.soc = sy.soc < 0 ? NAN : sy.soc / 100.0f;
  t.used_ah = sy.usedMah / 1000.0f;
  t.used_wh = sy.usedWh;
  for (int i = 0; i < 4; i++) t.temps[i] = nanIf(!sn.tempOk[i], sn.temp[i]);
  t.cpu_temp = cpuTemp;

  t.aux_state = sy.auxState | (sy.precharge ? 0x100 : 0);
  t.aux_wanted = sy.auxWanted;
  t.exp_in = sn.expOk ? sn.expIn : 0;
  t.exp_out = sn.expOk ? sn.expOut : 0;
  for (int i = 0; i < 4; i++) t.an[i] = nanIf(!sn.anOk, sn.an[i]);

  t.free_heap = freeHeap;
  t.min_heap = minHeap;
  t.loop_late = d.loopLate;
  t.loop_max_us = d.loopPeriodMaxUs;
  t.rx_ok = rxOk;
  t.rx_bad = rxBad;
  t.last_reject = lastReject;
  t.subscribers = (uint8_t)subscriberCount(now);
  t.event_seq = events;
}

// ---- actions
static uint8_t doAction(const ActionPayload &a) {
  bool armed, test, sd;
  { Guard lk; armed = g.drv.armed; test = g.drv.testActive; sd = g.sys.shutdownActive; }
  switch (a.action) {
    case ACT_SHUTDOWN:
      if (sd) return ACK_REFUSED_STATE;
      { Guard lk; g.sys.shutdownRequest = true; }
      logEvent("power", "shutdown requested by the Pi");
      return ACK_STARTED;
    case ACT_RESTART:
      if (armed || test) return ACK_REFUSED_ARMED;
      return ACK_DONE;   // the restart itself happens after the answer is sent
    case ACT_BEEP: { Guard lk; g.sys.beepReq = true; } return ACK_DONE;
    case ACT_RESET_ODOM: { Guard lk; g.sys.odomResetReq = true; } return ACK_DONE;
    case ACT_SET_HOME: return gnssSetHere() ? ACK_DONE : ACK_REFUSED_STATE;
    case ACT_CLEAR_HOME: gnssClearHome(); return ACK_DONE;
    default: return ACK_UNKNOWN;
  }
}

// ---- receiving
static void takeCommand(const PacketResult &r, uint32_t now) {
  Guard lk;
  g.pi.valid = true;
  g.pi.ms = now;
  g.pi.seq = r.seq;
  g.pi.session = r.session;
  g.pi.mode = r.cmd.drive_mode;
  g.pi.left = r.cmd.left;
  g.pi.right = r.cmd.right;
  g.pi.flags = r.cmd.flags;
  uint16_t mask = r.cmd.aux_mask & g.cfg.auxPi & ~AUX_PROTECTED & 0x3F;
  g.sys.auxWanted = (g.sys.auxWanted & ~mask) | (r.cmd.aux_value & mask);
  uint16_t em = r.cmd.exp_mask & ~g.cfg.expDir;   // only pins set as outputs
  g.sys.expWanted = (g.sys.expWanted & ~em) | (r.cmd.exp_value & em);
}

static void sendNack(const IPAddress &ip, uint16_t port, const PacketResult &r, bool sign) {
  static uint32_t winMs = 0, inWin = 0;
  static uint16_t nackSeq = 0;
  uint32_t now = millis();
  if (now - winMs >= 1000) { winMs = now; inWin = 0; }
  if (++inWin > 2) return;
  NackPayload n = {};
  n.reason = r.reject;
  n.rej_type = r.type;
  n.rej_seq = r.seq;
  n.rej_session = r.session;
  memcpy(txBuf + sizeof(ProtoHeader), &n, sizeof(n));
  sendRaw(ip, port, MSG_NACK, sizeof(n), ++nackSeq, r.session, sign);
}

static const char *rejectName(uint8_t r) {
  static const char *N[] = {"ok", "length", "magic", "version", "CRC", "type", "signature (wrong UDP secret?)",
                            "replay (old sequence number)", "peer (not this ESP32 boot)", "value", "session 0"};
  return r < sizeof(N) / sizeof(N[0]) ? N[r] : "?";
}

static bool restartPending = false;

static void handlePacket(const uint8_t *buf, int n, const IPAddress &ip, uint16_t port) {
  uint32_t now = millis();
  int64_t rxUs = esp_timer_get_time();
  bool needKey = signingOn();
  PacketResult r = checkPacket(buf, n, needKey, bootId, now, replay, tagCheck, nullptr);
  if (r.reject) {
    rxBad++;
    lastReject = r.reject;
    if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u REJECTED %d bytes: %s", ip.toString().c_str(), port, n, rejectName(r.reject));
    if (r.reject != REJ_MAGIC && r.reject != REJ_LENGTH) sendNack(ip, port, r, needKey);
    return;
  }
  rxOk++;
  Subscriber &s = subscribe(ip, port, now, r.session);
  s.echoTime = r.timeUs;
  s.echoRx = rxUs;
  String whoS = ip.toString();
  const char *who = whoS.c_str();
  switch (r.type) {
    case MSG_CMD:
      takeCommand(r, now);
      if ((r.cmd.flags & CMD_SHUTDOWN_ACK) && r.peerOk) { Guard lk; g.pi.shutdownAck = true; }
      if (dbgActive(DBG_PI))
        dbgLine(DBG_PI, "%s:%u cmd seq %u %s L%+.3f R%+.3f %s%s%s aux %04X/%04X%s", who, port, r.seq,
                r.cmd.drive_mode == DRIVE_VELOCITY ? "m/s" : "norm", r.cmd.left, r.cmd.right,
                (r.cmd.flags & CMD_ENABLE) ? "EN" : "--", (r.cmd.flags & CMD_BRAKE) ? " BRAKE" : "",
                (r.cmd.flags & CMD_SHUTDOWN_ACK) ? " ACK" : "", r.cmd.aux_mask, r.cmd.aux_value, r.signedOk ? " signed" : "");
      break;
    case MSG_PING:
      if (r.ping.flags & PING_WANT_CONFIG) s.wantConfig = true;
      if (r.peerOk) {
        if (r.ping.flags & PING_SHUTDOWN_ACK) { Guard lk; g.pi.shutdownAck = true; }
        if (r.ping.unix_s) logSetTimeFrom(r.ping.unix_s, "the Pi");
      }
      if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u ping seq %u%s%s", who, port, r.seq,
                                     (r.ping.flags & PING_SHUTDOWN_ACK) ? " shutdown ACK" : "", r.peerOk ? "" : " (peer unknown)");
      break;
    case MSG_ACTION: {
      // a repeated action (the client didn't get our answer) is answered again, not done twice
      static uint32_t lastSession = 0, lastId = 0;
      static uint8_t lastAction = 0, lastResult = 0;
      uint8_t res;
      if (r.session == lastSession && r.act.action_id == lastId && r.act.action == lastAction) {
        res = lastResult;
      } else {
        res = doAction(r.act);
        lastSession = r.session;
        lastId = r.act.action_id;
        lastAction = r.act.action;
        lastResult = res;
        if (r.act.action == ACT_RESTART && res == ACK_DONE) restartPending = true;
      }
      AckPayload a = {};
      a.action_id = r.act.action_id;
      a.action = r.act.action;
      a.result = res;
      sendTo(s, MSG_ACK, a, needKey);
      if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u action %u id %lu -> %u", who, port, r.act.action,
                                     (unsigned long)r.act.action_id, res);
      break;
    }
  }
}

// ---- sending, once per telemetry cycle
static void linkCycle(uint32_t index, uint32_t periodUs, float cpuTemp) {
  static uint32_t lastCfgBuild = 0, evSent = 0, lastDbg = 0;
  uint32_t now = millis();
  bool sign = signingOn();
  int n = subscriberCount(now);

  // configuration: rebuilt every second; a change goes to everyone at once
  if (!lastCfgBuild || now - lastCfgBuild >= 1000) {
    lastCfgBuild = now;
    buildConfig(cfgNow);
    if (cfgNow.cfg_hash != cfgHashSent) {
      if (cfgHashSent) logEvent("pi", "configuration changed, sent to the clients");
      cfgHashSent = cfgNow.cfg_hash;
      for (auto &s : subs) s.wantConfig = true;
    }
  }

  // telemetry is built once, in place in the send buffer; per subscriber
  // only the echo fields and the header change. Everything else is sent after it.
  TelemPayload &t = *(TelemPayload *)(txBuf + sizeof(ProtoHeader));
  buildTelemetry(t, index, periodUs, cpuTemp, sign);
  uint8_t state = t.state;
  uint32_t inhibit = t.inhibit;
  for (auto &s : subs) {
    if (!alive(s, now)) continue;
    t.echo_time_us = s.echoTime;
    t.echo_rx_us = (uint64_t)s.echoRx;
    sendRaw(s.ip, s.port, MSG_TELEM, sizeof(TelemPayload), ++s.seq, s.session, sign);
  }
  for (auto &s : subs) {
    if (!alive(s, now)) continue;
    if (s.wantConfig || now - s.configMs >= PROTO_CONFIG_EVERY_MS) {
      s.wantConfig = false;
      s.configMs = now;
      sendTo(s, MSG_CONFIG, cfgNow, sign);
    }
  }

  // events, as they happen, while anyone listens
  uint32_t evNow = logEventCount();
  if (!n) {
    evSent = evNow;
  } else {
    if (evNow - evSent > 8) evSent = evNow - 8;
    while (evSent < evNow) {
      EventMsg e;
      evSent++;
      if (!logEventGet(evSent, e)) continue;
      EventPayload p = {};
      p.event_seq = evSent;
      p.uptime_ms = e.ms;
      p.unix_s = e.unix;
      strlcpy(p.type, e.type, sizeof(p.type));
      strlcpy(p.text, e.text, sizeof(p.text));
      for (auto &s : subs) if (alive(s, now)) sendTo(s, MSG_EVENT, p, sign);
    }
  }

  if (dbgActive(DBG_PI) && now - lastDbg >= 1000) {
    lastDbg = now;
    if (!n) dbgLine(DBG_PI, "no subscribers: nothing heard from a client in the last %u s", PROTO_SUB_TIMEOUT_MS / 1000);
    for (auto &s : subs)
      if (alive(s, now)) dbgLine(DBG_PI, "telemetry %u/s to %s:%u, session %08lX, state %s, inhibit %08lX", PROTO_TELEM_HZ,
                                 s.ip.toString().c_str(), s.port, (unsigned long)s.session, stateName(state),
                                 (unsigned long)inhibit);
  }
}

// ==================================================================== init ==
void netInit() {
  netMutex = xSemaphoreCreateMutex();
  loadSecret();
  do { bootId = esp_random(); } while (bootId == 0);
  { Guard lk; g.sys.bootId = bootId; }
  Network.onEvent(onNetEvent);
  Settings c;
  { Guard lk; c = g.cfg; }
  Network.begin();                     // network stack up even with both interfaces off
  if (diagEthOff()) {
    Con.println("Ethernet off (test switch or safe start)");
  } else {
    SPI.begin(ETH_SPI_SCK, ETH_SPI_MISO, ETH_SPI_MOSI);
    ETH.setHostname(c.hostname);
    if (!ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI, ETH_SPI_MHZ))
      Con.println("Ethernet init failed, check the W5500 pins in config.h");
  }
  applyEth(c);
  applyWifi(c);
}

static void clockCheck() {
  time_t t = time(nullptr);
  bool set = t > 1700000000;
  Guard lk;
  g.sys.clockSet = g.sys.clockSet || set;
}

// ==================================================================== task ==
void netTask(void *) {
  Settings c;
  { Guard lk; c = g.cfg; }
  applyMdns(c);
  applyUdp(c);
  uint32_t lastSlow = 0, telIndex = 0;
  int64_t lastTelUs = 0;
  float cpuTemp = temperatureRead();
  uint32_t lastTemp = millis();
  uint8_t buf[256];

  for (;;) {
    while (udp.parsePacket() > 0) {
      IPAddress ip = udp.remoteIP();
      uint16_t port = udp.remotePort();
      int n = udp.read(buf, sizeof(buf));
      handlePacket(buf, n, ip, port);
    }
    uint32_t now = millis();
    bool up = ETH.linkUp();
    {
      Guard lk;
      g.sys.ethUp = up;
      if (up) g.sys.faults &= ~F_ETH_DOWN; else g.sys.faults |= F_ETH_DOWN;
    }
    if (now - lastTemp >= 1000) { lastTemp = now; cpuTemp = temperatureRead(); }
    int64_t nowUs = esp_timer_get_time();
    if (!lastTelUs || nowUs - lastTelUs >= 1000000 / PROTO_TELEM_HZ) {
      uint32_t period = lastTelUs ? (uint32_t)(nowUs - lastTelUs) : 0;
      // keep the 20 ms grid; after a long stall start again from now
      lastTelUs = (lastTelUs && nowUs - lastTelUs < 3 * 1000000 / PROTO_TELEM_HZ) ? lastTelUs + 1000000 / PROTO_TELEM_HZ : nowUs;
      linkCycle(++telIndex, period, cpuTemp);
    }
    if (restartPending) {
      logEvent("power", "restart requested by the Pi");
      systemSaveNow();
      logFlush();
      vTaskDelay(pdMS_TO_TICKS(300));
      ESP.restart();
    }

    // ---- slower housekeeping, 4 Hz
    if (now - lastSlow >= 250) {
      lastSlow = now;
      if (applyPending) {
        applyPending = false;
        { Guard lk; c = g.cfg; }
        applyAll(c);
      }
      if (testing && (int32_t)(now - testUntil) >= 0) {
        Con.println("Network test time over, going back to the previous settings");
        netRevert();
      }
      { Guard lk; c = g.cfg; }
      bool joined = (c.wifiMode == 2 || c.wifiMode == 3) && WiFi.status() == WL_CONNECTED;
      // join with fallback: open the hotspot if joining takes too long, close it
      // again once joined and nobody is connected to it
      if (c.wifiMode == 3 && c.staSsid[0] && !diagWifiOff()) {
        if (!joined && !apUp && staStart && now - staStart > c.fallbackS * 1000UL) {
          Con.println("Wi-Fi join failed, opening the hotspot");
          startAp(c, WIFI_AP_STA);
          logEvent("network", "joining %s failed, hotspot opened", c.staSsid);
        } else if (joined && apUp && WiFi.softAPgetStationNum() == 0) {
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_STA);
          apUp = false;
        }
      }
      if (joined && !sntpStarted) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        sntpStarted = true;
      }
      bool wasUp;
      { Guard lk; wasUp = g.sys.wifiUp; g.sys.wifiUp = joined; }
      if (joined != wasUp) logEvent("network", joined ? "Wi-Fi joined %s" : "Wi-Fi left %s", c.staSsid);
      clockCheck();
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
