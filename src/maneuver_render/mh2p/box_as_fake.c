/*
 * box_as_fake.c - a stand-in for the unit's Screen on the Asian firmware, to
 * run box_output.c on the build machine (make boxastest, box_output_as_test.c;
 * written for BoxAsTest, 2026-12-14; not for the car).
 * It plays the navigation's window "20" (429x322, a white block on black and
 * the annotation row HudProbe read on fantao888's A6, 2026-12-14) and display 2,
 * on which, like the display manager, the window "20" that was set up last is
 * shown at 0,0 and its annotation row is copied to x 1000, row 720. A removed
 * window leaves the box empty (as seen on the European firmware, stage 2d).
 * BOX_AS_FAKE=nonav runs without the navigation's window, =size with one of
 * another size, =renamed with the navigation's window named "A20" (blog.so's
 * rename: the display manager takes no such window), =annot with one byte of
 * its annotation changed.
 * box_as_fake_ours_size() returns the size of our window (for the test),
 * box_as_fake_nav_style() switches the navigation's box between the cockpit's
 * large and small view.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "screen_min.h"

struct _screen_context { int type; int events_sent; };
struct _screen_buffer { unsigned char *p; int stride, w, h; };
struct _screen_window {
    int ours, pid, alive, sz[2];
    char id[16];
    struct _screen_buffer buf[2];
    int posted;   /* a picture was posted */
};
struct _screen_pixmap { int sz[2]; struct _screen_buffer buf; };
struct _screen_display { int id, sz[2]; };
struct _screen_event { int type; screen_window_t win; };

static struct _screen_window g_nav, g_ours;
int box_as_fake_ours_size(int *w, int *h);
static struct _screen_display g_disp2 = { 2, { 1920, 722 } };
static screen_window_t g_shown = NULL;   /* the window "20" the display manager shows */
static int g_nav_reads = 0;

/* fantao888's annotation row (memory order B G R A), first twelve pixels */
static const unsigned char g_as_annot[48] = {
    0x08, 0x0b, 0x41, 0xff, 0x13, 0x5f, 0x00, 0xff, 0x00, 0x01, 0x00, 0xff, 0x00, 0x10, 0x55, 0xff,
    0x34, 0x02, 0x02, 0xff, 0x00, 0x01, 0x00, 0xff, 0x00, 0x70, 0x00, 0xff, 0x26, 0x00, 0x00, 0xff,
    0x42, 0x01, 0x26, 0xff, 0x11, 0x14, 0x01, 0xff, 0x00, 0x07, 0x00, 0xff, 0x00, 0x00, 0x00, 0xff };

static void alloc_buf(struct _screen_buffer *b, int w, int h) {
    b->w = w; b->h = h; b->stride = w * 4 + 64;
    b->p = (unsigned char *)calloc((size_t)b->stride * (size_t)h, 1);
}

static void nav_setup(void) {
    const char *mode = getenv("BOX_AS_FAKE");
    int x, y;
    if (g_nav.sz[0]) return;
    g_nav.pid = 4242; g_nav.alive = !(mode && !strcmp(mode, "nonav"));
    strcpy(g_nav.id, (mode && !strcmp(mode, "renamed")) ? "A20" : "20");
    g_nav.sz[0] = (mode && !strcmp(mode, "size")) ? 858 : 429; g_nav.sz[1] = 322;
    alloc_buf(&g_nav.buf[0], g_nav.sz[0], g_nav.sz[1]);
    for (y = 0; y < 322; y++)
        for (x = 0; x < g_nav.sz[0]; x++) {
            unsigned char *q = g_nav.buf[0].p + (size_t)y * g_nav.buf[0].stride + (size_t)x * 4;
            int lit = (y >= 66 && y < 226 && x >= 44 && x < 204);
            q[0] = q[1] = q[2] = lit ? 230 : 0; q[3] = 255;
        }
    memcpy(g_nav.buf[0].p + (size_t)320 * g_nav.buf[0].stride, g_as_annot, sizeof(g_as_annot));
    if (mode && !strcmp(mode, "annot")) g_nav.buf[0].p[(size_t)320 * g_nav.buf[0].stride + 6 * 4 + 1] = 0x71;
    g_nav.posted = 1;
    if (g_nav.alive && !strcmp(g_nav.id, "20")) g_shown = &g_nav;
}

int screen_create_context(screen_context_t *p, int f) {
    nav_setup();
    *p = (screen_context_t)calloc(1, sizeof(struct _screen_context));
    (*p)->type = f;
    return 0;
}
int screen_destroy_context(screen_context_t c) { free(c); return 0; }
int screen_flush_context(screen_context_t c, int f) { (void)c; (void)f; return 0; }
int screen_create_window(screen_window_t *p, screen_context_t c) {
    (void)c;
    memset(&g_ours, 0, sizeof(g_ours));
    g_ours.ours = 1; g_ours.pid = (int)getpid(); g_ours.alive = 1;
    *p = &g_ours;
    return 0;
}
int screen_create_window_buffers(screen_window_t w, int n) {
    int i;
    for (i = 0; i < n && i < 2; i++) alloc_buf(&w->buf[i], w->sz[0], w->sz[1]);
    if (!strcmp(w->id, "20")) g_shown = w;   /* the display manager takes the newest "20" */
    return 0;
}
int screen_destroy_window(screen_window_t w) {
    w->alive = 0;
    if (g_shown == w) g_shown = NULL;     /* the box stays empty */
    return 0;
}
int screen_get_window_property_iv(screen_window_t w, int p, int *v) {
    if (p == SCREEN_PROPERTY_OWNER_PID) { *v = w->pid; return 0; }
    if (p == SCREEN_PROPERTY_BUFFER_SIZE || p == SCREEN_PROPERTY_SIZE) { v[0] = w->sz[0]; v[1] = w->sz[1]; return 0; }
    return -1;
}
int screen_set_window_property_cv(screen_window_t w, int p, int l, const char *v) {
    if (p == SCREEN_PROPERTY_ID_STRING && l < (int)sizeof(w->id)) { memcpy(w->id, v, (size_t)l); w->id[l] = 0; }
    return 0;
}
int screen_set_window_property_iv(screen_window_t w, int p, const int *v) {
    if (p == SCREEN_PROPERTY_SIZE || p == SCREEN_PROPERTY_BUFFER_SIZE) { w->sz[0] = v[0]; w->sz[1] = v[1]; }
    return 0;
}
int screen_get_window_property_cv(screen_window_t w, int p, int l, char *v) {
    if (p != SCREEN_PROPERTY_ID_STRING) return -1;
    strncpy(v, w->id, (size_t)l);
    return 0;
}
int screen_get_window_property_pv(screen_window_t w, int p, void **v) {
    if (p != SCREEN_PROPERTY_RENDER_BUFFERS) return -1;
    v[0] = &w->buf[0]; v[1] = &w->buf[1];
    return 0;
}
int screen_get_context_property_iv(screen_context_t c, int p, int *v) {
    (void)c;
    if (p == SCREEN_PROPERTY_DISPLAY_COUNT) { *v = 1; return 0; }
    return -1;
}
int screen_get_context_property_pv(screen_context_t c, int p, void **v) {
    (void)c;
    if (p == SCREEN_PROPERTY_DISPLAYS) { v[0] = &g_disp2; return 0; }
    return -1;
}
int screen_get_display_property_iv(screen_display_t d, int p, int *v) {
    if (p == SCREEN_PROPERTY_ID) { *v = d->id; return 0; }
    if (p == SCREEN_PROPERTY_SIZE) { v[0] = d->sz[0]; v[1] = d->sz[1]; return 0; }
    return -1;
}
int screen_create_pixmap(screen_pixmap_t *p, screen_context_t c) {
    (void)c;
    *p = (screen_pixmap_t)calloc(1, sizeof(struct _screen_pixmap));
    return 0;
}
int screen_create_pixmap_buffer(screen_pixmap_t p) { alloc_buf(&p->buf, p->sz[0], p->sz[1]); return 0; }
int screen_destroy_pixmap(screen_pixmap_t p) { free(p->buf.p); free(p); return 0; }
int screen_set_pixmap_property_iv(screen_pixmap_t p, int n, const int *v) {
    if (n == SCREEN_PROPERTY_BUFFER_SIZE) { p->sz[0] = v[0]; p->sz[1] = v[1]; }
    return 0;
}
int screen_get_pixmap_property_pv(screen_pixmap_t p, int n, void **v) {
    if (n != SCREEN_PROPERTY_RENDER_BUFFERS) return -1;
    *v = &p->buf;
    return 0;
}
int screen_get_buffer_property_pv(screen_buffer_t b, int p, void **v) {
    if (p != SCREEN_PROPERTY_POINTER) return -1;
    *v = b->p;
    return 0;
}
int screen_get_buffer_property_iv(screen_buffer_t b, int p, int *v) {
    if (p != SCREEN_PROPERTY_STRIDE) return -1;
    *v = b->stride;
    return 0;
}
int screen_read_window(screen_window_t w, screen_buffer_t b, int n, const int *r, int f) {
    int y;
    (void)n; (void)r; (void)f;
    if (!w->alive) return -1;
    g_nav_reads++;
    for (y = 0; y < w->sz[1] && y < b->h; y++)
        memcpy(b->p + (size_t)y * b->stride, w->buf[0].p + (size_t)y * w->buf[0].stride, (size_t)w->sz[0] * 4);
    return 0;
}
int screen_create_event(screen_event_t *p) { *p = (screen_event_t)calloc(1, sizeof(struct _screen_event)); return 0; }
int screen_destroy_event(screen_event_t e) { free(e); return 0; }
int screen_get_event(screen_context_t c, screen_event_t e, unsigned long long t) {
    (void)t;
    e->type = SCREEN_EVENT_NONE; e->win = NULL;
    if (c->type != SCREEN_WINDOW_MANAGER_CONTEXT) return 0;
    /* a window manager context first names every window: ours, then the navigation's */
    if (c->events_sent == 0) { e->type = SCREEN_EVENT_CREATE; e->win = &g_ours; }
    else if (c->events_sent == 1 && g_nav.alive) { e->type = SCREEN_EVENT_CREATE; e->win = &g_nav; }
    c->events_sent++;
    return 0;
}
int screen_get_event_property_iv(screen_event_t e, int p, int *v) {
    if (p != SCREEN_PROPERTY_TYPE) return -1;
    *v = e->type;
    return 0;
}
int screen_get_event_property_pv(screen_event_t e, int p, void **v) {
    if (p != SCREEN_PROPERTY_WINDOW || !e->win) return -1;
    *v = e->win;
    return 0;
}
int screen_post_window(screen_window_t w, screen_buffer_t b, int n, const int *r, int f) {
    (void)n; (void)r; (void)f;
    if (b != &w->buf[0]) memcpy(w->buf[0].p, b->p, (size_t)b->stride * (size_t)b->h);
    w->posted = 1;
    return 0;
}
int screen_read_display(screen_display_t d, screen_buffer_t b, int n, const int *r, int f) {
    int y;
    (void)d; (void)n; (void)r; (void)f;
    for (y = 0; y < b->h; y++) memset(b->p + (size_t)y * b->stride, 0x30, (size_t)b->w * 4); /* grey, as an empty box */
    if (g_shown && g_shown->posted) {
        struct _screen_buffer *s = &g_shown->buf[0];
        for (y = 0; y < 322 && y < s->h; y++)
            memcpy(b->p + (size_t)y * b->stride, s->p + (size_t)y * s->stride, (size_t)s->w * 4);
        memcpy(b->p + (size_t)720 * b->stride + 1000 * 4, s->p + (size_t)320 * s->stride, 500 * 4 < s->w * 4 ? 500 * 4 : (size_t)s->w * 4);
    }
    if (getenv("BOX_AS_FAKE_DUMP")) {   /* the box area of each read-back as a picture */
        static int n = 0;
        char path[300];
        FILE *f;
        int x;
        snprintf(path, sizeof(path), "%s/display2_box_%d.ppm", getenv("BOX_AS_FAKE_DUMP"), n++);
        if ((f = fopen(path, "wb")) != NULL) {
            fprintf(f, "P6\n429 322\n255\n");
            for (y = 0; y < 322; y++)
                for (x = 0; x < 429; x++) {
                    const unsigned char *q = b->p + (size_t)y * b->stride + (size_t)x * 4;
                    fputc(q[2], f); fputc(q[1], f); fputc(q[0], f);
                }
            fclose(f);
        }
    }
    return 0;
}

/* the cockpit's view, as ALPINE draws its box: 3 the small view (annotation
 * byte 23 0xad, the block grey 200 here), 1 the large view (0x26, white 230) */
void box_as_fake_nav_style(int style) {
    int x, y;
    nav_setup();
    for (y = 66; y < 226; y++)
        for (x = 44; x < 204; x++) {
            unsigned char *q = g_nav.buf[0].p + (size_t)y * g_nav.buf[0].stride + (size_t)x * 4;
            q[0] = q[1] = q[2] = style == 3 ? 200 : 230;
        }
    g_nav.buf[0].p[(size_t)320 * g_nav.buf[0].stride + 7 * 4 + 0] = style == 3 ? 0xad : 0x26;
}

/* the size of our window, as the display manager sees it */
int box_as_fake_ours_size(int *w, int *h) {
    *w = g_ours.sz[0]; *h = g_ours.sz[1];
    return g_ours.alive ? 0 : -1;
}
