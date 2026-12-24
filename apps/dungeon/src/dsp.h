// Dungeon synth DSP: two-operator FM voices, slow drone voices, echo, a long dark reverb and a master filter.
// Pure C++, no hardware, no samples. Own engine, written from scratch (see README: licence note).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace dg {

constexpr int FS = 32000;       // sample rate of the whole engine (Hz)
constexpr int CHUNK = 128;      // samples rendered per call (4 ms)
constexpr float TAU2 = 6.28318530718f;
constexpr float TURN_RAD = 4294967296.0f / TAU2;   // phase-modulation radians -> 32-bit phase

struct Rng {
  uint32_t s = 2463534242u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return (next() >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1..1
};

inline float sinTurn(uint32_t ph) {
  static float tab[513];
  static bool init = false;
  if (!init) { for (int i = 0; i <= 512; i++) tab[i] = sinf(TAU2 * i / 512.0f); init = true; }
  uint32_t i = ph >> 23;
  float fr = (float)((ph >> 7) & 0xFFFFu) * (1.0f / 65536.0f);
  return tab[i] + (tab[i + 1] - tab[i]) * fr;
}
inline uint32_t phaseInc(float hz) { return (uint32_t)(hz * (4294967296.0f / FS)); }
inline float midiHz(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }
inline float tauK(float seconds) { return expf(-1.0f / (seconds * FS)); }   // per-sample multiplier of an exponential with this time constant

// One sound. cr / mr: carrier and modulator frequency ratios. The modulation index starts at idx0 and moves toward idx1
// with time constant idxTau (down: a bell or a pluck, up: a horn or a choir swelling). fb: modulator self feedback.
// att in s (linear), dec = time constant toward sus, rel = time for -60 dB. vib: vibrato depth (fraction of pitch).
struct Preset {
  const char* en; const char* ru;
  float cr, mr, idx0, idx1, idxTau, fb, att, dec, sus, rel, vib, breath, level;
};
constexpr int NPRESETS = 8;
inline const Preset& preset(int i) {
  static const Preset P[NPRESETS] = {
    //  en          ru          cr   mr    idx0 idx1 tau   fb    att   dec   sus   rel  vib    breath level
    {"CRYPT PAD",  "СКЛЕП",     1.0f, 1.0f, 1.3f, 0.6f, 1.5f, 0.10f, 0.60f, 1.0f, 0.80f, 2.2f, 0.003f, 0.00f, 0.55f},
    {"TOWER BELL", "КОЛОКОЛ",   1.0f, 3.5f, 3.0f, 0.3f, 0.9f, 0.00f, 0.002f, 2.5f, 0.00f, 2.5f, 0.000f, 0.00f, 0.50f},
    {"PIPE ORGAN", "ОРГАН",     1.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.20f, 0.03f, 0.10f, 0.90f, 0.35f, 0.000f, 0.00f, 0.50f},
    {"MONKS",      "МОНАХИ",    1.0f, 1.0f, 0.3f, 1.1f, 1.2f, 0.15f, 0.90f, 1.2f, 0.80f, 2.0f, 0.006f, 0.08f, 0.50f},
    {"LUTE",       "ЛЮТНЯ",     1.0f, 2.0f, 2.2f, 0.15f, 0.12f, 0.00f, 0.002f, 1.4f, 0.00f, 0.5f, 0.000f, 0.00f, 0.55f},
    {"DARK HORN",  "РОГ",       1.0f, 1.0f, 0.5f, 2.2f, 0.25f, 0.35f, 0.06f, 0.3f, 0.85f, 0.5f, 0.004f, 0.00f, 0.45f},
    {"BONE FLUTE", "ФЛЕЙТА",    1.0f, 1.0f, 0.15f, 0.35f, 0.3f, 0.05f, 0.08f, 0.2f, 0.85f, 0.3f, 0.007f, 0.22f, 0.55f},
    {"GRIM",       "МРАК",      1.0f, 1.414f, 3.5f, 2.0f, 2.0f, 0.50f, 0.25f, 1.0f, 0.70f, 1.8f, 0.004f, 0.00f, 0.40f},
  };
  return P[i < 0 ? 0 : (i >= NPRESETS ? NPRESETS - 1 : i)];
}

// A melodic FM voice. tick() returns one sample, the envelope has no jumps: every stage starts from the current level.
struct Voice {
  enum Stage : uint8_t { S_ATT, S_DEC, S_REL };
  bool on = false, held = false;
  int id = -1;                 // key position, or -2 for an arpeggiator note
  int gate = -1;               // samples left until auto release (arpeggiator), -1 = no gate
  uint32_t age = 0;
  Stage stage = S_ATT;
  float env = 0, vel = 1, ie = 1;   // envelope, velocity, index envelope (1 -> 0)
  float hz = 0, nz = 0;
  uint32_t pc = 0, pm = 0;
  float mPrev = 0;
  const Preset* p = nullptr;
  float aInc = 0, kDec = 0, kRel = 0, kIdx = 0;

  void start(const Preset& pr, float freq, float v, int ident, uint32_t ageNow) {
    p = &pr; hz = freq; vel = v; id = ident; age = ageNow; on = true; held = true; stage = S_ATT; ie = 1; gate = -1;
    float att = pr.att < 0.002f ? 0.002f : pr.att;
    aInc = 1.0f / (att * FS);
    kDec = tauK(pr.dec); kRel = expf(-6.9078f / (pr.rel * FS)); kIdx = tauK(pr.idxTau);
  }
  void release() { if (on && stage != S_REL) { stage = S_REL; held = false; gate = -1; } }

  float tick(float lfo, Rng& rng) {
    if (!on) return 0;
    switch (stage) {
      case S_ATT: env += aInc; if (env >= 1.0f) { env = 1.0f; stage = S_DEC; } break;
      case S_DEC: env = p->sus + (env - p->sus) * kDec; if (p->sus < 1e-4f && env < 1e-4f) { on = false; env = 0; return 0; } break;
      case S_REL: env *= kRel; if (env < 1e-4f) { on = false; env = 0; return 0; } break;
    }
    ie *= kIdx;
    float idx = p->idx1 + (p->idx0 - p->idx1) * ie;
    float vm = 1.0f + p->vib * lfo;
    pc += phaseInc(hz * p->cr * vm);
    pm += phaseInc(hz * p->mr * vm);
    float m = sinTurn(pm + (uint32_t)(int32_t)(p->fb * mPrev * TURN_RAD));
    mPrev = m;
    float o = sinTurn(pc + (uint32_t)(int32_t)(idx * m * TURN_RAD));
    if (p->breath > 0) { nz = nz * 0.7f + rng.uni() * 0.3f; o += p->breath * nz * 2.0f; }
    return o * env * vel * p->level;
  }
};

// A drone voice: sustained, glides to a new pitch, fades in and out, its modulation index breathes slowly.
struct Drone {
  float hz = 0, hzTarget = 0, amp = 0, target = 0, lfoPh = 0, lfoInc = 0, level = 1, detune = 1;
  uint32_t pc = 0, pm = 0;
  float mPrev = 0;
  bool active() const { return amp > 1e-4f || target > 0; }
  float tick(float kAmp, float kGlide) {
    amp += (target - amp) * kAmp;
    if (amp < 1e-4f && target <= 0) { amp = 0; return 0; }
    hz += (hzTarget - hz) * kGlide;
    lfoPh += lfoInc; if (lfoPh > 1.0f) lfoPh -= 1.0f;
    float idx = 0.9f + 0.55f * sinTurn((uint32_t)(lfoPh * 4294967296.0f));
    pc += phaseInc(hz * detune);
    pm += phaseInc(hz * 2.0f * detune);
    float m = sinTurn(pm + (uint32_t)(int32_t)(0.2f * mPrev * TURN_RAD));
    mPrev = m;
    return sinTurn(pc + (uint32_t)(int32_t)(idx * m * TURN_RAD)) * amp * level;
  }
};

// Feedback echo with a darkening filter in the loop; the delay time glides when it changes (no click).
struct Echo {
  static constexpr int N = 16384;
  float buf[N];
  int w = 0; float cur = 8000, target = 8000, lp = 0, fb = 0.45f;
  Echo() { memset(buf, 0, sizeof buf); }
  void setDelay(float samples) { target = samples < 2000 ? 2000 : (samples > N - 8 ? (float)(N - 8) : samples); }
  float process(float in) {
    float d = target - cur; if (d > 0.05f) d = 0.05f; else if (d < -0.05f) d = -0.05f; cur += d;
    float rp = (float)w - cur; if (rp < 0) rp += N;
    int i0 = (int)rp; float fr = rp - i0; int i1 = i0 + 1; if (i1 >= N) i1 -= N;
    float out = buf[i0] + (buf[i1] - buf[i0]) * fr;
    lp += (out - lp) * 0.35f;
    buf[w] = in + lp * fb;
    if (++w >= N) w = 0;
    return out;
  }
  void clear() { memset(buf, 0, sizeof buf); lp = 0; }
};

// A long dark reverb: four damped combs and two allpasses (Schroeder style, tuned for 32 kHz).
struct Reverb {
  static constexpr int NC = 4, NA = 2;
  static constexpr int CL[NC] = {811, 863, 929, 991};
  static constexpr int AL[NA] = {163, 401};
  float cb[NC][1000]; float ab[NA][410];
  int ci[NC] = {0, 0, 0, 0}, ai[NA] = {0, 0}; float cd[NC] = {0, 0, 0, 0};
  float fb = 0.90f, damp = 0.45f;
  Reverb() { clear(); }
  void clear() { memset(cb, 0, sizeof cb); memset(ab, 0, sizeof ab); for (int i = 0; i < NC; i++) { ci[i] = 0; cd[i] = 0; } ai[0] = ai[1] = 0; }
  float process(float in) {
    float x = in * 0.25f, s = 0;
    for (int k = 0; k < NC; k++) {
      float y = cb[k][ci[k]];
      cd[k] = y + (cd[k] - y) * damp;
      cb[k][ci[k]] = x + cd[k] * fb;
      if (++ci[k] >= CL[k]) ci[k] = 0;
      s += y;
    }
    for (int k = 0; k < NA; k++) {
      float b = ab[k][ai[k]];
      float y = -s + b;
      ab[k][ai[k]] = s + b * 0.5f;
      if (++ai[k] >= AL[k]) ai[k] = 0;
      s = y;
    }
    return s;
  }
};
constexpr int Reverb::CL[];
constexpr int Reverb::AL[];

}  // namespace dg
