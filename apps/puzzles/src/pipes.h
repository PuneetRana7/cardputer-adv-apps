// Level 10: Pipes. Connect each pair of dots with a path so that every cell is covered.
// The built-in level is checked by a solver in the native tests.
#pragma once
#include "common.h"

namespace pz {

struct Pipes {
  static const int N = 6, COLORS = 5, CELLS = N * N;
  int ends[COLORS][2];
  int8_t owner[CELLS];            // colour that occupies the cell, -1 = empty
  uint8_t path[COLORS][CELLS];
  uint8_t plen[COLORS];
  bool complete[COLORS];
  int active = -1;                // colour being drawn
  int cursor = 0;

  void load(const int (*pairs)[2]) {
    for (int c = 0; c < COLORS; c++) { ends[c][0] = pairs[c][0]; ends[c][1] = pairs[c][1]; }
    reset();
  }
  void reset() {
    for (int i = 0; i < CELLS; i++) owner[i] = -1;
    for (int c = 0; c < COLORS; c++) { plen[c] = 0; complete[c] = false; owner[ends[c][0]] = c; owner[ends[c][1]] = c; }
    active = -1; cursor = ends[0][0];
  }
  int endpointOf(int cell) const {
    for (int c = 0; c < COLORS; c++) if (ends[c][0] == cell || ends[c][1] == cell) return c;
    return -1;
  }
  int indexIn(int c, int cell) const {
    for (int i = 0; i < plen[c]; i++) if (path[c][i] == cell) return i;
    return -1;
  }
  void truncateTo(int c, int idx) {  // keep path[0..idx]
    for (int i = idx + 1; i < plen[c]; i++) owner[path[c][i]] = -1;
    plen[c] = idx + 1;
    complete[c] = false;
    for (int k = 0; k < 2; k++) owner[ends[c][k]] = c;
  }
  void clearPath(int c) {
    for (int i = 0; i < plen[c]; i++) owner[path[c][i]] = -1;
    plen[c] = 0; complete[c] = false;
    for (int k = 0; k < 2; k++) owner[ends[c][k]] = c;
  }
  // OK key: start drawing from an endpoint, continue from an own path cell, or stop drawing.
  void press() {
    if (active >= 0) { active = -1; return; }
    int e = endpointOf(cursor);
    if (e >= 0) {
      clearPath(e);
      path[e][0] = cursor; plen[e] = 1; owner[cursor] = e; active = e;
      return;
    }
    int c = owner[cursor];
    if (c >= 0) {
      int idx = indexIn(c, cursor);
      if (idx >= 0) { truncateTo(c, idx); active = c; }
    }
  }
  bool move(Dir d) {
    int x = cursor % N + dx(d), y = cursor / N + dy(d);
    if (x < 0 || y < 0 || x >= N || y >= N) return false;
    int t = y * N + x;
    if (active < 0) { cursor = t; return true; }
    int c = active, L = plen[c];
    if (L >= 2 && path[c][L - 2] == t) {   // step back
      owner[path[c][L - 1]] = -1;
      plen[c]--;
      cursor = t; return true;
    }
    int e = endpointOf(t);
    if (e >= 0 && e != c) return false;
    if (t == path[c][0]) return false;
    if (e == c) {                          // reached the other end
      path[c][plen[c]++] = t; complete[c] = true; active = -1; cursor = t;
      return true;
    }
    if (owner[t] == c) { truncateTo(c, indexIn(c, t)); cursor = t; return true; }
    if (owner[t] >= 0) { int o = owner[t]; truncateTo(o, indexIn(o, t) - 1); }
    path[c][plen[c]++] = t; owner[t] = c; cursor = t;
    return true;
  }
  bool solved() const {
    for (int c = 0; c < COLORS; c++) if (!complete[c]) return false;
    for (int i = 0; i < CELLS; i++) if (owner[i] < 0) return false;
    return true;
  }
};

// colour 0..4; cell index = y * 6 + x
static const int PIPES_LEVEL[Pipes::COLORS][2] = {{6, 16}, {0, 23}, {29, 33}, {32, 26}, {20, 30}};

}  // namespace pz
