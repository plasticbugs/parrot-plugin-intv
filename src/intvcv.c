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

#include <stdbool.h>
#include <string.h>

#include "intv.h"

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define INTVCV_HOT __attribute__((section(".time_critical.intvcv")))
#else
#define INTVCV_HOT
#endif

static ay2sn_t snd;
static uint32_t env_seen, env_t, env2_seen, env2_t;
static bool ecs;                        // the ECS's AY too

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

void intvcv_init(bool with_ecs) {
    for (int i = 0; i < 32; i++) lut[i] = intvcv_color[i & 15];
    ay2sn_reset(&snd);
    env_seen = env_t = env2_seen = env2_t = 0;
    ecs = with_ecs;
}

// ---- the sound -----------------------------------------------------------------------------
// The AY-3-8914's registers (8910 order) as an AY-3-8910's for ay2sn. Its
// volumes have a 2-bit envelope field (MAME: the envelope's level shifted
// right by 3 - field): 3 is an 8910's envelope, 2 and 1 its level halved
// and quartered, made a fixed volume here from the envelope's level at the
// frame.

// a channel's volume register (0-15, or the 8914's envelope field in bits
// 4-5) as an 8910's: 0x10 the envelope itself
static uint8_t volume(const uint8_t *ay, int ch, uint32_t t) {
    const uint8_t v = ay[8 + ch];
    const int field = (v >> 4) & 3;
    if (field == 0) return v & 15;
    if (field == 3) return 0x10;
    const int level = ay2sn_env_level(ay[13] & 15, (uint16_t)(ay[11] | ay[12] << 8), t);
    return (uint8_t)(level >> (3 - field));
}

// AY clocks since the envelope's last start, a frame more each call
static uint32_t envelope_time(uint32_t restarts, uint32_t *seen, uint32_t *t) {
    if (restarts != *seen) {
        *seen = restarts;
        *t = 0;
    } else if (*t < 0x40000000u) {
        *t += 29870;                    // AY clocks a frame: 1,789,772.5 / 59.92
    }
    return *t;
}

// the AY's 3 dB steps as the SN76489's 2 dB ones: an attenuation (15 off)
static uint8_t sn_att(int vol) {
    const int a = (15 - vol) * 3 / 2;
    return (uint8_t)(a > 15 ? 15 : a);
}

// The ECS's AY-3-8914 as three more voices, its tones at its volumes, and
// its noise as the console's noise (ay2sn takes it when it's as loud as the
// Intellivision's own AY's noise).
static int ecs_voices(ay2sn_voice_t v[3], ay2sn_noise_t *noise) {
    const uint32_t t = envelope_time(intv.env2_restarts, &env2_seen, &env2_t);
    int noise_vol = 0;
    for (int ch = 0; ch < 3; ch++) {
        uint8_t vol = volume(intv.ay2, ch, t);
        if (vol & 0x10) vol = (uint8_t)ay2sn_env_level(intv.ay2[13] & 15, (uint16_t)(intv.ay2[11] | intv.ay2[12] << 8), t);
        const bool tone = !(intv.ay2[7] >> ch & 1), noisy = !(intv.ay2[7] >> (ch + 3) & 1);
        const uint32_t n = (uint32_t)(intv.ay2[ch * 2] | (intv.ay2[ch * 2 + 1] & 15) << 8);
        v[ch].n = n ? n : 1;
        v[ch].att = tone ? sn_att(vol) : 15;
        if (noisy && vol > noise_vol) noise_vol = vol;
    }
    const int np = intv.ay2[6] & 31;    // white noise at the nearest of the SN76489's fixed rates
    noise->reg = (uint8_t)(0x04 | (np < 23 ? 0 : np < 46 ? 1 : 2));
    noise->att = sn_att(noise_vol);
    noise->n = 0;
    return 3;
}

int intvcv_sound(uint8_t psg[AY2SN_OUT_MAX]) {
    uint8_t r[16];
    memcpy(r, intv.ay, 16);
    const uint32_t t = envelope_time(intv.env_restarts, &env_seen, &env_t);
    for (int ch = 0; ch < 3; ch++) r[8 + ch] = volume(intv.ay, ch, t);
    ay2sn_voice_t extra[3];
    ay2sn_noise_t noise;
    const int n = ecs ? ecs_voices(extra, &noise) : 0;
    const ay2sn_in_t in = {r, intv.env_restarts, n ? extra : NULL, n, n ? &noise : NULL};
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
