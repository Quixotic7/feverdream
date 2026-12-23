/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* REVERB's rooms. The left and the right go in apart, each through its low and high cut into a line that holds the
 * predelay. From there two things are heard: a few early reflections, and the late field, a feedback network of eight
 * delay lines (Jot's: each line's gain a turn is what lets the middle fall by 60 dB in DECAY's seconds, whatever its
 * length; mixed by a Hadamard matrix, which neither adds nor takes energy). In each line's loop is an all-pass, so the
 * echoes multiply from the first turn, and two shelves that let the lows and the highs die in their own times. Four
 * short all-passes a side stand before the network, and what comes out of them is heard at once: a hit has its room
 * from the first milliseconds. The lines' lengths wander by a few frames, each its own way, so nothing rings.
 *
 * A room (HALL, ROOM, PLATE ..) is a row of ROOMS. When the room, its SIZE, DIFFUSE or EARLY changes, the old and the
 * new are read side by side and crossed over in 46 ms, PREDELAY too: nothing glides, so nothing bends in pitch, and what a turned
 * knob costs is bounded: one crossing at a time, the next beginning where the last ended. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "verb.h"

#define MS (FD_SR / 1000.0f)
#define FADE (1.0f / 2048)

typedef struct {
    float line[VB_N], ap[VB_N], dif[VB_ND], et[2][VB_NE], eg[VB_NE];   /* milliseconds at SIZE 50; levels */
    float apg, difg;            /* how much the loops' and the first all-passes spread */
    float early, soon, inner;   /* levels: the reflections, the spread input itself, the taps inside the lines */
    float hf, sway, gain;       /* where the highs' shelf turns over, Hz; how far MOD moves the lines, frames; its level beside the others' */
} room_t;
static const room_t ROOMS[VB_ROOMS] = {
    /* HALL */    { { 31.7f, 37.9f, 43.3f, 49.1f, 54.7f, 61.3f, 67.9f, 74.3f }, { 7.3f, 8.9f, 10.7f, 12.1f, 13.9f, 15.1f, 17.3f, 19.1f }, { 4.77f, 3.59f, 12.73f, 9.31f },
                    { { 11.3f, 17.9f, 24.1f, 33.7f, 41.9f, 53.3f, 29.3f, 47.7f }, { 12.7f, 16.3f, 26.9f, 31.1f, 44.3f, 51.1f, 27.7f, 49.9f } }, { 0.80f, -0.62f, 0.55f, 0.44f, -0.37f, 0.30f, 0.35f, -0.25f },
                    0.55f, 0.70f, 0.50f, 0.35f, 0.55f, 4200, 14, 2.63f },
    /* ROOM */    { { 9.7f, 11.9f, 13.7f, 16.1f, 18.7f, 21.1f, 23.9f, 26.9f }, { 2.9f, 3.5f, 4.1f, 4.7f, 5.3f, 6.1f, 6.7f, 7.7f }, { 1.93f, 2.71f, 4.19f, 5.87f },
                    { { 2.3f, 4.1f, 6.7f, 9.1f, 12.7f, 17.3f, 7.9f, 14.3f }, { 2.9f, 3.7f, 7.3f, 8.3f, 13.9f, 16.1f, 6.1f, 15.1f } }, { 0.85f, 0.70f, -0.60f, 0.48f, 0.38f, -0.28f, 0.42f, 0.30f },
                    0.52f, 0.66f, 0.85f, 0.45f, 0.45f, 5200, 7, 1.33f },
    /* PLATE */   { { 23.3f, 28.1f, 32.9f, 37.3f, 42.1f, 47.9f, 53.9f, 58.7f }, { 5.9f, 7.1f, 8.3f, 9.7f, 11.3f, 12.7f, 14.3f, 15.7f }, { 1.79f, 2.53f, 3.89f, 6.13f },
                    { { 1.9f, 3.1f, 4.7f, 6.1f, 7.9f, 9.7f, 3.7f, 7.1f }, { 2.3f, 2.9f, 5.3f, 5.9f, 8.3f, 9.1f, 4.1f, 6.7f } }, { 0.5f, -0.45f, 0.4f, -0.35f, 0.3f, -0.25f, 0.3f, -0.25f },
                    0.62f, 0.74f, 0.0f, 0.80f, 0.70f, 7500, 9, 2.32f },
    /* CHAMBER */ { { 15.1f, 18.7f, 21.7f, 25.3f, 29.9f, 34.1f, 38.3f, 44.9f }, { 4.3f, 5.3f, 6.7f, 7.3f, 8.9f, 9.7f, 11.3f, 12.7f }, { 2.57f, 3.37f, 7.13f, 5.23f },
                    { { 5.3f, 8.9f, 12.1f, 15.7f, 21.1f, 27.1f, 13.3f, 23.9f }, { 6.1f, 8.3f, 13.1f, 14.9f, 22.3f, 25.7f, 11.9f, 24.7f } }, { 0.90f, 0.72f, 0.60f, -0.50f, 0.40f, 0.32f, 0.45f, -0.32f },
                    0.55f, 0.68f, 0.70f, 0.40f, 0.50f, 3400, 9, 1.76f },
    /* STUDIO */  { { 12.1f, 14.9f, 17.9f, 20.3f, 23.3f, 26.3f, 30.7f, 34.3f }, { 3.7f, 4.3f, 5.3f, 5.9f, 6.7f, 7.9f, 8.9f, 9.7f }, { 2.11f, 2.99f, 4.73f, 6.47f },
                    { { 7.9f, 11.9f, 16.1f, 19.9f, 23.9f, 30.1f, 14.9f, 26.9f }, { 8.9f, 11.3f, 17.3f, 18.7f, 25.1f, 28.9f, 14.1f, 27.7f } }, { 0.55f, 0.45f, -0.40f, 0.33f, 0.28f, -0.22f, 0.28f, 0.20f },
                    0.52f, 0.68f, 0.55f, 0.30f, 0.45f, 4600, 6, 2.29f },
    /* CLOUD */   { { 41.3f, 49.7f, 57.1f, 64.3f, 72.1f, 80.3f, 88.7f, 97.9f }, { 11.9f, 14.3f, 16.7f, 19.1f, 21.7f, 24.3f, 26.9f, 29.3f }, { 6.31f, 8.87f, 13.9f, 15.1f },
                    { { 19.1f, 29.3f, 41.9f, 53.9f, 67.3f, 73.7f, 47.7f, 61.1f }, { 21.7f, 27.7f, 43.7f, 51.7f, 65.9f, 72.1f, 46.1f, 59.3f } }, { 0.40f, -0.36f, 0.33f, 0.30f, -0.27f, 0.24f, 0.25f, -0.22f },
                    0.62f, 0.75f, 0.25f, 0.10f, 0.35f, 3000, 20, 3.94f },
};
/* which line each side is heard from: its own side's first, and the later turns from all. Rows of the same matrix the
 * lines are mixed by, so the two sides have nothing in common on average */
static const float OUTL[VB_N] = { 1, 0.45f, -1, -0.45f, 1, 0.45f, -1, -0.45f }, OUTR[VB_N] = { 0.45f, 1, 0.45f, 1, -0.45f, -1, -0.45f, -1 };
static const float TAPL[VB_N] = { 0, -1, 0.7f, 0, 0, 1, -0.7f, 0 }, TAPR[VB_N] = { -1, 0, 0, 0.7f, 1, 0, 0, -0.7f };
static const float INNER[VB_N] = { 0.43f, 0.37f, 0.29f, 0.31f, 0.23f, 0.21f, 0.17f, 0.19f };

static float u01(float v) { return v > 0 ? v < 1 ? v : 1 : 0; }      /* (not a number: 0) */
static float emap(float lo, float hi, float v) { return lo * powf(hi / lo, u01(v)); }
float vb_seconds(float decay) { return emap(0.2f, 12, decay); }

float vb_early(int mode, float size, int k, float *level)
{
    const room_t *r = &ROOMS[mode < 0 || mode >= VB_ROOMS ? 0 : mode];
    *level = fabsf(r->eg[k & (VB_NE - 1)]) * (r->early > 0 ? 1 : 0);
    return r->et[0][k & (VB_NE - 1)] * (0.55f + 0.9f * u01(size));
}
static int whole(float ms, int most) { const int n = (int)(ms * MS + 0.5f) | 1; return n < VB_MAXN + 1 ? VB_MAXN + 1 : n > most ? most : n; }
static void make(vb_geo *g, const vb_set *s)
{
    int m = (int)(s->mode + 0.5f), i, c;
    const room_t *r = &ROOMS[m < 0 || m >= VB_ROOMS ? 0 : m];
    const float sz = 0.55f + 0.9f * u01(s->size), df = u01(s->diffuse), er = u01(s->early);
    for (i = 0; i < VB_N; i++) {
        g->line[i] = (float)whole(r->line[i] * sz, VB_LINE - VB_MAXN - 64);
        g->tap[i] = (float)whole(r->line[i] * sz * INNER[i], VB_LINE - VB_MAXN - 64);
        g->ap[i] = whole(r->ap[i] * sz, VB_AP - VB_MAXN - 1);
    }
    for (c = 0; c < 2; c++) {
        for (i = 0; i < VB_ND; i++)                     /* (the right's a little longer than the left's; SIZE moves these half as far) */
            g->dif[c][i] = whole(r->dif[i] * (0.5f + 0.5f * sz) * (c ? 1.057f : 1), VB_DIF - VB_MAXN - 1);
        for (i = 0; i < VB_NE; i++)
            g->et[c][i] = (int)(r->et[c][i] * sz * MS), g->eg[c][i] = r->eg[i];
        g->ed[c][0] = whole(1.61f + 0.13f * (float)c, VB_DIF - VB_MAXN - 1), g->ed[c][1] = whole(2.57f - 0.17f * (float)c, VB_DIF - VB_MAXN - 1);
    }
    /* DIFFUSE 75 is the room as voiced. EARLY 50 too: under it the reflections go, over it they come forward and the late field goes back */
    g->difg = r->difg * (df < 0.75f ? 0.25f + df : 1 + (df - 0.75f) * 0.32f), g->apg = r->apg * (df < 0.75f ? 0.4f + 0.8f * df : 1 + (df - 0.75f) * 0.32f);
    g->pre = 1 + (int)(u01(s->pre) * 8820);
    g->early = r->early * (er < 0.5f ? 2 * er : 1 + (er - 0.5f) * 1.2f), g->late = er < 0.5f ? 1 : 1 - (er - 0.5f) * 1.4f;
    g->soon = r->soon * g->late, g->inner = r->inner * g->late;
}

static inline float noise(vb_state *z)                  /* -1..1 */
{
    z->rng = z->rng * 1664525u + 1013904223u;
    return (float)(int32_t)z->rng * (1.0f / 2147483648.0f);
}
/* what is too quiet to be anything is nothing: a tail ends in silence itself, not in numbers a processor is slow with */
static inline float nil(float v) { return fabsf(v) < 1e-15f ? 0 : v; }
/* n frames through an all-pass of len frames (len > n, so all it reads was written before). hold: what its delay keeps
 * of a sound: 1, or inside the lines' loops what DECAY leaves after that many frames (Dahl and Jot's absorbent all-pass).
 * So every frame of delay anywhere in a loop costs the same, and every pitch dies in the same time: none is left ringing */
static void allpass(float *restrict b, int mask, int w, int len, int len2, float f0, float f1, float g, float hold, const float *restrict in, float *restrict out, int n)
{
    int i;
    if (len2 == len || f0 >= 1)
        for (i = 0; i < n; i++) {
            const float y = hold * b[(w + i - len2) & mask], v = nil(in[i] - g * y);
            b[(w + i) & mask] = v, out[i] = y + g * v;
        }
    else
        for (i = 0; i < n; i++) {
            const float a = b[(w + i - len) & mask], y = hold * (a + (b[(w + i - len2) & mask] - a) * (f0 + (f1 - f0) * (float)i / (float)n)), v = nil(in[i] - g * y);
            b[(w + i) & mask] = v, out[i] = y + g * v;
        }
}
/* n frames read d0..d1 frames behind, between frames: through four points, so a line that wanders keeps its highs */
static void slide(const float *restrict b, int w, float d0, float d1, float *restrict out, int n)
{
    const float st = (d1 - d0) / (float)n;
    int i;
    for (i = 0; i < n; i++) {
        const float d = d0 + st * (float)i;
        const int k = (int)d, at = w + i - k;
        const float t = d - (float)k, y0 = b[(at + 1) & (VB_LINE - 1)], y1 = b[at & (VB_LINE - 1)], y2 = b[(at - 1) & (VB_LINE - 1)], y3 = b[(at - 2) & (VB_LINE - 1)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        out[i] = ((c3 * t + c2) * t + c1) * t + y1;
    }
}
static void hpass(float f0, float *c)                   /* two poles, Butterworth: b0 b1 b2 a1 a2 */
{
    const float w = 2 * 3.14159265f * f0 / FD_SR, cs = cosf(w), al = sinf(w) * 0.70710678f, a0 = 1 + al;
    c[0] = (1 + cs) * 0.5f / a0, c[1] = -(1 + cs) / a0, c[2] = c[0], c[3] = -2 * cs / a0, c[4] = (1 - al) / a0;
}

void vb_run(vb_state *z, const vb_set *s, const float *l, const float *r, float *ol, float *or_, int n)
{
    float x[2][VB_MAXN], e[2][VB_MAXN], q[VB_N][VB_MAXN], hc[5], late[2][VB_MAXN], one[VB_MAXN];
    const float *src[2];
    const float sec = vb_seconds(s->decay), bass = emap(0.4f, 1.6f, s->bass), treb = 1 - 0.85f * u01(s->damp);
    const float lpc = 1 - expf(-2 * 3.14159265f * emap(1000, 20000, s->hicut) / FD_SR);
    const float rel = expf(-1.0f / (emap(0.05f, 1.5f, s->release) * FD_SR)), duck = u01(s->duck);
    const room_t *rm = &ROOMS[(int)(s->mode + 0.5f) < 0 || (int)(s->mode + 0.5f) >= VB_ROOMS ? 0 : (int)(s->mode + 0.5f)];
    const float loc = 1 - expf(-2 * 3.14159265f * 220 / FD_SR), hic = 1 - expf(-2 * 3.14159265f * (z->on ? z->hf : rm->hf) / FD_SR), sway = u01(s->mod) * rm->sway;
    const float key[5] = { s->mode, s->size, s->diffuse, s->early, s->pre };
    /* a longer tail holds more of what goes in: half of that is taken back, so DECAY makes the room longer and only a little louder */
    const float gain = rm->gain * powf(2.0f / sec, 0.25f), wid = u01(s->width) * 2;
    float f1, sway1, gain1, wid1;
    int i, c, k;
    src[0] = l, src[1] = r;
    if (n <= 0 || n > VB_MAXN)
        return;
    if (!z->on) {
        make(&z->a, s), z->b = z->a, z->fade = 1, z->sway = sway, z->hf = rm->hf, z->gain = gain, z->wid = wid, z->dg = 1, z->on = 1, z->rng = 0x5eed;
        memcpy(z->key, key, sizeof key);
        for (k = 0; k < VB_N; k++)
            z->m1[k] = noise(z), z->mt[k] = (float)k / VB_N, z->g[k] = -1;
    }
    if (z->fade >= 1 && memcmp(z->key, key, sizeof key)) {
        z->a = z->b, make(&z->b, s), z->fade = 0;
        memcpy(z->key, key, sizeof key);
    }
    f1 = z->fade + (float)n * FADE > 1 ? 1 : z->fade + (float)n * FADE;
    {                                                   /* these go a twelfth of the way a stretch of 64: there in a twentieth of a second */
        const float go = (float)n * (1.0f / 768);
        sway1 = z->sway + (sway - z->sway) * go, gain1 = z->gain + (gain - z->gain) * go, wid1 = z->wid + (wid - z->wid) * go, z->hf += (rm->hf - z->hf) * go;
    }
    const float fm = 0.5f * (z->fade + f1);             /* (the levels cross in steps of a stretch, under a tenth of a dB each) */
#define CROSS(m) (z->a.m + (z->b.m - z->a.m) * fm)
#define AT(m, f) (z->a.m + (z->b.m - z->a.m) * (f))
    const float back0 = 0.5f * AT(late, z->fade), back1 = (0.5f * AT(late, f1) - back0) / (float)n;
    /* what comes in: its low and high cut, into the line that holds the predelay */
    hpass(emap(20, 1000, s->locut), hc);
    for (c = 0; c < 2; c++)
        for (i = 0; i < n; i++) {
            float v = src[c][i];
            if (s->locut > 0.0005f) {
                const float y = hc[0] * v + z->hp[c][0];
                z->hp[c][0] = hc[1] * v - hc[3] * y + z->hp[c][1], z->hp[c][1] = hc[2] * v - hc[4] * y, v = y;
            }
            z->lp[c][0] += lpc * (v - z->lp[c][0]), z->lp[c][1] += lpc * (z->lp[c][0] - z->lp[c][1]);
            z->pre[c][(z->w + i) & (VB_PRE - 1)] = nil(z->lp[c][1]);
        }
    for (c = 0; c < 2; c++)
        for (k = 0; k < 2; k++)
            z->hp[c][k] = nil(z->hp[c][k]), z->lp[c][k] = nil(z->lp[c][k]);
    for (c = 0; c < 2; c++) {
        const float *p = z->pre[c];
        const int a = z->a.pre, b = z->b.pre;
        for (i = 0; i < n; i++) {
            const float u = p[(z->w + i - a) & (VB_PRE - 1)], v = p[(z->w + i - b) & (VB_PRE - 1)];
            x[c][i] = u + (v - u) * (z->fade + (f1 - z->fade) * (float)i / (float)n);
        }
    }
    /* the early reflections: six of its own side, two of the other */
    memset(e, 0, sizeof e);
    if (z->a.early > 0 || z->b.early > 0) {
        for (c = 0; c < 2; c++)
            for (k = 0; k < VB_NE; k++) {
                const float *p = z->pre[k < 6 ? c : 1 - c];
                const int ta = z->a.pre + z->a.et[c][k], tb = z->b.pre + z->b.et[c][k];
                const float ga = z->a.eg[c][k] * z->a.early, gb = z->b.eg[c][k] * z->b.early;
                if (z->fade >= 1)
                    for (i = 0; i < n; i++)
                        e[c][i] += gb * p[(z->w + i - tb) & (VB_PRE - 1)];
                else
                    for (i = 0; i < n; i++) {
                        const float f = z->fade + (f1 - z->fade) * (float)i / (float)n;
                        e[c][i] += ga * (1 - f) * p[(z->w + i - ta) & (VB_PRE - 1)] + gb * f * p[(z->w + i - tb) & (VB_PRE - 1)];
                    }
            }
        for (c = 0; c < 2; c++)
            for (k = 0; k < 2; k++) {
                allpass(z->ed[c][k], VB_DIF - 1, z->w, z->b.ed[c][k], z->b.ed[c][k], 1, 1, 0.5f, 1, e[c], one, n);
                memcpy(e[c], one, sizeof(float) * (size_t)n);
            }
    }
    /* each side spread before the network */
    for (c = 0; c < 2; c++)
        for (k = 0; k < VB_ND; k++) {
            allpass(z->dif[c][k], VB_DIF - 1, z->w, z->a.dif[c][k], z->b.dif[c][k], z->fade, f1, CROSS(difg) * (k < 2 ? 1 : 0.86f), 1, x[c], one, n);
            memcpy(x[c], one, sizeof(float) * (size_t)n);
        }
    {                                                   /* heard at once */
        const float so = AT(soon, z->fade), so1 = (AT(soon, f1) - so) / (float)n, ex = AT(inner, z->fade), ex1 = (AT(inner, f1) - ex) / (float)n;
        for (c = 0; c < 2; c++)
            for (i = 0; i < n; i++)
                late[c][i] = e[c][i] + x[c][i] * (so + so1 * (float)i);
        /* the taps inside the lines: the network is heard before its shortest turn is over */
        for (k = 0; k < VB_N; k++) {
            const float *p = z->line[k], tl = TAPL[k] * 0.5f, tr = TAPR[k] * 0.5f;
            const int ta = (int)z->a.tap[k], tb = (int)z->b.tap[k];
            for (i = 0; i < n; i++) {
                float v = p[(z->w + i - tb) & (VB_LINE - 1)];
                if (z->fade < 1) {
                    const float u = p[(z->w + i - ta) & (VB_LINE - 1)];
                    v = u + (v - u) * (z->fade + (f1 - z->fade) * (float)i / (float)n);
                }
                v *= ex + ex1 * (float)i, late[0][i] += v * tl, late[1][i] += v * tr;
            }
        }
    }
    /* the eight lines */
    for (k = 0; k < VB_N; k++) {
        const float turn = (CROSS(line[k]) + (float)z->a.ap[k] + (float)(z->b.ap[k] - z->a.ap[k]) * fm) / FD_SR;
        const float gm = powf(10, -3 * turn / sec), gl = powf(10, -3 * turn / (sec * bass)), gh = powf(10, -3 * turn / (sec * (treb < 1 ? treb : 1)));
        const float hold = powf(10, -3 * ((float)z->a.ap[k] + (float)(z->b.ap[k] - z->a.ap[k]) * fm) / FD_SR / sec);      /* the all-pass's share of the loss, in it */
        const float top = (gl > gm ? gl : gm) / hold, kl = gl > gm ? 1 : gl / gm, km = gl > gm ? gm / gl : 1, kh = gh / gm;
        const float st = (float)n / ((1.1f + 0.23f * (float)k) * FD_SR);
        float t0 = z->mt[k], t1 = t0 + st, d0, d1, lo = z->lo[k], hi = z->hi[k];
        if (t1 >= 1) {                                  /* the wander: from one place to another, chosen as it goes, along a smooth curve */
            z->m0[k] = z->m1[k], z->m1[k] = noise(z), t0 = 0, t1 = 0;
        }
        z->mt[k] = t1;
        d0 = z->sway * (1 + z->m0[k] + (z->m1[k] - z->m0[k]) * t0 * t0 * (3 - 2 * t0)), d1 = sway1 * (1 + z->m0[k] + (z->m1[k] - z->m0[k]) * t1 * t1 * (3 - 2 * t1));
        slide(z->line[k], z->w, z->b.line[k] + d0, z->b.line[k] + d1, q[k], n);
        if (z->fade < 1) {
            slide(z->line[k], z->w, z->a.line[k] + d0, z->a.line[k] + d1, one, n);
            for (i = 0; i < n; i++)
                q[k][i] = one[i] + (q[k][i] - one[i]) * (z->fade + (f1 - z->fade) * (float)i / (float)n);
        }
        if (z->g[k] < 0)
            z->g[k] = top;
        for (i = 0; i < n; i++) {                       /* its loss this turn: the middle's, the lows', the highs' */
            const float g = z->g[k] + (top - z->g[k]) * (float)(i + 1) / (float)n;
            float v = q[k][i];
            lo += loc * (v - lo), v = km * v + (kl - km) * lo;
            hi += hic * (v - hi), v = kh * v + (1 - kh) * hi;
            q[k][i] = nil(v * g);
        }
        z->g[k] = top, z->lo[k] = nil(lo), z->hi[k] = nil(hi);
        allpass(z->ap[k], VB_AP - 1, z->w, z->a.ap[k], z->b.ap[k], z->fade, f1, CROSS(apg), hold, q[k], one, n);
        memcpy(q[k], one, sizeof(float) * (size_t)n);
        for (i = 0; i < n; i++)
            one[i] *= back0 + back1 * (float)i, late[0][i] += OUTL[k] * one[i], late[1][i] += OUTR[k] * one[i];
    }
    /* mixed, and back in with what is new: the left into the even lines, the right into the odd */
    for (i = 0; i < n; i++) {
        const float a0 = q[0][i] + q[1][i], a1 = q[0][i] - q[1][i], a2 = q[2][i] + q[3][i], a3 = q[2][i] - q[3][i], a4 = q[4][i] + q[5][i], a5 = q[4][i] - q[5][i], a6 = q[6][i] + q[7][i], a7 = q[6][i] - q[7][i];
        const float b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3, b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7, h = 0.35355339f;
        const int at = (z->w + i) & (VB_LINE - 1);
        const float xl = x[0][i] * 0.5f, xr = x[1][i] * 0.5f;
        z->line[0][at] = (b0 + b4) * h + xl, z->line[1][at] = (b1 + b5) * h + xr, z->line[2][at] = (b2 + b6) * h - xl, z->line[3][at] = (b3 + b7) * h - xr;
        z->line[4][at] = (b0 - b4) * h + xl, z->line[5][at] = (b1 - b5) * h - xr, z->line[6][at] = (b2 - b6) * h + xl, z->line[7][at] = (b3 - b7) * h + xr;
    }
    /* out: DECAY's level, WIDTH, and DUCK, which hears what comes in, not what is late */
    for (i = 0; i < n; i++) {
        const float t = (float)(i + 1) / (float)n, g = z->gain + (gain1 - z->gain) * t, wd = z->wid + (wid1 - z->wid) * t, a = late[0][i], b = late[1][i], m = (a + b) * 0.5f, d = (a - b) * 0.5f * wd;
        float dk = 1;
        if (duck > 0 || z->dg < 0.9999f) {
            const float p = fabsf(l[i]) > fabsf(r[i]) ? fabsf(l[i]) : fabsf(r[i]);
            z->env = p > z->env ? z->env + (p - z->env) * 0.01f : p + (z->env - p) * rel;
            z->dg += (1 / (1 + duck * 24 * z->env) - z->dg) * 0.004f, dk = z->dg;
        }
        ol[i] = (m + d) * g * dk, or_[i] = (m - d) * g * dk;
    }
    z->gain = gain1, z->wid = wid1, z->sway = sway1, z->fade = f1;
    z->w = (z->w + n) & (VB_PRE - 1);
    if (!(z->line[0][(z->w - 1) & (VB_LINE - 1)] == z->line[0][(z->w - 1) & (VB_LINE - 1)]))      /* (it was given something that is not a number: afresh) */
        memset(z, 0, sizeof *z);
}
