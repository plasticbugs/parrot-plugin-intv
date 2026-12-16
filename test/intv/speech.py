#!/usr/bin/env python3
# speech.py MAME.f32 MODEL.s16 [RATE] -- the Intellivoice's samples, MAME's
# SP0256 stream (test/intv/speechtap.lua: floats, x 32768 its int16)
# against a model's (raw 16-bit), sample for sample from sample 0, over the
# length both have. Prints how many are the same, the first that isn't, and
# each phrase (a stretch of sound with less than 0.2 s of silence inside)
# with its start and end in seconds on each side. Exit 1 if any differ.
import struct, sys
rate = int(sys.argv[3]) if len(sys.argv) > 3 else 9285
m = open(sys.argv[1], 'rb').read()
a = [round(x * 32768) for x in struct.unpack('<%df' % (len(m) // 4), m[:len(m) // 4 * 4])]
b = list(struct.unpack('<%dh' % (len(open(sys.argv[2], 'rb').read()) // 2), open(sys.argv[2], 'rb').read()))
n = min(len(a), len(b))
diff = [i for i in range(n) if a[i] != b[i]]


def phrases(x):
    out, start, last, gap = [], None, None, int(0.2 * rate)
    for i, v in enumerate(x):
        if v:
            if start is None: start = i
            elif i - last > gap:
                out.append((start, last)); start = i
            last = i
    if start is not None: out.append((start, last))
    return out


pa, pb = phrases(a[:n]), phrases(b[:n])
print(f"  speech               {n - len(diff)}/{n} samples identical ({n / rate:.1f} s)" +
      (f", first difference at sample {diff[0]} ({diff[0] / rate:.3f} s): {a[diff[0]]} vs {b[diff[0]]}" if diff else ""))
print(f"  phrases              MAME {len(pa)}, model {len(pb)}")
for i in range(max(len(pa), len(pb))):
    x = pa[i] if i < len(pa) else None
    y = pb[i] if i < len(pb) else None
    f = lambda p: f"{p[0] / rate:7.3f}-{p[1] / rate:7.3f} s" if p else "      (none)      "
    print(f"    {i + 1:3d}  MAME {f(x)}   model {f(y)}")
sys.exit(1 if diff or n == 0 else 0)
