// Host tool: renders sample screens by running the real draw code against a command recorder.
#include "rec.h"
#include "slots_draw.h"
using namespace sl;

int main() {
  View v;
  { Rec g; Machine m; m.coins = 100; m.out = Outcome(); int st[3] = {3, 11, 17}; memcpy(m.stop, st, sizeof st);
    for (int i = 0; i < 3; i++) m.pos[i] = (float)st[i];
    drawMachine(g, m, v); emit("slots-idle", g); }
  { Rec g; Machine m; m.rng.seed(5); m.coins = 100; m.betIdx = 1; m.spin(); for (int i = 0; i < 45; i++) m.update(1.f / 60);
    drawMachine(g, m, v); emit("slots-spinning", g); }
  { Rec g; Machine m; m.coins = 212; m.betIdx = 1;   // a win with cherries and a bell line
    int st[3] = {0, 0, 0}; bool found = false;
    for (int a = 0; a < STRIP && !found; a++) for (int b = 0; b < STRIP && !found; b++) for (int c = 0; c < STRIP && !found; c++) {
      int s3[3] = {a, b, c}; Outcome o = evaluate(s3, 5);
      if (__builtin_popcount(o.hit) >= 2 && !o.jackpot && o.win >= 12) { memcpy(st, s3, sizeof st); found = true; }
    }
    memcpy(m.stop, st, sizeof st); for (int i = 0; i < 3; i++) m.pos[i] = (float)st[i];
    m.out = evaluate(st, 5); m.lastWin = m.out.win; m.flash = 0.0f;
    drawMachine(g, m, v); emit("slots-win", g); }
  { Rec g; Machine m; m.coins = 1450; m.betIdx = 2;
    int st[3] = {0, 0, 0}; memcpy(m.stop, st, sizeof st); for (int i = 0; i < 3; i++) m.pos[i] = 0;
    m.out = evaluate(st, 10); m.lastWin = m.out.win; m.flash = 0.0f;
    drawMachine(g, m, v); emit("slots-jackpot", g); }
  printf("[%s]\n", scenes.c_str());
}
