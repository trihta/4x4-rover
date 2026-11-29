// Settings in flash (NVS) and as JSON for the web page. The table, defaults,
// upgrades and value checks are in settings_core.cpp.
#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <IPAddress.h>

bool settingsLoad(Settings &s) {
  Preferences p;
  bool ok = false, migrated = false;
  if (p.begin("rover", true)) {
    size_t len = p.getBytesLength("cfg");
    uint8_t *blob = len && len <= sizeof(Settings) ? (uint8_t *)malloc(len) : nullptr;
    if (blob && p.getBytes("cfg", blob, len) == len) ok = settingsFromBlob(blob, len, s, migrated);
    else settingsFromBlob(nullptr, 0, s, migrated);
    free(blob);
    p.end();
  } else {
    settingsFromBlob(nullptr, 0, s, migrated);
  }
  if (migrated) settingsSave(s);
  return ok;
}

void settingsSave(const Settings &s) {
  Preferences p;
  if (p.begin("rover", false)) {
    p.putBytes("cfg", &s, sizeof(Settings));
    p.end();
  }
}

String jsonEsc(const char *s) {
  String o;
  for (const char *c = s; *c; c++) {
    if (*c == '"' || *c == '\\') { o += '\\'; o += *c; }
    else if ((uint8_t)*c < 32) o += ' ';
    else o += *c;
  }
  return o;
}

String settingsValue(const Settings &s, const SettingDesc &d) {
  const uint8_t *p = (const uint8_t *)&s + d.offset;
  char buf[24];
  switch (d.type) {
    case T_BOOL:  return *(const bool *)p ? "1" : "0";
    case T_FLOAT: snprintf(buf, sizeof(buf), "%g", *(const float *)p); return buf;
    case T_U8:
    case T_SEL:   return String(*(const uint8_t *)p);
    case T_U16:   return String(*(const uint16_t *)p);
    case T_IP:    return IPAddress(*(const uint32_t *)p).toString();
    case T_STR:   return String((const char *)p);
    case T_PASS:  return "";
  }
  return "";
}

String settingsJson(const Settings &s) {
  String out;
  out.reserve(9000);
  out = "[";
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    const uint8_t *p = (const uint8_t *)&s + d.offset;
    if (i) out += ',';
    out += "{\"k\":\"";
    out += d.key;
    out += "\",\"l\":\"";
    out += jsonEsc(d.label);
    out += "\",\"g\":\"";
    out += d.group;
    out += "\",\"f\":";
    out += d.flags;
    out += ',';
    char buf[96];
    switch (d.type) {
      case T_BOOL:  snprintf(buf, sizeof(buf), "\"t\":\"b\",\"v\":%s", *(const bool *)p ? "true" : "false"); out += buf; break;
      case T_FLOAT: snprintf(buf, sizeof(buf), "\"t\":\"f\",\"v\":%g,\"min\":%g,\"max\":%g", *(const float *)p, d.min, d.max); out += buf; break;
      case T_U8:    snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint8_t *)p, d.min, d.max); out += buf; break;
      case T_U16:   snprintf(buf, sizeof(buf), "\"t\":\"i\",\"v\":%u,\"min\":%g,\"max\":%g", *(const uint16_t *)p, d.min, d.max); out += buf; break;
      case T_PASS:  snprintf(buf, sizeof(buf), "\"t\":\"p\",\"v\":\"\",\"set\":%s,\"min\":%g,\"max\":%g", ((const char *)p)[0] ? "true" : "false", d.min, d.max); out += buf; break;
      case T_IP:    out += "\"t\":\"ip\",\"v\":\"" + IPAddress(*(const uint32_t *)p).toString() + "\""; break;
      case T_STR:
        out += "\"t\":\"s\",\"v\":\"" + jsonEsc((const char *)p) + "\",\"max\":" + String((int)d.max);
        break;
      case T_SEL: {
        out += "\"t\":\"sel\",\"v\":" + String(*(const uint8_t *)p) + ",\"o\":[\"";
        for (const char *c = d.opts; *c; c++) {
          if (*c == '|') out += "\",\"";
          else out += *c;
        }
        out += "\"]";
        break;
      }
    }
    out += '}';
  }
  out += ']';
  return out;
}

String settingsDump(const Settings &s) {
  String out = "{";
  for (size_t i = 0; i < SETTINGS_COUNT; i++) {
    const SettingDesc &d = SETTINGS[i];
    if (i) out += ',';
    out += '"';
    out += d.key;
    out += "\":";
    if (d.type == T_PASS) {
      out += ((const char *)&s + d.offset)[0] ? "\"(set)\"" : "\"\"";
    } else if (d.type == T_STR || d.type == T_IP) {
      out += "\"" + jsonEsc(settingsValue(s, d).c_str()) + "\"";
    } else {
      out += settingsValue(s, d);
    }
  }
  out += '}';
  return out;
}
