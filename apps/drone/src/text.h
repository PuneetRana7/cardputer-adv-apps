// Text for the built-in Latin font plus own Russian glyphs (UTF-8 in, gx::Gfx out).
// Russian capitals that look like a Latin capital use it (О, Р, Е, К, ...), other capitals use the lowercase glyph.
#pragma once
#include <stdint.h>
#include "gfx.h"

namespace dn {

inline uint32_t nextCp(const char*& s) {
  const uint8_t* p = (const uint8_t*)s;
  uint32_t c = p[0];
  if (c == 0) return 0;
  if (c < 0x80) { s += 1; return c; }
  if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { s += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
  s += 1; return '?';
}
inline int cpCount(const char* s) { int n = 0; while (nextCp(s)) n++; return n; }
inline int tw(const char* s, int size) { return cpCount(s) * 6 * size; }

struct Cyr { uint32_t cp; const char* rows[8]; };
// 5 columns x 8 rows ('#' = pixel).
static const Cyr CYR[] = {
  {0x431, {"..###", ".#...", "#....", "####.", "#...#", "#...#", ".###.", "....."}},   // б
  {0x432, {".....", ".....", "####.", "#...#", "####.", "#...#", "####.", "....."}},   // в
  {0x433, {".....", ".....", "####.", "#....", "#....", "#....", "#....", "....."}},   // г
  {0x434, {".....", ".....", "..##.", ".#.#.", ".#.#.", ".#.#.", "#####", "#...#"}},   // д
  {0x436, {".....", ".....", "#.#.#", "#.#.#", ".###.", "#.#.#", "#.#.#", "....."}},   // ж
  {0x437, {".....", ".....", "####.", "....#", "..##.", "....#", "####.", "....."}},   // з
  {0x438, {".....", ".....", "#...#", "#..##", "#.#.#", "##..#", "#...#", "....."}},   // и
  {0x439, {".#.#.", "..#..", "#...#", "#..##", "#.#.#", "##..#", "#...#", "....."}},   // й
  {0x43A, {".....", ".....", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "....."}},   // к
  {0x43B, {".....", ".....", "..###", ".#..#", ".#..#", "#...#", "#...#", "....."}},   // л
  {0x43C, {".....", ".....", "#...#", "##.##", "#.#.#", "#...#", "#...#", "....."}},   // м
  {0x43D, {".....", ".....", "#...#", "#...#", "#####", "#...#", "#...#", "....."}},   // н
  {0x43F, {".....", ".....", "#####", "#...#", "#...#", "#...#", "#...#", "....."}},   // п
  {0x442, {".....", ".....", "#####", "..#..", "..#..", "..#..", "..#..", "....."}},   // т
  {0x444, {"..#..", "..#..", ".###.", "#.#.#", "#.#.#", ".###.", "..#..", "..#.."}},   // ф
  {0x446, {".....", ".....", "#..#.", "#..#.", "#..#.", "#..#.", "#####", "....#"}},   // ц
  {0x447, {".....", ".....", "#...#", "#...#", ".####", "....#", "....#", "....."}},   // ч
  {0x448, {".....", ".....", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "#####", "....."}},   // ш
  {0x449, {".....", ".....", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "#####", "....#"}},   // щ
  {0x44A, {".....", ".....", "##...", ".#...", ".###.", ".#..#", ".###.", "....."}},   // ъ
  {0x44B, {".....", ".....", "#...#", "#...#", "###.#", "#..##", "###.#", "....."}},   // ы
  {0x44C, {".....", ".....", "#....", "#....", "####.", "#...#", "####.", "....."}},   // ь
  {0x44D, {".....", ".....", "####.", "....#", "..###", "....#", "####.", "....."}},   // э
  {0x44E, {".....", ".....", "#..#.", "#.#.#", "###.#", "#.#.#", "#..#.", "....."}},   // ю
  {0x44F, {".....", ".....", ".####", "#...#", ".####", "..#.#", "#..#.", "....."}},   // я
};
static const int NCYR = sizeof(CYR) / sizeof(CYR[0]);
// Capitals with their own shape (the rest use a Latin look-alike or the lowercase glyph).
static const Cyr CYRU[] = {
  {0x411, {"#####", "#....", "####.", "#...#", "#...#", "#...#", "####.", "....."}},   // Б
  {0x414, {"..##.", ".#.#.", ".#.#.", ".#.#.", ".#.#.", "#####", "#...#", "....."}},   // Д
  {0x417, {".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###.", "....."}},   // З
  {0x418, {"#...#", "#...#", "#..##", "#.#.#", "##..#", "#...#", "#...#", "....."}},   // И
  {0x42F, {".####", "#...#", "#...#", ".####", "..#.#", "#..#.", "#...#", "....."}},   // Я
};
static const int NCYRU = sizeof(CYRU) / sizeof(CYRU[0]);

inline char likeLower(uint32_t cp) {
  switch (cp) {
    case 0x430: return 'a'; case 0x435: return 'e'; case 0x43E: return 'o'; case 0x440: return 'p';
    case 0x441: return 'c'; case 0x443: return 'y'; case 0x445: return 'x'; case 0x451: return 'e';
    default: return 0;
  }
}
inline char likeUpper(uint32_t cp) {
  switch (cp) {
    case 0x410: return 'A'; case 0x412: return 'B'; case 0x415: return 'E'; case 0x41A: return 'K'; case 0x41C: return 'M';
    case 0x41D: return 'H'; case 0x41E: return 'O'; case 0x420: return 'P'; case 0x421: return 'C'; case 0x422: return 'T';
    case 0x425: return 'X';
    default: return 0;
  }
}

inline int& cyrDrawn() { static int n = 0; return n; }   // test hook: how many Cyrillic glyphs were drawn
inline int& cyrMissing() { static int n = 0; return n; }  // test hook: characters with no glyph (drawn as a gap)

inline void glyph(gx::Gfx& g, int x, int y, uint32_t cp, int s, uint16_t fg, uint16_t bg) {
  char like = likeUpper(cp);
  const Cyr* tab = CYR; int ntab = NCYR;
  for (int i = 0; i < NCYRU; i++) if (CYRU[i].cp == cp) { tab = CYRU; ntab = NCYRU; break; }
  if (!like && tab == CYR) {
    if (cp >= 0x410 && cp <= 0x42F) cp += 32;
    like = likeLower(cp);
  }
  if (like || cp < 128) {
    char t[2] = {like ? like : (char)cp, 0};
    g.text(x, y, s, fg, bg, t);
    if (cp == 0x451) { g.fillRect(x + 1 * s, y, s, s, fg); g.fillRect(x + 3 * s, y, s, s, fg); }   // yo: dots
    return;
  }
  cyrDrawn()++;
  if (bg != gx::NOBG) g.fillRect(x, y, 6 * s, 8 * s, bg);
  for (int i = 0; i < ntab; i++) if (tab[i].cp == cp) {
    for (int c = 0; c < 5; c++) {
      int r = 0;
      while (r < 8) {
        if (tab[i].rows[r][c] != '#') { r++; continue; }
        int r2 = r; while (r2 < 8 && tab[i].rows[r2][c] == '#') r2++;
        g.fillRect(x + c * s, y + r * s, s, (r2 - r) * s, fg);
        r = r2;
      }
    }
    return;
  }
  cyrMissing()++;
}

inline void dt(gx::Gfx& g, int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) {
  while (uint32_t cp = nextCp(s)) { glyph(g, x, y, cp, size, fg, bg); x += 6 * size; }
}
inline void ct(gx::Gfx& g, int cx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { dt(g, cx - tw(s, size) / 2, y, size, fg, bg, s); }
inline void rt(gx::Gfx& g, int rx, int y, int size, uint16_t fg, uint16_t bg, const char* s) { dt(g, rx - tw(s, size), y, size, fg, bg, s); }

}  // namespace dn
