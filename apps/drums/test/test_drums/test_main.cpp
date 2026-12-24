#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>
#include <algorithm>
#include "app.h"
using namespace dm;

void setUp() {}
void tearDown() {}

static bool ascii(const char* s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return false; return true; }

// ------------------------------------------------------------------ presets
void test_presets_count_and_shape() {
  TEST_ASSERT_TRUE(NSTYLES >= 20);
  int total = 0;
  for (int s = 0; s < NSTYLES; s++) {
    const Style& st = STYLES[s];
    TEST_ASSERT_TRUE(st.nvar >= 2 && st.nvar <= 4);
    TEST_ASSERT_TRUE(st.bpm >= BPM_MIN && st.bpm <= BPM_MAX);
    TEST_ASSERT_TRUE(st.swing <= SWING_MAX);
    TEST_ASSERT_TRUE(st.kit < NKITS);
    for (int v = 0; v < st.nvar; v++) {
      Pat p;
      if (!loadPreset(s, v, p)) { printf("bad preset %s %d\n", st.en, v); TEST_FAIL_MESSAGE("preset does not parse"); }
      TEST_ASSERT_FALSE(p.empty());
      int hits = 0; for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) hits += p.s[t][i] != 0;
      TEST_ASSERT_TRUE(hits >= 4);
      total++;
    }
    TEST_ASSERT_EQUAL(0, loadPreset(s, st.nvar, *(new Pat)) ? 1 : 0);   // out of range variation is refused
  }
  printf("styles %d, presets %d\n", NSTYLES, total);
  TEST_ASSERT_TRUE(total >= 60);
}
void test_presets_cover_requested_styles() {
  const char* need[] = {"House", "Techno", "Hip-hop", "Trap", "Drum&Bass", "Breakbeat", "Dubstep", "Reggae", "Reggaeton", "Latin/Bossa",
                        "Samba", "Funk", "Disco", "Rock", "Metal", "Jazz swing", "Lo-fi", "Afrobeat", "Garage", "Electro"};
  for (const char* n : need) {
    bool found = false;
    for (int s = 0; s < NSTYLES; s++) if (!strcmp(STYLES[s].en, n)) found = true;
    if (!found) printf("missing %s\n", n);
    TEST_ASSERT_TRUE(found);
  }
}
void test_style_names_languages() {
  for (int s = 0; s < NSTYLES; s++) {
    TEST_ASSERT_TRUE(ascii(STYLES[s].en));
    TEST_ASSERT_FALSE(ascii(STYLES[s].ru));
    TEST_ASSERT_TRUE(tw(STYLES[s].ru, 2) <= 140);   // fits the header
    TEST_ASSERT_TRUE(tw(STYLES[s].en, 2) <= 140);
  }
}
void test_parse_rejects_garbage() {
  Pat p;
  TEST_ASSERT_FALSE(parsePattern("", p));
  TEST_ASSERT_FALSE(parsePattern("X...X...X...X.../................/", p));
  TEST_ASSERT_FALSE(parsePattern("X...X...X...X..Z/................/................/................/................/................/................/................", p));
  TEST_ASSERT_FALSE(parsePattern("X...X...X...X.../................/................/................/................/................/................/................:q", p));
  TEST_ASSERT_TRUE(parsePattern("X...X...X...X.../................/................/................/................/................/................/................:cs", p));
  TEST_ASSERT_EQUAL(F_SHAKER | F_CONGA, p.flags);
}

// ------------------------------------------------------------------ sound
static void renderAll(Engine& e, int n, std::vector<int16_t>& out) {
  out.resize(n);
  for (int i = 0; i < n; i += CHUNK) e.render(out.data() + i, std::min(CHUNK, n - i));
}
static double energy(const std::vector<int16_t>& v, int a, int b) {
  double s = 0; for (int i = a; i < b && i < (int)v.size(); i++) s += (double)v[i] * v[i]; return s / (b - a);
}
void test_every_voice_every_kit_sounds_and_decays() {
  for (int k = 0; k < NKITS; k++) {
    for (int t = 0; t < NT; t++) for (int variant = 0; variant < 2; variant++) {
      Engine e; e.vo.setKit(k);
      for (int i = 0; i < NT; i++) e.tvol[i] = 10;
      e.preview(t, 3);
      if (variant) e.vo.conga = true;
      std::vector<int16_t> o; renderAll(e, FS * 3 / 2, o);
      double early = energy(o, 0, 3200), late = energy(o, FS * 3 / 2 - 3200, FS * 3 / 2);
      int peak = 0; for (int16_t x : o) peak = std::max(peak, abs((int)x));
      if (early < 1e5 || peak > 32000 || late > early * 0.01) printf("kit %s track %d early %.0f late %.0f peak %d\n", kit(k).name, t, early, late, peak);
      TEST_ASSERT_TRUE(early > 1e5);          // audible
      TEST_ASSERT_TRUE(peak <= 32000);        // never clips
      TEST_ASSERT_TRUE(late < early * 0.01);  // dies away (also true for the open hat and clap tails)
    }
  }
}
void test_all_presets_render_finite_and_unclipped() {
  for (int s = 0; s < NSTYLES; s++) for (int v = 0; v < STYLES[s].nvar; v++) {
    Engine e; e.queue(s, v); e.start();
    std::vector<int16_t> o; renderAll(e, FS * 4, o);
    int peak = 0; double mean = 0;
    for (int16_t x : o) { peak = std::max(peak, abs((int)x)); mean += x; }
    mean /= o.size();
    if (peak > 32000 || peak < 3000 || fabs(mean) > 600) printf("%s v%d peak %d mean %.1f\n", STYLES[s].en, v, peak, mean);
    TEST_ASSERT_TRUE(peak <= 32000);
    TEST_ASSERT_TRUE(peak >= 3000);
    TEST_ASSERT_TRUE(fabs(mean) < 600);
  }
}
void test_loud_pattern_does_not_clip() {
  Engine e; for (int t = 0; t < NT; t++) { e.tvol[t] = 10; for (int i = 0; i < NS; i++) e.setStep(t, i, 3); }
  e.start(); e.setBpm(200);
  std::vector<int16_t> o; renderAll(e, FS * 3, o);
  int peak = 0; for (int16_t x : o) peak = std::max(peak, abs((int)x));
  TEST_ASSERT_TRUE(peak <= 32000);
}

// ------------------------------------------------------------------ timing
// ideal start time (samples) of the k-th step since start, computed independently of the engine
static double idealAt(long k, double bpm, int swing, bool eighth = false) {
  double d = FS * 60.0 / bpm / (eighth ? 2 : 4), sw = swing / 100.0;
  return (k / 2) * 2 * d + ((k & 1) ? d * (1 + sw) : 0);
}
static std::vector<StepEv> runTrace(Engine& e, int seconds, int chunkMode, unsigned seed = 7) {
  std::vector<StepEv> buf(20000);
  e.trace = buf.data(); e.traceN = 0; e.traceCap = (int)buf.size();
  e.start();
  long total = (long)seconds * FS, done = 0;
  std::vector<int16_t> o(CHUNK);
  srand(seed);
  while (done < total) {
    int n = chunkMode == 0 ? CHUNK : chunkMode == 1 ? 1 + rand() % CHUNK : chunkMode;
    if (n > CHUNK) n = CHUNK;
    e.render(o.data(), n); done += n;
  }
  e.trace = nullptr;
  buf.resize(e.traceN);
  return buf;
}
void test_timing_jitter_all_tempos_and_swings() {
  double worst = 0;
  for (int bpm : {60, 77, 95, 120, 128, 174, 200}) for (int sw : {0, 8, 22, 33, 50}) {
    Engine e; for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e.setStep(t, i, 0);   // silence: only the clock is under test
    e.setBpm(bpm); e.setSwing(sw);
    auto tr = runTrace(e, 60, 1);
    long expect = (long)floor((60.0 * FS - 1) / (FS * 60.0 / bpm / 4) ) ;
    TEST_ASSERT_TRUE((long)tr.size() >= expect - 2);
    for (size_t k = 0; k < tr.size(); k++) {
      TEST_ASSERT_EQUAL((int)(k & 15), tr[k].step);
      double err = (double)tr[k].at - idealAt((long)k, bpm, sw);
      worst = std::max(worst, fabs(err));
      if (fabs(err) > 0.5001) printf("bpm %d sw %d step %zu err %.3f\n", bpm, sw, k, err);
      TEST_ASSERT_TRUE(fabs(err) <= 0.5001);   // rounding to a sample is the only error: 15.6 microseconds at 32 kHz
    }
  }
  printf("worst step error %.3f sample (%.1f us)\n", worst, worst * 1e6 / FS);
}
void test_timing_independent_of_chunk_size() {
  Engine a, b, c;
  for (Engine* e : {&a, &b, &c}) { e->setBpm(133); e->setSwing(27); }
  auto ta = runTrace(a, 40, 0), tb = runTrace(b, 40, 1, 99), tc = runTrace(c, 40, 17);
  TEST_ASSERT_EQUAL(ta.size(), tb.size()); TEST_ASSERT_EQUAL(ta.size(), tc.size());
  for (size_t k = 0; k < ta.size(); k++) { TEST_ASSERT_EQUAL_UINT64(ta[k].at, tb[k].at); TEST_ASSERT_EQUAL_UINT64(ta[k].at, tc[k].at); }
}
void test_no_drift_over_ten_minutes() {
  Engine e; e.setBpm(127); e.setSwing(18);
  for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e.setStep(t, i, 0);
  e.start();
  long total = 600L * FS, done = 0; std::vector<int16_t> o(CHUNK);
  StepEv last{0, 0, 0}; static std::vector<StepEv> buf(1); e.trace = buf.data(); e.traceCap = 1;
  long steps = 0;
  while (done < total) { e.render(o.data(), CHUNK); done += CHUNK; }
  steps = (long)(e.bars - 1) * 16 + e.step;   // fired steps so far (bars counts bar starts)
  // time of the last fired step vs its ideal; the engine's own next time must equal the ideal time of the next step
  double ideal = idealAt(steps, 127, 18);
  printf("steps %ld, next-step error after 10 min: %.4f samples\n", steps, e.nextAt - ideal);
  TEST_ASSERT_TRUE(fabs(e.nextAt - ideal) < 0.01);
  (void)last;
}
void test_swing_ratio() {
  for (int sw : {0, 20, 33, 50}) {
    Engine e; e.setBpm(100); e.setSwing(sw);
    for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e.setStep(t, i, 0);
    auto tr = runTrace(e, 30, 0);
    double d = FS * 60.0 / 100 / 4;
    for (size_t k = 0; k + 1 < tr.size(); k++) {
      double len = (double)(tr[k + 1].at - tr[k].at);
      double want = (k & 1) ? d * (1 - sw / 100.0) : d * (1 + sw / 100.0);
      TEST_ASSERT_TRUE(fabs(len - want) <= 1.01);
    }
    // a pair of steps always lasts 2d: swing moves the offbeat, not the beat
    for (size_t k = 0; k + 2 < tr.size(); k += 2) TEST_ASSERT_TRUE(fabs((double)(tr[k + 2].at - tr[k].at) - 2 * d) <= 1.01);
  }
}
void test_tempo_change_midstream_is_smooth() {
  Engine e; for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e.setStep(t, i, 0);
  std::vector<StepEv> buf(5000); e.trace = buf.data(); e.traceCap = 5000;
  e.setBpm(100); e.start();
  std::vector<int16_t> o(CHUNK);
  for (int i = 0; i < 400; i++) { if (i == 150) e.setBpm(180); if (i == 300) e.setBpm(60); e.render(o.data(), CHUNK); }
  for (int k = 1; k < e.traceN; k++) TEST_ASSERT_TRUE(buf[k].at > buf[k - 1].at);
  double d100 = FS * 60.0 / 100 / 4, d180 = FS * 60.0 / 180 / 4;
  bool sawFast = false;
  for (int k = 1; k < e.traceN; k++) { double len = (double)(buf[k].at - buf[k - 1].at); if (fabs(len - d180) <= 1.01) sawFast = true; TEST_ASSERT_TRUE(len >= d180 - 1.01 && len <= 2 * d100 + 600); }
  TEST_ASSERT_TRUE(sawFast);
}
void test_bpm_and_swing_limits() {
  Engine e;
  e.setBpm(10); TEST_ASSERT_EQUAL_FLOAT(60, e.bpm);
  e.setBpm(500); TEST_ASSERT_EQUAL_FLOAT(200, e.bpm);
  e.setSwing(-3); TEST_ASSERT_EQUAL(0, e.swing);
  e.setSwing(99); TEST_ASSERT_EQUAL(50, e.swing);
}
void test_eighth_note_grid_for_jazz() {
  Engine e; e.queue(15, 0);
  TEST_ASSERT_TRUE(e.eighth());
  TEST_ASSERT_EQUAL_FLOAT(33, e.swing);
  TEST_ASSERT_EQUAL_FLOAT(140, e.bpm);
  double d = FS * 60.0 / 140 / 2;
  TEST_ASSERT_TRUE(fabs(e.baseLen() - d) < 1e-6);
}

// ------------------------------------------------------------------ switching, fills
// renders in small slices; calls f(lastStep) when the cursor moves
template <class F> static void runSteps(Engine& e, int slices, F f, int slice = 64) {
  std::vector<int16_t> o(slice); int seen = -2;
  for (int i = 0; i < slices; i++) { e.render(o.data(), slice); if (e.lastStep != seen) { seen = e.lastStep; f(seen); } }
}
void test_style_switch_only_on_bar_boundary() {
  Engine e; e.setBpm(120); e.start();
  std::vector<int16_t> o(64);
  e.render(o.data(), 64);
  int s0 = e.style;
  // queue in the middle of a bar
  int changedAtStep = -2, count = 0, seen = -2;
  bool queued = false;
  for (int i = 0; i < 6000 && count < 1; i++) {
    e.render(o.data(), 64);
    if (e.lastStep != seen) {
      seen = e.lastStep;
      if (seen == 6 && !queued) { e.nextStyle(1); queued = true; }
    }
    if (queued && e.style != s0 && changedAtStep == -2) { changedAtStep = e.lastStep; count++; }
  }
  TEST_ASSERT_EQUAL(0, changedAtStep);         // the new style started exactly at step 0
  TEST_ASSERT_EQUAL(1, e.style);
  TEST_ASSERT_EQUAL(0, e.pend);
  TEST_ASSERT_TRUE(e.playing);                 // never stopped
}
void test_variation_switch_keeps_bar_whole() {
  Engine e; e.setBpm(150); e.start();
  int var0 = e.var; std::vector<int> varAtStep(16, -1);
  bool queued = false; int bars = 0, seen = -2;
  std::vector<int16_t> o(64);
  for (int i = 0; i < 20000 && bars < 3; i++) {
    e.render(o.data(), 64);
    if (e.lastStep != seen) {
      seen = e.lastStep;
      if (seen == 0) bars++;
      if (seen == 9 && !queued) { e.nextVar(1); queued = true; }
      if (queued && bars == 1) varAtStep[seen] = e.var;
    }
  }
  for (int s = 9; s < 16; s++) TEST_ASSERT_EQUAL(var0, varAtStep[s]);   // unchanged until the bar ends
  TEST_ASSERT_EQUAL(var0 + 1, e.var);
}
void test_switch_when_stopped_is_immediate() {
  Engine e; e.queue(3, 1);
  TEST_ASSERT_EQUAL(3, e.style); TEST_ASSERT_EQUAL(1, e.var); TEST_ASSERT_EQUAL(0, e.pend);
  TEST_ASSERT_EQUAL_FLOAT(STYLES[3].bpm, e.bpm);   // tempo follows the style
  e.follow = false; e.setBpm(111); e.queue(4, 0);
  TEST_ASSERT_EQUAL_FLOAT(111, e.bpm);
}
void test_next_style_wraps_through_my_beat() {
  Engine e;
  for (int i = 0; i < NSTYLES; i++) e.nextStyle(1);
  TEST_ASSERT_EQUAL(MY_STYLE, e.style);
  e.nextStyle(1); TEST_ASSERT_EQUAL(0, e.style);
  e.nextStyle(-1); TEST_ASSERT_EQUAL(MY_STYLE, e.style);
  e.queue(0, 0); e.nextVar(-1); TEST_ASSERT_EQUAL(STYLES[0].nvar - 1, e.var);
  e.nextVar(1); TEST_ASSERT_EQUAL(0, e.var);
}
static int hitsPerStep(Engine& e, int bars, std::vector<int>& per) {
  per.assign(16, 0);
  int prev = e.hits, seen = -2, b = 0;
  std::vector<int16_t> o(32);
  for (int i = 0; i < 400000; i++) {
    e.render(o.data(), 32);
    if (e.lastStep != seen) {
      seen = e.lastStep;
      if (seen == 0) b++;
      if (b > bars) break;
      per[seen] += e.hits - prev; prev = e.hits;   // the hits of a step are fired the moment the cursor moves onto it
    }
  }
  return b;
}
void test_fill_changes_end_of_bar_and_ends_with_crash() {
  Engine base; base.queue(13, 0); base.setBpm(200); base.start();
  std::vector<int> ref; hitsPerStep(base, 1, ref);
  Engine e; e.queue(13, 0); e.setBpm(200); e.start();
  std::vector<int16_t> o(32); int seen = -2, bars = 0, prev = 0;
  std::vector<int> per(16, 0), nextBar(16, 0);
  bool armed = false; int fillSteps = 0;
  for (int i = 0; i < 400000 && bars < 3; i++) {
    e.render(o.data(), 32);
    if (e.lastStep != seen) {
      seen = e.lastStep;
      if (seen == 0) bars++;
      if (bars == 3) break;
      if (bars == 1) per[seen] += e.hits - prev;
      if (bars == 2) nextBar[seen] += e.hits - prev;
      prev = e.hits;
      if (seen == 2 && !armed) { e.fill(); armed = true; }
      if (e.fillOn) fillSteps++;
    }
  }
  TEST_ASSERT_TRUE(armed);
  TEST_ASSERT_TRUE(fillSteps >= 4);
  for (int s = 0; s < 12; s++) TEST_ASSERT_EQUAL(ref[s], per[s]);          // the bar is untouched until the fill starts
  TEST_ASSERT_TRUE(per[13] + per[14] + per[15] > ref[13] + ref[14] + ref[15]);   // snare roll
  TEST_ASSERT_TRUE(nextBar[0] > ref[0]);                                   // crash + kick on the first step after the fill
  for (int s = 1; s < 12; s++) TEST_ASSERT_EQUAL(ref[s], nextBar[s]);      // and then the normal groove again
  TEST_ASSERT_EQUAL(1, e.fillType);   // the next press plays another kind of fill
}
void test_fill_types_differ_and_stay_in_the_last_steps() {
  for (int type = 0; type < 4; type++) {
    Engine e; e.queue(0, 0); e.fillType = type;
    int from = Engine::fillStart(type);
    TEST_ASSERT_TRUE(from >= 8 && from <= 12);
    int changed = 0;
    for (int s = 0; s < 16; s++) for (int t = 0; t < NT; t++) {
      e.fillOn = true; e.fillFrom = from;
      int lvl, p; bool over = e.fillHit(t, s, lvl, p);
      if (s < from) continue;
      if (over && lvl != e.cur.s[t][s]) changed++;
    }
    TEST_ASSERT_TRUE(changed > 0);
  }
}

// ------------------------------------------------------------------ mixer
void test_mute_and_solo_silence_tracks() {
  Engine e; for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e.setStep(t, i, 0);
  for (int i = 0; i < NS; i += 4) e.setStep(KICK, i, 3);
  for (int i = 2; i < NS; i += 4) e.setStep(CHAT, i, 3);
  e.setBpm(120); e.start();
  std::vector<int16_t> o; renderAll(e, FS * 2, o);
  double all = energy(o, 4000, FS * 2);
  TEST_ASSERT_TRUE(all > 1e4);
  e.toggleMute(KICK); e.toggleMute(CHAT);
  renderAll(e, FS / 2, o);   // let the smoothing settle
  renderAll(e, FS * 2, o);
  TEST_ASSERT_TRUE(energy(o, 0, FS * 2) < 1.0);
  e.toggleMute(KICK); e.toggleMute(CHAT);
  e.toggleSolo(CHAT);
  TEST_ASSERT_FALSE(e.audible(KICK)); TEST_ASSERT_TRUE(e.audible(CHAT));
  e.toggleSolo(CHAT);
  TEST_ASSERT_TRUE(e.audible(KICK));
  e.toggleMute(KICK); e.toggleSolo(KICK);
  TEST_ASSERT_TRUE(e.audible(KICK));   // solo beats mute
}
void test_track_volume_scales_output() {
  Engine a, b;
  for (Engine* e : {&a, &b}) { for (int t = 0; t < NT; t++) for (int i = 0; i < NS; i++) e->setStep(t, i, 0); e->setStep(KICK, 0, 3); e->setBpm(60); e->start(); }
  a.tvol[KICK] = 10; b.tvol[KICK] = 4;
  std::vector<int16_t> oa, ob; renderAll(a, 8000, oa); renderAll(b, 8000, ob);
  double ea = energy(oa, 0, 8000), eb = energy(ob, 0, 8000);
  TEST_ASSERT_TRUE(ea > eb * 3);
  b.tvol[KICK] = 0; renderAll(b, 4000, ob); renderAll(b, 8000, ob);
  TEST_ASSERT_TRUE(energy(ob, 0, 8000) < 1.0);
}
void test_hat_choke() {
  Engine e;
  e.tvol[OHAT] = 10; e.tvol[CHAT] = 10;
  e.vo.hit(OHAT, 3);
  std::vector<int16_t> o; renderAll(e, 3200, o);
  double open = energy(o, 2000, 3200);
  e.vo.hit(CHAT, 2);
  renderAll(e, 3200, o);
  double chk = energy(o, 1500, 3200);
  TEST_ASSERT_TRUE(chk < open * 0.6);
}

// ------------------------------------------------------------------ user beats
void test_edit_copies_preset_into_free_slot() {
  Engine e; e.queue(13, 1);
  Pat before = e.cur;
  int slot = e.beginEdit();
  TEST_ASSERT_EQUAL(0, slot);
  TEST_ASSERT_EQUAL(MY_STYLE, e.style); TEST_ASSERT_EQUAL(0, e.var);
  TEST_ASSERT_TRUE(e.used[0]);
  TEST_ASSERT_EQUAL_MEMORY(&before, &e.my[0], sizeof(Pat));
  TEST_ASSERT_EQUAL(KDEEP == e.myKit ? KDEEP : e.myKit, e.myKit);
  TEST_ASSERT_EQUAL(KACOUSTIC, e.myKit);   // the kit of the style it was copied from
  e.setStep(2, 5, 3);
  TEST_ASSERT_EQUAL(3, e.cur.s[2][5]); TEST_ASSERT_EQUAL(3, e.my[0].s[2][5]);
  TEST_ASSERT_TRUE(e.slotDirty & 1);
  // the original preset is untouched
  Pat p; loadPreset(13, 1, p); TEST_ASSERT_EQUAL(before.s[2][5], p.s[2][5]);
  // next edit from a preset goes to the next free slot
  e.queue(0, 0); TEST_ASSERT_EQUAL(1, e.beginEdit());
  // an empty slot starts as a copy, a used one is loaded
  e.editSlot(4); TEST_ASSERT_TRUE(e.used[4]); TEST_ASSERT_EQUAL_MEMORY(&e.my[1], &e.my[4], sizeof(Pat));
  e.editSlot(0); TEST_ASSERT_EQUAL(3, e.cur.s[2][5]);
}
void test_edit_input_bounds_and_slots_full() {
  Engine e;
  e.setStep(-1, 0, 1); e.setStep(0, 16, 1); e.setStep(0, 0, 4); e.setStep(8, 0, 1);   // ignored, no crash
  for (int i = 0; i < NSLOTS; i++) { e.queue(i, 0); e.beginEdit(); e.queue(i, 0); }
  e.queue(2, 0);
  TEST_ASSERT_EQUAL(0, e.beginEdit());   // all used: slot 1 is reused
}
void test_clear_slot_and_flags() {
  Engine e; e.queue(0, 0); e.beginEdit();
  e.setFlags(F_SHAKER | F_CONGA);
  TEST_ASSERT_EQUAL(3, e.my[0].flags);
  e.clearSlot(0);
  TEST_ASSERT_FALSE(e.used[0]); TEST_ASSERT_TRUE(e.cur.empty());
}
void test_saved_roundtrip_and_validation() {
  Engine e1; App a1(e1);
  a1.lang = 1; e1.setBpm(143); e1.setSwing(15); e1.follow = false; e1.tvol[3] = 2; e1.mute = 0x24;
  e1.queue(7, 1); e1.queue(5, 0); e1.beginEdit(); e1.setStep(1, 3, 3); e1.myKit = KLOFI;
  Saved s = a1.pack();
  TEST_ASSERT_TRUE(validSaved(s));
  Pat slots[NSLOTS]; bool used[NSLOTS];
  for (int i = 0; i < NSLOTS; i++) { slots[i] = e1.my[i]; used[i] = e1.used[i]; }
  Engine e2; App a2(e2);
  a2.restore(&s, slots, used);
  TEST_ASSERT_EQUAL(1, a2.lang);
  TEST_ASSERT_EQUAL_FLOAT(143, e2.bpm); TEST_ASSERT_EQUAL(15, e2.swing); TEST_ASSERT_FALSE(e2.follow);
  TEST_ASSERT_EQUAL(2, e2.tvol[3]); TEST_ASSERT_EQUAL(0x24, e2.mute);
  TEST_ASSERT_EQUAL(MY_STYLE, e2.style); TEST_ASSERT_EQUAL(0, e2.var);
  TEST_ASSERT_EQUAL(3, e2.cur.s[1][3]);
  TEST_ASSERT_EQUAL(KLOFI, e2.myKit);
  TEST_ASSERT_EQUAL(0, e2.slotDirty);
  // corrupted data is refused
  Saved bad = s; bad.bpm = 30; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.style = 99; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.var = 9; bad.style = 2; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.tvol[0] = 11; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.ver = 2; TEST_ASSERT_FALSE(validSaved(bad));
  Pat junk = slots[0]; junk.s[3][3] = 9; TEST_ASSERT_FALSE(validSlot(junk));
  junk = slots[0]; junk.flags = 200; TEST_ASSERT_FALSE(validSlot(junk));
  Engine e3; App a3(e3); Pat jslots[NSLOTS]; bool jused[NSLOTS] = {true};
  jslots[0] = junk; a3.restore(nullptr, jslots, jused);
  TEST_ASSERT_FALSE(e3.used[0]);
}

// ------------------------------------------------------------------ app keys
static Input K(char c) { Input i; i.ch = c; return i; }
static uint32_t T0 = 1000;
static void press(App& a, const Input& in) { a.update(in, T0 += 50); }
static Input arrow(char d) { Input i; if (d == 'u') i.up = true; if (d == 'd') i.down = true; if (d == 'l') i.left = true; if (d == 'r') i.right = true; return i; }
static Input okIn() { Input i; i.ok = true; return i; }
static Input spaceIn() { Input i; i.space = true; return i; }
static Input backIn() { Input i; i.back = true; return i; }

void test_app_style_variation_keys() {
  Engine e; App a(e);
  press(a, arrow('r')); TEST_ASSERT_EQUAL(1, e.style);
  press(a, arrow('r')); TEST_ASSERT_EQUAL(2, e.style);
  press(a, arrow('l')); TEST_ASSERT_EQUAL(1, e.style);
  press(a, arrow('u')); TEST_ASSERT_EQUAL(1, e.var);
  press(a, arrow('d')); press(a, arrow('d')); TEST_ASSERT_EQUAL(STYLES[1].nvar - 1, e.var);
  // playing: the switch is queued
  e.start(); std::vector<int16_t> o(64); e.render(o.data(), 64);
  press(a, arrow('r'));
  TEST_ASSERT_EQUAL(1, e.style); TEST_ASSERT_EQUAL(2, e.pendStyle());
  press(a, arrow('r')); TEST_ASSERT_EQUAL(3, e.pendStyle());   // several presses before the bar ends: the last wins
}
void test_app_transport_and_list() {
  Engine e; App a(e);
  press(a, spaceIn()); std::vector<int16_t> o(64); e.render(o.data(), 64);
  TEST_ASSERT_TRUE(e.playing);
  press(a, spaceIn()); e.render(o.data(), 64);
  TEST_ASSERT_FALSE(e.playing);
  press(a, okIn()); TEST_ASSERT_EQUAL(App::LIST, a.scr);
  for (int i = 0; i < 5; i++) press(a, arrow('d'));
  press(a, okIn()); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  TEST_ASSERT_EQUAL(5, e.style);
  press(a, okIn()); press(a, arrow('u')); press(a, arrow('u'));   // wraps upward from the first rows
  TEST_ASSERT_EQUAL(3, a.listSel);
  press(a, backIn()); TEST_ASSERT_EQUAL(App::PLAY, a.scr); TEST_ASSERT_EQUAL(5, e.style);
}
void test_app_tempo_keys_and_tap() {
  Engine e; App a(e);
  e.setBpm(100);
  press(a, K(']')); TEST_ASSERT_EQUAL_FLOAT(101, e.bpm);
  press(a, K('[')); press(a, K('[')); TEST_ASSERT_EQUAL_FLOAT(99, e.bpm);
  // hold ] : repeat after 400 ms, +5 per step after 1.5 s
  Input h; h.held = ']';
  uint32_t t = 5000; Input d; d.ch = ']'; d.held = ']'; a.update(d, t);
  float b0 = e.bpm;
  for (int i = 0; i < 20; i++) { t += 20; a.update(h, t); }          // 400 ms
  TEST_ASSERT_TRUE(e.bpm > b0 - 0.01f && e.bpm <= b0 + 2);
  for (int i = 0; i < 80; i++) { t += 20; a.update(h, t); }          // up to 2 s
  TEST_ASSERT_TRUE(e.bpm > b0 + 10);
  a.update(Input(), t + 20);
  float b1 = e.bpm; for (int i = 0; i < 20; i++) { t += 20; a.update(Input(), t); }
  TEST_ASSERT_EQUAL_FLOAT(b1, e.bpm);   // released: stops
  for (int i = 0; i < 500; i++) press(a, K(']'));
  TEST_ASSERT_EQUAL_FLOAT(200, e.bpm);
  for (int i = 0; i < 500; i++) press(a, K('['));
  TEST_ASSERT_EQUAL_FLOAT(60, e.bpm);
  // tap tempo: 500 ms apart = 120 BPM
  a.update(K('t'), 20000); a.update(K('t'), 20500); a.update(K('t'), 21000); a.update(K('t'), 21500);
  TEST_ASSERT_TRUE(fabs(e.bpm - 120) < 0.5);
  a.update(K('t'), 30000);   // a long pause starts over
  TEST_ASSERT_TRUE(fabs(e.bpm - 120) < 0.5);
}
void test_app_swing_mute_solo_keys() {
  Engine e; App a(e);
  press(a, K('w')); press(a, K('w')); TEST_ASSERT_EQUAL(10, e.swing);
  press(a, K('q')); TEST_ASSERT_EQUAL(5, e.swing);
  for (int i = 0; i < 20; i++) press(a, K('w'));
  TEST_ASSERT_EQUAL(50, e.swing);
  press(a, K('3')); TEST_ASSERT_EQUAL(1 << 2, e.mute);
  press(a, K('3')); TEST_ASSERT_EQUAL(0, e.mute);
  press(a, K('@')); TEST_ASSERT_EQUAL(1 << 1, e.solo);
  press(a, K('@')); TEST_ASSERT_EQUAL(0, e.solo);
  press(a, K('1')); press(a, K('&')); Input del; del.del = true; press(a, del);
  TEST_ASSERT_EQUAL(0, e.mute); TEST_ASSERT_EQUAL(0, e.solo);
}
void test_app_does_not_use_volume_keys() {
  // Fn + "-" / "=" are the shared volume; the app must not react to a bare "-" or "=" either
  Engine e; App a(e);
  e.setBpm(110); Saved before = a.pack();
  for (char c : {'-', '='}) for (App::Screen s : {App::PLAY, App::EDIT, App::MIX, App::LIST, App::MENU}) { a.scr = s; press(a, K(c)); }
  Saved after = a.pack();
  TEST_ASSERT_EQUAL_MEMORY(&before, &after, sizeof before);
}
void test_app_editor_flow() {
  Engine e; App a(e);
  e.queue(2, 0);
  press(a, K('e'));
  TEST_ASSERT_EQUAL(App::EDIT, a.scr); TEST_ASSERT_EQUAL(MY_STYLE, e.style);
  // move and set steps: Enter cycles off -> normal -> accent -> ghost -> off
  a.curT = 6; a.curS = 7;
  int start = e.cur.s[6][7];
  e.setStep(6, 7, 0);
  press(a, okIn()); TEST_ASSERT_EQUAL(2, e.cur.s[6][7]);
  press(a, okIn()); TEST_ASSERT_EQUAL(3, e.cur.s[6][7]);
  press(a, okIn()); TEST_ASSERT_EQUAL(1, e.cur.s[6][7]);
  press(a, okIn()); TEST_ASSERT_EQUAL(0, e.cur.s[6][7]);
  press(a, okIn()); press(a, Input{});
  Input del; del.del = true; press(a, del); TEST_ASSERT_EQUAL(0, e.cur.s[6][7]);
  (void)start;
  press(a, arrow('r')); TEST_ASSERT_EQUAL(8, a.curS);
  for (int i = 0; i < 8; i++) press(a, arrow('r')); TEST_ASSERT_EQUAL(0, a.curS);   // wraps
  press(a, arrow('l')); TEST_ASSERT_EQUAL(15, a.curS);
  press(a, arrow('u')); TEST_ASSERT_EQUAL(5, a.curT);
  a.curT = 0; press(a, arrow('u')); TEST_ASSERT_EQUAL(7, a.curT);
  // clear track
  a.curT = 0; press(a, K('c')); for (int i = 0; i < NS; i++) TEST_ASSERT_EQUAL(0, e.cur.s[0][i]);
  // clear all needs two presses
  press(a, K('v')); TEST_ASSERT_FALSE(e.cur.empty());
  press(a, K('v')); TEST_ASSERT_TRUE(e.cur.empty());
  // slot switch, flags, kit
  press(a, K('4')); TEST_ASSERT_EQUAL(3, e.var);
  press(a, K('h')); TEST_ASSERT_TRUE(e.cur.flags & F_SHAKER);
  press(a, K('g')); TEST_ASSERT_TRUE(e.cur.flags & F_CONGA);
  press(a, K('j')); TEST_ASSERT_TRUE(e.eighth());
  uint8_t k0 = e.myKit; press(a, K('k')); TEST_ASSERT_TRUE(e.myKit != k0);
  TEST_ASSERT_TRUE(e.slotDirty != 0);
  press(a, K('e')); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  TEST_ASSERT_TRUE(a.dirty);
  // the beat can be selected again from the style list
  e.queue(0, 0); e.queue(MY_STYLE, 3);
  TEST_ASSERT_TRUE(e.cur.flags & F_SHAKER);
}
void test_app_mixer_and_menu() {
  Engine e; App a(e);
  press(a, K('m')); TEST_ASSERT_EQUAL(App::MIX, a.scr);
  press(a, arrow('r')); press(a, arrow('r')); TEST_ASSERT_EQUAL(2, a.mixSel);
  int v = e.tvol[2]; press(a, arrow('u')); TEST_ASSERT_EQUAL(v + 1, e.tvol[2]);
  for (int i = 0; i < 20; i++) press(a, arrow('u')); TEST_ASSERT_EQUAL(10, e.tvol[2]);
  for (int i = 0; i < 20; i++) press(a, arrow('d')); TEST_ASSERT_EQUAL(0, e.tvol[2]);
  press(a, okIn()); TEST_ASSERT_EQUAL(1 << 2, e.mute);
  press(a, K('m')); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
  // menu: language, swing, follow, reset
  press(a, backIn()); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  press(a, okIn()); TEST_ASSERT_EQUAL(1, a.lang);
  press(a, arrow('d')); press(a, arrow('r')); TEST_ASSERT_EQUAL(5, e.swing);
  press(a, arrow('d')); press(a, okIn()); TEST_ASSERT_FALSE(e.follow);
  press(a, arrow('d'));
  e.queue(0, 0); e.beginEdit(); e.setStep(0, 0, 3);
  press(a, okIn()); TEST_ASSERT_TRUE(e.used[0]);              // armed, nothing deleted yet
  press(a, okIn()); TEST_ASSERT_FALSE(e.used[0]);
  press(a, arrow('d')); press(a, okIn()); TEST_ASSERT_EQUAL(App::PLAY, a.scr);
}

// ------------------------------------------------------------------ screens
struct Check : gx::Gfx {
  int bad = 0, calls = 0; std::string texts; bool cyr = false;
  void box(int x, int y, int w, int h) { calls++; if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) { bad++; if (bad < 6) printf("out of screen: %d %d %d %d\n", x, y, w, h); } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { box(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { box(x, y, w, h); }
  void line(int a, int b, int c, int d, uint16_t) override { box(std::min(a, c), std::min(b, d), abs(c - a) + 1, abs(d - b) + 1); }
  void fillCircle(int x, int y, int r, uint16_t) override { box(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void drawCircle(int x, int y, int r, uint16_t) override { box(x - r, y - r, 2 * r + 1, 2 * r + 1); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t) override { int x0 = std::min(a, std::min(c, e)), y0 = std::min(b, std::min(d, f)); box(x0, y0, std::max(a, std::max(c, e)) - x0 + 1, std::max(b, std::max(d, f)) - y0 + 1); }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { box(x, y, 6 * size * (int)strlen(s), 8 * size); texts += s; for (const char* p = s; *p; p++) if ((unsigned char)*p >= 0x80) cyr = true; }
};
void test_screens_stay_on_display_every_state() {
  for (int lang = 0; lang < 2; lang++) {
    Check c; cyrDrawn() = 0;
    Engine e; App a(e); a.lang = lang;
    std::vector<int16_t> o(64);
    for (int style = 0; style <= MY_STYLE; style++) {
      e.queue(style, 0);
      for (App::Screen s : {App::PLAY, App::EDIT, App::MIX, App::LIST, App::MENU}) {
        a.scr = s; a.listSel = style; a.menuSel = style % App::NMENU; a.mixSel = style % NT; a.curT = style % NT; a.curS = (style * 5) % NS;
        e.start(); e.mute = (uint8_t)style; e.solo = style == 4 ? 2 : 0;
        for (int i = 0; i < 40; i++) { e.render(o.data(), 64); }
        a.draw(c);
      }
    }
    // every cursor cell, fill, pending, toast, armed reset
    a.scr = App::EDIT; e.queue(1, 0); e.beginEdit();
    for (int t = 0; t < NT; t++) for (int s = 0; s < NS; s++) { a.curT = t; a.curS = s; a.draw(c); }
    a.scr = App::PLAY; e.fill(); e.pend = 5 * 16 + 1 + 1; a.say("Тест", "Test"); a.draw(c);
    a.scr = App::MENU; a.armedReset = true; a.menuSel = App::M_RESET; a.draw(c);
    for (int bpm : {60, 99, 100, 200}) { e.setBpm(bpm); a.scr = App::PLAY; a.draw(c); }
    TEST_ASSERT_EQUAL(0, c.bad);
    TEST_ASSERT_TRUE(c.calls > 5000);
    if (lang == 1) TEST_ASSERT_EQUAL(0, cyrDrawn());   // English is English only
    if (lang == 0) TEST_ASSERT_TRUE(cyrDrawn() > 100);
    if (lang == 1) { TEST_ASSERT_TRUE(c.texts.find("Swing") != std::string::npos); TEST_ASSERT_TRUE(c.texts.find("Mixer") != std::string::npos); TEST_ASSERT_TRUE(c.texts.find("Tempo follows style") != std::string::npos); TEST_ASSERT_TRUE(c.texts.find("My beat") != std::string::npos); }
  }
}
void test_grid_shows_the_running_cursor() {
  Engine e; App a(e); e.start();
  std::vector<int16_t> o(CHUNK);
  struct Rec : gx::Gfx {
    int tri = 0, triX = -1;
    void clear(uint16_t) override {} void fillRect(int, int, int, int, uint16_t) override {} void drawRect(int, int, int, int, uint16_t) override {}
    void line(int, int, int, int, uint16_t) override {} void fillCircle(int, int, int, uint16_t) override {} void drawCircle(int, int, int, uint16_t) override {}
    void fillTri(int a, int b, int, int, int, int, uint16_t c) override { if (b == App::GY - 4) { tri++; triX = a; } (void)c; }
    void text(int, int, int, uint16_t, uint16_t, const char*) override {}
  };
  for (int i = 0; i < 4000; i++) {
    e.render(o.data(), CHUNK);
    Rec r; a.draw(r);
    if (e.lastStep >= 0) { TEST_ASSERT_EQUAL(1, r.tri); TEST_ASSERT_EQUAL(App::GX + e.lastStep * App::CW + 1, r.triX); }
  }
  TEST_ASSERT_TRUE(e.bars >= 2);
}
void test_cyrillic_glyphs_exist_for_the_whole_alphabet() {
  struct Missing : gx::Gfx {
    int drawn = 0;
    void clear(uint16_t) override {} void drawRect(int, int, int, int, uint16_t) override {} void line(int, int, int, int, uint16_t) override {}
    void fillCircle(int, int, int, uint16_t) override {} void drawCircle(int, int, int, uint16_t) override {} void fillTri(int, int, int, int, int, int, uint16_t) override {}
    void fillRect(int, int, int, int, uint16_t) override { drawn++; }
    void text(int, int, int, uint16_t, uint16_t, const char*) override { drawn++; }
  };
  for (uint32_t cp = 0x410; cp <= 0x44F; cp++) { Missing m; glyph(m, 0, 0, cp, 1, 1, gx::NOBG); if (!m.drawn) printf("no glyph for U+%04X\n", (unsigned)cp); TEST_ASSERT_TRUE(m.drawn > 0); }
  Missing m; glyph(m, 0, 0, 0x451, 1, 1, gx::NOBG); TEST_ASSERT_TRUE(m.drawn > 0);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_presets_count_and_shape);
  RUN_TEST(test_presets_cover_requested_styles);
  RUN_TEST(test_style_names_languages);
  RUN_TEST(test_parse_rejects_garbage);
  RUN_TEST(test_every_voice_every_kit_sounds_and_decays);
  RUN_TEST(test_all_presets_render_finite_and_unclipped);
  RUN_TEST(test_loud_pattern_does_not_clip);
  RUN_TEST(test_timing_jitter_all_tempos_and_swings);
  RUN_TEST(test_timing_independent_of_chunk_size);
  RUN_TEST(test_no_drift_over_ten_minutes);
  RUN_TEST(test_swing_ratio);
  RUN_TEST(test_tempo_change_midstream_is_smooth);
  RUN_TEST(test_bpm_and_swing_limits);
  RUN_TEST(test_eighth_note_grid_for_jazz);
  RUN_TEST(test_style_switch_only_on_bar_boundary);
  RUN_TEST(test_variation_switch_keeps_bar_whole);
  RUN_TEST(test_switch_when_stopped_is_immediate);
  RUN_TEST(test_next_style_wraps_through_my_beat);
  RUN_TEST(test_fill_changes_end_of_bar_and_ends_with_crash);
  RUN_TEST(test_fill_types_differ_and_stay_in_the_last_steps);
  RUN_TEST(test_mute_and_solo_silence_tracks);
  RUN_TEST(test_track_volume_scales_output);
  RUN_TEST(test_hat_choke);
  RUN_TEST(test_edit_copies_preset_into_free_slot);
  RUN_TEST(test_edit_input_bounds_and_slots_full);
  RUN_TEST(test_clear_slot_and_flags);
  RUN_TEST(test_saved_roundtrip_and_validation);
  RUN_TEST(test_app_style_variation_keys);
  RUN_TEST(test_app_transport_and_list);
  RUN_TEST(test_app_tempo_keys_and_tap);
  RUN_TEST(test_app_swing_mute_solo_keys);
  RUN_TEST(test_app_does_not_use_volume_keys);
  RUN_TEST(test_app_editor_flow);
  RUN_TEST(test_app_mixer_and_menu);
  RUN_TEST(test_screens_stay_on_display_every_state);
  RUN_TEST(test_grid_shows_the_running_cursor);
  RUN_TEST(test_cyrillic_glyphs_exist_for_the_whole_alphabet);
  return UNITY_END();
}
