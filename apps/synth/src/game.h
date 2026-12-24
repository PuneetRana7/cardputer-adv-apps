// "Repeat the melody": the board plays a phrase on the middle row (a..l), you repeat it.
// Every level adds one note to the same phrase and, every second level, one more key to the pool.
// A wrong key resets to level 1 with a new phrase.
#pragma once
#include "dsp.h"

namespace sy {

struct Game {
  enum Ph { OFF, SHOW, TURN, WIN, FAIL };
  static constexpr int MAXLEN = 32;
  static constexpr float NOTE_T = 0.5f, GATE_T = 0.38f, LEAD_T = 0.7f, WIN_T = 0.9f, FAIL_T = 1.5f;

  Ph ph = OFF;
  int level = 1, best = 0, lastLevel = 1;
  int seq[MAXLEN];
  int len = 0, pos = 0;
  float t = 0;
  Rng rng;

  static int lenFor(int level) { int l = level + 2; return l > MAXLEN ? MAXLEN : l; }
  static int poolFor(int level) { int p = 5 + (level - 1) / 2; return p > 9 ? 9 : p; }   // keys a..l: 5..9 notes

  void fill(int upto) {
    for (int i = len; i < upto; i++) seq[i] = rng.below(poolFor(level));
    len = upto;
  }
  void begin() { ph = SHOW; t = -LEAD_T; pos = 0; }
  void start(uint32_t seed) {
    rng.s = seed ? seed : 1u;
    level = 1; len = 0; fill(lenFor(1)); begin();
  }
  void stop() { ph = OFF; }

  // Advances time. Returns the pool index (0..8) the board is sounding right now, or -1 for silence.
  int step(float dt) {
    if (ph == OFF) return -1;
    t += dt;
    if (ph == SHOW) {
      if (t < 0) return -1;
      int i = (int)(t / NOTE_T);
      if (i >= len) { ph = TURN; pos = 0; t = 0; return -1; }
      return (t - i * NOTE_T) < GATE_T ? seq[i] : -1;
    }
    if (ph == WIN && t >= WIN_T) { fill(lenFor(level)); begin(); }
    else if (ph == FAIL && t >= FAIL_T) { level = 1; len = 0; fill(lenFor(1)); begin(); }
    return -1;
  }

  // The player pressed a note (pool index). Returns 1 correct, 2 level complete, 0 wrong, -1 ignored.
  int press(int idx) {
    if (ph != TURN) return -1;
    if (idx != seq[pos]) { lastLevel = level; ph = FAIL; t = 0; return 0; }
    pos++;
    if (pos >= len) {
      if (level > best) best = level;
      level++; ph = WIN; t = 0; return 2;
    }
    return 1;
  }
};

}  // namespace sy
