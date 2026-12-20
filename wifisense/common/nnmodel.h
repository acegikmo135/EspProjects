// Tiny MLP inference (pure C++). Model file format "WSM1" is written by train/train.py.
//   "WSM1" | u16 nIn nLayers nOut nSpots | f32 emaA W D | u16 dims[nLayers+1] | f32 mean[nIn] std[nIn]
//   per layer: f32 Wt[out*in] (row-major out x in), f32 b[out] | f32 spots[nSpots*2]
// Classes: 0 = empty room, 1 = movement outside the zone, 2+k = person at spot k.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace nn {
struct Model {
  bool ok = false;
  uint16_t nIn = 0, nLayers = 0, nOut = 0, nSpots = 0, dims[8];
  float emaA = 0.4f, W = 0, D = 0;
  float *mean = 0, *stdv = 0, *spots = 0, *w[6] = {0}, *b[6] = {0};

  ~Model() { freeAll(); }
  void freeAll() { free(mean); free(stdv); free(spots); mean = stdv = spots = 0; for (int i = 0; i < 6; i++) { free(w[i]); free(b[i]); w[i] = b[i] = 0; } ok = false; }

  bool load(const uint8_t* p, size_t n) {
    freeAll(); for (int i = 0; i < 6; i++) w[i] = b[i] = 0;
    size_t o = 0;
    auto rd = [&](void* dst, size_t k) -> bool { if (o + k > n) return false; memcpy(dst, p + o, k); o += k; return true; };
    char mg[4]; if (!rd(mg, 4) || memcmp(mg, "WSM1", 4)) return false;
    if (!rd(&nIn, 2) || !rd(&nLayers, 2) || !rd(&nOut, 2) || !rd(&nSpots, 2)) return false;
    if (nLayers < 1 || nLayers > 5 || nIn > 256 || nOut > 64 || nSpots > 64) return false;
    if (!rd(&emaA, 4) || !rd(&W, 4) || !rd(&D, 4)) return false;
    for (int i = 0; i <= nLayers; i++) { if (!rd(&dims[i], 2) || dims[i] > 256) return false; }
    if (dims[0] != nIn || dims[nLayers] != nOut) return false;
    mean = (float*)malloc(4 * nIn); stdv = (float*)malloc(4 * nIn);
    if (!mean || !stdv || !rd(mean, 4 * nIn) || !rd(stdv, 4 * nIn)) { freeAll(); return false; }
    for (int l = 0; l < nLayers; l++) {
      size_t wi = (size_t)dims[l] * dims[l + 1];
      w[l] = (float*)malloc(4 * wi); b[l] = (float*)malloc(4 * dims[l + 1]);
      if (!w[l] || !b[l] || !rd(w[l], 4 * wi) || !rd(b[l], 4 * dims[l + 1])) { freeAll(); return false; }
    }
    spots = (float*)malloc(8 * (nSpots ? nSpots : 1));
    if (!spots || !rd(spots, 8 * nSpots)) { freeAll(); return false; }
    if (nOut != nSpots + 2) { freeAll(); return false; }
    ok = true; return true;
  }
  // raw (un-normalised) features in, class probabilities out
  void forward(const float* in, float* out) const {
    float a[256], c[256];
    for (int i = 0; i < nIn; i++) a[i] = (in[i] - mean[i]) / stdv[i];
    int cur = nIn;
    for (int l = 0; l < nLayers; l++) {
      int no = dims[l + 1]; const float* W_ = w[l];
      for (int j = 0; j < no; j++) {
        float s = b[l][j]; const float* r = W_ + (size_t)j * cur;
        for (int i = 0; i < cur; i++) s += r[i] * a[i];
        c[j] = (l < nLayers - 1) ? (s > 0 ? s : 0) : s;
      }
      memcpy(a, c, 4 * no); cur = no;
    }
    float mx = a[0]; for (int i = 1; i < cur; i++) if (a[i] > mx) mx = a[i];
    float sum = 0; for (int i = 0; i < cur; i++) { out[i] = expf(a[i] - mx); sum += out[i]; }
    for (int i = 0; i < cur; i++) out[i] /= sum;
  }
};
}  // namespace nn
