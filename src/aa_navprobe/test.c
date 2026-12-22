/* Host test for aa_navprobe.c (navprobe2): a fake receiver for the three
 * functions, built messages in both directions, the log checked.
 * Copyright (c) 2026 CrEaK. GPL-3.0-or-later. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef int (*nav_route_fn)(void *self, unsigned char ch, unsigned short type, void *buf);
typedef int (*route_fn)(void *self, unsigned char ch, void *buf);
typedef void (*queue_fn)(void *self, unsigned char ch, void *data, unsigned int len);
void navprobe_set_real(nav_route_fn n, route_fn r, queue_fn q, queue_fn qp);
void navprobe_counts(void);
void navprobe_poll(void);
void navprobe_poll_path(const char *p);
void navprobe_set_start(time_t t);
#include <time.h>
#include <sys/stat.h>
void _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj(void *, unsigned char, void *, unsigned int);
#define QUEUE_PLAIN _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj
int _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(void *, unsigned char, unsigned short, void *);
int _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE(void *, unsigned char, void *);
void _ZN13MessageRouter13queueOutgoingEhPvj(void *, unsigned char, void *, unsigned int);
#define NAV_ROUTE _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE
#define ROUTE _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE
#define QUEUE _ZN13MessageRouter13queueOutgoingEhPvj

/* four of the receiver's field numbers, as libautoreceiver.so exports them;
 * the rest fall back to the usual values */
const int _ZN24ServiceDiscoveryResponse20kServicesFieldNumberE = 1;
const int _ZN7Service14kIdFieldNumberE = 1;
const int _ZN7Service28kMediaSinkServiceFieldNumberE = 3;
const int _ZN7Service35kNavigationStatusServiceFieldNumberE = 8;

static int fails, n_route, n_queue, n_nav, n_plain, last_ch;
static void *last_self;
static unsigned char last_plain[16];
static unsigned char last_sent[96];
static size_t last_sent_len;
static size_t last_len;
static unsigned char last_out[64];

static uintptr_t *io_of(void *buf) { return buf ? ((uintptr_t **)buf)[1] : NULL; }

/* the originals: the router hands navigation messages to the endpoint */
static unsigned short nav_type;
static unsigned char nav_pl[64];
static size_t nav_n;
static int fake_nav(void *self, unsigned char ch, unsigned short type, void *buf)
{
    {
        uintptr_t *io = io_of(buf);
        nav_type = type;
        nav_n = io ? io[3] - io[2] - 2 : 0;
        if (io && nav_n < sizeof nav_pl) memcpy(nav_pl, (const unsigned char *)(io[0] + io[2] + 2), nav_n);
    }
    (void)self; (void)ch; (void)buf;
    ++n_nav;
    return (type >= 0x8003 && type <= 0x8005) ? 0 : -253;
}
static int fake_route(void *self, unsigned char ch, void *buf)
{
    uintptr_t *io = io_of(buf);
    const unsigned char *m;
    ++n_route;
    if (!io) return -1;
    m = (const unsigned char *)(io[0] + io[2]);
    last_len = io[3] - io[2];
    if (ch == 9) return NAV_ROUTE(self, ch, (unsigned short)(m[0] << 8 | m[1]), buf);
    return 0;
}
static void fake_plain(void *self, unsigned char ch, void *data, unsigned int len)
{
    (void)self; (void)ch;
    ++n_plain;
    memcpy(last_plain, data, len < sizeof last_plain ? len : sizeof last_plain);
    free(data);
}
static void fake_queue(void *self, unsigned char ch, void *data, unsigned int len)
{
    ++n_queue;
    last_self = self;
    last_ch = ch;
    memcpy(last_out, data, len < sizeof last_out ? len : sizeof last_out);
    memcpy(last_sent, data, len < sizeof last_sent ? len : sizeof last_sent);
    last_sent_len = len;
    memset(data, 0xee, len);    /* the router may reuse or free it */
    free(data);
}

/* shared_ptr { ?, IoBuffer* }, IoBuffer { base, ?, start, end } */
static uintptr_t io_words[4];
static void *sp[2];
static unsigned char raw[4096];

static int in(unsigned char ch, unsigned short type, const unsigned char *payload, size_t n)
{
    size_t off = 5;     /* the message does not start at the buffer's base */
    raw[off] = (unsigned char)(type >> 8);
    raw[off + 1] = (unsigned char)type;
    memcpy(raw + off + 2, payload, n);
    io_words[0] = (uintptr_t)raw;
    io_words[2] = off;
    io_words[3] = off + 2 + n;
    sp[0] = NULL;
    sp[1] = io_words;
    return ROUTE((void *)0x1234, ch, sp);
}

static void out(unsigned char ch, unsigned short type, const unsigned char *payload, size_t n)
{
    unsigned char *d = malloc(n + 2);
    d[0] = (unsigned char)(type >> 8);
    d[1] = (unsigned char)type;
    memcpy(d + 2, payload, n);
    QUEUE((void *)0x1234, ch, d, (unsigned)(n + 2));
}

static void ok(int c, const char *what) { printf("%s  %s\n", c ? "PASS" : "FAIL", what); if (!c) ++fails; }

static char *slurp(const char *p)
{
    FILE *f = fopen(p, "r");
    static char buf[1 << 20];
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    if (f) fclose(f);
    buf[n] = 0;
    return buf;
}

int main(void)
{
    /* service discovery response: ch 1 video sink, ch 4 sensors, ch 9 navigation, ch 14 cockpit video */
    static const unsigned char sd[] = {
        0x0a, 0x06, 0x08, 0x01, 0x1a, 0x02, 0x08, 0x03,        /* 1 { 1=1 3{ 1=3 } }  */
        0x0a, 0x06, 0x08, 0x04, 0x12, 0x02, 0x08, 0x01,        /* 1 { 1=4 2{ 1=1 } }  */
        0x0a, 0x06, 0x08, 0x09, 0x42, 0x02, 0x08, 0x64,        /* 1 { 1=9 8{ 1=100 } } */
        0x0a, 0x08, 0x08, 0x0e, 0x1a, 0x04, 0x08, 0x03, 0x38, 0x01, /* 1 { 1=14 3{ 1=3 7=1 } } */
        0x12, 0x04, 'A', 'u', 'd', 'i' };
    static const unsigned char version[] = { 0x00, 0x01, 0x00, 0x07, 0x00, 0x00 };
    static const unsigned char turn[] = { 0x0a, 0x0c, 'A','n','g','e','r','s','t','r','a',0xc3,0x9f,'e', 0x10, 0x02, 0x18, 0x0d };
    static const unsigned char dist[] = { 0x08, 0x78, 0x10, 0x09 };
    static const unsigned char state[] = { 0x12, 0x0f, 0x08, 0xb6, 0x07, 0x12, 0x07, '5',':','5','2',' ','P','M', 0x18, 0xb4, 0x01, 0x20, 0x01 };
    static const unsigned char focus[] = { 0x08, 0x01, 0x10, 0x00 };          /* video focus request */
    static const unsigned char ack[] = { 0x08, 0x00, 0x10, 0x01 };
    static const unsigned char frame[] = { 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0x65, 0x88 };
    static const unsigned char gps[] = { 0x0a, 0x08, 0x08, 0x95, 0x9a, 0xef, 0x3a, 0x10, 0x01, 0x18 };
    int k, r;
    char *log;

    unlink("aa_navprobe.log");
    navprobe_set_real(fake_nav, fake_route, fake_queue, fake_plain);

    /* the version request: unchanged without the switch, the minor from it with */
    {
        static const unsigned char vreq[] = { 0x00, 0x01, 0x00, 0x01, 0x00, 0x03 };
        unsigned char *d = malloc(6);
        FILE *f;
        memcpy(d, vreq, 6);
        unlink("aa_navprobe_version");
        QUEUE_PLAIN((void *)0x77, 0, d, 6);
        ok(n_plain == 1 && memcmp(last_plain, vreq, 6) == 0, "version request without the switch: 1.3 unchanged");
        f = fopen("aa_navprobe_version", "w"); fputs("7\n", f); fclose(f);
        d = malloc(6); memcpy(d, vreq, 6);
        QUEUE_PLAIN((void *)0x77, 0, d, 6);
        ok(n_plain == 2 && last_plain[4] == 0 && last_plain[5] == 7 && last_plain[3] == 1, "version request with the switch 7: sent as 1.7");
        f = fopen("aa_navprobe_version", "w"); fputs("x\n", f); fclose(f);
        d = malloc(6); memcpy(d, vreq, 6);
        QUEUE_PLAIN((void *)0x77, 0, d, 6);
        ok(n_plain == 3 && last_plain[5] == 3, "version switch with rubbish: 1.3 unchanged");
        unlink("aa_navprobe_version");
        d = malloc(9); memcpy(d, "\x00\x03hello", 7);
        QUEUE_PLAIN((void *)0x77, 0, d, 7);
        ok(n_plain == 4 && memcmp(last_plain, "\x00\x03hello", 7) == 0, "other unencrypted messages: passed on unchanged");
    }
    /* uiconfig before any MessageRouter call: refused */
    {
        FILE *f = fopen("aa_navprobe_uiconfig", "w"); fputs("2 315 360 500 500\n", f); fclose(f);
        navprobe_poll();
        ok(access("aa_navprobe_uiconfig", F_OK) != 0 && n_queue == 0, "uiconfig before Android Auto: file taken, nothing sent");
    }

    /* before the service discovery: the hook's video channels count as such */
    in(14, 0x8007, focus, sizeof focus);
    out(0, 0x0001, version, 4);
    in(0, 0x0002, version, sizeof version);
    out(0, 0x0006, sd, sizeof sd);
    ok(n_queue == 2 && last_out[0] == 0x00 && last_out[1] == 0x06 && last_out[2] == 0x0a, "service discovery response goes on to the original unchanged");
    r = in(9, 0x8004, turn, sizeof turn);
    ok(r == 0 && n_nav == 1 && last_len == sizeof turn + 2, "0x8004: router, then endpoint, payload intact");
    r = in(9, 0x8006, state, sizeof state);
    ok(r == 0 && n_nav == 1, "0x8006: taken by the hook, not passed to the receiver, 0 back");
    {
        /* 0x8007 as the Pixel 7 sent it at the route start (navprobe3 log) */
        static const unsigned char s7[] = { 0x0a, 0x07, 0x0a, 0x05, 0x12, 0x01, '0', 0x18, 0x01,
            0x12, 0x15, 0x0a, 0x09, 0x08, 0xd8, 0x71, 0x12, 0x02, '1', '5', 0x18, 0x02,
            0x12, 0x05, '1', '9', ':', '1', '4', 0x18, 0xd2, 0x08 };
        /* with a step 593 m, "600", metres, 99 s: the legacy 0x8005 the phone sent at 1.3 */
        static const unsigned char s7b[] = { 0x0a, 0x0e, 0x0a, 0x0a, 0x08, 0xd1, 0x04, 0x12, 0x03, '6', '0', '0', 0x18, 0x01, 0x10, 0x63 };
        static const unsigned char l5a[] = { 0x08, 0x00, 0x10, 0x00, 0x18, 0x00, 0x20, 0x01 };
        static const unsigned char l5b[] = { 0x08, 0xd1, 0x04, 0x10, 0x63, 0x18, 0xc0, 0xcf, 0x24, 0x20, 0x01 };
        static const unsigned char reroute[] = { 0x08, 0x03 };
        char eta[128] = "";
        FILE *f;
        r = in(9, 0x8007, s7, sizeof s7);
        ok(r == 0 && n_nav == 2 && nav_type == 0x8005 && nav_n == sizeof l5a && memcmp(nav_pl, l5a, sizeof l5a) == 0,
           "0x8007 at the route start: 0 back, 0x8005 { 0 m, 0 s, \"0\", metres } to the receiver");
        f = fopen("aa_eta", "r");
        if (f) { if (!fgets(eta, sizeof eta, f)) eta[0] = 0; fclose(f); }
        ok(strcmp(eta, "eta=19:14 seconds=1106 meters=14552 display=15 unit=2\n") == 0, "0x8007: the arrival in the file");
        r = in(9, 0x8007, s7b, sizeof s7b);
        ok(r == 0 && n_nav == 3 && nav_type == 0x8005 && nav_n == sizeof l5b && memcmp(nav_pl, l5b, sizeof l5b) == 0,
           "0x8007 with 593 m, \"600\", 99 s: byte for byte the 0x8005 the phone sends at 1.3");
        r = in(9, 0x8003, reroute, sizeof reroute);
        ok(r == 0 && n_nav == 4 && nav_type == 0x8003 && nav_n == 2 && nav_pl[0] == 0x08 && nav_pl[1] == 0x01, "0x8003 rerouting: passed on as active");
        r = in(9, 0x8008, reroute, sizeof reroute);
        ok(r == 0 && n_nav == 5 && nav_type == 0x8008, "unknown 0x8008: the receiver's -253 not passed up");
    }
    {
        /* 0x8006 as the Pixel 7 sent it at 1.7, parked (navprobe4 log), destination made up */
        static const unsigned char s6[] = { 0x0a, 0x33,
            0x0a, 0x02, 0x08, 0x01,
            0x12, 0x17, 0x0a, 0x15, 'R','i','c','h','t','u','n','g',' ','A','p','o','l','l','o','n','i','a','w','e','g',
            0x22, 0x17, 0x0a, 0x15, 'R','i','c','h','t','u','n','g',' ','A','p','o','l','l','o','n','i','a','w','e','g',
            0x12, 0x05, 0x0a, 0x03, 'Z','i','e' };
        static const unsigned char l4a[] = { 0x0a, 0x15, 'R','i','c','h','t','u','n','g',' ','A','p','o','l','l','o','n','i','a','w','e','g', 0x10, 0x03, 0x18, 0x01 };
        /* a roundabout, counter-clockwise, 3rd exit, 270 degrees, road "A" */
        static const unsigned char s6b[] = { 0x0a, 0x0e, 0x0a, 0x07, 0x08, 0x22, 0x10, 0x03, 0x18, 0x8e, 0x02, 0x22, 0x03, 0x0a, 0x01, 'A' };
        static const unsigned char l4b[] = { 0x0a, 0x01, 'A', 0x10, 0x02, 0x18, 0x0d, 0x28, 0x03, 0x30, 0x8e, 0x02 };
        /* a right turn with only the instruction text */
        static const unsigned char s6c[] = { 0x0a, 0x09, 0x0a, 0x02, 0x08, 0x08, 0x12, 0x03, 0x0a, 0x01, 'B' };
        static const unsigned char l4c[] = { 0x0a, 0x01, 'B', 0x10, 0x02, 0x18, 0x04 };
        /* a manoeuvre type nobody knows yet */
        static const unsigned char s6d[] = { 0x0a, 0x04, 0x0a, 0x02, 0x08, 0x63 };
        static const unsigned char l4d[] = { 0x0a, 0x00, 0x10, 0x03, 0x18, 0x00 };
        int k0 = n_nav;
        r = in(9, 0x8006, s6, sizeof s6);
        ok(r == 0 && n_nav == k0 + 1 && nav_type == 0x8004 && nav_n == sizeof l4a && memcmp(nav_pl, l4a, sizeof l4a) == 0,
           "0x8006 parked: 0x8004 { road, side 3, event 1 depart } to the receiver");
        r = in(9, 0x8006, s6b, sizeof s6b);
        ok(r == 0 && nav_type == 0x8004 && nav_n == sizeof l4b && memcmp(nav_pl, l4b, sizeof l4b) == 0,
           "0x8006 roundabout CCW, 3rd exit, 270: event 13, side 2, number 3, angle 270");
        r = in(9, 0x8006, s6c, sizeof s6c);
        ok(r == 0 && nav_type == 0x8004 && nav_n == sizeof l4c && memcmp(nav_pl, l4c, sizeof l4c) == 0,
           "0x8006 right turn, road from the instruction: event 4, side 2");
        r = in(9, 0x8006, s6d, sizeof s6d);
        ok(r == 0 && nav_type == 0x8004 && nav_n == sizeof l4d && memcmp(nav_pl, l4d, sizeof l4d) == 0,
           "0x8006 unknown manoeuvre: event 0, side 3, empty road (the one required field is there)");
    }
    for (k = 0; k < 600; ++k) in(9, 0x8005, dist, sizeof dist);
    for (k = 0; k < 900; ++k) { in(14, 0x0000, frame, sizeof frame); out(14, 0x8004, ack, sizeof ack); }
    in(4, 0x8003, gps, sizeof gps);
    out(4, 0x8003, gps, sizeof gps);
    out(0, 0x0003, gps, sizeof gps);   /* TLS handshake */
    in(14, 0x8008, focus, sizeof focus);
    /* uiconfig: the cockpit's channel from the service discovery, then an explicit channel */
    {
        static const unsigned char want[] = { 0x80, 0x09, 0x0a, 0x0e, 0x12, 0x0c, 0x08, 0xbb, 0x02, 0x10, 0xe8, 0x02, 0x18, 0xf4, 0x03, 0x20, 0xf4, 0x03 };
        int before = n_queue;
        FILE *f = fopen("aa_navprobe_uiconfig", "w"); fputs("2 315 360 500 500\n", f); fclose(f);
        navprobe_poll();
        ok(n_queue == before + 1 && last_ch == 14 && last_self == (void *)0x1234 && last_sent_len == sizeof want && memcmp(last_sent, want, sizeof want) == 0,
           "uiconfig: 0x8009 { 1 { 2 { 315 360 500 500 } } } on the cockpit's channel 14, to the router seen");
        ok(access("aa_navprobe_uiconfig", F_OK) != 0, "uiconfig: the file is gone after sending");
        f = fopen("aa_navprobe_uiconfig", "w"); fputs("1 0 0 0 0 1", f); fclose(f);
        navprobe_poll();
        ok(n_queue == before + 2 && last_ch == 1 && last_sent[5] == 0x08 && last_sent[4] == 0x0a, "uiconfig: field 1, zeros, channel 1 as asked");
        f = fopen("aa_navprobe_uiconfig", "w"); fputs("2 315 360", f); fclose(f);
        navprobe_poll();
        ok(n_queue == before + 2, "uiconfig: too few numbers, nothing sent");
        navprobe_poll();
        ok(n_queue == before + 2, "uiconfig: no file, nothing sent");
        /* a file from before this gal started: left alone */
        {
            int before2 = n_queue;
            FILE *g = fopen("aa_navprobe_uiconfig", "w"); fputs("2 9 9 9 9", g); fclose(g);
            navprobe_set_start(time(NULL) + 100);
            navprobe_poll();
            ok(n_queue == before2 && access("aa_navprobe_uiconfig", F_OK) == 0, "uiconfig: a file older than the start of this gal is left alone");
            navprobe_set_start(0);
            unlink("aa_navprobe_uiconfig");
        }
        /* a file gal cannot delete: sent once only */
        mkdir("ro", 0755);
        f = fopen("ro/aa_navprobe_uiconfig", "w"); fputs("2 1 2 3 4", f); fclose(f);
        chmod("ro", 0555);
        navprobe_poll_path("ro/aa_navprobe_uiconfig");
        navprobe_poll_path("ro/aa_navprobe_uiconfig");
        navprobe_poll_path("ro/aa_navprobe_uiconfig");
        ok(n_queue == before + 3, "uiconfig: a file that cannot be deleted is sent once, not again and again");
        chmod("ro", 0755); unlink("ro/aa_navprobe_uiconfig"); rmdir("ro");
    }
    io_words[3] = io_words[2] + 1000000; /* broken layout */
    r = ROUTE(NULL, 3, sp);
    ok(r == 0 || r == -1, "a message too long to be real: still passed on");
    r = ROUTE(NULL, 3, NULL);
    ok(r == -1 && n_route == 4 + 4 + 4 + 600 + 900 + 2 + 2   /* 4 single ones, 0x8007 twice, 0x8003, 0x8008, 0x8005, frames, ch 4 and 0x8008, the two broken */, "no buffer at all: still passed on");
    navprobe_counts();

    log = slurp("aa_navprobe.log");
    fputs("--- log (head)\n", stdout);
    fwrite(log, 1, strlen(log) > 3000 ? 3000 : strlen(log), stdout);
    fputs("\n---\n", stdout);
    ok(strstr(log, "in  ch 14 type 0x8007 #1, 6 bytes") != NULL, "before the service discovery: ch 14 in full");
    ok(strstr(log, "in  ch 0 type 0x0002 #1, 8 bytes") != NULL && strstr(log, "hex 00 02 00 01 00 07 00 00") != NULL, "the phone's version answer in hex");
    ok(strstr(log, "field numbers: 4 of 14 read from the receiver (services 1, id 1, media sink 3, navigation 8)") != NULL, "field numbers read where exported");
    ok(strstr(log, "service discovery response: channels ch1=media sink ch4=sensors ch9=navigation ch14=media sink(cluster)") != NULL, "which channel is which, the cockpit's marked");
    ok(strstr(log, "version request 1.3, sent as 1.7 (switch") != NULL && strstr(log, "version request 1.3, unchanged") != NULL, "version switch logged");
    ok(strstr(log, "uiconfig: not sent, no MessageRouter seen yet") != NULL && strstr(log, "uiconfig: sending UpdateUiConfigRequest on ch 14, field 2 insets top 315 bottom 360 left 500 right 500") != NULL && strstr(log, "ignored, needs") != NULL, "uiconfig logged");
    ok(strstr(log, "fields 1{ 1=1 3{ 1=3 } } 1{ 1=4 2{ 1=1 } }") != NULL && strstr(log, "2=\"Audi\"") != NULL, "service discovery response decoded");
    ok(strstr(log, "1=\"Angerstraße\" 2=2 3=13") != NULL, "0x8004 decoded with the street name");
    ok(strstr(log, "2{ 1=950 2=\"5:52 PM\" 3=180 } 4=1") != NULL, "0x8006 decoded: nested fields, the time as text");
    ok(strstr(log, "type 0x8006 to 0x8004: no step in it") != NULL && strstr(log, "type 0x8006 to 0x8004: manoeuvre 34 -> event 13 side 2, with exit number") != NULL, "0x8006: the translation logged");
    ok(strstr(log, "arrival: eta=19:14 seconds=1106 meters=14552 display=15 unit=2") != NULL, "arrival logged");
    ok(strstr(log, "step: 0 m, 0 s, shown 0/1000 unit 1 (no seconds from the phone)") != NULL && strstr(log, "step: 593 m, 99 s, shown 600000/1000 unit 1\n") != NULL, "step distance changes logged");
    ok(strstr(log, "type 0x8008: error -253 not passed up") != NULL, "error not passed up: said so");
    ok(strstr(log, "in  ch 9 type 0x8005 #20,") != NULL && strstr(log, "in  ch 9 type 0x8005 #21,") == NULL && strstr(log, "in  ch 9 type 0x8005 #500,") != NULL, "0x8005: the first 20, then every 500th");
    ok(strstr(log, "in  ch 14 type 0x0000: first one, 16 bytes (counted only)") != NULL && strstr(log, "in  ch 14 type 0x0000 #") == NULL, "video frames: counted only");
    ok(strstr(log, "out ch 14 type 0x8004 #20,") != NULL && strstr(log, "out ch 14 type 0x8004 #21,") == NULL, "video acknowledgements: the first 20");
    ok(strstr(log, "in  ch 14 type 0x8008 #1,") != NULL, "video focus on the cockpit channel in full");
    ok(strstr(log, "in  ch 4 type 0x8003: first one") != NULL && strstr(log, "out ch 4 type 0x8003: first one") != NULL && strstr(log, "08 95 9a ef 3a") == NULL, "sensor channel: counted only, no position in the log");
    ok(strstr(log, "out ch 0 type 0x0003: first one") != NULL, "TLS handshake: counted only");
    ok(strstr(log, "in9.8005=600(ret 0)") != NULL && strstr(log, "in9.8006=5(ret 0)") != NULL && strstr(log, "out14.8004=900") != NULL && strstr(log, "in14.0000=900") != NULL, "counts per direction, channel and type");
    printf(fails ? "FAILED %d\n" : "all ok\n", fails);
    return fails != 0;
}
