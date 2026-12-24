// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace sk;

static uint32_t gs = 77;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 100000;
static void step(App& a, Input in = Input()) { a.update(in, T += 17); }
static Input JUMP() { Input i; i.jump = true; i.ok = true; i.jumpHeld = true; return i; }
static Input DIR(uint8_t d) { Input i; i.dirs = d; return i; }
static void clearObs(App& a) { a.game.noSpawn = true; for (auto& o : a.game.obs) o.alive = false; }
static void put(App& a, Kind k, float x, float w) { Obs o; o.alive = true; o.kind = k; o.x = x; o.w = w; o.h = k == K_CONE ? 9 : k == K_BIN ? 13 : k == K_RAIL ? RAIL_H : k == K_RAMP ? RAMP_H : 0; for (auto& s : a.game.obs) if (!s.alive) { s = o; return; } }
static App play(int lang) { App a; a.begin(src, nullptr); a.set.lang = lang; step(a); step(a, JUMP()); a.game.best = 12400; return a; }

int main() {
  { Rec g; App a; a.begin(src, nullptr); a.game.best = 12400; for (int i = 0; i < 30; i++) step(a); a.draw(g); emit("title", g); }
  { Rec g; App a = play(1); clearObs(a); put(a, K_RAIL, 140, 100); put(a, K_CONE, 300, 7); a.game.score = 2450;
    step(a, JUMP()); for (int i = 0; i < 12; i++) step(a); step(a, DIR(D_U | D_R));
    for (int i = 0; i < 12; i++) step(a); a.draw(g); emit("trick-air", g); }
  { Rec g; App a = play(1); clearObs(a); put(a, K_RAIL, 100, 110); a.game.score = 3180; a.game.chain = 2; a.game.pending = 140;
    step(a, JUMP()); for (int i = 0; i < 60 && a.game.st != GRIND; i++) step(a);
    for (int i = 0; i < 14; i++) { step(a); if (a.game.bal > 0.1f) step(a, DIR(D_L)); }
    a.draw(g); emit("grind", g); }
  { Rec g; App a = play(0); clearObs(a); put(a, K_GAP, 150, 48); put(a, K_RAMP, 40, 36); a.game.score = 640; a.game.lives = 2; for (int i = 0; i < 20; i++) step(a); a.draw(g); emit("gap-ru", g); }
  { Rec g; App a = play(1); clearObs(a); put(a, K_CONE, 100, 7); a.game.score = 1500; for (int i = 0; i < 60; i++) step(a); a.draw(g); emit("bail", g); }
  { Rec g; App a = play(1); clearObs(a); a.game.score = 4820; a.game.best = 4000; a.game.tricksDone = 17; a.game.bestChain = 5; a.game.lives = 0; a.game.newBest = true; a.scr = App::OVER; a.overMs = 2000; a.now = 400; a.draw(g); emit("over", g); }
  { Rec g; App a = play(0); a.scr = App::HELP; a.draw(g); emit("help-ru", g); }
  { Rec g; App a = play(1); a.scr = App::MENU; a.back = App::PLAY; a.sel = 1; a.draw(g); emit("menu", g); }
  printf("[%s]\n", scenes.c_str());
}
