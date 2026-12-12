#pragma once
#include "Arduino.h"
typedef int oflag_t;
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x40
#define O_TRUNC 0x200
#define O_AT_END 0x400
struct FsFile {
  FILE* f = nullptr; bool dir = false;
  operator bool() const { return f != nullptr; }
  int read(void* b, size_t n) { return f ? (int)fread(b, 1, n, f) : -1; }
  int read() { unsigned char c; return f && fread(&c, 1, 1, f) == 1 ? c : -1; }
  size_t write(const void* b, size_t n) { return f ? fwrite(b, 1, n, f) : 0; }
  size_t write(uint8_t c) { return write(&c, 1); }
  bool seekSet(uint64_t p) { return f && fseek(f, (long)p, SEEK_SET) == 0; }
  uint64_t fileSize() { if (!f) return 0; long c = ftell(f); fseek(f, 0, SEEK_END); long e = ftell(f); fseek(f, c, SEEK_SET); return e; }
  void close() { if (f) fclose(f); f = nullptr; }
  bool isDir() { return dir; }
  size_t print(const char* s) { return write(s, strlen(s)); }
};
