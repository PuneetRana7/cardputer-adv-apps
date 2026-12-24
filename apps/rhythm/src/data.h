// rhythm: the three own chiptune tracks as data. Everything is written for this app (no samples, no third-party tunes).
//
// A track is a list of 4-bar sections. Each bar is 16 sixteenth-note steps. The lead melody is a 16-char string per bar:
//   '1'..'7' scale degree, '8' = degree 1 an octave up, '9' = degree 2 an octave up, '-' keep the note, '.' rest.
// The chord progression (one root degree per bar of a section) drives the bass pattern. Drum patterns are 16-char strings
// ('x' = hit, 'o' = open hat). The note chart is generated from the melody and the snare, so it is in sync with the music.
#pragma once
#include <stdint.h>

namespace rh {

constexpr int NSONGS = 3;
constexpr int NSEC = 4;          // distinct sections per track (A..D)
constexpr int STEPS = 16;        // steps per bar
constexpr int COUNTIN = 16;      // one bar of count-in clicks before step 0 of the song

struct Drum { const char* kick; const char* snare; const char* hat; };

// P0 soft, P1 four on the floor + offbeat hats, P2 driving, P3 break, P4 busy
constexpr Drum DRUMS[5] = {
  {"x.......x.......", "....x.......x...", "x.x.x.x.x.x.x.x."},
  {"x...x...x...x...", "....x.......x...", ".o.x.o.x.o.x.o.x"},
  {"x..x..x...x.x...", "....x.......x...", "xxxxxxxxxxxxxxxx"},
  {"x...............", "................", "x...x...x...x..."},
  {"x.xx..x.x.xx..x.", "....x..x....x.xx", "x.xxx.xxx.xxx.xx"},
};

// bass templates: R root, r root + octave, F fifth above the root
constexpr const char* BASS[3] = {
  "R...R...R...R...",
  "R.R.R.R.R.R.R.R.",
  "R..RR.r.R..RR.r.",
};

struct Song {
  const char* name;
  const char* sub;            // short description (RU / EN picked by the app)
  const char* subRu;
  float bpm;
  int root;                   // MIDI note of scale degree 1 for the lead
  bool minor;
  uint8_t chords[4];          // root degree of each bar of a section (1..7)
  const char* mel[NSEC][4];   // melody per section and bar
  uint8_t secDrum[NSEC];      // drum pattern per section
  const char* order;          // section letters, 4 bars each
  uint8_t bassStyle;
  float duty;                 // lead pulse width
  uint8_t level;              // 0 easy, 1 normal, 2 hard (chart density)
  float travel;               // seconds a note needs to fall from the top to the hit line
};

constexpr Song SONGS[NSONGS] = {
  {"PIXEL DAWN", "Easy, 104 BPM", "Лёгкий, 104 уд/мин", 104.0f, 60, false, {1, 5, 6, 4},
   {{"3...5...8...5...", "7...5...2...5...", "6...8...3...8...", "6...4...6.4.1..."},
    {"8...7...8...5...", "7...5...7...2...", "6...8...9...8...", "6...4...5...3..."},
    {"5.......3.......", "5.......7.......", "6.......8.......", "4...6...8......."},
    {"8...5...8...5.3.", "7...2...7...2.5.", "6...8...6...8.3.", "4...6...8...9..."}},
   {0, 1, 3, 1}, "ABABCBD", 0, 0.5f, 0, 1.7f},
  {"NEON RUN", "Normal, 128 BPM", "Средний, 128 уд/мин", 128.0f, 69, true, {1, 6, 3, 7},
   {{"1.3.5.3.1.3.5.3.", "6.1.4.1.6.1.4.1.", "3.5.7.5.3.5.7.5.", "7.2.4.2.7.2.4.2."},
    {"8.7.8.5.3.5.7.5.", "8.6.8.6.4.6.1.4.", "9.8.7.5.7.8.9.8.", "7.8.9.8.7.4.2.4."},
    {"1...3...5...8...", "6...8...6...4...", "5...7...9...7...", "7...2...4...2..."},
    {"8.9.8.7.8.7.5.7.", "6.8.6.4.6.4.1.4.", "5.7.5.3.5.7.9.7.", "7.9.8.7.5.4.2.-."}},
   {1, 2, 3, 2}, "ABCABCBD", 1, 0.25f, 1, 1.45f},
  {"OVERCLOCK", "Hard, 156 BPM", "Сложный, 156 уд/мин", 156.0f, 62, true, {1, 6, 3, 7},
   {{"1.35.35.1.35.357", "6.81.81.6.81.8.6", "3.57.57.3.57.579", "7.24.24.7.24.242"},
    {"8798.5.38798.5.3", "6.8.6486.8.6.4.6", "5.7.9.75.7.9.75.", "7.9.8.74.7.9.87."},
    {"1.......3.5.8.5.", "6.......8.6.4.6.", "3.......5.7.9.7.", "7.......9.8.7.4."},
    {"8.9.8.9.8.9.8.9.", "8.6.8.9.8.6.4.6.", "9.8.7.5.7.8.9.8.", "8.9.8.9.8.-.-.-."}},
   {2, 4, 3, 4}, "ABABCABABD", 2, 0.125f, 2, 1.2f},
};

constexpr int MAJOR[7] = {0, 2, 4, 5, 7, 9, 11};
constexpr int MINOR[7] = {0, 2, 3, 5, 7, 8, 10};

// MIDI note of a melody character; 0 for none
inline int melNote(const Song& s, char c) {
  if (c < '1' || c > '9') return 0;
  int d = c - '1';                               // 0..8
  const int* sc = s.minor ? MINOR : MAJOR;
  return s.root + sc[d % 7] + 12 * (d / 7);
}
inline int bassNote(const Song& s, int chordDeg, char c) {
  const int* sc = s.minor ? MINOR : MAJOR;
  int base = s.root - 24 + sc[(chordDeg - 1) % 7];
  if (c == 'R') return base;
  if (c == 'r') return base + 12;
  if (c == 'F') return base + 7;
  return 0;
}
inline int songBars(const Song& s) { int n = 0; while (s.order[n]) n++; return n * 4; }

}  // namespace rh
