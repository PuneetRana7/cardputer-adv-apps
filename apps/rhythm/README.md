# rhythm

Rhythm game ("Ритм") for the M5Stack Cardputer ADV.

* **Play:** 4 lanes, notes fall to the hit line. Lane keys **A S D F** (4 keys, left to right). Windows on the audio clock: Perfect within 45 ms, Great within 100 ms, a press within 150 ms but outside that is a Miss; a note nobody hit expires after 150 ms. Stray presses cost nothing.
* **Score:** Perfect 300, Great 150, times a combo multiplier x1.0 .. x4.0 (combo 30). A Miss resets the combo, costs health (5 / 7 / 9 by track) and dips the lead for a moment. Health starts at 70, Perfect +2, Great +1; at 0 the track is failed.
* **Tracks (own chiptune, synthesized in code):** PIXEL DAWN (easy, 104 BPM, quarter notes), NEON RUN (normal, 128 BPM, eighths), OVERCLOCK (hard, 156 BPM, sixteenths + snare accents, chords). Each has lead, bass, kick, snare, hat. One bar of count-in clicks before the first note.
* **Result:** rank S/A/B/C/D, accuracy, max combo, Perfect/Great/Miss counts; best score and rank per track in NVS (namespace `rhythm`).
* **Keys:** `A S D F` hit; `Tab` pause / options; `;` `.` up/down; `,` `/` change; `Enter`/`Space`/BtnA choose; `` ` `` back. G0 is optional: held 1.5 s under the launcher it returns to it.
* **Options (Tab on the title):** language RU/EN, sound, **Sync offset** (-100..+100 ms, shifts the judgment windows if the speaker is late or early), reset records (Enter twice).

## Timing

The sequencer runs on the **audio sample clock** (as in `apps/drums`): a step fires at the exact rendered sample, the chart is generated from the same track data, so note `t` = (16 + step) x 15 / BPM seconds. Judgment and falling notes use that clock (samples rendered, smoothed by up to one chunk, minus the output latency), never frame counts. In the browser the same code feeds WebAudio through the shim.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # data, windows, combo, health, rank, chart vs BPM, chart vs engine samples, chunk-size independence, pause, save layout, key walks, screen bounds
tools/screens/render.sh out.png 6   # PNG of sample screens (needs Google Chrome)
```
