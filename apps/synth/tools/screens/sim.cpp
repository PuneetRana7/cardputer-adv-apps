// Host tool: renders sample screens by running the real engine and drawing code against a command recorder.
// Build: c++ -std=c++17 -I../../src sim.cpp -o sim && (printf 'const SCENES='; ./sim; printf ';') > scenes.js   (screens.html reads scenes.js)
#include <stdio.h>
#include <string>
#include <cstring>
#include "draw.h"
using namespace sy;

struct Rec {
  std::string o; int size = 1, cx = 0, cy = 0; uint16_t fg = 0, bg = 0; bool first = true;
  void cmd(const std::string& s) { if (!first) o += ","; first = false; o += s; }
  static std::string n(int v) { return std::to_string(v); }
  void fillSprite(uint16_t c) { cmd("[\"c\"," + n(c) + "]"); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"f\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void drawRect(int x, int y, int w, int h, uint16_t c) { cmd("[\"r\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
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
static void run(Engine& e, float secs) { int16_t b[CHUNK]; for (int i = 0; i < (int)(secs * FS) / CHUNK; i++) e.render(b, CHUNK); }

int main() {
  setPalette([](int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); });
  View v; v.t = 0;
  {   // chord of keys + drums running + arp off
    Engine e; e.syn.wave = SAW; e.chord = 1; e.clk.setBpm(112); e.clk.restart();
    e.toggleDrums(); run(e, 0.62f);
    e.keyDown('a', false); e.keyDown('j', false); e.keyDown('e', false);
    e.setTilt(0.4f, 0.0f); run(e, 0.2f);
    Rec g; drawScreen(g, e, v); emit("play", g);
  }
  {   // drum editor, arpeggiator and a loop playing
    Engine e; e.syn.wave = SINE; e.arpMode = ARP_UPDOWN; e.clk.setBpm(120); e.clk.restart();
    e.edit = true; e.editTrack = 1; e.pat[1] = 0x5A; e.toggleDrums(); e.loopPress();
    e.keyDown('s', false); e.keyDown('f', false); run(e, 0.8f);
    e.setTilt(0, 0.6f); run(e, 0.01f);
    Rec g; View w = v; w.t = 3500; drawScreen(g, e, w); emit("edit-loop", g);
  }
  {   // the game: the board plays the phrase
    Engine e; e.startGame(2026);
    for (int i = 0; i < 3; i++) { e.gm.level = 4 + i; }
    e.gm.level = 4; e.gm.len = 0; e.gm.best = 6; e.gm.rng.s = 2026; e.gm.fill(Game::lenFor(4)); e.gm.begin();
    int16_t b[CHUNK]; int n = 0;
    while (n < FS) { e.render(b, CHUNK); n += CHUNK; if (e.gameLit >= 0 && n > FS / 2) break; }
    Rec g; drawScreen(g, e, v); emit("game-watch", g);
    while (e.gm.ph != Game::TURN) e.render(b, CHUNK);
    e.gm.press(e.gm.seq[0]); e.gm.press(e.gm.seq[1]);
    Rec h; drawScreen(h, e, v); emit("game-turn", h);
    e.gm.press((e.gm.seq[2] + 1) % Game::poolFor(4));
    Rec k; drawScreen(k, e, v); emit("game-wrong", k);
  }
  printf("[%s]\n", scenes.c_str());
}
