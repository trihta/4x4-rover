// ============================================================================
//  Network task: core 0. Ethernet (W5500), Wi-Fi, mDNS, internet time,
//  UDP commands in, telemetry out (protocol v2 and v3).
// ============================================================================
#include <Arduino.h>
#include <SPI.h>
#include <ETH.h>
#include <NetworkUdp.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_sntp.h>
#include <mbedtls/md.h>
#include "config.h"
#include "state.h"
#include "logstore.h"
#include "protocol.h"
#include "net.h"
#include "debug.h"

static NetworkUDP udp;
static uint16_t udpPortNow = 0;

struct Subscriber {
  IPAddress ip;
  uint16_t port = 0;
  uint32_t ms = 0;
  uint8_t version = PROTO_VERSION;
};
static Subscriber subs[4];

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
static uint16_t lastSignedSeq = 0;
static uint32_t lastSignedMs = 0;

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
  switch (c.wifiMode) {
    case 1: startAp(c, WIFI_AP); break;
    case 2:
    case 3:
      if (c.staSsid[0]) startSta(c, WIFI_STA);
      else if (c.wifiMode == 3) startAp(c, WIFI_AP);    // nothing to join: hotspot at once
      break;
    default: WiFi.mode(WIFI_OFF); Con.println("Wi-Fi off"); break;
  }
  if (c.wifiMode) WiFi.setTxPower(txPowerEnum(c.txPower));
}

static void applyEth(const Settings &c) {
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
static void addSubscriber(const IPAddress &ip, uint16_t port, uint32_t now, uint8_t version) {
  int slot = 0;
  for (int i = 0; i < 4; i++) {
    if (subs[i].port == port && subs[i].ip == ip) { subs[i].ms = now; subs[i].version = version; return; }
    if (subs[i].ms < subs[slot].ms) slot = i;   // oldest or empty
  }
  subs[slot].ip = ip;
  subs[slot].port = port;
  subs[slot].ms = now;
  subs[slot].version = version;
}

static void takeCommand(uint16_t seq, int16_t left, int16_t right, uint8_t flags, uint16_t auxMask, uint16_t auxValue,
                        uint32_t now) {
  Guard lk;
  g.pi.valid = true;
  g.pi.ms = now;
  g.pi.seq = seq;
  g.pi.left = left;
  g.pi.right = right;
  g.pi.flags = flags;
  if (flags & CMD_SHUTDOWN_ACK) g.pi.shutdownAck = true;
  uint16_t mask = auxMask & g.cfg.auxPi & ~AUX_PROTECTED;
  g.sys.auxWanted = (g.sys.auxWanted & ~mask) | (auxValue & mask);
}

#define REJECT(why) do { if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u REJECTED %d bytes: %s", ip.toString().c_str(), port, n, why); return; } while (0)

static void handlePacket(const uint8_t *buf, int n, const IPAddress &ip, uint16_t port, bool needKey) {
  if (n < 6) REJECT("too short");
  uint16_t magic = buf[0] | (buf[1] << 8);
  uint8_t ver = buf[2];
  if (magic != PROTO_MAGIC) REJECT("wrong magic");
  if (ver != PROTO_VERSION && ver != PROTO_V3) REJECT("unknown protocol version");
  if (crc16_ccitt(buf, n - 2) != (uint16_t)(buf[n - 2] | (buf[n - 1] << 8))) REJECT("bad CRC");
  uint32_t now = millis();
  if (ver == PROTO_VERSION && needKey) REJECT("version 2 not accepted: signed commands required");

  if (ver == PROTO_V3) {
    const uint8_t *tag;
    size_t body;
    uint16_t seq = buf[4] | (buf[5] << 8);
    if (buf[3] == MSG_CMD && n == (int)sizeof(CmdPacketV3)) { body = offsetof(CmdPacketV3, tag); tag = buf + body; }
    else if (buf[3] == MSG_PING && n == (int)sizeof(PingPacketV3)) { body = offsetof(PingPacketV3, tag); tag = buf + body; }
    else REJECT("wrong size for its type");
    if (needKey) {
      if (!tagOk(buf, body, tag)) REJECT("bad signature (wrong UDP secret?)");
      // replay guard: newer sequence number, or a new session after 2 s of silence
      bool fresh = (now - lastSignedMs > 2000) || (uint16_t)(seq - lastSignedSeq) - 1u < 32767u;
      if (!fresh) REJECT("old sequence number (replay?)");
      lastSignedSeq = seq;
      lastSignedMs = now;
    }
    if (buf[3] == MSG_CMD) {
      CmdPacketV3 p;
      memcpy(&p, buf, sizeof(p));
      takeCommand(p.seq, p.left, p.right, p.flags, p.aux_mask, p.aux_value, now);
      if (dbgActive(DBG_PI))
        dbgLine(DBG_PI, "%s:%u v3 cmd seq %u L%+5d R%+5d %s%s aux %04X/%04X%s", ip.toString().c_str(), port, p.seq, p.left,
                p.right, (p.flags & CMD_ENABLE) ? "EN" : "--", (p.flags & CMD_SHUTDOWN_ACK) ? " ACK" : "", p.aux_mask,
                p.aux_value, needKey ? " signed ok" : "");
    } else {
      PingPacketV3 p;
      memcpy(&p, buf, sizeof(p));
      if (p.flags & CMD_SHUTDOWN_ACK) { Guard lk; g.pi.shutdownAck = true; }
      if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u v3 ping seq %u%s", ip.toString().c_str(), port, p.seq,
                                     (p.flags & CMD_SHUTDOWN_ACK) ? " shutdown ACK" : "");
    }
    addSubscriber(ip, port, now, PROTO_V3);
    return;
  }

  if (buf[3] == MSG_CMD && n == (int)sizeof(CmdPacket)) {
    CmdPacket p;
    memcpy(&p, buf, sizeof(p));
    takeCommand(p.seq, p.left, p.right, p.flags, p.aux_mask, p.aux_value, now);
    if (dbgActive(DBG_PI))
      dbgLine(DBG_PI, "%s:%u v2 cmd seq %u L%+5d R%+5d %s%s aux %04X/%04X", ip.toString().c_str(), port, p.seq, p.left,
              p.right, (p.flags & CMD_ENABLE) ? "EN" : "--", (p.flags & CMD_SHUTDOWN_ACK) ? " ACK" : "", p.aux_mask, p.aux_value);
  } else if (buf[3] == MSG_PING && n == (int)sizeof(PingPacket)) {
    PingPacket p;
    memcpy(&p, buf, sizeof(p));
    if (p.flags & CMD_SHUTDOWN_ACK) { Guard lk; g.pi.shutdownAck = true; }
    if (dbgActive(DBG_PI)) dbgLine(DBG_PI, "%s:%u v2 ping seq %u%s", ip.toString().c_str(), port, p.seq,
                                   (p.flags & CMD_SHUTDOWN_ACK) ? " shutdown ACK" : "");
  } else {
    REJECT("wrong size for its type");
  }
  addSubscriber(ip, port, now, PROTO_VERSION);
}

static int16_t clamp16(float v) {
  return (int16_t)constrain(lroundf(v), -32768L, 32767L);
}

static void sendTelemetry(uint16_t seq, uint32_t now) {
  SensorData sn;
  DriveData d;
  SysData sy;
  GnssData gn;
  PadInput pad;
  uint32_t faults, powered;
  uint16_t lastSeq;
  {
    Guard lk;
    sn = g.sens;
    d = g.drv;
    sy = g.sys;
    gn = g.gnss;
    pad = g.pad;
    faults = allFaults(g);
    powered = g.stats.poweredS;
    lastSeq = g.pi.valid ? g.pi.seq : 0;
  }
  TelemPacket t;
  memset(&t, 0, sizeof(t));
  t.magic = PROTO_MAGIC;
  t.version = PROTO_VERSION;
  t.type = MSG_TELEM;
  t.seq = seq;
  t.state = d.state;
  t.mode = d.mode;
  t.src = d.src;
  t.flags = (d.armed ? TF_ARMED : 0) | (sy.shutdownActive ? TF_SHUTDOWN_REQ : 0) |
            (d.mode == MODE_STANDALONE ? TF_STANDALONE : 0);
  t.faults = faults;
  t.vbat_mv = (uint16_t)constrain(lroundf(sn.vbat * 1000), 0L, 65535L);
  t.current_ca = clamp16(sn.current * 100);
  t.soc = sy.soc < 0 ? 255 : (uint8_t)lroundf(sy.soc);
  for (int i = 0; i < 4; i++)
    t.temp[i] = sn.tempOk[i] ? (int8_t)constrain(lroundf(sn.temp[i]), -127L, 127L) : (int8_t)-128;
  t.roll_cd = clamp16(sn.roll * 100);
  t.pitch_cd = clamp16(sn.pitch * 100);
  t.accel_mg[0] = clamp16(sn.ax * 1000);
  t.accel_mg[1] = clamp16(sn.ay * 1000);
  t.accel_mg[2] = clamp16(sn.az * 1000);
  t.gyro_dds[0] = clamp16(sn.gx * 10);
  t.gyro_dds[1] = clamp16(sn.gy * 10);
  t.gyro_dds[2] = clamp16(sn.gz * 10);
  for (int w = 0; w < 4; w++) {
    int s = w < 2 ? 0 : 1;
    float sign = d.sideOut[s] < 0 ? -1.0f : 1.0f;
    t.out[w] = clamp16(sign * d.duty[w] * 1000);
    t.ticks[w] = d.ticks[w];
    t.pps[w] = clamp16(d.pps[w]);
  }
  t.aux_state = sy.auxState;
  t.uptime_ms = now;
  t.powered_s = powered;
  t.last_cmd_seq = lastSeq;
  t.crc = crc16_ccitt((const uint8_t *)&t, sizeof(t) - 2);

  TelemPacketV3 t3;
  memset(&t3, 0, sizeof(t3));
  memcpy(t3.v2, &t, sizeof(t3.v2));
  t3.v2[2] = PROTO_V3;
  t3.lat_e7 = (int32_t)llround(gn.lat * 1e7);
  t3.lon_e7 = (int32_t)llround(gn.lon * 1e7);
  t3.alt_dm = clamp16(gn.alt * 10);
  t3.speed_cms = (uint16_t)constrain(lroundf(gn.speed * 100), 0L, 65535L);
  t3.course_cd = (uint16_t)constrain(lroundf(gn.course * 100), 0L, 35999L);
  bool fresh = gn.active && now - gn.ms < 3000;
  t3.fix = fresh ? gn.fix : 0;
  t3.sats = gn.sats;
  t3.hdop_c = (uint16_t)constrain(lroundf(gn.hdop * 100), 0L, 65535L);
  t3.gnss_flags = (gn.fenceSet ? 1 : 0) | (gn.outside ? 2 : 0) | (gn.active ? 4 : 0);
  t3.pad = (pad.connected ? 1 : 0) | ((pad.buttons & PAD_LB) ? 2 : 0) | (pad.slow ? 4 : 0);
  t3.crc = crc16_ccitt((const uint8_t *)&t3, sizeof(t3) - 2);

  static uint32_t lastDbg = 0;
  bool report = dbgActive(DBG_PI) && now - lastDbg >= 1000;
  if (report) lastDbg = now;
  int sent = 0;
  for (int i = 0; i < 4; i++) {
    if (subs[i].port == 0 || now - subs[i].ms > SUBSCRIBER_TIMEOUT_MS) continue;
    sent++;
    if (report) dbgLine(DBG_PI, "telemetry %u/s to %s:%u (v%u), state %s, armed %d", TELEMETRY_HZ, subs[i].ip.toString().c_str(),
                        subs[i].port, subs[i].version, stateName(d.state), d.armed);
    udp.beginPacket(subs[i].ip, subs[i].port);
    if (subs[i].version == PROTO_V3) udp.write((const uint8_t *)&t3, sizeof(t3));
    else udp.write((const uint8_t *)&t, sizeof(t));
    udp.endPacket();
  }
  if (report && !sent) dbgLine(DBG_PI, "no subscribers: nothing heard from the Pi in the last %u s", SUBSCRIBER_TIMEOUT_MS / 1000);
}

// ==================================================================== init ==
void netInit() {
  netMutex = xSemaphoreCreateMutex();
  loadSecret();
  Network.onEvent(onNetEvent);
  Settings c;
  { Guard lk; c = g.cfg; }
  SPI.begin(ETH_SPI_SCK, ETH_SPI_MISO, ETH_SPI_MOSI);
  ETH.setHostname(c.hostname);
  if (!ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI, ETH_SPI_MHZ))
    Con.println("Ethernet init failed, check the W5500 pins in config.h");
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
  uint32_t lastTel = 0, lastSlow = 0;
  uint16_t seq = 0;
  uint8_t buf[64];

  for (;;) {
    while (udp.parsePacket() > 0) {
      IPAddress ip = udp.remoteIP();
      uint16_t port = udp.remotePort();
      int n = udp.read(buf, sizeof(buf));
      bool needKey;
      { Guard lk; needKey = g.cfg.udpKey; }
      handlePacket(buf, n, ip, port, needKey);
    }
    uint32_t now = millis();
    bool up = ETH.linkUp();
    {
      Guard lk;
      g.sys.ethUp = up;
      if (up) g.sys.faults &= ~F_ETH_DOWN; else g.sys.faults |= F_ETH_DOWN;
    }
    if (now - lastTel >= 1000 / TELEMETRY_HZ) {
      lastTel = now;
      sendTelemetry(seq++, now);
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
      if (c.wifiMode == 3 && c.staSsid[0]) {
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
