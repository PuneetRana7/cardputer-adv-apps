// skate application: screens (title, play, menu, help, game over), effects, sound events and pixel-art drawing.
// Generic over gx::Gfx, so the same code runs on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace sk {
using namespace gx;

constexpr int GY = 104;   // y of the street surface (wheels touch it)

struct Tone { uint16_t hz, ms; };
struct Pop {
  float x = 0, y = 0, vy = 0, life = 0, max = 0;
  char s[20] = {0};
  uint16_t col = 0; uint8_t size = 1;
  bool alive = false;
};
struct Part { float x = 0, y = 0, vx = 0, vy = 0, life = 0; uint16_t col = 0; bool alive = false; };

// draws everything shifted by (ox, oy): screen shake
struct Shift : Gfx {
  Gfx& g; int ox, oy;
  Shift(Gfx& gg, int x, int y) : g(gg), ox(x), oy(y) {}
  void clear(uint16_t c) override { g.clear(c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { g.fillRect(x + ox, y + oy, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { g.drawRect(x + ox, y + oy, w, h, c); }
  void line(int x0, int y0, int x1, int y1, uint16_t c) override { g.line(x0 + ox, y0 + oy, x1 + ox, y1 + oy, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { g.fillCircle(x + ox, y + oy, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { g.drawCircle(x + ox, y + oy, r, c); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override { g.fillTri(a + ox, b + oy, c + ox, d + oy, e + ox, f + oy, col); }
  void text(int x, int y, int s, uint16_t fg, uint16_t bg, const char* t) override { g.text(x + ox, y + oy, s, fg, bg, t); }
};

// passes draw calls through but clips rectangles to the screen and drops shapes that would stick out
struct Clip : Gfx {
  Gfx& g;
  explicit Clip(Gfx& gg) : g(gg) {}
  static bool in(int x, int y) { return x >= 0 && y >= 0 && x < W && y < H; }
  void clear(uint16_t c) override { g.clear(c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override {
    if (x < 0) { w += x; x = 0; }
    if (x + w > W) w = W - x;
    if (y < 0) { h += y; y = 0; }
    if (y + h > H) h = H - y;
    if (w > 0 && h > 0) g.fillRect(x, y, w, h, c);
  }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { if (in(x, y) && in(x + w - 1, y + h - 1)) g.drawRect(x, y, w, h, c); }
  void line(int x0, int y0, int x1, int y1, uint16_t c) override {
    // clip a line to the screen by trimming x (all lines here are shallow)
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (x1 < 0 || x0 >= W) return;
    if (x1 >= W) { y1 = y0 + (y1 - y0) * (W - 1 - x0) / (x1 - x0); x1 = W - 1; }
    if (x0 < 0) { y0 = y0 + (y1 - y0) * (0 - x0) / (x1 - x0); x0 = 0; }
    if (in(x0, y0) && in(x1, y1)) g.line(x0, y0, x1, y1, c);
  }
  void fillCircle(int x, int y, int r, uint16_t c) override { if (in(x - r, y - r) && in(x + r, y + r)) g.fillCircle(x, y, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { if (in(x - r, y - r) && in(x + r, y + r)) g.drawCircle(x, y, r, c); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override {
    int mn = a < c ? (a < e ? a : e) : (c < e ? c : e), mx = a > c ? (a > e ? a : e) : (c > e ? c : e);
    if (mn >= 0 && mx < W) g.fillTri(a, b, c, d, e, f, col);
    else if (mx >= 0 && mn < W) {   // partly visible wedge: draw it as vertical strips
      int x0 = mn, x1 = mx;
      for (int x = x0; x <= x1; x++) if (x >= 0 && x < W) {
        // intersect the vertical line with the triangle edges
        int ys[3], n = 0;
        int px[3] = {a, c, e}, py[3] = {b, d, f};
        for (int i = 0; i < 3; i++) {
          int j = (i + 1) % 3;
          if ((px[i] <= x && x <= px[j]) || (px[j] <= x && x <= px[i])) {
            if (px[i] == px[j]) { ys[n++] = py[i]; ys[n++] = py[j]; }
            else ys[n++] = py[i] + (py[j] - py[i]) * (x - px[i]) / (px[j] - px[i]);
          }
          if (n >= 3) break;
        }
        if (n >= 2) { int lo = ys[0], hi = ys[0]; for (int i = 1; i < n; i++) { if (ys[i] < lo) lo = ys[i]; if (ys[i] > hi) hi = ys[i]; } fillRect(x, lo, 1, hi - lo + 1, col); }
      }
    }
  }
  void text(int x, int y, int s, uint16_t fg, uint16_t bg, const char* t) override { g.text(x, y, s, fg, bg, t); }
};

inline uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

// ---- pixel art ----
constexpr uint16_t cSKY[6] = {rgb(70, 40, 130), rgb(110, 50, 150), rgb(170, 60, 150), rgb(230, 90, 120), rgb(255, 140, 90), rgb(255, 190, 90)};
constexpr uint16_t cFAR = rgb(92, 50, 130), cNEAR = rgb(52, 34, 96), cWIN = rgb(255, 215, 90), cWIN2 = rgb(120, 80, 150);
constexpr uint16_t cWALK = rgb(150, 150, 168), cWALK2 = rgb(120, 120, 140), cROAD = rgb(52, 52, 66), cCURB = rgb(215, 215, 225);
constexpr uint16_t cSKIN = rgb(250, 190, 140), cCAP = rgb(230, 40, 60), cSHIRT = rgb(250, 215, 40), cPANT = rgb(50, 110, 230);
constexpr uint16_t cSHOE = rgb(245, 245, 245), cHAIR = rgb(70, 40, 30), cGRIP = rgb(40, 40, 52), cDECK = rgb(235, 70, 150), cWHEEL = rgb(250, 250, 250);

struct Sprite { int h; const char* rows[16]; };
static const Sprite SP_STAND = {16, {
  "...rrrrr....", "..rrrrrrrr..", "..dhhhhkh...", "...hhhhhh...", "....hhhh....", "...yyyyyy...", "..yyyyyyyy..", "..hyyyyyyh..",
  "..hyyyyyyh..", "...yyyyyy...", "...bbbbbb...", "...bbbbbb...", "...bb..bb...", "...bb..bb...", "...bb..bb...", "..wwww.wwww."}};
static const Sprite SP_CROUCH = {12, {
  "...rrrrr....", "..rrrrrrrr..", "..dhhhhkh...", "...hhhhhh...", "..yyyyyyyy..", ".hyyyyyyyyh.", "..yyyyyyyy..", "..bbbbbbbb..",
  ".bbb....bbb.", ".bb......bb.", ".bb......bb.", "wwww....wwww"}};
static const Sprite SP_AIR = {13, {
  "...rrrrr....", "..rrrrrrrr..", "..dhhhhkh...", "...hhhhhh...", "h..yyyyyy..h", ".h.yyyyyy.h.", "..hyyyyyyh..", "...yyyyyy...",
  "...bbbbbb...", "..bbb..bbb..", ".bbb....bbb.", ".bb......bb.", "wwww....wwww"}};
static const Sprite SP_GRAB = {13, {
  "...rrrrr....", "..rrrrrrrr..", "..dhhhhkh...", "...hhhhhh...", "...yyyyyy...", "h.yyyyyyyh..", ".hyyyyyyh...", "..hyyyyyy...",
  "...bbbbbb...", "..bbb.bbb...", ".bbb...bbb..", ".bb.....bb..", "wwww...wwww."}};
static const Sprite SP_GRIND = {11, {
  "....rrrrr...", "...rrrrrrrr.", "...dhhhhkh..", "....hhhhhh..", "..yyyyyyyy..", ".hyyyyyyyy..", "h.yyyyyyyyh.", "..bbbbbbbb..",
  "..bbb..bbb..", "..bb....bb..", ".wwww..wwww."}};
static const Sprite SP_BAIL = {7, {
  "..........rrrr...", "..bbbyyyyyhhhhk..", ".bbbbyyyyyhhhhh..", "wbb.bbyyyyhhh....", "w.b...yh.h.......", "w.....h..h.......", ".................."}};

inline uint16_t palette(char c) {
  switch (c) {
    case 'r': return cCAP; case 'h': return cSKIN; case 'y': return cSHIRT; case 'b': return cPANT; case 'w': return cSHOE;
    case 'd': return cHAIR; case 'k': return kBG; default: return 0;
  }
}
// x0,y0 = top-left; rows are drawn as horizontal runs
inline void drawSprite(Gfx& g, int x0, int y0, const Sprite& s, bool flip = false) {
  for (int r = 0; r < s.h; r++) {
    const char* row = s.rows[r]; int n = (int)strlen(row);
    int c = 0;
    while (c < n) {
      if (row[c] == '.') { c++; continue; }
      int c2 = c; while (c2 < n && row[c2] == row[c]) c2++;
      int x = flip ? x0 + n - c2 : x0 + c;
      g.fillRect(x, y0 + r, c2 - c, 1, palette(row[c]));
      c = c2;
    }
  }
}

// a board centered at cx, deck top at y. len/thick scale it for flips and spins; under = show the underside art
inline void drawBoard(Gfx& g, int cx, int y, int len, int thick, bool under, bool wheels) {
  if (len < 3) len = 3;
  int x0 = cx - len / 2;
  uint16_t top = under ? cDECK : cGRIP;
  g.fillRect(x0, y, len, thick, top);
  if (under && thick > 2) g.fillRect(x0 + 2, y + thick / 2, len - 4, 1, kYEL);
  if (len > 8) { g.fillRect(x0, y - 1, 2, 1, top); g.fillRect(x0 + len - 2, y - 1, 2, 1, top); }   // nose and tail
  if (wheels && len >= 14) { int wy = y + thick; g.fillRect(x0 + 3, wy, 3, 2, cWHEEL); g.fillRect(x0 + len - 6, wy, 3, 2, cWHEEL); }
}

struct App {
  enum Screen : uint8_t { TITLE, PLAY, MENU, HELP, OVER };
  Screen scr = TITLE, back = TITLE;
  Game game;
  Settings set;
  uint32_t runs = 0;
  int sel = 0;
  bool dirty = false, started = false;
  uint32_t now = 0, visual = 1, overMs = 0, bgMs = 0;
  uint32_t crouchMs = 0, shakeMs = 0; int shakeAmp = 0;
  float bgX = 0;
  static constexpr int NPOP = 8, NPART = 40;
  Pop pops[NPOP];
  Part parts[NPART];
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(uint32_t (*src)(), const Saved* s) {
    game.rng.src = src;
    visual = src() | 1;
    if (s && valid(*s)) { set = s->set; game.best = s->best; runs = s->runs; game.bestLine = s->bestLine; game.tricksDone = s->tricks; }
    game.newRun();
  }
  Saved pack() const {
    Saved s; s.set = set; s.best = game.best; s.runs = runs; s.bestLine = game.bestLine; s.tricks = game.tricksDone;
    return s;
  }
  void startRun() {
    uint32_t tr = game.tricksDone, bl = game.bestLine;
    game.newRun(); game.tricksDone = tr; game.bestLine = bl;
    memset(pops, 0, sizeof pops); memset(parts, 0, sizeof parts);
    scr = PLAY; crouchMs = 0; shakeMs = 0;
    tone(520, 30); tone(780, 40);
  }

  // ---- sound ----
  void tone(int hz, int ms) { if (set.sound && ((qt + 1) & 15) != qh) { q[qt] = {(uint16_t)hz, (uint16_t)ms}; qt = (qt + 1) & 15; } }
  bool takeTone(uint32_t t, int& hz, int& ms) {
    if (qh == qt || t < noteEnd) return false;
    hz = q[qh].hz; ms = q[qh].ms; noteEnd = t + ms + 4; qh = (qh + 1) & 15;
    return true;
  }

  uint32_t vis() { visual ^= visual << 13; visual ^= visual >> 17; visual ^= visual << 5; return visual; }
  float rnd() { return (vis() & 0xFFFF) / 65535.0f; }

  // ---- effects ----
  void spawnPop(float x, float y, float vy, float life, uint16_t col, int size, const char* s) {
    Pop* pick = nullptr;
    for (auto& p : pops) if (!p.alive) { pick = &p; break; }
    if (!pick) pick = &pops[0];
    pick->alive = true; pick->x = x; pick->y = y; pick->vy = vy; pick->life = pick->max = life; pick->col = col; pick->size = (uint8_t)size;
    snprintf(pick->s, sizeof pick->s, "%s", s);
  }
  void spark(float x, float y, float vx, float vy, float life, uint16_t col) {
    for (auto& p : parts) if (!p.alive) { p.alive = true; p.x = x; p.y = y; p.vx = vx; p.vy = vy; p.life = life; p.col = col; return; }
  }
  const char* bailText(const char* s) const {
    if (!strcmp(s, "Wipeout")) return T("Падение", "Wipeout");
    if (!strcmp(s, "Crash")) return T("Врезался", "Crash");
    if (!strcmp(s, "Fell")) return T("В яму", "Fell");
    if (!strcmp(s, "Slipped")) return T("Сорвался", "Slipped");
    if (!strcmp(s, "Sloppy")) return T("Криво", "Sloppy");
    if (!strcmp(s, "Out")) return T("Выход", "Out");
    if (!strcmp(s, "Off")) return T("Спрыг", "Off");
    return s;
  }
  float skaterTop() const { return GY - game.h - 4 - (game.st == GRIND ? 11 : 16); }
  void drainMsgs() {
    int shown = 0;
    for (int i = 0; i < game.nmsg; i++) {
      const Msg& m = game.msgs[i];
      float y = skaterTop() - 10 - 9 * (shown++ % 3);
      if (y < 24) y = 24;
      switch (m.kind) {
        case M_TRICK: spawnPop(SKX + 6, y, -26, 0.9f, kYEL, 1, bailText(m.s)); break;
        case M_BANK: spawnPop(SKX + 4, GY - 44, -22, 1.1f, kFG, 2, m.s); break;
        case M_BONUS: spawnPop(SKX + 20, GY - 30, -24, 0.7f, kCYN, 1, bailText(m.s)); break;
        case M_BAIL: spawnPop(SKX + 6, y, -18, 1.1f, kRED, 1, bailText(m.s)); break;
        default: spawnPop(SKX + 6, y, -20, 0.7f, kDIM, 1, bailText(m.s));
      }
    }
    game.nmsg = 0;
  }
  void events() {
    uint32_t e = game.ev; game.ev = 0;
    if (e & EV_OLLIE) { tone(520, 16); tone(780, 22); crouchMs = 0; }
    if (e & EV_BOOST) tone(900, 20);
    if (e & EV_RAMP) tone(620, 26);
    if (e & EV_GRAB) tone(310, 16);
    if (e & EV_TRICK) tone(980, 18);
    if (e & EV_TRICK_DONE) tone(1280, 32);
    if (e & EV_GRIND) { tone(420, 40); }
    if (e & EV_GRIND_TICK) {
      tone(660 + game.chain * 34, 9);
      for (int i = 0; i < 3; i++) spark(SKX - 8, GY - RAIL_H, -(30 + rnd() * 70), -(10 + rnd() * 50), 0.25f + rnd() * 0.2f, i & 1 ? kYEL : kFG);
    }
    if (e & EV_CLEAN) {
      tone(170, 26); crouchMs = 110;
      for (int i = 0; i < 4; i++) spark(SKX - 4 + rnd() * 8, GY - 1, (rnd() - 0.6f) * 60, -(6 + rnd() * 16), 0.3f, cCURB);
    }
    if (e & EV_SLOPPY) { tone(140, 60); crouchMs = 160; shakeMs = 120; shakeAmp = 1; }
    if (e & EV_BANK) { tone(1400, 30); if (game.lastBank >= 500) { tone(1750, 40); tone(2100, 70); } }
    if (e & EV_BONUS) tone(1100, 24);
    if (e & EV_BAIL) {
      tone(330, 70); tone(230, 90); tone(140, 220); shakeMs = 260; shakeAmp = 3;
      for (int i = 0; i < 10; i++) spark(SKX, GY - game.h - 8, (rnd() - 0.5f) * 140, -(20 + rnd() * 80), 0.5f, i & 1 ? kRED : kYEL);
    }
    if (e & EV_OVER) { tone(392, 140); tone(330, 140); tone(262, 320); }
    if (game.nmsg) drainMsgs();
  }

  // ---- logic ----
  void update(const Input& in, uint32_t t) {
    uint32_t dtMs = started && t > now ? t - now : 0;
    if (dtMs > 50) dtMs = 50;
    started = true; now = t;
    float dt = dtMs / 1000.0f;
    auto dec = [&](uint32_t& v) { v = v > dtMs ? v - dtMs : 0; };
    dec(crouchMs); dec(shakeMs);
    bgMs += dtMs;
    for (auto& p : pops) if (p.alive) { p.y += p.vy * dt; p.vy *= (1.f - 2.f * dt); p.life -= dt; if (p.life <= 0) p.alive = false; }
    for (auto& p : parts) if (p.alive) { p.x += p.vx * dt; p.y += p.vy * dt; p.vy += 300 * dt; p.life -= dt; if (p.life <= 0 || p.y > GY + 6) p.alive = false; }

    if (scr == TITLE) {
      bgX += 70 * dt;
      if (in.menu) { back = TITLE; scr = MENU; sel = 0; return; }
      if (in.jump || in.ok) startRun();
      return;
    }
    if (scr == MENU) { updMenu(in); return; }
    if (scr == HELP) { if (in.menu || in.ok || in.jump || in.dirs) scr = MENU; return; }
    if (scr == OVER) {
      overMs += dtMs;
      if (in.menu) { back = OVER; scr = MENU; sel = 0; return; }
      if (overMs > 700 && (in.jump || in.ok)) startRun();
      return;
    }
    // PLAY
    if (in.menu) { back = PLAY; scr = MENU; sel = 0; return; }
    game.step(dt, in);
    events();
    if (game.over) {
      scr = OVER; overMs = 0; runs++; dirty = true;
    }
  }
  void updMenu(const Input& in) {
    const int ROWS_M = 5;
    if (in.dirs & D_U) sel = (sel + ROWS_M - 1) % ROWS_M;
    if (in.dirs & D_D) sel = (sel + 1) % ROWS_M;
    if (in.menu) { scr = back; return; }
    if (in.ok || in.jump) {
      if (sel == 0) scr = back;
      else if (sel == 1) scr = HELP;
      else if (sel == 2) { set.lang ^= 1; dirty = true; }
      else if (sel == 3) { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
      else startRun();
    }
  }

  // ---- drawing: scene ----
  static void fr(Gfx& g, int x, int y, int w, int h, uint16_t c) {   // fillRect clipped to the screen
    if (x < 0) { w += x; x = 0; }
    if (x + w > W) w = W - x;
    if (y < 0) { h += y; y = 0; }
    if (y + h > H) h = H - y;
    if (w > 0 && h > 0) g.fillRect(x, y, w, h, c);
  }
  void skyline(Gfx& g, float off, int colW, int baseY, int minH, int rangeH, uint16_t col, uint16_t win, uint32_t seed, bool bigWin) const {
    int i0 = (int)floorf(off / colW);
    for (int i = i0;; i++) {
      int x = i * colW - (int)off;
      if (x >= W) break;
      uint32_t hh = hsh((uint32_t)(i + 5000) * 7 + seed);
      int bh = minH + (int)(hh % (uint32_t)rangeH);
      int bw = colW - 1;
      fr(g, x, baseY - bh, bw, bh, col);
      if (bigWin) {
        for (int wy = baseY - bh + 4; wy < baseY - 4; wy += 7)
          for (int wx = x + 3; wx < x + bw - 4; wx += 6)
            if ((hsh((uint32_t)(wx - x) * 31 + (uint32_t)wy + hh) & 3) != 0) fr(g, wx, wy, 3, 4, (hsh((uint32_t)wy * 13 + hh + (uint32_t)wx) & 7) < 5 ? win : cWIN2);
      } else {
        for (int wy = baseY - bh + 3; wy < baseY - 3; wy += 5)
          for (int wx = x + 2; wx < x + bw - 2; wx += 4)
            if ((hsh((uint32_t)wx * 17 + (uint32_t)wy + hh) & 3) == 0) fr(g, wx, wy, 1, 2, win);
      }
    }
  }
  void drawBackdrop(Gfx& g, float dist) const {
    for (int i = 0; i < 6; i++) g.fillRect(0, i * 16, W, 16, cSKY[i]);
    g.fillRect(0, 96, W, 8, cSKY[5]);
    g.fillCircle(176, 70, 16, rgb(255, 235, 130));
    g.fillCircle(176, 70, 12, rgb(255, 250, 190));
    for (int y = 66; y < 90; y += 5) g.fillRect(150, y, 52, 1 + (y - 66) / 9, cSKY[5]);   // sun slits
    skyline(g, dist * 0.12f, 22, 92, 16, 34, cFAR, cWIN2, 1, false);
    skyline(g, dist * 0.35f, 34, 94, 26, 34, cNEAR, cWIN, 2, true);
    // sidewalk
    g.fillRect(0, 94, W, 10, cWALK);
    int off = (int)fmodf(dist, 30.f);
    for (int x = -off; x < W; x += 30) fr(g, x, 94, 1, 10, cWALK2);
    g.fillRect(0, 94, W, 1, cCURB);
    // street
    g.fillRect(0, GY, W, 21, cROAD);
    g.fillRect(0, GY, W, 2, cCURB);
    int off2 = (int)fmodf(dist, 40.f);
    for (int x = -off2; x < W; x += 40) fr(g, x, 116, 20, 2, rgb(250, 215, 70));
  }
  void drawObs(Gfx& g, const Obs& o) const {
    int x = (int)o.x, w = (int)o.w;
    switch (o.kind) {
      case K_CONE:
        g.fillRect(x - 1, GY - 2, w + 2, 2, rgb(220, 90, 20));
        g.fillTri(x + w / 2, GY - 9, x, GY - 2, x + w, GY - 2, rgb(255, 120, 20));
        g.fillRect(x + 2, GY - 5, w - 3, 1, kFG);
        break;
      case K_BIN:
        g.fillRect(x, GY - 13, w, 13, rgb(70, 140, 100));
        g.fillRect(x - 1, GY - 14, w + 2, 2, rgb(110, 190, 140));
        g.fillRect(x + 2, GY - 11, 1, 9, rgb(40, 90, 65));
        g.fillRect(x + w - 3, GY - 11, 1, 9, rgb(40, 90, 65));
        break;
      case K_RAIL: {
        int ry = GY - (int)RAIL_H;
        for (int px = x + 2; px < x + w - 1; px += 20) g.fillRect(px, ry, 2, (int)RAIL_H, rgb(110, 110, 125));
        g.fillRect(x + w - 3, ry, 2, (int)RAIL_H, rgb(110, 110, 125));
        g.fillRect(x, ry - 1, w, 3, rgb(215, 220, 235));
        g.fillRect(x, ry - 1, w, 1, kFG);
        break;
      }
      case K_RAMP:
        g.fillTri(x, GY, x + w, GY, x + w, GY - (int)RAMP_H, rgb(150, 140, 190));
        g.line(x, GY - 1, x + w, GY - (int)RAMP_H, kYEL);
        g.fillRect(x + w, GY - (int)RAMP_H, 3, (int)RAMP_H, rgb(110, 100, 150));
        g.line(x + 4, GY, x + w, GY - (int)RAMP_H + 4, rgb(120, 110, 165));
        break;
      default: {   // gap with stairs going down
        g.fillRect(x, GY, w, 21, kBG);
        g.fillRect(x, GY - 10, w, 10, rgb(30, 20, 50));   // dark pit up through the sidewalk edge
        g.fillRect(x, GY, w, 2, rgb(30, 20, 50));
        for (int s = 0; s < 4; s++) g.fillRect(x + s * 5, GY + 2 + s * 5, 5, 4, cWALK);
        for (int s = 0; s < 4; s++) g.fillRect(x + w - 5 - s * 5, GY + 2 + s * 5, 5, 4, cWALK2);
        g.fillRect(x - 1, GY - 1, 3, 2, kYEL); g.fillRect(x + w - 2, GY - 1, 3, 2, kYEL);
      }
    }
  }

  void drawSkater(Gfx& g) const {
    const Game& m = game;
    int yb = GY - (int)lroundf(m.h);   // wheels touch here
    int deckY = yb - 4;
    // board animation
    int len = 20, thick = 2; bool under = false, wheels = true;
    if (m.trick >= 0 && m.st == AIR) {
      const TrickDef& d = TRICKS[m.trick];
      float p = m.tt / m.tdur; if (p > 1) p = 1;
      float a = p * d.turns * 6.2832f;
      float sp = fabsf(sinf(a)), co = cosf(a);
      if (d.kind == TK_FLIP || d.kind == TK_BOTH) {
        float fa = d.kind == TK_BOTH ? p * 6.2832f * (d.heel ? -1 : 1) : (d.heel ? -a : a);
        thick = 2 + (int)(5 * fabsf(sinf(fa))); under = cosf(fa) < 0; wheels = cosf(fa) > 0.4f || cosf(fa) < -0.4f;
        if (d.kind == TK_BOTH) len = 6 + (int)(14 * fabsf(cosf(a * 0.5f * 2)) );
      }
      if (d.kind == TK_SPIN) { len = 4 + (int)(16 * fabsf(co)); under = false; wheels = len >= 14; }
      (void)sp;
      deckY = yb - 4 - 2 + (int)(2 - thick / 2);
    }
    const Sprite* sp = &SP_STAND;
    if (m.st == ROLL) sp = crouchMs > 0 ? &SP_CROUCH : &SP_STAND;
    else if (m.st == AIR) sp = m.grabbing ? &SP_GRAB : (m.vy > 40 ? &SP_AIR : &SP_AIR);
    else if (m.st == GRIND) sp = &SP_GRIND;
    if (m.st == BAIL) {
      // body lies on the street, the board slides away
      float p = m.bailT;
      int bx = SKX + 14 + (int)(26 * p); if (bx > SKX + 40) bx = SKX + 40;
      int by = yb - 1;
      drawSprite(g, SKX - 8, by - SP_BAIL.h + 1, SP_BAIL);
      drawBoard(g, bx, by - 3 - (int)(4 * fabsf(sinf(p * 9))), 18, 2, p > 0.4f, true);
      return;
    }
    // shadow on the street
    if (m.st != GRIND) {
      int sw = 14 - (int)(m.h / 6); if (sw < 6) sw = 6;
      g.fillRect(SKX - sw / 2, GY + 2, sw, 2, rgb(30, 30, 40));
    }
    drawBoard(g, SKX, deckY, len, thick, under, wheels);
    int sx = SKX - 6, sy = deckY - sp->h;
    if (m.st == AIR && m.trick >= 0) sy -= 1;
    drawSprite(g, sx, sy, *sp);
  }

  void drawHeart(Gfx& g, int x, int y, bool full) const {
    static const char* H[6] = {".##.##.", "#######", "#######", ".#####.", "..###..", "...#..."};
    uint16_t c = full ? kRED : rgb(70, 60, 80);
    for (int r = 0; r < 6; r++) for (int cc = 0; cc < 7; cc++) if (H[r][cc] == '#') g.fillRect(x + cc, y + r, 1, 1, c);
    if (full) g.fillRect(x + 1, y + 1, 1, 1, rgb(255, 170, 170));
  }
  void shadowed(Gfx& g, int x, int y, int size, uint16_t col, const char* s) const {
    dt(g, x + 1, y + 1, size, kBG, NOBG, s);
    dt(g, x, y, size, col, NOBG, s);
  }
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 125, W, 10, kBG); ct(g, 120, 126, 1, kDIM, kBG, s); }

  void drawHud(Gfx& g) const {
    char b[32];
    snprintf(b, sizeof b, "%u", (unsigned)game.score);
    shadowed(g, 4, 3, 2, kFG, b);
    snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)game.best);
    shadowed(g, 4, 21, 1, rgb(255, 235, 200), b);
    int px = 92;
    if (game.pending > 0 || game.chain > 0) {
      if (game.pending > 0) { snprintf(b, sizeof b, "+%u", (unsigned)game.pending); shadowed(g, px, 3, 2, kYEL, b); px += tw(b, 2) + 6; }
      if (game.chain > 1) { snprintf(b, sizeof b, "x%d", game.chain); shadowed(g, px, 3, 2, kCYN, b); }
      if (game.st == ROLL && game.lineT > 0 && game.chain > 0) g.fillRect(92, 21, (int)(game.lineT / LINE_S * 60), 2, kCYN);
    }
    for (int i = 0; i < MAXLIVES; i++) drawHeart(g, W - 4 - (i + 1) * 10, 4, i < game.lives);
  }
  void drawBalance(Gfx& g) const {
    int bw = 40, x = SKX - bw / 2, y = (int)skaterTop() - 22;
    if (y < 30) y = 30;
    g.fillRect(x - 1, y - 1, bw + 2, 7, kBG);
    g.fillRect(x, y, bw, 5, kRED);
    g.fillRect(x + bw / 5 + 1, y, bw * 3 / 5 - 2, 5, kGRN);
    int mx = x + bw / 2 + (int)(game.bal * (bw / 2 - 2));
    g.fillRect(mx - 1, y - 2, 3, 9, kFG);
  }
  void drawPlay(Gfx& g, bool hud) const {
    drawBackdrop(g, game.dist);
    { Clip c(g); for (const auto& o : game.obs) if (o.alive && o.x > -60 && o.x < W + 10) drawObs(c, o); }
    drawSkater(g);
    for (const auto& p : parts) if (p.alive) g.fillRect((int)p.x, (int)p.y, 2, 2, p.col);
    if (game.st == GRIND) drawBalance(g);
    for (const auto& p : pops) if (p.alive) {
      uint16_t c = p.life < 0.25f * p.max ? kDIM : p.col;
      int px = (int)p.x - tw(p.s, p.size) / 2; if (px < 2) px = 2; if (px + tw(p.s, p.size) > W - 2) px = W - 2 - tw(p.s, p.size);
      dt(g, px + 1, (int)p.y + 1, p.size, kBG, NOBG, p.s);
      dt(g, px, (int)p.y, p.size, c, NOBG, p.s);
    }
    if (hud) drawHud(g);
  }

  void draw(Gfx& g) const {
    g.clear(kBG);
    if (scr == TITLE) { drawTitle(g); return; }
    if (scr == MENU) { drawMenu(g); return; }
    if (scr == HELP) { drawHelp(g); return; }
    int ox = 0, oy = 0;
    if (shakeMs) {
      uint32_t h = now * 2654435761u; int a = shakeAmp * (int)shakeMs / 260 + 1; if (a > 3) a = 3;
      ox = (int)((h >> 8) % (2 * a + 1)) - a; oy = (int)((h >> 18) % (2 * a + 1)) - a;
    }
    Shift s(g, ox, oy);
    drawPlay(s, true);
    if (scr == OVER) drawOver(g);
    else hint(g, hintText());
  }
  const char* hintText() const {
    if (game.st == GRIND) return T("Влево/вправо баланс  Пробел прыжок", "Left/Right balance  Space: jump off");
    if (game.st == AIR) return T("Стрелки трюк (2 = комбо)  Пробел хват", "Arrows trick (2 = combo)  Space grab");
    return T("Пробел прыжок  Стрелки трюки  Tab", "Space ollie  Arrows tricks  Tab menu");
  }

  void drawTitle(Gfx& g) const {
    drawBackdrop(g, bgX);
    // skater rolling in place
    int yb = GY, deckY = yb - 4 + ((bgMs / 160) & 1 ? 0 : 0);
    drawBoard(g, SKX, deckY, 20, 2, false, true);
    drawSprite(g, SKX - 6, deckY - SP_STAND.h, SP_STAND);
    // logo
    const char* logo = T("СКЕЙТ", "SKATE");
    int lw = tw(logo, 4);
    int lx = 120 - lw / 2 + 20;
    dt(g, lx + 3, 11, 4, kBG, NOBG, logo);
    dt(g, lx + 2, 10, 4, cCAP, NOBG, logo);
    dt(g, lx, 8, 4, kYEL, NOBG, logo);
    shadowed(g, 120 + 20 - tw(T("уличные трюки", "street tricks"), 1) / 2, 44, 1, kFG, T("уличные трюки", "street tricks"));
    char b[32]; snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)game.best);
    shadowed(g, 4, 4, 1, rgb(255, 235, 200), b);
    if ((bgMs / 500) & 1) hint(g, T("Пробел старт  Tab меню", "Space start  Tab menu"));
    else hint(g, T("Пробел - прыжок, стрелки - трюки", "Space jumps, arrows do tricks"));
  }

  void panel(Gfx& g, int x, int y, int w, int h) const {
    g.fillRect(x, y, w, h, kBG); g.drawRect(x, y, w, h, kYEL); g.drawRect(x + 1, y + 1, w - 2, h - 2, cCAP);
  }
  void drawOver(Gfx& g) const {
    panel(g, 30, 22, 180, 96);
    ct(g, 120, 28, 1, kYEL, kBG, T("ЗАЕЗД ОКОНЧЕН", "RUN OVER"));
    char b[40]; snprintf(b, sizeof b, "%u", (unsigned)game.score);
    ct(g, 120, 42, 3, kFG, kBG, b);
    if (game.newBest) { if ((now / 300) & 1) ct(g, 120, 70, 1, kGRN, kBG, T("НОВЫЙ РЕКОРД!", "NEW BEST!")); }
    else { snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)game.best); ct(g, 120, 70, 1, kDIM, kBG, b); }
    snprintf(b, sizeof b, "%s %u   %s x%d", T("трюков", "tricks"), (unsigned)game.tricksDone, T("серия", "chain"), (int)game.bestChain);
    ct(g, 120, 84, 1, kCYN, kBG, b);
    if (overMs > 700) ct(g, 120, 100, 1, kOR, kBG, T("Пробел - ещё раз", "Space - again"));
    hint(g, T("Пробел ещё раз  Tab меню", "Space again  Tab menu"));
  }

  void plate(Gfx& g, const char* left, const char* right) const {
    g.fillRect(0, 0, W, 14, kFG);
    dt(g, 4, 3, 1, kBG, kFG, left);
    rt(g, W - 4, 3, 1, kBG, kFG, right);
  }
  void drawMenu(Gfx& g) const {
    plate(g, T("Скейт", "SKATE"), T("меню", "menu"));
    for (int i = 0; i < 5; i++) {
      int y = 20 + i * 15;
      bool on = i == sel;
      if (on) g.fillRect(2, y - 2, W - 4, 14, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      const char* label = ""; const char* val = "";
      switch (i) {
        case 0: label = back == PLAY ? T("Продолжить", "Resume") : T("Назад", "Back"); break;
        case 1: label = T("Как играть", "How to play"); break;
        case 2: label = T("Язык", "Language"); val = set.lang == 0 ? "RU" : "EN"; break;
        case 3: label = T("Звук", "Sound"); val = set.sound ? T("вкл", "on") : T("выкл", "off"); break;
        default: label = back == PLAY || back == OVER ? T("Новый заезд", "New run") : T("Играть", "Play");
      }
      dt(g, 8, y + 1, 1, fg, bg, label);
      if (val[0]) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, val);
    }
    char b[48]; snprintf(b, sizeof b, "%s %u   %s %u", T("рекорд", "best"), (unsigned)game.best, T("заездов", "runs"), (unsigned)runs);
    ct(g, 120, 100, 1, kDIM, kBG, b);
    hint(g, T("Стрелки выбор  Enter ок  Tab назад", "Up/Down move  Enter ok  Tab back"));
  }
  void drawHelp(Gfx& g) const {
    plate(g, T("Как играть", "How to play"), "Tab");
    struct L { const char* ru; const char* en; uint16_t c; };
    const L ls[] = {
      {"Пробел - прыжок (ollie)", "Space - ollie (jump)", kYEL},
      {"В воздухе стрелки - трюки:", "In the air, arrows = tricks:", kFG},
      {"Вверх kickflip  Вниз heelflip", "Up kickflip  Down heelflip", kCYN},
      {"Влево shove-it  Вправо 180", "Left shove-it  Right 180", kCYN},
      {"Две стрелки вместе = комбо", "Two arrows together = combo", kGRN},
      {"Пробел в воздухе - хват", "Space in the air - grab", kFG},
      {"Рельса: влево/вправо баланс", "Rail: Left/Right balance", kFG},
      {"Приземляйся ровно: без трюка", "Land flat: no trick in progress", kFG},
      {"и без хвата. Серия трюков = x", "and no grab. A chain of tricks = x", kFG},
    };
    for (int i = 0; i < 9; i++) dt(g, 6, 19 + i * 11, 1, ls[i].c, kBG, T(ls[i].ru, ls[i].en));
    hint(g, T("Tab - назад", "Tab - back"));
  }
};

}  // namespace sk
