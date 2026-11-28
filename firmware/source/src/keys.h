#pragma once
// API keys: up to 8, each with a name and a level. Only a SHA-256 hash of
// each key is stored. Kept in their own flash namespace, so a settings
// reset doesn't remove them.
#include <Arduino.h>

enum AccessLevel : uint8_t { LVL_NONE = 0, LVL_READ = 1, LVL_DRIVE = 2, LVL_ADMIN = 3 };
const char *levelName(uint8_t l);

void keysInit();
int keysCount();
// Level of a presented key (LVL_NONE if unknown). Records its last use.
uint8_t keysCheck(const char *key);
// Creates a key and returns it (shown once), or "" when all 8 slots are used.
String keysCreate(const char *name, uint8_t level);
bool keysDelete(int index);
void keysDeleteAll();
String keysJson();
