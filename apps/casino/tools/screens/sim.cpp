// Host tool: renders sample screens by running the real draw code against a command recorder.
#include "rec.h"
#include "draw.h"
using namespace cs;

static App fresh(int lang, uint32_t seed) { App a; a.begin(seed); a.lang = lang; a.w.coins = 1840; a.w.peak = 2310; a.w.bigWin = 640; a.w.rounds = 57; a.w.bonuses = 1; a.w.bet = 25; return a; }
static void play(App& a, float s) { for (float t = 0; t < s; t += 1.f / 30) a.update(1.f / 30); }

int main() {
  { Rec g; App a = fresh(0, 1); a.cur = 2; drawApp(g, a, 0); emit("menu-en", g); }
  { Rec g; App a = fresh(1, 1); a.cur = 4; drawApp(g, a, 0); emit("menu-ru", g); }
  { Rec g; App a = fresh(0, 5); a.screen = S_GAME; a.game = G_SLOTS;                               // a win on slots
    for (int i = 0; i < 400; i++) { a.slots.spin(a.w, a.rng); play(a, 4); if (a.slots.lastWin >= 40) break; }
    play(a, 0.1f); drawApp(g, a, 0); emit("slots-win", g); }
  { Rec g; App a = fresh(0, 7); a.screen = S_GAME; a.game = G_ROULETTE; a.roul.kind = R_NUM; a.roul.num = 17;
    a.roul.spin(a.w, a.rng); play(a, 1.0f); drawApp(g, a, 0); emit("roulette-spin", g); }
  { Rec g; App a = fresh(1, 7); a.screen = S_GAME; a.game = G_ROULETTE; a.roul.kind = R_RED;
    for (int i = 0; i < 20; i++) { a.roul.spin(a.w, a.rng); play(a, 5); if (a.roul.lastWin) break; }
    drawApp(g, a, 0); emit("roulette-ru", g); }
  { Rec g; App a = fresh(0, 11); a.screen = S_GAME; a.game = G_BLACKJACK;
    for (int i = 0; i < 50; i++) { a.bj.deal(a.w, a.rng); if (a.bj.st == Blackjack::PLAY && a.bj.p.total() >= 14 && a.bj.p.total() <= 19) break; if (a.bj.st == Blackjack::PLAY) a.bj.stand(); play(a, 6); }
    drawApp(g, a, 0); emit("blackjack-play", g); }
  { Rec g; App a = fresh(0, 12); a.screen = S_GAME; a.game = G_BLACKJACK;
    for (int i = 0; i < 80; i++) { a.bj.deal(a.w, a.rng); if (a.bj.st == Blackjack::PLAY) a.bj.stand(); play(a, 6); if (a.bj.result == Blackjack::WIN && a.bj.p.n >= 3) break; }
    drawApp(g, a, 0); emit("blackjack-win", g); }
  { Rec g; App a = fresh(1, 3); a.screen = S_GAME; a.game = G_DICE;
    for (int i = 0; i < 50; i++) { a.dice.start(a.w, a.rng); play(a, 1.2f); if (a.dice.st == Dice::POINT) break; if (a.dice.st == Dice::DONE) continue; }
    drawApp(g, a, 0); emit("dice-point", g); }
  { Rec g; App a = fresh(0, 3); a.screen = S_GAME; a.game = G_WHEEL;
    for (int i = 0; i < 40; i++) { a.wheel.spin(a.w, a.rng); play(a, 5); if (WMULT[a.wheel.seg] >= 2) break; }
    drawApp(g, a, 0); emit("wheel-win", g); }
  { Rec g; App a = fresh(0, 3); a.screen = S_GAME; a.game = G_HILO; a.hilo.cur = 5; a.hilo.curSuit = 0; drawApp(g, a, 0); emit("hilo-ask", g); }
  { Rec g; App a = fresh(1, 3); a.screen = S_GAME; a.game = G_HILO;
    for (int i = 0; i < 30; i++) { a.hilo.guess(a.hilo.cur <= 7, a.w, a.rng); play(a, 1); if (a.hilo.won) break; }
    drawApp(g, a, 0); emit("hilo-win-ru", g); }
  { Rec g; App a = fresh(0, 9); a.screen = S_GAME; a.game = G_SCRATCH; a.scr.buy(a.w, a.rng); for (int i = 0; i < 4; i++) a.scr.revealNext(a.w); drawApp(g, a, 0); emit("scratch-play", g); }
  { Rec g; App a = fresh(0, 21); a.screen = S_GAME; a.game = G_SCRATCH;
    for (int i = 0; i < 200; i++) { a.scr.buy(a.w, a.rng); a.scr.revealAll(a.w); if (a.scr.pay >= a.scr.bet * 5) break; }
    drawApp(g, a, 300); emit("scratch-win", g); }
  { Rec g; App a = fresh(1, 1); a.screen = S_STATS; drawApp(g, a, 0); emit("stats-ru", g); }
  { Rec g; App a = fresh(0, 1); a.screen = S_GAME; a.game = G_ROULETTE; a.w.coins = 0; a.today = 5; drawApp(g, a, 0); emit("bankrupt", g); }
  printf("[%s]\n", scenes.c_str());
}
