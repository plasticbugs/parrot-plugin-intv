// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// test/bench.c -- the plugin's work for each list, for tools/armcount: the
// Intellivision runs a frame, its picture goes into the encoder when it
// wants one, and the list is made, as src/main.c's loop does. The BIOS, a
// game and a played game's inputs come from files (none of them in the
// repository):
//
//   tools/armcount/build.sh /tmp/intv-bench.elf test/bench.c src/cart.c src/intvspr.c
//       lib/ay2sn/ay2sn.c lib/arcade/arclist.c lib/arcade/arcdac.c sdk/firmware/revc/sdk/swzip.c
//       --hot src/intv.c src/intvcv.c lib/nescv/nescv.c -- -Isrc -DNESCV_FAST_KEYS -DNESCV_PCM
//       -DNESCV_SPRITES -DNESCV_MEMO_BITS=11
//   ~/armcount-venv/bin/python3 tools/armcount/armcount.py /tmp/intv-bench.elf
//       --load bench_exec=exec.bin --load bench_grom=grom.bin
//       --load bench_data=GAME.zip --load bench_script=script.txt --lists 3600 --from 2
//       [--load bench_ecs=ECS.bin] [--load bench_voice=ivoice.bin]
//       [--print intvcv_talk_lists --print intvcv_talk_pictures]
//
// (each one command). With bench_ecs loaded, the board has the ECS, and
// with bench_voice the Intellivoice. The script is test/intv's (mkcart.py's MAME lines:
// "FRAME lkey|ldisc|rkey|rdisc HEX"), so a bench plays what a compare
// played. test/intv/bench.sh runs it.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "benchclock.h"
#include "cart.h"
#include "intv.h"
#include "intvcv.h"
#include "swzip.h"

uint8_t bench_exec[0x2000], bench_grom[0x800];
uint8_t __attribute__((aligned(4))) bench_data[0x13000];    // the game: a zip, or the .int or .rom itself (used in place)
uint8_t bench_ecs[0x6000];              // the ECS's ROM, or all zero for none
uint8_t bench_voice[0x800];             // the Intellivoice's ROM, or all zero for none
char bench_script[65536];

static uint16_t pool[0x8000], ecs[0x3000];
static intv_cart_t cart;
static nescv_t enc;
static uint8_t list[NESCV_LIST_MAX];
uint32_t pictures, list_bytes;          // (--print pictures)
static uint16_t keypad[2], disc[2];

static const char *ev = bench_script;
static void inputs_to(unsigned frame) {
    while (*ev) {
        char *e;
        const unsigned f = (unsigned)strtoul(ev, &e, 10);
        if (e == ev || f > frame) break;
        while (*e == ' ') e++;
        const char side = e[0], what = e[1], row = e[2];
        while (*e && *e != ' ') e++;
        const uint16_t v = (uint16_t)strtoul(e, &e, 16);
        const int c = side == 'l' ? 1 : 0;      // intv.ctrl[1] is the left controller
        if (side == 'k') {                      // kb0 .. kb6: the ECS keyboard's rows
            if (row >= '0' && row <= '6') intv.keys[row - '0'] = (uint8_t)~v;
        } else if (what == 'k') {
            keypad[c] = v;
        } else {
            disc[c] = v;
        }
        ev = strchr(e, '\n') ? strchr(e, '\n') + 1 : e + strlen(e);
    }
    for (int c = 0; c < 2; c++) intv.ctrl[c] = intv_ctrl_code(keypad[c], disc[c]);
}

// frame n's events at its end, read in frame n + 1 (as MAME applies them)
static uint32_t frames_done;
static void on_frame(void) { inputs_to(++frames_done); }

static void bench_start(void) {
    size_t n = sizeof bench_data, room = sizeof pool / 2;
    uint16_t *words = pool;             // (a zip's game goes here)
    if (bench_data[0] == 'P' && bench_data[1] == 'K') {
        swzip_entry_t e, best = {0};
        for (int i = 0; swzip_entry(bench_data, sizeof bench_data, i, &e); i++)
            if (e.usize > best.usize) best = e;
        swzip_read(&best, (uint8_t *)pool);
        n = best.usize;
    } else {
        while (n > 2 && bench_data[n - 1] == 0 && bench_data[n - 2] == 0) n -= 2;
        words = (uint16_t *)(void *)bench_data;
        room = sizeof bench_data / 2;
    }
    cart_info_t info;
    const uint8_t *bytes = (const uint8_t *)words;
    const bool rom = n > 3 && bytes[0] == 0xa8 && (bytes[1] ^ bytes[2]) == 0xff;    // a .rom (Intellicart) file
    cart_load(&cart, words, n, room, rom, &info);
    if (bench_ecs[0] | bench_ecs[1]) {
        for (int i = 0; i < 0x3000; i++) ecs[i] = (uint16_t)(bench_ecs[2 * i] << 8 | bench_ecs[2 * i + 1]);
        cart.ecs = ecs;
    }
    if (bench_voice[0] | bench_voice[1]) cart.voice = bench_voice;
    intv_power(bench_exec, bench_grom, &cart);
    nescv_init(&enc);
    intvcv_init(cart.ecs != NULL, cart.voice != NULL);
    intv_frame_hook = on_frame;
}

static void bench_list(void) {
    list_bytes += (uint32_t)intvcv_list(&enc, list, true);
    pictures = (uint32_t)intvcv_pictures;
}

#ifdef BENCH_HOST
#include <stdio.h>
void bench_mark(void) {
    static uint32_t lists, limit, t0;
    if (!limit) {
        const char *n = getenv("BENCH_LISTS");
        limit = n && atoi(n) > 0 ? (uint32_t)atoi(n) : 600;
        t0 = bench_us();
    }
    if (++lists >= limit) {
        printf("%u lists in %u ms on this computer, %u pictures\n", (unsigned)lists,
               (unsigned)((bench_us() - t0) / 1000), (unsigned)pictures);
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
    bench_load(bench_data, sizeof bench_data);
    bench_start();                      // (list 1: the cart does this before its first list)
    bench_mark();
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) {
    __asm volatile("ldr sp, =__stack_top\n bl main\n b .");
}
void *_sbrk(int n) { (void)n; return (void *)-1; }
#endif
