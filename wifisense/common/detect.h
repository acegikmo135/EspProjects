// Presence detection core (pure C++, unit-tested on a PC).
//  - robust per-link baseline from an empty-room recording
//  - detection threshold LEARNED from the quiet-room noise itself (replay of the calibration data)
//  - score = rms of the two most disturbed links; hysteresis + persistence
#pragma once
#include <math.h>
#include <string.h>
#include <stdint.h>

namespace det {
static const int NL = 4, MAXT = 170;

struct Base { float muC[NL], sdC[NL], muR[NL], sdR[NL]; uint8_t q[NL]; float thr; bool valid; };

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline void sortF(float* a, int n) { for (int i = 1; i < n; i++) { float v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }

static inline void defaults(Base& b) {
  for (int i = 0; i < NL; i++) { b.muC[i] = 0.05f; b.sdC[i] = 0.02f; b.muR[i] = 1.0f; b.sdR[i] = 0.6f; b.q[i] = 3; }
  b.thr = 3.0f; b.valid = false;
}
static inline float zOf(const Base& b, int i, float csi, float rssi, bool csiOk) {
  float zc = (csi - b.muC[i]) / b.sdC[i], zr = (rssi - b.muR[i]) / b.sdR[i];
  float z = csiOk ? fmaxf(zc, 0.6f * zr) : 0.8f * zr;
  return clampf(z, 0, 14);
}
// rms of the two largest valid link values (one valid link -> 0.7*z)
static inline float score(const float zs[NL], const bool valid[NL]) {
  float a = 0, b = 0; int n = 0;
  for (int i = 0; i < NL; i++) if (valid[i]) { n++; float z = zs[i]; if (z > a) { b = a; a = z; } else if (z > b) b = z; }
  if (n == 0) return 0; if (n == 1) return 0.7f * a;
  return sqrtf((a * a + b * b) * 0.5f);
}

struct CalBuf {
  float c[NL][MAXT], r[NL][MAXT]; uint8_t f[NL][MAXT]; int n;      // f bit0 = valid, bit1 = csiOk
  void clear() { n = 0; memset(f, 0, sizeof(f)); }
  void add(const float csi[NL], const float rssi[NL], const bool valid[NL], const bool csiOk[NL]) {
    if (n >= MAXT) return;
    for (int i = 0; i < NL; i++) { c[i][n] = csi[i]; r[i][n] = rssi[i]; f[i][n] = (valid[i] ? 1 : 0) | (csiOk[i] ? 2 : 0); }
    n++;
  }
};

static inline void robust(const float* in, int n, float floorSd, float& mu, float& sd, float& halfDiff) {
  float t[MAXT], dv[MAXT];
  memcpy(t, in, n * sizeof(float)); sortF(t, n);
  float med = t[n / 2], p95 = t[(int)(n * 0.95f)];
  for (int i = 0; i < n; i++) dv[i] = fabsf(in[i] - med);
  sortF(dv, n);
  float mad = 1.4826f * dv[n / 2];
  mu = med; sd = fmaxf(fmaxf(mad, (p95 - med) / 1.645f) * 1.15f, floorSd);
  float a = 0, b = 0; int h = n / 2; for (int i = 0; i < h; i++) a += in[i]; for (int i = h; i < n; i++) b += in[i];
  halfDiff = fabsf(a / h - b / (n - h));
}

static const float ZS_ALPHA = 0.25f;

// returns number of links with a usable baseline
static inline int finishCalibration(const CalBuf& cb, Base& base) {
  int ok = 0; bool use[NL] = {0};
  for (int i = 0; i < NL; i++) {
    float vc[MAXT], vr[MAXT]; int n = 0;
    for (int t = 0; t < cb.n; t++) if (cb.f[i][t] & 1) { vc[n] = cb.c[i][t]; vr[n] = cb.r[i][t]; n++; }
    if (n < 40) { base.q[i] = 3; continue; }
    float mc, sc, hc, mr, sr, hr;
    robust(vc, n, 0.004f, mc, sc, hc); robust(vr, n, 0.15f, mr, sr, hr);
    base.muC[i] = mc; base.sdC[i] = sc; base.muR[i] = mr; base.sdR[i] = sr;
    uint8_t q = 0;
    if (hc > 2.5f * sc && hr > 2.5f * sr) q = 2;
    else if (sc > mc && sr > mr) q = 1;
    base.q[i] = q; use[i] = true; ok++;
  }
  if (!ok) return 0;
  // replay the empty-room data through the real pipeline: the threshold must sit above its own quiet noise
  float S[MAXT]; int ns = 0; float zs[NL] = {0};
  for (int t = 0; t < cb.n; t++) {
    bool valid[NL];
    for (int i = 0; i < NL; i++) {
      valid[i] = use[i] && (cb.f[i][t] & 1);
      if (valid[i]) zs[i] += ZS_ALPHA * (zOf(base, i, cb.c[i][t], cb.r[i][t], cb.f[i][t] & 2) - zs[i]); else zs[i] *= 0.7f;
    }
    if (t >= 10) S[ns++] = score(zs, valid);
  }
  if (ns >= 20) { sortF(S, ns); base.thr = clampf(1.5f * S[(int)(ns * 0.98f)], 2.6f, 9.0f); } else base.thr = 3.0f;
  base.valid = true;
  return ok;
}

struct Detector {
  float zs[NL] = {0}; float S = 0, thr = 3;
  uint8_t hist = 0; uint32_t holdUntil = 0; bool active = false, rawOn = false, confirmed = false;
  void reset() { memset(zs, 0, sizeof(zs)); S = 0; hist = 0; holdUntil = 0; active = rawOn = confirmed = false; }
  void step(const Base& b, const float csi[NL], const float rssi[NL], const bool valid[NL], const bool csiOk[NL], uint32_t now, float sens, uint32_t holdMs) {
    for (int i = 0; i < NL; i++) {
      if (valid[i] && b.q[i] != 3) zs[i] += ZS_ALPHA * (zOf(b, i, csi[i], rssi[i], csiOk[i]) - zs[i]); else zs[i] *= 0.6f;
    }
    bool v2[NL]; for (int i = 0; i < NL; i++) v2[i] = valid[i] && b.q[i] != 3;
    S = score(zs, v2);
    thr = b.thr / (sens < 0.1f ? 0.1f : sens);
    rawOn = b.valid && S >= thr;
    bool keep = b.valid && S >= 0.6f * thr;
    hist = (hist << 1) | (rawOn ? 1 : 0);
    confirmed = __builtin_popcount(hist & 0x1F) >= 3;
    if (confirmed || (active && keep)) holdUntil = now + holdMs;
    active = b.valid && now < holdUntil;
  }
};
}  // namespace det
