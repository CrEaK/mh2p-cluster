/*
 * box_test - stage 2c test for the turn animation: shows a test picture in the
 * format of Audi's turn box (Screen window ID "20", 588x322: colour on the left,
 * transparency in the red channel on the right, both 294x320 from y 2) with the
 * LVDS annotation built by Audi's own libarcore.so, loaded at run time from the
 * unit (nothing of it is copied into this program).
 *
 * Where in the window the annotation row has to go is not known yet, so the
 * program tries several rows in turn. For each it draws the annotation at x 200
 * of the window (so it can be told apart from Audi's own block at x 1000 on the
 * cockpit picture), then reads back display 2 (the 1920x722 picture the unit
 * sends to the cockpit) and logs where the block arrived and whether the test
 * picture is in it. Afterwards it holds the picture with the annotation at x 0
 * in the row that worked (or row 1, Audi's own) so the cockpit can be looked at.
 *
 *   box_test [--id=20] [--zorder=100] [--step=4] [--hold=20] [--mode=8]
 *            [--arcore=/mnt/app/navigation/libarcore.so] [--out=/tmp] [--no-annotation]
 *            [--picture=arrow|ruler] [--skip-search] [--toggle] [--mirror] [--no-pictures]
 *
 * --mirror (stage 2f): no OpenGL. Our window "20" is 858x322 like Audi's and
 * filled by the CPU. Through a window manager context the program finds Audi's
 * own window "20" and copies it into ours, so the cockpit shows Audi's box
 * although our window holds the slot: mirror 10 s, test arrow 6 s, mirror 10 s.
 *
 * --toggle (stage 2d): reads the cockpit picture before our window exists, then
 * shows, hides (visible 0), shows, lowers (zorder -100), raises, hides and at
 * last removes the window, --step seconds each, and logs after every step whose
 * block sits at x 1000 (ours byte for byte, someone else's, or none).
 *
 * --picture=ruler draws a measuring tape instead of the arrow: rows in 10 pixel
 * bands (red, green, blue, yellow, white, numbered every 50) and a strip of
 * 10 pixel columns (red every 50), to see on a photo which part of the frame
 * the cockpit shows. --skip-search goes straight to the hold phase (GL row 1).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include "screen_min.h"

#define WIN_W   588
#define WIN_H   322
#define FRAME_W 294
#define FRAME_H 320
#define FRAME_Y 2

/* ---- GL through eglGetProcAddress (the program links only libEGL) ---- */
static void (*p_glViewport)(GLint, GLint, GLsizei, GLsizei);
static void (*p_glScissor)(GLint, GLint, GLsizei, GLsizei);
static void (*p_glEnable)(GLenum);
static void (*p_glDisable)(GLenum);
static void (*p_glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
static void (*p_glClear)(GLbitfield);
static void (*p_glFinish)(void);

static int load_gl(void) {
#define L(n) if (!(p_##n = (void *)eglGetProcAddress(#n))) { printf("gl: %s missing\n", #n); return -1; }
    L(glViewport) L(glScissor) L(glEnable) L(glDisable) L(glClearColor) L(glClear) L(glFinish)
#undef L
    return 0;
}

/* ---- libarcore (Audi's, from the unit) ---- */
typedef int (*arc_create_t)(void **);
typedef int (*arc_init_t)(void *, int, int);
typedef int (*arc_clear_t)(void *, int);
typedef int (*arc_add_t)(void *, int, int, int, int, int, int, int, int);
typedef unsigned char *(*arc_get_t)(void *);
typedef int (*arc_size_t)(void *);

static unsigned char g_blob[1500];
static int g_blob_n = 0;

static int make_annotation(const char *path, int mode) {
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL), *h = NULL;
    arc_create_t c; arc_init_t i; arc_clear_t cl; arc_add_t add; arc_get_t get; arc_size_t size;
    unsigned char *b;
    int n, k;

    if (!lib) { printf("arcore: dlopen %s failed: %s\n", path, dlerror()); return -1; }
    c = (arc_create_t)dlsym(lib, "arcCreate");
    i = (arc_init_t)dlsym(lib, "arcInit");
    cl = (arc_clear_t)dlsym(lib, "arcPackageClearExt");
    add = (arc_add_t)dlsym(lib, "arcAddSubFrame");
    get = (arc_get_t)dlsym(lib, "arcBlobGet");
    size = (arc_size_t)dlsym(lib, "arcBlobGetSize");
    if (!c || !i || !cl || !add || !get || !size) { printf("arcore: symbol missing\n"); return -1; }
    /* The same calls and values as Audi's navigation for the box (see BEFUND-2a/2b). */
    printf("arcore: create=%d", c(&h));
    printf(" init=%d", i(h, mode, 1));
    printf(" clear=%d", cl(h, 0));
    printf(" add1=%d", add(h, 2, 1, 0, FRAME_Y, FRAME_W, FRAME_H, 20, 7));
    printf(" add2=%d", add(h, 2, 2, FRAME_W, FRAME_Y, FRAME_W, FRAME_H, 20, 1));
    b = get(h);
    n = size(h);
    printf(" size=%d\n", n);
    if (!b || n <= 0 || n > (int)sizeof(g_blob)) { printf("arcore: no blob\n"); return -1; }
    memcpy(g_blob, b, (size_t)n);
    g_blob_n = n;
    for (k = 0; k < n; k++) printf("%s%02x", (k % 32) ? " " : (k ? "\n  " : "  "), g_blob[k]);
    printf("\n");
    return 0; /* the library stays loaded; the handle is not needed any more */
}

/* ---- drawing with scissored clears (no shaders needed) ---- */
static void fill(int x, int y_top, int w, int h, int r, int g, int b) {
    p_glScissor(x, WIN_H - y_top - h, w, h);
    p_glClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
    p_glClear(GL_COLOR_BUFFER_BIT);
}

/* A shape in the frame (coordinates inside the 294x320 frame): colour on the
 * left, its opacity in the red channel of the copy on the right. */
static void shape(int x, int y, int w, int h, int r, int g, int b) {
    fill(x, FRAME_Y + y, w, h, r, g, b);
    fill(FRAME_W + x, FRAME_Y + y, w, h, 255, 0, 0);
}

static void draw_picture(int tick) {
    int i, bar;
    p_glScissor(0, 0, WIN_W, WIN_H);
    p_glClearColor(0, 0, 0, 1);
    p_glClear(GL_COLOR_BUFFER_BIT);
    /* upper half: a small magenta square top left */
    shape(10, 10, 24, 24, 255, 0, 255);
    /* lower half: green frame, white arrow pointing up, yellow bar that grows */
    shape(4, 164, 286, 4, 0, 255, 0);
    shape(4, 312, 286, 4, 0, 255, 0);
    shape(4, 164, 4, 152, 0, 255, 0);
    shape(286, 164, 4, 152, 0, 255, 0);
    shape(132, 230, 30, 70, 255, 255, 255);
    for (i = 0; i < 12; i++) shape(147 - 4 * i - 2, 182 + 4 * i, 8 * i + 4, 4, 255, 255, 255);
    bar = 10 + (tick * 6) % 260;
    shape(12, 302, bar, 6, 255, 200, 0);
}

/* ---- measuring tape: what part of the 294x320 frame does the cockpit show? ---- */
static void digit(int x, int y, int d, int r, int g, int b) {
    /* seven segments a..g, 8 wide, 14 high, 2 thick */
    static const unsigned char seg[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    unsigned m = seg[d % 10];
    if (m & 0x01) shape(x, y, 8, 2, r, g, b);          /* a */
    if (m & 0x02) shape(x + 6, y, 2, 7, r, g, b);      /* b */
    if (m & 0x04) shape(x + 6, y + 7, 2, 7, r, g, b);  /* c */
    if (m & 0x08) shape(x, y + 12, 8, 2, r, g, b);     /* d */
    if (m & 0x10) shape(x, y + 7, 2, 7, r, g, b);      /* e */
    if (m & 0x20) shape(x, y, 2, 7, r, g, b);          /* f */
    if (m & 0x40) shape(x, y + 6, 8, 2, r, g, b);      /* g */
}

static void number(int x, int y, int v) {
    char t[8];
    int k, n = snprintf(t, sizeof(t), "%d", v);
    shape(x - 2, y - 2, n * 11 + 3, 18, 0, 0, 0);
    for (k = 0; k < n; k++) digit(x + k * 11, y, t[k] - '0', 255, 255, 255);
}

static void draw_ruler(void) {
    static const unsigned char col[5][3] = {
        { 255, 0, 0 }, { 0, 200, 0 }, { 40, 80, 255 }, { 255, 220, 0 }, { 255, 255, 255 } };
    int y, x;
    p_glScissor(0, 0, WIN_W, WIN_H);
    p_glClearColor(0, 0, 0, 1);
    p_glClear(GL_COLOR_BUFFER_BIT);
    /* rows: bands 10 high, red green blue yellow white, starting at frame row 0 */
    for (y = 0; y < FRAME_H; y += 10)
        shape(0, y, FRAME_W, 10, col[(y / 10) % 5][0], col[(y / 10) % 5][1], col[(y / 10) % 5][2]);
    /* row numbers on the right every 50 (the red band starts there) */
    for (y = 0; y < FRAME_H; y += 50) number(240, y + 2, y);
    /* columns: strip of 10 wide black/white columns, red every 50, numbers below */
    for (x = 0; x < FRAME_W; x += 10)
        shape(x, 172, x + 10 > FRAME_W ? FRAME_W - x : 10, 16, (x % 50 == 0) ? 255 : ((x / 10) % 2 ? 255 : 0),
              (x % 50 == 0) ? 0 : ((x / 10) % 2 ? 255 : 0), (x % 50 == 0) ? 0 : ((x / 10) % 2 ? 255 : 0));
    for (x = 0; x <= 200; x += 50) number(x + 2, 190, x);
}

/* The block as one row of pixels, three bytes per pixel in R, G, B order (as
 * Audi uploads it: GL_RGB texture, one row). */
static void draw_annotation(int x, int gl_row) {
    int k, px = (g_blob_n + 2) / 3;
    for (k = 0; k < px; k++) {
        int r = g_blob[3 * k], g = 3 * k + 1 < g_blob_n ? g_blob[3 * k + 1] : 0;
        int b = 3 * k + 2 < g_blob_n ? g_blob[3 * k + 2] : 0;
        p_glScissor(x + k, gl_row, 1, 1);
        p_glClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
        p_glClear(GL_COLOR_BUFFER_BIT);
    }
}

/* ---- read back the cockpit picture (display 2) ---- */
static screen_context_t g_dm = NULL;
static screen_display_t g_disp2 = NULL;
static int g_dw = 0, g_dh = 0;

static void find_display(void) {
    int n = 0, i;
    screen_display_t *d;
    if (screen_create_context(&g_dm, SCREEN_DISPLAY_MANAGER_CONTEXT) != 0) {
        printf("readback: display manager context failed errno=%d\n", errno);
        g_dm = NULL;
        return;
    }
    screen_get_context_property_iv(g_dm, SCREEN_PROPERTY_DISPLAY_COUNT, &n);
    if (n <= 0) return;
    d = (screen_display_t *)calloc((size_t)n, sizeof(*d));
    screen_get_context_property_pv(g_dm, SCREEN_PROPERTY_DISPLAYS, (void **)d);
    for (i = 0; i < n; i++) {
        int id = -1, sz[2] = {0, 0};
        screen_get_display_property_iv(d[i], SCREEN_PROPERTY_ID, &id);
        screen_get_display_property_iv(d[i], SCREEN_PROPERTY_SIZE, sz);
        if (id == 2) { g_disp2 = d[i]; g_dw = sz[0]; g_dh = sz[1]; }
    }
    free(d);
    printf("readback: display 2 %s (%dx%d)\n", g_disp2 ? "found" : "missing", g_dw, g_dh);
}

/* pixel (x, y) of the read-back picture as R, G, B (memory order is B, G, R, A) */
#define PX(p, s, x, y, c) ((p)[(size_t)(y) * (s) + (size_t)(x) * 4 + (2 - (c))])

/* Who owns the box's annotation at x 1000 in row 720 after the last read-back:
 * 0 nobody, 1 us (our block, byte for byte), 2 somebody else (Audi). */
static int g_owner = -1;
static int g_pictures = 1;

/* Returns 1 if a block header was found at blob_x_expected. */
static int readback(const char *out, const char *name, int blob_x_expected) {
    screen_pixmap_t pix = NULL;
    screen_buffer_t buf = NULL;
    unsigned char *p = NULL;
    int stride = 0, fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_READ | SCREEN_USAGE_WRITE;
    int size[2], y, x, found = 0, hit = 0;
    char path[256];
    FILE *f;

    if (!g_disp2) return 0;
    size[0] = g_dw; size[1] = g_dh;
    if (screen_create_pixmap(&pix, g_dm) != 0) return 0;
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, size);
    if (screen_create_pixmap_buffer(pix) != 0) { screen_destroy_pixmap(pix); return 0; }
    screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf);
    screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, (void **)&p);
    screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride);
    if (screen_read_display(g_disp2, buf, 0, NULL, 0) != 0 || !p) {
        printf("  %s: read failed errno=%d\n", name, errno);
        screen_destroy_pixmap(pix);
        return 0;
    }
    /* where are blocks with the box's header (41 0b <mode>) in the rows below 720? */
    for (y = 718; y < g_dh; y++)
        for (x = 0; x + 1 < g_dw; x++)
            if (PX(p, stride, x, y, 0) == g_blob[0] && PX(p, stride, x, y, 1) == g_blob[1]
                && PX(p, stride, x, y, 2) == g_blob[2]) {
                int k, same = 0, px = (g_blob_n + 2) / 3;
                for (k = 0; k < 3 * px && x + k / 3 < g_dw; k++)
                    if (PX(p, stride, x + k / 3, y, k % 3) == (k < g_blob_n ? g_blob[k] : 0)) same++;
                printf("  %s: block header at row %d x %d, %d of %d bytes equal%s\n", name, y, x,
                       same, 3 * px, x == blob_x_expected ? "  <- expected place" : "");
                found++;
                if (x == blob_x_expected) hit = 1;
            }
    if (!found) printf("  %s: no block header below row 718\n", name);
    /* owner of x 1000, row 720 */
    {
        int k, same = 0, hdr = 1, px = (g_blob_n + 2) / 3;
        for (k = 0; k < 3; k++) if (PX(p, stride, 1000, 720, k) != g_blob[k]) hdr = 0;
        for (k = 0; k < 3 * px && 1000 + k / 3 < g_dw; k++)
            if (PX(p, stride, 1000 + k / 3, 720, k % 3) == (k < g_blob_n ? g_blob[k] : 0)) same++;
        g_owner = !hdr ? 0 : (same == 3 * px ? 1 : 2);
        printf("  %s: x 1000 row 720 -> %s (header bytes %02x %02x %02x %02x %02x)\n", name,
               g_owner == 0 ? "NO box block" : g_owner == 1 ? "OUR block" : "OTHER block (Audi)",
               PX(p, stride, 1000, 720, 0), PX(p, stride, 1000, 720, 1), PX(p, stride, 1000, 720, 2),
               PX(p, stride, 1001, 720, 0), PX(p, stride, 1001, 720, 1));
    }
    /* is our picture in it? sample the arrow stem, the magenta square, the frame */
    {
        int sx[3] = { 147, 22, 6 }, sy[3] = { FRAME_Y + 260, FRAME_Y + 22, FRAME_Y + 240 }, k;
        const char *what[3] = { "arrow (white)", "square (magenta)", "frame (green)" };
        for (k = 0; k < 3; k++)
            printf("  %s: %s at %d,%d = %02x %02x %02x, alpha copy at x+294 = %02x %02x %02x\n",
                   name, what[k], sx[k], sy[k],
                   PX(p, stride, sx[k], sy[k], 0), PX(p, stride, sx[k], sy[k], 1), PX(p, stride, sx[k], sy[k], 2),
                   PX(p, stride, sx[k] + FRAME_W, sy[k], 0), PX(p, stride, sx[k] + FRAME_W, sy[k], 1),
                   PX(p, stride, sx[k] + FRAME_W, sy[k], 2));
    }
    /* picture: the box area (rows 0..321) and the two annotation rows below 720 */
    snprintf(path, sizeof(path), "%s/%s.ppm", out, name);
    f = g_pictures ? fopen(path, "wb") : NULL;
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", g_dw, WIN_H + (g_dh - 720));
        for (y = 0; y < g_dh; y = (y == WIN_H - 1) ? 720 : y + 1)
            for (x = 0; x < g_dw; x++) {
                unsigned char rgb[3];
                rgb[0] = PX(p, stride, x, y, 0); rgb[1] = PX(p, stride, x, y, 1); rgb[2] = PX(p, stride, x, y, 2);
                fwrite(rgb, 1, 3, f);
            }
        fclose(f);
    }
    screen_destroy_pixmap(pix);
    return hit;
}

/* ---- main ---- */
static volatile int g_stop = 0;
static void on_signal(int s) { (void)s; g_stop = 1; }

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---- stage 2d: show, hide, lower and remove our window in turn ---- */
static double g_t0;

static void wait_s(int s) {
    double end = now_s() + s;
    while (now_s() < end && !g_stop) {
        struct timespec ts = { 0, 100000000 };
        nanosleep(&ts, NULL);
    }
}

static void show_for(EGLDisplay dpy, EGLSurface surf, int s, int *tick) {
    double end = now_s() + s;
    while (now_s() < end && !g_stop) {
        draw_picture((*tick)++);
        draw_annotation(0, 1);
        eglSwapBuffers(dpy, surf);
    }
}

#define PHASE(...) do { printf("[t=%5.1f] ", now_s() - g_t0); printf(__VA_ARGS__); printf("\n"); } while (0)

/* ---- stage 2f: CPU drawing into a Screen buffer through the same calls ---- */
static unsigned char *g_cpu_p = NULL;
static int g_cpu_stride = 0, g_cpu_w = 0;
static int g_sx, g_sy, g_sw, g_sh;
static unsigned char g_cc[3];

static void cpu_viewport(GLint a, GLint b, GLsizei c, GLsizei d) { (void)a; (void)b; (void)c; (void)d; }
static void cpu_scissor(GLint x, GLint y, GLsizei w, GLsizei h) { g_sx = x; g_sy = y; g_sw = w; g_sh = h; }
static void cpu_enable(GLenum e) { (void)e; }
static void cpu_clearcolor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    (void)a;
    g_cc[0] = (unsigned char)(r * 255.0f + 0.5f);
    g_cc[1] = (unsigned char)(g * 255.0f + 0.5f);
    g_cc[2] = (unsigned char)(b * 255.0f + 0.5f);
}
static void cpu_clear(GLbitfield m) {
    int x, y;
    (void)m;
    for (y = g_sy; y < g_sy + g_sh; y++) {
        int row = WIN_H - 1 - y; /* GL rows count from the bottom */
        if (row < 0 || row >= WIN_H) continue;
        for (x = g_sx; x < g_sx + g_sw; x++) {
            unsigned char *q;
            if (x < 0 || x >= g_cpu_w) continue;
            q = g_cpu_p + (size_t)row * g_cpu_stride + (size_t)x * 4; /* memory order B, G, R, A */
            q[0] = g_cc[2]; q[1] = g_cc[1]; q[2] = g_cc[0]; q[3] = 255;
        }
    }
}
static void cpu_finish(void) { }

static void use_cpu_drawing(void) {
    p_glViewport = cpu_viewport; p_glScissor = cpu_scissor; p_glEnable = cpu_enable; p_glDisable = cpu_enable;
    p_glClearColor = cpu_clearcolor; p_glClear = cpu_clear; p_glFinish = cpu_finish;
}

#define MIRROR_W 858

static int run_mirror(const char *id, int zorder, const char *out) {
    screen_context_t ctx = NULL, wm = NULL;
    screen_window_t win = NULL, audi = NULL;
    screen_event_t ev = NULL;
    screen_pixmap_t pix = NULL;
    screen_buffer_t pbuf = NULL;
    unsigned char *pp = NULL;
    int pstride = 0, asz[2] = { 0, 0 }, tick = 0, phase, frames, reads_failed = 0, events = 0;
    int size[2] = { MIRROR_W, WIN_H }, fmt = SCREEN_FORMAT_RGBA8888;
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE, vis = 1;
    static const int secs[4] = { 4, 10, 6, 10 };
    static const char *names[4] = { "m0_arrow", "m1_mirror", "m2_arrow", "m3_mirror" };

    use_cpu_drawing();
    g_cpu_w = MIRROR_W;
    /* our window first, so the display manager takes it before we act as window manager */
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0 || screen_create_window(&win, ctx) != 0) {
        printf("screen: context/window failed errno=%d\n", errno);
        return 1;
    }
    screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, (int)strlen(id), id);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, size);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, size);
    if (zorder) screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_VISIBLE, &vis);
    if (screen_create_window_buffers(win, 2) != 0) { printf("screen: window buffers failed errno=%d\n", errno); return 1; }
    printf("screen: window id \"%s\" %dx%d (CPU), pid %d\n", id, MIRROR_W, WIN_H, (int)getpid());

    for (phase = 0; phase < 4 && !g_stop; phase++) {
        double end = now_s() + secs[phase];
        int mirror = (phase == 1 || phase == 3);
        PHASE("%s, %d s", names[phase], secs[phase]);
        if (mirror && !audi) {
            /* open the window manager context once and look for Audi's window "20" */
            double until;
            if (!wm) {
                if (screen_create_context(&wm, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
                    printf("mirror: window manager context failed errno=%d (%s)\n", errno, strerror(errno));
                    wm = NULL;
                } else if (screen_create_event(&ev) != 0) {
                    printf("mirror: create_event failed\n");
                }
            }
            until = now_s() + 2.0;
            while (wm && ev && now_s() < until) {
                int type = -1, pid = -1;
                char wid[64] = "";
                screen_window_t w = NULL;
                if (screen_get_event(wm, ev, 100000000ULL) != 0) break;
                screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
                if (type != SCREEN_EVENT_CREATE) continue;
                if (screen_get_event_property_pv(ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w) continue;
                screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, sizeof(wid) - 1, wid);
                screen_get_window_property_iv(w, SCREEN_PROPERTY_OWNER_PID, &pid);
                if (!strcmp(wid, id) && pid != (int)getpid() && !audi) {
                    audi = w;
                    screen_get_window_property_iv(w, SCREEN_PROPERTY_BUFFER_SIZE, asz);
                    printf("mirror: Audi's window \"%s\" pid %d buffer %dx%d\n", wid, pid, asz[0], asz[1]);
                }
            }
            if (audi && !pix) {
                int pu = SCREEN_USAGE_READ | SCREEN_USAGE_WRITE;
                screen_create_pixmap(&pix, wm);
                screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &fmt);
                screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &pu);
                screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, asz);
                if (screen_create_pixmap_buffer(pix) != 0) { printf("mirror: pixmap failed errno=%d\n", errno); pix = NULL; }
                else {
                    screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&pbuf);
                    screen_get_buffer_property_pv(pbuf, SCREEN_PROPERTY_POINTER, (void **)&pp);
                    screen_get_buffer_property_iv(pbuf, SCREEN_PROPERTY_STRIDE, &pstride);
                }
            }
            if (!audi) printf("mirror: Audi's window not found\n");
        }
        frames = 0;
        while (now_s() < end && !g_stop) {
            screen_buffer_t bufs[2] = { NULL, NULL };
            unsigned char *bp = NULL;
            int bstride = 0, rect[4] = { 0, 0, MIRROR_W, WIN_H }, y;
            struct timespec ts = { 0, 50000000 };
            /* keep the window manager queue empty */
            while (wm && ev && screen_get_event(wm, ev, 0) == 0) {
                int type = SCREEN_EVENT_NONE;
                screen_window_t w = NULL;
                screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
                if (type == SCREEN_EVENT_NONE) break;
                events++;
                if (type == SCREEN_EVENT_CLOSE && screen_get_event_property_pv(ev, SCREEN_PROPERTY_WINDOW, (void **)&w) == 0
                    && w == audi) {
                    printf("mirror: Audi's window closed\n");
                    audi = NULL;
                }
            }
            screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs);
            screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, (void **)&bp);
            screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &bstride);
            if (!bp) { printf("screen: no buffer pointer\n"); break; }
            g_cpu_p = bp;
            g_cpu_stride = bstride;
            if (mirror && audi && pp) {
                if (screen_read_window(audi, pbuf, 0, NULL, 0) == 0) {
                    int n = (asz[0] < MIRROR_W ? asz[0] : MIRROR_W) * 4;
                    for (y = 0; y < WIN_H && y < asz[1]; y++)
                        memcpy(bp + (size_t)y * bstride, pp + (size_t)y * pstride, (size_t)n);
                } else if (reads_failed++ == 0) {
                    printf("mirror: read_window failed errno=%d\n", errno);
                }
            } else {
                memset(bp, 0, (size_t)bstride * WIN_H);
                draw_picture(tick);
                draw_annotation(0, 1);
            }
            tick++;
            frames++;
            screen_post_window(win, bufs[0], 1, rect, 0);
            nanosleep(&ts, NULL);
        }
        printf("  %d frames, %d window manager events so far, %d failed reads\n", frames, events, reads_failed);
        readback(out, names[phase], 1000);
    }
    PHASE("removing our window");
    screen_destroy_window(win);
    screen_destroy_context(ctx);
    if (pix) screen_destroy_pixmap(pix);
    if (ev) screen_destroy_event(ev);
    if (wm) screen_destroy_context(wm);
    if (g_dm) screen_destroy_context(g_dm);
    PHASE("done%s", g_stop ? " (stopped)" : "");
    return 0;
}

static void set_win(screen_context_t ctx, screen_window_t win, int prop, int v) {
    screen_set_window_property_iv(win, prop, &v);
    screen_flush_context(ctx, 0);
}


static void run_toggle(const char *out, screen_context_t ctx, screen_window_t win, EGLDisplay dpy,
                       EGLSurface surf, EGLContext ectx, int step, int zorder) {
    int tick = 0, low = -100;
    PHASE("1 shown (zorder %d), %d s", zorder, step);
    show_for(dpy, surf, step, &tick);
    readback(out, "t1_shown", 1000);
    PHASE("2 hidden (visible 0, nothing drawn), %d s", step);
    set_win(ctx, win, SCREEN_PROPERTY_VISIBLE, 0);
    wait_s(step);
    readback(out, "t2_hidden", 1000);
    PHASE("3 shown again, %d s", step);
    set_win(ctx, win, SCREEN_PROPERTY_VISIBLE, 1);
    show_for(dpy, surf, step, &tick);
    readback(out, "t3_shown", 1000);
    PHASE("4 shown but zorder %d, %d s", low, step);
    set_win(ctx, win, SCREEN_PROPERTY_ZORDER, low);
    show_for(dpy, surf, step, &tick);
    readback(out, "t4_lowz", 1000);
    PHASE("5 zorder %d again, %d s", zorder, step);
    set_win(ctx, win, SCREEN_PROPERTY_ZORDER, zorder);
    show_for(dpy, surf, step, &tick);
    readback(out, "t5_shown", 1000);
    PHASE("6 hidden again, %d s", step);
    set_win(ctx, win, SCREEN_PROPERTY_VISIBLE, 0);
    wait_s(step);
    readback(out, "t6_hidden", 1000);
    PHASE("7 window removed (process still running), %d s", step);
    p_glFinish();
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy, surf);
    eglDestroyContext(dpy, ectx);
    screen_destroy_window(win);
    screen_flush_context(ctx, 0);
    wait_s(step);
    readback(out, "t7_removed", 1000);
    screen_destroy_context(ctx);
    if (g_dm) screen_destroy_context(g_dm);
    PHASE("done%s", g_stop ? " (stopped)" : "");
}

int main(int argc, char **argv) {
    const char *id = "20", *arcore = "/mnt/app/navigation/libarcore.so", *out = "/tmp";
    int zorder = 100, step = 4, hold = 20, mode = 8, annotate = 1, i, tick = 0, ruler = 0, search = 1;
    int toggle = 0, mirror = 0;
    /* candidate rows (GL, counted from the bottom of the 322 high window) */
    static const int rows[4] = { 1, 0, WIN_H - 2, WIN_H - 1 };
    int good_row = -1;
    screen_context_t ctx = NULL;
    screen_window_t win = NULL;
    EGLDisplay dpy;
    EGLSurface surf;
    EGLContext ectx;
    EGLConfig cfg;
    EGLint n = 0, major, minor;

    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "--id=", 5)) id = argv[i] + 5;
        else if (!strncmp(argv[i], "--zorder=", 9)) zorder = atoi(argv[i] + 9);
        else if (!strncmp(argv[i], "--step=", 7)) step = atoi(argv[i] + 7);
        else if (!strncmp(argv[i], "--hold=", 7)) hold = atoi(argv[i] + 7);
        else if (!strncmp(argv[i], "--mode=", 7)) mode = atoi(argv[i] + 7);
        else if (!strncmp(argv[i], "--arcore=", 9)) arcore = argv[i] + 9;
        else if (!strncmp(argv[i], "--out=", 6)) out = argv[i] + 6;
        else if (!strcmp(argv[i], "--no-annotation")) annotate = 0;
        else if (!strcmp(argv[i], "--picture=ruler")) ruler = 1;
        else if (!strcmp(argv[i], "--picture=arrow")) ruler = 0;
        else if (!strcmp(argv[i], "--skip-search")) search = 0;
        else if (!strcmp(argv[i], "--toggle")) toggle = 1;
        else if (!strcmp(argv[i], "--mirror")) mirror = 1;
        else if (!strcmp(argv[i], "--no-pictures")) g_pictures = 0;
        else {
            fprintf(stderr, "usage: %s [--id=20] [--zorder=100] [--step=4] [--hold=20] [--mode=8] "
                    "[--arcore=PATH] [--out=/tmp] [--no-annotation] [--picture=arrow|ruler] "
                    "[--skip-search] [--toggle] [--mirror] [--no-pictures]\n", argv[0]);
            return 2;
        }
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    /* hard stop if anything blocks (an eglSwapBuffers on a window nobody shows) */
    g_t0 = now_s();
    alarm((unsigned)(mirror ? 60 : toggle ? 8 * step + 30 : 4 * step + hold + 15));

    if (annotate && make_annotation(arcore, mode) != 0) annotate = 0;
    find_display();
    if (mirror) {
        if (!annotate) { printf("mirror: needs the annotation for the arrow phases\n"); return 1; }
        PHASE("before our window");
        readback(out, "m_before", 1000);
        return run_mirror(id, zorder, out);
    }
    if (toggle) {
        if (!annotate) { printf("toggle: needs the annotation\n"); return 1; }
        PHASE("0 before our window");
        readback(out, "t0_before", 1000);
    }

    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0
        || screen_create_window(&win, ctx) != 0) {
        printf("screen: context/window failed errno=%d\n", errno);
        return 1;
    }
    {
        int size[2] = { WIN_W, WIN_H }, fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_OPENGL_ES2, vis = 1;
        screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, (int)strlen(id), id);
        screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt);
        screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage);
        screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, size);
        screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, size);
        if (zorder) screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder);
        screen_set_window_property_iv(win, SCREEN_PROPERTY_VISIBLE, &vis);
        screen_flush_context(ctx, 0);
        if (screen_create_window_buffers(win, 2) != 0) {
            printf("screen: window buffers failed errno=%d\n", errno);
            return 1;
        }
    }
    printf("screen: window id \"%s\" %dx%d zorder %d\n", id, WIN_W, WIN_H, zorder);

    dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &major, &minor)) { printf("egl: init failed\n"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API);
    {
        EGLint ca[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
        EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        if (!eglChooseConfig(dpy, ca, &cfg, 1, &n) || n == 0) { printf("egl: no config\n"); return 1; }
        surf = eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)win, NULL);
        ectx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa);
        if (surf == EGL_NO_SURFACE || ectx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ectx)) {
            printf("egl: surface/context failed 0x%x\n", eglGetError());
            return 1;
        }
    }
    eglSwapInterval(dpy, 1);
    if (load_gl() != 0) return 1;
    p_glViewport(0, 0, WIN_W, WIN_H);
    p_glDisable(GL_DITHER);
    p_glEnable(GL_SCISSOR_TEST);
    printf("egl: %d.%d ready\n", major, minor);
    if (toggle) {
        run_toggle(out, ctx, win, dpy, surf, ectx, step, zorder);
        return 0;
    }

    /* phase 1: try the candidate rows, block at x 200 of the window */
    for (i = 0; annotate && search && i < 4 && !g_stop; i++) {
        double end = now_s() + step;
        char name[48];
        printf("phase 1.%d: block at window x 200, GL row %d (from the bottom), %d s\n", i + 1, rows[i], step);
        while (now_s() < end && !g_stop) {
            if (ruler) draw_ruler(); else draw_picture(tick);
            tick++;
            draw_annotation(200, rows[i]);
            eglSwapBuffers(dpy, surf);
        }
        snprintf(name, sizeof(name), "box_row%d", rows[i]);
        /* the display manager copies the window's annotation from x 0 to x 1000 */
        if (readback(out, name, 1000 + 200) && good_row < 0) good_row = rows[i];
    }
    /* phase 2: hold the picture with the block at x 0 (as Audi) for looking at the cockpit */
    {
        double end = now_s() + hold;
        int row = good_row >= 0 ? good_row : rows[0];
        printf("phase 2: block at window x 0, GL row %d (%s), %d s - look at the cockpit now\n", row,
               good_row >= 0 ? "found in phase 1" : (search ? "Audi's row, nothing found" : "Audi's row"), hold);
        while (now_s() < end && !g_stop) {
            if (ruler) draw_ruler(); else draw_picture(tick);
            tick++;
            if (annotate) draw_annotation(0, row);
            eglSwapBuffers(dpy, surf);
        }
        readback(out, "box_hold", 1000);
    }
    p_glFinish();
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy, surf);
    eglDestroyContext(dpy, ectx);
    screen_destroy_window(win);
    screen_destroy_context(ctx);
    if (g_dm) screen_destroy_context(g_dm);
    printf("done%s\n", g_stop ? " (stopped)" : "");
    return 0;
}
