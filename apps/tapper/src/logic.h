// tapper logic (no hardware): tap value, the four upgrades and their prices, combo, critical hits, auto-tap, offline income,
// number formatting and the saved layout. Everything here is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace tp {

constexpr uint64_t CAP = 1000000000000000000ull;   // 1e18 coins
constexpr int NUP = 4;
enum Up : uint8_t { UP_POWER, UP_AUTO, UP_MULT, UP_CRIT };
constexpr uint32_t OFFLINE_MAX_S = 8 * 3600;
constexpr int OFFLINE_PCT = 50;
constexpr int COMBO_MAX = 40;
constexpr int CRIT_PCT_PER_LEVEL = 4, CRIT_FACTOR = 5;

// max level, base price and price growth of each upgrade
constexpr int MAXLV[NUP] = {60, 60, 15, 10};
constexpr double BASE[NUP] = {10, 40, 500, 150};
constexpr double GROWTH[NUP] = {1.5, 1.6, 6.0, 2.2};

inline uint64_t cost(int up, int lv) {
  if (up < 0 || up >= NUP) return CAP;
  double v = BASE[up] * pow(GROWTH[up], (double)lv);
  return v > (double)CAP ? CAP : (uint64_t)v;
}

// "1234" / "12.3K" / "4.56M" ... integer truncation (no rounding): 99.99K never turns into a 6-character "100.0K".
inline void fmtNum(uint64_t v, char* out, int n) {
  static const char suf[] = {'K', 'M', 'B', 'T', 'Q', 'E'};
  if (v < 10000) { snprintf(out, n, "%u", (unsigned)v); return; }
  uint64_t scale = 1; int k = -1;
  while (v / scale >= 1000 && k < 5) { scale *= 1000; k++; }
  uint64_t whole = v / scale, rest = v % scale;
  if (whole >= 100) snprintf(out, n, "%u%c", (unsigned)whole, suf[k]);
  else if (whole >= 10) snprintf(out, n, "%u.%u%c", (unsigned)whole, (unsigned)(rest * 10 / scale), suf[k]);
  else snprintf(out, n, "%u.%02u%c", (unsigned)whole, (unsigned)(rest * 100 / scale), suf[k]);
}

// exactly uniform random numbers (as in the other apps): src returns 32 random bits
struct Rng {
  uint32_t (*src)() = nullptr;
  uint32_t below(uint32_t n) {
    if (n <= 1) return 0;
    uint32_t lim = (uint32_t)(0u - n) % n, r;
    do { r = src(); } while (r < lim);
    return r % n;
  }
};

struct TapResult { uint64_t gain = 0; bool crit = false; int combo = 0; };

struct Game {
  uint64_t coins = 0, total = 0;     // current coins, everything ever earned
  uint32_t taps = 0, crits = 0;
  uint8_t up[NUP] = {0};
  uint8_t combo = 0, bestCombo = 0;
  uint32_t sinceTap = 100000;        // ms since the last tap
  uint32_t comboAcc = 0;             // ms toward the next combo step down
  uint32_t autoAcc = 0;              // milli-taps toward the next auto tap
  Rng rng;

  // ---- derived values ----
  uint64_t base() const { return (uint64_t)(1 + up[UP_POWER]) << up[UP_MULT]; }               // coins per tap before combo and crit
  int comboPct() const { return 100 + combo * 3; }                                    // up to x2.2
  int critPct() const { return up[UP_CRIT] * CRIT_PCT_PER_LEVEL; }
  uint64_t perTap() const { return base() * comboPct() / 100; }
  int autoRate() const { return up[UP_AUTO]; }                                           // auto taps per second
  uint64_t perSecond() const { return (uint64_t)autoRate() * base(); }                // auto taps never crit and do not use the combo
  uint64_t price(int u) const { return up[u] >= MAXLV[u] ? 0 : cost(u, up[u]); }
  bool maxed(int u) const { return up[u] >= MAXLV[u]; }
  bool canBuy(int u) const { return u >= 0 && u < NUP && !maxed(u) && coins >= cost(u, up[u]); }

  void add(uint64_t v) {
    coins = (coins > CAP - v) ? CAP : coins + v;
    total = (total > CAP - v) ? CAP : total + v;
  }

  // ---- actions ----
  TapResult tap() {
    TapResult r;
    if (sinceTap < 600 && combo < COMBO_MAX) combo++;
    else if (sinceTap >= 600 && combo > 1) combo = combo / 2;    // a pause halves the combo (tick decays it too)
    if (combo == 0) combo = 1;
    sinceTap = 0; comboAcc = 0;
    if (combo > bestCombo) bestCombo = combo;
    r.crit = critPct() > 0 && (int)rng.below(100) < critPct();
    r.gain = perTap() * (r.crit ? CRIT_FACTOR : 1);
    r.combo = combo;
    add(r.gain); taps++; if (r.crit) crits++;
    return r;
  }
  bool buy(int u) {
    if (!canBuy(u)) return false;
    coins -= cost(u, up[u]); up[u]++;
    return true;
  }
  // advance by dtMs: combo decay and auto taps; returns how many auto taps fired
  int tick(uint32_t dtMs) {
    sinceTap = sinceTap > 0xFFFFFF00u - dtMs ? 0xFFFFFF00u : sinceTap + dtMs;
    if (combo && sinceTap > 900) {                                  // steps down every 80 ms after 0.9 s of rest
      comboAcc += dtMs;
      while (comboAcc >= 80 && combo) { comboAcc -= 80; combo--; }
      if (!combo) comboAcc = 0;
    }
    int n = 0;
    if (autoRate() > 0 && dtMs) {
      autoAcc += (uint32_t)autoRate() * dtMs;
      while (autoAcc >= 1000) { autoAcc -= 1000; n++; add(base()); }
    }
    return n;
  }
  // while the device was off: auto taps at half rate, at most 8 hours; returns coins added
  uint64_t offline(int64_t elapsedS) {
    if (elapsedS <= 0 || autoRate() == 0) return 0;
    if (elapsedS > OFFLINE_MAX_S) elapsedS = OFFLINE_MAX_S;
    uint64_t g = perSecond() * (uint64_t)elapsedS * OFFLINE_PCT / 100;
    uint64_t b = coins; add(g);
    return coins - b;
  }
};

// ---- saved state ----
struct Settings { uint8_t lang = 1, sound = 1; };   // lang 0 = RU, 1 = EN (English by default, as in the other apps)

struct Saved {
  uint8_t ver = 1; Settings set; uint8_t up[NUP]; uint8_t bestCombo;
  uint64_t coins, total; uint32_t taps, crits; int64_t lastUnix;
};
inline bool valid(const Saved& s) {
  if (s.ver != 1 || s.set.lang > 1 || s.set.sound > 1 || s.bestCombo > COMBO_MAX) return false;
  for (int i = 0; i < NUP; i++) if (s.up[i] > MAXLV[i]) return false;
  return s.coins <= CAP && s.total <= CAP && s.coins <= s.total;
}

}  // namespace tp
