// tapper application: tap handling, shop keys, menu, flying numbers, shake, sound events and drawing. Generic over
// gx::Gfx, so the same code runs on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace tp {
using namespace gx;

struct Input {
  int taps = 0;         // new presses of "tap" keys this frame: any key except 1-4 and Tab, Enter, Space, BtnA
  bool ok = false;      // Enter, Space or BtnA (menu: choose)
  bool up = false, down = false;
  bool menu = false;    // Tab
  int buy = 0;          // 1..4: buy upgrade 1..4
};

struct Tone { uint16_t hz, ms; };

struct Pop {
  float x = 0, y = 0, vx = 0, vy = 0, life = 0, max = 0;
  char s[12] = {0};
  uint16_t col = 0; uint8_t size = 1;
  bool alive = false;
};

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

struct App {
  enum Screen : uint8_t { PLAY, MENU, AWAY };
  Screen scr = PLAY;
  Game game;
  Settings set;
  int sel = 0; bool resetArmed = false;
  bool dirty = false;
  int64_t unixNow = 0, lastUnix = 0;
  uint64_t awayCoins = 0;
  uint32_t now = 0, visual = 1, saveMs = 0;
  bool started = false;
  // effects
  uint32_t pressMs = 0;           // button squash timer
  uint32_t shakeMs = 0; int shakeAmp = 0;
  uint32_t critMs = 0;            // flash after a critical hit
  uint32_t ringMs = 0;            // expanding ring after a tap
  uint32_t buyMs[NUP] = {0};      // flash of a bought upgrade row
  static constexpr int NPOP = 36;
  Pop pops[NPOP];
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(uint32_t (*src)(), const Saved* s, int64_t unixTime) {
    game.rng.src = src;
    visual = src() | 1;
    unixNow = unixTime;
    if (s && valid(*s)) {
      set = s->set;
      memcpy(game.up, s->up, NUP);
      game.coins = s->coins; game.total = s->total; game.taps = s->taps; game.crits = s->crits; game.bestCombo = s->bestCombo;
      lastUnix = s->lastUnix;
      if (unixTime > 1700000000 && lastUnix > 1700000000 && unixTime - lastUnix >= 60) {
        awayCoins = game.offline(unixTime - lastUnix);
        if (awayCoins > 0) { scr = AWAY; dirty = true; }
      }
    }
    lastUnix = unixTime;
  }
  Saved pack() const {
    Saved s; s.ver = 1; s.set = set;
    memcpy(s.up, game.up, NUP);
    s.bestCombo = game.bestCombo; s.coins = game.coins; s.total = game.total; s.taps = game.taps; s.crits = game.crits;
    s.lastUnix = unixNow;
    return s;
  }
  void resetAll() {
    Game g; g.rng = game.rng; game = g; memset(pops, 0, sizeof pops); dirty = true;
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

  // button geometry (left half of the screen)
  static constexpr int BX = 64, BY = 96, BRAD = 27;

  void spawn(float x, float y, float vx, float vy, float life, uint16_t col, int size, const char* s) {
    for (auto& p : pops) if (!p.alive) {
      p.alive = true; p.x = x; p.y = y; p.vx = vx; p.vy = vy; p.life = p.max = life; p.col = col; p.size = (uint8_t)size;
      snprintf(p.s, sizeof p.s, "%s", s); return;
    }
  }
  int livePops() const { int n = 0; for (auto& p : pops) if (p.alive && p.s[0]) n++; return n; }
  void sparks(int n, uint16_t c1, uint16_t c2, float speed) {
    for (int k = 0; k < n; k++) {
      float a = rnd() * 6.2832f, sp = speed * (0.4f + rnd());
      spawn(BX, BY - 4, cosf(a) * sp, sinf(a) * sp - 20, 0.35f + rnd() * 0.3f, k & 1 ? c1 : c2, 0, "");
    }
  }

  // ---- logic ----
  void update(const Input& in, uint32_t t) {
    uint32_t dtMs = started && t > now ? t - now : 0;
    if (dtMs > 1000) dtMs = 1000;
    started = true; now = t;
    float dt = dtMs / 1000.0f;
    auto dec = [&](uint32_t& v) { v = v > dtMs ? v - dtMs : 0; };
    dec(pressMs); dec(shakeMs); dec(critMs); dec(ringMs);
    for (auto& b : buyMs) dec(b);

    if (scr != AWAY || true) {
      int n = game.tick(dtMs);
      if (n > 0 && scr == PLAY) {   // auto taps: a small number and a quiet tick
        char b[12]; fmtNum(game.base(), b, sizeof b); char s[14]; snprintf(s, sizeof s, "+%s", b);
        if (livePops() < 8) spawn(BX - 18 + rnd() * 36, BY - 20, (rnd() - 0.5f) * 20, -34, 0.6f, kDIM, 1, s);
        tone(300 + game.autoRate() * 4, 6);
        pressMs = 50;
      }
    }
    for (auto& p : pops) if (p.alive) {
      p.x += p.vx * dt; p.y += p.vy * dt; p.vy += (p.s[0] ? 30 : 140) * dt; p.life -= dt;
      if (p.life <= 0 || p.y > H - 4 || p.x < 0 || p.x > W - 4) p.alive = false;
    }
    saveMs += dtMs;
    if (saveMs >= 10000) { saveMs = 0; dirty = true; }

    if (scr == AWAY) { if (in.taps || in.ok || in.menu) { scr = PLAY; tone(880, 50); } return; }
    if (scr == MENU) updMenu(in); else updPlay(in);
  }

  void doTap() {
    TapResult r = game.tap();
    pressMs = 90; ringMs = 220;
    int amp = 1 + r.combo / 14;
    if (r.crit) { amp += 3; critMs = 160; }
    shakeMs = 150; shakeAmp = amp;
    char b[12]; fmtNum(r.gain, b, sizeof b);
    char s[14]; snprintf(s, sizeof s, r.crit ? "+%s!" : "+%s", b);
    if (livePops() < 12) spawn(BX - 14 + rnd() * 28, BY - 18, (rnd() - 0.5f) * 60, -(34 + rnd() * 20), r.crit ? 0.8f : 0.55f, r.crit ? kYEL : kFG, r.crit ? 2 : 1, s);
    sparks(r.crit ? 12 : 3, kOR, r.crit ? kYEL : kFG, r.crit ? 90 : 55);
    int hz = 360 + r.combo * 18;
    if (r.crit) { tone(hz + 200, 25); tone(hz + 520, 45); } else tone(hz, 14);
    dirty = true;
  }
  void updPlay(const Input& in) {
    if (in.menu) { scr = MENU; sel = 0; resetArmed = false; return; }
    if (in.buy >= 1 && in.buy <= NUP) {
      int u = in.buy - 1;
      if (game.buy(u)) {
        buyMs[u] = 500; sparks(14, kGRN, kYEL, 80);
        tone(600, 30); tone(800, 30); tone(1100, 60);
        dirty = true;
      } else tone(160, 80);
    }
    int n = in.taps; if (n > 4) n = 4;
    for (int i = 0; i < n; i++) doTap();
  }
  void updMenu(const Input& in) {
    const int ROWS_M = 4;
    if (in.up) { sel = (sel + ROWS_M - 1) % ROWS_M; resetArmed = false; }
    if (in.down) { sel = (sel + 1) % ROWS_M; resetArmed = false; }
    if (in.menu) { scr = PLAY; resetArmed = false; return; }
    if (in.ok) {
      if (sel == 0) scr = PLAY;
      else if (sel == 1) { set.lang ^= 1; dirty = true; }
      else if (sel == 2) { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
      else if (!resetArmed) resetArmed = true;
      else { resetAll(); resetArmed = false; scr = PLAY; tone(300, 120); }
    }
  }

  // ---- text ----
  const char* upName(int u) const {
    switch (u) {
      case UP_POWER: return T("Сила тапа", "Tap power");
      case UP_AUTO: return T("Автотап", "Auto tap");
      case UP_MULT: return T("Множитель", "Multiplier");
      default: return T("Крит", "Crit");
    }
  }
  // current effect of an upgrade, short
  void upEffect(int u, char* o, int n) const {
    char t[16];
    switch (u) {
      case UP_POWER: fmtNum(game.base(), t, sizeof t); snprintf(o, n, "+%s", t); break;
      case UP_AUTO: snprintf(o, n, "%d/%s", game.autoRate(), T("с", "s")); break;
      case UP_MULT: fmtNum(1ull << game.up[UP_MULT], t, sizeof t); snprintf(o, n, "x%s", t); break;
      default: snprintf(o, n, "%d%%", game.critPct()); break;
    }
  }

  // ---- drawing ----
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
    int ox = 0, oy = 0;
    if (shakeMs && scr == PLAY) {
      uint32_t h = now * 2654435761u; int a = shakeAmp * (int)shakeMs / 150 + 1;
      ox = (int)((h >> 8) % (2 * a + 1)) - a; oy = (int)((h >> 18) % (2 * a + 1)) - a;
    }
    Shift s(g, ox, oy);
    drawPlay(s);
    if (scr == AWAY) drawAway(g);
  }

  void drawPlay(Gfx& g) const {
    char b[40], t[16];
    snprintf(b, sizeof b, "%s %u", T("тапов", "taps"), (unsigned)game.taps);
    plate(g, T("Тапалка", "TAPPER"), b);
    // counter
    fmtNum(game.coins, b, sizeof b);
    dt(g, 6, 18, 3, kFG, kBG, b);
    char e[16]; fmtNum(game.base(), t, sizeof t);
    snprintf(b, sizeof b, "+%s/%s", t, T("тап", "tap"));
    dt(g, 6, 44, 1, kOR, kBG, b);
    if (game.autoRate()) { fmtNum(game.perSecond(), t, sizeof t); snprintf(b, sizeof b, "+%s/%s", t, T("с", "s")); rt(g, 124, 44, 1, kCYN, kBG, b); }
    (void)e;
    // combo bar
    int cw = game.combo * 118 / COMBO_MAX;
    g.fillRect(6, 56, 118, 5, kDK);
    if (cw > 0) g.fillRect(6, 56, cw, 5, game.combo >= 30 ? kYEL : kOR);
    if (game.combo > 1) { snprintf(b, sizeof b, "x%d.%d", game.comboPct() / 100, game.comboPct() % 100 / 10); rt(g, 124, 63, 1, kOR, kBG, b); }
    // the button
    int r = BRAD - (pressMs ? 4 * (int)pressMs / 90 : 0);
    bool flash = critMs > 0;
    g.fillCircle(BX, BY + 3, r, kDK);                           // shadow
    g.fillCircle(BX, BY, r, flash ? kYEL : rgb(200, 100, 0));
    g.fillCircle(BX, BY, r - 3, flash ? rgb(255, 245, 160) : kOR);
    g.drawCircle(BX, BY, r - 8, flash ? kYEL : rgb(255, 185, 80));
    g.fillRect(BX - r / 2, BY - r + 6, r / 2, 2, rgb(255, 200, 120));   // glint
    ct(g, BX, BY - 8, 2, kBG, flash ? rgb(255, 245, 160) : kOR, T("ТАП", "TAP"));
    if (ringMs) { int rr = r + 2 + (220 - (int)ringMs) / 12; g.drawCircle(BX, BY, rr, kFG); }
    // shop
    for (int u = 0; u < NUP; u++) {
      int y = 17 + u * 27, x = 134, w = 104;
      bool can = game.canBuy(u), mx = game.maxed(u);
      bool flashRow = buyMs[u] > 0 && ((buyMs[u] / 80) & 1);
      g.fillRect(x, y, w, 25, flashRow ? kGRN : kDK);
      if (can) g.drawRect(x, y, w, 25, kOR);
      uint16_t key = can ? kBG : kDIM, keyBg = can ? kOR : kDK;
      g.fillRect(x + 1, y + 1, 11, 23, keyBg);
      snprintf(b, sizeof b, "%d", u + 1); dt(g, x + 4, y + 9, 1, key, keyBg, b);
      uint16_t fg = can ? kFG : kDIM, bg = flashRow ? kGRN : kDK;
      dt(g, x + 16, y + 3, 1, fg, bg, upName(u));
      snprintf(b, sizeof b, "%d", game.up[u]); rt(g, x + w - 3, y + 3, 1, kDIM, bg, b);
      upEffect(u, b, sizeof b); dt(g, x + 16, y + 14, 1, kCYN, bg, b);
      if (mx) rt(g, x + w - 3, y + 14, 1, kYEL, bg, "MAX");
      else { fmtNum(game.price(u), t, sizeof t); rt(g, x + w - 3, y + 14, 1, can ? kYEL : kDIM, bg, t); }
    }
    // flying numbers and sparks
    for (const auto& p : pops) if (p.alive) {
      if (p.s[0]) {
        uint16_t c = p.life < 0.2f * p.max ? kDIM : p.col;
        dt(g, (int)p.x - tw(p.s, p.size) / 2, (int)p.y, p.size, c, NOBG, p.s);
      } else g.fillRect((int)p.x, (int)p.y, 2, 2, p.col);
    }
    hint(g, T("Любая клавиша тап  1-4 купить  Tab", "Any key taps  1-4 buy  Tab menu"));
  }

  void drawAway(Gfx& g) const {
    g.fillRect(24, 26, 192, 78, kBG); g.drawRect(24, 26, 192, 78, kOR); g.drawRect(25, 27, 190, 76, kOR);
    ct(g, 120, 34, 1, kOR, kBG, T("С возвращением!", "Welcome back!"));
    ct(g, 120, 50, 1, kDIM, kBG, T("Автотап работал без тебя", "Auto tap kept working"));
    char b[24], t[16]; fmtNum(awayCoins, t, sizeof t); snprintf(b, sizeof b, "+%s", t);
    int w = tw(b, 2) + 16;
    coinIcon(g, 120 - w / 2 + 5, 74);
    dt(g, 120 - w / 2 + 16, 66, 2, kYEL, kBG, b);
    ct(g, 120, 92, 1, kDIM, kBG, "Enter");
  }

  void drawMenu(Gfx& g) const {
    plate(g, T("Тапалка", "TAPPER"), T("меню", "menu"));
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
    char b[48], t[16]; fmtNum(game.total, t, sizeof t);
    snprintf(b, sizeof b, "%s %s   %s %d", T("всего", "total"), t, T("комбо", "combo"), game.bestCombo);
    ct(g, 120, 96, 1, kDIM, kBG, b);
    hint(g, T("; . выбор  Enter ок  Tab назад", "; . move  Enter ok  Tab back"));
  }
};

}  // namespace tp
