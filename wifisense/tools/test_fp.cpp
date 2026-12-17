// Fingerprint locator vs the geometric model on a synthetic room whose RF does not follow the model exactly.
#include "../common/locate.h"
#include <stdio.h>
#include <random>
int main() {
  float W = 2.33f, D = 2.33f;
  float ax[4] = {0,2.33f,0,2.33f}, ay[4] = {2.33f,2.33f,2.33f,2.33f}, bx[4] = {2.33f,0,0,2.33f}, by[4] = {0,0,0,0};
  // TX1(0,D)->RX(W,0); TX2(W,D)->HUB(0,0); TX1->HUB (0,D)->(0,0); TX2->RX (W,D)->(W,0)
  float lx0[4] = {0,2.33f,0,2.33f}, ly0[4] = {2.33f,2.33f,2.33f,2.33f}, lx1[4] = {2.33f,0,0,2.33f}, ly1[4] = {0,0,0,0};
  LocCfg truth; truth.W = W; truth.D = D; truth.sigma = 0.5f; Locator T; T.build(truth, lx0, ly0, lx1, ly1);
  LocCfg mc = truth; mc.sigma = 0.4f; mc.strict = 0.3f; mc.fitMax = 0.6f; Locator M; M.build(mc, lx0, ly0, lx1, ly1);
  std::mt19937 g(3); std::normal_distribution<float> nd(0, 1); std::uniform_real_distribution<float> u(0, 1);
  // "real" RF: per-link gain + odd nonlinearity the model doesn't know
  float gain[4] = {1.0f, 0.55f, 0.8f, 1.3f}; 
  auto resp = [&](float px, float py, float* z) { int gx = (int)(px / T.c.cell), gy = (int)(py / T.c.cell); if (gx >= T.gw) gx = T.gw - 1; if (gy >= T.gh) gy = T.gh - 1;
    for (int i = 0; i < 4; i++) { float e = T.e[i][gy * T.gw + gx]; z[i] = fmaxf(0, 7.0f * gain[i] * powf(e, 0.7f) + 0.8f * nd(g)); } };
  for (int G : {3, 4}) {
    FpLoc F; F.makeSpots(G, W, D);
    for (int k = 0; k < F.n; k++) { // record: person shuffles +-0.25 m around the spot for 25 windows
      for (int i = 0; i < 4; i++) F.v[k][i] = 0;
      for (int t = 0; t < 25; t++) { float z[4]; resp(F.x[k] + 0.25f * (u(g) - .5f) * 2, F.y[k] + 0.25f * (u(g) - .5f) * 2, z); for (int i = 0; i < 4; i++) F.v[k][i] += z[i] / 25; } }
    double eF = 0, eM = 0; int nF = 0, nM = 0, rejF = 0;
    for (int t = 0; t < 2000; t++) {
      float px = 0.25f + (W - 0.5f) * u(g), py = 0.25f + (D - 0.5f) * u(g), z[4], zn[4]; bool ok[4] = {1,1,1,1};
      resp(px, py, z); for (int i = 0; i < 4; i++) zn[i] = fminf(1, z[i] / 8);
      float ox, oy, cf; int r = F.locate(z, ok, 0.6f, ox, oy, cf); if (r == 1) { eF += hypotf(ox - px, oy - py); nF++; } else rejF++;
      M.reset(); r = M.locate(zn, ok, ox, oy, cf); if (r == 1) { eM += hypotf(ox - px, oy - py); nM++; }
    }
    printf("grid %dx%d: learned-spots mean error %.2f m (rejected %d/2000) | geometric model %.2f m\n", G, G, eF / nF, rejF, eM / nM);
  }
}
