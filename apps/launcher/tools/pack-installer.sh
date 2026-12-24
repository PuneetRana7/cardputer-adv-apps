#!/bin/sh
# Builds the one-file image for the web installer: bootloader + partition table + boot_app0 + launcher, merged for offset 0,
# plus an esp-web-tools manifest. Run after `pio run`. Output: release/launcher-factory.bin and release/manifest.json.
# Flashing is done by the web installer (or by hand with esptool at offset 0); this script never touches the board.
set -e
cd "$(dirname "$0")/.."
B=.pio/build/cardputer-adv
PKG=$HOME/.platformio/packages
PY=${PY:-python3}   # needs pyserial for esptool (PY=<python of your PlatformIO install> works too)
ESPTOOL=$(ls "$PKG"/tool-esptoolpy/esptool.py)
[ -f $B/firmware.bin ] || { echo "run pio run first" >&2; exit 1; }
mkdir -p release
export LAUNCHER_VERSION=$(sed -n 's/^#define LAUNCHER_VERSION "\(.*\)"/\1/p' src/launcher_version.h)
"$PY" "$ESPTOOL" --chip esp32s3 merge_bin -o release/launcher-factory.bin --flash_mode dio --flash_size 8MB \
  0x0 $B/bootloader.bin 0x8000 $B/partitions.bin 0xe000 "$PKG/framework-arduinoespressif32/tools/partitions/boot_app0.bin" 0x10000 $B/firmware.bin
# NVS (0x9000..0xE000) is 0xFF in the merged image: writing it at offset 0 would wipe NVS (apps' keys and settings, e.g. the signer
# key). The manifest therefore lists 4 parts that skip NVS; launcher-factory.bin stays as the full image for esptool/offset 0.
"$PY" -I - <<'PYEOF'
import json, os
d = open("release/launcher-factory.bin", "rb").read()
out = []
for n, a, b in [("boot", 0x0, 0x8000), ("table", 0x8000, 0x9000), ("otadata", 0xe000, 0x10000), ("app", 0x10000, len(d))]:
    open(f"release/launcher-{n}.bin", "wb").write(d[a:b]); out.append({"path": f"launcher-{n}.bin", "offset": a})
json.dump({"name": "Cardputer launcher", "version": os.environ.get("LAUNCHER_VERSION", "?"), "new_install_prompt_erase": False,
           "builds": [{"chipFamily": "ESP32-S3", "parts": out}]}, open("release/manifest.json", "w"), indent=2)
PYEOF
ls -l release
