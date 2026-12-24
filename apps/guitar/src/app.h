// Guitar toolbox: menu, metronome, chord-change trainer, chord book, scale map. Keys, screens and saved settings.
// Generic over gx::Gfx, so the same code draws on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "metro.h"
#include "theory.h"

namespace gt {
using namespace gx;

struct Input {
  bool ok = false, space = false, tab = false, del = false, back = false, any = false;
  bool up = false, down = false, left = false, right = false;
  char ch = 0;      // a letter, digit or symbol that went down now (lowercase)
  char held = 0;    // one of , / ; . that is down now (auto-repeat)
};

// Stored in NVS namespace "guitar": key "cfg"; the trainer records go to key "rec" (Records, validated on load).
struct Saved {
  uint8_t ver, bpm_lo, bpm_hi, perBar;
  uint8_t chordRoot, chordQual, scaleRoot, scaleKind;
  uint8_t trainA, trainB, names, pad;
};
inline bool validSaved(const Saved& s) {
  int bpm = s.bpm_lo | (s.bpm_hi << 8);
  return s.ver == 1 && bpm >= BPM_MIN && bpm <= BPM_MAX && s.perBar >= BEATS_MIN && s.perBar <= BEATS_MAX && s.chordRoot < 12 &&
         s.chordQual < NQUAL && s.scaleRoot < 12 && s.scaleKind < NSCALES && s.trainA < NCHORDS && s.trainB < NCHORDS && s.names <= 1;
}

inline const char* tempoWord(int bpm) {
  return bpm < 60 ? "Largo" : bpm < 76 ? "Adagio" : bpm < 108 ? "Andante" : bpm < 120 ? "Moderato" : bpm < 156 ? "Allegro" : bpm < 176 ? "Vivace" : "Presto";
}

enum Sfx : uint8_t { SFX_NONE, SFX_COUNT, SFX_GO, SFX_DONE, SFX_RECORD, SFX_ERR };

struct App {
  enum Screen : uint8_t { MENU, METRO, TRAIN, CHORDS, SCALES };
  enum TPhase : uint8_t { T_A, T_B, T_READY };      // trainer set-up steps; Trainer::st takes over while it runs
  static constexpr int NMENU = 4;

  Metro* m;
  Screen scr = MENU;
  int menuSel = 0;
  // chord book
  int cRoot = 0, cQual = MAJ;
  // scale map
  int sRoot = 9, sKind = MINOR; bool names = false;
  // trainer
  TPhase tph = T_A; int chA = chordId(0, MAJ), chB = chordId(7, MAJ);
  Trainer tr; Records rec;
  // metronome extras
  TapTempo tap;
  bool dirty = false;                        // settings changed: save "cfg"
  bool recDirty = false;                     // records changed: save "rec"
  Sfx sfx = SFX_NONE;                        // sound the main loop should play once
  uint32_t now = 0;
  char toast[32] = {0}; uint32_t toastUntil = 0;
  char repCh = 0; uint32_t repNext = 0;      // auto-repeat of , / ; .
  uint32_t seenBeats = 0, flashUntil = 0;

  explicit App(Metro& mm) : m(&mm) {}

  void say(const char* s) { snprintf(toast, sizeof toast, "%s", s); toastUntil = now + 1500; }

  Saved pack() const {
    Saved s; memset(&s, 0, sizeof s);
    s.ver = 1; s.bpm_lo = (uint8_t)(m->bpm & 255); s.bpm_hi = (uint8_t)(m->bpm >> 8); s.perBar = (uint8_t)m->perBar;
    s.chordRoot = (uint8_t)cRoot; s.chordQual = (uint8_t)cQual; s.scaleRoot = (uint8_t)sRoot; s.scaleKind = (uint8_t)sKind;
    s.trainA = (uint8_t)chA; s.trainB = (uint8_t)chB; s.names = names;
    return s;
  }
  void restore(const Saved* s, const Records* r) {
    if (s && validSaved(*s)) {
      m->setBpm(s->bpm_lo | (s->bpm_hi << 8)); m->setPerBar(s->perBar);
      cRoot = s->chordRoot; cQual = s->chordQual; sRoot = s->scaleRoot; sKind = s->scaleKind;
      chA = s->trainA; chB = s->trainB; names = s->names;
      if (chA == chB) chB = (chA + NQUAL) % NCHORDS;
    }
    if (r && r->valid()) rec = *r;
    dirty = recDirty = false;
  }

  // ---- logic ----
  void bpmAdj(int d) { m->setBpm(m->bpm + d); dirty = true; }
  void go(Screen s) {
    if (scr == METRO && s != METRO) m->stop();
    scr = s; tph = T_A; tr = Trainer(); toast[0] = 0;
    if (s == TRAIN) { tph = T_A; }
  }
  static int wrap(int v, int n) { return ((v % n) + n) % n; }

  void update(const Input& raw, uint32_t t) {
    now = t;
    if (toast[0] && now > toastUntil) toast[0] = 0;
    Input in = raw;
    // auto-repeat: a held , / ; . repeats after 450 ms, then every 70 ms
    if (!in.held) repCh = 0;
    else if (in.up || in.down || in.left || in.right) { repCh = in.held; repNext = now + 450; }
    else if (repCh == in.held && now >= repNext) {
      repNext = now + 70;
      switch (in.held) { case ',': in.left = true; break; case '/': in.right = true; break; case ';': in.up = true; break; case '.': in.down = true; break; }
    }
    if (tr.st == Trainer::RUN && tr.tick(now)) finishTrain();
    if (scr == METRO) {
      if (m->beats != seenBeats) { seenBeats = m->beats; flashUntil = now + 70; }
    }
    switch (scr) {
      case MENU: updMenu(in); break;
      case METRO: updMetro(in); break;
      case TRAIN: updTrain(in); break;
      case CHORDS: updChords(in); break;
      case SCALES: updScales(in); break;
    }
  }

  void updMenu(const Input& in) {
    if (in.up) menuSel = wrap(menuSel - 1, NMENU);
    if (in.down) menuSel = wrap(menuSel + 1, NMENU);
    if (in.ok || in.space) go((Screen)(METRO + menuSel));
    if (in.ch >= '1' && in.ch <= '4') go((Screen)(METRO + (in.ch - '1')));
  }

  void updMetro(const Input& in) {
    if (in.back) { go(MENU); return; }
    if (in.space || in.ok) { if (m->running) m->stop(); else { m->start(); seenBeats = 0; } }
    if (in.left) bpmAdj(-1);
    if (in.right) bpmAdj(1);
    if (in.up) bpmAdj(5);
    if (in.down) bpmAdj(-5);
    if (in.ch == '[') { m->setPerBar(m->perBar - 1); dirty = true; }
    if (in.ch == ']') { m->setPerBar(m->perBar + 1); dirty = true; }
    if (in.ch == 't') {
      int b = tap.tap(now);
      if (b) { m->setBpm(b); dirty = true; snprintf(toast, sizeof toast, "Tap: %d BPM", m->bpm); toastUntil = now + 900; }
      else say("Tap again");
    }
  }

  // chord picker keys shared by the chord book and the trainer: , / root, ; . quality
  void pickChord(const Input& in, int& id) {
    int r = chordRoot(id), q = chordQual(id);
    if (in.left) r = wrap(r - 1, 12);
    if (in.right) r = wrap(r + 1, 12);
    if (in.up) q = wrap(q - 1, NQUAL);
    if (in.down) q = wrap(q + 1, NQUAL);
    id = chordId(r, q);
  }

  void updChords(const Input& in) {
    if (in.back) { go(MENU); return; }
    int id = chordId(cRoot, cQual);
    pickChord(in, id);
    if (id != chordId(cRoot, cQual)) { cRoot = chordRoot(id); cQual = chordQual(id); dirty = true; }
  }

  void updScales(const Input& in) {
    if (in.back) { go(MENU); return; }
    if (in.left) { sRoot = wrap(sRoot - 1, 12); dirty = true; }
    if (in.right) { sRoot = wrap(sRoot + 1, 12); dirty = true; }
    if (in.up) { sKind = wrap(sKind - 1, NSCALES); dirty = true; }
    if (in.down) { sKind = wrap(sKind + 1, NSCALES); dirty = true; }
    if (in.space || in.ok) { names = !names; dirty = true; }
  }

  void finishTrain() {
    tr.st = Trainer::DONE;
    tr.newRecord = rec.submit(chA, chB, tr.changes);
    if (tr.newRecord) recDirty = true;
    sfx = tr.newRecord ? SFX_RECORD : SFX_DONE;
  }

  void updTrain(const Input& in) {
    if (tr.st == Trainer::RUN) {
      if (in.back) { tr = Trainer(); tph = T_READY; say("Stopped"); return; }
      if (in.any || in.space || in.ok) { if (tr.press(now)) sfx = SFX_COUNT; }
      if (tr.tick(now)) finishTrain();
      return;
    }
    if (tr.st == Trainer::DONE) {
      if (in.back) { tr = Trainer(); tph = T_READY; return; }
      if (in.ok || in.space) { tr = Trainer(); tr.start(now); sfx = SFX_GO; }
      return;
    }
    // set-up
    if (in.back) { if (tph == T_A) go(MENU); else tph = (TPhase)(tph - 1); return; }
    if (tph == T_A) {
      pickChord(in, chA);
      if (in.ok) { if (chB == chA) chB = chordId((chordRoot(chA) + 7) % 12, chordQual(chA)); tph = T_B; dirty = true; }
    } else if (tph == T_B) {
      pickChord(in, chB);
      if (in.ok) { if (chB == chA) { say("Pick another chord"); sfx = SFX_ERR; } else { tph = T_READY; dirty = true; } }
    } else if (in.ok || in.space) { tr.start(now); sfx = SFX_GO; }
  }

  // ---- drawing ----
  static constexpr int SP = 14, FH = 13;      // string spacing and fret height of the chord diagram

  // chord diagram: top-left corner (x, y) of the string grid; 6 strings, 5 frets, markers above
  void drawShape(Gfx& g, int x, int y, const Shape& s, uint16_t dot, bool small = false) {
    int sp = small ? 9 : SP, fh = small ? 9 : FH, rr = small ? 3 : 5;
    int w = sp * 5, h = fh * 5;
    for (int i = 0; i < NSTR; i++) {
      int sx = x + i * sp;
      if (s.fret[i] < 0) { g.line(sx - 2, y - 9, sx + 2, y - 5, kRED); g.line(sx - 2, y - 5, sx + 2, y - 9, kRED); }
      else if (s.fret[i] == 0) g.drawCircle(sx, y - 7, 2, kGRN);
      g.vline(sx, y, h + 1, kDIM);
    }
    for (int f = 0; f <= 5; f++) g.hline(x, y + f * fh, w + 1, f == 0 && s.base == 1 ? kFG : kDIM);
    if (s.base == 1) g.hline(x, y - 1, w + 1, kFG);
    else { char b[8]; snprintf(b, sizeof b, "%d", s.base); g.text(x - 6 * (int)strlen(b) - 6, y + 3, 1, kYEL, kBG, b); }
    if (s.barre) {      // the barre bar: from the first to the last string on the lowest fret
      int r = shapeMinFret(s), first = -1, last = -1;
      for (int i = 0; i < NSTR; i++) if (s.fret[i] == r) { if (first < 0) first = i; last = i; }
      int row = r - s.base;
      if (first >= 0 && last > first) g.fillRect(x + first * sp - 2, y + row * fh + fh / 2 - 2, (last - first) * sp + 5, 5, dot);
    }
    for (int i = 0; i < NSTR; i++) if (s.fret[i] > 0) {
      int row = s.fret[i] - s.base;
      if (row < 0 || row > 4) continue;
      g.fillCircle(x + i * sp, y + row * fh + fh / 2, rr, dot);
    }
  }

  void hint(Gfx& g, const char* h) {
    g.fillRect(0, 123, W, 12, kBG);
    if (toast[0]) g.text(2, 125, 1, kYEL, kBG, toast); else g.text(2, 125, 1, kDIM, kBG, h);
  }
  void title(Gfx& g, const char* s) { g.text(4, 4, 1, kDIM, kBG, s); g.hline(0, 14, W, kDK); }

  void drawMenu(Gfx& g) {
    static const char* N[NMENU] = {"Metronome", "Chord changes", "Chord book", "Scale map"};
    static const char* D[NMENU] = {"BPM, tap tempo, accent", "60 s trainer, record", "36 chords, diagrams", "scales on 12 frets"};
    g.text(4, 4, 2, kOR, kBG, "Guitar");
    for (int i = 0; i < NMENU; i++) {
      int y = 28 + i * 23; bool sel = i == menuSel;
      if (sel) g.fillRect(2, y - 2, W - 4, 21, kDK);
      char b[4]; snprintf(b, sizeof b, "%d", i + 1);
      g.text(8, y + 5, 1, sel ? kOR : kDIM, sel ? kDK : kBG, b);
      g.text(24, y, 2, sel ? kFG : kDIM, sel ? kDK : kBG, N[i]);
    }
    g.fillRect(0, 123, W, 12, kBG);
    g.text(2, 125, 1, kYEL, kBG, D[menuSel]);
    g.rtext(W - 2, 125, 1, kDIM, kBG, "hold G0: exit");
  }

  void drawMetro(Gfx& g) {
    title(g, "Metronome");
    char b[24];
    snprintf(b, sizeof b, "%d/4", m->perBar);
    g.rtext(W - 4, 4, 1, kFG, kBG, b);
    snprintf(b, sizeof b, "%d", m->bpm);
    int sz = 5;
    g.ctext(W / 2, 24, sz, m->running ? kOR : kFG, kBG, b);
    g.ctext(W / 2, 66, 1, kDIM, kBG, "BPM");
    g.ctext(W / 2, 78, 1, kYEL, kBG, tempoWord(m->bpm));
    // beat row
    int n = m->perBar, gap = n > 6 ? 22 : 28, x0 = W / 2 - (n - 1) * gap / 2, y = 105;
    int cur = m->running ? m->beat : -1;
    for (int i = 0; i < n; i++) {
      int x = x0 + i * gap, r = i == 0 ? 9 : 7;
      uint16_t c = i == 0 ? kRED : kGRN;
      if (i == cur && now < flashUntil + 120) g.fillCircle(x, y, r, c);
      else if (i == cur) g.fillCircle(x, y, r - 3, c);
      else g.drawCircle(x, y, r, kDIM);
    }
    hint(g, m->running ? "Space stop ,/ 1 ;. 5 [ ] beats t tap" : "Space start ,/ 1 ;. 5 [ ] beats t tap");
  }

  void drawPickChord(Gfx& g, int id, const char* label, uint16_t col) {
    char b[8]; chordName(id, b, sizeof b);
    g.text(4, 22, 1, kDIM, kBG, label);
    g.text(4, 36, 5, col, kBG, b);
    g.text(4, 80, 1, kDIM, kBG, qualName(chordQual(id)));
    Shape s = chordShape(id);
    drawShape(g, 150, 38, s, col);
  }

  void drawTrain(Gfx& g) {
    title(g, "Chord changes");
    char b[40];
    if (tr.st == Trainer::RUN) {
      int id = tr.shown ? chB : chA, nx = tr.shown ? chA : chB;
      chordName(id, b, sizeof b);
      g.text(6, 22, 5, kFG, kBG, b);
      chordName(nx, b, sizeof b);
      g.text(6, 66, 1, kDIM, kBG, "next");
      g.text(40, 62, 2, kDIM, kBG, b);
      drawShape(g, 150, 34, chordShape(id), kOR);
      uint32_t left = tr.leftMs(now);
      snprintf(b, sizeof b, "%d", tr.changes);
      g.text(6, 86, 3, kGRN, kBG, b);
      g.text(6 + 18 * (int)strlen(b) + 4, 98, 1, kDIM, kBG, "changes");
      snprintf(b, sizeof b, "%u", (unsigned)((left + 999) / 1000));
      g.rtext(W - 4, 4, 1, left < 10000 ? kRED : kFG, kBG, b);
      g.fillRect(0, 116, W, 5, kDK);
      g.fillRect(0, 116, (int)((uint64_t)W * left / TRAIN_MS), 5, left < 10000 ? kRED : kBL);
      hint(g, "any key = a change   Esc stop");
    } else if (tr.st == Trainer::DONE) {
      g.ctext(W / 2, 22, 2, kYEL, kBG, "Time!");
      snprintf(b, sizeof b, "%d", tr.changes);
      g.ctext(W / 2, 42, 5, tr.newRecord ? kGRN : kFG, kBG, b);
      g.ctext(W / 2, 84, 1, kDIM, kBG, "changes in 60 s");
      char a[8], c[8]; chordName(chA, a, sizeof a); chordName(chB, c, sizeof c);
      snprintf(b, sizeof b, "%s - %s", a, c);
      g.ctext(W / 2, 98, 1, kFG, kBG, b);
      if (tr.newRecord) g.ctext(W / 2, 110, 1, kGRN, kBG, "NEW RECORD");
      else { snprintf(b, sizeof b, "Best: %d", rec.best(chA, chB)); g.ctext(W / 2, 110, 1, kYEL, kBG, b); }
      hint(g, "Enter again   Esc back");
    } else if (tph == T_A) { drawPickChord(g, chA, "Chord 1 of 2", kOR); hint(g, ",/ root  ;. type  Enter next"); }
    else if (tph == T_B) { drawPickChord(g, chB, "Chord 2 of 2", kCYN); hint(g, ",/ root  ;. type  Enter next  Esc back"); }
    else {
      char a[8], c[8]; chordName(chA, a, sizeof a); chordName(chB, c, sizeof c);
      g.ctext(133, 22, 2, kOR, kBG, a);
      g.ctext(198, 22, 2, kCYN, kBG, c);
      drawShape(g, 110, 54, chordShape(chA), kOR, true);
      drawShape(g, 175, 54, chordShape(chB), kCYN, true);
      int best = rec.best(chA, chB);
      g.text(6, 30, 1, kDIM, kBG, best ? "Best" : "No record");
      if (best) { snprintf(b, sizeof b, "%d", best); g.text(6, 44, 4, kYEL, kBG, b); }
      g.text(6, 90, 1, kDIM, kBG, "60 seconds");
      hint(g, "Enter start   Esc change chords");
    }
  }

  void drawChords(Gfx& g) {
    // root strip and type row
    for (int r = 0; r < 12; r++) {
      int x = r * 20; bool sel = r == cRoot;
      if (sel) g.fillRect(x, 0, 20, 13, kOR);
      g.ctext(x + 10, 3, 1, sel ? kBG : kDIM, sel ? kOR : kBG, noteName(r));
    }
    for (int q = 0; q < NQUAL; q++) {
      bool sel = q == cQual; int x = 6 + q * 52;
      g.text(x, 18, 1, sel ? kYEL : kDIM, kBG, qualName(q));
      if (sel) g.hline(x, 28, 6 * (int)strlen(qualName(q)), kYEL);
    }
    int id = chordId(cRoot, cQual); char b[8]; chordName(id, b, sizeof b);
    Shape s = chordShape(id);
    g.text(6, 44, 5, kFG, kBG, b);
    char t[24]; shapeText(s, t, sizeof t);
    g.text(6, 92, 2, kOR, kBG, t);
    if (s.barre) { snprintf(b, sizeof b, "barre %d", shapeMinFret(s)); g.text(6, 112, 1, kDIM, kBG, b); }
    else g.text(6, 112, 1, kDIM, kBG, "open");
    drawShape(g, 140, 46, s, kOR);
    hint(g, ",/ root   ;. type   Esc back");
  }

  void drawScales(Gfx& g) {
    char b[48];
    snprintf(b, sizeof b, "%s %s", noteName(sRoot), scaleName(sKind));
    g.text(4, 3, 2, kFG, kBG, b);
    // notes of the scale, left to right from the tonic
    b[0] = 0; uint16_t mk = scaleMask(sKind);
    int x = W - 4;
    for (int d = 11; d >= 0; d--) if ((mk >> d) & 1) {
      const char* nn = noteName(sRoot + d); int w = 6 * (int)strlen(nn) + 4;
      x -= w; g.text(x, 6, 1, d == 0 ? kOR : kDIM, kBG, nn);
    }
    const int X0 = 30, FW = 16, Y0 = 32, RH = 14;
    static const char* SN[NSTR] = {"E", "A", "D", "G", "B", "e"};
    for (int row = 0; row < NSTR; row++) {
      int str = NSTR - 1 - row, y = Y0 + row * RH;
      g.text(2, y - 3, 1, kDIM, kBG, SN[str]);
      g.hline(X0 - 2, y, FW * NFRET + 2, kDIM);
    }
    g.fillRect(X0 - 2, Y0, 2, RH * 5 + 1, kFG);
    for (int f = 1; f <= NFRET; f++) g.vline(X0 + f * FW - 1, Y0, RH * 5 + 1, kDK);
    static const int inlay[] = {3, 5, 7, 9, 12};
    for (int f : inlay) {
      snprintf(b, sizeof b, "%d", f);
      g.ctext(X0 + (f - 1) * FW + FW / 2, Y0 + RH * 5 + 6, 1, kDIM, kBG, b);
    }
    for (int row = 0; row < NSTR; row++) {
      int str = NSTR - 1 - row, y = Y0 + row * RH;
      for (int f = 0; f <= NFRET; f++) {
        int mkv = fretMark(sRoot, sKind, str, f);
        if (!mkv) continue;
        int cx = f == 0 ? X0 - 11 : X0 + (f - 1) * FW + FW / 2;
        uint16_t c = mkv == 2 ? kOR : kBL;
        if (names) {
          const char* nn = noteName(pcAt(str, f)); int w = 6 * (int)strlen(nn) + 3;
          g.fillRect(cx - w / 2, y - 5, w, 11, c);
          g.text(cx - w / 2 + 2, y - 3, 1, kBG, c, nn);
        } else g.fillCircle(cx, y, mkv == 2 ? 5 : 4, c);
      }
    }
    hint(g, ",/ note ;. scale Space names Esc back");
  }

  void draw(Gfx& g) {
    g.clear(kBG);
    switch (scr) {
      case MENU: drawMenu(g); break;
      case METRO: drawMetro(g); break;
      case TRAIN: drawTrain(g); break;
      case CHORDS: drawChords(g); break;
      case SCALES: drawScales(g); break;
    }
  }
};

}  // namespace gt
