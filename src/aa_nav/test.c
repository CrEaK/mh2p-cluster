/* Host test for aa_nav.c: a fake receiver, the cockpit view in files, the log and the bytes checked.
 * Copyright (c) 2026 CrEaK. GPL-3.0-or-later. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef int (*nav_route_fn)(void *self, unsigned char ch, unsigned short type, void *buf);
typedef int (*route_fn)(void *self, unsigned char ch, void *buf);
typedef void (*queue_fn)(void *self, unsigned char ch, void *data, unsigned int len);
void aanav_set_real(nav_route_fn n, route_fn r, queue_fn q, queue_fn qp);
void aanav_poll(void);
void aanav_idle(long ms);
void aanav_age_eta(long ms);
void aanav_advance(long ms);
int _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE(void *, unsigned char, void *);
void _ZN13MessageRouter13queueOutgoingEhPvj(void *, unsigned char, void *, unsigned int);
void _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj(void *, unsigned char, void *, unsigned int);
int _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(void *, unsigned char, unsigned short, void *);
#define ROUTE _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE
#define QUEUE _ZN13MessageRouter13queueOutgoingEhPvj
#define PLAIN _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj
#define NAV _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE

static int fails, n_queue, last_ch, n_nav, auto_answer = 1;
static int in(unsigned char ch, unsigned short type, const unsigned char *pl, size_t n);
static void *last_self;
static unsigned char last_out[128], last_plain[8], nav_pl[64];
static unsigned char prev_out[128];  /* the message before the last one */
static size_t prev_len;
static size_t last_len, nav_n;
static unsigned short nav_type;

static uintptr_t *io_of(void *buf) { return buf ? ((uintptr_t **)buf)[1] : NULL; }
static int fake_nav(void *self, unsigned char ch, unsigned short type, void *buf)
{
    uintptr_t *io = io_of(buf);
    (void)self; (void)ch;
    ++n_nav;
    nav_type = type;
    nav_n = io ? io[3] - io[2] - 2 : 0;
    if (io && nav_n < sizeof nav_pl) memcpy(nav_pl, (const unsigned char *)(io[0] + io[2] + 2), nav_n);
    return (type >= 0x8003 && type <= 0x8005) ? 0 : -253;
}
static int fake_route(void *self, unsigned char ch, void *buf)
{
    uintptr_t *io = io_of(buf);
    const unsigned char *m;
    if (!io) return -1;
    m = (const unsigned char *)(io[0] + io[2]);
    if (ch == 12) return NAV(self, ch, (unsigned short)(m[0] << 8 | m[1]), buf);
    return 0;
}
static void fake_queue(void *self, unsigned char ch, void *data, unsigned int len)
{
    unsigned char echo[128];
    ++n_queue;
    memcpy(prev_out, last_out, sizeof prev_out);
    prev_len = last_len;
    last_self = self;
    last_ch = ch;
    last_len = len;
    memcpy(last_out, data, len < sizeof last_out ? len : sizeof last_out);
    memcpy(echo, data, len < sizeof echo ? len : sizeof echo);
    memset(data, 0xee, len);
    free(data);
    /* the phone answers a 0x8009 with 0x800a and the same config (A6, Pixel 7, navprobe3) */
    if (auto_answer && ch == 14 && len >= 2 && len <= sizeof echo && echo[0] == 0x80 && echo[1] == 0x09)
        in(14, 0x800a, echo + 2, len - 2);
}
static void fake_plain(void *self, unsigned char ch, void *data, unsigned int len)
{
    (void)self; (void)ch;
    memcpy(last_plain, data, len < sizeof last_plain ? len : sizeof last_plain);
    free(data);
}

/* protobuf builder */
struct pb { unsigned char b[512]; size_t n; };
static void pv(struct pb *p, int f, unsigned long v)
{
    p->b[p->n++] = (unsigned char)(f << 3);
    do { p->b[p->n] = (unsigned char)(v & 0x7f); v >>= 7; if (v) p->b[p->n] |= 0x80; p->n++; } while (v);
}
static void pm(struct pb *p, int f, const struct pb *m)
{
    p->b[p->n++] = (unsigned char)(f << 3 | 2);
    p->b[p->n++] = (unsigned char)m->n;      /* all below 128 here */
    memcpy(p->b + p->n, m->b, m->n);
    p->n += m->n;
}

static uintptr_t io_words[4];
static void *sp[2];
static unsigned char raw[1024];
static int in(unsigned char ch, unsigned short type, const unsigned char *pl, size_t n)
{
    raw[3] = (unsigned char)(type >> 8); raw[4] = (unsigned char)type;
    memcpy(raw + 5, pl, n);
    io_words[0] = (uintptr_t)raw; io_words[2] = 3; io_words[3] = 5 + n;
    sp[0] = NULL; sp[1] = io_words;
    return ROUTE((void *)0x1234, ch, sp);
}
static void out(unsigned char ch, unsigned short type, const unsigned char *pl, size_t n)
{
    unsigned char *d = malloc(n + 2);
    d[0] = (unsigned char)(type >> 8); d[1] = (unsigned char)type;
    memcpy(d + 2, pl, n);
    QUEUE((void *)0x1234, ch, d, (unsigned)(n + 2));
}
static void put(const char *path, const char *text)
{
    FILE *f;
    if (!text) { unlink(path); return; }
    f = fopen(path, "w"); fputs(text, f); fclose(f);
}
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "PASS" : "FAIL", what); if (!c) ++fails; }
static char *slurp(const char *p)
{
    static char buf[1 << 18];
    FILE *f = fopen(p, "r");
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    if (f) fclose(f);
    buf[n] = 0;
    return buf;
}
static int real_entry;              /* sd(): the cockpit entry as gal_cluster.so has it (empty stable insets, ui_theme 0) */
static size_t sd_len;               /* sd(): the length of the response as built */
static void sd(int with_cluster, int codec)
{
    struct pb resp = {{0}, 0}, s1 = {{0}, 0}, av1 = {{0}, 0}, vc1 = {{0}, 0}, s14 = {{0}, 0}, av14 = {{0}, 0}, vc14 = {{0}, 0},
              add = {{0}, 0}, ins = {{0}, 0}, s12 = {{0}, 0}, nv = {{0}, 0};
    pv(&vc1, 1, 3); pv(&vc1, 5, 240);
    pv(&av1, 1, 3); pm(&av1, 4, &vc1);
    pv(&s1, 1, 1); pm(&s1, 3, &av1);
    pv(&ins, 1, 315); pv(&ins, 2, 360); pv(&ins, 3, 680); pv(&ins, 4, 680);
    pm(&add, 2, &ins);
    if (real_entry) { struct pb none = {{0}, 0}; pm(&add, 3, &none); pv(&add, 4, 0); }
    pv(&vc14, 1, (unsigned long)codec); pv(&vc14, 5, 145); pm(&vc14, 11, &add);
    pv(&av14, 1, 3); pm(&av14, 4, &vc14); pv(&av14, 6, 1); pv(&av14, 7, 1);
    pv(&s14, 1, 14); pm(&s14, 3, &av14);
    pv(&nv, 1, 0); pv(&nv, 2, 1);
    pv(&s12, 1, 12); pm(&s12, 8, &nv);
    pm(&resp, 1, &s1);
    if (with_cluster) pm(&resp, 1, &s14);
    pm(&resp, 1, &s12);
    sd_len = resp.n + 2;
    out(0, 0x0006, resp.b, resp.n);
}
static int has(const unsigned char *b, size_t n, const unsigned char *x, size_t nx)
{
    size_t i;
    for (i = 0; i + nx <= n; ++i) if (!memcmp(b + i, x, nx)) return 1;
    return 0;
}
/* the last 0x8009: insets { t b l r }, then ui_theme (theme >= 0) and hidden_ui_elements 5 (hide) */
static int sent_ui(unsigned long t, unsigned long b, unsigned long l, unsigned long r, int theme, int hide)
{
    struct pb ins = {{0}, 0}, add = {{0}, 0}, msg = {{0}, 0};
    pv(&ins, 1, t); pv(&ins, 2, b); pv(&ins, 3, l); pv(&ins, 4, r);
    pm(&add, 2, &ins);
    if (theme >= 0) pv(&add, 4, (unsigned long)theme);
    if (hide) pv(&add, 5, 5);
    pm(&msg, 1, &add);
    return last_ch == 14 && last_len == msg.n + 2 && last_out[0] == 0x80 && last_out[1] == 0x09
        && memcmp(last_out + 2, msg.b, msg.n) == 0;
}
/* did the last thing sent to the phone carry these insets: 0x8009 { 1 { 2 { t b l r } } } on ch 14 */
static int sent(unsigned long t, unsigned long b, unsigned long l, unsigned long r)
{
    struct pb ins = {{0}, 0}, add = {{0}, 0}, msg = {{0}, 0};
    pv(&ins, 1, t); pv(&ins, 2, b); pv(&ins, 3, l); pv(&ins, 4, r);
    pm(&add, 2, &ins);
    pm(&msg, 1, &add);
    return last_ch == 14 && last_len == msg.n + 2 && last_out[0] == 0x80 && last_out[1] == 0x09
        && memcmp(last_out + 2, msg.b, msg.n) == 0;
}
/* time passes with the connection busy: settling (1.5 s) and the start delay (3 s) are over, polled every 0.5 s */
static void go(void)
{
    int k;
    aanav_poll();
    for (k = 0; k < 12; ++k) { aanav_advance(500); aanav_poll(); }
}
static void version(void)
{
    static const unsigned char v[] = { 0x00, 0x01, 0x00, 0x01, 0x00, 0x03 };
    unsigned char *d = malloc(6);
    memcpy(d, v, 6);
    PLAIN((void *)0x1234, 0, d, 6);
}

int main(void)
{
    static const unsigned char start[] = { 0x08, 0x00, 0x10, 0x00 };
    char *log;
    int q;
    unlink("aa_arrival"); unlink("aa_insets_off"); unlink("aa_nav.conf"); unlink("aa_eta"); unlink("altscreen.conf"); unlink("aa_hide_turncard"); unlink("aa_turncard_hidden"); unlink("aa_version"); unlink("aa_map_free"); unlink("aa_arrival_line"); unlink("aa_arrival_line_off"); unlink("aa_ack_gate"); unlink("aa_theme_keep");
    put("altscreen_view", NULL); put("altscreen_skin", NULL);
    aanav_set_real(fake_nav, fake_route, fake_queue, fake_plain);

    /* ---- insets for the cockpit view ---- */
    version();
    ok(last_plain[5] == 3, "no aa_arrival: version request 1.3 unchanged");
    put("altscreen_view", "small\n"); put("altscreen_skin", "596 1 SPORT\n");
    go();
    ok(n_queue == 0, "before any connection: nothing sent");
    sd(1, 3);
    q = n_queue;
    go();
    ok(n_queue == q, "cockpit stream not started yet: nothing sent");
    in(14, 0x8001, start, sizeof start);
    go();
    ok(n_queue == q + 1 && last_self == (void *)0x1234 && sent(100, 376, 54, 1386),
       "Performance small view: 0x8009 { 1 { 2 { 100 376 54 1386 } } } on the cockpit's ch 14");
    go();
    ok(n_queue == q + 1, "the same view again: nothing more");
    {
        struct pb ins = {{0}, 0}, add = {{0}, 0}, ans = {{0}, 0}, empty = {{0}, 0};
        pv(&ins, 1, 100); pv(&ins, 2, 376); pv(&ins, 3, 54); pv(&ins, 4, 1386);
        pm(&add, 2, &ins); pm(&add, 3, &empty); pv(&add, 4, 0);
        pm(&ans, 1, &add);
        in(14, 0x800a, ans.b, ans.n);
    }
    put("altscreen_view", "large\n");
    go();
    ok(n_queue == q + 2 && sent(100, 366, 500, 480), "Performance large: CarPlay's 500,155 940x380 as 100 366 500 480 (top always 100)");
    put("aa_map_free", "");             /* TurnBoxSetting: no Audi box over the phone's map */
    go();
    ok(n_queue == q + 3 && sent(100, 396, 500, 200), "Performance large, no box over the map: sport_wide 500,155 1220x350 as 100 396 500 200");
    put("altscreen.conf", "sport_wide=500,155,1300,340\n");
    go();
    ok(n_queue == q + 4 && sent(100, 406, 500, 120), "altscreen.conf sport_wide=500,155,1300,340 (map_area_sport_wide): 100 406 500 120");
    unlink("altscreen.conf");
    put("aa_nav.conf", "sport_wide=90,400,480,210\n");
    go();
    ok(n_queue == q + 5 && sent(90, 400, 480, 210), "aa_nav.conf sport_wide=90,400,480,210: those are sent");
    unlink("aa_nav.conf");
    put("altscreen_view", "small\n");
    go();
    ok(n_queue == q + 6 && sent(100, 376, 54, 1386), "aa_map_free in the Performance small view: the small window as before");
    put("altscreen_skin", "0 0 CLASSIC\n"); put("altscreen_view", "large\n");
    go();
    ok(n_queue == q + 7 && sent(100, 336, 500, 480), "aa_map_free in the classic large map: unchanged");
    put("altscreen_skin", "596 1 SPORT\n");
    go();
    ok(n_queue == q + 8 && sent(100, 396, 500, 200), "back to Performance large: wide again");
    unlink("aa_map_free");
    go();
    ok(n_queue == q + 9 && sent(100, 366, 500, 480), "the box over the map again (aa_map_free gone): sport_large");
    q += 7;
    put("altscreen_skin", "0 0 CLASSIC\n"); put("altscreen_view", "small\n");
    go();
    ok(n_queue == q + 3 && sent(100, 343, 624, 624), "classic big gauges: CarPlay's 624,158 672x400 as 100 343 624 624");
    put("altscreen_view", "large\n");
    go();
    ok(n_queue == q + 4 && sent(100, 336, 500, 480), "classic large map: CarPlay's 500,155 940x410 as 100 336 500 480 (turn card top right, A6)");
    put("altscreen.conf", "# map_area_large\nlarge=400,100,1000,500\nsmall=1500,0,600,100\nsport_large=x\n");
    go();
    ok(n_queue == q + 5 && sent(100, 301, 400, 520), "altscreen.conf large=400,100,1000,500 (map_area_large): 100 301 400 520");
    put("altscreen_view", "small\n");
    go();
    ok(n_queue == q + 6 && sent(100, 343, 624, 624), "altscreen.conf small= beyond the cockpit: left at CarPlay's default");
    unlink("altscreen.conf");
    put("altscreen_skin", "580 1 CBEV\n");
    go();
    ok(n_queue == q + 7 && sent(100, 376, 70, 1370), "CBEV (offset 580) small: the window 16 px further right, as altscreen.so has it");
    put("aa_nav.conf", "sport_small=300,300,100,1000\nsmall=bogus\n");
    go();
    ok(n_queue == q + 8 && sent(300, 300, 100, 1000), "aa_nav.conf sport_small=300,...: those are sent");
    unlink("aa_nav.conf");
    put("aa_insets_off", "");
    put("altscreen_view", "large\n");
    go();
    ok(n_queue == q + 8, "aa_insets_off: nothing sent");
    unlink("aa_insets_off");
    aanav_idle(5000);
    go();
    ok(n_queue == q + 8, "no message for 5 s (connection gone): nothing sent");
    in(14, 0x8001, start, sizeof start);   /* activity again, the phone restarts the stream */
    put("altscreen_skin", "596 1 SPORT\n"); put("altscreen_view", "small\n");
    go();
    ok(n_queue == q + 9 && sent(100, 376, 54, 1386), "the phone restarts the stream in the Performance small view: sent again");
    /* ---- aanav11: turn card and theme are the connection's, field 5 never changes in a running session ---- */
    put("aa_hide_turncard", "");
    go();
    ok(n_queue == q + 9, "aa_hide_turncard in a running session: no 0x8009 for it");
    log = slurp("aa_nav.log");
    ok(strstr(log, "cockpit menu: Google's turn card hidden from the next connection on; in this one it stays shown") != NULL,
       "aa_hide_turncard in a running session: logged as for the next connection");
    put("aa_arrival_line_off", "");
    real_entry = 1; sd(1, 3); real_entry = 0;
    {
        static const unsigned char hide5[] = { 0x28, 0x05 }, dark[] = { 0x20, 0x02 }, empty3[] = { 0x1a, 0x00 };
        ok(last_ch == 0 && last_len == sd_len && has(last_out, last_len, hide5, 2) && has(last_out, last_len, dark, 2)
           && !has(last_out, last_len, empty3, 2),
           "the response's cockpit entry (gal_cluster.so's shape): ui_theme 2, hidden_ui_elements 5 in place of the empty stable insets, same length");
    }
    q = n_queue;
    in(14, 0x8001, start, sizeof start);
    go();
    ok(n_queue == q + 1 && sent_ui(100, 120, 54, 1386, 2, 1),
       "that connection, Performance small, aa_arrival_line_off: 100/120 with ui_theme 2 and field 5");
    unlink("aa_arrival_line_off");      /* the default since aanav9: the line stays, the area's own top */
    go();
    ok(n_queue == q + 2 && sent_ui(334, 376, 54, 1386, 2, 1),
       "default (no aa_arrival_line_off): the area's own top 334 (155 + 179) and bottom 376, ui_theme 2, field 5");
    unlink("aa_hide_turncard");
    go();
    log = slurp("aa_nav.log");
    ok(n_queue == q + 2 && strstr(log, "cockpit menu: Google's turn card shown from the next connection on; in this one it stays hidden") != NULL,
       "the menu's wish gone in the session: field 5 stays, nothing sent, logged");
    put("aa_theme_keep", "");
    real_entry = 1; sd(1, 3); real_entry = 0;
    {
        static const unsigned char auto0[] = { 0x20, 0x00 }, empty3[] = { 0x1a, 0x00 };
        ok(last_ch == 0 && has(last_out, last_len, auto0, 2) && has(last_out, last_len, empty3, 2),
           "aa_theme_keep and no Audi Only: the entry as it was (ui_theme 0, empty stable insets)");
    }
    unlink("aa_theme_keep");
    sd(1, 3);                           /* a plain entry (no theme) for the rest */
    q = n_queue;
    in(14, 0x8001, start, sizeof start);
    go();
    ok(n_queue == q + 1 && sent(100, 376, 54, 1386), "an entry without ui_theme: the 0x8009 carries none");
    put("altscreen_view", NULL);
    go();
    ok(n_queue == q + 1, "no view file: nothing sent");

    /* ---- a 720 stream: every view keeps the connection's insets ---- */
    sd(1, 2);
    q = n_queue;
    in(14, 0x8001, start, sizeof start);
    put("altscreen_view", "small\n");
    go();
    ok(n_queue == q, "stream not 1080, Performance small: the connection's insets, which the phone has, nothing sent");
    put("aa_nav.conf", "small=1,2,3,4\n");
    put("altscreen_skin", "0 0 CLASSIC\n");
    go();
    ok(n_queue == q + 1 && sent(1, 2, 3, 4), "stream not 1080: aa_nav.conf still wins");
    unlink("aa_nav.conf");
    put("altscreen_view", NULL);

    /* ---- pacing (aanav7) ---- */
    put("altscreen_skin", "596 1 SPORT\n"); put("altscreen_view", "large\n");
    sd(1, 3);
    q = n_queue;
    in(14, 0x8001, start, sizeof start);
    aanav_poll();
    aanav_advance(1000); aanav_poll();
    aanav_advance(1000); aanav_poll();
    ok(n_queue == q, "pacing: 2 s after the stream started nothing yet (first 0x8009 not before 3 s)");
    aanav_advance(500); aanav_poll();
    aanav_advance(700); aanav_poll();
    ok(n_queue == q + 1 && sent(100, 366, 500, 480), "pacing: 3.2 s after the stream started, the view held: sent");
    put("altscreen_view", "small\n");
    aanav_poll();
    aanav_advance(500); aanav_poll();
    put("altscreen_view", "large\n");   /* back within 1 s, as XeqS switched */
    aanav_advance(500); aanav_poll();
    aanav_advance(1000); aanav_poll();
    aanav_advance(1000); aanav_poll();
    ok(n_queue == q + 1, "pacing: small and back to large within 1 s: nothing sent (the phone has large)");
    put("altscreen_view", "small\n");
    aanav_poll();
    aanav_advance(1000); aanav_poll();
    ok(n_queue == q + 1, "pacing: small held 1 s: not yet");
    aanav_advance(600); aanav_poll();
    ok(n_queue == q + 2 && sent(100, 376, 54, 1386), "pacing: small held 1.6 s: sent");
    /* no answer: nothing more until it comes, at most 6 s */
    auto_answer = 0;
    put("altscreen_view", "large\n");
    aanav_poll();
    aanav_advance(1600); aanav_poll();
    ok(n_queue == q + 3 && sent(100, 366, 500, 480), "pacing: large sent (the phone does not answer now)");
    put("altscreen_view", "small\n");
    aanav_poll();
    aanav_advance(1000); aanav_poll();
    aanav_advance(1600); aanav_poll();
    ok(n_queue == q + 3, "pacing: no 0x800a yet, 2.6 s after the 0x8009: the next change waits");
    aanav_advance(3500); aanav_poll();
    ok(n_queue == q + 4 && sent(100, 376, 54, 1386), "pacing: still no 0x800a after 6 s: the next change goes out anyway");
    auto_answer = 1;
    {
        struct pb ins = {{0}, 0}, add = {{0}, 0}, ans = {{0}, 0};
        pv(&ins, 1, 100); pv(&ins, 2, 376); pv(&ins, 3, 54); pv(&ins, 4, 1386);
        pm(&add, 2, &ins); pm(&ans, 1, &add);
        in(14, 0x800a, ans.b, ans.n);
    }
    /* a menu change in the session: only the insets follow (aanav11: field 5 is the connection's) */
    put("altscreen_view", "large\n"); put("aa_map_free", "");
    go();
    ok(n_queue == q + 5 && sent(100, 396, 500, 200), "pacing: Phone Only in Performance large: wide insets");
    unlink("aa_map_free"); put("aa_turncard_hidden", "");   /* the menu to Audi Only: box over the map */
    aanav_poll();
    aanav_advance(500); aanav_poll(); aanav_advance(500); aanav_poll(); aanav_advance(600); aanav_poll();
    ok(n_queue == q + 6 && sent(100, 366, 500, 480),
       "pacing: Audi Only after Phone Only in the session: one 0x8009 with the box view's insets, no field 5");
    unlink("aa_turncard_hidden");
    go();
    ok(n_queue == q + 6, "pacing: Audi Only off again: the insets are the same, nothing sent");
    /* a pause on a video channel after a 0x8009 */
    {
        static const unsigned char frame[] = { 0x00, 0x00, 0x00, 0x00 };
        in(1, 0x0000, frame, sizeof frame);
        put("altscreen_view", "small\n");
        go();                           /* sent; nothing on ch 1 for the 6 s of go() */
        in(1, 0x0000, frame, sizeof frame);
    }
    /* aanav10: the video traffic after a 0x8009, both ways */
    {
        static const unsigned char frame[] = { 0x00, 0x00, 0x00, 0x00 };
        static const unsigned char ack[] = { 0x08, 0x00, 0x10, 0x01 };
        int q0 = n_queue, k;
        put("altscreen_view", "large\n");
        for (k = 0; k < 10 && n_queue == q0; ++k) { aanav_advance(500); aanav_poll(); }
        in(14, 0x0000, frame, sizeof frame);
        in(14, 0x0000, frame, sizeof frame);
        out(14, 0x8004, ack, sizeof ack);
        for (k = 0; k < 20; ++k) { aanav_advance(500); aanav_poll(); }
        log = slurp("aa_nav.log");
        ok(n_queue > q0 && strstr(log, "video ch 14 car -> phone 0x8004") == NULL && strstr(log, "video ch 14 phone -> car 0x800a") != NULL,
           "trace: control messages one line each, the car's 0x8004 only counted");
        ok(strstr(log, "video traffic in the ") != NULL && strstr(log, "ch 14 in 0x0000 x2 (") != NULL
           && strstr(log, "ch 14 out 0x8004 x1 (6 bytes") != NULL, "trace: the window's summary per channel, direction and type");
    }
    /* aanav12: the cockpit channel's acknowledgements only as far as pictures came; aanav13: only with aa_ack_gate */
    {
        static const unsigned char ack[] = { 0x08, 0x00, 0x10, 0x01 };
        int q0 = n_queue;
        out(14, 0x8004, ack, sizeof ack);   /* default: the gate is open, all go */
        out(14, 0x8004, ack, sizeof ack);
        out(14, 0x8004, ack, sizeof ack);
        ok(n_queue == q0 + 3, "without aa_ack_gate every acknowledgement on the cockpit channel goes (aanav13)");
        put("aa_ack_gate", "");
        sd(1, 3);
        log = slurp("aa_nav.log");
        ok(strstr(log, "(none dropped: aa_ack_gate not set)") != NULL, "the count logged at the next connection, nothing dropped");
        in(14, 0x0000, ack, sizeof ack);    /* one picture */
        q0 = n_queue;
        out(14, 0x8004, ack, sizeof ack);   /* acknowledges it: goes */
        out(14, 0x8004, ack, sizeof ack);   /* too many: dropped */
        ok(n_queue == q0 + 1, "aa_ack_gate: only as many acknowledgements as pictures came, the rest dropped");
        out(1, 0x8004, ack, sizeof ack);
        ok(n_queue == q0 + 2 && last_ch == 1, "acknowledgements on the main channel: untouched");
        sd(1, 3);
        log = slurp("aa_nav.log");
        ok(strstr(log, "cockpit acknowledgements (the connection before): 1 pictures from the phone, 1 acknowledgements sent, 1 dropped as too many") != NULL,
           "aa_ack_gate: the count logged at the next connection");
        unlink("aa_ack_gate");
        sd(1, 3);
    }
    unlink("altscreen_view");

    /* ---- the navigation channel at 1.3: untouched ---- */
    {
        static const unsigned char s6[] = { 0x0a, 0x04, 0x0a, 0x02, 0x08, 0x01 };
        int r = in(12, 0x8006, s6, sizeof s6);
        ok(r == -253 && nav_type == 0x8006, "no aa_arrival: an unknown type goes to the receiver and its -253 back, as without the library");
    }

    /* ---- aa_arrival: 1.7 and the translation ---- */
    put("aa_arrival", "");
    version();
    ok(last_plain[2] == 0 && last_plain[3] == 4 && last_plain[4] == 0 && last_plain[5] == 3, "aa_arrival: version request sent as 4.3 (aanav5)");
    sd(1, 3);
    {
        static const unsigned char s7[] = { 0x0a, 0x0e, 0x0a, 0x0a, 0x08, 0xd1, 0x04, 0x12, 0x03, '6', '0', '0', 0x18, 0x01, 0x10, 0x63,
            0x12, 0x15, 0x0a, 0x09, 0x08, 0xd8, 0x71, 0x12, 0x02, '1', '5', 0x18, 0x02, 0x12, 0x05, '1', '9', ':', '1', '4', 0x18, 0xd2, 0x08 };
        static const unsigned char l5[] = { 0x08, 0xd1, 0x04, 0x10, 0x63, 0x18, 0xc0, 0xcf, 0x24, 0x20, 0x01 };
        static const unsigned char s6[] = { 0x0a, 0x0e, 0x0a, 0x07, 0x08, 0x22, 0x10, 0x03, 0x18, 0x8e, 0x02, 0x22, 0x03, 0x0a, 0x01, 'A' };
        static const unsigned char l4[] = { 0x0a, 0x01, 'A', 0x10, 0x02, 0x18, 0x0d, 0x28, 0x03, 0x30, 0x8e, 0x02 };
        static const unsigned char rr[] = { 0x08, 0x03 };
        char eta[128] = "";
        FILE *f;
        int r = in(12, 0x8007, s7, sizeof s7);
        ok(r == 0 && nav_type == 0x8005 && nav_n == sizeof l5 && memcmp(nav_pl, l5, sizeof l5) == 0, "0x8007: 0x8005 { 593 m, 99 s, 600 m } to the receiver");
        f = fopen("aa_eta", "r");
        if (f) { if (!fgets(eta, sizeof eta, f)) eta[0] = 0; fclose(f); }
        ok(strcmp(eta, "eta=19:14 seconds=1106 meters=14552 display=15 unit=2\n") == 0, "0x8007: the arrival in aa_eta");
        unlink("aa_eta");
        aanav_poll();
        ok(access("aa_eta", F_OK) != 0, "arrival just written: not written again yet");
        aanav_age_eta(6000);
        in(14, 0x8001, start, sizeof start);    /* the connection is up */
        aanav_poll();
        f = fopen("aa_eta", "r"); eta[0] = 0;
        if (f) { if (!fgets(eta, sizeof eta, f)) eta[0] = 0; fclose(f); }
        ok(strcmp(eta, "eta=19:14 seconds=1106 meters=14552 display=15 unit=2\n") == 0, "standing, no new arrival for 6 s: aa_eta written again, same line");
        unlink("aa_eta");
        aanav_poll();
        ok(access("aa_eta", F_OK) != 0, "and not again within 5 s");
        aanav_age_eta(6000);
        aanav_idle(5000);
        aanav_poll();
        ok(access("aa_eta", F_OK) != 0, "connection gone (no message for 5 s): not written again");
        in(14, 0x8001, start, sizeof start);
        aanav_age_eta(120000);
        aanav_poll();
        ok(access("aa_eta", F_OK) != 0, "last arrival older than two minutes: not written again");
        r = in(12, 0x8007, s7, sizeof s7);    /* a new one */
        unlink("aa_eta");
        {
            static const unsigned char inactive[] = { 0x08, 0x02 };
            r = in(12, 0x8003, inactive, sizeof inactive);
            ok(r == 0 && nav_type == 0x8003 && nav_pl[1] == 0x02, "0x8003 inactive: passed on as it is");
        }
        aanav_age_eta(6000);
        aanav_poll();
        ok(access("aa_eta", F_OK) != 0, "guidance ended (0x8003 inactive): the arrival not written again");
        r = in(12, 0x8007, s7, sizeof s7);
        r = in(12, 0x8006, s6, sizeof s6);
        ok(r == 0 && nav_type == 0x8004 && nav_n == sizeof l4 && memcmp(nav_pl, l4, sizeof l4) == 0, "0x8006 roundabout: 0x8004 event 13, side 2, exit 3, 270 degrees");
        {
            /* TURN_NORMAL_RIGHT without an angle, then with one: angle 0 both times */
            static const unsigned char t8[] = { 0x0a, 0x09, 0x0a, 0x02, 0x08, 0x08, 0x22, 0x03, 0x0a, 0x01, 'B' };
            static const unsigned char t8a[] = { 0x0a, 0x0c, 0x0a, 0x05, 0x08, 0x08, 0x18, 0xd2, 0x01, 0x22, 0x03, 0x0a, 0x01, 'B' };
            static const unsigned char l8[] = { 0x0a, 0x01, 'B', 0x10, 0x02, 0x18, 0x04, 0x30, 0x00 };
            r = in(12, 0x8006, t8, sizeof t8);
            ok(r == 0 && nav_type == 0x8004 && nav_n == sizeof l8 && memcmp(nav_pl, l8, sizeof l8) == 0,
               "0x8006 right turn without an angle: 0x8004 event 4, side 2, angle 0 (not left out: -1 drew it straight)");
            r = in(12, 0x8006, t8a, sizeof t8a);
            ok(r == 0 && nav_n == sizeof l8 && memcmp(nav_pl, l8, sizeof l8) == 0, "0x8006 right turn with an angle 210: angle 0 all the same");
        }
        r = in(12, 0x8003, rr, sizeof rr);
        ok(r == 0 && nav_type == 0x8003 && nav_pl[1] == 0x01, "0x8003 rerouting: passed on as active");
        r = in(12, 0x8008, rr, sizeof rr);
        ok(r == 0, "unknown 0x8008: -253 not passed up");
    }
    unlink("aa_arrival");
    version();
    ok(last_plain[5] == 3, "switch gone: the next connection asks as 1.3 again");
    put("aa_version", "4.3\n");
    version();
    ok(last_plain[2] == 0 && last_plain[3] == 4 && last_plain[4] == 0 && last_plain[5] == 3, "aa_version 4.3 (trial): version request sent as 4.3, without aa_arrival");
    {
        static const unsigned char t8[] = { 0x0a, 0x09, 0x0a, 0x02, 0x08, 0x08, 0x22, 0x03, 0x0a, 0x01, 'B' };
        int r = in(12, 0x8006, t8, sizeof t8);
        ok(r == 0 && nav_type == 0x8004, "aa_version 4.3: the modern messages translated as at 1.7");
    }
    put("aa_version", "x\n");
    version();
    ok(last_plain[3] == 1 && last_plain[5] == 3, "aa_version unreadable: 1.3 as without it");
    unlink("aa_version");

    /* ---- a connection without the cockpit sink ---- */
    put("altscreen_view", "small\n"); put("altscreen_skin", "596 1 SPORT\n");
    sd(0, 3);
    q = n_queue;
    in(14, 0x8001, start, sizeof start);
    aanav_poll();
    ok(n_queue == q, "no cockpit sink in the response: nothing sent");

    log = slurp("aa_nav.log");
    fputs("--- log\n", stdout); fputs(log, stdout); fputs("---\n", stdout);
    ok(strstr(log, "aa_nav aanav13 in pid") != NULL, "start line");
    ok(strstr(log, "; Google's arrival line below the cockpit (bottom 120, aa_arrival_line_off)") != NULL && strstr(log, "; the area's own top and bottom, Google's arrival line stays") != NULL, "Audi Only insets logged");
    ok(strstr(log, "new connection: cockpit on ch 14, its insets from the response: top 315 bottom 360 left 680 right 680 (field 2); stream 1920x1080, the views get CarPlay's areas") != NULL
       && strstr(log, "stream not 1920x1080 (codec_resolution not 3), every view keeps these insets") != NULL, "the connection's insets and stream read from the response");
    ok(strstr(log, "cockpit view: Performance, small") != NULL && strstr(log, "insets for \"Performance, small\" to the phone: top 100 bottom 376 left 54 right 1386 (0x8009 on ch 14)") != NULL, "view and insets logged");
    ok(strstr(log, "the phone answered 0x800a after ") != NULL && strstr(log, " ms: top 100 bottom 376 left 54 right 1386\n") != NULL, "the phone's answer logged");
    ok(strstr(log, "video channels of this connection (counted for pauses): 1 14") != NULL, "video channels logged");
    ok(strstr(log, "no 0x800a from the phone ") != NULL && strstr(log, " ms after the 0x8009; nothing more is sent until it comes or 6 s pass") != NULL
       && strstr(log, "still no 0x800a after ") != NULL, "missing answer logged");
    ok(strstr(log, "turn card for ") == NULL, "no split send any more (field 5 never changes in a session)");
    ok(strstr(log, "cockpit entry at the connection: ui_theme 2 (dark) (was 0, set to dark); Google's turn card hidden for this connection") != NULL
       && strstr(log, "cockpit entry at the connection: ui_theme 0 (aa_theme_keep); Google's turn card shown for this connection") != NULL
       && strstr(log, "cockpit entry at the connection: ui_theme none; Google's turn card shown for this connection") != NULL,
       "the cockpit entry logged at each connection");
    ok(strstr(log, "video ch 1: nothing from the phone for ") != NULL && strstr(log, "video ch 1: the phone sends again after ") != NULL, "video pause and its end logged");
    ok(strstr(log, "version request 1.3 sent as 4.3 (aa_arrival: Android Auto's arrival time; Google's turn card can be hidden)") != NULL && strstr(log, "modern navigation messages (1.6 or later asked)") != NULL, "4.3 logged");
    ok(strstr(log, "turn: manoeuvre 34 -> event 13 side 2 angle 270, with exit number") != NULL
       && strstr(log, "turn: manoeuvre 8 -> event 4 side 2 angle 0\n") != NULL && strstr(log, "arrival: eta=19:14") != NULL && strstr(log, "step: 593 m, 99 s") != NULL, "translation, arrival and step logged");
    ok(strstr(log, "no cockpit sink in the service discovery response") != NULL, "no cockpit sink logged");
    ok(strstr(log, "(0x8009 on ch 14); hidden_ui_elements 5 as at the connection, the car shows the turn") != NULL
       && strstr(log, "version request 1.3 sent as 4.3 (aa_version, trial); modern navigation messages translated") != NULL, "hiding and aa_version logged");
    ok(strstr(log, "arrival: no new one from the phone for 6 s, ./aa_eta written again (every 5 s, up to 120 s after the last)") != NULL, "rewriting the arrival logged once");
    printf(fails ? "FAILED %d\n" : "all ok\n", fails);
    return fails != 0;
}
