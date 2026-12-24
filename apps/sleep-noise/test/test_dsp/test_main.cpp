#include <unity.h>
#include <stdio.h>
#include <vector>
#include "sleep_dsp.h"
using namespace sdsp;

static unsigned rs = 777;
static float rnd() { rs = rs * 1664525u + 1013904223u; return ((rs >> 8) / (float)(1 << 24)) * 2 - 1; }  // [-1,1)

// synthetic night: base level (dB) + jitter, bursts [start,len,riseDb] in seconds
struct B { float t, len, rise; };
struct Result { int snore, loud, snoreBursts; };

static Result run(float seconds, float base, const std::vector<B>& bursts, float jitter = 1.0f) {
  Detector d; Result r = {0, 0, 0};
  int ticks = (int)(seconds * 10);
  for (int i = 0; i < ticks; i++) {
    float t = i / 10.0f, db = base + jitter * rnd();
    for (auto& b : bursts) if (t >= b.t && t < b.t + b.len) db = base + b.rise + jitter * rnd();
    d.feed(db, (uint32_t)i * 100);
    Event e; while (d.pop(e)) { if (e.type == EV_SNORE) { r.snore++; r.snoreBursts += e.bursts; } else r.loud++; }
  }
  d.flush(ticks * 100);
  Event e; while (d.pop(e)) { if (e.type == EV_SNORE) { r.snore++; r.snoreBursts += e.bursts; } else r.loud++; }
  return r;
}
static std::vector<B> periodic(float t0, float t1, float period, float len, float rise) {
  std::vector<B> v; for (float t = t0; t < t1; t += period) v.push_back({t, len, rise}); return v;
}

void test_level_db() {
  std::vector<int16_t> a(1600), b(1600);
  for (int i = 0; i < 1600; i++) { a[i] = (int16_t)(32767 * sinf(2 * M_PI * 440 * i / 16000.0f)); b[i] = (int16_t)(3277 * sinf(2 * M_PI * 440 * i / 16000.0f)); }
  float la = levelDb(a.data(), 1600), lb = levelDb(b.data(), 1600);
  printf("  full-scale sine %.2f dBFS (want -3.01), 0.1 sine %.2f dBFS (want -23.0)\n", la, lb);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -3.01f, la); TEST_ASSERT_FLOAT_WITHIN(0.1f, -23.0f, lb);
  std::vector<int16_t> z(1600, 0); TEST_ASSERT_EQUAL_FLOAT(-100.0f, levelDb(z.data(), 1600));
}

void test_accum() {
  Accum a; a.add(-40); a.add(-40); TEST_ASSERT_FLOAT_WITHIN(0.01f, -40.0f, a.avg());
  Accum b; b.add(-30); b.add(-50); TEST_ASSERT_FLOAT_WITHIN(0.05f, -33.01f, b.avg()); TEST_ASSERT_EQUAL_FLOAT(-30.0f, b.peak);
}

void test_quiet_room_nothing() {
  Result r = run(600, -55, {}, 1.5f);
  printf("  600 s quiet room: snore=%d loud=%d\n", r.snore, r.loud);
  TEST_ASSERT_EQUAL_INT(0, r.snore); TEST_ASSERT_EQUAL_INT(0, r.loud);
}

void test_steady_fan_nothing() {
  // level steps up by 15 dB at t=60 s and stays: not a burst train, floor adapts
  std::vector<B> v = {{60, 540, 15}};
  Result r = run(600, -55, v, 1.0f);
  printf("  fan switched on (+15 dB, steady): snore=%d loud=%d\n", r.snore, r.loud);
  TEST_ASSERT_EQUAL_INT(0, r.snore); TEST_ASSERT_EQUAL_INT(0, r.loud);
}

void test_snore_one_episode() {
  auto v = periodic(100, 220, 4.0f, 1.2f, 20);   // 0.25 Hz
  Result r = run(400, -55, v);
  printf("  snore 0.25 Hz for 120 s: episodes=%d bursts=%d loud=%d (want 1 / 30 / 0)\n", r.snore, r.snoreBursts, r.loud);
  TEST_ASSERT_EQUAL_INT(1, r.snore); TEST_ASSERT_TRUE(r.snoreBursts >= 28 && r.snoreBursts <= 30); TEST_ASSERT_EQUAL_INT(0, r.loud);
}

void test_rates_0p2_to_2hz() {
  struct { float period; int want; } c[] = {{5.0f, 1}, {2.0f, 1}, {1.0f, 1}, {0.6f, 1}, {10.0f, 0}, {0.4f, 0}};
  for (auto& k : c) {
    auto v = periodic(60, 180, k.period, k.period < 1.0f ? 0.25f : 0.4f, 18);
    Result r = run(300, -55, v);
    printf("  burst period %.1f s (%.2f Hz): snore episodes=%d (want %d) loud=%d\n", k.period, 1 / k.period, r.snore, k.want, r.loud);
    TEST_ASSERT_EQUAL_INT(k.want, r.snore);
  }
}

void test_irregular_not_snore() {
  // random gaps 0.7..4.8 s but wildly irregular (talking / tossing): ratio test rejects most; allow 0 episodes
  std::vector<B> v; float t = 60; float gaps[] = {0.7f, 4.8f, 0.8f, 4.5f, 0.9f, 4.7f, 0.7f, 4.8f, 0.8f, 4.6f, 0.9f};
  for (float g : gaps) { v.push_back({t, 0.4f, 18}); t += g; }
  Result r = run(200, -55, v);
  printf("  irregular bursts: snore episodes=%d (want 0)\n", r.snore);
  TEST_ASSERT_EQUAL_INT(0, r.snore);
}

void test_loud_events() {
  std::vector<B> v = {{50, 0.5f, 40}, {90, 0.3f, 35}, {95, 0.4f, 30}};   // door slam, cough, cough 5 s later (refractory)
  Result r = run(200, -60, v);
  printf("  slams: loud=%d snore=%d (want 2 / 0; 2nd cough inside 10 s refractory)\n", r.loud, r.snore);
  TEST_ASSERT_EQUAL_INT(2, r.loud); TEST_ASSERT_EQUAL_INT(0, r.snore);
}

void test_two_episodes_and_loud_inside_snore() {
  auto v = periodic(60, 160, 3.5f, 1.0f, 22);
  auto w = periodic(400, 480, 3.0f, 1.0f, 22);
  v.insert(v.end(), w.begin(), w.end());
  Result r = run(600, -55, v);
  printf("  two snore episodes separated by 4 min: episodes=%d loud=%d (want 2 / 0)\n", r.snore, r.loud);
  TEST_ASSERT_EQUAL_INT(2, r.snore); TEST_ASSERT_EQUAL_INT(0, r.loud);
}

void test_from_pcm() {
  // end-to-end: PCM noise -> levelDb per 100 ms -> detector. Snore = amplitude-modulated noise every 3.5 s.
  Detector d; int snore = 0, loud = 0; uint32_t t = 0;
  std::vector<int16_t> buf(1600);
  for (int w = 0; w < 3000; w++) {    // 300 s
    float sec = w / 10.0f; bool in = sec > 60 && sec < 200 && fmodf(sec - 60, 3.5f) < 1.1f;
    float amp = in ? 0.08f : 0.004f;
    for (int i = 0; i < 1600; i++) buf[i] = (int16_t)(32767 * amp * rnd());
    d.feed(levelDb(buf.data(), 1600), t); t += 100;
    Event e; while (d.pop(e)) { if (e.type == EV_SNORE) snore++; else loud++; }
  }
  d.flush(t); Event e; while (d.pop(e)) { if (e.type == EV_SNORE) snore++; else loud++; }
  printf("  PCM end-to-end: snore episodes=%d loud=%d (want 1 / 0)\n", snore, loud);
  TEST_ASSERT_EQUAL_INT(1, snore); TEST_ASSERT_EQUAL_INT(0, loud);
}

void test_summary() {
  Summary s; s.row(-40, false, 10); s.row(-22.5f, true, 10); s.event({EV_SNORE, 0, -22, 5}); s.event({EV_LOUD, 0, -20, 1});
  TEST_ASSERT_EQUAL_FLOAT(-22.5f, s.peakDb); TEST_ASSERT_EQUAL_INT(1, s.episodes); TEST_ASSERT_EQUAL_INT(1, s.loud);
  TEST_ASSERT_EQUAL_UINT32(20, s.durationS); TEST_ASSERT_EQUAL_UINT32(10, s.snoreS);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_level_db); RUN_TEST(test_accum); RUN_TEST(test_quiet_room_nothing); RUN_TEST(test_steady_fan_nothing);
  RUN_TEST(test_snore_one_episode); RUN_TEST(test_rates_0p2_to_2hz); RUN_TEST(test_irregular_not_snore);
  RUN_TEST(test_loud_events); RUN_TEST(test_two_episodes_and_loud_inside_snore); RUN_TEST(test_from_pcm); RUN_TEST(test_summary);
  return UNITY_END();
}
