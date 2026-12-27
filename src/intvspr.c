// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// intvspr.c -- the STIC's MOBs as the ColecoVision's sprites (intvspr.h).
#include "intvspr.h"

#include <string.h>

#include "intv.h"
#include "intvcv.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#define HOLD  90                    // frames in the picture after the last time it didn't fit
#define LINES 4                     // the console's sprites on a line

// a MOB's part of the console's screen: where its pixels are
typedef struct {
    uint8_t first, last;            // its lines with something in them
    uint8_t shift;                  // its first pixel with something in it
    bool odd;                       // that pixel is a pair's second
    uint8_t halves;                 // 2: the left sprites have something, 1: the right ones
    int16_t x, y;                   // its sprites' top left
} place_t;
static place_t at[INTV_MOBS];
static uint8_t hold[INTV_MOBS];     // frames each stays in the picture yet
static uint8_t line[INTV_H];        // the console's sprites on each line
static int used;                    // and in all
static uint8_t out;                 // the MOBs that are sprites this frame
uint32_t intvspr_moves, intvspr_frames_with;

// 17 of the STIC's pixels at most, bit 0 the left one and first in its
// pair, as the console's: bit 31 the left one
static uint32_t across(uint32_t px) {
    static const uint8_t two[16] = {0, 060, 010, 070, 006, 066, 016, 076, 001, 061, 011, 071, 007, 067, 017, 077};
    uint32_t c = 0;
    for (int at_ = 26; px; at_ -= 6, px >>= 4) c |= (uint32_t)two[px & 15] << at_;
    return c;
}
static uint32_t columns(int i, uint32_t row) {
    const uint32_t px = row >> at[i].shift;
    return at[i].odd ? across(px << 1) << 2 : across(px);
}

// where MOB i is; false when none of it shows
static bool place(int i) {
    const intv_mob_t *m = &intv_mob[i];
    if (!m->shown) return false;
    uint32_t any = 0;
    int first = -1, last = 0;
    for (int r = 0; r < m->lines; r++)
        if (m->rows[r]) {
            any |= m->rows[r];
            if (first < 0) first = r;
            last = r;
        }
    if (!any) return false;
    place_t *p = &at[i];
    p->first = (uint8_t)first;
    p->last = (uint8_t)last;
    p->shift = (uint8_t)__builtin_ctz(any);
    const int x = m->x + p->shift;  // (0 or more: the rest is under the border)
    p->odd = x & 1;
    p->x = (int16_t)(8 + (x >> 1) * 3 + (p->odd ? 2 : 0));
    p->y = (int16_t)(m->y + first);
    const uint32_t c = columns(i, any);
    p->halves = (uint8_t)((c >> 16 ? 2 : 0) | (c & 0xFFFF ? 1 : 0));
    return true;
}

// MOB i's sprites on (or off) the lines; false if there are too many
static bool lines(int i, int sign) {
    const place_t *p = &at[i];
    const int n = (p->halves & 1) + (p->halves >> 1), high = (p->last - p->first) / 16 + 1;
    bool ok = true;
    for (int y = p->y; y < p->y + high * 16 && y < INTV_H; y++) {
        line[y] = (uint8_t)(line[y] + sign * n);
        ok &= line[y] <= LINES;
    }
    used += sign * n * high;
    return ok && used <= NESCV_SPR_MAX;
}

// The rows of 8 pixels where MOB i, drawn into the picture, makes a third
// colour with the cards (and with the MOBs in front of it): what it gains
// as a sprite
static int gain(int i) {
    const intv_mob_t *m = &intv_mob[i];
    int g = 0;
    for (int r = at[i].first; r <= at[i].last; r++) {
        if (!m->rows[r]) continue;
        const uint8_t *px = intv_pic.px[m->y + r];
        int cell = -1;
        for (int k = 0; k < 16; k++) {
            if (!(m->rows[r] >> k & 1)) continue;
            const int x = m->x + k, c = ((x >> 1) * 3 + (x & 1) * 2) >> 3;
            if (c == cell) continue;
            cell = c;
            uint32_t set = 0;
            for (int x1 = (c * 8 / 3) * 2; x1 <= ((c * 8 + 7) / 3) * 2 + 1 && x1 < INTV_W; x1++) {
                set |= 1u << (px[x1] & 15);
                for (int f = 0; f < i; f++) {
                    const intv_mob_t *o = &intv_mob[f];
                    const int y = m->y + r - o->y, k1 = x1 - o->x;
                    if (o->shown && y >= 0 && y < o->lines && k1 >= 0 && k1 < 16 && (o->rows[y] >> k1 & 1)) set |= 1u << o->colour;
                }
            }
            set &= ~(1u << m->colour);
            if (set & (set - 1)) g++;
        }
    }
    return g;
}

// MOB i behind MOB f, which is in the picture: f's pixels are left clear in it
static void behind(int i, int f) {
    intv_mob_t *m = &intv_mob[i];
    const intv_mob_t *o = &intv_mob[f];
    const int dx = o->x - m->x, dy = o->y - m->y;
    if (dx <= -16 || dx >= 16) return;
    for (int r = 0; r < o->lines; r++)
        if (r + dy >= 0 && r + dy < m->lines) m->rows[r + dy] &= (uint16_t)~(dx >= 0 ? o->rows[r] << dx : o->rows[r] >> -dx);
}

// intv.c's hook, once a frame with the cards drawn: the MOBs that go into the picture
static uint8_t choose(void) {
    uint8_t here = 0, picture = 0;
    memset(line, 0, sizeof line);
    used = 0;
    for (int i = 0; i < INTV_MOBS; i++)
        if (place(i)) here |= (uint8_t)(1u << i);
    bool ok = true;
    for (int i = 0; i < INTV_MOBS; i++)
        if ((here >> i & 1) && !hold[i]) ok &= lines(i, 1);
    while (!ok) {
        // too many: of those on the full lines, the one that gains least
        int least = -1, least_gain = 0;
        for (int i = 0; i < INTV_MOBS; i++) {
            if (!(here >> i & 1) || hold[i]) continue;
            bool full = used > NESCV_SPR_MAX;
            for (int y = at[i].y; y <= at[i].y + (at[i].last - at[i].first) / 16 * 16 + 15 && y < INTV_H; y++) full |= line[y] > LINES;
            if (!full) continue;
            const int g = gain(i);
            if (least < 0 || g <= least_gain) least = i, least_gain = g;
        }
        hold[least] = HOLD;
        intvspr_moves++;
        lines(least, -1);
        ok = used <= NESCV_SPR_MAX;
        for (int y = 0; y < INTV_H; y++) ok &= line[y] <= LINES;
    }
    // the ones that wait: counted while they'd fit
    for (int i = 0; i < INTV_MOBS; i++) {
        if (!hold[i]) continue;
        if (here >> i & 1) {
            picture |= (uint8_t)(1u << i);
            if (!lines(i, 1)) {
                lines(i, -1);
                hold[i] = HOLD;
                continue;
            }
        }
        hold[i]--;
    }
    out = (uint8_t)(here & ~picture);
    if (picture) {
        intvspr_frames_with++;
        for (int i = 1; i < INTV_MOBS; i++)
            for (int f = 0; f < i && (out >> i & 1); f++)
                if (picture >> f & 1) behind(i, f);
    }
    return picture;
}

void intvspr_init(bool on) {
    memset(hold, 0, sizeof hold);
    out = 0;
    intvspr_moves = intvspr_frames_with = 0;
    intv_mob_hook = on ? choose : NULL;
}

void intvspr_give(nescv_t *e) {
    nescv_sprites_start(e);
    for (int i = 0; i < INTV_MOBS; i++) {
        if (!(out >> i & 1)) continue;
        const intv_mob_t *m = &intv_mob[i];
        const place_t *p = &at[i];
        for (int top = p->first; top <= p->last; top += 16)
            for (int half = 0; half < 2; half++) {
                if (!(p->halves >> (1 - half) & 1)) continue;
                uint16_t rows[16], any = 0;
                for (int r = 0; r < 16; r++) {
                    const uint32_t c = top + r <= p->last ? columns(i, m->rows[top + r]) : 0;
                    rows[r] = (uint16_t)(half ? c : c >> 16);
                    any |= rows[r];
                }
                if (any) nescv_sprite(e, p->x + 16 * half, p->y + top - p->first, intvcv_color[m->colour], rows);
            }
    }
}
