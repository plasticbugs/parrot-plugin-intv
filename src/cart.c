// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// cart.c -- a game file into the board's cart (cart.h).
//
// MAME loads a game from its software list (hash/intv.xml, intvecs.xml),
// which gives each piece of the ROM its address. A No-Intro .int file is
// those pieces one after the other, so the table below has, for each file
// whose pieces don't go where the size alone says, its CRC-32 and the
// pieces' addresses, from the software list. A file not in the table goes
// by its size, the way most of the list's games are laid out:
//
//   up to 8K words    at $5000
//   up to 12K         8K at $5000, the rest at $D000
//   up to 16K         8K at $5000, the rest at $9000
//   more              8K at $5000, 8K at $9000, 4K at $D000, the rest at $F000
//
// A .rom (Intellicart) file says where its pieces go itself, as MAME reads
// it (bus/intv/slot.cpp, load_fullpath).
#include "cart.h"

#include <string.h>

typedef struct {
    uint32_t crc;
    uint8_t type, n;
    uint8_t seg[4][2];          // address >> 8, words >> 8
} layout_t;

// the software list's layouts that the size doesn't give
static const layout_t table[] = {
    {0x13ff363c, INTV_STD, 1, {{0x48, 0x20}}},                                   // Atlantis
    {0xc047d487, INTV_STD, 1, {{0x48, 0x20}}},                                   // Beauty & the Beast
    {0x999cceed, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // Bump 'n' Jump
    {0xd5363b8c, INTV_STD, 1, {{0x60, 0x20}}},                                   // Centipede
    {0x4cc46a04, INTV_STD, 2, {{0x50, 0x20}, {0xd0, 0x20}}},                     // Championship Tennis
    {0x4b23a757, INTV_STD, 1, {{0x50, 0x30}}},                                   // Congo Bongo
    {0xd8f99aa2, INTV_STD, 1, {{0x50, 0x30}}},                                   // Defender
    {0x5e6a8cd8, INTV_STD, 1, {{0x48, 0x20}}},                                   // Demon Attack
    {0xa3acd160, INTV_STD, 2, {{0x50, 0x20}, {0xd0, 0x20}}},                     // Demonstration Cartridge - Green
    {0x159af7f7, INTV_STD, 3, {{0x50, 0x20}, {0x70, 0x10}, {0x90, 0x10}}},       // Dig Dug
    {0xce8fc699, INTV_GFACT, 4, {{0x50, 0x20}, {0x90, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},   // Game Factory
    {0xff83ff80, INTV_STD, 3, {{0x50, 0x20}, {0x90, 0x30}, {0xd0, 0x10}}},       // Hover Force
    {0x7217ca7b, INTV_STD, 1, {{0x70, 0x10}}},                                   // IMI Test Cartridge
    {0xee5f1be2, INTV_STD, 2, {{0x50, 0x20}, {0xd0, 0x10}}},                     // The Jetsons' Ways with Words (ECS)
    {0x4422868e, INTV_STD, 2, {{0x50, 0x20}, {0xd0, 0x20}}},                     // King of the Mountain
    {0x3825c25b, INTV_RAM, 1, {{0x50, 0x20}}},                                   // Land Battle
    {0xf3b0c759, INTV_STD, 2, {{0x50, 0x20}, {0xd0, 0x20}}},                     // Magic Carousel
    {0x573b9b6d, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // Masters of the Universe
    {0xe806ad91, INTV_STD, 1, {{0x48, 0x20}}},                                   // Microsurgeon
    {0xe5d1a8d2, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // Number Jumble (ECS)
    {0xa21c31c3, INTV_STD, 1, {{0x50, 0x30}}},                                   // Pac-Man
    {0xc1f1ca74, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // Thunder Castle
    {0x752fd927, INTV_RAM, 1, {{0x50, 0x20}}},                                   // USCF Chess
    {0x15d9d27a, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // World Cup Football
    {0xc2063c08, INTV_WSMLB, 4, {{0x50, 0x20}, {0xd0, 0x20}, {0xf0, 0x10}, {0xf0, 0x10}}},   // World Series Major League Baseball (ECS)
    {0x752b73dd, INTV_STD, 3, {{0x50, 0x20}, {0xd0, 0x10}, {0xf0, 0x10}}},       // Yogi's Frustration
};

// games that need the ECS (MAME's intvecs list), by CRC
static const uint32_t ecs_games[] = {
    0xee5f1be2, // The Jetsons' Ways with Words
    0xff68aa22, // Melody Blaster
    0x9d57498f, // Mind Strike
    0xe5d1a8d2, // Number Jumble
    0xe9e3f60d, // Scooby Doo's Maze Chase
    0xc2063c08, // World Series Major League Baseball
    0xce8fc699, // Game Factory
};

// the system's own ROMs: not games
static const uint32_t bios[] = {
    0xcbce86f7, // EXEC
    0xea552a22, // Sears Super Video Arcade EXEC
    0x683a4158, // GROM
    0x0de7579d, // Intellivoice (SP0256-012)
    0xea790a06, // ECS EXEC-BASIC
};

uint32_t cart_crc32(uint32_t crc, const uint8_t *p, size_t n) {
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

static void size_layout(uint32_t words, layout_t *l) {
    const uint8_t pages = (uint8_t)((words + 255) >> 8);
    l->type = INTV_STD;
    if (pages <= 0x20) {
        l->n = 1;
        l->seg[0][0] = 0x50, l->seg[0][1] = pages;
    } else if (pages <= 0x30) {
        l->n = 2;
        l->seg[0][0] = 0x50, l->seg[0][1] = 0x20;
        l->seg[1][0] = 0xd0, l->seg[1][1] = (uint8_t)(pages - 0x20);
    } else if (pages <= 0x40) {
        l->n = 2;
        l->seg[0][0] = 0x50, l->seg[0][1] = 0x20;
        l->seg[1][0] = 0x90, l->seg[1][1] = (uint8_t)(pages - 0x20);
    } else {
        l->n = 4;
        l->seg[0][0] = 0x50, l->seg[0][1] = 0x20;
        l->seg[1][0] = 0x90, l->seg[1][1] = 0x20;
        l->seg[2][0] = 0xd0, l->seg[2][1] = 0x10;
        l->seg[3][0] = 0xf0, l->seg[3][1] = (uint8_t)(pages - 0x50 > 0x10 ? 0x10 : pages - 0x50);
    }
}

// big-endian words in place
static void swap_words(uint16_t *w, size_t n) {
    uint8_t *b = (uint8_t *)w;
    for (size_t i = 0; i < n; i++) w[i] = (uint16_t)(b[2 * i] << 8 | b[2 * i + 1]);
}

int cart_load(intv_cart_t *c, uint16_t *buf, size_t bytes, size_t room, bool rom, cart_info_t *info) {
    memset(c, 0, sizeof *c);
    memset(info, 0, sizeof *info);
    if (bytes < 2) return CART_BAD;
    info->crc = cart_crc32(0, (const uint8_t *)buf, bytes);
    for (size_t i = 0; i < sizeof bios / sizeof bios[0]; i++)
        if (info->crc == bios[i]) return CART_BIOS;
    for (size_t i = 0; i < sizeof ecs_games / sizeof ecs_games[0]; i++)
        if (info->crc == ecs_games[i]) info->ecs = true;

    if (rom) {
        // the Intellicart format: A8, the segments, their complement; then
        // each segment's first and last page, its words (high byte first)
        // and a CRC-16; then the access tables (MAME leaves them out)
        uint8_t *b = (uint8_t *)buf;
        if (bytes < 3 || b[0] != 0xa8 || b[2] != (b[1] ^ 0xff)) return CART_BAD;
        const int nseg = b[1];
        size_t at = 3, out = 0;     // out: words so far, packed at buf's start
        // first where each segment's words go, then the moves (out <= at always)
        for (int s = 0; s < nseg; s++) {
            if (at + 2 > bytes) return CART_BAD;
            const int first = b[at], last = b[at + 1];
            if (last < first) return CART_BAD;
            const size_t words = (size_t)(last - first + 1) * 256;
            at += 2;
            if (at + 2 * words + 2 > bytes) return CART_BAD;
            if (out + words > room) return CART_TOO_BIG;
            memmove(b + 2 * out, b + at, 2 * words);
            swap_words(buf + out, words);
            for (int p = first; p <= last; p++) c->page[p] = buf + out + (size_t)(p - first) * 256;
            out += words;
            at += 2 * words + 2;
        }
        info->type = c->type = INTV_STD;
        info->words = (uint32_t)out;
        info->known = true;
        return CART_OK;
    }

    // .int, .bin: words, high byte first
    const size_t words = bytes / 2;
    const size_t padded = (words + 255) & ~(size_t)255;
    if (padded > room) return CART_TOO_BIG;
    swap_words(buf, words);
    for (size_t i = words; i < padded; i++) buf[i] = 0xFFFF;     // a part page: the rest reads 0xFFFF
    info->words = (uint32_t)words;
    layout_t l;
    const layout_t *lp = NULL;
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (table[i].crc == info->crc) lp = &table[i];
    if (lp) {
        info->known = true;
    } else {
        size_layout((uint32_t)words, &l);
        lp = &l;
    }
    size_t off = 0;
    for (int s = 0; s < lp->n; s++) {
        const int first = lp->seg[s][0], n = lp->seg[s][1];
        for (int k = 0; k < n && off + (size_t)k * 256 < padded; k++) {
            uint16_t *pg = buf + off + (size_t)k * 256;
            if (lp->type == INTV_WSMLB && s == 3)
                c->page_f0_1[k] = pg;   // WSMLB's second page at $F000
            else if (first + k < 256)
                c->page[first + k] = pg;
        }
        off += (size_t)n * 256;
    }
    info->type = c->type = lp->type;
    return CART_OK;
}
