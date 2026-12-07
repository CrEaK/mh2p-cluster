/*
 * carplay_phone - the iPhone's recents and favorites for the Audi cockpit
 * (CarPlay telephony, stage 4). LD_PRELOAD into dio_manager next to
 * altscreen.so and, with carplay_turns, fifthBro's dio_cluster.so.
 * Built by src/carplay_phone/build.sh, installed by the ModKit installer with
 * carplay_phone=1 in settings.txt (the default on Audi P2711/P2873) and the
 * CarPlay map.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 * The iAP2 messages, the trigger (after the head unit's StartCallStateUpdates)
 * and the merge rule follow luka-dev/mib2q-carplay-rgi hook/telephony
 * (GPL-3.0, Copyright (c) 2026 LuKa); see cp_lists.h.
 *
 * Why. The cockpit's call list is empty under CarPlay: Audi fills it from the
 * Bluetooth phone book only. The iPhone hands its recents and favorites out over
 * iAP2 (StartListUpdates 0x4170 -> ListUpdate 0x4171), which Audi's dio_manager
 * never asks for.
 *
 * What it does, all through libesoiap2's exported functions (P2711 and P2873,
 * both called through the PLT, so LD_PRELOAD takes them over):
 *   CIAP2ControlSession::deployMessage (outgoing)
 *     Identify 0x1D01   -> 0x4170 added to the "sent" list 0x0006 and 0x4171 to
 *                          the "received" list 0x0007, in place (iOS rejects a
 *                          second 0x0006/0x0007); a hook behind this one (the
 *                          turn hook) can extend the same lists further
 *     0x4154 from Audi  -> once per Identify cycle, after Audi's message:
 *                          StartListUpdates, built in a buffer and handed to
 *                          the next deployMessage through a library-made
 *                          CIAP2ControlSessionMessageView (never a raw packet)
 *   CIAP2Link::sendToSession (incoming, every link packet)
 *     0x1D02 / 0x1D03   -> Identify accepted / rejected; a rejection of our
 *                          extension writes /tmp/carplay_phone_off, so the next
 *                          Identify goes out unchanged until the next restart
 *     0x4171            -> merged into the lists, written to /tmp/carplay_lists
 *                          in one write for the Audi JAR (/tmp is
 *                          /dev/shmem on the MH2p, where rename() fails:
 *                          A6, tel12, 02.12.2026); the JAR takes only a file
 *                          that ends in its "end" line with matching counts
 *   Every message is passed on unchanged; dio_manager drops 0x4171, it has no
 *   module for it.
 *
 * Mute (tel18). The cockpit's "Mikrofon stumm" did nothing for a CarPlay call:
 * Audi mutes a Bluetooth phone only, and its CarPlay interface has no mute. iOS
 * mutes the frontmost call on MuteStatusUpdate 0x4160 (param 0, luka-dev).
 *   Identify            -> 0x4160 added to the "sent" list as well
 *   0x4157 from Audi    -> MuteStatus (param 9) added to the properties asked for,
 *                          unless Audi asks for it; libesoiap2 reads every
 *                          CommunicationsUpdate param by id
 *                          (processCommunicationsUpdate, P2711 @0x3a958), so the
 *                          extra one in the answers is its own business
 *   0x4158 from the phone -> its MuteStatus goes to /tmp/carplay_phone_state
 *   /tmp/carplay_phone_cmd, written by the Audi JAR when the cockpit's mute entry
 *     is pressed -> MuteStatusUpdate. It is sent only from inside deployMessage,
 *     right after a message of Audi's own (the next one after the JAR wrote the
 *     file): libesoiap2's send path takes no lock (deployMessage -> IIAP2Session::
 *     deploy -> CIAP2Link::deployPacket -> CIAP2LinkPacketDeployer::deployPacket /
 *     finalDeploy: sequence numbers and the list of unacknowledged packets, no
 *     mutex; its timers are "synchronized" to one active object), so a thread of
 *     our own must never send. A command older than CMD_MAX_AGE_S is dropped.
 *   A rejected Identify that carried our 0x4160 writes /tmp/carplay_phone_nomute
 *   first: the next Identify announces the lists only, as tel12 to tel17 did.
 *   Mute alone off: cluster/carplay_phone_nomute.
 *
 * Layouts read in libesoiap2 (P2711 @0x325d0 / P2873 @0x34e78 and the accessors):
 *   CIAP2ControlSessionMessageView: [0] vtable, [1] begin, [2] end; begin is the
 *     message start 40 40 len_hi len_lo id_hi id_lo (length() reads begin[2..3]).
 *   CIAP2PacketView: [0] vtable, [1] begin, [2] end; begin is the link packet,
 *     sessionId() = begin[7], payloadBegin() = begin + 9, payloadEnd() = end - 1.
 *
 * Off: cluster/carplay_phone_off or /tmp/carplay_phone_off, and in any process
 * other than dio_manager. Log: /tmp/carplay_phone.log (RAM; never /mnt/ota, whose
 * writes stalled for 15 s after boot on the A6, and these hooks run on
 * dio_manager's iAP2 threads), only while cluster/carplay_phone_log exists
 * (carplay_phone_log=1 in settings.txt, or diag.txt); looked at once per
 * dio_manager start. The log has message ids and counts, never names or numbers.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cp_lists.h"

#define OFF_FLAG      "/mnt/app/eso/bin/apps/cluster/carplay_phone_off"
#define OFF_FLAG_TMP  "/tmp/carplay_phone_off"
#define LOG_PATH      "/tmp/carplay_phone.log"
#define LOG_FLAG      "/mnt/app/eso/bin/apps/cluster/carplay_phone_log"
#define LOG_LIMIT     (256 * 1024)
#define LISTS_PATH    "/tmp/carplay_lists"
#define LISTS_TMP     "/tmp/carplay_lists.tmp"   /* tel12 only; removed at load */
#define NOMUTE_FLAG     "/mnt/app/eso/bin/apps/cluster/carplay_phone_nomute"
#define NOMUTE_FLAG_TMP "/tmp/carplay_phone_nomute"
#define CMD_PATH      "/tmp/carplay_phone_cmd"     /* written by the Audi JAR */
#define STATE_PATH    "/tmp/carplay_phone_state"   /* read by the Audi JAR */
/* A command waits for Audi's next outgoing message; older than this it is not sent any more
 * (the JAR gives up after 3 s and shows the old state again). Whole seconds: the file's mtime. */
#define CMD_MAX_AGE_S   4
#define STAT_MS         60000

#define SYM_DEPLOY  "_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE"
#define SYM_SEND    "_ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE"
#define SYM_MVCTOR  "_ZN4iap230CIAP2ControlSessionMessageViewC1ESt22_Vector_const_iteratorISt11_Vector_valISt13_Simple_typesIhEEES6_"

/* Lists asked for. With 12 the iPhone sent 12 recents, fewer than the Bluetooth call list has
 * (A6, tel15); luka-dev reads a cap of 12 for CarPlay accessories in iOS (50 otherwise). Asking for
 * 50 shows whether it is the request or iOS that limits; iOS clamps the value itself. */
#define RECENTS_MAX     CP_LIST_MAX
#define FAVORITES_MAX   CP_LIST_MAX
/* Without Audi's 0x4154 the request goes out with the first message this long after acceptance. */
#define FALLBACK_MS     5000
#define ASM_MAX         16384

typedef int (*fn_deploy_t)(void *self, const void *view);
typedef int (*fn_send_t)(void *self, const void *packet_view);
typedef void (*fn_mvctor_t)(void *self, const uint8_t *begin, const uint8_t *end);

static fn_deploy_t next_deploy;
static fn_send_t next_send;
static fn_mvctor_t mv_ctor;
static pthread_once_t g_resolve_once = PTHREAD_ONCE_INIT;
static int g_in_dio = -1;

static pthread_mutex_t g_log_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_log_on = -1;   /* -1: LOG_FLAG not looked at yet */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

/* state of the current Identify cycle, under g_lock */
static struct {
    unsigned cycle;         /* outgoing Identify count */
    int announced;          /* this cycle's Identify carries 0x4170 and 0x4171 */
    int added_by_us;        /* ... because we added them */
    int accepted;
    long long accepted_ms;
    int requested;          /* StartListUpdates sent this cycle */
    unsigned updates;       /* ListUpdates this cycle */
    int mute_announced;     /* this cycle's Identify carries 0x4160 */
    int mute_added_by_us;
    unsigned sent_seq;      /* last mute command sent this cycle, 0: none */
    int sent_value;
    unsigned reports;       /* CommunicationsUpdates with MuteStatus this cycle */
    int reported;           /* the last of them, -1: none */
    int comm_logged;
    cp_lists_t lists;
    uint8_t seen_out[8192], seen_in[8192];  /* message ids logged this cycle */
} S;

static uint8_t *g_ident_buf;        /* the extended Identify of the current cycle */

/* commands, deployMessage's thread only */
static unsigned g_cmd_handled;      /* seq and time of the last command sent, withdrawn or dropped */
static unsigned long long g_cmd_handled_time;   /* (the JAR counts from 1 again when the HMI restarts) */
static int g_cmd_any;
static long long g_stat_ms;
static unsigned g_stat_out, g_stat_loc;

/* incoming reassembly (a message longer than one link packet), link thread only */
static uint8_t g_asm[ASM_MAX];
static size_t g_asm_have, g_asm_want;
static int g_asm_sid = -1;

/* ------------------------------------------------------------------ util */

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void plog(const char *fmt, ...) {
    struct stat st;
    va_list ap;
    FILE *f;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);    /* no 64-bit division: no __aeabi_ldivmod */
    pthread_mutex_lock(&g_log_lock);
    if (g_log_on < 0) g_log_on = access(LOG_FLAG, F_OK) == 0;
    if (!g_log_on) {
        pthread_mutex_unlock(&g_log_lock);
        return;
    }
    if (stat(LOG_PATH, &st) == 0 && st.st_size > LOG_LIMIT) {
        unlink(LOG_PATH ".old");
        if (rename(LOG_PATH, LOG_PATH ".old") != 0) unlink(LOG_PATH);   /* /dev/shmem: start anew */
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

static void resolve(void) {
    char exe[256];
    int fd;
    ssize_t n;
    next_deploy = (fn_deploy_t)dlsym(RTLD_NEXT, SYM_DEPLOY);
    next_send = (fn_send_t)dlsym(RTLD_NEXT, SYM_SEND);
    mv_ctor = (fn_mvctor_t)dlsym(RTLD_DEFAULT, SYM_MVCTOR);
    g_in_dio = 0;
    fd = open("/proc/self/exefile", O_RDONLY);
    if (fd >= 0) {
        n = read(fd, exe, sizeof(exe) - 1);
        close(fd);
        if (n > 0) {
            exe[n] = 0;
            g_in_dio = strstr(exe, "dio_manager") != NULL;
        }
    }
    plog("resolved: deployMessage %s, sendToSession %s, MessageView ctor %s, process %s",
         next_deploy ? "ok" : "MISSING", next_send ? "ok" : "MISSING", mv_ctor ? "ok" : "MISSING",
         g_in_dio == 1 ? "dio_manager" : "not dio_manager (hooks pass through)");
}

/* Hooks work only in dio_manager, with every symbol found and no off flag. The
 * flags are looked at once a second at most: sendToSession sees every packet. */
static volatile long long g_off_checked_ms = -1000000;
static volatile int g_off;

static int is_on(void) {
    long long t;
    pthread_once(&g_resolve_once, resolve);
    if (g_in_dio != 1 || !next_deploy || !next_send || !mv_ctor) return 0;
    t = now_ms();
    if (t - g_off_checked_ms >= 1000) {
        g_off = access(OFF_FLAG, F_OK) == 0 || access(OFF_FLAG_TMP, F_OK) == 0;
        g_off_checked_ms = t;
    }
    return !g_off;
}

/* After writing OFF_FLAG_TMP: off at once, not a second later. */
static void force_recheck(void) {
    g_off_checked_ms = -1000000;
}

/* First time this cycle a message id goes this way: log it. Caller holds g_lock. */
static int first_seen(uint8_t *bits, uint16_t id) {
    uint8_t m = (uint8_t)(1u << (id & 7));
    if (bits[id >> 3] & m) return 0;
    bits[id >> 3] |= m;
    return 1;
}

static void write_lists(const cp_lists_t *l, unsigned cycle) {
    static char buf[2 * CP_LIST_MAX * (3 * CP_TEXT_MAX + 64) + 128];
    static int warned;
    size_t n = cp_format_lists(l, cycle, buf, sizeof(buf));
    ssize_t w;
    int fd;
    if (!n) {
        plog("lists: file text does not fit, not written");
        return;
    }
    /* Straight into the file, in one write: /tmp is /dev/shmem, which has no rename(). A reader
     * catching it half-written sees a prefix without the "end" line and waits for the next read. */
    fd = open(LISTS_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        if (!warned++) plog("lists: cannot open %s: %s", LISTS_PATH, strerror(errno));
        return;
    }
    w = write(fd, buf, n);
    if (w != (ssize_t)n && !warned++) {
        plog("lists: wrote %ld of %u bytes: %s", (long)w, (unsigned)n, strerror(errno));
    }
    close(fd);
}

static size_t have_count(const cp_list_t *l) {
    size_t i, c = 0;
    for (i = 0; i < l->n && i < CP_LIST_MAX; i++) c += l->have[i];
    return c;
}

/* The state for the Audi JAR, in one write (see write_lists). Caller holds g_lock. */
static void write_state(void) {
    static int warned;
    char buf[128];
    size_t n = cp_format_state(S.cycle, S.mute_announced && S.accepted, S.sent_seq, S.sent_value, S.reports,
                               S.reported, buf, sizeof(buf));
    int fd;
    if (!n) return;
    fd = open(STATE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        if (!warned++) plog("state: cannot open %s: %s", STATE_PATH, strerror(errno));
        return;
    }
    if (write(fd, buf, n) != (ssize_t)n && !warned++) plog("state: short write: %s", strerror(errno));
    close(fd);
}

static int mute_switched_off(void) {
    return access(NOMUTE_FLAG, F_OK) == 0 || access(NOMUTE_FLAG_TMP, F_OK) == 0;
}

/* ------------------------------------------------------- outgoing messages */

/* Hands our own message to the library as send_start_lists does. msg must be static. */
static int deploy_own(void *session, const uint8_t *msg, size_t m, int *ret) {
    uint32_t view[4];
    memset(view, 0, sizeof(view));
    mv_ctor(view, msg, msg + m);
    if ((const uint8_t *)view[1] != msg || (const uint8_t *)view[2] != msg + m) return 0;
    *ret = next_deploy(session, view);
    return 1;
}

/*
 * The JAR's command file, looked at after each of Audi's outgoing messages while mute is
 * announced and accepted. `after` is that message's id (for the log).
 */
static void run_commands(void *session, uint16_t after) {
    static uint8_t msg[16];
    char text[160];
    struct stat st;
    cp_command_t c;
    ssize_t n;
    long age;
    int fd, r = 0;
    size_t m;

    fd = open(CMD_PATH, O_RDONLY);
    if (fd < 0) return;
    n = read(fd, text, sizeof(text));
    if (fstat(fd, &st) != 0) st.st_mtime = 0;
    close(fd);
    if (n <= 0 || !cp_parse_command(text, (size_t)n, &c)) return;    /* empty or caught half-written */
    if (g_cmd_any && c.seq == g_cmd_handled && c.time_ms == g_cmd_handled_time) return;
    g_cmd_any = 1;
    g_cmd_handled = c.seq;
    g_cmd_handled_time = c.time_ms;
    age = (long)(time(NULL) - st.st_mtime);
    if (c.mute < 0) {
        plog("command %u: withdrawn by the jar, nothing sent", c.seq);
        return;
    }
    if (age < 0 || age > CMD_MAX_AGE_S) {
        plog("command %u (mute %s): %ld s old, not sent any more", c.seq, c.mute ? "on" : "off", age);
        return;
    }
    m = cp_build_mute(msg, sizeof(msg), c.mute);
    if (!m || !deploy_own(session, msg, m, &r)) {
        plog("command %u: MuteStatusUpdate not built or MessageView layout not as expected, not sent", c.seq);
        return;
    }
    pthread_mutex_lock(&g_lock);
    S.sent_seq = c.seq;
    S.sent_value = c.mute;
    write_state();
    pthread_mutex_unlock(&g_lock);
    plog("MuteStatusUpdate %s sent (command %u, file %ld s old, after out 0x%04x), deployMessage returned %d",
         c.mute ? "on" : "off", c.seq, age, after, r);
}

/* How often Audi sends: every command waits for the next of these. */
static void count_out(uint16_t id) {
    long long t = now_ms();
    if (!g_stat_ms) g_stat_ms = t;
    g_stat_out++;
    if (id == 0xFFFB) g_stat_loc++;
    if (t - g_stat_ms >= STAT_MS) {
        /* long before dividing, so the library keeps importing plain libc functions only */
        plog("out messages in the last %ld s: %u (0xfffb location: %u)", (long)(t - g_stat_ms) / 1000, g_stat_out, g_stat_loc);
        g_stat_ms = t;
        g_stat_out = g_stat_loc = 0;
    }
}

static int send_start_lists(void *session) {
    static uint8_t params[256], msg[300];   /* static: lives on whatever the library does with it */
    uint32_t view[4];                       /* 12 bytes used; the library's own layout via its ctor */
    size_t n = cp_build_start_lists(params, sizeof(params), RECENTS_MAX, FAVORITES_MAX), m;
    int r;
    if (!n || !(m = cp_build_message(msg, sizeof(msg), CP_MSG_START_LISTS, params, n))) {
        plog("StartListUpdates: build failed");
        return 0;
    }
    memset(view, 0, sizeof(view));
    mv_ctor(view, msg, msg + m);
    if ((const uint8_t *)view[1] != msg || (const uint8_t *)view[2] != msg + m) {
        plog("StartListUpdates: MessageView layout not as expected, not sent");
        return 0;
    }
    r = next_deploy(session, view);
    plog("StartListUpdates sent (%u bytes, recents max %d, favorites max %d), deployMessage returned %d",
         (unsigned)m, RECENTS_MAX, FAVORITES_MAX, r);
    return 1;
}

/* Identify: extend into g_ident_buf. Returns the buffer and its length, or NULL to send Audi's. */
static uint8_t *extend_identify(const uint8_t *b, size_t len, size_t *out_len) {
    char desc[512], sent[512], recv[512];
    uint8_t *buf;
    size_t n, n2 = 0;
    int added = 0, added2 = 0, announced;
    cp_describe_params(b + 6, len - 6, desc, sizeof(desc));
    cp_describe_msgid_list(b + 6, len - 6, CP_IDENT_SENT, sent, sizeof(sent));
    cp_describe_msgid_list(b + 6, len - 6, CP_IDENT_RECEIVED, recv, sizeof(recv));
    plog("Identify (%u bytes): params %s", (unsigned)len, desc);
    plog("Identify sent list: %s", sent);
    plog("Identify received list: %s", recv);
    buf = (uint8_t *)malloc(len + 16);
    n = buf ? cp_extend_identify(b, len, CP_MSG_START_LISTS, CP_MSG_LIST_UPDATE, buf, len + 16, &added) : 0;
    announced = n > 0;
    if (n) {
        /* mute: 0x4160 into the same "sent" list (0x4171 is there by now, nothing more is received) */
        if (mute_switched_off()) {
            plog("mute switched off (%s or %s): 0x4160 not announced", NOMUTE_FLAG, NOMUTE_FLAG_TMP);
        } else {
            uint8_t *buf2 = (uint8_t *)malloc(n + 8);
            n2 = buf2 ? cp_extend_identify(buf, n, CP_MSG_MUTE_STATUS, CP_MSG_LIST_UPDATE, buf2, n + 8, &added2) : 0;
            if (n2) {
                free(buf);
                buf = buf2;
                n = n2;
            } else {
                free(buf2);
            }
        }
    }
    pthread_mutex_lock(&g_lock);
    S.announced = announced;
    S.added_by_us = announced && added > 0;
    S.mute_announced = n2 > 0;
    S.mute_added_by_us = n2 > 0 && added2 > 0;
    pthread_mutex_unlock(&g_lock);
    if (!n) {
        free(buf);
        plog("Identify not extended (no single 0x0006/0x0007 list or no memory): lists and mute stay off this cycle");
        return NULL;
    }
    if (!added && !added2) {
        free(buf);
        plog("Identify already announces 0x4170/0x4171%s, sent unchanged", n2 ? " and 0x4160" : "");
        return NULL;
    }
    free(g_ident_buf);          /* the previous cycle's, no longer referenced */
    g_ident_buf = buf;
    *out_len = n;
    plog("Identify extended: %u -> %u bytes (%s%s)", (unsigned)len, (unsigned)n,
         added ? "+0x4170 sent, +0x4171 received" : "0x4170/0x4171 were there",
         added2 ? ", +0x4160 sent" : n2 ? ", 0x4160 was there" : ", no 0x4160");
    return buf;
}

__attribute__((visibility("default"))) int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) {
    uint32_t *v = (uint32_t *)view;
    const uint8_t *b, *e;
    size_t len;
    uint16_t id;
    int r, send = 0, fallback = 0, mute_ready;

    if (!is_on()) return next_deploy ? next_deploy(self, view) : 0;
    b = (const uint8_t *)v[1];
    e = (const uint8_t *)v[2];
    len = (b && e > b) ? (size_t)(e - b) : 0;
    id = (len >= 6 && len <= 0xFFFF) ? cp_msgid(b, len) : 0;

    if (id == CP_MSG_IDENTIFY) {
        size_t nlen = 0;
        uint8_t *nb;
        unsigned cycle;
        pthread_mutex_lock(&g_lock);
        cycle = ++S.cycle;
        S.announced = S.added_by_us = S.accepted = S.requested = 0;
        S.updates = 0;
        S.mute_announced = S.mute_added_by_us = 0;
        S.sent_seq = 0;
        S.sent_value = -1;
        S.reports = 0;
        S.reported = -1;
        S.comm_logged = 0;
        write_state();
        memset(&S.lists, 0, sizeof(S.lists));
        memset(S.seen_out, 0, sizeof(S.seen_out));
        memset(S.seen_in, 0, sizeof(S.seen_in));
        pthread_mutex_unlock(&g_lock);
        unlink(LISTS_PATH);
        plog("--- Identify cycle %u ---", cycle);
        nb = extend_identify(b, len, &nlen);
        if (nb) {
            v[1] = (uint32_t)nb;
            v[2] = (uint32_t)(nb + nlen);
            r = next_deploy(self, view);
            v[1] = (uint32_t)b;     /* the caller's view as it was; the library has its copy */
            v[2] = (uint32_t)e;
            return r;
        }
        return next_deploy(self, view);
    }

    count_out(id);

    if (id == CP_MSG_START_COMM) {
        static uint8_t comm_buf[512];       /* this thread only; the library copies it in deployMessage */
        char desc[256];
        size_t nlen = 0;
        int added = 0, want;
        cp_describe_params(b + 6, len - 6, desc, sizeof(desc));
        pthread_mutex_lock(&g_lock);
        first_seen(S.seen_out, id);
        want = S.mute_announced;
        pthread_mutex_unlock(&g_lock);
        if (want) nlen = cp_extend_start_comm(b, len, CP_COMM_MUTE_STATUS, comm_buf, sizeof(comm_buf), &added);
        plog("out 0x4157 StartCommunicationsUpdates (%u bytes, tid %d): params %s; %s", (unsigned)len, (int)pthread_self(), desc,
             !want ? "mute not announced, sent unchanged" : !nlen ? "not well-formed or too long, sent unchanged"
             : added ? "MuteStatus (0009) added" : "asks for MuteStatus already");
        if (nlen && added) {
            v[1] = (uint32_t)comm_buf;
            v[2] = (uint32_t)(comm_buf + nlen);
            r = next_deploy(self, view);
            v[1] = (uint32_t)b;
            v[2] = (uint32_t)e;
            return r;
        }
        return next_deploy(self, view);
    }

    pthread_mutex_lock(&g_lock);
    if (id && first_seen(S.seen_out, id)) plog("out 0x%04x (first this cycle, tid %d)", id, (int)pthread_self());
    mute_ready = S.mute_announced && S.accepted;
    if (S.announced && S.accepted && !S.requested) {
        if (id == CP_MSG_START_CALL_STATE) {
            send = 1;
        } else if (now_ms() - S.accepted_ms >= FALLBACK_MS) {
            send = fallback = 1;
        }
        if (send) S.requested = 1;
    }
    pthread_mutex_unlock(&g_lock);

    r = next_deploy(self, view);
    if (send) {
        if (fallback) plog("no 0x4154 within %d ms of acceptance, asking for the lists after 0x%04x", FALLBACK_MS, id);
        if (!send_start_lists(self)) {
            pthread_mutex_lock(&g_lock);
            S.requested = 0;
            pthread_mutex_unlock(&g_lock);
        }
    }
    if (mute_ready) run_commands(self, id);
    return r;
}

/* ------------------------------------------------------- incoming messages */

static void on_list_update(const uint8_t *msg, size_t len) {
    static cp_lists_t upd;      /* link thread only; too large for its stack */
    int ok = cp_parse_list_update(msg + 6, len - 6, &upd);
    unsigned cycle, n;
    size_t rc, fc, rn, fn;
    pthread_mutex_lock(&g_lock);
    cp_merge_lists(&S.lists, &upd);
    n = ++S.updates;
    cycle = S.cycle;
    rc = have_count(&S.lists.recents);
    fc = have_count(&S.lists.favorites);
    rn = S.lists.recents.n;
    fn = S.lists.favorites.n;
    write_lists(&S.lists, cycle);
    pthread_mutex_unlock(&g_lock);
    plog("ListUpdate %u (%u bytes%s): message recents %s%u + %u entries, favorites %s%u + %u entries"
         " -> lists recents %u of %u, favorites %u of %u", n, (unsigned)len, ok ? "" : ", not parsed to its end",
         upd.recents.count_set ? "count " : "no count ", (unsigned)upd.recents.count, (unsigned)upd.recents.n,
         upd.favorites.count_set ? "count " : "no count ", (unsigned)upd.favorites.count, (unsigned)upd.favorites.n,
         (unsigned)rc, (unsigned)rn, (unsigned)fc, (unsigned)fn);
}

/* CommunicationsUpdate: the phone's MuteStatus, if this update carries it, for the JAR. */
static void on_comm_update(const uint8_t *msg, size_t len) {
    char desc[256];
    int mute = cp_comm_mute_status(msg + 6, len - 6), first;
    unsigned n = 0;
    pthread_mutex_lock(&g_lock);
    first = !S.comm_logged;
    S.comm_logged = 1;
    if (mute >= 0) {
        n = ++S.reports;
        S.reported = mute;
        write_state();
    }
    pthread_mutex_unlock(&g_lock);
    if (first) {
        cp_describe_params(msg + 6, len - 6, desc, sizeof(desc));
        plog("in  0x4158 CommunicationsUpdate (first this cycle): params %s", desc);
    }
    if (mute >= 0) plog("in  0x4158 MuteStatus %d (report %u this cycle)", mute, n);
}

static void on_message(const uint8_t *msg, size_t len) {
    uint16_t id = cp_msgid(msg, len);
    int reject_ours = 0, reject_mute = 0, announced, mute_announced;
    if (!id) return;
    pthread_mutex_lock(&g_lock);
    if (first_seen(S.seen_in, id)) plog("in  0x%04x (first this cycle, tid %d)", id, (int)pthread_self());
    if (id == CP_MSG_IDENT_ACCEPTED) {
        S.accepted = 1;
        S.accepted_ms = now_ms();
        write_state();
    } else if (id == CP_MSG_IDENT_REJECTED) {
        reject_ours = S.added_by_us;
        reject_mute = S.mute_added_by_us;
    }
    announced = S.announced;
    mute_announced = S.mute_announced;
    pthread_mutex_unlock(&g_lock);

    if (id == CP_MSG_IDENT_ACCEPTED) {
        plog("Identify accepted (lists %s, mute %s)", announced ? "announced" : "not announced",
             mute_announced ? "announced" : "not announced");
    } else if (id == CP_MSG_IDENT_REJECTED) {
        char desc[256];
        cp_describe_params(msg + 6, len - 6, desc, sizeof(desc));
        plog("Identify REJECTED, params %s", desc);
        if (reject_mute) {
            /* the lists alone were accepted in tel12 to tel17: take the newer part out first */
            int fd = open(NOMUTE_FLAG_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) close(fd);
            plog("our 0x4160 was in it: %s written, the next Identify announces the lists only until restart", NOMUTE_FLAG_TMP);
        } else if (reject_ours) {
            int fd = open(OFF_FLAG_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) close(fd);
            force_recheck();
            plog("our extension was in it: %s written, the next Identify goes out unchanged until restart", OFF_FLAG_TMP);
        }
    } else if (id == CP_MSG_LIST_UPDATE) {
        on_list_update(msg, len);
    } else if (id == CP_MSG_COMM_UPDATE) {
        on_comm_update(msg, len);
    }
}

/* One link packet's payload; reassembles a control-session message that spans packets. */
static void on_packet(const uint8_t *b, size_t size) {
    const uint8_t *p;
    size_t plen, want;
    int sid;
    if (size <= 9) return;
    sid = b[7];
    p = b + 9;
    plen = size - 10;               /* payload ends before its checksum byte */
    if (plen >= 6 && p[0] == 0x40 && p[1] == 0x40) {
        want = (size_t)((p[2] << 8) | p[3]);
        g_asm_want = 0;
        if (want < 6) return;
        if (want <= plen) {
            on_message(p, want);
        } else if (want <= ASM_MAX) {
            memcpy(g_asm, p, plen);
            g_asm_have = plen;
            g_asm_want = want;
            g_asm_sid = sid;
        }
        return;
    }
    if (g_asm_want && sid == g_asm_sid) {
        size_t take = plen < g_asm_want - g_asm_have ? plen : g_asm_want - g_asm_have;
        memcpy(g_asm + g_asm_have, p, take);
        g_asm_have += take;
        if (g_asm_have == g_asm_want) {
            g_asm_want = 0;
            on_message(g_asm, g_asm_have);
        }
    }
}

__attribute__((visibility("default"))) int _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE(void *self, const void *packet_view) {
    const uint32_t *v = (const uint32_t *)packet_view;
    if (is_on() && v) {
        const uint8_t *b = (const uint8_t *)v[1], *e = (const uint8_t *)v[2];
        if (b && e > b && (size_t)(e - b) <= 0x10000) on_packet(b, (size_t)(e - b));
    }
    return next_send ? next_send(self, packet_view) : 0;
}

/* ------------------------------------------------------------------ load */

__attribute__((constructor)) static void carplay_phone_init(void) {
    unlink(LISTS_PATH);         /* left over if dio_manager died */
    unlink(LISTS_TMP);
    unlink(STATE_PATH);
    unlink(CMD_PATH);           /* a command from before this start is not for this session */
    S.sent_value = S.reported = -1;
    plog("=== carplay_phone loaded into pid %d (off with %s or %s) ===", (int)getpid(), OFF_FLAG, OFF_FLAG_TMP);
}
