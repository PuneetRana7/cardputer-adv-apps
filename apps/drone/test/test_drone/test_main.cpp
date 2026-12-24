#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <chrono>
#include "app.h"
using namespace dn;

void setUp() {}
void tearDown() {}

static bool ascii(const char* s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return false; return true; }

// ------------------------------------------------------------------ helpers
static Params quiet() {   // everything off, filter wide open, no motion
  Params p = preset(0).p;
  p.white = p.pink = p.brown = 0; p.drone = 0;
  for (auto& l : p.L) { l.lvl = 0; l.det = 0; }
  p.cut = CUT_MAX; p.reso = 0; p.lfoDepth = 0; p.swDepth = 0; p.wave = 0;
  return p;
}
static std::unique_ptr<Engine> mk(const Params& p, bool play = true) {
  std::unique_ptr<Engine> e(new Engine());
  e->p = p; e->vol = 10; e->setPlaying(play);
  return e;
}
static std::vector<int16_t> run(Engine& e, int n) {
  std::vector<int16_t> o(n);
  for (int i = 0; i < n; i += CHUNK) {
    int c = std::min(CHUNK, n - i);
    int16_t tmp[CHUNK]; e.render(tmp, c);
    for (int k = 0; k < c; k++) o[i + k] = tmp[k];
  }
  return o;
}
static double rms(const std::vector<int16_t>& v, int a, int b) {
  double s = 0; for (int i = a; i < b; i++) s += (double)v[i] * v[i]; return sqrt(s / (b - a)) / 32000.0;
}
static int maxStep(const std::vector<int16_t>& v, int a, int b) {
  int m = 0; for (int i = std::max(a, 1); i < b; i++) m = std::max(m, abs((int)v[i] - (int)v[i - 1])); return m;
}
// average power at `hz` over blocks of 2048 samples (bin-centred frequencies: multiples of 15.625 Hz)
static double bandPower(const std::vector<int16_t>& v, int a, double hz) {
  const int N = 2048; double acc = 0; int nb = 0;
  for (int s = a; s + N <= (int)v.size(); s += N, nb++) {
    double w = 2 * M_PI * hz / FS, cs = 2 * cos(w), s1 = 0, s2 = 0;
    for (int i = 0; i < N; i++) { double x = v[s + i] * (0.5 - 0.5 * cos(2 * M_PI * i / N)); double y = x + cs * s1 - s2; s2 = s1; s1 = y; }
    acc += (s1 * s1 + s2 * s2 - cs * s1 * s2) / ((double)N * N);
  }
  return acc / nb;
}
static double db(double r) { return 10 * log10(r); }
// frequency by counting rising zero crossings (after the glide has settled)
static double zcHz(const std::vector<int16_t>& v, int a, int b) {
  int first = -1, last = -1, n = 0;
  for (int i = a + 1; i < b; i++) if (v[i - 1] < 0 && v[i] >= 0) { double t = i; if (first < 0) first = (int)t; else n++; last = (int)t; }
  return n > 0 ? (double)n * FS / (last - first) : 0;
}

// ------------------------------------------------------------------ data
void test_presets_sane() {
  TEST_ASSERT_TRUE(NPRESETS >= 6);
  for (int i = 0; i < NPRESETS; i++) {
    const Preset& p = preset(i);
    TEST_ASSERT_TRUE(validParams(p.p));
    TEST_ASSERT_TRUE(ascii(p.en)); TEST_ASSERT_FALSE(ascii(p.ru));
    TEST_ASSERT_TRUE(tw(p.en, 2) <= 150); TEST_ASSERT_TRUE(tw(p.ru, 2) <= 150);
    TEST_ASSERT_TRUE(p.p.white + p.p.pink + p.p.brown + p.p.drone > 0);   // never a silent preset
    for (int j = i + 1; j < NPRESETS; j++) TEST_ASSERT_TRUE(strcmp(p.en, preset(j).en) != 0);
  }
  // the named ones do what the name says
  TEST_ASSERT_TRUE(preset(0).p.brown >= 6 && preset(0).p.swDepth >= 5);           // OCEAN: brown noise in waves
  TEST_ASSERT_TRUE(preset(1).p.pink >= 6 && preset(1).p.drone == 0);              // RAIN: pink / white, no drone
  TEST_ASSERT_TRUE(preset(2).p.drone > 0 && preset(2).p.lfoDepth >= 5);           // SPACE: moving drone
  TEST_ASSERT_TRUE(preset(3).p.drone > 0 && preset(4).p.drone > 0);               // DRONE A / B
  TEST_ASSERT_EQUAL_PTR(&preset(0), &preset(-3));
  TEST_ASSERT_EQUAL_PTR(&preset(NPRESETS - 1), &preset(99));
  Params bad = preset(0).p; bad.L[2].semi = 13; TEST_ASSERT_FALSE(validParams(bad));
  bad = preset(0).p; bad.cut = CUT_MAX + 1; TEST_ASSERT_FALSE(validParams(bad));
  bad = preset(0).p; bad.wave = NWAVES; TEST_ASSERT_FALSE(validParams(bad));
}
void test_mappings() {
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 60.0f, cutoffHz(0));
  TEST_ASSERT_FLOAT_WITHIN(20.0f, 12000.0f, cutoffHz(CUT_MAX));
  for (int s = 1; s <= CUT_MAX; s++) TEST_ASSERT_TRUE(cutoffHz(s) > cutoffHz(s - 1) * 1.2f);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, lfoPeriod(0));    // slowest motion: 100 s
  TEST_ASSERT_TRUE(lfoPeriod(10) > 3.0f && lfoPeriod(10) < 4.0f);
  TEST_ASSERT_EQUAL(0, timerMinutes(0)); TEST_ASSERT_EQUAL(15, timerMinutes(1)); TEST_ASSERT_EQUAL(30, timerMinutes(2)); TEST_ASSERT_EQUAL(60, timerMinutes(3));
  TEST_ASSERT_EQUAL_STRING("A", noteName(9)); TEST_ASSERT_EQUAL_STRING("C", noteName(12)); TEST_ASSERT_EQUAL_STRING("B", noteName(-1));
  Engine e; e.p = quiet(); e.p.root = 9; e.p.L[0] = {0, 0, 0, 10};
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 220.0f, e.layerHz(0));   // A3
  e.p.L[0] = {7, -1, 0, 10};
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 164.81f, e.layerHz(0));  // E3: a fifth over A2
}

// ------------------------------------------------------------------ noise
void test_noise_colours_slopes() {
  // white flat, pink about -3 dB per octave, brown about -6 dB per octave (measured 125 Hz vs 2 kHz: 4 octaves)
  const char* nm[3] = {"white", "pink", "brown"};
  double dlt[3];
  for (int c = 0; c < 3; c++) {
    Params p = quiet(); (c == 0 ? p.white : c == 1 ? p.pink : p.brown) = 10;
    auto e = mk(p); auto v = run(*e, FS * 6);
    dlt[c] = db(bandPower(v, FS / 2, 125.0) / bandPower(v, FS / 2, 2000.0));
    printf("%s: 125 Hz is %+.1f dB over 2 kHz, rms %.3f\n", nm[c], dlt[c], rms(v, FS, FS * 6));
  }
  TEST_ASSERT_TRUE(fabs(dlt[0]) < 2.5);
  TEST_ASSERT_TRUE(dlt[1] > 9.0 && dlt[1] < 15.0);    // 4 octaves x 3 dB = 12 dB
  TEST_ASSERT_TRUE(dlt[2] > 18.0 && dlt[2] < 26.0);   // 4 octaves x 6 dB = 24 dB, flattening near 100 Hz
}
void test_noise_levels_balanced() {
  Noise n; double a = 0, b = 0, c = 0;
  for (int i = 0; i < FS * 10; i++) { float w, p, br; n.tick(w, p, br); a += w * w; b += p * p; c += br * br; }
  double rw = sqrt(a / (FS * 10)), rp = sqrt(b / (FS * 10)), rb = sqrt(c / (FS * 10));
  printf("noise rms: white %.3f pink %.3f brown %.3f\n", rw, rp, rb);
  TEST_ASSERT_TRUE(rp / rw > 0.8 && rp / rw < 1.25);
  TEST_ASSERT_TRUE(rb / rw > 0.8 && rb / rw < 1.25);
  // level 5 is quieter than level 10 by a clear step, level 0 is silent
  Params p = quiet(); p.pink = 10; auto e1 = mk(p); auto v1 = run(*e1, FS * 2);
  p.pink = 5; auto e2 = mk(p); auto v2 = run(*e2, FS * 2);
  p.pink = 0; auto e3 = mk(p); auto v3 = run(*e3, FS * 2);
  TEST_ASSERT_TRUE(rms(v2, FS, FS * 2) < rms(v1, FS, FS * 2) * 0.7);
  TEST_ASSERT_EQUAL(0, (int)(rms(v3, FS, FS * 2) * 32000));
}

// ------------------------------------------------------------------ drone
void test_drone_pitch() {
  // one sine layer, no detune: the pitch is the note (drift is +-4 cents at most)
  const int notes[4][3] = {{9, 0, 0}, {2, 0, -1}, {4, 7, 0}, {0, 12, -1}};   // root, semi, oct
  for (auto& n : notes) {
    Params p = quiet(); p.drone = 10; p.root = (uint8_t)n[0]; p.L[0] = {(int8_t)n[1], (int8_t)n[2], 0, 10};
    auto e = mk(p); auto v = run(*e, FS * 3);
    double want = e->layerHz(0), got = zcHz(v, FS, FS * 3);
    double cents = 1200 * log2(got / want);
    printf("drone %.2f Hz: measured %.2f Hz (%+.1f cents)\n", want, got, cents);
    TEST_ASSERT_TRUE(fabs(cents) < 6.0);
  }
}
void test_drone_layers_and_detune_beat() {
  // detune makes the two oscillators beat: the short-time level moves; without detune it is steady
  auto wobble = [](int det) {
    Params p = quiet(); p.drone = 10; p.root = 9; p.L[0] = {0, 0, (uint8_t)det, 10};
    auto e = mk(p); auto v = run(*e, FS * 4);
    double lo = 1e9, hi = 0;
    for (int s = FS; s + 640 <= FS * 4; s += 640) { double r = rms(v, s, s + 640); lo = std::min(lo, r); hi = std::max(hi, r); }
    return hi / std::max(lo, 1e-6);
  };
  double w0 = wobble(0), w20 = wobble(20);
  printf("level spread: detune 0 -> x%.2f, detune 20c -> x%.2f\n", w0, w20);
  TEST_ASSERT_TRUE(w0 < 1.15);
  TEST_ASSERT_TRUE(w20 > 2.0);
  // more layers = more sound, a layer at level 0 adds nothing
  Params p = quiet(); p.drone = 10; p.L[0] = {0, -1, 6, 10};
  auto e1 = mk(p); e1->setVol(5); double r1 = rms(run(*e1, FS * 3), FS, FS * 3);
  p.L[1] = {7, -1, 8, 10}; p.L[2] = {12, -1, 10, 0};
  auto e2 = mk(p); e2->setVol(5); double r2 = rms(run(*e2, FS * 3), FS, FS * 3);
  printf("one layer %.3f, two layers %.3f\n", r1, r2);
  TEST_ASSERT_TRUE(r2 > r1 * 1.2);
  TEST_ASSERT_EQUAL(2, e2->layersOn());
  p.drone = 0; auto e3 = mk(p); TEST_ASSERT_EQUAL(0, e3->layersOn());
  TEST_ASSERT_EQUAL(0, (int)(rms(run(*e3, FS * 2), FS, FS * 2) * 32000));
}
void test_waves_differ_saw_has_harmonics() {
  double h[NWAVES];
  for (int w = 0; w < NWAVES; w++) {
    Params p = quiet(); p.drone = 10; p.root = 9; p.L[0] = {0, -1, 0, 10}; p.wave = (uint8_t)w;   // A2 = 110 Hz
    auto e = mk(p); auto v = run(*e, FS * 3);
    h[w] = db(bandPower(v, FS, 437.5) / bandPower(v, FS, 109.375));   // 4th harmonic vs fundamental (nearest bins)
    printf("wave %d: 4th harmonic %+.1f dB\n", w, h[w]);
  }
  TEST_ASSERT_TRUE(h[0] < -30);    // sine: nothing up there
  TEST_ASSERT_TRUE(h[2] > -20);    // saw: harmonics at about -12 dB
  TEST_ASSERT_TRUE(h[2] > h[1] + 5);
}
void test_pitch_glides_on_change() {
  Params p = quiet(); p.drone = 10; p.root = 9; p.L[0] = {0, 0, 0, 10};
  auto e = mk(p); auto v = run(*e, FS * 2);
  e->p.L[0].semi = 12;   // an octave up: the pitch glides, the wave never jumps
  auto w = run(*e, FS * 5 / 2);
  TEST_ASSERT_TRUE(maxStep(w, 0, FS / 2) < 3000);
  double f = zcHz(w, FS * 3 / 2, FS * 5 / 2);
  TEST_ASSERT_TRUE(fabs(1200 * log2(f / 440.0)) < 6.0);
  (void)v;
}

// ------------------------------------------------------------------ filter and motion
void test_filter_cutoff_and_resonance() {
  Params p = quiet(); p.white = 10;
  p.cut = 6;  auto lo = mk(p); auto vl = run(*lo, FS * 4);     // ~300 Hz
  p.cut = CUT_MAX; auto hi = mk(p); auto vh = run(*hi, FS * 4);
  double drop = db(bandPower(vh, FS, 4000.0) / bandPower(vl, FS, 4000.0));
  printf("cutoff %.0f Hz vs %.0f Hz: 4 kHz is %.1f dB lower\n", cutoffHz(6), cutoffHz(CUT_MAX), drop);
  TEST_ASSERT_TRUE(drop > 40);
  // resonance lifts the band at the cutoff (1 kHz) against the band an octave lower
  p.cut = 10; p.reso = 0; auto r0 = mk(p); auto v0 = run(*r0, FS * 4);
  p.reso = 10; auto r1 = mk(p); auto v1 = run(*r1, FS * 4);
  double fc = cutoffHz(10);
  double peak0 = db(bandPower(v0, FS, 15.625 * round(fc / 15.625)) / bandPower(v0, FS, 15.625 * round(fc / 2 / 15.625)));
  double peak1 = db(bandPower(v1, FS, 15.625 * round(fc / 15.625)) / bandPower(v1, FS, 15.625 * round(fc / 2 / 15.625)));
  printf("resonance at %.0f Hz: %+.1f dB (reso 0) -> %+.1f dB (reso 10)\n", fc, peak0, peak1);
  TEST_ASSERT_TRUE(peak1 > peak0 + 10);
}
void test_filter_stable_everywhere() {
  for (int c = 0; c <= CUT_MAX; c += 2) for (int r = 0; r <= 10; r += 5) {
    Params p = quiet(); p.white = 10; p.brown = 10; p.drone = 10; p.L[0] = {0, -2, 20, 10}; p.wave = 2; p.cut = (uint8_t)c; p.reso = (uint8_t)r; p.lfoDepth = 10; p.lfoRate = 10;
    auto e = mk(p); auto v = run(*e, FS * 2);
    TEST_ASSERT_TRUE(std::isfinite(e->flt.ic1) && std::isfinite(e->flt.ic2));
    for (auto s : v) TEST_ASSERT_TRUE(abs((int)s) <= 32000);
  }
}
void test_lfo_moves_cutoff() {
  Params p = quiet(); p.white = 10; p.cut = 10; p.lfoRate = 10; p.lfoDepth = 10;   // 3.3 s period, +-2 octaves
  auto e = mk(p);
  double lo = 1e9, hi = 0; int16_t buf[CHUNK];
  for (int i = 0; i < FS * 5; i += CHUNK) { e->render(buf, CHUNK); if (i > FS / 2) { lo = std::min(lo, (double)e->cutNow); hi = std::max(hi, (double)e->cutNow); } }
  printf("cutoff moves %.0f .. %.0f Hz\n", lo, hi);
  TEST_ASSERT_TRUE(hi / lo > 10);   // close to 16 (4 octaves)
  p.lfoDepth = 0; auto f = mk(p); lo = 1e9; hi = 0;
  for (int i = 0; i < FS * 5; i += CHUNK) { f->render(buf, CHUNK); if (i > FS) { lo = std::min(lo, (double)f->cutNow); hi = std::max(hi, (double)f->cutNow); } }
  TEST_ASSERT_TRUE(hi / lo < 1.01);
}
void test_swell_period_and_depth() {
  Params p = quiet(); p.brown = 10; p.swRate = 10; p.swDepth = 10;   // period 3.33 s, dips to 20 %
  auto e = mk(p); auto v = run(*e, FS * 12);
  // short-time level, 100 ms windows
  std::vector<double> lv; for (int s = FS; s + 3200 <= (int)v.size(); s += 3200) lv.push_back(rms(v, s, s + 3200));
  double lo = *std::min_element(lv.begin(), lv.end()), hi = *std::max_element(lv.begin(), lv.end());
  printf("swell: level %.3f .. %.3f\n", lo, hi);
  TEST_ASSERT_TRUE(hi / lo > 2.5);
  // the period: distance between the two highest maxima of a smoothed level ~ 3.33 s
  std::vector<double> sm(lv.size());
  for (size_t i = 0; i < lv.size(); i++) { double s = 0; int n = 0; for (int k = -3; k <= 3; k++) if (i + k < lv.size()) { s += lv[i + k]; n++; } sm[i] = s / n; }
  std::vector<int> peaks;
  for (size_t i = 3; i + 3 < sm.size(); i++) if (sm[i] >= sm[i - 1] && sm[i] > sm[i + 1] && sm[i] > (lo + hi) / 2) { if (peaks.empty() || (int)i - peaks.back() > 10) peaks.push_back((int)i); }
  TEST_ASSERT_TRUE(peaks.size() >= 2);
  double per = (peaks.back() - peaks.front()) * 0.1 / (peaks.size() - 1);
  printf("swell period %.2f s (want %.2f)\n", per, lfoPeriod(10));
  TEST_ASSERT_TRUE(fabs(per - lfoPeriod(10)) < 0.5);
}

// ------------------------------------------------------------------ play / stop / volume
void test_start_stop_no_clicks() {
  Params p = preset(3).p;
  auto e = mk(p, false); auto v = run(*e, FS / 2);
  TEST_ASSERT_EQUAL(0, (int)(rms(v, 0, FS / 2) * 32000));   // stopped = silent
  TEST_ASSERT_TRUE(e->silent());
  e->setPlaying(true); auto a = run(*e, FS * 2);
  // the gate opens over ~250 ms: the first 5 ms are much quieter than the steady sound, no jump on the first sample
  TEST_ASSERT_TRUE(rms(a, 0, 160) < rms(a, FS, FS * 2) * 0.2);
  TEST_ASSERT_TRUE(abs((int)a[0]) < 500);
  e->setPlaying(false); auto b = run(*e, FS * 3);
  // no cut-off: the first 5 ms after stop still carry most of the sound; a 250 ms fade, so 0.75..1 s is down to a few %
  double steady = rms(a, FS, FS * 2);
  printf("stop: steady %.3f, first 5 ms %.3f, 0.75..1 s %.5f\n", steady, rms(b, 0, 160), rms(b, FS * 3 / 4, FS));
  TEST_ASSERT_TRUE(rms(b, 0, 160) > steady * 0.5);
  TEST_ASSERT_TRUE(rms(b, FS * 3 / 4, FS) < steady * 0.08);
  TEST_ASSERT_TRUE(rms(b, FS * 5 / 2, FS * 3) < 1e-4);   // the gate closes completely after ~2.3 s (-80 dB)
  TEST_ASSERT_TRUE(e->silent());
}
void test_volume() {
  Params p = quiet(); p.pink = 10;
  double r[3]; const int vols[3] = {10, 5, 0};
  for (int i = 0; i < 3; i++) { auto e = mk(p); e->setVol(vols[i]); r[i] = rms(run(*e, FS * 2), FS, FS * 2); }
  TEST_ASSERT_TRUE(r[1] < r[0] * 0.5 && r[1] > r[0] * 0.2);
  TEST_ASSERT_TRUE(r[2] < 1e-4);
  Engine e; e.setVol(99); TEST_ASSERT_EQUAL(10, e.vol); e.setVol(-4); TEST_ASSERT_EQUAL(0, e.vol);
}
void test_presets_sound_and_headroom() {
  for (int i = 0; i < NPRESETS; i++) {
    Engine e; e.setPreset(i); e.setPlaying(true); e.vol = 10;
    auto v = run(e, FS * 6);
    double r = rms(v, FS * 2, FS * 6); int pk = 0; for (auto s : v) pk = std::max(pk, abs((int)s));
    printf("%-10s rms %.3f peak %.3f\n", preset(i).en, r, pk / 32000.0);
    TEST_ASSERT_TRUE(r > 0.08 && r < 0.6);
    TEST_ASSERT_TRUE(pk <= 32000);
  }
  // everything at maximum: still bounded by the soft clip, finite
  Params p = quiet(); p.white = p.pink = p.brown = p.drone = 10; for (auto& l : p.L) l = {0, -2, 40, 10}; p.reso = 10; p.cut = 8; p.wave = 2;
  auto e = mk(p); auto v = run(*e, FS * 3);
  for (auto s : v) TEST_ASSERT_TRUE(abs((int)s) <= 32000);
}
void test_preset_change_is_smooth() {
  Engine e; e.setPreset(0); e.setPlaying(true); e.vol = 10; run(e, FS * 2);
  int before = 0; { auto v = run(e, FS); before = maxStep(v, 0, FS); }
  e.setPreset(3); auto v = run(e, FS / 2);
  printf("max step: steady %d, at a preset change %d\n", before, maxStep(v, 0, FS / 2));
  TEST_ASSERT_TRUE(maxStep(v, 0, FS / 2) < std::max(before * 2, 8000));
}

// ------------------------------------------------------------------ sleep timer
void test_timer_cycle_and_start() {
  Engine e; TEST_ASSERT_FALSE(e.playing);
  e.cycleTimer(); TEST_ASSERT_EQUAL(1, e.timerIdx); TEST_ASSERT_TRUE(e.playing); TEST_ASSERT_EQUAL_UINT32(15u * 60 * FS, e.timerLeft);
  e.cycleTimer(); TEST_ASSERT_EQUAL_UINT32(30u * 60 * FS, e.timerLeft);
  e.cycleTimer(); TEST_ASSERT_EQUAL_UINT32(60u * 60 * FS, e.timerLeft); TEST_ASSERT_EQUAL(3600u, e.timerSecondsLeft());
  e.cycleTimer(); TEST_ASSERT_EQUAL(0, e.timerIdx); TEST_ASSERT_EQUAL(1.0f, e.timerGain());
  // the timer counts only while playing
  e.setTimer(1); e.setPlaying(false); uint32_t left = e.timerLeft; run(e, FS); TEST_ASSERT_EQUAL_UINT32(left, e.timerLeft);
  e.setPlaying(true); run(e, FS); TEST_ASSERT_EQUAL_UINT32(left - FS, e.timerLeft);
}
void test_timer_fades_and_stops() {
  Engine e; e.setPreset(0); e.vol = 10; e.setTimer(1);
  run(e, FS * 2);
  TEST_ASSERT_EQUAL(1.0f, e.timerGain());
  // jump to 10 s before the fade: the last 3 minutes get quieter step by step, then the sound stops
  e.timerLeft = FADE_SAMPLES + 10 * FS;
  std::vector<double> perSec;
  int16_t buf[CHUNK];
  int secs = 0;
  while (e.playing && secs < 400) {
    double s = 0; for (int i = 0; i < FS; i += CHUNK) { e.render(buf, CHUNK); for (int k = 0; k < CHUNK; k++) s += (double)buf[k] * buf[k]; }
    perSec.push_back(sqrt(s / FS) / 32000.0); secs++;
  }
  printf("fade: %d s of sound, level %.3f -> %.3f (at -60 s %.4f, at -10 s %.5f)\n", secs, perSec[0], perSec.back(), perSec[perSec.size() - 60], perSec[perSec.size() - 10]);
  TEST_ASSERT_FALSE(e.playing);
  TEST_ASSERT_TRUE(e.slept);
  TEST_ASSERT_EQUAL(0, e.timerIdx);
  TEST_ASSERT_TRUE(secs >= 189 && secs <= 191);
  // 30 s averages fall every time (the swell moves the level inside one average less than the fade does)
  double prev = 1e9;
  for (int s = 10; s + 30 <= secs; s += 30) {
    double a = 0; for (int k = s; k < s + 30; k++) a += perSec[k]; a /= 30;
    TEST_ASSERT_TRUE(a < prev); prev = a;
  }
  TEST_ASSERT_TRUE(perSec[perSec.size() - 5] < perSec[0] * 0.01);   // the last seconds are near silence
  auto after = run(e, FS);
  TEST_ASSERT_TRUE(rms(after, 0, FS) < 1e-4);
  // halfway through the fade the gain is a quarter (squared curve)
  Engine f; f.setTimer(1); f.timerLeft = FADE_SAMPLES / 2; TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.25f, f.timerGain());
}
void test_full_15_minute_timer() {
  // real time, sample by sample: 15 minutes of OCEAN end exactly at 15:00
  Engine e; e.setPreset(0); e.setTimer(1);
  int16_t buf[CHUNK]; uint64_t n = 0;
  while (e.playing && n < (uint64_t)16 * 60 * FS) { e.render(buf, CHUNK); n += CHUNK; }
  printf("15 min timer: stopped after %.3f s\n", (double)n / FS);
  TEST_ASSERT_FALSE(e.playing);
  TEST_ASSERT_TRUE(fabs((double)n / FS - 900.0) < 0.01);
}

// ------------------------------------------------------------------ app
static Input key(char c) { Input i; i.ch = c; i.any = true; return i; }
void test_app_keys() {
  Engine e; App a(e); uint32_t t = 1000;
  Input sp; sp.space = sp.any = true;
  a.update(sp, t += 10); TEST_ASSERT_TRUE(e.playing);
  a.update(sp, t += 10); TEST_ASSERT_FALSE(e.playing);
  a.update(key('4'), t += 10); TEST_ASSERT_EQUAL(3, e.presetId); TEST_ASSERT_TRUE(e.playing); TEST_ASSERT_TRUE(a.dirty);
  a.update(key('9'), t += 10); TEST_ASSERT_EQUAL(3, e.presetId);   // no preset 9
  a.update(key('t'), t += 10); TEST_ASSERT_EQUAL(1, e.timerIdx);
  a.update(key('-'), t += 10); TEST_ASSERT_EQUAL(6, e.vol);
  a.update(key('='), t += 10); a.update(key('='), t += 10); TEST_ASSERT_EQUAL(8, e.vol);
  a.update(key('l'), t += 10); TEST_ASSERT_EQUAL(0, a.lang);
  Input del; del.del = del.any = true; a.update(del, t += 10); TEST_ASSERT_FALSE(e.playing);
  // pages and rows
  Input tab; tab.tab = tab.any = true;
  a.update(tab, t += 10); TEST_ASSERT_EQUAL(DRONE, a.page);
  a.update(tab, t += 10); TEST_ASSERT_EQUAL(MOTION, a.page);
  a.update(tab, t += 10); TEST_ASSERT_EQUAL(MIX, a.page);
  Input up; up.up = up.any = true; Input dn_; dn_.down = dn_.any = true;
  a.update(up, t += 10); TEST_ASSERT_EQUAL(MIX_ROWS - 1, a.row);
  a.update(dn_, t += 10); TEST_ASSERT_EQUAL(0, a.row);
  Input bk; bk.back = bk.any = true;
  a.update(tab, t += 10); a.update(bk, t += 10); TEST_ASSERT_EQUAL(MIX, a.page);   // ` goes back to the mix page
}
void test_app_editing() {
  Engine e; e.setPreset(1); App a(e); uint32_t t = 1000;
  Input rt; rt.right = rt.any = true; Input lf; lf.left = lf.any = true; Input dn_; dn_.down = dn_.any = true; Input ok; ok.ok = ok.any = true;
  Input tab; tab.tab = tab.any = true;
  // mix: white up, then clamp at 10
  int w = e.p.white; a.update(rt, t += 10); TEST_ASSERT_EQUAL(w + 1, e.p.white);
  for (int i = 0; i < 20; i++) a.update(rt, t += 10);
  TEST_ASSERT_EQUAL(10, e.p.white);
  for (int i = 0; i < 20; i++) a.update(lf, t += 10);
  TEST_ASSERT_EQUAL(0, e.p.white);
  // timer row: Enter / arrows choose the time
  for (int i = 0; i < 5; i++) a.update(dn_, t += 10);
  TEST_ASSERT_EQUAL(5, a.row);
  a.update(ok, t += 10); TEST_ASSERT_EQUAL(1, e.timerIdx); TEST_ASSERT_TRUE(e.playing);
  a.update(rt, t += 10); TEST_ASSERT_EQUAL(2, e.timerIdx);
  // drone page: root wraps, Enter walks the columns, a layer level brings the drone bus up
  a.update(tab, t += 10);
  e.p.root = 11; a.update(rt, t += 10); TEST_ASSERT_EQUAL(0, e.p.root);
  a.update(dn_, t += 10); TEST_ASSERT_EQUAL(1, a.row);
  TEST_ASSERT_EQUAL(0, a.colSel);
  for (int i = 0; i < 20; i++) a.update(rt, t += 10);
  TEST_ASSERT_EQUAL(12, e.p.L[0].semi);
  a.update(ok, t += 10); TEST_ASSERT_EQUAL(1, a.colSel);
  for (int i = 0; i < 5; i++) a.update(lf, t += 10);
  TEST_ASSERT_EQUAL(-2, e.p.L[0].oct);
  a.update(ok, t += 10); a.update(rt, t += 10); TEST_ASSERT_EQUAL(8, e.p.L[0].det);   // 6 + 2 cents
  a.update(ok, t += 10); e.p.drone = 0; e.p.L[0].lvl = 0; a.update(rt, t += 10);
  TEST_ASSERT_EQUAL(1, e.p.L[0].lvl); TEST_ASSERT_TRUE(e.p.drone > 0);
  a.update(ok, t += 10); TEST_ASSERT_EQUAL(0, a.colSel);
  // motion page: Enter steps up, wave wraps, language row
  a.update(tab, t += 10); TEST_ASSERT_EQUAL(MOTION, a.page);
  int c = e.p.cut; a.update(ok, t += 10); TEST_ASSERT_EQUAL(c + 1, e.p.cut);
  for (int i = 0; i < 6; i++) a.update(dn_, t += 10);
  e.p.wave = 2; a.update(rt, t += 10); TEST_ASSERT_EQUAL(0, e.p.wave);
  a.update(dn_, t += 10); int lang = a.lang; a.update(rt, t += 10); TEST_ASSERT_EQUAL(1 - lang, a.lang);
  TEST_ASSERT_TRUE(validParams(e.p));
}
void test_app_slept_and_dim() {
  Engine e; App a(e); e.slept = true;
  Input sp; sp.space = sp.any = true;
  a.update(sp, 5000); TEST_ASSERT_FALSE(e.slept); TEST_ASSERT_FALSE(e.playing);   // first key only clears the message
  a.update(sp, 5100); TEST_ASSERT_TRUE(e.playing);
  TEST_ASSERT_FALSE(a.wantDim(60000));     // no timer: never dims
  e.setTimer(1); a.update(Input(), 70000);
  TEST_ASSERT_TRUE(a.wantDim(70000));
  a.update(key('x'), 70100); TEST_ASSERT_FALSE(a.wantDim(71000));
  TEST_ASSERT_TRUE(a.wantDim(91000));
}
void test_settings_roundtrip_and_garbage() {
  Engine e; App a(e);
  e.setPreset(4); e.p.L[3] = {11, 1, 40, 2}; e.p.cut = 3; e.vol = 4; a.lang = 0;
  Saved s = a.pack();
  Engine e2; App b(e2);
  TEST_ASSERT_TRUE(b.restore(&s));
  TEST_ASSERT_EQUAL(0, memcmp(&e.p, &e2.p, sizeof(Params)));
  TEST_ASSERT_EQUAL(4, e2.presetId); TEST_ASSERT_EQUAL(4, e2.vol); TEST_ASSERT_EQUAL(0, b.lang);
  TEST_ASSERT_FALSE(e2.playing);   // never starts by itself
  // damaged blobs are ignored and the defaults stay
  Engine e3; App c(e3); Params def = e3.p;
  TEST_ASSERT_FALSE(c.restore(nullptr));
  Saved bad = s; bad.magic = 0; TEST_ASSERT_FALSE(c.restore(&bad));
  bad = s; bad.ver = 9; TEST_ASSERT_FALSE(c.restore(&bad));
  bad = s; bad.p.L[1].oct = 5; TEST_ASSERT_FALSE(c.restore(&bad));
  bad = s; bad.vol = 11; TEST_ASSERT_FALSE(c.restore(&bad));
  bad = s; bad.preset = NPRESETS; TEST_ASSERT_FALSE(c.restore(&bad));
  srand(7);
  for (int k = 0; k < 2000; k++) { Saved r; uint8_t* q = (uint8_t*)&r; for (size_t i = 0; i < sizeof r; i++) q[i] = (uint8_t)rand(); r.magic = SAVED_MAGIC; r.ver = SAVED_VER; if (c.restore(&r)) TEST_ASSERT_TRUE(validParams(e3.p)); }
  (void)def;
}

// ------------------------------------------------------------------ screens
struct BoundsGfx : gx::Gfx {
  int bad = 0, cmds = 0, texts = 0, maxRight = 0;
  void chk(int x, int y, int w, int h) { cmds++; if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) bad++; if (x + w > maxRight) maxRight = x + w; }
  void clear(uint16_t) override { cmds++; }
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int x0, int y0, int x1, int y1, uint16_t) override { chk(std::min(x0, x1), std::min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t) override {
    int a = std::min({x0, x1, x2}), b = std::min({y0, y1, y2}); chk(a, b, std::max({x0, x1, x2}) - a + 1, std::max({y0, y1, y2}) - b + 1);
  }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { texts++; chk(x, y, textW(s, size), 8 * size); }
};

void test_screens_fit_every_state() {
  int n = 0;
  for (int lang = 0; lang < 2; lang++) for (int pr = 0; pr < NPRESETS; pr++) for (int page = 0; page < NPAGES; page++) for (int timer = 0; timer < NTIMERS; timer++) {
    Engine e; App a(e); a.lang = lang; e.setPreset(pr); a.page = page;
    if (timer) e.setTimer(timer); else e.setPlaying(pr & 1);
    run(e, CHUNK * 20);
    int rows = a.rows();
    for (int r = 0; r < rows; r++) for (int c = 0; c < (page == DRONE ? DRONE_COLS : 1); c++) {
      a.row = r; a.colSel = c;
      cyrMissing() = 0;
      BoundsGfx g; a.draw(g); n++;
      if (g.bad) printf("out of bounds: lang %d preset %d page %d row %d col %d right edge %d\n", lang, pr, page, r, c, g.maxRight);
      TEST_ASSERT_EQUAL(0, g.bad);
      TEST_ASSERT_EQUAL(0, cyrMissing());
      TEST_ASSERT_TRUE(g.cmds > 30);
    }
  }
  // extremes of every value
  Engine e; App a(e); e.p.root = 1; for (auto& l : e.p.L) l = {12, -2, 40, 10}; e.p.cut = CUT_MAX; e.p.lfoRate = 0; e.p.swRate = 0;
  for (int lang = 0; lang < 2; lang++) for (int page = 0; page < NPAGES; page++) { a.lang = lang; a.page = page; BoundsGfx g; a.draw(g); TEST_ASSERT_EQUAL(0, g.bad); }
  e.slept = true; for (int lang = 0; lang < 2; lang++) { a.lang = lang; cyrMissing() = 0; BoundsGfx g; a.draw(g); TEST_ASSERT_EQUAL(0, g.bad); TEST_ASSERT_EQUAL(0, cyrMissing()); }
  printf("%d screens checked\n", n);
}
void test_texts_languages() {
  for (int w = 0; w < NWAVES; w++) { TEST_ASSERT_TRUE(ascii(waveName(w, 1))); TEST_ASSERT_FALSE(ascii(waveName(w, 0))); }
  Engine e; App a(e);
  for (int page = 0; page < NPAGES; page++) {
    a.page = page;
    cyrDrawn() = 0; a.lang = 0; { BoundsGfx g; a.draw(g); } TEST_ASSERT_TRUE(cyrDrawn() > 15);
    cyrDrawn() = 0; a.lang = 1; { BoundsGfx g; a.draw(g); } TEST_ASSERT_EQUAL(0, cyrDrawn());
  }
}

// ------------------------------------------------------------------ determinism and speed
void test_deterministic_and_chunk_independent() {
  Engine a, b; a.setPreset(2); b.setPreset(2); a.setPlaying(true); b.setPlaying(true);
  std::vector<int16_t> va(FS * 2), vb(FS * 2);
  for (int i = 0; i < FS * 2; i += CHUNK) a.render(&va[i], CHUNK);
  for (int i = 0; i < FS * 2;) { int c = std::min(37, FS * 2 - i); b.render(&vb[i], c); i += c; }
  TEST_ASSERT_EQUAL(0, memcmp(va.data(), vb.data(), va.size() * 2));
}
void test_render_speed() {
  Params p = quiet(); p.white = p.pink = p.brown = p.drone = 10; for (auto& l : p.L) l = {7, -1, 20, 10}; p.wave = 2; p.lfoDepth = 10; p.swDepth = 10;
  auto e = mk(p);
  auto t0 = std::chrono::steady_clock::now();
  run(*e, FS * 10);
  double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  printf("10 s of the heaviest setting rendered in %.1f ms on the host\n", ms);
  TEST_ASSERT_TRUE(ms < 2000);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_presets_sane);
  RUN_TEST(test_mappings);
  RUN_TEST(test_noise_colours_slopes);
  RUN_TEST(test_noise_levels_balanced);
  RUN_TEST(test_drone_pitch);
  RUN_TEST(test_drone_layers_and_detune_beat);
  RUN_TEST(test_waves_differ_saw_has_harmonics);
  RUN_TEST(test_pitch_glides_on_change);
  RUN_TEST(test_filter_cutoff_and_resonance);
  RUN_TEST(test_filter_stable_everywhere);
  RUN_TEST(test_lfo_moves_cutoff);
  RUN_TEST(test_swell_period_and_depth);
  RUN_TEST(test_start_stop_no_clicks);
  RUN_TEST(test_volume);
  RUN_TEST(test_presets_sound_and_headroom);
  RUN_TEST(test_preset_change_is_smooth);
  RUN_TEST(test_timer_cycle_and_start);
  RUN_TEST(test_timer_fades_and_stops);
  RUN_TEST(test_full_15_minute_timer);
  RUN_TEST(test_app_keys);
  RUN_TEST(test_app_editing);
  RUN_TEST(test_app_slept_and_dim);
  RUN_TEST(test_settings_roundtrip_and_garbage);
  RUN_TEST(test_screens_fit_every_state);
  RUN_TEST(test_texts_languages);
  RUN_TEST(test_deterministic_and_chunk_independent);
  RUN_TEST(test_render_speed);
  return UNITY_END();
}
