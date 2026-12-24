#!/bin/sh
# Builds Cardputer apps for the browser (Emscripten -> WASM).
#   web/build.sh dino card-critter synth             build these apps
#   web/build.sh all                               every app listed in APPS below
# Output: $OUT (default web/dist) /play/<id>/{index.html,<id>.js,<id>.wasm}, /play/runtime/{cardputer.js,cardputer.css}
# Needs: emcc (brew install emscripten), the M5GFX source (found under apps/*/.pio/libdeps, else cloned into web/.cache).
set -e
WEB="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$WEB")"
OUT="${OUT:-$WEB/dist}"
OBJ="$WEB/.cache/obj"
APPS="dino card-critter synth coinflip slots drums onebutton puzzles study days worldclock tuner pomodoro casino dungeon carve frogfarm tapper rhythm skate drift cruise drone guitar"
[ "$1" = all ] && set -- $APPS
[ $# -gt 0 ] || { echo "usage: $0 <app>... | all"; exit 1; }
command -v emcc >/dev/null || { echo "emcc not found: brew install emscripten"; exit 1; }

GFX=${M5GFX_DIR:-$(ls -d "$ROOT"/apps/*/.pio/libdeps/cardputer-adv/M5GFX 2>/dev/null | head -1)}
if [ -z "$GFX" ]; then
  GFX="$WEB/.cache/M5GFX"
  [ -d "$GFX" ] || git clone --depth 1 --branch 0.2.33 https://github.com/m5stack/M5GFX "$GFX"
fi
mkdir -p "$OBJ" "$OUT/play/runtime"

CXXFLAGS="-std=gnu++17 -funsigned-char -O2 -sUSE_SDL=2 -Wno-deprecated-declarations -I$WEB/shim -I$GFX/src -I$ROOT/lib/shared_volume -I$ROOT/lib/shared_settings"

# shared graphics objects (compiled once)
for f in lgfx/v1/lgfx_v1.cpp lgfx/v1/lgfx_fonts.cpp lgfx/v1/LGFXBase.cpp lgfx/v1/lgfx_v1_platforms.cpp; do
  o="$OBJ/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || { echo "cc $f"; em++ $CXXFLAGS -DLGFX_SDL -c "$GFX/src/$f" -o "$o"; }
done
for f in "$GFX"/src/lgfx/Fonts/efont/*.c "$GFX"/src/lgfx/Fonts/IPA/*.c; do [ -f "$f" ] && echo "(skip $f)" >/dev/null; done
# shim objects
for f in web_platform Keyboard_web; do
  em++ $CXXFLAGS -DLGFX_SDL -c "$WEB/shim/$f.cpp" -o "$OBJ/$f.o"
done

cp "$WEB/runtime/cardputer.js" "$WEB/runtime/cardputer.css" "$WEB/runtime/share.js" "$OUT/play/runtime/"
JSONINC=""
case " $* " in *" pomodoro "*|*" pager "*)
  J="$WEB/.cache/arduinojson"; mkdir -p "$J"
  [ -f "$J/ArduinoJson.h" ] || curl -fsSL -o "$J/ArduinoJson.h" https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.3/ArduinoJson-v7.4.3.h
  JSONINC="-I$J -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0" ;;
esac
for id in "$@"; do
  echo "== $id"
  [ "$id" != carve ] || [ -f "$ROOT/apps/carve/src/track.h" ] || python3 "$ROOT/apps/carve/tools/gen/make_click.py"
  mkdir -p "$OUT/play/$id"
  em++ $CXXFLAGS -DLGFX_SDL -I"$ROOT/apps/$id/src" $(for l in "$ROOT"/apps/$id/lib/*/; do [ -d "$l" ] && printf -- "-I%s " "$l"; done) $JSONINC "$ROOT/apps/$id/src/main.cpp" "$OBJ"/*.o \
    -sASYNCIFY -sASYNCIFY_STACK_SIZE=131072 -sSTACK_SIZE=1048576 -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=33554432 \
    ${EXTRA} -sMODULARIZE -sEXPORT_NAME=CardputerApp -sENVIRONMENT=web -sEXIT_RUNTIME=0 -sFILESYSTEM=0 \
    -o "$OUT/play/$id/$id.js"
  sed "s/__APP_ID__/$id/g; s/__APP_TITLE__/$(sed -n 's/^# *//p' "$ROOT/apps/$id/README.md" | head -1 | sed 's/[\/&]/ /g')/" "$WEB/runtime/index.template.html" > "$OUT/play/$id/index.html"
  ls -l "$OUT/play/$id/$id.wasm" | awk '{print "wasm bytes:", $5}'
done
