// ============================================================================
//  WebSocket task: core 0, lowest priority. Pushes /api/status JSON 10 times
//  a second to up to 3 clients. Minimal server: text frames out, incoming
//  frames are only checked for close and ping.
// ============================================================================
#include <Arduino.h>
#include <NetworkServer.h>
#include <NetworkClient.h>
#include <mbedtls/sha1.h>
#include <mbedtls/base64.h>
#include "config.h"
#include "state.h"
#include "memwatch.h"
#include "keys.h"
#include "ws.h"

String statusJson();   // web.cpp
bool accessOpen();     // web.cpp

static NetworkServer wsServer(WS_PORT);
struct Token { char t[17]; uint32_t ms; };
static Token tokens[4];
static portMUX_TYPE tokMux = portMUX_INITIALIZER_UNLOCKED;

String wsNewToken() {
  static const char A[] = "abcdefghijkmnpqrstuvwxyz23456789";
  char t[17];
  for (int i = 0; i < 16; i++) t[i] = A[esp_random() % (sizeof(A) - 1)];
  t[16] = 0;
  portENTER_CRITICAL(&tokMux);
  int slot = 0;
  for (int i = 1; i < 4; i++) if (tokens[i].ms < tokens[slot].ms) slot = i;
  strlcpy(tokens[slot].t, t, 17);
  tokens[slot].ms = millis() | 1;
  portEXIT_CRITICAL(&tokMux);
  return t;
}

static bool takeToken(const String &t) {
  bool ok = false;
  portENTER_CRITICAL(&tokMux);
  for (auto &k : tokens) {
    if (k.ms && t.length() == 16 && t == k.t && millis() - k.ms < 60000) { ok = true; k.ms = 0; k.t[0] = 0; }
  }
  portEXIT_CRITICAL(&tokMux);
  return ok;
}

struct WsClient { NetworkClient c; bool open = false; };
static WsClient clients[3];

static bool handshake(NetworkClient &c) {
  uint32_t t0 = millis();
  String req;
  while (c.connected() && millis() - t0 < 1500) {
    while (c.available()) {
      req += (char)c.read();
      if (req.endsWith("\r\n\r\n")) goto done;
      if (req.length() > 2048) return false;
    }
    delay(2);
  }
  return false;
done:
  int k = req.indexOf("Sec-WebSocket-Key:");
  if (k < 0) k = req.indexOf("sec-websocket-key:");
  if (k < 0 || !req.startsWith("GET /ws")) return false;
  int e = req.indexOf("\r\n", k);
  String key = req.substring(k + 18, e);
  key.trim();
  // access: token from /api/ws-token, an API key, or open access
  int tq = req.indexOf("token=");
  int kq = req.indexOf("key=");
  bool allowed = accessOpen();
  if (!allowed && tq > 0) {
    int end = req.indexOf(' ', tq);
    int amp = req.indexOf('&', tq);
    if (amp > 0 && amp < end) end = amp;
    allowed = takeToken(req.substring(tq + 6, end));
  }
  if (!allowed && kq > 0) {
    int end = req.indexOf(' ', kq);
    int amp = req.indexOf('&', kq);
    if (amp > 0 && amp < end) end = amp;
    allowed = keysCheck(req.substring(kq + 4, end).c_str()) >= LVL_READ;
  }
  if (!allowed) {
    c.print("HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n");
    return false;
  }
  String acc = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t sha[20];
  mbedtls_sha1((const unsigned char *)acc.c_str(), acc.length(), sha);
  unsigned char b64[40];
  size_t olen = 0;
  mbedtls_base64_encode(b64, sizeof(b64), &olen, sha, 20);
  b64[olen] = 0;
  c.printf("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
           (const char *)b64);
  return true;
}

static bool sendText(NetworkClient &c, const String &s) {
  uint8_t h[4];
  size_t n = s.length(), hl;
  h[0] = 0x81;
  if (n < 126) { h[1] = n; hl = 2; }
  else { h[1] = 126; h[2] = n >> 8; h[3] = n & 0xFF; hl = 4; }
  if (c.write(h, hl) != hl) return false;
  return c.write((const uint8_t *)s.c_str(), n) == n;
}

// Reads whatever the client sent; returns false on close or a bad frame.
static bool pump(NetworkClient &c) {
  while (c.available() >= 2) {
    uint8_t b0 = c.read(), b1 = c.read();
    uint8_t op = b0 & 0x0F;
    uint64_t len = b1 & 0x7F;
    if (len == 126) { int hi = c.read(); int lo = c.read(); len = ((hi & 0xFF) << 8) | (lo & 0xFF); }
    else if (len == 127) { return false; }
    uint8_t mask[4] = {0, 0, 0, 0};
    if (b1 & 0x80) for (int i = 0; i < 4; i++) mask[i] = c.read();
    uint8_t payload[125];
    size_t keep = len < sizeof(payload) ? len : sizeof(payload);
    for (uint64_t i = 0; i < len; i++) {
      int v = c.read();
      if (v < 0) return false;
      if (i < keep) payload[i] = (uint8_t)v ^ mask[i % 4];
    }
    if (op == 0x8) return false;                       // close
    if (op == 0x9) {                                   // ping -> pong
      uint8_t h[2] = {0x8A, (uint8_t)keep};
      c.write(h, 2);
      c.write(payload, keep);
    }
  }
  return true;
}

void wsTask(void *) {
  wsServer.begin();
  uint32_t lastPush = 0;
  for (;;) {
    NetworkClient nc = wsServer.accept();
    if (nc) {
      int slot = -1;
      for (int i = 0; i < 3; i++) if (!clients[i].open) { slot = i; break; }
      if (slot >= 0 && handshake(nc)) {
        clients[slot].c = nc;
        clients[slot].open = true;
        memMark("WebSocket connect");
      } else {
        nc.stop();
      }
    }
    uint32_t now = millis();
    bool any = false;
    for (auto &w : clients) {
      if (!w.open) continue;
      if (!w.c.connected() || !pump(w.c)) { w.c.stop(); w.open = false; continue; }
      any = true;
    }
    if (any && now - lastPush >= 100) {
      lastPush = now;
      String s = statusJson();
      for (auto &w : clients)
        if (w.open && !sendText(w.c, s)) { w.c.stop(); w.open = false; }
      memMark("WebSocket status push");
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
