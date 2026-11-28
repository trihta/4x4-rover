#include "keys.h"
#include <Preferences.h>
#include <mbedtls/sha256.h>
#include "state.h"
#include "settings.h"

struct ApiKey {
  char name[16];
  uint8_t level;          // LVL_*, 0 = empty slot
  uint8_t hash[32];
  uint32_t created;       // unix time, or 0 if the clock wasn't set
  uint32_t createdPowered;
};
static const int MAX_KEYS = 8;
static ApiKey keys[MAX_KEYS];
static uint32_t lastUsed[MAX_KEYS];   // millis, since power-up only
static SemaphoreHandle_t keyMutex = nullptr;

const char *levelName(uint8_t l) {
  static const char *n[] = {"none", "read", "drive", "admin"};
  return l < 4 ? n[l] : "?";
}

static void save() {
  Preferences p;
  if (p.begin("keys", false)) { p.putBytes("k", keys, sizeof(keys)); p.end(); }
}

void keysInit() {
  keyMutex = xSemaphoreCreateMutex();
  memset(keys, 0, sizeof(keys));
  Preferences p;
  if (p.begin("keys", true)) {
    if (p.getBytesLength("k") == sizeof(keys)) p.getBytes("k", keys, sizeof(keys));
    p.end();
  }
  for (auto &k : keys) { k.name[15] = 0; if (k.level > LVL_ADMIN) k.level = 0; }
}

int keysCount() {
  int n = 0;
  for (auto &k : keys) if (k.level) n++;
  return n;
}

static void sha(const char *s, uint8_t out[32]) {
  mbedtls_sha256((const unsigned char *)s, strlen(s), out, 0);
}

uint8_t keysCheck(const char *key) {
  if (!key || strlen(key) < 16) return LVL_NONE;
  uint8_t h[32];
  sha(key, h);
  uint8_t lvl = LVL_NONE;
  xSemaphoreTake(keyMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_KEYS; i++) {
    if (!keys[i].level) continue;
    uint8_t diff = 0;
    for (int b = 0; b < 32; b++) diff |= h[b] ^ keys[i].hash[b];
    if (!diff) { lvl = keys[i].level; lastUsed[i] = millis(); break; }
  }
  xSemaphoreGive(keyMutex);
  return lvl;
}

String keysCreate(const char *name, uint8_t level) {
  if (level < LVL_READ || level > LVL_ADMIN) return "";
  static const char A[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789";
  char key[33];
  for (int i = 0; i < 32; i++) key[i] = A[esp_random() % (sizeof(A) - 1)];
  key[32] = 0;
  xSemaphoreTake(keyMutex, portMAX_DELAY);
  int slot = -1;
  for (int i = 0; i < MAX_KEYS; i++) if (!keys[i].level) { slot = i; break; }
  if (slot < 0) { xSemaphoreGive(keyMutex); return ""; }
  ApiKey &k = keys[slot];
  memset(&k, 0, sizeof(k));
  size_t n = 0;
  for (const char *c = name; *c && n < 15; c++)
    if (isalnum((unsigned char)*c) || *c == '-' || *c == '_' || *c == ' ') k.name[n++] = *c;
  if (!n) strlcpy(k.name, "key", sizeof(k.name));
  k.level = level;
  sha(key, k.hash);
  time_t t = time(nullptr);
  k.created = t > 1700000000 ? (uint32_t)t : 0;
  k.createdPowered = g.stats.poweredS;
  lastUsed[slot] = 0;
  save();
  xSemaphoreGive(keyMutex);
  logEvent("access", "API key \"%s\" created (%s)", k.name, levelName(level));
  return key;
}

bool keysDelete(int index) {
  if (index < 0 || index >= MAX_KEYS) return false;
  xSemaphoreTake(keyMutex, portMAX_DELAY);
  bool had = keys[index].level != 0;
  char name[16];
  strlcpy(name, keys[index].name, sizeof(name));
  memset(&keys[index], 0, sizeof(ApiKey));
  if (had) save();
  xSemaphoreGive(keyMutex);
  if (had) logEvent("access", "API key \"%s\" deleted", name);
  return had;
}

void keysDeleteAll() {
  xSemaphoreTake(keyMutex, portMAX_DELAY);
  memset(keys, 0, sizeof(keys));
  save();
  xSemaphoreGive(keyMutex);
  logEvent("access", "all API keys deleted");
}

String keysJson() {
  String o = "[";
  bool first = true;
  uint32_t now = millis();
  xSemaphoreTake(keyMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_KEYS; i++) {
    if (!keys[i].level) continue;
    if (!first) o += ',';
    first = false;
    o += "{\"i\":" + String(i) + ",\"name\":\"" + jsonEsc(keys[i].name) + "\",\"level\":\"" + levelName(keys[i].level) +
         "\",\"created\":" + String(keys[i].created) + ",\"createdPowered\":" + String(keys[i].createdPowered) +
         ",\"usedAgo\":" + (lastUsed[i] ? String((now - lastUsed[i]) / 1000) : String("null")) + "}";
  }
  xSemaphoreGive(keyMutex);
  return o + "]";
}
