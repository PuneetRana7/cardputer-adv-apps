// Drawing for the slot machine (generic over gx::Gfx, so it also runs in the host screenshot tool).
#pragma once
#include <stdio.h>
#include <math.h>
#include "gfx.h"
#include "slots_logic.h"

namespace sl {
using namespace gx;

constexpr int CELL_H = 30, REEL_W = 44, REEL_X0 = 18, WIN_Y = 20, WIN_H = 3 * CELL_H;  // 20..110

struct View {
  bool sound = true;
  uint32_t t = 0;        // animation clock, ms
  bool noBonus = false;  // purse empty and today's bonus already taken
};

inline void drawSym(Gfx& g, Sym s, int cx, int cy) {
  switch (s) {
    case CHERRY:
      g.line(cx - 4, cy + 2, cx + 1, cy - 9, kGRN); g.line(cx + 5, cy + 4, cx + 1, cy - 9, kGRN);
      g.fillCircle(cx - 5, cy + 5, 5, kRED); g.fillCircle(cx + 6, cy + 6, 5, kRED);
      g.fillRect(cx - 7, cy + 3, 2, 2, kFG); break;
    case LEMON:
      g.fillCircle(cx, cy, 9, kYEL); g.fillRect(cx - 12, cy - 1, 4, 3, kYEL); g.fillRect(cx + 9, cy - 1, 4, 3, kYEL);
      g.fillRect(cx - 4, cy - 5, 3, 2, kFG); break;
    case ORANGE:
      g.fillCircle(cx, cy + 1, 10, kOR); g.fillRect(cx - 1, cy - 11, 3, 3, kGRN); g.fillRect(cx - 5, cy - 4, 3, 2, kYEL); break;
    case PLUM:
      g.fillCircle(cx, cy + 1, 10, kPUR); g.fillRect(cx - 1, cy - 11, 2, 3, kGRN); g.fillRect(cx - 5, cy - 4, 3, 2, kMAG); break;
    case BELL:
      g.fillTri(cx, cy - 10, cx - 10, cy + 6, cx + 10, cy + 6, kYEL); g.fillRect(cx - 10, cy + 5, 21, 3, kYEL);
      g.fillCircle(cx, cy + 10, 2, kOR); g.fillRect(cx - 2, cy - 4, 2, 6, kFG); break;
    case BAR:
      g.fillRect(cx - 17, cy - 9, 35, 18, kFG); g.drawRect(cx - 17, cy - 9, 35, 18, kDIM);
      g.ctext(cx, cy - 6, 2, kBG, kFG, "BAR"); break;
    case SEVEN:
      g.ctext(cx, cy - 12, 3, kRED, NOBG, "7"); g.ctext(cx + 1, cy - 12, 3, kRED, NOBG, "7"); break;
    default: break;
  }
}

inline void drawReel(Gfx& g, int i, float pos) {
  int x = REEL_X0 + i * (REEL_W + 3);
  g.fillRect(x, WIN_Y, REEL_W, WIN_H, rgb(24, 24, 22));
  int base = (int)floorf(pos);
  float frac = pos - base;
  for (int k = -2; k <= 2; k++) {
    // symbol with strip index base+k sits k-frac rows from the middle (index grows downward on the strip, motion goes up)
    float off = (k - frac);
    int cy = WIN_Y + CELL_H + CELL_H / 2 + (int)lroundf(off * CELL_H);
    if (cy < WIN_Y - CELL_H || cy > WIN_Y + WIN_H + CELL_H) continue;
    int si = ((base + k) % STRIP + STRIP) % STRIP;
    drawSym(g, (Sym)STRIPS[si], x + REEL_W / 2, cy);
  }
}

inline void drawMachine(Gfx& g, const Machine& m, const View& v) {
  g.clear(kBG);
  for (int i = 0; i < 3; i++) drawReel(g, i, m.pos[i]);
  // masks above and below the window, then the frame
  g.fillRect(0, 14, 170, WIN_Y - 14, kBG);
  g.fillRect(0, WIN_Y + WIN_H, 170, 125 - (WIN_Y + WIN_H), kBG);
  for (int i = 0; i < 3; i++) g.drawRect(REEL_X0 + i * (REEL_W + 3) - 1, WIN_Y - 1, REEL_W + 2, WIN_H + 2, kDIM);
  // payline marker on the middle row + winning lines
  int midY = WIN_Y + CELL_H + CELL_H / 2;
  g.fillTri(REEL_X0 - 8, midY - 4, REEL_X0 - 8, midY + 4, REEL_X0 - 2, midY, kOR);
  int x1 = REEL_X0 + 3 * REEL_W + 6 + 2;
  g.fillTri(x1 + 6, midY - 4, x1 + 6, midY + 4, x1, midY, kOR);
  if (m.st == Machine::IDLE && m.out.hit && ((int)(m.flash * 4) & 1) == 0) {
    for (int l = 0; l < NLINES; l++) if (m.out.hit & (1 << l)) {
      int px[3], py[3];
      for (int r = 0; r < 3; r++) { px[r] = REEL_X0 + r * (REEL_W + 3) + REEL_W / 2; py[r] = WIN_Y + LINES[l][r] * CELL_H + CELL_H / 2; }
      g.line(px[0] - 20, py[0], px[0], py[0], kOR); g.line(px[0], py[0], px[1], py[1], kOR); g.line(px[1], py[1], px[2], py[2], kOR); g.line(px[2], py[2], px[2] + 20, py[2], kOR);
      g.line(px[0] - 20, py[0] + 1, px[0], py[0] + 1, kOR); g.line(px[0], py[0] + 1, px[1], py[1] + 1, kOR); g.line(px[1], py[1] + 1, px[2], py[2] + 1, kOR); g.line(px[2], py[2] + 1, px[2] + 20, py[2] + 1, kOR);
    }
  }
  // side panel
  int px = 178;
  char b[32];
  g.text(px, 20, 1, kDIM, kBG, "BET");
  snprintf(b, sizeof b, "%d", m.bet()); g.text(px, 30, 2, kFG, kBG, b);
  snprintf(b, sizeof b, "%d line%s", linesFor(m.bet()), linesFor(m.bet()) > 1 ? "s" : "");
  g.text(px, 48, 1, kDIM, kBG, b);
  g.text(px, 62, 1, kDIM, kBG, "WIN");
  snprintf(b, sizeof b, "%d", m.lastWin);
  g.text(px, 72, 2, m.lastWin ? kOR : kDIM, kBG, b);
  if (m.st == Machine::IDLE && m.out.jackpot && ((int)(m.flash * 3) & 1) == 0) g.fillRect(px - 2, 94, 62, 14, kRED);
  if (m.st == Machine::IDLE && m.out.jackpot) g.text(px + 1, 97, 1, kFG, NOBG, "JACKPOT!");
  else {
    snprintf(b, sizeof b, "777 x%d", JACKPOT_MULT); g.text(px, 97, 1, kDIM, kBG, b);
  }
  // HUD plate
  g.fillRect(0, 0, W, 14, kFG);
  g.text(4, 3, 1, kBG, kFG, "SLOTS");
  snprintf(b, sizeof b, "COINS %u", (unsigned)m.coins);
  g.rtext(W - 4, 3, 1, kBG, kFG, b);
  g.text(60, 3, 1, v.sound ? kBG : kDIM, kFG, v.sound ? "SND" : "mute");
  // hint line
  g.fillRect(0, 125, W, 10, kBG);
  if (m.coins == 0 && m.st == Machine::IDLE) {
    if (v.noBonus) g.ctext(120, 126, 1, kOR, kBG, "OUT OF COINS - BONUS TOMORROW");
    else g.ctext(120, 126, 1, kOR, kBG, "OUT OF COINS - ENTER: BONUS +50");
  } else g.ctext(120, 126, 1, kDIM, kBG, "ENTER spin  ;/. bet  M sound");
}

}  // namespace sl
