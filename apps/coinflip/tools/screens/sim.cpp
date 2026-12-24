// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace cf;

static uint32_t gs = 2024;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 0;

static App make(Mode m, int lang = 1, int rolls = 20) {
  App a; a.begin(src, nullptr); a.set.lang = lang; a.scr = App::PLAY; a.mode = m;
  Input ok; ok.ok = true;
  for (int i = 0; i < rolls; i++) { a.update(ok, 0.016f, T += 16); a.roll.skip(); a.update(Input(), 0.016f, T += 16); }
  return a;
}
static void freeze(App& a, float sec) {   // start a roll and advance the animation clock to `sec`
  Input ok; ok.ok = true;
  a.update(ok, 0.016f, T += 16);
  for (float t = 0; t < sec; t += 0.016f) a.update(Input(), 0.016f, T += 16);
}

int main() {
  { Rec g; App a = make(COIN); a.draw(g); emit("coin-landed", g); }
  { Rec g; App a = make(COIN); freeze(a, 0.75f); a.draw(g); emit("coin-flying", g); }
  { Rec g; App a = make(COIN, 0); a.draw(g); emit("coin-ru", g); }
  { Rec g; App a = make(YESNO, 0); a.draw(g); emit("yes-no", g); }
  { Rec g; App a = make(D6); a.draw(g); emit("die-d6", g); }
  { Rec g; App a = make(DD6); a.draw(g); emit("2d6", g); }
  { Rec g; App a = make(D20); a.draw(g); emit("d20", g); }
  { Rec g; App a = make(D6, 0); a.scr = App::MENU; a.sel = 1; a.draw(g); emit("menu-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
