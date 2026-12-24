# carve

A snowboard run for the M5Stack Cardputer ADV to a beat (80 BPM). The sound is a click track; you can put your own music in, see "Sound". The slope runs from the horizon towards you, the rider is at the bottom, marks (orange gates) arrive on the beat of the music, steer onto them. At the end: the percentage of exact hits. Not yet tried on a real board: see "Not verified on hardware".

## Play

| Key | Action |
| --- | --- |
| `,` / `/` (the arrows ← →, `Fn` + `,` `/`) or `a` / `d` | steer left / right (held = keeps moving) |
| Enter or Space | start / again |
| `` ` `` (Esc) | back to the title during a run and on the finish screen |
| `L` | language RU / EN (English by default; title and finish screens) |
| `[` `]` | sound sync trim, -300..+300 ms in 10 ms steps (title screen) |
| Fn + `-` / `=` | volume, shared with all firmwares (`lib/shared_volume`) |
| BtnA (G0), held 1.5 s | return to the launcher (`lib/launcher_return`); G0 is not a game key |

HUD: time left, combo `X12` in the middle, score right. Each mark is judged at the exact beat by where the board is: on the gate = PERFECT (100 points), board touching its edge = GOOD (50), otherwise MISS (combo reset; a rider who slides in up to 120 ms late still gets GOOD). The combo multiplies points up to x4. The finish screen shows the **percentage of perfect hits** (like the web version), good/miss counts, the longest combo, the score and the best result (NVS namespace `carve`: `pct`, `score` best by percent then score; `lang`, `sync`).

## Sound

The soundtrack (139.5 s) is in the firmware as **IMA ADPCM, 4 bit, mono, 16 kHz = 1.12 MB** (`src/track.h`, generated, not committed). If the file is missing, the build runs `tools/gen/make_click.py`, which writes a metronome on the same beat grid, so everything compiles and plays without any third-party music. For your own track use `tools/gen/gen.py` (next section). A task on core 0 decodes it into 512-sample chunks and plays them through `Speaker.playRaw` (channel 0); an exact hit adds a short tick on channel 1. The game clock is `millis()` from the moment the first chunk was queued, minus `AUDIO_LATENCY_MS` (60, `platformio.ini` build flag to change) and the trim from the title screen. ADPCM at 16 kHz is about 22 dB SNR: it sounds like a small radio, which is what the speaker is.

## Beat grid and marks

Measured on the WAV (librosa onset strength, comb search over period and phase, a fit of the strong on-beat onsets): **80.0085 BPM**, period 749.92 ms, beat 0 at 745 ms, the bar (4 beats = 3 s) starts on beat 1. The web version measured 80.01. The marks follow its rules: the energy of every bar decides the density (silent bar: none, quiet: every second beat, normal: every beat, loud odd bar: pairs "da-da . da-da"), five lanes, motifs picked by the same generator. 140 marks. A mark stores only the half-beat index; its time is `745000 us + half * 374960 us` in integers, so there is no drift.

`tools/gen/gen.py` regenerates `src/track.h` and `src/chart.h` from the WAV (`uv venv v && uv pip install -p v/bin/python numpy`, ffmpeg). `OFFSET_US`, `BEAT_US` and `ENERGY` at the top of the script describe the original track: measure them again for another one. Only publish firmware with music you have the rights to.

## Build

```sh
pio run                    # firmware, env cardputer-adv: flash 1.64 MB of the 3.34 MB app slot
pio test -e native         # 15 host tests
```

Logic is in plain headers: `src/carve.h` (grid, window, judging, score, ADPCM decoder, saved data), `src/render.h` (all screens), `src/gfx.h` (drawing interface, 3x5 HUD digits), `src/text.h` (Cyrillic glyphs, the same as in `apps/dungeon`), `src/chart.h` and `src/track.h` (generated). `src/main.cpp` is keys, the audio task, NVS and the display.

The tests check: the marks sit exactly on the grid (integer times, 0 error over the whole track), the grid sits on the audible beat in the decoded sound (the hi-hat attack starts 0..20 ms after it), the ADPCM decoder against the encoder's own checksum, the hit window edges for both gate widths, judging by position, late slide-in, combo/score/percent rounding, steering speed and limits, a bot (100 %) and an idle player (22 %) over the whole track at 60 and 20 fps, and that every screen in both languages stays inside 240x135.

Screens (host tool, the real drawing code against a command recorder; needs Google Chrome):

```sh
cd tools/screens
./render.sh out.png 6      # all scenes of sim.cpp
./render.sh card.png 4 title-en,ride-en,finish-en,ride-ru
```

## Not verified on hardware

Built and unit-tested on the host, and run in the browser build only. Not checked on the board: how the track sounds through the speaker, **the sync** (`AUDIO_LATENCY_MS` and the trim are a guess until someone plays it), the load of decoding next to drawing at 40 fps, which keys the matrix reports together (`,` and a held `/`), NVS round trip, the launcher return.
