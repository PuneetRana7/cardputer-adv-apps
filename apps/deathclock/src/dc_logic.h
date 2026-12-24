// deathclock: pure logic (no Arduino, no I/O) so it can be tested on the host: `pio test -e native`.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ---- number entry ----------------------------------------------------------------------------------------
#define DC_IN_CAP 40

struct DcInput { char buf[DC_IN_CAP]; int len; };

inline void dc_input_clear(DcInput& in) { in.len = 0; in.buf[0] = 0; }

// Accepts digits and single spaces (no leading space, no double space). Returns true if the key was taken.
inline bool dc_input_push(DcInput& in, char c) {
  if (in.len >= DC_IN_CAP - 1) return false;
  if (c >= '0' && c <= '9') { in.buf[in.len++] = c; in.buf[in.len] = 0; return true; }
  if (c == ' ') {
    if (in.len == 0 || in.buf[in.len - 1] == ' ') return false;
    in.buf[in.len++] = c; in.buf[in.len] = 0; return true;
  }
  return false;
}
inline void dc_input_back(DcInput& in) { if (in.len > 0) { in.buf[--in.len] = 0; } }

// True only if the text is exactly the sequence: numbers in order, separated by spaces, canonical decimal
// (no leading zeros), a trailing space is tolerated. Anything else (missing, extra, wrong order) is false.
inline bool dc_seq_match(const char* s, const int* seq, int n) {
  const char* p = s;
  for (int i = 0; i < n; i++) {
    char want[16]; int wl = snprintf(want, sizeof want, "%d", seq[i]);
    if (strncmp(p, want, wl) != 0) return false;
    p += wl;
    if (i < n - 1) { if (*p != ' ') return false; p++; }
  }
  if (*p == ' ') p++;
  return *p == 0;
}

// ---- timer -----------------------------------------------------------------------------------------------
enum DcPhase { DC_RUN = 0, DC_WARN = 1, DC_SIREN = 2, DC_ZERO = 3 };

// rem = seconds left (may be <= 0). WARN in the last warnAt seconds, SIREN in the last sirenAt, ZERO at 0.
inline DcPhase dc_phase(int rem, int warnAt, int sirenAt) {
  if (rem <= 0) return DC_ZERO;
  if (rem <= sirenAt) return DC_SIREN;
  if (rem <= warnAt) return DC_WARN;
  return DC_RUN;
}

// One short beep every `period` seconds during WARN (checked once per distinct second).
inline bool dc_beep_due(int rem, int warnAt, int sirenAt, int period) {
  if (period <= 0 || dc_phase(rem, warnAt, sirenAt) != DC_WARN) return false;
  return (warnAt - rem) % period == 0;
}

// Siren tone: two alternating pitches, one switch per 350 ms.
inline int dc_siren_hz(unsigned long ms) { return ((ms / 350) & 1) ? 1000 : 760; }

// "60:00", "07:59", "00:00". Minutes are not capped below 1000.
inline void dc_fmt_clock(int rem, char* out, size_t n) {
  if (rem < 0) rem = 0;
  int m = rem / 60; if (m > 999) m = 999;
  snprintf(out, n, "%02d:%02d", m, rem % 60);
}

// ---- glyphs (drawn strokes, not a font) ----------------------------------------------------------------
// A glyph is 5 strokes on a 3x3 point grid: kind 0 = line a->b, 1 = ring at a, 2 = dot at a.
struct DcStroke { uint8_t kind, a, b; };

inline uint32_t dc_lcg(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 16; }

inline void dc_glyph(uint32_t seed, DcStroke out[5]) {
  uint32_t s = seed * 2654435761u + 12345u;
  for (int i = 0; i < 5; i++) {
    uint32_t r = dc_lcg(s) % 10;
    out[i].kind = r < 6 ? 0 : (r < 8 ? 1 : 2);
    out[i].a = dc_lcg(s) % 9;
    out[i].b = dc_lcg(s) % 9;
    if (out[i].kind == 0 && out[i].a == out[i].b) out[i].b = (out[i].b + 4) % 9;
  }
}
