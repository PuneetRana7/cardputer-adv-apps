# dictaphone

Offline voice recorder for the M5Stack Cardputer ADV. Records the built-in microphone to **WAV, 16 kHz, mono, 16-bit** on the microSD card. No cloud, no radio unless you ask for it.

## Controls

| Key | Action |
| --- | --- |
| BtnA | start / stop recording (the header is finalised on stop) |
| `;` / `.` (up / down) | select a recording |
| Enter | play / stop |
| `-` / `=` | volume while playing |
| `d` then `y` | delete the selected recording (any other key cancels) |
| `w` | "send" mode: the device becomes a Wi-Fi access point and serves the files read-only |
| `t` | set the clock from NTP over Wi-Fi (optional, see below) |

Files are stored in `/rec` on the card. The name is the timestamp (`20261013_142530.wav`) if the clock is known, otherwise a counter kept in NVS (`rec_0042.wav`). The clock comes from the RTC if the board has one, or from `t` (NTP).

## Getting the files out

* Take the card out and read it on a computer, or
* press `w`: join the Wi-Fi network shown on the screen (`dictaphone-xxxx`, the password is random for each session) and open `http://192.168.4.1/`. Endpoints: `/files` (plain list `name size`), `/f?n=<name>` (download). The host helper `tools/dictaphone-pull` automates this and includes a whisper.cpp transcription example.

## Optional clock sync

The Wi-Fi network is the one set in the launcher (**s** Settings -> Wi-Fi, shared by all apps). Without the launcher, or to set the time zone,
create `/dictaphone.cfg` on the card (`ssid`/`pass` are used only when the launcher has no network saved):

```
ssid=MyNetwork
pass=MyPassword
tz=CET-1CEST,M3.5.0,M10.5.0/3
```

`tz` is a POSIX TZ string (default `UTC0`). Press `t`: the device joins the network, gets the time over NTP, stores it in the RTC if present and switches Wi-Fi off. Without a network the app never touches Wi-Fi except in send mode.

Recording gain: launcher **s** Settings -> Microphone (0..10, default 6 = 2.5x the old fixed gain; 2 = the old level), applied each time recording starts.

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # host tests (WAV header, helpers)
```

The WAV helpers are in `lib/dictdsp/dict_wav.h`. Recording uses 256 ms chunks so a slow SD write does not drop audio.
