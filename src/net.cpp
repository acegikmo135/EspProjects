#include "net.h"
#include "settings.h"
#include "storage.h"
#include "ota.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>

extern const uint8_t certBundle[] asm("_binary_certs_x509_crt_bundle_bin_start");

namespace net {
std::function<void()> idleHook;
std::function<void(const String&)> toastCb;
std::function<void(const String&)> uploadedCb;

static bool wantWifi = true, wasConn = false, connecting_ = false;
static uint32_t connT0 = 0, lastTry = 0, lastNtp = 0, lastGeo = 0;
static String lastErr, pendSsid, pendPass; static bool pendSave = false;
static uint8_t tryIdx = 0;
static Weather wx;
static bool geoDone = false;

static void idle() { if (idleHook) idleHook(); }

void begin() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname("esp-mobile");
  wantWifi = cfg.wifiOn;
  WiFi.mode(wantWifi ? WIFI_STA : WIFI_OFF);
  applyTz();
}

void setWifi(bool on) {
  wantWifi = on; cfg.wifiOn = on; cfg.save();
  if (on) { WiFi.mode(WIFI_STA); lastTry = 0; }
  else { webStop(); WiFi.disconnect(true, false); WiFi.mode(WIFI_OFF); connecting_ = false; wasConn = false; }
}
bool wifiOn() { return wantWifi; }
bool connected() { return WiFi.status() == WL_CONNECTED; }
bool connecting() { return connecting_; }
String ip() { return connected() ? WiFi.localIP().toString() : String("-"); }
String ssid() { return connected() ? WiFi.SSID() : String(""); }
int rssi() { return connected() ? WiFi.RSSI() : -100; }
String lastError() { return lastErr; }

// Wi-Fi scanning: asynchronous with retries (a scan fails while the radio is busy connecting) and a cached result list
static std::vector<AP> scanCache;
static bool scanReq = false, scanIssued = false, autoScan = false; static uint32_t scanT = 0; static uint8_t scanTries = 0;
static void scanCollect() {
  std::vector<AP> v; int n = WiFi.scanComplete();
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i); if (!s.length()) continue;
    bool dup = false; for (auto& a : v) if (a.ssid == s) { dup = true; if (WiFi.RSSI(i) > a.rssi) a.rssi = WiFi.RSSI(i); }
    if (!dup) v.push_back({s, WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN});
  }
  std::sort(v.begin(), v.end(), [](const AP& a, const AP& b) { return a.rssi > b.rssi; });
  scanCache = v; WiFi.scanDelete();
}
void scanStart() {
  if (!wantWifi) return;
  if (WiFi.getMode() != WIFI_STA && WiFi.getMode() != WIFI_AP_STA) WiFi.mode(WIFI_STA);
  scanReq = true; scanIssued = false; scanTries = 0; scanT = 0;
}
int scanStatus() { if (scanReq) return -2; return scanCache.empty() ? -1 : (int)scanCache.size(); }
std::vector<AP> scanResults() { return scanCache; }
static void scanPump(uint32_t now) {
  if (!scanReq) return;
  if (!scanIssued) {
    if (scanTries && now - scanT < 900) return;
    WiFi.scanDelete();
    int r = WiFi.scanNetworks(true, true, false, 360);
    scanT = now; scanIssued = (r == WIFI_SCAN_RUNNING || r >= 0);
    if (!scanIssued && ++scanTries >= 6) { scanReq = false; autoScan = false; }
    return;
  }
  int r = WiFi.scanComplete();
  if (r == WIFI_SCAN_RUNNING) { if (now - scanT > 12000) { scanIssued = false; if (++scanTries >= 4) { scanReq = false; autoScan = false; } } return; }
  if (r >= 0) {
    scanCollect();
    if (scanCache.empty() && scanTries < 2) { scanTries++; scanIssued = false; scanT = now; return; }     // empty result: try once more
    scanReq = false;
    if (autoScan) { autoScan = false; if (!connected() && !connecting_) for (auto& ap : scanCache) { const SavedNet* sn = cfg.findNet(ap.ssid); if (sn) { connect(sn->ssid, sn->pass, false); break; } } }
    return;
  }
  scanIssued = false; scanT = now; if (++scanTries >= 6) { scanReq = false; autoScan = false; }          // failed: retry shortly
}
void connect(const String& s, const String& p, bool save) {
  if (!wantWifi) setWifi(true);
  pendSsid = s; pendPass = p; pendSave = save; lastErr = "";
  WiFi.disconnect(false, false);
  WiFi.setSleep(false);                  // modem sleep throttles throughput badly; we are USB/mains powered
  WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
  connecting_ = true; connT0 = millis();
}
void disconnect() { WiFi.disconnect(false, false); connecting_ = false; }

// ------------------------------------------------------------------ time
bool timeValid() { return time(nullptr) > 1700000000; }
void applyTz() { configTime((long)cfg.tzMin * 60, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com"); }
String clockStr(bool sec) {
  if (!timeValid()) return "--:--";
  time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt); char b[16];
  if (cfg.use24h) strftime(b, sizeof b, sec ? "%H:%M:%S" : "%H:%M", &lt);
  else strftime(b, sizeof b, sec ? "%I:%M:%S %p" : "%I:%M %p", &lt);
  return b;
}
String dateStr() {
  if (!timeValid()) return "Time not set"; time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt); char b[32];
  strftime(b, sizeof b, "%a, %d %b", &lt); return b;
}

// ------------------------------------------------------------------ main loop
static void webLoop();
void loop() {
  uint32_t now = millis();
  bool c = connected();
  if (c && !wasConn) {
    wasConn = true; connecting_ = false;
    if (pendSave && pendSsid.length() && WiFi.SSID() == pendSsid) { cfg.addNet(pendSsid, pendPass); pendSave = false; }
    if (toastCb) toastCb("Wi-Fi connected: " + WiFi.SSID());
    applyTz(); lastNtp = now;
    if (cfg.webOn) webStart();
  } else if (!c && wasConn) { wasConn = false; if (toastCb) toastCb("Wi-Fi disconnected"); }

  if (connecting_ && !c && now - connT0 > 15000) { connecting_ = false; lastErr = "Connection failed"; WiFi.disconnect(false, false); if (toastCb) toastCb("Wi-Fi: could not connect"); }

  // auto-connect to the strongest saved network
  if (wantWifi && !c && !connecting_ && !cfg.nets.empty() && now - lastTry > 20000) { lastTry = now; autoScan = true; scanStart(); }
  scanPump(now);

  if (c) {
    if (cfg.tzAuto && !geoDone && now - lastGeo > 30000) { lastGeo = now; if (timeValid() || now > 8000) geoLocate(); }
    if (now - lastNtp > 6 * 3600 * 1000UL) { lastNtp = now; applyTz(); }
  }
  webLoop();
}

// ------------------------------------------------------------------ HTTP
static bool waitTimeForTls() {
  if (!cfg.strictTls || timeValid()) return true;
  applyTz();
  for (int i = 0; i < 80 && !timeValid(); i++) { delay(100); idle(); }
  return timeValid();
}

struct Conn {
  WiFiClient plain; WiFiClientSecure sec; HTTPClient http; bool tls = false;
  bool begin(const String& url, uint32_t to) {
    tls = url.startsWith("https://");
    http.setUserAgent("ESP-Mobile/" FW_VERSION);
    http.setConnectTimeout(to); http.setTimeout(to);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    http.setReuse(false);
    if (tls) {
      if (cfg.strictTls) sec.setCACertBundle(certBundle); else sec.setInsecure();
      return http.begin(sec, url);
    }
    return http.begin(plain, url);
  }
};

String resolveUrl(const String& base, const String& rel) {
  if (rel.startsWith("http://") || rel.startsWith("https://")) return rel;
  int p = base.indexOf("://"); if (p < 0) return rel;
  int hostEnd = base.indexOf('/', p + 3); if (hostEnd < 0) hostEnd = base.length();
  String origin = base.substring(0, hostEnd), path;
  if (rel.startsWith("/")) path = rel;
  else { String bp = base.substring(hostEnd); int s = bp.lastIndexOf('/'); path = (s < 0 ? String("/") : bp.substring(0, s + 1)) + rel; }
  // normalise "." and ".." segments (raw.githubusercontent.com does not)
  std::vector<String> seg; int i = 0;
  while (i <= (int)path.length()) {
    int e = path.indexOf('/', i); if (e < 0) e = path.length();
    String part = path.substring(i, e);
    if (part == "..") { if (!seg.empty()) seg.pop_back(); } else if (part.length() && part != ".") seg.push_back(part);
    i = e + 1;
  }
  String out = origin; for (auto& x : seg) out += "/" + x;
  return out.length() == origin.length() ? origin + "/" : out;
}

bool httpGet(const String& url, String& body, int& code, size_t maxLen, uint32_t to) {
  body = ""; code = -1;
  if (!connected()) { lastErr = "Not connected"; return false; }
  if (url.startsWith("https://") && !waitTimeForTls()) { lastErr = "Clock not set (TLS)"; return false; }
  Conn* c = new Conn();
  bool ok = false;
  if (c->begin(url, to)) {
    code = c->http.GET();
    if (code == 200) {
      int len = c->http.getSize(); if (len > (int)maxLen) { lastErr = "Response too large"; }
      else {
        WiFiClient* s = c->http.getStreamPtr(); uint32_t t0 = millis();
        body.reserve(len > 0 ? len : 1024);
        uint8_t buf[512];
        while ((c->http.connected() || s->available()) && body.length() < maxLen && millis() - t0 < to + 8000) {
          int n = s->available();
          if (n > 0) { n = s->readBytes(buf, min(n, (int)sizeof buf)); body.concat((const char*)buf, n); t0 = millis(); }
          else { delay(2); idle(); }
          if (len > 0 && (int)body.length() >= len) break;
        }
        ok = body.length() > 0;
      }
    } else lastErr = code < 0 ? c->http.errorToString(code) : "HTTP " + String(code);
    c->http.end();
  } else lastErr = "Bad URL";
  delete c;
  return ok;
}

bool httpPage(const String& url, String& body, int& code, String& ctype, size_t maxLen, uint32_t to) {
  body = ""; code = -1; ctype = "";
  if (!connected()) { lastErr = "Not connected to Wi-Fi"; return false; }
  if (url.startsWith("https://") && !waitTimeForTls()) { lastErr = "Clock not set (TLS)"; return false; }
  Conn* c = new Conn(); bool ok = false;
  if (c->begin(url, to)) {
    c->http.setUserAgent("Mozilla/5.0 (compatible; ESP-Mobile/2.0)");
    c->http.addHeader("Accept", "text/html,text/plain;q=0.9,*/*;q=0.5");
    c->http.addHeader("Accept-Language", "en");
    const char* keys[] = {"Content-Type"}; c->http.collectHeaders(keys, 1);
    code = c->http.GET();
    if (code > 0) {
      ctype = c->http.header("Content-Type");
      WiFiClient* s = c->http.getStreamPtr(); int len = c->http.getSize(); uint32_t t0 = millis();
      body.reserve(len > 0 ? min((size_t)len, maxLen) : 8192);
      uint8_t buf[512];
      while ((c->http.connected() || s->available()) && body.length() < maxLen && millis() - t0 < to) {
        int n = s->available();
        if (n > 0) { n = s->readBytes(buf, min(n, (int)sizeof buf)); body.concat((const char*)buf, n); t0 = millis(); }
        else { delay(2); idle(); }
        if (len > 0 && (int)body.length() >= len) break;
      }
      ok = body.length() > 0 || code == 204;
      if (code >= 400) { lastErr = "HTTP " + String(code); }
    } else lastErr = c->http.errorToString(code);
    c->http.end();
  } else lastErr = "Bad URL";
  delete c;
  return ok;
}

bool httpDownload(const String& url, const std::function<bool(const uint8_t*, size_t)>& sink,
                  const std::function<bool(size_t, size_t)>& progress, int& code, size_t& total, String* err) {
  auto fail = [&](const String& m) { lastErr = m; if (err) *err = m; return false; };
  code = -1; total = 0;
  if (!connected()) return fail("Not connected");
  if (url.startsWith("https://") && !waitTimeForTls()) return fail("Clock not set (TLS)");
  Conn* c = new Conn();
  bool ok = false; String msg;
  c->http.useHTTP10(true);                // no chunked encoding -> plain stream
  if (c->begin(url, 15000)) {
    code = c->http.GET();
    if (code == 200) {
      int len = c->http.getSize(); total = len > 0 ? len : 0;
      WiFiClient* s = c->http.getStreamPtr();
      static uint8_t buf[8192]; size_t done = 0; uint32_t t0 = millis(), lastProg = 0; ok = true;
      while ((c->http.connected() || s->available()) && (len < 0 || done < (size_t)len)) {
        int n = s->available();
        if (n > 0) {
          n = s->readBytes(buf, min(n, (int)sizeof buf));
          if (!sink(buf, n)) { ok = false; msg = "Write failed"; break; }
          done += n; t0 = millis();
          if (progress && millis() - lastProg > 250) { lastProg = millis(); if (!progress(done, total)) { ok = false; msg = "Cancelled"; break; } }
        } else {
          if (millis() - t0 > 15000) { ok = false; msg = "Timeout"; break; }
          delay(1); idle();
        }
      }
      if (ok && len > 0 && done != (size_t)len) { ok = false; msg = "Incomplete download"; }
      total = done;
    } else msg = code < 0 ? c->http.errorToString(code) : "HTTP " + String(code);
    c->http.end();
  } else msg = "Bad URL";
  delete c;
  if (!ok) fail(msg);
  return ok;
}

// ------------------------------------------------------------------ geo + weather
bool geoLocate() {
  String b; int code;
  if (!httpGet("http://ip-api.com/json/?fields=status,city,lat,lon,offset", b, code, 2048, 6000)) return false;
  JsonDocument d; if (deserializeJson(d, b) || String(d["status"].as<const char*>()) != "success") return false;
  geoDone = true;
  if (cfg.lat == 0 && cfg.lon == 0) { cfg.lat = d["lat"].as<double>(); cfg.lon = d["lon"].as<double>(); cfg.city = d["city"].as<String>(); }
  if (cfg.tzAuto) { cfg.tzMin = d["offset"].as<int>() / 60; applyTz(); }
  cfg.save();
  return true;
}

bool weatherFetch() {
  if (cfg.lat == 0 && cfg.lon == 0 && !geoLocate()) return false;
  char url[320];
  snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4%s", cfg.lat, cfg.lon, cfg.tempF ? "&temperature_unit=fahrenheit" : "");
  String b; int code;
  if (!httpGet(url, b, code, 8192, 10000)) return false;
  JsonDocument d; if (deserializeJson(d, b)) return false;
  JsonObject cur = d["current"];
  wx.temp = cur["temperature_2m"]; wx.hum = cur["relative_humidity_2m"]; wx.code = cur["weather_code"]; wx.wind = cur["wind_speed_10m"];
  JsonObject dy = d["daily"];
  for (int i = 0; i < 4; i++) { wx.hi[i] = dy["temperature_2m_max"][i]; wx.lo[i] = dy["temperature_2m_min"][i]; wx.dcode[i] = dy["weather_code"][i]; }
  wx.city = cfg.city; wx.valid = true; wx.updated = millis();
  return true;
}
const Weather& weather() { return wx; }

// ------------------------------------------------------------------ web server
static WebServer* srv = nullptr;
static FsFile upFile; static bool upOk = false; static String upPath; static bool otaOk = false; static uint32_t otaRebootAt = 0;

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><meta name=viewport content="width=device-width,initial-scale=1"><title>ESP Mobile</title>
<style>body{font:15px system-ui;background:#12141a;color:#eceef2;margin:0;padding:14px;max-width:760px;margin:auto}a{color:#42a5f5;text-decoration:none}
h2{margin:.2em 0}.c{background:#20232a;border-radius:12px;padding:12px;margin:10px 0}td{padding:6px 4px;border-bottom:1px solid #2e323c}button,input[type=file]{background:#2e323c;color:#eceef2;border:0;border-radius:8px;padding:7px 12px;margin:2px}
button.p{background:#266eb4}.r{text-align:right;color:#969ca8}progress{width:100%}</style>
<h2>ESP Mobile</h2><div id=info class=c>...</div>
<div class=c><b id=cwd>/</b><table id=t width=100%></table>
<p><input type=file id=f multiple><button class=p onclick=up()>Upload here</button><button onclick=mk()>New folder</button></p><progress id=pg value=0 max=1 hidden></progress></div>
<div class=c><b>Install app</b> (.app) &rarr; goes to /install on the SD card<br><input type=file id=a accept=.app><button class=p onclick=inst()>Upload app</button></div>
<div class=c><b>Firmware update (OTA)</b><br><input type=file id=o accept=.bin><button class=p onclick=ota()>Flash firmware</button></div>
<div class=c><b>Send a notification to the device</b><br><input id=nt size=30> <button onclick="fetch('/api/notify?t='+encodeURIComponent(nt.value),{method:'POST'});nt.value=''">Send</button></div>
<script>
let cwd='/';const $=i=>document.getElementById(i);
async function info(){let j=await (await fetch('/api/info')).json();$('info').innerHTML=j.name+' v'+j.ver+' &middot; '+j.ip+' &middot; heap '+(j.heap>>10)+'K &middot; SD '+j.sd}
async function ls(p){cwd=p;$('cwd').textContent=p;let r=await fetch('/api/ls?p='+encodeURIComponent(p));if(!r.ok){$('t').innerHTML='<tr><td>'+await r.text();return}
let j=await r.json(),h='',pa=p.replace(/\/[^\/]*$/,'')||'/';if(p!='/')h+='<tr><td colspan=3><a href="#" onclick="ls(\''+pa+'\');return false">&larr; ..</a>';
j.sort((a,b)=>b.d-a.d||a.n.localeCompare(b.n));
for(let e of j){let f=(p=='/'?'':p)+'/'+e.n;h+='<tr><td>'+(e.d?'&#128193; <a href="#" onclick="ls(\''+f+'\');return false">'+e.n+'</a>':'<a href="/dl?p='+encodeURIComponent(f)+'">'+e.n+'</a>')+'<td class=r>'+(e.d?'':e.s)+'<td><button onclick="rm(\''+f+'\')">&#128465;</button>'}
$('t').innerHTML=h}
async function rm(f){if(confirm('Delete '+f+'?')){await fetch('/api/rm?p='+encodeURIComponent(f),{method:'POST'});ls(cwd)}}
async function mk(){let n=prompt('Folder name');if(n){await fetch('/api/mkdir?p='+encodeURIComponent((cwd=='/'?'':cwd)+'/'+n),{method:'POST'});ls(cwd)}}
function send(url,files,done){let fd=new FormData();for(let f of files)fd.append('f',f,f.name);let x=new XMLHttpRequest();x.open('POST',url);
$('pg').hidden=false;x.upload.onprogress=e=>{$('pg').value=e.loaded/e.total};x.onload=()=>{$('pg').hidden=true;alert(x.responseText);done()};x.send(fd)}
function up(){if($('f').files.length)send('/api/up?p='+encodeURIComponent(cwd),$('f').files,()=>ls(cwd))}
function inst(){if($('a').files.length)send('/api/up?p=/install',$('a').files,()=>ls(cwd))}
function ota(){if($('o').files.length&&confirm('Flash firmware and reboot?'))send('/api/ota',$('o').files,()=>setTimeout(()=>location.reload(),8000))}
info();ls('/')</script>)HTML";

static bool auth() {
  if (srv->authenticate("esp", cfg.webPass.c_str())) return true;
  srv->requestAuthentication(BASIC_AUTH, "ESP Mobile"); return false;
}
static bool safePath(String& p) {
  if (!p.startsWith("/")) p = "/" + p;
  if (p.indexOf("..") >= 0 || p.indexOf('\\') >= 0) return false;
  while (p.length() > 1 && p.endsWith("/")) p.remove(p.length() - 1);
  return true;
}
static String jsonEsc(const String& s) { String o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((uint8_t)c >= 32) o += c; } return o; }

static void uploadHandler() {
  HTTPUpload& u = srv->upload();
  if (u.status == UPLOAD_FILE_START) {
    upOk = false; upFile.close();
    String dir = srv->arg("p"); if (!safePath(dir) || !storage::ready()) return;
    String name = storage::baseName(u.filename); if (name.indexOf("..") >= 0 || !name.length()) return;
    storage::mkdirs(dir);
    upPath = storage::join(dir, name);
    upFile = storage::open(upPath, O_WRONLY | O_CREAT | O_TRUNC); upOk = (bool)upFile;
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upOk && upFile.write(u.buf, u.currentSize) != u.currentSize) upOk = false;
    if (idleHook) idleHook();
  } else if (u.status == UPLOAD_FILE_END) {
    upFile.close(); storage::invalidateFree();
    if (upOk && uploadedCb) uploadedCb(upPath);
  } else if (u.status == UPLOAD_FILE_ABORTED) { upFile.close(); upOk = false; }
}

static void otaUpload() {
  HTTPUpload& u = srv->upload();
  if (u.status == UPLOAD_FILE_START) { otaOk = false; otaOk = Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH); }
  else if (u.status == UPLOAD_FILE_WRITE) {
    if (otaOk && u.totalSize == u.currentSize && u.buf[0] != 0xE9) { otaOk = false; Update.abort(); }
    if (otaOk && Update.write(u.buf, u.currentSize) != u.currentSize) { otaOk = false; Update.abort(); }
    if (idleHook) idleHook();
  } else if (u.status == UPLOAD_FILE_END) { if (otaOk) otaOk = Update.end(true); }
  else if (u.status == UPLOAD_FILE_ABORTED) { Update.abort(); otaOk = false; }
}

void webStart() {
  if (srv || !connected()) return;
  srv = new WebServer(80);
  srv->on("/", HTTP_GET, [] { if (!auth()) return; srv->send_P(200, "text/html", PAGE); });
  srv->on("/api/info", HTTP_GET, [] {
    if (!auth()) return;
    String j = "{\"name\":\"" + jsonEsc(cfg.devName) + "\",\"ver\":\"" FW_VERSION "\",\"ip\":\"" + ip() + "\",\"heap\":" + String(ESP.getFreeHeap()) +
               ",\"sd\":\"" + jsonEsc(storage::stateText()) + "\"}";
    srv->send(200, "application/json", j);
  });
  srv->on("/api/ls", HTTP_GET, [] {
    if (!auth()) return; String p = srv->arg("p"); if (!safePath(p)) { srv->send(400, "text/plain", "bad path"); return; }
    std::vector<storage::DirEntry> es;
    if (!storage::listDir(p, es)) { srv->send(404, "text/plain", storage::ready() ? "no such folder" : storage::stateText()); return; }
    String j = "["; bool first = true;
    for (auto& e : es) { if (!first) j += ","; first = false; j += "{\"n\":\"" + jsonEsc(e.name) + "\",\"d\":" + (e.isDir ? "1" : "0") + ",\"s\":\"" + storage::humanSize(e.size) + "\"}"; }
    srv->send(200, "application/json", j + "]");
  });
  srv->on("/dl", HTTP_GET, [] {
    if (!auth()) return; String p = srv->arg("p"); if (!safePath(p)) { srv->send(400, "text/plain", "bad path"); return; }
    FsFile f = storage::open(p); if (!f || f.isDir()) { srv->send(404, "text/plain", "not found"); return; }
    srv->setContentLength(f.fileSize()); srv->sendHeader("Content-Disposition", "attachment; filename=\"" + storage::baseName(p) + "\"");
    srv->send(200, "application/octet-stream", "");
    WiFiClient cl = srv->client(); static uint8_t buf[1460]; int n;
    while ((n = f.read(buf, sizeof buf)) > 0) { if (cl.write(buf, n) != (size_t)n) break; if (idleHook) idleHook(); }
    f.close();
  });
  srv->on("/api/rm", HTTP_POST, [] {
    if (!auth()) return; String p = srv->arg("p"); if (!safePath(p) || p == "/") { srv->send(400, "text/plain", "bad path"); return; }
    srv->send(storage::removeRecursive(p) ? 200 : 500, "text/plain", "ok");
  });
  srv->on("/api/mkdir", HTTP_POST, [] {
    if (!auth()) return; String p = srv->arg("p"); if (!safePath(p)) { srv->send(400, "text/plain", "bad path"); return; }
    srv->send(storage::mkdirs(p) ? 200 : 500, "text/plain", "ok");
  });
  srv->on("/api/up", HTTP_POST, [] { if (!auth()) return; srv->send(upOk ? 200 : 500, "text/plain", upOk ? "Uploaded " + storage::baseName(upPath) : "Upload failed (is the ESP-SDC partition mounted?)"); }, [] { if (srv->authenticate("esp", cfg.webPass.c_str())) uploadHandler(); });
  srv->on("/api/ota", HTTP_POST, [] {
    if (!auth()) return;
    srv->send(otaOk ? 200 : 500, "text/plain", otaOk ? "Firmware OK, rebooting..." : "Firmware rejected: " + String(Update.errorString()));
    if (otaOk) otaRebootAt = millis() + 1200;
  }, [] { if (srv->authenticate("esp", cfg.webPass.c_str())) otaUpload(); });
  srv->on("/api/notify", HTTP_POST, [] { if (!auth()) return; if (toastCb) toastCb("Web: " + srv->arg("t")); srv->send(200, "text/plain", "ok"); });
  srv->onNotFound([] { srv->send(404, "text/plain", "not found"); });
  srv->begin();
}
void webStop() { if (srv) { srv->stop(); delete srv; srv = nullptr; } }
bool webRunning() { return srv != nullptr; }
static void webLoop() {
  if (cfg.webOn && !srv && connected()) webStart();
  if (srv) srv->handleClient();
  if (otaRebootAt && millis() > otaRebootAt) ESP.restart();
}
}  // namespace net
