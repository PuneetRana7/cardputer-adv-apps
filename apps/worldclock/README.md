# worldclock

World clock for the M5Stack Cardputer ADV: 4 to 6 cities at once with automatic daylight saving, a day/night icon, the difference from your home city and a call planner.

* Built-in table of 50 cities with POSIX TZ rules (daylight-saving transitions included, both hemispheres). Add your own city from the keyboard: type a name from the table (`LIS` is enough) or `NAME=TZSTRING`, for example `LAGOS=WAT-1` or `X=CET-1CEST,M3.5.0,M10.5.0/3`.
* Each row: sun or moon icon, city, local time, difference from the home row (`+5H30`), `DST` when summer time is active, `+1D` / `-1D` when the date differs from home.
* **Call planner** (`p`): turn the hour and every row shows what time it will be there. Orange = working hours (9:00 to 18:59), grey = night.
* Time: the RTC, NTP over Wi-Fi (optional) or typed by hand. The display never needs Wi-Fi once the time is set.
* The city list and home city are kept in NVS. Wi-Fi is the launcher's shared network (Settings -> Wi-Fi); `w` types one here and saves it as the shared network.

## Controls

| Key | Action |
| --- | --- |
| `;` `.` | select a row |
| `a` | add a city (max 6) |
| `x` | remove the selected city |
| `o` | make the selected city home |
| `p` | call planner. `,` `/` = -/+30 min, `;` `.` = +/-1 h, Enter = back to now |
| `t` | set the time from NTP |
| `w` | type Wi-Fi name and password (saved as the shared network for all apps) |
| `m` | set the time by hand: `YYYY-MM-DD HH:MM` in the home city's local time |
| Tab | help |

## Build

```sh
pio run                    # firmware, env cardputer-adv
pio run -t upload          # flash over USB
pio test -e native         # host tests
```

Logic: `lib/tzlogic/tz_logic.h` (TZ parser, DST rules, city table) and `civil.h` (calendar). Supported TZ syntax: `STD offset [DST [offset] ,Mm.w.d[/time] ,Mm.w.d[/time]]`, quoted names such as `<-03>3`, rule times like `/24`. The `Jn` and `n` day rules are not supported.

The tests compare the code with Python's `zoneinfo` (tzdata): 248 instants over 10 zones, including every 2024 to 2027 transition at one second before and at the switch.

Note on Sao Paulo: Brazil abolished daylight saving in 2019, so the city is a fixed UTC-3 and has no transition. The southern-hemisphere logic is exercised by Sydney and Santiago.
