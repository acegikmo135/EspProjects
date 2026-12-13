#pragma once
#include <Arduino.h>
#include <vector>
#include <functional>

namespace net {
struct AP { String ssid; int rssi; bool open; };
struct Weather {
  bool valid = false; float temp = 0, wind = 0; int code = 0, hum = 0; uint32_t updated = 0;
  float hi[4] = {0}, lo[4] = {0}; int dcode[4] = {0}; String city;
};

extern std::function<void()> idleHook;                 // called while blocking (downloads etc.) so the UI stays alive
extern std::function<void(const String&)> toastCb;     // net -> UI messages
extern std::function<void(const String&)> uploadedCb;  // a file arrived through the web server

void begin();
void loop();

// WiFi
void setWifi(bool on);
bool wifiOn();
bool connected();
bool connecting();
String ip();
String ssid();
int  rssi();
void scanStart();
int  scanStatus();                  // -2 running, -1 idle/failed, >=0 done (count)
std::vector<AP> scanResults();
void connect(const String& ssid, const String& pass, bool save = true);
void disconnect();
String lastError();

// time
bool timeValid();
void applyTz();
String clockStr(bool withSeconds = false);
String dateStr();

// HTTP(S)
bool httpGet(const String& url, String& body, int& code, size_t maxLen = 65536, uint32_t timeoutMs = 12000);
// web page fetch for the browser: follows redirects, truncates at maxLen instead of failing, reports the content type
bool httpPage(const String& url, String& body, int& code, String& ctype, size_t maxLen = 120000, uint32_t timeoutMs = 15000);
// stream download. sink returns false to abort. progress(done,total) returns false to cancel.
bool httpDownload(const String& url, const std::function<bool(const uint8_t*, size_t)>& sink,
                  const std::function<bool(size_t, size_t)>& progress, int& code, size_t& total, String* err = nullptr);
String resolveUrl(const String& base, const String& rel);

// services
bool geoLocate();
bool weatherFetch();
const Weather& weather();

// web server (file manager + OTA)
void webStart();
void webStop();
bool webRunning();
}
