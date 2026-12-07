/*
 * maneuver_demo - test driver for maneuver_render, without a phone or a route.
 *
 * Listens on 127.0.0.1:19800 like the Java side will, waits for maneuver_render
 * to connect and plays a fixed set of turns: left and right at a T-junction, a
 * roundabout to the right and to the left, and the destination, each with the
 * arrow filling from level 16 to 0. With --snap it asks the renderer for a
 * picture at level 8 and 0 of every turn (PPM files in the renderer's working
 * directory, snap_NNN_<label>.ppm).
 *
 * It also sends the distance to the turn as text (CMD_TEXT), 300 m counting
 * down with the fill, laid out for the window it is meant for.
 *
 *   maneuver_demo [--loops=N] [--snap] [--keep] [--layout=box|hud] [--gap=S]
 *     --loops=N   play the set N times (default 1, 0 = until stopped)
 *     --snap      save pictures
 *     --keep      leave the renderer running at the end (default: shut it down)
 *     --layout=   box: 294x160, the lower half of the cockpit box, "in 300 m"
 *                 hud: 480x240, the head-up window, "300 m"
 *     --gap=S     before every turn and at the end: CMD_CLEAR, then S seconds
 *                 without a turn (in the cockpit box: Audi's box, mirrored)
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "protocol.h"
#include "text.h"

#define ICON_TURN       2
#define ICON_ROUNDABOUT 6
#define ICON_ARRIVED    7
#define FLAG_PROGRESS_EXT 0x20

typedef struct {
    const char *label;
    int icon, direction, angle;     /* angle in degrees, positive = right */
    int nroads;
    int roads[6];
} demo_turn_t;

static const demo_turn_t TURNS[] = {
    { "links",         ICON_TURN,       0, -90, 2, { -90, 90 } },
    { "rechts",        ICON_TURN,       0,  90, 2, { -90, 90 } },
    { "kr_rechts",      ICON_ROUNDABOUT, 0,  90, 4, { -90, 0, 90, 180 } },
    { "kr_links",       ICON_ROUNDABOUT, 0, -90, 4, { -90, 0, 90, 180 } },
    { "ziel",          ICON_ARRIVED,    1,   0, 0, { 0 } },
};

static int g_fd = -1;

static void sleep_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) { }
}

static int send_pkt(const unsigned char *p) {
    size_t off = 0;
    while (off < CR_PKT_SIZE) {
        ssize_t n = send(g_fd, p + off, CR_PKT_SIZE - off, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            fprintf(stderr, "maneuver_demo: renderer gone\n");
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

static void be16(unsigned char *p, int v) {
    p[0] = (unsigned char)((v >> 8) & 0xff);
    p[1] = (unsigned char)(v & 0xff);
}

static int send_maneuver(const demo_turn_t *t) {
    unsigned char p[CR_PKT_SIZE];
    unsigned char *pl = p + 2;
    int i;
    memset(p, 0, sizeof(p));
    p[0] = CMD_MANEUVER;
    p[1] = MAN_FLAG_PROGRESS | FLAG_PROGRESS_EXT;
    pl[0] = (unsigned char)t->icon;
    pl[1] = (unsigned char)(t->direction & 0xff);
    be16(pl + 2, t->angle);
    pl[4] = 0;                               /* right-hand traffic */
    pl[5] = (unsigned char)t->nroads;
    for (i = 0; i < t->nroads; i++) be16(pl + 6 + 2 * i, t->roads[i]);
    pl[42] = 1;                              /* progress: fill */
    pl[44] = 16;
    pl[45] = 1;
    return send_pkt(p);
}

static int send_progress(int level) {
    unsigned char p[CR_PKT_SIZE];
    memset(p, 0, sizeof(p));
    p[0] = CMD_PROGRESS;
    p[1] = FLAG_PROGRESS_EXT;
    p[2] = (unsigned char)level;
    p[3] = 1;
    p[4] = 1;
    return send_pkt(p);
}

static int send_simple(int cmd, const char *label) {
    unsigned char p[CR_PKT_SIZE];
    memset(p, 0, sizeof(p));
    p[0] = (unsigned char)cmd;
    if (label) strncpy((char *)p + 2, label, 16);
    return send_pkt(p);
}

typedef struct { int align, cap, x, y; const char *prefix; } demo_layout_t;
static const demo_layout_t LAYOUT_BOX = { 0, 24, 12, 10, "in " };
static const demo_layout_t LAYOUT_HUD = { 0, 34, 18, 14, "" };
static const demo_layout_t *g_layout = &LAYOUT_BOX;

static int send_text(const char *s) {
    unsigned char p[CR_PKT_SIZE];
    memset(p, 0, sizeof(p));
    p[0] = CMD_TEXT;
    p[2] = (unsigned char)g_layout->align;
    p[3] = (unsigned char)g_layout->cap;
    be16(p + 4, g_layout->x);
    be16(p + 6, g_layout->y);
    if (s) strncpy((char *)p + 8, s, 40);
    return send_pkt(p);
}

static int send_distance(int level) {
    char s[41];
    int m = level * 300 / 16;
    m = (m + 5) / 10 * 10;
    snprintf(s, sizeof(s), "%s%d m", g_layout->prefix, m);
    return send_text(s);
}

static void drain_events(void) {
    unsigned char buf[512];
    while (recv(g_fd, buf, sizeof(buf), MSG_DONTWAIT) > 0) { }
}

int main(int argc, char **argv) {
    int loops = 1, snap = 0, keep = 0, gap = 0, i, one = 1, srv;
    struct sockaddr_in a;

    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "--loops=", 8)) loops = atoi(argv[i] + 8);
        else if (!strcmp(argv[i], "--snap")) snap = 1;
        else if (!strcmp(argv[i], "--keep")) keep = 1;
        else if (!strncmp(argv[i], "--gap=", 6)) gap = atoi(argv[i] + 6);
        else if (!strcmp(argv[i], "--layout=hud")) g_layout = &LAYOUT_HUD;
        else if (!strcmp(argv[i], "--layout=box")) g_layout = &LAYOUT_BOX;
        else {
            fprintf(stderr, "usage: %s [--loops=N] [--snap] [--keep] [--layout=box|hud] [--gap=S]\n", argv[0]);
            return 2;
        }
    }
    signal(SIGPIPE, SIG_IGN);

    srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(CR_TCP_PORT);
    for (i = 0; bind(srv, (struct sockaddr *)&a, sizeof(a)) < 0; i++) {
        if (i == 20) {
            fprintf(stderr, "maneuver_demo: port %d busy: %s\n", CR_TCP_PORT, strerror(errno));
            return 1;
        }
        sleep_ms(500);                       /* a previous run may still hold it */
    }
    if (listen(srv, 1) < 0) { perror("listen"); return 1; }
    fprintf(stderr, "maneuver_demo: waiting for maneuver_render on 127.0.0.1:%d\n", CR_TCP_PORT);
    g_fd = accept(srv, NULL, NULL);
    if (g_fd < 0) { perror("accept"); return 1; }
    fprintf(stderr, "maneuver_demo: connected\n");
    sleep_ms(500);

    for (i = 0; loops == 0 || i < loops; i++) {
        size_t t;
        for (t = 0; t < sizeof(TURNS) / sizeof(TURNS[0]); t++) {
            int level;
            char label[17];
            if (gap > 0) {
                fprintf(stderr, "maneuver_demo: no turn, %d s\n", gap);
                if (send_simple(CMD_CLEAR, NULL) != 0) return 1;
                sleep_ms(gap * 1000L);
                drain_events();
            }
            fprintf(stderr, "maneuver_demo: %s\n", TURNS[t].label);
            if (send_maneuver(&TURNS[t]) != 0) return 1;
            if (send_distance(16) != 0) return 1;
            sleep_ms(1800);                       /* change-over animation */
            for (level = 15; level >= 0; level--) {
                if (send_progress(level) != 0) return 1;
                if (send_distance(level) != 0) return 1;
                sleep_ms(250);
                drain_events();
                if (snap && i == 0 && (level == 8 || level == 0)) {
                    snprintf(label, sizeof(label), "%s_L%02d", TURNS[t].label, level);
                    if (send_simple(CMD_SCREENSHOT, label) != 0) return 1;
                    sleep_ms(300);
                }
            }
            sleep_ms(1000);
        }
    }
    if (gap > 0) {
        fprintf(stderr, "maneuver_demo: no turn, %d s\n", gap);
        if (send_simple(CMD_CLEAR, NULL) != 0) return 1;
        sleep_ms(gap * 1000L);
    }
    if (!keep) send_simple(CMD_SHUTDOWN, NULL);
    sleep_ms(300);
    close(g_fd);
    close(srv);
    fprintf(stderr, "maneuver_demo: done\n");
    return 0;
}
