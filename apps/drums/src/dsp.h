// Drum synthesis: 8 voices (kick, snare, clap, closed hat, open hat, tom, rim/conga, cowbell/shaker), six kits and a mixer.
// Pure C++, no hardware, no samples: everything is computed (sine sweeps, filtered noise, a few oscillators).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace dm {

constexpr int FS = 32000;      // sample rate of the whole engine (Hz)
constexpr int CHUNK = 256;     // samples rendered per call (8 ms)
constexpr int NT = 8;          // tracks
constexpr int NS = 16;         // steps in a pattern
constexpr float TAU2 = 6.28318530718f;

enum Track { KICK = 0, SNARE, CLAP, CHAT, OHAT, TOM, RIM, COW };
inline const char* trackShort(int t, bool shaker, bool conga) {
  static const char* const n[NT] = {"BD", "SD", "CP", "CH", "OH", "TM", "RM", "CB"};
  if (t == RIM && conga) return "CG";
  if (t == COW && shaker) return "SH";
  return n[t & 7];
}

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
inline float decayK(float seconds) { return expf(-1.0f / (seconds * FS)); }   // per-sample multiplier

// A kit is a set of numbers; the same voices sound different with each of them.
struct Kit {
  const char* name;
  float kf0, kf1, kSweep, kDec, kClick, kDrive;   // kick: start / end Hz, pitch decay s, amp decay s, click, drive
  float sTone, sNoise, sDec, sBody;               // snare: tone Hz, noise level, decay s, tone level
  float cDec, cLevel;                             // clap tail decay s, level
  float chDec, ohDec, hMetal, hNoise;             // hats: decays, metallic (tonal) amount, noise amount
  float tomF, tomDec;                             // tom base Hz, decay s
  float rimF, congaF;                             // rim click Hz, conga Hz
  float cowA, cowB;                               // cowbell Hz
  float shkDec;                                   // shaker decay s
  int crush;                                      // 0 = clean, else bit depth and half sample rate (lo-fi)
  float tone;                                     // output low-pass 0..1 (1 = open)
};

enum KitId { KPUNCH = 0, KDEEP, KACOUSTIC, KBOOM, KLOFI, KJAZZ, NKITS };
inline const Kit& kit(int id) {
  static const Kit K[NKITS] = {
    // name   kf0  kf1  sw    dec   click drive   sTone nz   sDec  body   cDec  cLvl  chDec ohDec hMet hNz   tomF  tomDec rim   cga   cowA cowB shk  crush tone
    {"punch", 160,  48, 0.030f, 0.30f, 0.30f, 1.6f, 190, 0.55f, 0.16f, 0.45f, 0.12f, 0.8f, 0.035f, 0.30f, 0.35f, 0.7f, 130, 0.22f, 1700, 330, 560, 845, 0.05f, 0, 1.0f},
    {"deep",  130,  38, 0.060f, 0.50f, 0.10f, 1.3f, 175, 0.40f, 0.22f, 0.55f, 0.16f, 0.8f, 0.040f, 0.35f, 0.15f, 0.9f, 100, 0.35f, 1500, 300, 540, 800, 0.06f, 0, 1.0f},
    {"acou", 130,  52, 0.020f, 0.20f, 0.45f, 1.2f, 200, 0.75f, 0.20f, 0.35f, 0.10f, 0.6f, 0.045f, 0.40f, 0.25f, 0.8f, 110, 0.28f, 1850, 340, 600, 900, 0.07f, 0, 1.0f},
    {"boom", 140,  45, 0.025f, 0.34f, 0.35f, 1.8f, 180, 0.65f, 0.13f, 0.55f, 0.11f, 0.8f, 0.030f, 0.22f, 0.20f, 0.9f, 120, 0.20f, 1900, 320, 560, 830, 0.05f, 0, 1.0f},
    {"lofi", 120,  50, 0.030f, 0.26f, 0.15f, 1.5f, 170, 0.50f, 0.15f, 0.55f, 0.13f, 0.7f, 0.040f, 0.25f, 0.10f, 0.8f, 105, 0.25f, 1500, 300, 500, 760, 0.06f, 6, 0.30f},
    {"jazz", 110,  55, 0.020f, 0.16f, 0.15f, 1.1f, 210, 0.55f, 0.12f, 0.25f, 0.08f, 0.5f, 0.060f, 0.45f, 0.70f, 0.3f, 120, 0.30f, 1800, 360, 600, 900, 0.09f, 0, 0.80f},
  };
  return K[(unsigned)id < NKITS ? id : 0];
}

constexpr float LV[4] = {0.0f, 0.38f, 0.78f, 1.0f};   // step level -> velocity (off, ghost, normal, accent)

struct Voices {
  const Kit* k = &kit(KPUNCH);
  Rng rng;
  // kick
  float kE = 0, kF = 0, kC = 0, kV = 0; uint32_t kPh = 0;
  // snare
  float sE = 0, sT = 0, sV = 0; uint32_t sPh1 = 0, sPh2 = 0; float sPrev = 0;
  // clap
  float cB = 0, cT = 0, cV = 0; int cN = -1; float cL1 = 0, cL2 = 0;
  // hats (closed and open share the noise / metal source)
  float hE = 0, oE = 0, hV = 0, oV = 0, hPrev = 0, oFast = 0; uint32_t m1 = 0, m2 = 0, m3 = 0;
  // tom
  float tE = 0, tF = 0, tV = 0; uint32_t tPh = 0; float tBase = 130;
  // rim / conga
  float rE = 0, rF = 0, rV = 0; uint32_t rPh = 0, rPh2 = 0; bool conga = false; float rBase = 330; float rClick = 0;
  // cowbell / shaker
  float bE = 0, bV = 0, bPrev = 0, bRise = 0; uint32_t b1 = 0, b2 = 0; bool shaker = false; float bL = 0;
  // output stage
  float lp = 0, hold = 0; int holdN = 0;

  void setKit(int id) { k = &kit(id); }

  void hit(int t, int lvl, int pitch = 0, bool sh = false, bool cg = false) {
    if (lvl <= 0 || lvl > 3) return;
    float v = LV[lvl];
    switch (t) {
      case KICK: kE = 1; kF = 1; kC = 1; kV = v; break;
      case SNARE: sE = 1; sT = 1; sV = v; break;
      case CLAP: cN = 0; cB = 0; cT = 0; cV = v; break;
      case CHAT: hE = 1; hV = v; oFast = 1; break;           // a closed hat chokes the open one
      case OHAT: oE = 1; oV = v; oFast = 0; break;
      case TOM: tE = 1; tF = 1; tV = v; tBase = k->tomF * exp2f(pitch / 12.0f); break;
      case RIM: conga = cg; rE = 1; rF = 1; rV = v; rBase = k->congaF * exp2f((pitch + (lvl == 3 ? 4 : lvl == 1 ? -3 : 0)) / 12.0f); rClick = 1; break;
      case COW: shaker = sh; bE = 1; bV = v; bRise = 0; break;
      default: break;
    }
  }

  // one mono sample, all 8 voices summed (per-track gain comes in tv[])
  float next(const float* tv) {
    const Kit& K = *k;
    float o = 0;
    if (kE > 0.0004f) {
      kPh += phaseInc(K.kf1 + (K.kf0 - K.kf1) * kF);
      float s = sinTurn(kPh);
      s = tanhf(s * K.kDrive) * (1.0f / tanhf(K.kDrive));
      float c = kC > 0.002f ? rng.uni() * kC * K.kClick : 0;
      o += (s * kE * 0.95f + c * 0.5f) * kV * tv[KICK];
      kE *= decayK(K.kDec); kF *= decayK(K.kSweep); kC *= 0.985f;
    }
    if (sE > 0.0004f) {
      float n = rng.uni();
      float hp = n - sPrev * 0.6f; sPrev = n;
      sPh1 += phaseInc(K.sTone); sPh2 += phaseInc(K.sTone * 1.78f);
      float tone = (sinTurn(sPh1) * 0.7f + sinTurn(sPh2) * 0.3f) * sT * K.sBody;
      o += (hp * sE * K.sNoise * 0.8f + tone * 0.55f) * sV * tv[SNARE];
      sE *= decayK(K.sDec); sT *= decayK(K.sDec * 0.45f);
    }
    if (cN >= 0) {
      if (cN == 0 || cN == 352 || cN == 704) cB = 1;
      if (cN == 1056) cT = 1;
      float n = rng.uni();
      cL1 += 0.50f * (n - cL1); cL2 += 0.10f * (cL1 - cL2);
      float bp = (cL1 - cL2) * 2.2f;
      o += bp * (cB * 0.7f + cT * 0.6f * K.cLevel) * cV * tv[CLAP];
      cB *= 0.9895f; cT *= decayK(K.cDec);
      cN++;
      if (cN > 1056 && cT < 0.0005f) cN = -1;
    }
    if (hE > 0.0004f || oE > 0.0004f) {
      float n = rng.uni();
      m1 += phaseInc(6130); m2 += phaseInc(8470); m3 += phaseInc(11230);
      float metal = ((m1 >> 31) ? 1.0f : -1.0f) * 0.35f + ((m2 >> 31) ? 1.0f : -1.0f) * 0.35f + ((m3 >> 31) ? 1.0f : -1.0f) * 0.3f;
      float hp = n - hPrev; hPrev = n;
      float src = hp * K.hNoise + metal * K.hMetal * 0.6f;
      if (hE > 0.0004f) { o += src * hE * 0.20f * hV * tv[CHAT]; hE *= decayK(K.chDec); }
      if (oE > 0.0004f) {
        o += src * oE * 0.20f * oV * tv[OHAT];
        oE *= oFast > 0.5f ? 0.9f : decayK(K.ohDec);   // choked by a closed hat: quick fade
      }
    }
    if (tE > 0.0004f) {
      tPh += phaseInc(tBase * (1.0f + 0.9f * tF));
      o += sinTurn(tPh) * tE * 0.8f * tV * tv[TOM];
      tE *= decayK(K.tomDec); tF *= decayK(0.030f);
    }
    if (rE > 0.0004f) {
      if (conga) {
        rPh += phaseInc(rBase * (1.0f + 0.25f * rF));
        float s = sinTurn(rPh) * 0.8f + rng.uni() * rClick * 0.25f;
        o += s * rE * rV * tv[RIM];
        rE *= decayK(0.11f); rF *= decayK(0.020f); rClick *= 0.97f;
      } else {
        rPh += phaseInc(K.rimF); rPh2 += phaseInc(K.rimF * 0.27f);
        float s = sinTurn(rPh) * 0.55f + sinTurn(rPh2) * 0.45f + rng.uni() * rClick * 0.3f;
        o += s * rE * 0.8f * rV * tv[RIM];
        rE *= decayK(0.016f); rClick *= 0.94f;
      }
    }
    if (bE > 0.0004f) {
      if (shaker) {
        float n = rng.uni();
        float hp = n - bPrev * 0.8f; bPrev = n;
        if (bRise < 1.0f) bRise += 1.0f / (0.012f * FS);
        o += hp * bE * (bRise > 1 ? 1 : bRise) * 0.30f * bV * tv[COW];
        bE *= decayK(K.shkDec);
      } else {
        b1 += phaseInc(K.cowA); b2 += phaseInc(K.cowB);
        float q = ((b1 >> 31) ? 1.0f : -1.0f) * 0.5f + ((b2 >> 31) ? 1.0f : -1.0f) * 0.5f;
        bL += 0.45f * (q - bL);
        o += bL * bE * 0.32f * bV * tv[COW];
        bE *= decayK(0.075f);
      }
    }
    if (K.crush) {
      if (holdN++ & 1) o = hold; else hold = o;
      float lv = (float)(1 << (K.crush - 1));
      o = floorf(o * lv + 0.5f) / lv;
    }
    if (K.tone < 0.999f) { lp += K.tone * (o - lp); o = lp; }
    return o;
  }
};

inline int16_t softClip(float s) {
  float as = fabsf(s);
  if (as > 0.7f) { float c = 0.7f + 0.3f * tanhf((as - 0.7f) * 3.3f); s = s < 0 ? -c : c; }
  if (s > 1.0f) s = 1.0f; else if (s < -1.0f) s = -1.0f;
  return (int16_t)(s * 32000.0f);
}

}  // namespace dm
