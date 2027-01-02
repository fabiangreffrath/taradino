#!/bin/bash
# Web build, everything a web server needs will be in build-web/dist
#
# usage: web/build.sh [Release|Debug|RelWithDebInfo]
#
# EMSDK - path of the Emscripten SDK (https://emscripten.org), ~/git/vendor/emsdk by default
# DATA  - folder with the game's data, res by default

set -e

TYPE="${1:-Release}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build-web"
DIST="$OUT/dist"
EMSDK="${EMSDK:-$HOME/git/vendor/emsdk}"
DATA="${DATA:-$ROOT/res}"

shopt -s nullglob nocaseglob
cd "$DATA"
FILES=(*.wad *.rtl *.rtc *.rts *.dmo)
cd "$ROOT"
shopt -u nullglob nocaseglob
if [ ${#FILES[@]} = 0 ]; then
	echo "The game's data is missing: $DATA/*.WAD" >&2
	exit 1
fi

# shellcheck disable=SC1091
source "$EMSDK/emsdk_env.sh" 2> /dev/null
emcmake cmake -S "$ROOT" -B "$OUT/$TYPE" -DCMAKE_BUILD_TYPE="$TYPE" ${CMAKE_ARGS:-} > /dev/null
cmake --build "$OUT/$TYPE" -j"$(nproc)"

rm -rf "$DIST"
mkdir -p "$DIST/licenses"
cp "$OUT/$TYPE"/taradino.{js,wasm} "$DIST/"
(cd "$DATA" && cat "${FILES[@]}") | gzip -9 -n > "$DIST/data.gz"

# The page. The hashes make browsers keep the files until there are new ones.
hash() { cat "$@" | sha256sum | cut -c1-16; }
LIST=
for FILE in "${FILES[@]}"; do
	LIST="$LIST${LIST:+,}[\"$FILE\",$(stat -L -c %s "$DATA/$FILE")]"
done
sed -e "s/@DATA_HASH@/$(hash "$DIST/data.gz")/" \
    -e "s/@DATA_FILES@/[$LIST]/" \
    -e "s/@GAME_HASH@/$(hash "$DIST"/taradino.{js,wasm})/" \
    "$ROOT/web/page.js" > "$DIST/page.js"
SIZE="$(cat "$DIST"/taradino.{js,wasm} | gzip -9 | cat - "$DIST/data.gz" | wc -c)"
sed -e "s/@DOWNLOAD_SIZE@/$(((SIZE + 500000) / 1000000))/" "$ROOT/web/index.html" > "$DIST/index.html"
cp "$ROOT"/web/{touch.js,saves.js} "$DIST/"
cp "$ROOT/misc/taradino.png" "$DIST/icon.png"

# libADLMIDI makes this GPL-3.0-or-later as a whole
ADLMIDI="$OUT/$TYPE/_deps/libadlmidi-src"
cp "$ADLMIDI/LICENSE.GPL-3.txt" "$DIST/licenses/GPL-3.0.txt"
tail -n +1 "$ADLMIDI"/fm_banks_new/LICENSE-*.txt | sed "s|$ADLMIDI/||" > "$DIST/licenses/instruments.txt"
cp "$ROOT/COPYING" "$DIST/licenses/GPL-2.0.txt"
echo "Done, see $DIST"
