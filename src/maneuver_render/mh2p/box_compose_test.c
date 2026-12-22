/*
 * box_compose_test.c - checks of the box's picture format in both of Audi's
 * styles, on the build machine: make composetest.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "box_compose.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define STRIDE (BOX_BUF_W * 4 + 64)   /* a stride wider than the row, as a window buffer may have */

static unsigned char *px(unsigned char *buf, int x, int y) {
    return buf + (size_t)y * STRIDE + (size_t)x * 4;
}

/* a 294x265 picture, bottom-up: opaque, colour (x, y, 7), alpha 200 */
static unsigned char *picture(void) {
    unsigned char *p = malloc((size_t)BOX_PIC_W * BOX_SHOW_H * 4);
    int x, y;
    for (y = 0; y < BOX_SHOW_H; y++)
        for (x = 0; x < BOX_PIC_W; x++) {
            unsigned char *q = p + ((size_t)(BOX_SHOW_H - 1 - y) * BOX_PIC_W + x) * 4;
            q[0] = (unsigned char)x; q[1] = (unsigned char)y; q[2] = 7; q[3] = 200;
        }
    return p;
}

/* Audi's annotation rows as the box1 renderer logged them (P2873, 2026-12-07) */
static const unsigned char annot_style1[24] = {
    0x41, 0x0b, 0x08, 0xe1, 0x24, 0x26, 0x00, 0x02, 0x00, 0x17, 0x10, 0x00,
    0x02, 0x02, 0x34, 0x00, 0x01, 0x00, 0x00, 0x70, 0x00, 0x02, 0x00, 0x26 };
static const unsigned char annot_style3[24] = {
    0x41, 0x0b, 0x08, 0xde, 0x5a, 0x26, 0x00, 0x02, 0x00, 0x17, 0x10, 0x00,
    0x02, 0x02, 0x34, 0x00, 0x01, 0x00, 0x00, 0x70, 0x00, 0x02, 0x00, 0xad };

static void test_style1(void) {
    unsigned char *buf = calloc(BOX_H, STRIDE), *pic = picture(), blob[5] = { 0x41, 0x0b, 0x08, 0x01, 0x02 };
    box_layout_t l;
    box_layout_for(1, -1, &l);
    CHECK(l.style == 1 && l.used_w == 588 && l.frame_w == 294 && l.frame_h == 320);
    CHECK(l.pic_x == 0 && l.pic_y == 2);
    memset(buf, 0x55, (size_t)BOX_H * STRIDE);
    box_compose_blank(buf, STRIDE, &l);
    box_compose_picture(buf, STRIDE, &l, pic, BOX_PIC_W, BOX_SHOW_H);
    box_compose_annotation(buf, STRIDE, &l, blob, 5);
    /* picture top left at memory row 2, colour B G R A */
    CHECK(px(buf, 0, 2)[0] == 7 && px(buf, 0, 2)[1] == 0 && px(buf, 0, 2)[2] == 0 && px(buf, 0, 2)[3] == 255);
    CHECK(px(buf, 293, 266)[2] == 37 && px(buf, 293, 266)[1] == 8);   /* x 293, y 264 */
    /* opacity in red at x 294 */
    CHECK(px(buf, 294, 2)[2] == 200 && px(buf, 294, 2)[0] == 0 && px(buf, 294 + 293, 266)[2] == 200);
    /* rows 0, 1 and 267 on blank: opaque black, transparent for the cockpit */
    CHECK(px(buf, 10, 0)[3] == 255 && px(buf, 10, 0)[2] == 0 && px(buf, 300, 267)[2] == 0);
    /* from column 588 on nothing, also not the window alpha */
    CHECK(px(buf, 588, 100)[3] == 0 && px(buf, 857, 100)[3] == 0);
    CHECK(px(buf, 587, 100)[3] == 255);
    /* annotation in row 320: R G B of pixel 0, then pixel 1 with the rest */
    CHECK(px(buf, 0, 320)[2] == 0x41 && px(buf, 0, 320)[1] == 0x0b && px(buf, 0, 320)[0] == 0x08);
    CHECK(px(buf, 1, 320)[2] == 0x01 && px(buf, 1, 320)[1] == 0x02 && px(buf, 1, 320)[0] == 0);
    /* stride padding untouched */
    CHECK(buf[(size_t)5 * STRIDE + BOX_BUF_W * 4] == 0x55);
    free(buf); free(pic);
}

static void test_style3(void) {
    unsigned char *buf = calloc(BOX_H, STRIDE), *pic = picture(), blob[3] = { 0x41, 0x0b, 0x08 };
    box_layout_t l;
    int x0;
    box_layout_for(3, -1, &l);
    CHECK(l.style == 3 && l.used_w == 858 && l.frame_w == 429 && l.frame_h == 302);
    CHECK(l.pic_x == 67 && l.pic_y == 18);
    x0 = l.pic_x;
    box_compose_blank(buf, STRIDE, &l);
    box_compose_picture(buf, STRIDE, &l, pic, BOX_PIC_W, BOX_SHOW_H);
    box_compose_annotation(buf, STRIDE, &l, blob, 3);
    /* the picture in the middle of 429 columns, from row 18 */
    CHECK(px(buf, x0, 18)[3] == 255 && px(buf, x0, 18)[0] == 7 && px(buf, x0, 18)[2] == 0);
    CHECK(px(buf, x0 + 293, 18 + 264)[2] == 37 && px(buf, x0 + 293, 18 + 264)[1] == 8);
    /* opacity at x 429 + 67 */
    CHECK(px(buf, 429 + x0, 18)[2] == 200 && px(buf, 429 + x0 + 293, 18 + 264)[2] == 200);
    /* left and right of it, above and below: transparent */
    CHECK(px(buf, 429 + x0 - 1, 100)[2] == 0 && px(buf, 429 + x0 + 294, 100)[2] == 0);
    CHECK(px(buf, 429 + x0, 17)[2] == 0 && px(buf, 429 + x0, 18 + 265)[2] == 0);
    /* nothing of the picture spills into the opacity frame */
    CHECK(px(buf, 428, 100)[2] == 0 && px(buf, 360, 100)[2] == 37);
    /* all 858 columns in use */
    CHECK(px(buf, 857, 0)[3] == 255);
    CHECK(px(buf, 0, 320)[2] == 0x41);
    free(buf); free(pic);
}

static void test_layout_clip(void) {
    box_layout_t l;
    box_layout_for(3, 40, &l);
    CHECK(l.pic_y == 40);
    box_layout_for(3, 80, &l);      /* the picture must end above the annotation row */
    CHECK(l.pic_y == BOX_ANNOT_ROW - BOX_SHOW_H && l.pic_y + BOX_SHOW_H <= BOX_ANNOT_ROW);
    box_layout_for(7, -1, &l);
    CHECK(l.style == 1);
}

static void test_picture_rows_clip(void) {
    /* a picture at the lowest row ends right above the annotation */
    unsigned char *buf = calloc(BOX_H, STRIDE), *pic = picture(), blob[3] = { 0x41, 0x0b, 0x08 };
    box_layout_t l;
    box_layout_for(3, 200, &l);
    box_compose_blank(buf, STRIDE, &l);
    box_compose_annotation(buf, STRIDE, &l, blob, 3);
    box_compose_picture(buf, STRIDE, &l, pic, BOX_PIC_W, BOX_SHOW_H);
    CHECK(px(buf, 0, 320)[2] == 0x41 && px(buf, 0, 320)[1] == 0x0b);
    CHECK(px(buf, l.pic_x, 319)[3] == 255 && px(buf, 429 + l.pic_x, 319)[2] == 200);
    free(buf); free(pic);
}

static void test_style_of_annotation(void) {
    unsigned char z[24] = { 0 }, a[24];
    CHECK(box_style_of_annotation(annot_style1) == 1);
    CHECK(box_style_of_annotation(annot_style3) == 3);
    CHECK(box_style_of_annotation(z) == 0);
    memcpy(a, annot_style3, 24);
    a[23] = 0x40;
    CHECK(box_style_of_annotation(a) == 0);
    memcpy(a, annot_style1, 24);
    a[0] = 0x6b;                    /* map colours where an annotation should be */
    CHECK(box_style_of_annotation(a) == 0);
}

/* the first 60 bytes of the style-3 annotations on P2711 (FranzMaier, 2026-12-10):
 * libarcore's with frames 1/2 (ours) and Audi's with frames 15/16 */
static const unsigned char ann3_ours[60] = {
    0x41,0x0b,0x08,0x00,0x5f,0x26,0x00,0x02,0x00,0x17,0x10,0x00,0x02,0x02,0x34,0x00,0x01,0x00,0x00,0x70,
    0x00,0x02,0x00,0xad,0x2d,0x01,0x2e,0x01,0x14,0x53,0x00,0x07,0x00,0x10,0x17,0x00,0x02,0x02,0x00,0x18,
    0x02,0x00,0xad,0x01,0x0d,0x02,0x00,0xad,0x01,0x0d,0x2e,0x01,0x14,0x00,0x73,0x01,0x00,0x00,0x00,0x38 };
static const unsigned char ann3_audi15[60] = {
    0x41,0x0b,0x08,0x03,0x21,0x26,0x00,0x02,0x00,0x17,0x10,0x00,0x02,0x02,0x34,0x00,0x0f,0x00,0x00,0x00,
    0x00,0x02,0x00,0xad,0x2d,0x01,0x2e,0x01,0x14,0x53,0x00,0x07,0x00,0x10,0x17,0x00,0x02,0x02,0x00,0x18,
    0x10,0x00,0xad,0x01,0x08,0x02,0x00,0xad,0x01,0x0d,0x2e,0x01,0x14,0x00,0x73,0x01,0x00,0x00,0x00,0x38 };

/* an annotation as RGB pixels into row 320 of buf */
static void put_row(unsigned char *buf, const unsigned char *ann, int n) {
    int k;
    for (k = 0; k < n; k++) px(buf, k / 3, BOX_ANNOT_ROW)[2 - k % 3] = ann[k];
}

static unsigned char row_byte(unsigned char *buf, int k) {
    return px(buf, k / 3, BOX_ANNOT_ROW)[2 - k % 3];
}

static void test_annotation_put_ours(void) {
    unsigned char *buf = calloc((size_t)STRIDE * BOX_H, 1), ours1[60], a1[60];
    int k, same = 1;
    memcpy(ours1, ann3_ours, 60);
    ours1[23] = 0x26;   /* a style-1 annotation of ours (only the style byte matters here) */
    for (k = 0; k < 40; k++) px(buf, 20 + k, BOX_ANNOT_ROW)[0] = (unsigned char)k;   /* past byte 59 */
    /* the mirror of Audi's window on a 15/16 start, style 3: ours goes in, Audi's count stays */
    put_row(buf, ann3_audi15, 60);
    CHECK(box_annotation_put_ours(buf, STRIDE, ours1, ann3_ours) == 16);
    for (k = 5; k < 60; k++) if (row_byte(buf, k) != ann3_ours[k]) same = 0;
    CHECK(same);
    CHECK(row_byte(buf, 3) == 0x03 && row_byte(buf, 4) == 0x21);
    CHECK(px(buf, 25, BOX_ANNOT_ROW)[0] == 5);        /* nothing past byte 59 */
    CHECK(box_annotation_put_ours(buf, STRIDE, ours1, ann3_ours) == 0);
    /* style 1 takes ours1 */
    memcpy(a1, ann3_audi15, 60);
    a1[23] = 0x26;
    put_row(buf, a1, 60);
    CHECK(box_annotation_put_ours(buf, STRIDE, ours1, ann3_ours) == 16);
    CHECK(row_byte(buf, 16) == 0x01 && row_byte(buf, 23) == 0x26);
    /* no annotation (map colours, zeros): nothing changes */
    memset(a1, 0, sizeof(a1));
    put_row(buf, a1, 60);
    CHECK(box_annotation_put_ours(buf, STRIDE, ours1, ann3_ours) == -1);
    CHECK(row_byte(buf, 16) == 0);
    free(buf);
}

static void test_alpha_bounds(void) {
    unsigned char *buf = calloc(BOX_H, STRIDE);
    box_layout_t l1, l3;
    int b[4] = { -9, -9, -9, -9 };
    box_layout_for(1, -1, &l1);
    box_layout_for(3, -1, &l3);
    CHECK(box_alpha_bounds(buf, STRIDE, BOX_H, &l3, b) == -1 && b[0] == -9);
    px(buf, 429 + 10, 5)[2] = 1;
    px(buf, 429 + 400, 250)[2] = 90;
    px(buf, 10, 300)[2] = 255;              /* colour frame: no opacity */
    px(buf, 429 + 20, 320)[2] = 255;        /* annotation row: not counted */
    CHECK(box_alpha_bounds(buf, STRIDE, BOX_H, &l3, b) == 0);
    CHECK(b[0] == 5 && b[1] == 250 && b[2] == 10 && b[3] == 400);
    /* the same buffer read as style 1: opacity frame from x 294 to 587 */
    CHECK(box_alpha_bounds(buf, STRIDE, BOX_H, &l1, b) == 0);
    CHECK(b[0] == 5 && b[1] == 5 && b[2] == 429 + 10 - 294 && b[3] == 429 + 10 - 294);
    free(buf);
}

/* The Asian firmware's box (BoxAsTest, 2026-12-15): window 429 wide, one colour frame, no opacity frame;
 * premultiplied colour, transparent is black. The stride here is that of the 858 test buffer: nothing may be
 * written from column 429 on. */
static void test_as(void) {
    unsigned char *buf = calloc(BOX_H, STRIDE), *pic = picture(), a[BOX_AS_ANNOT_N];
    box_layout_t l;
    int k;
    box_layout_as(&l);
    CHECK(l.style == 1 && l.buf_w == 429 && l.used_w == 294 && l.frame_w == 294 && l.frame_h == 320 && !l.opacity);
    CHECK(l.pic_x == 0 && l.pic_y == 2);
    memset(buf, 0x55, (size_t)BOX_H * STRIDE);
    box_compose_blank(buf, STRIDE, &l);
    box_compose_picture(buf, STRIDE, &l, pic, BOX_PIC_W, BOX_SHOW_H);
    box_compose_annotation(buf, STRIDE, &l, box_as_annotation, BOX_AS_ANNOT_N);
    CHECK(px(buf, 0, 2)[0] == 7 && px(buf, 0, 2)[1] == 0 && px(buf, 0, 2)[2] == 0 && px(buf, 0, 2)[3] == 255);
    CHECK(px(buf, 293, 266)[2] == 37 && px(buf, 293, 266)[1] == 8);
    /* no opacity frame: column 294 on is blank (black, window alpha 0), the window ends at 429 */
    CHECK(px(buf, 294, 2)[2] == 0 && px(buf, 294, 2)[3] == 0 && px(buf, 428, 100)[3] == 0);
    CHECK(px(buf, 293, 100)[3] == 255 && px(buf, 10, 0)[3] == 255 && px(buf, 10, 0)[2] == 0);
    /* past the window's 429 columns nothing written */
    CHECK(px(buf, 429, 2)[0] == 0x55 && px(buf, 600, 100)[2] == 0x55 && px(buf, 429, 320)[1] == 0x55);
    /* the annotation: 11 pixels, R G B, and blank after it */
    for (k = 0; k < BOX_AS_ANNOT_N; k++) a[k] = px(buf, k / 3, 320)[2 - k % 3];
    CHECK(memcmp(a, box_as_annotation, BOX_AS_ANNOT_N) == 0);
    CHECK(px(buf, 11, 320)[2] == 0 && px(buf, 11, 320)[1] == 0 && px(buf, 11, 320)[0] == 0);
    CHECK(box_style_of_annotation(box_as_annotation) == 1);
    /* nothing to find a picture by without an opacity frame */
    {
        int b[4] = { -5, -5, -5, -5 };
        CHECK(box_alpha_bounds(buf, STRIDE, BOX_H, &l, b) == -1 && b[0] == -5);
    }
    /* style 3 (the Performance layout's small view): one colour frame over all 429 columns, our picture in the
     * middle from row 18, ALPINE's style 3 annotation */
    box_layout_as_style(3, &l);
    CHECK(l.style == 3 && l.buf_w == 429 && l.used_w == 429 && l.frame_w == 429 && l.frame_h == 304 && !l.opacity);
    CHECK(l.pic_x == 67 && l.pic_y == 18);
    memset(buf, 0x55, (size_t)BOX_H * STRIDE);
    box_compose_blank(buf, STRIDE, &l);
    box_compose_picture(buf, STRIDE, &l, pic, BOX_PIC_W, BOX_SHOW_H);
    box_compose_annotation(buf, STRIDE, &l, box_as_annotation3, BOX_AS_ANNOT_N);
    CHECK(px(buf, 67, 18)[0] == 7 && px(buf, 67, 18)[2] == 0 && px(buf, 67, 18)[3] == 255);
    CHECK(px(buf, 67 + 293, 18 + 264)[2] == 37 && px(buf, 67 + 293, 18 + 264)[1] == 8);
    CHECK(px(buf, 66, 100)[2] == 0 && px(buf, 66, 100)[3] == 255 && px(buf, 428, 100)[3] == 255);
    CHECK(px(buf, 10, 17)[3] == 255 && px(buf, 100, 17)[2] == 0);
    CHECK(px(buf, 429, 2)[0] == 0x55 && px(buf, 429, 320)[1] == 0x55);
    for (k = 0; k < BOX_AS_ANNOT_N; k++) a[k] = px(buf, k / 3, 320)[2 - k % 3];
    CHECK(memcmp(a, box_as_annotation3, BOX_AS_ANNOT_N) == 0);
    CHECK(box_style_of_annotation(box_as_annotation3) == 3);
    box_layout_as_style(1, &l);
    CHECK(l.style == 1 && l.used_w == 294 && l.frame_w == 294 && l.pic_x == 0 && l.pic_y == 2);
    /* the ER layouts keep their width and opacity frame */
    box_layout_for(1, -1, &l);
    CHECK(l.buf_w == 858 && l.opacity == 1);
    box_layout_for(3, -1, &l);
    CHECK(l.buf_w == 858 && l.opacity == 1);
    free(buf); free(pic);
}

int main(void) {
    test_as();
    test_style1();
    test_style3();
    test_layout_clip();
    test_picture_rows_clip();
    test_style_of_annotation();
    test_alpha_bounds();
    test_annotation_put_ours();
    if (failures) {
        fprintf(stderr, "box_compose_test: %d failed\n", failures);
        return 1;
    }
    printf("box_compose_test: all passed\n");
    return 0;
}
