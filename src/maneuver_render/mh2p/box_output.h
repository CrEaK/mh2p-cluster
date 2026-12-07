/*
 * box_output.h - the renderer's output into Audi's cockpit turn box on the MH2p.
 *
 * Our Screen window "20" takes the box over for as long as the renderer runs
 * (the display manager drops Audi's window when ours appears and does not take
 * it back: stage 2d). While there is no turn to show, it mirrors Audi's own
 * window "20", read through a window manager context, annotation included, so
 * the cockpit shows Audi's box as before (stage 2e/2f). While a turn is shown,
 * it carries the renderer's picture in the shown part of the frame and our own
 * annotation from Audi's libarcore.so (loaded from the unit at run time).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_BOX_OUTPUT_H
#define MH2P_BOX_OUTPUT_H

#include "screen_min.h"

/* Waits up to wait_s seconds for Audi's window "id", then creates ours in ctx
 * (an application context) and opens the window manager context. arcore: path
 * of libarcore.so. Returns 0 or -1. */
int box_output_init(screen_context_t ctx, const char *id, const char *arcore, int wait_s);

/* Our picture (w x h RGBA, bottom-up, from glReadPixels) with our annotation. */
void box_output_post_picture(const unsigned char *rgba, int w, int h);

/* Drains the window manager events and, at most every 50 ms, copies Audi's
 * window into ours. Without Audi's window: a blank box with our annotation. */
void box_output_mirror(void);

/* Keeps the window manager queue empty (call often, also while showing ours). */
void box_output_poll(void);

/* The process Audi's box window belongs to (the navigation), or -1 while that window was never seen. */
int box_output_audi_pid(void);

void box_output_shutdown(void);

#endif
