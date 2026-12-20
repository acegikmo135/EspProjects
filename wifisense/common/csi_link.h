// ESP32 / ESP32-S3: per-transmitter CSI + RSSI feature extraction.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <math.h>
#include "protocol.h"

struct LinkOut { bool csiOk, haveR; float csiAct, rssiAct, rssiAvg; uint8_t pps, cps; bool alive; bool warm;
  // raw per-window features for AI (not smoothed)
  bool haveF; float gd[WS_NG], gs[WS_NG], wAct, wRssiAct, wRssi; };

class CsiLinks {
public:
  static const int NTX = 2;
  struct T {
    uint8_t mac[6]; volatile bool known;
    float ema[64]; bool emaInit; uint32_t emaN; uint32_t nTotal;
    float dAcc; uint16_t dN;
    float rEma; bool rInit; float rDevAcc; float rSum; uint16_t rN;
    float gDevAcc[WS_NG], gSigAcc[WS_NG];          // per-window group accumulators
    float dAccS, dNS, rDevS, rNS, rSumS;          // exponentially decayed sums (~0.5 s memory)
    uint32_t lastSeen;
    LinkOut out;
  } t[NTX];
  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  volatile uint32_t lastCsiMs = 0;
  uint32_t csiTotal = 0;

  void begin(void (*extraRx)(const uint8_t*, const uint8_t*, int) = nullptr) {
    inst() = this; extra() = extraRx;
    memset(t, 0, sizeof(t));
    esp_now_register_recv_cb(onNow);
    // promiscuous: gets every frame (also gives an RSSI-only fallback when CSI is not valid)
    wifi_promiscuous_filter_t f = { WIFI_PROMIS_FILTER_MASK_MGMT };
    esp_wifi_set_promiscuous_filter(&f);
    esp_wifi_set_promiscuous_rx_cb(onPromisc);
    esp_wifi_set_promiscuous(true);
    wifi_csi_config_t cc;
    memset(&cc, 0, sizeof(cc));
    cc.lltf_en = true; cc.htltf_en = false; cc.stbc_htltf2_en = false;
    cc.ltf_merge_en = true; cc.channel_filter_en = false;
    cc.manu_scale = false; cc.shift = 0;
    esp_wifi_set_csi_config(&cc);
    esp_wifi_set_csi_rx_cb(onCsi, nullptr);
    esp_wifi_set_csi(true);
  }

  // call every WS_WINDOW_MS from loop(). Statistics use decayed sums so slow links (few frames/s) still give stable numbers.
  void roll(uint32_t now) {
    const float DECAY = 0.65f;
    for (int i = 0; i < NTX; i++) {
      T& x = t[i];
      uint16_t dN, rN; float dAcc, rDev, rSum, gd[WS_NG], gs[WS_NG];
      portENTER_CRITICAL(&mux);
      dN = x.dN; dAcc = x.dAcc; rN = x.rN; rDev = x.rDevAcc; rSum = x.rSum;
      memcpy(gd, x.gDevAcc, sizeof(gd)); memcpy(gs, x.gSigAcc, sizeof(gs));
      x.dN = 0; x.dAcc = 0; x.rN = 0; x.rDevAcc = 0; x.rSum = 0;
      memset(x.gDevAcc, 0, sizeof(x.gDevAcc)); memset(x.gSigAcc, 0, sizeof(x.gSigAcc));
      portEXIT_CRITICAL(&mux);
      x.dAccS = x.dAccS * DECAY + dAcc; x.dNS = x.dNS * DECAY + dN;
      x.rDevS = x.rDevS * DECAY + rDev; x.rNS = x.rNS * DECAY + rN; x.rSumS = x.rSumS * DECAY + rSum;
      LinkOut& o = x.out;
      o.haveF = dN > 0;
      for (int g = 0; g < WS_NG; g++) { o.gd[g] = dN ? gd[g] / (dN * 4.0f) : 0; o.gs[g] = dN ? gs[g] / (dN * 4.0f) : 0; }
      o.wAct = dN ? dAcc / dN : 0; o.wRssiAct = rN ? rDev / rN : 0; o.wRssi = rN ? rSum / rN : 0;
      o.alive = x.known && (now - x.lastSeen < 2000);
      o.warm = x.nTotal >= 120 && (x.emaN >= 120 || x.emaN < 5);     // ~3 s of frames: references have settled
      o.csiOk = x.dNS >= 3.0f;
      o.csiAct = o.csiOk ? x.dAccS / x.dNS : 0;
      o.haveR = x.rNS >= 3.0f;
      o.rssiAct = o.haveR ? x.rDevS / x.rNS : 0;
      if (x.rNS > 0.5f) o.rssiAvg = x.rSumS / x.rNS; else if (!o.alive) o.rssiAvg = -100;
      float f = x.rNS * (1.0f - DECAY) * (1000 / WS_WINDOW_MS), c = x.dNS * (1.0f - DECAY) * (1000 / WS_WINDOW_MS);
      o.pps = f > 255 ? 255 : (uint8_t)f; o.cps = c > 255 ? 255 : (uint8_t)c;
    }
  }

private:
  static CsiLinks*& inst() { static CsiLinks* p = nullptr; return p; }
  static void (*&extra())(const uint8_t*, const uint8_t*, int) { static void (*f)(const uint8_t*, const uint8_t*, int) = nullptr; return f; }

  int find(const uint8_t* mac) {
    for (int i = 0; i < NTX; i++) if (t[i].known && !memcmp(t[i].mac, mac, 6)) return i;
    return -1;
  }

  static void onNow(const uint8_t* mac, const uint8_t* data, int len) {
    CsiLinks* s = inst(); if (!s) return;
    if (len >= (int)sizeof(ProbePkt)) {
      const ProbePkt* p = (const ProbePkt*)data;
      if (p->magic == WS_MAGIC && p->type == PKT_PROBE && p->txId >= 1 && p->txId <= NTX) {
        T& x = s->t[p->txId - 1];
        if (!x.known || memcmp(x.mac, mac, 6)) { memcpy(x.mac, mac, 6); x.emaInit = false; x.emaN = 0; x.nTotal = 0; x.known = true; }
        x.lastSeen = millis();
        return;
      }
    }
    if (extra()) extra()(mac, data, len);
  }

  static void onPromisc(void* buf, wifi_promiscuous_pkt_type_t type) {
    CsiLinks* s = inst(); if (!s || type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
    if (p->rx_ctrl.sig_len < 16) return;
    int i = s->find(p->payload + 10);          // addr2 = transmitter
    if (i < 0) return;
    T& x = s->t[i];
    float r = p->rx_ctrl.rssi;
    portENTER_CRITICAL_ISR(&s->mux);
    if (!x.rInit) { x.rEma = r; x.rInit = true; }
    x.rDevAcc += fabsf(r - x.rEma);
    x.rEma += 0.03f * (r - x.rEma);
    x.rSum += r; x.rN++; x.nTotal++;
    x.lastSeen = millis();
    portEXIT_CRITICAL_ISR(&s->mux);
  }

  static void onCsi(void* ctx, wifi_csi_info_t* info) {
    CsiLinks* s = inst(); if (!s || !info || !info->buf || info->len < 128) return;
    int i = s->find(info->mac);
    if (i < 0) return;
    T& x = s->t[i];
    const int8_t* b = info->buf;
    float a[64], m = 0; int n = 0;
    for (int k = 6; k <= 58; k++) {
      if (k == 32) { a[k] = 0; continue; }
      float im = b[2 * k], re = b[2 * k + 1];
      a[k] = sqrtf(re * re + im * im); m += a[k]; n++;
    }
    if (m < 1e-3f) return;
    m /= n;
    float d = 0, ld[WS_NG], ls[WS_NG]; memset(ld, 0, sizeof(ld)); memset(ls, 0, sizeof(ls));
    for (int k = 6; k <= 58; k++) {
      if (k == 32) continue;
      float v = a[k] / m;
      if (!x.emaInit) x.ema[k] = v;
      float dv = v - x.ema[k]; int g = (k < 32 ? k - 6 : k - 7) / 4;
      ld[g] += fabsf(dv); ls[g] += dv;
      d += fabsf(v - x.ema[k]);
      x.ema[k] += fmaxf(0.004f, 1.0f / (x.emaN + 2)) * (v - x.ema[k]);   // running mean while warming up, then ~6 s reference
    }
    x.emaInit = true; x.emaN++;
    d /= n;
    portENTER_CRITICAL_ISR(&s->mux);
    x.dAcc += d; x.dN++;
    for (int g = 0; g < WS_NG; g++) { x.gDevAcc[g] += ld[g]; x.gSigAcc[g] += ls[g]; }
    portEXIT_CRITICAL_ISR(&s->mux);
    s->lastCsiMs = millis(); s->csiTotal++;
  }
};
