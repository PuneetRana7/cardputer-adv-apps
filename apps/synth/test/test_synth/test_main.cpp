#include <unity.h>
#include <math.h>
#include <vector>
#include "engine.h"
using namespace sy;

void setUp() {}
void tearDown() {}

static std::vector<int16_t> renderSecs(Synth& s, float secs) {
  std::vector<int16_t> o; int16_t b[CHUNK];
  int total = (int)(secs * FS);
  for (int done = 0; done < total; done += CHUNK) { s.render(b, CHUNK); o.insert(o.end(), b, b + CHUNK); }
  return o;
}
// Frequency from rising zero crossings with linear interpolation, first to last crossing.
static double measureHz(const std::vector<int16_t>& x, int skip) {
  double first = -1, last = -1; int cnt = 0;
  for (size_t i = skip + 1; i < x.size(); i++) {
    if (x[i - 1] <= 0 && x[i] > 0) {
      double p = (double)(i - 1) + (double)(-x[i - 1]) / (double)(x[i] - x[i - 1]);
      if (first < 0) first = p; last = p; cnt++;
    }
  }
  if (cnt < 3) return 0;
  return (cnt - 1) * (double)FS / (last - first);
}
static double centsOff(double f, double ref) { return 1200.0 * log2(f / ref); }

void test_a4_is_440() {
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 440.0f, midiHz(69));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 880.0f, midiHz(81));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 261.6256f, midiHz(60));
}

void test_wave_frequency_within_half_cent() {
  const int waves[3] = {SQUARE, SAW, SINE};
  const int notes[] = {48, 60, 69, 72, 81, 88};
  for (int w : waves) for (int m : notes) {
    Synth s; s.wave = w; s.noteOn(1, (float)m);
    auto x = renderSecs(s, 2.0f);
    double f = measureHz(x, FS / 10);
    double ref = 440.0 * pow(2.0, (m - 69) / 12.0);
    double c = centsOff(f, ref);
    char msg[64]; snprintf(msg, sizeof msg, "wave %d midi %d off %.3f cents", w, m, c);
    TEST_ASSERT_TRUE_MESSAGE(fabs(c) <= 0.5, msg);
  }
}

void test_a4_each_wave_is_440_within_half_cent() {
  for (int w : {(int)SQUARE, (int)SAW, (int)SINE}) {
    Synth s; s.wave = w; s.noteOn(1, 69.0f);
    double f = measureHz(renderSecs(s, 3.0f), FS / 10);
    TEST_ASSERT_TRUE(fabs(centsOff(f, 440.0)) <= 0.5);
  }
}

void test_noise_changes_at_note_rate() {
  Synth s; s.wave = NOISE; s.noteOn(1, 69.0f);
  auto x = renderSecs(s, 1.0f);
  // the held value changes once per period: expect about 440 distinct plateaus per second
  int changes = 0; for (size_t i = FS / 10 + 1; i < x.size(); i++) if (abs(x[i] - x[i - 1]) > 40 && /*envelope is flat in sustain*/ true) changes++;
  double per = changes / 0.9;
  TEST_ASSERT_TRUE(per > 380 && per < 500);
}

void test_adsr_no_jumps() {
  Adsr e; float prev = 0, maxd = 0;
  e.on();
  for (int i = 0; i < FS / 10; i++) { float v = e.next(); maxd = fmaxf(maxd, fabsf(v - prev)); prev = v; TEST_ASSERT_TRUE(v >= 0 && v <= 1); }
  TEST_ASSERT_EQUAL(Adsr::SUSTAIN, e.st);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.7f, prev);
  e.off();
  for (int i = 0; i < FS; i++) { float v = e.next(); maxd = fmaxf(maxd, fabsf(v - prev)); prev = v; }
  TEST_ASSERT_EQUAL(Adsr::IDLE, e.st);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, prev);
  TEST_ASSERT_TRUE(maxd <= 1.0f / (0.004f * FS) + 1e-6f);   // never faster than the attack slope
}

void test_adsr_release_midattack_and_retrigger_continue_from_level() {
  Adsr e; e.on();
  for (int i = 0; i < 40; i++) e.next();
  float at = e.lv; TEST_ASSERT_TRUE(at > 0 && at < 1);
  e.off(); float v = e.next();
  TEST_ASSERT_TRUE(fabsf(v - at) < 0.01f);
  e.on(); float w = e.next();
  TEST_ASSERT_TRUE(fabsf(w - v) < 0.01f);
}

void test_voice_audio_has_no_clicks() {
  // a sine: the biggest legal sample step is the sine's own slope; the envelope must not add a click
  Synth s; s.wave = SINE; s.volume = 1.0f;
  s.noteOn(1, 69.0f);
  std::vector<int16_t> x = renderSecs(s, 0.2f);
  s.noteOff(1);
  auto y = renderSecs(s, 0.3f);
  x.insert(x.end(), y.begin(), y.end());
  double slope = 2 * M_PI * 440.0 / FS * 0.22 * 32767.0;   // per-sample step at full envelope
  int mx = 0; for (size_t i = 1; i < x.size(); i++) mx = std::max(mx, abs(x[i] - x[i - 1]));
  TEST_ASSERT_TRUE(mx <= slope * 1.05 + 2);
  TEST_ASSERT_EQUAL(0, x[0]);
  TEST_ASSERT_EQUAL(0, x.back());
  TEST_ASSERT_EQUAL(0, s.activeCount());
  // the first samples ramp up gently
  TEST_ASSERT_TRUE(abs(x[3]) < 500);
}

void test_square_attack_is_softened_too() {
  Synth s; s.wave = SQUARE; s.volume = 1.0f; s.noteOn(1, 60.0f);
  auto x = renderSecs(s, 0.15f);
  // the first 4 ms (128 samples) is a ramp: the loudest sample inside it is below the sustained level
  int early = 0, late = 0;
  for (int i = 0; i < 8; i++) early = std::max(early, abs((int)x[i]));
  for (int i = 3000; i < 3200; i++) late = std::max(late, abs((int)x[i]));
  TEST_ASSERT_TRUE(early * 5 < late);
}

void test_polyphony_and_stealing() {
  Synth s;
  for (int i = 0; i < 8; i++) s.noteOn(i, 60.0f + i);
  TEST_ASSERT_EQUAL(8, s.gateCount());
  s.noteOn(99, 80.0f);            // 9th note steals the oldest, still 8 voices
  TEST_ASSERT_EQUAL(8, s.gateCount());
  int found = 0; for (int i = 0; i < NV; i++) if (s.v[i].key == 99) found++;
  TEST_ASSERT_EQUAL(1, found);
  TEST_ASSERT_EQUAL(0, [&] { int k = 0; for (int i = 0; i < NV; i++) if (s.v[i].key == 0) k++; return k; }());
  // output never clips with 8 voices at full volume
  s.volume = 1.0f;
  auto x = renderSecs(s, 0.3f);
  int mx = 0; for (auto v : x) mx = std::max(mx, abs((int)v));
  TEST_ASSERT_TRUE(mx < 32767);
}

void test_steal_is_continuous() {
  Synth s; s.wave = SINE; s.volume = 1.0f;
  for (int i = 0; i < 8; i++) s.noteOn(i, 60.0f);
  renderSecs(s, 0.2f);
  int16_t a[CHUNK], b[CHUNK];
  s.render(a, CHUNK);
  s.noteOn(50, 72.0f);
  s.render(b, CHUNK);
  // the stolen voice keeps its envelope level, so no step bigger than the natural slope of 8 sines
  int mx = 0; mx = std::max(mx, abs(b[0] - a[CHUNK - 1]));
  for (int i = 1; i < CHUNK; i++) mx = std::max(mx, abs(b[i] - b[i - 1]));
  TEST_ASSERT_TRUE(mx < 9000);
}

void test_layout_all_letters_are_notes() {
  int row, idx, count = 0;
  for (char c = 'a'; c <= 'z'; c++) { TEST_ASSERT_TRUE(noteKey(c, row, idx)); count++; }
  TEST_ASSERT_EQUAL(26, count);
  TEST_ASSERT_FALSE(noteKey('1', row, idx));
  TEST_ASSERT_FALSE(noteKey(',', row, idx));
  noteKey('z', row, idx); TEST_ASSERT_EQUAL(48, keyMidi(row, idx));          // C3
  noteKey('a', row, idx); TEST_ASSERT_EQUAL(60, keyMidi(row, idx));          // C4
  noteKey('q', row, idx); TEST_ASSERT_EQUAL(72, keyMidi(row, idx));          // C5
  noteKey('m', row, idx); TEST_ASSERT_EQUAL(59, keyMidi(row, idx));          // B3
  noteKey('p', row, idx); TEST_ASSERT_EQUAL(88, keyMidi(row, idx));          // E6
  noteKey('l', row, idx); TEST_ASSERT_EQUAL(74, keyMidi(row, idx));          // D5
  TEST_ASSERT_EQUAL(61, keyMidi(1, 0, 0, 0, true));
  TEST_ASSERT_EQUAL(72, keyMidi(1, 0, 1, 0, false));
  char b[8]; TEST_ASSERT_EQUAL_STRING("A4", noteName(69, b));
  TEST_ASSERT_EQUAL_STRING("C#4", noteName(61, b));
}

void test_chords_are_diatonic() {
  int m[4];
  TEST_ASSERT_EQUAL(3, chordNotes(1, 1, 0, 0, 0, false, m));   // C: C E G
  TEST_ASSERT_EQUAL(60, m[0]); TEST_ASSERT_EQUAL(64, m[1]); TEST_ASSERT_EQUAL(67, m[2]);
  chordNotes(1, 1, 1, 0, 0, false, m);                          // D: D F A (minor)
  TEST_ASSERT_EQUAL(62, m[0]); TEST_ASSERT_EQUAL(65, m[1]); TEST_ASSERT_EQUAL(69, m[2]);
  TEST_ASSERT_EQUAL(4, chordNotes(2, 1, 4, 0, 0, false, m));   // G7: G B D F
  TEST_ASSERT_EQUAL(67, m[0]); TEST_ASSERT_EQUAL(71, m[1]); TEST_ASSERT_EQUAL(74, m[2]); TEST_ASSERT_EQUAL(77, m[3]);
  TEST_ASSERT_EQUAL(1, chordNotes(0, 1, 0, 0, 0, false, m));
}

void test_clock_steps_follow_bpm() {
  const float bpms[] = {60, 90, 100, 120, 133, 200, 240};
  for (float bpm : bpms) {
    Clock c; c.setBpm(bpm); c.restart();
    int fired = 0; double total = 10.0 * FS;
    for (double d = 0; d < total; d += CHUNK) fired += c.advance(CHUNK);
    double expect = (CHUNK * ceil(total / CHUNK)) / c.spt();
    TEST_ASSERT_INT_WITHIN(1, (int)floor(expect) + 1, fired);
    // 16th notes: 4 per beat
    double perSec = fired / (CHUNK * ceil(total / CHUNK) / FS);
    TEST_ASSERT_FLOAT_WITHIN(0.4f, bpm / 60.0f * 4.0f, (float)perSec);
  }
  Clock c; c.setBpm(5); TEST_ASSERT_EQUAL_FLOAT(40, c.bpm);
  c.setBpm(999); TEST_ASSERT_EQUAL_FLOAT(240, c.bpm);
}

void test_drum_machine_walks_8_steps_per_bar() {
  Engine e; e.clk.setBpm(120); e.clk.restart();
  e.toggleDrums();
  int16_t b[CHUNK]; int last = -1; std::vector<int> seq; std::vector<double> at;
  for (int i = 0; i < FS * 4 / CHUNK; i++) {   // 2 bars at 120 bpm
    e.render(b, CHUNK);
    if (e.drumStep != last) { last = e.drumStep; seq.push_back(last); at.push_back((double)i * CHUNK / FS); }
  }
  TEST_ASSERT_TRUE(seq.size() >= 16);
  for (size_t i = 0; i < 16; i++) TEST_ASSERT_EQUAL(i % 8, seq[i]);
  // a step is an eighth note: 0.25 s at 120 bpm
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.25f, (float)(at[1] - at[0]));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.0f, (float)(at[8] - at[0]));
}

void test_drum_pattern_edits_change_sound() {
  auto energy = [](Engine& e, float secs) {
    int16_t b[CHUNK]; double sum = 0;
    for (int i = 0; i < (int)(secs * FS) / CHUNK; i++) { e.render(b, CHUNK); for (int k = 0; k < CHUNK; k++) sum += (double)b[k] * b[k]; }
    return sum;
  };
  Engine a; a.toggleDrums(); double on = energy(a, 2.1f);
  Engine z; z.pat[0] = z.pat[1] = z.pat[2] = 0; z.toggleDrums(); double off = energy(z, 2.1f);
  TEST_ASSERT_TRUE(on > 1e8);
  TEST_ASSERT_TRUE(off == 0.0);
  Engine k; k.edit = true; k.editTrack = 2; k.clearTrack(); TEST_ASSERT_EQUAL(0, k.pat[2]);
  k.toggleStep(3); TEST_ASSERT_EQUAL(8, k.pat[2]); k.toggleStep(3); TEST_ASSERT_EQUAL(0, k.pat[2]);
  k.toggleStep(9); TEST_ASSERT_EQUAL(0, k.pat[2]);
}

void test_arp_orders() {
  Arp a; int up[7], dn[7], ud[9];
  for (int i = 0; i < 7; i++) up[i] = a.next(ARP_UP, 3);
  const int eu[7] = {0, 1, 2, 0, 1, 2, 0}; for (int i = 0; i < 7; i++) TEST_ASSERT_EQUAL(eu[i], up[i]);
  a.reset(); for (int i = 0; i < 7; i++) dn[i] = a.next(ARP_DOWN, 3);
  const int ed[7] = {2, 1, 0, 2, 1, 0, 2}; for (int i = 0; i < 7; i++) TEST_ASSERT_EQUAL(ed[i], dn[i]);
  a.reset(); for (int i = 0; i < 9; i++) ud[i] = a.next(ARP_UPDOWN, 3);
  const int eud[9] = {0, 1, 2, 1, 0, 1, 2, 1, 0}; for (int i = 0; i < 9; i++) TEST_ASSERT_EQUAL(eud[i], ud[i]);
  a.reset(); TEST_ASSERT_EQUAL(-1, a.next(ARP_UP, 0));
  TEST_ASSERT_EQUAL(0, a.next(ARP_UPDOWN, 1)); TEST_ASSERT_EQUAL(0, a.next(ARP_UPDOWN, 1));
}

void test_arp_plays_held_notes_in_turn() {
  Engine e; e.clk.setBpm(240); e.clk.restart(); e.cycleArp();   // UP
  e.keyDown('a', false); e.keyDown('d', false); e.keyDown('g', false);
  int16_t b[CHUNK]; std::vector<int> seen;
  for (int i = 0; i < FS * 2 / CHUNK; i++) {
    e.render(b, CHUNK);
    for (int k = 0; k < NV; k++) if (e.syn.v[k].key == ID_ARP && e.syn.v[k].gate) {
      int m = (int)e.syn.v[k].midi; if (seen.empty() || seen.back() != m) seen.push_back(m);
    }
  }
  TEST_ASSERT_TRUE(seen.size() > 6);
  TEST_ASSERT_EQUAL(60, seen[0]); TEST_ASSERT_EQUAL(64, seen[1]); TEST_ASSERT_EQUAL(67, seen[2]); TEST_ASSERT_EQUAL(60, seen[3]);
  e.keyUp('a'); e.keyUp('d'); e.keyUp('g');
  TEST_ASSERT_EQUAL(0, e.syn.gateCount());
}

void test_chord_mode_sounds_three_and_four_voices() {
  Engine e; e.chord = 1;
  e.keyDown('a', false); TEST_ASSERT_EQUAL(3, e.syn.gateCount());
  e.keyUp('a'); TEST_ASSERT_EQUAL(0, e.syn.gateCount());
  e.chord = 2; e.keyDown('s', false); TEST_ASSERT_EQUAL(4, e.syn.gateCount());
  e.keyDown('d', false); TEST_ASSERT_EQUAL(8, e.syn.gateCount());   // two seventh chords fill all 8 voices
  e.keyUp('s'); e.keyUp('d'); TEST_ASSERT_EQUAL(0, e.syn.gateCount());
}

void test_four_voice_polyphony_from_four_keys() {
  Engine e;
  const char ks[4] = {'a', 'd', 'g', 'j'};
  for (char c : ks) e.keyDown(c, false);
  TEST_ASSERT_EQUAL(4, e.syn.gateCount());
  int16_t b[CHUNK]; e.render(b, CHUNK);
  e.keyUp('d'); TEST_ASSERT_EQUAL(3, e.syn.gateCount());
  for (char c : ks) e.keyUp(c);
  TEST_ASSERT_EQUAL(0, e.syn.gateCount());
}

void test_key_to_sound_latency_is_one_chunk() {
  Engine e; e.syn.wave = SINE;
  int16_t b[CHUNK]; e.render(b, CHUNK);
  e.keyDown('a', false);
  e.render(b, CHUNK);
  int nz = -1; for (int i = 0; i < CHUNK; i++) if (b[i] != 0) { nz = i; break; }
  TEST_ASSERT_TRUE(nz >= 0 && nz < 8);   // sound starts inside the very first chunk after the key
}

void test_shift_sharp_and_octave() {
  Engine e; e.addOct(1); e.addTrans(2);
  e.keyDown('a', true);
  TEST_ASSERT_EQUAL(60 + 12 + 2 + 1, (int)e.syn.v[0].midi);
  e.addOct(10); TEST_ASSERT_EQUAL(2, e.oct);
  e.addOct(-10); TEST_ASSERT_EQUAL(-2, e.oct);
}

void test_looper_records_and_replays() {
  Looper l; LoopEv out[16];
  l.press(FS * 2);
  TEST_ASSERT_EQUAL(Looper::REC, l.ph);
  l.advance(FS / 2, out, 16);
  l.record(60, true);
  l.advance(FS / 4, out, 16);
  l.record(60, false);
  l.record(64, true);                 // never released: must be closed at the loop end
  l.advance(FS * 2, out, 16);         // runs past the end -> PLAY
  TEST_ASSERT_EQUAL(Looper::PLAY, l.ph);
  TEST_ASSERT_EQUAL(4, l.n);
  TEST_ASSERT_EQUAL(false, l.ev[3].on);
  TEST_ASSERT_EQUAL(l.len - 1, l.ev[3].pos);
  // replay one full loop in small windows and collect what fires
  l.pos = 0; int got = 0; std::vector<uint32_t> at; uint32_t t = 0;
  for (uint32_t i = 0; i < l.len; i += CHUNK) {
    int c = l.advance(CHUNK, out, 16);
    for (int k = 0; k < c; k++) { got++; at.push_back(i); }
    t = i;
  }
  (void)t;
  TEST_ASSERT_EQUAL(4, got);
  TEST_ASSERT_TRUE(at[0] <= (uint32_t)FS / 2 && at[0] + CHUNK > (uint32_t)FS / 2);
}

void test_looper_short_press_cancels_and_overdub_cycle() {
  Looper l; l.press(FS); l.advance(100, nullptr, 0); l.press(FS);
  TEST_ASSERT_EQUAL(Looper::OFF, l.ph); TEST_ASSERT_EQUAL(0, l.n);
  l.press(FS * 2); LoopEv o[4]; l.advance(FS, o, 4); l.record(60, true); l.advance(FS / 2, o, 4); l.record(60, false);
  l.press(0);                           // early finish
  TEST_ASSERT_EQUAL(Looper::PLAY, l.ph);
  TEST_ASSERT_TRUE(l.len >= (uint32_t)FS);
  l.press(0); TEST_ASSERT_EQUAL(Looper::OVR, l.ph);
  l.press(0); TEST_ASSERT_EQUAL(Looper::PLAY, l.ph);
}

void test_engine_loop_plays_back_notes() {
  Engine e; e.clk.setBpm(240); e.clk.restart();
  e.loopPress();
  int16_t b[CHUNK];
  e.render(b, CHUNK);
  e.keyDown('a', false);
  for (int i = 0; i < 40; i++) e.render(b, CHUNK);
  e.keyUp('a');
  TEST_ASSERT_EQUAL(0, e.syn.gateCount());
  // run to the end of the 2-bar loop (32 ticks at 240 bpm = 2 s) and into the second pass
  int loopVoices = 0;
  for (int i = 0; i < FS * 3 / CHUNK; i++) {
    e.render(b, CHUNK);
    for (int k = 0; k < NV; k++) if (e.syn.v[k].key == ID_LOOP + 60 && e.syn.v[k].gate) loopVoices = 1;
  }
  TEST_ASSERT_EQUAL(Looper::PLAY, e.lp.ph);
  TEST_ASSERT_EQUAL(1, loopVoices);
  e.clearLoop();
  TEST_ASSERT_EQUAL(Looper::OFF, e.lp.ph);
  // bpm is locked while a loop exists
  e.loopPress(); e.setBpm(100); TEST_ASSERT_EQUAL_FLOAT(240, e.clk.bpm);
}

void test_tilt_controls_vibrato_and_filter() {
  Engine e;
  e.setTilt(0, 0); e.applyTilt();
  TEST_ASSERT_EQUAL_FLOAT(0, e.syn.vibCents); TEST_ASSERT_EQUAL_FLOAT(0, e.syn.cutoff);
  e.setTilt(0.5f, 0); e.applyTilt();
  TEST_ASSERT_TRUE(e.syn.vibCents > 20 && e.syn.vibCents <= 60);
  e.setTilt(0, 0.9f); e.applyTilt();
  TEST_ASSERT_TRUE(e.syn.cutoff > 300 && e.syn.cutoff < 600);
  e.tiltOn = false; e.applyTilt();
  TEST_ASSERT_EQUAL_FLOAT(0, e.syn.vibCents); TEST_ASSERT_EQUAL_FLOAT(0, e.syn.cutoff);
}

void test_filter_darkens_and_vibrato_moves_pitch() {
  Synth a, b; a.wave = b.wave = SAW; a.noteOn(1, 72); b.noteOn(1, 72); b.cutoff = 400;
  auto xa = renderSecs(a, 0.3f), xb = renderSecs(b, 0.3f);
  double ea = 0, eb = 0; for (size_t i = 2000; i < xa.size(); i++) { ea += (double)xa[i] * xa[i]; eb += (double)xb[i] * xb[i]; }
  TEST_ASSERT_TRUE(eb < ea * 0.5);
  Synth v; v.wave = SINE; v.vibCents = 50; v.noteOn(1, 69);
  auto xv = renderSecs(v, 2.0f);
  double f = measureHz(xv, FS / 10);
  TEST_ASSERT_TRUE(fabs(centsOff(f, 440.0)) < 10.0);   // vibrato is symmetric around the pitch
}

// ---- game
static void playPhrase(Game& g) {
  while (g.ph == Game::SHOW) g.step(0.01f);
}
void test_game_levels_grow_and_phrase_extends() {
  Game g; g.start(1234);
  TEST_ASSERT_EQUAL(1, g.level); TEST_ASSERT_EQUAL(3, g.len);
  int prev[Game::MAXLEN];
  for (int lv = 1; lv <= 10; lv++) {
    playPhrase(g);
    TEST_ASSERT_EQUAL(Game::TURN, g.ph);
    TEST_ASSERT_EQUAL(lv + 2, g.len);
    for (int i = 0; i < g.len; i++) {
      TEST_ASSERT_TRUE(g.seq[i] >= 0 && g.seq[i] < Game::poolFor(lv));
      if (lv > 1 && i < lv + 1) TEST_ASSERT_EQUAL(prev[i], g.seq[i]);   // earlier part of the phrase is kept
      prev[i] = g.seq[i];
    }
    int n = g.len;
    for (int i = 0; i < n; i++) {
      int r = g.press(g.seq[i]);
      TEST_ASSERT_EQUAL(i == n - 1 ? 2 : 1, r);
    }
    TEST_ASSERT_EQUAL(Game::WIN, g.ph);
    TEST_ASSERT_EQUAL(lv + 1, g.level);
    TEST_ASSERT_EQUAL(lv, g.best);
    g.step(Game::WIN_T + 0.01f);
    TEST_ASSERT_EQUAL(Game::SHOW, g.ph);
  }
}

void test_game_mistake_resets_to_level_one() {
  Game g; g.start(99);
  for (int lv = 1; lv <= 4; lv++) { playPhrase(g); for (int i = 0, n = g.len; i < n; i++) g.press(g.seq[i]); g.step(1.0f); }
  playPhrase(g);
  TEST_ASSERT_EQUAL(5, g.level);
  int wrong = (g.seq[0] + 1) % Game::poolFor(g.level);
  TEST_ASSERT_EQUAL(0, g.press(wrong));
  TEST_ASSERT_EQUAL(Game::FAIL, g.ph);
  TEST_ASSERT_EQUAL(5, g.lastLevel);
  TEST_ASSERT_EQUAL(-1, g.press(g.seq[0]));       // keys are ignored while the failure shows
  g.step(Game::FAIL_T + 0.01f);
  TEST_ASSERT_EQUAL(1, g.level); TEST_ASSERT_EQUAL(3, g.len); TEST_ASSERT_EQUAL(Game::SHOW, g.ph);
  TEST_ASSERT_EQUAL(4, g.best);                   // the record survives the reset
}

void test_game_mistake_midway_also_fails() {
  Game g; g.start(7); playPhrase(g);
  g.press(g.seq[0]); g.press(g.seq[1]);
  TEST_ASSERT_EQUAL(0, g.press((g.seq[2] + 1) % Game::poolFor(1)));
  TEST_ASSERT_EQUAL(Game::FAIL, g.ph);
}

void test_game_presses_ignored_while_showing() {
  Game g; g.start(5);
  TEST_ASSERT_EQUAL(-1, g.press(0));
  TEST_ASSERT_EQUAL(Game::SHOW, g.ph);
}

void test_game_show_timing_and_pool() {
  Game g; g.start(42);
  int first = g.step(0.1f); TEST_ASSERT_EQUAL(-1, first);   // lead-in silence
  float t = 0.1f; int sounded = 0, prev = -1, notes = 0;
  while (g.ph == Game::SHOW) {
    int d = g.step(0.01f); t += 0.01f;
    if (d >= 0) { sounded++; if (prev < 0) notes++; }
    prev = d;
  }
  TEST_ASSERT_EQUAL(3, notes);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, Game::LEAD_T + 3 * Game::NOTE_T, t);
  TEST_ASSERT_EQUAL(5, Game::poolFor(1)); TEST_ASSERT_EQUAL(9, Game::poolFor(20));
  TEST_ASSERT_EQUAL(32, Game::lenFor(500));
}

void test_game_bot_reaches_level_20() {
  Game g; g.start(31337);
  for (int step = 0; step < 100000 && g.level < 20; step++) {
    if (g.ph == Game::TURN) { g.press(g.seq[g.pos]); } else g.step(0.05f);
  }
  TEST_ASSERT_EQUAL(20, g.level);
}

void test_engine_game_keys_by_pitch() {
  Engine e; e.startGame(77);
  int16_t b[CHUNK];
  while (e.gm.ph != Game::TURN) e.render(b, CHUNK);
  // middle row a..l = pool 0..8; the top row q,w repeat pool 7,8 by pitch (C5, D5)
  const char mid[] = "asdfghjkl";
  int first = e.gm.seq[0];
  char c = mid[first];
  e.keyDown(c, false);
  TEST_ASSERT_EQUAL(1, e.gm.pos);
  e.keyUp(c);
  e.stopGame();
  TEST_ASSERT_FALSE(e.gameOn);
  Engine f; f.startGame(5);
  while (f.gm.ph != Game::TURN) f.render(b, CHUNK);
  f.gm.seq[0] = 7;          // C5
  f.keyDown('q', false);    // top row first key is C5
  TEST_ASSERT_EQUAL(1, f.gm.pos);
  Engine w; w.startGame(5);
  while (w.gm.ph != Game::TURN) w.render(b, CHUNK);
  w.gm.seq[0] = 0;
  w.keyDown('z', false);    // a note outside the pool
  TEST_ASSERT_EQUAL(Game::FAIL, w.gm.ph);
  TEST_ASSERT_TRUE(w.gameFlash > 0);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a4_is_440);
  RUN_TEST(test_wave_frequency_within_half_cent);
  RUN_TEST(test_a4_each_wave_is_440_within_half_cent);
  RUN_TEST(test_noise_changes_at_note_rate);
  RUN_TEST(test_adsr_no_jumps);
  RUN_TEST(test_adsr_release_midattack_and_retrigger_continue_from_level);
  RUN_TEST(test_voice_audio_has_no_clicks);
  RUN_TEST(test_square_attack_is_softened_too);
  RUN_TEST(test_polyphony_and_stealing);
  RUN_TEST(test_steal_is_continuous);
  RUN_TEST(test_layout_all_letters_are_notes);
  RUN_TEST(test_chords_are_diatonic);
  RUN_TEST(test_clock_steps_follow_bpm);
  RUN_TEST(test_drum_machine_walks_8_steps_per_bar);
  RUN_TEST(test_drum_pattern_edits_change_sound);
  RUN_TEST(test_arp_orders);
  RUN_TEST(test_arp_plays_held_notes_in_turn);
  RUN_TEST(test_chord_mode_sounds_three_and_four_voices);
  RUN_TEST(test_four_voice_polyphony_from_four_keys);
  RUN_TEST(test_key_to_sound_latency_is_one_chunk);
  RUN_TEST(test_shift_sharp_and_octave);
  RUN_TEST(test_looper_records_and_replays);
  RUN_TEST(test_looper_short_press_cancels_and_overdub_cycle);
  RUN_TEST(test_engine_loop_plays_back_notes);
  RUN_TEST(test_tilt_controls_vibrato_and_filter);
  RUN_TEST(test_filter_darkens_and_vibrato_moves_pitch);
  RUN_TEST(test_game_levels_grow_and_phrase_extends);
  RUN_TEST(test_game_mistake_resets_to_level_one);
  RUN_TEST(test_game_mistake_midway_also_fails);
  RUN_TEST(test_game_presses_ignored_while_showing);
  RUN_TEST(test_game_show_timing_and_pool);
  RUN_TEST(test_game_bot_reaches_level_20);
  RUN_TEST(test_engine_game_keys_by_pitch);
  return UNITY_END();
}
