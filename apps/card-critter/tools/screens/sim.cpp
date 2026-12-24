// Host tool: renders sample screens by running the real draw code against a command recorder.
// Output is JSON consumed by screens.html. Build: c++ -std=c++17 -I../../src sim.cpp -o sim && ./sim > scenes.js (screens.html reads scenes.js)
#include <stdio.h>
#include <string>
#include <cstring>
#include <vector>
#include "draw.h"
using namespace tg;

struct Rec {
  std::string o; int size = 1, cx = 0, cy = 0; uint16_t fg = 0, bg = 0; bool first = true;
  void cmd(const std::string& s) { if (!first) o += ","; first = false; o += s; }
  static std::string n(int v) { return std::to_string(v); }
  void fillSprite(uint16_t c) { cmd("[\"c\"," + n(c) + "]"); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"f\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void drawRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"r\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawLine(int a, int b, int c, int d, uint16_t col) { cmd("[\"l\"," + n(a) + "," + n(b) + "," + n(c) + "," + n(d) + "," + n(col) + "]"); }
  void fillCircle(int x, int y, int r, uint16_t c) { cmd("[\"fc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void drawCircle(int x, int y, int r, uint16_t c) { cmd("[\"dc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void setTextSize(int s) { size = s; }
  void setTextColor(uint16_t f, uint16_t b) { fg = f; bg = b; }
  void setCursor(int x, int y) { cx = x; cy = y; }
  int textWidth(const char* s) { return 6 * size * (int)strlen(s); }
  void print(const char* s) {
    cmd("[\"t\"," + n(cx) + "," + n(cy) + "," + n(size) + "," + n(fg) + "," + n(bg) + ",\"" + std::string(s) + "\"]");
    cx += textWidth(s);
  }
};

static std::string scenes;
static void emit(const char* name, Rec& r) {
  if (!scenes.empty()) scenes += ",";
  scenes += std::string("{\"name\":\"") + name + "\",\"cmds\":[" + r.o + "]}";
}


int main() {
  setPalette([](int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); });
  State st; st.level = 7; st.xp = 52; st.coins = 134; st.prestige = 0; st.hunger = 72; st.mood = 81; st.energy = 64;
  st.unlocked = 15 & ~(1 << G_GUESS); st.cos = 0b001001; st.color = 1; st.hat = 1; st.up[U_COIN] = 2; st.up[U_HUNGER] = 1;
  st.best[0] = 88; st.best[1] = 74; st.best[3] = 91;
  View v; v.t = 700;
  { Rec g; drawHome(g, st, v); emit("home", g); }
  { Rec g; State x = st; x.level = 20; x.prestige = 1; x.hat = 3; x.color = 0; View w = v; drawHome(g, x, w); emit("home-master", g); }
  { Rec g; View w = v; w.sel = 1; drawSelect(g, st, w); emit("select", g); }
  { Rec g; Catch c; c.reset(5, st.level, 0); In in;
    for (int i = 0; i < 60 * 11; i++) {
      const Catch::Drop* b = nullptr;
      for (auto& q : c.d) if (q.on && q.good && (!b || q.y > b->y)) b = &q;
      in.tilt = b ? (b->x > c.x + 4 ? 1.f : b->x < c.x - 4 ? -1.f : 0.f) : 0.f;
      c.step(1.f / 60, in);
    }
    drawCatch(g, c, st, v); emit("catch", g); }
  { Rec g; Beat b; b.reset(3, st.level);
    while (b.t < b.tm[5] - 0.35f) { b.step(1.f / 100); if (b.t > b.tm[b.combo + (b.perfects + b.goods > 0 ? 0 : 0)] + 0.0f) {} }
    for (int i = 0; i < 5; i++) { b.res[i] = i == 2 ? 2 : 3; if (i == 2) b.goods++; else b.perfects++; }
    b.combo = 5; b.lastGrade = 3; b.lastAt = b.t - 0.2f;
    drawBeat(g, b, st, v); emit("beat", g); }
  { Rec g; Guess q; q.reset(11, st.level); In in; for (int i = 0; i < 100; i++) q.step(1.f / 60, in);
    while (q.ph != Guess::SHUFFLE) q.step(1.f / 60, in);
    q.swapT = q.swapDur * 0.5f; q.correct = 2; q.round = 2; drawGuess(g, q, st, v); emit("guess", g); }
  { Rec g; Stroke s; s.reset(2, st.level); In in; for (int i = 0; i < 60 * 9; i++) { in.act = i % 13 == 0; if (s.tickle) in.act = false; s.step(1.f / 60, in); }
    s.meter = 72; s.strokes = 24; drawStroke(g, s, st, v); emit("stroke", g); }
  { Rec g; State x = st; x.xp = 12; Reward r; r.perf = 83; r.xp = 25; r.coins = 14; r.levels = 1; r.best = true; View w = v; w.rw = r; w.game = G_CATCH; w.t = 100;
    drawResult(g, x, w); emit("result", g); }
  { Rec g; View w = v; w.sel = 5; drawShop(g, st, w); emit("shop", g); }
  { Rec g; View w = v; w.sel = 12; strcpy(w.msg, "BOUGHT!"); w.msgUntil = 9999; w.t = 100; drawShop(g, st, w); emit("shop-cosmetics", g); }
  { Rec g; State x = st; x.level = 10; View w = v; w.evoFrom = 1; w.t = 100; drawEvolve(g, x, w); emit("evolve", g); }
  { Rec g; State x = st; x.level = 20; x.prestige = 1; drawRebirth(g, x, v); emit("rebirth", g); }
  { Rec g; State x = st; x.hunger = 12; x.mood = 25; x.energy = 40; x.inv[0] = 0; drawHome(g, x, v); emit("home-hungry", g); }
  printf("[%s]\n", scenes.c_str());
}
