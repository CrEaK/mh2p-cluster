/*
 * komo_as - trial: the phone's turn in the cockpit box on the Asian firmware
 * (MH2p_AS_AUG35_P2873, navigation Nav2p_AS_VD_CL28_R1251 by ALPINE/AW, and
 * MH2p_AS_AUG35_P2711, Nav2p_AS_AD_CL26_R9341: the same code, partly shifted).
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The European and American firmware draws the box in navStartup (HERE), and
 * komo_hook.c changes that program. The Asian firmware has another navigation:
 * /navigation/navigation, a small program that loads some 150 modules, and the
 * box is drawn by one of them, /navigation/lib/navi_hmi_t.so. This library is
 * the same idea for that module. It is loaded into the navigation process as a
 * dependency of one of the navigation's own libraries: liblog.so in
 * /mnt/app/navigation/lib gets one more DT_NEEDED entry, "blog.so" (the tail of
 * its soname; add_needed.py), and this library is installed next to it under
 * that name. liblog.so is a dependency of the navigation program itself, so the
 * library is there from the start; navi_hmi_t.so comes later (the program
 * loads its modules from a list), and a thread waits for it.
 *
 * What was read in navi_hmi_t.so (stripped; names from its log texts, offsets
 * of the P2873 build; struct build below has both). The box is a small state machine,
 * dsictrl_map_komo_*, built on the module's screen framework (hmifrm). Every
 * view (the cockpit's, the head-up display's) has a handle; every state is a
 * table of eight words in .data.rel.ro: [0] start, [1] end, [4] the receiver of
 * the DSIKOMOView messages, [5] the receiver of the module's own events. The
 * states: komo (the parent, table 0x28bbd0), init (0x02), idle (0x03, empty,
 * nothing visible), RI (0x40, the follow picture: arrival, remaining distance,
 * arrow, distance), izm (0x41, junction zoom), prepare, u-turn, arrival,
 * off-route (0x42 to 0x45). The current one is asked with 0xec2c (handle, 0,
 * &id); the low byte of the id is the state.
 *
 * The messages: 0x180001 enableKomoView, 0x180002 notifyVisibility, 0x180004
 * setRouteInfo, 0x180005 setKomoViewStyle (the parent's receiver, 0x65be4,
 * switches on them). setRouteInfo carries the pair of RouteInfoElement the HMI
 * sends, the same pair HudTurnFeed fills with the phone's turn on the European
 * firmware. In RI the state's receiver copies the texts and numbers from it
 * (arrival, remaining distance, the distance to the turn) and the flag (element
 * 0's destinationIndex, + 0x7c, through 0x7484c); what is missing is the
 * state: the navigation goes to RI only for its own guidance.
 *
 * The arrow is not taken from the pair (first run on a car, fantao888 and
 * brian, 2026-12-13: always straight on). RI builds its picture
 * (creKombiRICont) with the arrow from the navigation's own guidance: three
 * shorts {kind, direction row, 1 left-hand / 2 right-hand traffic} go through
 * 0x748a0 to an image of the module's resource group 300 (arrow_crs_forward,
 * _right, _uturn_r, arrow_rot_r_left, ...), put into the picture's slot at
 * + 0x8c8 by 0x712a8. Without its own guidance that is straight on. So while
 * RI is up because of the phone, the library reads the phone's manoeuvre from
 * element 1 (maneuverDescriptor at + 0x5c: count, then a list of pointers to
 * {int element, short direction, int attribute}, the layout the module's own
 * createTurnListManeuver writes), turns it into the three shorts (the reverse
 * of that function's table) and sets the slot the same way, under the
 * module's draw lock (0x154f0 / 0x15504).
 *
 * After a route of its own has ended, the navigation keeps telling RI that it does not guide (the event
 * CHGGUIDANCE to word [5] of RI's table, 0x6f45c), and RI goes back to idle for each (brian, 2026-12-14: the box
 * came and went five times, then stayed away, after every MMI route). While RI is up because of the phone, those
 * events are kept from RI (hold_event below). Its own switch, 0x6d50c, calls RI_start (0x6f68c) in idle and
 * idle_start (0x6ddf8) in RI; changeKomoviewState (0x66b1c) does the same for a
 * change of its guidance. RI's first picture tells the HMI that the view is
 * visible (0x67ec8, the visibility the cockpit waits for); idle's start says
 * the opposite.
 *
 * What it does. At load nothing; once navi_hmi_t.so is there and is the build
 * this was written for, word [4] of the idle and RI tables and word [5] of
 * RI's are pointed at this library (the page is made writable for that and
 * read-only again). Each call to a word [4]
 * runs the original first and then, for setRouteInfo of a cockpit view (style
 * 1 to 4; 5 and 6 are the head-up display's and are only logged), looks at the
 * first byte of /tmp/komo_follow, the file HudTurnFeed keeps (the same as for
 * komo_hook.c):
 *
 *   '1' or '5'  the phone guides and Audi's navigation does not: in idle,
 *               start RI (at most MAX_STARTS times per guidance of the phone)
 *   '0'         the navigation guides itself: hands off
 *   no file     the phone stopped: if RI was started here, back to idle
 *
 * The destination picture ('5' on the European firmware) is RI here as well.
 *
 * Without the switch (cluster/komo_hook) the library only logs where it is
 * and what it sees. Each step is logged to /tmp/komo_hook.log, the same file as
 * komo_hook.c, with the same safety net: a second start of the navigation in
 * one boot stays unhooked and is counted in /mnt/ota/modkit/komo_hook_fails; a
 * start that lasts 60 seconds resets the count; three in a row and it stays
 * out until the file is deleted.
 *
 * Read in brian06100227's firmware (A6 C8, MH2p_AS_AUG35_P2873, 2026-12-11).
 * The states ran on two cars (issue23-2, 2026-12-13); the arrow (issue23-3)
 * followed the phone on fantao888's car (left, right, slight left, straight,
 * U-turn, arrival; re-set after style changes, 2026-12-13). Keeping the
 * "no guidance" events from RI (issue23-4) ran on both cars on 2026-12-14:
 * brian reports the box stable after an MMI route, and fantao888's log after
 * the drive shows "kept from RI" after his MMI route had ended, RI staying up
 * and no "took RI back"; a route of the navigation's own still takes the box
 * (guidance code 0xb, "hands off").
 */
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifndef KOMO_AS_TEST
#include <sys/link.h>
#endif
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* A word of the unit that holds a pointer (the module is 32-bit; the host test maps its own). */
#ifdef KOMO_AS_TEST
static const void *test_ptr(uint32_t word);
#define UNIT_PTR(w) test_ptr(w)
#else
#define UNIT_PTR(w) ((const void *)(uintptr_t)(w))
#endif

#ifndef KOMO_AS_TEST
#define FLAG_FILE   "/tmp/komo_follow"
#define LOG_FILE    "/tmp/komo_hook.log"
#define SWITCH_FILE "/mnt/app/eso/bin/apps/cluster/komo_hook"
#define BOOT_FILE   "/tmp/komo_hook_started"
#define FAILS_FILE  "/mnt/ota/modkit/komo_hook_fails"
#define RENAME_SWITCH "/mnt/app/eso/bin/apps/cluster/komo_rename"
#define ANIM_FILE     "/mnt/app/eso/bin/apps/cluster/turn_anim"
#endif
#define MODULE      "navi_hmi_t.so"
#define ALIVE_S     60
#define WAIT_S      300     /* how long the thread waits for the module */
#define MAX_FAILS   3
#define MAX_LOG_LINES 400
#define MAX_VIEWS   4
#define MAX_STARTS  5       /* per guidance of the phone and view */
#define MAX_SEEN    40      /* lines about the messages the receivers see */

#define MSG_ENABLE      0x180001
#define MSG_VISIBILITY  0x180002
#define MSG_ROUTE_INFO  0x180004
#define MSG_STYLE       0x180005
#define STATE_IDLE      0x03
#define STATE_RI        0x40

/* The builds: navi_hmi_t.so of MH2p_AS_AUG35_P2873 and of P2711. Both are 2690244 bytes with navi_hmi_t_main
 * at the same place; the code check below tells them apart. */
#define MOD_SIZE        2690244
#define OFF_MAIN        0x0e5a5     /* navi_hmi_t_main, the one exported function */
#define EV_CHG_GUIDANCE 0x90019     /* GIDCTRL CHGGUIDANCE: the navigation's guidance changed */
#define EV_GUIDE_STATUS 0x286f      /* its data: ubGuidanceStatus, 1 while the navigation guides */
#define VAR_STYLE       0xb4        /* setKomoViewStyle's style, 1 to 8 */
#define VAR_GUIDE_CODE  0xcc        /* byte: the navigation's guidance code (0x0b, 0x7f, ...) */
#define VAR_OWN_GUIDE   0x2bcc      /* the flag 0x6d50c checks before it starts or ends RI itself */
#define CONTENT_ARROW   0x8c8       /* the arrow's slot in the RI picture; + 4 is its image */
#define IMAGE_GROUP     300
#define EL_MANEUVERS    0x5c        /* RouteInfoElement.maneuverDescriptor: count, list of pointers */

/* Where a build has what is used. The P2711 build (Nav2p_AS_AD_CL26_R9341, read from the firmware
 * MH2p_AS_AUG35_P2711 on 2026-12-17 after haeum10-lang's log, issue 44) has the same code: the functions
 * from 0x67e20 on sit 0x50 lower, the style table 0x6c lower, the state tables at the same place. */
struct build {
    const char *name;
    uintptr_t state_of;     /* (handle, 0, &id): the current state's id */
    uintptr_t var_of;       /* (handle, &var): the view's data */
    uintptr_t instance_of;  /* (handle): the DSI instance of the view */
    uintptr_t idle_start, ri_start;
    uintptr_t idle_rcv;     /* idle's word [4] */
    uintptr_t ri_rcv;       /* RI's word [4] */
    uintptr_t ri_event;     /* RI's word [5]: the module's own events */
    uintptr_t slot_idle;    /* table 0x28bbf0, word [4] */
    uintptr_t slot_ri;      /* table 0x28bc30, word [4] */
    uintptr_t slot_ri_event; /* table 0x28bc30, word [5] */
    uintptr_t content_of;   /* (handle, &p): *p + 0xc holds the picture's content */
    uintptr_t lock, unlock; /* the draw lock around every change of the content */
    uintptr_t set_image;    /* (slot, group, image): an image of the resource file into a slot */
    uintptr_t arrow_of;     /* (short triple *, display type): the arrow image */
    uintptr_t disp_types;   /* style 1 to 8 -> display type, eight words */
};
static const struct build builds[] = {
    { "Nav2p_AS_VD_CL28_R1251 (P2873)", 0x0ec2c, 0x0eb54, 0x67e70, 0x6ddf8, 0x6f68c, 0x6dd58, 0x6f428, 0x6f45c,
      0x28bc00, 0x28bc40, 0x28bc44, 0x0eaf0, 0x154f0, 0x15504, 0x712a8, 0x748a0, 0x20e468 },
    { "Nav2p_AS_AD_CL26_R9341 (P2711)", 0x0ec2c, 0x0eb54, 0x67e20, 0x6dda8, 0x6f63c, 0x6dd08, 0x6f3d8, 0x6f40c,
      0x28bc00, 0x28bc40, 0x28bc44, 0x0eaf0, 0x154f0, 0x15504, 0x71258, 0x74850, 0x20e3fc },
};
#define N_BUILDS (sizeof builds / sizeof builds[0])

/* The first eight bytes of every function used, and the style table: the same in both builds. */
struct code { size_t field; uintptr_t plus; unsigned char bytes[8]; };
#define AT(f) offsetof(struct build, f)
static const struct code codes[] = {
    { AT(state_of),    0, { 0x30, 0xb5, 0x83, 0xb0, 0x08, 0x4c, 0x0d, 0xf1 } },
    { AT(var_of),      0, { 0x08, 0xb5, 0xff, 0xf7, 0xd7, 0xff, 0x00, 0x28 } },
    { AT(instance_of), 0, { 0x10, 0x4b, 0x30, 0xb5, 0x7b, 0x44, 0x10, 0x4d } },
    { AT(idle_start),  0, { 0x28, 0x4b, 0x2d, 0xe9, 0xf0, 0x43, 0x7b, 0x44 } },
    { AT(ri_start),    0, { 0x1f, 0x4b, 0x2d, 0xe9, 0xf0, 0x43, 0x7b, 0x44 } },
    { AT(idle_rcv),    0, { 0x69, 0xb1, 0x0a, 0x68, 0x01, 0x23, 0xc0, 0xf2 } },
    { AT(ri_rcv),      0, { 0x51, 0xb1, 0x0b, 0x68, 0xa3, 0xf5, 0xc0, 0x13 } },
    { AT(ri_event),    0, { 0x89, 0x4b, 0x8a, 0x4a, 0x7b, 0x44, 0x2d, 0xe9 } },
    { AT(content_of),  0, { 0x08, 0xb5, 0xff, 0xf7, 0xe3, 0xff, 0x00, 0x28 } },
    { AT(lock),        0, { 0x08, 0xb5, 0xfa, 0xf7, 0xcd, 0xfe, 0x00, 0x28 } },
    { AT(unlock),      0, { 0x08, 0xb5, 0xfa, 0xf7, 0xef, 0xfe, 0x00, 0x28 } },
    { AT(set_image),   0, { 0xf8, 0xb5, 0x0f, 0x46, 0x12, 0x49, 0x05, 0x46 } },
    { AT(arrow_of),    0, { 0x40, 0xb3, 0x02, 0x88, 0x12, 0xb2, 0x53, 0x1c } },
    { AT(disp_types),  0, { 0x02, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00 } },
    { AT(disp_types),  8, { 0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00 } },
};
#define N_CODES (sizeof codes / sizeof codes[0])

static uintptr_t field(const struct build *bd, size_t f)
{
    return *(const uintptr_t *)((const char *)bd + f);
}

/* The build whose code is at mod (the module's start), NULL for none; at[k]: where build k differs. */
static const struct build *which_build(const unsigned char *mod, uintptr_t at[N_BUILDS])
{
    size_t i, k;
    for (k = 0; k < N_BUILDS; ++k) {
        at[k] = 0;
        for (i = 0; i < N_CODES; ++i) {
            uintptr_t off = field(&builds[k], codes[i].field) + codes[i].plus;
            if (memcmp(mod + off, codes[i].bytes, sizeof codes[i].bytes) != 0) {
                at[k] = off;
                break;
            }
        }
        if (i == N_CODES) {
            return &builds[k];
        }
    }
    return NULL;
}

typedef int (*fn_rcv)(void *handle, void *msg, void *a, void *b);
typedef int (*fn_state_of)(void *handle, int zero, unsigned *id);
typedef int (*fn_var_of)(void *handle, uintptr_t *var);
typedef int (*fn_instance_of)(void *handle);
typedef int (*fn_start)(void *handle);
typedef int (*fn_content_of)(void *handle, uintptr_t **p);
typedef int (*fn_lock)(void);
typedef int (*fn_set_image)(uintptr_t slot, int group, int image);
typedef int (*fn_arrow_of)(const short *triple, int disp_type);

struct view {
    void *handle;
    int starts;         /* RI started here in this guidance of the phone */
    int ours;           /* RI is up because of this library */
    unsigned last;      /* last logged: state | style << 8 | want << 16 */
    int arrow;          /* last image put into the arrow's slot here, 0 = none */
    int held;           /* the navigation's "no guidance" events kept from RI since it was started here */
};

static uintptr_t base;
static fn_rcv idle_rcv, ri_rcv, ri_event;
static fn_state_of state_of;
static fn_var_of var_of;
static fn_instance_of instance_of;
static fn_start idle_start, ri_start;
static fn_content_of content_of;
static fn_lock draw_lock, draw_unlock;
static fn_set_image set_image;
static fn_arrow_of arrow_of;
static const int *disp_types;   /* style - 1 -> display type */
static int left_traffic;        /* the phone's last roundabout was one for left-hand traffic */
static int armed;           /* the switch is on: act, not only log */
static int log_lines, seen_lines;
static struct view views[MAX_VIEWS];

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char line[320];
    int n, fd;
    va_list ap;
    struct timespec ts;

    if (log_lines >= MAX_LOG_LINES) {
        return;
    }
    ++log_lines;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    n = snprintf(line, sizeof line, "%ld s  as: ", (long)ts.tv_sec);
    va_start(ap, fmt);
    n += vsnprintf(line + n, sizeof line - (size_t)n - 2, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof line - 2) {
        n = (int)sizeof line - 2;
    }
    line[n++] = '\n';
    fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        if (write(fd, line, (size_t)n) < 0) {
            /* nothing to do about it */
        }
        close(fd);
    }
}

/* First byte of the follow file: '1', '5', '0', or 0 for no file. */
static char want_byte(void)
{
    char c = 0;
    int fd = open(FLAG_FILE, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    if (read(fd, &c, 1) != 1) {
        c = 0;
    }
    close(fd);
    return c;
}

static struct view *view_of(void *handle)
{
    int i;
    for (i = 0; i < MAX_VIEWS; ++i) {
        if (views[i].handle == handle) {
            return &views[i];
        }
    }
    for (i = 0; i < MAX_VIEWS; ++i) {
        if (views[i].handle == NULL) {
            views[i].handle = handle;
            views[i].last = 0xffffffffu;
            return &views[i];
        }
    }
    return NULL;
}

static struct view *known_view(void *handle)
{
    int i;
    for (i = 0; i < MAX_VIEWS; ++i) {
        if (views[i].handle == handle) {
            return &views[i];
        }
    }
    return NULL;
}

static const char *state_name(unsigned s)
{
    switch (s) {
    case 0x01: return "komo";
    case 0x02: return "init";
    case STATE_IDLE: return "idle";
    case STATE_RI: return "RI";
    case 0x41: return "izm";
    case 0x42: return "prepare";
    case 0x43: return "uturn";
    case 0x44: return "arrival";
    case 0x45: return "offroute";
    default: return "?";
    }
}

/*
 * The phone's manoeuvre (KOMO/BAP main element and direction, 256 steps counter-clockwise: 0 straight on, 64 left,
 * 128 back, 192 right) as the three shorts of the module's arrow: {kind, row, traffic}. Kind 0 is a junction
 * (arrow_crs_*), 1 a roundabout (arrow_rot_*); the rows are those of the module's tables at 0x210a14 / 0x210c14 /
 * 0x210e44 (0 forward, 2 slant_r, 3 right, 4 before_r, 6 uturn, 7 before_l, 9 left, 10 slant_l, 11 / 12 exit
 * right / left, 13 / 14 keep_r / keep_l), the same rows createTurnListManeuver (0xb0a50) turns into these
 * elements; traffic 2 is right-hand (rot_r, uturn_r), 1 left-hand. Returns 0 for "leave the arrow alone".
 */
#define ROW_FORWARD 0
static int arrow_row(int direction)
{
    static const unsigned char rows[8] = { 0, 10, 9, 7, 6, 4, 3, 2 };   /* 0, 32, 64, ... 224 */
    return rows[((direction & 0xff) + 16) / 32 % 8];
}

static int arrow_triple(int element, int direction, short t[3])
{
    int side = direction & 0xff;
    t[0] = 0;
    t[1] = ROW_FORWARD;
    switch (element) {
    case 21: case 23: case 26: case 29:     /* roundabout / square, right-hand traffic; exit; prepare */
        left_traffic = 0;
        t[0] = 1;
        t[1] = (short)arrow_row(direction);
        break;
    case 22: case 24: case 27:              /* the same for left-hand traffic */
        left_traffic = 1;
        t[0] = 1;
        t[1] = (short)arrow_row(direction);
        break;
    case 25: case 31:                       /* U-turn, prepare U-turn */
        t[1] = 6;
        break;
    case 15: case 17:                       /* exit / service road on the right */
        t[1] = 11;
        break;
    case 16: case 18:
        t[1] = 12;
        break;
    case 12: case 19: case 20:              /* change lane, fork: keep to a side */
        t[1] = (short)(side == 0 ? ROW_FORWARD : side > 128 ? 13 : 14);
        break;
    case 11: case 13: case 14: case 28: case 34: case 35:
        t[1] = (short)arrow_row(direction);
        break;
    case 2: case 3: case 4: case 38:        /* the destination: the flag is above, the arrow straight on */
        break;
    default:
        return 0;
    }
    t[2] = (short)(left_traffic ? 1 : 2);
    return 1;
}

/* The phone's manoeuvre from element 1 of a setRouteInfo, or -1. */
static int phone_maneuver(const uintptr_t *payload, int *direction)
{
    const uint32_t *const *el = (const uint32_t *const *)(uintptr_t)payload[2];
    const uint32_t *list;
    const unsigned char *m;
    if (payload[1] < 2 || el == NULL || el[1] == NULL) {
        return -1;
    }
    if (el[1][EL_MANEUVERS / 4] < 1 || el[1][EL_MANEUVERS / 4] > 32) {
        return -1;
    }
    list = (const uint32_t *)UNIT_PTR(el[1][EL_MANEUVERS / 4 + 1]);
    m = list != NULL ? (const unsigned char *)UNIT_PTR(list[0]) : NULL;
    if (m == NULL) {
        return -1;
    }
    *direction = *(const int16_t *)(m + 4);
    return *(const int32_t *)m;
}

/* RI is up because of the phone: its arrow into the picture, if it is not there already. */
static void set_arrow(struct view *v, void *handle, const uintptr_t *payload, unsigned style)
{
    short t[3];
    int element, direction = 0, image;
    uintptr_t *p = NULL, content;

    element = phone_maneuver(payload, &direction);
    if (element < 0 || !arrow_triple(element, direction, t) || style < 1 || style > 8) {
        return;
    }
    image = arrow_of(t, disp_types[style - 1]);
    if (image <= 0 || content_of(handle, &p) != 0 || p == NULL || *p == 0) {
        return;
    }
    content = *(const uintptr_t *)(*p + 0xc);
    if (content == 0 || *(const int *)(content + CONTENT_ARROW + 4) == image) {
        v->arrow = image;
        return;
    }
    draw_lock();
    set_image(content + CONTENT_ARROW, IMAGE_GROUP, image);
    draw_unlock();
    if (image != v->arrow) {
        say("view %p: arrow for element %d direction %d -> {%d, %d, %d} image %#x", handle, element, direction,
            t[0], t[1], t[2], (unsigned)image);
    }
    v->arrow = image;
}

/* The setRouteInfo payload: [0] instance, [1] count, [2] the element pointers (words of the unit, 32 bits). */
static void log_route(void *handle, const uintptr_t *payload)
{
    const uint32_t *const *el;
    if (seen_lines >= MAX_SEEN || payload == NULL) {
        return;
    }
    ++seen_lines;
    el = (const uint32_t *const *)(uintptr_t)payload[2];
    if (payload[1] >= 2 && el != NULL && el[0] != NULL && el[1] != NULL) {
        int direction = 0, element = phone_maneuver(payload, &direction);
        say("setRouteInfo view %p instance %u: element 0 destination %d dist %u/%u, element 1 dist %u/%u manoeuvre %d/%d",
            handle, (unsigned)payload[0], (int)el[0][0x7c / 4], (unsigned)el[0][2], (unsigned)el[0][3],
            (unsigned)el[1][2], (unsigned)el[1][3], element, direction);
    } else {
        say("setRouteInfo view %p instance %u: %u elements", handle, (unsigned)payload[0], (unsigned)payload[1]);
    }
}

/* After the state's own receiver; on the navigation's thread. */
static void after(void *handle, const uintptr_t *msg, int in_ri)
{
    struct view *v;
    unsigned id = 0, state, style;
    uintptr_t var = 0;
    const uintptr_t *payload;
    char want;
    int cockpit;

    if (msg == NULL || handle == NULL) {
        return;
    }
    payload = (const uintptr_t *)msg[2];
    if (msg[0] != MSG_ROUTE_INFO) {
        if ((msg[0] == MSG_ENABLE || msg[0] == MSG_VISIBILITY || msg[0] == MSG_STYLE) && payload != NULL
                && seen_lines < MAX_SEEN) {
            ++seen_lines;
            say("view %p in %s: message %#x (%s) instance %u value %u", handle, in_ri ? "RI" : "idle",
                (unsigned)msg[0], msg[0] == MSG_ENABLE ? "enableKomoView" : msg[0] == MSG_STYLE ? "setKomoViewStyle"
                : "notifyVisibility", (unsigned)payload[0], (unsigned)payload[1]);
        }
        return;
    }
    if (payload == NULL || (int)payload[0] != instance_of(handle)) {
        return;     /* the other view's message */
    }
    log_route(handle, payload);
    v = view_of(handle);
    if (v == NULL || state_of(handle, 0, &id) != 0 || var_of(handle, &var) != 0 || var == 0) {
        return;
    }
    state = id & 0xff;
    style = *(const unsigned *)(var + VAR_STYLE);
    cockpit = style >= 1 && style <= 4;
    want = want_byte();
    if ((state | style << 8 | (unsigned)(unsigned char)want << 16) != v->last) {
        v->last = state | style << 8 | (unsigned)(unsigned char)want << 16;
        say("view %p instance %u: state %s (%#x), style %u (%s), guidance code %#x, follow file %c%s",
            handle, (unsigned)payload[0], state_name(state), id, style, cockpit ? "cockpit" : "head-up display or other",
            *(const unsigned char *)(var + VAR_GUIDE_CODE), want ? want : '-', armed ? "" : " (switch off, only watching)");
    }
    if (!armed || !cockpit) {
        return;
    }
    if (want == '1' || want == '5') {
        if (state == STATE_IDLE && v->ours) {
            say("view %p: the navigation took RI back (its own flag %d, guidance code %#x)%s", handle,
                *(const int *)(var + VAR_OWN_GUIDE), *(const unsigned char *)(var + VAR_GUIDE_CODE),
                v->starts < MAX_STARTS ? "" : ", no more starts in this guidance");
            if (v->starts >= MAX_STARTS) {
                v->ours = 0;
            }
        }
        if (state == STATE_IDLE && v->starts < MAX_STARTS) {
            ++v->starts;
            v->ours = 1;
            v->arrow = 0;
            v->held = 0;
            say("view %p: the phone guides, RI started (%d. time in this guidance)", handle, v->starts);
            ri_start(handle);
            if (state_of(handle, 0, &id) == 0) {
                state = id & 0xff;
            }
        }
        if (state == STATE_RI && v->ours) {
            set_arrow(v, handle, payload, style);
        }
    } else if (want == '0') {
        if (v->ours) {
            say("view %p: the navigation guides itself, hands off", handle);
        }
        v->ours = 0;
        v->starts = 0;
    } else {
        if (v->ours && state == STATE_RI) {
            say("view %p: the phone stopped, back to idle", handle);
            idle_start(handle);
        }
        v->ours = 0;
        v->starts = 0;
    }
}

static int hook_idle_rcv(void *handle, void *msg, void *a, void *b)
{
    int r = idle_rcv(handle, msg, a, b);
    after(handle, (const uintptr_t *)msg, 0);
    return r;
}

static int hook_ri_rcv(void *handle, void *msg, void *a, void *b)
{
    int r = ri_rcv(handle, msg, a, b);
    after(handle, (const uintptr_t *)msg, 1);
    return r;
}

/*
 * RI's receiver of the module's own events. Once the navigation has guided itself, its guidance module goes on
 * sending CHGGUIDANCE every few seconds after its route ended, with ubGuidanceStatus 0, and RI hands each one to
 * changeKomoviewState (0x66b1c through 0x66d5c), which calls idle_start for any status but 1: the box the phone's
 * RI shows goes away within seconds (brian, 2026-12-14). While RI is up because of the phone, such an event is
 * kept from RI; RI's receiver returns 0 for it as well, so the module's framework goes on as it would. Status 1
 * (the navigation guides again) and every other event go through.
 */
static int hold_event(void *handle, const uintptr_t *msg)
{
    const uint32_t *data;
    struct view *v;
    unsigned id = 0;
    int status;

    if (!armed || handle == NULL || msg == NULL || msg[0] != EV_CHG_GUIDANCE) {
        return 0;
    }
    data = (const uint32_t *)msg[2];
    if (data == NULL || data[0] != 1 || data[2] != 0x4a) {
        return 0;
    }
    v = known_view(handle);
    if (v == NULL || !v->ours || state_of(handle, 0, &id) != 0 || (id & 0xff) != STATE_RI) {
        return 0;
    }
    status = *((const unsigned char *)data + EV_GUIDE_STATUS);
    if (status == 1) {
        return 0;
    }
    ++v->held;
    if (v->held == 1 || v->held == 10 || v->held == 100 || v->held == 1000) {
        say("view %p: the navigation reports no guidance of its own (status %d, %d. time since RI started): kept "
            "from RI, the phone's box stays", handle, status, v->held);
    }
    return 1;
}

static int hook_ri_event(void *handle, void *msg, void *a, void *b)
{
    if (hold_event(handle, (const uintptr_t *)msg)) {
        return 0;
    }
    return ri_event(handle, msg, a, b);
}

#ifndef KOMO_AS_TEST
/*
 * The module's load address from the loader's list, without loading anything. Only l_addr, l_name and
 * l_next are read, the fields every version of the list has. With tell set, the names it holds are logged.
 */
static uintptr_t module_base(int tell)
{
    struct r_debug *rd = (struct r_debug *)dlsym(RTLD_DEFAULT, "_r_debug");
    Link_map *m;
    int n = 0;
    if (rd == NULL || rd->r_state != RT_CONSISTENT) {
        if (tell) {
            say("the loader's list is %s", rd == NULL ? "not there (no _r_debug)" : "being changed");
        }
        return 0;
    }
    for (m = rd->r_map; m != NULL && n < 1000; m = m->l_next, ++n) {
        const char *name = m->l_name;
        size_t len, mlen = strlen(MODULE);
        if (name == NULL) {
            continue;
        }
        if (tell && n < 40) {
            say("loaded: %s at %#lx", name, (unsigned long)m->l_addr);
        }
        len = strlen(name);
        if (len >= mlen && strcmp(name + len - mlen, MODULE) == 0 && (len == mlen || name[len - mlen - 1] == '/')) {
            return m->l_addr;
        }
    }
    return 0;
}

static int set_slot(uintptr_t slot, uintptr_t value)
{
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t start;
    if (page <= 0) {
        page = 4096;
    }
    start = slot & ~((uintptr_t)page - 1);
    if (mprotect((void *)start, (size_t)page, PROT_READ | PROT_WRITE) != 0) {
        return -1;
    }
    *(volatile uintptr_t *)slot = value;
    mprotect((void *)start, (size_t)page, PROT_READ);
    return 0;
}

/* Which of the builds is the module at b? NULL for none; nothing is touched before this has found one. */
static const struct build *known_build(uintptr_t b)
{
    Dl_info info;
    struct stat st;
    uintptr_t at[N_BUILDS];
    const struct build *bd;

    memset(&info, 0, sizeof info);
    if (dladdr((void *)(b + OFF_MAIN), &info) == 0 || (uintptr_t)info.dli_fbase != b || info.dli_sname == NULL
            || strcmp(info.dli_sname, "navi_hmi_t_main") != 0) {
        say("%s at %#lx: navi_hmi_t_main is not where the known builds have it (%s); nothing hooked", MODULE,
            (unsigned long)b, info.dli_sname != NULL ? info.dli_sname : "no symbol");
        return NULL;
    }
    if (info.dli_fname != NULL && stat(info.dli_fname, &st) == 0 && st.st_size != MOD_SIZE) {
        say("%s is %ld bytes, the known builds %d; a navigation this does not know, nothing hooked",
            info.dli_fname, (long)st.st_size, MOD_SIZE);
        return NULL;
    }
    bd = which_build((const unsigned char *)b, at);
    if (bd == NULL) {
        say("%s is a navigation this does not know (the code differs from %s at %#lx and from %s at %#lx); "
            "nothing hooked, the box stays Audi's", MODULE, builds[0].name, (unsigned long)at[0], builds[1].name,
            (unsigned long)at[1]);
        return NULL;
    }
    if (*(const uintptr_t *)(b + bd->slot_idle) != b + bd->idle_rcv + 1
            || *(const uintptr_t *)(b + bd->slot_ri) != b + bd->ri_rcv + 1
            || *(const uintptr_t *)(b + bd->slot_ri_event) != b + bd->ri_event + 1) {
        say("%s (%s): the state tables do not point where this build has them (%#lx %#lx %#lx); nothing hooked",
            MODULE, bd->name,
            (unsigned long)(*(const uintptr_t *)(b + bd->slot_idle) - b),
            (unsigned long)(*(const uintptr_t *)(b + bd->slot_ri) - b),
            (unsigned long)(*(const uintptr_t *)(b + bd->slot_ri_event) - b));
        return NULL;
    }
    say("%s at %#lx (%s, %ld bytes): build %s", MODULE, (unsigned long)b,
        info.dli_fname != NULL ? info.dli_fname : "?", info.dli_fname != NULL ? (long)st.st_size : -1L, bd->name);
    return bd;
}

static int hook(uintptr_t b, const struct build *bd)
{
    base = b;
    state_of    = (fn_state_of)(b + bd->state_of + 1);
    var_of      = (fn_var_of)(b + bd->var_of + 1);
    instance_of = (fn_instance_of)(b + bd->instance_of + 1);
    idle_start  = (fn_start)(b + bd->idle_start + 1);
    ri_start    = (fn_start)(b + bd->ri_start + 1);
    idle_rcv    = (fn_rcv)(b + bd->idle_rcv + 1);
    ri_rcv      = (fn_rcv)(b + bd->ri_rcv + 1);
    ri_event    = (fn_rcv)(b + bd->ri_event + 1);
    content_of  = (fn_content_of)(b + bd->content_of + 1);
    draw_lock   = (fn_lock)(b + bd->lock + 1);
    draw_unlock = (fn_lock)(b + bd->unlock + 1);
    set_image   = (fn_set_image)(b + bd->set_image + 1);
    arrow_of    = (fn_arrow_of)(b + bd->arrow_of + 1);
    disp_types  = (const int *)(b + bd->disp_types);
    if (set_slot(b + bd->slot_idle, (uintptr_t)hook_idle_rcv) != 0) {
        say("the state table cannot be made writable; nothing hooked");
        return 0;
    }
    if (set_slot(b + bd->slot_ri, (uintptr_t)hook_ri_rcv) != 0) {
        set_slot(b + bd->slot_idle, b + bd->idle_rcv + 1);
        say("the second state table cannot be made writable; the first put back, nothing hooked");
        return 0;
    }
    if (set_slot(b + bd->slot_ri_event, (uintptr_t)hook_ri_event) != 0) {
        set_slot(b + bd->slot_ri, b + bd->ri_rcv + 1);
        set_slot(b + bd->slot_idle, b + bd->idle_rcv + 1);
        say("RI's event slot cannot be made writable; the others put back, nothing hooked");
        return 0;
    }
    say("receivers of idle and RI and RI's events hooked (pid %d, %s)", (int)getpid(),
        armed ? "switch on: RI while the phone guides" : "switch off: only watching");
    return 1;
}

static void *wait_module(void *arg)
{
    unsigned waited = 0;
    uintptr_t b = 0;
    (void)arg;
    while (waited < WAIT_S && (b = module_base(0)) == 0) {
        sleep(1);
        ++waited;
    }
    if (b == 0) {
        say("%s did not appear in %d s; nothing hooked", MODULE, WAIT_S);
        module_base(1);
        return NULL;
    }
    say("%s is loaded after %u s", MODULE, waited);
    {
        const struct build *bd = known_build(b);
        if (bd != NULL) {
            hook(b, bd);
        }
    }
    while (waited < ALIVE_S) {
        sleep(1);
        ++waited;
    }
    unlink(FAILS_FILE);
    say("the navigation runs for %d s with the library in place, start counted as good", ALIVE_S);
    return NULL;
}

static int read_fails(void)
{
    char buf[8];
    int n, fails = 0, fd = open(FAILS_FILE, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    n = (int)read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n > 0 && buf[0] >= '0' && buf[0] <= '9') {
        fails = buf[0] - '0';
        if (n > 1 && buf[1] >= '0' && buf[1] <= '9') {
            fails = MAX_FAILS;
        }
    }
    return fails;
}

static void put_file(const char *path, char c)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        if (write(fd, &c, 1) < 0) {
            /* nothing to do about it */
        }
        close(fd);
    }
}

/* Is this the navigation program? Anything else that loads liblog.so is left alone. */
static int is_navigation(void)
{
    char path[256];
    int n, fd = open("/proc/self/exefile", O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    n = (int)read(fd, path, sizeof path - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    path[n] = 0;
    n = (int)strlen(path);
    return n >= 11 && strcmp(path + n - 11, "/navigation") == 0;
}

static int writable(void *addr)
{
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t start;
    if (page <= 0) {
        page = 4096;
    }
    start = (uintptr_t)addr & ~((uintptr_t)page - 1);
    return mprotect((void *)start, (size_t)page, PROT_READ | PROT_WRITE) == 0;
}

/* The turn animation: Alpine's box window "20" is named "A20", so the display manager takes our renderer's
 * window "20" only (id_rename.h; the head-up display's window stays as it is). The navigation program has
 * libdisplayinit.so among its own dependencies, ahead of liblog.so, so it is loaded when this runs. */
#define RENAME_HUD 0
#include "id_rename.h"

void komo_as_init(void)
{
    static int done;
    pthread_t th;
    pthread_attr_t attr;
    int fails, nav;

    if (done) {
        return;
    }
    done = 1;
    nav = is_navigation();
    if (nav == 0) {
        return;     /* not the navigation: not a word, it may be any process */
    }
    armed = access(SWITCH_FILE, F_OK) == 0;
    fails = read_fails();
    if (access(BOOT_FILE, F_OK) == 0) {
        ++fails;
        put_file(FAILS_FILE, (char)('0' + (fails > 9 ? 9 : fails)));
        say("loaded into pid %d; the navigation was started again in this boot (%d such starts in a row), not hooked this time",
            (int)getpid(), fails);
        return;
    }
    put_file(BOOT_FILE, '1');
    if (fails >= MAX_FAILS) {
        say("loaded into pid %d; %d restarts with the library in a row, not hooked until %s is deleted", (int)getpid(),
            fails, FAILS_FILE);
        return;
    }
    say("loaded into pid %d (%s), switch %s %s; waiting for %s", (int)getpid(),
        nav > 0 ? "the navigation" : "program name not readable", SWITCH_FILE, armed ? "on" : "off", MODULE);
    /* under the same safety net: a navigation that does not start with it is counted and left alone */
    rename_arm(RENAME_SWITCH, ANIM_FILE);
    if (pthread_attr_init(&attr) == 0) {
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, wait_module, NULL) != 0) {
            say("no thread to wait for %s; nothing hooked", MODULE);
        }
        pthread_attr_destroy(&attr);
    }
}

/* DT_INIT is set to komo_as_init by build.sh; this covers a loader that runs DT_INIT_ARRAY only. */
static void __attribute__((constructor)) komo_as_load(void)
{
    komo_as_init();
}
#endif /* KOMO_AS_TEST: the test (komo_as_test.c) drives after() through the two receivers */
