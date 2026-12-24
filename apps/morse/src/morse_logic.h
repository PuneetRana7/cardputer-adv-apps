// morse: pure logic (codec, key decoder, ESP-NOW framing). No Arduino, tested on the host: `pio test -e native`.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

// ---- code table (ITU) -------------------------------------------------------------------------------------
struct McCode { char ch; const char* pat; };
static const McCode MC_TABLE[] = {
  {'A', ".-"}, {'B', "-..."}, {'C', "-.-."}, {'D', "-.."}, {'E', "."}, {'F', "..-."}, {'G', "--."}, {'H', "...."},
  {'I', ".."}, {'J', ".---"}, {'K', "-.-"}, {'L', ".-.."}, {'M', "--"}, {'N', "-."}, {'O', "---"}, {'P', ".--."},
  {'Q', "--.-"}, {'R', ".-."}, {'S', "..."}, {'T', "-"}, {'U', "..-"}, {'V', "...-"}, {'W', ".--"}, {'X', "-..-"},
  {'Y', "-.--"}, {'Z', "--.."},
  {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"}, {'4', "....-"}, {'5', "....."}, {'6', "-...."},
  {'7', "--..."}, {'8', "---.."}, {'9', "----."},
  {'.', ".-.-.-"}, {',', "--..--"}, {'?', "..--.."}, {'\'', ".----."}, {'!', "-.-.--"}, {'/', "-..-."},
  {'(', "-.--."}, {')', "-.--.-"}, {'&', ".-..."}, {':', "---..."}, {';', "-.-.-."}, {'=', "-...-"},
  {'+', ".-.-."}, {'-', "-....-"}, {'_', "..--.-"}, {'"', ".-..-."}, {'$', "...-..-"}, {'@', ".--.-."},
};
#define MC_TABLE_N ((int)(sizeof(MC_TABLE) / sizeof(MC_TABLE[0])))

// Pattern for a character (case-insensitive), or nullptr if it has none.
inline const char* mc_pattern(char c) {
  c = (char)toupper((unsigned char)c);
  for (int i = 0; i < MC_TABLE_N; i++) if (MC_TABLE[i].ch == c) return MC_TABLE[i].pat;
  return nullptr;
}
// Character for a pattern like ".-", or 0 if unknown.
inline char mc_decode(const char* pat) {
  for (int i = 0; i < MC_TABLE_N; i++) if (strcmp(MC_TABLE[i].pat, pat) == 0) return MC_TABLE[i].ch;
  return 0;
}

// ---- timing ------------------------------------------------------------------------------------------------
// PARIS standard: one unit (a dot) lasts 1200 / wpm milliseconds.
inline int mc_unit_ms(int wpm) { if (wpm < 5) wpm = 5; if (wpm > 40) wpm = 40; return 1200 / wpm; }

struct McEvt { uint8_t on; uint8_t units; };   // on=1 tone, 0 silence

// Events for one character: dot=1, dash=3, 1 unit between symbols, 3 units after the letter.
// A space is 4 units (it follows a letter's 3, so a word gap is 7). Returns the count, 0 for an unknown character.
inline int mc_encode_char(char c, McEvt* out, int max) {
  if (c == ' ') { if (max < 1) return 0; out[0] = {0, 4}; return 1; }
  const char* p = mc_pattern(c);
  if (!p) return 0;
  int n = 0, L = (int)strlen(p);
  if (2 * L > max) return 0;
  for (int i = 0; i < L; i++) {
    out[n++] = {1, (uint8_t)(p[i] == '.' ? 1 : 3)};
    out[n++] = {0, (uint8_t)(i == L - 1 ? 3 : 1)};
  }
  return n;
}
// A whole string; unknown characters are skipped, repeated/leading spaces collapse. Returns the event count (0 on overflow).
inline int mc_encode(const char* s, McEvt* out, int max) {
  int n = 0; bool lastSpace = true;
  for (; *s; s++) {
    if (*s == ' ') { if (lastSpace) continue; lastSpace = true; }
    else if (!mc_pattern(*s)) continue;
    else lastSpace = false;
    McEvt tmp[16]; int k = mc_encode_char(*s, tmp, 16);
    if (n + k > max) return 0;
    for (int i = 0; i < k; i++) out[n++] = tmp[i];
  }
  return n;
}
inline int mc_total_units(const McEvt* e, int n) { int t = 0; for (int i = 0; i < n; i++) t += e[i].units; return t; }

// ---- decoding a hand key by press durations --------------------------------------------------------------
// Feed it each press length (ms) and, while idle, the silence since the last release. It adapts its dot length to your fist.
struct McKey { char pat[8]; int n; int unit; bool pendWord; bool bad; };

inline void mk_init(McKey& k, int wpm) { memset(&k, 0, sizeof k); k.unit = mc_unit_ms(wpm); }

inline void mk_press(McKey& k, int durMs) {
  if (durMs < 10) return;                                   // contact bounce
  bool dash = durMs >= 2 * k.unit;
  if (k.n < 7) k.pat[k.n++] = dash ? '-' : '.'; else k.bad = true;
  k.pat[k.n] = 0;
  int est = dash ? durMs / 3 : durMs;                        // what one unit would be
  k.unit = (3 * k.unit + est) / 4;
  if (k.unit < 30) k.unit = 30; if (k.unit > 240) k.unit = 240;
  k.pendWord = false;
}
// 0 = nothing yet, 1 = a letter is done (*out; '?' if the pattern is unknown), 2 = a word gap (*out = ' ').
inline int mk_poll(McKey& k, int silenceMs, char* out) {
  if (k.n > 0 && silenceMs >= 2 * k.unit) {
    char c = k.bad ? 0 : mc_decode(k.pat);
    *out = c ? c : '?';
    k.n = 0; k.pat[0] = 0; k.bad = false; k.pendWord = true;
    return 1;
  }
  if (k.n == 0 && k.pendWord && silenceMs >= 5 * k.unit) { k.pendWord = false; *out = ' '; return 2; }
  return 0;
}

// ---- ESP-NOW framing ---------------------------------------------------------------------------------------
// frame: 'M' 'C' tag_hi tag_lo seq len text[len]. The tag is a hash of the pair code: frames with another tag are ignored.
#define MC_MAX_TEXT 100
inline uint16_t mc_tag(int code) {
  char b[8]; snprintf(b, sizeof b, "%04d", code % 10000);
  uint32_t h = 2166136261u;
  for (const char* p = b; *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
  return (uint16_t)(h ^ (h >> 16));
}
inline int mc_pack(uint8_t* buf, uint16_t tag, uint8_t seq, const char* text) {
  int n = (int)strlen(text); if (n > MC_MAX_TEXT) n = MC_MAX_TEXT;
  buf[0] = 'M'; buf[1] = 'C'; buf[2] = tag >> 8; buf[3] = tag & 255; buf[4] = seq; buf[5] = (uint8_t)n;
  memcpy(buf + 6, text, n);
  return 6 + n;
}
// True if it is a valid frame for this tag; copies the text (NUL-terminated) and the sequence number.
inline bool mc_unpack(const uint8_t* buf, int len, uint16_t tag, uint8_t* seq, char* text, int cap) {
  if (len < 6 || buf[0] != 'M' || buf[1] != 'C') return false;
  if ((uint16_t)((buf[2] << 8) | buf[3]) != tag) return false;
  int n = buf[5];
  if (n > MC_MAX_TEXT || 6 + n != len || n + 1 > cap) return false;
  memcpy(text, buf + 6, n); text[n] = 0; *seq = buf[4];
  return true;
}
// Frames are sent twice; the second copy carries the same seq and must be dropped.
struct McDedupe { uint8_t last; bool have; };
inline bool mc_fresh(McDedupe& d, uint8_t seq) { if (d.have && d.last == seq) return false; d.have = true; d.last = seq; return true; }

// ---- small text ring for the screen -------------------------------------------------------------------------
// Keeps the last `cap-1` characters; push drops from the front.
inline void mc_tail_push(char* buf, int cap, char c) {
  int n = (int)strlen(buf);
  if (n >= cap - 1) { memmove(buf, buf + 1, n - 1); n--; }
  buf[n] = c; buf[n + 1] = 0;
}
