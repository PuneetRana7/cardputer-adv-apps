// Metronome click generator on the audio sample clock: every beat starts at its exact sample, the display and loop() do not matter.
// The first beat of the bar is the accent (higher, louder). No Arduino here, so it is host-tested.
#pragma once
#include <stdint.h>
#include <math.h>
#include "theory.h"

namespace gt {

constexpr int FS = 32000, CHUNK = 256;     // sample rate, samples per rendered chunk (8 ms)

struct Metro {
  volatile bool running = false;
  volatile int beat = 0;                   // index of the beat that sounded last (0 = accent)
  volatile uint32_t beats = 0;             // beats since start: the screen compares it to see a new one
  int bpm = 100, perBar = 4;
  // state of the audio thread
  uint32_t toNext = 0;                     // samples until the next beat
  int clickPos = -1, clickLen = 0; float clickHz = 0, clickAmp = 0;
  int nextBeat = 0;
  double phase = 0;

  void start() { toNext = 0; nextBeat = 0; clickPos = -1; beats = 0; beat = 0; running = true; }
  void stop() { running = false; }
  void setBpm(int b) { bpm = clampBpm(b); }
  void setPerBar(int b) { perBar = clampBeats(b); if (nextBeat >= perBar) nextBeat = 0; }

  // fills n samples (mono, 16 bit); silence when stopped
  void render(int16_t* out, int n) {
    for (int i = 0; i < n; i++) {
      float v = 0;
      if (running) {
        if (toNext == 0) {
          bool acc = nextBeat == 0;
          clickHz = acc ? 1600.f : 1000.f; clickAmp = acc ? 0.9f : 0.6f; clickLen = FS * 22 / 1000; clickPos = 0; phase = 0;
          beat = nextBeat; beats = beats + 1;
          nextBeat = (nextBeat + 1) % perBar;
          toNext = beatSamples(bpm, FS);
        }
        toNext--;
        if (clickPos >= 0) {
          float env = 1.f - (float)clickPos / clickLen;
          v = sinf((float)phase) * clickAmp * env * env;
          phase += 6.2831853 * clickHz / FS;
          if (++clickPos >= clickLen) clickPos = -1;
        }
      } else if (clickPos >= 0) clickPos = -1;
      out[i] = (int16_t)(v * 26000.f);
    }
  }
};

}  // namespace gt
