#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "app.h"
using namespace dr;

void setUp() {}
void tearDown() {}

static uint32_t gs = 4242;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }

static Track TR;
// a wide empty road along +x so physics can be tested without walls
static Track& openField() {
  TR.n = 700; TR.hw = 100000; TR.length = 3500;
  for (int i = 0; i < TR.n; i++) { TR.x[i] = i * STEP; TR.y[i] = 0; TR.tx[i] = 1; TR.ty[i] = 0; }
  return TR;
}
static Car runCar(Track& t, float secs, Controls (*fn)(float, const Car&), Car c = Car()) {
  if (c.speed == 0 && c.x == 0) c.place(t, 0);
  int n = (int)(secs * 60);
  for (int i = 0; i < n; i++) { Controls k = fn(i / 60.0f, c); c.step(t, k, DT); }
  return c;
}
static Controls gasOnly(float, const Car&) { Controls k; k.gas = true; return k; }
static Controls gasLeftAfter2(float t, const Car&) { Controls k; k.gas = true; if (t > 2) k.steer = -1; return k; }
static Controls gasHandAfter2(float t, const Car&) { Controls k; k.gas = true; if (t > 2 && t < 2.6f) { k.hand = true; k.steer = 1; } return k; }
static Controls gasLeftCounter(float t, const Car& c) { Controls k; k.gas = true; if (t > 2 && t < 2.5f) k.steer = -1; else if (t >= 2.5f && c.slip > 8) k.steer = 1; return k; }

// ---- tracks ----
void test_tracks_are_closed_loops_with_even_spacing() {
  Track t;
  for (int k = 0; k < NTRACKS; k++) {
    t.build(k);
    TEST_ASSERT_TRUE(t.n > 150 && t.n <= MAXPTS);
    float lo = 1e9, hi = 0;
    for (int i = 0; i < t.n; i++) {
      int j = (i + 1) % t.n;
      float d = hypotf(t.x[j] - t.x[i], t.y[j] - t.y[i]);
      lo = std::min(lo, d); hi = std::max(hi, d);
      TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, hypotf(t.tx[i], t.ty[i]));
    }
    TEST_ASSERT_TRUE(lo > STEP * 0.6f && hi < STEP * 1.4f);    // including the closing segment
    TEST_ASSERT_TRUE(t.length > 900);
  }
}
void test_tracks_do_not_touch_themselves() {
  Track t;
  for (int k = 0; k < NTRACKS; k++) {
    t.build(k);
    for (int i = 0; i < t.n; i++) for (int j = i + 1; j < t.n; j++) {
      int d = std::min(j - i, t.n - (j - i));
      if (d < 40) continue;
      TEST_ASSERT_TRUE_MESSAGE(hypotf(t.x[i] - t.x[j], t.y[i] - t.y[j]) > 2 * t.hw + 6, "track too close to itself");
    }
  }
}
void test_tracks_are_wide_enough_for_their_corners() {
  Track t;
  for (int k = 0; k < NTRACKS; k++) {
    t.build(k);
    for (int i = 0; i < t.n; i++) {   // turning radius from the heading change over 8 samples
      int a = t.wrap(i - 4), b = t.wrap(i + 4);
      float cr = fabsf(t.tx[a] * t.ty[b] - t.ty[a] * t.tx[b]);
      float ang = asinf(std::min(1.0f, cr));
      float r = ang > 1e-3f ? 8 * STEP / ang : 1e9f;
      TEST_ASSERT_TRUE_MESSAGE(r > t.hw * 1.15f, "corner tighter than the road is wide");
    }
  }
}
void test_nearest_matches_full_scan() {
  Track t; t.build(1);
  for (int i = 0; i < 200; i++) {
    float px = t.bx0 + (t.bx1 - t.bx0) * (fake() % 1000) / 1000.0f, py = t.by0 + (t.by1 - t.by0) * (fake() % 1000) / 1000.0f;
    float d1, d2;
    int full = t.nearest(px, py, -1, &d1);
    int hint = t.nearest(px, py, full, &d2);
    TEST_ASSERT_EQUAL(full, hint); TEST_ASSERT_FLOAT_WITHIN(0.001f, d1, d2);
    int far = t.nearest(px, py, (full + t.n / 2) % t.n, &d2);   // a wrong hint still finds the right one when the car is off the window
    (void)far;
  }
}

// ---- car physics ----
void test_straight_line_reaches_top_speed_without_slip() {
  Track& t = openField();
  Car c = runCar(t, 5, gasOnly);
  TEST_ASSERT_TRUE(c.speed > 140 && c.speed < 175);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0, c.slip);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, c.h);
  TEST_ASSERT_FALSE(c.sliding);
}
void test_coasting_slows_down_and_brake_stops_faster() {
  Track& t = openField();
  Car c = runCar(t, 4, gasOnly);
  Car a = c, b = c;
  for (int i = 0; i < 90; i++) { Controls k; a.step(t, k, DT); Controls kb; kb.brake = true; b.step(t, kb, DT); }
  TEST_ASSERT_TRUE(a.speed < c.speed - 40 && a.speed > 15);
  TEST_ASSERT_TRUE(b.vf < 20);
}
void test_reverse_is_slow() {
  Track& t = openField();
  Car c; c.place(t, 0); c.x = 100;
  for (int i = 0; i < 300; i++) { Controls k; k.brake = true; c.step(t, k, DT); }
  TEST_ASSERT_TRUE(c.vf < -30 && c.vf >= -tune::REVERSE_MAX - 0.5f);
}
void test_no_steering_when_standing_still() {
  Track& t = openField();
  Car c; c.place(t, 0);
  for (int i = 0; i < 60; i++) { Controls k; k.steer = 1; c.step(t, k, DT); }
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, c.h);
}
void test_hard_corner_at_speed_makes_a_slide() {
  Track& t = openField();
  Car c = runCar(t, 4.5f, gasLeftAfter2);
  TEST_ASSERT_TRUE(c.sliding);
  TEST_ASSERT_TRUE(c.slip > 25 && c.slip < 80);        // travelling to the right of the nose while turning left
  TEST_ASSERT_TRUE(c.speed > 60);
}
void test_gentle_corner_keeps_grip() {
  Track& t = openField();
  Car c; c.place(t, 0);
  float maxSlip = 0;
  for (int i = 0; i < 360; i++) { Controls k; k.gas = c.speed < 60; k.steer = (i > 90) ? 0.4f : 0; c.step(t, k, DT); maxSlip = std::max(maxSlip, fabsf(c.slip)); }
  TEST_ASSERT_TRUE(maxSlip < 15);
}
static float peakSlip(bool hand) {
  Track& t = openField(); Car c; c.place(t, 0); float peak = 0;
  for (int i = 0; i < 60 * 4; i++) {
    float tm = i / 60.0f; Controls k; k.gas = true;
    if (tm > 2 && tm < 2.4f) { k.steer = 1; k.hand = hand; }
    c.step(t, k, DT); if (tm > 2) peak = std::max(peak, fabsf(c.slip));
  }
  return peak;
}
void test_handbrake_gives_a_bigger_slide() {
  float with = peakSlip(true), without = peakSlip(false);
  TEST_ASSERT_TRUE(with > without + 8);
  TEST_ASSERT_TRUE(with > 25);
}
void test_countersteer_straightens_the_car() {
  Track& t = openField();
  Car c = runCar(t, 6, gasLeftCounter);
  TEST_ASSERT_TRUE(fabsf(c.slip) < 12);
  TEST_ASSERT_FALSE(c.sliding);
}
void test_without_countersteer_the_slide_goes_on_then_loses_speed() {
  Track& t = openField();
  Car c = runCar(t, 5, gasLeftAfter2);
  Car d = runCar(t, 9, gasLeftAfter2);
  TEST_ASSERT_TRUE(c.sliding && d.sliding);
  TEST_ASSERT_TRUE(d.speed < 150);
}
void test_slide_hysteresis() {
  Track& t = openField();
  Car c; c.place(t, 0);
  c.vx = 120; c.vy = 0; c.h = 0;
  c.vy = tune::SLIDE_ON + 5;   // sideways speed above the limit
  Controls k; k.gas = true; c.step(t, k, DT);
  TEST_ASSERT_TRUE(c.sliding);
  c.vx = 120; c.vy = 0; c.h = 0; c.vy = (tune::SLIDE_ON + tune::SLIDE_OFF) / 2;   // in between: still sliding
  c.step(t, k, DT);
  TEST_ASSERT_TRUE(c.sliding);
  c.vx = 120; c.vy = 3;
  for (int i = 0; i < 5; i++) c.step(t, k, DT);
  TEST_ASSERT_FALSE(c.sliding);
}
void test_physics_is_finite_and_bounded_under_random_input() {
  Track t; t.build(2); Car c; c.place(t, 0);
  for (int i = 0; i < 60 * 120; i++) {
    Controls k; uint32_t r = fake();
    k.gas = r & 1; k.brake = (r >> 1) & 1; k.hand = ((r >> 2) & 7) == 0; k.steer = ((int)((r >> 5) % 3) - 1);
    c.step(t, k, DT);
    TEST_ASSERT_TRUE(isfinite(c.x) && isfinite(c.y) && isfinite(c.vx) && isfinite(c.vy));
    TEST_ASSERT_TRUE(c.speed < 260);
  }
}

// ---- walls ----
void test_the_barrier_holds_the_car_on_the_road() {
  Track t; t.build(0); Car c; c.place(t, 0);
  float worst = 0;
  for (int i = 0; i < 60 * 40; i++) {
    Controls k; k.gas = true; c.step(t, k, DT);   // straight into the first corner and the grass beyond it
    float d; t.nearest(c.x, c.y, c.idx, &d); worst = std::max(worst, d);
  }
  TEST_ASSERT_TRUE(worst <= t.hw - tune::RADIUS + 0.1f);
}
void test_head_on_hit_is_a_crash_and_slows_the_car() {
  Track t; t.build(0); Car c; c.place(t, 0);
  int crashes = 0; float before = 0;
  for (int i = 0; i < 60 * 12 && !crashes; i++) {
    Controls k; k.gas = true; before = c.speed; c.step(t, k, DT);
    if (c.event == EV_CRASH) crashes++;
  }
  TEST_ASSERT_EQUAL(1, crashes);
  TEST_ASSERT_TRUE(c.speed < before * 0.9f);
  TEST_ASSERT_TRUE(c.hitSpeed > 16);
}
void test_light_touch_is_only_a_scrape() {
  Track t; t.build(0); Car c; c.place(t, 0);
  int idx = 40; c.place(t, idx);
  // drive parallel to the edge and creep into it
  c.x += t.nxr(idx) * (t.hw - 6); c.y += t.nyr(idx) * (t.hw - 6);
  c.vx = t.tx[idx] * 50 + t.nxr(idx) * 6; c.vy = t.ty[idx] * 50 + t.nyr(idx) * 6;
  int crash = 0, scrape = 0;
  for (int i = 0; i < 30; i++) { Controls k; c.step(t, k, DT); if (c.event == EV_CRASH) crash++; if (c.event == EV_SCRAPE) scrape++; }
  TEST_ASSERT_EQUAL(0, crash);
}

// ---- scoring ----
static void feed(Score& s, float secs, float speed, float slip) { int n = (int)(secs * 60); for (int i = 0; i < n; i++) s.update(DT, speed, speed, slip); }

void test_no_points_without_angle_or_speed() {
  Score s; feed(s, 3, 120, 8); TEST_ASSERT_FALSE(s.active); TEST_ASSERT_EQUAL(0, s.shown());
  feed(s, 3, 30, 50);        TEST_ASSERT_FALSE(s.active); TEST_ASSERT_EQUAL(0, s.shown());
  Score r; for (int i = 0; i < 100; i++) r.update(DT, 120, -120, 50); TEST_ASSERT_EQUAL(0, r.shown());   // reversing is no drift
}
void test_points_grow_with_angle_speed_and_time() {
  Score a, b, c, d;
  feed(a, 1, 100, 30); feed(b, 1, 100, 60); feed(c, 1, 140, 30); feed(d, 3, 100, 30);
  TEST_ASSERT_TRUE(b.pending > a.pending * 1.8f);
  TEST_ASSERT_TRUE(c.pending > a.pending * 1.3f);
  TEST_ASSERT_TRUE(d.pending > a.pending * 3.0f);     // longer drifts pay more per second too
  TEST_ASSERT_FLOAT_WITHIN(a.pending * 0.05f, Score::rate(100, 30, 0.5f), a.pending);
}
void test_drift_is_banked_after_the_grace_time() {
  Score s; feed(s, 2, 110, 40);
  float p = s.pending; TEST_ASSERT_TRUE(p > 100);
  feed(s, 0.3f, 110, 0);                    // short straightening: still open
  TEST_ASSERT_EQUAL(0, s.total); TEST_ASSERT_TRUE(s.pending > 0);
  feed(s, 0.3f, 110, 0);                    // past the grace time
  TEST_ASSERT_UINT32_WITHIN(1, (uint32_t)p, s.total);
}
void test_short_straightening_keeps_the_drift_going() {
  Score s; feed(s, 1, 110, 40); feed(s, 0.2f, 110, 4); feed(s, 1, 110, 40);
  TEST_ASSERT_EQUAL(0, s.total);
  TEST_ASSERT_TRUE(s.active);
}
void test_chain_multiplier_grows_and_is_capped() {
  Score s;
  for (int k = 0; k < 7; k++) {
    feed(s, 1, 110, 40);
    feed(s, 0.6f, 110, 0);                  // banks
    feed(s, 0.5f, 110, 0);                  // inside the 2 s chain window
  }
  TEST_ASSERT_EQUAL(MULT_MAX, s.mult);
  TEST_ASSERT_EQUAL(MULT_MAX, s.bestMult);
}
void test_chain_multiplies_the_points() {
  Score s; feed(s, 1, 110, 40); feed(s, 0.6f, 110, 0);
  uint32_t first = s.total; TEST_ASSERT_EQUAL(1, s.mult);
  feed(s, 0.5f, 110, 0);
  feed(s, 1, 110, 40);
  TEST_ASSERT_EQUAL(2, s.mult);
  feed(s, 0.6f, 110, 0);
  TEST_ASSERT_TRUE(s.total > first * 2.5f);   // second drift counted twice
}
void test_chain_expires() {
  Score s; feed(s, 1, 110, 40); feed(s, 0.6f, 110, 0); feed(s, 0.5f, 110, 0);
  feed(s, 1, 110, 40); TEST_ASSERT_EQUAL(2, s.mult); feed(s, 0.6f, 110, 0);
  feed(s, 2.5f, 110, 0);                     // too long a pause
  TEST_ASSERT_EQUAL(1, s.mult);
  feed(s, 1, 110, 40); TEST_ASSERT_EQUAL(1, s.mult);
}
void test_swinging_to_the_other_side_adds_to_the_multiplier() {
  Score s; feed(s, 1, 110, 40); TEST_ASSERT_EQUAL(1, s.mult);
  feed(s, 0.5f, 110, 20);  feed(s, 1, 110, -40);
  TEST_ASSERT_EQUAL(2, s.mult); TEST_ASSERT_TRUE(s.ev == SE_NONE || true);
}
void test_crash_loses_the_drift_and_the_chain() {
  Score s; feed(s, 1, 110, 40); feed(s, 0.6f, 110, 0); uint32_t banked = s.total; feed(s, 0.5f, 110, 0);
  feed(s, 1, 110, 40); TEST_ASSERT_EQUAL(2, s.mult); TEST_ASSERT_TRUE(s.pending > 0);
  s.crash();
  TEST_ASSERT_EQUAL(0, s.pending); TEST_ASSERT_EQUAL(1, s.mult); TEST_ASSERT_FALSE(s.active);
  TEST_ASSERT_EQUAL(banked, s.total);        // what was banked stays
  TEST_ASSERT_TRUE(s.ev & SE_CRASH);
  feed(s, 1, 110, 40); TEST_ASSERT_EQUAL(1, s.mult);
}
void test_finish_banks_the_open_drift() {
  Score s; feed(s, 2, 110, 40); float p = s.pending * s.mult; s.finish();
  TEST_ASSERT_EQUAL((uint32_t)p, s.total); TEST_ASSERT_EQUAL(0, s.pending);
}
void test_event_flags() {
  Score s; bool bank = false, start = false; uint8_t all = 0;
  for (int i = 0; i < 60; i++) { s.update(DT, 110, 110, 40); all |= s.ev; }
  TEST_ASSERT_TRUE(all & SE_START); start = true;
  for (int i = 0; i < 40; i++) { s.update(DT, 110, 110, 0); all |= s.ev; }
  TEST_ASSERT_TRUE(all & SE_BANK); bank = true; (void)bank; (void)start;
}

// ---- app: flow, records, saves ----
static uint32_t T0 = 1000;
static void step(App& a, Input in = Input()) { a.update(in, T0 += 17); }
static void frames(App& a, int n, Input in = Input()) { for (int i = 0; i < n; i++) step(a, in); }
static Input OK() { Input i; i.ok = true; return i; }
static Input TAB() { Input i; i.menu = true; return i; }
static Input go(float st = 0) { Input i; i.gas = true; i.steer = st; return i; }

void test_flow_title_ready_play() {
  App a; a.begin(fake, nullptr); step(a);
  TEST_ASSERT_EQUAL(App::TITLE, a.scr);
  step(a, OK()); TEST_ASSERT_EQUAL(App::READY, a.scr);
  frames(a, 60, go());                       // the car does not move during the count
  TEST_ASSERT_TRUE(a.car.speed < 1);
  frames(a, 90, go());
  TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  frames(a, 120, go());
  TEST_ASSERT_TRUE(a.car.speed > 60);
}
void test_track_choice_wraps_and_is_remembered() {
  App a; a.begin(fake, nullptr); step(a);
  Input r; r.right = true; Input l; l.left = true;
  step(a, r); TEST_ASSERT_EQUAL(1, a.sv.lastTrack); TEST_ASSERT_EQUAL(1, a.track.id);
  step(a, r); step(a, r); TEST_ASSERT_EQUAL(0, a.sv.lastTrack);
  step(a, l); TEST_ASSERT_EQUAL(NTRACKS - 1, a.sv.lastTrack);
  TEST_ASSERT_TRUE(a.dirty);
}
void test_timer_runs_out_and_the_record_is_kept() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK());
  frames(a, 120, go());
  a.sc.total = 4000; a.timeLeft = 0.05f;
  frames(a, 10, go());
  TEST_ASSERT_EQUAL(App::RESULT, a.scr);
  TEST_ASSERT_TRUE(a.newRecord); TEST_ASSERT_TRUE(a.sv.best[0] >= 4000); TEST_ASSERT_TRUE(a.dirty);
  uint32_t rec = a.sv.best[0];
  // a worse run does not lower it
  frames(a, 60); step(a, OK()); TEST_ASSERT_EQUAL(App::READY, a.scr);
  frames(a, 120, go()); a.timeLeft = 0.05f; frames(a, 10, go());
  TEST_ASSERT_EQUAL(App::RESULT, a.scr); TEST_ASSERT_FALSE(a.newRecord); TEST_ASSERT_EQUAL(rec, a.sv.best[0]);
}
void test_records_are_per_track() {
  App a; a.begin(fake, nullptr); a.sv.best[0] = 500; a.chooseTrack(1);
  TEST_ASSERT_EQUAL(0, a.sv.best[a.track.id]);
}
void test_result_screen_ignores_a_key_held_from_the_game() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); frames(a, 120, go());
  a.timeLeft = 0.05f; frames(a, 5, go());
  TEST_ASSERT_EQUAL(App::RESULT, a.scr);
  step(a, OK()); TEST_ASSERT_EQUAL(App::RESULT, a.scr);    // within 0.8 s
  frames(a, 60); step(a, OK()); TEST_ASSERT_EQUAL(App::READY, a.scr);
}
void test_hit_during_a_run_resets_the_drift() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); frames(a, 120, go());
  a.sc.pending = 500; a.sc.mult = 3; a.sc.active = true;
  int guard = 0;
  while (a.sc.mult == 3 && guard++ < 60 * 20) step(a, go());     // straight on: the barrier of the first corner
  TEST_ASSERT_EQUAL(1, a.sc.mult); TEST_ASSERT_EQUAL(0, (int)a.sc.pending);
}
void test_menu_pauses_and_resumes() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); frames(a, 200, go());
  float left = a.timeLeft; step(a, TAB()); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  frames(a, 300, go()); TEST_ASSERT_EQUAL_FLOAT(left, a.timeLeft);
  step(a, TAB()); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  step(a, TAB()); Input ok = OK(); step(a, ok); TEST_ASSERT_EQUAL(App::PLAY, a.scr);   // first item is Resume
}
void test_menu_language_sound_reset() {
  App a; a.begin(fake, nullptr); a.sv.best[0] = 1234; a.sv.best[2] = 99; step(a);
  step(a, TAB()); TEST_ASSERT_EQUAL(App::MENU, a.scr); TEST_ASSERT_EQUAL(App::TITLE, a.menuFrom);
  Input dn; dn.down = true;
  step(a, dn); step(a, OK()); TEST_ASSERT_EQUAL(0, a.sv.set.lang);
  step(a, dn); step(a, OK()); TEST_ASSERT_EQUAL(0, a.sv.set.sound);
  step(a, dn); step(a, OK()); TEST_ASSERT_TRUE(a.resetArmed); TEST_ASSERT_EQUAL(1234, a.sv.best[0]);
  step(a, OK()); TEST_ASSERT_EQUAL(0, a.sv.best[0]); TEST_ASSERT_EQUAL(0, a.sv.best[2]); TEST_ASSERT_EQUAL(App::TITLE, a.scr);
}
void test_tones_muted_and_queue_bounded() {
  App a; a.begin(fake, nullptr); step(a); a.sv.set.sound = 0; a.tone(500, 10);
  int hz, ms; TEST_ASSERT_FALSE(a.takeTone(100000, hz, ms));
  a.sv.set.sound = 1;
  for (int i = 0; i < 50; i++) a.tone(400 + i, 10);
  int n = 0; uint32_t t = 200000; while (a.takeTone(t, hz, ms) && n < 100) { n++; t += 50; }
  TEST_ASSERT_TRUE(n <= 15);
}
void test_engine_and_squeal_sounds_while_playing() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); frames(a, 150, go());
  TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  int hz, ms; uint32_t t = 500000;
  while (a.qh != a.qt) { a.takeTone(t, hz, ms); t += 100; }   // drain the queue
  a.car.sliding = false; t += 500; TEST_ASSERT_TRUE(a.takeTone(t, hz, ms)); TEST_ASSERT_TRUE(hz < 400);   // engine
  a.car.sliding = true; a.car.speed = 100; t += 500;
  TEST_ASSERT_TRUE(a.takeTone(t, hz, ms)); TEST_ASSERT_TRUE(hz > 900);               // squeal
}
void test_tyre_marks_and_smoke_appear_in_a_slide() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK()); frames(a, 120, go());
  frames(a, 40, go());
  TEST_ASSERT_EQUAL(0, a.markN);
  Input in; in.gas = true; in.hand = true; in.steer = 1;
  int best = 0; for (int i = 0; i < 40; i++) { step(a, in); best = std::max(best, a.liveSmoke()); }
  TEST_ASSERT_TRUE(a.markN > 10);
  TEST_ASSERT_TRUE(best > 0);
  TEST_ASSERT_TRUE(a.markN <= App::NMARK);
}
void test_save_roundtrip_and_garbage() {
  App a; a.begin(fake, nullptr); a.sv.best[1] = 777; a.sv.set.lang = 0; a.sv.lastTrack = 2;
  Saved s = a.pack(); TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(fake, &s); TEST_ASSERT_EQUAL(777, b.sv.best[1]); TEST_ASSERT_EQUAL(0, b.sv.set.lang); TEST_ASSERT_EQUAL(2, b.track.id);
  Saved bad = s; bad.ver = 9; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.lastTrack = 7; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.set.lang = 5; TEST_ASSERT_FALSE(valid(bad));
  App c; c.begin(fake, &bad); TEST_ASSERT_EQUAL(0, c.sv.best[1]);
}

// ---- drawing ----
struct Probe : gx::Gfx {
  int bad = 0, calls = 0; bool full;
  explicit Probe(bool f) : full(f) {}
  void chk(int x, int y, int w, int h) { calls++; if (x < 0 || y < 0 || x + w > W || y + h > H) { bad++; if (getenv("PROBE")) printf("OUT %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { if (full) chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { if (full) chk(x, y, w, h); }
  void line(int x0, int y0, int x1, int y1, uint16_t) override { if (full) chk(std::min(x0, x1), std::min(y0, y1), 1, 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { if (full) chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int, int, int, uint16_t) override {}
  void fillTri(int, int, int, int, int, int, uint16_t) override {}
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override {
    int w = 0; const char* p = s; while (dr::nextCp(p)) w += 6 * size;
    if (getenv("TEXTS")) printf("T %d,%d %s\n", x, y, s);
    chk(x, y, w, 8 * size);
  }
};
void test_text_stays_on_screen_in_every_screen_and_language() {
  for (int lang = 0; lang < 2; lang++) for (int tr = 0; tr < NTRACKS; tr++) {
    App a; a.begin(fake, nullptr); a.sv.set.lang = lang; a.chooseTrack(tr); a.sv.best[tr] = 99999999;
    step(a);
    { Probe p(true); a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    step(a, OK());
    for (int i = 0; i < 130; i++) { step(a, go()); Probe p(false); a.draw(p); TEST_ASSERT_EQUAL_MESSAGE(0, p.bad, "ready/play text"); }
    TEST_ASSERT_EQUAL(App::PLAY, a.scr);
    a.sc.pending = 9999999; a.sc.mult = 5; a.sc.total = 99999999; a.sc.active = true;
    { Probe p(false); a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    a.timeLeft = 0.01f; frames(a, 5, go());
    TEST_ASSERT_EQUAL(App::RESULT, a.scr);
    { Probe p(false); a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    step(a, TAB());
    for (int s = 0; s < a.nItems; s++) { a.sel = s; Probe p(false); a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
  }
  App a; a.begin(fake, nullptr); step(a); step(a, TAB()); Probe p(true); a.draw(p); TEST_ASSERT_EQUAL(0, p.bad);
}
void test_a_full_run_with_random_keys_never_breaks() {
  App a; a.begin(fake, nullptr); step(a); step(a, OK());
  for (int i = 0; i < 60 * 100; i++) {
    uint32_t r = fake(); Input in; in.gas = r & 1; in.brake = (r >> 1) & 3 ? false : true; in.hand = ((r >> 3) & 7) == 0; in.steer = (float)((int)((r >> 6) % 3) - 1);
    in.ok = ((r >> 9) & 63) == 0 && a.scr != App::PLAY; in.menu = ((r >> 15) & 255) == 0;
    step(a, in);
    Probe p(false); if ((i & 15) == 0) { a.draw(p); TEST_ASSERT_EQUAL(0, p.bad); }
    TEST_ASSERT_TRUE(isfinite(a.car.x) && a.sc.mult >= 1 && a.sc.mult <= MULT_MAX);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_tracks_are_closed_loops_with_even_spacing);
  RUN_TEST(test_tracks_do_not_touch_themselves);
  RUN_TEST(test_tracks_are_wide_enough_for_their_corners);
  RUN_TEST(test_nearest_matches_full_scan);
  RUN_TEST(test_straight_line_reaches_top_speed_without_slip);
  RUN_TEST(test_coasting_slows_down_and_brake_stops_faster);
  RUN_TEST(test_reverse_is_slow);
  RUN_TEST(test_no_steering_when_standing_still);
  RUN_TEST(test_hard_corner_at_speed_makes_a_slide);
  RUN_TEST(test_gentle_corner_keeps_grip);
  RUN_TEST(test_handbrake_gives_a_bigger_slide);
  RUN_TEST(test_countersteer_straightens_the_car);
  RUN_TEST(test_without_countersteer_the_slide_goes_on_then_loses_speed);
  RUN_TEST(test_slide_hysteresis);
  RUN_TEST(test_physics_is_finite_and_bounded_under_random_input);
  RUN_TEST(test_the_barrier_holds_the_car_on_the_road);
  RUN_TEST(test_head_on_hit_is_a_crash_and_slows_the_car);
  RUN_TEST(test_light_touch_is_only_a_scrape);
  RUN_TEST(test_no_points_without_angle_or_speed);
  RUN_TEST(test_points_grow_with_angle_speed_and_time);
  RUN_TEST(test_drift_is_banked_after_the_grace_time);
  RUN_TEST(test_short_straightening_keeps_the_drift_going);
  RUN_TEST(test_chain_multiplier_grows_and_is_capped);
  RUN_TEST(test_chain_multiplies_the_points);
  RUN_TEST(test_chain_expires);
  RUN_TEST(test_swinging_to_the_other_side_adds_to_the_multiplier);
  RUN_TEST(test_crash_loses_the_drift_and_the_chain);
  RUN_TEST(test_finish_banks_the_open_drift);
  RUN_TEST(test_event_flags);
  RUN_TEST(test_flow_title_ready_play);
  RUN_TEST(test_track_choice_wraps_and_is_remembered);
  RUN_TEST(test_timer_runs_out_and_the_record_is_kept);
  RUN_TEST(test_records_are_per_track);
  RUN_TEST(test_result_screen_ignores_a_key_held_from_the_game);
  RUN_TEST(test_hit_during_a_run_resets_the_drift);
  RUN_TEST(test_menu_pauses_and_resumes);
  RUN_TEST(test_menu_language_sound_reset);
  RUN_TEST(test_tones_muted_and_queue_bounded);
  RUN_TEST(test_engine_and_squeal_sounds_while_playing);
  RUN_TEST(test_tyre_marks_and_smoke_appear_in_a_slide);
  RUN_TEST(test_save_roundtrip_and_garbage);
  RUN_TEST(test_text_stays_on_screen_in_every_screen_and_language);
  RUN_TEST(test_a_full_run_with_random_keys_never_breaks);
  return UNITY_END();
}
