// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// Intellivision: Intellivision games on the ColecoVision, with its own
// controllers as the Intellivision's.
//
// core 1 runs the frame kernel (the SDK's), core 0 this loop: each TV frame
// the Intellivision (intv.c, MAME's intv driver in C) runs a frame, and its
// STIC picture and AY-3-8914 go to the console's TMS9918 and SN76489
// (intvcv.c). With the Intellivoice's ROM on the card, the board has the
// Intellivoice, and while it talks the lists play its samples (intvcv.h).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "cvdiag.h"
#include "cvframes.h"
#include "cvpsram.h"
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
// The game in pool if it fits: every No-Intro game does (48K at the most).
// A bigger one, and what else a cart needs that the pool has no room for
// (the ECS's ROM, RAM, maps, JLP's flash) go to the PSRAM, which its cache
// makes as fast (README.md). Before the game starts, the picture encoder's
// 81 KB isn't used yet: the EXEC's bytes and a zip file go there while
// they're read (scratch).
#define POOL_WORDS 0x6800
static uint16_t __attribute__((aligned(4))) pool[POOL_WORDS];
// the PSRAM: a game, more of the cart's memory, the .cfg's text, a zip
#define BIG_GAME ((uint16_t *)(void *)CVPSRAM_CACHED)
#define BIG_GAME_MAX 0x200000u          // 16 pages of 16 4Ks: all a paged cart can have
#define BIG_MEM  ((uint16_t *)(void *)(CVPSRAM_CACHED + 0x200000u))
#define BIG_MEM_MAX 0x1F0000u
#define BIG_CFG  ((char *)CVPSRAM_CACHED + 0x3F0000u)
#define BIG_CFG_MAX 0x10000u
#define BIG_ZIP  (CVPSRAM_CACHED + 0x400000u)
#define BIG_ZIP_MAX 0x400000u
static uint8_t grom[0x800];
static uint8_t voice_rom[0x800];        // the Intellivoice's SP0256-012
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

static void serve(void) {
    cvf_task(time_us_32());
    cvusb_task();
    if (pending && cvf_publish(list, len)) {
        pending = false;
        published++;
    }
}

// Shows the text, with the plugin's name above it: for `frames` TV frames,
// or for good (0). The picture encoder is nescv_init()'s.
static void show_text(uint32_t frames) {
    say(2, "INTELLIVISION");
    text_colour[2] = 11;
    uint64_t index = 1;
    serve();                            // (the card's start, just before, takes a while)
    for (const uint32_t from = cvf_frames(); !frames || cvf_frames() - from < frames;) {
        serve();
        if (pending || cvf_frames() == seen) continue;
        seen = cvf_frames();
        if (nescv_wants_picture(&enc)) text_picture(index++);
        static const uint8_t quiet[] = {0x9F, 0xBF, 0xDF, 0xFF};
        len = nescv_tv_frame(&enc, quiet, sizeof quiet, list);
        pending = true;
    }
}

// Shows the text and waits for RESET (or the menu combo): a game that
// can't start. note: the menu's bottom line. The page has the controls too.
static void __attribute__((noreturn)) stop(const char *note) {
    cvf_note(note);
    static const char *const controls[] = {
        "STICK: THE DISC", "LEFT FIRE: TOP BUTTONS", "RIGHT FIRE: LOWER LEFT BUTTON",
        "BOTH FIRES: LOWER RIGHT BUTTON", "*: CLEAR   #: ENTER", "", "RESET: BACK TO THE MENU",
    };
    for (int i = 0; i < 7; i++) {
        say(15 + i, controls[i]);
        text_colour[15 + i] = 7;
    }
    nescv_init(&enc);                   // (scratch's things aren't wanted now)
    show_text(0);
    __builtin_unreachable();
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

#define ECS_CRC 0xea790a06u

// The Intellivoice's ROM (2K): ivoice.bin, or MAME's sp0256-012.bin. Without
// it the board has no Intellivoice, and games that talk play silent.
static bool load_voice(void) {
    return load_bios(-1, "ivoice.bin", voice_rom, sizeof voice_rom, 0x0de7579d, 0x0de7579d) ||
           load_bios(-1, "sp0256-012.bin", voice_rom, sizeof voice_rom, 0x0de7579d, 0x0de7579d);
}

// The ECS with no game in its slot, as MAME's intvecs starts with no cart:
// its title, then its menu (BASIC, the cartridge, music). bytes: the ECS's
// ROM (24K, high byte first) at the pool's start, made words in place.
static void ecs_alone(void) {
    memset(&cart, 0, sizeof cart);
    for (size_t i = 0; i < 0x3000; i++) {
        const uint8_t *e = (const uint8_t *)pool + 2 * i;
        pool[i] = (uint16_t)(e[0] << 8 | e[1]);
    }
    cart.ecs = pool;
}

// The PSRAM, started when something first wants it
static bool psram(void) {
    static int8_t ok = -1;
    if (ok < 0) ok = cvpsram_init();
    return ok;
}
static void need_psram(void) {
    if (psram()) return;
    say(10, "THIS GAME NEEDS THE CART'S");
    say(11, "PSRAM, AND IT DIDN'T ANSWER");
    stop("Intellivision: no PSRAM");
}

// The .cfg beside a .bin or .int (its name with .cfg), into BIG_CFG: its
// length, or 0. A file is opened for it, so the game's is read first.
static size_t beside_cfg(const char *path) {
    char p[sizeof ((cvl_t *)0)->path + 4];
    const char *dot = strrchr(path, '.');
    if (!dot) return 0;
    const size_t n = (size_t)(dot - path);
    memcpy(p, path, n);
    strcpy(p + n, ".cfg");
    fs_file_t f;
    if (fs_find(&fs, p, &f) != FS_OK || !f.size || !psram()) return 0;
    const long got = read_file(&f, (uint8_t *)BIG_CFG, BIG_CFG_MAX);
    return got > 0 && cart_is_cfg(BIG_CFG, (size_t)got) ? (size_t)got : 0;
}

// The .cfg in a zip, the same way
static size_t zipped_cfg(const uint8_t *zip, uint32_t size, const swzip_entry_t *game) {
    swzip_entry_t e;
    for (int i = 0; swzip_entry(zip, size, i, &e); i++) {
        if (!e.data || e.data == game->data || !e.usize || e.usize > BIG_CFG_MAX || !psram()) continue;
        if (swzip_read(&e, (uint8_t *)BIG_CFG) && cart_is_cfg(BIG_CFG, e.usize)) return e.usize;
    }
    return 0;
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

// A .rom's first bytes (A8; the Cuttle Cart 3's 41 and 61)
static bool is_rom(const uint8_t *b, size_t n) {
    return n > 3 && (b[0] == 0xa8 || b[0] == 0x41 || b[0] == 0x61) && (b[1] ^ b[2]) == 0xff;
}

// The game the menu opened us with, into the pool and the cart (with no
// game, or the ECS's own ROM opened, the ECS alone)
static void load_game(void) {
    const cvl_t *b = cvf_launch();
    const bool file = b && b->path[0];
    fs_file_t f;
    if (file) {
        if (cvsd_open_launched(&fs, b, false, &f) != FS_OK) {
            say(10, "THE CARD DIDN'T START");
            stop("Intellivision: card error");
        }
    } else if (!cvsd_card_in() || !cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK) {
        goto no_game;
    }
    // the BIOS first: the menu's needs
    const bool exec_ok = load_bios(0, "exec.bin", scratch + EXEC_AT, 0x2000, 0xcbce86f7, 0xea552a22);
    const bool grom_ok = load_bios(1, "grom.bin", grom, sizeof grom, 0x683a4158, 0x683a4158) ||
                         load_bios(-1, "ro-3-9503-003.u21", grom, sizeof grom, 0x683a4158, 0x683a4158);
    if (!file) {
        // no game: the ECS alone, when the card has its ROM
        if (exec_ok && grom_ok && load_ecs((uint8_t *)pool)) {
            ecs_alone();
            return;
        }
        goto no_game;
    }
    if (!exec_ok || !grom_ok) {
        say(8, "IT NEEDS THE INTELLIVISION'S");
        say(9, "EXEC AND GROM IN /BIOS:");
        say(11, exec_ok ? "" : "/BIOS/EXEC.BIN (8K)");
        say(12, grom_ok ? "" : "/BIOS/GROM.BIN (2K)");
        stop(exec_ok ? "Intellivision: no grom.bin" : "Intellivision: no exec.bin");
    }
    const char *slash = strrchr(b->path, '/');
    const char *name = slash ? slash + 1 : b->path;
    uint8_t *bytes = (uint8_t *)pool;
    size_t n, cfg = 0;
    bool rom = ends(name, ".rom");
    if (ends(name, ".zip")) {
        // the zip in scratch or the PSRAM, its biggest file inflated into the pool or the PSRAM
        uint8_t *zip = scratch + ZIP_AT;
        if (f.size > sizeof enc - ZIP_AT) {
            if (f.size > BIG_ZIP_MAX) goto too_big;
            need_psram();
            zip = BIG_ZIP;
        }
        if (read_file(&f, zip, f.size) != (long)f.size) goto unreadable;
        swzip_entry_t e, best = {0};
        for (int i = 0; swzip_entry(zip, f.size, i, &e); i++)
            if (e.usize > best.usize) best = e;
        if (!best.data || best.usize == 0) goto bad;
        if (best.usize > sizeof pool) {
            if (best.usize > BIG_GAME_MAX) goto too_big;
            need_psram();
            bytes = (uint8_t *)BIG_GAME;
        }
        if (best.method == 0)
            memmove(bytes, best.data, best.usize);
        else if (!swzip_read(&best, bytes))
            goto bad;
        n = best.usize;
        rom = is_rom(bytes, n);
        if (!rom) cfg = zipped_cfg(zip, f.size, &best);
    } else {
        if (f.size > sizeof pool) {
            if (f.size > BIG_GAME_MAX) goto too_big;
            need_psram();
            bytes = (uint8_t *)BIG_GAME;
        }
        if (read_file(&f, bytes, f.size) != (long)f.size) goto unreadable;
        n = f.size;
        if (!rom && is_rom(bytes, n) && !(cfg = beside_cfg(b->path))) rom = true;  // (a .rom by another name)
        if (!rom && !cfg) cfg = beside_cfg(b->path);
    }
    const bool big = bytes != (uint8_t *)pool;
    uint16_t *const words = (uint16_t *)(void *)bytes;
    // A game in the built-in table goes by it, and one without a .cfg by its size
    int r = CART_NEEDS_CFG;
    if (!cfg || cart_listed(bytes, n)) r = cart_load(&cart, words, n, big ? BIG_GAME_MAX / 2 : POOL_WORDS, rom, &info), cfg = 0;
    // what the pool has left, then the PSRAM, for what the cart has more
    const size_t used = big ? 0 : ((cfg ? n / 2 : info.words) + 255) & ~(size_t)255;
    cart_mem_t mem = {{pool + used, NULL}, {POOL_WORDS - used, 0}};
    if (info.ecs) need_psram();
    if ((cfg || rom || info.ecs) && psram()) mem.at[1] = BIG_MEM, mem.left[1] = BIG_MEM_MAX / 2;
    if (cfg) r = cart_cfg(&cart, words, n, BIG_CFG, cfg, &mem, &info);
    else if (r == CART_OK && rom) r = cart_rom(&cart, &mem, &info);
    switch (r) {
    case CART_OK:
        if (info.ecs) {
            // the ECS's ROM (12K words, high byte first) after the game's
            uint16_t *w = cart_take(&mem, 0x3000);
            if (!w) goto too_big;
            uint8_t *e = (uint8_t *)w;
            if (!load_ecs(e)) {
                say(9, "THIS GAME NEEDS THE ECS:");
                say(11, "/BIOS/ECS.BIN (24K)");
                stop("Intellivision: no ECS.bin");
            }
            for (size_t i = 0; i < 0x3000; i++) w[i] = (uint16_t)(e[2 * i] << 8 | e[2 * i + 1]);
            cart.ecs = w;
        }
        return;
    case CART_NEEDS_CFG:
        say(9, "THIS GAME NEEDS ITS .CFG FILE,");
        say(10, "WITH THE SAME NAME, NEXT TO IT");
        say(11, "OR IN ITS .ZIP");
        stop("Intellivision: no .cfg file");
    case CART_CC3:
        say(9, "THIS .ROM IS MADE FOR THE");
        say(10, "CUTTLE CART 3, WHICH ISN'T");
        say(11, "SUPPORTED");
        stop("Intellivision: Cuttle Cart 3");
    case CART_LTO_MAPPER:
        say(9, "THIS GAME NEEDS THE LTO FLASH'S");
        say(10, "MEMORY MAPPER, WHICH ISN'T");
        say(11, "SUPPORTED");
        stop("Intellivision: LTO Flash game");
    case CART_CFG_LINE: {
        char line[33];
        snprintf(line, sizeof line, "LINE %d OF THE .CFG FILE", info.line);
        say(9, line);
        say(10, "ASKS FOR SOMETHING THAT ISN'T");
        say(11, "SUPPORTED");
        stop("Intellivision: its .cfg file");
    }
    case CART_TOO_BIG: goto too_big;
    case CART_BIOS:
        if (info.crc == ECS_CRC && n == 0x6000) {   // the ECS's ROM: the ECS alone, as with no game
            ecs_alone();
            return;
        }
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
no_game:
    say(10, "PICK A GAME IN");
    say(11, HOME);
    stop("Intellivision: no game");
}

// ---- a game's saves (JLP's flash, which a .cfg file can ask for) -----------------------------
// The flash's words in a file next to the game, with its name and .sav: a
// sector with SAVE_MAGIC and its rows, then the rows. A .sav that isn't
// ours is left alone, and the game's saves last till the power goes. What
// the game changes is written half a second after its last change, a sector
// a TV frame, and what's left of it on the way back to the menu.
#define SAVE_MAGIC "INTVJLP1"
static fs_file_t save_f;
static uint16_t save_name[FS_LNAME];
static bool save_ok, save_failed;
static uint32_t save_lo = 1, save_hi;   // the file's sectors to write (lo > hi: none)
static uint32_t save_from;              // the TV frame to start at

static bool save_sector(uint32_t k) {   // file sector k (1 is the flash's first)
    const uint8_t *f = (const uint8_t *)cart.ext->flash;
    const size_t at = (k - 1) * 512, size = (size_t)cart.ext->flash_rows * JLP_ROW * 2;
    memset(sector, 0xFF, sizeof sector);
    memcpy(sector, f + at, size - at < 512 ? size - at : 512);
    return fs_write_sec(&fs, k, sector) == FS_OK;
}

static void save_changes(void) {        // the rows the game changed, as sectors
    intv_ext_t *x = cart.ext;
    if (x->dirty_lo > x->dirty_hi) return;
    const uint32_t lo = 1 + x->dirty_lo * (JLP_ROW * 2u) / 512, hi = 1 + ((x->dirty_hi + 1) * (JLP_ROW * 2u) - 1) / 512;
    if (save_lo > save_hi) save_lo = lo, save_hi = hi;
    if (lo < save_lo) save_lo = lo;
    if (hi > save_hi) save_hi = hi;
    x->dirty_lo = 0xFFFF, x->dirty_hi = 0;
    save_from = seen + 30;
}

static void save_step(void) {
    if (!save_ok) return;
    save_changes();
    if (save_lo > save_hi || (int32_t)(seen - save_from) < 0) return;
    if (!save_sector(save_lo++)) save_ok = false, save_failed = true;
}

static void save_rest(void) {           // (cvf_on_exit)
    save_changes();
    while (save_ok && save_lo <= save_hi) save_ok = save_sector(save_lo++);
}

static void save_start(void) {
    intv_ext_t *x = cart.ext;
    const cvl_t *b = cvf_launch();
    if (!x || !x->flash || !b || !b->file_clus) return;
    save_failed = true;                 // (until it's open)
    fs_set_writer(&fs, cvsd_write);
    char folder[sizeof b->path];
    strcpy(folder, b->path);
    char *slash = strrchr(folder, '/');
    if (!slash) return;
    slash[slash == folder] = 0;         // "/" for the top
    int n = fs_name16(&fs, folder, b->file_clus, save_name, FS_LNAME - 5);
    int stem = n;
    for (int i = n - 1; i > 0 && stem == n; i--)
        if (save_name[i] == '.') stem = i;
    if (n <= 0) return;
    for (int i = 0; i < 4; i++) save_name[stem + i] = (uint8_t)".sav"[i];
    const uint32_t size = x->flash_rows * (JLP_ROW * 2u), sectors = (size + 511) / 512;
    bool made;
    if (fs_create(&fs, folder, save_name, stem + 4, (sectors + 1) * 512, &save_f, &made) != FS_OK ||
        save_f.size != (sectors + 1) * 512 || fs_open(&fs, &save_f) != FS_OK) return;
    if (made) {
        // all of it, its first sector last: a file cut short here has no magic
        for (uint32_t k = 1; k <= sectors; k++) {
            if (!save_sector(k)) return;
            serve();
        }
        memset(sector, 0, sizeof sector);
        memcpy(sector, SAVE_MAGIC, 8);
        sector[8] = (uint8_t)x->flash_rows, sector[9] = (uint8_t)(x->flash_rows >> 8);
        if (fs_write_sec(&fs, 0, sector) != FS_OK) return;
    } else {
        if (!cvsd_read(fs_lba(&fs, 0), sector) || memcmp(sector, SAVE_MAGIC, 8)) return;
        for (uint32_t k = 1; k <= sectors; k++) {
            if (!cvsd_read(fs_lba(&fs, k), sector)) {
                memset(x->flash, 0xFF, size);
                return;
            }
            const size_t at = (k - 1) * 512;
            memcpy((uint8_t *)x->flash + at, sector, size - at < 512 ? size - at : 512);
            serve();
        }
    }
    save_failed = false;
    save_ok = true;
    cvf_on_exit(save_rest);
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
    char s[64];
    snprintf(s, sizeof s - 8, "INTV %u/s %uL %u.%ums", (unsigned)pics, (unsigned)late, (unsigned)(slow_us / 1000),
             (unsigned)(slow_us / 100 % 10));
    if (save_failed) strcat(s, " NO SAVE");
    cvf_note(s);
}

#ifdef INTV_MODEL_DUMP
// Mac tests only (test/intv/plugin-compare.sh): each Intellivision frame as
// tools/mame-compare's dump has it, for a compare of the plugin, its
// controls and all, with MAME. INTV_DUMP names the file; INTV_STOP=N stops
// the Intellivision after frame N, so the console's picture settles on it.
// INTV_RAM: the RAM a frame as test/intv/ramtap.lua has it (and
// INTV_NO_RAM_ITEMS leaves it out of the dump, as intvoice.desc and
// intvecs.desc do). INTV_INPUTS:
// MAME's input script (lkey, ldisc, rkey, rdisc, kb0-kb6) applied at each
// Intellivision frame's end, as MAME applies it, instead of the console's
// controls: while the Intellivoice talks the Intellivision runs by the
// lists' time, not the TV's, so the console's controls can't be timed to
// its frames. INTV_SAMPLES: each list's samples as they go to the DAC
// (int16), and 99 zeros for a list without (98.7: a TV frame's time).
#include <stdlib.h>
#include "mame_compare.h"
static FILE *dump_file, *ram_file, *samples_file;
static uint32_t stop_at, dumped;
static char *inputs;
static const char *inputs_at;
static bool no_ram_items;
static uint16_t in_keypad[2], in_disc[2];

static void apply_inputs(uint32_t frame) {
    while (inputs_at && *inputs_at) {
        char *e;
        const unsigned long f = strtoul(inputs_at, &e, 10);
        if (e == inputs_at || f > frame) break;
        while (*e == ' ') e++;
        char name[8] = {0};
        for (int i = 0; i < 7 && *e && *e != ' '; i++) name[i] = *e++;
        const uint16_t v = (uint16_t)strtoul(e, &e, 16);
        const int c = name[0] == 'l' ? 1 : 0;   // intv.ctrl[1] is the left controller
        if (!strncmp(name, "kb", 2) && name[2] >= '0' && name[2] <= '6') intv.keys[name[2] - '0'] = (uint8_t)~v;
        else if (!strcmp(name + 1, "key")) in_keypad[c] = v;
        else if (!strcmp(name + 1, "disc")) in_disc[c] = v;
        inputs_at = strchr(e, '\n') ? strchr(e, '\n') + 1 : e + strlen(e);
    }
    for (int c = 0; c < 2; c++) intv.ctrl[c] = intv_ctrl_code(in_keypad[c], in_disc[c]);
}

static void dump_hook(void) {
    ++dumped;
    if (dump_file) {
        mc_begin(dump_file, "INFR", dumped);
        for (int i = 0; i < 8; i++) mc_u16(dump_file, cp1610.r[i]);
        if (!no_ram_items) {            // (intvoice.desc and intvecs.desc have none: INTV_RAM instead)
            mc_bytes(dump_file, intv.ram8, 256);
            for (int i = 0; i < 352; i++) mc_u16(dump_file, intv.ram16[i]);
        }
        intv_stic_dump_t d;
        intv_stic_dump(&d);
        mc_entries(dump_file, d.regs, 4, 0x33);
        mc_bytes(dump_file, d.gram, 512);
        fflush(dump_file);
    }
    if (ram_file) {
        uint8_t r[240 + 352 * 2];
        memcpy(r, intv.ram8, 240);
        for (int i = 0; i < 352; i++) r[240 + 2 * i] = (uint8_t)intv.ram16[i], r[241 + 2 * i] = (uint8_t)(intv.ram16[i] >> 8);
        fwrite(r, 1, sizeof r, ram_file);
    }
    if (inputs) apply_inputs(dumped);
}

static void samples_hook(const int16_t *x, int n) { fwrite(x, 2, (size_t)n, samples_file); }

static void dump_start(void) {
    const char *path = getenv("INTV_DUMP"), *stop = getenv("INTV_STOP"), *ram = getenv("INTV_RAM");
    const char *in = getenv("INTV_INPUTS"), *smp = getenv("INTV_SAMPLES");
    if (path) dump_file = fopen(path, "wb");
    no_ram_items = getenv("INTV_NO_RAM_ITEMS") != NULL;
    if (ram) ram_file = fopen(ram, "wb");
    if (in) {
        FILE *f = fopen(in, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            const long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            inputs = calloc(1, (size_t)n + 1);
            if (fread(inputs, 1, (size_t)n, f) != (size_t)n) inputs[0] = 0;
            fclose(f);
            inputs_at = inputs;
            apply_inputs(0);
        }
    }
    if (smp && (samples_file = fopen(smp, "wb")) != NULL) intvcv_samples_hook = samples_hook;
    intv_frame_hook = dump_hook;
    stop_at = stop ? (uint32_t)atoi(stop) : 0;
    fprintf(stderr, "intv: starts at TV frame %u\n", (unsigned)cvf_frames());
}
// (a list without samples: a TV frame's worth of silence in INTV_SAMPLES)
static void samples_gap(uint32_t lists_before) {
    if (samples_file && intvcv_talk_lists == lists_before) {
        static const int16_t z[99];
        fwrite(z, 2, 99, samples_file);
    }
    if (samples_file) fflush(samples_file);
}
#define DUMP_START() dump_start()
#define STOPPED() (stop_at && intv.frames >= stop_at)
#define CONTROLLERS() do { if (!inputs) controllers(); } while (0)
#define SAMPLES_GAP(n) samples_gap(n)
#else
#define DUMP_START() do { } while (0)
#define STOPPED() false
#define CONTROLLERS() controllers()
#define SAMPLES_GAP(n) do { } while (0)
#endif

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvf_note("Intellivision");
    cvusb_start();

    load_game();
    if (load_voice()) cart.voice = voice_rom;
    save_start();
    intvcv_init(cart.ecs != NULL, cart.voice != NULL);
    intv_power(scratch + EXEC_AT, grom, &cart);
    nescv_init(&enc);
    if (save_failed) {
        say(8, "THIS GAME SAVES, BUT ITS .SAV");
        say(9, "FILE ON THE CARD CAN'T BE USED.");
        say(11, "ITS SAVES WILL BE LOST WHEN YOU");
        say(12, "LEAVE THE GAME");
        show_text(360);
    }
    late_base = cvf_frames();
    published = 0;
    DUMP_START();
    uint32_t last_note = 0, last_pictures = 0;
    for (;;) {
        serve();
        if (pending || cvf_frames() == seen) continue;
        seen = cvf_frames();
        const uint32_t t0 = time_us_32();
        CONTROLLERS();
        const uint32_t talked = intvcv_talk_lists;
        len = intvcv_list(&enc, list, !STOPPED());
        SAMPLES_GAP(talked);
        (void)talked;
        pending = true;
        const uint32_t us = time_us_32() - t0;
        save_step();
        if (us > worst_us) worst_us = us;
        if (seen - last_note >= 120) {      // every 2 seconds: the note, and the slowest frame since
            last_note = seen;
            slow_us = worst_us;
            worst_us = 0;
            note((uint32_t)(intvcv_pictures - last_pictures + 1) / 2);
            last_pictures = (uint32_t)intvcv_pictures;
        }
    }
}
