/*
 * box_output.c - see box_output.h. The Screen calls are the ones box_test
 * (stage 2f) used on an A6 (P2711) on 2026-11-30: window 858x322 with usage
 * read/write/native, filled by the CPU and posted whole; Audi's window found
 * through CREATE events of a window manager context and read with
 * screen_read_window into a pixmap.
 *
 * Audi's box comes in two styles (box_compose.h): the full view (1) and the
 * Performance layout of S and RS models (3, 429 wide). The style is read from
 * the annotation row of Audi's window, while mirroring and twice a second
 * while our picture is up, and our picture, blank and annotation follow it.
 * Audi numbers the two frames of its annotation 1/2 on some starts and 15/16
 * on others; the cockpit shows our window only with 1/2 (P2711, 2026-12-11).
 * Our pictures keep libarcore's 1/2, and a mirrored copy of Audi's window gets
 * them too (box_annotation_put_ours).
 * Once per style a picture of Audi's window (and of ours in style 3) is written
 * to the log folder (CR_BOX_DUMP_DIR, /mnt/ota/modkit/Logs), so the layout is
 * seen, not only read from the configuration.
 *
 * The Asian firmware (CR_BOX_AS=1, ALPINE's navigation, no libarcore): the
 * window is 429 wide with one colour frame and no opacity frame
 * (box_layout_as), the annotation is ALPINE's (built in, and taken from its
 * window whenever that is read), the mirror copies ALPINE's window unchanged.
 * BoxAsTest showed both on brian06100227's A6 (2026-12-15).
 * In the small view of the Performance layout (setKomoViewStyle(3|4)) ALPINE
 * draws another picture (flag, arrival, arrow and distance as text over all
 * 429 columns) in its style 3 (annotation byte 23 0xad, box_compose.h), and
 * the cockpit leaves the field empty while ours, with style 1's annotation, is
 * up (fantao888's A6, issue23-5, 2026-12-15). ALPINE changes its annotation
 * only 1 to 2 s after the cockpit's view (issue23-6, 2026-12-16), so our
 * style follows the view as the navigation's Java side hands it on
 * (CMD_BOX_VIEW, box_output_set_view) and ALPINE's annotation only while no
 * view was told; in style 3 our picture goes in the middle of the 429 columns
 * with ALPINE's style 3 annotation. The renderer draws only when the turn
 * changes, which in slow traffic can be a minute: a new view posts the last
 * picture again in its style at once (fantao888's A6, issue23-7, 2026-12-17).
 * The self-check is off here: display 2 read back nothing usable on both A6s.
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
static int g_as = 0;                /* the Asian firmware's box (box_layout_as) */
static int g_bufw = BOX_BUF_W;      /* our window's width */
static screen_context_t g_wm = NULL;
static screen_event_t g_ev = NULL;
static screen_window_t g_audi = NULL;
static screen_pixmap_t g_pix = NULL;
static screen_buffer_t g_pbuf = NULL;
static unsigned char *g_pp = NULL;
static int g_pstride = 0, g_psize[2] = { 0, 0 };
static char g_id[16];
/* our annotation for style 1 ([0]) and style 3 ([1]), made once with libarcore */
static unsigned char g_blobs[2][1500];
static int g_blob_ns[2] = { 0, 0 };
/* the style of Audi's box (box_compose.h), read from Audi's annotation; our
 * picture, blank and annotation follow it */
static box_layout_t g_lay;
static int g_style_lines = 0;
/* top memory row of Audi's picture in style 3 (smallest seen), where ours goes */
static int g_top3 = -1;
static int g_bounds_lines[2] = { 0, 0 };
static int g_bounds_last[2][4];
static double g_last_peek = 0.0;    /* Audi's window read while ours is shown */
static int g_dumped[2] = { 0, 0 }, g_dump_ours = 0;
static int g_audi_style = 0;        /* the style Audi's annotation names, last read (0: none yet) */
static int g_as_view_lines = 0;
/* the cockpit's view as the navigation's Java side hands it on (CMD_BOX_VIEW): the style it asks for (0: not
 * told yet, or a view without a box style), the value of setKomoViewStyle, when it came */
static int g_view_style = 0, g_view_value = 0;
static double g_view_at = 0.0;
static int g_view_lines = 0, g_as_style_lines = 0;
/* where the display manager put the box's annotation on display 2, per style
 * (style 1: x 1000, y 720, stage 2b; style 3 is looked for) */
static int g_at[2][2] = { { 1000, 720 }, { -1, -1 } };
static int g_none_lines = 0;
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
/*
 * Audi's window: shown or hidden, place and size, logged when they change. Our
 * window following Audi's visibility was tried (box1, 2026-12-07): Audi's
 * reports hidden from the start and the cockpit shows the box all the same, so
 * ours stays shown.
 */
static int g_audi_vis = -1, g_audi_pos[2] = { -1, -1 }, g_audi_size[2] = { -1, -1 };
static int g_state_lines = 0;
static double g_last_state = 0.0;
/* the first 24 bytes of the annotation row of Audi's picture (how the display
 * manager is told what the box holds), logged when they change while mirrored */
static unsigned char g_audi_annot[24];
static int g_annot_known = 0, g_annot_lines = 0;
static int g_cmp_logged[2] = { 0, 0 };
static int g_other_annot_lines = 0;
static unsigned char g_other_seen[2][BOX_ANNOT_HEAD - 5];
/* our picture without a single visible pixel (a blank box over the field) */
static int g_empty_pic = -1, g_empty_lines = 0;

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
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    arc_create_t c; arc_init_t i; arc_clear_t cl; arc_add_t add; arc_get_t get; arc_size_t size;
    int s;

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
    /* one handle per style, as Audi's navigation makes one per window: the
     * subframes are the style's view port (colour at x 0, opacity at x + w) */
    for (s = 0; s < 2; s++) {
        box_layout_t l;
        void *h = NULL;
        unsigned char *b;
        int n, k;
        box_layout_for(s ? 3 : 1, -1, &l);
        c(&h);
        i(h, 8, 1);
        cl(h, 0);
        add(h, 2, 1, 0, BOX_FRAME_Y, l.frame_w, l.frame_h, 20, 7);
        add(h, 2, 2, l.frame_w, BOX_FRAME_Y, l.frame_w, l.frame_h, 20, 1);
        b = get(h);
        n = size(h);
        if (!b || n <= 0 || n > (int)sizeof(g_blobs[s])) {
            fprintf(stderr, "box: libarcore gave no annotation for style %d (%d)\n", l.style, n);
            return -1;
        }
        memcpy(g_blobs[s], b, (size_t)n);
        g_blob_ns[s] = n;
        fprintf(stderr, "box: annotation style %d (%dx%d) %d bytes,", l.style, l.frame_w, l.frame_h, n);
        for (k = 0; k < 24 && k < n; k++) fprintf(stderr, " %02x", b[k]);
        fprintf(stderr, "\n");
    }
    return 0; /* the library stays loaded, the handles are not needed any more */
}

/* our annotation for the current style */
static const unsigned char *cur_blob(int *n) {
    int s = g_lay.style == 3;
    *n = g_blob_ns[s];
    return g_blobs[s];
}

/* ---- a picture of the box as a file in the log folder (once per style) ---- */
static const char *dump_dir(void) {
    const char *d = getenv("CR_BOX_DUMP_DIR");
    return d && d[0] ? d : "/mnt/ota/modkit/Logs";
}

/* who: "audi" or "ours". The rows as they are in memory (B, G, R, A, 858x322),
 * an existing file is kept: one picture per style, not one per start. */
static void dump_buffer(const char *who, int style, const unsigned char *buf, int stride) {
    char path[256];
    FILE *f;
    int y, ok = 1;
    snprintf(path, sizeof(path), "%s/box-%s-style%d-%dx%d.bgra", dump_dir(), who, style, g_bufw, BOX_H);
    if (access(dump_dir(), W_OK) != 0 || access(path, F_OK) == 0) return;
    if (!(f = fopen(path, "wb"))) {
        fprintf(stderr, "box: %s not written errno=%d\n", path, errno);
        return;
    }
    for (y = 0; y < BOX_H && ok; y++)
        ok = fwrite(buf + (size_t)y * stride, (size_t)g_bufw * 4, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    fprintf(stderr, "%s box: %s picture in style %d %s %s\n", log_stamp(), strcmp(who, "audi") ? "our" : "Audi's",
            style, ok ? "written to" : "failed:", path);
    if (!ok) remove(path);
}

/* ---- our window ---- */
static void fill_picture(unsigned char *bp, int stride, const void *arg);
static int post(void (*fill)(unsigned char *, int, const void *), const void *arg) {
    screen_buffer_t bufs[2] = { NULL, NULL };
    unsigned char *bp = NULL;
    int stride = 0, rect[4] = { 0, 0, 0, BOX_H };
    rect[2] = g_bufw;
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
    if (g_dump_ours && fill == fill_picture) {
        g_dump_ours = 0;
        dump_buffer("ours", g_lay.style, bp, stride);
    }
    return screen_post_window(g_win, bufs[0], 1, rect, 0);
}

typedef struct { const unsigned char *rgba; int w, h; } picture_t;
static picture_t g_last_pic = { NULL, 0, 0 };   /* the picture posted last (the platform's buffer) */

static void fill_picture(unsigned char *bp, int stride, const void *arg) {
    const picture_t *p = (const picture_t *)arg;
    int n;
    const unsigned char *blob = cur_blob(&n);
    box_compose_blank(bp, stride, &g_lay);
    box_compose_picture(bp, stride, &g_lay, p->rgba, p->w, p->h);
    if (n) box_compose_annotation(bp, stride, &g_lay, blob, n);
}

static void fill_blank(unsigned char *bp, int stride, const void *arg) {
    int n;
    const unsigned char *blob = cur_blob(&n);
    (void)arg;
    box_compose_blank(bp, stride, &g_lay);
    if (n) box_compose_annotation(bp, stride, &g_lay, blob, n);
}

static void fill_mirror(unsigned char *bp, int stride, const void *arg) {
    int y, n = (g_psize[0] < g_bufw ? g_psize[0] : g_bufw) * 4;
    (void)arg;
    for (y = 0; y < BOX_H && y < g_psize[1]; y++)
        memcpy(bp + (size_t)y * stride, g_pp + (size_t)y * g_pstride, (size_t)n);
    /* Audi's annotation with our frame numbers: the cockpit shows our window
     * only with 1/2, Audi may use 15/16 (box_compose.h) */
    if (!g_as && g_psize[1] > BOX_ANNOT_ROW && n >= BOX_ANNOT_HEAD / 3 * 4 + 4
        && g_blob_ns[0] >= BOX_ANNOT_HEAD && g_blob_ns[1] >= BOX_ANNOT_HEAD)
        box_annotation_put_ours(bp, stride, g_blobs[0], g_blobs[1]);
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

/* Audi's window: shown or hidden, place, size; logged on a change. */
static void audi_state(void) {
    int vis = -1, pos[2] = { -1, -1 }, sz[2] = { -1, -1 };
    g_last_state = now_s();
    if (!g_audi) return;
    if (screen_get_window_property_iv(g_audi, SCREEN_PROPERTY_VISIBLE, &vis) != 0) vis = -1;
    screen_get_window_property_iv(g_audi, SCREEN_PROPERTY_POSITION, pos);
    screen_get_window_property_iv(g_audi, SCREEN_PROPERTY_SIZE, sz);
    if (vis != g_audi_vis || pos[0] != g_audi_pos[0] || pos[1] != g_audi_pos[1]
        || sz[0] != g_audi_size[0] || sz[1] != g_audi_size[1]) {
        if (g_state_lines < 200) {
            g_state_lines++;
            fprintf(stderr, "%s box: Audi's window %s, at %d,%d, size %dx%d (%d)\n", log_stamp(),
                    vis == 1 ? "shown" : vis == 0 ? "hidden" : "shown or hidden: not readable",
                    pos[0], pos[1], sz[0], sz[1], g_state_lines);
        }
        g_audi_vis = vis;
        g_audi_pos[0] = pos[0]; g_audi_pos[1] = pos[1];
        g_audi_size[0] = sz[0]; g_audi_size[1] = sz[1];
    }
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
    g_audi_vis = -2;    /* log the new window's state once */
    g_annot_known = 0;
    audi_state();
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
    int size[2] = { 0, BOX_H }, fmt = SCREEN_FORMAT_RGBA8888, vis = 1;
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE;
    screen_window_t w = NULL;
    size[0] = g_bufw;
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
/*
 * The windows a scan sees, one line each, while Audi's box window or the head-up display's is still not
 * found: on FranzMaier's A6 (P2873, 2026-12-12) Audi's box window "A20" was never found in one start
 * (the first scan saw 3 windows instead of 10) and the head-up display's "A60" in another, and the log
 * did not say what the list held. At scans 2, 5 and 30, then every 12th (scans are 1 s apart in the
 * first two minutes, 10 s after that), at most 12 times a start, 4 when only the head-up display's is
 * missing.
 */
/*
 * Every window our window manager context named and did not report closed, from
 * the wait before our window on: Audi's gets its name only after it exists,
 * and the context's own list leaves windows out (an S6, P2873, 2026-12-27:
 * neither of Audi's in it for a whole drive), so these are looked at again
 * while one of Audi's is missing.
 */
#define KNOWN_MAX 96
static screen_window_t g_known[KNOWN_MAX];
static int g_known_n = 0;

static void know_window(screen_window_t w, int type) {
    int i, hole = -1;
    if (!w) return;
    for (i = 0; i < g_known_n; i++) {
        if (g_known[i] == w) {
            if (type == SCREEN_EVENT_CLOSE) g_known[i] = NULL;
            return;
        }
        if (!g_known[i]) hole = i;
    }
    if (type == SCREEN_EVENT_CLOSE) return;
    if (hole >= 0) g_known[hole] = w;
    else if (g_known_n < KNOWN_MAX) g_known[g_known_n++] = w;
}

/* The box window first: the head-up display's is taken by the process that one belongs to. */
static void look_at_known(void) {
    int i, had_audi = g_audi != NULL, hud = hud_output_searching();
    for (i = 0; i < g_known_n && !g_audi; i++) check_window(g_known[i]);
    for (i = 0; i < g_known_n && hud_output_searching(); i++)
        if (g_known[i]) hud_output_event(g_wm, SCREEN_EVENT_PROPERTY, g_known[i]);
    if ((!had_audi && g_audi) || (hud && !hud_output_searching()))
        fprintf(stderr, "%s box: among the %d windows seen so far:%s%s\n", log_stamp(), g_known_n,
                !had_audi && g_audi ? " Audi's box window" : "",
                hud && !hud_output_searching() ? " the head-up display's window" : "");
}

static void dump_windows(screen_window_t *list, int n, int scans, unsigned unreadable) {
    static int dumps = 0;
    int i;
    /* only the head-up display's missing: 4 at most (a car without one never has its window) */
    if (dumps >= (g_audi ? 4 : 12) || !(scans == 2 || scans == 5 || scans == 30 || (scans > 30 && scans % 12 == 6)))
        return;
    dumps++;
    fprintf(stderr, "%s box: still looking for%s%s, scan %d: %d windows (list not readable %u times)\n", log_stamp(),
            g_audi ? "" : " Audi's box window", hud_output_searching() ? " the head-up display's window" : "",
            scans, n, unreadable);
    for (i = 0; i < n && i < 24; i++) {
        char wid[64] = "";
        int pid = -1, sz[2] = { 0, 0 }, vis = -1;
        if (!list[i]) continue;
        if (screen_get_window_property_cv(list[i], SCREEN_PROPERTY_ID_STRING, (int)sizeof(wid) - 1, wid) != 0)
            strcpy(wid, "?");
        screen_get_window_property_iv(list[i], SCREEN_PROPERTY_OWNER_PID, &pid);
        screen_get_window_property_iv(list[i], SCREEN_PROPERTY_BUFFER_SIZE, sz);
        screen_get_window_property_iv(list[i], SCREEN_PROPERTY_VISIBLE, &vis);
        fprintf(stderr, "box:   window %d: \"%s\" pid %d%s buffer %dx%d visible %d\n", i, wid, pid,
                pid == (int)getpid() ? " (ours)" : "", sz[0], sz[1], vis);
    }
}

static void scan_existing(void) {
    static double started = 0.0, last = 0.0;
    static int scans = 0, logged = 0;
    static unsigned unreadable = 0;
    double t = now_s();
    int n = 0, i, hud = hud_output_searching();
    screen_window_t *list;
    if (g_audi && !hud) return;
    if (started == 0.0) started = t;
    if (t - last < (t - started < 120.0 ? 1.0 : 10.0)) return;
    last = t;
    look_at_known();
    hud = hud_output_searching();
    if (g_audi && !hud) return;
    if (screen_get_context_property_iv(g_wm, SCREEN_PROPERTY_WINDOW_COUNT, &n) != 0 || n <= 0 || n > 512) {
        unreadable++;
        if (!logged++) fprintf(stderr, "box: the list of windows is not readable (count %d, errno=%d)\n", n, errno);
        return;
    }
    list = (screen_window_t *)calloc((size_t)n, sizeof(*list));
    if (!list) return;
    if (screen_get_context_property_pv(g_wm, SCREEN_PROPERTY_WINDOWS, (void **)list) == 0) {
        int had_audi = g_audi != NULL;
        for (i = 0; i < n; i++) {
            if (!list[i]) continue;
            if (!g_audi) check_window(list[i]);
            if (hud) hud_output_event(g_wm, SCREEN_EVENT_PROPERTY, list[i]);
        }
        ++scans;
        if (scans == 1 || (hud && !hud_output_searching()) || (!had_audi && g_audi))
            fprintf(stderr, "%s box: looked through %d windows that exist (%d)%s%s\n", log_stamp(), n, scans,
                    hud && !hud_output_searching() ? ", the head-up display's window found that way" : "",
                    !had_audi && g_audi ? ", Audi's box window found that way" : "");
        if (!g_audi || hud_output_searching()) dump_windows(list, n, scans, unreadable);
    } else if (!logged++) {
        fprintf(stderr, "box: the windows of the list are not readable (errno=%d)\n", errno);
    }
    free(list);
}

void box_output_poll(void) {
    int guard = 0;
    if (g_showing && !g_as) self_check();     /* AS: display 2 reads nothing usable */
    if (g_retake && g_win && (!g_wm || !g_ev)) retake();
    if (!g_wm || !g_ev) return;
    scan_existing();
    if (g_audi && now_s() - g_last_state >= 1.0) audi_state();  /* a change without an event */
    while (guard++ < 256 && screen_get_event(g_wm, g_ev, 0) == 0) {
        int type = SCREEN_EVENT_NONE;
        screen_window_t w = NULL;
        screen_get_event_property_iv(g_ev, SCREEN_PROPERTY_TYPE, &type);
        if (type == SCREEN_EVENT_NONE) break;
        if (type != SCREEN_EVENT_CREATE && type != SCREEN_EVENT_PROPERTY && type != SCREEN_EVENT_CLOSE)
            continue;
        if (screen_get_event_property_pv(g_ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w)
            continue;
        know_window(w, type);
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
            audi_state();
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

/* Byte k of an annotation on display 2 starting at pixel (x, y) (memory order B, G, R, A). */
static unsigned char disp_byte(int x, int y, int k) {
    if (x + k / 3 >= g_dsize[0]) return 0;
    return g_dp[(size_t)y * g_dstride + (size_t)(x + k / 3) * 4 + (2 - k % 3)];
}

/* Is there an annotation of the current style at (x, y): Audi's header and the
 * frame width of the style in byte 23. */
static int box_annotation_at(int x, int y) {
    unsigned char a[24];
    int k;
    if (x < 0 || y < 0 || y >= g_dsize[1] || x + 8 > g_dsize[0]) return 0;
    for (k = 0; k < 24; k++) a[k] = disp_byte(x, y, k);
    return box_style_of_annotation(a) == g_lay.style;
}

/* Looks through display 2 for a box annotation of the current style; ours
 * first (all of it), else any (Audi's). Returns 1 with *px, *py, or 0. */
static int find_annotation(const unsigned char *blob, int n, int *px, int *py) {
    int pass, x, y, k;
    for (pass = 0; pass < 2; pass++)
        for (y = 0; y < g_dsize[1]; y++)
            for (x = 0; x + 8 <= g_dsize[0]; x++) {
                const unsigned char *q = g_dp + (size_t)y * g_dstride + (size_t)x * 4;
                if (q[2] != 0x41 || q[1] != 0x0b || q[0] != 0x08 || !box_annotation_at(x, y)) continue;
                if (pass == 0) {
                    for (k = 0; k < n && disp_byte(x, y, k) == blob[k]; k++) ;
                    if (k < n) continue;
                }
                *px = x; *py = y;
                return 1;
            }
    return 0;
}

/* 1 = our annotation is where the box's is on display 2 (style 1: x 1000 of
 * row 720; style 3: looked for), 0 = another one there (Audi's window has the
 * box) or no box annotation at all (g_seen_at -1), -1 = could not read. */
static int our_block_shown(void) {
    screen_buffer_t buf = NULL;
    int k, n, s = g_lay.style == 3, x, y;
    const unsigned char *blob = cur_blob(&n);
    if (!g_disp || !g_dpix || !n) return -1;
    if (screen_get_pixmap_property_pv(g_dpix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf) != 0
        || screen_read_display(g_disp, buf, 0, NULL, 0) != 0)
        return -1;
    x = g_at[s][0]; y = g_at[s][1];
    if (!box_annotation_at(x, y) || disp_byte(x, y, 3) != blob[3]) {
        /* not ours at the known place: is ours (or another box's) somewhere else? */
        int fx, fy;
        if (find_annotation(blob, n, &fx, &fy)) {
            if (fx != x || fy != y)
                fprintf(stderr, "%s box: style %d: the box's annotation is on display 2 at x %d, y %d\n",
                        log_stamp(), g_lay.style, fx, fy);
            g_at[s][0] = x = fx; g_at[s][1] = y = fy;
        } else if (!box_annotation_at(x, y)) {
            g_seen_at = -1;
            if (x >= 0 && y >= 0 && y < g_dsize[1])
                for (k = 0; k < (int)sizeof(g_seen); k++) g_seen[k] = disp_byte(x, y, k);
            else memset(g_seen, 0, sizeof(g_seen));
            return 0;
        }
    }
    for (k = 0; k < n; k++)
        if (disp_byte(x, y, k) != blob[k]) {
            int j;
            g_seen_at = k;
            for (j = 0; j < (int)sizeof(g_seen); j++) g_seen[j] = disp_byte(x, y, j);
            return 0;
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
    int r, n;
    const unsigned char *blob = cur_blob(&n);
    if (!g_disp || t - g_show_since < 1.0 || t - g_last_check < 2.0) return;
    g_last_check = t;
    r = our_block_shown();
    if (r == 1) {
        if (!g_confirmed) fprintf(stderr, "%s box: self-check: the cockpit shows our box (style %d)\n",
                                  log_stamp(), g_lay.style);
        g_confirmed = 1;
    } else if (r == 0 && g_seen_at < 0) {
        /* No box annotation of this style on display 2: the cockpit shows no
         * box at all, as in the map view where the box makes way, or the
         * display manager did not take ours. A new window of ours then helps
         * nothing and was made up to 20 times a turn (A6, S6 and Q8,
         * 2026-12-02/03). */
        g_confirmed = 0;
        if (g_none_lines < 100) {
            g_none_lines++;
            fprintf(stderr, "%s box: self-check: no box annotation of style %d on display 2, %.1f s into the turn"
                    " (at x %d, y %d: %02x %02x %02x %02x %02x %02x), nothing made again (%d)\n", log_stamp(),
                    g_lay.style, t - g_show_since, g_at[g_lay.style == 3][0], g_at[g_lay.style == 3][1],
                    g_seen[0], g_seen[1], g_seen[2], g_seen[3], g_seen[4], g_seen[5], g_none_lines);
        }
    } else if (r == 0) {
        static double last_retake = -100.0;
        g_confirmed = 0;
        if (g_other_lines < 300) {
            /* every look that finds another box: when, how long after our window was made, what is there */
            g_other_lines++;
            fprintf(stderr, "%s box: self-check: another box (style %d), %.1f s after our window was made, first"
                    " difference at byte %d; read %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x,"
                    " ours %02x %02x %02x %02x %02x %02x\n", log_stamp(), g_lay.style,
                    g_last_retake_t > 0.0 ? t - g_last_retake_t : -1.0, g_seen_at,
                    g_seen[0], g_seen[1], g_seen[2], g_seen[3], g_seen[4], g_seen[5],
                    g_seen[6], g_seen[7], g_seen[8], g_seen[9], g_seen[10], g_seen[11],
                    blob[0], blob[1], blob[2], blob[3], blob[4], blob[5]);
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

/*
 * Before our window: wait (at most max_s seconds) until Audi's window "id"
 * exists. The window manager context opened for it stays ours for good. Until
 * beta8_rc1 it was given up here and a new one opened after our window; a
 * context hears only of what changes while it is open, so when the navigation
 * was done with its windows in between, neither the box window nor the
 * head-up display's was ever found and there was nothing to mirror: the box
 * empty between the turns until the MMI restarted (an S6, P2873, 2026-12-27,
 * the first complete log; there 1 of 97 starts without the box window, 12
 * without the head-up display's, which gets its name right after it). Our
 * window made again (retake()) always came with the context open.
 */
static void wait_for_audi(int max_s) {
    double t0 = now_s(), said = t0;
    int found = 0;
    if (screen_create_context(&g_wm, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
        fprintf(stderr, "box: window manager context failed errno=%d (%s), no mirroring\n",
                errno, strerror(errno));
        g_wm = NULL;
        return;
    }
    if (screen_create_event(&g_ev) != 0) {
        fprintf(stderr, "box: create_event failed, no mirroring\n");
        g_ev = NULL;
        return;
    }
    if (max_s <= 0) return;
    while (!found && now_s() - t0 < max_s) {
        int type = SCREEN_EVENT_NONE, pid = -1;
        char wid[64] = "";
        screen_window_t w = NULL;
        if (cr_watchdog_alive) cr_watchdog_alive();
        if (screen_get_event(g_wm, g_ev, 500000000ULL) != 0) break;
        screen_get_event_property_iv(g_ev, SCREEN_PROPERTY_TYPE, &type);
        if (type != SCREEN_EVENT_CREATE && type != SCREEN_EVENT_PROPERTY && type != SCREEN_EVENT_CLOSE) {
            if (now_s() - said > 30.0) {
                said = now_s();
                fprintf(stderr, "box: still waiting for Audi's window \"%s\" (%.0f s)\n", g_id, said - t0);
            }
            continue;
        }
        if (screen_get_event_property_pv(g_ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w) continue;
        know_window(w, type);
        if (type == SCREEN_EVENT_CLOSE) continue;
        if (screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, (int)sizeof(wid) - 1, wid) != 0) continue;
        screen_get_window_property_iv(w, SCREEN_PROPERTY_OWNER_PID, &pid);
        if ((!strcmp(wid, g_id) || !strcmp(wid, g_alias)) && pid != (int)getpid()) found = 1;
    }
    fprintf(stderr, "box: Audi's window \"%s\" %s after %.1f s\n", g_id, found ? "is there" : "not seen",
            now_s() - t0);
}

int box_output_init(screen_context_t ctx, const char *id, const char *arcore, int wait_s) {
    const char *as = getenv("CR_BOX_AS");
    g_ctx = ctx;
    strncpy(g_id, id, sizeof(g_id) - 1);
    g_id[sizeof(g_id) - 1] = '\0';
    snprintf(g_alias, sizeof(g_alias), "A%s", g_id);
    g_as = as && atoi(as) == 1;
    if (g_as) {
        int k;
        box_layout_as(&g_lay);
        g_bufw = g_lay.buf_w;
        memcpy(g_blobs[0], box_as_annotation, BOX_AS_ANNOT_N);
        g_blob_ns[0] = BOX_AS_ANNOT_N;
        memcpy(g_blobs[1], box_as_annotation3, BOX_AS_ANNOT_N);
        g_blob_ns[1] = BOX_AS_ANNOT_N;
        fprintf(stderr, "box: Asian firmware: window %dx%d, one colour frame %dx%d, no opacity frame; annotation"
                " ALPINE's,", g_bufw, BOX_H, g_lay.frame_w, g_lay.frame_h);
        for (k = 0; k < 24; k++) fprintf(stderr, " %02x", box_as_annotation[k]);
        fprintf(stderr, " (taken from its window when read)\n");
        fprintf(stderr, "box: Asian firmware: our style follows the cockpit's view (style 3 in the Performance layout's"
                " small view, 429 wide, ALPINE's style 3 annotation), else ALPINE's annotation; self-check off\n");
    } else {
        box_layout_for(1, -1, &g_lay);
        if (make_annotation(arcore) != 0)
            fprintf(stderr, "box: no annotation, the cockpit will not show our pictures\n");
    }

    /* Audi's window must be there first: the display manager keeps the
     * newest window of an ID, so one of Audi's made after ours would take the
     * box. Then our window; the windows named while waiting are looked at with
     * the first poll (scan_existing()). */
    wait_for_audi(wait_s);
    if (create_window(&g_win) != 0) {
        g_win = NULL;
        return -1;
    }
    fprintf(stderr, "box: window \"%s\" %dx%d (CPU) pid %d\n", g_id, g_bufw, BOX_H, (int)getpid());
    post(fill_blank, NULL);

    if (!g_as) open_display();      /* only the self-check reads display 2 */
    return 0;
}

/* The style changes: our picture, blank and annotation follow it at once. */
static void set_style(int style) {
    int pic_y = style == 3 ? g_top3 : -1;
    if (g_as) return;           /* as_layout(): the cockpit's view first, ALPINE's annotation after it */
    if (style == g_lay.style && (style != 3 || g_lay.pic_y == (pic_y < 0 ? BOX3_PIC_Y : pic_y))) return;
    if (style != g_lay.style) {
        g_confirmed = 0;
        g_last_check = 0.0;     /* the self-check looks again soon */
        g_none_lines = 0;
    }
    box_layout_for(style, pic_y, &g_lay);
    if (g_style_lines < 200) {
        g_style_lines++;
        fprintf(stderr, "%s box: style %d, our picture at x %d, y %d%s (%d)\n", log_stamp(), g_lay.style,
                g_lay.pic_x, g_lay.pic_y, style == 3 && g_top3 < 0 ? " (Audi's picture not seen yet)" : "",
                g_style_lines);
    }
}

/* Where Audi's picture is (opaque): logged for the first changes per style; in
 * style 3 our picture's top follows the highest row seen (rows 0 to 55). */
static void note_audi_bounds(int style) {
    box_layout_t l;
    int b[4], s = style == 3;
    if (g_as) {                 /* no opacity frame to find the picture by: a picture of the window, once a style */
        if (!g_dumped[s]) {
            g_dumped[s] = 1;
            dump_buffer("audi", style, g_pp, g_pstride);
            if (!s) g_dump_ours = 1;
        }
        return;
    }
    box_layout_for(style, -1, &l);
    if (box_alpha_bounds(g_pp, g_pstride, g_psize[1], &l, b) != 0) return;
    if (g_bounds_lines[s] < 30 && memcmp(b, g_bounds_last[s], sizeof(b)) != 0) {
        g_bounds_lines[s]++;
        memcpy(g_bounds_last[s], b, sizeof(b));
        fprintf(stderr, "%s box: Audi's picture in style %d: rows %d to %d, columns %d to %d (%d)\n",
                log_stamp(), style, b[0], b[1], b[2], b[3], g_bounds_lines[s]);
    }
    if (s && b[0] <= BOX_ANNOT_ROW - BOX_SHOW_H && (g_top3 < 0 || b[0] < g_top3)) {
        g_top3 = b[0];
        if (g_lay.style == 3) set_style(3);
    }
    if (!g_dumped[s]) {
        g_dumped[s] = 1;
        dump_buffer("audi", style, g_pp, g_pstride);
        if (s) g_dump_ours = 1;     /* and ours, the next picture in this style */
    }
}

/* Audi's window just read: its annotation row (logged when it changes, the
 * first 60 bytes beside ours of the same style), the style it names, where
 * Audi's picture is. */
static void note_audi(void) {
    unsigned char a[BOX_ANNOT_HEAD];
    int k, style, n, d;
    const unsigned char *ours;
    if (!g_pp || BOX_ANNOT_ROW >= g_psize[1] || g_psize[0] < BOX_ANNOT_HEAD / 3) return;
    for (k = 0; k < BOX_ANNOT_HEAD; k++)    /* memory order B, G, R, A; byte 3k is R */
        a[k] = g_pp[(size_t)BOX_ANNOT_ROW * g_pstride + (size_t)(k / 3) * 4 + (2 - k % 3)];
    style = box_style_of_annotation(a);
    if (g_as && style && style != g_audi_style && g_audi_style && g_as_view_lines < 200) {
        g_as_view_lines++;
        if (g_view_style == style && g_view_at > 0.0)
            fprintf(stderr, "%s box: ALPINE's box in style %d, %.1f s after the cockpit's view (%d)\n", log_stamp(),
                    style, now_s() - g_view_at, g_as_view_lines);
        else
            fprintf(stderr, "%s box: ALPINE's box in style %d%s (%d)\n", log_stamp(), style,
                    g_view_style ? ", the cockpit's view asks for the other one" : "", g_as_view_lines);
    }
    if (style) g_audi_style = style;
    if (!g_annot_known || memcmp(a, g_audi_annot, sizeof(g_audi_annot)) != 0) {
        memcpy(g_audi_annot, a, sizeof(g_audi_annot));
        g_annot_known = 1;
        if (g_annot_lines < 200) {
            g_annot_lines++;
            fprintf(stderr, "%s box: Audi's annotation now", log_stamp());
            for (k = 0; k < 24; k++) fprintf(stderr, " %02x", a[k]);
            fprintf(stderr, ", style %d (%d)\n", style, g_annot_lines);
        }
    }
    if (!style) return;
    if (!g_cmp_logged[style == 3]) {
        /* bytes 3 and 4 count Audi's frames; the rest should be ours */
        g_cmp_logged[style == 3] = 1;
        ours = g_blobs[style == 3];
        n = g_blob_ns[style == 3];
        fprintf(stderr, "box: style %d, Audi's annotation:", style);
        for (k = 0; k < BOX_ANNOT_HEAD; k++) fprintf(stderr, " %02x", a[k]);
        fprintf(stderr, "\nbox: style %d, ours:               ", style);
        for (k = 0; k < BOX_ANNOT_HEAD && k < n; k++) fprintf(stderr, " %02x", ours[k]);
        fprintf(stderr, "\n");
    }
    /* Audi's frame numbers other than ours (15/16 on some starts): logged;
     * ours stay, the mirror gets ours as well */
    ours = g_blobs[style == 3];
    n = g_blob_ns[style == 3];
    for (d = 0, k = 5; k < BOX_ANNOT_HEAD && k < n; k++)
        if (a[k] != ours[k]) { d = k; break; }
    if (d && g_as) {
        /* the Asian firmware: ours is the navigation's own in this style, whatever it says now */
        memcpy(g_blobs[style == 3], a, BOX_ANNOT_HEAD);
        g_blob_ns[style == 3] = BOX_ANNOT_HEAD;
        if (g_other_annot_lines < 50) {
            g_other_annot_lines++;
            fprintf(stderr, "%s box: style %d: the navigation's annotation differs from ours from byte %d on: ours is"
                    " a copy of it now (%d)\n", log_stamp(), style, d, g_other_annot_lines);
        }
    } else if (d && memcmp(a + 5, g_other_seen[style == 3], sizeof(g_other_seen[0])) != 0) {
        memcpy(g_other_seen[style == 3], a + 5, sizeof(g_other_seen[0]));
        if (g_other_annot_lines < 50) {
            g_other_annot_lines++;
            fprintf(stderr, "%s box: style %d: Audi's annotation differs from ours from byte %d on (frames",
                    log_stamp(), style, d);
            for (k = 14; k < 22; k++) fprintf(stderr, " %02x", a[k]);
            fprintf(stderr, " ..): ours stays, the mirror gets ours (%d)\n", g_other_annot_lines);
        }
    }
    note_audi_bounds(style);
    set_style(style);
}

/* Our picture has no visible pixel (blank between two turns): logged when that changes. */
static void note_empty(const unsigned char *rgba, int w, int h) {
    int i, n = w * h, empty = 1;
    for (i = 0; i < n; i++)
        if (rgba[(size_t)i * 4 + 3]) { empty = 0; break; }
    if (empty == g_empty_pic) return;
    g_empty_pic = empty;
    if (g_empty_lines < 200) {
        g_empty_lines++;
        fprintf(stderr, "%s box: our picture is %s (%d)\n", log_stamp(),
                empty ? "empty (no visible pixel)" : "drawn", g_empty_lines);
    }
}

/* AS: the style our picture is in. The cockpit's view as the Java side hands it on, as soon as it comes; ALPINE's
 * annotation only while no view was told (ALPINE follows the view 1 to 2 s late). */
static void as_layout(void) {
    int style = g_view_style ? g_view_style : g_audi_style == 3 ? 3 : 1;
    if (style == g_lay.style) return;
    box_layout_as_style(style, &g_lay);
    g_dump_ours = 1;            /* once a style (an existing file is kept) */
    if (g_as_style_lines < 200) {
        g_as_style_lines++;
        fprintf(stderr, "%s box: our picture in style %d at x %d, y %d (%s) (%d)\n", log_stamp(), g_lay.style,
                g_lay.pic_x, g_lay.pic_y, g_view_style ? "the cockpit's view" : "ALPINE's annotation",
                g_as_style_lines);
    }
}

void box_output_set_view(int value) {
    int style = value == 1 || value == 2 ? 1 : value == 3 || value == 4 ? 3 : 0;
    if (value == g_view_value) return;
    g_view_value = value;
    g_view_style = style;
    g_view_at = now_s();
    if (g_view_lines < 200) {
        g_view_lines++;
        fprintf(stderr, "%s box: the cockpit's view: setKomoViewStyle(%d), %s%s (%d)\n", log_stamp(), value,
                style == 3 ? "small (style 3)" : style == 1 ? "large (style 1)" : "no box style",
                !g_as ? ", Audi's annotation decides" : g_showing ? ", our picture follows now" : "", g_view_lines);
    }
    /* the renderer may not draw for a long time (a slow car, a standing one): the last picture, in the new style */
    if (g_as && g_win && g_showing && g_last_pic.rgba) {
        as_layout();
        post(fill_picture, &g_last_pic);
    }
}

void box_output_post_picture(const unsigned char *rgba, int w, int h) {
    picture_t p;
    if (!g_win) return;
    note_empty(rgba, w, h);
    box_output_poll();
    if (!g_showing) {
        g_showing = 1;
        g_show_since = now_s();
        g_last_check = 0.0;
        g_confirmed = 0;
    }
    /* Audi keeps drawing its window while ours is shown: twice a second it is
     * read, so a switch of the cockpit view changes our style at once */
    if (g_audi && g_pp && now_s() - g_last_peek >= 0.5) {
        g_last_peek = now_s();
        if (screen_read_window(g_audi, g_pbuf, 0, NULL, 0) == 0) note_audi();
    }
    if (g_as) as_layout();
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
            note_audi();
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
