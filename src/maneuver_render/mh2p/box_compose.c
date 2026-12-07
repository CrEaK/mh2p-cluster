/*
 * box_compose.c - see box_compose.h.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <string.h>

#include "box_compose.h"

void box_compose_blank(unsigned char *dst, int stride) {
    int x, y;
    for (y = 0; y < BOX_H; y++) {
        unsigned char *row = dst + (size_t)y * stride;
        memset(row, 0, (size_t)stride < (size_t)BOX_BUF_W * 4 ? (size_t)stride : (size_t)BOX_BUF_W * 4);
        for (x = 0; x < BOX_USED_W; x++) row[x * 4 + 3] = 255;
    }
}

void box_compose_picture(unsigned char *dst, int stride,
                         const unsigned char *rgba, int w, int h) {
    int x, y, cw = w < BOX_FRAME_W ? w : BOX_FRAME_W, ch = h < BOX_SHOW_H ? h : BOX_SHOW_H;
    for (y = 0; y < ch; y++) {
        /* top row of the picture is the last row glReadPixels returned */
        const unsigned char *s = rgba + (size_t)(h - 1 - y) * w * 4;
        unsigned char *c = dst + (size_t)(BOX_FRAME_Y + BOX_SHOW_Y + y) * stride;
        unsigned char *a = c + BOX_FRAME_W * 4;
        for (x = 0; x < cw; x++, s += 4, c += 4, a += 4) {
            c[0] = s[2]; c[1] = s[1]; c[2] = s[0]; c[3] = 255;
            a[0] = 0;    a[1] = 0;    a[2] = s[3]; a[3] = 255;
        }
    }
}

void box_compose_annotation(unsigned char *dst, int stride,
                            const unsigned char *blob, int n) {
    unsigned char *row = dst + (size_t)BOX_ANNOT_ROW * stride;
    int k, px = (n + 2) / 3;
    if (px > BOX_USED_W) px = BOX_USED_W;
    for (k = 0; k < px; k++) {
        unsigned char *q = row + k * 4;
        q[2] = blob[3 * k];
        q[1] = 3 * k + 1 < n ? blob[3 * k + 1] : 0;
        q[0] = 3 * k + 2 < n ? blob[3 * k + 2] : 0;
        q[3] = 255;
    }
}
