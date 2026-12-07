/*
 * hud_compose.c - see hud_compose.h.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <string.h>

#include "hud_compose.h"

void hud_compose_blank(unsigned char *dst, int stride) {
    int x, y;
    for (y = 0; y < HUD_H; y++) {
        unsigned char *row = dst + (size_t)y * stride;
        memset(row, 0, (size_t)HUD_W * 4);
        for (x = 0; x < HUD_W; x++) row[x * 4 + 3] = 255;
    }
}

void hud_compose_picture(unsigned char *dst, int stride,
                         const unsigned char *rgba, int w, int h) {
    int sh = h - HUD_SRC_TOP, dw, dh, x0, y0, dx, dy;
    float s, sx, sy;
    if (!rgba || w <= 0 || sh <= 0) return;
    sx = (float)HUD_PIC_W / (float)w;
    sy = (float)HUD_PIC_H / (float)sh;
    s = sx < sy ? sx : sy;
    if (s > 1.0f) s = 1.0f;
    dw = (int)(w * s + 0.5f);
    dh = (int)(sh * s + 0.5f);
    if (dw < 1 || dh < 1) return;
    if (dw > HUD_PIC_W) dw = HUD_PIC_W;
    if (dh > HUD_PIC_H) dh = HUD_PIC_H;
    x0 = HUD_PIC_X + (HUD_PIC_W - dw) / 2;
    y0 = HUD_PIC_Y + (HUD_PIC_H - dh) / 2;
    for (dy = 0; dy < dh; dy++) {
        /* the source rows this row covers, counted from the picture's top */
        float fy0 = HUD_SRC_TOP + dy / s, fy1 = HUD_SRC_TOP + (dy + 1) / s;
        int iy0 = (int)fy0, iy1 = (int)fy1;
        unsigned char *q = dst + (size_t)(y0 + dy) * stride + (size_t)x0 * 4;
        if (iy1 >= h) iy1 = h - 1;
        for (dx = 0; dx < dw; dx++, q += 4) {
            float fx0 = dx / s, fx1 = (dx + 1) / s, r = 0.0f, g = 0.0f, b = 0.0f, wsum = 0.0f;
            int ix0 = (int)fx0, ix1 = (int)fx1, ix, iy;
            if (ix1 >= w) ix1 = w - 1;
            for (iy = iy0; iy <= iy1; iy++) {
                /* how much of source row iy lies inside [fy0, fy1) */
                float wy = (iy + 1 < fy1 ? iy + 1 : fy1) - (iy > fy0 ? iy : fy0);
                const unsigned char *srow = rgba + (size_t)(h - 1 - iy) * w * 4;
                if (wy <= 0.0f) continue;
                for (ix = ix0; ix <= ix1; ix++) {
                    float wx = (ix + 1 < fx1 ? ix + 1 : fx1) - (ix > fx0 ? ix : fx0), wt;
                    const unsigned char *p = srow + (size_t)ix * 4;
                    if (wx <= 0.0f) continue;
                    wt = wx * wy;
                    r += p[0] * wt; g += p[1] * wt; b += p[2] * wt;
                    wsum += wt;
                }
            }
            if (wsum > 0.0f) {
                /* premultiplied colour over black; memory order B, G, R, A */
                q[0] = (unsigned char)(b / wsum + 0.5f);
                q[1] = (unsigned char)(g / wsum + 0.5f);
                q[2] = (unsigned char)(r / wsum + 0.5f);
                q[3] = 255;
            }
        }
    }
}
