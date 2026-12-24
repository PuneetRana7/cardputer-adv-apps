#include <unity.h>
#include <stdio.h>
#include "days_logic.h"
using namespace dl;

static int64_t N(int y, int m, int d, int hh = 0, int mi = 0, int ss = 0) { return cv::naive(y, m, d, hh, mi, ss); }
static void diff(Ymd a, Ymd b, int ey, int em, int ed) {
  int y, m, d; ymdDiff(a, b, &y, &m, &d);
  printf("  %04d-%02d-%02d -> %04d-%02d-%02d = %dy %dm %dd (want %dy %dm %dd)\n", a.y, a.m, a.d, b.y, b.m, b.d, y, m, d, ey, em, ed);
  TEST_ASSERT_EQUAL_INT(ey, y); TEST_ASSERT_EQUAL_INT(em, m); TEST_ASSERT_EQUAL_INT(ed, d);
}

void test_leap_day_spans() {
  TEST_ASSERT_EQUAL_INT(365, cv::daysFromCivil(2025, 2, 28) - cv::daysFromCivil(2024, 2, 29));
  TEST_ASSERT_EQUAL_INT(366, cv::daysFromCivil(2025, 3, 1) - cv::daysFromCivil(2024, 2, 29));
  TEST_ASSERT_EQUAL_INT(1461, cv::daysFromCivil(2028, 2, 29) - cv::daysFromCivil(2024, 2, 29));
  TEST_ASSERT_EQUAL_INT(2, cv::daysFromCivil(2024, 3, 1) - cv::daysFromCivil(2024, 2, 28));   // via Feb 29
  TEST_ASSERT_EQUAL_INT(1, cv::daysFromCivil(2100, 3, 1) - cv::daysFromCivil(2100, 2, 28));   // 2100 is not leap
  Counter c = {}; c.y = 2024; c.mo = 2; c.d = 29;
  TEST_ASSERT_EQUAL_INT64(365LL * 86400, elapsed(c, N(2025, 2, 28)));
}

void test_ymd_diff() {
  diff({2024, 2, 29}, {2025, 2, 28}, 0, 11, 30);
  diff({2024, 2, 29}, {2028, 2, 29}, 4, 0, 0);
  diff({2023, 1, 31}, {2023, 3, 1}, 0, 1, 1);
  diff({2024, 1, 31}, {2024, 2, 29}, 0, 0, 29);
  diff({2020, 3, 15}, {2026, 10, 13}, 6, 6, 28);
  diff({2026, 10, 13}, {2026, 10, 13}, 0, 0, 0);
  Ymd r = addMonths({2024, 1, 31}, 1); TEST_ASSERT_EQUAL_INT(29, r.d);
  r = addMonths({2023, 1, 31}, 13); TEST_ASSERT_EQUAL_INT(2024, r.y); TEST_ASSERT_EQUAL_INT(2, r.m); TEST_ASSERT_EQUAL_INT(29, r.d);
}

void test_split_and_since_until() {
  Counter c = {}; c.y = 2026; c.mo = 10; c.d = 1; c.mode = 0;
  Span s = split(elapsed(c, N(2026, 10, 13, 14, 5, 9)));
  TEST_ASSERT_EQUAL_INT(12, s.days); TEST_ASSERT_EQUAL_INT(14, s.h); TEST_ASSERT_EQUAL_INT(5, s.m); TEST_ASSERT_EQUAL_INT(9, s.s);
  Counter u = {}; u.y = 2027; u.mo = 1; u.d = 1; u.mode = 1;
  s = split(elapsed(u, N(2026, 12, 31, 23, 59, 59)));
  TEST_ASSERT_EQUAL_INT(0, s.days); TEST_ASSERT_EQUAL_INT(0, s.h); TEST_ASSERT_EQUAL_INT(0, s.m); TEST_ASSERT_EQUAL_INT(1, s.s);
  TEST_ASSERT_TRUE(elapsed(u, N(2027, 1, 1)) == 0 && elapsed(u, N(2027, 1, 2)) < 0);
}

void test_milestones() {
  TEST_ASSERT_EQUAL_INT(1, nextMilestone(0)); TEST_ASSERT_EQUAL_INT(7, nextMilestone(1)); TEST_ASSERT_EQUAL_INT(100, nextMilestone(90));
  TEST_ASSERT_EQUAL_INT(500, nextMilestone(365)); TEST_ASSERT_EQUAL_INT(1000, nextMilestone(730)); TEST_ASSERT_EQUAL_INT(1095, nextMilestone(1000));
  TEST_ASSERT_EQUAL_INT(1460, nextMilestone(1095));
  TEST_ASSERT_EQUAL_INT(7, milestoneCrossed(6, 7)); TEST_ASSERT_EQUAL_INT(0, milestoneCrossed(7, 13)); TEST_ASSERT_EQUAL_INT(30, milestoneCrossed(29, 30));
  TEST_ASSERT_EQUAL_INT(100, milestoneCrossed(99, 100)); TEST_ASSERT_EQUAL_INT(365, milestoneCrossed(364, 365)); TEST_ASSERT_EQUAL_INT(365, milestoneCrossed(29, 400));
  TEST_ASSERT_EQUAL_INT(0, milestoneCrossed(0, 0));
  // walking day by day never skips or repeats a milestone: 1,7,14,30,60,90,100,180,365,500,730,1000,1095,1460,...
  int cnt = 0, last = 0; for (int d = 1; d <= 3000; d++) { int m = milestoneCrossed(d - 1, d); if (m) { cnt++; TEST_ASSERT_TRUE(m > last); last = m; } }
  printf("  milestones in the first 3000 days: %d (last %d)\n", cnt, last);
  TEST_ASSERT_EQUAL_INT(18, cnt);   // 12 listed + 6 yearly after 1000
}

void test_serialisation() {
  Counter c = {}; cleanName("NO | ALCOHOL\n", c.name); c.icon = 3; c.mode = 1; c.y = 2026; c.mo = 12; c.d = 31; c.hh = 23; c.mi = 59; c.cel = 30; c.best = 101;
  char b[80]; formatCounter(c, b, sizeof b);
  Counter r; TEST_ASSERT_TRUE(parseCounter(b, &r));
  TEST_ASSERT_EQUAL_STRING("NO   ALCOHOL ", r.name); TEST_ASSERT_EQUAL_INT(3, r.icon); TEST_ASSERT_EQUAL_INT(1, r.mode);
  TEST_ASSERT_EQUAL_INT(2026, r.y); TEST_ASSERT_EQUAL_INT(23, r.hh); TEST_ASSERT_EQUAL_UINT32(101, r.best);
  TEST_ASSERT_FALSE(parseCounter("X|1|0|20260230000|0|0", &r));     // short
  TEST_ASSERT_FALSE(parseCounter("X|1|0|202602300000|0|0", &r));    // Feb 30
  TEST_ASSERT_FALSE(parseCounter("|1|0|202601010000|0|0", &r));     // empty name
  TEST_ASSERT_FALSE(parseCounter("X|9|0|202601010000|0|0", &r));    // bad icon
  TEST_ASSERT_TRUE(parseCounter("X|0|0|202402290000|0|0", &r));     // Feb 29 2024 is valid
  TEST_ASSERT_FALSE(parseCounter("X|0|0|202302290000|0|0", &r));    // Feb 29 2023 is not
}

void test_drum_inertia_and_clicks() {
  Drum d; d.setup(1, 31, false, 10); d.kick(20);
  int clicks = 0, steps = 0; for (; steps < 600; steps++) { clicks += d.step(0.01f, 0); if (d.settled()) break; }
  printf("  drum kick 20 rows/s from 10: settled at %d after %.2f s, %d clicks, final pos %.4f\n", d.value(), steps * 0.01f, clicks, d.pos);
  TEST_ASSERT_TRUE(d.settled()); TEST_ASSERT_EQUAL_INT(d.value() - 10, clicks); TEST_ASSERT_TRUE(d.value() >= 15 && d.value() <= 20);
  TEST_ASSERT_TRUE(steps * 0.01f < 4.0f);
  // clamps at the end of a non-wrapping drum
  Drum e; e.setup(1970, 2100, false, 2099); e.kick(30); for (int i = 0; i < 500; i++) e.step(0.01f, 0);
  TEST_ASSERT_EQUAL_INT(2100, e.value());
  // wraps (months): 11 -> kick up past 12 returns to 1
  Drum m; m.setup(1, 12, true, 11); m.kick(6); for (int i = 0; i < 600; i++) m.step(0.01f, 0);
  printf("  month drum 11 + kick 6: value %d\n", m.value()); TEST_ASSERT_TRUE(m.value() >= 1 && m.value() <= 12 && m.settled());
  Drum w; w.setup(1, 12, true, 12); w.pos = 12.6f; TEST_ASSERT_EQUAL_INT(1, w.value()); w.pos = -0.4f; TEST_ASSERT_EQUAL_INT(12, w.value());
}

void test_drum_tilt() {
  TEST_ASSERT_EQUAL_FLOAT(0, tiltVel(0.05f)); TEST_ASSERT_EQUAL_FLOAT(0, tiltVel(-0.12f));
  TEST_ASSERT_TRUE(tiltVel(0.3f) > 0 && tiltVel(-0.3f) < 0); TEST_ASSERT_EQUAL_FLOAT(20.0f, tiltVel(1.0f)); TEST_ASSERT_EQUAL_FLOAT(-20.0f, tiltVel(-1.0f));
  Drum d; d.setup(1, 31, true, 1);
  float travelled = 0; for (int i = 0; i < 100; i++) d.step(0.01f, tiltVel(0.5f));     // 1 s tilted: moves about 15 rows
  TEST_ASSERT_TRUE(d.pos > 8 && d.pos < 17); (void)travelled;
  for (int i = 0; i < 600; i++) d.step(0.01f, 0);                                       // plate levelled: inertia then detent
  TEST_ASSERT_TRUE(d.settled());
}

void test_day_clamp() {
  TEST_ASSERT_EQUAL_INT(29, dayClamp(2024, 2, 31)); TEST_ASSERT_EQUAL_INT(28, dayClamp(2025, 2, 30)); TEST_ASSERT_EQUAL_INT(30, dayClamp(2026, 4, 31)); TEST_ASSERT_EQUAL_INT(15, dayClamp(2026, 4, 15));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_leap_day_spans); RUN_TEST(test_ymd_diff); RUN_TEST(test_split_and_since_until); RUN_TEST(test_milestones);
  RUN_TEST(test_serialisation); RUN_TEST(test_drum_inertia_and_clicks); RUN_TEST(test_drum_tilt); RUN_TEST(test_day_clamp);
  return UNITY_END();
}
