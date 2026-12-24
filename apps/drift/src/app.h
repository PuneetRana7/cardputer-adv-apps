// drift application: title with track choice, 3-2-1, a 90 second score run, menu, result; tyre marks, smoke, sound events and
// drawing. Generic over gx::Gfx, so the same code runs on the device, in the host tests and in the screenshot tool.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "logic.h"
#include "text.h"

namespace dr {
using namespace gx;

constexpr float RUN_S = 90.0f;
constexpr float DT = 1.0f / 60.0f;

struct Input {
  float steer = 0;                       // held: -1 left .. +1 right
  bool gas = false, brake = false, hand = false;   // held
  bool ok = false, menu = false;         // edges: Enter / Space, Tab
  bool up = false, down = false, left = false, right = false;   // edges (menus, track choice)
};

struct Tone { uint16_t hz, ms; };

struct Mark { int16_t x, y; };
struct Smoke { float x, y, vx, vy, life, max; bool alive; };
struct Pop { float x, y, life; char s[14]; uint16_t col; uint8_t size; bool alive; };

// asphalt palette
constexpr uint16_t kGRASS = rgb(34, 92, 48), kGRASS2 = rgb(44, 112, 58), kGRASS3 = rgb(26, 72, 40), kASPH = rgb(84, 86, 98),
                   kASPH2 = rgb(98, 100, 112), kMARK = rgb(24, 24, 30), kMARKOLD = rgb(58, 60, 70), kLINE = rgb(210, 190, 70),
                   kCURB1 = rgb(214, 56, 50), kCURB2 = rgb(236, 232, 224), kSHADOW = rgb(46, 48, 58);

struct App {
  enum Screen : uint8_t { TITLE, READY, PLAY, MENU, RESULT };
  enum MenuItem : uint8_t { M_RESUME, M_RESTART, M_LANG, M_SOUND, M_TRACKS, M_RESET };
  Screen scr = TITLE, menuFrom = TITLE;
  Saved sv;
  Track track;
  Car car;
  Score sc;
  int sel = 0; bool resetArmed = false;
  uint8_t items[6]; int nItems = 0;
  bool dirty = false, started = false, newRecord = false;
  uint32_t now = 0, visual = 1, accMs = 0;
  float timeLeft = RUN_S, readyT = 0, shake = 0, runT = 0;
  float camX = 0, camY = 0;
  int lastCount = 4;
  Controls ctl;
  // effects
  static constexpr int NMARK = 900, NSMOKE = 44, NPOP = 8;
  Mark marks[NMARK]; int markHead = 0, markN = 0; float markAcc = 0;
  Smoke smoke[NSMOKE];
  Pop pops[NPOP];
  Tone q[16]; int qh = 0, qt = 0; uint32_t noteEnd = 0;
  uint32_t resultAt = 0;

  const char* T(const char* ru, const char* en) const { return sv.set.lang == 0 ? ru : en; }
  const char* trackName(int i) const { return sv.set.lang == 0 ? DEFS[i].ru : DEFS[i].en; }

  App() { memset(smoke, 0, sizeof smoke); memset(pops, 0, sizeof pops); memset(marks, 0, sizeof marks); }

  void begin(uint32_t (*src)(), const Saved* s) {
    visual = src() | 1;
    if (s && valid(*s)) sv = *s;
    chooseTrack(sv.lastTrack);
  }
  Saved pack() const { return sv; }
  void chooseTrack(int i) {
    i = (i % NTRACKS + NTRACKS) % NTRACKS;
    sv.lastTrack = (uint8_t)i;
    track.build(i);
    car.place(track, 0);
    camX = car.x; camY = car.y;
  }

  // ---- sound ----
  void tone(int hz, int ms) { if (sv.set.sound && ((qt + 1) & 15) != qh) { q[qt] = {(uint16_t)hz, (uint16_t)ms}; qt = (qt + 1) & 15; } }
  bool takeTone(uint32_t t, int& hz, int& ms) {
    if (t < noteEnd) return false;
    if (qh != qt) { hz = q[qh].hz; ms = q[qh].ms; noteEnd = t + ms + 4; qh = (qh + 1) & 15; return true; }
    if (scr == PLAY && sv.set.sound) {   // engine, tyre squeal while sliding
      if (car.sliding && car.speed > 35.0f) { hz = 1000 + (int)(vis() % 5) * 90 + (int)(car.speed * 2); ms = 40; noteEnd = t + 40; return true; }
      hz = 70 + (int)(car.speed * 1.3f) + (ctl.gas ? 25 : 0); ms = 60; noteEnd = t + 62; return true;
    }
    return false;
  }

  uint32_t vis() { visual ^= visual << 13; visual ^= visual >> 17; visual ^= visual << 5; return visual; }
  float rnd() { return (vis() & 0xFFFF) / 65535.0f; }

  // ---- run control ----
  void startRun() {
    car.place(track, 0);
    sc = Score();
    timeLeft = RUN_S; runT = 0; readyT = 0; lastCount = 4; shake = 0; newRecord = false; accMs = 0;
    markHead = markN = 0; markAcc = 0;
    memset(smoke, 0, sizeof smoke); memset(pops, 0, sizeof pops);
    camX = car.x; camY = car.y;
    scr = READY;
  }
  void finishRun() {
    sc.finish();
    if (sc.total > sv.best[track.id]) { sv.best[track.id] = sc.total; newRecord = true; dirty = true; }
    scr = RESULT; resultAt = now;
    if (newRecord) { tone(660, 80); tone(880, 80); tone(1320, 160); } else { tone(440, 90); tone(330, 140); }
  }

  void pop(float x, float y, const char* s, uint16_t col, int size) {
    int slot = 0; float least = 1e9f;
    for (int i = 0; i < NPOP; i++) { if (!pops[i].alive) { slot = i; least = -1; break; } if (pops[i].life < least) { least = pops[i].life; slot = i; } }
    Pop& p = pops[slot];
    p.alive = true; p.x = x; p.y = y; p.life = 1.1f; p.col = col; p.size = (uint8_t)size;
    snprintf(p.s, sizeof p.s, "%s", s);
  }
  void puff(float x, float y, float vx, float vy, float life) {
    for (auto& s : smoke) if (!s.alive) { s.alive = true; s.x = x; s.y = y; s.vx = vx; s.vy = vy; s.life = s.max = life; return; }
  }
  int liveSmoke() const { int n = 0; for (auto& s : smoke) if (s.alive) n++; return n; }
  void addMark(float x, float y) {
    marks[markHead] = {(int16_t)lroundf(x), (int16_t)lroundf(y)};
    markHead = (markHead + 1) % NMARK; if (markN < NMARK) markN++;
  }

  // ---- logic ----
  void update(const Input& in, uint32_t t) {
    uint32_t dtMs = started && t > now ? t - now : 0;
    if (dtMs > 250) dtMs = 250;
    started = true; now = t;
    if (scr == TITLE) { updTitle(in); return; }
    if (scr == MENU) { updMenu(in); return; }
    if (scr == RESULT) {
      if (in.ok && now - resultAt > 800) startRun();
      else if (in.menu) openMenu();
      return;
    }
    if (in.menu) { openMenu(); return; }
    ctl.steer = in.steer; ctl.gas = in.gas; ctl.brake = in.brake; ctl.hand = in.hand;
    accMs += dtMs;
    int steps = 0;
    while (accMs >= 17 && steps < 5) {   // 1000/60 ms per step; a 17 ms frame gives about one step
      accMs -= 17; steps++;
      simStep();
      if (scr != PLAY && scr != READY) break;
    }
    if (steps == 5) accMs = 0;
    // camera
    float tx = car.x + car.vx * 0.32f, ty = car.y + car.vy * 0.32f;
    float k = fminf(1.0f, dtMs / 1000.0f * 6.0f);
    camX += (tx - camX) * k; camY += (ty - camY) * k;
    if (shake > 0) { shake -= dtMs / 1000.0f * 2.5f; if (shake < 0) shake = 0; }
  }

  void simStep() {
    const float dt = DT;
    // pops and smoke live in every state
    for (auto& p : pops) if (p.alive) { p.y -= 22 * dt; p.life -= dt; if (p.life <= 0) p.alive = false; }
    for (auto& s : smoke) if (s.alive) { s.x += s.vx * dt; s.y += s.vy * dt; s.vx *= 0.97f; s.vy *= 0.97f; s.life -= dt; if (s.life <= 0) s.alive = false; }
    if (scr == READY) {
      readyT += dt;
      int c = 3 - (int)(readyT / 0.6f);
      if (c != lastCount) { lastCount = c; if (c > 0) tone(520, 70); else { tone(1040, 220); } }
      if (c <= 0) { scr = PLAY; }
      return;
    }
    runT += dt;
    car.step(track, ctl, dt);
    sc.update(dt, car.speed, car.vf, car.slip);
    // what happened
    if (car.event == EV_CRASH) {
      bool had = sc.open();
      sc.crash();
      shake = fminf(1.0f, 0.4f + car.hitSpeed / 120.0f);
      tone(150, 50); tone(90, 110);
      pop(car.x, car.y - 8, T("УДАР", "CRASH"), kRED, 1);
      (void)had;
      for (int i = 0; i < 6; i++) puff(car.x, car.y, (rnd() - 0.5f) * 60, (rnd() - 0.5f) * 60, 0.5f + rnd() * 0.3f);
    } else if (car.event == EV_SCRAPE) tone(240, 20);
    if (sc.ev & SE_BANK) {
      char b[14]; snprintf(b, sizeof b, "+%u", (unsigned)sc.lastBank);
      pop(car.x, car.y - 10, b, kYEL, 2);
      int s = sc.lastBank > 2000 ? 2 : sc.lastBank > 500 ? 1 : 0;
      tone(700 + s * 150, 40); tone(900 + s * 150, 40); if (s) tone(1200 + s * 120, 70);
    }
    if (sc.ev & SE_LINK) { char b[14]; snprintf(b, sizeof b, "x%d", sc.mult); pop(car.x + 8, car.y + 10, b, kOR, 1); tone(1100 + sc.mult * 80, 50); }
    // tyre marks and smoke
    bool skid = (fabsf(car.slip) > 11.0f && car.speed > 28.0f) || (ctl.hand && car.speed > 28.0f) || (ctl.brake && car.vf > 70.0f);
    float cx = cosf(car.h), sy = sinf(car.h);
    float rx = car.x - cx * 4.5f, ry = car.y - sy * 4.5f;     // rear axle
    if (skid) {
      markAcc += car.speed * dt;
      if (markAcc >= 2.2f) {
        markAcc = 0;
        addMark(rx - sy * 2.2f, ry + cx * 2.2f);
        addMark(rx + sy * 2.2f, ry - cx * 2.2f);
      }
      if (car.sliding && car.speed > 30.0f && (vis() & 3) == 0 && liveSmoke() < NSMOKE - 4) {
        float side = (vis() & 1) ? 2.2f : -2.2f;
        puff(rx - sy * side, ry + cx * side, -car.vx * 0.08f + (rnd() - 0.5f) * 14, -car.vy * 0.08f + (rnd() - 0.5f) * 14, 0.5f + rnd() * 0.5f);
      }
    }
    if (timeLeft > 0) { timeLeft -= dt; if (timeLeft <= 0) { timeLeft = 0; finishRun(); } }
  }

  void openMenu() {
    menuFrom = scr; sel = 0; resetArmed = false; nItems = 0;
    items[nItems++] = M_RESUME;
    if (scr != TITLE) { items[nItems++] = M_RESTART; }
    items[nItems++] = M_LANG; items[nItems++] = M_SOUND;
    if (scr != TITLE) items[nItems++] = M_TRACKS; else items[nItems++] = M_RESET;
    scr = MENU;
  }
  void updTitle(const Input& in) {
    if (in.left) { chooseTrack(sv.lastTrack - 1); dirty = true; tone(500, 25); }
    if (in.right) { chooseTrack(sv.lastTrack + 1); dirty = true; tone(560, 25); }
    if (in.menu) { openMenu(); return; }
    if (in.ok) { tone(700, 40); startRun(); }
  }
  void updMenu(const Input& in) {
    if (in.up) { sel = (sel + nItems - 1) % nItems; resetArmed = false; }
    if (in.down) { sel = (sel + 1) % nItems; resetArmed = false; }
    if (in.menu) { scr = menuFrom; if (scr == RESULT || scr == TITLE) {} return; }
    if (!in.ok) return;
    switch (items[sel]) {
      case M_RESUME: scr = menuFrom; break;
      case M_RESTART: startRun(); break;
      case M_LANG: sv.set.lang ^= 1; dirty = true; break;
      case M_SOUND: sv.set.sound ^= 1; dirty = true; if (sv.set.sound) tone(660, 40); break;
      case M_TRACKS: scr = TITLE; break;
      case M_RESET:
        if (!resetArmed) resetArmed = true;
        else { for (auto& b : sv.best) b = 0; dirty = true; resetArmed = false; scr = TITLE; tone(300, 120); }
        break;
    }
  }

  // ---- drawing helpers ----
  static void quad(Gfx& g, float cx, float cy, float ang, float a, float b, float hl, float hwid, uint16_t col) {
    float fx = cosf(ang), fy = sinf(ang), rx = -fy, ry = fx;
    float ox = cx + fx * a + rx * b, oy = cy + fy * a + ry * b;
    int x0 = (int)lroundf(ox + fx * hl + rx * hwid), y0 = (int)lroundf(oy + fy * hl + ry * hwid);
    int x1 = (int)lroundf(ox + fx * hl - rx * hwid), y1 = (int)lroundf(oy + fy * hl - ry * hwid);
    int x2 = (int)lroundf(ox - fx * hl - rx * hwid), y2 = (int)lroundf(oy - fy * hl - ry * hwid);
    int x3 = (int)lroundf(ox - fx * hl + rx * hwid), y3 = (int)lroundf(oy - fy * hl + ry * hwid);
    g.fillTri(x0, y0, x1, y1, x2, y2, col);
    g.fillTri(x0, y0, x2, y2, x3, y3, col);
  }
  static uint32_t hash2(int a, int b) { uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h; }

  void plate(Gfx& g, const char* left, const char* right) const {
    g.fillRect(0, 0, W, 14, kFG);
    dt(g, 4, 3, 1, kBG, kFG, left);
    rt(g, W - 4, 3, 1, kBG, kFG, right);
  }
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 125, W, 10, kBG); ct(g, 120, 126, 1, kDIM, kBG, s); }

  // ---- drawing ----
  void draw(Gfx& g) const {
    if (scr == TITLE) { drawTitle(g); return; }
    if (scr == MENU && menuFrom == TITLE) { g.clear(kBG); drawMenu(g); return; }
    drawWorld(g);
    if (scr == READY) drawReady(g);
    if (scr == RESULT) drawResult(g);
    if (scr == MENU) drawMenu(g);
  }

  void drawWorld(Gfx& g) const {
    g.clear(kGRASS);
    int ox = 0, oy = 0;
    if (shake > 0) { uint32_t h = now * 2654435761u; int a = (int)(shake * 4) + 1; ox = (int)((h >> 8) % (2 * a + 1)) - a; oy = (int)((h >> 18) % (2 * a + 1)) - a; }
    float cx = camX - 120 + (float)ox * -1, cy = camY - 68 + (float)oy * -1;
    auto sx = [&](float x) { return (int)lroundf(x - cx); };
    auto sy = [&](float y) { return (int)lroundf(y - cy); };
    // grass detail
    {
      const int C = 14;
      int gx0 = (int)floorf(cx / C), gx1 = (int)floorf((cx + W) / C), gy0 = (int)floorf(cy / C), gy1 = (int)floorf((cy + H) / C);
      for (int gy = gy0; gy <= gy1; gy++) for (int gx = gx0; gx <= gx1; gx++) {
        uint32_t h = hash2(gx, gy);
        int px = gx * C + (int)(h & 7) + 2, py = gy * C + (int)((h >> 4) & 7) + 2;
        int k = (h >> 9) & 15;
        if (k < 5) { g.fillRect(sx((float)px), sy((float)py), 3, 1, kGRASS2); g.fillRect(sx((float)px) + 1, sy((float)py) - 1, 1, 1, kGRASS2); }
        else if (k < 8) g.fillRect(sx((float)px), sy((float)py), 2, 2, kGRASS3);
        else if (k == 9) { g.fillRect(sx((float)px), sy((float)py), 1, 1, kYEL); }
      }
    }
    const Track& t = track;
    const float R = t.hw + 6;
    // asphalt: every other sample as a disc
    for (int i = 0; i < t.n; i += 2) {
      int x = sx(t.x[i]), y = sy(t.y[i]);
      if (x < -R || x > W + R || y < -R || y > H + R) continue;
      g.fillCircle(x, y, (int)t.hw + 1, kASPH);
    }
    // curbs
    for (int i = 0; i < t.n; i++) {
      int x = sx(t.x[i]), y = sy(t.y[i]);
      if (x < -R || x > W + R || y < -R || y > H + R) continue;
      float nx = t.nxr(i), ny = t.nyr(i);
      uint16_t col = (i & 1) ? kCURB1 : kCURB2;
      float d = t.hw + 1.5f;
      g.fillRect(sx(t.x[i] + nx * d) - 2, sy(t.y[i] + ny * d) - 2, 4, 4, col);
      g.fillRect(sx(t.x[i] - nx * d) - 2, sy(t.y[i] - ny * d) - 2, 4, 4, col);
    }
    // centre dashes and the start line
    for (int i = 0; i < t.n; i += 4) {
      int x = sx(t.x[i]), y = sy(t.y[i]);
      if (x < -4 || x > W + 4 || y < -4 || y > H + 4) continue;
      if ((i / 4) & 1) continue;
      g.fillRect(x, y, 2, 2, kLINE);
    }
    {
      int x0 = sx(t.x[0]), y0 = sy(t.y[0]);
      if (x0 > -40 && x0 < W + 40 && y0 > -40 && y0 < H + 40) {
        for (int k = -(int)t.hw + 1; k < (int)t.hw; k += 3) for (int r = 0; r < 2; r++) {
          float px = t.x[0] + t.nxr(0) * k + t.tx[0] * (r * 3 - 1), py = t.y[0] + t.nyr(0) * k + t.ty[0] * (r * 3 - 1);
          g.fillRect(sx(px), sy(py), 3, 3, (((k + 60) / 3 + r) & 1) ? kCURB2 : kMARK);
        }
      }
    }
    // tyre marks
    for (int n = 0; n < markN; n++) {
      int i = (markHead - 1 - n + NMARK) % NMARK;
      int x = marks[i].x - (int)lroundf(cx), y = marks[i].y - (int)lroundf(cy);
      if (x < -2 || x > W || y < -2 || y > H) continue;
      g.fillRect(x, y, 2, 2, n < NMARK / 2 ? kMARK : kMARKOLD);
    }
    // smoke
    for (const auto& s : smoke) if (s.alive) {
      float f = s.life / s.max;
      int r = 1 + (int)((1 - f) * 4);
      uint16_t c = f > 0.66f ? rgb(236, 236, 240) : f > 0.33f ? rgb(186, 188, 198) : rgb(138, 140, 152);
      g.fillCircle(sx(s.x), sy(s.y), r, c);
    }
    drawCar(g, car.x - cx, car.y - cy);
    // flying texts
    for (const auto& p : pops) if (p.alive) dt(g, sx(p.x) - tw(p.s, p.size) / 2, sy(p.y), p.size, p.life < 0.25f ? kDIM : p.col, NOBG, p.s);
    drawHud(g);
  }

  void drawCar(Gfx& g, float x, float y) const {
    float a = car.h;
    float fs = ctl.steer * 0.55f;
    quad(g, x + 1, y + 1, a, 0, 0, 6.5f, 3.4f, kSHADOW);
    uint16_t tire = rgb(14, 14, 18);
    quad(g, x, y, a, -3.6f, 2.9f, 1.7f, 0.9f, tire); quad(g, x, y, a, -3.6f, -2.9f, 1.7f, 0.9f, tire);
    {   // front wheels turn with the steering
      float fxp = cosf(a), fyp = sinf(a), rxp = -fyp, ryp = fxp;
      for (int s = -1; s <= 1; s += 2) {
        float wx = x + fxp * 3.8f + rxp * 2.9f * s, wy = y + fyp * 3.8f + ryp * 2.9f * s;
        quad(g, wx, wy, a + fs, 0, 0, 1.7f, 0.9f, tire);
      }
    }
    quad(g, x, y, a, 0, 0, 6.0f, 2.8f, kRED);                       // body
    quad(g, x, y, a, 0.5f, 0, 5.0f, 0.55f, rgb(246, 240, 232));     // racing stripe
    quad(g, x, y, a, -0.6f, 0, 1.8f, 2.0f, rgb(40, 56, 90));        // cabin
    quad(g, x, y, a, 0.9f, 0, 0.6f, 1.7f, rgb(120, 170, 220));      // windscreen
    quad(g, x, y, a, -5.6f, 0, 0.6f, 3.0f, rgb(60, 14, 14));        // spoiler
    if (ctl.brake || (ctl.hand && car.speed > 5)) { quad(g, x, y, a, -6.1f, 1.8f, 0.5f, 0.8f, kYEL); quad(g, x, y, a, -6.1f, -1.8f, 0.5f, 0.8f, kYEL); }
    quad(g, x, y, a, 5.9f, 1.9f, 0.5f, 0.8f, rgb(255, 250, 200)); quad(g, x, y, a, 5.9f, -1.9f, 0.5f, 0.8f, rgb(255, 250, 200));
  }

  void drawHud(Gfx& g) const {
    char b[24];
    g.fillRect(0, 0, W, 16, kBG);
    snprintf(b, sizeof b, "%u", (unsigned)sc.shown());
    dt(g, 4, 1, 2, kYEL, kBG, b);
    int secs = (int)ceilf(timeLeft);
    snprintf(b, sizeof b, "%d", secs);
    rt(g, W - 4, 1, 2, secs <= 10 ? kRED : kFG, kBG, b);
    // chain / multiplier
    if (sc.mult > 1 || sc.open()) { snprintf(b, sizeof b, "x%d", sc.mult); ct(g, 120, 1, 2, sc.open() ? kOR : kDIM, kBG, b); }
    // angle gauge under the plate while drifting
    g.fillRect(0, 16, W, 1, kDK);
    if (sc.chainT > 0) g.fillRect(0, 16, (int)(W * sc.chainT / CHAIN_S), 1, kOR);
    if (sc.open()) {
      float a = fabsf(car.slip); if (a > 75) a = 75;
      int w = (int)(a * 1.0f);
      int gx = 120 - 40;
      g.fillRect(gx, 18, 80, 3, kDK);
      if (sc.active) g.fillRect(gx, 18, w + 5 > 80 ? 80 : w + 5, 3, a > 45 ? kRED : a > 30 ? kOR : kYEL);
      snprintf(b, sizeof b, "+%u", (unsigned)(sc.pending * sc.mult));
      ct(g, 120, 23, 1, sc.active ? kFG : kDIM, NOBG, b);
    }
    if (scr == PLAY || scr == READY) hint(g, T("A/D руль W газ S тормоз Space ручник", "A/D steer W gas S brake Space handbrake"));
  }

  void drawReady(Gfx& g) const {
    int c = 3 - (int)(readyT / 0.6f);
    char b[8];
    if (c > 0) snprintf(b, sizeof b, "%d", c); else snprintf(b, sizeof b, "GO!");
    g.fillRect(80, 40, 80, 40, kBG); g.drawRect(80, 40, 80, 40, c > 0 ? kOR : kGRN);
    ct(g, 120, 50, 3, c > 0 ? kOR : kGRN, kBG, b);
  }

  void drawResult(Gfx& g) const {
    g.fillRect(20, 20, 200, 98, kBG); g.drawRect(20, 20, 200, 98, kOR); g.drawRect(21, 21, 198, 96, kOR);
    ct(g, 120, 26, 1, kOR, kBG, T("Время вышло", "Time up"));
    char b[40]; snprintf(b, sizeof b, "%u", (unsigned)sc.total);
    ct(g, 120, 40, 3, kYEL, kBG, b);
    if (newRecord) ct(g, 120, 68, 1, kGRN, kBG, T("НОВЫЙ РЕКОРД!", "NEW RECORD!"));
    else { snprintf(b, sizeof b, "%s %u", T("рекорд", "best"), (unsigned)sv.best[track.id]); ct(g, 120, 68, 1, kDIM, kBG, b); }
    snprintf(b, sizeof b, "%s %u", T("лучший дрифт", "best drift"), (unsigned)sc.bestDrift);
    ct(g, 120, 82, 1, kFG, kBG, b);
    snprintf(b, sizeof b, "%s x%d   %s %d", T("связка", "chain"), sc.bestMult, T("угол", "angle"), (int)sc.bestAngle);
    ct(g, 120, 94, 1, kFG, kBG, b);
    ct(g, 120, 106, 1, kDIM, kBG, T("Space ещё  Tab меню", "Space again  Tab menu"));
  }

  void drawMini(Gfx& g, int bx, int by, int bw, int bh) const {
    const Track& t = track;
    float w = t.bx1 - t.bx0, h = t.by1 - t.by0;
    float s = fminf((bw - 8) / w, (bh - 8) / h);
    float ox = bx + (bw - w * s) / 2 - t.bx0 * s, oy = by + (bh - h * s) / 2 - t.by0 * s;
    for (int i = 0; i < t.n; i++) {
      int j = (i + 1) % t.n;
      int x0 = (int)(ox + t.x[i] * s), y0 = (int)(oy + t.y[i] * s), x1 = (int)(ox + t.x[j] * s), y1 = (int)(oy + t.y[j] * s);
      g.line(x0, y0, x1, y1, kASPH2); g.line(x0 + 1, y0, x1 + 1, y1, kASPH2); g.line(x0, y0 + 1, x1, y1 + 1, kASPH2);
    }
    // a dot driving around
    int k = (int)(now / 22) % t.n;
    g.fillCircle((int)(ox + t.x[k] * s), (int)(oy + t.y[k] * s), 2, kRED);
    g.fillRect((int)(ox + t.x[0] * s) - 1, (int)(oy + t.y[0] * s) - 3, 2, 6, kCURB2);
  }

  void drawTitle(Gfx& g) const {
    g.clear(kBG);
    plate(g, T("Дрифт", "DRIFT"), T("трасса", "track"));
    g.fillRect(4, 20, 112, 98, kGRASS3); g.drawRect(4, 20, 112, 98, kDK);
    drawMini(g, 4, 20, 112, 98);
    dt(g, 124, 20, 2, kOR, kBG, "DRIFT");
    char b[40];
    snprintf(b, sizeof b, "%d/%d", sv.lastTrack + 1, NTRACKS); rt(g, W - 6, 22, 1, kDIM, kBG, b);
    dt(g, 124, 44, 1, kFG, kBG, trackName(sv.lastTrack));
    snprintf(b, sizeof b, "%s %d %s", T("длина", "length"), (int)(track.length / 10), T("м", "m"));
    dt(g, 124, 56, 1, kDIM, kBG, b);
    dt(g, 124, 76, 1, kDIM, kBG, T("рекорд", "best"));
    snprintf(b, sizeof b, "%u", (unsigned)sv.best[track.id]);
    dt(g, 124, 88, 2, kYEL, kBG, b);
    ct(g, 178, 108, 1, kOR, kBG, T("Space старт", "Space start"));
    hint(g, T("A/D трасса  Space старт  Tab меню", "A/D track  Space start  Tab menu"));
  }

  void drawMenu(Gfx& g) const {
    plate(g, T("Дрифт", "DRIFT"), T("меню", "menu"));
    g.fillRect(0, 14, W, 111, kBG);
    for (int i = 0; i < nItems; i++) {
      int y = 22 + i * 16;
      bool on = i == sel;
      if (on) g.fillRect(2, y - 2, W - 4, 14, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      const char* label = ""; const char* val = "";
      switch (items[i]) {
        case M_RESUME: label = menuFrom == TITLE ? T("Назад", "Back") : T("Продолжить", "Resume"); break;
        case M_RESTART: label = T("Заново", "Restart"); break;
        case M_LANG: label = T("Язык", "Language"); val = sv.set.lang == 0 ? "RU" : "EN"; break;
        case M_SOUND: label = T("Звук", "Sound"); val = sv.set.sound ? T("вкл", "on") : T("выкл", "off"); break;
        case M_TRACKS: label = T("К выбору трассы", "Track select"); break;
        default: label = resetArmed ? T("Сброс: Enter ещё раз", "Reset: Enter again") : T("Сбросить рекорды", "Reset records");
      }
      dt(g, 8, y + 1, 1, fg, bg, label);
      if (val[0]) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, val);
    }
    hint(g, T("W/S выбор  Enter ок  Tab назад", "W/S move  Enter ok  Tab back"));
  }
};

}  // namespace dr
