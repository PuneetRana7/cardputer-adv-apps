// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace dr;

static uint32_t gs = 77;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 100000;
static void step(App& a, Input in = Input()) { a.update(in, T += 17); }
static void run(App& a, int frames, Input in) { for (int i = 0; i < frames; i++) step(a, in); }
static Input drv(float st, bool gas, bool hand = false) { Input i; i.steer = st; i.gas = gas; i.hand = hand; return i; }
static Input OK() { Input i; i.ok = true; return i; }

// a driver that takes the corners in a slide: slip target 40 degrees, counter-steering to hold it
static bool drifting = false;
static void autopilot(App& a, int frames, bool slide) {
  for (int f = 0; f < frames; f++) {
    const Track& t = a.track; const Car& c = a.car;
    int look = (c.idx + (int)(3 + c.speed / 12)) % t.n;
    float want = atan2f(t.y[look] - c.y, t.x[look] - c.x), d = want - c.h;
    while (d > PI_F) d -= 2 * PI_F; while (d < -PI_F) d += 2 * PI_F;
    Input in; in.gas = true;
    if (slide && !drifting && fabsf(d) > 0.3f && c.speed > 110) drifting = true;
    if (drifting && fabsf(d) < 0.08f && fabsf(c.slip) < 12) drifting = false;
    if (drifting) {
      float hd = want - (d > 0 ? 1 : -1) * 40.0f / DEG, e = hd - c.h;
      while (e > PI_F) e -= 2 * PI_F; while (e < -PI_F) e += 2 * PI_F;
      in.steer = fmaxf(-1, fminf(1, e * 3));
    } else in.steer = fmaxf(-1, fminf(1, d * 3));
    step(a, in);
  }
}

int main() {
  { Rec g; App a; a.begin(src, nullptr); step(a); a.draw(g); emit("title", g); }
  { Rec g; App a; a.begin(src, nullptr); a.sv.set.lang = 0; a.chooseTrack(1); a.sv.best[1] = 18450; step(a); a.draw(g); emit("title-ru", g); }
  { Rec g; App a; a.begin(src, nullptr); step(a); step(a, OK()); run(a, 30, Input()); a.draw(g); emit("ready", g); }
  for (int tr = 0; tr < 3; tr++) {
    Rec g; App a; a.begin(src, nullptr); a.chooseTrack(tr); step(a); step(a, OK()); run(a, 120, Input());
    drifting = false;
    for (int k = 0; k < 4000 && a.scr == App::PLAY; k++) { autopilot(a, 1, true); if (a.sc.active && a.sc.pending > 120 + 100 * tr && fabsf(a.car.slip) > 34) break; }
    a.draw(g); char n[24]; snprintf(n, sizeof n, "drift-t%d", tr); emit(n, g);
  }
  { Rec g; App a; a.begin(src, nullptr); step(a); step(a, OK()); run(a, 120, Input()); autopilot(a, 200, true); a.sc.total = 8420; a.timeLeft = 0.02f; autopilot(a, 20, true); a.sv.best[0] = 100; a.draw(g); emit("result", g); }
  { Rec g; App a; a.begin(src, nullptr); a.sv.set.lang = 0; step(a); step(a, OK()); run(a, 120, Input()); run(a, 30, drv(0, true)); Input m; m.menu = true; step(a, m); a.draw(g); emit("menu-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
