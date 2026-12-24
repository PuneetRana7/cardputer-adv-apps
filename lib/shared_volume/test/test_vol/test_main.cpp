#include <unity.h>
#include "vol_core.h"

struct Fake : vol::Store {
  int stored = -1; int saves = 0;
  int load(int def) override { return stored < 0 ? def : stored; }
  void save(int l) override { stored = l; saves++; }
};

void setUp() {}
void tearDown() {}

void test_clamp() {
  TEST_ASSERT_EQUAL(0, vol::clampLevel(-5));
  TEST_ASSERT_EQUAL(10, vol::clampLevel(99));
  TEST_ASSERT_EQUAL(7, vol::clampLevel(7));
  vol::State s; uint32_t t = 0;
  for (int i = 0; i < 30; i++) s.change(+1, t++);
  TEST_ASSERT_EQUAL(10, s.level);
  for (int i = 0; i < 30; i++) s.change(-1, t++);
  TEST_ASSERT_EQUAL(0, s.level);
}

void test_click_is_quiet() {
  TEST_ASSERT_TRUE(vol::CLICK_CH_VOL * 4 <= 255);           // at most 25 % of the old full-scale click
  TEST_ASSERT_EQUAL(500, vol::clickFreq(0));
  TEST_ASSERT_EQUAL(1100, vol::clickFreq(10));
  TEST_ASSERT_EQUAL(1100, vol::clickFreq(99));
  TEST_ASSERT_TRUE(vol::clickFreq(10) < 700 + 120 * 10);    // lower than the old 1900 Hz top
}

void test_scale() {
  TEST_ASSERT_EQUAL(0, vol::scale(255, 0));
  TEST_ASSERT_EQUAL(140, vol::scale(140, vol::REFLVL));     // unity level = app's own volume
  TEST_ASSERT_EQUAL(70, vol::scale(140, 4));
  TEST_ASSERT_EQUAL(175, vol::scale(140, 10));             // headroom
  TEST_ASSERT_EQUAL(255, vol::scale(255, 10));             // never above the hardware max
  TEST_ASSERT_EQUAL(255, vol::scale(999, 10));
  TEST_ASSERT_EQUAL(0, vol::scale(-3, 10));
  TEST_ASSERT_EQUAL(vol::scale(100, 10), vol::scale(100, 77));  // out-of-range level is clamped
  int prev = -1;
  for (int l = 0; l <= 10; l++) { int v = vol::scale(120, l); TEST_ASSERT_TRUE(v >= prev); prev = v; }
}

void test_keys() {
  TEST_ASSERT_TRUE(vol::isUpKey('=')); TEST_ASSERT_TRUE(vol::isUpKey('+'));
  TEST_ASSERT_TRUE(vol::isDownKey('-')); TEST_ASSERT_TRUE(vol::isDownKey('_'));
  TEST_ASSERT_FALSE(vol::isUpKey('-')); TEST_ASSERT_FALSE(vol::isDownKey('a'));
}

void test_persist() {
  Fake f; vol::State s;
  s.load(f);
  TEST_ASSERT_EQUAL(vol::DEF_LEVEL, s.level);                 // empty NVS gives the default
  s.change(-3, 1000);
  TEST_ASSERT_EQUAL(5, s.level);
  TEST_ASSERT_FALSE(s.flush(f, 1100));                      // debounced
  TEST_ASSERT_EQUAL(0, f.saves);
  TEST_ASSERT_TRUE(s.flush(f, 1000 + vol::SAVE_MS));
  TEST_ASSERT_EQUAL(5, f.stored);
  TEST_ASSERT_FALSE(s.flush(f, 99999));                     // nothing more to write
  TEST_ASSERT_EQUAL(1, f.saves);
  vol::State s2; s2.load(f);                                // "reflash": new state, same NVS
  TEST_ASSERT_EQUAL(5, s2.level);
  f.stored = 77; s2.load(f);
  TEST_ASSERT_EQUAL(10, s2.level);                          // garbage in NVS is clamped
  f.stored = 0; s2.load(f);
  TEST_ASSERT_EQUAL(0, s2.level);                           // mute is a valid saved level
}

void test_overlay_timer() {
  vol::State s; bool shown = false;
  TEST_ASSERT_FALSE(s.visible(0));
  s.change(+1, 5000);
  TEST_ASSERT_TRUE(s.visible(5000));
  TEST_ASSERT_FALSE(s.takeExpired(5001, shown));
  TEST_ASSERT_TRUE(s.visible(5999));
  TEST_ASSERT_FALSE(s.visible(5000 + vol::SHOW_MS));
  TEST_ASSERT_TRUE(s.takeExpired(6001, shown));             // once
  TEST_ASSERT_FALSE(s.takeExpired(6002, shown));
  s.level = 10; s.dirty = false;
  TEST_ASSERT_FALSE(s.change(+1, 7000));                    // at the edge: no change, bar still shown
  TEST_ASSERT_TRUE(s.visible(7001));
  TEST_ASSERT_FALSE(s.dirty);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_clamp); RUN_TEST(test_scale);
  RUN_TEST(test_click_is_quiet); RUN_TEST(test_keys);
  RUN_TEST(test_persist); RUN_TEST(test_overlay_timer);
  return UNITY_END();
}
