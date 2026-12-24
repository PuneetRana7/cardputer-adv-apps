// cruise application: title, countdown, the run, game over, pause menu, effects, sound events and drawing of the pseudo-3D road.
// Generic over gx::Gfx, so the same code runs on the device and in the host tests / screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace cr {
using namespace gx;

struct Input {
  bool gas = false, brake = false, left = false, right = false;   // held
  float tilt = 0;                                                  // -1..1 from the IMU (only used when the tilt option is on)
  bool ok = false, menu = false, up = false, down = false, tiltKey = false;   // pressed this frame
};

struct Tone { uint16_t hz, ms; };

// ---- screen layout ----
constexpr int HOR = 56;          // horizon row
constexpr float KV = 62.f;       // vertical scale of the projection
constexpr int ROADBOT = 126;     // the road ends above the hint bar
constexpr int DRAWN = 58;        // segments drawn
constexpr int CARY = 118;        // base row of the player's car
constexpr float CK = 0.32f;      // how strongly a curve bends the road on the screen

inline uint16_t mix(uint16_t a, uint16_t b, int t) {   // t 0..256: 0 = a, 256 = b
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31, br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * t / 256) << 11) | ((ag + (bg - ag) * t / 256) << 5) | (ab + (bb - ab) * t / 256));
}

// draws only above row `limit` and inside the screen (used for things that a nearer hill hides)
struct Clip : Gfx {
  Gfx& g; int limit;
  Clip(Gfx& gg, int l) : g(gg), limit(l > H ? H : l) {}
  void clear(uint16_t c) override { g.clear(c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override {
    if (x < 0) { w += x; x = 0; }
    if (x + w > W) w = W - x;
    if (y < 0) { h += y; y = 0; }
    if (y + h > limit) h = limit - y;
    if (w > 0 && h > 0) g.fillRect(x, y, w, h, c);
  }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { g.drawRect(x, y, w, h, c); }
  void line(int a, int b, int c, int d, uint16_t col) override { g.line(a, b, c, d, col); }
  void fillCircle(int x, int y, int r, uint16_t c) override { g.fillCircle(x, y, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { g.drawCircle(x, y, r, c); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override { g.fillTri(a, b, c, d, e, f, col); }
  void text(int x, int y, int s, uint16_t fg, uint16_t bg, const char* t) override { g.text(x, y, s, fg, bg, t); }
};

// draws everything shifted by (ox, oy): screen shake
struct Shift : Gfx {
  Gfx& g; int ox, oy;
  Shift(Gfx& gg, int x, int y) : g(gg), ox(x), oy(y) {}
  void clear(uint16_t c) override { g.clear(c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { g.fillRect(x + ox, y + oy, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { g.drawRect(x + ox, y + oy, w, h, c); }
  void line(int x0, int y0, int x1, int y1, uint16_t c) override { g.line(x0 + ox, y0 + oy, x1 + ox, y1 + oy, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { g.fillCircle(x + ox, y + oy, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { g.drawCircle(x + ox, y + oy, r, c); }
  void fillTri(int a, int b, int c, int d, int e, int f, uint16_t col) override { g.fillTri(a + ox, b + oy, c + ox, d + oy, e + ox, f + oy, col); }
  void text(int x, int y, int s, uint16_t fg, uint16_t bg, const char* t) override { g.text(x + ox, y + oy, s, fg, bg, t); }
};

// the autopilot: keeps the lane, avoids cars, lifts for turns. Used for the title screen demo and in the tests.
inline Ctl autopilot(const Game& g, float want) {
  Ctl c;
  float curveAhead = 0;
  for (int i = 0; i < 14; i++) { float v = fabsf(track().curve[segOf(g.z + i * SEGL)]); if (v > curveAhead) curveAhead = v; }
  float limit = curveAhead > 0.5f ? sqrtf(2.1f / curveAhead) : 1.f;
  float target = want < limit ? want : limit;
  c.gas = g.sp() < target;
  c.brake = g.sp() > target + 0.1f;
  int cur = 0; { float bd = 9; for (int l = 0; l < 3; l++) if (fabsf(LANE[l] - g.x) < bd) { bd = fabsf(LANE[l] - g.x); cur = l; } }
  auto blocked = [&](int l, float range) {
    for (auto& k : g.cars) if (k.alive) {
      float dz = relZ(k.z, g.z);
      if (dz > -SEGL * 2.5f && dz < SEGL * range && fabsf(k.x - LANE[l]) < 0.45f && (g.speed > k.v * 0.85f || dz < SEGL * 4)) return true;
    }
    return false;
  };
  int pick = cur;
  if (blocked(cur, 34)) {   // change to a free neighbouring lane (never across two lanes in one go)
    int opts[2] = {cur - 1, cur + 1};
    float bestD = 1e9f; bool found = false;
    for (int o : opts) {
      if (o < 0 || o > 2 || blocked(o, 34) || (cur == 0 && o == 2) || (cur == 2 && o == 0)) continue;
      float d = fabsf(LANE[o]); if (!found || d < bestD) { bestD = d; pick = o; found = true; }
    }
    if (!found) {   // boxed in: slow down to the speed of the car in front
      float v = 1.f;
      for (auto& k : g.cars) if (k.alive) { float dz = relZ(k.z, g.z); if (dz > 0 && dz < SEGL * 30 && fabsf(k.x - LANE[cur]) < 0.45f) v = fminf(v, k.v / MAXSP * 0.9f); }
      if (v < target) target = v;
      c.gas = g.sp() < target; c.brake = g.sp() > target + 0.05f;
    }
  }
  float tx = LANE[pick];
  float ff = 0.23f * g.sp() * roadCurve(g.z);
  c.steer = clampf(ff + 1.6f * (tx - g.x), -1.f, 1.f);
  if (g.sp() > 0.1f) c.gas = c.gas && !c.brake;
  return c;
}

struct Pop {
  float x = 0, y = 0, vx = 0, vy = 0, life = 0, max = 0;
  char s[16] = {0};
  uint16_t col = 0; uint8_t size = 1;
  bool alive = false;
};

struct App {
  enum Screen : uint8_t { TITLE, PLAY, MENU };
  Screen scr = TITLE;
  Game game;
  Settings set;
  uint32_t best = 0, bestMeters = 0, runs = 0; uint8_t bestCp = 0;
  bool newRecord = false;
  bool dirty = false;
  bool calibrate = false;          // main.cpp: re-centre the tilt now
  bool paused = false;             // MENU opened during a run
  int sel = 0;
  uint32_t now = 0, visual = 1, overMs = 0, saveMs = 0;
  bool started = false;
  float bgx = 0;
  // effects
  uint32_t shakeMs = 0; int shakeAmp = 0;
  uint32_t bannerMs = 0; char banner[40] = {0}; uint16_t bannerCol = 0;
  uint32_t flashMs = 0;
  uint32_t skidToneMs = 0;
  int engineHz = 0;                // 0 = silent; main.cpp plays it on its own channel
  static constexpr int NPOP = 28;
  Pop pops[NPOP];
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;

  const char* T(const char* ru, const char* en) const { return set.lang == 0 ? ru : en; }

  void begin(uint32_t (*src)(), const Saved* s) {
    game.rng.src = src;
    visual = src() | 1;
    if (s && valid(*s)) { set = s->set; best = s->best; bestMeters = s->bestMeters; bestCp = s->bestCp; runs = s->runs; }
    startDemo();
  }
  Saved pack() const {
    Saved s; s.ver = 1; s.set = set; s.best = best; s.bestMeters = bestMeters; s.bestCp = bestCp; s.runs = runs;
    return s;
  }
  void startDemo() { game.reset(); game.phase = Game::RUN; game.z = 3000; game.speed = MAXSP * 0.5f; game.time = 99; }
  void startRun() {
    game.reset(); newRecord = false; scr = PLAY; paused = false; overMs = 0; calibrate = true;
    memset(pops, 0, sizeof pops); bannerMs = 0; flashMs = 0;
    tone(520, 80);
  }

  // ---- sound ----
  void tone(int hz, int ms) { if (set.sound && ((qt + 1) & 15) != qh) { q[qt] = {(uint16_t)hz, (uint16_t)ms}; qt = (qt + 1) & 15; } }
  bool takeTone(uint32_t t, int& hz, int& ms) {
    if (qh == qt || t < noteEnd) return false;
    hz = q[qh].hz; ms = q[qh].ms; noteEnd = t + ms + 4; qh = (qh + 1) & 15;
    return true;
  }
  void setBanner(const char* s, uint16_t col, uint32_t ms) { snprintf(banner, sizeof banner, "%s", s); bannerCol = col; bannerMs = ms; }

  uint32_t vis() { visual ^= visual << 13; visual ^= visual >> 17; visual ^= visual << 5; return visual; }
  float rnd() { return (vis() & 0xFFFF) / 65535.0f; }
  void spawn(float x, float y, float vx, float vy, float life, uint16_t col, int size, const char* s) {
    for (auto& p : pops) if (!p.alive) {
      p.alive = true; p.x = x; p.y = y; p.vx = vx; p.vy = vy; p.life = p.max = life; p.col = col; p.size = (uint8_t)size;
      snprintf(p.s, sizeof p.s, "%s", s); return;
    }
  }

  // ---- logic ----
  void update(const Input& in, uint32_t t) {
    uint32_t dtMs = started && t > now ? t - now : 0;
    if (dtMs > 100) dtMs = 100;
    started = true; now = t;
    float dt = dtMs / 1000.0f;
    auto dec = [&](uint32_t& v) { v = v > dtMs ? v - dtMs : 0; };
    dec(shakeMs); dec(bannerMs); dec(flashMs); dec(skidToneMs);
    for (auto& p : pops) if (p.alive) {
      p.x += p.vx * dt; p.y += p.vy * dt; p.vy += (p.s[0] ? -6 : 18) * dt; p.life -= dt;
      if (p.life <= 0 || p.y > H || p.y < -10 || p.x < -10 || p.x > W + 10) p.alive = false;
    }
    saveMs += dtMs; if (saveMs >= 15000) { saveMs = 0; }

    engineHz = 0;
    if (scr == MENU) { updMenu(in); return; }
    if (scr == TITLE) { updTitle(in, dt); return; }
    updPlay(in, dt, dtMs);
  }

  void updTitle(const Input& in, float dt) {
    game.time = 99; game.crashT = 9;
    Ctl c = autopilot(game, 0.55f);
    stepGame(dt, c);
    game.ev = 0;
    if (in.ok) { startRun(); return; }
    if (in.menu) { scr = MENU; paused = false; sel = 0; return; }
    if (in.tiltKey) { set.tilt ^= 1; dirty = true; tone(set.tilt ? 880 : 440, 60); }
  }

  void stepGame(float dt, const Ctl& c) {
    float left = dt;
    while (left > 0) {   // fixed small steps keep the physics stable on a slow frame
      float h = left > 0.025f ? 0.025f : left; left -= h;
      game.step(h, c);
    }
    bgx += -roadCurve(game.z) * game.sp() * dt * 22.f;
    if (bgx > 1000.f) bgx -= 1000.f; if (bgx < -1000.f) bgx += 1000.f;
  }

  void updPlay(const Input& in, float dt, uint32_t dtMs) {
    if (in.menu) { scr = MENU; paused = true; sel = 0; return; }
    if (in.tiltKey) { set.tilt ^= 1; dirty = true; calibrate = true; tone(set.tilt ? 880 : 440, 60); }
    Ctl c;
    c.gas = in.gas; c.brake = in.brake;
    float s = (in.right ? 1.f : 0.f) - (in.left ? 1.f : 0.f);
    if (set.tilt) s += in.tilt;
    c.steer = clampf(s, -1.f, 1.f);
    Game::Phase before = game.phase;
    stepGame(dt, c);
    (void)before; (void)dtMs;
    uint32_t ev = game.ev; game.ev = 0;
    if (ev & EV_BEEP) tone(520, 120);
    if (ev & EV_GO) { tone(1040, 380); flashMs = 200; setBanner(T("ПОЕХАЛИ!", "GO!"), kGRN, 900); }
    if (ev & EV_PASS) {
      tone(1320, 25); tone(1760, 35);
      spawn(W / 2 + 14, CARY - 30, 8, -16, 0.7f, kYEL, 1, "+50");
    }
    if (ev & EV_CP) {
      tone(660, 70); tone(880, 70); tone(1320, 140);
      char b[40]; snprintf(b, sizeof b, "%s +%ds", T("КОНТРОЛЬНАЯ", "CHECKPOINT"), (int)(game.lastBonus + 0.5f));
      setBanner(b, kCYN, 2000); flashMs = 160;
    }
    if (ev & EV_CRASH) {
      shakeMs = 380; shakeAmp = (ev & EV_TREE) ? 5 : 4;
      tone(220, 90); tone(150, 90); tone(90, 160);
      for (int i = 0; i < 10; i++) spawn(W / 2 + (rnd() - 0.5f) * 30, CARY - 8, (rnd() - 0.5f) * 90, -30 - rnd() * 40, 0.5f, i & 1 ? kYEL : kOR, 0, "");
    }
    if (ev & EV_OVER) {
      overMs = 0;
      runs++;
      uint32_t sc = game.score();
      if (sc > best) { best = sc; newRecord = true; }
      if (game.meters() > bestMeters) bestMeters = game.meters();
      if (game.cp > bestCp) bestCp = (uint8_t)(game.cp > 199 ? 199 : game.cp);
      dirty = true;
      tone(520, 140); tone(400, 140); tone(300, 280);
      setBanner(T("ВРЕМЯ ВЫШЛО", "TIME UP"), kRED, 3000);
    }
    if (game.phase == Game::OVER) {
      overMs += dtMs;
      if (overMs > 1200 && in.ok) { startRun(); return; }
    }
    // effects of driving
    if (game.phase == Game::RUN || game.phase == Game::OVER) {
      if (game.skid > 0.35f && game.speed > MAXSP * 0.3f) {
        if (skidToneMs == 0) { tone(set.sound ? 1400 + (int)(rnd() * 200) : 0, 60); skidToneMs = 110; }
        if (rnd() < 0.7f) spawn(W / 2 + (rnd() < 0.5f ? -14 : 14), CARY - 3, (rnd() - 0.5f) * 14, -6 - rnd() * 8, 0.5f, mix(kFG, kDK, 90), 0, "");
      }
      if (game.offroad && game.speed > MAXSP * 0.2f && rnd() < 0.6f)
        spawn(W / 2 + (rnd() - 0.5f) * 36, CARY - 2, (rnd() - 0.5f) * 30, -10 - rnd() * 14, 0.4f, rgb(200, 160, 90), 0, "");
      if (game.offroad && game.speed > MAXSP * 0.25f && shakeMs < 60) { shakeMs = 80; shakeAmp = 1; }
    }
    // engine note: five gears, the pitch climbs in each and drops at the shift
    if (set.sound && game.phase != Game::OVER) {
      float s = game.sp();
      int g = (int)(s * 5.f); if (g > 4) g = 4;
      float inG = s * 5.f - g; if (inG > 1) inG = 1;
      float rpm = 0.25f + 0.75f * inG + (in.gas ? 0.08f : 0.f);
      engineHz = 95 + (int)(210.f * rpm) + g * 14;
      if (game.phase == Game::COUNT) engineHz = in.gas ? 230 : 120;
    }
  }

  void updMenu(const Input& in) {
    const int ROWS_M = 4;
    if (in.up) { sel = (sel + ROWS_M - 1) % ROWS_M; }
    if (in.down) { sel = (sel + 1) % ROWS_M; }
    if (in.menu) { scr = paused ? PLAY : TITLE; return; }
    if (in.ok) {
      if (sel == 0) scr = paused ? PLAY : TITLE;
      else if (sel == 1) { set.lang ^= 1; dirty = true; }
      else if (sel == 2) { set.sound ^= 1; dirty = true; if (set.sound) tone(660, 40); }
      else { set.tilt ^= 1; dirty = true; calibrate = true; tone(set.tilt ? 880 : 440, 60); }
    }
  }

  // ---------------------------------------------------------------- drawing
  static uint16_t grassCol(int zone, bool light) {
    static const uint16_t c[3][2] = {{rgb(46, 150, 72), rgb(34, 126, 62)}, {rgb(228, 186, 108), rgb(206, 160, 88)}, {rgb(28, 112, 84), rgb(20, 90, 68)}};
    return c[zone][light ? 0 : 1];
  }
  static uint16_t carCol(int k) {
    static const uint16_t c[6] = {rgb(60, 130, 230), rgb(240, 200, 40), rgb(60, 200, 110), rgb(235, 235, 235), rgb(170, 70, 210), rgb(240, 130, 30)};
    return c[k % 6];
  }

  void drawSky(Gfx& g) const {
    static const uint16_t band[7] = {rgb(24, 8, 66), rgb(58, 16, 92), rgb(112, 26, 108), rgb(184, 52, 100), rgb(240, 100, 78), rgb(255, 156, 74), rgb(255, 206, 110)};
    for (int i = 0; i < 7; i++) g.fillRect(0, i * 8, W, i == 6 ? HOR - 48 : 8, band[i]);
    // stars
    for (int i = 0; i < 14; i++) {
      uint32_t h = hash32(i * 7 + 3); int x = h % W, y = (h >> 9) % 22;
      if (((now / 400) + i) % 5 != 0) g.fillRect(x, y, 1, 1, rgb(255, 240, 220));
    }
    // sun with stripes
    int cx = 150 - (int)(bgx * 0.04f), cy = HOR - 8, R = 27;
    cx = ((cx % 300) + 300) % 300 - 30;
    for (int y = cy - R; y < HOR; y++) {
      int dy = y - cy;
      if (dy > 3 && (dy % 7) < (dy / 5)) continue;   // stripes thicken towards the horizon
      int hw = (int)sqrtf((float)(R * R - dy * dy));
      uint16_t col = mix(rgb(255, 232, 90), rgb(255, 66, 140), (dy + R) * 256 / (R + 8));
      g.fillRect(cx - hw, y, 2 * hw + 1, 1, col);
    }
    // two mountain layers that slide sideways in turns
    for (int layer = 0; layer < 2; layer++) {
      float off = bgx * (layer ? 0.9f : 0.45f);
      uint16_t col = layer ? rgb(52, 18, 84) : rgb(120, 36, 110);
      for (int x = 0; x < W; x += 3) {
        float u = (x + off) * 6.2831853f / 240.f;
        float h = layer ? 9 + 6 * sinf(u * 2 + 1) + 4 * sinf(u * 5 + 2) + 2 * sinf(u * 11)
                        : 13 + 9 * sinf(u * 1 + 4) + 5 * sinf(u * 3 + 1);
        int hh = (int)h; if (hh < 2) hh = 2;
        g.fillRect(x, HOR - hh, 3, hh, col);
      }
    }
  }

  // ---- roadside sprites: stacked rectangles (pixel art), u = half width of the road in pixels at that distance ----
  static void box(Gfx& g, int cx, int by, float u, float x0, float y0, float x1, float y1, uint16_t c) {
    // x0..x1 left/right of the centre and y0..y1 height above the base, in units of u
    int xa = cx + (int)floorf(x0 * u), xb = cx + (int)ceilf(x1 * u), ya = by - (int)ceilf(y1 * u), yb = by - (int)floorf(y0 * u);
    if (xb <= xa) xb = xa + 1;
    if (yb <= ya) yb = ya + 1;
    g.fillRect(xa, ya, xb - xa, yb - ya, c);
  }
  static void drawObj(Gfx& g, int kind, int cx, int by, float u, int dir, int fog) {
    if (u < 3) return;
    auto FG_ = [&](uint16_t c) { return fog ? mix(c, rgb(255, 150, 100), fog) : c; };
    switch (kind) {
      case S_PINE:
        box(g, cx, by, u, -0.03f, 0, 0.03f, 0.12f, FG_(rgb(90, 56, 30)));
        box(g, cx, by, u, -0.2f, 0.10f, 0.2f, 0.25f, FG_(rgb(16, 84, 52)));
        box(g, cx, by, u, -0.16f, 0.25f, 0.16f, 0.39f, FG_(rgb(20, 100, 60)));
        box(g, cx, by, u, -0.11f, 0.39f, 0.11f, 0.52f, FG_(rgb(26, 118, 70)));
        box(g, cx, by, u, -0.05f, 0.52f, 0.05f, 0.62f, FG_(rgb(36, 136, 80)));
        break;
      case S_PALM:
        box(g, cx, by, u, -0.025f, 0, 0.025f, 0.26f, FG_(rgb(130, 84, 40)));
        box(g, cx, by, u, -0.015f, 0.26f, 0.035f, 0.5f, FG_(rgb(120, 76, 36)));
        box(g, cx, by, u, 0.0f, 0.5f, 0.05f, 0.7f, FG_(rgb(110, 70, 34)));
        box(g, cx, by, u, -0.2f, 0.66f, 0.28f, 0.72f, FG_(rgb(24, 150, 70)));
        box(g, cx, by, u, -0.28f, 0.6f, -0.12f, 0.66f, FG_(rgb(18, 124, 60)));
        box(g, cx, by, u, 0.16f, 0.6f, 0.34f, 0.66f, FG_(rgb(18, 124, 60)));
        box(g, cx, by, u, -0.1f, 0.72f, 0.18f, 0.78f, FG_(rgb(40, 170, 84)));
        break;
      case S_BUSH:
        box(g, cx, by, u, -0.16f, 0, 0.16f, 0.08f, FG_(rgb(24, 110, 52)));
        box(g, cx, by, u, -0.11f, 0.08f, 0.1f, 0.14f, FG_(rgb(36, 140, 66)));
        break;
      case S_ROCK:
        box(g, cx, by, u, -0.14f, 0, 0.14f, 0.08f, FG_(rgb(112, 108, 118)));
        box(g, cx, by, u, -0.09f, 0.08f, 0.08f, 0.14f, FG_(rgb(148, 144, 154)));
        box(g, cx, by, u, 0.02f, 0.02f, 0.14f, 0.07f, FG_(rgb(82, 78, 90)));
        break;
      case S_CACTUS:
        box(g, cx, by, u, -0.03f, 0, 0.03f, 0.34f, FG_(rgb(40, 140, 70)));
        box(g, cx, by, u, -0.11f, 0.12f, -0.03f, 0.16f, FG_(rgb(40, 140, 70)));
        box(g, cx, by, u, -0.11f, 0.16f, -0.075f, 0.26f, FG_(rgb(40, 140, 70)));
        box(g, cx, by, u, 0.03f, 0.18f, 0.11f, 0.22f, FG_(rgb(40, 140, 70)));
        box(g, cx, by, u, 0.075f, 0.22f, 0.11f, 0.3f, FG_(rgb(40, 140, 70)));
        break;
      case S_POST:
        box(g, cx, by, u, -0.025f, 0, 0.025f, 0.2f, FG_(rgb(235, 235, 235)));
        box(g, cx, by, u, -0.025f, 0.05f, 0.025f, 0.09f, FG_(rgb(210, 50, 50)));
        box(g, cx, by, u, -0.025f, 0.13f, 0.025f, 0.17f, FG_(rgb(210, 50, 50)));
        break;
      case S_CHEV: {
        box(g, cx, by, u, -0.015f, 0, 0.015f, 0.2f, FG_(rgb(70, 70, 76)));
        box(g, cx, by, u, -0.14f, 0.2f, 0.14f, 0.38f, FG_(rgb(250, 210, 40)));
        box(g, cx, by, u, -0.14f, 0.2f, 0.14f, 0.21f, FG_(rgb(30, 30, 34)));
        box(g, cx, by, u, -0.14f, 0.37f, 0.14f, 0.38f, FG_(rgb(30, 30, 34)));
        for (int i = 0; i < 3; i++) {   // arrow head: a '>' (or '<') made of steps
          float xs = dir * (-0.06f + 0.05f * i);
          float a = xs, b = xs + dir * 0.04f; if (a > b) { float tt = a; a = b; b = tt; }
          box(g, cx, by, u, a, 0.31f - 0.03f * i, b, 0.35f - 0.03f * i, FG_(rgb(30, 30, 34)));
          box(g, cx, by, u, a, 0.23f + 0.03f * i, b, 0.27f + 0.03f * i, FG_(rgb(30, 30, 34)));
        }
        break;
      }
      case S_BILL:
        box(g, cx, by, u, -0.30f, 0, -0.27f, 0.3f, FG_(rgb(70, 70, 76)));
        box(g, cx, by, u, 0.27f, 0, 0.30f, 0.3f, FG_(rgb(70, 70, 76)));
        box(g, cx, by, u, -0.36f, 0.28f, 0.36f, 0.56f, FG_(rgb(24, 24, 40)));
        box(g, cx, by, u, -0.33f, 0.31f, 0.33f, 0.34f, FG_(rgb(255, 60, 150)));
        box(g, cx, by, u, -0.33f, 0.39f, 0.2f, 0.43f, FG_(rgb(80, 230, 240)));
        box(g, cx, by, u, -0.33f, 0.47f, 0.0f, 0.51f, FG_(rgb(250, 210, 50)));
        box(g, cx, by, u, 0.05f, 0.47f, 0.33f, 0.51f, FG_(rgb(255, 60, 150)));
        break;
      default: break;
    }
  }

  // a car seen from behind; w = width in pixels, lean -1..1 shifts the cabin, bright = brake lights
  static void drawCar(Gfx& g, int cx, int by, int w, uint16_t col, float lean, bool player, bool braking, int fog) {
    if (w < 3) { g.fillRect(cx - w / 2, by - 1, w < 1 ? 1 : w, 2, col); return; }
    auto FG_ = [&](uint16_t c) { return fog ? mix(c, rgb(255, 150, 100), fog) : c; };
    float u = w / 2.f;   // half width
    int h = (int)(w * 0.55f); if (h < 2) h = 2;
    auto B = [&](float x0, float y0, float x1, float y1, uint16_t c) {   // x in half widths (-1..1), y in car heights above the base (0..1)
      int xa = cx + (int)floorf(x0 * u + 0.001f), xb = cx + (int)ceilf(x1 * u);
      int ya = by - (int)ceilf(y1 * h), yb = by - (int)floorf(y0 * h);
      if (xb <= xa) xb = xa + 1; if (yb <= ya) yb = ya + 1;
      g.fillRect(xa, ya, xb - xa, yb - ya, FG_(c));
    };
    uint16_t dark = mix(col, rgb(0, 0, 0), 110), light = mix(col, rgb(255, 255, 255), 90);
    int sh = (int)(lean * w * 0.07f);
    // shadow and wheels
    g.fillRect(cx - (int)u - 1, by, w + 2, 1, FG_(rgb(20, 20, 24)));
    B(-1.0f, 0, -0.72f, 0.34f, rgb(18, 18, 22));
    B(0.72f, 0, 1.0f, 0.34f, rgb(18, 18, 22));
    // body
    B(-0.96f, 0.16f, 0.96f, 0.56f, col);
    B(-0.96f, 0.5f, 0.96f, 0.58f, light);
    B(-0.96f, 0.16f, 0.96f, 0.24f, dark);
    // cabin and rear window
    int csx = sh;
    int xa = cx + csx + (int)floorf(-0.62f * u), xb = cx + csx + (int)ceilf(0.62f * u);
    int ya = by - (int)ceilf(0.98f * h), yb = by - (int)floorf(0.56f * h);
    if (xb <= xa) xb = xa + 1; if (yb <= ya) yb = ya + 1;
    g.fillRect(xa, ya, xb - xa, yb - ya, FG_(col));
    int wx0 = xa + (w > 14 ? 1 : 0), wx1 = xb - (w > 14 ? 1 : 0), wy0 = ya + (w > 14 ? 1 : 0), wy1 = yb;
    if (wx1 > wx0 && wy1 > wy0) g.fillRect(wx0, wy0, wx1 - wx0, wy1 - wy0, FG_(rgb(26, 40, 70)));
    if (w > 20) g.fillRect(wx0, wy0, (wx1 - wx0) / 3, 1, FG_(rgb(90, 120, 170)));
    // tail lights
    uint16_t tl = braking ? rgb(255, 60, 40) : rgb(190, 20, 30);
    B(-0.92f, 0.3f, -0.5f, 0.44f, tl);
    B(0.5f, 0.3f, 0.92f, 0.44f, tl);
    if (braking && w > 12) { B(-0.3f, 0.36f, 0.3f, 0.44f, rgb(255, 90, 60)); }
    // number plate and exhaust
    if (w > 12) { B(-0.22f, 0.2f, 0.22f, 0.3f, rgb(236, 236, 226)); }
    if (player && w > 20) {   // spoiler
      B(-1.0f, 0.6f, 1.0f, 0.68f, dark);
      B(-0.9f, 0.56f, -0.8f, 0.6f, dark); B(0.8f, 0.56f, 0.9f, 0.6f, dark);
    }
  }

  void drawGate(Gfx& g, int cx, int by, float u, int fog) const {
    if (u < 4) return;
    auto FG_ = [&](uint16_t c) { return fog ? mix(c, rgb(255, 150, 100), fog) : c; };
    box(g, cx, by, u, -1.18f, 0, -1.08f, 0.78f, FG_(rgb(210, 210, 214)));
    box(g, cx, by, u, 1.08f, 0, 1.18f, 0.78f, FG_(rgb(210, 210, 214)));
    // chequered banner
    int cells = 14;
    for (int i = 0; i < cells; i++) {
      float x0 = -1.18f + 2.36f * i / cells, x1 = -1.18f + 2.36f * (i + 1) / cells;
      box(g, cx, by, u, x0, 0.62f, x1, 0.70f, FG_(i & 1 ? rgb(24, 24, 28) : rgb(240, 240, 240)));
      box(g, cx, by, u, x0, 0.70f, x1, 0.78f, FG_(i & 1 ? rgb(240, 240, 240) : rgb(24, 24, 28)));
    }
    box(g, cx, by, u, -1.18f, 0.56f, 1.18f, 0.62f, FG_(rgb(230, 50, 60)));
  }

  struct Row { float sc1, sx1, sy1, sw1, sc2, sx2, sy2, sw2; int clip; bool ok; };

  void drawWorld(Gfx& out, const Game& G) const {
    Clip g(out, ROADBOT);   // keeps every road row, rumble strip and sprite inside the screen
    const Track& tr = track();
    const float PZ = CAMH * DEPTH;
    float camZ = wrapZ(G.z - PZ);
    int baseIdx = segOf(camZ);
    float basePct = (camZ - baseIdx * SEGL) / SEGL;
    float camY = CAMH + roadY(G.z), camX = G.x * ROADW;
    int zoneBase = zoneOf(baseIdx);

    drawSky(g);
    g.fillRect(0, HOR, W, ROADBOT - HOR, grassCol(zoneBase, false));

    Row rows[DRAWN];
    float x = 0, dx = -tr.curve[baseIdx] * basePct * CK;
    int maxy = ROADBOT;
    for (int n = 0; n < DRAWN; n++) {
      int idx = (baseIdx + n) % NSEG;
      Row& r = rows[n]; r.ok = false; r.clip = maxy;
      float z1 = (n - basePct) * SEGL, z2 = z1 + SEGL;
      float cx1 = x - camX, cx2 = x + dx - camX;
      float y1w = tr.y[idx] - camY, y2w = tr.y[idx + 1] - camY;   // y[NSEG] = y[0]: the lap closes
      if (z1 > DEPTH) {
        r.sc1 = DEPTH / z1; r.sx1 = W / 2 + r.sc1 * cx1 * (W / 2); r.sy1 = HOR - r.sc1 * y1w * KV; r.sw1 = r.sc1 * ROADW * (W / 2);
        r.sc2 = DEPTH / z2; r.sx2 = W / 2 + r.sc2 * cx2 * (W / 2); r.sy2 = HOR - r.sc2 * y2w * KV; r.sw2 = r.sc2 * ROADW * (W / 2);
        if (r.sy2 < r.sy1 && r.sy2 < maxy) {
          r.ok = true;
          int top = (int)ceilf(r.sy2), bot = (int)ceilf(r.sy1); if (bot > maxy) bot = maxy; if (top < 0) top = 0;
          if (bot > top) {
            int zone = zoneOf(idx);
            bool light = (idx / 3) % 2 == 0;
            int fog = (int)(250.f * (float)n * n / (DRAWN * DRAWN)); if (fog > 230) fog = 230;
            uint16_t haze = rgb(255, 150, 100);
            auto FG_ = [&](uint16_t c) { return mix(c, haze, fog); };
            uint16_t cGrass = FG_(grassCol(zone, light)), cRoad = FG_(light ? rgb(104, 100, 116) : rgb(92, 88, 104));
            uint16_t cRumble = FG_(light ? rgb(230, 230, 232) : rgb(214, 44, 52)), cLane = FG_(rgb(236, 236, 230));
            g.fillRect(0, top, W, bot - top, cGrass);
            float inv = 1.f / (r.sy1 - r.sy2);
            for (int row = top; row < bot; row++) {
              float t = (row + 0.5f - r.sy2) * inv;
              float xc = r.sx2 + (r.sx1 - r.sx2) * t, wr = r.sw2 + (r.sw1 - r.sw2) * t;
              int rw = (int)(wr * 0.13f); if (rw < 1) rw = 1;
              int xl = (int)(xc - wr), xr = (int)(xc + wr);
              g.fillRect(xl - rw, row, rw, 1, cRumble);
              g.fillRect(xr, row, rw, 1, cRumble);
              g.fillRect(xl, row, xr - xl, 1, cRoad);
              if (light) {
                int mw = (int)(wr * 0.035f); if (mw < 1) mw = 1;
                int mx = (int)(wr * 0.34f);
                g.fillRect((int)xc - mx - mw / 2, row, mw, 1, cLane);
                g.fillRect((int)xc + mx - mw / 2, row, mw, 1, cLane);
              }
            }
            maxy = top;
          }
        }
      }
      x += dx; dx += tr.curve[idx] * CK;
    }

    // sprites back to front: gate, roadside objects, traffic
    float gateZ = wrapZ(G.z + G.nextCpDist());
    int gateIdx = segOf(gateZ);
    int carN[NCAR]; float carP[NCAR];
    for (int i = 0; i < NCAR; i++) {
      carN[i] = -1;
      const Car& c = G.cars[i];
      if (!c.alive) continue;
      float dzc = relZ(c.z, camZ);
      if (dzc < 0) continue;
      float u = dzc + basePct * SEGL;
      int n = (int)(u / SEGL);
      if (n >= DRAWN) continue;
      carN[i] = n; carP[i] = u / SEGL - n;
    }
    for (int n = DRAWN - 1; n >= 0; n--) {
      const Row& r = rows[n];
      int idx = (baseIdx + n) % NSEG;
      int fog = (int)(250.f * (float)n * n / (DRAWN * DRAWN)); if (fog > 230) fog = 230;
      if (r.sc1 > 0 && n >= 1 && r.clip > HOR - 30) {
        Clip c(g, r.clip);
        if (idx == gateIdx) drawGate(c, (int)r.sx1, (int)r.sy1, r.sw1, fog);
        for (int side = -1; side <= 1; side += 2) {
          Obj o = objAt(idx, side);
          if (o.kind == S_NONE) continue;
          float cxo = r.sx1 + side * o.off * r.sw1;
          if (cxo < -r.sw1 || cxo > W + r.sw1) continue;
          int dir = tr.curve[idx] > 0 ? 1 : -1;
          if (r.sw1 > 220) continue;   // right next to the car: skip (avoids a huge slab over the screen)
          float k = o.kind == S_CHEV ? 0.6f : o.kind == S_BILL ? 0.8f : 0.8f;
          drawObj(c, o.kind, (int)cxo, (int)r.sy1, r.sw1 * k, dir, fog);
        }
      }
      for (int i = 0; i < NCAR; i++) if (carN[i] == n && r.sc1 > 0) {
        const Car& car = G.cars[i];
        float p = carP[i];
        float sx = r.sx1 + (r.sx2 - r.sx1) * p, sy = r.sy1 + (r.sy2 - r.sy1) * p, sw = r.sw1 + (r.sw2 - r.sw1) * p;
        float wob = car.hit > 0 ? sinf(car.hit * 40.f) * 0.25f : 0;
        int cw = (int)(sw * 0.31f);
        int cxs = (int)(sx + (car.x + wob) * sw);
        if (sy > r.clip + 2) continue;
        Clip c(g, r.clip);
        drawCar(c, cxs, (int)sy, cw, carCol(car.col), 0, false, false, fog);
      }
    }
  }

  void drawPlayerCar(Gfx& g) const {
    if (game.crashT > 0 && game.spinT <= 0 && ((now / 70) & 1)) return;   // flicker after a crash
    float lean = game.steer;
    int cx = W / 2;
    if (game.spinT > 0) { lean = sinf(game.spinT * 14.f) * 1.6f; cx += (int)(sinf(game.spinT * 9.f) * 6); }
    if (game.skid > 0.3f) lean += (roadCurve(game.z) > 0 ? -1 : 1) * game.skid * 0.5f;
    int by = CARY + ((game.speed > 800 && ((now / 80) & 1)) ? 1 : 0);
    if (game.offroad && game.speed > 800) by += (now / 50) & 1;
    drawCar(g, cx + (int)(game.steer * 2), by, 36, rgb(226, 36, 52), lean, true, game.phase == Game::RUN && false, 0);
  }

  // ---- HUD and screens ----
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 126, W, 9, kBG); ct(g, 120, 127, 1, kDIM, kBG, s); }

  void drawHud(Gfx& g) const {
    char b[40];
    // time (left), speed (right), score (centre)
    bool low = game.time < 8.f && game.phase == Game::RUN;
    uint16_t tc = low && ((now / 250) & 1) ? kRED : kYEL;
    dt(g, 5, 2, 1, kFG, NOBG, T("ВРЕМЯ", "TIME"));
    snprintf(b, sizeof b, "%d", (int)ceilf(game.time));
    dt(g, 5, 11, 3, tc, NOBG, b);
    snprintf(b, sizeof b, "%d", game.kmh());
    rt(g, W - 5, 11, 3, kFG, NOBG, b);
    rt(g, W - 5, 2, 1, kFG, NOBG, T("км/ч", "km/h"));
    snprintf(b, sizeof b, "%u", (unsigned)game.score());
    ct(g, 120, 2, 1, kFG, NOBG, b);
    snprintf(b, sizeof b, "CP %d", game.cp + 1);
    ct(g, 120, 11, 1, kCYN, NOBG, b);
    // progress to the next gate
    float f = 1.f - game.nextCpDist() / CP_LEN; f = clampf(f, 0.f, 1.f);
    g.fillRect(0, 124, W, 2, kDK);
    g.fillRect(0, 124, (int)(f * W), 2, game.nextCpDist() < 30 * SEGL ? kYEL : kOR);
  }

  void draw(Gfx& g) const {
    g.clear(kBG);
    if (scr == TITLE) { drawTitle(g); return; }
    int ox = 0, oy = 0;
    if (shakeMs) {
      uint32_t h = now * 2654435761u; int a = shakeAmp * (int)shakeMs / 380 + 1;
      ox = (int)((h >> 8) % (2 * a + 1)) - a; oy = (int)((h >> 18) % (2 * a + 1)) - a;
    }
    {
      Shift s(g, ox, oy);
      drawWorld(s, game);
      for (const auto& p : pops) if (p.alive && !p.s[0]) s.fillRect((int)p.x, (int)p.y, 2, 2, p.col);
      drawPlayerCar(s);
    }
    for (const auto& p : pops) if (p.alive && p.s[0]) dt(g, (int)p.x - tw(p.s, p.size) / 2, (int)p.y, p.size, p.col, NOBG, p.s);
    drawHud(g);
    if (flashMs) g.fillRect(0, 22, W, 2, kFG);
    if (game.phase == Game::COUNT) {
      int n = (int)ceilf(game.countT); if (n < 1) n = 1;
      char b[4]; snprintf(b, sizeof b, "%d", n);
      int sz = 5;
      ct(g, 122, 52, sz, kBG, NOBG, b); ct(g, 120, 50, sz, n == 1 ? kGRN : kYEL, NOBG, b);
    } else if (bannerMs && game.phase == Game::RUN) {
      uint16_t c = bannerCol;
      ct(g, 121, 31, 2, kBG, NOBG, banner); ct(g, 120, 30, 2, c, NOBG, banner);
    }
    if (game.phase == Game::OVER && overMs > 500) drawOver(g);
    if (scr == MENU) { drawMenu(g); return; }
    if (game.phase == Game::COUNT) hint(g, T("Пробел газ  S тормоз  </> руль  Tab меню", "Space gas  S brake  </> steer  Tab menu"));
    else if (game.phase == Game::OVER) hint(g, T("Enter: ещё раз", "Enter: again"));
    else hint(g, T("Пробел газ  S тормоз  </> руль  Tab меню", "Space gas  S brake  </> steer  Tab menu"));
  }

  void panel(Gfx& g, int x, int y, int w, int h) const {
    g.fillRect(x, y, w, h, kBG); g.drawRect(x, y, w, h, kOR); g.drawRect(x + 1, y + 1, w - 2, h - 2, kOR);
  }

  void drawOver(Gfx& g) const {
    panel(g, 30, 22, 180, 94);
    ct(g, 120, 28, 2, kRED, kBG, T("ВРЕМЯ ВЫШЛО", "TIME UP"));
    char b[40];
    snprintf(b, sizeof b, "%s %u", T("счёт", "score"), (unsigned)game.score());
    ct(g, 120, 50, 2, kYEL, kBG, b);
    snprintf(b, sizeof b, "%um  %s %u  CP %d", (unsigned)game.meters(), T("обгонов", "passes"), (unsigned)game.passes, game.cp);
    ct(g, 120, 70, 1, kFG, kBG, b);
    if (newRecord) ct(g, 120, 82, 1, kGRN, kBG, T("НОВЫЙ РЕКОРД!", "NEW RECORD!"));
    else { snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)best); ct(g, 120, 82, 1, kDIM, kBG, b); }
    ct(g, 120, 98, 1, kOR, kBG, overMs > 1200 ? T("Enter: ещё раз", "Enter: drive again") : "");
  }

  void drawTitle(Gfx& g) const {
    drawWorld(g, game);
    drawPlayerCar(g);
    // logo
    g.fillRect(0, 10, W, 40, kBG);
    for (int i = 0; i < 4; i++) g.fillRect(0, 10 + i * 1, W, 1, i & 1 ? rgb(255, 60, 150) : rgb(250, 140, 40));
    g.fillRect(0, 49, W, 1, rgb(80, 230, 240));
    ct(g, 122, 19, 4, rgb(255, 60, 150), NOBG, "CRUISE");
    ct(g, 120, 17, 4, rgb(255, 232, 90), NOBG, "CRUISE");
    ct(g, 120, 53, 1, kFG, NOBG, "");
    g.fillRect(40, 60, 160, 36, kBG); g.drawRect(40, 60, 160, 36, kDK);
    char b[40];
    snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)best);
    ct(g, 120, 65, 2, kYEL, kBG, b);
    ct(g, 120, 84, 1, kFG, kBG, T("Enter / Пробел: старт", "Enter / Space: start"));
    snprintf(b, sizeof b, "%s %s   Tab %s", T("наклон", "tilt"), set.tilt ? T("вкл", "on") : T("выкл", "off"), T("меню", "menu"));
    hint(g, T("T наклон  Tab меню  Enter старт", "T tilt  Tab menu  Enter start"));
    (void)b;
  }

  void drawMenu(Gfx& g) const {
    panel(g, 36, 22, 168, 96);
    ct(g, 120, 27, 1, kOR, kBG, paused ? T("ПАУЗА", "PAUSED") : T("МЕНЮ", "MENU"));
    for (int i = 0; i < 4; i++) {
      int y = 41 + i * 17;
      bool on = i == sel;
      if (on) g.fillRect(40, y - 3, 160, 14, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      const char* label = ""; const char* val = "";
      switch (i) {
        case 0: label = T("Продолжить", "Resume"); break;
        case 1: label = T("Язык", "Language"); val = set.lang == 0 ? "RU" : "EN"; break;
        case 2: label = T("Звук", "Sound"); val = set.sound ? T("вкл", "on") : T("выкл", "off"); break;
        default: label = T("Руль наклоном", "Tilt steering"); val = set.tilt ? T("вкл", "on") : T("выкл", "off");
      }
      dt(g, 46, y, 1, fg, bg, label);
      if (val[0]) rt(g, 196, y, 1, on ? kBG : kYEL, bg, val);
    }
    hint(g, T("; . выбор  Enter ок  Tab назад", "; . move  Enter ok  Tab back"));
  }
};

}  // namespace cr
