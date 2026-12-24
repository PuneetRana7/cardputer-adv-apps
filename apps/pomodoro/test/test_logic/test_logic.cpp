#include <unity.h>
#include "pomo_logic.h"

void setUp() {}
void tearDown() {}

static PmCfg C() { PmCfg c; pm_cfg_default(c, 25, 5, 15, 4, 90); return c; }
// run until the next event, advancing in 1 s steps; returns the event and the elapsed seconds in *secs
static PmEvent run_to_event(PmTimer& t, const PmCfg& c, int* secs) {
  for (int i = 0; i < 100000; i++) { PmEvent e = pm_tick(t, c, 1000); if (e) { *secs = i + 1; return e; } }
  return PM_NONE;
}

void test_start_and_pause() {
  PmCfg c = C(); PmTimer t; pm_reset(t, c);
  TEST_ASSERT_FALSE(t.running);
  TEST_ASSERT_EQUAL(PM_NONE, pm_tick(t, c, 5000));        // idle: time does not move
  TEST_ASSERT_EQUAL(25 * 60000, t.remMs);
  pm_toggle(t); pm_tick(t, c, 60000);
  TEST_ASSERT_EQUAL(24 * 60000, t.remMs);
  pm_toggle(t); pm_tick(t, c, 60000);                      // paused
  TEST_ASSERT_EQUAL(24 * 60000, t.remMs);
}
void test_full_cycle_25_5_long15() {
  PmCfg c = C(); PmTimer t; pm_reset(t, c); pm_toggle(t); int s;
  for (int i = 1; i <= 4; i++) {
    TEST_ASSERT_EQUAL(PM_WORK, t.phase);
    TEST_ASSERT_EQUAL(PM_WORK_DONE, run_to_event(t, c, &s)); TEST_ASSERT_EQUAL(25 * 60, s);
    if (i < 4) { TEST_ASSERT_EQUAL(PM_SHORT, t.phase); TEST_ASSERT_EQUAL(5 * 60000, t.remMs); }
    else { TEST_ASSERT_EQUAL(PM_LONG, t.phase); TEST_ASSERT_EQUAL(15 * 60000, t.remMs); TEST_ASSERT_EQUAL(0, t.sessions); }
    TEST_ASSERT_TRUE(t.running);                            // auto-next
    TEST_ASSERT_EQUAL(PM_BREAK_DONE, run_to_event(t, c, &s)); TEST_ASSERT_EQUAL(i < 4 ? 5 * 60 : 15 * 60, s);
  }
  TEST_ASSERT_EQUAL(PM_WORK, t.phase);
}
void test_manual_next() {
  PmCfg c = C(); c.autoNext = 0; PmTimer t; pm_reset(t, c); pm_toggle(t); int s;
  TEST_ASSERT_EQUAL(PM_WORK_DONE, run_to_event(t, c, &s));
  TEST_ASSERT_FALSE(t.running);                             // waits for the button
  TEST_ASSERT_EQUAL(PM_SHORT, t.phase);
}
void test_custom_durations_and_every() {
  PmCfg c; pm_cfg_default(c, 50, 10, 30, 2, 90); PmTimer t; pm_reset(t, c); pm_toggle(t); int s;
  TEST_ASSERT_EQUAL(PM_WORK_DONE, run_to_event(t, c, &s)); TEST_ASSERT_EQUAL(PM_SHORT, t.phase);
  run_to_event(t, c, &s);
  TEST_ASSERT_EQUAL(PM_WORK_DONE, run_to_event(t, c, &s)); TEST_ASSERT_EQUAL(PM_LONG, t.phase);
  TEST_ASSERT_EQUAL(30 * 60000, t.remMs);
}
void test_leftover_dropped_and_big_step() {
  PmCfg c = C(); PmTimer t; pm_reset(t, c); pm_toggle(t);
  TEST_ASSERT_EQUAL(PM_WORK_DONE, pm_tick(t, c, 99 * 60000UL));   // a stalled loop must not skip phases
  TEST_ASSERT_EQUAL(PM_SHORT, t.phase); TEST_ASSERT_EQUAL(5 * 60000, t.remMs);
}
void test_skip_and_reset() {
  PmCfg c = C(); PmTimer t; pm_reset(t, c); pm_toggle(t); pm_tick(t, c, 600000);
  pm_skip(t, c); TEST_ASSERT_EQUAL(PM_SHORT, t.phase); TEST_ASSERT_EQUAL(0, t.sessions);
  pm_skip(t, c); TEST_ASSERT_EQUAL(PM_WORK, t.phase);
  pm_reset(t, c); TEST_ASSERT_FALSE(t.running); TEST_ASSERT_EQUAL(25 * 60000, t.remMs);
}
void test_apply_cfg() {
  PmCfg c = C(); PmTimer t; pm_reset(t, c);
  c.work = 30; pm_apply_cfg(t, c); TEST_ASSERT_EQUAL(30 * 60000, t.remMs);       // idle takes the new length
  pm_toggle(t); pm_tick(t, c, 60000); c.work = 40; pm_apply_cfg(t, c);
  TEST_ASSERT_EQUAL(29 * 60000, t.remMs);                                            // running one is left alone
  t.running = false; t.sessions = 3; c.every = 3; pm_apply_cfg(t, c); TEST_ASSERT_EQUAL(0, t.sessions);
}
void test_cfg_fix_and_fmt() {
  PmCfg c; pm_cfg_default(c, 0, 200, 0, 1, 90); pm_cfg_fix(c);
  TEST_ASSERT_EQUAL(1, c.work); TEST_ASSERT_EQUAL(60, c.shortB); TEST_ASSERT_EQUAL(1, c.longB); TEST_ASSERT_EQUAL(2, c.every);
  char b[8];
  pm_fmt(25 * 60000, b, sizeof b); TEST_ASSERT_EQUAL_STRING("25:00", b);
  pm_fmt(1, b, sizeof b); TEST_ASSERT_EQUAL_STRING("00:01", b);
  pm_fmt(61000, b, sizeof b); TEST_ASSERT_EQUAL_STRING("01:01", b);
  pm_fmt(-5, b, sizeof b); TEST_ASSERT_EQUAL_STRING("00:00", b);
}

void test_stand_still_vs_motion() {
  PmStand s; pm_stand_reset(s);
  for (int i = 0; i < 600; i++) pm_stand_feed(s, 1000 + (i % 3) * 5);     // resting on a desk, 40 s
  TEST_ASSERT_FALSE(s.stood);
  for (int i = 0; i < 100; i++) pm_stand_feed(s, i % 2 ? 1500 : 700);     // picked up and carried
  TEST_ASSERT_TRUE(s.stood);
}
void test_stand_ignores_small_and_scattered() {
  PmStand s; pm_stand_reset(s);
  for (int i = 0; i < 3000; i++) pm_stand_feed(s, 1000 + (i % 2 ? 60 : -60));   // typing vibration
  TEST_ASSERT_FALSE(s.stood);
  for (int k = 0; k < 40; k++) {                                                 // an occasional bump, far apart
    pm_stand_feed(s, 1400);
    for (int i = 0; i < 400; i++) pm_stand_feed(s, 1000);
  }
  TEST_ASSERT_FALSE(s.stood);
}
void test_stand_slow_tilt() {
  PmStand s; pm_stand_reset(s);
  for (int i = 0; i < 2000; i++) pm_stand_feed(s, 1000 + i / 40);               // slow drift of 50 mg: not a walk
  TEST_ASSERT_FALSE(s.stood);
}

void test_dates() {
  TEST_ASSERT_EQUAL(0, pm_days_from_civil(1970, 1, 1));
  TEST_ASSERT_EQUAL(20739, pm_days_from_civil(2026, 10, 13));
  int y, m, d;
  int32_t z = pm_days_from_civil(2026, 10, 13);
  pm_civil_from_days(z, &y, &m, &d); TEST_ASSERT_EQUAL(2026, y); TEST_ASSERT_EQUAL(10, m); TEST_ASSERT_EQUAL(13, d);
  TEST_ASSERT_EQUAL(2, pm_weekday(z));                                               // a Tuesday
}
void test_dates_roundtrip_and_valid() {
  for (int32_t z = 18000; z < 30000; z += 37) { int y, m, d; pm_civil_from_days(z, &y, &m, &d); TEST_ASSERT_EQUAL(z, pm_days_from_civil(y, m, d)); }
  TEST_ASSERT_TRUE(pm_date_ok(2028, 2, 29)); TEST_ASSERT_FALSE(pm_date_ok(2027, 2, 29));
  TEST_ASSERT_FALSE(pm_date_ok(2026, 13, 1)); TEST_ASSERT_FALSE(pm_date_ok(2026, 4, 31)); TEST_ASSERT_FALSE(pm_date_ok(1999, 1, 1));
  TEST_ASSERT_EQUAL(4, pm_weekday(0));    // 1970-01-01: Thursday
}

void test_stats_day_week_streak() {
  static PsStats s; ps_clear(s);
  int32_t today = pm_days_from_civil(2026, 10, 13);
  ps_record(s, today, "write", 25); ps_record(s, today, "write", 25); ps_record(s, today, "review", 25);
  ps_record(s, today - 1, "write", 25); ps_record(s, today - 2, "mail", 25);
  ps_record(s, today - 4, "write", 25);                      // gap on today-3
  ps_record(s, today - 6, "write", 25); ps_record(s, today - 7, "write", 25);   // outside the 7-day window
  TEST_ASSERT_EQUAL(3, ps_count_on(s, today)); TEST_ASSERT_EQUAL(75, ps_minutes_on(s, today));
  TEST_ASSERT_EQUAL(7, ps_week(s, today));
  TEST_ASSERT_EQUAL(3, ps_streak(s, today));
  ps_clear(s); ps_record(s, today - 1, "x", 25); ps_record(s, today - 2, "x", 25);
  TEST_ASSERT_EQUAL(2, ps_streak(s, today));                 // today not started yet: streak is alive
  TEST_ASSERT_EQUAL(0, ps_streak(s, today + 1));             // a whole day missed: broken
  ps_clear(s); TEST_ASSERT_EQUAL(0, ps_streak(s, today));
}
void test_stats_tasks_and_top() {
  static PsStats s; ps_clear(s);
  ps_record(s, 20000, "  Write docs ", 25); ps_record(s, 20000, "Write docs", 25); ps_record(s, 20001, "Write docs", 25);
  ps_record(s, 20001, "Email", 25); ps_record(s, 20001, "Email", 50); ps_record(s, 20001, "Tidy", 5);
  TEST_ASSERT_EQUAL(3, s.nTasks);
  TEST_ASSERT_EQUAL_STRING("Write docs", s.tasks[ps_top_task(s, 0)].name);
  TEST_ASSERT_EQUAL_STRING("Email", s.tasks[ps_top_task(s, 1)].name);
  TEST_ASSERT_EQUAL_STRING("Tidy", s.tasks[ps_top_task(s, 2)].name);
  TEST_ASSERT_EQUAL(-1, ps_top_task(s, 3));
  ps_record(s, 20001, "", 25); TEST_ASSERT_EQUAL_STRING("-", s.tasks[s.nTasks - 1].name);   // untitled
}
void test_stats_limits() {
  static PsStats s; ps_clear(s);
  for (int i = 0; i < 70; i++) ps_record(s, 20000 + i, "t", 25);
  TEST_ASSERT_EQUAL(PS_DAYS, s.nDays);
  TEST_ASSERT_EQUAL(20010, s.days[0].day);                   // the 10 oldest days were dropped
  TEST_ASSERT_EQUAL(20069, s.days[PS_DAYS - 1].day);
  char nm[8];
  for (int i = 0; i < PS_TASKS + 3; i++) {
    snprintf(nm, sizeof nm, "k%d", i);
    bool ok = ps_record(s, 20069, nm, 25);
    int taskSlotsLeft = PS_TASKS - 2 - i;    // task "t" already holds one slot
    TEST_ASSERT_EQUAL(taskSlotsLeft >= 0, ok);
  }
  TEST_ASSERT_EQUAL(PS_TASKS, s.nTasks);
  TEST_ASSERT_TRUE(sizeof(PsStats) < 3900);                  // one NVS blob
}
void test_stats_out_of_order_day() {
  static PsStats s; ps_clear(s);
  ps_record(s, 100, "a", 1); ps_record(s, 102, "a", 1); ps_record(s, 101, "a", 1); ps_record(s, 101, "a", 1);
  TEST_ASSERT_EQUAL(3, s.nDays); TEST_ASSERT_EQUAL(100, s.days[0].day); TEST_ASSERT_EQUAL(101, s.days[1].day); TEST_ASSERT_EQUAL(2, s.days[1].count);
}

void test_csv() {
  static PsStats s; ps_clear(s); char b[2048];
  int32_t d = pm_days_from_civil(2026, 10, 13);
  ps_record(s, d, "Fix \"bug\", now", 25); ps_record(s, d, "Fix \"bug\", now", 25); ps_stand_done(s, d);
  int n = ps_csv_days(s, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("date,sessions,minutes,stand_breaks\n2026-10-13,2,50,1\n", b); TEST_ASSERT_EQUAL((int)strlen(b), n);
  ps_csv_tasks(s, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("task,sessions,minutes\nFix  bug   now,2,50\n", b);       // commas and quotes became spaces
  ps_csv_event(b, sizeof b, d, 9 * 60 + 5, "work", 25); TEST_ASSERT_EQUAL_STRING("2026-10-13,09:05,work,25\n", b);
  ps_csv_event(b, sizeof b, d, -1, "work", 25); TEST_ASSERT_EQUAL_STRING("2026-10-13,,work,25\n", b);
  ps_csv_days(s, b, 20); TEST_ASSERT_TRUE(strlen(b) < 20);                              // never overruns
}
void test_json() {
  char b[200];
  pm_json_done(b, sizeof b, "write \"docs\"\n", 25, 3);
  TEST_ASSERT_EQUAL_STRING("{\"event\":\"pomodoro_done\",\"task\":\"write \\\"docs\\\"\\u000a\",\"min\":25,\"today\":3}", b);
  pm_json_done(b, sizeof b, "plain", 25, 1);
  TEST_ASSERT_EQUAL_STRING("{\"event\":\"pomodoro_done\",\"task\":\"plain\",\"min\":25,\"today\":1}", b);
  static PsStats s; ps_clear(s); ps_record(s, 500, "x", 25);
  pm_json_stats(b, sizeof b, s, 500, 25);
  TEST_ASSERT_EQUAL_STRING("{\"event\":\"stats\",\"today\":1,\"min_today\":25,\"week\":1,\"streak\":1}", b);
  char e[8]; pm_json_escape(e, sizeof e, "aaaaaaaaaaaaaaaa"); TEST_ASSERT_TRUE(strlen(e) < 8);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_start_and_pause); RUN_TEST(test_full_cycle_25_5_long15); RUN_TEST(test_manual_next);
  RUN_TEST(test_custom_durations_and_every); RUN_TEST(test_leftover_dropped_and_big_step); RUN_TEST(test_skip_and_reset);
  RUN_TEST(test_apply_cfg); RUN_TEST(test_cfg_fix_and_fmt);
  RUN_TEST(test_stand_still_vs_motion); RUN_TEST(test_stand_ignores_small_and_scattered); RUN_TEST(test_stand_slow_tilt);
  RUN_TEST(test_dates); RUN_TEST(test_dates_roundtrip_and_valid);
  RUN_TEST(test_stats_day_week_streak); RUN_TEST(test_stats_tasks_and_top); RUN_TEST(test_stats_limits);
  RUN_TEST(test_stats_out_of_order_day); RUN_TEST(test_csv); RUN_TEST(test_json);
  return UNITY_END();
}
