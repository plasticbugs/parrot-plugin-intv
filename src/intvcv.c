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

#include "arcade/arcdac.h"
#include "intv.h"
#include "intvspr.h"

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

static void voice_init(bool on);

void intvcv_init(bool with_ecs, bool with_voice) {
    for (int i = 0; i < 32; i++) lut[i] = intvcv_color[i & 15];
    ay2sn_reset(&snd);
    env_seen = env_t = env2_seen = env2_t = 0;
    ecs = with_ecs;
    voice_init(with_voice);
    intvspr_init(true);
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
    intvspr_give(e);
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

// ---- the Intellivoice: lists with samples ----------------------------------------------------
// The voice's samples (9,285 a second, MAME's int16) wait in vb. A list
// with samples plays 100 DAC samples, each the voice's mean over its time
// (1.5703 of the voice's samples: a box filter, as the cart's samples are
// the mean of the board's sound over their time), mixed with the
// AY-3-8914's tones and noise as the console's SN76489 would play them
// (ay2sn's state: its dividers and attenuations), as squares that are
// the mean over each sample's time too.
//
// The mix is MAME's: the speech at 1.00, each AY-3-8914 output at 0.33,
// where its full volume swings 0.5 (MAME's normalised table, -0.125 to
// 0.375). A tone at attenuation 0 swings 1.0 of the DAC's units (64 x
// 512 / 2.40 of a sample), so the speech is 2.525 times MAME's int16.
#define VB          2048                // the voice's samples waiting (a power of 2): PRE and up to 4 frames' worth
#define VB_MASK     (VB - 1)
#define PRE         402                 // zeros before the speech: the DAC's 256-sample fade-in
#define HOLD        (INTV_VOICE_RATE * 3 / 4)   // the lists stay with samples 3/4 s after the last sound
// the voice's samples in a DAC sample's time, << 16: 9,285 x (60,538 / 100) / 3,579,545
#define STEP_Q16    ((uint64_t)INTV_VOICE_RATE * ARC_PCM_PERIOD_T * 65536u / ARC_PCM_N / ARC_CONSOLE_HZ)
#define P_Q8        ((uint32_t)ARC_PCM_PERIOD_T * 256u / ARC_PCM_N)    // console clocks a DAC sample, << 8
#define SPEECH_Q8   646                 // 2.525 << 8
#define HALF_UNIT   6827                // half the DAC's unit (13,653), a square's swing either side

static int16_t vb[VB];
static uint64_t vb_in;                  // samples put in vb so far (from PRE: zeros before)
static uint64_t vb_pos;                 // where the next DAC sample starts in vb, << 16
static uint64_t last_sound;             // just past vb's last sample that wasn't 0
static uint64_t board_q16;              // the voice's samples the board has made by now, << 16, while talking
static arc_dac_t dac;
static bool voice, talking;
static int after;                       // plain lists of silence still to make after the samples
uint64_t intvcv_pictures;
uint32_t intvcv_talk_lists, intvcv_talk_pictures;
void (*intvcv_samples_hook)(const int16_t *s, int n);

// the console's SN76489 as squares: each tone's phase in console clocks << 8
typedef struct {
    uint32_t ph, period;                // period: a whole cycle (two halves), << 8; 0 off
    int32_t amp;                        // half its swing, in samples
} square_t;
static square_t sq[3];
static uint32_t nz_ph, nz_period;       // the noise's shift period, << 8 (0: off)
static int32_t nz_amp;
static uint16_t lfsr = 0x4000;
static bool nz_white;

static void voice_init(bool on) {
    voice = on;
    talking = false;
    after = 0;
    memset(vb, 0, sizeof vb);
    vb_in = PRE;
    vb_pos = 0;
    last_sound = 0;
    intvcv_pictures = 0;
    intvcv_talk_lists = intvcv_talk_pictures = 0;
    if (on) arc_dac_init(&dac);
}

// the board's samples so far into vb
static void take(void) {
    int16_t t[256];
    int n;
    do {
        n = intv_voice_take(t, 256);
        for (int i = 0; i < n; i++) {
            if (t[i]) last_sound = vb_in + (uint64_t)i + 1;
            vb[(vb_in + (uint64_t)i) & VB_MASK] = t[i];
        }
        vb_in += (uint64_t)n;
    } while (n == 256);
}

// the voice's mean over [a, b) (<< 16)
static int32_t box(uint64_t a, uint64_t b) {
    int64_t acc = 0;
    for (uint64_t p = a; p < b;) {
        const uint64_t i = p >> 16;
        uint64_t next = (i + 1) << 16;
        if (next > b) next = b;
        acc += (int64_t)vb[i & VB_MASK] * (int64_t)(next - p);
        p = next;
    }
    return (int32_t)(acc / (int64_t)(b - a));
}

// the console's chip as ay2sn has it now, as squares
static void squares(void) {
    for (int c = 0; c < 3; c++) {
        const uint32_t n = snd.n[c];
        const bool on = snd.att[c] < 15 && n >= 1 && n <= 1024;
        const uint32_t period = on ? 32u * n << 8 : 0;
        if (period != sq[c].period) sq[c].ph = 0, sq[c].period = period;
        sq[c].amp = on ? (int32_t)(dac.ladder[c][snd.att[c]] * HALF_UNIT) : 0;
    }
    const uint8_t r = snd.noise;
    const bool on = r != 0xFF && snd.att[3] < 15;
    nz_white = r & 4;
    uint32_t p = 0;
    if (on) p = (r & 3) == 3 ? (snd.n[2] >= 1 && snd.n[2] <= 1024 ? 32u * snd.n[2] : 0) : 512u << (r & 3);
    nz_period = p << 8;
    if (nz_ph >= nz_period) nz_ph = 0;
    nz_amp = on && p ? (int32_t)(dac.ladder[0][snd.att[3]] * HALF_UNIT) : 0;
}

// the integral of a +1 / -1 square (period 2h) from its start: a triangle
static inline uint32_t tri(uint32_t ph, uint32_t period) {
    const uint32_t h = period >> 1;
    return ph < h ? ph : period - ph;
}

// one DAC sample's worth of the squares and the noise
static int32_t tones(void) {
    int32_t out = 0;
    for (int c = 0; c < 3; c++) {
        square_t *q = &sq[c];
        if (!q->period) continue;
        const uint32_t ph = (q->ph + P_Q8) % q->period;
        const int32_t d = (int32_t)tri(ph, q->period) - (int32_t)tri(q->ph, q->period);
        q->ph = ph;
        if (q->amp) out += (int32_t)((int64_t)q->amp * d / (int32_t)P_Q8);
    }
    if (nz_period) {
        int32_t acc = 0;
        uint32_t left = P_Q8;
        for (int k = 0; left && k < 24; k++) {
            uint32_t seg = nz_period - nz_ph;
            if (seg > left) seg = left;
            acc += lfsr & 1 ? (int32_t)seg : -(int32_t)seg;
            nz_ph += seg;
            left -= seg;
            if (nz_ph >= nz_period) {   // a shift: SN76489's 15 bits, white taps 0 and 1
                nz_ph = 0;
                const uint16_t fb = nz_white ? (uint16_t)((lfsr ^ (lfsr >> 1)) & 1) : (uint16_t)(lfsr & 1);
                lfsr = (uint16_t)((lfsr >> 1) | (fb << 14));
            }
        }
        if (left) acc += lfsr & 1 ? (int32_t)left : -(int32_t)left;
        if (nz_amp) out += (int32_t)((int64_t)nz_amp * acc / (int32_t)P_Q8);
    }
    return out;
}

// a list with samples: the board a list's time on, then its 100 samples
static size_t talk_list(nescv_t *e, uint8_t *list, bool run) {
    const uint64_t end = vb_pos + ARC_PCM_N * STEP_Q16;
    const uint64_t want = (end >> 16) + 1;  // vb's samples the list reads
    board_q16 += ARC_PCM_N * STEP_Q16;
    uint64_t target = board_q16 >> 16;      // the board's samples by this list's end
    if (want > vb_in && intv_voice_taken() + (want - vb_in) > target)
        target = intv_voice_taken() + (want - vb_in);   // (and at least what the list reads)
    if (run) {
        intv_run_voice(target);
        take();
    }
    while (vb_in < want) vb[vb_in++ & VB_MASK] = 0;     // (stopped: silence)
    uint8_t psg[AY2SN_OUT_MAX];
    (void)intvcv_sound(psg);                // (the chip's state, for the squares; its bytes aren't sent)
    squares();
    int16_t s[ARC_PCM_N];
    for (int k = 0; k < ARC_PCM_N; k++) {
        const uint64_t a = vb_pos + (uint64_t)k * STEP_Q16;
        int32_t v = (box(a, a + STEP_Q16) * SPEECH_Q8 >> 8) + tones();
        s[k] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
    }
    vb_pos = end;
    if (intvcv_samples_hook) intvcv_samples_hook(s, ARC_PCM_N);
    intvcv_talk_lists++;
    if (nescv_wants_picture(e)) {
        intvcv_picture(e, ++intvcv_pictures);
        intvcv_talk_pictures++;
    }
    const size_t n = nescv_pcm_list(e, arc_dac_samples(&dac, s, ARC_PCM_N), list);
    if (intv_voice_idle() && (vb_pos >> 16) > last_sound + HOLD) {
        talking = false;                    // back to TV frames: two lists of silence first
        after = 2;
    }
    return n;
}

size_t intvcv_list(nescv_t *e, uint8_t *list, bool run) {
    if (talking) return talk_list(e, list, run);
    if (run) intv_frame();
    if (voice) {
        take();
        // keep PRE samples (zeros, or what's still to play) before the frame's
        if (!intv_voice_idle() || last_sound > vb_in - PRE) {
            if (!after) {
                talking = true;             // from the next list on (vb_pos is PRE zeros back)
                board_q16 = intv_voice_taken() << 16;
            }
        } else {
            vb_pos = (vb_in - PRE) << 16;
        }
    }
    if (after) {
        after--;
        uint8_t psg[16];
        const size_t n = arc_list_after(list, psg, arc_dac_silence(&dac, psg));
        if (!after) {                       // the console's tones are the DAC's now: ay2sn writes them all again
            for (int c = 0; c < 3; c++) snd.n[c] = 0xFFFF;
            snd.noise = 0xFF;
        }
        return n;
    }
    if (nescv_wants_picture(e)) intvcv_picture(e, ++intvcv_pictures);
    uint8_t psg[AY2SN_OUT_MAX];
    const int npsg = intvcv_sound(psg);
    return nescv_tv_frame(e, psg, npsg, list);
}

