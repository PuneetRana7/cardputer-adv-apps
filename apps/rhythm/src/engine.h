// rhythm engine: a chiptune sequencer (lead, bass, kick, snare, hat) that runs on the AUDIO SAMPLE CLOCK. The clock is
// the count of rendered samples; a step fires at the sample its ideal time rounds to, inside the chunk (the chunk is split
// there), so the music and the note chart (data.h / logic.h) share one exact timeline that does not depend on frames,
// loop() timing or the chunk size. Pure C++, no hardware: main.cpp pulls audio with render().
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "data.h"

namespace rh {

constexpr int FS = 32000;      // sample rate (Hz)
constexpr int CHUNK = 256;     // samples per render call (8 ms)
constexpr float TAU = 6.28318530718f;

enum Sfx : uint8_t { SFX_NONE, SFX_TAP, SFX_PERFECT, SFX_MISS, SFX_UI, SFX_OK, SFX_FAIL };

struct LeadEv { uint64_t at; int midi; };   // test hook: where a lead note actually started

inline float midiHz(int m) { return 440.0f * powf(2.0f, (m - 69) / 12.0f); }

struct Engine {
  // ---- control (main thread -> audio)
  volatile int startReq = 0;        // song index + 1, 0 = none
  volatile bool stopReq = false;
  volatile bool paused = false;
  volatile uint8_t sfxReq = 0;      // last requested effect (the newest wins)
  volatile uint8_t sfxLane = 0;
  volatile bool duckReq = false;    // a miss: the lead dips for a moment
  bool soundOn = true;
  // ---- transport
  bool playing = false;
  int song = 0;
  int step = 0;                     // next global step to fire (0..COUNTIN-1 = count-in)
  uint64_t pos = 0;                 // samples rendered since the start
  int totalSteps = 0;
  bool ended = false;
  // ---- test hook
  LeadEv* trace = nullptr; int traceN = 0, traceCap = 0;

  // ---- voices
  uint32_t rng = 2463534242u;
  uint32_t leadPh = 0, leadInc = 0; float leadEnv = 0, leadK = 1; float leadDuty = 0.5f; int leadRel = -1;
  uint32_t bassPh = 0, bassInc = 0; float bassEnv = 0;
  float kickT = 99, kickPh = 0, snT = 99, snPh = 0, hatEnv = 0, hatK = 0.99f, hatPrev = 0;
  float sfxT = 99, sfxF = 0, sfxLen = 0; int sfxKind = 0; float sfxPh = 0;
  float duck = 1;

  float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng >> 8) * (1.0f / 8388608.0f) - 1.0f; }
  double spStep() const { return (double)FS * 15.0 / SONGS[song].bpm; }
  uint64_t stepAt(int g) const { return (uint64_t)llround((double)g * spStep()); }
  static uint32_t incOf(float hz) { return (uint32_t)(hz * (4294967296.0f / FS)); }

  // seconds on the audio clock of the samples rendered so far (the caller subtracts the output latency)
  double clock() const { return (double)pos / FS; }

  void begin(int s) {
    song = s < 0 || s >= NSONGS ? 0 : s;
    step = 0; pos = 0; ended = false; playing = true;
    totalSteps = COUNTIN + songBars(SONGS[song]) * STEPS;
    leadEnv = bassEnv = hatEnv = 0; kickT = snT = 99; leadRel = -1; duck = 1;
    leadDuty = SONGS[song].duty;
  }

  void triggerLead(int midi, int relStep) {
    leadInc = incOf(midiHz(midi)); leadEnv = 1; leadRel = relStep;
    float held = (relStep - step) * (float)(spStep() / FS);
    leadK = expf(-1.0f / (FS * (held < 0.2f ? 0.25f : held) * 1.4f));
    if (trace && traceN < traceCap) trace[traceN++] = {pos, midi};
  }

  void fireStep(int g) {
    const Song& sg = SONGS[song];
    if (g < COUNTIN) {                       // count-in: four clicks
      if (g % 4 == 0) { hatEnv = 1; hatK = expf(-1.0f / (FS * 0.05f)); }
      return;
    }
    int s = g - COUNTIN, bar = s / STEPS, st = s % STEPS;
    if (leadRel >= 0 && s >= leadRel) { leadK = expf(-1.0f / (FS * 0.02f)); leadRel = -1; }
    if (bar >= songBars(sg)) { if (!ended) { ended = true; } return; }
    int sec = sg.order[bar / 4] - 'A', b = bar % 4;
    const char* mel = sg.mel[sec][b];
    char c = mel[st];
    if (c >= '1' && c <= '9') {              // note length: up to the next onset (max 3 steps), '-' holds on
      int len = 1, k = st + 1;
      if (k < STEPS && mel[k] == '-') { while (k < STEPS && mel[k] == '-') { k++; } len = k - st; }
      else { while (k < STEPS && mel[k] == '.' && len < 3) { k++; len++; } }
      triggerLead(melNote(sg, c), s + len);
    }
    char bc = BASS[sg.bassStyle][st];
    int bn = bassNote(sg, sg.chords[b], bc);
    if (bn) { bassInc = incOf(midiHz(bn)); bassEnv = 1; }
    const Drum& dr = DRUMS[sg.secDrum[sec]];
    if (dr.kick[st] == 'x') kickT = 0;
    if (dr.snare[st] == 'x') { snT = 0; }
    if (dr.hat[st] == 'x' || dr.hat[st] == 'o') { hatEnv = dr.hat[st] == 'o' ? 0.9f : 0.7f; hatK = expf(-1.0f / (FS * (dr.hat[st] == 'o' ? 0.09f : 0.022f))); }
  }

  void takeCommands() {
    if (stopReq) { stopReq = false; playing = false; leadEnv = bassEnv = 0; leadRel = -1; startReq = 0; }
    if (startReq) { int s = startReq - 1; startReq = 0; begin(s); }
    if (sfxReq) {
      sfxKind = sfxReq; sfxReq = 0; sfxT = 0; sfxPh = 0;
      static const float lanef[4] = {523.f, 659.f, 784.f, 1047.f};
      switch (sfxKind) {
        case SFX_TAP: sfxF = lanef[sfxLane & 3]; sfxLen = 0.03f; break;
        case SFX_PERFECT: sfxF = lanef[sfxLane & 3] * 2; sfxLen = 0.06f; break;
        case SFX_MISS: sfxF = 110; sfxLen = 0.12f; break;
        case SFX_UI: sfxF = 880; sfxLen = 0.03f; break;
        case SFX_OK: sfxF = 1175; sfxLen = 0.09f; break;
        case SFX_FAIL: sfxF = 130; sfxLen = 0.4f; break;
        default: sfxT = 99;
      }
    }
    if (duckReq) { duckReq = false; duck = 0.25f; }
  }

  // one sample of the voices
  inline float sample() {
    float o = 0;
    if (leadEnv > 0.0005f) {
      leadPh += leadInc;
      float sq = leadPh < (uint32_t)(leadDuty * 4294967296.0f) ? 1.0f : -1.0f;
      o += sq * leadEnv * 0.17f * duck;
      leadEnv *= leadK;
    }
    if (bassEnv > 0.0005f) {
      bassPh += bassInc;
      float tri = (float)(int32_t)((bassPh >> 24) ^ 0x80) * (1.0f / 128.0f);   // sawtooth -1..1
      tri = (tri < 0 ? -tri : tri) * 2 - 1;                                    // triangle
      o += tri * bassEnv * 0.30f;
      bassEnv *= 0.9998f;
    }
    if (kickT < 0.4f) {
      float f = 42 + 130 * expf(-kickT / 0.028f);
      kickPh += f * (TAU / FS);
      if (kickPh > TAU) kickPh -= TAU;
      o += sinf(kickPh) * expf(-kickT / 0.11f) * 0.55f;
      kickT += 1.0f / FS;
    }
    if (snT < 0.3f) {
      snPh += 190 * (TAU / FS); if (snPh > TAU) snPh -= TAU;
      float e = expf(-snT / 0.06f);
      o += (noise() * 0.22f + sinf(snPh) * 0.12f) * e;
      snT += 1.0f / FS;
    }
    if (hatEnv > 0.002f) {
      float n = noise(); float hp = n - hatPrev; hatPrev = n;
      o += hp * hatEnv * 0.11f;
      hatEnv *= hatK;
    }
    if (sfxT < sfxLen) {
      float e = 1.0f - sfxT / sfxLen;
      if (sfxKind == SFX_MISS || sfxKind == SFX_FAIL) {
        float f = sfxF * (1.0f - 0.4f * sfxT / sfxLen);
        sfxPh += f * (TAU / FS); if (sfxPh > TAU) sfxPh -= TAU;
        o += (sinf(sfxPh) + noise() * 0.2f) * e * 0.22f;
      } else {
        sfxPh += sfxF * (TAU / FS); if (sfxPh > TAU) sfxPh -= TAU;
        o += (sfxPh < 3.14159f ? 0.08f : -0.08f) * e * (sfxKind == SFX_TAP ? 0.7f : 1.0f);
      }
      sfxT += 1.0f / FS;
    }
    if (duck < 1) { duck += 1.0f / (FS * 0.35f); if (duck > 1) duck = 1; }
    return o;
  }

  // Renders n samples. Every step fires at its exact sample (the chunk is split there). Paused = silence and a frozen clock.
  void render(int16_t* out, int n) {
    takeCommands();
    if (paused) { memset(out, 0, sizeof(int16_t) * n); return; }
    int i = 0;
    while (i < n) {
      while (playing && !ended_all() && pos >= stepAt(step)) { fireStep(step); step++; }
      int len = n - i;
      if (playing && !ended_all()) { uint64_t nx = stepAt(step); if (nx > pos && (uint64_t)len > nx - pos) len = (int)(nx - pos); }
      for (int k = 0; k < len; k++) {
        float v = sample() * 1.25f;
        if (!soundOn) v = 0;
        if (v > 0.95f) v = 0.95f; else if (v < -0.95f) v = -0.95f;
        out[i + k] = (int16_t)(v * 30000.0f);
      }
      i += len;
      if (playing) pos += len;
    }
  }
  bool ended_all() const { return step >= totalSteps + 8; }
};

}  // namespace rh

namespace rh {

// Smooth audio clock for the main thread. The audio task advances `pos` in chunks of 8 ms; between two changes the clock is
// extended with the system time (at most one chunk) so a key press is stamped with ~1 ms precision, not 8 ms steps.
struct AudioClock {
  uint64_t lastPos = ~0ull; uint32_t lastMs = 0;
  double now(uint64_t pos, uint32_t ms, double latency) {
    if (pos != lastPos) { lastPos = pos; lastMs = ms; }
    double extra = (double)(uint32_t)(ms - lastMs) / 1000.0;
    if (extra > 0.012) extra = 0.012;
    return (double)pos / FS + extra - latency;
  }
};

}  // namespace rh
