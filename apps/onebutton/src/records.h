// Best scores for the 8 games (NVS persistence format and update rules).
#pragma once
#include "common.h"

namespace ob {

constexpr int GAMES = 8;

struct Saved { uint8_t ver, pad[3]; uint32_t hi[GAMES]; uint32_t bestReact; };

struct Records {
  uint32_t hi[GAMES] = {0};
  uint32_t bestReact = 0;  // fastest duel reaction in ms, 0 = none (lower is better)

  // Returns true if score is a new record for that game.
  bool submit(int game, uint32_t score) {
    if (game < 0 || game >= GAMES || score == 0) return false;
    if (score > hi[game]) { hi[game] = score; return true; }
    return false;
  }
  bool submitReaction(uint32_t ms) {
    if (ms == 0) return false;
    if (!bestReact || ms < bestReact) { bestReact = ms; return true; }
    return false;
  }
};

inline Saved pack(const Records& r) {
  Saved s{}; s.ver = 1;
  for (int i = 0; i < GAMES; i++) s.hi[i] = r.hi[i];
  s.bestReact = r.bestReact;
  return s;
}
inline bool unpack(const Saved& s, Records& r) {
  if (s.ver != 1) return false;
  r = Records();
  for (int i = 0; i < GAMES; i++) r.hi[i] = s.hi[i];
  r.bestReact = s.bestReact;
  return true;
}

}  // namespace ob
