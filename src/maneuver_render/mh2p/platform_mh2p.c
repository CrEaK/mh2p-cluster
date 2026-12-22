/*
 * platform_mh2p.c - maneuver_render on the Audi MH2p (QNX 6.6, NVIDIA Tegra).
 *
 * Replaces luka-dev's platform_qnx.c (MIB2 High / Qualcomm, display manager
 * "managed" windows). On the MH2p a plain Screen window in an application
 * context is enough: the display manager picks a window up by its ID string,
 * the way the mh2p-cluster daemon binds displayable 33 (src/cluster.c), with no
 * screen_manage_window call. Which ID the cockpit shows, and where, is decided
 * by the display manager's context list (stage 2 of the turn animation plan),
 * not here.
 *
 * Settings (environment):
 *   CR_WINDOW_ID   ID string of the window. Unset or "": no window at all, the
 *                  renderer draws into an offscreen EGL pbuffer (a test: the
 *                  pictures from CMD_SCREENSHOT are the only output). An
 *                  invisible window does not work for that: the compositor never
 *                  takes its buffers back and the second eglSwapBuffers blocks
 *                  (seen on an A6, P2711, 2026-11-30).
 *   CR_VISIBLE     window only: 1 = visible (default), 0 = hidden
 *   CR_ZORDER      window only: optional z-order
 *   CR_BOX         1 = cockpit turn box (stage 2 of the turn animation): the
 *                  renderer draws into an offscreen EGL pbuffer, and
 *                  box_output.c puts each frame into Screen window CR_WINDOW_ID
 *                  (default "20") in the format of Audi's box. While no turn is
 *                  shown (after CMD_CLEAR) that window mirrors Audi's own box.
 *                  Size for the box: --size=294x265 (rows 0 to 264 of the box).
 *   CR_ARCORE      box only: path of Audi's libarcore.so
 *                  (default /mnt/app/navigation/libarcore.so)
 *   CR_BOX_WAIT    box only: seconds to wait for Audi's window before ours is
 *                  made (default 180, 0 = do not wait)
 *   CR_BOX_AS      box only: 1 = the Asian firmware's box (ALPINE's navigation,
 *                  no libarcore): window 429x322, one colour frame, ALPINE's
 *                  annotation (box_output.c); CR_ARCORE is not used
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 * Structure and EGL setup follow platform_qnx.c by LuKa (@LuKa_dev), GPL-3.0.
 */

#ifdef PLATFORM_MH2P

#include "log_stamp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include "platform.h"
#include "protocol.h"
#include "screen_min.h"
#include "box_output.h"
#include "hud_output.h"

static screen_context_t g_ctx = NULL;
static screen_window_t g_win = NULL;
static EGLDisplay g_egl_display = EGL_NO_DISPLAY;
static EGLSurface g_egl_surface = EGL_NO_SURFACE;
static EGLContext g_egl_context = EGL_NO_CONTEXT;
static int g_width = 0, g_height = 0;
static volatile int g_should_close = 0;
static char g_id[16];
static int g_offscreen = 0;
static int g_box = 0;          /* CR_BOX: output through box_output.c */
static int g_box_active = 0;   /* box: 1 = our picture, 0 = mirror Audi's box */
static unsigned char *g_box_pixels = NULL;

static void signal_handler(int sig) {
    static const char msg[] = "platform_mh2p: caught signal, closing\n";
    (void)write(STDERR_FILENO, msg, sizeof(msg) - 1);
    g_should_close = 1;
    if (sig != SIGTERM && sig != SIGINT) {
        signal(sig, SIG_DFL);
        raise(sig);
    }
}

static int set_iv(int prop, int value, const char *name) {
    int v = value;
    if (screen_set_window_property_iv(g_win, prop, &v) != 0) {
        fprintf(stderr, "platform_mh2p: set %s=%d failed errno=%d\n", name, value, errno);
        return -1;
    }
    return 0;
}

int platform_init(int width, int height) {
    const char *id = getenv("CR_WINDOW_ID");
    const char *vis_env = getenv("CR_VISIBLE");
    const char *z_env = getenv("CR_ZORDER");
    const char *box_env = getenv("CR_BOX");
    int size[2];
    int visible;

    g_width = width;
    g_height = height;
    g_id[0] = '\0';
    if (id && id[0]) {
        strncpy(g_id, id, sizeof(g_id) - 1);
        g_id[sizeof(g_id) - 1] = '\0';
    }
    visible = (vis_env && vis_env[0]) ? atoi(vis_env) : 1;
    g_box = (box_env && atoi(box_env) == 1) ? 1 : 0;
    if (g_box && !g_id[0]) strcpy(g_id, "20");
    g_offscreen = (g_id[0] && !g_box) ? 0 : 1;

    setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGTERM, signal_handler);
    signal(SIGINT, signal_handler);
    signal(SIGSEGV, signal_handler);
    signal(SIGABRT, signal_handler);

    if (g_box)
        fprintf(stderr, "%s platform_mh2p: turn box, offscreen %dx%d into window \"%s\" pid=%d\n",
                log_stamp(), width, height, g_id, getpid());
    else if (g_offscreen)
        fprintf(stderr, "%s platform_mh2p: offscreen %dx%d (no window ID) pid=%d\n",
                log_stamp(), width, height, getpid());
    else
        fprintf(stderr, "%s platform_mh2p: window %dx%d id=\"%s\" visible=%d pid=%d\n",
                log_stamp(), width, height, g_id, visible, getpid());

    /* Screen context and window first: as on the MIB2 High, the EGL driver may
     * expect a Screen connection in the process before eglGetDisplay. */
    if (screen_create_context(&g_ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        fprintf(stderr, "platform_mh2p: screen_create_context failed errno=%d\n", errno);
        return -1;
    }
    if (g_box) {
        const char *arcore = getenv("CR_ARCORE");
        const char *wait_env = getenv("CR_BOX_WAIT");
        g_box_pixels = (unsigned char *)malloc((size_t)width * height * 4);
        /* before the box: it waits for Audi's windows, and the head-up display's window of ours may have to be
         * there before Audi's (hud_output.c) */
        hud_output_init(g_ctx);
        if (!g_box_pixels
            || box_output_init(g_ctx, g_id, (arcore && arcore[0]) ? arcore
                               : "/mnt/app/navigation/libarcore.so",
                               (wait_env && wait_env[0]) ? atoi(wait_env) : 180) != 0) {
            fprintf(stderr, "platform_mh2p: turn box failed\n");
            return -1;
        }
    }
    if (!g_offscreen && screen_create_window(&g_win, g_ctx) != 0) {
        fprintf(stderr, "platform_mh2p: screen_create_window failed errno=%d\n", errno);
        return -1;
    }
    if (!g_offscreen) {
        if (g_id[0] && screen_set_window_property_cv(g_win, SCREEN_PROPERTY_ID_STRING,
                                                     (int)strlen(g_id), g_id) != 0)
            fprintf(stderr, "platform_mh2p: set ID_STRING failed errno=%d\n", errno);
        size[0] = width;
        size[1] = height;
        if (screen_set_window_property_iv(g_win, SCREEN_PROPERTY_SIZE, size) != 0
            || screen_set_window_property_iv(g_win, SCREEN_PROPERTY_BUFFER_SIZE, size) != 0) {
            fprintf(stderr, "platform_mh2p: set SIZE failed errno=%d\n", errno);
            return -1;
        }
        if (set_iv(SCREEN_PROPERTY_FORMAT, SCREEN_FORMAT_RGBA8888, "FORMAT") != 0
            || set_iv(SCREEN_PROPERTY_USAGE, SCREEN_USAGE_OPENGL_ES2, "USAGE") != 0)
            return -1;
        set_iv(SCREEN_PROPERTY_TRANSPARENCY, SCREEN_TRANSPARENCY_SOURCE_OVER, "TRANSPARENCY");
        set_iv(SCREEN_PROPERTY_VISIBLE, visible, "VISIBLE");
        if (z_env && z_env[0])
            set_iv(SCREEN_PROPERTY_ZORDER, atoi(z_env), "ZORDER");
        screen_flush_context(g_ctx, 0);
        if (screen_create_window_buffers(g_win, 2) != 0) {
            fprintf(stderr, "platform_mh2p: create_window_buffers failed errno=%d\n", errno);
            return -1;
        }
    }

    g_egl_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g_egl_display == EGL_NO_DISPLAY) {
        fprintf(stderr, "platform_mh2p: eglGetDisplay failed\n");
        return -1;
    }
    {
        EGLint major = 0, minor = 0;
        if (!eglInitialize(g_egl_display, &major, &minor)) {
            fprintf(stderr, "platform_mh2p: eglInitialize failed 0x%x\n", eglGetError());
            return -1;
        }
        fprintf(stderr, "platform_mh2p: EGL %d.%d\n", major, minor);
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    {
        EGLint cfg_attr[] = {
            EGL_SURFACE_TYPE, g_offscreen ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        EGLConfig cfg;
        EGLint n = 0;
        if (!eglChooseConfig(g_egl_display, cfg_attr, &cfg, 1, &n) || n == 0) {
            fprintf(stderr, "platform_mh2p: eglChooseConfig failed 0x%x\n", eglGetError());
            return -1;
        }
        if (g_offscreen) {
            EGLint pb_attr[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };
            g_egl_surface = eglCreatePbufferSurface(g_egl_display, cfg, pb_attr);
        } else {
            g_egl_surface = eglCreateWindowSurface(g_egl_display, cfg,
                                                   (EGLNativeWindowType)g_win, NULL);
        }
        if (g_egl_surface == EGL_NO_SURFACE) {
            fprintf(stderr, "platform_mh2p: create %s surface failed 0x%x\n",
                    g_offscreen ? "pbuffer" : "window", eglGetError());
            return -1;
        }
        g_egl_context = eglCreateContext(g_egl_display, cfg, EGL_NO_CONTEXT, ctx_attr);
        if (g_egl_context == EGL_NO_CONTEXT) {
            fprintf(stderr, "platform_mh2p: eglCreateContext failed 0x%x\n", eglGetError());
            return -1;
        }
    }
    if (!eglMakeCurrent(g_egl_display, g_egl_surface, g_egl_surface, g_egl_context)) {
        fprintf(stderr, "platform_mh2p: eglMakeCurrent failed 0x%x\n", eglGetError());
        return -1;
    }
    if (!g_offscreen) eglSwapInterval(g_egl_display, 1);
    while (eglGetError() != EGL_SUCCESS) { }

    fprintf(stderr, "platform_mh2p: EGL vendor=%s version=%s\n",
            eglQueryString(g_egl_display, EGL_VENDOR),
            eglQueryString(g_egl_display, EGL_VERSION));
    fprintf(stderr, "platform_mh2p: GL vendor=%s renderer=%s version=%s\n",
            (const char *)glGetString(GL_VENDOR),
            (const char *)glGetString(GL_RENDERER),
            (const char *)glGetString(GL_VERSION));
    return 0;
}

int platform_swap(void) {
    static unsigned failures = 0;
    if (g_offscreen) {
        /* Nothing to present on EGL; pace like a 30 Hz display would. */
        struct timespec ts = { 0, 33L * 1000000L };
        if (g_box && g_box_active) {
            glReadPixels(0, 0, g_width, g_height, GL_RGBA, GL_UNSIGNED_BYTE, g_box_pixels);
            box_output_post_picture(g_box_pixels, g_width, g_height);
            hud_output_post_picture(g_box_pixels, g_width, g_height);
        } else {
            glFinish();
            if (g_box) { box_output_mirror(); hud_output_mirror(); }
        }
        nanosleep(&ts, NULL);
        return 1;
    }
    if (eglSwapBuffers(g_egl_display, g_egl_surface) == EGL_TRUE) {
        failures = 0;
        return 1;
    }
    if (failures++ % 30u == 0)
        fprintf(stderr, "platform_mh2p: eglSwapBuffers failed 0x%x (%u)\n",
                eglGetError(), failures);
    return 0;
}

void platform_poll(void) {
    if (!g_box) return;
    if (g_box_active) box_output_poll();
    else { box_output_mirror(); hud_output_mirror(); }
}

void platform_box_set_active(int on) {
    on = on ? 1 : 0;
    if (!g_box || on == g_box_active) return;
    g_box_active = on;
    fprintf(stderr, "%s platform_mh2p: box shows %s\n", log_stamp(),
            on ? "the turn" : "Audi's box (mirror)");
    if (!on) { box_output_mirror(); hud_output_mirror(); }
}

int platform_box_mirroring(void) {
    return g_box && !g_box_active;
}

int platform_should_close(void) {
    return g_should_close;
}

void platform_shutdown(void) {
    if (g_win) {
        int hidden = 0;
        screen_set_window_property_iv(g_win, SCREEN_PROPERTY_VISIBLE, &hidden);
    }
    if (g_egl_display != EGL_NO_DISPLAY) {
        if (g_egl_context != EGL_NO_CONTEXT) glFinish();
        eglMakeCurrent(g_egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g_egl_surface != EGL_NO_SURFACE) eglDestroySurface(g_egl_display, g_egl_surface);
        if (g_egl_context != EGL_NO_CONTEXT) eglDestroyContext(g_egl_display, g_egl_context);
        g_egl_surface = EGL_NO_SURFACE;
        g_egl_context = EGL_NO_CONTEXT;
        /* No eglTerminate: the EGL display may be shared with other clients. */
    }
    if (g_win) { screen_destroy_window(g_win); g_win = NULL; }
    if (g_box) { hud_output_shutdown(); box_output_shutdown(); }
    free(g_box_pixels);
    g_box_pixels = NULL;
    if (g_ctx) { screen_destroy_context(g_ctx); g_ctx = NULL; }
    fprintf(stderr, "platform_mh2p: shutdown\n");
}

void platform_get_framebuffer_size(int *width, int *height) {
    *width = g_width;
    *height = g_height;
}

void platform_get_routing_ids(int *display_id, int *context_id, int *displayable_id) {
    if (display_id) *display_id = -1;
    if (context_id) *context_id = -1;
    if (displayable_id) *displayable_id = g_id[0] ? atoi(g_id) : -1;
}

void platform_ensure_focus(void) {
}

void platform_check_and_recover_window(void) {
}

void platform_release_displayable(void) {
}

int platform_key_tap(int key) {
    (void)key;
    return 0;
}

#endif /* PLATFORM_MH2P */
