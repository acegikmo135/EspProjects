// Cross-check: firmware MLP (common/nnmodel.h) vs the NumPy trainer's predictions.
#include "../common/nnmodel.h"
#include <stdio.h>
#include <vector>
int main(int argc, char** argv) {
  FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  std::vector<uint8_t> b(n); fread(b.data(), 1, n, f); fclose(f);
  nn::Model m; if (!m.load(b.data(), n)) { printf("model load FAILED\n"); return 1; }
  printf("model ok: in %d layers %d out %d spots %d ema %.2f room %.2fx%.2f\n", m.nIn, m.nLayers, m.nOut, m.nSpots, m.emaA, m.W, m.D);
  f = fopen(argv[2], "rb"); uint32_t hd[3]; fread(hd, 4, 3, f);
  std::vector<float> x(hd[0] * hd[1]), p(hd[0] * hd[2]); fread(x.data(), 4, x.size(), f); fread(p.data(), 4, p.size(), f); fclose(f);
  double maxd = 0; std::vector<float> o(hd[2]);
  for (uint32_t i = 0; i < hd[0]; i++) { m.forward(&x[i * hd[1]], o.data()); for (uint32_t k = 0; k < hd[2]; k++) { double d = fabs(o[k] - p[i * hd[2] + k]); if (d > maxd) maxd = d; } }
  printf("%u vectors, max |firmware - numpy| = %.2e  %s\n", hd[0], maxd, maxd < 1e-4 ? "PASS" : "FAIL");
  return maxd < 1e-4 ? 0 : 2;
}
