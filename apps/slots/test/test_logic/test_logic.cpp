#include <unity.h>
#include <stdio.h>
#include "slots_logic.h"
using namespace sl;

void setUp() {}
void tearDown() {}

static int idx(Sym s) { for (int i = 0; i < STRIP; i++) if (STRIPS[i] == s) return i; return -1; }

void test_strip_composition() {
  int c[NSYM] = {0};
  for (int i = 0; i < STRIP; i++) c[STRIPS[i]]++;
  TEST_ASSERT_EQUAL(5, c[CHERRY]); TEST_ASSERT_EQUAL(5, c[LEMON]); TEST_ASSERT_EQUAL(4, c[ORANGE]);
  TEST_ASSERT_EQUAL(4, c[PLUM]); TEST_ASSERT_EQUAL(3, c[BELL]); TEST_ASSERT_EQUAL(2, c[BAR]); TEST_ASSERT_EQUAL(1, c[SEVEN]);
}

void test_line_multipliers() {
  TEST_ASSERT_EQUAL(500, lineMult(SEVEN, SEVEN, SEVEN));
  TEST_ASSERT_EQUAL(12, lineMult(LEMON, LEMON, LEMON));
  TEST_ASSERT_EQUAL(3, lineMult(CHERRY, CHERRY, BAR));
  TEST_ASSERT_EQUAL(1, lineMult(CHERRY, BAR, CHERRY));
  TEST_ASSERT_EQUAL(0, lineMult(BAR, CHERRY, CHERRY));
  TEST_ASSERT_EQUAL(0, lineMult(LEMON, LEMON, BELL));
}

void test_jackpot_on_middle_line() {
  int s7 = idx(SEVEN);
  int st[3] = {s7, s7, s7};
  Outcome o = evaluate(st, 1);
  TEST_ASSERT_TRUE(o.jackpot); TEST_ASSERT_EQUAL(JACKPOT_MULT, o.win);
  Outcome o10 = evaluate(st, 10);  // 5 lines, stake 2 each; the middle line is 777
  TEST_ASSERT_TRUE(o10.jackpot); TEST_ASSERT_TRUE(o10.win >= JACKPOT_MULT * 2);
}

void test_bet_one_only_middle_line() {
  int st[3] = {idx(SEVEN) + 1, 3, 3};
  Outcome o = evaluate(st, 1);
  TEST_ASSERT_TRUE((o.hit & ~1) == 0);
}

void test_exact_rtp_in_band() {
  for (int i = 0; i < NBETS; i++) {
    double r = exactRtp(BETS[i]);
    printf("exact RTP bet %d = %.4f\n", BETS[i], r);
    TEST_ASSERT_TRUE(r > 0.90 && r < 0.97);
  }
}

void test_rtp_one_million_spins() {
  for (int bi = 0; bi < NBETS; bi++) {
    Rng rng; rng.seed(12345u + bi);
    int bet = BETS[bi];
    double paid = 0, staked = 0;
    for (int i = 0; i < 1000000; i++) {
      int st[3] = {(int)rng.below(STRIP), (int)rng.below(STRIP), (int)rng.below(STRIP)};
      paid += evaluate(st, bet).win; staked += bet;
    }
    double rtp = paid / staked;
    printf("1M spins bet %d: RTP %.4f\n", bet, rtp);
    TEST_ASSERT_TRUE(rtp >= 0.90 && rtp <= 0.97);
  }
}

void test_machine_spin_credits_win_and_lands_on_stops() {
  Machine m; m.rng.seed(7);
  uint32_t before = m.coins;
  TEST_ASSERT_TRUE(m.spin());
  TEST_ASSERT_EQUAL(before - 1, m.coins);
  int win = m.out.win;
  for (int i = 0; i < 600 && m.st == Machine::SPIN; i++) m.update(1.f / 60);
  TEST_ASSERT_EQUAL(Machine::IDLE, m.st);
  TEST_ASSERT_EQUAL(before - 1 + win, m.coins);
  for (int i = 0; i < 3; i++) TEST_ASSERT_EQUAL_FLOAT((float)m.stop[i], m.pos[i]);
}

void test_reels_decelerate_and_stop_in_order() {
  Machine m; m.rng.seed(99); m.spin();
  float prev = m.pos[0], lastStep = 1e9f; bool decel = true;
  for (int i = 0; i < 40; i++) { m.update(1.f / 60); float step = m.pos[0] - prev; prev = m.pos[0]; if (step > lastStep + 1e-3f) decel = false; lastStep = step; }
  TEST_ASSERT_TRUE(decel);
  for (int i = 0; i < 70; i++) m.update(1.f / 60);  // past 1.2 s
  TEST_ASSERT_TRUE(m.evStop[0]);
  TEST_ASSERT_FALSE(m.evStop[2]);                    // third reel still spinning
}

void test_no_spin_without_coins_and_bonus_once_a_day() {
  Machine m; m.coins = 0;
  TEST_ASSERT_FALSE(m.canSpin());
  TEST_ASSERT_TRUE(m.tryBonus(100));
  TEST_ASSERT_EQUAL(BONUS_COINS, m.coins);
  m.coins = 0;
  TEST_ASSERT_FALSE(m.tryBonus(100));  // same day
  TEST_ASSERT_TRUE(m.tryBonus(101));   // next day
  Machine n; n.coins = 3;
  TEST_ASSERT_FALSE(n.tryBonus(5));    // only when empty
}

void test_bet_clamps_to_purse() {
  Machine m; m.coins = 6; m.betIdx = 2; m.clampBet();
  TEST_ASSERT_EQUAL(1, m.betIdx);
  m.coins = 2; m.clampBet(); TEST_ASSERT_EQUAL(0, m.betIdx);
  Machine k; k.coins = 100; k.betUp(); k.betUp(); k.betUp();
  TEST_ASSERT_EQUAL(10, k.bet()); k.betDown(); TEST_ASSERT_EQUAL(5, k.bet());
}

void test_save_roundtrip() {
  Machine a; a.coins = 777; a.lastBonusDay = 42;
  Saved s = pack(a, 9);
  Machine b; uint32_t boots = 0;
  TEST_ASSERT_TRUE(unpack(s, b, boots));
  TEST_ASSERT_EQUAL(777, b.coins); TEST_ASSERT_EQUAL(42, b.lastBonusDay); TEST_ASSERT_EQUAL(9, boots);
  s.ver = 7; TEST_ASSERT_FALSE(unpack(s, b, boots));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_strip_composition);
  RUN_TEST(test_line_multipliers);
  RUN_TEST(test_jackpot_on_middle_line);
  RUN_TEST(test_bet_one_only_middle_line);
  RUN_TEST(test_exact_rtp_in_band);
  RUN_TEST(test_rtp_one_million_spins);
  RUN_TEST(test_machine_spin_credits_win_and_lands_on_stops);
  RUN_TEST(test_reels_decelerate_and_stop_in_order);
  RUN_TEST(test_no_spin_without_coins_and_bonus_once_a_day);
  RUN_TEST(test_bet_clamps_to_purse);
  RUN_TEST(test_save_roundtrip);
  return UNITY_END();
}
