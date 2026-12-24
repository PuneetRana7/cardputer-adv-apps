# drums

Drum machine for the M5Stack Cardputer ADV: 16 steps x 8 tracks, **21 styles with 70 preset variations**, fills, swing, mixer, mute/solo and 8 beats of your own.

* **Tracks:** kick, snare, clap, closed hat, open hat (ride in jazz), tom, rim (conga in latin/afro) and cowbell (shaker in some patterns). Everything is synthesized, no samples; six kits (punch, deep, acoustic, boom bap, lo-fi, jazz) change the sound of the same voices. A closed hat chokes the open one.
* **Styles:** House, Techno, Hip-hop (boom bap), Trap, Drum&Bass, Breakbeat, Dubstep, Reggae (one drop, rockers, steppers), Reggaeton (dembow), Latin/Bossa, Samba, Funk, Disco, Rock, Metal, Jazz swing, Lo-fi, Afrobeat, Garage 2-step, Electro, Pop - each with 3-4 variations, plus "My beat" (8 slots). Each step has four levels: off, ghost, normal, accent.
* **Switching on the fly:** `,` `/` change style, `;` `.` change variation. The switch is queued and happens exactly at the start of the next bar, the beat never stops (the queued name shows in yellow). With "Tempo follows style" on (menu) the style also brings its tempo and swing.
* **Fill:** `f` plays a fill in the last steps of the bar (snare roll, tom cascade, snare + toms, build-up; each press the next kind) and ends with a crash + kick on the next bar.
* **Tempo 60-200 BPM:** `[` `]` (hold: repeats, after 1.5 s in steps of 5), `t` tap tempo. **Swing** 0-50 %: `q` `w` (33 % = triplet feel). Jazz uses an eighth-note grid, so 16 steps are two bars.
* **Mixer:** `m`. Track volumes 0-10, mute (`1`-`8`, or Enter in the mixer), solo (Shift + `1`-`8`), `Del` clears all mute/solo.
* **Own beat:** `e` or Tab opens the editor on a copy of what is playing (or on the slot you were in). Arrows move the cursor, Enter cycles a step off / normal / accent / ghost, `p` plays the track sound, `c` clears the track, `v` `v` clears everything, `1`-`8` switches slot (an empty slot starts as a copy), `k` kit, `h` shaker/cowbell, `g` conga/rim, `j` eighth-note grid, `e` leaves. The beat plays while you edit. The 8 slots and the settings are saved to NVS (namespace `drums`) 1.5 s after the last change.
* **Screen:** 16x8 grid with a running cursor (marker above the column, lit column), track labels with volume, style name, variation, swing and BPM. The style list (Enter) shows all styles with tempo and number of variations. RU/EN menu (`` ` ``): language, swing, tempo follows style, delete my beats.
* **Timing:** the sequencer runs on the audio sample clock. The audio task renders 8 ms chunks and every step fires at the exact sample inside the chunk (the chunk is split there); `loop()`, the display and `delay()` do not affect the beat. Swing delays the odd steps by a percentage of the step; a pair of steps always lasts exactly two steps.
* **Volume:** Fn + `-` / Fn + `=` is the shared volume of all apps (`lib/shared_volume`); the app does not use these keys.

Keys on the play screen: Space/BtnA play/stop, `,` `/` style, `;` `.` variation, Enter style list, `f` fill, `[` `]` BPM, `t` tap, `q` `w` swing, `1`-`8` mute, Shift+`1`-`8` solo, `m` mixer, `e`/Tab editor, `` ` `` menu, Del all tracks on.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # presets, every voice, clipping, step-timing jitter / drift / swing, bar-boundary switching, fills, mixer, slots, keys, screen bounds
tools/screens/render.sh out.png 9   # PNG of sample screens (needs Google Chrome)
```

The sound engine (`src/dsp.h`) is its own copy, written for this app (8 percussion voices, kits); `apps/synth` has a separate 3-voice drum section and is not touched.
