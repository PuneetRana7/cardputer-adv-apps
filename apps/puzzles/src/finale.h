// Level 12: finale. A Morse riddle: the device plays a word in Morse, the player types it,
// then enters the six numbers that the word points to.
#pragma once
#include "common.h"
#include <ctype.h>
#include <stdlib.h>

namespace pz {

inline const char* morseOf(char c) {
  static const char* const L[26] = {
    ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--",
    "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.."};
  static const char* const D[10] = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."};
  if (c >= 'a' && c <= 'z') c -= 32;
  if (c >= 'A' && c <= 'Z') return L[c - 'A'];
  if (c >= '0' && c <= '9') return D[c - '0'];
  return "";
}

static const char* const FINALE_WORD = "PRIME";
static const int FINALE_CODE[6] = {2, 3, 5, 7, 11, 13};

inline bool wordMatches(const char* typed) {
  size_t n = strlen(FINALE_WORD);
  if (strlen(typed) != n) return false;
  for (size_t i = 0; i < n; i++) if (toupper((unsigned char)typed[i]) != FINALE_WORD[i]) return false;
  return true;
}

// Accepts "2 3 5 7 11 13" (any non-digit separators).
inline bool codeMatches(const char* typed) {
  int vals[8], n = 0;
  const char* p = typed;
  while (*p) {
    if (*p >= '0' && *p <= '9') {
      int v = 0;
      while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); if (v > 9999) v = 9999; p++; }
      if (n >= 8) return false;
      vals[n++] = v;
    } else p++;
  }
  if (n != 6) return false;
  for (int i = 0; i < 6; i++) if (vals[i] != FINALE_CODE[i]) return false;
  return true;
}

}  // namespace pz
