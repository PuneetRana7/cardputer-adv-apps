// Host tool: renders sample screens by running the real app and draw code against a command recorder.
#include "rec.h"
#include "app.h"
using namespace rh;

static uint32_t T = 100000;
static Input at(double t, uint8_t lanes = 0) { Input i; i.audioT = t; i.lanes = lanes; return i; }

// plays a track perfectly up to audio time `until`
static App play(int song, double until, int lang, int missEvery = 0) {
  App a; a.set.lang = lang; a.update(Input(), T += 33);
  a.startSong(song); a.update(at(0), T += 33);
  int k = 0;
  for (double t = 0; t < until; t += 0.008) {
    uint8_t mask = 0;
    for (int i = 0; i < a.game.n; i++) {
      const Note& n = a.game.notes[i];
      if (n.state == -1 && n.t >= t - 0.001 && n.t < t + 0.008 && !(missEvery && ++k % missEvery == 0)) mask |= 1 << n.lane;
    }
    a.update(at(t, mask), T += 8);
  }
  return a;
}

int main() {
  { Rec g; App a; a.set.lang = 1; a.update(Input(), T); a.draw(g); emit("title", g); }
  { Rec g; App a = play(0, 14.0, 1); a.draw(g); emit("easy-play", g); }
  { Rec g; App a = play(1, 21.0, 0, 9); a.draw(g); emit("normal-play-ru", g); }
  { Rec g; App a = play(2, 30.0, 1, 17); a.draw(g); emit("hard-play", g); }
  { Rec g; App a = play(2, 3.0, 1); a.draw(g); emit("count-in", g); }
  { Rec g; App a = play(0, 80.0, 1); a.draw(g); emit("result", g); }
  { Rec g; App a; a.scr = App::OPTIONS; a.draw(g); emit("options", g); }
  printf("[%s]\n", scenes.c_str());
}
