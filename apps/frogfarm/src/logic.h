// frogfarm logic (no hardware): the board, merging, the coin economy, offline income, number formatting and the saved
// layout. Everything here is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace ff {

constexpr int COLS = 5, ROWS = 4, NCELL = COLS * ROWS;
constexpr int MAXLV = 12;                       // frog levels 1..12; 0 = empty cell
constexpr uint64_t MILLI = 1000;                // coins are kept in thousandths so slow income does not round away
constexpr uint64_t CAP_COINS = 900000000000000ull;   // 9e14 coins (x1000 still fits into 64 bits)
constexpr uint32_t OFFLINE_MAX_S = 8 * 3600;    // offline income is counted for at most 8 hours
constexpr int OFFLINE_PCT = 50;                 // and pays half of the live rate

// Income of one frog of level `lv`, in thousandths of a coin per second: 0.5 /s at level 1, x2.5 per level
// (two level-n frogs earn 2 x i(n) and the merged one earns 2.5 x i(n), so merging always pays).
inline uint64_t incomeMilli(int lv) {
  if (lv < 1 || lv > MAXLV) return 0;
  double v = 500.0;
  for (int i = 1; i < lv; i++) v *= 2.5;
  return (uint64_t)(v + 0.5);
}

// Price of the next level-1 frog after `bought` purchases: 10 coins, +12 % each time.
inline uint64_t buyPrice(uint32_t bought) {
  double v = 10.0 * pow(1.12, (double)bought);
  if (v > (double)CAP_COINS) return CAP_COINS;
  return (uint64_t)v;
}

// "1234" / "12.3K" / "4.56M" ... for counters; always short enough for a few characters.
inline void fmtNum(uint64_t v, char* out, int n) {
  static const char suf[] = {'K', 'M', 'B', 'T', 'Q'};
  if (v < 10000) { snprintf(out, n, "%u", (unsigned)v); return; }
  // integer truncation (no rounding), so 99.99K never turns into a 6-character "100.0K"
  uint64_t scale = 1; int k = -1;
  while (v / scale >= 1000 && k < 4) { scale *= 1000; k++; }
  if (k < 0) { scale = 1000; k = 0; }
  uint64_t whole = v / scale, rest = v % scale;
  if (whole >= 100) snprintf(out, n, "%u%c", (unsigned)whole, suf[k]);
  else if (whole >= 10) snprintf(out, n, "%u.%u%c", (unsigned)whole, (unsigned)(rest * 10 / scale), suf[k]);
  else snprintf(out, n, "%u.%02u%c", (unsigned)whole, (unsigned)(rest * 100 / scale), suf[k]);
}

// result of dropping a frog on a cell
enum Drop : uint8_t { D_NONE, D_MOVED, D_SWAPPED, D_MERGED };

struct Farm {
  uint8_t cell[NCELL] = {0};
  uint64_t milli = 0;          // coins x 1000
  uint32_t bought = 0;         // frogs bought so far (drives the price)
  uint32_t merges = 0;
  uint8_t best = 0;            // highest level ever reached
  uint32_t rem = 0;            // sub-millisecond leftover of the income integration

  uint64_t coins() const { return milli / MILLI; }
  uint64_t price() const { return buyPrice(bought); }
  uint64_t income() const { uint64_t s = 0; for (int i = 0; i < NCELL; i++) s += incomeMilli(cell[i]); return s; }   // milli/s
  int count() const { int n = 0; for (int i = 0; i < NCELL; i++) if (cell[i]) n++; return n; }
  int firstEmpty() const { for (int i = 0; i < NCELL; i++) if (!cell[i]) return i; return -1; }

  void add(uint64_t m) { milli = (milli > CAP_COINS * MILLI - m) ? CAP_COINS * MILLI : milli + m; }

  // advance the clock by dtMs: exact integer integration, nothing is lost to rounding
  uint64_t tick(uint32_t dtMs) {
    uint64_t inc = income();
    if (!inc || !dtMs) return 0;
    uint64_t t = (uint64_t)rem + inc * dtMs;
    uint64_t g = t / 1000; rem = (uint32_t)(t % 1000);
    add(g);
    return g;
  }

  bool canBuy() const { return firstEmpty() >= 0 && milli >= price() * MILLI; }
  bool buy(int at) {
    if (at < 0 || at >= NCELL || cell[at]) return false;
    uint64_t p = price() * MILLI;
    if (milli < p) return false;
    milli -= p; bought++; cell[at] = 1;
    if (best < 1) best = 1;
    return true;
  }

  bool canMerge(int a, int b) const {
    return a != b && a >= 0 && b >= 0 && a < NCELL && b < NCELL && cell[a] && cell[a] == cell[b] && cell[a] < MAXLV;
  }
  // pick up the frog on `from` and drop it on `to`: moves into an empty cell, merges an equal pair, else swaps
  Drop drop(int from, int to) {
    if (from < 0 || to < 0 || from >= NCELL || to >= NCELL || from == to || !cell[from]) return D_NONE;
    if (!cell[to]) { cell[to] = cell[from]; cell[from] = 0; return D_MOVED; }
    if (canMerge(from, to)) {
      cell[to]++; cell[from] = 0; merges++;
      if (cell[to] > best) best = cell[to];
      return D_MERGED;
    }
    uint8_t t = cell[to]; cell[to] = cell[from]; cell[from] = t;
    return D_SWAPPED;
  }
  // an equal pair somewhere on the board (for the hint); false if none
  bool findPair(int& a, int& b) const {
    for (int i = 0; i < NCELL; i++) for (int j = i + 1; j < NCELL; j++) if (canMerge(i, j)) { a = i; b = j; return true; }
    return false;
  }

  // coins earned while the device was off or in the launcher: half rate, at most 8 hours; returns the milli-coins added
  uint64_t offline(int64_t elapsedS) {
    if (elapsedS <= 0) return 0;
    if (elapsedS > OFFLINE_MAX_S) elapsedS = OFFLINE_MAX_S;
    uint64_t g = income() * (uint64_t)elapsedS * OFFLINE_PCT / 100;
    uint64_t before = milli; add(g);
    return milli - before;
  }
};

// ---- saved state ----
struct Settings { uint8_t lang = 1, sound = 1; };   // lang 0 = RU, 1 = EN (English by default, as in the other apps)

struct Saved {
  uint8_t ver = 1; Settings set;
  uint8_t cell[NCELL]; uint8_t best; uint32_t bought, merges;
  uint64_t milli; int64_t lastUnix;
};
inline bool valid(const Saved& s) {
  if (s.ver != 1 || s.set.lang > 1 || s.set.sound > 1 || s.best > MAXLV) return false;
  for (int i = 0; i < NCELL; i++) if (s.cell[i] > MAXLV) return false;
  if (s.milli > CAP_COINS * MILLI || s.bought > 100000) return false;
  return true;
}

}  // namespace ff
