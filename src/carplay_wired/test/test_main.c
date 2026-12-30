/*
 * Host test of carplay_wired.c: the library preloaded behind a stand-in hook (fake_hook.c), in
 * front of stand-ins for Cinemo's transport (fake_nme.c) and libesoiap2 (fake_eso.c).
 * Run as: t measure | t bridge   (the marker decides at load, test.sh sets it)
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../cw_link.h"
typedef struct { uint8_t *data; uint32_t len; } nme_array_t;
typedef struct { const void *vt; const uint8_t *begin, *end; void *pad; } view_t;
int _ZN12NmeTransport4SendEPKhjPj(void *self, const uint8_t *buf, unsigned len, unsigned *sent);
int _ZN12NmeTransport4RecvER8NmeArrayIhE(void *self, void *array);
int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view);
extern uint8_t fake_sent[8][70000]; extern unsigned fake_sent_len[8], fake_sends; extern int fake_partial, fake_ret_count, fake_fail;
void fake_queue(const uint8_t *b, uint32_t len);
extern unsigned eso_deploy, eso_send2s, eso_idproc, eso_last_id; extern void *eso_last_self;
static int fails, checks;
#define OK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define HOOK(name) (*(unsigned *)dlsym(RTLD_DEFAULT, name))
#define HOOKI(name) (*(int *)dlsym(RTLD_DEFAULT, name))
static int T1, T2;  /* transport objects: T2 is what Cinemo makes when the phone is plugged in again */
static void *TP = &T1;
static int expect_unsent;
static uint8_t seq_out = 40, seq_in = 90;
static size_t msg(uint8_t *o, uint16_t id, size_t body) {
    size_t l = 6 + body, i;
    o[0] = o[1] = 0x40; o[2] = (uint8_t)(l >> 8); o[3] = (uint8_t)l; o[4] = (uint8_t)(id >> 8); o[5] = (uint8_t)id;
    for (i = 0; i < body; i++) o[6 + i] = (uint8_t)(i * 3 + id);
    return l;
}
/* an Identify as the units send it: a name, the two id lists, one more param of `fill` bytes */
static size_t ident(uint8_t *o, size_t fill) {
    static const uint8_t head[] = { 0x40, 0x40, 0, 0, 0x1D, 0x01,
        0, 8, 0, 0, 'M', 'M', 'I', 0,
        0, 14, 0, 6, 0xEA, 0x02, 0x41, 0x57, 0x41, 0x54, 0xFF, 0xFB, 0x50, 0x00,
        0, 12, 0, 7, 0x41, 0x58, 0x41, 0x55, 0xFF, 0xFA, 0x50, 0x01 };
    size_t l = sizeof(head) + 4 + fill, i;
    memcpy(o, head, sizeof(head));
    o[sizeof(head)] = (uint8_t)((4 + fill) >> 8); o[sizeof(head) + 1] = (uint8_t)(4 + fill); o[sizeof(head) + 2] = 0; o[sizeof(head) + 3] = 0x0A;
    for (i = 0; i < fill; i++) o[sizeof(head) + 4 + i] = (uint8_t)i;
    o[2] = (uint8_t)(l >> 8); o[3] = (uint8_t)l;
    return l;
}
static uint8_t last[70000]; static unsigned last_len;
/* one control packet out, returns what reached the transport in `last` */
static int send_pkt(uint8_t ctl, uint8_t seq, uint8_t sid, const uint8_t *pay, size_t plen, uint8_t *orig, size_t *orig_len) {
    static uint8_t b[70000]; cw_pkt_t h; unsigned sent = 0, before = fake_sends; size_t n; int rc;
    memset(&h, 0, sizeof(h)); h.ctl = ctl; h.seq = seq; h.ack = seq_in; h.sid = sid;
    n = cw_pkt_build(b, sizeof(b), &h, pay, plen);
    if (orig) { memcpy(orig, b, n); *orig_len = n; }
    rc = _ZN12NmeTransport4SendEPKhjPj(TP, b, (unsigned)n, &sent);
    OK(expect_unsent ? sent == 0 : sent == n || fake_ret_count);
    last_len = 0;
    while (before < fake_sends) { memcpy(last + last_len, fake_sent[before % 8], fake_sent_len[before % 8]); last_len += fake_sent_len[before % 8]; before++; }
    return rc;
}
static void recv_bytes(const uint8_t *b, size_t n) { nme_array_t a = { 0, 0 }; fake_queue(b, (uint32_t)n); _ZN12NmeTransport4RecvER8NmeArrayIhE(TP, &a); OK(a.len == n); }
static void recv_msg(uint16_t id, size_t body, uint8_t seq, int pieces) {
    static uint8_t b[70000], pay[20000]; cw_pkt_t h; size_t n, m = msg(pay, id, body), i;
    memset(&h, 0, sizeof(h)); h.ctl = CW_CTL_ACK; h.seq = seq; h.sid = 10;
    n = cw_pkt_build(b, sizeof(b), &h, pay, m);
    for (i = 0; i < (size_t)pieces; i++) recv_bytes(b + n * i / pieces, n * (i + 1) / pieces - n * i / pieces);
}
/* with_start: the start sequence and the SYN go out in ONE Send, as on a re-plug */
static void link_up2(unsigned phone_max, int with_start) {
    uint8_t syn[] = { 1, 5, 0x10, 0x00, 0x05, 0xDC, 0x00, 0x49, 30, 3, 10, 0, 2, 11, 1, 1, 12, 2, 1 }, b[64]; cw_pkt_t h; size_t n; uint8_t o[64]; size_t ol;
    if (with_start) {
        unsigned s = 0;
        memcpy(o, "\xFF\x55\x02\x00\xEE\x10", 6); memset(&h, 0, sizeof(h)); h.ctl = CW_CTL_SYN; h.seq = seq_out;
        ol = 6 + cw_pkt_build(o + 6, sizeof(o) - 6, &h, syn, sizeof(syn));
        _ZN12NmeTransport4SendEPKhjPj(TP, o, (unsigned)ol, &s);
        OK(s == ol && fake_sent_len[(fake_sends - 1) % 8] == ol && !memcmp(fake_sent[(fake_sends - 1) % 8], o, ol));
    } else {
        send_pkt(CW_CTL_SYN, seq_out, 0, syn, sizeof(syn), o, &ol); OK(last_len == ol && !memcmp(last, o, ol));
    }
    syn[2] = (uint8_t)(phone_max >> 8); syn[3] = (uint8_t)phone_max;
    memset(&h, 0, sizeof(h)); h.ctl = CW_CTL_SYN | CW_CTL_ACK; h.seq = seq_in; n = cw_pkt_build(b, sizeof(b), &h, syn, sizeof(syn)); recv_bytes(b, n);
}
static void link_up(unsigned phone_max) { link_up2(phone_max, 0); }
int main(int argc, char **argv) {
    int bridge = argc > 1 && !strcmp(argv[1], "bridge");
    static uint8_t pay[40000], orig[70000], first[70000]; size_t n, ol, fl = 0, m1, m2; cw_pkt_t p; unsigned hd, hi;
    static char sum[8192]; size_t (*summary)(char *, size_t) = (size_t (*)(char *, size_t))dlsym(RTLD_DEFAULT, "carplay_wired_test_summary");
    static int real_session; view_t v; size_t off[8], len[8];
    OK(summary != NULL);

    /* start sequence and SYN go out untouched */
    { uint8_t st[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 }; unsigned s = 0; _ZN12NmeTransport4SendEPKhjPj(&T1, st, 6, &s); OK(s == 6 && fake_sent_len[(fake_sends - 1) % 8] == 6); }
    link_up(2048);

    /* Identify in one packet */
    n = ident(pay, 563);
    send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol);
    OK(cw_pkt_parse(last, last_len, &p) == (int)last_len && p.seq == seq_out && p.sid == 10 && p.ack == seq_in);
    if (bridge) {
        OK(p.plen == n + 6 && !memcmp(p.payload + 6, pay + 6, n - 6) && p.payload[n + 3] == 0x1E && ((p.payload[2] << 8) | p.payload[3]) == (int)(n + 6));
        OK(HOOK("hook_deploy") == 1); memcpy(first, last, last_len); fl = last_len;
        /* a retransmission gets the same bytes and the hooks do not see the message again */
        send_pkt(CW_CTL_ACK, seq_out, 10, pay, n, NULL, NULL); OK(last_len == fl && !memcmp(last, first, fl) && HOOK("hook_deploy") == 1);
        /* retransmitted with a newer acknowledge number: our payload again, around the header as it is now */
        seq_in++; send_pkt(CW_CTL_ACK, seq_out, 10, pay, n, NULL, NULL); seq_in--;
        OK(cw_pkt_parse(last, last_len, &p) == (int)last_len && p.ack == (uint8_t)(seq_in + 1) && p.plen == n + 6 && !memcmp(p.payload, first + CW_HDR, n + 6) && HOOK("hook_deploy") == 1);
        /* the same sequence number with another payload is not that packet: Cinemo's bytes */
        { uint8_t other[64]; size_t on = msg(other, 0x5000, 9); send_pkt(CW_CTL_ACK, seq_out, 10, other, on, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol) && HOOK("hook_deploy") == 1); }
    } else {
        OK(last_len == ol && !memcmp(last, orig, ol) && HOOK("hook_deploy") == 0);
    }

    /* accepted, in two portions */
    recv_msg(0x1D02, 0, ++seq_in, 2);
    if (bridge) { OK(HOOK("hook_in") == 1 && HOOK("hook_idproc") == 1 && HOOKI("hook_accepted") == 1 && HOOK("hook_in_sid") == 10); }
    else OK(HOOK("hook_in") == 0 && HOOK("hook_idproc") == 0);
    OK(eso_deploy == 0 && eso_send2s == 0 && eso_idproc == 0);        /* nothing of this reached libesoiap2 */

    /* 0x4157 changed by a hook; 0x4154 with 0x4170 after it; 0xFFFB with 0x5200 before it */
    n = msg(pay, 0x4157, 20); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); cw_pkt_parse(last, last_len, &p);
    if (bridge) OK(p.plen == n + 6 && cw_msgid(p.payload, p.plen) == 0x4157); else OK(last_len == ol && !memcmp(last, orig, ol));
    n = msg(pay, 0x4154, 0); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(cw_pkt_parse(last, last_len, &p) == (int)last_len);
    if (bridge) { OK(cw_split(p.payload, p.plen, off, len, 8) == 2 && cw_msgid(p.payload, len[0]) == 0x4154 && cw_msgid(p.payload + off[1], len[1]) == 0x4170); }
    else OK(last_len == ol && !memcmp(last, orig, ol));
    n = msg(pay, 0xFFFB, 80); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(cw_pkt_parse(last, last_len, &p) == (int)last_len);
    if (bridge) { OK(cw_split(p.payload, p.plen, off, len, 8) == 2 && cw_msgid(p.payload, len[0]) == 0x5200 && cw_msgid(p.payload + off[1], len[1]) == 0xFFFB && !memcmp(p.payload + off[1], pay, n)); }
    else OK(last_len == ol && !memcmp(last, orig, ol));

    /* two messages in one packet, nothing to add: Cinemo's own bytes */
    m1 = msg(pay, 0xFFFB, 80); m2 = msg(pay + m1, 0x5000, 12); hd = HOOK("hook_deploy");
    send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, m1 + m2, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol));
    if (bridge) OK(HOOK("hook_deploy") == hd + 2);
    /* a message over two packets: untouched, the hooks do not see it; the one after it again */
    n = msg(pay, 0x4C03, 3000); hd = HOOK("hook_deploy");
    send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, 1500, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol));
    send_pkt(CW_CTL_ACK, ++seq_out, 10, pay + 1500, n - 1500, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol) && HOOK("hook_deploy") == hd);
    n = msg(pay, 0x5000, 4); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && HOOK("hook_deploy") == hd + (bridge ? 1 : 0));
    /* another session (EA) and a pure ACK: untouched */
    send_pkt(CW_CTL_ACK, ++seq_out, 12, (const uint8_t *)"\x00\x01zzzz", 6, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol) && HOOK("hook_deploy") == hd + (bridge ? 1 : 0));
    send_pkt(CW_CTL_ACK, seq_out, 0, NULL, 0, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol));
    /* a packet with a wrong checksum: passed on as it is */
    { static uint8_t b[64]; cw_pkt_t h; unsigned s = 0; memset(&h, 0, sizeof(h)); h.ctl = CW_CTL_ACK; h.seq = (uint8_t)(seq_out + 1); h.sid = 10;
      n = msg(pay, 0x4154, 0); n = cw_pkt_build(b, sizeof(b), &h, pay, n); b[n - 1] ^= 0x55; hd = HOOK("hook_deploy");
      _ZN12NmeTransport4SendEPKhjPj(&T1, b, (unsigned)n, &s); OK(fake_sent_len[(fake_sends - 1) % 8] == n && !memcmp(fake_sent[(fake_sends - 1) % 8], b, n) && HOOK("hook_deploy") == hd); }

    /* incoming: route guidance in one piece and in five, a retransmission, another session */
    hi = HOOK("hook_in");
    recv_msg(0x5201, 300, ++seq_in, 1); recv_msg(0x5202, 5000, ++seq_in, 5); recv_msg(0x5202, 5000, seq_in, 1);
    if (bridge) OK(HOOK("hook_in") == hi + 2 && ((unsigned *)dlsym(RTLD_DEFAULT, "hook_in_ids"))[(hi + 1) % 64] == 0x5202); else OK(HOOK("hook_in") == 0);
    OK(eso_send2s == 0);

    /* the transport fails with an error code and sends nothing: the code goes back as it is, nothing is
     * taken for a count; Cinemo's retransmission then gets our packet */
    if (bridge) {
        unsigned before = fake_sends; int rc;
        HOOKI("hook_rg_requested") = 0; fake_fail = 7; expect_unsent = 1;
        n = msg(pay, 0xFFFB, 80); rc = send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(rc == 7 && fake_sends == before);
        fake_fail = 0; expect_unsent = 0;
        rc = send_pkt(CW_CTL_ACK, seq_out, 10, pay, n, orig, &ol);
        OK(rc == 0 && cw_pkt_parse(last, last_len, &p) == (int)last_len && cw_split(p.payload, p.plen, off, len, 8) == 2 && cw_msgid(p.payload, len[0]) == 0x5200);
    }
    /* the transport returns the count instead of filling *sent, and takes a packet in portions */
    if (bridge) {
        HOOKI("hook_rg_requested") = 0; fake_ret_count = 1;
        send_pkt(CW_CTL_ACK, ++seq_out, 12, (const uint8_t *)"\x00\x01yyyy", 6, orig, &ol); OK(last_len == ol);    /* seen passing through */
        fake_partial = 50;
        n = msg(pay, 0xFFFB, 80); { int rc = send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(rc == (int)ol); }
        OK(cw_pkt_parse(last, last_len, &p) == (int)last_len && cw_split(p.payload, p.plen, off, len, 8) == 2);
        fake_ret_count = 0; fake_partial = 0;
    }

    /* wireless in the same process: straight through to libesoiap2, with its own session */
    n = msg(pay, 0x4154, 0); v.vt = 0; v.begin = pay; v.end = pay + n; v.pad = 0; hd = HOOK("hook_deploy");
    OK(_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(&real_session, &v) == 1);
    OK(HOOK("hook_deploy") == hd + 1 && eso_deploy == 2 && eso_last_self == &real_session && eso_last_id == 0x4170);
    if (bridge) {   /* the hook's kept pointer is the wired session's: its own 0x5200 must reach libesoiap2 with the real one */
        HOOKI("hook_rg_requested") = 0; n = msg(pay, 0xFFFB, 10); v.begin = pay; v.end = pay + n; eso_last_self = 0;
        _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(&real_session, &v);
        OK(eso_deploy == 4 && eso_last_self == &real_session && eso_last_id == 0xFFFB);
    }

    summary(sum, sizeof(sum));
    if (getenv("CW_SHOW")) printf("--- the summary as it goes to the card's log:\n%s", sum);
    OK(strstr(sum, "Identify on the cable: 1 sent") && strstr(sum, "answer ACCEPTED") && strstr(sum, "links 1") && strstr(sum, bridge ? "bridge" : "measurement"));
    OK(strstr(sum, "sent list: ea02 4157 4154 fffb 5000") && strstr(sum, "received list: 4158 4155 fffa 5001") && strstr(sum, "params: 0000:4 0006:10 0007:8 000a:563"));
    OK(strstr(sum, "NmeTransport::Send=libfakenme.so") && strstr(sum, "deployMessage=libfakeeso.so") && strstr(sum, "Send called through this library") && !strstr(sum, "NEVER"));
    if (bridge) OK(strstr(sum, "on for this link") && strstr(sum, "5200") && strstr(sum, "4170") && strstr(sum, "Identify went out as the hooks made it"));

    if (bridge) {
        /* a link whose phone takes small packets: Identify goes out as built, no bridge */
        seq_out = 10; seq_in = 20; link_up(300); hd = HOOK("hook_deploy"); hi = HOOK("hook_in");
        n = ident(pay, 242); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol));
        recv_msg(0x1D02, 0, ++seq_in, 1); OK(HOOK("hook_in") == hi);
        n = msg(pay, 0x4154, 0); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol));
        /* a rejected extended Identify: marker, hooks not told, the next Identify untouched */
        /* ... on a NEW transport object, start sequence and SYN in one Send, sequence numbers behind the old
         * link's: the phone was plugged in again */
        TP = &T2; seq_out = 3; seq_in = 200; link_up2(4096, 1); hi = HOOK("hook_in");
        n = ident(pay, 563); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol + 6);
        summary(sum, sizeof(sum)); OK(strstr(sum, "phone of 4096") != NULL);
        OK(access("/tmp/cwtest/carplay_wired_reject", F_OK) != 0);
        recv_msg(0x1D03, 8, ++seq_in, 1); OK(HOOK("hook_in") == hi && access("/tmp/cwtest/carplay_wired_reject", F_OK) == 0);
        hd = HOOK("hook_deploy"); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && !memcmp(last, orig, ol) && HOOK("hook_deploy") == hd);
        recv_msg(0x1D02, 0, ++seq_in, 1); OK(HOOK("hook_in") == hi);
        n = msg(pay, 0x4154, 0); send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && HOOK("hook_deploy") == hd);
        summary(sum, sizeof(sum)); OK(strstr(sum, "answer ACCEPTED") && strstr(sum, "carplay_wired_reject is there") && strstr(sum, "not on for this link"));
        /* switched off for good: everything passes */
        close(open("/tmp/cwtest/carplay_wired_off", O_WRONLY | O_CREAT, 0644)); unlink("/tmp/cwtest/carplay_wired_reject"); sleep(2);
        seq_out = 50; link_up(4096); n = ident(pay, 563); hd = HOOK("hook_deploy");
        send_pkt(CW_CTL_ACK, ++seq_out, 10, pay, n, orig, &ol); OK(last_len == ol && HOOK("hook_deploy") == hd);
    }
    printf("carplay_wired (%s): %d checks, %d failed\n", bridge ? "bridge" : "measurement", checks, fails);
    return fails != 0;
}
