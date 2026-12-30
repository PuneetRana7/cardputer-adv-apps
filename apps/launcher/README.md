# launcher

App launcher for the M5Stack Cardputer ADV. It is flashed **once** into the `factory` partition through the web installer.
The apps live on the microSD card; the launcher checks their signature, copies the chosen one into `ota_0` and restarts into it.
There is also an updater (Wi-Fi, catalog, download to the card). Only apps signed with the key built into the launcher are started.

## On the card

```
/apps/<id>.bin    firmware built by pio (any app of this repo)
/apps/<id>.sig    Ed25519 signature, 64 bytes
/apps/<id>.json   manifest: id, name{ru,en}, desc{ru,en}, version, size, sha256
```

`tools/sign-app.sh sign app.bin --id coinflip --version 1.0.0 --name-ru "Монетка" --name-en "Coin flip" --desc-ru ".." --desc-en ".." --out dir`
writes `dir/coinflip.bin`, `.sig` and `.json` (copy them to `/apps` or upload them next to the catalog). It prints the `sig` hex for the catalog entry.

## Menu

* **; .** move, **Enter** (or BtnA) start the selected app, **u** updater, **s** settings, **l** language RU/EN (saved in NVS `launcher`).
* Each row shows the name and version; below it the description, "signed" and the size. A red `!` marks an app that would be refused
  (no `.sig`, no manifest, no `.bin`). Enter on it shows why.
* Start: hash of the `.bin` (progress bar) -> signature check -> only then `ota_0` is written (hashed again while writing, so a card that
  changes under us is noticed) -> `esp_ota_end` checks the image -> boot partition = `ota_0` -> restart.
* Refusals say it plainly: *unsigned app: no .sig*, *signature is wrong: file changed or signed with another key*, *no manifest*,
  *size differs from the manifest*, *does not fit the partition*, *not a valid ESP32 image*.
* Volume Fn+"-" / Fn+"=" is the shared one (`lib/shared_volume`); the launcher does not use those keys.

## Settings (key **s**)

Shared by every app (`lib/shared_settings`, `lib/shared_volume`); **; .** move, **, /** change, **`** back.

* **Volume** 0..10: the shared level (same as Fn+-/Fn+= anywhere), clicks quietly at the new level.
* **Microphone** 0..10 (x0.5 .. x6 of the old gain, default x2.5): dictaphone, tuner, sleep-noise apply it when the mic starts.
* **Wi-Fi**: **Enter** scans, pick a network, type the password; it is joined once to check it and saved (NVS `launcher` `ssid`/`pass`,
  the same store the updater uses). Apps that need Wi-Fi (worldclock, days, dictaphone, sleep-noise, pager) use it without asking. **Del** forgets it.
* **Language** RU/EN.
* **Launcher**: the running version, or *1.1.0 > 1.2.0* when the catalog has a newer one; **Enter** joins Wi-Fi and opens the update (see Self-update).

## Updater (key **u**)

1. Wi-Fi: saved network is joined automatically (NVS `launcher`: `ssid`, `pass`). Otherwise: scan, pick a network (**; .**, Enter),
   type the password (**Tab** shows it, **Del** erases, **BtnA** cancels). **r** rescans, **w** in the catalog forgets the network.
2. Catalog `https://glintparty.com/cardputer/launcher/catalog.json` is loaded and compared with the card: **NEW**, **UPDATE** (newer version, or the
   same version with another sha256), *current*. A catalog older than the card is never offered (no rollback). The header counts updates.
3. **Categories**: the catalog opens as a list of categories with counts (*N new*, *N upd*, total); below it what the
   selected one contains, its download size and the free space on the card. **; .** move, **Enter** opens a category, **`** leaves.
4. **Apps of a category**: name, version, status *new* / *update* / *installed*; below it the description and the version on the card.
   **; .** move, **, /** previous / next category, **Enter** opens the app card, **`** back to the categories.
5. **App card**: name, version, description, category, size, status (*update 1.0.0 > 1.1.0*). **Enter** installs or updates it,
   **; .** browse the category, **`** back.
6. **c** installs the whole category (selected one in the list, open one inside it), **a** installs everything. First a confirmation:
   how many (new / updates), how many are skipped because they are already installed in the same version, download size, the space the
   queue needs at its worst moment (each file is downloaded next to the old one, FAT clusters counted) and the free space. If the card is
   too small it says so **before** anything starts and Enter does nothing. **Enter** starts: one app after another, two bars (this file and
   *Total: N of M*), counters done / errors / skipped. A failed app (HTTP, size, SHA-256, signature, card) is noted and the queue goes on.
   **`** (or BtnA) during the queue stops it after the current app. At the end a summary: installed, skipped, errors with the reason per app,
   not started (if stopped).
7. Each download, single or queued, goes to `/apps/.dl-<id>.bin`; size, SHA-256 and signature are checked **before** it gets its real
   name, `.sig` and `.json` are written last. Any mismatch deletes it.

Catalog format (`schema` 1; `url` optional, must be https, default `https://glintparty.com/cardputer/launcher/apps/<id>.bin`):

```json
{"schema":1,"apps":[{"id":"coinflip","name":{"ru":"Монетка","en":"Coin flip"},"desc":{"ru":"..","en":".."},
  "version":"1.0.0","size":612000,"sha256":"<64 hex>","sig":"<128 hex>","url":"https://glintparty.com/cardputer/launcher/apps/coinflip.bin",
  "cat":"luck"}],
 "categories":[{"id":"games","name":{"ru":"Игры","en":"Games"}},{"id":"luck","name":{"ru":"Азарт и случай","en":"Luck & chance"}}]}
```

`cat` and `categories` are optional and not signed (they only sort the list). `categories` gives the order and the names; an id
missing there uses the name built into the launcher (`src/install.h`: games, luck, learn, music, time, tools, other); an app without
`cat` goes to *Other*. Older launchers ignore both fields. `tools/build-catalog.sh` sets them (column 6 of `META`, list `CATS`).

TLS is used without certificate pinning (`setInsecure`): what is installed is protected by the Ed25519 signature, not by the connection.
A man in the middle can only hide updates or replay an older signed file that is not newer than what is on the card (never offered).

## Self-update

The launcher updates itself over Wi-Fi; the web installer is needed only once. Its version is `LAUNCHER_VERSION` in `src/launcher_version.h`.

* **Offer.** The catalog may carry a top-level entry (older launchers ignore it):
  `"launcher":{"version":"1.2.0","size":1236096,"sha256":"<64 hex>","sig":"<128 hex>","url":"https://glintparty.com/cardputer/launcher/launcher.bin"}`.
  Only a strictly newer version is offered: the top row of the catalog (**Update launcher 1.1.0 > 1.2.0**) and the **Launcher** row in
  Settings (Enter joins Wi-Fi, loads the catalog and opens the update). A confirmation screen says what happens; **Enter** starts.
* **Image and signature.** `launcher.bin` is the launcher's app image (`firmware.bin`, magic `0xE9`), not `launcher-factory.bin` (bootloader +
  table). The signature covers `cardputer-launcher-v1\n<version>\n<size>\n<sha256>\n` with the same key as the apps: another domain, so an app
  signature can never pass as a launcher one and back. `tools/build-catalog.sh` adds the entry and writes `<out>/launcher.bin` + `.sig`
  (`--no-launcher` skips it); by hand: `tools/sign-app.sh sign-launcher firmware.bin 1.2.0 <dir>`, `check-launcher`.
* **How it is written** (`src/selfupdate.h`; nothing in the bootloader or the partition table changes):
  1. factory (old launcher): the image is streamed into `ota_0` (hashed while writing), read back, SHA-256 and signature checked. Then a job
     goes to NVS (`lupd`/`job`: COPY, size, sha256, sig, version) and `otadata` is pointed at `ota_0`. Restart.
  2. `ota_0` (the new image) starts as the **copier**, only with a COPY job whose sha256 + signature match `ota_0` itself. It erases factory, copies
     `ota_0` into it with the first 4 KB (image magic) written last, reads factory back and compares the sha256, sets the job to DONE and erases
     `otadata`. Restart.
  3. factory (new launcher) shows *The launcher was updated to 1.2.0* once and clears the job.
* **Interruptions.** Wi-Fi lost, bad SHA-256 or signature: nothing was armed, the old launcher keeps running (the app last started from `ota_0`
  is gone, it is copied again from the card on its next start). Power lost in step 1: `otadata` is still blank, the old factory boots
  (a job written without `otadata` is resumed by factory, at most 3 times). Power lost in step 2: `otadata` points at `ota_0`, which holds the
  complete signed image, so the copier starts over; a half-written factory has no magic and can never boot, and even with a lost `otadata`
  the ESP-IDF bootloader falls back to `ota_0`. A new image that keeps failing before it has touched factory gives up after 3 boots and
  hands the board back to the old factory; once factory is erased it never gives up. Arduino marks the copier valid at start
  (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` in the core), so rollback does not interfere.
* **Not the copier.** An app in `ota_0` never runs this code. A launcher image in `ota_0` without a matching job (wrong sha256 or signature,
  no job, a finished job) only erases `otadata` and restarts into factory. The factory drops any job that no longer matches `ota_0`.
* `test_selfupdate` runs the whole thing on a simulated board (NOR flash, `otadata`, NVS, the bootloader's partition choice) and cuts the
  power after every flash/NVS operation, once and twice in a row: every boot is a launcher, and the end state is the old or the new
  launcher, never a broken one.

## Signature

* Ed25519 ([Monocypher](https://monocypher.org), vendored in `lib/monocypher`, BSD-2/CC0). The public key is in `src/pubkey.h`.
* The file is too big to keep in RAM, so the signature covers a short text: `cardputer-app-v1\n<id>\n<version>\n<size>\n<sha256 of the .bin>\n`.
  One changed byte in the `.bin`, another id/version/size, an unsigned file, a 63-byte `.sig` or another key are all refused (tests below).
* **The key is a TEST key.** The private seed is not in this repository. The tools look for
  `signing-seed.hex` (mode 600) and `signing-pub.hex` in `$LAUNCHER_KEYS`, by default `~/.cardputer-launcher-keys`. A launcher you build with your own key
  accepts only apps signed with that key.
  New key: `tools/sign-app.sh keygen <dir>`, then `tools/sign-app.sh pubheader > src/pubkey.h` and rebuild. No eFuse, no secure boot.

## Partitions (8 MB flash, `partitions.csv`)

| name | type | offset | size | what |
| --- | --- | --- | --- | --- |
| nvs | data | 0x9000 | 20 KB | settings of all firmwares (`vol`, `launcher`, each app's own namespace); same place as the Arduino default, so it survives the switch |
| otadata | data | 0xe000 | 8 KB | which app boots; blank = factory |
| factory | app | 0x10000 | 1.5 MB | the launcher (now 1.18 MB, 78.6 %) |
| ota_0 | app | 0x190000 | 3.5 MB | the running app (the biggest app, carve, is about 1.6 MB) |
| spiffs | data | 0x510000 | 2.9 MB | free |

Total 0x800000. There is no ota_1: the launcher overwrites ota_0 on every start (a few seconds for 1 MB).

## Installing the launcher

`pio run`, then `tools/pack-installer.sh` -> `release/launcher-factory.bin` (bootloader + partition table + boot_app0 + launcher, offset 0) and
`release/manifest.json` for the web installer. NVS is not erased. **Do not use `pio run -t upload` on a board you care about before reading this:
it writes the new partition table.** The first flash must be done by the installer (or esptool at offset 0), once.

## How to return to the launcher

The launcher always boots from `factory`. Starting an app points `otadata` at `ota_0`, and the app **un-points it again on its first
line**, so that any next reset goes back to the launcher:

* hold **BtnA (G0) for 1.5 s** inside the app (`launcher::poll()`; the Esc key always stays the app's), or
* use the power switch / reset / a crash / the watchdog: all of them boot the launcher.

## What apps do (done)

Shared component `lib/launcher_return/launcher_return.h` (next to `lib/shared_volume`). Every app except launcher, deadhand and deathclock has it (signer has its own 3 s hold, see its README):

1. `platformio.ini`: `-I${PROJECT_DIR}/../../lib/launcher_return` in `build_flags`. Nothing else changes: the same `firmware.bin` runs standalone
   (web installer, offset 0) and from `ota_0` under the launcher (the image does not depend on the partition offset); the app's own partition
   table is not used on a board that already has the launcher table.
2. `main.cpp`: `#include <launcher_return.h>`, `launcher::armReturn();` right after `M5Cardputer.begin(...)`, `launcher::poll();` in `loop()`.
   `armReturn()` erases `otadata` and does nothing when there is no factory partition, so a standalone firmware is unaffected.
3. A short press of BtnA stays free for the app; only a 1.5 s hold leaves it. Apps that already use a long BtnA press (`days`, `sleep-noise`, `morse`)
   use `launcher::poll(3000)` (3 s) so their own gesture still works; `pomodoro` resets its timer at 0.8 s, and leaves at 1.5 s.
4. Do not flash an app over USB to `0x10000` on a board with the launcher: that is the factory partition. Use the launcher (SD card), or offset `0x190000`.
5. `tools/build-catalog.sh` (repo root) builds, signs with the TEST key and writes `catalog.json` + `apps/<id>.{bin,sig,json}` (SD layout).
   `pio test -e native` includes `test_catalog_dir`, which checks that catalog against the key built into the launcher.

## Build and test

```sh
pio run                       # firmware (never `pio run -t upload` from scripts)
pio test -e native            # signature, catalog, versions, categories + install queue, UI walks, self-update with power cuts
tools/screens/render.sh out.png 12   # PNG of sample screens (needs Google Chrome)
tools/pack-installer.sh       # merged image for the web installer
```
