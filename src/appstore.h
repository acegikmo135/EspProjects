#pragma once
#include <Arduino.h>
#include <vector>
#include <functional>

// App packages (".app"):
//   1) single file : a Lua script that starts with header lines  --@id x / --@name X / --@version 1.0 ...
//   2) bundle      : "ESPAPP1\n" followed by entries  "@file <relative/path> <length>\n<bytes>\n"  (must contain main.lua)
// Installed to  /apps/<id>/  on the ESP-SDC partition.  Per-app data lives in /apps/<id>/data/.
namespace appstore {
struct Manifest { String id, name, version, author, desc, glyph, dir; uint16_t color = 0x039F; };
struct StoreEntry { String id, name, version, author, desc, url, sha256; size_t size = 0; };

bool parseHeader(const String& src, Manifest& m);
std::vector<Manifest> installed();
bool isInstalled(const String& id, String* version = nullptr);
bool installFile(const String& path, String& err);          // from a .app on the SD card
bool uninstall(const String& id);
int  compareVersions(const String& a, const String& b);     // <0, 0, >0

bool fetchIndex(std::vector<StoreEntry>& out, String& err);
bool installFromStore(const StoreEntry& e, std::function<bool(size_t, size_t)> prog, String& err);
}
