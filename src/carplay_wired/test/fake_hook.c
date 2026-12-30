/*
 * Stand-in for the hooks in front of the bridge, with their habits:
 *   Identify: a longer copy, the view pointed at it for the call and put back (carplay_phone.so)
 *   0x4154: StartListUpdates 0x4170 sent AFTER it, with the session of this call (carplay_phone.so)
 *   0xFFFB once Identify was accepted: 0x5200 sent BEFORE it, with the FIRST session ever seen
 *     (dio_cluster.so keeps g_control_session), accepted is set in Ident::process only
 *   0x4157: one param added (carplay_phone.so, MuteStatus)
 *   incoming: ids kept; reads the packet as the hooks do (session id at 7, message at 9)
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const void *vt; const uint8_t *begin, *end; void *pad; } view_t;
typedef int (*fn_t)(void *, const void *);
#define SYM_DEPLOY "_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE"
#define SYM_SEND2S "_ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE"
#define SYM_IDPROC "_ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE"
unsigned hook_deploy, hook_in, hook_idproc, hook_in_ids[64], hook_in_sid;
int hook_accepted, hook_rg_requested, hook_no_extend;
static void *first_session;
static fn_t nd, ns, ni;
static unsigned id_of(const uint8_t *m) { return (unsigned)((m[4] << 8) | m[5]); }
static void send_own(void *session, unsigned id) {
    uint8_t m[8] = { 0x40, 0x40, 0, 8, (uint8_t)(id >> 8), (uint8_t)id, 0xAB, 0xCD };
    view_t v = { 0, m, m + 8, 0 };
    nd(session, &v);
}
int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) {
    view_t *v = (view_t *)view;
    size_t len = (size_t)(v->end - v->begin);
    unsigned id = id_of(v->begin);
    int r;
    if (!nd) nd = (fn_t)dlsym(RTLD_NEXT, SYM_DEPLOY);
    if (!first_session) first_session = self;
    hook_deploy++;
    if ((id == 0x1D01 && !hook_no_extend) || id == 0x4157) {
        static uint8_t big[4096];
        const uint8_t *b = v->begin, *e = v->end;
        memcpy(big, b, len);
        big[len] = 0; big[len + 1] = 6; big[len + 2] = 0; big[len + 3] = 0x1E; big[len + 4] = 0; big[len + 5] = 0x10;
        big[2] = (uint8_t)((len + 6) >> 8); big[3] = (uint8_t)(len + 6);
        v->begin = big; v->end = big + len + 6;
        r = nd(self, view);
        v->begin = b; v->end = e;
        if (id == 0x1D01) hook_accepted = 0;
        return r;
    }
    if (id == 0xFFFB && hook_accepted && !hook_rg_requested) {
        send_own(first_session, 0x5200);
        hook_rg_requested = 1;
    }
    r = nd(self, view);
    if (id == 0x4154) send_own(self, 0x4170);
    return r;
}
int _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE(void *self, const void *view) {
    const view_t *v = (const view_t *)view;
    if (!ns) ns = (fn_t)dlsym(RTLD_NEXT, SYM_SEND2S);
    hook_in_sid = v->begin[7];
    hook_in_ids[hook_in++ % 64] = id_of(v->begin + 9);
    return ns(self, view);
}
int _ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) {
    const view_t *v = (const view_t *)view;
    int r;
    if (!ni) ni = (fn_t)dlsym(RTLD_NEXT, SYM_IDPROC);
    hook_idproc++;
    r = ni(self, view);
    if (id_of(v->begin) == 0x1D02) { hook_accepted = 1; hook_rg_requested = 0; }
    return r;
}
