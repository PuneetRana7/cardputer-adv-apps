// casino application state: menu, wallet, seven games, statistics. Pure logic (no Arduino), driven by key() and update(dt).
#pragma once
#include "logic.h"

namespace cs {

enum Screen { S_MENU, S_GAME, S_STATS };
enum GameId { G_SLOTS, G_ROULETTE, G_BLACKJACK, G_DICE, G_WHEEL, G_HILO, G_SCRATCH, NGAMES };
constexpr int NMENU = NGAMES + 1;   // the games and the statistics row

// Pure state saved in NVS (namespace "casino").
struct Saved { uint8_t ver, lang, sound, bet; uint32_t coins, peak, bigWin, lastBonusDay, rounds, bonuses, bootCount; };

struct App {
  Wallet w;
  Rng rng;
  Slots slots; Roulette roul; Blackjack bj; Dice dice; Wheel wheel; HiLo hilo; Scratch scr;
  int screen = S_MENU, cur = 0, game = 0;
  int lang = 0;            // 0 English, 1 Russian
  bool sound = true;
  uint32_t today = 1;      // day number for the bonus, set by the firmware
  uint32_t bootCount = 0;
  uint32_t ev = 0;         // sound events since the last take
  bool dirty = false;      // wallet or settings changed: save to NVS
  uint32_t lastCoins = START_COINS, lastRounds = 0;

  void begin(uint32_t seed) { rng.seed(seed); hilo.inited = false; hilo.init(rng); }

  bool busy() const {
    switch (game) {
      case G_SLOTS: return slots.busy(); case G_ROULETTE: return roul.busy(); case G_BLACKJACK: return bj.busy();
      case G_DICE: return dice.busy(); case G_WHEEL: return wheel.busy(); case G_HILO: return hilo.busy(); default: return scr.busy();
    }
  }
  bool inRound() const { return screen == S_GAME && busy(); }
  bool bonusReady() const { return w.bonusReady(today); }

  uint32_t takeEvents() { uint32_t e = ev; ev = 0; return e; }

  void sync() {
    ev |= slots.ev | roul.ev | bj.ev | dice.ev | wheel.ev | hilo.ev | scr.ev;
    slots.ev = roul.ev = bj.ev = dice.ev = wheel.ev = hilo.ev = scr.ev = 0;
    if (w.coins != lastCoins || w.rounds != lastRounds) { dirty = true; lastCoins = w.coins; lastRounds = w.rounds; }
  }

  void update(float dt) {
    slots.update(dt, w); roul.update(dt, w); bj.update(dt, w); dice.update(dt, w); wheel.update(dt, w); hilo.update(dt, w); scr.update(dt);
    sync();
  }

  void key(char c) {
    if (c == '`') c = '\b';
    if (c == ' ') c = '\n';
    if (c == 'm') { sound = !sound; ev |= EV_UI; dirty = true; return; }
    if (screen == S_MENU) menuKey(c);
    else if (screen == S_STATS) {
      if (c == '\b' || c == '\n') { screen = S_MENU; ev |= EV_UI; }
      else if (c == 'l') toggleLang();
    } else gameKey(c);
    sync();
  }

  void toggleLang() { lang ^= 1; ev |= EV_UI; dirty = true; }

  void open(int item) {
    if (item >= NGAMES) screen = S_STATS;
    else { screen = S_GAME; game = item; w.clampBet(); }
    ev |= EV_UI;
  }

  void menuKey(char c) {
    if (c == ';' || c == ',') { cur = (cur + NMENU - 1) % NMENU; ev |= EV_UI; }
    else if (c == '.' || c == '/') { cur = (cur + 1) % NMENU; ev |= EV_UI; }
    else if (c >= '1' && c <= '8') { cur = c - '1'; ev |= EV_UI; }
    else if (c == '\n') open(cur);
    else if (c == 'l') toggleLang();
  }

  void gameKey(char c) {
    bool b = busy();
    if (c == '\b') { if (b) ev |= EV_ERR; else { screen = S_MENU; ev |= EV_UI; } return; }
    if (c == '[' || c == ']') {
      if (b) { ev |= EV_ERR; return; }
      int before = w.bet; if (c == ']') w.betUp(); else w.betDown();
      ev |= before == w.bet ? EV_ERR : EV_UI; dirty = true; return;
    }
    if (c == '\n' && !b && w.coins == 0) { if (w.tryBonus(today)) ev |= EV_BONUS; else ev |= EV_ERR; return; }
    switch (game) {
      case G_SLOTS:
        if (c == '\n') { if (slots.busy()) slots.skip(); else if (!slots.spin(w, rng)) ev |= EV_ERR; }
        break;
      case G_ROULETTE:
        if (roul.busy()) { if (c == '\n') roul.skip(); break; }
        if (c == ',') roul.kindStep(-1); else if (c == '/') roul.kindStep(1);
        else if (c == ';' && roul.kind == R_NUM) roul.numStep(1); else if (c == '.' && roul.kind == R_NUM) roul.numStep(-1);
        else if (c >= '0' && c <= '9' && roul.kind == R_NUM) roul.digit(c - '0');
        else if (c == '\n') { if (!roul.spin(w, rng)) ev |= EV_ERR; }
        break;
      case G_BLACKJACK:
        if (bj.st == Blackjack::PLAY) { if (c == ';' || c == 'h') bj.hit(w); else if (c == '.' || c == 's') bj.stand(); }
        else if (!bj.busy() && c == '\n') { if (!bj.deal(w, rng)) ev |= EV_ERR; }
        break;
      case G_DICE:
        if (dice.st == Dice::POINT) { if (c == '\n') dice.rollAgain(rng); }
        else if (!dice.busy() && c == '\n') { if (!dice.start(w, rng)) ev |= EV_ERR; }
        break;
      case G_WHEEL:
        if (c == '\n') { if (wheel.busy()) wheel.skip(); else if (!wheel.spin(w, rng)) ev |= EV_ERR; }
        break;
      case G_HILO:
        if (c == ';' || c == 'h') { if (!hilo.guess(true, w, rng)) ev |= EV_ERR; }
        else if (c == '.' || c == 'l') { if (!hilo.guess(false, w, rng)) ev |= EV_ERR; }
        break;
      case G_SCRATCH:
        if (scr.st == Scratch::SCRATCH) { if (c == '\n') scr.revealNext(w); else if (c == 'a') scr.revealAll(w); }
        else if (c == '\n') { if (!scr.buy(w, rng)) ev |= EV_ERR; }
        break;
    }
  }
};

inline Saved pack(const App& a) {
  Saved s{}; s.ver = 1; s.lang = (uint8_t)a.lang; s.sound = a.sound; s.bet = (uint8_t)a.w.bet;
  s.coins = a.w.coins; s.peak = a.w.peak; s.bigWin = a.w.bigWin; s.lastBonusDay = a.w.lastBonusDay;
  s.rounds = a.w.rounds; s.bonuses = a.w.bonuses; s.bootCount = a.bootCount;
  return s;
}
inline bool unpack(const Saved& s, App& a) {
  if (s.ver != 1) return false;
  a.lang = s.lang ? 1 : 0; a.sound = s.sound != 0; a.w.bet = s.bet;
  a.w.coins = s.coins > MAX_COINS ? MAX_COINS : s.coins; a.w.peak = s.peak < a.w.coins ? a.w.coins : s.peak; a.w.bigWin = s.bigWin;
  a.w.lastBonusDay = s.lastBonusDay; a.w.rounds = s.rounds; a.w.bonuses = s.bonuses; a.bootCount = s.bootCount;
  a.w.clampBet(); a.lastCoins = a.w.coins; a.lastRounds = a.w.rounds;
  return true;
}

}  // namespace cs
