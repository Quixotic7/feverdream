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

#include "badrec.h"
#include "brackish.h"
#include "cmd.h"
#include "core.h"
#include "verb.h"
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
typedef struct { float buf[2][CHN], ph, lp[2][2], fb[2], at[2][3]; int w, nv; } chor_t;     /* lp: TONE's, a side; fb: what FDBK puts back; at: each copy's delay now, for its picture */
typedef struct { float dl[2][DLN], lp[2]; double time; int w; } delay_t;      /* time: in frames, a double: a float stopped short of a long time, as far as 39 frames */
/* The denser tail (docs/mockups/fx/NOTES.md, the owner listens before it stays): 1, four all-passes after the combs
 * and two before them, so the tail fills sooner and is less grainy; 0, the tail it had (two after the combs), to the bit.
 * (Built with -DRV_DENSE=0 for the checks that compare the two) */
#ifndef RV_DENSE
#define RV_DENSE 1
#endif
#define RV_NAP (RV_DENSE ? 4 : 2)
typedef struct {
    float comb[2][NCOMB][CMAX], clp[2][NCOMB], ap[2][4][600], pre[PREN], cl[2][NCOMB];
    float din[2][160], hp[2], mc, ms;                   /* the two all-passes before the combs; LOCUT's state; MOD's turning pair */
    int cw, api[2][4], prew, dini[2];
} reverb_t;   /* cl: each comb's length now, on its way to the one SIZE asks for; cw: where the combs are written */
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


/* DRIVE: DRIVE, TONE, MIX, LEVEL, then CURVE, AUTO, 2X (docs/mockups/fx/NOTES.md). CURVE is SOFT (the tanh it always
 * had), HARD (cut flat at full level) or FOLD (folded back from full level, again and again). AUTO holds the level
 * where DRIVE at nothing has it with the SOFT curve: a sine 12 dB under full level comes out as loud whatever DRIVE
 * and CURVE are (worked out again only when they change). 2X runs the curve at twice the rate between two of EQ 8's
 * half-band filters, so most of what the curve makes above half the rate is taken away before it can fold back down
 * into the sound. It makes the sound 15 frames late (a third of a millisecond), and the dry sound MIX blends in
 * waits as long. Off, the curve, MIX and LEVEL are what they always were, to the bit */
#define HBN 31
static float HB[HBN];
static void hb_make(void);
#define DRLATE 15
typedef struct { float lp[2], x[2][32], y0[2][32], y1[2][32], kg, kc, comp; int at, os; } drive_t;    /* x: what came in; y0, y1: the curve's at twice the rate, the even and the odd */
static inline float drive_curve(int cv, float t)
{
    if (cv == 1)
        return t > 1 ? 1 : t < -1 ? -1 : t;
    if (cv == 2) {                                      /* a triangle: up to 1, down to -1, up again .. */
        float u = (t + 1) * 0.25f;
        u -= floorf(u);
        return 1 - 4 * fabsf(u - 0.5f);
    }
    return tanhf(t);
}
static float drive_rms(int cv, float g)                 /* how loud a sine 12 dB under full level comes out of the curve */
{
    const float nm = cv == 0 ? 1.0f / tanhf(g > 4 ? 4 : g) : 1.0f;
    double sq = 0;
    int i;
    for (i = 0; i < 64; i++) {
        const float y = drive_curve(cv, 0.25f * sinf(2 * PI * ((float)i + 0.5f) / 64) * g) * nm;
        sq += (double)y * y;
    }
    return (float)sqrt(sq / 64);
}
static void drive_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    drive_t *z = state;
    float *ch[2];
    const int cv = (int)(p[4] + 0.5f) < 0 ? 0 : (int)(p[4] + 0.5f) > 2 ? 2 : (int)(p[4] + 0.5f), aut = p[5] > 0.5f, os = p[6] > 0.5f;
    const float g = 1.0f + p[0] * p[0] * 40.0f, norm = cv == 0 ? 1.0f / tanhf(g > 4 ? 4 : g) : 1.0f;
    const float tc = 1.0f - expf(-2 * PI * expmap(400, 20000, p[1]) / FD_SR), out = p[3] * p[3] * 1.5625f;
    int i, c, j;
    (void)x;
    ch[0] = l, ch[1] = r;
    if (aut && (z->kg != g || z->kc != (float)cv || z->comp == 0)) {
        static float ref;
        if (ref == 0)
            ref = drive_rms(0, 1);
        z->kg = g, z->kc = (float)cv, z->comp = ref / drive_rms(cv, g);
    }
    if (os != z->os) {                                  /* into or out of twice the rate: the filters start afresh */
        memset(z->x, 0, sizeof z->x), memset(z->y0, 0, sizeof z->y0), memset(z->y1, 0, sizeof z->y1);
        z->os = os;
    }
    if (os)
        hb_make();
    for (c = 0; c < 2; c++) {
        int w = z->at;
        for (i = 0; i < n; i++) {
            float v = ch[c][i], y;
            if (!os)
                y = drive_curve(cv, v * g) * norm;
            else {
                /* Twice the rate, the sound put between noughts, through the half-band, the curve, the half-band, every
                 * other frame kept. Half the half-band's taps are nought and so are half of what they meet, so it is
                 * worked out from what is left: the even frame from the last 16 that came in, the odd one from the
                 * middle tap alone; and what goes out from the last 16 even ones and one odd one */
                float a = 0, o;
                w = (w + 1) & 31, z->x[c][w] = v;
                for (j = 0; j < 16; j++)
                    a += HB[2 * j] * z->x[c][(w - j) & 31];
                z->y0[c][w] = drive_curve(cv, 2 * a * g) * norm;
                z->y1[c][w] = drive_curve(cv, 2 * HB[HBN / 2] * z->x[c][(w - 7) & 31] * g) * norm;
                for (o = HB[HBN / 2] * z->y1[c][(w - 8) & 31], j = 0; j < 16; j++)
                    o += HB[2 * j] * z->y0[c][(w - j) & 31];
                y = o;
                v = z->x[c][(w - DRLATE) & 31];          /* (the dry sound as late as the wet: 15 frames) */
            }
            if (aut)
                y *= z->comp;
            z->lp[c] += (y - z->lp[c]) * tc;
            ch[c][i] = (v + (z->lp[c] - v) * p[2]) * out;
        }
        if (c == 1)
            z->at = w;
    }
    for (c = 0; c < 2; c++)
        if (!(z->lp[c] == z->lp[c]))
            memset(z, 0, sizeof *z);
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
/* FILTER: CUTOFF, RESONANCE, TYPE (LOW, BAND, HIGH, NOTCH), SLOPE (12, 24 dB an octave), DRIVE. 24 is two of the
 * state-variable filters in a row, as a four-pole Butterworth at no RESONANCE (the first held there, the second
 * taking RESONANCE). DRIVE bends the sound before the filter (tanh), at nothing untouched. The level is held as
 * RESONANCE rises: what comes out is turned down by (k / k at no resonance) ^ 1/4, k the filter's damping, which takes
 * back half the rise (in dB) of a broad sound's level through it; at full RESONANCE 6.3 dB */
typedef struct { float ic[2][2][2]; } filt_t;          /* [stage][side]: the two integrators */
static inline float svf(float *ic, float g, float k, int type, float v)
{
    const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    const float v3 = v - ic[1], v1 = a1 * ic[0] + a2 * v3, v2 = ic[1] + a2 * ic[0] + a3 * v3;
    ic[0] = 2 * v1 - ic[0], ic[1] = 2 * v2 - ic[1];
    return type == 0 ? v2 : type == 1 ? v1 : type == 2 ? v - k * v1 - v2 : v - k * v1;
}
static void filter_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    filt_t *z = state;
    float *ch[2];
    const int type = (int)(p[2] + 0.5f) < 0 ? 0 : (int)(p[2] + 0.5f) > 3 ? 3 : (int)(p[2] + 0.5f), two = p[3] > 0.5f, drv = p[4] > 0.0005f;
    const float g = tanf(PI * expmap(30, 18000, p[0]) / FD_SR), k0 = two ? 0.76536686f : 2.0f;
    const float kq = two ? k0 - (k0 - 0.06f) * p[1] : 2.0f - 1.94f * p[1], hold = powf(kq / k0, 0.25f);
    const float dg = 1.0f + 15.0f * p[4] * p[4], dn = 1.0f / sqrtf(dg);
    int i, c, st;
    (void)x;
    ch[0] = l, ch[1] = r;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < n; i++) {
            float v = ch[c][i];
            if (drv)
                v = tanhf(v * dg) * dn;
            if (two)                                    /* (the first a band at unity at its top, so the two together are one band) */
                v = type == 1 ? svf(z->ic[1][c], g, 1.84775907f, 1, v) * 1.84775907f : svf(z->ic[1][c], g, 1.84775907f, type, v);
            ch[c][i] = svf(z->ic[0][c], g, kq, type, v) * hold;
        }
        for (st = 0; st < 2; st++)
            if (!(z->ic[st][c][0] == z->ic[st][c][0]) || fabsf(z->ic[st][c][0]) > 100.0f)
                z->ic[st][c][0] = z->ic[st][c][1] = 0;
    }
}
/* COMP: THRESH, RATIO, RELEASE, GAIN, then ATTACK, KNEE, MIX, LOOK (docs/mockups/fx/NOTES.md). Both sides held back
 * together. KNEE: over that many dB about the threshold the ratio comes in by degrees (0: at once, as it always did).
 * MIX blends the sound as it came back in. LOOK hears the sound 88 frames (2.0 ms) before it lets it out, so the hold
 * is in place when a hit comes; the sound, and the dry sound MIX blends in, are 2.0 ms late while it is on */
#define LKN 96
#define LKA 88
/* KEY (id 8): THIS, T1..T8, R1, R2. With another sound for its key, the hold is worked out from the key's level and put
 * on the compressor's own sound (core/device.h, fd_fxctx's key). klev: the key's level, followed up in 2 ms and down
 * in 100 ms, for the page to mark the key's hits by (x_fx_view) */
typedef struct { float env, gain, dl[2][LKN]; int w; float klev; int lk; } comp_t;     /* lk: LOOK was on in the block before */
static void comp_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    comp_t *z = state;
    const int src = (int)(p[8] + 0.5f);
    const float *kl = src > 0 && src != x->self && x->key ? x->key(src, 0) : 0, *kr = kl ? x->key(src, 1) : 0;
    const float ka = expf(-1.0f / (0.002f * FD_SR)), kz = expf(-1.0f / (0.1f * FD_SR));
    const float thr = 0.004f * powf(250.0f, p[0]), slope = 1.0f / (p[1] < 1 ? 1 : p[1]) - 1.0f, makeup = powf(16.0f, p[3]);
    const float ams = expmap(0.1f, 100, p[4]), knee = p[5] * 24.0f, mix = p[6];
    const float att = fabsf(ams - 4) < 0.001f ? expf(-1.0f / (0.004f * FD_SR)) : expf(-1.0f / (0.001f * ams * FD_SR));     /* (4 ms: the attack it always had, to the bit) */
    const float rel = expf(-1.0f / (0.001f * expmap(20, 1000, p[2]) * FD_SR));
    const int look = p[7] > 0.5f;
    int i;
    if (look && !z->lk)                                 /* LOOK switched on: its line empty, not what it held when last on (as DRIVE's 2X) */
        memset(z->dl, 0, sizeof z->dl), z->w = 0;
    z->lk = look;
    for (i = 0; i < n; i++) {
        const float a = fabsf(kl && kr ? kl[i] : l[i]), b = fabsf(kl && kr ? kr[i] : r[i]), pk = a > b ? a : b;
        float gn = 1, gm;
        z->env = pk + (z->env - pk) * (pk > z->env ? att : rel);
        z->klev = pk + (z->klev - pk) * (pk > z->klev ? ka : kz);
        if (knee <= 0.001f) {
            if (z->env > thr)
                gn = powf(z->env / thr, slope);
        } else if (z->env > 1e-9f) {                    /* the soft knee, in dB over the threshold */
            const float o = 20.0f * log10f(z->env / thr);
            if (2 * o >= knee)
                gn = powf(10.0f, slope * o / 20.0f);
            else if (2 * o > -knee)
                gn = powf(10.0f, slope * (o + knee * 0.5f) * (o + knee * 0.5f) / (2 * knee) / 20.0f);
        }
        z->gain = gn;
        if (look) {                                     /* what goes out is what came in 88 frames ago */
            const int at = (z->w + LKN - LKA) % LKN;
            z->dl[0][z->w] = l[i], z->dl[1][z->w] = r[i];
            l[i] = z->dl[0][at], r[i] = z->dl[1][at];
            z->w = (z->w + 1) % LKN;
        }
        gm = gn * makeup;
        if (mix >= 1)
            l[i] *= gm, r[i] *= gm;
        else
            l[i] *= (1 - mix) + mix * gm, r[i] *= (1 - mix) + mix * gm;
    }
    if (!(z->env == z->env))
        z->env = 0;
    z->klev = !(z->klev == z->klev) ? 0 : z->klev > 4 ? 4 : z->klev;
}
static float comp_meter(const void *state) { return ((const comp_t *)state)->gain; }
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
/* PULSE GATE: RATE, DEPTH, WIDTH, SMOOTH, SWING, SHIFT, PATTERN: open for WIDTH of every pulse, by the clock. The
 * pulses are counted from where play began, so step k of PATTERN is pulse k, 16 + k, 32 + k ..; SWING moves every
 * second pulse later (50 % straight, 75 % half a pulse late: the first of each pair is that share of the two), SHIFT
 * all of them by up to half a pulse either way. Straight and unshifted it runs as it always did, to the bit */
static const float PER[9] = { 2.0f / 3, 1, 4.0f / 3, 2, 8.0f / 3, 3, 4, 6, 8 };    /* pulses a quarter note: 1/4D .. 1/32 (devices.c GRATES) */
/* the step of PATTERN the PULSE GATE at that place is on now, 0..15, by the clock (as gate_run counts, without its
 * SWING and SHIFT): for the Move's step buttons (core/leds.c) */
int x_gate_step(int t, int s)
{
    const int ri = (int)(P.t[t & (FD_NT - 1)].insp[s & (FD_NINS - 1)][0] + 0.5f);
    return (int)((int64_t)floor(x_beats() * PER[ri < 0 ? 0 : ri > 8 ? 8 : ri]) & 15);
}
static void gate_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    ins_t *z = state;
    const int ri = (int)(p[0] + 0.5f), pat = (int)(p[6] + 0.5f) & 0xFFFF;
    const float per = PER[ri < 0 ? 0 : ri > 8 ? 8 : ri], depth = p[1], width = 0.05f + 0.9f * p[2];
    const float co = 1.0f - expf(-1.0f / (FD_SR * (0.0003f + 0.03f * p[3] * p[3])));
    const double inc = (double)x->bpm / 60.0 / FD_SR * per;
    double ph = x->beats * per;
    int i;
    if (p[4] == 0.5f && p[5] == 0.5f) {
        const double f = floor(ph);
        int64_t k = (int64_t)f;
        ph -= f;
        for (i = 0; i < n; i++) {
            z->env += ((ph < width && ((pat >> (int)(k & 15)) & 1) ? 1.0f : 1.0f - depth) - z->env) * co;
            l[i] *= z->env, r[i] *= z->env;
            if ((ph += inc) >= 1)
                ph -= 1, k++;
        }
    } else {
        const double s2 = 2.0 * (p[4] < 0.001f ? 0.001f : p[4] > 0.999f ? 0.999f : p[4]);     /* the first of a pair's share of the two pulses */
        ph -= (double)(p[5] - 0.5f);
        for (i = 0; i < n; i++) {
            const double pos = ph + (double)i * inc, pair = floor(pos * 0.5), u = pos - 2 * pair;
            const int64_t k = (int64_t)pair * 2 + (u >= s2);
            const double f = u < s2 ? u / s2 : (u - s2) / (2 - s2);
            z->env += ((f < width && ((pat >> (int)(k & 15)) & 1) ? 1.0f : 1.0f - depth) - z->env) * co;
            l[i] *= z->env, r[i] *= z->env;
        }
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
/* The chorus (CAT CHOR retired into it after the review of the effects: docs/mockups/fx/NOTES.md). The sound goes into
 * a line a side, and VOICE copies a side are read from it, each at a delay that swings with a sine between 400 and
 * 400 + 600 DEPTH frames (9 to 23 ms); the copies of a side are a 1/VOICE of a turn apart, and the right side's run
 * behind the left's by WIDTH of half the way to the next (with one copy, WIDTH 100 % is half a turn, and 50 % a
 * quarter, where it always had them; at 100 % the right's copies fall halfway between the left's). Each is read by a
 * smooth curve through four frames (Hermite), where it was a straight line between two, which dulled the copy. The copies
 * together, over the root of their number, pass TONE (a two-pole low-pass, nothing at its top) and are added to the
 * sound: on a track by MIX, on a return alone at its level, which has the returns' law. FDBK puts their mean back
 * into the line, up to 0.85 of it. With VOICE 1, FDBK 0, TONE open and WIDTH 50 % it is the chorus it was, read
 * smoothly. Values: RATE, DEPTH, MIX (or the return's level), VOICE, FDBK, TONE, WIDTH */
static void bq_lp(float f0, float *c);
static inline float bq_tick(const float *c, float *s, float v);
static void bq_sane(float *s);
static inline float hermite(float f, float xm1, float x0, float x1, float x2)
{
    const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2 * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}
static void chorus_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    chor_t *z = state;
    const float rate = expmap(0.05f, 6, p[0]), depth = p[1] * 300.0f, cw = p[2] < 0 ? 0 : p[2] > 1 ? 1 : p[2], gain = x->wet_only ? p[2] * p[2] * 1.5625f : (cw < 0.5f ? 2 * cw : 1), dry = x->wet_only ? 0 : (cw > 0.5f ? 2 - 2 * cw : 1);     /* DRY/WET (233): the sound at full to 50, then fading out by 100; the effect rising to full by 50. Wet only: the old return law */
    const int nv = (int)(p[3] + 0.5f) < 1 ? 1 : (int)(p[3] + 0.5f) > 3 ? 3 : (int)(p[3] + 0.5f);
    const float fbg = (p[4] < 0 ? 0 : p[4] > 1 ? 1 : p[4]) * 0.85f, wofs = (p[6] < 0 ? 0 : p[6] > 1 ? 1 : p[6]) * 0.5f / (float)nv;
    const float norm = nv == 1 ? 1.0f : 1.0f / sqrtf((float)nv), tone = p[5] < 0.999f;
    float cf[5], d = 0;
    int i, c, k;
    if (tone)
        bq_lp(expmap(400, 18000, p[5]), cf);
    for (i = 0; i < n; i++) {
        const float in[2] = { l[i], r[i] };
        z->ph += rate / FD_SR;
        if (z->ph >= 1) z->ph -= 1;
        for (c = 0; c < 2; c++) {
            float y = 0;
            z->buf[c][z->w] = fbg > 0 ? in[c] + fbg * z->fb[c] : in[c];
            for (k = 0; k < nv; k++) {
                const float *b = z->buf[c];
                float rp;
                int i0;
                d = 400.0f + depth * (1 + sinf(2 * PI * (z->ph + (float)c * wofs + (float)k / (float)nv)));
                rp = (float)z->w - d + CHN, i0 = (int)rp;
                y += hermite(rp - (float)i0, b[(i0 - 1) & (CHN - 1)], b[i0 & (CHN - 1)], b[(i0 + 1) & (CHN - 1)], b[(i0 + 2) & (CHN - 1)]);
                if (i == n - 1)
                    z->at[c][k] = (d - 400.0f) / 600.0f;
            }
            y *= norm;
            if (tone)
                y = bq_tick(cf, z->lp[c], y);
            z->fb[c] = y * norm;                        /* (the copies' mean: their sum over the root, over the root again) */
            (c ? r : l)[i] = in[c] * dry + y * gain;
        }
        z->w = (z->w + 1) & (CHN - 1);
    }
    for (c = 0; c < 2; c++) {
        bq_sane(z->lp[c]);
        if (!(z->fb[c] == z->fb[c]) || fabsf(z->fb[c]) > 1e4f)
            z->fb[c] = 0;
        for (k = nv; k < 3; k++)
            z->at[c][k] = -1;                           /* (a copy not playing) */
    }
    z->nv = nv;
    (void)d;
}
static const float DL_STEPS[11] = { 0.5f, 2.0f / 3.0f, 1, 4.0f / 3.0f, 2, 3, 4, 6, 8, 16, 32 };       /* in 16th notes; a time past the line's six seconds (two bars under 80 a minute) is read at its end */
static const int COMB[NCOMB] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, AP[4] = { 556, 441, 341, 225 }, DIN[2] = { 142, 107 };
/* The delay, in time with the tempo: one side feeds the other as WIDTH opens. TIME, FEEDBACK, TONE, WIDTH, and how
 * much of the echoes */
static void delay_run(void *state, const float *f, const fd_fxctx *x, float *l, float *r, int n)
{
    delay_t *z = state;
    const int ti = (int)f[0];
    const float want = floorf(DL_STEPS[ti < 0 ? 0 : ti > 10 ? 10 : ti] * 15.0f / x->bpm * FD_SR);       /* whole frames, as it always read them */
    const float fb = f[1] * 0.95f, tc = 1.0f - expf(-2 * PI * expmap(300, 18000, f[2]) / FD_SR);
    const float w = f[3], dw = f[4] < 0 ? 0 : f[4] > 1 ? 1 : f[4], lvl = x->wet_only ? f[4] * f[4] * 1.5625f : 1.5625f * (dw < 0.5f ? 2 * dw : 1), dry = x->wet_only ? 0 : (dw > 0.5f ? 2 - 2 * dw : 1);     /* DRY/WET (233): the sound at full to 50, fading out by 100; the echoes rising to full (the old MIX 100's) by 50 */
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
        l[i] = in0 * dry + a * lvl, r[i] = in1 * dry + b * lvl;
    }
}
/* The reverb: eight combs a side into all-passes (two, or four with the denser tail, which also passes what goes in
 * through two more). SIZE, DECAY, DAMP, PREDELAY, how much of it, and in a track's chain LOCUT and MOD: LOCUT takes
 * the lows off what goes in (12 dB an octave; at 20 Hz nothing, not even the filter), MOD sways the combs' lengths
 * by up to 8 frames, slowly (0.6 Hz), each its own way round, so the tail moves. On a return the two are not there */
static void bq_hp(float f0, float *c);
static inline float bq_tick(const float *c, float *s, float v);
static void bq_sane(float *s);
static void reverb_run(void *state, const float *f, const fd_fxctx *x, float *l, float *r, int n)
{
    reverb_t *z = state;
    const float size = 0.6f + 0.9f * f[0], fb = 0.72f + 0.265f * f[1], damp = 0.05f + 0.8f * f[2];
    const int pre = 1 + (int)(f[3] * (PREN - 2)), locut = f[5] > 0.0005f;
    const float dw = f[4] < 0 ? 0 : f[4] > 1 ? 1 : f[4], lvl = (x->wet_only ? f[4] * f[4] * 1.5625f : 1.5625f * (dw < 0.5f ? 2 * dw : 1)) * 0.12f, dryg = x->wet_only ? 0 : (dw > 0.5f ? 2 - 2 * dw : 1), mod = f[6] * 8.0f;     /* DRY/WET (233), as the delay's */
    const float mw = 2 * PI * 0.6f / FD_SR, mcr = cosf(mw), msr = sinf(mw);
    float hc[5];
    int i, c, k;
    if (locut)
        bq_hp(expmap(20, 1000, f[5]), hc);
    if (z->mc == 0 && z->ms == 0)
        z->mc = 1;
    /* A comb is a ring written at one place and read its length behind. With SIZE at rest the length is whole frames
     * and this is the reverb it always was. Turned, each length goes to its new one over a fifth of a second at the
     * most and the line is read between frames on the way: the tail bends, where the lengths used to jump at once
     * and click (docs/M0-AUDIT.md 172) */
    for (i = 0; i < n; i++) {
        float in = z->pre[(z->prew - pre + PREN) % PREN];
        const float dry[2] = { l[i], r[i] };
        z->pre[z->prew] = (dry[0] + dry[1]) * 0.5f;
        z->prew = (z->prew + 1) % PREN;
        if (locut)
            in = bq_tick(hc, z->hp, in);
        if (mod > 0) {                                  /* MOD's pair turns: a cosine and a sine */
            const float a = z->mc * mcr - z->ms * msr;
            z->ms = z->ms * mcr + z->mc * msr, z->mc = a;
        }
#if RV_DENSE
        for (k = 0; k < 2; k++) {                       /* what goes in, spread before the combs: the tail is full from its start */
            float *b = z->din[k];
            const float y = b[z->dini[k]];
            b[z->dini[k]] = in + y * 0.5f;
            z->dini[k] = (z->dini[k] + 1) % DIN[k];
            in = y - in;
        }
#endif
        for (c = 0; c < 2; c++) {
            float out = 0;
            for (k = 0; k < NCOMB; k++) {
                const int to = (int)((float)(COMB[k] + c * 23) * size) < CMAX - 2 ? (int)((float)(COMB[k] + c * 23) * size) : CMAX - 2;
                const float step = (float)COMB[k] * 0.0001f;
                float *b = z->comb[c][k], y, lf = z->cl[c][k];
                int len, at;
                if (lf != (float)to)
                    lf = z->cl[c][k] = lf < 1 ? (float)to : (float)to > lf + step ? lf + step : (float)to < lf - step ? lf - step : (float)to;
                if (mod > 0) {                          /* each comb at its own place round MOD's turn (an eighth apart), the right side a quarter on */
                    static const float CS[8] = { 1, 0.70710678f, 0, -0.70710678f, -1, -0.70710678f, 0, 0.70710678f };
                    const float ca = CS[(k + 2 * c) & 7], sa = CS[(k + 2 * c + 6) & 7];     /* cos and sin of (k / 8 + c / 4) of a turn */
                    lf += mod * (1 + z->mc * ca + z->ms * sa) * 0.5f;
                    lf = lf > CMAX - 3 ? CMAX - 3 : lf;
                }
                len = (int)lf, at = (z->cw - len + CMAX) % CMAX;
                y = b[at];
                if (lf != (float)len)
                    y += (b[(at - 1 + CMAX) % CMAX] - y) * (lf - (float)len);
                z->clp[c][k] = y * (1 - damp) + z->clp[c][k] * damp;
                b[z->cw] = in + z->clp[c][k] * fb;
                out += y;
            }
            for (k = 0; k < RV_NAP; k++) {
                float *b = z->ap[c][k];
                const int len = AP[k] + c * 23;
                const float y = b[z->api[c][k]];
                b[z->api[c][k]] = out + y * 0.5f;
                z->api[c][k] = (z->api[c][k] + 1) % len;
                out = y - out;
            }
            (c ? r : l)[i] = dry[c] * dryg + out * lvl;
        }
        z->cw = (z->cw + 1) % CMAX;
    }
    if (mod > 0) {                                      /* (the pair kept on its circle) */
        const float m = 1.5f - 0.5f * (z->mc * z->mc + z->ms * z->ms);
        z->mc *= m, z->ms *= m;
    }
    bq_sane(z->hp);
}
/* REVERB, as a chain or a return holds it (docs/M0-AUDIT.md 780): MODE's rooms (core/verb.c), or CLASSIC, the one above
 * exactly as it was. The two keep different things, so between them what is heard fades out, the memory is cleared a
 * piece at a time (32 KB a stretch: no stretch pays for it all), and the other fades in: a twentieth of a second in all */
typedef struct {
    union { reverb_t old; vb_state room; } u;
    int fam, mode;                                      /* 0 a fresh one, 1 CLASSIC, 2 a room, and which */
    size_t clear;                                       /* how much of u is cleared, between the two */
    float g, wet, dry;                                  /* how much of the reverb is let through; DRY/WET's two levels as the last stretch left them */
} rvb_t;
static void rvb_run(void *state, const float *f, const fd_fxctx *x, float *l, float *r, int n)
{
    rvb_t *z = state;
    const int mode = (int)(f[RVB_MODE] + 0.5f), want = mode == RVM_CLASSIC ? 1 : 2;
    const float dw = f[RVB_WET] < 0 ? 0 : f[RVB_WET] > 1 ? 1 : f[RVB_WET], dry = x->wet_only ? 0 : dw > 0.5f ? 2 - 2 * dw : 1, wet = x->wet_only ? dw * dw : dw < 0.5f ? 2 * dw : 1;
    float a[2][MAXN], b[2][MAXN], g1;
    int i;
    if (!z->fam)
        z->fam = want, z->g = 1, z->wet = wet, z->dry = dry;
    if (z->fam == 1 && want == 1 && z->g >= 1 && !z->clear) {
        reverb_run(&z->u.old, f, x, l, r, n);
        z->wet = wet, z->dry = dry;
        return;
    }
    for (; n > MAXN; l += MAXN, r += MAXN, n -= MAXN)
        rvb_run(state, f, x, l, r, MAXN);
    g1 = z->fam != want || z->clear ? z->g - (float)n / 768 : z->g + (float)n / 768;
    g1 = g1 < 0 ? 0 : g1 > 1 ? 1 : g1;
    memcpy(a[0], l, sizeof(float) * (size_t)n), memcpy(a[1], r, sizeof(float) * (size_t)n);
    if (z->clear || (z->fam != want && z->g <= 0)) {                  /* nothing of it is heard: cleared, piece by piece, and then it is the other */
        const size_t left = sizeof z->u - z->clear, k = left < 32768 ? left : 32768;
        memset((char *)&z->u + z->clear, 0, k);
        z->clear += k;
        if (z->clear >= sizeof z->u)
            z->clear = 0, z->fam = want;
        memset(b, 0, sizeof b), g1 = 0;
    } else if (z->fam == 1) {                           /* CLASSIC on its way in or out: what it adds to the sound, by itself */
        memcpy(b[0], l, sizeof(float) * (size_t)n), memcpy(b[1], r, sizeof(float) * (size_t)n);
        reverb_run(&z->u.old, f, x, b[0], b[1], n);
        for (i = 0; i < n; i++)
            b[0][i] -= a[0][i] * dry, b[1][i] -= a[1][i] * dry;
        for (i = 0; i < n; i++) {
            const float t = (float)(i + 1) / (float)n, g = z->g + (g1 - z->g) * t, d = z->dry + (dry - z->dry) * t;
            l[i] = a[0][i] * d + b[0][i] * g, r[i] = a[1][i] * d + b[1][i] * g;
        }
        z->g = g1, z->wet = wet, z->dry = dry;
        return;
    } else {
        vb_set s = { 0, f[RVB_SIZE], f[RVB_DECAY], f[RVB_DAMP], f[RVB_PRE], f[RVB_LOCUT], f[RVB_HICUT], f[RVB_MOD], f[RVB_BASS], f[RVB_EARLY], f[RVB_DIFFUSE], f[RVB_WIDTH], f[RVB_DUCK], f[RVB_RELEASE] };
        if (want == 2)
            z->mode = mode < 0 || mode >= VB_ROOMS ? 0 : mode;      /* (on its way out to CLASSIC: the room it was) */
        s.mode = (float)z->mode;
        vb_run(&z->u.room, &s, l, r, b[0], b[1], n);
    }
    for (i = 0; i < n; i++) {
        const float t = (float)(i + 1) / (float)n, w = (z->wet + (wet - z->wet) * t) * (z->g + (g1 - z->g) * t), d = z->dry + (dry - z->dry) * t;
        l[i] = a[0][i] * d + b[0][i] * w, r[i] = a[1][i] * d + b[1][i] * w;
    }
    z->g = g1, z->wet = wet, z->dry = dry;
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

/* UTILITY: PHASE L, PHASE R, CHANNEL, WIDTH, MONO, BASS MONO, BASS FREQ, AUDITION, GAIN, BALANCE, MUTE, DC, PAN MODE,
 * DELAY. PAN MODE BAL is the balance it always had (a side turned down, the other left); PAN a constant-power pan:
 * the sides by the cosine and the sine of the knob's place, times the root of two, so the middle is as it was and a
 * sound in the middle keeps its power (left squared and right squared) wherever it is put. DELAY makes both sides
 * late by whole frames, the last thing done; at 0 nothing is */
#define UDN 4096                /* DELAY's line: 50 ms is 2205 frames */
typedef struct { float g[2], side[2][2], mid[2][2], dcx[2], dcy[2], pin, pout, pk[4], dl[2][UDN]; int on, dw; } util_t;    /* pk: the peaks in and out, a side each, since a view last looked */
static void util_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    util_t *z = state;
    const int ch = (int)(p[2] + 0.5f), bass = p[5] > 0.5f, aud = p[7] > 0.5f && bass, dc = p[11] > 0.5f;
    const float pl = p[0] > 0.5f ? -1.0f : 1.0f, pr = p[1] > 0.5f ? -1.0f : 1.0f;
    const float w = p[4] > 0.5f ? 0 : p[3] * 2.0f;
    const float db = -36.0f + p[8] * 71.0f, gain = p[10] > 0.5f || p[8] <= 0.001f ? 0 : powf(10.0f, db / 20.0f);
    const float b = p[9] * 2 - 1, th = (b + 1) * PI * 0.25f, pan = p[12] > 0.5f;
    const float tg[2] = { gain * (pan ? 1.41421356f * cosf(th) : b > 0 ? 1 - b : 1), gain * (pan ? 1.41421356f * sinf(th) : b < 0 ? 1 + b : 1) };
    const int late = (int)lroundf(p[13] * 50.0f * FD_SR / 1000.0f);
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
            z->dl[k][z->dw] = v[k];
            if (late > 0)                               /* DELAY: what went in `late` frames ago */
                v[k] = z->dl[k][(z->dw - late + UDN) & (UDN - 1)];
            if (fabsf(v[k]) > pout) pout = fabsf(v[k]);
            if (fabsf(v[k]) > z->pk[2 + k]) z->pk[2 + k] = fabsf(v[k]);
        }
        z->dw = (z->dw + 1) & (UDN - 1);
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
#define WFALL 0.99997733f       /* a peak falls by e in a second: exp(-1 / 44100) */
/* PEAK (docs/mockups/fx/NOTES.md): how much louder each side is than the input. The input's peak (its louder side) and
 * each side's out are followed, up at once and down over a second, so the reading is held long enough to read */
typedef struct { float ap[WAPN][288], lo[2][2], sh[2], g, tap[2][WTAP], pin, pout[2]; int at[WAPN], on; volatile int32_t seen; volatile uint32_t tw; } width_t;   /* tap: what leaves, kept only while its picture is asked for */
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
        const float m = (l[i] + r[i]) * 0.5f, al = fabsf(l[i]), ar = fabsf(r[i]), ain = al > ar ? al : ar;
        float s = (l[i] - r[i]) * 0.5f * w, a = m;
        z->pin = ain > z->pin * WFALL ? ain : z->pin * WFALL;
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
        z->pout[0] = fabsf(l[i]) > z->pout[0] * WFALL ? fabsf(l[i]) : z->pout[0] * WFALL;
        z->pout[1] = fabsf(r[i]) > z->pout[1] * WFALL ? fabsf(r[i]) : z->pout[1] * WFALL;
    }
    if (!(z->pin == z->pin) || !(z->pout[0] == z->pout[0]) || !(z->pout[1] == z->pout[1]))
        z->pin = z->pout[0] = z->pout[1] = 0;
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
        uint64_t armed;                                 /* 1 SHOT: the frame it was pressed at (frames kept, tap.total), from which a sweep may be caught */
        int shot;                                       /* 0 off, 1 waiting for its sweep, 2 holding it */
    } a[2];
} scope_t;
/* COMPARE PRE: beside the tap, the sound of the place before its chain (core/device.h, fd_fxctx's pre), kept in step
 * with the tap frame for frame, as far back as the largest block SPECTRUM reads */
#define PRN 16384
typedef struct { tap_t tap; float pre[2][PRN]; struct { float pw[SPN], mx[SPN], pw2[SPN], view[FD_SPECV]; uint64_t last; int key; } a[2]; } spect_t;      /* pw2: COMPARE's second trace's */
static void scope_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n) { (void)x; tap_put(&((scope_t *)state)->tap, l, r, n, p[SC_FREEZE] > 0.5f); }
static void spect_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    spect_t *z = state;
    if (p[12] > 1.5f && z->tap.seen > 0 && !(p[11] > 0.5f)) {     /* (COMPARE PRE, while the picture is asked for and not frozen: as the tap is kept) */
        const float *a = x->pre[0] && x->pre[1] ? x->pre[0] : l, *b = x->pre[0] && x->pre[1] ? x->pre[1] : r;
        uint32_t w = z->tap.w;
        int i;
        for (i = 0; i < n; i++, w++)
            z->pre[0][w & (PRN - 1)] = a[i], z->pre[1][w & (PRN - 1)] = b[i];
    }
    tap_put(&z->tap, l, r, n, p[11] > 0.5f);
}

/* EQ 8 (10.5): eight bands, or two sets of eight (L/R, M/S), each band up to four biquads (the 48 dB cuts). Bands move
 * smoothly: what they are set to is followed in 20 ms, the filters made again every 16 frames, so a band swept under a
 * held note does not zip. OVERSAMPLE runs the bands at twice the rate between two half-band filters. A flat EQ 8 (no
 * band that changes anything, OUT at 0 dB, no oversampling) passes the sound through untouched, sample for sample */
const char *const FD_E8_TYPE[E8T_N] = { "LOW CUT 12", "LOW CUT 24", "LOW CUT 48", "LOW SHELF", "BELL", "NOTCH", "HIGH SHELF", "HIGH CUT 12", "HIGH CUT 24", "HIGH CUT 48" };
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
/* one band's filters, by its type (Robert Bristow-Johnson's forms; the 48 dB cuts four Butterworth sections and the
 * 24 dB cuts two, the last one's Q scaled by Q against 0.71). 0: it changes nothing (a bell or a shelf at 0 dB) */
static int e8_make(int ty, float f, float g, float q, float sr, int adq, e8filt *o)
{
    static const float BQ[4] = { 0.50979558f, 0.60134489f, 0.89997622f, 2.5629154f }, BQ2[2] = { 0.54119610f, 1.3065630f };
    const float fl = f > sr * 0.49f ? sr * 0.49f : f < 10 ? 10 : f, w = 2 * PI * fl / sr, cs = cosf(w), sn = sinf(w), A = powf(10.0f, g / 40.0f);
    int k;
    q = q < 0.1f ? 0.1f : q > 18 ? 18 : q;
    if ((ty == E8T_BELL || ty == E8T_LSH || ty == E8T_HSH) && fabsf(g) < 0.001f)
        return o->n = 0;
    if (ty == E8T_BELL && adq)
        q *= 1.0f + fabsf(g) / 12.0f;                   /* ADAPT Q: a bell narrows as it is raised or cut */
    o->n = ty == E8T_LC48 || ty == E8T_HC48 ? 4 : ty == E8T_LC24 || ty == E8T_HC24 ? 2 : 1;
    for (k = 0; k < o->n; k++) {
        const float qq = o->n == 4 ? (k == 3 ? BQ[3] * q / 0.7071f : BQ[k]) : o->n == 2 ? (k == 1 ? BQ2[1] * q / 0.7071f : BQ2[0]) : q, al = sn / (2 * qq);
        float b0, b1, b2, a0, a1, a2;
        if (ty == E8T_LC12 || ty == E8T_LC24 || ty == E8T_LC48)
            b0 = (1 + cs) / 2, b1 = -(1 + cs), b2 = b0, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
        else if (ty == E8T_HC12 || ty == E8T_HC24 || ty == E8T_HC48)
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

/* ------------------------------------------------------------------ the four the review asked for (docs/mockups/fx/NOTES.md, New effects) */
/* GATE: a gate by level. THR, HOLD, REL, FLOOR (devices.c). The level it listens to is the louder side's, held for
 * 10 ms at its peak (so a low note's slow wave does not seem to fall under between its tops) and then let fall fast.
 * Over THR it opens, in 1 ms, so that opening does not click; under it, it stays open HOLD (counted from the sound's
 * last top over THR), then shuts in a straight line over REL down to FLOOR: at FLOOR's bottom, -INF, to silence.
 * Its meter: how far it is open, 1 open, 0 shut to FLOOR. Its picture (x_fx_view): the last two seconds in 64
 * places, each the loudest of its 31 ms on a scale of -80 dB (0) to 0 dB (1), and whether it was open for most of it */
#define LGV 64
#define LGSLOT 1378             /* frames a place of the picture: 31 ms, 64 of them two seconds */
#define LGPEAK 441              /* the level is held at its peak this long: 10 ms */
#define LGATK 44                /* frames it takes to open: 1 ms */
typedef struct { float env, g, fl, pk, lv[LGV]; int since, left, n, nopen, at, on; uint8_t op[LGV]; } lgate_t;
static void lgate_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    lgate_t *z = state;
    const float thr = powf(10.0f, (-80.0f + 80.0f * p[0]) / 20.0f);
    const int hold = (int)(p[1] * 0.5f * FD_SR) > LGPEAK ? (int)(p[1] * 0.5f * FD_SR) - LGPEAK : 0;     /* (the peak's own 10 ms are part of it) */
    const float rel = expmap(5, 2000, p[2]) * 0.001f * FD_SR, fl = p[3] <= 0.001f ? 0 : powf(10.0f, (-80.0f + 80.0f * p[3]) / 20.0f);
    const float down = (1.0f - fl) / rel, up = 1.0f / LGATK, fall = expf(-1.0f / (0.001f * FD_SR));
    int i;
    (void)x;
    if (!z->on)                                         /* a fresh one starts shut */
        z->g = fl, z->on = 1;
    for (i = 0; i < n; i++) {
        const float a = fabsf(l[i]), b = fabsf(r[i]), pk = a > b ? a : b;
        int open = 0;
        if (pk >= z->env)
            z->env = pk, z->since = 0;
        else if (++z->since > LGPEAK)
            z->env *= fall;
        if (z->env > thr)
            z->left = hold, open = 1;
        else if (z->left > 0)
            z->left--, open = 1;
        if (open)
            z->g = z->g + up > 1 ? 1 : z->g + up;
        else if (z->g < fl)                             /* (FLOOR turned up while shut: up to it, as it opens) */
            z->g = z->g + up > fl ? fl : z->g + up;
        else
            z->g = z->g - down < fl ? fl : z->g - down;
        l[i] *= z->g, r[i] *= z->g;
        if (pk > z->pk)
            z->pk = pk;
        z->nopen += open;
        if (++z->n >= LGSLOT) {                         /* a place of the picture filled */
            const float d = z->pk > 1e-4f ? (20.0f * log10f(z->pk) + 80.0f) / 80.0f : 0;
            z->lv[z->at] = d > 1 ? 1 : d, z->op[z->at] = (uint8_t)(2 * z->nopen > LGSLOT);
            z->at = (z->at + 1) % LGV, z->n = 0, z->pk = 0, z->nopen = 0;
        }
    }
    z->fl = fl;
    if (!(z->env == z->env) || !(z->g == z->g))
        z->env = 0, z->g = fl;
}
static float lgate_meter(const void *state)
{
    const lgate_t *z = state;
    const float o = z->fl >= 0.9999f ? 1 : (z->g - z->fl) / (1 - z->fl);
    return o < 0 ? 0 : o > 1 ? 1 : o;
}

/* STUTTER: a beat repeat. HOLD, LATCH, LENGTH, CHANCE, DECAY, PITCH, MIX (devices.c). The sound is kept as it comes,
 * as LOFI keeps it, and the song's grid is read from the clock, as PULSE GATE reads it (stopped, it runs on at the
 * tempo by itself). With HOLD on, at the next LENGTH of the grid the LENGTH that has just come in is caught (to the
 * frame: round(LENGTH at the tempo)) and played from that moment on, a repeat starting on every LENGTH of the grid:
 * each DECAY quieter than the one before, and read PITCH semitones higher or lower than the one before (so it plays
 * at once faster or slower; at most four octaves either way). HOLD off: the sound comes back at once. CHANCE: on
 * each LENGTH, while nothing is caught, it catches by itself at that chance, and lets go at the next quarter note
 * (at least one repeat). LATCH is the page's and the Move's (a press keeps HOLD on); the sound does not read it.
 * No clicks: going in and out of the repeats is a crossfade of 3 ms; the end of the slice is crossfaded into what
 * came just before its start, so the loop runs on as the sound itself ran into the slice; a repeat read at another
 * pitch fades in and out at its ends. What came in is kept only while nothing is caught, so the slice stays as it
 * was. Its picture (x_fx_view): the last 16 LENGTHs that came in, each its loudest on a scale of -60 dB (0) to 0 dB
 * (1), oldest first; which of them is the slice caught (-1 none; it moves back by one at each repeat, down to 0);
 * whether the repeats are playing (1) */
#define STN 65536               /* a second and a half a side: a quarter note, down to 41 beats a minute (as LOFI's) */
#define STF 128                 /* the crossfades: 3 ms */
typedef struct {
    float buf[2][STN], lv[16], spk, clv, wet, gain, rate;
    double bt, lastb;
    int64_t lastk;
    uint32_t rng;
    int w, on, play, len, start, j, nrep, at, autol, ready, tail;
} stut_t;
static inline float st_read(const float *b, int at, float f)
{
    return hermite(f, b[(at - 1) & (STN - 1)], b[at & (STN - 1)], b[(at + 1) & (STN - 1)], b[(at + 2) & (STN - 1)]);
}
static void stut_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    stut_t *z = state;
    const int hold = p[0] > 0.5f, li = (int)(p[2] + 0.5f) < 0 ? 0 : (int)(p[2] + 0.5f) > 4 ? 4 : (int)(p[2] + 0.5f);
    const double lb = 1.0 / (double)(1 << li), bpm = x->bpm > 20 ? x->bpm : 120, inc = bpm / 60.0 / FD_SR;
    const float chance = p[3], keep = 1.0f - p[4], mix = p[6];
    const int pst = (int)lroundf(p[5]);
    int len = (int)lround(lb * 60.0 / bpm * FD_SR), i, c;
    len = len < 4 * STF ? 4 * STF : len > STN - 2 * STF - 8 ? STN - 2 * STF - 8 : len;
    if (!z->rng)
        z->rng = 0x9E3779B9u;
    if (x->beats != z->lastb || !z->ready)              /* the song's clock; where it stands still, its own */
        z->bt = x->beats;
    z->lastb = x->beats;
    if (!z->ready)
        z->lastk = (int64_t)floor(z->bt / lb), z->ready = 1;
    if (z->on && hold)
        z->autol = 0;                                   /* (caught by chance, then held: it is held) */
    for (i = 0; i < n; i++) {
        const int64_t k = (int64_t)floor((z->bt + (double)i * inc) / lb);
        const float in[2] = { l[i], r[i] }, pk = fabsf(in[0]) > fabsf(in[1]) ? fabsf(in[0]) : fabsf(in[1]);
        if (k != z->lastk) {                            /* a LENGTH of the grid begins */
            const float d = z->spk > 0.001f ? (20.0f * log10f(z->spk) + 60.0f) / 60.0f : 0;
            memmove(z->lv, z->lv + 1, sizeof(float) * 15);
            z->lv[15] = d > 1 ? 1 : d, z->spk = 0;
            if (z->play && z->at > 0)
                z->at--;
            if (z->on && z->autol > 0 && --z->autol == 0)
                z->on = 0;                              /* a catch by chance: let go at the quarter note */
            else if (z->on) {                           /* the next repeat */
                const int st = z->nrep + 1 > 48 ? 48 * pst : (z->nrep + 1) * pst;
                z->nrep++, z->j = 0, z->gain *= keep;
                z->rate = powf(2.0f, (float)(st < -48 ? -48 : st > 48 ? 48 : st) / 12.0f);
            } else if (!z->play) {
                int by = 0;
                if (!hold && chance > 0) {
                    z->rng ^= z->rng << 13, z->rng ^= z->rng >> 17, z->rng ^= z->rng << 5;
                    by = (float)(z->rng >> 8) * (1.0f / 16777216.0f) < chance;
                }
                if (hold || by) {                       /* caught: the LENGTH that has just come in */
                    const int per = (int)lround(1.0 / lb), into = (int)(((k % per) + per) % per);
                    z->start = (z->w - len) & (STN - 1), z->len = len, z->j = 0, z->nrep = 0, z->gain = 1, z->rate = 1;
                    z->on = z->play = 1, z->at = 15, z->clv = z->lv[15], z->tail = 4;
                    z->autol = hold ? 0 : per <= 1 ? 1 : per - into;
                }
            }
            z->lastk = k;
        }
        if (z->on && !hold && !z->autol)
            z->on = 0;                                  /* HOLD let go: the sound comes back now */
        if (pk > z->spk)
            z->spk = pk;
        if (!z->on || z->tail > 0) {                    /* (and four frames past the slice's end, which its last frames are read beside) */
            z->buf[0][z->w] = in[0], z->buf[1][z->w] = in[1];
            z->w = (z->w + 1) & (STN - 1);
            z->tail -= z->on;
        }
        if (z->play) {
            /* left: frames to the next LENGTH of the grid, where the next repeat begins (5512 or 5513 for a 1/16 at
             * 120 a minute: the slice is the one length, the grid gives both) */
            const double pp0 = (double)z->j * z->rate, pp = pp0 >= z->len ? fmod(pp0, (double)z->len) : pp0;
            const int i0 = (int)pp;
            const float f = (float)(pp - i0);
            float g = z->gain, y[2], a = 0;
            int back = 0, left = (int)ceil(((double)(k + 1) * lb - (z->bt + (double)i * inc)) / inc - 1e-6);
            left = left < 1 ? 1 : left;                 /* (counted as the grid is found above, to the frame, where the clock falls on it exactly) */
            if (left > 1 && (int64_t)floor((z->bt + (double)(i + left - 1) * inc) / lb) > k)
                left--;
            else if ((int64_t)floor((z->bt + (double)(i + left) * inc) / lb) == k)
                left++;
            if (!pst) {                                 /* the repeat's end into what ran into the slice's start, so it ends where the next begins */
                if (left < STF)
                    a = (float)(STF - left) / STF, back = -left - i0;
            } else {
                const int e = z->j < left ? z->j : left;     /* with PITCH: each repeat fades in and out at its ends .. */
                g *= e >= STF ? 1 : (float)e / STF;
                if (pp > z->len - STF)                  /* .. and where it runs past the slice's end, into its start again */
                    a = (float)(pp - (z->len - STF)) / STF, back = -z->len;
            }
            z->wet = z->on ? (z->wet + 1.0f / STF > 1 ? 1 : z->wet + 1.0f / STF) : (z->wet - 1.0f / STF < 0 ? 0 : z->wet - 1.0f / STF);
            for (c = 0; c < 2; c++) {
                y[c] = st_read(z->buf[c], z->start + i0, f);
                if (a > 0)
                    y[c] += (st_read(z->buf[c], z->start + i0 + back, f) - y[c]) * a;
                y[c] *= g;
            }
            l[i] = in[0] + (y[0] - in[0]) * z->wet * mix, r[i] = in[1] + (y[1] - in[1]) * z->wet * mix;
            z->j++;
            if (!z->on && z->wet <= 0)
                z->play = 0;
        }
    }
    z->bt += (double)n * inc;
}

/* RESONATOR: KEYS, CHORD, TUNE, DECAY, TONE, MIX (devices.c). A comb for each note of CHORD: a line as long as one
 * period of the note, fed back into itself, so that what goes in rings at the note and its harmonics. The note: with
 * KEYS on, the track's newest note (fd_fxctx's keynote); with KEYS off, before any note, or on a kit (which gives
 * none), C3 (48); TUNE moves it either way. CHORD: ONE the note, OCTAVE and FIFTH the note and that over it, MAJOR
 * and MINOR the note with its third and fifth. DECAY: how long it rings, 50 ms to 10 s to fall by 60 dB; TONE: in the
 * loop, a three-frame smoothing that takes the highs off each time round (0 dark, 100 % bright), always exactly one
 * frame late, so the comb stays in tune (its line is one frame shorter). It cannot run away: each time round it is
 * multiplied by at most 0.9995 and the smoothing never makes anything louder. What goes in is scaled so that noise
 * rings about as loud as it came (reso_in); what rings is rounded off softly above full level. A change of note
 * slides over about 7 ms. Its picture (x_fx_view): [1] the note it follows (the played note, before TUNE; -1 none: KEYS off, no
 * note yet, a kit), [2] the note it rings at now (TUNE's included) */
#define RSN 4096
static const int8_t RSCH[5][3] = { { 0, 0, 0 }, { 0, 12, 0 }, { 0, 7, 0 }, { 0, 4, 7 }, { 0, 3, 7 } }, RSNV[5] = { 1, 2, 2, 3, 3 };
typedef struct { float dl[3][2][RSN], h[3][2][2], d[3]; int w, heard, note; } reso_t;
static inline float soft3(float v)                      /* a soft round-off above full level: tanh, near enough, and cheap */
{
    v = v > 3 ? 3 : v < -3 ? -3 : v;
    return v * (27 + v * v) / (27 + 9 * v * v);
}
/* how much of what comes in goes into a comb: noise in comes out as loud. A comb multiplied each time round by g and
 * by the smoothing's h(w) = cc + (1 - cc) cos w makes noise louder, at each frequency, by 1 / (1 - (g h(w))^2) in
 * power; this is the mean of that over the frequencies, taken at 24 places crowded towards the lowest, where it
 * peaks (w = pi u^2), and what goes in is scaled by its root. With no smoothing it is the root of 1 - g^2 */
static float reso_in(float g, float cc)
{
    float m = 0;
    int j;
    for (j = 0; j < 24; j++) {
        const float u = ((float)j + 0.5f) / 24, h = g * (cc + (1 - cc) * cosf(PI * u * u));
        m += 2 * u / 24 / (1 - h * h);
    }
    return 1.0f / sqrtf(m);
}
static void reso_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    reso_t *z = state;
    const int ch = (int)(p[1] + 0.5f) < 0 ? 0 : (int)(p[1] + 0.5f) > 4 ? 4 : (int)(p[1] + 0.5f), keys = p[0] > 0.5f && x->keynote > 0;
    const int nv = RSNV[ch], base = keys ? x->keynote - 1 : 48, tune = (int)lroundf(p[2]);
    const float t60 = 0.05f * powf(200.0f, p[3] < 0 ? 0 : p[3] > 1 ? 1 : p[3]), cc = 0.5f + 0.49f * (p[4] < 0 ? 0 : p[4] > 1 ? 1 : p[4]), ce = (1 - cc) * 0.5f;
    const float mix = p[5], norm = 1.0f / sqrtf((float)nv);
    float dt[3], g[3], k[3];
    int i, v, c;
    z->heard = keys ? base : -1, z->note = base + tune;
    for (v = 0; v < nv; v++) {
        float hz = 440.0f * powf(2.0f, (float)(base + tune + RSCH[ch][v] - 69) / 12.0f);
        hz = hz < 20 ? 20 : hz > 5000 ? 5000 : hz;
        dt[v] = FD_SR / hz - 1;                         /* (the smoothing is the other frame of the period) */
        g[v] = powf(10.0f, -3.0f * (dt[v] + 1) / (t60 * FD_SR));
        g[v] = g[v] > 0.9995f ? 0.9995f : g[v];
        k[v] = reso_in(g[v], cc);
        if (z->d[v] < 1) {                              /* a note coming into use (a CHORD lock that adds one): its line empty, not what
                                                         * it rang last time, at another length */
            z->d[v] = dt[v];
            memset(z->dl[v], 0, sizeof z->dl[v]), memset(z->h[v], 0, sizeof z->h[v]);
        }
    }
    for (i = 0; i < n; i++) {
        const float in[2] = { l[i], r[i] };
        float acc[2] = { 0, 0 };
        for (v = 0; v < nv; v++) {
            float rp, f;
            int i0;
            z->d[v] += (dt[v] - z->d[v]) * 0.003f;
            rp = (float)z->w - z->d[v] + RSN, i0 = (int)rp, f = rp - (float)i0;
            for (c = 0; c < 2; c++) {
                float *b = z->dl[v][c], *h = z->h[v][c];
                const float y = hermite(f, b[(i0 - 1) & (RSN - 1)], b[i0 & (RSN - 1)], b[(i0 + 1) & (RSN - 1)], b[(i0 + 2) & (RSN - 1)]);
                const float o = cc * h[0] + ce * (y + h[1]);
                h[1] = h[0], h[0] = y;
                b[z->w] = in[c] * k[v] + g[v] * o;
                acc[c] += o;
            }
        }
        z->w = (z->w + 1) & (RSN - 1);
        for (c = 0; c < 2; c++) {
            const float y = soft3(acc[c] * norm);
            (c ? r : l)[i] = x->wet_only ? y * mix : in[c] + (y - in[c]) * mix;
        }
    }
    for (v = 0; v < 3; v++) {
        if (v >= nv)
            z->d[v] = 0;                                /* (a note not ringing: its line starts in tune when it next does) */
        for (c = 0; c < 2; c++)
            if (!(z->h[v][c][0] == z->h[v][c][0]) || fabsf(z->h[v][c][0]) > 1e3f)
                memset(z->dl[v][c], 0, sizeof z->dl[v][c]), z->h[v][c][0] = z->h[v][c][1] = 0;
    }
}

/* PITCH: FOR, PITCH, FINE, FDBK, TONE, MIX (devices.c). Two readers go along a line of what came in, each at the
 * moved pitch's speed, half a window apart in their sweep; as one comes to the end of its sweep it fades out and
 * starts again at the other end, while the other, at its middle, is heard whole (two raised-cosine windows, which add
 * to one). Where a reader starts again it is put where the sound is most like what the other is reading (the best
 * match of the two over the last few milliseconds, as far as a few milliseconds further back): the two then add in
 * step, so a held note neither beats nor drifts off its pitch (without it a 440 Hz sine an octave up came out at
 * 890 Hz). FOR is the window: DRUMS 768 frames (17 ms; a match up to 128 frames back), so a hit is not smeared far;
 * TONES 2940 (67 ms; up to 480 back), smooth for a held chord. What comes out is late by a few frames up to the
 * window and its match together, half that on the average. TONE: a low-pass on the moved sound, 300 Hz to 18 kHz,
 * at 100 % none. FDBK puts the moved sound back into the line, up to 0.9 of it, rounded off softly, so it climbs or
 * falls in a spiral and never runs away. Elasticat's own pitch shifter (third_party/elasticat/ec_warp3.c, after
 * SuperCollider's PitchShift) is four triangular grains on its track's own line, put down by chance, made for its
 * warps; this is the same kind of thing, with two smooth windows and the match, and alone */
#define PSN 8192
#define PSTAB 1024
static const int PSWIN[2] = { 768, 2940 }, PSFIT[2] = { 128, 480 }, PSLEN[2] = { 128, 384 };     /* the window; how far back a match may go; how long a stretch it matches */
typedef struct { float dl[2][PSN], lp[2][2], ph, off[2]; int w; } pshift_t;
static float PSW[PSTAB + 1];                            /* the window, 0.5 - 0.5 cos(2 pi u), at PSTAB places and one over */
static void ps_make(void)
{
    int i;
    if (PSW[PSTAB / 2] > 0.5f)
        return;
    for (i = 0; i <= PSTAB; i++)
        PSW[i] = 0.5f - 0.5f * cosf(2 * PI * (float)i / PSTAB);
}
/* how much more than `base` frames back a reader starting again should read (0..fit), so that what it reads is most
 * like what the other reader, `other` frames back, is reading: the two sides together, over the last `len` frames,
 * their likeness over the root of the new one's strength. Coarse (every eighth place, every eighth frame), then finer
 * about the best (every second), then to the frame: about 13 thousand multiplications in all, once a sweep */
static inline float ps_at(const pshift_t *z, int back) { const int k = (z->w - back) & (PSN - 1); return z->dl[0][k] + z->dl[1][k]; }
static int ps_fit(const pshift_t *z, int base, int other, int fit, int len)
{
    static const int STEP[3] = { 8, 2, 1 }, REACH[3] = { 0, 8, 2 };
    float best = -1e30f;
    int pass, o, m, at = 0;
    for (pass = 0; pass < 3; pass++) {
        const int st = STEP[pass], lo = pass ? at - REACH[pass] : 0, hi = pass ? at + REACH[pass] : fit;
        best = -1e30f;
        for (o = lo < 0 ? 0 : lo; o <= (hi > fit ? fit : hi); o += st) {
            float dot = 0, en = 1e-9f;
            for (m = 0; m < len; m += st) {
                const float a = ps_at(z, base + o + m), b = ps_at(z, other + m);
                dot += a * b, en += a * a;
            }
            dot /= sqrtf(en);
            if (dot > best)
                best = dot, at = o;
        }
    }
    return at;
}
static void pshift_run(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    pshift_t *z = state;
    const int kind = p[0] > 0.5f, win = PSWIN[kind], tone = p[4] < 0.999f;
    const float ratio = powf(2.0f, ((float)lroundf(p[1]) + (float)lroundf(p[2]) * 0.01f) / 12.0f), dph = (1 - ratio) / (float)win;
    const float fbg = (p[3] < 0 ? 0 : p[3] > 1 ? 1 : p[3]) * 0.9f, mix = p[5];
    float cf[5];
    int i, c;
    ps_make();
    if (tone)
        bq_lp(expmap(300, 18000, p[4]), cf);
    for (i = 0; i < n; i++) {
        const float was = z->ph;
        float ph = was + dph, pb, u, wa, d[2];
        int k;
        ph = ph >= 1 ? ph - 1 : ph < 0 ? ph + 1 : ph;
        z->ph = ph, pb = ph + 0.5f >= 1 ? ph - 0.5f : ph + 0.5f;
        /* a reader starting again (its window at nothing): put where it matches the other. A wraps where ph does, B
         * where ph passes a half */
        for (k = 0; k < 2; k++) {
            const float a0 = k ? (was + 0.5f >= 1 ? was - 0.5f : was + 0.5f) : was, a1 = k ? pb : ph;
            if (dph != 0 && (dph < 0 ? a1 > a0 : a1 < a0)) {
                const float other = 3 + (float)win * (k ? ph : pb) + z->off[k ^ 1];
                z->off[k] = (float)ps_fit(z, 3 + (int)((float)win * a1), (int)other, PSFIT[kind], PSLEN[kind]);
            }
        }
        u = ph * PSTAB;
        {
            const int t = (int)u < PSTAB ? (int)u : PSTAB - 1;
            wa = PSW[t] + (PSW[t + 1] - PSW[t]) * (u - (float)t);
        }
        d[0] = 3 + (float)win * ph + z->off[0], d[1] = 3 + (float)win * pb + z->off[1];
        for (c = 0; c < 2; c++) {
            const float *b = z->dl[c], in = (c ? r : l)[i];
            const float ra = (float)z->w - d[0] + PSN, rb = (float)z->w - d[1] + PSN;
            const int ia = (int)ra, ib = (int)rb;
            float y = wa * hermite(ra - (float)ia, b[(ia - 1) & (PSN - 1)], b[ia & (PSN - 1)], b[(ia + 1) & (PSN - 1)], b[(ia + 2) & (PSN - 1)])
                + (1 - wa) * hermite(rb - (float)ib, b[(ib - 1) & (PSN - 1)], b[ib & (PSN - 1)], b[(ib + 1) & (PSN - 1)], b[(ib + 2) & (PSN - 1)]);
            if (tone)
                y = bq_tick(cf, z->lp[c], y);
            z->dl[c][z->w] = fbg > 0 ? in + fbg * soft3(y) : in;
            (c ? r : l)[i] = x->wet_only ? y * mix : in + (y - in) * mix;
        }
        z->w = (z->w + 1) & (PSN - 1);
    }
    for (c = 0; c < 2; c++)
        bq_sane(z->lp[c]);
    if (!(z->ph == z->ph))
        z->ph = 0;
}

static const fd_fxclass C_DRIVE = { DT_DRIVE, sizeof(drive_t), drive_run, 0 }, C_CRUSH = { DT_CRUSH, sizeof(ins_t), crush_run, 0 };
static const fd_fxclass C_FILTER = { DT_FILTER, sizeof(filt_t), filter_run, 0 }, C_COMP = { DT_COMP, sizeof(comp_t), comp_run, comp_meter };
static const fd_fxclass C_EQ = { DT_EQ, sizeof(ins_t), eq_run, 0 }, C_TREM = { DT_TREM, sizeof(ins_t), trem_run, 0 };
static const fd_fxclass C_GATE = { DT_GATE, sizeof(ins_t), gate_run, gate_meter }, C_LOFI = { DT_LOFI, sizeof(lofi_t), lofi_run, lofi_meter };
/* the three large ones: each is one kind of effect whether it sits in a track's chain or on a return */
static const fd_fxclass C_CHORUS = { DT_CHORUS, sizeof(chor_t), chorus_run, 0 }, C_DELAY = { DT_DELAY, sizeof(delay_t), delay_run, 0 };
static const fd_fxclass C_REVERB = { DT_REVERB, sizeof(rvb_t), rvb_run, 0 };
static const fd_fxclass C_UTIL = { DT_UTIL, sizeof(util_t), util_run, util_meter }, C_WIDTH = { DT_WIDTH, sizeof(width_t), width_run, 0 };
static const fd_fxclass C_SCOPE = { DT_SCOPE, sizeof(scope_t), scope_run, 0 }, C_SPECT = { DT_SPECTRUM, sizeof(spect_t), spect_run, 0 };
static const fd_fxclass C_EQ8 = { DT_EQ8, sizeof(eq8_t), eq8_run, 0 };
static const fd_fxclass C_LGATE = { DT_LGATE, sizeof(lgate_t), lgate_run, lgate_meter }, C_STUT = { DT_STUTTER, sizeof(stut_t), stut_run, 0 };
static const fd_fxclass C_RESON = { DT_RESON, sizeof(reso_t), reso_run, 0 }, C_PSHIFT = { DT_PITCH, sizeof(pshift_t), pshift_run, 0 };
static const fd_fxclass *const BY_INS[IN_N] = { 0, &C_DRIVE, &C_CRUSH, &C_FILTER, &C_COMP, &C_EQ, &C_TREM, &C_CHORUS, &C_GATE, &C_DELAY, &C_REVERB, &C_LOFI,
    &ECF_CLASS[0], &ECF_CLASS[1], &ECF_CLASS[2], &ECF_CLASS[3], &ECF_CLASS[4], &ECF_CLASS[5], &ECF_CLASS[6], &ECF_CLASS[7], &ECF_CLASS[8], &ECF_CLASS[9], &ECF_CLASS[10], &ECF_CLASS[11], &ECF_CLASS[12], &ECF_CLASS[13], &ECF_CLASS[14], &ECF_CLASS[15], &ECF_CLASS[16],
    &C_UTIL, &C_WIDTH, &C_SCOPE, &C_SPECT, &C_EQ8, &C_LGATE, &C_STUT, &C_RESON, &C_PSHIFT };
/* the engine's own kind of effect, as a chain holds it: for the checks, which run one alone (tools/basicstest.c) */
const fd_fxclass *fx_class(int kind) { return kind > 0 && kind < IN_N ? BY_INS[kind] : 0; }
int x_wet_full(int kind) { return kind > 0 && kind < IN_N && BY_INS[kind] >= &ECF_CLASS[0] && BY_INS[kind] <= &ECF_CLASS[16]; }     /* an Elasticat effect: on a return it played at full MIX (233) */
static const fd_fxclass *const BY_RET[3] = { &C_DELAY, &C_REVERB, &C_CHORUS };
static const int RET_BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE };       /* where each kind's values begin in the returns' row */

/* ------------------------------------------------------------------ whose state is where */
#define NPLACE (FD_NT * FD_NINS + 2 + 10)               /* every place an effect can sit: the tracks' chains, the two returns' first places, and the strips' others (227) */
#define SMALL 1024                                      /* a state this size or less is kept here, one for every place (DRIVE's and COMP's since the review of the effects) */
#define NSPARE 4
typedef struct { uint32_t id; const fd_fxclass *cls; void *st; } fx_at;
static fx_at INST[NPLACE];                              /* the devices that have state: id 0 is a free row */
static fx_at PLI[FD_NT][FD_NINS], PLR[2], PLX[3][FD_NINS];     /* PLX: the strips' further places (docs/M0-AUDIT.md 227) */               /* the plan: what the thread that makes the sound reads */
typedef union { uint8_t b[SMALL]; double align; } slab_t;
static slab_t SLAB[NPLACE];
static uint8_t g_slab[NPLACE];
static int g_waiting;
_Static_assert(sizeof(ins_t) <= SMALL && sizeof(drive_t) <= SMALL && sizeof(comp_t) <= SMALL && sizeof(filt_t) <= SMALL && sizeof(lgate_t) <= SMALL, "a small effect's state does not fit its place");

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
    for (s = 0; s < 12; s++)                            /* the strips' further places: a return's second to fourth, the master's four */
        changed |= place(&PLX[s / 4][s % 4], P.xk[s / 4][s % 4] ? P.xid[s / 4][s % 4] : 0, !P.xk[s / 4][s % 4] ? 0 : P.xk[s / 4][s % 4] < IN_N ? BY_INS[P.xk[s / 4][s % 4]] : r_fxclass(P.xk[s / 4][s % 4]));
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
        for (s = 0; s < 12; s++)
            used |= PLX[s / 4][s % 4].id == INST[i].id;
        if (!used) {
            state_drop(&INST[i]);
            INST[i].id = 0, INST[i].cls = 0, INST[i].st = 0;
        }
    }
}
/* Large states made ready (pool.c). Called by any thread but the one that makes the sound. */
void el_serve(void);
void wv_serve(void);
void rx_serve(void);
void x_provide(void) { pool_provide(); el_serve(); wv_serve(); rx_serve(); }
/* Where one thread does everything (the page's engine, the checks, a host before its sound starts): every device is
 * given its state now, so the next stretch of sound has them all. */
void x_settle(void)
{
    int i;
    for (i = 0; i < NPLACE + FD_NT + 2; i++) {
        plan();
        if (!(g_waiting | d_plan() | z_plan()))
            break;
        pool_provide();
    }
    pool_provide();
}

/* values held by locks: which of an effect's values (a bit each) and what they are held at */
static float LKV[FD_NT][FD_NINS][FD_INSP];
static uint32_t LKM[FD_NT][FD_NINS];
static uint16_t SCNX[FD_PT_STRIP(3)][FD_NINS];        /* (a strip's SCOPE too, at FD_PT_STRIP: 234) */                   /* how often a lock has brought a SCOPE's SHAPE to NEXT (FEVER DREAM's scene, docs/M0-AUDIT.md 166) */
static float g_bus[2][2][MAXN];                         /* return A's and return B's */
/* The keys (DUCK's and COMP's KEY, docs/mockups/fx/NOTES.md): each track's sound after its chain and before its
 * fader, put here as it is played (x_key_put), and each return's after its effect (x_mix). The tracks are played in
 * an order (core/dsp.c: one that feeds another first); a key from a track already played in this stretch is this
 * stretch's, one from a track played after it, or from a return, is read KLATE frames (1.5 ms) back, always the same
 * way back so that it runs on without a seam whatever the stretches' lengths. A place keyed to itself listens to its
 * own sound (THIS), so no key is ever waited for. Each key is a ring of KR frames written twice over (at i and i +
 * KR), so that any KLATE + MAXN of them lie in one piece. KAT: the frame (counted from the start) the next stretch
 * begins at; KW: up to where each key is written. PREB: each place's sound before its chain (SPECTRUM's COMPARE PRE).
 * Only the thread that makes the sound reads or writes them */
#define KR 256
#define KLATE 64
_Static_assert(KLATE >= MAXN && KR >= KLATE + MAXN, "a key read late lies in its ring");
static float KEYB[FD_NT + 2][2][2 * KR], PREB[FD_NT + 2][2][MAXN];
static uint64_t KW[FD_NT + 2], g_kat = KR, g_kn;
static const float *key_of(int which, int ch)
{
    uint64_t from;
    if (which < 1 || which > FD_NT + 2 || ch < 0 || ch > 1)
        return 0;
    from = KW[which - 1] >= g_kat + g_kn ? g_kat : g_kat - KLATE;     /* this stretch's, or KLATE back */
    return KEYB[which - 1][ch] + (from & (KR - 1));
}
static void key_write(int k, const float *l, const float *r, int n)
{
    const int at = (int)(g_kat & (KR - 1));
    int i;
    for (i = 0; i < n; i++) {
        const int j = (at + i) & (KR - 1);
        KEYB[k][0][j] = KEYB[k][0][j + KR] = l ? l[i] : 0, KEYB[k][1][j] = KEYB[k][1][j + KR] = r ? r[i] : 0;
    }
    KW[k] = g_kat + (uint64_t)n;
}
/* a track's sound of this very stretch, for an instrument that listens to it (BAD RECEPTION, docs/M0-AUDIT.md 808): it was played before (core/dsp.c, order_make). 0: it was not */
const float *x_key_at(int t, int side)
{
    return t >= 0 && t < FD_NT && KW[t] >= g_kat + g_kn ? key_of(t + 1, side) : 0;
}
void x_key_put(int t, const float *l, const float *r, int n)
{
    if (t >= 0 && t < FD_NT && n <= MAXN)
        key_write(t, l, r, n);
}
void x_pre_put(int t, const float *l, const float *r, int n, int add)
{
    int i;
    if (t < 0 || t >= FD_NT || n > MAXN)
        return;
    if (!add)
        memcpy(PREB[t][0], l, sizeof(float) * (size_t)n), memcpy(PREB[t][1], r, sizeof(float) * (size_t)n);
    else
        for (i = 0; i < n; i++)
            PREB[t][0][i] += l[i], PREB[t][1][i] += r[i];
}
static float g_env, g_gain = 1;
static double g_beats;                                  /* the clock at this stretch's start, in quarter notes */
_Static_assert(FD_INSP >= FD_NVAL && FD_INSP <= 32, "a place holds as many values as a device may have, and a lock's bit each");

void x_init(void)
{
    int i;
    for (i = 0; i < NPLACE; i++)                        /* not on the thread that makes the sound: the large ones are simply freed */
        if (INST[i].id && large(INST[i].cls))
            free(INST[i].st);
    memset(INST, 0, sizeof INST), memset(PLI, 0, sizeof PLI), memset(PLR, 0, sizeof PLR);
    memset(SLAB, 0, sizeof SLAB), memset(g_slab, 0, sizeof g_slab);
    memset(LKM, 0, sizeof LKM);
    memset(KEYB, 0, sizeof KEYB), memset(PREB, 0, sizeof PREB), memset(KW, 0, sizeof KW), g_kat = KR, g_kn = 0;
    g_env = 0;
    pool_of(sizeof(delay_t)), pool_of(sizeof(rvb_t)), pool_of(sizeof(chor_t)), pool_of(sizeof(lofi_t)), pool_of(ECF_CLASS[0].state_size), pool_of(sizeof(util_t));
    pool_of(sizeof(stut_t)), pool_of(sizeof(reso_t)), pool_of(sizeof(pshift_t));     /* (the new four's large ones: GATE's is small) */
    pool_provide();
}

float x_gain(void) { return g_gain; }
int x_waiting(void) { return g_waiting | z_waiting(); }              /* 1: some effect's state has not come yet, and it lets the sound pass meanwhile */
int x_states(void)                                      /* how many effects hold state now */
{
    int i, n = 0;
    for (i = 0; i < NPLACE; i++)
        n += INST[i].id != 0;
    return n + z_states();                              /* (and MIDI effects from outside: 806) */
}
void x_clock(double beats) { g_beats = beats; }
double x_beats(void) { return g_beats; }
/* what the lanes that play by themselves hold (core.h, LANE_*): on an effect a bit beside the last trig's, the value
 * in the same place (a value is one lane's or the trigs', never both); and what is held on the track's mixer, by
 * the last trig (MKM) or by a lane (MLM) */
static uint32_t LNM[FD_NT][FD_NINS];
static uint8_t MKM[FD_NT], MLM[FD_NT], MAM[FD_NT];      /* (MAM: where its lanes on the timeline have it, as a fader moved: what is mapped adds to that, and the other two are over it) */
static float MXV[FD_NT][8], MAV[FD_NT][8];
static uint32_t TLM[FD_NT][FD_NINS];
static uint8_t BKH[FD_NT], BLH[FD_NT];                  /* the pitch wheel, held by a step's lock and by the lane BEND (796) */
static float BKV[FD_NT], BLV[FD_NT];
static int8_t BWH[FD_NT];                               /* .. or, this stretch, by what a bend being recorded goes back to: 0 no bend is, 1 nothing holds it, 2 a place */
static float BWV[FD_NT];
int x_bend_held(int t, float *v)
{
    t &= FD_NT - 1;
    *v = BWH[t] ? BWV[t] : BKH[t] ? BKV[t] : BLV[t];
    return BWH[t] ? BWH[t] == 2 : BKH[t] || BLH[t];
}
void x_bend_lane(int t, int held, float v)              /* while a bend is recorded: the lane as it was before it, which a hand let go goes back to (796) */
{
    t &= FD_NT - 1;
    BWH[t] = (int8_t)(held < 0 ? 0 : held ? 2 : 1), BWV[t] = v;
}
void x_insert_reset(int t) { memset(LKM[t], 0, sizeof LKM[t]), memset(LNM[t], 0, sizeof LNM[t]), memset(TLM[t], 0, sizeof TLM[t]); }       /* after the chain is changed: no step's hold is left on a place that now holds another effect */
void x_lock_clear(int t) { memset(LKM[t], 0, sizeof LKM[t]), MKM[t] = 0, BKH[t] = 0; }
/* what the timeline's lanes hold on a track's effects (516): a layer of its own, under a step's lock and a clip's own lane (TLM above) */
static float TLV[FD_NT][FD_NINS][FD_INSP], XHV[FD_NT][FD_NINS][FD_INSP];
static float LNV[FD_NT][FD_NINS][FD_INSP];              /* what a clip's own lanes hold on the effects (LNM), apart from a step's locks (LKV): 519 */
void x_tlanes(int t, const fd_lock *k, int n)
{
    const fd_track *tr = &P.t[t &= FD_NT - 1];
    int i, s;
    memset(TLM[t], 0, sizeof TLM[t]);
    for (i = 0; i < n; i++, k++)
        for (s = 0; s < FD_NINS && k->param < FD_INSP; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst)
                TLM[t][s] |= 1u << k->param, TLV[t][s][k->param] = k->v;
}
int x_lock_over(int t, int slot) { return (int)(LKM[t & (FD_NT - 1)][slot & (FD_NINS - 1)] | LNM[t & (FD_NT - 1)][slot & (FD_NINS - 1)]); }
int x_lock_held(int t, int slot, const float **v)
{
    uint32_t lk, ln, tm;
    int i;
    t &= FD_NT - 1, slot &= FD_NINS - 1;
    lk = LKM[t][slot], ln = LNM[t][slot] & ~lk, tm = TLM[t][slot] & ~lk & ~ln;
    if (!ln && !tm) {
        *v = LKV[t][slot];
        return (int)lk;
    }
    for (i = 0; i < FD_INSP; i++)                       /* a step's lock, then a clip's own lane, then the timeline's (answer 9: 516, 519) */
        XHV[t][slot][i] = (ln >> i & 1u) ? LNV[t][slot][i] : (tm >> i & 1u) ? TLV[t][slot][i] : LKV[t][slot][i];
    *v = XHV[t][slot];
    return (int)(lk | ln | tm);
}
void x_mix_arr(int t, int mask, const float *v)
{
    MAM[t &= FD_NT - 1] = (uint8_t)mask;
    if (mask)
        memcpy(MAV[t], v, sizeof(float) * (MX_LMUTE + 1));
}
int x_mix_tl(int t, const float **v)
{
    *v = MAV[t &= FD_NT - 1];
    return MAM[t];
}
int x_mix_held(int t, const float **v)
{
    *v = MXV[t &= FD_NT - 1];
    return MKM[t] | MLM[t];
}
void x_lanes(int t, const fd_lock *k, const uint8_t *rel, int n)
{
    const fd_track *tr = &P.t[t &= FD_NT - 1];
    int i, s, nx_was = 0;
    for (s = 0; s < FD_NINS; s++)
        nx_was |= (tr->ins[s] == IN_SCOPE && ((LNM[t][s] >> SC_SHAPE) & 1u) && (int)lroundf(LNV[t][s][SC_SHAPE]) == 1) << s;
    memset(LNM[t], 0, sizeof LNM[t]), MLM[t] = 0, BLH[t] = 0;
    for (i = 0; i < n; i++, k++) {
        if (rel[i])
            continue;
        if (k->inst == tr->id_mix && k->param == MX_BEND) {
            BLH[t] = 1, BLV[t] = k->v;
            continue;
        }
        if (k->inst == tr->id_mix && k->param < MX_LMUTE) {     /* (a mute is no lock: one left in a clip plays nothing, 265) */
            MLM[t] |= (uint8_t)(1u << k->param), MXV[t][k->param] = k->v;
            continue;
        }
        for (s = 0; s < FD_NINS && k->param < FD_INSP; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst)
                LNM[t][s] |= 1u << k->param, LNV[t][s][k->param] = k->v;     /* (its own values, apart from a step's locks: 519) */
    }
    for (s = 0; s < FD_NINS; s++) {                     /* a lane has brought a SCOPE's SHAPE to NEXT: counted once, as it comes */
        const int is = tr->ins[s] == IN_SCOPE && ((LNM[t][s] >> SC_SHAPE) & 1u) && (int)lroundf(LNV[t][s][SC_SHAPE]) == 1;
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
    memset(LKM[t], 0, sizeof LKM[t]), MKM[t] = 0, BKH[t] = 0;
    for (i = 0; i < en; i++) {
        const fd_lock *k = &ek[i];
        if (k->inst == tr->id_mix && k->param == MX_BEND) {
            BKH[t] = 1, BKV[t] = k->v;
            continue;
        }
        if (k->inst == tr->id_mix && k->param < MX_LMUTE) {     /* a lock on its mixer: level, pan, a send (a mute is no lock: 265) */
            MKM[t] |= (uint8_t)(1u << k->param), MXV[t][k->param] = k->v;
            continue;
        }
        if (k->param >= FD_INSP)
            continue;
        for (s = 0; s < FD_NINS; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst) {
                LKM[t][s] |= 1u << k->param, LKV[t][s][k->param] = k->v;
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
void x_scope_next(int t, int s) { if (((t >= 0 && t < FD_NT) || (t >= FD_PT_STRIP(0) && t <= FD_PT_STRIP(2))) && s >= 0 && s < FD_NINS) SCNX[t][s]++; }
static const float *sl_vals(int s, int pl, const float *base, float *tmp);
const float *x_ins_now(int t, int s)
{
    static float NOWV[FD_NT][FD_NINS][FD_INSP], NOWS[3][FD_NINS][FD_INSP];
    float *o;
    uint32_t m;
    int i;
    if (t >= FD_PT_STRIP(0) && t <= FD_PT_STRIP(2)) {   /* a strip's place: its values, its step's locks over them (232) */
        const int st = t - FD_PT_STRIP(0);
        s &= FD_NINS - 1;
        return sl_vals(st, s, m_sx_vals(&P, st, s), NOWS[st][s]);
    }
    t &= FD_NT - 1, s &= FD_NINS - 1;
    {
        const float *hv;
        o = NOWV[t][s], m = (uint32_t)x_lock_held(t, s, &hv);     /* (a step's lock, a clip's lane, the timeline's: 519) */
        for (i = 0; i < FD_INSP; i++)
            o[i] = (m >> i) & 1u ? hv[i] : P.t[t].insp[s][i];
    }
    return o;
}
/* a place, for its picture: a track's (t 0..7), a return's first (FD_NT, FD_NT + 1), or a strip's (FD_PT_STRIP(0..2),
 * s its place: docs/M0-AUDIT.md 232), with its values as they play now and its data beside them */
static const fx_at *pic_at(int t, int s, const float **p, const int16_t **b)
{
    if (s < 0 || s >= FD_NINS)
        return 0;
    if (t >= 0 && t < FD_NT) {
        if (p) *p = x_ins_now(t, s);                    /* (a picture follows its effect's locks: 166) */
        if (b) *b = P.t[t].iblob[s];
        return &PLI[t][s];
    }
    if (t == FD_NT || t == FD_NT + 1) {
        if (p) *p = P.retp[t - FD_NT];
        if (b) *b = P.xblob[t - FD_NT][0];
        return &PLR[t - FD_NT];
    }
    if (t >= FD_PT_STRIP(0) && t <= FD_PT_STRIP(2)) {
        const int st = t - FD_PT_STRIP(0);
        if (p) *p = x_ins_now(t, s);
        if (b) *b = P.xblob[st][s];
        return st < 2 && s == 0 ? &PLR[st] : &PLX[st][s];
    }
    return 0;
}
static void *tap_at(int t, int s, const fd_fxclass *c, const float **p)
{
    const fx_at *q = pic_at(t, s, p, 0);
    return q && q->cls == c && q->st ? q->st : 0;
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
    int len, ch, trig, mode, sync, i, c, found;
    uint32_t w, from;
    if (!z)
        return 0;
    k = &z->tap, v = z->a[VA].view;
    k->seen = FD_SR * 2;                                /* keep recording for two seconds more */
    if (p[SC_ONESHOT] < 0.5f)
        z->a[VA].shot = 0;
    else if (!z->a[VA].shot)                            /* 1 SHOT pressed: a sweep that begins from now on is caught */
        z->a[VA].shot = 1, z->a[VA].armed = k->total;
    if (z->a[VA].shot == 2)                             /* .. and held, until it is pressed again */
        return v;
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
    found = trig == 0;
    if (trig == 1 || trig == 2) {                       /* the newest crossing of LEVEL that leaves a whole picture after it */
        const float lv = p[SC_LEVEL] <= 0.001f ? 0 : powf(10.0f, (-60.0f + p[SC_LEVEL] * 60.0f) / 20.0f), sg = trig == 1 ? 1.0f : -1.0f;
        const int back = len < FD_SR / 2 ? FD_SR / 2 : len;
        for (i = 1; i < back && (uint32_t)(len + i + 1) < TAPN; i++) {
            const uint32_t at = w - (uint32_t)len - (uint32_t)i;
            if (sg * (tap_ch(k, ch, at - 1) - lv) < 0 && sg * (tap_ch(k, ch, at) - lv) >= 0) {
                from = at, found = 1;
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
            from = w - (uint32_t)ago, found = 1;
        else if (ago + per < TAPN - 1 && (uint64_t)(ago + per) <= k->total)
            from = w - (uint32_t)(ago + (int)per), found = 1;
    } else if (trig == 3 && t < FD_NT) {                /* the track's newest note: the picture starts there, and stands still while it is held */
        const uint64_t nf = d_note_frame(t), clk = k->clk;
        if (nf && nf <= clk && clk - nf < TAPN - 1) {
            const int ago = (int)(clk - nf);
            from = w - (uint32_t)ago, found = 1;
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
    /* 1 SHOT: a whole sweep that began at or after the press is the one caught. (How far back it began: w - from frames) */
    if (z->a[VA].shot == 1 && found && v[3] >= 1 && k->total >= (uint64_t)(uint32_t)(w - from) && k->total - (uint64_t)(uint32_t)(w - from) >= z->a[VA].armed)
        z->a[VA].shot = 2;
    return v;
}

/* SPECTRUM: BLOCK, CHANNEL, REFRESH, AVERAGE, GRAPH, MAX, SCALE, RANGE, (8 and 9 unused), SLOPE, FREEZE, COMPARE. What
 * comes back: [0] npts, [1] the top and [2] the bottom of the picture (dB), [3] the loudest place's frequency and [4]
 * its level, [5] how many second traces follow (0, or 1 with COMPARE L R or PRE); then npts frequencies (Hz, where each
 * place is), npts levels (dB, averaged and sloped), npts held peaks, and with COMPARE L R or PRE npts more: the second
 * trace, at [6 + 3 npts], averaged and sloped as the first. L R: the right side's levels, the first then the left
 * side, whatever CHANNEL says. PRE: the levels of the place's sound before its chain (a track's: what its instrument,
 * its inputs and its pads make, before any effect; a return's: what is sent to it), on CHANNEL as the first is; the
 * first stays the sound at SPECTRUM's place. The top, the loudest place and the held peaks are the first's */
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
fd_artfine_t fd_artfine;                /* (core.h) */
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
            for (i = fd_artfine.wv > 0 ? fd_artfine.c0 : 0; i < (fd_artfine.wv > 0 && fd_artfine.c1 < W ? fd_artfine.c1 : W); i++) {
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
            for (i = fd_artfine.wv > 0 ? fd_artfine.c0 : 0; i < (fd_artfine.wv > 0 && fd_artfine.c1 < W ? fd_artfine.c1 : W); i++) {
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
        v[SC_FNEXT] = t < FD_NT || (t >= FD_PT_STRIP(0) && t <= FD_PT_STRIP(2)) ? (float)SCNX[t][s & (FD_NINS - 1)] : 0, v[19] = 0;       /* (how often a lock has said NEXT) */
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
static float pre_ch(const float (*b)[PRN], int ch, uint32_t i)     /* the same, from COMPARE PRE's sound */
{
    const float x = b[0][i & (PRN - 1)], y = b[1][i & (PRN - 1)];
    return ch == 0 || ch == 3 ? x : ch == 1 ? y : ch == 2 ? x + y : ch == 4 ? (x + y) * 0.5f : (x - y) * 0.5f;
}
/* (pre: 0, or the sound before the chain, read where the tap is) */
static void sp_read(const tap_t *k, const float (*pre)[PRN], int n, int ch, int scale, float *pw, float a)
{
    const uint32_t w = k->w;
    const float norm = 16.0f / ((float)n * (float)n); /* a sine peaking at 1 reads 0 dB (Hann's half, the one side); between two bins up to 1.4 dB less */
    int i;
    for (i = 0; i < n; i++) {
        const float h = 0.5f - 0.5f * cosf(2 * PI * (float)i / (float)n);
        const uint32_t at = w - (uint32_t)n + (uint32_t)i;
        FR[i] = (pre ? pre_ch(pre, ch, at) : tap_ch(k, ch, at)) * h, FI[i] = 0;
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
    int i, n, ch, scale, key, two, pre;
    if (!z)
        return 0;
    k = &z->tap, v = z->a[VA].view;
    k->seen = FD_SR * 2;
    npts = npts < 2 ? 2 : npts > FD_SPECW ? FD_SPECW : npts;
    n = BLK[(int)(p[0] + 0.5f) % 5], ch = (int)(p[1] + 0.5f) % 5, scale = (int)(p[6] + 0.5f) % 3, two = p[12] > 0.5f, pre = p[12] > 1.5f;
    if (ch == 3) ch = 4; else if (ch == 4) ch = 5;    /* (its list has no "L and R": MID and SIDE are tap_ch's 4 and 5) */
    if (two && !pre)
        ch = 0;                                         /* COMPARE L R: the left, and the right beside it */
    key = ((n * 16 + ch * 4 + scale) * 2 + two) * 2 + pre;
    if (key != z->a[VA].key || p[5] < 0.5f) {                 /* the max is let go when MAX is off, and all starts again when what is read changes */
        if (key != z->a[VA].key)
            for (i = 0; i < SPN; i++)
                z->a[VA].pw[i] = z->a[VA].pw2[i] = 0;
        for (i = 0; i < SPN; i++)
            z->a[VA].mx[i] = -200;
    }
    if (key != z->a[VA].key || k->total - z->a[VA].last >= (uint64_t)(expmap(10, 500, p[2]) * FD_SR / 1000.0f)) {
        if (FROZEN)                                     /* (the transform: not now. The picture is made from the last one's reading) */
            want(1, t, s, npts);
        else {
            z->a[VA].key = key, z->a[VA].last = k->total;
            sp_read(k, 0, n, ch, scale, z->a[VA].pw, 1.0f / (p[3] < 1 ? 1 : p[3]));      /* AVERAGE: each new reading's share */
            if (two)                                    /* (L R: the right; PRE: the sound before the chain, as CHANNEL has it) */
                sp_read(k, pre ? (const float (*)[PRN])z->pre : 0, n, pre ? ch : 1, scale, z->a[VA].pw2, 1.0f / (p[3] < 1 ? 1 : p[3]));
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
            if (two) {
                for (m = 0, j = a; j < (b > a ? b : a + 1); j++)
                    m = z->a[VA].pw2[j] > m ? z->a[VA].pw2[j] : m;
                v[6 + 3 * npts + i] = (m > 1e-14f ? 10.0f * log10f(m) : -140.0f) + (f > 1 ? sl * log2f(f / 1000.0f) : 0);
            }
        }
        v[3] = pkf, v[4] = top;
        const int rg = (int)(p[7] + 0.5f);
        if (rg <= 0)                                    /* RANGE AUTO: the loudest a little under the top, 90 dB shown */
            v[1] = 6.0f * ceilf((top + 3) / 6.0f), v[1] = v[1] < -30 ? -30 : v[1], v[2] = v[1] - 90;    /* (never under -30: silence is not drawn as a wall) */
        else                                            /* 48, 72, 96 or 120 dB: the top at 0 dB, the bottom that far under (10.9) */
            v[1] = 0, v[2] = -24.0f - 24.0f * (float)(rg > 4 ? 4 : rg);
        v[5] = (float)two;
    }
    return v;
}

/* the panels' live pictures for the basics, one call for any of them (core/view.c w_fxview): [0] how many numbers
 * follow, then CHORUS (7): [1] how many copies a side it plays (VOICE), [2..4] the left side's three copies' delays
 * now and [5..7] the right's, each 0 at its shortest (400 frames) to 1 at the longest DEPTH reaches (1000), -1 for a
 * copy not playing; UTILITY: the peaks in, left and right, and out, since the last look; WIDTH: how well it folds to
 * mono (0 it cancels, 0.5 two sounds unrelated, 1 mono), then FD_WDOTS lefts and as many rights of what leaves, then
 * PEAK: how much louder the left and the right are than the input, in dB, at [2 + 2 FD_WDOTS] and [3 + 2 FD_WDOTS] of
 * what follows [0] (v[322] and v[323]; 0 with no sound coming in);
 * SCOPE: x_scope_view's; SPECTRUM: x_spectrum_view's at n places; COMP and DUCK: [1] the level of what it listens to,
 * its key (its own sound with KEY THIS), 0..1, followed up in 2 ms and down in 100 ms, and [2] how much it lets
 * through now, 0..1 (as x_insert_gain); GATE: 64 levels then 64 open flags, STUTTER: 16 levels, the slice caught,
 * repeats playing, RESONATOR: the note followed and the note rung (each as its run's comment above says) */
#define FD_WDOTS 160
const float *x_fx_view(int t, int s, int n)
{
    static float va[2][1 + 8 + 320 * 200];              /* (the largest: SCOPE's kinds at 320 by 200 cells; each asker's own) */
    float *const v = va[VA];
    const fx_at *q;
    const float *p;
    int i;
    if (s == BK_SLOT || s == BK_SLOT_ALL) {             /* no effect: a BRACKISH's own picture, asked for as theirs are (docs/M0-AUDIT.md 751) */
        i = t < 0 || t >= FD_NT ? 0 : s == BK_SLOT ? bk_view(t, n, v + 1) : bk_view_all(t, v + 1);
        v[0] = (float)i;
        return i ? v : 0;
    }
    if (s == RX_SLOT) {                                 /* .. and a BAD RECEPTION's (docs/M0-AUDIT.md 808) */
        i = t < 0 || t >= FD_NT ? 0 : rx_view(t, v + 1);
        v[0] = (float)i;
        return i ? v : 0;
    }
    if (!(q = pic_at(t, s, 0, 0)))
        return 0;
    v[0] = 0;
    if (!q->st || !q->cls)
        return v;
    if (q->cls == &C_UTIL) {
        util_t *z = q->st;
        for (i = 0; i < 4; i++)
            v[1 + i] = z->pk[i], z->pk[i] = 0;
        v[0] = 4;
    } else if (q->cls == &C_COMP || q->cls == &ECF_CLASS[11]) {     /* COMP and DUCK: the key's level (0..1, a slow envelope), and how much is let through */
        const float k = q->cls == &C_COMP ? ((const comp_t *)q->st)->klev : ecf_key_level(q->st);
        v[1] = k > 1 ? 1 : k < 0 ? 0 : k;
        v[2] = q->cls->meter(q->st);
        v[0] = 2;
    } else if (q->cls == &C_LGATE) {                    /* GATE: 64 levels (0..1: -80..0 dB), oldest first, then whether it was open at each */
        const lgate_t *z = q->st;
        for (i = 0; i < LGV; i++)
            v[1 + i] = z->lv[(z->at + i) % LGV], v[1 + LGV + i] = z->op[(z->at + i) % LGV];
        v[0] = 2 * LGV;
    } else if (q->cls == &C_STUT) {                     /* STUTTER: the last 16 LENGTHs' levels (0..1: -60..0 dB), oldest first; the slice caught among them (-1 none); repeats playing */
        const stut_t *z = q->st;
        for (i = 0; i < 16; i++)
            v[1 + i] = z->lv[i];
        if (z->play && z->at >= 0 && z->at < 16)
            v[1 + z->at] = z->clv;                      /* (the slice caught, whatever has come in since) */
        v[17] = z->play ? (float)z->at : -1, v[18] = (float)z->play;
        v[0] = 18;
    } else if (q->cls == &C_RESON) {                    /* RESONATOR: the note it follows (the played note, before TUNE; -1 none), and the note it rings at */
        const reso_t *z = q->st;
        v[1] = (float)z->heard, v[2] = (float)z->note;
        v[0] = 2;
    } else if (q->cls == &C_CHORUS) {                   /* CHORUS: how many copies a side, then each one's delay now (0..1 of its swing's reach), left then right */
        const chor_t *z = q->st;
        int c, k;
        v[1] = (float)(z->nv < 1 ? 1 : z->nv);
        for (c = 0; c < 2; c++)
            for (k = 0; k < 3; k++)
                v[2 + 3 * c + k] = k < z->nv ? z->at[c][k] : -1;
        v[0] = 7;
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
        for (i = 0; i < 2; i++)
            v[2 + 2 * FD_WDOTS + i] = z->pin > 1e-5f && z->pout[i] > 1e-9f ? 20.0f * log10f(z->pout[i] / z->pin) : 0;
        v[0] = 3 + 2 * FD_WDOTS;
    } else if (q->cls == &C_SCOPE && n >= 1 && t < FD_NT && x_ins_now(t, s)[SC_KIND] >= 1.5f && (p = x_scope_art(t, s, n / 1000, n % 1000))) {
        const int k = 8 + (int)p[7] * ((int)p[0] == 3 || (int)p[0] == 4 ? 3 : 1);     /* SCOPE's kinds for looks (10.11): n is W * 1000 + H, or 1 for what FRACTAL and PLASMA are made from */
        memcpy(v + 1, p, sizeof(float) * (size_t)k), v[0] = (float)k;
    } else if (q->cls == &C_SCOPE && (p = x_scope_view(t, s))) {
        memcpy(v + 1, p, sizeof(float) * FD_SCOPEV), v[0] = FD_SCOPEV;
    } else if (q->cls == &C_EQ8 && (p = x_eq8_view(t, s, n < 2 ? 256 : n))) {
        const int k = 4 + 4 * (int)p[0];
        memcpy(v + 1, p, sizeof(float) * (size_t)k), v[0] = (float)k;
    } else if (q->cls == &C_SPECT && (p = x_spectrum_view(t, s, n))) {
        const int k = 6 + (3 + (p[5] > 0.5f)) * (n < 2 ? 2 : n > FD_SPECW ? FD_SPECW : n);      /* (and COMPARE's second trace) */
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
    if (!(q = pic_at(t, s, 0, &b)))                     /* (a track's, or a strip's place: 232) */
        return 0;
    if (q->cls != &C_EQ8 || !q->st)
        return 0;
    z = q->st;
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
                sp_read(&z->tap, 0, 4096, ch, 1, z->a[VA].pw, 0.5f);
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

void x_begin(int n) { memset(g_bus, 0, sizeof g_bus); plan(); if (z_waiting()) z_plan(); g_kat += g_kn, g_kn = (uint64_t)n; }     /* (the keys: this stretch begins where the last ended) */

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
    fd_fxctx x = { FD_SR, P.bpm, g_beats, 0, tr->iblob[s], 0, t + 1, key_of, { PREB[t][0], PREB[t][1] } };
    float held[FD_INSP];
    int i, pitch, vel, hd;
    if (tr->type != TY_KIT && d_note_last(t, &pitch, &vel, &hd))
        x.keynote = pitch + 1;                          /* the track's newest note, for an effect that follows it (RINGS' KEYS); a kit's pads have none */
    if (!q->st || (tr->off & (OFF_INS << s)))           /* none there, switched off, or its state not yet come: the sound passes */
        return;
    memcpy(held, p, sizeof held);
    for (i = 0; i < FD_INSP && TLM[t][s]; i++)          /* (the timeline's lane is where the value stands, as its knob turned: what is mapped adds to it, answer 9) */
        if (TLM[t][s] >> i & 1u)
            held[i] = TLV[t][s][i];
    i = md_mod(t, tr->id_ins[s], held, FD_INSP);        /* where the track's modulators have them now (docs/DEVICES-PLAN.md 1.2) */
    if (LKM[t][s] || LNM[t][s] || TLM[t][s] || i) {     /* a step's locks hold some of its values, over that; then a clip's own lanes, then the timeline's
                                                           (answer 9: 516; a clip's lane heard, 519) */
        for (i = 0; i < FD_INSP; i++)
            if ((LKM[t][s] >> i) & 1u)
                held[i] = LKV[t][s][i];
            else if (LNM[t][s] >> i & 1u)
                held[i] = LNV[t][s][i];
        p = held;
    }
    q->cls->process(q->st, p, &x, l, r, n);
}

/* ------------------------------------------------------------------ the returns and the master */
/* the strips' locks (docs/M0-AUDIT.md 230): what a step of a strip's clip holds on its places and its MIX, until the next
 * step that holds any. Written by the sound's thread alone (the sequencer), read by it here */
static uint32_t SLKM[3][FD_NINS];
static float SLKV[3][FD_NINS][FD_INSP];
static uint8_t SMKM[3];
static float SMXV[3][4];
static uint32_t SLNM[3][FD_NINS];                       /* what a strip's lanes that play by themselves hold now (LANE_*), as a track's LNM: its places, */
static float SLNV[3][FD_NINS][FD_INSP];
static uint8_t SMLM[3];                                 /* .. and its MIX (271) */
static float SMLV[3][4];
static uint8_t SMAM[3];                                 /* where its lanes on the timeline have its MIX, by its values' ids, under the two above (515) */
static float SMAV[3][4];
static uint32_t STLM[3][FD_NINS];                       /* .. and its effects' values: as a knob turned, so the strip's modulators add to that, and the locks and lanes of its clip are over it (811) */
static float STLV[3][FD_NINS][FD_INSP];
void x_stlanes(int s, const fd_lock *k, int n)          /* a strip's lanes on the timeline of its effects' values, every stretch, as x_tlanes keeps a track's */
{
    int i, pl;
    s %= 3;
    memset(STLM[s], 0, sizeof STLM[s]);
    for (i = 0; i < n; i++, k++)
        for (pl = 0; pl < FD_NINS && k->param < FD_INSP; pl++)
            if ((s < 2 && pl == 0 ? P.id_fx[s] : P.xid[s][pl]) == k->inst)
                STLM[s][pl] |= 1u << k->param, STLV[s][pl][k->param] = k->v;
}
static int sl_base(int s, int pl, float *v)             /* those laid over the place's values */
{
    int i;
    for (i = 0; i < FD_INSP && STLM[s][pl]; i++)
        if (STLM[s][pl] >> i & 1u)
            v[i] = STLV[s][pl][i];
    return STLM[s][pl] != 0;
}
void x_smix_arr(int s, int mask, const float *v)       /* mask, v: by the track's lanes (MX_*): the level, a return's pan and mute */
{
    uint8_t m = 0;
    s %= 3;
    if (mask >> MX_LEVEL & 1) m |= 1, SMAV[s][0] = v[MX_LEVEL];
    if (s < 2 && (mask >> MX_PAN & 1)) m |= 2, SMAV[s][1] = v[MX_PAN];
    if (s < 2 && (mask >> MX_LMUTE & 1)) m |= 8, SMAV[s][3] = v[MX_LMUTE];
    SMAM[s] = m;
}
void x_slanes(int s, const fd_lock *k, const uint8_t *rel, int n)     /* a strip's lanes, every stretch, as x_lanes keeps a track's (271) */
{
    int i, pl;
    s %= 3;
    memset(SLNM[s], 0, sizeof SLNM[s]), SMLM[s] = 0;
    for (i = 0; i < n; i++, k++) {
        if (rel[i])
            continue;
        if (k->inst == SX_MIX_INST(s)) {
            if (k->param < 3)
                SMLM[s] |= (uint8_t)(1u << k->param), SMLV[s][k->param] = k->v;
            continue;
        }
        for (pl = 0; pl < FD_NINS && k->param < FD_INSP; pl++)
            if ((s < 2 && pl == 0 ? P.id_fx[s] : P.xid[s][pl]) == k->inst)
                SLNM[s][pl] |= 1u << k->param, SLNV[s][pl][k->param] = k->v;
    }
}
void x_snow(int s, uint32_t *m, int cap)                /* a strip's effects' values its clip's step locks now, as d_now_view gives a track's: [0] how many, then
                                                           each its device's id, the value's id (a lock: no flags) and the value (239) */
{
    int pl, i, n = 0;
    s %= 3;
    for (pl = 0; pl < m_sx_n(&P, s); pl++) {           /* each value as it plays: a step's lock, or its modulators on it (248) */
        const uint32_t id = s < 2 && pl == 0 ? P.id_fx[s] : P.xid[s][pl];
        float base[FD_INSP], tmp[FD_INSP];
        if (!id)
            continue;
        memcpy(base, s < 2 && pl == 0 ? P.retp[s] : P.xp[s][pl], sizeof base), sl_base(s, pl, base);
        memcpy(tmp, base, sizeof tmp);
        md_mod(FD_NT + s, id, tmp, FD_INSP);
        for (i = 0; i < FD_INSP && 1 + 3 * (n + 1) <= cap; i++)
            if ((SLKM[s][pl] | SLNM[s][pl] | STLM[s][pl]) >> i & 1u || tmp[i] != base[i]) {
                const int lk = (SLKM[s][pl] | SLNM[s][pl]) >> i & 1u || tmp[i] == base[i];
                float v = SLKM[s][pl] >> i & 1u ? SLKV[s][pl][i] : SLNM[s][pl] >> i & 1u ? SLNV[s][pl][i] : tmp[i];
                m[1 + 3 * n] = id, m[2 + 3 * n] = (uint32_t)i | (lk ? 0u : 1024u), memcpy(&m[3 + 3 * n], &v, sizeof v), n++;     /* (1024: a modulator's, not a step's lock or a lane's) */
            }
    }
    for (i = 0; i < (s < 2 ? 2 : 3) && 1 + 3 * (n + 1) <= cap; i++) {     /* its MIX's, by its id, as a track's mixer's: the page's MIX follows them (review 9; 248) */
        const float v = x_smix_now(s, i);
        if ((SMKM[s] | SMLM[s]) >> i & 1u || v != dev_get(0, DV_SMIX0 + s, i))
            m[1 + 3 * n] = SX_MIX_INST(s), m[2 + 3 * n] = (uint32_t)i | ((SMKM[s] | SMLM[s]) >> i & 1u ? 0u : 1024u), memcpy(&m[3 + 3 * n], &v, sizeof v), n++;
    }
    m[0] = (uint32_t)n;
}
float x_smix_now(int s, int id)                        /* a strip's MIX value as it plays now: its modulators on it, its step's lock over that (239; 248) */
{
    float mx[4];
    int i;
    s %= 3, id &= 3;
    if (SMKM[s] >> id & 1)
        return SMXV[s][id];
    if (SMLM[s] >> id & 1)                              /* (a lane that plays by itself, under a step's lock: 271) */
        return SMLV[s][id];
    for (i = 0; i < (s < 2 ? 4 : 3); i++)               /* (a lane on the timeline is where it stands, under both, as a track's: 515; what is mapped adds to that) */
        mx[i] = SMAM[s] >> i & 1 ? SMAV[s][i] : dev_get(0, DV_SMIX0 + s, i);
    md_mod(FD_NT + s, SX_MIX_INST(s), mx, s < 2 ? 4 : 3);
    return mx[id];
}
float x_mix_at(int h, int id)                           /* where a step's lock, a clip's lane or the timeline's has a value of a mixer, a track's or (FD_NT + s) a strip's, its macro in it: what its fader shows (815); -1: its own stands */
{
    const float *v;
    const int s = h >= FD_NT ? (h - FD_NT) % 3 : -1;
    if (s >= 0)
        return SMKM[s] >> id & 1 ? SMXV[s][id] : SMLM[s] >> id & 1 ? SMLV[s][id] : SMAM[s] >> id & 1 ? SMAV[s][id] : -1;
    return x_mix_held(h, &v) >> id & 1 ? v[id] : x_mix_tl(h, &v) >> id & 1 ? v[id] : -1;
}
void x_slock_clear(int s) { memset(SLKM[s % 3], 0, sizeof SLKM[0]), SMKM[s % 3] = 0; }
void x_slocks(int s, const fd_clip *c, int step)
{
    fd_lock ek[FD_NL];
    const int en = m_locks_at(c, step, ek, 0);
    int i, pl;
    s %= 3;
    x_slock_clear(s);
    for (i = 0; i < en; i++) {
        const fd_lock *k = &ek[i];
        if (k->inst == SX_MIX_INST(s)) {
            if (k->param < 3)                           /* (a return's mute, param 3, is no lock: 265) */
                SMKM[s] |= (uint8_t)(1u << k->param), SMXV[s][k->param] = k->v;
            continue;
        }
        if (k->param >= FD_INSP)
            continue;
        for (pl = 0; pl < FD_NINS; pl++)
            if ((s < 2 && pl == 0 ? P.id_fx[s] : P.xid[s][pl]) == k->inst) {
                SLKM[s][pl] |= 1u << k->param, SLKV[s][pl][k->param] = k->v;
                if (k->param == SC_SHAPE && (int)lroundf(k->v) == 1 && pl < m_sx_n(&P, s) && m_sx_kind(&P, s, pl) == IN_SCOPE)
                    SCNX[FD_PT_STRIP(s)][pl]++;         /* a step's lock on NEXT: each one counts, as on a track (234) */
            }
    }
}
static const float *sl_vals(int s, int pl, const float *base, float *tmp)       /* a place's values: the strip's modulators on them, its step's locks over that, as a track's (248) */
{
    const uint32_t id = s < 2 && pl == 0 ? P.id_fx[s] : P.xid[s][pl];
    int i, any;
    memcpy(tmp, base, sizeof(float) * FD_INSP);
    any = sl_base(s, pl, tmp);
    any |= md_mod(FD_NT + s, id, tmp, FD_INSP);
    if (!SLKM[s][pl] && !SLNM[s][pl])
        return any ? tmp : base;
    for (i = 0; i < FD_INSP; i++)
        if ((SLKM[s][pl] >> i) & 1u)
            tmp[i] = SLKV[s][pl][i];
        else if ((SLNM[s][pl] >> i) & 1u)               /* (a lane that plays by itself: 271) */
            tmp[i] = SLNV[s][pl][i];
    return tmp;
}
float x_master_now(void) { return x_smix_now(2, 0); }
static float g_rmeter[2];                               /* each return's output after its level, peak with a fall, as a track's meter (docs/M0-AUDIT.md 228) */
float x_ret_meter(int b) { return g_rmeter[b & 1]; }
void x_mix(float *l, float *r, int n)
{
    const float *f = P.fx;
    int i, bus;
    for (bus = 0; bus < 2; bus++) {                     /* return A, then return B: whichever effect each holds, given its bus, adds what it makes of it */
        const fx_at *q = &PLR[bus];
        const fd_fxctx x = { FD_SR, P.bpm, g_beats, !P.ret_ins[bus], P.ret_ins[bus] ? P.xblob[bus][0] : 0, 0, FD_NT + 1 + bus, key_of, { PREB[FD_NT + bus][0], PREB[FD_NT + bus][1] } };     /* (a chain's effect in its first place plays as a track's, as its others do: 233; its data beside its values, 232) */     /* (its data beside its values: EQ 8's bands, 232) */
        float row[FD_INSP];
        const int first = !(P.rnone >> bus & 1) && !(P.xoff >> (bus * 4) & 1);    /* its first place holds something, switched on */
        int pl;
        if (!q->st && !P.xk[bus][1]) {                  /* (nothing heard from it: a silent key) */
            if (n <= MAXN)
                key_write(FD_NT + bus, 0, 0, n);
            continue;
        }
        if (n <= MAXN)
            memcpy(PREB[FD_NT + bus][0], g_bus[bus][0], sizeof(float) * (size_t)n), memcpy(PREB[FD_NT + bus][1], g_bus[bus][1], sizeof(float) * (size_t)n);
        if (!P.ret_ins[bus]) {                          /* the project's row: the kind's own five (or three), nothing after them (REVERB's LOCUT and MOD are a chain's) */
            memset(row, 0, sizeof row);
            memcpy(row, f + RET_BASE[P.ret[bus] % 3], sizeof(float) * (P.ret[bus] % 3 == 2 ? 3 : 5));
            if (P.ret[bus] % 3 == 2)                    /* the chorus's four added after the review, where the project keeps them */
                row[3] = f[FX_CH_VOICE], row[4] = f[FX_CH_FDBK], row[5] = f[FX_CH_TONE], row[6] = f[FX_CH_WIDTH];
            else if (P.ret[bus] % 3 == 1)
                m_reverb_old(row);
        }
        if (q->st && first) {
            float tv[FD_INSP];
            q->cls->process(q->st, P.ret_ins[bus] ? sl_vals(bus, 0, P.retp[bus], tv) : row, &x, g_bus[bus][0], g_bus[bus][1], n);    /* (a chain's kind of effect has its own row of values; a strip's lock over it, 230) */
        }
        else if (P.rnone >> bus & 1)                    /* (switched off, it passes what it is given, as its other places and a track's effects do: review 2) */
            memset(g_bus[bus][0], 0, sizeof(float) * (size_t)n), memset(g_bus[bus][1], 0, sizeof(float) * (size_t)n);     /* (an empty first place gives nothing: a return is its effects' output) */
        for (pl = 1; pl < FD_NINS && P.xk[bus][pl]; pl++) {     /* its further places, each on what the one before gave, as a track's effects are: what
                                                                     they are given passes, and their MIX is theirs (docs/M0-AUDIT.md 227) */
            const fx_at *u = &PLX[bus][pl];
            fd_fxctx x2 = x;
            x2.wet_only = 0, x2.blob = P.xblob[bus][pl];       /* (the return's sound before its chain, to each place, as a track's: 233) */
            float tv[FD_INSP];
            if (u->st && u->cls && !(P.xoff >> (bus * 4 + pl) & 1))
                u->cls->process(u->st, sl_vals(bus, pl, P.xp[bus][pl], tv), &x2, g_bus[bus][0], g_bus[bus][1], n);
        }
        if (n <= MAXN)
            key_write(FD_NT + bus, g_bus[bus][0], g_bus[bus][1], n);
        {   /* its level and pan, the tracks' laws; muted, its output alone is silent and its effects run on */
            const float lv = x_smix_now(bus, 0), pn = x_smix_now(bus, 1);     /* (its modulators on them, a step's locks over that: 230, 248) */
            const int mu = SMKM[bus] & 8 ? SMXV[bus][3] > 0.5f : SMAM[bus] & 8 ? SMAV[bus][3] > 0.5f : (P.rmute >> bus & 1);     /* (its mute lane on the timeline: 515) */
            const float g = mu ? 0 : (lv * 1.25f) * (lv * 1.25f);
            const float gl = g * cosf(pn * 3.14159265f * 0.5f) * 1.41421356f, gr = g * sinf(pn * 3.14159265f * 0.5f) * 1.41421356f;     /* (exactly unity in the middle: a return from before sounds as it did) */
            float pk = 0, *const sl = d_stem(FD_NT + bus, 0), *const sr = d_stem(FD_NT + bus, 1);      /* (its stem, when a render asks: 580) */
            for (i = 0; i < n; i++) {
                const float a = g_bus[bus][0][i] * gl, b = g_bus[bus][1][i] * gr;
                l[i] += a, r[i] += b;
                if (sl)
                    sl[i] = a, sr[i] = b;
                pk = fabsf(a) > pk ? fabsf(a) : fabsf(b) > pk ? fabsf(b) : pk;
            }
            g_rmeter[bus] = pk > g_rmeter[bus] ? pk : g_rmeter[bus] * 0.985f;
        }
    }
    if (rc_scene_on() && n <= MAXN) {                   /* a scene for a station (808): as the tracks and returns give it, since the station's own track passes the master's effects again */
        static float pre[2][MAXN];
        memcpy(pre[0], l, sizeof(float) * (size_t)n), memcpy(pre[1], r, sizeof(float) * (size_t)n);
        rc_feed(pre[0], pre[1]);
    }
    {                                                   /* the master: DRIVE into the ceiling, GLUE holding the peaks */
        const float dr = x_smix_now(2, 1), glue = x_smix_now(2, 2);     /* (the master's modulators and its clip's locks, 230, 248) */
        const float drive = 1.0f + dr * dr * 8.0f;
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
    {   /* the master's four places, after DRIVE and GLUE, before its level and the limiter (docs/M0-AUDIT.md 227) */
        fd_fxctx x = { FD_SR, P.bpm, g_beats, 0, 0, 0, 0, key_of, { 0, 0 } };
        int pl;
        for (pl = 0; pl < FD_NINS && P.xk[2][pl]; pl++) {
            const fx_at *u = &PLX[2][pl];
            float tv[FD_INSP];
            x.blob = P.xblob[2][pl];
            if (u->st && u->cls && !(P.xoff >> (8 + pl) & 1))
                u->cls->process(u->st, sl_vals(2, pl, P.xp[2][pl], tv), &x, l, r, n);
        }
    }
}
