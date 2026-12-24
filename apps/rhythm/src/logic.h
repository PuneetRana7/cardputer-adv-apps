// rhythm logic (no hardware): chart generation from the track data, timing windows, score, combo, health, rank,
// and the saved layout. Times are in seconds on the AUDIO clock (samples rendered / sample rate), never frame counts.
// Everything here is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "data.h"

namespace rh {

constexpr double PERFECT_W = 0.045;   // |error| <= 45 ms
constexpr double GREAT_W = 0.100;     // |error| <= 100 ms
constexpr double MISS_W = 0.150;      // a press this close to a note but outside GREAT is a miss; the note expires after it
constexpr int LANES = 4;
constexpr int MAXN = 640;
constexpr int HEALTH_MAX = 100, HEALTH_START = 70;
enum Judge : int8_t { J_NONE = -1, J_PERFECT = 0, J_GREAT = 1, J_MISS = 2 };
enum Rank : uint8_t { R_D, R_C, R_B, R_A, R_S };

inline double stepSec(const Song& s) { return 15.0 / (double)s.bpm; }             // one sixteenth
inline double stepTime(const Song& s, int step) { return (COUNTIN + step) * stepSec(s); }   // song step -> seconds
inline int songSteps(const Song& s) { return songBars(s) * STEPS; }

struct Note {
  double t = 0;          // seconds on the audio clock when it must be hit
  uint16_t step = 0;     // song step it comes from
  uint8_t lane = 0;
  int8_t state = -1;     // -1 pending, else the Judge it got
};

// lane from the pitch rank of a melody character: low notes on the left lane, high notes on the right
inline int laneOf(char c) { int r = c - '1'; if (r < 0) r = 0; if (r > 8) r = 8; return r * 4 / 9; }

// Builds the chart of a track. level 0: quarter notes only; 1: eighths; 2: every sixteenth plus snare accents.
// Notes come out sorted by time. Returns the number of notes.
inline int buildChart(int songId, Note* out, int cap) {
  if (songId < 0 || songId >= NSONGS) return 0;
  const Song& s = SONGS[songId];
  int bars = songBars(s), n = 0, lastStep[LANES] = {-9, -9, -9, -9};
  for (int bar = 0; bar < bars; bar++) {
    int sec = s.order[bar / 4] - 'A', b = bar % 4;
    const char* mel = s.mel[sec][b];
    const Drum& dr = DRUMS[s.secDrum[sec]];
    for (int st = 0; st < STEPS; st++) {
      int step = bar * STEPS + st;
      bool use = s.level == 0 ? st % 4 == 0 : s.level == 1 ? st % 2 == 0 : true;
      char c = mel[st];
      int melLane = -1;
      if (c >= '1' && c <= '9' && use) {
        int lane = laneOf(c);
        if (step - lastStep[lane] <= 1) lane = (lane + 1) % LANES;   // never two notes of one lane back to back
        if (n < cap) { out[n].t = stepTime(s, step); out[n].step = (uint16_t)step; out[n].lane = (uint8_t)lane; out[n].state = -1; n++; }
        lastStep[lane] = step; melLane = lane;
      }
      if (s.level == 2 && (st == 4 || st == 12) && dr.snare[st] == 'x') {   // snare accent on the hard track
        int lane = melLane >= 0 ? (melLane + 2) % LANES : 3;
        if (step - lastStep[lane] > 1 && n < cap) {
          out[n].t = stepTime(s, step); out[n].step = (uint16_t)step; out[n].lane = (uint8_t)lane; out[n].state = -1; n++;
          lastStep[lane] = step;
        }
      }
    }
  }
  return n;
}

// "Perfect" / "Great" / "Miss" by absolute timing error (seconds); J_NONE if the press is too far from the note
inline int judgeOf(double err) {
  double a = err < 0 ? -err : err;
  if (a <= PERFECT_W) return J_PERFECT;
  if (a <= GREAT_W) return J_GREAT;
  if (a <= MISS_W) return J_MISS;
  return J_NONE;
}

inline int multX10(int combo) { return 10 + (combo > 30 ? 30 : combo); }   // x1.0 .. x4.0 in tenths

inline Rank rankOf(int perfect, int great, int miss, bool failed) {
  int total = perfect + great + miss;
  if (failed || total == 0) return R_D;
  int acc = (perfect * 100 + great * 60) / total;   // 0..100
  if (miss == 0 && great == 0) return R_S;
  return acc >= 95 ? R_S : acc >= 85 ? R_A : acc >= 70 ? R_B : acc >= 50 ? R_C : R_D;
}

struct Game {
  Note notes[MAXN];
  int n = 0, song = 0;
  int score = 0, combo = 0, maxCombo = 0, health = HEALTH_START;
  int cnt[3] = {0, 0, 0};            // perfect, great, miss
  bool failed = false;
  // last event, for the effects
  int8_t lastJudge = J_NONE; uint8_t lastLane = 0; double lastT = -100; double lastErr = 0;

  void start(int songId) {
    Game g; *this = g;
    song = songId < 0 || songId >= NSONGS ? 0 : songId;
    n = buildChart(song, notes, MAXN);
  }
  const Song& sg() const { return SONGS[song]; }
  int missCost() const { return 5 + 2 * sg().level; }   // 5 / 7 / 9
  double endTime() const { return n ? notes[n - 1].t + 1.5 : 1.5; }
  int judged() const { return cnt[0] + cnt[1] + cnt[2]; }
  Rank rank() const { return rankOf(cnt[0], cnt[1], cnt[2], failed); }
  int accuracy() const { int t = judged(); return t ? (cnt[0] * 100 + cnt[1] * 60) / t : 0; }

  void apply(int j, int lane, double t, double err) {
    cnt[j]++;
    lastJudge = (int8_t)j; lastLane = (uint8_t)lane; lastT = t; lastErr = err;
    if (j == J_MISS) {
      combo = 0;
      health -= missCost();
      if (health <= 0) { health = 0; failed = true; }
    } else {
      score += (j == J_PERFECT ? 300 : 150) * multX10(combo) / 10;
      combo++; if (combo > maxCombo) maxCombo = combo;
      health += j == J_PERFECT ? 2 : 1; if (health > HEALTH_MAX) health = HEALTH_MAX;
    }
  }

  // A key press on a lane at audio time t. Takes the earliest pending note of that lane that is inside the window.
  // Returns the judgment, or J_NONE if nothing was close enough (a stray press costs nothing).
  int press(int lane, double t) {
    if (failed || lane < 0 || lane >= LANES) return J_NONE;
    for (int i = 0; i < n; i++) {
      Note& nt = notes[i];
      if (nt.state != -1 || nt.lane != lane) continue;
      if (nt.t - t > MISS_W) break;          // sorted: everything after is later still
      double err = t - nt.t;
      int j = judgeOf(err);
      if (j == J_NONE) continue;             // this one already expired
      nt.state = (int8_t)j;
      apply(j, lane, t, err);
      return j;
    }
    return J_NONE;
  }

  // Notes nobody hit become misses once their window has passed. Returns how many were added.
  int tick(double t) {
    int k = 0;
    for (int i = 0; i < n; i++) {
      Note& nt = notes[i];
      if (nt.state != -1) continue;
      if (nt.t > t - MISS_W) break;
      nt.state = J_MISS;
      apply(J_MISS, nt.lane, nt.t + MISS_W, MISS_W);
      k++;
    }
    return k;
  }
  bool finished(double t) const { return failed || t >= endTime(); }
};

// ---- saved data ----
struct Settings { uint8_t lang = 1, sound = 1; int8_t sync = 0; };   // lang 0 = RU, 1 = EN; sync in steps of 5 ms (-20..20)
constexpr int SYNC_MAX = 20;

struct Saved {
  uint8_t ver = 1; Settings set;
  uint32_t best[NSONGS] = {0, 0, 0};
  uint8_t rank[NSONGS] = {0, 0, 0};
  uint16_t plays = 0;
};
inline bool valid(const Saved& s) {
  if (s.ver != 1 || s.set.lang > 1 || s.set.sound > 1 || s.set.sync < -SYNC_MAX || s.set.sync > SYNC_MAX) return false;
  for (int i = 0; i < NSONGS; i++) if (s.rank[i] > R_S || s.best[i] > 100000000u) return false;
  return true;
}

}  // namespace rh
