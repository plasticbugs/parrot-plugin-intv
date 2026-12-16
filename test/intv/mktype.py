#!/usr/bin/env python3
# mktype.py SHIFT MAME_SCRIPT PC_WORDS SPEC... -- a script that types on the
# ECS's keyboard through the console's USB keyboard, for
# test/intv/plugin-compare.sh (CONSOLE=1 SPEC="..."): written twice, as
# MAME's input script (test/intv/intvecs.desc's kb0-kb6 and lkey) and as
# the models' PC_SCRIPT words (test/host/host.c: keydown=, keyup=, key=),
# timed as mkcart.py times them (SHIFT: the TV frame the plugin's
# Intellivision starts in, less one).
#
# Each SPEC is FRAME:key=K (the console's keypad key K, 0-9 * #, on
# controller 1, the Intellivision's left, held 4 frames) or FRAME:type=TEXT
# (each character a key on the USB keyboard, 4 frames down and 4 up; _ is
# the space bar, \r Enter, and capitals need no shift: the ECS's letters
# are capitals).
import sys

shift = int(sys.argv[1])
mame_out, pc_out = sys.argv[2], sys.argv[3]
FRAME_US = 16683
# the USB key (HID usage) for each character, and its row and bit on the
# ECS's keyboard (src/main.c's ecs_keys, MAME's ROW.0-6)
ECS = {0x28: (0, 0x40), 0x27: (0, 0x20), 0x13: (0, 0x08), 0x33: (0, 0x04), 0x37: (0, 0x02), 0x0f: (1, 0x80),
       0x12: (1, 0x40), 0x25: (1, 0x20), 0x26: (1, 0x10), 0x0c: (1, 0x08), 0x0e: (1, 0x04), 0x10: (1, 0x02),
       0x36: (1, 0x01), 0x0d: (2, 0x80), 0x18: (2, 0x40), 0x23: (2, 0x20), 0x24: (2, 0x10), 0x1c: (2, 0x08),
       0x0b: (2, 0x04), 0x05: (2, 0x02), 0x11: (2, 0x01), 0x0a: (3, 0x80), 0x17: (3, 0x40), 0x21: (3, 0x20),
       0x22: (3, 0x10), 0x15: (3, 0x08), 0x09: (3, 0x04), 0x06: (3, 0x02), 0x19: (3, 0x01), 0x07: (4, 0x80),
       0x08: (4, 0x40), 0x1f: (4, 0x20), 0x20: (4, 0x10), 0x1a: (4, 0x08), 0x16: (4, 0x04), 0x1d: (4, 0x02),
       0x1b: (4, 0x01), 0x04: (5, 0x80), 0x1e: (5, 0x10), 0x14: (5, 0x08), 0x2c: (5, 0x01)}
KEYPAD = {'1': 0x8000, '2': 0x4000, '3': 0x2000, '4': 0x1000, '5': 0x0800, '6': 0x0400, '7': 0x0200,
          '8': 0x0100, '9': 0x0080, '*': 0x0040, '0': 0x0020, '#': 0x0010}


def usage(ch):
    if ch == '\r':
        return 0x28
    if ch == ' ':
        return 0x2c
    if ch.isalpha():
        return 0x04 + ord(ch.upper()) - ord('A')
    if ch == '0':
        return 0x27
    if ch.isdigit():
        return 0x1e + ord(ch) - ord('1')
    return {'.': 0x37, ',': 0x36, ';': 0x33}[ch]


mame, pc = [], []


def at(f):                              # the word's time: mkcart.py's
    return (f + 1 + shift) * FRAME_US // 1000


for spec in sys.argv[4:]:
    f, what = spec.split(':', 1)
    f = int(f)
    kind, v = what.split('=', 1)
    v = v.replace('\\r', '\r').replace('_', ' ')
    if kind == 'key':
        mame += [(f, 'lkey', KEYPAD[v]), (f + 4, 'lkey', 0)]
        pc += [(at(f), 'key=' + v), (at(f + 4), 'key=')]
    else:
        for ch in v:
            u = usage(ch)
            row, bit = ECS[u]
            mame += [(f, 'kb%d' % row, bit), (f + 4, 'kb%d' % row, 0)]
            pc += [(at(f), 'keydown=%02x' % u), (at(f + 4), 'keyup=%02x' % u)]
            f += 8

with open(mame_out, 'w') as o:
    for f, name, v in sorted(mame, key=lambda e: e[0]):
        o.write(f'{f} {name} {v:x}\n')
with open(pc_out, 'w') as o:
    o.write(' '.join(f'{t}:{w}' for t, w in sorted(pc, key=lambda e: e[0])) + '\n')
