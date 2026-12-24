// cruise logic (no hardware): the looping track (curves and hills), the car physics (gas, brake, steering, the drift
// outwards in turns, off-road), traffic and overtakes, roadside obstacles, checkpoints against the clock, score and the saved
// layout. Everything here is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace cr {

// ---- world (Jake Gordon style pseudo-3D units) ----
constexpr float SEGL = 200.f;        // length of one road segment
constexpr float ROADW = 920.f;       // half width of the road
constexpr float CAMH = 1000.f;       // camera height above the road
constexpr float DEPTH = 0.84f;       // camera depth (1 / tan(fov / 2))
constexpr int NSEG = 1800;           // segments in one lap
constexpr float LEN = NSEG * SEGL;   // lap length
constexpr float MAXSP = 7000.f;      // top speed, world units per second (35 segments per second, 260 km/h)
constexpr float M_PER_U = 0.0103f;   // metres per world unit (7000 u/s = 72 m/s = 260 km/h)
constexpr int CPSEG = 500;           // segments between two checkpoints
constexpr float CP_LEN = CPSEG * SEGL;
constexpr float START_TIME = 26.f, BONUS0 = 24.f, BONUS_MIN = 15.f;
constexpr float LANE[3] = {-0.66f, 0.f, 0.66f};
constexpr int NCAR = 9;
constexpr float COUNT_T = 3.0f;

inline uint32_t hash32(uint32_t a) {
  a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return a;
}
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float easeIn(float a, float b, float p) { return a + (b - a) * p * p; }
inline float easeOut(float a, float b, float p) { return a + (b - a) * (1 - (1 - p) * (1 - p)); }
inline float easeInOut(float a, float b, float p) { return a + (b - a) * (-cosf(p * 3.14159265f) / 2 + 0.5f); }

// ---- the track ----
struct Section { int enter, hold, leave; float curve, hill; };   // hill: height change in segment lengths
static const Section SECTIONS[] = {
  {25, 25, 25, 0, 0},        {30, 45, 30, 3, 0},       {25, 30, 25, 0, 24},    {30, 40, 30, -3, 0},
  {25, 25, 25, 0, -24},      {20, 30, 20, 4.5f, 0},    {20, 20, 20, -4.5f, 12}, {30, 40, 30, 0, -12},
  {30, 60, 30, 2, 20},       {25, 45, 25, -3.5f, -20}, {20, 25, 20, 0, 0},     {20, 25, 20, 3.5f, 0},
  {15, 15, 15, -3.5f, 0},    {15, 15, 15, 3.5f, 0},    {30, 50, 30, -2, 30},   {30, 60, 30, 4, -30},
  {25, 40, 25, -4.5f, 0},    {25, 25, 25, 0, 18},      {40, 60, 40, 3, -18},   {20, 30, 20, -3, 0},
};

struct Track {
  float curve[NSEG];
  float y[NSEG + 1];
  Track() {
    int n = 0; float lastY = 0;
    auto add = [&](int e, int h, int l, float c, float hill) {
      int total = e + h + l; float startY = lastY, endY = startY + hill * SEGL;
      for (int i = 0; i < total && n < NSEG; i++, n++) {
        curve[n] = i < e ? easeIn(0, c, (float)i / e) : i < e + h ? c : easeOut(c, 0, (float)(i - e - h) / l);
        y[n] = easeInOut(startY, endY, (float)i / total);
      }
      lastY = endY;
    };
    for (const auto& s : SECTIONS) add(s.enter, s.hold, s.leave, s.curve, s.hill);
    int rest = NSEG - n;                       // the rest of the lap: a straight that brings the road back to height 0
    if (rest > 0) add(rest / 3, rest - 2 * (rest / 3), rest / 3, 0, -lastY / SEGL);
    while (n < NSEG) { curve[n] = 0; y[n] = 0; n++; }
    y[NSEG] = y[0];
  }
};
inline const Track& track() { static Track t; return t; }
inline int segOf(float z) { int i = (int)floorf(z / SEGL); i %= NSEG; return i < 0 ? i + NSEG : i; }
inline float wrapZ(float z) { z = fmodf(z, LEN); return z < 0 ? z + LEN : z; }
inline float relZ(float a, float b) { float d = a - b; return d - LEN * floorf(d / LEN + 0.5f); }   // a - b in (-LEN/2, LEN/2]
inline float roadY(float z) {
  const Track& t = track(); int i = segOf(z); float p = (wrapZ(z) - i * SEGL) / SEGL;
  return t.y[i] + (t.y[i + 1] - t.y[i]) * p;
}
inline float roadCurve(float z) { return track().curve[segOf(z)]; }

// ---- roadside ----
enum Spr : uint8_t { S_NONE, S_PALM, S_PINE, S_BUSH, S_ROCK, S_CACTUS, S_CHEV, S_BILL, S_POST };
struct Obj { uint8_t kind = S_NONE; float off = 0; bool solid = false; };   // off: distance from the road centre in half widths
inline int zoneOf(int seg) { return (seg / 300) % 3; }   // 0 palms and green, 1 desert, 2 pines
inline Obj objAt(int seg, int side) {   // side -1 left, +1 right
  Obj o; seg = ((seg % NSEG) + NSEG) % NSEG;
  float c = track().curve[seg];
  if (fabsf(c) >= 2.5f && seg % 4 == 0 && side == (c > 0 ? -1 : 1)) { o.kind = S_CHEV; o.off = 1.28f; o.solid = true; return o; }
  if (seg % 75 == 37 && ((hash32(seg) >> 5) & 1) == (uint32_t)(side > 0)) { o.kind = S_BILL; o.off = 1.9f; o.solid = true; return o; }
  uint32_t h = hash32((uint32_t)seg * 2 + (side > 0) + 977);
  if (h % 9 != 0) return o;
  int z = zoneOf(seg), r = (h >> 8) % 6;
  o.off = 1.32f + ((h >> 16) & 255) / 255.f * 1.3f;
  if (z == 0) { o.kind = r < 3 ? S_PALM : r < 5 ? S_BUSH : S_ROCK; }
  else if (z == 1) { o.kind = r < 2 ? S_CACTUS : r < 4 ? S_ROCK : r < 5 ? S_BUSH : S_POST; }
  else { o.kind = r < 4 ? S_PINE : r < 5 ? S_BUSH : S_ROCK; }
  o.solid = o.kind != S_BUSH;
  return o;
}

// ---- traffic ----
struct Car {
  float z = 0, x = 0, v = 0;
  uint8_t col = 0; bool alive = false, passed = false;
  float hit = 0;   // after a crash: the car wobbles for a moment
};

// ---- random numbers, exactly uniform (as in the other apps): src returns 32 random bits ----
struct Rng {
  uint32_t (*src)() = nullptr;
  uint32_t below(uint32_t n) {
    if (n <= 1) return 0;
    uint32_t lim = (uint32_t)(0u - n) % n, r;
    do { r = src(); } while (r < lim);
    return r % n;
  }
  float unit() { return (src() >> 8) / 16777216.f; }
};

enum Event : uint32_t { EV_CP = 1, EV_PASS = 2, EV_CRASH = 4, EV_OVER = 8, EV_GO = 16, EV_BEEP = 32, EV_TREE = 64 };

struct Ctl { bool gas = false, brake = false; float steer = 0; };   // steer -1 (left) .. 1 (right), analog from the tilt

struct Game {
  enum Phase : uint8_t { COUNT, RUN, OVER };
  Phase phase = COUNT;
  float countT = COUNT_T;
  float z = 0, x = 0, speed = 0, steer = 0;
  float time = START_TIME;
  double distU = 0;                  // everything driven, world units
  int cp = 0;                        // checkpoints reached
  uint32_t passes = 0, crashes = 0;
  float skid = 0;                    // 0..1: tyres sliding in a turn
  float crashT = 0;                  // after a crash: no new crashes, the car flickers
  float spinT = 0;                   // spin animation
  bool offroad = false;
  float lastBonus = 0;               // time added at the last checkpoint
  float cpFlash = 0;
  uint32_t ev = 0;                   // events since the app last cleared them
  float spawnT = 0;
  float tall = 0;                    // seconds since the start of the run
  Car cars[NCAR];
  Rng rng;

  float sp() const { return speed / MAXSP; }
  int kmh() const { return (int)(speed / MAXSP * 260.f + 0.5f); }
  uint32_t meters() const { return (uint32_t)(distU * M_PER_U); }
  uint32_t score() const { return meters() + passes * 50; }
  float nextCpDist() const { return (float)((cp + 1) * (double)CP_LEN - distU); }   // world units to the next gate
  static float bonusFor(int n) { float b = BONUS0 - (n - 1); return b < BONUS_MIN ? BONUS_MIN : b; }
  int traffic() const { int n = 0; for (auto& c : cars) if (c.alive) n++; return n; }
  int wantCars() const { return 4 + (cp < 4 ? cp : 4); }

  void reset() { Rng r = rng; *this = Game(); rng = r; spawnT = 0.3f; seedTraffic(); }
  // a few cars already standing on the road at the start (they begin to move with the green light)
  void seedTraffic() {
    for (int i = 0; i < 4; i++) {
      float xx = LANE[rng.below(3)], zz = wrapZ(z + (22 + rng.below(40)) * SEGL);
      if (!laneFree(zz, xx)) continue;
      for (auto& c : cars) if (!c.alive) {
        c.alive = true; c.passed = false; c.hit = 0; c.x = xx; c.z = zz;
        c.v = MAXSP * (0.30f + 0.28f * rng.unit()); c.col = (uint8_t)rng.below(6); break;
      }
    }
  }

  // ---- traffic ----
  bool laneFree(float zz, float xx) const {
    for (auto& c : cars) if (c.alive && fabsf(c.x - xx) < 0.3f && fabsf(relZ(c.z, zz)) < 14 * SEGL) return false;
    return true;
  }
  void spawnCar(Car& c) {
    for (int tries = 0; tries < 6; tries++) {
      float xx = LANE[rng.below(3)];
      float zz = wrapZ(z + (66 + rng.below(20)) * SEGL);
      if (!laneFree(zz, xx)) continue;
      c.alive = true; c.passed = false; c.hit = 0; c.x = xx; c.z = zz;
      c.v = MAXSP * (0.30f + 0.28f * rng.unit() + 0.015f * (cp < 6 ? cp : 6));
      c.col = (uint8_t)rng.below(6);
      return;
    }
  }
  void updTraffic(float dt) {
    for (auto& c : cars) if (c.alive) {
      c.z = wrapZ(c.z + c.v * dt);
      if (c.hit > 0) c.hit -= dt;
      float d = relZ(c.z, z);
      if (d < -14 * SEGL || d > 90 * SEGL) c.alive = false;
      else if (!c.passed && d < -SEGL * 0.6f) { c.passed = true; passes++; ev |= EV_PASS; }
    }
    spawnT -= dt;
    if (spawnT <= 0 && traffic() < wantCars()) {
      for (auto& c : cars) if (!c.alive) { spawnCar(c); break; }
      spawnT = 0.35f + 0.5f * rng.unit();
    }
  }

  void crash(bool tree) {
    if (crashT > 0) return;
    crashes++; crashT = 1.4f; spinT = 0.9f;
    speed = speed < MAXSP * 0.12f ? speed : MAXSP * 0.12f;
    ev |= EV_CRASH | (tree ? EV_TREE : 0);
  }

  // one physics step (dt <= about 0.05)
  void step(float dt, const Ctl& in) {
    if (phase == COUNT) {
      float before = countT; countT -= dt;
      if ((int)ceilf(countT) != (int)ceilf(before) && countT > 0) ev |= EV_BEEP;
      steer = 0; speed = 0;
      if (countT <= 0) { phase = RUN; ev |= EV_GO; }
      return;
    }
    if (crashT > 0) crashT -= dt;
    if (spinT > 0) spinT -= dt;
    if (cpFlash > 0) cpFlash -= dt;
    bool over = phase == OVER;
    Ctl c = in; if (over) { c.gas = false; c.brake = true; c.steer = 0; }
    float s = sp();

    // steering is smoothed: keys ramp up fast, the tilt follows closely
    float rate = 7.5f;
    float d = clampf(c.steer, -1.f, 1.f) - steer;
    steer += clampf(d, -rate * dt, rate * dt);

    // speed
    if (c.gas && !c.brake) speed += MAXSP * (0.34f - 0.21f * s) * dt;
    else speed -= MAXSP * (c.brake ? 0.62f : 0.09f) * dt;
    offroad = fabsf(x) > 1.05f;
    if (offroad && speed > MAXSP * 0.25f) speed -= MAXSP * 0.55f * dt;
    float slope = (roadY(z + SEGL * 2) - roadY(z)) / (SEGL * 2);   // uphill is positive
    speed -= slope * MAXSP * 0.45f * dt * (0.3f + s);
    // sliding in a turn costs speed
    speed -= MAXSP * 0.20f * skid * dt;
    speed = clampf(speed, 0.f, MAXSP);
    s = sp();

    // sideways: the steering against the push outwards (centrifugal); at the limit the tyres slide and the push grows
    float curve = roadCurve(z);
    float demand = fabsf(curve) * s * s;
    float skidTarget = clampf((demand - 2.4f) / 1.8f, 0.f, 1.f);
    if (fabsf(steer) > 0.7f && s > 0.7f) skidTarget = skidTarget > 0.35f ? skidTarget : 0.35f;
    skid += clampf(skidTarget - skid, -3.f * dt, 5.f * dt);
    float push = 2.f * s * s * curve * 0.25f * (1.f + 0.6f * skid);
    float dx = dt * 2.2f * s * steer;
    x += dx - dt * push;
    if (x < -2.7f) x = -2.7f;
    if (x > 2.7f) x = 2.7f;

    // moving
    float adv = speed * dt;
    z = wrapZ(z + adv); distU += adv;
    if (!over) {
      tall += dt;
      time -= dt;
      int idx = (int)(distU / CP_LEN);
      if (idx > cp) {
        cp = idx; lastBonus = bonusFor(cp); time += lastBonus; cpFlash = 2.2f; ev |= EV_CP;
      }
      if (time <= 0) { time = 0; phase = OVER; ev |= EV_OVER; }
    }
    updTraffic(dt);

    // crashes: into a car or a roadside object
    if (!over && crashT <= 0) {
      for (auto& cr_ : cars) if (cr_.alive && cr_.hit <= 0) {
        float dz = relZ(cr_.z, z), dxx = cr_.x - x;
        if (dz > -SEGL * 0.9f && dz < SEGL * 1.1f && fabsf(dxx) < 0.34f) {
          cr_.hit = 1.2f;
          x -= (dxx >= 0 ? 1 : -1) * 0.22f;
          if (speed > cr_.v * 0.5f) speed = cr_.v * 0.5f;
          crash(false);
          break;
        }
      }
      if (fabsf(x) > 1.2f) {
        int sg = segOf(z);
        for (int k = 0; k < 2 && crashT <= 0; k++) {
          int side = x < 0 ? -1 : 1;
          Obj o = objAt(sg + k, side);
          if (o.solid && fabsf(x - side * o.off) < 0.3f) { x -= side * 0.45f; crash(true); }
        }
      }
    }
  }
};

// ---- saved state ----
struct Settings { uint8_t lang = 1, sound = 1, tilt = 0; };   // lang 0 = RU, 1 = EN (English by default, as in the other apps)

struct Saved {
  uint8_t ver = 1; Settings set; uint8_t bestCp = 0;
  uint32_t best = 0, bestMeters = 0, runs = 0;
};
inline bool valid(const Saved& s) {
  return s.ver == 1 && s.set.lang <= 1 && s.set.sound <= 1 && s.set.tilt <= 1 && s.best < 10000000 && s.bestMeters < 10000000 && s.bestCp < 200;
}

}  // namespace cr
