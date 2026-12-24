# deathclock: a countdown you have to keep resetting

A third firmware for the M5 Cardputer ADV: a countdown clock built on the same mechanism as [deadhand](../deadhand/README.md). A big green `60:00` counts down. To reset it you type a sequence of numbers on the keyboard and press Enter. A correct entry signs a pulse (ed25519, [signcheck](https://github.com/socaseinpoint/cardputer-signer/blob/main/signcheck/FORMAT.md) v1, `kind=pulse`, rising `ctr`, identical to deadhand) and the clock starts over. A wrong entry just clears the line: no pulse.

Because the key lives on the device and only a correct physical entry uses it, the watched process cannot extend its own leash.

## What the device does

- Big mono green CRT-style clock `MM:SS` (default `60:00`), an input line, a thin progress bar.
- Type the numbers separated by spaces (`3 9 14 20 27 35`) and press Enter. Backspace deletes, the Esc key (`` ` ``) clears. Wrong order, missing or extra numbers: `ERROR`, line cleared.
- Last 4 minutes: `WARNING`, one beep every 20 s. Last minute: continuous two-tone siren and an inverted blinking clock.
- At `00:00`: a screen of drawn glyphs (generated strokes, not a font) and `TIME IS UP`. The host side (`deadhand run`) stops the watched process after silence plus grace, as usual. Typing the sequence still works afterwards and signs a pulse.
- Side button (BtnA) = mute toggle. It never signs anything.
- The clock runs from boot, also without a host. Without a host the device cannot sign (no time), so a correct entry only restarts the clock and shows `NO HOST`.
- BLE and USB serial, same JSON line protocol as deadhand.

## Build and flash

You need [PlatformIO](https://platformio.org/).

    cd apps/deathclock
    pio run                                              # build only
    pio run -t upload --upload-port /dev/cu.usbmodemXXXX # flash

This replaces the firmware on the board. The key has its own NVS namespace (`deathclock`) and is separate from `signer` and `deadhand` keys; trust it on the host with `deadhand pair --source usb`.

Opening the serial port resets the board; holding the side button during a reset enters the ROM bootloader.

## Your own interval and sequence

Edit `src/config.h`, rebuild, flash:

| Setting | Meaning |
| --- | --- |
| `DC_INTERVAL_S` | clock length in seconds (default 3600 = 60 min); used until a host connects |
| `DC_SEQUENCE` | numbers to type, e.g. `{3, 9, 14, 20, 27, 35}` |
| `DC_SHOW_HINT` | show the sequence under the input line (set `false` to hide it) |
| `DC_BEEP_BEGIN_S`, `DC_BEEP_PERIOD_S` | when the periodic beeps start, and their period |
| `DC_SIREN_BEGIN_S` | when the siren starts |
| `DC_SOUND`, `DC_VOLUME`, `DC_BRIGHTNESS` | sound on/off, volume, brightness |

## Use with deadhand

The host tool (`tools/deadhand` in [cardputer-signer](https://github.com/socaseinpoint/cardputer-signer)) is unchanged. Give it the same interval the clock uses; the host sends it to the device in `hello`, and the device signs it into every pulse:

    tools/deadhand/deadhand run --interval 60m --grace 5m -- ./overnight.sh
    tools/deadhand/deadhand hook ...

If you change the interval on the host, the device follows it automatically (the `config.h` value is only the standalone default).

## Tests

The input and timer logic is in `src/dc_logic.h` (no Arduino dependencies) and is tested on the host:

    pio test -e native

Covers sequence matching (right, wrong order, too short or long, leading zeros, extra spaces, backspace), the timer phases (run, warning, siren, zero), beep schedule and clock formatting.

## Limitations

Prototype, same as deadhand: the secret key sits in plain ESP32 NVS, no flash encryption or secure boot. The sequence is typed on a keyboard, so it is a deliberate ritual rather than a secret; the protection is that only the device can sign.
