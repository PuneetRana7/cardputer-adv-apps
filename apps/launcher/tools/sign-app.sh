#!/bin/sh
# Signs an app .bin for the launcher: writes <id>.sig and <id>.json (manifest) and copies the .bin as <id>.bin.
#
#   tools/sign-app.sh sign <app.bin> --id coinflip --version 1.0.0 \
#       --name-ru "Монетка" --name-en "Coin flip" --desc-ru "..." --desc-en "..." [--out dir] [--key seed.hex]
#   tools/sign-app.sh check <app.bin> <app.sig> <id> <version> [--pub pub.hex]     verify a signature
#   tools/sign-app.sh sign-launcher <firmware.bin> <version> <out dir> [--key seed.hex]   launcher image -> <dir>/launcher.bin + .sig
#   tools/sign-app.sh check-launcher <launcher.bin> <launcher.sig> <version> [--pub pub.hex]
#   tools/sign-app.sh keygen [dir]            new TEST key pair (refuses to overwrite)
#   tools/sign-app.sh pubheader [pub.hex]     print src/pubkey.h for the launcher
#
# Default key dir: $LAUNCHER_KEYS or ~/.cardputer-launcher-keys (signing-seed.hex = PRIVATE, signing-pub.hex).
# The private key is never committed (see .gitignore). Keep it out of the repository and back it up.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/.." && pwd)
KEYS=${LAUNCHER_KEYS:-$HOME/.cardputer-launcher-keys}
BUILD=${TMPDIR:-/tmp}/launcher-edsign-$(id -u)
mkdir -p "$BUILD"
TOOL="$BUILD/edsign"
if [ ! -x "$TOOL" ] || [ "$HERE/edsign.cpp" -nt "$TOOL" ] || [ -n "$(find "$APP/src" "$APP/lib/monocypher" -newer "$TOOL" -type f 2>/dev/null | head -1)" ]; then
  cc -O2 -c "$APP/lib/monocypher/monocypher.c" -o "$BUILD/mc.o"
  cc -O2 -c "$APP/lib/monocypher/monocypher-ed25519.c" -o "$BUILD/mce.o"
  c++ -std=gnu++17 -O2 -I"$APP/src" -I"$APP/lib/monocypher" "$HERE/edsign.cpp" "$BUILD/mc.o" "$BUILD/mce.o" -o "$TOOL"
fi

cmd=${1:-}; [ $# -gt 0 ] && shift
case "$cmd" in
  keygen)
    dir=${1:-$KEYS}; mkdir -p "$dir"; chmod 700 "$dir"
    "$TOOL" keygen "$dir/signing-seed.hex" "$dir/signing-pub.hex"
    chmod 600 "$dir/signing-seed.hex"
    printf '*\n!.gitignore\n' > "$dir/.gitignore"
    echo "public key: $(cat "$dir/signing-pub.hex")"
    ;;
  pubheader)
    "$TOOL" pubheader "${1:-$KEYS/signing-pub.hex}"
    ;;
  check)
    bin=${1:?app.bin}; sig=${2:?app.sig}; id=${3:?id}; ver=${4:?version}; shift 4
    pub=$KEYS/signing-pub.hex
    [ "$1" = "--pub" ] && pub=$2
    "$TOOL" check "$pub" "$bin" "$sig" "$id" "$ver"
    ;;
  sign-launcher)
    bin=${1:?firmware.bin}; ver=${2:?version}; out=${3:?out dir}; shift 3; key=$KEYS/signing-seed.hex
    [ "$1" = "--key" ] && key=$2
    [ -f "$key" ] || { echo "no private key at $key (run: tools/sign-app.sh keygen)" >&2; exit 1; }
    mkdir -p "$out"
    [ "$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")" = "$(cd "$out" && pwd)/launcher.bin" ] || cp "$bin" "$out/launcher.bin"
    res=$("$TOOL" sign-launcher "$key" "$out/launcher.bin" "$ver" "$out/launcher.sig")
    echo "signed launcher $ver: $out/launcher.bin $out/launcher.sig (size ${res%% *} sha256 ${res##* })"
    ;;
  check-launcher)
    bin=${1:?launcher.bin}; sig=${2:?launcher.sig}; ver=${3:?version}; shift 3
    pub=$KEYS/signing-pub.hex
    [ "$1" = "--pub" ] && pub=$2
    "$TOOL" check-launcher "$pub" "$bin" "$sig" "$ver"
    ;;
  sign)
    bin=${1:?app.bin}; shift
    id=; ver=; nru=; nen=; dru=; den=; out=$(dirname "$bin"); key=$KEYS/signing-seed.hex
    while [ $# -gt 0 ]; do
      case "$1" in
        --id) id=$2;; --version) ver=$2;; --name-ru) nru=$2;; --name-en) nen=$2;;
        --desc-ru) dru=$2;; --desc-en) den=$2;; --out) out=$2;; --key) key=$2;;
        *) echo "unknown option $1" >&2; exit 1;;
      esac
      shift 2
    done
    [ -n "$id" ] && [ -n "$ver" ] || { echo "need --id and --version" >&2; exit 1; }
    echo "$id" | grep -Eq '^[a-z0-9_-]{1,24}$' || { echo "id: lowercase letters, digits, - and _ (max 24)" >&2; exit 1; }
    [ -f "$key" ] || { echo "no private key at $key (run: tools/sign-app.sh keygen)" >&2; exit 1; }
    mkdir -p "$out"
    res=$("$TOOL" sign "$key" "$bin" "$id" "$ver" "$out/$id.sig")
    size=${res%% *}; sha=${res##* }
    [ "$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")" = "$(cd "$out" && pwd)/$id.bin" ] || cp "$bin" "$out/$id.bin"
    esc() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }
    printf '{"id":"%s","name":{"ru":"%s","en":"%s"},"desc":{"ru":"%s","en":"%s"},"version":"%s","size":%s,"sha256":"%s"}\n' \
      "$id" "$(esc "$nru")" "$(esc "$nen")" "$(esc "$dru")" "$(esc "$den")" "$ver" "$size" "$sha" > "$out/$id.json"
    echo "signed $id $ver: $out/$id.bin $out/$id.sig $out/$id.json (size $size sha256 $sha)"
    echo "catalog entry sig: $(od -An -vtx1 "$out/$id.sig" | tr -d ' \n')"
    ;;
  *)
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 1;;
esac
