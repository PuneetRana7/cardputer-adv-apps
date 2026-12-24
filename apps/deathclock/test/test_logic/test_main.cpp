#include <unity.h>
#include "../../src/dc_logic.h"

static const int SEQ[] = {3, 9, 14, 20, 27, 35};

static bool typed(const char* keys) {
  DcInput in; dc_input_clear(in);
  for (const char* p = keys; *p; p++) dc_input_push(in, *p);
  return dc_seq_match(in.buf, SEQ, 6);
}

void test_correct_sequence() { TEST_ASSERT_TRUE(typed("3 9 14 20 27 35")); }
void test_trailing_space_ok() { TEST_ASSERT_TRUE(typed("3 9 14 20 27 35 ")); }
void test_extra_spaces_collapsed() { TEST_ASSERT_TRUE(typed("3  9 14  20 27 35")); }
void test_wrong_order() { TEST_ASSERT_FALSE(typed("9 3 14 20 27 35")); }
void test_wrong_number() { TEST_ASSERT_FALSE(typed("3 9 14 20 27 36")); }
void test_too_short() { TEST_ASSERT_FALSE(typed("3 9 14 20 27")); }
void test_too_long() { TEST_ASSERT_FALSE(typed("3 9 14 20 27 35 1")); TEST_ASSERT_FALSE(typed("3 9 14 20 27 350")); }
void test_no_spaces() { TEST_ASSERT_FALSE(typed("3914202735")); }
void test_leading_zero() { TEST_ASSERT_FALSE(typed("03 9 14 20 27 35")); }
void test_empty() { TEST_ASSERT_FALSE(typed("")); }
void test_letters_ignored() { TEST_ASSERT_TRUE(typed("3 9 x14 20 27 3a5")); }
void test_backspace() {
  DcInput in; dc_input_clear(in);
  for (const char* p = "3 9 14 20 27 39"; *p; p++) dc_input_push(in, *p);
  dc_input_back(in); dc_input_push(in, '5');
  TEST_ASSERT_TRUE(dc_seq_match(in.buf, SEQ, 6));
  for (int i = 0; i < 60; i++) dc_input_back(in);
  TEST_ASSERT_EQUAL_INT(0, in.len);
}
void test_input_capacity() {
  DcInput in; dc_input_clear(in);
  for (int i = 0; i < 100; i++) dc_input_push(in, '1');
  TEST_ASSERT_EQUAL_INT(DC_IN_CAP - 1, in.len);
}
void test_phases() {
  TEST_ASSERT_EQUAL_INT(DC_RUN, dc_phase(3600, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_RUN, dc_phase(241, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_WARN, dc_phase(240, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_WARN, dc_phase(61, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_SIREN, dc_phase(60, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_SIREN, dc_phase(1, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_ZERO, dc_phase(0, 240, 60));
  TEST_ASSERT_EQUAL_INT(DC_ZERO, dc_phase(-5, 240, 60));
}
void test_beeps() {
  int n = 0;
  for (int rem = 3600; rem >= -5; rem--) if (dc_beep_due(rem, 240, 60, 20)) n++;
  TEST_ASSERT_EQUAL_INT(9, n);   // 240,220,...,80 (60 is the siren)
  TEST_ASSERT_TRUE(dc_beep_due(240, 240, 60, 20));
  TEST_ASSERT_FALSE(dc_beep_due(239, 240, 60, 20));
  TEST_ASSERT_FALSE(dc_beep_due(60, 240, 60, 20));
  TEST_ASSERT_FALSE(dc_beep_due(240, 240, 60, 0));
}
void test_clock_fmt() {
  char b[16];
  dc_fmt_clock(3600, b, sizeof b); TEST_ASSERT_EQUAL_STRING("60:00", b);
  dc_fmt_clock(6000, b, sizeof b); TEST_ASSERT_EQUAL_STRING("100:00", b);
  dc_fmt_clock(479, b, sizeof b); TEST_ASSERT_EQUAL_STRING("07:59", b);
  dc_fmt_clock(0, b, sizeof b); TEST_ASSERT_EQUAL_STRING("00:00", b);
  dc_fmt_clock(-3, b, sizeof b); TEST_ASSERT_EQUAL_STRING("00:00", b);
}
void test_siren_alternates() { TEST_ASSERT_NOT_EQUAL(dc_siren_hz(0), dc_siren_hz(350)); TEST_ASSERT_EQUAL_INT(dc_siren_hz(0), dc_siren_hz(700)); }
void test_glyph_deterministic() {
  DcStroke a[5], b[5];
  dc_glyph(7, a); dc_glyph(7, b);
  TEST_ASSERT_EQUAL_MEMORY(a, b, sizeof a);
  for (int i = 0; i < 5; i++) { TEST_ASSERT_TRUE(a[i].a < 9 && a[i].b < 9); if (a[i].kind == 0) TEST_ASSERT_NOT_EQUAL(a[i].a, a[i].b); }
}

void setUp() {}
void tearDown() {}
int main() {
  UNITY_BEGIN();
  RUN_TEST(test_correct_sequence); RUN_TEST(test_trailing_space_ok); RUN_TEST(test_extra_spaces_collapsed);
  RUN_TEST(test_wrong_order); RUN_TEST(test_wrong_number); RUN_TEST(test_too_short); RUN_TEST(test_too_long);
  RUN_TEST(test_no_spaces); RUN_TEST(test_leading_zero); RUN_TEST(test_empty); RUN_TEST(test_letters_ignored);
  RUN_TEST(test_backspace); RUN_TEST(test_input_capacity); RUN_TEST(test_phases); RUN_TEST(test_beeps);
  RUN_TEST(test_clock_fmt); RUN_TEST(test_siren_alternates); RUN_TEST(test_glyph_deterministic);
  return UNITY_END();
}
