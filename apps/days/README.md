# days

"How long without ..." and "how long until ..." counters for the M5Stack Cardputer ADV. Several counters, each with a name, an icon and a date picked on a spinning drum selector.

* **Since a date**: days, hours, minutes and seconds tick in big digits, plus years/months/days, the next milestone and your best run. Milestones (1, 7, 14, 30, 60, 90, 100, 180, 365, 500, 730, 1000 days, then every year) get a confetti screen and a short melody.
* **Until a date**: the same screen counts down; on the day it celebrates and then shows "days ago".
* **Date selector**: three drums (day, month, year) like an old alarm clock. Spin with the arrow keys (`;` `.`), tilt the plate left/right (IMU) for continuous scrolling, with detent clicks, inertia and a snap to the nearest value. The day drum follows the month length (including 29 February).
* **Starting over** is deliberately hard to do by accident and gentle: hold BtnA for 1.5 s on the counter, then confirm with Enter. The screen says it is okay, and your best streak is kept.
* Counters (up to 8) and settings live in NVS. The clock comes from the RTC, from NTP over Wi-Fi (optional) or is typed by hand.

## Controls

| Where | Key | Action |
| --- | --- | --- |
| List | `;` `.` | select |
| | Enter | open |
| | `n` | new counter: name (Tab suggests "NO ALCOHOL", "NO SUGAR", "NO SMOKING"), icon, since/until, date |
| | `x`, then `y` | delete |
| | `t` | set the clock from NTP (uses the launcher's Wi-Fi, Settings -> Wi-Fi; or one saved with `w`) |
| | `w` | type Wi-Fi name and password: saved as the shared network for all apps (NVS `launcher`) |
| | `z` | time zone: a city name from the built-in table (e.g. `BERLIN`) or a POSIX TZ string |
| | `m` | set the clock by hand: `YYYY-MM-DD HH:MM` (local time) |
| Counter | `,` `/` | previous / next counter |
| | hold BtnA | start over (asks first) |
| | `` ` `` or Del | back |
| Drum | `,` `/` | choose a drum |
| | `;` `.` | spin |
| | tilt | scroll the chosen drum |
| | `i` | flip the tilt direction (saved) |
| | Enter or BtnA | done |

Elapsed time is computed on local wall-clock time; across a daylight-saving change the seconds counter does not jump, but "hours" can differ by one from a strict elapsed-time count.

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # host tests
```

Logic is in `lib/dayslogic/` (`days_logic.h`: spans, calendar differences, milestones, counter format, drum physics, tilt mapping; `civil.h`: calendar; `tz_logic.h`: time zones, copied from `apps/worldclock`). The tests cover 29 February, year/month/day differences, milestone sequences, the drum (inertia, clicks, clamping, wrapping) and counter parsing.
