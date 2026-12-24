// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace cr;

static uint32_t gs = 77;
static uint32_t src() { gs ^= gs << 13; gs ^= gs >> 17; gs ^= gs << 5; return gs; }
static uint32_t T = 100000;
static void step(App& a, Input in = Input()) { a.update(in, T += 33); }

// drives with the autopilot for `sec` seconds
static void drive(App& a, float sec, float want, float fromZ = -1) {
  if (fromZ >= 0) a.game.z = fromZ;
  for (int i = 0; i < (int)(sec * 30); i++) {
    Ctl c = autopilot(a.game, want);
    Input in; in.gas = c.gas; in.brake = c.brake; in.left = c.steer < -0.3f; in.right = c.steer > 0.3f;
    step(a, in);
  }
}
static App run(float z) {
  App a; a.begin(src, nullptr); Input ok; ok.ok = true; step(a); step(a, ok);
  for (int i = 0; i < 100; i++) step(a);   // countdown
  a.game.z = z; a.game.distU = 0;
  return a;
}

int main() {
  { Rec g; App a; a.begin(src, nullptr); for (int i = 0; i < 60; i++) step(a); a.draw(g); emit("title", g); }
  { Rec g; App a = run(2000); drive(a, 5, 1.f); a.draw(g); emit("straight", g); }
  { Rec g; App a = run(4000); drive(a, 6, 1.f, 3300); a.draw(g); emit("curve", g); }
  { Rec g; App a = run(0); drive(a, 6, 1.f, 5000 * 0 + 14000 * 1.0f * 0 + 190 * 200); a.draw(g); emit("hill", g); }
  { Rec g; App a = run(0); a.set.lang = 0; drive(a, 9, 1.f, 60000); a.game.time = 4; step(a); a.draw(g); emit("lowtime-ru", g); }
  { Rec g; App a = run(0); drive(a, 3, 1.f); a.game.time = 0.02f; for (int i = 0; i < 90; i++) step(a); a.draw(g); emit("over", g); }
  { Rec g; App a = run(0); a.scr = App::MENU; a.paused = true; a.draw(g); emit("menu", g); }
  printf("[%s]\n", scenes.c_str());
}
