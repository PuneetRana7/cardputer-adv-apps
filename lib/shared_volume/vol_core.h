// Shared volume: pure logic (no Arduino), unit-tested natively.
// One copy for every Cardputer ADV firmware. Level 0..10, saved in NVS namespace "vol" key "lvl".
// Level REFLVL (8) = the app's own base volume, 9..10 give headroom up to the hardware max of 255.
#pragma once
#include <stdint.h>

namespace vol {

constexpr int MAXL = 10;
constexpr int DEF_LEVEL = 8;
constexpr int REFLVL = 8;
constexpr uint32_t SHOW_MS = 1000;   // how long the bar stays on screen
constexpr uint32_t SAVE_MS = 800;    // NVS write this long after the last change (flash wear)

inline int clampLevel(int l) { return l < 0 ? 0 : (l > MAXL ? MAXL : l); }

// the app's own volume (0..255) scaled by the shared level; result is always 0..255
inline int scale(int base, int level) {
  level = clampLevel(level);
  if (base < 0) base = 0;
  if (base > 255) base = 255;
  int v = base * level / REFLVL;
  return v > 255 ? 255 : v;
}

// the click on a volume change (it was a full-scale square wave at the app's volume, too loud).
// It now plays on its own channel turned down to CLICK_CH_VOL/255 (~16 % of the old loudness) and lower in pitch.
constexpr int CLICK_CH = 7;
constexpr uint8_t CLICK_CH_VOL = 40;
constexpr uint32_t CLICK_MS = 25;
inline int clickFreq(int level) { return 500 + 60 * clampLevel(level); }   // 500..1100 Hz (was 700..1900)

inline bool isUpKey(char c) { return c == '=' || c == '+'; }
inline bool isDownKey(char c) { return c == '-' || c == '_'; }

// storage behind the NVS (a fake in tests)
struct Store {
  virtual int load(int def) = 0;
  virtual void save(int level) = 0;
  virtual ~Store() {}
};

struct State {
  int level = DEF_LEVEL;
  bool dirty = false;
  uint32_t changedAt = 0;
  uint32_t shownUntil = 0;

  void load(Store& s) { level = clampLevel(s.load(DEF_LEVEL)); dirty = false; }
  // delta +1/-1 (or any); the bar is shown even when the level is already at the edge
  bool change(int delta, uint32_t now) {
    int n = clampLevel(level + delta);
    shownUntil = now + SHOW_MS;
    if (n == level) return false;
    level = n; dirty = true; changedAt = now;
    return true;
  }
  void set(int l, uint32_t now) { int n = clampLevel(l); if (n != level) { level = n; dirty = true; changedAt = now; } }
  bool visible(uint32_t now) const { return (int32_t)(shownUntil - now) > 0; }
  // true exactly once when the bar has just run out (apps that redraw only on demand repaint then)
  bool takeExpired(uint32_t now, bool& wasShown) {
    if (wasShown && !visible(now)) { wasShown = false; return true; }
    if (visible(now)) wasShown = true;
    return false;
  }
  bool flush(Store& s, uint32_t now) {
    if (!dirty || (int32_t)(now - changedAt) < (int32_t)SAVE_MS) return false;
    s.save(level); dirty = false; return true;
  }
};

// filled bar segments for the overlay, 0..10
inline int barFill(int level) { return clampLevel(level); }

}  // namespace vol
