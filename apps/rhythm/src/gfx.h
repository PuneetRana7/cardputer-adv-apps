// Tiny drawing interface so the same draw code runs on the device (M5Canvas) and in the host screenshot tool.
#pragma once
#include <stdint.h>
#include <string.h>

namespace gx {

constexpr int W = 240, H = 135;
constexpr uint16_t NOBG = 0x0001;  // pass as text background for transparent text

constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }

constexpr uint16_t kBG = 0, kFG = rgb(238, 234, 226), kOR = rgb(255, 140, 0), kDIM = rgb(110, 110, 106),
                   kBL = rgb(60, 130, 200), kRED = rgb(220, 50, 47), kGRN = rgb(60, 190, 90), kYEL = rgb(250, 210, 50),
                   kCYN = rgb(70, 210, 220), kMAG = rgb(200, 80, 200), kDK = rgb(40, 40, 38), kPUR = rgb(140, 70, 190);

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

  static int textW(const char* s, int size = 1) { return 6 * size * (int)strlen(s); }
  void hline(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void vline(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void ctext(int cx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { text(cx - textW(s, size) / 2, y, size, fg, bg, s); }
  void rtext(int rx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { text(rx - textW(s, size), y, size, fg, bg, s); }
};

}  // namespace gx
