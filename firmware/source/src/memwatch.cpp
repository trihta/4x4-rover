#include "memwatch.h"
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "logstore.h"
#include "state.h"

static const int N = 8;
struct Mark { uint32_t bytes, s; char at[40]; };
static Mark marks[N];
static int count = 0;            // marks stored (oldest dropped after N)
static uint32_t lastMin = UINT32_MAX;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

bool memDropped() {
  return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) + 1024 <= lastMin;
}

void memMark(const char *where) {
  uint32_t m = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  bool add = false;
  portENTER_CRITICAL(&mux);
  if (lastMin == UINT32_MAX || m + 1024 <= lastMin) {
    lastMin = m;
    Mark &k = marks[count % N];
    k.bytes = m;
    k.s = millis() / 1000;
    strlcpy(k.at, where ? where : "?", sizeof(k.at));
    count++;
    add = true;
  }
  portEXIT_CRITICAL(&mux);
  if (add) Con.printf("RAM: lowest free now %.1f KB, reached during %s (free now %.1f KB)\n", m / 1024.0f, where,
                      heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024.0f);
}

void memMarkf(const char *fmt, ...) {
  char b[40];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  memMark(b);
}

String memMarksJson() {
  Mark copy[N];
  int n;
  portENTER_CRITICAL(&mux);
  n = count;
  memcpy(copy, marks, sizeof(copy));
  portEXIT_CRITICAL(&mux);
  String o = "[";
  int first = n > N ? n - N : 0;
  for (int i = first; i < n; i++) {
    const Mark &k = copy[i % N];
    char b[96];
    String at = k.at;
    at.replace("\\", "/");
    at.replace("\"", "'");
    snprintf(b, sizeof(b), "%s{\"kb\":%.1f,\"s\":%lu,\"at\":\"", i > first ? "," : "", k.bytes / 1024.0f, (unsigned long)k.s);
    o += b;
    o += at;
    o += "\"}";
  }
  return o + "]";
}

void memCheckStacks() {
  static const char *ours[] = {"control", "sensors", "net", "system", "log", "gnss", "pad", "web", "ws", "console"};
  static uint16_t warned = 0;
  for (int i = 0; i < (int)(sizeof(ours) / sizeof(ours[0])); i++) {
    if (warned & (1 << i)) continue;
    TaskHandle_t h = xTaskGetHandle(ours[i]);
    if (!h) continue;
    UBaseType_t free = uxTaskGetStackHighWaterMark(h);
    if (free < 512) {
      warned |= 1 << i;
      Con.printf("Warning: task %s has used its stack to within %u bytes\n", ours[i], (unsigned)free);
      logEvent("stack", "task %s stack within %u bytes of its end", ours[i], (unsigned)free);
    }
  }
}
