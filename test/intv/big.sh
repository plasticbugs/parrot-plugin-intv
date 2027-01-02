#!/bin/bash
# big.sh BIOSDIR [WORKDIR] -- large games: mkbig.py's test carts, each on the
# board alone (host.c) and in the whole plugin with the models of the
# console, the card and the PSRAM, from files and from .zip files. Each cart
# checks itself and ends with ALL OK, or the plugin says why it can't run it.
# BIOSDIR: exec.bin, grom.bin and ECS.bin. MAME: big-mame.sh.
set -e
kit=$(cd "$(dirname "$0")/../.." && pwd)
bios=$1; work=${2:-${TMPDIR:-/tmp}/intv-big}
mkdir -p "$work/card/BIOS" "$work/card/Intellivision" "$work/run"
python3 "$kit/test/intv/mkbig.py" "$work/big" "$bios/ECS.bin" > "$work/made.txt"
"$kit/test/intv/build.sh" 2>/dev/null
cp "$bios/exec.bin" "$bios/grom.bin" "$bios/ECS.bin" "$work/card/BIOS/"
cp "$work/big/"*.rom "$work/big/"*.bin "$work/big/"*.cfg "$work/card/Intellivision/"
(cd "$work/big" && for z in paged160 paged1416 icart; do rm -f "$work/card/Intellivision/$z.zip"; zip -qj "$work/card/Intellivision/$z.zip" $z.cfg $z.bin; done
 rm -f "$work/card/Intellivision/flat106.zip"; zip -qj "$work/card/Intellivision/flat106.zip" flat106.rom)
"$kit/tools/mkcard.sh" "$work/card" "$work/card.img" fat32 mbr > /dev/null
if [ -z "$BIG_RUN" ]; then
    BIG_RUN=$work/plugin
    "$kit/test/host/build.sh" "$kit/src" "$BIG_RUN" --src ../lib/nescv/nescv.c --src ../lib/ay2sn/ay2sn.c --src ../lib/arcade/arclist.c \
        --src ../lib/arcade/arcdac.c --define NESCV_FAST_KEYS --define NESCV_PCM --define NESCV_SPRITES --define NESCV_MEMO_BITS=11 \
        --define INTV_MODEL_DUMP --include ../tools/mame-compare 2> "$work/build.log"
fi
export kit work bios BIG_RUN
one() {                                 # FILE SECONDS END ...
    f=$1; s=$2; shift 2; end=$*; o=$work/run/$f; mkdir -p "$o"; rm -f "$o/ram" "$o/log.txt"; cp "$work/card.img" "$o/card.img"
    bad=
    if [ "$s" != 0 ] && [ "${f##*.}" != zip ]; then
        e=(); case $f in pagedecs*) e=(-ecs "$bios/ECS.bin") ;; esac
        nice "$kit/build-host/host" -exec "$bios/exec.bin" -grom "$bios/grom.bin" -game "$work/big/$f" "${e[@]}" \
            -frames $((s * 60 + 600)) -text 1 > "$o/board.txt" 2>&1 || true
        tail -1 "$o/board.txt" | grep -q "^$end *$" || bad="the board alone: $(tail -12 "$o/board.txt" | grep 'BAD\|FAILED\|cart_load' | tr '\n' ' ')"
    fi
    (cd "$o" && env $BIG_ENV PC_OUT=. PC_CARD=card.img PC_OPEN="/Intellivision/$f" PC_END=$((s * 1000 + 13000)) INTV_RAM=ram nice "$BIG_RUN" > out.txt 2>&1) || bad="$bad the plugin's run failed"
    rm -f "$o/card.img"
    if [ "$s" != 0 ]; then
        python3 "$kit/test/intv/bigtext.py" "$o/ram" > "$o/plugin.txt" 2>&1 || true
        tail -1 "$o/plugin.txt" | grep -qx "$end" || bad="$bad the plugin: $(grep 'BAD\|FAILED' "$o/plugin.txt" | tr '\n' ' ')$(grep 'note' "$o/log.txt" | tail -1)"
        late=$(grep -oE 'INTV [0-9]+/s [0-9]+L' "$o/log.txt" | tail -1)
        case $late in *" 0L") ;; *) bad="$bad late lists: $late" ;; esac
        rm -f "$o/ram"
        [ -z "$bad" ] && echo "ok: $f ($(wc -c < "$work/card/Intellivision/$f" | tr -d ' ') bytes): $end; $late"
    else
        grep -q "note \"Intellivision: $end" "$o/log.txt" || bad="$bad it should say $end: $(grep note "$o/log.txt" | tail -1)"
        [ -z "$bad" ] && echo "ok: $f: says $end"
    fi
    if [ -n "$bad" ]; then echo "FAIL: $f: $bad"; return 1; fi
}
export -f one
{
    grep -v ' -$' "$work/big/list.txt"
    for z in paged160 paged1416 icart flat106; do sed -n "s/^$z\.[a-z]* /$z.zip /p" "$work/big/list.txt" | head -1; done
} | xargs -P "${BIG_JOBS:-3}" -L 1 bash -c 'one "$@"' one
