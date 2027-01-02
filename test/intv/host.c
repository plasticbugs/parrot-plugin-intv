// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// host.c -- the board (src/intv.c, src/cart.c) on the Mac, for a compare
// with MAME's intv driver (tools/mame-compare, test/intv/intv.desc):
//
//   host -exec exec.bin -grom grom.bin -game GAME.int [-ecs ECS.bin]
//        [-voice ivoice.bin [-speech FILE]] [-ram FILE]
//        [-frames N] [-script FILE] [-dump FILE] [-pix FILE] [-pixevery N]
//        [-ppm PREFIX] [-ppmevery N] [-text 1]
//
// With -ecs the board has the ECS (MAME's intvecs), and with -voice the
// Intellivoice (MAME's intvoice, or intvecs's speech): -speech writes its
// samples as they're made, raw 16-bit at 9,285 a second, MAME's stream's.
// -ram writes the RAM each frame as test/intv/ramtap.lua does in MAME.
//
// The script's names: lkey, ldisc (the left controller), rkey, rdisc (the
// right): the keypad's and disc's bits as test/intv/intv.desc gives them;
// kb0 .. kb6: the ECS keyboard's rows (test/intv/intvecs.desc).
// -text prints the screen's letters at the end (mkbig.py's test carts).
// -ppm writes the 189 x 240 picture MAME shows as PREFIX-NNNNN.ppm.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart.h"
#include "cp1610.h"
#include "intv.h"
#include "mame_compare.h"
#include "swzip.h"

static const uint32_t rgb16[16] = {0x000000, 0x002dff, 0xff3d10, 0xc9cfab, 0x386b3f, 0x00a756, 0xfaea50, 0xfffcff,
                                   0xbdacc8, 0x24b8ff, 0xffb41f, 0x546e00, 0xff4e57, 0xa496ff, 0x75cc80, 0xb51a58};

static uint8_t *slurp(const char *path, size_t *n, size_t extra) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = calloc(1, (size_t)len + extra);
    if (fread(p, 1, (size_t)len, f) != (size_t)len) { perror(path); exit(1); }
    fclose(f);
    *n = (size_t)len;
    return p;
}

// MAME's 189 x 240 picture from the board's
static void full_picture(uint32_t *out) {
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 189; x++) {
            int c = intv_pic.border;
            if (x >= INTV_X0 && x < INTV_X0 + INTV_W && y >= INTV_Y0 && y < INTV_Y0 + INTV_H)
                c = intv_pic.px[y - INTV_Y0][x - INTV_X0];
            out[y * 189 + x] = rgb16[c & 15];
        }
}

static FILE *dump, *pix, *ram;
static bool ecs, voice;
static int pixevery, ppmevery;
static const char *ppm;
static bool show;
static uint32_t frame;
static uint32_t picture[189 * 240], last[189 * 240];

static void hook(void) {
    frame++;
    if (dump) {
        mc_begin(dump, "INFR", frame);
        for (int i = 0; i < 8; i++) mc_u16(dump, cp1610.r[i]);
        if (!ecs && !voice) {           // (intvecs.desc and intvoice.desc have no RAM: no save items in Lua)
            mc_bytes(dump, intv.ram8, 256);
            for (int i = 0; i < 352; i++) mc_u16(dump, intv.ram16[i]);
        }
        intv_stic_dump_t s;
        intv_stic_dump(&s);
        mc_entries(dump, s.regs, 4, 0x33);
        mc_bytes(dump, s.gram, 512);
    }
    if (ram) {                          // test/intv/ramtap.lua's record
        uint8_t r[240 + 352 * 2];
        memcpy(r, intv.ram8, 240);
        for (int i = 0; i < 352; i++) r[240 + 2 * i] = (uint8_t)intv.ram16[i], r[241 + 2 * i] = (uint8_t)(intv.ram16[i] >> 8);
        fwrite(r, 1, sizeof r, ram);
    }
    // MAME's screen gives, at frame n's frame_done, the picture its update
    // copied at frame n - 1: the STIC's from the interrupt before that. The
    // board's intv_pic here is the last interrupt's, so the one to write is
    // the frame before's.
    memcpy(picture, last, sizeof picture);
    full_picture(last);
    if (pix && pixevery && frame % pixevery == 0) mc_pix(pix, frame, 189, 240, picture);
    if (ppm && ppmevery && frame % ppmevery == 0) {
        char name[512];
        snprintf(name, sizeof name, "%s-%05u.ppm", ppm, frame);
        FILE *f = fopen(name, "wb");
        fprintf(f, "P6\n189 240\n255\n");
        for (int i = 0; i < 189 * 240; i++) {
            const uint8_t px[3] = {(uint8_t)(picture[i] >> 16), (uint8_t)(picture[i] >> 8), (uint8_t)picture[i]};
            fwrite(px, 1, 3, f);
        }
        fclose(f);
    }
}

int main(int argc, char **argv) {
    const char *exec_path = NULL, *grom_path = NULL, *game = NULL, *script = NULL, *dump_path = NULL, *pix_path = NULL;
    const char *ecs_path = NULL, *voice_path = NULL, *speech_path = NULL, *ram_path = NULL;
    uint32_t frames = 600;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-exec")) exec_path = argv[i + 1];
        else if (!strcmp(argv[i], "-grom")) grom_path = argv[i + 1];
        else if (!strcmp(argv[i], "-game")) game = argv[i + 1];
        else if (!strcmp(argv[i], "-ecs")) ecs_path = argv[i + 1];
        else if (!strcmp(argv[i], "-voice")) voice_path = argv[i + 1];
        else if (!strcmp(argv[i], "-speech")) speech_path = argv[i + 1];
        else if (!strcmp(argv[i], "-ram")) ram_path = argv[i + 1];
        else if (!strcmp(argv[i], "-frames")) frames = (uint32_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-script")) script = argv[i + 1];
        else if (!strcmp(argv[i], "-dump")) dump_path = argv[i + 1];
        else if (!strcmp(argv[i], "-pix")) pix_path = argv[i + 1];
        else if (!strcmp(argv[i], "-pixevery")) pixevery = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-ppm")) ppm = argv[i + 1];
        else if (!strcmp(argv[i], "-ppmevery")) ppmevery = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-text")) show = atoi(argv[i + 1]);
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    if (!exec_path || !grom_path || !game) {
        fprintf(stderr, "usage: host -exec exec.bin -grom grom.bin -game GAME.int [options]\n");
        return 1;
    }
    size_t n;
    uint8_t *exec = slurp(exec_path, &n, 0);
    uint8_t *grom = slurp(grom_path, &n, 0);
    size_t gn;
    const size_t room = 0x100000;       // words: 2 MB, as the plugin's PSRAM has for a game
    uint16_t *buf = calloc(room, 2);
    uint8_t *g = slurp(game, &gn, 0);
    const size_t len = strlen(game);
    bool rom = len > 4 && !strcasecmp(game + len - 4, ".rom");
    if (len > 4 && !strcasecmp(game + len - 4, ".zip")) {
        // the zip's biggest entry, as the plugin takes it
        swzip_entry_t e, best = {0};
        for (int i = 0; swzip_entry(g, (uint32_t)gn, i, &e); i++)
            if (e.usize > best.usize) best = e;
        if (!best.data || best.usize > room * 2 || !swzip_read(&best, (uint8_t *)buf)) { fprintf(stderr, "%s: no game in it\n", game); return 1; }
        gn = best.usize;
        const uint8_t *b = (const uint8_t *)buf;
        rom = gn > 3 && b[0] == 0xa8 && (b[1] ^ b[2]) == 0xff;
    } else {
        if (gn > room * 2) { fprintf(stderr, "too big\n"); return 1; }
        memcpy(buf, g, gn);
    }
    static intv_cart_t cart;
    cart_info_t info;
    // a .cfg beside a .bin or .int, as the plugin has it
    size_t cn = 0;
    char *cfg = NULL, cfg_path[1024];
    snprintf(cfg_path, sizeof cfg_path - 4, "%s", game);
    if (!rom && strrchr(cfg_path, '.')) {
        strcpy(strrchr(cfg_path, '.'), ".cfg");
        FILE *f = fopen(cfg_path, "rb");
        if (f) fclose(f), cfg = (char *)slurp(cfg_path, &cn, 0);
        if (cfg && (!cart_is_cfg(cfg, cn) || cart_listed((uint8_t *)buf, gn))) cn = 0;
    }
    cart_mem_t mem = {{calloc(0x100000, 2), NULL}, {0x100000, 0}};
    int r = cn ? cart_cfg(&cart, buf, gn, cfg, cn, &mem, &info) : cart_load(&cart, buf, gn, room, rom, &info);
    if (r == CART_OK && rom) r = cart_rom(&cart, &mem, &info);
    if (r != CART_OK) { fprintf(stderr, "%s: cart_load %d, line %d\n", game, r, info.line); return 1; }
    fprintf(stderr, "%s: crc %08x, %u words, type %d, %s%s\n", game, info.crc, info.words, info.type,
            cn ? "by its .cfg" : info.known ? "from the table" : "by its size", info.ecs ? ", needs the ECS" : "");
    static uint16_t ecs_rom[0x3000];
    if (ecs_path) {
        size_t en;
        const uint8_t *e = slurp(ecs_path, &en, 0);
        if (en != sizeof ecs_rom) { fprintf(stderr, "%s: not 24K\n", ecs_path); return 1; }
        for (size_t i = 0; i < 0x3000; i++) ecs_rom[i] = (uint16_t)(e[2 * i] << 8 | e[2 * i + 1]);
        cart.ecs = ecs_rom;
        ecs = true;
    }

    static uint8_t voice_rom[0x800];
    FILE *speech = NULL;
    if (voice_path) {
        size_t vn;
        const uint8_t *v = slurp(voice_path, &vn, 0);
        if (vn != sizeof voice_rom) { fprintf(stderr, "%s: not 2K\n", voice_path); return 1; }
        memcpy(voice_rom, v, sizeof voice_rom);
        cart.voice = voice_rom;
        voice = true;
        if (speech_path && !(speech = fopen(speech_path, "wb"))) { perror(speech_path); return 1; }
    }

    mc_script_t s;
    if (mc_script_load(script, &s) != 0) { perror(script); return 1; }
    if (dump_path) dump = fopen(dump_path, "wb");
    if (ram_path && !(ram = fopen(ram_path, "wb"))) { perror(ram_path); return 1; }
#ifdef INTV_VOICE_LOG
    extern FILE *intv_voice_log;
    if (getenv("INTV_VOICE_LOG")) intv_voice_log = fopen(getenv("INTV_VOICE_LOG"), "w");
#endif
    if (pix_path) pix = fopen(pix_path, "wb");
    if (pix_path) mc_pix_rot(pix_path, 0, 0, 0);
    intv_frame_hook = hook;
    intv_power(exec, grom, &cart);
    uint16_t key[2] = {0, 0}, disc[2] = {0, 0};     // [0] right, [1] left
    while (frame < frames) {
        intv_frame();
        if (speech) {                   // the Intellivoice's samples, as MAME's stream makes them
            int16_t sp[1024];
            const int k = intv_voice_take(sp, 1024);
            fwrite(sp, 2, (size_t)k, speech);
        }
        for (int i = 0; i < s.n; i++)
            if (s.ev[i].frame == frame) {
                const char *nm = s.ev[i].name;
                const uint16_t v = (uint16_t)s.ev[i].value;
                if (!strcmp(nm, "lkey")) key[1] = v;
                else if (!strcmp(nm, "ldisc")) disc[1] = v;
                else if (!strcmp(nm, "rkey")) key[0] = v;
                else if (!strcmp(nm, "rdisc")) disc[0] = v;
                else if (!strncmp(nm, "kb", 2) && nm[2] >= '0' && nm[2] <= '6') intv.keys[nm[2] - '0'] = (uint8_t)~v;
            }
        for (int c = 0; c < 2; c++) intv.ctrl[c] = intv_ctrl_code(key[c], disc[c]);
    }
    if (show)                           // the screen's letters, a line a row
        for (int y = 0; y < 12; y++, putchar('\n'))
            for (int x = 0; x < 20; x++) {
                const uint16_t w = intv.ram16[y * 20 + x];
                putchar((w & 0xF800) == 0 ? (w >> 3) + 32 : '?');
            }
    if (speech) fclose(speech);
    if (ram) fclose(ram);
    if (dump) fclose(dump);
    if (pix) fclose(pix);
    return 0;
}
