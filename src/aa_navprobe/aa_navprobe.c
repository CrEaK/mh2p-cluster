/*
 * aa_navprobe.so: listens to what Android Auto's phone and head unit say to
 * each other, read only: the control channel, the navigation status channel
 * and the video channels (the phone's main and cockpit streams).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why, part 1 (navprobe1): newer Audis with Android Auto in the cockpit show
 * the arrival time ("5:52 PM" next to the flag), but the MH2p's receiver
 * (libautoreceiver.so, Audi's build of 2017) knows three navigation messages
 * only: 0x8003 NavigationStatus, 0x8004 NavigationNextTurnEvent and 0x8005
 * NavigationNextTurnDistanceEvent (distance, seconds to the turn). Whether the
 * phone sends more on that channel, which the old receiver drops ("unknown
 * type", return -253), is open.
 *
 * Why, part 2 (navprobe2): the phone gets the cockpit's size and insets once,
 * with the service discovery response, so its cockpit map cannot follow a
 * change of the cockpit view. Which protocol version the phone reports, what
 * goes over the video channels in both directions (setup, start, stop,
 * focus, acknowledgements) and what the head unit's service discovery
 * response finally says (after gal_cluster.so added the cockpit's sink) is
 * the ground for any try to make the phone lay its map out again.
 *
 * navprobe3, two trials, each off unless its switch is there:
 * - The head unit's protocol version. The receiver asks as 1.3
 *   (Controller::sendVersionRequest builds 00 01 00 01 00 03, P2711 and
 *   P2873); the phone answered 1.7 and sent only the legacy turn messages
 *   0x8004/0x8005. open-android-auto (APK analysis) marks 0x8005 "for legacy
 *   head units (PDK < 1.6)" and 0x8006/0x8007 as the modern path, 0x8007 with
 *   the destination's arrival time. With the file cluster/aa_navprobe_version
 *   holding a minor number (say 7), the version request goes out with that
 *   minor instead of 3. The request is sent through
 *   MessageRouter::queueOutgoingUnencrypted (PLT call, both builds), which
 *   this library defines as well; everything else through it goes on
 *   unchanged. The receiver drops 0x8006/0x8007, so while this switch is on,
 *   the box and the head-up display may lose the phone's turns.
 * - New insets at run time. open-android-auto documents
 *   UpdateUiConfigRequest, 0x8009 from the head unit to the phone on a video
 *   channel, field 1 an AdditionalVideoConfig (1 display insets, 2 and 3
 *   more insets, each { 1 top, 2 bottom, 3 left, 4 right }), no reply.
 *   Whether the phone lays its map out again is not known. Writing
 *   "<field> <top> <bottom> <left> <right> [channel]" into
 *   /tmp/aa_navprobe_uiconfig makes a thread of this library send it once
 *   (default channel: the cockpit's sink, display type 1 in the service
 *   discovery response, else 14) and delete the file.
 *
 * navprobe4, after the A6 test of navprobe3 (2026-12-07): the insets worked
 * (the phone answered each 0x8009 with 0x800a and laid the cockpit map out
 * again), and with version 1.7 the phone sent 0x8006/0x8007, 0x8007 with
 * the arrival ("19:14", 1106 s), but the connection ended right after the
 * first 0x8007, which the receiver answered with -253. So now:
 * - 0x8007 is taken here: its step distance (metres, seconds, display text,
 *   unit) goes to the receiver as a legacy 0x8005, built in our own buffer;
 *   the first destination's arrival is written to /tmp/aa_eta
 *   ("eta=19:14 seconds=1106 meters=14552 display=15 unit=2").
 * - 0x8006 (navprobe5) is taken here and its first step goes to the
 *   receiver as a legacy 0x8004: road (the step's road name, else its
 *   instruction text), event and side from the modern manoeuvre type, the
 *   roundabout's exit number and angle as turn number and angle. No picture:
 *   the modern message has none, and the receiver requires only the road
 *   (NavigationNextTurnEvent::IsInitialized checks has-bit 0). The legacy
 *   event values the receiver accepts are 0-14, 16, 17, 19 and the sides
 *   1-3 (its IsValid functions); the meaning of each is the one
 *   AndroidAutoClusterIntegration.convertToBAPManeuver already uses.
 * - 0x8003 REROUTING (3), unknown to the old receiver, goes on as ACTIVE.
 * - No error of the navigation endpoint is passed up any more.
 * - The insets switch file is taken only when it was written after the
 *   library started (a file left in /tmp was sent again at every gal start).
 * - navprobe6: /tmp/aa_eta is written in place; rename() fails in /tmp on
 *   the unit, so navprobe5 left only /tmp/aa_eta.tmp.
 * - navprobe7: every change of 0x8007's step distance is one log line
 *   ("step: 593 m, 99 s, shown "600" unit 1"); parked at 1.7 the phone sent
 *   only "0" there, a drive is to show whether metres come while moving.
 *
 * How: preloaded into gal after gal_cluster.so (the gal wrapper does that
 * when cluster/aa_navprobe.so is there and cluster/aa_navprobe_off is not).
 * It defines three functions of libautoreceiver.so:
 * - MessageRouter::routeMessage(ch, buf): every message from the phone;
 * - MessageRouter::queueOutgoing(ch, data, len): every message to the phone,
 *   before encryption;
 * - NavigationStatusEndpoint::routeMessage(ch, type, buf): for the receiver's
 *   answer to each navigation message.
 * gal_cluster.so defines the first two as well and, in the shipped build,
 * finds their originals with dlsym(RTLD_NEXT) (mvn r0, #2 = QNX's RTLD_NEXT
 * before each dlsym call, no dlopen): with this library after it, that is
 * this library, which goes on to libautoreceiver.so the same way. The third
 * is reached through the endpoint's vtable, an R_ARM_ABS32 relocation against
 * the global symbol in both builds (P2711, P2873). Every call goes on to the
 * original unchanged; the message is read before, never written.
 *
 * Bytes of a message from the phone: the IoBuffer layout the originals use
 * (both builds, disassembled): shared_ptr + 4 = IoBuffer*, IoBuffer words 0
 * (base), 2 (start), 3 (end); the message is base + start, end - start bytes
 * long. Messages to the phone are data/len. The first two bytes are the type
 * (big endian).
 *
 * What it writes: /tmp/aa_navprobe.log (the Persist script copies it to the
 * ModKit log folder as aa-navprobe.log). Per direction, channel and type the
 * first 20 messages in full (hex and decoded as protobuf fields), then every
 * 500th; a count line at most once a minute. In full only on the control
 * channel (not the TLS handshake), the navigation channel and the media sink
 * channels (video and audio; never their stream data 0x0000/0x0001); the
 * service discovery response says which channel is which (field numbers read
 * from libautoreceiver.so). Other channels (sensors with the position, touch
 * input, microphone, ...) are counted only. Road names, the destination's
 * name and the phone's name may be in the log.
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

#define VERSION "navprobe7"
#ifndef LOG_PATH
#define LOG_PATH "/tmp/aa_navprobe.log"
#endif
#ifndef VERSION_FILE
#define VERSION_FILE "/mnt/app/eso/bin/apps/cluster/aa_navprobe_version"
#endif
#ifndef ETA_FILE
#define ETA_FILE "/tmp/aa_eta"
#endif
#ifndef UICONFIG_FILE
#define UICONFIG_FILE "/tmp/aa_navprobe_uiconfig"
#endif
#define LOG_LIMIT       (512 * 1024)
#define MAX_ENTRIES     128
#define DUMP_FIRST      20
#define DUMP_EVERY      500
#define HEX_MAX         160     /* bytes shown as hex per message           */
#define TREE_MAX        12000   /* characters of decoded fields per message */
#define MSG_MAX         262144  /* larger means the layout read went wrong  */
#define COUNT_EVERY_S   60

#define SYM_NAV_ROUTE "_ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE"
#define SYM_ROUTE     "_ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE"
#define SYM_QUEUE     "_ZN13MessageRouter13queueOutgoingEhPvj"
#define SYM_QUEUE_PLAIN "_ZN13MessageRouter24queueOutgoingUnencryptedEhPvj"

typedef int (*nav_route_fn)(void *self, unsigned char ch, unsigned short type, void *buf);
typedef int (*route_fn)(void *self, unsigned char ch, void *buf);
typedef void (*queue_fn)(void *self, unsigned char ch, void *data, unsigned int len);

static nav_route_fn real_nav_route;
static route_fn real_route;
static queue_fn real_queue;
static queue_fn real_queue_plain;
static void *router;            /* the MessageRouter, from its calls */
static int cluster_ch = -1;     /* the sink with display type 1 */
static time_t started_at;       /* switch files older than this are left alone */

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static struct entry {
    char dir;                   /* 'i' from the phone, 'o' to the phone */
    unsigned char ch;
    unsigned short type;
    unsigned long n;
    int ret, has_ret;           /* the navigation endpoint's answer */
} seen[MAX_ENTRIES];
static int n_seen;
static unsigned long overflow;
static long t0, last_count;

enum { K_UNKNOWN, K_CONTROL, K_MEDIA, K_NAV, K_OTHER };
static unsigned char kind[256];
static int sd_seen;
static char hexbuf[HEX_MAX * 3 + 8];
static char treebuf[TREE_MAX];

/* milliseconds; integers only, no floating point in this library */
static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long)(tv.tv_sec % 1000000) * 1000L + tv.tv_usec / 1000;
}

static void say(const char *fmt, ...)
{
    struct stat st;
    FILE *f;
    va_list ap;
    long d;
    if (stat(LOG_PATH, &st) == 0 && st.st_size > LOG_LIMIT) {
        unlink(LOG_PATH ".old");
        if (rename(LOG_PATH, LOG_PATH ".old") != 0) unlink(LOG_PATH);
    }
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

/* ---- protobuf fields, without a schema ---------------------------------- */

struct out { char *p; size_t left; int full; };

static void put(struct out *o, const char *fmt, ...)
{
    int n;
    va_list ap;
    if (o->full || o->left < 2) { o->full = 1; return; }
    va_start(ap, fmt);
    n = vsnprintf(o->p, o->left, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= o->left) { o->p += o->left - 1; o->left = 1; o->full = 1; return; }
    o->p += n;
    o->left -= (size_t)n;
}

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

/* 1 when b[0..len) is a complete run of well-formed fields */
static int is_message(const unsigned char *b, size_t len, int depth)
{
    size_t i = 0;
    uint64_t key, v;
    if (len == 0 || depth > 8) return 0;
    while (i < len) {
        if (!varint(b, len, &i, &key)) return 0;
        if ((key >> 3) == 0 || (key >> 3) > 100000) return 0;
        switch (key & 7) {
        case 0: if (!varint(b, len, &i, &v)) return 0; break;
        case 1: if (len - i < 8) return 0; i += 8; break;
        case 5: if (len - i < 4) return 0; i += 4; break;
        case 2:
            if (!varint(b, len, &i, &v) || v > len - i) return 0;
            i += (size_t)v;
            break;
        default: return 0;
        }
    }
    return 1;
}

static int printable(const unsigned char *b, size_t len)
{
    size_t i;
    for (i = 0; i < len; ++i)
        if (b[i] < 0x20 && b[i] != '\t') return 0;
    return 1;   /* UTF-8 bytes >= 0x80 count as text (street names) */
}

static void tree(struct out *o, const unsigned char *b, size_t len, int depth)
{
    size_t i = 0, k;
    uint64_t key, v;
    while (i < len && !o->full) {
        if (!varint(b, len, &i, &key)) return;
        put(o, " %u", (unsigned)(key >> 3));
        switch (key & 7) {
        case 0:
            varint(b, len, &i, &v);
            if ((int64_t)v < 0 && (int64_t)v > -1000000) put(o, "=%lld", (long long)(int64_t)v);
            else put(o, "=%llu", (unsigned long long)v);
            break;
        case 1:
            memcpy(&v, b + i, 8);
            put(o, "=f64:%llu", (unsigned long long)v);
            i += 8;
            break;
        case 5: {
            uint32_t w;
            memcpy(&w, b + i, 4);
            put(o, "=f32:0x%08x", (unsigned)w);
            i += 4;
            break;
        }
        case 2:
            varint(b, len, &i, &v);
            if (v > 0 && depth < 8 && is_message(b + i, (size_t)v, depth + 1) && !printable(b + i, (size_t)v)) {
                put(o, "{");
                tree(o, b + i, (size_t)v, depth + 1);
                put(o, " }");
            } else if (printable(b + i, (size_t)v)) {
                put(o, "=\"");
                for (k = 0; k < (size_t)v && !o->full; ++k)
                    put(o, "%c", b[i + k] == '"' ? '\'' : b[i + k]);
                put(o, "\"");
            } else {
                put(o, "=bytes[%u]", (unsigned)v);
            }
            i += (size_t)v;
            break;
        default:
            return;
        }
    }
}

/* ---- which channel is which ---------------------------------------------- */

/* field numbers of ServiceDiscoveryResponse and Service, read from the
 * receiver like gal_cluster.so does; the fallbacks are the usual ones */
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

/* the value of a top-level varint field, or -1 */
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

/* the head unit's service discovery response: which channel is which */
static void services(const unsigned char *b, size_t len)
{
    size_t i = 0, j, start;
    uint64_t key, v, sv;
    char line[1024];
    struct out o = { line, sizeof line, 0 };
    field_numbers();
    memset(kind, K_UNKNOWN, sizeof kind);
    kind[0] = K_CONTROL;
    line[0] = 0;
    while (i < len) {
        if (!varint(b, len, &i, &key)) break;
        if ((key & 7) == 0) { if (!varint(b, len, &i, &v)) break; continue; }
        if ((key & 7) == 1) { i += 8; continue; }
        if ((key & 7) == 5) { i += 4; continue; }
        if ((key & 7) != 2 || !varint(b, len, &i, &v) || v > len - i) break;
        start = i;
        i += (size_t)v;
        if ((int)(key >> 3) != fn[F_SERVICES].num) continue;
        {   /* one Service: its id and which service it is */
            int id = -1, what = -1, k;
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
                    sub = j;
                    sublen = (size_t)sv;
                    j += (size_t)sv;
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
            for (k = 2; k < N_FN && fn[k].num != what; ++k)
                ;
            put(&o, " ch%d=%s", id, k < N_FN ? fn[k].name : "?");
            if (kind[id] == K_MEDIA && top_varint(b + sub, sublen, 7) == 1) {
                cluster_ch = id;
                put(&o, "(cluster)");
            }
        }
    }
    sd_seen = 1;
    say("service discovery response: channels%s", line[0] ? line : " none found");
}

/* in full: control (not the TLS handshake), navigation, media sinks (not their
 * stream data); before the service discovery the hook's video channels 1 and 14 */
static int content_ok(unsigned char ch, unsigned short type)
{
    int k = kind[ch];
    if (ch == 0) return type != 0x0003;
    if (type <= 0x0001) return 0;
    if (!sd_seen && (ch == 1 || ch == 14)) return 1;
    return k == K_MEDIA || k == K_NAV;
}

/* ---- the log ------------------------------------------------------------- */

static struct entry *slot(char dir, unsigned char ch, unsigned short type)
{
    int k;
    for (k = 0; k < n_seen; ++k)
        if (seen[k].dir == dir && seen[k].ch == ch && seen[k].type == type) return &seen[k];
    if (n_seen >= MAX_ENTRIES) return NULL;
    memset(&seen[n_seen], 0, sizeof seen[n_seen]);
    seen[n_seen].dir = dir;
    seen[n_seen].ch = ch;
    seen[n_seen].type = type;
    return &seen[n_seen++];
}

static void dump(char dir, unsigned char ch, unsigned short type, const unsigned char *m, size_t len, unsigned long nth)
{
    size_t k, show = len < HEX_MAX ? len : HEX_MAX;
    struct out o = { treebuf, sizeof treebuf, 0 };
    char *h = hexbuf;
    for (k = 0; k < show; ++k) h += snprintf(h, 4, "%02x ", m[k]);
    if (show < len) strcpy(h, "...");
    else *h = 0;
    say("%s ch %u type 0x%04x #%lu, %u bytes", dir == 'i' ? "in " : "out", ch, type, nth, (unsigned)len);
    say("  hex %s", hexbuf);
    if (len > 2 && is_message(m + 2, len - 2, 0)) {
        treebuf[0] = 0;
        tree(&o, m + 2, len - 2, 0);
        say("  fields%s%s", treebuf, o.full ? " ..." : "");
    } else if (len > 2) {
        say("  fields: not a protobuf message");
    }
}

static void counts(const char *why)
{
    static char line[8192];
    struct out o = { line, sizeof line, 0 };
    int k;
    line[0] = 0;
    for (k = 0; k < n_seen; ++k) {
        put(&o, " %s%u.%04x=%lu", seen[k].dir == 'i' ? "in" : "out", seen[k].ch, seen[k].type, seen[k].n);
        if (seen[k].has_ret) put(&o, "(ret %d)", seen[k].ret);
    }
    if (overflow) put(&o, " more=%lu", overflow);
    say("counts (%s):%s", why, n_seen ? line : " none yet");
}

static void record(char dir, unsigned char ch, const unsigned char *m, size_t len)
{
    struct entry *e;
    unsigned short type;
    long t;
    if (!m || len < 2) return;
    type = (unsigned short)(m[0] << 8 | m[1]);
    pthread_mutex_lock(&mu);
    if (dir == 'o' && ch == 0 && type == 0x0006) services(m + 2, len - 2);
    e = slot(dir, ch, type);
    if (e) {
        ++e->n;
        if (content_ok(ch, type) && (e->n <= DUMP_FIRST || e->n % DUMP_EVERY == 0))
            dump(dir, ch, type, m, len, e->n);
        else if (e->n == 1)
            say("%s ch %u type 0x%04x: first one, %u bytes (counted only)", dir == 'i' ? "in " : "out", ch, type, (unsigned)len);
    } else {
        ++overflow;
    }
    t = now_ms();
    if (t - last_count >= COUNT_EVERY_S * 1000L) {
        counts("each minute");
        last_count = t;
    }
    pthread_mutex_unlock(&mu);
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

/* ---- the two trials ------------------------------------------------------ */

/* a small number from a file, or -1 */
static int read_number(const char *path, int lo, int hi)
{
    char buf[16];
    int v = 0, n = 0, k;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    n = (int)fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    if (n <= 0) return -1;
    for (k = 0; k < n && buf[k] >= '0' && buf[k] <= '9'; ++k) v = v * 10 + (buf[k] - '0');
    if (k == 0 || v < lo || v > hi) return -1;
    return v;
}

/* the version request 00 01 <major> <minor>: the minor from the switch file */
static void maybe_version(unsigned char ch, unsigned char *d, unsigned int len)
{
    int minor;
    if (ch != 0 || len != 6 || d[0] != 0x00 || d[1] != 0x01) return;
    minor = read_number(VERSION_FILE, 1, 30);
    pthread_mutex_lock(&mu);
    if (minor < 0) {
        say("out ch 0 version request %u.%u, unchanged (no %s)", (unsigned)(d[2] << 8 | d[3]), (unsigned)(d[4] << 8 | d[5]), VERSION_FILE);
    } else {
        say("out ch 0 version request %u.%u, sent as %u.%d (switch %s)", (unsigned)(d[2] << 8 | d[3]), (unsigned)(d[4] << 8 | d[5]),
            (unsigned)(d[2] << 8 | d[3]), minor, VERSION_FILE);
        d[4] = (unsigned char)(minor >> 8);
        d[5] = (unsigned char)minor;
    }
    pthread_mutex_unlock(&mu);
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

/* UpdateUiConfigRequest 0x8009 { 1 AdditionalVideoConfig { field { 1 top 2 bottom 3 left 4 right } } };
 * returns its length, 0 for bad values */
static size_t build_uiconfig(unsigned char *m, int field, const unsigned long *v)
{
    unsigned char ins[48], cfg[64];
    size_t ni = 0, nc = 0, n = 0;
    int k;
    if (field < 1 || field > 15) return 0;
    for (k = 0; k < 4; ++k) {
        if (v[k] > 100000) return 0;
        ins[ni++] = (unsigned char)((k + 1) << 3);
        ni += put_varint(ins + ni, v[k]);
    }
    cfg[nc++] = (unsigned char)(field << 3 | 2);
    nc += put_varint(cfg + nc, ni);
    memcpy(cfg + nc, ins, ni);
    nc += ni;
    m[n++] = 0x80;
    m[n++] = 0x09;
    m[n++] = (1 << 3) | 2;
    n += put_varint(m + n, nc);
    memcpy(m + n, cfg, nc);
    return n + nc;
}

/* the switch file "<field> <top> <bottom> <left> <right> [channel]": send once */
static void poll_uiconfig(const char *path)
{
    char buf[128];
    unsigned long v[6];
    int n = 0, field, ch;
    size_t len;
    char *q;
    unsigned char m[96], *d;
    struct stat st;
    static time_t kept_mtime;
    static off_t kept_size = -1;
    FILE *f;
    /* in /tmp (sticky) gal may not delete a file root wrote: such a file is
     * read once and again only when it changes, never every half second */
    if (stat(path, &st) != 0) return;
    if (st.st_mtime < started_at) return;          /* left from before this gal */
    if (st.st_mtime == kept_mtime && st.st_size == kept_size) return;
    f = fopen(path, "r");
    if (!f) return;
    len = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    kept_size = -1;
    if (unlink(path) != 0) {
        kept_mtime = st.st_mtime;
        kept_size = st.st_size;
        pthread_mutex_lock(&mu);
        say("uiconfig: could not delete %s; it is read once, change it to send again", path);
        pthread_mutex_unlock(&mu);
    }
    buf[len] = 0;
    q = buf;
    while (n < 6) {
        char *e;
        unsigned long x;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') ++q;
        if (*q < '0' || *q > '9') break;
        x = strtoul(q, &e, 10);
        v[n++] = x;
        q = e;
    }
    pthread_mutex_lock(&mu);
    field = n >= 5 ? (int)v[0] : -1;
    ch = n == 6 ? (int)v[5] : cluster_ch >= 0 ? cluster_ch : 14;
    len = field > 0 ? build_uiconfig(m, field, v + 1) : 0;
    if (len == 0 || ch < 1 || ch > 255) {
        say("uiconfig: %s ignored, needs \"<field> <top> <bottom> <left> <right> [channel]\"", path);
    } else if (!router || !real_queue) {
        say("uiconfig: not sent, no MessageRouter seen yet (connect Android Auto first)");
    } else {
        d = (unsigned char *)malloc(len);
        if (d) {
            memcpy(d, m, len);
            say("uiconfig: sending UpdateUiConfigRequest on ch %d, field %d insets top %lu bottom %lu left %lu right %lu", ch, field, v[1], v[2], v[3], v[4]);
            dump('o', (unsigned char)ch, 0x8009, d, len, 0);
            pthread_mutex_unlock(&mu);
            real_queue(router, (unsigned char)ch, d, (unsigned)len);   /* takes the buffer */
            return;
        }
    }
    pthread_mutex_unlock(&mu);
}

static void *watch(void *arg)
{
    (void)arg;
    for (;;) {
        usleep(500 * 1000);
        poll_uiconfig(UICONFIG_FILE);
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
#ifndef NAVPROBE_TEST
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &a, watch, NULL) != 0) say("uiconfig: no watcher thread");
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
    record('i', ch, m, len);
    if (!real_route) {
        pthread_mutex_lock(&mu);
        say("in  ch %u: no original MessageRouter::routeMessage, message dropped", ch);
        pthread_mutex_unlock(&mu);
        return -1;
    }
    return real_route(self, ch, buf);
}

__attribute__((visibility("default")))
void _ZN13MessageRouter13queueOutgoingEhPvj(void *self, unsigned char ch, void *data, unsigned int len)
{
    /* before the original: it takes the buffer and may free it */
    if (!router && self) {
        router = self;
        start_watch();
    }
    if (len <= MSG_MAX) record('o', ch, (const unsigned char *)data, len);
    if (!real_queue) {
        pthread_mutex_lock(&mu);
        say("out ch %u: no original MessageRouter::queueOutgoing, message dropped", ch);
        pthread_mutex_unlock(&mu);
        return;
    }
    real_queue(self, ch, data, len);
}

__attribute__((visibility("default")))
void _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj(void *self, unsigned char ch, void *data, unsigned int len)
{
    if (data && len <= MSG_MAX) {
        maybe_version(ch, (unsigned char *)data, len);
        record('o', ch, (const unsigned char *)data, len);
    }
    if (!real_queue_plain) {
        pthread_mutex_lock(&mu);
        say("out ch %u: no original MessageRouter::queueOutgoingUnencrypted, message dropped", ch);
        pthread_mutex_unlock(&mu);
        return;
    }
    real_queue_plain(self, ch, data, len);
}

/* ---- the modern navigation messages (navprobe4) ------------------------ */

/* the first length-delimited field `field` at the top level */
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

/* "600", "1,5", "0.3" -> thousandths (600000, 1500, 300); -1 if not a number */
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

static char last_eta[64];

/* modern ManeuverType (open-android-auto, = Android Maneuver.TYPE_*) -> the
 * legacy NextTurnEnum and TurnSide (1 left, 2 right, 3 unspecified) */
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

/* 0x8006: the first step to the receiver as a legacy 0x8004 */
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
    if (angle >= 0) { out[no++] = 0x30; no += put_varint(out + no, (uint64_t)angle); }
    snprintf(said, nsaid, "manoeuvre %ld -> event %d side %d%s", type, event, side, exitno >= 0 ? ", with exit number" : "");
    return feed(self, ch, 0x8004, out, no);
}

/* 0x8007: the step's distance to the receiver as a legacy 0x8005, the
 * destination's arrival to ETA_FILE */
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
        FILE *f;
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
        /* written in place: rename() does not work in /tmp on the unit (/dev/shmem; navprobe5 left only
         * aa_eta.tmp, A6, 2026-12-08). One short write, the reader takes a line without numbers as nothing */
        f = fopen(ETA_FILE, "w");
        if (f) {
            fputs(line, f);
            fclose(f);
        }
        pthread_mutex_lock(&mu);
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

__attribute__((visibility("default")))
int _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(void *self, unsigned char ch,
                                                                            unsigned short type, void *buf)
{
    int ret;
    const char *how = NULL;
    struct entry *e;
    size_t len;
    const unsigned char *m = io_bytes(buf, &len);
    if (!real_nav_route) {
        pthread_mutex_lock(&mu);
        say("in  ch %u type 0x%04x: no original NavigationStatusEndpoint::routeMessage, message taken", ch, type);
        pthread_mutex_unlock(&mu);
        return 0;
    }
    if (type == 0x8007 && m && len >= 2) {
        ret = take_8007(self, ch, m + 2, len - 2);
        how = "taken here, its step distance went on as 0x8005";
    } else if (type == 0x8006 && m && len >= 2) {
        static char said[96];
        ret = take_8006(self, ch, m + 2, len - 2, said, sizeof said);
        how = said;
    } else if (type == 0x8003 && m && len >= 2 && top_varint(m + 2, len - 2, 1) == 3) {
        static const unsigned char active[] = { 0x08, 0x01 };
        ret = feed(self, ch, 0x8003, active, sizeof active);   /* REROUTING, unknown to it: ACTIVE */
        how = "rerouting, passed on as active";
    } else {
        ret = real_nav_route(self, ch, type, buf);
    }
    pthread_mutex_lock(&mu);
    if (kind[ch] != K_NAV) {
        kind[ch] = K_NAV;
        say("ch %u is the navigation channel", ch);
    }
    e = slot('i', ch, type);
    if (e) {
        if (!e->has_ret || e->ret != ret)
            say("in  ch %u type 0x%04x: %s%s returned %d%s", ch, type, how ? how : "", how ? "; the receiver" : "the navigation endpoint",
                ret, ret == -253 ? " (type unknown to it)" : "");
        e->ret = ret;
        e->has_ret = 1;
    }
    if (type == 0x8006 && how) {
        static char last_said[96];
        if (strcmp(last_said, how) != 0) {
            say("in  ch %u type 0x8006 to 0x8004: %s", ch, how);
            strncpy(last_said, how, sizeof last_said - 1);
        }
    }
    if (ret != 0)
        say("in  ch %u type 0x%04x: error %d not passed up (an error there ends the connection, navprobe3)", ch, type, ret);
    pthread_mutex_unlock(&mu);
    return 0;
}

__attribute__((constructor))
static void navprobe_init(void)
{
    t0 = now_ms();
    last_count = t0;
    started_at = time(NULL);
    kind[0] = K_CONTROL;
    real_nav_route = (nav_route_fn)dlsym(RTLD_NEXT, SYM_NAV_ROUTE);
    real_route = (route_fn)dlsym(RTLD_NEXT, SYM_ROUTE);
    real_queue = (queue_fn)dlsym(RTLD_NEXT, SYM_QUEUE);
    real_queue_plain = (queue_fn)dlsym(RTLD_NEXT, SYM_QUEUE_PLAIN);
    pthread_mutex_lock(&mu);
    say("aa_navprobe " VERSION " loaded in pid %d; originals: MessageRouter::routeMessage %s, "
        "MessageRouter::queueOutgoing %s, MessageRouter::queueOutgoingUnencrypted %s, "
        "NavigationStatusEndpoint::routeMessage %s; version switch %s", (int)getpid(),
        real_route ? "found" : "NOT found", real_queue ? "found" : "NOT found",
        real_queue_plain ? "found" : "NOT found", real_nav_route ? "found" : "NOT found",
        access(VERSION_FILE, F_OK) == 0 ? "ON" : "off");
    pthread_mutex_unlock(&mu);
}

#ifdef NAVPROBE_TEST
/* host test: set the originals by hand (no libautoreceiver on a Mac) */
void navprobe_set_real(nav_route_fn n, route_fn r, queue_fn q, queue_fn qp) { real_nav_route = n; real_route = r; real_queue = q; real_queue_plain = qp; }
void navprobe_poll(void) { poll_uiconfig(UICONFIG_FILE); }
void navprobe_set_start(time_t t) { started_at = t; }
void navprobe_poll_path(const char *p) { poll_uiconfig(p); }
void navprobe_counts(void) { pthread_mutex_lock(&mu); counts("test"); pthread_mutex_unlock(&mu); }
#endif
