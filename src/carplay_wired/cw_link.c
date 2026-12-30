/*
 * cw_link - see cw_link.h.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include "cw_link.h"

#include <stdio.h>
#include <string.h>

static unsigned be16(const uint8_t *p) {
    return ((unsigned)p[0] << 8) | p[1];
}

uint8_t cw_cksum(const uint8_t *b, size_t n) {
    unsigned s = 0;
    size_t i;
    for (i = 0; i < n; i++) s += b[i];
    return (uint8_t)(0x100 - (s & 0xFF));
}

int cw_pkt_parse(const uint8_t *b, size_t len, cw_pkt_t *p) {
    size_t total;
    if (!b || !len) return 0;
    if (b[0] != 0xFF) return -1;
    if (len < 2) return 0;
    if (b[1] != 0x5A) return -1;
    if (len < CW_HDR) return 0;
    total = be16(b + 2);
    if (total < CW_HDR || total == CW_HDR + 1) return -1;       /* a payload has at least one byte */
    if (cw_cksum(b, CW_HDR - 1) != b[CW_HDR - 1]) return -1;
    if (len < total) return 0;
    if (total > CW_HDR && cw_cksum(b + CW_HDR, total - CW_HDR - 1) != b[total - 1]) return -1;
    if (p) {
        p->ctl = b[4];
        p->seq = b[5];
        p->ack = b[6];
        p->sid = b[7];
        p->total = total;
        p->plen = total > CW_HDR ? total - CW_HDR - 1 : 0;
        p->payload = p->plen ? b + CW_HDR : NULL;
    }
    return (int)total;
}

size_t cw_pkt_build(uint8_t *out, size_t cap, const cw_pkt_t *h, const uint8_t *payload, size_t plen) {
    size_t total = CW_HDR + (plen ? plen + 1 : 0);
    if (!out || !h || total > cap || total > 65535) return 0;
    out[0] = 0xFF;
    out[1] = 0x5A;
    out[2] = (uint8_t)(total >> 8);
    out[3] = (uint8_t)total;
    out[4] = h->ctl;
    out[5] = h->seq;
    out[6] = h->ack;
    out[7] = h->sid;
    out[8] = cw_cksum(out, CW_HDR - 1);
    if (plen) {
        memmove(out + CW_HDR, payload, plen);
        out[total - 1] = cw_cksum(out + CW_HDR, plen);
    }
    return total;
}

int cw_syn_parse(const uint8_t *payload, size_t plen, cw_syn_t *s) {
    size_t i;
    if (!payload || !s || plen < 10 || (plen - 10) % 3) return 0;
    memset(s, 0, sizeof(*s));
    s->version = payload[0];
    s->max_outstanding = payload[1];
    s->max_len = (uint16_t)be16(payload + 2);
    s->retx_ms = (uint16_t)be16(payload + 4);
    s->cumack_ms = (uint16_t)be16(payload + 6);
    s->max_retx = payload[8];
    s->max_cumack = payload[9];
    for (i = 10; i + 3 <= plen && s->nsess < CW_SESS_MAX; i += 3) {
        s->sess[s->nsess].id = payload[i];
        s->sess[s->nsess].type = payload[i + 1];
        s->sess[s->nsess].ver = payload[i + 2];
        s->nsess++;
    }
    return 1;
}

int cw_syn_control(const cw_syn_t *s) {
    int i;
    for (i = 0; s && i < s->nsess; i++) {
        if (s->sess[i].type == CW_SESS_CONTROL) return s->sess[i].id;
    }
    return -1;
}

int cw_seq_ahead(uint8_t newest, uint8_t seq) {
    uint8_t d = (uint8_t)(seq - newest);
    return d != 0 && d < 128;
}

uint16_t cw_msgid(const uint8_t *m, size_t len) {
    if (!m || len < 6 || m[0] != 0x40 || m[1] != 0x40) return 0;
    return (uint16_t)be16(m + 4);
}

int cw_split(const uint8_t *payload, size_t plen, size_t *off, size_t *len, int max) {
    size_t o = 0;
    int n = 0;
    if (!payload || !plen) return 0;
    while (o < plen) {
        size_t l;
        if (plen - o < 6 || payload[o] != 0x40 || payload[o + 1] != 0x40) return 0;
        l = be16(payload + o + 2);
        if (l < 6 || l > plen - o) return 0;
        if (n >= max) return 0;
        off[n] = o;
        len[n] = l;
        n++;
        o += l;
    }
    return n;
}

void cw_asm_reset(cw_asm_t *a) {
    a->have = a->want = a->skip = 0;
    a->lost = 0;
}

int cw_asm_at_boundary(const cw_asm_t *a) {
    return !a->lost && !a->have && !a->skip;
}

void cw_asm_feed(cw_asm_t *a, const uint8_t *payload, size_t plen, cw_msg_cb cb, void *ctx) {
    size_t o = 0;
    if (a->lost || !payload) return;
    while (o < plen) {
        if (a->skip) {
            size_t t = plen - o < a->skip ? plen - o : a->skip;
            a->skip -= t;
            o += t;
            continue;
        }
        if (a->have < 6) {              /* collecting the header */
            a->buf[a->have++] = payload[o++];
            if (a->have == 1 && a->buf[0] != 0x40) { a->lost = 1; a->have = 0; return; }
            if (a->have == 2 && a->buf[1] != 0x40) { a->lost = 1; a->have = 0; return; }
            if (a->have < 6) continue;
            a->want = be16(a->buf + 2);
            if (a->want < 6) { a->lost = 1; a->have = 0; return; }
            if (a->want > CW_MSG_MAX) {
                if (cb) cb(ctx, NULL, a->want, (uint16_t)be16(a->buf + 4));
                a->skip = a->want - 6;
                a->have = a->want = 0;
                continue;
            }
        } else {
            size_t t = plen - o < a->want - a->have ? plen - o : a->want - a->have;
            memcpy(a->buf + a->have, payload + o, t);
            a->have += t;
            o += t;
        }
        if (a->want && a->have == a->want) {
            if (cb) cb(ctx, a->buf, a->want, (uint16_t)be16(a->buf + 4));
            a->have = a->want = 0;
        }
    }
}

void cw_stream_reset(cw_stream_t *s) {
    s->have = 0;
    s->dropped = 0;
    s->start_seq = 0;
}

static const uint8_t START_SEQ[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };

void cw_stream_feed(cw_stream_t *s, const uint8_t *b, size_t len, cw_pkt_cb cb, void *ctx) {
    for (;;) {
        size_t room = sizeof(s->buf) - s->have, t = len < room ? len : room, p = 0;
        if (t) {
            memcpy(s->buf + s->have, b, t);
            s->have += t;
            b += t;
            len -= t;
        }
        while (p < s->have) {
            cw_pkt_t pk;
            int r;
            if (s->have - p >= 6 && !memcmp(s->buf + p, START_SEQ, 6)) {
                s->start_seq++;
                p += 6;
                continue;
            }
            if (s->have - p < 6 && !memcmp(s->buf + p, START_SEQ, s->have - p)) break;
            r = cw_pkt_parse(s->buf + p, s->have - p, &pk);
            if (r > 0) {
                if (cb) cb(ctx, &pk);
                p += (size_t)r;
            } else if (r == 0) {
                break;                  /* the rest may be the start of a packet */
            } else {
                p++;
                s->dropped++;
            }
        }
        memmove(s->buf, s->buf + p, s->have - p);
        s->have -= p;
        if (!len) break;
        if (s->have == sizeof(s->buf)) {    /* cannot happen with packets of at most 65535 bytes */
            s->dropped += s->have;
            s->have = 0;
        }
    }
}

char *cw_describe_params(const uint8_t *params, size_t len, char *out, size_t cap) {
    size_t o = 0, w = 0;
    if (!cap) return out;
    out[0] = 0;
    while (params && o + 4 <= len) {
        size_t l = be16(params + o);
        int n;
        if (l < 4 || l > len - o) {
            snprintf(out + w, cap - w, "%s(ends unevenly)", w ? " " : "");
            break;
        }
        n = snprintf(out + w, cap - w, "%s%04x:%u", w ? " " : "", be16(params + o + 2), (unsigned)(l - 4));
        if (n < 0 || (size_t)n >= cap - w) {
            if (cap - w > 4) memcpy(out + cap - 4, "...", 4);
            break;
        }
        w += (size_t)n;
        o += l;
    }
    if (params && o < len && o + 4 > len && w + 20 < cap) snprintf(out + w, cap - w, "%s(ends unevenly)", w ? " " : "");
    return out;
}

char *cw_describe_idlist(const uint8_t *params, size_t len, uint16_t param, char *out, size_t cap) {
    size_t o = 0, w = 0;
    if (!cap) return out;
    out[0] = 0;
    while (params && o + 4 <= len) {
        size_t l = be16(params + o), i;
        if (l < 4 || l > len - o) break;
        if (be16(params + o + 2) == param) {
            for (i = 4; i + 2 <= l; i += 2) {
                int n = snprintf(out + w, cap - w, "%s%04x", w ? " " : "", be16(params + o + i));
                if (n < 0 || (size_t)n >= cap - w) return out;
                w += (size_t)n;
            }
        }
        o += l;
    }
    return out;
}
