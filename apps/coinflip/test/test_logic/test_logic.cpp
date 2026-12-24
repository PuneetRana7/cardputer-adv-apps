#include <unity.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "app.h"
using namespace cf;

void setUp() {}
void tearDown() {}

// deterministic 32-bit generator (xorshift) standing in for esp_random
static uint32_t gs = 12345;
static uint32_t fake() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t fixedVal = 0;
static uint32_t fixedSrc() { return fixedVal; }
static uint32_t seqIdx = 0; static uint32_t seqVals[8];
static uint32_t seqSrc() { return seqVals[seqIdx++ & 7]; }

// ---- rng ----
void test_below_in_range_and_uniform() {
  Rng r; r.src = fake;
  for (int n : {2, 6, 11, 20}) {
    std::vector<int> c(n, 0);
    const int N = 200000;
    for (int i = 0; i < N; i++) { uint32_t v = r.below(n); TEST_ASSERT_TRUE(v < (uint32_t)n); c[v]++; }
    for (int i = 0; i < n; i++) {
      double e = (double)N / n;
      TEST_ASSERT_TRUE(fabs(c[i] - e) < 5 * sqrt(e));   // 5 sigma
    }
  }
}
void test_below_rejects_biased_tail() {
  // n = 6: 2^32 mod 6 = 4, so raw values 0..3 must be discarded and the next value used
  Rng r; r.src = seqSrc; seqIdx = 0;
  seqVals[0] = 0; seqVals[1] = 3; seqVals[2] = 4; seqVals[3] = 0;
  TEST_ASSERT_EQUAL(4 % 6, r.below(6));
  TEST_ASSERT_EQUAL(3, seqIdx);
  Rng z; z.src = fixedSrc; fixedVal = 0xFFFFFFFFu;
  TEST_ASSERT_EQUAL(0xFFFFFFFFu % 6, z.below(6));
  TEST_ASSERT_EQUAL(0, z.below(1));
}
void test_two_dice_sum_distribution() {
  Rng r; r.src = fake; gs = 777;
  std::vector<int> c(13, 0);
  const int N = 360000;
  for (int i = 0; i < N; i++) c[2 + r.below(6) + r.below(6)]++;
  const int ways[13] = {0, 0, 1, 2, 3, 4, 5, 6, 5, 4, 3, 2, 1};
  for (int s = 2; s <= 12; s++) { double e = N * ways[s] / 36.0; TEST_ASSERT_TRUE(fabs(c[s] - e) < 5 * sqrt(e)); }
}

// ---- stats ----
void test_stats_streak_best_history() {
  Stats s;
  for (int v : {0, 0, 0, 1, 1, 0}) s.add(COIN, v);
  TEST_ASSERT_EQUAL(6, s.total);
  TEST_ASSERT_EQUAL(4, s.cnt[0]); TEST_ASSERT_EQUAL(2, s.cnt[1]);
  TEST_ASSERT_EQUAL(1, s.streak); TEST_ASSERT_EQUAL(0, s.last); TEST_ASSERT_EQUAL(3, s.best);
  TEST_ASSERT_EQUAL(6, s.hn);
  TEST_ASSERT_TRUE(s.sane(COIN));
}
void test_history_keeps_last_20() {
  Stats s;
  for (int i = 0; i < 45; i++) s.add(D20, i % 20);
  TEST_ASSERT_EQUAL(HIST, s.hn);
  TEST_ASSERT_EQUAL(44 % 20, s.hist[HIST - 1]);   // newest last
  TEST_ASSERT_EQUAL(25 % 20, s.hist[0]);
  TEST_ASSERT_EQUAL(45, s.total);
  TEST_ASSERT_TRUE(s.sane(D20));
}
void test_dice_sum_and_face_values() {
  Stats s;
  s.add(D6, 5); s.add(D6, 0);      // 6 and 1
  TEST_ASSERT_EQUAL(7, s.sum);
  Stats t; t.add(DD6, 0); t.add(DD6, 10);   // 2 and 12
  TEST_ASSERT_EQUAL(14, t.sum);
  TEST_ASSERT_EQUAL(2, faceValue(DD6, 0)); TEST_ASSERT_EQUAL(12, faceValue(DD6, 10));
  TEST_ASSERT_EQUAL(11, outcomes(DD6)); TEST_ASSERT_EQUAL(20, outcomes(D20));
  t.add(DD6, 11);                  // out of range is ignored
  TEST_ASSERT_EQUAL(2, t.total);
}
void test_saved_roundtrip_and_validation() {
  App a; a.begin(fake, nullptr);
  a.st[COIN].add(COIN, 1); a.st[D20].add(D20, 19); a.set.lang = 1; a.mode = D6;
  Saved s = a.pack();
  TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(fake, &s);
  TEST_ASSERT_EQUAL(1, b.set.lang); TEST_ASSERT_EQUAL(D6, b.mode);
  TEST_ASSERT_EQUAL(1, b.st[COIN].total); TEST_ASSERT_EQUAL(19, b.st[D20].hist[0]);
  Saved bad = s; bad.st[COIN].cnt[0] = 99;     // counts do not add up
  TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.st[D6].hist[0] = 9; bad.st[D6].hn = 1;
  TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.ver = 2; TEST_ASSERT_FALSE(valid(bad));
  App c; c.begin(fake, &bad);                  // garbage falls back to defaults
  TEST_ASSERT_EQUAL(0, c.st[COIN].total);
}

// ---- roll animation ----
static Roll runRoll(Mode m, int res, int start, int extra, float dt, int* ticks = nullptr) {
  Roll r; r.begin(m, res, res % 6, 0, start, extra, 3);
  int tk = 0;
  for (int i = 0; i < 1000 && r.active; i++) { r.update(dt); tk += r.takeTicks(); }
  if (ticks) *ticks = tk;
  return r;
}
void test_coin_ends_on_drawn_side_for_all_starts() {
  for (int start = 0; start < 2; start++) for (int res = 0; res < 2; res++) for (int extra = 0; extra < 3; extra++) {
    Roll r = runRoll(COIN, res, start, extra, 0.016f);
    TEST_ASSERT_TRUE(r.finished); TEST_ASSERT_FALSE(r.active);
    TEST_ASSERT_EQUAL(res, r.face());
    TEST_ASSERT_EQUAL((start ^ res) & 1, r.k & 1);       // parity of half-turns
    TEST_ASSERT_TRUE(r.k >= 8 && r.k <= 13);
  }
}
void test_coin_decelerates_and_ticks() {
  Roll r; r.begin(COIN, 1, 0, 0, 0, 1, 0);
  float prev = 0, firstStep = 0, lastStep = 0;
  int n = 0;
  while (r.active) {
    r.update(0.02f); n++;
    float a = r.angle();
    if (n == 2) firstStep = a - prev;
    lastStep = a - prev; prev = a;
    TEST_ASSERT_TRUE(a >= prev - 1e-3f);
  }
  TEST_ASSERT_TRUE(firstStep > 4 * lastStep);             // much slower at the end
  TEST_ASSERT_TRUE(n >= 80 && n <= 100);                  // about 1.8 s
  TEST_ASSERT_EQUAL(0, r.lift());
  int tk; runRoll(COIN, 1, 0, 1, 0.016f, &tk);
  TEST_ASSERT_TRUE(tk >= 8);
}
void test_dice_land_on_result() {
  for (int res = 0; res < 6; res++) {
    Roll r = runRoll(D6, res, 0, 0, 0.016f);
    TEST_ASSERT_EQUAL(res, r.dieFace(0));
  }
  Roll r2; r2.begin(DD6, 7, 3, 4, 0, 0, 5); while (r2.active) r2.update(0.016f);
  TEST_ASSERT_EQUAL(3, r2.dieFace(0)); TEST_ASSERT_EQUAL(4, r2.dieFace(1));
  Roll r3 = runRoll(D20, 13, 0, 0, 0.016f);
  TEST_ASSERT_EQUAL(13, r3.d20Face());
}
void test_dice_flicker_mid_roll() {
  Roll r; r.begin(D6, 2, 2, 0, 0, 0, 9);
  std::vector<int> seen;
  while (r.active) { r.update(0.02f); seen.push_back(r.dieFace(0)); if (seen.size() > 3 && !r.active) break; }
  bool varied = false;
  for (size_t i = 1; i < seen.size(); i++) if (seen[i] != seen[0]) varied = true;
  TEST_ASSERT_TRUE(varied);
}
void test_skip_finishes() {
  Roll r; r.begin(COIN, 0, 1, 0, 1, 1, 0);
  r.update(0.1f); r.skip();
  TEST_ASSERT_FALSE(r.active); TEST_ASSERT_TRUE(r.finished);
  TEST_ASSERT_EQUAL(0, r.face());
}

// ---- shake ----
static bool simulate(Shake& sh, float (*fx)(float), float (*fy)(float), float (*fz)(float), float seconds, uint32_t t0 = 1000) {
  bool fired = false;
  for (float t = 0; t < seconds; t += 0.02f) if (sh.feed(fx(t), fy(t), fz(t), t0 + (uint32_t)(t * 1000))) fired = true;
  return fired;
}
static float zero(float) { return 0; }
static float one(float) { return 1; }
static float shakeX(float t) { return 2.2f * sinf(t * 2 * 3.14159f * 4); }   // 4 Hz, +-2.2 g
static float flickX(float t) { return t < 0.15f ? 3.0f * t / 0.15f : 3.0f; }  // one-way flick, then still
static float tiltX(float t) { return sinf(t * 0.6f); }       // slow tilt up to ~1 g over 2.6 s
static float tiltZ(float t) { return cosf(t * 0.6f); }

void test_shake_detected_in_any_pose() {
  Shake a; TEST_ASSERT_TRUE(simulate(a, shakeX, zero, one, 1.0f));          // flat
  Shake b; TEST_ASSERT_TRUE(simulate(b, shakeX, one, zero, 1.0f));          // held on edge (gravity on y)
  Shake c; TEST_ASSERT_TRUE(simulate(c, zero, shakeX, [](float) { return -1.0f; }, 1.0f));   // upside down
}
void test_no_shake_when_held_still_or_tilted_slowly() {
  Shake a; TEST_ASSERT_FALSE(simulate(a, zero, zero, one, 10.0f));
  Shake b; TEST_ASSERT_FALSE(simulate(b, one, zero, zero, 10.0f));          // standing on its edge from the start
  Shake c; TEST_ASSERT_FALSE(simulate(c, tiltX, zero, tiltZ, 5.0f));
}
void test_one_way_flick_is_not_a_shake() {
  Shake a; TEST_ASSERT_FALSE(simulate(a, flickX, zero, one, 2.0f));
}
void test_shake_cooldown() {
  Shake s; int fired = 0;
  for (float t = 0; t < 1.0f; t += 0.02f) if (s.feed(shakeX(t), 0, 1, 1000 + (uint32_t)(t * 1000))) fired++;
  TEST_ASSERT_EQUAL(1, fired);   // 1 s of continuous shaking: one trigger (cooldown 1.2 s)
  for (float t = 1.0f; t < 2.6f; t += 0.02f) if (s.feed(shakeX(t), 0, 1, 1000 + (uint32_t)(t * 1000))) fired++;
  TEST_ASSERT_TRUE(fired >= 2);
}

// ---- app ----
static Input none() { return Input(); }
static Input okIn() { Input i; i.ok = true; return i; }
static void runFor(App& a, float sec, uint32_t& t) { for (float x = 0; x < sec; x += 0.016f) { t += 16; a.update(none(), 0.016f, t); } }

void test_app_roll_commits_once_and_saves() {
  App a; a.begin(fake, nullptr); uint32_t t = 0;
  a.scr = App::PLAY; a.mode = COIN;
  a.update(okIn(), 0.016f, t);
  TEST_ASSERT_TRUE(a.roll.active);
  TEST_ASSERT_EQUAL(0, a.st[COIN].total);              // nothing counted until the coin lands
  runFor(a, 2.2f, t);
  TEST_ASSERT_FALSE(a.roll.active);
  TEST_ASSERT_EQUAL(1, a.st[COIN].total);
  TEST_ASSERT_TRUE(a.dirty);
  TEST_ASSERT_EQUAL(a.roll.res, a.st[COIN].hist[0]);
  runFor(a, 1.0f, t);
  TEST_ASSERT_EQUAL(1, a.st[COIN].total);
}
void test_app_skip_and_shake() {
  App a; a.begin(fake, nullptr); uint32_t t = 0; a.scr = App::PLAY;
  Input sh; sh.shake = true;
  a.update(sh, 0.016f, t);
  TEST_ASSERT_TRUE(a.roll.active);
  a.update(sh, 0.016f, t + 16);                          // shake mid-roll does nothing
  TEST_ASSERT_TRUE(a.roll.active);
  a.update(okIn(), 0.016f, t + 32);                      // Enter mid-roll skips to the result
  TEST_ASSERT_FALSE(a.roll.active);
  TEST_ASSERT_EQUAL(1, a.st[COIN].total);
}
void test_app_modes_and_keys() {
  App a; a.begin(fake, nullptr); uint32_t t = 0;
  TEST_ASSERT_EQUAL(App::MENU, a.scr);
  Input d; d.ch = '3'; a.update(d, 0.016f, t);
  TEST_ASSERT_EQUAL(App::PLAY, a.scr); TEST_ASSERT_EQUAL(D6, a.mode);
  Input r; r.right = true; a.update(r, 0.016f, t); TEST_ASSERT_EQUAL(D20, a.mode);
  a.update(r, 0.016f, t); TEST_ASSERT_EQUAL(DD6, a.mode);
  a.update(r, 0.016f, t); TEST_ASSERT_EQUAL(COIN, a.mode);
  Input l; l.left = true; a.update(l, 0.016f, t); TEST_ASSERT_EQUAL(DD6, a.mode);
  Input b; b.back = true; a.update(b, 0.016f, t); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  TEST_ASSERT_EQUAL(DD6, a.sel);
  // '-' and '=' are not used by the app (reserved for the shared volume)
  Input m; m.ch = 'm'; bool snd = a.set.sound; a.update(m, 0.016f, t); TEST_ASSERT_EQUAL(!snd, a.set.sound);
}
void test_all_modes_roll_and_count() {
  for (int m = 0; m < NMODES; m++) {
    App a; a.begin(fake, nullptr); uint32_t t = 0; a.scr = App::PLAY; a.mode = (Mode)m;
    for (int i = 0; i < 25; i++) { a.update(okIn(), 0.016f, t); runFor(a, 2.0f, t); }
    TEST_ASSERT_EQUAL(25, a.st[m].total);
    TEST_ASSERT_EQUAL(HIST, a.st[m].hn);
    TEST_ASSERT_TRUE(a.st[m].sane((Mode)m));
    if (m == DD6) TEST_ASSERT_EQUAL(a.dieA + a.dieB, a.st[m].hist[HIST - 1]);
  }
}
void test_menu_reset_needs_two_enters() {
  App a; a.begin(fake, nullptr); uint32_t t = 0;
  a.st[COIN].add(COIN, 0);
  a.sel = 7;
  a.update(okIn(), 0.016f, t);
  TEST_ASSERT_EQUAL(1, a.st[COIN].total); TEST_ASSERT_TRUE(a.resetArmed);
  Input dn; dn.down = true; a.update(dn, 0.016f, t);       // moving away disarms
  TEST_ASSERT_FALSE(a.resetArmed);
  a.sel = 7; a.update(okIn(), 0.016f, t); a.update(okIn(), 0.016f, t);
  TEST_ASSERT_EQUAL(0, a.st[COIN].total);
}
void test_sound_queue_and_mute() {
  App a; a.begin(fake, nullptr);
  a.tone(500, 20); a.tone(600, 20);
  int hz, ms;
  TEST_ASSERT_TRUE(a.takeTone(100, hz, ms)); TEST_ASSERT_EQUAL(500, hz);
  TEST_ASSERT_FALSE(a.takeTone(101, hz, ms));              // the first note is still playing
  TEST_ASSERT_TRUE(a.takeTone(200, hz, ms)); TEST_ASSERT_EQUAL(600, hz);
  a.set.sound = 0; a.tone(700, 20);
  TEST_ASSERT_FALSE(a.takeTone(900, hz, ms));
}

// ---- screens: every primitive stays on the 240x135 display, English mode has no Cyrillic ----
struct Check : gx::Gfx {
  int bad = 0, calls = 0; std::string texts; bool cyr = false;
  void box(int x, int y, int w, int h) { calls++; if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) { bad++; if (bad < 4) printf("out of screen: %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { box(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { box(x, y, w, h); }
  void line(int a, int b, int c, int d, uint16_t) override { box(a < c ? a : c, b < d ? b : d, abs(c - a) + 1, abs(d - b) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { box(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { box(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t) override { int x0 = std::min(a, std::min(c, e)), y0 = std::min(b, std::min(d, f)); box(x0, y0, std::max(a, std::max(c, e)) - x0 + 1, std::max(b, std::max(d, f)) - y0 + 1); }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { box(x, y, 6 * size * (int)strlen(s), 8 * size); texts += s; for (const char* p = s; *p; p++) if ((unsigned char)*p >= 0x80) cyr = true; }
};

static void shotAll(App& a, Check& c, const char* what) {
  a.draw(c);
  if (c.bad) printf("  (%s)\n", what);
}
void test_screens_stay_on_display_every_state() {
  for (int lang = 0; lang < 2; lang++) {
    Check c;
    App a; a.begin(fake, nullptr); a.set.lang = lang; uint32_t t = 0;
    // menu, every row, armed reset
    for (int s = 0; s < 8; s++) { a.scr = App::MENU; a.sel = s; a.resetArmed = s == 7; shotAll(a, c, "menu"); }
    a.resetArmed = false;
    for (int m = 0; m < NMODES; m++) {
      a.scr = App::PLAY; a.mode = (Mode)m;
      shotAll(a, c, "empty");
      for (int i = 0; i < 24; i++) {
        a.update(okIn(), 0.016f, t);
        for (int f = 0; f < 120 && a.roll.active; f++) { t += 16; a.update(none(), 0.016f, t); shotAll(a, c, "rolling"); }
        shotAll(a, c, "landed");
      }
    }
    TEST_ASSERT_EQUAL(0, c.bad);
    TEST_ASSERT_TRUE(c.calls > 1000);
    if (lang == 1) TEST_ASSERT_FALSE(c.cyr);
    if (lang == 1) { TEST_ASSERT_TRUE(c.texts.find("Heads") != std::string::npos || c.texts.find("Tails") != std::string::npos); TEST_ASSERT_TRUE(c.texts.find("Streak") != std::string::npos); }
  }
}

static bool ascii(const char* s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return false; return true; }
void test_english_strings_are_ascii_and_russian_are_not() {
  App a; a.begin(fake, nullptr);
  for (int lang = 0; lang < 2; lang++) {
    a.set.lang = lang;
    for (int m = 0; m < NMODES; m++) {
      TEST_ASSERT_EQUAL(lang == 1, ascii(a.modeName((Mode)m)));
      if (m <= YESNO) for (int i = 0; i < 2; i++) { TEST_ASSERT_EQUAL(lang == 1, ascii(a.outName((Mode)m, i))); TEST_ASSERT_EQUAL(lang == 1, ascii(a.outLetter((Mode)m, i))); }
    }
    TEST_ASSERT_EQUAL(lang == 1, ascii(a.T("Серия", "Streak")));
  }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_below_in_range_and_uniform);
  RUN_TEST(test_below_rejects_biased_tail);
  RUN_TEST(test_two_dice_sum_distribution);
  RUN_TEST(test_stats_streak_best_history);
  RUN_TEST(test_history_keeps_last_20);
  RUN_TEST(test_dice_sum_and_face_values);
  RUN_TEST(test_saved_roundtrip_and_validation);
  RUN_TEST(test_coin_ends_on_drawn_side_for_all_starts);
  RUN_TEST(test_coin_decelerates_and_ticks);
  RUN_TEST(test_dice_land_on_result);
  RUN_TEST(test_dice_flicker_mid_roll);
  RUN_TEST(test_skip_finishes);
  RUN_TEST(test_shake_detected_in_any_pose);
  RUN_TEST(test_no_shake_when_held_still_or_tilted_slowly);
  RUN_TEST(test_one_way_flick_is_not_a_shake);
  RUN_TEST(test_shake_cooldown);
  RUN_TEST(test_app_roll_commits_once_and_saves);
  RUN_TEST(test_app_skip_and_shake);
  RUN_TEST(test_app_modes_and_keys);
  RUN_TEST(test_all_modes_roll_and_count);
  RUN_TEST(test_menu_reset_needs_two_enters);
  RUN_TEST(test_sound_queue_and_mute);
  RUN_TEST(test_screens_stay_on_display_every_state);
  RUN_TEST(test_english_strings_are_ascii_and_russian_are_not);
  return UNITY_END();
}
