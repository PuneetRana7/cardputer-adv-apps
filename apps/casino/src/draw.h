// Drawing for the casino (generic over gx::Gfx, so the same code runs on the device and in the host screenshot tool).
#pragma once
#include <stdio.h>
#include <math.h>
#include "gfx.h"
#include "text.h"
#include "app.h"

namespace cs {
using namespace gx;

inline const char* tr(const App& a, const char* en, const char* ru) { return a.lang ? ru : en; }
inline void T(Gfx& g, int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) { tx::txt(g, x, y, size, fg, bg, s); }
inline void TC(Gfx& g, int cx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { tx::ctx(g, cx, y, size, fg, bg, s); }
inline void TR(Gfx& g, int rx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { tx::rtx(g, rx, y, size, fg, bg, s); }

constexpr uint16_t kGREY = rgb(150, 150, 146), kFELT = rgb(10, 70, 40), kDRED = rgb(150, 30, 30);

inline const char* gameName(const App& a, int i) {
  static const char* en[] = {"Slots", "Roulette", "Blackjack", "Dice", "Wheel of fortune", "Higher / lower", "Scratch card", "Statistics"};
  static const char* ru[] = {"Слоты", "Рулетка", "Блэкджек", "Кости", "Колесо фортуны", "Выше / ниже", "Скретч-карта", "Статистика"};
  return a.lang ? ru[i] : en[i];
}
inline const char* gameShort(const App& a, int i) {
  static const char* en[] = {"Slots", "Roulette", "Blackjack", "Dice", "Fortune", "Hi-Lo", "Scratch", "Stats"};
  static const char* ru[] = {"Слоты", "Рулетка", "Блэкджек", "Кости", "Колесо", "Выше/ниже", "Скретч", "Итоги"};
  return a.lang ? ru[i] : en[i];
}

// ------------------------------------------------------------ common
inline void hud(Gfx& g, const App& a, const char* title, bool showBet) {
  char b[40];
  g.fillRect(0, 0, W, 14, kFG);
  T(g, 4, 3, 1, kBG, kFG, title);
  if (!a.sound) T(g, 62, 3, 1, kDIM, kFG, "mute");
  if (showBet) {
    snprintf(b, sizeof b, "%s %d", tr(a, "BET", "Ставка"), a.w.bet);
    T(g, 92, 3, 1, kDRED, kFG, b);
  }
  snprintf(b, sizeof b, "%s %u", tr(a, "COINS", "Монет"), (unsigned)a.w.coins);
  TR(g, W - 4, 3, 1, kBG, kFG, b);
}
inline void hint(Gfx& g, const char* s, uint16_t col = kDIM) { g.fillRect(0, 125, W, 10, kBG); TC(g, 120, 126, 1, col, kBG, s); }
inline bool broke(const App& a) { return a.w.coins == 0 && !a.busy(); }
// bottom hint for the games: the bankrupt message takes over
inline void gameHint(Gfx& g, const App& a, const char* normal) {
  if (broke(a)) {
    if (a.bonusReady()) hint(g, tr(a, "OUT OF COINS - ENTER: BONUS +100", "Монет нет - Enter: бонус +100"), kOR);
    else hint(g, tr(a, "OUT OF COINS - BONUS TOMORROW", "Монет нет - бонус завтра"), kOR);
  } else hint(g, normal);
}

inline void suit(Gfx& g, int s, int cx, int cy, int r) {
  uint16_t red = kRED, blk = rgb(30, 30, 30);
  switch (s) {
    case 0:  // heart
      g.fillCircle(cx - r / 2, cy - r / 3, (r + 1) / 2 + (r > 5), red); g.fillCircle(cx + r / 2, cy - r / 3, (r + 1) / 2 + (r > 5), red);
      g.fillTri(cx - r, cy - r / 6, cx + r, cy - r / 6, cx, cy + r, red); break;
    case 1:  // diamond
      g.fillTri(cx, cy - r, cx - (r * 2) / 3, cy, cx + (r * 2) / 3, cy, red); g.fillTri(cx, cy + r, cx - (r * 2) / 3, cy, cx + (r * 2) / 3, cy, red); break;
    case 2:  // spade
      g.fillTri(cx, cy - r, cx - r, cy + r / 4, cx + r, cy + r / 4, blk);
      g.fillCircle(cx - r / 2, cy + r / 6, (r + 1) / 2, blk); g.fillCircle(cx + r / 2, cy + r / 6, (r + 1) / 2, blk);
      g.fillTri(cx, cy, cx - r / 2, cy + r, cx + r / 2, cy + r, blk); break;
    default:  // club
      g.fillCircle(cx, cy - r / 2, (r + 1) / 2, blk); g.fillCircle(cx - r / 2, cy + r / 4, (r + 1) / 2, blk); g.fillCircle(cx + r / 2, cy + r / 4, (r + 1) / 2, blk);
      g.fillTri(cx, cy, cx - r / 2, cy + r, cx + r / 2, cy + r, blk); break;
  }
}
inline const char* rankStr(int r, char* b) {
  static const char* nm[] = {"", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
  snprintf(b, 4, "%s", nm[r < 1 ? 1 : (r > 13 ? 13 : r)]); return b;
}
inline void card(Gfx& g, int x, int y, int w, int h, int rank, int s, bool faceDown) {
  if (faceDown) {
    g.fillRect(x, y, w, h, kBL); g.drawRect(x, y, w, h, kFG); g.drawRect(x + 3, y + 3, w - 6, h - 6, rgb(140, 180, 230));
    for (int i = 6; i < w - 6; i += 4) g.vline(x + i, y + 4, h - 8, rgb(90, 140, 200));
    return;
  }
  char b[4]; rankStr(rank, b);
  uint16_t ink = (s == 0 || s == 1) ? kRED : rgb(30, 30, 30);
  g.fillRect(x, y, w, h, kFG); g.drawRect(x, y, w, h, kDIM);
  T(g, x + 3, y + 3, w > 40 ? 2 : 1, ink, kFG, b);
  suit(g, s, x + w / 2, y + h / 2 + (w > 40 ? 8 : 4), w > 40 ? 11 : 5);
}

// ------------------------------------------------------------ menu and statistics
inline void drawMenu(Gfx& g, const App& a) {
  g.clear(kBG);
  hud(g, a, "CASINO", false);
  static const char* en[] = {"up to x500", "up to x36", "3:2", "x2", "up to x8", "x1.02 - x12", "up to x100", ""};
  static const char* ru[] = {"до x500", "до x36", "3:2", "x2", "до x8", "x1.02 - x12", "до x100", ""};
  for (int i = 0; i < NMENU; i++) {
    int y = 17 + i * 13;
    bool sel = i == a.cur;
    uint16_t fg = sel ? kBG : kFG, sub = sel ? kBG : kDIM;
    if (sel) g.fillRect(4, y - 2, W - 8, 12, kOR);
    char n[4]; snprintf(n, sizeof n, "%d", i + 1);
    T(g, 10, y, 1, sub, sel ? kOR : kBG, n);
    T(g, 26, y, 1, fg, sel ? kOR : kBG, gameName(a, i));
    TR(g, W - 10, y, 1, sub, sel ? kOR : kBG, a.lang ? ru[i] : en[i]);
  }
  hint(g, tr(a, ";/. select  ENTER play  L ru  M sound", ";/. выбор  Enter играть  L язык  M звук"));
}

inline void drawStats(Gfx& g, const App& a) {
  g.clear(kBG);
  hud(g, a, gameShort(a, G_SCRATCH + 1), false);
  struct Row { const char* en; const char* ru; uint32_t v; uint16_t col; } rows[] = {
    {"Balance", "Баланс", a.w.coins, kFG}, {"Peak balance", "Максимум баланса", a.w.peak, kYEL},
    {"Biggest win", "Крупнейший выигрыш", a.w.bigWin, kOR}, {"Rounds played", "Сыграно раундов", a.w.rounds, kFG},
    {"Bonuses taken", "Бонусов получено", a.w.bonuses, kDIM}};
  for (int i = 0; i < 5; i++) {
    int y = 24 + i * 19; char b[16]; snprintf(b, sizeof b, "%u", (unsigned)rows[i].v);
    T(g, 12, y, 1, kDIM, kBG, a.lang ? rows[i].ru : rows[i].en);
    TR(g, W - 12, y - 3, 2, rows[i].col, kBG, b);
    g.hline(12, y + 11, W - 24, kDK);
  }
  hint(g, tr(a, "ENTER / DEL back  L ru  M sound", "Enter / Del назад  L язык  M звук"));
}

// ------------------------------------------------------------ slots
constexpr int CELL_H = 30, REEL_W = 44, REEL_X0 = 18, WIN_Y = 20, WIN_H = 3 * CELL_H;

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
    float off = (k - frac);
    int cy = WIN_Y + CELL_H + CELL_H / 2 + (int)lroundf(off * CELL_H);
    if (cy < WIN_Y - CELL_H || cy > WIN_Y + WIN_H + CELL_H) continue;
    int si = ((base + k) % STRIP + STRIP) % STRIP;
    drawSym(g, (Sym)STRIPS[si], x + REEL_W / 2, cy);
  }
}
inline void drawSlots(Gfx& g, const App& a) {
  const Slots& m = a.slots;
  g.clear(kBG);
  for (int i = 0; i < 3; i++) drawReel(g, i, m.pos[i]);
  g.fillRect(0, 14, 170, WIN_Y - 14, kBG);
  g.fillRect(0, WIN_Y + WIN_H, 170, 125 - (WIN_Y + WIN_H), kBG);
  for (int i = 0; i < 3; i++) g.drawRect(REEL_X0 + i * (REEL_W + 3) - 1, WIN_Y - 1, REEL_W + 2, WIN_H + 2, kDIM);
  int midY = WIN_Y + CELL_H + CELL_H / 2;
  g.fillTri(REEL_X0 - 8, midY - 4, REEL_X0 - 8, midY + 4, REEL_X0 - 2, midY, kOR);
  int x1 = REEL_X0 + 3 * REEL_W + 6 + 2;
  g.fillTri(x1 + 6, midY - 4, x1 + 6, midY + 4, x1, midY, kOR);
  if (m.st == Slots::IDLE && m.out.hit && m.lastWin && ((int)(m.flash * 4) & 1) == 0) {
    for (int l = 0; l < NLINES; l++) if (m.out.hit & (1 << l)) {
      int px[3], py[3];
      for (int r = 0; r < 3; r++) { px[r] = REEL_X0 + r * (REEL_W + 3) + REEL_W / 2; py[r] = WIN_Y + LINES[l][r] * CELL_H + CELL_H / 2; }
      for (int d = 0; d < 2; d++) {
        g.line(px[0] - 20, py[0] + d, px[0], py[0] + d, kOR); g.line(px[0], py[0] + d, px[1], py[1] + d, kOR);
        g.line(px[1], py[1] + d, px[2], py[2] + d, kOR); g.line(px[2], py[2] + d, px[2] + 20, py[2] + d, kOR);
      }
    }
  }
  int px = 178; char b[32];
  T(g, px, 20, 1, kDIM, kBG, tr(a, "WIN", "Выигрыш"));
  snprintf(b, sizeof b, "%u", (unsigned)m.lastWin);
  T(g, px, 32, 2, m.lastWin ? kOR : kDIM, kBG, b);
  T(g, px, 56, 1, kDIM, kBG, tr(a, "5 lines", "5 линий"));
  if (m.st == Slots::IDLE && m.out.jackpot && m.lastWin && ((int)(m.flash * 3) & 1) == 0) g.fillRect(px - 2, 94, 62, 14, kRED);
  if (m.st == Slots::IDLE && m.out.jackpot && m.lastWin) T(g, px + 1, 97, 1, kFG, NOBG, "JACKPOT!");
  else { snprintf(b, sizeof b, "777 x%d", JACKPOT_MULT); T(g, px, 97, 1, kDIM, kBG, b); }
  hud(g, a, gameShort(a, G_SLOTS), true);
  gameHint(g, a, tr(a, "ENTER spin  [ ] bet  DEL menu", "Enter крутить  [ ] ставка  Del меню"));
}

// ------------------------------------------------------------ roulette
inline uint16_t rouColor(int n) { return n == 0 ? rgb(20, 130, 60) : (isRed(n) ? kDRED : rgb(36, 36, 36)); }
inline void drawRoulette(Gfx& g, const App& a) {
  const Roulette& r = a.roul;
  g.clear(kBG);
  hud(g, a, gameShort(a, G_ROULETTE), true);
  // bet kinds
  char nb[12]; snprintf(nb, sizeof nb, "# %d", r.num);
  const char* nm[NRKIND] = {nb, tr(a, "RED", "красное"), tr(a, "BLACK", "чёрное"), tr(a, "EVEN", "чёт"), tr(a, "ODD", "нечёт")};
  int x = 6;
  for (int k = 0; k < NRKIND; k++) {
    int w = tx::twd(nm[k], 1) + 10;
    bool sel = k == r.kind;
    uint16_t bg = sel ? kOR : kDK;
    if (k == R_RED) bg = sel ? kRED : kDRED;
    g.fillRect(x, 18, w, 13, bg);
    if (sel) g.drawRect(x - 1, 17, w + 2, 15, kFG);
    T(g, x + 5, 21, 1, sel ? kBG : kGREY, bg, nm[k]);
    if (k == R_RED && sel) T(g, x + 5, 21, 1, kFG, bg, nm[k]);
    x += w + 4;
  }
  char b[64];
  snprintf(b, sizeof b, tr(a, "pays x%d  (%s)", "выплата x%d  (%s)"), r.kind == R_NUM ? 36 : 2, r.kind == R_NUM ? tr(a, "digits or ;/. pick", "цифры или ;/.") : tr(a, "zero loses", "ноль проигрыш"));
  TC(g, 120, 36, 1, kDIM, kBG, b);
  // ribbon of the wheel
  float frac = r.pos - floorf(r.pos);
  int base = (int)floorf(r.pos);
  for (int k = -4; k <= 4; k++) {
    int idx = (((base + k) % 37) + 37) % 37, n = WHEEL[idx];
    int cx = 120 + (int)lroundf((k - frac) * 30.f);
    if (cx - 14 < 0 || cx + 14 > W) continue;
    g.fillRect(cx - 14, 54, 28, 28, rouColor(n));
    snprintf(b, sizeof b, "%d", n);
    TC(g, cx, 64, 1, kFG, NOBG, b);
  }
  g.drawRect(104, 51, 32, 34, kOR); g.drawRect(105, 52, 30, 32, kOR);
  g.fillTri(114, 44, 126, 44, 120, 50, kOR);
  // result
  if (r.res >= 0 && r.st == Roulette::IDLE) {
    const char* col = r.res == 0 ? tr(a, "green", "зелёное") : (isRed(r.res) ? tr(a, "red", "красное") : tr(a, "black", "чёрное"));
    snprintf(b, sizeof b, "%d %s", r.res, col);
    TC(g, 120, 92, 2, r.res == 0 ? kGRN : (isRed(r.res) ? kRED : kFG), kBG, b);
    if (r.lastWin) { snprintf(b, sizeof b, tr(a, "WIN +%u", "Выигрыш +%u"), (unsigned)(r.lastWin - r.bet)); TC(g, 120, 112, 1, ((int)(r.flash * 3) & 1) ? kYEL : kOR, kBG, b); }
    else TC(g, 120, 112, 1, kDIM, kBG, tr(a, "no win", "мимо"));
  }
  gameHint(g, a, tr(a, "ENTER spin  ,/ kind  [ ] bet  DEL menu", "Enter старт  ,/ тип  [ ] ставка  Del"));
}

// ------------------------------------------------------------ blackjack
inline void drawBlackjack(Gfx& g, const App& a) {
  const Blackjack& b = a.bj;
  g.clear(kFELT);
  hud(g, a, gameShort(a, G_BLACKJACK), true);
  bool reveal = b.st != Blackjack::PLAY && b.st != Blackjack::IDLE;
  char s[40];
  T(g, 6, 17, 1, kGREY, kFELT, tr(a, "DEALER", "Дилер"));
  T(g, 6, 63, 1, kGREY, kFELT, tr(a, "YOU", "Вы"));
  if (b.st == Blackjack::IDLE) {
    TC(g, 120, 62, 2, kFG, kFELT, "BLACKJACK");
    TC(g, 120, 84, 1, kGREY, kFELT, tr(a, "pays 3:2, dealer stands on 17", "выплата 3:2, дилер стоит на 17"));
  } else {
    for (int i = 0; i < b.d.n; i++) card(g, 6 + i * 22, 26, 26, 34, b.d.r[i], b.d.s[i], i == 1 && !reveal);
    for (int i = 0; i < b.p.n; i++) card(g, 6 + i * 22, 72, 26, 34, b.p.r[i], b.p.s[i], false);
    if (reveal) snprintf(s, sizeof s, "%d", b.d.total()); else snprintf(s, sizeof s, "?");
    T(g, 190, 26, 2, kFG, kFELT, s);
    snprintf(s, sizeof s, "%d", b.p.total());
    T(g, 190, 72, 2, b.p.total() > 21 ? kRED : kFG, kFELT, s);
    if (b.st == Blackjack::DONE) {
      const char* m = ""; uint16_t col = kFG;
      if (b.result == Blackjack::BLACKJACK) { m = "BLACKJACK!"; col = kYEL; }
      else if (b.result == Blackjack::WIN) { m = tr(a, "YOU WIN", "Победа"); col = kYEL; }
      else if (b.result == Blackjack::PUSH) { m = tr(a, "PUSH", "Ничья"); col = kFG; }
      else { m = b.bust ? tr(a, "BUST", "Перебор") : tr(a, "DEALER WINS", "Дилер выиграл"); col = rgb(255, 130, 120); }
      if (b.pay > b.bet) snprintf(s, sizeof s, "%s +%u", m, (unsigned)(b.pay - b.bet)); else snprintf(s, sizeof s, "%s", m);
      g.fillRect(0, 108, W, 15, kFELT);
      TC(g, 120, 111, 1, col, kFELT, s);
    }
  }
  const char* h = tr(a, "ENTER deal  [ ] bet  DEL menu", "Enter раздать  [ ] ставка  Del меню");
  if (b.st == Blackjack::PLAY) h = tr(a, "H or ; hit   S or . stand", "H или ; еще   S или . хватит");
  else if (b.st == Blackjack::DEALER) h = tr(a, "dealer plays...", "ходит дилер...");
  if (broke(a)) gameHint(g, a, h); else { g.fillRect(0, 125, W, 10, kFELT); TC(g, 120, 126, 1, kGREY, kFELT, h); }
}

// ------------------------------------------------------------ dice
inline void die(Gfx& g, int x, int y, int n, uint16_t body = kFG) {
  g.fillRect(x, y, 38, 38, body); g.drawRect(x, y, 38, 38, kDIM);
  static const int P[7][7][2] = {{{0}}, {{19, 19}}, {{9, 9}, {29, 29}}, {{9, 9}, {19, 19}, {29, 29}},
    {{9, 9}, {29, 9}, {9, 29}, {29, 29}}, {{9, 9}, {29, 9}, {19, 19}, {9, 29}, {29, 29}}, {{9, 9}, {29, 9}, {9, 19}, {29, 19}, {9, 29}, {29, 29}}};
  static const int cnt[7] = {0, 1, 2, 3, 4, 5, 6};
  for (int i = 0; i < cnt[n]; i++) g.fillCircle(x + P[n][i][0], y + P[n][i][1], 3, kBG);
}
inline void drawDice(Gfx& g, const App& a, uint32_t now) {
  const Dice& d = a.dice;
  g.clear(kBG);
  hud(g, a, gameShort(a, G_DICE), true);
  int f1 = d.d1, f2 = d.d2;
  if (d.st == Dice::ROLL) { f1 = 1 + (int)((now / 70) % 6); f2 = 1 + (int)((now / 90 + 3) % 6); }
  int dy = d.st == Dice::ROLL ? (int)((now / 60) & 1) * 3 : 0;
  die(g, 78, 24 - dy, f1); die(g, 124, 24 + dy, f2);
  char s[48];
  if (d.point) {
    snprintf(s, sizeof s, tr(a, "POINT %d", "Очко %d"), d.point);
    g.fillRect(8, 22, 54, 14, kOR); TC(g, 35, 26, 1, kBG, kOR, s);
  }
  int sum = f1 + f2;
  if (d.st != Dice::IDLE && d.st != Dice::ROLL) { snprintf(s, sizeof s, "= %d", sum); TC(g, 120, 68, 2, kFG, kBG, s); }
  if (d.st == Dice::DONE) {
    const char* m = d.won ? tr(a, "YOU WIN", "Победа") : (d.pushed ? tr(a, "PUSH (11)", "Ничья (11)") : tr(a, "YOU LOSE", "Проигрыш"));
    if (d.pay > d.bet) snprintf(s, sizeof s, "%s +%u", m, (unsigned)(d.pay - d.bet)); else snprintf(s, sizeof s, "%s", m);
    TC(g, 120, 92, 1, d.won ? kYEL : (d.pushed ? kFG : kRED), kBG, s);
  } else if (d.st == Dice::POINT) {
    snprintf(s, sizeof s, tr(a, "roll %d to win, 7 loses", "выбейте %d, 7 проигрыш"), d.point);
    TC(g, 120, 92, 1, kCYN, kBG, s);
  }
  if (d.st == Dice::IDLE || d.st == Dice::DONE) {
    TC(g, 120, 104, 1, kDIM, kBG, tr(a, "first roll: 7 wins x2, 11 push", "1-й бросок: 7 выигрыш x2, 11 ничья"));
    TC(g, 120, 114, 1, kDIM, kBG, tr(a, "2 3 12 lose, else it is the point", "2 3 12 проигрыш, иначе очко"));
  }
  const char* h = tr(a, "ENTER roll  [ ] bet  DEL menu", "Enter бросок  [ ] ставка  Del меню");
  if (d.st == Dice::POINT) h = tr(a, "ENTER roll again", "Enter бросить снова");
  else if (d.st == Dice::ROLL) h = tr(a, "rolling...", "бросок...");
  gameHint(g, a, h);
}

// ------------------------------------------------------------ wheel of fortune
inline uint16_t wheelColor(int m) { return m == 0 ? kDK : (m == 1 ? rgb(80, 90, 110) : (m == 2 ? kBL : (m == 3 ? kGRN : kRED))); }
inline void drawWheel(Gfx& g, const App& a) {
  const Wheel& wh = a.wheel;
  g.clear(kBG);
  hud(g, a, gameShort(a, G_WHEEL), true);
  const int cx = 66, cy = 72, R = 36;
  g.drawCircle(cx, cy, 47, kDIM); g.drawCircle(cx, cy, 24, kDK);
  for (int i = 0; i < WSEG; i++) {
    float th = ((float)i + 0.5f - wh.ang) * 6.2831853f / WSEG;
    int x = cx + (int)lroundf(sinf(th) * R), y = cy - (int)lroundf(cosf(th) * R);
    int m = WMULT[i];
    g.fillRect(x - 4, y - 5, 9, 11, wheelColor(m));
    char t[4]; snprintf(t, sizeof t, "%d", m);
    T(g, x - 2, y - 3, 1, m == 0 ? kDIM : kFG, NOBG, t);
  }
  g.fillTri(cx - 6, 17, cx + 6, 17, cx, 27, kOR);
  g.fillCircle(cx, cy, 8, kOR);
  int c = wh.cur();
  char s[40];
  snprintf(s, sizeof s, "x%d", WMULT[c]);
  if (wh.st == Wheel::SPIN) TC(g, 175, 30, 3, kGREY, kBG, s);
  else if (wh.lastWin || wh.flash > 0) TC(g, 175, 30, 3, WMULT[c] ? kYEL : kDIM, kBG, s);
  if (wh.st == Wheel::IDLE && wh.lastWin) { snprintf(s, sizeof s, tr(a, "WIN +%u", "Выигрыш +%u"), (unsigned)(wh.lastWin - wh.bet)); TC(g, 175, 64, 1, ((int)(wh.flash * 3) & 1) ? kYEL : kOR, kBG, s); }
  else if (wh.st == Wheel::IDLE && wh.bet) TC(g, 175, 64, 1, kDIM, kBG, tr(a, "no win", "мимо"));
  static const int vals[5] = {8, 3, 2, 1, 0};
  for (int i = 0; i < 5; i++) {
    int cnt = 0; for (int k = 0; k < WSEG; k++) if (WMULT[k] == vals[i]) cnt++;
    int y = 78 + i * 9;
    g.fillRect(132, y, 9, 8, wheelColor(vals[i]));
    snprintf(s, sizeof s, "x%d", vals[i]); T(g, 144, y, 1, kFG, kBG, s);
    snprintf(s, sizeof s, "%d/%d", cnt, WSEG); TR(g, 228, y, 1, kDIM, kBG, s);
  }
  gameHint(g, a, tr(a, "ENTER spin  [ ] bet  DEL menu", "Enter крутить  [ ] ставка  Del меню"));
}

// ------------------------------------------------------------ higher / lower
inline void drawHiLo(Gfx& g, const App& a) {
  const HiLo& h = a.hilo;
  g.clear(kFELT);
  hud(g, a, gameShort(a, G_HILO), true);
  bool shown = h.st == HiLo::SHOWN;
  int lr = shown ? h.prev : h.cur, ls = shown ? h.prevSuit : h.curSuit;
  card(g, 14, 24, 50, 72, lr, ls, false);
  card(g, 78, 24, 50, 72, h.cur, h.curSuit, !shown);
  if (shown) { g.drawRect(77, 23, 52, 74, h.won ? kYEL : kRED); g.drawRect(76, 22, 54, 76, h.won ? kYEL : kRED); }
  int base = h.cur;
  char s[40];
  for (int i = 0; i < 2; i++) {
    bool hi = i == 0;
    int k = hiloWays(base, hi), y = 24 + i * 38;
    bool ok = k > 0 && !h.busy();
    g.fillRect(140, y, 94, 32, ok ? kDK : rgb(20, 40, 30)); g.drawRect(140, y, 94, 32, ok ? (hi ? kGRN : kRED) : kDIM);
    snprintf(s, sizeof s, "%s %s", hi ? ";" : ".", hi ? tr(a, "HIGHER", "ВЫШЕ") : tr(a, "LOWER", "НИЖЕ"));
    T(g, 146, y + 5, 1, ok ? kFG : kDIM, NOBG, s);
    if (k) { int m = hiloMultX100(base, hi); snprintf(s, sizeof s, "x%d.%02d", m / 100, m % 100); T(g, 146, y + 17, 1, ok ? kYEL : kDIM, NOBG, s); }
    else T(g, 146, y + 17, 1, kDIM, NOBG, "-");
  }
  g.fillRect(0, 100, 136, 24, kFELT);
  if (shown) {
    if (h.won) snprintf(s, sizeof s, tr(a, "WIN +%u", "Выигрыш +%u"), (unsigned)(h.pay - h.bet));
    else snprintf(s, sizeof s, "%s", h.tie ? tr(a, "TIE LOSES", "Ничья - проигрыш") : tr(a, "WRONG", "Мимо"));
    TC(g, 70, 108, 1, h.won ? kYEL : kRED, kFELT, s);
  } else TC(g, 70, 108, 1, kGREY, kFELT, tr(a, "tie loses", "ничья проигрыш"));
  if (broke(a)) gameHint(g, a, ""); else { g.fillRect(0, 125, W, 10, kFELT); TC(g, 120, 126, 1, kGREY, kFELT, tr(a, ";/. guess  [ ] bet  DEL menu", ";/. выбор  [ ] ставка  Del меню")); }
}

// ------------------------------------------------------------ scratch card
inline uint16_t prizeColor(int i) { static const uint16_t c[NPRIZE] = {kFG, kGRN, kCYN, kYEL, kOR, kRED}; return c[i]; }
inline void drawScratch(Gfx& g, const App& a, uint32_t now) {
  const Scratch& s = a.scr;
  g.clear(kBG);
  hud(g, a, gameShort(a, G_SCRATCH), true);
  const int X0 = 8, Y0 = 20, CW = 38, CH = 28;
  char b[24];
  for (int i = 0; i < 9; i++) {
    int x = X0 + (i % 3) * (CW + 3), y = Y0 + (i / 3) * (CH + 3);
    bool open = s.st != Scratch::IDLE && (s.revealed & (1 << i));
    if (open) {
      bool win = s.st == Scratch::DONE && s.prize >= 0 && s.cell[i] == s.prize;
      g.fillRect(x, y, CW, CH, win ? rgb(70, 50, 0) : kDK);
      snprintf(b, sizeof b, "x%d", PRIZEVAL[s.cell[i]]);
      TC(g, x + CW / 2, y + 10, 1 + (win ? 1 : 0), prizeColor(s.cell[i]), NOBG, b);
      if (win) g.drawRect(x, y, CW, CH, ((int)(now / 250) & 1) ? kYEL : kOR);
    } else {
      g.fillRect(x, y, CW, CH, rgb(140, 140, 136));
      for (int yy = y + 3; yy < y + CH - 1; yy += 6) g.hline(x + 1, yy, CW - 2, rgb(175, 175, 170));
      g.drawRect(x, y, CW, CH, kDIM);
    }
  }
  int px = 146;
  T(g, px, 20, 1, kYEL, kBG, tr(a, "MATCH 3 TO WIN", "3 равных - приз"));
  for (int i = NPRIZE - 1; i >= 0; i--) {
    int y = 34 + (NPRIZE - 1 - i) * 10;
    snprintf(b, sizeof b, "x%d", PRIZEVAL[i]); T(g, px, y, 1, prizeColor(i), kBG, b);
    snprintf(b, sizeof b, "%d.%d%%", PRIZECNT[i + 1] / 100, (PRIZECNT[i + 1] % 100) / 10); TR(g, 232, y, 1, kDIM, kBG, b);
  }
  g.fillRect(0, 112, W, 12, kBG);
  if (s.st == Scratch::DONE) {
    if (s.pay) snprintf(b, sizeof b, tr(a, "WIN +%u", "Выигрыш +%u"), (unsigned)(s.pay - s.bet));
    else snprintf(b, sizeof b, "%s", tr(a, "no match", "мимо"));
    TC(g, 120, 113, 1, s.pay ? kYEL : kDIM, kBG, b);
  }
  const char* h = tr(a, "ENTER new card  [ ] bet  DEL menu", "Enter новая  [ ] ставка  Del меню");
  if (s.st == Scratch::SCRATCH) h = tr(a, "ENTER scratch  A all", "Enter стереть  A все");
  gameHint(g, a, h);
}

inline void drawApp(Gfx& g, const App& a, uint32_t now) {
  if (a.screen == S_MENU) drawMenu(g, a);
  else if (a.screen == S_STATS) drawStats(g, a);
  else switch (a.game) {
    case G_SLOTS: drawSlots(g, a); break;
    case G_ROULETTE: drawRoulette(g, a); break;
    case G_BLACKJACK: drawBlackjack(g, a); break;
    case G_DICE: drawDice(g, a, now); break;
    case G_WHEEL: drawWheel(g, a); break;
    case G_HILO: drawHiLo(g, a); break;
    default: drawScratch(g, a, now); break;
  }
}

}  // namespace cs
