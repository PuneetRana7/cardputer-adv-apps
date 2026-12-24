// coinflip logic (no hardware): unbiased random numbers, per-mode statistics, the roll animation clock,
// the shake detector and the saved-state layout. Everything here is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace cf {

enum Mode : uint8_t { COIN, YESNO, D6, D20, DD6, NMODES };
constexpr int HIST = 20;

// Number of distinct outcomes in a mode. Outcome index: coin 0 heads / 1 tails, yes-no 0 yes / 1 no,
// d6 0..5 = face 1..6, d20 0..19 = 1..20, 2d6 0..10 = sum 2..12.
inline int outcomes(Mode m) {
  switch (m) { case COIN: case YESNO: return 2; case D6: return 6; case D20: return 20; default: return 11; }
}
inline int faceValue(Mode m, int idx) { return (m == COIN || m == YESNO) ? idx : (m == DD6 ? idx + 2 : idx + 1); }
inline bool isFlip(Mode m) { return m == COIN || m == YESNO; }

// ---- random numbers ----
// src returns 32 random bits (esp_random on the device). below() is exactly uniform: values from the biased
// tail of the 32-bit range are thrown away instead of being folded with a modulo.
struct Rng {
  uint32_t (*src)() = nullptr;
  uint32_t below(uint32_t n) {
    if (n <= 1) return 0;
    uint32_t lim = (uint32_t)(0u - n) % n;   // 2^32 mod n: the first `lim` raw values are discarded
    uint32_t r;
    do { r = src(); } while (r < lim);
    return r % n;
  }
};

// ---- statistics ----
struct Stats {
  uint32_t total = 0, sum = 0;
  uint32_t cnt[20] = {0};
  uint16_t streak = 0, best = 0;   // run of identical results, longest run
  uint8_t last = 0;                // outcome of the run
  uint8_t hn = 0;                  // history length (<= HIST), oldest first
  uint8_t hist[HIST] = {0};

  void add(Mode m, int idx) {
    if (idx < 0 || idx >= outcomes(m)) return;
    total++; sum += faceValue(m, idx); cnt[idx]++;
    if (streak > 0 && last == idx) streak++; else { streak = 1; last = (uint8_t)idx; }
    if (streak > best) best = streak;
    if (hn == HIST) { memmove(hist, hist + 1, HIST - 1); hn = HIST - 1; }
    hist[hn++] = (uint8_t)idx;
  }
  void clear() { *this = Stats(); }
  bool sane(Mode m) const {
    if (hn > HIST || streak > total || best > total || (total && last >= outcomes(m))) return false;
    for (int i = 0; i < hn; i++) if (hist[i] >= outcomes(m)) return false;
    uint64_t c = 0;
    for (int i = 0; i < 20; i++) { if (i >= outcomes(m) && cnt[i]) return false; c += cnt[i]; }
    return c == total;
  }
};

struct Settings { uint8_t lang = 0, sound = 1, mode = 0; };   // lang 0 Russian, 1 English
struct Saved {
  uint8_t ver = 1; Settings set; Stats st[NMODES];
};
inline bool valid(const Saved& s) {
  if (s.ver != 1 || s.set.lang > 1 || s.set.sound > 1 || s.set.mode >= NMODES) return false;
  for (int i = 0; i < NMODES; i++) if (!s.st[i].sane((Mode)i)) return false;
  return true;
}

// ---- roll animation ----
// The result is drawn first (Rng), the animation only plays it back. Flip modes spin a coin `k` half-turns with an
// ease-out, so it ends on the drawn side; dice modes flicker through faces that slow down and land on the result.
constexpr float PI_F = 3.14159265f;
struct Roll {
  bool active = false, finished = false;
  float t = 0, dur = 1.8f;
  Mode mode = COIN;
  int res = 0, a = 0, b = 0;        // outcome index; for 2d6 the two dice (0..5)
  int startFace = 0, k = 9, salt = 0, nsteps = 16, prevStep = 0, ticks = 0;

  void begin(Mode m, int result, int da, int db, int start, int extra, int saltv) {
    mode = m; res = result; a = da; b = db; startFace = start & 1; salt = saltv & 0xFFFF;
    active = true; finished = false; t = 0; ticks = 0; prevStep = 0;
    if (isFlip(m)) { dur = 1.8f; k = 8 + 2 * (extra % 3) + ((start ^ result) & 1); }
    else { dur = 1.3f; nsteps = 16; }
  }
  float u() const { float x = t / dur; return x > 1 ? 1 : x; }
  float e() const { float r = 1 - u(); return 1 - r * r * r; }
  float angle() const { return active ? e() * k * PI_F : (float)k * PI_F; }
  float lift() const { float x = u(); return active ? 4 * x * (1 - x) : 0; }   // 0..1 toss height
  int step() const { return isFlip(mode) ? (int)floorf(angle() / PI_F + 0.5f) : (int)floorf(e() * nsteps); }
  // which side the coin shows: flips every half-turn
  int face() const { return active ? (startFace ^ (step() & 1)) : res; }
  // die face index (0..5) shown for die `which` (0 or 1), mid-roll flicker included
  int dieFace(int which) const {
    int fin = which ? b : a;
    if (!active || step() >= nsteps - 1) return fin;
    int n = outcomes(D6);
    int v = (salt + step() * 7 + which * 3) % n;
    return v;
  }
  // d20 value index shown
  int d20Face() const {
    if (!active || step() >= nsteps - 1) return res;
    return (salt * 3 + step() * 11) % 20;
  }
  void update(float dt) {
    if (!active) return;
    t += dt;
    int s = step();
    if (s > prevStep) { ticks += (s - prevStep > 3 ? 3 : s - prevStep); prevStep = s; }
    if (t >= dur) { active = false; finished = true; }
  }
  void skip() { if (active) { t = dur; update(0); } }
  int takeTicks() { int n = ticks; ticks = 0; return n; }
};

// ---- shake detector ----
// Works on the change from a slowly following "neutral" pose, not on the absolute angle: holding the device in any
// orientation, or tilting it slowly, never triggers. A shake is >= 3 samples whose distance from the neutral
// vector exceeds `thr` (g) inside `win` ms, with at least one reversal of direction (a one-way flick of the wrist
// is not a shake).
struct Shake {
  float thr = 0.8f;
  uint32_t win = 450, cooldown = 1200;
  float bx = 0, by = 0, bz = 0;
  bool init = false;
  uint32_t first = 0, lastFire = 0;
  int hits = 0, rev = 0;
  float px = 0, py = 0, pz = 0;
  uint32_t lastT = 0;

  void reset() { init = false; hits = 0; rev = 0; }
  // dt-aware low-pass: the neutral pose follows in about 0.6 s
  bool feed(float ax, float ay, float az, uint32_t now) {
    if (!init) { bx = ax; by = ay; bz = az; init = true; lastT = now; lastFire = now - cooldown; hits = 0; rev = 0; return false; }
    float dt = (now - lastT) / 1000.0f; lastT = now;
    if (dt > 0.2f) dt = 0.2f;
    float dx = ax - bx, dy = ay - by, dz = az - bz;
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    float al = dt / 0.6f; if (al > 1) al = 1;
    bx += dx * al; by += dy * al; bz += dz * al;
    if (d > thr) {
      if (hits == 0 || now - first > win) { hits = 0; rev = 0; first = now; }
      else if (dx * px + dy * py + dz * pz < 0) rev++;
      px = dx; py = dy; pz = dz;
      hits++;
      if (hits >= 3 && rev >= 1 && now - lastFire >= cooldown) { hits = 0; rev = 0; lastFire = now; return true; }
    }
    return false;
  }
};

}  // namespace cf
