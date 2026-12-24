// Game 4: Timing. Stop the sweeping needle inside the zone; the zone shrinks and the needle speeds up.
#pragma once
#include "common.h"

namespace ob {

struct Timing {
  static constexpr float START_W = 0.30f, MIN_W = 0.035f;
  float phase = 0;         // 0..1, needle moves 0 -> 1 -> 0
  float speed = 0.55f;     // phases per second
  float centre = 0.5f, width = START_W;
  int lives = 3;
  uint32_t score = 0;
  bool over = false, lastHit = false, lastPerfect = false;
  Rng rng;

  float pos() const { return phase < 0.5f ? phase * 2.f : (1.f - phase) * 2.f; }

  void newZone() {
    float lo = width / 2 + 0.04f, hi = 1.f - width / 2 - 0.04f;
    centre = rng.range(lo, hi);
  }
  void reset(uint32_t seed) { *this = Timing(); rng.seed(seed); newZone(); }

  void step(float dt) {
    if (over) return;
    if (dt > 0.05f) dt = 0.05f;
    phase += speed * dt;
    while (phase >= 1.f) phase -= 1.f;
  }
  // Stop the needle. Returns true on a hit.
  bool stop() {
    if (over) return false;
    float d = fabsf(pos() - centre);
    lastHit = d <= width / 2;
    lastPerfect = lastHit && d <= width / 8;
    if (lastHit) {
      score += lastPerfect ? 3 : 1;
      width *= 0.9f; if (width < MIN_W) width = MIN_W;
      speed += 0.04f; if (speed > 1.6f) speed = 1.6f;
      newZone();
    } else if (--lives <= 0) over = true;
    return lastHit;
  }
};

}  // namespace ob
