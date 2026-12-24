# synth

Keyboard synthesizer for the M5Stack Cardputer ADV. **Every letter key is a note.** Plays through the built-in speaker.
Not yet tried on a real board: see "Not verified on hardware" below.

## What it does

* **Keys.** Three letter rows are three octaves of the C major scale: `z x c v b n m` = C3..B3, `a s d f g h j k l` = C4..D5, `q w e r t y u i o p` = C5..E6. Hold **Shift** while pressing for a sharp.
* **Timbre** `1` square, `2` saw, `3` sine, `4` noise (sample-and-hold noise that follows the key's pitch). Square and saw are band-limited (PolyBLEP).
* **Polyphony: 8 voices.** A new note over 8 steals the quietest releasing voice, otherwise the oldest, and keeps its envelope level, so stealing does not click.
* **ADSR** on every voice: 4 ms attack, 80 ms decay, sustain 0.7, 120 ms release. Every envelope step is bounded and starts from the current level: no clicks on press, release or retrigger.
* **Chords** `5`: off, diatonic triad, diatonic seventh. One key plays 3 or 4 voices (`a` = C major, `s` = D minor, `g7` = G7 ...).
* **Arpeggiator** `6`: off, up, down, up-down. Plays the held notes in turn on 16th notes at the BPM.
* **Drum machine** `7` or Space: 8 steps (eighth notes, one 4/4 bar), tracks kick, snare, hat. `Tab` opens the editor: `1`..`8` toggle steps, `Enter` picks the track, `Del` clears it.
* **Loop recorder** `8`: records two bars of what you play (including chords and arpeggio) and loops it. Press again: play, overdub, play ... `Del` clears. Recording restarts the clock, so drums stay in time. BPM is locked while a loop exists.
* **Tilt** (IMU, relative to the neutral pose at start, BtnA re-zeroes it): roll adds vibrato (up to 60 cents, 5.5 Hz), tilt forward closes a low-pass filter (9 kHz down to 0.4 kHz). `0` switches tilt off.
* **Game "repeat the melody"** `9`: the board plays a phrase on the middle row, you repeat it by pressing the same notes (`q`/`w` also answer `k`/`l` by pitch). Level 1 is 3 notes from 5 keys. Each level adds one note to the same phrase, every second level opens one more key (up to 9). A wrong key shows WRONG and starts again from level 1 with a new phrase. Best level is kept in NVS. `9` or `` ` `` exits.
* **Screen.** The three key rows light up the sounding keys, plus timbre, octave, key shift, BPM, chord/arp/loop/tilt state, the drum grid with the running step, vibrato, filter and volume. Two hint lines at the bottom (the second alternates every 3 s).

## Controls

| Key | Action |
| --- | --- |
| letters | notes (Shift = sharp) |
| `1` `2` `3` `4` | square / saw / sine / noise |
| `5` | chords: off / triad / seventh |
| `6` | arpeggiator: off / up / down / up-down |
| `7`, Space | drums on / off |
| `8` | loop: record / play / overdub / play |
| `9` | game on / off |
| `0` | tilt on / off |
| `;` / `.` | volume up / down (hold repeats) |
| `-` / `=` | BPM -1 / +1, 40..240 (hold repeats) |
| `[` / `]` | octave down / up (-2..+2) |
| `,` / `/` | key down / up in semitones (-11..+11) |
| Tab | drum editor on / off (then `1`..`8` steps, `Enter` track, `Del` clears the track) |
| Del | clear the loop |
| `` ` `` | all notes off (exits the game) |
| BtnA | re-zero tilt to the current pose |

## Polyphony: how many keys the hardware reports

The ADV keyboard is read by a TCA8418 matrix controller. The M5Cardputer library keeps a list of every pressed key (`Keyboard.keyList()`, a `std::vector`, no fixed limit) and the TCA8418 queues key events in a 10-event FIFO; the library consumes one event per `update()` call and the synth calls it every millisecond, so key events do not pile up.
The 8 sound voices are not the limit: the library imposes none, and the synth plays as many keys at once as the matrix reports. Whether the physical matrix has diodes on every key (no ghost or blocked combinations for 4 keys at once) cannot be seen from the library, so **4 simultaneous notes is the design target and the sound engine guarantees 8 voices (a triad or seventh uses 3 or 4 of them)**; some combinations of keys in the same row/column of the matrix may still be swallowed by the board itself. Test on the device: hold `a d g j` and look at the lit keys.

## Latency (by calculation)

Audio is rendered in 64-sample chunks at 32 kHz (2 ms) in its own task (core 0, priority above the main loop), the keyboard is polled every millisecond in the same task and the screen is drawn in the main loop, so drawing never delays a note. At most 2 chunks are queued in the speaker; the I2S DMA is 2 x 64 frames.

Key press to first sample at the I2S pin, worst case: poll 1 ms + wait for a free queue slot 2 ms + one queued chunk 2 ms + DMA and speaker-task buffer 6 ms = **11 ms** (about 7 ms typical), under the 15 ms target. The matrix scan and debounce of the keyboard controller come on top and have not been measured.

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # 33 host tests
```

Logic is in plain headers with no Arduino dependency: `src/dsp.h` (oscillators, ADSR, voices, drums, filter), `src/seq.h` (layout, chords, clock, arpeggiator order, loop recorder), `src/game.h` (the game), `src/engine.h` (the instrument), `src/draw.h` (screens, generic over the canvas). `src/main.cpp` is only input, tilt, audio task, NVS and the display.

The tests check: A4 = 440 Hz within 0.5 cent for square, saw and sine (and six more notes per wave, measured on the rendered audio), the envelope never steps faster than the attack slope and ends exactly at 0, no sample jump beyond the signal's own slope on press, release and voice stealing, 8-voice polyphony and stealing, chords, clock steps for 7 BPM values, the drum machine walking 8 steps per bar, arpeggio orders, loop record/replay/overdub, tilt mapping, and the game (levels grow, the phrase extends, a mistake resets to level 1, a bot reaches level 20).

Screens (host tool, the real drawing code against a command recorder):

```sh
cd tools/screens
c++ -std=c++17 -I../../src sim.cpp -o sim && (printf 'const SCENES='; ./sim; printf ';') > scenes.js
# open screens.html in a browser (or headless Chrome --screenshot)
```

`-DTILT_X_SIGN=-1` / `-DTILT_Y_SIGN=-1` flip the tilt directions if the IMU axis is mirrored.

## Settings

NVS namespace `synth`: volume, timbre, BPM, drum pattern, best game level, tilt on/off. Written 1.5 s after the last change.

## Not verified on hardware

Built and unit-tested on the host only. Not checked on the board: real latency, loudness and distortion of the small speaker at high volume, tilt axis directions, which key combinations the matrix reports, NVS round trip.
