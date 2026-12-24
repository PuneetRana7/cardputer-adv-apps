#include <unity.h>
#include <string.h>
#include "dino_logic.h"
using namespace dino;

void setUp() {}
void tearDown() {}

void test_jump_arc_returns_to_ground() {
  Game g; g.reset(1);
  g.nextGap = 1e9f;
  Input j; j.jump = true;
  g.step(0.016f, j);
  TEST_ASSERT_FALSE(g.onGround());
  float peak = 0;
  for (int i = 0; i < 200; i++) { g.step(0.016f, Input()); if (g.dy > peak) peak = g.dy; }
  TEST_ASSERT_TRUE(g.onGround());
  TEST_ASSERT_TRUE(peak > 50 && peak < 100);
}

void test_no_double_jump() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  Input j; j.jump = true;
  g.step(0.016f, j);
  for (int i = 0; i < 5; i++) g.step(0.016f, Input());
  float v = g.vy;
  g.step(0.016f, j);
  TEST_ASSERT_TRUE(g.vy < v);  // gravity only, no new impulse
}

void test_duck_only_on_ground() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  Input d; d.duck = true;
  g.step(0.016f, d);
  TEST_ASSERT_TRUE(g.ducking);
  Input j; j.jump = true;
  g.step(0.016f, j);
  g.step(0.016f, Input());
  TEST_ASSERT_FALSE(g.ducking);
}

void test_jump_works_while_duck_held() {
  // board held tilted => duck input is held all the time; jump must still fire
  Game g; g.reset(1);
  Input in; in.duck = true;
  for (int i = 0; i < 10; i++) g.step(0.016f, in);
  TEST_ASSERT_TRUE(g.ducking);
  in.jump = true;
  g.step(0.016f, in);
  TEST_ASSERT_FALSE(g.onGround());
  TEST_ASSERT_FALSE(g.ducking);
}

void test_cactus_collision_kills() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  g.obs[0] = Obstacle{true, CACTUS_S, (float)DINO_X + 6, 10, 20, GROUND - 20};
  g.step(0.016f, Input());
  TEST_ASSERT_FALSE(g.alive);
}

void test_jump_clears_cactus() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  g.obs[0] = Obstacle{true, CACTUS_S, 100, 10, 20, GROUND - 20};
  Input j; j.jump = true;
  // jump when the cactus is ~ 40px away
  bool jumped = false;
  for (int i = 0; i < 400 && g.alive; i++) {
    bool near = g.obs[0].active && g.obs[0].x < DINO_X + 60;
    Input in; if (near && !jumped) { in.jump = true; jumped = true; }
    g.step(0.016f, in);
  }
  TEST_ASSERT_TRUE(g.alive);
}

void test_duck_passes_high_bird() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  g.obs[0] = Obstacle{true, BIRD_HIGH, 120, 22, 14, GROUND - 30};
  Input d; d.duck = true;
  for (int i = 0; i < 100 && g.alive; i++) g.step(0.016f, d);
  TEST_ASSERT_TRUE(g.alive);
  // standing dino dies to the same bird
  Game h; h.reset(1); h.nextGap = 1e9f;
  h.obs[0] = Obstacle{true, BIRD_HIGH, 120, 22, 14, GROUND - 30};
  for (int i = 0; i < 100 && h.alive; i++) h.step(0.016f, Input());
  TEST_ASSERT_FALSE(h.alive);
}

void test_speed_grows_and_caps() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  float s0 = g.speed;
  for (int i = 0; i < 100; i++) g.step(0.05f, Input());
  TEST_ASSERT_TRUE(g.speed > s0);
  for (int i = 0; i < 20000; i++) g.step(0.05f, Input());
  TEST_ASSERT_TRUE(g.speed <= MAX_SPEED + 0.01f);
}

void test_spawns_deterministic_and_no_birds_early() {
  Game a, b; a.reset(42); b.reset(42);
  for (int i = 0; i < 300; i++) { a.nextGap = a.nextGap; a.step(0.016f, Input()); b.step(0.016f, Input()); }
  TEST_ASSERT_EQUAL_UINT32(a.score, b.score);
  TEST_ASSERT_EQUAL(a.alive, b.alive);
  Game g; g.reset(7);
  for (int i = 0; i < 40; i++) { g.spawn(); for (auto& o : g.obs) { TEST_ASSERT_TRUE(o.type == CACTUS_S || o.type == CACTUS_L); o.active = false; } }
}

void test_score_and_dead_stops() {
  Game g; g.reset(1); g.nextGap = 1e9f;
  for (int i = 0; i < 100; i++) g.step(0.05f, Input());
  TEST_ASSERT_TRUE(g.score > 0);
  g.alive = false;
  uint32_t s = g.score;
  g.step(0.05f, Input());
  TEST_ASSERT_EQUAL_UINT32(s, g.score);
}

void test_json() {
  char b[64]; scoreJson(b, sizeof b, 123);
  TEST_ASSERT_EQUAL_STRING("{\"app\":\"dino\",\"score\":123}", b);
}

void test_tilt_hysteresis() {
  TEST_ASSERT_FALSE(tiltDuck(false, 0.3f));
  TEST_ASSERT_TRUE(tiltDuck(false, 0.5f));
  TEST_ASSERT_TRUE(tiltDuck(true, 0.3f));
  TEST_ASSERT_FALSE(tiltDuck(true, 0.1f));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_jump_arc_returns_to_ground);
  RUN_TEST(test_no_double_jump);
  RUN_TEST(test_duck_only_on_ground);
  RUN_TEST(test_jump_works_while_duck_held);
  RUN_TEST(test_cactus_collision_kills);
  RUN_TEST(test_jump_clears_cactus);
  RUN_TEST(test_duck_passes_high_bird);
  RUN_TEST(test_speed_grows_and_caps);
  RUN_TEST(test_spawns_deterministic_and_no_birds_early);
  RUN_TEST(test_score_and_dead_stops);
  RUN_TEST(test_json);
  RUN_TEST(test_tilt_hysteresis);
  return UNITY_END();
}
