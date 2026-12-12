#pragma once
#include <Arduino.h>
#include <vector>
#include <functional>
#include <SdFat.h>

namespace storage {
enum State { S_NO_CARD, S_NO_PART, S_MOUNT_FAIL, S_READY };

struct DirEntry { String name; bool isDir; uint32_t size; };

extern std::function<void()> onMount;   // called after a successful mount
bool begin();                       // (re)mount; returns ready()
void end();
bool ready();
State state();
String stateText();
uint32_t cardMB();                  // whole card size
uint32_t partMB();                  // ESP-SDC partition size
String   fsType();                  // "FAT32"/"exFAT"
String   how();                     // how the partition was identified
uint64_t freeBytes();               // can be slow on big volumes the first time (cached)
uint64_t totalBytes();
void     invalidateFree();

bool exists(const String& path);
bool isDir(const String& path);
bool mkdirs(const String& path);
bool remove(const String& path);
bool removeRecursive(const String& path);
bool rename(const String& from, const String& to);
bool listDir(const String& path, std::vector<DirEntry>& out);
bool readFile(const String& path, String& out, size_t maxBytes = 65536);
bool writeFile(const String& path, const uint8_t* data, size_t n);
bool writeFile(const String& path, const String& s);
bool appendFile(const String& path, const String& s);
uint32_t fileSize(const String& path);
FsFile open(const String& path, oflag_t flags = O_RDONLY);
String baseName(const String& path);
String parentOf(const String& path);
String join(const String& a, const String& b);
String humanSize(uint64_t b);
}
