# study

"Учёба": learning games for the M5Stack Cardputer ADV. Music (ear, rhythm, reading notes), English and Spanish flashcards with spaced repetition, Spanish verb conjugation, XP, levels and a day streak.
Menus and hints are in Russian or English (`l` toggles). Not yet tried on a real board: see "Not verified on hardware" below.

## What it does

* **Music** (`1` on the home screen). Every game is a run of 10 questions; the level (1..4) goes up after 8+ right and down after 4 or fewer, and is remembered.
  * *Intervals by ear*: the speaker plays two notes, pick the interval (`1`..`4`, `r` replays). Level 1 has 4 intervals (m3, M3, P5, octave), level 4 all 12 from the minor second to the octave, also descending.
  * *Note by ear* (`слух: ноты`): a reference (C4, or A4 from level 3, none at level 4) and then a note; answer with its letter `c d e f g a b` (the Russian solfege names do re mi fa sol la si are shown). Level 2 widens the range.
  * *Read the staff*: a note on a treble or bass staff, press its letter. Level 1 stays on the staff, 2 adds ledger lines, 3 is bass clef, 4 mixes both. The clef is shown as a letter (G / F) because the built-in font has no clef sign. The note is played after you answer.
  * *Rhythm*: a count-in of four clicks, the pattern is played (8 eighth-note slots), then you tap it with any key while the metronome clicks. Five patterns per run, 1..3 stars each by accuracy; the result shows the average error in ms. Level raises the tempo (70..100 bpm), adds off-beat notes and narrows the tolerance (190 .. 120 ms). From level 2 the pattern is hidden during your bar.
* **English and Spanish** (`2`, `3`). About 1100 English and 1050 Spanish words, most frequent first (Spanish nouns come with their article). Russian translations, no third-party word lists (see `tools/data`).
  * *Pick the translation*: 4 options (`1`..`4`), the direction depends on how well the card is known. Distractors come from the neighbouring ranks of the list.
  * *Type the translation*: Russian prompt, you type the foreign word on the keyboard (no accents needed, a Spanish noun may be typed without its article), `Enter` answers, `Del` erases.
  * A session is 10 questions: due cards first, then up to 5 new words. A new word is first shown with its translation and quizzed at the end of the same session. A wrong answer comes back once more in the same session.
  * *Spaced repetition*: Leitner boxes 1..7 with a simplified SM-2 ease. A new word answered right goes to box 1 (due in 1 day), box 2 = 3 days, then each box multiplies the interval by the card's ease factor (1.3..2.5, up to 365 days). A wrong answer sends the card back to box 1 and lowers its ease; a quick right answer (under 3.5 s, first try) raises it. "Known" means box 5 or higher.
  * *Verb conjugation* (Spanish, `3` in the Spanish menu): 69 common verbs in presente, pretérito indefinido and futuro simple, all six persons. Type the form; `1` `2` `3` limit to one tense, `0` all. Regular verbs are built by rule, irregular ones are listed (stem changes, `-go`, `-zco`, `-car/-gar/-zar` spelling, `ser/ir/dar/ver`, irregular future stems).
* **Motivation.** XP for every right answer (4..8 per card, 3..4 per music question, up to 12 per rhythm bar, 6 per verb). Level N starts at 25*N*(N-1) XP. A day counts for the streak when you earn 20 XP that day; the streak survives until the end of the next day. The home screen shows today's XP, the streak and the level bar; the profile has totals, accuracy, known words and music levels.
* **Date.** The day streak and repetition dates need the date. The app reads the RTC; if it is not set (year before 2025) it asks for the date once at start (`yyyymmdd`, `Enter`), writes it to the RTC, and `d` in the profile changes it. `` ` `` skips: then every power-up counts as a new day.

## Controls

| Key | Action |
| --- | --- |
| `1`..`4`, `;` `.`, Enter | menu choice, up/down, open |
| `` ` `` | back (a flashcard session keeps what you already answered) |
| `l` | Russian / English interface (menus and profile) |
| `m` | sound on / off |
| `-` / `=` | volume down / up (menus) |
| `1`..`4` | answer in choice questions and intervals |
| `a`..`g` | answer in the note games |
| letters, `Del`, Enter | typing games |
| any key | tap in the rhythm game |
| `r` | replay the sound (ear games) |
| `d` | set the date (profile) |

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # 32 host tests
python3 tools/gen_words.py # rebuild src/data_en.h and src/data_es.h from tools/data/*.tsv
```

Logic is in plain headers with no Arduino dependency: `src/srs.h` (cards, scheduling, sessions, XP/streak), `src/music.h` (ear, staff and rhythm games), `src/verbs.h` (conjugation), `src/text.h` (UTF-8, own Russian glyphs and accent marks, answer matching), `src/app.h` (screens and the whole state machine, generic over the canvas), `src/data_*.h` (generated word lists). `src/main.cpp` is only keys, speaker, NVS, RTC and the display.

The built-in font has no Cyrillic, so `text.h` draws the 26 non-Latin-looking lowercase Russian letters itself (5x8 bitmaps, the look-alike letters а е о р с у х use the Latin glyphs) and accents (á é í ó ú ü ñ) as marks over the base letter. Russian text is therefore lowercase only.

The tests check: UTF-8 and answer matching (accents, articles), a glyph for every Russian letter, date numbers, interval growth and lapses, wrap-around of the 10-bit due date, pack/unpack of card states, level and streak rules (gap, same day, still alive the next day), the word lists (counts, no duplicates, only drawable characters), sessions (learn steps, 4 distinct options, retry after a wrong answer, typing mode, a bot learning the list over 60 days), 40+ Spanish forms against the known paradigms and a form for every verb/tense/person, intervals (the played ratio equals the interval), note names and staff positions, rhythm scoring (perfect, late, outside the window, spamming) and the event schedule, and whole-app walks through every screen with a draw check that nothing leaves the 240x135 display, in both languages.

Screens (host tool, the real drawing code against a command recorder):

```sh
cd tools/screens
c++ -std=c++17 -I../../src sim.cpp -o sim && (printf 'const SCENES='; ./sim; printf ';') > scenes.js
# open screens.html in a browser (or headless Chrome --screenshot); screens.html#home,staff shows chosen scenes
```

## Settings and progress

NVS namespace `study` (no other namespace is touched): `set` (interface language, sound, volume, music levels and bests), `prof` (XP, streak, totals), `d0` / `d1` (2 bytes per word: box, ease, due day for English and Spanish, about 4.2 KB together), `boot` (power-up counter used when there is no date). Settings and the profile are written 1.5 s after a change; the card tables only when no flashcard session is open, to keep flash wear low.

## Not verified on hardware

Built and unit-tested on the host only. Not checked on the board: how the hand-drawn Russian glyphs and accents look on the real display, loudness and pitch accuracy of `Speaker.tone` on the small speaker (the ear games depend on it), rhythm timing (key events are read every ~3 ms but the keyboard matrix scan and debounce latency is unknown, so the windows are generous), whether the RTC keeps the date without USB power, the NVS round trip, and long-run NVS space next to the other apps' namespaces.
