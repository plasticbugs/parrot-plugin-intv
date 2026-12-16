#!/bin/sh
# plugin-compare.sh SOFTNAME GAMEFILE [FRAMES] [SEED] -- the plugin itself
# (src/main.c, built for the Mac models with INTV_MODEL_DUMP) against MAME's
# intv driver, frame by frame: the game read from a card image as the menu
# opens it, the console's two controllers pressed at random (mkcart.py) and
# turned into the hand controllers by the plugin, and in MAME the hand
# controllers pressed the same way. The CPU's registers, RAM, the STIC's
# registers and GRAM must be the same every frame. The models' last
# screen is OUT/SOFTNAME-plugin/screen.png.
#
#   INTV_BIOS     a folder with exec.bin and grom.bin
#   INTV_ROMPATH  MAME's rompath (compare.sh)
#   MAME_SRC      MAME's source, for its hash/
#   OUT           where it all goes (default /tmp/intvcmp)
#
# Every MAME run is headless (tools/mame-compare/mame-dump.sh).
set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
name=$1 game=$2 frames=${3:-1800} seed=${4:-1}
list=${LIST:-intv}
out=${OUT:-/tmp/intvcmp}/$name-plugin
run=${OUT:-/tmp/intvcmp}/plugin-run
mkdir -p "$out"
if [ ! -x "$run" ]; then
    "$top/test/host/build.sh" "$top/src" "$run" --src '../lib/nescv/nescv.c' --src '../lib/ay2sn/ay2sn.c' \
        --define NESCV_FAST_KEYS --define INTV_MODEL_DUMP --include ../tools/mame-compare 2>"$out/build.log" ||
        { cat "$out/build.log"; exit 1; }
fi
# the card: the BIOS in /BIOS, the game in /Intellivision
rm -rf "$out/card" "$out/card.img"
mkdir -p "$out/card/BIOS" "$out/card/Intellivision"
cp "$INTV_BIOS/exec.bin" "$INTV_BIOS/grom.bin" "$out/card/BIOS/"
cp "$game" "$out/card/Intellivision/"
file=$(basename "$game")
"$top/tools/mkcard.sh" "$out/card" "$out/card.img" fat32 mbr >/dev/null
# the TV frame the plugin's Intellivision starts in
(cd "$out" && PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$file" PC_END=1500 "$run" 2>stderr.txt >/dev/null)
start=$(sed -n 's/^intv: starts at TV frame //p' "$out/stderr.txt")
[ -n "$start" ] || { echo "the plugin didn't start its Intellivision:"; tail -3 "$out/log.txt"; exit 1; }
python3 "$here/mkcart.py" "$frames" "$seed" $((start - 1)) "$out/script.txt" "$out/words.txt"
(cd "$MAME_SRC" && "$top/tools/mame-compare/mame-dump.sh" "$here/intv.desc" "$out" \
    -roms "$INTV_ROMPATH/intv.zip" -roms "$INTV_ROMPATH/$list/$name.zip" -media cart "$name" \
    -frames "$frames" -pixevery "${PIXEVERY:-300}" -script "$out/script.txt" -cfg "$here/digital.cfg" > "$out/mame.out" 2>&1) ||
    { cat "$out/mame.out"; exit 1; }
end=$(( (start + frames + 30) * 16683 / 1000 ))
(cd "$out" && INTV_DUMP=model.dump INTV_STOP=${STOP:-$frames} PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$file" \
    PC_END=$end PC_SCRIPT="$(cat words.txt)" "$run" 2>stderr.txt >/dev/null)
tail -1 "$out/log.txt"
"$top/tools/mame-compare/compare.py" "$here/intv.desc" "$out/mame.dump" "$out/model.dump"
