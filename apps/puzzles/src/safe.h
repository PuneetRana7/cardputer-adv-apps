// Level 8: safe cracker. Turn the dial by tilting; the click sound is the clue.
// Three numbers: right, left, right. Press at the number where the dial "clicks".
#pragma once
#include "common.h"
#include <math.h>

namespace pz {

struct Safe {
  static const int MAXN = 100, LEN = 3;
  int code[LEN];
  int stage = 0, fails = 0;
  float pos = 0;      // 0..MAXN
  int lastDir = 0;    // +1 right, -1 left
  int lastWhole = 0;
  bool open = false;

  void generate(Rng& r) {
    for (int i = 0; i < LEN; i++) {
      do code[i] = 5 + r.below(MAXN - 10); while (i && abs(code[i] - code[i - 1]) < 15);
    }
    stage = fails = 0; pos = 0; lastDir = 0; lastWhole = 0; open = false;
  }
  int whole() const { return ((int)floorf(pos + 0.5f) % MAXN + MAXN) % MAXN; }
  int wantDir() const { return stage % 2 == 0 ? 1 : -1; }
  bool onCode() const { return whole() == code[stage]; }

  // Rotate by delta units (can be fractional). Returns number of ticks crossed (signed by direction).
  int rotate(float delta) {
    if (open) return 0;
    if (delta > 0) lastDir = 1; else if (delta < 0) lastDir = -1;
    pos += delta;
    while (pos < 0) pos += MAXN;
    while (pos >= MAXN) pos -= MAXN;
    int w = whole(), ticks = 0;
    if (w != lastWhole) { ticks = 1; lastWhole = w; }
    return ticks;
  }
  // Player confirms the current number. Returns true if this stage was correct.
  bool press() {
    if (open) return true;
    if (onCode() && lastDir == wantDir()) {
      stage++;
      if (stage >= LEN) open = true;
      return true;
    }
    stage = 0; fails++;
    return false;
  }
};

}  // namespace pz
