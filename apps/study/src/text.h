// Text for a Latin-only built-in font: UTF-8 decoding, own Russian (lowercase) glyphs and accent marks for Spanish,
// answer normalisation. Generic over the canvas type G (M5Canvas on the device, a command recorder on the host).
#pragma once
#include <stdint.h>
#include <string.h>

namespace st {

// Decode one UTF-8 code point, advance the pointer. Bad bytes give '?'.
inline uint32_t nextCp(const char*& s) {
  const uint8_t* p = (const uint8_t*)s;
  uint32_t c = p[0];
  if (c == 0) return 0;
  if (c < 0x80) { s += 1; return c; }
  if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { s += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
  if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { s += 3; return ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); }
  s += 1; return '?';
}

inline int cpCount(const char* s) { int n = 0; while (nextCp(s)) n++; return n; }
inline int textWidth(const char* s, int size) { return cpCount(s) * 6 * size; }

// Russian lowercase letters that look like a Latin letter use the Latin glyph.
struct Cyr { uint32_t cp; const char* rows[8]; };
// 5 columns x 8 rows ('#' = pixel). x-height rows 2..6, tall letters from row 0, tails on row 7.
static const Cyr CYR[] = {
  {0x431, {"..###", ".#...", "#....", "####.", "#...#", "#...#", ".###.", "....."}},   // б
  {0x432, {".....", ".....", "####.", "#...#", "####.", "#...#", "####.", "....."}},   // в
  {0x433, {".....", ".....", "####.", "#....", "#....", "#....", "#....", "....."}},   // г
  {0x434, {".....", ".....", "..##.", ".#.#.", ".#.#.", ".#.#.", "#####", "#...#"}},   // д
  {0x436, {".....", ".....", "#.#.#", "#.#.#", ".###.", "#.#.#", "#.#.#", "....."}},   // ж
  {0x437, {".....", ".....", "####.", "....#", "..##.", "....#", "####.", "....."}},   // з
  {0x438, {".....", ".....", "#...#", "#..##", "#.#.#", "##..#", "#...#", "....."}},   // и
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

// Cyrillic -> Latin look-alike (drawn with the built-in font).
inline char cyrLike(uint32_t cp) {
  switch (cp) {
    case 0x430: return 'a'; case 0x435: return 'e'; case 0x43E: return 'o'; case 0x440: return 'p';
    case 0x441: return 'c'; case 0x443: return 'y'; case 0x445: return 'x'; case 0x451: return 'e';
    case 0x439: return 0;   // handled as и + mark
    default: return 0;
  }
}
inline uint32_t lowerCp(uint32_t cp) {
  if (cp >= 0x410 && cp <= 0x42F) return cp + 32;
  if (cp == 0x401) return 0x451;
  if (cp >= 'A' && cp <= 'Z') return cp + 32;
  return cp;
}

enum Mark { M_NONE, M_ACUTE, M_TILDE, M_DIAER, M_BREVE, M_DOTS };
// Latin letters with accents (Spanish) and ё/й: base glyph + mark.
inline bool decompose(uint32_t cp, uint32_t& base, Mark& m) {
  switch (cp) {
    case 0xE1: base = 'a'; m = M_ACUTE; return true;  case 0xE9: base = 'e'; m = M_ACUTE; return true;
    case 0xED: base = 'i'; m = M_ACUTE; return true;  case 0xF3: base = 'o'; m = M_ACUTE; return true;
    case 0xFA: base = 'u'; m = M_ACUTE; return true;  case 0xFC: base = 'u'; m = M_DIAER; return true;
    case 0xF1: base = 'n'; m = M_TILDE; return true;
    case 0xC1: base = 'A'; m = M_ACUTE; return true;  case 0xC9: base = 'E'; m = M_ACUTE; return true;
    case 0xD3: base = 'O'; m = M_ACUTE; return true;  case 0xDA: base = 'U'; m = M_ACUTE; return true;
    case 0xD1: base = 'N'; m = M_TILDE; return true;
    case 0x451: base = 'e'; m = M_DOTS; return true;
    case 0x439: base = 0x438; m = M_BREVE; return true;
    default: return false;
  }
}

// Fold a code point for comparing typed answers: lowercase ASCII, accents removed.
inline char foldCp(uint32_t cp) {
  uint32_t b; Mark m;
  if (decompose(cp, b, m) && b < 128) cp = b;
  if (cp >= 'A' && cp <= 'Z') cp += 32;
  return cp < 128 ? (char)cp : '?';
}
// Fold a whole string into out (letters, digits and single spaces only).
inline int foldStr(const char* s, char* out, int cap) {
  int n = 0; bool sp = true;
  while (uint32_t cp = nextCp(s)) {
    char c = foldCp(cp);
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    if (ok) { if (n < cap - 1) out[n++] = c; sp = false; }
    else if (!sp && (c == ' ' || c == '-')) { if (n < cap - 1) out[n++] = ' '; sp = true; }
  }
  while (n > 0 && out[n - 1] == ' ') n--;
  out[n] = 0;
  return n;
}
inline bool isArticle(const char* a, int n) {
  return (n == 2 && (!strncmp(a, "el", 2) || !strncmp(a, "la", 2))) || (n == 3 && (!strncmp(a, "los", 3) || !strncmp(a, "las", 3)));
}
// Typed answer vs target. Case and accents do not matter; a Spanish noun may be typed without its article.
inline bool sameAnswer(const char* typed, const char* target) {
  char a[48], b[48];
  foldStr(typed, a, sizeof a); foldStr(target, b, sizeof b);
  if (!a[0]) return false;
  if (!strcmp(a, b)) return true;
  const char* sp = strchr(b, ' ');
  if (sp && isArticle(b, (int)(sp - b)) && !strcmp(a, sp + 1)) return true;
  return false;
}

// ---- drawing ----
template <class G> inline void pix(G& g, int x, int y, int col, int row, int s, uint16_t fg) { g.fillRect(x + col * s, y + row * s, s, s, fg); }

template <class G> inline void drawMark(G& g, int x, int y, int s, Mark m, uint16_t fg) {
  switch (m) {
    case M_ACUTE: pix(g, x, y, 3, 0, s, fg); pix(g, x, y, 2, 1, s, fg); break;
    case M_TILDE: pix(g, x, y, 1, 1, s, fg); pix(g, x, y, 2, 0, s, fg); pix(g, x, y, 3, 0, s, fg); pix(g, x, y, 4, 1, s, fg); break;
    case M_DIAER: case M_DOTS: pix(g, x, y, 1, 0, s, fg); pix(g, x, y, 3, 0, s, fg); break;
    case M_BREVE: pix(g, x, y, 1, 0, s, fg); pix(g, x, y, 3, 0, s, fg); pix(g, x, y, 2, 1, s, fg); break;
    default: break;
  }
}

template <class G> inline void drawGlyph(G& g, int x, int y, uint32_t cp, int s, uint16_t fg, uint16_t bg) {
  if ((cp >= 0x410 && cp <= 0x42F) || cp == 0x401) cp = lowerCp(cp);   // Russian capitals use the lowercase glyphs
  uint32_t base = cp; Mark m = M_NONE;
  decompose(cp, base, m);
  char like = cyrLike(base);
  if (like) base = (uint32_t)like;
  if (base < 128) {
    char t[2] = {(char)base, 0};
    g.setTextSize(s); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(t);
  } else {
    g.fillRect(x, y, 6 * s, 8 * s, bg);
    for (int i = 0; i < NCYR; i++) if (CYR[i].cp == base) {
      for (int c = 0; c < 5; c++) {
        int r = 0;
        while (r < 8) {
          if (CYR[i].rows[r][c] != '#') { r++; continue; }
          int r2 = r; while (r2 < 8 && CYR[i].rows[r2][c] == '#') r2++;
          g.fillRect(x + c * s, y + r * s, s, (r2 - r) * s, fg);
          r = r2;
        }
      }
      break;
    }
  }
  if (m != M_NONE) drawMark(g, x, y, s, m, fg);
}

// Draw UTF-8 text, returns the x after the last glyph.
template <class G> inline int drawText(G& g, int x, int y, const char* s, int size, uint16_t fg, uint16_t bg) {
  while (uint32_t cp = nextCp(s)) { drawGlyph(g, x, y, cp, size, fg, bg); x += 6 * size; }
  return x;
}
template <class G> inline void drawCentered(G& g, int cx, int y, const char* s, int size, uint16_t fg, uint16_t bg) {
  drawText(g, cx - textWidth(s, size) / 2, y, s, size, fg, bg);
}
template <class G> inline void drawRight(G& g, int xr, int y, const char* s, int size, uint16_t fg, uint16_t bg) {
  drawText(g, xr - textWidth(s, size), y, s, size, fg, bg);
}

}  // namespace st
