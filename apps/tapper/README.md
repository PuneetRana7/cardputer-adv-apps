# tapper

Clicker ("Тапалка") for the M5Stack Cardputer ADV.

* **Tap with any key:** letters, digits 5-0, Enter, Space, arrows, Del, and BtnA. Only **1-4** (shop) and **Tab** (menu) are not taps. G0/BtnA is optional: a short press is one more tap, held 1.5 s it returns to the launcher.
* **Counter and upgrades:** (1) tap power: +1 coin per tap per level; (2) auto tap: one tap per second per level; (3) multiplier: x2 per level; (4) crit: +4 % chance per level, a critical tap pays x5. Prices grow 1.5x / 1.6x / 6x / 2.2x per level.
* **Combo:** taps less than 0.6 s apart build a combo up to x2.2 (bar under the counter); it melts when you stop.
* **Juice:** numbers fly up from the button, sparks, a ring, the whole screen shakes (harder with the combo and on crits), the button squashes and flashes on a crit, the tap sound rises with the combo, a short fanfare on a purchase.
* **Offline income:** auto tap earns half rate while the device is off, at most 8 hours; a "welcome back" card shows the sum. Needs a valid clock (system time or the RTC).
* **Progress** is saved in NVS (namespace `tapper`): coins, upgrades, taps, best combo, language, sound.
* **Menu (Tab):** resume, language RU/EN, sound, start over (Enter twice).

## Build and test

```sh
pio run                 # firmware
pio test -e native      # prices, combo, crit rate, auto tap, offline income, number format, save layout, key walks, screen bounds
tools/screens/render.sh out.png 6   # PNG of sample screens (needs Google Chrome)
```
