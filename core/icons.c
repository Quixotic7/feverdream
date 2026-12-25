/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The icons (docs/DESIGN.md 3.1, Screen system 2): one drawing per parameter, for any box: 30 x 21 dots on a page
 * of eight, drawn at 62 x 13 and each dot doubled on the knob card. v is the value the sound is using now (0..1),
 * raw the value in its own terms (a choice's index, a ratchet's count), ph the time (0..1) for what moves by
 * itself. A port of design/tools/redesign.py: change the two together. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ctl.h"
#include "waves.h"
#include "strum.h"
#include "evil.h"

static float clampf01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void vdots(gfx *s, int x, int y, int h, int step)
{
    int i;
    for (i = 0; i < h; i += step)
        g_set(s, x, y + i, 1);
}

static void head_tri(gfx *s, int x1, int y, int d, int head)   /* a solid triangle pointing d, its tip at x1 */
{
    int k;
    for (k = 0; k <= head; k++)
        g_vl(s, x1 - d * k, y - k, 2 * k + 1, 1);
}

static void arrow(gfx *s, int x0, int y, int x1, int head)
{
    const int d = x1 > x0 ? 1 : -1;
    g_line(s, x0, y, x1 - d * head, y, 1);
    head_tri(s, x1, y, d, head);
}

/* a low-pass curve: flat, a peak at the corner as tall as the resonance, then down */
static void lp(gfx *s, int x, int y, int w, int h, float corner, float peak, int thick)
{
    const int xc = x + (int)(corner * (float)(w - 8)) + 2, top = y + 3 + (int)((float)h * 0.15f);
    const int pk = top - (int)(peak * (float)h * 0.45f);
    g_line(s, x, top, xc - 3, top, 1);
    g_line(s, xc - 3, top, xc, pk, 1);
    g_line(s, xc, pk, xc + 3, top + 2, 1);
    g_line(s, xc + 3, top + 2, xc + 6, y + h - 1, 1);
    g_line(s, xc + 6, y + h - 1, x + w - 1, y + h - 1, 1);
    if (thick) {
        g_line(s, x, top + 1, xc - 3, top + 1, 1);
        g_line(s, xc - 3, top + 1, xc, pk + 1, 1);
    }
}

/* an envelope, the part this knob sets three dots thick; a filter's shaded under its line, an amp's bare */
/* An envelope's picture is of the whole envelope, with the part the knob turns drawn heavy. The other parts are the
 * device's own values, when whoever draws has said them (fd_icon_env): before, they were a fixed shape, and the card
 * showed an envelope the sound did not have. A part nobody has said keeps the fixed shape (a sampler has no sustain) */
static float g_env[4];
static unsigned char g_env_on[4];
void fd_icon_env(int part, float v)
{
    if (part < 0) memset(g_env_on, 0, sizeof g_env_on);
    else if (part < 4) g_env[part] = clampf01(v), g_env_on[part] = 1;
}
static void adsr(gfx *s, int x, int y, int w, int h, int part, float v, int filt)
{
    float val[4] = { 0.25f, 0.4f, 0.55f, 0.4f };
    float px[5], py[5], seg = (float)(w - 4) / 4.0f;
    int i, j, k;
    for (k = 0; k < 4; k++)
        if (g_env_on[k])
            val[k] = g_env[k];
    val[part] = v;
    px[0] = (float)x, py[0] = (float)(y + h - 1);
    px[1] = (float)x + 1 + val[0] * seg, py[1] = (float)y;
    px[2] = px[1] + 1 + val[1] * seg, py[2] = (float)y + (1 - val[2]) * (float)(h - 2);
    px[3] = (float)(x + w - 3) - val[3] * seg, py[3] = py[2];
    px[4] = (float)(x + w - 1), py[4] = (float)(y + h - 1);
    for (k = 0; k < 4; k++)
        g_line(s, (int)px[k], (int)py[k], (int)px[k + 1], (int)py[k + 1], 1);
    if (filt)
        for (i = x; i < x + w; i++)
            for (j = y; j < y + h; j++) {
                if ((i + j) % 3)
                    continue;
                for (k = 0; k < 4; k++)
                    if ((float)i >= px[k] && (float)i <= px[k + 1] && px[k + 1] > px[k]) {
                        const float yy = py[k] + (py[k + 1] - py[k]) * ((float)i - px[k]) / (px[k + 1] - px[k]);
                        if ((float)j > yy)
                            g_set(s, i, j, 1);
                        break;
                    }
            }
    for (k = -1; k <= 1; k += 2) {
        g_line(s, (int)px[part], (int)py[part] + k, (int)px[part + 1], (int)py[part + 1] + k, 1);
        g_line(s, (int)px[part] + k, (int)py[part], (int)px[part + 1] + k, (int)py[part + 1], 1);
    }
}

static void wave(gfx *s, int x, int y, int w, int h, int kind, float ph, float cycles, int dotted, float duty, float amp)
{
    int i, have = 0, prev = 0;
    for (i = 0; i < w; i++) {
        float t = (float)i / (float)w * cycles + ph, u;
        int yy;
        t -= floorf(t);
        if (kind == 0) u = 1 - 2 * t;
        else if (kind == 1) u = t < duty ? 1.0f : -1.0f;
        else if (kind == 2) u = 1 - 4 * fabsf(t - 0.5f);
        else u = cosf(t * 6.2832f);
        yy = (int)lroundf((float)y + (float)h / 2.0f - u * amp * ((float)h / 2.0f - 1));
        if (dotted && i % 3 == 2) {
            have = 0;
            continue;
        }
        if (have)
            g_line(s, x + i - 1, prev, x + i, yy, 1);
        prev = yy, have = 1;
    }
}

static void wedge(gfx *s, int x, int y, int w, int h, float v)   /* a level: the volume wedge, filled as far */
{
    int i;
    g_line(s, x, y + h - 1, x + w - 1, y + h - 1, 1);
    g_line(s, x + w - 1, y + h - 1, x + w - 1, y, 1);
    g_line(s, x + w - 1, y, x, y + h - 1, 1);
    for (i = 0; i < (int)(v * (float)(w - 1)); i++) {
        const int top = y + h - 1 - (int)((float)i * (float)(h - 1) / (float)(w - 1));
        g_vl(s, x + i, top, y + h - top, 1);
    }
}

/* an octave of keys, C to B: a note that is on is FILLED (a white key below the black keys, a black key solid),
 * a note that is off hollow, so a scale's black keys read as clearly as its white */
static void keys(gfx *s, int x, int y, int w, int h, const uint8_t on[12])
{
    static const int WHITE[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int BLACK[5][2] = { { 1, 1 }, { 3, 2 }, { 6, 4 }, { 8, 5 }, { 10, 6 } };
    const float kw = (float)w / 7.0f;
    const int bh = (int)((float)h * 0.55f) < 4 ? 4 : (int)((float)h * 0.55f);
    int i, bw = (int)lroundf(kw * 0.65f);
    if (bw < 3)
        bw = 3;
    for (i = 0; i < 7; i++) {
        const int x0 = x + (int)((float)i * kw), x1 = i < 6 ? x + (int)((float)(i + 1) * kw) : x + w - 1;
        g_rect(s, x0, y, x1 - x0 + 1, h, 1);
        if (on[WHITE[i]])
            g_fill(s, x0 + 2, y + bh + 2, x1 - x0 - 3 < 1 ? 1 : x1 - x0 - 3, h - bh - 4 < 1 ? 1 : h - bh - 4, 1);
    }
    for (i = 0; i < 5; i++) {
        const int x0 = x + (int)((float)BLACK[i][1] * kw) - bw / 2;
        g_fill(s, x0 - 1, y, bw + 2, bh + 1, 0);
        if (on[BLACK[i][0]]) g_fill(s, x0, y, bw, bh, 1);
        else g_rect(s, x0, y, bw, bh, 1);
    }
}

static void ladder(gfx *s, int x, int y, int w, int h, float v, int n)   /* rungs and a marker on one: octaves */
{
    int i, k, yy;
    for (i = 0; i < n; i++)
        g_hl(s, x + w / 4, y + i * (h - 1) / (n - 1), w / 2, 1);
    k = (int)lroundf(v * (float)(n - 1));
    yy = y + (n - 1 - k) * (h - 1) / (n - 1);
    g_fill(s, x + w / 4 - 3, yy - 1, w / 2 + 6, 3, 1);
}

static void sample_shape(gfx *s, int x, int y, int w, int h)   /* a sample's outline, louder at the start */
{
    const int m = y + h / 2;
    int i;
    for (i = 0; i < w; i += 2) {
        const int a = (int)((float)(h / 2 - 1) * fabsf(sinf((float)i * 0.31f)) * (1 - (float)i / (float)w * 0.7f));
        g_vl(s, x + i, m - a, 2 * a + 1, 1);
    }
}

/* the eight cells of a step row, n of them across w: x and width of cell i */
static void cell(int x, int w, int n, int i, int *cx, int *cw)
{
    const float sw = (float)w / (float)n;
    *cx = (int)((float)x + (float)i * sw);
    *cw = (int)sw - 2 < 2 ? 2 : (int)sw - 2;
}

/* a sign in a band above, the steps under it, the playhead moving through them: FUNCTION and DIRECTION */
static void sign_steps(gfx *s, int x, int y, int w, int h, int cur, int ns, int *ay, int *hd)
{
    const int ah = (h - 2) / 2, by = y + ah + 2, bh = h - ah - 2;
    int i, cx, cw;
    *ay = y + ah / 2;
    *hd = ah / 2 < 1 ? 1 : ah / 2 > 3 ? 3 : ah / 2;
    for (i = 0; i < ns; i++) {
        cell(x, w, ns, i, &cx, &cw);
        if (i == cur) g_fill(s, cx, by, cw, bh, 1);
        else g_rect(s, cx, by, cw, bh, 1);
    }
}

static void dots3(gfx *s, int x, int y)                 /* random: three scattered dots */
{
    g_fill(s, x, y - 2, 2, 2, 1);
    g_fill(s, x + 5, y, 2, 2, 1);
    g_fill(s, x + 10, y - 2, 2, 2, 1);
}

static void cond_ab(int c, int *a, int *b)             /* a condition's a:b, or 0:0 for none and the named ones */
{
    int k = 1, aa, bb;
    *a = *b = 0;
    if (c <= 0 || c >= CD_FILL)
        return;
    for (bb = 2; bb <= 8; bb++)
        for (aa = 1; aa <= bb; aa++, k++)
            if (k == c) {
                *a = aa, *b = bb;
                return;
            }
}

void fd_icon(gfx *s, int kind, int x, int y, int w, int h, float v, float raw, float ph, int track)
{
    const int m = y + h / 2, ri = (int)lroundf(raw);
    int i;
    v = clampf01(v);
    switch (kind) {
    case PIC_CUTOFF: lp(s, x, y, w, h, v, 0.25f, 1); break;
    case PIC_RES: lp(s, x, y, w, h, 0.5f, v, 1); break;
    case PIC_ENVAMT: {                                  /* the filter; just above its bottom line an arrow from the */
        const int hd = h < 16 ? 2 : 3;                  /* corner to where the envelope takes it, a solid head */
        const int xc = x + (int)(0.35f * (float)(w - 8)) + 2, ay = y + h - 3 - hd;
        const int x1 = xc + (int)((v - 0.5f) * 2 * (float)w * 0.45f);
        lp(s, x, y, w, h, 0.35f, 0.2f, 0);
        if (x1 - xc > hd + 1 || xc - x1 > hd + 1) {
            const int d = x1 > xc ? 1 : -1;
            g_line(s, xc, ay, x1 - d * hd, ay, 1);
            head_tri(s, x1, ay, d, hd);
        }
        break;
    }
    case PIC_KEYTRK: {                                  /* keys under, a line as steep as the tracking */
        static const uint8_t none[12] = { 0 };
        const int kh = h / 3 < 6 ? 6 : h / 3;
        keys(s, x, y + h - kh, w, kh, none);
        g_line(s, x, y + h - kh - 2, x + w - 1, y + h - kh - 2 - (int)(v * (float)h * 0.6f), 1);
        break;
    }
    case PIC_FA: case PIC_FD: case PIC_FS: case PIC_FR: adsr(s, x, y, w, h, kind - PIC_FA, v, 1); break;
    case PIC_AA: case PIC_AD: case PIC_AS: case PIC_AR: adsr(s, x, y, w, h, kind - PIC_AA, v, 0); break;
    case PIC_WAVE1: case PIC_WAVE2:
        wave(s, x, y, w, h, ri & 3, ph, w > 40 ? 2.0f : 1.5f, kind == PIC_WAVE2, 0.5f, 1);
        break;
    case PIC_QWAVE:                                     /* QUARTET's: TRI, SAW, SQR, NARROW (docs/DEVICES-PLAN.md 5.2) */
        wave(s, x, y, w, h, ri == 0 ? 2 : ri == 1 ? 0 : 1, ph, w > 40 ? 2.0f : 1.5f, 0, ri == 3 ? 0.12f : 0.5f, 1);
        break;
    case PIC_WCYCA: case PIC_WCYCB: {                   /* WAVES' oscillator A or B: the cycle it reads, as it reads it (docs/DEVICES-PLAN.md 5.3) */
        const int o = kind == PIC_WCYCB, tt = track < 0 ? 0 : track & (FD_NT - 1), nn = w - 2 < 128 ? w - 2 : 128;
        const float *sy = P.t[tt].synth;
        float vw[WV_VIEW], cyc[128];
        int tab = (int)sy[o * WV_OSCN + WV_TAB], px = 0, py = 0;
        float pos = sy[o * WV_OSCN + WV_POS];
        if (track >= 0 && wv_view(tt, vw) && vw[0] > 0)
            tab = (int)vw[1 + 4 * o], pos = vw[2 + 4 * o];
        if (nn > 1 && wv_cycle(tt, tab, pos, cyc, nn)) {
            float pk = 1e-6f;                           /* tables are matched by loudness, so drawn by their own peak */
            for (i = 0; i < nn; i++)
                pk = fabsf(cyc[i]) > pk ? fabsf(cyc[i]) : pk;
            for (i = 0; i < nn; i++) {
                const int cx = x + 1 + i, cy = m - (int)lroundf(clampf01(cyc[i] / pk * 0.5f + 0.5f) * (float)(h - 3)) + (h - 3) / 2;
                if (i)
                    g_line(s, px, py, cx, cy, 1);
                px = cx, py = cy;
            }
        } else
            g_dash(s, x + 1, m, x + w - 2, m, 2, 2, 1);
        break;
    }
    case PIC_WLWAVE:                                    /* WAVES' LFO: SINE, TRI, SAW, SQUARE, S&H, as waves.c makes them */
        if (ri == 4) {
            const int seg = w / 6;
            for (i = 0; i < 6; i++) {
                const unsigned r = (unsigned)(i * 7 + (int)(ph * 8)) * 2654435761u;
                g_hl(s, x + i * seg, y + 1 + (int)((r >> 16) % (unsigned)(h - 2)), seg, 1);
            }
        } else
            wave(s, x, y, w, h, ri == 0 ? 3 : ri == 1 ? 2 : ri == 2 ? 0 : 1, ph, w > 40 ? 2.0f : 1.5f, 0, 0.5f, ri == 1 ? -1.0f : 1.0f);
        break;
    case PIC_WFTYPE:                                    /* WAVES' filter: LOW, BAND, HIGH, NOTCH, COMB */
        if (ri == 0) lp(s, x, y, w, h, 0.55f, 0.2f, 1);
        else if (ri == 2) {
            g_line(s, x + 1, y + h - 2, x + w / 2 - 2, y + 3, 1), g_line(s, x + 1, y + h - 3, x + w / 2 - 2, y + 2, 1);
            g_fill(s, x + w / 2 - 2, y + 2, w / 2, 2, 1);
        } else if (ri == 3) {                           /* flat, with a notch down to nothing in the middle */
            g_fill(s, x + 1, y + 2, w / 2 - 5, 2, 1), g_fill(s, x + w / 2 + 4, y + 2, w / 2 - 5, 2, 1);
            g_line(s, x + w / 2 - 4, y + 2, x + w / 2, y + h - 2, 1), g_line(s, x + w / 2, y + h - 2, x + w / 2 + 4, y + 2, 1);
        } else if (ri == 4) {                           /* COMB: teeth evenly along */
            for (i = 0; i < 5; i++) {
                const int tx = x + 2 + i * (w - 4) / 5;
                g_line(s, tx, y + h - 2, tx + (w - 4) / 10, y + 2, 1), g_line(s, tx + (w - 4) / 10, y + 2, tx + (w - 4) / 5, y + h - 2, 1);
            }
        } else {
            g_line(s, x + 1, y + h - 2, x + w / 2, y + 2, 1), g_line(s, x + w / 2, y + 2, x + w - 2, y + h - 2, 1);
            g_line(s, x + 2, y + h - 2, x + w / 2, y + 3, 1), g_line(s, x + w / 2, y + 3, x + w - 3, y + h - 2, 1);
        }
        break;
    case PIC_WSLOPE: {                                  /* 12 or 24 dB: flat, then down gently or steeply */
        const int xc = x + w / 3, xe = ri ? x + w / 3 + w / 6 : x + w - 2;
        g_fill(s, x + 1, y + 2, xc - x, 2, 1);
        g_line(s, xc, y + 2, xe, y + h - 2, 1), g_line(s, xc + 1, y + 2, xe + 1, y + h - 2, 1);
        if (ri)
            g_hl(s, xe, y + h - 2, x + w - 2 - xe, 1);
        break;
    }
    case PIC_SCHORD: {                                  /* STRUM's chord as a chord chart draws it: the neck upright, six strings down it (low at the left), the nut across the top, a dot a finger; a string not played has no line and a mark above (docs/DEVICES-PLAN.md 5.4) */
        const int tt = track < 0 ? 0 : track & (FD_NT - 1), nf = 3;
        const float *sy = P.t[tt].synth;
        const int sp = (w - 2) / 5 > 6 ? 6 : (w - 2) / 5, fh = (h - 3) / nf > 1 ? (h - 3) / nf : 2;
        const int x0 = x + (w - 1 - 5 * sp) / 2, top = y + 2;
        int8_t f[ST_NS];
        int lo = 99, s2;
        st_shape(P.t[tt].sblob, sy, (int)lroundf(sy[ST_CHORD]), f);
        for (s2 = 0; s2 < ST_NS; s2++)
            if (f[s2] > 0 && f[s2] < lo)
                lo = f[s2];
        lo = lo == 99 || lo <= 2 ? 1 : lo;
        g_hl(s, x0, top, 5 * sp + 1, 1);
        if (lo == 1)
            g_hl(s, x0, top - 1, 5 * sp + 1, 1);        /* the nut: the neck from its top */
        for (i = 1; i <= nf; i++)                       /* the frets light, every other dot, so the fingers stand out */
            for (s2 = 0; s2 <= 5 * sp; s2 += 2)
                g_set(s, x0 + s2, top + i * fh, 1);
        for (s2 = 0; s2 < ST_NS; s2++) {
            const int sx = x0 + s2 * sp;
            if (f[s2] < 0) {
                g_set(s, sx, y, 1);                     /* not played: a mark above, no string */
                continue;
            }
            g_vl(s, sx, top, nf * fh + 1, 1);
            if (f[s2] >= lo && f[s2] < lo + nf)
                g_fill(s, sx - 1, top + (f[s2] - lo) * fh + 1, 3, fh > 2 ? fh - 1 : 1, 1);
        }
        break;
    }
    case PIC_SCAPO:                                     /* the capo: the neck side on, six strings, the nut at the left, a bar clamped across them at its fret */
    case PIC_SHAND: {                                   /* where the hand is: the same neck, a hand's four frets boxed */
        const int sp = h - 2 > 10 ? (h - 2) / 5 : 2, top = y + (h - 1 - 5 * sp) / 2, nw = w - 4;
        const int fx = x + 2 + (ri < 0 ? 0 : ri > 12 ? 12 : ri) * (nw - 3) / 12;
        for (i = 0; i < ST_NS; i++)
            g_hl(s, x + 2, top + i * sp, nw, 1);
        g_vl(s, x + 1, top, 5 * sp + 1, 1);
        if (kind == PIC_SCAPO) {
            if (ri > 0)
                g_fill(s, fx, top - 2, 3, 5 * sp + 5, 1);
        } else {
            const int bw = nw / 4 > 4 ? nw / 4 : 4, bx = fx + bw > x + w - 1 ? x + w - 1 - bw : fx;
            g_rect(s, bx, top - 2, bw, 5 * sp + 5, 1);
            g_fill(s, bx + 1, top - 1, bw - 2, 2, 1);
        }
        break;
    }
    case PIC_SPICK: {                                   /* a string pulled aside where the pick takes it: at the bridge (right) to the middle */
        const int px = x + w - 2 - (int)((0.06f + 0.42f * v) * (float)(w - 3));
        g_line(s, x + 1, y + h - 2, px, y + 2, 1), g_line(s, px, y + 2, x + w - 2, y + h - 2, 1);
        g_vl(s, x + w - 1, y + h - 5, 5, 1);
        g_fill(s, px - 1, y, 3, 2, 1);
        break;
    }
    case PIC_STUNE: {                                   /* the tuning: six strings, each as far above the last as its note is (DROP D's low string falls away, OPEN G's gaps change) */
        const int tt = track < 0 ? 0 : track & (FD_NT - 1), tu = ri < 0 ? 0 : ri % STT_N, n = st_strings(tu);
        const float *sy = P.t[tt].synth;
        const int lo = st_open(tu, sy, 0), hi = st_open(tu, sy, n - 1);
        for (i = 0; i < n; i++) {
            const int o = st_open(tu, sy, i), y0 = y + h - 2 - (hi > lo ? (o - lo) * (h - 3) / (hi - lo) : i * 2), yy = y0 < y ? y : y0 > y + h - 2 ? y + h - 2 : y0;     /* (OWN's notes need not climb: kept inside its box) */
            g_hl(s, x + 1, yy, w - 2, 1);
            if (i < 2)
                g_hl(s, x + 1, yy + 1, w - 2, 1);       /* (the low ones thick) */
        }
        break;
    }
    case PIC_SSTRING: {                                 /* the string a note goes to: that one thick; NEAREST, all six thin with the hand's mark */
        const int sp = h - 2 > 10 ? (h - 2) / 5 : 2, top = y + (h - 1 - 5 * sp) / 2;
        for (i = 0; i < ST_NS; i++) {
            const int yy = top + (5 - i) * sp;
            if (ri == i + 1)
                g_fill(s, x + 1, yy - 1, w - 2, 3, 1);
            else
                g_hl(s, x + 1, yy, w - 2, 1);
        }
        if (ri <= 0)
            g_fill(s, x + w / 2 - 1, top - 1, 3, 5 * sp + 3, 1);
        break;
    }
    case PIC_EVPAL1: case PIC_EVPAL2: case PIC_EVPAL3: {   /* EVIL GENIUS's PAL modulator: its frames as stairs, a column pair a frame, the frame playing taller (docs/DEVICES-PLAN.md 5.5) */
        static float vw[EV_VIEW];
        const int tt = track < 0 ? 0 : track & (FD_NT - 1), k = kind - PIC_EVPAL1, n = (w - 2) / 2 < EVV_FR ? (w - 2) / 2 : EVV_FR;
        const float *o = vw + EVV_HEAD + k * EVV_MODN;
        float pk = 1;
        float fr[EVV_FR];
        int now, f0, py, flat = 1;
        ev_view(tt, vw);
        if ((int)lroundf(P.t[tt].synth[EV_PAL(k, EVP_TO)]) == EVT_OFF) {
            g_dash(s, x + 1, m, x + w - 2, m, 2, 2, 1);
            break;
        }
        now = o[0] < 0 ? -1 : (int)o[0], f0 = now < n / 2 ? 0 : now > EVV_FR - n ? EVV_FR - n : now - n / 2;
        for (i = 0; i < n; i++)
            fr[i] = o[4 + f0 + i], flat &= fr[i] == fr[0];
        if (flat) {                                     /* DEPTH 0 (or a held value): its shape dotted, as it would go with depth */
            const int tr = (int)lroundf(P.t[tt].synth[EV_PAL(k, EVP_TRIG)]);
            for (i = 0, pk = 1e-6f; i < n; i++)
                fr[i] = ev_shape_at(P.t[tt].synth, P.t[tt].sblob, k, (double)(f0 + i) / (o[2] > 0 ? o[2] : 1), tr == EVG_ONCE, 7u), pk = fabsf(fr[i]) > pk ? fabsf(fr[i]) : pk;
            for (i = 0; i < n; i++)
                g_set(s, x + 1 + 2 * i, m - (int)lroundf(fr[i] / pk * (float)(h / 2 - 1)), 1);
            break;
        }
        if (o[1] > 0)                                   /* a pitch: drawn by its widest step, an octave at least */
            for (i = 0, pk = 12; i < n; i++)
                pk = fabsf(fr[i]) > pk ? fabsf(fr[i]) : pk;
        for (i = 0, py = 0; i < n; i++) {
            const float u = fr[i] / pk;
            const int yy = m - (int)lroundf((u < -1 ? -1 : u > 1 ? 1 : u) * (float)(h / 2 - 1));
            g_hl(s, x + 1 + 2 * i, yy, 2, 1);
            if (i && yy != py)                          /* the riser to it */
                g_line(s, x + 1 + 2 * i, py, x + 1 + 2 * i, yy, 1);
            if (f0 + i == now)
                g_fill(s, x + 1 + 2 * i, yy - 1, 2, 3, 1);
            py = yy;
        }
        break;
    }
    case PIC_EVOWAVE: {                                 /* an oscillator's wave bits: each lit wave over the others, as the chip mixes them; noise as specks; none a dashed line */
        const int b = EV_OWAVE_BITS[ri < 0 ? 0 : ri % EVOW_N];
        if (!b)
            g_dash(s, x + 1, m, x + w - 2, m, 2, 2, 1);
        if (b & 1) wave(s, x, y, w, h, 2, 0, 2, 0, 0.5f, 1);
        if (b & 2) wave(s, x, y, w, h, 0, 0, 2, 0, 0.5f, 1);
        if (b & 4) wave(s, x, y, w, h, 1, 0, 2, 0, 0.5f, 1);
        if (b & 8)
            for (i = 0; i < w - 2; i += 2) {
                const unsigned r = (unsigned)(i * 7 + (int)(ph * 16)) * 2654435761u;
                g_set(s, x + 1 + i, y + 1 + (int)((r >> 16) % (unsigned)(h - 2)), 1);
            }
        break;
    }
    case PIC_EVOMOD:                                    /* SYNC: the wave cut short and begun again; RING: the wave turned over on the other's half */
        if (ri & 1) {
            const int seg = (w - 2) / 3;
            for (i = 0; i < 3; i++) {
                g_line(s, x + 1 + i * seg, y + h - 2, x + i * seg + seg * 2 / 3, y + 2, 1);
                g_vl(s, x + i * seg + seg * 2 / 3, y + 2, h - 3, 1);
            }
        } else
            wave(s, x, y, w, h, 2, 0, 2, ri == 0, 0.5f, ri & 2 ? 1.0f : 0.6f);
        if (ri & 2)
            for (i = 0; i < w - 2; i++)
                if (((i * 4) / (w - 2)) & 1)
                    g_set(s, x + 1 + i, y + h - 1, 1);
        break;
    case PIC_EVMODE: case PIC_EVCHIP: {                 /* the filter's three bits as the curve they make (LP + HP the notch); CHIP: the curve, rough on the old chip */
        const int tt = track < 0 ? 0 : track & (FD_NT - 1);
        const int bits = kind == PIC_EVMODE ? (ri < 0 ? 0 : ri & 7) : ((int)lroundf(P.t[tt].synth[EV_MODE]) & 7 ? (int)lroundf(P.t[tt].synth[EV_MODE]) & 7 : EVF_LP);
        const int rough = kind == PIC_EVCHIP && ri == 0;
        int py = 0;
        if (!bits) {
            g_hl(s, x + 1, m, w - 2, 1), g_dots(s, x + 1, m + 3, w - 2, 3);
            break;
        }
        for (i = 0; i < w - 2; i++) {
            const float f = (float)i / (float)(w - 3) * 2 - 1;     /* -1 low .. 1 high, the corner at 0 */
            float g = 0;
            if (bits & EVF_LP) g = fmaxf(g, f < 0 ? 1 : 1 - 2.5f * f);
            if (bits & EVF_HP) g = fmaxf(g, f > 0 ? 1 : 1 + 2.5f * f);
            if (bits & EVF_BP) g = fmaxf(g, 1 - 2.5f * fabsf(f));
            {
                const int yy = y + 1 + (int)lroundf((1 - fmaxf(0, g)) * (float)(h - 3)) + (rough && (i & 1) && g > 0.2f ? 1 : 0);
                if (i) g_line(s, x + i, py, x + 1 + i, yy, 1);
                py = yy;
            }
        }
        break;
    }
    case PIC_EVIN: {                                    /* the three oscillators: those through the filter filled, those round it hollow */
        const int bw = (w - 4) / 3;
        for (i = 0; i < 3; i++) {
            if ((ri >> i) & 1) g_fill(s, x + 1 + i * (bw + 1), y + 2, bw, h - 4, 1);
            else g_rect(s, x + 1 + i * (bw + 1), y + 2, bw, h - 4, 1);
        }
        break;
    }
    case PIC_EVLINK: {                                  /* the envelope following ENV 1: two links joined, or apart */
        const int lw = w / 3, gap = ri ? -lw / 3 : lw / 3;
        g_rect(s, x + w / 2 - lw - gap / 2, m - 3, lw, 7, 1);
        g_rect(s, x + w / 2 + gap / 2, m - 3, lw, 7, 1);
        break;
    }
    case PIC_EVVMODE: {                                 /* POLY: notes stacked; MONO: one, and a line on to the next */
        if (ri)
            g_fill(s, x + 2, m - 1, w / 2, 3, 1), g_line(s, x + 2 + w / 2, m, x + w - 3, m - 3, 1);
        else
            for (i = 0; i < 3; i++)
                g_fill(s, x + 2 + i * 3, y + 2 + i * (h - 4) / 3, w - 4 - i * 3, 2, 1);
        break;
    }
    case PIC_EVHR: {                                    /* hard restart: the gate held down this long before the attack */
        const int gl = 1 + (int)(v * (float)(w / 2)), x1 = x + 2 + w / 6 + gl;
        g_hl(s, x + 1, y + 2, w / 6, 1);
        g_vl(s, x + 1 + w / 6, y + 2, h - 3, 1);
        g_hl(s, x + 1 + w / 6, y + h - 2, gl, 1);
        g_line(s, x1, y + h - 2, x1 + 3, y + 2, 1);
        g_hl(s, x1 + 3, y + 2, x + w - 2 - x1 - 3, 1);
        break;
    }
    case PIC_EVUNI:                                     /* chips stacked on one note: as many waves, a little apart */
        for (i = 0; i < (ri < 1 ? 1 : ri > 8 ? 8 : ri); i++)
            g_hl(s, x + 1 + (i & 1), y + 1 + i * (h - 2) / 8, w - 3, 1);
        break;
    case PIC_LWAVE:                                     /* SINE, TRI, SQUARE, RANDOM */
        if (ri == 3) {
            const int seg = w / 6;
            for (i = 0; i < 6; i++) {
                const unsigned r = (unsigned)(i * 7 + (int)(ph * 8)) * 2654435761u;
                g_hl(s, x + i * seg, y + 1 + (int)((r >> 16) % (unsigned)(h - 2)), seg, 1);
            }
        } else
            wave(s, x, y, w, h, ri == 0 ? 3 : ri == 1 ? 2 : 1, ph, w > 40 ? 2.0f : 1.5f, 0, 0.5f, 1);
        break;
    case PIC_OCT2: ladder(s, x, y, w, h, v, 5); break;
    case PIC_OCTAVE: ladder(s, x, y, w, h, v, 8); break;
    case PIC_DETUNE:
        wave(s, x, y, w, h, 3, ph, 2, 0, 0.5f, 1);
        wave(s, x, y, w, h, 3, ph + v * 0.25f, 2 + v * 0.6f, 1, 0.5f, 1);
        break;
    case PIC_OSCMIX:
        wave(s, x, y, w / 2 - 2, h, 0, ph, 1, 0, 0.5f, 1 - v < 0.1f ? 0.1f : 1 - v);
        wave(s, x + w / 2 + 2, y, w / 2 - 2, h, 1, ph, 1, 1, 0.5f, v < 0.1f ? 0.1f : v);
        g_vl(s, x + w / 2, y, h, 1);
        break;
    case PIC_SUB:
        wave(s, x, y, w, h / 2, 0, ph, 3, 0, 0.5f, 1);
        wave(s, x, y + h / 2, w, h / 2, 3, ph / 2, 1, 0, 0.5f, v < 0.08f ? 0.08f : v);
        break;
    case PIC_NOISE: {
        unsigned r = (unsigned)(ph * 997) * 2654435761u + 1u;
        const int n = (int)(v * (float)(w * h) * 0.3f);
        for (i = 0; i < n; i++) {
            r = r * 1103515245u + 12345u;
            g_set(s, x + (int)((r >> 8) % (unsigned)w), y + (int)((r >> 20) % (unsigned)h), 1);
        }
        g_rect(s, x, y, w, h, 1);
        break;
    }
    case PIC_GLIDE: {
        const int a = x + 2 + (int)(v * (float)(w - 14));
        g_fill(s, x, y + h - 4, 6, 3, 1);
        g_line(s, x + 6, y + h - 3, a + 2, y + 2, 1);
        g_fill(s, a + 2, y + 1, w - (a - x) - 2, 3, 1);
        break;
    }
    case PIC_VEL:
        for (i = 0; i < 5; i++) {
            int hh = (int)((float)(h - 2) * (1 - v + v * (float)(i + 1) / 5.0f));
            hh = hh < 2 ? 2 : hh;
            g_fill(s, x + i * (w / 5) + 1, y + h - hh, w / 5 - 3 < 2 ? 2 : w / 5 - 3, hh, 1);
        }
        break;
    case PIC_LEVEL: wedge(s, x, y, w, h, v); break;
    case PIC_LRATE: wave(s, x, y, w, h, 3, ph * (1 + 4 * v), 0.6f + v * 4, 0, 0.5f, 1); break;
    case PIC_LPITCH: {
        const float cy = (float)m - sinf(ph * 6.2832f) * v * ((float)h / 2 - 3);
        wave(s, x, y, w, h, 3, ph, 1.5f, 1, 0.5f, v < 0.05f ? 0.05f : v);
        g_disc(s, x + w / 2, (int)cy, 2, 1);
        g_vl(s, x + w / 2 + 2, (int)cy - 6, 6, 1);
        break;
    }
    case PIC_LCUT: lp(s, x, y, w, h, 0.5f + 0.4f * v * sinf(ph * 6.2832f), 0.2f, 1); break;
    case PIC_PW: wave(s, x, y, w, h, 1, 0, 2, 0, 0.05f + 0.9f * v, 1); break;
    case PIC_START: {                                   /* a sample, the start marked, what is skipped inverted */
        const int st = x + (int)(v * (float)(w - 1));
        sample_shape(s, x, y, w, h);
        g_fill(s, st, y, 2, h, 1);
        if (st > x)
            g_inv(s, x, y, st - x, h);
        break;
    }
    case PIC_SLEN: case PIC_MODE: case PIC_REV: {       /* a sample, the part played; what is not, inverted */
        const float len = kind == PIC_SLEN ? v : kind == PIC_MODE ? (ri ? 0.45f : 1.0f) : 1.0f;
        const int en = x + 2 + (int)(len * (float)(w - 3));
        sample_shape(s, x, y, w, h);
        g_fill(s, x + 2, y, 2, h, 1);
        g_fill(s, en - 1, y, 2, h, 1);
        if (x + w - en - 1 > 0)
            g_inv(s, en + 1, y, x + w - en - 1, h);
        if (kind == PIC_REV) {
            if (ri) arrow(s, x + w - 3, y + 2, x + 2, 2);
            else arrow(s, x + 2, y + 2, x + w - 3, 2);
        }
        break;
    }
    case PIC_SNAP: {                                    /* a wave coming up through its middle line, and a mark standing where it crosses; solid when on */
        const int cx = x + w / 2;
        g_dots(s, x + 1, m, w - 2, 2);
        for (i = 0; i < w - 2; i++) {
            const int yy = m - (int)lroundf(sinf((float)(i - (w - 2) / 2) / (float)(w - 2) * 6.2832f) * (float)(h / 2 - 2));
            g_set(s, x + 1 + i, yy, 1);
        }
        if (ri) g_fill(s, cx - 1, y, 3, h, 1);
        else g_dash(s, cx, y, cx, y + h - 1, 2, 2, 1);
        break;
    }
    case PIC_FADEIN: case PIC_FADEOUT: {                /* a sample, and the slope it comes in by or goes out by: longer, the longer the fade */
        const int len = 2 + (int)(v * (float)(w - 6)), in = kind == PIC_FADEIN;
        sample_shape(s, x, y, w, h);
        for (i = 0; i < len; i++) {                     /* what the fade takes away, from the top and the bottom */
            const int cut = (h / 2) * (len - i) / len, cx = in ? x + i : x + w - 1 - i;
            g_fill(s, cx, y, 1, cut, 0);
            g_fill(s, cx, y + h - cut, 1, cut, 0);
        }
        g_line(s, in ? x : x + w - 1, m, in ? x + len : x + w - 1 - len, y, 1);
        break;
    }
    case PIC_PADFX: {                                   /* a pad's sound: so much into the box of effects, the rest past it */
        const int bx = x + w / 2 - 2, lv = (int)(v * (float)(h - 6));
        g_rect(s, bx, y + 1, 10, h - 2, 1);
        g_fill(s, bx + 2, y + h - 3 - lv, 6, lv, 1);
        arrow(s, x + 1, m, bx - 1, 2);
        g_dots(s, x + 1, y + h - 1, w - 2, 2);
        break;
    }
    case PIC_LOOPON: {                                  /* a loop: round and back in; solid when it is on */
        const int cx = x + w / 2, bw = w > 22 ? 20 : w - 2, bx = cx - bw / 2;
        g_rect(s, bx, y + 2, bw, h - 4, 1);
        g_fill(s, bx + bw / 2 - 2, y + 1, 5, 3, 0);
        arrow(s, bx + bw / 2 - 3, y + 2, bx + bw / 2 + 3, 2);
        if (ri)
            g_fill(s, bx + 3, y + 5, bw - 6, h - 10, 1);
        break;
    }
    case PIC_LOOPA: case PIC_LOOPB: {                   /* a sample, and one end of its loop: a bracket that opens towards the loop */
        const int at = x + 1 + (int)(v * (float)(w - 3));
        sample_shape(s, x, y, w, h);
        g_fill(s, at - 1, y, 3, h, 0);
        g_vl(s, at, y, h, 1);
        g_hl(s, kind == PIC_LOOPA ? at : at - 3, y, 4, 1);
        g_hl(s, kind == PIC_LOOPA ? at : at - 3, y + h - 1, 4, 1);
        break;
    }
    case PIC_FTYPE:                                     /* the filter's kind: nothing let through differently, the lows, the highs, a band */
        if (ri == 0) g_hl(s, x + 1, m, w - 2, 1), g_dots(s, x + 1, m + 3, w - 2, 3);
        else if (ri == 1) lp(s, x, y, w, h, 0.55f, 0.2f, 1);
        else if (ri == 2) {
            g_line(s, x + 1, y + h - 2, x + w / 2 - 2, y + 3, 1), g_line(s, x + 1, y + h - 3, x + w / 2 - 2, y + 2, 1);
            g_fill(s, x + w / 2 - 2, y + 2, w / 2, 2, 1);
        } else {
            g_line(s, x + 1, y + h - 2, x + w / 2, y + 2, 1), g_line(s, x + w / 2, y + 2, x + w - 2, y + h - 2, 1);
            g_line(s, x + 2, y + h - 2, x + w / 2, y + 3, 1), g_line(s, x + w / 2, y + 3, x + w - 3, y + h - 2, 1);
        }
        break;
    case PIC_TUNE: {                                    /* a ruler of semitones, the middle tall, the pitch marked */
        const int px = x + (int)(v * (float)(w - 5));
        for (i = 0; i < w; i += 2)
            g_vl(s, x + i, y + h - 3, 3, 1);
        g_vl(s, x + w / 2, y + 1, h - 1, 1);
        g_fill(s, px, y + h / 2 - 3, 5, 6, 1);
        break;
    }
    case PIC_PAN: {
        g_hl(s, x, m, w, 1);
        g_vl(s, x + w / 2, m - 3, 7, 1);
        g_disc(s, x + (int)(v * (float)(w - 6)) + 3, m, 3, 1);
        if (h >= 20) {
            g_text(s, x, y, "L", 1, 1);
            g_text(s, x + w - 5, y, "R", 1, 1);
        }
        break;
    }
    case PIC_LAYOUT: {                                  /* the pads as the track's layout lays them out: a root whole, a note of the scale a frame, any other a dot, a dead pad nothing */
        const int cw = w / 8 < 2 ? 2 : w / 8, rh = h / 4 < 2 ? 2 : h / 4;
        int r, c;
        (void)ri;
        if (m_pad_bend(&P.t[track & (FD_NT - 1)])) {    /* PAD BEND: the left column an arrow up, an arrow down, the middle marked (793) */
            const int mx = x + (cw - 1) / 2, b = y + 4 * rh - 2, a = cw > 4 ? 4 : 2;
            g_vl(s, mx, y, 4 * rh - 1, 1);
            for (r = 0; r < a; r++)
                g_set(s, mx - r, y + r, 1), g_set(s, mx + r, y + r, 1), g_set(s, mx - r, b - r, 1), g_set(s, mx + r, b - r, 1);
            g_hl(s, mx - a / 2, y + 2 * rh - 1, a + 1, 1);
        }
        for (r = 0; r < 4; r++)
            for (c = 0; c < 8; c++) {
                const int xx = x + c * cw, yy = y + (3 - r) * rh, p = c_pad_pitch(track, r * 8 + c);
                if (p < 0)
                    continue;
                if ((r && c_tanks(track)) || c_radio_pads(track)) g_rect(s, xx, yy, cw - 1, rh - 1, 1);     /* (BRACKISH's rows of shaking, feeding and dropping: no notes of a scale, 760; and BAD RECEPTION's, 808) */
                else if (((p - m_t_root(&P.t[track & (FD_NT - 1)])) % 12 + 12) % 12 == 0) g_fill(s, xx, yy, cw - 1, rh - 1, 1);
                else if (m_t_in_scale(&P.t[track & (FD_NT - 1)], p) && cw > 4 && rh > 4) g_rect(s, xx, yy, cw - 1, rh - 1, 1);
                else if (m_t_in_scale(&P.t[track & (FD_NT - 1)], p)) g_fill(s, xx, yy + (rh - 1) / 2, cw - 1, 1, 1);
                else g_set(s, xx + (cw - 1) / 2, yy + (rh - 1) / 2, 1);
            }
        break;
    }
    case PIC_KITLAY: {                                  /* a kit's pads: sixteen and the chosen one at sixteen strengths, or all thirty-two */
        const int cw = (w - 3) / 8 < 2 ? 2 : (w - 3) / 8, rh = h / 4 < 2 ? 2 : h / 4;
        int r, c;
        for (r = 0; r < 4; r++)
            for (c = 0; c < 8; c++) {
                const int xx = x + c * cw + (c >= 4 ? 3 : 0), yy = y + r * rh, k = (3 - r) * 4 + (c - 4);
                if (c < 4 || ri == LK_BOTH)
                    g_fill(s, xx, yy, cw - 1, rh - 1, 1);
                else if (ri == LK_LAYERS) {             /* the chosen pad's layers: the lower two rows choose one (whole), the upper two play the pad at eight pitches (a dot) */
                    if (r >= 2) g_fill(s, xx, yy, cw - 1, rh - 1, 1);
                    else g_fill(s, xx + (cw - 1) / 2 - (cw > 3), yy + (rh - 1) / 2 - (rh > 3), cw > 3 ? 2 : 1, rh > 3 ? 2 : 1, 1);
                }
                else if (ri == LK_PITCH) {              /* a pitch: a line the higher the higher; the pad's own, whole */
                    if (k + C.pbase[track & (FD_NT - 1)] == 0) g_fill(s, xx, yy, cw - 1, rh - 1, 1);
                    else g_hl(s, xx, yy + rh - 2 - k * (rh - 2) / 15, cw - 1, 1);
                }
                else {                                  /* a strength: a bar the taller the harder */
                    const int bh = 1 + k * (rh - 2) / 15;
                    g_fill(s, xx, yy + rh - 1 - bh, cw - 1, bh, 1);
                }
            }
        break;
    }
    case PIC_KEY: case PIC_SCALE: {
        uint8_t on[12];
        for (i = 0; i < 12; i++)
            on[i] = kind == PIC_KEY ? (uint8_t)(i == ((ri % 12) + 12) % 12) : (uint8_t)m_t_in_scale(&P.t[track & (FD_NT - 1)], 60 + i);
        keys(s, x, y, w, h, on);
        break;
    }
    case PIC_MICRO: {                                   /* the step's line, the note early or late of it */
        const int off = (int)((v - 0.5f) * (float)(w - 12));
        vdots(s, x + w / 2, y, h, 2);
        g_fill(s, x + w / 2 + off - 4, m - 3, 9, 7, 1);
        break;
    }
    case PIC_RATCH: {                                   /* one step struck n times: whole dots each, one between */
        const int n = ri < 1 ? 1 : ri > 8 ? 8 : ri, bw = (w - (n - 1)) / n, off = (w - (n * bw + n - 1)) / 2;
        for (i = 0; i < n; i++)
            g_fill(s, x + off + i * (bw + 1), y + 3, bw, h - 6, 1);
        break;
    }
    case PIC_BITS: case PIC_REDUX: case PIC_DRIVE: {    /* a wave as an effect leaves it: on fewer levels, each sample held for longer, or its tops flattened */
        const int levels = 1 + (int)lroundf((1 - v) * 6), hold = 1 + (int)lroundf(v * (float)(w / 5));
        const float gain = 1 + v * 9;
        int prev = m;
        for (i = 0; i < w; i++) {
            const int k = kind == PIC_REDUX ? i - i % hold : i;
            float a = sinf(6.2832f * 1.5f * (float)k / (float)(w - 1));
            int yy;
            if (kind == PIC_BITS && v > 0.02f)
                a = (float)lroundf(a * (float)levels) / (float)levels;
            if (kind == PIC_DRIVE)
                a = tanhf(a * gain) / tanhf(gain);
            yy = m - (int)lroundf(a * (float)(h / 2 - 1));
            if (i) g_vl(s, x + i, yy < prev ? yy : prev, (yy < prev ? prev - yy : yy - prev) + 1, 1);
            else g_set(s, x, yy, 1);
            prev = yy;
        }
        break;
    }
    case PIC_HOLES: {                                   /* a sound with holes in it: more of them, and wider, as it is turned up */
        static const uint8_t AT[5] = { 20, 58, 82, 39, 4 };     /* where each falls, in hundredths of the way across */
        const int n = (int)lroundf(v * 5), gw = 2 + (int)(v * (float)w / 10);
        g_fill(s, x, m - 1, w, 3, 1);
        for (i = 0; i < n; i++)
            g_fill(s, x + AT[i] * (w - gw) / 100, m - 1, gw, 3, 0);
        break;
    }
    case PIC_REPEAT: {                                  /* five pieces of a sound; turned up, more of them are the first one over again */
        static const int8_t PIECE[5] = { 8, 4, 10, 6, 3 };
        const int n = (int)lroundf(v * 4), bw = (w - 4) / 5;
        for (i = 0; i < 5; i++) {
            const int hh = (i >= 1 && i <= n ? PIECE[0] : PIECE[i]) * (h - 2) / 10;
            g_fill(s, x + i * (bw + 1), y + h - 1 - hh, bw, hh, 1);
        }
        break;
    }
    case PIC_CHANCE: {                                  /* a die rolling, and the percentage beside it */
        static const uint8_t PIP[7][7] = { { 0 }, { 1, 4 }, { 2, 0, 8 }, { 3, 0, 4, 8 }, { 4, 0, 2, 6, 8 },
                                           { 5, 0, 2, 4, 6, 8 }, { 6, 0, 2, 3, 5, 6, 8 } };
        const int small = w < 40, ds = small ? 9 : (h - 1 < 13 ? h - 1 : 13) - 1, roll = (int)(ph * 12);
        const int face = (roll * 5 + 2) % 6 + 1, dy = y + (h - ds - 1) / 2 + (roll & 1), q = (ds - 3) / 4 + 1;
        const int ps = ds >= 11 ? 2 : 1;
        char pc[8];
        int gx, k;
        snprintf(pc, sizeof pc, "%d%%", ri < 0 ? 0 : ri);       /* (a step's chance is 1 at least; STUTTER's, MIDI CHANCE's and a grain's can be 0, and say so) */
        if (ds + 3 + g_textw(pc, 1) > w)                /* 100% beside the die is wider than a page's icon */
            snprintf(pc, sizeof pc, "%d", ri < 0 ? 0 : ri);
        gx = x + (w - (ds + 3 + g_textw(pc, 1))) / 2;
        g_rect(s, gx, dy, ds, ds, 1);
        for (k = 1; k <= PIP[face][0]; k++) {
            const int c = PIP[face][k] % 3, r = PIP[face][k] / 3;
            const int px = c == 0 ? gx + q : c == 1 ? gx + ds / 2 : gx + ds - 1 - q;
            const int py = r == 0 ? dy + q : r == 1 ? dy + ds / 2 : dy + ds - 1 - q;
            g_fill(s, px, py, ps, ps, 1);
        }
        g_text(s, gx + ds + 3, y + (h - 7) / 2, pc, 1, 1);
        break;
    }
    case PIC_COND: {                                    /* a:b: b boxes, box a filled : b boxes all filled */
        int a, b, k, cur;
        cond_ab(ri, &a, &b);
        if (!b) {                                       /* none: every pass; the named ones: dithered passes */
            const int ns = 4;
            for (k = 0; k < ns; k++) {
                int cx, cw;
                cell(x, w, ns, k, &cx, &cw);
                if (ri <= 0) g_fill(s, cx, y + 3, cw, h - 6, 1);
                else {
                    g_rect(s, cx, y + 3, cw, h - 6, 1);
                    g_dith(s, cx, y + 3, cw, h - 6);
                }
            }
            break;
        }
        {
            const int gw = (w - 5) / 2, bh = h < 16 ? h - 3 : h - 6, top = y + (h - bh) / 2 - 1;
            const float bw = (float)gw / (float)b;
            cur = (int)(ph * (float)b * 2) % b;
            for (k = 0; k < b; k++) {
                const int xl = (int)((float)x + (float)k * bw), xr = (int)((float)(x + gw + 5) + (float)k * bw);
                const int ww = (int)bw - 1 < 2 ? 2 : (int)bw - 1;
                if (k + 1 == a) g_fill(s, xl, top, ww, bh, 1);
                else g_rect(s, xl, top, ww, bh, 1);
                g_fill(s, xr, top, ww, bh, 1);
                if (k == cur)
                    g_hl(s, xl, top + bh + 1, ww, 1);
            }
            g_set(s, x + gw + 2, top + bh / 3, 1);
            g_set(s, x + gw + 2, top + 2 * bh / 3, 1);
        }
        break;
    }
    case PIC_FUNC: case PIC_DIR: {                      /* a sign above, the steps under, the playhead as it moves */
        const int ns = w >= 48 ? 8 : 4, t = (int)(ph * (float)ns * 2);
        int cur, ay, hd, f = ri;
        if (kind == PIC_DIR)                            /* FORWARD, REVERSE, PENDULUM, RANDOM as functions */
            f = ri == 0 ? FN_FORWARD : ri == 1 ? FN_REVERSE : ri == 2 ? FN_FLIP : FN_RANDOM;
        switch (f) {
        case FN_RESTART: case FN_JUMP: case FN_JUMPPG: cur = t % (ns * 3 / 4); break;
        case FN_REVERSE: cur = ns - 1 - t % ns; break;
        case FN_FLIP: cur = (t / ns) % 2 == 0 ? t % ns : ns - 1 - t % ns; break;
        case FN_RANDOM: case FN_RNDFN: cur = (t * 5 + 3) % ns; break;
        case FN_LEAP: cur = (t * 2) % ns; break;
        case FN_REPEAT: cur = (t / 2) % ns; break;
        default: cur = t % ns; break;
        }
        sign_steps(s, x, y, w, h, cur, ns, &ay, &hd);
        switch (f) {
        case FN_RESTART: case FN_JUMP: case FN_JUMPPG:
            arrow(s, x + w - 3, ay, x + 2, hd);
            g_vl(s, x, ay - hd, 2 * hd + 1, 1);
            break;
        case FN_REVERSE: arrow(s, x + w - 3, ay, x + 2, hd); break;
        case FN_FORWARD: case FN_LEAP: arrow(s, x + 2, ay, x + w - 3, hd); break;
        case FN_FLIP:                                   /* one line, a solid head at each end */
            g_line(s, x + 2 + hd, ay, x + w - 3 - hd, ay, 1);
            head_tri(s, x + 2, ay, -1, hd);
            head_tri(s, x + w - 3, ay, 1, hd);
            break;
        case FN_RANDOM: case FN_RNDFN: dots3(s, x + w / 2 - 6, ay); break;
        case FN_REPEAT: g_rect(s, x + w / 2 - 6, ay - hd, 12, 2 * hd + 1, 1); break;
        default: g_dots(s, x, ay, w, 3); break;
        }
        break;
    }
    case PIC_AMOUNT: {
        const int e = (int)((v - 0.5f) * (float)(w - 4));
        g_hl(s, x, m, w, 1);
        g_vl(s, x + w / 2, y + 2, h - 4, 1);
        if (e > 0) g_fill(s, x + w / 2, m - 3, e, 7, 1);
        else if (e < 0) g_fill(s, x + w / 2 + e, m - 3, -e, 7, 1);
        break;
    }
    case PIC_LENGTH: {
        const int l = (int)(v * (float)(w - 1));
        for (i = 0; i < 8; i++)
            g_vl(s, x + i * w / 8, y + h - 4, 4, 1);
        g_fill(s, x, y + 4, l < 3 ? 3 : l, h - 10, 1);
        break;
    }
    case PIC_SLIDE:
        g_fill(s, x, y + h - 6, w / 3, 4, 1);
        g_fill(s, x + 2 * w / 3, y + 2, w / 3, 4, 1);
        if (ri) {
            g_line(s, x + w / 3, y + h - 5, x + 2 * w / 3, y + 3, 1);
            g_line(s, x + w / 3, y + h - 4, x + 2 * w / 3, y + 4, 1);
        }
        break;
    case PIC_SPEED: {                                   /* a playhead over the steps, as fast as the speed */
        static const float SP[8] = { 1 / 16.f, 1 / 8.f, 1 / 4.f, 1 / 2.f, 3 / 4.f, 1, 1.5f, 2 };
        const float sp = SP[(ri % 8 + 8) % 8];
        const int cur = (int)(ph * 16 * sp) % 8;
        for (i = 0; i < 8; i++) {
            int cx, cw;
            cell(x, w, 8, i, &cx, &cw);
            if (i == cur) g_fill(s, cx, y + h / 2 - 3, cw, 7, 1);
            else g_rect(s, cx, y + h / 2 - 3, cw, 7, 1);
        }
        arrow(s, x + 1, y + 2, x + 1 + (int)(sp / 2 * (float)(w - 4)) + 3, 2);
        break;
    }
    case PIC_FEEL: {                                    /* four even, or three in the time of four */
        const int n = ri ? 3 : 4, r = (w / n < h ? w / n : h) / 3;
        for (i = 0; i < n; i++)
            g_disc(s, x + (int)(((float)i + 0.5f) * (float)w / (float)n), m, r < 2 ? 2 : r, 1);
        break;
    }
    case PIC_LOOPLEN: {
        const int e = x + (int)(v * (float)(w - 1));
        for (i = 0; i < 16; i++)
            g_fill(s, x + i * w / 16, m, w / 16 - 1 < 1 ? 1 : w / 16 - 1, 3, 1);
        g_hl(s, x, y + 2, e - x, 1);
        g_vl(s, x, y + 2, 5, 1);
        g_vl(s, e, y + 2, 5, 1);
        break;
    }
    case PIC_MIXLEVEL: {                                /* the track's meter, live, lying down; the level a mark */
        const float mt = track >= 0 ? d_meter(track) : 0;
        const int lv = (int)(sqrtf(mt > 1 ? 1 : mt) * (float)(w - 4));
        g_rect(s, x, m - 4, w, 9, 1);
        g_fill(s, x + 2, m - 2, lv, 5, 1);
        g_fill(s, x + 1 + (int)(v * (float)(w - 4)), y, 2, h, 1);
        break;
    }
    /* The routes (docs/M0-AUDIT.md 47). What travels is at one end: a wave for sound, a note for notes. Where it goes
     * to or comes from is at the other: a square with a track's number or M for the master; a round plug for MIDI,
     * its pins in it while it is in use; a jack for the sound coming in. The arrow between is there when the route is */
    case PIC_RT_OUT: case PIC_RT_NOTES: {
        const int bw = 9, bh = 11, bx = x + w - bw - 1, by = y + (h - bh) / 2;
        char n[2] = { ri <= 0 ? (kind == PIC_RT_OUT ? 'M' : '-') : (char)('0' + (ri > 9 ? 9 : ri)), 0 };
        if (kind == PIC_RT_OUT)
            g_line(s, x, m, x + 2, m - 3, 1), g_line(s, x + 2, m - 3, x + 5, m + 3, 1), g_line(s, x + 5, m + 3, x + 7, m, 1);
        else
            g_fill(s, x + 1, m + 1, 4, 3, 1), g_vl(s, x + 4, m - 5, 7, 1), g_hl(s, x + 4, m - 5, 3, 1);
        if (ri > 0 || kind == PIC_RT_OUT)
            arrow(s, x + 10, m, bx - 2, 2);
        g_rect(s, bx, by, bw, bh, 1);
        g_text(s, bx + 2, by + 2, n, 1, 1);
        break;
    }
    case PIC_RT_MOUT: case PIC_RT_MIN: {
        const int out = kind == PIC_RT_MOUT, r = 5, cx = out ? x + w - r - 2 : x + r + 1, nx = out ? x + 1 : x + w - 8;
        const int on = out ? ri > 0 : 1;
        for (i = 0; i < 40; i++) {                      /* the plug's rim */
            const float a = (float)i * 6.2831853f / 40.0f;
            g_set(s, cx + (int)lroundf(cosf(a) * (float)r), m + (int)lroundf(sinf(a) * (float)r), 1);
        }
        if (out ? ri > 0 : ri > 0)                      /* its pins: a channel is set */
            g_set(s, cx - 3, m + 1, 1), g_set(s, cx - 2, m + 3, 1), g_set(s, cx, m + 4, 1), g_set(s, cx + 2, m + 3, 1), g_set(s, cx + 3, m + 1, 1);
        g_fill(s, nx, m + 1, 4, 3, 1), g_vl(s, nx + 3, m - 5, 7, 1), g_hl(s, nx + 3, m - 5, 3, 1);
        if (on) {
            if (out) arrow(s, x + 10, m, cx - r - 2, 2);
            else if (ri > 0) arrow(s, cx + r + 2, m, nx - 2, 2);
            else {                                      /* played from outside only while it is the chosen track: a broken arrow */
                for (i = cx + r + 2; i < nx - 4; i += 3)
                    g_set(s, i, m, 1);
                head_tri(s, nx - 2, m, 1, 2);
            }
        }
        break;
    }
    case PIC_RT_IN: {                                   /* the jack the sound comes in by, an arrow, the track's sound; L or R over the arrow for one side */
        g_fill(s, x, m - 2, 6, 5, 1), g_fill(s, x + 6, m - 1, 3, 3, 1), g_hl(s, x + 9, m, 2, 1);
        g_line(s, x + w - 9, m, x + w - 7, m - 3, 1), g_line(s, x + w - 7, m - 3, x + w - 4, m + 3, 1), g_line(s, x + w - 4, m + 3, x + w - 2, m, 1);
        if (ri > 0) {
            arrow(s, x + 13, m, x + w - 11, 2);
            if (ri > 1) {
                char n[2] = { ri == 2 ? 'L' : 'R', 0 };
                if (h >= 17)
                    g_text(s, x + 13, y, n, 1, 1);
            }
        }
        break;
    }
    case PIC_ENTER: {                                   /* the track's way to the mix, a line, with its four places for an effect on it:
                                                           one this pad passes is solid, one it goes round is outlined, a place with
                                                           no effect in it is a dot. An arrow comes down where the pad joins: into
                                                           the first effect it passes, or onto the bare line past the last */
        const int n = m_insert_n(&P.t[track & (FD_NT - 1)]), u = (w - 6) / FD_NINS, bh = h >= 17 ? 6 : 4, by = y + h - 2 - bh;
        const int e = ri < 0 ? 0 : ri > n ? n : ri, cx = x + 1 + e * u + (e < FD_NINS ? (u - 2) / 2 : 2), tip = by - 2;
        g_hl(s, x, y + h - 1, w, 1);
        for (i = 0; i < FD_NINS; i++) {
            const int bx = x + 1 + i * u;
            if (i >= n) g_fill(s, bx + (u - 2) / 2 - 1, by + bh / 2 - 1, 2, 2, 1);
            else if (i >= e) g_fill(s, bx, by, u - 2, bh, 1);
            else g_rect(s, bx, by, u - 2, bh, 1);
        }
        if (tip - 3 > y)
            g_vl(s, cx, y, tip - 3 - y, 1);
        g_hl(s, cx - 2, tip - 2, 5, 1), g_hl(s, cx - 1, tip - 1, 3, 1), g_set(s, cx, tip, 1);
        break;
    }
    case PIC_CHOKE: {                                   /* a pad; in a choke group it is struck through, and the group's number stands beside it */
        const int ps = h < 11 ? h - 2 : 9, px = x + 3, py = y + (h - ps) / 2;
        g_rect(s, px, py, ps, ps, 1);
        if (ri > 0) {
            char num[2] = { (char)('0' + (ri > 9 ? 9 : ri)), 0 };
            g_fill(s, px + 2, py + 2, ps - 4, ps - 4, 1);
            g_line(s, px - 2, py + ps + 1, px + ps + 1, py - 2, 1);
            g_line(s, px - 1, py + ps + 1, px + ps + 2, py - 2, 0);
            g_text(s, x + w - 9, y + (h - 7) / 2, num, 1, 1);
        } else
            g_hl(s, x + w - 9, m, 5, 1);
        break;
    }
    case PIC_SEND1: case PIC_SEND2: case PIC_SEND3: {   /* a bar filled as far, flowing into the return's box, which has its letter */
        const int bw = 9, bh = 11, by = y + (h - bh) / 2, bx = x + w - bw, lw = w - bw - 5;
        const int th = h - 4 < 7 ? h - 4 : 7, ty = y + (h - th) / 2, fw = (int)(v * (float)(lw - 2));
        char n[2] = { (char)('A' + kind - PIC_SEND1), 0 };
        int k;
        g_rect(s, bx, by, bw, bh, 1);
        g_text(s, bx + 2, by + 2, n, 1, 1);
        g_rect(s, x, ty, lw, th, 1);
        g_fill(s, x + 1, ty + 1, fw, th - 2, 1);
        if (fw > 3)
            for (k = -4; k < fw; k += 4) {
                const int gx = x + 1 + k + (int)(ph * 4 * (1 + 2 * v)) % 4;
                if (gx >= x + 1 && gx < x + 1 + fw)
                    g_vl(s, gx, ty + 2, th - 4, 0);
            }
        g_hl(s, x + lw, ty + th / 2, 4, 1);
        g_set(s, x + lw + 3, ty + th / 2 - 1, 1);
        g_set(s, x + lw + 3, ty + th / 2 + 1, 1);
        break;
    }
    default:                                            /* a plain bar: nothing should use it */
        g_rect(s, x, m - 3, w, 7, 1);
        g_fill(s, x + 1, m - 2, (int)(v * (float)(w - 2)), 5, 1);
        break;
    }
}

/* the icon on the knob card: drawn at 62 x 13, each dot doubled, at (2, 18) */
void fd_icon_big(gfx *s, int kind, float v, float raw, float ph, int track)
{
    static gfx tmp;
    int i, j;
    g_clear(&tmp);
    fd_icon(&tmp, kind, 0, 0, 62, 13, v, raw, ph, track);
    for (j = 0; j < 14; j++)
        for (i = 0; i < 63; i++)
            if (g_get(&tmp, i, j))
                g_fill(s, 2 + 2 * i, 18 + 2 * j, 2, 2, 1);
}
