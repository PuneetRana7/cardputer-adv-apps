#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "tz_logic.h"
#include "tz_vectors.h"
using namespace tz;

static Tz cityTz(const char* name) { int i = findCity(name); TEST_ASSERT_TRUE(i >= 0); Tz t = parse(CITIES[i].tz); TEST_ASSERT_TRUE(t.ok); return t; }
static long long U(int y, int m, int d, int hh, int mm, int ss) { return cv::naive(y, m, d, hh, mm, ss); }

void test_table_parses() {
  TEST_ASSERT_TRUE(N_CITIES >= 40);
  for (int i = 0; i < N_CITIES; i++) { Tz t = parse(CITIES[i].tz); if (!t.ok) printf("  bad: %s\n", CITIES[i].name); TEST_ASSERT_TRUE(t.ok); }
  printf("  %d cities in the table, all TZ strings parse\n", N_CITIES);
}

void test_against_python_zoneinfo() {
  int n = sizeof(VECTORS) / sizeof(VECTORS[0]), bad = 0;
  for (int i = 0; i < n; i++) {
    Tz t = cityTz(VECTORS[i].city);
    int o = offsetAt(t, VECTORS[i].utc);
    if (o != VECTORS[i].off) { bad++; printf("  MISMATCH %s utc=%lld got %d want %d\n", VECTORS[i].city, VECTORS[i].utc, o, VECTORS[i].off); }
  }
  printf("  %d vectors (10 zones, every 2024-2027 transition at -1 s / 0 s + random instants): %d mismatches\n", n, bad);
  TEST_ASSERT_EQUAL_INT(0, bad);
}

void test_new_york_dst() {
  Tz t = cityTz("NEW YORK"); bool d;
  TEST_ASSERT_EQUAL_INT(-18000, offsetAt(t, U(2026, 3, 8, 6, 59, 59), &d)); TEST_ASSERT_FALSE(d);
  TEST_ASSERT_EQUAL_INT(-14400, offsetAt(t, U(2026, 3, 8, 7, 0, 0), &d)); TEST_ASSERT_TRUE(d);
  TEST_ASSERT_EQUAL_INT(-14400, offsetAt(t, U(2026, 11, 1, 5, 59, 59)));
  TEST_ASSERT_EQUAL_INT(-18000, offsetAt(t, U(2026, 11, 1, 6, 0, 0)));
}
void test_berlin_dst() {
  Tz t = cityTz("BERLIN");
  TEST_ASSERT_EQUAL_INT(3600, offsetAt(t, U(2026, 3, 29, 0, 59, 59)));
  TEST_ASSERT_EQUAL_INT(7200, offsetAt(t, U(2026, 3, 29, 1, 0, 0)));
  TEST_ASSERT_EQUAL_INT(7200, offsetAt(t, U(2026, 10, 25, 0, 59, 59)));
  TEST_ASSERT_EQUAL_INT(3600, offsetAt(t, U(2026, 10, 25, 1, 0, 0)));
}
void test_sao_paulo_no_dst() {
  // Brazil abolished DST in 2019: a fixed -03:00 all year, no transition anywhere in 2026-2027
  Tz t = cityTz("SAO PAULO"); TEST_ASSERT_FALSE(t.hasDst);
  for (long long u = U(2026, 1, 1, 0, 0, 0); u < U(2028, 1, 1, 0, 0, 0); u += 3600) TEST_ASSERT_EQUAL_INT(-10800, offsetAt(t, u));
}
void test_southern_hemisphere() {
  Tz s = cityTz("SYDNEY"), c = cityTz("SANTIAGO");
  TEST_ASSERT_EQUAL_INT(39600, offsetAt(s, U(2026, 1, 15, 0, 0, 0)));      // January = summer
  TEST_ASSERT_EQUAL_INT(36000, offsetAt(s, U(2026, 7, 15, 0, 0, 0)));
  TEST_ASSERT_EQUAL_INT(39600, offsetAt(s, U(2026, 4, 4, 15, 59, 59)));    // DST ends 2026-04-05 03:00 local
  TEST_ASSERT_EQUAL_INT(36000, offsetAt(s, U(2026, 4, 4, 16, 0, 0)));
  TEST_ASSERT_EQUAL_INT(-10800, offsetAt(c, U(2026, 1, 15, 0, 0, 0)));
  TEST_ASSERT_EQUAL_INT(-14400, offsetAt(c, U(2026, 7, 15, 0, 0, 0)));
}
void test_parse_edge_cases() {
  TEST_ASSERT_EQUAL_INT(20700, parse("<+0545>-5:45").stdOff);
  TEST_ASSERT_EQUAL_INT(-10800, parse("<-03>3").stdOff);
  TEST_ASSERT_EQUAL_INT(19800, parse("IST-5:30").stdOff);
  Tz t = parse("<-04>4<-03>,M9.1.6/24,M4.1.6/24"); TEST_ASSERT_TRUE(t.hasDst); TEST_ASSERT_EQUAL_INT(86400, t.start.secs); TEST_ASSERT_EQUAL_INT(-10800, t.dstOff);
  TEST_ASSERT_FALSE(parse("").ok); TEST_ASSERT_FALSE(parse("EST").ok); TEST_ASSERT_FALSE(parse("EST5EDT").ok);
  TEST_ASSERT_FALSE(parse("EST5EDT,M13.2.0,M11.1.0").ok); TEST_ASSERT_FALSE(parse("EST5EDT,M3.2.0,M11.1.0junk").ok); TEST_ASSERT_FALSE(parse("<abc").ok);
}
void test_local_to_utc() {
  Tz t = cityTz("NEW YORK");
  TEST_ASSERT_EQUAL_INT64(U(2026, 7, 1, 16, 0, 0), localToUtc(t, U(2026, 7, 1, 12, 0, 0)));
  TEST_ASSERT_EQUAL_INT64(U(2026, 1, 1, 17, 0, 0), localToUtc(t, U(2026, 1, 1, 12, 0, 0)));
  TEST_ASSERT_EQUAL_INT64(U(2026, 11, 1, 5, 30, 0), localToUtc(t, U(2026, 11, 1, 1, 30, 0)));  // ambiguous hour: first (DST) occurrence
}
void test_find_and_diff() {
  TEST_ASSERT_EQUAL_STRING("BERLIN", CITIES[findCity("ber")].name); TEST_ASSERT_EQUAL_INT(-1, findCity("zzz")); TEST_ASSERT_EQUAL_INT(-1, findCity(""));
  char b[12];
  fmtDiff(-3 * 3600, b, 12); TEST_ASSERT_EQUAL_STRING("-3H", b); fmtDiff(5 * 3600 + 1800, b, 12); TEST_ASSERT_EQUAL_STRING("+5H30", b); fmtDiff(0, b, 12); TEST_ASSERT_EQUAL_STRING("0H", b);
  TEST_ASSERT_TRUE(isDay(6) && isDay(17) && !isDay(18) && !isDay(5));
}
void test_calendar_roundtrip() {
  int bad = 0; int32_t n = 0;
  for (int32_t d = cv::daysFromCivil(1970, 1, 1); d <= cv::daysFromCivil(2100, 12, 31); d++, n++) {
    int y, m, dd; cv::civilFromDays(d, &y, &m, &dd);
    if (cv::daysFromCivil(y, m, dd) != d || dd < 1 || dd > cv::daysInMonth(y, m)) bad++;
    if (cv::weekday(d) != (cv::weekday(d - 1) + 1) % 7) bad++;
  }
  printf("  calendar 1970..2100: %d days round-tripped, %d errors\n", (int)n, bad);
  TEST_ASSERT_EQUAL_INT(0, bad);
  TEST_ASSERT_EQUAL_INT(4, cv::weekday(0));                          // Thursday
  TEST_ASSERT_EQUAL_INT(0, cv::weekday(cv::daysFromCivil(2026, 3, 8)));  // Sunday
  TEST_ASSERT_TRUE(cv::isLeap(2024) && cv::isLeap(2000) && !cv::isLeap(1900) && !cv::isLeap(2100));
  TEST_ASSERT_EQUAL_INT(29, cv::daysInMonth(2024, 2)); TEST_ASSERT_EQUAL_INT(28, cv::daysInMonth(2100, 2));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_table_parses); RUN_TEST(test_against_python_zoneinfo); RUN_TEST(test_new_york_dst); RUN_TEST(test_berlin_dst);
  RUN_TEST(test_sao_paulo_no_dst); RUN_TEST(test_southern_hemisphere); RUN_TEST(test_parse_edge_cases); RUN_TEST(test_local_to_utc);
  RUN_TEST(test_find_and_diff); RUN_TEST(test_calendar_roundtrip);
  return UNITY_END();
}
