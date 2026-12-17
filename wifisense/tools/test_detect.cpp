// Synthetic check of the detector: false alarms in an empty room and detection of a walking person.
#include "../common/detect.h"
#include <stdio.h>
#include <random>
using namespace det;
std::mt19937 g(7); std::normal_distribution<float> nd(0, 1); std::uniform_real_distribution<float> u(0, 1);
struct Env { float mu[NL], sg[NL]; };
// one window of "activity" per link: lognormal noise, rare short interference bursts
static void noise(const Env& e, float burst, float csi[NL], float rs[NL]) {
  for (int i = 0; i < NL; i++) { csi[i] = e.mu[i] * expf(e.sg[i] * nd(g)) * burst; rs[i] = 1.0f * expf(0.35f * nd(g)) * (burst > 1 ? 1.3f : 1); }
}
int main() {
  for (int trial = 0; trial < 5; trial++) {
    Env e; for (int i = 0; i < NL; i++) { e.mu[i] = 0.03f + 0.04f * u(g); e.sg[i] = 0.2f + 0.2f * u(g); }
    CalBuf cb; cb.clear(); bool all[NL] = {1,1,1,1}, co[NL] = {1,1,1,1};
    float csi[NL], rs[NL]; int bleft = 0; float bm = 1;
    auto win = [&]() { if (bleft == 0 && u(g) < 0.012f) { bleft = 1 + (int)(u(g) * 3); bm = 1.8f + 1.5f * u(g); } float b = 1; if (bleft) { b = bm; bleft--; } noise(e, b, csi, rs); };
    for (int t = 0; t < 160; t++) { win(); cb.add(csi, rs, all, co); }
    Base base; defaults(base); finishCalibration(cb, base);
    Detector d; uint32_t now = 0; int falseOn = 0, wins = 6000;
    for (int t = 0; t < wins; t++) { win(); now += 200; d.step(base, csi, rs, all, co, now, 1.0f, 3000); if (d.active) falseOn++; }
    // person entering: 2-3 links get boosted activity for 15 s, then leaves
    int det = 0, tot = 0; double delay = 0; 
    for (int ev = 0; ev < 40; ev++) {
      d.reset(); for (int t = 0; t < 30; t++) { win(); now += 200; d.step(base, csi, rs, all, co, now, 1.0f, 3000); }
      float gain[NL]; for (int i = 0; i < NL; i++) gain[i] = 1 + (u(g) < 0.7f ? 0.6f + 2.4f * u(g) : 0.1f * u(g));
      int first = -1; for (int t = 0; t < 75; t++) { win(); for (int i = 0; i < NL; i++) { csi[i] *= gain[i]; rs[i] *= 1 + 0.4f * (gain[i] - 1); } now += 200; d.step(base, csi, rs, all, co, now, 1.0f, 3000); if (d.active && first < 0) first = t; }
      tot++; if (first >= 0) { det++; delay += first * 0.2; }
    }
    printf("trial %d: thr %.2f | empty false-active %.2f%% of time | detected %d/%d, mean delay %.2fs\n", trial, base.thr, 100.0 * falseOn / wins, det, tot, det ? delay / det : 0);
  }
}
