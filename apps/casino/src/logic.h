// casino: wallet and the rules of seven games (slots, roulette, blackjack, dice, wheel of fortune, higher/lower, scratch card).
// No Arduino dependencies, so everything is unit-tested on the host. Play money only.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace cs {

struct Rng {
  uint32_t s = 2463534242u;
  void seed(uint32_t v) { s = v ? v : 1u; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  uint32_t below(uint32_t n) { return n ? (uint32_t)(((uint64_t)next() * n) >> 32) : 0; }
};

// num/den rounded at random, so the expected value is exact (keeps the RTP exact for any stake).
inline uint32_t payFrac(uint64_t num, uint32_t den, Rng& r) {
  uint64_t q = num / den, rem = num % den;
  if (rem && r.below(den) < rem) q++;
  return (uint32_t)q;
}

// sound / UI events collected by the app and played by the firmware
enum Ev : uint32_t { EV_UI = 1, EV_TICK = 2, EV_STOP = 4, EV_WIN = 8, EV_BIG = 16, EV_LOSE = 32, EV_CARD = 64, EV_BONUS = 128, EV_ERR = 256, EV_START = 512 };

// ---------------------------------------------------------------- wallet
constexpr uint32_t START_COINS = 1000, BONUS_COINS = 100, MAX_COINS = 999999;
constexpr int MIN_BET = 1, MAX_BET = 100;
constexpr int NLADDER = 14;
static const int LADDER[NLADDER] = {1, 2, 3, 5, 10, 15, 20, 25, 30, 40, 50, 60, 75, 100};

struct Wallet {
  uint32_t coins = START_COINS, peak = START_COINS, bigWin = 0, lastBonusDay = 0, rounds = 0, bonuses = 0;
  int bet = 10;

  void clampBet() {
    if (bet > MAX_BET) bet = MAX_BET;
    if ((uint32_t)bet > coins) bet = (int)coins;
    if (bet < MIN_BET) bet = MIN_BET;
  }
  void betUp() { for (int i = 0; i < NLADDER; i++) if (LADDER[i] > bet) { bet = LADDER[i]; break; } clampBet(); }
  void betDown() { for (int i = NLADDER - 1; i >= 0; i--) if (LADDER[i] < bet) { bet = LADDER[i]; break; } clampBet(); }
  bool canStake() const { return coins >= (uint32_t)bet && coins > 0; }
  bool take(uint32_t n) { if (coins < n) return false; coins -= n; rounds++; return true; }
  // pay a finished round: win is the whole payout (0 for a loss, the stake for a push)
  void give(uint32_t win, uint32_t stake) {
    coins += win; if (coins > MAX_COINS) coins = MAX_COINS;
    if (coins > peak) peak = coins;
    if (win > stake && win - stake > bigWin) bigWin = win - stake;
    clampBet();
  }
  bool bonusReady(uint32_t today) const { return coins == 0 && today != lastBonusDay; }
  bool tryBonus(uint32_t today) {
    if (!bonusReady(today)) return false;
    coins = BONUS_COINS; lastBonusDay = today; bonuses++; if (coins > peak) peak = coins;
    clampBet();
    return true;
  }
};

// ---------------------------------------------------------------- 1. slots (3 reels, 5 lines, from apps/slots)
enum Sym { CHERRY, LEMON, ORANGE, PLUM, BELL, BAR, SEVEN, NSYM };
constexpr int STRIP = 24;
static const uint8_t STRIPS[STRIP] = {
  SEVEN, CHERRY, LEMON, ORANGE, CHERRY, PLUM, LEMON, BELL, CHERRY, ORANGE, LEMON, BAR,
  CHERRY, PLUM, ORANGE, LEMON, BELL, CHERRY, PLUM, BAR, LEMON, ORANGE, BELL, PLUM};
static const int PAY3[NSYM] = {10, 12, 20, 30, 60, 150, 500};
constexpr int PAY_CHERRY1 = 1, PAY_CHERRY2 = 3, JACKPOT_MULT = 500;
constexpr int NLINES = 5;
static const uint8_t LINES[NLINES][3] = {{1, 1, 1}, {0, 0, 0}, {2, 2, 2}, {0, 1, 2}, {2, 1, 0}};

inline Sym symAt(int reelStop, int row) { int i = ((reelStop + row - 1) % STRIP + STRIP) % STRIP; return (Sym)STRIPS[i]; }
inline int lineMult(Sym a, Sym b, Sym c) {
  if (a == b && b == c) return PAY3[a];
  if (a == CHERRY && b == CHERRY) return PAY_CHERRY2;
  if (a == CHERRY) return PAY_CHERRY1;
  return 0;
}
struct SlotOut { int sum = 0; uint8_t hit = 0; bool jackpot = false; };   // sum: multipliers of all 5 lines, each line staking bet/5
inline SlotOut slotEval(const int stop[3]) {
  SlotOut o;
  for (int l = 0; l < NLINES; l++) {
    Sym a = symAt(stop[0], LINES[l][0]), b = symAt(stop[1], LINES[l][1]), c = symAt(stop[2], LINES[l][2]);
    int m = lineMult(a, b, c);
    if (m) { o.sum += m; o.hit |= 1 << l; if (a == SEVEN && b == SEVEN && c == SEVEN) o.jackpot = true; }
  }
  return o;
}
inline double slotsExactRtp() {
  double t = 0;
  for (int a = 0; a < STRIP; a++) for (int b = 0; b < STRIP; b++) for (int c = 0; c < STRIP; c++) { int st[3] = {a, b, c}; t += slotEval(st).sum; }
  return t / ((double)STRIP * STRIP * STRIP * NLINES);
}

struct Slots {
  enum State { IDLE, SPIN };
  State st = IDLE;
  int stop[3] = {0, 8, 16};
  float pos[3] = {0, 8, 16}, start[3] = {0, 0, 0}, total[3] = {0, 0, 0}, dur[3] = {1, 1, 1};
  float t = 0, flash = 0;
  SlotOut out;
  uint32_t bet = 0, win = 0, lastWin = 0;
  int lastCell[3] = {0, 8, 16};
  int tickReel = -1;
  uint32_t ev = 0;

  bool busy() const { return st != IDLE; }
  bool spin(Wallet& w, Rng& r) {
    if (st != IDLE || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet;
    for (int i = 0; i < 3; i++) stop[i] = (int)r.below(STRIP);
    out = slotEval(stop);
    win = payFrac((uint64_t)bet * out.sum, NLINES, r);
    for (int i = 0; i < 3; i++) {
      start[i] = (float)((int)lroundf(pos[i]) % STRIP);
      int delta = ((stop[i] - (int)start[i]) % STRIP + STRIP) % STRIP;
      total[i] = 12.f + 8.f * i + delta;
      dur[i] = 1.2f + 0.55f * i;
      lastCell[i] = (int)start[i];
    }
    st = SPIN; t = 0; flash = 0; lastWin = 0; ev |= EV_START;
    return true;
  }
  void skip() { if (st == SPIN) for (int i = 0; i < 3; i++) dur[i] = 0.01f; }
  static float easeOut(float x) { float u = 1.f - x; return 1.f - u * u * u; }
  void update(float dt, Wallet& w) {
    tickReel = -1;
    if (st == SPIN) {
      t += dt;
      bool done = true;
      for (int i = 0; i < 3; i++) {
        float k = t / dur[i];
        if (k >= 1.f) { if (pos[i] != (float)stop[i]) { pos[i] = (float)stop[i]; ev |= EV_STOP; } }
        else { pos[i] = start[i] + total[i] * easeOut(k); done = false; }
        int cell = (int)floorf(pos[i]);
        if (cell != lastCell[i]) { lastCell[i] = cell; tickReel = i; }
      }
      if (tickReel >= 0) ev |= EV_TICK;
      if (done) {
        st = IDLE; for (int i = 0; i < 3; i++) pos[i] = (float)stop[i];
        lastWin = win; flash = 0;
        w.give(win, bet);
        ev |= win == 0 ? EV_LOSE : (out.jackpot ? EV_BIG : EV_WIN);
      }
    } else flash += dt;
  }
};

// ---------------------------------------------------------------- 2. roulette (European, single zero)
static const uint8_t WHEEL[37] = {0, 32, 15, 19, 4, 21, 2, 25, 17, 34, 6, 27, 13, 36, 11, 30, 8, 23, 10, 5, 24, 16, 33, 1, 20, 14, 31, 9, 22, 18, 29, 7, 28, 12, 35, 3, 26};
inline bool isRed(int n) {
  static const uint8_t R[18] = {1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36};
  for (int i = 0; i < 18; i++) if (R[i] == n) return true;
  return false;
}
enum RKind { R_NUM, R_RED, R_BLACK, R_EVEN, R_ODD, NRKIND };
// total payout (stake included)
inline uint32_t roulettePay(int kind, int num, int res, uint32_t bet) {
  switch (kind) {
    case R_NUM: return res == num ? 36 * bet : 0;
    case R_RED: return res != 0 && isRed(res) ? 2 * bet : 0;
    case R_BLACK: return res != 0 && !isRed(res) ? 2 * bet : 0;
    case R_EVEN: return res != 0 && res % 2 == 0 ? 2 * bet : 0;
    default: return res % 2 == 1 ? 2 * bet : 0;
  }
}
struct Roulette {
  enum State { IDLE, SPIN };
  State st = IDLE;
  int kind = R_RED, num = 17, res = -1;
  float pos = 0, start = 0, total = 0, t = 0, dur = 3.f, flash = 0;
  int lastCell = 0;
  uint32_t bet = 0, win = 0, lastWin = 0, ev = 0;

  bool busy() const { return st != IDLE; }
  void digit(int d) { if (st != IDLE) return; int n = num * 10 + d; num = (num >= 1 && num <= 3 && n <= 36) ? n : d; }
  void numStep(int d) { if (st != IDLE) return; num = ((num + d) % 37 + 37) % 37; }
  void kindStep(int d) { if (st != IDLE) return; kind = ((kind + d) % NRKIND + NRKIND) % NRKIND; }
  bool spin(Wallet& w, Rng& r) {
    if (st != IDLE || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet;
    res = (int)r.below(37);
    int target = 0; for (int i = 0; i < 37; i++) if (WHEEL[i] == res) target = i;
    int s0 = (int)lroundf(pos) % 37;
    int delta = ((target - s0) % 37 + 37) % 37;
    start = (float)s0; total = 37.f * 2 + delta; t = 0; lastCell = s0; flash = 0; lastWin = 0; st = SPIN; ev |= EV_START;
    win = roulettePay(kind, num, res, bet);
    return true;
  }
  void skip() { if (st == SPIN) dur = 0.01f; }
  void update(float dt, Wallet& w) {
    if (st == SPIN) {
      t += dt;
      float k = t / dur;
      if (k >= 1.f) {
        pos = (float)((int)(start + total) % 37); st = IDLE; lastWin = win; flash = 0; dur = 3.f;
        w.give(win, bet);
        ev |= win == 0 ? EV_LOSE : (kind == R_NUM ? EV_BIG : EV_WIN);
      } else {
        float u = 1.f - k;
        pos = start + total * (1.f - u * u * u);
        int cell = (int)floorf(pos);
        if (cell != lastCell) { lastCell = cell; ev |= EV_TICK; }
      }
    } else flash += dt;
  }
  int shown() const { return WHEEL[((int)floorf(pos) % 37 + 37) % 37]; }
};

// ---------------------------------------------------------------- 3. blackjack (hit / stand, dealer stands on 17, blackjack 3:2)
struct Hand {
  uint8_t r[12], s[12]; int n = 0;
  void clear() { n = 0; }
  void add(int rank, int suit) { if (n < 12) { r[n] = (uint8_t)rank; s[n] = (uint8_t)suit; n++; } }
  int total(bool* soft = nullptr) const {
    int t = 0, aces = 0;
    for (int i = 0; i < n; i++) { int v = r[i] >= 10 ? 10 : r[i]; if (r[i] == 1) { aces++; v = 11; } t += v; }
    while (t > 21 && aces) { t -= 10; aces--; }
    if (soft) *soft = aces > 0;
    return t;
  }
  bool natural() const { return n == 2 && total() == 21; }
};
struct Blackjack {
  enum State { IDLE, PLAY, DEALER, DONE };
  enum Result { LOSE, PUSH, WIN, BLACKJACK };
  State st = IDLE;
  Hand p, d;
  uint32_t bet = 0, pay = 0, ev = 0;
  int result = LOSE; bool bust = false;
  float t = 0;
  Rng* rng = nullptr;

  bool busy() const { return st == PLAY || st == DEALER; }
  void draw(Hand& h, Rng& r) { h.add(1 + (int)r.below(13), (int)r.below(4)); }
  bool deal(Wallet& w, Rng& r) {
    if (busy() || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet; rng = &r; p.clear(); d.clear(); bust = false; pay = 0;
    draw(p, r); draw(d, r); draw(p, r); draw(d, r);
    ev |= EV_CARD; st = PLAY;
    if (p.natural() || d.natural()) { st = DEALER; t = 0; settle(w); }
    return true;
  }
  void hit(Wallet& w) {
    if (st != PLAY) return;
    draw(p, *rng); ev |= EV_CARD;
    int tot = p.total();
    if (tot > 21) { bust = true; settle(w); }
    else if (tot == 21) stand();
  }
  void stand() { if (st == PLAY) { st = DEALER; t = 0; } }
  void update(float dt, Wallet& w) {
    if (st != DEALER) return;
    t += dt;
    if (t < 0.55f) return;
    t = 0;
    if (!p.natural() && !d.natural() && d.total() < 17 && !bust) { draw(d, *rng); ev |= EV_CARD; }
    else settle(w);
  }
  void settle(Wallet& w) {
    int pt = p.total(), dtot = d.total();
    if (p.natural() && d.natural()) result = PUSH;
    else if (p.natural()) result = BLACKJACK;
    else if (d.natural()) result = LOSE;
    else if (pt > 21) result = LOSE;
    else if (dtot > 21 || pt > dtot) result = WIN;
    else if (pt == dtot) result = PUSH;
    else result = LOSE;
    switch (result) {
      case BLACKJACK: pay = payFrac((uint64_t)bet * 5, 2, *rng); break;
      case WIN: pay = bet * 2; break;
      case PUSH: pay = bet; break;
      default: pay = 0;
    }
    st = DONE;
    w.give(pay, bet);
    ev |= result == LOSE ? EV_LOSE : (result == BLACKJACK ? EV_BIG : (result == WIN ? EV_WIN : EV_UI));
  }
};

// ---------------------------------------------------------------- 4. dice (pass line, simplified craps; an 11 on the come-out roll is a push)
struct Dice {
  enum State { IDLE, ROLL, POINT, DONE };
  State st = IDLE;
  int d1 = 3, d2 = 4, point = 0, rolls = 0, nextD1 = 1, nextD2 = 1;
  float t = 0;
  uint32_t bet = 0, pay = 0, ev = 0;
  bool won = false, pushed = false;

  bool busy() const { return st == ROLL || st == POINT; }
  void beginRoll(Rng& r) { nextD1 = 1 + (int)r.below(6); nextD2 = 1 + (int)r.below(6); st = ROLL; t = 0; rolls++; ev |= EV_START; }
  bool start(Wallet& w, Rng& r) {
    if (busy() || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet; point = 0; rolls = 0; won = pushed = false; pay = 0;
    beginRoll(r);
    return true;
  }
  void rollAgain(Rng& r) { if (st == POINT) beginRoll(r); }
  void update(float dt, Wallet& w) {
    if (st != ROLL) return;
    t += dt;
    if (t < 0.9f) return;
    d1 = nextD1; d2 = nextD2;
    int s = d1 + d2;
    bool fin = false;
    if (point == 0) {
      if (s == 7) { pay = 2 * bet; won = true; fin = true; }
      else if (s == 11) { pay = bet; pushed = true; fin = true; }
      else if (s == 2 || s == 3 || s == 12) { pay = 0; fin = true; }
      else point = s;
    } else {
      if (s == point) { pay = 2 * bet; won = true; fin = true; }
      else if (s == 7) { pay = 0; fin = true; }
    }
    if (fin) { st = DONE; w.give(pay, bet); ev |= pay == 0 ? EV_LOSE : (won ? EV_WIN : EV_UI); }
    else { st = POINT; ev |= EV_STOP; }
  }
};
// exact return of the pass line variant above
inline double diceExactRtp() {
  double ways[13] = {0, 0, 1, 2, 3, 4, 5, 6, 5, 4, 3, 2, 1};
  double win = ways[7] / 36, push = ways[11] / 36;
  static const int pts[6] = {4, 5, 6, 8, 9, 10};
  for (int pnt : pts) win += ways[pnt] / 36 * (ways[pnt] / (ways[pnt] + 6));
  return win * 2 + push;
}

// ---------------------------------------------------------------- 5. wheel of fortune (24 sectors)
constexpr int WSEG = 24;
static const uint8_t WMULT[WSEG] = {8, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 2, 0, 1, 0, 1, 0, 0, 0};
struct Wheel {
  enum State { IDLE, SPIN };
  State st = IDLE;
  float ang = 0, start = 0, total = 0, t = 0, dur = 3.6f, flash = 0;   // ang in sectors; the sector under the pointer is floor(ang)
  int seg = 0, lastCell = 0;
  uint32_t bet = 0, win = 0, lastWin = 0, ev = 0;

  bool busy() const { return st != IDLE; }
  bool spin(Wallet& w, Rng& r) {
    if (st != IDLE || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet;
    seg = (int)r.below(WSEG);
    int s0 = (int)floorf(ang) % WSEG;
    int delta = ((seg - s0) % WSEG + WSEG) % WSEG;
    start = (float)s0 + 0.5f; total = 3.f * WSEG + delta + 0.0f; t = 0; lastCell = s0; st = SPIN; flash = 0; lastWin = 0;
    win = bet * WMULT[seg];
    ev |= EV_START;
    return true;
  }
  void skip() { if (st == SPIN) dur = 0.01f; }
  void update(float dt, Wallet& w) {
    if (st == SPIN) {
      t += dt;
      float k = t / dur;
      if (k >= 1.f) {
        ang = (float)seg + 0.5f; st = IDLE; lastWin = win; flash = 0; dur = 3.6f;
        w.give(win, bet);
        ev |= win == 0 ? EV_LOSE : (WMULT[seg] >= 8 ? EV_BIG : EV_WIN);
      } else {
        float u = 1.f - k;
        ang = start + total * (1.f - u * u * u);
        int cell = (int)floorf(ang);
        if (cell != lastCell) { lastCell = cell; ev |= EV_TICK; }
      }
    } else flash += dt;
  }
  int cur() const { return ((int)floorf(ang) % WSEG + WSEG) % WSEG; }
};
inline double wheelExactRtp() { double s = 0; for (int i = 0; i < WSEG; i++) s += WMULT[i]; return s / WSEG; }

// ---------------------------------------------------------------- 6. higher / lower (13 ranks, a tie loses, fair odds times 0.94)
constexpr int HILO_RTP_NUM = 94;
inline int hiloWays(int rank, bool higher) { return higher ? 13 - rank : rank - 1; }
// payout multiplier x100 shown to the player
inline int hiloMultX100(int rank, bool higher) { int k = hiloWays(rank, higher); return k ? (1222 + k / 2) / k : 0; }
struct HiLo {
  enum State { IDLE, FLIP, SHOWN };
  State st = IDLE;
  int cur = 7, curSuit = 0, nxt = 0, nxtSuit = 0;
  bool guessHigher = true, won = false, tie = false;
  float t = 0;
  uint32_t bet = 0, pay = 0, lastWin = 0, ev = 0;
  bool inited = false;

  bool busy() const { return st == FLIP; }
  void init(Rng& r) { if (!inited) { cur = 1 + (int)r.below(13); curSuit = (int)r.below(4); inited = true; } }
  bool guess(bool higher, Wallet& w, Rng& r) {
    init(r);
    if (st == FLIP || hiloWays(cur, higher) == 0 || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet; guessHigher = higher;
    nxt = 1 + (int)r.below(13); nxtSuit = (int)r.below(4);
    tie = nxt == cur;
    won = higher ? nxt > cur : nxt < cur;
    pay = won ? payFrac((uint64_t)bet * HILO_RTP_NUM * 13, 100u * (uint32_t)hiloWays(cur, higher), r) : 0;
    st = FLIP; t = 0; ev |= EV_CARD;
    return true;
  }
  void update(float dt, Wallet& w) {
    if (st != FLIP) return;
    t += dt;
    if (t < 0.5f) return;
    st = SHOWN; lastWin = pay;
    w.give(pay, bet);
    ev |= won ? EV_WIN : EV_LOSE;
    prev = cur; prevSuit = curSuit;
    cur = nxt; curSuit = nxtSuit;   // the shown card becomes the next base card
  }
  int prev = 0, prevSuit = 0;
};

// ---------------------------------------------------------------- 7. scratch card (3x3, three equal prizes win it)
constexpr int NPRIZE = 6;
static const int PRIZEVAL[NPRIZE] = {1, 2, 5, 10, 25, 100};
// per 10000 cards: no prize, then the prizes above
static const int PRIZECNT[NPRIZE + 1] = {7530, 1000, 800, 400, 200, 60, 10};
inline double scratchExactRtp() { double s = 0; for (int i = 0; i < NPRIZE; i++) s += (double)PRIZEVAL[i] * PRIZECNT[i + 1]; return s / 10000.0; }

struct Scratch {
  enum State { IDLE, SCRATCH, DONE };
  State st = IDLE;
  uint8_t cell[9];            // prize index 0..5
  uint16_t revealed = 0;      // bit mask
  int prize = -1;             // -1 nothing, else index
  uint32_t bet = 0, pay = 0, lastWin = 0, ev = 0;
  float flash = 0;

  bool busy() const { return st == SCRATCH; }
  static void makeCard(int prizeIdx, Rng& r, uint8_t out[9]) {
    uint8_t pool[12]; int np = 0;
    for (int v = 0; v < NPRIZE; v++) if (v != prizeIdx) { pool[np++] = (uint8_t)v; pool[np++] = (uint8_t)v; }   // every other value at most twice
    for (int i = np - 1; i > 0; i--) { int j = (int)r.below(i + 1); uint8_t x = pool[i]; pool[i] = pool[j]; pool[j] = x; }
    uint8_t pos[9]; for (int i = 0; i < 9; i++) pos[i] = (uint8_t)i;
    for (int i = 8; i > 0; i--) { int j = (int)r.below(i + 1); uint8_t x = pos[i]; pos[i] = pos[j]; pos[j] = x; }
    if (prizeIdx >= 0) {
      for (int i = 0; i < 3; i++) out[pos[i]] = (uint8_t)prizeIdx;
      for (int i = 3; i < 9; i++) out[pos[i]] = pool[i - 3];
    } else {
      for (int i = 0; i < 9; i++) out[i] = pool[i];
    }
  }
  static int winnerOf(const uint8_t c[9]) {
    int cnt[NPRIZE] = {0};
    for (int i = 0; i < 9; i++) cnt[c[i]]++;
    for (int v = 0; v < NPRIZE; v++) if (cnt[v] >= 3) return v;
    return -1;
  }
  bool buy(Wallet& w, Rng& r) {
    if (busy() || !w.canStake() || !w.take(w.bet)) return false;
    bet = w.bet;
    int x = (int)r.below(10000), acc = 0, k = 0;
    for (k = 0; k <= NPRIZE; k++) { acc += PRIZECNT[k]; if (x < acc) break; }
    prize = k == 0 ? -1 : k - 1;
    makeCard(prize, r, cell);
    revealed = 0; st = SCRATCH; flash = 0; lastWin = 0; ev |= EV_START;
    return true;
  }
  int count() const { int n = 0; for (int i = 0; i < 9; i++) if (revealed & (1 << i)) n++; return n; }
  void revealNext(Wallet& w) {
    if (st != SCRATCH) return;
    for (int i = 0; i < 9; i++) if (!(revealed & (1 << i))) { revealed |= 1 << i; ev |= EV_TICK; break; }
    if (count() == 9) finish(w);
  }
  void revealAll(Wallet& w) { if (st != SCRATCH) return; revealed = 0x1FF; ev |= EV_TICK; finish(w); }
  void finish(Wallet& w) {
    st = DONE; pay = prize < 0 ? 0 : bet * PRIZEVAL[prize]; lastWin = pay; flash = 0;
    w.give(pay, bet);
    ev |= pay == 0 ? EV_LOSE : (PRIZEVAL[prize] >= 25 ? EV_BIG : EV_WIN);
  }
  void update(float dt) { flash += dt; }
};

}  // namespace cs
