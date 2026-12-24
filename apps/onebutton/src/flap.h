// Game 1: Flap. Tap to flap, pass between the pipes.
#pragma once
#include "common.h"

namespace ob {

struct Flap {
  static const int MAXP = 5;
  static constexpr float GRAV = 900.f, FLAP = -230.f, MAXFALL = 380.f;
  static const int BX = 50, BW = 10, BH = 8, GAP = 54, PW = 22, SPACING = 112;
  struct Pipe { bool on = false, passed = false; float x = 0; int gapY = 0; };
  float y = 70, vy = 0, speed = 80, nextSpawn = 0;
  Pipe p[MAXP];
  uint32_t score = 0;
  bool over = false;
  Rng rng;
  int lastGap = 75;

  void reset(uint32_t seed) { *this = Flap(); rng.seed(seed); nextSpawn = 140; }

  void spawn() {
    for (auto& q : p) {
      if (q.on) continue;
      int lo = TOP + GAP / 2 + 8, hi = H - GAP / 2 - 8;
      int g = lastGap + (int)rng.range(-38, 38);
      if (g < lo) g = lo; if (g > hi) g = hi;
      q.on = true; q.passed = false; q.x = W + 2; q.gapY = g; lastGap = g;
      return;
    }
  }
  bool hit() const {
    if (y + BH >= H) return true;
    for (auto& q : p) {
      if (!q.on) continue;
      if (BX + BW - 1 > q.x && BX + 1 < q.x + PW) {
        if (y + 1 < q.gapY - GAP / 2 || y + BH - 1 > q.gapY + GAP / 2) return true;
      }
    }
    return false;
  }
  void step(float dt, bool flap) {
    if (over) return;
    if (dt > 0.05f) dt = 0.05f;
    if (flap) vy = FLAP;
    vy += GRAV * dt; if (vy > MAXFALL) vy = MAXFALL;
    y += vy * dt;
    if (y < TOP) { y = TOP; if (vy < 0) vy = 0; }
    float mv = speed * dt;
    nextSpawn -= mv;
    if (nextSpawn <= 0) { spawn(); nextSpawn = SPACING; }
    for (auto& q : p) {
      if (!q.on) continue;
      q.x -= mv;
      if (!q.passed && q.x + PW < BX) { q.passed = true; score++; if (speed < 125) speed += 2.5f; }
      if (q.x + PW < 0) q.on = false;
    }
    if (hit()) over = true;
  }
};

}  // namespace ob
