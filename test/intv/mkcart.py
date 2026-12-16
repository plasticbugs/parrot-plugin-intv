#!/usr/bin/env python3
# mkcart.py FRAMES SEED SHIFT MAME_SCRIPT PC_WORDS -- a made-up player on the
# console's two controllers, for test/intv/plugin-compare.sh: the stick's 8
# ways, the fire buttons and the keypad, pressed and let go at random, the
# same each time for a seed. Written twice: as the Intellivision's hand
# controllers in MAME's input script (test/intv/intv.desc's lkey, ldisc,
# rkey, rdisc), the way the plugin turns the console's controls into them,
# and as the models' PC_SCRIPT words (test/host/host.c).
#
# The times (tools/pcscript.py's): the script's frame n is read in the
# game's frame n+1, which the plugin runs in TV frame n + SHIFT + 1 (SHIFT:
# the TV frame it starts in, less one), so the word goes at that frame's
# start, rounded down to the millisecond.
import random, sys

frames, seed, shift = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
mame_out, pc_out = sys.argv[4], sys.argv[5]
rng = random.Random(seed)
FRAME_US = 16683

# the stick (up 1, right 2, down 4, left 8) as the disc's 16 ways (src/main.c's disc8)
DISC8 = {0: 0, 1: 0x8000, 2: 0x0800, 3: 0x2000, 4: 0x0080, 6: 0x0200, 8: 0x0008, 9: 0x0002, 12: 0x0020}
JOY = {1: 'up', 2: 'right', 4: 'down', 8: 'left'}
KEYS = {'1': 0x8000, '2': 0x4000, '3': 0x2000, '4': 0x1000, '5': 0x0800, '6': 0x0400, '7': 0x0200,
        '8': 0x0100, '9': 0x0080, '*': 0x0040, '0': 0x0020, '#': 0x0010}


def sides(l, r):
    return 0x0002 if l and r else (0x0008 if l else 0) | (0x0004 if r else 0)


state = [{'dir': 0, 'l': False, 'r': False, 'key': None} for _ in range(2)]
mame, pc = [], []


def emit(f, c):
    s = state[c]
    p = 'l' if c == 0 else 'r'          # controller 1 is the Intellivision's left
    keypad = sides(s['l'], s['r']) | (KEYS[s['key']] if s['key'] else 0)
    mame.append((f, p + 'key', keypad))
    mame.append((f, p + 'disc', DISC8[s['dir']]))
    t = (f + 1 + shift) * FRAME_US // 1000
    names = [JOY[b] for b in (1, 2, 4, 8) if s['dir'] & b] + (['fire'] if s['l'] else []) + (['fire2'] if s['r'] else [])
    suffix = '' if c == 0 else '2'
    pc.append((t, f'joy{suffix}=' + '+'.join(names)))
    pc.append((t, f'key{suffix}=' + (s['key'] or '')))


f = 60
while f < frames:
    c = 0 if rng.random() < 0.8 else 1
    s = state[c]
    r = rng.random()
    if r < 0.45:
        s['dir'] = rng.choice([1, 2, 3, 4, 6, 8, 9, 12])
        emit(f, c)
        f += rng.randint(10, 60)
        s['dir'] = 0
    elif r < 0.8:
        k = rng.choice(['l', 'l', 'r', 'lr'])
        s['l'], s['r'] = 'l' in k, 'r' in k
        emit(f, c)
        f += rng.randint(3, 20)
        s['l'] = s['r'] = False
    else:
        s['key'] = rng.choice(list(KEYS))
        emit(f, c)
        f += rng.randint(3, 20)
        s['key'] = None
    emit(f, c)
    f += rng.randint(5, 40)

with open(mame_out, 'w') as o:
    for f, name, v in mame:
        o.write(f'{f} {name} {v:x}\n')
with open(pc_out, 'w') as o:
    o.write(' '.join(f'{t}:{w}' for t, w in pc) + '\n')
