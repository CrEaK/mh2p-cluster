/*
 * box_output_as_test.c - box_output.c in the Asian firmware's mode (CR_BOX_AS=1)
 * against box_as_fake.c, on the build machine: make boxastest. Checks what the
 * fake display manager would send to the cockpit: the navigation's box while
 * mirrored, our picture with the navigation's annotation while a turn is up,
 * our picture in style 3 while the cockpit's small view (Performance layout) is on,
 * following the view as told (CMD_BOX_VIEW) before ALPINE's annotation.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "screen_min.h"
#include "box_compose.h"
#include "box_output.h"

int box_as_fake_ours_size(int *w, int *h);
void box_as_fake_nav_style(int style);

/* what box_output.c needs from the rest of the renderer */
int hud_output_searching(void) { return 0; }
void hud_output_event(screen_context_t wm, int type, screen_window_t w) { (void)wm; (void)type; (void)w; }
void cr_watchdog_alive(void) { }

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static screen_context_t g_dm;
static screen_display_t g_d2;
static screen_buffer_t g_db;
static unsigned char *g_dp;
static int g_ds;

static void open_d2(void) {
    screen_display_t d[1];
    screen_pixmap_t pix;
    int size[2] = { 1920, 722 };
    screen_create_context(&g_dm, SCREEN_DISPLAY_MANAGER_CONTEXT);
    screen_get_context_property_pv(g_dm, SCREEN_PROPERTY_DISPLAYS, (void **)d);
    g_d2 = d[0];
    screen_create_pixmap(&pix, g_dm);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, size);
    screen_create_pixmap_buffer(pix);
    screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&g_db);
    screen_get_buffer_property_pv(g_db, SCREEN_PROPERTY_POINTER, (void **)&g_dp);
    screen_get_buffer_property_iv(g_db, SCREEN_PROPERTY_STRIDE, &g_ds);
}

static const unsigned char *d2(int x, int y) {
    return g_dp + (size_t)y * g_ds + (size_t)x * 4;
}

static void read_d2(void) {
    screen_read_display(g_d2, g_db, 0, NULL, 0);
}

static void pause_ms(int ms) {
    struct timespec ts = { 0, (long)ms * 1000000L };
    nanosleep(&ts, NULL);
}

/* the annotation on display 2 at x 1000, row 720 as R G B bytes */
static void annot_at_d2(unsigned char *a, int n) {
    int k;
    for (k = 0; k < n; k++) a[k] = d2(1000 + k / 3, 720)[2 - k % 3];
}

int main(void) {
    const char *mode = getenv("BOX_AS_FAKE");
    int renamed = mode && !strcmp(mode, "renamed"), changed = mode && !strcmp(mode, "annot");
    screen_context_t ctx;
    unsigned char *pic, a[BOX_AS_ANNOT_N];
    int w = 0, h = 0, x, y, i;

    setenv("CR_BOX_AS", "1", 1);
    if (!getenv("CR_BOX_DUMP_DIR")) setenv("CR_BOX_DUMP_DIR", "/nonexistent", 1);
    screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT);
    open_d2();
    CHECK(box_output_init(ctx, "20", "/nonexistent/libarcore.so", 2) == 0);
    CHECK(box_as_fake_ours_size(&w, &h) == 0 && w == 429 && h == 322);

    /* mirrored: the navigation's box, its white block at 44..203 x 66..225, and its annotation */
    for (i = 0; i < 6; i++) { box_output_mirror(); pause_ms(60); }
    CHECK(box_output_audi_pid() == 4242);
    read_d2();
    CHECK(d2(100, 100)[0] == 230 && d2(100, 100)[2] == 230 && d2(10, 10)[0] == 0 && d2(300, 100)[0] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    if (changed) CHECK(a[19] == 0x71); else CHECK(memcmp(a, box_as_annotation, BOX_AS_ANNOT_N) == 0);

    /* a turn: a red square 20..59 x 30..69 of the picture, transparent around it */
    pic = calloc((size_t)BOX_PIC_W * BOX_SHOW_H, 4);
    for (y = 30; y < 70; y++)
        for (x = 20; x < 60; x++) {
            unsigned char *q = pic + ((size_t)(BOX_SHOW_H - 1 - y) * BOX_PIC_W + x) * 4;   /* bottom-up */
            q[0] = 255; q[3] = 255;
        }
    for (i = 0; i < 3; i++) { box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H); pause_ms(300); }
    read_d2();
    /* picture rows start at memory row 2: picture row 30 is row 32; colour premultiplied, B G R A */
    CHECK(d2(30, 40)[2] == 255 && d2(30, 40)[0] == 0 && d2(30, 40)[3] == 255);
    CHECK(d2(100, 100)[0] == 0 && d2(100, 100)[2] == 0);    /* the navigation's block is gone */
    CHECK(d2(10, 10)[2] == 0 && d2(300, 40)[2] == 0 && d2(428, 40)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    /* ours is the navigation's annotation: built in, or the changed one once read (twice a second) */
    if (changed) CHECK(a[19] == 0x71); else CHECK(memcmp(a, box_as_annotation, BOX_AS_ANNOT_N) == 0);
    CHECK(a[23] == 0x26 && a[0] == 0x41);

    /* ALPINE in style 3 (the Performance layout's small view), no view told: ours in style 3 once ALPINE's
     * annotation is read (twice a second): the red square in the middle of the 429 columns from row 18, with
     * ALPINE's style 3 annotation */
    box_as_fake_nav_style(3);
    for (i = 0; i < 8; i++) { box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H); pause_ms(80); }
    read_d2();
    CHECK(d2(67 + 30, 18 + 30)[2] == 255 && d2(67 + 30, 18 + 30)[0] == 0);     /* our red square, moved */
    CHECK(d2(30, 40)[2] == 0);                                                  /* not at style 1's place */
    CHECK(d2(100, 100)[0] == 0 && d2(100, 100)[2] == 0);                        /* not ALPINE's block */
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[0] == 0x41 && a[23] == 0xad);
    /* the large view again (ALPINE's annotation): our picture in style 1 */
    box_as_fake_nav_style(1);
    for (i = 0; i < 4; i++) { box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H); pause_ms(300); }
    read_d2();
    CHECK(d2(30, 40)[2] == 255 && d2(30, 40)[0] == 0);
    CHECK(d2(100, 100)[0] == 0 && d2(67 + 30, 18 + 30)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[23] == 0x26);

    /* the cockpit's view told (CMD_BOX_VIEW): our style follows at the next picture, before ALPINE's */
    box_output_set_view(4);
    box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H);
    read_d2();
    CHECK(d2(67 + 30, 18 + 30)[2] == 255 && d2(30, 40)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[0] == 0x41 && a[23] == 0xad);
    for (i = 0; i < 4; i++) { box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H); pause_ms(300); }
    read_d2();
    CHECK(d2(67 + 30, 18 + 30)[2] == 255);      /* ALPINE still in style 1: the view wins */
    box_as_fake_nav_style(3);
    box_output_set_view(2);
    box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H);
    read_d2();
    CHECK(d2(30, 40)[2] == 255 && d2(67 + 30, 18 + 30)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[23] == 0x26);
    for (i = 0; i < 4; i++) { box_output_post_picture(pic, BOX_PIC_W, BOX_SHOW_H); pause_ms(300); }
    read_d2();
    CHECK(d2(30, 40)[2] == 255);                /* ALPINE still in style 3: the view wins */
    box_as_fake_nav_style(1);

    /* no new picture from the renderer (a standing car, issue23-7): the view alone moves ours, at once */
    box_output_set_view(4);
    read_d2();
    CHECK(d2(67 + 30, 18 + 30)[2] == 255 && d2(30, 40)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[0] == 0x41 && a[23] == 0xad);
    box_output_set_view(2);
    read_d2();
    CHECK(d2(30, 40)[2] == 255 && d2(67 + 30, 18 + 30)[2] == 0);
    annot_at_d2(a, BOX_AS_ANNOT_N);
    CHECK(a[23] == 0x26);

    /* back to the mirror */
    for (i = 0; i < 6; i++) { box_output_mirror(); pause_ms(60); }
    read_d2();
    CHECK(d2(100, 100)[0] == 230 && d2(30, 40)[2] == 0);
    /* a view while Audi's box is mirrored: our last picture stays away */
    box_output_set_view(4);
    read_d2();
    CHECK(d2(100, 100)[0] == 230 && d2(30, 40)[2] == 0 && d2(67 + 30, 18 + 30)[2] == 0);

    box_output_shutdown();
    if (failures) {
        fprintf(stderr, "box_output_as_test%s%s: %d failed\n", mode ? " " : "", mode ? mode : "", failures);
        return 1;
    }
    printf("box_output_as_test%s%s: all passed%s\n", mode ? " " : "", mode ? mode : "",
           renamed ? " (the navigation's window named A20)" : "");
    return 0;
}
