// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// cart.h -- an Intellivision game file into the board's cart (intv.h): its
// memory map from the file's CRC (MAME's software list's layouts, built
// in), or from the file's size, or the .rom (Intellicart) file's own, or
// the .cfg file's that comes with a .bin.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "intv.h"

// What cart_load says about a file
enum {
    CART_OK,
    CART_TOO_BIG,               // more than the room it has
    CART_BAD,                   // not a game file: a .rom without its header, an empty file
    CART_BIOS,                  // the EXEC, GROM, ECS or Intellivoice ROM, not a game
    CART_NEEDS_CFG,             // too long for a size's guess: only its .cfg can say where it goes
    CART_CC3,                   // a .rom with the Cuttle Cart 3's header
    CART_CFG_LINE,              // the .cfg: info->line isn't something cart_cfg knows
    CART_LTO_MAPPER,            // the .cfg: it uses the LTO Flash's own mapper
};

typedef struct {
    int type;                   // INTV_STD, INTV_RAM ...
    bool known;                 // from the built-in table (else the size's guess)
    bool ecs;                   // the game needs the ECS
    uint32_t crc;               // the file's CRC-32
    uint32_t words;             // its words
    bool tables;                // a .rom with its tables: the access nibbles, then the fine ranges
    uint8_t table[48];
    int line;                   // the .cfg's line that stopped it
    bool saves;                 // it keeps saves in JLP's flash
} cart_info_t;

// Memory for a cart that has more than flat ROM: [0] the fast one, used
// first, [1] the big one. At least 4-byte aligned. What's taken is zeroed.
typedef struct {
    uint16_t *at[2];
    size_t left[2];             // words
} cart_mem_t;
uint16_t *cart_take(cart_mem_t *m, size_t words);   // NULL: neither has the room

// The file's bytes are in buf (`bytes` of them, from its start); buf has
// room for `room` words. rom: the file is a .rom (Intellicart) file, else
// .int or .bin. The cart's pages point into buf, so buf must stay.
int cart_load(intv_cart_t *c, uint16_t *buf, size_t bytes, size_t room, bool rom, cart_info_t *info);

// The file is in the built-in table, so cart_load knows its map for sure
bool cart_listed(const uint8_t *bytes, size_t n);

// A .rom after cart_load: its tables' RAM, banks and JLP RAM into c->ext.
// CART_OK without one if there's no memory for what it can do without.
int cart_rom(intv_cart_t *c, cart_mem_t *m, const cart_info_t *info);

// A .bin or .int with its .cfg file's text, instead of cart_load: buf as
// there. The cart's pages point into buf.
int cart_cfg(intv_cart_t *c, uint16_t *buf, size_t bytes, const char *cfg, size_t n, cart_mem_t *m, cart_info_t *info);
bool cart_is_cfg(const char *text, size_t n);       // it has a [mapping] section

uint32_t cart_crc32(uint32_t crc, const uint8_t *p, size_t n);   // zlib's CRC-32 (crc 0 to start)
