/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The screen: 128 x 64, one bit a dot, drawn from scratch every frame (docs/ARCHITECTURE.md 7). One 5 x 7 face in
 * three sizes and no others (docs/DESIGN.md 3.1): XL four times, L twice, S its drawn size. */
#ifndef FD_GFX_H
#define FD_GFX_H

#include <stdint.h>

#define GW 128
#define GH 64

typedef struct { uint8_t p[GH][GW]; } gfx;

void g_clear(gfx *s);
void g_set(gfx *s, int x, int y, int v);
int g_get(const gfx *s, int x, int y);
void g_hl(gfx *s, int x, int y, int w, int v);
void g_vl(gfx *s, int x, int y, int h, int v);
void g_rect(gfx *s, int x, int y, int w, int h, int v);     /* outlined */
void g_fill(gfx *s, int x, int y, int w, int h, int v);
void g_inv(gfx *s, int x, int y, int w, int h);
void g_dith(gfx *s, int x, int y, int w, int h);
void g_dots(gfx *s, int x, int y, int w, int step);
void g_line(gfx *s, int x0, int y0, int x1, int y1, int v);
void g_circ(gfx *s, int cx, int cy, int r, int v);
void g_disc(gfx *s, int cx, int cy, int r, int v);
/* text: k times the face's size; returns the x after it */
int g_text(gfx *s, int x, int y, const char *t, int v, int k);
int g_textw(const char *t, int k);
void g_textc(gfx *s, int xc, int y, const char *t, int v, int k);
int g_texta(gfx *s, int x, int y, const char *t, int v, int k);    /* small letters kept, and HS_FLAT..HS_DIM drawn */
/* a line that must fit w dots: the size k if it fits, else the next smaller */
void g_fit(gfx *s, int x, int y, int w, const char *t, int v, int k);
/* the small face, 3 x 5 (docs/M0-AUDIT.md 68): the device page's header and marks; returns the x after it */
int g_tiny(gfx *s, int x, int y, const char *t, int v, int k);
int g_tinyw(const char *t, int k);
extern char g_drawn[2048];             /* the simulator's: each word the small face drew since it was emptied, "|" between (tests check a screen's words) */
extern int g_drawn_on;
void g_shade(gfx *s, int x, int y, float level);            /* a dot of a tint, 0..1 */
void g_dash(gfx *s, int x0, int y0, int x1, int y1, int on, int off, int v);
void g_pack(const gfx *s, uint8_t out[1024]);               /* for the panel: 8 pages x 128 columns, bit 0 the top */

#endif
