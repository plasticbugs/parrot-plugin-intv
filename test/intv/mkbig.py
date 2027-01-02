#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Parrot Cart
#
# mkbig.py OUTDIR [ECS.bin] -- test carts for large games: .rom files and
# .bin + .cfg files of many sizes, each a small CP1610 program that checks
# its own cart and shows OK or BAD for each part, then ALL OK or FAILED.
# Every 256-word page of theirs that isn't code is a pattern of its own
# (its first word is its number, each next one STEP more), so a page in the
# wrong place can't pass. OUTDIR/list.txt has each one's file, the seconds
# it takes and the line it must end with (0 seconds: the plugin's note,
# for one it can't run; -: a cart for test/bench.c's speed). The formats are as README.md's documents have them.
import os
import random
import sys

from cp1610asm import Asm

STEP = 0x6255
ROWS = 12
VAR_ROW, VAR_BAD, VAR_ANY = 0x300, 0x301, 0x302         # 16-bit RAM: the screen's row, this test's and all tests' misses


def pattern(num):
    return [(0x8000 + num + k * STEP) & 0xFFFF for k in range(256)]


def text(s, colour=7):
    return [((ord(c) - 32) << 3) | colour for c in s]


class Cart:
    """The program at $5000, and what it finds out about its cart."""

    def __init__(self, title):
        self.a = a = Asm(0x5000)
        self.n = 0
        self.texts = []
        # the EXEC's header: no pictures, code straight after the title
        a.w(0, 0x50, 0, 0x50, 0, 0x50, 0, 0x50, 0x0F, 0x50, 0x14, 0x50, 0x3C0, 0, 0, 1, 1, 1, 1, 1)
        a.w(126, *[ord(c) for c in title[:12]], 0)
        a.dis()
        a.mvii(0x320, 6)
        a.mvii('isr', 0)
        a.mvo(0, 0x100)
        a.swap(0)
        a.mvo(0, 0x101)
        a.clrr(0)                               # a clear screen
        a.mvii(0x200, 4)
        a.mvii(0xF0, 1)
        a.label('clear')
        a.mvo_(0, 4)
        a.decr(1)
        a.bne('clear')
        for v in (VAR_ROW, VAR_BAD, VAR_ANY):
            a.mvo(0, v)
        a.eis()
        self.say(title, 0x200)
        a.mvii(0x200 + 20, 0)
        a.mvo(0, VAR_ROW)

    def new(self, what):
        self.n += 1
        return '%s%d' % (what, self.n)

    def say(self, s, at=None):
        """s at a screen address, or at the row (R4 is left after it)"""
        a, t = self.a, self.new('text')
        self.texts.append((t, s))
        a.mvii(t, 1)
        a.mvii(at, 4) if at else a.mvi(VAR_ROW, 4)
        a.jsr('print')

    def test(self, name):
        self.say(name)
        self.a.clrr(0)
        self.a.mvo(0, VAR_BAD)

    def end(self):
        """the test's verdict, and the next row"""
        self.a.jsr('verdict')

    def write(self, v, at):
        self.a.mvii(v, 0)
        self.a.mvo(0, at)

    def is_(self, at, v):
        """the word at `at` must be v"""
        a, ok = self.a, self.new('ok')
        a.mvi(at, 0)
        a.cmpi(v, 0)
        a.beq(ok)
        a.jsr('miss')
        a.label(ok)

    def check(self, entries):
        """entries: (register or None, its value, first address, pages, first page's number)"""
        a, t = self.a, self.new('table')
        a.mvii(t, 4)
        a.jsr('check')
        self.tables = getattr(self, 'tables', [])
        self.tables.append((t, [(r if r is not None else 0x35F, v, at, n, 0x8000 + num) for r, v, at, n, num in entries]))

    def fill(self, at, n, mask=0xFFFF):
        """n words of RAM from `at`: each written with a value of its own, then all read back"""
        a = self.a
        for turn, start in enumerate((0x1234, 0xA5C3)):
            a.mvii(at, 4)
            a.mvii(n, 1)
            a.mvii(start, 0)
            a.jsr('fill')
            a.mvii(at, 4)
            a.mvii(n, 1)
            a.mvii(start, 0)
            a.mvii(mask, 2)
            a.jsr('verify')

    def same(self, at, n, v):
        """n words from `at` must all read v"""
        a, top, ok = self.a, self.new('same'), self.new('ok')
        a.mvii(at, 4)
        a.mvii(n, 1)
        a.label(top)
        a.mvi_(4, 0)
        a.cmpi(v, 0)
        a.beq(ok)
        a.jsr('miss')
        a.label(ok)
        a.decr(1)
        a.bne(top)

    def finish(self, room=0x1000):
        a = self.a
        a.mvi(VAR_ANY, 0)
        a.tstr(0)
        a.bne('bad')
        self.say('ALL OK', 0x200 + 11 * 20)
        a.label('stay')
        a.b('stay')
        a.label('bad')
        self.say('FAILED', 0x200 + 11 * 20)
        a.b('stay')
        # the interrupt: the screen on, colour stack, blue
        a.label('isr')
        a.mvo(0, 0x20)
        a.mvi(0x21, 0)
        a.mvii(1, 0)
        for r in (0x28, 0x29, 0x2A, 0x2B, 0x2C):
            a.mvo(0, r)
        a.jr(5)
        a.label('print')                        # R1: the text, 0 at its end; R4: where
        a.mvi_(1, 0)
        a.incr(1)
        a.tstr(0)
        a.beq('printed')
        a.mvo_(0, 4)
        a.b('print')
        a.label('printed')
        a.jr(5)
        a.label('miss')
        a.mvii(1, 3)
        a.mvo(3, VAR_BAD)
        a.mvo(3, VAR_ANY)
        a.jr(5)
        a.label('verdict')
        a.pshr(5)
        a.mvi(VAR_ROW, 4)
        a.movr(4, 0)
        a.addi(20, 0)
        a.mvo(0, VAR_ROW)
        a.addi(16, 4)
        a.mvii('t_ok', 1)
        a.mvi(VAR_BAD, 0)
        a.tstr(0)
        a.beq('v_ok')
        a.mvii('t_bad', 1)
        a.label('v_ok')
        a.jsr('print')
        a.pulr(7)
        for t, s in (('t_ok', 'OK'), ('t_bad', 'BAD')):
            a.label(t)
            a.w(*text(s), 0)
        # R4: a table of (register, value, address, pages, number), 0 at its end
        a.label('check')
        a.pshr(5)
        a.label('c_entry')
        a.mvi_(4, 1)
        a.tstr(1)
        a.beq('c_done')
        a.mvi_(4, 0)
        a.mvo_(0, 1)
        a.mvi_(4, 5)                            # the address
        a.mvi_(4, 2)                            # pages
        a.mvi_(4, 0)                            # the number
        a.pshr(4)
        a.label('c_page')
        a.pshr(0)
        a.mvii(256, 1)
        a.label('c_word')
        a.cmp_(5, 0)
        a.beq('c_ok')
        a.mvii(1, 3)
        a.mvo(3, VAR_BAD)
        a.mvo(3, VAR_ANY)
        a.label('c_ok')
        a.addi(STEP, 0)
        a.decr(1)
        a.bne('c_word')
        a.pulr(0)
        a.incr(0)
        a.decr(2)
        a.bne('c_page')
        a.pulr(4)
        a.b('c_entry')
        a.label('c_done')
        a.pulr(7)
        a.label('fill')
        a.mvo_(0, 4)
        a.addi(STEP, 0)
        a.decr(1)
        a.bne('fill')
        a.jr(5)
        a.label('verify')                       # R2: the bits that stay
        a.pshr(5)
        a.label('ver')
        a.movr(0, 3)
        a.w(0x180 | 2 << 3 | 3)                 # ANDR R2,R3
        a.cmp_(4, 3)
        a.beq('ver_ok')
        a.mvii(1, 3)
        a.mvo(3, VAR_BAD)
        a.mvo(3, VAR_ANY)
        a.label('ver_ok')
        a.addi(STEP, 0)
        a.decr(1)
        a.bne('ver')
        a.pulr(7)
        for t, s in self.texts:
            a.label(t)
            a.w(*text(s), 0)
        for t, rows in getattr(self, 'tables', []):
            a.label(t)
            for r in rows:
                a.w(*r)
            a.w(0)
        assert a.at <= 0x5000 + room, 'the program is %d words' % (a.at - 0x5000)
        m = a.done()
        return [m.get(0x5000 + i, 0xFFFF) for i in range(room)]


# ---- the files -----------------------------------------------------------------------------
def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = (c << 1 ^ 0x1021 if c & 0x8000 else c << 1) & 0xFFFF
    return bytes((c >> 8, c & 255))


def be(words):
    return b''.join(bytes((w >> 8, w & 255)) for w in words)


def rom(segments, access):
    """segments: (first page, words); access: {2K window (0-31): (nibble, first page, last page in it)}"""
    out = bytes((0xA8, len(segments), len(segments) ^ 0xFF))
    for first, words in segments:
        body = bytes((first, first + len(words) // 256 - 1)) + be(words)
        out += body + crc16(body)
    table = bytearray(16) + bytearray(b'\x07' * 32)
    for w, (nib, lo, hi) in access.items():
        table[w >> 1] |= nib << (4 * (w & 1))
        table[16 + (w >> 1) + 16 * (w & 1)] = lo << 4 | hi
    return out + bytes(table) + crc16(table)


def windows(first, last, nib):
    return {w: (nib, 0, 7) for w in range(first >> 11, (last >> 11) + 1)}


files, out = [], None


def put(name, data, cfg=None, end='ALL OK', seconds=0):
    with open(os.path.join(out, name), 'wb') as f:
        f.write(data)
    if cfg:
        with open(os.path.join(out, name.rsplit('.', 1)[0] + '.cfg'), 'w', newline='\r\n') as f:
            f.write(cfg)
    files.append('%s %d %s' % (name, seconds, end))


def patterns(first, n):
    return [w for k in range(n) for w in pattern(first + k)]


# ---- flat ----------------------------------------------------------------------------------
def flat_rom(name, ranges, title):
    c = Cart(title)
    segs, num, entries = [], 1, []
    for first, last in ranges:
        n = (last - first + 1) >> 8
        entries.append((None, 0, first, n, num))
        segs.append((first >> 8, patterns(num, n)))
        num += n
    for i, e in enumerate(entries):
        c.test('$%04X %dK' % (e[2], e[3] // 4))
        c.check([e])
        c.write(0x0F0F, e[2] + 5)               # a write to ROM does nothing
        c.check([(None, 0, e[2], 1, e[4])])
        c.end()
    access = {}
    for first, last in [(0x5000, 0x5FFF)] + ranges:
        for p in range(first >> 8, (last >> 8) + 1):
            nib, lo, hi = access.get(p >> 3, (1, p & 7, p & 7))
            access[p >> 3] = (1, min(lo, p & 7), max(hi, p & 7))
    data = rom([(0x50, c.finish())] + segs, access)
    put(name, data, seconds=10)
    return data


# ---- a .rom's RAM, 8 and 16 bits ------------------------------------------------------------
def ram_rom():
    c = Cart('ROM FILE RAM')
    c.test('16 BIT RAM')
    c.fill(0x8000, 0x800)
    c.end()
    c.test('8 BIT RAM')
    c.fill(0xD000, 0x800, 0xFF)
    c.end()
    c.test('RAM IN PART')                       # $9000-$97FF: only its pages 2 to 5
    c.fill(0x9200, 0x400)
    c.write(0x1111, 0x91FF)
    c.write(0x2222, 0x9600)
    c.same(0x9000, 0x200, 0xFFFF)
    c.same(0x9600, 0x200, 0xFFFF)
    c.end()
    c.test('LOADED RAM')                        # RAM the file fills: read, then written
    c.check([(None, 0, 0xB000, 8, 40)])
    c.fill(0xB000, 0x800)
    c.end()
    c.test('READ ONLY')
    c.write(0x0000, 0xA080)
    c.write(0x0000, 0xAFFF)
    c.check([(None, 0, 0xA000, 16, 1)])
    c.end()
    c.test('NO READS')                          # loaded, but the table gives it no reads
    c.same(0xC000, 0x800, 0xFFFF)
    c.end()
    access = {**windows(0x5000, 0x5FFF, 1), **windows(0x8000, 0x87FF, 3), **windows(0xD000, 0xD7FF, 7),
              **windows(0xA000, 0xAFFF, 1), **windows(0xB000, 0xB7FF, 3), 0x9000 >> 11: (3, 2, 5)}
    put('ram.rom', rom([(0x50, c.finish()), (0xA0, patterns(1, 16)), (0xB0, patterns(40, 8)), (0xC0, patterns(60, 8))],
                       access), seconds=10)


# ---- the Intellicart's banks -----------------------------------------------------------------
def bank_code(c, where, other_reg, other_value, other_at):
    """a routine for a bank at bus address `where`: picks another window's bank, and brings its first word back in R0"""
    a = Asm(where)
    a.mvii(other_value, 1)
    a.mvo(1, other_reg)
    a.mvi(other_at, 0)
    a.jr(5)
    m = a.done()
    return [m[where + i] for i in range(len(m))]


def icart(name, cfg):
    """windows $A000-$AFFF and $C000-$CFFF over all 64K words; $E000-$E7FF banked and writable"""
    c = Cart('INTELLICART BANKS')
    a = c.a
    code_at = 0x50                              # (pages $50-$5F of its memory: the program)
    image = [pattern(p + 1) for p in range(256)]
    rooms = [b for b in range(0, 256, 8) if b >> 4 != 5]
    for reg, at, n in ((0x4A, 0xA000, 'BANKS LOW'), (0x5A, 0xA800, 'BANKS HIGH'), (0x4C, 0xC000, 'OTHER WINDOW')):
        c.test(n)
        c.check([(reg, b, at, 8, b + 1) for b in rooms])
        c.end()
    c.test('ANY PAGE')                          # a bank needn't start on 8
    c.check([(0x4A, b, 0xA000, 8, b + 1) for b in (0x03, 0x61, 0x9F, 0xE5)])
    c.check([(0x4A, 0xFC, 0xA000, 4, 0xFD), (0x4A, 0xFC, 0xA400, 4, 1)])        # and wraps
    c.end()
    c.test('TWO WINDOWS')
    c.write(0x80, 0x4A)
    c.write(0x90, 0x4C)
    c.check([(None, 0, 0xA000, 8, 0x81), (None, 0, 0xC000, 8, 0x91)])
    c.end()
    # code in a bank at $A000 that switches $C000, for several pairs
    c.test('FROM A BANK')
    for k, b in enumerate((0x08, 0x38, 0xB8)):
        to = (0xC8, 0xD8, 0xF0)[k]
        code = bank_code(c, 0xA100, 0x4C, to, 0xC000)
        image[b + 1] = code + image[b + 1][len(code):]
        c.write(b, 0x4A)
        a.jsr(0xA100)
        ok = c.new('ok')
        a.cmpi(0x8000 + to + 1, 0)
        a.beq(ok)
        a.jsr('miss')
        a.label(ok)
    c.end()
    if not cfg:
        c.test('BANKED RAM')                    # through $E000, read through $A000
        for b in (0x18, 0x68, 0xE8):
            c.write(b, 0x4E)
            c.fill(0xE000, 0x800)
        c.write(0x68, 0x4A)
        a.mvii(0xA000, 4)
        a.mvii(0x800, 1)
        a.mvii(0xA5C3, 0)
        a.mvii(0xFFFF, 2)
        a.jsr('verify')
        c.end()
    # (the pages with code in them aren't patterns: checked only where they are)
    prog = c.finish()
    patched = {0x09, 0x39, 0xB9}
    for t in range(len(c.tables)):              # leave those banks out of the tables
        pass
    for p in range(16):
        image[code_at + p] = prog[p * 256:p * 256 + 256]
    return c, image, patched


def icart_files():
    for cfg in (False, True):
        # the checked banks can't be the ones with code: make the program twice, the second time without them
        real = Cart.check
        bad = {0x08, 0x38, 0xB8}

        def check(self, entries, real=real):
            keep = [e for e in entries if not (e[0] in (0x4A, 0x5A, 0x4C) and any(0 <= q - (e[4] - 1) < e[3] for q in (b + 1 for b in bad)))]
            real(self, keep)
        Cart.check = check
        c, image, _ = icart('x', cfg)
        Cart.check = real
        words = [w for p in image for w in p]
        if not cfg:
            access = {**windows(0x5000, 0x5FFF, 1), **windows(0xA000, 0xAFFF, 9), **windows(0xC000, 0xC7FF, 9),
                      **windows(0xE000, 0xE7FF, 11)}
            # (256 pages can't be one segment: its first and last page are bytes, which they fit)
            put('icart.rom', rom([(0, words[:0x8000]), (0x80, words[0x8000:])], access), seconds=20)
        else:
            put('icart.bin', be(words), '''; the same through a .cfg
[mapping]
$5000 - $5FFF = $5000
[preload]
$0000 - $4FFF = $0000
$6000 - $FFFF = $6000
[bankswitch]
$A000 - $AFFF
$C000 - $C7FF
''', seconds=20)


# ---- pages flipped as the ECS does -----------------------------------------------------------
def paged(name, title, segs, extra='', jlp=False, ecs=None, memattr=''):
    """segs: {4K: pages}; each page's last 256 words have a routine that flips another 4K"""
    c = Cart(title)
    a = c.a
    lines = ['[mapping]', '$0000 - $0FFF = $5000']
    data, num, off, entries, jumps = [], 1, 0x1000, {}, []
    order = [(s, y) for s in sorted(segs) for y in segs[s]]
    first = {}
    for s, y in order:
        first[s, y] = num
        num += 15
    for k, (s, y) in enumerate(order):
        # the routine at $sF00 picks the next one's page of another 4K, and reads its first word
        s2, y2 = next(((p, q) for p, q in order[k + 1:] + order if p != s), (None, None))
        body = patterns(first[s, y], 15)
        if s2 is not None:
            code = bank_code(c, s << 12 | 0xF00, s2 << 12 | 0xFFF, s2 << 12 | 0xA50 | y2, s2 << 12)
            jumps.append((s, y, 0x8000 + first[s2, y2]))
        else:
            code = []
        data += body + code + [0xFFFF] * (256 - len(code))
        lines.append('$%05X - $%05X = $%X000 PAGE %X' % (off, off + 0xFFF, s, y))
        off += 0x1000
        entries.setdefault(s, []).append((s << 12 | 0xFFF, s << 12 | 0xA50 | y, s << 12, 15, first[s, y]))
    if memattr:
        lines += ['[memattr]', memattr]
    if jlp or extra:
        lines += ['[vars]', 'name = "%s"' % title, 'year = 2026'] + ([extra] if extra else [])
    rows = sorted(entries)
    for i in range(0, len(rows), 3):            # three 4Ks a line
        c.test(' '.join('$%X000' % s for s in rows[i:i + 3])[:16])
        for s in rows[i:i + 3]:
            c.check(entries[s])
        c.end()
    c.test('ALL PAGES JUMP')
    for s, y, want in jumps[::max(1, len(jumps) // 24)]:
        c.write(s << 12 | 0xA50 | y, s << 12 | 0xFFF)
        a.jsr(s << 12 | 0xF00)
        ok = c.new('ok')
        a.cmpi(want, 0)
        a.beq(ok)
        a.jsr('miss')
        a.label(ok)
    c.end()
    c.test('EMPTY PAGE')                        # a page with no ROM, and a write that isn't a flip
    s = next((s for s in rows if len(segs[s]) < 16), None)
    if s is not None:
        y = next(y for y in range(15, -1, -1) if y not in segs[s] and not (ecs and (s, y) in ((2, 1), (7, 0), (14, 1))))
        c.write(s << 12 | 0xA50 | y, s << 12 | 0xFFF)
        c.same(s << 12, 0x100, 0xFFFF)
    s = rows[-1]
    r, v, at, n, nm = entries[s][0]
    c.write(v, r)
    c.write(v ^ 0x1001, r)
    c.write(v + 1, r - 1)
    c.check([(None, 0, at, 2, nm)])
    c.end()
    if memattr and not jlp:
        c.test('8 BIT RAM')
        c.fill(0x8100, 0x200, 0xFF)
        c.end()
    if ecs:
        c.test('THE ECS ROM')
        for s, y, k in ((2, 1, 0), (7, 0, 1), (14, 1, 2)):
            words = [ecs[i] << 8 | ecs[i + 1] for i in range(k * 0x2000, k * 0x2000 + 0x2000, 2)]
            c.write(s << 12 | 0xA50 | y, s << 12 | 0xFFF)
            top = c.new('sum')
            a.mvii(s << 12, 4)
            a.mvii(0x1000, 1)
            a.clrr(0)
            a.label(top)
            a.add_(4, 0)
            a.decr(1)
            a.bne(top)
            ok = c.new('ok')
            a.cmpi(sum(words) & 0xFFFF, 0)
            a.beq(ok)
            a.jsr('miss')
            a.label(ok)
        c.end()
    if jlp:
        jlp_tests(c, flash='jlp_flash' in extra, under='$8000' in memattr)
    put(name, be(c.finish() + data), '\n'.join(lines) + '\n', seconds=5 + len(order) // 4)


# ---- JLP -------------------------------------------------------------------------------------
def signed(v):
    return v - 0x10000 if v & 0x8000 else v


def jlp_tests(c, flash=False, rows=32, under=False):
    a = c.a
    c.test('JLP RAM')
    c.fill(0x8040, 0x1F40)
    c.end()
    c.test('MULTIPLY DIVIDE')
    rnd = random.Random(1610)
    for k in range(6):
        for i in range(4):
            p, q = ((rnd.getrandbits(16), rnd.getrandbits(16)), (0xFFFF, 0x8001))[i == 3]
            if k >= 4:
                q = q >> rnd.randrange(12) or 1
            c.write(p, 0x9F80 + 2 * k)
            c.write(q, 0x9F81 + 2 * k)
            if k < 4:
                r = (signed(p) if k in (0, 1) else p) * (signed(q) if k in (0, 2) else q)
                lo, hi = r & 0xFFFF, r >> 16 & 0xFFFF
            else:
                x, y = (signed(p), signed(q)) if k == 4 else (p, q)
                lo = abs(x) // abs(y) * (1 if (x < 0) == (y < 0) else -1)
                hi = x - lo * y
            c.is_(0x9F8E, lo & 0xFFFF)
            c.is_(0x9F8F, hi & 0xFFFF)
    c.end()
    c.test('CRC AND RANDOM')
    crc = 0
    c.write(0, 0x9FFD)
    for v in (0x1610, 0xFFFF, 0x0001):
        c.write(v, 0x9FFC)
        crc ^= v
        for _ in range(16):
            crc = crc >> 1 ^ (0xAD52 if crc & 1 else 0)
    c.is_(0x9FFD, crc)
    a.mvi(0x9FFE, 0)
    a.mvi(0x9FFE, 1)
    a.cmpr(0, 1)
    ok = c.new('ok')
    a.bne(ok)
    a.jsr('miss')
    a.label(ok)
    c.end()
    if flash:
        c.test('FLASH')

        def command(at, key, ram, row):
            c.write(ram, 0x8025)
            c.write(row, 0x8026)
            c.write(key, at)

        def filled(at, start, mask=0xFFFF):
            a.mvii(at, 4)
            a.mvii(96, 1)
            a.mvii(start, 0)
            a.mvii(mask, 2)
            a.jsr('verify')
        c.is_(0x8024, rows - 1)
        command(0x802F, 0xBEEF, 0, rows - 1)
        for row, start in ((rows - 1, 0x1111), (rows - 8, 0x2222)):
            a.mvii(0x8100, 4)
            a.mvii(96, 1)
            a.mvii(start, 0)
            a.jsr('fill')
            command(0x802D, 0xC0DE, 0x8100, row)
        command(0x802D, 0xC0DE, 0x8100, rows - 1)       # not empty: dropped
        command(0x802E, 0xDEC0, 0x8200, rows - 1)
        filled(0x8200, 0x1111)
        command(0x802E, 0xDEC0, 0x8200, rows - 8)
        filled(0x8200, 0x2222)
        command(0x802E, 0xDEC0, 0x8200, rows)           # no such row
        filled(0x8200, 0x2222)
        command(0x802E, 0xDEC0, 0x8200, rows - 2)       # an empty one
        c.same(0x8200, 96, 0xFFFF)
        command(0x802F, 0xBEEF, 0, rows - 3)
        command(0x802E, 0xDEC0, 0x8200, rows - 1)
        c.same(0x8200, 96, 0xFFFF)
        c.end()
    c.test('JLP OFF AND ON')
    c.write(0x1234, 0x9000)
    c.write(0x6A7A, 0x8034)
    c.write(0x4321, 0x9000)
    if under:                                   # the .cfg's own 8-bit RAM, there while JLP is off
        c.is_(0x9000, 0x21)
        c.fill(0x8100, 0x1000, 0xFF)
    else:
        c.same(0x9000, 16, 0xFFFF)
    c.write(0x4A5A, 0x8033)
    c.is_(0x9000, 0x1234)
    c.end()
    c.test('CODE IN JLP RAM')
    for at in (0x8050, 0x8FFC, 0x9F00):         # MVII #n,R0 / INCR R0 / JR R5
        for i, w in enumerate((0x2B8, at, 0x008, 0x0AF)):
            c.write(w, at + i)
        a.jsr(at)
        ok = c.new('ok')
        a.cmpi(at + 1, 0)
        a.beq(ok)
        a.jsr('miss')
        a.label(ok)
    c.end()


def jlp_rom():
    c = Cart('JLP IN A ROM')
    jlp_tests(c)
    put('jlp.rom', rom([(0x50, c.finish())], windows(0x5000, 0x5FFF, 1)), seconds=10)


def saves():
    """counts its runs in the flash's last row: RUN 1, then RUN 2 with its save kept"""
    c = Cart('SAVES')
    a = c.a

    def command(at, key, row):
        for v, r in ((0x8100, 0x8025), (row, 0x8026), (key, at)):
            c.write(v, r)
    command(0x802E, 0xDEC0, 31)
    a.mvi(0x8100, 0)
    a.incr(0)                                   # (empty: $FFFF, so 0)
    a.pshr(0)
    a.mvii(0x8100, 4)
    a.mvii(96, 1)
    a.label('row')
    a.mvo_(0, 4)
    a.decr(1)
    a.bne('row')
    command(0x802F, 0xBEEF, 31)
    command(0x802D, 0xC0DE, 31)
    command(0x802D, 0xC0DE, 24)                 # (and another, which isn't written again)
    c.test('FLASH KEPT')
    c.end()
    a.pulr(0)
    a.addi(ord('1') - 32, 0)
    for _ in range(3):
        a.addr(0, 0)
    a.addi(7, 0)
    a.mvo(0, 0x200 + 10 * 20)
    put('saves.bin', be(c.finish()), '[mapping]\n$0000 - $0FFF = $5000\n[vars]\njlp=3\njlp_flash=4\n', end='-')


# ---- a .cfg with parts of pages ---------------------------------------------------------------
def parts():
    c = Cart('PARTS OF PAGES')
    data = [None] * 0x1000
    lines = ['[MAPPING]   ; names in any case', '$0000-$0fff=$5000']
    ranges = ((0xC040, 0xCFFF), (0x8140, 0x8FFF), (0x4810, 0x4FFF), (0x2100, 0x2FFF), (0xD000, 0xFFFF))
    for k, (lo, hi) in enumerate(ranges):
        start, n = 0x9000 + 0x111 * k, hi - lo + 1
        words = [(start + i * STEP) & 0xFFFF for i in range(n)]
        lines.append('\t$%x - $%x = $%X ; part %d' % (len(data), len(data) + n - 1, lo, k))
        c.test('$%04X TO $%04X' % (lo, hi))
        a = c.a
        a.mvii(lo, 4)
        a.mvii(n, 1)
        a.mvii(start, 0)
        a.mvii(0xFFFF, 2)
        a.jsr('verify')
        if lo & 255:
            c.same(lo & 0xFF00, lo & 255, 0xFFFF)
        c.end()
        data += words
    c.test('RAM AT $8040')
    c.fill(0x8040, 0xC0)
    c.write(0, 0x803F)
    c.same(0x8000, 0x40, 0xFFFF)
    c.end()
    c.test('NOT OVER ROM')
    c.write(0, 0x8140)
    c.is_(0x8140, 0x9111)
    c.end()
    prog = c.finish()
    lines += ['', '[memattr]', '$8040 - $80FF = RAM 16', '[disasm]', 'something else', '[vars]', 'name="Parts"']
    put('parts.bin', be(prog + data[0x1000:]), '\n'.join(lines) + '\n', seconds=10)


def halves():
    """pages that don't fill their 4K: half ones at $4800, and parts of one at $D000, with flat ROM at its end"""
    c = Cart('PART BANKS')
    data, lines = [], ['[mapping]', '$0000 - $0FFF = $5000']

    def add(lo, hi, page):
        start, n = 0x8001 + 0x123 * len(lines), hi - lo + 1
        at = 0x1000 + len(data)
        lines.append('$%X - $%X = $%X' % (at, at + n - 1, lo) + ('' if page is None else ' PAGE %X' % page))
        data.extend((start + i * STEP) & 0xFFFF for i in range(n))
        return start

    def see(lo, hi, start):
        a = c.a
        a.mvii(lo, 4)
        a.mvii(hi - lo + 1, 1)
        a.mvii(start, 0)
        a.mvii(0xFFFF, 2)
        a.jsr('verify')
    c.test('HALF AT $4800')
    got = [(y, add(0x4800, 0x4FFF, y)) for y in (0, 1, 9)]
    for y, start in got + got[:1]:
        c.write(0x4A50 | y, 0x4FFF)
        see(0x4800, 0x4FFF, start)
    c.end()
    c.test('PARTS AT $D000')
    flat = add(0xDE80, 0xDFFF, None)
    spans = {1: (0xD000, 0xD5FF), 2: (0xD040, 0xDC9F), 0xF: (0xD733, 0xD744)}
    got = [(y, *v, add(*v, y)) for y, v in spans.items()]
    for y, lo, hi, start in got:
        c.write(0xDA50 | y, 0xDFFF)
        see(lo, hi, start)
        see(0xDE80, 0xDFFF, flat)
        c.same(0xDD00, 0x180, 0xFFFF)
        if lo & 255:
            c.same(lo & 0xFF00, lo & 255, 0xFFFF)
    c.end()
    put('halves.bin', be(c.finish() + data), '\n'.join(lines), seconds=5)      # (no end of line on the last one)


# ---- speed: code all over the PSRAM -----------------------------------------------------------
def heavy(name, pages, jumpy):
    """a screen that changes all the time, and code that never comes back to the same words soon: straight through every
    page of every 4K with table reads from far off (jumpy: a jump in every cache line instead)"""
    c = Cart('SPEED')
    a = c.a
    rnd = random.Random(1)
    segs = (0xA, 0xB, 0xC, 0xD)
    lines = ['[mapping]', '$0000 - $0FFF = $5000']
    order = [(s, y) for y in range(pages) for s in segs]
    data, off = [], 0x1000
    for k, (s, y) in enumerate(order):
        s2, y2 = order[(k + 1) % len(order)]
        b, base = Asm(s << 12), s << 12
        flip = lambda: (b.mvii(s2 << 12 | 0xA50 | y2, 0), b.mvo(0, s2 << 12 | 0xFFF), b.j(s2 << 12))
        if jumpy:
            spots = list(range(8, 0xFC0, 8))    # 8 words: every other line, so no jump's words help another's
            rnd.shuffle(spots)
            b.j(base + spots[0])
            for i, p in enumerate(spots):
                b.org(base + p)
                if i % 16 == 0:
                    b.mvo(i & 7, 0x35E)
                if i + 1 < len(spots):
                    b.j(base + spots[i + 1])
                else:
                    flip()
        else:
            b.mvii(base + rnd.randrange(0xF00), 4)
            while b.at < base + 0xFC0:
                r = rnd.randrange(6)
                if r == 0: b.mvi_(4, rnd.randrange(3))
                elif r == 1: b.addr(rnd.randrange(3), rnd.randrange(3))
                elif r == 2: b.mvi(base + rnd.randrange(0xF00), rnd.randrange(3))
                elif r == 3: b.addi(rnd.getrandbits(16), rnd.randrange(3))
                elif r == 4: b.mvo(rnd.randrange(3), 0x310 + rnd.randrange(16))
                else: b.mvii(base + rnd.randrange(0xF00), 4)
                if rnd.randrange(40) == 0: b.mvo(rnd.randrange(3), 0x214 + rnd.randrange(200))
            flip()
        m = b.done()
        data += [m.get(base + i, 0x34) for i in range(0x1000)]
        lines.append('$%05X - $%05X = $%X000 PAGE %X' % (off, off + 0xFFF, s, y))
        off += 0x1000
    a.j(0xA000)
    put(name, be(c.finish() + data), '\n'.join(lines) + '\n', end='-')


def game(name, pages, stretch):
    """a big game's work: a stretch of code in one bank, then a flip to another and a jump there, all the time; each
    bank's stretch copies a card and a run of the screen from its own graphics, and calls a routine in flat ROM"""
    c = Cart('SPEED')
    a = c.a
    rnd = random.Random(2)
    segs = (0xA, 0xB, 0xC, 0xD, 0xE, 0xF)
    order = [(s, y) for y in range(pages) for s in segs]
    rnd.shuffle(order)
    lines, data, off = ['[mapping]', '$0000 - $0FFF = $5000'], [], 0x1000
    parts_ = 0x800 // (stretch * 2 + 60)        # stretches in a bank, in its first half; its graphics in the other
    for k, (s, y) in enumerate(order):
        base = s << 12
        b = Asm(base)
        for i in range(parts_):
            b.org(base + i * (0x800 // parts_))
            # (round all the banks once for each stretch; the next bank in another 4K)
            n = next(q for q in range(k + 1, k + 2 * len(order)) if order[q % len(order)][0] != s)
            s2, y2 = order[n % len(order)]
            i2 = (i + (n >= len(order))) % parts_
            b.mvii(base + 0x800 + rnd.randrange(0x780), 4)
            b.mvii(0x3800 + 8 * rnd.randrange(64), 5)
            for _ in range(8):
                b.mvi_(4, 0)
                b.mvo_(0, 5)
            b.mvii(0x200 + 20 * rnd.randrange(1, 11), 5)
            for _ in range(4):
                b.mvi_(4, 0)
                b.andi(0x17FF, 0)
                b.mvo_(0, 5)
            for _ in range(stretch):
                r = rnd.randrange(5)
                if r == 0: b.mvi_(4, 1)
                elif r == 1: b.addr(1, 2)
                elif r == 2: b.mvi(base + 0x800 + rnd.randrange(0x800), 1)
                elif r == 3: b.xorr(2, 1)
                else: b.mvo(1, 0x310 + rnd.randrange(16))
            b.mvii(s2 << 12 | 0xA50 | y2, 0)
            b.mvo(0, s2 << 12 | 0xFFF)
            b.j((s2 << 12) + i2 * (0x800 // parts_))
        m = b.done()
        data += [m.get(base + i, 0x34) for i in range(0x800)] + [rnd.getrandbits(16) for _ in range(0x800)]
        lines.append('$%05X - $%05X = $%X000 PAGE %X' % (off, off + 0xFFF, s, y))
        off += 0x1000
    s, y = order[0]
    c.write(s << 12 | 0xA50 | y, s << 12 | 0xFFF)
    a.j(s << 12)
    put(name, be(c.finish() + data), '\n'.join(lines) + '\n', end='-')


def main():
    global out
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    ecs = open(sys.argv[2], 'rb').read() if len(sys.argv) > 2 else None
    flat_rom('flat80.rom', [(0x6000, 0x6FFF), (0x8000, 0xFFFF)], 'FLAT 80K')
    whole = flat_rom('flat106.rom', [(0x0400, 0x04FF), (0x2000, 0x2FFF), (0x4000, 0x4FFF), (0x6000, 0x7FFF), (0x8000, 0xFFFF)],
                     'FLAT 106K')
    ram_rom()
    icart_files()
    jlp_rom()
    parts()
    halves()
    saves()
    # paged, by the file's size: 8K for the program and 8K a page. 200K is the biggest game anyone sells (TNT Cowboy,
    # which has RAM of its own under JLP's too), 512K JLP's board's most, 1 MB the LTO Flash's, and the last one all
    # the pages there are but $5000's, where the program is.
    paged('paged200.bin', 'PAGED 200K', {0xA: range(10), 0xC: range(8), 0xF: range(6)}, 'jlp = 3\njlp_flash = 4', jlp=True,
          memattr='$8000 - $9FFF = RAM 8')
    paged('paged256.bin', 'PAGED 256K', {0xA: range(8), 0xB: range(8), 0xE: [0, *range(2, 16)]}, 'jlp = 1', jlp=True)
    paged('paged512.bin', 'PAGED 512K', {0xA: range(16), 0xB: range(16), 0xE: [0, *range(2, 16)], 0xF: range(16)},
          memattr='$8100 - $82FF = RAM 8')
    paged('paged1024.bin', 'PAGED 1024K', {7: [0, *range(2, 16)], **{s: range(16) for s in (9, 10, 11, 12, 13, 14, 15)}})
    paged('paged1544.bin', 'PAGED 1544K', {s: range(16) for s in (2, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15)})
    if ecs:
        paged('pagedecs.bin', 'PAGED WITH ECS', {2: [0, 3], 7: [1, 2], 0xA: range(16), 0xE: [0, 5], 0xF: range(4)}, 'ecs = 1', ecs=ecs)
    heavy('straight.bin', 15, False)
    heavy('jumpy.bin', 15, True)
    game('game200.bin', 4, 60)
    game('game512.bin', 10, 20)
    # ones that must say why not
    put('nocfg.bin', be(patterns(1, 0x80)), end='no .cfg file')
    put('badline.bin', be(patterns(1, 0x80)), '[mapping]\n$0000 - $1FFF = $5000\n$2000 - $3FFF = $1000\n', end='its .cfg file')
    put('cc3.rom', b'\x41' + whole[1:], end='Cuttle Cart 3')
    put('lto.bin', be(patterns(1, 0x80)), '[mapping]\n$0000 - $1FFF = $5000\n[vars]\nlto_mapper = 1\n', end='LTO Flash game')
    with open(os.path.join(out, 'list.txt'), 'w') as f:
        f.write('\n'.join(files) + '\n')
    for name in files:
        n = name.split()[0]
        print('%8d %s' % (os.path.getsize(os.path.join(out, n)), n))


main()
