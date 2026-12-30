/* Host test of cw_link.c. */
#include <stdio.h>
#include <string.h>
#include "../cw_link.h"
static int fails, checks;
#define OK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static unsigned ncb; static uint16_t ids[32]; static size_t lens[32];
static void mcb(void *ctx, const uint8_t *m, size_t len, uint16_t id) { (void)ctx; (void)m; ids[ncb % 32] = id; lens[ncb % 32] = len; ncb++; }
static unsigned npk; static cw_pkt_t pks[32]; static uint8_t pk_first[32];
static void pcb(void *ctx, const cw_pkt_t *p) { (void)ctx; pks[npk % 32] = *p; pk_first[npk % 32] = p->plen ? p->payload[0] : 0; npk++; }
static size_t msg(uint8_t *o, uint16_t id, size_t body) {
    size_t l = 6 + body, i;
    o[0] = o[1] = 0x40; o[2] = (uint8_t)(l >> 8); o[3] = (uint8_t)l; o[4] = (uint8_t)(id >> 8); o[5] = (uint8_t)id;
    for (i = 0; i < body; i++) o[6 + i] = (uint8_t)(i * 7 + id);
    return l;
}
int main(void) {
    static uint8_t buf[70000], pay[70000], big[70000];
    static cw_asm_t a; static cw_stream_t s;
    cw_pkt_t h, p; cw_syn_t syn; size_t n, off[8], len[8], m1, m2, i; char txt[200];
    /* checksum: sum with itself is zero */
    { uint8_t x[3] = { 0x10, 0xF0, 0x05 }; OK((uint8_t)(0x10 + 0xF0 + 0x05 + cw_cksum(x, 3)) == 0); OK(cw_cksum(x, 0) == 0); }
    /* build and parse, with and without payload */
    memset(&h, 0, sizeof(h)); h.ctl = CW_CTL_ACK; h.seq = 7; h.ack = 3; h.sid = 10;
    m1 = msg(pay, 0x4154, 4);
    n = cw_pkt_build(buf, sizeof(buf), &h, pay, m1);
    OK(n == CW_HDR + m1 + 1); OK(cw_pkt_parse(buf, n, &p) == (int)n);
    OK(p.seq == 7 && p.ack == 3 && p.sid == 10 && p.ctl == CW_CTL_ACK && p.plen == m1 && !memcmp(p.payload, pay, m1));
    OK(cw_pkt_parse(buf, n - 1, &p) == 0); OK(cw_pkt_parse(buf, 5, &p) == 0); OK(cw_pkt_parse(buf, 1, &p) == 0);
    buf[n - 1] ^= 1; OK(cw_pkt_parse(buf, n, &p) == -1); buf[n - 1] ^= 1;
    buf[8] ^= 1; OK(cw_pkt_parse(buf, n, &p) == -1); buf[8] ^= 1;
    buf[1] = 0x55; OK(cw_pkt_parse(buf, n, &p) == -1); buf[1] = 0x5A;
    n = cw_pkt_build(buf, sizeof(buf), &h, NULL, 0); OK(n == CW_HDR); OK(cw_pkt_parse(buf, n, &p) == CW_HDR && p.plen == 0 && p.payload == NULL);
    OK(cw_pkt_build(buf, 8, &h, NULL, 0) == 0); OK(cw_pkt_build(buf, sizeof(buf), &h, pay, 65530) == 0);
    /* SYN payload */
    { uint8_t sp[] = { 1, 5, 0x10, 0x00, 0x05, 0xDC, 0x00, 0x49, 30, 3, 10, 0, 2, 11, 1, 1, 12, 2, 1 };
      OK(cw_syn_parse(sp, sizeof(sp), &syn) && syn.version == 1 && syn.max_len == 4096 && syn.retx_ms == 1500 && syn.nsess == 3);
      OK(cw_syn_control(&syn) == 10); OK(!cw_syn_parse(sp, sizeof(sp) - 1, &syn)); OK(!cw_syn_parse(sp, 9, &syn));
      { uint8_t sp2[] = { 1, 5, 0x10, 0, 5, 0xDC, 0, 0x49, 30, 3, 11, 1, 1 }; OK(cw_syn_parse(sp2, sizeof(sp2), &syn) && cw_syn_control(&syn) == -1); } }
    /* sequence numbers wrap */
    OK(cw_seq_ahead(5, 6) && !cw_seq_ahead(5, 5) && !cw_seq_ahead(5, 4) && cw_seq_ahead(255, 0) && !cw_seq_ahead(0, 255) && cw_seq_ahead(200, 60) && !cw_seq_ahead(60, 200));
    /* split: whole messages only */
    m1 = msg(pay, 0xFFFB, 20); m2 = msg(pay + m1, 0x5000, 0);
    OK(cw_split(pay, m1 + m2, off, len, 8) == 2 && off[1] == m1 && len[0] == m1 && len[1] == m2);
    OK(cw_split(pay, m1 + m2 - 1, off, len, 8) == 0); OK(cw_split(pay + 1, m1 - 1, off, len, 8) == 0); OK(cw_split(pay, m1 + m2, off, len, 1) == 0);
    OK(cw_split(pay, 0, off, len, 8) == 0); OK(cw_msgid(pay, m1) == 0xFFFB && cw_msgid(pay, 5) == 0 && cw_msgid(pay + 1, m1 - 1) == 0);
    /* messages across payloads, byte by byte and in one piece */
    cw_asm_reset(&a); ncb = 0; n = msg(big, 0x1D01, 600); n += msg(big + n, 0x4155, 3); n += msg(big + n, 0x5201, 1000);
    for (i = 0; i < n; i++) { OK(i == 0 || i == 606 || i == 615 ? cw_asm_at_boundary(&a) : !cw_asm_at_boundary(&a)); cw_asm_feed(&a, big + i, 1, mcb, NULL); }
    OK(ncb == 3 && ids[0] == 0x1D01 && lens[0] == 606 && ids[1] == 0x4155 && ids[2] == 0x5201 && lens[2] == 1006 && cw_asm_at_boundary(&a));
    ncb = 0; cw_asm_feed(&a, big, n, mcb, NULL); OK(ncb == 3);
    ncb = 0; cw_asm_feed(&a, big, 700, mcb, NULL); cw_asm_feed(&a, big + 700, n - 700, mcb, NULL); OK(ncb == 3 && ids[2] == 0x5201);
    /* an over-long message is skipped, the next one is found */
    cw_asm_reset(&a); ncb = 0; big[0] = big[1] = 0x40; big[2] = 0x80; big[3] = 0x00; big[4] = 0x4C; big[5] = 0x01; n = 0x8000; n += msg(big + n, 0x4155, 2);
    cw_asm_feed(&a, big, 5000, mcb, NULL); cw_asm_feed(&a, big + 5000, n - 5000, mcb, NULL);
    OK(ncb == 2 && ids[0] == 0x4C01 && lens[0] == 0x8000 && ids[1] == 0x4155);
    /* a stream that does not start with a message: nothing, until reset */
    cw_asm_reset(&a); ncb = 0; cw_asm_feed(&a, (const uint8_t *)"\x12\x34", 2, mcb, NULL); m1 = msg(pay, 0x4155, 2); cw_asm_feed(&a, pay, m1, mcb, NULL);
    OK(ncb == 0 && !cw_asm_at_boundary(&a)); cw_asm_reset(&a); cw_asm_feed(&a, pay, m1, mcb, NULL); OK(ncb == 1);
    /* transport stream: start sequence, packets in odd portions, noise between */
    cw_stream_reset(&s); npk = 0; n = 0;
    memcpy(big, "\xFF\x55\x02\x00\xEE\x10", 6); n = 6;
    h.seq = 1; m1 = msg(pay, 0x1D02, 0); n += cw_pkt_build(big + n, sizeof(big) - n, &h, pay, m1);
    big[n++] = 0x99; big[n++] = 0xFF; big[n++] = 0x00;
    h.seq = 2; m1 = msg(pay, 0x5201, 3000); n += cw_pkt_build(big + n, sizeof(big) - n, &h, pay, m1);
    h.seq = 3; n += cw_pkt_build(big + n, sizeof(big) - n, &h, NULL, 0);
    for (i = 0; i < n; i += 7) cw_stream_feed(&s, big + i, n - i < 7 ? n - i : 7, pcb, NULL);
    OK(npk == 3 && pks[0].seq == 1 && pks[1].seq == 2 && pks[1].plen == 3006 && pks[2].plen == 0 && s.start_seq == 1 && s.dropped == 3 && s.have == 0);
    npk = 0; cw_stream_feed(&s, big, n, pcb, NULL); OK(npk == 3 && s.start_seq == 2);
    npk = 0; cw_stream_feed(&s, big, 3, pcb, NULL); OK(npk == 0 && s.have == 3); cw_stream_feed(&s, big + 3, n - 3, pcb, NULL); OK(npk == 3);
    /* descriptions: ids and lengths only */
    { uint8_t pr[] = { 0, 6, 0, 0, 'A', 'B', 0, 8, 0, 6, 0x41, 0x54, 0xFF, 0xFB, 0, 4, 0, 9 };
      OK(!strcmp(cw_describe_params(pr, sizeof(pr), txt, sizeof(txt)), "0000:2 0006:4 0009:0"));
      OK(!strcmp(cw_describe_idlist(pr, sizeof(pr), 6, txt, sizeof(txt)), "4154 fffb")); OK(!strcmp(cw_describe_idlist(pr, sizeof(pr), 7, txt, sizeof(txt)), ""));
      OK(strstr(cw_describe_params(pr, sizeof(pr) - 1, txt, sizeof(txt)), "unevenly") != NULL); OK(!strchr(cw_describe_params(pr, sizeof(pr), txt, sizeof(txt)), 'A')); }
    printf("cw_link: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
