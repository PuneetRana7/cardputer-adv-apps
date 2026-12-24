// Shared helpers for the pure puzzle logic (no Arduino dependencies).
#pragma once
#include <stdint.h>
#include <string.h>

namespace pz {

struct Rng {
  uint32_t s = 2463534242u;
  void seed(uint32_t v) { s = v ? v : 1u; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
};

enum Dir : uint8_t { UP, DOWN, LEFT, RIGHT };
inline int dx(Dir d) { return d == LEFT ? -1 : d == RIGHT ? 1 : 0; }
inline int dy(Dir d) { return d == UP ? -1 : d == DOWN ? 1 : 0; }

}  // namespace pz
