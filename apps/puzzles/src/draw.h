// Drawing for every screen. Header-only and generic over the canvas type, so the same code runs
// on the device (M5Canvas) and in the host screenshot tool (a command recorder).
// Any canvas with fillSprite/fillRect/drawRect/drawLine/fillCircle/drawCircle/text calls works.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "common.h"
#include "lights.h"
#include "slide.h"
#include "hanoi.h"
#include "sokoban.h"
#include "codebreaker.h"
#include "echo.h"
#include "maze.h"
#include "safe.h"
#include "nonogram.h"
#include "pipes.h"
#include "mines.h"
#include "finale.h"
#include "progress.h"

namespace pz {

inline uint16_t cBG, cFG, cOR, cDIM, cC1, cC2, cC3;  // palette (set by setPalette)

template <class F>
inline void setPalette(F rgb) {  // rgb(r,g,b) -> 565
  cBG = rgb(0, 0, 0); cFG = rgb(238, 234, 226); cOR = rgb(255, 140, 0); cDIM = rgb(110, 110, 106);
  cC1 = rgb(0, 190, 170); cC2 = rgb(220, 60, 140); cC3 = rgb(90, 140, 255);
}

// Per-frame view state that is not part of the game rules.
struct View {
  int cx = 0, cy = 0;     // cursor
  int sel = 0;            // menu selection
  int held = -1;          // hanoi: lifted peg
  uint32_t elapsed = 0;   // ms since the level began
  char buf[20] = {0};     // typed text (codebreaker digits, finale answer)
  int blen = 0;
  int lit = -1;           // echo: lit button
  int echoPhase = 0;     // 0 watch, 1 repeat, 2 mistake
  int round = 1;
  bool won = false, lost = false, newBest = false;
  int finalePhase = 0;    // 0 word, 1 numbers
  bool morseOn = false;   // finale: tone currently sounding
  bool chart = false;
  uint32_t t = 0;         // animation clock ms
  float tiltX = 0, tiltY = 0;
  bool sound = true;
};

static const char* const LEVEL_NAME[LEVELS] = {"LIGHTS", "SLIDE", "HANOI", "SOKOBAN", "CODE", "ECHO",
                                               "MAZE", "SAFE", "NONO", "PIPES", "MINES", "FINALE"};
static const char* const LEVEL_TITLE[LEVELS] = {
  "1 LIGHTS", "2 SLIDE 15", "3 HANOI", "4 SOKOBAN", "5 CODE BREAKER", "6 ECHO",
  "7 TILT MAZE", "8 SAFE", "9 NONOGRAM", "10 PIPES", "11 MINES", "12 FINALE"};

inline void fmtTime(char* b, size_t n, uint32_t ms) {
  uint32_t s = ms / 1000;
  snprintf(b, n, "%02u:%02u", (unsigned)(s / 60 % 100), (unsigned)(s % 60));
}

template <class G> inline void txt(G& g, const char* s, int x, int y, uint16_t fg, uint16_t bg, int size = 1) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(s);
}
template <class G> inline void ctr(G& g, const char* s, int y, uint16_t fg, int size = 1, int cx = 120) {
  g.setTextSize(size); g.setTextColor(fg, cBG);
  g.setCursor(cx - g.textWidth(s) / 2, y); g.print(s);
}
template <class G> inline void plate(G& g, const char* s, int y, int size, int cx = 120) {
  g.setTextSize(size);
  int w = g.textWidth(s) + 12, h = 8 * size + 8;
  g.fillRect(cx - w / 2, y, w, h, cFG);
  g.setTextColor(cBG, cFG);
  g.setCursor(cx - g.textWidth(s) / 2, y + 4); g.print(s);
}
template <class G> inline void hud(G& g, const char* left, const char* right) {
  g.fillRect(0, 0, 240, 14, cFG);
  txt(g, left, 4, 3, cBG, cFG);
  g.setTextSize(1);
  g.setCursor(236 - g.textWidth(right), 3); g.setTextColor(cBG, cFG); g.print(right);
}
template <class G> inline void hint(G& g, const char* s) {
  g.fillRect(0, 122, 240, 13, cFG);
  txt(g, s, 4, 125, cBG, cFG);
}
template <class G> inline void frame(G& g, int x, int y, int w, int h, uint16_t c, int th = 1) {
  for (int i = 0; i < th; i++) g.drawRect(x + i, y + i, w - 2 * i, h - 2 * i, c);
}
template <class G> inline void levelHud(G& g, int level, const View& v, const char* extra = "") {
  char r[40], tm[8]; fmtTime(tm, sizeof tm, v.elapsed);
  snprintf(r, sizeof r, "%s%s%s", extra, extra[0] ? " " : "", tm);
  hud(g, LEVEL_TITLE[level], r);
}
template <class G> inline void winPlate(G& g, const View& v, const char* line2 = "") {
  plate(g, v.newBest ? "SOLVED  NEW BEST" : "SOLVED", 48, 2);
  char tm[8], s[40]; fmtTime(tm, sizeof tm, v.elapsed);
  snprintf(s, sizeof s, "%s  %s", tm, line2); ctr(g, s, 82, cOR);
  ctr(g, "OK: menu", 96, cFG);
}

// ---------------------------------------------------------------- menu
template <class G> void drawMenu(G& g, const Progress& p, const View& v) {
  g.fillSprite(cBG);
  char r[24]; snprintf(r, sizeof r, "%d/12%s", p.completed(), p.cheat ? " ALL" : "");
  hud(g, "PUZZLES", r);
  for (int i = 0; i < LEVELS; i++) {
    int x = 4 + (i % 4) * 58, y = 18 + (i / 4) * 34, w = 54, h = 30;
    bool open = p.unlocked(i), done = p.isDone(i);
    if (done) g.fillRect(x, y, w, h, cFG); else frame(g, x, y, w, h, open ? cFG : cDIM);
    uint16_t fg = done ? cBG : (open ? cFG : cDIM), bg = done ? cFG : cBG;
    char num[4]; snprintf(num, sizeof num, "%d", i + 1);
    txt(g, num, x + 4, y + 3, i == 11 && !open ? cDIM : (done ? cBG : cOR), bg, 2);
    if (!done) txt(g, (i == 11 && !open) ? "?????" : LEVEL_NAME[i], x + 4, y + 20, fg, bg);
    if (done) {  // check mark and best time
      g.drawLine(x + w - 14, y + 8, x + w - 10, y + 12, cBG); g.drawLine(x + w - 10, y + 12, x + w - 4, y + 4, cBG);
      char tm[8]; fmtTime(tm, sizeof tm, p.best[i]);
      txt(g, tm, x + 4, y + 20, cBG, cFG);
    } else if (!open) {  // padlock
      g.fillRect(x + w - 14, y + 9, 9, 7, cDIM); frame(g, x + w - 13, y + 4, 7, 7, cDIM);
    }
    if (i == v.sel) frame(g, x - 2, y - 2, w + 4, h + 4, cOR, 2);
  }
  hint(g, "arrows move  OK open  m snd");
}

// ---------------------------------------------------------------- 1 lights
template <class G> void drawLights(G& g, const Lights& l, const View& v) {
  g.fillSprite(cBG);
  char ex[12]; snprintf(ex, sizeof ex, "mv %d", l.moves);
  levelHud(g, 0, v, ex);
  const int S = 20, ox = 70, oy = 17;
  for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) {
    bool on = l.on[y * 5 + x];
    if (on) g.fillRect(ox + x * S + 1, oy + y * S + 1, S - 2, S - 2, cOR);
    else frame(g, ox + x * S + 1, oy + y * S + 1, S - 2, S - 2, cDIM);
  }
  if (!v.won) frame(g, ox + v.cx * S - 1, oy + v.cy * S - 1, S + 2, S + 2, cFG, 2);
  txt(g, "turn ALL", 8, 40, cFG, cBG); txt(g, "lights off", 8, 50, cFG, cBG);
  txt(g, "OK flips a", 170, 40, cDIM, cBG); txt(g, "cross of 5", 170, 50, cDIM, cBG);
  hint(g, "arrows move  OK press  r new");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 2 slide
template <class G> void drawSlide(G& g, const Slide& s, const View& v) {
  g.fillSprite(cBG);
  char ex[12]; snprintf(ex, sizeof ex, "mv %d", s.moves);
  levelHud(g, 1, v, ex);
  const int S = 26, ox = 68, oy = 16;
  for (int i = 0; i < 16; i++) {
    int x = ox + (i % 4) * S, y = oy + (i / 4) * S;
    if (!s.t[i]) continue;
    bool home = s.t[i] == i + 1;
    g.fillRect(x + 1, y + 1, S - 2, S - 2, home ? cFG : cDIM);
    char n[4]; snprintf(n, sizeof n, "%d", s.t[i]);
    g.setTextSize(2);
    int w = g.textWidth(n);
    g.setTextColor(cBG, home ? cFG : cDIM); g.setCursor(x + (S - w) / 2, y + 5); g.print(n);
  }
  txt(g, "order 1..15", 8, 40, cFG, cBG); txt(g, "light = home", 8, 50, cDIM, cBG);
  txt(g, "arrow slides", 170, 40, cDIM, cBG); txt(g, "a tile", 170, 50, cDIM, cBG);
  hint(g, "arrows slide tile  r new");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 3 hanoi
template <class G> void drawHanoi(G& g, const Hanoi& h, const View& v) {
  g.fillSprite(cBG);
  char ex[16]; snprintf(ex, sizeof ex, "mv %d/%d", h.moves, h.minMoves());
  levelHud(g, 2, v, ex);
  static const int px[3] = {40, 120, 200};
  g.fillRect(8, 113, 224, 2, cFG);
  for (int p = 0; p < 3; p++) {
    g.fillRect(px[p] - 2, 58, 4, 55, cDIM);
    if (p == v.cx && !v.won) frame(g, px[p] - 37, 16, 74, 100, v.held >= 0 ? cOR : cFG);
    int n = h.cnt[p];
    for (int i = 0; i < n; i++) {
      int sz = h.peg[p][i], w = 14 + sz * 12;
      bool lifted = (p == v.held) && i == n - 1;
      int y = lifted ? 22 : 113 - (i + 1) * 12;
      g.fillRect(px[p] - w / 2, y, w, 11, lifted ? cOR : cFG);
      g.drawFastHLine(px[p] - w / 2, y + 10, w, cBG);
      char d[3]; snprintf(d, sizeof d, "%d", sz);
      txt(g, d, px[p] - 2, y + 2, cBG, lifted ? cOR : cFG);
    }
  }
  hint(g, "<,> peg  OK lift/drop  1-3");
  if (v.won) winPlate(g, v, h.moves == h.minMoves() ? "PERFECT" : "");
}

// ---------------------------------------------------------------- 4 sokoban
template <class G> void drawSoko(G& g, const Sokoban& s, const View& v) {
  g.fillSprite(cBG);
  char ex[16]; snprintf(ex, sizeof ex, "mv %d", s.moves);
  levelHud(g, 3, v, ex);
  const int C = 16, ox = (240 - s.w * C) / 2, oy = 16 + (104 - s.h * C) / 2;
  for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) {
    int i = y * Sokoban::MAXW + x, px = ox + x * C, py = oy + y * C;
    if (s.wall[i]) { g.fillRect(px, py, C, C, cDIM); g.drawRect(px, py, C, C, cBG); continue; }
    if (s.goal[i]) frame(g, px + 5, py + 5, 6, 6, cOR);
    if (s.box[i]) {
      uint16_t c = s.goal[i] ? cOR : cFG;
      g.fillRect(px + 1, py + 1, C - 2, C - 2, c);
      g.drawLine(px + 3, py + 3, px + C - 4, py + C - 4, cBG); g.drawLine(px + C - 4, py + 3, px + 3, py + C - 4, cBG);
    }
  }
  g.fillCircle(ox + s.px * C + C / 2, oy + s.py * C + C / 2, 5, cC1);
  hint(g, "arrows move  u undo  r reset");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 5 code breaker
template <class G> void drawCode(G& g, const CodeBreaker& m, const View& v) {
  g.fillSprite(cBG);
  char ex[12]; snprintf(ex, sizeof ex, "%d/%d", m.tries, CodeBreaker::MAXTRY);
  levelHud(g, 4, v, ex);
  for (int i = 0; i < CodeBreaker::MAXTRY; i++) {
    int y = 17 + i * 13;
    if (i < m.tries) {
      for (int j = 0; j < 4; j++) {
        frame(g, 8 + j * 17, y, 15, 11, cFG);
        char d[2] = {(char)('0' + m.guess[i][j]), 0}; txt(g, d, 13 + j * 17, y + 2, cFG, cBG);
      }
      for (int j = 0; j < 4; j++) {
        int px = 84 + j * 10;
        if (j < m.black[i]) g.fillRect(px, y + 2, 7, 7, cOR);
        else if (j < m.black[i] + m.white[i]) frame(g, px, y + 2, 7, 7, cFG);
        else g.fillRect(px + 3, y + 5, 2, 2, cDIM);
      }
    } else if (i == m.tries && !m.won) {
      for (int j = 0; j < 4; j++) {
        frame(g, 8 + j * 17, y, 15, 11, j == v.blen ? cOR : cDIM);
        if (j < v.blen) { char d[2] = {v.buf[j], 0}; txt(g, d, 13 + j * 17, y + 2, cFG, cBG); }
      }
    } else for (int j = 0; j < 4; j++) frame(g, 8 + j * 17, y, 15, 11, 0x2104);
  }
  txt(g, "BREAK THE CODE", 134, 20, cFG, cBG);
  txt(g, "4 digits, 1-6", 134, 32, cDIM, cBG);
  g.fillRect(134, 48, 7, 7, cOR); txt(g, "right spot", 146, 48, cFG, cBG);
  frame(g, 134, 60, 7, 7, cFG); txt(g, "right digit", 146, 60, cFG, cBG);
  if (m.won || m.lost()) {
    txt(g, m.won ? "CRACKED" : "LOCKED OUT", 134, 82, cOR, cBG);
    char s[12]; for (int j = 0; j < 4; j++) s[j] = '0' + m.secret[j]; s[4] = 0;
    txt(g, "code", 134, 96, cDIM, cBG); txt(g, s, 164, 94, cFG, cBG, 2);
  }
  hint(g, "1-6 type  Del undo  OK try");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 6 echo
template <class G> void drawEcho(G& g, const Echo& s, const View& v) {
  g.fillSprite(cBG);
  char ex[12]; snprintf(ex, sizeof ex, "%d/%d", v.round, Echo::ROUNDS);
  levelHud(g, 5, v, ex);
  struct B { int x, y; const char* c; };
  static const B bt[4] = {{92, 17, "^"}, {32, 49, "<"}, {152, 49, ">"}, {92, 81, "v"}};
  // order of buttons: 0 up, 1 left, 2 right, 3 down
  for (int i = 0; i < 4; i++) {
    bool lit = v.lit == i;
    if (lit) g.fillRect(bt[i].x, bt[i].y, 56, 28, cOR); else frame(g, bt[i].x, bt[i].y, 56, 28, cFG);
    g.setTextSize(2); g.setTextColor(lit ? cBG : cFG, lit ? cOR : cBG);
    g.setCursor(bt[i].x + 28 - 6, bt[i].y + 6); g.print(bt[i].c);
  }
  const char* st = v.echoPhase == 0 ? "WATCH" : v.echoPhase == 1 ? "YOUR TURN" : "WRONG";
  ctr(g, st, 56, v.echoPhase == 2 ? cOR : cFG);
  hint(g, "arrows = 4 pads  sound on!");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 7 maze
template <class G> void drawMaze(G& g, const Maze& m, const View& v) {
  g.fillSprite(cBG);
  levelHud(g, 6, v);
  const int ox = 4, oy = 16;
  for (int y = 0; y < Maze::BH; y++) for (int x = 0; x < Maze::BW; x++)
    if (m.wall[y * Maze::BW + x]) g.fillRect(ox + x * 8, oy + y * 8, 8, 8, cFG);
  g.fillRect(ox + m.goalX * 8 + 1, oy + m.goalY * 8 + 1, 6, 6, cOR);
  g.fillCircle(ox + (int)m.x + 3, oy + (int)m.y + 3, 3, cC1);
  hint(g, "tilt the board  (or arrows)");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 8 safe
template <class G> void drawSafe(G& g, const Safe& s, const View& v) {
  g.fillSprite(cBG);
  char ex[16]; snprintf(ex, sizeof ex, "%s", s.wantDir() > 0 ? "turn >>" : "<< turn");
  levelHud(g, 7, v, s.open ? "" : ex);
  const int cx = 120, cy = 70, R = 42;
  g.drawCircle(cx, cy, R, cFG); g.drawCircle(cx, cy, R + 1, cFG); g.drawCircle(cx, cy, R - 14, cDIM);
  for (int i = 0; i < 20; i++) {
    float a = ((i * 5.f - s.pos) * 3.6f - 90.f) * 3.14159265f / 180.f;
    int len = (i % 2 == 0) ? 8 : 4;
    g.drawLine(cx + (int)(cosf(a) * (R - 1)), cy + (int)(sinf(a) * (R - 1)),
               cx + (int)(cosf(a) * (R - 1 - len)), cy + (int)(sinf(a) * (R - 1 - len)), i % 2 == 0 ? cFG : cDIM);
  }
  g.fillRect(cx - 3, cy - R - 9, 7, 3, cOR);
  g.fillRect(cx - 1, cy - R - 6, 3, 4, cOR);
  char n[8]; snprintf(n, sizeof n, "%02d", s.whole());
  g.setTextSize(3);
  int w = g.textWidth(n);
  g.setTextColor(cFG, cBG);
  g.setCursor(cx - w / 2, cy - 12); g.print(n);
  for (int i = 0; i < 3; i++) {
    int x = 8, y = 24 + i * 18;
    bool ok = i < s.stage || s.open;
    if (ok) g.fillRect(x, y, 30, 14, cOR); else frame(g, x, y, 30, 14, cDIM);
    txt(g, i % 2 == 0 ? "R >" : "< L", x + 6, y + 3, ok ? cBG : cDIM, ok ? cOR : cBG);
  }
  char f[16]; snprintf(f, sizeof f, "miss %d", s.fails);
  txt(g, f, 190, 24, cDIM, cBG);
  hint(g, "tilt/,/ turn  OK try  listen");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 9 nonogram
template <class G> void drawNono(G& g, const Nonogram& n, const View& v) {
  g.fillSprite(cBG);
  levelHud(g, 8, v);
  const int S = 9;
  int maxCol = 1, maxRow = 1;
  for (int i = 0; i < 8; i++) { if (n.colN[i] > maxCol) maxCol = n.colN[i]; if (n.rowN[i] > maxRow) maxRow = n.rowN[i]; }
  int gx = 14 + maxRow * 7 + 4, gy = 16 + maxCol * 8 + 3;
  bool solved = v.won;
  for (int x = 0; x < 8; x++) for (int k = 0; k < n.colN[x]; k++) {
    char d[3]; snprintf(d, sizeof d, "%d", n.colClue[x][k]);
    txt(g, d, gx + x * S + 2, gy - 3 - (n.colN[x] - k) * 8, x == v.cx ? cOR : cFG, cBG);
  }
  for (int y = 0; y < 8; y++) for (int k = 0; k < n.rowN[y]; k++) {
    char d[3]; snprintf(d, sizeof d, "%d", n.rowClue[y][k]);
    txt(g, d, gx - 4 - (n.rowN[y] - k) * 7, gy + y * S + 1, y == v.cy ? cOR : cFG, cBG);
  }
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
    int px = gx + x * S, py = gy + y * S;
    g.drawRect(px, py, S + 1, S + 1, (x % 4 == 3 || y % 4 == 3) ? cDIM : 0x2104);
    uint8_t c = n.cell[y * 8 + x];
    if (c == 1) g.fillRect(px + 1, py + 1, S - 1, S - 1, solved ? cOR : cFG);
    else if (c == 2) { g.drawLine(px + 3, py + 3, px + S - 2, py + S - 2, cDIM); g.drawLine(px + S - 2, py + 3, px + 3, py + S - 2, cDIM); }
  }
  if (!v.won) frame(g, gx + v.cx * S - 1, gy + v.cy * S - 1, S + 3, S + 3, cOR);
  // preview
  txt(g, "preview", 170, 24, cDIM, cBG);
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
    if (n.cell[y * 8 + x] == 1) g.fillRect(170 + x * 4, 36 + y * 4, 4, 4, cFG);
  g.drawRect(169, 35, 34, 34, cDIM);
  txt(g, "OK fill", 170, 80, cFG, cBG); txt(g, "x  mark", 170, 90, cFG, cBG);
  hint(g, "arrows  OK fill  x mark");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 10 pipes
template <class G> void drawPipes(G& g, const Pipes& f, const View& v) {
  g.fillSprite(cBG);
  levelHud(g, 9, v);
  const int S = 16, ox = 72, oy = 20;
  uint16_t col[5] = {cOR, cFG, cC1, cC2, cC3};
  for (int y = 0; y < 6; y++) for (int x = 0; x < 6; x++) g.drawRect(ox + x * S, oy + y * S, S + 1, S + 1, 0x2104);
  for (int c = 0; c < 5; c++) {
    for (int i = 0; i + 1 < f.plen[c]; i++) {
      int a = f.path[c][i], b = f.path[c][i + 1];
      int ax = ox + (a % 6) * S + S / 2, ay = oy + (a / 6) * S + S / 2, bx = ox + (b % 6) * S + S / 2, by = oy + (b / 6) * S + S / 2;
      int x0 = ax < bx ? ax : bx, y0 = ay < by ? ay : by;
      g.fillRect(x0 - 3, y0 - 3, abs(bx - ax) + 7, abs(by - ay) + 7, col[c]);
    }
    for (int k = 0; k < 2; k++) {
      int e = f.ends[c][k];
      g.fillCircle(ox + (e % 6) * S + S / 2, oy + (e / 6) * S + S / 2, 6, col[c]);
    }
  }
  int cx = f.cursor % 6, cy = f.cursor / 6;
  frame(g, ox + cx * S, oy + cy * S, S + 1, S + 1, f.active >= 0 ? col[f.active] : cFG, 2);
  int cov = 0; for (int i = 0; i < 36; i++) cov += f.owner[i] >= 0;
  char s[16]; snprintf(s, sizeof s, "fill %d%%", cov * 100 / 36);
  txt(g, s, 8, 40, cFG, cBG);
  txt(g, "join pairs", 170, 40, cDIM, cBG); txt(g, "cover all", 170, 50, cDIM, cBG);
  hint(g, "OK grab/drop  arrows draw");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 11 mines
template <class G> void drawMines(G& g, const Mines& m, const View& v) {
  g.fillSprite(cBG);
  char ex[16]; snprintf(ex, sizeof ex, "mines %d", Mines::MINES - m.flags());
  levelHud(g, 10, v, ex);
  const int S = 12, ox = 20, oy = 17;
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
    int i = y * 8 + x, px = ox + x * S, py = oy + y * S;
    if (!m.rev[i]) {
      g.fillRect(px + 1, py + 1, S - 1, S - 1, (m.dead && m.mine[i]) ? cFG : cDIM);
      if (m.flag[i]) { g.fillRect(px + 4, py + 3, 2, 7, cBG); g.fillRect(px + 5, py + 3, 5, 4, cOR); }
      if (m.dead && m.mine[i] && !m.flag[i]) g.fillCircle(px + 6, py + 6, 3, cBG);
    } else if (m.mine[i]) {
      g.fillRect(px + 1, py + 1, S - 1, S - 1, cOR); g.fillCircle(px + 6, py + 6, 3, cBG);
    } else if (m.adj[i]) {
      char d[2] = {(char)('0' + m.adj[i]), 0};
      uint16_t c = m.adj[i] == 1 ? cC3 : m.adj[i] == 2 ? cC1 : cOR;
      txt(g, d, px + 4, py + 3, c, cBG);
    }
  }
  if (!v.won) frame(g, ox + v.cx * S, oy + v.cy * S, S + 1, S + 1, cOR, 2);
  txt(g, "10 mines", 136, 24, cFG, cBG);
  txt(g, "first dig", 136, 36, cDIM, cBG); txt(g, "is safe", 136, 46, cDIM, cBG);
  txt(g, "OK dig", 136, 66, cFG, cBG); txt(g, "f flag", 136, 76, cFG, cBG);
  if (m.dead) plate(g, "BOOM", 92, 2, 180);
  hint(g, m.dead ? "r retry" : "arrows  OK dig  f flag");
  if (v.won) winPlate(g, v);
}

// ---------------------------------------------------------------- 12 finale
template <class G> void drawFinale(G& g, const View& v) {
  g.fillSprite(cBG);
  char tm[8]; fmtTime(tm, sizeof tm, v.elapsed);
  hud(g, LEVEL_TITLE[11], tm);
  if (v.chart) {
    for (int i = 0; i < 26; i++) {
      char s[12]; snprintf(s, sizeof s, "%c %s", 'A' + i, morseOf('A' + i));
      txt(g, s, 6 + (i / 7) * 58, 20 + (i % 7) * 12, cFG, cBG);
    }
    hint(g, "Tab/? close chart");
    return;
  }
  // blinking lamp follows the tone
  if (v.morseOn) g.fillRect(104, 18, 32, 8, cOR); else frame(g, 104, 18, 32, 8, cDIM);
  if (v.finalePhase == 0) {
    ctr(g, "LISTEN. DECODE THE WORD.", 34, cFG);
    txt(g, ">", 40, 74, cOR, cBG, 2);
    char s[24]; snprintf(s, sizeof s, "%s%s", v.buf, ((v.t / 400) & 1) ? "_" : " ");
    txt(g, s, 60, 74, cFG, cBG, 2);
    hint(g, "type  Enter  BtnA replay  ? chart");
  } else {
    char c[12]; uint32_t left = 60 * 60 - (v.t % 60000) * 60 / 1000;  // 1 s of play = 1 min on the clock
    snprintf(c, sizeof c, "%u:%02u", (unsigned)(left / 60), (unsigned)(left % 60));
    ctr(g, c, 34, cOR, 3);
    ctr(g, "ENTER THE FIRST SIX", 66, cFG);
    char s[24]; snprintf(s, sizeof s, "%s%s", v.buf, ((v.t / 400) & 1) ? "_" : " ");
    ctr(g, s, 84, cFG, 2);
    hint(g, "digits + space  Enter  Del");
  }
  if (v.won) {
    g.fillRect(0, 40, 240, 62, cBG);
    plate(g, "2 3 5 7 11 13", 44, 2);
    ctr(g, v.newBest ? "VAULT OPEN  NEW BEST" : "VAULT OPEN", 76, cOR);
    ctr(g, "ALL 12 SOLVED. OK: menu", 92, cFG);
  }
}

}  // namespace pz
