# shared_volume

One volume for every Cardputer ADV firmware.

- **Fn + `-`** quieter, **Fn + `=`** louder (the key with `+`), on any screen. The app never sees the key. A bar shows for 1 s and a quiet click plays (own channel at 40/255, about 16 % of the old full-scale click, 500..1100 Hz).
- Level 0..10, saved in NVS namespace `vol`, key `lvl`. The namespace is shared by all firmwares, so the level survives flashing another app (the web installer does not erase NVS).
- The launcher's Settings screen (**s**) sets the same level.
- Level 8 = the app's own base volume; 9..10 add headroom up to the hardware max (255); 0 = mute.

In an app: `#include <shared_volume.h>`, `vol::update()` instead of `M5Cardputer.update()`, `vol::apply(base)` instead of `Speaker.setVolume(base)`, `vol::overlay()` at the end of `loop()`, `vol::expired()` to repaint apps that redraw only on demand. Settings screens use `vol::level()` / `vol::setLevel()`.

Add to `platformio.ini`: `-I${PROJECT_DIR}/../../lib/shared_volume`. The signer repo carries an identical copy in `lib/shared_volume` (keep the two in sync).

Tests: `cd lib/shared_volume && pio test -e native`.
