/*
 * mt_core - the part of multitouch.so that needs no unit: which finger sits in
 * which place of the report, and the "apple" form of descriptor and report.
 * Tested on the host by test.sh.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MT_CORE_H
#define MT_CORE_H

#include <stddef.h>
#include <stdint.h>

#define MT_MAX_FINGERS 5        /* places in a report, at most */
#define MT_MAX_EVENTS  16       /* touches looked at in one call, at most */

/* One touch as dio_manager hands it to HIDMultiTouchScreenFillReport: 6 bytes,
 * stream pixels (window offset already taken off), touch 1 = finger down. */
struct mt_event {
    int16_t x;
    int16_t y;
    uint8_t touch;
    uint8_t pad;
};

struct mt_slot {
    int active;                 /* a finger is down in this place */
    int16_t x, y;               /* where it was last */
};

struct mt_state {
    int fingers;                /* places in use, 1..MT_MAX_FINGERS */
    struct mt_slot slot[MT_MAX_FINGERS];
};

void mt_init(struct mt_state *st, int fingers);

/* Sorts the touches of one call into the places of the report. The unit names
 * no finger: its list is ordered by the HMI's finger number, a finger that was
 * let go comes once with touch 0 and is missing afterwards, so the second
 * finger moves up to place 0. Here every finger keeps its place for as long as
 * it is down (matched by the nearest last position). out gets st->fingers
 * entries. Returns the number of fingers down after the call. */
int mt_track(struct mt_state *st, const struct mt_event *ev, size_t count,
             int release_all, struct mt_event *out);

/* "apple" form: per finger an index byte (Transducer Index), one touch bit,
 * X and Y. mt_apple_descriptor returns the length written, 0 if it does not
 * fit. mt_apple_report writes fingers * MT_APPLE_BYTES bytes. */
#define MT_APPLE_BYTES 6
#define MT_APPLE_DESC_MAX (6 + MT_MAX_FINGERS * 64 + 1)

size_t mt_apple_descriptor(uint8_t *dst, size_t cap, int fingers, uint16_t x_max, uint16_t y_max);
void mt_apple_report(uint8_t *dst, const struct mt_event *slots, int fingers);

#endif
