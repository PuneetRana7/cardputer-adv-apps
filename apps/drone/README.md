# drone

Drones & Noise ("Дроны и шумы") for the M5Stack Cardputer ADV: a noise and drone generator for sleep, focus or background. Plays through the built-in speaker.
Not yet tried on a real board: see "Not verified on hardware" below.

## What it does

* **Noise:** white, pink (-3 dB/octave, Paul Kellet's filter) and brown (-6 dB/octave, leaky integrator), each 0..10. The three colours are normalised to the same loudness.
* **Drone:** up to 4 layers. Each layer is two oscillators spread by a detune of 0..40 cents (slow beating), with its own note (0..12 semitones over the root), octave (-2..+1) and level. Every layer drifts by up to 4 cents with its own very slow LFO, so the drone never sits still. Wave: sine, triangle or saw (band-limited). Root C..B, drone bus level 0..10. A pitch change glides (200 ms).
* **Filter:** resonant low-pass (state variable, stable at any setting) over the whole mix, cutoff 60 Hz..12 kHz, resonance up to Q 10.
* **Motion:** a slow LFO moves the cutoff by up to +-2 octaves (period 100 s..3 s); a swell LFO makes the volume rise and fall like waves (dips down to 20 %).
* **Presets** `1`..`6`: OCEAN (brown + pink in waves), RAIN (pink + white, bright), SPACE (4-layer triangle drone with a moving resonant filter), DRONE A (D, fifths, saw), DRONE B (E minor seventh, saw, darker), FAN (mostly white noise). A preset also starts the sound. Every value can be edited afterwards.
* **Sleep timer** `T`: off / 15 / 30 / 60 min. Setting a time starts the sound. The timer counts while the sound plays; the last 3 minutes fade out (squared curve), then the sound stops and the screen says "good night". While the timer runs and no key was pressed for 20 s the backlight dims.
* **Play / stop** fades in and out over 250 ms, no clicks. Settings (not the timer) are kept in NVS (namespace `drone`) 1.5 s after the last change.

## Screen

Three pages (`Tab`): **MIX** (white, pink, brown, drone, volume, timer, a scope of the output), **DRONE** (root and the 4 layers: note, octave, detune, level), **MOTION** (cutoff, resonance, LFO rate and depth, swell rate and depth, wave, language). The header shows the preset, the timer countdown, play / stop and a level meter; two hint lines at the bottom.

## Controls

| Key | Action |
| --- | --- |
| Space, BtnA | play / stop |
| `1`..`6` | preset (and play) |
| `T` | sleep timer off / 15 / 30 / 60 min |
| Tab | next page |
| `;` / `.` | row up / down |
| `,` / `/` | value down / up |
| Enter | MIX: play / stop (on the timer row: next time); DRONE: next column; MOTION: value up |
| `-` / `=` | volume |
| Del | stop |
| `L`, `` ` `` on MIX | language RU / EN (`` ` `` on other pages goes back to MIX) |
| Fn + `-` / `=` | shared system volume |
| BtnA held 1.5 s | back to the launcher |

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # 27 host tests
tools/screens/render.sh out.png 6   # PNG of sample screens (needs Google Chrome)
```

Logic is in plain headers with no Arduino dependency: `src/engine.h` (noise, oscillators, filter, LFOs, timer, presets), `src/app.h` (keys, pages, saved settings, drawing), `src/text.h` (Russian glyphs), `src/gfx.h` (drawing interface). `src/main.cpp` is only input, the audio task, NVS and the display.

The tests check: noise slopes measured on the output (white flat, pink about -12 dB and brown about -22 dB from 2 kHz down to 125 Hz) and equal loudness of the colours, drone pitch within 6 cents by zero crossings, detune beating, more layers = more sound, sine / triangle / saw harmonics, pitch glide without jumps, cutoff (over 40 dB less at 4 kHz with a 300 Hz cutoff), resonance peak (+20 dB), filter stability over every cutoff and resonance, LFO moving the cutoff over 4 octaves, swell depth and period, play / stop fades without a cut, volume, every preset loud enough and bounded, smooth preset change, the timer (cycle, counts only while playing, 3-minute monotonic fade, stops, a full 15-minute run ends at 900.000 s), keys and editing on all pages, the "good night" screen and backlight dimming, settings round trip and rejection of damaged blobs, all 1632 screen states inside 240x135 with every Russian glyph present, determinism independent of the chunk size, render speed.

## Not verified on hardware

Built and unit-tested on the host only. Not checked on the board: loudness and distortion of the small speaker (it reproduces little below ~300 Hz, so the low drone layers are mostly heard through their harmonics: the saw presets carry better than sine), backlight dimming, NVS round trip.
