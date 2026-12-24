#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "app.h"
using namespace rh;

void setUp() {}
void tearDown() {}

static Game G(int song = 0) { Game g; g.start(song); return g; }

// ---------- data sanity ----------
void test_track_data_is_well_formed() {
  for (int i = 0; i < NSONGS; i++) {
    const Song& s = SONGS[i];
    TEST_ASSERT_TRUE(s.bpm >= 60 && s.bpm <= 200);
    TEST_ASSERT_TRUE(strlen(s.order) >= 6);
    for (const char* p = s.order; *p; p++) TEST_ASSERT_TRUE(*p >= 'A' && *p < 'A' + NSEC);
    for (int c = 0; c < 4; c++) TEST_ASSERT_TRUE(s.chords[c] >= 1 && s.chords[c] <= 7);
    for (int a = 0; a < NSEC; a++) {
      TEST_ASSERT_TRUE(s.secDrum[a] < 5);
      for (int b = 0; b < 4; b++) {
        TEST_ASSERT_EQUAL(16, strlen(s.mel[a][b]));
        for (const char* p = s.mel[a][b]; *p; p++) TEST_ASSERT_NOT_NULL(strchr(".-123456789", *p));
        TEST_ASSERT_NOT_EQUAL('-', s.mel[a][b][0]);
      }
    }
    TEST_ASSERT_TRUE(s.bassStyle < 3);
    TEST_ASSERT_EQUAL(16, strlen(BASS[s.bassStyle]));
  }
  for (int d = 0; d < 5; d++) {
    TEST_ASSERT_EQUAL(16, strlen(DRUMS[d].kick)); TEST_ASSERT_EQUAL(16, strlen(DRUMS[d].snare)); TEST_ASSERT_EQUAL(16, strlen(DRUMS[d].hat));
  }
}
void test_tracks_last_about_a_minute() {
  for (int i = 0; i < NSONGS; i++) {
    double len = stepTime(SONGS[i], songSteps(SONGS[i]));
    TEST_ASSERT_TRUE(len > 50 && len < 80);
  }
}
void test_note_pitches() {
  TEST_ASSERT_EQUAL(60, melNote(SONGS[0], '1'));
  TEST_ASSERT_EQUAL(67, melNote(SONGS[0], '5'));
  TEST_ASSERT_EQUAL(72, melNote(SONGS[0], '8'));
  TEST_ASSERT_EQUAL(74, melNote(SONGS[0], '9'));
  TEST_ASSERT_EQUAL(69 + 3, melNote(SONGS[1], '3'));   // A minor: C
  TEST_ASSERT_EQUAL(0, melNote(SONGS[0], '.'));
  TEST_ASSERT_EQUAL(60 - 24 + 7, bassNote(SONGS[0], 5, 'R') - 7 + 7 - 7 + 7 - 7 + 7 - 7 + 7 - 7 + 7 - 7 + 7 - 0);
}

// ---------- timing windows ----------
void test_judge_windows() {
  TEST_ASSERT_EQUAL(J_PERFECT, judgeOf(0));
  TEST_ASSERT_EQUAL(J_PERFECT, judgeOf(0.045)); TEST_ASSERT_EQUAL(J_PERFECT, judgeOf(-0.045));
  TEST_ASSERT_EQUAL(J_GREAT, judgeOf(0.046));   TEST_ASSERT_EQUAL(J_GREAT, judgeOf(-0.100));
  TEST_ASSERT_EQUAL(J_MISS, judgeOf(0.101));    TEST_ASSERT_EQUAL(J_MISS, judgeOf(-0.150));
  TEST_ASSERT_EQUAL(J_NONE, judgeOf(0.151));    TEST_ASSERT_EQUAL(J_NONE, judgeOf(-0.3));
}
void test_press_judges_by_error() {
  Game g = G(); double t0 = g.notes[0].t; int l = g.notes[0].lane;
  TEST_ASSERT_EQUAL(J_PERFECT, g.press(l, t0 + 0.030));
  Game h = G();
  TEST_ASSERT_EQUAL(J_GREAT, h.press(l, t0 - 0.080));
  Game m = G();
  TEST_ASSERT_EQUAL(J_MISS, m.press(l, t0 + 0.12));
  TEST_ASSERT_EQUAL(1, m.cnt[2]);
}
void test_stray_press_costs_nothing() {
  Game g = G(); int l = g.notes[0].lane;
  TEST_ASSERT_EQUAL(J_NONE, g.press(l, g.notes[0].t - 0.4));        // far too early
  TEST_ASSERT_EQUAL(J_NONE, g.press((l + 1) % 4, g.notes[0].t));      // another lane (no note there)
  TEST_ASSERT_EQUAL(0, g.judged()); TEST_ASSERT_EQUAL(HEALTH_START, g.health); TEST_ASSERT_EQUAL(0, g.score);
}
void test_note_is_judged_once() {
  Game g = G(); double t0 = g.notes[0].t; int l = g.notes[0].lane;
  TEST_ASSERT_EQUAL(J_PERFECT, g.press(l, t0));
  TEST_ASSERT_EQUAL(J_NONE, g.press(l, t0 + 0.001));
  TEST_ASSERT_EQUAL(1, g.judged());
}
void test_earliest_note_in_lane_first() {
  Game g = G(2);
  int i = 0; int l = g.notes[0].lane; int j = -1;
  for (i = 1; i < g.n; i++) if (g.notes[i].lane == l) { j = i; break; }
  TEST_ASSERT_TRUE(j > 0);
  g.press(l, g.notes[0].t);
  TEST_ASSERT_EQUAL(J_PERFECT, g.notes[0].state);
  TEST_ASSERT_EQUAL(-1, g.notes[j].state);
}
void test_tick_expires_notes() {
  Game g = G(); double t0 = g.notes[0].t;
  TEST_ASSERT_EQUAL(0, g.tick(t0 + 0.149));
  TEST_ASSERT_EQUAL(-1, g.notes[0].state);
  TEST_ASSERT_EQUAL(1, g.tick(t0 + 0.151));
  TEST_ASSERT_EQUAL(J_MISS, g.notes[0].state);
  TEST_ASSERT_EQUAL(0, g.tick(t0 + 0.2));                // not counted twice
  TEST_ASSERT_EQUAL(1, g.cnt[2]);
  TEST_ASSERT_EQUAL(J_NONE, g.press(g.notes[0].lane, t0 + 0.2));   // an expired note cannot be hit
}

// ---------- combo, score, health ----------
void test_combo_and_multiplier() {
  Game g = G(1);
  for (int i = 0; i < 12; i++) g.press(g.notes[i].lane, g.notes[i].t);
  TEST_ASSERT_EQUAL(12, g.combo); TEST_ASSERT_EQUAL(12, g.maxCombo);
  // 300 * (1.0 + combo/10): 300,330,360,...,410 (combo before the hit 0..11)
  int want = 0; for (int c = 0; c < 12; c++) want += 300 * multX10(c) / 10;
  TEST_ASSERT_EQUAL(want, g.score);
  TEST_ASSERT_EQUAL(10, multX10(0)); TEST_ASSERT_EQUAL(40, multX10(30)); TEST_ASSERT_EQUAL(40, multX10(500));
}
void test_miss_breaks_combo_keeps_max() {
  Game g = G(1);
  for (int i = 0; i < 5; i++) g.press(g.notes[i].lane, g.notes[i].t);
  g.tick(g.notes[5].t + 1.0);                           // note 5 (and any later due) expires
  TEST_ASSERT_EQUAL(0, g.combo); TEST_ASSERT_EQUAL(5, g.maxCombo);
  g.press(g.notes[6].lane, g.notes[6].t);
  TEST_ASSERT_TRUE(g.combo <= 1);
}
void test_great_scores_half() {
  Game g = G();
  g.press(g.notes[0].lane, g.notes[0].t + 0.07);
  TEST_ASSERT_EQUAL(150, g.score); TEST_ASSERT_EQUAL(1, g.combo);
}
void test_health_goes_down_and_fails() {
  Game g = G(0);
  TEST_ASSERT_EQUAL(5, g.missCost()); TEST_ASSERT_EQUAL(7, G(1).missCost()); TEST_ASSERT_EQUAL(9, G(2).missCost());
  double t = 0; int steps = 0;
  while (!g.failed && steps < 1000) { t = g.notes[steps].t + 0.2; g.tick(t); steps++; }
  TEST_ASSERT_TRUE(g.failed); TEST_ASSERT_EQUAL(0, g.health);
  TEST_ASSERT_EQUAL(HEALTH_START / 5, steps);
  TEST_ASSERT_EQUAL(J_NONE, g.press(g.notes[steps].lane, g.notes[steps].t));   // no presses after a fail
}
void test_health_recovers_and_caps() {
  Game g = G(1); g.health = 50;
  g.press(g.notes[0].lane, g.notes[0].t + 0.06);          // great +1
  TEST_ASSERT_EQUAL(51, g.health);
  g.press(g.notes[1].lane, g.notes[1].t);                 // perfect +2
  TEST_ASSERT_EQUAL(53, g.health);
  Game h = G(1); h.health = 99;
  h.press(h.notes[0].lane, h.notes[0].t);
  TEST_ASSERT_EQUAL(100, h.health);
}
void test_ranks() {
  TEST_ASSERT_EQUAL(R_S, rankOf(50, 0, 0, false));
  TEST_ASSERT_EQUAL(R_S, rankOf(96, 4, 0, false));
  TEST_ASSERT_EQUAL(R_A, rankOf(80, 15, 5, false));
  TEST_ASSERT_EQUAL(R_B, rankOf(60, 20, 20, false));
  TEST_ASSERT_EQUAL(R_C, rankOf(30, 40, 30, false));
  TEST_ASSERT_EQUAL(R_D, rankOf(5, 5, 90, false));
  TEST_ASSERT_EQUAL(R_D, rankOf(50, 0, 0, true));
  TEST_ASSERT_EQUAL(R_D, rankOf(0, 0, 0, false));
}

// ---------- chart in sync with the BPM ----------
void test_chart_is_sorted_and_in_range() {
  for (int s = 0; s < NSONGS; s++) {
    Game g = G(s);
    TEST_ASSERT_TRUE(g.n > 40 && g.n < MAXN);
    for (int i = 0; i < g.n; i++) {
      TEST_ASSERT_TRUE(g.notes[i].lane < LANES);
      TEST_ASSERT_TRUE(g.notes[i].t >= 16 * stepSec(SONGS[s]) - 1e-9);   // first note after the count-in bar
      if (i) TEST_ASSERT_TRUE(g.notes[i].t >= g.notes[i - 1].t);
    }
  }
}
void test_chart_density_grows_with_level() {
  int n0 = G(0).n, n1 = G(1).n, n2 = G(2).n;
  TEST_ASSERT_TRUE(n0 < n1 && n1 < n2);
  printf("notes: easy %d, normal %d, hard %d\n", n0, n1, n2);
}
void test_chart_times_are_exact_multiples_of_the_step() {
  for (int s = 0; s < NSONGS; s++) {
    Game g = G(s); double step = 15.0 / SONGS[s].bpm;
    for (int i = 0; i < g.n; i++) {
      double want = (COUNTIN + g.notes[i].step) * step;
      TEST_ASSERT_DOUBLE_WITHIN(1e-12, want, g.notes[i].t);
    }
    // the BPM: 4 beats per bar -> a bar lasts 240 / bpm seconds
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 240.0 / SONGS[s].bpm, stepTime(SONGS[s], 16) - stepTime(SONGS[s], 0));
  }
}
void test_no_two_notes_in_a_lane_back_to_back() {
  for (int s = 0; s < NSONGS; s++) {
    Game g = G(s);
    for (int i = 0; i < g.n; i++) for (int j = i + 1; j < g.n && g.notes[j].step - g.notes[i].step <= 1; j++)
      TEST_ASSERT_TRUE(g.notes[i].lane != g.notes[j].lane);
  }
}
void test_every_lane_is_used() {
  for (int s = 0; s < NSONGS; s++) {
    Game g = G(s); int used[4] = {0};
    for (int i = 0; i < g.n; i++) used[g.notes[i].lane]++;
    for (int l = 0; l < 4; l++) TEST_ASSERT_TRUE(used[l] > g.n / 10);
  }
}

// ---------- engine on the audio clock ----------
static std::vector<LeadEv> runEngine(int song, int chunk, int maxSamples) {
  static LeadEv buf[1200];
  Engine e; e.trace = buf; e.traceCap = 1200; e.traceN = 0;
  e.startReq = song + 1;
  static int16_t out[4096];
  int done = 0;
  while (done < maxSamples) { int n = chunk; if (n > 4096) n = 4096; e.render(out, n); done += n; }
  return std::vector<LeadEv>(buf, buf + e.traceN);
}
void test_lead_notes_land_on_chart_samples() {
  for (int s = 0; s < NSONGS; s++) {
    double secs = stepTime(SONGS[s], songSteps(SONGS[s])) + 1;
    std::vector<LeadEv> ev = runEngine(s, 256, (int)(secs * FS));
    Game g = G(s);
    int checked = 0;
    for (int i = 0; i < g.n; i++) {
      int step = g.notes[i].step, bar = step / 16, st = step % 16;
      char c = SONGS[s].mel[SONGS[s].order[bar / 4] - 'A'][bar % 4][st];
      if (c < '1' || c > '9') continue;       // snare accent, not a melody note
      long want = llround(g.notes[i].t * FS);
      bool found = false;
      for (auto& e : ev) if (labs((long)e.at - want) <= 1 && e.midi == melNote(SONGS[s], c)) { found = true; break; }
      TEST_ASSERT_TRUE_MESSAGE(found, "no lead note at the chart time");
      checked++;
    }
    TEST_ASSERT_TRUE(checked > 40);
  }
}
void test_clock_does_not_depend_on_chunk_size() {
  for (int s = 0; s < NSONGS; s++) {
    int len = (int)(25 * FS);
    std::vector<LeadEv> a = runEngine(s, 256, len), b = runEngine(s, 97, len), c = runEngine(s, 1000, len);
    TEST_ASSERT_TRUE(a.size() > 20);
    // the runs end at slightly different sample counts (chunk rounding): compare the notes before the common end
    auto cut = [&](std::vector<LeadEv>& v) { while (!v.empty() && v.back().at >= (uint64_t)(24 * FS)) v.pop_back(); };
    cut(a); cut(b); cut(c);
    TEST_ASSERT_EQUAL(a.size(), b.size()); TEST_ASSERT_EQUAL(a.size(), c.size());
    for (size_t i = 0; i < a.size(); i++) { TEST_ASSERT_EQUAL(a[i].at, b[i].at); TEST_ASSERT_EQUAL(a[i].at, c[i].at); TEST_ASSERT_EQUAL(a[i].midi, c[i].midi); }
  }
}
void test_steps_fall_on_bpm_grid_without_drift() {
  for (int s = 0; s < NSONGS; s++) {
    Engine e; e.startReq = s + 1; static int16_t out[CHUNK];
    e.render(out, CHUNK);
    double per = (double)FS * 15.0 / SONGS[s].bpm;
    for (int g : {1, 16, 100, 500, 1000}) TEST_ASSERT_TRUE(labs((long)e.stepAt(g) - (long)llround(g * per)) == 0);
    // one bar = exactly 16 steps, over 40 bars the error is under one sample
    TEST_ASSERT_TRUE(fabs((double)(e.stepAt(16 * 40) - e.stepAt(0)) - 16 * 40 * per) <= 1.0);
  }
}
void test_engine_makes_sound_and_never_overflows() {
  Engine e; e.startReq = 2; static int16_t out[CHUNK]; int peak = 0; long long energy = 0;
  for (int i = 0; i < FS * 20 / CHUNK; i++) {
    e.render(out, CHUNK);
    for (int k = 0; k < CHUNK; k++) { int v = out[k] < 0 ? -out[k] : out[k]; if (v > peak) peak = v; energy += (long long)out[k] * out[k]; }
  }
  TEST_ASSERT_TRUE(peak > 6000); TEST_ASSERT_TRUE(peak <= 30000);
  TEST_ASSERT_TRUE(energy / (FS * 20) > 1000000);
}
void test_pause_freezes_the_clock_and_stop_stops() {
  Engine e; e.startReq = 1; static int16_t out[CHUNK];
  for (int i = 0; i < 40; i++) e.render(out, CHUNK);
  uint64_t p = e.pos; TEST_ASSERT_EQUAL(40 * CHUNK, (int)p);
  e.paused = true;
  for (int i = 0; i < 10; i++) e.render(out, CHUNK);
  TEST_ASSERT_EQUAL((int)p, (int)e.pos);
  for (int k = 0; k < CHUNK; k++) TEST_ASSERT_EQUAL(0, out[k]);
  e.paused = false; e.render(out, CHUNK);
  TEST_ASSERT_EQUAL((int)p + CHUNK, (int)e.pos);
  e.stopReq = true; e.render(out, CHUNK);
  TEST_ASSERT_FALSE(e.playing);
}
void test_muted_engine_keeps_time() {
  Engine e; e.soundOn = false; e.startReq = 1; static int16_t out[CHUNK];
  for (int i = 0; i < 50; i++) e.render(out, CHUNK);
  TEST_ASSERT_EQUAL(50 * CHUNK, (int)e.pos);
  for (int k = 0; k < CHUNK; k++) TEST_ASSERT_EQUAL(0, out[k]);
}
void test_audio_clock_is_smooth_and_subtracts_latency() {
  AudioClock c;
  double a = c.now(8000, 1000, 0.04);                    // first sight of pos 8000 -> 0.25 s - 0.04
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.25 - 0.04, a);
  double b = c.now(8000, 1005, 0.04);                    // 5 ms later, audio has not moved yet
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.25 - 0.04 + 0.005, b);
  double d = c.now(8000, 1100, 0.04);                    // a stall: extrapolation is capped to 12 ms
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.25 - 0.04 + 0.012, d);
  double e = c.now(8256, 1008, 0.04);                    // next chunk
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 8256.0 / FS - 0.04, e);
}

// ---------- saved data ----------
void test_saved_roundtrip_and_validation() {
  App a; a.set.lang = 0; a.set.sync = -3; a.best[1] = 12345; a.bestRank[1] = R_A; a.plays = 7;
  Saved s = a.pack();
  TEST_ASSERT_TRUE(valid(s));
  App b; b.begin(&s);
  TEST_ASSERT_EQUAL(0, b.set.lang); TEST_ASSERT_EQUAL(-3, b.set.sync); TEST_ASSERT_EQUAL(12345, b.best[1]); TEST_ASSERT_EQUAL(R_A, b.bestRank[1]); TEST_ASSERT_EQUAL(7, b.plays);
  Saved bad = s; bad.set.sync = 90; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.ver = 9; TEST_ASSERT_FALSE(valid(bad));
  bad = s; bad.rank[0] = 9; TEST_ASSERT_FALSE(valid(bad));
  App c; c.begin(&bad); TEST_ASSERT_EQUAL(0, c.best[1]);       // garbage is ignored
}

// ---------- the app: a full run on a simulated audio clock ----------
struct Sim {
  App a; uint32_t ms = 1000; double t = 0;
  Sim() { Saved* none = nullptr; a.begin(none); }
  Input idle() { Input i; i.audioT = a.running || a.cmdStart < 0 ? t : NO_AUDIO; return i; }
  void frame(uint8_t lanes = 0, bool ok = false, bool menu = false, bool back = false) {
    Input i; i.audioT = t; i.lanes = lanes; i.ok = ok; i.menu = menu; i.back = back;
    a.update(i, ms);
    ms += 5;
  }
  // plays the whole track: for each note press at the (error-shifted) time, in 5 ms frames
  void playAll(double err, bool press) {
    a.cmdStart = -1;
    t = 0; Game& g = a.game; int next = 0;
    while (a.scr == App::PLAY && t < 200) {
      uint8_t lanes = 0;
      while (press && next < g.n && g.notes[next].t + err <= t + 1e-9) { lanes |= 1 << g.notes[next].lane; next++; }
      frame(lanes);
      t += 0.005;
    }
  }
};
void test_perfect_run_clears_with_s_rank_and_saves_best() {
  Sim s;
  s.frame(0, true);                           // Enter on the title starts track 0
  TEST_ASSERT_EQUAL(App::PLAY, s.a.scr); TEST_ASSERT_EQUAL(0, s.a.cmdStart);
  s.playAll(0.0, true);
  TEST_ASSERT_EQUAL(App::RESULT, s.a.scr);
  TEST_ASSERT_FALSE(s.a.game.failed);
  TEST_ASSERT_EQUAL(R_S, s.a.game.rank());
  TEST_ASSERT_EQUAL(s.a.game.n, s.a.game.cnt[0] + s.a.game.cnt[1]);
  TEST_ASSERT_EQUAL(s.a.game.n, s.a.game.maxCombo);
  TEST_ASSERT_TRUE(s.a.newBest); TEST_ASSERT_TRUE(s.a.dirty);
  TEST_ASSERT_EQUAL((uint32_t)s.a.game.score, s.a.best[0]);
  TEST_ASSERT_TRUE(s.a.cmdStop);
}
void test_a_run_that_presses_nothing_fails() {
  Sim s;
  s.frame(0, true);
  s.playAll(0.0, false);
  TEST_ASSERT_EQUAL(App::RESULT, s.a.scr);
  TEST_ASSERT_TRUE(s.a.game.failed); TEST_ASSERT_EQUAL(0, s.a.best[0]); TEST_ASSERT_FALSE(s.a.newBest);
  TEST_ASSERT_EQUAL(R_D, s.a.game.rank());
}
void test_late_by_120ms_is_all_great_or_worse() {
  Sim s; s.frame(0, true);
  s.playAll(0.08, true);
  TEST_ASSERT_EQUAL(0, s.a.game.cnt[0]);
  TEST_ASSERT_TRUE(s.a.game.cnt[1] > 20);
}
void test_sync_offset_moves_the_windows() {
  Sim s; s.a.set.sync = 12;                      // +60 ms: a player who presses 60 ms late is now on time
  s.frame(0, true);
  s.playAll(0.06, true);
  TEST_ASSERT_TRUE(s.a.game.cnt[0] > s.a.game.n * 9 / 10);
}
void test_best_score_only_goes_up_and_pause_does_not_judge() {
  Sim s; s.a.best[0] = 99999999; s.a.bestRank[0] = R_S;
  s.frame(0, true);
  s.t = 1.0; s.frame();
  s.frame(0, false, true);                       // Tab = pause
  TEST_ASSERT_EQUAL(App::PAUSE, s.a.scr); TEST_ASSERT_TRUE(s.a.paused);
  int before = s.a.game.judged();
  s.t = 60; for (int i = 0; i < 20; i++) s.frame();   // the clock would have run away, but we are paused
  TEST_ASSERT_EQUAL(before, s.a.game.judged());
  s.frame(0, false, true);                       // resume
  TEST_ASSERT_EQUAL(App::PLAY, s.a.scr); TEST_ASSERT_FALSE(s.a.paused);
  s.frame(0, false, false, true); s.frame(0, false, false, true);   // ` pauses, ` quits
  TEST_ASSERT_EQUAL(App::TITLE, s.a.scr); TEST_ASSERT_TRUE(s.a.cmdStop);
}
void test_waits_for_the_engine_before_judging() {
  Sim s; s.frame(0, true);
  Input i; i.audioT = NO_AUDIO; s.a.update(i, 2000);
  TEST_ASSERT_FALSE(s.a.running); TEST_ASSERT_EQUAL(0, s.a.game.judged());
  i.audioT = 100; s.a.update(i, 2010);             // far later: everything expires only now
  TEST_ASSERT_TRUE(s.a.running);
}
void test_menu_navigation_and_options() {
  Sim s;
  Input i; i.down = true; s.a.update(i, 1); i.down = false;
  TEST_ASSERT_EQUAL(1, s.a.sel);
  i = Input(); i.down = true; s.a.update(i, 2); s.a.update(i, 3);
  TEST_ASSERT_EQUAL(2, s.a.sel);                    // clamped
  i = Input(); i.menu = true; s.a.update(i, 4);
  TEST_ASSERT_EQUAL(App::OPTIONS, s.a.scr);
  i = Input(); i.right = true; s.a.update(i, 5);   // language
  TEST_ASSERT_EQUAL(0, s.a.set.lang);
  i = Input(); i.down = true; s.a.update(i, 6); i = Input(); i.ok = true; s.a.update(i, 7);
  TEST_ASSERT_EQUAL(0, s.a.set.sound);
  i = Input(); i.down = true; s.a.update(i, 8); i = Input(); i.left = true; for (int k = 0; k < 40; k++) s.a.update(i, 9 + k);
  TEST_ASSERT_EQUAL(-SYNC_MAX, s.a.set.sync);       // clamped
  s.a.best[0] = 100;
  i = Input(); i.down = true; s.a.update(i, 60); i = Input(); i.ok = true; s.a.update(i, 61);
  TEST_ASSERT_EQUAL(100, s.a.best[0]);              // first Enter only arms the reset
  s.a.update(i, 62);
  TEST_ASSERT_EQUAL(0, s.a.best[0]);
  i = Input(); i.back = true; s.a.update(i, 63);
  TEST_ASSERT_EQUAL(App::TITLE, s.a.scr);
}
void test_result_retry_and_menu() {
  Sim s; s.frame(0, true); s.playAll(0.0, false);
  TEST_ASSERT_EQUAL(App::RESULT, s.a.scr);
  s.frame(0, true);
  TEST_ASSERT_EQUAL(App::PLAY, s.a.scr); TEST_ASSERT_EQUAL(0, s.a.game.judged());
  s.playAll(0.0, false);
  s.frame(0, false, false, true);
  TEST_ASSERT_EQUAL(App::TITLE, s.a.scr);
}

// ---------- every screen draws inside 240x135 ----------
struct Bounds : gx::Gfx {
  int bad = 0, texts = 0;
  void chk(int x, int y, int w, int h) { if (x < -2 || y < -2 || x + w > gx::W + 2 || y + h > gx::H + 2) bad++; }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { (void)x; (void)y; (void)w; (void)h; }
  void drawRect(int, int, int, int, uint16_t) override {}
  void line(int, int, int, int, uint16_t) override {}
  void fillCircle(int, int, int, uint16_t) override {}
  void drawCircle(int, int, int, uint16_t) override {}
  void fillTri(int, int, int, int, int, int, uint16_t) override {}
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { texts++; chk(x, y, textW(s, size), 8 * size); }
};
void test_all_screens_stay_on_the_display() {
  for (int lang = 0; lang < 2; lang++) {
    Sim s; s.a.set.lang = (uint8_t)lang;
    s.a.best[0] = 1234567; s.a.bestRank[0] = R_S; s.a.best[1] = 99; s.a.bestRank[1] = R_B;
    Bounds b;
    s.a.draw(b);                                       // title
    for (int song = 0; song < NSONGS; song++) {
      s.a.startSong(song);
      s.playAll(0.0, true);   // runs to the result
      s.a.draw(b);
      s.a.startSong(song); s.a.running = true;
      for (double t : {-0.5, 0.3, 1.2, 8.0, 30.0}) {
        s.t = t; s.ms += 100;
        Input i; i.audioT = t; i.lanes = 3; s.a.update(i, s.ms);
        s.a.game.combo = 123; s.a.game.score = 1234567; s.a.game.cnt[0] = s.a.game.cnt[1] = s.a.game.cnt[2] = 123;
        s.a.draw(b);
      }
      s.a.scr = App::PAUSE; s.a.draw(b);
    }
    s.a.scr = App::OPTIONS; for (int r = 0; r < 4; r++) { s.a.osel = r; s.a.resetArmed = r == 3; s.a.set.sync = -20; s.a.draw(b); }
    TEST_ASSERT_EQUAL(0, b.bad);
    TEST_ASSERT_TRUE(b.texts > 200);
  }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_track_data_is_well_formed);
  RUN_TEST(test_tracks_last_about_a_minute);
  RUN_TEST(test_note_pitches);
  RUN_TEST(test_judge_windows);
  RUN_TEST(test_press_judges_by_error);
  RUN_TEST(test_stray_press_costs_nothing);
  RUN_TEST(test_note_is_judged_once);
  RUN_TEST(test_earliest_note_in_lane_first);
  RUN_TEST(test_tick_expires_notes);
  RUN_TEST(test_combo_and_multiplier);
  RUN_TEST(test_miss_breaks_combo_keeps_max);
  RUN_TEST(test_great_scores_half);
  RUN_TEST(test_health_goes_down_and_fails);
  RUN_TEST(test_health_recovers_and_caps);
  RUN_TEST(test_ranks);
  RUN_TEST(test_chart_is_sorted_and_in_range);
  RUN_TEST(test_chart_density_grows_with_level);
  RUN_TEST(test_chart_times_are_exact_multiples_of_the_step);
  RUN_TEST(test_no_two_notes_in_a_lane_back_to_back);
  RUN_TEST(test_every_lane_is_used);
  RUN_TEST(test_lead_notes_land_on_chart_samples);
  RUN_TEST(test_clock_does_not_depend_on_chunk_size);
  RUN_TEST(test_steps_fall_on_bpm_grid_without_drift);
  RUN_TEST(test_engine_makes_sound_and_never_overflows);
  RUN_TEST(test_pause_freezes_the_clock_and_stop_stops);
  RUN_TEST(test_muted_engine_keeps_time);
  RUN_TEST(test_audio_clock_is_smooth_and_subtracts_latency);
  RUN_TEST(test_saved_roundtrip_and_validation);
  RUN_TEST(test_perfect_run_clears_with_s_rank_and_saves_best);
  RUN_TEST(test_a_run_that_presses_nothing_fails);
  RUN_TEST(test_late_by_120ms_is_all_great_or_worse);
  RUN_TEST(test_sync_offset_moves_the_windows);
  RUN_TEST(test_best_score_only_goes_up_and_pause_does_not_judge);
  RUN_TEST(test_waits_for_the_engine_before_judging);
  RUN_TEST(test_menu_navigation_and_options);
  RUN_TEST(test_result_retry_and_menu);
  RUN_TEST(test_all_screens_stay_on_the_display);
  return UNITY_END();
}
