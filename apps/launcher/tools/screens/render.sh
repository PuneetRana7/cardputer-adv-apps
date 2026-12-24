#!/bin/sh
# Renders sample screens: builds the host sim (real draw code), writes scenes.js, screenshots screens.html in headless Chrome.
# Usage: ./render.sh <out.png> <number of scenes> [comma separated scene names to show; default all]
set -e
cd "$(dirname "$0")"
OUT=${1:?out.png}; N=${2:-4}; PICK=${3:-}
c++ -std=c++17 -I../../src -I../../lib/monocypher -I../../../../lib/shared_settings sim.cpp -o /tmp/screens-sim-$$ 
/tmp/screens-sim-$$ | sed 's/^/const SCENES=/' > scenes.js
rm -f /tmp/screens-sim-$$
ROWS=$(( (N + 1) / 2 ))
H=$(( ROWS * 294 + 40 ))
"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless --disable-gpu --hide-scrollbars \
  --window-size=1060,$H --screenshot="$OUT" "file://$PWD/screens.html#$PICK"
rm -f scenes.js
