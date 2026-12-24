// Host tool: renders sample screens by running the real engine and app code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace dn;

static void play(Engine& e, int ms) { int16_t o[CHUNK]; for (int i = 0; i < FS * ms / 1000; i += CHUNK) e.render(o, CHUNK); }

int main() {
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->setPreset(0); e->setPlaying(true); play(*e, 1500); Rec g; a.draw(g); emit("ocean-mix-en", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 0; e->setPreset(3); e->setPlaying(true); a.page = DRONE; a.row = 2; a.colSel = 2; play(*e, 1500); Rec g; a.draw(g); emit("drone-a-layers-ru", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->setPreset(2); e->setTimer(2); a.page = MOTION; a.row = 3; play(*e, 2000); e->timerLeft -= 7u * 60 * FS; Rec g; a.draw(g); emit("space-motion-timer-en", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 0; e->setPreset(4); e->setTimer(1); a.row = 5; play(*e, 1200); Rec g; a.draw(g); emit("drone-b-mix-timer-ru", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->setPreset(4); e->setPlaying(true); a.page = DRONE; a.row = 1; a.colSel = 0; play(*e, 1200); Rec g; a.draw(g); emit("drone-b-layers-en", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->slept = true; Rec g; a.draw(g); emit("good-night-en", g); delete e; }
  printf("[%s]\n", scenes.c_str());
}
