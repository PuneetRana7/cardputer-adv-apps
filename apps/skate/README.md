# skate

Street tricks on a skateboard ("Трюки на скейте") for the M5Stack Cardputer ADV. Side view: the street scrolls by, you ride past cones, bins, rails, ramps and gaps with stairs.

* **Keys:** **Space** (or BtnA) = ollie. In the air the **arrows** (`;` up, `.` down, `,` left, `/` right; WASD works too) = tricks: Up kickflip, Down heelflip, Left shove-it, Right 180. **Two arrows within 0.14 s** = a combo trick (Hardflip, 360 Flip, Varial Heel, Laser Flip, 360 Shove, Double Flip) that pays more. **Space in the air** = grab (hold it; points per second, but release before landing). **Tab** = menu, Enter = ok.
* **Ramps:** roll up and press Space on the ramp for a boosted launch; ramp-to-rail lines are generated on purpose.
* **Grind:** land on a rail with the board down (not mid-trick) to grind. The balance bar tips over by itself: press Left/Right against the lean. Space jumps off, the end of the rail hops you off; keep tricking.
* **Landing:** clean (no trick in progress, no grab) banks the points; sloppy (trick at 80 %+, or a grab held) pays half and resets the multiplier; landing mid-trick or into a cone, rail, or gap is a bail. Three lives, then the run is over.
* **Score:** trick points pile up in the air and are banked on landing multiplied by the chain (x1..x8: one per trick or grind in the line; a line survives 2.5 s on the ground). The same trick twice in a row pays half. Small bonuses for clearing cones, bins, gaps.
* **Sound:** speaker blips for the ollie, tricks, grind ticks, landing, bank, bail, game over.
* **Progress** is saved in NVS (namespace `skate`): best score, runs, longest line, tricks, language, sound.
* **Menu (Tab):** resume, how to play, language RU/EN, sound, new run.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # ollie physics, tricks and combos, scoring, landings, grind balance, ramps, gaps, lives, spawn spacing, a bot that plays 150 s on 6 seeds, save layout, screen bounds
tools/screens/render.sh out.png 8   # PNG of sample screens (needs Google Chrome)
```
