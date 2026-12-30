/* Stand-in for Cinemo's transport: keeps what was sent, hands out what the test queued. */
#include <stdint.h>
#include <string.h>
typedef struct { uint8_t *data; uint32_t len; } nme_array_t;
uint8_t fake_sent[8][70000]; unsigned fake_sent_len[8]; unsigned fake_sends;
static uint8_t q[70000]; static uint32_t qlen;
int fake_partial;       /* take only this many bytes per Send (0: all) */
int fake_ret_count;     /* return the count instead of 0, leave *sent */
int fake_fail;          /* return this error, send nothing, leave *sent */
int _ZN12NmeTransport4SendEPKhjPj(void *self, const uint8_t *buf, unsigned len, unsigned *sent) {
    unsigned take = fake_partial && (unsigned)fake_partial < len ? (unsigned)fake_partial : len, i = fake_sends % 8;
    (void)self;
    if (fake_fail) return fake_fail;
    memcpy(fake_sent[i], buf, take); fake_sent_len[i] = take; fake_sends++;
    if (fake_ret_count) return (int)take;
    if (sent) *sent = take;
    return 0;
}
void fake_queue(const uint8_t *b, uint32_t len) { memcpy(q, b, len); qlen = len; }
int _ZN12NmeTransport4RecvER8NmeArrayIhE(void *self, void *array) {
    nme_array_t *a = (nme_array_t *)array;
    (void)self;
    a->data = q; a->len = qlen;
    return 0;
}
