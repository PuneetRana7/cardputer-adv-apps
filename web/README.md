# web: Cardputer apps in the browser

The apps' own `src/main.cpp` is compiled with Emscripten (`__EMSCRIPTEN__` leaves out what makes no sense in a page, such as the Wi-Fi screens of days and worldclock); `shim/` replaces the hardware layer.

- `shim/`: Arduino/M5Unified/M5Cardputer/Preferences/WiFi/SD/NimBLE stand-ins. Graphics is the real M5GFX sprite code (fonts and text identical to the device), the display is a 240x135 sprite the page reads from wasm memory. `setup()`/`loop()` and FreeRTOS tasks run as cooperative fibers (Asyncify), `delay()` yields to the browser.
- `runtime/`: `cardputer.js` (canvas, keyboard matrix, on-screen keyboard, WebAudio, microphone, tilt, localStorage NVS), `cardputer.css`, `index.template.html`.
- `build.sh <app>... | all`: build to `$OUT/play/<id>/{index.html,<id>.js,<id>.wasm}` + `$OUT/play/runtime/`. Needs `brew install emscripten`.
- `test/playwright-check.js`: opens each app at 1440/390 px, presses keys, saves before/after screenshots.

Hook into the installer page: add `play: "play/<id>/"` to the app entry in `catalog.json` and, in `app.js`, a PLAY button `<a href="${app.play}">` when the field is set. Keep `play/` (with `play/runtime/`) next to `index.html`.

Not in the browser: BLE, ESP-NOW, WiFi/NTP, microSD (apps take their "no card" path), real IMU (tilt pad, or phone sensors).
Not built: morse, pager (need a radio), dictaphone, sleep-noise (microSD recordings).

Language: the page chrome (labels, tooltips, help) is in English, Russian and Spanish (`I18N` in `runtime/cardputer.js`). It reads `localStorage['cplang']` (`en|ru|es`), the same key as the installer; default is `en`. The apps' own screens are not translated.
