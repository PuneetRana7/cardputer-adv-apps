// Game 7: Lander. Hold for thrust; touch down gently on the moving pad.
#pragma once
#include "common.h"

namespace ob {

struct Lander {
  static const int SHIP = 10, GROUND = 124, X = 120;
  static constexpr float MAX_LAND_V = 32.f;
  float y = 28, vy = 0, fuel = 100, padX = 100, padDir = 1, t = 0;
  int level = 1, padW = 64;
  float padSpeed = 0, gravity = 34.f;
  uint32_t score = 0;
  enum State { FLYING, LANDED, CRASHED } state = FLYING;
  bool thrusting = false;
  uint32_t lastBonus = 0;

  static constexpr float THRUST = -85.f, BURN = 24.f;

  void setupLevel() {
    y = 28; vy = 0; fuel = 100; state = FLYING; thrusting = false;
    padW = 64 - (level - 1) * 8; if (padW < 28) padW = 28;
    padSpeed = level == 1 ? 0.f : 18.f + 8.f * (level - 2); if (padSpeed > 70.f) padSpeed = 70.f;
    gravity = 34.f + 3.f * (level - 1);
    padX = X - padW / 2.f; padDir = 1;
  }
  void reset() { *this = Lander(); setupLevel(); }
  void nextLevel() { level++; setupLevel(); }

  bool over() const { return state == CRASHED; }
  bool padUnder() const {
    float l = X - SHIP / 2.f, r = X + SHIP / 2.f;
    return r > padX && l < padX + padW;  // any overlap counts as touching, the whole ship must fit to land
  }
  bool fullyOnPad() const { return X - SHIP / 2.f >= padX && X + SHIP / 2.f <= padX + padW; }

  void step(float dt, bool hold) {
    if (state != FLYING) return;
    if (dt > 0.05f) dt = 0.05f;
    // pad
    padX += padDir * padSpeed * dt;
    if (padX < 8) { padX = 8; padDir = 1; }
    if (padX + padW > W - 8) { padX = W - 8 - padW; padDir = -1; }
    thrusting = hold && fuel > 0;
    float a = gravity + (thrusting ? THRUST : 0.f);
    if (thrusting) fuel -= BURN * dt; if (fuel < 0) fuel = 0;
    vy += a * dt;
    y += vy * dt;
    if (y < TOP) { y = TOP; if (vy < 0) vy = 0; }
    if (y + SHIP >= GROUND) {
      y = GROUND - SHIP;
      if (fabsf(vy) <= MAX_LAND_V && fullyOnPad()) {
        state = LANDED;
        lastBonus = 100 + (uint32_t)fuel + (uint32_t)(MAX_LAND_V - fabsf(vy)) * 2;
        score += lastBonus;
      } else state = CRASHED;
    }
  }
};

}  // namespace ob
