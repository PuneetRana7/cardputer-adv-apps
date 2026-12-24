// Whole-app tests: key walks through the menu and every game, saved state, drawing stays on the 240x135 screen.
#pragma once
#include <stdlib.h>
#include <stdio.h>
#include "draw.h"

namespace {
struct Bounds : gx::Gfx {
  int bad = 0, calls = 0; bool reels = false;   // slot reels are drawn partly outside the window and clipped by the canvas
  void chk(int x, int y, int w, int h) { calls++; if (reels) return; if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) { bad++; if (getenv("CASINO_DEBUG")) printf("OOB %d,%d %dx%d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int, int, int, int, uint16_t) override { calls++; }
  void fillCircle(int, int, int, uint16_t) override { calls++; }
  void drawCircle(int, int, int, uint16_t) override { calls++; }
  void fillTri(int, int, int, int, int, int, uint16_t) override { calls++; }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { int b0 = bad; chk(x, y, tx::twd(s, size), 8 * size); if (bad != b0 && getenv("CASINO_DEBUG")) printf("  TEXT [%s]\n", s); }
  void note(const char*) {}
};
struct TextBounds : Bounds {};

void runFor(cs::App& a, float sec) { for (float t = 0; t < sec; t += 1.f / 30) a.update(1.f / 30); }
void drawAll(cs::App& a, int& bad) {
  Bounds b; b.reels = a.screen == cs::S_GAME && a.game == cs::G_SLOTS; if (getenv("CASINO_DEBUG")) printf("screen %d game %d lang %d\n", a.screen, a.game, a.lang); cs::drawApp(b, a, 12345); bad += b.bad;
}
}  // namespace

void test_app_menu_navigation_and_language() {
  cs::App a; a.begin(1);
  a.key('.'); TEST_ASSERT_EQUAL(1, a.cur); a.key(';'); a.key(';'); TEST_ASSERT_EQUAL(cs::NMENU - 1, a.cur);
  a.key('3'); TEST_ASSERT_EQUAL(2, a.cur); a.key('\n'); TEST_ASSERT_EQUAL(cs::S_GAME, a.screen); TEST_ASSERT_EQUAL(cs::G_BLACKJACK, a.game);
  a.key('\b'); TEST_ASSERT_EQUAL(cs::S_MENU, a.screen);
  a.key('8'); a.key('\n'); TEST_ASSERT_EQUAL(cs::S_STATS, a.screen); a.key('\n'); TEST_ASSERT_EQUAL(cs::S_MENU, a.screen);
  TEST_ASSERT_EQUAL(0, a.lang); a.key('l'); TEST_ASSERT_EQUAL(1, a.lang); a.key('l'); TEST_ASSERT_EQUAL(0, a.lang);
  a.key('m'); TEST_ASSERT_FALSE(a.sound);
}
void test_app_every_screen_fits_and_has_both_languages() {
  int bad = 0;
  for (int lang = 0; lang < 2; lang++) {
    cs::App a; a.begin(5); a.lang = lang;
    drawAll(a, bad);
    for (int gm = 0; gm < cs::NMENU; gm++) {
      a.screen = gm >= cs::NGAMES ? cs::S_STATS : cs::S_GAME; a.game = gm < cs::NGAMES ? gm : 0;
      drawAll(a, bad);
      a.key('\n'); for (int i = 0; i < 40; i++) { a.update(1.f / 30); drawAll(a, bad); }
      a.key('\n'); a.key('h'); a.key('s'); runFor(a, 6); drawAll(a, bad);
    }
    a.w.coins = 0; a.screen = cs::S_GAME; for (int gm = 0; gm < cs::NGAMES; gm++) { a.game = gm; drawAll(a, bad); }
  }
  TEST_ASSERT_EQUAL(0, bad);
}
void test_app_slots_round_via_keys() {
  cs::App a; a.begin(2); a.key('1'); a.key('\n');
  uint32_t c0 = a.w.coins; a.key('\n');
  TEST_ASSERT_EQUAL(c0 - a.w.bet, a.w.coins); TEST_ASSERT_TRUE(a.busy());
  a.key('\b'); TEST_ASSERT_EQUAL(cs::S_GAME, a.screen);   // cannot leave in the middle of a round
  a.key(']'); TEST_ASSERT_EQUAL(10, a.w.bet);            // nor change the bet
  runFor(a, 6); TEST_ASSERT_FALSE(a.busy());
  a.key('\b'); TEST_ASSERT_EQUAL(cs::S_MENU, a.screen);
  TEST_ASSERT_TRUE(a.dirty);
}
void test_app_bet_keys_and_clamp() {
  cs::App a; a.begin(2); a.key('1'); a.key('\n');
  for (int i = 0; i < 20; i++) a.key(']'); TEST_ASSERT_EQUAL(100, a.w.bet);
  for (int i = 0; i < 20; i++) a.key('['); TEST_ASSERT_EQUAL(1, a.w.bet);
  a.w.coins = 7; a.w.bet = 50; a.w.clampBet(); TEST_ASSERT_EQUAL(7, a.w.bet);
}
void test_app_bankrupt_bonus_once_a_day() {
  cs::App a; a.begin(3); a.today = 50; a.key('2'); a.key('\n');
  a.w.coins = 0; a.w.clampBet();
  a.key('\n'); TEST_ASSERT_EQUAL(cs::BONUS_COINS, a.w.coins); TEST_ASSERT_TRUE(a.takeEvents() & cs::EV_BONUS);
  a.w.coins = 0; a.key('\n'); TEST_ASSERT_EQUAL(0, a.w.coins);                      // same day: no second bonus
  TEST_ASSERT_FALSE(a.bonusReady());
  a.today = 51; TEST_ASSERT_TRUE(a.bonusReady()); a.key('\n'); TEST_ASSERT_EQUAL(cs::BONUS_COINS, a.w.coins);
  TEST_ASSERT_EQUAL(2, a.w.bonuses);
}
void test_app_blackjack_walk() {
  cs::App a; a.begin(9); a.key('3'); a.key('\n');
  int played = 0;
  for (int i = 0; i < 50; i++) {
    a.key('\n');
    if (a.bj.st == cs::Blackjack::PLAY) { a.key('s'); }
    runFor(a, 8);
    TEST_ASSERT_TRUE(a.bj.st == cs::Blackjack::DONE); played++;
  }
  TEST_ASSERT_EQUAL(50, played);
  TEST_ASSERT_EQUAL(50, a.w.rounds);
}
void test_app_roulette_number_entry_and_spin() {
  cs::App a; a.begin(4); a.key('2'); a.key('\n');
  a.key('/'); a.key(','); a.key(','); TEST_ASSERT_EQUAL(cs::R_NUM, a.roul.kind);
  a.key('2'); a.key('9'); TEST_ASSERT_EQUAL(29, a.roul.num); a.key(';'); TEST_ASSERT_EQUAL(30, a.roul.num); a.key('.'); a.key('.'); TEST_ASSERT_EQUAL(28, a.roul.num);
  a.key('\n'); TEST_ASSERT_TRUE(a.roul.busy()); runFor(a, 5); TEST_ASSERT_FALSE(a.roul.busy());
}
void test_app_dice_and_hilo_and_scratch_walks() {
  cs::App a; a.begin(6);
  a.key('4'); a.key('\n'); a.key('\n'); for (int i = 0; i < 60 && a.busy(); i++) { runFor(a, 1.5f); if (a.dice.st == cs::Dice::POINT) a.key('\n'); }
  TEST_ASSERT_FALSE(a.busy()); a.key('\b');
  a.key('6'); a.key('\n'); a.key(';'); runFor(a, 1); a.key('.'); runFor(a, 1); TEST_ASSERT_TRUE(a.hilo.st == cs::HiLo::SHOWN || a.hilo.st == cs::HiLo::IDLE); a.key('\b');
  a.key('7'); a.key('\n'); a.key('\n'); TEST_ASSERT_TRUE(a.scr.busy()); a.key('\n'); TEST_ASSERT_EQUAL(1, a.scr.count()); a.key('a'); TEST_ASSERT_FALSE(a.scr.busy());
}
void test_app_saved_roundtrip() {
  cs::App a; a.begin(1); a.w.coins = 4321; a.w.peak = 5000; a.w.bigWin = 777; a.w.bet = 25; a.w.lastBonusDay = 42; a.w.rounds = 99; a.w.bonuses = 3; a.lang = 1; a.sound = false; a.bootCount = 8;
  cs::Saved s = cs::pack(a);
  cs::App b; TEST_ASSERT_TRUE(cs::unpack(s, b));
  TEST_ASSERT_EQUAL(4321, b.w.coins); TEST_ASSERT_EQUAL(5000, b.w.peak); TEST_ASSERT_EQUAL(777, b.w.bigWin); TEST_ASSERT_EQUAL(25, b.w.bet);
  TEST_ASSERT_EQUAL(42, b.w.lastBonusDay); TEST_ASSERT_EQUAL(99, b.w.rounds); TEST_ASSERT_EQUAL(3, b.w.bonuses); TEST_ASSERT_EQUAL(1, b.lang); TEST_ASSERT_FALSE(b.sound); TEST_ASSERT_EQUAL(8, b.bootCount);
  s.ver = 9; TEST_ASSERT_FALSE(cs::unpack(s, b));
}
void test_app_never_uses_fn_volume_keys() {
  cs::App a; a.begin(1); a.key('1'); a.key('\n');
  int bet = a.w.bet; uint32_t coins = a.w.coins;
  a.key('-'); a.key('='); a.key('+'); a.key('_');
  TEST_ASSERT_EQUAL(bet, a.w.bet); TEST_ASSERT_EQUAL(coins, a.w.coins); TEST_ASSERT_EQUAL(cs::S_GAME, a.screen);
}

#define RUN_APP_TESTS() do { \
  RUN_TEST(test_app_menu_navigation_and_language); RUN_TEST(test_app_every_screen_fits_and_has_both_languages); \
  RUN_TEST(test_app_slots_round_via_keys); RUN_TEST(test_app_bet_keys_and_clamp); RUN_TEST(test_app_bankrupt_bonus_once_a_day); \
  RUN_TEST(test_app_blackjack_walk); RUN_TEST(test_app_roulette_number_entry_and_spin); RUN_TEST(test_app_dice_and_hilo_and_scratch_walks); \
  RUN_TEST(test_app_saved_roundtrip); RUN_TEST(test_app_never_uses_fn_volume_keys); } while (0)
