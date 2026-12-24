// Level 1: Lights 5x5. Solvable by construction: the board is made by pressing
// random cells on a cleared board, so pressing the same cells again clears it.
#pragma once
#include "common.h"

namespace pz {

struct Lights {
  static const int N = 5;
  bool on[N * N];
  bool solution[N * N];  // cells to press (in any order) to clear the board
  int moves = 0;

  void press(int x, int y) {
    toggle(x, y); toggle(x - 1, y); toggle(x + 1, y); toggle(x, y - 1); toggle(x, y + 1);
  }
  void toggle(int x, int y) { if (x >= 0 && y >= 0 && x < N && y < N) on[y * N + x] = !on[y * N + x]; }
  bool solved() const { for (bool b : on) if (b) return false; return true; }

  void generate(Rng& r) {
    do {
      memset(on, 0, sizeof on);
      for (int i = 0; i < N * N; i++) {
        solution[i] = r.below(2);
        if (solution[i]) press(i % N, i / N);
      }
    } while (solved());
    moves = 0;
  }
  bool play(int x, int y) { press(x, y); moves++; return solved(); }
};

}  // namespace pz
