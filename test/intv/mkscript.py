#!/usr/bin/env python3
# mkscript.py FRAMES SEED > script.txt -- a made-up player for a compare: the
# disc, the side buttons and the keypad of both controllers pressed and let
# go at random, the same each time for a seed (test/intv/compare.sh).
import random, sys
frames, seed = int(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 1
rng = random.Random(seed)
keys = [0x8000 >> i for i in range(15)]
discs = [0x8000 >> i for i in range(16)]
f = 60
while f < frames:
    who = rng.choice(['l', 'l', 'l', 'r'])
    if rng.random() < 0.55:
        print(f, who + 'disc', '%x' % rng.choice(discs))
        f += rng.randint(10, 60)
        print(f, who + 'disc', 0)
    else:
        k = rng.choice(keys[11:] * 4 + keys)      # mostly the side buttons and enter
        print(f, who + 'key', '%x' % k)
        f += rng.randint(3, 20)
        print(f, who + 'key', 0)
    f += rng.randint(5, 40)
