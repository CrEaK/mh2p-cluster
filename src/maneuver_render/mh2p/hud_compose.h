/*
 * hud_compose.h - the renderer's picture in the format of the head-up
 * display's window (Screen window "60" on the MH2p), filled by the CPU. No
 * Screen or GL calls, so it can be tested on a Mac.
 *
 * Measured with HudProbe on an S6 (P2873) and a Q8 (P2711), 2026-12-02/03:
 * the navigation's window "60" is 480x240, top-down, 4 bytes per pixel, black
 * where nothing shows, no annotation row. With Audi's own guidance it holds
 *   - far from the turn: a small arrow and the distance, x 39 to 164,
 *     y 118 to 168;
 *   - near the turn: the junction picture with its bar graph, x 1 to 209,
 *     y 35 to 168 (Audi's picture set "210x136"), nothing else.
 * Our picture goes where Audi's junction picture is, scaled to fit, without
 * the distance header of the cockpit box (Audi's has none either).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_HUD_COMPOSE_H
#define MH2P_HUD_COMPOSE_H

#define HUD_W      480
#define HUD_H      240
#define HUD_PIC_X  0
#define HUD_PIC_Y  34
#define HUD_PIC_W  210
#define HUD_PIC_H  136
#define HUD_SRC_TOP 46   /* rows of the cockpit box's distance header (main.c HEADER_H + its line) */

/* All of the window black and opaque. */
void hud_compose_blank(unsigned char *dst, int stride);

/* The renderer's picture (w x h RGBA, bottom-up as glReadPixels returns it,
 * colour premultiplied), its rows below the header scaled down into the
 * junction picture's place. The rest of the window stays as it is. */
void hud_compose_picture(unsigned char *dst, int stride,
                         const unsigned char *rgba, int w, int h);

#endif
