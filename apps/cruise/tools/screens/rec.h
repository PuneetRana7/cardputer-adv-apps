// Command recorder implementing gx::Gfx: writes the draw calls as JSON for screens.html.
#pragma once
#include <string>
#include <stdio.h>
#include "gfx.h"

struct Rec : gx::Gfx {
  std::string o; bool first = true;
  void cmd(const std::string& s) { if (!first) o += ","; first = false; o += s; }
  static std::string n(int v) { return std::to_string(v); }
  void clear(uint16_t c) override { cmd("[\"c\"," + n(c) + "]"); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { cmd("[\"f\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { cmd("[\"r\"," + n(x) + "," + n(y) + "," + n(w) + "," + n(h) + "," + n(c) + "]"); }
  void line(int a, int b, int c, int d, uint16_t col) override { cmd("[\"l\"," + n(a) + "," + n(b) + "," + n(c) + "," + n(d) + "," + n(col) + "]"); }
  void fillCircle(int x, int y, int r, uint16_t c) override { cmd("[\"fc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void drawCircle(int x, int y, int r, uint16_t c) override { cmd("[\"dc\"," + n(x) + "," + n(y) + "," + n(r) + "," + n(c) + "]"); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override {
    cmd("[\"ft\"," + n(a) + "," + n(b) + "," + n(c) + "," + n(d) + "," + n(e) + "," + n(f) + "," + n(col) + "]");
  }
  void text(int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) override {
    std::string t;
    for (const char* p = s; *p; p++) { if (*p == '"' || *p == '\\') t += '\\'; t += *p; }
    cmd("[\"t\"," + n(x) + "," + n(y) + "," + n(size) + "," + n(fg) + "," + n(bg) + ",\"" + t + "\"]");
  }
};

static std::string scenes;
static void emit(const char* name, Rec& r) {
  if (!scenes.empty()) scenes += ",";
  scenes += std::string("{\"name\":\"") + name + "\",\"cmds\":[" + r.o + "]}";
}
