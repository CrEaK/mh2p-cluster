/*
 * text.h - one line of text over the turn scene (distance to the turn), drawn
 * from a prebuilt glyph atlas (font_atlas.h, Barlow, SIL OFL 1.1).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_TEXT_H
#define MH2P_TEXT_H

#include "protocol.h"

/* CMD_TEXT payload (mh2p-cluster addition to protocol.h):
 *   [0]      align: 0 left, 1 centre, 2 right (x is that edge / the centre)
 *   [1]      cap height in window pixels (0: default 22)
 *   [2..3]   x, BE u16, window pixels
 *   [4..5]   y, BE u16, window pixels, top of the capital letters
 *   [6..45]  text, ASCII, NUL padded (40 bytes); empty = no text
 * CMD_CLEAR also removes the text. */
#define CMD_TEXT 0x10

typedef struct {
    int align, cap_px, x, y;
    char s[41];
} cr_text_t;

void text_decode(const unsigned char *payload, cr_text_t *out);
/* Draws into the bound default framebuffer of fb_w x fb_h pixels; scale is
 * framebuffer pixels per window pixel (2 on a Retina Mac, 1 on the car). */
void text_draw(const cr_text_t *t, int fb_w, int fb_h, float scale, float alpha);

#endif
