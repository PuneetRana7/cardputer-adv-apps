// WAV (PCM 16-bit mono) header and small helpers. No Arduino dependencies: unit-tested on the host (env:native).
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace dwav {

static const int HEADER_SIZE = 44;

inline void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
inline void put16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

// Fills a canonical 44-byte header for `dataBytes` bytes of 16-bit mono PCM.
inline void header(uint8_t* h, uint32_t dataBytes, uint32_t rate) {
  memcpy(h, "RIFF", 4); put32(h + 4, 36 + dataBytes); memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 16); put16(h + 20, 1); put16(h + 22, 1); put32(h + 24, rate);
  put32(h + 28, rate * 2); put16(h + 32, 2); put16(h + 34, 16);
  memcpy(h + 36, "data", 4); put32(h + 40, dataBytes);
}

inline uint32_t seconds(uint32_t fileBytes, uint32_t rate) {
  return fileBytes > HEADER_SIZE ? (fileBytes - HEADER_SIZE) / (rate * 2) : 0;
}

// Peak of a block as 0..100 (for the level meter).
inline int peakPercent(const int16_t* x, int n) {
  int p = 0; for (int i = 0; i < n; i++) { int a = x[i] < 0 ? -(int)x[i] : x[i]; if (a > p) p = a; }
  return p * 100 / 32768;
}

// "20261013_142530.wav" -> "13.10 14:25:30" ; anything else is returned as is (without .wav). out >= 24 bytes.
inline void prettyName(const char* fn, char* out, int n) {
  int y, mo, d, h, mi, s;
  if (sscanf(fn, "%4d%2d%2d_%2d%2d%2d", &y, &mo, &d, &h, &mi, &s) == 6 && strlen(fn) >= 15) snprintf(out, n, "%02d.%02d %02d:%02d:%02d", d, mo, h, mi, s);
  else { snprintf(out, n, "%s", fn); char* dot = strrchr(out, '.'); if (dot) *dot = 0; }
}

}  // namespace dwav
