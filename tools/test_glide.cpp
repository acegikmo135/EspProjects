// host test: simulate noisy swipes over the QWERTY layout and check recognition.  build: g++ -O2 -std=c++11 -Isrc tools/test_glide.cpp src/glide.cpp src/dict_data.cpp -o /tmp/tg
#include "glide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>
using namespace glide;
static const char* rows[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
int main(int argc, char** argv) {
  Layout L; L.keyW = 24;
  for (int r = 0; r < 3; r++) { int n = strlen(rows[r]); int ox = r == 1 ? 12 : r == 2 ? 36 : 0; for (int i = 0; i < n; i++) { int c = rows[r][i] - 'a'; L.kx[c] = ox + i * 24 + 12; L.ky[c] = 132 + r * 40 + 20; } }
  std::vector<std::string> words; const char* p = dictBlob;
  while (*p) { const char* e = strchr(p, '\n'); words.push_back(std::string(p, e - p)); p = e + 1; }
  srand(7); int tested = 0, top1 = 0, top3 = 0;
  for (size_t wi = 0; wi < words.size() && wi < 3000; wi += 3) {
    const std::string& w = words[wi]; if (w.size() < 3) continue;
    std::vector<Pt> path; float jx = (rand() % 100 - 50) / 50.0f * 4, jy = (rand() % 100 - 50) / 50.0f * 4;
    std::vector<Pt> ks; for (size_t i = 0; i < w.size(); i++) { if (i && w[i] == w[i - 1]) continue; int c = w[i] - 'a'; ks.push_back({L.kx[c] + jx + (rand() % 9 - 4), L.ky[c] + jy + (rand() % 9 - 4)}); }
    for (size_t i = 0; i + 1 < ks.size(); i++) for (int s = 0; s < 12; s++) { float t = s / 12.0f; path.push_back({ks[i].x + (ks[i + 1].x - ks[i].x) * t + (rand() % 5 - 2) * 0.6f, ks[i].y + (ks[i + 1].y - ks[i].y) * t + (rand() % 5 - 2) * 0.6f}); }
    path.push_back(ks.back());
    char out[3][16]; int n = decode(path.data(), path.size(), L, out, 3);
    tested++; if (n > 0 && w == out[0]) top1++; for (int i = 0; i < n; i++) if (w == out[i]) { top3++; break; }
    if (argc > 1 && !(n > 0 && w == out[0])) printf("miss %s -> %s %s\n", w.c_str(), n > 0 ? out[0] : "-", n > 1 ? out[1] : "-");
  }
  printf("tested %d  top1 %.1f%%  top3 %.1f%%\n", tested, 100.0 * top1 / tested, 100.0 * top3 / tested);
  return top1 * 100 / tested >= 80 ? 0 : 1;
}
