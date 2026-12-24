# dungeon

Dungeon synth for the M5Stack Cardputer ADV: **every letter key plays a note of a dark scale**, over a slow drone, with an arpeggiator, echo and a long reverb. RU/EN interface. Not yet tried on a real board: see "Not verified on hardware".

Inspired by [GHOULBOX](https://github.com/jasonpersinger/ghoulbox-fm1-dungeon-synth) (dungeon-synth firmware for the FM-1). See "Licence" for how.

## What it does

* **Sound:** two-operator FM voices (a carrier and a modulator with its own envelope of the modulation index and feedback), **8 voices**, no samples. **8 dark presets** (`1`..`8`): crypt pad, tower bell, pipe organ, monks, lute, dark horn, bone flute, grim. The index envelope makes bells and plucks decay and horns and choirs swell; some have vibrato and breath noise.
* **Keys:** the three letter rows are three octaves of the chosen scale (`z x c v b n m` lowest, `q w e r t y u i o p` highest). A tonic key is drawn with a red frame. Every key is in the scale: nothing sounds wrong. **8 scales** (`;` `.`): natural minor, Phrygian, Phrygian dominant, harmonic minor, Hungarian minor, double harmonic, Dorian, Locrian. **Tonic** (`,` `/`): any of 12 notes, default D. Octave `[` `]`.
* **Chords** `0`: off, power (root, fifth, octave), triad, seventh, stacked in the scale.
* **Drone** Space: off, root, root+fifth, "abyss" (adds a flat second over the octave). Slow fade in and out, glides when the tonic changes, a few cents of beating between the voices.
* **Arpeggiator** `9`: off, up, down, up-down, random, on the sample clock (no drift). `'` rate 1/4, 1/8, 1/8 triplet, 1/16. **Enter = hold**: notes keep playing after you let go, a new gesture replaces them. 1 to 3 octaves in the settings.
* **Tempo** `-` `=`, 40..200 BPM (hold repeats). The tempo sets the arpeggio and the echo time.
* **Settings** Tab: reverb, echo, "dark" (tone, a master low-pass), drone level, arp octaves, language. `` ` `` switches RU/EN on the play screen.
* **Volume:** shared with all firmwares, **Fn + `-` / Fn + `=`** (`lib/shared_volume`). BtnA or Del = silence everything. Holding BtnA 1.5 s returns to the launcher (`lib/launcher_return`).
* **Screen:** preset, tempo, tonic and scale, drone/chord/arp/octave state, the three key rows with the sounding keys lit, a level meter, a flickering torch, and two hint lines that alternate every 3 s.

## Controls

| Key | Action |
| --- | --- |
| letters | notes of the scale |
| `1`..`8` | preset |
| `0` | chord: off / power / triad / seventh |
| `9` | arpeggiator: off / up / down / up-down / random |
| `'` | arp rate |
| Enter | arp hold on / off |
| Space | drone: off / root / root+5 / abyss |
| `;` `.` | scale previous / next |
| `,` `/` | tonic down / up (semitone) |
| `[` `]` | octave -1..+1 |
| `-` `=` | tempo 40..200 |
| Tab | settings (then `;` `.` choose, `,` `/` change) |
| `` ` `` | language RU / EN |
| Del, BtnA | all notes off |
| Fn + `-` / `=` | volume |

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio test -e native         # 35 host tests
```

Logic is in plain headers with no Arduino dependency: `src/dsp.h` (FM voice, drone, echo, reverb), `src/engine.h` (keys to scale degrees, chords, arpeggiator, drone, master), `src/app.h` (input, saved settings, texts, the two screens), `src/gfx.h` and `src/text.h` (drawing interface and Cyrillic glyphs, the same as in `apps/drums`). `src/main.cpp` is only keyboard reading, the audio task, NVS and the display. Audio is 32 kHz mono in 128-sample chunks from its own task on core 0.

The tests check: the pitch of the rendered audio (peak within 10 cents, A4 by zero crossings), the key map and every key of every scale and root staying in the scale, chord notes, no click on press, release and voice stealing, envelopes ending in exact silence, 8-voice polyphony and which voice is stolen, arpeggio step length to the sample for 7 tempo/rate pairs (no drift over 19 steps), up/down/up-down/random orders, hold, the drone modes, fades and glide, the echo delay, the reverb tail dying away and staying stable for 40 s at maximum, no overflow with everything on, determinism, every preset on every scale, key handling and tempo repeat, the settings screen, saved-settings round trip and rejection of damaged data, and that every screen in both languages stays inside 240x135 and lights exactly the held keys.

Screens (host tool, the real drawing code against a command recorder; needs Google Chrome):

```sh
cd tools/screens
./render.sh out.png 6      # all scenes of sim.cpp
```

## Settings

NVS namespace `dungeon`, key `cfg` (a versioned struct, damaged data is ignored): preset, scale, tonic, octave, tempo, chord, arp mode/rate/octaves/hold, drone and its level, reverb, echo, dark, language. Written 1.5 s after the last change.

## Licence

The firmware is MIT like the rest of the repository. The sound engine is **written from scratch** and no GHOULBOX code was copied. GHOULBOX is GPL-3.0-only (`LICENSE` in its repository; the code of its FM-1 firmware is a fork of Felucca, with ported DaisySP, Rings and msfa parts), and it targets a different chip. A port would have been allowed, but then this firmware would have to be GPL-3.0 as a whole. What was taken from it is only the idea: dungeon-synth presets, a drone, arpeggios, dark scales (Phrygian dominant, Hungarian minor, double harmonic), cave reverb and a tape-dark tone.

## Not verified on hardware

Built and unit-tested on the host only. Not checked on the board: the sound itself (taste of the presets, loudness and distortion of the small speaker, how the 70 Hz drone sounds through it), CPU load of 8 voices plus drone plus effects on the ESP32-S3 (on the host it renders about 90x real time; the board has not run it), which key combinations the keyboard matrix reports at once (hold a chord with the arpeggiator off to see), NVS round trip, the launcher return.
