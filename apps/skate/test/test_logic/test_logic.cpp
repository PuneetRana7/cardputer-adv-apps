#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <string.h>
#include "app.h"
using namespace sk;

void setUp() {}
void tearDown() {}

static uint32_t gs = 4242;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static const float DT = 1.f / 60;

static Game fresh() { gs = 4242; Game g; g.rng.src = fake; g.newRun(); g.noSpawn = true; for (auto& o : g.obs) o.alive = false; return g; }
static void run(Game& g, float s, Input in = Input()) { for (int i = 0; i < (int)(s / DT + 0.5f); i++) { g.step(DT, in); in = Input(); } }
static Input JUMP() { Input i; i.jump = true; i.jumpHeld = true; return i; }
static Input DIR(uint8_t d) { Input i; i.dirs = d; return i; }
static void put(Game& g, Kind k, float x, float w, float h) { Obs o; o.alive = true; o.kind = k; o.x = x; o.w = w; o.h = h; for (auto& s : g.obs) if (!s.alive) { s = o; return; } }
static void airborne(Game& g) { g.step(DT, JUMP()); Input none; none.jumpHeld = false; g.step(DT, none); }

void test_trick_table() {
  for (int i = 0; i < NTRICK; i++) for (int j = i + 1; j < NTRICK; j++) TEST_ASSERT_NOT_EQUAL(TRICKS[i].mask, TRICKS[j].mask);
  TEST_ASSERT_EQUAL(0, findTrick(D_U)); TEST_ASSERT_EQUAL(5, findTrick(D_U | D_R)); TEST_ASSERT_EQUAL(-1, findTrick(0));
  for (int i = 0; i < NTRICK; i++) if (bits(TRICKS[i].mask) == 2) TEST_ASSERT_TRUE(TRICKS[i].pts > 100 || i == 8);
}
void test_ollie_height_and_airtime() {
  Game g = fresh();
  g.step(DT, JUMP());
  TEST_ASSERT_EQUAL(AIR, g.st);
  float maxh = 0; int frames = 0;
  while (g.st == AIR && frames < 200) { g.step(DT, Input()); maxh = std::max(maxh, g.h); frames++; }
  TEST_ASSERT_EQUAL(ROLL, g.st);
  TEST_ASSERT_FLOAT_WITHIN(3, 35.7f, maxh);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.71f, frames * DT);
}
void test_cone_crash_and_clear() {
  Game g = fresh(); put(g, K_CONE, 150, 7, 9);
  run(g, 2.0f);
  TEST_ASSERT_EQUAL(BAIL, g.st); TEST_ASSERT_EQUAL(MAXLIVES - 1, g.lives);
  g = fresh(); put(g, K_CONE, 150, 7, 9);
  for (int i = 0; i < 400 && g.st != BAIL; i++) { Input in; if (g.obs[0].x - SKX < 22 && g.obs[0].x - SKX > 18) in = JUMP(); g.step(DT, in); }
  TEST_ASSERT_NOT_EQUAL(BAIL, g.st); TEST_ASSERT_EQUAL(MAXLIVES, g.lives);
  run(g, 1.0f);
  TEST_ASSERT_TRUE(g.score >= 20);
}
void test_trick_scores_and_banks() {
  Game g = fresh(); airborne(g);
  g.step(DT, DIR(D_U));
  run(g, 0.2f);                      // window passes, kickflip starts
  TEST_ASSERT_EQUAL(0, g.trick);
  run(g, 0.45f);
  TEST_ASSERT_EQUAL(100, g.pending); TEST_ASSERT_EQUAL(1, g.chain);
  run(g, 0.5f);
  TEST_ASSERT_EQUAL(ROLL, g.st);
  TEST_ASSERT_EQUAL(100, g.score); TEST_ASSERT_EQUAL(0, g.pending);
}
void test_combo_arrows_and_repeat_halves() {
  Game g = fresh(); airborne(g);
  Input in; in.dirs = D_U | D_R; g.step(DT, in);
  TEST_ASSERT_EQUAL(5, g.trick);
  g = fresh(); g.chain = 0; g.lastTrick = 0; airborne(g);
  g.step(DT, DIR(D_U)); run(g, 0.6f);
  TEST_ASSERT_EQUAL(50, g.pending);                 // same trick twice pays half
}
void test_two_arrows_in_window() {
  Game g = fresh(); airborne(g);
  g.step(DT, DIR(D_D)); run(g, 0.05f); g.step(DT, DIR(D_L));
  TEST_ASSERT_EQUAL(6, g.trick);                    // Varial Heel
}
void test_multiplier_chain() {
  Game g = fresh(); airborne(g);
  g.step(DT, DIR(D_U)); run(g, 0.6f);
  g.step(DT, DIR(D_L)); run(g, 0.5f);                 // second trick if still in the air
  TEST_ASSERT_TRUE(g.chain >= 1);
  run(g, 1.0f);
  TEST_ASSERT_TRUE(g.score >= 100);
  uint32_t s1 = g.score;
  // line keeps alive on the ground for LINE_S
  TEST_ASSERT_TRUE(g.chain >= 1 && g.lineT > 0);
  run(g, LINE_S + 0.3f);
  TEST_ASSERT_EQUAL(0, g.chain);
  TEST_ASSERT_EQUAL(s1, g.score);
}
void test_landing_mid_trick_bails() {
  Game g = fresh(); airborne(g);
  run(g, 0.5f);
  g.step(DT, DIR(D_U)); run(g, 0.15f);              // starts a trick that cannot finish
  run(g, 0.5f);
  TEST_ASSERT_EQUAL(BAIL, g.st);
  TEST_ASSERT_EQUAL(0, g.pending);
}
void test_grab_scores_but_sloppy_landing() {
  Game g = fresh(); airborne(g);
  run(g, 0.1f);
  Input in = JUMP(); g.step(DT, in);
  TEST_ASSERT_TRUE(g.grabbing);
  Input held; held.jumpHeld = true;
  for (int i = 0; i < 12; i++) g.step(DT, held);
  TEST_ASSERT_TRUE(g.pending > 5);
  for (int i = 0; i < 90 && g.st == AIR; i++) g.step(DT, held);
  TEST_ASSERT_EQUAL(ROLL, g.st);
  TEST_ASSERT_TRUE(g.score > 0);
  TEST_ASSERT_EQUAL(0, g.chain);
}
void test_grab_released_lands_clean() {
  Game g = fresh(); airborne(g); run(g, 0.1f);
  g.step(DT, JUMP()); run(g, 0.1f);                  // jumpHeld false -> released
  TEST_ASSERT_FALSE(g.grabbing);
  g.ev = 0; run(g, 1.0f);
  TEST_ASSERT_TRUE(g.ev & EV_CLEAN);
}
void test_rail_grind_and_out() {
  Game g = fresh(); put(g, K_RAIL, 110, 110, RAIL_H);
  // jump onto the rail
  for (int i = 0; i < 200 && g.st != GRIND; i++) { Input in; if (i == 0) in = JUMP(); if (i == 0) g.obs[0].x = 100; g.step(DT, in); }
  TEST_ASSERT_EQUAL(GRIND, g.st);
  TEST_ASSERT_EQUAL(1, g.chain);
  // keep balance by pressing against the lean
  for (int i = 0; i < 25; i++) { Input in; if (i % 6 == 0) in = DIR(g.bal > 0 ? D_L : D_R); g.step(DT, in); }
  TEST_ASSERT_EQUAL(GRIND, g.st);
  TEST_ASSERT_TRUE(g.pending >= 20);
  g.step(DT, JUMP());
  TEST_ASSERT_EQUAL(AIR, g.st);
}
void test_grind_balance_fails_without_input() {
  Game g = fresh(); put(g, K_RAIL, 60, 400, RAIL_H);
  g.st = AIR; g.h = 14; g.vy = -10; g.tAir = 0.3f;
  run(g, 0.1f);
  TEST_ASSERT_EQUAL(GRIND, g.st);
  run(g, 4.f);
  TEST_ASSERT_EQUAL(MAXLIVES - 1, g.lives);
}
void test_rail_end_hop_off() {
  Game g = fresh(); put(g, K_RAIL, 90, 50, RAIL_H);
  g.st = AIR; g.h = 12; g.vy = -5;
  g.step(DT, Input());
  for (int i = 0; i < 100 && g.st == GRIND; i++) { Input in; if (i % 7 == 0) in = DIR(g.bal > 0 ? D_L : D_R); g.step(DT, in); }
  TEST_ASSERT_EQUAL(AIR, g.st);
}
void test_ground_hits_rail() {
  Game g = fresh(); put(g, K_RAIL, 150, 50, RAIL_H);
  run(g, 2.f);
  TEST_ASSERT_EQUAL(BAIL, g.st);
}
void test_ramp_launch_heights() {
  float hp[2];
  for (int b = 0; b < 2; b++) {
    Game g = fresh(); put(g, K_RAMP, 100, 36, RAMP_H);
    float mx = 0;
    for (int i = 0; i < 300; i++) { Input in; if (b && g.onRamp() && !g.boost) in = JUMP(); g.step(DT, in); mx = std::max(mx, g.h); }
    hp[b] = mx;
  }
  TEST_ASSERT_TRUE(hp[0] > 25); TEST_ASSERT_TRUE(hp[1] > hp[0] + 15);
}
void test_gap_falls_and_jump_clears() {
  Game g = fresh(); put(g, K_GAP, 150, 48, 0);
  run(g, 2.f);
  TEST_ASSERT_EQUAL(BAIL, g.st);
  g = fresh(); put(g, K_GAP, 150, 48, 0);
  for (int i = 0; i < 400; i++) { Input in; if (g.obs[0].x - SKX < 14 && g.obs[0].x - SKX > 10 && g.st == ROLL) in = JUMP(); g.step(DT, in); }
  TEST_ASSERT_EQUAL(MAXLIVES, g.lives);
  TEST_ASSERT_TRUE(g.score >= 60);
}
void test_lives_game_over_and_best() {
  Game g = fresh(); g.best = 10; g.score = 500;
  for (int life = 0; life < MAXLIVES; life++) {
    put(g, K_CONE, SKX + 30, 7, 9);
    run(g, 3.0f);
  }
  TEST_ASSERT_TRUE(g.over); TEST_ASSERT_EQUAL(0, g.lives);
  TEST_ASSERT_TRUE(g.newBest); TEST_ASSERT_EQUAL(500, g.best);
}
void test_respawn_clears_path() {
  Game g = fresh(); put(g, K_CONE, SKX + 20, 7, 9); put(g, K_CONE, SKX + 100, 7, 9);
  run(g, 1.6f);
  TEST_ASSERT_EQUAL(ROLL, g.st);
  for (auto& o : g.obs) if (o.alive) TEST_ASSERT_TRUE(o.x > SKX + 100 - 1 || o.x < SKX - 10 || o.x > SKX + 140);
}
void test_speed_ramps_to_cap() {
  Game g = fresh(); run(g, 60);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, SPEED_MAX, g.speed);
}
void test_spawn_spacing_and_determinism() {
  Game g; gs = 99; g.rng.src = fake; g.newRun();
  float minGap = 1e9, lastEnd = -1; int kinds[5] = {0}; bool seen[NOBS] = {false};
  for (int i = 0; i < 60 * 120; i++) {
    g.speed = 120; g.st = ROLL; g.step(DT, Input());
    for (int k = 0; k < NOBS; k++) {
      Obs& o = g.obs[k];
      if (!o.alive) { seen[k] = false; continue; }
      if (!seen[k] && o.x < 270) {
        seen[k] = true; float wx = o.x + g.dist;
        if (lastEnd >= 0) minGap = std::min(minGap, wx - lastEnd);
        lastEnd = wx + o.w; kinds[o.kind]++;
      }
      if (o.x < SKX + 20) o.alive = false;   // keep the skater alive: only the generator is tested
    }
  }
  if (getenv("BOT")) printf("minGap %.0f kinds %d %d %d %d %d\n", minGap, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4]);
  TEST_ASSERT_TRUE(minGap >= 60);
  for (int k = 0; k < 5; k++) TEST_ASSERT_TRUE(kinds[k] > 0);
}
// A bot with ideal reactions should survive a long run: obstacles are always fair.
static void bot(Game& g, Input& in) {
  in = Input();
  if (g.st == ROLL && !g.onRamp()) {
    const Obs* nearest = nullptr;
    for (auto& o : g.obs) if (o.alive && o.x + o.w >= SKX - 6 && (!nearest || o.x < nearest->x)) nearest = &o;
    if (nearest) {
      const Obs& o = *nearest;
      float d = o.x - SKX;
      float lead = g.speed * 0.17f;
      if (o.kind == K_CONE || o.kind == K_BIN) { if (d < lead + 6 && d > lead - 4) in = JUMP(); }
      else if (o.kind == K_GAP) { if (d < g.speed * 0.2f + 6 && d > g.speed * 0.2f - 4) in = JUMP(); }
      else if (o.kind == K_RAIL) { if (d < g.speed * 0.2f + 4 && d > g.speed * 0.2f - 4) in = JUMP(); }
      else if (o.kind == K_RAMP) { if (d < 2 && d > -2) in = JUMP(); }
    }
  } else if (g.st == ROLL && g.onRamp()) {
    if (!g.boost) in = JUMP();
  } else if (g.st == GRIND) {
    if (fabsf(g.bal) > 0.25f && fabsf(g.balV) < 0.4f) in.dirs = g.bal > 0 ? D_L : D_R;
    else if (g.bal * g.balV > 0 && fabsf(g.bal) > 0.1f) in.dirs = g.bal > 0 ? D_L : D_R;
  } else if (g.st == AIR) {
    in.jumpHeld = false;
    if (g.trick < 0 && g.dwin == 0 && g.tAir > 0.05f && g.tAir < 0.2f && g.vy > 100) in.dirs = D_U;
  }
}
void test_bot_survives_long_run() {
  int survived = 0, grinds = 0;
  for (int seed = 1; seed <= 6; seed++) {
    gs = seed * 7919; Game g; g.rng.src = fake; g.newRun();
    int bails = 0; bool wasB = false;
    for (int i = 0; i < 60 * 150 && !g.over; i++) {
      Input in; bot(g, in); g.step(DT, in);
      if (g.st == BAIL && !wasB) bails++;
      wasB = g.st == BAIL;
      if (g.ev & EV_GRIND) grinds++;
      g.ev = 0;
    }
    if (getenv("BOT")) printf("seed %d bails %d score %u dist %.0f tricks %u\n", seed, bails, (unsigned)g.score, g.dist, (unsigned)g.tricksDone);
    if (bails <= 1) survived++;
  }
  TEST_ASSERT_TRUE_MESSAGE(survived >= 5, "a clean-reaction bot should rarely bail");
  TEST_ASSERT_TRUE(grinds > 0);
}

// ---- save and app ----
void test_save_roundtrip() {
  gs = 5; App a; a.begin(fake, nullptr); a.game.best = 1234; a.runs = 3; a.set.lang = 0;
  Saved s = a.pack(); TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(fake, &s);
  TEST_ASSERT_EQUAL(1234, b.game.best); TEST_ASSERT_EQUAL(3, b.runs); TEST_ASSERT_EQUAL(0, b.set.lang);
  s.ver = 9; TEST_ASSERT_FALSE(valid(s)); s.ver = 1; s.set.lang = 7; TEST_ASSERT_FALSE(valid(s));
}
static uint32_t T = 1000;
static void stepA(App& a, Input in = Input()) { a.update(in, T += 33); }
void test_app_flow() {
  gs = 5; App a; a.begin(fake, nullptr); stepA(a);
  TEST_ASSERT_EQUAL(App::TITLE, a.scr);
  stepA(a, JUMP()); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  Input m; m.menu = true; stepA(a, m); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  Input ok; ok.ok = true; a.sel = 2; stepA(a, ok); TEST_ASSERT_EQUAL(0, a.set.lang);
  a.sel = 0; stepA(a, ok); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  a.game.lives = 1; a.game.noSpawn = true; for (auto& o : a.game.obs) o.alive = false; put(a.game, K_CONE, SKX + 20, 7, 9);
  for (int i = 0; i < 300 && a.scr != App::OVER; i++) stepA(a);
  TEST_ASSERT_EQUAL(App::OVER, a.scr); TEST_ASSERT_EQUAL(1, a.runs); TEST_ASSERT_TRUE(a.dirty);
  stepA(a, JUMP()); TEST_ASSERT_EQUAL(App::OVER, a.scr);       // too early
  for (int i = 0; i < 30; i++) stepA(a);
  stepA(a, JUMP()); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
}
void test_tones_events_and_mute() {
  gs = 5; App a; a.begin(fake, nullptr); stepA(a); stepA(a, JUMP()); stepA(a, JUMP());
  int hz, ms; TEST_ASSERT_TRUE(a.takeTone(10000000, hz, ms));
  App b; b.begin(fake, nullptr); b.set.sound = 0; stepA(b); stepA(b, JUMP()); TEST_ASSERT_FALSE(b.takeTone(10000000, hz, ms));
}

struct Probe : gx::Gfx {
  int bad = 0, calls = 0, margin = 0;
  void chk(int x, int y, int w, int h) { calls++; if (x < -margin || y < -margin || x + w > W + margin || y + h > H + margin) { bad++; if (getenv("PROBE")) printf("OUT %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int x0, int y0, int x1, int y1, uint16_t) override { chk(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t) override { chk(std::min({a, c, e}), std::min({b, d, f}), 1, 1); }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, sk::tw(s, size), 8 * size); }
};
void test_screens_stay_inside_the_display() {
  for (int lang = 0; lang < 2; lang++) {
    gs = 11; App a; a.begin(fake, nullptr); a.set.lang = lang; stepA(a);
    a.game.best = 98765432; a.game.score = 98765432;
    { Probe p; a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "title"); }
    stepA(a, JUMP());
    for (int i = 0; i < 60 * 40; i++) {
      Input in; bot(a.game, in); if (i % 90 == 20) in.dirs = D_U | D_R; if (i % 200 == 120) in.jump = true;
      stepA(a, in);
      if (i % 3 == 0) { Probe p; p.margin = 4; a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "play"); }
    }
    for (int s : {App::MENU, App::HELP, App::OVER}) {
      a.scr = (App::Screen)s; a.game.newBest = true; a.overMs = 1000;
      for (int k = 0; k < 5; k++) { a.sel = k; Probe p; a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "screen"); }
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_trick_table);
  RUN_TEST(test_ollie_height_and_airtime);
  RUN_TEST(test_cone_crash_and_clear);
  RUN_TEST(test_trick_scores_and_banks);
  RUN_TEST(test_combo_arrows_and_repeat_halves);
  RUN_TEST(test_two_arrows_in_window);
  RUN_TEST(test_multiplier_chain);
  RUN_TEST(test_landing_mid_trick_bails);
  RUN_TEST(test_grab_scores_but_sloppy_landing);
  RUN_TEST(test_grab_released_lands_clean);
  RUN_TEST(test_rail_grind_and_out);
  RUN_TEST(test_grind_balance_fails_without_input);
  RUN_TEST(test_rail_end_hop_off);
  RUN_TEST(test_ground_hits_rail);
  RUN_TEST(test_ramp_launch_heights);
  RUN_TEST(test_gap_falls_and_jump_clears);
  RUN_TEST(test_lives_game_over_and_best);
  RUN_TEST(test_respawn_clears_path);
  RUN_TEST(test_speed_ramps_to_cap);
  RUN_TEST(test_spawn_spacing_and_determinism);
  RUN_TEST(test_bot_survives_long_run);
  RUN_TEST(test_save_roundtrip);
  RUN_TEST(test_app_flow);
  RUN_TEST(test_tones_events_and_mute);
  RUN_TEST(test_screens_stay_inside_the_display);
  return UNITY_END();
}
