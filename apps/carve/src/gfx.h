// Tiny drawing interface so the same draw code runs on the device (M5Canvas), in the host screenshot tool and in tests.
#pragma once
#include <stdint.h>
#include <string.h>

namespace gx {

constexpr int W = 240, H = 135;
constexpr uint16_t NOBG = 0x0001;  // pass as text background for transparent text

constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }

struct Gfx {
  virtual ~Gfx() {}
  virtual void clear(uint16_t c) = 0;
  virtual void fillRect(int x, int y, int w, int h, uint16_t c) = 0;
  virtual void drawRect(int x, int y, int w, int h, uint16_t c) = 0;
  virtual void line(int x0, int y0, int x1, int y1, uint16_t c) = 0;
  virtual void fillCircle(int x, int y, int r, uint16_t c) = 0;
  virtual void drawCircle(int x, int y, int r, uint16_t c) = 0;
  virtual void fillTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) = 0;
  virtual void text(int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) = 0;

  void px(int x, int y, uint16_t c) { fillRect(x, y, 1, 1, c); }
};

// 3x5 pixel digits for the HUD (the look of the mockup); characters: 0-9 : X %
inline const char* tinyGlyph(char c) {
  switch (c) {
    case '0': return "111101101101111"; case '1': return "010110010010111"; case '2': return "111001111100111";
    case '3': return "111001111001111"; case '4': return "101101111001001"; case '5': return "111100111001111";
    case '6': return "111100111101111"; case '7': return "111001001001001"; case '8': return "111101111101111";
    case '9': return "111101111001111"; case ':': return "000010000010000"; case 'X': return "101101010101101";
    case '%': return "101001010100101"; default: return nullptr;
  }
}
inline int tinyW(const char* s, int k) { int n = (int)strlen(s); return n ? n * 4 * k - k : 0; }
inline void tiny(Gfx& g, int x, int y, int k, uint16_t col, const char* s) {
  for (; *s; s++, x += 4 * k) {
    const char* p = tinyGlyph(*s);
    if (!p) continue;
    for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++) if (p[r * 3 + c] == '1') g.fillRect(x + c * k, y + r * k, k, k, col);
  }
}

}  // namespace gx
