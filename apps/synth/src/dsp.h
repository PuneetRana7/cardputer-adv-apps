// Sound engine core: oscillators, ADSR, polyphonic voices, drums, filter. Pure C++, no hardware.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace sy {

constexpr int FS = 32000;      // sample rate of the whole engine (Hz)
constexpr int NV = 8;          // melodic voices
constexpr int CHUNK = 64;      // samples rendered per call (2 ms)
constexpr float TAU2 = 6.28318530718f;

enum Wave { SQUARE = 0, SAW = 1, SINE = 2, NOISE = 3, NWAVES = 4 };
inline const char* waveName(int w) { static const char* const n[NWAVES] = {"SQR", "SAW", "SIN", "NSE"}; return n[w & 3]; }

inline float midiHz(float m) { return 440.0f * exp2f((m - 69.0f) / 12.0f); }

struct Rng {
  uint32_t s = 2463534242u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return (next() >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1..1
  int below(int n) { return (int)(next() % (uint32_t)n); }
};

// sine by 512-point table with linear interpolation, phase is a 32-bit turn
inline float sinTurn(uint32_t ph) {
  static float tab[513];
  static bool init = false;
  if (!init) { for (int i = 0; i <= 512; i++) tab[i] = sinf(TAU2 * i / 512.0f); init = true; }
  uint32_t i = ph >> 23;
  float fr = (float)((ph >> 7) & 0xFFFFu) * (1.0f / 65536.0f);
  return tab[i] + (tab[i + 1] - tab[i]) * fr;
}

inline float polyBlep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}

inline uint32_t phaseInc(float hz) { return (uint32_t)(hz * (4294967296.0f / FS)); }

// One oscillator sample. `held` keeps the sample-and-hold value for NOISE (new value on each phase wrap).
inline float oscSample(int w, uint32_t ph, uint32_t inc, Rng& rng, float& held) {
  const float k = 2.3283064365e-10f;
  float t = ph * k, dt = inc * k;
  switch (w) {
    case SAW: return 2.0f * t - 1.0f - polyBlep(t, dt);
    case SQUARE: {
      float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
      return (t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(t2, dt);
    }
    case SINE: return sinTurn(ph);
    default:
      if (ph + inc < ph) held = rng.uni();
      return held;
  }
}

// Linear ADSR. Every stage moves by a bounded step per sample and note-on starts from the current level,
// so there are no jumps on attack, release or retrigger.
struct Adsr {
  enum St { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };
  St st = IDLE;
  float lv = 0, aS = 0, dS = 0, sus = 0.7f, rS = 0;
  Adsr() { set(0.004f, 0.08f, 0.7f, 0.12f); }
  void set(float a, float d, float s, float r) {
    aS = 1.0f / (a * FS); dS = (1.0f - s) / (d * FS); sus = s; rS = 1.0f / (r * FS);
  }
  void on() { st = ATTACK; }
  void off() { if (st != IDLE) st = RELEASE; }
  float next() {
    switch (st) {
      case ATTACK: lv += aS; if (lv >= 1.0f) { lv = 1.0f; st = DECAY; } break;
      case DECAY: lv -= dS; if (lv <= sus) { lv = sus; st = SUSTAIN; } break;
      case RELEASE: lv -= rS; if (lv <= 0.0f) { lv = 0.0f; st = IDLE; } break;
      default: break;
    }
    return lv;
  }
};

struct Voice {
  int key = -1;
  bool gate = false;
  float midi = 60, vel = 1;
  uint32_t ph = 0, age = 0;
  float held = 0;
  int wave = SQUARE;
  Adsr env;
  bool active() const { return env.st != Adsr::IDLE; }
};

// Drum voices: kick (sine sweep), snare (noise + tone), hat (high-passed noise).
struct Drums {
  float kE = 0, kF = 0, sE = 0, tE = 0, hE = 0, hPrev = 0;
  uint32_t kPh = 0, tPh = 0;
  Rng rng;
  static constexpr float kD = 0.99984f, kFD = 0.9990f;   // kick amp / pitch decay per sample
  void hit(int d) {
    if (d == 0) { kE = 1; kF = 1; }
    else if (d == 1) { sE = 1; tE = 1; }
    else if (d == 2) { hE = 1; }
  }
  float next() {
    float o = 0;
    if (kE > 0.0005f) {
      kPh += phaseInc(42.0f + 120.0f * kF);
      o += sinTurn(kPh) * kE * 0.9f;
      kE *= kD; kF *= kFD;
    }
    if (sE > 0.0005f) {
      o += rng.uni() * sE * 0.45f + sinTurn(tPh += phaseInc(185.0f)) * tE * 0.35f;
      sE *= 0.9993f; tE *= 0.9985f;
    }
    if (hE > 0.0005f) {
      float n = rng.uni();
      o += (n - hPrev) * hE * 0.22f;
      hPrev = n; hE *= 0.9980f;
    }
    return o;
  }
};

struct Synth {
  Voice v[NV];
  int wave = SQUARE;
  float volume = 0.6f;
  float vibCents = 0;          // vibrato depth in cents (0 = off)
  float cutoff = 0;            // low-pass cutoff in Hz (0 = open)
  Adsr proto;                  // envelope settings copied into new voices
  Drums drums;
  Rng rng;
  uint32_t clock = 0;
  float vibPh = 0, lpY = 0;

  int noteOn(int key, float midi, float vel = 1.0f) {
    int best = -1;
    for (int i = 0; i < NV; i++) if (!v[i].active()) { best = i; break; }
    if (best < 0) {   // steal: quietest releasing voice, else the oldest
      float lo = 9; for (int i = 0; i < NV; i++) if (!v[i].gate && v[i].env.lv < lo) { lo = v[i].env.lv; best = i; }
      if (best < 0) { uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < NV; i++) if (v[i].age < o) { o = v[i].age; best = i; } }
    }
    Voice& x = v[best];
    Adsr keep = proto; keep.lv = x.env.lv;   // continue from the current level: no jump when a voice is stolen
    x.env = keep;
    x.key = key; x.midi = midi; x.vel = vel; x.wave = wave; x.gate = true; x.age = ++clock;
    x.env.on();
    return best;
  }
  void noteOff(int key) {
    for (int i = 0; i < NV; i++) if (v[i].key == key && v[i].gate) { v[i].gate = false; v[i].env.off(); }
  }
  void allOff() { for (int i = 0; i < NV; i++) if (v[i].gate) { v[i].gate = false; v[i].env.off(); } }
  int activeCount() const { int n = 0; for (int i = 0; i < NV; i++) n += v[i].active(); return n; }
  int gateCount() const { int n = 0; for (int i = 0; i < NV; i++) n += v[i].gate; return n; }

  // Renders n <= CHUNK samples.
  void render(int16_t* out, int n) {
    float mix[CHUNK];
    for (int i = 0; i < n; i++) mix[i] = 0;
    float mult = 1.0f;
    if (vibCents > 0.01f) {
      vibPh += TAU2 * 5.5f * n / FS; if (vibPh > TAU2) vibPh -= TAU2;
      mult = exp2f(vibCents * sinf(vibPh) / 1200.0f);
    }
    for (int k = 0; k < NV; k++) {
      Voice& x = v[k];
      if (!x.active()) continue;
      uint32_t inc = phaseInc(midiHz(x.midi) * mult);
      float g = 0.22f * x.vel;
      for (int i = 0; i < n; i++) {
        float e = x.env.next();
        mix[i] += oscSample(x.wave, x.ph, inc, rng, x.held) * e * g;
        x.ph += inc;
      }
    }
    float a = 1.0f;
    if (cutoff > 20.0f) a = 1.0f - expf(-TAU2 * cutoff / FS);
    for (int i = 0; i < n; i++) {
      float s = mix[i] + drums.next();
      if (a < 1.0f) { lpY += a * (s - lpY); s = lpY; } else lpY = s;
      s *= volume;
      float as = fabsf(s);
      if (as > 0.8f) { float c = 0.8f + 0.2f * tanhf((as - 0.8f) * 5.0f); s = s < 0 ? -c : c; }
      out[i] = (int16_t)(s * 32767.0f);
    }
  }
};

}  // namespace sy
