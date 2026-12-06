#include "test.h"
#include "settings.h"

static const uint32_t MAGIC = 0;   // filled in from the defaults

static Settings defaults() {
  Settings s;
  settingsDefaults(s);
  return s;
}

TEST(settings_defaults_are_valid) {
  Settings s = defaults();
  CHECK(s.size == sizeof(Settings));
  bool migrated;
  Settings t;
  CHECK(settingsFromBlob(&s, sizeof(s), t, migrated));   // a saved default blob loads back
  CHECK(!migrated);
  CHECK(memcmp(&s, &t, sizeof(s)) == 0);
}

// Older firmware stored a shorter struct: the same fields, fewer at the end.
static void olderLayout(size_t len, uint16_t version) {
  Settings s = defaults();
  s.maxDuty = 0.42f;                      // a user change that must survive
  strcpy(s.staSsid, "MyHomeWifi");
  s.brakeRampS = 1.25f;                   // kept from v10 on
  s.imuMount = 3;                         // not in any older layout
  s.version = version;
  s.size = (uint16_t)len;
  std::vector<uint8_t> blob((uint8_t *)&s, (uint8_t *)&s + len);
  Settings t;
  bool migrated = false;
  CHECK(settingsFromBlob(blob.data(), blob.size(), t, migrated));
  CHECK(migrated);
  CHECK(t.version == defaults().version && t.size == sizeof(Settings));
  CHECK_NEAR(t.maxDuty, 0.42, 1e-6);
  CHECK(strcmp(t.staSsid, "MyHomeWifi") == 0);
  Settings d = defaults();
  CHECK(strcmp(t.statusCards, d.statusCards) == 0);     // newest field: default
  CHECK(t.revPauseMs == d.revPauseMs);
  CHECK(t.imuFlip == d.imuFlip);
  CHECK(t.brakeRampS == (version >= 10 ? 1.25f : d.brakeRampS));
  CHECK(t.imuMount == d.imuMount);
}

TEST(settings_upgrade_from_v5_v6_v7) {
  olderLayout(offsetof(Settings, revPauseMs), 5);
  olderLayout(offsetof(Settings, magMount), 6);
  olderLayout(offsetof(Settings, statusCards), 7);
  olderLayout((offsetof(Settings, imuFlip) + 3) & ~3, 8);
  olderLayout((offsetof(Settings, brakeRampS) + 3) & ~3, 9);
  olderLayout(offsetof(Settings, imuMount), 10);
}

TEST(settings_foreign_or_damaged_blob_gives_defaults) {
  Settings d = defaults();
  Settings t;
  bool migrated;
  Settings bad = d;
  bad.magic ^= 1;
  CHECK(!settingsFromBlob(&bad, sizeof(bad), t, migrated));
  CHECK(memcmp(&t, &d, sizeof(d)) == 0);
  uint8_t junk[37] = {1, 2, 3};
  CHECK(!settingsFromBlob(junk, sizeof(junk), t, migrated));
  CHECK(!settingsFromBlob(nullptr, 0, t, migrated));
  // v5 length but claims version 7: refused
  Settings s = d;
  s.version = 7;
  s.size = (uint16_t)offsetof(Settings, revPauseMs);
  CHECK(!settingsFromBlob(&s, offsetof(Settings, revPauseMs), t, migrated));
}

TEST(settings_strings_always_terminated) {
  Settings s = defaults();
  memset(s.apSsid, 'X', sizeof(s.apSsid));       // no terminator
  memset(s.hostname, 'Y', sizeof(s.hostname));
  Settings t;
  bool migrated;
  settingsFromBlob(&s, sizeof(s), t, migrated);
  CHECK(strlen(t.apSsid) < sizeof(t.apSsid));
  CHECK(strlen(t.hostname) < sizeof(t.hostname));
}

TEST(settings_numbers_checked) {
  Settings s = defaults();
  float before = s.maxDuty;
  CHECK(!settingsSetField(s, "maxDuty", "abc"));
  CHECK(!settingsSetField(s, "maxDuty", "0.5x"));
  CHECK(!settingsSetField(s, "maxDuty", ""));
  CHECK(!settingsSetField(s, "maxDuty", "nan"));
  CHECK(!settingsSetField(s, "maxDuty", "inf"));
  CHECK(s.maxDuty == before);
  CHECK(settingsSetField(s, "maxDuty", "0.55"));
  CHECK_NEAR(s.maxDuty, 0.55, 1e-6);
  CHECK(settingsSetField(s, "maxDuty", "99"));            // clamped to the maximum
  const SettingDesc *d = settingsFind("maxDuty");
  CHECK(d && s.maxDuty == d->max);
  CHECK(settingsSetField(s, "cells", "1e9"));             // huge: clamped, no overflow
  d = settingsFind("cells");
  CHECK(d && s.cells == (uint8_t)d->max);
  CHECK(!settingsSetField(s, "noSuchKey", "1"));
}

TEST(settings_ip_addresses) {
  Settings s = defaults();
  CHECK(settingsSetField(s, "ethIp", "192.168.50.12"));
  CHECK(s.ethIp == (192u | 168u << 8 | 50u << 16 | 12u << 24));
  uint32_t keep = s.ethIp;
  for (const char *bad : {"192.168.50", "192.168.50.256", "1.2.3.4.5", "a.b.c.d", "1..2.3", " 1.2.3.4", "1.2.3.4 ", "1234.1.1.1", ""}) {
    CHECK(!settingsSetField(s, "ethIp", bad));
    CHECK(s.ethIp == keep);
  }
}

TEST(settings_text_cleaned) {
  Settings s = defaults();
  CHECK(settingsSetField(s, "hostname", "My_Rover <1>"));
  CHECK(strcmp(s.hostname, "myrover1") == 0);
  CHECK(settingsSetField(s, "apSsid", "Rover \"one\"<script>"));
  CHECK(strchr(s.apSsid, '"') == nullptr && strchr(s.apSsid, '<') == nullptr);
  std::string longName(500, 'a');
  CHECK(settingsSetField(s, "auxName2", longName.c_str()));
  CHECK(strlen(s.auxName[2]) == AUX_NAME_LEN - 1);
}

TEST(settings_fuzz_every_field) {
  Rng rng(5);
  Settings s = defaults();
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    for (int k = 0; k < 2000; k++) {
      char v[120];
      int n = (int)rng.below(sizeof(v));
      for (int j = 0; j < n; j++) v[j] = (char)(1 + rng.below(255));
      v[n] = 0;
      settingsSetField(s, SETTINGS[i].key, v);
    }
  }
  // all strings still terminated within their size, numbers within range
  Settings t;
  bool migrated;
  settingsFromBlob(&s, sizeof(s), t, migrated);
  CHECK(memcmp(&s, &t, sizeof(s)) == 0);   // nothing needed fixing after the fuzzing
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    const uint8_t *p = (const uint8_t *)&s + d.offset;
    if (d.type == T_FLOAT) CHECK(*(const float *)p >= d.min && *(const float *)p <= d.max);
  }
  (void)MAGIC;
}
