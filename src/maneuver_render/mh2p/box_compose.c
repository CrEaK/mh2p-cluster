/*
 * box_compose.c - see box_compose.h.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <string.h>

#include "box_compose.h"

/* RGB bytes of the Asian firmware's annotation row (HudProbe 5 at fantao888's, BoxAsTest at brian06100227's,
 * 2026-12-14/15, MH2p_AS_AUG35_P2873): one sub-frame 294 wide (byte 23) */
const unsigned char box_as_annotation[BOX_AS_ANNOT_N] = {
    0x41, 0x0b, 0x08, 0x00, 0x5f, 0x13, 0x00, 0x01, 0x00, 0x55, 0x10, 0x00, 0x02, 0x02, 0x34, 0x00, 0x01, 0x00,
    0x00, 0x70, 0x00, 0x00, 0x00, 0x26, 0x26, 0x01, 0x42, 0x01, 0x14, 0x11, 0x00, 0x07, 0x00
};

void box_layout_for(int style, int pic_y, box_layout_t *l) {
    int last = BOX_ANNOT_ROW - BOX_SHOW_H;      /* the picture ends above the annotation row */
    l->buf_w = BOX_BUF_W;
    l->opacity = 1;
    if (style == 3) {
        l->style = 3;
        l->used_w = BOX3_USED_W;
        l->frame_w = BOX3_FRAME_W;
        l->frame_h = BOX3_FRAME_H;
        l->pic_x = (BOX3_FRAME_W - BOX_PIC_W) / 2;
        l->pic_y = pic_y < 0 ? BOX3_PIC_Y : pic_y;
    } else {
        l->style = 1;
        l->used_w = BOX_USED_W;
        l->frame_w = BOX_FRAME_W;
        l->frame_h = BOX_FRAME_H;
        l->pic_x = 0;
        l->pic_y = pic_y < 0 ? BOX_FRAME_Y : pic_y;
    }
    if (l->pic_y > last) l->pic_y = last;
}

/* style 3 of it (fantao888's A6 in the Performance layout's small view, issue23-5 and issue23-6, 2026-12-15/16):
 * one sub-frame 429 wide (byte 23) */
const unsigned char box_as_annotation3[BOX_AS_ANNOT_N] = {
    0x41, 0x0b, 0x08, 0x00, 0x5f, 0x13, 0x00, 0x01, 0x00, 0x55, 0x10, 0x00, 0x02, 0x02, 0x34, 0x00, 0x01, 0x00,
    0x00, 0x70, 0x00, 0x00, 0x00, 0xad, 0x1c, 0x01, 0x30, 0x01, 0x14, 0x17, 0x00, 0x07, 0x00
};

void box_layout_as(box_layout_t *l) {
    box_layout_as_style(1, l);
}

void box_layout_as_style(int style, box_layout_t *l) {
    box_layout_for(style == 3 ? 3 : 1, -1, l);
    l->buf_w = BOX_AS_BUF_W;
    l->opacity = 0;
    if (l->style == 3) {
        l->used_w = BOX_AS_BUF_W;
        l->frame_w = BOX_AS_BUF_W;
        l->frame_h = BOX_AS3_FRAME_H;
        l->pic_x = (BOX_AS_BUF_W - BOX_PIC_W) / 2;
    } else {
        l->used_w = BOX_FRAME_W;
    }
}

void box_compose_blank(unsigned char *dst, int stride, const box_layout_t *l) {
    int x, y;
    size_t n = (size_t)stride < (size_t)l->buf_w * 4 ? (size_t)stride : (size_t)l->buf_w * 4;
    for (y = 0; y < BOX_H; y++) {
        unsigned char *row = dst + (size_t)y * stride;
        memset(row, 0, n);
        for (x = 0; x < l->used_w; x++) row[x * 4 + 3] = 255;
    }
}

void box_compose_picture(unsigned char *dst, int stride, const box_layout_t *l,
                         const unsigned char *rgba, int w, int h) {
    int x, y, cw = w < BOX_PIC_W ? w : BOX_PIC_W, ch = h < BOX_SHOW_H ? h : BOX_SHOW_H;
    if (cw > l->frame_w - l->pic_x) cw = l->frame_w - l->pic_x;
    if (ch > BOX_ANNOT_ROW - l->pic_y) ch = BOX_ANNOT_ROW - l->pic_y;
    for (y = 0; y < ch; y++) {
        /* top row of the picture is the last row glReadPixels returned */
        const unsigned char *s = rgba + (size_t)(h - 1 - y) * w * 4;
        unsigned char *c = dst + (size_t)(l->pic_y + y) * stride + (size_t)l->pic_x * 4;
        unsigned char *a = c + (size_t)l->frame_w * 4;
        if (!l->opacity) {
            for (x = 0; x < cw; x++, s += 4, c += 4) {
                c[0] = s[2]; c[1] = s[1]; c[2] = s[0]; c[3] = 255;
            }
            continue;
        }
        for (x = 0; x < cw; x++, s += 4, c += 4, a += 4) {
            c[0] = s[2]; c[1] = s[1]; c[2] = s[0]; c[3] = 255;
            a[0] = 0;    a[1] = 0;    a[2] = s[3]; a[3] = 255;
        }
    }
}

void box_compose_annotation(unsigned char *dst, int stride, const box_layout_t *l,
                            const unsigned char *blob, int n) {
    unsigned char *row = dst + (size_t)BOX_ANNOT_ROW * stride;
    int k, px = (n + 2) / 3;
    if (px > l->used_w) px = l->used_w;
    for (k = 0; k < px; k++) {
        unsigned char *q = row + k * 4;
        q[2] = blob[3 * k];
        q[1] = 3 * k + 1 < n ? blob[3 * k + 1] : 0;
        q[0] = 3 * k + 2 < n ? blob[3 * k + 2] : 0;
        q[3] = 255;
    }
}

int box_style_of_annotation(const unsigned char *a24) {
    if (a24[0] != 0x41 || a24[1] != 0x0b || a24[2] != 0x08) return 0;
    if (a24[23] == (BOX_FRAME_W & 0xff)) return 1;
    if (a24[23] == (BOX3_FRAME_W & 0xff)) return 3;
    return 0;
}

int box_annotation_put_ours(unsigned char *buf, int stride,
                            const unsigned char *ours1, const unsigned char *ours3) {
    unsigned char *row = buf + (size_t)BOX_ANNOT_ROW * stride, a[24];
    const unsigned char *ours;
    int k, first = 0, style;
    for (k = 0; k < 24; k++)    /* memory order B, G, R, A; byte 3k is R */
        a[k] = row[(k / 3) * 4 + (2 - k % 3)];
    style = box_style_of_annotation(a);
    if (!style) return -1;
    ours = style == 3 ? ours3 : ours1;
    if (box_style_of_annotation(ours) != style) return -1;
    for (k = 5; k < BOX_ANNOT_HEAD; k++) {
        unsigned char *q = row + (k / 3) * 4 + (2 - k % 3);
        if (*q != ours[k]) {
            if (!first) first = k;
            *q = ours[k];
        }
    }
    return first;
}

int box_alpha_bounds(const unsigned char *buf, int stride, int rows,
                     const box_layout_t *l, int b[4]) {
    int x, y, top = -1, bottom = -1, left = l->frame_w, right = -1;
    int fw = l->used_w - l->frame_w;
    if (!l->opacity) return -1;     /* nothing tells the picture from the box's background */
    if (rows > BOX_ANNOT_ROW) rows = BOX_ANNOT_ROW;
    for (y = 0; y < rows; y++) {
        const unsigned char *a = buf + (size_t)y * stride + (size_t)l->frame_w * 4;
        int any = 0;
        for (x = 0; x < fw; x++)
            if (a[x * 4 + 2]) {
                any = 1;
                if (x < left) left = x;
                if (x > right) right = x;
            }
        if (any) {
            if (top < 0) top = y;
            bottom = y;
        }
    }
    if (top < 0) return -1;
    b[0] = top; b[1] = bottom; b[2] = left; b[3] = right;
    return 0;
}
