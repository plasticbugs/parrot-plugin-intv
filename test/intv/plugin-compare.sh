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
#   INTV_BIOS     a folder with exec.bin and grom.bin (and ECS.bin,
#                 IVOICE.BIN for the systems below)
#   INTV_ROMPATH  MAME's rompath (compare.sh)
#   MAME_SRC      MAME's source, for its hash/
#   OUT           where it all goes (default /tmp/intvcmp)
#   SYSTEM=intvoice   with the Intellivoice: MAME's intvoice (intv_voice.zip
#                 in INTV_ROMPATH), and IVOICE.BIN on the card's /BIOS
#   SYSTEM=intvecs LIST=intvecs   with the ECS and the Intellivoice: MAME's
#                 intvecs (intvecs.zip, intv_ecs.zip), ECS.bin and
#                 IVOICE.BIN on the card
#   SOFTNAME none (intvecs): no game, the ECS alone (GAMEFILE: the ECS's ROM,
#                 which the plugin opens as it would from the menu)
#   SCRIPT=FILE   MAME's input script instead of mkcart.py's
#   SPEC="..."    mktype.py's: keys on the console's keypad and typing on its
#                 USB keyboard (the ECS's keyboard), instead of mkcart.py's
#                 player; the plugin then has the console's controls (as
#                 with no SYSTEM), so the USB keyboard's path is compared too
#
# With a SYSTEM, the Intellivision runs by the lists' time while the voice
# talks (src/intvcv.h), not one frame a TV frame, so the console's controls
# can't be timed to its frames: the plugin then takes MAME's script by the
# Intellivision's frames (INTV_INPUTS, src/main.c), and the compare is of
# the board, the voice and the lists, the controls' mapping left to the
# runs without one. MAME's sound is OUT/SOFTNAME-plugin/mame.wav, the
# voice's own samples speech.f32 (test/intv/speechtap.lua), and the
# plugin's samples as they go to the DAC samples.s16 (5,913 a second).
#
# Every MAME run is headless (tools/mame-compare/mame-dump.sh).
set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
name=$1 game=$2 frames=${3:-1800} seed=${4:-1}
system=${SYSTEM:-intv}
list=${LIST:-intv}
out=${OUT:-/tmp/intvcmp}/$name-plugin
run=${OUT:-/tmp/intvcmp}/plugin-run
mkdir -p "$out"
if [ ! -x "$run" ]; then
    "$top/test/host/build.sh" "$top/src" "$run" --src '../lib/nescv/nescv.c' --src '../lib/ay2sn/ay2sn.c' \
        --src '../lib/arcade/arclist.c' --src '../lib/arcade/arcdac.c' --define NESCV_FAST_KEYS --define NESCV_PCM --define NESCV_SPRITES --define NESCV_MEMO_BITS=11 \
        --define INTV_MODEL_DUMP --include ../tools/mame-compare 2>"$out/build.log" ||
        { cat "$out/build.log"; exit 1; }
fi
# the card: the BIOS in /BIOS (the names in the case they come in), the game in /Intellivision
rm -rf "$out/card" "$out/card.img"
mkdir -p "$out/card/BIOS" "$out/card/Intellivision"
cp "$INTV_BIOS/exec.bin" "$INTV_BIOS/grom.bin" "$out/card/BIOS/"
case $system in
intvoice) cp "$INTV_BIOS/IVOICE.BIN" "$out/card/BIOS/" ;;
intvecs) cp "$INTV_BIOS/IVOICE.BIN" "$INTV_BIOS/ECS.bin" "$out/card/BIOS/" ;;
esac
cp "$game" "$out/card/Intellivision/"
file=$(basename "$game")
"$top/tools/mkcard.sh" "$out/card" "$out/card.img" fat32 mbr >/dev/null
# the TV frame the plugin's Intellivision starts in
(cd "$out" && PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$file" PC_END=1500 "$run" 2>stderr.txt >/dev/null)
start=$(sed -n 's/^intv: starts at TV frame //p' "$out/stderr.txt")
[ -n "$start" ] || { echo "the plugin didn't start its Intellivision:"; tail -3 "$out/log.txt"; exit 1; }
if [ -n "$SPEC" ]; then
    # shellcheck disable=SC2086
    python3 "$here/mktype.py" $((start - 1)) "$out/script.txt" "$out/words.txt" $SPEC
else
    python3 "$here/mkcart.py" "$frames" "$seed" $((start - 1)) "$out/script.txt" "$out/words.txt"
fi
[ -z "$SCRIPT" ] || cp "$SCRIPT" "$out/script.txt"
desc=$here/intv.desc roms="-roms $INTV_ROMPATH/intv.zip" cfg=$here/digital.cfg lua= dev= media="-media cart $name"
case $system in
intvoice)
    desc=$here/intvoice.desc cfg=$here/digital-voice.cfg dev=:voice:sp0256_speech
    roms="-roms $INTV_ROMPATH/intv.zip -roms $INTV_ROMPATH/intv_voice.zip" ;;
intvecs)
    desc=$here/intvecs.desc cfg=$here/digital-ecs.cfg dev=:speech
    roms="-roms $INTV_ROMPATH/intvecs.zip -roms $INTV_ROMPATH/intv.zip -roms $INTV_ROMPATH/intv_ecs.zip" ;;
esac
[ "$name" = none ] || roms="$roms -roms $INTV_ROMPATH/$list/$name.zip"
[ "$name" != none ] || media=
[ "$system" = intv ] || lua="-lua $here/speechtap.lua -lua $here/ramtap.lua -wav $out/mame.wav"
# shellcheck disable=SC2086
(cd "$MAME_SRC" && SPEECH_OUT=$out SPEECH_DEV=$dev RAM_OUT=$out/mame.ram "$top/tools/mame-compare/mame-dump.sh" \
    "$desc" "$out" $roms $media $lua \
    -frames "$frames" -pixevery "${PIXEVERY:-300}" -script "$out/script.txt" -cfg "$cfg" > "$out/mame.out" 2>&1) ||
    { cat "$out/mame.out"; exit 1; }
if [ "$system" = intv ]; then
    end=$(( (start + frames + 30) * 16683 / 1000 ))
    (cd "$out" && INTV_DUMP=model.dump INTV_STOP=${STOP:-$frames} PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$file" \
        PC_END=$end PC_SCRIPT="$(cat words.txt)" "$run" 2>stderr.txt >/dev/null)
elif [ -n "$SPEC" ]; then
    end=$(( (start + frames + 30) * 16683 / 1000 ))
    (cd "$out" && INTV_DUMP=model.dump INTV_NO_RAM_ITEMS=1 INTV_RAM=model.ram INTV_STOP=${STOP:-$frames} PC_OUT=. \
        PC_CARD=card.img PC_OPEN="/Intellivision/$file" PC_END=$end PC_SCRIPT="$(cat words.txt)" "$run" 2>stderr.txt >/dev/null)
else
    # (lists with samples are 1.3% longer than a TV frame)
    end=$(( (start + frames + 60) * 16912 / 1000 ))
    (cd "$out" && INTV_DUMP=model.dump INTV_NO_RAM_ITEMS=1 INTV_RAM=model.ram INTV_INPUTS=script.txt \
        INTV_SAMPLES=samples.s16 INTV_STOP=${STOP:-$frames} PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$file" \
        PC_END=$end "$run" 2>stderr.txt >/dev/null)
fi
tail -1 "$out/log.txt"
st=0
"$top/tools/mame-compare/compare.py" "$desc" "$out/mame.dump" "$out/model.dump" || st=1
[ "$system" = intv ] || python3 "$here/ramcmp.py" "$out/mame.ram" "$out/model.ram" || st=1
exit $st
