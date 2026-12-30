# Cardputer ADV apps

32 small games and apps for the [M5Stack Cardputer ADV](https://docs.m5stack.com/en/core/Cardputer-Adv), a card-sized computer with a keyboard and a 240x135 screen. The code is open (MIT), and you can add your own game.

| | | |
| --- | --- | --- |
| ![Cruise](site/screens/cruise.png) | ![Drums](site/screens/drums.png) | ![Frog farm](site/screens/frogfarm.png) |
| ![Drones & Noise](site/screens/drone.png) | ![Skate](site/screens/skate.png) | ![Rhythm](site/screens/rhythm.png) |

**[Try them in the browser](https://currentharness.com/products/cardputer?from=gh)** · [Put them on your Cardputer](#put-it-on-your-cardputer) · [Add your own game](#add-your-own-game)

21 of the apps are on that page. You don't need a Cardputer or an account to play them.

## Put it on your Cardputer

You need Chrome or Edge on a computer and a USB-C cable that carries data.

1. Open the installer: [glintparty.com/cardputer](https://glintparty.com/cardputer/).
2. Plug the board in and press **Install launcher**. No port in the list? Hold G0 (the side button) while plugging in.
3. In the launcher press `u`. It joins your Wi-Fi and downloads apps to the microSD card.

To leave an app, hold G0 for 1.5 seconds (3 seconds in Days, Morse, Signer and Sleep noise).

You can also flash one app on its own. It replaces the launcher until you install the launcher again.

## Add your own game

One folder in `apps/` is one game. The rules can live in a plain C++ header, so you can test them on your computer, and most games can be played in the browser before they ever touch a board.

- **Have a game or a fix?** [CONTRIBUTING.md](CONTRIBUTING.md) goes from a copied folder to a pull request.
- **Have only an idea?** [Open an issue](https://github.com/socaseinpoint/cardputer-adv-apps/issues/new/choose).
- **Have a Cardputer ADV?** Tell us how an app sounds and feels on it. Some have never been tried on a real board.

## What is inside

**Games**

| App | What it is |
| --- | --- |
| [card-critter](apps/card-critter) | A pet you raise with mini-games; it also eats your finished tasks |
| [carve](apps/carve) | Snowboard to the beat |
| [cruise](apps/cruise) | Drive into the sunset, beat the clock, dodge traffic |
| [dino](apps/dino) | Endless runner: cacti and pterodactyls |
| [drift](apps/drift) | Top-down drifting, points for sliding |
| [frogfarm](apps/frogfarm) | Merge two frogs into a better frog |
| [onebutton](apps/onebutton) | Eight games that need only the side button |
| [puzzles](apps/puzzles) | Twelve puzzle levels, some use tilt |
| [rhythm](apps/rhythm) | Four lanes, three original chiptunes |
| [skate](apps/skate) | Ollies, flips and rail grinds |
| [tapper](apps/tapper) | A clicker with upgrades and too many numbers |
| [casino](apps/casino), [slots](apps/slots), [coinflip](apps/coinflip) | Luck, with play money only |

**Music and sound**

| App | What it is |
| --- | --- |
| [synth](apps/synth) | Every letter key is a note |
| [drums](apps/drums) | Drum machine: 16 steps, 8 tracks, 21 styles |
| [dungeon](apps/dungeon) | Dark FM synth with drone, arpeggiator and reverb |
| [drone](apps/drone) | Noise and drones for sleep or focus |
| [guitar](apps/guitar) | Metronome, chord book, chord changes, scales |
| [tuner](apps/tuner) | Tuner and metronome |
| [dictaphone](apps/dictaphone) | Records WAV files to microSD |

**Everyday tools**

| App | What it is |
| --- | --- |
| [days](apps/days) | Days since, days until |
| [pomodoro](apps/pomodoro) | Focus timer with stats |
| [worldclock](apps/worldclock) | 4 to 6 cities and a call planner |
| [study](apps/study) | Ear training, English and Spanish words |
| [sleep-noise](apps/sleep-noise) | Logs how loud your night was, never records audio |
| [morse](apps/morse) | Morse chat between two boards, no router |
| [pager](apps/pager) | Your scripts send a line, the board beeps |

**System**

| App | What it is |
| --- | --- |
| [launcher](apps/launcher) | Runs apps from microSD, updates them over Wi-Fi, checks their signatures |
| [signer](apps/signer) | Approve a request with a physical button and an ed25519 signature |
| [deadhand](apps/deadhand) | A dead man's switch for long-running jobs |
| [deathclock](apps/deathclock) | The same, with a countdown and numbers to type |

The computer side of the last three lives in [cardputer-signer](https://github.com/socaseinpoint/cardputer-signer).

Every app has its own README with keys and details. Eight apps have never run on a real board, and their READMEs say so: Carve, Drones & Noise, Dungeon, Morse, Pager, Pomodoro, Study and Synth.

## Build

Install [PlatformIO Core](https://platformio.org/install/cli), then:

```sh
cd apps/cruise
pio run                # build
pio run -t upload      # build and flash over USB, replaces what is on the board
pio test -e native     # tests on your computer, for apps that have a test folder
```

Library versions are pinned in each `platformio.ini`.

For the browser version you need [Emscripten](https://emscripten.org/) (`brew install emscripten`):

```sh
web/build.sh cruise
python3 -m http.server -d web/dist      # then open http://localhost:8000/play/cruise/
```

CARVE plays a plain click track. To ride to your own music, see [its README](apps/carve/README.md).

## Launcher and signatures

The launcher only runs apps signed with the key it was built with. The private key of the published builds is not here, so an app you build yourself will not start from the published launcher. Two ways around it:

- flash your app directly with `pio run -t upload`
- make your own key with `tools/sign-app.sh keygen`, build the launcher with it and sign your apps. The steps are in [the launcher README](apps/launcher/README.md).

There is no secure boot and no flash encryption. The signature stops a broken or swapped file on the card, not a person holding your board.

## Folders

- `apps/` one PlatformIO project per app. The logic is in plain C++ headers, so it can be tested without a board.
- `lib/` volume, settings and "back to the launcher", shared by all apps
- `web/` the layer that runs the apps in a browser
- `site/` the catalog page and the web installer
- `tools/` signing, the launcher catalog, app pictures, getting recordings off the dictaphone

## License

MIT, see [LICENSE](LICENSE). Libraries keep their own licenses: [THIRD_PARTY.md](THIRD_PARTY.md).

Made by socaseinpoint. Not affiliated with M5Stack.
