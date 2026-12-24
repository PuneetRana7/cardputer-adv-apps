// Game 6: Rhythm. Tap on the beat; every tap plays the next note of a melody.
#pragma once
#include "common.h"

namespace ob {

struct Rhythm {
  static const int MAXN = 32;
  static constexpr float PERFECT = 0.065f, GOOD = 0.130f, MISS = 0.170f;  // seconds
  static constexpr float TRAVEL = 1.4f, LEAD_IN = 2.0f;                    // fall time, start delay
  float time[MAXN]; int freq[MAXN]; uint8_t state[MAXN];  // 0 pending, 1 good, 2 perfect, 3 missed
  int n = 0;
  float now = 0;
  uint32_t score = 0; int combo = 0, bestCombo = 0, perfects = 0, goods = 0, misses = 0;
  int lastGrade = 0;      // 0 none, 1 good, 2 perfect, 3 miss
  int lastFreq = 0;
  bool over = false;

  void reset() {
    *this = Rhythm();
    // "Ode to Joy" (public domain): pitches in Hz and lengths in beats
    static const int f[] = {330, 330, 349, 392, 392, 349, 330, 294, 262, 262, 294, 330, 330, 294, 294,
                            330, 330, 349, 392, 392, 349, 330, 294, 262, 262, 294, 330, 294, 262, 262};
    static const float b[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.5f, .5f, 2,
                              1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.5f, .5f, 2};
    const float beat = 0.5f;
    float t = LEAD_IN;
    n = 30;
    for (int i = 0; i < n; i++) { time[i] = t; freq[i] = f[i]; state[i] = 0; t += b[i] * beat; }
  }
  void step(float dt) {
    if (over) return;
    if (dt > 0.05f) dt = 0.05f;
    now += dt;
    finishIfDone();
    for (int i = 0; i < n; i++)
      if (state[i] == 0 && now > time[i] + MISS) { state[i] = 3; misses++; combo = 0; lastGrade = 3; }
    finishIfDone();
  }
  void finishIfDone() {
    for (int i = 0; i < n; i++) if (state[i] == 0) return;
    over = true;
  }
  // Player taps. Returns the grade (1 good, 2 perfect, 0 no note in range).
  int tap() {
    if (over) return 0;
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < n; i++) {
      if (state[i] != 0) continue;
      float d = fabsf(now - time[i]);
      if (d < bd) { bd = d; best = i; }
      if (time[i] > now + MISS) break;
    }
    if (best < 0 || bd > MISS) { combo = 0; lastGrade = 0; return 0; }
    if (bd <= PERFECT) { state[best] = 2; perfects++; score += 100; lastGrade = 2; }
    else if (bd <= GOOD) { state[best] = 1; goods++; score += 50; lastGrade = 1; }
    else { state[best] = 3; misses++; combo = 0; lastGrade = 3; finishIfDone(); return 0; }  // too sloppy
    combo++; if (combo > bestCombo) bestCombo = combo;
    score += (uint32_t)(combo > 10 ? 10 : combo) * 5;
    lastFreq = freq[best];
    finishIfDone();
    return lastGrade;
  }
};

}  // namespace ob
