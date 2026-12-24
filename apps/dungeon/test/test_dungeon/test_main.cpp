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
using namespace dg;

void setUp() {}
void tearDown() {}

static bool ascii(const char* s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return false; return true; }

// ------------------------------------------------------------------ helpers
static std::unique_ptr<Engine> mk() {
  std::unique_ptr<Engine> e(new Engine());
  e->rev = 0; e->echoLvl = 0; e->dark = 0; e->drone = DR_OFF; e->applyDrone();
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
static double goertzel(const std::vector<int16_t>& v, int a, int b, double hz) {
  double w = 2 * M_PI * hz / FS, cs = 2 * cos(w), s1 = 0, s2 = 0;
  for (int i = a; i < b; i++) { double s = v[i] + cs * s1 - s2; s2 = s1; s1 = s; }
  return (s1 * s1 + s2 * s2 - cs * s1 * s2) / ((double)(b - a) * (b - a));
}
static double energy(const std::vector<int16_t>& v, int a, int b) {
  double s = 0; for (int i = a; i < b && i < (int)v.size(); i++) s += (double)v[i] * v[i]; return s / (b - a);
}
static int maxAbs(const std::vector<int16_t>& v, int a = 0, int b = -1) {
  if (b < 0) b = (int)v.size(); int m = 0; for (int i = a; i < b; i++) m = std::max(m, abs((int)v[i])); return m;
}
static int maxStep(const std::vector<int16_t>& v, int a, int b) {
  int m = 0; for (int i = std::max(a, 1); i < b; i++) m = std::max(m, abs((int)v[i] - (int)v[i - 1])); return m;
}
static uint32_t hashOf(const std::vector<int16_t>& v) { uint32_t h = 2166136261u; for (auto s : v) { h ^= (uint16_t)s; h *= 16777619u; } return h; }

// ------------------------------------------------------------------ data
void test_presets_sane() {
  TEST_ASSERT_EQUAL(8, NPRESETS);
  for (int i = 0; i < NPRESETS; i++) {
    const Preset& p = preset(i);
    TEST_ASSERT_TRUE(ascii(p.en)); TEST_ASSERT_FALSE(ascii(p.ru));
    TEST_ASSERT_TRUE(tw(p.en, 2) <= 140); TEST_ASSERT_TRUE(tw(p.ru, 2) <= 140);
    TEST_ASSERT_TRUE(p.cr > 0 && p.mr > 0 && p.idx0 >= 0 && p.idx1 >= 0 && p.idx0 + p.idx1 <= 6.0f);
    TEST_ASSERT_TRUE(p.fb >= 0 && p.fb < 0.8f);
    TEST_ASSERT_TRUE(p.att >= 0 && p.att < 2 && p.rel > 0.1f && p.rel < 4 && p.sus >= 0 && p.sus <= 1);
    TEST_ASSERT_TRUE(p.level > 0 && p.level <= 0.6f);
    for (int j = i + 1; j < NPRESETS; j++) TEST_ASSERT_TRUE(strcmp(p.en, preset(j).en) != 0);
  }
  TEST_ASSERT_EQUAL_PTR(&preset(0), &preset(-3));        // out of range is clamped, not a crash
  TEST_ASSERT_EQUAL_PTR(&preset(NPRESETS - 1), &preset(99));
}
void test_scales_sane() {
  TEST_ASSERT_TRUE(NSCALES >= 8);
  for (int i = 0; i < NSCALES; i++) {
    const Scale& s = scale(i);
    TEST_ASSERT_EQUAL(0, s.st[0]);
    for (int k = 1; k < 7; k++) TEST_ASSERT_TRUE(s.st[k] > s.st[k - 1] && s.st[k] < 12);
    TEST_ASSERT_TRUE(ascii(s.en)); TEST_ASSERT_FALSE(ascii(s.ru));
    TEST_ASSERT_TRUE(tw(s.en, 1) <= 110); TEST_ASSERT_TRUE(tw(s.ru, 1) <= 110);
    // every scale is dark: a minor third or a flat second above the root
    TEST_ASSERT_TRUE(s.st[1] == 1 || s.st[2] == 3 || s.st[2] == 4);
  }
  // the three dungeon scales named by their steps
  TEST_ASSERT_EQUAL_INT8(4, scale(2).st[2]); TEST_ASSERT_EQUAL_INT8(1, scale(2).st[1]);   // phrygian dominant
  TEST_ASSERT_EQUAL_INT8(6, scale(4).st[3]); TEST_ASSERT_EQUAL_INT8(11, scale(4).st[6]);  // hungarian minor
}
void test_key_map() {
  bool seen[NKEYS] = {};
  const char* all = "zxcvbnmasdfghjklqwertyuiop";
  TEST_ASSERT_EQUAL(26, (int)strlen(all));
  for (int i = 0; i < 26; i++) {
    int p = keyPos(all[i]);
    TEST_ASSERT_EQUAL(i, p);
    TEST_ASSERT_FALSE(seen[p]); seen[p] = true;
    TEST_ASSERT_EQUAL(all[i], posKey(p));
    TEST_ASSERT_EQUAL(p, keyPos((char)(all[i] - 32)));   // Shift / caps
  }
  for (char c : std::string("1234567890-=[]\\;',./ `")) TEST_ASSERT_EQUAL(-1, keyPos(c));
  TEST_ASSERT_EQUAL(0, posDegree(0)); TEST_ASSERT_EQUAL(6, posDegree(6));
  TEST_ASSERT_EQUAL(7, posDegree(7)); TEST_ASSERT_EQUAL(15, posDegree(15));
  TEST_ASSERT_EQUAL(14, posDegree(16)); TEST_ASSERT_EQUAL(23, posDegree(25));
}
void test_midi_mapping() {
  auto e = mk();                        // default: D natural minor, octave 0
  TEST_ASSERT_EQUAL(50, e->degreeMidi(0));    // D3
  TEST_ASSERT_EQUAL(53, e->degreeMidi(2));    // F
  TEST_ASSERT_EQUAL(62, e->degreeMidi(7));    // D4
  TEST_ASSERT_EQUAL(74, e->degreeMidi(14));   // D5
  e->setOct(1); TEST_ASSERT_EQUAL(62, e->degreeMidi(0));
  e->setOct(5); TEST_ASSERT_EQUAL(1, e->oct);
  e->setOct(-9); TEST_ASSERT_EQUAL(-1, e->oct);
  e->setOct(0); e->setRoot(9); TEST_ASSERT_EQUAL(57, e->degreeMidi(0));   // A
  e->setRoot(-1); TEST_ASSERT_EQUAL(11, e->root);
  e->setRoot(14); TEST_ASSERT_EQUAL(2, e->root);
  e->setRoot(2);
  e->setScale(2); TEST_ASSERT_EQUAL(51, e->degreeMidi(1)); TEST_ASSERT_EQUAL(54, e->degreeMidi(2));   // phrygian dominant: D Eb F#
  e->setScale(-1); TEST_ASSERT_EQUAL(NSCALES - 1, e->scaleId);
  e->setScale(NSCALES); TEST_ASSERT_EQUAL(0, e->scaleId);
  // every key of every scale stays in the scale and in the audible range
  for (int s = 0; s < NSCALES; s++) for (int r = 0; r < 12; r++) for (int o = -1; o <= 1; o++) {
    e->setScale(s); e->setRoot(r); e->setOct(o);
    for (int p = 0; p < NKEYS; p++) {
      int m = e->degreeMidi(posDegree(p)); int pc = ((m - r) % 12 + 12) % 12;
      bool in = false; for (int k = 0; k < 7; k++) if (scale(s).st[k] == pc) in = true;
      TEST_ASSERT_TRUE(in);
      TEST_ASSERT_TRUE(m >= 36 && m <= 120);
    }
  }
}
void test_chord_notes() {
  auto e = mk();
  int n[4];
  e->setChord(CH_OFF);   TEST_ASSERT_EQUAL(1, e->keyNotes(0, n)); TEST_ASSERT_EQUAL(50, n[0]);
  e->setChord(CH_POWER); TEST_ASSERT_EQUAL(3, e->keyNotes(0, n)); TEST_ASSERT_EQUAL(50, n[0]); TEST_ASSERT_EQUAL(57, n[1]); TEST_ASSERT_EQUAL(62, n[2]);
  e->setChord(CH_TRIAD); TEST_ASSERT_EQUAL(3, e->keyNotes(0, n)); TEST_ASSERT_EQUAL(50, n[0]); TEST_ASSERT_EQUAL(53, n[1]); TEST_ASSERT_EQUAL(57, n[2]);   // D minor
  e->setChord(CH_SEVENTH); TEST_ASSERT_EQUAL(4, e->keyNotes(0, n)); TEST_ASSERT_EQUAL(60, n[3]);   // C
  TEST_ASSERT_EQUAL(4, e->chordCount());
  e->setChord(-1); TEST_ASSERT_EQUAL(CH_SEVENTH, e->chord);
  e->setChord(NCHORDS); TEST_ASSERT_EQUAL(CH_OFF, e->chord);
}

// ------------------------------------------------------------------ sound
void test_pitch_accuracy() {
  // fundamental of the rendered audio, preset without vibrato, several keys: the peak sits within 6 cents
  const int presets[2] = {2, 4};   // (the bell is inharmonic on purpose: it has no clean fundamental to measure)
  const int keys[4] = {0, 7, 12, 22};
  for (int pi = 0; pi < 2; pi++) for (int ki = 0; ki < 4; ki++) {
    auto e = mk(); e->setPreset(presets[pi]);
    int midi = e->degreeMidi(posDegree(keys[ki]));
    double f = 440.0 * pow(2.0, (midi - 69) / 12.0);
    e->press(keys[ki]);
    auto a = run(*e, FS / 2);
    double pc = goertzel(a, 4000, 12000, f), lo = goertzel(a, 4000, 12000, f * pow(2, -10.0 / 1200)), hi = goertzel(a, 4000, 12000, f * pow(2, 10.0 / 1200));
    if (!(pc > lo && pc > hi)) printf("preset %d key %d midi %d f %.2f: %g %g %g\n", presets[pi], keys[ki], midi, f, lo, pc, hi);
    TEST_ASSERT_TRUE(pc > lo && pc > hi);
    // and the octave above carries less than the note itself (it is the fundamental that was measured)
    TEST_ASSERT_TRUE(pc > goertzel(a, 4000, 12000, f * 1.5));
  }
}
void test_a440_exact() {
  // a scale where A is a degree: root A, natural minor: bottom row first key is A3 = 220 Hz, middle row A4 = 440 Hz
  auto e = mk(); e->setPreset(2); e->setRoot(9); e->setOct(1);   // A4 = 69 + ... degreeMidi(0) = 48+12+9 = 69
  TEST_ASSERT_EQUAL(69, e->degreeMidi(0));
  e->press(0);
  auto a = run(*e, FS);
  double f0 = goertzel(a, 6000, 30000, 440.0);
  for (double c : {-3.0, 3.0}) TEST_ASSERT_TRUE(f0 > 3 * goertzel(a, 6000, 30000, 440.0 * pow(2, c / 1200)));
  // zero crossing count (pure carrier at index 1.0 stays periodic at 440 Hz): within 0.2 %
  int zc = 0; for (int i = 6001; i < 30000; i++) if (a[i - 1] < 0 && a[i] >= 0) zc++;
  double hz = zc * (double)FS / 24000.0;
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 440.0f, (float)hz);
}
void test_envelope_no_clicks_and_ends_silent() {
  for (int pid = 0; pid < NPRESETS; pid++) {
    auto e = mk(); e->setPreset(pid);
    auto a = run(*e, 2000);                      // silence first
    TEST_ASSERT_EQUAL(0, maxAbs(a));
    e->press(7);
    auto b = run(*e, FS * 2);                   // press + sustain / decay
    e->release(7);
    auto c = run(*e, FS * 6);                   // release
    // a click would be a first sample (or a release end) far from zero: the envelope starts and ends at 0 and ramps
    TEST_ASSERT_TRUE(abs((int)b[0]) < 600);          // the first sample after the press is close to zero (the attack ramps in over >= 2 ms)
    int onset = maxStep(b, 0, 4000), rel = maxStep(c, 0, FS * 5);
    int endStep = maxStep(c, FS * 3, FS * 6);   // the cut at the end of the tail
    if (onset > 16000 || rel > 16000 || endStep > 40) printf("preset %d: onset %d release %d end %d\n", pid, onset, rel, endStep);
    TEST_ASSERT_TRUE(onset <= 16000);
    TEST_ASSERT_TRUE(rel <= 16000);
    TEST_ASSERT_TRUE(endStep <= 40);
    TEST_ASSERT_EQUAL(0, e->voicesOn());          // release is over: no voice is left sounding
    TEST_ASSERT_EQUAL(0, maxAbs(c, FS * 5, FS * 6));
  }
}
void test_attack_is_slow_for_pads_fast_for_plucks() {
  auto pad = mk(); pad->setPreset(3); pad->press(7); auto a = run(*pad, FS);
  auto lute = mk(); lute->setPreset(4); lute->press(7); auto b = run(*lute, FS * 3);
  TEST_ASSERT_TRUE(energy(a, 0, 1600) * 50 < energy(a, 24000, 25600));    // monks: first 50 ms far quieter than later
  TEST_ASSERT_TRUE(energy(b, 100, 1700) > energy(b, 80000, 81600) * 4);   // lute: loud at once, then decays
}
void test_polyphony_and_stealing() {
  auto e = mk(); e->setPreset(0);
  for (int p = 0; p < 8; p++) e->press(p * 3);
  auto a = run(*e, 4000);
  TEST_ASSERT_EQUAL(8, e->voicesOn());
  e->release(3);                                 // key 1: now releasing
  run(*e, 2000);
  e->press(25);                                  // 9th note
  auto b = run(*e, 4000);
  TEST_ASSERT_EQUAL(8, e->voicesOn());
  int rel3 = 0, held = 0;
  for (auto& x : e->v) { if (x.on && x.id == 3) rel3++; if (x.on && x.held) held++; }
  TEST_ASSERT_EQUAL(0, rel3);                    // the releasing voice was the one taken
  TEST_ASSERT_EQUAL(8, held);
  TEST_ASSERT_TRUE(maxAbs(a) < 32768 && maxAbs(b) < 32768);
  // no jump bigger than the signal allows when a voice is stolen
  TEST_ASSERT_TRUE(maxStep(b, 0, 4000) < 20000);
  // oldest is stolen when nothing is releasing
  auto f = mk();
  for (int p = 0; p < 8; p++) f->press(p);
  run(*f, 500);
  f->press(20);
  run(*f, 500);
  bool has0 = false; for (auto& x : f->v) if (x.on && x.id == 0) has0 = true;
  TEST_ASSERT_FALSE(has0);
}
void test_chord_voices() {
  auto e = mk();
  e->setChord(CH_TRIAD); e->press(7); run(*e, 500); TEST_ASSERT_EQUAL(3, e->voicesOn());
  e->release(7); run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());
  e->setChord(CH_SEVENTH); e->press(7); run(*e, 500); TEST_ASSERT_EQUAL(4, e->voicesOn());
  e->setChord(CH_POWER);   // switching while a key is held restarts the chord from the held keys
  run(*e, FS * 4); TEST_ASSERT_EQUAL(3, e->voicesOn());
  e->allOff(); run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());
}
void test_all_off_and_lit() {
  auto e = mk(); e->press(1); e->press(9);
  TEST_ASSERT_EQUAL_UINT32((1u << 1) | (1u << 9), e->litMask());
  e->release(1); TEST_ASSERT_EQUAL_UINT32(1u << 9, e->litMask());
  e->allOff(); TEST_ASSERT_EQUAL_UINT32(0, e->litMask());
  run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());
  e->press(-1); e->press(26); e->release(40); TEST_ASSERT_EQUAL_UINT32(0, e->litMask());   // out of range ignored
  e->press(2); e->press(2); run(*e, 500); TEST_ASSERT_EQUAL(1, e->voicesOn());           // the same key twice = one note
}

// ------------------------------------------------------------------ arpeggiator
static void arpSetup(Engine& e, int mode, int bpm, int rate) { e.setArp(mode); e.setBpm(bpm); e.setRate(rate); }
void test_arp_timing() {
  struct C { int bpm, rate; double step; } cases[] = {{120, 1, 8000}, {120, 3, 4000}, {120, 0, 16000}, {90, 2, 7111.111}, {72, 1, 13333.333}, {200, 3, 2400}, {40, 0, 48000}};
  for (auto& c : cases) {
    auto e = mk(); arpSetup(*e, AR_UP, c.bpm, c.rate);
    e->press(7); e->press(9); e->press(11);
    run(*e, (int)(c.step * 24) + 1000);
    TEST_ASSERT_TRUE(e->nArpLog >= 20);
    TEST_ASSERT_EQUAL_INT(0, e->arpLogT[0]);   // the first note comes with the first sample
    for (int i = 1; i < 20; i++) {
      double d = e->arpLogT[i] - e->arpLogT[i - 1];
      if (fabs(d - c.step) > 1.0) printf("bpm %d rate %d step %g got %g\n", c.bpm, c.rate, c.step, d);
      TEST_ASSERT_TRUE(fabs(d - c.step) <= 1.0);
    }
    // no drift: 19 steps are 19 * step within one sample
    TEST_ASSERT_TRUE(fabs((e->arpLogT[19] - e->arpLogT[0]) - 19 * c.step) <= 1.5);
  }
}
void test_arp_orders() {
  auto e = mk(); arpSetup(*e, AR_UP, 120, 3);
  int ka = 7, kb = 9, kc = 11;                   // pool of three notes, ascending
  int a = e->degreeMidi(7), b = e->degreeMidi(9), c = e->degreeMidi(11);
  TEST_ASSERT_TRUE(a < b && b < c);
  e->press(kc); e->press(ka); e->press(kb);       // pressed out of order: the pool is sorted
  run(*e, 4000 * 12);
  int up[] = {a, b, c, a, b, c, a, b, c};
  for (int i = 0; i < 9; i++) TEST_ASSERT_EQUAL(up[i], e->arpLog[i]);
  auto d = mk(); arpSetup(*d, AR_DOWN, 120, 3); d->press(ka); d->press(kb); d->press(kc); run(*d, 4000 * 8);
  int dn[] = {c, b, a, c, b, a};
  for (int i = 0; i < 6; i++) TEST_ASSERT_EQUAL(dn[i], d->arpLog[i]);
  auto u = mk(); arpSetup(*u, AR_UPDOWN, 120, 3); u->press(ka); u->press(kb); u->press(kc); run(*u, 4000 * 12);
  int ud[] = {a, b, c, b, a, b, c, b, a};
  for (int i = 0; i < 9; i++) TEST_ASSERT_EQUAL(ud[i], u->arpLog[i]);
  auto o = mk(); arpSetup(*o, AR_UP, 120, 3); o->arpOct = 2; o->press(ka); o->press(kb); o->press(kc); run(*o, 4000 * 14);
  int oc[] = {a, b, c, a + 12, b + 12, c + 12, a, b};
  for (int i = 0; i < 8; i++) TEST_ASSERT_EQUAL(oc[i], o->arpLog[i]);
  // one held note arpeggiates over its octaves; a single note with octave 1 repeats
  auto s = mk(); arpSetup(*s, AR_UPDOWN, 120, 3); s->press(ka); run(*s, 4000 * 5);
  for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL(a, s->arpLog[i]);
}
void test_arp_random() {
  auto mkr = [&]() { auto e = mk(); arpSetup(*e, AR_RANDOM, 120, 3); e->press(7); e->press(9); e->press(11); e->press(13); run(*e, 4000 * 40); return e; };
  auto e1 = mkr(), e2 = mkr();
  int pool[4] = {e1->degreeMidi(7), e1->degreeMidi(9), e1->degreeMidi(11), e1->degreeMidi(13)};
  int hit[4] = {0, 0, 0, 0};
  for (int i = 0; i < 40; i++) {
    int n = e1->arpLog[i], idx = -1;
    for (int k = 0; k < 4; k++) if (pool[k] == n) idx = k;
    TEST_ASSERT_TRUE(idx >= 0);
    hit[idx]++;
    if (i) TEST_ASSERT_TRUE(n != e1->arpLog[i - 1]);       // never the same note twice in a row
    TEST_ASSERT_EQUAL(e1->arpLog[i], e2->arpLog[i]);       // same seed, same dance
  }
  for (int k = 0; k < 4; k++) TEST_ASSERT_TRUE(hit[k] >= 3);   // all notes get played
}
void test_arp_gate_and_stop() {
  auto e = mk(); arpSetup(*e, AR_UP, 120, 1); e->setPreset(2);
  e->press(7);
  run(*e, 5000);                                  // gate is 60 % of 8000 = 4800
  int heldVoices = 0; for (auto& x : e->v) if (x.on && x.held) heldVoices++;
  TEST_ASSERT_EQUAL(0, heldVoices);
  run(*e, 4000);                                  // second step has started
  heldVoices = 0; for (auto& x : e->v) if (x.on && x.held) heldVoices++;
  TEST_ASSERT_EQUAL(1, heldVoices);
  e->release(7);                                  // no hold: the arpeggio stops
  uint32_t fired = e->arpFired;
  run(*e, FS * 4);
  TEST_ASSERT_EQUAL_UINT32(fired, e->arpFired);
  TEST_ASSERT_EQUAL(0, e->voicesOn());
}
void test_arp_hold() {
  auto e = mk(); arpSetup(*e, AR_UP, 120, 3);
  e->setHold(true);
  e->press(7); e->press(9);
  run(*e, 8000);
  e->release(7); e->release(9);
  uint32_t f0 = e->arpFired;
  run(*e, 8000);
  TEST_ASSERT_TRUE(e->arpFired >= f0 + 1);        // keeps going with nothing held
  run(*e, 4000 * 6);
  e->nArpLog = 0;
  e->press(11);                                   // a new gesture replaces the held notes
  run(*e, 4000 * 4);
  for (int i = 0; i < e->nArpLog; i++) TEST_ASSERT_EQUAL(e->degreeMidi(11), e->arpLog[i]);
  TEST_ASSERT_TRUE(e->nArpLog >= 3);
  e->setHold(false);                              // hold off with nothing held: silence
  uint32_t f1 = e->arpFired; run(*e, 8000);
  TEST_ASSERT_TRUE(e->arpFired >= f1 + 1);   // key 11 is still down: it keeps arpeggiating
  e->release(11); f1 = e->arpFired; run(*e, 16000);
  TEST_ASSERT_EQUAL_UINT32(f1, e->arpFired);
}
void test_arp_off_while_holding_keys() {
  auto e = mk(); e->press(7); e->setArp(AR_UP);
  run(*e, 500); TEST_ASSERT_TRUE(e->arpFired >= 1);
  e->setArp(AR_OFF);                              // back to plain playing: the held key sounds as a note
  run(*e, FS); bool key = false; for (auto& x : e->v) if (x.on && x.held && x.id == 7) key = true;
  TEST_ASSERT_TRUE(key);
}

// ------------------------------------------------------------------ drone
void test_drone_modes_and_fade() {
  auto e = mk();
  e->setDrone(DR_ROOT);
  auto a = run(*e, FS * 8);
  double root = 73.416;                                  // D2
  TEST_ASSERT_TRUE(energy(a, 0, 1600) * 20 < energy(a, FS * 6, FS * 7));   // fades in, no click
  TEST_ASSERT_TRUE(goertzel(a, FS * 5, FS * 8, root) > 20 * goertzel(a, FS * 5, FS * 8, root * 1.5));
  TEST_ASSERT_TRUE(maxStep(a, 0, FS * 8) < 6000);
  e->setDrone(DR_FIFTH);
  auto b = run(*e, FS * 8);
  TEST_ASSERT_TRUE(goertzel(b, FS * 5, FS * 8, root * 1.4983) > 5 * goertzel(a, FS * 5, FS * 8, root * 1.4983));   // the fifth appears
  TEST_ASSERT_TRUE(energy(b, FS * 6, FS * 7) > energy(a, FS * 6, FS * 7));
  e->setDrone(DR_DARK);
  auto c = run(*e, FS * 8);
  TEST_ASSERT_TRUE(goertzel(c, FS * 5, FS * 8, root * 2 * 1.0595) > 3 * goertzel(b, FS * 5, FS * 8, root * 2 * 1.0595));   // flat second above the octave
  e->setDrone(DR_OFF);
  auto d = run(*e, FS * 18);
  TEST_ASSERT_FALSE(e->sounding());
  TEST_ASSERT_EQUAL(0, maxAbs(d, FS * 16, FS * 18));
  TEST_ASSERT_TRUE(maxStep(d, 0, FS * 18) < 6000);
}
void test_drone_follows_root_and_level() {
  auto e = mk(); e->setDrone(DR_ROOT);
  run(*e, FS * 3);
  e->setRoot(9);                                          // A: 110 Hz
  auto a = run(*e, FS * 6);
  TEST_ASSERT_TRUE(goertzel(a, FS * 4, FS * 6, 110.0) > 10 * goertzel(a, FS * 4, FS * 6, 73.416));
  auto lo = mk(); lo->setDrone(DR_ROOT); lo->setDroneLvl(2); auto l = run(*lo, FS * 5);
  auto hi = mk(); hi->setDrone(DR_ROOT); hi->setDroneLvl(9); auto h = run(*hi, FS * 5);
  TEST_ASSERT_TRUE(energy(h, FS * 3, FS * 5) > 5 * energy(l, FS * 3, FS * 5));
  lo->setDroneLvl(99); TEST_ASSERT_EQUAL(10, lo->droneLvl);
  lo->setDroneLvl(-4); TEST_ASSERT_EQUAL(0, lo->droneLvl);
  run(*lo, FS * 10); TEST_ASSERT_FALSE(lo->sounding());
}
void test_drone_plus_notes_headroom() {
  auto e = mk(); e->setDrone(DR_DARK); e->setChord(CH_SEVENTH);
  for (int p = 0; p < NKEYS; p += 2) e->press(p);
  e->rev = 10; e->echoLvl = 10;
  auto a = run(*e, FS * 5);
  TEST_ASSERT_TRUE(maxAbs(a) <= 32767);
  TEST_ASSERT_TRUE(maxAbs(a) > 3000);
  for (auto s : a) TEST_ASSERT_TRUE(s > -32768);
}

// ------------------------------------------------------------------ effects
void test_dark_filter() {
  auto bright = mk(); bright->setPreset(7); bright->press(10); bright->dark = 0; auto a = run(*bright, FS);
  auto dim = mk(); dim->setPreset(7); dim->press(10); dim->dark = 10; auto b = run(*dim, FS);
  auto slope = [&](const std::vector<int16_t>& v) { double d = 0, s = 0; for (int i = 8000; i < 30000; i++) { double x = v[i] - v[i - 1]; d += x * x; s += (double)v[i] * v[i]; } return d / s; };
  TEST_ASSERT_TRUE(slope(b) * 3 < slope(a));   // much less high-frequency content
  TEST_ASSERT_TRUE(energy(b, 8000, 30000) > 0);
}
void test_reverb_tail_decays_and_is_stable() {
  auto dry = mk(); dry->setPreset(4); dry->press(7); run(*dry, 6000); dry->release(7);
  auto d = run(*dry, FS * 6);
  auto wet = mk(); wet->rev = 10; wet->setPreset(4); wet->press(7); run(*wet, 6000); wet->release(7);
  auto w = run(*wet, FS * 6);
  TEST_ASSERT_EQUAL(0, maxAbs(d, FS * 3, FS * 6));
  double e1 = energy(w, FS * 2, FS * 3), e2 = energy(w, FS * 4, FS * 5);
  TEST_ASSERT_TRUE(e1 > 1.0);                      // a real tail, seconds after the note ended
  TEST_ASSERT_TRUE(e2 < e1);                       // and it dies away
  // stability: dense playing at maximum for 20 s never blows up
  auto m = mk(); m->rev = 10; m->echoLvl = 10; m->setDrone(DR_DARK); m->setPreset(1);
  m->setArp(AR_RANDOM); m->setRate(3); m->setBpm(200); m->setHold(true);
  for (int p = 0; p < 12; p++) m->press(p * 2);
  auto s = run(*m, FS * 20);
  TEST_ASSERT_TRUE(maxAbs(s) <= 32767);
  m->allOff(); m->setArp(AR_OFF); m->setDrone(DR_OFF); m->setHold(false);
  auto t = run(*m, FS * 40);
  TEST_ASSERT_TRUE(energy(t, FS * 38, FS * 40) < 1.0);   // the whole hall rings out
}
void test_echo_delay_and_decay() {
  Echo ec; ec.cur = ec.target = 5000; ec.fb = 0.5f;
  std::vector<float> o(16000);
  for (int i = 0; i < 16000; i++) o[i] = ec.process(i == 0 ? 1.0f : 0.0f);
  int first = -1; for (int i = 0; i < 16000; i++) if (fabsf(o[i]) > 0.01f) { first = i; break; }
  TEST_ASSERT_EQUAL(5000, first);
  TEST_ASSERT_TRUE(o[5000] > 0.99f);
  float second = 0; for (int i = 9990; i < 10010; i++) second = std::max(second, fabsf(o[i]));
  TEST_ASSERT_TRUE(second > 0.1f && second < o[5000]);   // a darker, quieter repeat
  Echo g; g.setDelay(1.0f); TEST_ASSERT_EQUAL_FLOAT(2000, g.target);
  g.setDelay(1e9f); TEST_ASSERT_TRUE(g.target < Echo::N);
  // tempo sets the delay: half a beat, glides to it
  auto e = mk(); e->setBpm(120); e->echoLvl = 5; e->press(3); run(*e, FS * 5);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 8000.0f, e->echo.cur);
}

// ------------------------------------------------------------------ engine misc
void test_tempo_limits() {
  auto e = mk();
  e->setBpm(10); TEST_ASSERT_EQUAL(BPM_MIN, e->bpm);
  e->setBpm(900); TEST_ASSERT_EQUAL(BPM_MAX, e->bpm);
  e->setBpm(90); TEST_ASSERT_EQUAL(90, e->bpm);
  e->setRate(-1); TEST_ASSERT_EQUAL(NRATES - 1, e->arpRate);
  e->setRate(NRATES); TEST_ASSERT_EQUAL(0, e->arpRate);
}
void test_deterministic_and_finite() {
  auto make = [&]() {
    auto e = mk(); e->setDrone(DR_FIFTH); e->rev = 6; e->echoLvl = 4; e->dark = 5; e->setArp(AR_RANDOM);
    e->press(4); e->press(9); e->press(18);
    return hashOf(run(*e, FS * 3));
  };
  TEST_ASSERT_EQUAL_UINT32(make(), make());
  // every preset on every scale: audio is present, bounded, and falls to silence
  for (int p = 0; p < NPRESETS; p++) for (int s = 0; s < NSCALES; s++) {
    auto e = mk(); e->setPreset(p); e->setScale(s); e->rev = 5; e->echoLvl = 5;
    e->press(0); e->press(8); e->press(20);
    auto a = run(*e, 16000);
    TEST_ASSERT_TRUE(maxAbs(a) > 200);
    TEST_ASSERT_TRUE(maxAbs(a) <= 32767);
    TEST_ASSERT_TRUE(e->peak > 0.0f && e->peak <= 1.0f);
  }
}
void test_render_speed() {
  auto e = mk(); e->setDrone(DR_DARK); e->rev = 6; e->echoLvl = 5; e->dark = 3; e->setChord(CH_SEVENTH);
  for (int p = 0; p < 6; p++) e->press(p * 4);
  auto t0 = std::chrono::steady_clock::now();
  run(*e, FS * 10);
  double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  printf("10 s of audio (8 voices + 4 drones + echo + reverb) rendered in %.3f s on the host: %.0fx real time\n", sec, 10.0 / sec);
  TEST_ASSERT_TRUE(10.0 / sec > 10.0);
}

// ------------------------------------------------------------------ app: input, settings
static Input keysOf(std::initializer_list<int> pos) { Input i; for (int p : pos) i.keys |= 1u << p; return i; }
static Input chIn(char c) { Input i; i.ch = c; return i; }

void test_app_notes_follow_keys() {
  auto e = mk(); App a(*e);
  a.update(keysOf({7}), 0); run(*e, 500); TEST_ASSERT_EQUAL(1, e->voicesOn());
  a.update(keysOf({7, 9}), 10); run(*e, 500); TEST_ASSERT_EQUAL(2, e->voicesOn());
  a.update(keysOf({9}), 20); run(*e, 500);
  int heldNow = 0; for (auto& x : e->v) if (x.on && x.held) heldNow++;
  TEST_ASSERT_EQUAL(1, heldNow);
  a.update(Input(), 30); run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());
}
void test_app_function_keys() {
  auto e = mk(); App a(*e); a.lang = 0;
  for (int i = 1; i <= 8; i++) { a.update(chIn('0' + i), i); TEST_ASSERT_EQUAL(i - 1, e->presetId); }
  a.update(chIn('9'), 20); TEST_ASSERT_EQUAL(AR_UP, e->arpMode);
  for (int i = 0; i < NARPS; i++) a.update(chIn('9'), 21 + i);
  TEST_ASSERT_EQUAL(AR_UP, e->arpMode);                    // wraps around the five modes
  a.update(chIn('0'), 30); TEST_ASSERT_EQUAL(CH_POWER, e->chord);
  a.update(chIn('\''), 31); TEST_ASSERT_EQUAL(2, e->arpRate);
  a.update(chIn(']'), 32); TEST_ASSERT_EQUAL(1, e->oct); a.update(chIn(']'), 33); TEST_ASSERT_EQUAL(1, e->oct);
  a.update(chIn('['), 34); a.update(chIn('['), 35); a.update(chIn('['), 36); TEST_ASSERT_EQUAL(-1, e->oct);
  a.update(chIn('='), 40); TEST_ASSERT_EQUAL(73, e->bpm); a.update(chIn('-'), 41); a.update(chIn('-'), 42); TEST_ASSERT_EQUAL(71, e->bpm);
  Input sp; sp.space = true;
  a.update(sp, 50); TEST_ASSERT_EQUAL(DR_ROOT, e->drone); a.update(sp, 51); a.update(sp, 52); a.update(sp, 53); TEST_ASSERT_EQUAL(DR_OFF, e->drone);
  Input ok; ok.ok = true; a.update(ok, 60); TEST_ASSERT_TRUE(e->hold); a.update(ok, 61); TEST_ASSERT_FALSE(e->hold);
  Input up; up.up = true; a.update(up, 70); TEST_ASSERT_EQUAL(NSCALES - 1, e->scaleId); up.up = false; up.down = true; a.update(up, 71); TEST_ASSERT_EQUAL(0, e->scaleId);
  Input r; r.right = true; a.update(r, 80); TEST_ASSERT_EQUAL(3, e->root); r.right = false; r.left = true; a.update(r, 81); a.update(r, 82); TEST_ASSERT_EQUAL(1, e->root);
  Input bq; bq.back = true; a.update(bq, 90); TEST_ASSERT_EQUAL(1, a.lang); a.update(bq, 91); TEST_ASSERT_EQUAL(0, a.lang);
  a.update(keysOf({7}), 100); Input del; del.del = true; a.update(del, 101); run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());
  TEST_ASSERT_TRUE(a.dirty);
}
void test_app_tempo_hold_repeats() {
  auto e = mk(); App a(*e); e->setBpm(100);
  Input in; in.ch = '='; in.held = '='; a.update(in, 1000); TEST_ASSERT_EQUAL(101, e->bpm);
  in.ch = 0;
  a.update(in, 1200); TEST_ASSERT_EQUAL(101, e->bpm);       // not yet
  a.update(in, 1460); TEST_ASSERT_EQUAL(102, e->bpm);       // repeat starts after 450 ms
  a.update(in, 1535); TEST_ASSERT_EQUAL(103, e->bpm);
  int b = e->bpm; a.update(in, 1540); TEST_ASSERT_EQUAL(b, e->bpm);
  Input none; a.update(none, 1600);
  a.update(in, 3000); a.update(in, 3100); TEST_ASSERT_EQUAL(b, e->bpm);   // a new hold starts afresh
  e->setBpm(199); Input in2; in2.held = '='; in2.ch = '='; a.update(in2, 9000); a.update(in2, 9500); a.update(in2, 9600); TEST_ASSERT_EQUAL(BPM_MAX, e->bpm);
}
void test_app_menu() {
  auto e = mk(); App a(*e); a.lang = 0;
  e->press(0); a.prevKeys = 1;
  Input tab; tab.tab = true; a.update(tab, 0);
  TEST_ASSERT_EQUAL(MENU, a.scr);
  run(*e, FS * 4); TEST_ASSERT_EQUAL(0, e->voicesOn());      // entering settings silences the keys
  a.update(keysOf({7}), 10); run(*e, 500); TEST_ASSERT_EQUAL(0, e->voicesOn());   // and keys do not play there
  Input dn; dn.down = true; Input rt; rt.right = true; Input lf; lf.left = true;
  e->rev = 5; int r0 = e->rev;
  a.update(rt, 20); TEST_ASSERT_EQUAL(r0 + 1, e->rev); a.update(lf, 21); a.update(lf, 22); TEST_ASSERT_EQUAL(r0 - 1, e->rev);
  for (int i = 0; i < 20; i++) a.update(rt, 30 + i); TEST_ASSERT_EQUAL(10, e->rev);
  a.update(dn, 60); a.update(rt, 61); TEST_ASSERT_EQUAL(1, e->echoLvl);
  a.update(dn, 62); a.update(rt, 63); TEST_ASSERT_EQUAL(1, e->dark);
  a.update(dn, 64); a.update(lf, 65); TEST_ASSERT_EQUAL(6, e->droneLvl);
  a.update(dn, 66); for (int i = 0; i < 5; i++) a.update(rt, 67 + i); TEST_ASSERT_EQUAL(3, e->arpOct);
  for (int i = 0; i < 5; i++) a.update(lf, 80 + i); TEST_ASSERT_EQUAL(1, e->arpOct);
  a.update(dn, 90); a.update(rt, 91); TEST_ASSERT_EQUAL(1, a.lang);
  Input up; up.up = true; a.update(up, 92); TEST_ASSERT_EQUAL(4, a.menuSel);
  a.update(tab, 100); TEST_ASSERT_EQUAL(PLAY, a.scr);
  a.update(keysOf({7}), 110); run(*e, 500); TEST_ASSERT_EQUAL(1, e->voicesOn());
  a.update(Input(), 120); a.update(tab, 130); Input bk; bk.back = true; a.update(bk, 140); TEST_ASSERT_EQUAL(PLAY, a.scr);
}
void test_settings_roundtrip_and_garbage() {
  auto e = mk(); App a(*e);
  e->setPreset(5); e->setScale(4); e->setRoot(7); e->setOct(-1); e->setBpm(133); e->setChord(CH_TRIAD); e->setArp(AR_UPDOWN); e->setRate(3);
  e->arpOct = 2; e->hold = true; e->setDrone(DR_DARK); e->droneLvl = 4; e->rev = 8; e->echoLvl = 1; e->dark = 9; a.lang = 1;
  Saved s = a.pack();
  TEST_ASSERT_TRUE(App::valid(s));
  auto f = mk(); App b(*f);
  TEST_ASSERT_TRUE(b.restore(&s));
  TEST_ASSERT_EQUAL(5, f->presetId); TEST_ASSERT_EQUAL(4, f->scaleId); TEST_ASSERT_EQUAL(7, f->root); TEST_ASSERT_EQUAL(-1, f->oct); TEST_ASSERT_EQUAL(133, f->bpm);
  TEST_ASSERT_EQUAL(CH_TRIAD, f->chord); TEST_ASSERT_EQUAL(AR_UPDOWN, f->arpMode); TEST_ASSERT_EQUAL(3, f->arpRate); TEST_ASSERT_EQUAL(2, f->arpOct);
  TEST_ASSERT_TRUE(f->hold); TEST_ASSERT_EQUAL(DR_DARK, f->drone); TEST_ASSERT_EQUAL(4, f->droneLvl); TEST_ASSERT_EQUAL(8, f->rev);
  TEST_ASSERT_EQUAL(1, f->echoLvl); TEST_ASSERT_EQUAL(9, f->dark); TEST_ASSERT_EQUAL(1, b.lang);
  TEST_ASSERT_EQUAL(0, memcmp(&s, &(const Saved&)b.pack(), sizeof s));
  // damaged or foreign data is refused and nothing changes
  auto g = mk(); App c(*g); int bpm0 = g->bpm;
  TEST_ASSERT_FALSE(c.restore(nullptr));
  uint8_t* raw = (uint8_t*)&s;
  for (size_t i = 0; i < sizeof s; i++) {
    Saved t = s; uint8_t* r = (uint8_t*)&t; r[i] = 0xFF;
    TEST_ASSERT_FALSE(App::valid(t));
    TEST_ASSERT_FALSE(c.restore(&t));
  }
  (void)raw;
  Saved z = s; z.bpm = 39; TEST_ASSERT_FALSE(App::valid(z));
  z = s; z.arpOct = 0; TEST_ASSERT_FALSE(App::valid(z));
  z = s; z.ver = 2; TEST_ASSERT_FALSE(App::valid(z));
  TEST_ASSERT_EQUAL(bpm0, g->bpm);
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

void test_screens_fit() {
  for (int lang = 0; lang < 2; lang++) for (int scr = 0; scr < 2; scr++) for (int page = 0; page < 2; page++) {
    auto e = mk(); App a(*e); a.lang = lang; a.scr = scr; a.menuSel = lang * 3;
    e->setBpm(200); e->setPreset(5);
    e->press(3); e->press(12); e->press(24); e->setArp(AR_UPDOWN); e->setHold(true); e->setDrone(DR_DARK); e->setChord(CH_SEVENTH);
    run(*e, 2000);
    BoundsGfx g; a.draw(g, page * 3000 + 123);
    printf("lang %d scr %d page %d: %d commands, %d texts, right edge %d, out of bounds %d\n", lang, scr, page, g.cmds, g.texts, g.maxRight, g.bad);
    TEST_ASSERT_EQUAL(0, g.bad);
    TEST_ASSERT_TRUE(g.cmds > 30);
  }
  // every menu row selected, every preset / scale / root name
  for (int sel = 0; sel < NMENU; sel++) for (int lang = 0; lang < 2; lang++) {
    auto e = mk(); App a(*e); a.lang = lang; a.scr = MENU; a.menuSel = sel; BoundsGfx g; a.draw(g, 0); TEST_ASSERT_EQUAL(0, g.bad);
  }
  for (int p = 0; p < NPRESETS; p++) for (int s = 0; s < NSCALES; s++) for (int lang = 0; lang < 2; lang++) {
    auto e = mk(); App a(*e); a.lang = lang; e->setPreset(p); e->setScale(s); e->setRoot(p + s); BoundsGfx g; a.draw(g, 0); TEST_ASSERT_EQUAL(0, g.bad);
  }
}
void test_texts_languages_and_widths() {
  for (int i = 0; i < NCHORDS; i++) { TEST_ASSERT_TRUE(ascii(chordName(i, 1))); TEST_ASSERT_FALSE(ascii(chordName(i, 0))); }
  for (int i = 0; i < NARPS; i++) { TEST_ASSERT_TRUE(ascii(arpName(i, 1))); TEST_ASSERT_FALSE(ascii(arpName(i, 0))); }
  for (int i = 0; i < NDRONEMODES; i++) { TEST_ASSERT_TRUE(ascii(droneName(i, 1))); TEST_ASSERT_FALSE(ascii(droneName(i, 0))); }
  // Russian drawing really draws Cyrillic glyphs; English draws none
  auto e = mk(); App a(*e);
  cyrDrawn() = 0; a.lang = 0; { BoundsGfx g; a.draw(g, 0); }
  TEST_ASSERT_TRUE(cyrDrawn() > 20);
  cyrDrawn() = 0; a.lang = 1; { BoundsGfx g; a.draw(g, 0); }
  TEST_ASSERT_EQUAL(0, cyrDrawn());
  a.scr = MENU; cyrDrawn() = 0; a.lang = 0; { BoundsGfx g; a.draw(g, 0); } TEST_ASSERT_TRUE(cyrDrawn() > 20);
  cyrDrawn() = 0; a.lang = 1; { BoundsGfx g; a.draw(g, 0); } TEST_ASSERT_EQUAL(0, cyrDrawn());
}
void test_key_lighting_on_screen() {
  auto e = mk(); App a(*e);
  struct Lit : gx::Gfx {
    int n = 0;
    void clear(uint16_t) override {} void drawRect(int, int, int, int, uint16_t) override {} void line(int, int, int, int, uint16_t) override {}
    void fillCircle(int, int, int, uint16_t) override {} void drawCircle(int, int, int, uint16_t) override {} void fillTri(int, int, int, int, int, int, uint16_t) override {}
    void text(int, int, int, uint16_t, uint16_t, const char*) override {}
    void fillRect(int, int, int w, int h, uint16_t c) override { if (w == 15 && h == 13 && c == col::TORCH) n++; }
  };
  Lit g0; a.draw(g0, 0);
  TEST_ASSERT_EQUAL(0, g0.n);
  e->press(0); e->press(8); e->press(25);
  Lit g1; a.draw(g1, 0);
  TEST_ASSERT_EQUAL(3, g1.n);           // exactly the three held keys are lit
  e->release(8); Lit g2; a.draw(g2, 0); TEST_ASSERT_EQUAL(2, g2.n);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_presets_sane);
  RUN_TEST(test_scales_sane);
  RUN_TEST(test_key_map);
  RUN_TEST(test_midi_mapping);
  RUN_TEST(test_chord_notes);
  RUN_TEST(test_pitch_accuracy);
  RUN_TEST(test_a440_exact);
  RUN_TEST(test_envelope_no_clicks_and_ends_silent);
  RUN_TEST(test_attack_is_slow_for_pads_fast_for_plucks);
  RUN_TEST(test_polyphony_and_stealing);
  RUN_TEST(test_chord_voices);
  RUN_TEST(test_all_off_and_lit);
  RUN_TEST(test_arp_timing);
  RUN_TEST(test_arp_orders);
  RUN_TEST(test_arp_random);
  RUN_TEST(test_arp_gate_and_stop);
  RUN_TEST(test_arp_hold);
  RUN_TEST(test_arp_off_while_holding_keys);
  RUN_TEST(test_drone_modes_and_fade);
  RUN_TEST(test_drone_follows_root_and_level);
  RUN_TEST(test_drone_plus_notes_headroom);
  RUN_TEST(test_dark_filter);
  RUN_TEST(test_reverb_tail_decays_and_is_stable);
  RUN_TEST(test_echo_delay_and_decay);
  RUN_TEST(test_tempo_limits);
  RUN_TEST(test_deterministic_and_finite);
  RUN_TEST(test_render_speed);
  RUN_TEST(test_app_notes_follow_keys);
  RUN_TEST(test_app_function_keys);
  RUN_TEST(test_app_tempo_hold_repeats);
  RUN_TEST(test_app_menu);
  RUN_TEST(test_settings_roundtrip_and_garbage);
  RUN_TEST(test_screens_fit);
  RUN_TEST(test_texts_languages_and_widths);
  RUN_TEST(test_key_lighting_on_screen);
  return UNITY_END();
}
