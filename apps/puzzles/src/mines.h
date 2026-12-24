// Level 11: Minesweeper 8x8, 10 mines. Mines are placed after the first reveal, so the first
// click (and its neighbours) is always safe.
#pragma once
#include "common.h"

namespace pz {

struct Mines {
  static const int N = 8, MINES = 10;
  uint8_t mine[N * N], rev[N * N], flag[N * N], adj[N * N];
  bool placed = false, dead = false;
  Rng rng;

  void reset(uint32_t seed) {
    memset(mine, 0, sizeof mine); memset(rev, 0, sizeof rev);
    memset(flag, 0, sizeof flag); memset(adj, 0, sizeof adj);
    placed = dead = false; rng.seed(seed);
  }
  void place(int sx, int sy) {
    int n = 0;
    while (n < MINES) {
      int i = rng.below(N * N), x = i % N, y = i / N;
      if (mine[i] || (abs(x - sx) <= 1 && abs(y - sy) <= 1)) continue;
      mine[i] = 1; n++;
    }
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
      int c = 0;
      for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        int a = x + i, b = y + j;
        if ((i || j) && a >= 0 && b >= 0 && a < N && b < N && mine[b * N + a]) c++;
      }
      adj[y * N + x] = c;
    }
    placed = true;
  }
  void reveal(int x, int y) {
    if (dead || x < 0 || y < 0 || x >= N || y >= N) return;
    int i = y * N + x;
    if (rev[i] || flag[i]) return;
    if (!placed) place(x, y);
    rev[i] = 1;
    if (mine[i]) { dead = true; return; }
    if (adj[i] == 0)
      for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) if (j || k) reveal(x + k, y + j);
  }
  void toggleFlag(int x, int y) { int i = y * N + x; if (!rev[i]) flag[i] = !flag[i]; }
  bool won() const {
    if (dead || !placed) return false;
    for (int i = 0; i < N * N; i++) if (!mine[i] && !rev[i]) return false;
    return true;
  }
  int flags() const { int c = 0; for (uint8_t f : flag) c += f; return c; }
};

}  // namespace pz
