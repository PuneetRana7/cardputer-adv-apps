// The instrument: keys -> scale degrees -> notes, chords, arpeggiator on the sample clock, drone, effects, master.
#pragma once
#include <stdint.h>
#include "dsp.h"

namespace dg {

constexpr int NKEYS = 26;         // z..m (7), a..l (9), q..p (10)
constexpr int NVOICES = 8;
constexpr int NDRONES = 4;
constexpr int BPM_MIN = 40, BPM_MAX = 200;

// Letter keys -> position. Bottom row = degrees 0..6, middle row = 7..15, top row = 14..23.
inline int keyPos(char c) {
  if (c >= 'A' && c <= 'Z') c += 32;
  static const char* const rows[3] = {"zxcvbnm", "asdfghjkl", "qwertyuiop"};
  int base = 0;
  for (int r = 0; r < 3; r++) {
    for (int i = 0; rows[r][i]; i++) if (rows[r][i] == c) return base + i;
    base += (int)strlen(rows[r]);
  }
  return -1;
}
inline char posKey(int pos) {
  static const char* const all = "zxcvbnmasdfghjklqwertyuiop";
  return pos >= 0 && pos < NKEYS ? all[pos] : 0;
}
inline int posDegree(int pos) { return pos < 7 ? pos : (pos < 16 ? 7 + (pos - 7) : 14 + (pos - 16)); }

struct Scale { const char* en; const char* ru; int8_t st[7]; };
constexpr int NSCALES = 8;
inline const Scale& scale(int i) {
  static const Scale S[NSCALES] = {
    {"Natural minor",   "Натур. минор",   {0, 2, 3, 5, 7, 8, 10}},
    {"Phrygian",        "Фригийский",     {0, 1, 3, 5, 7, 8, 10}},
    {"Phrygian dom.",   "Фриг. доминант", {0, 1, 4, 5, 7, 8, 10}},
    {"Harmonic minor",  "Гармон. минор",  {0, 2, 3, 5, 7, 8, 11}},
    {"Hungarian minor", "Венгер. минор",  {0, 2, 3, 6, 7, 8, 11}},
    {"Double harmonic", "Двойн. гармон.", {0, 1, 4, 5, 7, 8, 11}},
    {"Dorian",          "Дорийский",      {0, 2, 3, 5, 7, 9, 10}},
    {"Locrian",         "Локрийский",     {0, 1, 3, 5, 6, 8, 10}},
  };
  return S[i < 0 ? 0 : (i >= NSCALES ? NSCALES - 1 : i)];
}
inline const char* rootName(int r) {
  static const char* const n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return n[((r % 12) + 12) % 12];
}

enum ChordMode { CH_OFF = 0, CH_POWER, CH_TRIAD, CH_SEVENTH, NCHORDS };
enum ArpMode { AR_OFF = 0, AR_UP, AR_DOWN, AR_UPDOWN, AR_RANDOM, NARPS };
enum DroneMode { DR_OFF = 0, DR_ROOT, DR_FIFTH, DR_DARK, NDRONEMODES };
constexpr int NRATES = 4;   // arp rates: 1/4, 1/8, 1/8 triplet, 1/16
inline float rateDiv(int r) { static const float d[NRATES] = {1.0f, 2.0f, 3.0f, 4.0f}; return d[r < 0 ? 0 : (r >= NRATES ? NRATES - 1 : r)]; }

struct Engine {
  // ---- settings (saved by the app) ----
  int presetId = 0, scaleId = 0, root = 2, oct = 0, bpm = 72;
  int chord = CH_OFF, arpMode = AR_OFF, arpRate = 1, arpOct = 1;
  bool hold = false;
  int drone = DR_OFF, droneLvl = 7, rev = 5, echoLvl = 3, dark = 3;

  // ---- state ----
  Voice v[NVOICES];
  Drone dr[NDRONES];
  Echo echo;
  Reverb reverb;
  Rng rng;
  uint32_t heldMask = 0, latchMask = 0, ageCounter = 0;
  int pool[NKEYS * 4]; int nPool = 0;
  bool poolDirty = false;
  float arpAcc = 0; int arpK = 0, arpLast = -1;
  float lfoPh = 0, lp1 = 0, lp2 = 0, peak = 0;
  uint32_t samples = 0;
  int lastArpNote = -1; uint32_t arpFired = 0;   // test hooks
  int arpLog[64]; int arpLogT[64]; int nArpLog = 0;   // (note, sample) of the last arpeggiator steps, for tests

  Engine() { applyDrone(); }

  // ---- musical mapping ----
  int baseMidi() const { return 48 + 12 * oct + root; }
  int degreeMidi(int degree) const {
    const Scale& s = scale(scaleId);
    int o = degree / 7, d = degree % 7;
    return baseMidi() + 12 * o + s.st[d];
  }
  int chordCount() const { static const int n[NCHORDS] = {1, 3, 3, 4}; return n[chord]; }
  // notes of the chord built on key `pos` (stacked in scale degrees), returns how many
  int keyNotes(int pos, int* out) const {
    int d = posDegree(pos);
    switch (chord) {
      case CH_POWER:   out[0] = degreeMidi(d); out[1] = degreeMidi(d + 4); out[2] = degreeMidi(d + 7); return 3;
      case CH_TRIAD:   out[0] = degreeMidi(d); out[1] = degreeMidi(d + 2); out[2] = degreeMidi(d + 4); return 3;
      case CH_SEVENTH: out[0] = degreeMidi(d); out[1] = degreeMidi(d + 2); out[2] = degreeMidi(d + 4); out[3] = degreeMidi(d + 6); return 4;
      default:         out[0] = degreeMidi(d); return 1;
    }
  }
  float stepSamples() const { return (float)FS * 60.0f / ((float)bpm * rateDiv(arpRate)); }

  // ---- settings with limits ----
  void setBpm(int b) { bpm = b < BPM_MIN ? BPM_MIN : (b > BPM_MAX ? BPM_MAX : b); }
  void setPreset(int p) { presetId = (p % NPRESETS + NPRESETS) % NPRESETS; }
  void setScale(int s) { scaleId = (s % NSCALES + NSCALES) % NSCALES; retune(); }
  void setRoot(int r) { root = (r % 12 + 12) % 12; retune(); applyDrone(); }
  void setDroneLvl(int l) { droneLvl = l < 0 ? 0 : (l > 10 ? 10 : l); applyDrone(); }
  void setOct(int o) { oct = o < -1 ? -1 : (o > 1 ? 1 : o); }
  void setChord(int c) { chord = (c % NCHORDS + NCHORDS) % NCHORDS; rebuild(); }
  void setArp(int a) { arpMode = (a % NARPS + NARPS) % NARPS; arpK = 0; rebuild(); }
  void setRate(int r) { arpRate = (r % NRATES + NRATES) % NRATES; }
  void setHold(bool h) { hold = h; if (!h) { latchMask = 0; poolDirty = true; } }
  void setDrone(int m) { drone = (m % NDRONEMODES + NDRONEMODES) % NDRONEMODES; applyDrone(); }

  // ---- keys ----
  void press(int pos) {
    if (pos < 0 || pos >= NKEYS || ((heldMask >> pos) & 1)) return;
    if (arpMode && hold && heldMask == 0) latchMask = 0;
    heldMask |= 1u << pos;
    if (arpMode) { if (hold) latchMask |= 1u << pos; poolDirty = true; }
    else startKey(pos);
  }
  void release(int pos) {
    if (pos < 0 || pos >= NKEYS || !((heldMask >> pos) & 1)) return;
    heldMask &= ~(1u << pos);
    if (arpMode) poolDirty = true;
    else for (auto& x : v) if (x.on && x.held && x.id == pos) x.release();
  }
  void allOff() {
    heldMask = 0; latchMask = 0; poolDirty = true;
    for (auto& x : v) x.release();
  }
  // drop everything that sounds and start again from the keys that are down (after a change of chord / arp mode)
  void rebuild() {
    for (auto& x : v) x.release();
    latchMask = hold ? latchMask : 0;
    poolDirty = true; arpAcc = 0;
    if (!arpMode) for (int p = 0; p < NKEYS; p++) if ((heldMask >> p) & 1) startKey(p);
  }
  // the key table moved (scale / root): sounding notes keep their pitch, held keys get new notes on the next press
  void retune() { poolDirty = true; }

  void startKey(int pos) {
    int n[4]; int c = keyNotes(pos, n);
    for (int i = 0; i < c; i++) noteOn(n[i], i == 0 ? 0.9f : 0.75f, pos, -1);
  }
  Voice* alloc() {
    for (auto& x : v) if (!x.on) return &x;
    Voice* best = nullptr;
    for (auto& x : v) if (x.stage == Voice::S_REL && (!best || x.env < best->env)) best = &x;
    if (best) return best;
    for (auto& x : v) if (!best || x.age < best->age) best = &x;
    return best;
  }
  void noteOn(int midi, float vel, int id, int gate) {
    Voice* x = alloc();
    float keepEnv = x->on ? x->env : 0;
    uint32_t pc = x->pc, pm = x->pm;
    x->start(preset(presetId), midiHz((float)midi), vel, id, ++ageCounter);
    x->env = keepEnv; x->pc = pc; x->pm = pm; x->gate = gate;
  }

  // ---- arpeggiator ----
  void buildPool() {
    poolDirty = false; nPool = 0;
    uint32_t m = heldMask | latchMask;
    int tmp[NKEYS * 4]; int nt = 0;
    for (int p = 0; p < NKEYS; p++) if ((m >> p) & 1) { int n[4]; int c = keyNotes(p, n); for (int i = 0; i < c && nt < NKEYS * 4; i++) tmp[nt++] = n[i]; }
    for (int i = 1; i < nt; i++) { int k = tmp[i], j = i - 1; while (j >= 0 && tmp[j] > k) { tmp[j + 1] = tmp[j]; j--; } tmp[j + 1] = k; }
    for (int i = 0; i < nt; i++) if (nPool == 0 || pool[nPool - 1] != tmp[i]) pool[nPool++] = tmp[i];
  }
  int arpIndex(int k, int m) {   // which of the m pool notes (over all octaves) step k plays
    switch (arpMode) {
      case AR_DOWN: return m - 1 - (k % m);
      case AR_UPDOWN: { if (m < 2) return 0; int per = 2 * m - 2, q = k % per; return q < m ? q : per - q; }
      case AR_RANDOM: { if (m < 2) return 0; int r = (int)(rng.next() % (uint32_t)m); if (r == arpLast) r = (r + 1 + (int)(rng.next() % (uint32_t)(m - 1))) % m; return r; }
      default: return k % m;
    }
  }
  void fireArp() {
    int m = nPool * arpOct;
    int i = arpIndex(arpK++, m);
    arpLast = i;
    int note = pool[i % nPool] + 12 * (i / nPool);
    int gate = (int)(stepSamples() * 0.6f);
    noteOn(note, 0.85f, -2, gate < 1 ? 1 : gate);
    lastArpNote = note; arpFired++;
    if (nArpLog < 64) { arpLog[nArpLog] = note; arpLogT[nArpLog++] = (int)samples; }
  }

  // ---- drone ----
  void applyDrone() {
    static const float lv[NDRONEMODES][NDRONES] = {{0, 0, 0, 0}, {1, 0.6f, 0, 0}, {1, 0.6f, 0.7f, 0}, {1, 0.6f, 0.7f, 0.35f}};
    static const int semi[NDRONES] = {0, 12, 7, 13};
    for (int i = 0; i < NDRONES; i++) {
      Drone& d = dr[i];
      d.hzTarget = midiHz((float)(36 + root + semi[i]));
      if (d.hz == 0) d.hz = d.hzTarget;
      d.target = lv[drone][i] * (droneLvl / 10.0f) * 0.35f;
      d.level = 1; d.detune = 1.0f + 0.0011f * (i - 1.5f);   // a few cents apart: slow beating
      d.lfoInc = (0.05f + 0.027f * i) / FS;
    }
  }

  // ---- audio ----
  void render(int16_t* out, int n) {
    const float kAmp = 1.0f - tauK(1.4f), kGlide = 1.0f - tauK(0.35f);
    if (poolDirty) buildPool();
    float pk = 0;
    float dlySamples = (float)FS * 60.0f / (float)bpm * 0.5f;
    echo.setDelay(dlySamples);
    float cut = 12000.0f * powf(0.0583f, dark / 10.0f);
    float a = 1.0f - expf(-TAU2 * cut / FS);
    float revG = rev / 10.0f * 0.9f, echoG = echoLvl / 10.0f * 0.8f;
    for (int i = 0; i < n; i++) {
      // arpeggiator clock: exact sample, fractional step length carried over
      if (arpMode) {
        if (nPool == 0) { arpAcc = 0; arpK = 0; }
        else { arpAcc -= 1.0f; if (arpAcc <= 0.0f) { fireArp(); arpAcc += stepSamples(); } }
      }
      lfoPh += 5.2f / FS; if (lfoPh >= 1.0f) lfoPh -= 1.0f;
      float lfo = sinTurn((uint32_t)(lfoPh * 4294967296.0f));
      float s = 0;
      for (auto& x : v) {
        if (!x.on) continue;
        if (x.gate > 0 && --x.gate == 0) x.release();
        s += x.tick(lfo, rng);
      }
      float d = 0;
      for (auto& x : dr) if (x.active()) d += x.tick(kAmp, kGlide);
      float dry = s + d;
      float e = echo.process(dry);
      float r = reverb.process(dry + e * 0.5f);
      float mix = dry + e * echoG + r * revG;
      lp1 += (mix - lp1) * a; lp2 += (lp1 - lp2) * a;
      float y = lp2 * 1.6f;
      y = y / (1.0f + fabsf(y));                 // soft clip: never beyond +-1
      float o = y * 0.95f;
      if (fabsf(o) > pk) pk = fabsf(o);
      out[i] = (int16_t)(o * 32767.0f);
      samples++;
    }
    peak = pk > peak * 0.9f ? pk : peak * 0.9f;
  }

  bool sounding() const {
    for (auto& x : v) if (x.on) return true;
    for (auto& x : dr) if (x.active()) return true;
    return false;
  }
  int voicesOn() const { int c = 0; for (auto& x : v) if (x.on) c++; return c; }
  uint32_t litMask() const {   // keys to light on screen: held, latched, or playing
    uint32_t m = heldMask | latchMask;
    return m;
  }
};

}  // namespace dg
