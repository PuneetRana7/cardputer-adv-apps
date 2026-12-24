#include <unity.h>
#include <stdio.h>
#include "minigames.h"
using namespace tg;

void setUp() {}
void tearDown() {}

// ---- levels, evolution, rewards --------------------------------------------------------
void test_xp_curve_and_stages() {
  for (int l = 1; l < 60; l++) TEST_ASSERT_TRUE(xpNeed(l + 1) > xpNeed(l));
  TEST_ASSERT_EQUAL(0, stageOf(1)); TEST_ASSERT_EQUAL(0, stageOf(4));
  TEST_ASSERT_EQUAL(1, stageOf(5)); TEST_ASSERT_EQUAL(1, stageOf(9));
  TEST_ASSERT_EQUAL(2, stageOf(10)); TEST_ASSERT_EQUAL(2, stageOf(19));
  TEST_ASSERT_EQUAL(3, stageOf(20)); TEST_ASSERT_EQUAL(3, stageOf(99));
}
void test_addxp_levels_and_evolves() {
  State s; Reward r;
  addXp(s, xpNeed(1) - 1, &r);
  TEST_ASSERT_EQUAL(1, s.level); TEST_ASSERT_EQUAL(0, r.levels);
  addXp(s, 1, &r);
  TEST_ASSERT_EQUAL(2, s.level); TEST_ASSERT_EQUAL(0, s.xp); TEST_ASSERT_FALSE(r.evolved);
  s.level = 4; s.xp = 0; r = Reward();
  addXp(s, xpNeed(4), &r);
  TEST_ASSERT_EQUAL(5, s.level); TEST_ASSERT_TRUE(r.evolved);
  s.level = 1; s.xp = 0; r = Reward();   // one huge gain crosses several levels
  addXp(s, 1000, &r);
  TEST_ASSERT_TRUE(s.level > 5); TEST_ASSERT_TRUE(r.levels > 4); TEST_ASSERT_TRUE(r.evolved);
}
void test_reward_scales_with_performance() {
  State a, b; Reward lo = reward(a, G_CATCH, 0), hi = reward(b, G_CATCH, 100);
  TEST_ASSERT_TRUE(lo.xp > 0 && lo.coins > 0);   // even a bad round pays something
  TEST_ASSERT_TRUE(hi.xp > lo.xp * 2 && hi.coins > lo.coins * 2);
  TEST_ASSERT_TRUE(b.energy < 100 && b.mood == 84 && b.plays == 1 && b.best[G_CATCH] == 100);
}
void test_multipliers() {
  State a, b; b.up[U_COIN] = 5;
  TEST_ASSERT_TRUE(reward(b, G_CATCH, 70).coins > reward(a, G_CATCH, 70).coins);
  State c, d; d.prestige = 2;
  Reward rc = reward(c, G_CATCH, 70), rd = reward(d, G_CATCH, 70);
  TEST_ASSERT_TRUE(rd.coins > rc.coins && rd.xp > rc.xp);
  State sad; sad.hunger = sad.mood = sad.energy = 10;
  State ok;
  TEST_ASSERT_TRUE(reward(sad, G_CATCH, 70).xp < reward(ok, G_CATCH, 70).xp);   // a sad pet earns less
}

// ---- needs: soft, in real time -------------------------------------------------------------
void test_needs_do_not_kill() {
  State s;
  tick(s, 8 * 3600);   // a whole night switched on and ignored
  TEST_ASSERT_TRUE(s.hunger >= FLOOR && s.mood >= FLOOR && s.energy >= FLOOR);
  TEST_ASSERT_TRUE(s.hunger <= FLOOR + 0.01f);   // it is hungry and sad, nothing more
  TEST_ASSERT_EQUAL(SAD, faceOf(s));
  TEST_ASSERT_EQUAL(1, s.level);
  s.inv[I_MEAL] = 1; eat(s);                      // one meal brings it round
  TEST_ASSERT_TRUE(s.hunger > 55);
  Reward r = reward(s, G_PET, 60);                // and it still plays and earns
  TEST_ASSERT_TRUE(r.xp > 0);
}
void test_decay_is_gentle_and_real_time() {
  State s;
  tick(s, 600);   // 10 minutes
  TEST_ASSERT_TRUE(s.hunger > 65 && s.hunger < 75);
  State a, b; tick(a, 900); for (int i = 0; i < 900; i++) tick(b, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, a.hunger, b.hunger);
  State slow; slow.up[U_HUNGER] = 6; tick(slow, 600);
  TEST_ASSERT_TRUE(slow.hunger > s.hunger);
}
void test_offline_decay_is_softer() {
  State s; tick(s, 8 * 3600, true);
  TEST_ASSERT_TRUE(s.hunger >= OFFLINE_FLOOR && s.hunger < 30);
  State on; tick(on, 3600); State off; tick(off, 3600, true);
  TEST_ASSERT_TRUE(off.hunger > on.hunger);
}
void test_hungry_pet_gets_sad_faster() {
  State a, b; a.hunger = 10; b.hunger = 90;
  tick(a, 600); tick(b, 600);
  TEST_ASSERT_TRUE(a.mood < b.mood);
}
void test_nap_restores_energy() {
  State s; s.energy = 20; nap(s, 10);
  TEST_ASSERT_TRUE(s.energy >= 60);
  nap(s, 100); TEST_ASSERT_TRUE(s.energy == 100);
}

// ---- shop ---------------------------------------------------------------------------------------
static int find(const char* n) { for (int i = 0; i < NSHOP; i++) if (!strcmp(SHOP[i].name, n)) return i; return -1; }
void test_shop_buy_rules() {
  State s; int snack = find("Snack"), coin = find("Coin boost"), beat = find("Game BEAT"), cake = find("Cake");
  TEST_ASSERT_EQUAL(B_POOR, buy(s, snack));
  s.coins = 100;
  TEST_ASSERT_EQUAL(B_OK, buy(s, snack)); TEST_ASSERT_EQUAL(94, s.coins); TEST_ASSERT_EQUAL(1, s.inv[I_SNACK]);
  TEST_ASSERT_EQUAL(B_LOCKED, buy(s, beat)); TEST_ASSERT_EQUAL(B_LOCKED, buy(s, cake));
  s.level = 3; TEST_ASSERT_EQUAL(B_OK, buy(s, beat));
  TEST_ASSERT_TRUE(s.unlocked & (1 << G_BEAT));
  TEST_ASSERT_EQUAL(B_MAXED, buy(s, beat));   // already owned: no double spend
  uint32_t c0 = price(s, coin); s.coins = 10000;
  buy(s, coin); TEST_ASSERT_TRUE(price(s, coin) > c0);
  for (int i = 0; i < 20; i++) buy(s, coin);
  TEST_ASSERT_EQUAL(10, s.up[U_COIN]); TEST_ASSERT_EQUAL(B_MAXED, buy(s, coin));
  for (int i = 0; i < 20; i++) buy(s, snack);
  TEST_ASSERT_EQUAL(9, s.inv[I_SNACK]);
}
void test_cosmetics_equip_toggle() {
  State s; s.coins = 500; int blue = find("Blue"), crown = find("Crown");
  TEST_ASSERT_EQUAL(B_OK, buy(s, blue)); TEST_ASSERT_EQUAL(1, s.color);
  TEST_ASSERT_EQUAL(B_UNEQUIPPED, buy(s, blue)); TEST_ASSERT_EQUAL(0, s.color);
  TEST_ASSERT_EQUAL(B_EQUIPPED, buy(s, blue)); TEST_ASSERT_EQUAL(1, s.color);
  TEST_ASSERT_EQUAL(B_OK, buy(s, crown)); TEST_ASSERT_EQUAL(3, s.hat);
  TEST_ASSERT_EQUAL(500 - 40 - 250, s.coins);
}
void test_food_and_toys() {
  State s; s.hunger = 10; s.mood = 10;
  TEST_ASSERT_EQUAL(-1, eat(s)); TEST_ASSERT_EQUAL(-1, play(s));
  s.inv[I_SNACK] = 1; s.inv[I_CAKE] = 1; s.inv[I_BALL] = 1;
  TEST_ASSERT_EQUAL(I_SNACK, eat(s)); TEST_ASSERT_EQUAL(35, (int)s.hunger);
  TEST_ASSERT_EQUAL(I_CAKE, eat(s)); TEST_ASSERT_EQUAL(100, (int)s.hunger);
  TEST_ASSERT_EQUAL(I_BALL, play(s)); TEST_ASSERT_TRUE(s.mood >= 60);
}

// ---- prestige --------------------------------------------------------------------------------------
void test_rebirth() {
  State s; s.level = 19;
  TEST_ASSERT_FALSE(canRebirth(s)); TEST_ASSERT_FALSE(rebirth(s));
  s.level = 20; s.coins = 999; s.up[U_COIN] = 4; s.unlocked = 15; s.cos = 3; s.color = 2; s.best[0] = 77;
  TEST_ASSERT_TRUE(rebirth(s));
  TEST_ASSERT_EQUAL(1, s.level); TEST_ASSERT_EQUAL(1, s.prestige); TEST_ASSERT_EQUAL(0, s.xp);
  TEST_ASSERT_EQUAL(0, s.up[U_COIN]); TEST_ASSERT_EQUAL(9, s.unlocked);
  TEST_ASSERT_EQUAL(25, s.coins);                       // purse is reset, with a small star gift
  TEST_ASSERT_EQUAL(3, s.cos); TEST_ASSERT_EQUAL(2, s.color); TEST_ASSERT_EQUAL(77, s.best[0]);   // cosmetics and records stay
  TEST_ASSERT_EQUAL(100, (int)s.hunger);
  TEST_ASSERT_TRUE(coinMul(s) > 1.1f && xpMul(s) > 1.05f);
}

// ---- persistence and host events ---------------------------------------------------------------------
void test_pack_roundtrip_and_reject() {
  State s; s.level = 12; s.coins = 345; s.prestige = 2; s.up[U_HUNGER] = 3; s.inv[I_CAKE] = 4; s.hunger = 42.5f; s.hat = 2; s.best[G_BEAT] = 91;
  Saved v = pack(s); State r;
  TEST_ASSERT_TRUE(unpack(v, r));
  TEST_ASSERT_EQUAL(12, r.level); TEST_ASSERT_EQUAL(345, r.coins); TEST_ASSERT_EQUAL(2, r.prestige);
  TEST_ASSERT_EQUAL(3, r.up[U_HUNGER]); TEST_ASSERT_EQUAL(4, r.inv[I_CAKE]);
  TEST_ASSERT_EQUAL(42, (int)r.hunger); TEST_ASSERT_EQUAL(91, r.best[G_BEAT]);
  Saved bad = v; bad.magic = 1; TEST_ASSERT_FALSE(unpack(bad, r));
  bad = v; bad.s.level = 0; TEST_ASSERT_FALSE(unpack(bad, r));
  bad = v; bad.s.hunger = 400; TEST_ASSERT_FALSE(unpack(bad, r));
  bad = v; bad.s.hunger = NAN; TEST_ASSERT_FALSE(unpack(bad, r));
}
void test_parse_event() {
  TEST_ASSERT_EQUAL(EV_TASK_DONE, parseEvent("{\"event\":\"task_done\",\"id\":\"A-1\"}"));
  TEST_ASSERT_EQUAL(EV_OVERDUE, parseEvent("{\"id\":1, \"event\" : \"overdue\"}"));
  TEST_ASSERT_EQUAL(EV_BLOCKED, parseEvent("{\"event\":\"blocked\"}"));
  TEST_ASSERT_EQUAL(EV_NONE, parseEvent("{\"event\":\"task_done_x\"}"));
  TEST_ASSERT_EQUAL(EV_NONE, parseEvent("garbage"));
  TEST_ASSERT_EQUAL(EV_NONE, parseEvent(nullptr));
}
void test_task_done_is_a_treat() {
  State s; s.hunger = 30; s.mood = 30;
  applyEvent(s, EV_TASK_DONE);
  TEST_ASSERT_EQUAL(70, (int)s.hunger); TEST_ASSERT_EQUAL(45, (int)s.mood);
  TEST_ASSERT_EQUAL(10, s.coins); TEST_ASSERT_EQUAL(1, s.tasks); TEST_ASSERT_EQUAL(15, s.xp);
  for (int i = 0; i < 50; i++) applyEvent(s, EV_OVERDUE);
  TEST_ASSERT_TRUE(s.mood >= FLOOR);
}

// ---- mini-games with bots --------------------------------------------------------------------------------
static int runCatch(uint32_t seed, int lvl, int basket, int mode) {   // 0 idle, 1 chaser
  Catch c; c.reset(seed, lvl, basket);
  while (!c.over) {
    In in;
    if (mode >= 1) {
      const Catch::Drop* best = nullptr;
      for (auto& q : c.d) if (q.on && q.good && (mode == 1 || q.y > 70) && (!best || q.y > best->y)) best = &q;
      if (best) { float dx = best->x - c.x; in.tilt = dx > 4 ? 1.f : dx < -4 ? -1.f : 0.f; }
    }
    c.step(1.f / 60, in);
  }
  return c.perf();
}
void test_catch() {
  int idle = 0, chase = 0;
  for (uint32_t s = 1; s <= 10; s++) { idle += runCatch(s, 5, 0, 0); chase += runCatch(s, 5, 0, 1); }
  TEST_ASSERT_TRUE(idle / 10 < 25);       // doing nothing earns little
  TEST_ASSERT_TRUE(chase / 10 >= 80);     // paying attention earns a lot
  int hard = 0; for (uint32_t s = 1; s <= 10; s++) hard += runCatch(s, 25, 0, 2);
  printf("\nCATCH bot: idle %d, chase L5 %d, chase L25 %d\n", idle / 10, chase / 10, hard / 10);
  TEST_ASSERT_TRUE(hard < chase);  // late-reacting bot at high level         // higher level, harder
  int wide = 0; for (uint32_t s = 1; s <= 10; s++) wide += runCatch(s, 25, 3, 2);
  TEST_ASSERT_TRUE(wide > hard);          // the basket upgrade matters
  Catch c; c.reset(1, 1, 0); float tt = 0; while (!c.over) { c.step(1.f / 60, In()); tt += 1.f / 60; }
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 30, tt);
}
static int runBeat(uint32_t seed, int lvl, float jitter, bool idle) {
  Beat b; b.reset(seed, lvl); Rng r(seed + 99);
  float tapAt[Beat::N]; for (int i = 0; i < Beat::N; i++) tapAt[i] = b.tm[i] + (r.f() - 0.5f) * 2 * jitter;
  int n = 0;
  while (!b.over) {
    b.step(1.f / 100);
    if (!idle && n < Beat::N && b.t >= tapAt[n]) { b.tap(); n++; }
  }
  return b.perf();
}
void test_beat() {
  TEST_ASSERT_TRUE(runBeat(1, 3, 0.03f, false) >= 95);   // on the beat
  TEST_ASSERT_TRUE(runBeat(1, 3, 0.10f, false) >= 55);   // sloppy still pays
  TEST_ASSERT_EQUAL(0, runBeat(1, 3, 0, true));          // sleeping through it pays nothing
  Beat b; b.reset(1, 1);
  b.t = b.tm[0] - 0.5f; TEST_ASSERT_EQUAL(0, b.tap());   // too early: stray
  b.t = b.tm[0] + 0.05f; TEST_ASSERT_EQUAL(3, b.tap());
  b.t = b.tm[1] - 0.12f; TEST_ASSERT_EQUAL(2, b.tap());
  Beat easy, hard; easy.reset(2, 1); hard.reset(2, 20);
  TEST_ASSERT_TRUE(hard.tm[Beat::N - 1] < easy.tm[Beat::N - 1]);   // faster at higher levels
  TEST_ASSERT_TRUE(easy.tm[Beat::N - 1] < 40);
}
static int runGuess(uint32_t seed, int lvl, int mode) {   // 0 tracker (knows), 1 random
  Guess g; g.reset(seed, lvl); Rng r(seed + 7);
  float tt = 0;
  while (!g.over() && tt < 200) {
    In in;
    if (g.ph == Guess::PICK && g.t > 0.4f) in.pick = (mode == 0 ? g.treatSlot() : r.range(3)) + 1;
    g.step(1.f / 60, in); tt += 1.f / 60;
  }
  TEST_ASSERT_TRUE(tt < 60);
  return g.perf();
}
void test_guess() {
  for (uint32_t s = 1; s <= 5; s++) TEST_ASSERT_EQUAL(100, runGuess(s, 8, 0));
  int sum = 0; for (uint32_t s = 1; s <= 60; s++) sum += runGuess(s, 8, 1);
  TEST_ASSERT_TRUE(sum / 60 > 10 && sum / 60 < 55);   // blind picking is luck, ~1/3
  Guess g; g.reset(3, 1);   // timing out counts as wrong
  float tt = 0; while (!g.over() && tt < 200) { g.step(1.f / 60, In()); tt += 1.f / 60; }
  TEST_ASSERT_EQUAL(0, g.perf());
  TEST_ASSERT_TRUE(tt > 25 && tt < 60);
  // swaps keep it a permutation
  Guess h; h.reset(4, 15); In none;
  for (int i = 0; i < 600; i++) h.step(1.f / 60, none);
  int m = 0; for (int s = 0; s < 3; s++) m |= 1 << h.cupAt[s];
  TEST_ASSERT_EQUAL(7, m);
}
static int runStroke(uint32_t seed, float perSec, bool respectTickle) {
  Stroke s; s.reset(seed, 1); float acc = 0;
  while (!s.over) {
    In in; acc += perSec / 60.f;
    if (acc >= 1) { acc -= 1; if (!(respectTickle && s.tickle)) in.act = true; }
    s.step(1.f / 60, in);
  }
  return s.perf();
}
void test_stroke() {
  TEST_ASSERT_TRUE(runStroke(1, 5, true) >= 85);
  TEST_ASSERT_TRUE(runStroke(1, 5, false) < runStroke(1, 5, true));   // poking while ticklish costs
  TEST_ASSERT_EQUAL(0, runStroke(1, 0, true));
  TEST_ASSERT_TRUE(runStroke(2, 1.0f, true) < 30);
}

// ---- the loop must neither be 2 minutes nor 200 --------------------------------------------------------------
// A decent but not perfect player: ~65% scores, plays random unlocked games, eats when hungry,
// shops with spare coins, naps when tired. Overhead = menus and result screens.
static const float GAME_SEC[NGAMES] = {30, 24, 24, 25};
struct Sim {
  State s; Rng r; float secs = 0; int rounds = 0; int levelAt[100] = {0};
  explicit Sim(uint32_t seed, int prestige = 0) : r(seed) { s.prestige = prestige; s.coins = 25u * prestige; }
  void spend(float sec) { tick(s, sec); secs += sec; }
  void maintain() {
    if (s.hunger < 40) {
      if (!s.inv[I_SNACK] && !s.inv[I_MEAL] && !s.inv[I_CAKE]) buy(s, find("Snack"));
      if (eat(s) >= 0) spend(3);
    }
    if (s.mood < 35) { if (!s.inv[I_BALL]) buy(s, find("Ball")); if (play(s) >= 0) spend(3); }
    if (s.energy < 25) { nap(s, 8); spend(8); }
  }
  void shop() {
    static const char* order[] = {"Game BEAT", "Coin boost", "Slow hunger", "Big basket", "Coin boost", "Game GUESS", "Coin boost", "Slow hunger", "Coin boost"};
    for (const char* n : order) {
      int i = find(n); Buy b = canBuy(s, i);
      if (b == B_OK && s.coins >= price(s, i) + 12) { buy(s, i); spend(4); }
      else if (b != B_EQUIPPED && b != B_MAXED) break;   // save up for the next one in line
    }
  }
  void round() {
    maintain(); shop();
    int g; do g = r.range(NGAMES); while (!(s.unlocked & (1 << g)));
    int perf = (int)(65 + (r.f() + r.f() + r.f() - 1.5f) * 40);
    spend(GAME_SEC[g] + 8);
    int before = s.level;
    reward(s, g, perf);
    for (int l = before + 1; l <= s.level; l++) levelAt[l] = (int)secs;
    rounds++;
  }
  float until(int level) { while (s.level < level && secs < 20000) round(); return secs / 60.f; }
};
void test_level10_in_15_to_20_minutes() {
  float sum = 0, mn = 1e9, mx = 0; const int N = 30;
  for (int i = 0; i < N; i++) { Sim m(100 + i); float mins = m.until(10); sum += mins; if (mins < mn) mn = mins; if (mins > mx) mx = mins; }
  printf("\nSIM level 10: mean %.1f min (min %.1f, max %.1f) over %d runs\n", sum / N, mn, mx, N);
  TEST_ASSERT_TRUE(sum / N >= 15 && sum / N <= 20);
  TEST_ASSERT_TRUE(mn > 8 && mx < 30);
}
void test_level20_and_prestige_loop() {
  float t5 = 0, t20 = 0, t10b = 0, t10a = 0; const int N = 20;
  for (int i = 0; i < N; i++) {
    Sim m(500 + i); t5 += m.until(5); t10a += m.until(10); t20 += m.until(20);
    TEST_ASSERT_TRUE(canRebirth(m.s));
    rebirth(m.s);
    Sim n(900 + i, 1);
    t10b += n.until(10);
  }
  printf("SIM level 5: %.1f min, 10: %.1f min, 20: %.1f min; after rebirth level 10: %.1f min\n", t5 / N, t10a / N, t20 / N, t10b / N);
  TEST_ASSERT_TRUE(t5 / N > 3 && t5 / N < 9);
  TEST_ASSERT_TRUE(t20 / N > 40 && t20 / N < 120);       // a real grind, not an afternoon
  TEST_ASSERT_TRUE(t10b < t10a);                          // the star helps...
  TEST_ASSERT_TRUE(t10b > 0.6f * t10a);                   // ...but the loop is still worth playing
}
void test_ignored_pet_is_not_stuck() {
  // 8 hours ignored, then back to playing: still earns and levels up
  Sim m(7); m.s.level = 3; tick(m.s, 8 * 3600);
  int lv = m.s.level; m.s.coins = 50;
  m.until(5);
  TEST_ASSERT_TRUE(m.s.level >= 5 && m.s.level > lv);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_xp_curve_and_stages); RUN_TEST(test_addxp_levels_and_evolves);
  RUN_TEST(test_reward_scales_with_performance); RUN_TEST(test_multipliers);
  RUN_TEST(test_needs_do_not_kill); RUN_TEST(test_decay_is_gentle_and_real_time);
  RUN_TEST(test_offline_decay_is_softer); RUN_TEST(test_hungry_pet_gets_sad_faster); RUN_TEST(test_nap_restores_energy);
  RUN_TEST(test_shop_buy_rules); RUN_TEST(test_cosmetics_equip_toggle); RUN_TEST(test_food_and_toys);
  RUN_TEST(test_rebirth); RUN_TEST(test_pack_roundtrip_and_reject); RUN_TEST(test_parse_event); RUN_TEST(test_task_done_is_a_treat);
  RUN_TEST(test_catch); RUN_TEST(test_beat); RUN_TEST(test_guess); RUN_TEST(test_stroke);
  RUN_TEST(test_level10_in_15_to_20_minutes); RUN_TEST(test_level20_and_prestige_loop); RUN_TEST(test_ignored_pet_is_not_stuck);
  return UNITY_END();
}
