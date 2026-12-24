// Host tool: renders sample screens by running the real engine and app code against a command recorder.
#include <vector>
#include "rec.h"
#include "app.h"
using namespace dm;

static void runTo(Engine& e, int step, int bars = 1) {   // plays until the cursor is on `step`
  std::vector<int16_t> o(64); int b = 0, seen = -2;
  for (int i = 0; i < 400000; i++) {
    e.render(o.data(), 64);
    if (e.lastStep != seen) { seen = e.lastStep; if (seen == 0) b++; if (b >= bars && seen == step) return; }
  }
}

int main() {
  { Engine e; App a(e); e.queue(0, 0); e.start(); runTo(e, 6); Rec g; a.draw(g); emit("house-play-ru", g); }
  { Engine e; App a(e); a.lang = 1; e.queue(3, 1); e.start(); runTo(e, 10); e.nextStyle(1); Rec g; a.draw(g); emit("trap-queued-en", g); }
  { Engine e; App a(e); a.lang = 1; e.queue(15, 0); e.start(); runTo(e, 3); e.toggleMute(KICK); e.toggleSolo(OHAT); Rec g; a.draw(g); emit("jazz-solo-en", g); }
  { Engine e; App a(e); e.queue(13, 1); e.start(); e.fill(); runTo(e, 14, 2); Rec g; a.draw(g); emit("rock-fill-ru", g); }
  { Engine e; App a(e); e.queue(2, 0); e.start(); runTo(e, 4); a.update(Input(), 100); Input t; t.tab = true; a.update(t, 200); a.curT = 3; a.curS = 4; a.lang = 1; Rec g; a.draw(g); emit("edit-en", g); }
  { Engine e; App a(e); e.queue(4, 0); e.start(); runTo(e, 1); e.mute = 0x40; a.scr = App::MIX; a.mixSel = 1; Rec g; a.draw(g); emit("mixer-ru", g); }
  { Engine e; App a(e); e.queue(7, 0); a.scr = App::LIST; a.listSel = 9; a.lang = 1; Rec g; a.draw(g); emit("list-en", g); }
  { Engine e; App a(e); e.queue(9, 0); a.scr = App::LIST; a.listSel = 17; Rec g; a.draw(g); emit("list-ru", g); }
  { Engine e; App a(e); a.scr = App::MENU; a.menuSel = 2; Rec g; a.draw(g); emit("menu-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
