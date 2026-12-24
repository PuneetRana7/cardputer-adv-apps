#include <unity.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <math.h>
#include <algorithm>
#include <string.h>
#include <stdlib.h>
#include "app.h"
using namespace gt;

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ notes and scales
void test_note_names_and_strings() {
  TEST_ASSERT_EQUAL_STRING("C", noteName(0));
  TEST_ASSERT_EQUAL_STRING("A", noteName(9));
  TEST_ASSERT_EQUAL_STRING("B", noteName(-1));
  TEST_ASSERT_EQUAL_STRING("C#", noteName(13));
  // open strings E A D G B E; 5th fret of a string = the next open string (except G -> B)
  const char* open[] = {"E", "A", "D", "G", "B", "E"};
  for (int s = 0; s < NSTR; s++) TEST_ASSERT_EQUAL_STRING(open[s], noteName(pcAt(s, 0)));
  for (int s = 0; s < 3; s++) TEST_ASSERT_EQUAL(pcAt(s + 1, 0), pcAt(s, 5));
  TEST_ASSERT_EQUAL(pcAt(4, 0), pcAt(3, 4));
  TEST_ASSERT_EQUAL(pcAt(5, 0), pcAt(0, 12));               // octave: same note, 12 frets up
  TEST_ASSERT_EQUAL(pitchAt(5, 0) - pitchAt(0, 0), 24);     // high E is two octaves above low E
}
void test_scale_sizes_and_known_notes() {
  TEST_ASSERT_EQUAL(7, scaleSize(MAJOR)); TEST_ASSERT_EQUAL(7, scaleSize(MINOR));
  TEST_ASSERT_EQUAL(5, scaleSize(PENT_MAJ)); TEST_ASSERT_EQUAL(5, scaleSize(PENT_MIN)); TEST_ASSERT_EQUAL(6, scaleSize(BLUES));
  // C major = C D E F G A B: the white keys
  const int white[] = {0, 2, 4, 5, 7, 9, 11};
  for (int pc = 0; pc < 12; pc++) {
    bool w = false; for (int x : white) w |= x == pc;
    TEST_ASSERT_EQUAL(w ? 1 : 0, (scaleMask(MAJOR) >> pc) & 1);
  }
  // A minor has the same notes as C major
  for (int pc = 0; pc < 12; pc++) {
    int d = (pc - 9 + 12) % 12;
    TEST_ASSERT_EQUAL((scaleMask(MAJOR) >> pc) & 1, (scaleMask(MINOR) >> d) & 1);
  }
  // A minor pentatonic on the low E string: 0 (E), 3 (G), 5 (A), 8 (C), 10 (D), 12 (E)
  int exp[] = {0, 3, 5, 8, 10, 12};
  for (int f = 0; f <= 12; f++) {
    bool in = false; for (int x : exp) in |= x == f;
    TEST_ASSERT_EQUAL_MESSAGE(in ? 1 : 0, fretMark(9, PENT_MIN, 0, f) ? 1 : 0, "A minor pent, low E string");
  }
  TEST_ASSERT_EQUAL(2, fretMark(9, PENT_MIN, 0, 5));        // the tonic A at fret 5 is marked 2
  TEST_ASSERT_EQUAL(2, fretMark(0, MAJOR, 1, 3));           // C on the A string, fret 3
  TEST_ASSERT_EQUAL(0, fretMark(0, MAJOR, 1, 1));           // A# is not in C major
}
void test_scale_fretboard_counts_and_degrees() {
  for (int sc = 0; sc < NSCALES; sc++) for (int root = 0; root < 12; root++) {
    int tonic = 0, marked = 0;
    for (int s = 0; s < NSTR; s++) for (int f = 0; f <= NFRET; f++) {
      int m = fretMark(root, sc, s, f);
      marked += m != 0; tonic += m == 2;
      int d = scaleDegree(root, sc, s, f);
      TEST_ASSERT_EQUAL(m != 0, d != 0);
      TEST_ASSERT_TRUE(d <= scaleSize(sc));
      if (m == 2) TEST_ASSERT_EQUAL(1, d);
    }
    TEST_ASSERT_TRUE(tonic >= 6);                           // every string reaches the tonic within 12 frets (13 positions)
    TEST_ASSERT_TRUE(marked >= 6 * 13 * scaleSize(sc) / 12 - 6);
  }
  TEST_ASSERT_EQUAL(5, scaleDegree(0, MAJOR, 1, 10));       // C major: G on the A string 10th fret is the 5th degree
}

// ------------------------------------------------------------------ chords
void test_every_chord_has_the_right_notes() {
  int open = 0, barre = 0;
  for (int id = 0; id < NCHORDS; id++) {
    char nm[8]; chordName(id, nm, sizeof nm);
    Shape sh = chordShape(id);
    int bass = -1; uint16_t pcs = shapePcMask(sh, &bass);
    int root = chordRoot(id);
    // pitch classes relative to the root must be exactly the chord tones (a 5th or doubled notes may be left out of nothing here)
    uint16_t rel = 0; for (int pc = 0; pc < 12; pc++) if ((pcs >> pc) & 1) rel |= (uint16_t)1 << ((pc - root + 12) % 12);
    char msg[64]; snprintf(msg, sizeof msg, "chord %s tones (%04x vs %04x)", nm, rel, qualMask(chordQual(id)));
    // all the tones of the chord, the 5th may be left out of a 7th chord (C7 x32310)
    uint16_t need = qualMask(chordQual(id)) & (chordQual(id) == DOM7 ? ~(uint16_t)0x080 : 0xFFFF);
    TEST_ASSERT_EQUAL_HEX16_MESSAGE(need, rel & need, msg);
    TEST_ASSERT_EQUAL_HEX16_MESSAGE(0, rel & ~qualMask(chordQual(id)), msg);   // and nothing else
    snprintf(msg, sizeof msg, "chord %s bass", nm);
    TEST_ASSERT_EQUAL_MESSAGE(root, bass, msg);             // the lowest sounding note is the root
    int sounding = 0;
    for (int s = 0; s < NSTR; s++) { TEST_ASSERT_TRUE(sh.fret[s] >= -1 && sh.fret[s] <= 12); sounding += sh.fret[s] >= 0; }
    TEST_ASSERT_TRUE(sounding >= 4);
    // a playable hand: the fretted notes span at most 4 frets (open strings aside)
    int mn = shapeMinFret(sh), mx = shapeMaxFret(sh);
    snprintf(msg, sizeof msg, "chord %s span", nm);
    TEST_ASSERT_TRUE_MESSAGE(mx - mn <= 3, msg);
    // the diagram has 5 rows from `base`
    snprintf(msg, sizeof msg, "chord %s fits the diagram", nm);
    TEST_ASSERT_TRUE_MESSAGE(sh.base >= 1 && (mx == 0 || mx - sh.base <= 4) && (mn == 0 || mn >= sh.base), msg);
    (sh.barre ? barre : open)++;
  }
  printf("chords %d: %d open, %d barre\n", NCHORDS, open, barre);
  TEST_ASSERT_EQUAL(36, NCHORDS);
  TEST_ASSERT_EQUAL(14, open);
}
void test_known_chord_fingerings() {
  char t[16]; Shape s;
  s = chordShape(chordId(0, MAJ)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("x32010", t);
  s = chordShape(chordId(4, MIN)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("022000", t);
  s = chordShape(chordId(7, DOM7)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("320001", t);
  s = chordShape(chordId(5, MAJ)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("133211", t);   // F: E-shape barre at 1
  TEST_ASSERT_TRUE(s.barre); TEST_ASSERT_EQUAL(1, s.base);
  s = chordShape(chordId(11, MIN)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("x24432", t);  // Bm: A-shape barre at 2
  s = chordShape(chordId(8, MAJ)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("466544", t);   // G#: E-shape at 4
  TEST_ASSERT_EQUAL(4, s.base);
  s = chordShape(chordId(6, MIN)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("244222", t);   // F#m
  s = chordShape(chordId(3, DOM7)); shapeText(s, t, sizeof t); TEST_ASSERT_EQUAL_STRING("x68686", t);   // D#7: A shape at 6
  char n[8]; chordName(chordId(1, MIN), n, sizeof n); TEST_ASSERT_EQUAL_STRING("C#m", n);
  chordName(chordId(10, DOM7), n, sizeof n); TEST_ASSERT_EQUAL_STRING("A#7", n);
  chordName(chordId(2, MAJ), n, sizeof n); TEST_ASSERT_EQUAL_STRING("D", n);
}

// ------------------------------------------------------------------ metronome maths
void test_beat_samples_and_clamps() {
  TEST_ASSERT_EQUAL(32000, beatSamples(60, 32000));
  TEST_ASSERT_EQUAL(16000, beatSamples(120, 32000));
  TEST_ASSERT_EQUAL(64000, beatSamples(30, 32000));
  TEST_ASSERT_EQUAL(6400, beatSamples(300, 32000));
  TEST_ASSERT_EQUAL(beatSamples(300, 32000), beatSamples(999, 32000));   // clamped
  TEST_ASSERT_EQUAL(beatSamples(30, 32000), beatSamples(-5, 32000));
  TEST_ASSERT_EQUAL(19200, beatSamples(100, 32000));
  TEST_ASSERT_EQUAL(30, clampBpm(1)); TEST_ASSERT_EQUAL(300, clampBpm(1000)); TEST_ASSERT_EQUAL(120, clampBpm(120));
  TEST_ASSERT_EQUAL(1, clampBeats(0)); TEST_ASSERT_EQUAL(9, clampBeats(12));
}
void test_tap_tempo() {
  uint32_t t3[] = {1000, 1500, 2000};
  TEST_ASSERT_EQUAL(0, tapBpm(t3, 1));
  TEST_ASSERT_EQUAL(120, tapBpm(t3, 3));
  uint32_t slow[] = {0, 2000};
  TEST_ASSERT_EQUAL(30, tapBpm(slow, 2));
  uint32_t fast[] = {0, 100};
  TEST_ASSERT_EQUAL(300, tapBpm(fast, 2));                  // 600 BPM clamps
  TapTempo tp;
  TEST_ASSERT_EQUAL(0, tp.tap(1000));
  TEST_ASSERT_EQUAL(100, tp.tap(1600));                     // 600 ms = 100 BPM
  TEST_ASSERT_EQUAL(100, tp.tap(2200));
  TEST_ASSERT_EQUAL(0, tp.tap(9000));                       // a long pause starts over
  TEST_ASSERT_EQUAL(120, tp.tap(9500));
  for (int i = 0; i < 12; i++) tp.tap(9500 + 500 * (i + 1)); // only the last taps count
  TEST_ASSERT_EQUAL(120, tp.tap(9500 + 500 * 13));
}

// ------------------------------------------------------------------ metronome engine
static std::vector<long> beatPositions(Metro& m, long samples, std::vector<int>* which = nullptr) {
  std::vector<long> pos; std::vector<int16_t> buf(CHUNK); uint32_t seen = m.beats;
  for (long done = 0; done < samples; done += CHUNK) {
    // render sample by sample inside the chunk to find the exact start of every beat
    for (int i = 0; i < CHUNK; i++) {
      m.render(buf.data(), 1);
      if (m.beats != seen) { seen = m.beats; pos.push_back(done + i); if (which) which->push_back((int)m.beat); }
    }
  }
  return pos;
}
void test_metro_beats_are_sample_exact() {
  Metro m; m.setBpm(120); m.setPerBar(4); m.start();
  auto p = beatPositions(m, FS * 10);
  TEST_ASSERT_EQUAL(20, (int)p.size());
  for (size_t i = 0; i < p.size(); i++) TEST_ASSERT_EQUAL_MESSAGE((long)i * 16000, p[i], "beat spacing at 120 BPM");
  Metro m2; m2.setBpm(97); m2.start();
  auto q = beatPositions(m2, FS * 30);
  uint32_t gap = beatSamples(97, FS);
  for (size_t i = 1; i < q.size(); i++) TEST_ASSERT_EQUAL((long)gap, q[i] - q[i - 1]);
  // no drift: 97 BPM for 30 s = 48.5 beats
  TEST_ASSERT_TRUE(q.size() == 49 || q.size() == 48);
}
void test_metro_accent_on_the_first_beat() {
  Metro m; m.setBpm(240); m.setPerBar(3); m.start();
  std::vector<int> w; beatPositions(m, FS * 3, &w);
  TEST_ASSERT_TRUE(w.size() >= 12);
  for (size_t i = 0; i < w.size(); i++) TEST_ASSERT_EQUAL((int)(i % 3), w[i]);
  // the accent is louder and the click is not clipped
  auto peak = [](Metro& mm, int beatNo) {
    int16_t b[CHUNK]; int pk = 0; (void)beatNo;
    for (int c = 0; c < 4; c++) { mm.render(b, CHUNK); for (int i = 0; i < CHUNK; i++) pk = std::max(pk, abs((int)b[i])); }
    return pk;
  };
  Metro a; a.setBpm(60); a.setPerBar(2); a.start();
  int pAcc = peak(a, 0);                                    // the first 32 ms hold the accent click
  int16_t skip[CHUNK]; for (int i = 0; i < 32000 / CHUNK - 4; i++) a.render(skip, CHUNK);
  int pNorm = peak(a, 1);
  TEST_ASSERT_TRUE(pAcc > pNorm);
  TEST_ASSERT_TRUE(pAcc < 30000 && pNorm > 5000);
}
void test_metro_silent_when_stopped_and_tempo_change_midway() {
  Metro m; int16_t b[CHUNK];
  m.render(b, CHUNK); for (int i = 0; i < CHUNK; i++) TEST_ASSERT_EQUAL(0, b[i]);
  m.setBpm(60); m.start(); for (int i = 0; i < 20; i++) m.render(b, CHUNK);
  m.stop(); m.render(b, CHUNK); for (int i = 0; i < CHUNK; i++) TEST_ASSERT_EQUAL(0, b[i]);
  TEST_ASSERT_FALSE(m.running);
  m.start(); TEST_ASSERT_EQUAL(0, (int)m.beats);            // a new start begins on the accent
  m.render(b, 1); TEST_ASSERT_EQUAL(1, (int)m.beats); TEST_ASSERT_EQUAL(0, m.beat);
  // faster tempo applies from the next beat, no crash, gaps are one of the two lengths
  m.setBpm(240); long cnt = 0; uint32_t seen = m.beats; long last = 0; std::vector<long> gaps;
  for (long i = 0; i < FS * 4; i++) { m.render(b, 1); cnt++; if (m.beats != seen) { seen = m.beats; gaps.push_back(cnt - last); last = cnt; } }
  TEST_ASSERT_TRUE(gaps.size() >= 12);
  for (size_t i = 1; i < gaps.size(); i++) TEST_ASSERT_EQUAL(8000, gaps[i]);
  // fewer beats per bar mid-way never indexes past the bar
  m.setPerBar(2); for (long i = 0; i < FS * 2; i++) { m.render(b, 1); TEST_ASSERT_TRUE(m.beat < 2); }
}

// ------------------------------------------------------------------ trainer and records
void test_trainer_counts_changes_in_60_seconds() {
  Trainer t; TEST_ASSERT_EQUAL(Trainer::PICK, t.st);
  TEST_ASSERT_FALSE(t.press(100));                          // not started: ignored
  t.start(1000);
  TEST_ASSERT_EQUAL(60000, (int)t.leftMs(1000));
  TEST_ASSERT_TRUE(t.press(1500)); TEST_ASSERT_EQUAL(1, t.shown);
  TEST_ASSERT_TRUE(t.press(2000)); TEST_ASSERT_EQUAL(0, t.shown);
  TEST_ASSERT_FALSE(t.press(2050));                         // 50 ms later: key bounce, not a change
  TEST_ASSERT_TRUE(t.press(2200));
  TEST_ASSERT_EQUAL(3, t.changes);
  TEST_ASSERT_EQUAL(30000, (int)t.leftMs(31000));
  TEST_ASSERT_FALSE(t.tick(59999));
  TEST_ASSERT_FALSE(t.press(61000));                        // exactly at the end: late, not counted
  TEST_ASSERT_TRUE(t.tick(61000));
  TEST_ASSERT_EQUAL(Trainer::DONE, t.st);
  TEST_ASSERT_EQUAL(0, (int)t.leftMs(70000));
  TEST_ASSERT_FALSE(t.press(62000)); TEST_ASSERT_EQUAL(3, t.changes);
  // the first press is never debounced, even at 0 ms
  Trainer u; u.start(5000); TEST_ASSERT_TRUE(u.press(5001));
}
void test_records_per_pair_order_free() {
  Records r; r.n = 0;
  TEST_ASSERT_EQUAL(0, r.best(3, 9));
  TEST_ASSERT_TRUE(r.submit(3, 9, 20));
  TEST_ASSERT_EQUAL(20, r.best(9, 3));                      // the order of the two chords does not matter
  TEST_ASSERT_FALSE(r.submit(9, 3, 20));                    // equal is not a record
  TEST_ASSERT_FALSE(r.submit(3, 9, 12)); TEST_ASSERT_EQUAL(20, r.best(3, 9));
  TEST_ASSERT_TRUE(r.submit(9, 3, 31)); TEST_ASSERT_EQUAL(31, r.best(3, 9));
  TEST_ASSERT_FALSE(r.submit(1, 2, 0)); TEST_ASSERT_EQUAL(1, r.n);   // a zero score is not stored
  for (int i = 0; i < 20; i++) r.submit(i, i + 10, 5 + i);
  TEST_ASSERT_EQUAL(Records::N, r.n);                       // the oldest pairs fall out
  TEST_ASSERT_EQUAL(0, r.best(3, 9));
  TEST_ASSERT_EQUAL(24, r.best(19, 29));
  TEST_ASSERT_TRUE(r.valid());
  Records bad = r; bad.e[0].a = 40; TEST_ASSERT_FALSE(bad.valid());
  bad = r; bad.e[1].b = bad.e[1].a; TEST_ASSERT_FALSE(bad.valid());
  bad = r; bad.n = 99; TEST_ASSERT_FALSE(bad.valid());
}

// ------------------------------------------------------------------ app: keys
static Input key(char c) { Input i; i.ch = c; i.any = true; return i; }
static Input ok() { Input i; i.ok = true; i.any = true; return i; }
static Input sp() { Input i; i.space = true; i.any = true; return i; }
static Input back() { Input i; i.back = true; return i; }
static Input L() { Input i; i.left = true; i.any = true; return i; }
static Input R() { Input i; i.right = true; i.any = true; return i; }
static Input U() { Input i; i.up = true; i.any = true; return i; }
static Input D() { Input i; i.down = true; i.any = true; return i; }

void test_app_menu_navigation() {
  Metro m; App a(m); uint32_t t = 100;
  TEST_ASSERT_EQUAL(App::MENU, a.scr);
  a.update(D(), t += 50); TEST_ASSERT_EQUAL(1, a.menuSel);
  a.update(U(), t += 50); a.update(U(), t += 50); TEST_ASSERT_EQUAL(3, a.menuSel);   // wraps
  a.update(ok(), t += 50); TEST_ASSERT_EQUAL(App::SCALES, a.scr);
  a.update(back(), t += 50); TEST_ASSERT_EQUAL(App::MENU, a.scr);
  a.update(key('1'), t += 50); TEST_ASSERT_EQUAL(App::METRO, a.scr);
  a.update(back(), t += 50);
  a.update(key('3'), t += 50); TEST_ASSERT_EQUAL(App::CHORDS, a.scr);
  a.update(back(), t += 50);
  a.update(key('2'), t += 50); TEST_ASSERT_EQUAL(App::TRAIN, a.scr);
}
void test_app_metronome_keys() {
  Metro m; App a(m); uint32_t t = 1000;
  a.update(key('1'), t);
  TEST_ASSERT_EQUAL(100, m.bpm);
  a.update(R(), t += 100); TEST_ASSERT_EQUAL(101, m.bpm);
  a.update(L(), t += 100); a.update(L(), t += 100); TEST_ASSERT_EQUAL(99, m.bpm);
  a.update(U(), t += 100); TEST_ASSERT_EQUAL(104, m.bpm);
  a.update(D(), t += 100); a.update(D(), t += 100); TEST_ASSERT_EQUAL(94, m.bpm);
  for (int i = 0; i < 100; i++) a.update(U(), t += 10); TEST_ASSERT_EQUAL(BPM_MAX, m.bpm);
  for (int i = 0; i < 100; i++) a.update(D(), t += 10); TEST_ASSERT_EQUAL(BPM_MIN, m.bpm);
  a.update(key(']'), t += 100); TEST_ASSERT_EQUAL(5, m.perBar);
  for (int i = 0; i < 12; i++) a.update(key(']'), t += 100);
  TEST_ASSERT_EQUAL(BEATS_MAX, m.perBar);
  for (int i = 0; i < 12; i++) a.update(key('['), t += 100);
  TEST_ASSERT_EQUAL(BEATS_MIN, m.perBar);
  TEST_ASSERT_FALSE(m.running);
  a.update(sp(), t += 100); TEST_ASSERT_TRUE(m.running);
  a.update(sp(), t += 100); TEST_ASSERT_FALSE(m.running);
  a.update(ok(), t += 100); TEST_ASSERT_TRUE(m.running);
  a.update(back(), t += 100); TEST_ASSERT_FALSE(m.running); TEST_ASSERT_EQUAL(App::MENU, a.scr);   // leaving stops the click
  TEST_ASSERT_TRUE(a.dirty);
}
void test_app_tap_tempo_sets_bpm() {
  Metro m; App a(m); uint32_t t = 5000;
  a.update(key('1'), t);
  a.update(key('t'), t += 100); TEST_ASSERT_EQUAL(100, m.bpm);   // one tap: nothing yet
  a.update(key('t'), t += 500); TEST_ASSERT_EQUAL(120, m.bpm);
  a.update(key('t'), t += 500); TEST_ASSERT_EQUAL(120, m.bpm);
  a.update(key('t'), t += 400); TEST_ASSERT_TRUE(m.bpm > 120 && m.bpm < 135);
}
void test_app_key_repeat() {
  Metro m; App a(m); uint32_t t = 1000;
  a.update(key('1'), t);
  Input in = R(); in.held = '/'; a.update(in, t += 10); TEST_ASSERT_EQUAL(101, m.bpm);
  Input h; h.held = '/';
  for (int i = 0; i < 40; i++) a.update(h, t += 10);       // 400 ms: still waiting for the repeat delay
  TEST_ASSERT_EQUAL(101, m.bpm);
  for (int i = 0; i < 20; i++) a.update(h, t += 10);       // +200 ms: repeating every 70 ms
  TEST_ASSERT_TRUE(m.bpm >= 103 && m.bpm <= 105);
  int b = m.bpm; a.update(Input(), t += 10); a.update(Input(), t += 400); TEST_ASSERT_EQUAL(b, m.bpm);   // released: stops
}
void test_app_chord_book_and_scale_keys() {
  Metro m; App a(m); uint32_t t = 100;
  a.update(key('3'), t);
  TEST_ASSERT_EQUAL(0, a.cRoot);
  a.update(R(), t += 50); TEST_ASSERT_EQUAL(1, a.cRoot);
  a.update(L(), t += 50); a.update(L(), t += 50); TEST_ASSERT_EQUAL(11, a.cRoot);   // wraps
  a.update(D(), t += 50); TEST_ASSERT_EQUAL(MIN, a.cQual);
  a.update(D(), t += 50); a.update(D(), t += 50); TEST_ASSERT_EQUAL(MAJ, a.cQual);
  a.update(U(), t += 50); TEST_ASSERT_EQUAL(DOM7, a.cQual);
  a.update(back(), t += 50); a.update(key('4'), t += 50);
  TEST_ASSERT_EQUAL(App::SCALES, a.scr); TEST_ASSERT_EQUAL(9, a.sRoot); TEST_ASSERT_EQUAL(MINOR, a.sKind);
  a.update(R(), t += 50); TEST_ASSERT_EQUAL(10, a.sRoot);
  a.update(D(), t += 50); TEST_ASSERT_EQUAL(PENT_MAJ, a.sKind);
  for (int i = 0; i < 5; i++) a.update(D(), t += 50);
  TEST_ASSERT_EQUAL(PENT_MAJ, a.sKind);                     // 5 scales: five steps come round
  TEST_ASSERT_FALSE(a.names); a.update(sp(), t += 50); TEST_ASSERT_TRUE(a.names);
}
void test_app_trainer_flow_and_record() {
  Metro m; App a(m); uint32_t t = 1000;
  a.update(key('2'), t);
  TEST_ASSERT_EQUAL(App::T_A, a.tph);
  a.update(R(), t += 50); TEST_ASSERT_EQUAL(chordId(1, MAJ), a.chA);
  a.update(L(), t += 50);
  a.update(ok(), t += 50); TEST_ASSERT_EQUAL(App::T_B, a.tph);
  a.chB = a.chA;
  a.update(ok(), t += 50); TEST_ASSERT_EQUAL(App::T_B, a.tph); TEST_ASSERT_EQUAL(SFX_ERR, a.sfx);   // the same chord twice is refused
  a.sfx = SFX_NONE;
  a.update(R(), t += 50); a.update(ok(), t += 50); TEST_ASSERT_EQUAL(App::T_READY, a.tph);
  int A = a.chA, B = a.chB; TEST_ASSERT_TRUE(A != B);
  a.update(ok(), t += 50); TEST_ASSERT_EQUAL(Trainer::RUN, a.tr.st); TEST_ASSERT_EQUAL(SFX_GO, a.sfx); a.sfx = SFX_NONE;
  uint32_t t0 = t;
  for (int i = 0; i < 25; i++) { a.update(key('x'), t += 600); TEST_ASSERT_EQUAL(SFX_COUNT, a.sfx); a.sfx = SFX_NONE; }
  TEST_ASSERT_EQUAL(25, a.tr.changes);
  a.update(Input(), t0 + TRAIN_MS + 1);
  TEST_ASSERT_EQUAL(Trainer::DONE, a.tr.st); TEST_ASSERT_TRUE(a.tr.newRecord); TEST_ASSERT_TRUE(a.recDirty);
  TEST_ASSERT_EQUAL(SFX_RECORD, a.sfx); TEST_ASSERT_EQUAL(25, a.rec.best(A, B)); a.sfx = SFX_NONE;
  // second round, worse: no record, best stays
  t = t0 + TRAIN_MS + 100;
  a.update(ok(), t); TEST_ASSERT_EQUAL(Trainer::RUN, a.tr.st); uint32_t t1 = t;
  for (int i = 0; i < 10; i++) a.update(sp(), t += 700);
  a.update(Input(), t1 + TRAIN_MS);
  TEST_ASSERT_EQUAL(10, a.tr.changes); TEST_ASSERT_FALSE(a.tr.newRecord); TEST_ASSERT_EQUAL(SFX_DONE, a.sfx);
  TEST_ASSERT_EQUAL(25, a.rec.best(B, A));
  // Esc during a run stops it without a result
  t = t1 + TRAIN_MS + 100; a.recDirty = false;
  a.update(ok(), t); a.update(key('x'), t += 500);
  a.update(back(), t += 100); TEST_ASSERT_EQUAL(Trainer::PICK, a.tr.st); TEST_ASSERT_EQUAL(App::T_READY, a.tph); TEST_ASSERT_FALSE(a.recDirty);
  a.update(back(), t += 100); TEST_ASSERT_EQUAL(App::T_B, a.tph);
  a.update(back(), t += 100); TEST_ASSERT_EQUAL(App::T_A, a.tph);
  a.update(back(), t += 100); TEST_ASSERT_EQUAL(App::MENU, a.scr);
}
void test_app_trainer_ignores_presses_after_time() {
  Metro m; App a(m); uint32_t t = 0;
  a.update(key('2'), t += 10); a.update(ok(), t += 50); a.update(R(), t += 50); a.update(ok(), t += 50); a.update(ok(), t += 50);
  uint32_t t0 = t; a.update(key('x'), t += 300);
  a.update(key('x'), t0 + TRAIN_MS + 500);                  // after the time: finishes, does not count
  TEST_ASSERT_EQUAL(Trainer::DONE, a.tr.st); TEST_ASSERT_EQUAL(1, a.tr.changes);
}
void test_saved_roundtrip_and_validation() {
  Metro m; App a(m); a.m->setBpm(173); a.m->setPerBar(7); a.cRoot = 5; a.cQual = DOM7; a.sRoot = 2; a.sKind = BLUES; a.chA = 4; a.chB = 17; a.names = true;
  Saved s = a.pack(); TEST_ASSERT_TRUE(validSaved(s));
  Records r; r.n = 0; r.submit(4, 17, 33);
  Metro m2; App b(m2); b.restore(&s, &r);
  TEST_ASSERT_EQUAL(173, m2.bpm); TEST_ASSERT_EQUAL(7, m2.perBar); TEST_ASSERT_EQUAL(5, b.cRoot); TEST_ASSERT_EQUAL(DOM7, b.cQual);
  TEST_ASSERT_EQUAL(2, b.sRoot); TEST_ASSERT_EQUAL(BLUES, b.sKind); TEST_ASSERT_EQUAL(4, b.chA); TEST_ASSERT_EQUAL(17, b.chB); TEST_ASSERT_TRUE(b.names);
  TEST_ASSERT_EQUAL(33, b.rec.best(17, 4)); TEST_ASSERT_FALSE(b.dirty);
  Saved bad = s; bad.ver = 9; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.bpm_hi = 5; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.perBar = 0; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.trainB = 36; TEST_ASSERT_FALSE(validSaved(bad));
  bad = s; bad.scaleKind = NSCALES; TEST_ASSERT_FALSE(validSaved(bad));
  Metro m3; App c(m3); c.restore(&bad, nullptr); TEST_ASSERT_EQUAL(100, m3.bpm);   // corrupt settings are ignored
  Saved same = s; same.trainB = same.trainA;
  Metro m4; App d(m4); d.restore(&same, nullptr); TEST_ASSERT_TRUE(d.chA != d.chB);
}

// ------------------------------------------------------------------ screens
struct Check : gx::Gfx {
  int bad = 0, calls = 0; std::string why;
  void chk(int x, int y, int w, int h, const char* what) {
    calls++;
    if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) { bad++; char b[80]; snprintf(b, sizeof b, "%s %d,%d %dx%d; ", what, x, y, w, h); if (why.size() < 400) why += b; }
  }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h, "fillRect"); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h, "drawRect"); }
  void line(int a, int b, int c, int d, uint16_t) override { chk(std::min(a, c), std::min(b, d), abs(c - a) + 1, abs(d - b) + 1, "line"); }
  void fillCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1, "fillCircle"); }
  void drawCircle(int x, int y, int r, uint16_t) override { chk(x - r, y - r, 2 * r + 1, 2 * r + 1, "drawCircle"); }
  void fillTri(int, int, int, int, int, int, uint16_t) override { calls++; }
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, 6 * size * (int)strlen(s), 8 * size, "text"); }
};
static void drawOk(App& a, const char* what) {
  Check c; a.draw(c);
  char msg[500]; snprintf(msg, sizeof msg, "%s: %d outside the 240x135 screen: %s", what, c.bad, c.why.c_str());
  TEST_ASSERT_TRUE_MESSAGE(c.calls > 5, what);
  TEST_ASSERT_EQUAL_MESSAGE(0, c.bad, msg);
}
void test_screens_stay_on_display_every_state() {
  Metro m; App a(m); uint32_t t = 100;
  drawOk(a, "menu");
  for (int bpm : {30, 100, 300}) for (int per : {1, 4, 9}) {
    m.setBpm(bpm); m.setPerBar(per); a.scr = App::METRO;
    for (bool run : {false, true}) { if (run) m.start(); else m.stop(); drawOk(a, "metro"); }
  }
  m.stop();
  a.scr = App::CHORDS;
  for (int id = 0; id < NCHORDS; id++) { a.cRoot = chordRoot(id); a.cQual = chordQual(id); drawOk(a, "chords"); }
  a.scr = App::SCALES;
  for (int s = 0; s < NSCALES; s++) for (int r = 0; r < 12; r++) for (bool n : {false, true}) { a.sKind = s; a.sRoot = r; a.names = n; drawOk(a, "scales"); }
  a.scr = App::TRAIN;
  for (int ph : {App::T_A, App::T_B, App::T_READY}) { a.tph = (App::TPhase)ph; for (int id : {0, 13, 35}) { a.chA = id; a.chB = (id + 7) % 36; drawOk(a, "trainer set-up"); } }
  a.tph = App::T_READY; a.rec.n = 0; a.rec.submit(a.chA, a.chB, 128); drawOk(a, "ready with record");
  a.tr.start(t);
  for (uint32_t dt : {0u, 1000u, 30000u, 52000u, 59999u}) { a.now = t + dt; a.tr.changes = (int)(dt / 400); drawOk(a, "trainer run"); }
  a.tr.st = Trainer::DONE; a.tr.changes = 128; a.tr.newRecord = true; drawOk(a, "done record");
  a.tr.newRecord = false; drawOk(a, "done");
}
void test_every_barre_and_open_diagram_draws_a_dot_per_fretted_string() {
  struct Cnt : gx::Gfx {
    int circles = 0;
    void clear(uint16_t) override {} void fillRect(int, int, int, int, uint16_t) override {} void drawRect(int, int, int, int, uint16_t) override {}
    void line(int, int, int, int, uint16_t) override {} void drawCircle(int, int, int, uint16_t) override {}
    void fillCircle(int, int, int r, uint16_t) override { if (r >= 3) circles++; }
    void fillTri(int, int, int, int, int, int, uint16_t) override {} void text(int, int, int, uint16_t, uint16_t, const char*) override {}
  };
  Metro m; App a(m);
  for (int id = 0; id < NCHORDS; id++) {
    Shape s = chordShape(id); int fretted = 0; for (int i = 0; i < NSTR; i++) fretted += s.fret[i] > 0;
    Cnt c; a.drawShape(c, 100, 40, s, 1); TEST_ASSERT_EQUAL(fretted, c.circles);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_note_names_and_strings);
  RUN_TEST(test_scale_sizes_and_known_notes);
  RUN_TEST(test_scale_fretboard_counts_and_degrees);
  RUN_TEST(test_every_chord_has_the_right_notes);
  RUN_TEST(test_known_chord_fingerings);
  RUN_TEST(test_beat_samples_and_clamps);
  RUN_TEST(test_tap_tempo);
  RUN_TEST(test_metro_beats_are_sample_exact);
  RUN_TEST(test_metro_accent_on_the_first_beat);
  RUN_TEST(test_metro_silent_when_stopped_and_tempo_change_midway);
  RUN_TEST(test_trainer_counts_changes_in_60_seconds);
  RUN_TEST(test_records_per_pair_order_free);
  RUN_TEST(test_app_menu_navigation);
  RUN_TEST(test_app_metronome_keys);
  RUN_TEST(test_app_tap_tempo_sets_bpm);
  RUN_TEST(test_app_key_repeat);
  RUN_TEST(test_app_chord_book_and_scale_keys);
  RUN_TEST(test_app_trainer_flow_and_record);
  RUN_TEST(test_app_trainer_ignores_presses_after_time);
  RUN_TEST(test_saved_roundtrip_and_validation);
  RUN_TEST(test_screens_stay_on_display_every_state);
  RUN_TEST(test_every_barre_and_open_diagram_draws_a_dot_per_fretted_string);
  return UNITY_END();
}
