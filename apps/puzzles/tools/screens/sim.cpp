// Host tool: renders sample screens by running the real draw code against a command recorder.
// Output is JSON consumed by screens.html. Build: c++ -std=c++17 -I../../src sim.cpp -o sim
#include <stdio.h>
#include <string>
#include <vector>
#include "draw.h"
using namespace pz;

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
  { Rec g; Progress p; p.complete(0, 41000); p.complete(1, 95000); p.complete(2, 33000); p.complete(3, 78000);
    View v; v.sel = 4; drawMenu(g, p, v); emit("menu", g); }
  { Rec g; Rng r; r.seed(7); Lights l; l.generate(r); View v; v.cx = 2; v.cy = 1; v.elapsed = 23000;
    l.play(0, 0); drawLights(g, l, v); emit("lights", g); }
  { Rec g; Hanoi h; h.reset(4); h.move(0, 1); h.move(0, 2); h.move(1, 2); h.move(0, 1);
    View v; v.cx = 2; v.held = 2; v.elapsed = 17000; drawHanoi(g, h, v); emit("hanoi", g); }
  { Rec g; Sokoban s; s.load(SOKO_LEVEL, SOKO_ROWS); s.move(RIGHT); s.move(DOWN); View v; v.elapsed = 9000; drawSoko(g, s, v); emit("sokoban", g); }
  { Rec g; Rng r; r.seed(3); CodeBreaker m; m.generate(r);
    uint8_t a[4] = {1, 2, 3, 4}, b[4] = {5, 5, 6, 6}, c[4] = {2, 1, 5, 6}; m.submit(a); m.submit(b); m.submit(c);
    View v; v.elapsed = 52000; v.blen = 2; strcpy(v.buf, "34"); drawCode(g, m, v); emit("code", g); }
  { Rng r; r.seed(5); Echo s; s.start(r); s.len = 4; Rec g; View v; v.round = 4; v.lit = 2; v.echoPhase = 0; v.elapsed = 12000;
    drawEcho(g, s, v); emit("echo", g); }
  { Rec g; Rng r; r.seed(9); Maze m; m.generate(r); m.x = 60; m.y = 8; View v; v.elapsed = 14000;
    // move the ball along the first corridor so the screen is not trivial
    for (int i = 0; i < 120; i++) m.step(0.5f, 0.0f, 0.02f);
    drawMaze(g, m, v); emit("maze", g); }
  { Rec g; Rng r; r.seed(4); Safe s; s.generate(r); s.stage = 1; s.pos = 63.4f; View v; v.elapsed = 66000; drawSafe(g, s, v); emit("safe", g); }
  { Rec g; Nonogram n; n.load(NONO_HEART);
    for (int y = 0; y < 5; y++) for (int x = 0; x < 8; x++) if ((NONO_HEART[y] >> (7 - x)) & 1) n.toggleFill(x, y);
    n.toggleMark(0, 0); n.toggleMark(7, 3);
    View v; v.cx = 3; v.cy = 5; v.elapsed = 88000; drawNono(g, n, v); emit("nonogram", g); }
  { Rec g; Pipes f; f.load(PIPES_LEVEL);
    f.cursor = f.ends[3][0]; f.press(); f.move(UP);
    f.cursor = f.ends[4][0]; f.press(); f.move(LEFT); f.move(LEFT);
    View v; v.elapsed = 31000; drawPipes(g, f, v); emit("pipes", g); }
  { Rec g; Mines m; m.reset(11); m.reveal(3, 3); m.toggleFlag(0, 7);
    View v; v.cx = 5; v.cy = 4; v.elapsed = 44000; drawMines(g, m, v); emit("mines", g); }
  { Rec g; View v; v.finalePhase = 0; v.morseOn = true; v.blen = 2; strcpy(v.buf, "pr"); v.elapsed = 20000; v.t = 400; drawFinale(g, v); emit("finale-morse", g); }
  { Rec g; View v; v.finalePhase = 1; v.blen = 6; strcpy(v.buf, "2 3 5 "); v.elapsed = 90000; v.t = 3500; drawFinale(g, v); emit("finale-vault", g); }
  printf("[%s]\n", scenes.c_str());
}
