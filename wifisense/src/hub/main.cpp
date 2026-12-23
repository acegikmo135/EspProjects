// ESP32-S3 N16R8 hub: CSI receiver + localisation + Wi-Fi AP + 3D web UI.
//
// RGB LED (GPIO48 by default, configurable in Settings):
//   blue blink          = booting
//   red fast flicker    = radio / ESP-NOW error
//   green heartbeat     = everything fine, room empty
//   solid red           = person detected
//   yellow 4 Hz blink   = calibrating (leave the room!)
//   orange              = movement near the area but outside the zone
//   cyan blink          = learning positions
//   magenta N flashes   = N nodes offline (1..3) - checked before green
//
// Optional 8 x WS2812B strip (data on GPIO4 by default): left 4 LEDs = hub receiver, right 4 = RX receiver,
// each a bar growing from the outer edge towards the middle. See common/strip.h and the README.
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
#include "detect.h"
#include "nnmodel.h"
#include <LittleFS.h>
#include <Adafruit_NeoPixel.h>
#include "strip.h"

#define FW_VER "3.2.0"
#define CFG_VER 2

extern const uint8_t three_start[]  asm("_binary_web_three_min_js_gz_start");
extern const uint8_t three_end[]    asm("_binary_web_three_min_js_gz_end");
extern const uint8_t index_start[]  asm("_binary_web_index_html_gz_start");
extern const uint8_t index_end[]    asm("_binary_web_index_html_gz_end");

// ---------------------------------------------------------------- config
struct Cfg {
  float W = 2.33f, D = 2.33f;
  // layout seen from above: HUB top-left, RX top-right, TX1 bottom-left, TX2 bottom-right (x right, y down)
  float nx[4] = {0, 2.33f, 2.33f, 0};     // TX1, TX2, RX32, HUB
  float ny[4] = {2.33f, 2.33f, 0, 0};
  float sigma = 0.40f;            // link width (m of excess path) - used by the geometric model only
  float sens  = 1.0f;             // detection sensitivity (threshold = learned threshold / sens)
  float zone  = 0.6f;             // zone strictness 0..1
  float smooth = 0.35f;           // position smoothing (higher = faster)
  uint8_t holdS = 3;              // seconds to keep 'present' after the last movement
  uint8_t ledBright = 40;         // 0..100 (0 = LED off)
  uint8_t ledPin = 48;            // 48 (v1.0 boards) or 38 (v1.1 boards)
  uint8_t stripBright = 25;       // 8x WS2812B strip brightness 0..100 (0 = off)
  uint8_t stripPin = 4;           // strip data pin (needs a reboot to change)
  uint8_t stripMode = 0;          // 0 = presence strength, 1 = radio signal strength (RSSI)
  uint8_t stripFlip = 0;          // 1 = strip is wired from the right
  char ssid[33] = "WiFiSense";
  char pass[64] = "sense1234";
} cfg;

det::Base base;
Preferences pref;
WebServer server(80);
CsiLinks links;
Locator loc;           // geometric model (fallback) + heat-map grid
FpLoc fp;              // learned positions
bool fpValid = false;
det::Detector dt;
det::CalBuf cb;

// ---------------------------------------------------------------- AI: features, recorder, model
struct __attribute__((packed)) Row { uint32_t t; int16_t cls; uint16_t rnd; float f[WS_NF]; };
static_assert(sizeof(Row) == 8 + 4 * WS_NF, "row layout");
Row* rows = nullptr; uint32_t nRows = 0; const uint32_t MAXROWS = 12000;
bool recOn = false; int16_t recCls = 0; uint16_t recRnd = 0; uint32_t recUntil = 0;
float spotX[36], spotY[36]; int nSpotsRec = 0; uint8_t recGrid = 0;

nn::Model model; bool aiEnabled = true, aiUse = false; float aiRad = 0.4f;
float feat[WS_NF], featS[WS_NF]; bool featInit = false;
float pS[64]; bool pInit = false; uint8_t aiHist = 0; uint32_t aiHold = 0; bool aiActive = false;
float aiPE = 1, aiPO = 0, aiPSp = 0;
FeatPkt remFeat; volatile uint32_t lastFeat = 0;
String modelWarn;

static const uint8_t L_TX[4] = {0, 1, 0, 1};
static const uint8_t L_RX[4] = {2, 3, 3, 2};
static const char* NODE_NAME[4] = {"TX1 (ESP8266)", "TX2 (ESP8266)", "RX (ESP32)", "HUB (ESP32-S3)"};

struct LinkLive { bool alive, warm, csiOk, have; float csiAct, rssiAct, rssi; uint8_t pps, cps; } L[4];
uint8_t why[4];     // 0 ok, 1 no signal, 2 warming, 3 too few frames, 4 no baseline
bool nodeOnline[4] = {false, false, false, true};

StatsPkt remStats; volatile uint32_t lastStats = 0;
uint8_t BCAST[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
bool radioOk = false;

// detection / position state
bool present = false, nearby = false;
float px = 0, py = 0, conf = 0; bool havePos = false; float inZoneScore = 1;
bool warming = false;

// calibration
bool calibOn = false; uint32_t calibStart = 0; const uint32_t CALIB_MS = 32000;

// learning positions
struct Learn { bool on = false, rec = false; uint8_t g = 3, spot = 0; uint32_t t0 = 0; float sum[4]; int cnt = 0; } learn;
const uint32_t LEARN_MS = 8000, LEARN_SETTLE = 1500;

// ---------------------------------------------------------------- log ring (shown on the web page)
struct LogLine { uint32_t seq, t; uint8_t src; char txt[200]; };
static LogLine logbuf[40]; static uint32_t logSeq = 0; static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
void logAdd(uint8_t src, const char* txt) {
  portENTER_CRITICAL(&logMux);
  LogLine& l = logbuf[logSeq % 40]; l.seq = ++logSeq; l.t = millis(); l.src = src; strlcpy(l.txt, txt, sizeof(l.txt));
  portEXIT_CRITICAL(&logMux);
}

// ---------------------------------------------------------------- storage
void saveCfg() {
  pref.begin("sense", false);
  pref.putUChar("ver", CFG_VER);
  pref.putFloat("W", cfg.W); pref.putFloat("D", cfg.D);
  pref.putBytes("nx", cfg.nx, sizeof(cfg.nx)); pref.putBytes("ny", cfg.ny, sizeof(cfg.ny));
  pref.putFloat("sig", cfg.sigma); pref.putFloat("sens", cfg.sens);
  pref.putFloat("zone", cfg.zone); pref.putFloat("smo", cfg.smooth); pref.putUChar("hold", cfg.holdS);
  pref.putUChar("led", cfg.ledBright); pref.putUChar("ledPin", cfg.ledPin);
  pref.putUChar("sBr", cfg.stripBright); pref.putUChar("sPin", cfg.stripPin); pref.putUChar("sMode", cfg.stripMode); pref.putUChar("sFlip", cfg.stripFlip);
  pref.putString("ssid", cfg.ssid); pref.putString("pass", cfg.pass);
  pref.end();
}
void saveBase() { pref.begin("sense", false); pref.putBytes("base2", &base, sizeof(base)); pref.end(); }
void saveFp() { pref.begin("sense", false); if (fpValid) pref.putBytes("fp", &fp, sizeof(fp)); else pref.remove("fp"); pref.end(); }
void loadCfg() {
  det::defaults(base);
  pref.begin("sense", true);
  if (pref.getUChar("ver", 0) >= CFG_VER) {                  // older versions: keep the new built-in room defaults
    cfg.W = pref.getFloat("W", cfg.W); cfg.D = pref.getFloat("D", cfg.D);
    pref.getBytes("nx", cfg.nx, sizeof(cfg.nx)); pref.getBytes("ny", cfg.ny, sizeof(cfg.ny));
    cfg.sigma = pref.getFloat("sig", cfg.sigma); cfg.sens = pref.getFloat("sens", cfg.sens);
    cfg.zone = pref.getFloat("zone", cfg.zone); cfg.smooth = pref.getFloat("smo", cfg.smooth); cfg.holdS = pref.getUChar("hold", cfg.holdS);
  }
  cfg.ledBright = pref.getUChar("led", cfg.ledBright); cfg.ledPin = pref.getUChar("ledPin", cfg.ledPin);
  cfg.stripBright = pref.getUChar("sBr", cfg.stripBright); cfg.stripPin = pref.getUChar("sPin", cfg.stripPin); cfg.stripMode = pref.getUChar("sMode", cfg.stripMode); cfg.stripFlip = pref.getUChar("sFlip", cfg.stripFlip);
  String t = pref.getString("ssid", cfg.ssid); strlcpy(cfg.ssid, t.c_str(), sizeof(cfg.ssid));
  t = pref.getString("pass", cfg.pass); strlcpy(cfg.pass, t.c_str(), sizeof(cfg.pass));
  if (pref.getBytesLength("base2") == sizeof(base)) pref.getBytes("base2", &base, sizeof(base));
  if (pref.getBytesLength("fp") == sizeof(fp)) { pref.getBytes("fp", &fp, sizeof(fp)); fpValid = fp.n >= 4 && fabsf(fp.W - cfg.W) < 0.01f && fabsf(fp.D - cfg.D) < 0.01f; }
  pref.end();
  if (!fpValid) fp.n = 0;
}
void rebuildLocator() {
  LocCfg c; c.W = cfg.W; c.D = cfg.D; c.sigma = cfg.sigma;
  c.strict = 0.20f + 0.30f * cfg.zone; c.fitMax = 0.90f - 0.65f * cfg.zone; c.heatAlpha = 0.35f;
  float ax[4], ay[4], bx[4], by[4];
  for (int i = 0; i < 4; i++) { ax[i] = cfg.nx[L_TX[i]]; ay[i] = cfg.ny[L_TX[i]]; bx[i] = cfg.nx[L_RX[i]]; by[i] = cfg.ny[L_RX[i]]; }
  loc.build(c, ax, ay, bx, by);
  havePos = false;
}

// ---------------------------------------------------------------- radio
void onOther(const uint8_t*, const uint8_t* d, int len) {
  if (len == (int)sizeof(FeatPkt)) {
    const FeatPkt* fp_ = (const FeatPkt*)d;
    if (fp_->magic == WS_MAGIC && fp_->type == PKT_FEAT) { memcpy(&remFeat, fp_, sizeof(FeatPkt)); lastFeat = millis(); }
    return;
  }
  if (len == (int)sizeof(LogPkt)) {
    const LogPkt* lp = (const LogPkt*)d;
    if (lp->magic == WS_MAGIC && lp->type == PKT_LOG) { char tmp[201]; memcpy(tmp, lp->text, 200); tmp[200] = 0; logAdd(1, tmp); }
    return;
  }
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

// ---- AI feature vector: per link [13 dev, 13 signed, csiAct, rssiAct, rssi] x4, then 4 valid flags
static void buildFeat(uint32_t now) {
  memset(feat, 0, sizeof(feat));
  const LinkOut* lo[4] = {nullptr, &links.t[1].out, &links.t[0].out, nullptr};       // local: link1 = TX2>HUB, link2 = TX1>HUB
  bool freshR = (now - lastFeat) < 1500 && lastFeat != 0;
  for (int i = 0; i < 4; i++) {
    float* f = feat + i * 29;
    if (lo[i]) {
      const LinkOut& o = *lo[i];
      if (!o.alive || !o.haveF) continue;
      for (int g = 0; g < WS_NG; g++) { f[g] = o.gd[g]; f[WS_NG + g] = o.gs[g]; }
      f[26] = o.wAct; f[27] = o.wRssiAct; f[28] = o.wRssi; feat[116 + i] = 1;
    } else if (freshR) {
      const LinkFeat& r = remFeat.l[i == 0 ? 0 : 1];
      if (!(r.flags & 1)) continue;
      for (int g = 0; g < WS_NG; g++) { f[g] = r.gd[g] / 600.0f; f[WS_NG + g] = r.gs[g] / 300.0f; }
      f[26] = r.csiAct / 1000.0f; f[27] = r.rssiAct / 1000.0f; f[28] = r.rssi; feat[116 + i] = 1;
    }
  }
}
static void recordRow(uint32_t now) {
  if (!recOn) return;
  if (now >= recUntil || !rows || nRows >= MAXROWS) { recOn = false; return; }
  Row& r = rows[nRows++]; r.t = now; r.cls = recCls; r.rnd = recRnd; memcpy(r.f, feat, sizeof(feat));
}
static void makeRecSpots(int g) {
  float m = fmaxf(0.3f, 0.15f * fminf(cfg.W, cfg.D)); nSpotsRec = 0; recGrid = g;
  for (int j = 0; j < g; j++) for (int i = 0; i < g; i++) { spotX[nSpotsRec] = m + (cfg.W - 2 * m) * i / (g - 1); spotY[nSpotsRec] = m + (cfg.D - 2 * m) * j / (g - 1); nSpotsRec++; }
}
static bool loadModelFile() {
  modelWarn = ""; model.freeAll();
  File f = LittleFS.open("/model.bin", "r"); if (!f) return false;
  size_t n = f.size(); if (n < 64 || n > 200000) { f.close(); return false; }
  uint8_t* buf = (uint8_t*)malloc(n); if (!buf) { f.close(); return false; }
  f.read(buf, n); f.close();
  bool ok = model.load(buf, n); free(buf);
  if (ok && model.nIn != WS_NF) { model.freeAll(); modelWarn = "model has the wrong number of inputs"; return false; }
  if (ok) {
    float md = 9; for (int a = 0; a < model.nSpots; a++) for (int b = a + 1; b < model.nSpots; b++) { float d = hypotf(model.spots[2*a] - model.spots[2*b], model.spots[2*a+1] - model.spots[2*b+1]); if (d < md) md = d; }
    aiRad = fmaxf(0.25f, 0.7f * md);
  }
  return ok;
}
static bool aiRun(uint32_t now) {
  bool sizeOk = model.ok && fabsf(model.W - cfg.W) < 0.06f && fabsf(model.D - cfg.D) < 0.06f;
  if (model.ok && !sizeOk) modelWarn = "model was trained for a different room size - AI is off"; else if (model.ok) modelWarn = "";
  aiUse = sizeOk && aiEnabled && !learn.on && !calibOn;
  if (!aiUse) { pInit = false; featInit = false; aiHist = 0; aiActive = false; return false; }
  if (!featInit) { memcpy(featS, feat, sizeof(feat)); featInit = true; } else for (int k = 0; k < WS_NF; k++) featS[k] += model.emaA * (feat[k] - featS[k]);
  float pr[64]; model.forward(featS, pr);
  if (!pInit) { memcpy(pS, pr, 4 * model.nOut); pInit = true; } else for (int k = 0; k < model.nOut; k++) pS[k] += 0.5f * (pr[k] - pS[k]);
  aiPE = pS[0]; aiPO = pS[1]; aiPSp = 0; for (int k = 0; k < model.nSpots; k++) aiPSp += pS[2 + k];
  float thrOn = clampf(0.65f / cfg.sens, 0.25f, 0.92f), pres = 1 - aiPE;
  bool on = pres >= thrOn; aiHist = (aiHist << 1) | (on ? 1 : 0);
  if ((aiHist & 3) == 3 || (aiActive && pres >= 0.5f * thrOn)) aiHold = now + (uint32_t)cfg.holdS * 1000;
  aiActive = now < aiHold;
  if (!aiActive) { present = nearby = false; havePos = false; conf = 0; return true; }
  bool inside = aiPSp >= aiPO;
  if (on && inside) {
    float sw = 0, sx = 0, sy = 0, wmax = 0;
    for (int k = 0; k < model.nSpots; k++) { float w = pS[2 + k] * pS[2 + k]; sw += w; sx += w * model.spots[2 * k]; sy += w * model.spots[2 * k + 1]; if (pS[2 + k] > wmax) wmax = pS[2 + k]; }
    if (sw > 0) { float ox = sx / sw, oy = sy / sw; if (!havePos) { px = ox; py = oy; } else { px += cfg.smooth * (ox - px); py += cfg.smooth * (oy - py); } havePos = true; conf = clampf(wmax / (aiPSp + 1e-6f), 0, 1) * 0.5f + 0.5f * clampf(aiPSp, 0, 1); }
  }
  if (!inside) havePos = false;
  present = inside; nearby = !inside;
  return true;
}

void finishCalib() {
  if (det::finishCalibration(cb, base)) saveBase();
  calibOn = false; dt.reset(); inZoneScore = 1;
}

void processWindow(uint32_t now) {
  links.roll(now);
  bool rxAlive = (now - lastStats) < 1500 && lastStats != 0;
  const int lt[2] = {2, 1};   // local links: TX1->HUB (2), TX2->HUB (1)
  for (int k = 0; k < 2; k++) {
    LinkOut& o = links.t[k].out; LinkLive& l = L[lt[k]];
    l.alive = o.alive; l.warm = o.warm; l.csiOk = o.csiOk; l.have = o.haveR; l.cps = o.cps; l.csiAct = o.csiAct; l.rssiAct = o.rssiAct; l.rssi = o.rssiAvg; l.pps = o.pps;
  }
  const int rt[2] = {0, 3};   // remote links: TX1->RX (0), TX2->RX (3)
  static uint32_t aliveSince[2] = {0, 0};
  for (int k = 0; k < 2; k++) {
    LinkLive& l = L[rt[k]];
    StatsPkt s = remStats;
    if (rxAlive && s.n >= 2 && (s.l[k].flags & 2)) {
      if (!aliveSince[k]) aliveSince[k] = now;
      // (older RX firmware has no warm flag, so fall back to 6 s of continuous reception)
      l.alive = true; l.warm = (s.l[k].flags & 4) || (now - aliveSince[k] > 6000);
      l.csiOk = s.l[k].flags & 1; l.have = s.l[k].flags & 8; l.cps = 0;
      l.csiAct = s.l[k].csiAct / 1000.0f; l.rssiAct = s.l[k].rssiAct / 1000.0f;
      l.rssi = s.l[k].rssi; l.pps = s.l[k].pps;
    } else { aliveSince[k] = 0; l.alive = l.warm = l.csiOk = l.have = false; l.csiAct = l.rssiAct = 0; l.pps = 0; }
  }
  nodeOnline[NODE_TX1] = L[0].alive || L[2].alive;
  nodeOnline[NODE_TX2] = L[1].alive || L[3].alive;
  nodeOnline[NODE_RX32] = rxAlive;
  nodeOnline[NODE_HUB] = radioOk;
  buildFeat(now);
  if (!calibOn) recordRow(now);

  float csi[4], rs[4]; bool valid[4], cok[4]; warming = false;
  for (int i = 0; i < 4; i++) {
    csi[i] = L[i].csiAct; rs[i] = L[i].rssiAct; cok[i] = L[i].csiOk;
    valid[i] = L[i].alive && L[i].warm && (L[i].csiOk || L[i].have);      // a warmed-up link with enough frames
    why[i] = !L[i].alive ? 1 : (!L[i].warm ? 2 : (!(L[i].csiOk || L[i].have) ? 3 : ((base.valid && base.q[i] == 3) ? 4 : 0)));
    if (L[i].alive && !L[i].warm) warming = true;
  }
  if (calibOn) {
    cb.add(csi, rs, valid, cok);
    if (now - calibStart >= CALIB_MS) finishCalib();
    return;
  }
  dt.step(base, csi, rs, valid, cok, now, cfg.sens, (uint32_t)cfg.holdS * 1000);

  // slow drift tracking of the baseline while the room has been quiet for a while
  if (base.valid && !dt.active && dt.S < 0.8f && now > dt.holdUntil + 10000)
    for (int i = 0; i < 4; i++) if (valid[i] && base.q[i] != 3) { base.muC[i] += 0.002f * (csi[i] - base.muC[i]); base.muR[i] += 0.002f * (rs[i] - base.muR[i]); }

  // learning positions: average the disturbance vector while the person moves around the marked spot
  if (learn.on && learn.rec) {
    uint32_t el = now - learn.t0;
    if (el > LEARN_SETTLE) { for (int i = 0; i < 4; i++) learn.sum[i] += dt.zs[i]; learn.cnt++; }
    if (el >= LEARN_MS) {
      learn.rec = false;
      if (learn.cnt >= 10) {
        for (int i = 0; i < 4; i++) fp.v[learn.spot][i] = learn.sum[i] / learn.cnt;
        learn.spot++;
        if (learn.spot >= fp.n) { fpValid = true; learn.on = false; saveFp(); }
      }
    }
  }

  if (aiRun(now)) return;
  if (!dt.active) { present = nearby = false; havePos = false; conf = 0; inZoneScore = 1; loc.reset(); return; }
  if (dt.rawOn || dt.confirmed) {
    float ox = 0, oy = 0, cf = 0; int r;
    if (fpValid) r = fp.locate(dt.zs, valid, cfg.zone, ox, oy, cf);
    else {
      float zn[4]; for (int i = 0; i < 4; i++) zn[i] = clampf(dt.zs[i] / 8.0f, 0, 1);
      r = loc.locate(zn, valid, ox, oy, cf);
    }
    if (r == 1) {
      inZoneScore += 0.4f * (1 - inZoneScore);
      if (!havePos) { px = ox; py = oy; } else { px += cfg.smooth * (ox - px); py += cfg.smooth * (oy - py); }
      conf = cf; havePos = true;
    } else if (r == 2) inZoneScore += 0.4f * (0 - inZoneScore);
    else inZoneScore += 0.4f * (1 - inZoneScore);          // too few links to tell -> assume inside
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
  if (learn.on) { ledWrite(0, ((now / 200) & 1) ? 200 : 0, ((now / 200) & 1) ? 255 : 0); return; }
  if (present) { ledWrite(255, 0, 0); return; }
  if (nearby) { ledWrite(255, 90, 0); return; }
  int off = 0; for (int i = 0; i < 3; i++) if (!nodeOnline[i]) off++;
  if (off) {
    uint32_t cyc = now % 2400; uint32_t slot = cyc / 300;
    bool on = slot < (uint32_t)off * 2 && (slot % 2 == 0) && (cyc % 300) < 160;
    ledWrite(on ? 255 : 0, 0, on ? 255 : 0); return;
  }
  uint32_t m = now % 2000; ledWrite(0, (m < 120) ? 255 : 12, 0);
}

// ---------------------------------------------------------------- LED strip (8 x WS2812B): left 4 = hub receiver, right 4 = RX receiver
Adafruit_NeoPixel* strip = nullptr;
bool stripPinOk(int p) {
  static const uint8_t ok[] = {1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 38, 39, 40, 41, 42, 47};
  for (uint8_t q : ok) if (q == p) return true;
  return false;
}
void stripInit() {
  if (strip || !stripPinOk(cfg.stripPin) || cfg.stripPin == cfg.ledPin) return;
  strip = new Adafruit_NeoPixel(8, cfg.stripPin, NEO_GRB + NEO_KHZ800);
  strip->begin(); strip->clear(); strip->show();
}
void stripTick(uint32_t now) {
  static uint32_t last = 0; if (!strip || now - last < 40) return; last = now;
  sl::Ctx x{now, cfg.stripMode == 0, present, calibOn, learn.on, recOn, base.valid, dt.thr};
  auto lz = [](int i) { return (L[i].alive && L[i].warm && (L[i].csiOk || L[i].have)) ? dt.zs[i] : 0.0f; };
  auto lr = [](int a, int b) { float r = 0; int n = 0; if (L[a].alive) { r = L[a].rssi; n++; } if (L[b].alive) { r = n ? fminf(r, L[b].rssi) : L[b].rssi; n++; } return n ? r : -127.0f; };
  sl::Side s[2];
  s[0] = {true,  radioOk,                         L[2].alive || L[1].alive, (L[2].warm && L[2].alive) || (L[1].warm && L[1].alive), fmaxf(lz(2), lz(1)), lr(2, 1)};
  s[1] = {false, nodeOnline[NODE_RX32],           L[0].alive || L[3].alive, (L[0].warm && L[0].alive) || (L[3].warm && L[3].alive), fmaxf(lz(0), lz(3)), lr(0, 3)};
  float k = cfg.stripBright / 100.0f;
  for (int sd = 0; sd < 2; sd++) {
    uint8_t c[4][3]; sl::side(x, s[sd], c);
    for (int p = 0; p < 4; p++) strip->setPixelColor(sl::phys(sd, p, cfg.stripFlip), c[p][0] * k, c[p][1] * k, c[p][2] * k);
  }
  strip->show();
}

// ---------------------------------------------------------------- web
void sendGz(const uint8_t* s, const uint8_t* e, const char* type, bool cache) {
  server.sendHeader("Content-Encoding", "gzip");
  if (cache) server.sendHeader("Cache-Control", "max-age=86400");
  server.send_P(200, type, (const char*)s, e - s);
}
// raw live data for the Android app: the current 120-value feature vector (per link: 13 deviation groups, 13 signed groups,
// csi activity, rssi activity, rssi), the AI spot probabilities and the detection score - available even when nobody is detected
String rawJson() {
  String o; o.reserve(3400);
  o = "{\"t\":" + String(millis()) + ",\"S\":" + String(dt.S, 2) + ",\"thr\":" + String(dt.thr, 2) + ",\"ai\":" + String(aiUse ? 1 : 0)
    + ",\"pe\":" + String(aiPE, 3) + ",\"po\":" + String(aiPO, 3) + ",\"ps\":" + String(aiPSp, 3) + ",\"f\":[";
  for (int i = 0; i < 116; i++) { if (i) o += ','; o += String(feat[i], 3); }
  o += "],\"v\":[" + String((int)feat[116]) + "," + String((int)feat[117]) + "," + String((int)feat[118]) + "," + String((int)feat[119]) + "]";
  if (model.ok) {
    o += ",\"spots\":[";
    for (int k = 0; k < model.nSpots; k++) { if (k) o += ','; o += String((int)lroundf(model.spots[2 * k] * 100)) + "," + String((int)lroundf(model.spots[2 * k + 1] * 100)); }
    o += "]";
    if (aiUse) { o += ",\"sp\":["; for (int k = 0; k < model.nSpots; k++) { if (k) o += ','; o += String((int)lroundf(pS[2 + k] * 1000)); } o += "]"; }
  }
  o += "}";
  return o;
}
String stateJson() {
  JsonDocument d;
  uint32_t now = millis();
  d["t"] = now; d["ver"] = FW_VER;
  d["present"] = present; d["nearby"] = nearby; d["calib"] = calibOn; d["warming"] = warming;
  d["prog"] = calibOn ? (int)((now - calibStart) * 100 / CALIB_MS) : (base.valid ? 100 : 0);
  d["baseline"] = base.valid; d["calSec"] = (int)(CALIB_MS / 1000);
  d["x"] = px; d["y"] = py; d["conf"] = conf; d["pos"] = present && havePos;
  d["score"] = serialized(String(dt.S, 2)); d["thr"] = serialized(String(dt.thr, 2));
  d["mode"] = aiUse ? "ai" : (fpValid ? "learned" : "model"); d["fpN"] = fp.n;
  d["heap"] = ESP.getFreeHeap(); d["psram"] = ESP.getFreePsram();
  JsonObject ai = d["ai"].to<JsonObject>();
  ai["have"] = model.ok; ai["on"] = aiEnabled; ai["use"] = aiUse; ai["warn"] = modelWarn; ai["cls"] = model.nOut;
  ai["pe"] = serialized(String(aiPE, 2)); ai["po"] = serialized(String(aiPO, 2)); ai["ps"] = serialized(String(aiPSp, 2));
  JsonObject rc = d["rec"].to<JsonObject>();
  rc["on"] = recOn; rc["rows"] = nRows; rc["max"] = MAXROWS; rc["cls"] = recCls; rc["g"] = recGrid;
  JsonObject lo = d["learn"].to<JsonObject>();
  lo["on"] = learn.on; lo["rec"] = learn.rec; lo["spot"] = learn.spot; lo["n"] = fp.n;
  lo["sec"] = learn.rec ? (int)((LEARN_MS - (now - learn.t0)) / 1000 + 1) : 0;
  if (learn.on) { JsonArray xs = lo["xs"].to<JsonArray>(), ys = lo["ys"].to<JsonArray>(); for (int k = 0; k < fp.n; k++) { xs.add(fp.x[k]); ys.add(fp.y[k]); } }
  JsonArray n = d["nodes"].to<JsonArray>();
  for (int i = 0; i < 4; i++) { JsonObject o = n.add<JsonObject>(); o["id"] = i; o["name"] = NODE_NAME[i]; o["on"] = nodeOnline[i]; }
  JsonArray ls = d["links"].to<JsonArray>();
  for (int i = 0; i < 4; i++) {
    JsonObject o = ls.add<JsonObject>();
    o["q"] = base.q[i]; o["mu"] = serialized(String(base.muC[i], 3)); o["sd"] = serialized(String(base.sdC[i], 3));
    o["why"] = why[i]; o["cps"] = L[i].cps;
    o["a"] = L_TX[i]; o["b"] = L_RX[i]; o["on"] = L[i].alive; o["warm"] = L[i].warm; o["csi"] = L[i].csiOk;
    o["z"] = serialized(String(dt.zs[i], 2)); o["rssi"] = (int)L[i].rssi; o["pps"] = L[i].pps;
    o["ca"] = serialized(String(L[i].csiAct, 3)); o["ra"] = serialized(String(L[i].rssiAct, 2));
  }
  int gw = loc.gw, gh = loc.gh; d["gw"] = gw; d["gh"] = gh;
  if (present && havePos) {
    String h; int n2 = gw * gh; h.reserve(n2);
    bool blob = fpValid || aiUse; float rad = aiUse ? aiRad : (fpValid ? fmaxf(0.3f, fp.spacing * 0.6f) : 0);
    for (int k = 0; k < n2; k++) {
      float v;
      if (blob) { float cx = (k % gw + 0.5f) * loc.c.cell - px, cy = (k / gw + 0.5f) * loc.c.cell - py; v = expf(-(cx * cx + cy * cy) / (2 * rad * rad)); }
      else v = loc.heat[k];
      int q = (int)(v * 15.0f + 0.5f); h += "0123456789abcdef"[q < 0 ? 0 : (q > 15 ? 15 : q)];
    }
    d["heat"] = h;
  }
  String out; serializeJson(d, out); return out;
}
String configJson() {
  JsonDocument d;
  d["W"] = cfg.W; d["D"] = cfg.D; d["sigma"] = cfg.sigma; d["sens"] = cfg.sens; d["zone"] = cfg.zone; d["smooth"] = cfg.smooth; d["hold"] = cfg.holdS;
  d["led"] = cfg.ledBright; d["ledPin"] = cfg.ledPin; d["sBr"] = cfg.stripBright; d["sPin"] = cfg.stripPin; d["sMode"] = cfg.stripMode; d["sFlip"] = cfg.stripFlip; d["ssid"] = cfg.ssid; d["pass"] = cfg.pass;
  JsonArray a = d["nodes"].to<JsonArray>();
  for (int i = 0; i < 4; i++) { JsonObject o = a.add<JsonObject>(); o["x"] = cfg.nx[i]; o["y"] = cfg.ny[i]; o["name"] = NODE_NAME[i]; }
  String out; serializeJson(d, out); return out;
}
void startCalib() {
  cb.clear(); calibOn = true; calibStart = millis(); dt.reset(); present = nearby = false; havePos = false; learn.on = learn.rec = false;
}
void presetMyRoom() {          // prefilled values for the 2.33 m square room (hub TL, RX TR, TX1 BL, TX2 BR)
  Cfg d; cfg.W = d.W; cfg.D = d.D; memcpy(cfg.nx, d.nx, sizeof(d.nx)); memcpy(cfg.ny, d.ny, sizeof(d.ny));
  cfg.sigma = d.sigma; cfg.sens = d.sens; cfg.zone = d.zone; cfg.smooth = d.smooth; cfg.holdS = d.holdS;
}
bool needReboot = false; uint32_t rebootAt = 0;
static void ok200() { server.send(200, "application/json", "{\"ok\":true}"); }

void setupWeb() {
  server.on("/", HTTP_GET, []() { sendGz(index_start, index_end, "text/html", false); });
  server.on("/three.min.js", HTTP_GET, []() { sendGz(three_start, three_end, "application/javascript", true); });
  server.on("/api/raw", HTTP_GET, []() { server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", rawJson()); });
  server.on("/api/state", HTTP_GET, []() { server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", stateJson()); });
  server.on("/api/config", HTTP_GET, []() { server.send(200, "application/json", configJson()); });
  server.on("/api/log", HTTP_GET, []() {
    uint32_t since = server.arg("since").toInt(); String out; out.reserve(4000);
    out = "{\"seq\":"; out += logSeq; out += ",\"lines\":[";
    bool first = true; uint32_t from = logSeq > 40 ? logSeq - 40 : 0; if (since > from) from = since;
    for (uint32_t q = from; q < logSeq; q++) {
      LogLine l; portENTER_CRITICAL(&logMux); l = logbuf[q % 40]; portEXIT_CRITICAL(&logMux);
      if (l.seq != q + 1) continue;
      JsonDocument d; d["n"] = l.seq; d["t"] = l.t; d["s"] = l.src ? "RX" : "HUB"; d["x"] = l.txt;
      String one; serializeJson(d, one); if (!first) out += ","; out += one; first = false;
    }
    out += "]}"; server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", out);
  });
  server.on("/api/config", HTTP_POST, []() {
    JsonDocument d; if (deserializeJson(d, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
    bool radio = false; float oW = cfg.W, oD = cfg.D;
    if (d["W"].is<float>()) cfg.W = clampf(d["W"], 0.5f, 30);
    if (d["D"].is<float>()) cfg.D = clampf(d["D"], 0.5f, 30);
    if (d["sigma"].is<float>()) cfg.sigma = clampf(d["sigma"], 0.15f, 2.0f);
    if (d["sens"].is<float>()) cfg.sens = clampf(d["sens"], 0.3f, 3.0f);
    if (d["zone"].is<float>()) cfg.zone = clampf(d["zone"], 0, 1);
    if (d["smooth"].is<float>()) cfg.smooth = clampf(d["smooth"], 0.05f, 0.8f);
    if (d["hold"].is<int>()) cfg.holdS = constrain((int)d["hold"], 1, 30);
    if (d["led"].is<int>()) cfg.ledBright = constrain((int)d["led"], 0, 100);
    if (d["ledPin"].is<int>()) { int p = d["ledPin"]; if (p >= 0 && p <= 48 && p != 35 && p != 36 && p != 37) cfg.ledPin = p; }
    if (d["sBr"].is<int>()) cfg.stripBright = constrain((int)d["sBr"], 0, 100);
    if (d["sMode"].is<int>()) cfg.stripMode = constrain((int)d["sMode"], 0, 1);
    if (d["sFlip"].is<int>()) cfg.stripFlip = constrain((int)d["sFlip"], 0, 1);
    if (d["sPin"].is<int>()) { int p = d["sPin"]; if (stripPinOk(p) && p != cfg.ledPin && p != cfg.stripPin) { cfg.stripPin = p; radio = true; } }
    if (d["nodes"].is<JsonArray>()) { int i = 0; for (JsonObject o : d["nodes"].as<JsonArray>()) { if (i > 3) break; cfg.nx[i] = o["x"] | cfg.nx[i]; cfg.ny[i] = o["y"] | cfg.ny[i]; i++; } }
    if (d["ssid"].is<const char*>() && strlen(d["ssid"]) >= 1 && strcmp(d["ssid"], cfg.ssid)) { strlcpy(cfg.ssid, d["ssid"], sizeof(cfg.ssid)); radio = true; }
    if (d["pass"].is<const char*>() && strcmp(d["pass"], cfg.pass)) { strlcpy(cfg.pass, d["pass"], sizeof(cfg.pass)); radio = true; }
    if (fabsf(oW - cfg.W) > 0.01f || fabsf(oD - cfg.D) > 0.01f) { fpValid = false; fp.n = 0; saveFp(); }   // learned spots belong to a room size
    saveCfg(); rebuildLocator();
    if (radio) { needReboot = true; rebootAt = millis() + 1500; }
    server.send(200, "application/json", String("{\"ok\":true,\"reboot\":") + (radio ? "true" : "false") + "}");
  });
  server.on("/api/rec/begin", HTTP_POST, []() {
    JsonDocument d; deserializeJson(d, server.arg("plain")); int g = d["g"] | 5; g = g < 3 ? 3 : (g > 6 ? 6 : g);
    if (nRows > 0 && recGrid && recGrid != g) { server.send(200, "application/json", "{\"ok\":false,\"err\":\"Clear the dataset first (the grid size changed)\"}"); return; }
    if (!rows) { server.send(200, "application/json", "{\"ok\":false,\"err\":\"No PSRAM for the dataset\"}"); return; }
    makeRecSpots(g);
    String o = "{\"ok\":true,\"spots\":["; for (int k = 0; k < nSpotsRec; k++) { if (k) o += ","; o += "{\"x\":" + String(spotX[k], 3) + ",\"y\":" + String(spotY[k], 3) + "}"; } o += "]}";
    server.send(200, "application/json", o);
  });
  server.on("/api/rec/start", HTTP_POST, []() {
    JsonDocument d; deserializeJson(d, server.arg("plain"));
    if (!recGrid || calibOn || learn.on) { server.send(200, "application/json", "{\"ok\":false}"); return; }
    recCls = d["cls"] | 0; recRnd = d["round"] | 0; uint32_t ms = d["ms"] | 12000; recUntil = millis() + ms; recOn = true; ok200();
  });
  server.on("/api/rec/stop", HTTP_POST, []() { recOn = false; ok200(); });
  server.on("/api/rec/clear", HTTP_POST, []() { recOn = false; nRows = 0; recGrid = 0; ok200(); });
  server.on("/api/dataset.bin", HTTP_GET, []() {
    String m = "{\"W\":" + String(cfg.W, 3) + ",\"D\":" + String(cfg.D, 3) + ",\"ema\":0.4,\"nodes\":[";
    for (int i = 0; i < 4; i++) { if (i) m += ","; m += "[" + String(cfg.nx[i], 3) + "," + String(cfg.ny[i], 3) + "]"; }
    m += "],\"classes\":[{\"id\":0,\"name\":\"empty\"},{\"id\":1,\"name\":\"outside\"}";
    for (int k = 0; k < nSpotsRec; k++) m += ",{\"id\":" + String(2 + k) + ",\"name\":\"spot" + String(k) + "\",\"x\":" + String(spotX[k], 3) + ",\"y\":" + String(spotY[k], 3) + "}";
    m += "]}";
    uint32_t hdr[4]; uint16_t ver = 1, nf = WS_NF; memcpy(hdr, "WSD1", 4);
    uint8_t h[16]; memcpy(h, "WSD1", 4); memcpy(h + 4, &ver, 2); memcpy(h + 6, &nf, 2); uint32_t nr = nRows, ml = m.length(); memcpy(h + 8, &nr, 4); memcpy(h + 12, &ml, 4);
    server.setContentLength(16 + ml + (size_t)nRows * sizeof(Row));
    server.sendHeader("Content-Disposition", "attachment; filename=wifisense-dataset.bin");
    server.send(200, "application/octet-stream", "");
    server.sendContent((const char*)h, 16); server.sendContent(m.c_str(), ml);
    for (uint32_t i = 0; i < nRows;) { uint32_t n = min<uint32_t>(8, nRows - i); server.sendContent((const char*)(rows + i), n * sizeof(Row)); i += n; }
  });
  server.on("/api/model", HTTP_POST, []() {
    bool ok = loadModelFile(); pInit = false; featInit = false;
    server.send(200, "application/json", String("{\"ok\":") + (ok ? "true" : "false") + ",\"cls\":" + model.nOut + ",\"warn\":\"" + modelWarn + "\"}");
  }, []() {
    static File f; HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) { f = LittleFS.open("/model.bin", "w"); }
    else if (u.status == UPLOAD_FILE_WRITE) { if (f) f.write(u.buf, u.currentSize); }
    else if (u.status == UPLOAD_FILE_END) { if (f) f.close(); }
  });
  server.on("/api/model/clear", HTTP_POST, []() { LittleFS.remove("/model.bin"); model.freeAll(); aiUse = false; ok200(); });
  server.on("/api/ai", HTTP_POST, []() { JsonDocument d; deserializeJson(d, server.arg("plain")); aiEnabled = d["on"] | true; pref.begin("sense", false); pref.putBool("ai", aiEnabled); pref.end(); ok200(); });
  server.on("/api/preset", HTTP_POST, []() { presetMyRoom(); fpValid = false; fp.n = 0; saveFp(); saveCfg(); rebuildLocator(); ok200(); });
  server.on("/api/calibrate", HTTP_POST, []() { startCalib(); ok200(); });
  server.on("/api/calibrate/cancel", HTTP_POST, []() { calibOn = false; ok200(); });
  server.on("/api/baseline/reset", HTTP_POST, []() { det::defaults(base); saveBase(); dt.reset(); ok200(); });
  server.on("/api/learn/start", HTTP_POST, []() {
    JsonDocument d; deserializeJson(d, server.arg("plain"));
    if (!base.valid) { server.send(200, "application/json", "{\"ok\":false,\"err\":\"Calibrate the empty room first\"}"); return; }
    int g = d["g"] | 3; g = g < 3 ? 3 : (g > 4 ? 4 : g);
    fp.makeSpots(g, cfg.W, cfg.D); fpValid = false; learn = Learn(); learn.on = true; learn.g = g; calibOn = false; ok200();
  });
  server.on("/api/learn/rec", HTTP_POST, []() { if (learn.on && !learn.rec) { learn.rec = true; learn.t0 = millis(); memset(learn.sum, 0, sizeof(learn.sum)); learn.cnt = 0; } ok200(); });
  server.on("/api/learn/cancel", HTTP_POST, []() { learn.on = learn.rec = false; fp.n = 0; fpValid = false; saveFp(); ok200(); });
  server.on("/api/learn/clear", HTTP_POST, []() { learn.on = learn.rec = false; fp.n = 0; fpValid = false; saveFp(); ok200(); });
  server.on("/api/reboot", HTTP_POST, []() { ok200(); needReboot = true; rebootAt = millis() + 600; });
  server.on("/api/factory", HTTP_POST, []() { pref.begin("sense", false); pref.clear(); pref.end(); ok200(); needReboot = true; rebootAt = millis() + 800; });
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
  stripInit();
  if (psramFound()) rows = (Row*)ps_malloc((size_t)MAXROWS * sizeof(Row));
  LittleFS.begin(true, "/littlefs", 10, "spiffs");
  loadModelFile();
  pref.begin("sense", true); aiEnabled = pref.getBool("ai", true); pref.end();
  startRadio();
  rebuildLocator();
  setupWeb();
  Serial.printf("\nWiFiSense HUB %s  AP '%s'  http://%s  radio=%d  PSRAM=%u  learned=%d\n", FW_VER, cfg.ssid, WiFi.softAPIP().toString().c_str(), radioOk, ESP.getPsramSize(), fpValid);
}

void loop() {
  uint32_t now = millis();
  server.handleClient();
  static uint32_t lastWin = 0, lastStat = 0, lastLog = 0;
  if (radioOk && now - lastWin >= WS_WINDOW_MS) { lastWin = now; processWindow(now); }
  if (radioOk && now - lastStat >= 500) { lastStat = now; sendStatus(); }
  ledTick(now);
  stripTick(now);
  if (now - lastLog > 2000) {
    lastLog = now;
    char b[200];
    snprintf(b, sizeof(b), "present=%d near=%d pos=(%.2f,%.2f) S=%.2f thr=%.2f | z %.1f %.1f %.1f %.1f | fps(TX1>RX,TX2>HUB,TX1>HUB,TX2>RX) %u %u %u %u | why %u%u%u%u | csiTotal %u",
      present, nearby, px, py, dt.S, dt.thr, dt.zs[0], dt.zs[1], dt.zs[2], dt.zs[3], L[0].pps, L[1].pps, L[2].pps, L[3].pps, why[0], why[1], why[2], why[3], (unsigned)links.csiTotal);
    Serial.println(b); logAdd(0, b);
    snprintf(b, sizeof(b), "local TX1>HUB fps=%u csi/s=%u rssi=%d csiAct=%.3f rssiAct=%.2f | TX2>HUB fps=%u csi/s=%u rssi=%d csiAct=%.3f rssiAct=%.2f",
      L[2].pps, L[2].cps, (int)L[2].rssi, L[2].csiAct, L[2].rssiAct, L[1].pps, L[1].cps, (int)L[1].rssi, L[1].csiAct, L[1].rssiAct);
    logAdd(0, b);
  }
  if (needReboot && now > rebootAt) ESP.restart();
  delay(1);
}
