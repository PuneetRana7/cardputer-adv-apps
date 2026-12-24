# guitar

Guitar toolbox for the M5Stack Cardputer ADV: one app, four tools, English UI. Settings and records are saved to NVS (namespace `guitar`).
Menu: **; .** choose, **Enter** (or **1**-**4**) open, **`** (Esc) back. Leave the app: hold G0 for 1.5 s (launcher). Volume: Fn + `-` / `=` (shared).

* **Metronome.** 30-300 BPM, 1-9 beats per bar, the first beat is the accent (higher and louder, red circle). Space / Enter / BtnA start and stop,
  **, /** change the BPM by 1 (hold: repeats after 0.45 s), **; .** by 5, **[ ]** beats per bar, **t** tap tempo (average of the last 5 taps,
  a pause over 2 s starts over). The clicks are rendered on the audio sample clock (32 kHz), so the tempo does not depend on the display or `loop()`; the beat circles follow the sound.
  Leaving the screen stops the click.
* **Chord changes.** Pick two chords (**, /** tonic, **; .** major / minor / 7th, Enter), then Enter starts 60 s. Every key press (any key, BtnA) is one change:
  the screen shows the chord to play and the next one, a counter and a time bar (red in the last 10 s). Presses closer than 120 ms count once (key bounce).
  At the end: the count and the best result of that pair of chords (order does not matter, 16 pairs are kept, the oldest drops out). Esc stops without a result.
* **Chord book.** 36 chords: major, minor, 7th for all 12 tonics. 14 open shapes (C A G E D, Am Em Dm, C7 A7 G7 E7 D7 B7), the rest are E-shape or A-shape barres at the
  lowest position. The screen shows the fretboard diagram (muted `x`, open `o`, barre bar, fret number of the base) and the fingering as text (`x32010`).
* **Scale map.** Tonic **, /**, scale **; .**: major, minor, major / minor pentatonic, blues. Open strings and 12 frets for all 6 strings, the tonic is orange, the rest blue,
  **Space** shows note names instead of dots. The notes of the scale are listed top right.

## Code

* `src/theory.h` notes, scales on the fretboard, chord shapes, BPM / sample maths, tap tempo, trainer state, records: pure functions, no Arduino.
* `src/metro.h` the metronome click generator (sample accurate).
* `src/app.h` keys, screens, saved settings over `gx::Gfx` (the same drawing code runs on the device and in the host tests / screenshot tool). `src/main.cpp` is the thin device layer (input, audio task, NVS).

## Build and test

```sh
pio run                 # firmware
pio test -e native      # all 36 chords checked note by note, scales, beat spacing to the sample, tap tempo, trainer, records, keys, every screen inside 240x135
tools/screens/render.sh out.png 12   # PNG of sample screens (needs Google Chrome)
```
