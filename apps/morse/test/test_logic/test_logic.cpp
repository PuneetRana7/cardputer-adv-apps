#include <unity.h>
#include "morse_logic.h"

void setUp() {}
void tearDown() {}

void test_table() {
  TEST_ASSERT_EQUAL_STRING("...", mc_pattern('s'));
  TEST_ASSERT_EQUAL_STRING("---", mc_pattern('O'));
  TEST_ASSERT_EQUAL_STRING(".-.-.-", mc_pattern('.'));
  TEST_ASSERT_NULL(mc_pattern('#'));
  TEST_ASSERT_EQUAL('S', mc_decode("..."));
  TEST_ASSERT_EQUAL(0, mc_decode("......."));
  // every entry round-trips, and no pattern is used twice
  for (int i = 0; i < MC_TABLE_N; i++) {
    TEST_ASSERT_EQUAL(MC_TABLE[i].ch, mc_decode(MC_TABLE[i].pat));
    for (int j = i + 1; j < MC_TABLE_N; j++) {
      TEST_ASSERT_NOT_EQUAL(0, strcmp(MC_TABLE[i].pat, MC_TABLE[j].pat));
      TEST_ASSERT_NOT_EQUAL(MC_TABLE[i].ch, MC_TABLE[j].ch);
    }
  }
  TEST_ASSERT_EQUAL(26 + 10, [] { int n = 0; for (int i = 0; i < MC_TABLE_N; i++) if (isalnum((unsigned char)MC_TABLE[i].ch)) n++; return n; }());
}
void test_unit_ms() {
  TEST_ASSERT_EQUAL(60, mc_unit_ms(20));
  TEST_ASSERT_EQUAL(80, mc_unit_ms(15));
  TEST_ASSERT_EQUAL(240, mc_unit_ms(1));      // clamped to 5 wpm
  TEST_ASSERT_EQUAL(30, mc_unit_ms(500));     // clamped to 40 wpm
}
void test_encode_sos() {
  McEvt e[64]; int n = mc_encode("SOS", e, 64);
  TEST_ASSERT_EQUAL(18, n);                   // 3+3+3 symbols, each followed by a gap
  TEST_ASSERT_EQUAL(1, e[0].on); TEST_ASSERT_EQUAL(1, e[0].units);
  TEST_ASSERT_EQUAL(0, e[1].on); TEST_ASSERT_EQUAL(1, e[1].units);
  TEST_ASSERT_EQUAL(3, e[5].units);           // gap after the first letter
  TEST_ASSERT_EQUAL(3, e[6].units);           // dash of "O"
}
void test_paris_is_50_units() {
  McEvt e[64]; int n = mc_encode("PARIS ", e, 64);
  // PARIS plus a word gap is 50 units (the standard), counting the 3 + 4 gap after S
  TEST_ASSERT_EQUAL(50, mc_total_units(e, n));
}
void test_encode_spaces_unknown() {
  McEvt a[64], b[64];
  int na = mc_encode("  a   b  #", a, 64), nb = mc_encode("a b ", b, 64);
  TEST_ASSERT_EQUAL(nb, na);
  TEST_ASSERT_EQUAL_MEMORY(b, a, na * sizeof(McEvt));
  TEST_ASSERT_EQUAL(0, mc_encode("#", a, 64));
  TEST_ASSERT_EQUAL(0, mc_encode("PARIS", a, 4));   // overflow
}

// Simulates a keyer: sends a string as press/silence timings with a given dot length, feeds the decoder.
static void feed(McKey& k, const char* text, int unit, char* out, int cap) {
  McEvt e[200]; int n = mc_encode(text, e, 200);
  int o = 0; int silence = 0; char c;
  for (int i = 0; i < n; i++) {
    int ms = e[i].units * unit;
    if (e[i].on) { silence = 0; mk_press(k, ms); }
    else {
      // silence grows in 5 ms steps; decoder is polled the whole time
      for (int t = 0; t < ms; t += 5) { silence += 5; int r = mk_poll(k, silence, &c); if (r && o < cap - 1) out[o++] = c; }
    }
  }
  for (int t = 0; t < 2000; t += 5) { silence += 5; int r = mk_poll(k, silence, &c); if (r && o < cap - 1) out[o++] = c; }
  while (o > 0 && out[o - 1] == ' ') o--;      // the silence after the last word reads as a trailing gap
  out[o] = 0;
}
void test_key_decoder_exact() {
  McKey k; mk_init(k, 15);
  char out[64]; feed(k, "HELLO WORLD", 80, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("HELLO WORLD", out);
}
void test_key_decoder_other_speeds() {
  const int units[] = {55, 65, 80, 100, 130};   // within about -30%..+60% of the 15 wpm setting
  for (int u : units) {
    McKey k; mk_init(k, 15);                   // device set to 15 wpm (80 ms), operator keys a bit faster or slower
    char out[64]; feed(k, "CQ DE TEST 73", u, out, sizeof out);
    TEST_ASSERT_EQUAL_STRING("CQ DE TEST 73", out);
  }
}
void test_key_decoder_unknown_and_bounce() {
  McKey k; mk_init(k, 15); char c;
  mk_press(k, 3);                              // contact bounce is ignored
  TEST_ASSERT_EQUAL(0, k.n);
  for (int i = 0; i < 6; i++) mk_press(k, 80); // "......" is not a character
  TEST_ASSERT_EQUAL(1, mk_poll(k, 1000, &c)); TEST_ASSERT_EQUAL('?', c);
  for (int i = 0; i < 9; i++) mk_press(k, 80); // overflow stays '?'
  TEST_ASSERT_EQUAL(1, mk_poll(k, 1000, &c)); TEST_ASSERT_EQUAL('?', c);
  TEST_ASSERT_EQUAL(0, mk_poll(k, 100, &c));
}
void test_key_decoder_gap_thresholds() {
  McKey k; mk_init(k, 15); char c;               // unit 80
  mk_press(k, 80);                               // "E"
  TEST_ASSERT_EQUAL(0, mk_poll(k, 80, &c));      // within a letter (1 unit)
  TEST_ASSERT_EQUAL(1, mk_poll(k, 240, &c)); TEST_ASSERT_EQUAL('E', c);
  TEST_ASSERT_EQUAL(0, mk_poll(k, 300, &c));     // not a word gap yet
  TEST_ASSERT_EQUAL(2, mk_poll(k, 560, &c)); TEST_ASSERT_EQUAL(' ', c);
  TEST_ASSERT_EQUAL(0, mk_poll(k, 900, &c));     // the space fires once
}

void test_tag_and_frame() {
  TEST_ASSERT_NOT_EQUAL(mc_tag(1234), mc_tag(1235));
  TEST_ASSERT_EQUAL(mc_tag(1234), mc_tag(11234));   // only 4 digits count
  uint8_t buf[200], seq; char text[120];
  int n = mc_pack(buf, mc_tag(42), 7, "CQ CQ");
  TEST_ASSERT_EQUAL(11, n);
  TEST_ASSERT_TRUE(mc_unpack(buf, n, mc_tag(42), &seq, text, sizeof text));
  TEST_ASSERT_EQUAL_STRING("CQ CQ", text); TEST_ASSERT_EQUAL(7, seq);
  TEST_ASSERT_FALSE(mc_unpack(buf, n, mc_tag(43), &seq, text, sizeof text));       // other pair code
  TEST_ASSERT_FALSE(mc_unpack(buf, n - 1, mc_tag(42), &seq, text, sizeof text));   // truncated
  buf[0] = 'X'; TEST_ASSERT_FALSE(mc_unpack(buf, n, mc_tag(42), &seq, text, sizeof text));
  char big[300]; memset(big, 'A', 299); big[299] = 0;
  n = mc_pack(buf, 1, 0, big);
  TEST_ASSERT_EQUAL(6 + MC_MAX_TEXT, n);                                             // cut to the maximum
}
void test_dedupe() {
  McDedupe d = {0, false};
  TEST_ASSERT_TRUE(mc_fresh(d, 0));      // first frame, even with seq 0
  TEST_ASSERT_FALSE(mc_fresh(d, 0));     // the repeat
  TEST_ASSERT_TRUE(mc_fresh(d, 1));
  TEST_ASSERT_TRUE(mc_fresh(d, 0));
}
void test_tail() {
  char b[6] = "";
  for (const char* p = "abcdefgh"; *p; p++) mc_tail_push(b, sizeof b, *p);
  TEST_ASSERT_EQUAL_STRING("defgh", b);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_table); RUN_TEST(test_unit_ms); RUN_TEST(test_encode_sos); RUN_TEST(test_paris_is_50_units);
  RUN_TEST(test_encode_spaces_unknown); RUN_TEST(test_key_decoder_exact); RUN_TEST(test_key_decoder_other_speeds);
  RUN_TEST(test_key_decoder_unknown_and_bounce); RUN_TEST(test_key_decoder_gap_thresholds);
  RUN_TEST(test_tag_and_frame); RUN_TEST(test_dedupe); RUN_TEST(test_tail);
  return UNITY_END();
}
