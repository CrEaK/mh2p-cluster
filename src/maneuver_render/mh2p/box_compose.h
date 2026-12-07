/*
 * box_compose.h - the picture format of Audi's cockpit turn box (Screen window
 * "20" on the MH2p), filled by the CPU. No Screen or GL calls, so it can be
 * tested on a Mac.
 *
 * Window memory is top-down, 4 bytes per pixel in the order B, G, R, A. Of the
 * 858x322 buffer the cockpit uses 588x322 (findings of stage 2 of the turn
 * animation, BEFUND-2b/2c/2f):
 *   - colour frame 294x320 at x 0, its opacity as the red channel of a second
 *     frame at x 294;
 *   - frame row y sits in memory row BOX_FRAME_Y + y; the cockpit shows frame
 *     rows 70 to 264 over the full width in both cockpit views, and above
 *     that the middle, its top corners cut (Audi draws its distance header in
 *     rows 0 to 45 there); our picture covers rows 0 to 264, as Audi's;
 *   - the LVDS annotation (built by Audi's libarcore) is one RGB pixel row in
 *     memory row 320 (OpenGL row 1), from x 0.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_BOX_COMPOSE_H
#define MH2P_BOX_COMPOSE_H

#define BOX_BUF_W     858   /* as Audi's window */
#define BOX_USED_W    588
#define BOX_H         322
#define BOX_FRAME_W   294
#define BOX_FRAME_H   320
#define BOX_FRAME_Y   2
#define BOX_SHOW_Y    0     /* first frame row of our picture (as Audi's) */
#define BOX_SHOW_H    265   /* rows 0..264; the cockpit cuts the top corners */
#define BOX_ANNOT_ROW 320

/* The whole used area opaque black (window alpha 255) and fully transparent
 * for the cockpit (opacity frame 0); columns from 588 on zero. */
void box_compose_blank(unsigned char *dst, int stride);

/* Our picture into the shown part of the frame: rgba is w x h, bottom-up as
 * glReadPixels returns it, colour premultiplied (as the renderer blends onto a
 * transparent black clear). w and h are clipped to 294 x 265. Rows of the frame
 * outside the shown part stay as they are (blank). */
void box_compose_picture(unsigned char *dst, int stride,
                         const unsigned char *rgba, int w, int h);

/* The annotation blob as RGB pixels in row 320 from x 0. */
void box_compose_annotation(unsigned char *dst, int stride,
                            const unsigned char *blob, int n);

#endif
