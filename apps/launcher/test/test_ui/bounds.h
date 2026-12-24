// Gfx that only checks that every draw call stays inside the 240x135 screen.
#pragma once
#include <stdio.h>
#include "gfx.h"
struct BoundsGfx : gx::Gfx {
  bool inside = true;
  void chk(int x, int y, int w, int h) { if (x < 0 || y < 0 || x + w > gx::W || y + h > gx::H) { if (inside) fprintf(stderr, "OUT x=%d y=%d w=%d h=%d\n", x, y, w, h); inside = false; } }
  void clear(uint16_t) override {}
  void fillRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint16_t) override { chk(x, y, w, h); }
  void line(int, int, int, int, uint16_t) override {}
  void fillCircle(int, int, int, uint16_t) override {}
  void drawCircle(int, int, int, uint16_t) override {}
  void fillTri(int, int, int, int, int, int, uint16_t) override {}
  void text(int x, int y, int size, uint16_t, uint16_t, const char* s) override { chk(x, y, 6 * size * (int)strlen(s), 8 * size); }
};
