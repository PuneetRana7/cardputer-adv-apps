// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace tp;

static uint32_t gs = 77;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 100000;
static void step(App& a, Input in = Input()) { a.update(in, T += 33); }
static Input TAP() { Input i; i.taps = 1; return i; }

static App game(int lang, uint64_t coins, int p, int au, int m, int c) {
  App a; a.begin(src, nullptr, 0); a.set.lang = lang; step(a);
  a.game.up[UP_POWER] = p; a.game.up[UP_AUTO] = au; a.game.up[UP_MULT] = m; a.game.up[UP_CRIT] = c;
  a.game.coins = a.game.total = coins; a.game.taps = 1280;
  return a;
}
static void tapN(App& a, int n, int gapMs) { for (int i = 0; i < n; i++) { step(a, TAP()); for (int t = 33; t < gapMs; t += 33) step(a); } }

int main() {
  { Rec g; App a = game(1, 36, 0, 0, 0, 0); a.draw(g); emit("start", g); }
  { Rec g; App a = game(1, 18450, 6, 3, 2, 2); tapN(a, 14, 100); a.draw(g); emit("tapping", g); }
  { Rec g; App a = game(0, 4800000, 14, 9, 5, 6); tapN(a, 36, 70); for (int i = 0; i < 80 && !a.critMs; i++) { step(a, TAP()); step(a); } a.draw(g); emit("combo-crit-ru", g); }
  { Rec g; App a = game(0, 912000000, 40, 30, 12, 10); tapN(a, 25, 90); step(a, TAP()); a.draw(g); emit("late-ru", g); }
  { Rec g; App a = game(1, 2500, 5, 4, 1, 1); a.scr = App::AWAY; a.awayCoins = 115200; a.draw(g); emit("welcome-back", g); }
  { Rec g; App a = game(0, 100, 1, 1, 0, 0); a.scr = App::MENU; a.sel = 1; a.draw(g); emit("menu-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
