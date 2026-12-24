# onebutton

Eight small games for the M5Stack Cardputer ADV that need **one button only**: the side button
**BtnA** (Space works as a duplicate). The menu is one-button too. Nothing depends on the IMU or
on the rest of the keyboard.

## Menu and controls

* **Tap** (short press): next game.
* **Hold** (about half a second): play the highlighted game.
* On a game-over screen: **tap** to play again, **hold** to go back to the menu.

| # | Game | Control | Goal |
| --- | --- | --- | --- |
| 1 | Flap | tap = flap | Pass between the pipes. |
| 2 | Stack | tap = drop the sliding block | Build a tower; any overhang is cut off, a near-perfect drop keeps the width. |
| 3 | Copter | hold = climb, release = sink | Fly through the cave, which narrows with distance. |
| 4 | Timing | tap = stop the needle | Stop it inside the orange zone; the zone shrinks and the needle speeds up. 3 lives. |
| 5 | Fishing | hold = charge the throw, release = cast | Land the hook on the fish; 8 casts, closer is worth more. |
| 6 | Rhythm | tap in time | Notes fall onto the line; each hit plays the next note of a melody (Ode to Joy). |
| 7 | Lander | hold = thrust | Touch down softly on the moving pad; the pad shrinks and speeds up every level. Tap on LANDED for the next level, hold to bank the score and leave. |
| 8 | Duel | tap after the signal | Beat the bot to the draw. Firing early loses. The bot gets faster with every win. |

Records are saved in NVS (namespace `onebutton`): the best score of each game and, for the duel, also your
fastest reaction in milliseconds (shown in the menu). The reaction time is measured from the frame in which the
signal is drawn, so it includes the display latency of one frame.

## Build

```sh
pio run                 # build
pio run -t upload       # flash
pio test -e native      # host unit tests: physics, stack trimming, timing, scoring, records
```

Game rules and physics are in plain headers under `src/` (`flap.h`, `stack.h`, ...); `src/draw.h` draws every
screen, and `src/main.cpp` does only input, sound and storage. Input is read as a level once per frame
(`M5Cardputer.update()` is called exactly once per frame), and edges and long presses are derived from that
(`Btn` in `src/common.h`).

`tools/screens/` holds a host tool that runs the real drawing code against a command recorder plus an HTML page
that renders it, used to make screenshots without hardware.
