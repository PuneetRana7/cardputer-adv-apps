# pomodoro

A focus timer for the Cardputer ADV: 25 minutes of work, 5 minutes of break, a 15-minute break after every 4th session. Everything is adjustable on the keyboard. It counts your sessions per day, week and task, keeps a day streak, exports CSV to the microSD card, and tells your computer (and the agents on it) when a session is done.

## Using it

| Control | Action |
| --- | --- |
| BtnA (side button), short press | start / pause |
| BtnA, hold 0.8 s | reset to a fresh focus session |
| typing (timer screen) | the task name, shown under the clock, saved with each finished session |
| Del | delete a character |
| Tab | timer / stats / settings |
| Opt | skip the current phase (not counted as a finished session) |

Phase changes play a soft two- or three-note sound (volume in settings; 0 = silent). The big clock is a light plate during focus and orange on dark during breaks.

**Settings** (`;` `.` choose, `,` `/` change): work, short break and long break minutes, how many sessions before the long break, auto-next (start the next phase by itself), stand-up check, volume, date, time, export. Changing a length restarts the current phase if the timer is stopped; a running phase is left alone.

**Stats screen**: sessions and minutes today, this week (last 7 days), the streak (consecutive days with at least one session; a day not started yet does not break it), a bar for each of the last 7 days, and the top tasks. Data is kept in NVS (60 days, 12 tasks) and survives power-off.

**Date and time.** Stats need a date. The board uses its RTC if it has one, otherwise the clock sent by the host tool (`pomodoro-log` does this on connect), otherwise what you type in Settings (DATE `YYYYMMDD`, TIME `HHMM`), otherwise the last time it saved. A `?` next to the streak means the date has not been confirmed since power-on. The clock is local time.

**Stand-up break (optional, off by default).** With `STAND CHECK` on, a break shows `STAND UP!` until the accelerometer sees real motion (picked up or carried, roughly three seconds), then `STOOD UP OK`. Until then it gives a soft reminder beep every 45 s. Stand-ups are counted per day in the CSV. Typing and desk vibration do not count.

## CSV on microSD

`Settings > EXPORT SD` (Enter) writes `/pomodoro/days.csv` (`date,sessions,minutes,stand_breaks`) and `/pomodoro/tasks.csv` (`task,sessions,minutes`). Each finished session is also appended to `/pomodoro/log.csv` (`date,time,task,minutes`) when a card is present. Task names are stored as plain ASCII; commas and quotes become spaces.

## Computer sync (BLE / USB serial)

When a work session finishes the board sends one JSON line over BLE (service `5e2b0c60-4f1a-4a8d-8c3e-2b7d9e1f6a01`, TX notify `...62`) and USB serial:

    {"event":"pomodoro_done","task":"write the report","min":25,"today":3}

Commands it accepts (one JSON per line, RX write `...61`):

    {"cmd":"time","now":1800000000,"tz":180}   set the clock (unix seconds, minutes east of UTC)
    {"cmd":"task","name":"write the report"}   set the task name
    {"cmd":"stats"}                            -> {"event":"stats","today":3,"min_today":75,"week":12,"streak":4}

Host example, `tools/pomodoro-log/pomodoro-log` (BLE needs `pip install bleak`, USB needs `pyserial`):

    tools/pomodoro-log/pomodoro-log listen                 # appends each session to ~/pomodoro.jsonl
    tools/pomodoro-log/pomodoro-log task "write the report"
    tools/pomodoro-log/pomodoro-log stats
    tools/pomodoro-log/pomodoro-log summary                # {"focus_min_today": 75, "sessions_today": 3}

An agent can read `summary` (or the JSONL file) to know how much focus time you have had today. Opening the USB serial port resets the board, so use BLE while a timer is running.

## Build and flash

You need [PlatformIO](https://platformio.org/).

    cd apps/pomodoro
    pio run
    pio run -t upload --upload-port /dev/cu.usbmodemXXXX
    pio test -e native       # timer, stand-up detector, statistics, CSV, JSON and date tests

Defaults (25/5/15/4, volume, SD folder, hold time) are in `src/config.h`.

## Limitations

- Prototype: not yet run on hardware. The RTC call, the IMU thresholds for the stand-up check and the SD pins (shared with the dictaphone app) are untested.
- While powered off the timer does not run, and a board without an RTC does not know how long it was off.
- BLE has no pairing or authentication: anyone in range can read events and set the task name.
