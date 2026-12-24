// Host tool: renders sample screens by running the real game and drawing code against a command recorder.
#include <vector>
#include "rec.h"
#include "render.h"
using namespace carve;

// plays the run with a bot up to song time `us`; every `sloppy`-th mark it aims at the wrong lane (0 = never)
static Game ride(int64_t us, int sloppy) {
  Game g; int64_t t = 0; const float f = 1.0f / 50;
  while (t < us) {
    t += 20000;
    int steer = 0;
    if (g.next < NMARKS) {
      float want = markU(g.next) + ((sloppy && g.next % sloppy == sloppy - 1) ? (g.next % 2 ? 0.6f : -0.6f) : 0);
      if (want > RANGE) want = RANGE; if (want < -RANGE) want = -RANGE;
      if (g.target < want - 0.03f) steer = 1; else if (g.target > want + 0.03f) steer = -1;
    }
    g.update(t, f, steer);
  }
  return g;
}

int main() {
  { Game g = ride(0, 0); Rec r; drawTitle(r, 1, 86, 12840, 0, 0); emit("title-en", r); }
  { Game g = ride(0, 0); Rec r; drawTitle(r, 0, 86, 12840, 0, 0); emit("title-ru", r); }
  { Game g = ride(42LL * 1000000 + 120000, 6); Rec r; drawPlay(r, g, 1); emit("ride-en", r); }
  { Game g = ride(62LL * 1000000 + 800000, 5); Rec r; drawPlay(r, g, 0); emit("ride-ru", r); }
  { Game g = ride(TRACK_US + 1000000, 7); Rec r; drawDone(r, g, 1, 80, 9000, true); emit("finish-en", r); }
  { Game g = ride(TRACK_US + 1000000, 6); Rec r; drawDone(r, g, 0, 90, 11000, false); emit("finish-ru", r); }
  printf("[%s]\n", scenes.c_str());
}
