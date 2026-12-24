// Game 3: Helicopter. Hold to climb, release to sink; stay inside the cave.
#pragma once
#include "common.h"

namespace ob {

struct Copter {
  static const int COLS = 64, CW = 4, HX = 44, HW = 12, HH = 6;
  static constexpr float UP = -620.f, DOWN = 420.f, VMAX = 190.f, SPEED = 90.f;
  int top[COLS], bot[COLS];  // wall edges per column: free space is (top, bot)
  float y = 70, vy = 0, acc = 0, dist = 0;
  int centre = 75;
  uint32_t score = 0;
  bool over = false;
  Rng rng;

  int gapAt(float d) const {  // gap size shrinks with distance
    float g = 74.f - d * 0.018f;
    return (int)(g < 44.f ? 44.f : g);
  }
  void genColumn(int i) {
    int gap = gapAt(dist);
    centre += (int)rng.range(-4, 4.99f);
    int lo = TOP + gap / 2 + 3, hi = H - gap / 2 - 3;
    if (centre < lo) centre = lo; if (centre > hi) centre = hi;
    top[i] = centre - gap / 2; bot[i] = centre + gap / 2;
  }
  void reset(uint32_t seed) {
    *this = Copter(); rng.seed(seed);
    for (int i = 0; i < COLS; i++) { top[i] = TOP + 6; bot[i] = H - 6; }
    // a calm start: wide, flat tunnel
    for (int i = 20; i < COLS; i++) genColumn(i);
    y = 70;
  }
  bool hit() const {
    int c0 = (int)(HX / CW), c1 = (int)((HX + HW - 1) / CW);
    for (int c = c0; c <= c1; c++) if (y < top[c] || y + HH > bot[c]) return true;
    return false;
  }
  void step(float dt, bool hold) {
    if (over) return;
    if (dt > 0.05f) dt = 0.05f;
    vy += (hold ? UP : DOWN) * dt;
    vy = clampf(vy, -VMAX, VMAX);
    y += vy * dt;
    float mv = SPEED * dt;
    acc += mv; dist += mv;
    while (acc >= CW) {
      acc -= CW;
      memmove(top, top + 1, (COLS - 1) * sizeof(int)); memmove(bot, bot + 1, (COLS - 1) * sizeof(int));
      genColumn(COLS - 1);
    }
    score = (uint32_t)(dist / 10.f);
    if (hit()) over = true;
  }
};

}  // namespace ob
