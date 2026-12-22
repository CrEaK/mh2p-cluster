/*
 * box_compose.h - the picture format of Audi's cockpit turn box (Screen window
 * "20" on the MH2p), filled by the CPU. No Screen or GL calls, so it can be
 * tested on a Mac (box_compose_test.c).
 *
 * Window memory is top-down, 4 bytes per pixel in the order B, G, R, A. The
 * buffer is 858x322 in both of Audi's box styles; what the cockpit reads from
 * it depends on the style (navigation/config/application_configuration.json,
 * the same on P2711 and P2873):
 *
 *   style 1, the full view (findings of stage 2 of the turn animation,
 *   BEFUND-2b/2c/2f): colour frame 294x320 at x 0, its opacity as the red
 *   channel of a second frame at x 294, 588 columns in use; frame row y sits
 *   in memory row BOX_FRAME_Y + y; the cockpit shows frame rows 70 to 264 over
 *   the full width and above that the middle, its top corners cut (Audi draws
 *   its distance header in rows 0 to 45 there); our picture covers rows 0 to
 *   264, as Audi's;
 *
 *   style 3, the "Performance" layout of S and RS models (the box in the right
 *   field, where the tyre pressure is otherwise): colour frame 429x302, its
 *   opacity at x 429, all 858 columns in use. Our 294x265 picture goes in the
 *   middle of the 429 columns; its top row follows Audi's picture (see
 *   box_alpha_bounds), as long as that was not seen BOX3_PIC_Y.
 *
 * The Asian firmware's navigation (ALPINE, MH2p_AS_*; BoxAsTest on brian06100227's
 * A6, 2026-12-15) has one box: window "20" 429x322, one colour frame 294x320 at
 * x 0 and no opacity frame. Black is the box's own see-through background in
 * the cockpit. Its annotation names one sub-frame and the same width byte as
 * style 1 (0x26); ours is a copy of it (box_layout_as). In the small view of the
 * Performance layout (setKomoViewStyle(3|4)) ALPINE switches to a second style:
 * one colour frame 429 wide and 304 high from the bottom (memory rows 18 to
 * 321), width byte 0xad, style 3 here (fantao888's A6, issue23-6, 2026-12-16);
 * our picture then goes to the middle of the 429 columns from row 18, as in
 * Audi's style 3 (box_layout_as_style), with ALPINE's style 3 annotation.
 *
 * In both styles the LVDS annotation (built by Audi's libarcore) is one RGB
 * pixel row in memory row 320 (OpenGL row 1), from x 0; it names the frames
 * (arcAddSubFrame) and so tells the display manager the style.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_BOX_COMPOSE_H
#define MH2P_BOX_COMPOSE_H

#define BOX_BUF_W     858   /* as Audi's window */
#define BOX_H         322
#define BOX_FRAME_Y   2     /* y of both frames in the annotation */
#define BOX_SHOW_H    265   /* rows of our picture; the cockpit cuts the top corners */
#define BOX_ANNOT_ROW 320
#define BOX_ANNOT_HEAD 60   /* bytes of an annotation that carry data; libarcore leaves junk after them */

/* style 1, the full view */
#define BOX_USED_W    588
#define BOX_FRAME_W   294
#define BOX_FRAME_H   320
#define BOX_PIC_W     294   /* our picture's width (the renderer's --size) */

/* style 3, the Performance layout */
#define BOX3_USED_W   858
#define BOX3_FRAME_W  429
#define BOX3_FRAME_H  302
#define BOX3_PIC_Y    18    /* first memory row of our picture while Audi's was not seen:
                             * frame rows 2..303 counted from the bottom, as the
                             * annotation row 1 is (memory rows 18..319) */

/* the Asian firmware's box (ALPINE) */
#define BOX_AS_BUF_W  429
#define BOX_AS_ANNOT_N 33   /* its annotation: 11 pixels, the same on two cars and in every picture */
#define BOX_AS3_FRAME_H 304 /* style 3: the colour frame's height in ALPINE's annotation */
extern const unsigned char box_as_annotation[BOX_AS_ANNOT_N];
extern const unsigned char box_as_annotation3[BOX_AS_ANNOT_N];   /* style 3 (the Performance layout's small view) */

typedef struct {
    int style;          /* 1 or 3 */
    int buf_w;          /* the window's width: 858, 429 on the Asian firmware */
    int opacity;        /* 1: an opacity frame follows the colour frame; 0: none (Asian firmware) */
    int used_w;         /* columns in use: colour frame and opacity frame */
    int frame_w;        /* colour frame width; the opacity frame starts there */
    int frame_h;        /* frame height named in the annotation */
    int pic_x, pic_y;   /* memory column and row of our picture's top left */
} box_layout_t;

/* The layout of a style (anything but 3 is style 1). pic_y < 0: the default
 * row; otherwise clipped so that the picture ends above the annotation row. */
void box_layout_for(int style, int pic_y, box_layout_t *l);

/* The layout of the Asian firmware's box: style 1's colour frame and picture place, window 429 wide, no
 * opacity frame. */
void box_layout_as(box_layout_t *l);

/* The Asian firmware's box in a style: 1 as box_layout_as; 3 one colour frame 429 wide (the whole window), our
 * picture in the middle of it from BOX3_PIC_Y, no opacity frame. */
void box_layout_as_style(int style, box_layout_t *l);

/* The whole used area opaque black (window alpha 255) and fully transparent
 * for the cockpit (opacity frame 0); the columns after it zero. */
void box_compose_blank(unsigned char *dst, int stride, const box_layout_t *l);

/* Our picture at (pic_x, pic_y): rgba is w x h, bottom-up as glReadPixels
 * returns it, colour premultiplied (as the renderer blends onto a transparent
 * black clear). Clipped to BOX_PIC_W x BOX_SHOW_H and to the colour frame.
 * Everything else stays as it is (blank). Without an opacity frame the colour
 * alone goes in: premultiplied, transparent is black, the box's background. */
void box_compose_picture(unsigned char *dst, int stride, const box_layout_t *l,
                         const unsigned char *rgba, int w, int h);

/* The annotation blob as RGB pixels in row 320 from x 0. */
void box_compose_annotation(unsigned char *dst, int stride, const box_layout_t *l,
                            const unsigned char *blob, int n);

/* The style an annotation (its first 24 bytes, R G B of pixel 0, 1, ...) names:
 * byte 23 is the low byte of the colour frame width, 0x26 for 294 and 0xad for
 * 429 (Audi's window on P2873 and P2711, 2026-12-07/08, every switch matching
 * setKomoViewStyle(1|3) in hud-feed.log). 0: neither, or no annotation. */
int box_style_of_annotation(const unsigned char *a24);

/* Our frame numbers into the annotation row of buf (a copy of Audi's window):
 * when the row names style 1 or 3, its bytes 5 to BOX_ANNOT_HEAD-1 become
 * those of ours1 or ours3 (our libarcore annotations, at least BOX_ANNOT_HEAD
 * bytes); Audi's frame count (bytes 3 and 4) stays. Audi numbers its two
 * frames 1/2 on some starts and 15/16 on others, and the cockpit shows our
 * window "20" only with 1/2 (P2711, FranzMaier, 2026-12-10/11: with Audi's
 * 15/16 copied in, the box stayed empty). Returns the first byte changed (5 or
 * more), 0 when the row already had ours, -1 when the row names no style. */
int box_annotation_put_ours(unsigned char *buf, int stride,
                            const unsigned char *ours1, const unsigned char *ours3);

/* Where the picture in buf is not transparent: the rows and columns of the
 * colour frame whose opacity (red channel of the opacity frame) is not 0,
 * memory rows 0..BOX_ANNOT_ROW-1 only. b = top row, bottom row, left column,
 * right column (columns counted from the frame's left). Returns 0, or -1 when
 * nothing is opaque (b untouched). */
int box_alpha_bounds(const unsigned char *buf, int stride, int rows,
                     const box_layout_t *l, int b[4]);

#endif
