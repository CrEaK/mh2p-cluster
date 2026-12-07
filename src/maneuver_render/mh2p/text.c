/*
 * text.c - see text.h. A single alpha texture with the glyphs, one textured
 * quad per character, a soft dark shadow under white text. Client-side vertex
 * arrays like the rest of the renderer (no buffer objects).
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#include <stdio.h>
#include <string.h>

#include "gl_compat.h"
#include "text.h"
#include "font_atlas.h"

static GLuint g_tex, g_prog;
static GLint g_a_pos, g_a_uv, g_u_tex, g_u_color;
static int g_ready = -1;   /* -1 not tried, 0 failed, 1 ok */

static const char *VS =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_uv; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
static const char *FS_BODY =
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec4 u_color;\n"
    "void main() { gl_FragColor = vec4(u_color.rgb, u_color.a * texture2D(u_tex, v_uv).a); }\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[256];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        fprintf(stderr, "text: shader: %s\n", log);
    }
    return s;
}

static int text_init(void) {
    char fs[512];
    GLint ok = 0;
    snprintf(fs, sizeof(fs), "%s%s", SHADER_PRECISION, FS_BODY);
    g_prog = glCreateProgram();
    glAttachShader(g_prog, compile(GL_VERTEX_SHADER, VS));
    glAttachShader(g_prog, compile(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(g_prog);
    glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) { fprintf(stderr, "text: program link failed\n"); return 0; }
    g_a_pos = glGetAttribLocation(g_prog, "a_pos");
    g_a_uv = glGetAttribLocation(g_prog, "a_uv");
    g_u_tex = glGetUniformLocation(g_prog, "u_tex");
    g_u_color = glGetUniformLocation(g_prog, "u_color");

    glGenTextures(1, &g_tex);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, FONT_ATLAS_W, FONT_ATLAS_H, 0,
                 GL_ALPHA, GL_UNSIGNED_BYTE, FONT_ATLAS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    fprintf(stderr, "text: atlas %dx%d (%d px Barlow) ready\n", FONT_ATLAS_W, FONT_ATLAS_H, FONT_PX);
    return 1;
}

void text_decode(const unsigned char *p, cr_text_t *out) {
    int i;
    memset(out, 0, sizeof(*out));
    out->align = p[0] <= 2 ? p[0] : 0;
    out->cap_px = p[1] ? p[1] : 22;
    out->x = (p[2] << 8) | p[3];
    out->y = (p[4] << 8) | p[5];
    for (i = 0; i < 40 && p[6 + i]; i++) out->s[i] = (char)p[6 + i];
    out->s[i] = '\0';
}

/* Cap height of the font in atlas pixels: the height of 'H'. */
static float cap_height(void) {
    return (float)FONT_GLYPHS['H' - FONT_FIRST].top;
}

static float line_width(const char *s, float k) {
    float w = 0;
    for (; *s; s++) {
        int c = (unsigned char)*s;
        if (c < FONT_FIRST || c > FONT_LAST) continue;
        w += FONT_GLYPHS[c - FONT_FIRST].adv * k;
    }
    return w;
}

static void draw_pass(const char *s, float x0, float base, float k, float fb_w, float fb_h,
                      float r, float g, float b, float a) {
    float v[40 * 6 * 4];
    int n = 0;
    float x = x0;
    for (; *s && n < 40 * 6; s++) {
        int c = (unsigned char)*s;
        float gx0, gy0, gx1, gy1, u0, v0, u1, v1;
        if (c < FONT_FIRST || c > FONT_LAST) continue;
        c -= FONT_FIRST;
        if (FONT_GLYPHS[c].w > 0) {
            gx0 = x + FONT_GLYPHS[c].left * k;
            gy0 = base - FONT_GLYPHS[c].top * k;
            gx1 = gx0 + FONT_GLYPHS[c].w * k;
            gy1 = gy0 + FONT_GLYPHS[c].h * k;
            u0 = (float)FONT_GLYPHS[c].x / FONT_ATLAS_W;
            v0 = (float)FONT_GLYPHS[c].y / FONT_ATLAS_H;
            u1 = (float)(FONT_GLYPHS[c].x + FONT_GLYPHS[c].w) / FONT_ATLAS_W;
            v1 = (float)(FONT_GLYPHS[c].y + FONT_GLYPHS[c].h) / FONT_ATLAS_H;
            /* pixels (top-left origin) -> clip space */
            gx0 = gx0 / fb_w * 2 - 1; gx1 = gx1 / fb_w * 2 - 1;
            gy0 = 1 - gy0 / fb_h * 2; gy1 = 1 - gy1 / fb_h * 2;
#define V(px, py, pu, pv) do { v[n*4]=px; v[n*4+1]=py; v[n*4+2]=pu; v[n*4+3]=pv; n++; } while (0)
            V(gx0, gy0, u0, v0); V(gx1, gy0, u1, v0); V(gx1, gy1, u1, v1);
            V(gx0, gy0, u0, v0); V(gx1, gy1, u1, v1); V(gx0, gy1, u0, v1);
#undef V
        }
        x += FONT_GLYPHS[c].adv * k;
    }
    if (!n) return;
    glUniform4f(g_u_color, r, g, b, a);
    glVertexAttribPointer((GLuint)g_a_pos, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), v);
    glVertexAttribPointer((GLuint)g_a_uv, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), v + 2);
    glDrawArrays(GL_TRIANGLES, 0, n);
}

void text_draw(const cr_text_t *t, int fb_w, int fb_h, float scale, float alpha) {
    float k, w, x, base;
    if (!t || !t->s[0] || alpha <= 0.0f) return;
    if (g_ready < 0) g_ready = text_init();
    if (!g_ready) return;

    k = t->cap_px * scale / cap_height();
    w = line_width(t->s, k);
    x = t->x * scale;
    if (t->align == 1) x -= w / 2;
    else if (t->align == 2) x -= w;
    base = t->y * scale + t->cap_px * scale;

    GLint src_rgb, dst_rgb, src_a, dst_a;
    glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_a);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_a);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    /* the window is transparent: keep its alpha right for the compositor */
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glUniform1i(g_u_tex, 0);
    glEnableVertexAttribArray((GLuint)g_a_pos);
    glEnableVertexAttribArray((GLuint)g_a_uv);
    /* shadow, then the text */
    draw_pass(t->s, x + 1.5f * scale, base + 1.5f * scale, k, (float)fb_w, (float)fb_h,
              0, 0, 0, 0.7f * alpha);
    draw_pass(t->s, x, base, k, (float)fb_w, (float)fb_h, 1, 1, 1, alpha);
    glDisableVertexAttribArray((GLuint)g_a_pos);
    glDisableVertexAttribArray((GLuint)g_a_uv);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBlendFuncSeparate((GLenum)src_rgb, (GLenum)dst_rgb, (GLenum)src_a, (GLenum)dst_a);
}
