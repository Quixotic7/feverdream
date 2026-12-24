/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION on the Move's screen, in one ink: the dial, the bar as two rows of station numbers, and the air (docs/M0-AUDIT.md
 * 808). The approved mockup's own drawing (docs/mockups/bad-reception/views.js: hillsInk, lanes, airInk, bars): change both. All of
 * it comes from the numbers of RX_SLOT (badrec.h); nothing here knows the engine or the controls. Not in engine.list: the page
 * draws its own (web/js/badrec.js). */
#include "badrec_pic.h"
#include "badrec.h"
#include <math.h>
#include <stdio.h>

static int rnd(double v) { return (int)floor(v + 0.5); }        /* (as the mockup rounds: a half goes up, under 0 too) */
static double unit(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* the stations as hills: the nearest filled, the others an edge over dots, one that is only a gap a broken edge; and the needle */
static void hills(gfx *s, const float *v, int y0, int w, int h)
{
    const double reach = 0.35 + 0.95 * (double)v[RXV_VAL + RX_REACH];
    int x, k, j, nx;
    for (x = 0; x < w; x++) {
        const double u = (x + 0.5) / w * RX_NS;
        double best = 0;
        int who = -1, n;
        for (k = 0; k < RX_NS; k++) {
            double d = fabs(u - (double)v[RXV_PLACE + k]), q;
            if (d >= reach)
                continue;
            d = unit((d - 0.12) / (reach - 0.12)), q = (double)v[RXV_POW + k] * (1 - d * d * (3 - 2 * d));
            if (who < 0 || q > best)
                best = q, who = k;
        }
        if (who < 0)
            continue;
        n = rnd(best * h);
        if ((int)v[RXV_ST + who] >= RXS_SELF) {
            if (x % 3 == 0)
                g_set(s, x, y0 - n, 1);
        } else if (who == (int)v[RXV_A])
            g_vl(s, x, y0 - n, n, 1);
        else {
            g_set(s, x, y0 - n, 1);
            for (j = 1; j < n; j++)
                if ((x + j) % 3 == 0)
                    g_set(s, x, y0 - j, 1);
        }
    }
    nx = rnd((double)v[RXV_U] / RX_NS * (w - 1));
    g_fill(s, nx - 1, y0 - h - 3, 3, h + 4, 0);
    g_vl(s, nx, y0 - h - 3, h + 4, 1);
}
/* the sixteen steps: which station has the tune, over which has the beat, and how hard it is struck; the step that sounds now is turned round */
static void lanes(gfx *s, const float *v, int y)
{
    const int now = v[RXV_STEP] < 0 ? -1 : (int)v[RXV_STEP] & 15;
    int i, j;
    for (i = 0; i < 16; i++) {
        const float *p = &v[RXV_PLAN + 6 * i];
        const int x = i * 8, on = i == now, ink = !on, m = (int)p[0], r = (int)p[1] < 0 ? m : (int)p[1], turned = r != m && !on;
        char b[2] = { 0, 0 };
        if (on)
            g_fill(s, x, y, 8, 33, 1);
        if (p[3] > 0 || m < 0) {                        /* lost: only static there */
            for (j = 0; j < 16; j++)
                g_set(s, x + j * 5 % 7, y + j * 2, ink);
            continue;
        }
        b[0] = (char)('1' + m), g_text(s, x + 1, y + 2, b, ink, 1);
        for (j = 0; j < 7; j += 2)
            g_set(s, x + j, y + 12, ink);
        if (turned)
            g_fill(s, x, y + 14, 7, 9, 1);
        b[0] = (char)('1' + r), g_text(s, x + 1, y + 15, b, turned ? 0 : ink, 1);
        if (p[4] > 0) {
            const int n = rnd((double)p[4] * 7);
            g_fill(s, x + 1, y + 31 - n, 5, n, ink);
        } else
            g_hl(s, x + 1, y + 30, 5, ink);
    }
}
/* the static as dots, as many as it is loud, and the two whistles as waves, each at its height */
static void air(gfx *s, const float *v, int y, double t)
{
    const double f = floor(t * 12);
    int i, k, x;
    for (i = 0; i < 160 * (double)v[RXV_VAL + RX_STATIC] * (0.3 + (double)v[RXV_AIR]); i++)
        g_set(s, (int)((sin(i * 91.7 + f * 7.1) * 0.5 + 0.5) * 127), y + (int)((sin(i * 37.3 + f * 3.3) * 0.5 + 0.5) * 32), 1);
    for (k = 0; k < 2; k++) {
        const double a = unit((double)v[RXV_WA0 + k] * 26), n = ((double)v[RXV_WN0 + k] - 60) / 48;
        if (a < 0.03)
            continue;
        for (x = 0; x < 128; x++)
            g_vl(s, x, rnd(y + 27 - n * 20 + a * 5 * sin(x * (0.12 + n * 0.35) + t * 9)), k ? 1 : 2, 1);
    }
}
void rx_ink_bars(gfx *s, int x, int y, int n)
{
    int i;
    for (i = 0; i < 5; i++) {
        if (i < n) g_fill(s, x + i * 7, y - 4 - i * 4, 5, 4 + i * 4, 1);
        else g_hl(s, x + i * 7, y - 1, 5, 1);
    }
}
void rx_ink(gfx *s, const float *v, int page, int y, const char *name, double t)
{
    char b[12];
    if (page == 1)
        lanes(s, v, y);
    else if (page == 2)
        air(s, v, y, t);
    else {
        snprintf(b, sizeof b, "%.1f", 88 + (double)v[RXV_U] / RX_NS * 20);
        g_text(s, 1, y + 1, b, 1, 2);
        g_text(s, 127 - g_textw(name, 1), y + 4, name, 1, 1);
        hills(s, v, y + 33, 128, 14);
    }
}
