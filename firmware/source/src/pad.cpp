// ============================================================================
//  Gamepad task: core 0, low priority. Xbox Wireless Controller (BLE HID).
//
//  Controls (Standalone mode): left stick throttle, right stick steering,
//  hold LB to drive (dead-man), A held 1 s arms, B disarms, X light bar,
//  Y slow mode, RT boost above the normal speed limit.
//  The link is the heartbeat: the connection is set up with a 400 ms
//  supervision timeout (the pad may raise it to 600 ms at most), so a lost
//  pad shows as disconnected within about half a second and the control task
//  stops the rover.
// ============================================================================
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include "config.h"
#include "state.h"
#include "memwatch.h"
#include "settings.h"
#include "logstore.h"
#include "pad.h"

static NimBLEClient *client = nullptr;
static NimBLEAddress paired;
static bool havePaired = false;
static volatile bool pairing = false;
static uint32_t pairUntil = 0;
static const NimBLEAdvertisedDevice *found = nullptr;
static volatile bool foundReady = false;
static volatile bool connected = false;
static NimBLERemoteCharacteristic *outReport = nullptr;
static char status[48] = "off";
static bool bleUp = false;              // Bluetooth runs only while a pad is paired or being paired
static volatile bool forgetReq = false;

// Xbox BLE input report (16 bytes): LX, LY, RX, RY (uint16, 0..65535),
// LT, RT (uint16, 0..1023), d-pad, buttons A B - X Y - LB RB, then
// - - View Menu Xbox LS RS -, then Share.
static uint32_t prevButtons = 0;
static uint32_t aDownSince = 0;
static bool aFired = false;

static void onReport(NimBLERemoteCharacteristic *, uint8_t *d, size_t n, bool) {
  if (n < 16) return;
  auto axis = [&](int i) { return ((int)(d[i] | (d[i + 1] << 8)) - 32768) / 32768.0f; };
  auto trig = [&](int i) { return (d[i] | (d[i + 1] << 8)) / 1023.0f; };
  uint32_t b = 0;
  uint8_t b1 = d[13], b2 = d[14], b3 = d[15];
  if (b1 & 0x01) b |= PAD_A;
  if (b1 & 0x02) b |= PAD_B;
  if (b1 & 0x08) b |= PAD_X;
  if (b1 & 0x10) b |= PAD_Y;
  if (b1 & 0x40) b |= PAD_LB;
  if (b1 & 0x80) b |= PAD_RB;
  if (b2 & 0x04) b |= PAD_VIEW;
  if (b2 & 0x08) b |= PAD_MENU;
  if (b2 & 0x10) b |= PAD_XBOX;
  if (b2 & 0x20) b |= PAD_LS;
  if (b2 & 0x40) b |= PAD_RS;
  if (b3 & 0x01) b |= PAD_SHARE;
  uint32_t pressed = b & ~prevButtons;
  uint32_t now = millis();
  Guard lk;
  PadInput &p = g.pad;
  p.lx = axis(0);
  p.ly = -axis(2);            // stick up = forward
  p.rx = axis(4);
  p.ry = -axis(6);
  p.lt = trig(8);
  p.rt = trig(10);
  p.buttons = b;
  p.ms = now;
  if (b & PAD_A) {
    if (!(prevButtons & PAD_A)) { aDownSince = now; aFired = false; }
    else if (!aFired && now - aDownSince >= 1000) { p.armEvent = 1; aFired = true; }
  }
  if (pressed & PAD_B) p.armEvent = 2;
  if (pressed & PAD_Y) p.slow = !p.slow;
  if (pressed & PAD_X) g.sys.auxWanted ^= (1 << AUX_LIGHT);
  prevButtons = b;
}

static void rumble(uint8_t power, uint8_t tenMs) {
  if (!connected || !outReport) return;
  uint8_t r[8] = {0x0F, 0, 0, power, power, tenMs, 0, 0};   // all motors, on time, no repeat
  outReport->writeValue(r, sizeof(r), false);
}

class ClientCB : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient *) override { strlcpy(status, "connecting", sizeof(status)); }
  // The pad may ask for slower connection settings. Accept only a supervision
  // timeout up to 600 ms, so a lost pad is still noticed within about half a second.
  bool onConnParamsUpdateRequest(NimBLEClient *, const ble_gap_upd_params *p) override {
    return p->supervision_timeout <= 60;
  }
  void onDisconnect(NimBLEClient *, int reason) override {
    connected = false;
    outReport = nullptr;
    strlcpy(status, "disconnected", sizeof(status));
    Guard lk;
    g.pad.connected = false;
    g.pad.buttons = 0;
    g.pad.lx = g.pad.ly = g.pad.rx = g.pad.ry = g.pad.lt = g.pad.rt = 0;
  }
};
static ClientCB clientCb;

class ScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *dev) override {
    if (foundReady) return;
    if (havePaired && !pairing) {
      if (dev->getAddress() == paired || NimBLEDevice::isBonded(dev->getAddress())) {
        found = dev;
        foundReady = true;
        NimBLEDevice::getScan()->stop();
      }
      return;
    }
    if (!pairing) return;
    std::string name = dev->getName();
    bool gamepad = dev->getAppearance() == 0x03C4 || name.find("Xbox") != std::string::npos;
    if (gamepad && dev->isAdvertisingService(NimBLEUUID((uint16_t)0x1812))) {
      found = dev;
      foundReady = true;
      NimBLEDevice::getScan()->stop();
    }
  }
};
static ScanCB scanCb;

static bool connectTo(const NimBLEAdvertisedDevice *dev) {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCb, false);
  }
  // 15 ms interval, no latency, 400 ms supervision timeout
  client->setConnectionParams(12, 12, 0, 40);
  client->setConnectTimeout(5000);
  if (!client->connect(dev, false)) { strlcpy(status, "connect failed", sizeof(status)); return false; }
  if (!client->secureConnection()) {
    strlcpy(status, "pairing refused", sizeof(status));
    client->disconnect();
    return false;
  }
  NimBLERemoteService *hid = client->getService(NimBLEUUID((uint16_t)0x1812));
  if (!hid) { client->disconnect(); strlcpy(status, "no HID service", sizeof(status)); return false; }
  bool sub = false;
  outReport = nullptr;
  for (auto *ch : hid->getCharacteristics(true)) {
    if (ch->getUUID() != NimBLEUUID((uint16_t)0x2A4D)) continue;
    if (ch->canNotify() && ch->subscribe(true, onReport)) sub = true;
    if (ch->canWrite() || ch->canWriteNoResponse()) outReport = ch;
  }
  if (!sub) { client->disconnect(); strlcpy(status, "no input report", sizeof(status)); return false; }
  uint8_t batt = 255;
  NimBLERemoteService *bs = client->getService(NimBLEUUID((uint16_t)0x180F));
  if (bs) {
    NimBLERemoteCharacteristic *bc = bs->getCharacteristic(NimBLEUUID((uint16_t)0x2A19));
    if (bc && bc->canRead()) { std::string v = bc->readValue(); if (v.size()) batt = (uint8_t)v[0]; }
  }
  std::string name = dev->getName();
  connected = true;
  strlcpy(status, "connected", sizeof(status));
  {
    Guard lk;
    g.pad.connected = true;
    g.pad.ms = millis();
    g.pad.battery = batt;
    strlcpy(g.pad.name, name.size() ? name.c_str() : "Xbox controller", sizeof(g.pad.name));
  }
  return true;
}

static void savePaired(const NimBLEAddress &a) {
  paired = a;
  havePaired = true;
  Preferences p;
  if (p.begin("pad", false)) { p.putString("addr", a.toString().c_str()); p.putUChar("type", a.getType()); p.end(); }
}

void padPairStart() {
  pairing = true;
  pairUntil = millis() + 30000;
  strlcpy(status, "pairing: hold the pad's pair button", sizeof(status));
  logEvent("gamepad", "pairing started");
}

void padForget() {
  forgetReq = true;            // done by the pad task, which owns Bluetooth
  strlcpy(status, "forgetting", sizeof(status));
}

static void bleStart() {
  if (bleUp) return;
  NimBLEDevice::init("Rover");
  NimBLEDevice::setSecurityAuth(true, false, true);    // bond, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCb, false);
  scan->setActiveScan(true);
  scan->setInterval(97);
  scan->setWindow(37);
  bleUp = true;
  memMark("Bluetooth start");
  Con.printf("Bluetooth started, free internal RAM %u bytes\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

// Bluetooth off again: gives its internal RAM back to Wi-Fi and the rest.
static void bleStop() {
  if (!bleUp) return;
  NimBLEScan *scan = NimBLEDevice::getScan();
  if (scan->isScanning()) scan->stop();
  if (client && connected) client->disconnect();
  client = nullptr;
  found = nullptr;
  foundReady = false;
  NimBLEDevice::deinit(true);
  bleUp = false;
  Con.printf("Bluetooth stopped, free internal RAM %u bytes\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

String padJson() {
  PadInput pd;
  bool en;
  { Guard lk; pd = g.pad; en = g.cfg.padEnabled; }
  String o = "{\"enabled\":" + String(en ? "true" : "false") + ",\"paired\":" + String(havePaired ? "true" : "false") +
             ",\"address\":\"" + String(havePaired ? paired.toString().c_str() : "") + "\",\"pairing\":" +
             String(pairing ? "true" : "false") + ",\"status\":\"" + status + "\",\"connected\":" +
             String(pd.connected ? "true" : "false") + ",\"name\":\"" + jsonEsc(pd.name) + "\",\"battery\":" +
             (pd.battery == 255 ? String("null") : String(pd.battery)) + ",\"slow\":" + String(pd.slow ? "true" : "false") +
             ",\"deadman\":" + String((pd.buttons & PAD_LB) ? "true" : "false") + "}";
  return o;
}

void padInit() {}

void padTask(void *) {
  bool en;
  { Guard lk; en = g.cfg.padEnabled; }
  if (!en) { strlcpy(status, "off in settings", sizeof(status)); vTaskDelete(nullptr); return; }
  Preferences p;
  if (p.begin("pad", true)) {
    String a = p.getString("addr", "");
    uint8_t t = p.getUChar("type", 0);
    p.end();
    if (a.length()) { paired = NimBLEAddress(std::string(a.c_str()), t); havePaired = true; }
  }
  strlcpy(status, havePaired ? "waiting for the pad" : "not paired (Bluetooth off)", sizeof(status));
  uint32_t lastFault = 0;
  bool prevArmed = false;

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(100));
    uint32_t now = millis();
    if (forgetReq) {
      forgetReq = false;
      pairing = false;
      bleStart();                              // bonds can only be deleted with Bluetooth running
      NimBLEDevice::deleteAllBonds();
      havePaired = false;
      Preferences pf;
      if (pf.begin("pad", false)) { pf.clear(); pf.end(); }
      bleStop();
      strlcpy(status, "not paired (Bluetooth off)", sizeof(status));
      logEvent("gamepad", "paired pad forgotten, Bluetooth off");
      continue;
    }
    if (pairing && (int32_t)(now - pairUntil) > 0) {
      pairing = false;
      if (!havePaired) bleStop();              // nothing paired: Bluetooth off again
      strlcpy(status, havePaired ? "waiting for the pad" : "not paired (Bluetooth off)", sizeof(status));
    }
    if ((pairing || havePaired) && !bleUp) bleStart();
    if (!bleUp) continue;
    NimBLEScan *scan = NimBLEDevice::getScan();
    if (!connected && (pairing || havePaired)) {
      if (foundReady && found) {
        bool wasPairing = pairing;
        if (connectTo(found)) {
          if (wasPairing) {
            savePaired(found->getAddress());
            pairing = false;
            logEvent("gamepad", "paired %s", found->getAddress().toString().c_str());
          }
          rumble(40, 20);
        }
        foundReady = false;
        found = nullptr;
      } else if (!scan->isScanning()) {
        scan->start(5000, false, true);
      }
    }
    // feedback: rumble on arming and on new faults while armed
    if (connected) {
      DriveData d;
      uint32_t f;
      { Guard lk; d = g.drv; f = allFaults(g); }
      bool armedPad = d.armed && d.src == SRC_PAD;
      if (armedPad && !prevArmed) rumble(30, 15);
      const uint32_t warn = F_BAT_WARN | F_BAT_CUTOFF | F_TEMP_WARN | F_TEMP_LIMIT | F_GEOFENCE | F_ESTOP | F_TILT;
      if (armedPad && (f & warn) && now - lastFault > 5000) { rumble(80, 40); lastFault = now; }
      prevArmed = armedPad;
    }
  }
}
