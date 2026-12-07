/*
 * Tests for cp_lists (src/carplay_phone/test.sh runs them on a Mac).
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The StartListUpdates bytes and the three ListUpdate frames are taken from
 * luka-dev/mib2q-carplay-rgi tests/tel_hook_test.c (GPL-3.0, Copyright (c) 2026
 * LuKa): xPaiiN's car-verified request and frames captured from an iPhone, numbers
 * and the contact name replaced there by placeholders of the same byte length.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../cp_lists.h"

static int pass, fail;

static void check(const char *name, int ok) {
    if (ok) {
        pass++;
    } else {
        fail++;
        printf("FAIL %s\n", name);
    }
}

/* xPaiiN cpvc-tel-lib send_start_list_updates_probe (recents max 25, favorites max 0). */
static const uint8_t verified_start[] =
    "\x00\x2c\x00\x01"
    "\x00\x04\x00\x00\x00\x04\x00\x01\x00\x04\x00\x02\x00\x04\x00\x03\x00\x04\x00\x04"
    "\x00\x04\x00\x05\x00\x04\x00\x06\x00\x04\x00\x07\x00\x04\x00\x08\x00\x04\x00\x09"
    "\x00\x06\x00\x03\x00\x19"
    "\x00\x05\x00\x04\x01"
    "\x00\x1c\x00\x06"
    "\x00\x04\x00\x00\x00\x04\x00\x01\x00\x04\x00\x02\x00\x04\x00\x03\x00\x04\x00\x04\x00\x04\x00\x05"
    "\x00\x06\x00\x08\x00\x00";

/* Captured frames, including the 6-byte 40 40 len 41 71 header. */
static const uint8_t cap_avail[] =
    "\x40\x40\x00\x11\x41\x71\x00\x05\x00\x00\x01\x00\x06\x00\x02\x00"
    "\x03";
static const uint8_t cap_entries[] =
    "\x40\x40\x01\x4b\x41\x71\x00\x7b\x00\x01\x00\x06\x00\x00\x00\x00"
    "\x00\x13\x00\x01\x2b\x38\x36\x31\x33\x38\x30\x30\x30\x30\x30\x30"
    "\x30\x31\x00\x00\x0f\x00\x02\x41\x6c\x69\x63\x65\x20\x54\x65\x73"
    "\x74\x00\x00\x0b\x00\x03\xe6\x89\x8b\xe6\x9c\xba\x00\x00\x29\x00"
    "\x04\x37\x44\x31\x39\x31\x37\x30\x41\x2d\x39\x35\x39\x43\x2d\x34"
    "\x32\x30\x34\x2d\x41\x43\x32\x41\x2d\x36\x42\x45\x33\x38\x36\x34"
    "\x44\x43\x43\x42\x43\x00\x00\x05\x00\x05\x03\x00\x05\x00\x06\x02"
    "\x00\x0c\x00\x07\x00\x00\x00\x00\x69\xec\x67\x54\x00\x05\x00\x09"
    "\x02\x00\x65\x00\x01\x00\x06\x00\x00\x00\x01\x00\x13\x00\x01\x2b"
    "\x38\x36\x31\x33\x38\x30\x30\x30\x30\x30\x30\x30\x32\x00\x00\x16"
    "\x00\x02\x2b\x38\x36\x20\x31\x33\x38\x20\x30\x30\x30\x30\x20\x30"
    "\x30\x30\x32\x00\x00\x12\x00\x03\xe6\xb5\x99\xe6\xb1\x9f\x20\xe6"
    "\x9d\xad\xe5\xb7\x9e\x00\x00\x05\x00\x04\x00\x00\x05\x00\x05\x03"
    "\x00\x05\x00\x06\x02\x00\x0c\x00\x07\x00\x00\x00\x00\x69\x45\x7b"
    "\x8f\x00\x05\x00\x09\x02\x00\x65\x00\x01\x00\x06\x00\x00\x00\x02"
    "\x00\x13\x00\x01\x2b\x38\x36\x31\x33\x38\x30\x30\x30\x30\x30\x30"
    "\x30\x32\x00\x00\x16\x00\x02\x2b\x38\x36\x20\x31\x33\x38\x20\x30"
    "\x30\x30\x30\x20\x30\x30\x30\x32\x00\x00\x12\x00\x03\xe6\xb5\x99"
    "\xe6\xb1\x9f\x20\xe6\x9d\xad\xe5\xb7\x9e\x00\x00\x05\x00\x04\x00"
    "\x00\x05\x00\x05\x00\x00\x05\x00\x06\x02\x00\x0c\x00\x07\x00\x00"
    "\x00\x00\x69\x45\x75\x38\x00\x05\x00\x09\x07";
static const uint8_t cap_fav[] =
    "\x40\x40\x00\x11\x41\x71\x00\x05\x00\x05\x01\x00\x06\x00\x07\x00"
    "\x00";

static int parse(const uint8_t *frame, size_t n, cp_lists_t *l) {
    if (cp_msgid(frame, n) != CP_MSG_LIST_UPDATE || (size_t)((frame[2] << 8) | frame[3]) != n) return 0;
    return cp_parse_list_update(frame + 6, n - 6, l);
}

/* An Identify as the iAP2 spec lays it out: name, model, manufacturer, serial,
 * firmware, hardware, sent list, received list, power, a component group. */
static size_t make_identify(uint8_t *out, size_t max, int with_sent, int with_recv, int twice_sent) {
    uint8_t p[512];
    size_t o = 0;
    static const uint8_t sent[] = { 0x1D, 0x00, 0x41, 0x54, 0x41, 0x57, 0xFF, 0xFB };
    static const uint8_t recv[] = { 0x1D, 0x02, 0x41, 0x55, 0x41, 0x58, 0xFF, 0xFA };
    static const uint8_t power[] = { 0x00 };
    uint8_t comp[32];
    size_t c = 0;
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0000, (const uint8_t *)"Audi MMI", 9);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0001, (const uint8_t *)"MH2p", 5);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0002, (const uint8_t *)"Audi", 5);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0003, (const uint8_t *)"0000000000", 11);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0004, (const uint8_t *)"1.0", 4);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0005, (const uint8_t *)"1.0", 4);
    if (with_sent) o += cp_put_tlv(p + o, sizeof(p) - o, CP_IDENT_SENT, sent, sizeof(sent));
    if (twice_sent) o += cp_put_tlv(p + o, sizeof(p) - o, CP_IDENT_SENT, sent, 2);
    if (with_recv) o += cp_put_tlv(p + o, sizeof(p) - o, CP_IDENT_RECEIVED, recv, sizeof(recv));
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0008, power, 1);
    c += cp_put_tlv(comp + c, sizeof(comp) - c, 0x0000, (const uint8_t *)"\x00\x01", 2);
    c += cp_put_tlv(comp + c, sizeof(comp) - c, 0x0001, (const uint8_t *)"Transport", 10);
    o += cp_put_tlv(p + o, sizeof(p) - o, 0x0010, comp, c);
    return cp_build_message(out, max, CP_MSG_IDENTIFY, p, o);
}

/* The value of the one top-level TLV `id` in an Identify message; count says how many there are. */
static const uint8_t *tlv_of(const uint8_t *msg, size_t len, uint16_t id, size_t *vl, int *count) {
    size_t off = 6;
    const uint8_t *hit = NULL;
    *count = 0;
    while (off + 4 <= len) {
        size_t tl = (size_t)((msg[off] << 8) | msg[off + 1]);
        uint16_t tid = (uint16_t)((msg[off + 2] << 8) | msg[off + 3]);
        if (tl < 4 || off + tl > len) return NULL;
        if (tid == id) {
            (*count)++;
            hit = msg + off + 4;
            *vl = tl - 4;
        }
        off += tl;
    }
    return off == len ? hit : NULL;
}

static int list_has(const uint8_t *v, size_t vl, uint16_t id) {
    size_t i;
    for (i = 0; i + 1 < vl; i += 2) {
        if (((v[i] << 8) | v[i + 1]) == id) return 1;
    }
    return 0;
}

static void test_start_lists(void) {
    uint8_t buf[256], msg[300];
    size_t n = cp_build_start_lists(buf, sizeof(buf), 25, 0), m;
    check("S1 StartListUpdates byte-identical to the car-verified request", n == sizeof(verified_start) - 1
          && memcmp(buf, verified_start, n) == 0);
    check("S2 too small: 0", cp_build_start_lists(buf, 60, 25, 0) == 0);
    n = cp_build_start_lists(buf, sizeof(buf), 12, 12);
    check("S3 maxima 12/12 at their places", n == sizeof(verified_start) - 1 && buf[0x2c + 4] == 0x00
          && buf[0x2c + 5] == 12 && buf[n - 1] == 12);
    m = cp_build_message(msg, sizeof(msg), CP_MSG_START_LISTS, buf, n);
    check("S4 message header 40 40 len 41 70", m == n + 6 && msg[0] == 0x40 && msg[1] == 0x40
          && ((msg[2] << 8) | msg[3]) == (int)m && msg[4] == 0x41 && msg[5] == 0x70
          && cp_msgid(msg, m) == CP_MSG_START_LISTS);
    check("S5 message too small: 0", cp_build_message(msg, n + 5, CP_MSG_START_LISTS, buf, n) == 0);
    check("S6 msgid of a non-message: 0", cp_msgid(buf, n) == 0 && cp_msgid(msg, 5) == 0);
}

static void test_lists(void) {
    cp_lists_t l, st;
    char file[4096];
    size_t n;
    memset(&st, 0, sizeof(st));

    check("L1 avail frame parses", parse(cap_avail, sizeof(cap_avail) - 1, &l));
    check("L1 recents count 3, no entries, no favorites count", l.recents.count_set && l.recents.count == 3
          && l.recents.n == 0 && !l.favorites.count_set);
    cp_merge_lists(&st, &l);
    check("L1 state length 3, slots still empty", st.recents.n == 3 && !st.recents.have[0]);
    n = cp_format_lists(&st, 7, file, sizeof(file));
    check("L1 file: header and end only", n > 0 && strcmp(file, "cplists\t1\t7\nend\t0\t0\n") == 0);

    check("L2 entries frame parses", parse(cap_entries, sizeof(cap_entries) - 1, &l));
    check("L2 three entries, no count", !l.recents.count_set && l.recents.n == 3 && l.favorites.n == 0);
    check("L2 entry 0", strcmp(l.recents.e[0].remote, "+8613800000001") == 0
          && strcmp(l.recents.e[0].name, "Alice Test") == 0 && l.recents.e[0].type == 2
          && l.recents.e[0].service == 3 && l.recents.e[0].timestamp == 0x69EC6754ULL
          && l.recents.e[0].occurrences == 2);
    check("L2 entry 0 label UTF-8", strcmp(l.recents.e[0].label, "\xe6\x89\x8b\xe6\x9c\xba") == 0);
    check("L2 entry 1 formatted name", strcmp(l.recents.e[1].remote, "+8613800000002") == 0
          && strcmp(l.recents.e[1].name, "+86 138 0000 0002") == 0);
    check("L2 entry 2 index, time, occurrences", l.recents.e[2].index == 2
          && l.recents.e[2].timestamp == 0x69457538ULL && l.recents.e[2].occurrences == 7
          && l.recents.e[2].service == 0);
    cp_merge_lists(&st, &l);
    check("L2 state: three slots", st.recents.n == 3 && st.recents.have[0] && st.recents.have[1]
          && st.recents.have[2]);

    check("L3 favorites frame parses", parse(cap_fav, sizeof(cap_fav) - 1, &l));
    check("L3 favorites count 0, recents untouched", l.favorites.count_set && l.favorites.count == 0
          && !l.recents.count_set);
    cp_merge_lists(&st, &l);
    check("L3 state recents 3, favorites 0", st.recents.n == 3 && st.favorites.n == 0);

    n = cp_format_lists(&st, 1, file, sizeof(file));
    check("L4 file lines", n > 0 && strstr(file, "cplists\t1\t1\n") == file
          && strstr(file, "R\t0\t2\t3\t2\t1777100628\t+8613800000001\tAlice Test\t\xe6\x89\x8b\xe6\x9c\xba\n")
          && strstr(file, "R\t1\t2\t3\t2\t1766161295\t+8613800000002\t+86 138 0000 0002\t")
          && strstr(file, "R\t2\t2\t0\t7\t1766159672\t+8613800000002\t")
          && strstr(file, "end\t3\t0\n") && file[n - 1] == '\n' && strlen(file) == n);
    {
        /* contract with the Audi JAR: tools/pruefwerkzeug/telefontest parses this very file */
        const char *path = getenv("CP_LISTS_OUT");
        if (path) {
            FILE *f = fopen(path, "wb");
            check("L4 contract file written", f && fwrite(file, 1, n, f) == n);
            if (f) fclose(f);
        }
    check("L4 file too small: 0", cp_format_lists(&st, 1, file, 40) == 0);
    }

    /* a list split over two messages: the second carries only index 2 */
    memset(&l, 0, sizeof(l));
    l.recents.count_set = 1; l.recents.count = 3; l.recents.n = 2;
    l.recents.e[0].index = 0; strcpy(l.recents.e[0].remote, "100");
    l.recents.e[1].index = 1; strcpy(l.recents.e[1].remote, "101");
    cp_merge_lists(&st, &l);
    memset(&l, 0, sizeof(l));
    l.recents.n = 1; l.recents.e[0].index = 2; strcpy(l.recents.e[0].remote, "102");
    cp_merge_lists(&st, &l);
    check("L5 split list folds by index", st.recents.n == 3 && strcmp(st.recents.e[0].remote, "100") == 0
          && strcmp(st.recents.e[1].remote, "101") == 0 && strcmp(st.recents.e[2].remote, "102") == 0);

    /* the list shrinks; an index out of range is ignored */
    memset(&l, 0, sizeof(l));
    l.recents.count_set = 1; l.recents.count = 1; l.recents.n = 1; l.recents.e[0].index = CP_LIST_MAX;
    cp_merge_lists(&st, &l);
    check("L6 shrink to 1, out-of-range ignored", st.recents.n == 1 && strcmp(st.recents.e[0].remote, "100") == 0
          && !st.recents.have[1] && !st.recents.have[2]);
    /* it grows again: slots 1, 2 must not come back from before */
    memset(&l, 0, sizeof(l));
    l.recents.count_set = 1; l.recents.count = 3;
    cp_merge_lists(&st, &l);
    n = cp_format_lists(&st, 2, file, sizeof(file));
    check("L7 grown list shows only received slots", st.recents.n == 3 && strstr(file, "\t101\t") == NULL
          && strstr(file, "end\t1\t0\n") != NULL);

    /* a cut message: parse reports it */
    check("L8 truncated params: not complete", !cp_parse_list_update(cap_entries + 6, sizeof(cap_entries) - 1 - 6 - 3, &l));
    check("L8 null params", !cp_parse_list_update(NULL, 4, &l));
}

static void test_text(void) {
    uint8_t p[512], e[400];
    cp_lists_t l;
    size_t o = 0, eo = 0;
    char longname[200];
    int i;
    /* a name with tab and newline, and one longer than CP_TEXT_MAX ending in a split 3-byte char */
    eo += cp_put_tlv(e + eo, sizeof(e) - eo, 0, (const uint8_t *)"\x00\x00", 2);
    eo += cp_put_tlv(e + eo, sizeof(e) - eo, 1, (const uint8_t *)"0170\t1\n2", 9);
    for (i = 0; i < 94; i++) longname[i] = 'a';
    memcpy(longname + 94, "\xe2\x82\xac" "b", 5);   /* "€" over the 95-byte limit, then "b" and NUL */
    eo += cp_put_tlv(e + eo, sizeof(e) - eo, 2, (const uint8_t *)longname, 99);
    o += cp_put_tlv(p + o, sizeof(p) - o, 1, e, eo);
    check("T0 parse", cp_parse_list_update(p, o, &l) && l.recents.n == 1);
    check("T1 tab and newline become spaces", strcmp(l.recents.e[0].remote, "0170 1 2") == 0);
    check("T2 long name cut before the split character", strlen(l.recents.e[0].name) == 94
          && l.recents.e[0].name[93] == 'a');
}

static void test_identify(void) {
    uint8_t id[600], out[700], out2[800];
    size_t n = make_identify(id, sizeof(id), 1, 1, 0), m, m2, vl;
    const uint8_t *v;
    int added = -1, cnt;
    char d[256];

    check("I0 identify built", n > 0 && cp_msgid(id, n) == CP_MSG_IDENTIFY);
    m = cp_extend_identify(id, n, CP_MSG_START_LISTS, CP_MSG_LIST_UPDATE, out, sizeof(out), &added);
    check("I1 extended by 4 bytes, 2 ids", m == n + 4 && added == 2);
    check("I1 length field", ((out[2] << 8) | out[3]) == (int)m && cp_msgid(out, m) == CP_MSG_IDENTIFY);
    v = tlv_of(out, m, CP_IDENT_SENT, &vl, &cnt);
    check("I1 one 0x0006 with 4170 at the end, old ids kept", v && cnt == 1 && vl == 10 && list_has(v, vl, 0x4170)
          && list_has(v, vl, 0x4154) && list_has(v, vl, 0xFFFB) && !list_has(v, vl, 0x4171));
    v = tlv_of(out, m, CP_IDENT_RECEIVED, &vl, &cnt);
    check("I1 one 0x0007 with 4171", v && cnt == 1 && vl == 10 && list_has(v, vl, 0x4171)
          && list_has(v, vl, 0x4155) && !list_has(v, vl, 0x4170));
    v = tlv_of(out, m, 0x0010, &vl, &cnt);
    check("I1 other params unchanged", v && cnt == 1 && vl == 20 && tlv_of(out, m, 0x0000, &vl, &cnt)
          && vl == 9 && memcmp(tlv_of(out, m, 0x0000, &vl, &cnt), "Audi MMI", 9) == 0);

    m2 = cp_extend_identify(out, m, CP_MSG_START_LISTS, CP_MSG_LIST_UPDATE, out2, sizeof(out2), &added);
    check("I2 already there: same message, 0 added", m2 == m && added == 0 && memcmp(out, out2, m) == 0);

    /* the turn hook behind us extends the same lists further (simulated with other ids) */
    m2 = cp_extend_identify(out, m, 0x5200, 0x5201, out2, sizeof(out2), &added);
    v = tlv_of(out2, m2, CP_IDENT_SENT, &vl, &cnt);
    check("I3 chained: one 0x0006 with both", m2 == m + 4 && added == 2 && v && cnt == 1
          && list_has(v, vl, 0x4170) && list_has(v, vl, 0x5200));
    v = tlv_of(out2, m2, CP_IDENT_RECEIVED, &vl, &cnt);
    check("I3 chained: one 0x0007 with both", v && cnt == 1 && list_has(v, vl, 0x4171) && list_has(v, vl, 0x5201));

    n = make_identify(id, sizeof(id), 1, 0, 0);
    check("I4 without 0x0007: not patched", cp_extend_identify(id, n, 0x4170, 0x4171, out, sizeof(out), &added) == 0
          && added == 0);
    n = make_identify(id, sizeof(id), 1, 1, 1);
    check("I5 two 0x0006: not patched", cp_extend_identify(id, n, 0x4170, 0x4171, out, sizeof(out), &added) == 0);
    n = make_identify(id, sizeof(id), 1, 1, 0);
    id[3] ^= 1;
    check("I6 wrong length field: not patched", cp_extend_identify(id, n, 0x4170, 0x4171, out, sizeof(out), &added) == 0);
    id[3] ^= 1;
    check("I7 out too small: not patched", cp_extend_identify(id, n, 0x4170, 0x4171, out, n + 3, &added) == 0);
    id[5] = 0x02;
    check("I8 not an Identify: not patched", cp_extend_identify(id, n, 0x4170, 0x4171, out, sizeof(out), &added) == 0);
    id[5] = 0x01;
    check("I9 broken TLV length: not patched", (id[6 + 1] = 0x02, cp_extend_identify(id, n, 0x4170, 0x4171, out, sizeof(out), &added) == 0));

    n = make_identify(id, sizeof(id), 1, 1, 0);
    cp_describe_params(id + 6, n - 6, d, sizeof(d));
    check("I10 describe params", strcmp(d, "0000:9 0001:5 0002:5 0003:11 0004:4 0005:4 0006:8 0007:8 0008:1 0010:20") == 0);
    cp_describe_msgid_list(id + 6, n - 6, CP_IDENT_SENT, d, sizeof(d));
    check("I11 describe sent list", strcmp(d, "1d00 4154 4157 fffb") == 0);
    cp_describe_msgid_list(id + 6, n - 6, 0x0042, d, sizeof(d));
    check("I12 describe missing list", strcmp(d, "(none)") == 0);
}

/* Mute (tel18): MuteStatusUpdate, the extended StartCommunicationsUpdates, the command and state files. */
static void test_mute(void) {
    /* MuteStatusUpdate as luka-dev's hook sends it: status in param 0, one byte */
    static const uint8_t mute_on[] = "\x40\x40\x00\x0b\x41\x60\x00\x05\x00\x00\x01";
    static const uint8_t mute_off[] = "\x40\x40\x00\x0b\x41\x60\x00\x05\x00\x00\x00";
    /* StartCommunicationsUpdates asking for 0, 1, 2, 4, 5 (the stock request on luka-dev's car) */
    static const uint8_t comm[] = "\x40\x40\x00\x1a\x41\x57\x00\x04\x00\x00\x00\x04\x00\x01\x00\x04\x00\x02\x00\x04\x00\x04\x00\x04\x00\x05";
    /* CommunicationsUpdate: signal 3, registration 4, mute status 1 */
    static const uint8_t upd[] = "\x00\x05\x00\x00\x03\x00\x05\x00\x01\x04\x00\x05\x00\x09\x01";
    static const uint8_t upd_off[] = "\x00\x05\x00\x09\x00";
    static const uint8_t upd_none[] = "\x00\x05\x00\x00\x03";
    static const uint8_t upd_wide[] = "\x00\x06\x00\x09\x00\x01";
    uint8_t out[64], out2[64];
    char text[128];
    cp_command_t c;
    size_t n, m;
    int added = -1;

    n = cp_build_mute(out, sizeof(out), 1);
    check("M1 MuteStatusUpdate on: 40 40 00 0b 41 60, param 0 = 1", n == sizeof(mute_on) - 1 && memcmp(out, mute_on, n) == 0);
    n = cp_build_mute(out, sizeof(out), 0);
    check("M1 MuteStatusUpdate off", n == sizeof(mute_off) - 1 && memcmp(out, mute_off, n) == 0);
    n = cp_build_mute(out, sizeof(out), 7);
    check("M1 any other value is on", n == sizeof(mute_on) - 1 && memcmp(out, mute_on, n) == 0);
    check("M1 too small: 0", cp_build_mute(out, 10, 1) == 0);

    n = cp_extend_start_comm(comm, sizeof(comm) - 1, CP_COMM_MUTE_STATUS, out, sizeof(out), &added);
    check("M2 MuteStatus appended to the request", n == sizeof(comm) - 1 + 4 && added == 1
          && memcmp(out + 6, comm + 6, sizeof(comm) - 1 - 6) == 0 && memcmp(out + n - 4, "\x00\x04\x00\x09", 4) == 0);
    check("M2 header: length field and id", out[0] == 0x40 && out[1] == 0x40 && ((out[2] << 8) | out[3]) == (int)n
          && cp_msgid(out, n) == CP_MSG_START_COMM);
    m = cp_extend_start_comm(out, n, CP_COMM_MUTE_STATUS, out2, sizeof(out2), &added);
    check("M2 already asked for: copied unchanged", m == n && added == 0 && memcmp(out, out2, n) == 0);
    added = -1;
    check("M2 not a 0x4157: 0", cp_extend_start_comm(mute_on, sizeof(mute_on) - 1, 9, out2, sizeof(out2), &added) == 0 && added == 0);
    check("M2 out too small: 0", cp_extend_start_comm(comm, sizeof(comm) - 1, 9, out2, sizeof(comm) - 1 + 3, &added) == 0);
    memcpy(out2, comm, sizeof(comm) - 1);
    out2[3] = 0x19;
    check("M2 wrong length field: 0", cp_extend_start_comm(out2, sizeof(comm) - 1, 9, out, sizeof(out), &added) == 0);
    memcpy(out2, comm, sizeof(comm) - 1);
    out2[7] = 0x03;
    check("M2 broken TLV: 0", cp_extend_start_comm(out2, sizeof(comm) - 1, 9, out, sizeof(out), &added) == 0);
    {
        /* a request without params, as the specification allows */
        static const uint8_t bare[] = "\x40\x40\x00\x06\x41\x57";
        n = cp_extend_start_comm(bare, 6, CP_COMM_MUTE_STATUS, out, sizeof(out), &added);
        check("M2 request without params", n == 10 && added == 1 && memcmp(out, "\x40\x40\x00\x0a\x41\x57\x00\x04\x00\x09", 10) == 0);
    }

    check("M3 MuteStatus 1 in an update", cp_comm_mute_status(upd, sizeof(upd) - 1) == 1);
    check("M3 MuteStatus 0", cp_comm_mute_status(upd_off, sizeof(upd_off) - 1) == 0);
    check("M3 update without it: -1", cp_comm_mute_status(upd_none, sizeof(upd_none) - 1) == -1);
    check("M3 wrong width: -1", cp_comm_mute_status(upd_wide, sizeof(upd_wide) - 1) == -1);
    check("M3 empty and NULL: -1", cp_comm_mute_status(upd, 0) == -1 && cp_comm_mute_status(NULL, 5) == -1);

    /* the command file; the Audi JAR's test (telefontest, MuteTest) writes these very texts */
#define CMD(t) cp_parse_command(t, sizeof(t) - 1, &c)
    memset(&c, 0, sizeof(c));
    check("M4 command mute on", CMD("cpcmd\t1\nmute\t7\t1\t123456\nend\n") && c.seq == 7 && c.mute == 1 && c.time_ms == 123456ULL);
    check("M4 command mute off", CMD("cpcmd\t1\nmute\t8\t0\t1796200977000\nend\n") && c.seq == 8 && c.mute == 0
          && c.time_ms == 1796200977000ULL);
    check("M4 command withdrawn", CMD("cpcmd\t1\nmute\t9\t-\t5\nend\n") && c.seq == 9 && c.mute == -1);
    c.seq = 42;
    check("M5 half-written: no end line", !CMD("cpcmd\t1\nmute\t7\t1\t123456\n") && c.seq == 42);
    check("M5 half-written: last line without line feed", !CMD("cpcmd\t1\nmute\t7\t1\t123456\nend"));
    check("M5 other version", !CMD("cpcmd\t2\nmute\t7\t1\t123456\nend\n"));
    check("M5 other value", !CMD("cpcmd\t1\nmute\t7\t2\t123456\nend\n") && !CMD("cpcmd\t1\nmute\t7\t\t123456\nend\n"));
    check("M5 seq not a number", !CMD("cpcmd\t1\nmute\tx\t1\t123456\nend\n") && !CMD("cpcmd\t1\nmute\t-1\t1\t5\nend\n")
          && !CMD("cpcmd\t1\nmute\t99999999999\t1\t5\nend\n"));
    check("M5 missing field", !CMD("cpcmd\t1\nmute\t7\t1\nend\n"));
    check("M5 extra field", !CMD("cpcmd\t1\nmute\t7\t1\t5\t6\nend\n") && !CMD("cpcmd\t1\tx\nmute\t7\t1\t5\nend\n"));
    check("M5 extra line", !CMD("cpcmd\t1\nmute\t7\t1\t5\nend\nmute\t8\t1\t5\n"));
    check("M5 other command", !CMD("cpcmd\t1\nhold\t7\t1\t5\nend\n"));
    check("M5 empty and NULL", !cp_parse_command("", 0, &c) && !cp_parse_command(NULL, 3, &c));
#undef CMD

    n = cp_format_state(4, 1, 7, 1, 2, 1, text, sizeof(text));
    check("M6 state file", n > 0 && strcmp(text, "cpstate\t1\t4\nmute\t1\t7\t1\t2\t1\nend\n") == 0 && strlen(text) == n);
    {
        /* contract with the Audi JAR: telefontest (MuteTest) parses this very file */
        const char *path = getenv("CP_STATE_OUT");
        if (path) {
            FILE *f = fopen(path, "wb");
            check("M6 contract file written", f && fwrite(text, 1, n, f) == n);
            if (f) fclose(f);
        }
    }
    n = cp_format_state(1, 0, 0, -1, 0, -1, text, sizeof(text));
    check("M6 nothing yet", n > 0 && strcmp(text, "cpstate\t1\t1\nmute\t0\t0\t-1\t0\t-1\nend\n") == 0);
    check("M6 too small: 0", cp_format_state(1, 0, 0, -1, 0, -1, text, 20) == 0);
}

int main(void) {
    test_start_lists();
    test_lists();
    test_text();
    test_identify();
    test_mute();
    printf("cp_lists_test: %d bestanden, %d fehlgeschlagen\n", pass, fail);
    return fail ? 1 : 0;
}
