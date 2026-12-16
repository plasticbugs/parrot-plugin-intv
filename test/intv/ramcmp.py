#!/usr/bin/env python3
# ramcmp.py MAME.ram MODEL.ram -- test/intv/ramtap.lua's RAM against a
# model's, frame by frame: 944 bytes a frame ($0100-$01EF, then
# $0200-$035F as 16-bit words). Says how many frames are the same and the
# first that isn't. Exit 1 if any differ.
import sys
F = 240 + 352 * 2
a, b = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
n = min(len(a), len(b)) // F
same, first = 0, None
for f in range(n):
    x, y = a[f * F:(f + 1) * F], b[f * F:(f + 1) * F]
    if x == y:
        same += 1
    elif first is None:
        i = next(i for i in range(F) if x[i] != y[i])
        addr = 0x100 + i if i < 240 else 0x200 + (i - 240) // 2
        first = (f + 1, addr, x[i], y[i])
print(f"  ram                  {same}/{n} frames identical" +
      (f", first difference frame {first[0]} at ${first[1]:04X} ({first[2]:02x} vs {first[3]:02x})" if first else ""))
sys.exit(0 if same == n and n > 0 else 1)
