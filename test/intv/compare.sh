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
python3 "$here/mkscript.py" "$frames" "$seed" > "$out/script.txt"
(cd "$MAME_SRC" && "$top/tools/mame-compare/mame-dump.sh" "$here/intv.desc" "$out" \
    -roms "$INTV_ROMPATH/intv.zip" -roms "$INTV_ROMPATH/$list/$name.zip" -media cart "$name" \
    -frames "$frames" -pixevery 300 -script "$out/script.txt" -cfg "$here/digital.cfg" > "$out/mame.out" 2>&1) ||
    { cat "$out/mame.out"; exit 1; }
"$top/build-host/host" -exec "$INTV_BIOS/exec.bin" -grom "$INTV_BIOS/grom.bin" -game "$game" -frames "$frames" \
    -script "$out/script.txt" -dump "$out/model.dump" -pix "$out/model.pix" -pixevery 300
"$top/tools/mame-compare/compare.py" "$here/intv.desc" "$out/mame.dump" "$out/model.dump" "$out/mame.pix" "$out/model.pix"
