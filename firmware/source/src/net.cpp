// ============================================================================
//  Network task: core 0. Ethernet (W5500), UDP commands in, telemetry out.
// ============================================================================
#include <Arduino.h>
#include <SPI.h>
#include <ETH.h>
#include <NetworkUdp.h>
#include <WiFi.h>
#include "config.h"
#include "state.h"
#include "protocol.h"

static NetworkUDP udp;

struct Subscriber {
  IPAddress ip;
  uint16_t port = 0;
  uint32_t ms = 0;
};
static Subscriber subs[4];

static void onNetEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_CONNECTED:    Serial.println("Ethernet link up"); break;
    case ARDUINO_EVENT_ETH_GOT_IP:       Serial.printf("Ethernet IP %s\n", ETH.localIP().toString().c_str()); break;
    case ARDUINO_EVENT_ETH_DISCONNECTED: Serial.println("Ethernet link down"); break;
    default: break;
  }
}

void netInit() {
  Network.onEvent(onNetEvent);
  SPI.begin(ETH_SPI_SCK, ETH_SPI_MISO, ETH_SPI_MOSI);
  if (!ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI, ETH_SPI_MHZ))
    Serial.println("Ethernet init failed, check the W5500 pins in config.h");
  ETH.config(ROVER_IP, ROVER_GW, ROVER_MASK);

  // Wi-Fi hotspot: drive from a phone before there is a Pi or router.
  // Changes to its settings apply after a restart.
  Settings c;
  { Guard lk; c = g.cfg; }
  if (c.apEnabled) {
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
    if (WiFi.softAP(c.apSsid, c.apPass, AP_CHANNEL, 0, AP_MAX_CLIENTS))
      Serial.printf("Wi-Fi hotspot \"%s\" at %s\n", c.apSsid, WiFi.softAPIP().toString().c_str());
    else
      Serial.println("Wi-Fi hotspot failed to start");
  } else {
    WiFi.mode(WIFI_OFF);
  }
}

static void addSubscriber(const IPAddress &ip, uint16_t port, uint32_t now) {
  int slot = 0;
  for (int i = 0; i < 4; i++) {
    if (subs[i].port == port && subs[i].ip == ip) { subs[i].ms = now; return; }
    if (subs[i].ms < subs[slot].ms) slot = i;   // oldest or empty
  }
  subs[slot].ip = ip;
  subs[slot].port = port;
  subs[slot].ms = now;
}

static void handlePacket(const uint8_t *buf, int n, const IPAddress &ip, uint16_t port) {
  if (n < 6) return;
  uint16_t magic = buf[0] | (buf[1] << 8);
  if (magic != PROTO_MAGIC || buf[2] != PROTO_VERSION) return;
  if (crc16_ccitt(buf, n - 2) != (uint16_t)(buf[n - 2] | (buf[n - 1] << 8))) return;
  uint32_t now = millis();

  if (buf[3] == MSG_CMD && n == (int)sizeof(CmdPacket)) {
    CmdPacket p;
    memcpy(&p, buf, sizeof(p));
    Guard lk;
    g.pi.valid = true;
    g.pi.ms = now;
    g.pi.seq = p.seq;
    g.pi.left = p.left;
    g.pi.right = p.right;
    g.pi.flags = p.flags;
    if (p.flags & CMD_SHUTDOWN_ACK) g.pi.shutdownAck = true;
    uint16_t mask = p.aux_mask & AUX_PI_ALLOWED;
    g.sys.auxWanted = (g.sys.auxWanted & ~mask) | (p.aux_value & mask);
  } else if (buf[3] == MSG_PING && n == (int)sizeof(PingPacket)) {
    PingPacket p;
    memcpy(&p, buf, sizeof(p));
    if (p.flags & CMD_SHUTDOWN_ACK) { Guard lk; g.pi.shutdownAck = true; }
  } else {
    return;
  }
  addSubscriber(ip, port, now);
}

static int16_t clamp16(float v) {
  return (int16_t)constrain(lroundf(v), -32768L, 32767L);
}

static void sendTelemetry(uint16_t seq, uint32_t now) {
  SensorData sn;
  DriveData d;
  SysData sy;
  uint32_t faults, powered;
  uint16_t lastSeq;
  {
    Guard lk;
    sn = g.sens;
    d = g.drv;
    sy = g.sys;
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

  for (int i = 0; i < 4; i++) {
    if (subs[i].port == 0 || now - subs[i].ms > SUBSCRIBER_TIMEOUT_MS) continue;
    udp.beginPacket(subs[i].ip, subs[i].port);
    udp.write((const uint8_t *)&t, sizeof(t));
    udp.endPacket();
  }
}

void netTask(void *) {
  udp.begin(UDP_PORT);
  Serial.printf("UDP listening on port %d\n", UDP_PORT);
  uint32_t lastTel = 0;
  uint16_t seq = 0;
  uint8_t buf[64];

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
    if (now - lastTel >= 1000 / TELEMETRY_HZ) {
      lastTel = now;
      if (up) sendTelemetry(seq++, now);
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
