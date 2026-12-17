// ESP32-S3 N16R8 hub: CSI receiver + localisation + Wi-Fi AP + 3D web UI.
//
// RGB LED (GPIO48 by default, configurable in Settings):
//   blue blink          = booting
//   red fast flicker    = radio / ESP-NOW error
//   green heartbeat     = everything fine, room empty
//   solid red           = person detected
//   yellow 4 Hz blink   = calibrating (leave the room!)
//   magenta N flashes   = N nodes offline (1..3) - checked before green
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include "csi_link.h"
#include "locate.h"

#define FW_VER "1.1.0"

extern const uint8_t three_start[]  asm("_binary_web_three_min_js_gz_start");
extern const uint8_t three_end[]    asm("_binary_web_three_min_js_gz_end");
extern const uint8_t index_start[]  asm("_binary_web_index_html_gz_start");
extern const uint8_t index_end[]    asm("_binary_web_index_html_gz_end");

// ---------------------------------------------------------------- config
struct Cfg {
  float W = 4.0f, D = 3.0f;
  float nx[4] = {0, 4, 4, 0};     // TX1, TX2, RX32, HUB
  float ny[4] = {0, 0, 3, 3};
  float sigma = 0.45f;            // link width (m of excess path)
  float sens  = 1.0f;             // detection sensitivity
  float zone  = 0.5f;             // zone strictness 0..1 (higher = ignore activity outside the area)
  float smooth = 0.25f;           // position smoothing (heat-map blend per update; lower = steadier)
  uint8_t holdS = 4;              // seconds to keep 'present' after the last movement
  uint8_t ledBright = 40;         // 0..100 (0 = LED off)
  uint8_t ledPin = 48;            // 48 (v1.0 boards) or 38 (v1.1 boards)
  char ssid[33] = "WiFiSense";
  char pass[64] = "sense1234";
} cfg;

struct Base { float muC[4], sdC[4], muR[4], sdR[4]; uint8_t q[4]; bool valid; } base;   // q: 0 good,1 noisy,2 unstable,3 no data
Preferences pref;
WebServer server(80);
CsiLinks links;
Locator loc;

static const uint8_t L_TX[4] = {0, 1, 0, 1};
static const uint8_t L_RX[4] = {2, 3, 3, 2};
static const char* NODE_NAME[4] = {"TX1 (ESP8266)", "TX2 (ESP8266)", "RX (ESP32)", "HUB (ESP32-S3)"};

struct LinkLive { bool alive, csiOk; float csiAct, rssiAct, rssi; uint8_t pps; float z, zs; } L[4];
bool nodeOnline[4] = {false, false, false, true};

// stats forwarded by the ESP32 receiver
StatsPkt remStats; volatile uint32_t lastStats = 0;
uint8_t BCAST[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
bool radioOk = false;

// detection state
bool present = false, nearby = false; uint32_t holdUntil = 0; uint8_t hist = 0; float inZoneScore = 1;
float px = 0, py = 0, conf = 0; bool havePos = false;
float sumZ = 0, maxZ = 0;

// calibration
bool calibOn = false; uint32_t calibStart = 0; const uint32_t CALIB_MS = 32000;
const int MAXS = 170; static float sC[4][MAXS], sR[4][MAXS]; static int sN[4];

// ---------------------------------------------------------------- storage
void defaultsBase() {
  for (int i = 0; i < 4; i++) { base.muC[i] = 0.05f; base.sdC[i] = 0.02f; base.muR[i] = 1.0f; base.sdR[i] = 0.6f; base.q[i] = 3; }
  base.valid = false;
}
void saveCfg() {
  pref.begin("sense", false);
  pref.putFloat("W", cfg.W); pref.putFloat("D", cfg.D);
  pref.putBytes("nx", cfg.nx, sizeof(cfg.nx)); pref.putBytes("ny", cfg.ny, sizeof(cfg.ny));
  pref.putFloat("sig", cfg.sigma); pref.putFloat("sens", cfg.sens);
  pref.putFloat("zone", cfg.zone); pref.putFloat("smo", cfg.smooth); pref.putUChar("hold", cfg.holdS);
  pref.putUChar("led", cfg.ledBright); pref.putUChar("ledPin", cfg.ledPin);
  pref.putString("ssid", cfg.ssid); pref.putString("pass", cfg.pass);
  pref.end();
}
void saveBase() { pref.begin("sense", false); pref.putBytes("base", &base, sizeof(base)); pref.end(); }
void loadCfg() {
  defaultsBase();
  pref.begin("sense", true);
  if (pref.isKey("W")) {
    cfg.W = pref.getFloat("W", 4); cfg.D = pref.getFloat("D", 3);
    pref.getBytes("nx", cfg.nx, sizeof(cfg.nx)); pref.getBytes("ny", cfg.ny, sizeof(cfg.ny));
    cfg.sigma = pref.getFloat("sig", 0.45f); cfg.sens = pref.getFloat("sens", 1.0f);
    cfg.zone = pref.getFloat("zone", 0.5f); cfg.smooth = pref.getFloat("smo", 0.25f); cfg.holdS = pref.getUChar("hold", 4);
    cfg.ledBright = pref.getUChar("led", 40); cfg.ledPin = pref.getUChar("ledPin", 48);
    String s = pref.getString("ssid", cfg.ssid); strlcpy(cfg.ssid, s.c_str(), sizeof(cfg.ssid));
    s = pref.getString("pass", cfg.pass); strlcpy(cfg.pass, s.c_str(), sizeof(cfg.pass));
  }
  if (pref.isKey("base") && pref.getBytesLength("base") == sizeof(base)) pref.getBytes("base", &base, sizeof(base));
  pref.end();
}
void rebuildLocator() {
  LocCfg c; c.W = cfg.W; c.D = cfg.D; c.sigma = cfg.sigma;
  c.strict = 0.20f + 0.30f * cfg.zone; c.fitMax = 0.90f - 0.65f * cfg.zone; c.heatAlpha = cfg.smooth;
  float ax[4], ay[4], bx[4], by[4];
  for (int i = 0; i < 4; i++) { ax[i] = cfg.nx[L_TX[i]]; ay[i] = cfg.ny[L_TX[i]]; bx[i] = cfg.nx[L_RX[i]]; by[i] = cfg.ny[L_RX[i]]; }
  loc.build(c, ax, ay, bx, by);
  havePos = false;
}

// ---------------------------------------------------------------- radio
void onOther(const uint8_t*, const uint8_t* d, int len) {
  if (len == (int)sizeof(StatsPkt)) {
    const StatsPkt* s = (const StatsPkt*)d;
    if (s->magic == WS_MAGIC && s->type == PKT_STATS) { memcpy(&remStats, s, sizeof(StatsPkt)); lastStats = millis(); }
  }
}
void sendStatus() {
  StatusPkt s; s.magic = WS_MAGIC; s.type = PKT_STATUS; s.present = present; s.calib = calibOn;
  s.online = 0; for (int i = 0; i < 4; i++) if (nodeOnline[i]) s.online |= 1 << i;
  esp_now_send(BCAST, (uint8_t*)&s, sizeof(s));
}
void startRadio() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  const char* pw = strlen(cfg.pass) >= 8 ? cfg.pass : nullptr;
  WiFi.softAP(cfg.ssid, pw, WS_CHANNEL, 0, 6);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  if (esp_now_init() == ESP_OK) {
    esp_now_peer_info_t p; memset(&p, 0, sizeof(p));
    memcpy(p.peer_addr, BCAST, 6); p.channel = WS_CHANNEL; p.ifidx = WIFI_IF_STA; p.encrypt = false;
    esp_now_add_peer(&p);
    links.begin(onOther);
    radioOk = true;
  }
}

// ---------------------------------------------------------------- processing
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static void sortF(float* a, int n) { for (int i = 1; i < n; i++) { float v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
// robust statistics: median, sigma = max(1.4826*MAD, (p95-median)/1.645) * 1.15  (so ~5% of quiet windows exceed z=1.6)
static void robust(const float* in, int n, float floorSd, float& mu, float& sd, float& halfDiff) {
  static float t[MAXS], dv[MAXS];
  memcpy(t, in, n * sizeof(float)); sortF(t, n);
  float med = t[n / 2], p95 = t[(int)(n * 0.95f)];
  for (int i = 0; i < n; i++) dv[i] = fabsf(in[i] - med);
  sortF(dv, n);
  float mad = 1.4826f * dv[n / 2];
  mu = med; sd = fmaxf(fmaxf(mad, (p95 - med) / 1.645f) * 1.15f, floorSd);
  float a = 0, b = 0; int h = n / 2; for (int i = 0; i < h; i++) a += in[i]; for (int i = h; i < n; i++) b += in[i];
  halfDiff = fabsf(a / h - b / (n - h));
}
void finishCalib() {
  bool any = false;
  for (int i = 0; i < 4; i++) {
    if (sN[i] < 40) { base.q[i] = 3; continue; }
    float mc, sc, hc, mr, sr, hr;
    robust(sC[i], sN[i], 0.004f, mc, sc, hc); robust(sR[i], sN[i], 0.15f, mr, sr, hr);
    base.muC[i] = mc; base.sdC[i] = sc; base.muR[i] = mr; base.sdR[i] = sr;
    uint8_t q = 0;
    if (hc > 2.5f * sc && hr > 2.5f * sr) q = 2;              // drifted during calibration -> someone moved / interference
    else if (sc > 1.0f * mc && sr > 1.0f * mr) q = 1;         // very noisy link
    base.q[i] = q; any = true;
  }
  if (any) { base.valid = true; saveBase(); }
  calibOn = false; hist = 0; holdUntil = 0; inZoneScore = 1;
}
void processWindow(uint32_t now) {
  links.roll(now);
  bool rxAlive = (now - lastStats) < 1500 && lastStats != 0;
  // local links: TX2->HUB (1), TX1->HUB (2)
  const int lt[2] = {2, 1};   // link index for links.t[0] (TX1) and t[1] (TX2)
  for (int k = 0; k < 2; k++) {
    LinkOut& o = links.t[k].out; LinkLive& l = L[lt[k]];
    l.alive = o.alive; l.csiOk = o.csiOk; l.csiAct = o.csiAct; l.rssiAct = o.rssiAct; l.rssi = o.rssiAvg; l.pps = o.pps;
  }
  // remote links: TX1->RX (0), TX2->RX (3)
  const int rt[2] = {0, 3};
  for (int k = 0; k < 2; k++) {
    LinkLive& l = L[rt[k]];
    StatsPkt s = remStats;
    if (rxAlive && s.n >= 2 && (s.l[k].flags & 2)) {
      l.alive = true; l.csiOk = s.l[k].flags & 1; l.csiAct = s.l[k].csiAct / 1000.0f; l.rssiAct = s.l[k].rssiAct / 1000.0f;
      l.rssi = s.l[k].rssi; l.pps = s.l[k].pps;
    } else { l.alive = false; l.csiOk = false; l.csiAct = l.rssiAct = 0; l.pps = 0; }
  }
  nodeOnline[NODE_TX1] = L[0].alive || L[2].alive;
  nodeOnline[NODE_TX2] = L[1].alive || L[3].alive;
  nodeOnline[NODE_RX32] = rxAlive;
  nodeOnline[NODE_HUB] = radioOk;

  if (calibOn) {
    for (int i = 0; i < 4; i++) if (L[i].alive && sN[i] < MAXS) { sC[i][sN[i]] = L[i].csiAct; sR[i][sN[i]] = L[i].rssiAct; sN[i]++; }
    if (now - calibStart >= CALIB_MS) { finishCalib(); }
  }

  // z-scores against the calibrated empty-room baseline
  sumZ = 0; maxZ = 0; int alive = 0, strong = 0;
  float zn[4]; bool w[4];
  float thr = 4.0f / cfg.sens;
  for (int i = 0; i < 4; i++) {
    LinkLive& l = L[i];
    float zc = (l.csiAct - base.muC[i]) / base.sdC[i];
    float zr = (l.rssiAct - base.muR[i]) / base.sdR[i];
    float z = l.csiOk ? fmaxf(zc, 0.6f * zr) : 0.8f * zr;
    z = clampf(z, 0, 14);
    if (!l.alive || base.q[i] == 3) z = 0;
    l.z = z; l.zs += 0.30f * (z - l.zs);
    w[i] = l.alive;
    zn[i] = clampf(l.zs / 8.0f, 0, 1);
    if (l.alive) { alive++; sumZ += l.zs; if (l.zs > maxZ) maxZ = l.zs; if (l.zs > thr) strong++; }
  }
  // slow drift tracking of the baseline while the room has been quiet for a while
  if (base.valid && !calibOn && !present && !nearby && now > holdUntil + 10000 && maxZ < 1.5f)
    for (int i = 0; i < 4; i++) if (L[i].alive && base.q[i] != 3) { base.muC[i] += 0.002f * (L[i].csiAct - base.muC[i]); base.muR[i] += 0.002f * (L[i].rssiAct - base.muR[i]); }

  bool rawNow = base.valid && !calibOn && ((alive >= 2 && strong >= 2) || maxZ > 1.6f * thr);
  hist = (hist << 1) | (rawNow ? 1 : 0);
  bool confirmed = __builtin_popcount(hist) >= 4;            // >=4 of the last 8 windows (1.6 s) -> ignores single spikes
  if (confirmed && rawNow) holdUntil = now + (uint32_t)cfg.holdS * 1000;
  bool active = !calibOn && base.valid && now < holdUntil;
  if (!active) { present = nearby = false; havePos = false; conf = 0; inZoneScore = 1; loc.reset(); return; }
  if (confirmed && rawNow) {
    float ox, oy, cf;
    int r = loc.locate(zn, w, ox, oy, cf);
    if (r == 1) { inZoneScore += 0.4f * (1 - inZoneScore); if (!havePos) { px = ox; py = oy; } else { px += 0.5f * (ox - px); py += 0.5f * (oy - py); } conf = cf; havePos = true; }
    else if (r == 2) { inZoneScore += 0.4f * (0 - inZoneScore); }
    else { inZoneScore += 0.4f * (1 - inZoneScore); }        // too few links to tell: assume inside
  }
  bool inside = inZoneScore > 0.5f;
  present = inside; nearby = !inside; if (nearby) { havePos = false; loc.reset(); }
}

// ---------------------------------------------------------------- LED
void ledWrite(uint8_t r, uint8_t g, uint8_t b) {
  if (!cfg.ledBright || !cfg.ledPin) { neopixelWrite(cfg.ledPin ? cfg.ledPin : 48, 0, 0, 0); return; }
  float k = cfg.ledBright / 100.0f;
  neopixelWrite(cfg.ledPin, r * k, g * k, b * k);
}
void ledTick(uint32_t now) {
  static uint32_t last = 0; if (now - last < 30) return; last = now;
  if (now < 2500 && !radioOk) { ledWrite(0, 0, ((now / 150) & 1) ? 255 : 0); return; }
  if (!radioOk) { ledWrite(((now / 60) & 1) ? 255 : 0, 0, 0); return; }
  if (calibOn) { ledWrite(((now / 125) & 1) ? 255 : 0, ((now / 125) & 1) ? 190 : 0, 0); return; }
  if (present) { ledWrite(255, 0, 0); return; }
  if (nearby) { ledWrite(255, 90, 0); return; }
  int off = 0; for (int i = 0; i < 3; i++) if (!nodeOnline[i]) off++;
  if (off) {          // N flashes then a pause
    uint32_t cyc = now % 2400; uint32_t slot = cyc / 300;
    bool on = slot < (uint32_t)off * 2 && (slot % 2 == 0) && (cyc % 300) < 160;
    ledWrite(on ? 255 : 0, 0, on ? 255 : 0); return;
  }
  uint32_t m = now % 2000; ledWrite(0, (m < 120) ? 255 : 12, 0);
}

// ---------------------------------------------------------------- web
void sendGz(const uint8_t* s, const uint8_t* e, const char* type, bool cache) {
  server.sendHeader("Content-Encoding", "gzip");
  if (cache) server.sendHeader("Cache-Control", "max-age=86400");
  server.send_P(200, type, (const char*)s, e - s);
}
String stateJson() {
  JsonDocument d;
  uint32_t now = millis();
  d["t"] = now; d["ver"] = FW_VER;
  d["present"] = present; d["nearby"] = nearby; d["calib"] = calibOn; d["prog"] = calibOn ? (int)((now - calibStart) * 100 / CALIB_MS) : (base.valid ? 100 : 0);
  d["baseline"] = base.valid; d["calSec"] = (int)(CALIB_MS / 1000);
  d["x"] = px; d["y"] = py; d["conf"] = conf; d["pos"] = present && havePos;
  d["sum"] = sumZ; d["max"] = maxZ; d["heap"] = ESP.getFreeHeap(); d["psram"] = ESP.getFreePsram();
  JsonArray n = d["nodes"].to<JsonArray>();
  for (int i = 0; i < 4; i++) { JsonObject o = n.add<JsonObject>(); o["id"] = i; o["name"] = NODE_NAME[i]; o["on"] = nodeOnline[i]; }
  JsonArray ls = d["links"].to<JsonArray>();
  for (int i = 0; i < 4; i++) {
    JsonObject o = ls.add<JsonObject>();
    o["q"] = base.q[i]; o["mu"] = serialized(String(base.muC[i], 3)); o["sd"] = serialized(String(base.sdC[i], 3));
    o["a"] = L_TX[i]; o["b"] = L_RX[i]; o["on"] = L[i].alive; o["csi"] = L[i].csiOk;
    o["z"] = serialized(String(L[i].zs, 2)); o["rssi"] = (int)L[i].rssi; o["pps"] = L[i].pps;
    o["ca"] = serialized(String(L[i].csiAct, 3)); o["ra"] = serialized(String(L[i].rssiAct, 2));
  }
  if (present && havePos) {
    String h; int n2 = loc.gw * loc.gh; h.reserve(n2);
    for (int k = 0; k < n2; k++) { int v = (int)(loc.heat[k] * 15.0f + 0.5f); h += "0123456789abcdef"[v < 0 ? 0 : (v > 15 ? 15 : v)]; }
    d["heat"] = h;
  }
  d["gw"] = loc.gw; d["gh"] = loc.gh;
  String out; serializeJson(d, out); return out;
}
String configJson() {
  JsonDocument d;
  d["W"] = cfg.W; d["D"] = cfg.D; d["sigma"] = cfg.sigma; d["sens"] = cfg.sens; d["zone"] = cfg.zone; d["smooth"] = cfg.smooth; d["hold"] = cfg.holdS;
  d["led"] = cfg.ledBright; d["ledPin"] = cfg.ledPin; d["ssid"] = cfg.ssid; d["pass"] = cfg.pass;
  JsonArray a = d["nodes"].to<JsonArray>();
  for (int i = 0; i < 4; i++) { JsonObject o = a.add<JsonObject>(); o["x"] = cfg.nx[i]; o["y"] = cfg.ny[i]; o["name"] = NODE_NAME[i]; }
  String out; serializeJson(d, out); return out;
}
void startCalib() {
  memset(sN, 0, sizeof(sN)); calibOn = true; hist = 0; calibStart = millis(); present = nearby = false; holdUntil = 0; havePos = false;
  for (int i = 0; i < 4; i++) L[i].zs = 0;
}
bool needReboot = false; uint32_t rebootAt = 0;

void setupWeb() {
  server.on("/", HTTP_GET, []() { sendGz(index_start, index_end, "text/html", false); });
  server.on("/three.min.js", HTTP_GET, []() { sendGz(three_start, three_end, "application/javascript", true); });
  server.on("/api/state", HTTP_GET, []() { server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", stateJson()); });
  server.on("/api/config", HTTP_GET, []() { server.send(200, "application/json", configJson()); });
  server.on("/api/config", HTTP_POST, []() {
    JsonDocument d; if (deserializeJson(d, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
    bool radio = false;
    if (d["W"].is<float>()) cfg.W = clampf(d["W"], 1, 30);
    if (d["D"].is<float>()) cfg.D = clampf(d["D"], 1, 30);
    if (d["sigma"].is<float>()) cfg.sigma = clampf(d["sigma"], 0.15f, 2.0f);
    if (d["sens"].is<float>()) cfg.sens = clampf(d["sens"], 0.3f, 3.0f);
    if (d["zone"].is<float>()) cfg.zone = clampf(d["zone"], 0, 1);
    if (d["smooth"].is<float>()) cfg.smooth = clampf(d["smooth"], 0.05f, 0.6f);
    if (d["hold"].is<int>()) cfg.holdS = constrain((int)d["hold"], 1, 30);
    if (d["led"].is<int>()) cfg.ledBright = constrain((int)d["led"], 0, 100);
    if (d["ledPin"].is<int>()) { int p = d["ledPin"]; if (p >= 0 && p <= 48 && p != 35 && p != 36 && p != 37) cfg.ledPin = p; }
    if (d["nodes"].is<JsonArray>()) { int i = 0; for (JsonObject o : d["nodes"].as<JsonArray>()) { if (i > 3) break; cfg.nx[i] = o["x"] | cfg.nx[i]; cfg.ny[i] = o["y"] | cfg.ny[i]; i++; } }
    if (d["ssid"].is<const char*>() && strlen(d["ssid"]) >= 1 && strcmp(d["ssid"], cfg.ssid)) { strlcpy(cfg.ssid, d["ssid"], sizeof(cfg.ssid)); radio = true; }
    if (d["pass"].is<const char*>() && strcmp(d["pass"], cfg.pass)) { strlcpy(cfg.pass, d["pass"], sizeof(cfg.pass)); radio = true; }
    saveCfg(); rebuildLocator();
    if (radio) { needReboot = true; rebootAt = millis() + 1500; }
    server.send(200, "application/json", String("{\"ok\":true,\"reboot\":") + (radio ? "true" : "false") + "}");
  });
  server.on("/api/calibrate", HTTP_POST, []() { startCalib(); server.send(200, "application/json", "{\"ok\":true}"); });
  server.on("/api/calibrate/cancel", HTTP_POST, []() { calibOn = false; server.send(200, "application/json", "{\"ok\":true}"); });
  server.on("/api/baseline/reset", HTTP_POST, []() { defaultsBase(); saveBase(); server.send(200, "application/json", "{\"ok\":true}"); });
  server.on("/api/reboot", HTTP_POST, []() { server.send(200, "application/json", "{\"ok\":true}"); needReboot = true; rebootAt = millis() + 600; });
  server.on("/api/factory", HTTP_POST, []() { pref.begin("sense", false); pref.clear(); pref.end(); server.send(200, "application/json", "{\"ok\":true}"); needReboot = true; rebootAt = millis() + 800; });
  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
    if (ok) { needReboot = true; rebootAt = millis() + 800; }
  }, []() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
  });
  server.onNotFound([]() { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302, "text/plain", ""); });
  server.begin();
}

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  loadCfg();
  ledWrite(0, 0, 255);
  startRadio();
  rebuildLocator();
  setupWeb();
  Serial.printf("\nWiFiSense HUB %s  AP '%s'  http://%s  radio=%d  PSRAM=%u\n", FW_VER, cfg.ssid, WiFi.softAPIP().toString().c_str(), radioOk, ESP.getPsramSize());
}

void loop() {
  uint32_t now = millis();
  server.handleClient();
  static uint32_t lastWin = 0, lastStat = 0, lastLog = 0;
  if (radioOk && now - lastWin >= WS_WINDOW_MS) { lastWin = now; processWindow(now); }
  if (radioOk && now - lastStat >= 500) { lastStat = now; sendStatus(); }
  ledTick(now);
  if (now - lastLog > 5000) {
    lastLog = now;
    Serial.printf("present=%d pos=(%.2f,%.2f) | z: %.1f %.1f %.1f %.1f | alive %d%d%d%d | csi frames %u\n", present, px, py,
      L[0].zs, L[1].zs, L[2].zs, L[3].zs, L[0].alive, L[1].alive, L[2].alive, L[3].alive, links.csiTotal);
  }
  if (needReboot && now > rebootAt) ESP.restart();
  delay(1);
}
