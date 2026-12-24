#!/usr/bin/env bash
# Builds the installer site into site/dist: firmware images, ESP Web Tools manifests, catalog.json, app pages.
# Never uploads anything to a board or a server.
# Usage: site/build.sh [app ...]      (default: every app in apps.tsv; the others keep their entries)
#   OUT=dir  BASE=https://example.com/cardputer/  SITE="Example"  PIO=path  PY=python with pyserial (for esptool)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
OUT="${OUT:-$HERE/dist}"
WORK="${WORK:-${TMPDIR:-/tmp}/cardputer-site-$(id -u)}"
PIO="${PIO:-pio}"
PY="${PY:-python3}"
PKG="$HOME/.platformio/packages"
ESPTOOL="$PKG/tool-esptoolpy/esptool.py"
BOOT_APP0="$PKG/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
mkdir -p "$OUT/firmware" "$OUT/manifest" "$OUT/screens" "$WORK"
cp "$HERE"/{index.html,app.js,style.css,taxonomy.json,og.png} "$OUT/"
cp "$HERE"/screens/*.png "$OUT/screens/"
cp -R "$HERE/deadhand" "$OUT/"
ver="$(git -C "$ROOT" rev-parse --short HEAD)"; date="$(git -C "$ROOT" log -1 --format=%cs)"
# build the committed HEAD, not a possibly dirty working tree, with build paths mapped to neutral names
SRC="$WORK/src"; rm -rf "$SRC"; mkdir -p "$SRC"
git -C "$ROOT" archive HEAD apps lib | tar -x -C "$SRC"
for opt in file macro debug; do
  sed -i.bak -e "s|-f$opt-prefix-map=.*|-f$opt-prefix-map=$WORK=. -f$opt-prefix-map=$HOME/.platformio=/pio|" "$SRC"/apps/*/platformio.ini
done
want=" $* "; built=()
while IFS=$'\t' read -r id dir _; do
  [[ -z "$id" || "$id" == \#* ]] && continue
  [[ $# -gt 0 && "$want" != *" $id "* ]] && continue
  echo "== $id @$ver"
  ( cd "$SRC/$dir" && PLATFORMIO_WORKSPACE_DIR="$WORK/ws/$id" "$PIO" run -e cardputer-adv >"$WORK/$id.log" 2>&1 ) \
    || { echo "FAIL $id (see $WORK/$id.log)"; exit 1; }
  B="$WORK/ws/$id/build/cardputer-adv"
  # same addresses and flash parameters as `pio run -t upload`: esp32s3, dio, 80m, 8MB
  "$PY" "$ESPTOOL" --chip esp32s3 merge_bin -o "$OUT/firmware/$id.bin" \
    --flash_mode dio --flash_freq 80m --flash_size 8MB \
    0x0000 "$B/bootloader.bin" 0x8000 "$B/partitions.bin" 0xe000 "$BOOT_APP0" 0x10000 "$B/firmware.bin" >/dev/null
  built+=("$id")
done < "$HERE/apps.tsv"
[ ${#built[@]} -gt 0 ] || { echo "nothing to build"; exit 1; }
"$PY" - "$HERE" "$OUT" "$ver" "$date" "${built[@]}" <<'PYEOF'
import sys, json, hashlib, os
here, out, ver, date, *built = sys.argv[1:]
cp = f"{out}/catalog.json"
old = {a["id"]: a for a in json.load(open(cp))} if os.path.exists(cp) else {}
rows = [l.rstrip("\n").split("\t") for l in open(f"{here}/apps.tsv", encoding="utf-8") if l.strip() and not l.startswith("#")]
for id, _, name, ru, en, name_en, es, name_es, category, tags in rows:
    if id in built:
        v = ver
        if id == "launcher":   # the launcher has its own version, shown on its Settings screen
            v = [l.split('"')[1] for l in open(f"{here}/../apps/launcher/src/launcher_version.h") if l.startswith("#define LAUNCHER_VERSION")][0]
        d = open(f"{out}/firmware/{id}.bin", "rb").read()
        json.dump({"name": name_en, "version": v}, open(f"{out}/manifest/{id}.json", "w"))   # split-manifests.py completes it
        old[id] = {"id": id, "name": name, "name_en": name_en, "description": ru, "description_en": en, "name_es": name_es, "description_es": es,
                   "category": category, "tags": tags.split(","), "version": v, "date": date, "manifest": f"manifest/{id}.json",
                   "firmware": f"firmware/{id}.bin", "size": len(d), "sha256": hashlib.sha256(d).hexdigest(),
                   "screen": f"screens/{id}.png" if os.path.exists(f"{here}/screens/{id}.png") else None}
    if id in old:   # "play": the browser version, built by web/build.sh into $OUT/play
        if os.path.exists(f"{out}/play/{id}/index.html"): old[id]["play"] = f"play/{id}/"
        else: old[id].pop("play", None)
json.dump([old[r[0]] for r in rows if r[0] in old], open(cp, "w"), ensure_ascii=False, indent=2)
PYEOF
# The merged image is 0xFF over NVS (0x9000..0xE000): writing it at offset 0 would wipe Wi-Fi, records and the signer key.
# So every manifest lists 4 parts that skip NVS. Publish firmware/<id>-*.bin together with manifest/.
"$PY" "$HERE/split-manifests.py" "$OUT" "${built[@]}"
"$PY" "$HERE/gen-pages.py" --dir "$OUT" --base "${BASE:-https://glintparty.com/cardputer/}" --site "${SITE:-Glint Party}"
echo "done: $OUT"
