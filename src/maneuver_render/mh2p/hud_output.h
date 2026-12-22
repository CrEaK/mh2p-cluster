/*
 * hud_output.h - the renderer's output on the head-up display of the MH2p.
 *
 * Cars with a head-up display have a second small window of Audi's navigation,
 * Screen window "60" (480x240), next to the cockpit box's window "20"
 * (HudProbe on an S6 and a Q8, 2026-12-02/03; an A6 without the display has no
 * such window). The same way box_output.c takes the box, this takes that
 * window: a window of ours with the same ID, made once Audi's is there. While
 * there is no turn to show it mirrors Audi's window, so the head-up display
 * shows what it showed before (arrow and distance). While a turn is shown it
 * carries the renderer's picture where Audi's own junction picture sits.
 * Nothing is made on a car without Audi's window "60".
 *
 * It has no window manager context of its own: box_output.c hands it the
 * windows its events name.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_HUD_OUTPUT_H
#define MH2P_HUD_OUTPUT_H

#include "screen_min.h"

/* ctx: the application context our window is made in. CR_HUD=0 turns all of
 * this off; CR_HUD=2 makes our window on a car without Audi's too (a test of
 * making, filling and posting it: nothing shows it there). */
void hud_output_init(screen_context_t ctx);

/* A window a window manager event named (wm: that context; type: the event's). */
void hud_output_event(screen_context_t wm, int type, screen_window_t w);

/* 1 while Audi's window "60" (or "A60") has not been found: box_output.c then
 * looks through the windows that exist already and hands them to
 * hud_output_event, because a window made before its window manager context
 * sends no CREATE event (S6, 2026-12-05: twice no head-up display at all). */
int hud_output_searching(void);

/* Our picture (w x h RGBA, bottom-up, from glReadPixels). */
void hud_output_post_picture(const unsigned char *rgba, int w, int h);

/* At most every 50 ms: Audi's window "60" copied into ours. */
void hud_output_mirror(void);

/*
 * CMD_HUD_TURNS (mh2p-cluster addition to protocol.h): payload[0] = 1, our turn pictures go to the
 * head-up display as to the box (the default); 0, the head-up display gets Audi's picture only, as
 * between the turns (the cockpit menu's Head-up Display row switched off: tester-02, S6, dev9,
 * 2026-12-13, saw our arrow stay on the display after switching it off).
 */
#define CMD_HUD_TURNS 0x11
void hud_output_set_turns(int on);

void hud_output_shutdown(void);

#endif
