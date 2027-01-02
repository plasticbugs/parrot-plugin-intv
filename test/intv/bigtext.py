#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Parrot Cart
#
# bigtext.py FILE -- the Intellivision's screen as text, from the last frame
# in a file of its RAM (host.c's -ram, or the plugin's INTV_RAM): for
# mkbig.py's test carts, whose cards are the GROM's letters.
import sys

r = open(sys.argv[1], 'rb').read()[-944:]
words = [r[240 + 2 * i] | r[241 + 2 * i] << 8 for i in range(240)]
for y in range(12):
    print(''.join(chr((w >> 3) + 32) if w < 0x800 else '?' for w in words[y * 20:y * 20 + 20]).rstrip())
