// The instrument: keys, chords, arpeggiator, drum machine, loop recorder, game and tilt on top of the sound core.
// Hardware-free: main.cpp feeds it key events and tilt, and pulls audio with render().
#pragma once
#include "dsp.h"
#include "seq.h"
#include "game.h"

namespace sy {

constexpr int ID_ARP = 500, ID_GAME = 600, ID_LOOP = 1000;

struct Engine {
  Synth syn;
  Clock clk;
  Looper lp;
  Game gm;
  Arp arp;

  uint8_t pat[NTRACKS];
  bool drumsOn = false, edit = false, tiltOn = true, gameOn = false;
  int drumBase = 0, drumStep = -1, editTrack = 0;
  int chord = 0, arpMode = ARP_OFF, oct = 0, trans = 0;
  float tiltX = 0, tiltY = 0;                 // -1..1, from the neutral pose
  bool held[26];                              // letters currently held (for the screen)
  int gameLit = -1;                           // pool index the board is sounding
  int gameFlash = 0;                          // render-chunks left of a "wrong" flash
  uint32_t dirty = 0;                         // bumped when a setting that is saved changes
  int voicesPeak = 0;

  // per-letter notes that were started (so the release can stop exactly those)
  int8_t nl[26];
  int16_t lm[26][4];
  int heldOrder[26], nHeld = 0;
  int arpMidi = -1;
  int lastGameSound = -2;
  uint32_t chunkCount = 0;

  Engine() {
    defaultPattern(pat);
    memset(held, 0, sizeof held); memset(nl, 0, sizeof nl);
    clk.restart();
    lp.clear();
  }

  // ---- notes
  void voiceOn(int id, int midi) {
    syn.noteOn(id, (float)midi);
    lp.record(midi, true);
    int g = syn.gateCount(); if (g > voicesPeak) voicesPeak = g;
  }
  void voiceOff(int id, int midi) { syn.noteOff(id); lp.record(midi, false); }

  static int letterIdx(char c) { return c >= 'a' && c <= 'z' ? c - 'a' : -1; }

  void keyDown(char c, bool sharp) {
    int row, idx, li = letterIdx(c);
    if (li < 0 || !noteKey(c, row, idx) || held[li]) return;
    held[li] = true;
    if (gameOn) {   // plain notes, compared to the phrase by pitch
      int midi = keyMidi(row, idx);
      nl[li] = 1; lm[li][0] = midi;
      syn.noteOn(c, (float)midi);
      int pool = -1;
      for (int p = 0; p < 9; p++) if (keyMidi(1, p) == midi) { pool = p; break; }
      int r = gm.press(pool);
      if (r == 0) gameFlash = 90;
      return;
    }
    int m[4]; int n = chordNotes(chord, row, idx, oct, trans, sharp, m);
    nl[li] = (int8_t)n;
    for (int k = 0; k < n; k++) lm[li][k] = (int16_t)m[k];
    heldOrder[nHeld++] = li;
    if (arpMode == ARP_OFF) for (int k = 0; k < n; k++) voiceOn(c, m[k]);
  }
  void keyUp(char c) {
    int li = letterIdx(c);
    if (li < 0 || !held[li]) return;
    held[li] = false;
    if (gameOn) { syn.noteOff(c); return; }
    if (arpMode == ARP_OFF) for (int k = 0; k < nl[li]; k++) voiceOff(c, lm[li][k]);
    for (int i = 0; i < nHeld; i++) if (heldOrder[i] == li) { for (int j = i; j + 1 < nHeld; j++) heldOrder[j] = heldOrder[j + 1]; nHeld--; break; }
    if (arpMode != ARP_OFF && nHeld == 0) { if (arpMidi >= 0) voiceOff(ID_ARP, arpMidi); arpMidi = -1; arp.reset(); }
    nl[li] = 0;
  }
  void releaseAll() {
    for (int i = 0; i < 26; i++) if (held[i]) keyUp((char)('a' + i));
    syn.allOff(); nHeld = 0; arp.reset();
  }

  // ---- controls
  void setWave(int w) { syn.wave = w & 3; dirty++; }
  void cycleChord() { chord = (chord + 1) % 3; dirty++; }
  void cycleArp() { syn.allOff(); arpMidi = -1; arpMode = (arpMode + 1) % 4; arp.reset(); }
  void toggleDrums() {
    drumsOn = !drumsOn; drumStep = -1;
    if (drumsOn) drumBase = clk.tick + 1;   // the bar starts at the next tick
  }
  void setBpm(float b) { if (lp.ph != Looper::OFF || lp.n > 0) return; clk.setBpm(b); dirty++; }
  void addBpm(float d) { setBpm(clk.bpm + d); }
  void addVol(float d) { syn.volume += d; if (syn.volume < 0.05f) syn.volume = 0.05f; if (syn.volume > 1) syn.volume = 1; dirty++; }
  void addOct(int d) { oct += d; if (oct < -2) oct = -2; if (oct > 2) oct = 2; }
  void addTrans(int d) { trans += d; if (trans < -11) trans = -11; if (trans > 11) trans = 11; }
  void toggleStep(int s) { if (s >= 0 && s < NSTEPS) { pat[editTrack] ^= (uint8_t)(1u << s); dirty++; } }
  void nextTrack() { editTrack = (editTrack + 1) % NTRACKS; }
  void clearTrack() { pat[editTrack] = 0; dirty++; }
  void clearLoop() {
    for (int i = 0; i < 128; i++) syn.noteOff(ID_LOOP + i);
    lp.clear();
  }
  uint32_t loopLen() const { return (uint32_t)(32.0 * clk.spt()); }   // two bars
  void loopPress() {
    if (lp.ph == Looper::OFF && lp.n == 0) {   // new recording: restart the clock so drums stay aligned with the loop
      clk.restart(); drumBase = 0; drumStep = -1;
    }
    lp.press(loopLen());
    if (lp.ph == Looper::OFF) clearLoop();
  }
  void startGame(uint32_t seed) {
    releaseAll(); clearLoop();
    gameOn = true; gm.start(seed); lastGameSound = -2; gameLit = -1;
  }
  void stopGame() { gameOn = false; gm.stop(); syn.noteOff(ID_GAME); gameLit = -1; gameFlash = 0; }

  // ---- tilt (from the neutral pose): roll adds vibrato, pitch closes the filter
  void setTilt(float x, float y) { tiltX = x; tiltY = y; }
  void applyTilt() {
    float vib = 0, cut = 0;
    if (tiltOn) {
      float ax = fabsf(tiltX);
      if (ax > 0.1f) vib = (ax - 0.1f) / 0.5f * 60.0f;
      if (vib > 60) vib = 60;
      if (tiltY > 0.1f) {
        float f = (tiltY - 0.1f) / 0.7f; if (f > 1) f = 1;
        cut = 9000.0f * powf(0.04f, f);   // 9 kHz down to 360 Hz
      }
    }
    syn.vibCents = vib; syn.cutoff = cut;
  }

  // ---- clock events
  void onTick(int t) {
    if (drumsOn && t >= drumBase && ((t - drumBase) & 1) == 0) {
      int s = ((t - drumBase) / 2) % NSTEPS;
      drumStep = s;
      for (int d = 0; d < NTRACKS; d++) if ((pat[d] >> s) & 1) syn.drums.hit(d);
    }
    if (arpMode != ARP_OFF && nHeld > 0) {
      int pool[26 * 4], np = 0;
      for (int i = 0; i < nHeld; i++) for (int k = 0; k < nl[heldOrder[i]]; k++) pool[np++] = lm[heldOrder[i]][k];
      for (int i = 1; i < np; i++) { int x = pool[i], j = i - 1; while (j >= 0 && pool[j] > x) { pool[j + 1] = pool[j]; j--; } pool[j + 1] = x; }
      int k = arp.next(arpMode, np);
      if (k >= 0) { if (arpMidi >= 0) voiceOff(ID_ARP, arpMidi); arpMidi = pool[k]; voiceOn(ID_ARP, arpMidi); }
    }
  }

  // Renders n <= CHUNK samples of audio.
  void render(int16_t* out, int n) {
    chunkCount++;
    int f = clk.advance(n);
    // when nothing needs the clock, the ticks are simply ignored by onTick
    for (int i = 0; i < f; i++) onTick(clk.tick - (f - 1 - i));
    LoopEv evs[16];
    int ne = lp.advance(n, evs, 16);
    for (int i = 0; i < ne; i++) {
      if (evs[i].on) syn.noteOn(ID_LOOP + evs[i].midi, (float)evs[i].midi);
      else syn.noteOff(ID_LOOP + evs[i].midi);
    }
    if (gameOn) {
      int d = gm.step((float)n / FS);
      if (d != lastGameSound) {
        syn.noteOff(ID_GAME);
        if (d >= 0) syn.noteOn(ID_GAME, (float)keyMidi(1, d));
        lastGameSound = d;
      }
      gameLit = d;
      if (gameFlash > 0) gameFlash--;
    }
    applyTilt();
    syn.render(out, n);
  }
};

}  // namespace sy
