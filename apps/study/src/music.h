// Music training: intervals and notes by ear, reading notes on the staff, repeating a rhythm. Hardware-free.
#pragma once
#include <math.h>
#include <stdint.h>
#include "srs.h"

namespace st {

inline float midiHz(int m) { return 440.0f * powf(2.0f, (m - 69) / 12.0f); }

// ---------- timed tone sequence (the main loop plays what poll() returns) ----------
struct ToneSeq {
  struct Ev { int hz, ms, gap; };
  Ev ev[16]; int n = 0, i = 0; uint32_t nextAt = 0; bool active = false;
  void clear() { n = i = 0; active = false; }
  void add(int hz, int ms, int gap = 60) { if (n < 16) ev[n++] = {hz, ms, gap}; }
  void start(uint32_t now) { i = 0; nextAt = now; active = n > 0; }
  bool poll(uint32_t now, int& hz, int& ms) {
    while (active && now >= nextAt) {
      Ev e = ev[i]; nextAt += (uint32_t)(e.ms + e.gap); if (nextAt < now) nextAt = now + e.ms + e.gap;
      if (++i >= n) active = false;
      if (e.hz > 0) { hz = e.hz; ms = e.ms; return true; }
    }
    return false;
  }
  int totalMs() const { int t = 0; for (int k = 0; k < n; k++) t += ev[k].ms + ev[k].gap; return t; }
};

// ---------- common run of 10 questions with an adaptive level ----------
static const int RUN_LEN = 10;
inline int adjustLevel(int level, int right, int len) {
  if (right * 10 >= len * 8 && level < 4) return level + 1;
  if (right * 10 <= len * 4 && level > 1) return level - 1;
  return level;
}
struct Run {
  int asked = 0, right = 0;
  bool done() const { return asked >= RUN_LEN; }
  void add(bool ok) { asked++; if (ok) right++; }
  void reset() { asked = right = 0; }
};

// ---------- hearing: intervals ----------
struct IntervalInfo { int semis; const char* ru; const char* en; };
static const IntervalInfo INTERVALS[12] = {
  {1, "малая секунда", "minor 2nd"}, {2, "большая секунда", "major 2nd"}, {3, "малая терция", "minor 3rd"},
  {4, "большая терция", "major 3rd"}, {5, "кварта", "perfect 4th"}, {6, "тритон", "tritone"},
  {7, "квинта", "perfect 5th"}, {8, "малая секста", "minor 6th"}, {9, "большая секста", "major 6th"},
  {10, "малая септима", "minor 7th"}, {11, "большая септима", "major 7th"}, {12, "октава", "octave"}};

inline int intervalPool(int level, int* out) {
  static const int L1[] = {2, 3, 6, 11}, L2[] = {1, 4}, L3[] = {0, 5, 7, 8}, L4[] = {9, 10};
  int n = 0;
  for (int v : L1) out[n++] = v;
  if (level >= 2) for (int v : L2) out[n++] = v;
  if (level >= 3) for (int v : L3) out[n++] = v;
  if (level >= 4) for (int v : L4) out[n++] = v;
  return n;
}

struct EarInterval {
  int level = 1, root = 60, idx = 0, correct = 0, opt[4] = {0, 0, 0, 0};
  bool down = false;
  int picked = -1; bool answered = false, lastRight = false;
  Run run;
  void next(Rng& r) {
    int pool[12], n = intervalPool(level, pool);
    idx = pool[r.below(n)];
    root = 55 + r.below(14);   // G3 .. A4
    down = level >= 4 && (r.next() & 1);
    int got = 0, cand[4]; cand[got++] = idx;
    while (got < 4) {
      int c = pool[r.below(n)]; bool dup = false;
      for (int k = 0; k < got; k++) dup |= cand[k] == c;
      if (!dup) cand[got++] = c;
    }
    for (int i = 3; i > 0; i--) { int j = r.below(i + 1); int t = cand[i]; cand[i] = cand[j]; cand[j] = t; }
    for (int i = 0; i < 4; i++) { opt[i] = cand[i]; if (cand[i] == idx) correct = i; }
    picked = -1; answered = false;
  }
  void playTo(ToneSeq& s, uint32_t now) const {
    int a = root, b = down ? root - INTERVALS[idx].semis : root + INTERVALS[idx].semis;
    s.clear(); s.add((int)midiHz(a), 450, 120); s.add((int)midiHz(b), 650, 0); s.start(now);
  }
  bool answer(int i) {
    if (answered || i < 0 || i > 3) return false;
    picked = i; answered = true; lastRight = i == correct; run.add(lastRight); return lastRight;
  }
  void startRun(Rng& r) { run.reset(); next(r); }
};

// ---------- hearing: note names ----------
inline char noteLetter(int d) { return "cdefgab"[((d % 7) + 7) % 7]; }
inline int whiteMidi(int d) {   // d = diatonic step from C4 (0 = C4, 1 = D4, ..., 7 = C5, -1 = B3)
  static const int S[7] = {0, 2, 4, 5, 7, 9, 11};
  int oct = d >= 0 ? d / 7 : -((-d + 6) / 7), rem = d - oct * 7;
  return 60 + 12 * oct + S[rem];
}

struct EarNote {
  int level = 1, d = 0, refD = 0;
  bool answered = false, lastRight = false; char picked = 0;
  Run run;
  void next(Rng& r) {
    int lo = level >= 2 ? -5 : 0, hi = level >= 2 ? 11 : 6;
    int nd; do nd = lo + r.below(hi - lo + 1); while (nd == d && hi > lo);
    d = nd; refD = level >= 3 ? 5 : 0;   // C4, or A4 at level 3 and up
    answered = false; picked = 0;
  }
  void playTo(ToneSeq& s, uint32_t now, bool withRef) const {
    s.clear();
    if (withRef && level < 4) s.add((int)midiHz(whiteMidi(refD)), 500, 250);
    s.add((int)midiHz(whiteMidi(d)), 800, 0); s.start(now);
  }
  bool answer(char c) {
    if (answered || c < 'a' || c > 'g') return false;
    picked = c; answered = true; lastRight = c == noteLetter(d); run.add(lastRight); return lastRight;
  }
  void startRun(Rng& r) { run.reset(); d = 99; next(r); }
};

// ---------- reading notes on the staff ----------
struct NoteRead {
  int level = 1, d = 2; bool bass = false;
  bool answered = false, lastRight = false; char picked = 0;
  Run run;
  void next(Rng& r) {
    int lo, hi;
    bool nb;
    switch (level) {
      case 1: nb = false; lo = 2; hi = 10; break;       // E4..F5 on the staff
      case 2: nb = false; lo = -1; hi = 12; break;      // with ledger lines
      case 3: nb = true; lo = -13; hi = 0; break;       // bass clef
      default: nb = (r.next() & 1) != 0; if (nb) { lo = -13; hi = 0; } else { lo = -1; hi = 12; } break;
    }
    int nd; do nd = lo + r.below(hi - lo + 1); while (nd == d && nb == bass && hi > lo);
    d = nd; bass = nb; answered = false; picked = 0;
  }
  bool answer(char c) {
    if (answered || c < 'a' || c > 'g') return false;
    picked = c; answered = true; lastRight = c == noteLetter(d); run.add(lastRight); return lastRight;
  }
  void startRun(Rng& r) { run.reset(); d = 99; next(r); }
  // Staff position of the bottom line: E4 (d = 2) in treble, G2 (d = -10) in bass.
  int bottomD() const { return bass ? -10 : 2; }
  int steps() const { return d - bottomD(); }   // 0 = bottom line, 1 = first space, ... 8 = top line, negative / >8 = ledger lines
};

// ---------- rhythm ----------
struct Rhythm {
  enum Phase { IDLE, PLAYING, RESULT };
  static const int SLOTS = 8, MAXTAP = 24;
  int level = 1, bpm = 80, beatMs = 750, windowMs = 180;
  uint8_t pattern = 0;
  Phase phase = IDLE;
  uint32_t t0 = 0;              // start of the count-in
  uint32_t taps[MAXTAP]; int nt = 0;
  // results
  int matched = 0, extras = 0, expected = 0, avgErr = 0, stars = 0; float accuracy = 0;
  struct Ev { uint32_t at; int hz, ms; };
  Ev ev[40]; int ne = 0, ei = 0;
  Run run; int starsSum = 0;

  uint32_t demoStart() const { return t0 + 4 * beatMs; }
  uint32_t tapStart() const { return t0 + 8 * beatMs; }
  uint32_t endAt() const { return t0 + 12 * beatMs; }
  uint32_t slotTime(uint32_t barStart, int slot) const { return barStart + (uint32_t)(slot * beatMs / 2); }

  void makePattern(Rng& r) {
    uint8_t p;
    for (;;) {
      p = 0;
      if (level == 1) { p = 0x01; for (int b = 1; b < 4; b++) if (r.below(100) < 60) p |= 1 << (2 * b); }
      else {
        for (int i = 0; i < SLOTS; i++) if (r.below(100) < (level == 2 ? 55 : 60)) p |= 1 << i;
        if (level == 2) p |= 0x01;
      }
      int c = 0; for (int i = 0; i < SLOTS; i++) c += (p >> i) & 1;
      if (c >= 3 && c <= 6 && p != pattern) break;
      if (level == 1 && c >= 2 && p != pattern) break;
    }
    pattern = p;
  }
  void configure() {
    static const int BPM[5] = {0, 70, 80, 90, 100}, WIN[5] = {0, 190, 160, 140, 120};
    bpm = BPM[level]; beatMs = 60000 / bpm; windowMs = WIN[level];
  }
  void start(uint32_t now, Rng& r) {
    configure(); makePattern(r);
    t0 = now + 300; nt = 0; phase = PLAYING; ne = ei = 0;
    for (int b = 0; b < 4; b++) ev[ne++] = {t0 + (uint32_t)(b * beatMs), b == 0 ? 1600 : 1100, 25};
    for (int i = 0; i < SLOTS; i++) if ((pattern >> i) & 1) ev[ne++] = {slotTime(demoStart(), i), 660, 110};
    for (int b = 0; b < 4; b++) ev[ne++] = {tapStart() + (uint32_t)(b * beatMs), b == 0 ? 1600 : 1100, 25};
    // events are already in time order except the demo notes against nothing else: sort by time
    for (int i = 1; i < ne; i++) { Ev e = ev[i]; int j = i - 1; while (j >= 0 && ev[j].at > e.at) { ev[j + 1] = ev[j]; j--; } ev[j + 1] = e; }
  }
  bool poll(uint32_t now, int& hz, int& ms) {
    if (phase != PLAYING) return false;
    if (ei < ne && now >= ev[ei].at) { hz = ev[ei].hz; ms = ev[ei].ms; ei++; return true; }
    return false;
  }
  // A tap is accepted from half a beat before the tap bar until the end.
  bool tap(uint32_t now) {
    if (phase != PLAYING || nt >= MAXTAP) return false;
    if (now + (uint32_t)beatMs / 2 < tapStart() || now > endAt()) return false;
    taps[nt++] = now; return true;
  }
  bool finished(uint32_t now) const { return phase == PLAYING && now >= endAt(); }
  void score() {
    bool used[MAXTAP] = {0};
    matched = 0; expected = 0; long sum = 0; long signedSum = 0;
    for (int i = 0; i < SLOTS; i++) {
      if (!((pattern >> i) & 1)) continue;
      expected++;
      uint32_t e = slotTime(tapStart(), i);
      int best = -1; long bd = 1L << 30;
      for (int k = 0; k < nt; k++) {
        if (used[k]) continue;
        long d = (long)taps[k] - (long)e; long ad = d < 0 ? -d : d;
        if (ad <= windowMs && ad < bd) { bd = ad; best = k; }
      }
      if (best >= 0) { used[best] = true; matched++; sum += bd; signedSum += (long)taps[best] - (long)e; }
    }
    extras = 0; for (int k = 0; k < nt; k++) if (!used[k]) extras++;
    accuracy = expected + extras ? (float)matched / (float)(expected + extras) : 0;
    avgErr = matched ? (int)(signedSum / matched) : 0;
    (void)sum;
    stars = accuracy >= 0.9f ? 3 : accuracy >= 0.7f ? 2 : accuracy >= 0.4f ? 1 : 0;
    phase = RESULT; run.asked++; starsSum += stars; if (stars >= 2) run.right++;
  }
};
static const int RHYTHM_RUN = 5;

}  // namespace st
