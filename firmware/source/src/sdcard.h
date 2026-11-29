#pragma once
// microSD card on its own SPI bus (HSPI), through SdFat: FAT16, FAT32 and
// exFAT. Only the log task and the log downloads use it, always under the
// log module's file lock. SdFat stays inside sdcard.cpp.
#include <Arduino.h>
#include <functional>

bool sdMount();                      // true when a card with a readable file system is mounted
void sdUnmount();
bool sdMounted();
const char *sdFsName();              // "FAT16", "FAT32", "exFAT" or "none"
uint64_t sdTotalBytes();
uint64_t sdFreeBytes();              // cached: counting free space is slow on big cards
void sdRefreshFree();                // recount (seconds on a large card); done at mount and now and then

bool sdExists(const char *path);
bool sdMkdir(const char *path);      // with parents; true if it exists afterwards
bool sdRemove(const char *path);
bool sdRemoveDir(const char *path);  // the files in it, then the folder (one level)
// Appends head (only if the file is new) and then text; false on a short write.
bool sdAppend(const char *path, const char *head, const char *text, size_t textLen);
// Lists one folder: name, folder or not, size.
bool sdList(const char *dir, const std::function<void(const char *name, bool isDir, uint64_t size)> &fn);

// Reading a file in pieces (downloads); the caller holds the log file lock per call.
class SdReader {
public:
  ~SdReader();
  bool open(const char *path);       // false for a missing file or a folder
  size_t read(uint8_t *buf, size_t n);
  void close();
private:
  void *f_ = nullptr;
};
