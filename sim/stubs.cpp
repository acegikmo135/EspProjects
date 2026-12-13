// Host-side fakes for hardware modules (storage, net, phone, input, led, ota) so the real UI code can render screenshots.
#include "Arduino.h"
#include "SdFat.h"
#include "WiFi.h"
#include "storage.h"
#include "net.h"
#include "phone.h"
#include "input.h"
#include "led.h"
#include "ota.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <deque>

uint16_t simDisplay[240 * 320];
uint32_t simNow = 100000; time_t simEpoch = 1768000000 + 0;   // virtual clock
uint32_t millis() { return simNow; }
void delay(uint32_t ms) { simNow += ms; }
time_t sim_time(time_t* p) { time_t t = simEpoch + (simNow - 100000) / 1000; if (p) *p = t; return t; }
SerialStub Serial; EspStub ESP; WiFiStub WiFi;
int getCpuFrequencyMhz() { return 240; }
float temperatureRead() { return 41.5f; }

static std::string R = "/tmp/espsim/sd";
static std::string P(const String& p) { return R + (p.length() && p[0] == '/' ? "" : "/") + p.c_str(); }
namespace storage {
std::function<void()> onMount;
bool begin() { return true; } void end() {} bool ready() { return true; } State state() { return S_READY; } String stateText() { return "Ready"; }
uint32_t cardMB() { return 30436; } uint32_t partMB() { return 29800; } String fsType() { return "FAT32"; } String how() { return "name"; }
uint64_t freeBytes() { return 27ull << 30; } uint64_t totalBytes() { return 29ull << 30; } void invalidateFree() {}
bool exists(const String& p) { struct stat s; return stat(P(p).c_str(), &s) == 0; }
bool isDir(const String& p) { struct stat s; return stat(P(p).c_str(), &s) == 0 && S_ISDIR(s.st_mode); }
bool mkdirs(const String& p) { std::string c = "mkdir -p '" + P(p) + "'"; return system(c.c_str()) == 0; }
bool remove(const String& p) { return ::remove(P(p).c_str()) == 0; }
bool removeRecursive(const String& p) { std::string c = "rm -rf '" + P(p) + "'"; return system(c.c_str()) == 0; }
bool rename(const String& a, const String& b) { return ::rename(P(a).c_str(), P(b).c_str()) == 0; }
bool listDir(const String& p, std::vector<DirEntry>& out) {
  DIR* d = opendir(P(p).c_str()); if (!d) return false;
  while (dirent* e = readdir(d)) { if (e->d_name[0] == '.') continue; struct stat s; std::string f = P(p) + "/" + e->d_name; stat(f.c_str(), &s); out.push_back({String(e->d_name), (bool)S_ISDIR(s.st_mode), (uint32_t)s.st_size}); }
  closedir(d); std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) { if (a.isDir != b.isDir) return a.isDir; return strcmp(a.name.c_str(), b.name.c_str()) < 0; });
  return true;
}
bool readFile(const String& p, String& out, size_t maxBytes) {
  FILE* f = fopen(P(p).c_str(), "rb"); if (!f) return false; char b[1024]; size_t n; out = ""; while (out.length() < maxBytes && (n = fread(b, 1, sizeof b - 1, f)) > 0) { b[n] = 0; out += b; } fclose(f); return true;
}
bool writeFile(const String& p, const uint8_t* d, size_t n) { std::string path = P(p); std::string c = "mkdir -p '" + path.substr(0, path.rfind('/')) + "'"; system(c.c_str()); FILE* f = fopen(path.c_str(), "wb"); if (!f) return false; fwrite(d, 1, n, f); fclose(f); return true; }
bool writeFile(const String& p, const String& s) { return writeFile(p, (const uint8_t*)s.c_str(), s.length()); }
bool appendFile(const String& p, const String& s) { FILE* f = fopen(P(p).c_str(), "ab"); if (!f) return false; fputs(s.c_str(), f); fclose(f); return true; }
uint32_t fileSize(const String& p) { struct stat s; return stat(P(p).c_str(), &s) == 0 ? (uint32_t)s.st_size : 0; }
FsFile open(const String& p, oflag_t fl) { FsFile f; std::string path = P(p); if (fl & O_CREAT) { std::string c = "mkdir -p '" + path.substr(0, path.rfind('/')) + "'"; system(c.c_str()); } struct stat s; if (stat(path.c_str(), &s) == 0 && S_ISDIR(s.st_mode)) { f.dir = true; return f; } f.f = fopen(path.c_str(), (fl & O_CREAT) ? "wb" : (fl & O_WRONLY) ? "r+b" : "rb"); return f; }
String baseName(const String& p) { int i = p.lastIndexOf('/'); return i < 0 ? p : p.substring(i + 1); }
String parentOf(const String& p) { int i = p.lastIndexOf('/'); return i <= 0 ? String("/") : p.substring(0, i); }
String join(const String& a, const String& b) { return a.endsWith("/") ? a + b : a + "/" + b; }
String humanSize(uint64_t b) { char t[24]; if (b < 1024) snprintf(t, 24, "%llu B", (unsigned long long)b); else if (b < 1048576) snprintf(t, 24, "%.1f KB", b / 1024.0); else if (b < 1073741824) snprintf(t, 24, "%.1f MB", b / 1048576.0); else snprintf(t, 24, "%.1f GB", b / 1073741824.0); return t; }
}

namespace net {
std::function<void()> idleHook; std::function<void(const String&)> toastCb, uploadedCb;
static Weather W; bool wOn = true, webOn = false;
void begin() {} void loop() {}
void setWifi(bool on) { wOn = on; } bool wifiOn() { return wOn; } bool connected() { return wOn; } bool connecting() { return false; }
String ip() { return "192.168.1.42"; } String ssid() { return "Home-5G"; } int rssi() { return -52; }
void scanStart() {} int scanStatus() { return 4; }
std::vector<AP> scanResults() { return {{"Home-5G", -52, false}, {"CoffeeShop", -70, true}, {"Neighbour_2.4", -81, false}, {"Office-Guest", -64, false}}; }
void connect(const String&, const String&, bool) {} void disconnect() {} String lastError() { return ""; }
bool timeValid() { return true; } void applyTz() {}
String clockStr(bool sec) { time_t t = sim_time(nullptr); struct tm lt; gmtime_r(&t, &lt); char b[16]; snprintf(b, 16, sec ? "%02d:%02d:%02d" : "%02d:%02d", lt.tm_hour, lt.tm_min, lt.tm_sec); return b; }
String dateStr() { time_t t = sim_time(nullptr); struct tm lt; gmtime_r(&t, &lt); char b[32]; strftime(b, 32, "%A, %B %d", &lt); return b; }
bool httpGet(const String&, String&, int& code, size_t, uint32_t) { code = 404; return false; }
bool httpPage(const String& u, String& b, int& code, String& ct, size_t, uint32_t) {
  std::string f = "/tmp/espsim/pages/"; for (size_t i = 0; i < u.length(); i++) f += isalnum((unsigned char)u[i]) ? u[i] : '_';
  FILE* fp = fopen(f.c_str(), "rb"); if (!fp) { fp = fopen("/tmp/espsim/pages/default.html", "rb"); } if (!fp) { code = 404; return false; }
  char buf[4096]; size_t n; b = ""; while ((n = fread(buf, 1, sizeof buf - 1, fp)) > 0) { buf[n] = 0; b += buf; } fclose(fp); code = 200; ct = "text/html"; return true;
}
bool httpDownload(const String&, const std::function<bool(const uint8_t*, size_t)>&, const std::function<bool(size_t, size_t)>&, int& code, size_t& total, String*) { code = 404; total = 0; return false; }
String resolveUrl(const String& b, const String& r) { return r; }
bool geoLocate() { return true; }
bool weatherFetch() { W.valid = true; W.temp = 21.4f; W.wind = 12; W.code = 2; W.hum = 58; W.city = "Mumbai"; for (int i = 0; i < 4; i++) { W.hi[i] = 28 + i; W.lo[i] = 21 - i; W.dcode[i] = (int[]){0, 3, 61, 95}[i]; } return true; }
const Weather& weather() { if (!W.valid) weatherFetch(); return W; }
void webStart() { webOn = true; } void webStop() { webOn = false; } bool webRunning() { return webOn; }
}
namespace phone {
static bool en = true; void begin() {} void loop() {} void setEnabled(bool b) { en = b; } bool enabled() { return en; } bool connected() { return true; }
void send(const String&) {} std::vector<LogLine>& log() { static std::vector<LogLine> l = {{"Hello from phone", true, 1}, {"Battery 82%", false, 2}}; return l; }
}
namespace led {
const char* const effectNames[FX_COUNT] = {"Off", "Solid", "Breathe", "Rainbow", "Police", "Fire", "Blink", "Notify only"};
void begin() {} void loop() {} void flash(uint8_t, uint8_t, uint8_t, uint16_t) {} void set(uint8_t, uint8_t, uint8_t) {} void off() {} void release() {} void applyConfig() {}
}
namespace ota {
String manifestUrl() { return "https://example.invalid/firmware.json"; }
bool check(Info& o, String& e) { e = "Offline (simulator)"; return false; }
bool fromUrl(const Info&, Progress, String& e) { e = "sim"; return false; }
bool fromFile(const String&, Progress, String& e) { e = "sim"; return false; }
const char* runningPartition() { return "app0"; }
}

// scripted input
static std::deque<TouchEvt> q; static uint32_t lastAct = 100000; static BootKey bk = BK_NONE;
void simPushTouch(const TouchEvt& e) { q.push_back(e); }
namespace input {
void begin() {} bool poll(TouchEvt& e) { if (q.empty()) return false; e = q.front(); q.pop_front(); lastAct = simNow; return true; }
BootKey bootKey() { BootKey k = bk; bk = BK_NONE; return k; } uint32_t lastActivity() { return lastAct; } void poke() { lastAct = simNow; }
}

extern "C" {
static char* radix(unsigned long long v, char* b, int r, bool neg) { char t[70]; int n = 0; if (!v) t[n++] = '0'; while (v) { int d = v % r; t[n++] = d < 10 ? '0' + d : 'a' + d - 10; v /= r; } int k = 0; if (neg) b[k++] = '-'; while (n) b[k++] = t[--n]; b[k] = 0; return b; }
char* utoa(unsigned v, char* b, int r) { return radix(v, b, r, false); }
char* itoa(int v, char* b, int r) { return v < 0 && r == 10 ? radix(-(long long)v, b, r, true) : radix((unsigned)v, b, r, false); }
char* ltoa(long v, char* b, int r) { return v < 0 && r == 10 ? radix(-(long long)v, b, r, true) : radix((unsigned long)v, b, r, false); }
char* ultoa(unsigned long v, char* b, int r) { return radix(v, b, r, false); }
char* lltoa(long long v, char* b, int r) { return v < 0 && r == 10 ? radix(-v, b, r, true) : radix((unsigned long long)v, b, r, false); }
char* ulltoa(unsigned long long v, char* b, int r) { return radix(v, b, r, false); }
char* dtostrf(double v, signed char w, unsigned char p, char* s) { char f[16]; snprintf(f, sizeof f, "%%%d.%df", w, p); sprintf(s, f, v); return s; }
}
