/*
 * mt_core - see mt_core.h.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include "mt_core.h"

#include <string.h>

void mt_init(struct mt_state *st, int fingers) {
    int i;
    memset(st, 0, sizeof *st);
    if (fingers < 1) fingers = 1;
    if (fingers > MT_MAX_FINGERS) fingers = MT_MAX_FINGERS;
    st->fingers = fingers;
    /* 1/1, not 0/0: the unit's own descriptor gives X and Y a minimum of 1 */
    for (i = 0; i < fingers; i++) st->slot[i].x = st->slot[i].y = 1;
}

static long dist2(const struct mt_slot *s, const struct mt_event *e) {
    long dx = (long)s->x - e->x, dy = (long)s->y - e->y;
    return dx * dx + dy * dy;
}

int mt_track(struct mt_state *st, const struct mt_event *ev, size_t count,
             int release_all, struct mt_event *out) {
    int ev_used[MT_MAX_EVENTS] = {0};
    int slot_used[MT_MAX_FINGERS] = {0};
    int n = st->fingers, i, down = 0;
    size_t e;

    if (count > MT_MAX_EVENTS) count = MT_MAX_EVENTS;

    /* fingers that are down take the nearest touch of this call, closest pair first */
    for (;;) {
        long best = -1;
        int bs = -1;
        size_t be = 0;
        for (i = 0; i < n; i++) {
            if (!st->slot[i].active || slot_used[i]) continue;
            for (e = 0; e < count; e++) {
                long d;
                if (ev_used[e]) continue;
                d = dist2(&st->slot[i], &ev[e]);
                if (best < 0 || d < best) { best = d; bs = i; be = e; }
            }
        }
        if (bs < 0) break;
        slot_used[bs] = 1;
        ev_used[be] = 1;
        st->slot[bs].x = ev[be].x;
        st->slot[bs].y = ev[be].y;
        st->slot[bs].active = ev[be].touch && !release_all;
    }

    /* a finger that is down and got no touch has gone without a word: let it go */
    for (i = 0; i < n; i++)
        if (st->slot[i].active && !slot_used[i]) st->slot[i].active = 0;

    /* what is left and down is a new finger: lowest free place, none free = dropped */
    for (e = 0; e < count; e++) {
        if (ev_used[e] || !ev[e].touch || release_all) continue;
        for (i = 0; i < n; i++) {
            if (st->slot[i].active || slot_used[i]) continue;
            slot_used[i] = 1;
            st->slot[i].x = ev[e].x;
            st->slot[i].y = ev[e].y;
            st->slot[i].active = 1;
            break;
        }
    }

    for (i = 0; i < n; i++) {
        out[i].x = st->slot[i].x;
        out[i].y = st->slot[i].y;
        out[i].touch = st->slot[i].active ? 1 : 0;
        out[i].pad = 0;
        down += st->slot[i].active;
    }
    return down;
}

/* HID short items, written out from the HID 1.11 item format and the usage
 * tables (Digitizers 0x0D: Touch Screen 0x04, Finger 0x22, Touch 0x33,
 * Transducer Index 0x38; Generic Desktop 0x01: X 0x30, Y 0x31). */
static const uint8_t k_head[] = {
    0x05, 0x0D,             /* Usage Page (Digitizers) */
    0x09, 0x04,             /* Usage (Touch Screen) */
    0xA1, 0x01              /* Collection (Application) */
};

size_t mt_apple_descriptor(uint8_t *dst, size_t cap, int fingers, uint16_t x_max, uint16_t y_max) {
    size_t n = 0;
    int i;
    if (fingers < 1 || fingers > MT_MAX_FINGERS) return 0;
#define PUT(...) do { const uint8_t b_[] = { __VA_ARGS__ }; \
        if (n + sizeof b_ > cap) return 0; memcpy(dst + n, b_, sizeof b_); n += sizeof b_; } while (0)
    if (sizeof k_head > cap) return 0;
    memcpy(dst, k_head, sizeof k_head);
    n = sizeof k_head;
    for (i = 0; i < fingers; i++) {
        PUT(0x05, 0x0D,                         /* Usage Page (Digitizers) */
            0x09, 0x22,                         /* Usage (Finger) */
            0xA1, 0x02,                         /* Collection (Logical) */
            0x09, 0x38,                         /*   Usage (Transducer Index) */
            0x15, 0x00,                         /*   Logical Minimum (0) */
            0x25, 0x7F,                         /*   Logical Maximum (127) */
            0x75, 0x08, 0x95, 0x01,             /*   8 bits, 1 field */
            0x81, 0x02,                         /*   Input (Data, Variable, Absolute) */
            0x09, 0x33,                         /*   Usage (Touch) */
            0x25, 0x01,                         /*   Logical Maximum (1) */
            0x75, 0x01, 0x95, 0x01,             /*   1 bit */
            0x81, 0x02,                         /*   Input (Data, Variable, Absolute) */
            0x75, 0x07, 0x95, 0x01,             /*   7 bits */
            0x81, 0x01,                         /*   Input (Constant): padding */
            0x05, 0x01,                         /*   Usage Page (Generic Desktop) */
            0x09, 0x30,                         /*   Usage (X) */
            0x26, (uint8_t)x_max, (uint8_t)(x_max >> 8),
            0x75, 0x10, 0x95, 0x01,             /*   16 bits */
            0x81, 0x02,                         /*   Input (Data, Variable, Absolute) */
            0x09, 0x31,                         /*   Usage (Y) */
            0x26, (uint8_t)y_max, (uint8_t)(y_max >> 8),
            0x81, 0x02,                         /*   Input (Data, Variable, Absolute) */
            0xC0);                              /* End Collection */
    }
    PUT(0xC0);                                  /* End Collection */
#undef PUT
    return n;
}

void mt_apple_report(uint8_t *dst, const struct mt_event *slots, int fingers) {
    int i;
    for (i = 0; i < fingers; i++) {
        uint8_t *p = dst + i * MT_APPLE_BYTES;
        p[0] = (uint8_t)i;
        p[1] = slots[i].touch ? 1 : 0;
        p[2] = (uint8_t)slots[i].x;
        p[3] = (uint8_t)((uint16_t)slots[i].x >> 8);
        p[4] = (uint8_t)slots[i].y;
        p[5] = (uint8_t)((uint16_t)slots[i].y >> 8);
    }
}
