// Keyboard layout, chords, step clock, drum pattern, arpeggiator order and loop recorder. Pure logic.
#pragma once
#include <stdint.h>
#include <string.h>
#include "dsp.h"

namespace sy {

// ---- layout: every letter is a note. Rows are octaves of the C major scale: z-m C3..B3, a-l C4..D5, q-p C5..E6.
inline bool noteKey(char c, int& row, int& idx) {
  static const char* const R[3] = {"zxcvbnm", "asdfghjkl", "qwertyuiop"};
  if (c == 0) return false;
  for (int r = 0; r < 3; r++) for (int i = 0; R[r][i]; i++) if (R[r][i] == c) { row = r; idx = i; return true; }
  return false;
}
inline int degreeSemis(int d) { static const int m[7] = {0, 2, 4, 5, 7, 9, 11}; return 12 * (d / 7) + m[d % 7]; }
inline int keyMidi(int row, int idx, int oct = 0, int trans = 0, bool sharp = false) {
  return 48 + 12 * row + degreeSemis(idx) + 12 * oct + trans + (sharp ? 1 : 0);
}
inline const char* noteName(int midi, char* buf) {   // buf >= 5
  static const char* const n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  int o = midi / 12 - 1;
  buf[0] = 0; strcpy(buf, n[midi % 12]);
  size_t l = strlen(buf); buf[l] = '0' + (o < 0 ? 0 : o); buf[l + 1] = 0;
  return buf;
}

// Chord on a key: 0 none (single note), 1 diatonic triad, 2 diatonic seventh. Returns the number of notes.
inline int chordNotes(int mode, int row, int idx, int oct, int trans, bool sharp, int* out) {
  int n = mode == 0 ? 1 : mode == 1 ? 3 : 4;
  for (int k = 0; k < n; k++) out[k] = keyMidi(row, idx + 2 * k, oct, trans, sharp);
  return n;
}
inline const char* chordName(int m) { return m == 0 ? "OFF" : m == 1 ? "TRI" : "7TH"; }

// ---- step clock: 16th-note ticks. Two ticks = one drum step (eighth note), 8 drum steps = one 4/4 bar.
struct Clock {
  float bpm = 100;
  double acc = 0;
  int tick = -1;          // index of the last fired tick
  bool running = true;
  static float clampBpm(float b) { return b < 40 ? 40 : b > 240 ? 240 : b; }
  void setBpm(float b) { bpm = clampBpm(b); }
  double spt() const { return (double)FS * 60.0 / bpm / 4.0; }   // samples per tick
  void restart() { acc = spt(); tick = -1; }                     // next advance fires tick 0
  int advance(int n) {
    if (!running) return 0;
    acc += n;
    int f = 0; double s = spt();
    while (acc >= s) { acc -= s; tick++; f++; }
    return f;
  }
};

constexpr int NSTEPS = 8, NTRACKS = 3;
inline const char* trackName(int t) { return t == 0 ? "KICK" : t == 1 ? "SNARE" : "HAT"; }
inline void defaultPattern(uint8_t* p) { p[0] = 0x11; p[1] = 0x44; p[2] = 0xFF; }   // kick 0,4  snare 2,6  hat every step

// ---- arpeggiator: picks the next note from the held notes (sorted ascending)
enum ArpMode { ARP_OFF = 0, ARP_UP = 1, ARP_DOWN = 2, ARP_UPDOWN = 3 };
inline const char* arpName(int m) { return m == 0 ? "OFF" : m == 1 ? "UP" : m == 2 ? "DOWN" : "U-D"; }
struct Arp {
  int idx = -1, dir = 1;
  void reset() { idx = -1; dir = 1; }
  // returns the index into a pool of n notes
  int next(int mode, int n) {
    if (n <= 0) { reset(); return -1; }
    if (mode == ARP_DOWN) { idx = idx <= 0 || idx >= n ? n - 1 : idx - 1; return idx; }
    if (mode == ARP_UP || n == 1) { idx = idx < 0 || idx + 1 >= n ? 0 : idx + 1; return idx; }
    if (idx < 0 || idx >= n) { idx = 0; dir = 1; return idx; }
    if (dir > 0 && idx + 1 >= n) dir = -1; else if (dir < 0 && idx <= 0) dir = 1;
    idx += dir; return idx;
  }
};

// ---- loop recorder: events with sample positions inside a fixed-length loop (two bars at the BPM of the recording)
struct LoopEv { uint32_t pos; int16_t midi; bool on; };
struct Looper {
  enum Ph { OFF, REC, PLAY, OVR };
  static constexpr int CAP = 192;
  Ph ph = OFF;
  LoopEv ev[CAP];
  int n = 0;
  uint32_t len = 0, pos = 0;

  void clear() { ph = OFF; n = 0; len = 0; pos = 0; }
  void closeOpen() {   // every note-on still open at the end of the loop gets a note-off at the very end
    for (int i = 0; i < n; i++) {
      if (!ev[i].on) continue;
      int bal = 0;
      for (int j = 0; j < n; j++) if (ev[j].midi == ev[i].midi) bal += ev[j].on ? 1 : -1;
      if (bal > 0 && n < CAP) { ev[n++] = {len - 1, ev[i].midi, false}; }
    }
  }
  // Button press: OFF -> REC (or PLAY if a loop exists) -> PLAY -> OVR -> PLAY ...
  void press(uint32_t lenSamples) {
    if (ph == OFF) { if (n > 0) { ph = PLAY; pos = 0; } else { ph = REC; len = lenSamples; pos = 0; } }
    else if (ph == REC) {
      if (pos < (uint32_t)FS / 4) { clear(); return; }   // too short: cancel
      len = pos; closeOpen(); ph = PLAY; pos = 0;
    }
    else if (ph == PLAY) ph = OVR;
    else ph = PLAY;
  }
  void record(int midi, bool on) {
    if ((ph == REC || ph == OVR) && n < CAP) ev[n++] = {pos, (int16_t)midi, on};
  }
  // Advances n samples, writes the events that fall inside the window to out (up to cap), returns their count.
  int advance(int ns, LoopEv* out, int cap) {
    if (ph == OFF || len == 0) return 0;
    int c = 0;
    uint32_t a = pos, b = pos + ns;
    bool wrap = b >= len;
    if (ph == PLAY || ph == OVR) {
      for (int i = 0; i < n; i++) {
        uint32_t p = ev[i].pos;
        bool in = wrap ? (p >= a || p < b - len) : (p >= a && p < b);
        if (in && c < cap) out[c++] = ev[i];
      }
    }
    if (wrap) {
      if (ph == REC) { closeOpen(); ph = PLAY; }
      else if (ph == OVR) closeOpen();
      pos = b - len;
    } else pos = b;
    return c;
  }
};

}  // namespace sy
