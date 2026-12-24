// Guitar theory, pure functions (no Arduino): notes, scales on the fretboard, chord shapes, metronome maths, tap tempo.
// Strings are numbered 0..5 from the low E to the high E (standard tuning E A D G B E).
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

namespace gt {

// ---------------------------------------------------------------- notes
constexpr int NSTR = 6, NFRET = 12;
constexpr int OPEN_PC[NSTR] = {4, 9, 2, 7, 11, 4};          // pitch class of each open string: E A D G B E
inline const char* noteName(int pc) {
  static const char* N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return N[((pc % 12) + 12) % 12];
}
inline int pcAt(int str, int fret) { return (OPEN_PC[str] + fret) % 12; }
// absolute pitch in semitones above C0 (E2 = 28): lets a test tell which note of a chord sounds lowest
inline int pitchAt(int str, int fret) {
  static const int base[NSTR] = {28, 33, 38, 43, 47, 52};
  return base[str] + fret;
}

// ---------------------------------------------------------------- scales
enum Scale : uint8_t { MAJOR, MINOR, PENT_MAJ, PENT_MIN, BLUES, NSCALES };
inline const char* scaleName(int s) {
  static const char* N[NSCALES] = {"Major", "Minor", "Pent major", "Pent minor", "Blues"};
  return N[s];
}
inline uint16_t scaleMask(int s) {   // bit i = degree i semitones above the tonic
  static const int iv[NSCALES][8] = {
    {0, 2, 4, 5, 7, 9, 11, -1}, {0, 2, 3, 5, 7, 8, 10, -1}, {0, 2, 4, 7, 9, -1, -1, -1},
    {0, 3, 5, 7, 10, -1, -1, -1}, {0, 3, 5, 6, 7, 10, -1, -1}};
  uint16_t m = 0;
  for (int i = 0; i < 8 && iv[s][i] >= 0; i++) m |= (uint16_t)1 << iv[s][i];
  return m;
}
inline int scaleSize(int s) { int n = 0; for (uint16_t m = scaleMask(s); m; m >>= 1) n += m & 1; return n; }
// 0 = not in the scale, 1 = in the scale, 2 = the tonic
inline int fretMark(int root, int scale, int str, int fret) {
  int d = ((pcAt(str, fret) - root) % 12 + 12) % 12;
  if (d == 0) return 2;
  return (scaleMask(scale) >> d) & 1;
}
inline int scaleDegree(int root, int scale, int str, int fret) {   // 1-based position in the scale, 0 if outside
  int d = ((pcAt(str, fret) - root) % 12 + 12) % 12;
  uint16_t m = scaleMask(scale);
  if (!((m >> d) & 1)) return 0;
  int k = 0; for (int i = 0; i <= d; i++) k += (m >> i) & 1;
  return k;
}

// ---------------------------------------------------------------- chords
enum Quality : uint8_t { MAJ, MIN, DOM7, NQUAL };
constexpr int NCHORDS = 12 * NQUAL;                          // chord id = root * NQUAL + quality
inline int chordId(int root, int q) { return root * NQUAL + q; }
inline int chordRoot(int id) { return id / NQUAL; }
inline int chordQual(int id) { return id % NQUAL; }
inline uint16_t qualMask(int q) { return q == MAJ ? 0x091 : q == MIN ? 0x089 : 0x491; }   // 0,4,7 / 0,3,7 / 0,4,7,10
inline void chordName(int id, char* out, size_t n) {
  static const char* S[NQUAL] = {"", "m", "7"};
  snprintf(out, n, "%s%s", noteName(chordRoot(id)), S[chordQual(id)]);
}
inline const char* qualName(int q) { static const char* N[NQUAL] = {"major", "minor", "7th"}; return N[q]; }

struct Shape {
  int8_t fret[NSTR];   // -1 = muted, 0 = open, n = absolute fret
  int8_t base;         // fret shown at the top of the diagram (1 = nut)
  bool barre;
};

// open chords, chord id -> frets (strings low E..high E)
struct OpenShape { int id; int8_t f[NSTR]; };
inline const OpenShape* openShapes(int* n) {
  static const OpenShape T[] = {
    {chordId(0, MAJ), {-1, 3, 2, 0, 1, 0}},  {chordId(9, MAJ), {-1, 0, 2, 2, 2, 0}},  {chordId(7, MAJ), {3, 2, 0, 0, 0, 3}},
    {chordId(4, MAJ), {0, 2, 2, 1, 0, 0}},   {chordId(2, MAJ), {-1, -1, 0, 2, 3, 2}},
    {chordId(9, MIN), {-1, 0, 2, 2, 1, 0}},  {chordId(4, MIN), {0, 2, 2, 0, 0, 0}},   {chordId(2, MIN), {-1, -1, 0, 2, 3, 1}},
    {chordId(0, DOM7), {-1, 3, 2, 3, 1, 0}}, {chordId(9, DOM7), {-1, 0, 2, 0, 2, 0}}, {chordId(7, DOM7), {3, 2, 0, 0, 0, 1}},
    {chordId(4, DOM7), {0, 2, 0, 1, 0, 0}},  {chordId(2, DOM7), {-1, -1, 0, 2, 1, 2}}, {chordId(11, DOM7), {-1, 2, 1, 2, 0, 2}}};
  *n = (int)(sizeof T / sizeof T[0]);
  return T;
}
// barre templates relative to the root fret r: E shape (root on the low E) and A shape (root on the A string)
inline void barreFrets(int q, bool aShape, int r, int8_t* f) {
  static const int8_t E[NQUAL][NSTR] = {{0, 2, 2, 1, 0, 0}, {0, 2, 2, 0, 0, 0}, {0, 2, 0, 1, 0, 0}};
  static const int8_t A[NQUAL][NSTR] = {{-1, 0, 2, 2, 2, 0}, {-1, 0, 2, 2, 1, 0}, {-1, 0, 2, 0, 2, 0}};
  for (int s = 0; s < NSTR; s++) { int8_t v = aShape ? A[q][s] : E[q][s]; f[s] = v < 0 ? -1 : (int8_t)(v + r); }
}
inline Shape chordShape(int id) {
  Shape sh; memset(&sh, 0, sizeof sh);
  int n; const OpenShape* o = openShapes(&n);
  for (int i = 0; i < n; i++) if (o[i].id == id) {
    for (int s = 0; s < NSTR; s++) sh.fret[s] = o[i].f[s];
    sh.base = 1; sh.barre = false; return sh;
  }
  int root = chordRoot(id), q = chordQual(id);
  int rE = ((root - 4) % 12 + 12) % 12, rA = ((root - 9) % 12 + 12) % 12;
  bool a = rA != 0 && (rE == 0 || rA < rE);
  int r = a ? rA : rE;                                       // 1..6: the lowest barre position
  barreFrets(q, a, r, sh.fret);
  sh.barre = true; sh.base = (int8_t)(r <= 2 ? 1 : r);       // low barres still show the nut
  return sh;
}
inline int shapeMinFret(const Shape& s) { int m = 99; for (int i = 0; i < NSTR; i++) if (s.fret[i] > 0 && s.fret[i] < m) m = s.fret[i]; return m == 99 ? 0 : m; }
inline int shapeMaxFret(const Shape& s) { int m = 0; for (int i = 0; i < NSTR; i++) if (s.fret[i] > m) m = s.fret[i]; return m; }
// what the shape sounds: pitch classes as a mask; lowest sounding string's pitch class in *bass
inline uint16_t shapePcMask(const Shape& s, int* bass = nullptr) {
  uint16_t m = 0; int low = 999;
  for (int i = 0; i < NSTR; i++) if (s.fret[i] >= 0) {
    m |= (uint16_t)1 << pcAt(i, s.fret[i]);
    if (pitchAt(i, s.fret[i]) < low) { low = pitchAt(i, s.fret[i]); if (bass) *bass = pcAt(i, s.fret[i]); }
  }
  return m;
}
inline void shapeText(const Shape& s, char* out, size_t n) {   // "x32010"
  size_t k = 0; bool wide = shapeMaxFret(s) > 9;
  for (int i = 0; i < NSTR && k + 4 < n; i++) {
    if (s.fret[i] < 0) out[k++] = 'x';
    else k += (size_t)snprintf(out + k, n - k, "%d", s.fret[i]);
    if (wide && i < NSTR - 1) out[k++] = '-';
  }
  out[k] = 0;
}

// ---------------------------------------------------------------- metronome maths
constexpr int BPM_MIN = 30, BPM_MAX = 300, BEATS_MIN = 1, BEATS_MAX = 9;
inline int clampBpm(int b) { return b < BPM_MIN ? BPM_MIN : b > BPM_MAX ? BPM_MAX : b; }
inline int clampBeats(int b) { return b < BEATS_MIN ? BEATS_MIN : b > BEATS_MAX ? BEATS_MAX : b; }
// samples between two beats; exact in 64 bit, rounded to nearest
inline uint32_t beatSamples(int bpm, int fs) { bpm = clampBpm(bpm); return (uint32_t)(((uint64_t)fs * 60 * 2 + bpm) / (2 * (uint64_t)bpm)); }
// BPM from the gaps of the last taps (ms); a pause over 2 s starts over; returns 0 until two taps are in
inline int tapBpm(const uint32_t* t, int n) {
  if (n < 2) return 0;
  double avg = (double)(t[n - 1] - t[0]) / (n - 1);
  if (avg <= 0) return 0;
  return clampBpm((int)(60000.0 / avg + 0.5));
}
struct TapTempo {
  uint32_t t[5]; int n = 0;
  int tap(uint32_t now) {
    if (n && now - t[n - 1] > 2000) n = 0;
    if (n == 5) { for (int i = 0; i < 4; i++) t[i] = t[i + 1]; n = 4; }
    t[n++] = now;
    return tapBpm(t, n);
  }
};

// ---------------------------------------------------------------- chord-change trainer
constexpr uint32_t TRAIN_MS = 60000, TRAIN_DEBOUNCE_MS = 120;
struct Trainer {
  enum State : uint8_t { PICK, RUN, DONE };
  State st = PICK;
  uint32_t t0 = 0, last = 0;
  int changes = 0;
  int shown = 0;               // 0 = chord A, 1 = chord B
  bool newRecord = false;
  void start(uint32_t now) { st = RUN; t0 = now; last = now; changes = 0; shown = 0; newRecord = false; }
  // returns true if the press counted as a change
  bool press(uint32_t now) {
    if (st != RUN || now - t0 >= TRAIN_MS) return false;
    if (changes > 0 && now - last < TRAIN_DEBOUNCE_MS) return false;
    last = now; changes++; shown ^= 1; return true;
  }
  uint32_t leftMs(uint32_t now) const { if (st != RUN) return st == DONE ? 0 : TRAIN_MS; uint32_t e = now - t0; return e >= TRAIN_MS ? 0 : TRAIN_MS - e; }
  bool tick(uint32_t now) { if (st == RUN && now - t0 >= TRAIN_MS) { st = DONE; return true; } return false; }
};

// best result per pair of chords (order does not matter), 16 pairs, the oldest is dropped
struct Records {
  struct E { uint8_t a, b; uint16_t best; };
  static constexpr int N = 16;
  E e[N]; int n = 0;
  static void norm(int& a, int& b) { if (a > b) { int t = a; a = b; b = t; } }
  int best(int a, int b) const { norm(a, b); for (int i = 0; i < n; i++) if (e[i].a == a && e[i].b == b) return e[i].best; return 0; }
  // true if this beats the stored best (and stores it)
  bool submit(int a, int b, int score) {
    norm(a, b);
    for (int i = 0; i < n; i++) if (e[i].a == a && e[i].b == b) {
      E x = e[i];
      bool rec = score > x.best;
      if (rec) x.best = (uint16_t)score;
      for (int j = i; j > 0; j--) e[j] = e[j - 1];     // most recent first
      e[0] = x; return rec;
    }
    if (score <= 0) return false;
    if (n < N) n++;
    for (int j = n - 1; j > 0; j--) e[j] = e[j - 1];
    e[0] = {(uint8_t)a, (uint8_t)b, (uint16_t)score};
    return true;
  }
  bool valid() const {
    if (n < 0 || n > N) return false;
    for (int i = 0; i < n; i++) if (e[i].a >= NCHORDS || e[i].b >= NCHORDS || e[i].a > e[i].b || e[i].a == e[i].b) return false;
    return true;
  }
};

}  // namespace gt
