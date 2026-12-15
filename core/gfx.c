/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "font5.h"

void g_clear(gfx *s) { memset(s->p, 0, sizeof s->p); }

void g_set(gfx *s, int x, int y, int v)
{
    if (x >= 0 && x < GW && y >= 0 && y < GH)
        s->p[y][x] = (uint8_t)(v != 0);
}

int g_get(const gfx *s, int x, int y) { return x >= 0 && x < GW && y >= 0 && y < GH ? s->p[y][x] : 0; }

void g_hl(gfx *s, int x, int y, int w, int v)
{
    int i;
    for (i = 0; i < w; i++)
        g_set(s, x + i, y, v);
}

void g_vl(gfx *s, int x, int y, int h, int v)
{
    int i;
    for (i = 0; i < h; i++)
        g_set(s, x, y + i, v);
}

void g_rect(gfx *s, int x, int y, int w, int h, int v)
{
    g_hl(s, x, y, w, v);
    g_hl(s, x, y + h - 1, w, v);
    g_vl(s, x, y, h, v);
    g_vl(s, x + w - 1, y, h, v);
}

void g_fill(gfx *s, int x, int y, int w, int h, int v)
{
    int j;
    for (j = 0; j < h; j++)
        g_hl(s, x, y + j, w, v);
}

void g_inv(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g_set(s, x + i, y + j, !g_get(s, x + i, y + j));
}

void g_dith(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (((x + i + y + j) & 1) == 0)
                g_set(s, x + i, y + j, 1);
}

void g_dots(gfx *s, int x, int y, int w, int step)
{
    int i;
    for (i = 0; i < w; i += step)
        g_set(s, x + i, y, 1);
}

void g_line(gfx *s, int x0, int y0, int x1, int y1, int v)
{
    const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, guard = 400;
    while (guard--) {
        int e2;
        g_set(s, x0, y0, v);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void g_circ(gfx *s, int cx, int cy, int r, int v)
{
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        g_set(s, cx + x, cy + y, v); g_set(s, cx - x, cy + y, v);
        g_set(s, cx + x, cy - y, v); g_set(s, cx - x, cy - y, v);
        g_set(s, cx + y, cy + x, v); g_set(s, cx - y, cy + x, v);
        g_set(s, cx + y, cy - x, v); g_set(s, cx - y, cy - x, v);
        y++;
        if (e < 0)
            e += 2 * y + 1;
        else {
            x--;
            e += 2 * (y - x) + 1;
        }
    }
}

void g_disc(gfx *s, int cx, int cy, int r, int v)
{
    int i, j;
    for (j = -r; j <= r; j++)
        for (i = -r; i <= r; i++)
            if (i * i + j * j <= r * r + r / 2)
                g_set(s, cx + i, cy + j, v);
}

char g_drawnbig[1024];                                  /* the large face's words while g_drawn_on, for the simulator's "drewbig" (273) */
int g_text(gfx *s, int x, int y, const char *t, int v, int k)
{
    extern int g_drawn_on;
    if (g_drawn_on && t) {
        const size_t n = strlen(g_drawnbig);
        snprintf(g_drawnbig + n, sizeof g_drawnbig - n, "%s|", t);
    }
    for (; t && *t; t++) {
        int ch = (unsigned char)*t, c, r;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch < 32 || ch > 126)
            ch = 32;
        for (c = 0; c < 5; c++)
            for (r = 0; r < 8; r++)
                if (FD_FONT5[ch - 32][c] & (1 << r))
                    g_fill(s, x + c * k, y + r * k, k, k, v);
        x += 6 * k;
    }
    return x;
}

int g_textw(const char *t, int k)
{
    const int n = (int)strlen(t);
    return n ? (n * 6 - 1) * k : 0;
}

void g_textc(gfx *s, int xc, int y, const char *t, int v, int k) { g_text(s, xc - g_textw(t, k) / 2, y, t, v, k); }
/* as typed, small letters kept, and the signs HARMONOSCOPE's names use (core.h, HS_FLAT..HS_DIM) */
static const unsigned char HS_GLYPH[4][5] = { { 0x7F, 0x48, 0x24, 0x18, 0x00 }, { 0x14, 0x7F, 0x14, 0x7F, 0x14 },
                                              { 0x5C, 0x32, 0x2A, 0x26, 0x1D }, { 0x06, 0x09, 0x09, 0x06, 0x00 } };
int g_texta(gfx *s, int x, int y, const char *t, int v, int k)
{
    for (; t && *t; t++) {
        const int ch = (unsigned char)*t;
        const unsigned char *gl = ch >= 1 && ch <= 4 ? HS_GLYPH[ch - 1] : FD_FONT5[(ch < 32 || ch > 126 ? 32 : ch) - 32];
        int c, r;
        for (c = 0; c < 5; c++)
            for (r = 0; r < 8; r++)
                if (gl[c] & (1 << r))
                    g_fill(s, x + c * k, y + r * k, k, k, v);
        x += 6 * k;
    }
    return x;
}

void g_fit(gfx *s, int x, int y, int w, const char *t, int v, int k)
{
    while (k > 1 && g_textw(t, k) > w)
        k--;
    g_text(s, x, y, t, v, k);
}

void g_pack(const gfx *s, uint8_t out[1024])
{
    int page, x, bit;
    for (page = 0; page < 8; page++)
        for (x = 0; x < GW; x++) {
            uint8_t v = 0;
            for (bit = 0; bit < 8; bit++)
                if (s->p[page * 8 + bit][x])
                    v |= (uint8_t)(1u << bit);
            out[page * GW + x] = v;
        }
}

/* ------------------------------------------------------------------ the small face, shades and dashes (docs/M0-AUDIT.md 68)
 * A second face, 3 x 5, from the owner's mockup of the device page: for its header, the banner over a touched knob and
 * that knob's value. Five rows of three dots a letter, the top row first, the left dot the high bit; capitals only. */
static const struct { uint8_t c; uint16_t rows; } TINY[] = { { 32, 000000 }, { 33, 022202 }, { 35, 057575 }, { 37, 051245 }, { 38, 025253 }, { 39, 022000 }, { 40, 012221 }, { 41, 042224 }, { 42, 005250 }, { 43, 002720 }, { 44, 000024 }, { 45, 000700 }, { 46, 000002 }, { 47, 011244 }, { 48, 075557 }, { 49, 026227 }, { 50, 061247 }, { 51, 061216 }, { 52, 055711 }, { 53, 074616 }, { 54, 034757 }, { 55, 071222 }, { 56, 075757 }, { 57, 075716 }, { 58, 002020 }, { 60, 012421 }, { 61, 007070 }, { 62, 042124 }, { 63, 061202 }, { 65, 025755 }, { 66, 065656 }, { 67, 034443 }, { 68, 065556 }, { 69, 074647 }, { 70, 074644 }, { 71, 034553 }, { 72, 055755 }, { 73, 072227 }, { 74, 011152 }, { 75, 055655 }, { 76, 044447 }, { 77, 057555 }, { 78, 065555 }, { 79, 025552 }, { 80, 065644 }, { 81, 025571 }, { 82, 065655 }, { 83, 034216 }, { 84, 072222 }, { 85, 055557 }, { 86, 055552 }, { 87, 055575 }, { 88, 055255 }, { 89, 055222 }, { 90, 071247 }, { 95, 000007 } };
static uint16_t tiny_rows(char c)
{
    const unsigned char u = (unsigned char)(c >= 'a' && c <= 'z' ? c - 32 : c);
    unsigned i;
    for (i = 0; i < sizeof TINY / sizeof TINY[0]; i++)
        if (TINY[i].c == u)
            return TINY[i].rows;
    return 0;
}
int g_tinyw(const char *t, int k) { const int n = (int)strlen(t); return n ? (n * 4 - 1) * k : 0; }
char g_drawn[2048];
int g_drawn_on;
int g_tiny(gfx *s, int x, int y, const char *t, int v, int k)
{
    if (g_drawn_on) {
        const size_t n = strlen(g_drawn);
        snprintf(g_drawn + n, sizeof g_drawn - n, "%s|", t);
    }
    for (; *t; t++, x += 4 * k) {
        const uint16_t rows = tiny_rows(*t);
        int r, c;
        for (r = 0; r < 5; r++)
            for (c = 0; c < 3; c++)
                if (rows >> ((4 - r) * 3 + (2 - c)) & 1)
                    g_fill(s, x + c * k, y + r * k, k, k, v);
    }
    return x;
}
/* a dot of a tint: nothing, sparse dots, a quarter, a checkerboard, and the same with dark and light changed over, to
 * solid. The patterns are fixed to the screen, so a tinted shape that moves does not shimmer */
void g_shade(gfx *s, int x, int y, float level)
{
    int on;
    if (level <= 0.06f) return;
    if (level >= 0.94f) on = 1;
    else if (level >= 0.80f) on = !((x & 3) == 0 && (y & 3) == 0);
    else if (level >= 0.65f) on = !((x & 1) == 0 && (y & 1) == 0);
    else if (level >= 0.44f) on = ((x + y) & 1) == 0;
    else if (level >= 0.28f) on = (x & 1) == 0 && (y & 1) == 0;
    else if (level >= 0.14f) on = (y & 1) == 0 && ((x + (y & 2)) & 3) == 0;
    else on = (x & 3) == 0 && (y & 3) == 0;
    if (on)
        g_set(s, x, y, 1);
}
/* a line of dashes: `on` dots drawn, `off` left out */
void g_dash(gfx *s, int x0, int y0, int x1, int y1, int on, int off, int v)
{
    const int dx = abs(x1 - x0), dy = abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy, step = 0, e2;
    for (;;) {
        if (step++ % (on + off) < on)
            g_set(s, x0, y0, v);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) err -= dy, x0 += sx;
        if (e2 < dx) err += dx, y0 += sy;
    }
}
