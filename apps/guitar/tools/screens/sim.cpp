// Host tool: renders sample screens by running the real app code against a command recorder.
#include <vector>
#include "rec.h"
#include "app.h"
using namespace gt;

static Input key(char c) { Input i; i.ch = c; i.any = true; return i; }
static Input ok() { Input i; i.ok = true; i.any = true; return i; }

int main() {
  { Metro m; App a(m); a.menuSel = 1; Rec g; a.draw(g); emit("menu", g); }
  { Metro m; App a(m); a.scr = App::METRO; m.setBpm(92); m.setPerBar(4); m.start(); int16_t b[CHUNK];
    for (int i = 0; i < 520; i++) m.render(b, 1);          // inside the first beat
    a.update(Input(), 100); a.now = 100; Rec g; a.draw(g); emit("metronome-on", g); }
  { Metro m; App a(m); a.scr = App::METRO; m.setBpm(132); m.setPerBar(7); Rec g; a.draw(g); emit("metronome-off-7", g); }
  { Metro m; App a(m); a.scr = App::CHORDS; a.cRoot = 0; a.cQual = MAJ; Rec g; a.draw(g); emit("chord-C", g); }
  { Metro m; App a(m); a.scr = App::CHORDS; a.cRoot = 8; a.cQual = MIN; Rec g; a.draw(g); emit("chord-Abm-barre", g); }
  { Metro m; App a(m); a.scr = App::CHORDS; a.cRoot = 11; a.cQual = DOM7; Rec g; a.draw(g); emit("chord-B7", g); }
  { Metro m; App a(m); a.scr = App::TRAIN; a.tph = App::T_READY; a.chA = chordId(0, MAJ); a.chB = chordId(7, MAJ); a.rec.n = 0; a.rec.submit(a.chA, a.chB, 34); Rec g; a.draw(g); emit("trainer-ready", g); }
  { Metro m; App a(m); a.scr = App::TRAIN; a.tph = App::T_A; a.chA = chordId(9, MIN); Rec g; a.draw(g); emit("trainer-pick-A", g); }
  { Metro m; App a(m); a.scr = App::TRAIN; a.chA = chordId(0, MAJ); a.chB = chordId(7, MAJ); a.tr.start(1000); for (int i = 0; i < 17; i++) a.tr.press(1000 + 800 * (i + 1)); a.now = 1000 + 14500; Rec g; a.draw(g); emit("trainer-run", g); }
  { Metro m; App a(m); a.scr = App::TRAIN; a.chA = chordId(0, MAJ); a.chB = chordId(7, MAJ); a.tr.start(0); a.tr.changes = 41; a.tr.st = Trainer::DONE; a.tr.newRecord = true; Rec g; a.draw(g); emit("trainer-done-record", g); }
  { Metro m; App a(m); a.scr = App::SCALES; a.sRoot = 9; a.sKind = PENT_MIN; Rec g; a.draw(g); emit("scale-Am-pent", g); }
  { Metro m; App a(m); a.scr = App::SCALES; a.sRoot = 0; a.sKind = MAJOR; a.names = true; Rec g; a.draw(g); emit("scale-C-major-names", g); }
  printf("[%s]\n", scenes.c_str());
}
