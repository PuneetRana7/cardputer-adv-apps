// Slot machine rules and animation state. No Arduino dependencies, so it is unit-tested on the host.
// 3 reels x 3 visible rows, 5 paylines, play money only.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace sl {

struct Rng {
  uint32_t s = 2463534242u;
  void seed(uint32_t v) { s = v ? v : 1u; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  uint32_t below(uint32_t n) { return n ? (uint32_t)(((uint64_t)next() * n) >> 32) : 0; }
};

enum Sym { CHERRY, LEMON, ORANGE, PLUM, BELL, BAR, SEVEN, NSYM };
constexpr int STRIP = 24;
// Same strip on every reel: 5 cherry, 5 lemon, 4 orange, 4 plum, 3 bell, 2 bar, 1 seven.
static const uint8_t STRIPS[STRIP] = {
  SEVEN, CHERRY, LEMON, ORANGE, CHERRY, PLUM, LEMON, BELL, CHERRY, ORANGE, LEMON, BAR,
  CHERRY, PLUM, ORANGE, LEMON, BELL, CHERRY, PLUM, BAR, LEMON, ORANGE, BELL, PLUM};

// Pay table, multiplier of the stake on one line.
static const int PAY3[NSYM] = {10, 12, 20, 30, 60, 150, 500};  // three of a kind
constexpr int PAY_CHERRY1 = 1;  // a cherry on the left reel
constexpr int PAY_CHERRY2 = 3;  // two cherries from the left
constexpr int JACKPOT_MULT = 500;

constexpr int NBETS = 3;
static const int BETS[NBETS] = {1, 5, 10};
constexpr int NLINES = 5;
// row (0 top, 1 middle, 2 bottom) of each reel on each payline
static const uint8_t LINES[NLINES][3] = {{1, 1, 1}, {0, 0, 0}, {2, 2, 2}, {0, 1, 2}, {2, 1, 0}};

inline int linesFor(int bet) { return bet <= 1 ? 1 : NLINES; }
inline int stakeFor(int bet) { return bet <= 1 ? bet : bet / NLINES; }

inline Sym symAt(int reelStop, int row) {  // row 0..2 around the stop (0 = above the middle line)
  int i = ((reelStop + row - 1) % STRIP + STRIP) % STRIP;
  return (Sym)STRIPS[i];
}

// Multiplier of one line given its three symbols.
inline int lineMult(Sym a, Sym b, Sym c) {
  if (a == b && b == c) return PAY3[a];
  if (a == CHERRY && b == CHERRY) return PAY_CHERRY2;
  if (a == CHERRY) return PAY_CHERRY1;
  return 0;
}

struct Outcome {
  int win = 0;           // coins won in total
  uint8_t hit = 0;       // bit mask of winning lines
  bool jackpot = false;  // three sevens on a line
};

inline Outcome evaluate(const int stop[3], int bet) {
  Outcome o;
  int n = linesFor(bet), stake = stakeFor(bet);
  for (int l = 0; l < n; l++) {
    Sym a = symAt(stop[0], LINES[l][0]), b = symAt(stop[1], LINES[l][1]), c = symAt(stop[2], LINES[l][2]);
    int m = lineMult(a, b, c);
    if (m) {
      o.win += m * stake; o.hit |= 1 << l;
      if (a == SEVEN && b == SEVEN && c == SEVEN) o.jackpot = true;
    }
  }
  return o;
}

// Exact RTP over all stop combinations for a bet (returns return/stake).
inline double exactRtp(int bet) {
  double total = 0;
  for (int a = 0; a < STRIP; a++)
    for (int b = 0; b < STRIP; b++)
      for (int c = 0; c < STRIP; c++) {
        int st[3] = {a, b, c};
        total += evaluate(st, bet).win;
      }
  return total / ((double)STRIP * STRIP * STRIP * bet);
}

// Daily bonus: only when the purse is empty and today is a new day.
constexpr uint32_t BONUS_COINS = 50;
constexpr uint32_t START_COINS = 100;
constexpr uint32_t MAX_COINS = 999999;
inline bool bonusAvailable(uint32_t coins, uint32_t today, uint32_t lastBonusDay) {
  return coins == 0 && today != lastBonusDay;
}

struct Machine {
  enum State { IDLE, SPIN };
  uint32_t coins = START_COINS;
  uint32_t lastBonusDay = 0;
  int betIdx = 0;
  State st = IDLE;
  int stop[3] = {0, 8, 16};
  float pos[3] = {0, 8, 16};     // reel position in strip units (float while spinning)
  float start[3] = {0, 0, 0}, total[3] = {0, 0, 0}, dur[3] = {1, 1, 1};
  float t = 0;
  Outcome out;
  int lastWin = 0;
  float flash = 0;               // time since the result appeared
  Rng rng;
  // events for the sound layer, cleared by the caller
  bool evStart = false, evStop[3] = {false, false, false}, evWin = false, evJackpot = false, evBonus = false;
  int tickReel = -1;             // the last reel that crossed a symbol this frame (-1 none)
  int lastCell[3] = {0, 8, 16};

  int bet() const { return BETS[betIdx]; }
  bool canSpin() const { return st == IDLE && coins >= (uint32_t)bet(); }

  void betUp() { if (st != IDLE) return; if (betIdx < NBETS - 1) betIdx++; }
  void betDown() { if (st != IDLE) return; if (betIdx > 0) betIdx--; }
  void clampBet() { while (betIdx > 0 && coins < (uint32_t)BETS[betIdx]) betIdx--; }

  bool spin() {
    if (!canSpin()) return false;
    coins -= bet();
    for (int i = 0; i < 3; i++) stop[i] = (int)rng.below(STRIP);
    out = evaluate(stop, bet());
    for (int i = 0; i < 3; i++) {
      start[i] = (float)((int)lroundf(pos[i]) % STRIP);
      int delta = ((stop[i] - (int)start[i]) % STRIP + STRIP) % STRIP;
      total[i] = 12.f + 8.f * i + delta;
      dur[i] = 1.2f + 0.55f * i;
      lastCell[i] = (int)start[i];
    }
    st = SPIN; t = 0; flash = 0; lastWin = 0; evStart = true;
    return true;
  }

  // Finish at once (a key pressed during the spin).
  void skip() { if (st == SPIN) { for (int i = 0; i < 3; i++) dur[i] = 0.01f; } }

  void finish() {
    st = IDLE;
    for (int i = 0; i < 3; i++) pos[i] = (float)stop[i];
    lastWin = out.win; flash = 0;
    if (out.win) { coins += out.win; if (coins > MAX_COINS) coins = MAX_COINS; evWin = true; evJackpot = out.jackpot; }
    clampBet();
  }

  static float easeOut(float x) { float u = 1.f - x; return 1.f - u * u * u; }

  void update(float dt) {
    tickReel = -1;
    if (st == SPIN) {
      t += dt;
      bool done = true;
      for (int i = 0; i < 3; i++) {
        float k = t / dur[i];
        if (k >= 1.f) {
          if (pos[i] != (float)stop[i]) { pos[i] = (float)stop[i]; evStop[i] = true; }
        } else {
          pos[i] = start[i] + total[i] * easeOut(k);
          done = false;
        }
        int cell = (int)floorf(pos[i]);
        if (cell != lastCell[i]) { lastCell[i] = cell; tickReel = i; }
      }
      if (done) finish();
    } else {
      flash += dt;
    }
  }

  // Try to give the daily bonus. today = day number from RTC (or a boot counter without RTC).
  bool tryBonus(uint32_t today) {
    if (st != IDLE || !bonusAvailable(coins, today, lastBonusDay)) return false;
    coins = BONUS_COINS; lastBonusDay = today; evBonus = true; betIdx = 0;
    return true;
  }
};

// Pure state saved in NVS (namespace "slots").
struct Saved { uint8_t ver, pad[3]; uint32_t coins, lastBonusDay, bootCount; };
inline Saved pack(const Machine& m, uint32_t boots) { Saved s{}; s.ver = 1; s.coins = m.coins; s.lastBonusDay = m.lastBonusDay; s.bootCount = boots; return s; }
inline bool unpack(const Saved& s, Machine& m, uint32_t& boots) {
  if (s.ver != 1) return false;
  m.coins = s.coins; m.lastBonusDay = s.lastBonusDay; boots = s.bootCount;
  return true;
}

}  // namespace sl
