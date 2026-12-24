# morse

Morse chat on the Cardputer ADV. Two boards talk over ESP-NOW with no router, or one board talks to a phone or computer over BLE. Type text (it is sent as morse sound and as text) or key it by hand with the side button.

## Links

**ESP-NOW (two boards).** Flash both boards, set the same 4-digit pair code on both (menu, `PAIR CODE`; default `1234`). They broadcast on Wi-Fi channel `MC_ESPNOW_CHANNEL` (1) and ignore frames with a different code. Range is typically tens of metres. This is a pairing filter, not encryption: frames are readable by anyone listening.

**BLE terminal (board and phone/computer).** Choose `LINK = BLE NUS` in the menu. The board advertises as `Cardputer-morse` with the Nordic UART service, so any BLE terminal works (nRF Connect, Serial Bluetooth Terminal, LightBlue, a `bleak` script):

- What the terminal writes to the RX characteristic is played as morse and shown on the board.
- What you send on the board (Enter) is notified to the terminal as a text line.

Service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, RX (write) `6E400002-...`, TX (notify) `6E400003-...`.

## Using it

| Key | Action |
| --- | --- |
| letters, digits, punctuation | compose text (TEXT mode) |
| Enter | send the line (plays it as sidetone too) |
| Del | delete a character |
| Tab | switch TEXT / KEY input |
| BtnA (KEY mode) | the morse key: short press = dot, long press = dash |
| `` ` `` | menu |

Menu (`;` `.` choose, `,` `/` change): WPM 5..40, tone 300..1500 Hz, volume, link (ESP-NOW / BLE), pair code (change with `,` `/` or type digits), input mode. Settings are kept in NVS.

Keying: the decoder measures your presses. A press shorter than two dot lengths is a dot, longer is a dash; a silence over two dot lengths ends the letter, over five adds a space. It adapts its dot length as you send, so set WPM near your real speed (it copes with roughly 30% slower to 60% faster than the setting). Decoded letters go to the compose line; press Enter to send. Unknown patterns show as `?`.

Receiving: the incoming text plays as sound at your WPM, a ticker shows the dots and dashes as they sound, and the decoded text appears below it. Characters with no morse code are skipped. Frames are sent twice and de-duplicated.

## Build and flash

You need [PlatformIO](https://platformio.org/).

    cd apps/morse
    pio run
    pio run -t upload --upload-port /dev/cu.usbmodemXXXX
    pio test -e native      # codec, key decoder and framing tests on the host

Defaults (WPM, tone, volume, pair code, channel) are in `src/config.h`.

## Limitations

- Prototype: not yet run on hardware. ESP-NOW and BLE are both started at boot; if coexistence is flaky on your board, tell me and one of them will be made switchable at boot.
- Text goes over the air as typed, not as key timing, so the other side hears clean morse at its own speed rather than your fist.
- ESP-NOW frames are not encrypted. Maximum message length 100 characters.
