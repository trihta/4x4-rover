#include "sdcard.h"
#include <SPI.h>
#include <SdFat.h>
#include <time.h>
#include "config.h"

static SPIClass sdSpi(HSPI);
static SdFs sd;
static bool mounted = false;
static uint64_t freeBytes = 0;

// File dates from the rover's clock (UTC), once it is known.
static void dateTime(uint16_t *date, uint16_t *time_, uint8_t *ms10) {
  time_t t = time(nullptr);
  struct tm tmv;
  gmtime_r(&t, &tmv);
  if (t < 1700000000) { *date = FS_DATE(2024, 1, 1); *time_ = 0; *ms10 = 0; return; }
  *date = FS_DATE(tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
  *time_ = FS_TIME(tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
  *ms10 = 0;
}

bool sdMount() {
  if (mounted) return true;
  sdSpi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  FsDateTime::setCallback(dateTime);
  if (!sd.begin(SdSpiConfig(SD_CS, DEDICATED_SPI, SD_SCK_MHZ(SD_SPI_MHZ), &sdSpi))) {
    sd.end();
    sdSpi.end();
    return false;
  }
  mounted = true;
  sdRefreshFree();
  return true;
}

void sdUnmount() {
  if (!mounted) return;
  sd.end();
  sdSpi.end();
  mounted = false;
  freeBytes = 0;
}

bool sdMounted() { return mounted; }

const char *sdFsName() {
  if (!mounted) return "none";
  switch (sd.fatType()) {
    case FAT_TYPE_EXFAT: return "exFAT";
    case 32: return "FAT32";
    case 16: return "FAT16";
    case 12: return "FAT12";
    default: return "?";
  }
}

uint64_t sdTotalBytes() {
  if (!mounted) return 0;
  return (uint64_t)sd.clusterCount() * sd.bytesPerCluster();
}

uint64_t sdFreeBytes() { return mounted ? freeBytes : 0; }

void sdRefreshFree() {
  if (!mounted) return;
  int32_t n = sd.freeClusterCount();
  if (n >= 0) freeBytes = (uint64_t)n * sd.bytesPerCluster();
}

bool sdExists(const char *path) { return mounted && sd.exists(path); }

bool sdMkdir(const char *path) {
  if (!mounted) return false;
  if (sd.exists(path)) return true;
  return sd.mkdir(path, true);
}

bool sdRemove(const char *path) {
  if (!mounted) return false;
  FsFile f;
  uint64_t size = 0;
  if (f.open(path, O_RDONLY)) { size = f.fileSize(); f.close(); }
  bool ok = sd.remove(path);
  if (ok) freeBytes += size;
  return ok;
}

bool sdRemoveDir(const char *path) {
  if (!mounted) return false;
  FsFile dir;
  if (!dir.open(path, O_RDONLY) || !dir.isDir()) return false;
  FsFile e;
  char name[96];
  // collect first, then delete: deleting while iterating confuses some volumes
  String names[64];
  int n = 0;
  bool more = true;
  while (more) {
    n = 0;
    dir.rewind();
    while (n < 64 && e.openNext(&dir, O_RDONLY)) {
      if (!e.isDir() && e.getName(name, sizeof(name))) names[n++] = String(path) + "/" + name;
      e.close();
    }
    more = n == 64;
    for (int i = 0; i < n; i++) sdRemove(names[i].c_str());
  }
  dir.close();
  return sd.rmdir(path);
}

bool sdAppend(const char *path, const char *head, const char *text, size_t textLen) {
  if (!mounted) return false;
  bool isNew = !sd.exists(path);
  FsFile f;
  if (!f.open(path, O_WRONLY | O_CREAT | O_APPEND)) return false;
  size_t want = textLen, got = 0;
  if (isNew && head) {
    size_t hl = strlen(head);
    want += hl;
    got += f.write(head, hl);
  }
  got += f.write(text, textLen);
  bool ok = f.close() && got == want;
  if (got <= freeBytes) freeBytes -= got;
  else freeBytes = 0;
  return ok;
}

bool sdList(const char *dir, const std::function<void(const char *, bool, uint64_t)> &fn) {
  if (!mounted) return false;
  FsFile d, e;
  if (!d.open(dir, O_RDONLY) || !d.isDir()) return false;
  char name[96];
  while (e.openNext(&d, O_RDONLY)) {
    if (e.getName(name, sizeof(name))) fn(name, e.isDir(), e.fileSize());
    e.close();
  }
  d.close();
  return true;
}

SdReader::~SdReader() { close(); }

bool SdReader::open(const char *path) {
  close();
  if (!mounted) return false;
  FsFile *f = new FsFile;
  if (!f->open(path, O_RDONLY) || f->isDir()) {
    f->close();
    delete f;
    return false;
  }
  f_ = f;
  return true;
}

size_t SdReader::read(uint8_t *buf, size_t n) {
  if (!f_) return 0;
  int r = ((FsFile *)f_)->read(buf, n);
  return r > 0 ? (size_t)r : 0;
}

void SdReader::close() {
  if (!f_) return;
  ((FsFile *)f_)->close();
  delete (FsFile *)f_;
  f_ = nullptr;
}
