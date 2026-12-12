#pragma once
// Locates the partition called ESP-SDC on a raw SD card image.
// Pure C++ (no Arduino deps) so it can be unit-tested on the host.
//
// A partition "is named" ESP-SDC if ANY of these match (case-insensitive):
//   * GPT partition name
//   * FAT/FAT32/exFAT volume label stored in the root directory
//   * FAT/FAT32 volume label stored in the boot sector
// Nothing else on the card is ever used.
#include <stdint.h>
#include <string.h>
#include <ctype.h>

struct SectorReader { virtual bool read(uint32_t lba, uint8_t* buf512) = 0; virtual ~SectorReader() {} };

namespace pf {
static inline uint16_t le16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static inline uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t le64(const uint8_t* p) { return le32(p) | ((uint64_t)le32(p + 4) << 32); }

// compare label (ascii, space/NUL padded, `n` bytes) with wanted
static inline bool labelEq(const char* a, int n, const char* want) {
  int l = n; while (l > 0 && (a[l - 1] == ' ' || a[l - 1] == 0)) l--;
  if ((int)strlen(want) != l) return false;
  for (int i = 0; i < l; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)want[i])) return false;
  return true;
}

struct Labels { char boot[12]; char dir[40]; bool valid; };

static inline bool vbrLabels(SectorReader& rd, uint32_t lba, Labels& L) {
  uint8_t s[512];
  L.boot[0] = 0; L.dir[0] = 0; L.valid = false;
  if (!rd.read(lba, s)) return false;
  if (s[510] != 0x55 || s[511] != 0xAA) return false;
  uint8_t sec[512];
  if (!memcmp(s + 3, "EXFAT   ", 8)) {
    uint32_t heapOff = le32(s + 88), rootClus = le32(s + 96);
    uint8_t spcShift = s[109];
    if (s[108] != 9 || spcShift > 12 || rootClus < 2) return false;
    uint32_t spc = 1u << spcShift, first = lba + heapOff + ((rootClus - 2) << spcShift);
    for (uint32_t i = 0; i < spc && i < 8; i++) {
      if (!rd.read(first + i, sec)) return false;
      for (int o = 0; o < 512; o += 32) {
        if (sec[o] == 0x00) { L.valid = true; return true; }
        if (sec[o] == 0x83) {
          int n = sec[o + 1]; if (n > 11) n = 11;
          for (int k = 0; k < n; k++) { uint16_t ch = le16(sec + o + 2 + 2 * k); L.dir[k] = ch < 128 ? (char)ch : '?'; }
          L.dir[n] = 0; L.valid = true; return true;
        }
      }
    }
    L.valid = true; return true;
  }
  if (le16(s + 11) != 512) return false;
  uint8_t spc = s[13]; uint16_t rsvd = le16(s + 14); uint8_t nfats = s[16];
  uint16_t rootEnt = le16(s + 17), fat16 = le16(s + 22); uint32_t fat32 = le32(s + 36);
  if (spc == 0 || (spc & (spc - 1)) || nfats == 0) return false;
  bool is32 = (fat16 == 0);
  if (is32 ? memcmp(s + 0x52, "FAT32", 5) : memcmp(s + 0x36, "FAT", 3)) return false;
  if (s[is32 ? 0x42 : 0x26] == 0x29) { memcpy(L.boot, s + (is32 ? 0x47 : 0x2B), 11); L.boot[11] = 0; }
  uint32_t rootLba; uint32_t rootSecs;
  if (is32) {
    uint32_t rc = le32(s + 44); if (rc < 2) { L.valid = true; return true; }
    rootLba = lba + rsvd + (uint32_t)nfats * fat32 + (rc - 2) * spc; rootSecs = spc;
  } else {
    rootLba = lba + rsvd + (uint32_t)nfats * fat16; rootSecs = (rootEnt * 32u + 511) / 512;
  }
  for (uint32_t i = 0; i < rootSecs && i < 16; i++) {
    if (!rd.read(rootLba + i, sec)) return false;
    for (int o = 0; o < 512; o += 32) {
      if (sec[o] == 0x00) { L.valid = true; return true; }
      if (sec[o] == 0xE5) continue;
      uint8_t at = sec[o + 11];
      if (at != 0x0F && (at & 0x18) == 0x08) { memcpy(L.dir, sec + o, 11); L.dir[11] = 0; L.valid = true; return true; }
    }
  }
  L.valid = true; return true;
}

static inline bool matches(SectorReader& rd, uint32_t lba, const char* want) {
  Labels L;
  if (!vbrLabels(rd, lba, L)) return false;
  return labelEq(L.dir, (int)strlen(L.dir), want) || labelEq(L.boot, (int)strlen(L.boot), want);
}

// returns true and fills start/count when a partition named `want` exists. `how` receives a short description.
static inline bool find(SectorReader& rd, const char* want, uint32_t totalSectors, uint32_t& start, uint32_t& count, char* how) {
  uint8_t s[512];
  if (!rd.read(0, s)) return false;
  // whole-card FAT volume ("super floppy")
  if (s[510] == 0x55 && s[511] == 0xAA && (s[0] == 0xEB || s[0] == 0xE9) && matches(rd, 0, want)) {
    start = 0; count = totalSectors; strcpy(how, "whole card"); return true;
  }
  if (s[510] != 0x55 || s[511] != 0xAA) return false;
  bool gpt = false;
  for (int i = 0; i < 4; i++) if (s[446 + 16 * i + 4] == 0xEE) gpt = true;
  if (gpt) {
    uint8_t h[512];
    if (!rd.read(1, h) || memcmp(h, "EFI PART", 8)) return false;
    uint64_t eLba = pf::le64(h + 72); uint32_t n = le32(h + 80), esz = le32(h + 84);
    if (esz < 128 || esz > 512 || n == 0) return false;
    if (n > 128) n = 128;
    for (int pass = 0; pass < 2; pass++) {           // pass 0: GPT name, pass 1: filesystem label
      uint8_t buf[512]; uint64_t cached = ~0ull;
      for (uint32_t i = 0; i < n; i++) {
        uint64_t off = (uint64_t)i * esz, lba = eLba + off / 512;
        if (lba != cached) { if (!rd.read((uint32_t)lba, buf)) return false; cached = lba; }
        const uint8_t* e = buf + (off % 512);
        bool empty = true; for (int k = 0; k < 16; k++) if (e[k]) { empty = false; break; }
        if (empty) continue;
        uint64_t f = le64(e + 32), l = le64(e + 40);
        if (l < f || l >= totalSectors) continue;
        bool ok;
        if (pass == 0) {
          char nm[40]; int k = 0;
          for (; k < 36; k++) { uint16_t ch = le16(e + 56 + 2 * k); if (!ch) break; nm[k] = ch < 128 ? (char)ch : '?'; }
          nm[k] = 0; ok = labelEq(nm, k, want);
        } else ok = matches(rd, (uint32_t)f, want);
        if (ok) { start = (uint32_t)f; count = (uint32_t)(l - f + 1); strcpy(how, pass == 0 ? "GPT name" : "GPT fs label"); return true; }
      }
    }
    return false;
  }
  for (int i = 0; i < 4; i++) {
    const uint8_t* e = s + 446 + 16 * i;
    uint8_t t = e[4]; uint32_t st = le32(e + 8), n = le32(e + 12);
    if (!t || t == 0x05 || t == 0x0F || t == 0x85 || n == 0) continue;
    if (matches(rd, st, want)) { start = st; count = n; strcpy(how, "MBR partition"); return true; }
  }
  return false;
}
}  // namespace pf
