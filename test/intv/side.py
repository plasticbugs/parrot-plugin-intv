#!/usr/bin/env python3
"""side.py MAME.pix FRAME SCREEN.png OUT.png -- MAME's Intellivision picture
next to the console's (the models' screen.png of the same frame), for
test/intv/plugin-compare.sh: MAME's picture as it is (189 x 240), then MAME's
picture as the plugin lays it on the TMS9918 (each pair of pixels three, the
Intellivision's colours mapped to the console's, src/intvcv.c), then the
console's picture, then the pixels where those two differ (magenta): what the
TMS9918's two colours in each 8 pixels cost. Prints how many differ."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import png256  # noqa: E402

INTV = [0x000000, 0x002dff, 0xff3d10, 0xc9cfab, 0x386b3f, 0x00a756, 0xfaea50, 0xfffcff,
        0xbdacc8, 0x24b8ff, 0xffb41f, 0x546e00, 0xff4e57, 0xa496ff, 0x75cc80, 0xb51a58]
TO_TMS = [1, 4, 8, 14, 12, 2, 11, 15, 14, 7, 10, 6, 9, 5, 3, 13]      # src/intvcv.c's intvcv_color
RGB = {((c >> 16) & 255, (c >> 8) & 255, c & 255): i for i, c in enumerate(INTV)}


def main():
    pix, frame, screen, out = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
    w, h, mame = png256.read(f'{pix}:{frame}')
    sw, sh, cart = png256.read(screen)
    border = TO_TMS[RGB[mame[0][0]]]
    tms = png256.TMS
    want = []
    for y in range(192):
        row = mame[24 + y][13:173]
        line = [tms[border]] * 8
        for x in range(0, 160, 2):
            a, b = tms[TO_TMS[RGB[row[x]]]], tms[TO_TMS[RGB[row[x + 1]]]]
            line += [a, a, b]
        line += [tms[border]] * 8
        want.append([tuple(p) for p in line])
    cart = [[tuple(p) for p in r] for r in cart]
    n = sum(1 for ra, rb in zip(want, cart) for pa, pb in zip(ra, rb) if pa != pb)
    png256.write(out, png256.side_by_side([mame, want, cart, png256.exact_differ(want, cart)]))
    print(f'{out}: {n} of 49152 pixels differ from MAME\'s picture in the console\'s colours ({100 * n / 49152:.2f}%)')


main()
