# dino

An endless runner for the M5Stack Cardputer ADV, in the spirit of the browser dinosaur.
Jump over cacti, dodge pterodactyls (they appear after score 150), speed keeps climbing.
Rendering goes through a full-screen `M5Canvas` sprite, so there is no flicker.

## Controls

| Action | Input |
| --- | --- |
| Jump / start / restart | side button **BtnA** or **Space** |
| Duck | tilt the board forward (IMU), or hold **.** or **s** |
| Mute / unmute | **m** (title and game-over screens) |
| Toggle BLE score notify | **b** (title and game-over screens) |

The high score is kept in NVS (namespace `dino`, key `hi`), as are the sound and BLE settings.
If ducking by tilt triggers the wrong way on your board, build with `-DTILT_SIGN=-1`.

## Sending the score out

On game over the app prints one line of JSON on USB serial:

```
{"app":"dino","score":123}
```

With BLE enabled (key **b**) the same line is sent as a notification on characteristic
`7a3c0b11-2f5e-4c0b-9d6a-1b8e5f3a9c01` of service `7a3c0b10-2f5e-4c0b-9d6a-1b8e5f3a9c01`
(device name `cardputer-dino`). See [tools/send-score.md](tools/send-score.md) for a host-side
example. Nothing is sent anywhere by the firmware itself.

## Build

```sh
pio run                 # build
pio run -t upload       # flash
pio test -e native      # host unit tests for dino_logic.h
```

Game rules live in `src/dino_logic.h` (no Arduino dependencies); `src/main.cpp` does only
input, drawing, sound and storage.
