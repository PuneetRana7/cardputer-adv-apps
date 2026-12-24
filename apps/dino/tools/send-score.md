# Receiving the score on a host

The firmware emits a single line per game over:

```
{"app":"dino","score":N}
```

It is available on two channels. The firmware never contacts any network service; what the host does
with the line (post it to chat, append it to a file) is up to you.

## USB serial

```python
# pip install pyserial
import json, serial
with serial.Serial("/dev/ttyACM0", 115200, timeout=1) as port:   # adjust the port name
    while True:
        line = port.readline().decode(errors="ignore").strip()
        if line.startswith("{") and '"app":"dino"' in line:
            print("score:", json.loads(line)["score"])
```

## BLE

Enable BLE on the title screen with key **b**. Then:

```python
# pip install bleak
import asyncio, json
from bleak import BleakScanner, BleakClient

SVC = "7a3c0b10-2f5e-4c0b-9d6a-1b8e5f3a9c01"
TX  = "7a3c0b11-2f5e-4c0b-9d6a-1b8e5f3a9c01"

async def main():
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: SVC in (ad.service_uuids or []), timeout=20)
    async with BleakClient(dev) as c:
        def on_score(_, data: bytearray):
            print("score:", json.loads(data.decode())["score"])
        await c.start_notify(TX, on_score)
        await asyncio.sleep(3600)

asyncio.run(main())
```

The characteristic also holds the last line, so a plain read returns the most recent value
only after the first game over.
