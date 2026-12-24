// Drawing. Generic over the canvas type: the same code runs on the device (M5Canvas)
// and in the host screenshot tool (a command recorder in tools/screens/sim.cpp).
#pragma once
#include <stdio.h>
#include <string.h>
#include "engine.h"

namespace sy {

inline uint16_t cBG, cFG, cOR, cDIM, cRD;
template <class F> inline void setPalette(F rgb) {
  cBG = rgb(0, 0, 0); cFG = rgb(238, 234, 226); cOR = rgb(255, 140, 0); cDIM = rgb(110, 110, 106); cRD = rgb(220, 70, 60);
}

struct View {
  uint32_t t = 0;   // ms, switches the second hint line
};

template <class G> inline void txt(G& g, const char* s, int x, int y, uint16_t fg, uint16_t bg = 0, int size = 1) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(s);
}

template <class G> inline void drawKeys(G& g, const Engine& e) {
  static const char* const R[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
  static const int rowOf[3] = {2, 1, 0};   // screen row -> octave row
  for (int sr = 0; sr < 3; sr++) {
    int y = 17 + sr * 16, x0 = 6 + sr * 8;
    for (int i = 0; R[sr][i]; i++) {
      char c = R[sr][i];
      int x = x0 + i * 22;
      bool on = e.held[c - 'a'];
      if (e.gameOn && rowOf[sr] == 1 && e.gameLit == i) on = true;
      char s[2] = {c, 0};
      if (on) { g.fillRect(x, y, 21, 14, cOR); txt(g, s, x + 8, y + 3, cBG, cOR); }
      else { g.drawRect(x, y, 21, 14, cDIM); txt(g, s, x + 8, y + 3, cFG, cBG); }
    }
  }
}

template <class G> inline void bar(G& g, const char* l, const char* r) {
  g.fillRect(0, 0, 240, 13, cFG);
  txt(g, l, 4, 3, cBG, cFG);
  g.setTextSize(1); g.setTextColor(cBG, cFG); g.setCursor(236 - 6 * (int)strlen(r), 3); g.print(r);
}

template <class G> inline void drawHints(G& g, const Engine& e, const View& v, bool game) {
  if (game) {
    txt(g, "A-L: REPEAT THE MELODY  9: EXIT GAME", 0, 118, cDIM, cBG);
    txt(g, ";. VOL   BEST LEVEL IS SAVED", 0, 126, cDIM, cBG);
    return;
  }
  txt(g, "1-4 WAVE 5 CHD 6 ARP 7 DRM 8 LOOP 9 GAME", 0, 118, cDIM, cBG);
  if (((v.t / 3000) & 1) == 0) txt(g, "-= BPM ;. VOL [] OCT ,/ KEY TAB EDIT   ", 0, 126, cDIM, cBG);
  else txt(g, "SHIFT SHARP  DEL CLEAR  0 TILT  BTN ZERO", 0, 126, cDIM, cBG);
  (void)e;
}

template <class G> inline void drawMain(G& g, const Engine& e, const View& v) {
  char b[64];
  g.fillSprite(cBG);
  snprintf(b, sizeof b, "SYNTH  %s  OCT%+d KEY%+d", waveName(e.syn.wave), e.oct, e.trans);
  char r[16]; snprintf(r, sizeof r, "BPM %3.0f%s", e.clk.bpm, (e.lp.ph != Looper::OFF || e.lp.n > 0) ? "*" : " ");
  bar(g, b, r);
  drawKeys(g, e);

  // status row
  auto item = [&](int x, const char* k, const char* val, bool act) {
    txt(g, k, x, 67, cDIM, cBG); txt(g, val, x + 6 * (int)strlen(k), 67, act ? cOR : cDIM, cBG);
  };
  item(4, "CHD:", chordName(e.chord), e.chord != 0);
  item(64, "ARP:", arpName(e.arpMode), e.arpMode != 0);
  const char* lp = e.lp.ph == Looper::REC ? "REC" : e.lp.ph == Looper::PLAY ? "PLAY" : e.lp.ph == Looper::OVR ? "OVR" : e.lp.n ? "STOP" : "OFF";
  item(120, "LOOP:", lp, e.lp.ph != Looper::OFF);
  item(188, "TILT:", e.tiltOn ? "ON" : "OFF", e.tiltOn);

  // drum machine
  static const char tn[3] = {'K', 'S', 'H'};
  for (int t = 0; t < NTRACKS; t++) {
    int y = 78 + t * 10;
    bool sel = e.edit && e.editTrack == t;
    char s[2] = {tn[t], 0};
    if (sel) { g.fillRect(2, y - 1, 10, 10, cOR); txt(g, s, 5, y, cBG, cOR); }
    else txt(g, s, 5, y, cFG, cBG);
    for (int st = 0; st < NSTEPS; st++) {
      int x = 16 + st * 19;
      bool on = (e.pat[t] >> st) & 1, cur = e.drumsOn && e.drumStep == st;
      if (on) g.fillRect(x, y, 16, 8, cur ? cOR : cFG);
      else g.drawRect(x, y, 16, 8, cur ? cOR : cDIM);
    }
  }
  if (e.edit) txt(g, "EDIT: 1-8 STEP ENT=TRK DEL ", 4, 108, cOR, cBG);
  else {
    snprintf(b, sizeof b, "DRUMS %s  (7 / SPACE)     ", e.drumsOn ? "RUN" : "OFF");
    txt(g, b, 4, 108, e.drumsOn ? cOR : cDIM, cBG);
  }
  // right-hand panel: vibrato, filter, volume
  txt(g, "VIB", 172, 82, cDIM, cBG);
  snprintf(b, sizeof b, "%2dC", (int)(e.syn.vibCents + 0.5f)); txt(g, b, 196, 82, e.syn.vibCents > 0.5f ? cOR : cDIM, cBG);
  txt(g, "LPF", 172, 92, cDIM, cBG);
  if (e.syn.cutoff > 20) { snprintf(b, sizeof b, "%.1fK", e.syn.cutoff / 1000.0f); txt(g, b, 196, 92, cOR, cBG); }
  else txt(g, "OPEN", 196, 92, cDIM, cBG);
  txt(g, "VOL", 172, 102, cDIM, cBG);
  g.drawRect(196, 101, 40, 9, cDIM);
  g.fillRect(198, 103, (int)(36 * e.syn.volume), 5, cFG);
  drawHints(g, e, v, false);
}

template <class G> inline void drawGame(G& g, const Engine& e, const View& v) {
  char b[64];
  g.fillSprite(cBG);
  snprintf(b, sizeof b, "GAME  REPEAT THE MELODY");
  snprintf(b + 30, 16, "BEST %d", e.gm.best);
  bar(g, b, b + 30);
  drawKeys(g, e);
  const Game& m = e.gm;
  const char* head = "";
  uint16_t col = cFG;
  switch (m.ph) {
    case Game::SHOW: head = "WATCH"; col = cFG; break;
    case Game::TURN: head = "YOUR TURN"; col = cOR; break;
    case Game::WIN: head = "LEVEL UP!"; col = cOR; break;
    case Game::FAIL: head = "WRONG!"; col = cRD; break;
    default: head = ""; break;
  }
  g.setTextSize(2); g.setTextColor(col, cBG);
  g.setCursor(120 - 6 * 2 * (int)strlen(head) / 2, 70); g.print(head);
  int shown = m.ph == Game::TURN ? m.pos : m.ph == Game::WIN ? m.len : 0;
  snprintf(b, sizeof b, "LEVEL %d   NOTES %d/%d   POOL %d", m.ph == Game::FAIL ? m.lastLevel : m.level, shown, m.len, Game::poolFor(m.level));
  txt(g, b, 120 - 3 * (int)strlen(b), 92, cFG, cBG);
  int n = m.len, w = 6, gap = 1, tot = n * (w + gap), x0 = 120 - tot / 2;
  for (int i = 0; i < n; i++) {
    bool done = i < shown;
    if (done) g.fillRect(x0 + i * (w + gap), 104, w, 6, cOR); else g.drawRect(x0 + i * (w + gap), 104, w, 6, cDIM);
  }
  drawHints(g, e, v, true);
}

template <class G> inline void drawScreen(G& g, const Engine& e, const View& v) {
  if (e.gameOn) drawGame(g, e, v); else drawMain(g, e, v);
}

}  // namespace sy
