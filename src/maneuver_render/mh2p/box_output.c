/*
 * box_output.c - see box_output.h. The Screen calls are the ones box_test
 * (stage 2f) used on an A6 (P2711) on 2026-11-30: window 858x322 with usage
 * read/write/native, filled by the CPU and posted whole; Audi's window found
 * through CREATE events of a window manager context and read with
 * screen_read_window into a pixmap.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifdef PLATFORM_MH2P

#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "box_compose.h"
#include "box_output.h"
#include "hud_output.h"
#include "log_stamp.h"

static screen_window_t g_win = NULL;
static screen_context_t g_wm = NULL;
static screen_event_t g_ev = NULL;
static screen_window_t g_audi = NULL;
static screen_pixmap_t g_pix = NULL;
static screen_buffer_t g_pbuf = NULL;
static unsigned char *g_pp = NULL;
static int g_pstride = 0, g_psize[2] = { 0, 0 };
static char g_id[16];
static unsigned char g_blob[1500];
static int g_blob_n = 0;
static screen_context_t g_ctx = NULL;
static int g_had_audi = 0;
/* The name the navigation hook gives Audi's window (src/navhook/id_rename.h): "A" and the ID. The display
 * manager takes no window with such a name for the box, so ours is the only one. Renaming it from here was
 * tried and does not work: a window manager context's call returns 0 and the name stays (A6, 2026-12-03). */
static char g_alias[20];
static int g_retake = 0;
static double g_last_mirror = 0.0;
/* Self-check: is the box on the cockpit's picture ours? (display 2, the
 * picture sent to the cockpit; the display manager copies the box's
 * annotation row to x 1000, y 720 there, stage 2b.) */
static screen_context_t g_dm = NULL;
static screen_display_t g_disp = NULL;
static int g_dsize[2] = { 0, 0 };
static screen_pixmap_t g_dpix = NULL;
static unsigned char *g_dp = NULL;
static int g_dstride = 0;
static int g_showing = 0;           /* our picture is posted (not the mirror) */
static double g_show_since = 0.0, g_last_check = 0.0;
static int g_confirmed = 0;         /* our block seen on display 2 since the turn began */
static int g_retakes = 0;
/* what the self-check read in place of our annotation (logged, tester-02's S6
 * 2026-12-02: 42 retakes in 8 turns, the A6 5 in 10; is it Audi's box or
 * something else at that spot?) */
static unsigned char g_seen[12];
static int g_seen_at = -1;          /* first byte that differed */
static double g_last_retake_t = 0.0;
static int g_other_lines = 0;
static int g_audi_changes = 0;      /* property events of Audi's window (logged: the first ones) */
static int g_blank_posted = 0;
static unsigned g_read_failures = 0;

/* main.c: keeps the renderer's progress watchdog quiet during a long wait
 * (weak: absent in tests of this file alone) */
extern void cr_watchdog_alive(void) __attribute__((weak));

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* ---- annotation from Audi's libarcore.so (same calls as Audi's navigation) ---- */
typedef int (*arc_create_t)(void **);
typedef int (*arc_init_t)(void *, int, int);
typedef int (*arc_clear_t)(void *, int);
typedef int (*arc_add_t)(void *, int, int, int, int, int, int, int, int);
typedef unsigned char *(*arc_get_t)(void *);
typedef int (*arc_size_t)(void *);

static int make_annotation(const char *path) {
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL), *h = NULL;
    arc_create_t c; arc_init_t i; arc_clear_t cl; arc_add_t add; arc_get_t get; arc_size_t size;
    unsigned char *b;
    int n;

    if (!lib) {
        fprintf(stderr, "box: dlopen %s failed: %s\n", path, dlerror());
        return -1;
    }
    c = (arc_create_t)dlsym(lib, "arcCreate");
    i = (arc_init_t)dlsym(lib, "arcInit");
    cl = (arc_clear_t)dlsym(lib, "arcPackageClearExt");
    add = (arc_add_t)dlsym(lib, "arcAddSubFrame");
    get = (arc_get_t)dlsym(lib, "arcBlobGet");
    size = (arc_size_t)dlsym(lib, "arcBlobGetSize");
    if (!c || !i || !cl || !add || !get || !size) {
        fprintf(stderr, "box: libarcore symbol missing\n");
        return -1;
    }
    c(&h);
    i(h, 8, 1);
    cl(h, 0);
    add(h, 2, 1, 0, BOX_FRAME_Y, BOX_FRAME_W, BOX_FRAME_H, 20, 7);
    add(h, 2, 2, BOX_FRAME_W, BOX_FRAME_Y, BOX_FRAME_W, BOX_FRAME_H, 20, 1);
    b = get(h);
    n = size(h);
    if (!b || n <= 0 || n > (int)sizeof(g_blob)) {
        fprintf(stderr, "box: libarcore gave no annotation (%d)\n", n);
        return -1;
    }
    memcpy(g_blob, b, (size_t)n);
    g_blob_n = n;
    fprintf(stderr, "box: annotation %d bytes, %02x %02x %02x\n", n, b[0], b[1], b[2]);
    return 0; /* the library stays loaded, the handle is not needed any more */
}

/* ---- our window ---- */
static int post(void (*fill)(unsigned char *, int, const void *), const void *arg) {
    screen_buffer_t bufs[2] = { NULL, NULL };
    unsigned char *bp = NULL;
    int stride = 0, rect[4] = { 0, 0, BOX_BUF_W, BOX_H };
    if (screen_get_window_property_pv(g_win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs) != 0
        || !bufs[0]
        || screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, (void **)&bp) != 0
        || !bp
        || screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &stride) != 0) {
        static unsigned failures = 0;
        if (failures++ % 100u == 0)
            fprintf(stderr, "box: no window buffer errno=%d (%u)\n", errno, failures);
        return -1;
    }
    fill(bp, stride, arg);
    return screen_post_window(g_win, bufs[0], 1, rect, 0);
}

typedef struct { const unsigned char *rgba; int w, h; } picture_t;
static picture_t g_last_pic = { NULL, 0, 0 };   /* the picture posted last (the platform's buffer) */

static void fill_picture(unsigned char *bp, int stride, const void *arg) {
    const picture_t *p = (const picture_t *)arg;
    box_compose_blank(bp, stride);
    box_compose_picture(bp, stride, p->rgba, p->w, p->h);
    if (g_blob_n) box_compose_annotation(bp, stride, g_blob, g_blob_n);
}

static void fill_blank(unsigned char *bp, int stride, const void *arg) {
    (void)arg;
    box_compose_blank(bp, stride);
    if (g_blob_n) box_compose_annotation(bp, stride, g_blob, g_blob_n);
}

static void fill_mirror(unsigned char *bp, int stride, const void *arg) {
    int y, n = (g_psize[0] < BOX_BUF_W ? g_psize[0] : BOX_BUF_W) * 4;
    (void)arg;
    for (y = 0; y < BOX_H && y < g_psize[1]; y++)
        memcpy(bp + (size_t)y * stride, g_pp + (size_t)y * g_pstride, (size_t)n);
}

/* ---- Audi's window ---- */
static int g_audi_pid = -1;     /* the process Audi's box window belongs to: the navigation */

int box_output_audi_pid(void) {
    return g_audi_pid;
}

static void drop_pixmap(void) {
    if (g_pix) screen_destroy_pixmap(g_pix);
    g_pix = NULL; g_pbuf = NULL; g_pp = NULL;
    g_psize[0] = g_psize[1] = 0;
}

static void take_audi(screen_window_t w, int pid) {
    int sz[2] = { 0, 0 }, fmt = SCREEN_FORMAT_RGBA8888, pu = SCREEN_USAGE_READ | SCREEN_USAGE_WRITE;
    screen_get_window_property_iv(w, SCREEN_PROPERTY_BUFFER_SIZE, sz);
    /* A window of Audi's that appears after ours takes the box from us (the
     * display manager keeps the newest window of an ID, stage 2d): take it
     * back with a new window of ours. Not yet seen on a car. */
    if (g_had_audi) {
        fprintf(stderr, "box: Audi's window is new\n");
        g_retake = 1;
    }
    g_had_audi = 1;
    g_audi = w;
    g_audi_pid = pid;
    g_blank_posted = 0;
    fprintf(stderr, "box: Audi's window \"%s\" pid %d buffer %dx%d\n", g_id, pid, sz[0], sz[1]);
    if (g_pix && sz[0] == g_psize[0] && sz[1] == g_psize[1]) return;
    drop_pixmap();
    if (sz[0] <= 0 || sz[1] <= 0) return;
    if (screen_create_pixmap(&g_pix, g_wm) != 0) {
        fprintf(stderr, "box: create_pixmap failed errno=%d\n", errno);
        g_pix = NULL;
        return;
    }
    screen_set_pixmap_property_iv(g_pix, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_pixmap_property_iv(g_pix, SCREEN_PROPERTY_USAGE, &pu);
    screen_set_pixmap_property_iv(g_pix, SCREEN_PROPERTY_BUFFER_SIZE, sz);
    if (screen_create_pixmap_buffer(g_pix) != 0
        || screen_get_pixmap_property_pv(g_pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&g_pbuf) != 0
        || screen_get_buffer_property_pv(g_pbuf, SCREEN_PROPERTY_POINTER, (void **)&g_pp) != 0
        || !g_pp
        || screen_get_buffer_property_iv(g_pbuf, SCREEN_PROPERTY_STRIDE, &g_pstride) != 0) {
        fprintf(stderr, "box: pixmap buffer failed errno=%d\n", errno);
        drop_pixmap();
        return;
    }
    g_psize[0] = sz[0];
    g_psize[1] = sz[1];
}

/* A window from an event: is it Audi's box (our ID, another process)? */
static void check_window(screen_window_t w) {
    char wid[64] = "";
    int pid = -1;
    if (!w || w == g_audi) return;
    if (screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, (int)sizeof(wid) - 1, wid) != 0) return;
    /* its own name, or the one an earlier run of ours gave it */
    if (strcmp(wid, g_id) != 0 && strcmp(wid, g_alias) != 0) return;
    screen_get_window_property_iv(w, SCREEN_PROPERTY_OWNER_PID, &pid);
    if (pid == (int)getpid()) return;
    if (strcmp(wid, g_alias) == 0)
        fprintf(stderr, "box: Audi's window has the name \"%s\" (the navigation hook renamed it): ours is the only \"%s\"\n",
                g_alias, g_id);
    take_audi(w, pid);
}

static int create_window(screen_window_t *pw) {
    int size[2] = { BOX_BUF_W, BOX_H }, fmt = SCREEN_FORMAT_RGBA8888, vis = 1;
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE;
    screen_window_t w = NULL;
    if (screen_create_window(&w, g_ctx) != 0) {
        fprintf(stderr, "box: create_window failed errno=%d\n", errno);
        return -1;
    }
    screen_set_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, (int)strlen(g_id), g_id);
    screen_set_window_property_iv(w, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_window_property_iv(w, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_window_property_iv(w, SCREEN_PROPERTY_SIZE, size);
    screen_set_window_property_iv(w, SCREEN_PROPERTY_BUFFER_SIZE, size);
    screen_set_window_property_iv(w, SCREEN_PROPERTY_VISIBLE, &vis);
    if (screen_create_window_buffers(w, 2) != 0) {
        fprintf(stderr, "box: window buffers failed errno=%d\n", errno);
        screen_destroy_window(w);
        return -1;
    }
    *pw = w;
    return 0;
}

/* Audi's window came again after ours: a new window of ours is the newest. */
static void retake(void) {
    screen_window_t w = NULL;
    g_retake = 0;
    if (create_window(&w) != 0) return;
    fprintf(stderr, "box: our window \"%s\" made again\n", g_id);
    screen_destroy_window(g_win);
    g_win = w;
    g_last_mirror = 0.0;
    if (g_showing && g_last_pic.rgba) post(fill_picture, &g_last_pic);
    else post(fill_blank, NULL);
}

static void self_check(void);

/*
 * Windows made before our window manager context send it no CREATE event, and
 * one that changes nothing afterwards sends no PROPERTY event either. On an S6
 * (2026-12-05, P2873) Audi's head-up display window "A60" got its name one
 * second after the box window, while our context was being opened: in two of
 * five starts it was never seen, and with the name "A60" the display manager
 * does not take it, so the head-up display stayed empty for the whole drive.
 * So while Audi's box window or the head-up display's is not known, the
 * windows that exist are looked through: every second in the first two
 * minutes, every ten seconds after that (a car without a head-up display
 * never has its window).
 */
static void scan_existing(void) {
    static double started = 0.0, last = 0.0;
    static int scans = 0, logged = 0;
    double t = now_s();
    int n = 0, i, hud = hud_output_searching();
    screen_window_t *list;
    if (g_audi && !hud) return;
    if (started == 0.0) started = t;
    if (t - last < (t - started < 120.0 ? 1.0 : 10.0)) return;
    last = t;
    if (screen_get_context_property_iv(g_wm, SCREEN_PROPERTY_WINDOW_COUNT, &n) != 0 || n <= 0 || n > 512) {
        if (!logged++) fprintf(stderr, "box: the list of windows is not readable (count %d, errno=%d)\n", n, errno);
        return;
    }
    list = (screen_window_t *)calloc((size_t)n, sizeof(*list));
    if (!list) return;
    if (screen_get_context_property_pv(g_wm, SCREEN_PROPERTY_WINDOWS, (void **)list) == 0) {
        for (i = 0; i < n; i++) {
            if (!list[i]) continue;
            if (!g_audi) check_window(list[i]);
            if (hud) hud_output_event(g_wm, SCREEN_EVENT_PROPERTY, list[i]);
        }
        if (++scans == 1 || (hud && !hud_output_searching()) )
            fprintf(stderr, "%s box: looked through %d windows that exist (%d)%s\n", log_stamp(), n, scans,
                    hud && !hud_output_searching() ? ", the head-up display's window found that way" : "");
    }
    free(list);
}

void box_output_poll(void) {
    int guard = 0;
    if (g_showing) self_check();
    if (g_retake && g_win && (!g_wm || !g_ev)) retake();
    if (!g_wm || !g_ev) return;
    scan_existing();
    while (guard++ < 256 && screen_get_event(g_wm, g_ev, 0) == 0) {
        int type = SCREEN_EVENT_NONE;
        screen_window_t w = NULL;
        screen_get_event_property_iv(g_ev, SCREEN_PROPERTY_TYPE, &type);
        if (type == SCREEN_EVENT_NONE) break;
        if (type != SCREEN_EVENT_CREATE && type != SCREEN_EVENT_PROPERTY && type != SCREEN_EVENT_CLOSE)
            continue;
        if (screen_get_event_property_pv(g_ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w)
            continue;
        hud_output_event(g_wm, type, w);    /* the head-up display's window "60", where a car has one */
        if (type == SCREEN_EVENT_CLOSE) {
            if (w == g_audi) {
                fprintf(stderr, "box: Audi's window closed\n");
                g_audi = NULL;
                g_blank_posted = 0;
            }
            /* The local handle of a closed window is kept (a few bytes each):
             * whether screen_destroy_window on another process's window is
             * harmless here has not been tried on the unit. */
            continue;
        }
        if (type == SCREEN_EVENT_PROPERTY && w == g_audi) {
            if (g_audi_changes++ < 20)
                fprintf(stderr, "box: Audi's window changed (%d)%s\n", g_audi_changes,
                        g_showing ? ", looking at the cockpit now" : "");
            if (g_showing) g_last_check = 0.0;
        }
        if (!g_audi) check_window(w);
    }
    if (g_retake) retake();
}

/* Display 2 for the self-check, read the way box_test did (stage 2b-2f). */
static void open_display(void) {
    int n = 0, i, fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_READ | SCREEN_USAGE_WRITE;
    screen_display_t *d;
    screen_buffer_t buf = NULL;
    if (screen_create_context(&g_dm, SCREEN_DISPLAY_MANAGER_CONTEXT) != 0) {
        fprintf(stderr, "box: display manager context failed errno=%d, no self-check\n", errno);
        g_dm = NULL;
        return;
    }
    screen_get_context_property_iv(g_dm, SCREEN_PROPERTY_DISPLAY_COUNT, &n);
    if (n <= 0 || !(d = (screen_display_t *)calloc((size_t)n, sizeof(*d)))) return;
    screen_get_context_property_pv(g_dm, SCREEN_PROPERTY_DISPLAYS, (void **)d);
    for (i = 0; i < n; i++) {
        int id = -1, sz[2] = { 0, 0 };
        screen_get_display_property_iv(d[i], SCREEN_PROPERTY_ID, &id);
        screen_get_display_property_iv(d[i], SCREEN_PROPERTY_SIZE, sz);
        if (id == 2) { g_disp = d[i]; g_dsize[0] = sz[0]; g_dsize[1] = sz[1]; }
    }
    free(d);
    if (!g_disp || g_dsize[0] < 1100 || g_dsize[1] < 721) {
        fprintf(stderr, "box: display 2 %s (%dx%d), no self-check\n", g_disp ? "too small" : "missing",
                g_dsize[0], g_dsize[1]);
        g_disp = NULL;
        return;
    }
    if (screen_create_pixmap(&g_dpix, g_dm) != 0) { g_dpix = NULL; g_disp = NULL; return; }
    screen_set_pixmap_property_iv(g_dpix, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_pixmap_property_iv(g_dpix, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_pixmap_property_iv(g_dpix, SCREEN_PROPERTY_BUFFER_SIZE, g_dsize);
    if (screen_create_pixmap_buffer(g_dpix) != 0
        || screen_get_pixmap_property_pv(g_dpix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf) != 0
        || screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, (void **)&g_dp) != 0 || !g_dp
        || screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &g_dstride) != 0) {
        fprintf(stderr, "box: display pixmap failed errno=%d, no self-check\n", errno);
        screen_destroy_pixmap(g_dpix);
        g_dpix = NULL; g_disp = NULL; g_dp = NULL;
        return;
    }
    fprintf(stderr, "box: self-check on display 2 (%dx%d)\n", g_dsize[0], g_dsize[1]);
}

/* 1 = our annotation is at x 1000 of row 720 on display 2, 0 = another one
 * (Audi's window has the box), -1 = could not read. */
static int our_block_shown(void) {
    screen_buffer_t buf = NULL;
    int k, px = (g_blob_n + 2) / 3;
    if (!g_disp || !g_dpix || !g_blob_n) return -1;
    if (screen_get_pixmap_property_pv(g_dpix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf) != 0
        || screen_read_display(g_disp, buf, 0, NULL, 0) != 0)
        return -1;
    for (k = 0; k < 3 * px && 1000 + k / 3 < g_dsize[0]; k++) {
        /* memory order B, G, R, A */
        unsigned char v = g_dp[(size_t)720 * g_dstride + (size_t)(1000 + k / 3) * 4 + (2 - k % 3)];
        if (v != (k < g_blob_n ? g_blob[k] : 0)) {
            int j;
            g_seen_at = k;
            for (j = 0; j < (int)sizeof(g_seen); j++) {
                int kk = j;
                g_seen[j] = 1000 + kk / 3 < g_dsize[0]
                    ? g_dp[(size_t)720 * g_dstride + (size_t)(1000 + kk / 3) * 4 + (2 - kk % 3)] : 0;
            }
            return 0;
        }
    }
    return 1;
}

/* While our picture is up: one second after it came, and then every 2 s,
 * look whether the cockpit shows it (at first every 15 s once it was seen;
 * but on a drive Audi's window took the box back twice while ours was up, A6
 * 2026-11-30, and the box showed Audi's picture until the next look). A
 * change of Audi's window brings the next look forward. At boot the display manager took Audi's window although ours was
 * newer (A6, 2026-11-30: the renderer showed turns, the cockpit Audi's box;
 * started again by hand, ours was shown): then make ours again. */
static void self_check(void) {
    double t = now_s();
    int r;
    if (!g_disp || t - g_show_since < 1.0 || t - g_last_check < 2.0) return;
    g_last_check = t;
    r = our_block_shown();
    if (r == 1) {
        if (!g_confirmed) fprintf(stderr, "%s box: self-check: the cockpit shows our box\n", log_stamp());
        g_confirmed = 1;
    } else if (r == 0) {
        static double last_retake = -100.0;
        g_confirmed = 0;
        if (g_other_lines < 300) {
            /* every look that finds another box: when, how long after our window was made, what is there */
            g_other_lines++;
            fprintf(stderr, "%s box: self-check: another box, %.1f s after our window was made, first difference"
                    " at byte %d; read %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x,"
                    " ours %02x %02x %02x %02x %02x %02x\n", log_stamp(),
                    g_last_retake_t > 0.0 ? t - g_last_retake_t : -1.0, g_seen_at,
                    g_seen[0], g_seen[1], g_seen[2], g_seen[3], g_seen[4], g_seen[5],
                    g_seen[6], g_seen[7], g_seen[8], g_seen[9], g_seen[10], g_seen[11],
                    g_blob[0], g_blob[1], g_blob[2], g_blob[3], g_blob[4], g_blob[5]);
        }
        /* Only another box's annotation means that Audi's window took the box
         * (it starts like ours, 41 0b 08, and goes on differently). Nothing or
         * picture data at that place means the cockpit shows no box at all, as
         * in the map view where the box makes way: a new window of ours then
         * helps nothing and was made up to 20 times a turn (A6, S6 and Q8,
         * 2026-12-02/03). */
        if (g_seen_at >= 0 && g_blob_n >= 3
            && !(g_seen[0] == g_blob[0] && g_seen[1] == g_blob[1] && g_seen[2] == g_blob[2])) {
            static int said = 0;
            if (said++ < 5)
                fprintf(stderr, "box: self-check: no box annotation there, the cockpit shows no box: nothing made again\n");
            return;
        }
        /* at most once in 10 s (a window made again that still does not show
         * must not make a new one on every look) */
        if (t - last_retake < 10.0) return;
        g_last_retake_t = t;
        last_retake = t;
        g_retakes++;
        fprintf(stderr, "box: self-check: the cockpit shows another box (%d), our window made again\n", g_retakes);
        g_retake = 1;
    } else {
        static int said = 0;
        if (!said++) fprintf(stderr, "box: self-check: display 2 not readable errno=%d\n", errno);
    }
}

/* Before our window: wait (at most max_s seconds) until Audi's window "id"
 * exists, read through a window manager context that is given up again before
 * our window is made (the order box_test and screen_probe used). */
static void wait_for_audi(int max_s) {
    screen_context_t wm = NULL;
    screen_event_t ev = NULL;
    double t0 = now_s(), said = t0;
    int found = 0;
    if (max_s <= 0) return;
    if (screen_create_context(&wm, SCREEN_WINDOW_MANAGER_CONTEXT) != 0 || screen_create_event(&ev) != 0) {
        fprintf(stderr, "box: cannot look for Audi's window (errno=%d), not waiting\n", errno);
        if (wm) screen_destroy_context(wm);
        return;
    }
    while (!found && now_s() - t0 < max_s) {
        int type = SCREEN_EVENT_NONE, pid = -1;
        char wid[64] = "";
        screen_window_t w = NULL;
        if (cr_watchdog_alive) cr_watchdog_alive();
        if (screen_get_event(wm, ev, 500000000ULL) != 0) break;
        screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
        if (type != SCREEN_EVENT_CREATE && type != SCREEN_EVENT_PROPERTY) {
            if (now_s() - said > 30.0) {
                said = now_s();
                fprintf(stderr, "box: still waiting for Audi's window \"%s\" (%.0f s)\n", g_id, said - t0);
            }
            continue;
        }
        if (screen_get_event_property_pv(ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w) continue;
        if (screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, (int)sizeof(wid) - 1, wid) != 0) continue;
        screen_get_window_property_iv(w, SCREEN_PROPERTY_OWNER_PID, &pid);
        if ((!strcmp(wid, g_id) || !strcmp(wid, g_alias)) && pid != (int)getpid()) found = 1;
    }
    fprintf(stderr, "box: Audi's window \"%s\" %s after %.1f s\n", g_id, found ? "is there" : "not seen",
            now_s() - t0);
    screen_destroy_event(ev);
    screen_destroy_context(wm);
}

int box_output_init(screen_context_t ctx, const char *id, const char *arcore, int wait_s) {
    g_ctx = ctx;
    strncpy(g_id, id, sizeof(g_id) - 1);
    g_id[sizeof(g_id) - 1] = '\0';
    snprintf(g_alias, sizeof(g_alias), "A%s", g_id);
    if (make_annotation(arcore) != 0)
        fprintf(stderr, "box: no annotation, the cockpit will not show our pictures\n");

    /* Audi's window must be there first: the display manager keeps the
     * newest window of an ID, so one of Audi's made after ours would take the
     * box. Then our window, before we act as window manager for good (the
     * order box_test used). */
    wait_for_audi(wait_s);
    if (create_window(&g_win) != 0) {
        g_win = NULL;
        return -1;
    }
    fprintf(stderr, "box: window \"%s\" %dx%d (CPU) pid %d\n", g_id, BOX_BUF_W, BOX_H, (int)getpid());
    post(fill_blank, NULL);

    if (screen_create_context(&g_wm, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
        fprintf(stderr, "box: window manager context failed errno=%d (%s), no mirroring\n",
                errno, strerror(errno));
        g_wm = NULL;
    } else if (screen_create_event(&g_ev) != 0) {
        fprintf(stderr, "box: create_event failed, no mirroring\n");
        g_ev = NULL;
    }
    open_display();
    return 0;
}

void box_output_post_picture(const unsigned char *rgba, int w, int h) {
    picture_t p;
    if (!g_win) return;
    box_output_poll();
    if (!g_showing) {
        g_showing = 1;
        g_show_since = now_s();
        g_last_check = 0.0;
        g_confirmed = 0;
    }
    p.rgba = rgba; p.w = w; p.h = h;
    g_last_pic = p;
    post(fill_picture, &p);
    g_blank_posted = 0;
}

void box_output_mirror(void) {
    double t;
    if (!g_win) return;
    g_showing = 0;
    box_output_poll();
    t = now_s();
    if (t - g_last_mirror < 0.05) return;
    g_last_mirror = t;
    if (g_audi && g_pp) {
        if (screen_read_window(g_audi, g_pbuf, 0, NULL, 0) == 0) {
            post(fill_mirror, NULL);
            g_blank_posted = 0;
            return;
        }
        if (g_read_failures++ % 100u == 0)
            fprintf(stderr, "box: read_window failed errno=%d (%u)\n", errno, g_read_failures);
    }
    if (!g_blank_posted) {
        post(fill_blank, NULL);
        g_blank_posted = 1;
    }
}

void box_output_shutdown(void) {
    drop_pixmap();
    if (g_dpix) screen_destroy_pixmap(g_dpix);
    g_dpix = NULL;
    if (g_dm) screen_destroy_context(g_dm);
    g_dm = NULL;
    if (g_ev) screen_destroy_event(g_ev);
    g_ev = NULL;
    if (g_wm) screen_destroy_context(g_wm);
    g_wm = NULL;
    g_audi = NULL;
    if (g_win) screen_destroy_window(g_win);
    g_win = NULL;
}

#endif /* PLATFORM_MH2P */
