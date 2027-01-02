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
// it (bus/intv/slot.cpp, load_fullpath). Its tables, and a .cfg file, which
// MAME doesn't read, are from the documents README.md lists.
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

bool cart_listed(const uint8_t *bytes, size_t n) {
    if (n > 0x20000) return false;
    const uint32_t crc = cart_crc32(0, bytes, n);
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (table[i].crc == crc) return true;
    for (size_t i = 0; i < sizeof bios / sizeof bios[0]; i++)
        if (bios[i] == crc) return true;
    return false;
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
    // (no game in the tables is near 128K: a bigger file's CRC isn't worth its time)
    if (bytes <= 0x20000) info->crc = cart_crc32(0, (const uint8_t *)buf, bytes);
    for (size_t i = 0; i < sizeof bios / sizeof bios[0]; i++)
        if (info->crc == bios[i]) return CART_BIOS;
    for (size_t i = 0; i < sizeof ecs_games / sizeof ecs_games[0]; i++)
        if (info->crc == ecs_games[i]) info->ecs = true;

    if (rom) {
        // the Intellicart format: A8, the segments, their complement; then
        // each segment's first and last page, its words (high byte first)
        // and a CRC-16; then the access tables (MAME leaves them out)
        uint8_t *b = (uint8_t *)buf;
        if (bytes < 3 || (b[1] ^ b[2]) != 0xff) return CART_BAD;
        if (b[0] == 0x41 || b[0] == 0x61) return CART_CC3;
        if (b[0] != 0xa8) return CART_BAD;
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
        // the tables, if they're there and whole
        if (at + 50 <= bytes) {
            uint16_t crc = 0xFFFF;
            uint8_t any = 0;
            for (int i = 0; i < 48; i++) {
                crc ^= (uint16_t)(b[at + i] << 8);
                for (int k = 0; k < 8; k++) crc = (uint16_t)(crc << 1 ^ (crc & 0x8000 ? 0x1021 : 0));
                if (i < 16) any |= b[at + i];
            }
            if (any && crc == (b[at + 48] << 8 | b[at + 49])) {
                info->tables = true;
                memcpy(info->table, b + at, 48);
            }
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
    } else if (words > 0x6000) {
        return CART_NEEDS_CFG;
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

// ---- a cart with more than flat ROM --------------------------------------------------------
uint16_t *cart_take(cart_mem_t *m, size_t words) {
    words = (words + 1) & ~(size_t)1;
    for (int k = 0; k < 2; k++)
        if (m->at[k] && m->left[k] >= words) {
            uint16_t *p = m->at[k];
            m->at[k] += words, m->left[k] -= words;
            memset(p, 0, words * 2);
            return p;
        }
    return NULL;
}

static void *take_bytes(cart_mem_t *m, size_t bytes) { return cart_take(m, (bytes + 1) / 2); }

static intv_ext_t *new_ext(cart_mem_t *m) {
    intv_ext_t *x = take_bytes(m, sizeof *x);
    if (x) memset(x->hi, 255, sizeof x->hi);
    return x;
}

// the pages the cart can have on the bus (intv.h)
static bool on_bus(unsigned p) { return p == 0x04 || (p >= 0x20 && p < 0x30) || (p >= 0x40 && p < 0x100); }

// Memory behind everything the cart can write. Through a banked window
// that's all 64K words.
static bool back_ram(intv_ext_t *x, cart_mem_t *m) {
    bool all = false;
    for (int p = 0; p < 256; p++)
        if ((x->attr[p] & (IA_W | IA_B)) == (IA_W | IA_B)) all = true;
    for (int p = 0; p < 256; p++)
        if (!x->image[p] && (all || (x->attr[p] & IA_W)) && !(x->image[p] = cart_take(m, 256))) return false;
    return true;
}

static bool jlp_ram(intv_ext_t *x, cart_mem_t *m, uint8_t mode) {
    if (!(x->jram = cart_take(m, 0x2000))) return false;
    x->jlp = mode;
    return true;
}

int cart_rom(intv_cart_t *c, cart_mem_t *m, const cart_info_t *info) {
    bool more = false, high = false;
    uint8_t attr[256];
    for (int p = 0; p < 256; p++) {
        int a = c->page[p] ? IA_R : 0;
        if (info->tables) {
            // the 2K window's nibble, and its pages that it's good for
            const int w = p >> 4, upper = p >> 3 & 1;
            const uint8_t fine = info->table[16 + w + 16 * upper];
            a = info->table[w] >> (4 * upper) & 15;
            if ((p & 7) < (fine >> 4) || (p & 7) > (fine & 15)) a = 0;
            if (on_bus((unsigned)p) && ((a & ~IA_R) || (c->page[p] && !(a & IA_R)))) more = true;
        }
        attr[p] = on_bus((unsigned)p) ? (uint8_t)a : 0;
        if (p >= 0x80 && p < 0xA0 && attr[p]) high = true;
    }
    // With $8000-$9FFF free, JLP's RAM turns up there when the game writes
    // to it: nothing in the format's documents says a .rom wants it.
    if (!more && high) return CART_OK;
    intv_ext_t *x = new_ext(m);
    if (!x) return more ? CART_TOO_BIG : CART_OK;
    memcpy(x->attr, attr, sizeof attr);
    for (int p = 0; p < 256; p++) {
        x->image[p] = (uint16_t *)c->page[p];       // (the file's own words, in buf: they can be written)
        if (attr[p] & IA_B) x->banked = true;
    }
    if (!back_ram(x, m)) return CART_TOO_BIG;
    if (!high && !jlp_ram(x, m, JLP_ASK) && !more) return CART_OK;
    c->ext = x;
    return CART_OK;
}

// ---- the .cfg file -------------------------------------------------------------------------
#define PIECES 768                      // 16 pages of 16 4Ks, and the parts they can be in
typedef struct {
    intv_ext_t *x;
    cart_mem_t *m;
    uint16_t *buf;
    size_t words;
    intv_piece_t *piece;
    int n;
    uint8_t own[32];                    // image[]'s pages made from parts, or RAM: a bit each
} cfg_t;

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static const char *blanks(const char *s, const char *e) {
    while (s < e && (*s == ' ' || *s == '\t' || *s == '\r')) s++;
    return s;
}
// the word at s, if it's w
static bool word(const char **s, const char *e, const char *w) {
    const char *p = blanks(*s, e);
    for (; *w; w++, p++)
        if (p >= e || lower(*p) != *w) return false;
    *s = p;
    return true;
}
static bool hex(const char **s, const char *e, uint32_t *v) {
    const char *p = blanks(*s, e);
    if (p < e && *p == '$') p++;
    const char *from = p;
    *v = 0;
    for (; p < e && p - from < 7; p++) {
        const char c = lower(*p);
        if (c >= '0' && c <= '9') *v = *v << 4 | (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') *v = *v << 4 | (uint32_t)(c - 'a' + 10);
        else break;
    }
    *s = p;
    return p > from;
}
static bool range(const char **s, const char *e, uint32_t *a, uint32_t *b) {
    return hex(s, e, a) && word(s, e, "-") && hex(s, e, b) && *b >= *a;
}

// bus page p of the cart's memory as words of its own, to be filled or written in part
static uint16_t *own_page(cfg_t *g, unsigned p) {
    if (g->own[p >> 3] >> (p & 7) & 1) return g->x->image[p];
    uint16_t *w = cart_take(g->m, 256);
    if (!w) return NULL;
    if (g->x->image[p]) memcpy(w, g->x->image[p], 512);
    else memset(w, 0xFF, 512);
    g->x->image[p] = w;
    g->own[p >> 3] |= (uint8_t)(1 << (p & 7));
    return w;
}

// the same for a page of a paged ROM
static uint16_t *own_piece(cfg_t *g, unsigned p, uint8_t page) {
    for (int i = 0; i < g->n; i++)
        if (g->piece[i].own && g->piece[i].first == p && g->piece[i].page == page) return (uint16_t *)g->piece[i].src;
    uint16_t *w = g->n < PIECES ? cart_take(g->m, 256) : NULL;
    if (!w) return NULL;
    memset(w, 0xFF, 512);
    g->piece[g->n++] = (intv_piece_t){w, (uint8_t)p, 1, page, 1};
    return w;
}

// the file's words from `from` at the bus's a to b (on a page, or -1): CART_OK ...
static int map_words(cfg_t *g, uint32_t from, uint32_t a, uint32_t b, int page, bool readable) {
    while (a <= b && from < g->words) {
        const unsigned p = a >> 8;
        uint32_t n = 256 - (a & 255);
        if (n > b + 1 - a) n = b + 1 - a;
        if (n > g->words - from) n = (uint32_t)(g->words - from);
        if (readable && !on_bus(p)) return CART_CFG_LINE;
        uint16_t *src = g->buf + from;
        if (page < 0) {
            if (n == 256 && !(g->x->attr[p] & IA_W)) {
                g->x->image[p] = src;
                g->own[p >> 3] &= (uint8_t)~(1 << (p & 7));
            } else {
                uint16_t *w = own_page(g, p);
                if (!w) return CART_TOO_BIG;
                memcpy(w + (a & 255), src, n * 2);
            }
            if (readable) g->x->attr[p] |= IA_R;
        } else if (n == 256) {
            intv_piece_t *q = g->n ? &g->piece[g->n - 1] : NULL;
            if (q && !q->own && q->page == page && q->first + q->n == (int)p && q->src + q->n * 256 == src && (p & 15)) {
                q->n++;
            } else {
                if (g->n == PIECES) return CART_TOO_BIG;
                g->piece[g->n++] = (intv_piece_t){src, (uint8_t)p, 1, (uint8_t)page, 0};
            }
        } else {
            uint16_t *w = own_piece(g, p, (uint8_t)page);
            if (!w) return CART_TOO_BIG;
            memcpy(w + (a & 255), src, n * 2);
        }
        a += n, from += n;
    }
    return CART_OK;
}

// RAM at a to b: kind's bits (IA_R, IA_W, IA_N)
static int map_ram(cfg_t *g, uint32_t a, uint32_t b, int kind) {
    for (unsigned p = a >> 8; p <= b >> 8; p++) {
        if (!on_bus(p)) return CART_CFG_LINE;
        const bool had = g->x->image[p] != NULL;
        const uint8_t lo = p == a >> 8 ? (uint8_t)a : 0, hi = p == b >> 8 ? (uint8_t)b : 255;
        uint16_t *w = own_page(g, p);
        if (!w) return CART_TOO_BIG;
        if (!had) memset(w + lo, 0, (size_t)(hi - lo + 1) * 2);
        const bool more = g->x->attr[p] & IA_W;     // (RAM in two parts of a page: and between them)
        if (!more || lo < g->x->lo[p]) g->x->lo[p] = lo;
        if (!more || hi > g->x->hi[p]) g->x->hi[p] = hi;
        g->x->attr[p] |= (uint8_t)kind;
    }
    return CART_OK;
}

bool cart_is_cfg(const char *t, size_t n) {
    const char *e = t + n;
    for (; t < e; t++) {
        const char *s = t;
        if (*t == '[' && word(&s, e, "[mapping]")) return true;
    }
    return false;
}

int cart_cfg(intv_cart_t *c, uint16_t *buf, size_t bytes, const char *t, size_t len, cart_mem_t *m, cart_info_t *info) {
    memset(c, 0, sizeof *c);
    memset(info, 0, sizeof *info);
    enum { OTHER, MAPPING, PRELOAD, BANKSWITCH, MEMATTR, VARS } in = OTHER;
    cfg_t g = {.m = m, .buf = buf, .words = bytes / 2};
    if (bytes < 2) return CART_BAD;
    g.x = new_ext(m);
    g.piece = take_bytes(m, PIECES * sizeof(intv_piece_t));
    if (!g.x || !g.piece) return CART_TOO_BIG;
    swap_words(buf, g.words);
    info->words = (uint32_t)g.words;
    uint32_t jlp = 0;
    int32_t sectors = -1;
    const char *end = t + len;
    while (t < end) {
        info->line++;
        const char *e = t;
        while (e < end && *e != '\n') e++;
        const char *next = e < end ? e + 1 : end;
        const char *s = t;
        t = next;
        for (const char *p = s; p < e; p++)
            if (*p == ';') e = p;
        s = blanks(s, e);
        while (e > s && blanks(e - 1, e) == e) e--;
        if (s == e) continue;
        if (*s == '[') {
            in = word(&s, e, "[mapping]") ? MAPPING : word(&s, e, "[preload]") ? PRELOAD
                 : word(&s, e, "[bankswitch]") ? BANKSWITCH : word(&s, e, "[memattr]") ? MEMATTR
                 : word(&s, e, "[vars]") ? VARS : OTHER;
            continue;
        }
        uint32_t a, b, at, page = 0;
        int r = CART_OK;
        switch (in) {
        case MAPPING: case PRELOAD:
            if (!range(&s, e, &a, &b) || !word(&s, e, "=") || !hex(&s, e, &at) || at > 0xFFFF) return CART_CFG_LINE;
            if (at + (b - a) > 0xFFFF) return CART_CFG_LINE;
            const bool paged = word(&s, e, "page");
            if (paged && (!hex(&s, e, &page) || page > 15 || in == PRELOAD)) return CART_CFG_LINE;
            if (blanks(s, e) != e) return CART_CFG_LINE;
            r = map_words(&g, a, at, at + (b - a), paged ? (int)page : -1, in == MAPPING);
            break;
        case BANKSWITCH:
            if (!range(&s, e, &a, &b) || b > 0xFFFF || blanks(s, e) != e) return CART_CFG_LINE;
            for (unsigned p = a >> 8; p <= b >> 8; p++) {
                if (!on_bus(p)) return CART_CFG_LINE;
                g.x->attr[p] |= IA_R | IA_B;
            }
            g.x->banked = true;
            break;
        case MEMATTR: {
            if (!range(&s, e, &a, &b) || b > 0xFFFF || !word(&s, e, "=")) return CART_CFG_LINE;
            const int kind = word(&s, e, "ram") ? IA_R | IA_W : word(&s, e, "wom") ? IA_W : word(&s, e, "rom") ? IA_R : 0;
            uint32_t bits = 0x16;               // (read as hex: 8 or 16; none is 16)
            if (!kind || (blanks(s, e) != e && !hex(&s, e, &bits)) || blanks(s, e) != e) return CART_CFG_LINE;
            if (bits != 8 && bits != 0x16) return CART_CFG_LINE;
            if (kind & IA_W) r = map_ram(&g, a, b, kind | (bits == 8 ? IA_N : 0));
            break;
        }
        case VARS: {
            // name = value: the ones that change the cart. Others are the game's title, year ...
            const char *name = s;
            while (s < e && *s != '=' && *s != ' ' && *s != '\t') s++;
            const size_t n = (size_t)(s - name);
            if (!word(&s, e, "=")) break;
            s = blanks(s, e);
            uint32_t v = 0;
            bool number = false;
            for (; s < e && *s >= '0' && *s <= '9'; s++) v = v * 10 + (uint32_t)(*s - '0'), number = true;
            if (!number) break;
#define IS(w) (n == sizeof w - 1 && word(&name, name + n, w))
            if (IS("jlp") || IS("jlp_accel")) jlp = v;
            else if (IS("jlp_flash") || IS("jlpflash")) sectors = v > 682 ? 682 : (int32_t)v;
            else if (IS("ecs")) info->ecs = info->ecs || v == 1;
            else if (IS("ecs_compat")) info->ecs = info->ecs || v == 3;
            else if (IS("lto_mapper") && v) return CART_LTO_MAPPER;
#undef IS
            break;
        }
        default: break;
        }
        if (r != CART_OK) return r;
    }
    // (so cart_is_cfg() was wrong, or the .bin is somebody else's)
    bool any = g.n > 0;
    for (int p = 0; p < 256; p++) any = any || g.x->image[p];
    if (!any) return CART_BAD;
    if (!back_ram(g.x, m)) return CART_TOO_BIG;
    if (jlp) {
        if (sectors < 0) sectors = jlp >= 2 ? 4 : 0;
        if (jlp > 3 || !jlp_ram(g.x, m, jlp == 2 ? JLP_OFF : JLP_ON)) return jlp > 3 ? CART_BAD : CART_TOO_BIG;
        if (sectors) {
            g.x->flash_rows = (uint16_t)(sectors * 8);
            g.x->flash = cart_take(m, (size_t)g.x->flash_rows * JLP_ROW);
            if (!g.x->flash) return CART_TOO_BIG;
            memset(g.x->flash, 0xFF, (size_t)g.x->flash_rows * JLP_ROW * 2);
            info->saves = true;
        }
    }
    // the pieces in order of their 4K (few, and nearly in order), and where each 4K's start
    for (int i = 1; i < g.n; i++)
        for (int k = i; k > 0 && g.piece[k].first >> 4 < g.piece[k - 1].first >> 4; k--) {
            const intv_piece_t q = g.piece[k];
            g.piece[k] = g.piece[k - 1], g.piece[k - 1] = q;
        }
    for (int i = 0, seg = 0; seg <= 16; seg++) {
        while (i < g.n && g.piece[i].first >> 4 < seg) i++;
        g.x->seg[seg] = (uint16_t)i;
    }
    g.x->piece = g.piece;
    g.x->paged = g.n > 0;
    info->line = 0;
    info->known = true;
    c->ext = g.x;
    return CART_OK;
}
