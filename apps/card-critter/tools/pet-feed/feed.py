#!/usr/bin/env python3
"""Send task events to the Card Critter app.

Events are one JSON object per line, e.g. {"event":"task_done","title":"Write docs"}.
Valid events: task_done, overdue, blocked.

Examples:
  feed.py serial --port /dev/ttyACM0 task_done --title "Write docs"
  feed.py ble overdue                       # needs: pip install bleak
  feed.py serial --port /dev/ttyACM0 --stdin < events.jsonl
  feed.py serial --dry-run task_done        # print the line only
"""
import argparse
import asyncio
import json
import sys

EVENTS = ("task_done", "overdue", "blocked")
NUS_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"


def build_line(event, title=None, extra=None):
    """Return the newline-terminated JSON line for an event."""
    if event not in EVENTS:
        raise ValueError(f"unknown event {event!r}, expected one of {EVENTS}")
    obj = {"event": event}
    if title:
        obj["title"] = title
    if extra:
        obj.update(extra)
    return json.dumps(obj, separators=(",", ":")) + "\n"


def send_serial(port, lines, baud=115200):
    import serial  # pip install pyserial

    with serial.Serial(port, baud, timeout=1) as s:
        for ln in lines:
            s.write(ln.encode())
            s.flush()


async def send_ble(lines, name="cardputer-agent-pet", timeout=20.0):
    from bleak import BleakClient, BleakScanner  # pip install bleak

    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: NUS_SERVICE in (ad.service_uuids or []) or d.name == name, timeout=timeout
    )
    if dev is None:
        raise SystemExit("device not found; is the app running?")
    async with BleakClient(dev) as c:
        for ln in lines:
            data = ln.encode()
            for i in range(0, len(data), 20):  # stay within the default MTU
                await c.write_gatt_char(NUS_RX, data[i : i + 20], response=False)
            await asyncio.sleep(0.1)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("transport", choices=("serial", "ble"))
    ap.add_argument("event", nargs="?", choices=EVENTS)
    ap.add_argument("--title", help="optional free text shown nowhere, kept for logs")
    ap.add_argument("--port", help="serial port, e.g. /dev/ttyACM0 or COM5")
    ap.add_argument("--stdin", action="store_true", help="forward JSON lines from stdin as they are")
    ap.add_argument("--dry-run", action="store_true", help="print lines instead of sending")
    a = ap.parse_args(argv)

    if a.stdin:
        lines = [ln if ln.endswith("\n") else ln + "\n" for ln in sys.stdin if ln.strip()]
    elif a.event:
        lines = [build_line(a.event, a.title)]
    else:
        ap.error("give an event or --stdin")

    if a.dry_run:
        sys.stdout.write("".join(lines))
        return 0
    if a.transport == "serial":
        if not a.port:
            ap.error("--port is required for serial")
        send_serial(a.port, lines)
    else:
        asyncio.run(send_ble(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
