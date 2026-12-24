#include <unity.h>
#include "flap.h"
#include "stack.h"
#include "copter.h"
#include "timing.h"
#include "hook.h"
#include "rhythm.h"
#include "lander.h"
#include "duel.h"
#include "records.h"
using namespace ob;

void setUp() {}
void tearDown() {}

// ---- Btn
void test_btn_edges_and_long_press() {
  Btn b;
  b.update(false, 0); TEST_ASSERT_FALSE(b.pressed);
  b.update(true, 100); TEST_ASSERT_TRUE(b.pressed); TEST_ASSERT_FALSE(b.longFired);
  b.update(true, 300); TEST_ASSERT_FALSE(b.pressed); TEST_ASSERT_FALSE(b.longFired);
  b.update(true, 650); TEST_ASSERT_TRUE(b.longFired);
  b.update(true, 900); TEST_ASSERT_FALSE(b.longFired);          // fires once
  b.update(false, 950); TEST_ASSERT_TRUE(b.released); TEST_ASSERT_FALSE(b.shortRelease);
  b.update(true, 1000); b.update(false, 1200);
  TEST_ASSERT_TRUE(b.released); TEST_ASSERT_TRUE(b.shortRelease);
}

// ---- flap
void test_flap_gravity_flap_and_ground() {
  Flap f; f.reset(1);
  float y0 = f.y; f.step(0.02f, false);
  TEST_ASSERT_TRUE(f.y > y0);
  f.step(0.02f, true);
  TEST_ASSERT_TRUE(f.vy < 0);
  for (int i = 0; i < 300 && !f.over; i++) f.step(0.02f, false);
  TEST_ASSERT_TRUE(f.over);      // falls to the ground
  TEST_ASSERT_EQUAL(0, f.score);
}
void test_flap_pipe_collision_and_gap_bounds() {
  Flap f; f.reset(1);
  f.p[0].on = true; f.p[0].x = Flap::BX; f.p[0].gapY = 120; f.y = 30; f.nextSpawn = 1e9f;
  f.step(0.001f, false);
  TEST_ASSERT_TRUE(f.over);
  for (uint32_t s = 1; s < 50; s++) {
    Flap g; g.reset(s);
    for (int i = 0; i < 3000 && !g.over; i++) {
      g.step(0.02f, g.y > 70);
      for (auto& q : g.p) if (q.on) TEST_ASSERT_TRUE(q.gapY - Flap::GAP / 2 >= TOP && q.gapY + Flap::GAP / 2 <= H);
    }
  }
}
void test_flap_playable_by_bot() {
  for (uint32_t s = 1; s <= 10; s++) {
    Flap f; f.reset(s);
    for (int i = 0; i < 60 * 50 && !f.over; i++) {
      float target = 70, bx = 1e9f;   // nearest pipe still ahead
      for (auto& q : f.p) if (q.on && q.x + Flap::PW > Flap::BX - 2 && q.x < bx) { target = q.gapY; bx = q.x; }
      f.step(1.f / 60, f.y + 8 + f.vy * 0.05f > target + Flap::GAP / 2 - 4 && f.vy > 0);
    }
    TEST_ASSERT_TRUE(f.score >= 15);
  }
}
void test_flap_score_counts_passed_pipes() {
  Flap f; f.reset(1); f.nextSpawn = 1e9f;
  f.p[0].on = true; f.p[0].x = Flap::BX - Flap::PW + 1; f.p[0].gapY = 75; f.y = 70; f.vy = 0;
  f.step(0.05f, false);
  TEST_ASSERT_EQUAL(1, f.score);
  f.step(0.05f, false);
  TEST_ASSERT_EQUAL(1, f.score);
}

// ---- stack
void test_stack_trim() {
  Stack s; s.reset();
  s.x = s.topX() + 20; s.w = s.topW();
  TEST_ASSERT_TRUE(s.drop());
  TEST_ASSERT_EQUAL_FLOAT(60, s.topW());
  TEST_ASSERT_EQUAL_FLOAT(s.hx[0] + 20, s.topX());
  TEST_ASSERT_EQUAL_FLOAT(20, s.lostW);
  TEST_ASSERT_EQUAL(1, s.score);
  s.x = s.topX() - 15; s.w = s.topW();   // overhang on the left
  TEST_ASSERT_TRUE(s.drop());
  TEST_ASSERT_EQUAL_FLOAT(45, s.topW());
}
void test_stack_perfect_and_miss() {
  Stack s; s.reset();
  s.x = s.topX() + 2; s.w = s.topW();
  TEST_ASSERT_TRUE(s.drop());
  TEST_ASSERT_TRUE(s.lastPerfect);
  TEST_ASSERT_EQUAL_FLOAT(80, s.topW());
  TEST_ASSERT_EQUAL_FLOAT(s.hx[0], s.topX());      // snapped
  s.x = 0; s.w = 20; s.hx[s.top()] = 200; s.hw[s.top()] = 30;
  TEST_ASSERT_FALSE(s.drop());
  TEST_ASSERT_TRUE(s.over);
}
void test_stack_motion_speed_and_streak() {
  Stack s; s.reset();
  float last = s.x;
  for (int i = 0; i < 100; i++) { s.step(0.02f); TEST_ASSERT_TRUE(s.x >= 0 && s.x + s.w <= W); }
  TEST_ASSERT_TRUE(s.x != last);
  for (int i = 0; i < 100; i++) { s.x = s.topX(); s.drop(); }
  TEST_ASSERT_TRUE(s.speed <= 230.01f);
  TEST_ASSERT_TRUE(s.topW() <= 80.01f);
  TEST_ASSERT_FALSE(s.over);
  TEST_ASSERT_EQUAL(100, s.score);
}

// ---- copter
void test_copter_physics_and_bounds() {
  Copter c; c.reset(1);
  float y0 = c.y; c.step(0.02f, true); TEST_ASSERT_TRUE(c.y < y0);
  Copter d; d.reset(1);
  for (int i = 0; i < 200 && !d.over; i++) d.step(0.02f, false);
  TEST_ASSERT_TRUE(d.over);
  for (uint32_t s = 1; s < 40; s++) {
    Copter g; g.reset(s);
    for (int i = 0; i < 5000; i++) {
      g.step(0.02f, false); g.over = false; g.y = 70;  // only exercise the generator
      for (int k = 0; k < Copter::COLS; k++) {
        TEST_ASSERT_TRUE(g.bot[k] - g.top[k] >= 44);
        TEST_ASSERT_TRUE(g.top[k] >= TOP && g.bot[k] <= H);
      }
    }
  }
}
void test_copter_playable_by_bot() {
  for (uint32_t s = 1; s <= 10; s++) {
    Copter c; c.reset(s);
    for (int i = 0; i < 60 * 40 && !c.over; i++) {
      int col = Copter::HX / Copter::CW + 3;
      float mid = (c.top[col] + c.bot[col]) / 2.f;
      c.step(1.f / 60, c.y + 3 + c.vy * 0.15f > mid);
    }
    TEST_ASSERT_FALSE(c.over);
    TEST_ASSERT_TRUE(c.score > 200);
  }
}

// ---- timing
void test_timing_wave_hit_miss_shrink() {
  Timing t; t.reset(1);
  t.phase = 0; TEST_ASSERT_EQUAL_FLOAT(0, t.pos());
  t.phase = 0.25f; TEST_ASSERT_EQUAL_FLOAT(0.5f, t.pos());
  t.phase = 0.75f; TEST_ASSERT_EQUAL_FLOAT(0.5f, t.pos());
  t.phase = 0.5f; TEST_ASSERT_EQUAL_FLOAT(1.f, t.pos());
  float w0 = t.width;
  t.centre = 0.5f; t.phase = 0.25f;
  TEST_ASSERT_TRUE(t.stop());
  TEST_ASSERT_TRUE(t.lastPerfect);
  TEST_ASSERT_EQUAL(3, t.score);
  TEST_ASSERT_TRUE(t.width < w0);
  t.centre = 0.9f; t.phase = 0.1f;
  TEST_ASSERT_FALSE(t.stop());
  TEST_ASSERT_EQUAL(2, t.lives);
  t.stop(); t.stop();
  TEST_ASSERT_TRUE(t.over);
}
void test_timing_limits() {
  Timing t; t.reset(2);
  for (int i = 0; i < 100; i++) { t.centre = t.pos(); t.stop(); TEST_ASSERT_TRUE(t.centre >= 0 && t.centre <= 1); }
  TEST_ASSERT_TRUE(t.width >= Timing::MIN_W - 1e-6f);
  TEST_ASSERT_TRUE(t.speed <= 1.6f + 1e-6f);
  for (int i = 0; i < 1000; i++) {
    t.step(0.016f);
    TEST_ASSERT_TRUE(t.phase >= 0 && t.phase < 1.f);
    TEST_ASSERT_TRUE(t.centre - t.width / 2 >= 0 && t.centre + t.width / 2 <= 1.f);
  }
}

// ---- hook
void test_hook_cast_and_score() {
  Hook h; h.reset(1);
  h.step(0.016f, false); TEST_ASSERT_EQUAL(Hook::AIM, h.phase);
  h.step(0.016f, true); TEST_ASSERT_EQUAL(Hook::CHARGE, h.phase);
  for (int i = 0; i < 30; i++) h.step(0.016f, true);
  TEST_ASSERT_TRUE(h.power > 0.3f);
  h.step(0.016f, false);
  float p = h.power;
  TEST_ASSERT_EQUAL(Hook::FLY, h.phase);
  TEST_ASSERT_EQUAL_FLOAT(Hook::distOf(p), h.hookPos);
  h.fish = h.hookPos + 0.02f;
  for (int i = 0; i < 100 && h.phase == Hook::FLY; i++) h.step(0.016f, false);
  TEST_ASSERT_TRUE(h.lastCatch);
  TEST_ASSERT_TRUE(h.score >= 50 && h.score <= 100);
}
void test_hook_power_oscillates_and_ends() {
  Hook h; h.reset(3);
  h.step(0.01f, true);
  float mx = 0; bool dec = false, prev = false;
  for (int i = 0; i < 400; i++) { float p0 = h.power; h.step(0.016f, true); if (h.power > mx) mx = h.power; if (h.power < p0) dec = true; (void)prev; }
  TEST_ASSERT_TRUE(mx <= 1.f); TEST_ASSERT_TRUE(dec);
  Hook g; g.reset(4);
  for (int c = 0; c < Hook::CASTS; c++) {
    g.step(0.016f, true); g.step(0.016f, false);   // quick short cast
    for (int i = 0; i < 400 && g.phase != Hook::AIM && g.phase != Hook::DONE; i++) g.step(0.016f, false);
  }
  TEST_ASSERT_TRUE(g.over());
  TEST_ASSERT_EQUAL(0, g.score);  // tiny casts never reached the fish (fish >= 0.25)
}
void test_hook_range() {
  TEST_ASSERT_TRUE(Hook::distOf(0) >= 0.1f - 1e-6f && Hook::distOf(1) <= 0.95f + 1e-6f);
  Hook h; h.reset(1);
  for (int i = 0; i < 100; i++) { h.newFish(); TEST_ASSERT_TRUE(h.fish >= 0.25f && h.fish <= 0.92f); TEST_ASSERT_TRUE(Hook::distOf(1) > h.fish); }
}

// ---- rhythm
void test_rhythm_grades() {
  Rhythm r; r.reset();
  r.now = r.time[0] + 0.02f;
  TEST_ASSERT_EQUAL(2, r.tap());
  TEST_ASSERT_EQUAL(100 + 5, r.score);
  TEST_ASSERT_EQUAL(330, r.lastFreq);
  r.now = r.time[1] - 0.10f;
  TEST_ASSERT_EQUAL(1, r.tap());
  TEST_ASSERT_EQUAL(2, r.combo);
  r.now = r.time[2] - 0.30f;     // nothing in range
  TEST_ASSERT_EQUAL(0, r.tap());
  TEST_ASSERT_EQUAL(0, r.combo);
}
void test_rhythm_miss_and_no_double_hit() {
  Rhythm r; r.reset();
  r.now = r.time[0] + 0.01f; r.tap();
  r.now = r.time[0] + 0.02f;      // same note cannot be hit twice
  TEST_ASSERT_EQUAL(0, r.tap());
  Rhythm m; m.reset();
  m.now = m.time[0] + Rhythm::MISS + 0.05f; m.step(0.001f);
  TEST_ASSERT_EQUAL(3, m.state[0]);
  TEST_ASSERT_EQUAL(1, m.misses);
}
void test_rhythm_perfect_run_and_end() {
  Rhythm r; r.reset();
  for (int i = 0; i < r.n; i++) { r.now = r.time[i]; r.tap(); }
  TEST_ASSERT_TRUE(r.over);
  TEST_ASSERT_EQUAL(r.n, r.perfects);
  TEST_ASSERT_EQUAL(r.n, r.bestCombo);
  Rhythm idle; idle.reset();
  for (int i = 0; i < 2000 && !idle.over; i++) idle.step(0.016f);
  TEST_ASSERT_TRUE(idle.over); TEST_ASSERT_EQUAL(idle.n, idle.misses); TEST_ASSERT_EQUAL(0, idle.score);
}

// ---- lander
void test_lander_fall_thrust_fuel() {
  Lander l; l.reset();
  float y0 = l.y; l.step(0.05f, false); TEST_ASSERT_TRUE(l.y > y0);
  Lander t; t.reset();
  for (int i = 0; i < 100; i++) t.step(0.02f, true);
  TEST_ASSERT_TRUE(t.vy < 0 || t.y <= TOP + 0.01f);
  TEST_ASSERT_TRUE(t.fuel < 100);
  for (int i = 0; i < 2000; i++) t.step(0.02f, true);
  TEST_ASSERT_EQUAL_FLOAT(0, t.fuel);     // empty tank: no more thrust
  TEST_ASSERT_FALSE(t.thrusting);
}
void test_lander_crash_free_fall() {
  Lander l; l.reset();
  for (int i = 0; i < 400 && l.state == Lander::FLYING; i++) l.step(0.02f, false);
  TEST_ASSERT_TRUE(l.over());
}
void test_lander_soft_landing_by_bot() {
  Lander l; l.reset();
  for (int i = 0; i < 4000 && l.state == Lander::FLYING; i++) l.step(0.01f, l.vy > 14.f);
  TEST_ASSERT_EQUAL(Lander::LANDED, l.state);
  TEST_ASSERT_TRUE(l.score >= 100);
  l.nextLevel();
  TEST_ASSERT_EQUAL(2, l.level); TEST_ASSERT_TRUE(l.padW < 64); TEST_ASSERT_TRUE(l.padSpeed > 0);
  TEST_ASSERT_EQUAL(Lander::FLYING, l.state);
}
void test_lander_off_pad_crashes() {
  Lander l; l.reset();
  l.padX = 10;     // pad far away from the ship
  l.padSpeed = 0;
  for (int i = 0; i < 4000 && l.state == Lander::FLYING; i++) l.step(0.01f, l.vy > 14.f);
  TEST_ASSERT_EQUAL(Lander::CRASHED, l.state);
}

// ---- duel
void test_duel_win_lose_foul() {
  Duel d; d.reset(1);
  d.press();                           // too early
  TEST_ASSERT_TRUE(d.foul); TEST_ASSERT_TRUE(d.over);
  Duel w; w.reset(2);
  while (w.phase == Duel::WAIT) w.step(0.05f);
  TEST_ASSERT_EQUAL(Duel::GO, w.phase);
  w.botMs = 300; w.t = 0;
  w.step(0.075f); w.step(0.075f);
  uint32_t ms = w.press();
  TEST_ASSERT_TRUE(ms >= 148 && ms <= 152);
  TEST_ASSERT_TRUE(w.won); TEST_ASSERT_EQUAL(1, w.wins); TEST_ASSERT_FALSE(w.over);
  w.next(); TEST_ASSERT_EQUAL(Duel::WAIT, w.phase);
  Duel l; l.reset(3); while (l.phase == Duel::WAIT) l.step(0.05f); l.botMs = 200; l.step(0.1f); l.step(0.1f); l.step(0.1f);   // bot already shot
  TEST_ASSERT_TRUE(l.over); TEST_ASSERT_FALSE(l.won);
  Duel s; s.reset(3); while (s.phase == Duel::WAIT) s.step(0.05f); s.botMs = 200; s.step(0.199f);
  s.t = 0.25f; s.press();
  TEST_ASSERT_TRUE(s.over);
}
void test_duel_bot_gets_faster_with_wins() {
  Duel d; d.reset(5);
  float first = 0, later = 0;
  d.wins = 0; for (int i = 0; i < 50; i++) { d.newRound(); first += d.botMs; }
  d.wins = 10; for (int i = 0; i < 50; i++) { d.newRound(); later += d.botMs; }
  TEST_ASSERT_TRUE(later < first);
  d.wins = 100; d.newRound(); TEST_ASSERT_TRUE(d.botMs >= 140);
  for (int i = 0; i < 100; i++) { d.newRound(); TEST_ASSERT_TRUE(d.delay >= 1.3f && d.delay <= 4.5f); }
}

// ---- records
void test_records() {
  Records r;
  TEST_ASSERT_FALSE(r.submit(0, 0));
  TEST_ASSERT_TRUE(r.submit(0, 10));
  TEST_ASSERT_FALSE(r.submit(0, 10));
  TEST_ASSERT_FALSE(r.submit(0, 5));
  TEST_ASSERT_TRUE(r.submit(0, 11));
  TEST_ASSERT_FALSE(r.submit(8, 100));
  TEST_ASSERT_TRUE(r.submitReaction(250));
  TEST_ASSERT_FALSE(r.submitReaction(300));
  TEST_ASSERT_TRUE(r.submitReaction(180));
  TEST_ASSERT_EQUAL(180, r.bestReact);
  Saved s = pack(r); Records q;
  TEST_ASSERT_TRUE(unpack(s, q));
  TEST_ASSERT_EQUAL(11, q.hi[0]); TEST_ASSERT_EQUAL(180, q.bestReact);
  s.ver = 2; TEST_ASSERT_FALSE(unpack(s, q));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_btn_edges_and_long_press);
  RUN_TEST(test_flap_gravity_flap_and_ground); RUN_TEST(test_flap_pipe_collision_and_gap_bounds);
  RUN_TEST(test_flap_playable_by_bot); RUN_TEST(test_flap_score_counts_passed_pipes);
  RUN_TEST(test_stack_trim); RUN_TEST(test_stack_perfect_and_miss); RUN_TEST(test_stack_motion_speed_and_streak);
  RUN_TEST(test_copter_physics_and_bounds); RUN_TEST(test_copter_playable_by_bot);
  RUN_TEST(test_timing_wave_hit_miss_shrink); RUN_TEST(test_timing_limits);
  RUN_TEST(test_hook_cast_and_score); RUN_TEST(test_hook_power_oscillates_and_ends); RUN_TEST(test_hook_range);
  RUN_TEST(test_rhythm_grades); RUN_TEST(test_rhythm_miss_and_no_double_hit); RUN_TEST(test_rhythm_perfect_run_and_end);
  RUN_TEST(test_lander_fall_thrust_fuel); RUN_TEST(test_lander_crash_free_fall);
  RUN_TEST(test_lander_soft_landing_by_bot); RUN_TEST(test_lander_off_pad_crashes);
  RUN_TEST(test_duel_win_lose_foul); RUN_TEST(test_duel_bot_gets_faster_with_wins);
  RUN_TEST(test_records);
  return UNITY_END();
}
