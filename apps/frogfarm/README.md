# frogfarm

Frog farm ("Ферма лягушек") for the M5Stack Cardputer ADV: a merge game with an idle economy.

* **Board:** 5x4 cells. Two frogs of the same level merge into one frog of the next level; 12 levels, each with its own pixel look and name (tadpole, froglet, tree frog, toad, pond frog, bullfrog, poison frog, golden, royal with a crown, wizard with a hat, space frog in a helmet, frogdragon with wings). The top level does not merge.
* **Coins:** every frog earns coins by itself, x2.5 per level, so merging always pays (two level-n frogs earn 2 x i, the merged one 2.5 x i). Coins are kept in thousandths, so slow income is never rounded away. A "+N" floats up from a frog each time it has earned a few seconds' worth.
* **Buying:** a new level-1 frog costs 10 coins and +12 % for every frog bought; the price is shown on the button.
* **Offline income:** when you come back, the frogs have earned half of their rate for the time you were away, at most 8 hours (a "welcome back" card shows the sum). Needs a valid clock (system time or the RTC); without one nothing is added.
* **Progress** is saved in NVS (namespace `frogfarm`): board, coins, price step, best level, language, sound; every change and every 15 s.
* **Language and sound:** Tab menu (RU/EN, sound, start over: Enter twice).

Keys: **; . , /** or **W S A D** move the cursor, **Enter / Space / BtnA** pick up the frog under the cursor and drop it (on an empty cell it moves, on an equal frog it merges, on another it swaps; Enter on an empty cell with nothing in hand buys a frog there), **B** buys a frog in the first free cell, **Del** or **`** puts the frog back (then opens the menu), **Tab** menu. After 4 s without a key an equal pair blinks yellow.
Under the launcher BtnA held 1.5 s returns to it; G0 is never needed to play.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # economy, merge rules, offline income, number format, save layout, key walks, screen bounds
tools/screens/render.sh out.png 6   # PNG of sample screens (needs Google Chrome)
```
