# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Parrot Cart
#
# cp1610asm.py -- a small CP1610 assembler for the test carts mkbig.py
# makes: a method for each instruction, words into a 64K map, labels by
# name. The opcodes are the ones src/cp1610.inc decodes.


class Asm:
    def __init__(self, org):
        self.mem, self.at, self.labels, self.fix = {}, org, {}, []

    def w(self, *words):
        for x in words:
            if isinstance(x, str):
                self.fix.append((self.at, 'abs', x))
                x = 0
            assert self.at not in self.mem, 'two words at $%04X' % self.at
            self.mem[self.at] = x & 0xFFFF
            self.at += 1

    def label(self, name):
        assert name not in self.labels, name
        self.labels[name] = self.at

    def org(self, at):
        self.at = at

    # immediate, direct, and through a register (R4 and R5 step, R6 is the stack)
    def mvii(self, v, d): self.w(0x2B8 | d, v)
    def addi(self, v, d): self.w(0x2F8 | d, v)
    def subi(self, v, d): self.w(0x338 | d, v)
    def cmpi(self, v, d): self.w(0x378 | d, v)
    def andi(self, v, d): self.w(0x3B8 | d, v)
    def xori(self, v, d): self.w(0x3F8 | d, v)
    def mvi(self, a, d): self.w(0x280 | d, a)
    def mvo(self, s, a): self.w(0x240 | s, a)
    def mvi_(self, m, d): self.w(0x280 | m << 3 | d)
    def mvo_(self, s, m): self.w(0x240 | m << 3 | s)
    def add_(self, m, d): self.w(0x2C0 | m << 3 | d)
    def cmp_(self, m, d): self.w(0x340 | m << 3 | d)
    def xor_(self, m, d): self.w(0x3C0 | m << 3 | d)
    # registers
    def movr(self, s, d): self.w(0x080 | s << 3 | d)
    def addr(self, s, d): self.w(0x0C0 | s << 3 | d)
    def subr(self, s, d): self.w(0x100 | s << 3 | d)
    def cmpr(self, s, d): self.w(0x140 | s << 3 | d)
    def xorr(self, s, d): self.w(0x1C0 | s << 3 | d)
    def clrr(self, d): self.xorr(d, d)
    def tstr(self, d): self.movr(d, d)
    def incr(self, d): self.w(0x008 | d)
    def decr(self, d): self.w(0x010 | d)
    def swap(self, d): self.w(0x040 | d)
    def pshr(self, s): self.mvo_(s, 6)
    def pulr(self, d): self.mvi_(6, d)
    def jr(self, s): self.movr(s, 7)
    def dis(self): self.w(3)
    def eis(self): self.w(2)

    def _j(self, kind, a):
        self.w(4)
        if isinstance(a, str):
            self.fix.append((self.at, 'j', a))
            a = 0
        self.w(kind | a >> 8 & 0xFC, a & 0x3FF)

    def j(self, a): self._j(0x300, a)
    def jsr(self, a): self._j(0x100, a)         # R5 has the way back

    def _b(self, cond, a):
        self.w(0x200 | cond)
        self.fix.append((self.at, 'b', a))
        self.w(0)

    def b(self, a): self._b(0, a)
    def beq(self, a): self._b(4, a)
    def bne(self, a): self._b(12, a)

    def done(self):
        for at, kind, name in self.fix:
            to = self.labels[name]
            if kind == 'abs':
                self.mem[at] = to
            elif kind == 'j':
                self.mem[at] |= to >> 8 & 0xFC
                self.mem[at + 1] = to & 0x3FF
            else:
                off = to - (at + 1)
                if off >= 0:
                    self.mem[at] = off
                else:
                    self.mem[at - 1] |= 0x20
                    self.mem[at] = -off - 1
        self.fix = []
        return self.mem
