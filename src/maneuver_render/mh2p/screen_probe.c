/*
 * screen_probe - read-only look at the MH2p's Screen state, for the turn
 * animation (stage 2b). Changes nothing: it opens a display manager context
 * (as the cluster daemon does for its screen capture), lists the displays and
 * every window with its ID string, size, position and owner, and saves the
 * content of the windows with a chosen ID (default "20", Audi's turn box) and
 * of the displays as PPM pictures, with the first and last rows as hex in the
 * log (where the LVDS annotation of the box is expected).
 *
 *   screen_probe [--id=20] [--out=/tmp] [--no-pictures] [--events=SECONDS] [--prefix=probe]
 *
 * --events (stage 2e): the context's window list is empty on the unit, but the
 * display manager (which uses the same kind of context) learns about every
 * window through events. With --events the probe also reads the context's
 * events for that many seconds, lists every window an event names (ID string,
 * size, owner) and saves the content of those with the chosen ID, to see
 * whether another window "20" (Audi's, while ours is shown) can be read.
 * Pictures are written in R, G, B order.
 *
 * --wm opens a window manager context instead of a display manager context
 * (the kind that lists every window), to find Audi's window "20" and read it.
 *
 * --small (head-up display probe): pictures of every window and display of at
 * most 900x400 pixels, whatever its ID (the box, a head-up display picture),
 * and of none larger (no MMI screen, no whole cockpit). With --events each
 * window also gets the number of "posted" events it had: the windows that are
 * being drawn.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "screen_min.h"

static const char *g_out = "/tmp";
static const char *g_prefix = "probe";
static int g_small = 0;
static int g_posts[64];

/* the picture rule: the chosen ID, or with --small any of at most 900x400 */
static int wanted(const char *id, const char *want, int w, int h) {
    if (w <= 0 || h <= 0) return 0;
    if (g_small) return w <= 900 && h <= 400;
    return !strcmp(id, want);
}

static void hex_rows(const unsigned char *p, int stride, int w, int h, const char *what) {
    int rows[6], n = 0, i, x;
    rows[n++] = 0; rows[n++] = 1; rows[n++] = 2; rows[n++] = 3;
    if (h > 4) rows[n++] = h - 2;
    if (h > 5) rows[n++] = h - 1;
    for (i = 0; i < n; i++) {
        const unsigned char *r = p + (size_t)rows[i] * stride;
        int nz = 0;
        for (x = 0; x < w * 4; x++) if (r[x]) nz++;
        printf("  %s row %d (%d non-zero bytes of %d):", what, rows[i], nz, w * 4);
        for (x = 0; x < 48 && x < w * 4; x++) printf(" %02x", r[x]);
        printf("\n");
    }
}

static int save(screen_context_t ctx, void *obj, int is_window, int w, int h, const char *name) {
    screen_pixmap_t pix = NULL;
    screen_buffer_t buf = NULL;
    void *ptr = NULL;
    int stride = 0, fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_READ | SCREEN_USAGE_WRITE;
    int size[2], rc, y, x;
    char path[256];
    FILE *f;

    size[0] = w; size[1] = h;
    if (screen_create_pixmap(&pix, ctx) != 0) { printf("  %s: create_pixmap errno=%d\n", name, errno); return -1; }
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, size);
    if (screen_create_pixmap_buffer(pix) != 0) {
        printf("  %s: create_pixmap_buffer errno=%d\n", name, errno);
        screen_destroy_pixmap(pix);
        return -1;
    }
    screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf);
    screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, &ptr);
    screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride);
    rc = is_window ? screen_read_window((screen_window_t)obj, buf, 0, NULL, 0)
                   : screen_read_display((screen_display_t)obj, buf, 0, NULL, 0);
    if (rc != 0 || !ptr) {
        printf("  %s: read failed rc=%d errno=%d\n", name, rc, errno);
        screen_destroy_pixmap(pix);
        return -1;
    }
    hex_rows((const unsigned char *)ptr, stride, w, h, name);
    snprintf(path, sizeof(path), "%s/%s.ppm", g_out, name);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (y = 0; y < h; y++) {
            const unsigned char *r = (const unsigned char *)ptr + (size_t)y * stride;
            for (x = 0; x < w; x++) { unsigned char c[3]; c[0] = r[x * 4 + 2]; c[1] = r[x * 4 + 1]; c[2] = r[x * 4]; fwrite(c, 1, 3, f); }
        }
        fclose(f);
        printf("  %s: saved %s (%dx%d, stride %d)\n", name, path, w, h, stride);
    }
    screen_destroy_pixmap(pix);
    return 0;
}

static void print_window(screen_window_t win, const char *tag, int i) {
    char id[64] = "";
    int sz[2] = {0, 0}, bsz[2] = {0, 0}, pos[2] = {0, 0}, z = 0, vis = -1, fmt = -1, pid = -1, did = -1;
    screen_display_t d = NULL;
    screen_get_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, sizeof(id) - 1, id);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_SIZE, sz);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, bsz);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &z);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_VISIBLE, &vis);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_get_window_property_iv(win, SCREEN_PROPERTY_OWNER_PID, &pid);
    if (screen_get_window_property_pv(win, SCREEN_PROPERTY_DISPLAY, (void **)&d) == 0 && d)
        screen_get_display_property_iv(d, SCREEN_PROPERTY_ID, &did);
    printf("  %s[%d] %p id=\"%s\" display=%d size=%dx%d buffer=%dx%d pos=%d,%d zorder=%d visible=%d "
           "format=%d pid=%d\n", tag, i, (void *)win, id, did, sz[0], sz[1], bsz[0], bsz[1], pos[0], pos[1],
           z, vis, fmt, pid);
}

/* Reads the context's events for some seconds and collects the windows they name. */
static int collect_windows(screen_context_t ctx, int seconds, screen_window_t *wins, int max) {
    screen_event_t ev = NULL;
    int n = 0, count[20], i, total = 0, rounds = seconds * 10;
    memset(count, 0, sizeof(count));
    if (screen_create_event(&ev) != 0) { printf("events: create_event failed errno=%d\n", errno); return 0; }
    while (rounds-- > 0) {
        int type = -1;
        screen_window_t w = NULL;
        if (screen_get_event(ctx, ev, 100000000ULL) != 0) { printf("events: get_event failed errno=%d\n", errno); break; }
        screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
        if (type == SCREEN_EVENT_NONE) continue;
        total++;
        count[type >= 0 && type < 19 ? type : 19]++;
        if (screen_get_event_property_pv(ev, SCREEN_PROPERTY_WINDOW, (void **)&w) != 0 || !w) continue;
        for (i = 0; i < n && wins[i] != w; i++) { }
        if (i == n && n < max) {
            g_posts[n] = 0;
            wins[n++] = w;
            printf("events: type %d names window %p\n", type, (void *)w);
        }
        if (i < n && i < 64 && type == SCREEN_EVENT_POST) g_posts[i]++;
    }
    screen_destroy_event(ev);
    printf("events: %d in %d s (by type:", total, seconds);
    for (i = 0; i < 20; i++) if (count[i]) printf(" %d=%d", i, count[i]);
    printf("), %d windows\n", n);
    return n;
}

int main(int argc, char **argv) {
    const char *want = "20";
    int pictures = 1, i, n = 0, shot = 0, events = 0, ctype = SCREEN_DISPLAY_MANAGER_CONTEXT;
    screen_context_t ctx = NULL;
    screen_display_t *displays = NULL;
    screen_window_t *windows = NULL;

    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "--id=", 5)) want = argv[i] + 5;
        else if (!strncmp(argv[i], "--out=", 6)) g_out = argv[i] + 6;
        else if (!strcmp(argv[i], "--no-pictures")) pictures = 0;
        else if (!strncmp(argv[i], "--events=", 9)) events = atoi(argv[i] + 9);
        else if (!strncmp(argv[i], "--prefix=", 9)) g_prefix = argv[i] + 9;
        else if (!strcmp(argv[i], "--wm")) ctype = SCREEN_WINDOW_MANAGER_CONTEXT;
        else if (!strcmp(argv[i], "--small")) g_small = 1;
        else {
            fprintf(stderr, "usage: %s [--id=20] [--out=/tmp] [--no-pictures] [--events=SECONDS] [--prefix=probe] [--wm] [--small]\n", argv[0]);
            return 2;
        }
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    if (screen_create_context(&ctx, ctype) != 0) {
        printf("%s context failed errno=%d (%s)\n", ctype == SCREEN_WINDOW_MANAGER_CONTEXT ? "window manager" : "display manager",
               errno, strerror(errno));
        return 1;
    }
    printf("context: %s\n", ctype == SCREEN_WINDOW_MANAGER_CONTEXT ? "window manager" : "display manager");

    if (screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &n) == 0 && n > 0) {
        displays = (screen_display_t *)calloc((size_t)n, sizeof(*displays));
        screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)displays);
        printf("displays: %d\n", n);
        for (i = 0; i < n; i++) {
            int id = -1, sz[2] = { 0, 0 };
            screen_get_display_property_iv(displays[i], SCREEN_PROPERTY_ID, &id);
            screen_get_display_property_iv(displays[i], SCREEN_PROPERTY_SIZE, sz);
            printf("  display[%d] id=%d size=%dx%d\n", i, id, sz[0], sz[1]);
        }
    } else {
        printf("displays: none readable (errno=%d)\n", errno);
    }

    n = 0;
    if (screen_get_context_property_iv(ctx, SCREEN_PROPERTY_WINDOW_COUNT, &n) != 0) {
        printf("windows: count not readable (errno=%d)\n", errno);
        n = 0;
    }
    printf("windows: %d\n", n);
    if (n > 0) {
        windows = (screen_window_t *)calloc((size_t)n, sizeof(*windows));
        screen_get_context_property_pv(ctx, SCREEN_PROPERTY_WINDOWS, (void **)windows);
    }
    for (i = 0; i < n; i++) {
        char id[64] = "";
        int sz[2] = {0, 0}, bsz[2] = {0, 0}, pos[2] = {0, 0}, spos[2] = {0, 0}, ssz[2] = {0, 0};
        int z = 0, vis = -1, fmt = -1, pid = -1, did = -1;
        screen_display_t d = NULL;
        screen_get_window_property_cv(windows[i], SCREEN_PROPERTY_ID_STRING, sizeof(id) - 1, id);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_SIZE, sz);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_BUFFER_SIZE, bsz);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_POSITION, pos);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_SOURCE_POSITION, spos);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_SOURCE_SIZE, ssz);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_ZORDER, &z);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_VISIBLE, &vis);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_FORMAT, &fmt);
        screen_get_window_property_iv(windows[i], SCREEN_PROPERTY_OWNER_PID, &pid);
        if (screen_get_window_property_pv(windows[i], SCREEN_PROPERTY_DISPLAY, (void **)&d) == 0 && d)
            screen_get_display_property_iv(d, SCREEN_PROPERTY_ID, &did);
        printf("  window[%d] id=\"%s\" display=%d size=%dx%d buffer=%dx%d pos=%d,%d source=%d,%d %dx%d "
               "zorder=%d visible=%d format=%d pid=%d\n",
               i, id, did, sz[0], sz[1], bsz[0], bsz[1], pos[0], pos[1], spos[0], spos[1],
               ssz[0], ssz[1], z, vis, fmt, pid);
        if (pictures && wanted(id, want, bsz[0], bsz[1])) {
            char name[48];
            snprintf(name, sizeof(name), "%s_win%s_%d", g_prefix, id[0] ? id : "-", shot++);
            save(ctx, windows[i], 1, bsz[0], bsz[1], name);
        }
    }

    if (events > 0) {
        screen_window_t ew[64];
        int en = collect_windows(ctx, events, ew, 64);
        for (i = 0; i < en; i++) {
            char id[64] = "", name[48];
            int bsz[2] = {0, 0};
            print_window(ew[i], "event-window", i);
            if (i < 64) printf("    posted %d times in %d s\n", g_posts[i], events);
            screen_get_window_property_cv(ew[i], SCREEN_PROPERTY_ID_STRING, sizeof(id) - 1, id);
            screen_get_window_property_iv(ew[i], SCREEN_PROPERTY_BUFFER_SIZE, bsz);
            if (pictures && wanted(id, want, bsz[0], bsz[1])) {
                snprintf(name, sizeof(name), "%s_ewin%s_%d", g_prefix, id[0] ? id : "-", i);
                save(ctx, ew[i], 1, bsz[0], bsz[1], name);
            }
        }
    }

    if (pictures && displays) {
        int count = 0;
        screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &count);
        for (i = 0; i < count; i++) {
            int id = -1, sz[2] = {0, 0};
            char name[48];
            screen_get_display_property_iv(displays[i], SCREEN_PROPERTY_ID, &id);
            screen_get_display_property_iv(displays[i], SCREEN_PROPERTY_SIZE, sz);
            if (sz[0] <= 0 || sz[1] <= 0) continue;
            if (g_small && (sz[0] > 900 || sz[1] > 400)) continue;
            snprintf(name, sizeof(name), "%s_disp%d", g_prefix, id);
            save(ctx, displays[i], 0, sz[0], sz[1], name);
        }
    }
    free(windows);
    free(displays);
    screen_destroy_context(ctx);
    printf("done\n");
    return 0;
}
