/*
 * carplay_wired - wired CarPlay gets what wireless CarPlay has: the turn
 * hook (dio_cluster.so), recents, favourites and mute (carplay_phone.so) and
 * EV routing (evroute.so). LD_PRELOADed into dio_manager as the LAST hook.
 * Built by src/carplay_wired/build.sh, installed by the ModKit installer with
 * carplay_wired=1 or 2 in settings.txt (Audi P2711/P2873 only, off by default).
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. dio_manager has two iAP2 services (read in the P2711 and P2873
 * binaries): CIAP2ServiceEso runs iAP2 over the CarPlay connection (wireless)
 * with libesoiap2, and that is where the three hooks above sit. With a cable,
 * CIAP2ServiceCinemo runs iAP2 through the Cinemo SDK (libNmeSDK.so, device
 * iap://ffs:///dev/otg-cinemo), which never touches libesoiap2: the hooks see
 * nothing, so no turns, no lists, no mute.
 *
 * What it does. A bridge, no second copy of any feature:
 *   NmeTransport::Send (Cinemo's transport, outgoing link packets)
 *     Every control-session message that lies whole in its packet is handed to
 *     the hooks as if libesoiap2 were sending it: the first definition of
 *     CIAP2ControlSession::deployMessage in the process is called with a
 *     session object of our own. This library also exports deployMessage, as
 *     the end of that chain, and takes there what the hooks made of the
 *     message (Identify with more ids) and what they sent of their own
 *     (0x5200, 0x4170, 0x4160). All of it goes into the packet that is on its
 *     way out; its length and checksums are computed anew. A retransmission
 *     gets the same bytes again.
 *   NmeTransport::Recv (incoming bytes)
 *     Link packets and control-session messages are put together and handed
 *     to the hooks through CIAP2Link::sendToSession, an accepted Identify
 *     through CIAP2ControlSessionModuleIdent::process as well. Nothing in
 *     Cinemo's data is changed.
 *   A call that is not our own goes on to libesoiap2 untouched, so wireless
 *   CarPlay runs as before.
 *
 * Read in the Cinemo libraries of P2711 (firmware K2716, same sizes as the
 * A6's) and P2873 on 2026-12-28, not run on any car:
 *   - NmeTransport::Send and ::Recv are defined in libNmeBaseClasses.so (needed
 *     by libNmeSDK.so, so loaded with dio_manager) and called by name from one
 *     place each in cinemo/libNmeVfs.so (JUMP_SLOT, no DT_SYMBOLIC): a preloaded
 *     definition takes them over. They are the two luka-dev's
 *     mib2q-carplay-rgi hooks on the MIB2Q (GPL-3.0, hook/framework).
 *   - Send(buf, len, sent) calls the transport's callback (this+16, context
 *     this+4); a result >= 0 goes to *sent and Send returns 0, a negative one
 *     comes back as an error. Its one caller treats sent < len as an error.
 *     The link layer encodes a packet into an array and sends it in one call;
 *     the six start bytes and an 18-byte iAP1 packet go out on their own.
 *   - Recv(array): the array is {data, length, capacity}; length is the room
 *     on entry and the bytes received on return.
 *   - Cinemo's own message handler knows 0x5201, 0x5202 and 0x4171 (it parses
 *     0x5201 and, with no listener of dio_manager's, returns 0) and logs and
 *     ignores an id it does not know (0x5204): what the hooks ask for does
 *     not upset it.
 * Open until a car shows it: whether iOS accepts the extended Identify by
 * cable and a second control message in one link packet. Hence two modes:
 *   - mode 1, measurement (carplay_wired=1): reads along and logs, changes
 *     no byte and calls no hook.
 *   - mode 2, bridge (carplay_wired=2, marker cluster/carplay_wired_active).
 *   - A packet is changed only if both its checksums were right, the payload
 *     is nothing but whole messages and the result fits the phone's packet
 *     size. The pointer in the array Recv hands back is tested (a byte of
 *     every page written to /dev/null) before it is read.
 *   - The bridge starts with an Identify that went through the hooks in one
 *     packet. A rejected Identify that was extended writes
 *     /tmp/carplay_wired_reject: the next one goes out as Cinemo built it,
 *     until the unit restarts. The rejection is not shown to the hooks, so
 *     wireless keeps its lists.
 *   - If the real Send or Recv cannot be found, the call fails once,
 *     /tmp/carplay_wired_unresolved is written and the dio_manager wrapper
 *     leaves this library out from the next start on.
 * Off: cluster/carplay_wired_off (wrapper), /tmp/carplay_wired_off (passes
 * everything on), and in any process other than dio_manager.
 *
 * Logs, ids and counts only, never names, numbers or roads:
 *   /tmp/carplay_wired.log                    every step (RAM)
 *   /mnt/ota/modkit/Logs/carplay-wired.log    per dio_manager start which
 *     path carried iAP2 (Cinemo link packets or libesoiap2 calls), where the
 *     symbols were found, the Identify and its answer; written by a thread
 *     of its own, never by one of dio_manager's. That thread starts with the
 *     first call through this library, not when it is loaded (a process with
 *     a second thread cannot fork() on QNX, and loading is before main()).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <sys/iomgr.h>
#endif

#include "cw_link.h"

#ifdef CW_TEST
#define CLUSTER_DIR   "/tmp/cwtest/cluster/"
#define TMP_DIR       "/tmp/cwtest/"
#define SUMMARY_PATH  "/tmp/cwtest/carplay-wired.log"
#else
#define CLUSTER_DIR   "/mnt/app/eso/bin/apps/cluster/"
#define TMP_DIR       "/tmp/"
#define SUMMARY_PATH  "/mnt/ota/modkit/Logs/carplay-wired.log"
#endif
#define OFF_FLAG_TMP    TMP_DIR "carplay_wired_off"
#define ACTIVE_FLAG     CLUSTER_DIR "carplay_wired_active"
#define REJECT_FLAG     TMP_DIR "carplay_wired_reject"
#define UNRESOLVED_FLAG TMP_DIR "carplay_wired_unresolved"
#define LOG_PATH        TMP_DIR "carplay_wired.log"
#define LOG_LIMIT       (256 * 1024)
#define SUMMARY_LIMIT   (96 * 1024)

#define SYM_NME_SEND "_ZN12NmeTransport4SendEPKhjPj"
#define SYM_NME_RECV "_ZN12NmeTransport4RecvER8NmeArrayIhE"
#define SYM_DEPLOY   "_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE"
#define SYM_SEND2S   "_ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE"
#define SYM_IDPROC   "_ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE"

#define EXPORT __attribute__((visibility("default")))

enum { MODE_OFF = 0, MODE_MEASURE = 1, MODE_BRIDGE = 2 };

typedef int (*fn_nme_send_t)(void *self, const uint8_t *buf, unsigned len, unsigned *sent);
typedef int (*fn_nme_recv_t)(void *self, void *array);
typedef int (*fn_eso_t)(void *self, const void *view);

/* What the hooks read of a CIAP2ControlSessionMessageView and of a CIAP2PacketView: the vtable
 * slot, then begin and end (libesoiap2 P2711 @0x325d0, see carplay_phone.c). */
typedef struct {
    const void *vt;
    const uint8_t *begin, *end;
    void *pad;
} view_t;

/* NmeArray<unsigned char> as luka-dev reads it on the MIB2Q: data at +0, length at +4. */
typedef struct {
    uint8_t *data;
    uint32_t len;
} nme_array_t;

/* The five functions this library takes over are static and exported under the library names as
 * aliases: inside a shared object the address of an exported function is the address of the FIRST
 * definition in the process (another hook's), and the comparisons below need our own. */
static int own_nme_send(void *self, const uint8_t *buf, unsigned len, unsigned *sent);
static int own_nme_recv(void *self, void *array);
static int own_deploy(void *self, const void *view);
static int own_send2s(void *self, const void *view);
static int own_idproc(void *self, const void *view);
EXPORT int _ZN12NmeTransport4SendEPKhjPj(void *self, const uint8_t *buf, unsigned len, unsigned *sent) __attribute__((alias("own_nme_send")));
EXPORT int _ZN12NmeTransport4RecvER8NmeArrayIhE(void *self, void *array) __attribute__((alias("own_nme_recv")));
EXPORT int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) __attribute__((alias("own_deploy")));
EXPORT int _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE(void *self, const void *view) __attribute__((alias("own_send2s")));
EXPORT int _ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) __attribute__((alias("own_idproc")));

#define OWN_SEND   ((void *)own_nme_send)
#define OWN_RECV   ((void *)own_nme_recv)
#define OWN_DEPLOY ((void *)own_deploy)
#define OWN_SEND2S ((void *)own_send2s)
#define OWN_IDPROC ((void *)own_idproc)

/* ------------------------------------------------------------------ state */

static pthread_mutex_t g_log_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;     /* everything in L and B */
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static int g_mode = MODE_OFF;
static int g_in_dio;
static int g_null_fd = -1;

/* the objects our calls into the hook chain carry; nothing reads them */
static void *g_fake_session[64], *g_fake_link[64], *g_fake_ident[64];
static int stub_virtual(void) { return 0; }
static void *g_stub_vt[16];

/* the real functions behind ours, and the first of each libesoiap2 chain */
static fn_nme_send_t real_nme_send;
static fn_nme_recv_t real_nme_recv;
static fn_eso_t next_deploy, next_send2s, next_idproc;
static fn_eso_t head_deploy, head_send2s, head_idproc;
static char g_where_send[96] = "not looked for yet", g_where_recv[96] = "not looked for yet";
static int g_heads_done, g_no_hooks;

/* libesoiap2's own traffic (wireless), counted at the end of the chain */
static struct {
    volatile unsigned long deploy, send2s, idproc, fake_outside;
    void *volatile last_session;
    volatile long long last_ms;
} T;

#define SEEN_BYTES 8192
#define RETX_SLOTS 16
#define CAP_BYTES  12288
#define CAP_MSGS   16
#define PEND_BYTES 4096
#define MAXPKT     8

/* the wired link, under g_lock */
static struct {
    void *self, *rx_self;       /* the NmeTransport that carried link packets */
    unsigned links;             /* SYN packets of ours */
    cw_syn_t own, peer;
    int own_valid, peer_valid;
    int ctl_sid;                /* -1 until known */
    int ctl_assumed;
    unsigned long tx_sends, tx_multi, tx_odd, tx_other, tx_pkts, tx_retx, tx_start;
    unsigned long rx_calls, rx_badptr, rx_pkts, rx_retx, rx_gaps, rx_bytes;
    unsigned long tx_msgs, rx_msgs, tx_span;
    uint8_t tx_seq, rx_seq;
    int tx_seq_valid, rx_seq_valid;
    cw_asm_t tx_asm, rx_asm;
    cw_stream_t rx_stream;
    uint8_t seen_out[SEEN_BYTES], seen_in[SEEN_BYTES];
    /* Identify, per link */
    unsigned ident_out, ident_len, ident_new_len;
    int ident_extended, ident_answer;   /* answer: 0 none, 1 accepted, 2 rejected */
    char ident_sent[400], ident_recv[400], ident_params[400];
    char ident_sent_new[400], ident_recv_new[400], ident_params_new[400];
    /* bridge */
    int bridged;
    unsigned long br_out, br_in, br_extra, br_fallback, br_rewritten, br_retx_served;
    char extra_ids[160];
    uint8_t cur_rx_seq, cur_rx_sid;
} L;

/* our calls into the hook chain, under g_lock */
static struct {
    pthread_t tid;
    volatile int depth;
    int rx;                     /* the call hands an incoming message over */
    uint8_t cap[CAP_BYTES];
    size_t cap_off[CAP_MSGS], cap_len[CAP_MSGS], cap_used;
    int cap_n, cap_lost;
    uint8_t pend[PEND_BYTES];
    size_t pend_used;
    int pend_n;
} B;

/* Payloads we sent in place of Cinemo's, for its retransmissions. An entry is only good for the
 * packet it was made from: same sequence number, same payload length and payload checksum. */
static struct {
    int used;
    uint8_t seq, orig_ck;
    size_t orig_plen;
    size_t len;         /* of our payload */
    uint8_t *bytes;
} g_retx[RETX_SLOTS];
static unsigned g_retx_next;

/* send-call conventions seen while passing through (what does Send return?) */
static volatile unsigned long g_ret_is_len, g_ret_is_zero, g_ret_other, g_sent_is_len;

/* ------------------------------------------------------------------- util */

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void plog(const char *fmt, ...) {
    struct stat st;
    struct timespec ts;
    va_list ap;
    FILE *f;
    if (g_mode == MODE_OFF) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    pthread_mutex_lock(&g_log_lock);
    if (stat(LOG_PATH, &st) == 0 && st.st_size > LOG_LIMIT) {
        unlink(LOG_PATH ".old");
        if (rename(LOG_PATH, LOG_PATH ".old") != 0) unlink(LOG_PATH);  /* /dev/shmem has no rename() */
    }
    f = fopen(LOG_PATH, "a");
    if (f) {
        fprintf(f, "%6ld.%03ld  ", (long)ts.tv_sec, (long)(ts.tv_nsec / 1000000));
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fclose(f);
    }
    pthread_mutex_unlock(&g_log_lock);
}

static void touch(const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) close(fd);
}

static int first_seen(uint8_t *bits, uint16_t id) {
    uint8_t m = (uint8_t)(1u << (id & 7));
    if (bits[id >> 3] & m) return 0;
    bits[id >> 3] |= m;
    return 1;
}

/* Can len bytes at p be read? The kernel says so without a fault of ours: one byte of every
 * page of the range is written to /dev/null (a write of the whole range proves only as much as
 * the server looks at). */
static int readable(const void *p, size_t len) {
    const uint8_t *b = (const uint8_t *)p;
    size_t o;
    if (g_null_fd < 0 || !p || !len) return 0;
    for (o = 0; o < len; o += 4096 - (((uintptr_t)(b + o)) & 4095)) {
        if (write(g_null_fd, b + o, 1) != 1) return 0;
    }
    return write(g_null_fd, b + len - 1, 1) == 1;
}

static const char *base_name(const char *p) {
    const char *s = p ? strrchr(p, '/') : NULL;
    return s ? s + 1 : p ? p : "?";
}

static void where(void *fn, char *out, size_t cap) {
    Dl_info di;
    memset(&di, 0, sizeof(di));
    if (fn && dladdr(fn, &di) && di.dli_fname) snprintf(out, cap, "%s", base_name(di.dli_fname));
    else snprintf(out, cap, "%s", fn ? "found, library unknown" : "MISSING");
}

/* Where Cinemo's libraries are on the MH2p. RTLD_NOLOAD: only what dio_manager has loaded. */
static const char *const NME_LIBS[] = {
    "libNmeBaseClasses.so", "/mnt/app/armle/usr/lib/libNmeBaseClasses.so",
    "libNmeSDK.so", "/mnt/app/armle/usr/lib/libNmeSDK.so",
    "libNmeTransport.so", "/mnt/app/armle/usr/lib/cinemo/libNmeTransport.so",
    "libNmeVfs.so", "/mnt/app/armle/usr/lib/cinemo/libNmeVfs.so",
    "libEsoIAPTransport.so", "/mnt/app/armle/usr/lib/cinemo/libEsoIAPTransport.so",
};
#define NME_LIB_COUNT (sizeof(NME_LIBS) / sizeof(NME_LIBS[0]))

/* The definition of sym behind ours: the next one in the process's own order, else the one of a
 * Cinemo library that is loaded (a plugin opened on its own is not in that order). */
static void *find_real(const char *sym, void *own, char *wh, size_t whcap, int keep) {
    void *p = dlsym(RTLD_NEXT, sym);
    size_t i;
    if (p && p != own) {
        where(p, wh, whcap);
        return p;
    }
#ifdef RTLD_NOLOAD
    for (i = 0; i < NME_LIB_COUNT; i++) {
        void *h = dlopen(NME_LIBS[i], RTLD_NOLOAD | RTLD_LAZY);
        if (!h) continue;
        p = dlsym(h, sym);
        if (p && p != own) {
            snprintf(wh, whcap, "%s (through its handle)", base_name(NME_LIBS[i]));
            if (!keep) dlclose(h);      /* asked for the report only */
            return p;       /* else the handle stays open: the library must not go while we call into it */
        }
        dlclose(h);
    }
#else
    (void)i;
#endif
    snprintf(wh, whcap, "MISSING");
    return NULL;
}

static void init_once(void) {
    size_t i;
    for (i = 0; i < sizeof(g_stub_vt) / sizeof(g_stub_vt[0]); i++) g_stub_vt[i] = (void *)stub_virtual;
    L.ctl_sid = -1;
#ifdef CW_TEST
    g_in_dio = 1;
#else
    {
        char exe[256];
        int fd = open("/proc/self/exefile", O_RDONLY);
        ssize_t n = fd >= 0 ? read(fd, exe, sizeof(exe) - 1) : -1;
        if (fd >= 0) close(fd);
        if (n > 0) {
            exe[n] = 0;
            g_in_dio = strstr(exe, "dio_manager") != NULL;
        }
    }
#endif
    if (!g_in_dio) return;
    g_null_fd = open("/dev/null", O_WRONLY);
    g_mode = access(ACTIVE_FLAG, F_OK) == 0 ? MODE_BRIDGE : MODE_MEASURE;
    plog("=== carplay_wired loaded into pid %d: %s (bridge with %s, everything off with %s) ===", (int)getpid(),
         g_mode == MODE_BRIDGE ? "BRIDGE, wired iAP2 goes through the hooks" : "measurement, nothing is changed",
         ACTIVE_FLAG, OFF_FLAG_TMP);
}

/* The mode for this call. The off flag is looked at once a second at most. */
static int mode_now(void) {
    static volatile long long checked = -1000000;
    static volatile int off;
    long long t;
    pthread_once(&g_once, init_once);
    if (g_mode == MODE_OFF) return MODE_OFF;
    t = now_ms();
    if (t - checked >= 1000) {
        off = access(OFF_FLAG_TMP, F_OK) == 0;
        checked = t;
    }
    return off ? MODE_OFF : g_mode;
}

/* The thread that writes the summary. Not started when the library is loaded: that is before
 * dio_manager's main(), and a process with a second thread cannot fork() on QNX. It starts with
 * the first call through one of our five functions, when dio_manager has long had its own threads. */
static pthread_once_t g_rep_once = PTHREAD_ONCE_INIT;
static void reporter_start(void);
#define REPORTER() pthread_once(&g_rep_once, reporter_start)

static int in_bridge(void) {
    return B.depth > 0 && pthread_equal(B.tid, pthread_self());
}

/* --------------------------------------------- the end of the hook chains */

static void capture(const view_t *v) {
    size_t len;
    if (!v || !v->begin || v->end <= v->begin) return;
    len = (size_t)(v->end - v->begin);
    if (len < 6 || len > 0xFFFF || cw_msgid(v->begin, len) == 0 ||
        (size_t)((v->begin[2] << 8) | v->begin[3]) != len) {
        B.cap_lost++;
        return;
    }
    if (B.rx) {             /* sent while an incoming message was handed over: with the next packet out */
        if (B.pend_n >= CAP_MSGS || B.pend_used + len > sizeof(B.pend)) {
            B.cap_lost++;
            return;
        }
        memcpy(B.pend + B.pend_used, v->begin, len);
        B.pend_used += len;
        B.pend_n++;
        return;
    }
    if (B.cap_n >= CAP_MSGS || B.cap_used + len > sizeof(B.cap)) {
        B.cap_lost++;
        return;
    }
    memcpy(B.cap + B.cap_used, v->begin, len);
    B.cap_off[B.cap_n] = B.cap_used;
    B.cap_len[B.cap_n] = len;
    B.cap_used += len;
    B.cap_n++;
}

static int own_deploy(void *self, const void *view) {
    if (in_bridge()) {
        capture((const view_t *)view);
        return 1;           /* what libesoiap2 returns for a message it took (A6, carplay_phone.log) */
    }
    if (!next_deploy) next_deploy = (fn_eso_t)dlsym(RTLD_NEXT, SYM_DEPLOY);
    T.deploy++;
    if (g_mode != MODE_OFF) REPORTER();
    if (self == (void *)g_fake_session) {
        /* a hook kept the wired session's pointer and uses it on a wireless connection */
        void *real = T.last_session;
        T.fake_outside++;
        if (!real || now_ms() - T.last_ms > 5000) return 0;
        self = real;
    } else {
        T.last_session = self;
        T.last_ms = now_ms();
    }
    return next_deploy ? next_deploy(self, view) : 0;
}

static int own_send2s(void *self, const void *view) {
    if (in_bridge() || self == (void *)g_fake_link) return 0;
    if (!next_send2s) next_send2s = (fn_eso_t)dlsym(RTLD_NEXT, SYM_SEND2S);
    T.send2s++;
    return next_send2s ? next_send2s(self, view) : 0;
}

static int own_idproc(void *self, const void *view) {
    if (in_bridge() || self == (void *)g_fake_ident) return 0;
    if (!next_idproc) next_idproc = (fn_eso_t)dlsym(RTLD_NEXT, SYM_IDPROC);
    T.idproc++;
    return next_idproc ? next_idproc(self, view) : -1;
}

/* The first definition of each chain. If that is ours, no hook is loaded and there is nothing
 * to bridge to. Caller holds g_lock. */
static int heads(void) {
    if (!g_heads_done) {
        g_heads_done = 1;
        head_deploy = (fn_eso_t)dlsym(RTLD_DEFAULT, SYM_DEPLOY);
        head_send2s = (fn_eso_t)dlsym(RTLD_DEFAULT, SYM_SEND2S);
        head_idproc = (fn_eso_t)dlsym(RTLD_DEFAULT, SYM_IDPROC);
        g_no_hooks = !head_deploy || (void *)head_deploy == OWN_DEPLOY;
        if (g_no_hooks) {
            plog("bridge: no hook before this library takes deployMessage (no carplay_phone.so, dio_cluster.so, evroute.so): nothing to bridge to");
        } else {
            char a[96], b[96], c[96];
            where((void *)head_deploy, a, sizeof(a));
            where((void *)head_send2s, b, sizeof(b));
            where((void *)head_idproc, c, sizeof(c));
            plog("bridge: hook chains start in %s (deployMessage), %s (sendToSession), %s (Ident::process)", a, b, c);
        }
    }
    return !g_no_hooks;
}

static void chain_deploy(const uint8_t *m, size_t len) {
    view_t v;
    v.vt = g_stub_vt;
    v.begin = m;
    v.end = m + len;
    v.pad = NULL;
    B.tid = pthread_self();
    B.rx = 0;
    B.depth++;
    head_deploy(g_fake_session, &v);
    B.depth--;
}

/* ------------------------------------------------------- outgoing packets */

static void link_reset(void) {
    unsigned i;
    L.own_valid = L.peer_valid = 0;
    L.ctl_sid = -1;
    L.ctl_assumed = 0;
    L.tx_seq_valid = L.rx_seq_valid = 0;
    cw_asm_reset(&L.tx_asm);
    cw_asm_reset(&L.rx_asm);
    memset(L.seen_out, 0, sizeof(L.seen_out));
    memset(L.seen_in, 0, sizeof(L.seen_in));
    L.ident_extended = L.ident_answer = 0;
    L.bridged = 0;
    B.pend_used = 0;
    B.pend_n = 0;
    for (i = 0; i < RETX_SLOTS; i++) {
        free(g_retx[i].bytes);
        g_retx[i].bytes = NULL;
        g_retx[i].used = 0;
    }
}

static void describe_syn(const char *who, const cw_syn_t *s) {
    char sess[96];
    size_t w = 0;
    int i;
    sess[0] = 0;
    for (i = 0; i < s->nsess; i++) {
        int n = snprintf(sess + w, sizeof(sess) - w, "%s%u:%s", w ? " " : "", s->sess[i].id,
                         s->sess[i].type == 0 ? "control" : s->sess[i].type == 1 ? "file" : s->sess[i].type == 2 ? "ea" : "?");
        if (n < 0 || (size_t)n >= sizeof(sess) - w) break;
        w += (size_t)n;
    }
    plog("link: SYN %s: version %u, packets of up to %u bytes, %u outstanding, retransmit after %u ms, sessions %s", who,
         s->version, s->max_len, s->max_outstanding, s->retx_ms, sess);
}

static void tx_msg_cb(void *ctx, const uint8_t *msg, size_t len, uint16_t id) {
    (void)ctx;
    L.tx_msgs++;
    if (id == CW_MSG_IDENTIFY && msg) {
        L.ident_out++;
        L.ident_len = (unsigned)len;
        cw_describe_params(msg + 6, len - 6, L.ident_params, sizeof(L.ident_params));
        cw_describe_idlist(msg + 6, len - 6, 6, L.ident_sent, sizeof(L.ident_sent));
        cw_describe_idlist(msg + 6, len - 6, 7, L.ident_recv, sizeof(L.ident_recv));
        L.ident_answer = 0;
        L.ident_extended = 0;
        plog("out 0x1d01 Identify %u (%u bytes) as Cinemo built it: params %s", L.ident_out, (unsigned)len, L.ident_params);
        plog("    sent list: %s", L.ident_sent);
        plog("    received list: %s", L.ident_recv);
        return;
    }
    if (first_seen(L.seen_out, id)) plog("out 0x%04x (first on this link, %u bytes%s)", id, (unsigned)len, msg ? "" : ", too long to hold");
}

/* Our packet for a retransmission of pk, built around its header as it is now (the acknowledge
 * number may have moved on). malloc, or NULL if we never changed that packet. */
static uint8_t *retx_serve(const cw_pkt_t *pk, size_t *len) {
    unsigned i;
    for (i = 0; i < RETX_SLOTS; i++) {
        uint8_t *out;
        if (!g_retx[i].used || g_retx[i].seq != pk->seq) continue;
        if (g_retx[i].orig_plen != pk->plen || g_retx[i].orig_ck != pk->payload[pk->plen]) continue;
        out = (uint8_t *)malloc(CW_HDR + g_retx[i].len + 1);
        if (!out) return NULL;
        *len = cw_pkt_build(out, CW_HDR + g_retx[i].len + 1, pk, g_retx[i].bytes, g_retx[i].len);
        if (*len) return out;
        free(out);
        return NULL;
    }
    return NULL;
}

/* A new packet takes this sequence number: what we kept for the last one with it is void. */
static void retx_drop(uint8_t seq) {
    unsigned i;
    for (i = 0; i < RETX_SLOTS; i++) {
        if (g_retx[i].used && g_retx[i].seq == seq) {
            free(g_retx[i].bytes);
            g_retx[i].bytes = NULL;
            g_retx[i].used = 0;
        }
    }
}

static void retx_put(const cw_pkt_t *orig, const uint8_t *payload, size_t plen) {
    unsigned i = g_retx_next++ % RETX_SLOTS;
    uint8_t *copy = (uint8_t *)malloc(plen);
    free(g_retx[i].bytes);
    g_retx[i].bytes = copy;
    g_retx[i].used = copy != NULL;
    g_retx[i].seq = orig->seq;
    g_retx[i].orig_plen = orig->plen;
    g_retx[i].orig_ck = orig->payload[orig->plen];
    g_retx[i].len = plen;
    if (copy) memcpy(copy, payload, plen);
}

static void note_extra(uint16_t id) {
    char one[8];
    snprintf(one, sizeof(one), "%04x", id);
    if (strstr(L.extra_ids, one) || strlen(L.extra_ids) + 6 >= sizeof(L.extra_ids)) return;
    if (L.extra_ids[0]) strcat(L.extra_ids, " ");
    strcat(L.extra_ids, one);
}

/*
 * One outgoing control packet whose payload is the nm whole messages at off/len: through the
 * hooks. Returns the packet to send instead (malloc) or NULL to send Cinemo's. Caller holds g_lock.
 */
static uint8_t *bridge_tx(const cw_pkt_t *pk, const size_t *off, const size_t *mlen, int nm, size_t *out_len) {
    int i, has_ident = 0;
    int used[CAP_MSGS];
    size_t total, limit;
    uint8_t *out;

    for (i = 0; i < nm; i++) {
        if (cw_msgid(pk->payload + off[i], mlen[i]) == CW_MSG_IDENTIFY) has_ident = 1;
    }
    if (!L.bridged && !has_ident) return NULL;
    if (!heads()) return NULL;
    if (has_ident) {
        if (access(REJECT_FLAG, F_OK) == 0) {
            static int told;
            if (!told++) {
                plog("bridge: %s is there (an extended Identify was rejected): Identify goes out as Cinemo built it, no bridge until the unit restarts", REJECT_FLAG);
            }
            L.bridged = 0;
            return NULL;
        }
        L.bridged = 1;
        L.ident_extended = 0;
    }

    B.cap_n = 0;
    B.cap_used = 0;
    B.cap_lost = 0;
    for (i = 0; i < nm; i++) {
        int before = B.cap_n;
        chain_deploy(pk->payload + off[i], mlen[i]);
        L.br_out++;
        if (B.cap_n == before || B.cap_lost) {
            L.br_fallback++;
            plog("bridge: out 0x%04x did not come back from the hooks as a message (%d taken, %d not usable): packet goes out as Cinemo built it%s",
                 cw_msgid(pk->payload + off[i], mlen[i]), B.cap_n - before, B.cap_lost, has_ident ? ", no bridge on this link" : "");
            if (has_ident) L.bridged = 0;
            return NULL;
        }
    }
    /* what the hooks sent while incoming messages were handed over */
    if (B.pend_n) {
        if (B.cap_used + B.pend_used <= sizeof(B.cap) && B.cap_n + B.pend_n <= CAP_MSGS) {
            size_t po = 0;
            int k;
            for (k = 0; k < B.pend_n; k++) {
                size_t l = (size_t)((B.pend[po + 2] << 8) | B.pend[po + 3]);
                memcpy(B.cap + B.cap_used, B.pend + po, l);
                B.cap_off[B.cap_n] = B.cap_used;
                B.cap_len[B.cap_n] = l;
                B.cap_used += l;
                B.cap_n++;
                po += l;
            }
        }
        B.pend_n = 0;
        B.pend_used = 0;
    }

    total = B.cap_used;
    if (B.cap_n == nm && total == pk->plen && !memcmp(B.cap, pk->payload, total)) return NULL;     /* untouched */

    limit = L.peer_valid && L.peer.max_len >= 64 ? L.peer.max_len : 1024;
    if (CW_HDR + total + 1 > limit) {
        L.br_fallback++;
        plog("bridge: packet would be %u bytes, the phone takes %u (%s): goes out as Cinemo built it, what the hooks added is lost%s",
             (unsigned)(CW_HDR + total + 1), (unsigned)limit, L.peer_valid ? "its SYN" : "no SYN of the phone seen, cautious limit",
             has_ident ? ", no bridge on this link" : "");
        if (has_ident) L.bridged = 0;
        return NULL;
    }
    out = (uint8_t *)malloc(CW_HDR + total + 1);
    if (!out) return NULL;
    *out_len = cw_pkt_build(out, CW_HDR + total + 1, pk, B.cap, total);
    if (!*out_len) {
        free(out);
        return NULL;
    }
    L.br_rewritten++;

    /* log what changed: ids and lengths only */
    memset(used, 0, sizeof(used));
    for (i = 0; i < B.cap_n; i++) {
        const uint8_t *m = B.cap + B.cap_off[i];
        size_t l = B.cap_len[i];
        uint16_t id = cw_msgid(m, l);
        int k, orig = -1;
        for (k = 0; k < nm; k++) {
            if (!used[k] && cw_msgid(pk->payload + off[k], mlen[k]) == id) {
                orig = k;
                used[k] = 1;
                break;
            }
        }
        if (orig < 0) {
            L.br_extra++;
            note_extra(id);
            plog("bridge: out 0x%04x (%u bytes) added by a hook, sent in the packet with sequence %u", id, (unsigned)l, pk->seq);
        } else if (l != mlen[orig] || memcmp(m, pk->payload + off[orig], l)) {
            static uint8_t told[SEEN_BYTES];
            if (id == CW_MSG_IDENTIFY) {
                L.ident_extended = 1;
                L.ident_new_len = (unsigned)l;
                cw_describe_params(m + 6, l - 6, L.ident_params_new, sizeof(L.ident_params_new));
                cw_describe_idlist(m + 6, l - 6, 6, L.ident_sent_new, sizeof(L.ident_sent_new));
                cw_describe_idlist(m + 6, l - 6, 7, L.ident_recv_new, sizeof(L.ident_recv_new));
                plog("bridge: Identify through the hooks: %u -> %u bytes: params %s", (unsigned)mlen[orig], (unsigned)l, L.ident_params_new);
                plog("    sent list: %s", L.ident_sent_new);
                plog("    received list: %s", L.ident_recv_new);
            } else if (first_seen(told, id)) {
                plog("bridge: out 0x%04x changed by a hook, %u -> %u bytes (told once)", id, (unsigned)mlen[orig], (unsigned)l);
            }
        }
    }
    return out;
}

/*
 * The bytes of one Send. Returns what to send instead (malloc, *out_len) or NULL for the
 * original. Caller holds g_lock.
 */
static uint8_t *tx_process(int mode, void *self, const uint8_t *buf, unsigned len, size_t *out_len) {
    static const uint8_t start_seq[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };
    cw_pkt_t pk[MAXPKT];
    const uint8_t *repl[MAXPKT];
    size_t repl_len[MAXPKT];
    uint8_t *own[MAXPKT];
    size_t o = 0, total = 0, pre = 0;
    int n = 0, i, any = 0;
    uint8_t *out;

    if (len >= 6 && !memcmp(buf, start_seq, 6)) {
        /* a new link begins, whatever became of the last one; packets may follow in the same Send */
        L.tx_start++;
        link_reset();
        if (L.self != self) {
            plog("link: iAP2 start sequence sent through NmeTransport %p", self);
            L.self = self;
            L.rx_self = NULL;
        }
        pre = 6;
        if (len == 6) return NULL;
    }
    if (len - pre < CW_HDR || buf[pre] != 0xFF || buf[pre + 1] != 0x5A) {
        if (self == L.self) L.tx_other++;       /* Cinemo's 18-byte iAP1 packet, for one */
        return NULL;
    }
    o = pre;
    while (o < len) {
        int r = n < MAXPKT ? cw_pkt_parse(buf + o, len - o, &pk[n]) : -1;
        if (r <= 0) {
            L.tx_odd++;
            if (L.tx_odd <= 3) {
                plog("link: a Send of %u bytes is not a run of whole link packets (at byte %u, %s): passed on untouched", len, (unsigned)o,
                     r == 0 ? "packet continues in another Send" : "checksum or length wrong");
            }
            return NULL;
        }
        o += (size_t)r;
        n++;
    }
    if (L.self != self) {
        plog("link: iAP2 link packets go out through NmeTransport %p", self);
        L.self = self;
        L.rx_self = NULL;       /* its Recv will be taken when it comes */
    }
    L.tx_sends++;
    if (n > 1) L.tx_multi++;

    for (i = 0; i < n; i++) {
        size_t off[CAP_MSGS], mlen[CAP_MSGS];
        int nm, boundary;
        repl[i] = NULL;
        own[i] = NULL;
        repl_len[i] = 0;
        L.tx_pkts++;
        if (pk[i].ctl & CW_CTL_SYN) {
            link_reset();
            L.links++;
            L.tx_seq = pk[i].seq;
            L.tx_seq_valid = 1;
            if (cw_syn_parse(pk[i].payload, pk[i].plen, &L.own)) {
                L.own_valid = 1;
                L.ctl_sid = cw_syn_control(&L.own);
                describe_syn("of the car", &L.own);
            } else {
                plog("link: SYN of the car with %u payload bytes, not read", (unsigned)pk[i].plen);
            }
            continue;
        }
        if (!pk[i].plen) continue;
        if (L.tx_seq_valid && !cw_seq_ahead(L.tx_seq, pk[i].seq)) {
            L.tx_retx++;
            own[i] = retx_serve(&pk[i], &repl_len[i]);
            if (own[i]) {
                repl[i] = own[i];
                L.br_retx_served++;
                any = 1;
            }
            continue;
        }
        L.tx_seq = pk[i].seq;
        L.tx_seq_valid = 1;
        retx_drop(pk[i].seq);
        if (L.ctl_sid < 0 && pk[i].plen >= 6 && pk[i].payload[0] == 0x40 && pk[i].payload[1] == 0x40) {
            L.ctl_sid = pk[i].sid;
            L.ctl_assumed = 1;
            plog("link: no SYN of the car seen, session %u taken as the control session (its payload starts like a message)", pk[i].sid);
        }
        if (pk[i].sid != L.ctl_sid) continue;
        boundary = cw_asm_at_boundary(&L.tx_asm);
        nm = boundary ? cw_split(pk[i].payload, pk[i].plen, off, mlen, CAP_MSGS) : 0;
        if (!nm) L.tx_span++;
        cw_asm_feed(&L.tx_asm, pk[i].payload, pk[i].plen, tx_msg_cb, NULL);
        if (mode == MODE_BRIDGE && nm > 0) {
            own[i] = bridge_tx(&pk[i], off, mlen, nm, &repl_len[i]);
            if (own[i]) {
                repl[i] = own[i];
                retx_put(&pk[i], own[i] + CW_HDR, repl_len[i] - CW_HDR - 1);
                any = 1;
            }
        } else if (mode == MODE_BRIDGE && L.bridged && !nm) {
            static int told;
            if (!told++) plog("bridge: a message spans link packets, the hooks do not see it (told once)");
        }
    }
    if (!any) return NULL;
    total = pre;
    for (i = 0; i < n; i++) total += repl[i] ? repl_len[i] : pk[i].total;
    out = (uint8_t *)malloc(total);
    if (out) {
        memcpy(out, buf, pre);
        for (i = 0, o = pre, total = pre; i < n; i++) {
            size_t l = repl[i] ? repl_len[i] : pk[i].total;
            memcpy(out + total, repl[i] ? repl[i] : buf + o, l);
            total += l;
            o += pk[i].total;
        }
        *out_len = total;
    }
    for (i = 0; i < n; i++) free(own[i]);
    return out;
}

static void unresolved(const char *what) {
    static int told;
    if (told++) return;
    touch(UNRESOLVED_FLAG);
    plog("ERROR: the real %s was not found behind ours; the call fails. %s written: the dio_manager wrapper leaves this library out from the next start",
         what, UNRESOLVED_FLAG);
}

static int own_nme_send(void *self, const uint8_t *buf, unsigned len, unsigned *sent) {
    int mode = mode_now(), rc, tries, by_count = 0;
    uint8_t *out = NULL;
    size_t out_len = 0;
    unsigned done = 0, s2;

    if (!real_nme_send) {
        pthread_mutex_lock(&g_lock);
        if (!real_nme_send) real_nme_send = (fn_nme_send_t)find_real(SYM_NME_SEND, OWN_SEND, g_where_send, sizeof(g_where_send), 1);
        pthread_mutex_unlock(&g_lock);
        if (!real_nme_send) {
            unresolved("NmeTransport::Send");
            return -1;
        }
        plog("NmeTransport::Send is called through this library; the real one is in %s", g_where_send);
    }
    if (mode == MODE_OFF || !buf || !len) return real_nme_send(self, buf, len, sent);
    REPORTER();

    pthread_mutex_lock(&g_lock);
    out = tx_process(mode, self, buf, len, &out_len);
    pthread_mutex_unlock(&g_lock);
    if (!out) {
        rc = real_nme_send(self, buf, len, sent);
        if (rc == (int)len) g_ret_is_len++;
        else if (rc == 0) g_ret_is_zero++;
        else g_ret_other++;
        if (sent && *sent == len) g_sent_is_len++;
        return rc;
    }
    /* our packet instead of Cinemo's: all of it, and the caller hears that its own bytes went */
    rc = 0;
    for (tries = 0; tries < 4 && done < out_len; tries++) {
        s2 = 0;
        rc = real_nme_send(self, out + done, (unsigned)(out_len - done), &s2);
        /* Only conventions seen while passing Cinemo's own packets through are relied on:
         * a transport that returned the count, and one that returned 0 without filling *sent. */
        if (!s2 && rc > 0 && (unsigned)rc <= out_len - done && g_ret_is_len) {
            s2 = (unsigned)rc;
            by_count = 1;
        }
        if (!s2 && rc == 0 && g_ret_is_zero && !g_sent_is_len) s2 = (unsigned)(out_len - done);
        if (!s2) break;
        done += s2;
    }
    free(out);
    if (done == out_len) {
        if (sent) *sent = len;
        return by_count ? (int)len : rc;    /* the count of the caller's own bytes, or the real status */
    }
    plog("bridge: of a packet of %u bytes the transport took %u (returned %d): the link will retransmit", (unsigned)out_len, done, rc);
    if (sent) *sent = 0;
    return by_count ? 0 : rc;
}

/* ------------------------------------------------------- incoming packets */

static void rx_msg_cb(void *ctx, const uint8_t *msg, size_t len, uint16_t id) {
    static uint8_t fp[CW_MSG_MAX + 16];
    cw_pkt_t h;
    view_t v;
    size_t total;
    int mode = *(int *)ctx;
    L.rx_msgs++;
    if (!msg) {
        if (first_seen(L.seen_in, id)) plog("in  0x%04x (first on this link, %u bytes, too long to hold)", id, (unsigned)len);
        return;
    }
    if (id == CW_MSG_IDENT_ACCEPTED) {
        L.ident_answer = 1;
        plog("in  0x1d02 Identify ACCEPTED by the phone (%s)", L.ident_extended ? "the one the hooks extended" : "as Cinemo built it");
    } else if (id == CW_MSG_IDENT_REJECTED) {
        char d[200];
        L.ident_answer = 2;
        plog("in  0x1d03 Identify REJECTED by the phone (%s), params %s", L.ident_extended ? "the one the hooks extended" : "as Cinemo built it",
             cw_describe_params(msg + 6, len - 6, d, sizeof(d)));
        if (L.ident_extended) {
            touch(REJECT_FLAG);
            L.bridged = 0;
            plog("bridge: %s written, the next Identify goes out as Cinemo built it, no bridge until the unit restarts; the hooks are not told", REJECT_FLAG);
        }
        return;
    } else if (first_seen(L.seen_in, id)) {
        plog("in  0x%04x (first on this link, %u bytes)", id, (unsigned)len);
    }
    if (mode != MODE_BRIDGE || !L.bridged || !heads() || !head_send2s) return;

    /* as libesoiap2 hands a link packet to the session: FF 5A header, the message, its checksum */
    memset(&h, 0, sizeof(h));
    h.ctl = CW_CTL_ACK;
    h.seq = L.cur_rx_seq;
    h.sid = L.cur_rx_sid;
    total = cw_pkt_build(fp, sizeof(fp), &h, msg, len);
    if (!total) return;
    v.vt = g_stub_vt;
    v.begin = fp;
    v.end = fp + total;
    v.pad = NULL;
    B.tid = pthread_self();
    B.rx = 1;
    B.depth++;
    head_send2s(g_fake_link, &v);
    if (id == CW_MSG_IDENT_ACCEPTED && head_idproc && (void *)head_idproc != OWN_IDPROC) {
        v.begin = msg;
        v.end = msg + len;
        head_idproc(g_fake_ident, &v);
    }
    B.depth--;
    B.rx = 0;
    L.br_in++;
}

static void rx_pkt_cb(void *ctx, const cw_pkt_t *p) {
    L.rx_pkts++;
    if (p->ctl & CW_CTL_SYN) {
        if (cw_syn_parse(p->payload, p->plen, &L.peer)) {
            L.peer_valid = 1;
            describe_syn("of the phone", &L.peer);
            if (L.ctl_sid < 0) L.ctl_sid = cw_syn_control(&L.peer);
        }
        L.rx_seq = p->seq;
        L.rx_seq_valid = 1;
        cw_asm_reset(&L.rx_asm);
        return;
    }
    if (!p->plen) return;
    if (L.rx_seq_valid && !cw_seq_ahead(L.rx_seq, p->seq)) {
        L.rx_retx++;
        return;
    }
    if (L.rx_seq_valid && (uint8_t)(p->seq - L.rx_seq) != 1) {
        L.rx_gaps++;
        cw_asm_reset(&L.rx_asm);
    }
    L.rx_seq = p->seq;
    L.rx_seq_valid = 1;
    if (L.ctl_sid >= 0 ? p->sid != L.ctl_sid : !(p->plen >= 6 && p->payload[0] == 0x40 && p->payload[1] == 0x40)) return;
    L.cur_rx_seq = p->seq;
    L.cur_rx_sid = p->sid;
    cw_asm_feed(&L.rx_asm, p->payload, p->plen, rx_msg_cb, ctx);
}

static int own_nme_recv(void *self, void *array) {
    static const uint8_t start_seq[6] = { 0xFF, 0x55, 0x02, 0x00, 0xEE, 0x10 };
    nme_array_t *a = (nme_array_t *)array;
    int mode = mode_now(), rc;
    uint8_t *data;
    uint32_t len;

    if (!real_nme_recv) {
        pthread_mutex_lock(&g_lock);
        if (!real_nme_recv) real_nme_recv = (fn_nme_recv_t)find_real(SYM_NME_RECV, OWN_RECV, g_where_recv, sizeof(g_where_recv), 1);
        pthread_mutex_unlock(&g_lock);
        if (!real_nme_recv) {
            unresolved("NmeTransport::Recv");
            return -1;
        }
        plog("NmeTransport::Recv is called through this library; the real one is in %s", g_where_recv);
    }
    rc = real_nme_recv(self, array);
    if (mode == MODE_OFF || !a) return rc;
    REPORTER();
    if (L.rx_self && self != L.rx_self && self != L.self) return rc;   /* another transport */

    data = a->data;
    len = a->len;
    if (!data || !len || len > CW_STREAM_MAX) return rc;
    if (!readable(data, len)) {
        if (L.rx_badptr++ < 3) plog("link: Recv handed back an array whose first two words are not {readable data, length} (%p, %u): not read", (void *)data, (unsigned)len);
        return rc;
    }
    pthread_mutex_lock(&g_lock);
    if (self == L.self && L.rx_self != self) {
        /* the object the link packets go out through: its Recv is the link's, whatever was taken before */
        L.rx_self = self;
        cw_stream_reset(&L.rx_stream);
        plog("link: incoming bytes of the iAP2 link come through NmeTransport %p (Recv returned %d for %u bytes)", self, rc, (unsigned)len);
    } else if (!L.rx_self) {
        /* another object than the sending one (or nothing sent yet): taken only if the bytes are the
         * start sequence or begin with a whole link packet, both checksums right */
        cw_pkt_t pk;
        if ((len >= 6 && !memcmp(data, start_seq, 6)) || cw_pkt_parse(data, len, &pk) > 0) {
            L.rx_self = self;
            cw_stream_reset(&L.rx_stream);
            plog("link: incoming bytes of the iAP2 link come through NmeTransport %p, not the object that sends (%p)", self, L.self);
        }
    }
    if (self == L.rx_self) {
        L.rx_calls++;
        L.rx_bytes += len;
        cw_stream_feed(&L.rx_stream, data, len, rx_pkt_cb, &mode);
    }
    pthread_mutex_unlock(&g_lock);
    return rc;
}

/* ----------------------------------------------------------------- report */

static const char *const PROBE_SYMS[] = {
    "CinemoCreateIAP", "ICinemoIAP_SendIAP2", "ICinemoIAP_AddRef", "CinemoCreateMetapool",
    "_ZN14NmeIAP2Message6DecodeEPKhi", "_ZNK14NmeIAP2Message6EncodeER8NmeArrayIhE",
};
static const char *const PROBE_NAMES[] = {
    "CinemoCreateIAP", "ICinemoIAP_SendIAP2", "ICinemoIAP_AddRef", "CinemoCreateMetapool",
    "NmeIAP2Message::Decode", "NmeIAP2Message::Encode",
};

static size_t add(char *out, size_t cap, size_t w, const char *fmt, ...) {
    va_list ap;
    int n;
    if (w >= cap) return w;
    va_start(ap, fmt);
    n = vsnprintf(out + w, cap - w, fmt, ap);
    va_end(ap);
    if (n < 0) return w;
    return w + (size_t)n >= cap ? cap - 1 : w + (size_t)n;
}

/* Which devices under /dev dio_manager holds open whose path names USB or Cinemo. */
static size_t add_fds(char *out, size_t cap, size_t w) {
#ifdef __QNXNTO__
    int fd, found = 0;
    for (fd = 0; fd < 400; fd++) {
        char path[160];
        struct _fdinfo info;
        path[0] = 0;
        if (iofdinfo(fd, _FDINFO_FLAG_LOCALPATH, &info, path, sizeof(path)) < 0 || !path[0]) continue;
        path[sizeof(path) - 1] = 0;
        if (strncmp(path, "/dev/", 5)) continue;       /* a device, never a file with a name of its own */
        if (!strstr(path, "otg") && !strstr(path, "cinemo") && !strstr(path, "usb") && !strstr(path, "ffs")) continue;
        w = add(out, cap, w, "%s%s", found++ ? ", " : "", path);
    }
    if (!found) w = add(out, cap, w, "none");
#else
    w = add(out, cap, w, "not looked at on this system");
#endif
    return w;
}

/* Where the symbols are, which Cinemo libraries are loaded, which devices are open: asked of the
 * loader and the kernel, so only the first three times and once more for each new link. */
static void facts(char *out, size_t cap) {
    size_t w = 0, i;
    char wh[96];
    w = add(out, cap, w, "  symbols:");
    for (i = 0; i < sizeof(PROBE_SYMS) / sizeof(PROBE_SYMS[0]); i++) {
        void *p = dlsym(RTLD_DEFAULT, PROBE_SYMS[i]);
        where(p, wh, sizeof(wh));
        w = add(out, cap, w, " %s=%s;", PROBE_NAMES[i], wh);
    }
    /* the five this library takes over: who has them behind ours (asked now, also if never called) */
    find_real(SYM_NME_SEND, OWN_SEND, wh, sizeof(wh), 0);
    w = add(out, cap, w, "\n  behind ours: NmeTransport::Send=%s;", wh);
    find_real(SYM_NME_RECV, OWN_RECV, wh, sizeof(wh), 0);
    w = add(out, cap, w, " NmeTransport::Recv=%s;", wh);
    where(dlsym(RTLD_NEXT, SYM_DEPLOY), wh, sizeof(wh));
    w = add(out, cap, w, " deployMessage=%s;", wh);
    where(dlsym(RTLD_NEXT, SYM_SEND2S), wh, sizeof(wh));
    w = add(out, cap, w, " sendToSession=%s;", wh);
    where(dlsym(RTLD_NEXT, SYM_IDPROC), wh, sizeof(wh));
    w = add(out, cap, w, " Ident::process=%s;", wh);
    w = add(out, cap, w, "\n  libraries loaded:");
#ifdef RTLD_NOLOAD
    for (i = 0; i < NME_LIB_COUNT; i += 2) {
        void *h = dlopen(NME_LIBS[i], RTLD_NOLOAD | RTLD_LAZY), *h2 = h ? NULL : dlopen(NME_LIBS[i + 1], RTLD_NOLOAD | RTLD_LAZY);
        w = add(out, cap, w, " %s=%s;", NME_LIBS[i], h || h2 ? "yes" : "no");
        if (h) dlclose(h);
        if (h2) dlclose(h2);
    }
#endif
    w = add(out, cap, w, "\n  devices open with usb/otg/cinemo in the path: ");
    w = add_fds(out, cap, w);
}

/* The facts of this dio_manager run in a few lines; key gets the part that is no counter. */
static size_t summary(char *out, size_t cap, char *key, size_t keycap) {
    static char fixed[2048];
    static unsigned runs, links = ~0u;
    size_t w = 0;
    if (runs < 3 || links != L.links) {
        runs++;
        links = L.links;
        facts(fixed, sizeof(fixed));
    }
    w = add(out, cap, w, "pid %d, %s%s\n%s", (int)getpid(), g_mode == MODE_BRIDGE ? "bridge" : "measurement",
            access(OFF_FLAG_TMP, F_OK) == 0 ? ", switched off by " OFF_FLAG_TMP : "", fixed);
    pthread_mutex_lock(&g_lock);        /* from here on only what is in memory */
    w = add(out, cap, w, "\n  Cinemo path (cable): Send %s, Recv %s; link packets out %lu in %lu, links %u, "
            "sends %lu (several packets %lu, not whole packets %lu, no link packet %lu), start sequences %lu, retransmissions out %lu in %lu, "
            "Recv calls %lu (%lu bytes, array not readable %lu, dropped bytes %lu), messages out %lu in %lu, spanning packets %lu, "
            "Send returned the length %lu times, zero %lu, other %lu, filled *sent with the length %lu times\n",
            real_nme_send ? "called through this library" : "NEVER called through this library",
            real_nme_recv ? "called through this library" : "NEVER called through this library", L.tx_pkts, L.rx_pkts, L.links, L.tx_sends, L.tx_multi, L.tx_odd, L.tx_other, L.tx_start, L.tx_retx,
            L.rx_retx, L.rx_calls, L.rx_bytes, L.rx_badptr, L.rx_stream.dropped, L.tx_msgs, L.rx_msgs, L.tx_span,
            g_ret_is_len, g_ret_is_zero, g_ret_other, g_sent_is_len);
    w = add(out, cap, w, "  libesoiap2 path (wireless): deployMessage %lu, sendToSession %lu, Ident::process %lu calls reached the library%s\n",
            T.deploy, T.send2s, T.idproc, T.fake_outside ? " (a hook used the wired session's pointer there)" : "");
    if (L.own_valid || L.peer_valid) {
        w = add(out, cap, w, "  link: control session %d%s, car takes packets of %u bytes, phone of %u\n", L.ctl_sid, L.ctl_assumed ? " (assumed)" : "",
                L.own_valid ? L.own.max_len : 0, L.peer_valid ? L.peer.max_len : 0);
    }
    if (L.ident_out) {
        w = add(out, cap, w, "  Identify on the cable: %u sent, the last %u bytes, answer %s\n    sent list: %s\n    received list: %s\n    params: %s\n",
                L.ident_out, L.ident_len, L.ident_answer == 1 ? "ACCEPTED" : L.ident_answer == 2 ? "REJECTED" : "none yet",
                L.ident_sent, L.ident_recv, L.ident_params);
    } else {
        w = add(out, cap, w, "  Identify on the cable: none seen\n");
    }
    if (g_mode == MODE_BRIDGE) {
        w = add(out, cap, w, "  bridge: %s; Identify %s; messages to the hooks out %lu in %lu, packets rewritten %lu, messages added by hooks %lu (%s), "
                "left as Cinemo built them %lu, retransmissions served %lu%s\n",
                g_no_hooks ? "no hook loaded" : L.bridged ? "on for this link" : "not on for this link",
                L.ident_extended ? "went out as the hooks made it" : "as Cinemo built it", L.br_out, L.br_in, L.br_rewritten, L.br_extra,
                L.extra_ids[0] ? L.extra_ids : "none", L.br_fallback, L.br_retx_served,
                access(REJECT_FLAG, F_OK) == 0 ? "; " REJECT_FLAG " is there" : "");
        if (L.ident_extended) {
            w = add(out, cap, w, "    extended Identify %u bytes\n    sent list: %s\n    received list: %s\n", L.ident_new_len, L.ident_sent_new, L.ident_recv_new);
        }
    }
    if (key) {
        snprintf(key, keycap, "%s|%s|%s|%u|%u|%d|%d|%d|%d|%d|%d|%d|%d|%d", fixed, g_where_send, g_where_recv, L.links, L.ident_out,
                 L.ident_answer, L.ident_extended, L.bridged, L.tx_pkts > 0, L.rx_pkts > 0, T.deploy > 0, T.send2s > 0,
                 L.br_extra > 0, access(REJECT_FLAG, F_OK) == 0);
    }
    pthread_mutex_unlock(&g_lock);
    return w;
}

/* A block for the card's log when a fact changed, and every ten minutes for the counters. */
static void write_summary(const char *why) {
    static char text[6144], key[2560], last[2560];
    static long long last_ms;
    struct stat st;
    struct timespec ts;
    long long t = now_ms();
    FILE *f;
    summary(text, sizeof(text), key, sizeof(key));
    if (!strcmp(key, last) && last_ms && t - last_ms < 600000) return;
    strcpy(last, key);
    last_ms = t;
    plog("summary (%s):\n%s", why, text);
    if (stat(SUMMARY_PATH, &st) == 0 && st.st_size > SUMMARY_LIMIT) {
        unlink(SUMMARY_PATH ".old");
        if (rename(SUMMARY_PATH, SUMMARY_PATH ".old") != 0) unlink(SUMMARY_PATH);
    }
    f = fopen(SUMMARY_PATH, "a");
    if (!f) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(f, "carplay_wired %ld s after start of the unit (%s): %s", (long)ts.tv_sec, why, text);
    fclose(f);
}

static void *reporter(void *arg) {
    static const unsigned at[] = { 5, 15, 40 };
    unsigned i;
    (void)arg;
    for (i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
        sleep(at[i]);
        write_summary(i == 0 ? "5 s" : i == 1 ? "20 s" : "60 s");
    }
    for (;;) {
        sleep(60);
        write_summary("later");
    }
    return NULL;
}

__attribute__((constructor)) static void carplay_wired_init(void) {
    pthread_once(&g_once, init_once);       /* the mode and one log line; no thread, see REPORTER */
}

static void reporter_start(void) {
    sigset_t all, old;
    pthread_attr_t attr;
    pthread_t t;
    if (g_mode == MODE_OFF) return;
    /* the thread must not take a signal meant for dio_manager's own threads */
    sigfillset(&all);
    pthread_sigmask(SIG_BLOCK, &all, &old);
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &attr, reporter, NULL) != 0) plog("no thread for the summary: %s", strerror(errno));
    pthread_attr_destroy(&attr);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
}

#ifdef CW_TEST
/* for the host test: the summary now, without waiting for the thread */
EXPORT size_t carplay_wired_test_summary(char *out, size_t cap);
size_t carplay_wired_test_summary(char *out, size_t cap) {
    return summary(out, cap, NULL, 0);
}
#endif
