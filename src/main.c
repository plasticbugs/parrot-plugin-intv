// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// Intellivision: Intellivision games on the ColecoVision, with its own
// controllers as the Intellivision's.
//
// core 1 runs the frame kernel (the SDK's), core 0 this loop: each TV frame
// the Intellivision (intv.c, MAME's intv driver in C) runs a frame, and its
// STIC picture and AY-3-8914 go to the console's TMS9918 and SN76489
// (intvcv.c).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "cvdiag.h"
#include "cvframes.h"
#include "cvsd.h"
#include "cvusb.h"
#include "font8.h"
#include "gbkernel.h"
#include "handoff.h"
#include "swzip.h"

#include "cart.h"
#include "cp1610.h"
#include "intv.h"
#include "intvcv.h"

#define HOME "/Intellivision"

// ---- memory --------------------------------------------------------------------------------
// The game in pool, and after it the ECS's ROM for a game that needs it
// (72K bytes: the biggest No-Intro game has 48K, and World Series Major
// League Baseball's 48K and the ECS's 24K are the most). Before the game
// starts, the picture encoder's 92 KB isn't used yet: the EXEC's bytes and
// a zip file go there while they're read (scratch).
#define POOL_WORDS 0x9000
static uint16_t pool[POOL_WORDS];
static uint8_t grom[0x800];
static intv_cart_t cart;
static cart_info_t info;
static nescv_t enc;
static uint8_t *const scratch = (uint8_t *)&enc;
#define EXEC_AT 0                       // in scratch: the EXEC (8K)
#define ZIP_AT  0x2000                  // and a zip file
static uint8_t list[NESCV_LIST_MAX];
static uint8_t band[8][256];          // a band of the text page

// ---- messages: a page of text when there's no game to run ----------------------------------
#define TEXT_ROWS 24
static char text[TEXT_ROWS][33];
static uint8_t text_colour[TEXT_ROWS];  // the console's colour (0: white)

static void say(int row, const char *s) {
    int i = 0;
    for (; i < 32 && s[i]; i++) text[row][i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
    text[row][i] = 0;
}

// the text as a picture: on dark blue, centred
static void text_picture(uint64_t index) {
    for (int r = 0; r < TEXT_ROWS; r++) {
        const int n = (int)strlen(text[r]);
        const int x0 = (32 - n) / 2;
        const uint8_t ink = text_colour[r] ? text_colour[r] : 15;
        for (int y = 0; y < 8; y++)
            for (int c = 0; c < 32; c++) {
                const int i = c - x0;
                const char ch = i >= 0 && i < n ? text[r][i] : ' ';
                const uint8_t bits = font8[(ch >= 32 && ch < 96 ? ch : '?') - 32][y];
                for (int b = 0; b < 8; b++) band[y][c * 8 + b] = bits & (0x80 >> b) ? ink : 4;
            }
        nescv_band(&enc, r, band[0], 256, NULL);
    }
    nescv_band_done(&enc, index, 4);
}

// ---- the loop's frame ----------------------------------------------------------------------
static bool pending;                    // a list made, not taken yet
static uint32_t seen;
static size_t len;
static uint32_t published, late_base, worst_us, slow_us;
static uint64_t pictures;

static void serve(void) {
    cvf_task(time_us_32());
    cvusb_task();
    if (pending && cvf_publish(list, len)) {
        pending = false;
        published++;
    }
}

// Shows the text and waits for RESET (or the menu combo): a game that
// can't start. note: the menu's bottom line. The page has the plugin's
// name and the controls too.
static void __attribute__((noreturn)) stop(const char *note) {
    cvf_note(note);
    say(2, "INTELLIVISION");
    text_colour[2] = 11;
    static const char *const controls[] = {
        "STICK: THE DISC", "LEFT FIRE: TOP BUTTONS", "RIGHT FIRE: LOWER LEFT BUTTON",
        "BOTH FIRES: LOWER RIGHT BUTTON", "*: CLEAR   #: ENTER", "", "RESET: BACK TO THE MENU",
    };
    for (int i = 0; i < 7; i++) {
        say(15 + i, controls[i]);
        text_colour[15 + i] = 7;
    }
    nescv_init(&enc);                   // (scratch's things aren't wanted now)
    uint64_t index = 1;
    for (;;) {
        serve();
        if (pending || cvf_frames() == seen) continue;
        seen = cvf_frames();
        if (nescv_wants_picture(&enc)) text_picture(index++);
        static const uint8_t quiet[] = {0x9F, 0xBF, 0xDF, 0xFF};
        len = nescv_tv_frame(&enc, quiet, sizeof quiet, list);
        pending = true;
    }
}

// ---- the card ------------------------------------------------------------------------------
static fs_t fs;
static uint8_t sector[512];

// a file's first `max` bytes into dst; the loop keeps serving the console
static long read_file(fs_file_t *f, uint8_t *dst, size_t max) {
    if (fs_open(&fs, f) != FS_OK) return -1;
    const size_t n = f->size < max ? f->size : max;
    for (size_t at = 0; at < n; at += 512) {
        const uint32_t lba = fs_lba(&fs, (uint32_t)(at / 512));
        if (!lba) return -1;
        if (n - at >= 512) {
            if (!cvsd_read(lba, dst + at)) return -1;
        } else {
            if (!cvsd_read(lba, sector)) return -1;
            memcpy(dst + at, sector, n - at);
        }
        serve();
    }
    return (long)n;
}

// A BIOS file: the menu's need k (firmware 1.11; k -1 for a file that
// isn't a need), else /BIOS/name, else the home folder's. Checked by its
// size and CRC: a wrong one the menu gave is handed back, so that it asks
// again next time.
static bool load_bios(int k, const char *name, uint8_t *dst, size_t size, uint32_t crc, uint32_t crc2) {
    fs_file_t f;
    const bool need = k >= 0 && cvsd_need(k, &f) != NULL;
    bool found = need;
    char path[64];
    if (!found) {
        strcpy(path, "/BIOS/");
        strcat(path, name);
        found = fs_find(&fs, path, &f) == FS_OK;
    }
    if (!found) {
        strcpy(path, HOME "/");
        strcat(path, name);
        found = fs_find(&fs, path, &f) == FS_OK;
    }
    if (!found) return false;
    bool ok = f.size == size && read_file(&f, dst, size) == (long)size;
    if (ok) {
        const uint32_t c = cart_crc32(0, dst, size);
        ok = c == crc || c == crc2;
    }
    if (!ok && need) cvsd_need_bad(k);
    return ok;
}

// The ECS's ROM (24K): ECS.bin, or MAME's three files (intv_ecs.zip's)
static bool load_ecs(uint8_t *e) {
    if (load_bios(-1, "ecs.bin", e, 0x6000, 0xea790a06, 0xea790a06)) return true;
    static const char *const part[3] = {"ecs_rom.20", "ecs_rom.70", "ecs_rom.e0"};
    static const uint32_t crc[3] = {0x5f9d05e5, 0x46bb1f48, 0xc2ebcd90};
    for (int i = 0; i < 3; i++)
        if (!load_bios(-1, part[i], e + 0x2000 * i, 0x2000, crc[i], crc[i])) return false;
    return true;
}

static bool ends(const char *s, const char *ext) {
    const size_t n = strlen(s), m = strlen(ext);
    if (n < m) return false;
    for (size_t i = 0; i < m; i++) {
        char a = s[n - m + i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != ext[i]) return false;
    }
    return true;
}

// The game the menu opened us with, into the pool and the cart
static void load_game(void) {
    const cvl_t *b = cvf_launch();
    if (!b || !b->path[0]) {
        say(10, "PICK A GAME IN");
        say(11, HOME);
        stop("Intellivision: no game");
    }
    const char *slash = strrchr(b->path, '/');
    const char *name = slash ? slash + 1 : b->path;
    fs_file_t f;
    if (cvsd_open_launched(&fs, b, false, &f) != FS_OK) {
        say(10, "THE CARD DIDN'T START");
        stop("Intellivision: card error");
    }
    // the BIOS first: the menu's needs
    const bool exec_ok = load_bios(0, "exec.bin", scratch + EXEC_AT, 0x2000, 0xcbce86f7, 0xea552a22);
    const bool grom_ok = load_bios(1, "grom.bin", grom, sizeof grom, 0x683a4158, 0x683a4158) ||
                         load_bios(-1, "ro-3-9503-003.u21", grom, sizeof grom, 0x683a4158, 0x683a4158);
    if (!exec_ok || !grom_ok) {
        say(8, "IT NEEDS THE INTELLIVISION'S");
        say(9, "EXEC AND GROM IN /BIOS:");
        say(11, exec_ok ? "" : "/BIOS/EXEC.BIN (8K)");
        say(12, grom_ok ? "" : "/BIOS/GROM.BIN (2K)");
        stop(exec_ok ? "Intellivision: no grom.bin" : "Intellivision: no exec.bin");
    }
    uint8_t *bytes = (uint8_t *)pool;
    size_t n;
    bool rom = ends(name, ".rom");
    if (ends(name, ".zip")) {
        // the zip in scratch, its biggest file inflated into the pool
        if (f.size > sizeof enc - ZIP_AT) goto too_big;
        uint8_t *zip = scratch + ZIP_AT;
        if (read_file(&f, zip, f.size) != (long)f.size) goto unreadable;
        swzip_entry_t e, best = {0};
        for (int i = 0; swzip_entry(zip, f.size, i, &e); i++)
            if (e.usize > best.usize) best = e;
        if (!best.data || best.usize == 0) goto bad;
        if (best.usize > sizeof pool) goto too_big;
        if (best.method == 0)
            memmove(bytes, best.data, best.usize);
        else if (!swzip_read(&best, bytes))
            goto bad;
        n = best.usize;
        rom = n > 3 && bytes[0] == 0xa8 && (bytes[1] ^ bytes[2]) == 0xff;
    } else {
        if (f.size > sizeof pool) goto too_big;
        if (read_file(&f, bytes, f.size) != (long)f.size) goto unreadable;
        n = f.size;
    }
    switch (cart_load(&cart, pool, n, POOL_WORDS, rom, &info)) {
    case CART_OK:
        if (info.ecs) {
            // the ECS's ROM (12K words, high byte first) after the game's
            const size_t at = (info.words + 255) & ~(size_t)255;
            if (at + 0x3000 > POOL_WORDS) goto too_big;
            uint8_t *e = (uint8_t *)(pool + at);
            if (!load_ecs(e)) {
                say(9, "THIS GAME NEEDS THE ECS:");
                say(11, "/BIOS/ECS.BIN (24K)");
                stop("Intellivision: no ECS.bin");
            }
            for (size_t i = 0; i < 0x3000; i++) pool[at + i] = (uint16_t)(e[2 * i] << 8 | e[2 * i + 1]);
            cart.ecs = pool + at;
        }
        return;
    case CART_TOO_BIG: goto too_big;
    case CART_BIOS:
        say(10, "THAT'S A BIOS FILE,");
        say(11, "NOT A GAME");
        stop("Intellivision: a BIOS file");
    default: goto bad;
    }
too_big:
    say(10, "THE GAME IS TOO BIG");
    stop("Intellivision: too big");
unreadable:
    say(10, "THE GAME WON'T READ");
    stop("Intellivision: read error");
bad:
    say(10, "IT ISN'T AN INTELLIVISION GAME");
    stop("Intellivision: not a game");
}

// ---- the controllers -----------------------------------------------------------------------
// The console's stick: 8 of the disc's 16 directions. Fire buttons: left the
// top side buttons, right the lower left one, both together the lower right.
// The keypad: 1-9 and 0 as they are, * clear and # enter.
static const uint16_t disc8[16] = {
    // index: up 1, right 2, down 4, left 8 (pressed); opposites cancel
    0,      0x8000, 0x0800, 0x2000, 0x0080, 0,      0x0200, 0x0800,
    0x0008, 0x0002, 0,      0x8000, 0x0020, 0x0008, 0x0080, 0,
};
static uint16_t key_bits(int key) {
    static const uint16_t k[12] = {0x0020, 0x8000, 0x4000, 0x2000, 0x1000, 0x0800, 0x0400, 0x0200, 0x0100, 0x0080,
                                   0x0040, 0x0010};   // 0-9, * (clear), # (enter)
    return key >= 0 && key < 12 ? k[key] : 0;
}

static uint16_t side_bits(bool l, bool r) {
    if (l && r) return 0x0002;          // lower right
    return (uint16_t)((l ? 0x0008 : 0) | (r ? 0x0004 : 0));
}

static int decode_key(uint8_t lines) {
    static const int8_t key[16] = {-1, 8, 4, 5, -1, 7, 11, 2, -1, 10, 0, 9, 3, 1, 6, -1};
    return key[lines & 15];
}

// A USB pad: its left stick 16 ways (the d-pad 8). The bottom face button
// is the top side buttons, the right one the lower left, the left one the
// lower right, the top one enter. Start is enter too, Select clear, L
// clear and R 0. (Select and Start held 2 seconds is the menu's way back.)
static void pad_bits(int n, uint16_t *keypad, uint16_t *disc) {
    gamepad_t p;
    if (!cvusb_pad(n, &p)) return;
    const int lx = p.lx, ly = p.ly;
    if (lx * lx + ly * ly > 900 * 900) {
        static const uint16_t dir16[16] = {0x8000, 0x4000, 0x2000, 0x1000, 0x0800, 0x0400, 0x0200, 0x0100,
                                           0x0080, 0x0040, 0x0020, 0x0010, 0x0008, 0x0004, 0x0002, 0x0001};
        const int ax = lx < 0 ? -lx : lx, ay = ly < 0 ? -ly : ly;
        // its angle from the y axis in 16ths of a turn, in the quadrant:
        // tan(11.25) 0.199, tan(33.75) 0.668, tan(56.25) 1.497, tan(78.75) 5.027
        const int s = ax * 1000 < ay * 199 ? 0 : ax * 1000 < ay * 668 ? 1 : ax * 1000 < ay * 1497 ? 2 : ax * 1000 < ay * 5027 ? 3 : 4;
        int d;                          // 0 up, 4 right, 8 down, 12 left (y is up)
        if (lx >= 0 && ly >= 0) d = s;
        else if (lx >= 0) d = 8 - s;
        else if (ly < 0) d = 8 + s;
        else d = (16 - s) & 15;
        *disc |= dir16[d];
    } else {
        const uint32_t b = p.buttons;
        *disc |= disc8[(b & GP_UP ? 1 : 0) | (b & GP_RIGHT ? 2 : 0) | (b & GP_DOWN ? 4 : 0) | (b & GP_LEFT ? 8 : 0)];
    }
    *keypad |= side_bits(p.buttons & GP_SOUTH, p.buttons & GP_EAST);
    if (p.buttons & GP_WEST) *keypad |= 0x0002;
    if (p.buttons & GP_NORTH) *keypad |= 0x0010;
    if (p.buttons & (GP_L | GP_MINUS)) *keypad |= 0x0040;
    if (p.buttons & GP_PLUS) *keypad |= 0x0010;
    if (p.buttons & GP_R) *keypad |= 0x0020;
}

// The ECS's keyboard from a USB keyboard: each key's row (MAME's ROW.0-6,
// which port A's bit picks) and its bit there. Backspace is the left arrow.
static const struct { uint8_t usage, row, bit; } ecs_keys[] = {
    {0x28, 0, 0x40}, {0x27, 0, 0x20}, {0x29, 0, 0x10}, {0x13, 0, 0x08}, {0x33, 0, 0x04}, {0x37, 0, 0x02},
    {0x50, 0, 0x01}, {0x2a, 0, 0x01},
    {0x0f, 1, 0x80}, {0x12, 1, 0x40}, {0x25, 1, 0x20}, {0x26, 1, 0x10}, {0x0c, 1, 0x08}, {0x0e, 1, 0x04},
    {0x10, 1, 0x02}, {0x36, 1, 0x01},
    {0x0d, 2, 0x80}, {0x18, 2, 0x40}, {0x23, 2, 0x20}, {0x24, 2, 0x10}, {0x1c, 2, 0x08}, {0x0b, 2, 0x04},
    {0x05, 2, 0x02}, {0x11, 2, 0x01},
    {0x0a, 3, 0x80}, {0x17, 3, 0x40}, {0x21, 3, 0x20}, {0x22, 3, 0x10}, {0x15, 3, 0x08}, {0x09, 3, 0x04},
    {0x06, 3, 0x02}, {0x19, 3, 0x01},
    {0x07, 4, 0x80}, {0x08, 4, 0x40}, {0x1f, 4, 0x20}, {0x20, 4, 0x10}, {0x1a, 4, 0x08}, {0x16, 4, 0x04},
    {0x1d, 4, 0x02}, {0x1b, 4, 0x01},
    {0x04, 5, 0x80}, {0xe0, 5, 0x40}, {0xe4, 5, 0x40}, {0x4f, 5, 0x20}, {0x1e, 5, 0x10}, {0x14, 5, 0x08},
    {0x52, 5, 0x04}, {0x51, 5, 0x02}, {0x2c, 5, 0x01},
    {0xe1, 6, 0x80}, {0xe5, 6, 0x80},
};

static void keyboard(void) {
    cvkey_t k;
    while (cvusb_key(&k))
        for (size_t i = 0; i < sizeof ecs_keys / sizeof ecs_keys[0]; i++)
            if (ecs_keys[i].usage == k.usage) {
                if (k.down) intv.keys[ecs_keys[i].row] &= (uint8_t)~ecs_keys[i].bit;
                else intv.keys[ecs_keys[i].row] |= ecs_keys[i].bit;
            }
}

static void controllers(void) {
    keyboard();
    uint8_t joy, fire, key;
    for (int c = 0; c < 2; c++) {
        if (c == 0)
            cvf_input(&joy, &fire, &key);
        else
            cvf_input2(&joy, &fire, &key);
        uint16_t keypad = (uint16_t)(key_bits(decode_key(key)) | side_bits(!(fire & 1), !(fire & 2)));
        uint16_t disc = disc8[~joy & 15];
        pad_bits(c, &keypad, &disc);
        // controller 1 is the Intellivision's left (port B), 2 its right (port A)
        intv.ctrl[c == 0 ? 1 : 0] = intv_ctrl_code(keypad, disc);
    }
}

static void note(uint32_t pics) {
    const uint32_t frames = cvf_frames() - late_base;
    const uint32_t late = frames > published + 1 ? frames - published - 1 : 0;
    char s[40];
    snprintf(s, sizeof s, "INTV %u/s %uL %u.%ums", (unsigned)pics, (unsigned)late, (unsigned)(slow_us / 1000),
             (unsigned)(slow_us / 100 % 10));
    cvf_note(s);
}

#ifdef INTV_MODEL_DUMP
// Mac tests only (test/intv/plugin-compare.sh): each Intellivision frame as
// tools/mame-compare's dump has it, for a compare of the plugin, its
// controls and all, with MAME. INTV_DUMP names the file; INTV_STOP=N stops
// the Intellivision after frame N, so the console's picture settles on it.
#include <stdlib.h>
#include "mame_compare.h"
static FILE *dump_file;
static uint32_t stop_at, dumped;
static void dump_hook(void) {
    mc_begin(dump_file, "INFR", ++dumped);
    for (int i = 0; i < 8; i++) mc_u16(dump_file, cp1610.r[i]);
    mc_bytes(dump_file, intv.ram8, 256);
    for (int i = 0; i < 352; i++) mc_u16(dump_file, intv.ram16[i]);
    intv_stic_dump_t d;
    intv_stic_dump(&d);
    mc_entries(dump_file, d.regs, 4, 0x33);
    mc_bytes(dump_file, d.gram, 512);
    fflush(dump_file);
}
static void dump_start(void) {
    const char *path = getenv("INTV_DUMP"), *stop = getenv("INTV_STOP");
    if (path && (dump_file = fopen(path, "wb")) != NULL) intv_frame_hook = dump_hook;
    stop_at = stop ? (uint32_t)atoi(stop) : 0;
    fprintf(stderr, "intv: starts at TV frame %u\n", (unsigned)cvf_frames());
}
#define DUMP_START() dump_start()
#define STOPPED() (stop_at && intv.frames >= stop_at)
#else
#define DUMP_START() do { } while (0)
#define STOPPED() false
#endif

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvf_note("Intellivision");
    cvusb_start();

    load_game();
    intvcv_init(cart.ecs != NULL);
    intv_power(scratch + EXEC_AT, grom, &cart);
    nescv_init(&enc);
    late_base = cvf_frames();
    published = 0;
    DUMP_START();
    uint32_t last_note = 0, last_pictures = 0;
    for (;;) {
        serve();
        if (pending || cvf_frames() == seen) continue;
        seen = cvf_frames();
        const uint32_t t0 = time_us_32();
        controllers();
        if (!STOPPED()) intv_frame();
        if (nescv_wants_picture(&enc)) intvcv_picture(&enc, ++pictures);
        uint8_t psg[AY2SN_OUT_MAX];
        const int npsg = intvcv_sound(psg);
        len = nescv_tv_frame(&enc, psg, npsg, list);
        pending = true;
        const uint32_t us = time_us_32() - t0;
        if (us > worst_us) worst_us = us;
        if (seen - last_note >= 120) {      // every 2 seconds: the note, and the slowest frame since
            last_note = seen;
            slow_us = worst_us;
            worst_us = 0;
            note((uint32_t)(pictures - last_pictures + 1) / 2);
            last_pictures = (uint32_t)pictures;
        }
    }
}
