// Pure C++ localiser (no Arduino deps) so it can be unit-tested on a PC.
#pragma once
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

struct LocCfg {
  float W = 4.0f, D = 3.0f;       // room size, m
  float sigma = 0.45f;            // link "width" on excess path length, m
  float cell = 0.1f;              // grid cell, m (set by build)
  float strict = 0.30f;           // min sensitivity of the best link at the fitted cell (zone strictness)
  float fitMax = 0.90f;           // max allowed data-fit cost at the best cell
  float heatAlpha = 0.25f;        // temporal smoothing of the heat map (0.05 smooth .. 0.6 fast)
};

struct Locator {
  static const int NL = 4;
  LocCfg c;
  int gw = 0, gh = 0;
  float* e[NL] = {0,0,0,0};       // sensitivity of link i at each cell, 0..1
  float* heat = 0;                // smoothed heat map 0..1
  float* raw = 0;
  bool smInit = false;
  float fit = 0, em = 0;          // quality of the last fix
  float tx[NL], ty[NL], rx[NL], ry[NL];

  ~Locator() { freeAll(); }
  void freeAll() { for (int i = 0; i < NL; i++) { free(e[i]); e[i] = 0; } free(heat); heat = 0; free(raw); raw = 0; }

  // link endpoints
  void build(const LocCfg& cfg, const float lx0[NL], const float ly0[NL], const float lx1[NL], const float ly1[NL]) {
    freeAll();
    c = cfg;
    float cell = 0.1f;
    while ((c.W / cell) * (c.D / cell) > 3200.0f) cell += 0.02f;
    c.cell = cell;
    gw = (int)ceilf(c.W / cell); gh = (int)ceilf(c.D / cell);
    if (gw < 1) gw = 1; if (gh < 1) gh = 1;
    for (int i = 0; i < NL; i++) {
      tx[i] = lx0[i]; ty[i] = ly0[i]; rx[i] = lx1[i]; ry[i] = ly1[i];
      e[i] = (float*)malloc(sizeof(float) * gw * gh);
    }
    heat = (float*)calloc(gw * gh, sizeof(float));
    raw = (float*)calloc(gw * gh, sizeof(float));
    smInit = false;
    for (int i = 0; i < NL; i++) {
      float L = hypotf(rx[i] - tx[i], ry[i] - ty[i]);
      for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) {
        float px = (x + 0.5f) * c.cell, py = (y + 0.5f) * c.cell;
        float d = hypotf(px - tx[i], py - ty[i]) + hypotf(px - rx[i], py - ry[i]) - L;
        float q = d / c.sigma;
        e[i][y * gw + x] = expf(-q * q);
      }
    }
  }

  void reset() { smInit = false; if (heat) memset(heat, 0, sizeof(float) * gw * gh); }

  // zn[i] in 0..1 = normalised link disturbance; w[i] = 1 if link usable.
  // returns 0 = not enough evidence/links, 1 = fix inside the zone, 2 = disturbance NOT explained by a person inside
  int locate(const float zn[NL], const bool w[NL], float& ox, float& oy, float& conf) {
    float zmax = 0; int used = 0;
    for (int i = 0; i < NL; i++) if (w[i]) { used++; if (zn[i] > zmax) zmax = zn[i]; }
    if (used < 2 || zmax < 0.02f) return 0;
    float zv[NL];
    for (int i = 0; i < NL; i++) zv[i] = w[i] ? zn[i] / zmax : 0;
    int n = gw * gh;
    float best = 1e9f; int bk = 0; float bfit = 0, bem = 0;
    for (int k = 0; k < n; k++) {
      float em0 = 0;
      for (int i = 0; i < NL; i++) if (w[i] && e[i][k] > em0) em0 = e[i][k];
      float cost = 0;
      for (int i = 0; i < NL; i++) if (w[i]) { float ev = e[i][k] / (em0 + 0.05f); float d = zv[i] - ev; cost += d * d; }
      float tot = cost + 0.35f * (1.0f - em0);
      raw[k] = tot;
      if (tot < best) { best = tot; bk = k; bfit = cost; bem = em0; }
    }
    fit = bfit; em = bem;
    if (bfit > c.fitMax || bem < c.strict) return 2;
    float hmax = 0;
    for (int k = 0; k < n; k++) { float h = expf(-(raw[k] - best) / 0.12f); raw[k] = h; }
    float a = smInit ? c.heatAlpha : 1.0f; smInit = true;
    for (int k = 0; k < n; k++) { heat[k] += a * (raw[k] - heat[k]); if (heat[k] > hmax) hmax = heat[k]; }
    float sw = 0, sx = 0, sy = 0;
    for (int k = 0; k < n; k++) {
      float h = heat[k];
      if (h >= 0.6f * hmax && h > 0.05f) { int x = k % gw, y = k / gw; sw += h; sx += h * (x + 0.5f) * c.cell; sy += h * (y + 0.5f) * c.cell; }
    }
    if (sw <= 0) return 0;
    ox = sx / sw; oy = sy / sw;
    conf = zmax > 1 ? 1 : zmax;
    return 1;
  }
};
