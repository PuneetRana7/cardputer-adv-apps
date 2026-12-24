// Drones & Noise: white / pink / brown noise, a drone of up to 4 layers (2 detuned oscillators each, slow pitch drift),
// a resonant low-pass filter moved by a slow LFO, a slow volume swell, and a sleep timer that fades out and stops.
// Pure C++, no hardware: the same code runs on the board, in the host tests and in the browser build.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace dn {

constexpr int FS = 32000;        // sample rate (Hz)
constexpr int CHUNK = 128;       // samples per render call on the device (4 ms)
constexpr int CTRL = 16;         // control rate: LFOs, filter coefficients and targets every 16 samples
constexpr int NLAYERS = 4;
constexpr int NWAVES = 3;        // sine, triangle, saw
constexpr int CUT_MAX = 20;      // cutoff steps 0..20
constexpr int NTIMERS = 4;       // off, 15, 30, 60 min
constexpr float PI_F = 3.14159265359f;
constexpr int SCOPE_N = 64;      // scope points (every 8th sample: 16 ms)

inline int timerMinutes(int i) { static const int m[NTIMERS] = {0, 15, 30, 60}; return m[i < 0 ? 0 : (i >= NTIMERS ? NTIMERS - 1 : i)]; }
constexpr uint32_t FADE_SAMPLES = 180u * FS;   // the last 3 minutes of a sleep timer fade out

// ---------- parameter mapping (all user values are small integers) ----------
inline float cutoffHz(int step) { return 60.0f * powf(200.0f, (float)step / CUT_MAX); }     // 60 Hz .. 12 kHz
inline float lfoHz(int step) { return 0.01f * powf(30.0f, (float)step / 10.0f); }          // 0.01 .. 0.3 Hz (100 s .. 3.3 s)
inline float lfoPeriod(int step) { return 1.0f / lfoHz(step); }
inline float midiHz(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }
inline const char* noteName(int n) {
  static const char* const nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return nm[((n % 12) + 12) % 12];
}

struct Layer {
  int8_t semi;    // interval above the root, 0..12 semitones
  int8_t oct;     // -2..+1
  uint8_t det;    // spread of the two oscillators, 0..40 cents
  uint8_t lvl;    // 0..10
};

struct Params {
  uint8_t white, pink, brown;   // noise levels 0..10
  uint8_t drone;                // drone bus level 0..10
  uint8_t root;                 // 0..11 (C..B)
  Layer L[NLAYERS];
  uint8_t cut, reso;            // cutoff step 0..20, resonance 0..10
  uint8_t lfoRate, lfoDepth;    // filter LFO: rate step 0..10, depth 0..10 (up to +-2 octaves)
  uint8_t swRate, swDepth;      // volume swell: rate step 0..10, depth 0..10 (dips to 20 %)
  uint8_t wave;                 // 0 sine, 1 triangle, 2 saw
};

inline bool validParams(const Params& p) {
  if (p.white > 10 || p.pink > 10 || p.brown > 10 || p.drone > 10 || p.root > 11) return false;
  for (auto& l : p.L) if (l.semi < 0 || l.semi > 12 || l.oct < -2 || l.oct > 1 || l.det > 40 || l.lvl > 10) return false;
  return p.cut <= CUT_MAX && p.reso <= 10 && p.lfoRate <= 10 && p.lfoDepth <= 10 && p.swRate <= 10 && p.swDepth <= 10 && p.wave < NWAVES;
}

struct Preset { const char* en; const char* ru; Params p; };
constexpr int NPRESETS = 6;
inline const Preset& preset(int i) {
  static const Preset P[NPRESETS] = {
    //                    W  P  B  drn root  layers {semi, oct, det, lvl} x4                               cut res lR lD sR sD wave
    {"OCEAN",   "ОКЕАН",  {0, 4, 9, 0, 2, {{0, -1, 6, 6}, {7, -1, 8, 4}, {12, -1, 5, 3}, {0, -2, 0, 0}}, 13, 1, 3, 4, 4, 8, 0}},
    {"RAIN",    "ДОЖДЬ",  {5, 8, 2, 0, 2, {{0, -1, 6, 6}, {7, -1, 8, 4}, {12, -1, 5, 3}, {0, -2, 0, 0}}, 17, 0, 2, 1, 6, 2, 0}},
    {"SPACE",   "КОСМОС", {0, 2, 0, 7, 9, {{0, -1, 10, 8}, {7, -1, 12, 6}, {12, 0, 8, 4}, {4, 0, 15, 3}}, 11, 6, 2, 7, 1, 3, 1}},
    {"DRONE A", "ДРОН А", {0, 0, 1, 8, 2, {{0, -2, 6, 9}, {7, -2, 10, 7}, {0, -1, 12, 6}, {7, -1, 7, 3}}, 9, 5, 3, 5, 0, 0, 2}},
    {"DRONE B", "ДРОН Б", {0, 1, 2, 8, 4, {{0, -2, 4, 9}, {3, -1, 9, 6}, {10, -1, 12, 5}, {7, 0, 20, 3}}, 8, 7, 4, 6, 2, 2, 2}},
    {"FAN",     "ВЕНТИЛЯТОР", {8, 3, 3, 0, 0, {{0, -1, 6, 0}, {7, -1, 8, 0}, {12, -1, 5, 0}, {0, -2, 0, 0}}, 15, 0, 0, 0, 0, 0, 0}},
  };
  return P[i < 0 ? 0 : (i >= NPRESETS ? NPRESETS - 1 : i)];
}

struct Rng {
  uint32_t s = 2463534242u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return (float)(next() >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1..1
};

inline float sinTurn(float ph) {   // ph in turns 0..1
  static float tab[513];
  static bool init = false;
  if (!init) { for (int i = 0; i <= 512; i++) tab[i] = sinf(2.0f * PI_F * i / 512.0f); init = true; }
  float x = ph * 512.0f; int i = (int)x; if (i < 0) i = 0; if (i > 511) i = 511;
  float fr = x - (float)i;
  return tab[i] + (tab[i + 1] - tab[i]) * fr;
}
// linear up to 0.6, then a smooth knee that never goes beyond +-1 (same slope at the knee: no edge)
inline float softClip(float y) {
  float a = fabsf(y);
  if (a <= 0.6f) return y;
  float t = (a - 0.6f) / 0.4f;
  a = 0.6f + 0.4f * t / (1.0f + t);
  return y < 0 ? -a : a;
}
inline float polyBlep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}

// ---------- noise colours, each normalised to about the same loudness ----------
struct Noise {
  Rng rng;
  float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, br = 0;
  // one sample of each colour from the same white source
  void tick(float& w, float& p, float& b) {
    float x = rng.uni();
    w = x * 0.5f;
    // pink: Paul Kellet's filter (-3 dB/octave)
    b0 = 0.99886f * b0 + x * 0.0555179f; b1 = 0.99332f * b1 + x * 0.0750759f; b2 = 0.96900f * b2 + x * 0.1538520f;
    b3 = 0.86650f * b3 + x * 0.3104856f; b4 = 0.55000f * b4 + x * 0.5329522f; b5 = -0.7616f * b5 - x * 0.0168980f;
    p = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + x * 0.5362f) * 0.162f;
    b6 = x * 0.115926f;
    // brown: leaky integrator (-6 dB/octave above ~100 Hz)
    br = (br + 0.02f * x) * (1.0f / 1.02f);
    b = br * 5.0f;
  }
};

// ---------- one drone layer: two oscillators spread by `det` cents, its own slow drift ----------
struct Osc {
  float ph = 0;
  float tick(float inc, int wave) {
    float o;
    switch (wave) {
      case 1: o = 4.0f * (ph < 0.5f ? ph : 1.0f - ph) - 1.0f; break;          // triangle
      case 2: o = 2.0f * ph - 1.0f - polyBlep(ph, inc); o *= 0.7f; break;    // saw (band-limited), a bit quieter
      default: o = sinTurn(ph); break;
    }
    ph += inc; if (ph >= 1.0f) ph -= 1.0f;
    return o;
  }
};

// ---------- resonant low-pass: topology-preserving state variable filter (stable at any setting) ----------
struct Svf {
  float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0;
  void set(float hz, float reso01) {
    if (hz > 0.45f * FS) hz = 0.45f * FS;
    if (hz < 20.0f) hz = 20.0f;
    float g = tanf(PI_F * hz / FS);
    float k = 2.0f - 1.9f * reso01;   // k = 1/Q: 2 (Q 0.5) .. 0.1 (Q 10)
    a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
  }
  float process(float x) {
    float v3 = x - ic2;
    float v1 = a1 * ic1 + a2 * v3;
    float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
    return v2;
  }
};

struct Engine {
  Params p = preset(0).p;
  int presetId = 0;
  int vol = 7;                   // master 0..10
  bool playing = false;
  int timerIdx = 0;              // 0 off, 1..3 = 15 / 30 / 60 min
  uint32_t timerLeft = 0;        // samples of playing left on the sleep timer
  bool slept = false;            // the timer ran out (screen says good night)

  // state
  Noise nz;
  Osc osc[NLAYERS][2];
  Svf flt;
  float hz[NLAYERS] = {0, 0, 0, 0};          // gliding layer pitch
  float drPh[NLAYERS] = {0, 0, 0, 0};        // drift LFO phases
  float lfoPh = 0.25f, swPh = 0.25f;         // start at the top of the wave: no sudden dip when you press play
  float gW = 0, gP = 0, gB = 0, gL[NLAYERS] = {0, 0, 0, 0}, gDrone = 0, gVol = 0, gate = 0;   // smoothed gains
  float cutNow = 1000, swellNow = 1, fadeNow = 1;
  int ctl = 0;
  float scope[SCOPE_N]; int scopeW = 0, scopeK = 0;
  float peak = 0;
  uint64_t samples = 0;

  Engine() {
    memset(scope, 0, sizeof scope);
    Rng r; r.s = 0x9E3779B9u;
    for (int l = 0; l < NLAYERS; l++) for (int k = 0; k < 2; k++) osc[l][k].ph = (r.uni() + 1.0f) * 0.5f * 0.999f;
    for (int l = 0; l < NLAYERS; l++) { drPh[l] = 0.17f * l; hz[l] = layerHz(l); }
  }

  // ---------- control ----------
  float layerHz(int l) const { const Layer& y = p.L[l]; return midiHz((float)(48 + p.root + y.semi + 12 * y.oct)); }
  void setPreset(int i) { presetId = (i % NPRESETS + NPRESETS) % NPRESETS; p = preset(presetId).p; }
  void setPlaying(bool on) { playing = on; slept = false; }
  void toggle() { setPlaying(!playing); }
  void setVol(int v) { vol = v < 0 ? 0 : (v > 10 ? 10 : v); }
  // off -> 15 -> 30 -> 60 -> off. A new time restarts the countdown and starts the sound.
  void cycleTimer() { setTimer((timerIdx + 1) % NTIMERS); }
  void setTimer(int idx) {
    timerIdx = (idx % NTIMERS + NTIMERS) % NTIMERS;
    timerLeft = (uint32_t)timerMinutes(timerIdx) * 60u * FS;
    if (timerIdx) setPlaying(true);
  }
  // gain of the sleep fade: 1 until the last 3 minutes, then down to 0 (squared: even loudness steps)
  float timerGain() const {
    if (!timerIdx) return 1.0f;
    if (timerLeft >= FADE_SAMPLES) return 1.0f;
    float x = (float)timerLeft / (float)FADE_SAMPLES;
    return x * x;
  }
  uint32_t timerSecondsLeft() const { return (timerLeft + FS - 1) / FS; }

  // ---------- audio ----------
  void control() {
    float k = 1.0f - expf(-(float)CTRL / (0.06f * FS));           // gains: 60 ms
    float kg = 1.0f - expf(-(float)CTRL / (0.25f * FS));          // play / stop gate: 250 ms
    float kp = 1.0f - expf(-(float)CTRL / (0.20f * FS));          // pitch glide: 200 ms
    gW += (p.white / 10.0f - gW) * k;
    gP += (p.pink / 10.0f - gP) * k;
    gB += (p.brown / 10.0f - gB) * k;
    gDrone += (p.drone / 10.0f - gDrone) * k;
    for (int l = 0; l < NLAYERS; l++) { gL[l] += (p.L[l].lvl / 10.0f - gL[l]) * k; hz[l] += (layerHz(l) - hz[l]) * kp; }
    float vt = powf(vol / 10.0f, 1.5f);
    gVol += (vt - gVol) * k;
    gate += ((playing ? 1.0f : 0.0f) - gate) * kg;
    if (!playing && gate < 1e-4f) gate = 0;
    // filter LFO: up to +-2 octaves around the cutoff
    lfoPh += lfoHz(p.lfoRate) * CTRL / FS; if (lfoPh >= 1.0f) lfoPh -= 1.0f;
    float oct = 2.0f * (p.lfoDepth / 10.0f) * sinTurn(lfoPh);
    float target = cutoffHz(p.cut) * powf(2.0f, oct);
    cutNow += (target - cutNow) * k;
    flt.set(cutNow, p.reso / 10.0f);
    // swell: volume rises and falls (waves)
    swPh += lfoHz(p.swRate) * CTRL / FS; if (swPh >= 1.0f) swPh -= 1.0f;
    float d = 0.8f * p.swDepth / 10.0f;
    swellNow = 1.0f - d * 0.5f * (1.0f - sinTurn(swPh));
    for (int l = 0; l < NLAYERS; l++) { drPh[l] += (0.031f + 0.013f * l) * CTRL / FS; if (drPh[l] >= 1.0f) drPh[l] -= 1.0f; }
    fadeNow = timerGain();
  }

  void render(int16_t* out, int n) {
    float pk = 0;
    for (int i = 0; i < n; i++) {
      if (ctl == 0) control();
      if (++ctl >= CTRL) ctl = 0;
      // sleep timer counts only while playing; at zero the sound has faded out and stops
      if (playing && timerIdx) {
        if (timerLeft > 0) timerLeft--;
        if (timerLeft == 0) { playing = false; timerIdx = 0; slept = true; gate = 0; }
      }
      float y = 0;
      if (gate > 0) {
        float w, pn, b;
        nz.tick(w, pn, b);
        float s = gW * w + gP * pn + gB * b;
        float dsum = 0;
        if (gDrone > 1e-4f) {
          for (int l = 0; l < NLAYERS; l++) {
            if (gL[l] < 1e-4f) continue;
            float drift = 1.0f + 0.0023f * sinTurn(drPh[l]);              // +-4 cents, slow
            float c = (float)p.L[l].det * 0.5f / 1200.0f * 0.693147f;     // half the spread, in ln units
            float f1 = hz[l] * drift * (1.0f + c), f2 = hz[l] * drift * (1.0f - c);
            float o = osc[l][0].tick(f1 / FS, p.wave) + osc[l][1].tick(f2 / FS, p.wave);
            dsum += o * 0.5f * gL[l];
          }
          s += dsum * gDrone * 0.6f;
        }
        y = flt.process(s) * swellNow * gVol * gate * fadeNow * 1.5f;
        y = softClip(y);
      }
      if (fabsf(y) > pk) pk = fabsf(y);
      if (++scopeK >= 8) { scopeK = 0; scope[scopeW] = y; scopeW = (scopeW + 1) % SCOPE_N; }
      out[i] = (int16_t)(y * 32000.0f);
      samples++;
    }
    peak = pk > peak * 0.92f ? pk : peak * 0.92f;
  }
  bool silent() const { return gate == 0; }
  int layersOn() const { int c = 0; if (p.drone == 0) return 0; for (auto& l : p.L) if (l.lvl) c++; return c; }
};

}  // namespace dn
