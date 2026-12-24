// frogfarm application: board, cursor, pick-up/drop, buying, menu, popups, sound events and drawing. Generic over gx::Gfx,
// so the same code runs on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace ff {
using namespace gx;

struct Input {
  bool ok = false;      // Enter, Space or BtnA: pick up / drop / buy on an empty cell
  bool up = false, down = false, left = false, right = false;
  bool back = false;    // Del or `: put the frog back, then open the menu
  bool menu = false;    // Tab
  bool buy = false;     // B: buy a frog in the first free cell
};

struct Tone { uint16_t hz, ms; };

// A floating "+N" or a spark.
struct Pop {
  float x = 0, y = 0, vx = 0, vy = 0, life = 0;
  char s[12] = {0};
  uint16_t col = 0;
  bool alive = false;
};

struct App {
  enum Screen : uint8_t { PLAY, MENU, AWAY };
  Screen scr = PLAY;
  Farm farm;
  Settings set;
  int cur = 0, held = -1;
  int sel = 0; bool resetArmed = false;
  bool dirty = false;
  int64_t unixNow = 0, lastUnix = 0;
  uint64_t awayMilli = 0;                 // shown on the "welcome back" card
  uint32_t now = 0, visual = 1;
  bool started = false;
  uint32_t idleMs = 0;                    // time since the last key: shows the merge hint
  uint32_t saveMs = 0;
  int shownBest = 1;                      // highest level already announced by a toast
  uint64_t acc[NCELL] = {0};              // per-frog earnings for the floating numbers (display only)
  static constexpr int NPOP = 28;
  Pop pops[NPOP];
  char toast[40] = {0}; uint32_t toastMs = 0;
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(uint32_t (*src)(), const Saved* s, int64_t unixTime) {
    visual = (src ? src() : 7) | 1;
    unixNow = unixTime;
    if (s && valid(*s)) {
      set = s->set;
      memcpy(farm.cell, s->cell, NCELL);
      farm.best = s->best; farm.bought = s->bought; farm.merges = s->merges; farm.milli = s->milli;
      lastUnix = s->lastUnix; shownBest = farm.best;
      if (unixTime > 1700000000 && lastUnix > 1700000000 && unixTime - lastUnix >= 60) {
        awayMilli = farm.offline(unixTime - lastUnix);
        if (awayMilli >= MILLI) { scr = AWAY; dirty = true; }
      }
    } else {
      farm.milli = 20 * MILLI; farm.cell[7] = 1; farm.best = 1; farm.bought = 1;   // a first frog and a few coins
      cur = 7; dirty = true;
    }
    lastUnix = unixTime;
  }
  Saved pack() const {
    Saved s; s.ver = 1; s.set = set;
    memcpy(s.cell, farm.cell, NCELL);
    s.best = farm.best; s.bought = farm.bought; s.merges = farm.merges; s.milli = farm.milli;
    s.lastUnix = unixNow;
    return s;
  }
  void resetFarm() {
    Farm f; f.milli = 20 * MILLI; f.cell[7] = 1; f.best = 1; f.bought = 1;
    farm = f; held = -1; cur = 7; memset(acc, 0, sizeof acc); dirty = true;
  }

  // ---- sound ----
  void tone(int hz, int ms) { if (set.sound && ((qt + 1) & 15) != qh) { q[qt] = {(uint16_t)hz, (uint16_t)ms}; qt = (qt + 1) & 15; } }
  bool takeTone(uint32_t t, int& hz, int& ms) {
    if (qh == qt || t < noteEnd) return false;
    hz = q[qh].hz; ms = q[qh].ms; noteEnd = t + ms + 6; qh = (qh + 1) & 15;
    return true;
  }

  uint32_t vis() { visual ^= visual << 13; visual ^= visual >> 17; visual ^= visual << 5; return visual; }
  float rnd() { return (vis() & 0xFFFF) / 65535.0f; }

  // ---- geometry ----
  static constexpr int CW = 30, CH = 26, GX = 2, GY = 17;
  static int cellX(int i) { return GX + (i % COLS) * CW; }
  static int cellY(int i) { return GY + (i / COLS) * CH; }

  void spawn(float x, float y, float vx, float vy, float life, uint16_t col, const char* s) {
    for (auto& p : pops) if (!p.alive) {
      p.alive = true; p.x = x; p.y = y; p.vx = vx; p.vy = vy; p.life = life; p.col = col;
      snprintf(p.s, sizeof p.s, "%s", s); return;
    }
  }
  void burst(int i, uint16_t col) {
    float cx = cellX(i) + CW / 2, cy = cellY(i) + CH / 2;
    for (int k = 0; k < 12; k++) {
      float a = k * 0.5236f + rnd() * 0.4f, sp = 25 + rnd() * 45;
      spawn(cx, cy, cosf(a) * sp, sinf(a) * sp - 10, 0.5f + rnd() * 0.3f, k & 1 ? kYEL : col, "");
    }
  }
  int livePops() const { int n = 0; for (auto& p : pops) if (p.alive && p.s[0]) n++; return n; }
  void setToast(const char* s, uint32_t t) { snprintf(toast, sizeof toast, "%s", s); toastMs = t; }

  // ---- names ----
  const char* name(int lv) const {
    static const char* ru[] = {"", "Головастик", "Лягушонок", "Квакша", "Жаба", "Прудовая", "Бык-лягва", "Ядовитая", "Золотая", "Королевская", "Волшебная", "Космическая", "Лягодракон"};
    static const char* en[] = {"", "Tadpole", "Froglet", "Tree frog", "Toad", "Pond frog", "Bullfrog", "Poison frog", "Golden frog", "Royal frog", "Wizard frog", "Space frog", "Frogdragon"};
    if (lv < 1 || lv > MAXLV) return "";
    return set.lang == 0 ? ru[lv] : en[lv];
  }

  // ---- logic ----
  void update(const Input& in, uint32_t t) {
    uint32_t dtMs = started && t > now ? t - now : 0;
    started = true;
    if (dtMs > 1000) dtMs = 1000;
    now = t;
    float dt = dtMs / 1000.0f;
    bool any = in.ok || in.up || in.down || in.left || in.right || in.back || in.menu || in.buy;
    if (any) idleMs = 0; else idleMs += dtMs;
    if (toastMs) toastMs = toastMs > dtMs ? toastMs - dtMs : 0;

    if (scr == PLAY || scr == MENU) {   // coins keep coming while the menu is open
      farm.tick(dtMs);
      for (int i = 0; i < NCELL; i++) if (farm.cell[i]) {
        uint64_t inc = incomeMilli(farm.cell[i]);
        acc[i] += inc * dtMs / 1000;
        uint64_t th = inc * 4; if (th < MILLI) th = MILLI;
        if (acc[i] >= th && livePops() < 7) {
          char b[12]; fmtNum(acc[i] / MILLI, b, sizeof b); char s[14]; snprintf(s, sizeof s, "+%s", b);
          spawn(cellX(i) + CW / 2 - 6, cellY(i) + 6, 0, -16, 0.9f, kYEL, s);
          acc[i] = 0;
        }
      }
      saveMs += dtMs;
      if (saveMs >= 15000) { saveMs = 0; dirty = true; }
    }
    for (auto& p : pops) if (p.alive) {
      p.x += p.vx * dt; p.y += p.vy * dt; p.vy += p.s[0] ? 0 : 60 * dt; p.life -= dt;
      if (p.life <= 0) p.alive = false;
    }
    if (scr == AWAY) { if (in.ok || in.back || in.menu) { scr = PLAY; tone(880, 50); } return; }
    if (scr == MENU) updMenu(in); else updPlay(in);
  }

  void updPlay(const Input& in) {
    int c = cur % COLS, r = cur / COLS;
    if (in.left && c > 0) c--; else if (in.left) c = COLS - 1;
    if (in.right && c < COLS - 1) c++; else if (in.right) c = 0;
    if (in.up && r > 0) r--; else if (in.up) r = ROWS - 1;
    if (in.down && r < ROWS - 1) r++; else if (in.down) r = 0;
    if (in.left || in.right || in.up || in.down) { cur = r * COLS + c; tone(held >= 0 ? 700 : 520, 8); }
    if (in.menu) { held = -1; scr = MENU; sel = 0; resetArmed = false; return; }
    if (in.back) { if (held >= 0) held = -1; else { scr = MENU; sel = 0; resetArmed = false; } return; }
    if (in.buy) {
      int at = !farm.cell[cur] ? cur : farm.firstEmpty();
      doBuy(at);
    }
    if (in.ok) {
      if (held < 0) {
        if (farm.cell[cur]) { held = cur; tone(784, 20); }
        else doBuy(cur);
      } else if (held == cur) { held = -1; tone(440, 20); }
      else {
        int lv = farm.cell[held];
        Drop d = farm.drop(held, cur);
        if (d == D_MERGED) {
          int nl = farm.cell[cur];
          burst(cur, kOR);
          for (int k = 0; k < 4; k++) tone(523 + 110 * k + 40 * nl, 45);
          dirty = true;
          if (nl == farm.best && nl > lv && nl > 1 && isNewBest(nl)) { char b[40]; snprintf(b, sizeof b, "%s!", name(nl)); setToast(b, 2200); }
        } else if (d == D_MOVED || d == D_SWAPPED) { tone(600, 25); dirty = true; }
        held = -1;
      }
    }
  }
  bool isNewBest(int nl) { if (nl > shownBest) { shownBest = nl; return true; } return false; }
  void doBuy(int at) {
    if (at >= 0 && farm.buy(at)) { tone(660, 35); tone(990, 55); burst(at, kGRN); dirty = true; }
    else tone(180, 70);
  }
  void updMenu(const Input& in) {
    const int ROWS_M = 4;
    if (in.up) { sel = (sel + ROWS_M - 1) % ROWS_M; resetArmed = false; }
    if (in.down) { sel = (sel + 1) % ROWS_M; resetArmed = false; }
    if (in.back || in.menu) { scr = PLAY; resetArmed = false; return; }
    if (in.ok) {
      if (sel == 0) scr = PLAY;
      else if (sel == 1) { set.lang ^= 1; dirty = true; }
      else if (sel == 2) { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
      else if (!resetArmed) resetArmed = true;
      else { resetFarm(); resetArmed = false; scr = PLAY; tone(300, 120); }
    }
  }

  // ---- drawing ----
  struct Rgb { uint8_t r, g, b; };
  static uint16_t C(Rgb c) { return rgb(c.r, c.g, c.b); }
  static uint16_t mix(Rgb c, int pct) {   // pct < 100 darkens, > 100 lightens
    auto f = [&](int v) { int x = pct <= 100 ? v * pct / 100 : v + (255 - v) * (pct - 100) / 100; return x > 255 ? 255 : x; };
    return rgb(f(c.r), f(c.g), f(c.b));
  }
  static Rgb bodyOf(int lv) {
    static const Rgb t[] = {{0, 0, 0}, {110, 175, 70}, {80, 200, 80}, {170, 230, 60}, {160, 115, 65}, {40, 175, 165}, {35, 135, 55},
                            {50, 110, 235}, {255, 205, 40}, {255, 215, 70}, {150, 85, 215}, {90, 220, 240}, {255, 95, 130}};
    return t[lv];
  }

  void drawFrog(Gfx& g, int cx, int cy, int lv, int bob, bool lift) const {
    cy += bob;
    Rgb bc = bodyOf(lv);
    uint16_t b = C(bc), d = mix(bc, 55), bl = mix(bc, 150);
    if (lift) g.fillRect(cx - 9, cy + 11, 18, 2, kDK);
    if (lv == 1) {                                           // tadpole: round head and a tail
      g.fillTri(cx + 2, cy - 1, cx + 2, cy + 7, cx + 14, cy + 3, d);
      g.fillCircle(cx - 3, cy + 3, 8, b);
      g.fillCircle(cx - 3, cy + 6, 4, bl);
      g.fillCircle(cx - 6, cy, 3, kFG); g.fillRect(cx - 7, cy, 2, 2, kBG);
      return;
    }
    int R = lv >= 6 ? 10 : 9;
    if (lv == 12) {                                          // wings first, behind the body
      g.fillTri(cx - 8, cy, cx - 17, cy - 10, cx - 9, cy + 6, kMAG);
      g.fillTri(cx + 8, cy, cx + 17, cy - 10, cx + 9, cy + 6, kMAG);
    }
    g.fillRect(cx - R - 3, cy + 6, 7, 4, d); g.fillRect(cx + R - 4, cy + 6, 7, 4, d);   // feet
    g.fillCircle(cx, cy + 2, R, b);
    g.fillCircle(cx, cy + 5, R - 4, bl);                     // belly
    g.fillCircle(cx - 5, cy - 6, 4, b); g.fillCircle(cx + 5, cy - 6, 4, b);              // eye bumps
    g.fillCircle(cx - 5, cy - 6, 2, kFG); g.fillCircle(cx + 5, cy - 6, 2, kFG);
    g.fillRect(cx - 5, cy - 6, 2, 2, kBG); g.fillRect(cx + 4, cy - 6, 2, 2, kBG);
    g.line(cx - 4, cy + 1, cx + 4, cy + 1, d);               // mouth
    g.fillRect(cx - 5, cy, 1, 1, d); g.fillRect(cx + 5, cy, 1, 1, d);
    switch (lv) {
      case 3: g.fillRect(cx - 6, cy + 4, 2, 2, d); g.fillRect(cx + 5, cy + 4, 2, 2, d); g.fillRect(cx - 1, cy + 8, 2, 2, d); break;
      case 4: for (int k = 0; k < 5; k++) g.fillRect(cx - 7 + k * 3 + (k & 1), cy + 4 + (k % 3) * 2, 2, 2, d); break;
      case 5: g.fillCircle(cx, cy - 11, 2, kMAG); g.fillRect(cx - 4, cy - 10, 8, 1, kGRN); break;   // flower on the head
      case 6: g.fillCircle(cx, cy + 4, 3, kYEL); break;                                              // throat bubble
      case 7: g.fillCircle(cx - 5, cy + 4, 1, kOR); g.fillCircle(cx + 5, cy + 3, 1, kOR); g.fillCircle(cx, cy + 8, 1, kOR); g.fillCircle(cx + 6, cy + 7, 1, kOR); break;
      case 8: g.fillRect(cx - 13, cy - 8, 3, 1, kFG); g.fillRect(cx - 12, cy - 9, 1, 3, kFG); g.fillRect(cx + 11, cy - 3, 3, 1, kFG); g.fillRect(cx + 12, cy - 4, 1, 3, kFG); break;
      case 9: case 12: {                                                                            // crown
        g.fillRect(cx - 5, cy - 11, 11, 3, kYEL);
        g.fillTri(cx - 5, cy - 11, cx - 3, cy - 15, cx - 1, cy - 11, kYEL);
        g.fillTri(cx - 2, cy - 11, cx, cy - 16, cx + 2, cy - 11, kYEL);
        g.fillTri(cx + 1, cy - 11, cx + 3, cy - 15, cx + 5, cy - 11, kYEL);
        g.fillRect(cx, cy - 10, 1, 1, kRED);
        break; }
      case 10:                                                                                       // wizard hat with a star
        g.fillRect(cx - 8, cy - 10, 16, 2, kPUR);
        g.fillTri(cx - 6, cy - 10, cx + 6, cy - 10, cx + 2, cy - 21, rgb(90, 40, 150));
        g.fillRect(cx + 1, cy - 16, 2, 2, kYEL);
        break;
      case 11: g.drawCircle(cx, cy - 1, 13, kCYN); g.fillRect(cx - 9, cy - 8, 3, 1, kFG); g.fillRect(cx - 10, cy - 7, 1, 3, kFG); break;   // helmet
      default: break;
    }
  }

  void plate(Gfx& g, const char* left, const char* right) const {
    g.fillRect(0, 0, W, 14, kFG);
    dt(g, 4, 3, 1, kBG, kFG, left);
    rt(g, W - 4, 3, 1, kBG, kFG, right);
  }
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 125, W, 10, kBG); ct(g, 120, 126, 1, kDIM, kBG, s); }

  static void coinIcon(Gfx& g, int x, int y) { g.fillCircle(x, y, 5, kYEL); g.drawCircle(x, y, 5, kOR); g.fillRect(x - 1, y - 3, 2, 6, kOR); }

  void draw(Gfx& g) const {
    g.clear(kBG);
    if (scr == MENU) { drawMenu(g); return; }
    drawPlay(g);
    if (scr == AWAY) drawAway(g);
  }

  void drawPlay(Gfx& g) const {
    char b[40];
    snprintf(b, sizeof b, "%d/%d", farm.count(), NCELL);
    plate(g, T("Ферма лягушек", "FROG FARM"), b);
    int ha = -1, hb = -1;
    bool hintPair = scr == PLAY && held < 0 && idleMs > 4000 && farm.findPair(ha, hb);
    for (int i = 0; i < NCELL; i++) {
      int x = cellX(i), y = cellY(i);
      bool isHeld = i == held;
      g.fillRect(x + 1, y + 1, CW - 2, CH - 2, isHeld ? rgb(70, 45, 10) : kDK);
      bool target = held >= 0 && i != held && farm.canMerge(held, i);
      if (target) g.drawRect(x + 1, y + 1, CW - 2, CH - 2, kGRN);
      if (hintPair && ((((now / 500) & 1) == 0)) && (i == ha || i == hb)) g.drawRect(x + 1, y + 1, CW - 2, CH - 2, kYEL);
      int lv = farm.cell[i];
      if (lv) {
        int bob = (int)(sinf(now / 380.0f + i * 1.7f) * 1.3f + 0.5f);
        drawFrog(g, x + CW / 2, y + CH / 2 + 2, lv, isHeld ? -3 : bob, isHeld);
        snprintf(b, sizeof b, "%d", lv);
        dt(g, x + CW - 2 - 6 * (lv > 9 ? 2 : 1), y + CH - 9, 1, kDIM, NOBG, b);
      }
    }
    // cursor
    {
      int x = cellX(cur), y = cellY(cur);
      uint16_t col = held >= 0 ? kYEL : kOR;
      g.drawRect(x, y, CW, CH, col); g.drawRect(x + 1, y + 1, CW - 2, CH - 2, col);
    }
    // right panel
    int px = 158;
    coinIcon(g, px + 5, 24);
    fmtNum(farm.coins(), b, sizeof b);
    dt(g, px + 14, 17, 2, kFG, kBG, b);
    uint64_t inc = farm.income();
    if (inc < 10000) snprintf(b, sizeof b, "+%u.%u/%s", (unsigned)(inc / 1000), (unsigned)(inc % 1000 / 100), T("с", "s"));
    else { char t[16]; fmtNum(inc / 1000, t, sizeof t); snprintf(b, sizeof b, "+%s/%s", t, T("с", "s")); }
    dt(g, px, 36, 1, kOR, kBG, b);
    // buy button
    bool can = farm.canBuy();
    g.fillRect(px, 48, 80, 24, can ? kOR : kDK);
    char pr[16]; fmtNum(farm.price(), pr, sizeof pr);
    dt(g, px + 4, 51, 1, can ? kBG : kDIM, can ? kOR : kDK, T("B  Купить", "B  Buy"));
    coinIcon(g, px + 9, 65);
    dt(g, px + 18, 61, 1, can ? kBG : kFG, can ? kOR : kDK, pr);
    // frog under the cursor
    int lv = farm.cell[cur];
    if (lv) {
      dt(g, px, 78, 1, kFG, kBG, name(lv));
      char v[16]; uint64_t m = incomeMilli(lv);
      if (m < 10000) snprintf(v, sizeof v, "%u.%u", (unsigned)(m / 1000), (unsigned)(m % 1000 / 100)); else fmtNum(m / 1000, v, sizeof v);
      snprintf(b, sizeof b, "%s %d +%s/%s", T("Ур", "Lv"), lv, v, T("с", "s"));
      dt(g, px, 89, 1, kDIM, kBG, b);
      if (lv < MAXLV) { snprintf(b, sizeof b, "2 = %s %d", T("ур.", "Lv"), lv + 1); dt(g, px, 100, 1, kGRN, kBG, b); }
    } else {
      dt(g, px, 78, 1, kDIM, kBG, T("пусто", "empty"));
    }
    snprintf(b, sizeof b, "%s %d", T("рекорд ур.", "best lv"), farm.best);
    dt(g, px, 112, 1, kDIM, kBG, b);
    // popups
    for (const auto& p : pops) if (p.alive) {
      if (p.s[0]) dt(g, (int)p.x, (int)p.y, 1, p.col, NOBG, p.s);
      else g.fillRect((int)p.x, (int)p.y, 2, 2, p.col);
    }
    if (toastMs) {
      int w = tw(toast, 1) + 12;
      g.fillRect(120 - w / 2, 54, w, 20, kOR);
      ct(g, 120, 60, 1, kBG, kOR, toast);
    }
    hint(g, held >= 0 ? T("Enter положить  Del отмена", "Enter drop  Del cancel") : T("Enter взять  B купить  Tab меню", "Enter pick  B buy  Tab menu"));
  }

  void drawAway(Gfx& g) const {
    g.fillRect(24, 26, 192, 78, kBG); g.drawRect(24, 26, 192, 78, kOR); g.drawRect(25, 27, 190, 76, kOR);
    ct(g, 120, 34, 1, kOR, kBG, T("С возвращением!", "Welcome back!"));
    ct(g, 120, 50, 1, kDIM, kBG, T("Лягушки работали без тебя", "Your frogs kept earning"));
    char b[24], t[16]; fmtNum(awayMilli / MILLI, t, sizeof t); snprintf(b, sizeof b, "+%s", t);
    int w = tw(b, 2) + 16;
    coinIcon(g, 120 - w / 2 + 5, 74);
    dt(g, 120 - w / 2 + 16, 66, 2, kYEL, kBG, b);
    ct(g, 120, 92, 1, kDIM, kBG, T("Enter", "Enter"));
  }

  void drawMenu(Gfx& g) const {
    plate(g, T("Ферма лягушек", "FROG FARM"), T("меню", "menu"));
    for (int i = 0; i < 4; i++) {
      int y = 22 + i * 16;
      bool on = i == sel;
      if (on) g.fillRect(2, y - 2, W - 4, 14, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      const char* label = ""; const char* val = "";
      switch (i) {
        case 0: label = T("Продолжить", "Resume"); break;
        case 1: label = T("Язык", "Language"); val = set.lang == 0 ? "RU" : "EN"; break;
        case 2: label = T("Звук", "Sound"); val = set.sound ? T("вкл", "on") : T("выкл", "off"); break;
        default: label = resetArmed ? T("Сброс: Enter ещё раз", "Reset: Enter again") : T("Начать заново", "Start over");
      }
      dt(g, 8, y + 1, 1, fg, bg, label);
      if (val[0]) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, val);
    }
    char b[48];
    snprintf(b, sizeof b, "%s %u   %s %d", T("слияний", "merges"), (unsigned)farm.merges, T("рекорд ур.", "best lv"), farm.best);
    ct(g, 120, 96, 1, kDIM, kBG, b);
    hint(g, T("; . выбор  Enter ок  Tab назад", "; . move  Enter ok  Tab back"));
  }
};

}  // namespace ff
