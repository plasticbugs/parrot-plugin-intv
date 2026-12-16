// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// intvcv.h -- the Intellivision's picture and sound on the console: the
// STIC's picture (intv.h's intv_pic) into lib/nescv's lists, and the
// AY-3-8914's registers (intv.ay) as SN76489 bytes through lib/ay2sn.
// The plugin's loop and the timing bench (test/bench.c) both use these.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ay2sn/ay2sn.h"
#include "nescv/nescv.h"

// the console's colour (1-15) for each of the Intellivision's 16
extern const uint8_t intvcv_color[16];

// with_ecs: the ECS's AY-3-8914 sounds too; with_voice: the board has the
// Intellivoice (intv_cart_t.voice)
void intvcv_init(bool with_ecs, bool with_voice);
// the picture the last frame drew into the encoder (only while
// nescv_wants_picture(e))
void intvcv_picture(nescv_t *e, uint64_t index);
// this frame's sound bytes for the list; returns how many
int intvcv_sound(uint8_t psg[AY2SN_OUT_MAX]);

// ---- a list's work ----------------------------------------------------------------------------
// One list: the Intellivision runs (run false: it stays where it is), its
// picture goes into the encoder when it wants one, and the list is made
// into list. Returns its length.
//
// Most of the time that's a TV frame's list (nescv_tv_frame) after an
// Intellivision frame, its AY-3-8914 as the console's tones. While the
// Intellivoice talks, the lists run back to back with lib/arcade's 100
// samples each (nescv_pcm_list, 5,913 a second): the speech, and the
// AY-3-8914 as squares beside it, through the console's SN76489 as a DAC.
// The Intellivision then runs a list's time each list (1.013 of its
// frames), so the speech keeps its pitch and the game its speed. The
// samples start 43 ms late, for the DAC's fade-in; they stop, and the
// lists go back to TV frames, once the voice has been quiet for 3/4 s.
size_t intvcv_list(nescv_t *e, uint8_t *list, bool run);
// pictures started (the indexes intvcv_picture had)
extern uint64_t intvcv_pictures;
// lists made with samples, and pictures started in them
extern uint32_t intvcv_talk_lists, intvcv_talk_pictures;
// (tests) each list's samples as they go to the DAC, int16 at 5,913 a second
extern void (*intvcv_samples_hook)(const int16_t *s, int n);
