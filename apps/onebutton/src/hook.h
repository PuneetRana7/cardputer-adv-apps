// Game 5: Fishing. Hold to charge the throw, release to cast; land the hook on the fish.
#pragma once
#include "common.h"

namespace ob {

struct Hook {
  static const int CASTS = 8;
  static constexpr float TOL = 0.06f;  // distance (0..1) within which the fish bites
  enum Phase { AIM, CHARGE, FLY, RESULT, DONE };
  Phase phase = AIM;
  float power = 0, powerDir = 1, fish = 0.6f, hookPos = 0, t = 0, err = 0;
  int cast = 0;
  uint32_t score = 0, lastPts = 0;
  bool lastCatch = false;
  Rng rng;

  bool over() const { return phase == DONE; }
  static float distOf(float power) { return 0.1f + 0.85f * power; }  // power 0..1 -> distance 0.1..0.95

  void newFish() { fish = rng.range(0.25f, 0.92f); }
  void reset(uint32_t seed) { *this = Hook(); rng.seed(seed); newFish(); }

  // held: button level this frame
  void step(float dt, bool held) {
    if (dt > 0.05f) dt = 0.05f;
    switch (phase) {
      case AIM: if (held) { phase = CHARGE; power = 0; powerDir = 1; } break;
      case CHARGE:
        power += powerDir * 0.9f * dt;
        if (power >= 1.f) { power = 1.f; powerDir = -1; }
        if (power <= 0.f) { power = 0.f; powerDir = 1; }
        if (!held) { phase = FLY; t = 0; hookPos = distOf(power); }
        break;
      case FLY:
        t += dt;
        if (t >= 0.5f) { resolve(); phase = RESULT; t = 0; }
        break;
      case RESULT:
        t += dt;
        if (t >= 1.0f) {
          cast++;
          if (cast >= CASTS) phase = DONE; else { newFish(); phase = AIM; power = 0; }
        }
        break;
      case DONE: break;
    }
  }
  void resolve() {
    err = fabsf(hookPos - fish);
    lastCatch = err <= TOL;
    lastPts = lastCatch ? (uint32_t)(100.f - err / TOL * 50.f) : 0;
    score += lastPts;
  }
};

}  // namespace ob
