/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The engine's own effects' controls added after the review of the effects (docs/mockups/fx/NOTES.md), and the
 * Elasticat ones' second round: each effect is run alone on waves made here, as tools/ecfxtest.c does it, and what
 * each new control does is measured; an old project's values are read back and, where the code that played them is
 * kept here (the DRIVE, COMP and PULSE GATE of before), played against it to the bit. Last, what the new work costs.
 * Nothing is heard. */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"
#include "../core/device.h"
#include "elasti_fx.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("no-tree-vectorize")              /* (as tools/fxfixtest.c: the Move's compiler and wide loops) */
#endif

char *w_save(void);
float *w_in(void);
const float *w_fxscope(int t, int s);
const float *w_fxspect(int t, int s, int n);
const float *w_fxview(int t, int s, int n);
const char *w_catalog(void);

static int failed;
static void ok(const char *name, int pass, const char *fmt, ...)
{
    char d[260] = "";
    va_list ap;
    va_start(ap, fmt);
    if (fmt)
        vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, fmt ? "  " : "", d);
    failed += !pass;
}
#define SR 44100.0
#define N (44100 * 8)
#define S(sec) ((int)((sec) * SR))
static float IL[N], IR[N], OL[N], OR[N], KL[N], KR[N];
static double ST_[1 << 19];
#define ST ((void *)ST_)
static float PV[FD_INSP];
static int16_t BL[FD_MBLOB];
static const fd_fxclass *KC;
static int g_wet, g_key;                                /* the context's wet_only and keynote */
static int k_;
#if defined(RV_DENSE) && !RV_DENSE
#define RV_DENSE_NOTE " (the old tail, RV_DENSE 0)"
#else
#define RV_DENSE_NOTE ""
#endif

static void defaults(int kind)                          /* an effect of the chain as it comes (IN_*) */
{
    const fd_dev *d = dev_insert(kind);
    int i;
    memset(PV, 0, sizeof PV);
    for (i = 0; i < d->npar; i++)
        PV[d->par[i].id] = d->par[i].def;
    KC = fx_class(kind), g_wet = 0, g_key = 0;
    x_blob_init(kind, BL);
    memset(ST_, 0, sizeof ST_);
}
static void run_with(void (*proc)(void *, const float *, const fd_fxctx *, float *, float *, int), int from, int to, int blk)
{                                                       /* the input from..to through it, in blocks, at 120 a minute, the clock moving from 0 */
    int i;
    for (i = from; i < to; i += blk) {
        const int n = to - i < blk ? to - i : blk;
        const fd_fxctx x = { 44100, 120, i / SR * 2, g_wet, BL, g_key };
        memcpy(OL + i, IL + i, n * sizeof(float)), memcpy(OR + i, IR + i, n * sizeof(float));
        proc(ST, PV, &x, OL + i, OR + i, n);
    }
}
static void run(int from, int to) { run_with(KC->process, from, to, 64); }
static void silence(void) { memset(IL, 0, sizeof IL), memset(IR, 0, sizeof IR); }
static void sines(double fl, double al, double fr, double ar, int from, int to)
{
    int i;
    for (i = from; i < to; i++)
        IL[i] = (float)(al * sin(2 * M_PI * fl * i / SR)), IR[i] = (float)(ar * sin(2 * M_PI * fr * i / SR));
}
static uint32_t g_rng = 12345;
static float rnd(void) { g_rng = g_rng * 1664525u + 1013904223u; return (float)(g_rng >> 8) / 16777216.0f * 2 - 1; }
static void noise(double a, int stereo)
{
    int i;
    for (i = 0; i < N; i++)
        IL[i] = (float)(a * rnd()), IR[i] = stereo ? (float)(a * rnd()) : IL[i];
}
static void music(void)                                 /* bursts of noise and a sine, louder and quieter: something to hold back */
{
    int i;
    for (i = 0; i < N; i++) {
        const double env = 0.05 + 0.6 * pow(fmod(i / SR * 2, 1.0) < 0.15 ? 1 - fmod(i / SR * 2, 1.0) / 0.15 : 0, 2);
        IL[i] = (float)(env * (0.6 * rnd() + 0.4 * sin(2 * M_PI * 110 * i / SR)));
        IR[i] = (float)(env * (0.6 * rnd() + 0.4 * sin(2 * M_PI * 165 * i / SR)));
    }
}
static double rms(const float *a, int from, int to)
{
    double s = 0;
    int i;
    for (i = from; i < to; i++)
        s += (double)a[i] * a[i];
    return sqrt(s / (to - from));
}
static double peak(const float *a, int from, int to)
{
    double m = 0;
    int i;
    for (i = from; i < to; i++)
        m = fmax(m, fabs(a[i]));
    return m;
}
static double db(double a, double b) { return 20 * log10((a + 1e-12) / (b + 1e-12)); }
static double maxdiff(const float *a, const float *b, int from, int to)
{
    double d = 0;
    int i;
    for (i = from; i < to; i++)
        d = fmax(d, fabs((double)a[i] - b[i]));
    return d;
}
static double goertzel(const float *a, int from, int n, double hz)     /* the amplitude of hz in a[from..from+n), under a Hann window */
{
    const double w = 2 * M_PI * hz / SR, c = 2 * cos(w);
    double s1 = 0, s2 = 0;
    int i;
    for (i = 0; i < n; i++) {
        const double h = 0.5 - 0.5 * cos(2 * M_PI * i / n), s0 = a[from + i] * h + c * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) * 4 / n;
}
static double zero_hz(const float *a, int from, int to)
{
    int i, n = 0, first = -1, last = 0;
    for (i = from + 1; i < to; i++)
        if (a[i - 1] < 0 && a[i] >= 0) {
            if (first < 0)
                first = i;
            last = i, n++;
        }
    return n > 1 ? (n - 1) * SR / (last - first) : 0;
}
static double expmap(double lo, double hi, double v) { return lo * pow(hi / lo, v); }
static double unexp(double lo, double hi, double x) { return log(x / lo) / log(hi / lo); }

/* ------------------------------------------------------------------ the code that played an old project, kept here */
typedef struct { float ic1[2], ic2[2], hold[2], ph, lp[2], env, gain, bq[3][2][2]; } old_t;
#define OPI 3.14159265358979f
static float oexpmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }
static void old_drive(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    old_t *z = state;
    float *ch[2];
    const float g = 1.0f + p[0] * p[0] * 40.0f, norm = 1.0f / tanhf(g > 4 ? 4 : g);
    const float tc = 1.0f - expf(-2 * OPI * oexpmap(400, 20000, p[1]) / 44100), out = p[3] * p[3] * 1.5625f;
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
static void old_comp(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    old_t *z = state;
    const float thr = 0.004f * powf(250.0f, p[0]), slope = 1.0f / (p[1] < 1 ? 1 : p[1]) - 1.0f, makeup = powf(16.0f, p[3]);
    const float att = expf(-1.0f / (0.004f * 44100)), rel = expf(-1.0f / (0.001f * oexpmap(20, 1000, p[2]) * 44100));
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
}
static void old_gate(void *state, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    static const float PER[6] = { 1, 2, 3, 4, 6, 8 };
    old_t *z = state;
    const float per = PER[(int)(p[0] + 0.5f) % 6], depth = p[1], width = 0.05f + 0.9f * p[2];
    const float co = 1.0f - expf(-1.0f / (44100 * (0.0003f + 0.03f * p[3] * p[3])));
    const double inc = (double)x->bpm / 60.0 / 44100 * per;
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
/* the old one's values on the new one, the rest as a new one has them, and the two played over the same sound */
static double against_old(int kind, void (*old)(void *, const float *, const fd_fxctx *, float *, float *, int), const float *vals, int nv)
{
    static float keep[FD_INSP];
    int i;
    defaults(kind);
    for (i = 0; i < nv; i++)
        PV[i] = vals[i];
    memcpy(keep, PV, sizeof PV);
    run(0, S(3)), memcpy(KL, OL, sizeof(float) * S(3)), memcpy(KR, OR, sizeof(float) * S(3));
    memset(ST_, 0, sizeof ST_), memcpy(PV, vals, sizeof(float) * nv);
    run_with(old, 0, S(3), 64);
    memcpy(PV, keep, sizeof PV);
    return fmax(maxdiff(OL, KL, 0, S(3)), maxdiff(OR, KR, 0, S(3)));
}

/* ------------------------------------------------------------------ 1. DRIVE */
static void drive(void)
{
    static const float OLDV[4][4] = { { 0.4f, 0.8f, 1, 0.7f }, { 1, 0.3f, 0.5f, 0.9f }, { 0, 1, 1, 0.5f }, { 0.7f, 0.55f, 0.2f, 1 } };
    double d = 0, lo = 1e9, hi = -1e9, lo0 = 1e9, hi0 = -1e9, al[2];
    int i, k, cv, at = 0;
    for (k = 0; k < 4; k++) {
        float v[7];
        memcpy(v, OLDV[k], sizeof OLDV[k]), v[4] = 0, v[5] = 0, v[6] = 0;     /* (an old one: SOFT, AUTO off, 2X off) */
        music(), d = fmax(d, against_old(IN_DRIVE, old_drive, v, 7));
    }
    ok("DRIVE as an old project has it (SOFT, AUTO off, 2X off) is the DRIVE it was, to the bit", d == 0, "most off %.2g over four settings", d);
    /* HARD: a sine pushed past full level is cut flat */
    defaults(IN_DRIVE), PV[0] = 0.3f, PV[1] = 1, PV[3] = 0.8f, PV[4] = 1, PV[5] = 0;      /* DRIVE 30 % (x4.6), TONE open, LEVEL to x1 */
    silence(), sines(100, 0.5, 100, 0.5, 0, S(1)), run(0, S(1));
    {
        double m = peak(OL, S(0.5), S(1));
        int flat = 0, soft = 0;
        for (i = S(0.5); i < S(1); i++)
            flat += fabs(OL[i]) > 0.999 * m;
        ok("DRIVE HARD cuts a sine flat at full level", fabs(m - 1) < 0.02 && flat > S(0.5) * 0.3, "peak %.3f, %.0f %% of it at the top", m, 100.0 * flat / S(0.5));
        PV[4] = 0, memset(ST_, 0, sizeof ST_), run(0, S(1)), m = peak(OL, S(0.5), S(1));
        for (i = S(0.5); i < S(1); i++)
            soft += fabs(OL[i]) > 0.999 * m;
        ok("DRIVE SOFT rounds it (far fewer at its very top)", soft < flat / 3, "%.0f %% within 0.1 %% of its top (HARD %.0f %%)", 100.0 * soft / S(0.5), 100.0 * flat / S(0.5));
    }
    PV[4] = 2, memset(ST_, 0, sizeof ST_), run(0, S(1));
    for (i = S(0.5); i < S(0.5) + 441; i++)             /* the input's top in one cycle */
        if (IL[i] > IL[at]) at = i;
    {
        const double want = 1 - 4 * fabs(fmod((0.5 * 4.6 + 1) * 0.25, 1.0) - 0.5);     /* 2.3 folded: -0.3 */
        ok("DRIVE FOLD folds the top back: at the sine's peak it is past nothing the other way", fabs(OL[at] - want) < 0.06 && peak(OL, S(0.5), S(1)) <= 1.01, "%.3f there (%.3f folded)", OL[at], want);
    }
    /* AUTO: a sine 12 dB under full level, DRIVE 0 to 100 %, each curve */
    for (cv = 0; cv < 3; cv++)
        for (k = 0; k <= 10; k++) {
            double a, b;
            defaults(IN_DRIVE), PV[0] = k / 10.0f, PV[1] = 1, PV[4] = (float)cv;
            silence(), sines(200, 0.25, 200, 0.25, 0, S(0.5));
            run(0, S(0.5)), a = db(rms(OL, S(0.2), S(0.5)), rms(IL, S(0.2), S(0.5)));
            PV[5] = 0, memset(ST_, 0, sizeof ST_), run(0, S(0.5)), b = db(rms(OL, S(0.2), S(0.5)), rms(IL, S(0.2), S(0.5)));
            lo = fmin(lo, a), hi = fmax(hi, a);
            if (cv == 0)
                lo0 = fmin(lo0, b), hi0 = fmax(hi0, b);
        }
    ok("DRIVE AUTO holds a sine 12 dB under full within 2 dB, DRIVE 0 to 100 %, every curve", hi - lo < 2, "%.2f dB to %.2f dB (SOFT without AUTO: %.1f to %.1f)", lo, hi, lo0, hi0);
    /* 2X: a 5 kHz sine at full DRIVE, HARD, what folds down past half the rate (its 5th harmonic and up) */
    for (k = 0; k < 2; k++) {
        static const double AL[] = { 19100, 9100, 900, 10900, 20900, 13200, 3200 };
        double f, a = 0;
        int j;
        defaults(IN_DRIVE), PV[0] = 1, PV[1] = 1, PV[4] = 1, PV[5] = 0, PV[6] = (float)k;
        silence(), sines(5000, 0.5, 5000, 0.5, 0, S(1.5)), run(0, S(1.5));
        f = goertzel(OL, S(0.5), 44100, 5000);
        for (j = 0; j < 7; j++)
            a += pow(goertzel(OL, S(0.5), 44100, AL[j]), 2);
        al[k] = db(sqrt(a), f);
    }
    ok("DRIVE 2X: what folds down from a 5 kHz sine at full DRIVE is far less", al[1] < al[0] - 10, "%.1f dB under the sine (%.1f without 2X)", -al[1], -al[0]);
    /* 2X is late by 15 frames, and so is the dry sound: MIX 50 % makes no comb */
    {
        double g[3], w[3];
        static const double HZ[3] = { 5000, 10000, 15000 };
        for (k = 0; k < 3; k++) {                       /* MIX 50 %, and MIX 100 % for what the half-band filters take of it */
            defaults(IN_DRIVE), PV[0] = 0, PV[1] = 1, PV[2] = 0.5f, PV[3] = 0.8f, PV[4] = 1, PV[5] = 0, PV[6] = 1;
            silence(), sines(HZ[k], 0.3, HZ[k], 0.3, 0, S(0.5)), run(0, S(0.5));
            g[k] = rms(OL, S(0.2), S(0.5)) / rms(IL, S(0.2), S(0.5));
            PV[2] = 1, memset(ST_, 0, sizeof ST_), run(0, S(0.5));
            w[k] = rms(OL, S(0.2), S(0.5)) / rms(IL, S(0.2), S(0.5));
        }
        ok("DRIVE 2X at MIX 50 %: the dry sound waits as long, no comb (half the dry and half the wet, as loud as each)",
           fabs(db(g[0], 0.5 + 0.5 * w[0])) < 0.05 && fabs(db(g[1], 0.5 + 0.5 * w[1])) < 0.05 && fabs(db(g[2], 0.5 + 0.5 * w[2])) < 0.05,
           "at 5, 10, 15 kHz %.2f, %.2f, %.2f dB; the wet alone %.2f, %.2f, %.2f dB", db(g[0], 1), db(g[1], 1), db(g[2], 1), db(w[0], 1), db(w[1], 1), db(w[2], 1));
    }
}

/* ------------------------------------------------------------------ 2. COMP */
static double comp_env_ms(float atk)                    /* how long its hold takes to come 63 % of the way, for a step in */
{
    const float thr = 0.004f;
    int i;
    defaults(IN_COMP), PV[0] = 0, PV[1] = 20, PV[3] = 0, PV[4] = atk;
    silence();
    for (i = 0; i < S(0.5); i++)
        IL[i] = IR[i] = i >= 1000 ? 0.5f : 0;
    for (i = 0; i < S(0.5); i++) {
        const fd_fxctx x = { 44100, 120, 0, 0, BL, 0 };
        float a = IL[i], b = IR[i], g, env;
        KC->process(ST, PV, &x, &a, &b, 1);
        g = KC->meter(ST);
        env = g < 1 ? thr * powf(g, 1.0f / (1.0f / 20 - 1)) : 0;
        if (i >= 1000 && env >= 0.5f * 0.6321f)
            return (i - 1000) * 1000 / SR;
    }
    return -1;
}
static void comp(void)
{
    static const float OLDV[4][4] = { { 0.6f, 4, 0.4f, 0.15f }, { 0.2f, 20, 0.1f, 0.5f }, { 0.9f, 2, 1, 0 }, { 0.4f, 8, 0.7f, 0.3f } };
    double d = 0, t1, t2, g0, g1, w;
    int i, k;
    for (k = 0; k < 4; k++)
        music(), d = fmax(d, against_old(IN_COMP, old_comp, OLDV[k], 4));
    ok("COMP as an old project has it (ATTACK 4 ms, KNEE 0, MIX 100 %, LOOK off) is the COMP it was, to the bit", d == 0, "most off %.2g over four settings", d);
    t1 = comp_env_ms((float)unexp(0.1, 100, 10)), t2 = comp_env_ms((float)unexp(0.1, 100, 1));
    ok("COMP ATTACK: 10 ms and 1 ms take as long to come 63 % of the way", fabs(t1 - 10) < 0.5 && fabs(t2 - 1) < 0.1, "%.2f ms and %.2f ms", t1, t2);
    /* KNEE: a steady level at the threshold, ratio 4: hard, nothing held back; a 12 dB knee, 12 / 8 x 0.75 = 1.125 dB */
    for (k = 0; k < 2; k++) {
        const float thr = 0.004f * powf(250.0f, 0.6f);
        defaults(IN_COMP), PV[1] = 4, PV[3] = 0, PV[5] = k ? 0.5f : 0;
        for (i = 0; i < S(0.5); i++)
            IL[i] = IR[i] = thr;
        run(0, S(0.5));
        *(k ? &g1 : &g0) = db(OL[S(0.5) - 1], thr);
    }
    ok("COMP KNEE 12 dB: at the threshold already 1.125 dB held back (none with no knee)", fabs(g0) < 0.01 && fabs(g1 + 1.125) < 0.02, "%.3f dB, and %.3f with no knee", g1, g0);
    /* MIX 50 %: half the sound as it came, half held back */
    defaults(IN_COMP), PV[0] = 0, PV[1] = 20, PV[3] = 0, PV[6] = 0.5f;
    for (i = 0; i < S(0.5); i++)
        IL[i] = IR[i] = 0.5f;
    run(0, S(0.5));
    w = 0.5 * (0.5 + 0.5 * KC->meter(ST));
    ok("COMP MIX 50 %: half of it as it came", fabs(OL[S(0.5) - 1] - w) < 1e-4, "%.4f (%.4f wanted)", OL[S(0.5) - 1], w);
    /* LOOK: the sound is 88 frames late, and a hit is held back from its start */
    defaults(IN_COMP), PV[0] = 1, PV[7] = 1, silence(), IL[1000] = IR[1000] = 0.5f, run(0, 4000);
    for (k = 0, i = 0; i < 4000; i++)
        if (OL[i] != 0) k = i;
    ok("COMP LOOK: the sound comes out 88 frames (2.0 ms) late", k == 1088, "at %d (went in at 1000)", k);
    {
        double over[2];
        for (k = 0; k < 2; k++) {
            defaults(IN_COMP), PV[0] = 0.5f, PV[1] = 20, PV[3] = 0, PV[4] = (float)unexp(0.1, 100, 1), PV[7] = (float)k;
            silence();
            for (i = 10000; i < 20000; i++)
                IL[i] = IR[i] = (float)(0.9 * sin(2 * M_PI * 1000 * i / SR));
            run(0, 30000);
            over[k] = peak(OL, 10000 + 88 * k, 10000 + 88 * k + 88);       /* the first 2 ms of the hit, as it comes out */
        }
        ok("COMP LOOK: the first 2 ms of a hit come through held back", over[1] < over[0] * 0.5, "peak %.3f (%.3f without)", over[1], over[0]);
    }
    /* LOOK switched off and on again: what its line held when it was last on is not played (a sine with it on, off, then
     * silence in with it on again: nothing out) */
    defaults(IN_COMP), PV[0] = 1, PV[7] = 1, silence();
    for (i = 0; i < 3000; i++)
        IL[i] = IR[i] = (float)(0.5 * sin(2 * M_PI * 440 * i / SR));
    run(0, 2000), PV[7] = 0, run(2000, 3000), PV[7] = 1, run(3000, 4000);
    ok("COMP LOOK switched on starts with its line empty: silence in, silence out (nothing of before)", peak(OL, 3000, 4000) == 0, "peak %.3f", peak(OL, 3000, 4000));
}

/* ------------------------------------------------------------------ 3. PULSE GATE */
static int onsets(const float *a, int from, int to, int *at, int max)      /* where it rises through a half */
{
    int i, n = 0;
    for (i = from + 1; i < to && n < max; i++)
        if (a[i - 1] < 0.5f && a[i] >= 0.5f)
            at[n++] = i;
    return n;
}
static void gate(void)
{
    static const int MAP[6] = { 1, 3, 5, 6, 7, 8 };
    double d = 0;
    int i, k, on[64], n;
    for (k = 0; k < 6; k++) {                           /* an old one at each of its six rates, on the new list */
        float v[4] = { (float)k, 0.8f, 0.4f, 0.2f };
        music(), defaults(IN_GATE);
        {
            float nv[7];
            memcpy(nv, PV, sizeof nv), nv[0] = (float)MAP[k], nv[1] = v[1], nv[2] = v[2], nv[3] = v[3];
            memcpy(PV, nv, sizeof nv), run(0, S(3)), memcpy(KL, OL, sizeof(float) * S(3));
        }
        memset(ST_, 0, sizeof ST_), memcpy(PV, v, sizeof v), run_with(old_gate, 0, S(3), 64);
        d = fmax(d, maxdiff(OL, KL, 0, S(3)));
    }
    ok("PULSE GATE as an old project has it (straight, no shift, every step) is the GATE it was at its six rates, to the bit", d == 0, "most off %.2g", d);
    /* PATTERN: every other step (0x5555); 1/16 at 120 is 5512.5 frames a pulse */
    defaults(IN_GATE), PV[1] = 1, PV[2] = 1, PV[3] = 0, PV[6] = 0x5555;
    for (i = 0; i < N; i++)
        IL[i] = IR[i] = 1;
    run(0, S(2.5));
    {
        double worst = 0;
        for (k = 0; k < 16; k++) {
            const double m = rms(OL, (int)(k * 5512.5 + 500), (int)(k * 5512.5 + 4500));
            worst = fmax(worst, (k & 1) ? m : 1 - m);
        }
        ok("PULSE GATE PATTERN: a step whose bit is 0 stays shut, the rest open (0x5555 over sixteen steps)", worst < 0.01, "most off %.4f", worst);
    }
    /* SWING 75 %: the second of each pair half a pulse late. WIDTH 5 %, SMOOTH 0 */
    defaults(IN_GATE), PV[1] = 1, PV[2] = 0, PV[3] = 0, PV[4] = 0.75f;
    run(0, S(1.5)), n = onsets(OL, 0, S(1.5), on, 64);
    {
        const double a = (on[2] - on[1]) / 5512.5, b = (on[3] - on[2]) / 5512.5;      /* odd to even, even to odd */
        ok("PULSE GATE SWING 75 %: every second pulse half a pulse late", n > 8 && fabs(a - 0.5) < 0.01 && fabs(b - 1.5) < 0.01, "pulses %.3f and %.3f apart (0.5 and 1.5)", a, b);
    }
    defaults(IN_GATE), PV[1] = 1, PV[2] = 0, PV[3] = 0, PV[5] = 1;     /* SHIFT +50 % */
    run(0, S(1)), n = onsets(OL, 0, S(1), on, 64);
    ok("PULSE GATE SHIFT +50 %: every pulse half a pulse late", n > 4 && fabs((on[0] - 0.5 * 5512.5) / SR * 1000) < 0.5 && fabs((on[1] - on[0]) / 5512.5 - 1) < 0.01,
       "the first at %.2f ms (%.2f wanted)", on[0] / SR * 1000, 0.5 * 5512.5 / SR * 1000);
    defaults(IN_GATE), PV[0] = 2, PV[1] = 1, PV[2] = 0, PV[3] = 0;    /* 1/8D: 0.375 s */
    run(0, S(2)), n = onsets(OL, 0, S(2), on, 64);
    ok("PULSE GATE 1/8D: a pulse every 0.375 s", n > 3 && fabs((on[2] - on[1]) / SR - 0.375) < 0.001, "%.4f s", (on[2] - on[1]) / SR);
}

/* ------------------------------------------------------------------ 4. REVERB in a chain */
static double kurt(const float *a, int from, int to)
{
    double m2 = 0, m4 = 0;
    int i;
    for (i = from; i < to; i++)
        m2 += (double)a[i] * a[i], m4 += pow(a[i], 4);
    m2 /= to - from, m4 /= to - from;
    return m4 / (m2 * m2 + 1e-30);
}
static const char *const FD_RVN[] = { "HALL", "ROOM", "PLATE", "CHAMBER", "STUDIO", "CLOUD", "CLASSIC" };
static void verb_as(int mode) { defaults(IN_REVERB), PV[4] = 1, PV[5] = 0, PV[6] = 0, PV[RVB_MODE] = (float)mode; }      /* LOCUT and MOD at nothing */
static void reverb(int mode)
{
    double a, b, k1, k2;
    verb_as(mode), g_wet = 1;
    silence(), sines(60, 0.3, 60, 0.3, 0, S(2)), run(0, S(2)), a = rms(OL, S(1), S(2));
    verb_as(mode), PV[5] = (float)unexp(20, 1000, 500), g_wet = 1;
    run(0, S(2)), b = rms(OL, S(1), S(2));
    ok("REVERB LOCUT at 500 Hz: a 60 Hz sound hardly goes into the room", db(b, a) < -20, "%s: %.1f dB", FD_RVN[mode], db(b, a));
    verb_as(mode), g_wet = 1;
    noise(0.3, 1);
    memset(IL + S(0.5), 0, sizeof(float) * (N - S(0.5))), memset(IR + S(0.5), 0, sizeof(float) * (N - S(0.5)));
    run(0, S(3)), memcpy(KL, OL, sizeof(float) * S(3));
    verb_as(mode), PV[6] = 1, g_wet = 1, run(0, S(3));
    a = rms(KL, S(0.6), S(2)), b = rms(OL, S(0.6), S(2));
    {
        static float D[N];
        int i;
        for (i = S(0.6); i < S(2); i++)
            D[i] = OL[i] - KL[i];
        ok("REVERB MOD moves the tail (as loud, not the same; a burst of noise)", fabs(db(b, a)) < 1.5 && db(rms(D, S(0.6), S(2)), a) > -15, "%s: %.2f dB, what moved %.1f dB under it", FD_RVN[mode], db(b, a), db(rms(D, S(0.6), S(2)), a));
    }
    verb_as(mode), g_wet = 1, silence(), IL[100] = IR[100] = 1, run(0, S(1));
    k1 = kurt(OL, 100, 100 + S(0.05)), k2 = kurt(OL, 100 + S(0.1), 100 + S(0.3));
    printf("     REVERB %s%s: the tail's kurtosis (3 is noise; more is grainier), 0-50 ms %.1f, 100-300 ms %.1f\n", FD_RVN[mode], RV_DENSE_NOTE, k1, k2);
}

/* ------------------------------------------------------------------ 5. FILTER */
static double gain_at(double hz)
{
    silence(), sines(hz, 0.1, hz, 0.1, 0, S(0.5)), memset(ST_, 0, sizeof ST_), run(0, S(0.5));
    return db(rms(OL, S(0.25), S(0.5)), rms(IL, S(0.25), S(0.5)));
}
static void filter(void)
{
    const float c1k = (float)unexp(30, 18000, 1000);
    double a, b, c, lo, hi, r0, r1;
    defaults(IN_FILTER), PV[0] = c1k, PV[1] = 0, PV[2] = 3;
    a = gain_at(1000), b = gain_at(100), c = gain_at(10000);
    ok("FILTER NOTCH takes 1 kHz away and leaves 100 Hz and 10 kHz", a < -40 && fabs(b) < 0.5 && fabs(c) < 0.5, "%.1f dB at 1 kHz, %.2f at 100 Hz, %.2f at 10 kHz", a, b, c);
    defaults(IN_FILTER), PV[0] = c1k, PV[1] = 0, lo = gain_at(4000);
    PV[3] = 1, hi = gain_at(4000), a = gain_at(1000), b = gain_at(250);
    ok("FILTER SLOPE 24: two octaves over the cutoff twice as far down as 12; a Butterworth's -3 dB at it", hi < 1.8 * lo && fabs(a + 3.01) < 0.3 && fabs(b) < 0.1,
       "%.1f dB at 4 kHz (%.1f with 12), %.2f at 1 kHz, %.2f at 250 Hz", hi, lo, a, b);
    /* the level held: white noise through LOW at 1 kHz, RESONANCE 0 and 100 % */
    defaults(IN_FILTER), PV[0] = c1k, PV[1] = 0, noise(0.3, 0), run(0, S(2)), r0 = rms(OL, S(0.5), S(2));
    defaults(IN_FILTER), PV[0] = c1k, PV[1] = 1, run(0, S(2)), r1 = rms(OL, S(0.5), S(2));
    ok("FILTER holds its level as RESONANCE rises: noise through it rises half as far in dB", db(r1, r0) < 9, "+%.1f dB at full RESONANCE (+%.1f without the hold)", db(r1, r0), db(r1, r0) + 20 * log10(pow(2 / 0.06, 0.25)));
    defaults(IN_FILTER), PV[4] = 1, silence(), sines(100, 0.5, 100, 0.5, 0, S(0.5)), run(0, S(0.5));
    a = db(goertzel(OL, S(0.2), 8820, 300), goertzel(OL, S(0.2), 8820, 100));
    ok("FILTER DRIVE bends the sound before it (a third harmonic)", a > -30, "the 3rd %.1f dB under the 1st", -a);
}

/* ------------------------------------------------------------------ 6. UTILITY */
static void utility(void)
{
    double worst = 0, c, hl;
    int k, i, at[2];
    for (k = -10; k <= 10; k++) {
        double p;
        defaults(IN_UTIL), PV[12] = 1, PV[9] = 0.5f + k / 20.0f;
        silence(), sines(300, 0.25, 300, 0.25, 0, S(0.2)), run(0, S(0.2));
        p = 10 * log10(pow(rms(OL, S(0.1), S(0.2)), 2) + pow(rms(OR, S(0.1), S(0.2)), 2));
        if (k == -10) hl = p;
        if (k == 0) c = p;
        worst = fmax(worst, fabs(p - 10 * log10(2 * pow(0.25, 2) / 2)));
    }
    ok("UTILITY PAN: a sound in the middle keeps its power wherever it is put", worst < 0.02, "most off %.3f dB, left to right", worst);
    (void)c, (void)hl;
    defaults(IN_UTIL), PV[9] = 0, silence(), sines(300, 0.25, 300, 0.25, 0, S(0.2)), run(0, S(0.2));
    ok("UTILITY BAL as it was: all the way left loses the right's half (-3 dB)", fabs(db(rms(OL, S(0.1), S(0.2)), 0.25 / sqrt(2)) ) < 0.01 && rms(OR, S(0.1), S(0.2)) == 0, 0);
    for (k = 0; k < 2; k++) {
        defaults(IN_UTIL), PV[13] = k ? 1.0f : 0.2f, silence(), IL[1000] = IR[1000] = 0.5f, run(0, 5000);
        for (at[k] = -1, i = 0; i < 5000; i++)
            if (OL[i] != 0 && OR[i] != 0) at[k] = i;
    }
    ok("UTILITY DELAY: 10 ms is 441 frames late, 50 ms 2205", at[0] == 1441 && at[1] == 3205, "%d and %d frames late", at[0] - 1000, at[1] - 1000);
}

/* ------------------------------------------------------------------ the engine's own, for the pictures */
#define T 6
static long g_frame;
static void engine(int kind)
{
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    {
        const fd_cmd k = { FC_ROUTE, 0, 0, -1, -1, -1, -1, PT_AUDIO_IN, FD_PORT(T, PT_AU_IN), 1, 0 };     /* (both sides as they are) */
        fd_reply r;
        fd_cmd_apply(&k, 0, 0, &r);
    }
    w_set(T, DV_MIX, MX_S1, 0), w_set(T, DV_MIX, MX_S2, 0);
    if (kind)
        w_insadd(T, -1, kind);
    g_frame = 0;
}
static void feed(double fl, double fr, double amp, int noisy, int frames)    /* the track's input: sines (or noise, the same both sides) */
{
    int k, n = 0;
    while (n < frames) {
        float *in = w_in();
        for (k = 0; k < 128; k++) {
            const double t = (double)(g_frame + k) / SR;
            in[k] = noisy ? amp * rnd() : (float)(amp * sin(2 * M_PI * fl * t));
            in[128 + k] = noisy ? in[k] : (float)(amp * sin(2 * M_PI * fr * t));
        }
        w_render(128);
        g_frame += 128, n += 128;
    }
}
static void width(void)
{
    const float *v;
    double want[2];
    int k;
    /* a 700 Hz sine, the same both sides, at full SPREAD: what the device alone makes of it, peak against peak .. */
    defaults(IN_WIDTH), PV[2] = 1, silence(), sines(700, 0.3, 700, 0.3, 0, S(2)), run(0, S(2));
    want[0] = db(peak(OL, S(1), S(2)), 0.3), want[1] = db(peak(OR, S(1), S(2)), 0.3);
    /* .. and what PEAK reads of it in a track's chain */
    engine(IN_WIDTH), w_set(T, DV_INS1, 2, 1);          /* SPREAD 100 % */
    w_fxview(T, 0, 0), feed(700, 700, 0.3, 0, S(3)), v = w_fxview(T, 0, 0);
    ok("WIDTH PEAK reads each side's peak against the input's, in dB (the view's [322] and [323])", v && v[0] == 3 + 2 * 160 && fabs(v[322] - want[0]) < 0.1 && fabs(v[323] - want[1]) < 0.1,
       "left %+.2f dB, right %+.2f dB (%+.2f and %+.2f)", v ? v[322] : 0, v ? v[323] : 0, want[0], want[1]);
    for (k = 0; k < 2; k++) {                           /* what it reads on noise, and on a spread of sines */
        engine(IN_WIDTH), w_set(T, DV_INS1, 2, 1), w_fxview(T, 0, 0);
        if (k == 0)
            feed(0, 0, 0.3, 1, S(3));
        else {
            int f;
            for (f = 100; f <= 3200; f *= 2)
                feed(f, f, 0.3, 0, S(0.5));
        }
        v = w_fxview(T, 0, 0);
        printf("     WIDTH PEAK at full SPREAD, %s: left %+.2f dB, right %+.2f dB\n", k ? "sines 100 Hz to 3.2 kHz, the peak held over them" : "white noise", v[322], v[323]);
    }
    engine(IN_WIDTH), w_fxview(T, 0, 0), feed(0, 0, 0.3, 1, S(2)), v = w_fxview(T, 0, 0);
    ok("WIDTH PEAK as it comes, a mono sound: 0 dB", v && fabs(v[322]) < 0.05 && fabs(v[323]) < 0.05, "%.3f and %.3f dB", v ? v[322] : 0, v ? v[323] : 0);
}
static void scope_shot(void)
{
    const float *v;
    float was;
    engine(IN_SCOPE), w_set(T, DV_INS1, SC_ONESHOT, 1);
    w_fxscope(T, 0), feed(441, 441, 0.5, 0, S(0.5)), v = w_fxscope(T, 0);
    was = v[1];
    feed(441, 441, 0.05, 0, S(0.5)), v = w_fxscope(T, 0);
    ok("SCOPE 1 SHOT: the sweep caught is held while the sound changes", fabs(was) < 0.5 && v[1] == was, "%.2f dB held (the sound now 20 dB under)", v[1]);
    w_set(T, DV_INS1, SC_ONESHOT, 0), v = w_fxscope(T, 0);
    ok("SCOPE 1 SHOT pressed again: the picture moves again", fabs(v[1] - was + 20) < 0.5, "%.2f dB", v[1]);
    w_set(T, DV_INS1, SC_ONESHOT, 1), w_fxscope(T, 0), feed(441, 441, 0.25, 0, S(0.2)), v = w_fxscope(T, 0);
    ok("SCOPE 1 SHOT on again catches the next sweep", fabs(v[1] - was + 6.02) < 0.5, "%.2f dB", v[1]);
    {
        int k, bad = 0;
        for (k = 0; k < SC_KINDS; k++) {
            const char *w = fd_sc_label(k, SC_SHAPE);
            bad += k >= 2 && !w;
        }
        ok("SCOPE: each kind names the values it gives a meaning of its own (ZOETROPE: PIXEL, MORPH, HITS)", !bad && !strcmp(fd_sc_label(SC_ZOE, SC_GAIN), "PIXEL") && !strcmp(fd_sc_label(SC_ZOE, SC_CHAN), "MORPH")
           && !strcmp(fd_sc_label(SC_ZOE, SC_TRIG), "HITS") && !fd_sc_label(0, SC_SPEED), 0);
    }
}
static void spectrum(void)
{
    const float *v, *f;
    int i, a = 0, b = 0;
    engine(IN_SPECTRUM), w_set(T, DV_INS1, 0, 4), w_set(T, DV_INS1, 12, 1);       /* BLOCK 16384, COMPARE L R */
    w_fxspect(T, 0, 128), feed(1000, 3000, 0.5, 0, S(1)), v = w_fxspect(T, 0, 128);
    for (i = 1; i < 128; i++) {
        if (v[6 + 128 + i] > v[6 + 128 + a]) a = i;
        if (v[6 + 384 + i] > v[6 + 384 + b]) b = i;
    }
    ok("SPECTRUM COMPARE L R: the left (1 kHz) and, after it, the right (3 kHz) as a second trace", v[5] == 1 && fabs(12 * log2(v[6 + a] / 1000)) < 1 && fabs(12 * log2(v[6 + b] / 3000)) < 1,
       "%.0f Hz and %.0f Hz", v[6 + a], v[6 + b]);
    f = w_fxview(T, 0, 128);
    ok("SPECTRUM COMPARE: the page's view carries the second trace", f && f[0] == 6 + 4 * 128 && f[1 + 6 + 384 + b] == v[6 + 384 + b], 0);
    w_set(T, DV_INS1, 12, 0), v = w_fxspect(T, 0, 128), f = w_fxview(T, 0, 128);
    ok("SPECTRUM COMPARE OFF: one trace, as it was", v[5] == 0 && f[0] == 6 + 3 * 128, 0);
}

/* ------------------------------------------------------------------ 7. ELASTICAT: FLANGER's SYNC, ECHO's TONE, RINGS' KEYS */
static void ecf(int k) { defaults(IN_ECF + k); }
static double lag_at(int from)                          /* the lag (frames) of the wet against the input, by correlation */
{
    double best = -1e30;
    int lag, bl = 0, i;
    for (lag = 0; lag < 300; lag++) {
        double s = 0;
        for (i = from; i < from + 1024; i++)
            s += (double)OL[i] * IL[i - lag];
        if (s > best) best = s, bl = lag;
    }
    return bl;
}
static double sweep_period(void)                        /* the sweep's period: where the lag, followed through time, best matches itself again */
{
    double lag[800], best = -1, c[800], m = 0;
    int i, n = 0, j, p;
    for (i = S(1); i + 1024 < S(7.8) && n < 800; i += 256)
        lag[n++] = lag_at(i);
    for (i = 0; i < n; i++)
        m += lag[i] / n;
    for (p = 40; p < n / 2; p++) {                      /* 0.23 s and up */
        double s = 0, a = 0, b = 0;
        for (j = 0; j + p < n; j++)
            s += (lag[j] - m) * (lag[j + p] - m), a += (lag[j] - m) * (lag[j] - m), b += (lag[j + p] - m) * (lag[j + p] - m);
        c[p] = s / sqrt(a * b + 1e-30), best = fmax(best, c[p]);
    }
    for (p = 41; p < n / 2 - 1; p++)                    /* the first peak nearly as high as the highest */
        if (c[p] >= c[p - 1] && c[p] >= c[p + 1] && c[p] > 0.9 * best) {
            const double a = c[p - 1], b = c[p], d = c[p + 1], off = 0.5 * (a - d) / (a - 2 * b + d);     /* (between two, by a parabola) */
            return (p + off) * 256 / SR;
        }
    return -1;
}
static void flanger(void)
{
    double p1, p2;
    ecf(8), PV[1] = 1, PV[4] = 1, PV[7] = 1;            /* DEPTH 100 %, MIX 100 %, SYNC: 1 BAR (2 s at 120) */
    noise(0.3, 0), run(0, N), p1 = sweep_period();
    ecf(8), PV[1] = 1, PV[4] = 1, PV[7] = 1, PV[8] = 11;     /* 1/2: 1 s */
    run(0, N), p2 = sweep_period();
    ok("FLANGER SYNC: a sweep a note length (1 BAR 2 s, 1/2 1 s at 120)", fabs(p1 - 2) < 0.05 && fabs(p2 - 1) < 0.05, "%.3f s and %.3f s", p1, p2);
}
static double lp_db(double hz)                          /* ECHO's wet at hz against at 30 Hz */
{
    double a, b;
    silence(), sines(30, 0.2, 30, 0.2, 0, S(2)), memset(ST_, 0, sizeof ST_), run(0, S(2)), a = rms(OL, S(1), S(2));
    silence(), sines(hz, 0.2, hz, 0.2, 0, S(2)), memset(ST_, 0, sizeof ST_), run(0, S(2)), b = rms(OL, S(1), S(2));
    return db(b, a);
}
static void echo(void)
{
    double g;
    float keep[FD_INSP];
    ecf(5), PV[2] = 0, PV[4] = 0, PV[6] = 1;            /* FEEDBACK 0, TONE at its bottom, MIX 100 % */
    memcpy(keep, PV, sizeof PV), g = lp_db(220);
    ok("ECHO's TONE reaches down to 220 Hz", fabs(g + 3.01) < 0.6, "%.2f dB at 220 Hz", g);
    {   /* CAT DELAY is ECHO at OFFSET 0, STEREO, WOBBLE 0: to the bit */
        double d;
        music();
        ecf(0), PV[0] = 8, PV[1] = 0.4f, PV[2] = 0.3f, PV[3] = 0.6f, run(0, S(3)), memcpy(KL, OL, sizeof(float) * S(3)), memcpy(KR, OR, sizeof(float) * S(3));
        ecf(5), PV[0] = 8, PV[1] = 0.5f, PV[2] = 0.4f, PV[3] = 0, PV[4] = 0.3f, PV[5] = 0, PV[6] = 0.6f, run(0, S(3));
        d = fmax(maxdiff(OL, KL, 0, S(3)), maxdiff(OR, KR, 0, S(3)));
        ok("CAT DELAY is ECHO with OFFSET 0, STEREO, WOBBLE 0, the same TONE, to the bit", d == 0, "most off %.2g", d);
    }
    (void)keep;
}
static void rings(void)
{
    double f[4];
    int i;
    for (i = 0; i < 4; i++) {
        ecf(15), PV[4] = 1, PV[5] = 1, PV[6] = i < 3 ? 1.0f : 0.0f;
        PV[1] = i == 1 || i == 3 ? 0.75f : i == 2 ? 0.25f : 0.5f;     /* FREQ: the note, an octave up, an octave down; KEYS off, its +50 % */
        g_key = i == 3 ? 0 : 57 + 1;                     /* A3, 220 Hz (none for the last) */
        silence();
        for (k_ = 0; k_ < S(1); k_++)
            IL[k_] = IR[k_] = 0.5f;
        run(0, S(1)), f[i] = zero_hz(OL, S(0.5), S(1));
    }
    ok("RINGS KEYS: the tone sits on the track's newest note, FREQ an octave either way of it", fabs(f[0] / 220 - 1) < 0.003 && fabs(f[1] / 440 - 1) < 0.003 && fabs(f[2] / 110 - 1) < 0.003,
       "%.1f, %.1f, %.1f Hz", f[0], f[1], f[2]);
    ecf(15), PV[4] = 1, PV[5] = 1, PV[6] = 1, PV[1] = 0.75f, g_key = 0, run(0, S(1));
    ok("RINGS KEYS with no note (or on a kit): FREQ's Hz, as with KEYS off", f[3] > 10 && zero_hz(OL, S(0.5), S(1)) == f[3], "%.1f Hz (%.1f with KEYS off)", zero_hz(OL, S(0.5), S(1)), f[3]);
}

/* ------------------------------------------------------------------ 8. an old project's, read back */
static void load(const char *txt)
{
    const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    char *copy = strdup(txt);
    fd_cmd_apply(&kk, copy, (int)strlen(copy), &r);
    free(copy);
}
/* a project holding one effect of type `type` saved now, its version made 1 and its "p" (and "blob") these */
static char *as_old(int kind, int type, const float *vals, int n, const int16_t *blob, int nb)
{
    static char out[1 << 17], p[4000], b[4000];
    char *txt, *at, find[40];
    const char *ver, *pp, *pend, *bb, *bend;
    int i;
    w_new(), w_insadd(1, -1, kind);
    txt = w_save();
    snprintf(find, sizeof find, "\"type\":%d,\"ver\":", type);
    at = txt ? strstr(txt, find) : 0;
    if (!at)
        return 0;
    p[0] = 0, b[0] = 0;
    for (i = 0; i < n; i++)
        if (vals[i] >= 0)
            snprintf(p + strlen(p), sizeof p - strlen(p), "%s\"%d\":%.9g", p[0] ? "," : "", i, vals[i]);
    for (i = 0; i < nb; i++)
        snprintf(b + strlen(b), sizeof b - strlen(b), "%s%d", i ? "," : "", blob[i]);
    ver = at + strlen(find), pp = strstr(ver, "\"p\":{"), pend = pp ? strchr(pp, '}') : 0;
    if (!pp || !pend)
        return 0;
    bb = nb ? strstr(pend, "\"blob\":[") : 0, bend = bb ? strchr(bb, ']') : 0;
    if (nb && (!bb || !bend))
        return 0;
    if (nb)
        snprintf(out, sizeof out, "%.*s1%.*s\"p\":{%s}%.*s\"blob\":[%s]%s", (int)(ver - txt), txt, (int)(pp - (ver + 1)), ver + 1, p, (int)(bb - (pend + 1)), pend + 1, b, bend + 1);
    else
        snprintf(out, sizeof out, "%.*s1%.*s\"p\":{%s}%s", (int)(ver - txt), txt, (int)(pp - (ver + 1)), ver + 1, p, pend + 1);
    return out;
}
/* a step's lock, a lane and a macro's ends on a value whose meaning moved (PULSE GATE's RATE, ECHO's TONE, BLACKHOLE's
 * GRAVITY) play in an old project what they played: moved as the device's own value is. A random source's amount
 * (a distance) stays; a project saved now is read back as it was */
static void moved_locks(void)
{
    static const int TY[3] = { DT_GATE, DT_ECF + 5, DT_ECF + 6 };
    fd_clip *c;
    uint32_t g, e, b;
    char *t, *at, find[40];
    int i, good = 1;
    const double tone = 0.001 + 0.999 * log(300.0 * pow(60.0, 0.5) / 220.0) / log(18000.0 / 220.0);
    w_new(), w_insadd(1, -1, IN_GATE), w_insadd(1, -1, IN_ECF + 5), w_insadd(1, -1, IN_ECF + 6);
    c = &P.t[1].clip[0], c->used = 1, g = P.t[1].id_ins[0], e = P.t[1].id_ins[1], b = P.t[1].id_ins[2];
    c->l[0] = (fd_lock){ 0, 0, g, 3 }, c->l[1] = (fd_lock){ 4, 0, g, 5 }, c->l[2] = (fd_lock){ 2, 4, e, 0.5f }, c->l[3] = (fd_lock){ 6, 1, b, 0.2f }, c->nl = 4;
    m_lmode_set(c, b, 1, LANE_GLIDE);
    P.t[1].map[0] = (fd_map){ b, 1, ML_MAC, 0, 0, 0.1f, 0.9f }, P.t[1].map[1] = (fd_map){ b, 1, ML_RND, 0, 0, 0.5f, 0.5f }, P.t[1].nmap = 2;
    t = w_save(), t = t ? strdup(t) : 0;
    if (t)                                              /* (the same project, read back: nothing moves) */
        load(t);
    c = &P.t[1].clip[0];
    good = t && c->nl == 4 && c->l[0].v == 3 && c->l[1].v == 5 && c->l[2].v == 0.5f && c->l[3].v == 0.2f && P.t[1].map[0].a == 0.1f;
    for (i = 0; t && i < 3; i++) {                      /* .. and as version 1 wrote it */
        snprintf(find, sizeof find, "\"type\":%d,\"ver\":", TY[i]);
        if ((at = strstr(t, find)) != 0)
            at[strlen(find)] = '1';
        else
            good = 0;
    }
    if (t)
        load(t), free(t);
    c = &P.t[1].clip[0];
    good = good && c->nl == 4 && c->l[0].v == 6 && c->l[1].v == 8;         /* old 3 (1/16) is 1/16 now, old 5 (1/32) 1/32 */
    good = good && fabs(c->l[2].v - tone) < 1e-4;
    good = good && fabs(c->l[3].v - (ECF_GRAV_SHORT + (1 - ECF_GRAV_SHORT) * 0.2)) < 1e-5 && c->nlm == 1;
    good = good && P.t[1].nmap == 2 && fabs(P.t[1].map[0].a - (ECF_GRAV_SHORT + (1 - ECF_GRAV_SHORT) * 0.1)) < 1e-5 && fabs(P.t[1].map[0].b - (ECF_GRAV_SHORT + (1 - ECF_GRAV_SHORT) * 0.9)) < 1e-5;
    good = good && P.t[1].map[1].a == 0.5f;
    ok("in an old project a lock, a lane and a macro on a value whose meaning moved play what they played: PULSE GATE's RATE 3 and 5 to 6 and 8, ECHO's TONE and BLACKHOLE's GRAVITY the same Hz and time; a random amount stays; a new project is read back unmoved",
       good, "RATE %.0f %.0f, TONE %.4f (%.4f), GRAVITY %.4f, macro %.3f..%.3f, random %.2f", c->l[0].v, c->l[1].v, c->l[2].v, tone, c->l[3].v, P.t[1].map[0].a, P.t[1].map[0].b, P.t[1].map[1].a);
}
static void old_projects(void)
{
    char *t;
    {   /* DRIVE: AUTO off, as loud as it was; a new one with it on */
        static const float D[4] = { 0.4f, 0.8f, 1, 0.7f };
        float got;
        t = as_old(IN_DRIVE, DT_DRIVE, D, 4, 0, 0), load(t ? t : ""), got = P.t[1].insp[0][5];
        w_new(), w_insadd(1, -1, IN_DRIVE);
        ok("an old DRIVE has AUTO off (and SOFT, 2X off); a new one comes with AUTO on", t && got == 0 && P.t[1].insp[0][5] == 1, "old %.0f, new %.0f", got, P.t[1].insp[0][5]);
    }
    {   /* PULSE GATE: each old RATE keeps its length */
        static const int MAP[6] = { 1, 3, 5, 6, 7, 8 };
        int k, bad = 0;
        for (k = 0; k < 6; k++) {
            const float G[4] = { (float)k, 1, 0.5f, 0.15f };
            t = as_old(IN_GATE, DT_GATE, G, 4, 0, 0), load(t ? t : "");
            bad += !t || P.t[1].insp[0][0] != MAP[k] || P.t[1].insp[0][6] != 65535 || P.t[1].insp[0][4] != 0.5f;
        }
        ok("an old GATE opens as PULSE GATE, each RATE where its length now is, straight, every step", !bad && !strcmp(dev_insert(IN_GATE)->name, "PULSE GATE"), "%d wrong", bad);
    }
    {   /* EQ 8: each band's kind */
        int16_t b[FD_MBLOB];
        int k, bad = 0;
        static const int16_t WANT[8] = { E8T_LC12, E8T_LC48, E8T_LSH, E8T_BELL, E8T_NOTCH, E8T_HSH, E8T_HC12, E8T_HC48 };
        x_blob_init(IN_EQ8, b);
        for (k = 0; k < 16; k++)
            b[E8_B(k, E8_TYPE)] = (int16_t)(k & 7), b[E8_B(k, E8_ON)] = 1;      /* version 1's numbers: 0 LOW CUT 12 .. 7 HIGH CUT 48 */
        t = as_old(IN_EQ8, DT_EQ8, (const float[]){ -1 }, 0, b, E8_N), load(t ? t : "");
        for (k = 0; k < 16; k++)
            bad += P.t[1].iblob[0][E8_B(k, E8_TYPE)] != WANT[k & 7];
        ok("an old EQ 8's bands keep their kinds (LOW CUT 48 is 2 now, HIGH CUT 48 9)", t && !bad, "%d of 16 wrong", bad);
    }
    {   /* ECHO: TONE keeps its Hz */
        static const float E[8] = { 8, 0.5f, 0, 0, 0.3f, 0, 1, 0 };
        double hz = 300 * pow(60, 0.3), g;
        t = as_old(IN_ECF + 5, DT_ECF + 5, E, 8, 0, 0), load(t ? t : "");
        ecf(5);
        memcpy(PV, P.t[1].insp[0], sizeof(float) * 8);
        g = lp_db(hz);
        ok("an old ECHO keeps its TONE in Hz (30 % was 1025 Hz)", t && fabs(g + 3.01) < 0.6, "%.2f dB at %.0f Hz (TONE %.4f now)", g, hz, PV[4]);
    }
    {   /* the rest come as they were: the new values at their neutral */
        static const float C[4] = { 0.6f, 4, 0.4f, 0.15f };
        t = as_old(IN_COMP, DT_COMP, C, 4, 0, 0), load(t ? t : "");
        ok("an old COMP: ATTACK 4 ms, no KNEE, MIX 100 %, LOOK off", t && fabs(expmap(0.1, 100, P.t[1].insp[0][4]) - 4) < 0.001 && P.t[1].insp[0][5] == 0 && P.t[1].insp[0][6] == 1 && P.t[1].insp[0][7] == 0, 0);
    }
}

/* ------------------------------------------------------------------ 10. KEY: DUCK and COMP listening to another track
 * (core/fx.c, the keys). The input's left is a kick, a 1 kHz burst 100 ms long every half second, heard by the kick's
 * track, whose fader is down: only what it keys is heard. The input's right is a quiet bass (110 Hz), heard by the
 * bass's track, which holds the effect. What comes out is the bass alone, held back where the kick hits */
static float g_kamp = 0.8f;
static void route(int t, int side)
{
    const fd_cmd k = { FC_ROUTE, 0, 0, -1, -1, -1, -1, PT_AUDIO_IN, FD_PORT(t, PT_AU_IN), 1, (float)side };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
}
static void keyed(int bass_t, int kick_t, int kind)
{
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    route(kick_t, 1), route(bass_t, 2);
    w_set(kick_t, DV_MIX, MX_S1, 0), w_set(kick_t, DV_MIX, MX_S2, 0), w_set(bass_t, DV_MIX, MX_S1, 0), w_set(bass_t, DV_MIX, MX_S2, 0);
    w_set(kick_t, DV_MIX, MX_LEVEL, 0);
    if (kind)
        w_insadd(bass_t, -1, kind);
    g_frame = 0;
}
static double kick_at(long f) { const double t = f / SR; return fmod(t, 0.5) < 0.1 ? g_kamp * sin(2 * M_PI * 1000 * t) : 0; }
static void play_to(double secs)                        /* to that time, what comes out (the left) into OL */
{
    while (g_frame < S(secs)) {
        float *in = w_in();
        const float *o;
        int k;
        for (k = 0; k < 128; k++)
            in[k] = (float)kick_at(g_frame + k), in[128 + k] = (float)(0.05 * sin(2 * M_PI * 110 * (g_frame + k) / SR));
        o = w_render(128);
        for (k = 0; k < 128 && g_frame + k < N; k++)
            OL[g_frame + k] = o[k];
        g_frame += 128;
    }
}
static double dip(void)                                 /* the bass where the kick hits against where it does not, over the hits from 1 s to 3 s */
{
    double a = 0, b = 0;
    int c;
    for (c = 2; c < 6; c++)
        a += rms(OL, S(c * 0.5 + 0.04), S(c * 0.5 + 0.095)), b += rms(OL, S(c * 0.5 + 0.3), S(c * 0.5 + 0.48));
    return a / b;
}
static int onset(int from)                              /* the first frame from `from` on with a sound */
{
    int i;
    for (i = from; i < from + S(0.05); i++)
        if (fabs(OL[i]) > 1e-3)
            return i;
    return -1;
}
#define DUCK (IN_ECF + 11)
static void duck_keyed(int bass_t, int kick_t, float amount, int hear)
{
    keyed(bass_t, kick_t, DUCK);
    w_set(bass_t, DV_INS1, 0, amount), w_set(bass_t, DV_INS1, 2, 0), w_set(bass_t, DV_INS1, 3, 0);    /* AMOUNT, ATTACK 1 ms, RELEASE 50 ms */
    w_set(bass_t, DV_INS1, 5, (float)(kick_t + 1)), w_set(bass_t, DV_INS1, 6, (float)hear);
}
static const float *kbuf(int which, int ch) { (void)which, (void)ch; return KL; }
static double proc_us(const fd_fxctx *x)                /* a block of 128 through what defaults() set up, in us */
{
    struct timespec a, b;
    int i, j;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (j = 0; j < 20; j++)
        for (i = 0; i + 128 <= S(2); i += 128) {
            memcpy(OL + i, IL + i, 128 * sizeof(float)), memcpy(OR + i, IR + i, 128 * sizeof(float));
            KC->process(ST, PV, x, OL + i, OR + i, 128);
        }
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3) / (20.0 * (S(2) / 128));
}
static void keys(void)
{
    double r1, r2, c1, c2, base, lv[2];
    int late[3], k, i;
    /* DUCK: the bass dips by AMOUNT on each kick (the kick loud enough to fill SENS: the gain is 1 - AMOUNT) */
    duck_keyed(6, 5, 0.5f, 0), play_to(3.2), r1 = dip();
    duck_keyed(6, 5, 0.8f, 0), play_to(3.2), r2 = dip();
    ok("DUCK KEY T6: the bass on track 7 dips by AMOUNT on each kick (50 %: to 0.50, 80 %: to 0.20)", fabs(r1 - 0.5) < 0.04 && fabs(r2 - 0.2) < 0.04,
       "to %.3f (%.1f dB) and %.3f (%.1f dB)", r1, 20 * log10(r1), r2, 20 * log10(r2));
    keyed(6, 5, DUCK), w_set(6, DV_INS1, 0, 0.8f), w_set(6, DV_INS1, 2, 0), w_set(6, DV_INS1, 3, 0), play_to(3.2), base = dip();
    ok("DUCK KEY THIS on the same: the quiet bass ducks only itself, steadily: no dip at the kicks", fabs(base - 1) < 0.03, "%.3f", base);
    /* the key's level for the page: x_fx_view's [1], near the kick's peak in a hit, near nothing before the next */
    duck_keyed(6, 5, 0.5f, 0), play_to(2.06), lv[0] = w_fxview(6, 0, 0)[1], play_to(2.48), lv[1] = w_fxview(6, 0, 0)[1];
    ok("DUCK: the key's level for the page (x_fx_view [1]) follows the kick: up in a hit, down between", w_fxview(6, 0, 0)[0] == 2 && fabs(lv[0] - g_kamp) < 0.05 && lv[1] < 0.05,
       "%.3f in a hit (the kick peaks at %.1f), %.3f before the next", lv[0], g_kamp, lv[1]);
    /* HEAR: the key alone: nothing between the kicks, the kick on them */
    duck_keyed(6, 5, 0.5f, 1), play_to(3.2);
    for (r1 = r2 = 0, k = 2; k < 6; k++)
        r1 += rms(OL, S(k * 0.5 + 0.04), S(k * 0.5 + 0.095)) / 4, r2 += rms(OL, S(k * 0.5 + 0.3), S(k * 0.5 + 0.48)) / 4;
    ok("DUCK HEAR: the key alone is heard (the kick on its hits, nothing between them, no bass)", r1 > 0.1 && r2 < 1e-6, "%.3f on the hits, %.2g between", r1, r2);
    /* a key from a track played later in the stretch is a stretch (64 frames) late: the kick on 7, the bass on 6. Heard
     * by HEAR, the key itself: where the kick begins in what comes out */
    keyed(6, 5, 0), w_set(5, DV_MIX, MX_LEVEL, 0.8f), w_set(6, DV_MIX, MX_LEVEL, 0), play_to(2.1), late[2] = onset(S(2.0)) - S(2.0);     /* the kick heard as it is: the input's own way through */
    for (k = 0; k < 2; k++) {
        if (k) duck_keyed(5, 6, 0.8f, 1); else duck_keyed(6, 5, 0.8f, 1);
        play_to(2.1);
        late[k] = onset(S(2.0)) - S(2.0);
    }
    ok("DUCK: a key from a track played before this one comes at once, one played after it 64 frames (1.5 ms) late", late[0] == late[2] && late[1] - late[0] == 64,
       "the kick comes out %d frames after it went in (a track before), %d (a track after; %d heard as it is)", late[0], late[1], late[2]);
    /* COMP: the hold worked out from the key's level. THRESH 0.1, RATIO 4: a key at 0.8, (0.8 / 0.1)^-0.75 = 0.210; at 0.4, 0.354 */
    for (k = 0; k < 2; k++) {
        g_kamp = k ? 0.4f : 0.8f;
        keyed(6, 5, IN_COMP);
        w_set(6, DV_INS1, 0, (float)(log(25.0) / log(250.0))), w_set(6, DV_INS1, 1, 4), w_set(6, DV_INS1, 8, 6);
        play_to(3.2);
        *(k ? &c2 : &c1) = dip();
    }
    g_kamp = 0.8f;
    ok("COMP KEY T6: the quiet bass (under THRESH) held back by the kick's level, RATIO 4 (0.210 at 0.8, 0.354 at 0.4)", fabs(c1 - 0.210) < 0.03 && fabs(c2 - 0.354) < 0.04,
       "%.3f and %.3f", c1, c2);
    keyed(6, 5, IN_COMP), w_set(6, DV_INS1, 0, (float)(log(25.0) / log(250.0))), w_set(6, DV_INS1, 1, 4), play_to(3.2), base = dip();
    ok("COMP KEY THIS on the same: the bass alone, under THRESH, untouched", fabs(base - 1) < 0.01, "%.4f", base);
    keyed(6, 5, IN_COMP), w_set(6, DV_INS1, 8, 6), play_to(2.06), lv[0] = w_fxview(6, 0, 0)[1];
    ok("COMP: the key's level for the page (x_fx_view [1])", w_fxview(6, 0, 0)[0] == 2 && fabs(lv[0] - g_kamp) < 0.05, "%.3f in a hit", lv[0]);
    /* THIS, as old projects have it: whatever the context offers, to the bit what it was */
    for (k = 0; k < 2; k++) {
        const int kind = k ? IN_COMP : DUCK;
        const fd_fxctx a = { 44100, 120, 0, 0, BL, 0, 0, 0, { 0, 0 } }, b = { 44100, 120, 0, 0, BL, 0, 7, kbuf, { KL, KL } };
        double d = 0;
        music();
        for (i = 0; i < N; i++)
            KL[i] = (float)(0.9 * rnd());
        defaults(kind), run_with(KC->process, 0, S(3), 64), memcpy(KR, OL, sizeof(float) * (size_t)S(3));
        defaults(kind);
        for (i = 0; i < S(3); i += 64) {
            memcpy(OL + i, IL + i, 64 * sizeof(float)), memcpy(OR + i, IR + i, 64 * sizeof(float));
            KC->process(ST, PV, &b, OL + i, OR + i, 64);
        }
        for (i = 0; i < S(3); i++)
            d = fmax(d, fabs(OL[i] - KR[i]));
        ok(k ? "COMP KEY THIS (as an old project has it) with a key on offer: to the bit as before" : "DUCK KEY THIS, HEAR OFF (as an old project has it) with a key on offer: to the bit as before", d == 0, "most off %.2g", d);
        (void)a;
    }
    /* keyed to itself, two keyed to each other, the returns keyed to themselves and to a track: no fault, all finite */
    {
        double m = 0;
        int bad = 0;
        keyed(6, 5, DUCK), w_set(6, DV_INS1, 5, 7);                                     /* itself */
        w_insadd(6, -1, IN_COMP), w_set(6, DV_INS2, 8, 6);                              /* .. and its COMP the kick's */
        w_insadd(5, -1, IN_COMP), w_set(5, DV_INS1, 8, 7), w_insadd(5, -1, DUCK), w_set(5, DV_INS2, 5, 7);     /* the kick's keyed to the bass, which is keyed to it */
        w_set(5, DV_MIX, MX_LEVEL, 0.7f), w_set(5, DV_MIX, MX_S1, 0.5f), w_set(6, DV_MIX, MX_S2, 0.5f);
        K(FC_RETURN_SET, -1, -1, -1, 0, 16 + DUCK, 0, 0), K(FC_RETURN_SET, -1, -1, -1, 1, 16 + IN_COMP, 0, 0);
        P.retp[0][5] = 9, P.retp[0][6] = 1, P.retp[1][8] = 10;                          /* R1 keyed to itself and heard; R2 to R1, played before it */
        x_settle();
        play_to(4.0);
        for (i = 0; i < S(4.0); i++)
            bad += !(OL[i] == OL[i]) || fabs(OL[i]) > 100, m = fmax(m, fabs(OL[i]));
        ok("KEY: a track keyed to itself, two keyed to each other, the returns keyed to themselves and each other: no fault", !bad && m > 0.01, "peak %.3f, %d frames not a number", m, bad);
    }
    /* SPECTRUM COMPARE PRE: a SPECTRUM first in the chain, a FILTER, a SPECTRUM with COMPARE PRE: its second trace is the first one's */
    {
        const float *a, *b;
        double d = 0, cut = 0;
        engine(IN_SPECTRUM), w_insadd(T, -1, IN_FILTER), w_insadd(T, -1, IN_SPECTRUM);
        w_set(T, DV_INS2, 0, 0.05f), w_set(T, DV_INS3, 12, 2);
        w_fxspect(T, 0, 128), w_fxspect(T, 2, 128), feed(3000, 3000, 0.5, 0, S(1));
        a = w_fxspect(T, 0, 128), b = w_fxspect(T, 2, 128);
        for (i = 0; i < 128; i++) {
            d = fmax(d, fabs(a[6 + 128 + i] - b[6 + 384 + i]));
            if (fabs(12 * log2(b[6 + i] / 3000)) < 0.5) cut = b[6 + 384 + i] - b[6 + 128 + i];
        }
        ok("SPECTRUM COMPARE PRE: the second trace is the sound before the chain (a SPECTRUM put first sees the same)", b[5] == 1 && d < 0.01 && cut > 20,
           "most off %.3g dB; at 3 kHz the FILTER between took %.1f dB", d, cut);
        ok("SPECTRUM COMPARE PRE: the page's view carries it", w_fxview(T, 2, 128)[0] == 6 + 4 * 128, 0);
    }
    /* what a key costs here: a block of 128 through DUCK and COMP, THIS and keyed */
    {
        const fd_fxctx a = { 44100, 120, 0, 0, BL, 0, 0, 0, { 0, 0 } }, b = { 44100, 120, 0, 0, BL, 0, 7, kbuf, { KL, KL } };
        double u[4];
        music();
        for (k = 0; k < 4; k++) {
            defaults(k < 2 ? DUCK : IN_COMP);
            if (k & 1) PV[k < 2 ? 5 : 8] = 6;
            u[k] = proc_us(k & 1 ? &b : &a);
        }
        printf("     KEY's cost here, a block of 128: DUCK %.2f us, keyed %.2f; COMP %.2f us, keyed %.2f\n", u[0], u[1], u[2], u[3]);
    }
}

/* ------------------------------------------------------------------ 9. what it costs: a block of 128, here */
static double block_us(int kind, int id, float v, int wet)
{
    struct timespec a, b;
    int i;
    defaults(kind), g_wet = wet, music();
    if (id >= 0)
        PV[id] = v;
    run(0, S(0.2));
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (i = 0; i < 20; i++)
        run_with(KC->process, 0, S(2), 128);
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3) / (20.0 * S(2) / 128);
}
static void cost(void)
{
    printf("     cost here, a block of 128: DRIVE %.2f us, with 2X %.2f; COMP %.2f, with LOOK %.2f; REVERB%s %.2f, with MOD %.2f\n",
           block_us(IN_DRIVE, -1, 0, 0), block_us(IN_DRIVE, 6, 1, 0), block_us(IN_COMP, -1, 0, 0), block_us(IN_COMP, 7, 1, 0), RV_DENSE_NOTE, block_us(IN_REVERB, -1, 0, 0), block_us(IN_REVERB, 6, 1, 0));
}

/* ------------------------------------------------------------------ 11. the effects retired after the review, and
 * the one CHORUS (docs/mockups/fx/NOTES.md). Each retired kind in an old project opens as what replaced it, and the two
 * are played against each other on the same sound, the old kind's code kept for that; a lock, a lane and a mapping on
 * its values follow. The new CHORUS: VOICE, FDBK, TONE, WIDTH measured, an old one against the chorus it was (its
 * straight-line read written out here) */
static char *old_now(int type, const float *vals, int n)    /* the project as it is now, its first device of `type` made version 1 with these values */
{
    static char out[1 << 17], p[4000];
    char *txt = w_save(), *at, find[40];
    const char *ver, *pp, *pend;
    int i;
    snprintf(find, sizeof find, "\"type\":%d,\"ver\":", type);
    at = txt ? strstr(txt, find) : 0;
    if (!at)
        return 0;
    p[0] = 0;
    for (i = 0; i < n; i++)
        if (vals[i] >= 0)
            snprintf(p + strlen(p), sizeof p - strlen(p), "%s\"%d\":%.9g", p[0] ? "," : "", i, vals[i]);
    ver = at + strlen(find), pp = strstr(ver, "\"p\":{"), pend = pp ? strchr(pp, '}') : 0;
    if (!pp || !pend)
        return 0;
    snprintf(out, sizeof out, "%.*s1%.*s\"p\":{%s}%s", (int)(ver - txt), txt, (int)(pp - (ver + 1)), ver + 1, p, pend + 1);
    return out;
}
static float VOLD[FD_INSP], VNEW[FD_INSP];
static int g_mono;                                      /* play_one: the music the same on both sides */
static void play_one(int kind, const float *v, float *l, float *r, int to)     /* music through one kind with these values, from a fresh state */
{
    defaults(kind), memcpy(PV, v, sizeof PV), g_rng = 12345, music();
    if (g_mono)
        memcpy(IR, IL, sizeof IL);
    run(0, to);
    memcpy(l, OL, sizeof(float) * (size_t)to), memcpy(r, OR, sizeof(float) * (size_t)to);
}
/* the old kind with VOLD against the new with VNEW: the most a frame differs, and the difference's level against the
 * old sound's (dB), from `from`; the two levels' difference (dB) into *lv */
static double versus(int ok_, int nk, int from, int to, double *rel, double *lv)
{
    double d, s = 0, e = 0;
    int i;
    play_one(ok_, VOLD, KL, KR, to);
    play_one(nk, VNEW, OL, OR, to);
    d = fmax(maxdiff(OL, KL, from, to), maxdiff(OR, KR, from, to));
    for (i = from; i < to; i++)
        s += (double)KL[i] * KL[i] + (double)KR[i] * KR[i], e += ((double)OL[i] - KL[i]) * (OL[i] - KL[i]) + ((double)OR[i] - KR[i]) * (OR[i] - KR[i]);
    *rel = 10 * log10((e + 1e-30) / (s + 1e-30));
    *lv = db(rms(OL, from, to) + rms(OR, from, to), rms(KL, from, to) + rms(KR, from, to));
    return d;
}
static int retired_one(int kind, int type, const float *v, int n, int want)       /* an old project with one, read back: 1 when it is `want` now */
{
    char *t;
    w_new(), w_insadd(1, -1, kind);
    t = old_now(type, v, n);
    defaults(kind), memcpy(VOLD, PV, sizeof VOLD);
    memcpy(VOLD, v, sizeof(float) * (size_t)n);
    load(t ? t : "");
    memcpy(VNEW, P.t[1].insp[0], sizeof VNEW);
    return t && P.t[1].ins[0] == want && m_insert_n(&P.t[1]) == 1;
}
/* the chorus as it was before the review: two taps a side read in a straight line between frames */
static struct { float buf[2][2048], ph; int w; } OCH;
static void old_chorus(void *st, const float *p, const fd_fxctx *x, float *l, float *r, int n)
{
    const float rate = (float)expmap(0.05, 6, p[0]), depth = p[1] * 300.0f, gain = x->wet_only ? p[2] * p[2] * 1.5625f : p[2] * p[2];
    int i, c;
    (void)st;
    for (i = 0; i < n; i++) {
        const float in[2] = { l[i], r[i] };
        OCH.ph += rate / 44100;
        if (OCH.ph >= 1) OCH.ph -= 1;
        OCH.buf[0][OCH.w] = in[0], OCH.buf[1][OCH.w] = in[1];
        for (c = 0; c < 2; c++) {
            const float d = 400.0f + depth * (1 + sinf(2 * (float)M_PI * (OCH.ph + (float)c * 0.25f))), rp = (float)OCH.w - d + 2048;
            const int i0 = (int)rp;
            const float fr = rp - (float)i0, y = OCH.buf[c][i0 & 2047] + (OCH.buf[c][(i0 + 1) & 2047] - OCH.buf[c][i0 & 2047]) * fr;
            (c ? r : l)[i] = x->wet_only ? y * gain : in[c] + y * gain;
        }
        OCH.w = (OCH.w + 1) & 2047;
    }
}
static int peaks(const float *a, int from, int to, double thr)     /* how many separate bursts over thr (a burst ends 8 frames under it) */
{
    int i, n = 0, quiet = 99;
    for (i = from; i < to; i++) {
        if (fabs(a[i]) > thr) {
            n += quiet > 8;
            quiet = 0;
        } else
            quiet++;
    }
    return n;
}
#define CHR (log(1000.0 / 400) / log(45.0))             /* TONE at 1 kHz */
static void retired(void)
{
    double d, rel, lv;
    char *t;
    int okk;
    {   /* none of the five in any list a person adds from: the catalog the page lists from, and the Move's (r_retired) */
        const char *cat = w_catalog();
        static const char *const GONE[5] = { "\"name\":\"CAT DELAY\",\"say", "\"name\":\"CAT LOFI\",\"say", "\"name\":\"CAT COMP\",\"say", "\"name\":\"CAT CHOR\",\"say", "\"name\":\"TREMOLO\",\"say" };
        int k, in = 0;
        for (k = 0; k < 5; k++)
            in += strstr(cat, GONE[k]) != 0;
        ok("the five retired kinds are in no list: not in the catalog, r_retired for the Move's lists", !in && r_retired(IN_TREM) && r_retired(IN_ECF + 0) && r_retired(IN_ECF + 2) && r_retired(IN_ECF + 3)
           && r_retired(IN_ECF + 7) && !r_retired(IN_CHORUS) && !r_retired(IN_ECF + 5) && strstr(cat, "\"name\":\"ECHO\"") && strstr(cat, "{\"kind\":17,\"name\":\"CAT DELAY\""), "%d of them listed", in);
    }
    {   /* CAT DELAY: ECHO, OFFSET 0, STEREO, WOBBLE 0, to the bit */
        static const float V[4] = { 6, 0.55f, 0.3f, 0.7f };
        okk = retired_one(IN_ECF + 0, DT_ECF + 0, V, 4, IN_ECF + 5);
        d = versus(IN_ECF + 0, IN_ECF + 5, 0, S(3), &rel, &lv);
        ok("an old CAT DELAY opens as ECHO (OFFSET 0, STEREO, WOBBLE 0, its TIME FEEDBACK TONE MIX) and sounds the same, to the bit", okk && d == 0 && VNEW[1] == 0.5f && VNEW[3] == 0 && VNEW[5] == 0,
           "most off %.2g", d);
    }
    {   /* CAT COMP: COMP */
        static const float V[6] = { 0.3f, 0.5f, 0.2f, 0.6f, 0.2f, 1 };
        double rel2, lv2, d2;
        double relm, lvm;
        okk = retired_one(IN_ECF + 3, DT_ECF + 3, V, 6, IN_COMP);
        g_mono = 1, versus(IN_ECF + 3, IN_COMP, S(0.5), S(3), &relm, &lvm), g_mono = 0;
        d = versus(IN_ECF + 3, IN_COMP, S(0.5), S(3), &rel, &lv);
        ok("an old CAT COMP opens as COMP, its threshold, ratio (nearest whole), times, make-up and MIX carried", okk && fabs(0.004 * pow(250, VNEW[0]) - (0.02 + 0.98 * 0.3)) < 1e-4 && VNEW[1] == 4 && VNEW[6] == 1
           && fabs(expmap(0.1, 100, VNEW[4]) - 1000 * 0.0005 * pow(200, (0.2 - 0.001) / 0.999) / 4.6051702) < 1e-3 && fabs(pow(16, VNEW[3]) - 1.6) < 1e-4,
           "THRESH %.3f, RATIO %.0f, ATTACK %.2f ms, RELEASE %.1f ms, GAIN x%.2f", 0.004 * pow(250, VNEW[0]), VNEW[1], expmap(0.1, 100, VNEW[4]), expmap(20, 1000, VNEW[2]), pow(16, VNEW[3]));
        {
            static const float V2[6] = { 38 / 127.0f, 25 / 127.0f, 13 / 127.0f, 38 / 127.0f, 0, 0.5f };    /* as it came: MIX 50 % */
            retired_one(IN_ECF + 3, DT_ECF + 3, V2, 6, IN_COMP);
            d2 = versus(IN_ECF + 3, IN_COMP, S(0.5), S(3), &rel2, &lv2);
        }
        ok("  .. and sounds near it: the same sound both sides, MIX 100 %, the level within 0.5 dB (it heard half of left and right, COMP the louder side: two unlike sides it held back less)", okk && fabs(lvm) < 0.5,
           "alike sides: level %+.2f dB, difference %.1f dB under it; unlike sides: %+.2f dB, %.1f dB under; as it came (MIX 50 %%, its +3 dB): %+.2f dB, %.1f dB under", lvm, -relm, lv, -rel, lv2, -rel2);
        (void)d, (void)d2;
    }
    {   /* CAT LOFI: LOFI, BITS and RATE */
        static const float V[3] = { 7 / 23.0f, 0.4f, 1 };     /* 8 bits, 4.7 kHz, MIX 100 % */
        okk = retired_one(IN_ECF + 2, DT_ECF + 2, V, 3, IN_LOFI);
        d = versus(IN_ECF + 2, IN_LOFI, S(0.5), S(3), &rel, &lv);
        ok("an old CAT LOFI opens as LOFI: BITS to the nearest, RATE the same Hz, the rest of LOFI at nothing", okk && VNEW[0] == 8 && fabs(44100 * pow(0.01, VNEW[2]) - 1000 * pow(48, 0.4)) < 1 && VNEW[1] == 0 && VNEW[3] == 0 && VNEW[5] == 0 && VNEW[6] == 0,
           "BITS %d, %.0f Hz; MIX 100 %%: level %+.2f dB, difference %.1f dB under it", 16 - (int)VNEW[0], 44100 * pow(0.01, VNEW[2]), lv, -rel);
        {
            static const float V2[3] = { 7 / 23.0f, 0.4f, 0.5f };
            double rel2, lv2;
            retired_one(IN_ECF + 2, DT_ECF + 2, V2, 3, IN_LOFI);
            versus(IN_ECF + 2, IN_LOFI, S(0.5), S(3), &rel2, &lv2);
            ok("  .. its MIX has nowhere to go (LOFI has none, and no new knobs): at MIX 50 % the dry sound is lost", 1, "level %+.2f dB, difference %.1f dB under it", lv2, -rel2);
        }
    }
    {   /* CAT CHOR: CHORUS */
        static const float V[5] = { 0.4f, 0.4f, 0.7f, 0.6f, 0.4f };
        okk = retired_one(IN_ECF + 7, DT_ECF + 7, V, 5, IN_CHORUS);
        d = versus(IN_ECF + 7, IN_CHORUS, S(0.5), S(3), &rel, &lv);
        ok("an old CAT CHOR opens as CHORUS: RATE in Hz, DEPTH its swing, WIDTH, TONE, MIX the copies' share; VOICE 1, FDBK 0", okk && VNEW[3] == 1 && VNEW[4] == 0 && VNEW[6] == 0.7f && VNEW[5] == 0.6f,
           "RATE %.2f Hz, DEPTH %.0f %%, MIX %.0f %%; level %+.2f dB, difference %.1f dB under it", expmap(0.05, 6, VNEW[0]), VNEW[1] * 100, VNEW[2] * 100, lv, -rel);
    }
    {   /* TREMOLO: MOTION, FREE */
        static const float V[3] = { 0.5f, 0.8f, 0.6f };
        okk = retired_one(IN_TREM, DT_TREM, V, 3, IN_ECF + 14);
        d = versus(IN_TREM, IN_ECF + 14, S(0.2), S(3), &rel, &lv);
        ok("an old TREMOLO opens as MOTION: FREE at its RATE, DEPTH as TREMOLO, SPREAD, PAN 0, WIDTH 0, SINE, MIX 100 %", okk && VNEW[7] == 1 && VNEW[8] == 0.5f && VNEW[2] == 0.8f && VNEW[6] == 0.6f && VNEW[3] == 0 && VNEW[0] == 0.5f && VNEW[4] == 0 && VNEW[5] == 1,
           "most off %.3f, difference %.1f dB under the sound, level %+.3f dB", d, -rel, lv);
    }
    {   /* a lock, a lane and a mapping follow to the value's equal; CAT LOFI's MIX has none and is let go */
        fd_clip *c;
        uint32_t id;
        int good = 1;
        w_new(), w_insadd(1, -1, IN_ECF + 3), w_insadd(1, -1, IN_ECF + 2);
        c = &P.t[1].clip[0], c->used = 1, id = P.t[1].id_ins[0];
        c->l[0] = (fd_lock){ 3, 2, id, 0.5f }, c->l[1] = (fd_lock){ 4, 1, id, 0.5f }, c->l[2] = (fd_lock){ 5, 2, P.t[1].id_ins[1], 0.3f }, c->l[3] = (fd_lock){ 6, 1, P.t[1].id_ins[1], 0.4f }, c->nl = 4;
        m_lmode_set(c, id, 2, LANE_GLIDE);
        P.t[1].map[0] = (fd_map){ id, 4, ML_RND, 0, 0, 0.5f, 0.5f }, P.t[1].map[1] = (fd_map){ id, 1, ML_RND, 0, 0, 0.5f, 0.5f }, P.t[1].nmap = 2;
        t = old_now(DT_ECF + 3, (const float[]){ -1 }, 0);
        t = t ? strdup(t) : 0;
        if (t) {                                        /* (and the LOFI made version 1 too: it is already, as it is written) */
            load(t);
            free(t);
        } else
            good = 0;
        c = &P.t[1].clip[0];
        good = good && P.t[1].ins[0] == IN_COMP && P.t[1].ins[1] == IN_LOFI && c->nl == 3;
        good = good && c->l[0].param == 4 && fabs(c->l[0].v - (log(1000 * 0.0005 * pow(200, (0.5 - 0.001) / 0.999) / 4.6051702 / 0.1) / log(1000))) < 1e-4;
        good = good && c->l[1].param == 1 && c->l[1].v == 4;          /* (a ratio of 20 ^ 0.4995: 4.47, to the nearest whole one) */
        good = good && c->l[2].param == 2 && c->l[2].inst == P.t[1].id_ins[1];
        good = good && c->nlm == 1 && c->lm[0].param == 4 && c->lm[0].mode == LANE_GLIDE;
        good = good && P.t[1].nmap == 1 && P.t[1].map[0].param == 3;
        ok("a lock, a lane and a mapping on a retired kind's value follow to its equal (CAT COMP's ATTACK to COMP's 4, its ratio as a whole one); CAT LOFI's MIX lock is let go; a mapping on RATIO too (a whole number now)",
           good, "%d locks, ATTACK's at %d (%.3f), RATIO's %.0f; %d lanes; %d mappings", c->nl, c->l[0].param, c->l[0].v, c->l[1].v, c->nlm, P.t[1].nmap);
    }
    {   /* on a return: CAT CHOR's copies alone at their level (MIX 80 % by the returns' law), CAT COMP all of it compressed */
        w_new(), m_return_set(&P, 0, FD_RET_INS + IN_ECF + 7), m_return_set(&P, 1, FD_RET_INS + IN_ECF + 3);
        t = old_now(DT_ECF + 7, (const float[]){ 0.4f, 0.4f, 0.5f, 1, 0.5f }, 5);
        t = t ? strdup(t) : 0;
        if (t)
            load(t), free(t);
        ok("on a return, an old CAT CHOR opens as CHORUS at MIX 80 % (its copies at full, as there they were) and CAT COMP as COMP at MIX 100 %",
           t && P.ret_ins[0] == IN_CHORUS && P.ret_ins[1] == IN_COMP && fabsf(P.retp[0][2] - 0.8f) < 1e-6f && P.retp[1][6] == 1, "%s and %s", dev_insert(P.ret_ins[0])->name, dev_insert(P.ret_ins[1])->name);
    }
    {   /* an old preset of a retired kind loads as what replaced it */
        char *txt;
        w_new(), w_insadd(1, -1, IN_ECF + 7);
        txt = st_preset_text(&P, 1, 0, 0, "MY CHOR", &(size_t){ 0 });
        okk = 0;
        if (txt) {
            const void *ty = 0;
            float vals[FD_NSYNV];
            int pre;
            char path[8], why[64];
            okk = st_preset_parse(txt, strlen(txt), &ty, vals, &pre, path, sizeof path, why, sizeof why) && ty == r_type_ins(IN_CHORUS) && vals[3] == 1;
            free(txt);
        }
        ok("an old CAT CHOR preset loads as CHORUS", okk, 0);
    }
    {   /* ECHO's factory preset CAT DELAY: CAT DELAY as it came */
        size_t n = 0;
        char *txt = st_fx_preset_text(IN_ECF + 5, 0, &n);
        const fd_cmd k = { FC_PRESET_LOAD, 0, 0, 1, -1, -1, -1, -1, 0, 0, 0 };
        fd_reply r;
        w_new();
        if (txt)
            fd_cmd_apply(&k, txt, (int)n, &r), free(txt);
        defaults(IN_ECF + 0), memcpy(VOLD, PV, sizeof VOLD), memcpy(VNEW, P.t[1].insp[0], sizeof VNEW);
        d = versus(IN_ECF + 0, IN_ECF + 5, 0, S(3), &rel, &lv);
        ok("ECHO's factory preset CAT DELAY loads (by its text, as the Move does) and is CAT DELAY as it came (its FEEDBACK kept to four places)", txt && P.t[1].ins[0] == IN_ECF + 5 && dev_fx_preset_n(IN_ECF + 5) == 1
           && !strcmp(dev_fx_preset_name(IN_ECF + 5, 0), "CAT DELAY") && d < 1e-4, "most off %.2g (%.1f dB under)", d, -rel);
    }
}
static void chorus(void)
{
    double d, s = 0, e = 0, h_old, h_new, rv, c1, c2;
    int i, np[3];
    float keep[FD_INSP];
    {   /* an old chorus (insert, and on a return) reads as it was: VOICE 1, FDBK 0, TONE open, WIDTH 50 % */
        char *t;
        w_new(), w_insadd(1, -1, IN_CHORUS);
        t = old_now(DT_CHORUS_INS, (const float[]){ 0.3f, 0.5f, 0.5f }, 3);
        load(t ? t : "");
        memcpy(keep, P.t[1].insp[0], sizeof keep);
        w_new(), P.ret_ins[0] = 0, P.ret[0] = 2;      /* (the return's own chorus, as a project from before had it: a new one holds the chain's since part 35, 233) */
        t = old_now(DT_CHORUS, (const float[]){ -1 }, 0);
        load(t ? t : "");
        w_new(), w_insadd(1, -1, IN_CHORUS);
        ok("an old CHORUS (insert and return) has VOICE 1, FDBK 0, TONE open, WIDTH 50 %; a new one the mock-up's VOICE 2, TONE 8 kHz, WIDTH 50 %",
           t && keep[3] == 1 && keep[4] == 0 && keep[5] == 1 && keep[6] == 0.5f && P.fx[FX_CH_VOICE] == 2 && P.t[1].insp[0][3] == 2 && fabs(expmap(400, 18000, P.t[1].insp[0][5]) - 8000) < 5,
           "new TONE %.0f Hz; old: VOICE %g FDBK %g TONE %g WIDTH %g; the project's VOICE %g, the new one's %g", expmap(400, 18000, P.t[1].insp[0][5]), keep[3], keep[4], keep[5], keep[6], P.fx[FX_CH_VOICE], P.t[1].insp[0][3]);
    }
    {   /* the smoother read is the only change: the old (straight-line) chorus against the new as an old one has it */
        defaults(IN_CHORUS), PV[2] = 0.5f, PV[3] = 1, PV[4] = 0, PV[5] = 1, PV[6] = 0.5f, memcpy(keep, PV, sizeof keep);     /* (MIX 50 in the old one's law) */
        music(), memset(&OCH, 0, sizeof OCH), run_with(old_chorus, 0, S(2), 64), memcpy(KL, OL, sizeof(float) * S(2)), memcpy(KR, OR, sizeof(float) * S(2));
        defaults(IN_CHORUS), memcpy(PV, keep, sizeof PV), PV[2] = m_dw_of_mix(IN_CHORUS, 0.5f), run(0, S(2));     /* .. as DRY/WET, as loud and in the same balance as the old (233) */
        d = fmax(maxdiff(OL, KL, 0, S(2)), maxdiff(OR, KR, 0, S(2)));
        for (i = 0; i < S(2); i++)
            s += (double)KL[i] * KL[i], e += ((double)OL[i] - KL[i]) * (OL[i] - KL[i]);
        /* .. and what it is: the copy's highs. A 12 kHz sine through each, the copies alone (on a return), against at 300 Hz */
        g_wet = 1, PV[2] = 0.8f;
        silence(), sines(12000, 0.3, 12000, 0.3, 0, S(1)), memset(&OCH, 0, sizeof OCH), run_with(old_chorus, 0, S(1), 64), h_old = rms(OL, S(0.2), S(1));
        defaults(IN_CHORUS), memcpy(PV, keep, sizeof PV), PV[2] = 0.8f, g_wet = 1, run(0, S(1)), h_new = rms(OL, S(0.2), S(1));
        ok("an old CHORUS changes only by the smoother read: its copies' highs kept better (12 kHz)", e / s < 1e-2 && db(h_new, h_old) > 1 && fabs(db(h_new, 0.3 / sqrt(2))) < 1,
           "most off %.4f, the difference %.1f dB under the sound; 12 kHz in the copies %.2f dB then, %.2f dB now", d, 10 * log10(s / e), db(h_old, 0.3 / sqrt(2)), db(h_new, 0.3 / sqrt(2)));
    }
    for (i = 0; i < 3; i++) {   /* VOICE: a click heard by each copy at its own delay (RATE 0.5 Hz, DEPTH 100 %, 0.2 s in: a tenth of a turn) */
        defaults(IN_CHORUS), PV[0] = (float)(log(0.5 / 0.05) / log(120)), PV[1] = 1, PV[3] = (float)(i + 1), PV[5] = 1, PV[2] = 0.8f, g_wet = 1;
        silence(), IL[S(0.2)] = IR[S(0.2)] = 1, run(0, S(0.3)), np[i] = peaks(OL, S(0.2), S(0.3), 0.05);
    }
    ok("CHORUS VOICE 1, 2, 3: one, two, three copies a side, each at its own delay", np[0] == 1 && np[1] == 2 && np[2] == 3, "%d, %d, %d", np[0], np[1], np[2]);
    {   /* FDBK: the copy comes round again, 0.85 of FDBK as loud (DEPTH 0: 400 frames) */
        defaults(IN_CHORUS), PV[1] = 0, PV[3] = 1, PV[5] = 1, PV[4] = 0.5f, PV[2] = 0.8f, g_wet = 1;
        silence(), IL[1000] = IR[1000] = 1, run(0, 3000), c1 = OL[1400], c2 = OL[1801];
        defaults(IN_CHORUS), PV[1] = 0, PV[3] = 1, PV[5] = 1, PV[4] = 0, PV[2] = 0.8f, g_wet = 1;
        silence(), IL[1000] = IR[1000] = 1, run(0, 3000);
        ok("CHORUS FDBK: the copy comes round again (50 %: 0.425 as loud, a copy's delay and a frame later); FDBK 0: once", fabs(c2 / c1 - 0.425) < 1e-4 && peaks(OL, 1001, 3000, 1e-6) == 1,
           "%.4f of it", c2 / c1);
    }
    {   /* TONE: the copies through a low-pass; at its top nothing */
        double lo, hi, top;
        defaults(IN_CHORUS), PV[3] = 1, PV[5] = (float)CHR, PV[2] = 0.8f, g_wet = 1;
        silence(), sines(300, 0.3, 300, 0.3, 0, S(1)), run(0, S(1)), lo = rms(OL, S(0.3), S(1));
        defaults(IN_CHORUS), PV[3] = 1, PV[5] = (float)CHR, PV[2] = 0.8f, g_wet = 1;
        silence(), sines(8000, 0.3, 8000, 0.3, 0, S(1)), run(0, S(1)), hi = rms(OL, S(0.3), S(1));
        defaults(IN_CHORUS), PV[3] = 1, PV[5] = 1, PV[2] = 0.8f, g_wet = 1;
        run(0, S(1)), top = rms(OL, S(0.3), S(1));
        ok("CHORUS TONE at 1 kHz: 300 Hz passes, 8 kHz is 36 dB down; at its top 8 kHz passes", fabs(db(lo, 0.3 / sqrt(2))) < 0.5 && db(hi, lo) < -33 && fabs(db(top, 0.3 / sqrt(2))) < 0.5,
           "300 Hz %+.2f dB, 8 kHz %+.1f dB; open %+.2f dB", db(lo, 0.3 / sqrt(2)), db(hi, lo), db(top, 0.3 / sqrt(2)));
    }
    {   /* WIDTH: 0 keeps a sound in the middle there; 100 % sets the sides' copies half a turn apart */
        double w0, w1, w5;
        double w2;
        defaults(IN_CHORUS), PV[6] = 0, noise(0.3, 0), run(0, S(1)), w0 = maxdiff(OL, OR, 0, S(1));
        defaults(IN_CHORUS), PV[6] = 1, run(0, S(1)), w2 = maxdiff(OL, OR, 0, S(1));       /* (two copies a side: the right's fall between the left's, not on them) */
        defaults(IN_CHORUS), PV[3] = 1, PV[6] = 0.5f, PV[2] = 0.8f, g_wet = 1, PV[1] = 1, run(0, S(2));    /* one copy a side, the copies alone, DEPTH 100 % */
        for (i = 0, s = 0, e = 0; i < S(2); i++)
            s += (double)OL[i] * OR[i], e += (double)OL[i] * OL[i];
        w5 = s / e;
        defaults(IN_CHORUS), PV[3] = 1, PV[6] = 1, PV[2] = 0.8f, g_wet = 1, PV[1] = 1, run(0, S(2));
        for (i = 0, s = 0, e = 0; i < S(2); i++)
            s += (double)OL[i] * OR[i], e += (double)OL[i] * OL[i];
        w1 = s / e;
        ok("CHORUS WIDTH 0: a sound in the middle stays there, to the bit; wider, the sides' copies go apart", w0 == 0 && w2 > 0.01 && w1 < w5 && w5 < 0.9,
           "the copies' likeness, side to side: 50 %% %.3f, 100 %% %.3f", w5, w1);
    }
    {   /* its picture: how many copies and each one's delay, moving (x_fx_view) */
        const float *v;
        float a;
        int k, b = 1;
        w_new(), w_insadd(1, -1, IN_CHORUS);
        for (k = 0; k < 40; k++)
            w_render(128);
        v = w_fxview(1, 0, 0), a = v ? v[2] : -2;
        b = v && v[0] == 7 && v[1] == 2 && v[2] >= 0 && v[2] <= 1 && v[3] >= 0 && v[3] <= 1 && v[4] == -1 && v[5] >= 0 && v[7] == -1;
        for (k = 0; k < 40; k++)
            w_render(128);
        v = w_fxview(1, 0, 0);
        ok("CHORUS's picture: [1] its copies a side, [2..4] the left's delays now (0..1, -1 none), [5..7] the right's; they move", b && v && v[2] != a, "%.0f copies, left %.3f then %.3f", v ? v[1] : -1, a, v ? v[2] : -1);
    }
    {   /* what it costs: a block of 128, the copies a side */
        double u[4];
        defaults(IN_CHORUS), music();
        for (i = 0; i < 4; i++) {
            struct timespec a, b;
            int j, f;
            defaults(IN_CHORUS), PV[3] = (float)(i ? i : 1), PV[5] = i ? 0.78699f : 1;
            clock_gettime(CLOCK_MONOTONIC, &a);
            for (j = 0; j < 10; j++)
                for (f = 0; f + 128 <= S(2); f += 128) {
                    const fd_fxctx x = { 44100, 120, 0, 0, BL, 0 };
                    memcpy(OL + f, IL + f, 128 * sizeof(float)), memcpy(OR + f, IR + f, 128 * sizeof(float));
                    if (i)
                        KC->process(ST, PV, &x, OL + f, OR + f, 128);
                    else
                        old_chorus(0, PV, &x, OL + f, OR + f, 128);
                }
            clock_gettime(CLOCK_MONOTONIC, &b);
            u[i] = ((b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3) / (10.0 * (S(2) / 128));
        }
        rv = u[3] / u[0];
        ok("CHORUS's cost here, a block of 128", 1, "the old one %.2f us; VOICE 1 %.2f, 2 %.2f, 3 %.2f (with TONE): %.1f times the old one at 3", u[0], u[1], u[2], u[3], rv);
    }
}

int main(int argc, char **argv)
{
    w_init();
    w_new();
    drive();
    comp();
    gate();
    reverb(RVM_CLASSIC), reverb(RVM_HALL);
    filter();
    utility();
    width();
    scope_shot();
    spectrum();
    flanger();
    echo();
    rings();
    old_projects();
    moved_locks();
    keys();
    retired();
    chorus();
    if (argc > 1 && !strcmp(argv[1], "cost"))
        cost();
    printf(failed ? "fxctl-test: %d failed\n" : "fxctl-test: all passed\n", failed);
    return failed != 0;
}
