#!/bin/sh
# compare.sh SOFTNAME GAMEFILE [FRAMES] [SEED] -- one game on the board
# (test/intv/host.c) and on MAME's intv driver, frame by frame, with the
# same made-up player (mkscript.py): the CPU's registers, RAM, the STIC's
# registers and GRAM every frame, and the picture every 300 frames.
#
#   INTV_BIOS     a folder with exec.bin and grom.bin
#   INTV_ROMPATH  MAME's rompath: intv.zip (exec.bin, ro-3-9503-003.u21) and
#                 the software list's zips in intv/ and intvecs/
#   MAME_SRC      MAME's source (tools/mame-src.sh): its hash/ has the lists
#   OUT           where the dumps go (default /tmp/intvcmp)
#   SYSTEM=intvecs LIST=intvecs   with the ECS (MAME's intvecs, intvecs.zip
#                 with sp0256-012.bin, and intv_ecs.zip in INTV_ROMPATH),
#                 and ECS.bin in INTV_BIOS. MAME's intvecs has the
#                 Intellivoice too, so the board gets it as well
#   SYSTEM=intvoice   with the Intellivoice (MAME's intvoice, and
#                 intv_voice.zip in INTV_ROMPATH): the game in its slot
#   INTV_VOICE    the Intellivoice's ROM for the board (default
#                 INTV_BIOS/ivoice.bin). With it, both sides' speech is
#                 saved (OUT/NAME/speech.f32 and model.s16, test/intv/speech.py)
#
# Every MAME run is headless (tools/mame-compare/mame-dump.sh).
set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
name=$1 game=$2 frames=${3:-3600} seed=${4:-1}
system=${SYSTEM:-intv}
list=${LIST:-intv}
out=${OUT:-/tmp/intvcmp}/$name
mkdir -p "$out"
[ -x "$top/build-host/host" ] || "$here/build.sh"
python3 "$here/mkscript.py" "$frames" "$seed" ${SYSTEM:+$( [ "$SYSTEM" = intvecs ] && echo ecs)} > "$out/script.txt"
# (mame-dump.sh copies the first zip as SYSTEM.zip, the rest as they are)
desc=$here/intv.desc roms="-roms $INTV_ROMPATH/intv.zip" ecs= cfg=$here/digital.cfg voice= lua= dev=
vrom=${INTV_VOICE:-$INTV_BIOS/ivoice.bin}
if [ "$system" = intvecs ]; then
    desc=$here/intvecs.desc ecs="-ecs $INTV_BIOS/ECS.bin" cfg=$here/digital-ecs.cfg
    roms="-roms $INTV_ROMPATH/intvecs.zip -roms $INTV_ROMPATH/intv.zip -roms $INTV_ROMPATH/intv_ecs.zip"
    [ -f "$vrom" ] && voice="-voice $vrom -speech $out/model.s16 -ram $out/model.ram" dev=:speech \
        lua="-lua $here/speechtap.lua -lua $here/ramtap.lua"
elif [ "$system" = intvoice ]; then
    desc=$here/intvoice.desc voice="-voice $vrom -speech $out/model.s16 -ram $out/model.ram" cfg=$here/digital-voice.cfg
    lua="-lua $here/speechtap.lua -lua $here/ramtap.lua"
    roms="-roms $INTV_ROMPATH/intv.zip -roms $INTV_ROMPATH/intv_voice.zip" dev=:voice:sp0256_speech
fi
# shellcheck disable=SC2086
(cd "$MAME_SRC" && SPEECH_OUT=$out SPEECH_DEV=$dev RAM_OUT=$out/mame.ram "$top/tools/mame-compare/mame-dump.sh" "$desc" "$out" \
    $roms -roms "$INTV_ROMPATH/$list/$name.zip" -media cart "$name" $lua \
    -frames "$frames" -pixevery 300 -script "$out/script.txt" -cfg "$cfg" > "$out/mame.out" 2>&1) ||
    { cat "$out/mame.out"; exit 1; }
# shellcheck disable=SC2086
"$top/build-host/host" -exec "$INTV_BIOS/exec.bin" -grom "$INTV_BIOS/grom.bin" -game "$game" $ecs $voice -frames "$frames" \
    -script "$out/script.txt" -dump "$out/model.dump" -pix "$out/model.pix" -pixevery 300
st=0
"$top/tools/mame-compare/compare.py" "$desc" "$out/mame.dump" "$out/model.dump" "$out/mame.pix" "$out/model.pix" || st=1
if [ -n "$voice" ]; then
    python3 "$here/ramcmp.py" "$out/mame.ram" "$out/model.ram" || st=1
    python3 "$here/speech.py" "$out/speech.f32" "$out/model.s16" || st=1
fi
exit $st
