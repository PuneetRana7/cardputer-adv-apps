#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <algorithm>
#include "app.h"
using namespace cr;

void setUp() {}
void tearDown() {}

static uint32_t gs = 4242;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static Game G() { Game g; g.rng.src = fake; g.reset(); return g; }
static Game R() { Game g = G(); g.phase = Game::RUN; g.countT = 0; g.cars[0].alive = false; for (auto& c : g.cars) c.alive = false; return g; }
static void run(Game& g, float sec, const Ctl& c) { for (int i = 0; i < (int)(sec * 60); i++) g.step(1.f / 60, c); }
static Ctl gas() { Ctl c; c.gas = true; return c; }

// ---- track ----
void test_track_shape() {
  const Track& t = track();
  TEST_ASSERT_EQUAL_FLOAT(0, t.y[0]);
  TEST_ASSERT_EQUAL_FLOAT(t.y[0], t.y[NSEG]);                       // the lap closes
  TEST_ASSERT_FLOAT_WITHIN(1, 0, t.y[NSEG - 1] - 0 + 0 * 1);          // ends at ground level (flat end)
  float maxc = 0, maxy = 0, miny = 0;
  for (int i = 0; i < NSEG; i++) { maxc = std::max(maxc, fabsf(t.curve[i])); maxy = std::max(maxy, t.y[i]); miny = std::min(miny, t.y[i]); }
  TEST_ASSERT_TRUE(maxc <= 4.5f + 1e-3f); TEST_ASSERT_TRUE(maxc >= 4.f);
  TEST_ASSERT_TRUE(maxy > 3000); TEST_ASSERT_TRUE(miny > -3000);
  for (int i = 1; i < NSEG; i++) TEST_ASSERT_TRUE(fabsf(t.y[i] - t.y[i - 1]) < 400);   // smooth hills
  for (int i = 1; i < NSEG; i++) TEST_ASSERT_TRUE(fabsf(t.curve[i] - t.curve[i - 1]) < 0.6f);   // curves ease in and out
}
void test_wrap_helpers() {
  TEST_ASSERT_EQUAL(0, segOf(0)); TEST_ASSERT_EQUAL(1, segOf(SEGL)); TEST_ASSERT_EQUAL(0, segOf(LEN)); TEST_ASSERT_EQUAL(NSEG - 1, segOf(-1));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 100, relZ(50, LEN - 50));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -100, relZ(LEN - 50, 50));
  TEST_ASSERT_TRUE(wrapZ(-5) >= 0 && wrapZ(LEN + 5) < 100);
}
void test_roadside_is_deterministic_and_clear_of_the_road() {
  int n = 0, solid = 0;
  for (int s = 0; s < NSEG; s++) for (int side = -1; side <= 1; side += 2) {
    Obj a = objAt(s, side), b = objAt(s, side);
    TEST_ASSERT_EQUAL(a.kind, b.kind);
    if (a.kind != S_NONE) { n++; TEST_ASSERT_TRUE(a.off >= 1.25f); if (a.solid) solid++; }
  }
  TEST_ASSERT_TRUE(n > 300); TEST_ASSERT_TRUE(solid > 200);
  // chevrons stand on the outside of a turn
  bool found = false;
  for (int s = 0; s < NSEG; s++) { float c = track().curve[s]; if (fabsf(c) >= 2.5f && s % 4 == 0) { Obj o = objAt(s, c > 0 ? -1 : 1); TEST_ASSERT_EQUAL(S_CHEV, o.kind); found = true; } }
  TEST_ASSERT_TRUE(found);
}

// ---- physics ----
void test_gas_accelerates_to_top_speed() {
  Game g = R();
  run(g, 1, gas()); TEST_ASSERT_TRUE(g.speed > 0);
  float s1 = g.speed; run(g, 2, gas()); TEST_ASSERT_TRUE(g.speed > s1);
  run(g, 20, gas()); TEST_ASSERT_TRUE(g.speed <= MAXSP + 0.01f);
  TEST_ASSERT_TRUE(g.speed > MAXSP * 0.8f);
  TEST_ASSERT_TRUE(g.kmh() <= 260);
}
void test_brake_coast_and_never_negative() {
  Game g = R(); g.speed = MAXSP * 0.8f;
  Game c = g; run(c, 1, Ctl());                       // coasting
  Game b = g; Ctl br; br.brake = true; run(b, 1, br);
  TEST_ASSERT_TRUE(c.speed < g.speed); TEST_ASSERT_TRUE(b.speed < c.speed);
  run(b, 10, br); TEST_ASSERT_EQUAL_FLOAT(0, b.speed);
  run(c, 30, Ctl()); TEST_ASSERT_TRUE(c.speed >= 0);
}
void test_steering_moves_and_curve_pushes_out() {
  Game g = R(); g.speed = MAXSP * 0.7f; g.z = 0; g.x = 0;           // straight at the start
  Ctl r; r.steer = 1; r.gas = true;
  Game a = g; for (int i = 0; i < 30; i++) a.step(1.f / 60, r);
  TEST_ASSERT_TRUE(a.x > 0.1f);
  Ctl l; l.steer = -1; l.gas = true;
  Game b = g; for (int i = 0; i < 30; i++) b.step(1.f / 60, l);
  TEST_ASSERT_TRUE(b.x < -0.1f);
  // a right-hand turn (curve > 0) throws the car to the left, a left-hand turn to the right
  int ri = -1, li = -1;
  for (int i = 100; i < NSEG - 100; i++) { if (ri < 0 && track().curve[i] > 3.f && track().curve[i + 5] > 3.f) ri = i; if (li < 0 && track().curve[i] < -3.f && track().curve[i + 5] < -3.f) li = i; }
  TEST_ASSERT_TRUE(ri > 0 && li > 0);
  Game p = R(); p.speed = MAXSP * 0.9f; p.z = ri * SEGL; p.x = 0; p.step(1.f / 60, gas()); for (int i = 0; i < 10; i++) { p.step(1.f / 60, gas()); }
  TEST_ASSERT_TRUE(p.x < -0.02f);
  Game q = R(); q.speed = MAXSP * 0.9f; q.z = li * SEGL; q.x = 0; for (int i = 0; i < 10; i++) q.step(1.f / 60, gas());
  TEST_ASSERT_TRUE(q.x > 0.02f);
}
void test_drift_grows_with_speed_and_skid_flag() {
  int ri = -1; for (int i = 100; i < NSEG - 100; i++) if (track().curve[i] > 4.f && track().curve[i + 8] > 4.f) { ri = i; break; }
  TEST_ASSERT_TRUE(ri > 0);
  Game fast = R(); fast.speed = MAXSP; fast.z = ri * SEGL; Game slow = R(); slow.speed = MAXSP * 0.4f; slow.z = ri * SEGL;
  for (int i = 0; i < 30; i++) { fast.step(1.f / 60, gas()); slow.step(1.f / 60, gas()); }
  TEST_ASSERT_TRUE(fast.x < slow.x - 0.1f);     // the faster car is pushed much further out
  TEST_ASSERT_TRUE(fast.skid > 0.3f);
  TEST_ASSERT_TRUE(slow.skid < 0.2f);
}
void test_offroad_slows_and_x_is_bounded() {
  Game g = R(); g.speed = MAXSP; g.x = 1.3f; Ctl c = gas(); c.steer = 1;
  run(g, 4, c);
  TEST_ASSERT_TRUE(g.x <= 2.7f + 1e-4f);
  Game h = R(); h.speed = MAXSP; h.x = 0.5f; Game o = R(); o.speed = MAXSP; o.x = 1.4f;
  for (int i = 0; i < 90; i++) { h.step(1.f / 60, gas()); o.step(1.f / 60, gas()); o.x = 1.4f; }
  TEST_ASSERT_TRUE(o.offroad);
  TEST_ASSERT_TRUE(o.speed < h.speed * 0.6f);
}
void test_hills_change_speed() {
  int up = -1, dn = -1;
  const Track& t = track();
  for (int i = 5; i < NSEG - 8; i++) { if (up < 0 && t.y[i + 4] - t.y[i] > 300) up = i; if (dn < 0 && t.y[i + 4] - t.y[i] < -300) dn = i; }
  TEST_ASSERT_TRUE(up > 0 && dn > 0);
  Game a = R(); a.speed = MAXSP * 0.6f; a.z = up * SEGL; Game b = R(); b.speed = MAXSP * 0.6f; b.z = dn * SEGL;
  a.step(0.05f, Ctl()); b.step(0.05f, Ctl());
  TEST_ASSERT_TRUE(a.speed < b.speed);
}

// ---- checkpoints, time, game over ----
void test_countdown_then_go() {
  Game g = G(); Ctl c = gas(); uint32_t ev = 0;
  for (int i = 0; i < 60 * 3 + 5; i++) { g.step(1.f / 60, c); ev |= g.ev; g.ev = 0; if (i < 100) TEST_ASSERT_EQUAL_FLOAT(0, g.speed); }
  TEST_ASSERT_TRUE(ev & EV_GO); TEST_ASSERT_TRUE(ev & EV_BEEP);
  TEST_ASSERT_EQUAL(Game::RUN, g.phase);
  TEST_ASSERT_FLOAT_WITHIN(0.2f, START_TIME, g.time);          // the clock does not run during the countdown
}
void test_time_runs_and_game_over() {
  Game g = R(); run(g, 5, Ctl());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, START_TIME - 5, g.time);
  run(g, 40, Ctl());
  TEST_ASSERT_EQUAL(Game::OVER, g.phase); TEST_ASSERT_EQUAL_FLOAT(0, g.time);
  g.ev = 0; run(g, 5, gas()); TEST_ASSERT_EQUAL_FLOAT(0, g.speed);   // no gas after the end
  TEST_ASSERT_EQUAL(0, g.ev & EV_OVER);                              // the event fires once
}
void test_checkpoint_adds_time_once_and_bonus_shrinks() {
  Game g = R(); g.speed = MAXSP; g.distU = CP_LEN - 500; g.time = 10;
  uint32_t ev = 0; run(g, 0.5f, gas()); ev |= g.ev;
  TEST_ASSERT_TRUE(ev & EV_CP); TEST_ASSERT_EQUAL(1, g.cp);
  TEST_ASSERT_TRUE(g.time > 10 + BONUS0 - 2);
  g.ev = 0; run(g, 1, gas()); TEST_ASSERT_EQUAL(0, g.ev & EV_CP); TEST_ASSERT_EQUAL(1, g.cp);
  TEST_ASSERT_EQUAL_FLOAT(BONUS0, Game::bonusFor(1)); TEST_ASSERT_EQUAL_FLOAT(BONUS0 - 4, Game::bonusFor(5));
  TEST_ASSERT_EQUAL_FLOAT(BONUS_MIN, Game::bonusFor(99));
  for (int n = 1; n < 40; n++) TEST_ASSERT_TRUE(Game::bonusFor(n + 1) <= Game::bonusFor(n));
}
void test_next_gate_distance() {
  Game g = R(); TEST_ASSERT_FLOAT_WITHIN(1, CP_LEN, g.nextCpDist());
  g.distU = CP_LEN * 2 + 100; g.cp = 2; TEST_ASSERT_FLOAT_WITHIN(1, CP_LEN - 100, g.nextCpDist());
}

// ---- traffic ----
void test_traffic_spawns_ahead_in_lanes_and_is_slower() {
  Game g = R(); g.speed = MAXSP * 0.5f;
  run(g, 10, gas());
  TEST_ASSERT_TRUE(g.traffic() >= 3 && g.traffic() <= NCAR);
  for (auto& c : g.cars) if (c.alive) {
    TEST_ASSERT_TRUE(c.x == LANE[0] || c.x == LANE[1] || c.x == LANE[2]);
    TEST_ASSERT_TRUE(c.v < MAXSP * 0.7f);
    float d = relZ(c.z, g.z); TEST_ASSERT_TRUE(d > -15 * SEGL && d < 90 * SEGL);
  }
  // no two cars close together in the same lane
  for (int i = 0; i < NCAR; i++) for (int j = i + 1; j < NCAR; j++) if (g.cars[i].alive && g.cars[j].alive && g.cars[i].x == g.cars[j].x)
    TEST_ASSERT_TRUE(fabsf(relZ(g.cars[i].z, g.cars[j].z)) > 4 * SEGL);
}
void test_overtake_counts_once() {
  Game g = R(); g.speed = MAXSP * 0.8f; g.x = 0.66f + 0.9f * 0; g.z = 5000;
  Car& c = g.cars[0]; c.alive = true; c.x = -0.66f; c.z = g.z + 8 * SEGL; c.v = MAXSP * 0.3f;
  g.x = 0.66f; g.spawnT = 99;
  Ctl k = gas(); uint32_t ev = 0; int passes = 0;
  for (int i = 0; i < 180; i++) { g.step(1.f / 60, k); if (g.ev & EV_PASS) passes++; ev |= g.ev; g.ev = 0; g.x = 0.66f; g.cars[1].alive = false; }
  TEST_ASSERT_EQUAL(1, g.passes); TEST_ASSERT_EQUAL(1, passes);
  TEST_ASSERT_EQUAL(0, g.crashes);
  TEST_ASSERT_EQUAL(50, g.score() - g.meters());
}
void test_hitting_a_car_crashes_and_slows() {
  Game g = R(); g.speed = MAXSP * 0.9f; g.z = 5000; g.x = 0; g.spawnT = 99;
  Car& c = g.cars[0]; c.alive = true; c.x = 0; c.z = g.z + 5 * SEGL; c.v = MAXSP * 0.3f;
  uint32_t ev = 0; for (int i = 0; i < 60; i++) { g.step(1.f / 60, gas()); ev |= g.ev; g.ev = 0; }
  TEST_ASSERT_TRUE(ev & EV_CRASH); TEST_ASSERT_EQUAL(1, g.crashes);
  TEST_ASSERT_TRUE(g.speed < MAXSP * 0.5f);
  // no second crash while the car is still flickering
  TEST_ASSERT_TRUE(g.crashT > 0 || g.crashes == 1);
}
void test_hitting_a_tree_crashes() {
  int s = -1, side = 0; for (int i = 20; i < NSEG - 20 && s < 0; i++) for (int sd = -1; sd <= 1; sd += 2) { Obj o = objAt(i, sd); if (o.solid && o.kind != S_CHEV && o.off < 1.5f) { s = i; side = sd; break; } }
  TEST_ASSERT_TRUE(s > 0);
  Game g = R(); g.spawnT = 99; g.speed = MAXSP * 0.6f; g.z = (s - 3) * SEGL; g.x = side * objAt(s, side).off;
  uint32_t ev = 0; for (int i = 0; i < 20; i++) { g.step(1.f / 60, gas()); ev |= g.ev; g.ev = 0; if (g.crashes) break; g.x = side * objAt(s, side).off; }
  TEST_ASSERT_TRUE(ev & EV_CRASH); TEST_ASSERT_TRUE(ev & EV_TREE);
  TEST_ASSERT_TRUE(fabsf(g.x) < objAt(s, side).off - 0.2f);      // pushed back towards the road
}

// ---- the autopilot as a player ----
void test_autopilot_survives_a_lap() {
  Game g = G(); g.phase = Game::RUN; g.time = 999;
  float t = 0; int crashes0 = 0;
  while (t < 70) { Ctl c = autopilot(g, 0.95f); g.step(1.f / 60, c); g.ev = 0; t += 1.f / 60; }
  crashes0 = g.crashes;
  printf("[autopilot] 70 s: %u m, cp %d, passes %u, crashes %d\n", (unsigned)g.meters(), g.cp, (unsigned)g.passes, crashes0);
  TEST_ASSERT_TRUE(g.meters() > 2000);
  TEST_ASSERT_TRUE(g.crashes <= 3);
  TEST_ASSERT_TRUE(g.passes > 3);
}
void test_autopilot_makes_checkpoints_with_the_clock_on() {
  Game g = G(); g.phase = Game::RUN; g.countT = 0;
  float t = 0;
  while (t < 200 && g.phase == Game::RUN) { Ctl c = autopilot(g, 0.97f); g.step(1.f / 60, c); g.ev = 0; t += 1.f / 60; }
  printf("[autopilot] with the clock: %.0f s, %d checkpoints, %u m, crashes %u\n", t, g.cp, (unsigned)g.meters(), (unsigned)g.crashes);
  TEST_ASSERT_TRUE(g.cp >= 3);                      // the clock is fair: a good driver gets far
  TEST_ASSERT_TRUE(g.phase == Game::OVER || t >= 200);   // ...but it does end eventually
}
void test_idle_player_runs_out_of_time() {
  Game g = G(); Ctl none; float t = 0;
  while (t < 100 && g.phase != Game::OVER) { g.step(1.f / 60, none); t += 1.f / 60; }
  TEST_ASSERT_EQUAL(Game::OVER, g.phase);
  TEST_ASSERT_FLOAT_WITHIN(1.5f, COUNT_T + START_TIME, t);
}
void test_driving_without_steering_leaves_the_road() {
  Game g = G(); g.phase = Game::RUN; g.time = 999; bool off = false;
  for (int i = 0; i < 60 * 40 && !off; i++) { g.step(1.f / 60, gas()); g.ev = 0; if (fabsf(g.x) > 1.05f) off = true; }
  TEST_ASSERT_TRUE(off);    // the turns are real: holding the gas without steering ends in the grass
}

// ---- saved state ----
void test_save_valid() {
  Saved s; TEST_ASSERT_TRUE(valid(s));
  s.best = 12345; s.set.tilt = 1; TEST_ASSERT_TRUE(valid(s));
  Saved b; b.ver = 2; TEST_ASSERT_FALSE(valid(b));
  Saved c; c.set.lang = 2; TEST_ASSERT_FALSE(valid(c));
  Saved d; d.best = 99999999; TEST_ASSERT_FALSE(valid(d));
  Saved e; e.set.tilt = 2; TEST_ASSERT_FALSE(valid(e));
}

// ---- the app ----
static uint32_t T = 100000;
static void step(App& a, Input in = Input()) { a.update(in, T += 33); }
static Input OK() { Input i; i.ok = true; return i; }
static Input GAS() { Input i; i.gas = true; return i; }

void test_flow_title_play_over_again() {
  App a; a.begin(fake, nullptr); step(a);
  TEST_ASSERT_EQUAL(App::TITLE, a.scr);
  step(a, OK()); TEST_ASSERT_EQUAL(App::PLAY, a.scr); TEST_ASSERT_EQUAL(Game::COUNT, a.game.phase);
  for (int i = 0; i < 100; i++) step(a); TEST_ASSERT_EQUAL(Game::RUN, a.game.phase);
  for (int i = 0; i < 60; i++) step(a, GAS()); TEST_ASSERT_TRUE(a.game.speed > 0);
  TEST_ASSERT_TRUE(a.engineHz > 80);
  a.game.time = 0.05f; for (int i = 0; i < 10; i++) step(a);
  TEST_ASSERT_EQUAL(Game::OVER, a.game.phase); TEST_ASSERT_TRUE(a.dirty); TEST_ASSERT_TRUE(a.newRecord); TEST_ASSERT_TRUE(a.best > 0);
  step(a, OK()); TEST_ASSERT_EQUAL(Game::OVER, a.game.phase);          // too early: no accidental restart
  for (int i = 0; i < 60; i++) step(a);
  step(a, OK()); TEST_ASSERT_EQUAL(Game::COUNT, a.game.phase); TEST_ASSERT_EQUAL_FLOAT(START_TIME, a.game.time);
}
void test_record_only_grows() {
  App a; a.begin(fake, nullptr); a.best = 99999; step(a); step(a, OK()); for (int i = 0; i < 100; i++) step(a);
  a.game.time = 0.02f; for (int i = 0; i < 5; i++) step(a);
  TEST_ASSERT_EQUAL(99999, a.best); TEST_ASSERT_FALSE(a.newRecord);
  Saved s = a.pack(); App b; b.begin(fake, &s); TEST_ASSERT_EQUAL(99999, b.best);
}
void test_keys_steer_and_tilt_adds() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); for (int i = 0; i < 100; i++) step(a);
  a.game.speed = MAXSP * 0.5f; a.game.z = 0; a.game.x = 0;
  Input r; r.gas = true; r.right = true; for (int i = 0; i < 20; i++) step(a, r);
  TEST_ASSERT_TRUE(a.game.x > 0.05f);
  Input t; t.gas = true; t.tilt = -1; float x0 = a.game.x;
  a.set.tilt = 0; for (int i = 0; i < 20; i++) step(a, t); float xOff = a.game.x;
  a.set.tilt = 1; for (int i = 0; i < 20; i++) step(a, t);
  TEST_ASSERT_TRUE(a.game.x < xOff - 0.05f);    // tilt only steers when switched on
  (void)x0;
}
void test_menu_pause_and_options() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); for (int i = 0; i < 100; i++) step(a); for (int i = 0; i < 30; i++) step(a, GAS());
  float z0 = a.game.z, tm = a.game.time;
  Input m; m.menu = true; step(a, m); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  for (int i = 0; i < 30; i++) step(a, GAS()); TEST_ASSERT_EQUAL_FLOAT(z0, a.game.z); TEST_ASSERT_EQUAL_FLOAT(tm, a.game.time);   // the game stands
  Input dn; dn.down = true; Input ok = OK();
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(0, a.set.lang);
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(0, a.set.sound);
  step(a, dn); step(a, ok); TEST_ASSERT_EQUAL(1, a.set.tilt); TEST_ASSERT_TRUE(a.calibrate);
  Input up; up.up = true; step(a, up); step(a, up); step(a, up); step(a, ok);   // Resume
  TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  step(a, m); step(a, m); TEST_ASSERT_EQUAL(App::PLAY, a.scr);                 // Tab in, Tab out
}
void test_tones_muted_and_engine_silent() {
  App a; a.begin(fake, nullptr); a.set.sound = 0; step(a); step(a, OK());
  int hz, ms; TEST_ASSERT_FALSE(a.takeTone(10000000, hz, ms));
  for (int i = 0; i < 100; i++) step(a); for (int i = 0; i < 20; i++) step(a, GAS());
  TEST_ASSERT_EQUAL(0, a.engineHz);
}
void test_engine_pitch_rises_with_speed() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); for (int i = 0; i < 100; i++) step(a);
  a.game.speed = MAXSP * 0.05f; step(a, GAS()); int lo = a.engineHz;
  a.game.speed = MAXSP * 0.19f; step(a, GAS()); int hi = a.engineHz;   // end of first gear
  a.game.speed = MAXSP * 0.21f; step(a, GAS()); int shift = a.engineHz; // just after the shift: lower note
  a.game.speed = MAXSP * 0.99f; step(a, GAS()); int top = a.engineHz;
  TEST_ASSERT_TRUE(hi > lo); TEST_ASSERT_TRUE(shift < hi); TEST_ASSERT_TRUE(top > lo);
  TEST_ASSERT_TRUE(lo > 60 && top < 600);
}

// ---- drawing stays on the screen ----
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
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, 6 * size * (int)strlen(s), 8 * size); }
};
void test_screens_stay_inside_the_display() {
  for (int lang = 0; lang < 2; lang++) {
    App a; a.begin(fake, nullptr); a.set.lang = lang; step(a);
    { Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    step(a, OK());
    for (int i = 0; i < 100; i++) { step(a); Probe p; p.margin = 8; a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "countdown"); }
    // drive the whole lap with the autopilot (and some wild steering): every frame stays inside the display
    int maxCalls = 0;
    for (int i = 0; i < 30 * 75; i++) {
      Ctl c = autopilot(a.game, 1.f); Input in; in.gas = true; in.left = c.steer < -0.3f; in.right = c.steer > 0.3f;
      if ((i / 90) % 7 == 3) { in.left = false; in.right = true; }
      a.game.time = 50;
      step(a, in);
      Probe p; p.margin = 8; a.draw(p); maxCalls = std::max(maxCalls, p.calls);
      TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "run");
    }
    printf("[draw] max draw calls per frame: %d\n", maxCalls);
    TEST_ASSERT_TRUE(maxCalls < 1400);
    a.game.time = 0.01f; for (int i = 0; i < 100; i++) step(a); { Probe p; p.margin = 8; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    a.scr = App::MENU; for (int s = 0; s < 4; s++) { a.sel = s; Probe p; a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_track_shape);
  RUN_TEST(test_wrap_helpers);
  RUN_TEST(test_roadside_is_deterministic_and_clear_of_the_road);
  RUN_TEST(test_gas_accelerates_to_top_speed);
  RUN_TEST(test_brake_coast_and_never_negative);
  RUN_TEST(test_steering_moves_and_curve_pushes_out);
  RUN_TEST(test_drift_grows_with_speed_and_skid_flag);
  RUN_TEST(test_offroad_slows_and_x_is_bounded);
  RUN_TEST(test_hills_change_speed);
  RUN_TEST(test_countdown_then_go);
  RUN_TEST(test_time_runs_and_game_over);
  RUN_TEST(test_checkpoint_adds_time_once_and_bonus_shrinks);
  RUN_TEST(test_next_gate_distance);
  RUN_TEST(test_traffic_spawns_ahead_in_lanes_and_is_slower);
  RUN_TEST(test_overtake_counts_once);
  RUN_TEST(test_hitting_a_car_crashes_and_slows);
  RUN_TEST(test_hitting_a_tree_crashes);
  RUN_TEST(test_autopilot_survives_a_lap);
  RUN_TEST(test_autopilot_makes_checkpoints_with_the_clock_on);
  RUN_TEST(test_idle_player_runs_out_of_time);
  RUN_TEST(test_driving_without_steering_leaves_the_road);
  RUN_TEST(test_save_valid);
  RUN_TEST(test_flow_title_play_over_again);
  RUN_TEST(test_record_only_grows);
  RUN_TEST(test_keys_steer_and_tilt_adds);
  RUN_TEST(test_menu_pause_and_options);
  RUN_TEST(test_tones_muted_and_engine_silent);
  RUN_TEST(test_engine_pitch_rises_with_speed);
  RUN_TEST(test_screens_stay_inside_the_display);
  return UNITY_END();
}
