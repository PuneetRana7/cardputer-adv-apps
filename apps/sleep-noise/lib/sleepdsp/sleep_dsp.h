// Pure logic of the sleep noise monitor: dBFS levels, interval accumulator, snore / loud-event detector.
// No Arduino dependencies: unit-tested on the host (env:native).
//
// Detector idea (simple heuristics, not a medical device):
//  * level is fed every 100 ms (dBFS of the RMS of 100 ms of audio);
//  * a noise floor follows the quiet level; a "burst" is a stretch of 0.2..3 s that rises >= 8 dB over the floor;
//  * consecutive burst starts 0.5..5 s apart (an envelope repetition rate of 0.2..2 Hz) and roughly regular
//    form a cluster; a cluster of >= 3 bursts is a snore episode;
//  * a burst that is much louder than the floor (>= 22 dB and above -35 dBFS) and is not part of a snore
//    cluster is a loud event (door, cough, alarm).
#pragma once
#include <math.h>
#include <stdint.h>

namespace sdsp {

inline float levelDb(const int16_t* x, int n) {
  double s = 0; for (int i = 0; i < n; i++) s += (double)x[i] * x[i];
  double r = n ? sqrt(s / n) / 32768.0 : 0;
  return r < 1e-5 ? -100.0f : (float)(20.0 * log10(r));
}

// Averages levels over a logging interval: power mean + peak.
struct Accum {
  double p = 0; int n = 0; float peak = -100;
  void add(float db) { p += pow(10.0, db / 10.0); n++; if (db > peak) peak = db; }
  float avg() const { return n ? (float)(10.0 * log10(p / n)) : -100.0f; }
  void reset() { p = 0; n = 0; peak = -100; }
};

enum EventType { EV_NONE = 0, EV_SNORE = 1, EV_LOUD = 2 };
struct Event { int type; uint32_t tMs; float peakDb; int bursts; };

struct Detector {
  static const uint32_t TICK_MS = 100;
  float floorDb = -100; bool floorInit = false;
  float riseDb = 8, loudRiseDb = 22, loudAbsDb = -35, minAbsDb = -70;
  // burst state
  bool above = false; uint32_t bStart = 0; float bPeak = -100; int bTicks = 0;
  // cluster state
  struct Cluster { int n = 0, nIv = 0, nInRange = 0, nPairs = 0, nRegular = 0; uint32_t tFirst = 0, tLast = 0, lastIv = 0;
                   float peak = -100; int nLoud = 0; uint32_t loudT[4]; float loudPeak[4]; } c;
  // output queue
  Event q[8]; int qh = 0, qt = 0;
  uint32_t lastLoudMs = 0; bool haveLoud = false;

  void push(const Event& e) { int nt = (qt + 1) % 8; if (nt == qh) return; q[qt] = e; qt = nt; }
  bool pop(Event& e) { if (qh == qt) return false; e = q[qh]; qh = (qh + 1) % 8; return true; }

  bool clusterIsSnore() const {
    if (c.n < 3 || c.nIv == 0) return false;
    if (c.nInRange * 10 < c.nIv * 7) return false;
    if (c.nPairs > 0 && c.nRegular * 2 < c.nPairs) return false;
    return true;
  }
  // true while an episode (>= 3 regular bursts) is going on
  bool snoring(uint32_t tMs) const { return c.n >= 3 && tMs - c.tLast <= 6000 && clusterIsSnore(); }

  void emitLoud(uint32_t t, float peak) {
    if (haveLoud && t - lastLoudMs < 10000) return;  // refractory: one event per 10 s
    lastLoudMs = t; haveLoud = true;
    push({EV_LOUD, t, peak, 1});
  }
  void closeCluster() {
    if (c.n == 0) return;
    if (clusterIsSnore()) push({EV_SNORE, c.tFirst, c.peak, c.n});
    else for (int i = 0; i < c.nLoud; i++) emitLoud(c.loudT[i], c.loudPeak[i]);
    c = Cluster();
  }
  bool isLoud(float peak) const { return peak >= floorDb + loudRiseDb && peak >= loudAbsDb; }

  void burstDone(uint32_t tStart, uint32_t durMs, float peak) {
    if (durMs > 3000) { if (isLoud(peak)) emitLoud(tStart, peak); return; }  // sustained noise, not a breathing burst
    if (c.n > 0 && tStart - c.tLast > 5000) closeCluster();
    if (c.n == 0) { c.tFirst = tStart; }
    else {
      uint32_t iv = tStart - c.tLast; c.nIv++;
      if (iv >= 500 && iv <= 5000) c.nInRange++;
      if (c.lastIv) { c.nPairs++; float a = (float)iv, b = (float)c.lastIv; float r = a > b ? a / b : b / a; if (r <= 1.6f) c.nRegular++; }
      c.lastIv = iv;
    }
    c.n++; c.tLast = tStart; if (peak > c.peak) c.peak = peak;
    if (isLoud(peak) && c.nLoud < 4) { c.loudT[c.nLoud] = tStart; c.loudPeak[c.nLoud] = peak; c.nLoud++; }
  }

  // Feed one 100 ms level. Events are retrieved with pop().
  void feed(float db, uint32_t tMs) {
    if (!floorInit) { floor_init(db); }
    float thr = floorDb + riseDb; if (thr < minAbsDb) thr = minAbsDb;
    bool hi = db > thr;
    if (above) hi = db > thr - 2.0f;  // hysteresis
    if (hi && !above) { above = true; bStart = tMs; bPeak = db; bTicks = 1; }
    else if (hi) { bTicks++; if (db > bPeak) bPeak = db; }
    else if (above) {
      above = false;
      uint32_t dur = bTicks * TICK_MS;
      if (dur >= 200) burstDone(bStart, dur, bPeak);
    }
    // floor: quick to fall, slow to rise, almost frozen during bursts
    if (db < floorDb) floorDb += 0.2f * (db - floorDb);
    else floorDb += (above ? 0.0002f : 0.002f) * (db - floorDb);
    if (c.n > 0 && !above && tMs - c.tLast > 6000) closeCluster();
  }
  void floor_init(float db) { floorDb = db; floorInit = true; }
  void flush(uint32_t tMs) {  // end of the night
    if (above) { above = false; if (bTicks * TICK_MS >= 200) burstDone(bStart, bTicks * TICK_MS, bPeak); }
    (void)tMs; closeCluster();
  }
};

// Night summary, filled from detector events and interval rows.
struct Summary {
  float peakDb = -100; int episodes = 0, loud = 0; uint32_t durationS = 0, snoreS = 0;
  void row(float peak, bool snoring, uint32_t intervalS) { if (peak > peakDb) peakDb = peak; durationS += intervalS; if (snoring) snoreS += intervalS; }
  void event(const Event& e) { if (e.type == EV_SNORE) episodes++; else if (e.type == EV_LOUD) loud++; }
};

}  // namespace sdsp
