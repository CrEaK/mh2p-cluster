/*
 * cw_link - the iAP2 link layer as far as carplay_wired.so needs it: link
 * packets (parse, build, checksums), the link synchronisation payload, the
 * byte stream of a receiving transport, and control-session messages inside
 * packet payloads. No hooks and no I/O here, so it is tested on the host
 * (src/carplay_wired/test.sh).
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Link packet:  FF 5A | length (2, big endian, whole packet) | control |
 *               sequence | acknowledge | session id | header checksum |
 *               payload | payload checksum
 * A packet of 9 bytes has no payload and no payload checksum. Each checksum
 * makes the 8-bit sum of the bytes it covers, itself included, zero.
 * Control-session message: 40 40 | length (2, whole message) | id (2) | params.
 */
#ifndef CW_LINK_H
#define CW_LINK_H

#include <stddef.h>
#include <stdint.h>

#define CW_HDR          9
#define CW_CTL_SYN      0x80
#define CW_CTL_ACK      0x40
#define CW_CTL_EAK      0x20
#define CW_CTL_RST      0x10
#define CW_CTL_SLP      0x08

#define CW_SESS_CONTROL 0
#define CW_SESS_MAX     8
#define CW_MSG_MAX      16384   /* longest control-session message put together */
#define CW_STREAM_MAX   (65535 + 16)

#define CW_MSG_IDENTIFY       0x1D01
#define CW_MSG_IDENT_ACCEPTED 0x1D02
#define CW_MSG_IDENT_REJECTED 0x1D03

typedef struct {
    uint8_t ctl, seq, ack, sid;
    const uint8_t *payload;     /* NULL without payload */
    size_t plen;
    size_t total;               /* bytes of the whole packet */
} cw_pkt_t;

typedef struct {
    uint8_t version, max_outstanding, max_retx, max_cumack;
    uint16_t max_len, retx_ms, cumack_ms;
    int nsess;
    struct { uint8_t id, type, ver; } sess[CW_SESS_MAX];
} cw_syn_t;

/* The byte that makes the 8-bit sum of b[0..n) plus itself zero. */
uint8_t cw_cksum(const uint8_t *b, size_t n);

/* One packet at b. Returns its length, 0 if b holds only the start of what may be one, -1 if b
 * does not start with a well-formed packet (start bytes, length, either checksum). */
int cw_pkt_parse(const uint8_t *b, size_t len, cw_pkt_t *p);

/* Writes a packet with h's control, sequence, acknowledge and session id around payload. Returns
 * its length, 0 if it does not fit cap or would be longer than 65535 bytes. */
size_t cw_pkt_build(uint8_t *out, size_t cap, const cw_pkt_t *h, const uint8_t *payload, size_t plen);

/* The payload of a SYN packet. Returns 1 if it is well-formed. */
int cw_syn_parse(const uint8_t *payload, size_t plen, cw_syn_t *s);
/* The id of the first control session in s, -1 if there is none. */
int cw_syn_control(const cw_syn_t *s);

/* Is seq a packet after `newest` (1) or `newest` itself or one before it, a retransmission (0)?
 * Sequence numbers wrap at 256. */
int cw_seq_ahead(uint8_t newest, uint8_t seq);

/* A payload that is nothing but whole control-session messages: their offsets and lengths, up to
 * max. Returns how many, 0 if the payload is anything else (starts or ends inside a message). */
int cw_split(const uint8_t *payload, size_t plen, size_t *off, size_t *len, int max);

/* The id of the message at m (0 if m is not one of len bytes). */
uint16_t cw_msgid(const uint8_t *m, size_t len);

/* Control-session messages out of a run of payloads: feed each payload in order, cb gets every
 * whole message. A message longer than CW_MSG_MAX is skipped (cb gets its id with msg == NULL). */
typedef void (*cw_msg_cb)(void *ctx, const uint8_t *msg, size_t len, uint16_t id);
typedef struct {
    uint8_t buf[CW_MSG_MAX];
    size_t have;        /* bytes of the current message held (header included) */
    size_t want;        /* its length, 0 while the header is incomplete */
    size_t skip;        /* bytes of an over-long message still to drop */
    int lost;           /* the stream did not start with a message: nothing until cw_asm_reset */
} cw_asm_t;
void cw_asm_reset(cw_asm_t *a);
/* Is the next payload byte the start of a message? */
int cw_asm_at_boundary(const cw_asm_t *a);
void cw_asm_feed(cw_asm_t *a, const uint8_t *payload, size_t plen, cw_msg_cb cb, void *ctx);

/* Link packets out of the bytes a transport hands over in any portions. cb gets every well-formed
 * packet; bytes that belong to none (the six of the iAP2 start sequence FF 55 02 00 EE 10, noise)
 * are dropped and counted. */
typedef void (*cw_pkt_cb)(void *ctx, const cw_pkt_t *p);
typedef struct {
    uint8_t buf[CW_STREAM_MAX];
    size_t have;
    unsigned long dropped;
    unsigned long start_seq;    /* iAP2 start sequences seen */
} cw_stream_t;
void cw_stream_reset(cw_stream_t *s);
void cw_stream_feed(cw_stream_t *s, const uint8_t *b, size_t len, cw_pkt_cb cb, void *ctx);

/* "0000:9 0006:32 ..." for the params of an Identify (ids and lengths only), and the message ids
 * of one of its lists (param 6 or 7) as "ea02 4157 ...". Both return out. */
char *cw_describe_params(const uint8_t *params, size_t len, char *out, size_t cap);
char *cw_describe_idlist(const uint8_t *params, size_t len, uint16_t param, char *out, size_t cap);

#endif
