// Game 8: Duel. React to the signal faster than the opponent; jumping the gun loses.
#pragma once
#include "common.h"

namespace ob {

struct Duel {
  enum Phase { WAIT, GO, RESULT };
  Phase phase = WAIT;
  float t = 0, delay = 2.f, botMs = 300;
  uint32_t reactMs = 0, wins = 0, bestThisRun = 0;
  bool foul = false, won = false, over = false;
  Rng rng;

  void newRound() {
    phase = WAIT; t = 0; foul = false; won = false;
    delay = rng.range(1.3f, 4.5f);
    float base = 300.f - 14.f * wins; if (base < 170.f) base = 170.f;
    botMs = base + rng.range(-25.f, 25.f);
  }
  void reset(uint32_t seed) { *this = Duel(); rng.seed(seed); newRound(); }

  uint32_t score() const { return wins; }
  // Advance time; t counts seconds since the phase began.
  void step(float dt) {
    if (over) return;
    if (dt > 0.1f) dt = 0.1f;
    t += dt;
    if (phase == WAIT && t >= delay) { phase = GO; t = 0; }
    else if (phase == GO && t * 1000.f >= botMs + 1.f) {  // the bot shot first
      reactMs = 0; won = false; phase = RESULT; over = true; t = 0;
    }
  }
  // Button pressed. Returns the reaction time in ms when a valid shot was made, otherwise 0.
  uint32_t press() {
    if (over) return 0;
    if (phase == WAIT) { foul = true; won = false; phase = RESULT; over = true; t = 0; return 0; }
    if (phase == GO) {
      reactMs = (uint32_t)(t * 1000.f + 0.5f);
      if (reactMs < 1) reactMs = 1;
      if ((float)reactMs < botMs) { won = true; wins++; if (!bestThisRun || reactMs < bestThisRun) bestThisRun = reactMs; phase = RESULT; }
      else { won = false; phase = RESULT; over = true; }
      t = 0;
      return reactMs;
    }
    return 0;
  }
  void next() { if (!over && phase == RESULT) newRound(); }
};

}  // namespace ob
