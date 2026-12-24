# coinflip

Coin, yes/no and dice for the M5Stack Cardputer ADV.

* **Modes:** coin (heads/tails), yes/no, die d6, die d20, two d6 (sum shown with both dice). Menu and play screen in Russian or English (**L** toggles, saved).
* **Roll:** **Enter / Space / BtnA**, or **shake the device**. The coin tosses up and spins with a slowdown, dice flicker and settle; each half-turn ticks. Enter during a roll jumps to the result.
* **Fair:** the result comes from `esp_random()` (hardware RNG) with rejection sampling, so there is no modulo bias. The animation only plays back a result that was already drawn.
* **Shake detection** looks at the change from a slowly following neutral pose, not at the absolute angle: holding the device in any orientation, or tilting it slowly, does not roll. A shake needs a back-and-forth movement; a one-way flick is ignored. 1.2 s cooldown.
* **Stats per mode** (NVS namespace `coinflip`, saved after every roll): counts per outcome, total, current streak of identical results, best streak, average for dice, the last 20 results.
* **Sound:** tick on every half-turn / die flicker, a landing chord; **M** toggles it. All sound goes through one function (`playTone` in `src/main.cpp`); volume is the shared one: **Fn + -** / **Fn + =** (`lib/shared_volume`).

Keys: **Enter/Space/BtnA** roll, **, /** previous / next mode, **1-5** pick a mode, **`** or **Del** menu, **;** **.** move in the menu, **L** language, **M** sound. Menu row "Reset statistics" needs Enter twice.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # RNG fairness, stats, animation, shake detector, app walks, screen bounds
tools/screens/render.sh out.png 8   # PNG of sample screens (needs Google Chrome)
```
