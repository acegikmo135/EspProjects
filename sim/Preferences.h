#pragma once
#include "Arduino.h"
#include <map>
class Preferences {
  static std::map<std::string, std::string>& db() { static std::map<std::string, std::string> m; return m; }
  std::string ns;
  std::string k(const char* key) { return ns + "/" + key; }
 public:
  bool begin(const char* n, bool = false) { ns = n; return true; } void end() {}
  bool getBool(const char* key, bool d = false) { auto i = db().find(k(key)); return i == db().end() ? d : i->second == "1"; }
  uint8_t getUChar(const char* key, uint8_t d = 0) { auto i = db().find(k(key)); return i == db().end() ? d : (uint8_t)atoi(i->second.c_str()); }
  uint16_t getUShort(const char* key, uint16_t d = 0) { auto i = db().find(k(key)); return i == db().end() ? d : (uint16_t)atoi(i->second.c_str()); }
  uint32_t getUInt(const char* key, uint32_t d = 0) { auto i = db().find(k(key)); return i == db().end() ? d : (uint32_t)strtoul(i->second.c_str(), 0, 10); }
  int32_t getInt(const char* key, int32_t d = 0) { auto i = db().find(k(key)); return i == db().end() ? d : atoi(i->second.c_str()); }
  double getDouble(const char* key, double d = 0) { auto i = db().find(k(key)); return i == db().end() ? d : atof(i->second.c_str()); }
  String getString(const char* key, const String& d = "") { auto i = db().find(k(key)); return i == db().end() ? d : String(i->second.c_str()); }
  void putBool(const char* key, bool v) { db()[k(key)] = v ? "1" : "0"; }
  void putUChar(const char* key, uint8_t v) { db()[k(key)] = std::to_string(v); }
  void putUShort(const char* key, uint16_t v) { db()[k(key)] = std::to_string(v); }
  void putUInt(const char* key, uint32_t v) { db()[k(key)] = std::to_string(v); }
  void putInt(const char* key, int32_t v) { db()[k(key)] = std::to_string(v); }
  void putDouble(const char* key, double v) { db()[k(key)] = std::to_string(v); }
  void putString(const char* key, const String& v) { db()[k(key)] = v.c_str(); }
  void remove(const char* key) { db().erase(k(key)); }
};
