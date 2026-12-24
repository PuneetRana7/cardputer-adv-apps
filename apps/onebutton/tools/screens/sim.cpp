// Host tool: renders sample screens by running the real draw code against a command recorder.
// Output is JSON consumed by screens.html. Build: c++ -std=c++17 -I../../src sim.cpp -o sim
#include <stdio.h>
#include <string>
#include <vector>
#include "draw.h"
using namespace ob;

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
  Records rc; rc.hi[0] = 23; rc.hi[1] = 14; rc.hi[2] = 61; rc.hi[3] = 20; rc.hi[4] = 540; rc.hi[5] = 2480; rc.hi[6] = 460; rc.hi[7] = 7; rc.bestReact = 187;
  { Rec g; View v; v.sel = 2; drawMenu(g, rc, v); emit("menu", g); }
  { Rec g; Flap f; f.reset(4);
    for (int i = 0; i < 60 * 13 && !f.over; i++) {
      float target = 70, bx = 1e9f;
      for (auto& q : f.p) if (q.on && q.x + Flap::PW > Flap::BX - 2 && q.x < bx) { target = q.gapY; bx = q.x; }
      f.step(1.f / 60, f.y + 8 + f.vy * 0.05f > target + Flap::GAP / 2 - 4 && f.vy > 0);
    }
    View v; v.hi = 23; drawFlap(g, f, v); emit("flap", g); }
  { Rec g; Stack s; s.reset();
    for (int i = 0; i < 9; i++) { s.x = s.topX() + (i % 3 == 0 ? 0 : (i * 7 % 23) - 10); s.w = s.topW(); s.drop(); }
    s.x = 70; s.w = s.topW();
    View v; v.hi = 14; drawStack(g, s, v); emit("stack", g); }
  { Rec g; Copter c; c.reset(6);
    for (int i = 0; i < 60 * 12 && !c.over; i++) {
      int col = Copter::HX / Copter::CW + 3; float mid = (c.top[col] + c.bot[col]) / 2.f;
      c.step(1.f / 60, c.y + 3 + c.vy * 0.15f > mid);
    }
    View v; v.hi = 61; v.t = 100; drawCopter(g, c, v); emit("copter", g); }
  { Rec g; Timing t; t.reset(2);
    for (int i = 0; i < 4; i++) { t.centre = t.pos(); t.stop(); }
    t.phase = 0.31f; View v; v.hi = 20; drawTiming(g, t, v); emit("timing", g); }
  { Rec g; Hook h; h.reset(3); h.fish = 0.62f; h.score = 150; h.cast = 2;
    h.hookPos = 0.64f; h.phase = Hook::RESULT; h.err = 0.02f; h.lastCatch = true; h.lastPts = 83;
    View v; v.hi = 540; v.t = 300; drawHook(g, h, v); emit("fishing", g); }
  { Rec g; Rhythm r; r.reset(); r.now = r.time[4] - 0.55f; 
    for (int i = 0; i < 4; i++) { r.state[i] = 2; r.perfects++; } r.combo = 4; r.score = 480; r.lastGrade = 2;
    View v; v.hi = 2480; v.held = false; drawRhythm(g, r, v); emit("rhythm", g); }
  { Rec g; Lander l; l.reset(); l.nextLevel(); l.y = 64; l.vy = 21; l.fuel = 62; l.score = 232; l.thrusting = true; l.padX = 150;
    View v; v.hi = 460; v.t = 100; drawLander(g, l, v); emit("lander", g); }
  { Rec g; Duel d; d.reset(5); d.phase = Duel::GO; d.wins = 3; View v; v.hi = 7; drawDuel(g, d, v, 187); emit("duel-go", g); }
  { Rec g; Duel d; d.reset(5); d.phase = Duel::RESULT; d.wins = 4; d.won = true; d.reactMs = 214; d.botMs = 246; View v; v.hi = 7; drawDuel(g, d, v, 187); emit("duel-result", g); }
  printf("[%s]\n", scenes.c_str());
}
