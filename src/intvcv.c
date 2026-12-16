// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// intvcv.c -- the Intellivision's picture and sound on the console
// (intvcv.h).
//
// The picture. The STIC's 160 x 96 cards are 192 lines on the TV, each card
// row two lines as on a real Intellivision, so lines map one to one. Across,
// each pair of the STIC's pixels is three of the TMS9918's (1.5 times: the
// STIC's pixel clock is 3.58 MHz, the TMS9918's 5.37), 240 wide at x
// 8-247, with the border colour either side and in the TMS9918's border.
// Each 8-pixel row of a TMS9918 cell has two colours (nescv picks them), so
// where a card's colours meet another's in one cell, or a MOB's, some
// pixels take a neighbour's colour.
#include "intvcv.h"

#include <string.h>

#include "intv.h"

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define INTVCV_HOT __attribute__((section(".time_critical.intvcv")))
#else
#define INTVCV_HOT
#endif

static ay2sn_t snd;
static uint32_t env_seen, env_t;

// ---- the console's colours for the Intellivision's 16 ------------------------------------
// The nearest of the TMS9918's 15 that keeps them apart. Tan and grey
// share the TMS9918's grey, and brown (an olive) is dark red, the
// TMS9918's two yellows going to yellow and orange.
const uint8_t intvcv_color[16] = {
    1,  // black
    4,  // blue: dark blue
    8,  // red: medium red
    14, // tan: grey
    12, // dark green
    2,  // green: medium green
    11, // yellow: light yellow
    15, // white
    14, // grey
    7,  // cyan
    10, // orange: dark yellow
    6,  // brown: dark red
    9,  // pink: light red
    5,  // light blue
    3,  // yellow green: light green
    13, // purple: magenta
};
static uint8_t lut[32];                 // a picture byte (colour | 0x10) -> the console's colour

void intvcv_init(void) {
    for (int i = 0; i < 32; i++) lut[i] = intvcv_color[i & 15];
    ay2sn_reset(&snd);
    env_seen = env_t = 0;
}

// ---- the sound -----------------------------------------------------------------------------
// The AY-3-8914's registers (8910 order) as an AY-3-8910's for ay2sn. Its
// volumes have a 2-bit envelope field (MAME: the envelope's level shifted
// right by 3 - field): 3 is an 8910's envelope, 2 and 1 its level halved
// and quartered, made a fixed volume here from the envelope's level at the
// frame.

int intvcv_sound(uint8_t psg[AY2SN_OUT_MAX]) {
    uint8_t r[16];
    memcpy(r, intv.ay, 16);
    if (intv.env_restarts != env_seen) {
        env_seen = intv.env_restarts;
        env_t = 0;
    } else if (env_t < 0x40000000u) {
        env_t += 29870;                 // AY clocks a frame: 1,789,772.5 / 59.92
    }
    for (int ch = 0; ch < 3; ch++) {
        const uint8_t v = intv.ay[8 + ch];
        const int field = (v >> 4) & 3;
        if (field == 0) {
            r[8 + ch] = v & 15;
        } else if (field == 3) {
            r[8 + ch] = 0x10;
        } else {
            const int level = ay2sn_env_level(intv.ay[13] & 15, (uint16_t)(intv.ay[11] | intv.ay[12] << 8), env_t);
            r[8 + ch] = (uint8_t)(level >> (3 - field));
        }
    }
    const ay2sn_in_t in = {r, intv.env_restarts, NULL, 0, NULL};
    return ay2sn_frame(&snd, &in, psg);
}

// ---- the picture ---------------------------------------------------------------------------
// Each pair of the STIC's pixels is three of the TMS9918's: the first twice.
// The bytes go to nescv as the console's colours already (lut NULL: its
// faster path).
static uint8_t band[8][256];

INTVCV_HOT void intvcv_picture(nescv_t *e, uint64_t index) {
    const uint8_t border = intvcv_color[intv_pic.border & 15];
    for (int r = 0; r < 24; r++) {
        for (int j = 0; j < 8; j++) {
            const uint8_t *in = intv_pic.px[r * 8 + j];
            uint8_t *out = band[j];
            memset(out, border, 8);
            out += 8;
            for (int x = 0; x < INTV_W; x += 2) {
                const uint8_t a = lut[in[x]], b = lut[in[x + 1]];
                out[0] = a, out[1] = a, out[2] = b;
                out += 3;
            }
            memset(out, border, 8);
        }
        nescv_band(e, r, band[0], 256, NULL);
    }
    nescv_band_done(e, index, border);
}
