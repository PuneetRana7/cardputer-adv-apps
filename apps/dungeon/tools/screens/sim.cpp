// Host tool: renders sample screens by running the real engine and app code against a command recorder.
#include <vector>
#include "rec.h"
#include "app.h"
using namespace dg;

static void play(Engine& e, int ms) { int16_t o[CHUNK]; for (int i = 0; i < FS * ms / 1000; i += CHUNK) e.render(o, CHUNK); }

int main() {
  { Engine* e = new Engine(); App a(*e); a.lang = 0; e->setPreset(0); e->setDrone(DR_FIFTH); e->press(7); e->press(11); play(*e, 2500); Rec g; a.draw(g, 400); emit("crypt-drone-ru", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->setPreset(3); e->setScale(2); e->setRoot(9); e->setChord(CH_TRIAD); e->setArp(AR_UPDOWN); e->setRate(3); e->setHold(true);
    e->setDrone(DR_DARK); e->press(8); play(*e, 3000); e->release(8); play(*e, 600); Rec g; a.draw(g, 3700); emit("monks-arp-en", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 0; e->setPreset(1); e->setScale(4); e->setRoot(4); e->setBpm(58); e->setDrone(DR_ROOT); e->press(0); e->press(5); e->press(19); play(*e, 900); Rec g; a.draw(g, 3300); emit("bell-hungarian-ru", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; e->setPreset(7); e->setScale(1); e->setChord(CH_POWER); e->setOct(-1); e->setDrone(DR_ROOT); e->press(9); e->press(14); play(*e, 1500); Rec g; a.draw(g, 1500); emit("grim-power-en", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 0; a.scr = MENU; a.menuSel = 2; Rec g; a.draw(g, 0); emit("menu-ru", g); delete e; }
  { Engine* e = new Engine(); App a(*e); a.lang = 1; a.scr = MENU; a.menuSel = 5; Rec g; a.draw(g, 0); emit("menu-en", g); delete e; }
  printf("[%s]\n", scenes.c_str());
}
