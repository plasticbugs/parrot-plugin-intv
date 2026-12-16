#!/bin/sh
# build.sh -- the Mac host (host.c) into build-host/host
set -e
top=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$top/build-host"
cc -std=c11 -O2 -g -Wall -Wextra -Wno-unused-parameter -I"$top/src" -I"$top/lib" -I"$top/tools/mame-compare" \
    -I"$top/sdk/firmware/revc/sdk" \
    "$top/test/intv/host.c" "$top/src/intv.c" "$top/src/cart.c" "$top/sdk/firmware/revc/sdk/swzip.c" \
    -o "$top/build-host/host"
