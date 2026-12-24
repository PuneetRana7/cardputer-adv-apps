// coinflip application: menu, play screen, key handling, sound events and drawing. Generic over gx::Gfx, so the same
// code runs on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace cf {
using namespace gx;

struct Input {
  bool ok = false;      // Enter, Space or BtnA
  bool shake = false;
  bool up = false, down = false, left = false, right = false, back = false;
  char ch = 0;          // last typed letter or digit, lowercase
};

struct Tone { uint16_t hz, ms; };

struct App {
  enum Screen : uint8_t { MENU, PLAY };
  Screen scr = MENU;
  Mode mode = COIN;
  int sel = 0;                 // menu row
  bool resetArmed = false;
  Settings set;
  Stats st[NMODES];
  Rng rng;
  Roll roll;
  uint32_t visual = 1;         // cosmetic randomness only (never decides a result)
  bool dirty = false;          // something worth saving changed
  int dieA = -1, dieB = -1;    // dice of the last 2d6 roll in this session
  uint32_t now = 0;
  // sound events, played by the wrapper in main.cpp
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(uint32_t (*src)(), const Saved* s) {
    rng.src = src;
    if (s && valid(*s)) { set = s->set; for (int i = 0; i < NMODES; i++) st[i] = s->st[i]; }
    mode = (Mode)set.mode;
    visual = src() | 1;
  }
  Saved pack() const { Saved s; s.set = set; s.set.mode = mode; for (int i = 0; i < NMODES; i++) s.st[i] = st[i]; return s; }

  // ---- sound ----
  void tone(int hz, int ms) { if (set.sound && ((qt + 1) & 15) != qh) { q[qt] = {(uint16_t)hz, (uint16_t)ms}; qt = (qt + 1) & 15; } }
  // next due note, if any
  bool takeTone(uint32_t t, int& hz, int& ms) {
    if (qh == qt || t < noteEnd) return false;
    hz = q[qh].hz; ms = q[qh].ms; noteEnd = t + ms + 8; qh = (qh + 1) & 15;
    return true;
  }

  // ---- logic ----
  uint32_t vis() { visual ^= visual << 13; visual ^= visual >> 17; visual ^= visual << 5; return visual; }
  int shown(Mode m) const { return st[m].hn ? st[m].hist[st[m].hn - 1] : 0; }   // what the coin lies on before a roll

  void startRoll() {
    if (roll.active) return;
    int n = outcomes(mode), res, da = 0, db = 0;
    if (mode == DD6) { da = (int)rng.below(6); db = (int)rng.below(6); res = da + db; }
    else res = (int)rng.below(n);
    roll.begin(mode, res, da, db, isFlip(mode) ? shown(mode) : 0, (int)(vis() % 3), (int)(vis() & 0xFFFF));
    tone(isFlip(mode) ? 900 : 500, 25);
  }
  void finishRoll() {
    st[mode].add(mode, roll.res);
    if (mode == DD6) { dieA = roll.a; dieB = roll.b; }
    dirty = true;
    if (isFlip(mode)) { tone(isFlip(mode) && roll.res == 0 ? 1175 : 880, 70); tone(roll.res == 0 ? 1568 : 1175, 130); }
    else { tone(660, 60); tone(990, 110); }
  }
  void setMode(Mode m) { if (roll.active) { roll.skip(); settle(); } mode = m; dirty = true; }
  void settle() { if (roll.finished) { roll.finished = false; finishRoll(); } }

  void update(const Input& in, float dt, uint32_t t) {
    now = t;
    roll.update(dt);
    int tk = roll.takeTicks();
    if (tk > 0 && roll.active) tone(isFlip(mode) ? 1500 - 40 * roll.step() : 700 + 25 * roll.step(), 12);
    settle();
    if (in.ch) handleChar(in.ch);
    if (scr == MENU) updMenu(in); else updPlay(in);
  }
  void handleChar(char c) {
    if (c == 'l') { set.lang ^= 1; dirty = true; }
    else if (c == 'm') { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
  }
  void updMenu(const Input& in) {
    const int ROWS = 8;
    if (in.up) { sel = (sel + ROWS - 1) % ROWS; resetArmed = false; }
    if (in.down) { sel = (sel + 1) % ROWS; resetArmed = false; }
    if (in.ch >= '1' && in.ch <= '5') { setMode((Mode)(in.ch - '1')); scr = PLAY; return; }
    if (in.ok) {
      if (sel < NMODES) { setMode((Mode)sel); scr = PLAY; }
      else if (sel == 5) { set.lang ^= 1; dirty = true; }
      else if (sel == 6) { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
      else if (!resetArmed) resetArmed = true;
      else { for (int i = 0; i < NMODES; i++) st[i].clear(); resetArmed = false; dirty = true; tone(300, 120); }
    }
    if (in.back && scr == MENU) resetArmed = false;
  }
  void updPlay(const Input& in) {
    if (in.back) { if (roll.active) { roll.skip(); settle(); } scr = MENU; sel = mode; return; }
    if (in.left) setMode((Mode)((mode + NMODES - 1) % NMODES));
    if (in.right) setMode((Mode)((mode + 1) % NMODES));
    if (in.ch >= '1' && in.ch <= '5') setMode((Mode)(in.ch - '1'));
    if (in.ok) { if (roll.active) { roll.skip(); settle(); } else startRoll(); }
    else if (in.shake && !roll.active) startRoll();
  }

  // ---- text ----
  const char* modeName(Mode m) const {
    switch (m) {
      case COIN: return T("Монета", "Coin");
      case YESNO: return T("Да / Нет", "Yes / No");
      case D6: return T("Кубик d6", "Die d6");
      case D20: return T("Кубик d20", "Die d20");
      default: return T("2 кубика", "2d6 dice");
    }
  }
  const char* outName(Mode m, int idx) const {
    if (m == COIN) return idx == 0 ? T("Орёл", "Heads") : T("Решка", "Tails");
    return idx == 0 ? T("Да", "Yes") : T("Нет", "No");
  }
  const char* outLetter(Mode m, int idx) const {
    if (m == COIN) return idx == 0 ? T("О", "H") : T("Р", "T");
    return idx == 0 ? T("Д", "Y") : T("Н", "N");
  }

  // ---- drawing ----
  static uint16_t silver() { return rgb(196, 200, 212); }

  void draw(Gfx& g) const {
    g.clear(kBG);
    if (scr == MENU) drawMenu(g); else drawPlay(g);
  }

  void plate(Gfx& g, const char* left, const char* right) const {
    g.fillRect(0, 0, W, 14, kFG);
    dt(g, 4, 3, 1, kBG, kFG, left);
    rt(g, W - 4, 3, 1, kBG, kFG, right);
  }
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 125, W, 10, kBG); ct(g, 120, 126, 1, kDIM, kBG, s); }

  void drawMenu(Gfx& g) const {
    plate(g, "COINFLIP", T("меню", "menu"));
    for (int i = 0; i < 8; i++) {
      int y = 17 + i * 13;
      bool on = i == sel;
      if (on) g.fillRect(2, y - 1, W - 4, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      char num[4] = {0};
      if (i < NMODES) { num[0] = (char)('1' + i); dt(g, 8, y + 1, 1, on ? kBG : kDIM, bg, num); }
      char b[40]; const char* label = ""; const char* val = "";
      switch (i) {
        case 5: label = T("Язык", "Language"); val = set.lang == 0 ? "RU" : "EN"; break;
        case 6: label = T("Звук", "Sound"); val = set.sound ? T("вкл", "on") : T("выкл", "off"); break;
        case 7: label = resetArmed ? T("Сброс: Enter ещё раз", "Reset: Enter again") : T("Сброс статистики", "Reset statistics"); break;
        default: label = modeName((Mode)i);
      }
      dt(g, i < NMODES ? 22 : 8, y + 1, 1, fg, bg, label);
      if (i < NMODES && st[i].total) { snprintf(b, sizeof b, "%u", (unsigned)st[i].total); rt(g, W - 8, y + 1, 1, on ? kBG : kDIM, bg, b); }
      if (i == 5 || i == 6) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, val);
    }
    hint(g, T("; . выбор  Enter ок  l язык  m звук", "; . move  Enter ok  l language  m sound"));
  }

  // coin / yes-no disc: front face is `face`, scale x by |cos|, toss height h (0..1)
  void drawDisc(Gfx& g, int cx, int cy, int R, float ang, int face, float h) const {
    int lift = (int)(h * 14);
    float c = cosf(ang), ac = fabsf(c);
    int w = (int)(R * ac + 0.5f);
    int y0 = cy - lift;
    // shadow on the ground
    int sw = (int)((R * ac) * (1.0f - 0.35f * h)) + 2;
    g.fillRect(cx - sw, cy + R + 4, 2 * sw, 2, kDK);
    bool yes = mode == YESNO;
    uint16_t rim = yes ? (face == 0 ? rgb(30, 130, 60) : rgb(150, 30, 30)) : (face == 0 ? kOR : rgb(130, 134, 150));
    uint16_t body = yes ? (face == 0 ? kGRN : kRED) : (face == 0 ? kYEL : silver());
    uint16_t mark = yes ? kFG : (face == 0 ? kOR : rgb(90, 94, 110));
    if (w < 2) { g.fillRect(cx - 1, y0 - R, 3, 2 * R + 1, rim); return; }
    // thickness: a darker copy shifted down-right behind the face
    int th = 3 - (int)(2 * ac);
    for (int dy = -R; dy <= R; dy++) {
      float f = sqrtf(1.0f - (float)(dy * dy) / (R * R));
      int hw = (int)(w * f + 0.5f);
      if (hw > 0) g.fillRect(cx - hw + th, y0 + dy + th / 2, 2 * hw, 1, kDK);
    }
    for (int dy = -R; dy <= R; dy++) {
      float f = sqrtf(1.0f - (float)(dy * dy) / (R * R));
      int hw = (int)(w * f + 0.5f);
      if (hw > 0) g.fillRect(cx - hw, y0 + dy, 2 * hw, 1, rim);
    }
    int R2 = R - 4;
    for (int dy = -R2; dy <= R2; dy++) {
      float f = sqrtf(1.0f - (float)(dy * dy) / (R2 * R2));
      int hw = (int)((w - 3 * ac) * f + 0.5f);
      if (hw > 0) g.fillRect(cx - hw, y0 + dy, 2 * hw, 1, body);
    }
    if (ac < 0.25f) return;
    auto X = [&](float px) { return cx + (int)lroundf(px * ac); };
    if (yes && face == 0) {         // check mark
      for (int d = 0; d < 3; d++) {
        g.line(X(-14), y0 + 2 + d, X(-5), y0 + 12 + d, mark);
        g.line(X(-5), y0 + 12 + d, X(15), y0 - 12 + d, mark);
      }
    } else if (yes) {               // cross
      for (int d = 0; d < 3; d++) {
        g.line(X(-12 + d), y0 - 12, X(12 + d), y0 + 12, mark);
        g.line(X(12 + d), y0 - 12, X(-12 + d), y0 + 12, mark);
      }
    } else if (face == 0) {         // star
      float ox[10], oy[10];
      for (int i = 0; i < 10; i++) { float a = -PI_F / 2 + i * PI_F / 5, r = (i & 1) ? 7.0f : 17.0f; ox[i] = r * cosf(a); oy[i] = r * sinf(a); }
      for (int i = 0; i < 10; i++) { int j = (i + 1) % 10; g.fillTri(cx, y0, X(ox[i]), y0 + (int)oy[i], X(ox[j]), y0 + (int)oy[j], mark); }
    } else {                        // "1" with a flag and a base
      g.fillRect(X(-3), y0 - 14, std_max(1, (int)(6 * ac)), 28, mark);
      g.fillTri(X(-3), y0 - 14, X(-12), y0 - 6, X(-3), y0 - 6, mark);
      g.fillRect(X(-11), y0 + 12, std_max(1, (int)(22 * ac)), 3, mark);
    }
  }
  static int std_max(int a, int b) { return a > b ? a : b; }

  void pips(Gfx& g, int x, int y, int s, int face, uint16_t body, uint16_t ink) const {   // face 0..5 -> 1..6 pips
    g.fillRect(x + 2, y, s - 4, s, body); g.fillRect(x, y + 2, s, s - 4, body);
    g.fillCircle(x + 2, y + 2, 2, body); g.fillCircle(x + s - 3, y + 2, 2, body);
    g.fillCircle(x + 2, y + s - 3, 2, body); g.fillCircle(x + s - 3, y + s - 3, 2, body);
    g.drawRect(x, y + 2, s, s - 4, kDIM);
    int a = x + s / 4 + 1, m = x + s / 2, b = x + s - s / 4 - 2;
    int ya = y + s / 4 + 1, ym = y + s / 2, yb = y + s - s / 4 - 2;
    int n = face + 1, r = s >= 46 ? 4 : 3;
    auto P = [&](int px, int py) { g.fillCircle(px, py, r, ink); };
    if (n & 1) P(m, ym);
    if (n >= 2) { P(a, ya); P(b, yb); }
    if (n >= 4) { P(b, ya); P(a, yb); }
    if (n == 6) { P(a, ym); P(b, ym); }
  }
  void drawD20(Gfx& g, int cx, int cy, int R, int value, bool rolling) const {
    uint16_t body = rolling ? rgb(70, 120, 190) : kBL;
    for (int i = 0; i < 6; i++) {
      float a0 = -PI_F / 2 + i * PI_F / 3, a1 = a0 + PI_F / 3;
      g.fillTri(cx, cy, cx + (int)(R * cosf(a0)), cy + (int)(R * sinf(a0)), cx + (int)(R * cosf(a1)), cy + (int)(R * sinf(a1)), (i & 1) ? body : rgb(50, 100, 170));
    }
    for (int i = 0; i < 6; i++) {
      float a0 = -PI_F / 2 + i * PI_F / 3, a1 = a0 + PI_F / 3;
      g.line(cx + (int)(R * cosf(a0)), cy + (int)(R * sinf(a0)), cx + (int)(R * cosf(a1)), cy + (int)(R * sinf(a1)), kFG);
    }
    char b[4]; snprintf(b, sizeof b, "%d", value);
    g.ctext(cx, cy - 7, 2, kFG, NOBG, b);
  }

  void drawStage(Gfx& g) const {
    const int cx = 66, cy = 66;
    bool rolling = roll.active;
    float jit = rolling ? (1.0f - roll.e()) : 0;
    if (isFlip(mode)) {
      float ang = rolling ? roll.angle() : 0;
      int face = rolling ? roll.face() : shown(mode);
      // roll.face() switches at each quarter-turn (when the coin is edge-on), so the side facing us is always right
      drawDisc(g, cx, cy, 34, ang, face, roll.lift());
    } else if (mode == D6) {
      int jx = (int)(jit * 5 * sinf(roll.t * 40)), jy = (int)(jit * 5 * cosf(roll.t * 33));
      pips(g, cx - 28 + jx, cy - 28 + jy, 56, rolling ? roll.dieFace(0) : shown(D6), kFG, kBG);
    } else if (mode == DD6) {
      int jx = (int)(jit * 4 * sinf(roll.t * 40)), jy = (int)(jit * 4 * cosf(roll.t * 33));
      int f0 = rolling ? roll.dieFace(0) : lastDie(0), f1 = rolling ? roll.dieFace(1) : lastDie(1);
      pips(g, cx - 56 + jx, cy - 24 + jy, 48, f0, kFG, kBG);
      pips(g, cx + 8 - jx, cy - 24 - jy, 48, f1, kFG, kBG);
    } else {
      int v = rolling ? roll.d20Face() : shown(D20);
      drawD20(g, cx + (int)(jit * 4 * sinf(roll.t * 40)), cy + (int)(jit * 4 * cosf(roll.t * 33)), 40, v + 1, rolling);
    }
  }
  // the two dice of the last 2d6 roll are not saved (only the sum): after a restart show a pair that adds up to it
  int lastDie(int which) const {
    if (dieA >= 0 && dieA + dieB + 2 == shown(DD6) + 2) return which ? dieB : dieA;
    int sum = shown(DD6) + 2, a = sum / 2, b = sum - a;   // after a restart: any pair that adds up
    if (b > 6) { b = 6; a = sum - 6; }
    return (which ? b : a) - 1;
  }

  void drawPlay(Gfx& g) const {
    char b[48];
    snprintf(b, sizeof b, "%d/%d", (int)mode + 1, (int)NMODES);
    plate(g, modeName(mode), b);
    if (!set.sound) dt(g, 100, 3, 1, kDIM, kFG, T("тихо", "mute"));
    drawStage(g);
    const Stats& s = st[mode];
    // result, big
    int px = 134;
    bool rolling = roll.active;
    if (rolling) ct(g, 186, 24, 3, kDIM, kBG, "...");
    else if (s.hn == 0) ct(g, 186, 24, 2, kDIM, kBG, T("брось!", "roll!"));
    else {
      int idx = s.hist[s.hn - 1];
      if (isFlip(mode)) {
        const char* nm = outName(mode, idx);
        int sz = tw(nm, 3) <= 104 ? 3 : 2;
        ct(g, 186, 24, sz, mode == YESNO ? (idx == 0 ? kGRN : kRED) : (idx == 0 ? kYEL : silver()), kBG, nm);
      } else {
        snprintf(b, sizeof b, "%d", faceValue(mode, idx));
        ct(g, 186, 22, 4, kFG, kBG, b);
        if (mode == DD6) { snprintf(b, sizeof b, "%d + %d", lastDie(0) + 1, lastDie(1) + 1); ct(g, 186, 55, 1, kDIM, kBG, b); }
      }
    }
    // numbers
    int y = isFlip(mode) ? 54 : 66;
    if (isFlip(mode)) {
      for (int i = 0; i < 2; i++) {
        snprintf(b, sizeof b, "%s %u", outName(mode, i), (unsigned)s.cnt[i]);
        dt(g, px, y, 1, i == 0 ? (mode == YESNO ? kGRN : kYEL) : (mode == YESNO ? kRED : silver()), kBG, b); y += 10;
      }
      snprintf(b, sizeof b, "%s %u", T("Всего", "Total"), (unsigned)s.total);
      dt(g, px, y, 1, kFG, kBG, b); y += 10;
    } else {
      snprintf(b, sizeof b, "%s %u", T("Бросков", "Rolls"), (unsigned)s.total);
      dt(g, px, y, 1, kFG, kBG, b); y += 10;
      float avg = s.total ? (float)s.sum / s.total : 0;
      snprintf(b, sizeof b, "%s %.1f", T("Среднее", "Average"), avg);
      dt(g, px, y, 1, kFG, kBG, b); y += 10;
    }
    if (s.streak > 0) {
      if (isFlip(mode)) snprintf(b, sizeof b, "%s %u: %s", T("Серия", "Streak"), (unsigned)s.streak, outLetter(mode, s.last));
      else snprintf(b, sizeof b, "%s %u x %d", T("Серия", "Streak"), (unsigned)s.streak, faceValue(mode, s.last));
      dt(g, px, y + 2, 1, kOR, kBG, b);
    }
    snprintf(b, sizeof b, "%s %u", T("Рекорд", "Best"), (unsigned)s.best);
    dt(g, px, y + 13, 1, kDIM, kBG, b);
    // history of the last 20, oldest to newest
    g.hline(0, 109, W, kDK);
    int cw = 12;
    int x0 = (W - HIST * cw) / 2;
    int start = HIST - s.hn;
    for (int i = 0; i < s.hn; i++) {
      int idx = s.hist[i]; bool newest = i == s.hn - 1;
      int x = x0 + (start + i) * cw;
      if (isFlip(mode)) {
        uint16_t col = mode == YESNO ? (idx == 0 ? kGRN : kRED) : (idx == 0 ? kYEL : silver());
        if (newest) g.fillRect(x - 1, 112, 8, 11, kDK);
        dt(g, x, 114, 1, col, newest ? kDK : kBG, outLetter(mode, idx));
      } else {
        snprintf(b, sizeof b, "%d", faceValue(mode, idx));
        if (newest) g.fillRect(x - 1, 112, tw(b, 1) + 1, 11, kDK);
        dt(g, x, 114, 1, newest ? kOR : ((mode == D20 || mode == DD6) && (i & 1) ? kCYN : kFG), newest ? kDK : kBG, b);
      }
    }
    if (s.hn == 0) ct(g, 120, 114, 1, kDIM, kBG, T("история: последние 20", "history: last 20"));
    hint(g, T("Enter бросок  встряхни  ,/ режим  ` меню", "Enter roll  shake  ,/ mode  ` menu"));
  }
};

}  // namespace cf
