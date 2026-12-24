#include <unity.h>
#include "pager_logic.h"

void setUp() {}
void tearDown() {}

void test_prio_parse() {
  TEST_ASSERT_EQUAL(PG_LOW, pg_prio_parse("low"));
  TEST_ASSERT_EQUAL(PG_URGENT, pg_prio_parse("URGENT"));
  TEST_ASSERT_EQUAL(PG_HIGH, pg_prio_parse("High"));
  TEST_ASSERT_EQUAL(-1, pg_prio_parse("hi"));
  TEST_ASSERT_EQUAL(-1, pg_prio_parse(""));
  TEST_ASSERT_EQUAL(-1, pg_prio_parse(nullptr));
}

void test_rtttl_basic() {
  PgNote n[PG_MAX_NOTES];
  int c = pg_rtttl_parse("t:d=4,o=5,b=120:4a,8p,8c6.", n, PG_MAX_NOTES);
  TEST_ASSERT_EQUAL(3, c);
  TEST_ASSERT_EQUAL(880, n[0].hz);       // A5
  TEST_ASSERT_EQUAL(500, n[0].ms);       // quarter at 120 bpm
  TEST_ASSERT_EQUAL(0, n[1].hz);
  TEST_ASSERT_EQUAL(250, n[1].ms);
  TEST_ASSERT_EQUAL(1047, n[2].hz);      // C6
  TEST_ASSERT_EQUAL(375, n[2].ms);       // dotted eighth
}
void test_rtttl_sharp_default() {
  PgNote n[8];
  TEST_ASSERT_EQUAL(1, pg_rtttl_parse("t:d=8,o=4,b=100:f#", n, 8));
  TEST_ASSERT_EQUAL(370, n[0].hz);       // F#4
  TEST_ASSERT_EQUAL(300, n[0].ms);
}
void test_rtttl_errors() {
  PgNote n[4];
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse(nullptr, n, 4));
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse("no colons", n, 4));
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse("t:d=4,o=5,b=120:4x", n, 4));
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse("t:d=4,o=5,b=0:4a", n, 4));
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse("t:d=4,o=5,b=120:a,a,a,a,a", n, 4));   // too many notes
  TEST_ASSERT_EQUAL(0, pg_rtttl_parse("t:d=4,o=5,b=120:4a#p", n, 4));
}
void test_builtin_tunes() {
  TEST_ASSERT_TRUE(PG_TUNE_N >= 8 && PG_TUNE_N <= 10);
  for (int i = 0; i < PG_TUNE_N; i++) {
    PgNote n[PG_MAX_NOTES];
    int c = pg_rtttl_parse(PG_TUNES[i].rtttl, n, PG_MAX_NOTES);
    TEST_ASSERT_TRUE_MESSAGE(c > 0, PG_TUNES[i].name);
    long total = 0;
    for (int k = 0; k < c; k++) { total += n[k].ms; TEST_ASSERT_TRUE(n[k].hz == 0 || (n[k].hz >= 100 && n[k].hz <= 8000)); }
    TEST_ASSERT_TRUE_MESSAGE(total > 100 && total < 6000, PG_TUNES[i].name);
    for (int j = i + 1; j < PG_TUNE_N; j++) TEST_ASSERT_NOT_EQUAL(0, strcmp(PG_TUNES[i].name, PG_TUNES[j].name));
  }
  TEST_ASSERT_EQUAL(3, pg_tune_by_name("rise"));
  TEST_ASSERT_EQUAL(-1, pg_tune_by_name("nope"));
}

void test_pick_tune_order() {
  PgSettings s; pg_settings_default(s, 100);
  TEST_ASSERT_EQUAL(s.prioTune[PG_HIGH], pg_pick_tune(s, PG_HIGH, "ci", -1));      // priority default
  TEST_ASSERT_TRUE(pg_sender_set(s, "ci", 4));
  TEST_ASSERT_EQUAL(4, pg_pick_tune(s, PG_HIGH, "ci", -1));                         // sender beats priority
  TEST_ASSERT_EQUAL(4, pg_pick_tune(s, PG_LOW, "ci", -1));
  TEST_ASSERT_EQUAL(s.prioTune[PG_LOW], pg_pick_tune(s, PG_LOW, "other", -1));
  TEST_ASSERT_EQUAL(2, pg_pick_tune(s, PG_HIGH, "ci", 2));                          // message beats sender
  TEST_ASSERT_EQUAL(4, pg_pick_tune(s, PG_HIGH, "ci", 99));                         // invalid msg tune ignored
  TEST_ASSERT_TRUE(pg_sender_set(s, "ci", -1));
  TEST_ASSERT_EQUAL(s.prioTune[PG_HIGH], pg_pick_tune(s, PG_HIGH, "ci", -1));
}
void test_sender_table_full() {
  PgSettings s; pg_settings_default(s, 100);
  char nm[8];
  for (int i = 0; i < PG_MAX_SENDERS; i++) { snprintf(nm, sizeof nm, "s%d", i); TEST_ASSERT_TRUE(pg_sender_set(s, nm, 1)); }
  TEST_ASSERT_FALSE(pg_sender_set(s, "extra", 1));
  TEST_ASSERT_TRUE(pg_sender_set(s, "s3", 5));          // existing entry can still change
  TEST_ASSERT_EQUAL(5, pg_pick_tune(s, PG_LOW, "s3", -1));
}

void test_quiet_wrap() {
  PgSettings s; pg_settings_default(s, 100);
  s.quietOn = 1; s.quietFrom = 22; s.quietTo = 7;
  TEST_ASSERT_TRUE(pg_is_quiet(s, 23 * 60));
  TEST_ASSERT_TRUE(pg_is_quiet(s, 0));
  TEST_ASSERT_TRUE(pg_is_quiet(s, 6 * 60 + 59));
  TEST_ASSERT_FALSE(pg_is_quiet(s, 7 * 60));
  TEST_ASSERT_FALSE(pg_is_quiet(s, 12 * 60));
  TEST_ASSERT_TRUE(pg_is_quiet(s, 22 * 60));
  TEST_ASSERT_FALSE(pg_is_quiet(s, 21 * 60 + 59));
}
void test_quiet_plain_and_off() {
  PgSettings s; pg_settings_default(s, 100);
  s.quietOn = 1; s.quietFrom = 13; s.quietTo = 15;
  TEST_ASSERT_TRUE(pg_is_quiet(s, 14 * 60));
  TEST_ASSERT_FALSE(pg_is_quiet(s, 15 * 60));
  TEST_ASSERT_FALSE(pg_is_quiet(s, -1));                // unknown clock: never quiet
  s.quietOn = 0; TEST_ASSERT_FALSE(pg_is_quiet(s, 14 * 60));
  s.quietOn = 1; s.quietTo = 13; TEST_ASSERT_FALSE(pg_is_quiet(s, 13 * 60));   // from == to: disabled
}
void test_urgent_breaks_quiet() {
  PgSettings s; pg_settings_default(s, 100);
  s.quietOn = 1;
  int night = 23 * 60;
  TEST_ASSERT_FALSE(pg_should_sound(s, PG_LOW, night));
  TEST_ASSERT_FALSE(pg_should_sound(s, PG_NORMAL, night));
  TEST_ASSERT_FALSE(pg_should_sound(s, PG_HIGH, night));
  TEST_ASSERT_TRUE(pg_should_sound(s, PG_URGENT, night));
  TEST_ASSERT_TRUE(pg_should_sound(s, PG_NORMAL, 12 * 60));
  s.volume = 0;
  TEST_ASSERT_FALSE(pg_should_sound(s, PG_URGENT, night));
}
void test_repeat() {
  TEST_ASSERT_TRUE(pg_repeat_due(PG_URGENT, true, 30, 30));
  TEST_ASSERT_FALSE(pg_repeat_due(PG_URGENT, true, 29, 30));
  TEST_ASSERT_FALSE(pg_repeat_due(PG_URGENT, false, 99, 30));
  TEST_ASSERT_FALSE(pg_repeat_due(PG_HIGH, true, 99, 30));
  TEST_ASSERT_FALSE(pg_repeat_due(PG_URGENT, true, 99, 0));
}

void test_sanitize() {
  char o[16];
  pg_sanitize(o, sizeof o, "ok\tline\n");
  TEST_ASSERT_EQUAL_STRING("ok line ", o);
  pg_sanitize(o, sizeof o, "\xD0\x9F\xD1\x80\xD0\xB8 hi");   // Cyrillic: one '?' per run
  TEST_ASSERT_EQUAL_STRING("? hi", o);
  pg_sanitize(o, 6, "abcdefghij");
  TEST_ASSERT_EQUAL_STRING("abcde", o);
}
void test_wrap() {
  int st[8], ln[8];
  const char* t = "build finished with two warnings";
  int n = pg_wrap(t, 12, st, ln, 8);
  TEST_ASSERT_EQUAL(4, n);
  TEST_ASSERT_EQUAL(0, strncmp(t + st[0], "build", 5));
  for (int i = 0; i < n; i++) TEST_ASSERT_TRUE(ln[i] <= 12);
  n = pg_wrap("abcdefghijklmnop", 6, st, ln, 8);              // a word longer than a line is cut
  TEST_ASSERT_EQUAL(3, n);
  TEST_ASSERT_EQUAL(6, ln[0]);
  TEST_ASSERT_EQUAL(1, pg_wrap("hi", 10, st, ln, 8));
  TEST_ASSERT_EQUAL(0, pg_wrap("", 10, st, ln, 8));
  TEST_ASSERT_EQUAL(2, pg_wrap("a b c d e f g h i j k l", 4, st, ln, 2));   // maxLines respected
}

static PgMsg mk(const char* t) { PgMsg m; memset(&m, 0, sizeof m); snprintf(m.title, sizeof m.title, "%s", t); return m; }
void test_log_ring() {
  static PgLog l; pg_log_clear(l);
  char b[8];
  for (int i = 0; i < 25; i++) { snprintf(b, sizeof b, "m%d", i); pg_log_push(l, mk(b)); }
  TEST_ASSERT_EQUAL(PG_LOG_N, l.n);
  TEST_ASSERT_EQUAL_STRING("m24", l.m[0].title);
  TEST_ASSERT_EQUAL_STRING("m5", l.m[PG_LOG_N - 1].title);
  TEST_ASSERT_EQUAL(20, pg_log_unread(l));
  l.m[0].read = 1;
  TEST_ASSERT_EQUAL(19, pg_log_unread(l));
  TEST_ASSERT_EQUAL(PG_LOG_N - 1, pg_log_oldest_unread(l));
  for (int i = 0; i < l.n; i++) l.m[i].read = 1;
  TEST_ASSERT_EQUAL(-1, pg_log_oldest_unread(l));
  TEST_ASSERT_TRUE(sizeof(PgLog) < 3900);       // must fit one NVS blob
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_prio_parse); RUN_TEST(test_rtttl_basic); RUN_TEST(test_rtttl_sharp_default); RUN_TEST(test_rtttl_errors);
  RUN_TEST(test_builtin_tunes); RUN_TEST(test_pick_tune_order); RUN_TEST(test_sender_table_full);
  RUN_TEST(test_quiet_wrap); RUN_TEST(test_quiet_plain_and_off); RUN_TEST(test_urgent_breaks_quiet); RUN_TEST(test_repeat);
  RUN_TEST(test_sanitize); RUN_TEST(test_wrap); RUN_TEST(test_log_ring);
  return UNITY_END();
}
