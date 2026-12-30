/*
 * multitouch - more than one finger for CarPlay on the MMI screen of an Audi
 * MH2p (two-finger zoom, rotate and tilt in the map apps). LD_PRELOAD into
 * dio_manager next to the other hooks of this fork; nothing of them is needed
 * and nothing of them is touched. Built by src/multitouch/build.sh.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. The touch screen, the HMI and dio_manager all pass every finger on
 * (hidcontroller -> TouchSmartphoneIntegrationHandlerD5 -> TMTouchscreenVBListener
 * -> DSICarplay.postMultiTouchEvent -> dio_manager). The one place that cuts
 * them down to one is dio_manager's setting screen.fingers, 1 in
 * /etc/eso/production/dio_manager.json of an A6 on P2711 ("it seems that
 * currently multitouch feature is not supported by Apple", 2019). It decides
 * both the HID descriptor the iPhone is told (62 bytes, one finger) and the
 * size of every touch report. CarPlay itself knows multi-finger gestures in
 * map apps since iOS 26.
 *
 * Raising that setting is not enough: libairplay's own form for several
 * fingers has one touch bit, X and Y per finger and no number of the finger,
 * and the iPhone then takes both places for one finger that jumps (A6,
 * 23.12.2026: no zoom, the map jumps). So the hook takes over the two
 * functions libairplay exports and dio_manager calls across the import table
 * (no offsets):
 *   HIDMultiTouchScreenCreateDescriptor(&desc, &len, {u16 xmax, u16 ymax, u32 fingers})
 *     -> a descriptor of our own with a Transducer Index per finger
 *        (117 bytes for two fingers)
 *   HIDMultiTouchScreenFillReport(&buf, &len, events, count, max, release)
 *     -> the report in that form, 6 bytes per finger, every finger kept in
 *        its place while it is down (mt_core.c)
 * Zoom with two fingers ran that way in an A6 C8 on P2711 on 23.12.2026.
 *
 * The installer puts the library in for carplay_multitouch=1 and the
 * dio_manager wrapper loads it; loaded means on. Off again without the card:
 *   /tmp/multitouch_off                              until the unit restarts
 *   /mnt/app/eso/bin/apps/cluster/multitouch_off     for good (the wrapper
 *                                                    then does not load it)
 * The first is read when dio_manager builds the descriptor, once per
 * connection of the iPhone. Then, and when what the unit asks for does not
 * look like the structure above, both functions are passed through untouched.
 *
 * /tmp/multitouch.log: one line per connection and the first LOG_CHANGES
 * changes of the number of fingers; with the mod's diag mode every change and
 * the first reports with two fingers in full. multitouch-sessions.log in the ModKit
 * log folder (it reaches the card): per connection what the iPhone was told,
 * the first time two fingers were down, and the counts at the end.
 *
 * Known from the binaries of P2711 only (libairplay 320.17.1, 1024092 bytes;
 * dio_manager 954244 bytes): the layout of the two structures above.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "mt_core.h"

#define HOOK_BUILD   "2026-12-25 multitouch2"
#define OFF_TMP      "/tmp/multitouch_off"
#define DIAG_MARKER  "/mnt/app/eso/bin/apps/cluster/diag_mode"
#define LOG_PATH     "/tmp/multitouch.log"
#define LOG_LIMIT    (256 * 1024)
#ifndef SESSION_LOG                     /* survives the restart that empties /tmp, and reaches the card */
#define SESSION_LOG  "/mnt/ota/modkit/Logs/multitouch-sessions.log"
#endif
#define SESSION_LIMIT (64 * 1024)
#define LOG_CHANGES  40                 /* changes of the number of fingers written per connection */
#define HEX_REPORTS  6                  /* diag mode: reports with two fingers down written out in full */
#define FINGERS      2                  /* what the MMI screen was seen to hand over */
#define ERR_UNKNOWN  (-6700)
#define ERR_NO_MEM   (-6728)

#define EXPORT __attribute__((visibility("default")))

struct desc_params {                    /* what dio_manager passes, P2711 */
    uint16_t x_max;
    uint16_t y_max;
    uint32_t fingers;
};

typedef int32_t (*create_fn)(uint8_t **, size_t *, const void *);
typedef int32_t (*fill_fn)(uint8_t **, size_t *, const void *, size_t, size_t, unsigned char);

static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;
static int g_on;                        /* the iPhone was told our descriptor */
static int g_diag;
static struct mt_state g_state;
static int g_down = -1;                 /* fingers down after the last report, for the log */
static int g_in = -1;                   /* touches the unit handed over last, for the log */
static int g_changes_left;
static int g_hex_left;
static int g_first_fill = 1;
static unsigned long g_reports;         /* of this connection, ours only */
static unsigned long g_two;             /* times two fingers went down in this connection */

/* ---------------------------------------------------------------- logging */

static pthread_mutex_t g_log_mtx = PTHREAD_MUTEX_INITIALIZER;
static long g_logged;

static void plog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void plog(const char *fmt, ...) {
    FILE *f;
    va_list va;
    struct timespec ts;
    pthread_mutex_lock(&g_log_mtx);
    if (g_logged < LOG_LIMIT && (f = fopen(LOG_PATH, "a")) != NULL) {
        clock_gettime(CLOCK_MONOTONIC, &ts);
        g_logged += fprintf(f, "[%5ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
        va_start(va, fmt);
        g_logged += vfprintf(f, fmt, va);
        va_end(va);
        g_logged += fprintf(f, "\n");
        fclose(f);
    }
    pthread_mutex_unlock(&g_log_mtx);
}

static void plog_hex(const char *what, const uint8_t *p, size_t n) {
    char buf[2 * 400 + 1];
    size_t i;
    if (n > 400) n = 400;
    for (i = 0; i < n; i++) sprintf(buf + 2 * i, "%02x", p[i]);
    buf[2 * n] = 0;
    plog("%s (%lu bytes): %s", what, (unsigned long)n, buf);
}

/* One line per event of a connection in the ModKit log folder, capped at
 * SESSION_LIMIT (older lines move to .old). */
static void slog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void slog(const char *fmt, ...) {
    struct stat st;
    struct timespec ts;
    va_list va;
    FILE *f;
    if (stat(SESSION_LOG, &st) == 0 && st.st_size > SESSION_LIMIT) rename(SESSION_LOG, SESSION_LOG ".old");
    f = fopen(SESSION_LOG, "a");
    if (f == NULL) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(f, "%6ld s  ", (long)ts.tv_sec);
    va_start(va, fmt);
    vfprintf(f, fmt, va);
    va_end(va);
    fputc('\n', f);
    fclose(f);
}

/* The counts of the connection that ends here, if it was ours. */
static void session_end(void) {
    unsigned long reports, two;
    int on;
    pthread_mutex_lock(&g_mtx);
    on = g_on;
    reports = g_reports;
    two = g_two;
    g_on = 0;
    pthread_mutex_unlock(&g_mtx);
    if (on) slog("end of the connection: %lu touch reports, two fingers down %lu time(s)", reports, two);
}

static int there(const char *path) {
    FILE *f = fopen(path, "r");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

/* Does this look like the structure of P2711? The coordinates go into the
 * descriptor as a signed 16-bit maximum. */
static int plausible(const struct desc_params *in) {
    return in->fingers >= 1 && in->fingers <= 10 &&
           in->x_max >= 64 && in->x_max <= 0x7fff &&
           in->y_max >= 64 && in->y_max <= 0x7fff;
}

/* ------------------------------------------------------------- descriptor */

EXPORT int32_t HIDMultiTouchScreenCreateDescriptor(uint8_t **out_desc, size_t *out_len, const void *params) {
    static create_fn real;
    const struct desc_params *in = params;
    uint8_t tmp[MT_APPLE_DESC_MAX];
    const char *why = NULL;
    uint8_t *p = NULL;
    size_t n = 0;
    int32_t rc;

    if (real == NULL) real = (create_fn)dlsym(RTLD_NEXT, "HIDMultiTouchScreenCreateDescriptor");
    if (real == NULL) {
        plog("descriptor: libairplay's function not found, nothing done");
        return ERR_UNKNOWN;
    }
    if (out_desc == NULL || out_len == NULL || in == NULL) return real(out_desc, out_len, params);

    if (there(OFF_TMP)) why = OFF_TMP " is there";
    else if (!plausible(in)) why = "what the unit asks for does not look like the known structure";
    else {
        n = mt_apple_descriptor(tmp, sizeof tmp, FINGERS, in->x_max, in->y_max);
        p = n ? malloc(n) : NULL;       /* dio_manager frees it, as it does libairplay's */
        if (p == NULL) why = "the descriptor could not be built";
    }

    session_end();                      /* a second descriptor in one process: the one before is over */
    pthread_mutex_lock(&g_mtx);
    g_on = why == NULL;
    g_reports = g_two = 0;
    g_diag = there(DIAG_MARKER);
    mt_init(&g_state, FINGERS);
    g_down = g_in = -1;
    g_changes_left = LOG_CHANGES;
    g_hex_left = HEX_REPORTS;
    g_first_fill = 1;
    pthread_mutex_unlock(&g_mtx);

    if (why != NULL) {
        rc = real(out_desc, out_len, params);
        plog("descriptor: passed on unchanged, %s (the unit asks for %lu finger(s), %ux%u, rc=%ld, %lu bytes)",
             why, (unsigned long)in->fingers, in->x_max, in->y_max, (long)rc,
             rc == 0 ? (unsigned long)*out_len : 0UL);
        slog("build %s: touch left as the unit has it, %s (it asks for %lu finger(s), %ux%u)",
             HOOK_BUILD, why, (unsigned long)in->fingers, in->x_max, in->y_max);
        return rc;
    }
    memcpy(p, tmp, n);
    *out_desc = p;
    *out_len = n;
    plog("descriptor: %d fingers with a number each, %lu bytes (the unit asked for %lu, %ux%u)%s",
         FINGERS, (unsigned long)n, (unsigned long)in->fingers, in->x_max, in->y_max,
         g_diag ? ", diag mode" : "");
    if (g_diag) plog_hex("descriptor", p, n);
    slog("build %s: the iPhone is told %d fingers with a number each (the unit asks for %lu, %ux%u)",
         HOOK_BUILD, FINGERS, (unsigned long)in->fingers, in->x_max, in->y_max);
    return 0;
}

/* ----------------------------------------------------------------- report */

EXPORT int32_t HIDMultiTouchScreenFillReport(uint8_t **out_buf, size_t *out_len, const void *events,
                                             size_t count, size_t max_fingers, unsigned char release) {
    static fill_fn real;
    const struct mt_event *ev = events;
    struct mt_event slots[MT_MAX_FINGERS];
    int on, down, hex = 0, first_two = 0;
    uint8_t *p;

    if (real == NULL) real = (fill_fn)dlsym(RTLD_NEXT, "HIDMultiTouchScreenFillReport");
    if (real == NULL) return ERR_UNKNOWN;

    pthread_mutex_lock(&g_mtx);
    on = g_on;
    if (g_first_fill) {
        g_first_fill = 0;
        plog("report: first one, the unit hands over %lu touch(es), its own limit is %lu, multitouch %s",
             (unsigned long)count, (unsigned long)max_fingers, on ? "on" : "off");
    }
    if (!on || out_buf == NULL || out_len == NULL || (ev == NULL && count != 0)) {
        pthread_mutex_unlock(&g_mtx);
        return real(out_buf, out_len, events, count, max_fingers, release);
    }

    down = mt_track(&g_state, ev, count, release != 0, slots);
    g_reports++;
    if (down >= 2 && g_down < 2) first_two = ++g_two == 1;
    if (down != g_down || (int)count != g_in) {
        if (g_diag || g_changes_left > 0) {
            plog("report: %lu touch(es) from the unit -> %d finger(s) down%s; places %d/%d:%d %d/%d:%d",
                 (unsigned long)count, down, release ? " (release)" : "",
                 slots[0].x, slots[0].y, slots[0].touch, slots[1].x, slots[1].y, slots[1].touch);
            if (!g_diag && --g_changes_left == 0)
                plog("report: further changes of this connection are not written (diag mode writes all)");
        }
        g_down = down;
        g_in = (int)count;
    }
    if (g_diag && down >= 2 && g_hex_left > 0) {
        g_hex_left--;
        hex = 1;
    }
    pthread_mutex_unlock(&g_mtx);
    if (first_two) slog("two fingers down for the first time in this connection");

    p = calloc((size_t)FINGERS * MT_APPLE_BYTES, 1);    /* freed by the caller's side, as libairplay's */
    if (p == NULL) return ERR_NO_MEM;
    mt_apple_report(p, slots, FINGERS);
    *out_buf = p;
    *out_len = (size_t)FINGERS * MT_APPLE_BYTES;
    if (hex) plog_hex("report", p, *out_len);
    return 0;
}

__attribute__((constructor)) static void loaded(void) {
    plog("multitouch.so loaded, build %s", HOOK_BUILD);
}

/* dio_manager ends with the connection of the iPhone. */
__attribute__((destructor)) static void unloaded(void) {
    session_end();
}
