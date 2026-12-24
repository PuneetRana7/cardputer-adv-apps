// Drawing for the menu and all 8 games. Generic over the canvas type, so the same code runs on the
// device (M5Canvas) and in the host screenshot tool (a command recorder).
#pragma once
#include <stdio.h>
#include "flap.h"
#include "stack.h"
#include "copter.h"
#include "timing.h"
#include "hook.h"
#include "rhythm.h"
#include "lander.h"
#include "duel.h"
#include "records.h"

namespace ob {

inline uint16_t cBG, cFG, cOR, cDIM, cBL;
template <class F> inline void setPalette(F rgb) {
  cBG = rgb(0, 0, 0); cFG = rgb(238, 234, 226); cOR = rgb(255, 140, 0); cDIM = rgb(110, 110, 106); cBL = rgb(60, 130, 200);
}

struct View {
  uint32_t hi = 0;
  bool newRecord = false, sound = true;
  uint32_t t = 0;      // animation clock (ms)
  int sel = 0;         // menu selection
  bool held = false;   // button currently down
};

static const char* const NAMES[GAMES] = {"FLAP", "STACK", "COPTER", "TIMING", "FISHING", "RHYTHM", "LANDER", "DUEL"};

template <class G> inline void txt(G& g, const char* s, int x, int y, uint16_t fg, uint16_t bg, int size = 1) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(s);
}
template <class G> inline void ctr(G& g, const char* s, int y, uint16_t fg, uint16_t bg, int size = 1, int cx = 120) {
  g.setTextSize(size); g.setTextColor(fg, bg);
  g.setCursor(cx - g.textWidth(s) / 2, y); g.print(s);
}
template <class G> inline void plate(G& g, const char* s, int y, int size) {
  g.setTextSize(size);
  int w = g.textWidth(s) + 12, h = 8 * size + 8;
  g.fillRect(120 - w / 2, y, w, h, cFG);
  g.setTextColor(cBG, cFG);
  g.setCursor(120 - g.textWidth(s) / 2, y + 4); g.print(s);
}
template <class G> inline void hud(G& g, const char* l, const char* r) {
  g.fillRect(0, 0, W, TOP, cFG);
  txt(g, l, 4, 3, cBG, cFG);
  g.setTextSize(1); g.setTextColor(cBG, cFG);
  g.setCursor(W - 4 - g.textWidth(r), 3); g.print(r);
}
template <class G> inline void hudScore(G& g, const char* name, uint32_t score, uint32_t hi) {
  char l[24], r[24];
  snprintf(l, sizeof l, "%s %u", name, (unsigned)score);
  snprintf(r, sizeof r, "HI %u", (unsigned)hi);
  hud(g, l, r);
}
template <class G> inline void overlay(G& g, const View& v, uint32_t score, const char* extra = "") {
  plate(g, "GAME OVER", 38, 2);
  char s[32];
  snprintf(s, sizeof s, v.newRecord ? "NEW RECORD %u" : "score %u", (unsigned)score);
  ctr(g, s, 72, v.newRecord ? cOR : cFG, cBG);
  if (extra[0]) ctr(g, extra, 84, cDIM, cBG);
  ctr(g, "tap: again   hold: menu", 104, cFG, cBG);
}

// ------------------------------------------------------------ menu
template <class G> void drawMenu(G& g, const Records& r, const View& v) {
  g.fillSprite(cBG);
  hud(g, "ONE BUTTON", v.sound ? "snd on" : "snd off");
  for (int i = 0; i < GAMES; i++) {
    int y = 17 + i * 13;
    bool sel = i == v.sel;
    if (sel) g.fillRect(4, y - 1, W - 8, 12, cFG);
    uint16_t fg = sel ? cBG : cFG, bg = sel ? cFG : cBG;
    char n[4]; snprintf(n, sizeof n, "%d", i + 1);
    txt(g, n, 10, y + 1, sel ? cBG : cOR, bg);
    txt(g, NAMES[i], 28, y + 1, fg, bg);
    char s[24];
    if (i == 7) { if (r.bestReact) snprintf(s, sizeof s, "%u ms", (unsigned)r.bestReact); else snprintf(s, sizeof s, "-"); }
    else if (r.hi[i]) snprintf(s, sizeof s, "HI %u", (unsigned)r.hi[i]); else snprintf(s, sizeof s, "-");
    g.setTextSize(1); g.setTextColor(sel ? cBG : cDIM, bg);
    g.setCursor(W - 10 - g.textWidth(s), y + 1); g.print(s);
  }
  g.fillRect(0, 122, W, 13, cFG);
  txt(g, "tap: next   hold: play", 4, 125, cBG, cFG);
}

// ------------------------------------------------------------ 1 flap
template <class G> void drawFlap(G& g, const Flap& f, const View& v) {
  g.fillSprite(cBG);
  hudScore(g, "FLAP", f.score, v.hi);
  for (auto& q : f.p) {
    if (!q.on) continue;
    int x = (int)q.x, top = q.gapY - Flap::GAP / 2, bot = q.gapY + Flap::GAP / 2;
    g.fillRect(x, TOP, Flap::PW, top - TOP, cFG);
    g.fillRect(x - 2, top - 6, Flap::PW + 4, 6, cFG);
    g.fillRect(x, bot, Flap::PW, H - bot, cFG);
    g.fillRect(x - 2, bot, Flap::PW + 4, 6, cFG);
    g.fillRect(x + 4, TOP, 2, top - TOP, cBG); g.fillRect(x + 4, bot + 6, 2, H - bot, cBG);
  }
  int by = (int)f.y;
  g.fillRect(Flap::BX, by, Flap::BW, Flap::BH, cOR);
  g.fillRect(Flap::BX + 6, by + 1, 2, 2, cBG);
  g.fillRect(Flap::BX + 8, by + 4, 4, 2, cFG);
  int wing = f.vy < 0 ? -2 : 2;
  g.fillRect(Flap::BX + 1, by + 4 + wing, 5, 2, cFG);
  if (f.over) overlay(g, v, f.score);
}

// ------------------------------------------------------------ 2 stack
template <class G> void drawStack(G& g, const Stack& s, const View& v) {
  g.fillSprite(cBG);
  hudScore(g, "STACK", s.score, v.hi);
  const int rowsShown = 12;
  int movingY = TOP + 12;
  if (!s.over) {
    g.fillRect((int)s.x, movingY, (int)s.w, Stack::BLOCK_H - 1, cOR);
  }
  int first = s.count - rowsShown; if (first < 0) first = 0;
  for (int i = s.count - 1; i >= first; i--) {
    int row = s.count - 1 - i;                  // 0 = top of the tower
    int y = movingY + (Stack::BLOCK_H) * (row + 1);
    int k = i % Stack::HIST;
    bool newest = (i == s.count - 1);
    g.fillRect((int)s.hx[k], y, (int)s.hw[k], Stack::BLOCK_H - 1, newest ? cFG : (row % 2 ? cDIM : cFG));
  }
  if (s.lostW > 0 && !s.over) g.fillRect((int)s.lostX, movingY + Stack::BLOCK_H + 4, (int)s.lostW, 3, cDIM);
  if (s.lastPerfect && s.score > 0) ctr(g, "PERFECT", 20 + 100, cOR, cBG);
  if (s.over) overlay(g, v, s.score);
}

// ------------------------------------------------------------ 3 copter
template <class G> void drawCopter(G& g, const Copter& c, const View& v) {
  g.fillSprite(cBG);
  hudScore(g, "COPTER", c.score, v.hi);
  for (int i = 0; i < Copter::COLS; i++) {
    int x = i * Copter::CW;
    g.fillRect(x, TOP, Copter::CW, c.top[i] - TOP, cFG);
    g.fillRect(x, c.bot[i], Copter::CW, H - c.bot[i], cFG);
  }
  int hy = (int)c.y, hx = Copter::HX;
  g.fillRect(hx, hy, Copter::HW - 2, Copter::HH, cOR);          // body
  g.fillRect(hx + Copter::HW - 4, hy + 1, 4, 2, cOR);          // tail
  g.fillRect(hx - 2, hy + 6, Copter::HW + 2, 1, cOR);          // skid
  int rot = ((v.t / 60) & 1) ? 6 : 10;
  g.fillRect(hx + 5 - rot / 2, hy - 2, rot, 1, cFG);
  if (c.over) overlay(g, v, c.score);
}

// ------------------------------------------------------------ 4 timing
template <class G> void drawTiming(G& g, const Timing& t, const View& v) {
  g.fillSprite(cBG);
  hudScore(g, "TIMING", t.score, v.hi);
  const int x0 = 20, bw = 200, y0 = 54, bh = 28;
  g.drawRect(x0 - 1, y0 - 1, bw + 2, bh + 2, cFG);
  int zx = x0 + (int)((t.centre - t.width / 2) * bw), zw = (int)(t.width * bw);
  if (zw < 2) zw = 2;
  g.fillRect(zx, y0, zw, bh, cOR);
  g.fillRect(zx + zw / 2 - 1, y0, 2, bh, cBG);              // centre mark
  int nx = x0 + (int)(t.pos() * (bw - 3));
  g.fillRect(nx - 1, y0 - 8, 5, bh + 16, cFG);
  for (int i = 0; i < 3; i++) {
    if (i < t.lives) g.fillRect(20 + i * 14, 108, 10, 8, cFG); else g.drawRect(20 + i * 14, 108, 10, 8, cDIM);
  }
  if (t.score > 0 || t.lives < 3) {
    ctr(g, t.lastHit ? (t.lastPerfect ? "PERFECT" : "HIT") : "MISS", 28, t.lastHit ? cOR : cFG, cBG, 2);
  } else ctr(g, "STOP THE NEEDLE", 28, cDIM, cBG);
  txt(g, "zone", 170, 108, cDIM, cBG);
  char s[12]; snprintf(s, sizeof s, "%d%%", (int)(t.width * 100));
  txt(g, s, 200, 108, cFG, cBG);
  if (t.over) overlay(g, v, t.score);
}

// ------------------------------------------------------------ 5 fishing
template <class G> void drawHook(G& g, const Hook& h, const View& v) {
  g.fillSprite(cBG);
  char l[24]; snprintf(l, sizeof l, "FISHING cast %d/%d", h.cast + (h.over() ? 0 : 1), Hook::CASTS);
  char r[24]; snprintf(r, sizeof r, "%u HI %u", (unsigned)h.score, (unsigned)v.hi);
  hud(g, l, r);
  const int wy = 62, x0 = 28, span = 190;
  g.fillRect(0, wy, W, 1, cFG);
  for (int x = 0; x < W; x += 12) g.fillRect(x + (int)((v.t / 120) % 12), wy + 2, 4, 1, cBL);
  // angler
  g.fillRect(8, wy - 14, 6, 14, cFG); g.fillRect(6, wy - 20, 10, 6, cOR);
  g.drawLine(14, wy - 14, x0 - 2, wy - 26, cFG);
  // fish
  if (!h.over()) {
    int fx = x0 + (int)(h.fish * span), fy = 96;
    uint16_t fc = (h.phase == Hook::RESULT && h.lastCatch) ? cOR : cBL;
    g.fillRect(fx - 7, fy - 3, 14, 7, fc); g.fillRect(fx + 7, fy - 5, 4, 11, fc); g.fillRect(fx - 5, fy - 1, 2, 2, cBG);
    if (h.phase == Hook::RESULT) {
      int hx = x0 + (int)(h.hookPos * span);
      g.drawLine(x0 - 2, wy - 26, hx, wy + 28, cDIM); g.fillRect(hx - 1, wy + 28, 3, 5, cFG);
      char s[16]; snprintf(s, sizeof s, h.lastCatch ? "CAUGHT +%u" : "MISSED", (unsigned)h.lastPts);
      ctr(g, s, 38, h.lastCatch ? cOR : cFG, cBG, 1);
    } else if (h.phase == Hook::FLY) {
      float k = h.t / 0.5f; if (k > 1) k = 1;
      int hx = x0 + (int)(h.hookPos * span * k), hy = wy - 26 + (int)((wy + 28 - (wy - 26)) * k * k);
      g.fillRect(hx - 1, hy, 3, 4, cFG);
    }
  }
  // power bar
  g.drawRect(28, 116, 190, 8, cFG);
  float pw = h.phase == Hook::CHARGE ? h.power : 0;
  g.fillRect(30, 118, (int)(pw * 186), 4, cOR);
  if (h.phase == Hook::AIM) ctr(g, "hold to charge, release to cast", 104, cDIM, cBG);
  if (h.over()) overlay(g, v, h.score);
}

// ------------------------------------------------------------ 6 rhythm
template <class G> void drawRhythm(G& g, const Rhythm& r, const View& v) {
  g.fillSprite(cBG);
  char l[24]; snprintf(l, sizeof l, "RHYTHM x%d", r.combo);
  char rr[24]; snprintf(rr, sizeof rr, "%u HI %u", (unsigned)r.score, (unsigned)v.hi);
  hud(g, l, rr);
  const int lane = 120, hitY = 104, top = TOP + 6;
  g.fillRect(lane - 24, TOP, 48, H - TOP, 0x1082);
  g.fillRect(lane - 26, hitY, 52, 2, cFG);
  g.drawRect(lane - 14, hitY - 8, 28, 18, cDIM);
  for (int i = 0; i < r.n; i++) {
    float dt = r.time[i] - r.now;
    if (dt > Rhythm::TRAVEL || dt < -0.25f) continue;
    int y = hitY - (int)(dt / Rhythm::TRAVEL * (hitY - top));
    uint16_t c = r.state[i] == 0 ? cOR : (r.state[i] == 2 ? cFG : (r.state[i] == 1 ? cDIM : 0x4000));
    if (r.state[i] == 3) c = 0x4000;
    g.fillRect(lane - 10, y - 4, 20, 8, c);
  }
  static const char* const GR[4] = {"", "GOOD", "PERFECT", "MISS"};
  if (r.lastGrade) ctr(g, GR[r.lastGrade], 70, r.lastGrade == 2 ? cOR : cFG, cBG, 1, 52);
  if (v.held) g.fillRect(lane - 14, hitY - 8, 28, 18, cFG);
  txt(g, "tap on", 170, 96, cDIM, cBG); txt(g, "the beat", 170, 106, cDIM, cBG);
  if (r.over) {
    char ex[32]; snprintf(ex, sizeof ex, "%d perfect  %d good  %d miss", r.perfects, r.goods, r.misses);
    overlay(g, v, r.score, ex);
  }
}

// ------------------------------------------------------------ 7 lander
template <class G> void drawLander(G& g, const Lander& l, const View& v) {
  g.fillSprite(cBG);
  char a[24]; snprintf(a, sizeof a, "LANDER L%d %u", l.level, (unsigned)l.score);
  char b[24]; snprintf(b, sizeof b, "HI %u", (unsigned)v.hi);
  hud(g, a, b);
  // stars and ground
  for (int i = 0; i < 14; i++) g.fillRect((i * 53) % W, TOP + 6 + (i * 37) % 80, 1, 1, cDIM);
  g.fillRect(0, Lander::GROUND, W, H - Lander::GROUND, cDIM);
  g.fillRect((int)l.padX, Lander::GROUND - 2, l.padW, 3, cOR);
  // ship
  int sx = Lander::X - Lander::SHIP / 2, sy = (int)l.y;
  if (l.state != Lander::CRASHED) {
    g.fillRect(sx + 2, sy, 6, 6, cFG);
    g.fillRect(sx, sy + 6, 10, 2, cFG);
    g.drawLine(sx + 1, sy + 8, sx - 1, sy + 10, cFG); g.drawLine(sx + 8, sy + 8, sx + 10, sy + 10, cFG);
    if (l.thrusting) { int fl = 3 + ((v.t / 50) & 3); g.fillRect(sx + 3, sy + 8, 4, fl, cOR); }
  } else {
    for (int i = 0; i < 8; i++) g.fillRect(sx + (i * 7) % 12, sy + (i * 5) % 8, 2, 2, cOR);
  }
  // gauges
  g.drawRect(4, 20, 8, 40, cFG);
  int fh = (int)(l.fuel * 0.36f); g.fillRect(5, 59 - fh, 6, fh, l.fuel < 25 ? cFG : cOR);
  txt(g, "F", 6, 63, cDIM, cBG);
  char s[16]; snprintf(s, sizeof s, "v %d", (int)l.vy);
  txt(g, s, 20, 20, fabsf(l.vy) <= Lander::MAX_LAND_V ? cOR : cFG, cBG);
  if (l.state == Lander::LANDED) {
    plate(g, "LANDED", 36, 2);
    char t[24]; snprintf(t, sizeof t, "+%u   tap: next level", (unsigned)l.lastBonus);
    ctr(g, t, 72, cOR, cBG);
  } else if (l.state == Lander::CRASHED) overlay(g, v, l.score, "too fast, or missed the pad");
}

// ------------------------------------------------------------ 8 duel
template <class G> void drawDuel(G& g, const Duel& d, const View& v, uint32_t best) {
  g.fillSprite(cBG);
  char l[24]; snprintf(l, sizeof l, "DUEL wins %u", (unsigned)d.wins);
  char r[24]; if (best) snprintf(r, sizeof r, "best %u ms", (unsigned)best); else snprintf(r, sizeof r, "best -");
  hud(g, l, r);
  g.fillRect(0, 108, W, 1, cFG);
  // two duellists
  g.fillRect(36, 70, 14, 38, cFG); g.fillRect(34, 56, 18, 14, cFG);
  g.fillRect(190, 70, 14, 38, cDIM); g.fillRect(188, 56, 18, 14, cDIM);
  bool go = d.phase == Duel::GO;
  if (d.phase == Duel::WAIT) {
    ctr(g, "WAIT...", 30, cFG, cBG, 3);
    ctr(g, "do not press yet", 66, cDIM, cBG);
  } else if (go) {
    g.fillRect(0, TOP, W, H - TOP - 27, cOR);
    g.fillRect(36, 70, 14, 38, cBG); g.fillRect(34, 56, 18, 14, cBG);
    g.fillRect(190, 70, 14, 38, cDIM); g.fillRect(188, 56, 18, 14, cDIM);
    ctr(g, "NOW!", 26, cBG, cOR, 4);
  } else {
    char s[40];
    if (d.foul) { ctr(g, "TOO EARLY", 30, cFG, cBG, 2); ctr(g, "you fired before the signal", 56, cDIM, cBG); }
    else {
      snprintf(s, sizeof s, "YOU %u ms", (unsigned)(d.reactMs ? d.reactMs : 0));
      if (d.reactMs) {
        ctr(g, s, 22, d.won ? cOR : cFG, cBG, 2);
        snprintf(s, sizeof s, "BOT %u ms", (unsigned)d.botMs);
        ctr(g, s, 46, cFG, cBG);
      } else { ctr(g, "TOO SLOW", 26, cFG, cBG, 2); snprintf(s, sizeof s, "BOT fired at %u ms", (unsigned)d.botMs); ctr(g, s, 50, cDIM, cBG); }
    }
    if (d.won) ctr(g, "YOU WIN   tap: next duel", 112, cOR, cBG);
  }
  if (d.over) {
    char s[40]; snprintf(s, sizeof s, v.newRecord ? "NEW RECORD  %u wins" : "%u wins in a row", (unsigned)d.wins);
    ctr(g, s, 84, v.newRecord ? cOR : cFG, cBG);
    ctr(g, "tap: again   hold: menu", 112, cFG, cBG);
  }
}

}  // namespace ob
