/*
 * aa_nav.so: Android Auto in the cockpit, two additions in the receiver gal.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * 1. The cockpit map follows the cockpit view (on by default). The phone
 *    learns the cockpit's insets once, from the service discovery response
 *    (the cluster entry gal_cluster.so adds), so in the small window of the
 *    "Performance" layout (S/RS, dial in the centre) its car and turn card
 *    stayed outside what the cockpit shows. UpdateUiConfigRequest, 0x8009 from
 *    the head unit to the phone on the cockpit's video channel, gives it new
 *    insets during the session: field 1 an AdditionalVideoConfig whose field 2
 *    holds { 1 top, 2 bottom, 3 left, 4 right } in stream pixels (the layout
 *    of the cluster entry). Tried on an A6 C8 with a Pixel 7 at protocol 1.3
 *    (navprobe3, 2026-12-07): the phone answered each one with 0x800a and laid
 *    its cockpit map out again without a reconnect. A watcher thread reads
 *    /tmp/altscreen_view ("large"/"small") and /tmp/altscreen_skin ("offset
 *    tube name"), which KombiMapGuard writes for the CarPlay hook, and sends
 *    the insets of the view when they differ from what the phone has. Each
 *    view gets the area CarPlay uses in it (altscreen.so's defaults, or the
 *    map_area_* values the installer wrote to altscreen.conf), turned into
 *    insets of the 1920x1080 stream whose rows 179..900 the cockpit shows,
 *    with the top inset 100 in every view (where Google's turn card sits in
 *    the top right corner, A6): large map 500,155 940x410 -> top 100 bottom
 *    336 left 500 right 480; big gauges 624,158 672x400 -> 100 343 624 624;
 *    Performance large 500,155 940x380 -> 100 366 500 480; Performance small
 *    54,155 480x370 (x moved by 596 minus the skin's offset, as altscreen.so
 *    does) -> 100 376 54 1386.
 *    Performance large while Audi's box is not over the phone's map
 *    (/tmp/aa_map_free, written by TurnBoxSetting for the cockpit menu's
 *    "Phone Only" and for no box at all): CarPlay's fifth area sport_wide,
 *    500,155 1220x350 -> 100 396 500 200, so Google's turn card sits in the
 *    top right corner, where that layout shows only the speed further down
 *    (aanav6, as sportbreit gave CarPlay on 2026-12-12).
 *    With another stream size every view keeps the connection's insets.
 *    Audi Only (field 5 on, aanav8): Google's turn card is gone, so the top
 *    inset 100 is not needed; the A6 C8 (P2711, Performance, Pixel 7,
 *    2026-12-15, by hand through aa_nav.conf) showed the car well above the
 *    middle with it, where Beta 6 (the connection's 315/360) had it lower.
 *    So with Audi Only every view gets the area's own top (y+179) and bottom
 *    (334/366 in the large Performance view, the owner's pick of that day);
 *    Google's arrival line stays at the bottom of the map (aanav9). aanav8
 *    pushed it out by default (top 100, bottom 120, so the line went below
 *    row 900): without a route the car sat as with 334/366, but with a route
 *    Google puts the car near the bottom of its area, and the tester saw it
 *    at the lower edge of the cockpit (2026-12-15). That stays as a choice:
 *    cluster/aa_arrival_line_off (installer, aa_arrival_line=0).
 *    Pacing (aanav7, after an A6 C8 on P2711 froze Android Auto on both
 *    screens on 2026-12-15: a menu change that moved the insets and switched
 *    field 5 in one 0x8009 got no 0x800a, and the connection ended ~19 s
 *    later; a 0x8009 0.5 s after the connection left the map off-centre):
 *    a change goes out only when it has held for 1.5 s, the first one 3 s
 *    after the phone (re)starts the cockpit stream at the earliest, never
 *    while the last one is unanswered (2 s: logged; 6 s: given up, the next
 *    goes out), and a change of field 5 and the insets goes out as two:
 *    field 5 with the old insets first, the insets after the answer. The
 *    phone's messages on its video channels are counted, and for 30 s after
 *    each 0x8009 a pause of 3 s on one of them is logged.
 *    aa_nav.conf next to the library may set large=, small=, sport_large=,
 *    sport_small=, sport_wide= (t,b,l,r), which win. The file cluster/aa_insets_off
 *    switches this part off.
 *
 * 2. Android Auto's arrival time (the file cluster/aa_arrival switches it on;
 *    the installer writes it unless aa_arrival=0). The receiver (Audi's build of 2017) asks as protocol
 *    1.3; the phone then sends the legacy turn messages 0x8004/0x8005, which
 *    have no arrival. Asked as 1.7 (4.3 since aanav5, see 3), the phone
 *    sends 0x8006/0x8007 instead
 *    (A6, Pixel 7, navprobe3 to navprobe7): 0x8007 carries the destination's
 *    arrival and remaining seconds. The old receiver does not know these, and
 *    its error (-253) ended the connection, so with the switch:
 *    - the version request goes out as 4.3 (Controller::sendVersionRequest,
 *      through MessageRouter::queueOutgoingUnencrypted);
 *    - 0x8007 is taken here: the step's distance goes to the receiver as a
 *      legacy 0x8005, the first destination's arrival to /tmp/aa_eta, which
 *      HudTurnFeed (komo25 and later) shows in the box. Standing, the phone
 *      sends a new arrival only about once a minute, and HudTurnFeed takes a
 *      file unchanged for 15 s as gone, so the watcher writes it again every
 *      5 s while the connection is up and the last arrival is at most two
 *      minutes old (aanav3); a new connection or guidance ending stops that;
 *    - 0x8006 is taken here: its first step goes on as a legacy 0x8004 (road,
 *      event and side from the modern manoeuvre type, roundabout exit number
 *      and angle; no picture, the receiver needs only the road);
 *    - 0x8003 REROUTING (3) goes on as ACTIVE;
 *    - no error of the navigation endpoint is passed up.
 *    Parked, the phone sent "0" as the step distance at 1.7; whether metres
 *    come while driving is open (2026-12-08). Without the switch the
 *    navigation channel passes through untouched.
 *
 * 3. Google's turn card on the cockpit map. open-android-auto (AA 17.3,
 *    static analysis) has AdditionalVideoConfig field 5 hidden_ui_elements,
 *    "HU-provided UI features the phone should not duplicate", value 5
 *    NAVIGATION_TURN_DATA_AVAILABLE -> hasClusterTurnCard, honoured only when
 *    the car asked as GAL 4.3 or later. On the A6 with a Pixel 7 (aanav4,
 *    2026-12-08): asked as 1.7 nothing happened; asked as 4.3 the card went,
 *    and came back without field 5, both without a new connection (parked,
 *    after the phone's next navigation update). So since aanav5 aa_arrival
 *    asks as 4.3 (the translation of part 2 is the same from 1.6 on; the
 *    arrival came as at 1.7). Field 5 goes into every 0x8009, and one is sent
 *    at once, while /tmp/aa_turncard_hidden is there (TurnBoxSetting writes it
 *    for the cockpit menu's "Audi Only", komo28) or cluster/aa_hide_turncard
 *    (by hand). cluster/aa_version ("major.minor", trial) sets the version
 *    the request asks for, with or without aa_arrival.
 *
 * How it hooks: preloaded into gal after gal_cluster.so by the gal wrapper.
 * It defines MessageRouter::routeMessage (from the phone), ::queueOutgoing
 * (to the phone), ::queueOutgoingUnencrypted (version request) and
 * NavigationStatusEndpoint::routeMessage. gal_cluster.so defines the first
 * two as well and finds their originals with dlsym(RTLD_NEXT), which is this
 * library; this one finds libautoreceiver.so's the same way. Everything goes
 * on unchanged unless said above. Built from the measuring library
 * src/aa_navprobe (navprobe1 to navprobe7), without its message dumps.
 *
 * Log: /tmp/aa_nav.log (256 KB, then started anew), which the Persist script
 * copies to the ModKit log folder as aa-nav.log.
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
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define VERSION "aanav13"
#ifndef DIR_CLUSTER
#define DIR_CLUSTER "/mnt/app/eso/bin/apps/cluster/"
#endif
#ifndef DIR_TMP
#define DIR_TMP "/tmp/"
#endif
#define LOG_PATH        DIR_TMP "aa_nav.log"
#define ETA_FILE        DIR_TMP "aa_eta"
#define VIEW_PATH       DIR_TMP "altscreen_view"
#define SKIN_PATH       DIR_TMP "altscreen_skin"
#define ARRIVAL_SWITCH  DIR_CLUSTER "aa_arrival"
#define INSETS_OFF      DIR_CLUSTER "aa_insets_off"
#define CONF_PATH       DIR_CLUSTER "aa_nav.conf"
#define HIDE_SWITCH     DIR_CLUSTER "aa_hide_turncard"  /* by hand: hidden_ui_elements 5 in 0x8009 */
#define HIDE_MENU       DIR_TMP "aa_turncard_hidden"    /* the cockpit menu's "Audi Only" (TurnBoxSetting) */
#define MAP_FREE        DIR_TMP "aa_map_free"           /* no Audi box over the phone's map (TurnBoxSetting) */
#define LINE_OFF_FILE   DIR_CLUSTER "aa_arrival_line_off" /* aa_arrival_line=0: Google's arrival line pushed out with Audi Only */
#define THEME_KEEP      DIR_CLUSTER "aa_theme_keep"     /* by hand: leave the cockpit entry's ui_theme as it is (aanav11) */
#define ACK_GATE        DIR_CLUSTER "aa_ack_gate"       /* by hand: acknowledge each cockpit picture once (aanav12; off since aanav13) */
#define ACK_LOG_MS      60000   /* aanav12: the cockpit channel's acknowledgement count logged this often */
#define ARRIVAL_MAJOR   4       /* with aa_arrival the version request goes out as 4.3 (aanav5) */
#define ARRIVAL_MINOR   3
#define VERSION_FILE    DIR_CLUSTER "aa_version"        /* trial: "major.minor" for the version request */
#define ALT_CONF_TMP    DIR_TMP "altscreen.conf"        /* CarPlay's view areas, as altscreen.so reads them */
#define ALT_CONF        DIR_CLUSTER "altscreen.conf"
#define COCKPIT_W       1920
#define COCKPIT_H       720
#define STREAM_W        1920
#define STREAM_H        1080
#define STREAM_TOP      179     /* the stream row the cockpit's first row shows (rows 179..900) */
#define AREA_TOP_INSET  100     /* the top inset in every view, see area_insets() */
#define LINE_OFF_BOTTOM 120     /* Audi Only: the bottom inset that puts Google's arrival line below row 900 */
#define ETA_REFRESH_MS  5000    /* aa_eta written again this often ... */
#define ETA_KEEP_MS     120000  /* ... while the phone's last arrival is no older than this */
#define LOG_LIMIT       (256 * 1024)
#define MSG_MAX         262144
#define IDLE_MS         3000    /* no message for this long: no connection, nothing is sent */
#define SETTLE_MS       1500    /* a new view (or menu choice) must hold this long before it goes out */
#define START_MS        3000    /* no 0x8009 earlier than this after the phone (re)starts the cockpit stream */
#define ANSWER_MS       2000    /* no 0x800a this long after a 0x8009: logged */
#define GIVEUP_MS       6000    /* ... and after this long the next change goes out anyway */
#define WATCH_MS        30000   /* video pauses logged for this long after a 0x8009 */
#define PAUSE_MS        3000    /* nothing on a video channel this long: a pause */
#define TRACE_MS        8000    /* aanav10: every message on the video channels this long after a 0x8009 */
#define TRACE_LINES     40      /* ... control messages one line each, at most this many per window */
#define TRACE_SLOTS     48      /* ... counted per channel, direction and type */

#define SYM_NAV_ROUTE   "_ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE"
#define SYM_ROUTE       "_ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE"
#define SYM_QUEUE       "_ZN13MessageRouter13queueOutgoingEhPvj"
#define SYM_QUEUE_PLAIN "_ZN13MessageRouter24queueOutgoingUnencryptedEhPvj"

typedef int (*nav_route_fn)(void *self, unsigned char ch, unsigned short type, void *buf);
typedef int (*route_fn)(void *self, unsigned char ch, void *buf);
typedef void (*queue_fn)(void *self, unsigned char ch, void *data, unsigned int len);

static nav_route_fn real_nav_route;
static route_fn real_route;
static queue_fn real_queue;
static queue_fn real_queue_plain;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static long t0;
static void *router;                /* the MessageRouter of the running connection */
static long last_activity;          /* now_ms() of the last message either way */
static int cluster_ch = -1;         /* the sink with display type 1 (cluster) */
static int modern;                  /* this connection's version request went out as 1.6 or later */

/* the views: 0 large map, 1 big gauges, 2 Performance large, 3 Performance small,
 * 4 Performance large without Audi's box over the map (MAP_FREE) */
enum { V_LARGE, V_SMALL, V_SPORT_LARGE, V_SPORT_SMALL, V_SPORT_WIDE, N_VIEWS };
static const char *view_name[N_VIEWS] = { "large map", "big gauges", "Performance, large", "Performance, small",
                                          "Performance, large, no Audi box over the map (wide)" };
static unsigned long sd_insets[4] = { 315, 360, 680, 680 }; /* the connection's cluster entry */
static int sd_insets_field = 2;
static int sd_insets_seen;
static long sd_codec = -1;          /* the cockpit sink's codec_resolution, 3 = 1920x1080 */
static int skin_sport, skin_off;    /* from /tmp/altscreen_skin */
static unsigned long have[4];       /* what the phone has now */
static int have_hide;               /* it was told the car shows the turn (aa_hide_turncard) */
static int session_hide;            /* aanav11: field 5 as the connection set it, kept for the whole session */
static int sd_theme = -1;           /* aanav11: the cockpit entry's ui_theme after the connection, -1 none */
static int menu_hide_said = -1;     /* aanav11: the menu's wish that differs from the session, logged once */
/* aanav12: pictures from the phone and acknowledgements to it on the cockpit channel (ck_*), see ack_gate() */
static unsigned long ck_frames, ck_acked, ck_passed, ck_dropped;
static long ck_logged;
static int ck_all;                  /* the gate open (every acknowledgement passes): without aa_ack_gate, read at the connection */
static int cluster_on;              /* the phone started the cockpit stream */
static int last_view = -1;
static unsigned long confirm[4];    /* what was sent last, for the 0x800a answer */
static int awaiting;
static long sent_at;                /* now_ms() of the last 0x8009 */
static int late_noted;              /* its missing answer logged */
static long stream_at;              /* now_ms() of the phone's last 0x8001 on the cockpit channel */
static int pend_view = -1;          /* the change waiting to hold SETTLE_MS: view, insets, field 5 */
static unsigned long pend[4];
static int pend_hide;
static long pend_since;

enum { K_UNKNOWN, K_MEDIA, K_NAV, K_OTHER, K_VIDEO };
static unsigned char kind[256];
static unsigned long rx[256];       /* messages from the phone per channel (video channels only) */
static long rx_at[256];             /* now_ms() of the last one */
static unsigned char paused[256];   /* a pause on this video channel was logged */
static unsigned long rx_mark[256];  /* rx[] at the last 0x8009 */
/* aanav10: the video channels' traffic in the TRACE_MS after a 0x8009, both ways (trace_*) */
static long trace_from;             /* now_ms() of the 0x8009 the window belongs to, 0 = none */
static int trace_lines;
static struct { unsigned char ch, out; unsigned short type; unsigned long n; long first, last; size_t bytes; } trace[TRACE_SLOTS];
static int trace_n;
static unsigned long trace_lost;

#ifdef AANAV_TEST
static long test_clock;
#endif

/* milliseconds; integers only, no floating point in this library */
static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
#ifdef AANAV_TEST
    return (long)(tv.tv_sec % 1000000) * 1000L + tv.tv_usec / 1000 + test_clock;
#else
    return (long)(tv.tv_sec % 1000000) * 1000L + tv.tv_usec / 1000;
#endif
}

/* LOCK held by the caller (mu) */
static void say(const char *fmt, ...)
{
    struct stat st;
    FILE *f;
    va_list ap;
    long d;
    if (stat(LOG_PATH, &st) == 0 && st.st_size > LOG_LIMIT)
        unlink(LOG_PATH);           /* rename() does not work in /tmp on the unit */
    f = fopen(LOG_PATH, "a");
    if (!f) return;
    d = now_ms() - t0;
    fprintf(f, "%6ld.%03ld s  ", d / 1000, d % 1000);
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

/* ---- protobuf fields and the modern navigation messages (from navprobe) - */

static int varint(const unsigned char *b, size_t len, size_t *i, uint64_t *v)
{
    int shift = 0;
    *v = 0;
    while (*i < len && shift < 64) {
        unsigned char c = b[(*i)++];
        *v |= (uint64_t)(c & 0x7f) << shift;
        if (!(c & 0x80)) return 1;
        shift += 7;
    }
    return 0;
}

static struct { const char *sym; int fallback; int num; const char *name; } fn[] = {
    { "_ZN24ServiceDiscoveryResponse20kServicesFieldNumberE", 1, 0, "services" },
    { "_ZN7Service14kIdFieldNumberE", 1, 0, "id" },
    { "_ZN7Service31kSensorSourceServiceFieldNumberE", 2, 0, "sensors" },
    { "_ZN7Service28kMediaSinkServiceFieldNumberE", 3, 0, "media sink" },
    { "_ZN7Service30kInputSourceServiceFieldNumberE", 4, 0, "input" },
    { "_ZN7Service30kMediaSourceServiceFieldNumberE", 5, 0, "media source" },
    { "_ZN7Service28kBluetoothServiceFieldNumberE", 6, 0, "bluetooth" },
    { "_ZN7Service24kRadioServiceFieldNumberE", 7, 0, "radio" },
    { "_ZN7Service35kNavigationStatusServiceFieldNumberE", 8, 0, "navigation" },
    { "_ZN7Service32kMediaPlaybackServiceFieldNumberE", 9, 0, "media playback" },
    { "_ZN7Service30kPhoneStatusServiceFieldNumberE", 10, 0, "phone status" },
    { "_ZN7Service31kMediaBrowserServiceFieldNumberE", 11, 0, "media browser" },
    { "_ZN7Service34kVendorExtensionServiceFieldNumberE", 12, 0, "vendor extension" },
    { "_ZN7Service38kGenericNotificationServiceFieldNumberE", 13, 0, "notification" },
};
#define N_FN ((int)(sizeof fn / sizeof fn[0]))
enum { F_SERVICES, F_ID, F_SENSORS, F_MEDIA_SINK, F_INPUT, F_MEDIA_SOURCE, F_BT, F_RADIO, F_NAV };

static void field_numbers(void)
{
    int k, found = 0;
    if (fn[0].num) return;
    for (k = 0; k < N_FN; ++k) {
        const int *p = (const int *)dlsym(RTLD_DEFAULT, fn[k].sym);
        fn[k].num = (p && *p > 0 && *p < 1000) ? *p : fn[k].fallback;
        if (p) ++found;
    }
    say("field numbers: %d of %d read from the receiver (services %d, id %d, media sink %d, navigation %d)",
        found, N_FN, fn[F_SERVICES].num, fn[F_ID].num, fn[F_MEDIA_SINK].num, fn[F_NAV].num);
}

static long top_varint(const unsigned char *b, size_t len, int field)
{
    size_t i = 0;
    uint64_t key, v;
    while (i < len) {
        if (!varint(b, len, &i, &key)) return -1;
        switch (key & 7) {
        case 0:
            if (!varint(b, len, &i, &v)) return -1;
            if ((int)(key >> 3) == field) return (long)v;
            break;
        case 1: i += 8; break;
        case 5: i += 4; break;
        case 2:
            if (!varint(b, len, &i, &v) || v > len - i) return -1;
            i += (size_t)v;
            break;
        default: return -1;
        }
    }
    return -1;
}

static const unsigned char *io_bytes(void *buf, size_t *len)
{
    uintptr_t *io;
    *len = 0;
    if (!buf) return NULL;
    io = ((uintptr_t **)buf)[1];     /* shared_ptr + 4 on the unit */
    if (!io || !io[0] || io[3] < io[2] || io[3] - io[2] > MSG_MAX) return NULL;
    *len = io[3] - io[2];
    return (const unsigned char *)(io[0] + io[2]);
}

static size_t put_varint(unsigned char *p, uint64_t v)
{
    size_t n = 0;
    do {
        p[n] = (unsigned char)(v & 0x7f);
        v >>= 7;
        if (v) p[n] |= 0x80;
        ++n;
    } while (v);
    return n;
}

static int top_bytes(const unsigned char *b, size_t len, int field, const unsigned char **out, size_t *olen)
{
    size_t i = 0;
    uint64_t key, v;
    while (i < len) {
        if (!varint(b, len, &i, &key)) return 0;
        switch (key & 7) {
        case 0: if (!varint(b, len, &i, &v)) return 0; break;
        case 1: if (len - i < 8) return 0; i += 8; break;
        case 5: if (len - i < 4) return 0; i += 4; break;
        case 2:
            if (!varint(b, len, &i, &v) || v > len - i) return 0;
            if ((int)(key >> 3) == field) { *out = b + i; *olen = (size_t)v; return 1; }
            i += (size_t)v;
            break;
        default: return 0;
        }
    }
    return 0;
}

static long thousandths(const unsigned char *t, size_t n)
{
    long whole = 0, frac = 0, scale = 1000;
    size_t k = 0;
    int digits = 0;
    while (k < n && t[k] >= '0' && t[k] <= '9') { whole = whole * 10 + (t[k++] - '0'); ++digits; if (whole > 10000000L) return -1; }
    if (k < n && (t[k] == '.' || t[k] == ',')) {
        ++k;
        while (k < n && t[k] >= '0' && t[k] <= '9') { if (scale > 1) { scale /= 10; frac += (t[k] - '0') * scale; } ++k; ++digits; }
    }
    if (!digits || k != n) return -1;
    return whole * 1000 + frac;
}

static char last_eta[64];
static char eta_line[160];          /* the last arrival line, written again by the watcher */
static long eta_at, eta_written;    /* now_ms() of the phone's last arrival and of the last write */
static int eta_kept_noted;          /* "written again" logged for this connection */

/* LOCK held */
static void write_eta(const char *line)
{
    /* written in place: rename() does not work in /tmp on the unit (/dev/shmem; navprobe5 left only
     * aa_eta.tmp, A6, 2026-12-08). One short write, the reader takes a line without numbers as nothing */
    FILE *f = fopen(ETA_FILE, "w");
    if (f) {
        fputs(line, f);
        fclose(f);
    }
    eta_written = now_ms();
}

/* call the receiver's own handler with a message we built: the handler reads
 * shared_ptr + 4 -> IoBuffer words 0 (base), 2 (start), 3 (end), and nothing else */
static int feed(void *self, unsigned char ch, unsigned short type, const unsigned char *payload, size_t n)
{
    unsigned char m[320];
    uintptr_t io[4];
    void *sp[2];
    if (n + 2 > sizeof m) return -1;
    m[0] = (unsigned char)(type >> 8);
    m[1] = (unsigned char)type;
    memcpy(m + 2, payload, n);
    io[0] = (uintptr_t)m;
    io[1] = 0;
    io[2] = 0;
    io[3] = n + 2;
    sp[0] = NULL;
    sp[1] = io;
    return real_nav_route(self, ch, type, sp);
}

static void legacy_turn(long type, int *event, int *side)
{
    *side = 3;
    switch (type) {
    case 1: *event = 1; break;                                  /* DEPART */
    case 2: *event = 2; break;                                  /* NAME_CHANGE */
    case 3: *event = 14; *side = 1; break;                      /* KEEP_LEFT -> STRAIGHT, left */
    case 4: *event = 14; *side = 2; break;                      /* KEEP_RIGHT */
    case 5: case 6: *event = 3; *side = type == 5 ? 1 : 2; break;   /* TURN_SLIGHT_* */
    case 7: case 8: *event = 4; *side = type == 7 ? 1 : 2; break;   /* TURN_NORMAL_* */
    case 9: case 10: *event = 5; *side = type == 9 ? 1 : 2; break;  /* TURN_SHARP_* */
    case 11: case 12: *event = 6; *side = type == 11 ? 1 : 2; break; /* U_TURN_* */
    case 13: case 14: case 15: case 16: case 17: case 18: case 19: case 20:
        *event = 7; *side = (type & 1) ? 1 : 2; break;          /* ON_RAMP_*: odd left, even right */
    case 21: case 22: case 23: case 24:
        *event = 8; *side = (type & 1) ? 1 : 2; break;          /* OFF_RAMP_* */
    case 25: case 26: *event = 9; *side = type == 25 ? 1 : 2; break;  /* FORK_* */
    case 27: case 28: *event = 10; *side = type == 27 ? 1 : 2; break; /* MERGE_* */
    case 29: *event = 10; break;                                /* MERGE_SIDE_UNSPECIFIED */
    /* roundabouts: the side is the traffic side (2 = right-hand traffic,
     * counter-clockwise), as convertToBAPManeuver reads it (TRS_RIGHT) */
    case 32: case 33: *event = 13; *side = 1; break;            /* ENTER_AND_EXIT_CW */
    case 34: case 35: *event = 13; *side = 2; break;            /* ENTER_AND_EXIT_CCW */
    case 43: *event = 11; *side = 1; break;                     /* ROUNDABOUT_ENTER_CW */
    case 44: *event = 12; *side = 1; break;                     /* ROUNDABOUT_EXIT_CW */
    case 45: *event = 11; *side = 2; break;                     /* ROUNDABOUT_ENTER_CCW */
    case 46: *event = 12; *side = 2; break;                     /* ROUNDABOUT_EXIT_CCW */
    case 36: *event = 14; break;                                /* STRAIGHT */
    case 37: *event = 16; break;                                /* FERRY_BOAT */
    case 47: case 48: *event = 16; *side = type == 47 ? 1 : 2; break;
    case 38: *event = 17; break;                                /* FERRY_TRAIN */
    case 49: case 50: *event = 17; *side = type == 49 ? 1 : 2; break;
    case 39: case 40: *event = 19; break;                       /* DESTINATION(_STRAIGHT) */
    case 41: case 42: *event = 19; *side = type == 41 ? 1 : 2; break;
    default: *event = 0; break;                                 /* UNKNOWN and anything new */
    }
}

static int take_8006(void *self, unsigned char ch, const unsigned char *p, size_t n, char *said, size_t nsaid)
{
    const unsigned char *step, *man, *ins, *road = NULL, *ri, *t;
    size_t nst, nm, ni, nr = 0, nri, nt;
    long type = 0, exitno = -1, angle = -1;
    int event, side;
    unsigned char out[300];
    size_t no = 0;
    if (!top_bytes(p, n, 1, &step, &nst)) {
        snprintf(said, nsaid, "no step in it");
        return 0;
    }
    if (top_bytes(step, nst, 1, &man, &nm)) {
        if ((type = top_varint(man, nm, 1)) < 0) type = 0;
        exitno = top_varint(man, nm, 2);
        angle = top_varint(man, nm, 3);
    }
    if (top_bytes(step, nst, 4, &ri, &nri) && top_bytes(ri, nri, 1, &t, &nt)) { road = t; nr = nt; }
    else if (top_bytes(step, nst, 2, &ins, &ni) && top_bytes(ins, ni, 1, &t, &nt)) { road = t; nr = nt; }
    if (nr > 200) nr = 200;
    legacy_turn(type, &event, &side);
    out[no++] = 0x0a;
    no += put_varint(out + no, nr);
    if (nr) memcpy(out + no, road, nr);
    no += nr;
    out[no++] = 0x10; no += put_varint(out + no, (uint64_t)side);
    out[no++] = 0x18; no += put_varint(out + no, (uint64_t)event);
    if (exitno >= 0) { out[no++] = 0x28; no += put_varint(out + no, (uint64_t)exitno); }
    /* The angle always goes in: at 1.3 the phone sent 0 for every ordinary
     * turn, and AndroidAutoClusterIntegration takes the direction from the
     * side only at angle 0. Without the field it read -1, i.e. 359 degrees,
     * direction byte 255: a right turn drawn straight ahead in the box and the
     * animation (aanav1, A6, 2026-12-08). The modern angle goes on for
     * roundabouts only; for other manoeuvres its meaning is not known. */
    if (event < 11 || event > 13 || angle < 0) angle = 0;
    out[no++] = 0x30; no += put_varint(out + no, (uint64_t)angle);
    snprintf(said, nsaid, "manoeuvre %ld -> event %d side %d angle %ld%s", type, event, side, angle,
             exitno >= 0 ? ", with exit number" : "");
    return feed(self, ch, 0x8004, out, no);
}

static int take_8007(void *self, unsigned char ch, const unsigned char *p, size_t n)
{
    const unsigned char *step, *d, *dist, *eta = NULL, *txt;
    size_t ns, nd, ndist, neta = 0, ntxt;
    long meters = 0, secs = 0, disp = -1, unit = 1, v;
    unsigned char out[48];
    size_t no = 0;
    int ret = 0;
    if (top_bytes(p, n, 1, &step, &ns)) {
        if (top_bytes(step, ns, 1, &dist, &ndist)) {
            if ((v = top_varint(dist, ndist, 1)) >= 0) meters = v;
            if ((v = top_varint(dist, ndist, 3)) >= 0) unit = v;
            if (top_bytes(dist, ndist, 2, &txt, &ntxt)) disp = thousandths(txt, ntxt);
        }
        if ((v = top_varint(step, ns, 2)) >= 0) secs = v;
        if (disp < 0) disp = unit == 1 ? meters * 1000 : -1;
        {
            static long last_m = -2, last_s = -2, last_d = -2, last_u = -2;
            if (meters != last_m || secs != last_s || disp != last_d || unit != last_u) {
                last_m = meters; last_s = secs; last_d = disp; last_u = unit;
                pthread_mutex_lock(&mu);
                say("step: %ld m, %ld s, shown %ld/1000 unit %ld%s", meters, secs, disp, unit,
                    top_varint(step, ns, 2) < 0 ? " (no seconds from the phone)" : "");
                pthread_mutex_unlock(&mu);
            }
        }
        out[no++] = 0x08; no += put_varint(out + no, (uint64_t)meters);
        out[no++] = 0x10; no += put_varint(out + no, (uint64_t)secs);
        if (disp >= 0) { out[no++] = 0x18; no += put_varint(out + no, (uint64_t)disp); }
        out[no++] = 0x20; no += put_varint(out + no, (uint64_t)unit);
        ret = feed(self, ch, 0x8005, out, no);
    }
    if (top_bytes(p, n, 2, &d, &nd)) {
        long dm = -1, dsec = top_varint(d, nd, 3), du = -1;
        const unsigned char *dt = NULL;
        size_t ndt = 0;
        char line[160];
        top_bytes(d, nd, 2, &eta, &neta);
        if (top_bytes(d, nd, 1, &dist, &ndist)) {
            dm = top_varint(dist, ndist, 1);
            du = top_varint(dist, ndist, 3);
            top_bytes(dist, ndist, 2, &dt, &ndt);
        }
        if (neta > 20) neta = 20;
        if (ndt > 12) ndt = 12;
        snprintf(line, sizeof line, "eta=%.*s seconds=%ld meters=%ld display=%.*s unit=%ld\n",
                 (int)neta, eta ? (const char *)eta : "", dsec, dm, (int)ndt, dt ? (const char *)dt : "", du);
        pthread_mutex_lock(&mu);
        write_eta(line);
        strncpy(eta_line, line, sizeof eta_line - 1);
        eta_at = eta_written;
        if (strncmp(last_eta, line, 30) != 0 || strlen(last_eta) == 0) {
            size_t l = strlen(line);
            if (l && line[l - 1] == '\n') line[l - 1] = 0;
            say("arrival: %s (%s)", line, ETA_FILE);
            strncpy(last_eta, line, sizeof last_eta - 1);
        }
        pthread_mutex_unlock(&mu);
    }
    return ret;
}

/* ---- which channel is which, and the cockpit's insets of this connection -- */

/* the insets of a media sink's first video configuration: AVChannel field 4,
 * VideoConfig field 11 (additional config), its field 1 or 2 { top bottom left right } */
static int sink_insets(const unsigned char *sink, size_t n, unsigned long out[4], int *field)
{
    const unsigned char *vc, *add, *ins;
    size_t nvc, nadd, nins;
    int f, k;
    if (!top_bytes(sink, n, 4, &vc, &nvc) || !top_bytes(vc, nvc, 11, &add, &nadd)) return 0;
    for (f = 2; f >= 1; --f) {
        if (!top_bytes(add, nadd, f, &ins, &nins)) continue;
        for (k = 0; k < 4; ++k) {
            long v = top_varint(ins, nins, k + 1);
            out[k] = v > 0 ? (unsigned long)v : 0;
        }
        *field = f;
        return 1;
    }
    return 0;
}

/* the codec_resolution of a media sink's first video configuration (AVChannel 4, VideoConfig 1) */
static long sink_codec(const unsigned char *sink, size_t n)
{
    const unsigned char *vc;
    size_t nvc;
    if (!top_bytes(sink, n, 4, &vc, &nvc)) return -1;
    return top_varint(vc, nvc, 1);
}

/*
 * aanav11. LOCK held. The cockpit entry's UiConfig (AVChannel 4, VideoConfig 11) in the service discovery
 * response on its way out, rewritten in place (the length stays): ui_theme 0 becomes 2 (dark), and with
 * Audi Only the empty stable_content_insets (1a 00) becomes hidden_ui_elements 5 (28 05). Why: an A6 C8
 * (P2711, 2026-12-16, aanav10's trace) froze with the phone silent right after a 0x8009 that had gone
 * through before with the same values; mib2q-carplay (an MIB2 hook with the same 2016 receiver) found that
 * a UiConfig field other than the insets changing in a running session ends the phone's session about 2 s
 * later (its issue 19: the theme), and that "Automatic and Light on the cluster display crash", so it
 * sends dark at connect and the same theme and turn card flag in every 0x8009. Ours had ui_theme 0 (a
 * filler in gal_cluster.so's 54-byte entry), no theme in 0x8009, and switched field 5 in the session.
 */
static int hide_wanted(void);
static void ack_log(long now, const char *why);

static void patch_cockpit_ui(unsigned char *sink, size_t n)
{
    const unsigned char *vc, *add;
    size_t nvc, nadd, i = 0;
    uint64_t key, v;
    unsigned char *ui;
    long slot = -1;
    int theme_set = 0, want;
    sd_theme = -1;
    session_hide = 0;
    menu_hide_said = -1;
    if (!top_bytes(sink, n, 4, &vc, &nvc) || !top_bytes(vc, nvc, 11, &add, &nadd)) {
        say("cockpit entry: no UiConfig found, theme and turn card left as they are");
        return;
    }
    ui = (unsigned char *)add;          /* inside the outgoing buffer, which the hook may change */
    while (i < nadd) {
        size_t at = i, vat;
        if (!varint(ui, nadd, &i, &key)) break;
        if ((key & 7) == 0) {
            vat = i;
            if (!varint(ui, nadd, &i, &v)) break;
            if ((key >> 3) == 4) {
                if (v == 0 && i - vat == 1 && access(THEME_KEEP, F_OK) != 0) { ui[vat] = 2; v = 2; theme_set = 1; }
                sd_theme = (int)v;
            } else if ((key >> 3) == 5 && v == 5) {
                session_hide = 1;
            }
            continue;
        }
        if ((key & 7) == 2) {
            if (!varint(ui, nadd, &i, &v) || v > nadd - i) break;
            if ((key >> 3) == 3 && v == 0 && i - at == 2) slot = (long)at;
            i += (size_t)v;
            continue;
        }
        if ((key & 7) == 1) i += 8;
        else if ((key & 7) == 5) i += 4;
        else break;
    }
    want = hide_wanted();
    if (want && !session_hide && slot >= 0) {
        ui[slot] = (5 << 3) | 0;
        ui[slot + 1] = 5;
        session_hide = 1;
    }
    say("cockpit entry at the connection: ui_theme %s%s; Google's turn card %s",
        sd_theme < 0 ? "none" : sd_theme == 2 ? "2 (dark)" : sd_theme == 1 ? "1 (light)" : "0",
        theme_set ? " (was 0, set to dark)" : sd_theme == 0 ? " (aa_theme_keep)" : "",
        session_hide ? "hidden for this connection (hidden_ui_elements 5, cockpit menu: Audi Only)"
        : want ? "stays: no free place for hidden_ui_elements in the entry" : "shown for this connection");
}

/* LOCK held. The head unit's service discovery response, on its way out: a new connection. */
static void services(unsigned char *b, size_t len)
{
    size_t i = 0, j, start;
    uint64_t key, v, sv;
    field_numbers();
    memset(kind, K_UNKNOWN, sizeof kind);
    cluster_ch = -1;
    sd_insets_seen = 0;
    sd_codec = -1;
    eta_line[0] = 0;
    eta_kept_noted = 0;
    cluster_on = 0;
    awaiting = 0;
    late_noted = 0;
    stream_at = 0;
    pend_view = -1;
    sent_at = 0;
    if (ck_frames || ck_passed) ack_log(now_ms(), "the connection before");
    ck_frames = ck_acked = ck_passed = ck_dropped = 0;
    ck_logged = now_ms();
    ck_all = access(ACK_GATE, F_OK) != 0;  /* aanav13: the gate only with aa_ack_gate; it did not stop the freeze */
    trace_from = 0;
    trace_n = 0;
    trace_lines = 0;
    trace_lost = 0;
    memset(rx, 0, sizeof rx);
    memset(rx_at, 0, sizeof rx_at);
    memset(paused, 0, sizeof paused);
    memset(rx_mark, 0, sizeof rx_mark);
    last_view = -1;
    while (i < len) {
        if (!varint(b, len, &i, &key)) break;
        if ((key & 7) == 0) { if (!varint(b, len, &i, &v)) break; continue; }
        if ((key & 7) == 1) { i += 8; continue; }
        if ((key & 7) == 5) { i += 4; continue; }
        if ((key & 7) != 2 || !varint(b, len, &i, &v) || v > len - i) break;
        start = i;
        i += (size_t)v;
        if ((int)(key >> 3) != fn[F_SERVICES].num) continue;
        {
            int id = -1, what = -1;
            size_t sub = 0, sublen = 0;
            j = start;
            while (j < i) {
                uint64_t k2;
                if (!varint(b, i, &j, &k2)) break;
                if ((k2 & 7) == 0) {
                    if (!varint(b, i, &j, &sv)) break;
                    if ((int)(k2 >> 3) == fn[F_ID].num) id = (int)sv;
                } else if ((k2 & 7) == 2) {
                    if (!varint(b, i, &j, &sv) || sv > i - j) break;
                    sub = j; sublen = (size_t)sv; j += (size_t)sv;
                    what = (int)(k2 >> 3);
                } else if ((k2 & 7) == 1) {
                    j += 8;
                } else if ((k2 & 7) == 5) {
                    j += 4;
                } else {
                    break;
                }
            }
            if (id < 0 || id > 255) continue;
            kind[id] = what == fn[F_MEDIA_SINK].num ? K_MEDIA : what == fn[F_NAV].num ? K_NAV : K_OTHER;
            if (kind[id] == K_MEDIA && top_varint(b + sub, sublen, 7) == 1) {
                cluster_ch = id;
                patch_cockpit_ui(b + sub, sublen);
                if (sink_insets(b + sub, sublen, sd_insets, &sd_insets_field)) sd_insets_seen = 1;
                sd_codec = sink_codec(b + sub, sublen);
            }
            /* only counted (rx[]): a video sink, available_type 3 H.264; the cockpit's in any case */
            if (kind[id] == K_MEDIA && (top_varint(b + sub, sublen, 1) == 3 || id == cluster_ch)) kind[id] = K_VIDEO;
        }
    }
    memcpy(have, sd_insets, sizeof have);
    have_hide = session_hide;
    {
        char vids[96];
        size_t n = 0;
        int c;
        vids[0] = 0;
        for (c = 0; c < 256 && n < sizeof vids - 8; ++c)
            if (kind[c] == K_VIDEO) n += (size_t)snprintf(vids + n, sizeof vids - n, " %d", c);
        say("video channels of this connection (counted for pauses):%s", n ? vids : " none");
    }
    if (cluster_ch < 0)
        say("new connection: no cockpit sink in the service discovery response (gal_cluster.so not in?), insets left alone");
    else
        say("new connection: cockpit on ch %d, its insets %s top %lu bottom %lu left %lu right %lu (field %d); %s%s",
            cluster_ch, sd_insets_seen ? "from the response:" : "not found, taken as", sd_insets[0], sd_insets[1],
            sd_insets[2], sd_insets[3], sd_insets_field,
            sd_codec == 3 ? "stream 1920x1080, the views get CarPlay's areas"
                          : "stream not 1920x1080 (codec_resolution not 3), every view keeps these insets",
            modern ? "; modern navigation messages (1.6 or later asked)" : "");
}

/* ---- the view and its insets --------------------------------------------- */

static void parse4(const char *v, unsigned long out[4])
{
    unsigned long t[4];
    int k;
    char *e;
    for (k = 0; k < 4; ++k) {
        while (*v == ' ') ++v;
        if (*v < '0' || *v > '9') return;
        t[k] = strtoul(v, &e, 10);
        if (t[k] > 4000) return;
        v = e;
        if (k < 3) { if (*v != ',') return; ++v; }
    }
    memcpy(out, t, sizeof t);
}

/* CarPlay's area of each view on the cockpit, x,y,w,h (altscreen.so's defaults) */
static const int area_default[N_VIEWS][4] = {
    { 500, 155, 940, 410 },     /* large map */
    { 624, 158, 672, 400 },     /* big gauges */
    { 500, 155, 940, 380 },     /* Performance, large: the status bar is higher there */
    { 54, 155, 480, 370 },      /* Performance, small window on the left */
    { 500, 155, 1220, 350 },    /* Performance, large, the phone's turn card on the right (sport_wide) */
};

/* x,y,w,h as altscreen.conf has it; left alone unless all four fit the cockpit */
static void parse_area(const char *v, int out[4])
{
    long t[4];
    int k;
    char *e;
    for (k = 0; k < 4; ++k) {
        while (*v == ' ') ++v;
        if (*v < '0' || *v > '9') return;
        t[k] = strtol(v, &e, 10);
        v = e;
        if (k < 3) { if (*v != ',') return; ++v; }
    }
    if (t[2] < 1 || t[3] < 1 || t[0] + t[2] > COCKPIT_W || t[1] + t[3] > COCKPIT_H) return;
    for (k = 0; k < 4; ++k) out[k] = (int)t[k];
}

/* an area of the cockpit as insets of the stream { top bottom left right } */
enum { TOP_CARD, TOP_AREA, LINE_OFF };     /* how area_insets() places the area, see the header */

static void area_insets(const int a[4], unsigned long out[4], int how)
{
    long v[4];
    int k;
    /* Google puts its turn card at the top of the area. With the area's own
     * top (155 + 179 = 334) it sat halfway down on the right on the A6; with
     * 100 in the top right corner, as with the connection's insets (Niklas,
     * Pixel 7, large map and big gauges, 2026-12-08). The other three come
     * from the area. */
    v[0] = how == TOP_AREA ? STREAM_TOP + a[1] : AREA_TOP_INSET;
    v[1] = how == LINE_OFF ? LINE_OFF_BOTTOM : STREAM_H - (STREAM_TOP + a[1] + a[3]);
    v[2] = a[0];
    v[3] = STREAM_W - (a[0] + a[2]);
    for (k = 0; k < 4; ++k) out[k] = v[k] > 0 ? (unsigned long)v[k] : 0;
}

/* the insets wanted per view: CarPlay's areas (1080 stream) or the connection's own, then aa_nav.conf;
 * with field 5 on (Audi Only) placed as the header says. Returns how (TOP_CARD, TOP_AREA, LINE_OFF). */
static int wanted_insets(unsigned long w[N_VIEWS][4], int hide)
{
    int how = !hide ? TOP_CARD : access(LINE_OFF_FILE, F_OK) == 0 ? LINE_OFF : TOP_AREA;
    int a[N_VIEWS][4];
    char line[160];
    FILE *f;
    int k;
    memcpy(a, area_default, sizeof a);
    f = fopen(ALT_CONF_TMP, "r");
    if (!f) f = fopen(ALT_CONF, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            char *eq = strchr(line, '=');
            if (!eq || line[0] == '#') continue;
            *eq = 0;
            if (!strcmp(line, "large")) parse_area(eq + 1, a[V_LARGE]);
            else if (!strcmp(line, "small")) parse_area(eq + 1, a[V_SMALL]);
            else if (!strcmp(line, "sport_large")) parse_area(eq + 1, a[V_SPORT_LARGE]);
            else if (!strcmp(line, "sport_small")) parse_area(eq + 1, a[V_SPORT_SMALL]);
            else if (!strcmp(line, "sport_wide")) parse_area(eq + 1, a[V_SPORT_WIDE]);
        }
        fclose(f);
    }
    if (skin_sport) {                   /* the small stage sits 596 (SPORT) or 580 (CBEV) to the left */
        a[V_SPORT_SMALL][0] += 596 - skin_off;
        if (a[V_SPORT_SMALL][0] < 0) a[V_SPORT_SMALL][0] = 0;
    }
    for (k = 0; k < N_VIEWS; ++k) {
        if (sd_codec == 3) area_insets(a[k], w[k], how);
        else memcpy(w[k], sd_insets, sizeof w[k]);
    }
    f = fopen(CONF_PATH, "r");
    if (!f) return how;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        if (!strcmp(line, "large")) parse4(eq + 1, w[V_LARGE]);
        else if (!strcmp(line, "small")) parse4(eq + 1, w[V_SMALL]);
        else if (!strcmp(line, "sport_large")) parse4(eq + 1, w[V_SPORT_LARGE]);
        else if (!strcmp(line, "sport_small")) parse4(eq + 1, w[V_SPORT_SMALL]);
        else if (!strcmp(line, "sport_wide")) parse4(eq + 1, w[V_SPORT_WIDE]);
    }
    fclose(f);
    return how;
}

/* the cockpit view from KombiMapGuard's files; -1 without them */
static int read_view(void)
{
    char v[16] = "", name[24] = "";
    int off = 0, tube = 0, sport;
    FILE *f = fopen(VIEW_PATH, "r");
    if (!f) return -1;
    if (fscanf(f, "%15s", v) != 1) v[0] = 0;
    fclose(f);
    f = fopen(SKIN_PATH, "r");
    if (f) {
        if (fscanf(f, "%d %d %23s", &off, &tube, name) < 2) { off = 0; tube = 0; }
        fclose(f);
    }
    sport = tube && off > 0;
    skin_sport = sport;
    skin_off = off;
    if (!strcmp(v, "large")) return !sport ? V_LARGE : access(MAP_FREE, F_OK) == 0 ? V_SPORT_WIDE : V_SPORT_LARGE;
    if (!strcmp(v, "small")) return sport ? V_SPORT_SMALL : V_SMALL;
    return -1;
}

/* UpdateUiConfigRequest 0x8009 { 1 AdditionalVideoConfig { field { 1 top 2 bottom 3 left 4 right } } } */
/* Google's turn card on the cockpit map hidden: by hand (cluster/aa_hide_turncard) or by the cockpit menu's
 * "Audi Only" (/tmp/aa_turncard_hidden, written by TurnBoxSetting); the phone honours it from 4.3 on */
static int hide_wanted(void)
{
    return access(HIDE_SWITCH, F_OK) == 0 || access(HIDE_MENU, F_OK) == 0;
}

static const char *hide_why(void)
{
    return "; hidden_ui_elements 5 as at the connection, the car shows the turn";
}

static size_t build_uiconfig(unsigned char *m, int field, const unsigned long *v, int hide)
{
    unsigned char ins[48], cfg[64];
    size_t ni = 0, nc = 0, n = 0;
    int k;
    for (k = 0; k < 4; ++k) {
        ins[ni++] = (unsigned char)((k + 1) << 3);
        ni += put_varint(ins + ni, v[k]);
    }
    cfg[nc++] = (unsigned char)(field << 3 | 2);
    nc += put_varint(cfg + nc, ni);
    memcpy(cfg + nc, ins, ni);
    nc += ni;
    if (sd_theme >= 0) {                /* aanav11: field 4 ui_theme, always the connection's */
        cfg[nc++] = (4 << 3) | 0;
        nc += put_varint(cfg + nc, (uint64_t)sd_theme);
    }
    if (hide) {                         /* field 5 hidden_ui_elements: 5, the car shows the turn */
        cfg[nc++] = (5 << 3) | 0;
        cfg[nc++] = 5;
    }
    m[n++] = 0x80;
    m[n++] = 0x09;
    m[n++] = (1 << 3) | 2;
    n += put_varint(m + n, nc);
    memcpy(m + n, cfg, nc);
    return n + nc;
}

/*
 * aanav12. LOCK held. An acknowledgement (0x8004) on its way to the phone on the cockpit channel: let it
 * through only as far as it acknowledges pictures that came. gal_cluster.so does not acknowledge the
 * cockpit's pictures itself: it passes on the main screen's acknowledgements and runs a 30 Hz timer of its
 * own (modkit/patches/gal_cluster.patches.txt keeps it running, against the stutter of 18 November), so the
 * phone got about two acknowledgements per picture, and 30 a second after its stream had stopped (A6 C8,
 * P2711, 2026-12-16, aanav10's trace). The freezes all came right after a 0x8009, when the phone sets its
 * cockpit stream up anew; too many acknowledgements may upset its count of pictures in flight there.
 * aanav13: off unless cluster/aa_ack_gate is there; with it the same car still froze (2026-12-17), and
 * whether it had to do with a smeared start and a black cockpit in that test is open.
 * Returns 1 to send it, 0 to drop it.
 */
static int ack_gate(const unsigned char *m, size_t len)
{
    long n = len > 2 ? top_varint(m + 2, len - 2, 2) : -1;
    unsigned long k = n > 0 ? (unsigned long)n : 1;
    if (ck_all) {
        ++ck_passed;
        return 1;
    }
    if (ck_acked + k <= ck_frames) {
        ck_acked += k;
        ++ck_passed;
        return 1;
    }
    ++ck_dropped;
    return 0;
}

static void ack_log(long now, const char *why)  /* LOCK held */
{
    say("cockpit acknowledgements (%s): %lu pictures from the phone, %lu acknowledgements sent, %lu dropped as too many%s",
        why, ck_frames, ck_passed, ck_dropped, ck_all ? " (none dropped: aa_ack_gate not set)" : "");
    ck_logged = now;
}

/*
 * aanav10, a look only. An A6 C8 (P2711, 2026-12-15/16): Android Auto froze on both screens within 3 s
 * after a 0x8009, mostly after the phone had answered it; without any 0x8009 (aa_view_insets=0) it did not
 * freeze. Which messages go between phone and car on the video channels then, the car's acknowledgements
 * included, is what this writes down: per channel, direction and type how many, when the first and the
 * last came, and the control messages (types 0x8000 and up) one line each.
 */
static void trace_flush(long now)  /* LOCK held */
{
    char line[1024];
    size_t n = 0;
    int k;
    if (!trace_from) return;
    for (k = 0; k < trace_n && n < sizeof line - 80; ++k)
        n += (size_t)snprintf(line + n, sizeof line - n, "%s ch %d %s 0x%04x x%lu (%lu bytes, +%ld..+%ld ms)",
                              k ? ";" : "", trace[k].ch, trace[k].out ? "out" : "in", trace[k].type, trace[k].n,
                              (unsigned long)trace[k].bytes, trace[k].first - trace_from, trace[k].last - trace_from);
    say("video traffic in the %ld ms after the 0x8009:%s%s", now - trace_from, trace_n ? line : " nothing",
        trace_lost ? " (more types than counted)" : "");
    trace_from = 0;
    trace_n = 0;
    trace_lines = 0;
    trace_lost = 0;
}

static void trace_msg(unsigned char ch, int out, const unsigned char *m, size_t len)  /* LOCK held */
{
    unsigned short type;
    long now;
    int k;
    if (!trace_from || !m || len < 2) return;
    now = now_ms();
    if (now - trace_from > TRACE_MS) return;
    type = (unsigned short)(m[0] << 8 | m[1]);
    for (k = 0; k < trace_n; ++k)
        if (trace[k].ch == ch && trace[k].out == out && trace[k].type == type) break;
    if (k == trace_n) {
        if (trace_n == TRACE_SLOTS) { ++trace_lost; return; }
        trace[k].ch = ch; trace[k].out = (unsigned char)out; trace[k].type = type;
        trace[k].n = 0; trace[k].bytes = 0; trace[k].first = now;
        ++trace_n;
    }
    ++trace[k].n;
    trace[k].bytes += len;
    trace[k].last = now;
    if (type >= 0x8000 && type != 0x8004 && trace_lines < TRACE_LINES) {   /* acknowledgements only counted */
        char hex[3 * 16 + 1];
        size_t i, h = 0;
        for (i = 2; i < len && i < 18; ++i) h += (size_t)snprintf(hex + h, sizeof hex - h, "%02x", m[i]);
        hex[h] = 0;
        ++trace_lines;
        say("video ch %d %s 0x%04x, %lu bytes, +%ld ms%s%s", (int)ch, out ? "car -> phone" : "phone -> car", type,
            (unsigned long)len, now - trace_from, h ? ": " : "", hex);
    }
}

/* LOCK held: pauses on the phone's video channels in the WATCH_MS after a 0x8009 */
static void watch_video(long now)
{
    int c;
    if (trace_from && now - trace_from > TRACE_MS) trace_flush(now);
    if (cluster_ch >= 0 && ck_frames && now - ck_logged >= ACK_LOG_MS) ack_log(now, "the last minute and before");
    if (!sent_at || now - sent_at > WATCH_MS) return;
    for (c = 0; c < 256; ++c) {
        if (kind[c] != K_VIDEO || !rx_at[c]) continue;
        if (!paused[c] && now - rx_at[c] >= PAUSE_MS) {
            paused[c] = 1;
            say("video ch %d: nothing from the phone for %ld ms (%lu messages since the last 0x8009, sent %ld ms ago)",
                c, now - rx_at[c], rx[c] - rx_mark[c], now - sent_at);
        }
    }
}

/* one look: send the insets of the view when the phone has others, paced (see the header) */
static void poll_view(void)
{
    unsigned long w[N_VIEWS][4], v[4];
    unsigned char m[64], *d;
    size_t len;
    int view, ch, c;
    void *r;
    int hide, split, how;
    long now;
    pthread_mutex_lock(&mu);
    now = now_ms();
    watch_video(now);
    if (awaiting && now - sent_at >= ANSWER_MS && !late_noted) {
        late_noted = 1;
        say("no 0x800a from the phone %ld ms after the 0x8009; nothing more is sent until it comes or %d s pass",
            now - sent_at, GIVEUP_MS / 1000);
    }
    if (awaiting && now - sent_at >= GIVEUP_MS) {
        awaiting = 0;
        say("still no 0x800a after %ld ms: the next change goes out anyway", now - sent_at);
    }
    view = read_view();
    if (view >= 0 && view != last_view) {
        say("cockpit view: %s", view_name[view]);
        last_view = view;
    }
    if (view < 0 || cluster_ch < 0 || !cluster_on || !router || !real_queue || now - last_activity > IDLE_MS
        || access(INSETS_OFF, F_OK) == 0) {
        pthread_mutex_unlock(&mu);
        return;
    }
    hide = session_hide;                /* aanav11: field 5 never changes in a running session */
    if (hide_wanted() != session_hide && menu_hide_said != hide_wanted()) {
        menu_hide_said = hide_wanted();
        say("cockpit menu: Google's turn card %s from the next connection on; in this one it stays %s (a change of "
            "hidden_ui_elements in a running session can stop the phone)", menu_hide_said ? "hidden" : "shown",
            session_hide ? "hidden" : "shown");
    } else if (hide_wanted() == session_hide) {
        menu_hide_said = -1;
    }
    how = wanted_insets(w, hide);
    if (!memcmp(w[view], have, sizeof have) && hide == have_hide) {
        pend_view = -1;
        pthread_mutex_unlock(&mu);
        return;
    }
    if (pend_view != view || memcmp(pend, w[view], sizeof pend) || pend_hide != hide) {
        pend_view = view;               /* a new wish: it has to hold SETTLE_MS first */
        memcpy(pend, w[view], sizeof pend);
        pend_hide = hide;
        pend_since = now;
        pthread_mutex_unlock(&mu);
        return;
    }
    if (now - pend_since < SETTLE_MS || now - stream_at < START_MS || awaiting) {
        pthread_mutex_unlock(&mu);
        return;
    }
    /* field 5 and the insets both change: field 5 first, with the insets the phone has */
    split = hide != have_hide && memcmp(w[view], have, sizeof have) != 0;
    memcpy(v, split ? have : w[view], sizeof v);
    len = build_uiconfig(m, sd_insets_field, v, hide);
    d = (unsigned char *)malloc(len);
    if (!d) {
        pthread_mutex_unlock(&mu);
        return;
    }
    memcpy(d, m, len);
    have_hide = hide;
    memcpy(have, v, sizeof have);
    memcpy(confirm, have, sizeof confirm);
    awaiting = 1;
    late_noted = 0;
    sent_at = now;
    for (c = 0; c < 256; ++c) { rx_mark[c] = rx[c]; paused[c] = 0; }
    trace_flush(now);                   /* the window of the 0x8009 before, if still open */
    trace_from = now;
    ch = cluster_ch;
    r = router;
    if (split)
        say("turn card for \"%s\" to the phone first, the insets it has kept: top %lu bottom %lu left %lu right %lu (0x8009 on ch %d)%s; its new insets after the answer",
            view_name[view], have[0], have[1], have[2], have[3], ch, hide ? hide_why() : ", without hidden_ui_elements");
    else
        say("insets for \"%s\" to the phone: top %lu bottom %lu left %lu right %lu (0x8009 on ch %d)%s%s", view_name[view],
            have[0], have[1], have[2], have[3], ch, hide ? hide_why() : "",
            sd_codec != 3 ? "" : how == LINE_OFF ? "; Google's arrival line below the cockpit (bottom 120, aa_arrival_line_off)"
                               : how == TOP_AREA ? "; the area's own top and bottom, Google's arrival line stays" : "");
    pthread_mutex_unlock(&mu);
    real_queue(r, (unsigned char)ch, d, (unsigned)len);   /* takes the buffer */
}

/* the arrival file written again while standing (see the header); the watcher, LOCK not held */
static void refresh_eta(void)
{
    long now = now_ms();
    pthread_mutex_lock(&mu);
    if (eta_line[0] && now - last_activity <= IDLE_MS && now - eta_at <= ETA_KEEP_MS
        && now - eta_written >= ETA_REFRESH_MS) {
        write_eta(eta_line);
        if (!eta_kept_noted) {
            eta_kept_noted = 1;
            say("arrival: no new one from the phone for %ld s, %s written again (every %d s, up to %d s after the last)",
                (now - eta_at) / 1000, ETA_FILE, ETA_REFRESH_MS / 1000, ETA_KEEP_MS / 1000);
        }
    }
    pthread_mutex_unlock(&mu);
}

static void *watch(void *arg)
{
    (void)arg;
    for (;;) {
        usleep(500 * 1000);
        poll_view();
        refresh_eta();
    }
    return NULL;
}

static void start_watch(void)
{
    static int started;
    pthread_t t;
    pthread_attr_t a;
    if (started) return;
    started = 1;
#ifndef AANAV_TEST
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &a, watch, NULL) != 0) {
        pthread_mutex_lock(&mu);
        say("no watcher thread: the cockpit view is not followed");
        pthread_mutex_unlock(&mu);
    }
    pthread_attr_destroy(&a);
#else
    (void)t; (void)a; (void)watch;
#endif
}

/* ---- the hooks ----------------------------------------------------------- */

__attribute__((visibility("default")))
int _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE(void *self, unsigned char ch, void *buf)
{
    size_t len;
    const unsigned char *m = io_bytes(buf, &len);
    last_activity = now_ms();
    if (kind[ch] == K_VIDEO) {          /* counted without the lock: one writer, read for the log only */
        ++rx[ch];
        if (trace_from) {
            pthread_mutex_lock(&mu);
            trace_msg(ch, 0, m, m ? len : 0);
            pthread_mutex_unlock(&mu);
        }
        if (paused[ch] && sent_at) {
            pthread_mutex_lock(&mu);
            if (paused[ch]) {
                paused[ch] = 0;
                say("video ch %d: the phone sends again after %ld ms", (int)ch, last_activity - rx_at[ch]);
            }
            pthread_mutex_unlock(&mu);
        }
        rx_at[ch] = last_activity;
    }
    if (m && len >= 2 && (int)ch == cluster_ch) {
        unsigned short type = (unsigned short)(m[0] << 8 | m[1]);
        if (type == 0x0000 || type == 0x0001) {
            pthread_mutex_lock(&mu);
            ++ck_frames;
            pthread_mutex_unlock(&mu);
        }
        if (type == 0x8001) {
            pthread_mutex_lock(&mu);
            /* the phone (re)starts the cockpit stream: it may be back on the connection's insets */
            cluster_on = 1;
            stream_at = now_ms();
            memcpy(have, sd_insets, sizeof have);
            have_hide = session_hide;
            awaiting = 0;
            pend_view = -1;
            pthread_mutex_unlock(&mu);
        } else if (type == 0x800a && awaiting) {
            const unsigned char *a, *ins;
            size_t na, ni;
            unsigned long got[4] = { 0, 0, 0, 0 };
            int k;
            if (len > 2 && top_bytes(m + 2, len - 2, 1, &a, &na) && top_bytes(a, na, sd_insets_field, &ins, &ni))
                for (k = 0; k < 4; ++k) { long v = top_varint(ins, ni, k + 1); got[k] = v > 0 ? (unsigned long)v : 0; }
            pthread_mutex_lock(&mu);
            awaiting = 0;
            say("the phone answered 0x800a after %ld ms: top %lu bottom %lu left %lu right %lu%s", now_ms() - sent_at,
                got[0], got[1], got[2], got[3], memcmp(got, confirm, sizeof got) ? " (not what was sent)" : "");
            pthread_mutex_unlock(&mu);
        }
    }
    if (!real_route) return -1;
    return real_route(self, ch, buf);
}

__attribute__((visibility("default")))
void _ZN13MessageRouter13queueOutgoingEhPvj(void *self, unsigned char ch, void *data, unsigned int len)
{
    const unsigned char *m = (const unsigned char *)data;
    last_activity = now_ms();
    if (self) {
        router = self;
        start_watch();
    }
    /* read before the original: it takes the buffer */
    if (ch == 0 && m && len >= 2 && len <= MSG_MAX && m[0] == 0x00 && m[1] == 0x06) {
        pthread_mutex_lock(&mu);
        services((unsigned char *)data + 2, len - 2);
        pthread_mutex_unlock(&mu);
    }
    if ((int)ch == cluster_ch && m && len >= 2 && m[0] == 0x80 && m[1] == 0x04) {
        int pass;
        pthread_mutex_lock(&mu);
        pass = ack_gate(m, len);
        if (pass && trace_from) trace_msg(ch, 1, m, len);
        pthread_mutex_unlock(&mu);
        if (!pass) {
            free(data);                 /* queueOutgoing takes the buffer; ours from malloc go the same way */
            return;
        }
        if (real_queue) real_queue(self, ch, data, len);
        return;
    }
    if (trace_from && kind[ch] == K_VIDEO) {
        pthread_mutex_lock(&mu);
        trace_msg(ch, 1, m, len);
        pthread_mutex_unlock(&mu);
    }
    if (real_queue) real_queue(self, ch, data, len);
}

__attribute__((visibility("default")))
void _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj(void *self, unsigned char ch, void *data, unsigned int len)
{
    unsigned char *d = (unsigned char *)data;
    if (ch == 0 && d && len == 6 && d[0] == 0x00 && d[1] == 0x01) {
        unsigned maj = 0, min = 0;
        FILE *f;
        pthread_mutex_lock(&mu);
        f = fopen(VERSION_FILE, "r");
        if (f) {
            if (fscanf(f, "%u.%u", &maj, &min) != 2 || maj < 1 || maj > 9 || min > 99) maj = 0;
            fclose(f);
        }
        if (maj) {
            modern = maj > 1 || min >= 6;
            say("version request %u.%u sent as %u.%u (aa_version, trial)%s", (unsigned)(d[2] << 8 | d[3]),
                (unsigned)(d[4] << 8 | d[5]), maj, min, modern ? "; modern navigation messages translated" : "");
            d[2] = 0; d[3] = (unsigned char)maj;
            d[4] = 0; d[5] = (unsigned char)min;
        } else {
            modern = access(ARRIVAL_SWITCH, F_OK) == 0;
            if (modern) {
                say("version request %u.%u sent as %u.%u (aa_arrival: Android Auto's arrival time; Google's turn card can be hidden)",
                    (unsigned)(d[2] << 8 | d[3]), (unsigned)(d[4] << 8 | d[5]), ARRIVAL_MAJOR, ARRIVAL_MINOR);
                d[2] = 0; d[3] = ARRIVAL_MAJOR;
                d[4] = 0; d[5] = ARRIVAL_MINOR;
            }
        }
        pthread_mutex_unlock(&mu);
    }
    if (real_queue_plain) real_queue_plain(self, ch, data, len);
}

__attribute__((visibility("default")))
int _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(void *self, unsigned char ch,
                                                                            unsigned short type, void *buf)
{
    int ret;
    const char *how = NULL;
    size_t len;
    const unsigned char *m;
    if (!real_nav_route) return modern ? 0 : -253;
    if (!modern) return real_nav_route(self, ch, type, buf);   /* 1.3: untouched */
    m = io_bytes(buf, &len);
    if (type == 0x8007 && m && len >= 2) {
        ret = take_8007(self, ch, m + 2, len - 2);
    } else if (type == 0x8006 && m && len >= 2) {
        static char said[96];
        ret = take_8006(self, ch, m + 2, len - 2, said, sizeof said);
        how = said;
    } else if (type == 0x8003 && m && len >= 2 && top_varint(m + 2, len - 2, 1) == 3) {
        static const unsigned char active[] = { 0x08, 0x01 };
        ret = feed(self, ch, 0x8003, active, sizeof active);   /* REROUTING, unknown to it: ACTIVE */
    } else {
        if (type == 0x8003 && m && len >= 2 && top_varint(m + 2, len - 2, 1) == 2) {
            pthread_mutex_lock(&mu);
            eta_line[0] = 0;                /* guidance ended: the arrival is not written again */
            pthread_mutex_unlock(&mu);
        }
        ret = real_nav_route(self, ch, type, buf);
    }
    pthread_mutex_lock(&mu);
    if (type == 0x8006 && how) {
        static char last_said[96];
        if (strcmp(last_said, how) != 0) {
            say("turn: %s", how);
            strncpy(last_said, how, sizeof last_said - 1);
        }
    }
    if (ret != 0) {
        static unsigned short last_type;
        static int last_ret;
        if (type != last_type || ret != last_ret)
            say("type 0x%04x: the receiver returned %d, not passed up (it would end the connection)", type, ret);
        last_type = type;
        last_ret = ret;
    }
    pthread_mutex_unlock(&mu);
    return 0;
}

__attribute__((constructor))
static void aanav_init(void)
{
    t0 = now_ms();
    real_nav_route = (nav_route_fn)dlsym(RTLD_NEXT, SYM_NAV_ROUTE);
    real_route = (route_fn)dlsym(RTLD_NEXT, SYM_ROUTE);
    real_queue = (queue_fn)dlsym(RTLD_NEXT, SYM_QUEUE);
    real_queue_plain = (queue_fn)dlsym(RTLD_NEXT, SYM_QUEUE_PLAIN);
    pthread_mutex_lock(&mu);
    say("aa_nav " VERSION " in pid %d: originals %s; insets for the cockpit view %s, arrival time %s%s%s%s", (int)getpid(),
        real_route && real_queue && real_queue_plain && real_nav_route ? "all found" : "NOT all found",
        access(INSETS_OFF, F_OK) == 0 ? "off (aa_insets_off)" : "on",
        access(ARRIVAL_SWITCH, F_OK) == 0 ? "on (aa_arrival, protocol 4.3)" : "off",
        access(HIDE_SWITCH, F_OK) == 0 ? "; aa_hide_turncard there (Google's turn card hidden)" : "",
        access(VERSION_FILE, F_OK) == 0 ? "; trial aa_version there" : "",
        access(LINE_OFF_FILE, F_OK) == 0 ? "; aa_arrival_line_off there (Google's arrival line pushed out with Audi Only)" : "");
    pthread_mutex_unlock(&mu);
}

#ifdef AANAV_TEST
void aanav_set_real(nav_route_fn n, route_fn r, queue_fn q, queue_fn qp) { real_nav_route = n; real_route = r; real_queue = q; real_queue_plain = qp; }
void aanav_poll(void) { poll_view(); refresh_eta(); }
void aanav_age_eta(long ms) { eta_at -= ms; eta_written -= ms; }
void aanav_idle(long ms) { last_activity -= ms; }
void aanav_advance(long ms) { test_clock += ms; last_activity += ms; }
#endif
