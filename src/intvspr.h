// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// intvspr.h -- the STIC's MOBs as the ColecoVision's own sprites.
//
// The console's picture has two colours in 8 pixels, so a MOB drawn into it
// runs its colour into the card behind it. As one of the console's sprites
// it keeps its own colour, and the card behind it keeps its two.
//
// The STIC has eight MOBs, 8 pixels wide (or 16) and 8 to 128 lines high,
// in one colour each. The console's sprites are 16 x 16. A MOB's pixels go
// to the same places as in the picture (intvcv.c: each pair of the STIC's
// pixels is three of the console's), so 8 are 12 across and most MOBs take
// one sprite. The parts of a MOB behind a card or past the edge are left
// clear in it.
//
// The console shows four sprites on a line. Where the MOBs need more, the
// one that loses least by it goes into the picture as before, and stays
// there until they have all fitted for a while, so it doesn't change back
// and forth. lib/nescv shows a picture and its sprites together.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "nescv/nescv.h"

void intvspr_init(bool on);         // off: every MOB into the picture
// the picture's sprites, before its bands
void intvspr_give(nescv_t *e);
// (tests) times a MOB went into the picture for want of room, and frames
// with one there
extern uint32_t intvspr_moves, intvspr_frames_with;
