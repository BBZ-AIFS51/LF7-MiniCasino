// Ersatz fuer Arduino.h im PC-Simulator: Zeit, Serial und ein paar Helfer.
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
#include <algorithm>
#include <initializer_list>
#endif

uint32_t millis();
void delay(uint32_t ms);

struct SimSerial {
  void begin(int) {}
  int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void println(const char* s = "");
  void print(const char* s);
  size_t write(const uint8_t*, size_t n) { return n; }
  size_t write(uint8_t) { return 1; }
  int available() { return 0; }
  int read() { return -1; }
};
extern SimSerial Serial;

template <class T, class L, class H>
inline T constrain(T v, L lo, H hi) {
  return v < (T)lo ? (T)lo : v > (T)hi ? (T)hi : v;
}
