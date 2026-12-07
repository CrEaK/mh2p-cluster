/*
 * screen_stub.c - link-time stand-in for the unit's libscreen.so.1 (soname
 * libscreen.so.1). Only used by the Makefile to link; never installed. On the
 * car the real libscreen.so.1 is loaded.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include "screen_min.h"

int screen_create_context(screen_context_t *p, int f) { (void)p; (void)f; return -1; }
int screen_destroy_context(screen_context_t c) { (void)c; return -1; }
int screen_flush_context(screen_context_t c, int f) { (void)c; (void)f; return -1; }
int screen_create_window(screen_window_t *p, screen_context_t c) { (void)p; (void)c; return -1; }
int screen_create_window_buffers(screen_window_t w, int n) { (void)w; (void)n; return -1; }
int screen_destroy_window(screen_window_t w) { (void)w; return -1; }
int screen_get_window_property_iv(screen_window_t w, int p, int *v) { (void)w; (void)p; (void)v; return -1; }
int screen_set_window_property_cv(screen_window_t w, int p, int l, const char *v) { (void)w; (void)p; (void)l; (void)v; return -1; }
int screen_set_window_property_iv(screen_window_t w, int p, const int *v) { (void)w; (void)p; (void)v; return -1; }
int screen_get_window_property_cv(screen_window_t w, int p, int l, char *v) { (void)w; (void)p; (void)l; (void)v; return -1; }
int screen_get_window_property_pv(screen_window_t w, int p, void **v) { (void)w; (void)p; (void)v; return -1; }
int screen_get_context_property_iv(screen_context_t c, int p, int *v) { (void)c; (void)p; (void)v; return -1; }
int screen_get_context_property_pv(screen_context_t c, int p, void **v) { (void)c; (void)p; (void)v; return -1; }
int screen_get_display_property_iv(screen_display_t d, int p, int *v) { (void)d; (void)p; (void)v; return -1; }
int screen_create_pixmap(screen_pixmap_t *p, screen_context_t c) { (void)p; (void)c; return -1; }
int screen_create_pixmap_buffer(screen_pixmap_t p) { (void)p; return -1; }
int screen_destroy_pixmap(screen_pixmap_t p) { (void)p; return -1; }
int screen_set_pixmap_property_iv(screen_pixmap_t x, int p, const int *v) { (void)x; (void)p; (void)v; return -1; }
int screen_get_pixmap_property_pv(screen_pixmap_t x, int p, void **v) { (void)x; (void)p; (void)v; return -1; }
int screen_get_buffer_property_pv(screen_buffer_t b, int p, void **v) { (void)b; (void)p; (void)v; return -1; }
int screen_get_buffer_property_iv(screen_buffer_t b, int p, int *v) { (void)b; (void)p; (void)v; return -1; }
int screen_read_window(screen_window_t w, screen_buffer_t b, int n, const int *r, int f) { (void)w; (void)b; (void)n; (void)r; (void)f; return -1; }
int screen_create_event(screen_event_t *p) { (void)p; return -1; }
int screen_destroy_event(screen_event_t e) { (void)e; return -1; }
int screen_get_event(screen_context_t c, screen_event_t e, unsigned long long t) { (void)c; (void)e; (void)t; return -1; }
int screen_get_event_property_iv(screen_event_t e, int p, int *v) { (void)e; (void)p; (void)v; return -1; }
int screen_get_event_property_pv(screen_event_t e, int p, void **v) { (void)e; (void)p; (void)v; return -1; }
int screen_post_window(screen_window_t w, screen_buffer_t b, int n, const int *r, int f) { (void)w; (void)b; (void)n; (void)r; (void)f; return -1; }
int screen_read_display(screen_display_t d, screen_buffer_t b, int n, const int *r, int f) { (void)d; (void)b; (void)n; (void)r; (void)f; return -1; }
