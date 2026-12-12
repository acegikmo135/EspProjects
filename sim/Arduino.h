// Host-side shim of the Arduino core, just enough to compile the UI sources for screenshot simulation.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
using std::min; using std::max; using std::abs;
#define PROGMEM
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define HIGH 1
#define LOW 0
typedef uint8_t byte;
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#define PI 3.1415926535897932384626433832795
static inline long map(long x, long in_min, long in_max, long out_min, long out_max) { return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min; }
uint32_t millis();
void delay(uint32_t ms);
time_t sim_time(time_t*);
#define time(p) sim_time(p)
static inline void pinMode(int, int) {}
static inline int digitalRead(int) { return 1; }
static inline void digitalWrite(int, int) {}
static inline void neopixelWrite(int, uint8_t, uint8_t, uint8_t) {}
static inline uint32_t esp_random() { return (uint32_t)rand() * 2654435761u; }
static inline void* ps_malloc(size_t n) { return malloc(n); }
#define log_e(...) 
#define log_w(...) 
#define log_i(...) 
#define log_d(...) 
#include "WString.h"
struct SerialStub { void print(const char* s) { fputs(s, stdout); } void println(const char* s = "") { puts(s); } void begin(int) {} void printf(const char* f, ...) {} };
extern SerialStub Serial;
struct EspStub {
  const char* getChipModel() { return "ESP32-S3"; } int getChipRevision() { return 0; } int getChipCores() { return 2; }
  uint32_t getFlashChipSize() { return 16u << 20; } uint32_t getFreePsram() { return 7u << 20; } uint32_t getPsramSize() { return 8u << 20; }
  uint32_t getFreeHeap() { return 210000; } void restart() {}
};
extern EspStub ESP;
int getCpuFrequencyMhz(); float temperatureRead();
