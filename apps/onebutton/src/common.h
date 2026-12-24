// Shared helpers (no Arduino dependencies).
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace ob {

constexpr int W = 240, H = 135, TOP = 14;  // screen size and the height of the HUD plate

struct Rng {
  uint32_t s = 2463534242u;
  void seed(uint32_t v) { s = v ? v : 1u; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
  float unit() { return (next() & 0xFFFFFF) / 16777216.f; }  // [0,1)
  float range(float a, float b) { return a + (b - a) * unit(); }
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Turns the raw "button is down" level into edge and long-press events. Call update() once per frame.
struct Btn {
  static const uint32_t LONG_MS = 500;
  bool held = false, pressed = false, released = false, longFired = false, shortRelease = false;
  uint32_t downAt = 0, heldMs = 0;
  bool firedThisPress = false;
  void update(bool h, uint32_t now) {
    pressed = h && !held;
    released = !h && held;
    longFired = false;
    shortRelease = released && !firedThisPress;
    if (pressed) { downAt = now; firedThisPress = false; }
    if (h) {
      heldMs = now - downAt;
      if (!firedThisPress && heldMs >= LONG_MS) { longFired = true; firedThisPress = true; }
    } else heldMs = 0;
    held = h;
  }
};

}  // namespace ob
