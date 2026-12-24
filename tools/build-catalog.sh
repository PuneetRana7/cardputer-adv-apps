#!/bin/sh
# Builds a SIGNED test catalog for the launcher.
#   tools/build-catalog.sh [--out dir] [--version 1.0.0] [--no-build] [--no-launcher] [app ...]
# For every app (default: all that have the launcher hook): pio run -> firmware.bin, tools/sign-app.sh sign with the TEST key,
# then <out>/catalog.json (schema 1, sha256 + sig, category per app + the categories list) and <out>/apps/<id>.{bin,sig,json} = what goes to the SD card (/apps).
# The launcher itself (self-update) goes in as the top-level "launcher" entry: its app image (firmware.bin, NOT the factory
# package with bootloader + partition table), version from apps/launcher/src/launcher_version.h, signed in its own domain
# (cardputer-launcher-v1) -> <out>/launcher.bin + launcher.sig, served at https://glintparty.com/cardputer/launcher/launcher.bin.
# The same firmware.bin runs standalone (offset 0 via the web installer) and from ota_0 under the launcher: the image does not
# depend on the partition offset. Never uploads anything to the board.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$ROOT/dist/launcher-catalog
VER=1.0.0; BUILD=1; APPS=; LAUNCHER=1
while [ $# -gt 0 ]; do
  case "$1" in
    --out) OUT=$2; shift 2;; --version) VER=$2; shift 2;; --no-build) BUILD=0; shift;; --no-launcher) LAUNCHER=0; shift;;
    *) APPS="$APPS $1"; shift;;
  esac
done
# Categories of the launcher catalog, in display order: id|name ru|name en
CATS='games|Игры|Games
luck|Азарт и случай|Luck & chance
learn|Учёба и мозг|Learning
music|Музыка и звук|Music & sound
time|Время|Time
tools|Утилиты|Tools'
# id|name ru|name en|desc ru|desc en|category id (one of CATS)
META='carve|CARVE|CARVE|Сноуборд в ритм|Snowboard on the beat|games
casino|Казино|Casino|7 игр на игровые деньги|7 games, play money|luck
cruise|Круиз|Cruise|Гонка по трассе на время|Time-trial road race|games
coinflip|Монетка|Coin flip|Монета, да/нет, кубики|Coin, yes/no, dice|luck
days|Дни|Days|Сколько дней без / до|Days without / until|time
dictaphone|Диктофон|Dictaphone|Запись WAV на SD|WAV recording to SD|tools
drift|Дрифт|Drift|Дрифт на очки, вид сверху|Top-down drift for points|games
dino|Динозавр|Dino|Бесконечный бег|Endless runner|games
dungeon|Дандж-синт|Dungeon synth|Мрачный FM-синтезатор|Dark FM synth|music
drone|Дроны и шумы|Drones & Noise|Шумы, дрон, таймер сна|Noise, drone, sleep timer|music
drums|Барабаны|Drums|Драм-машина|Drum machine|music
guitar|Гитара|Guitar|Метроном, аккорды, лады|Metronome, chords, scales|music
frogfarm|Ферма лягушек|Frog farm|Сливай лягушек, копи монеты|Merge frogs, earn coins|games
morse|Морзе|Morse|Чат азбукой Морзе|Morse chat|tools
onebutton|Одна кнопка|One button|8 игр на одной кнопке|8 games on one button|games
pager|Пейджер|Pager|Оповещения с компьютера|Alerts from your computer|tools
pomodoro|Помидор|Pomodoro|Таймер работы и отдыха|Work and rest timer|time
puzzles|Головоломки|Puzzles|12 уровней головоломок|12 puzzle levels|learn
rhythm|Ритм|Rhythm|Ноты на 4 дорожках, A S D F|Notes on 4 lanes, A S D F|games
signer|Подпись|Signer|Подпись запросов кнопкой|Signs requests with a button|tools
sleep-noise|Ночной шум|Sleep noise|Журнал шума за ночь|Night noise log|tools
skate|Трюки на скейте|Skate|Трюки и грайнды на скейте|Skateboard tricks and grinds|games
slots|Слоты|Slots|Автомат, игровые деньги|Slot machine, play money|luck
study|Учёба|Study|Игры для учёбы|Learning games|learn
synth|Синтезатор|Synth|Каждая клавиша - нота|Every key is a note|music
tapper|Тапалка|Tapper|Кликер: тап любой клавишей|Clicker: tap any key|games
card-critter|Питомец|Card Critter|Растёт от мини-игр|Raise it with mini-games|games
tuner|Тюнер|Tuner|Тюнер и метроном|Tuner and metronome|music
worldclock|Мировое время|World clock|Время в 4-6 городах|Time in 4-6 cities|time'
[ -n "$APPS" ] || APPS=$(echo "$META" | cut -d'|' -f1)
WORK=${CATALOG_WORK:-${TMPDIR:-/tmp}/catalog-work-$(id -u)}; mkdir -p "$WORK"
rm -rf "$OUT/apps"; mkdir -p "$OUT/apps"
# firmware.bin of apps/<id>: built from the committed HEAD, or the existing .pio build with --no-build
firmware() {
  if [ "$BUILD" = 1 ]; then
    # clean build like site/build.sh: committed HEAD (git archive) in a work dir, build paths mapped to neutral names
    SRC="$WORK/src-$1"; rm -rf "$SRC"; mkdir -p "$SRC"
    git -C "$ROOT" archive HEAD "apps/$1" lib | tar -x -C "$SRC"
    sed -i.bak -e "s|-ffile-prefix-map=.*|-ffile-prefix-map=$WORK=. -ffile-prefix-map=$HOME/.platformio=/pio|" \
      -e "s|-fmacro-prefix-map=.*|-fmacro-prefix-map=$WORK=. -fmacro-prefix-map=$HOME/.platformio=/pio|" \
      -e "s|-fdebug-prefix-map=.*|-fdebug-prefix-map=$WORK=. -fdebug-prefix-map=$HOME/.platformio=/pio|" "$SRC/apps/$1/platformio.ini"
    rm -f "$SRC/apps/$1/platformio.ini.bak"
    (cd "$SRC/apps/$1" && PLATFORMIO_WORKSPACE_DIR="$WORK/ws/$1" pio run -e cardputer-adv >"$WORK/$1.log" 2>&1) || { echo "FAIL $1 (see $WORK/$1.log)" >&2; exit 1; }
    b="$WORK/ws/$1/build/cardputer-adv/firmware.bin"
  else
    b="$ROOT/apps/$1/.pio/build/cardputer-adv/firmware.bin"
  fi
  [ -f "$b" ] || { echo "no $b" >&2; exit 1; }
  echo "$b"
}
ENTRIES=
for id in $APPS; do
  line=$(echo "$META" | grep "^$id|") || { echo "unknown app $id" >&2; exit 1; }
  nru=$(echo "$line" | cut -d'|' -f2); nen=$(echo "$line" | cut -d'|' -f3)
  dru=$(echo "$line" | cut -d'|' -f4); den=$(echo "$line" | cut -d'|' -f5); acat=$(echo "$line" | cut -d'|' -f6)
  echo "$CATS" | grep -q "^$acat|" || { echo "app $id: unknown category '$acat'" >&2; exit 1; }
  bin=$(firmware "$id")
  "$ROOT/tools/sign-app.sh" sign "$bin" --id "$id" --version "$VER" --name-ru "$nru" --name-en "$nen" \
    --desc-ru "$dru" --desc-en "$den" --out "$OUT/apps" | head -1
  m=$(cat "$OUT/apps/$id.json"); sig=$(od -An -vtx1 "$OUT/apps/$id.sig" | tr -d ' \n')
  e=$(printf '%s' "$m" | sed 's/}$//'); e="$e,\"cat\":\"$acat\",\"sig\":\"$sig\"}"   # the category is not signed: it only sorts the catalog
  ENTRIES="${ENTRIES:+$ENTRIES,}$e"
done
LJ=
if [ "$LAUNCHER" = 1 ]; then
  LVER=$(sed -n 's/^#define LAUNCHER_VERSION "\(.*\)"/\1/p' "$ROOT/apps/launcher/src/launcher_version.h")
  [ -n "$LVER" ] || { echo "no LAUNCHER_VERSION in apps/launcher/src/launcher_version.h" >&2; exit 1; }
  lbin=$(firmware launcher)
  rm -f "$OUT/launcher.bin" "$OUT/launcher.sig"
  "$ROOT/tools/sign-app.sh" sign-launcher "$lbin" "$LVER" "$OUT"
  lsize=$(wc -c < "$OUT/launcher.bin" | tr -d ' '); lsha=$(shasum -a 256 "$OUT/launcher.bin" | cut -d' ' -f1)
  lsig=$(od -An -vtx1 "$OUT/launcher.sig" | tr -d ' \n')
  LJ=$(printf ',"launcher":{"version":"%s","size":%s,"sha256":"%s","sig":"%s","url":"https://glintparty.com/cardputer/launcher/launcher.bin"}' "$LVER" "$lsize" "$lsha" "$lsig")
fi
CATJ=$(echo "$CATS" | while IFS='|' read -r cid cru cen; do printf '{"id":"%s","name":{"ru":"%s","en":"%s"}},' "$cid" "$cru" "$cen"; done)
printf '{"schema":1,"categories":[%s],"apps":[%s]%s}\n' "${CATJ%,}" "$ENTRIES" "$LJ" > "$OUT/catalog.json"
echo "catalog: $OUT/catalog.json ($(echo $APPS | wc -w | tr -d ' ') apps, version $VER${LVER:+, launcher $LVER})"
