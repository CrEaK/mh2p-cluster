/*
 * Host test of komo_as.c's decision (after()): runs the two hooked receivers
 * against stand-ins of navi_hmi_t.so's functions and checks which state the
 * library starts and which arrow it puts into the RI picture. Build and run on the Mac or Linux:
 *   cc -Wall -Wextra -o /tmp/komo_as_test src/navhook/komo_as_test.c && /tmp/komo_as_test
 * It also checks which build the code check picks: in a made-up module image, and in the real
 * navi_hmi_t.so of both firmwares when KOMO_AS_P2873 and KOMO_AS_P2711 name them (outside the repository).
 */
#define KOMO_AS_TEST
#define FLAG_FILE   "/tmp/komo_as_test_follow"
#define LOG_FILE    "/tmp/komo_as_test.log"
#define SWITCH_FILE "/tmp/komo_as_test_switch"
#define BOOT_FILE   "/tmp/komo_as_test_started"
#define FAILS_FILE  "/tmp/komo_as_test_fails"
#include "komo_as.c"

#include <stdlib.h>

/* One view as the module keeps it. */
struct fake {
    unsigned state;     /* low byte of the state id */
    unsigned instance;
    unsigned char var[0x3000];
};
static struct fake cockpit = { STATE_IDLE, 0, { 0 } }, hud = { STATE_IDLE, 1, { 0 } };
static int ri_starts, idle_starts, rcv_calls;

/* The RI picture: *p + 0xc holds the content, the arrow's slot is at + 0x8c8 (+ 4 its image). */
static unsigned char picture[0x20], content[0x1000];   /* + 0xc holds a host pointer: 8 bytes */
static uintptr_t picture_ptr;
static int images_set, locks;
static int f_content_of(void *h, uintptr_t **p)
{
    (void)h;
    *(uintptr_t *)(picture + 0xc) = (uintptr_t)content;
    picture_ptr = (uintptr_t)picture;
    *p = &picture_ptr;
    return 0;
}
static int f_lock(void) { ++locks; return 0; }
static int f_unlock(void) { --locks; return 0; }
static int f_set_image(uintptr_t slot, int group, int image)
{
    if (group == IMAGE_GROUP && locks == 1) {
        *(int *)(slot + 4) = image;
        ++images_set;
    }
    return 0;
}
/* Like 0x748a0 for the cockpit's types: an image number made of the triple. */
static int f_arrow_of(const short *t, int disp)
{
    if (disp != 2 && disp != 3 && disp != 4) {
        return 0;
    }
    return 0x1000 + t[0] * 0x30 + t[1] * 3 + (t[2] == 1 ? 0 : t[2] == 2 ? 1 : 2);
}
static int arrow(int kind, int row, int traffic)
{
    return 0x1000 + kind * 0x30 + row * 3 + (traffic == 1 ? 0 : 1);
}
static const int types[8] = { 2, 4, 3, 3, 6, 6, 1, 7 };

/* The unit's 32-bit pointer words: 1 is the list of manoeuvres, 2 the first manoeuvre. */
static uint32_t maneuver_list[1] = { 2 };
static unsigned char maneuver[12];
static const void *test_ptr(uint32_t word)
{
    return word == 1 ? (const void *)maneuver_list : word == 2 ? (const void *)maneuver : NULL;
}
static void phone_turn(int element, int direction)
{
    *(int32_t *)maneuver = element;
    *(int16_t *)(maneuver + 4) = (int16_t)direction;
}
/* RI on the cockpit as if this library had started it */
static void cockpit_view_ours(void)
{
    struct view *v = view_of(&cockpit);
    v->ours = 1;
}
static int shown(void) { return *(int *)(content + CONTENT_ARROW + 4); }

static struct fake *fake_of(void *h) { return (struct fake *)h; }
static int f_state_of(void *h, int zero, unsigned *id)
{
    (void)zero;
    *id = 0x600 | fake_of(h)->state;
    return 0;
}
static int f_var_of(void *h, uintptr_t *var) { *var = (uintptr_t)fake_of(h)->var; return 0; }
static int f_instance_of(void *h) { return (int)fake_of(h)->instance; }
static int f_ri_start(void *h) { fake_of(h)->state = STATE_RI; ++ri_starts; return 0; }
static int f_idle_start(void *h) { fake_of(h)->state = STATE_IDLE; ++idle_starts; return 0; }
static int f_rcv(void *h, void *m, void *a, void *b) { (void)h; (void)m; (void)a; (void)b; ++rcv_calls; return 0; }
/* RI's event receiver as in the module: CHGGUIDANCE with a status other than 1 sends the view to idle. */
static int event_calls;
static int f_ri_event(void *h, void *m, void *a, void *b)
{
    const uintptr_t *msg = (const uintptr_t *)m;
    const uint32_t *data = (const uint32_t *)msg[2];
    (void)a; (void)b;
    ++event_calls;
    if (msg[0] == EV_CHG_GUIDANCE && data[0] == 1 && data[2] == 0x4a
            && *((const unsigned char *)data + EV_GUIDE_STATUS) != 1) {
        f_idle_start(h);
    }
    return 0;
}
/* The navigation's guidance module tells RI about its guidance. */
static int guidance_event(struct fake *v, unsigned event, int status)
{
    static uint32_t data[0x2900 / 4];
    uintptr_t msg[3];
    data[0] = 1;
    data[2] = 0x4a;
    *((unsigned char *)data + EV_GUIDE_STATUS) = (unsigned char)status;
    msg[0] = event;
    msg[1] = 0;
    msg[2] = (uintptr_t)data;
    return hook_ri_event(v, msg, NULL, NULL);
}

static void flag(const char *text)
{
    FILE *f;
    if (text == NULL) {
        unlink(FLAG_FILE);
        return;
    }
    f = fopen(FLAG_FILE, "w");
    fputs(text, f);
    fclose(f);
}

/* A setRouteInfo to the view: the receiver of the state the view is in. */
static void route(struct fake *v)
{
    static uint32_t el0[64], el1[64];
    static const uint32_t *pair[2] = { el0, el1 };
    uintptr_t payload[3], msg[3];
    el1[0x7c / 4] = 0;
    el1[2] = 350;
    el1[EL_MANEUVERS / 4] = 1;
    el1[EL_MANEUVERS / 4 + 1] = 1;
    payload[0] = v->instance;
    payload[1] = 2;
    payload[2] = (uintptr_t)pair;
    msg[0] = MSG_ROUTE_INFO;
    msg[1] = 0;
    msg[2] = (uintptr_t)payload;
    if (v->state == STATE_RI) {
        hook_ri_rcv(v, msg, NULL, NULL);
    } else {
        hook_idle_rcv(v, msg, NULL, NULL);
    }
}

static int failed;
static void expect(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: %d, expected %d\n", what, got, want);
        failed = 1;
    } else {
        printf("ok   %s\n", what);
    }
}

/* Write build k's code into a module image of size n. */
static void put_codes(unsigned char *mod, size_t k)
{
    size_t i;
    for (i = 0; i < N_CODES; ++i) {
        memcpy(mod + field(&builds[k], codes[i].field) + codes[i].plus, codes[i].bytes, sizeof codes[i].bytes);
    }
}

/* A navi_hmi_t.so read from a firmware, if its path is given (the files stay outside the repository):
 * KOMO_AS_P2873=.../navi_hmi_t.so KOMO_AS_P2711=.../navi_hmi_t.so /tmp/komo_as_test */
static void real_module(const char *env, size_t k)
{
    const char *path = getenv(env);
    unsigned char *mod;
    FILE *f;
    long n;
    uintptr_t at[N_BUILDS];
    const struct build *bd;
    char what[160];

    if (path == NULL) {
        printf("skip %s not set: no firmware file to check\n", env);
        return;
    }
    f = fopen(path, "rb");
    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) != MOD_SIZE || fseek(f, 0, SEEK_SET) != 0) {
        snprintf(what, sizeof what, "%s: %s readable, %d bytes", env, path, MOD_SIZE);
        expect(what, 0, 1);
        if (f != NULL) {
            fclose(f);
        }
        return;
    }
    mod = malloc((size_t)n);
    if (mod == NULL || fread(mod, 1, (size_t)n, f) != (size_t)n) {
        expect("firmware file read", 0, 1);
        fclose(f);
        free(mod);
        return;
    }
    fclose(f);
    bd = which_build(mod, at);
    snprintf(what, sizeof what, "%s: the code check finds %s", env, builds[k].name);
    expect(what, bd == &builds[k], 1);
    if (bd == &builds[k]) {
        /* the data segment lies 0x1000 below its address in the file; its words hold module offsets */
        uint32_t w[3];
        memcpy(&w[0], mod + bd->slot_idle - 0x1000, 4);
        memcpy(&w[1], mod + bd->slot_ri - 0x1000, 4);
        memcpy(&w[2], mod + bd->slot_ri_event - 0x1000, 4);
        snprintf(what, sizeof what, "%s: the state tables point at its receivers", env);
        expect(what, w[0] == bd->idle_rcv + 1 && w[1] == bd->ri_rcv + 1 && w[2] == bd->ri_event + 1, 1);
    }
    free(mod);
}

static void builds_test(void)
{
    size_t n = builds[0].disp_types + 0x100;
    unsigned char *mod = calloc(1, n);
    uintptr_t at[N_BUILDS];

    if (mod == NULL) {
        expect("memory for the module image", 0, 1);
        return;
    }
    put_codes(mod, 1);
    expect("P2711's code: its build", which_build(mod, at) == &builds[1], 1);
    expect("P2711's code: P2873's first difference is its instance_of", (int)at[0], (int)builds[0].instance_of);
    put_codes(mod, 0);
    expect("both codes: the first build wins", which_build(mod, at) == &builds[0], 1);
    memset(mod, 0, n);
    put_codes(mod, 0);
    expect("P2873's code: its build", which_build(mod, at) == &builds[0], 1);
    mod[builds[0].set_image + 3] ^= 1;
    expect("one byte off: no build", which_build(mod, at) == NULL, 1);
    expect("one byte off: where P2873 differs", (int)at[0], (int)builds[0].set_image);
    expect("one byte off: where P2711 differs", (int)at[1], (int)builds[1].instance_of);
    free(mod);
    real_module("KOMO_AS_P2873", 0);
    real_module("KOMO_AS_P2711", 1);
}

int main(void)
{
    state_of = f_state_of;
    var_of = f_var_of;
    instance_of = f_instance_of;
    ri_start = f_ri_start;
    idle_start = f_idle_start;
    idle_rcv = f_rcv;
    ri_rcv = f_rcv;
    ri_event = f_ri_event;
    content_of = f_content_of;
    draw_lock = f_lock;
    draw_unlock = f_unlock;
    set_image = f_set_image;
    arrow_of = f_arrow_of;
    disp_types = types;
    phone_turn(13, 0);
    unlink(LOG_FILE);
    *(unsigned *)(cockpit.var + VAR_STYLE) = 2;
    *(unsigned *)(hud.var + VAR_STYLE) = 5;

    armed = 0;
    flag("1");
    route(&cockpit);
    expect("switch off: nothing started", ri_starts, 0);
    expect("switch off: the state's own receiver ran", rcv_calls, 1);

    armed = 1;
    route(&cockpit);
    expect("phone guides: RI started", ri_starts, 1);
    expect("phone guides: view is in RI", (int)cockpit.state, STATE_RI);
    route(&cockpit);
    expect("in RI: not started again", ri_starts, 1);

    route(&hud);
    expect("head-up display view: left alone", hud.state == STATE_IDLE && ri_starts == 1, 1);

    cockpit.state = STATE_IDLE;     /* the navigation took RI away */
    route(&cockpit);
    expect("taken away: started again", ri_starts, 2);

    flag(NULL);
    route(&cockpit);
    expect("phone stopped: back to idle", idle_starts, 1);
    route(&cockpit);
    expect("phone stopped, idle: nothing more", idle_starts, 1);

    flag("1");
    route(&cockpit);
    expect("next guidance of the phone: RI", ri_starts, 3);
    flag("0");
    route(&cockpit);
    expect("navigation guides: hands off, RI stays", idle_starts == 1 && cockpit.state == STATE_RI, 1);
    flag(NULL);
    route(&cockpit);
    expect("navigation's RI after its own stop: not ours, left alone", idle_starts, 1);

    cockpit.state = STATE_IDLE;
    flag("1");
    {
        int i;
        for (i = 0; i < 10; ++i) {
            cockpit.state = STATE_IDLE;
            route(&cockpit);
        }
    }
    expect("at most MAX_STARTS per guidance", ri_starts, 3 + MAX_STARTS);

    {
        static const int dirs[10] = { 0, 32, 64, 96, 128, 160, 192, 224, 250, 200 };
        static const int rows[10] = { 0, 10, 9, 7, 6, 4, 3, 2, 0, 3 };
        int i, ok = 1;
        for (i = 0; i < 10; ++i) {
            ok &= arrow_row(dirs[i]) == rows[i];
        }
        expect("direction -> row: straight, slight left, left, sharp left, back, sharp right, right, slight right", ok, 1);
    }

    /* the arrow */
    flag(NULL);
    cockpit.state = STATE_IDLE;
    route(&cockpit);
    flag("1");
    phone_turn(13, 64);
    images_set = 0;
    route(&cockpit);
    expect("phone turns left: RI started", (int)cockpit.state, STATE_RI);
    expect("phone turns left: arrow_crs_left, right-hand traffic", shown(), arrow(0, 9, 2));
    expect("set under the draw lock, lock given back", images_set == 1 && locks == 0, 1);
    route(&cockpit);
    expect("same turn again: not set again", images_set, 1);
    phone_turn(13, 192);
    route(&cockpit);
    expect("phone turns right: arrow_crs_right", shown(), arrow(0, 3, 2));
    phone_turn(21, 160);
    route(&cockpit);
    expect("roundabout, sharp right exit: arrow_rot_r_before_r", shown(), arrow(1, 4, 2));
    phone_turn(25, 128);
    route(&cockpit);
    expect("U-turn: arrow_crs_uturn_r (right-hand traffic)", shown(), arrow(0, 6, 2));
    phone_turn(22, 64);
    route(&cockpit);
    expect("roundabout for left-hand traffic: arrow_rot_l_left", shown(), arrow(1, 9, 1));
    phone_turn(25, 128);
    route(&cockpit);
    expect("U-turn after that: arrow_crs_uturn_l", shown(), arrow(0, 6, 1));
    phone_turn(21, 0);
    route(&cockpit);
    phone_turn(15, 0);
    route(&cockpit);
    expect("exit right: row 11", shown(), arrow(0, 11, 2));
    phone_turn(12, 224);
    route(&cockpit);
    expect("change lane to the right: keep_r", shown(), arrow(0, 13, 2));
    phone_turn(3, 0);
    route(&cockpit);
    expect("arrived: straight on", shown(), arrow(0, 0, 2));
    images_set = 0;
    phone_turn(7, 64);
    route(&cockpit);
    expect("unknown element: arrow left alone", images_set == 0 && shown() == arrow(0, 0, 2), 1);
    *(int *)(content + CONTENT_ARROW + 4) = 0x777;     /* the navigation drew its own arrow (a new picture) */
    phone_turn(13, 64);
    route(&cockpit);
    expect("picture rebuilt: arrow set again", shown(), arrow(0, 9, 2));

    flag("0");
    route(&cockpit);
    images_set = 0;
    phone_turn(13, 192);
    route(&cockpit);
    expect("Audi guides: its arrow is not touched", images_set, 0);
    flag(NULL);
    route(&cockpit);
    cockpit.state = STATE_IDLE;

    flag("1");
    *(unsigned *)(cockpit.var + VAR_STYLE) = 4;
    images_set = 0;
    route(&cockpit);
    expect("style 4 (display type 3): arrow set as well", images_set == 1 && shown() == arrow(0, 3, 2), 1);
    flag(NULL);
    route(&cockpit);
    *(unsigned *)(cockpit.var + VAR_STYLE) = 2;

    {
        uintptr_t payload[3] = { 1, 2, 0 }, msg[3];
        msg[0] = MSG_ROUTE_INFO;
        msg[1] = 0;
        msg[2] = (uintptr_t)payload;
        int before;
        flag(NULL);
        cockpit.state = STATE_RI;
        cockpit_view_ours();
        before = idle_starts;
        hook_ri_rcv(&cockpit, msg, NULL, NULL);
        expect("message for the other instance: ignored", idle_starts, before);
    }

    /* after a route of the navigation's own: its "no guidance" events (brian, 2026-12-14) */
    {
        int before, calls;
        flag(NULL);
        route(&cockpit);
        cockpit.state = STATE_IDLE;
        flag("1");
        route(&cockpit);
        expect("phone guides: RI", (int)cockpit.state, STATE_RI);
        before = idle_starts;
        calls = event_calls;
        expect("no guidance event while the phone's RI is up: returns 0", guidance_event(&cockpit, EV_CHG_GUIDANCE, 0), 0);
        guidance_event(&cockpit, EV_CHG_GUIDANCE, 0);
        guidance_event(&cockpit, EV_CHG_GUIDANCE, 2);
        expect("no guidance events: kept from RI, RI stays", event_calls == calls && idle_starts == before
            && cockpit.state == STATE_RI, 1);
        expect("counted", known_view(&cockpit)->held, 3);
        guidance_event(&cockpit, 0x4e0001, 0);
        expect("other event: goes through", event_calls, calls + 1);
        guidance_event(&cockpit, EV_CHG_GUIDANCE, 1);
        expect("the navigation guides again (status 1): goes through", event_calls, calls + 2);
        cockpit.state = STATE_RI;

        flag("0");
        route(&cockpit);
        calls = event_calls;
        before = idle_starts;
        guidance_event(&cockpit, EV_CHG_GUIDANCE, 0);
        expect("the navigation's own RI: its events go through", event_calls == calls + 1 && idle_starts == before + 1, 1);

        flag("1");
        cockpit.state = STATE_IDLE;
        route(&cockpit);
        expect("next start of the phone's RI: count from 0", known_view(&cockpit)->held, 0);
        armed = 0;
        calls = event_calls;
        guidance_event(&cockpit, EV_CHG_GUIDANCE, 0);
        expect("switch off: events go through", event_calls, calls + 1);
        armed = 1;
        calls = event_calls;
        guidance_event(&hud, EV_CHG_GUIDANCE, 0);
        expect("a view this library did not start: events go through", event_calls, calls + 1);
    }

    builds_test();

    flag(NULL);
    unlink(LOG_FILE);
    printf(failed ? "komo_as_test: FAILED\n" : "komo_as_test: all passed\n");
    return failed;
}
