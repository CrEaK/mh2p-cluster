/*
 * Stand-in for the two libairplay functions, written from what the P2711
 * build does (docs: carplay-multitouch-1222/BEFUND.md): the descriptor is
 * 6 + fingers * 55 + 1 bytes, the report max * 5 bytes with min(count, max)
 * fingers filled. Test only.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct params { uint16_t x_max, y_max; uint32_t fingers; };
struct event { int16_t x, y; uint8_t touch, pad; };

int fake_create_calls, fake_fill_calls;
unsigned long fake_last_fingers, fake_last_count, fake_last_max;

int32_t HIDMultiTouchScreenCreateDescriptor(uint8_t **out, size_t *len, const void *p) {
    const struct params *in = p;
    size_t n = 6 + (size_t)in->fingers * 55 + 1, i;
    uint8_t *d = calloc(n, 1);
    static const uint8_t head[] = {0x05, 0x0d, 0x09, 0x04, 0xa1, 0x01};
    fake_create_calls++;
    fake_last_fingers = in->fingers;
    memcpy(d, head, 6);
    for (i = 0; i < in->fingers; i++) {
        uint8_t *f = d + 6 + i * 55;
        f[0] = 0x05; f[1] = 0x0d; f[2] = 0x09; f[3] = 0x22; f[4] = 0xa1; f[5] = 0x02;
        f[33] = (uint8_t)in->x_max; f[34] = (uint8_t)(in->x_max >> 8);
        f[46] = (uint8_t)in->y_max; f[47] = (uint8_t)(in->y_max >> 8);
        f[54] = 0xc0;
    }
    d[n - 1] = 0xc0;
    *out = d;
    *len = n;
    return 0;
}

int32_t HIDMultiTouchScreenFillReport(uint8_t **out, size_t *len, const void *e, size_t count,
                                      size_t max, unsigned char release) {
    const struct event *ev = e;
    uint8_t *r = calloc(max > 0 ? max * 5 : 1, 1);
    size_t i, n = count < max ? count : max;
    fake_fill_calls++;
    fake_last_count = count;
    fake_last_max = max;
    for (i = 0; i < n; i++) {
        r[i * 5] = (!release && ev[i].touch) ? 1 : 0;
        r[i * 5 + 1] = (uint8_t)ev[i].x; r[i * 5 + 2] = (uint8_t)((uint16_t)ev[i].x >> 8);
        r[i * 5 + 3] = (uint8_t)ev[i].y; r[i * 5 + 4] = (uint8_t)((uint16_t)ev[i].y >> 8);
    }
    *out = r;
    *len = max * 5;
    return 0;
}
