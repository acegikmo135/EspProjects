// Host test: synthetic person walks, noisy link disturbances -> position error.
#include "../common/locate.h"
#include <stdio.h>
#include <random>
int main() {
  LocCfg cfg; cfg.W = 4; cfg.D = 3; cfg.sigma = 0.45f;
  // links: TX1(0,0)->RX32(4,3), TX2(4,0)->HUB(0,3), TX1->HUB, TX2->RX32
  float ax[4] = {0,4,0,4}, ay[4] = {0,0,0,0}, bx[4] = {4,0,0,4}, by[4] = {3,3,3,3};
  Locator L; L.build(cfg, ax, ay, bx, by);
  LocCfg truth = cfg; truth.sigma = 0.6f;     // model mismatch on purpose
  Locator T; T.build(truth, ax, ay, bx, by);
  std::mt19937 g(1); std::normal_distribution<float> nd(0, 0.12f); std::uniform_real_distribution<float> ux(0.3f, 3.7f), uy(0.3f, 2.7f);
  double sum = 0; int n = 0, ok = 0; double mx = 0; 
  int errHist[6] = {0};
  for (int t = 0; t < 2000; t++) {
    float px = ux(g), py = uy(g);
    int gx = (int)(px / T.c.cell), gy = (int)(py / T.c.cell);
    float zn[4]; bool w[4] = {1,1,1,1};
    for (int i = 0; i < 4; i++) { float v = T.e[i][gy * T.gw + gx] + nd(g); zn[i] = v < 0 ? 0 : (v > 1 ? 1 : v); }
    float ox, oy, cf;
    if (!L.locate(zn, w, ox, oy, cf)) continue;
    float er = hypotf(ox - px, oy - py); sum += er; n++; if (er < 1.0f) ok++; if (er > mx) mx = er;
    int b = (int)(er / 0.5f); if (b > 5) b = 5; errHist[b]++;
  }
  printf("fixes %d  mean err %.2f m  <1m: %.0f%%  max %.2f\n", n, sum / n, 100.0 * ok / n, mx);
  for (int i = 0; i < 6; i++) printf(" [%.1f-%.1f) %d\n", i * 0.5, (i + 1) * 0.5, errHist[i]);
}
