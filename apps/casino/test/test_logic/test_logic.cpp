#include <unity.h>
#include <stdio.h>
#include "logic.h"
#include "app.h"
using namespace cs;

void setUp() {}
void tearDown() {}

static const int N = 1000000;
static Wallet rich() { Wallet w; w.coins = 900000; w.peak = w.coins; return w; }
static void inBand(const char* name, double rtp) { printf("RTP %-9s %.4f\n", name, rtp); TEST_ASSERT_TRUE(rtp >= 0.90 && rtp <= 0.98); }

// ---- wallet ----
void test_wallet_start_and_bet_ladder() {
  Wallet w;
  TEST_ASSERT_EQUAL(1000, w.coins);
  w.bet = 1; for (int i = 0; i < 30; i++) w.betUp();
  TEST_ASSERT_EQUAL(100, w.bet);
  for (int i = 0; i < 30; i++) w.betDown();
  TEST_ASSERT_EQUAL(1, w.bet);
  w.bet = 100; w.coins = 30; w.clampBet(); TEST_ASSERT_EQUAL(30, w.bet);
  w.betUp(); TEST_ASSERT_EQUAL(30, w.bet);        // cannot bet more than the purse
  w.coins = 0; w.clampBet(); TEST_ASSERT_EQUAL(1, w.bet);
  TEST_ASSERT_FALSE(w.canStake());
}
void test_wallet_stats_and_bonus() {
  Wallet w; w.bet = 100;
  TEST_ASSERT_TRUE(w.take(100)); w.give(500, 100);
  TEST_ASSERT_EQUAL(1400, w.coins); TEST_ASSERT_EQUAL(1400, w.peak); TEST_ASSERT_EQUAL(400, w.bigWin);
  w.take(100); w.give(100, 100);                 // push does not change the record
  TEST_ASSERT_EQUAL(400, w.bigWin);
  w.coins = 5; TEST_ASSERT_FALSE(w.bonusReady(10));
  w.coins = 0; TEST_ASSERT_TRUE(w.tryBonus(10)); TEST_ASSERT_EQUAL(BONUS_COINS, w.coins);
  w.coins = 0; TEST_ASSERT_FALSE(w.tryBonus(10)); TEST_ASSERT_TRUE(w.tryBonus(11));
  TEST_ASSERT_EQUAL(2, w.bonuses);
  Wallet z; z.coins = 999990; z.give(500, 0); TEST_ASSERT_EQUAL(MAX_COINS, z.coins);
}

// ---- slots ----
void test_slots_exact_rtp() { inBand("slots", slotsExactRtp()); }
void test_slots_mc_all_bets() {
  static const int bets[3] = {1, 7, 100};
  for (int bet : bets) {
    Rng r; r.seed(11 + bet); double paid = 0;
    for (int i = 0; i < N; i++) {
      int st[3] = {(int)r.below(STRIP), (int)r.below(STRIP), (int)r.below(STRIP)};
      paid += payFrac((uint64_t)bet * slotEval(st).sum, NLINES, r);
    }
    printf("slots 1M bet %d: %.4f\n", bet, paid / ((double)N * bet));
    TEST_ASSERT_TRUE(paid / ((double)N * bet) > 0.90 && paid / ((double)N * bet) < 0.98);
  }
}
void test_slots_object_credits_win() {
  Wallet w; Rng r; r.seed(7); Slots s;
  uint32_t before = w.coins;
  TEST_ASSERT_TRUE(s.spin(w, r)); TEST_ASSERT_EQUAL(before - w.bet, w.coins);
  uint32_t win = s.win;
  for (int i = 0; i < 600 && s.busy(); i++) s.update(1.f / 60, w);
  TEST_ASSERT_FALSE(s.busy()); TEST_ASSERT_EQUAL(before - 10 + win, w.coins);
  for (int i = 0; i < 3; i++) TEST_ASSERT_EQUAL_FLOAT((float)s.stop[i], s.pos[i]);
}
void test_slots_jackpot() {
  int s7 = 0; for (int i = 0; i < STRIP; i++) if (STRIPS[i] == SEVEN) s7 = i;
  int st[3] = {s7, s7, s7};
  SlotOut o = slotEval(st); TEST_ASSERT_TRUE(o.jackpot); TEST_ASSERT_TRUE(o.sum >= JACKPOT_MULT);
}

// ---- roulette ----
void test_roulette_tables() {
  int red = 0; for (int i = 1; i <= 36; i++) red += isRed(i);
  TEST_ASSERT_EQUAL(18, red);
  bool seen[37] = {false}; for (int i = 0; i < 37; i++) seen[WHEEL[i]] = true;
  for (int i = 0; i < 37; i++) TEST_ASSERT_TRUE(seen[i]);
  TEST_ASSERT_EQUAL(36 * 5, roulettePay(R_NUM, 17, 17, 5)); TEST_ASSERT_EQUAL(0, roulettePay(R_RED, 0, 0, 5));
  TEST_ASSERT_EQUAL(0, roulettePay(R_EVEN, 0, 0, 5)); TEST_ASSERT_EQUAL(10, roulettePay(R_ODD, 0, 7, 5));
}
void test_roulette_exact_rtp() {
  for (int k = 0; k < NRKIND; k++) {
    double t = 0;
    for (int res = 0; res < 37; res++) t += roulettePay(k, 17, res, 1);
    inBand(k == 0 ? "roul-num" : (k == 1 ? "roul-red" : (k == 2 ? "roul-blk" : (k == 3 ? "roul-even" : "roul-odd"))), t / 37.0);
  }
}
void test_roulette_object_lands_and_pays() {
  Roulette ro; Wallet w; Rng r; r.seed(3); ro.kind = R_RED;
  double paid = 0, staked = 0; w.coins = 500000; w.peak = w.coins; w.bet = 10;
  for (int i = 0; i < N / 4; i++) {
    uint32_t c0 = w.coins; TEST_ASSERT_TRUE(ro.spin(w, r)); ro.update(10.f, w);
    TEST_ASSERT_FALSE(ro.busy()); TEST_ASSERT_EQUAL(ro.res, ro.shown());
    paid += w.coins - c0 + 10; staked += 10;
  }
  printf("roulette object MC %.4f\n", paid / staked);
  TEST_ASSERT_TRUE(paid / staked > 0.95 && paid / staked < 1.0);
}
void test_roulette_digits() {
  Roulette ro; ro.num = 0; ro.digit(1); TEST_ASSERT_EQUAL(1, ro.num); ro.digit(7); TEST_ASSERT_EQUAL(17, ro.num);
  ro.digit(5); TEST_ASSERT_EQUAL(5, ro.num); ro.num = 3; ro.digit(6); TEST_ASSERT_EQUAL(36, ro.num); ro.num = 3; ro.digit(7); TEST_ASSERT_EQUAL(7, ro.num);
}

// ---- blackjack ----
static bool bjHit(const Blackjack& b) {   // hit/stand strategy without doubles and splits
  bool soft; int t = b.p.total(&soft);
  int up = b.d.r[0] == 1 ? 11 : (b.d.r[0] >= 10 ? 10 : b.d.r[0]);
  if (soft) return t <= 17 || (t == 18 && (up == 9 || up == 10 || up == 11));
  if (t <= 11) return true;
  if (t >= 17) return false;
  if (t == 12) return !(up >= 4 && up <= 6);
  return !(up >= 2 && up <= 6);
}
void test_blackjack_hand_totals() {
  Hand h; h.add(1, 0); h.add(13, 0); TEST_ASSERT_TRUE(h.natural());
  h.add(5, 0); TEST_ASSERT_EQUAL(16, h.total());
  Hand s; s.add(1, 0); s.add(6, 0); bool soft; TEST_ASSERT_EQUAL(17, s.total(&soft)); TEST_ASSERT_TRUE(soft);
  s.add(10, 0); TEST_ASSERT_EQUAL(17, s.total(&soft)); TEST_ASSERT_FALSE(soft);
  Hand a; a.add(1, 0); a.add(1, 0); a.add(9, 0); TEST_ASSERT_EQUAL(21, a.total());
}
void test_blackjack_rtp_basic_strategy() {
  Wallet w = rich(); Rng r; r.seed(2024); Blackjack b;
  double paid = 0, staked = 0; w.bet = 10;
  for (int i = 0; i < N; i++) {
    uint32_t c0 = w.coins;
    TEST_ASSERT_TRUE(b.deal(w, r));
    while (b.st == Blackjack::PLAY) { if (bjHit(b)) b.hit(w); else b.stand(); }
    while (b.st == Blackjack::DEALER) b.update(1.f, w);
    TEST_ASSERT_EQUAL(Blackjack::DONE, b.st);
    paid += (double)w.coins - c0 + 10; staked += 10;
    if (w.coins < 500000) { w.coins = 900000; }
  }
  inBand("blackjack", paid / staked);
}
void test_blackjack_outcomes() {
  Wallet w; Rng r; r.seed(5); Blackjack b;
  // dealer stands on 17 and a bust loses at once
  b.rng = &r; b.p.clear(); b.d.clear(); b.p.add(10, 0); b.p.add(6, 0); b.bet = 10; b.st = Blackjack::PLAY;
  b.p.add(10, 0); b.bust = true; b.settle(w);
  TEST_ASSERT_EQUAL(Blackjack::LOSE, b.result); TEST_ASSERT_EQUAL(0, b.pay);
}
void test_blackjack_natural_pays_three_to_two() {
  Wallet w; Rng r; r.seed(1); Blackjack b; w.bet = 10; int nat = 0; double pay = 0;
  for (int i = 0; i < 200000; i++) {
    w.coins = 1000; b.deal(w, r);
    if (b.st == Blackjack::DONE && b.result == Blackjack::BLACKJACK) { nat++; pay += b.pay; TEST_ASSERT_EQUAL(25, b.pay); }
    else if (b.busy()) { b.stand(); while (b.st == Blackjack::DEALER) b.update(1.f, w); }
  }
  TEST_ASSERT_TRUE(nat > 3000);
}

// ---- dice ----
static void diceRound(Dice& d, Wallet& w, Rng& r) {
  d.start(w, r);
  for (int g = 0; g < 1000 && d.busy(); g++) { d.update(1.f, w); if (d.st == Dice::POINT) d.rollAgain(r); }
}
void test_dice_exact_rtp() { inBand("dice", diceExactRtp()); }
void test_dice_mc_object() {
  Wallet w = rich(); Rng r; r.seed(77); Dice d; w.bet = 10; double paid = 0;
  for (int i = 0; i < N; i++) { uint32_t c0 = w.coins; diceRound(d, w, r); TEST_ASSERT_EQUAL(Dice::DONE, d.st); paid += (double)w.coins - c0 + 10; if (w.coins < 100000) w.coins = 900000; }
  printf("dice object MC %.4f (exact %.4f)\n", paid / (10.0 * N), diceExactRtp());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, (float)diceExactRtp(), (float)(paid / (10.0 * N)));
}
void test_dice_comeout_rules() {
  Wallet w; Rng r; Dice d; w.bet = 10;
  d.start(w, r); d.nextD1 = 3; d.nextD2 = 4; d.update(1.f, w); TEST_ASSERT_TRUE(d.won); TEST_ASSERT_EQUAL(20, d.pay);
  d.start(w, r); d.nextD1 = 5; d.nextD2 = 6; d.update(1.f, w); TEST_ASSERT_TRUE(d.pushed); TEST_ASSERT_EQUAL(10, d.pay);
  d.start(w, r); d.nextD1 = 6; d.nextD2 = 6; d.update(1.f, w); TEST_ASSERT_EQUAL(0, d.pay); TEST_ASSERT_EQUAL(Dice::DONE, d.st);
  d.start(w, r); d.nextD1 = 4; d.nextD2 = 4; d.update(1.f, w); TEST_ASSERT_EQUAL(8, d.point); TEST_ASSERT_EQUAL(Dice::POINT, d.st);
  d.rollAgain(r); d.nextD1 = 4; d.nextD2 = 4; d.update(1.f, w); TEST_ASSERT_TRUE(d.won);
}

// ---- wheel ----
void test_wheel_rtp() {
  inBand("wheel", wheelExactRtp());
  Wallet w = rich(); Rng r; r.seed(31); Wheel wh; w.bet = 10; double paid = 0;
  for (int i = 0; i < N; i++) {
    uint32_t c0 = w.coins; TEST_ASSERT_TRUE(wh.spin(w, r)); wh.update(10.f, w);
    TEST_ASSERT_EQUAL(wh.seg, wh.cur());
    paid += (double)w.coins - c0 + 10; if (w.coins < 100000) w.coins = 900000;
  }
  printf("wheel object MC %.4f\n", paid / (10.0 * N));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, (float)wheelExactRtp(), (float)(paid / (10.0 * N)));
}

// ---- higher / lower ----
void test_hilo_rtp_every_card_and_side() {
  Wallet w = rich(); Rng r; r.seed(9); w.bet = 10;
  double lo = 9, hi = 0;
  for (int rank = 1; rank <= 13; rank++) for (int side = 0; side < 2; side++) {
    bool higher = side == 0; if (hiloWays(rank, higher) == 0) continue;
    double paid = 0; int n = 400000;
    for (int i = 0; i < n; i++) {
      HiLo h; h.inited = true; h.cur = rank; uint32_t c0 = w.coins;
      TEST_ASSERT_TRUE(h.guess(higher, w, r)); h.update(1.f, w);
      paid += (double)w.coins - c0 + 10; if (w.coins < 100000) w.coins = 900000;
    }
    double rtp = paid / (10.0 * n);
    if (rtp < lo) lo = rtp; if (rtp > hi) hi = rtp;
    TEST_ASSERT_TRUE(rtp > 0.90 && rtp < 0.98);
  }
  printf("RTP hilo      %.4f..%.4f over all cards/sides (target 0.94)\n", lo, hi);
}
void test_hilo_edge_cards() {
  Wallet w; Rng r; HiLo h; h.inited = true; h.cur = 13;
  TEST_ASSERT_FALSE(h.guess(true, w, r));        // nothing is higher than a king
  TEST_ASSERT_EQUAL(1000, w.coins);
  h.cur = 1; TEST_ASSERT_FALSE(h.guess(false, w, r));
  TEST_ASSERT_EQUAL(0, hiloWays(13, true)); TEST_ASSERT_EQUAL(12, hiloWays(1, true));
  TEST_ASSERT_EQUAL(102, hiloMultX100(1, true));   // x1.02 for the safest guess
  TEST_ASSERT_EQUAL(1222, hiloMultX100(12, true));  // x12.22 for the longest shot
}

// ---- scratch ----
void test_scratch_exact_rtp() { inBand("scratch", scratchExactRtp()); }
void test_scratch_card_layout() {
  Rng r; r.seed(4);
  for (int i = 0; i < 20000; i++) {
    int prize = (int)r.below(NPRIZE + 1) - 1; uint8_t c[9];
    Scratch::makeCard(prize, r, c);
    int cnt[NPRIZE] = {0}; for (int k = 0; k < 9; k++) { TEST_ASSERT_TRUE(c[k] < NPRIZE); cnt[c[k]]++; }
    if (prize >= 0) { TEST_ASSERT_EQUAL(3, cnt[prize]); for (int v = 0; v < NPRIZE; v++) if (v != prize) TEST_ASSERT_TRUE(cnt[v] <= 2); }
    else for (int v = 0; v < NPRIZE; v++) TEST_ASSERT_TRUE(cnt[v] <= 2);
    TEST_ASSERT_EQUAL(prize, Scratch::winnerOf(c));
  }
}
void test_scratch_mc_object() {
  Wallet w = rich(); Rng r; r.seed(123); Scratch s; w.bet = 10; double paid = 0;
  for (int i = 0; i < N; i++) {
    uint32_t c0 = w.coins; TEST_ASSERT_TRUE(s.buy(w, r)); s.revealAll(w);
    TEST_ASSERT_EQUAL(s.prize, Scratch::winnerOf(s.cell));
    paid += (double)w.coins - c0 + 10; if (w.coins < 100000) w.coins = 900000;
  }
  printf("scratch object MC %.4f (exact %.4f)\n", paid / (10.0 * N), scratchExactRtp());
  TEST_ASSERT_FLOAT_WITHIN(0.03f, (float)scratchExactRtp(), (float)(paid / (10.0 * N)));
}
void test_scratch_reveal_one_by_one() {
  Wallet w; Rng r; r.seed(8); Scratch s; w.bet = 5;
  s.buy(w, r); for (int i = 0; i < 8; i++) { s.revealNext(w); TEST_ASSERT_EQUAL(Scratch::SCRATCH, s.st); }
  s.revealNext(w); TEST_ASSERT_EQUAL(Scratch::DONE, s.st);
}

// ---- app ----
#include "app_tests.h"

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_wallet_start_and_bet_ladder);
  RUN_TEST(test_wallet_stats_and_bonus);
  RUN_TEST(test_slots_exact_rtp);
  RUN_TEST(test_slots_mc_all_bets);
  RUN_TEST(test_slots_object_credits_win);
  RUN_TEST(test_slots_jackpot);
  RUN_TEST(test_roulette_tables);
  RUN_TEST(test_roulette_exact_rtp);
  RUN_TEST(test_roulette_object_lands_and_pays);
  RUN_TEST(test_roulette_digits);
  RUN_TEST(test_blackjack_hand_totals);
  RUN_TEST(test_blackjack_rtp_basic_strategy);
  RUN_TEST(test_blackjack_outcomes);
  RUN_TEST(test_blackjack_natural_pays_three_to_two);
  RUN_TEST(test_dice_exact_rtp);
  RUN_TEST(test_dice_mc_object);
  RUN_TEST(test_dice_comeout_rules);
  RUN_TEST(test_wheel_rtp);
  RUN_TEST(test_hilo_rtp_every_card_and_side);
  RUN_TEST(test_hilo_edge_cards);
  RUN_TEST(test_scratch_exact_rtp);
  RUN_TEST(test_scratch_card_layout);
  RUN_TEST(test_scratch_mc_object);
  RUN_TEST(test_scratch_reveal_one_by_one);
  RUN_APP_TESTS();
  return UNITY_END();
}
