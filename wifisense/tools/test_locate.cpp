// Host test: in-room walks vs "person outside the zone" patterns; fix error and stability.
#include "../common/locate.h"
#include <stdio.h>
#include <random>
int main(int argc, char** argv) {
  float strict = argc > 1 ? atof(argv[1]) : 0.30f, fitMax = argc > 2 ? atof(argv[2]) : 0.90f;
  LocCfg cfg; cfg.W = 4; cfg.D = 3; cfg.sigma = 0.45f; cfg.strict = strict; cfg.fitMax = fitMax;
  float ax[4] = {0,4,0,4}, ay[4] = {0,0,0,0}, bx[4] = {4,0,0,4}, by[4] = {3,3,3,3};
  Locator L; L.build(cfg, ax, ay, bx, by);
  LocCfg truth = cfg; truth.sigma = 0.6f;
  Locator T; T.build(truth, ax, ay, bx, by);
  std::mt19937 g(1); std::normal_distribution<float> nd(0, 0.12f); std::uniform_real_distribution<float> ux(0.3f, 3.7f), uy(0.3f, 2.7f), u01(0, 1);
  int in = 0, inOk = 0, inRej = 0; double sum = 0;
  for (int t = 0; t < 3000; t++) {
    float px = ux(g), py = uy(g); L.smInit = false;
    int gx = (int)(px / T.c.cell), gy = (int)(py / T.c.cell);
    float zn[4]; bool w[4] = {1,1,1,1};
    for (int i = 0; i < 4; i++) { float v = T.e[i][gy * T.gw + gx] + nd(g); zn[i] = v < 0 ? 0 : (v > 1 ? 1 : v); }
    float ox, oy, cf; int r = L.locate(zn, w, ox, oy, cf); in++;
    if (r == 1) { inOk++; sum += hypotf(ox - px, oy - py); } else inRej++;
  }
  // outside: common-mode weak disturbance on all links, with per-link spread + noise
  int out = 0, outRej = 0, outCentre = 0;
  for (int t = 0; t < 3000; t++) {
    float cm = 0.12f + 0.5f * u01(g); float zn[4]; bool w[4] = {1,1,1,1}; L.smInit = false;
    for (int i = 0; i < 4; i++) { float v = cm * (0.6f + 0.7f * u01(g)) + nd(g) * 0.6f; zn[i] = v < 0 ? 0 : (v > 1 ? 1 : v); }
    float ox, oy, cf; int r = L.locate(zn, w, ox, oy, cf); out++;
    if (r != 1) outRej++; else if (hypotf(ox - 2, oy - 1.5f) < 0.5f) outCentre++;
  }
  printf("strict %.2f fitMax %.2f | in-room: accepted %.0f%% mean err %.2f m | outside: rejected %.0f%% (false fixes at centre %d/%d)\n",
    strict, fitMax, 100.0 * inOk / in, sum / inOk, 100.0 * outRej / out, outCentre, out);
  // stability: stationary person, noisy readings, heat smoothing
  for (float ha : {1.0f, 0.25f, 0.12f}) {
    LocCfg c2 = cfg; c2.heatAlpha = ha; Locator S; S.build(c2, ax, ay, bx, by);
    double sx = 0, sxx = 0; int n = 0; float px = 1.3f, py = 1.1f; int gx = (int)(px / T.c.cell), gy = (int)(py / T.c.cell);
    for (int t = 0; t < 300; t++) {
      float zn[4]; bool w[4] = {1,1,1,1};
      for (int i = 0; i < 4; i++) { float v = T.e[i][gy * T.gw + gx] + nd(g); zn[i] = v < 0 ? 0 : (v > 1 ? 1 : v); }
      float ox, oy, cf; if (S.locate(zn, w, ox, oy, cf) == 1 && t > 20) { sx += ox; sxx += ox * ox; n++; }
    }
    double m = sx / n; printf("  heatAlpha %.2f : jitter (std of x) %.3f m\n", ha, sqrt(sxx / n - m * m));
  }
}
