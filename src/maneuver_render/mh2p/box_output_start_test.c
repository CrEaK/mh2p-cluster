/*
 * box_output_start_test.c - does box_output.c (with hud_output.c) find Audi's
 * box window and head-up display window when the navigation makes them at an
 * unlucky moment? On the build machine: make boxstarttest.
 *
 * The stand-in for Screen here tells a window manager context only of what
 * changes while it is open, and its list of windows is not readable: both as
 * on the unit (an S6, P2873, 2026-12-27: neither window found in one start, the
 * box empty between the turns until the MMI restarted). Making a window takes
 * 150 ms, the time in which the navigation finishes in the case "gap".
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "screen_min.h"
#include "box_output.h"
#include "hud_output.h"

#define NAV 4242
#define DM 77

struct _screen_buffer { unsigned char *p; int stride, w, h; };
struct _screen_window { int pid, alive, sz[2]; char id[16]; struct _screen_buffer buf[2]; };
struct _screen_pixmap { int sz[2]; struct _screen_buffer buf; };
struct _screen_event { int type; screen_window_t win; };
struct queued { int type; screen_window_t win; };
struct _screen_context { int type; struct queued q[256]; int head, tail; };

/* what the navigation (and the display manager) does, and when */
struct step { double at; int win; int type; const char *id; int pid; int silent; };

static const struct step gap[] = {
    { 0.30, 0, SCREEN_EVENT_CREATE, "", NAV, 0 }, { 0.30, 0, SCREEN_EVENT_PROPERTY, "A20", NAV, 0 },
    { 0.35, 1, SCREEN_EVENT_CREATE, "", NAV, 0 }, { 0.36, 1, SCREEN_EVENT_PROPERTY, "A60", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step hudgap[] = {   /* the box window changes once more later: only the display's was lost */
    { 0.30, 0, SCREEN_EVENT_CREATE, "A20", NAV, 0 }, { 0.35, 1, SCREEN_EVENT_CREATE, "A60", NAV, 0 },
    { 0.80, 0, SCREEN_EVENT_PROPERTY, "A20", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step hudfirst[] = {
    { 0.20, 1, SCREEN_EVENT_CREATE, "A60", NAV, 0 }, { 0.30, 0, SCREEN_EVENT_CREATE, "A20", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step silent[] = {   /* the display's window gets its name without an event */
    { 0.20, 1, SCREEN_EVENT_CREATE, "", NAV, 0 }, { 0.30, 0, SCREEN_EVENT_CREATE, "A20", NAV, 0 },
    { 0.70, 1, SCREEN_EVENT_PROPERTY, "A60", NAV, 1 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step late[] = {     /* after the wait is over */
    { 1.60, 0, SCREEN_EVENT_CREATE, "A20", NAV, 0 }, { 1.60, 1, SCREEN_EVENT_CREATE, "A60", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step again[] = {    /* closed and made anew; before that, the display manager's own "60" */
    { 0.30, 0, SCREEN_EVENT_CREATE, "20", NAV, 0 }, { 0.31, 1, SCREEN_EVENT_CREATE, "60", NAV, 0 },
    { 0.70, 4, SCREEN_EVENT_CREATE, "60", DM, 0 }, { 0.71, 4, SCREEN_EVENT_CLOSE, "60", DM, 0 },
    { 0.90, 0, SCREEN_EVENT_CLOSE, "20", NAV, 0 }, { 0.90, 1, SCREEN_EVENT_CLOSE, "60", NAV, 0 },
    { 1.10, 2, SCREEN_EVENT_CREATE, "A20", NAV, 0 }, { 1.10, 3, SCREEN_EVENT_CREATE, "A60", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };
static const struct step nohud[] = {
    { 0.30, 0, SCREEN_EVENT_CREATE, "A20", NAV, 0 }, { -1, 0, 0, 0, 0, 0 } };

static const struct { const char *name; const struct step *s; int hud; } cases[] = {
    { "gap", gap, 1 }, { "hudgap", hudgap, 1 }, { "hudfirst", hudfirst, 1 }, { "silent", silent, 1 },
    { "late", late, 1 }, { "again", again, 1 }, { "nohud", nohud, 0 } };

static const struct step *g_steps;
static int g_next = 0;
static struct _screen_window g_w[8];
static struct _screen_context *g_ctxs[16];
static double g_t0;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static void nap(int ms) { struct timespec t = { 0, ms * 1000000L }; nanosleep(&t, NULL); }
static void alloc_buf(struct _screen_buffer *b, int w, int h) {
    b->w = w; b->h = h; b->stride = w * 4 + 64;
    b->p = (unsigned char *)calloc((size_t)b->stride * (size_t)(h ? h : 1), 1);
}
static void tell(int type, screen_window_t w) {
    int i;
    for (i = 0; i < 16; i++)
        if (g_ctxs[i] && g_ctxs[i]->tail < 256) {
            g_ctxs[i]->q[g_ctxs[i]->tail].type = type;
            g_ctxs[i]->q[g_ctxs[i]->tail++].win = w;
        }
}
static void play(void) {
    while (g_steps[g_next].at >= 0 && now() - g_t0 >= g_steps[g_next].at) {
        const struct step *s = &g_steps[g_next++];
        struct _screen_window *w = &g_w[s->win];
        if (s->type == SCREEN_EVENT_CREATE) {
            w->sz[0] = 858; w->sz[1] = 322;
            alloc_buf(&w->buf[0], 858, 322);
        }
        w->alive = s->type != SCREEN_EVENT_CLOSE;
        w->pid = s->pid;
        strcpy(w->id, s->id);
        if (!s->silent) tell(s->type, w);
    }
}

void cr_watchdog_alive(void) { }

int screen_create_context(screen_context_t *p, int f) {
    int i;
    play();         /* what was before is not told */
    *p = (screen_context_t)calloc(1, sizeof(struct _screen_context));
    (*p)->type = f;
    if (f == SCREEN_WINDOW_MANAGER_CONTEXT)
        for (i = 0; i < 16; i++) if (!g_ctxs[i]) { g_ctxs[i] = *p; break; }
    return 0;
}
int screen_destroy_context(screen_context_t c) {
    int i;
    play();
    for (i = 0; i < 16; i++) if (g_ctxs[i] == c) g_ctxs[i] = NULL;
    free(c);
    return 0;
}
int screen_flush_context(screen_context_t c, int f) { (void)c; (void)f; return 0; }
int screen_create_window(screen_window_t *p, screen_context_t c) {
    (void)c;
    nap(150);
    play();
    *p = (screen_window_t)calloc(1, sizeof(struct _screen_window));
    (*p)->pid = (int)getpid(); (*p)->alive = 1;
    tell(SCREEN_EVENT_CREATE, *p);
    return 0;
}
int screen_create_window_buffers(screen_window_t w, int n) {
    int i;
    for (i = 0; i < n && i < 2; i++) alloc_buf(&w->buf[i], w->sz[0], w->sz[1]);
    return 0;
}
int screen_destroy_window(screen_window_t w) { w->alive = 0; tell(SCREEN_EVENT_CLOSE, w); return 0; }
int screen_get_window_property_iv(screen_window_t w, int p, int *v) {
    if (!w->alive) return -1;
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
    if (p != SCREEN_PROPERTY_ID_STRING || !w->alive) return -1;
    strncpy(v, w->id, (size_t)l);
    return 0;
}
int screen_get_window_property_pv(screen_window_t w, int p, void **v) {
    if (p != SCREEN_PROPERTY_RENDER_BUFFERS) return -1;
    v[0] = &w->buf[0]; v[1] = &w->buf[1];
    return 0;
}
int screen_get_context_property_iv(screen_context_t c, int p, int *v) { (void)c; (void)p; (void)v; return -1; }
int screen_get_context_property_pv(screen_context_t c, int p, void **v) { (void)c; (void)p; (void)v; return -1; }
int screen_get_display_property_iv(screen_display_t d, int p, int *v) { (void)d; (void)p; (void)v; return -1; }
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
    (void)b; (void)n; (void)r; (void)f;
    return w->alive ? 0 : -1;
}
int screen_create_event(screen_event_t *p) { *p = (screen_event_t)calloc(1, sizeof(struct _screen_event)); return 0; }
int screen_destroy_event(screen_event_t e) { free(e); return 0; }
int screen_get_event(screen_context_t c, screen_event_t e, unsigned long long t) {
    double end = now() + t / 1e9;
    e->type = SCREEN_EVENT_NONE; e->win = NULL;
    for (;;) {
        play();
        if (c->head < c->tail) { e->type = c->q[c->head].type; e->win = c->q[c->head++].win; return 0; }
        if (now() >= end) return 0;
        nap(1);
    }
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
    (void)w; (void)b; (void)n; (void)r; (void)f;
    return 0;
}
int screen_read_display(screen_display_t d, screen_buffer_t b, int n, const int *r, int f) {
    (void)d; (void)b; (void)n; (void)r; (void)f;
    return -1;
}

int main(int argc, char **argv) {
    screen_context_t ctx;
    unsigned i;
    int box, hud;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        if (argc > 1 && !strcmp(argv[1], cases[i].name)) break;
    if (i == sizeof(cases) / sizeof(cases[0])) return 2;
    setenv("CR_BOX_DUMP_DIR", "/nonexistent", 1);
    g_steps = cases[i].s;
    g_t0 = now();
    screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT);
    hud_output_init(ctx);
    if (box_output_init(ctx, "20", "/nonexistent/libarcore.so", 1) != 0) return 1;
    while (now() - g_t0 < 3.5) { box_output_mirror(); hud_output_mirror(); nap(30); }
    box = box_output_audi_pid() == NAV;
    hud = !hud_output_searching();
    printf("%s %s: box window %s, head-up display's %s\n", box && hud == cases[i].hud ? "PASS" : "FAIL", cases[i].name,
           box ? "found" : "not found", hud ? "found" : "not found");
    return !(box && hud == cases[i].hud);
}
