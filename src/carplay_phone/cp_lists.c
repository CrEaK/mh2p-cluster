/*
 * cp_lists - see cp_lists.h.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 * Formats and merge rule after luka-dev/mib2q-carplay-rgi tel_hook.c (GPL-3.0,
 * Copyright (c) 2026 LuKa).
 */
#include "cp_lists.h"

#include <stdio.h>
#include <string.h>

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

static void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static uint64_t be_n(const uint8_t *p, size_t n) {
    uint64_t v = 0;
    while (n--) v = (v << 8) | *p++;
    return v;
}

/* Next TLV at *off within len. Returns 1 and advances *off, 0 at the end or on a bad length. */
static int next_tlv(const uint8_t *p, size_t len, size_t *off, uint16_t *id, const uint8_t **val, size_t *vlen) {
    size_t tl;
    if (*off + 4 > len) return 0;
    tl = be16(p + *off);
    if (tl < 4 || *off + tl > len) return 0;
    *id = be16(p + *off + 2);
    *val = p + *off + 4;
    *vlen = tl - 4;
    *off += tl;
    return 1;
}

size_t cp_put_tlv(uint8_t *out, size_t max, uint16_t id, const uint8_t *v, size_t n) {
    if (n > 0xFFFF - 4 || n + 4 > max) return 0;
    put_be16(out, (uint16_t)(n + 4));
    put_be16(out + 2, id);
    if (n) memcpy(out + 4, v, n);
    return n + 4;
}

size_t cp_build_message(uint8_t *out, size_t max, uint16_t msgid, const uint8_t *params, size_t n) {
    if (n > 0xFFFF - 6 || n + 6 > max) return 0;
    out[0] = 0x40;
    out[1] = 0x40;
    put_be16(out + 2, (uint16_t)(n + 6));
    put_be16(out + 4, msgid);
    if (n) memcpy(out + 6, params, n);
    return n + 6;
}

uint16_t cp_msgid(const uint8_t *msg, size_t len) {
    if (!msg || len < 6 || msg[0] != 0x40 || msg[1] != 0x40) return 0;
    return be16(msg + 4);
}

/* A group of empty TLVs, one per property id (asks the phone to send that property). */
static size_t put_props(uint8_t *out, size_t max, uint16_t id, const uint8_t *props, size_t np) {
    uint8_t grp[64];
    size_t g = 0, i, w;
    for (i = 0; i < np; i++) {
        w = cp_put_tlv(grp + g, sizeof(grp) - g, props[i], NULL, 0);
        if (!w) return 0;
        g += w;
    }
    return cp_put_tlv(out, max, id, grp, g);
}

size_t cp_build_start_lists(uint8_t *out, size_t max, uint16_t recents_max, uint16_t favorites_max) {
    /* Every property, the layout of the car-verified request (luka-dev, xPaiiN). */
    static const uint8_t recent_props[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    static const uint8_t favorite_props[] = { 0, 1, 2, 3, 4, 5 };
    uint8_t be[2], one = 1;
    size_t off = 0, w;

    if (!(w = put_props(out, max, 1, recent_props, sizeof(recent_props)))) return 0;
    off += w;
    put_be16(be, recents_max);
    if (!(w = cp_put_tlv(out + off, max - off, 3, be, 2))) return 0;
    off += w;
    if (!(w = cp_put_tlv(out + off, max - off, 4, &one, 1))) return 0;   /* combine */
    off += w;
    if (!(w = put_props(out + off, max - off, 6, favorite_props, sizeof(favorite_props)))) return 0;
    off += w;
    put_be16(be, favorites_max);
    if (!(w = cp_put_tlv(out + off, max - off, 8, be, 2))) return 0;
    return off + w;
}

/*
 * Copies an iAP2 string (UTF-8, usually NUL-terminated) into dst: stops at NUL,
 * cuts at CP_TEXT_MAX - 1 bytes without splitting a character, and turns control
 * characters (tab and line breaks included) into spaces, so the list file keeps
 * one entry per line and one field per tab.
 */
static void copy_text(char *dst, const uint8_t *v, size_t n) {
    size_t i, k;
    for (k = 0; k < n && v[k]; k++) {
    }
    if (k > CP_TEXT_MAX - 1) {
        k = CP_TEXT_MAX - 1;
        /* step back over continuation bytes to the lead byte, then drop the cut character */
        if ((v[k] & 0xC0) == 0x80) {
            while (k > 0 && (v[k] & 0xC0) == 0x80) k--;
        }
    }
    for (i = 0; i < k; i++) dst[i] = (v[i] < 0x20 || v[i] == 0x7F) ? ' ' : (char)v[i];
    dst[k] = 0;
}

static void parse_entry(const uint8_t *p, size_t len, cp_entry_t *e) {
    size_t off = 0, vl;
    uint16_t id;
    const uint8_t *v;
    memset(e, 0, sizeof(*e));
    while (next_tlv(p, len, &off, &id, &v, &vl)) {
        switch (id) {
            case 0: if (vl == 2) e->index = be16(v); break;
            case 1: copy_text(e->remote, v, vl); break;
            case 2: copy_text(e->name, v, vl); break;
            case 3: copy_text(e->label, v, vl); break;
            case 5: if (vl == 1) e->service = v[0]; break;
            case 6: if (vl == 1) e->type = v[0]; break;
            case 7: if (vl == 8) e->timestamp = be_n(v, 8); break;
            case 9: if (vl == 1) e->occurrences = v[0]; break;
            default: break;     /* 4 AddressBookID, 8 Duration */
        }
    }
}

static void add_entry(cp_list_t *l, const uint8_t *v, size_t vl) {
    if (l->n < CP_LIST_MAX) parse_entry(v, vl, &l->e[l->n++]);
}

static void set_count(cp_list_t *l, const uint8_t *v, size_t vl) {
    if (vl != 2) return;
    l->count_set = 1;
    l->count = be16(v);
}

int cp_parse_list_update(const uint8_t *params, size_t len, cp_lists_t *out) {
    size_t off = 0, vl;
    uint16_t id;
    const uint8_t *v;
    memset(out, 0, sizeof(*out));
    if (!params) return 0;
    while (next_tlv(params, len, &off, &id, &v, &vl)) {
        switch (id) {
            case 1: add_entry(&out->recents, v, vl); break;
            case 2: set_count(&out->recents, v, vl); break;
            case 6: add_entry(&out->favorites, v, vl); break;
            case 7: set_count(&out->favorites, v, vl); break;
            default: break;     /* 0 / 5: available, implied by the count */
        }
    }
    return off == len;
}

static void merge_list(cp_list_t *state, const cp_list_t *upd) {
    size_t i;
    if (upd->count_set) {
        size_t n = upd->count < CP_LIST_MAX ? upd->count : CP_LIST_MAX;
        for (i = n; i < CP_LIST_MAX; i++) state->have[i] = 0;
        state->n = n;
    }
    for (i = 0; i < upd->n; i++) {
        size_t at = upd->e[i].index;
        if (at >= CP_LIST_MAX) continue;
        state->e[at] = upd->e[i];
        state->have[at] = 1;
        if (state->n <= at) state->n = at + 1;
    }
}

void cp_merge_lists(cp_lists_t *state, const cp_lists_t *upd) {
    merge_list(&state->recents, &upd->recents);
    merge_list(&state->favorites, &upd->favorites);
}

/* Appends id to a u16 list value unless it is there. Returns bytes written to out (len or len + 2). */
static size_t extend_list(const uint8_t *v, size_t vl, uint16_t id, uint8_t *out, int *added) {
    size_t i;
    memcpy(out, v, vl);
    for (i = 0; i + 1 < vl; i += 2) {
        if (be16(v + i) == id) return vl;
    }
    put_be16(out + vl, id);
    (*added)++;
    return vl + 2;
}

size_t cp_extend_identify(const uint8_t *msg, size_t len, uint16_t sent, uint16_t received,
                          uint8_t *out, size_t max, int *added) {
    size_t off = 6, o = 6, vl;
    uint16_t id;
    const uint8_t *v;
    int seen_sent = 0, seen_recv = 0, n_added = 0;

    *added = 0;
    if (cp_msgid(msg, len) != CP_MSG_IDENTIFY || be16(msg + 2) != len || max < len + 4) return 0;
    /* first pass: well-formed, exactly one 0x0006 and one 0x0007, each an even-length list */
    while (next_tlv(msg, len, &off, &id, &v, &vl)) {
        if (id == CP_IDENT_SENT) {
            if (seen_sent++ || (vl & 1)) return 0;
        } else if (id == CP_IDENT_RECEIVED) {
            if (seen_recv++ || (vl & 1)) return 0;
        }
    }
    if (off != len || seen_sent != 1 || seen_recv != 1) return 0;

    memcpy(out, msg, 6);
    off = 6;
    while (next_tlv(msg, len, &off, &id, &v, &vl)) {
        size_t nv;
        if (id == CP_IDENT_SENT || id == CP_IDENT_RECEIVED) {
            nv = extend_list(v, vl, id == CP_IDENT_SENT ? sent : received, out + o + 4, &n_added);
            if (nv + 4 > 0xFFFF) return 0;
            put_be16(out + o, (uint16_t)(nv + 4));
            put_be16(out + o + 2, id);
            o += nv + 4;
        } else {
            memcpy(out + o, v - 4, vl + 4);
            o += vl + 4;
        }
    }
    if (o > 0xFFFF) return 0;
    put_be16(out + 2, (uint16_t)o);
    *added = n_added;
    return o;
}

void cp_describe_params(const uint8_t *params, size_t len, char *out, size_t max) {
    size_t off = 0, vl, w = 0;
    uint16_t id;
    const uint8_t *v;
    if (!max) return;
    out[0] = 0;
    while (next_tlv(params, len, &off, &id, &v, &vl) && w + 16 < max) {
        w += (size_t)snprintf(out + w, max - w, "%s%04x:%u", w ? " " : "", id, (unsigned)vl);
    }
    if (off != len && w + 8 < max) snprintf(out + w, max - w, " (bad)");
}

void cp_describe_msgid_list(const uint8_t *params, size_t len, uint16_t want, char *out, size_t max) {
    size_t off = 0, vl, i, w = 0;
    uint16_t id;
    const uint8_t *v;
    if (!max) return;
    out[0] = 0;
    while (next_tlv(params, len, &off, &id, &v, &vl)) {
        if (id != want) continue;
        for (i = 0; i + 1 < vl && w + 8 < max; i += 2) {
            w += (size_t)snprintf(out + w, max - w, "%s%04x", w ? " " : "", be16(v + i));
        }
        return;
    }
    snprintf(out, max, "(none)");
}

static size_t put_entry(char *out, size_t max, char kind, const cp_entry_t *e) {
    int w = snprintf(out, max, "%c\t%u\t%u\t%u\t%u\t%llu\t%s\t%s\t%s\n", kind, (unsigned)e->index,
                     (unsigned)(kind == 'R' ? e->type : 0), (unsigned)e->service,
                     (unsigned)(kind == 'R' ? e->occurrences : 0),
                     (unsigned long long)(kind == 'R' ? e->timestamp : 0), e->remote, e->name, e->label);
    return (w < 0 || (size_t)w >= max) ? 0 : (size_t)w;
}

static size_t count_have(const cp_list_t *l) {
    size_t i, c = 0;
    for (i = 0; i < l->n && i < CP_LIST_MAX; i++) c += l->have[i] ? 1 : 0;
    return c;
}

size_t cp_format_lists(const cp_lists_t *l, unsigned cycle, char *out, size_t max) {
    size_t o, w, i;
    int n = snprintf(out, max, "cplists\t1\t%u\n", cycle);
    if (n < 0 || (size_t)n >= max) return 0;
    o = (size_t)n;
    for (i = 0; i < l->recents.n && i < CP_LIST_MAX; i++) {
        if (!l->recents.have[i]) continue;
        if (!(w = put_entry(out + o, max - o, 'R', &l->recents.e[i]))) return 0;
        o += w;
    }
    for (i = 0; i < l->favorites.n && i < CP_LIST_MAX; i++) {
        if (!l->favorites.have[i]) continue;
        if (!(w = put_entry(out + o, max - o, 'F', &l->favorites.e[i]))) return 0;
        o += w;
    }
    n = snprintf(out + o, max - o, "end\t%u\t%u\n", (unsigned)count_have(&l->recents),
                 (unsigned)count_have(&l->favorites));
    if (n < 0 || (size_t)n >= max - o) return 0;
    return o + (size_t)n;
}

/* ------------------------------------------------------------------ mute */

size_t cp_build_mute(uint8_t *out, size_t max, int on) {
    uint8_t param[5], v = on ? 1 : 0;
    size_t n = cp_put_tlv(param, sizeof(param), 0, &v, 1);
    return n ? cp_build_message(out, max, CP_MSG_MUTE_STATUS, param, n) : 0;
}

size_t cp_extend_start_comm(const uint8_t *msg, size_t len, uint16_t prop, uint8_t *out, size_t max, int *added) {
    size_t off = 6, vl;
    uint16_t id;
    const uint8_t *v;
    int there = 0;

    *added = 0;
    if (cp_msgid(msg, len) != CP_MSG_START_COMM || be16(msg + 2) != len) return 0;
    while (next_tlv(msg, len, &off, &id, &v, &vl)) {
        if (id == prop) there = 1;
    }
    if (off != len) return 0;
    if (there) {
        if (max < len) return 0;
        memcpy(out, msg, len);
        return len;
    }
    if (len + 4 > 0xFFFF || max < len + 4) return 0;
    memcpy(out, msg, len);
    if (!cp_put_tlv(out + len, max - len, prop, NULL, 0)) return 0;
    put_be16(out + 2, (uint16_t)(len + 4));
    *added = 1;
    return len + 4;
}

int cp_comm_mute_status(const uint8_t *params, size_t len) {
    size_t off = 0, vl;
    uint16_t id;
    const uint8_t *v;
    int r = -1;
    if (!params) return -1;
    while (next_tlv(params, len, &off, &id, &v, &vl)) {
        if (id == CP_COMM_MUTE_STATUS && vl == 1) r = v[0] ? 1 : 0;
    }
    return r;
}

/* The field of `line` (ending at `end`) from *p to the next tab; advances *p past the tab. */
static int field(const char **p, const char *end, const char **f, size_t *fl) {
    const char *q = *p;
    if (q > end) return 0;
    *f = q;
    while (q < end && *q != '\t') q++;
    *fl = (size_t)(q - *f);
    *p = q < end ? q + 1 : end + 1;
    return 1;
}

static int is_text(const char *f, size_t fl, const char *want) {
    return fl == strlen(want) && memcmp(f, want, fl) == 0;
}

/* Decimal digits only, at most 18 of them. */
static int number(const char *f, size_t fl, unsigned long long *out) {
    unsigned long long v = 0;
    size_t i;
    if (fl == 0 || fl > 18) return 0;
    for (i = 0; i < fl; i++) {
        if (f[i] < '0' || f[i] > '9') return 0;
        v = v * 10 + (unsigned long long)(f[i] - '0');
    }
    *out = v;
    return 1;
}

int cp_parse_command(const char *text, size_t len, cp_command_t *out) {
    const char *p = text, *end, *f, *nl;
    size_t fl;
    unsigned long long seq = 0, t = 0;
    int line = 0, mute = -2;

    if (!text || !out) return 0;
    end = text + len;
    while (p < end) {
        const char *lp;
        nl = memchr(p, '\n', (size_t)(end - p));
        if (!nl) return 0;                  /* every line ends in a line feed */
        lp = p;
        p = nl + 1;
        if (line == 0) {
            if (!field(&lp, nl, &f, &fl) || !is_text(f, fl, "cpcmd")) return 0;
            if (!field(&lp, nl, &f, &fl) || !is_text(f, fl, "1")) return 0;
            if (lp <= nl) return 0;
        } else if (line == 1) {
            if (!field(&lp, nl, &f, &fl) || !is_text(f, fl, "mute")) return 0;
            if (!field(&lp, nl, &f, &fl) || !number(f, fl, &seq) || seq > 0xFFFFFFFFu) return 0;
            if (!field(&lp, nl, &f, &fl)) return 0;
            if (is_text(f, fl, "1")) mute = 1;
            else if (is_text(f, fl, "0")) mute = 0;
            else if (is_text(f, fl, "-")) mute = -1;
            else return 0;
            if (!field(&lp, nl, &f, &fl) || !number(f, fl, &t)) return 0;
            if (lp <= nl) return 0;
        } else if (line == 2) {
            if (!field(&lp, nl, &f, &fl) || !is_text(f, fl, "end") || lp <= nl) return 0;
        } else {
            return 0;
        }
        line++;
    }
    if (line != 3) return 0;
    out->seq = (unsigned)seq;
    out->mute = mute;
    out->time_ms = t;
    return 1;
}

size_t cp_format_state(unsigned cycle, int avail, unsigned sent_seq, int sent_value, unsigned reports,
                       int reported, char *out, size_t max) {
    int n = snprintf(out, max, "cpstate\t1\t%u\nmute\t%d\t%u\t%d\t%u\t%d\nend\n", cycle, avail ? 1 : 0,
                     sent_seq, sent_value < 0 ? -1 : (sent_value ? 1 : 0), reports,
                     reported < 0 ? -1 : (reported ? 1 : 0));
    return (n < 0 || (size_t)n >= max) ? 0 : (size_t)n;
}
