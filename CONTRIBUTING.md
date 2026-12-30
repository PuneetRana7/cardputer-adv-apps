# Contributing

Games, fixes, ideas and test reports are all welcome. You don't need a Cardputer for most of this.

For a small fix, just open a pull request. For a big change to an existing app, open an issue first so we don't both write it.

## Add a game

One folder in `apps/` is one game. [`apps/dino`](apps/dino) is a good one to copy: the rules are in one header, and everything that touches the hardware is in `main.cpp`.

1. Fork the repository, clone your fork and copy the folder:

   ```sh
   cp -r apps/dino apps/mygame
   ```

2. In `apps/mygame`:
   - change the first line of `README.md`. The browser page uses it as the title.
   - change `prefs.begin("dino", ...)` in `src/main.cpp` to your own name, 15 characters at most. Two apps with the same name would overwrite each other's scores.
   - remove what you don't need. Dino can send its score over Bluetooth; most games don't have to.
3. Put the rules in a header without Arduino code, like `src/dino_logic.h`. That is what makes them testable without a board.
4. Keep the calls to `launcher::armReturn()`, `launcher::poll()`, `vol::update()` and `vol::overlay()`. They give every app the same way back to the launcher and the same volume keys.

The screen is 240x135. Please keep the keys on screen or in the README.

## Check it without a board

**Test the rules.** Install [PlatformIO Core](https://platformio.org/install/cli), then:

```sh
cd apps/mygame
pio test -e native
```

GitHub runs these tests for every app on each pull request.

**Play it in the browser.** Install [Emscripten](https://emscripten.org/), then from the root of the repository:

```sh
web/build.sh mygame
python3 -m http.server -d web/dist
```

Open http://localhost:8000/play/mygame/. The first build takes longer, because it downloads the graphics library and SDL. `build.sh` is a shell script, so on Windows run it in WSL.

Wi-Fi, Bluetooth and the microSD card don't work in the browser. For those you need a board.

On a phone the page shows Enter, Esc and Tab buttons. If your game uses other keys, add a line to `ACTION_KEYS` in [`web/runtime/cardputer.js`](web/runtime/cardputer.js).

## Check it on a board

```sh
cd apps/mygame
pio run -t upload
```

This replaces what is on the board. The published launcher will not start an app you built yourself, because it only runs apps signed with our key. [The launcher README](apps/launcher/README.md) explains how to use your own key.

No board? Write "not tested on a board" in the pull request. That is fine.

## Send it

Open a pull request with one game or one fix in it. Add a screenshot if something on the screen changed, and say what you checked.

- **Only send what you may share.** Your code, pictures and sounds go in under the [MIT license](LICENSE). If something comes from elsewhere, link to it and name its license, and add it to [THIRD_PARTY.md](THIRD_PARTY.md).
- **Give it its own name and its own art.** A game can be inspired by a classic, but please don't use the classic's name, sprites, levels or music.
- **AI tools are fine.** Say that you used them, and run the result yourself first.
- **No keys or passwords** in the code, please. That includes your Wi-Fi.

After a merge the game is in this repository. Adding it to the website and to the launcher is a separate step that we do by hand, so it may come later or not at all. If you'd like it there, say so in the pull request.

## Found a bug?

[Open an issue](https://github.com/socaseinpoint/cardputer-adv-apps/issues/new/choose) and tell us which app it was, what you pressed and what happened.
