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

// with_ecs: the ECS's AY-3-8914 sounds too
void intvcv_init(bool with_ecs);
// the picture the last frame drew into the encoder (only while
// nescv_wants_picture(e))
void intvcv_picture(nescv_t *e, uint64_t index);
// this frame's sound bytes for the list; returns how many
int intvcv_sound(uint8_t psg[AY2SN_OUT_MAX]);
