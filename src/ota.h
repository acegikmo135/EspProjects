#pragma once
#include <Arduino.h>
#include <functional>

namespace ota {
struct Info { bool ok = false; String version; int num = 0; String url, sha256, notes; size_t size = 0; };
typedef std::function<bool(size_t done, size_t total)> Progress;   // return false to cancel

String manifestUrl();                               // derived from the App Store URL (same folder)
bool check(Info& out, String& err);                 // fetch firmware.json
bool fromUrl(const Info& i, Progress p, String& err);   // download + sha256 verify + flash (does not reboot)
bool fromFile(const String& path, Progress p, String& err);   // flash .bin from the ESP-SDC partition
const char* runningPartition();
}
