// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// cart.h -- an Intellivision game file into the board's cart (intv.h): its
// memory map from the file's CRC (MAME's software list's layouts, built
// in), or from the file's size, or the .rom (Intellicart) file's own.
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
};

typedef struct {
    int type;                   // INTV_STD, INTV_RAM ...
    bool known;                 // from the built-in table (else the size's guess)
    bool ecs;                   // the game needs the ECS
    uint32_t crc;               // the file's CRC-32
    uint32_t words;             // its words
} cart_info_t;

// The file's bytes are in buf (`bytes` of them, from its start); buf has
// room for `room` words. rom: the file is a .rom (Intellicart) file, else
// .int or .bin. The cart's pages point into buf, so buf must stay.
int cart_load(intv_cart_t *c, uint16_t *buf, size_t bytes, size_t room, bool rom, cart_info_t *info);

uint32_t cart_crc32(uint32_t crc, const uint8_t *p, size_t n);   // zlib's CRC-32 (crc 0 to start)
