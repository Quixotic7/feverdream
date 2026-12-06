/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The effects. A track has a chain of up to four; the project has two returns fed by the tracks' sends, and a master
 * with drive and glue. Every kind of effect is written to the device interface (device.h): a block of state and a
 * call that is handed it. Their values come from the tables in devices.c.
 *
 * An effect's state is the device's own (docs/M0-AUDIT.md 22). It is found by the device's instance id, not by where
 * the device sits, so moving an effect in its chain moves nothing and loses nothing, and two of a kind anywhere are
 * two. The thread that makes the sound reads a plan: for every place an effect can sit, which kind is there and
 * where its state is. The plan is looked over at every stretch and changed only where the project has changed.
 *
 * Small states (a filter's, a compressor's) are kept here, one ready for every place. Large ones (a delay's two
 * megabytes, a reverb's, a chorus's) are taken from memory when the device is made, by a thread that may take the
 * time (x_provide), and handed over; one of each large kind is kept ready, so a new delay is usually there at once.
 * Until an effect's state has come it lets the sound pass. Nothing here takes memory on the thread that makes the
 * sound, and nothing is freed there: what is let go is put by for d_trash_empty. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "elasti_fx.h"

#define MAXN 64
#define PI 3.14159265358979f
#define DLN (1 << 18)           /* the delay: six seconds a side */
#define NCOMB 8
#define CMAX 2600
#define PREN 8820               /* the reverb's predelay: up to 200 ms */
#define CHN 2048

static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }

/* ------------------------------------------------------------------ the kinds of effect */
typedef struct { float ic1[2], ic2[2], hold[2], ph, lp[2], env, gain, bq[3][2][2]; } ins_t;    /* what the small ones keep */
typedef struct { float buf[2][CHN], ph; int w; } chor_t;
typedef struct { float dl[2][DLN], lp[2], time; int w; } delay_t;
typedef struct { float comb[2][NCOMB][CMAX], clp[2][NCOMB], ap[2][2][600], pre[PREN]; int ci[2][NCOMB], api[2][2], prew; } reverb_t;
/* LOFI's: buf is the sound as it came in, written only while nothing is frozen, so that a frozen piece stays as it was */
#define LFN 65536               /* a second and a half a side: a quarter note, down to 41 beats a minute */
typedef struct {
    float buf[2][LFN], hold[2], sph, mph, shut;         /* shut: how far a hole has closed the sound off, 0 not at all (so a fresh one is open) */
    uint32_t rng;
    int w;                      /* where the next frame goes in buf */
    int fz_at, fz_len, fz_pos, fz_left;     /* frozen: the piece's first frame, its length, where in it we are, frames still to play of it */
    int drop_left;              /* frames left of the hole we are in */
} lofi_t;

/* the equaliser's three filters (Robert Bristow-Johnson's forms), each as b0 b1 b2 a1 a2 with a0 divided out */
static void bq_shelf(float f0, float db, int high, float *c)
{
    const float A = powf(10.0f, db / 40.0f), w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) * 0.5f * 1.41421356f, sq = 2 * sqrtf(A) * al, s = high ? -1.0f : 1.0f;
    const float a0 = (A + 1) + s * (A - 1) * cs + sq;
    c[0] = A * ((A + 1) - s * (A - 1) * cs + sq) / a0, c[1] = s * 2 * A * ((A - 1) - s * (A + 1) * cs) / a0, c[2] = A * ((A + 1) - s * (A - 1) * cs - sq) / a0;
    c[3] = -s * 2 * ((A - 1) + s * (A + 1) * cs) / a0, c[4] = ((A + 1) + s * (A - 1) * cs - sq) / a0;
}
static void bq_peak(float f0, float db, float q, float *c)
{
    const float A = powf(10.0f, db / 40.0f), w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) / (2 * q), a0 = 1 + al / A;
    c[0] = (1 + al * A) / a0, c[1] = -2 * cs / a0, c[2] = (1 - al * A) / a0, c[3] = -2 * cs / a0, c[4] = (1 - al / A) / a0;
}


static void drive_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* DRIVE, TONE, MIX, LEVEL */
    ins_t *z = state;
    float *ch[2];
    const float g = 1.0f + p[0] * p[0] * 40.0f, norm = 1.0f / tanhf(g > 4 ? 4 : g);
    const float tc = 1.0f - expf(-2 * PI * expmap(400, 20000, p[1]) / FD_SR), out = p[3] * p[3] * 1.5625f;
    int i, c;
    (void)x;
    ch[0] = l, ch[1] = r;
    for (c = 0; c < 2; c++)
        for (i = 0; i < n; i++) {
            const float v = ch[c][i], y = tanhf(v * g) * norm;
            z->lp[c] += (y - z->lp[c]) * tc;
            ch[c][i] = (v + (z->lp[c] - v) * p[2]) * out;
        }
}
static void crush_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* BITS, RATE, MIX */
    ins_t *z = state;
    const float q = powf(2.0f, 1.0f + 15.0f * (1.0f - p[0])), step = expmap(1.0f, 0.01f, p[1]);
    int i;
    (void)x;
    for (i = 0; i < n; i++) {
        z->ph += step;
        if (z->ph >= 1) {
            z->ph -= 1;
            z->hold[0] = floorf(l[i] * q + 0.5f) / q, z->hold[1] = floorf(r[i] * q + 0.5f) / q;
        }
        l[i] += (z->hold[0] - l[i]) * p[2], r[i] += (z->hold[1] - r[i]) * p[2];
    }
}
static void filter_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* CUTOFF, RESONANCE, TYPE: low, band, high */
    ins_t *z = state;
    float *ch[2];
    const float g = tanf(PI * expmap(30, 18000, p[0]) / FD_SR), kq = 2.0f - 1.94f * p[1];
    const float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
    const int type = (int)p[2];
    int i, c;
    (void)x;
    ch[0] = l, ch[1] = r;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < n; i++) {
            const float v = ch[c][i], v3 = v - z->ic2[c], v1 = a1 * z->ic1[c] + a2 * v3, v2 = z->ic2[c] + a2 * z->ic1[c] + a3 * v3;
            z->ic1[c] = 2 * v1 - z->ic1[c], z->ic2[c] = 2 * v2 - z->ic2[c];
            ch[c][i] = type == 0 ? v2 : type == 1 ? v1 : v - kq * v1 - v2;
        }
        if (!(z->ic1[c] == z->ic1[c]) || fabsf(z->ic1[c]) > 100.0f)
            z->ic1[c] = z->ic2[c] = 0;
    }
}
static void comp_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* THRESH, RATIO, RELEASE, GAIN: both sides held back together */
    ins_t *z = state;
    const float thr = 0.004f * powf(250.0f, p[0]), slope = 1.0f / (p[1] < 1 ? 1 : p[1]) - 1.0f, makeup = powf(16.0f, p[3]);
    const float att = expf(-1.0f / (0.004f * FD_SR)), rel = expf(-1.0f / (0.001f * expmap(20, 1000, p[2]) * FD_SR));
    int i;
    (void)x;
    for (i = 0; i < n; i++) {
        const float a = fabsf(l[i]), b = fabsf(r[i]), pk = a > b ? a : b;
        float gn = 1;
        z->env = pk + (z->env - pk) * (pk > z->env ? att : rel);
        if (z->env > thr)
            gn = powf(z->env / thr, slope);
        z->gain = gn;
        l[i] *= gn * makeup, r[i] *= gn * makeup;
    }
    if (!(z->env == z->env))
        z->env = 0;
}
static float comp_meter(const void *state) { return ((const ins_t *)state)->gain; }
static void eq_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* LOW, MID, FREQ, HIGH */
    ins_t *z = state;
    float *ch[2], cf[3][5];
    int i, c, b;
    (void)x;
    ch[0] = l, ch[1] = r;
    bq_shelf(150.0f, (p[0] - 0.5f) * 30.0f, 0, cf[0]);
    bq_peak(expmap(200, 6000, p[2]), (p[1] - 0.5f) * 30.0f, 0.9f, cf[1]);
    bq_shelf(5000.0f, (p[3] - 0.5f) * 30.0f, 1, cf[2]);
    for (c = 0; c < 2; c++)
        for (b = 0; b < 3; b++) {
            float s1 = z->bq[b][c][0], s2 = z->bq[b][c][1];
            for (i = 0; i < n; i++) {
                const float v = ch[c][i], y = cf[b][0] * v + s1;
                s1 = cf[b][1] * v - cf[b][3] * y + s2, s2 = cf[b][2] * v - cf[b][4] * y;
                ch[c][i] = y;
            }
            if (!(s1 == s1) || fabsf(s1) > 1e6f)
                s1 = s2 = 0;
            z->bq[b][c][0] = s1, z->bq[b][c][1] = s2;
        }
}
static void trem_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* RATE, DEPTH, SPREAD: the right side up to half a turn behind the left */
    ins_t *z = state;
    const float inc = expmap(0.2f, 24.0f, p[0]) / FD_SR, depth = p[1] * 0.5f, spread = p[2] * 0.5f;
    int i;
    (void)x;
    for (i = 0; i < n; i++) {
        l[i] *= 1.0f - depth * (1.0f - cosf(2 * PI * z->ph));
        r[i] *= 1.0f - depth * (1.0f - cosf(2 * PI * (z->ph + spread)));
        z->ph += inc;
        if (z->ph >= 1)
            z->ph -= 1;
    }
}
static void gate_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{                                                       /* RATE, DEPTH, WIDTH, SMOOTH: open for WIDTH of every pulse, by the clock */
    static const float PER[6] = { 1, 2, 3, 4, 6, 8 };   /* pulses a quarter note */
    ins_t *z = state;
    const float per = PER[(int)(p[0] + 0.5f) % 6], depth = p[1], width = 0.05f + 0.9f * p[2];
    const float co = 1.0f - expf(-1.0f / (FD_SR * (0.0003f + 0.03f * p[3] * p[3])));
    const double inc = (double)x->bpm / 60.0 / FD_SR * per;
    double ph = x->beats * per;
    int i;
    ph -= floor(ph);
    for (i = 0; i < n; i++) {
        z->env += ((ph < width ? 1.0f : 1.0f - depth) - z->env) * co;
        l[i] *= z->env, r[i] *= z->env;
        if ((ph += inc) >= 1)
            ph -= 1;
    }
}
static float gate_meter(const void *state) { return ((const ins_t *)state)->env; }

/* LOFI: BITS, DRIVE, REDUX, DROP, MOD RATE, MOD DEPTH, FREEZE, FRZ TIME (devices.c). The sound passes them in this
 * order: the freeze, the overdrive, fewer samples and fewer levels, the sine, the holes. What happens by chance (when
 * a piece freezes and for how long, where a hole falls) comes from numbers the device makes for itself from a fixed
 * beginning, so the same project plays the same twice */
static float lofi_rand(lofi_t *z)
{
    if (!z->rng)
        z->rng = 0x2545F491u;
    z->rng ^= z->rng << 13, z->rng ^= z->rng >> 17, z->rng ^= z->rng << 5;
    return (float)(z->rng >> 8) * (1.0f / 16777216.0f);
}
static void lofi_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    static const float PIECE[8] = { 0, 1.0f / 16, 1.0f / 8, 1.0f / 6, 1.0f / 4, 1.0f / 3, 1.0f / 2, 1 };   /* FRZ TIME in quarter notes; 0: by chance */
    lofi_t *z = state;
    const int bits = 16 - (int)(p[0] + 0.5f), choice = (int)(p[7] + 0.5f) & 7;
    /* fewer levels: each is the middle of its step, so that one bit is still a wave (two levels, a square) and not silence;
     * what is all but nothing stays nothing, or silence would hiss */
    const float q = bits >= 16 ? 0 : powf(2.0f, (float)(bits < 1 ? 1 : bits) - 1.0f);
    const float g = 1.0f + p[1] * p[1] * 40.0f, norm = 1.0f / tanhf(g > 4 ? 4 : g), wet = p[1] * 8.0f > 1 ? 1 : p[1] * 8.0f;
    const float step = expmap(1.0f, 0.01f, p[2]);
    const float minc = expmap(1.0f, 4000.0f, p[4]) / FD_SR, depth = p[5];
    const float dstart = p[3] * p[3] * 10.0f / FD_SR, dco = 1.0f - expf(-1.0f / (FD_SR * 0.0015f));
    const float fstart = p[6] * p[6] * 5.0f / FD_SR, beat = 60.0f / (x->bpm > 20 ? x->bpm : 120.0f) * FD_SR;
    int i;
    for (i = 0; i < n; i++) {
        float v[2], m = 1;
        int c;
        /* the freeze: now and then the piece that just went by is played again, several times over */
        if (z->fz_left <= 0) {
            z->buf[0][z->w] = l[i], z->buf[1][z->w] = r[i];
            z->w = (z->w + 1) & (LFN - 1);
            v[0] = l[i], v[1] = r[i];
            if (fstart > 0 && lofi_rand(z) < fstart) {
                const int k = choice ? choice : 1 + (int)(lofi_rand(z) * 6.999f);
                int len = (int)(PIECE[k] * beat);
                len = len < 64 ? 64 : len > LFN - 1 ? LFN - 1 : len;
                z->fz_len = len, z->fz_at = (z->w - len) & (LFN - 1), z->fz_pos = 0;
                z->fz_left = len * (2 + (int)(lofi_rand(z) * (1.0f + p[6] * 5.0f)));
            }
        } else {
            const int at = (z->fz_at + z->fz_pos) & (LFN - 1), edge = z->fz_pos < z->fz_len - 1 - z->fz_pos ? z->fz_pos : z->fz_len - 1 - z->fz_pos;
            const float fade = edge >= 32 ? 1.0f : (float)edge / 32.0f;    /* each turn of the piece begins and ends at nothing: no click where they join */
            v[0] = z->buf[0][at] * fade, v[1] = z->buf[1][at] * fade;
            if (++z->fz_pos >= z->fz_len)
                z->fz_pos = 0;
            z->fz_left--;
        }
        /* the overdrive */
        if (wet > 0)
            for (c = 0; c < 2; c++)
                v[c] += (tanhf(v[c] * g) * norm - v[c]) * wet;
        /* fewer samples, and fewer levels for each to be at */
        z->sph += step;
        if (z->sph >= 1) {
            z->sph -= 1;
            for (c = 0; c < 2; c++)
                z->hold[c] = q <= 0 ? v[c] : fabsf(v[c]) < 0.002f ? 0 : (floorf(v[c] * q) + 0.5f) / q;
        }
        /* the sine it is multiplied by */
        if (depth > 0) {
            m = 1.0f - depth + depth * sinf(2 * PI * z->mph);
            if ((z->mph += minc) >= 1)
                z->mph -= 1;
        }
        /* the holes */
        if (z->drop_left > 0)
            z->drop_left--;
        else if (dstart > 0 && lofi_rand(z) < dstart)
            z->drop_left = (int)(FD_SR * (0.008f + lofi_rand(z) * (0.02f + 0.35f * p[3])));
        z->shut += ((z->drop_left > 0 ? 1.0f : 0.0f) - z->shut) * dco;
        l[i] = z->hold[0] * m * (1.0f - z->shut), r[i] = z->hold[1] * m * (1.0f - z->shut);
    }
}
/* what it is doing now, for a picture of it: 0 in a hole, a half a frozen piece playing, 1 the sound passing */
static float lofi_meter(const void *state)
{
    const lofi_t *z = state;
    return z->shut > 0.5f && z->drop_left > 0 ? 0.0f : z->fz_left > 0 ? 0.5f : 1.0f;
}
/* The chorus: two taps a side that drift against each other, beside the sound itself. RATE, DEPTH, and how much of
 * them: on a track that is MIX, on a return its level, which has the returns' law */
static void chorus_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    chor_t *z = state;
    const float rate = expmap(0.05f, 6, p[0]), depth = p[1] * 300.0f, gain = x->wet_only ? p[2] * p[2] * 1.5625f : p[2] * p[2];
    int i, c;
    for (i = 0; i < n; i++) {
        const float in[2] = { l[i], r[i] };
        z->ph += rate / FD_SR;
        if (z->ph >= 1) z->ph -= 1;
        z->buf[0][z->w] = in[0], z->buf[1][z->w] = in[1];
        for (c = 0; c < 2; c++) {
            const float d = 400.0f + depth * (1 + sinf(2 * PI * (z->ph + (float)c * 0.25f))), rp = (float)z->w - d + CHN;
            const int i0 = (int)rp;
            const float fr = rp - (float)i0, y = z->buf[c][i0 & (CHN - 1)] + (z->buf[c][(i0 + 1) & (CHN - 1)] - z->buf[c][i0 & (CHN - 1)]) * fr;
            (c ? r : l)[i] = x->wet_only ? y * gain : in[c] + y * gain;
        }
        z->w = (z->w + 1) & (CHN - 1);
    }
}
static const float DL_STEPS[9] = { 0.5f, 2.0f / 3.0f, 1, 4.0f / 3.0f, 2, 3, 4, 6, 8 };       /* in 16th notes */
static const int COMB[NCOMB] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, AP[2] = { 556, 441 };
/* The delay, in time with the tempo: one side feeds the other as WIDTH opens. TIME, FEEDBACK, TONE, WIDTH, and how
 * much of the echoes */
static void delay_run(void *state, const float *f, const fd_fxctx *x, float *l, float *r, int n)
{
    delay_t *z = state;
    const int ti = (int)f[0];
    const float want = DL_STEPS[ti < 0 ? 0 : ti > 8 ? 8 : ti] * 15.0f / x->bpm * FD_SR;
    const float fb = f[1] * 0.95f, tc = 1.0f - expf(-2 * PI * expmap(300, 18000, f[2]) / FD_SR);
    const float w = f[3], lvl = f[4] * f[4] * 1.5625f;
    int i;
    if (z->time < 1)
        z->time = want;
    for (i = 0; i < n; i++) {
        const float in0 = l[i], in1 = r[i];
        float a, b, d;
        int i0;
        z->time += (want - z->time) * 0.0004f;          /* a change of time bends, never clicks */
        d = z->time > DLN - 4 ? DLN - 4 : z->time;
        i0 = (z->w - (int)d + DLN) & (DLN - 1);
        a = z->dl[0][i0], b = z->dl[1][i0];
        z->lp[0] += (a - z->lp[0]) * tc, z->lp[1] += (b - z->lp[1]) * tc;
        z->dl[0][z->w] = in0 + (z->lp[0] * (1 - w) + z->lp[1] * w) * fb;
        z->dl[1][z->w] = in1 * (1 - w) + (z->lp[1] * (1 - w) + z->lp[0] * w) * fb;
        z->w = (z->w + 1) & (DLN - 1);
        if (x->wet_only)
            l[i] = a * lvl, r[i] = b * lvl;
        else
            l[i] = in0 + a * lvl, r[i] = in1 + b * lvl;
    }
}
/* The reverb: eight combs a side into two all-passes. SIZE, DECAY, DAMP, PREDELAY, and how much of it */
static void reverb_run(void *state, const float *f, const fd_fxctx *x, float *l, float *r, int n)
{
    reverb_t *z = state;
    const float size = 0.6f + 0.9f * f[0], fb = 0.72f + 0.265f * f[1], damp = 0.05f + 0.8f * f[2];
    const int pre = 1 + (int)(f[3] * (PREN - 2));
    const float lvl = f[4] * f[4] * 1.5625f * 0.12f;
    int i, c, k;
    for (i = 0; i < n; i++) {
        const float in = z->pre[(z->prew - pre + PREN) % PREN], dry[2] = { l[i], r[i] };
        z->pre[z->prew] = (dry[0] + dry[1]) * 0.5f;
        z->prew = (z->prew + 1) % PREN;
        for (c = 0; c < 2; c++) {
            float out = 0;
            for (k = 0; k < NCOMB; k++) {
                const int len = (int)((float)(COMB[k] + c * 23) * size) < CMAX ? (int)((float)(COMB[k] + c * 23) * size) : CMAX - 1;
                float *b = z->comb[c][k];
                const float y = b[z->ci[c][k] % len];
                z->clp[c][k] = y * (1 - damp) + z->clp[c][k] * damp;
                b[z->ci[c][k] % len] = in + z->clp[c][k] * fb;
                z->ci[c][k] = (z->ci[c][k] + 1) % len;
                out += y;
            }
            for (k = 0; k < 2; k++) {
                float *b = z->ap[c][k];
                const int len = AP[k] + c * 23;
                const float y = b[z->api[c][k]];
                b[z->api[c][k]] = out + y * 0.5f;
                z->api[c][k] = (z->api[c][k] + 1) % len;
                out = y - out;
            }
            (c ? r : l)[i] = x->wet_only ? out * lvl : dry[c] + out * lvl;
        }
    }
}

static const fd_fxclass C_DRIVE = { DT_DRIVE, sizeof(ins_t), drive_run, 0 }, C_CRUSH = { DT_CRUSH, sizeof(ins_t), crush_run, 0 };
static const fd_fxclass C_FILTER = { DT_FILTER, sizeof(ins_t), filter_run, 0 }, C_COMP = { DT_COMP, sizeof(ins_t), comp_run, comp_meter };
static const fd_fxclass C_EQ = { DT_EQ, sizeof(ins_t), eq_run, 0 }, C_TREM = { DT_TREM, sizeof(ins_t), trem_run, 0 };
static const fd_fxclass C_GATE = { DT_GATE, sizeof(ins_t), gate_run, gate_meter }, C_LOFI = { DT_LOFI, sizeof(lofi_t), lofi_run, lofi_meter };
/* the three large ones: each is one kind of effect whether it sits in a track's chain or on a return */
static const fd_fxclass C_CHORUS = { DT_CHORUS, sizeof(chor_t), chorus_run, 0 }, C_DELAY = { DT_DELAY, sizeof(delay_t), delay_run, 0 };
static const fd_fxclass C_REVERB = { DT_REVERB, sizeof(reverb_t), reverb_run, 0 };
static const fd_fxclass *const BY_INS[IN_N] = { 0, &C_DRIVE, &C_CRUSH, &C_FILTER, &C_COMP, &C_EQ, &C_TREM, &C_CHORUS, &C_GATE, &C_DELAY, &C_REVERB, &C_LOFI,
    &ECF_CLASS[0], &ECF_CLASS[1], &ECF_CLASS[2], &ECF_CLASS[3], &ECF_CLASS[4], &ECF_CLASS[5], &ECF_CLASS[6], &ECF_CLASS[7], &ECF_CLASS[8], &ECF_CLASS[9], &ECF_CLASS[10], &ECF_CLASS[11], &ECF_CLASS[12], &ECF_CLASS[13], &ECF_CLASS[14], &ECF_CLASS[15], &ECF_CLASS[16] };
static const fd_fxclass *const BY_RET[3] = { &C_DELAY, &C_REVERB, &C_CHORUS };
static const int RET_BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE };       /* where each kind's values begin in the returns' row */

/* ------------------------------------------------------------------ whose state is where */
#define NPLACE (FD_NT * FD_NINS + 2)                    /* every place an effect can sit: the tracks' chains and the two returns */
#define SMALL 128                                       /* a state this size or less is kept here, one for every place */
#define NSPARE 4
typedef struct { uint32_t id; const fd_fxclass *cls; void *st; } fx_at;
static fx_at INST[NPLACE];                              /* the devices that have state: id 0 is a free row */
static fx_at PLI[FD_NT][FD_NINS], PLR[2];               /* the plan: what the thread that makes the sound reads */
typedef union { uint8_t b[SMALL]; double align; } slab_t;
static slab_t SLAB[NPLACE];
static uint8_t g_slab[NPLACE];
static int g_waiting;
_Static_assert(sizeof(ins_t) <= SMALL, "a small effect's state does not fit its place");

static int large(const fd_fxclass *c) { return c->state_size > SMALL; }
static void *state_take(const fd_fxclass *c)
{
    int i;
    if (large(c))
        return pool_take(pool_of(c->state_size));      /* made ready by another thread (pool.c); 0: not yet */
    for (i = 0; i < NPLACE; i++)
        if (!g_slab[i]) {
            g_slab[i] = 1;
            return SLAB[i].b;                           /* cleared when it was let go */
        }
    return 0;
}
void (*x_drop_hook)(const struct fd_fxclass *c, void *state);     /* 0, or: told of a state about to be let go (the page's bridge to a device from outside) */
static void state_drop(const fx_at *q)
{
    if (x_drop_hook)
        x_drop_hook(q->cls, q->st);
    if (large(q->cls))
        d_trash(q->st);                                 /* freed by a thread that may take the time */
    else {
        const int i = (int)((slab_t *)q->st - SLAB);
        memset(SLAB[i].b, 0, SMALL);
        g_slab[i] = 0;
    }
}
/* one place of the plan: the device the project has there. 1: the place changed */
static int place(fx_at *q, uint32_t id, const fd_fxclass *cls)
{
    int i, free_row = -1;
    if (!cls)
        id = 0;
    if (q->id == id && q->cls == cls && (q->st || !id))
        return 0;
    {
        const int was = q->id != id || q->cls != cls;
        q->id = id, q->cls = cls, q->st = 0;
        if (!id)
            return was;
        for (i = 0; i < NPLACE; i++) {
            if (INST[i].id == id && INST[i].cls == cls) {       /* it has state already: it only moved */
                q->st = INST[i].st;
                return 1;
            }
            if (!INST[i].id && free_row < 0)
                free_row = i;
        }
        if (free_row < 0 || !(q->st = state_take(cls))) {       /* its state has not come yet: asked for again at the next stretch */
            g_waiting = 1;
            return was;
        }
        INST[free_row].id = id, INST[free_row].cls = cls, INST[free_row].st = q->st;
        return 1;
    }
}
/* The plan brought up to the project: called at the start of every stretch. Where nothing changed it is thirty-four
 * comparisons. A device no longer anywhere in the project gives its state back. */
static void plan(void)
{
    int t, s, i, changed = 0;
    g_waiting = 0;
    pool_wants_clear();
    for (t = 0; t < FD_NT; t++)
        for (s = 0; s < FD_NINS; s++)
            changed |= place(&PLI[t][s], P.t[t].id_ins[s], P.t[t].ins[s] < IN_N ? BY_INS[P.t[t].ins[s]] : r_fxclass(P.t[t].ins[s]));    /* one of the engine's own, or one from outside */
    for (s = 0; s < 2; s++)
        changed |= place(&PLR[s], P.id_fx[s], !P.ret_ins[s] ? BY_RET[P.ret[s] % 3] : P.ret_ins[s] < IN_N ? BY_INS[P.ret_ins[s]] : r_fxclass(P.ret_ins[s]));    /* one of its own three, or any kind a chain can hold */
    if (!changed)
        return;
    for (i = 0; i < NPLACE; i++) {
        int used = 0;
        if (!INST[i].id)
            continue;
        for (t = 0; t < FD_NT && !used; t++)
            for (s = 0; s < FD_NINS; s++)
                used |= PLI[t][s].id == INST[i].id;
        used |= PLR[0].id == INST[i].id || PLR[1].id == INST[i].id;
        if (!used) {
            state_drop(&INST[i]);
            INST[i].id = 0, INST[i].cls = 0, INST[i].st = 0;
        }
    }
}
/* Large states made ready (pool.c). Called by any thread but the one that makes the sound. */
void el_serve(void);
void wv_serve(void);
void x_provide(void) { pool_provide(); el_serve(); wv_serve(); }
/* Where one thread does everything (the page's engine, the checks, a host before its sound starts): every device is
 * given its state now, so the next stretch of sound has them all. */
void x_settle(void)
{
    int i;
    for (i = 0; i < NPLACE + FD_NT + 2; i++) {
        plan();
        if (!(g_waiting | d_plan()))
            break;
        pool_provide();
    }
    pool_provide();
}

/* values held by locks: which of an effect's values (a bit each) and what they are held at */
static float LKV[FD_NT][FD_NINS][FD_INSP];
static uint16_t LKM[FD_NT][FD_NINS];
static float g_bus[2][2][MAXN];                         /* return A's and return B's */
static float g_env, g_gain = 1;
static double g_beats;                                  /* the clock at this stretch's start, in quarter notes */
_Static_assert(FD_INSP == FD_NVAL, "a place holds as many values as a device may have");

void x_init(void)
{
    int i;
    for (i = 0; i < NPLACE; i++)                        /* not on the thread that makes the sound: the large ones are simply freed */
        if (INST[i].id && large(INST[i].cls))
            free(INST[i].st);
    memset(INST, 0, sizeof INST), memset(PLI, 0, sizeof PLI), memset(PLR, 0, sizeof PLR);
    memset(SLAB, 0, sizeof SLAB), memset(g_slab, 0, sizeof g_slab);
    memset(LKM, 0, sizeof LKM);
    g_env = 0;
    pool_of(sizeof(delay_t)), pool_of(sizeof(reverb_t)), pool_of(sizeof(chor_t)), pool_of(sizeof(lofi_t)), pool_of(ECF_CLASS[0].state_size);
    pool_provide();
}

float x_gain(void) { return g_gain; }
int x_waiting(void) { return g_waiting; }               /* 1: some effect's state has not come yet, and it lets the sound pass meanwhile */
int x_states(void)                                      /* how many effects hold state now */
{
    int i, n = 0;
    for (i = 0; i < NPLACE; i++)
        n += INST[i].id != 0;
    return n;
}
void x_clock(double beats) { g_beats = beats; }
void x_insert_reset(int t) { memset(LKM[t], 0, sizeof LKM[t]); }       /* after the chain is changed: no step's hold is left on a place that now holds another effect */
void x_lock_clear(int t) { memset(LKM[t], 0, sizeof LKM[t]); }
int x_lock_held(int t, int slot, const float **v) { *v = LKV[t & (FD_NT - 1)][slot & (FD_NINS - 1)]; return LKM[t & (FD_NT - 1)][slot & (FD_NINS - 1)]; }
/* a trig on step `step` of clip c: what the last trig held is let go, and this step's locks on the track's effects
 * are held from now. A lock finds its effect by its id, wherever in the chain it now sits. */
void x_locks(int t, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    int i, s;
    memset(LKM[t], 0, sizeof LKM[t]);
    for (i = 0; i < c->nl; i++) {
        const fd_lock *k = &c->l[i];
        if (k->step != step || k->param >= FD_INSP)
            continue;
        for (s = 0; s < FD_NINS; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst)
                LKM[t][s] |= (uint16_t)(1u << k->param), LKV[t][s][k->param] = k->v;
    }
}
/* what the effect in that place shows of itself: a compressor's grip, a gate's opening; 1 for one that shows nothing */
float x_insert_gain(int t, int slot)
{
    const fx_at *q = &PLI[t & (FD_NT - 1)][slot & (FD_NINS - 1)];
    return q->st && q->cls->meter ? q->cls->meter(q->st) : 1;
}

void x_begin(int n) { memset(g_bus, 0, sizeof g_bus); plan(); (void)n; }

void x_send_gain(int bus, const float *l, const float *r, float gain, int n)
{
    int i;
    if (gain < 0.000001f)
        return;
    for (i = 0; i < n; i++)
        g_bus[bus][0][i] += l[i] * gain, g_bus[bus][1][i] += r[i] * gain;
}
void x_send(int bus, const float *l, const float *r, float amount, int n)
{
    const float g = amount * amount;
    int i;
    if (amount < 0.001f)
        return;
    for (i = 0; i < n; i++)
        g_bus[bus][0][i] += l[i] * g, g_bus[bus][1][i] += r[i] * g;
}

/* ------------------------------------------------------------------ a track's chain */
void x_insert(int t, float *l, float *r, int n)
{
    int s;
    for (s = 0; s < FD_NINS; s++)
        x_insert_one(t, s, l, r, n);
}
void x_insert_one(int t, int s, float *l, float *r, int n)
{
    const fd_track *tr = &P.t[t];
    const fx_at *q = &PLI[t][s];
    const float *p = tr->insp[s];
    const fd_fxctx x = { FD_SR, P.bpm, g_beats, 0 };
    float held[FD_INSP];
    int i;
    if (!q->st || (tr->off & (OFF_INS << s)))           /* none there, switched off, or its state not yet come: the sound passes */
        return;
    memcpy(held, p, sizeof held);
    i = md_mod(t, tr->id_ins[s], held, FD_INSP);        /* where the track's modulators have them now (docs/DEVICES-PLAN.md 1.2) */
    if (LKM[t][s] || i) {                               /* a step's locks hold some of its values, over that */
        for (i = 0; i < FD_INSP; i++)
            if ((LKM[t][s] >> i) & 1u)
                held[i] = LKV[t][s][i];
        p = held;
    }
    q->cls->process(q->st, p, &x, l, r, n);
}

/* ------------------------------------------------------------------ the returns and the master */
void x_mix(float *l, float *r, int n)
{
    const float *f = P.fx;
    const fd_fxctx x = { FD_SR, P.bpm, g_beats, 1 };
    int i, bus;
    for (bus = 0; bus < 2; bus++) {                     /* return A, then return B: whichever effect each holds, given its bus, adds what it makes of it */
        const fx_at *q = &PLR[bus];
        if (!q->st)
            continue;
        q->cls->process(q->st, P.ret_ins[bus] ? P.retp[bus] : f + RET_BASE[P.ret[bus] % 3], &x, g_bus[bus][0], g_bus[bus][1], n);    /* (a chain's kind of effect has its own row of values) */
        for (i = 0; i < n; i++)
            l[i] += g_bus[bus][0][i], r[i] += g_bus[bus][1][i];
    }
    {                                                   /* the master: DRIVE into the ceiling, GLUE holding the peaks */
        const float drive = 1.0f + f[FX_MS_DRIVE] * f[FX_MS_DRIVE] * 8.0f, glue = f[FX_MS_GLUE];
        const float thr = 1.0f - 0.8f * glue, makeup = 1.0f + glue * 1.2f;
        for (i = 0; i < n; i++) {
            float a = l[i] * drive, b = r[i] * drive, pk, gain = 1;
            if (drive > 1.01f)
                a = tanhf(a) * (1.0f / tanhf(drive > 2.5f ? 2.5f : drive)) * 0.9f, b = tanhf(b) * (1.0f / tanhf(drive > 2.5f ? 2.5f : drive)) * 0.9f;
            pk = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
            g_env += (pk - g_env) * (pk > g_env ? 0.01f : 0.0002f);
            if (glue > 0.001f && g_env > thr)
                gain = powf(thr / g_env, 0.75f);        /* four to one above the line */
            l[i] = a * gain * makeup, r[i] = b * gain * makeup;
            g_gain = gain;
        }
    }
}
