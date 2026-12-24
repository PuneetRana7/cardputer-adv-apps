// skate logic (no hardware): skater physics, obstacles (cone, bin, rail, ramp, gap), tricks and combos, grind balance,
// landings (clean / sloppy / bail), score with a multiplier, lives, spawning and the saved layout.
// Everything here is unit-tested on the host. Units: pixels and seconds; "h" is the height of the board above the street.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace sk {

constexpr int SKX = 70;               // the skater stays at this screen x, the world scrolls left
constexpr float GRAV = 560.f;
constexpr float OLLIE_V = 200.f;      // ollie take-off speed
constexpr float RAMP_V = 150.f, RAMP_BOOST_V = 260.f;   // leaving a ramp: plain / with Space pressed on the ramp
constexpr float RAIL_H = 11.f, RAMP_H = 14.f;
constexpr float SPEED0 = 90.f, SPEED_MAX = 150.f, SPEED_ACC = 1.5f;
constexpr int MAXLIVES = 3, MAXCHAIN = 8;
constexpr float LINE_S = 2.5f;        // a line (chain of tricks) survives this long on the ground
constexpr float TRICK_WINDOW = 0.14f; // second arrow within this time makes a combo
constexpr int NOBS = 12;
constexpr float SPAWN_X = 262.f;

// arrow keys as bits: Up ';'  Down '.'  Left ','  Right '/'
enum Dir : uint8_t { D_U = 1, D_D = 2, D_L = 4, D_R = 8 };

enum TrickKind : uint8_t { TK_FLIP, TK_SPIN, TK_BOTH };
struct TrickDef { const char* name; uint16_t pts; uint8_t mask; TrickKind kind; float turns; float dur; bool heel; };
// single arrow = basic trick, two arrows at once = combo trick (turns: rotations of the board)
constexpr TrickDef TRICKS[] = {
  {"Kickflip", 100, D_U, TK_FLIP, 1.f, 0.40f, false},
  {"Heelflip", 100, D_D, TK_FLIP, 1.f, 0.40f, true},
  {"Shove-it", 80, D_L, TK_SPIN, 1.f, 0.40f, false},
  {"180", 80, D_R, TK_SPIN, 0.5f, 0.34f, false},
  {"Hardflip", 250, D_U | D_L, TK_BOTH, 1.f, 0.50f, false},
  {"360 Flip", 300, D_U | D_R, TK_BOTH, 1.f, 0.52f, false},
  {"Varial Heel", 250, D_D | D_L, TK_BOTH, 1.f, 0.50f, true},
  {"Laser Flip", 300, D_D | D_R, TK_BOTH, 1.f, 0.52f, true},
  {"360 Shove", 200, D_L | D_R, TK_SPIN, 2.f, 0.50f, false},
  {"Double Flip", 350, D_U | D_D, TK_FLIP, 2.f, 0.56f, false},
};
constexpr int NTRICK = sizeof(TRICKS) / sizeof(TRICKS[0]);
inline int findTrick(uint8_t mask) { for (int i = 0; i < NTRICK; i++) if (TRICKS[i].mask == mask) return i; return -1; }
inline int bits(uint8_t m) { return (m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1); }

enum Kind : uint8_t { K_CONE, K_BIN, K_RAIL, K_RAMP, K_GAP };
struct Obs {
  Kind kind = K_CONE; float x = 0, w = 0, h = 0;
  bool alive = false, scored = false;
};

enum State : uint8_t { ROLL, AIR, GRIND, BAIL };
enum Quality : uint8_t { Q_CLEAN, Q_SLOPPY, Q_BAIL };

// events for sound and effects (bits, cleared by the app after it reads them)
enum Ev : uint32_t {
  EV_OLLIE = 1, EV_CLEAN = 2, EV_SLOPPY = 4, EV_BAIL = 8, EV_TRICK = 16, EV_TRICK_DONE = 32, EV_GRIND = 64,
  EV_GRIND_TICK = 128, EV_BANK = 256, EV_BONUS = 512, EV_OVER = 1024, EV_GRAB = 2048, EV_BOOST = 4096, EV_RAMP = 8192
};
enum MsgKind : uint8_t { M_TRICK, M_BANK, M_BONUS, M_BAIL, M_INFO };
struct Msg { char s[20]; MsgKind kind; };

// exactly uniform random numbers (as in the other apps): src returns 32 random bits
struct Rng {
  uint32_t (*src)() = nullptr;
  uint32_t below(uint32_t n) {
    if (n <= 1) return 0;
    uint32_t lim = (uint32_t)(0u - n) % n, r;
    do { r = src(); } while (r < lim);
    return r % n;
  }
};

struct Input {
  bool jump = false;        // Space / BtnA: new press
  bool jumpHeld = false;    // Space is down (grab)
  uint8_t dirs = 0;         // new arrow presses this frame (Dir bits)
  bool ok = false;          // Enter / Space / BtnA in menus and on the title (the app decides)
  bool menu = false;        // Tab
};

struct Game {
  Rng rng;
  // skater
  State st = ROLL;
  float h = 0, vy = 0, tAir = 0;
  float speed = SPEED0, dist = 0, t = 0;
  // obstacles
  Obs obs[NOBS];
  // run
  int lives = MAXLIVES;
  bool over = false, newBest = false, noSpawn = false;   // noSpawn: tests place obstacles by hand
  uint32_t score = 0, best = 0, pending = 0;
  int chain = 0;               // tricks in the current line; the multiplier
  float lineT = 0;
  uint32_t tricksDone = 0, bestChain = 0, bestLine = 0, lineSum = 0;
  // trick
  int trick = -1; float tt = 0, tdur = 0; int lastTrick = -1;
  uint8_t dwin = 0; float dwinT = 0; uint8_t firstDir = 0;
  bool grabbing = false; float grabAcc = 0;
  float jbuf = 0; bool boost = false;
  // grind
  int rail = -1; float bal = 0, balV = 0, grindT = 0, grindAcc = 0; int grindTicks = 0;
  // bail
  float bailT = 0;
  // outputs
  uint32_t ev = 0;
  Msg msgs[6]; int nmsg = 0;
  uint32_t lastBank = 0;

  void msg(const char* s, MsgKind k) {
    if (nmsg >= 6) { for (int i = 1; i < 6; i++) msgs[i - 1] = msgs[i]; nmsg = 5; }
    snprintf(msgs[nmsg].s, sizeof msgs[nmsg].s, "%s", s); msgs[nmsg].kind = k; nmsg++;
  }

  void newRun() {
    uint32_t b = best; Rng r = rng;
    *this = Game(); best = b; rng = r;
    obs[0].alive = true; obs[0].kind = K_CONE; obs[0].x = 330; obs[0].w = 7; obs[0].h = 9;   // gentle start: first obstacle is a cone
    t = 0;
  }

  // ---- terrain ----
  // street height under screen x: 0 on the street, up a ramp, -1000 over a gap (nothing to land on)
  float surface(float x) const {
    float g = 0;
    for (const auto& o : obs) {
      if (!o.alive) continue;
      if (o.kind == K_RAMP && x >= o.x && x <= o.x + o.w) { float r = RAMP_H * (x - o.x) / o.w; if (r > g) g = r; }
      if (o.kind == K_GAP && x > o.x + 2 && x < o.x + o.w - 2) return -1000.f;
    }
    return g;
  }
  bool onRamp() const { return surface(SKX) > 0.5f; }
  int railUnder() const {
    for (int i = 0; i < NOBS; i++) if (obs[i].alive && obs[i].kind == K_RAIL && SKX >= obs[i].x - 3 && SKX <= obs[i].x + obs[i].w + 3) return i;
    return -1;
  }
  // true when the body hits a cone, bin or rail side at height h
  bool hitsSolid() const {
    for (const auto& o : obs) {
      if (!o.alive) continue;
      bool ov = SKX + 6 > o.x && SKX - 6 < o.x + o.w;
      if (!ov) continue;
      if ((o.kind == K_CONE || o.kind == K_BIN) && h < o.h - 1) return true;
      if (o.kind == K_RAIL && h < RAIL_H - 3 && st != GRIND) return true;
    }
    return false;
  }

  // ---- actions ----
  void ollie(float v) {
    st = AIR; vy = v; tAir = 0; grabbing = false; grabAcc = 0; dwin = 0; trick = -1; ev |= EV_OLLIE;
  }
  void startTrick(int idx) {
    trick = idx; tt = 0; tdur = TRICKS[idx].dur; dwin = 0; ev |= EV_TRICK;
    msg(TRICKS[idx].name, M_TRICK);
  }
  void finishTrick() {
    int idx = trick; if (idx < 0) return;
    uint32_t pts = TRICKS[idx].pts;
    if (idx == lastTrick) pts /= 2;     // the same trick again pays half
    pending += pts; lastTrick = idx; tricksDone++;
    if (chain < MAXCHAIN) chain++;
    if ((uint32_t)chain > bestChain) bestChain = chain;
    trick = -1; ev |= EV_TRICK_DONE;
  }
  void resolveDirs() {
    uint8_t m = dwin;
    int idx = findTrick(m);
    if (idx < 0) idx = findTrick(firstDir);   // three or more arrows: the first one counts
    dwin = 0; dwinT = 0;
    if (idx >= 0 && trick < 0) startTrick(idx);
  }
  void pressDirs(uint8_t m) {
    if (st != AIR || trick >= 0 || m == 0) return;
    if (!dwin) { dwinT = 0; firstDir = (uint8_t)(m & -m); }
    dwin |= m;
    if (bits(dwin) >= 2) resolveDirs();
  }
  void bank(bool half) {
    uint32_t m = chain < 1 ? 1 : chain;
    uint32_t gain = pending * m / (half ? 2 : 1);
    if (gain > 0) {
      score += gain; lastBank = gain; ev |= EV_BANK;
      char b[20]; snprintf(b, sizeof b, "+%u", (unsigned)gain); msg(b, M_BANK);
      lineSum += gain; if (lineSum > bestLine) bestLine = lineSum;
    }
    pending = 0;
  }
  void doBail(const char* why) {
    st = BAIL; bailT = 0; lives--; chain = 0; pending = 0; trick = -1; grabbing = false; dwin = 0; lastTrick = -1; lineT = 0;
    lineSum = 0; rail = -1; boost = false;
    if (vy < 60 && h <= 0.5f) vy = 120.f;
    ev |= EV_BAIL; msg(why, M_BAIL);
  }
  void respawn() {
    for (auto& o : obs) if (o.alive && o.x < SKX + 150) o.alive = false;   // clear the way
    st = ROLL; h = 0; vy = 0; speed = SPEED0 + (speed > SPEED0 ? 0 : 0); lineT = 0; jbuf = 0;
    h = surface(SKX); if (h < 0) h = 0;
  }
  void gameOver() {
    over = true; ev |= EV_OVER;
    if (score > best) { best = score; newBest = true; }
  }

  Quality landQuality() {
    Quality q = Q_CLEAN;
    if (trick >= 0) { if (tt / tdur >= 0.8f) { finishTrick(); q = Q_SLOPPY; } else return Q_BAIL; }
    if (grabbing) q = Q_SLOPPY;
    return q;
  }
  void landOn(float g, int railIdx) {
    Quality q = landQuality();
    dwin = 0;
    if (q == Q_BAIL) { h = g > 0 ? g : 0; doBail("Wipeout"); return; }
    grabbing = false;
    if (railIdx >= 0) {
      st = GRIND; rail = railIdx; h = RAIL_H; vy = 0; grindT = 0; grindAcc = 0; grindTicks = 0;
      bal = (rng.below(2) ? 0.15f : -0.15f) + (q == Q_SLOPPY ? 0.4f : 0.f) * (rng.below(2) ? 1 : -1);
      balV = 0;
      if (chain < MAXCHAIN) chain++;
      if ((uint32_t)chain > bestChain) bestChain = chain;
      msg("50-50", M_TRICK); ev |= EV_GRIND;
      if (q == Q_SLOPPY) msg("Sloppy", M_INFO);
      return;
    }
    st = ROLL; h = g; vy = 0;
    bank(q == Q_SLOPPY);
    if (q == Q_SLOPPY) { chain = 0; lineT = 0; lastTrick = -1; lineSum = 0; ev |= EV_SLOPPY; msg("Sloppy", M_INFO); }
    else { ev |= EV_CLEAN; lineT = LINE_S; }
    if (chain == 0) { lastTrick = -1; lineSum = 0; }
    if (jbuf > 0) { jbuf = 0; ollie(OLLIE_V); }
  }

  // ---- spawning ----
  float lastEnd() const {
    float e = 0; for (const auto& o : obs) if (o.alive && o.x + o.w > e) e = o.x + o.w;
    return e;
  }
  Obs* freeSlot() { for (auto& o : obs) if (!o.alive) return &o; return nullptr; }
  void place(Kind k, float x) {
    Obs* o = freeSlot(); if (!o) return;
    *o = Obs(); o->alive = true; o->kind = k; o->x = x;
    switch (k) {
      case K_CONE: o->w = 7; o->h = 9; break;
      case K_BIN: o->w = 12; o->h = 13; break;
      case K_RAIL: o->w = (float)(80 + rng.below(40)); o->h = RAIL_H; break;
      case K_RAMP: o->w = 36; o->h = RAMP_H; break;
      default: o->w = (float)(40 + rng.below(13)); o->h = 0;
    }
  }
  void spawn() {
    while (lastEnd() < SPAWN_X) {
      float e = lastEnd();
      float x = (e < SPAWN_X - 60 ? SPAWN_X : e) + 100.f + (float)rng.below(80) + speed * 0.3f;
      if (e < 1) x = SPAWN_X;
      uint32_t r = rng.below(100);
      bool late = dist > 500;
      Kind k;
      if (r < 24) k = K_CONE;
      else if (r < 38) k = late ? K_BIN : K_CONE;
      else if (r < 62) k = K_RAIL;
      else if (r < 84) k = K_RAMP;
      else k = dist > 250 ? K_GAP : K_RAIL;
      place(k, x);
      if (k == K_RAMP && rng.below(100) < 55) place(K_RAIL, x + 36 + 0.98f * speed - 28.f - (float)rng.below(16));   // ramp-to-rail line: a boosted ramp jump lands on the rail
    }
  }

  // ---- main step ----
  void step(float dtAll, const Input& in) {
    if (over) return;
    if (dtAll > 0.05f) dtAll = 0.05f;
    // input once per frame
    if (st != BAIL) {
      if (in.jump) {
        if (st == ROLL) { if (onRamp()) { boost = true; ev |= EV_BOOST; } else ollie(OLLIE_V); }
        else if (st == GRIND) { ollie(OLLIE_V * 0.9f); pending += 30; msg("Out", M_BONUS); rail = -1; }
        else if (st == AIR) {
          if (h < 14.f && vy < 0) jbuf = 0.12f;                    // about to land: ollie right away
          else if (trick < 0 && tAir > 0.05f) { grabbing = true; ev |= EV_GRAB; }
        }
      }
      if (in.dirs) {
        if (st == GRIND) {
          if (in.dirs & D_L) balV -= 0.9f;
          if (in.dirs & D_R) balV += 0.9f;
        } else pressDirs(in.dirs);
      }
    }
    int n = (int)ceilf(dtAll / 0.012f); if (n < 1) n = 1;
    float d = dtAll / n;
    for (int i = 0; i < n && !over; i++) sub(d, in);
  }

  void sub(float d, const Input& in) {
    t += d;
    if (st == BAIL) {
      bailT += d;
      speed -= speed * 2.8f * d;
      float dx = speed * d; dist += dx; for (auto& o : obs) if (o.alive) o.x -= dx;
      if (h > 0 || vy > 0) { vy -= GRAV * d; h += vy * d; if (h < 0) { h = 0; vy = vy < -70 ? -vy * 0.3f : 0; } }
      if (bailT >= 1.2f) { if (lives <= 0) gameOver(); else respawn(); }
      return;
    }
    if (speed < SPEED_MAX) { speed += SPEED_ACC * d; if (speed > SPEED_MAX) speed = SPEED_MAX; }
    float dx = speed * d; dist += dx;
    for (auto& o : obs) if (o.alive) { o.x -= dx; if (o.x + o.w < -30) o.alive = false; }
    if (!noSpawn) spawn();
    if (jbuf > 0) jbuf -= d;
    if (st == ROLL && lineT > 0) { lineT -= d; if (lineT <= 0) { chain = 0; lastTrick = -1; lineSum = 0; } }

    // obstacles passed behind: small bonus
    for (auto& o : obs) if (o.alive && !o.scored && o.x + o.w < SKX - 8) {
      o.scored = true;
      uint32_t b = o.kind == K_CONE ? 20 : o.kind == K_BIN ? 30 : o.kind == K_GAP ? 60 : 0;
      if (b) {
        score += b; ev |= EV_BONUS;
        const char* nm = o.kind == K_GAP ? "Gap +60" : o.kind == K_BIN ? "+30" : "+20";
        msg(nm, M_BONUS);
      }
    }

    if (st == ROLL) {
      float g = surface(SKX);
      if (g <= -999.f) { vy = 0; st = AIR; tAir = 0; }                       // rolled into a gap
      else if (g < h - 0.01f) {                                              // rolled off the end of a ramp
        st = AIR; vy = boost ? RAMP_BOOST_V : RAMP_V; tAir = 0; ev |= EV_RAMP; boost = false;
      } else h = g;
      if (hitsSolid()) { doBail("Crash"); return; }
    }
    if (st == AIR) {
      float prev = h;
      vy -= GRAV * d; h += vy * d; tAir += d;
      if (trick >= 0) { tt += d; if (tt >= tdur) finishTrick(); }
      if (dwin) { dwinT += d; if (dwinT >= TRICK_WINDOW) resolveDirs(); }
      if (grabbing) {
        if (!in.jumpHeld) grabbing = false;
        else { grabAcc += 60.f * d; if (grabAcc >= 1.f) { uint32_t p = (uint32_t)grabAcc; pending += p; grabAcc -= p; } }
      }
      if (hitsSolid()) { doBail("Crash"); return; }
      float g = surface(SKX);
      if (g <= -999.f) {
        if (h < -22.f) { doBail("Fell"); return; }
      } else if (vy <= 0) {
        int r = railUnder();
        if (r >= 0 && prev >= RAIL_H - 0.5f && h < RAIL_H && g < RAIL_H) { landOn(RAIL_H, r); return; }
        if (h <= g) { landOn(g, -1); return; }
      } else if (h < g) h = g;
    }
    if (st == GRIND) {
      const Obs& r = obs[rail];
      grindT += d; grindAcc += d;
      balV += bal * 2.4f * d;                      // the board wants to tip over: inverted pendulum
      if (balV > 1.6f) balV = 1.6f; if (balV < -1.6f) balV = -1.6f;
      bal += balV * d;
      if (grindAcc >= 0.1f) { grindAcc -= 0.1f; grindTicks++; pending += 12; ev |= EV_GRIND_TICK; }
      if (bal >= 1.f || bal <= -1.f) { doBail("Slipped"); return; }
      if (!r.alive || r.x + r.w < SKX - 2) {      // end of the rail: hop off and keep tricking
        st = AIR; vy = 90.f; tAir = 0.1f; rail = -1; h = RAIL_H; msg("Off", M_INFO);
      }
    }
  }
};

// ---- saved state ----
struct Settings { uint8_t lang = 1, sound = 1; };   // lang 0 = RU, 1 = EN (English by default, as in the other apps)

struct Saved {
  uint8_t ver = 1; Settings set; uint8_t pad[2] = {0, 0};
  uint32_t best = 0, runs = 0, bestLine = 0, tricks = 0;
};
inline bool valid(const Saved& s) {
  return s.ver == 1 && s.set.lang <= 1 && s.set.sound <= 1 && s.best <= 99999999u && s.bestLine <= 99999999u;
}

}  // namespace sk
