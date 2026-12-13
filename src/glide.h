#pragma once
// Glide (swipe) typing: matches a finger path over the on-screen letter keys against a frequency-ordered word list.
namespace glide {
extern const char dictBlob[];                 // '\n' separated lowercase words, most frequent first
struct Pt { float x, y; };
struct Layout { float kx[26], ky[26]; float keyW; };   // key centres (screen px) for letters a..z
// Returns the number of candidates written to out (best first). Each candidate is a NUL-terminated word.
int decode(const Pt* path, int n, const Layout& lay, char out[][16], int maxOut);
}
