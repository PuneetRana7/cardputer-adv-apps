// Level 4: Sokoban (one small hand-made level). Verified solvable by a BFS solver in the native tests.
#pragma once
#include "common.h"

namespace pz {

static const char* const SOKO_LEVEL[] = {
  "  ####", "###  #", "#.@$ #", "#.$  #", "#  ###", "####  "};
static const int SOKO_ROWS = 6;

struct Sokoban {
  static const int MAXW = 8, MAXH = 8, MAXHIST = 400;
  int w = 0, h = 0, px = 0, py = 0, moves = 0, pushes = 0;
  uint8_t wall[MAXW * MAXH], goal[MAXW * MAXH], box[MAXW * MAXH];
  struct Step { int8_t dx, dy; bool pushed; };
  Step hist[MAXHIST];
  int nhist = 0;

  void load(const char* const* rows, int n) {
    memset(wall, 0, sizeof wall); memset(goal, 0, sizeof goal); memset(box, 0, sizeof box);
    h = n; w = 0; moves = pushes = nhist = 0;
    for (int y = 0; y < n; y++) {
      int l = (int)strlen(rows[y]);
      if (l > w) w = l;
      for (int x = 0; x < l; x++) {
        char c = rows[y][x]; int i = y * MAXW + x;
        if (c == '#') wall[i] = 1;
        if (c == '.' || c == '*' || c == '+') goal[i] = 1;
        if (c == '$' || c == '*') box[i] = 1;
        if (c == '@' || c == '+') { px = x; py = y; }
      }
    }
  }
  bool solved() const {
    for (int i = 0; i < MAXW * MAXH; i++) if (box[i] && !goal[i]) return false;
    return true;
  }
  bool move(Dir d) {
    int ddx = dx(d), ddy = dy(d), nx = px + ddx, ny = py + ddy;
    if (nx < 0 || ny < 0 || nx >= MAXW || ny >= MAXH) return false;
    int ni = ny * MAXW + nx;
    if (wall[ni]) return false;
    bool pushed = false;
    if (box[ni]) {
      int bx = nx + ddx, by = ny + ddy;
      if (bx < 0 || by < 0 || bx >= MAXW || by >= MAXH) return false;
      int bi = by * MAXW + bx;
      if (wall[bi] || box[bi]) return false;
      box[ni] = 0; box[bi] = 1; pushed = true; pushes++;
    }
    px = nx; py = ny; moves++;
    if (nhist < MAXHIST) hist[nhist++] = Step{(int8_t)ddx, (int8_t)ddy, pushed};
    return true;
  }
  bool undo() {
    if (!nhist) return false;
    Step s = hist[--nhist];
    if (s.pushed) {
      int bi = (py + s.dy) * MAXW + (px + s.dx), oi = py * MAXW + px;
      box[bi] = 0; box[oi] = 1; pushes--;
    }
    px -= s.dx; py -= s.dy; moves--;
    return true;
  }
};

}  // namespace pz
