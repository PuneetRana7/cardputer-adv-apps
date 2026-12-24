// CARVE logic (no Arduino): beat grid, steering, judging, scoring, ADPCM track decoder. Host-tested.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include "chart.h"

namespace carve {

// ---- gameplay constants (the numbers of the web CARVE)
constexpr float RANGE = 0.85f;       // rider lateral limit, track units (track = -1..1)
constexpr float STEER = 2.4f;        // key held: target moves this many units per second
constexpr float BOARD_HALF = 0.13f;  // board half width
constexpr float GOOD_EXTRA = 0.05f;  // board overlapping the gate edge = good
constexpr float LATE = 0.12f;        // seconds after the beat to still slide in for a good
constexpr float LANES[5] = {-0.65f, -0.33f, 0.0f, 0.33f, 0.65f};

enum Judge : uint8_t { J_NONE = 0, J_PERFECT, J_GOOD, J_MISS };

inline int64_t markUs(int i) { return GRID_OFFSET_US + (int64_t)MARKS[i].half * HALF_US; }
inline float markU(int i) { return LANES[MARKS[i].lane]; }
inline float markW(int i) { return (MARKS[i].flags & 1) ? 0.38f : 0.46f; }

// distance from the gate centre at the exact beat -> verdict (the window)
inline Judge windowAt(float d, float w) {
  if (d <= w * 0.5f) return J_PERFECT;
  if (d <= w * 0.5f + BOARD_HALF + GOOD_EXTRA) return J_GOOD;
  return J_NONE;   // not decided yet: the rider may still slide in until LATE
}

inline int percentOf(int hits, int total) { return total > 0 ? (hits * 100 + total / 2) / total : 0; }
inline int pointsFor(Judge j, int comboBefore) {
  int base = j == J_PERFECT ? 100 : j == J_GOOD ? 50 : 0;
  int m = comboBefore > 30 ? 30 : comboBefore;
  return base * (10 + m) / 10;   // x1.0 .. x4.0
}

// ---- IMA ADPCM (4 bit, low nibble first), the decoder of track.h
struct AdpcmState { int pred = 0, idx = 0; };
inline int16_t adpcmStep(AdpcmState& s, uint8_t code) {
  static const int16_t STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
  static const int8_t IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  int step = STEP[s.idx];
  int d = step >> 3;
  if (code & 4) d += step;
  if (code & 2) d += step >> 1;
  if (code & 1) d += step >> 2;
  s.pred += (code & 8) ? -d : d;
  if (s.pred > 32767) s.pred = 32767;
  if (s.pred < -32768) s.pred = -32768;
  s.idx += IDX[code & 7];
  if (s.idx < 0) s.idx = 0;
  if (s.idx > 88) s.idx = 88;
  return (int16_t)s.pred;
}

struct TrackReader {
  const uint8_t* data = nullptr; uint32_t total = 0, pos = 0; AdpcmState st;
  void begin(const uint8_t* d, uint32_t samples) { data = d; total = samples; pos = 0; st = AdpcmState(); }
  bool done() const { return pos >= total; }
  // n samples to out; past the end it writes silence
  void read(int16_t* out, int n) {
    for (int i = 0; i < n; i++) {
      if (pos >= total) { out[i] = 0; continue; }
      uint8_t b = data[pos >> 1];
      out[i] = adpcmStep(st, (pos & 1) ? (b >> 4) : (b & 15));
      pos++;
    }
  }
};

// ---- the run
struct Game {
  int64_t tUs = 0;                 // song time
  float ru = 0, target = 0, vel = 0, lean = 0;   // rider position and motion
  int next = 0;                    // next mark to judge
  uint8_t res[NMARKS];             // verdict per mark
  int64_t resUs[NMARKS];           // when it was decided
  int combo = 0, maxCombo = 0, perfect = 0, good = 0, miss = 0;
  uint32_t score = 0;
  uint8_t lastJudge = 0; int64_t lastJudgeUs = -1000000000LL;   // for the flash

  Game() { reset(); }
  void reset() {
    tUs = 0; ru = target = vel = lean = 0; next = 0; combo = maxCombo = perfect = good = miss = 0; score = 0;
    lastJudge = 0; lastJudgeUs = -1000000000LL;
    for (int i = 0; i < NMARKS; i++) { res[i] = J_NONE; resUs[i] = 0; }
  }
  int judged() const { return perfect + good + miss; }
  int hits() const { return perfect + good; }
  int hitPercent() const { return percentOf(perfect, NMARKS); }   // the share of exact hits, like the web version
  bool finished() const { return tUs >= TRACK_US; }

  void decide(int i, Judge j) {
    res[i] = j; resUs[i] = tUs; lastJudge = j; lastJudgeUs = tUs;
    if (j == J_PERFECT || j == J_GOOD) {
      score += (uint32_t)pointsFor(j, combo);
      combo++; if (j == J_PERFECT) perfect++; else good++;
    } else { miss++; combo = 0; }
    if (combo > maxCombo) maxCombo = combo;
  }

  // nowUs: song time now; dt: seconds since the previous call; steer -1, 0, +1
  void update(int64_t nowUs, float dt, int steer) {
    int64_t prevUs = tUs; float prevRu = ru;
    tUs = nowUs;
    if (steer) { target += steer * STEER * dt; if (target > RANGE) target = RANGE; if (target < -RANGE) target = -RANGE; }
    ru += (target - ru) * (1.0f - expf(-dt * 16.0f));
    float v = dt > 0 ? (ru - prevRu) / dt : 0;
    float k = dt * 20.0f; if (k > 1) k = 1;
    vel += (v - vel) * k;
    float want = vel * 0.35f; if (want > 0.42f) want = 0.42f; if (want < -0.42f) want = -0.42f;
    float k2 = dt * 10.0f; if (k2 > 1) k2 = 1;
    lean += (want - lean) * k2;
    while (next < NMARKS) {
      int64_t mt = markUs(next);
      if (tUs < mt) break;
      if (res[next] == J_NONE) {
        float f = (tUs - prevUs) > 0 ? (float)(mt - prevUs) / (float)(tUs - prevUs) : 1.0f;   // the rider's place at the exact beat
        if (f < 0) f = 0; if (f > 1) f = 1;
        float at = prevRu + (ru - prevRu) * f;
        Judge j = windowAt(fabsf(at - markU(next)), markW(next));
        if (j != J_NONE) decide(next, j);
      }
      if (res[next] == J_NONE) {
        if (fabsf(ru - markU(next)) <= markW(next) * 0.5f) decide(next, J_GOOD);          // slid in just after the beat
        else if ((tUs - mt) > (int64_t)(LATE * 1e6f)) decide(next, J_MISS);
        else break;
      }
      next++;
    }
    if (finished()) while (next < NMARKS) { if (res[next] == J_NONE) decide(next, J_MISS); next++; }
  }
};

inline void fmtTime(char* out, size_t n, int64_t us) {
  int s = us < 0 ? 0 : (int)(us / 1000000);
  snprintf(out, n, "%d:%02d", s / 60, s % 60);
}

// saved data (NVS namespace "carve")
struct Saved { uint8_t pct; uint32_t score; uint8_t lang; int16_t syncMs; };
inline bool savedOk(const Saved& s) { return s.pct <= 100 && s.lang <= 1 && s.syncMs >= -300 && s.syncMs <= 300; }
// a run beats the record by percent, ties by score
inline bool isRecord(const Saved& best, int pct, uint32_t score) { return pct > best.pct || (pct == best.pct && score > best.score); }

}  // namespace carve
