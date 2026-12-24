// Game 2: Stack. Drop the sliding block on the tower; the overhang is cut off.
#pragma once
#include "common.h"

namespace ob {

struct Stack {
  static const int HIST = 64, BLOCK_H = 8;
  static constexpr float START_W = 80.f, PERFECT_PX = 3.f;
  float hx[HIST], hw[HIST];   // placed blocks (ring buffer, newest at index count-1 mod HIST)
  int count = 0;              // blocks placed (including the base)
  float x = 0, w = START_W, dir = 1, speed = 90;
  uint32_t score = 0;
  int perfectRun = 0;
  bool over = false, lastPerfect = false;
  float lostX = 0, lostW = 0; // last cut-off piece (for animation)

  int top() const { return (count - 1) % HIST; }
  float topX() const { return hx[top()]; }
  float topW() const { return hw[top()]; }

  void reset() {
    *this = Stack();
    hx[0] = (W - START_W) / 2; hw[0] = START_W; count = 1;
    w = START_W; x = 0; dir = 1; speed = 90;
  }
  void step(float dt) {
    if (over) return;
    if (dt > 0.05f) dt = 0.05f;
    x += dir * speed * dt;
    if (x + w > W) { x = W - w; dir = -1; }
    if (x < 0) { x = 0; dir = 1; }
  }
  // Drop the moving block. Returns true if it landed on the tower.
  bool drop() {
    if (over) return false;
    float px = topX(), pw = topW();
    float l = x > px ? x : px, r = (x + w) < (px + pw) ? (x + w) : (px + pw);
    float ov = r - l;
    if (ov <= 0) { over = true; lostX = x; lostW = w; return false; }
    lastPerfect = fabsf(x - px) <= PERFECT_PX;
    float nx, nw;
    if (lastPerfect) {
      nx = px; nw = w; perfectRun++;
      if (perfectRun >= 3 && nw < START_W) { nw += 2; if (nx > 0) nx -= 1; }  // reward a streak
      lostW = 0;
    } else {
      perfectRun = 0;
      nx = l; nw = ov;
      if (x < px) { lostX = x; lostW = px - x; } else { lostX = px + pw; lostW = (x + w) - (px + pw); }
    }
    int i = count % HIST;
    hx[i] = nx; hw[i] = nw; count++;
    score++;
    w = nw; x = dir > 0 ? 0 : W - w;
    speed = 90 + 5.f * score; if (speed > 230) speed = 230;
    return true;
  }
};

}  // namespace ob
