# shared_settings

Settings shared by every Cardputer ADV firmware, set on the launcher's **Settings** screen (key **s**) and applied by the apps at start.

| setting | NVS | used by |
| --- | --- | --- |
| Wi-Fi network | `launcher` / `ssid`, `pass` (the store the catalog updater already used, not a copy) | launcher updater, worldclock, days, dictaphone, sleep-noise, pager |
| Volume 0..10 | `vol` / `lvl` (`lib/shared_volume`) | every app |
| Microphone gain 0..10 | `settings` / `mic`, default 6 | dictaphone, tuner, sleep-noise |

Microphone gain is the M5Unified `Mic` `magnification` (software multiplier, clipped to int16 by the library): 8, 12, **16** (level 2 = the old fixed value), 20, 26, 32, **40** (default, 2.5x, +8 dB), 48, 60, 76, 96.

In an app (`platformio.ini`: `-I${PROJECT_DIR}/../../lib/shared_settings`):

* `settings::wifiOr(ssid, pass, ownSsid, ownPass)`: the launcher's network, else the app's own (standalone firmware, old config). Returns 0 none, 1 shared, 2 own.
* `settings::setWifi(ssid, pass)`: an app's own Wi-Fi prompt writes the shared network.
* `settings::applyMic()`: right before `M5Cardputer.Mic.begin()`.

Tests: `cd lib/shared_settings && pio test -e native`.
