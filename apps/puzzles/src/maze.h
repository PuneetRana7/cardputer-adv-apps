// Level 7: tilt maze. The maze is carved with a depth-first search, so the goal is always reachable.
// The ball is steered by the accelerometer (keys act as a fallback tilt).
#pragma once
#include "common.h"

namespace pz {

struct Maze {
  static const int CW = 14, CH = 6;          // cells
  static const int BW = CW * 2 + 1, BH = CH * 2 + 1;  // wall-block grid
  static const int BLOCK = 8;                // px per block
  static const int BALL = 6;                 // ball box size in px
  uint8_t wall[BW * BH];
  float x = 0, y = 0, vx = 0, vy = 0;        // top-left of the ball box, px
  int goalX = BW - 2, goalY = BH - 2;        // goal block

  bool isWall(int bx, int by) const { return bx < 0 || by < 0 || bx >= BW || by >= BH || wall[by * BW + bx]; }

  void generate(Rng& r) {
    memset(wall, 1, sizeof wall);
    int stack[CW * CH], sp = 0;
    bool seen[CW * CH] = {false};
    int cur = 0; seen[0] = true; wall[1 * BW + 1] = 0; stack[sp++] = 0;
    while (sp) {
      cur = stack[sp - 1];
      int cx = cur % CW, cy = cur / CW, opts[4], n = 0;
      if (cx > 0 && !seen[cur - 1]) opts[n++] = LEFT;
      if (cx < CW - 1 && !seen[cur + 1]) opts[n++] = RIGHT;
      if (cy > 0 && !seen[cur - CW]) opts[n++] = UP;
      if (cy < CH - 1 && !seen[cur + CW]) opts[n++] = DOWN;
      if (!n) { sp--; continue; }
      Dir d = (Dir)opts[r.below(n)];
      int nx = cx + dx(d), ny = cy + dy(d);
      wall[(cy * 2 + 1 + dy(d)) * BW + cx * 2 + 1 + dx(d)] = 0;
      wall[(ny * 2 + 1) * BW + nx * 2 + 1] = 0;
      seen[ny * CW + nx] = true;
      stack[sp++] = ny * CW + nx;
    }
    // ball starts centred in the first cell
    x = BLOCK + (BLOCK - BALL) / 2.f; y = x; vx = vy = 0;
  }

  bool hits(float px, float py) const {
    int x0 = (int)(px / BLOCK), x1 = (int)((px + BALL - 0.01f) / BLOCK);
    int y0 = (int)(py / BLOCK), y1 = (int)((py + BALL - 0.01f) / BLOCK);
    if (px < 0 || py < 0) return true;
    return isWall(x0, y0) || isWall(x1, y0) || isWall(x0, y1) || isWall(x1, y1);
  }

  // ax, ay: tilt in g (-1..1). dt in seconds.
  void step(float ax, float ay, float dt) {
    if (dt > 0.05f) dt = 0.05f;
    const float G = 420.f;  // px/s^2 per g
    vx += ax * G * dt; vy += ay * G * dt;
    float damp = 1.f - 1.8f * dt; vx *= damp; vy *= damp;
    float nx = x + vx * dt;
    if (hits(nx, y)) { vx = -vx * 0.2f; } else x = nx;
    float ny = y + vy * dt;
    if (hits(x, ny)) { vy = -vy * 0.2f; } else y = ny;
  }
  bool reachedGoal() const {
    int cx = (int)((x + BALL / 2.f) / BLOCK), cy = (int)((y + BALL / 2.f) / BLOCK);
    return cx == goalX && cy == goalY;
  }
  // Is the goal connected to the start through open blocks? (used by tests)
  bool connected() const {
    uint8_t seen[BW * BH] = {0}; int q[BW * BH], h = 0, t = 0;
    q[t++] = 1 * BW + 1; seen[1 * BW + 1] = 1;
    while (h < t) {
      int c = q[h++], cx = c % BW, cy = c / BW;
      static const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
      for (int k = 0; k < 4; k++) {
        int nx = cx + ox[k], ny = cy + oy[k];
        if (isWall(nx, ny) || seen[ny * BW + nx]) continue;
        seen[ny * BW + nx] = 1; q[t++] = ny * BW + nx;
      }
    }
    return seen[goalY * BW + goalX];
  }
};

}  // namespace pz
