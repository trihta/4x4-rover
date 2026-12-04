#include "sysinfo.h"
#include <esp_heap_caps.h>
#include "memwatch.h"
#include <esp_chip_info.h>
#include <esp_core_dump.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_flash.h>
#include <esp_mac.h>
#include <esp_idf_version.h>
#include "config.h"
#include "state.h"
#include "settings.h"

// Stack sizes we gave our own tasks (FreeRTOS only reports what is left)
static const struct { const char *name; uint32_t size; } OUR_TASKS[] = {
  {"control", 5120}, {"sensors", 5632}, {"net", 6144}, {"system", 6144}, {"log", 8192}, {"gnss", 4096},
  {"pad", 8192}, {"web", 9216}, {"ws", 5120}, {"console", 4096},
};

struct Prev { TaskHandle_t h; uint32_t run; };
static Prev prev[40];
static int prevN = 0;
static uint32_t prevTotal = 0;
static SemaphoreHandle_t mtx = nullptr;

static const char *resetText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brown-out (supply dipped)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_EXT: return "reset pin";
    case ESP_RST_USB: return "USB";
    default: return "unknown";
  }
}

static const char *stateText(eTaskState s) {
  switch (s) {
    case eRunning: return "running";
    case eReady: return "ready";
    case eBlocked: return "waiting";
    case eSuspended: return "suspended";
    case eDeleted: return "deleted";
    default: return "?";
  }
}

String sysInfoJson() {
  if (!mtx) mtx = xSemaphoreCreateMutex();
  xSemaphoreTake(mtx, portMAX_DELAY);
  UBaseType_t n = uxTaskGetNumberOfTasks() + 4;
  TaskStatus_t *ts = (TaskStatus_t *)malloc(sizeof(TaskStatus_t) * n);
  uint32_t total = 0;
  if (ts) n = uxTaskGetSystemState(ts, n, &total);
  else n = 0;
  uint32_t dTotal = total - prevTotal;     // run-time clock is microseconds (esp_timer)
  bool havePrev = prevTotal != 0 && dTotal > 0;

  // per-core idle -> load
  float load[2] = {-1, -1};
  String tasks = "[";
  for (UBaseType_t i = 0; i < n; i++) {
    const TaskStatus_t &t = ts[i];
    uint32_t dRun = t.ulRunTimeCounter;
    bool found = false;
    for (int k = 0; k < prevN; k++) if (prev[k].h == t.xHandle) { dRun = t.ulRunTimeCounter - prev[k].run; found = true; break; }
    float pct = (havePrev && found) ? 100.0f * dRun / dTotal : (total ? 100.0f * t.ulRunTimeCounter / total : 0);
    if (strncmp(t.pcTaskName, "IDLE", 4) == 0) {
      int core = t.pcTaskName[4] == '1' ? 1 : 0;
      load[core] = constrain(100.0f - pct, 0.0f, 100.0f);
    }
    uint32_t size = 0;
    for (auto &o : OUR_TASKS) if (strcmp(o.name, t.pcTaskName) == 0) size = o.size;
    if (i) tasks += ',';
    char b[220];
    snprintf(b, sizeof(b),
             "{\"name\":\"%s\",\"state\":\"%s\",\"prio\":%u,\"core\":%d,\"stackFree\":%u,\"stack\":%u,\"cpu\":%.1f}",
             t.pcTaskName, stateText(t.eCurrentState), (unsigned)t.uxCurrentPriority,
             t.xCoreID == tskNO_AFFINITY ? -1 : (int)t.xCoreID, (unsigned)t.usStackHighWaterMark, (unsigned)size, pct);
    tasks += b;
  }
  tasks += "]";
  prevN = 0;
  for (UBaseType_t i = 0; i < n && prevN < 40; i++) prev[prevN++] = {ts[i].xHandle, ts[i].ulRunTimeCounter};
  prevTotal = total;
  free(ts);
  xSemaphoreGive(mtx);

  esp_chip_info_t chip;
  esp_chip_info(&chip);
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  const esp_partition_t *run = esp_ota_get_running_partition();
  uint32_t boots;
  { Guard lk; boots = g.stats.boots; }

  char b[1400];
  snprintf(b, sizeof(b),
           "{\"fw\":\"" FW_VERSION "\",\"built\":\"" __DATE__ " " __TIME__ "\",\"idf\":\"%s\",\"arduino\":\"%d.%d.%d\","
           "\"chip\":\"ESP32-S3 rev %u, %u cores, %lu MHz\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"temp\":%.1f,"
           "\"uptime\":%lu,\"reset\":\"%s\",\"boots\":%lu,"
           "\"load\":[%.1f,%.1f],\"interval\":%.1f,"
           "\"heap\":{\"free\":%u,\"min\":%u,\"largest\":%u,\"total\":%u},"
           "\"psram\":{\"free\":%u,\"min\":%u,\"largest\":%u,\"total\":%u},"
           "\"flash\":{\"size\":%lu,\"app\":%u,\"slot\":%u,\"running\":\"%s\"},",
           esp_get_idf_version(), ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH,
           chip.revision, chip.cores, (unsigned long)getCpuFrequencyMhz(), mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
           temperatureRead(), (unsigned long)(millis() / 1000), resetText(esp_reset_reason()), (unsigned long)boots,
           load[0], load[1], havePrev ? dTotal / 1e6 : total / 1e6,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
           (unsigned long)ESP.getFlashChipSize(), (unsigned)ESP.getSketchSize(), run ? (unsigned)run->size : 0,
           run ? run->label : "?");
  String o = b;

  // crash dump from the last panic, if one is stored
  size_t addr = 0, size = 0;
  bool have = esp_core_dump_image_check() == ESP_OK && esp_core_dump_image_get(&addr, &size) == ESP_OK && size > 0;
  o += "\"coredump\":";
  if (!have) {
    o += "null";
  } else {
    o += "{\"size\":" + String((unsigned)size);
    esp_core_dump_summary_t *sum = (esp_core_dump_summary_t *)malloc(sizeof(esp_core_dump_summary_t));
    if (sum && esp_core_dump_get_summary(sum) == ESP_OK) {
      char t[200];
      snprintf(t, sizeof(t), ",\"task\":\"%s\",\"pc\":\"0x%08lx\",\"backtrace\":\"", sum->exc_task, (unsigned long)sum->exc_pc);
      o += t;
      for (uint32_t i = 0; i < sum->exc_bt_info.depth && i < 16; i++) {
        snprintf(t, sizeof(t), "%s0x%08lx", i ? " " : "", (unsigned long)sum->exc_bt_info.bt[i]);
        o += t;
      }
      o += sum->exc_bt_info.corrupted ? " (corrupted)\"" : "\"";
    }
    free(sum);
    o += "}";
  }
  o += ",\"tasks\":" + tasks;
  o += ",\"lowMarks\":" + memMarksJson() + "}";
  return o;
}

void sysStreamCoredump(WebServer &s) {
  size_t addr = 0, size = 0;
  if (esp_core_dump_image_get(&addr, &size) != ESP_OK || !size) { s.send(404, "text/plain", "no crash dump stored"); return; }
  s.sendHeader("Content-Disposition", "attachment; filename=\"rover-coredump-" FW_VERSION ".elf\"");
  s.setContentLength(size);
  s.send(200, "application/octet-stream", "");
  uint8_t buf[1024];
  for (size_t off = 0; off < size; off += sizeof(buf)) {
    size_t n = size - off < sizeof(buf) ? size - off : sizeof(buf);
    if (esp_flash_read(nullptr, buf, addr + off, n) != ESP_OK) break;
    s.sendContent((const char *)buf, n);
  }
}

bool sysEraseCoredump() { return esp_core_dump_image_erase() == ESP_OK; }
