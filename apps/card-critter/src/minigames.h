// The four mini-games. Pure logic: step(dt, input) and perf() = 0..100. Difficulty grows with the pet level.
#pragma once
#include <stdint.h>
#include <math.h>
#include "economy.h"

namespace tg {

constexpr int W = 240, H = 135, TOP = 14, BOT = 121;

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed = 1) : s(seed ? seed : 0x9e3779b9u) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  int range(int n) { return (int)(next() % (uint32_t)n); }
  float f() { return (next() & 0xFFFFFF) / 16777216.f; }
};

// One frame of input. tilt is -1..1 (IMU), left/right are held keys, the rest are one-frame edges.
struct In {
  float tilt = 0;
  bool left = false, right = false;
  bool act = false;   // BtnA / space / enter / stroke keys
  int pick = 0;       // 1..3
};

// 1. CATCH: apples fall, rocks too. Tilt or keys move the basket.
struct Catch {
  static constexpr float DUR = 30, SPAWN_END = 26.5f, BASKET_Y = BOT - 14;
  struct Drop { bool on = false, good = true; float x = 0, y = 0; };
  Drop d[12];
  Rng rng;
  float t = 0, x = 120, spawnT = 0.6f, fall = 60, every = 0.8f, rockP = 0.2f;
  int bw = 30, caught = 0, rocks = 0, missed = 0, level = 1;
  uint8_t ev = 0;   // last event for sound: 1 caught, 2 rock, 3 missed
  bool over = false;
  void reset(uint32_t seed, int lvl, int basketLvl) {
    *this = Catch(); rng = Rng(seed); level = lvl;
    bw = 30 + 8 * basketLvl;
    fall = 56.f + 3.f * (lvl > 25 ? 25 : lvl);
    every = 0.85f - 0.012f * (lvl > 25 ? 25 : lvl);
    rockP = 0.15f + 0.01f * (lvl > 20 ? 20 : lvl);
  }
  void step(float dt, const In& in) {
    if (over) return;
    ev = 0; t += dt;
    float dir = in.tilt + (in.right ? 1.f : 0.f) - (in.left ? 1.f : 0.f);
    if (dir > 1) dir = 1; if (dir < -1) dir = -1;
    x += dir * 210.f * dt;
    if (x < bw / 2) x = bw / 2; if (x > W - bw / 2) x = W - bw / 2;
    spawnT -= dt;
    if (spawnT <= 0 && t < SPAWN_END) {
      spawnT += every * (0.8f + 0.4f * rng.f());
      for (auto& q : d) if (!q.on) { q.on = true; q.good = rng.f() > rockP; q.x = 10 + rng.f() * (W - 20); q.y = TOP + 4; break; }
    }
    for (auto& q : d) {
      if (!q.on) continue;
      q.y += fall * dt;
      if (q.y + 8 >= BASKET_Y && q.y < BASKET_Y + 6) {
        if (fabsf(q.x - x) <= bw / 2 + 2) {
          q.on = false;
          if (q.good) { caught++; ev = 1; } else { rocks++; ev = 2; }
          continue;
        }
      }
      if (q.y > BOT - 6) { q.on = false; if (q.good) { missed++; ev = 3; } }
    }
    if (t >= DUR) over = true;
  }
  int perf() const {
    int tot = caught + missed; if (tot < 1) return 0;
    float p = 100.f * (caught - 0.5f * rocks) / tot;
    return p < 0 ? 0 : p > 100 ? 100 : (int)lroundf(p);
  }
};

// 2. BEAT: notes slide to the line, press when they touch it.
struct Beat {
  static constexpr int N = 26;
  static constexpr float SPEED = 110, HITX = 44, WIN_GOOD = 0.18f, WIN_PERFECT = 0.07f;
  float tm[N]; uint8_t res[N];   // 0 pending, 1 miss, 2 good, 3 perfect
  float t = 0;
  int combo = 0, lastGrade = 0, perfects = 0, goods = 0;
  float lastAt = -9;
  bool over = false;
  void reset(uint32_t seed, int lvl) {
    Rng r(seed);
    float base = 0.9f - 0.015f * (lvl > 20 ? 20 : lvl), at = 2.0f;
    for (int i = 0; i < N; i++) { tm[i] = at; res[i] = 0; at += base * (0.7f + 0.6f * r.f()); }
    t = 0; combo = lastGrade = perfects = goods = 0; lastAt = -9; over = false;
  }
  float noteX(int i) const { return HITX + (tm[i] - t) * SPEED; }
  void step(float dt) {
    if (over) return;
    t += dt;
    for (int i = 0; i < N; i++) if (!res[i] && t > tm[i] + WIN_GOOD) { res[i] = 1; combo = 0; lastGrade = 1; lastAt = t; }
    if (t > tm[N - 1] + 0.7f) over = true;
  }
  int tap() {   // returns grade 0 stray, 2 good, 3 perfect
    if (over) return 0;
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < N; i++) if (!res[i]) { float d = fabsf(tm[i] - t); if (d < bd) { bd = d; best = i; } }
    lastAt = t;
    if (best < 0 || bd > WIN_GOOD) { combo = 0; lastGrade = 0; return 0; }
    res[best] = bd <= WIN_PERFECT ? 3 : 2;
    if (res[best] == 3) perfects++; else goods++;
    combo++; lastGrade = res[best];
    return res[best];
  }
  int perf() const { float p = 100.f * (perfects + 0.6f * goods) / N; return p > 100 ? 100 : (int)lroundf(p); }
};

// 3. GUESS: a treat under one of three cups, the cups shuffle, point at the right one.
struct Guess {
  enum Ph : uint8_t { SHOW, SHUFFLE, PICK, RESULT, DONE };
  static constexpr int ROUNDS = 5;
  static constexpr float PICK_TIME = 5.f;
  Rng rng;
  Ph ph = SHOW;
  int cupAt[3] = {0, 1, 2};   // slot -> cup
  int treat = 0;              // cup id
  int round = 0, swapsLeft = 0, swapA = 0, swapB = 1, picked = -1, correct = 0, level = 1;
  float t = 0, swapT = 0, swapDur = 0.4f;
  bool lastOk = false;
  void reset(uint32_t seed, int lvl) {
    *this = Guess(); rng = Rng(seed); level = lvl;
    swapDur = 0.42f - 0.012f * (lvl > 20 ? 20 : lvl); if (swapDur < 0.16f) swapDur = 0.16f;
    startRound();
  }
  void startRound() {
    ph = SHOW; t = 0; picked = -1;
    treat = rng.range(3);
    swapsLeft = 3 + (level > 10 ? 5 : level / 2);
    swapT = 0;
  }
  int treatSlot() const { for (int s = 0; s < 3; s++) if (cupAt[s] == treat) return s; return 0; }
  bool lifted(int slot) const { return (ph == SHOW && cupAt[slot] == treat) || (ph == RESULT); }
  float slotX(int slot) const { return 60.f + 60.f * slot; }
  // draw position of a slot's cup, interpolating during a swap
  float cupX(int slot) const {
    if (ph == SHUFFLE) {
      float p = swapT / swapDur; if (p > 1) p = 1;
      if (slot == swapA) return slotX(swapA) + (slotX(swapB) - slotX(swapA)) * p;
      if (slot == swapB) return slotX(swapB) + (slotX(swapA) - slotX(swapB)) * p;
    }
    return slotX(slot);
  }
  void nextSwap() {
    swapA = rng.range(3); do swapB = rng.range(3); while (swapB == swapA);
    swapT = 0;
  }
  void step(float dt, const In& in) {
    if (ph == DONE) return;
    t += dt;
    if (ph == SHOW && t >= 1.0f) { ph = SHUFFLE; nextSwap(); }
    else if (ph == SHUFFLE) {
      swapT += dt;
      if (swapT >= swapDur) {
        int c = cupAt[swapA]; cupAt[swapA] = cupAt[swapB]; cupAt[swapB] = c;
        if (--swapsLeft <= 0) { ph = PICK; t = 0; } else nextSwap();
      }
    } else if (ph == PICK) {
      int p = in.pick ? in.pick - 1 : -1;
      if (p < 0 && t >= PICK_TIME) p = -2;
      if (p != -1) {
        picked = p; lastOk = p >= 0 && p == treatSlot();
        if (lastOk) correct++;
        ph = RESULT; t = 0;
      }
    } else if (ph == RESULT && t >= 1.1f) {
      if (++round >= ROUNDS) ph = DONE; else startRound();
    }
  }
  bool over() const { return ph == DONE; }
  int perf() const { return 100 * correct / ROUNDS; }
};

// 4. STROKE: keep tapping to hold the heart meter above half; do not touch while it is ticklish.
struct Stroke {
  static constexpr float DUR = 25, GRACE = 0.3f;
  Rng rng;
  float t = 0, meter = 30, hot = 0, tickleT = 0, nextTickle = 5, flash = 0;
  bool tickle = false, over = false;
  int strokes = 0, bad = 0;
  void reset(uint32_t seed, int lvl) {
    *this = Stroke(); rng = Rng(seed);
    nextTickle = 4.f + 2.f * rng.f();
    (void)lvl;
  }
  void step(float dt, const In& in) {
    if (over) return;
    t += dt; if (flash > 0) flash -= dt;
    if (!tickle && t >= nextTickle && t < DUR - 3) { tickle = true; tickleT = 0; }
    if (tickle) { tickleT += dt; if (tickleT >= 1.3f) { tickle = false; nextTickle = t + 3.5f + 2.5f * rng.f(); } }
    meter -= (tickle ? 8.f : 16.f) * dt;
    if (in.act) {
      if (tickle && tickleT > GRACE) { meter -= 15; bad++; flash = 0.4f; }
      else { meter += 7; strokes++; }
    }
    if (meter < 0) meter = 0; if (meter > 100) meter = 100;
    if (meter >= 50) hot += dt;
    if (t >= DUR) over = true;
  }
  int perf() const { float p = 100.f * hot / (DUR * 0.85f); return p > 100 ? 100 : (int)lroundf(p); }
};

}  // namespace tg
