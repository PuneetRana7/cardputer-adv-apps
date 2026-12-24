// Level menu state: completion flags, best times, unlock rules and the cheat code.
#pragma once
#include "common.h"

namespace pz {

constexpr int LEVELS = 12;

struct Saved { uint8_t ver; uint8_t pad; uint16_t done; uint32_t best[LEVELS]; };

struct Progress {
  uint16_t done = 0;           // bit i = level i completed
  uint32_t best[LEVELS] = {0}; // best time in ms, 0 = none
  bool cheat = false;          // all levels open (not saved)

  bool unlocked(int i) const { return i >= 0 && i < LEVELS && (cheat || i == 0 || (done >> (i - 1)) & 1); }
  bool isDone(int i) const { return (done >> i) & 1; }
  int completed() const { int c = 0; for (int i = 0; i < LEVELS; i++) c += isDone(i); return c; }
  // Record a win. Returns true if it is a new best time.
  bool complete(int i, uint32_t ms) {
    done |= (1u << i);
    if (ms == 0) ms = 1;
    if (!best[i] || ms < best[i]) { best[i] = ms; return true; }
    return false;
  }
};

inline Saved pack(const Progress& p) {
  Saved s{}; s.ver = 1; s.done = p.done;
  for (int i = 0; i < LEVELS; i++) s.best[i] = p.best[i];
  return s;
}
inline bool unpack(const Saved& s, Progress& p) {
  if (s.ver != 1 || (s.done & ~((1u << LEVELS) - 1))) return false;
  p = Progress(); p.done = s.done;
  for (int i = 0; i < LEVELS; i++) p.best[i] = s.best[i];
  return true;
}

// Typing "open" on the menu opens every level.
struct CheatMatcher {
  static constexpr const char* CODE = "open";
  int n = 0;
  bool feed(char c) {
    if (c >= 'A' && c <= 'Z') c += 32;
    if (c == CODE[n]) { if (++n == 4) { n = 0; return true; } }
    else n = (c == CODE[0]) ? 1 : 0;
    return false;
  }
};

}  // namespace pz
