# sleep-noise

Night noise monitor for the M5Stack Cardputer ADV. It listens with the built-in microphone, logs the sound level to a CSV on the microSD card, flags snoring and loud events with simple heuristics, and shows a summary in the morning. **Audio is never recorded**, only levels. This is not a medical device.

## How it works

* Level: RMS of every 100 ms of 16 kHz audio, in dBFS. Averaged (power mean) and peak-held over a logging interval (5, 10, 30 or 60 s) and written as one CSV row.
* Snoring: a noise floor follows the quiet level. A burst is 0.2 to 3 s at 8 dB or more over the floor. Bursts whose starts are 0.5 to 5 s apart (an envelope repetition of 0.2 to 2 Hz) and roughly regular, three or more in a row, make one snore episode.
* Loud event: a burst at least 22 dB over the floor and louder than -35 dBFS that is not part of a snore episode (door, cough, alarm). One event per 10 s at most.
* Night screen: almost black (backlight at minimum, one dim mark that moves every minute). Press any key to light it for 8 s.

## Controls

| Where | Key | Action |
| --- | --- | --- |
| Start screen | BtnA | start the night |
| | `i` | logging interval 5 / 10 / 30 / 60 s |
| | `l` | list of past nights |
| | `w` | export mode (see below) |
| | `t` | set the clock from NTP (optional) |
| Night | any key | wake the screen for 8 s |
| | hold BtnA 2 s | stop and show the summary |
| Summary | Enter or BtnA | back |
| List | `;` `.` / Enter / `` ` `` | select / open / back |

The summary shows the peak dBFS, snore episodes, loud events, duration, minutes of snoring and a chart (grey bars = average level, orange = snoring, orange tick = loud event).

## CSV

`/sleep/night_<timestamp>.csv` (or `night_0001.csv` when the clock is unknown):

```
t_s,clock,avg_dbfs,peak_dbfs,snoring,loud,episodes
10,22:31:07,-52.3,-41.0,0,0,0
```

`snoring` is 1 if a snore episode was active in the row, `loud` and `episodes` count events reported in the row (an episode is reported a few seconds after it ends).

## Export

Take the card out, or press `w`: the device becomes a Wi-Fi access point (`sleepnoise-xxxx`, random password shown on screen). Open `http://192.168.4.1/` for a list of nights, `/files` for plain text, `/f?n=<name>.csv` to download.

## Optional clock sync

The Wi-Fi network is the one set in the launcher (**s** Settings -> Wi-Fi, shared by all apps). Without the launcher, or to set the time zone,
create `/sleep-noise.cfg` on the card (`ssid`/`pass` are used only when the launcher has no network saved):

```
ssid=MyNetwork
pass=MyPassword
tz=CET-1CEST,M3.5.0,M10.5.0/3
```

Press `t` on the start screen. Wi-Fi is used only for this and for export mode.

Microphone gain: launcher **s** Settings -> Microphone (default 2.5x the old fixed gain). Loud-event detection is mostly relative to the noise floor, so a higher gain mainly lets quieter sounds through; dBFS values in the CSV shift by the gain (+8 dB at the default).

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # host tests of the detector on synthetic nights
```

Detector and level code: `lib/sleepdsp/sleep_dsp.h`. Thresholds (8 / 22 dB, 0.5 to 5 s) are public fields of `Detector`; tune them for your room. Place the device a meter or two from the bed, not under the pillow.
