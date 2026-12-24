// Drum machine engine: 16-step sequencer on the audio sample clock, swing, bar-boundary style switching, fills,
// mute/solo, mixer, user slots. Pure logic, no hardware: main.cpp pulls audio with render().
//
// Timing: the clock IS the count of rendered samples. A step is fired at the sample where its ideal time rounds to,
// inside the audio chunk (the chunk is split at that sample), so the beat does not depend on loop() timing, delay(),
// display redraws or the chunk size.
#pragma once
#include <math.h>
#include "dsp.h"
#include "data.h"

namespace dm {

constexpr int BPM_MIN = 60, BPM_MAX = 200, SWING_MAX = 50;

struct StepEv { uint64_t at; int step; double ideal; };   // for tests: where a step actually fired

struct Engine {
  Voices vo;
  // ---- mixer and tempo
  float bpm = 100;
  int swing = 0;                         // percent 0..50 (33 = triplet feel)
  uint8_t tvol[NT] = {9, 8, 8, 6, 7, 8, 7, 7};   // 0..10
  uint8_t mute = 0, solo = 0;            // bit per track
  bool follow = true;                    // a style switch also sets its tempo and swing
  // ---- what plays
  Pat cur;
  int style = 0, var = 0;                // committed (what is sounding)
  Pat my[NSLOTS];
  bool used[NSLOTS] = {false};
  uint8_t slotDirty = 0;                 // slots changed since the last save
  volatile int pend = 0;                 // queued switch: (style * 16 + var) + 1, 0 = none
  // ---- transport
  volatile bool playing = false;
  volatile int startReq = 0, stopReq = 0, fillReq = 0;
  volatile int prevTrack = -1, prevLvl = 2;
  int step = 0;                          // the next step to fire
  int lastStep = -1;                     // the step that fired last (the cursor)
  uint64_t pos = 0;                      // samples rendered so far
  double nextAt = 0;                     // time of the next step, in samples
  uint32_t bars = 0, hits = 0;
  // ---- fill
  int fillType = 0, fillFrom = 12;
  bool fillOn = false, crashNext = false;
  // ---- test hook
  StepEv* trace = nullptr; int traceN = 0, traceCap = 0;
  float tvS[NT];
  float gain = 0.85f;

  Engine() {
    for (int i = 0; i < NSLOTS; i++) my[i].clear();
    loadPreset(0, 0, cur);
    for (int t = 0; t < NT; t++) tvS[t] = 0;
    vo.setKit(STYLES[0].kit);
    setBpm(STYLES[0].bpm); setSwing(STYLES[0].swing);
  }

  // ---- tempo, swing, mixer (any thread)
  static float clampBpm(float b) { return b < BPM_MIN ? BPM_MIN : b > BPM_MAX ? BPM_MAX : b; }
  void setBpm(float b) { bpm = clampBpm(b); }
  void setSwing(int s) { swing = s < 0 ? 0 : s > SWING_MAX ? SWING_MAX : s; }
  void setVol(int t, int v) { if (t >= 0 && t < NT) tvol[t] = (uint8_t)(v < 0 ? 0 : v > 10 ? 10 : v); }
  void toggleMute(int t) { mute ^= (uint8_t)(1u << t); }
  void toggleSolo(int t) { solo ^= (uint8_t)(1u << t); }
  bool audible(int t) const { return solo ? ((solo >> t) & 1) : !((mute >> t) & 1); }
  float trackGain(int t) const { float v = tvol[t] / 10.0f; return audible(t) ? v * sqrtf(v) : 0.0f; }

  // ---- style / variation
  const char* kitName() const { return kit(kitId()).name; }
  uint8_t myKit = KDEEP;                  // kit of the user's own beats
  int kitId() const { return style == MY_STYLE ? myKit : STYLES[style].kit; }
  void cycleKit() { myKit = (uint8_t)((myKit + 1) % NKITS); if (style == MY_STYLE) vo.setKit(myKit); }
  bool valid(int s, int v) const { return s >= 0 && s <= MY_STYLE && v >= 0 && v < styleVars(s); }

  // Loads (style, var) as the sounding pattern right now.
  void applyNow(int s, int v) {
    if (!valid(s, v)) return;
    Pat p;
    if (s == MY_STYLE) p = my[v]; else loadPreset(s, v, p);
    bool newStyle = s != style;
    cur = p; style = s; var = v;
    if (newStyle) vo.setKit(kitId());
    if (newStyle && follow && s != MY_STYLE) { setBpm(STYLES[s].bpm); setSwing(STYLES[s].swing); }
  }
  // Queued: takes effect at the start of the next bar. Stopped: immediately.
  void queue(int s, int v) {
    if (!valid(s, v)) return;
    if (!playing) { applyNow(s, v); pend = 0; return; }
    pend = s * 16 + v + 1;
  }
  int pendStyle() const { int p = pend; return p ? (p - 1) / 16 : -1; }
  int pendVar() const { int p = pend; return p ? (p - 1) % 16 : -1; }
  void nextVar(int d) {
    int s = pend ? pendStyle() : style, v = pend ? pendVar() : var, n = styleVars(s);
    queue(s, ((v + d) % n + n) % n);
  }
  void nextStyle(int d) {
    int s = pend ? pendStyle() : style;
    s = ((s + d) % (NSTYLES + 1) + (NSTYLES + 1)) % (NSTYLES + 1);
    queue(s, 0);
  }

  // ---- transport
  void start() { startReq = 1; }
  void stop() { stopReq = 1; }
  void toggle() { if (playing || startReq) { startReq = 0; stopReq = 1; } else start(); }
  void fill() { fillReq = 1; }
  void preview(int t, int lvl = 2) { prevLvl = lvl; prevTrack = t; }

  // ---- user slots and editing (UI thread)
  // Picks the slot a new edit goes to: the current one inside "my beats", else the first free one (slot 0 when all are used).
  int beginEdit() {
    int slot;
    if (style == MY_STYLE) slot = var;
    else {
      slot = 0;
      for (int i = 0; i < NSLOTS; i++) if (!used[i]) { slot = i; break; }
      my[slot] = cur; used[slot] = true; slotDirty |= (uint8_t)(1u << slot);
      myKit = (uint8_t)kitId(); style = MY_STYLE; var = slot; pend = 0;
    }
    return slot;
  }
  // Switches the editor to another slot: an empty one starts as a copy of the current pattern.
  void editSlot(int slot) {
    if (style != MY_STYLE || slot < 0 || slot >= NSLOTS || slot == var) return;
    if (!used[slot]) { my[slot] = cur; used[slot] = true; slotDirty |= (uint8_t)(1u << slot); }
    cur = my[slot]; var = slot; pend = 0;
  }
  void setStep(int t, int s, int lvl) {
    if (t < 0 || t >= NT || s < 0 || s >= NS || lvl < 0 || lvl > 3) return;
    cur.s[t][s] = (uint8_t)lvl;
    if (style == MY_STYLE) { my[var].s[t][s] = (uint8_t)lvl; used[var] = true; slotDirty |= (uint8_t)(1u << var); }
  }
  void clearTrack(int t) { for (int s = 0; s < NS; s++) setStep(t, s, 0); }
  void clearAll() { for (int t = 0; t < NT; t++) clearTrack(t); }
  void setFlags(uint8_t f) {
    cur.flags = f;
    if (style == MY_STYLE) { my[var].flags = f; used[var] = true; slotDirty |= (uint8_t)(1u << var); }
  }
  void clearSlot(int i) { my[i].clear(); used[i] = false; slotDirty |= (uint8_t)(1u << i); if (style == MY_STYLE && var == i) cur = my[i]; }

  // ---- clock
  bool eighth() const { return (cur.flags & F_EIGHTH) != 0; }
  double baseLen() const { return (double)FS * 60.0 / bpm / (eighth() ? 2.0 : 4.0); }
  // length of a step in samples: even steps are lengthened and odd ones shortened by the swing, the pair always adds up
  double stepLen(int s) const { double d = baseLen(), sw = swing / 100.0; return (s & 1) ? d * (1.0 - sw) : d * (1.0 + sw); }

  // fill: which hit replaces the pattern on this step. Returns true when the step is overridden (lvl 0 = silence).
  bool fillHit(int t, int s, int& lvl, int& pitch) const {
    lvl = 0; pitch = 0;
    switch (fillType & 3) {
      case 0:   // snare roll
        if (t == SNARE) { lvl = s < 14 ? 2 : 3; return true; }
        break;
      case 1: { // tom cascade
        static const int8_t p[6] = {7, 5, 3, 0, -3, -5};
        if (t == TOM) { lvl = 3; pitch = p[s - 10]; return true; }
        break;
      }
      case 2:   // two snares, two toms
        if (t == SNARE && s < 14) { lvl = s == 12 ? 2 : 3; return true; }
        if (t == TOM && s >= 14) { lvl = 3; pitch = s == 14 ? 4 : -2; return true; }
        if (t == KICK && s == 12) { lvl = 2; return true; }
        break;
      default:  // build-up on the snare, clap at the end
        if (t == SNARE && (s == 8 || s == 10 || s >= 12)) { lvl = s < 12 ? 2 : 3; return true; }
        if (t == CLAP && s == 15) { lvl = 3; return true; }
        break;
    }
    // everything else on the fill steps: the kick plays on, the hats and percussion drop out
    return t != KICK;
  }
  static int fillStart(int type) { static const int f[4] = {12, 10, 12, 8}; return f[type & 3]; }

  void fire() {
    int s = step;
    if (s == 0) {
      bars++;
      fillOn = false;
      int p = pend;
      if (p) { pend = 0; applyNow((p - 1) / 16, (p - 1) % 16); }
    }
    if (fillReq && !fillOn && s >= fillStart(fillType)) { fillOn = true; fillReq = 0; fillFrom = fillStart(fillType); }
    bool sh = (cur.flags & F_SHAKER) != 0, cg = (cur.flags & F_CONGA) != 0;
    for (int t = 0; t < NT; t++) {   // track order: the closed hat is before the open hat, so an open hat on the same step wins
      int lvl = cur.s[t][s], pitch = 0;
      if (fillOn && s >= fillFrom) { int fl, fp; if (fillHit(t, s, fl, fp)) { lvl = fl; pitch = fp; } }
      if (s == 0 && crashNext) { if (t == OHAT) lvl = 3; else if (t == KICK) lvl = 3; }
      if (lvl > 0 && audible(t)) { vo.hit(t, lvl, pitch, sh, cg); hits++; }
    }
    if (s == 0) crashNext = false;
    if (s == NS - 1 && fillOn) { crashNext = true; fillType = (fillType + 1) & 3; }
    lastStep = s;
    if (trace && traceN < traceCap) trace[traceN++] = {pos, s, nextAt};
    nextAt += stepLen(s);
    step = (s + 1) & (NS - 1);
  }

  void renderSeg(int16_t* out, int n) {
    for (int i = 0; i < n; i++) {
      for (int t = 0; t < NT; t++) tvS[t] += 0.004f * (trackGainCache[t] - tvS[t]);
      out[i] = softClip(vo.next(tvS) * gain);
    }
  }
  float trackGainCache[NT] = {0};

  // Renders n <= any number of samples; steps fire at their exact sample inside the call.
  void render(int16_t* out, int n) {
    if (stopReq) { stopReq = 0; playing = false; fillOn = false; fillReq = 0; lastStep = -1; step = 0; pend = 0; }
    if (startReq) { startReq = 0; playing = true; step = 0; nextAt = (double)pos; lastStep = -1; fillOn = false; crashNext = false; }
    int pv = prevTrack;
    if (pv >= 0) { prevTrack = -1; vo.hit(pv, prevLvl, 0, (cur.flags & F_SHAKER) != 0, (cur.flags & F_CONGA) != 0); }
    for (int t = 0; t < NT; t++) trackGainCache[t] = trackGain(t);
    int done = 0;
    while (done < n) {
      int upto = n;
      if (playing) {
        int64_t due = (int64_t)llround(nextAt) - (int64_t)(pos + (uint64_t)done);
        if (due <= 0) {
          uint64_t keep = pos; pos += (uint64_t)done; fire(); pos = keep;   // trace gets the exact sample
          continue;
        }
        if (due < (int64_t)(n - done)) upto = done + (int)due;
      }
      renderSeg(out + done, upto - done);
      done = upto;
    }
    pos += (uint64_t)n;
  }
};

}  // namespace dm
