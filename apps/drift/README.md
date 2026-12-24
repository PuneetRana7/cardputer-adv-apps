# drift

Top-down drift game ("Дрифт") for the M5Stack Cardputer ADV. Not "driving with corners": the point is the slide.

* **Keys:** `Space` handbrake (the main one), `W` / `;` gas, `S` / `.` brake and reverse, `A` `D` / `,` `/` steer (arrows = Fn + `; , . /`), `Tab` menu, `Enter` or `Space` to start. G0 (BtnA) is optional: held 1.5 s it returns to the launcher.
* **Physics:** the car keeps its momentum; sideways speed dies slowly once the tyres let go (hysteresis: the slide starts at 30 px/s sideways and ends below 13). Hard steering at speed, the handbrake or a lift-off start a slide; the nose swings back toward the direction of travel, so counter-steering holds the angle and releasing the wheel straightens the car.
* **Score:** while the slip angle is over 15 degrees at speed (above 45 px/s) points run at speed x angle x (1 + time/4). A drift is banked when you straighten out for 0.45 s. The next drift within 2 s continues the chain: multiplier x2 .. x5; swinging to the other side inside one drift adds a step too. A hit on the barrier throws the open drift away and resets the chain; the banked points stay.
* **Run:** 90 seconds, 3 tracks (Warm-up, Serpentine, Hairpins), best score per track in NVS (namespace `drift`).
* **Juice:** tyre marks that stay on the asphalt, smoke, camera that leads the car, shake on a hit, engine note that follows the speed, tyre squeal while sliding, chimes on a banked drift and on a chain step; RU/EN.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # tracks, physics (grip, slide, handbrake, counter-steer, walls), scoring and chains, flow, records, saves, screens
tools/screens/render.sh out.png 8   # PNG of sample screens (needs Google Chrome)
```

Web build: `web/build.sh drift` (from the repo root).
