// Level 9: Nonogram 8x8. The win check compares the board with the clues, so any valid fill wins
// (the built-in picture is uniquely solvable, checked by the native tests).
#pragma once
#include "common.h"

namespace pz {

struct Nonogram {
  static const int N = 8;
  uint8_t pic[N];        // solution rows, bit 7 = leftmost cell
  uint8_t cell[N * N];   // 0 empty, 1 filled, 2 marked empty
  uint8_t rowClue[N][5], rowN[N], colClue[N][5], colN[N];

  static void clueOf(const uint8_t* line, uint8_t* out, uint8_t& n) {
    n = 0; int run = 0;
    for (int i = 0; i < N; i++) {
      if (line[i]) run++;
      else if (run) { out[n++] = run; run = 0; }
    }
    if (run) out[n++] = run;
    if (!n) out[n++] = 0;
  }
  void load(const uint8_t* rows) {
    memcpy(pic, rows, N);
    memset(cell, 0, sizeof cell);
    uint8_t line[N];
    for (int y = 0; y < N; y++) {
      for (int x = 0; x < N; x++) line[x] = (pic[y] >> (7 - x)) & 1;
      clueOf(line, rowClue[y], rowN[y]);
    }
    for (int x = 0; x < N; x++) {
      for (int y = 0; y < N; y++) line[y] = (pic[y] >> (7 - x)) & 1;
      clueOf(line, colClue[x], colN[x]);
    }
  }
  void toggleFill(int x, int y) { uint8_t& c = cell[y * N + x]; c = (c == 1) ? 0 : 1; }
  void toggleMark(int x, int y) { uint8_t& c = cell[y * N + x]; c = (c == 2) ? 0 : 2; }
  bool solved() const {
    uint8_t line[N], out[5], n;
    for (int y = 0; y < N; y++) {
      for (int x = 0; x < N; x++) line[x] = cell[y * N + x] == 1;
      clueOf(line, out, n);
      if (n != rowN[y] || memcmp(out, rowClue[y], n)) return false;
    }
    for (int x = 0; x < N; x++) {
      for (int y = 0; y < N; y++) line[y] = cell[y * N + x] == 1;
      clueOf(line, out, n);
      if (n != colN[x] || memcmp(out, colClue[x], n)) return false;
    }
    return true;
  }
};

static const uint8_t NONO_HEART[8] = {0b01100110, 0b11111111, 0b11111111, 0b11111111,
                                       0b01111110, 0b00111100, 0b00011000, 0b00000000};

}  // namespace pz
