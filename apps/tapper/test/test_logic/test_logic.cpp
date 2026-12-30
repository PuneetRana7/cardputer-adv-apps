#include <algorithm>
#include <unity.h>
#include <stdio.h>
#include <string>
#include "app.h"
using namespace tp;

void setUp() {}
void tearDown() {}

static uint32_t gs = 4242;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }

static Game G() { Game g; g.rng.src = fake; return g; }

// ---- values and prices ----
void test_first_tap_is_one_coin() {
  Game g = G();
  TEST_ASSERT_EQUAL(1, g.base()); TEST_ASSERT_EQUAL(1, g.perTap());
  TapResult r = g.tap();
  TEST_ASSERT_EQUAL(1, r.gain); TEST_ASSERT_FALSE(r.crit);
  TEST_ASSERT_EQUAL(1, g.coins); TEST_ASSERT_EQUAL(1, g.total); TEST_ASSERT_EQUAL(1, g.taps);
}
void test_power_and_multiplier() {
  Game g = G();
  g.up[UP_POWER] = 4; TEST_ASSERT_EQUAL(5, g.base());
  g.up[UP_MULT] = 3;  TEST_ASSERT_EQUAL(40, g.base());      // (1 + 4) x 2^3
  g.up[UP_POWER] = MAXLV[UP_POWER]; g.up[UP_MULT] = MAXLV[UP_MULT];
  TEST_ASSERT_EQUAL((uint64_t)61 << 15, g.base());
  TEST_ASSERT_TRUE(g.base() * 220 / 100 * CRIT_FACTOR < CAP);   // the biggest tap fits
}
void test_costs_grow() {
  TEST_ASSERT_EQUAL(10, cost(UP_POWER, 0));
  TEST_ASSERT_EQUAL(15, cost(UP_POWER, 1));
  for (int u = 0; u < NUP; u++) {
    for (int l = 0; l < MAXLV[u]; l++) TEST_ASSERT_TRUE(cost(u, l + 1) > cost(u, l));
    TEST_ASSERT_TRUE(cost(u, MAXLV[u]) < CAP);
  }
  TEST_ASSERT_EQUAL(CAP, cost(99, 0));
}
void test_buy_spends_and_checks() {
  Game g = G(); g.coins = 25; g.total = 25;
  TEST_ASSERT_TRUE(g.canBuy(UP_POWER));
  TEST_ASSERT_TRUE(g.buy(UP_POWER));
  TEST_ASSERT_EQUAL(1, g.up[UP_POWER]); TEST_ASSERT_EQUAL(15, g.coins);
  TEST_ASSERT_TRUE(g.buy(UP_POWER));                       // 15
  TEST_ASSERT_EQUAL(0, g.coins);
  TEST_ASSERT_FALSE(g.buy(UP_POWER));                      // no money, nothing taken
  TEST_ASSERT_EQUAL(2, g.up[UP_POWER]); TEST_ASSERT_EQUAL(0, g.coins);
  TEST_ASSERT_FALSE(g.buy(-1)); TEST_ASSERT_FALSE(g.buy(NUP));
  TEST_ASSERT_EQUAL(25, g.total);                       // spending does not reduce the lifetime total
}
void test_max_level() {
  Game g = G(); g.coins = CAP; g.total = CAP;
  g.up[UP_CRIT] = MAXLV[UP_CRIT] - 1;
  TEST_ASSERT_TRUE(g.buy(UP_CRIT));
  TEST_ASSERT_TRUE(g.maxed(UP_CRIT));
  TEST_ASSERT_FALSE(g.canBuy(UP_CRIT));
  TEST_ASSERT_FALSE(g.buy(UP_CRIT));
  TEST_ASSERT_EQUAL(0, g.price(UP_CRIT));
  TEST_ASSERT_EQUAL(40, g.critPct());
}
void test_cap_on_coins() {
  Game g = G(); g.coins = CAP - 3; g.total = CAP - 3; g.up[UP_POWER] = 20;
  g.tap();
  TEST_ASSERT_EQUAL(CAP, g.coins); TEST_ASSERT_EQUAL(CAP, g.total);
}

// ---- crit ----
void test_crit_rate_matches_level() {
  for (int lv : {0, 1, 5, 10}) {
    Game g = G(); g.up[UP_CRIT] = lv;
    int c = 0; const int N = 100000;
    for (int i = 0; i < N; i++) { g.sinceTap = 100000; g.combo = 0; if (g.tap().crit) c++; }
    double e = N * (lv * CRIT_PCT_PER_LEVEL) / 100.0;
    TEST_ASSERT_TRUE(fabs(c - e) < 5 * sqrt(e + 1) + 1);
    if (lv == 0) TEST_ASSERT_EQUAL(0, c);
  }
}
void test_crit_pays_factor() {
  Game g = G(); g.up[UP_CRIT] = 10; g.up[UP_POWER] = 9;     // 40 % crits, tap = 10
  bool seenCrit = false, seenPlain = false;
  for (int i = 0; i < 200; i++) {
    g.sinceTap = 100000; g.combo = 0;
    TapResult r = g.tap();
    if (r.crit) { seenCrit = true; TEST_ASSERT_EQUAL(10 * CRIT_FACTOR, r.gain); }
    else { seenPlain = true; TEST_ASSERT_EQUAL(10, r.gain); }
  }
  TEST_ASSERT_TRUE(seenCrit && seenPlain);
}

// ---- combo ----
void test_combo_builds_with_fast_taps() {
  Game g = G();
  for (int i = 1; i <= 10; i++) { g.tap(); g.tick(100); }
  TEST_ASSERT_EQUAL(10, g.combo);
  TEST_ASSERT_EQUAL(130, g.comboPct());
  uint64_t before = g.coins; TapResult r = g.tap();
  TEST_ASSERT_EQUAL(11, r.combo);
  TEST_ASSERT_EQUAL(133, g.comboPct());
  TEST_ASSERT_EQUAL(1, r.gain);                                    // 1 x 1.33 truncates; with power it shows
  g.up[UP_POWER] = 99; (void)before;
}
void test_combo_pays_more_with_power() {
  Game g = G(); g.up[UP_POWER] = 9;
  uint64_t first = g.tap().gain; TEST_ASSERT_EQUAL(10, first);
  for (int i = 0; i < 39; i++) { g.tick(100); g.tap(); }
  TEST_ASSERT_EQUAL(COMBO_MAX, g.combo);
  g.tick(100);
  TEST_ASSERT_EQUAL(10 * 220 / 100, g.tap().gain);                 // x2.2 at the cap
  TEST_ASSERT_EQUAL(COMBO_MAX, g.combo);                           // does not grow past the cap
  TEST_ASSERT_EQUAL(COMBO_MAX, g.bestCombo);
}
void test_combo_decays_when_idle() {
  Game g = G();
  for (int i = 0; i < 20; i++) { g.tap(); g.tick(100); }
  TEST_ASSERT_EQUAL(20, g.combo);
  g.tick(800);                                                     // total rest 900 ms: still held
  TEST_ASSERT_EQUAL(20, g.combo);
  g.tick(80 * 5 + 1);
  TEST_ASSERT_TRUE(g.combo < 20 && g.combo >= 14);
  g.tick(5000);
  TEST_ASSERT_EQUAL(0, g.combo);
  TEST_ASSERT_EQUAL(20, g.bestCombo);
}
void test_slow_tap_halves_combo() {
  Game g = G();
  for (int i = 0; i < 10; i++) { g.tap(); g.tick(100); }
  g.tick(600);                                                     // 0.7 s since the last tap: past the 0.6 s window, before decay
  g.tap();
  TEST_ASSERT_EQUAL(5, g.combo);
}

// ---- auto tap ----
void test_auto_tap_exact() {
  Game g = G(); g.up[UP_AUTO] = 1;
  int n = 0; for (int i = 0; i < 1000; i++) n += g.tick(1);      // 1 s in 1 ms steps
  TEST_ASSERT_EQUAL(1, n); TEST_ASSERT_EQUAL(1, g.coins);
  Game h = G(); h.up[UP_AUTO] = 3; h.up[UP_POWER] = 1;                // 3 taps/s of 2 coins
  n = 0; for (int i = 0; i < 400; i++) n += h.tick(25);          // 10 s in 25 ms frames
  TEST_ASSERT_EQUAL(30, n); TEST_ASSERT_EQUAL(60, h.coins);
  TEST_ASSERT_EQUAL(6, h.perSecond());
  TEST_ASSERT_EQUAL(60, h.total);
  Game z = G(); TEST_ASSERT_EQUAL(0, z.tick(10000)); TEST_ASSERT_EQUAL(0, z.coins);
}
void test_auto_tap_does_not_crit_or_combo() {
  Game g = G(); g.up[UP_AUTO] = 5; g.up[UP_CRIT] = 10;
  g.tick(2000);
  TEST_ASSERT_EQUAL(10, g.coins);
  TEST_ASSERT_EQUAL(0, g.combo); TEST_ASSERT_EQUAL(0, g.taps);
}
void test_offline() {
  Game g = G(); g.up[UP_AUTO] = 2; g.up[UP_POWER] = 4;                 // 2 x 5 = 10 coins/s
  TEST_ASSERT_EQUAL(10, g.perSecond());
  TEST_ASSERT_EQUAL(10 * 100 / 2, g.offline(100));
  Game h = G(); h.up[UP_AUTO] = 2;
  uint64_t cap = h.offline(30 * 24 * 3600);
  Game k = G(); k.up[UP_AUTO] = 2;
  TEST_ASSERT_EQUAL(k.offline(OFFLINE_MAX_S), cap);
  TEST_ASSERT_EQUAL(2 * 28800 / 2, cap);
  Game z = G(); TEST_ASSERT_EQUAL(0, z.offline(3600));           // no auto tap, no offline income
  TEST_ASSERT_EQUAL(0, k.offline(-5));
}

// ---- format ----
static std::string F(uint64_t v) { char b[20]; fmtNum(v, b, sizeof b); return b; }
void test_fmt() {
  TEST_ASSERT_EQUAL_STRING("0", F(0).c_str());
  TEST_ASSERT_EQUAL_STRING("9999", F(9999).c_str());
  TEST_ASSERT_EQUAL_STRING("10.0K", F(10000).c_str());
  TEST_ASSERT_EQUAL_STRING("99.9K", F(99999).c_str());
  TEST_ASSERT_EQUAL_STRING("999K", F(999999).c_str());
  TEST_ASSERT_EQUAL_STRING("1.50M", F(1500000).c_str());
  TEST_ASSERT_EQUAL_STRING("1.00Q", F(1000000000000000ull).c_str());
  TEST_ASSERT_EQUAL_STRING("1.00E", F(CAP).c_str());
  for (uint64_t v : {1ull, 99999ull, 123456789ull, 987654321987ull, CAP}) TEST_ASSERT_TRUE(F(v).size() <= 6);
}

// ---- save ----
void test_save_roundtrip() {
  App a; a.begin(fake, nullptr, 1800000000);
  a.game.up[UP_POWER] = 12; a.game.up[UP_AUTO] = 7; a.game.up[UP_MULT] = 3; a.game.up[UP_CRIT] = 5;
  a.game.coins = 123456; a.game.total = 999999; a.game.taps = 4321; a.game.crits = 99; a.game.bestCombo = 33;
  a.set.lang = 0; a.set.sound = 0; a.unixNow = 1800000010;
  Saved s = a.pack();
  TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(fake, &s, 1800000010);
  for (int i = 0; i < NUP; i++) TEST_ASSERT_EQUAL(a.game.up[i], b.game.up[i]);
  TEST_ASSERT_EQUAL(123456, b.game.coins); TEST_ASSERT_EQUAL(999999, b.game.total);
  TEST_ASSERT_EQUAL(4321, b.game.taps); TEST_ASSERT_EQUAL(99, b.game.crits); TEST_ASSERT_EQUAL(33, b.game.bestCombo);
  TEST_ASSERT_EQUAL(0, b.set.lang); TEST_ASSERT_EQUAL(0, b.set.sound);
}
void test_save_rejects_garbage() {
  App a; a.begin(fake, nullptr, 0);
  Saved s = a.pack(); TEST_ASSERT_TRUE(valid(s));
  Saved bad = s; bad.up[UP_MULT] = 16; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.ver = 9; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.set.sound = 2; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.coins = 10; bad.total = 5; TEST_ASSERT_FALSE(valid(bad));    // spent more than earned
  bad = s; bad.coins = ~0ull; bad.total = ~0ull; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.bestCombo = 200; TEST_ASSERT_FALSE(valid(bad));
  App b; b.begin(fake, &bad, 0);
  TEST_ASSERT_EQUAL(0, b.game.coins);
}
void test_away_card() {
  App a; a.begin(fake, nullptr, 1800000000);
  a.game.up[UP_AUTO] = 4; a.unixNow = 1800000000;
  Saved s = a.pack();
  App b; b.begin(fake, &s, 1800000000 + 7200);
  TEST_ASSERT_EQUAL(App::AWAY, b.scr);
  TEST_ASSERT_EQUAL(4 * 7200 / 2, b.awayCoins);
  Input t; t.taps = 1; b.update(t, 10);
  TEST_ASSERT_EQUAL(App::PLAY, b.scr);
  TEST_ASSERT_EQUAL(0, b.game.taps);                                 // the closing key is not a tap
  App c; c.begin(fake, &s, 1800000000 + 20); TEST_ASSERT_EQUAL(App::PLAY, c.scr);
  App d; d.begin(fake, &s, 0); TEST_ASSERT_EQUAL(App::PLAY, d.scr);
  a.game.up[UP_AUTO] = 0; Saved n = a.pack(); App e; e.begin(fake, &n, 1800000000 + 7200); TEST_ASSERT_EQUAL(App::PLAY, e.scr);
}

// ---- app walks ----
static uint32_t T = 0;
static void step(App& a, Input in = Input()) { a.update(in, T += 33); }
static Input TAP(int n = 1) { Input i; i.taps = n; return i; }
static Input BUY(int n) { Input i; i.buy = n; return i; }
void test_any_key_taps_and_effects_fire() {
  App a; a.begin(fake, nullptr, 0);
  step(a);
  step(a, TAP());
  TEST_ASSERT_EQUAL(1, a.game.taps); TEST_ASSERT_EQUAL(1, a.game.coins);
  TEST_ASSERT_TRUE(a.shakeMs > 0); TEST_ASSERT_TRUE(a.pressMs > 0); TEST_ASSERT_TRUE(a.livePops() >= 1);
  int hz, ms; TEST_ASSERT_TRUE(a.takeTone(100000, hz, ms)); TEST_ASSERT_TRUE(hz > 300);
  TEST_ASSERT_TRUE(a.dirty);
  step(a, TAP(3)); TEST_ASSERT_EQUAL(4, a.game.taps);
  step(a, TAP(50)); TEST_ASSERT_EQUAL(8, a.game.taps);               // a scan can not inject an unlimited burst
}
void test_buy_keys_and_denied_tone() {
  App a; a.begin(fake, nullptr, 0);
  step(a);
  a.game.coins = a.game.total = 30;
  step(a, BUY(1)); TEST_ASSERT_EQUAL(1, a.game.up[UP_POWER]); TEST_ASSERT_EQUAL(20, a.game.coins);
  step(a, BUY(4)); TEST_ASSERT_EQUAL(0, a.game.up[UP_CRIT]); TEST_ASSERT_EQUAL(20, a.game.coins);   // too expensive: 150
  int hz, ms; bool low = false; for (uint32_t tt = 1000000; tt < 1001000; tt += 100) while (a.takeTone(tt, hz, ms)) if (hz < 200) low = true;
  TEST_ASSERT_TRUE(low);
  step(a, BUY(5)); step(a, BUY(0));                                    // nothing happens
  TEST_ASSERT_EQUAL(20, a.game.coins);
}
void test_menu_and_reset() {
  App a; a.begin(fake, nullptr, 0); step(a);
  a.game.up[UP_AUTO] = 5; a.game.coins = a.game.total = 500;
  Input m; m.menu = true; step(a, m); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  step(a, TAP(5)); TEST_ASSERT_EQUAL(0, a.game.taps);                   // keys in the menu are not taps
  Input dn; dn.down = true; Input ok; ok.ok = true;
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(0, a.set.lang);
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(0, a.set.sound);
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(5, a.game.up[UP_AUTO]);       // armed only
  step(a, ok); TEST_ASSERT_EQUAL(0, a.game.up[UP_AUTO]); TEST_ASSERT_EQUAL(0, a.game.coins);
  TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  step(a, m); step(a, m); TEST_ASSERT_EQUAL(App::PLAY, a.scr);           // Tab in, Tab out
}
void test_tones_muted() {
  App a; a.begin(fake, nullptr, 0); a.set.sound = 0; step(a); step(a, TAP());
  int hz, ms; TEST_ASSERT_FALSE(a.takeTone(10000000, hz, ms));
}
void test_progress_in_app_time() {
  App a; a.begin(fake, nullptr, 0); step(a);
  a.game.up[UP_AUTO] = 2;
  for (int i = 0; i < 303; i++) step(a);                              // 303 x 33 ms = 9.999 s
  TEST_ASSERT_EQUAL(19, a.game.coins);                                  // 2 auto taps/s: 19 whole taps in 9.999 s
}

// ---- drawing stays on the screen ----
struct Probe : gx::Gfx {
  int bad = 0, calls = 0, margin = 0;   // margin: how far the shake may push content over the edge
  void chk(int x, int y, int w, int h) { calls++; if (x < -margin || y < -margin || x + w > W + margin || y + h > H + margin) { bad++; if (getenv("PROBE")) printf("OUT %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int x0, int y0, int x1, int y1, uint16_t) override { chk(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t) override { chk(std::min({a, c, e}), std::min({b, d, f}), 1, 1); }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, 6 * size * (int)strlen(s), 8 * size); }
};
void test_screens_stay_inside_the_display() {
  for (int lang = 0; lang < 2; lang++) {
    App a; a.begin(fake, nullptr, 0); a.set.lang = lang; step(a);
    a.game.coins = a.game.total = 987654321987ull;
    for (int u = 0; u < NUP; u++) a.game.up[u] = (u == UP_MULT ? 12 : u == UP_CRIT ? 10 : 30);
    { Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    for (int i = 0; i < 40; i++) { a.game.sinceTap = 0; step(a, TAP()); }   // flying numbers, shake, crit flash
    for (int i = 0; i < 20; i++) { step(a); Probe p; p.margin = 12; a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "play"); }
    a.scr = App::MENU; for (int s = 0; s < 4; s++) { a.sel = s; Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    a.scr = App::AWAY; a.awayCoins = 98765432; Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad);
  }
}
void test_shake_is_bounded() {
  App a; a.begin(fake, nullptr, 0); step(a);
  a.game.up[UP_CRIT] = 10;
  for (int i = 0; i < 100; i++) { step(a, TAP()); }
  TEST_ASSERT_TRUE(a.shakeAmp <= 10);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_first_tap_is_one_coin);
  RUN_TEST(test_power_and_multiplier);
  RUN_TEST(test_costs_grow);
  RUN_TEST(test_buy_spends_and_checks);
  RUN_TEST(test_max_level);
  RUN_TEST(test_cap_on_coins);
  RUN_TEST(test_crit_rate_matches_level);
  RUN_TEST(test_crit_pays_factor);
  RUN_TEST(test_combo_builds_with_fast_taps);
  RUN_TEST(test_combo_pays_more_with_power);
  RUN_TEST(test_combo_decays_when_idle);
  RUN_TEST(test_slow_tap_halves_combo);
  RUN_TEST(test_auto_tap_exact);
  RUN_TEST(test_auto_tap_does_not_crit_or_combo);
  RUN_TEST(test_offline);
  RUN_TEST(test_fmt);
  RUN_TEST(test_save_roundtrip);
  RUN_TEST(test_save_rejects_garbage);
  RUN_TEST(test_away_card);
  RUN_TEST(test_any_key_taps_and_effects_fire);
  RUN_TEST(test_buy_keys_and_denied_tone);
  RUN_TEST(test_menu_and_reset);
  RUN_TEST(test_tones_muted);
  RUN_TEST(test_progress_in_app_time);
  RUN_TEST(test_screens_stay_inside_the_display);
  RUN_TEST(test_shake_is_bounded);
  return UNITY_END();
}
