// Drawing for every screen. Generic over the canvas type, so the same code runs on the device (M5Canvas)
// and in the host screenshot tool (a command recorder in tools/screens/sim.cpp).
#pragma once
#include <stdio.h>
#include <string.h>
#include "minigames.h"

namespace tg {

inline uint16_t cBG, cFG, cOR, cDIM, cBL, cGR, cPK, cGD, cRD;
template <class F> inline void setPalette(F rgb) {
  cBG = rgb(0, 0, 0); cFG = rgb(238, 234, 226); cOR = rgb(255, 140, 0); cDIM = rgb(110, 110, 106);
  cBL = rgb(60, 130, 200); cGR = rgb(90, 200, 110); cPK = rgb(240, 120, 180); cGD = rgb(255, 210, 60); cRD = rgb(220, 70, 60);
}
inline uint16_t petColor(int c) { return c == 1 ? cBL : c == 2 ? cGR : c == 3 ? cPK : cOR; }

struct View {
  uint32_t t = 0;            // animation clock, ms
  int sel = 0;               // menu / shop selection
  bool link = false, nap = false;
  char msg[32] = "";         // short toast on the home / shop screens
  uint32_t msgUntil = 0;
  Reward rw;
  int game = 0;
  int evoFrom = 0;           // stage before the evolution
  float feedFx = 0;          // 0..1 eating animation
};

static const char* const GAME_NAME[NGAMES] = {"CATCH", "BEAT", "GUESS", "STROKE"};
static const char* const GAME_DESC[NGAMES] = {"catch food", "tap the beat", "find the treat", "pet the pet"};
static const char* const STAGE_NAME[4] = {"BABY", "TEEN", "ADULT", "MASTER"};

template <class G> inline void txt(G& g, const char* s, int x, int y, uint16_t fg, uint16_t bg, int size = 1) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(s);
}
template <class G> inline void ctr(G& g, const char* s, int y, uint16_t fg, uint16_t bg, int size = 1, int cx = 120) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(cx - g.textWidth(s) / 2, y); g.print(s);
}
template <class G> inline void rtxt(G& g, const char* s, int xr, int y, uint16_t fg, uint16_t bg, int size = 1) {
  g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(xr - g.textWidth(s), y); g.print(s);
}
template <class G> inline void plate(G& g, const char* s, int y, int size, uint16_t bg = 0xFFFF, uint16_t fg = 0) {
  if (bg == 0xFFFF) { bg = cFG; fg = cBG; }
  g.setTextSize(size);
  int w = g.textWidth(s) + 12, h = 8 * size + 8;
  g.fillRect(120 - w / 2, y, w, h, bg);
  g.setTextColor(fg, bg); g.setCursor(120 - g.textWidth(s) / 2, y + 4); g.print(s);
}
// The line at the bottom always says what to press.
template <class G> inline void hint(G& g, const char* s) {
  g.fillRect(0, BOT, W, H - BOT, cFG);
  txt(g, s, 4, BOT + 4, cBG, cFG);
}
template <class G> inline void topbar(G& g, const char* l, const char* m, const char* r) {
  g.fillRect(0, 0, W, TOP, cFG);
  txt(g, l, 4, 3, cBG, cFG);
  if (m) ctr(g, m, 3, cBG, cFG);
  rtxt(g, r, W - 4, 3, cBG, cFG);
}
template <class G> inline void meter(G& g, int x, int y, int w, int h, float frac, uint16_t col, uint16_t bg) {
  if (frac < 0) frac = 0; if (frac > 1) frac = 1;
  g.drawRect(x, y, w, h, cFG);
  g.fillRect(x + 1, y + 1, w - 2, h - 2, bg);
  g.fillRect(x + 2, y + 2, (int)((w - 4) * frac), h - 4, col);
}

// ---- the pet -----------------------------------------------------------------------------
static const char* const BODY[4][10] = {
  {"............", "...######...", "..########..", ".##########.", ".##########.", ".##########.", ".##########.", "..########..", "..##....##..", "............"},
  {".##......##.", ".##########.", "############", "############", "############", "############", "############", ".##########.", "..##....##..", "..##....##.."},
  {"..#......#..", "..########..", ".##########.", "############", "############", "############", "############", ".##########.", "..###..###..", "..###..###.."},
  {".#........#.", "..########..", ".##########.", "############", "############", "############", "############", ".##########.", "..###..###..", ".####..####."},
};
template <class G> inline void sprite(G& g, int x, int y, int s, const char* const* rows, uint16_t col) {
  for (int r = 0; r < 10; r++)
    for (int c = 0; rows[r][c]; c++)
      if (rows[r][c] == '#') g.fillRect(x + c * s, y + r * s, s, s, col);
}
template <class G> inline void hatDraw(G& g, int hat, int cx, int top) {
  if (hat == 1) { g.fillRect(cx - 13, top - 8, 10, 8, cPK); g.fillRect(cx + 3, top - 8, 10, 8, cPK); g.fillRect(cx - 3, top - 6, 6, 6, cRD); }
  else if (hat == 2) { g.fillRect(cx - 17, top - 9, 34, 9, cBL); g.fillRect(cx + 4, top - 3, 22, 4, cBL); g.fillRect(cx - 2, top - 12, 4, 3, cBL); }
  else if (hat == 3) { g.fillRect(cx - 17, top - 8, 34, 8, cGD); for (int i = 0; i < 3; i++) g.fillRect(cx - 17 + i * 14, top - 14, 6, 6, cGD); g.fillRect(cx - 2, top - 5, 4, 4, cRD); }
}
// cx = centre x, top = y of the sprite's top; s = pixel size (5 = 60x50)
template <class G> inline void drawPet(G& g, int cx, int top, int s, int stage, Face face, int color, int hat, uint32_t t, bool asleep = false, bool tickle = false) {
  int bob = asleep ? 0 : ((t / 400) & 1);
  int x = cx - 6 * s, y = top + bob * (s >= 4 ? 2 : 1);
  uint16_t col = face == SAD ? cFG : petColor(color);
  if (face == SAD && color) col = petColor(color);
  if (face == SAD) y += s;       // slumps
  sprite(g, x, y, s, BODY[stage], col);
  int ex1 = x + 3 * s, ex2 = x + 7 * s, ey = y + 3 * s;
  bool blink = (t % 3000) < 120;
  if (asleep) {
    g.fillRect(ex1, ey + s, 2 * s, s / 2 + 1, cBG); g.fillRect(ex2, ey + s, 2 * s, s / 2 + 1, cBG);
    g.fillRect(x + 5 * s, y + 6 * s, 2 * s, s, cBG);
    txt(g, "z", x + 12 * s, y - 6 + ((t / 500) & 1) * 3, cFG, cBG, 2);
  } else {
    if (blink || tickle) { g.fillRect(ex1, ey + s, s, 2, cBG); g.fillRect(ex2, ey + s, s, 2, cBG); }
    else { g.fillRect(ex1, ey, s, 2 * s, cBG); g.fillRect(ex2, ey, s, 2 * s, cBG); }
    if (face == HAPPY || tickle) {
      g.fillRect(x + 4 * s, y + 6 * s, s, s, cBG); g.fillRect(x + 7 * s, y + 6 * s, s, s, cBG); g.fillRect(x + 5 * s, y + 7 * s, 2 * s, s, cBG);
    } else if (face == FINE) {
      g.fillRect(x + 4 * s, y + 6 * s, 4 * s, s / 2 + 1, cBG);
    } else {
      g.fillRect(x + 5 * s, y + 6 * s, 2 * s, s, cBG); g.fillRect(x + 4 * s, y + 7 * s, s, s, cBG); g.fillRect(x + 7 * s, y + 7 * s, s, s, cBG);
      g.fillRect(ex1 - 1, ey + 2 * s + 2 + ((t / 250) & 3) * 2, 2, 3, cFG);
    }
  }
  hatDraw(g, hat, cx, y + (stage == 0 ? s : 0));
  if (stage == 3 && !asleep) {   // master sparkles
    int k = (t / 300) & 3;
    g.fillRect(x - 6 + k * 2, y + 6, 3, 3, cGD); g.fillRect(x + 12 * s + 4 - k * 2, y + 2 * s + 4, 3, 3, cGD);
  }
}

// ---- screens ----------------------------------------------------------------------------------
template <class G> inline void drawHome(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  char a[32], b[32];
  snprintf(a, sizeof a, "LV %d%s", st.level, st.prestige ? "" : "");
  snprintf(b, sizeof b, "$%u", (unsigned)st.coins);
  g.fillRect(0, 0, W, TOP, cFG);
  txt(g, a, 4, 3, cBG, cFG);
  if (st.prestige) { snprintf(a, sizeof a, "*%d", st.prestige); txt(g, a, 46, 3, cBG, cFG); }
  rtxt(g, b, W - 4, 3, cBG, cFG);
  // XP bar in the middle of the plate
  uint32_t need = xpNeed(st.level);
  g.fillRect(70, 3, 100, 8, cBG);
  g.fillRect(71, 4, 98, 6, cFG);
  g.fillRect(71, 4, (int)(98.f * st.xp / need), 6, cOR);
  snprintf(a, sizeof a, "XP %u/%u", (unsigned)st.xp, (unsigned)need);
  txt(g, a, 4, 18, cDIM, cBG);
  int stage = stageOf(st.level);
  bool tired = v.nap;
  drawPet(g, 62, 36 - (int)(v.feedFx * 6), 5, stage, faceOf(st), st.color, st.hat, v.t, tired);
  g.drawFastHLine(8, 94, 108, cDIM);
  snprintf(a, sizeof a, "%s", STAGE_NAME[stage]);
  ctr(g, a, 98, cDIM, cBG, 1, 62);
  if (v.feedFx > 0.5f) txt(g, "nom", 100, 40, cOR, cBG, 1);
  // needs
  static const char* const LAB[3] = {"HUNGER", "MOOD", "ENERGY"};
  float val[3] = {st.hunger, st.mood, st.energy};
  for (int i = 0; i < 3; i++) {
    int y = 26 + i * 22;
    txt(g, LAB[i], 130, y, cFG, cBG);
    snprintf(a, sizeof a, "%d", (int)val[i]);
    rtxt(g, a, 232, y, cDIM, cBG);
    meter(g, 130, y + 9, 102, 9, val[i] / 100.f, val[i] < 30 ? cRD : cOR, cBG);
  }
  // one clear tip
  const char* tip = "ENTER = play a mini-game and earn";
  if (v.msgUntil > v.t && v.msg[0]) tip = v.msg;
  else if (canRebirth(st) && (v.t / 1500) % 2) tip = "P = REBIRTH for a permanent bonus";
  else if (st.hunger < 30) tip = st.inv[0] + st.inv[1] + st.inv[2] ? "HUNGRY: press F to feed" : "HUNGRY: buy food in shop (S)";
  else if (st.energy < 25) tip = "TIRED: press Z to nap";
  else if (st.mood < 30) tip = "BORED: play a game or T toy";
  ctr(g, tip, 108, (v.msgUntil > v.t || st.hunger < 30 || st.energy < 25 || st.mood < 30) ? cOR : cFG, cBG);
  hint(g, "ENTER play S shop F eat T toy Z nap");
}

template <class G> inline void drawSelect(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  topbar(g, "PLAY", "CHOOSE A GAME", "");
  for (int i = 0; i < NGAMES; i++) {
    int x = 6 + (i & 1) * 118, y = 20 + (i >> 1) * 48, w = 110, h = 42;
    bool open = st.unlocked & (1 << i), on = v.sel == i;
    g.fillRect(x, y, w, h, on ? cFG : cBG);
    if (!on) g.drawRect(x, y, w, h, cDIM);
    uint16_t fg = on ? cBG : (open ? cFG : cDIM), bg = on ? cFG : cBG;
    char s[24]; snprintf(s, sizeof s, "%d %s", i + 1, GAME_NAME[i]);
    txt(g, s, x + 6, y + 5, fg, bg, 2);
    txt(g, GAME_DESC[i], x + 6, y + 23, fg, bg);
    if (open) { snprintf(s, sizeof s, "best %u%%", (unsigned)st.best[i]); txt(g, s, x + 6, y + 32, on ? cBG : cOR, bg); }
    else txt(g, "locked - see shop", x + 6, y + 32, cOR, bg);
  }
  if (v.msgUntil > v.t && v.msg[0]) plate(g, v.msg, 56, 1, cOR, cBG);
  hint(g, "1-4 or ; . , / pick  ENTER go  ` back");
}

template <class G> inline void drawCatch(G& g, const Catch& c, const State& st, const View& v) {
  g.fillSprite(cBG);
  char l[24], r[24]; snprintf(l, sizeof l, "CATCH %d", c.caught); snprintf(r, sizeof r, "%ds", (int)(Catch::DUR - c.t) + 1);
  topbar(g, l, nullptr, r);
  for (auto& q : c.d) {
    if (!q.on) continue;
    int x = (int)q.x, y = (int)q.y;
    if (q.good) { g.fillCircle(x, y + 4, 4, cOR); g.fillRect(x, y - 1, 1, 3, cGR); }
    else { g.fillRect(x - 4, y, 8, 8, cDIM); g.drawRect(x - 4, y, 8, 8, cFG); }
  }
  int bx = (int)c.x - c.bw / 2, by = (int)Catch::BASKET_Y;
  g.fillRect(bx, by, c.bw, 8, cFG); g.fillRect(bx, by, c.bw, 2, cOR);
  drawPet(g, (int)c.x, by - 4, 1, stageOf(st.level), faceOf(st), st.color, 0, v.t);
  hint(g, "TILT or , / : catch food, dodge rocks");
}

template <class G> inline void drawBeat(G& g, const Beat& b, const State& st, const View& v) {
  g.fillSprite(cBG);
  char l[24], r[24]; snprintf(l, sizeof l, "BEAT x%d", b.combo); snprintf(r, sizeof r, "%d%%", b.perf());
  topbar(g, l, nullptr, r);
  int ly = 66;
  g.fillRect(0, ly - 1, W, 3, cDIM);
  g.fillRect((int)Beat::HITX - 12, ly - 20, 24, 40, cDIM);
  g.fillRect((int)Beat::HITX - 11, ly - 19, 22, 38, cBG);
  g.drawRect((int)Beat::HITX - 12, ly - 20, 24, 40, cFG);
  for (int i = 0; i < Beat::N; i++) {
    float x = b.noteX(i);
    if (x < -8 || x > W + 8) continue;
    uint16_t col = b.res[i] == 3 ? cGD : b.res[i] == 2 ? cGR : b.res[i] == 1 ? cDIM : cOR;
    g.fillCircle((int)x, ly, b.res[i] ? 4 : 7, col);
  }
  if (b.t - b.lastAt < 0.5f && b.lastAt > -1) {
    const char* s = b.lastGrade == 3 ? "PERFECT" : b.lastGrade == 2 ? "GOOD" : b.lastGrade == 1 ? "MISS" : "TOO EARLY";
    ctr(g, s, 100, b.lastGrade == 3 ? cGD : b.lastGrade == 2 ? cGR : cFG, cBG, 2);
  }
  drawPet(g, 200, 24, 2, stageOf(st.level), faceOf(st), st.color, st.hat, v.t);
  hint(g, "tap ENTER / SPACE / BtnA at the box");
}

template <class G> inline void drawCup(G& g, int cx, int y, bool lifted) {
  int ly = lifted ? y - 16 : y;
  g.fillRect(cx - 16, ly, 32, 30, cFG);
  g.fillRect(cx - 18, ly, 36, 5, cDIM);
  g.drawRect(cx - 16, ly + 5, 32, 25, cDIM);
}
template <class G> inline void drawGuess(G& g, const Guess& q, const State& st, const View& v) {
  g.fillSprite(cBG);
  char l[24], r[24]; snprintf(l, sizeof l, "GUESS %d/%d", q.round + 1 > Guess::ROUNDS ? Guess::ROUNDS : q.round + 1, Guess::ROUNDS); snprintf(r, sizeof r, "%d ok", q.correct);
  topbar(g, l, nullptr, r);
  int y = 56;
  for (int s = 0; s < 3; s++) {
    if (q.lifted(s) && q.cupAt[s] == q.treat) g.fillCircle((int)q.slotX(s), y + 22, 7, cOR);
    if (q.ph == Guess::RESULT && q.picked == s && !q.lastOk) g.drawRect((int)q.slotX(s) - 22, y - 22, 44, 54, cRD);
  }
  for (int s = 0; s < 3; s++) {
    bool lift = (q.ph == Guess::SHOW && q.cupAt[s] == q.treat) || q.ph == Guess::RESULT;
    drawCup(g, (int)q.cupX(s), y, lift);
    if (q.ph == Guess::PICK) { char n[2] = {(char)('1' + s), 0}; ctr(g, n, y + 36, cOR, cBG, 2, (int)q.slotX(s)); }
  }
  const char* msg = q.ph == Guess::SHOW ? "WATCH THE TREAT" : q.ph == Guess::SHUFFLE ? "FOLLOW IT..." : q.ph == Guess::PICK ? "WHERE IS IT?" : q.lastOk ? "YES!" : "NOPE";
  ctr(g, msg, 20, q.ph == Guess::RESULT ? (q.lastOk ? cGR : cRD) : cFG, cBG, 2);
  hint(g, "press 1 2 3  (or , . /) to pick a cup");
}

template <class G> inline void drawStroke(G& g, const Stroke& s, const State& st, const View& v) {
  g.fillSprite(cBG);
  char l[24], r[24]; snprintf(l, sizeof l, "STROKE %d", s.strokes); snprintf(r, sizeof r, "%ds", (int)(Stroke::DUR - s.t) + 1);
  topbar(g, l, nullptr, r);
  drawPet(g, 90, 30, 6, stageOf(st.level), s.meter >= 50 ? HAPPY : FINE, st.color, st.hat, v.t, false, s.tickle);
  // hearts rise while it is going well
  if (s.meter >= 50) for (int i = 0; i < 3; i++) txt(g, "<3", 60 + i * 34, 42 - (int)((v.t / 40 + i * 9) % 18), cPK, cBG);
  meter(g, 196, 22, 22, 94, s.meter / 100.f, s.flash > 0 ? cRD : cPK, cBG);
  g.fillRect(194, 22 + 47, 26, 1, cFG);
  txt(g, "50", 222, 65, cDIM, cBG);
  if (s.tickle) plate(g, "TICKLISH! WAIT", 96, 1, cRD, cFG);
  else ctr(g, "TAP TAP TAP", 100, cFG, cBG, 1, 90);
  hint(g, "tap ENTER / BtnA / , / fast. stop at !");
}

template <class G> inline void drawResult(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  const Reward& r = v.rw;
  char s[40];
  snprintf(s, sizeof s, "%s DONE", GAME_NAME[v.game]);
  topbar(g, s, nullptr, r.best ? "NEW BEST" : "");
  snprintf(s, sizeof s, "%d%%", r.perf);
  ctr(g, s, 22, r.perf >= 80 ? cGD : cFG, cBG, 4);
  meter(g, 40, 60, 160, 9, r.perf / 100.f, cOR, cBG);
  snprintf(s, sizeof s, "+%u XP    +%u $", (unsigned)r.xp, (unsigned)r.coins);
  ctr(g, s, 76, cOR, cBG, 1);
  uint32_t need = xpNeed(st.level);
  snprintf(s, sizeof s, "LV %d", st.level); txt(g, s, 40, 92, cFG, cBG);
  meter(g, 76, 91, 124, 9, (float)st.xp / need, cOR, cBG);
  snprintf(s, sizeof s, "%u/%u", (unsigned)st.xp, (unsigned)need); rtxt(g, s, 200, 103, cDIM, cBG);
  if (r.levels > 0 && ((v.t / 400) & 1)) {
    snprintf(s, sizeof s, r.evolved ? "LEVEL UP! EVOLVING" : "LEVEL UP! -> %d", st.level);
    plate(g, s, 104, 1, cOR, cBG);
  }
  hint(g, "ENTER play again   ` home");
}

template <class G> inline void drawEvolve(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  int to = stageOf(st.level);
  bool flash = (v.t / 150) & 1;
  ctr(g, "EVOLUTION!", 8, flash ? cGD : cOR, cBG, 2);
  drawPet(g, 36, 62, 2, v.evoFrom, FINE, st.color, 0, 0);
  txt(g, ">", 70, 76, cFG, cBG, 2);
  for (int i = 0; i < 8; i++) {   // sparkles
    int px = 120 + (int)(70 * ((i * 37 % 11) - 5) / 5.f), py = 40 + (i * 53 % 7) * 9;
    if (((v.t / 200) + i) & 1) g.fillRect(px, py, 3, 3, cGD);
  }
  drawPet(g, 140, 32, 6, to, HAPPY, st.color, st.hat, v.t);
  char s[32]; snprintf(s, sizeof s, "%s -> %s", STAGE_NAME[v.evoFrom], STAGE_NAME[to]);
  ctr(g, s, 104, cFG, cBG);
  hint(g, "ENTER continue");
}

template <class G> inline void drawRebirth(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  topbar(g, "REBIRTH", nullptr, "");
  char s[48];
  ctr(g, "START OVER, STRONGER", 22, cOR, cBG, 1);
  snprintf(s, sizeof s, "You get star %d:", st.prestige + 1); ctr(g, s, 40, cFG, cBG);
  snprintf(s, sizeof s, "coins +%d%%   xp +%d%% for good", 15 * (st.prestige + 1), 10 * (st.prestige + 1)); ctr(g, s, 54, cGD, cBG);
  ctr(g, "Level, upgrades and coins reset.", 74, cFG, cBG);
  ctr(g, "Looks, records and items stay.", 86, cFG, cBG);
  hint(g, "Y rebirth   ` no, keep playing");
}

template <class G> inline void drawShop(G& g, const State& st, const View& v) {
  g.fillSprite(cBG);
  char s[40]; snprintf(s, sizeof s, "$%u", (unsigned)st.coins);
  topbar(g, "SHOP", nullptr, s);
  const int ROWS = 5, RH = 21;
  int first = v.sel - 2; if (first < 0) first = 0; if (first > NSHOP - ROWS) first = NSHOP - ROWS;
  for (int k = 0; k < ROWS; k++) {
    int i = first + k, y = 16 + k * RH;
    const Entry& e = SHOP[i];
    bool on = i == v.sel;
    uint16_t bg = on ? cFG : cBG;
    g.fillRect(0, y, W, RH - 1, bg);
    Buy c = canBuy(st, i);
    bool dim = c == B_LOCKED || c == B_MAXED;
    uint16_t fg = on ? cBG : (dim ? cDIM : cFG);
    txt(g, e.name, 6, y + 2, fg, bg);
    txt(g, e.desc, 6, y + 11, on ? cBG : cDIM, bg);
    const char* right = s;
    uint16_t rc = on ? cBG : cOR;
    if (owned(st, e)) {
      bool eq = (e.kind == K_COLOR && st.color == e.arg) || (e.kind == K_HAT && st.hat == e.arg);
      right = e.kind == K_UNLOCK ? "OWNED" : eq ? "WORN" : "WEAR"; rc = on ? cBG : cGR;
    } else if (c == B_MAXED) { right = "MAX"; rc = fg; }
    else if (c == B_LOCKED) { snprintf(s, sizeof s, "LV %d", e.minLevel); rc = fg; }
    else snprintf(s, sizeof s, "$%u", (unsigned)price(st, i));
    rtxt(g, right, 234, y + 2, rc, bg);
    char d[24] = "";
    if (e.kind == K_UP) snprintf(d, sizeof d, "level %d/%d", st.up[e.arg], e.max);
    else if (e.kind == K_FOOD || e.kind == K_TOY) snprintf(d, sizeof d, "have %d", st.inv[e.arg]);
    rtxt(g, d, 234, y + 11, on ? cBG : cDIM, bg);
  }
  if (v.msgUntil > v.t && v.msg[0]) plate(g, v.msg, 50, 1, cOR, cBG);
  hint(g, "; . move  ENTER buy / wear  ` back");
}

}  // namespace tg
