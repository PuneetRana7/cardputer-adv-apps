// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace ff;

static uint32_t gs = 2024;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 100000;
static void run(App& a, float sec) { for (float t = 0; t < sec; t += 0.033f) a.update(Input(), T += 33); }

static App farm(int lang, std::initializer_list<int> lv, uint64_t coins, int cur) {
  App a; a.begin(src, nullptr, 0); a.set.lang = lang; a.farm = Farm();
  int i = 0; for (int l : lv) a.farm.cell[i++] = l;
  for (int l : lv) if (l > a.farm.best) a.farm.best = l;
  a.farm.milli = coins * 1000; a.farm.bought = 18; a.farm.merges = 40; a.cur = cur; a.shownBest = 12;
  a.update(Input(), T += 33);
  return a;
}

int main() {
  { Rec g; App a = farm(1, {1, 2, 2, 3, 1, 4, 5, 1, 3, 6, 7, 2, 0, 8, 1, 0, 1, 0, 0, 0}, 1280, 2); run(a, 7); a.draw(g); emit("farm-early", g); }
  { Rec g; App a = farm(0, {9, 7, 4, 4, 0, 10, 8, 6, 5, 5, 3, 0, 11, 12, 6, 2, 2, 1, 0, 0}, 84500, 2); a.held = 3; a.cur = 2; run(a, 3); a.draw(g); emit("farm-merge-ru", g); }
  { Rec g; App a = farm(1, {12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 12, 11, 10, 9, 8, 7, 6, 5}, 987000000, 13); run(a, 2); a.draw(g); emit("all-levels", g); }
  { Rec g; App a = farm(0, {3, 3, 2, 1, 0, 1}, 2000, 1); a.held = 0; a.cur = 1; Input ok; ok.ok = true; a.update(ok, T += 33); run(a, 0.25f); a.draw(g); emit("merge-burst-ru", g); }
  { Rec g; App a = farm(1, {5, 3}, 9000, 0); a.scr = App::AWAY; a.awayMilli = 4250000ull * 1000; a.draw(g); emit("welcome-back", g); }
  { Rec g; App a = farm(0, {1, 2}, 50, 0); a.scr = App::MENU; a.sel = 1; a.draw(g); emit("menu-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
