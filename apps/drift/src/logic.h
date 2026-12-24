// drift logic (no hardware): the tracks, the car with slip physics, drift scoring with a chain multiplier, the saved layout.
// Everything here is unit-tested on the host. Units: pixels, seconds. Screen coordinates (y points down), heading 0 = +x.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace dr {

constexpr float PI_F = 3.14159265f;
constexpr float DEG = 57.2957795f;

// ---------------------------------------------------------------- tracks
constexpr int MAXPTS = 760;
constexpr float STEP = 5.0f;          // distance between centre line samples
constexpr int NTRACKS = 3;
constexpr int MAXCTRL = 28;
constexpr float SCALE = 1.3f;          // the control points below are scaled by this

struct P { float x, y; };
struct TrackDef { const char* ru; const char* en; float hw; int n; P p[MAXCTRL]; };

// closed loops, driven in the order of the points; the start line sits at point 0 heading to point 1
static const TrackDef DEFS[NTRACKS] = {
  { "Разминка", "Warm-up", 27, 10,
    { {0, 0}, {120, -8}, {250, -4}, {340, 40}, {350, 130}, {280, 190}, {170, 200}, {80, 170}, {-10, 160}, {-70, 90} } },
  { "Змейка", "Serpentine", 25, 14,
    { {0, 0}, {130, 6}, {240, -50}, {350, -40}, {420, 30}, {400, 120}, {300, 150}, {210, 110}, {120, 130}, {60, 210}, {-40, 230}, {-130, 180}, {-120, 90}, {-60, 40} } },
  { "Шпильки", "Hairpins", 23, 16,
    { {0, 0}, {110, -10}, {200, -50}, {270, -30}, {290, 40}, {230, 80}, {160, 50}, {100, 90}, {120, 160}, {200, 195}, {290, 190}, {320, 255}, {250, 300}, {120, 290}, {20, 230}, {-20, 120} } },
};

struct Track {
  int id = 0, n = 0;
  float hw = 22, length = 0;
  float bx0 = 0, bx1 = 0, by0 = 0, by1 = 0;   // bounding box of the centre line
  float x[MAXPTS], y[MAXPTS], tx[MAXPTS], ty[MAXPTS];   // centre line and its unit tangent (travel direction)

  // Catmull-Rom through the control points, resampled to equal spacing so the loop closes exactly
  void build(int which) {
    id = which < 0 ? 0 : which >= NTRACKS ? NTRACKS - 1 : which;
    const TrackDef& d = DEFS[id];
    hw = d.hw;
    static P dense[MAXCTRL * 40 + 4];
    int m = 0;
    for (int i = 0; i < d.n; i++) {
      const P& p0 = d.p[(i + d.n - 1) % d.n]; const P& p1 = d.p[i];
      const P& p2 = d.p[(i + 1) % d.n]; const P& p3 = d.p[(i + 2) % d.n];
      for (int k = 0; k < 40; k++) {
        float t = k / 40.0f, t2 = t * t, t3 = t2 * t;
        dense[m].x = SCALE * 0.5f * ((2 * p1.x) + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3);
        dense[m].y = SCALE * 0.5f * ((2 * p1.y) + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3);
        m++;
      }
    }
    float L = 0;
    for (int i = 0; i < m; i++) { const P& a = dense[i]; const P& b = dense[(i + 1) % m]; L += hypotf(b.x - a.x, b.y - a.y); }
    n = (int)(L / STEP + 0.5f);
    if (n > MAXPTS) n = MAXPTS;
    float step = L / n;
    length = L;
    int seg = 0; float segStart = 0;   // arc length at dense[seg]
    for (int i = 0; i < n; i++) {
      float s = i * step;
      while (true) {
        const P& a = dense[seg]; const P& b = dense[(seg + 1) % m];
        float sl = hypotf(b.x - a.x, b.y - a.y);
        if (segStart + sl >= s || seg >= m - 1) {
          float f = sl > 0 ? (s - segStart) / sl : 0;
          x[i] = a.x + (b.x - a.x) * f; y[i] = a.y + (b.y - a.y) * f;
          break;
        }
        segStart += sl; seg++;
      }
    }
    bx0 = by0 = 1e9f; bx1 = by1 = -1e9f;
    for (int i = 0; i < n; i++) {
      if (x[i] < bx0) bx0 = x[i]; if (x[i] > bx1) bx1 = x[i];
      if (y[i] < by0) by0 = y[i]; if (y[i] > by1) by1 = y[i];
    }
    for (int i = 0; i < n; i++) {
      float dx = x[(i + 1) % n] - x[(i + n - 1) % n], dy = y[(i + 1) % n] - y[(i + n - 1) % n];
      float l = hypotf(dx, dy); if (l < 1e-6f) l = 1;
      tx[i] = dx / l; ty[i] = dy / l;
    }
  }
  // unit normal to the right of the travel direction
  float nxr(int i) const { return -ty[i]; }
  float nyr(int i) const { return tx[i]; }
  int wrap(int i) const { i %= n; return i < 0 ? i + n : i; }

  // index of the nearest centre line sample; searches near `hint` first and falls back to a full scan
  int nearest(float px, float py, int hint, float* dist = nullptr) const {
    int best = -1; float bd = 1e30f;
    if (hint >= 0) {
      for (int k = -24; k <= 24; k++) {
        int i = wrap(hint + k);
        float dx = px - x[i], dy = py - y[i], q = dx * dx + dy * dy;
        if (q < bd) { bd = q; best = i; }
      }
    }
    if (best < 0 || bd > hw * hw * 4.0f) {
      for (int i = 0; i < n; i++) {
        float dx = px - x[i], dy = py - y[i], q = dx * dx + dy * dy;
        if (q < bd) { bd = q; best = i; }
      }
    }
    if (dist) *dist = sqrtf(bd);
    return best;
  }
};

// ---------------------------------------------------------------- car
struct Controls { float steer = 0; bool gas = false, brake = false, hand = false; };   // steer -1 (left) .. 1 (right)

namespace tune {
constexpr float ENGINE = 185.0f, DRAG = 0.0077f, BRAKE = 300.0f, COAST = 34.0f, REVERSE_MAX = 45.0f;
constexpr float YAW_MAX = 3.3f, YAW_SPEED_LOSS = 0.9f, YAW_RESPONSE = 9.0f, STEER_RESPONSE = 11.0f;
constexpr float GRIP = 10.0f, GRIP_SLIDE = 2.0f, GRIP_HAND = 0.8f;     // 1/s: how fast sideways speed dies
constexpr float SLIDE_ON = 30.0f, SLIDE_OFF = 13.0f;                   // sideways speed that starts / ends a slide (hysteresis)
constexpr float ALIGN = 1.5f;                                          // the car swings back toward its direction of travel
constexpr float HAND_YAW = 1.3f, HAND_BRAKE = 38.0f;
constexpr float RADIUS = 3.5f;
}  // namespace tune

enum Event : uint8_t { EV_NONE = 0, EV_CRASH = 1, EV_SCRAPE = 2 };

struct Car {
  float x = 0, y = 0, h = 0;       // position, heading (rad)
  float vx = 0, vy = 0;            // velocity
  float yaw = 0, steer = 0;        // yaw rate, smoothed steering
  bool sliding = false;
  int idx = 0;                     // nearest centre line sample
  float vf = 0, vl = 0, speed = 0; // forward / sideways speed (right is +), speed
  float slip = 0;                  // slip angle in degrees, signed (+ = the car travels to the right of its nose)
  float hitCool = 0;
  uint8_t event = EV_NONE;
  float hitSpeed = 0;

  void place(const Track& t, int i = 0) {
    idx = i; x = t.x[i]; y = t.y[i]; h = atan2f(t.ty[i], t.tx[i]);
    vx = vy = yaw = steer = 0; sliding = false; vf = vl = speed = slip = 0; hitCool = 0; event = EV_NONE;
  }
  float fx() const { return cosf(h); }
  float fy() const { return sinf(h); }
  void measure() {
    float cx = cosf(h), sy = sinf(h);
    vf = vx * cx + vy * sy; vl = -vx * sy + vy * cx; speed = hypotf(vx, vy);
    slip = (speed > 8.0f && vf > 0.5f) ? atan2f(vl, vf) * DEG : (speed > 8.0f ? (vl >= 0 ? 90.0f : -90.0f) : 0.0f);
  }

  void step(const Track& t, const Controls& c, float dt) {
    using namespace tune;
    event = EV_NONE;
    measure();
    if (hitCool > 0) hitCool -= dt;
    // steering: ramps in, springs back
    float want = c.steer;
    float resp = (want == 0 ? 1.4f : 1.0f) * STEER_RESPONSE;
    steer += (want - steer) * fminf(1.0f, dt * resp);
    float fwdDir = vf >= 0 ? 1.0f : -1.0f;
    float grip = fminf(1.0f, fabsf(vf) / 45.0f);
    float yawMax = YAW_MAX - YAW_SPEED_LOSS * fminf(1.0f, speed / 150.0f);
    float target = steer * yawMax * grip * fwdDir;
    if (c.hand && speed > 20.0f) target = steer * yawMax * HAND_YAW * fminf(1.0f, speed / 45.0f) * fwdDir;
    if (speed > 25.0f && vf > 0) {
      float a = atan2f(vl, vf);
      if (a > 1.4f) a = 1.4f; if (a < -1.4f) a = -1.4f;
      target += ALIGN * a * (sliding ? 1.0f : 0.4f);
    }
    yaw += (target - yaw) * fminf(1.0f, dt * YAW_RESPONSE);
    h += yaw * dt;
    if (h > PI_F) h -= 2 * PI_F; else if (h < -PI_F) h += 2 * PI_F;
    measure();

    // sideways grip with hysteresis: past SLIDE_ON the tyres let go and only come back below SLIDE_OFF
    float avl = fabsf(vl);
    if (c.hand && speed > 20.0f) sliding = true;
    else if (sliding) { if (avl < SLIDE_OFF) sliding = false; }
    else if (avl > SLIDE_ON) sliding = true;
    float k = sliding ? GRIP_SLIDE : GRIP;
    if (c.hand && speed > 20.0f) k = GRIP_HAND;
    else if (sliding && c.gas) k *= 0.8f;
    float vlOld = vl;
    vl *= expf(-k * dt);
    // forward speed: engine, drag, brakes, scrub from sliding tyres
    float acc = 0;
    if (c.gas) acc += vf < 0 ? BRAKE : ENGINE;
    vf += acc * dt;
    vf -= vf * fabsf(vf) * DRAG * dt;   // quadratic: little drag when slow, a lift-off slows the car clearly
    if (!c.gas && !c.brake) { float cst = COAST * dt; vf = fabsf(vf) <= cst ? 0 : vf - (vf > 0 ? cst : -cst); }
    if (c.brake) {
      if (vf > 2.0f) vf = fmaxf(0.0f, vf - BRAKE * dt);
      else { vf -= 90.0f * dt; if (vf < -REVERSE_MAX) vf = -REVERSE_MAX; }
    }
    if (c.hand && vf > 0) vf = fmaxf(0.0f, vf - HAND_BRAKE * dt);
    vf -= vf * 0.3f * fminf(1.0f, fabsf(vlOld) / 40.0f) * dt;
    float cx = cosf(h), sy = sinf(h);
    vx = vf * cx - vl * sy; vy = vf * sy + vl * cx;
    x += vx * dt; y += vy * dt;

    // barrier: the road edge
    float d;
    idx = t.nearest(x, y, idx, &d);
    float lim = t.hw - RADIUS;
    if (d > lim) {
      float nx = (x - t.x[idx]) / d, ny = (y - t.y[idx]) / d;
      float vn = vx * nx + vy * ny;
      x = t.x[idx] + nx * lim; y = t.y[idx] + ny * lim;
      if (vn > 0) {
        vx -= 1.35f * vn * nx; vy -= 1.35f * vn * ny;
        vx *= 0.88f; vy *= 0.88f;
        yaw *= 0.5f;
        if (vn > 16.0f && hitCool <= 0) { event = EV_CRASH; hitSpeed = vn; hitCool = 0.35f; }
        else if (vn > 3.0f) event = EV_SCRAPE;
      }
      if (hitCool < 0.12f && event == EV_CRASH) hitCool = 0.35f;
    }
    measure();
  }
};

// ---------------------------------------------------------------- drift score
constexpr float DRIFT_MIN_ANGLE = 15.0f;     // degrees of slip that count as a drift
constexpr float DRIFT_MIN_SPEED = 45.0f;
constexpr float DRIFT_END_ANGLE = 9.0f;
constexpr float GRACE_S = 0.45f;             // a drift is not over until it stays out for this long
constexpr float CHAIN_S = 2.0f;              // next drift within this time after banking continues the chain
constexpr int MULT_MAX = 5;

enum ScoreEvent : uint8_t { SE_NONE = 0, SE_BANK = 1, SE_CRASH = 2, SE_LINK = 4, SE_START = 8 };

struct Score {
  float pending = 0;        // points of the drift in progress (not yet banked)
  uint32_t total = 0;       // banked
  int mult = 1;
  bool active = false;      // drifting now
  float driftT = 0;         // time of the current drift
  float grace = 0;          // time spent out of the drift while it is still open
  float chainT = 0;         // time left to continue the chain after banking
  int lastSide = 0;
  // run statistics
  uint32_t bestDrift = 0; int bestMult = 1; float bestAngle = 0;
  // events of the last update
  uint8_t ev = SE_NONE; uint32_t lastBank = 0;

  static float rate(float speed, float angleAbs, float t) {   // points per second
    float a = angleAbs > 75.0f ? 75.0f : angleAbs;
    return speed * a * 0.1f * (1.0f + (t > 4.0f ? 4.0f : t) * 0.25f);
  }
  bool open() const { return active || pending > 0; }
  uint32_t shown() const { return total + (uint32_t)(pending * mult); }

  void bank() {
    uint32_t pts = (uint32_t)(pending * mult);
    total += pts; lastBank = pts;
    if (pts > bestDrift) bestDrift = pts;
    pending = 0; active = false; driftT = 0; grace = 0; lastSide = 0;
    chainT = CHAIN_S; ev |= SE_BANK;
  }
  void crash() {
    pending = 0; active = false; driftT = 0; grace = 0; lastSide = 0; chainT = 0; mult = 1; ev |= SE_CRASH;
  }
  void finish() { if (pending > 0) bank(); active = false; chainT = 0; }

  // slipDeg signed; speed in px/s; vf forward speed
  void update(float dt, float speed, float vf, float slipDeg) {
    ev = SE_NONE;
    float a = fabsf(slipDeg);
    bool on = speed >= DRIFT_MIN_SPEED && vf > 0 && a >= (active || pending > 0 ? DRIFT_END_ANGLE : DRIFT_MIN_ANGLE);
    if (chainT > 0) { chainT -= dt; if (chainT <= 0) { chainT = 0; if (!open()) mult = 1; } }
    if (on) {
      if (!active) {
        if (pending <= 0) {                       // a fresh drift: continue the chain or start over
          if (chainT > 0) { if (mult < MULT_MAX) { mult++; ev |= SE_LINK; } }
          else mult = 1;
          ev |= SE_START;
        }
        active = true; grace = 0;
      }
      driftT += dt;
      int side = slipDeg > 0 ? 1 : -1;
      if (a >= DRIFT_MIN_ANGLE) {
        if (lastSide != 0 && side != lastSide && mult < MULT_MAX) { mult++; ev |= SE_LINK; }   // swing to the other side
        lastSide = side;
      }
      pending += rate(speed, a, driftT) * dt;
      if (a > bestAngle) bestAngle = a;
      chainT = 0;
    } else if (active || pending > 0) {
      active = false;
      grace += dt;
      if (grace >= GRACE_S) bank();
    }
    if (mult > bestMult) bestMult = mult;
  }
};

// ---------------------------------------------------------------- saved state
struct Settings { uint8_t lang = 1, sound = 1; };   // lang 0 = RU, 1 = EN

struct Saved {
  uint8_t ver = 1; Settings set; uint8_t lastTrack = 0; uint8_t pad = 0;
  uint32_t best[NTRACKS];
  Saved() { for (auto& b : best) b = 0; }
};
inline bool valid(const Saved& s) {
  if (s.ver != 1 || s.set.lang > 1 || s.set.sound > 1 || s.lastTrack >= NTRACKS) return false;
  for (auto b : s.best) if (b > 99999999u) return false;
  return true;
}

}  // namespace dr
