/* Stand-in for libesoiap2's three functions: counts and keeps the last call. */
#include <stdint.h>
typedef struct { const void *vt; const uint8_t *begin, *end; void *pad; } view_t;
unsigned eso_deploy, eso_send2s, eso_idproc; void *eso_last_self; unsigned eso_last_id;
int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) {
    const view_t *v = (const view_t *)view;
    eso_deploy++; eso_last_self = self; eso_last_id = (unsigned)((v->begin[4] << 8) | v->begin[5]);
    return 1;
}
int _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE(void *self, const void *view) { (void)self; (void)view; eso_send2s++; return 0; }
int _ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE(void *self, const void *view) { (void)self; (void)view; eso_idproc++; return 0; }
