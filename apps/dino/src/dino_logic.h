// Pure game logic for the runner. No Arduino/M5 dependencies: unit-testable on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>

namespace dino {

constexpr int W = 240, H = 135;
constexpr int GROUND = 112;          // y of the ground line
constexpr int DINO_X = 24;
constexpr int STAND_W = 18, STAND_H = 22;
constexpr int DUCK_W = 24, DUCK_H = 12;
constexpr int MAX_OBS = 4;
constexpr float GRAVITY = 1500.f;    // px/s^2
constexpr float JUMP_V = 460.f;      // px/s
constexpr float START_SPEED = 120.f; // px/s
constexpr float MAX_SPEED = 380.f;
constexpr float ACCEL = 4.f;         // px/s per second

enum ObsType : uint8_t { CACTUS_S, CACTUS_L, BIRD_LOW, BIRD_HIGH };

struct Obstacle {
  bool active = false;
  ObsType type = CACTUS_S;
  float x = 0;
  int w = 0, h = 0, y = 0;  // y = top edge
};

struct Input { bool jump = false; bool duck = false; };

struct Rect { int x, y, w, h; };

inline bool overlap(const Rect& a, const Rect& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

struct Game {
  float dy = 0;        // height above ground (>=0)
  float vy = 0;
  bool ducking = false;
  bool alive = true;
  float speed = START_SPEED;
  float dist = 0;      // px travelled
  uint32_t score = 0;
  uint32_t rng = 0x1234567u;
  float nextGap = 160;  // distance until next spawn
  Obstacle obs[MAX_OBS];
  float animT = 0;

  void reset(uint32_t seed) {
    *this = Game();
    rng = seed ? seed : 0x1234567u;
  }
  uint32_t rnd() {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
  }
  bool onGround() const { return dy <= 0.f; }
  Rect dinoRect() const {
    int w = ducking ? DUCK_W : STAND_W, h = ducking ? DUCK_H : STAND_H;
    // shrink by 2px for forgiving hitbox
    return Rect{DINO_X + 2, GROUND - (int)dy - h + 2, w - 4, h - 4};
  }
  static Rect obsRect(const Obstacle& o) {
    return Rect{(int)o.x + 2, o.y + 2, o.w - 4, o.h - 4};
  }

  void spawn() {
    for (auto& o : obs) {
      if (o.active) continue;
      o.active = true;
      o.x = W + 4;
      uint32_t r = rnd() % 100;
      bool birdsOk = score >= 150;
      if (birdsOk && r < 30) {
        o.type = (rnd() & 1) ? BIRD_LOW : BIRD_HIGH;
        o.w = 22; o.h = 14;
        o.y = (o.type == BIRD_LOW) ? GROUND - 14 : GROUND - 30;
      } else if (r < 65) {
        o.type = CACTUS_S; o.w = 10; o.h = 20; o.y = GROUND - o.h;
      } else {
        o.type = CACTUS_L; o.w = 16; o.h = 28; o.y = GROUND - o.h;
      }
      break;
    }
    // gap grows with speed so the jump arc always fits
    float minGap = 90.f + speed * 0.55f;
    nextGap = minGap + (float)(rnd() % 120);
  }

  // Advance by dt seconds. Returns true while alive.
  bool step(float dt, const Input& in) {
    if (!alive) return false;
    if (dt > 0.05f) dt = 0.05f;
    // jump has priority over duck: a tilted board (duck held) must not block the jump
    if (in.jump && onGround()) { vy = JUMP_V; dy = 0.001f; ducking = false; }
    ducking = in.duck && onGround();
    if (in.duck && !onGround()) vy -= GRAVITY * 0.6f * dt;  // fast fall
    if (!onGround() || vy > 0) {
      vy -= GRAVITY * dt;
      dy += vy * dt;
      if (dy <= 0) { dy = 0; vy = 0; }
    }
    float move = speed * dt;
    dist += move;
    speed += ACCEL * dt;
    if (speed > MAX_SPEED) speed = MAX_SPEED;
    animT += dt;
    score = (uint32_t)(dist / 8.f);

    nextGap -= move;
    if (nextGap <= 0) spawn();
    Rect d = dinoRect();
    for (auto& o : obs) {
      if (!o.active) continue;
      o.x -= move;
      if (o.x + o.w < 0) { o.active = false; continue; }
      if (overlap(d, obsRect(o))) alive = false;
    }
    return alive;
  }
};

// Serialise a score as the one-line JSON the host script expects.
inline int scoreJson(char* buf, size_t n, uint32_t score) {
  return snprintf(buf, n, "{\"app\":\"dino\",\"score\":%u}", (unsigned)score);
}

// Tilt -> duck decision with hysteresis. tiltY in g (device pitched forward = positive).
inline bool tiltDuck(bool wasDucking, float tiltY) {
  return wasDucking ? tiltY > 0.25f : tiltY > 0.45f;
}

}  // namespace dino
