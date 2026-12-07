/*
 * screen_min.h - the few QNX Screen calls and constants maneuver_render uses on
 * the Audi MH2p (QNX 6.6, libscreen.so.1). Written for this project instead of
 * shipping the QNX SDK header. The numbers are the Screen ABI values; the size,
 * buffer size, format and usage numbers are the same ones the mh2p-cluster
 * daemon (src/cluster.c) already uses on the car.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_SCREEN_MIN_H
#define MH2P_SCREEN_MIN_H

typedef struct _screen_context *screen_context_t;
typedef struct _screen_window *screen_window_t;
typedef struct _screen_display *screen_display_t;
typedef struct _screen_pixmap *screen_pixmap_t;
typedef struct _screen_buffer *screen_buffer_t;
typedef struct _screen_event *screen_event_t;

#define SCREEN_APPLICATION_CONTEXT       0
#define SCREEN_WINDOW_MANAGER_CONTEXT   (1 << 0)
#define SCREEN_DISPLAY_MANAGER_CONTEXT  (1 << 3)

#define SCREEN_PROPERTY_BUFFER_SIZE      5
#define SCREEN_PROPERTY_DISPLAY         11
#define SCREEN_PROPERTY_FORMAT          14
#define SCREEN_PROPERTY_ID_STRING       20
#define SCREEN_PROPERTY_OWNER_PID       31
#define SCREEN_PROPERTY_POINTER         34
#define SCREEN_PROPERTY_RENDER_BUFFERS  37
#define SCREEN_PROPERTY_POSITION        35
#define SCREEN_PROPERTY_SIZE            40
#define SCREEN_PROPERTY_SOURCE_POSITION 41
#define SCREEN_PROPERTY_SOURCE_SIZE     42
#define SCREEN_PROPERTY_STRIDE          44
#define SCREEN_PROPERTY_SWAP_INTERVAL   45
#define SCREEN_PROPERTY_TRANSPARENCY    46
#define SCREEN_PROPERTY_USAGE           48
#define SCREEN_PROPERTY_VISIBLE         51
#define SCREEN_PROPERTY_TYPE            47
#define SCREEN_PROPERTY_WINDOW          52
#define SCREEN_PROPERTY_ZORDER          54
#define SCREEN_PROPERTY_DISPLAY_COUNT   59
#define SCREEN_PROPERTY_DISPLAYS        60
#define SCREEN_PROPERTY_ID              87
#define SCREEN_PROPERTY_WINDOW_COUNT   108
#define SCREEN_PROPERTY_WINDOWS        109

#define SCREEN_EVENT_NONE                0
#define SCREEN_EVENT_CREATE              1
#define SCREEN_EVENT_PROPERTY            2
#define SCREEN_EVENT_CLOSE               3
#define SCREEN_EVENT_POST                9

#define SCREEN_FORMAT_RGBA8888           8
#define SCREEN_USAGE_READ               (1 << 1)
#define SCREEN_USAGE_WRITE              (1 << 2)
#define SCREEN_USAGE_NATIVE             (1 << 3)
#define SCREEN_USAGE_OPENGL_ES2         (1 << 5)
#define SCREEN_TRANSPARENCY_SOURCE_OVER  3

int screen_create_context(screen_context_t *pctx, int flags);
int screen_destroy_context(screen_context_t ctx);
int screen_flush_context(screen_context_t ctx, int flags);
int screen_create_window(screen_window_t *pwin, screen_context_t ctx);
int screen_create_window_buffers(screen_window_t win, int count);
int screen_destroy_window(screen_window_t win);
int screen_get_window_property_iv(screen_window_t win, int pname, int *param);
int screen_set_window_property_cv(screen_window_t win, int pname, int len, const char *param);
int screen_set_window_property_iv(screen_window_t win, int pname, const int *param);
int screen_get_window_property_cv(screen_window_t win, int pname, int len, char *param);
int screen_get_window_property_pv(screen_window_t win, int pname, void **param);
int screen_get_context_property_iv(screen_context_t ctx, int pname, int *param);
int screen_get_context_property_pv(screen_context_t ctx, int pname, void **param);
int screen_get_display_property_iv(screen_display_t disp, int pname, int *param);
int screen_create_pixmap(screen_pixmap_t *ppix, screen_context_t ctx);
int screen_create_pixmap_buffer(screen_pixmap_t pix);
int screen_destroy_pixmap(screen_pixmap_t pix);
int screen_set_pixmap_property_iv(screen_pixmap_t pix, int pname, const int *param);
int screen_get_pixmap_property_pv(screen_pixmap_t pix, int pname, void **param);
int screen_get_buffer_property_pv(screen_buffer_t buf, int pname, void **param);
int screen_get_buffer_property_iv(screen_buffer_t buf, int pname, int *param);
int screen_read_window(screen_window_t win, screen_buffer_t buf, int count, const int *rects, int flags);
int screen_create_event(screen_event_t *pev);
int screen_destroy_event(screen_event_t ev);
int screen_get_event(screen_context_t ctx, screen_event_t ev, unsigned long long timeout);
int screen_get_event_property_iv(screen_event_t ev, int pname, int *param);
int screen_get_event_property_pv(screen_event_t ev, int pname, void **param);
int screen_post_window(screen_window_t win, screen_buffer_t buf, int count, const int *dirty_rects, int flags);
int screen_read_display(screen_display_t disp, screen_buffer_t buf, int count, const int *rects, int flags);

#endif
