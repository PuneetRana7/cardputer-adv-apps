# puzzles

Twelve different puzzle levels in one firmware for the M5Stack Cardputer ADV. Several levels use the
hardware: the IMU (tilt maze, safe dial), the speaker (Echo, the safe's click, Morse) and the
keyboard. A level menu tracks what you finished and your best times.

| # | Level | What to do |
| --- | --- | --- |
| 1 | Lights 5x5 | Switch every light off; a press flips the cell and its 4 neighbours. |
| 2 | Slide 15 | Order the tiles 1..15 by sliding them into the gap. |
| 3 | Tower of Hanoi | Move 4 disks to the right peg (minimum 15 moves). |
| 4 | Sokoban | Push both crates onto the targets. |
| 5 | Code breaker | Guess a 4-digit code (digits 1-6) in 8 tries with right-spot / right-digit feedback. |
| 6 | Echo | Repeat a growing melody on 4 pads for 8 rounds. Needs sound. |
| 7 | Tilt maze | Roll the ball to the goal by tilting the board. |
| 8 | Safe | Turn the dial by tilting; listen for the click on the right number (right, left, right). |
| 9 | Nonogram 8x8 | Fill the grid to match the row and column clues. |
| 10 | Pipes | Connect the coloured pairs so that every cell is covered. |
| 11 | Mines 8x8 | 10 mines, the first dig is always safe. |
| 12 | Finale | A Morse riddle. Open after level 11. |

## Controls

Cardputer arrow keys are the printed `;` (up), `.` (down), `,` (left) and `/` (right).

| Key | Action |
| --- | --- |
| arrows | move cursor / slide / draw |
| **OK** (Enter, Space or side button **BtnA**) | select / press / lift |
| **`** (Esc) | back to the menu from any level |
| **r** | new puzzle / restart (where it makes sense) |
| **u** | undo (Sokoban) |
| **f** / **x** | flag (Mines) / mark cell (Nonogram) |
| **m** | sound on/off (menu) |

Level specifics: Hanoi also takes keys 1-3; Code breaker takes digits 1-6, Del and OK; Echo uses the four
arrow keys as pads; in the maze and safe levels the arrow keys act as a tilt fallback.

## Progress, unlocking, cheat

Level 1 is open; each next level opens after the previous one is solved. Solved levels show a check mark and
the best time. Progress and best times are stored in NVS (namespace `puzzles`).

Cheat: type **open** on the menu to open every level for this session (not saved). Solved state still comes
only from real wins. To wipe progress run `pio run -t erase` before flashing.

## Fairness

* Lights and Slide 15 are generated constructively (random legal moves from the solved state), so
  every puzzle is solvable.
* Sokoban, Nonogram and Pipes are fixed levels checked by solvers in the native tests.
* The maze is carved with a depth-first search, so the goal is always reachable.

## Finale hint

Listen. The word is in Morse (press **?** or **Tab** for a chart). Once you have it, the vault asks for six
numbers. The word tells you which.

## Build

```sh
pio run                 # build
pio run -t upload       # flash
pio test -e native      # host unit tests (all puzzle rules and solvers)
```

Rules are in plain headers under `src/` (`lights.h`, `slide.h`, ...), drawing is in `src/draw.h`, and
`src/main.cpp` only handles input, sound, sensors and storage.

If tilt feels inverted on your board build with `-DTILT_X_SIGN=-1` and/or `-DTILT_Y_SIGN=-1`.

`tools/screens/` holds a host tool that runs the real drawing code against a command recorder and an HTML
page that renders the commands, used to produce screenshots without hardware.
