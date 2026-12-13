#include "glide.h"
#include <math.h>
#include <string.h>

namespace glide {
static const int M = 32;                       // resampling points

static float dist(const Pt& a, const Pt& b) { float dx = a.x - b.x, dy = a.y - b.y; return sqrtf(dx * dx + dy * dy); }

// resample polyline p[0..n) into M points evenly spaced along its length; returns the length
static float resample(const Pt* p, int n, Pt* out) {
  float total = 0; for (int i = 1; i < n; i++) total += dist(p[i - 1], p[i]);
  if (total < 1e-3f) { for (int i = 0; i < M; i++) out[i] = p[0]; return 0; }
  float step = total / (M - 1), acc = 0; int k = 1; out[0] = p[0];
  float segStart = 0;
  for (int i = 1; i < M - 1; i++) {
    float target = step * i;
    while (k < n - 1 && segStart + dist(p[k - 1], p[k]) < target) { segStart += dist(p[k - 1], p[k]); k++; }
    float sl = dist(p[k - 1], p[k]); float t = sl > 1e-4f ? (target - segStart) / sl : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    out[i] = {p[k - 1].x + (p[k].x - p[k - 1].x) * t, p[k - 1].y + (p[k].y - p[k - 1].y) * t};
  }
  out[M - 1] = p[n - 1]; (void)acc;
  return total;
}

int decode(const Pt* path, int n, const Layout& lay, char out[][16], int maxOut) {
  if (n < 2 || maxOut <= 0) return 0;
  Pt up[M]; float ulen = resample(path, n, up);
  if (ulen < lay.keyW * 1.2f) return 0;
  const float endTol = lay.keyW * 1.7f;
  struct Best { float s; char w[16]; } best[6]; int nb = 0; const int cap = maxOut < 6 ? maxOut : 6;
  const char* p = dictBlob; int rank = 0;
  while (*p) {
    char w[16]; int len = 0; while (p[len] && p[len] != '\n' && len < 15) len++;
    memcpy(w, p, len); w[len] = 0; p += len; if (*p == '\n') p++; rank++;
    if (len < 2) continue;
    int f = w[0] - 'a', l = w[len - 1] - 'a';
    if (dist(up[0], {lay.kx[f], lay.ky[f]}) > endTol || dist(up[M - 1], {lay.kx[l], lay.ky[l]}) > endTol) continue;
    Pt tp[16]; int tn = 0;
    for (int i = 0; i < len; i++) { int c = w[i] - 'a'; if (i && w[i] == w[i - 1]) continue; tp[tn++] = {lay.kx[c], lay.ky[c]}; }
    if (tn < 2) continue;
    Pt tr[M]; float tl = resample(tp, tn, tr);
    float ratio = tl / ulen; if (ratio < 0.55f || ratio > 1.8f) continue;
    float s = 0; for (int i = 0; i < M; i++) s += dist(up[i], tr[i]);
    s /= M;
    s += (float)rank * (lay.keyW * 0.35f / 7000.0f) * 2.0f;       // prefer frequent words (up to ~0.7 key width)
    if (nb == cap && s >= best[nb - 1].s) continue;
    int pos = nb < cap ? nb++ : nb - 1;
    while (pos > 0 && best[pos - 1].s > s) { best[pos] = best[pos - 1]; pos--; }
    best[pos].s = s; memcpy(best[pos].w, w, 16);
  }
  for (int i = 0; i < nb && i < maxOut; i++) memcpy(out[i], best[i].w, 16);
  return nb < maxOut ? nb : maxOut;
}
}  // namespace glide
