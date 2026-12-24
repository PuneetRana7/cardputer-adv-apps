#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>
#include "carve.h"
#include "render.h"
#include "track.h"
using namespace carve;

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ the beat grid
void test_chart_sane() {
  TEST_ASSERT_EQUAL(140, NMARKS);
  for (int i = 0; i < NMARKS; i++) {
    TEST_ASSERT_TRUE(MARKS[i].lane <= 4);
    if (i) TEST_ASSERT_TRUE(MARKS[i].half > MARKS[i - 1].half);
    TEST_ASSERT_TRUE(markUs(i) > 5000000 && markUs(i) < TRACK_US - 1000000);   // none in the first 5 s, none in the last second
  }
}
void test_marks_on_beats_no_drift() {
  // every mark is on a beat or a half beat of the grid, and its time is exactly GRID + n * period: no accumulated error
  for (int i = 0; i < NMARKS; i++) {
    int64_t rel = markUs(i) - GRID_OFFSET_US;
    TEST_ASSERT_EQUAL_INT64(0, rel % HALF_US);
    bool halfBeat = MARKS[i].half & 1;
    TEST_ASSERT_EQUAL((MARKS[i].flags & 4) != 0, halfBeat);
    if (!halfBeat) TEST_ASSERT_EQUAL_INT64(0, rel % BEAT_US);
  }
  int a = 0, b = NMARKS - 1;
  TEST_ASSERT_EQUAL_INT64((int64_t)(MARKS[b].half - MARKS[a].half) * HALF_US, markUs(b) - markUs(a));
  // the last mark vs a perfectly periodic 80.0085 BPM clock: zero error (integer math)
  double bpm = 60e6 / (double)BEAT_US;
  TEST_ASSERT_FLOAT_WITHIN(0.001, 80.0085, bpm);
  double ideal = GRID_OFFSET_US + (double)MARKS[b].half * 0.5 * 60e6 / 80.0085;
  TEST_ASSERT_TRUE(fabs(ideal - (double)markUs(b)) < 1500.0);   // < 1.5 ms over 2 minutes (the period is rounded to a microsecond)
  // bars: the first mark of a bar (flag 2) lies on beat 1 + 4k
  for (int i = 0; i < NMARKS; i++) if (MARKS[i].flags & 2) TEST_ASSERT_EQUAL(2, (MARKS[i].half / 2) % 4 == 1 ? 2 : 0);
}

// ------------------------------------------------------------------ the track and its beat
static std::vector<int16_t> decodeAll() {
  std::vector<int16_t> v(TRACK_SAMPLES);
  TrackReader r; r.begin(TRACK, TRACK_SAMPLES);
  for (uint32_t i = 0; i < TRACK_SAMPLES; i += 4096) r.read(&v[i], (int)((TRACK_SAMPLES - i) < 4096 ? TRACK_SAMPLES - i : 4096));
  return v;
}
void test_track_data_and_decoder() {
  TEST_ASSERT_EQUAL_UINT32(TRACK_SAMPLES, TRACK_BYTES * 2);
  TEST_ASSERT_EQUAL_INT64(TRACK_US, (int64_t)TRACK_SAMPLES * 1000000 / TRACK_RATE);
  uint32_t h = 2166136261u; for (uint32_t i = 0; i < TRACK_BYTES; i++) { h ^= TRACK[i]; h *= 16777619u; }
  TEST_ASSERT_EQUAL_UINT32(TRACK_FNV, h);
  auto v = decodeAll();   // the decoder gives exactly what the encoder's mirror computed
  uint32_t p = 2166136261u; for (auto s : v) { p ^= (uint16_t)s; p *= 16777619u; }
  TEST_ASSERT_EQUAL_UINT32(TRACK_PCM_FNV, p);
  int mx = 0; for (auto s : v) mx = abs(s) > mx ? abs(s) : mx;
  TEST_ASSERT_TRUE(mx > 12000);   // loud enough, no silent file
  // reading past the end gives silence
  TrackReader r; r.begin(TRACK, TRACK_SAMPLES); r.pos = TRACK_SAMPLES - 2; int16_t o[6]; r.read(o, 6);
  TEST_ASSERT_TRUE(r.done()); for (int i = 2; i < 6; i++) TEST_ASSERT_EQUAL(0, o[i]);
}
void test_grid_sits_on_the_audible_beat() {
  // in the decoded sound: the high-frequency energy (hi-hat/snare attack) jumps right after a grid beat, averaged over the loud
  // part of the track (20..76 s); the 10 ms bin with the most energy starts 0..20 ms after the grid
  auto v = decodeAll();
  auto hp = [&](int64_t us0, int64_t us1) { int a = (int)(us0 * TRACK_RATE / 1000000), b = (int)(us1 * TRACK_RATE / 1000000); double s = 0; for (int i = a; i < b; i++) { double d = (double)v[i] - v[i - 1]; s += d * d; } return s / (b - a); };
  double prof[26]; int bestBin = 0;
  for (int bin = 0; bin < 26; bin++) {
    int lo = -100 + bin * 10; double sum = 0; int n = 0;
    for (int k = 0; ; k++) { int64_t b0 = GRID_OFFSET_US + BEAT_US * k; if (b0 > 76000000) break; if (b0 < 20000000) continue; sum += hp(b0 + lo * 1000LL, b0 + (lo + 10) * 1000LL); n++; }
    prof[bin] = sum / n; if (prof[bin] > prof[bestBin]) bestBin = bin;
  }
  int bestMs = -100 + bestBin * 10;
  double before = 0, after = 0; for (int i = 5; i < 9; i++) before += prof[i] / 4; for (int i = 10; i < 14; i++) after += prof[i] / 4;   // -50..-10 ms and 0..+40 ms
  printf("[audio] loudest 10 ms bin after the grid beat: %d..%d ms; energy 0..40 ms after / 50..10 ms before = %.2f\n", bestMs, bestMs + 10, after / before);
  TEST_ASSERT_TRUE(bestMs >= 0 && bestMs <= 20);
  TEST_ASSERT_TRUE(after > before * 1.4);
}

// ------------------------------------------------------------------ the hit window
void test_window() {
  float w = 0.46f;
  TEST_ASSERT_EQUAL(J_PERFECT, windowAt(0, w));
  TEST_ASSERT_EQUAL(J_PERFECT, windowAt(0.2299f, w));
  TEST_ASSERT_EQUAL(J_GOOD, windowAt(0.2301f, w));
  TEST_ASSERT_EQUAL(J_GOOD, windowAt(w / 2 + BOARD_HALF + GOOD_EXTRA - 0.001f, w));
  TEST_ASSERT_EQUAL(J_NONE, windowAt(w / 2 + BOARD_HALF + GOOD_EXTRA + 0.001f, w));
  w = 0.38f;   // loud-part gates are narrower
  TEST_ASSERT_EQUAL(J_PERFECT, windowAt(0.19f, w));
  TEST_ASSERT_EQUAL(J_GOOD, windowAt(0.2f, w));
}
// drive a Game with fixed 10 ms steps through the first mark, rider held at `at`
static Game runFirst(float at, int64_t shiftUs = 0) {
  Game g; g.reset(); g.ru = g.target = at;
  int64_t t = markUs(0) - 300000;
  g.tUs = t;
  while (t < markUs(0) + 400000) { t += 10000; g.update(t, 0.01f, 0); }
  (void)shiftUs; return g;
}
void test_judging_by_position() {
  float u = markU(0), w = markW(0);
  Game g = runFirst(u);               TEST_ASSERT_EQUAL(J_PERFECT, g.res[0]);
  g = runFirst(u + w / 2 - 0.02f);    TEST_ASSERT_EQUAL(J_PERFECT, g.res[0]);
  g = runFirst(u + w / 2 + 0.1f);     TEST_ASSERT_EQUAL(J_GOOD, g.res[0]);       // the board overlaps the gate edge
  g = runFirst(u + 0.65f);            TEST_ASSERT_EQUAL(J_MISS, g.res[0]);
  TEST_ASSERT_EQUAL(1, g.miss); TEST_ASSERT_EQUAL(0, g.combo);
}
void test_slide_in_and_late() {
  // the rider is sent to the gate at the beat (the board needs ~70 ms to get there): still good, LATE = 120 ms; sent 200 ms late: miss
  float u = markU(0);
  for (int late : {0, 200}) {
    Game g; g.ru = g.target = u + 0.7f;
    int64_t t = markUs(0) - 100000; g.tUs = t;
    int64_t arrive = markUs(0) + late * 1000LL;
    while (t < markUs(0) + 500000) {
      t += 10000;
      if (t >= arrive) g.target = u;
      g.update(t, 0.01f, 0);
    }
    TEST_ASSERT_EQUAL(late == 0 ? J_GOOD : J_MISS, g.res[0]);
  }
}
void test_combo_score_percent() {
  Game g;
  g.tUs = 1000; g.decide(0, J_PERFECT); g.decide(1, J_GOOD); g.decide(2, J_PERFECT);
  TEST_ASSERT_EQUAL(3, g.combo); TEST_ASSERT_EQUAL(2, g.perfect); TEST_ASSERT_EQUAL(1, g.good);
  TEST_ASSERT_EQUAL_UINT32(100 + 55 + 120, g.score);   // 100*1.0, 50*1.1, 100*1.2
  g.decide(3, J_MISS);
  TEST_ASSERT_EQUAL(0, g.combo); TEST_ASSERT_EQUAL(3, g.maxCombo); TEST_ASSERT_EQUAL(4, g.judged());
  TEST_ASSERT_EQUAL(0, pointsFor(J_MISS, 5));
  TEST_ASSERT_EQUAL(400, pointsFor(J_PERFECT, 99));   // multiplier stops at x4
  TEST_ASSERT_EQUAL(0, percentOf(0, 0));
  TEST_ASSERT_EQUAL(86, percentOf(86, 100));
  TEST_ASSERT_EQUAL(67, percentOf(2, 3));
  TEST_ASSERT_EQUAL(100, percentOf(140, 140));
  TEST_ASSERT_EQUAL(1, percentOf(1, 140));            // 0.71 rounds up
  TEST_ASSERT_EQUAL(0, percentOf(0, 140));
  Game h; h.perfect = 70; h.good = 20; h.miss = 50;
  TEST_ASSERT_EQUAL(50, h.hitPercent());              // only exact hits count: 70/140
}
void test_steering() {
  Game g;
  for (int i = 0; i < 200; i++) g.update(i * 10000LL, 0.01f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, RANGE, g.target);   // the limit
  TEST_ASSERT_FLOAT_WITHIN(0.02f, RANGE, g.ru);
  for (int i = 200; i < 500; i++) g.update(i * 10000LL, 0.01f, -1);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, -RANGE, g.ru);
  // 2.4 units/s: from the centre to the neighbouring lane (0.33) takes about 0.14 s
  Game h; for (int i = 0; i < 14; i++) h.update(i * 10000LL, 0.01f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.336f, h.target);
}
// a bot that follows the next gate, and a player that does nothing
static Game fullRun(bool bot, float frame = 1.0f / 60) {
  Game g; int64_t t = 0; int64_t dtUs = (int64_t)(frame * 1e6f);
  while (!g.finished()) {
    t += dtUs;
    int steer = 0;
    if (bot && g.next < NMARKS) {
      float want = markU(g.next);
      // aim at the next gate, but only once the previous one has been crossed
      if (g.target < want - 0.03f) steer = 1; else if (g.target > want + 0.03f) steer = -1;
    }
    g.update(t, frame, steer);
  }
  return g;
}
void test_full_run_bot_and_idle() {
  Game b = fullRun(true), i = fullRun(false);
  printf("[run] bot %d%% (perfect %d good %d miss %d, max combo %d, score %u); idle %d%%\n", b.hitPercent(), b.perfect, b.good, b.miss, b.maxCombo, (unsigned)b.score, i.hitPercent());
  TEST_ASSERT_EQUAL(NMARKS, b.judged());
  TEST_ASSERT_EQUAL(NMARKS, i.judged());
  TEST_ASSERT_TRUE(b.hitPercent() >= 90);    // the track can be played well
  TEST_ASSERT_TRUE(i.hitPercent() <= 35);    // standing still is not a strategy
  TEST_ASSERT_TRUE(i.hitPercent() < b.hitPercent());
  // the same result at 20 and 60 fps (judging interpolates to the exact beat)
  Game b2 = fullRun(true, 0.05f);
  TEST_ASSERT_TRUE(abs(b2.hitPercent() - b.hitPercent()) <= 5);
}

// ------------------------------------------------------------------ drawing
struct Check : gx::Gfx {
  int bad = 0, calls = 0, cyr = 0; uint32_t cyan = 0, orange = 0, nonBg = 0;
  bool in(int x, int y) const { return x >= 0 && y >= 0 && x < gx::W && y < gx::H; }
  void note(uint16_t c, int n) { if (c == col::CYAN) cyan += n; if (c == col::OR) orange += n; if (c != col::BG) nonBg += n; }
  void clear(uint16_t) override { calls++; }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { calls++; if (!in(x, y) || !in(x + w - 1, y + h - 1)) bad++; note(c, w * h); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { calls++; if (!in(x, y) || !in(x + w - 1, y + h - 1)) bad++; note(c, 1); }
  void line(int x0, int y0, int x1, int y1, uint16_t c) override { calls++; if (!in(x0, y0) || !in(x1, y1)) bad++; note(c, 1); }
  void fillCircle(int x, int y, int r, uint16_t c) override { calls++; if (!in(x - r, y - r) || !in(x + r, y + r)) bad++; note(c, 1); }
  void drawCircle(int x, int y, int r, uint16_t c) override { calls++; if (!in(x - r, y - r) || !in(x + r, y + r)) bad++; note(c, 1); }
  void fillTri(int, int, int, int, int, int, uint16_t c) override { calls++; note(c, 1); }
  void text(int x, int y, int size, uint16_t fg, uint16_t, const char* s) override {
    calls++; int w = 6 * size * (int)strlen(s), h = 8 * size;
    if (!in(x, y) || !in(x + w - 1, y + h - 1)) bad++;
    note(fg, 1);
  }
};
void test_draw_play_in_bounds() {
  for (int lang = 0; lang < 2; lang++) {
    for (int64_t t = 0; t < TRACK_US; t += 700000) {
      Game g; g.ru = g.target = sinf(t * 1e-6f) * 0.8f;
      g.tUs = t;
      for (int i = 0; i < NMARKS && markUs(i) < t; i++) { g.res[i] = (i % 3) ? J_PERFECT : J_MISS; g.next = i + 1; }
      g.combo = (int)(t / 1000000) % 40; g.score = (uint32_t)(t / 1000);
      g.lastJudge = J_PERFECT; g.lastJudgeUs = t - 100000; g.lean = 0.3f;
      Check c; drawPlay(c, g, lang);
      TEST_ASSERT_EQUAL_MESSAGE(0, c.bad, "drawing outside 240x135");
      TEST_ASSERT_TRUE(c.cyan > 100 && c.orange > 20);   // cyan track, orange rider
    }
  }
}
void test_draw_screens_in_bounds() {
  for (int lang = 0; lang < 2; lang++) {
    Check a; drawTitle(a, lang, 86, 123456, -30, 700);  TEST_ASSERT_EQUAL(0, a.bad);
    Check a2; drawTitle(a2, lang, 0, 0, 0, 0);          TEST_ASSERT_EQUAL(0, a2.bad);
    Game g = fullRun(true);
    Check d; drawDone(d, g, lang, 99, 999999, true);    TEST_ASSERT_EQUAL(0, d.bad);
    Check d2; drawDone(d2, g, lang, 100, 9999999, false); TEST_ASSERT_EQUAL(0, d2.bad);
    g.perfect = 0; g.good = 0; g.miss = 140; g.maxCombo = 0; g.score = 0;
    Check d3; drawDone(d3, g, lang, 0, 0, false);       TEST_ASSERT_EQUAL(0, d3.bad);
  }
}
void test_russian_drawn_and_en_ascii() {
  cyrDrawn() = 0; Check c; drawTitle(c, 1, 50, 100, 0, 0); TEST_ASSERT_EQUAL(0, cyrDrawn());
  Game g; g.perfect = 5; Check d; drawDone(d, g, 1, 0, 0, false); TEST_ASSERT_EQUAL(0, cyrDrawn());
  cyrDrawn() = 0; Check r; drawTitle(r, 0, 50, 100, 0, 0); TEST_ASSERT_TRUE(cyrDrawn() > 20);
  cyrDrawn() = 0; Check r2; drawDone(r2, g, 0, 0, 0, true); TEST_ASSERT_TRUE(cyrDrawn() > 10);
}
void test_tiny_font() {
  Check c; gx::tiny(c, 0, 0, 2, col::CYAN, "0:42"); TEST_ASSERT_EQUAL(0, c.bad); TEST_ASSERT_TRUE(c.cyan > 20);
  TEST_ASSERT_EQUAL(4 * 4 * 2 - 2, gx::tinyW("0:42", 2));
  for (const char* s = "0123456789:X%"; *s; s++) TEST_ASSERT_NOT_NULL(gx::tinyGlyph(*s));
  char b[8]; fmtTime(b, sizeof b, 42500000); TEST_ASSERT_EQUAL_STRING("0:42", b);
  fmtTime(b, sizeof b, 139487500); TEST_ASSERT_EQUAL_STRING("2:19", b);
  fmtTime(b, sizeof b, -5); TEST_ASSERT_EQUAL_STRING("0:00", b);
}
void test_saved() {
  Saved s = {86, 12345, 1, 0}; TEST_ASSERT_TRUE(savedOk(s));
  s.pct = 101; TEST_ASSERT_FALSE(savedOk(s)); s.pct = 5; s.lang = 2; TEST_ASSERT_FALSE(savedOk(s)); s.lang = 0; s.syncMs = 900; TEST_ASSERT_FALSE(savedOk(s));
  Saved best = {80, 1000, 1, 0};
  TEST_ASSERT_TRUE(isRecord(best, 81, 1)); TEST_ASSERT_TRUE(isRecord(best, 80, 1001)); TEST_ASSERT_FALSE(isRecord(best, 80, 1000)); TEST_ASSERT_FALSE(isRecord(best, 79, 99999));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_chart_sane);
  RUN_TEST(test_marks_on_beats_no_drift);
  RUN_TEST(test_track_data_and_decoder);
  RUN_TEST(test_grid_sits_on_the_audible_beat);
  RUN_TEST(test_window);
  RUN_TEST(test_judging_by_position);
  RUN_TEST(test_slide_in_and_late);
  RUN_TEST(test_combo_score_percent);
  RUN_TEST(test_steering);
  RUN_TEST(test_full_run_bot_and_idle);
  RUN_TEST(test_draw_play_in_bounds);
  RUN_TEST(test_draw_screens_in_bounds);
  RUN_TEST(test_russian_drawn_and_en_ascii);
  RUN_TEST(test_tiny_font);
  RUN_TEST(test_saved);
  return UNITY_END();
}
