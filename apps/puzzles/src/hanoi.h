// Level 3: Tower of Hanoi, 4 disks (minimum 15 moves).
#pragma once
#include "common.h"

namespace pz {

struct Hanoi {
  static const int MAXN = 8;
  uint8_t peg[3][MAXN];
  uint8_t cnt[3];
  int disks = 4, moves = 0;

  void reset(int n = 4) {
    disks = n; moves = 0;
    memset(peg, 0, sizeof peg); memset(cnt, 0, sizeof cnt);
    for (int i = 0; i < n; i++) peg[0][i] = n - i;  // bottom first, larger = bigger
    cnt[0] = n;
  }
  int top(int p) const { return cnt[p] ? peg[p][cnt[p] - 1] : 0; }
  bool canMove(int f, int t) const {
    if (f == t || f < 0 || t < 0 || f > 2 || t > 2 || !cnt[f]) return false;
    return !cnt[t] || top(f) < top(t);
  }
  bool move(int f, int t) {
    if (!canMove(f, t)) return false;
    peg[t][cnt[t]++] = peg[f][--cnt[f]];
    moves++;
    return true;
  }
  bool solved() const { return cnt[2] == disks; }
  int minMoves() const { return (1 << disks) - 1; }
};

}  // namespace pz
