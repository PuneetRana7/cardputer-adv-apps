#include <unity.h>
#include <stdio.h>
#include <vector>
#include "dict_wav.h"
using namespace dwav;

static uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }

void test_header_fields() {
  uint8_t h[44]; header(h, 320000, 16000);   // 10 s
  TEST_ASSERT_EQUAL_MEMORY("RIFF", h, 4); TEST_ASSERT_EQUAL_MEMORY("WAVEfmt ", h + 8, 8); TEST_ASSERT_EQUAL_MEMORY("data", h + 36, 4);
  TEST_ASSERT_EQUAL_UINT32(36 + 320000, rd32(h + 4)); TEST_ASSERT_EQUAL_UINT32(16, rd32(h + 16));
  TEST_ASSERT_EQUAL_UINT16(1, rd16(h + 20)); TEST_ASSERT_EQUAL_UINT16(1, rd16(h + 22));
  TEST_ASSERT_EQUAL_UINT32(16000, rd32(h + 24)); TEST_ASSERT_EQUAL_UINT32(32000, rd32(h + 28));
  TEST_ASSERT_EQUAL_UINT16(2, rd16(h + 32)); TEST_ASSERT_EQUAL_UINT16(16, rd16(h + 34)); TEST_ASSERT_EQUAL_UINT32(320000, rd32(h + 40));
  TEST_ASSERT_EQUAL_UINT32(10, seconds(320044, 16000));
  printf("  WAV header: 44 bytes, 16 kHz mono 16-bit, data size and RIFF size consistent\n");
}

void test_write_file_roundtrip() {
  // write a real file (sine), then re-read the header and the samples
  const char* path = "/tmp/dictdsp_test.wav";
  std::vector<int16_t> s(16000);
  for (int i = 0; i < 16000; i++) s[i] = (int16_t)(16000 * sin(2 * M_PI * 440 * i / 16000.0));
  uint8_t h[44]; header(h, s.size() * 2, 16000);
  FILE* f = fopen(path, "wb"); fwrite(h, 1, 44, f); fwrite(s.data(), 2, s.size(), f); fclose(f);
  f = fopen(path, "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t h2[44]; fread(h2, 1, 44, f); std::vector<int16_t> r(16000); fread(r.data(), 2, 16000, f); fclose(f); remove(path);
  TEST_ASSERT_EQUAL_INT(44 + 32000, sz); TEST_ASSERT_EQUAL_UINT32(sz - 44, rd32(h2 + 40)); TEST_ASSERT_EQUAL_UINT32(sz - 8, rd32(h2 + 4));
  TEST_ASSERT_EQUAL_INT16(s[123], r[123]);
  TEST_ASSERT_EQUAL_UINT32(1, seconds(sz, 16000));
}

void test_peak_and_names() {
  int16_t a[4] = {0, -16384, 100, 5}; TEST_ASSERT_EQUAL_INT(50, peakPercent(a, 4));
  char b[32];
  prettyName("20261013_142530.wav", b, sizeof b); TEST_ASSERT_EQUAL_STRING("13.10 14:25:30", b);
  prettyName("rec_0042.wav", b, sizeof b); TEST_ASSERT_EQUAL_STRING("rec_0042", b);
}

int main() { UNITY_BEGIN(); RUN_TEST(test_header_fields); RUN_TEST(test_write_file_roundtrip); RUN_TEST(test_peak_and_names); return UNITY_END(); }
