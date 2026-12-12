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

#include "cmd.h"
#include "core.h"
#include "device.h"
#include "elasti_fx.h"
#include "quartet.h"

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
typedef struct { float dl[2][DLN], lp[2]; double time; int w; } delay_t;      /* time: in frames, a double: a float stopped short of a long time, as far as 39 frames */
typedef struct { float comb[2][NCOMB][CMAX], clp[2][NCOMB], ap[2][2][600], pre[PREN], cl[2][NCOMB]; int cw, api[2][2], prew; } reverb_t;   /* cl: each comb's length now, on its way to the one SIZE asks for; cw: where the combs are written */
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
    /* The levels lie either side of nothing, as LOFI's do, so a quiet sound is still one of the two nearest and is not
     * rounded away to silence (it was: with few levels left the device was a gate; docs/M0-AUDIT.md 172). Silence
     * stays silence: under `dead` nothing comes out, which with many levels is the half step it always was */
    const float dead = 0.5f / q < 0.002f ? 0.5f / q : 0.002f;
    int i;
    (void)x;
    for (i = 0; i < n; i++) {
        z->ph += step;
        if (z->ph >= 1) {
            z->ph -= 1;
            z->hold[0] = fabsf(l[i]) < dead ? 0 : (floorf(l[i] * q) + 0.5f) / q;
            z->hold[1] = fabsf(r[i]) < dead ? 0 : (floorf(r[i] * q) + 0.5f) / q;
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
    const float want = floorf(DL_STEPS[ti < 0 ? 0 : ti > 8 ? 8 : ti] * 15.0f / x->bpm * FD_SR);       /* whole frames, as it always read them */
    const float fb = f[1] * 0.95f, tc = 1.0f - expf(-2 * PI * expmap(300, 18000, f[2]) / FD_SR);
    const float w = f[3], lvl = f[4] * f[4] * 1.5625f;
    int i;
    if (z->time < 1)
        z->time = want;
    for (i = 0; i < n; i++) {
        const float in0 = l[i], in1 = r[i];
        float a, b, d, fr;
        int i0, i1;
        z->time += ((double)want - z->time) * 0.0004;   /* a change of time bends, never clicks */
        if (fabs((double)want - z->time) < 0.01)
            z->time = want;                             /* .. and arrives: whole frames again, read as they are */
        d = z->time > DLN - 4 ? DLN - 4 : (float)z->time;
        i0 = (z->w - (int)d + DLN) & (DLN - 1), i1 = (i0 - 1 + DLN) & (DLN - 1), fr = d - (float)(int)d;
        /* while the time moves the place read lies between two frames: read there, not at the nearer one, which was
         * a step each time it passed a frame and made a hash over a held note (docs/M0-AUDIT.md 172) */
        a = z->dl[0][i0] + (z->dl[0][i1] - z->dl[0][i0]) * fr, b = z->dl[1][i0] + (z->dl[1][i1] - z->dl[1][i0]) * fr;
        z->lp[0] += (a - z->lp[0]) * tc, z->lp[1] += (b - z->lp[1]) * tc;
        /* As WIDTH opens the right side's sound goes into the left's line with the left's, a half each, and crosses
         * from there. (The right's was only turned down: at full WIDTH a sound on the right had no echo at all.)
         * A sound in the middle goes in as it always did */
        z->dl[0][z->w] = in0 * (1 - 0.5f * w) + in1 * 0.5f * w + (z->lp[0] * (1 - w) + z->lp[1] * w) * fb;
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
    /* A comb is a ring written at one place and read its length behind. With SIZE at rest the length is whole frames
     * and this is the reverb it always was. Turned, each length goes to its new one over a fifth of a second at the
     * most and the line is read between frames on the way: the tail bends, where the lengths used to jump at once
     * and click (docs/M0-AUDIT.md 172) */
    for (i = 0; i < n; i++) {
        const float in = z->pre[(z->prew - pre + PREN) % PREN], dry[2] = { l[i], r[i] };
        z->pre[z->prew] = (dry[0] + dry[1]) * 0.5f;
        z->prew = (z->prew + 1) % PREN;
        for (c = 0; c < 2; c++) {
            float out = 0;
            for (k = 0; k < NCOMB; k++) {
                const int to = (int)((float)(COMB[k] + c * 23) * size) < CMAX - 2 ? (int)((float)(COMB[k] + c * 23) * size) : CMAX - 2;
                const float step = (float)COMB[k] * 0.0001f;
                float *b = z->comb[c][k], y, lf = z->cl[c][k];
                int len, at;
                if (lf != (float)to)
                    lf = z->cl[c][k] = lf < 1 ? (float)to : (float)to > lf + step ? lf + step : (float)to < lf - step ? lf - step : (float)to;
                len = (int)lf, at = (z->cw - len + CMAX) % CMAX;
                y = b[at];
                if (lf != (float)len)
                    y += (b[(at - 1 + CMAX) % CMAX] - y) * (lf - (float)len);
                z->clp[c][k] = y * (1 - damp) + z->clp[c][k] * damp;
                b[z->cw] = in + z->clp[c][k] * fb;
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
        z->cw = (z->cw + 1) % CMAX;
    }
}

/* ------------------------------------------------------------------ the basics (docs/DEVICES-PLAN.md 10) */
/* a two-pole low-pass (the same forms as the equaliser's), Butterworth: the lows a bass-mono takes */
static void bq_lp(float f0, float *c)
{
    const float w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) * 0.70710678f, a0 = 1 + al;
    c[0] = (1 - cs) * 0.5f / a0, c[1] = (1 - cs) / a0, c[2] = c[0], c[3] = -2 * cs / a0, c[4] = (1 - al) / a0;
}
static void bq_hp(float f0, float *c)
{
    const float w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) * 0.70710678f, a0 = 1 + al;
    c[0] = (1 + cs) * 0.5f / a0, c[1] = -(1 + cs) / a0, c[2] = c[0], c[3] = -2 * cs / a0, c[4] = (1 - al) / a0;
}
static inline float bq_tick(const float *c, float *s, float v)
{
    const float y = c[0] * v + s[0];
    s[0] = c[1] * v - c[3] * y + s[1], s[1] = c[2] * v - c[4] * y;
    return y;
}
static void bq_sane(float *s)
{
    if (!(s[0] == s[0]) || !(s[1] == s[1]) || fabsf(s[0]) > 1e6f || fabsf(s[1]) > 1e6f)
        s[0] = s[1] = 0;
}

/* UTILITY: PHASE L, PHASE R, CHANNEL, WIDTH, MONO, BASS MONO, BASS FREQ, AUDITION, GAIN, BALANCE, MUTE, DC */
typedef struct { float g[2], side[2][2], mid[2][2], dcx[2], dcy[2], pin, pout, pk[4]; int on; } util_t;    /* pk: the peaks in and out, a side each, since a view last looked */
static void util_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    util_t *z = state;
    const int ch = (int)(p[2] + 0.5f), bass = p[5] > 0.5f, aud = p[7] > 0.5f && bass, dc = p[11] > 0.5f;
    const float pl = p[0] > 0.5f ? -1.0f : 1.0f, pr = p[1] > 0.5f ? -1.0f : 1.0f;
    const float w = p[4] > 0.5f ? 0 : p[3] * 2.0f;
    const float db = -36.0f + p[8] * 71.0f, gain = p[10] > 0.5f || p[8] <= 0.001f ? 0 : powf(10.0f, db / 20.0f);
    const float b = p[9] * 2 - 1, tg[2] = { gain * (b > 0 ? 1 - b : 1), gain * (b < 0 ? 1 + b : 1) };
    const float sm = 1.0f - expf(-1.0f / (FD_SR * 0.02f)), R = 1.0f - 2 * PI * 5.0f / FD_SR;
    float c[5], h[5], pin = z->pin * 0.999f, pout = z->pout * 0.999f;
    int i, k;
    (void)x;
    if (!z->on)                                             /* a fresh one starts where it is set: no fade in */
        z->g[0] = tg[0], z->g[1] = tg[1], z->on = 1;
    bq_lp(expmap(40, 400, p[6]), c), bq_hp(expmap(40, 400, p[6]), h);
    for (i = 0; i < n; i++) {
        float a = l[i] * pl, e = r[i] * pr, m, s, v[2];
        if (fabsf(l[i]) > pin) pin = fabsf(l[i]);
        if (fabsf(r[i]) > pin) pin = fabsf(r[i]);
        if (fabsf(l[i]) > z->pk[0]) z->pk[0] = fabsf(l[i]);
        if (fabsf(r[i]) > z->pk[1]) z->pk[1] = fabsf(r[i]);
        if (ch == 1) e = a;
        else if (ch == 2) a = e;
        else if (ch == 3) m = a, a = e, e = m;
        m = (a + e) * 0.5f, s = (a - e) * 0.5f * w;
        if (aud)                                            /* only what is made mono: the lows, as one (24 dB an octave) */
            m = bq_tick(c, z->mid[1], bq_tick(c, z->mid[0], m)), s = 0;
        else if (bass)                                      /* the side's lows away, 24 dB an octave */
            s = bq_tick(h, z->side[1], bq_tick(h, z->side[0], s));
        v[0] = m + s, v[1] = m - s;
        for (k = 0; k < 2; k++) {
            z->g[k] += (tg[k] - z->g[k]) * sm;
            v[k] *= z->g[k];
            if (dc) {
                const float y = v[k] - z->dcx[k] + R * z->dcy[k];
                z->dcx[k] = v[k], z->dcy[k] = y, v[k] = y;
            } else
                z->dcx[k] = v[k], z->dcy[k] = 0;
            if (fabsf(v[k]) > pout) pout = fabsf(v[k]);
            if (fabsf(v[k]) > z->pk[2 + k]) z->pk[2 + k] = fabsf(v[k]);
        }
        l[i] = v[0], r[i] = v[1];
    }
    bq_sane(z->side[0]), bq_sane(z->side[1]), bq_sane(z->mid[0]), bq_sane(z->mid[1]);
    z->pin = pin, z->pout = pout;
}
static float util_meter(const void *state) { const float v = ((const util_t *)state)->pout; return v > 1 ? 1 : v; }

/* WIDTH: WIDTH, BASS MONO, SPREAD, SIDE TONE, LEVEL. The mid is never touched, and every side it makes is added
 * to one channel and taken from the other: left plus right is the input's, times LEVEL */
#define WAPN 4
static const int WAPD[WAPN] = { 53, 131, 197, 271 };    /* the all-pass chain's delays, frames: 1.2 to 6.1 ms, none a multiple of another */
#define WTAP 2048
typedef struct { float ap[WAPN][288], lo[2][2], sh[2], g, tap[2][WTAP]; int at[WAPN], on; volatile int32_t seen; volatile uint32_t tw; } width_t;   /* tap: what leaves, kept only while its picture is asked for */
static void width_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    width_t *z = state;
    const float w = p[0] * 2.0f, spread = p[2], lv = powf(10.0f, (-12.0f + p[4] * 24.0f) / 20.0f);
    const int bass = p[1] > 0.001f;
    const float sm = 1.0f - expf(-1.0f / (FD_SR * 0.02f));
    float c[5], t[5];
    int i, k;
    (void)x;
    if (!z->on)
        z->g = lv, z->on = 1;
    bq_hp(expmap(40, 400, p[1]), c);
    bq_shelf(2000.0f, -12.0f + p[3] * 24.0f, 1, t);
    for (i = 0; i < n; i++) {
        const float m = (l[i] + r[i]) * 0.5f;
        float s = (l[i] - r[i]) * 0.5f * w, a = m;
        for (k = 0; k < WAPN; k++) {                        /* Schroeder all-passes: the same frequencies, their phases scattered */
            const int d = WAPD[k], j = z->at[k];
            const float dl = z->ap[k][j], y = -0.6f * a + dl;
            z->ap[k][j] = a + 0.6f * y, z->at[k] = j + 1 >= d ? 0 : j + 1;
            a = y;
        }
        s += spread * a;
        s = bq_tick(t, z->sh, s);
        if (bass)
            s = bq_tick(c, z->lo[1], bq_tick(c, z->lo[0], s));
        z->g += (lv - z->g) * sm;
        l[i] = (m + s) * z->g, r[i] = (m - s) * z->g;
    }
    if (z->seen > 0) {
        uint32_t w = z->tw;
        for (i = 0; i < n; i++)
            z->tap[0][w] = l[i], z->tap[1][w] = r[i], w = (w + 1) & (WTAP - 1);
        z->tw = w, z->seen -= n;
    }
    bq_sane(z->lo[0]), bq_sane(z->lo[1]), bq_sane(z->sh);
}

/* SCOPE and SPECTRUM (10.1, 10.2): both pass the sound through untouched. What they share is the tap: the newest
 * frames, kept only while a picture of them is being asked for (a view that asks sets `seen`; with nobody looking
 * the sound's thread does nothing here but one comparison). The pictures are worked out by whoever asks, in their own
 * thread: x_scope_view, x_spectrum_view, below */
/* Who is asking for a picture, in this thread: 0 the engine's own side (the Move's screen, the page's own engine), 1 a
 * host's server for a page beside it. What the asking moves and the room it is worked out in are kept apart by it */
static __thread int g_asker;
#define VA g_asker
void x_view_asker(int a) { g_asker = a ? 1 : 0; }
/* The engine's own side on the Move draws its screen under the lock the sound is made under, and the sound waits
 * for whatever is worked out there: with a SPECTRUM of 16384 points on the Move's screen and nothing playing, the
 * longest block went from 15% of its time to 86% (measured on the Move, docs/M0-AUDIT.md 160). So while that side is
 * frozen (core/app.c, for as long as it holds the lock) a picture asked for is the one last worked out, and what
 * was asked for is noted; x_view_prime works those out afresh, called with the lock given back, before the next
 * screen is drawn. Nothing is frozen where one thread does everything (the page's engine, the checks). */
static int g_frozen;
#define FROZEN (!VA && g_frozen)
static struct { int kind, t, s, n; } g_want[4];         /* kind: 0 SCOPE, 1 SPECTRUM, 2 EQ 8 */
static int g_nwant;
static void want(int kind, int t, int s, int n)
{
    int i;
    for (i = 0; i < g_nwant; i++)
        if (g_want[i].kind == kind && g_want[i].t == t && g_want[i].s == s && g_want[i].n == n)
            return;
    if (g_nwant < 4)
        g_want[g_nwant].kind = kind, g_want[g_nwant].t = t, g_want[g_nwant].s = s, g_want[g_nwant].n = n, g_nwant++;
}
void x_view_freeze(int on) { g_frozen = on; }
int x_view_wants(void) { return g_nwant; }
void x_view_wants_clear(void) { g_nwant = 0; }
void x_view_prime(void)
{
    const int n = g_nwant, was = g_frozen;
    int i;
    g_frozen = 0, g_nwant = 0;
    for (i = 0; i < n; i++) {
        if (g_want[i].kind == 0) x_scope_view(g_want[i].t, g_want[i].s);
        else if (g_want[i].kind == 1) x_spectrum_view(g_want[i].t, g_want[i].s, g_want[i].n);
        else x_eq8_view(g_want[i].t, g_want[i].s, g_want[i].n);
    }
    g_frozen = was;
}
#define TAPN 65536                                      /* a second and a half, and the largest block SPECTRUM reads */
typedef struct {
    float buf[2][TAPN];
    volatile int32_t seen;                              /* frames it still keeps for */
    volatile uint32_t w;                                /* where the next frame goes */
    volatile uint64_t clk, total;                       /* the engine's clock when the frame before w was kept; frames kept */
} tap_t;
static void tap_put(tap_t *z, const float *l, const float *r, int n, int frozen)
{
    uint32_t w = z->w;
    int i;
    if (z->seen <= 0 || frozen)
        return;
    for (i = 0; i < n; i++)
        z->buf[0][w] = l[i], z->buf[1][w] = r[i], w = (w + 1) & (TAPN - 1);
    z->w = w, z->total += (uint64_t)n, z->clk = d_clock(), z->seen -= n;
}
#define SPN 512                                         /* SPECTRUM keeps its averages at this many places, whatever is asked for */
typedef struct {
    tap_t tap;
    /* What follows is moved only by whoever asks for the picture, and there are two who ask at once on the Move: its
     * own screen, and the server for a page beside it, each in its own thread (docs/M0-AUDIT.md 159). Each has its
     * own (VA): neither's picture is spoiled by the other's.
     * The kinds for looks (10.11): the motion's place in its cycle, the TUNNEL's, what FOLLOWS hears, NOTE's jump and
     * the note it jumped at, the stars, the bars, the clock last asked at */
    struct {
        float view[FD_SCOPEV];
        float ph, tun, fol, jump, star[60][3], bar[24];
        uint64_t note, clk;
        uint32_t rng;
    } a[2];
} scope_t;
typedef struct { tap_t tap; struct { float pw[SPN], mx[SPN], view[FD_SPECV]; uint64_t last; int key; } a[2]; } spect_t;
static void scope_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n) { (void)x; tap_put(&((scope_t *)state)->tap, l, r, n, p[SC_FREEZE] > 0.5f); }
static void spect_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n) { (void)x; tap_put(&((spect_t *)state)->tap, l, r, n, p[11] > 0.5f); }

/* EQ 8 (10.5): eight bands, or two sets of eight (L/R, M/S), each band up to four biquads (the 48 dB cuts). Bands move
 * smoothly: what they are set to is followed in 20 ms, the filters made again every 16 frames, so a band swept under a
 * held note does not zip. OVERSAMPLE runs the bands at twice the rate between two half-band filters. A flat EQ 8 (no
 * band that changes anything, OUT at 0 dB, no oversampling) passes the sound through untouched, sample for sample */
const char *const FD_E8_TYPE[E8T_N] = { "LOW CUT 12", "LOW CUT 48", "LOW SHELF", "BELL", "NOTCH", "HIGH SHELF", "HIGH CUT 12", "HIGH CUT 48" };
static const int16_t E8_DEFT[8] = { E8T_LC12, E8T_LSH, E8T_BELL, E8T_BELL, E8T_BELL, E8T_BELL, E8T_HSH, E8T_HC12 };
static const float E8_DEFF[8] = { 30, 100, 250, 600, 1500, 3500, 8000, 16000 };
void x_blob_init(int kind, int16_t *b)
{
    int i;
    memset(b, 0, sizeof(int16_t) * FD_MBLOB);
    if (kind == IN_SCOPE)                               /* SCOPE: folded; TIME's other setting a quarter (the division SYNC first shows) */
        b[SCB_TIME2] = (int16_t)(5.5f / 7.99f * 30000);
    if (kind != IN_EQ8)
        return;
    for (i = 0; i < 16; i++) {
        b[E8_B(i, E8_ON)] = (int16_t)(i % 8 != 0 && i % 8 != 7);        /* the cuts at the ends off, the rest on and flat */
        b[E8_B(i, E8_TYPE)] = E8_DEFT[i % 8];
        b[E8_B(i, E8_FREQ)] = (int16_t)lroundf(1200.0f * log2f(E8_DEFF[i % 8] / 20.0f));
        b[E8_B(i, E8_GAIN)] = 0, b[E8_B(i, E8_Q)] = 71;
    }
    b[E8_SCALE] = 100, b[E8_OUT] = 0, b[E8_MODE] = 0, b[E8_EDIT] = 0, b[E8_ADQ] = 0, b[E8_OS] = 0, b[E8_SPEC] = 2, b[E8_BAND] = 0;
}
#define E8_ST 4
#define HBN 31
typedef struct { float c[E8_ST][5]; int n; } e8filt;
typedef struct {
    tap_t tap;                                          /* the spectrum drawn behind the curve: PRE or POST */
    e8filt f[16];                                       /* each band's filters now (the view reads them for the curve) */
    float cur[16][3];                                   /* each band's FREQ, GAIN and Q as they are followed */
    float z[2][8][E8_ST][2];                            /* each channel's bands' state */
    float up[2][2 * HBN], dn[2][2 * HBN];               /* the half-band filters' histories (oversampling) */
    float og;                                           /* OUT, followed */
    int mode, os, on, live[16], init;
    struct { float pw[SPN]; uint64_t last; int key; } a[2];     /* the view's, one for each who asks (VA): the spectrum's averages */
} eq8_t;
static float HB[HBN];
static void hb_make(void)                               /* a 31-tap half-band low-pass, windowed sinc (Blackman), gain 1 */
{
    int i;
    float sum = 0;
    if (HB[HBN / 2] != 0)
        return;
    for (i = 0; i < HBN; i++) {
        const float m = (float)(i - HBN / 2), sinc = m == 0 ? 0.5f : sinf(PI * 0.5f * m) / (PI * m);
        const float wb = 0.42f - 0.5f * cosf(2 * PI * (float)i / (HBN - 1)) + 0.08f * cosf(4 * PI * (float)i / (HBN - 1));
        HB[i] = sinc * wb, sum += HB[i];
    }
    for (i = 0; i < HBN; i++)
        HB[i] /= sum;
}
/* one band's filters, by its type (Robert Bristow-Johnson's forms; the 48 dB cuts four Butterworth sections, the last
 * one's Q scaled by Q against 0.71). 0: it changes nothing (a bell or a shelf at 0 dB) */
static int e8_make(int ty, float f, float g, float q, float sr, int adq, e8filt *o)
{
    static const float BQ[4] = { 0.50979558f, 0.60134489f, 0.89997622f, 2.5629154f };
    const float fl = f > sr * 0.49f ? sr * 0.49f : f < 10 ? 10 : f, w = 2 * PI * fl / sr, cs = cosf(w), sn = sinf(w), A = powf(10.0f, g / 40.0f);
    int k;
    q = q < 0.1f ? 0.1f : q > 18 ? 18 : q;
    if ((ty == E8T_BELL || ty == E8T_LSH || ty == E8T_HSH) && fabsf(g) < 0.001f)
        return o->n = 0;
    if (ty == E8T_BELL && adq)
        q *= 1.0f + fabsf(g) / 12.0f;                   /* ADAPT Q: a bell narrows as it is raised or cut */
    o->n = ty == E8T_LC48 || ty == E8T_HC48 ? 4 : 1;
    for (k = 0; k < o->n; k++) {
        const float qq = o->n == 4 ? (k == 3 ? BQ[3] * q / 0.7071f : BQ[k]) : q, al = sn / (2 * qq);
        float b0, b1, b2, a0, a1, a2;
        if (ty == E8T_LC12 || ty == E8T_LC48)
            b0 = (1 + cs) / 2, b1 = -(1 + cs), b2 = b0, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
        else if (ty == E8T_HC12 || ty == E8T_HC48)
            b0 = (1 - cs) / 2, b1 = 1 - cs, b2 = b0, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
        else if (ty == E8T_NOTCH)
            b0 = 1, b1 = -2 * cs, b2 = 1, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
        else if (ty == E8T_BELL)
            b0 = 1 + al * A, b1 = -2 * cs, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * cs, a2 = 1 - al / A;
        else {
            const float sq = 2 * sqrtf(A) * al, sg = ty == E8T_LSH ? 1.0f : -1.0f;
            b0 = A * ((A + 1) - sg * (A - 1) * cs + sq), b1 = sg * 2 * A * ((A - 1) - sg * (A + 1) * cs), b2 = A * ((A + 1) - sg * (A - 1) * cs - sq);
            a0 = (A + 1) + sg * (A - 1) * cs + sq, a1 = -sg * 2 * ((A - 1) + sg * (A + 1) * cs), a2 = (A + 1) + sg * (A - 1) * cs - sq;
        }
        o->c[k][0] = b0 / a0, o->c[k][1] = b1 / a0, o->c[k][2] = b2 / a0, o->c[k][3] = a1 / a0, o->c[k][4] = a2 / a0;
    }
    return o->n;
}
static inline float e8_band(const e8filt *f, float (*st)[2], float v)
{
    int k;
    for (k = 0; k < f->n; k++) {
        const float *c = f->c[k], y = c[0] * v + st[k][0];
        st[k][0] = c[1] * v - c[3] * y + st[k][1], st[k][1] = c[2] * v - c[4] * y;
        v = y;
    }
    return v;
}
static const int16_t *e8_blob_default(void)
{
    static int16_t d[FD_MBLOB];
    static int made;
    if (!made)
        x_blob_init(IN_EQ8, d), made = 1;
    return d;
}
static void e8_target(const float *p, const int16_t *b, int k, float *f, float *g, float *q)
{
    const float sc = (float)b[E8_SCALE] / 100.0f;
    *f = k < 8 ? expmap(20, 20000, p[k]) : 20.0f * powf(2.0f, (float)b[E8_B(k, E8_FREQ)] / 1200.0f);
    *g = (k < 8 ? -15.0f + 30.0f * p[8 + k] : (float)b[E8_B(k, E8_GAIN)] / 100.0f) * sc;
    *q = (float)b[E8_B(k, E8_Q)] / 100.0f;
}
static void eq8_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    eq8_t *z = state;
    const int16_t *b = x->blob ? x->blob : e8_blob_default();
    const int mode = b[E8_MODE] < 0 || b[E8_MODE] > 2 ? 0 : b[E8_MODE], os = b[E8_OS] != 0, spec = b[E8_SPEC], nb = mode ? 16 : 8;
    const float sr = os ? 2.0f * FD_SR : (float)FD_SR, og = powf(10.0f, (float)b[E8_OUT] / 2000.0f);
    const float sm = 1.0f - expf(-16.0f / (FD_SR * 0.02f)), gs = 1.0f - expf(-1.0f / (FD_SR * 0.02f));
    int i, k, at, any = 0;
    if (spec == 1)
        tap_put(&z->tap, l, r, n, 0);
    hb_make();
    if (mode != z->mode || os != z->os) {               /* another arrangement: its filters start afresh */
        memset(z->z, 0, sizeof z->z), memset(z->up, 0, sizeof z->up), memset(z->dn, 0, sizeof z->dn);
        z->mode = mode, z->os = os, z->init = 0;
    }
    if (!z->init) {
        for (k = 0; k < 16; k++)
            e8_target(p, b, k, &z->cur[k][0], &z->cur[k][1], &z->cur[k][2]);
        z->og = og;
    }
    for (at = 0; at < n; at += 16) {
        const int m = n - at < 16 ? n - at : 16;
        any = 0;
        for (k = 0; k < nb; k++) {                      /* each band followed toward where it is set, and made again if it moved */
            float tf, tg, tq;
            const int on = b[E8_B(k, E8_ON)] != 0, ty = b[E8_B(k, E8_TYPE)] < 0 || b[E8_B(k, E8_TYPE)] >= E8T_N ? E8T_BELL : b[E8_B(k, E8_TYPE)];
            e8_target(p, b, k, &tf, &tg, &tq);
            if (!on) {
                z->f[k].n = 0, z->live[k] = 0, z->cur[k][0] = tf, z->cur[k][1] = tg, z->cur[k][2] = tq;
                continue;
            }
            if (z->init) {
                const float lf = logf(z->cur[k][0]);
                z->cur[k][0] = expf(lf + (logf(tf) - lf) * sm), z->cur[k][1] += (tg - z->cur[k][1]) * sm, z->cur[k][2] += (tq - z->cur[k][2]) * sm;
            } else
                z->cur[k][0] = tf, z->cur[k][1] = tg, z->cur[k][2] = tq;
            if (!z->live[k] || z->init == 0 || fabsf(z->cur[k][0] - tf) > 1e-3f * tf || fabsf(z->cur[k][1] - tg) > 1e-4f || fabsf(z->cur[k][2] - tq) > 1e-4f || z->live[k] != ty + 1 + 16 * (b[E8_ADQ] != 0)) {
                if (!e8_make(ty, z->cur[k][0], z->cur[k][1], z->cur[k][2], sr, b[E8_ADQ] != 0, &z->f[k])) {      /* flat now: its state let go, where its set runs */
                    if (mode == 0) memset(z->z[0][k & 7], 0, sizeof z->z[0][0]), memset(z->z[1][k & 7], 0, sizeof z->z[0][0]);
                    else memset(z->z[k >> 3][k & 7], 0, sizeof z->z[0][0]);
                }
                z->live[k] = ty + 1 + 16 * (b[E8_ADQ] != 0);
            }
            any |= z->f[k].n > 0;
        }
        z->init = 1;
        if (!any && !os && fabsf(z->og - 1) < 1e-6f && fabsf(og - 1) < 1e-6f)
            continue;                                   /* flat: untouched */
        for (i = at; i < at + m; i++) {
            float v[2], o2[2];
            int c;
            if (mode == 2) v[0] = (l[i] + r[i]) * 0.5f, v[1] = (l[i] - r[i]) * 0.5f;
            else v[0] = l[i], v[1] = r[i];
            for (c = 0; c < 2; c++) {
                const int set = mode ? c : 0;
                if (os) {                               /* twice the rate: zero-stuffed through the half-band, the bands, the half-band, every other */
                    float *u = z->up[c], *d = z->dn[c], y[2];
                    int h, j;
                    for (h = 0; h < 2; h++) {
                        float a = 0;
                        memmove(u + 1, u, sizeof(float) * (HBN - 1)), u[0] = h ? 0 : 2 * v[c];
                        for (j = 0; j < HBN; j++) a += HB[j] * u[j];
                        for (k = 0; k < 8; k++)
                            if (z->f[set * 8 + k].n) a = e8_band(&z->f[set * 8 + k], z->z[c][k], a);
                        y[h] = a;
                    }
                    memmove(d + 2, d, sizeof(float) * (HBN - 2)), d[1] = y[0], d[0] = y[1];
                    o2[c] = 0;
                    for (j = 0; j < HBN; j++) o2[c] += HB[j] * d[j];
                } else {
                    float a = v[c];
                    for (k = 0; k < 8; k++)
                        if (z->f[set * 8 + k].n) a = e8_band(&z->f[set * 8 + k], z->z[c][k], a);
                    o2[c] = a;
                }
            }
            z->og += (og - z->og) * gs;
            if (mode == 2) l[i] = (o2[0] + o2[1]) * z->og, r[i] = (o2[0] - o2[1]) * z->og;
            else l[i] = o2[0] * z->og, r[i] = o2[1] * z->og;
        }
    }
    for (k = 0; k < 2; k++) {                           /* (nothing left to ring on a number that is not one) */
        int j, q2;
        for (j = 0; j < 8; j++)
            for (q2 = 0; q2 < E8_ST; q2++)
                if (!(z->z[k][j][q2][0] == z->z[k][j][q2][0]) || fabsf(z->z[k][j][q2][0]) > 1e6f)
                    memset(z->z[k][j], 0, sizeof z->z[k][j]);
    }
    if (spec == 2)
        tap_put(&z->tap, l, r, n, 0);
}

static const fd_fxclass C_DRIVE = { DT_DRIVE, sizeof(ins_t), drive_run, 0 }, C_CRUSH = { DT_CRUSH, sizeof(ins_t), crush_run, 0 };
static const fd_fxclass C_FILTER = { DT_FILTER, sizeof(ins_t), filter_run, 0 }, C_COMP = { DT_COMP, sizeof(ins_t), comp_run, comp_meter };
static const fd_fxclass C_EQ = { DT_EQ, sizeof(ins_t), eq_run, 0 }, C_TREM = { DT_TREM, sizeof(ins_t), trem_run, 0 };
static const fd_fxclass C_GATE = { DT_GATE, sizeof(ins_t), gate_run, gate_meter }, C_LOFI = { DT_LOFI, sizeof(lofi_t), lofi_run, lofi_meter };
/* the three large ones: each is one kind of effect whether it sits in a track's chain or on a return */
static const fd_fxclass C_CHORUS = { DT_CHORUS, sizeof(chor_t), chorus_run, 0 }, C_DELAY = { DT_DELAY, sizeof(delay_t), delay_run, 0 };
static const fd_fxclass C_REVERB = { DT_REVERB, sizeof(reverb_t), reverb_run, 0 };
static const fd_fxclass C_UTIL = { DT_UTIL, sizeof(util_t), util_run, util_meter }, C_WIDTH = { DT_WIDTH, sizeof(width_t), width_run, 0 };
static const fd_fxclass C_SCOPE = { DT_SCOPE, sizeof(scope_t), scope_run, 0 }, C_SPECT = { DT_SPECTRUM, sizeof(spect_t), spect_run, 0 };
static const fd_fxclass C_EQ8 = { DT_EQ8, sizeof(eq8_t), eq8_run, 0 };
static const fd_fxclass *const BY_INS[IN_N] = { 0, &C_DRIVE, &C_CRUSH, &C_FILTER, &C_COMP, &C_EQ, &C_TREM, &C_CHORUS, &C_GATE, &C_DELAY, &C_REVERB, &C_LOFI,
    &ECF_CLASS[0], &ECF_CLASS[1], &ECF_CLASS[2], &ECF_CLASS[3], &ECF_CLASS[4], &ECF_CLASS[5], &ECF_CLASS[6], &ECF_CLASS[7], &ECF_CLASS[8], &ECF_CLASS[9], &ECF_CLASS[10], &ECF_CLASS[11], &ECF_CLASS[12], &ECF_CLASS[13], &ECF_CLASS[14], &ECF_CLASS[15], &ECF_CLASS[16],
    &C_UTIL, &C_WIDTH, &C_SCOPE, &C_SPECT, &C_EQ8 };
/* the engine's own kind of effect, as a chain holds it: for the checks, which run one alone (tools/basicstest.c) */
const fd_fxclass *fx_class(int kind) { return kind > 0 && kind < IN_N ? BY_INS[kind] : 0; }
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
static uint32_t g_plan_rev;                             /* the project's revision the plan was last brought up to */
/* 1: the plan is the project's as it stands, so a device in it is not about to be given back at the next stretch
 * (core/cross.c hands a page's pictures over only then: docs/M0-AUDIT.md 159) */
int x_plan_current(void) { return g_plan_rev == fd_rev(); }
static void plan(void)
{
    int t, s, i, changed = 0;
    g_waiting = 0;
    g_plan_rev = fd_rev();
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
static uint16_t SCNX[FD_NT][FD_NINS];                   /* how often a lock has brought a SCOPE's SHAPE to NEXT (FEVER DREAM's scene, docs/M0-AUDIT.md 166) */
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
double x_beats(void) { return g_beats; }
/* what the lanes that play by themselves hold (core.h, LANE_*): on an effect a bit beside the last trig's, the value
 * in the same place (a value is one lane's or the trigs', never both); and what is held on the track's mixer, by
 * the last trig (MKM) or by a lane (MLM) */
static uint16_t LNM[FD_NT][FD_NINS];
static uint8_t MKM[FD_NT], MLM[FD_NT], MAM[FD_NT];      /* (MAM: what its lanes on the timeline hold, under the other two) */
static float MXV[FD_NT][8], MAV[FD_NT][8], MXO[FD_NT][8];
void x_insert_reset(int t) { memset(LKM[t], 0, sizeof LKM[t]), memset(LNM[t], 0, sizeof LNM[t]); }       /* after the chain is changed: no step's hold is left on a place that now holds another effect */
void x_lock_clear(int t) { memset(LKM[t], 0, sizeof LKM[t]), MKM[t] = 0; }
int x_lock_held(int t, int slot, const float **v) { *v = LKV[t & (FD_NT - 1)][slot & (FD_NINS - 1)]; return LKM[t & (FD_NT - 1)][slot & (FD_NINS - 1)] | LNM[t & (FD_NT - 1)][slot & (FD_NINS - 1)]; }
void x_mix_arr(int t, int mask, const float *v)
{
    MAM[t &= FD_NT - 1] = (uint8_t)mask;
    if (mask)
        memcpy(MAV[t], v, sizeof(float) * (MX_LMUTE + 1));
}
int x_mix_held(int t, const float **v)
{
    int clip, all, i;
    t &= FD_NT - 1;
    clip = MKM[t] | MLM[t], all = clip | MAM[t];
    for (i = 0; i <= MX_LMUTE && all; i++)
        MXO[t][i] = clip >> i & 1 ? MXV[t][i] : MAV[t][i];
    *v = MXO[t];
    return all;
}
void x_lanes(int t, const fd_lock *k, const uint8_t *rel, int n)
{
    const fd_track *tr = &P.t[t &= FD_NT - 1];
    int i, s, nx_was = 0;
    for (s = 0; s < FD_NINS; s++)
        nx_was |= (tr->ins[s] == IN_SCOPE && ((LNM[t][s] >> SC_SHAPE) & 1u) && (int)lroundf(LKV[t][s][SC_SHAPE]) == 1) << s;
    memset(LNM[t], 0, sizeof LNM[t]), MLM[t] = 0;
    for (i = 0; i < n; i++, k++) {
        if (rel[i])
            continue;
        if (k->inst == tr->id_mix && k->param <= MX_LMUTE) {
            MLM[t] |= (uint8_t)(1u << k->param), MXV[t][k->param] = k->v;
            continue;
        }
        for (s = 0; s < FD_NINS && k->param < FD_INSP; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst)
                LNM[t][s] |= (uint16_t)(1u << k->param), LKV[t][s][k->param] = k->v;
    }
    for (s = 0; s < FD_NINS; s++) {                     /* a lane has brought a SCOPE's SHAPE to NEXT: counted once, as it comes */
        const int is = tr->ins[s] == IN_SCOPE && ((LNM[t][s] >> SC_SHAPE) & 1u) && (int)lroundf(LKV[t][s][SC_SHAPE]) == 1;
        if (is && !((nx_was >> s) & 1))
            SCNX[t][s]++;
    }
}
/* a trig on step `step` of clip c: what the last trig held is let go, and this step's locks on the track's effects
 * are held from now. A lock finds its effect by its id, wherever in the chain it now sits. */
void x_locks(int t, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    fd_lock ek[FD_NL];
    const int en = m_locks_at(c, step, ek, 0);          /* (the step's own: what a lane that plays by itself holds is x_lanes') */
    int i, s;
    memset(LKM[t], 0, sizeof LKM[t]), MKM[t] = 0;
    for (i = 0; i < en; i++) {
        const fd_lock *k = &ek[i];
        if (k->inst == tr->id_mix && k->param <= MX_LMUTE) {     /* a lock on its mixer: level, pan, a send, or its mute */
            MKM[t] |= (uint8_t)(1u << k->param), MXV[t][k->param] = k->v;
            continue;
        }
        if (k->param >= FD_INSP)
            continue;
        for (s = 0; s < FD_NINS; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst) {
                LKM[t][s] |= (uint16_t)(1u << k->param), LKV[t][s][k->param] = k->v;
                if (tr->ins[s] == IN_SCOPE && k->param == SC_SHAPE && (int)lroundf(k->v) == 1)     /* a step's lock on NEXT: each one counts, the next step's too */
                    SCNX[t][s]++;
            }
    }
}
/* what the effect in that place shows of itself: a compressor's grip, a gate's opening; 1 for one that shows nothing */
float x_insert_gain(int t, int slot)
{
    const fx_at *q = &PLI[t & (FD_NT - 1)][slot & (FD_NINS - 1)];
    return q->st && q->cls->meter ? q->cls->meter(q->st) : 1;
}

/* ------------------------------------------------------------------ the basics' pictures (never the sound's thread) */
/* an effect's values as they play now (core.h): what a step's lock or a lane holds, over where they stand. Kept a
 * place each, so two who ask at once (the Move's screen and a page) write the same over the same */
void x_scope_next(int t, int s) { if (t >= 0 && t < FD_NT && s >= 0 && s < FD_NINS) SCNX[t][s]++; }
const float *x_ins_now(int t, int s)
{
    static float NOWV[FD_NT][FD_NINS][FD_INSP];
    float *o;
    uint16_t m;
    int i;
    t &= FD_NT - 1, s &= FD_NINS - 1;
    o = NOWV[t][s], m = (uint16_t)(LKM[t][s] | LNM[t][s]);
    for (i = 0; i < FD_INSP; i++)
        o[i] = (m >> i) & 1u ? LKV[t][s][i] : P.t[t].insp[s][i];
    return o;
}
static void *tap_at(int t, int s, const fd_fxclass *c, const float **p)
{
    const fx_at *q;
    if (t >= 0 && t < FD_NT && s >= 0 && s < FD_NINS)
        q = &PLI[t][s], *p = x_ins_now(t, s);           /* (a picture follows its effect's locks: 166) */
    else if (t == FD_NT || t == FD_NT + 1)
        q = &PLR[t - FD_NT], *p = P.retp[t - FD_NT];
    else
        return 0;
    return q->cls == c && q->st ? q->st : 0;
}
static float tap_ch(const tap_t *z, int ch, uint32_t i)  /* one frame as CHANNEL has it: L, R, L+R, (L and R), MID, SIDE */
{
    const float a = z->buf[0][i & (TAPN - 1)], b = z->buf[1][i & (TAPN - 1)];
    return ch == 0 || ch == 3 ? a : ch == 1 ? b : ch == 2 ? a + b : ch == 4 ? (a + b) * 0.5f : (a - b) * 0.5f;
}
static float todb(float v) { return v > 1e-6f ? 20.0f * log10f(v) : -120.0f; }
/* SCOPE: TIME, SYNC, BEAT, GAIN (times), CHANNEL, TRIGGER, LEVEL (dB; its bottom the middle), FREEZE, KIND (devices.c). What comes back: [0] what is drawn
 * (0 one wave, 1 two, one over the other, 2 XY), [1] the peak and [2] the level (dB) of what is shown, [3] how much of
 * the picture is filled yet (0..1: a NOTE trigger's picture fills as the note goes on); then FD_SCOPEW lowest and
 * FD_SCOPEW highest of the first wave across the picture, the same of the second; or, XY, 2 FD_SCOPEW lefts then as
 * many rights. Heights are times GAIN, 1 the picture's edge */
const float *x_scope_view(int t, int s)
{
    static const float BEATS[8] = { 0.125f, 0.25f, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2, 4 };     /* TIME with SYNC: the delay's list, 1/32 to a bar (10.12) */
    const float *p;
    scope_t *z = tap_at(t, s, &C_SCOPE, &p);
    tap_t *k;
    float *v, g, pk = 0;
    double sq = 0;
    int len, ch, trig, mode, sync, i, c;
    uint32_t w, from;
    if (!z)
        return 0;
    k = &z->tap, v = z->a[VA].view;
    k->seen = FD_SR * 2;                                /* keep recording for two seconds more */
    if (FROZEN) {                                       /* (the one last worked out; this one is, before the next screen) */
        want(0, t, s, 0);
        return v;
    }
    w = k->w;
    ch = (int)(p[SC_CHAN] + 0.5f), trig = (int)(p[SC_TRIG] + 0.5f), sync = p[SC_SYNC] > 0.5f;
    len = sync ? (int)(BEATS[qt_div(p[SC_TIME])] * 60.0f / (P.bpm > 20 ? P.bpm : 120) * FD_SR) : (int)(expmap(1, 1000, p[SC_TIME]) * FD_SR / 1000.0f);
    len = len < 16 ? 16 : len > FD_SR ? FD_SR : len;
    if ((uint64_t)len > k->total)
        len = (int)(k->total < 16 ? 16 : k->total);
    g = expmap(1, 64, p[SC_GAIN]);
    mode = (int)(p[SC_KIND] + 0.5f) == 1 ? 2 : ch == 3 ? 1 : 0;      /* (KIND: 1 XY; the kinds for looks ask x_scope_art) */
    from = w - (uint32_t)len;
    v[3] = 1;
    if (trig == 1 || trig == 2) {                       /* the newest crossing of LEVEL that leaves a whole picture after it */
        const float lv = p[SC_LEVEL] <= 0.001f ? 0 : powf(10.0f, (-60.0f + p[SC_LEVEL] * 60.0f) / 20.0f), sg = trig == 1 ? 1.0f : -1.0f;
        const int back = len < FD_SR / 2 ? FD_SR / 2 : len;
        for (i = 1; i < back && (uint32_t)(len + i + 1) < TAPN; i++) {
            const uint32_t at = w - (uint32_t)len - (uint32_t)i;
            if (sg * (tap_ch(k, ch, at - 1) - lv) < 0 && sg * (tap_ch(k, ch, at) - lv) >= 0) {
                from = at;
                break;
            }
        }
    }
    if (sync) {                                         /* SYNC: the sweep starts on the beat (10.12), the newest division's start that has a whole picture after it */
        const double per = BEATS[qt_div(p[SC_TIME])] * 60.0 / (P.bpm > 20 ? P.bpm : 120) * FD_SR;
        const int64_t tk = q_song_tick();
        const double at = tk >= 0 ? (double)tk / FD_BAR * 4 * 60.0 / (P.bpm > 20 ? P.bpm : 120) * FD_SR : (double)k->clk;
        const int ago = (int)fmod(at, per);
        if (ago >= len)
            from = w - (uint32_t)ago;
        else if (ago + per < TAPN - 1 && (uint64_t)(ago + per) <= k->total)
            from = w - (uint32_t)(ago + (int)per);
    } else if (trig == 3 && t < FD_NT) {                /* the track's newest note: the picture starts there, and stands still while it is held */
        const uint64_t nf = d_note_frame(t), clk = k->clk;
        if (nf && nf <= clk && clk - nf < TAPN - 1) {
            const int ago = (int)(clk - nf);
            from = w - (uint32_t)ago;
            if (ago < len)
                v[3] = (float)ago / (float)len;
        }
    }
    v[0] = (float)mode;
    if (mode == 2) {                                    /* XY: left across, right up */
        for (i = 0; i < 2 * FD_SCOPEW; i++) {
            const uint32_t at = from + (uint32_t)((int64_t)i * len / (2 * FD_SCOPEW));
            const float a = k->buf[0][at & (TAPN - 1)], b = k->buf[1][at & (TAPN - 1)];
            v[4 + i] = a * g, v[4 + 2 * FD_SCOPEW + i] = b * g;
        }
    } else
        for (c = 0; c < (mode == 1 ? 2 : 1); c++) {
            const int cc = mode == 1 ? c : ch;
            for (i = 0; i < FD_SCOPEW; i++) {
                const int a = (int)((int64_t)i * len / FD_SCOPEW), b = (int)((int64_t)(i + 1) * len / FD_SCOPEW);
                float lo = 1e9f, hi = -1e9f;
                int j;
                for (j = a; j < (b > a ? b : a + 1); j++) {
                    const float y = tap_ch(k, cc, from + (uint32_t)j);
                    lo = y < lo ? y : lo, hi = y > hi ? y : hi;
                    if (fabsf(y) > pk) pk = fabsf(y);
                    sq += (double)y * y;
                }
                if ((float)i / FD_SCOPEW >= v[3] && v[3] < 1)
                    lo = hi = 0;                        /* not yet come */
                v[4 + c * 2 * FD_SCOPEW + i] = lo * g, v[4 + c * 2 * FD_SCOPEW + FD_SCOPEW + i] = hi * g;
            }
        }
    if (mode == 2)
        for (i = 0; i < len; i++) {
            const float y = tap_ch(k, 4, from + (uint32_t)i);
            if (fabsf(y) > pk) pk = fabsf(y);
            sq += (double)y * y;
        }
    v[1] = todb(pk), v[2] = todb((float)sqrt(sq / (double)(len * (mode == 1 ? 2 : 1))));
    return v;
}

/* SPECTRUM: BLOCK, CHANNEL, REFRESH, AVERAGE, GRAPH, MAX, SCALE, RANGE, (8 and 9 unused), SLOPE, FREEZE. What comes back:
 * [0] npts, [1] the top and [2] the bottom of the picture (dB), [3] the loudest place's frequency and [4] its level,
 * [5] 0; then npts frequencies (Hz, where each place is), npts levels (dB, averaged and sloped), npts held peaks */
static float FRa[2][16384], FIa[2][16384];        /* (each asker's own: VA) */
#define FR FRa[VA]
#define FI FIa[VA]
static void fft(float *re, float *im, int n)            /* in place, radix 2 */
{
    int i, j, k, m;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float a = re[i]; re[i] = re[j], re[j] = a;
            a = im[i], im[i] = im[j], im[j] = a;
        }
    }
    for (m = 2; m <= n; m <<= 1) {
        const double th = -2 * 3.14159265358979 / m;
        const float wr = (float)cos(th), wi = (float)sin(th);
        for (k = 0; k < n; k += m) {
            float cr = 1, ci = 0;
            for (j = 0; j < m / 2; j++) {
                const int a = k + j, b = a + m / 2;
                const float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr, nr = cr * wr - ci * wi;
                re[b] = re[a] - tr, im[b] = im[a] - ti, re[a] += tr, im[a] += ti;
                ci = cr * wi + ci * wr, cr = nr;
            }
        }
    }
}
/* SCOPE's kinds (docs/DEVICES-PLAN.md 10.11): FRACTAL, TUNNEL, STARFIELD, PLASMA and BARS, worked out here from the
 * tap by whoever asks (the page's worklet, the Move's screen), never in the sound's thread, so the page and the Move
 * show the same thing at their own sizes. Values: 8 KIND (0 WAVE, 1 XY, then these five), 9 SPEED, 10 REACT, 11 FOLLOWS
 * (LEVEL, BASS, HIGHS, NOTE), 12 SHAPE (0..2, read by the kind), 7 FREEZE, 1 SYNC (one cycle a bar). What comes back:
 * [0] KIND, [1] the peak and [2] the level (dB) of the newest frames, [3] what FOLLOWS hears (0..1), [4] SHAPE, [5] W,
 * [6] H, [7] how many items; from [8] the items:
 *   FRACTAL, PLASMA: W x H cells, row by row, each 0 (nothing) to 4 (full ink): the dithers' five levels. Asked
 *   for at no size (W 0), what they are made from instead, for the page to draw them in its own thread: FRACTAL the
 *   constant (real, imaginary), PLASMA its time and the fourth sine's centre (x, y, 0..1 of the picture);
 *   TUNNEL: twelve rectangles, smallest first, each its size (1: the picture's edge) and its centre (x, y, -1..1);
 *   STARFIELD: sixty stars, each x, y (-1..1, outside not drawn) and its size (1 or 2 dots);
 *   BARS: twenty-four heights 0..1, low to high */
#define SC_STARS 60
#define SC_BARS 24
#define SC_RINGS 12
#define SC_FHEAD 20             /* FEVER DREAM: where the sound's newest frames begin in what comes back, and how many */
#define SC_FWAVE 256
#define SC_ARTMAX (8 + 320 * 200)
static float SCARTa[2][SC_ARTMAX];
#define SCART SCARTa[VA]
static float sc_rand(uint32_t *r) { *r = *r * 1664525u + 1013904223u; return (float)(*r >> 8) / 16777216.0f; }
static void sc_star(scope_t *z, int i, int shape, int fresh)       /* a star (re)born: OUT far away, IN near, ACROSS at the right */
{
    float *s = z->a[VA].star[i];
    s[0] = sc_rand(&z->a[VA].rng) * 2 - 1, s[1] = sc_rand(&z->a[VA].rng) * 2 - 1;
    if (shape == 2) {                                   /* ACROSS: a depth for its speed, born at the right edge */
        s[2] = 0.15f + 0.85f * sc_rand(&z->a[VA].rng);
        if (!fresh)
            s[0] = 1.0f;
    } else if (fresh)
        s[2] = 0.12f + 0.88f * sc_rand(&z->a[VA].rng);
    else
        s[2] = shape == 1 ? 0.12f + 0.06f * sc_rand(&z->a[VA].rng) : 1.0f;
}
/* what FOLLOWS hears in the newest frames: LEVEL, BASS (under 200 Hz), HIGHS (over 4 kHz), 0..1 over -60..0 dB */
static float sc_hear(const tap_t *k, int what)
{
    const uint32_t w = k->w;
    const float a2 = 1.0f - expf(-2 * PI * 200.0f / FD_SR), a4 = 1.0f - expf(-2 * PI * 4000.0f / FD_SR);
    float l1 = 0, l2 = 0, h1 = 0, y;
    double sq = 0;
    int i;
    for (i = 0; i < 2048; i++) {                        /* the first half warms the filters, the second is measured */
        const float x = tap_ch(k, 4, w - 2048u + (uint32_t)i);
        l1 += (x - l1) * a2, l2 += (l1 - l2) * a2, h1 += (x - h1) * a4;
        y = what == 1 ? l2 : what == 2 ? x - h1 : x;
        if (i >= 1024)
            sq += (double)y * y;
    }
    y = todb((float)sqrt(sq / 1024) * (what == 0 ? 1.0f : 2.0f));
    return y < -60 ? 0 : y > 0 ? 1 : (y + 60) / 60;
}
/* What FEVER DREAM hears (docs/M0-AUDIT.md 165), as the visualizer took it from a browser's analyser, since it was
 * made on one and its own code does the rest: out[0] the level (the newest 2048 frames' RMS, times 2.6), out[1..3] the
 * bass (35 to 180 Hz), the middle (180 to 2400) and the highs (2400 to 12000): the spectrum of those frames under a
 * Blackman window, every bin's level in dB put on -100..-30 as 0..1, and the RMS of the band's bins. All 0..1 */
static void sc_fever_hear(const tap_t *k, float *out)
{
    static const float BAND[3][2] = { { 35, 180 }, { 180, 2400 }, { 2400, 12000 } };
    const int n = 2048;
    const float step = FD_SR / (float)n;
    double sq = 0;
    int i, b;
    for (i = 0; i < n; i++) {
        const float x = tap_ch(k, 4, k->w - (uint32_t)n + (uint32_t)i), u = 2 * PI * (float)i / (float)n;
        sq += (double)x * x;
        FR[i] = x * (0.42f - 0.5f * cosf(u) + 0.08f * cosf(2 * u)), FI[i] = 0;
    }
    out[0] = (float)sqrt(sq / n) * 2.6f, out[0] = out[0] > 1 ? 1 : out[0];
    fft(FR, FI, n);
    for (b = 0; b < 3; b++) {
        int a = (int)floorf(BAND[b][0] / step), z = (int)ceilf(BAND[b][1] / step);
        double s = 0;
        a = a < 1 ? 1 : a, z = z > n / 2 - 1 ? n / 2 - 1 : z;
        for (i = a; i <= z; i++) {
            const float m = sqrtf(FR[i] * FR[i] + FI[i] * FI[i]) / (float)n;
            float y = (20 * log10f(m > 1e-9f ? m : 1e-9f) + 100) / 70;
            y = y < 0 ? 0 : y > 1 ? 1 : y;
            s += (double)y * y;
        }
        out[1 + b] = (float)sqrt(s / (z - a + 1));
    }
}
const float *x_scope_art(int t, int s, int W, int H)
{
    static const float JC[3][2] = { { -0.4f, 0.6f }, { -0.8f, 0.156f }, { 0.36f, 0.1f } };    /* JULIA, DRAGON, DUST */
    const float *p;
    scope_t *z = tap_at(t, s, &C_SCOPE, &p);
    tap_t *k;
    float *v = SCART, dt, speed, react, fol, dph = 0;
    uint64_t now;
    int kind, shape, follows, frozen, sync, raster, i, j;
    if (!z)
        return 0;
    k = &z->tap;
    k->seen = FD_SR * 2;
    kind = (int)(p[SC_KIND] + 0.5f), shape = (int)(p[SC_SHAPE] + 0.5f), follows = (int)(p[SC_FOLLOWS] + 0.5f);
    kind = kind < 0 ? 0 : kind >= SC_KINDS ? SC_KINDS - 1 : kind, shape = shape < 0 ? 0 : shape > 2 ? 2 : shape;
    frozen = p[SC_FREEZE] > 0.5f, sync = p[SC_SYNC] > 0.5f, speed = p[SC_SPEED], react = p[SC_REACT];
    raster = W > 0 && H > 0;
    W = W < 1 ? 1 : W > 320 ? 320 : W, H = H < 1 ? 1 : H > 200 ? 200 : H;
    now = d_clock();
    dt = z->a[VA].clk ? (float)(int64_t)(now - z->a[VA].clk) / FD_SR : 0;
    dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
    z->a[VA].clk = now;
    if (!z->a[VA].rng) {
        z->a[VA].rng = 0x5C0FEu + (uint32_t)(t * 8 + s);
        for (i = 0; i < SC_STARS; i++)
            sc_star(z, i, shape, 1);
    }
    if (frozen)                                         /* FREEZE: the picture stands */
        dt = 0;
    else {
        /* what FOLLOWS hears, smoothed: up at once, down over about 150 ms; NOTE jumps at each new note and falls */
        const uint64_t nf = t < FD_NT ? d_note_frame(t) : 0;
        float h;
        if (nf && nf != z->a[VA].note)
            z->a[VA].note = nf, z->a[VA].jump = 1;
        z->a[VA].jump *= expf(-dt / 0.25f);
        h = follows == 3 ? z->a[VA].jump : k->total > 2048 ? sc_hear(k, follows) : 0;
        z->a[VA].fol = h > z->a[VA].fol ? h : z->a[VA].fol + (h - z->a[VA].fol) * (1.0f - expf(-dt / 0.15f));
    }
    fol = z->a[VA].fol;
    if (!frozen) {                                      /* the motion: SPEED's own, or SYNC's one cycle a bar; REACT adds to it for TUNNEL and STARFIELD */
        const float add = (kind == 3 || kind == 4) ? react * fol * 1.5f : 0;
        if (sync) {
            const int64_t tk = q_song_tick();
            const double bars = tk >= 0 ? (double)tk / FD_BAR : (double)now * (P.bpm > 20 ? P.bpm : 120) / (60.0 * FD_SR * 4);
            const double f = bars - floor(bars);
            dph = (float)(f - z->a[VA].ph + (f < z->a[VA].ph - 0.5 ? 1 : 0));
            dph = dph < 0 ? 0 : dph > 0.5f ? 0 : dph;
            z->a[VA].ph = (float)f;
            dph += add * dt;
        } else {
            dph = (0.02f + 0.5f * speed + add) * dt;
            z->a[VA].ph += dph, z->a[VA].ph -= floorf(z->a[VA].ph);
        }
    }
    v[0] = (float)kind, v[3] = fol, v[4] = (float)shape, v[5] = (float)W, v[6] = (float)H, v[7] = 0;
    {
        float pk = 0;
        double sq = 0;
        for (i = 0; i < 1024; i++) {
            const float y = tap_ch(k, 4, k->w - 1024u + (uint32_t)i);
            pk = fabsf(y) > pk ? fabsf(y) : pk, sq += (double)y * y;
        }
        v[1] = todb(pk), v[2] = todb((float)sqrt(sq / 1024));
    }
    if (kind == 2) {                                    /* FRACTAL: a Julia set; its constant turns round a small circle, widened by what is heard */
        const float r = 0.012f + 0.08f * react * fol, an = 2 * PI * z->a[VA].ph;
        const float cr = JC[shape][0] + r * cosf(an), ci = JC[shape][1] + r * sinf(an), sy = 1.9f / (float)H, sx = sy;
        v[8] = cr, v[9] = ci, v[7] = 2;
        for (j = 0; j < H && raster; j++)
            for (i = 0; i < W; i++) {
                float zr = ((float)i + 0.5f - W * 0.5f) * sx, zi = ((float)j + 0.5f - H * 0.5f) * sy;
                int n;
                for (n = 0; n < 40 && zr * zr + zi * zi < 4; n++) {
                    const float nr = zr * zr - zi * zi + cr;
                    zi = 2 * zr * zi + ci, zr = nr;
                }
                v[8 + j * W + i] = n >= 40 ? 4 : n >= 16 ? 3 : n >= 9 ? 2 : n >= 6 ? 1 : 0;
            }
        if (raster)
            v[7] = (float)(W * H);
    } else if (kind == 5) {                             /* PLASMA: four sines summed, the fourth's centre moved by what is heard */
        const float tt = 2 * PI * z->a[VA].ph, asp = (float)W / (float)H;
        const float cu = 0.5f + 0.45f * react * fol * cosf(tt * 2), cx = asp * cu, cy = 0.5f + 0.45f * react * fol * sinf(tt * 3);
        v[8] = tt, v[9] = cu, v[10] = cy, v[7] = 3;
        for (j = 0; j < H && raster; j++)
            for (i = 0; i < W; i++) {
                const float x = asp * ((float)i + 0.5f) / (float)W, y = ((float)j + 0.5f) / (float)H;
                const float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
                float f, u;
                int lv;
                if (shape == 2)                         /* RINGS: the fourth's rings first */
                    f = 2.2f * sinf(d * 22 - tt * 2) + 0.9f * sinf(x * 5 + tt) + 0.9f * sinf(y * 6 - tt);
                else
                    f = sinf(x * 7 + tt) + sinf(y * 6 - tt) + sinf((x + y) * 5 + tt) + sinf(d * 12 - tt);
                u = (f + 4) / 8;
                if (shape == 1)                         /* BANDS: the levels as contours */
                    u = u * 3 - floorf(u * 3);
                lv = (int)(u * 5);
                v[8 + j * W + i] = (float)(lv < 0 ? 0 : lv > 4 ? 4 : lv);
            }
        if (raster)
            v[7] = (float)(W * H);
    } else if (kind == SC_FEVER || kind == SC_LIGHT || kind == SC_ZOE) {      /* (LIGHTHOUSE is moved by the same: 169; and ZOETROPE: 170) */
        /* FEVER DREAM (docs/M0-AUDIT.md 165): the owner's visualizer. What it is moved by, for whoever draws it: the
         * sound at the tap in its three bands, the track's newest note, the song's place. The page gives these to
         * the visualizer itself; the Move draws its own from them (fever.c) when a picture is asked for */
        int pitch, vel, held;
        const uint32_t nn = t < FD_NT ? d_note_last(t, &pitch, &vel, &held) : (pitch = vel = held = 0, 0u);
        const int64_t tk = q_song_tick();
        const int warm = k->total > 2048 && !frozen;
        v[8] = v[9] = v[10] = v[11] = 0;
        if (warm)
            sc_fever_hear(k, v + 8);
        v[12] = (float)(nn & 0xFFFFu), v[13] = (float)pitch, v[14] = (float)vel, v[15] = (float)held;
        v[16] = tk >= 0 ? (float)((double)tk / (FD_BAR / 4.0)) : -1, v[17] = P.bpm > 20 ? P.bpm : 120;
        v[SC_FNEXT] = t < FD_NT ? (float)SCNX[t][s & (FD_NINS - 1)] : 0, v[19] = 0;       /* (how often a lock has said NEXT) */
        for (i = 0; i < SC_FWAVE; i++)                  /* the newest of the sound itself, every fourth frame */
            v[SC_FHEAD + i] = tap_ch(k, 4, k->w - (uint32_t)(4 * SC_FWAVE) + (uint32_t)(4 * i));
        v[7] = SC_FHEAD - 8 + SC_FWAVE;
    } else if (kind == 3) {                             /* TUNNEL: twelve rectangles growing toward the viewer; what is heard pushes the centre */
        const float push = 0.6f * react * fol, an = 2 * PI * z->a[VA].ph * 0.5f;
        z->a[VA].tun += dph * (SC_RINGS > 0 ? 1 : 0), z->a[VA].tun -= floorf(z->a[VA].tun);
        for (i = 0; i < SC_RINGS; i++) {
            float d = (float)i / SC_RINGS + z->a[VA].tun;
            d -= floorf(d);
            {
                const float sz = 0.05f * powf(22.0f, d);
                v[8 + 3 * i] = sz, v[9 + 3 * i] = push * cosf(an) * (1 - (sz > 1 ? 1 : sz)), v[10 + 3 * i] = push * sinf(an) * (1 - (sz > 1 ? 1 : sz));
            }
        }
        for (i = 0; i < SC_RINGS; i++)                  /* smallest first */
            for (j = i + 1; j < SC_RINGS; j++)
                if (v[8 + 3 * j] < v[8 + 3 * i]) {
                    int c;
                    for (c = 0; c < 3; c++) { const float a = v[8 + 3 * i + c]; v[8 + 3 * i + c] = v[8 + 3 * j + c], v[8 + 3 * j + c] = a; }
                }
        v[7] = SC_RINGS;
    } else if (kind == 4) {                             /* STARFIELD: sixty stars, OUT from the centre, IN toward it, or ACROSS */
        const float mv = dph * 1.6f;
        for (i = 0; i < SC_STARS; i++) {
            float *st = z->a[VA].star[i], px, py;
            if (shape == 2) {
                st[0] -= mv * (1.25f - st[2]) * 2;
                if (st[0] < -1) sc_star(z, i, shape, 0);
                px = st[0], py = st[1];
            } else {
                st[2] += shape == 1 ? mv * st[2] * 2 : -mv * st[2] * 2;
                px = st[0] * 0.12f / st[2], py = st[1] * 0.12f / st[2];
                if (st[2] < 0.04f || st[2] > 1.0f || fabsf(px) > 1.05f || fabsf(py) > 1.05f)
                    sc_star(z, i, shape, 0), px = st[0] * 0.12f / st[2], py = st[1] * 0.12f / st[2];
            }
            v[8 + 3 * i] = px, v[9 + 3 * i] = py, v[10 + 3 * i] = shape == 2 ? (st[2] < 0.4f ? 2 : 1) : (st[2] < 0.15f ? 2 : 1);
        }
        v[7] = SC_STARS;
    } else if (kind == 6) {                             /* BARS: 24 from the spectrum; REACT their height, SPEED how fast they fall */
        const int n = 1024;
        const float norm = 16.0f / ((float)n * (float)n), fall = (0.3f + 4.0f * speed) * dt, gain = 0.3f + 1.4f * react;
        for (i = 0; i < n; i++) {
            const float h = 0.5f - 0.5f * cosf(2 * PI * (float)i / (float)n);
            FR[i] = tap_ch(k, 4, k->w - (uint32_t)n + (uint32_t)i) * h, FI[i] = 0;
        }
        fft(FR, FI, n);
        for (i = 0; i < SC_BARS; i++) {
            const float f0 = 40.0f * powf(400.0f, (float)i / SC_BARS), f1 = 40.0f * powf(400.0f, (float)(i + 1) / SC_BARS), bw = FD_SR / (float)n;
            int b0 = (int)(f0 / bw + 0.5f), b1 = (int)(f1 / bw + 0.5f), b;
            float m = 0, h;
            b0 = b0 < 1 ? 1 : b0, b1 = b1 < b0 ? b0 : b1 > n / 2 ? n / 2 : b1;
            for (b = b0; b <= b1; b++) {
                const float e = (FR[b] * FR[b] + FI[b] * FI[b]) * norm;
                m = e > m ? e : m;
            }
            h = (10.0f * log10f(m > 1e-12f ? m : 1e-12f) + 60) / 60 * gain;
            h = h < 0 ? 0 : h > 1 ? 1 : h;
            if (frozen)
                h = z->a[VA].bar[i];
            z->a[VA].bar[i] = h > z->a[VA].bar[i] ? h : z->a[VA].bar[i] - fall > h ? z->a[VA].bar[i] - fall : h;
            v[8 + i] = z->a[VA].bar[i];
        }
        v[7] = SC_BARS;
    }
    return v;
}

static float sp_freq(int scale, int i, int n)           /* where place i of n is: LIN 0..20 kHz evenly; LOG and SEMITONES 20 Hz..20 kHz by ratio */
{
    return scale == 0 ? 20000.0f * (float)i / (float)(n - 1) : 20.0f * powf(1000.0f, (float)i / (float)(n - 1));
}
/* the newest n frames of a tap, as channel ch has them, into SPN places by SCALE, each place's power moved toward the
 * reading by its share a (1: the reading alone) */
static void sp_read(const tap_t *k, int n, int ch, int scale, float *pw, float a)
{
    const uint32_t w = k->w;
    const float norm = 16.0f / ((float)n * (float)n); /* a sine peaking at 1 reads 0 dB (Hann's half, the one side); between two bins up to 1.4 dB less */
    int i;
    for (i = 0; i < n; i++) {
        const float h = 0.5f - 0.5f * cosf(2 * PI * (float)i / (float)n);
        FR[i] = tap_ch(k, ch, w - (uint32_t)n + (uint32_t)i) * h, FI[i] = 0;
    }
    fft(FR, FI, n);
    for (i = 0; i < SPN; i++) {                         /* each place: the loudest bin from it to the next */
        const float f0 = sp_freq(scale, i, SPN), f1 = sp_freq(scale, i + 1, SPN), bw = FD_SR / (float)n;
        int b0 = (int)(f0 / bw + 0.5f), b1 = (int)(f1 / bw + 0.5f), b;
        float m = 0;
        b0 = b0 < 1 ? 1 : b0 > n / 2 ? n / 2 : b0, b1 = b1 < b0 ? b0 : b1 > n / 2 ? n / 2 : b1;
        if (b1 <= b0 + 1) {                             /* narrower than a bin (the lows): between the two nearest, not a step */
            const float fb = f0 / bw;
            int k0 = (int)fb;
            float u;
            k0 = k0 < 1 ? 1 : k0 > n / 2 - 1 ? n / 2 - 1 : k0, u = fb - (float)k0, u = u < 0 ? 0 : u > 1 ? 1 : u;
            m = ((FR[k0] * FR[k0] + FI[k0] * FI[k0]) * (1 - u) + (FR[k0 + 1] * FR[k0 + 1] + FI[k0 + 1] * FI[k0 + 1]) * u) * norm;
        } else
            for (b = b0; b <= b1; b++) {
                const float e = (FR[b] * FR[b] + FI[b] * FI[b]) * norm;
                m = e > m ? e : m;
            }
        pw[i] += (m - pw[i]) * a;
    }
}
const float *x_spectrum_view(int t, int s, int npts)
{
    static const int BLK[] = { 1024, 2048, 4096, 8192, 16384 };
    static const float SLOPE[] = { 0, 3, 4.5f };
    const float *p;
    spect_t *z = tap_at(t, s, &C_SPECT, &p);
    tap_t *k;
    float *v;
    int i, n, ch, scale, key;
    if (!z)
        return 0;
    k = &z->tap, v = z->a[VA].view;
    k->seen = FD_SR * 2;
    npts = npts < 2 ? 2 : npts > FD_SPECW ? FD_SPECW : npts;
    n = BLK[(int)(p[0] + 0.5f) % 5], ch = (int)(p[1] + 0.5f) % 5, scale = (int)(p[6] + 0.5f) % 3;
    if (ch == 3) ch = 4; else if (ch == 4) ch = 5;    /* (its list has no "L and R": MID and SIDE are tap_ch's 4 and 5) */
    key = n * 16 + ch * 4 + scale;
    if (key != z->a[VA].key || p[5] < 0.5f) {                 /* the max is let go when MAX is off, and all starts again when what is read changes */
        if (key != z->a[VA].key)
            for (i = 0; i < SPN; i++)
                z->a[VA].pw[i] = 0;
        for (i = 0; i < SPN; i++)
            z->a[VA].mx[i] = -200;
    }
    if (key != z->a[VA].key || k->total - z->a[VA].last >= (uint64_t)(expmap(10, 500, p[2]) * FD_SR / 1000.0f)) {
        if (FROZEN)                                     /* (the transform: not now. The picture is made from the last one's reading) */
            want(1, t, s, npts);
        else {
            z->a[VA].key = key, z->a[VA].last = k->total;
            sp_read(k, n, ch, scale, z->a[VA].pw, 1.0f / (p[3] < 1 ? 1 : p[3]));      /* AVERAGE: each new reading's share */
        }
    }
    {
        const float sl = SLOPE[(int)(p[10] + 0.5f) % 3];
        float top = -200, pkf = 0;
        v[0] = (float)npts;
        for (i = 0; i < npts; i++) {
            const int a = i * SPN / npts, b = (i + 1) * SPN / npts;
            const float f = sp_freq(scale, a, SPN);
            float m = 0, d;
            int j;
            for (j = a; j < (b > a ? b : a + 1); j++)
                m = z->a[VA].pw[j] > m ? z->a[VA].pw[j] : m;
            d = (m > 1e-14f ? 10.0f * log10f(m) : -140.0f) + (f > 1 ? sl * log2f(f / 1000.0f) : 0);
            v[6 + i] = f, v[6 + npts + i] = d;
            for (j = a; j < (b > a ? b : a + 1); j++)
                if (d > z->a[VA].mx[j]) z->a[VA].mx[j] = d;
            v[6 + 2 * npts + i] = z->a[VA].mx[a];
            if (d > top) top = d, pkf = f;
        }
        v[3] = pkf, v[4] = top;
        const int rg = (int)(p[7] + 0.5f);
        if (rg <= 0)                                    /* RANGE AUTO: the loudest a little under the top, 90 dB shown */
            v[1] = 6.0f * ceilf((top + 3) / 6.0f), v[1] = v[1] < -30 ? -30 : v[1], v[2] = v[1] - 90;    /* (never under -30: silence is not drawn as a wall) */
        else                                            /* 48, 72, 96 or 120 dB: the top at 0 dB, the bottom that far under (10.9) */
            v[1] = 0, v[2] = -24.0f - 24.0f * (float)(rg > 4 ? 4 : rg);
        v[5] = 0;
    }
    return v;
}

/* the panels' live pictures for the basics, one call for any of them (core/view.c w_fxview): [0] how many numbers
 * follow, then UTILITY: the peaks in, left and right, and out, since the last look; WIDTH: how well it folds to
 * mono (0 it cancels, 0.5 two sounds unrelated, 1 mono), then FD_WDOTS lefts and as many rights of what leaves;
 * SCOPE: x_scope_view's; SPECTRUM: x_spectrum_view's at n places */
#define FD_WDOTS 160
const float *x_fx_view(int t, int s, int n)
{
    static float va[2][1 + 8 + 320 * 200];              /* (the largest: SCOPE's kinds at 320 by 200 cells; each asker's own) */
    float *const v = va[VA];
    const fx_at *q;
    const float *p;
    int i;
    if (t >= 0 && t < FD_NT && s >= 0 && s < FD_NINS) q = &PLI[t][s];
    else if (t == FD_NT || t == FD_NT + 1) q = &PLR[t - FD_NT];
    else return 0;
    v[0] = 0;
    if (!q->st || !q->cls)
        return v;
    if (q->cls == &C_UTIL) {
        util_t *z = q->st;
        for (i = 0; i < 4; i++)
            v[1 + i] = z->pk[i], z->pk[i] = 0;
        v[0] = 4;
    } else if (q->cls == &C_WIDTH) {
        width_t *z = q->st;
        const uint32_t w = z->tw;
        double ss = 0, sm = 0;
        z->seen = FD_SR;
        for (i = 0; i < WTAP; i++) {
            const float a = z->tap[0][(w + i) & (WTAP - 1)], b = z->tap[1][(w + i) & (WTAP - 1)];
            ss += (double)a * a + (double)b * b, sm += (double)(a + b) * (a + b);
        }
        v[1] = ss > 1e-12 ? (float)(sm / (2 * ss)) : 1;
        for (i = 0; i < FD_WDOTS; i++) {
            const uint32_t at = (w - (uint32_t)WTAP + (uint32_t)(i * WTAP / FD_WDOTS)) & (WTAP - 1);
            v[2 + i] = z->tap[0][at], v[2 + FD_WDOTS + i] = z->tap[1][at];
        }
        v[0] = 1 + 2 * FD_WDOTS;
    } else if (q->cls == &C_SCOPE && n >= 1 && t < FD_NT && x_ins_now(t, s)[SC_KIND] >= 1.5f && (p = x_scope_art(t, s, n / 1000, n % 1000))) {
        const int k = 8 + (int)p[7] * ((int)p[0] == 3 || (int)p[0] == 4 ? 3 : 1);     /* SCOPE's kinds for looks (10.11): n is W * 1000 + H, or 1 for what FRACTAL and PLASMA are made from */
        memcpy(v + 1, p, sizeof(float) * (size_t)k), v[0] = (float)k;
    } else if (q->cls == &C_SCOPE && (p = x_scope_view(t, s))) {
        memcpy(v + 1, p, sizeof(float) * FD_SCOPEV), v[0] = FD_SCOPEV;
    } else if (q->cls == &C_EQ8 && (p = x_eq8_view(t, s, n < 2 ? 256 : n))) {
        const int k = 4 + 4 * (int)p[0];
        memcpy(v + 1, p, sizeof(float) * (size_t)k), v[0] = (float)k;
    } else if (q->cls == &C_SPECT && (p = x_spectrum_view(t, s, n))) {
        const int k = 6 + 3 * (n < 2 ? 2 : n > FD_SPECW ? FD_SPECW : n);
        memcpy(v + 1, p, sizeof(float) * (size_t)k), v[0] = (float)k;
    }
    return v;
}

/* EQ 8's picture: [0] npts, [1] MODE, [2] EDIT, [3] the spectrum's top in dB (0: none drawn); then npts frequencies
 * (20 Hz to 20 kHz by ratio), the set being edited's curve (dB), the other set's (dB; all 0 in STEREO), the spectrum
 * (dB) of the channel being edited, PRE or POST as SPECTRUM says. The curves are the filters' own response, as they
 * are now (so they move with modulation) */
static float e8_db(const e8filt *f, float w)
{
    double m = 1;
    int k;
    for (k = 0; k < f->n; k++) {
        const float *c = f->c[k];
        const double cr = cos(w), ci = -sin(w), c2r = cos(2 * w), c2i = -sin(2 * w);
        const double nr = c[0] + c[1] * cr + c[2] * c2r, ni = c[1] * ci + c[2] * c2i, dr = 1 + c[3] * cr + c[4] * c2r, di = c[3] * ci + c[4] * c2i;
        m *= sqrt((nr * nr + ni * ni) / (dr * dr + di * di + 1e-30));
    }
    return (float)(20 * log10(m > 1e-12 ? m : 1e-12));
}
const float *x_eq8_view(int t, int s, int npts)
{
    static float va[2][4 + 4 * 512];
    float *const v = va[VA];
    const fx_at *q;
    const int16_t *b;
    eq8_t *z;
    int i, k, mode, edit, spec;
    float sr;
    if (t < 0 || t >= FD_NT || s < 0 || s >= FD_NINS)
        return 0;
    q = &PLI[t][s];
    if (q->cls != &C_EQ8 || !q->st)
        return 0;
    z = q->st, b = P.t[t].iblob[s];
    npts = npts < 2 ? 2 : npts > 512 ? 512 : npts;
    mode = b[E8_MODE] < 0 || b[E8_MODE] > 2 ? 0 : b[E8_MODE], edit = mode && b[E8_EDIT] ? 1 : 0, spec = b[E8_SPEC];
    sr = z->os ? 2.0f * FD_SR : (float)FD_SR;
    v[0] = (float)npts, v[1] = (float)mode, v[2] = (float)edit, v[3] = 0;
    for (i = 0; i < npts; i++) {
        const float f = sp_freq(1, i, npts), w = 2 * PI * f / sr;
        float a = 0, o = 0;
        for (k = 0; k < 8; k++) {
            a += e8_db(&z->f[edit * 8 + k], w);
            if (mode)
                o += e8_db(&z->f[(1 - edit) * 8 + k], w);
        }
        v[4 + i] = f, v[4 + npts + i] = a, v[4 + 2 * npts + i] = o, v[4 + 3 * npts + i] = -200;
    }
    if (spec == 1 || spec == 2) {                       /* the spectrum behind: asked for, so it records */
        const int ch = mode == 0 ? 4 : mode == 1 ? edit : 4 + edit, key = ch * 4 + spec;
        z->tap.seen = FD_SR * 2;
        if (key != z->a[VA].key)
            memset(z->a[VA].pw, 0, sizeof z->a[VA].pw), z->a[VA].key = key;
        if (z->tap.total >= 4096 && z->tap.total - z->a[VA].last >= FD_SR / 25) {
            if (FROZEN)
                want(2, t, s, npts);
            else {
                z->a[VA].last = z->tap.total;
                sp_read(&z->tap, 4096, ch, 1, z->a[VA].pw, 0.5f);
            }
        }
        for (i = 0; i < npts; i++) {
            const int a = i * SPN / npts, e = (i + 1) * SPN / npts;
            float m = 0;
            int j;
            for (j = a; j < (e > a ? e : a + 1); j++)
                m = z->a[VA].pw[j] > m ? z->a[VA].pw[j] : m;
            v[4 + 3 * npts + i] = m > 1e-14f ? 10.0f * log10f(m) : -140.0f;
        }
        v[3] = 1;
    }
    return v;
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
    const fd_fxctx x = { FD_SR, P.bpm, g_beats, 0, tr->iblob[s] };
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
    const fd_fxctx x = { FD_SR, P.bpm, g_beats, 1, 0 };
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
