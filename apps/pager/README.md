# pager

Alerts from your computer, on your desk. Agents, CI jobs and scripts send a short JSON message; the Cardputer ADV shows the sender and title in big letters, plays a tune chosen by priority (or by sender), and keeps the last 20 messages.

## Message

    {"from":"ci","title":"Build failed","body":"tests/test_api.py: 3 failures","priority":"high","tune":"alert"}

- `priority`: `low | normal | high | urgent` (default `normal`). Picks the default tune.
- `tune` (optional): one of `chime ping drops rise knock tick done fanfare alert alarm`.
- `now` (unix) and `tz` (minutes east of UTC) are optional; `pager-send` always adds them so the board knows the time for quiet hours.
- The built-in font is ASCII only. Other characters are shown as `?`. Limits: sender 15, title 39, body 95 characters.

Tune choice order: the message's `tune`, then the tune assigned to that sender, then the priority default.

## Build and flash

You need [PlatformIO](https://platformio.org/).

    cd apps/pager
    pio run                                              # build
    pio run -t upload --upload-port /dev/cu.usbmodemXXXX # flash
    pio test -e native                                   # logic tests on the host

## Sending

**BLE** (works out of the box). Needs `pip install bleak`:

    tools/pager-send/pager-send --title "Build done" --body "all green" --priority normal --from ci

**Wi-Fi / HTTP.** The network is the launcher's (**s** Settings -> Wi-Fi, shared by all apps); `PG_WIFI_SSID`/`PG_WIFI_PASS` in `src/config.h` are only a fallback for a standalone flash. Set your own `PG_HTTP_TOKEN` in `src/config.h` and reflash. The HTTP server stays off while there is no network or the token is empty or `change-me`. The board shows its address on the empty screen.

    export PAGER_URL=http://192.168.1.50:8080 PAGER_TOKEN=your-token
    tools/pager-send/pager-send --title "Disk full" --priority urgent

    # or plain curl
    curl -X POST http://192.168.1.50:8080/pager -H 'X-Token: your-token' -d '{"title":"hi","priority":"low"}'

HTTP is plain (no TLS): use it on a trusted network only. `--via auto` uses HTTP when a URL is known, else BLE. The same JSON line also works over USB serial.

## On the device

| Key | Action |
| --- | --- |
| BtnA (side button) | mark the message read, jump to the oldest unread |
| `,` `/` | previous (newer) / next (older) message |
| `;` `.` | scroll the body |
| `P` or Enter | play this message's tune |
| `T` | cycle the tune for this message's sender (after the last tune: back to the priority default) |
| `M` or `` ` `` | settings |

Settings (`;` `.` choose, `,` `/` change, Enter previews): volume, default tune for each priority (changing it plays it), quiet hours on/off, from-hour and to-hour (a range like 22 to 7 wraps over midnight; **urgent messages still sound**), and screen flash. The flash is the vibration substitute: a new message flashes the screen. While an urgent message is unread, its tune repeats every `PG_URGENT_REPEAT_S` seconds. Quiet hours need the clock, which comes from the `now` field of the first message after boot. Settings and the message log are kept in NVS and survive power-off.

## Claude Code hook

`tools/pager-send/claude-hook.sh` reads the hook JSON from stdin and pages you. Add to `~/.claude/settings.json`:

    {
      "hooks": {
        "Notification": [{"hooks": [{"type": "command",
          "command": "/path/to/apps/pager/tools/pager-send/claude-hook.sh high 'Claude needs you'"}]}],
        "Stop": [{"hooks": [{"type": "command",
          "command": "/path/to/apps/pager/tools/pager-send/claude-hook.sh normal 'Claude finished'"}]}]
      }
    }

Put `PAGER_URL` and `PAGER_TOKEN` in your shell profile to use Wi-Fi, otherwise it goes over BLE. The script never fails the hook, even if the board is unreachable.

## Limitations

- No authentication on BLE: anyone in radio range can send you a message. The HTTP endpoint needs the token (sent in clear text).
- The log holds 20 messages; older ones are dropped.
- Prototype: not yet run on hardware.
