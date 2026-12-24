// Level 5: code breaker (CodeBreaker): 4 positions, digits 1..6, 8 attempts.
#pragma once
#include "common.h"

namespace pz {

struct CodeBreaker {
  static const int LEN = 4, COLORS = 6, MAXTRY = 8;
  uint8_t secret[LEN];
  uint8_t guess[MAXTRY][LEN];
  uint8_t black[MAXTRY], white[MAXTRY];
  int tries = 0;
  bool won = false;

  void generate(Rng& r) {
    for (int i = 0; i < LEN; i++) secret[i] = 1 + r.below(COLORS);
    tries = 0; won = false;
  }
  static void score(const uint8_t* s, const uint8_t* g, int& b, int& w) {
    int cs[COLORS + 1] = {0}, cg[COLORS + 1] = {0};
    b = w = 0;
    for (int i = 0; i < LEN; i++) {
      if (s[i] == g[i]) b++;
      else { cs[s[i]]++; cg[g[i]]++; }
    }
    for (int c = 1; c <= COLORS; c++) w += cs[c] < cg[c] ? cs[c] : cg[c];
  }
  // Submit a guess. Returns false if invalid or the game is over.
  bool submit(const uint8_t* g) {
    if (won || tries >= MAXTRY) return false;
    for (int i = 0; i < LEN; i++) if (g[i] < 1 || g[i] > COLORS) return false;
    memcpy(guess[tries], g, LEN);
    int b, w; score(secret, g, b, w);
    black[tries] = b; white[tries] = w; tries++;
    if (b == LEN) won = true;
    return true;
  }
  bool lost() const { return !won && tries >= MAXTRY; }
};

}  // namespace pz
