// Level 6: Echo. Repeat a growing sequence of 4 tones; win after ROUNDS rounds.
#pragma once
#include "common.h"

namespace pz {

struct Echo {
  static const int ROUNDS = 8, MAXLEN = 16;
  uint8_t seq[MAXLEN];
  int len = 0, pos = 0;
  enum Result { WRONG, OK, ROUND_DONE, WIN };

  static int freq(int b) { static const int f[4] = {262, 330, 392, 523}; return f[b & 3]; }

  void start(Rng& r) {
    for (int i = 0; i < MAXLEN; i++) seq[i] = r.below(4);
    len = 1; pos = 0;
  }
  // Player presses a button (0..3).
  Result input(int b) {
    if (b != seq[pos]) { pos = 0; return WRONG; }
    pos++;
    if (pos < len) return OK;
    pos = 0;
    if (len >= ROUNDS) return WIN;
    len++;
    return ROUND_DONE;
  }
  void retry() { pos = 0; }
};

}  // namespace pz
