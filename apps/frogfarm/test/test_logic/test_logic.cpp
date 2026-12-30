#include <algorithm>
#include <unity.h>
#include <stdio.h>
#include <string>
#include "app.h"
using namespace ff;

void setUp() {}
void tearDown() {}

static uint32_t gs = 99;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }

// ---- economy ----
void test_income_grows_faster_than_merging_loses() {
  TEST_ASSERT_EQUAL(500, incomeMilli(1));
  TEST_ASSERT_EQUAL(0, incomeMilli(0));
  TEST_ASSERT_EQUAL(0, incomeMilli(MAXLV + 1));
  for (int lv = 1; lv < MAXLV; lv++) TEST_ASSERT_TRUE(incomeMilli(lv + 1) > 2 * incomeMilli(lv));   // merging always pays
}
void test_price_rises_and_is_capped() {
  TEST_ASSERT_EQUAL(10, buyPrice(0));
  for (uint32_t i = 0; i < 400; i++) TEST_ASSERT_TRUE(buyPrice(i + 1) >= buyPrice(i));
  TEST_ASSERT_TRUE(buyPrice(30) > buyPrice(10) * 5);
  TEST_ASSERT_TRUE(buyPrice(100000) <= CAP_COINS);
}
void test_buy() {
  Farm f; f.milli = 25 * MILLI;
  TEST_ASSERT_TRUE(f.buy(3));
  TEST_ASSERT_EQUAL(1, f.cell[3]);
  TEST_ASSERT_EQUAL(15 * MILLI, f.milli);
  TEST_ASSERT_EQUAL(1, f.bought);
  TEST_ASSERT_FALSE(f.buy(3));            // occupied
  TEST_ASSERT_FALSE(f.buy(NCELL));        // out of range
  TEST_ASSERT_FALSE(f.buy(-1));
  f.milli = 10 * MILLI;                   // second frog costs 11
  TEST_ASSERT_FALSE(f.buy(4));
  TEST_ASSERT_EQUAL(10 * MILLI, f.milli); // a failed buy takes nothing
  f.milli = 11 * MILLI;
  TEST_ASSERT_TRUE(f.buy(4));
  TEST_ASSERT_EQUAL(0, f.milli);
}
void test_cannot_buy_on_full_board() {
  Farm f; f.milli = 1000000 * MILLI;
  for (int i = 0; i < NCELL; i++) f.cell[i] = 1;
  TEST_ASSERT_FALSE(f.canBuy());
  TEST_ASSERT_EQUAL(-1, f.firstEmpty());
}
void test_tick_is_exact() {
  Farm f; f.cell[0] = 1;                  // 0.5 coin/s = 500 milli/s
  for (int i = 0; i < 1000; i++) f.tick(1);   // 1000 ms in 1 ms steps
  TEST_ASSERT_EQUAL(500, f.milli);
  Farm g; g.cell[0] = 1;
  for (int i = 0; i < 400; i++) g.tick(25);   // 10 s in 25 ms steps (the 25 ms frame would round 12.5 away)
  TEST_ASSERT_EQUAL(5000, g.milli);
  Farm h; h.cell[0] = 3; h.cell[1] = 2;   // 3.125 + 1.25 coin/s
  h.tick(1000);
  TEST_ASSERT_EQUAL(incomeMilli(3) + incomeMilli(2), h.milli);
  Farm z; TEST_ASSERT_EQUAL(0, z.tick(5000));   // no frogs, no coins
}
void test_cap() {
  Farm f; f.cell[0] = MAXLV; f.milli = CAP_COINS * MILLI - 5;
  f.tick(100000);
  TEST_ASSERT_EQUAL(CAP_COINS * MILLI, f.milli);
}

// ---- merging ----
void test_merge_equal_pair() {
  Farm f; f.cell[2] = 4; f.cell[7] = 4;
  TEST_ASSERT_TRUE(f.canMerge(2, 7));
  TEST_ASSERT_EQUAL(D_MERGED, f.drop(2, 7));
  TEST_ASSERT_EQUAL(0, f.cell[2]);
  TEST_ASSERT_EQUAL(5, f.cell[7]);
  TEST_ASSERT_EQUAL(1, f.merges);
  TEST_ASSERT_EQUAL(5, f.best);
}
void test_no_merge_of_different_or_same_cell_or_max() {
  Farm f; f.cell[0] = 2; f.cell[1] = 3; f.cell[5] = MAXLV; f.cell[6] = MAXLV;
  TEST_ASSERT_FALSE(f.canMerge(0, 1));
  TEST_ASSERT_FALSE(f.canMerge(0, 0));
  TEST_ASSERT_FALSE(f.canMerge(5, 6));      // the top level does not merge
  TEST_ASSERT_FALSE(f.canMerge(0, 9));      // empty target
  TEST_ASSERT_FALSE(f.canMerge(-1, 0));
  TEST_ASSERT_EQUAL(D_SWAPPED, f.drop(0, 1));
  TEST_ASSERT_EQUAL(3, f.cell[0]);
  TEST_ASSERT_EQUAL(2, f.cell[1]);
  TEST_ASSERT_EQUAL(D_NONE, f.drop(5, 6) == D_SWAPPED ? D_NONE : D_SWAPPED);   // equal max frogs swap harmlessly
  TEST_ASSERT_EQUAL(MAXLV, f.cell[5]); TEST_ASSERT_EQUAL(MAXLV, f.cell[6]);
}
void test_move_to_empty_and_invalid() {
  Farm f; f.cell[0] = 6;
  TEST_ASSERT_EQUAL(D_MOVED, f.drop(0, 9));
  TEST_ASSERT_EQUAL(0, f.cell[0]); TEST_ASSERT_EQUAL(6, f.cell[9]);
  TEST_ASSERT_EQUAL(D_NONE, f.drop(0, 1));      // nothing to lift
  TEST_ASSERT_EQUAL(D_NONE, f.drop(9, 9));
  TEST_ASSERT_EQUAL(D_NONE, f.drop(9, 99));
  TEST_ASSERT_EQUAL(0, f.merges);
}
void test_chain_to_max_and_conserved_value() {
  // 2^(MAXLV-1) level-1 frogs make one top frog: merging by hand through all levels never loses a frog
  Farm f; f.cell[0] = 1; f.cell[1] = 1;
  for (int lv = 1; lv < MAXLV; lv++) {
    f.cell[0] = lv; f.cell[1] = lv;
    TEST_ASSERT_EQUAL(D_MERGED, f.drop(1, 0));
    TEST_ASSERT_EQUAL(lv + 1, f.cell[0]);
    TEST_ASSERT_EQUAL(0, f.cell[1]);
  }
  TEST_ASSERT_EQUAL(MAXLV, f.best);
  TEST_ASSERT_EQUAL(MAXLV - 1, f.merges);
}
void test_find_pair() {
  Farm f; int a, b;
  f.cell[0] = 1; f.cell[3] = 2; f.cell[8] = 3;
  TEST_ASSERT_FALSE(f.findPair(a, b));
  f.cell[12] = 2;
  TEST_ASSERT_TRUE(f.findPair(a, b));
  TEST_ASSERT_EQUAL(3, a); TEST_ASSERT_EQUAL(12, b);
}

// ---- offline ----
void test_offline_half_rate_and_cap() {
  Farm f; f.cell[0] = 3;                   // 3.125 coin/s
  uint64_t g = f.offline(100);             // 100 s at half rate
  TEST_ASSERT_EQUAL(incomeMilli(3) * 100 / 2, g);
  TEST_ASSERT_EQUAL(g, f.milli);
  Farm h; h.cell[0] = 3;
  uint64_t cap = h.offline(30 * 24 * 3600);   // a month counts as 8 hours
  Farm k; k.cell[0] = 3;
  TEST_ASSERT_EQUAL(k.offline(OFFLINE_MAX_S), cap);
  Farm z; z.cell[0] = 3;
  TEST_ASSERT_EQUAL(0, z.offline(0));
  TEST_ASSERT_EQUAL(0, z.offline(-500));   // the clock went backwards
  Farm e; TEST_ASSERT_EQUAL(0, e.offline(3600));   // no frogs
}

// ---- number format ----
static std::string F(uint64_t v) { char b[20]; fmtNum(v, b, sizeof b); return b; }
void test_fmt() {
  TEST_ASSERT_EQUAL_STRING("0", F(0).c_str());
  TEST_ASSERT_EQUAL_STRING("9999", F(9999).c_str());
  TEST_ASSERT_EQUAL_STRING("10.0K", F(10000).c_str());
  TEST_ASSERT_EQUAL_STRING("12.3K", F(12345).c_str());
  TEST_ASSERT_EQUAL_STRING("999K", F(999000).c_str());
  TEST_ASSERT_EQUAL_STRING("99.9K", F(99999).c_str());
  TEST_ASSERT_EQUAL_STRING("999K", F(999999).c_str());
  TEST_ASSERT_EQUAL_STRING("99.9B", F(99999999999ull).c_str());
  TEST_ASSERT_EQUAL_STRING("1.50M", F(1500000).c_str());
  TEST_ASSERT_EQUAL_STRING("2.00B", F(2000000000ull).c_str());
  for (uint64_t v : {1ull, 99999ull, 123456789ull, 900000000000000ull}) TEST_ASSERT_TRUE(F(v).size() <= 6);
}

// ---- save ----
void test_save_roundtrip() {
  App a; a.begin(fake, nullptr, 1800000000);
  a.farm.cell[0] = 5; a.farm.cell[19] = 12; a.farm.milli = 123456789; a.farm.bought = 77; a.farm.merges = 40; a.farm.best = 12;
  a.set.lang = 0; a.set.sound = 0; a.unixNow = 1800000500;
  Saved s = a.pack();
  TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(fake, &s, 1800000500);
  TEST_ASSERT_EQUAL(5, b.farm.cell[0]); TEST_ASSERT_EQUAL(12, b.farm.cell[19]);
  TEST_ASSERT_EQUAL(77, b.farm.bought); TEST_ASSERT_EQUAL(40, b.farm.merges); TEST_ASSERT_EQUAL(12, b.farm.best);
  TEST_ASSERT_EQUAL(0, b.set.lang); TEST_ASSERT_EQUAL(0, b.set.sound);
  TEST_ASSERT_EQUAL(123456789, (long)b.farm.milli);   // 500 s gap < 1 min? no: 500 s, but see next test for the away card
}
void test_save_rejects_garbage() {
  App a; a.begin(fake, nullptr, 0);
  Saved s = a.pack();
  TEST_ASSERT_TRUE(valid(s));
  Saved bad = s; bad.cell[3] = 13; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.ver = 2; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.set.lang = 5; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.best = 99; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.milli = ~0ull; TEST_ASSERT_FALSE(valid(bad));
  App b; b.begin(fake, &bad, 0);                     // a bad save falls back to a fresh farm
  TEST_ASSERT_EQUAL(1, b.farm.count());
  TEST_ASSERT_EQUAL(20, (int)b.farm.coins());
}
void test_fresh_start() {
  App a; a.begin(fake, nullptr, 1800000000);
  TEST_ASSERT_EQUAL(1, a.farm.count());
  TEST_ASSERT_EQUAL(20, (int)a.farm.coins());
  TEST_ASSERT_TRUE(a.dirty);
  TEST_ASSERT_EQUAL(App::PLAY, a.scr);
}
void test_away_card_and_offline_on_load() {
  App a; a.begin(fake, nullptr, 1800000000);
  a.farm.cell[0] = 4; a.farm.milli = 0; a.unixNow = 1800000000;
  Saved s = a.pack();
  App b; b.begin(fake, &s, 1800000000 + 3600);
  uint64_t expect = incomeMilli(4) * 3600 / 2 + incomeMilli(1) * 3600 / 2;   // the fresh farm's level-1 frog is still on cell 7
  TEST_ASSERT_EQUAL(App::AWAY, b.scr);
  TEST_ASSERT_EQUAL((long)expect, (long)b.awayMilli);
  Input ok; ok.ok = true; b.update(ok, 16);
  TEST_ASSERT_EQUAL(App::PLAY, b.scr);
  App c; c.begin(fake, &s, 1800000000 + 30);          // under a minute: no card
  TEST_ASSERT_EQUAL(App::PLAY, c.scr);
  App d; d.begin(fake, &s, 0);                        // no clock: no offline income
  TEST_ASSERT_EQUAL(App::PLAY, d.scr);
}

// ---- app walks ----
static uint32_t T = 0;
static void step(App& a, Input in) { a.update(in, T += 33); }
static Input K(char c) { Input in; if (c == 'o') in.ok = true; if (c == 'u') in.up = true; if (c == 'd') in.down = true; if (c == 'l') in.left = true; if (c == 'r') in.right = true; if (c == 'x') in.back = true; if (c == 'b') in.buy = true; if (c == 't') in.menu = true; return in; }
void test_pick_and_merge_by_keys() {
  App a; a.begin(fake, nullptr, 0);
  a.farm.milli = 100 * MILLI; a.farm.cell[7] = 0; a.farm.bought = 0; a.cur = 0;
  step(a, K('o'));                                    // Enter on an empty cell buys there
  TEST_ASSERT_EQUAL(1, a.farm.cell[0]);
  step(a, K('r')); step(a, K('o'));
  TEST_ASSERT_EQUAL(1, a.farm.cell[1]);
  step(a, K('l')); step(a, K('o'));                   // pick the frog on 0
  TEST_ASSERT_EQUAL(0, a.held);
  step(a, K('r')); step(a, K('o'));                   // drop on 1: merge
  TEST_ASSERT_EQUAL(2, a.farm.cell[1]);
  TEST_ASSERT_EQUAL(0, a.farm.cell[0]);
  TEST_ASSERT_EQUAL(-1, a.held);
  TEST_ASSERT_TRUE(a.dirty);
}
void test_cancel_and_buy_key_and_menu() {
  App a; a.begin(fake, nullptr, 0);
  a.cur = 7;
  step(a, K('o')); TEST_ASSERT_EQUAL(7, a.held);
  step(a, K('x')); TEST_ASSERT_EQUAL(-1, a.held);
  int before = a.farm.count(); a.farm.milli = 100 * MILLI;
  step(a, K('b')); TEST_ASSERT_EQUAL(before + 1, a.farm.count());
  step(a, K('t')); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  step(a, K('d')); step(a, K('o'));                   // language
  TEST_ASSERT_EQUAL(0, a.set.lang);
  step(a, K('t')); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
}
void test_cursor_wraps_and_stays_on_board() {
  App a; a.begin(fake, nullptr, 0);
  a.cur = 0; step(a, K('l')); TEST_ASSERT_EQUAL(COLS - 1, a.cur);
  step(a, K('r')); TEST_ASSERT_EQUAL(0, a.cur);
  step(a, K('u')); TEST_ASSERT_EQUAL((ROWS - 1) * COLS, a.cur);
  for (int i = 0; i < 100; i++) { step(a, K("udlr"[i & 3])); TEST_ASSERT_TRUE(a.cur >= 0 && a.cur < NCELL); }
}
void test_reset_needs_two_enters() {
  App a; a.begin(fake, nullptr, 0);
  a.farm.cell[0] = 9; a.farm.milli = 5000 * MILLI;
  step(a, K('t')); step(a, K('d')); step(a, K('d')); step(a, K('d'));
  step(a, K('o')); TEST_ASSERT_EQUAL(9, a.farm.cell[0]);   // armed only
  step(a, K('o')); TEST_ASSERT_EQUAL(0, a.farm.cell[0]);
  TEST_ASSERT_EQUAL(20, (int)a.farm.coins());
}
void test_income_in_app_time() {
  App a; a.begin(fake, nullptr, 0);
  a.farm.cell[0] = 4; a.farm.milli = 0;
  uint64_t inc = a.farm.income();
  step(a, Input()); a.farm.milli = 0; a.farm.rem = 0;   // the first frame only starts the clock
  for (int i = 0; i < 100; i++) step(a, Input());     // 100 frames of 33 ms = 3.3 s
  TEST_ASSERT_EQUAL((long)(inc * 3300 / 1000), (long)a.farm.milli);
}
void test_tones_queue_and_mute() {
  App a; a.begin(fake, nullptr, 0);
  a.set.sound = 0; a.tone(500, 10);
  int hz, ms; TEST_ASSERT_FALSE(a.takeTone(1000, hz, ms));
  a.set.sound = 1; a.tone(500, 10); a.tone(600, 10);
  TEST_ASSERT_TRUE(a.takeTone(1000, hz, ms)); TEST_ASSERT_EQUAL(500, hz);
  TEST_ASSERT_FALSE(a.takeTone(1001, hz, ms));      // still playing the first note
  TEST_ASSERT_TRUE(a.takeTone(1100, hz, ms)); TEST_ASSERT_EQUAL(600, hz);
}

// ---- drawing stays on the screen ----
struct Probe : gx::Gfx {
  int bad = 0, calls = 0;
  void chk(int x, int y, int w, int h) { calls++; if (x < 0 || y < 0 || x + w > W || y + h > H) { bad++; if (getenv("PROBE")) printf("OUT %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int x0, int y0, int x1, int y1, uint16_t) override { chk(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t) override { chk(std::min({a, c, e}), std::min({b, d, f}), 1, 1); }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, 6 * size * (int)strlen(s), 8 * size); }
};
void test_every_level_and_screen_draws_inside_the_screen() {
  for (int lang = 0; lang < 2; lang++) {
    App a; a.begin(fake, nullptr, 0); a.set.lang = lang;
    for (int i = 0; i < NCELL; i++) a.farm.cell[i] = (i % MAXLV) + 1;
    a.farm.milli = 99999999999ull * 1000; a.farm.bought = 20;
    for (int cur : {0, 4, 7, 19}) {
      a.cur = cur; a.held = (cur + 3) % NCELL;
      Probe p; a.draw(p);
      TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "play screen leaves the display");
      TEST_ASSERT_TRUE(p.calls > 100);
    }
    a.held = -1; a.scr = App::MENU;
    for (int s = 0; s < 4; s++) { a.sel = s; Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    a.scr = App::AWAY; a.awayMilli = 1234567ull * 1000;
    Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad);
  }
}
void test_names_exist() {
  App a;
  for (int lang = 0; lang < 2; lang++) { a.set.lang = lang; for (int lv = 1; lv <= MAXLV; lv++) TEST_ASSERT_TRUE(strlen(a.name(lv)) > 2); }
  TEST_ASSERT_TRUE(MAXLV >= 10);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_income_grows_faster_than_merging_loses);
  RUN_TEST(test_price_rises_and_is_capped);
  RUN_TEST(test_buy);
  RUN_TEST(test_cannot_buy_on_full_board);
  RUN_TEST(test_tick_is_exact);
  RUN_TEST(test_cap);
  RUN_TEST(test_merge_equal_pair);
  RUN_TEST(test_no_merge_of_different_or_same_cell_or_max);
  RUN_TEST(test_move_to_empty_and_invalid);
  RUN_TEST(test_chain_to_max_and_conserved_value);
  RUN_TEST(test_find_pair);
  RUN_TEST(test_offline_half_rate_and_cap);
  RUN_TEST(test_fmt);
  RUN_TEST(test_save_roundtrip);
  RUN_TEST(test_save_rejects_garbage);
  RUN_TEST(test_fresh_start);
  RUN_TEST(test_away_card_and_offline_on_load);
  RUN_TEST(test_pick_and_merge_by_keys);
  RUN_TEST(test_cancel_and_buy_key_and_menu);
  RUN_TEST(test_cursor_wraps_and_stays_on_board);
  RUN_TEST(test_reset_needs_two_enters);
  RUN_TEST(test_income_in_app_time);
  RUN_TEST(test_tones_queue_and_mute);
  RUN_TEST(test_every_level_and_screen_draws_inside_the_screen);
  RUN_TEST(test_names_exist);
  return UNITY_END();
}
