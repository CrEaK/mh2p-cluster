/*
 * Host test of multitouch.c and mt_core.c: the hook compiled into this
 * program, libairplay's two functions from test/fake.c behind it.
 */
#define SESSION_LOG "/tmp/multitouch-sessions.log"
#include "../multitouch.c"
#include "../mt_core.c"

#include <unistd.h>

extern int fake_create_calls, fake_fill_calls;
extern unsigned long fake_last_fingers, fake_last_count, fake_last_max;

static int g_checks, g_fails;

#define CHECK(c) do { g_checks++; if (!(c)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void set_off(int off) {
    FILE *f;
    unlink(OFF_TMP);
    if (!off) return;
    f = fopen(OFF_TMP, "w");
    fclose(f);
}

/* How often the log has this text. */
static int count_in(const char *path, const char *text) {
    FILE *f = fopen(path, "r");
    char line[1024];
    int n = 0;
    if (f == NULL) return 0;
    while (fgets(line, sizeof line, f) != NULL) n += strstr(line, text) != NULL;
    fclose(f);
    return n;
}

static int log_count(const char *text) { return count_in(LOG_PATH, text); }
static int slog_count(const char *text) { return count_in(SESSION_LOG, text); }

static struct mt_event E(int x, int y, int t) {
    struct mt_event e;
    memset(&e, 0, sizeof e);
    e.x = (int16_t)x; e.y = (int16_t)y; e.touch = (uint8_t)t;
    return e;
}

static uint8_t *fill(const struct mt_event *ev, size_t n, size_t max, size_t *len) {
    uint8_t *buf = NULL;
    *len = 0;
    CHECK(HIDMultiTouchScreenFillReport(&buf, len, ev, n, max, 0) == 0);
    return buf;
}

static uint8_t *create(struct desc_params *p, size_t *len) {
    uint8_t *d = NULL;
    *len = 0;
    CHECK(HIDMultiTouchScreenCreateDescriptor(&d, len, p) == 0);
    return d;
}

/* Walks a report descriptor's short items; returns the input bits it declares, -1 if malformed. */
static int input_bits(const uint8_t *d, size_t n, int *collections_left, int *fingers, int *indexes) {
    size_t i = 0;
    int size = 0, cnt = 0, bits = 0, depth = 0;
    unsigned page = 0;
    *fingers = *indexes = 0;
    while (i < n) {
        uint8_t b = d[i];
        int len = b & 3, tag = b & 0xfc;
        unsigned v = 0;
        int k;
        if (len == 3) len = 4;
        if (i + 1 + (size_t)len > n) return -1;
        for (k = 0; k < len; k++) v |= (unsigned)d[i + 1 + k] << (8 * k);
        if (tag == 0x04) page = v;
        else if (tag == 0x74) size = (int)v;
        else if (tag == 0x94) cnt = (int)v;
        else if (tag == 0x80) bits += size * cnt;
        else if (tag == 0xa0) depth++;
        else if (tag == 0xc0) depth--;
        else if (tag == 0x08 && page == 0x0d && v == 0x22) (*fingers)++;
        else if (tag == 0x08 && page == 0x0d && v == 0x38) (*indexes)++;
        if (depth < 0) return -1;
        i += 1 + (size_t)len;
    }
    *collections_left = depth;
    return bits;
}

static void test_core(void) {
    struct mt_state st;
    struct mt_event ev[4], out[MT_MAX_FINGERS];

    mt_init(&st, 2);
    CHECK(st.fingers == 2 && st.slot[1].x == 1 && st.slot[1].y == 1);

    /* one finger: down, move, up */
    ev[0] = E(100, 200, 1);
    CHECK(mt_track(&st, ev, 1, 0, out) == 1);
    CHECK(out[0].x == 100 && out[0].y == 200 && out[0].touch == 1 && out[1].touch == 0);
    ev[0] = E(110, 205, 1);
    CHECK(mt_track(&st, ev, 1, 0, out) == 1 && out[0].x == 110 && out[0].touch == 1);
    ev[0] = E(110, 205, 0);
    CHECK(mt_track(&st, ev, 1, 0, out) == 0 && out[0].x == 110 && out[0].touch == 0);

    /* pinch: second finger comes, both move apart */
    ev[0] = E(400, 300, 1);
    CHECK(mt_track(&st, ev, 1, 0, out) == 1 && out[0].touch == 1);
    ev[0] = E(400, 300, 1); ev[1] = E(700, 300, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 2);
    CHECK(out[0].x == 400 && out[1].x == 700 && out[1].touch == 1);
    ev[0] = E(380, 300, 1); ev[1] = E(720, 300, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 2 && out[0].x == 380 && out[1].x == 720);

    /* the unit orders by its finger number, not by place: order swapped, places stay */
    ev[0] = E(730, 300, 1); ev[1] = E(370, 300, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 2 && out[0].x == 370 && out[1].x == 730);

    /* first finger lifts first: comes once with touch 0 ... */
    ev[0] = E(370, 300, 0); ev[1] = E(735, 300, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 1);
    CHECK(out[0].touch == 0 && out[0].x == 370 && out[1].touch == 1 && out[1].x == 735);
    /* ... then the second one is alone at index 0 of the list and must stay in place 1 */
    ev[0] = E(740, 300, 1);
    CHECK(mt_track(&st, ev, 1, 0, out) == 1);
    CHECK(out[0].touch == 0 && out[1].touch == 1 && out[1].x == 740);
    /* a new finger takes the free place 0 */
    ev[0] = E(200, 500, 1); ev[1] = E(740, 300, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 2 && out[0].x == 200 && out[1].x == 740);

    /* a finger that vanishes without a release is let go where it was */
    ev[0] = E(200, 500, 1);
    CHECK(mt_track(&st, ev, 1, 0, out) == 1 && out[0].touch == 1 && out[1].touch == 0 && out[1].x == 740);
    /* empty list: everything up */
    CHECK(mt_track(&st, ev, 0, 0, out) == 0 && out[0].touch == 0 && out[1].touch == 0);

    /* third finger: no place, dropped; the two keep theirs */
    ev[0] = E(100, 100, 1); ev[1] = E(500, 100, 1);
    CHECK(mt_track(&st, ev, 2, 0, out) == 2);
    ev[0] = E(100, 100, 1); ev[1] = E(500, 100, 1); ev[2] = E(900, 400, 1);
    CHECK(mt_track(&st, ev, 3, 0, out) == 2 && out[0].x == 100 && out[1].x == 500);

    /* release flag: all up, positions taken */
    ev[0] = E(105, 100, 1); ev[1] = E(505, 100, 1);
    CHECK(mt_track(&st, ev, 2, 1, out) == 0 && out[0].x == 105 && out[0].touch == 0 && out[1].touch == 0);

    /* a release of a finger nobody knows is ignored */
    ev[0] = E(50, 50, 0);
    CHECK(mt_track(&st, ev, 1, 0, out) == 0 && out[0].x == 105);

    /* more touches than the function looks at */
    {
        struct mt_event many[MT_MAX_EVENTS + 4];
        int i;
        for (i = 0; i < MT_MAX_EVENTS + 4; i++) many[i] = E(10 * i, 10, 1);
        CHECK(mt_track(&st, many, MT_MAX_EVENTS + 4, 0, out) == 2);
    }

    mt_init(&st, 99);
    CHECK(st.fingers == MT_MAX_FINGERS);
    mt_init(&st, 0);
    CHECK(st.fingers == 1);
}

static void test_apple_descriptor(void) {
    uint8_t d[MT_APPLE_DESC_MAX];
    int left = -1, fingers = 0, idx = 0, n;
    size_t len;
    for (n = 1; n <= MT_MAX_FINGERS; n++) {
        len = mt_apple_descriptor(d, sizeof d, n, 1536, 720);
        CHECK(len > 0 && len <= sizeof d);
        CHECK(input_bits(d, len, &left, &fingers, &idx) == n * MT_APPLE_BYTES * 8);
        CHECK(left == 0 && fingers == n && idx == n);
        CHECK(d[len - 1] == 0xc0 && d[0] == 0x05 && d[1] == 0x0d && d[3] == 0x04);
    }
    CHECK(mt_apple_descriptor(d, 20, 2, 1536, 720) == 0);
    CHECK(mt_apple_descriptor(d, sizeof d, 0, 1536, 720) == 0);
    CHECK(mt_apple_descriptor(d, sizeof d, MT_MAX_FINGERS + 1, 1536, 720) == 0);
    /* the maxima land where the parser expects them */
    len = mt_apple_descriptor(d, sizeof d, 1, 0x0560, 0x0280);
    {
        size_t i;
        int x = 0, y = 0;
        for (i = 0; i + 2 < len; i++) {
            if (d[i] == 0x26 && d[i + 1] == 0x60 && d[i + 2] == 0x05) x++;
            if (d[i] == 0x26 && d[i + 1] == 0x80 && d[i + 2] == 0x02) y++;
        }
        CHECK(x == 1 && y == 1);
    }
}

static void test_hook(void) {
    struct desc_params p = {1376, 640, 1};
    struct desc_params odd;
    struct mt_event ev[3];
    uint8_t *d, *r;
    size_t len;
    int left, fingers, idx, i;

    /* loaded means on: our descriptor, libairplay's function is not asked */
    set_off(0);
    fake_create_calls = fake_fill_calls = 0;
    d = create(&p, &len);
    CHECK(len == 117 && fake_create_calls == 0 && p.fingers == 1);
    CHECK(input_bits(d, len, &left, &fingers, &idx) == 2 * 48 && left == 0 && fingers == 2 && idx == 2);
    free(d);
    ev[0] = E(300, 200, 1);
    r = fill(ev, 1, 1, &len);
    CHECK(len == 12 && fake_fill_calls == 0);
    CHECK(r[0] == 0 && r[1] == 1 && r[2] == (300 & 0xff) && r[3] == 1 && r[4] == 200 && r[5] == 0);
    CHECK(r[6] == 1 && r[7] == 0 && r[8] == 1 && r[9] == 0 && r[10] == 1);     /* idle place: number 1, up, 1/1 */
    free(r);
    ev[0] = E(300, 200, 1); ev[1] = E(600, 250, 1);
    r = fill(ev, 2, 1, &len);
    CHECK(r[1] == 1 && r[6] == 1 && r[7] == 1 && r[8] == (600 & 0xff) && r[9] == 2 && r[10] == 250);
    free(r);
    ev[0] = E(300, 200, 0); ev[1] = E(610, 250, 1);
    r = fill(ev, 2, 1, &len);
    CHECK(r[1] == 0 && r[7] == 1);
    free(r);
    ev[0] = E(620, 250, 1);                                         /* second finger alone: stays in place 1 */
    r = fill(ev, 1, 1, &len);
    CHECK(r[0] == 0 && r[1] == 0 && r[2] == (300 & 0xff) && r[6] == 1 && r[7] == 1 && r[8] == (620 & 0xff));
    free(r);
    ev[0] = E(620, 250, 0);
    r = fill(ev, 1, 1, &len);
    CHECK(r[1] == 0 && r[7] == 0);
    free(r);
    ev[0] = E(300, 200, 1); ev[1] = E(600, 250, 1); ev[2] = E(900, 300, 1);   /* a third touch has no place */
    r = fill(ev, 3, 1, &len);
    CHECK(len == 12 && r[1] == 1 && r[7] == 1);
    free(r);
    CHECK(fake_fill_calls == 0);
    /* the log that reaches the card: told, first two fingers once, nothing about the end yet */
    CHECK(slog_count("the iPhone is told 2 fingers with a number each (the unit asks for 1, 1376x640)") == 1);
    CHECK(slog_count("two fingers down for the first time in this connection") == 1);
    CHECK(slog_count("end of the connection") == 0);

    /* the off file, read at the next connection: everything as the unit asks */
    set_off(1);
    d = create(&p, &len);
    CHECK(slog_count("end of the connection: 6 touch reports, two fingers down 2 time(s)") == 1);
    CHECK(slog_count("touch left as the unit has it, " OFF_TMP " is there") == 1);
    CHECK(len == 62 && fake_last_fingers == 1 && fake_create_calls == 1);
    free(d);
    ev[0] = E(300, 200, 1); ev[1] = E(600, 200, 1);
    r = fill(ev, 2, 1, &len);
    CHECK(len == 5 && fake_last_count == 2 && fake_last_max == 1);
    CHECK(r[0] == 1 && r[1] == (300 & 0xff) && r[2] == (300 >> 8));
    free(r);
    CHECK(log_count("passed on unchanged, " OFF_TMP " is there") == 1);

    /* gone again: on at the next connection */
    set_off(0);
    d = create(&p, &len);
    CHECK(len == 117);
    free(d);

    /* a structure that does not look like the known one is left to the unit */
    fake_create_calls = 0;
    odd = p; odd.fingers = 0;
    d = create(&odd, &len); CHECK(len == 7 && fake_create_calls == 1); free(d);
    odd = p; odd.fingers = 0x00010001;
    d = create(&odd, &len); CHECK(fake_create_calls == 2); free(d);
    odd = p; odd.x_max = 0;
    d = create(&odd, &len); CHECK(len == 62 && fake_create_calls == 3); free(d);
    odd = p; odd.y_max = 0x9000;
    d = create(&odd, &len); CHECK(len == 62 && fake_create_calls == 4); free(d);
    ev[0] = E(300, 200, 1);
    r = fill(ev, 1, 1, &len);
    CHECK(len == 5);
    free(r);
    CHECK(log_count("does not look like the known structure") == 4);

    /* the log stops after LOG_CHANGES changes of one connection and says so once */
    d = create(&p, &len);
    free(d);
    for (i = 0; i < 3 * LOG_CHANGES; i++) {
        ev[0] = E(300, 200, 1); ev[1] = E(600, 250, 1);
        r = fill(ev, 1 + (i & 1), 1, &len);
        free(r);
    }
    CHECK(log_count("further changes of this connection are not written") == 1);
    CHECK(log_count("finger(s) down") < 3 * LOG_CHANGES);
    d = create(&p, &len);                                           /* next connection: written again */
    free(d);
    i = log_count("finger(s) down");
    ev[0] = E(300, 200, 1);
    r = fill(ev, 1, 1, &len);
    free(r);
    CHECK(log_count("finger(s) down") == i + 1);

    /* dio_manager ends: the counts of the last connection, once */
    i = slog_count("end of the connection");
    unloaded();
    CHECK(slog_count("end of the connection: 1 touch reports, two fingers down 0 time(s)") == 1);
    unloaded();
    CHECK(slog_count("end of the connection") == i + 1);
}

int main(void) {
    unlink(LOG_PATH);
    unlink(SESSION_LOG);
    CHECK(sizeof(struct mt_event) == 6);
    CHECK(sizeof(struct desc_params) == 8);
    test_core();
    test_apple_descriptor();
    test_hook();
    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails != 0;
}
