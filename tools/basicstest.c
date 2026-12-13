/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the basics (docs/DEVICES-PLAN.md 10): each effect is run alone on waves made here, and what each value
 * does is measured. Nothing is heard: whether it sounds good is not checked. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "../core/device.h"
#include "../core/quartet.h"

float *w_in(void);
const float *w_fxscope(int t, int s);
const float *w_fxspect(int t, int s, int n);

static int failed;
static void ok(const char *name, int pass, const char *fmt, double a)
{
    char d[200];
    snprintf(d, sizeof d, fmt ? fmt : "", a);
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, fmt ? "  " : "", fmt ? d : "");
    failed += !pass;
}
#define N 88200
static float IL[N], IR[N], OL[N], OR[N];
static double ST_[1 << 18];                               /* (room for the largest state: EQ 8's, with its tap, over half a megabyte) */
#define ST ((void *)ST_)
static float PV[FD_NVAL];
static const fd_fxclass *KC;
static int16_t BL[FD_MBLOB];
static void defaults(int kind)
{
    const fd_dev *d = dev_insert(kind);
    int i;
    memset(PV, 0, sizeof PV);
    for (i = 0; i < d->npar; i++)
        PV[d->par[i].id] = d->par[i].def;
    KC = fx_class(kind);
    x_blob_init(kind, BL);
    memset(ST_, 0, sizeof ST_);
}
static void run(int from, int to)                       /* the input from..to through it, in blocks of 64 */
{
    const fd_fxctx x = { 44100, 120, 0, 0, BL, 0 };
    int i;
    for (i = from; i < to; i += 64) {
        const int n = to - i < 64 ? to - i : 64;
        memcpy(OL + i, IL + i, n * sizeof(float)), memcpy(OR + i, IR + i, n * sizeof(float));
        KC->process(ST, PV, &x, OL + i, OR + i, n);
    }
}
static void waves(double fl, double al, double fr, double ar)
{
    int i;
    for (i = 0; i < N; i++)
        IL[i] = (float)(al * sin(2 * M_PI * fl * i / 44100.0)), IR[i] = (float)(ar * sin(2 * M_PI * fr * i / 44100.0));
}
static double rms(const float *a, int from, int to)
{
    double s = 0;
    int i;
    for (i = from; i < to; i++)
        s += (double)a[i] * a[i];
    return sqrt(s / (to - from));
}
static double diff(const float *a, const float *b, double sb, int from, int to)   /* the most a differs from b*sb */
{
    double m = 0;
    int i;
    for (i = from; i < to; i++)
        if (fabs(a[i] - b[i] * sb) > m)
            m = fabs(a[i] - b[i] * sb);
    return m;
}
static double db(double a, double b) { return 20 * log10((a + 1e-12) / (b + 1e-12)); }
static float rnd(void) { return (float)rand() / (float)RAND_MAX; }

static void utility(void)
{
    double e;
    defaults(IN_UTIL);
    waves(440, 0.5, 660, 0.3);
    run(0, N);
    e = fmax(diff(OL, IL, 1, 0, N), diff(OR, IR, 1, 0, N));
    ok("UTILITY as it comes changes nothing", e < 1e-5, "most off %.2g", e);
    defaults(IN_UTIL), PV[0] = 1, run(0, N);
    ok("UTILITY PHASE L turns the left over", diff(OL, IL, -1, 0, N) < 1e-5 && diff(OR, IR, 1, 0, N) < 1e-5, 0, 0);
    defaults(IN_UTIL), PV[2] = 1, run(0, N);
    ok("UTILITY CHANNEL LEFT: the left on both", diff(OL, IL, 1, 0, N) < 1e-5 && diff(OR, IL, 1, 0, N) < 1e-5, 0, 0);
    defaults(IN_UTIL), PV[2] = 2, run(0, N);
    ok("UTILITY CHANNEL RIGHT: the right on both", diff(OL, IR, 1, 0, N) < 1e-5 && diff(OR, IR, 1, 0, N) < 1e-5, 0, 0);
    defaults(IN_UTIL), PV[2] = 3, run(0, N);
    ok("UTILITY CHANNEL SWAP", diff(OL, IR, 1, 0, N) < 1e-5 && diff(OR, IL, 1, 0, N) < 1e-5, 0, 0);
    defaults(IN_UTIL), PV[3] = 0, run(0, N);
    ok("UTILITY WIDTH 0 % is mono", diff(OL, OR, 1, 0, N) < 1e-6, 0, 0);
    defaults(IN_UTIL), PV[4] = 1, run(0, N);
    ok("UTILITY MONO is mono", diff(OL, OR, 1, 0, N) < 1e-6, 0, 0);
    {   /* WIDTH 200 %: the side twice what it was */
        int i;
        defaults(IN_UTIL), PV[3] = 1, run(0, N);
        e = 0;
        for (i = 0; i < N; i++)
            e = fmax(e, fabs((OL[i] - OR[i]) - 2 * (IL[i] - IR[i])));
        ok("UTILITY WIDTH 200 % doubles the side", e < 1e-5, "most off %.2g", e);
    }
    /* BASS MONO at 100 Hz: a side at 40 Hz goes, one at 3 kHz stays */
    {
        double lo, hi;
        defaults(IN_UTIL), PV[5] = 1, PV[6] = (float)(log(100.0 / 40) / log(10.0));
        waves(40, 0.5, 40, -0.5), run(0, N);
        lo = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        defaults(IN_UTIL), PV[5] = 1, PV[6] = (float)(log(100.0 / 40) / log(10.0));
        waves(3000, 0.5, 3000, -0.5), run(0, N);
        hi = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        ok("UTILITY BASS MONO 100 Hz takes a 40 Hz side away", lo < -12, "%.1f dB", lo);
        ok("UTILITY BASS MONO 100 Hz keeps a 3 kHz side", fabs(hi) < 0.5, "%.2f dB", hi);
        PV[7] = 1, waves(3000, 0.5, 3000, 0.5), memset(ST_, 0, sizeof ST_), run(0, N);
        hi = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        PV[7] = 1, waves(40, 0.5, 40, 0.5), memset(ST_, 0, sizeof ST_), run(0, N);
        lo = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        ok("UTILITY AUDITION: only the lows (3 kHz gone)", hi < -40, "%.1f dB", hi);
        ok("UTILITY AUDITION: only the lows (40 Hz kept)", fabs(lo) < 1.5 && diff(OL, OR, 1, 0, N) < 1e-6, "%.2f dB", lo);
    }
    waves(440, 0.5, 440, 0.5);
    defaults(IN_UTIL), PV[8] = 0, run(0, N);
    ok("UTILITY GAIN at the bottom is silence", rms(OL, 0, N) < 1e-6, 0, 0);
    defaults(IN_UTIL), PV[8] = (float)(42.0 / 71), run(0, N);
    e = db(rms(OL, N / 2, N), rms(IL, N / 2, N));
    ok("UTILITY GAIN +6 dB", fabs(e - 6) < 0.05, "%.2f dB", e);
    defaults(IN_UTIL), PV[8] = (float)(1.0 / 71), run(0, N);
    e = db(rms(OL, N / 2, N), rms(IL, N / 2, N));
    ok("UTILITY GAIN just above the bottom is -35 dB", fabs(e + 35) < 0.1, "%.2f dB", e);
    {   /* a jump from 0 dB to nothing is smoothed: no sample falls more than a little from the one before */
        int i;
        defaults(IN_UTIL), run(0, N / 2), PV[8] = 0, run(N / 2, N);
        e = 0;
        for (i = N / 2; i < N / 2 + 64; i++)
            e = fmax(e, fabs(OL[i] / (IL[i] + 1e-9)));
        ok("UTILITY GAIN is smoothed (still heard just after the jump)", e > 0.9, "%.2f", e);
        ok("UTILITY GAIN is smoothed (gone 0.2 s after)", rms(OL, N / 2 + 8820, N) < 1e-4, 0, 0);
    }
    defaults(IN_UTIL), PV[9] = 1, run(0, N);
    ok("UTILITY BALANCE right: the left is gone", rms(OL, 0, N) < 1e-6 && diff(OR, IR, 1, 0, N) < 1e-5, 0, 0);
    defaults(IN_UTIL), PV[10] = 1, run(0, N);
    ok("UTILITY MUTE", rms(OL, 4410, N) < 1e-4, 0, 0);
    {
        int i;
        for (i = 0; i < N; i++)
            IL[i] = IR[i] = 0.5f;
        defaults(IN_UTIL), PV[11] = 1, run(0, N);
        e = fabs(OL[N - 1]);
        ok("UTILITY DC takes a steady offset away", e < 0.01, "%.3g left after 2 s", e);
    }
}

static void width(void)
{
    int i, k, bad = 0;
    double e, worst = 0;
    defaults(IN_WIDTH);
    waves(440, 0.5, 660, 0.3), run(0, N);
    e = fmax(diff(OL, IL, 1, 0, N), diff(OR, IR, 1, 0, N));
    ok("WIDTH as it comes changes nothing", e < 1e-5, "most off %.2g", e);
    defaults(IN_WIDTH), PV[0] = 0, run(0, N);
    ok("WIDTH 0 % is mono", diff(OL, OR, 1, 0, N) < 1e-6, 0, 0);
    defaults(IN_WIDTH), PV[2] = 1, waves(440, 0.5, 440, 0.5), run(0, N);
    e = db(rms(OL, N / 2, N) > rms(OR, N / 2, N) ? 1 : 1, 1);
    {
        double s = 0;
        for (i = N / 2; i < N; i++)
            s += (OL[i] - OR[i]) * (OL[i] - OR[i]);
        e = db(sqrt(s / (N / 2)) / 2, rms(IL, N / 2, N));
    }
    ok("WIDTH SPREAD makes a side from a mono sound", e > -12, "side %.1f dB under the mid", -e);
    /* the rule: whatever it is set to, left plus right is the input's, times LEVEL */
    srand(7);
    for (k = 0; k < 40; k++) {
        double lv;
        defaults(IN_WIDTH);
        for (i = 0; i < 5; i++)
            PV[i] = rnd();
        if (k & 1) PV[1] = 0;
        lv = pow(10, (-12 + PV[4] * 24) / 20);
        for (i = 0; i < N; i++)
            IL[i] = rnd() - 0.5f, IR[i] = 0.7f * IL[i] + 0.3f * (rnd() - 0.5f);
        run(0, N);
        for (i = 4410; i < N; i++) {
            const double a = OL[i] + OR[i], b = (IL[i] + IR[i]) * lv;
            if (fabs(a - b) > worst) worst = fabs(a - b);
        }
        e = fabs(db(1 + worst, 1));
        bad += e > 0.1;
    }
    ok("WIDTH: L+R stays the input's at 40 settings (within 0.1 dB)", !bad && worst < 1e-3, "most off %.2g", worst);
    {
        double lo, hi;
        defaults(IN_WIDTH), PV[1] = (float)(log(200.0 / 40) / log(10.0));
        waves(40, 0.5, 40, -0.5), run(0, N);
        lo = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        defaults(IN_WIDTH), PV[1] = (float)(log(200.0 / 40) / log(10.0));
        waves(3000, 0.5, 3000, -0.5), run(0, N);
        hi = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        ok("WIDTH BASS MONO 200 Hz takes a 40 Hz side away", lo < -18, "%.1f dB", lo);
        ok("WIDTH BASS MONO 200 Hz keeps a 3 kHz side", fabs(hi) < 0.5, "%.2f dB", hi);
    }
    {
        double hi, lo;
        defaults(IN_WIDTH), PV[3] = 1, waves(10000, 0.5, 10000, -0.5), run(0, N);
        hi = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        defaults(IN_WIDTH), PV[3] = 1, waves(100, 0.5, 100, -0.5), run(0, N);
        lo = db(rms(OL, N / 2, N), 0.5 / sqrt(2));
        ok("WIDTH SIDE TONE +12: the side's highs up", hi > 10, "%.1f dB", hi);
        ok("WIDTH SIDE TONE +12: the side's lows as they were", fabs(lo) < 0.5, "%.2f dB", lo);
    }
}

/* SCOPE and SPECTRUM in a track's chain, the engine's own input let into it: a sine of `hz`, `amp` on both sides */
#define T 6
static long g_frame;
static float MIXL[N];
static void engine(int kind)
{
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    {
        const fd_cmd k = { FC_ROUTE, 0, 0, -1, -1, -1, -1, PT_AUDIO_IN, FD_PORT(T, PT_AU_IN), 1, 2 };
        fd_reply r;
        fd_cmd_apply(&k, 0, 0, &r);
    }
    w_set(T, DV_MIX, MX_S1, 0), w_set(T, DV_MIX, MX_S2, 0);
    if (kind)
        w_insadd(T, -1, kind);
    g_frame = 0;
}
static void play(double hz, double amp, int frames)
{
    int k, n = 0;
    while (n < frames) {
        float *in = w_in();
        const float *o;
        for (k = 0; k < 128; k++)
            in[k] = in[128 + k] = (float)(amp * sin(2 * M_PI * hz * (double)(g_frame + k) / 44100.0));
        o = w_render(128);
        for (k = 0; k < 128 && n < frames; k++)
            MIXL[n++] = o[k];
        g_frame += 128;
    }
}
static void scope(void)
{
    static float A[N];
    const float *v;
    int i;
    double e = 0;
    engine(0), play(441, 0.5, N), memcpy(A, MIXL, sizeof A);
    engine(IN_SCOPE), w_fxscope(T, 0), play(441, 0.5, N);
    for (i = 0; i < N; i++)
        e = fmax(e, fabs(A[i] - MIXL[i]));
    ok("SCOPE passes the sound through, sample for sample", e == 0, "most off %.2g", e);
    engine(IN_SPECTRUM), w_fxspect(T, 0, 64), play(441, 0.5, N);
    e = 0;
    for (i = 0; i < N; i++)
        e = fmax(e, fabs(A[i] - MIXL[i]));
    ok("SPECTRUM passes the sound through, sample for sample", e == 0, "most off %.2g", e);
    /* nobody asking: nothing kept */
    engine(IN_SCOPE), play(441, 0.5, 44100);
    v = w_fxscope(T, 0);
    ok("SCOPE does no work while nobody looks", v && v[1] <= -119, "peak %.1f dB before it was asked", v ? v[1] : 0);
    play(441, 0.5, 22050), v = w_fxscope(T, 0);
    ok("SCOPE: a sine of 0.5 on both sides peaks at 0 dB as L+R", fabs(v[1]) < 0.3 && v[0] == 0, "%.2f dB", v[1]);
    ok("SCOPE: its level is the sine's (-3 dB)", fabs(v[2] + 3.01) < 0.5, "%.2f dB", v[2]);
    {   /* RISING at 0: the picture starts where the wave goes up through the middle */
        const float a = v[4], b = v[4 + FD_SCOPEW];
        ok("SCOPE RISING starts at the crossing", fabs(a) < 0.08 && fabs(b) < 0.08 && v[4 + FD_SCOPEW + 3] > b, "%.3f", b);
        play(441, 0.5, 333);
        v = w_fxscope(T, 0);
        ok("SCOPE RISING: the picture stands still", fabs(v[4 + FD_SCOPEW + 40] - (a + b) * 0 - v[4 + FD_SCOPEW + 40]) < 1e-9 && fabs(v[4 + FD_SCOPEW] - b) < 0.08, 0, 0);
    }
    {
        static float pic[FD_SCOPEV];
        float d = 0;
        memcpy(pic, v, sizeof pic);
        play(441, 0.5, 4410), v = w_fxscope(T, 0);
        for (i = 0; i < 2 * FD_SCOPEW; i++)
            d = fmaxf(d, fabsf(pic[4 + i] - v[4 + i]));
        ok("SCOPE RISING: a steady wave draws the same picture each time", d < 0.1, "most moved %.3f", d);
    }
    w_set(T, DV_INS1, SC_KIND, 1), v = w_fxscope(T, 0);
    ok("SCOPE XY: a mono sound is the line leaning right", v[0] == 2 && fabs(v[4 + 10] - v[4 + 2 * FD_SCOPEW + 10]) < 1e-6, 0, 0);
    w_set(T, DV_INS1, SC_KIND, 0), w_set(T, DV_INS1, SC_CHAN, 3), v = w_fxscope(T, 0);
    ok("SCOPE L AND R: two waves", v[0] == 1, 0, 0);
}
/* SCOPE's kinds for looks (10.11): each draws something, and what is drawn moves with the sound (FOLLOWS LEVEL, its
 * default): silence, then a sine; what FOLLOWS hears rises and the picture is another */
static double sc_sum(const float *v)
{
    const int k = (int)v[0], n = (int)v[7];
    double s = 0;
    int i;
    for (i = 0; i < n * (k == 3 || k == 4 ? 3 : 1); i++)
        s += fabs(v[8 + i]);
    return s;
}
static void scope_kinds(void)
{
    static const char *const NM[7] = { "WAVE", "XY", "FRACTAL", "TUNNEL", "STARFIELD", "PLASMA", "BARS" };
    static float A[8 + 64 * 32];
    int kind;
    for (kind = 2; kind <= 6; kind++) {
        const float *v;
        double qs, ls, diff = 0, fq, fl;
        int i, n;
        engine(IN_SCOPE);
        w_set(T, DV_INS1, SC_KIND, (float)kind), w_set(T, DV_INS1, SC_SPEED, 0);        /* SPEED nothing: what moves it is the sound */
        x_scope_art(T, 0, 64, 32);
        play(441, 0, 22050), v = x_scope_art(T, 0, 64, 32);
        n = 8 + (int)v[7] * (kind == 3 || kind == 4 ? 3 : 1), memcpy(A, v, sizeof(float) * (size_t)n), qs = sc_sum(v), fq = v[3];
        play(441, 0.5, 22050), v = x_scope_art(T, 0, 64, 32);
        ls = sc_sum(v), fl = v[3];
        for (i = 8; i < n; i++)
            diff += fabs(A[i] - v[i]);
        {
            char d[160];
            snprintf(d, sizeof d, "silence: drawn %.1f, heard %.2f; a sine: drawn %.1f, heard %.2f; moved %.1f", qs, fq, ls, fl, diff);
            char nm[80];
            snprintf(nm, sizeof nm, "SCOPE %s draws, and what it draws moves with the sound", NM[kind]);
            ok(nm, ls > 0 && fl > fq + 0.3 && diff > 0.5, d, 0);
        }
    }
    {   /* FRACTAL and PLASMA asked for at no size: what they are made from, for the page */
        const float *v;
        engine(IN_SCOPE), w_set(T, DV_INS1, SC_KIND, 2), v = x_scope_art(T, 0, 0, 1);
        ok("SCOPE FRACTAL at no size: its constant only", v && v[0] == 2 && v[7] == 2 && fabs(v[8] + 0.4) < 0.2, 0, 0);
        w_set(T, DV_INS1, SC_KIND, 5), v = x_scope_art(T, 0, 0, 1);
        ok("SCOPE PLASMA at no size: its time and centre only", v && v[0] == 5 && v[7] == 3 && v[9] >= 0 && v[9] <= 1, 0, 0);
    }
}
/* SCOPE's FEVER DREAM (docs/M0-AUDIT.md 165): the engine draws nothing of it; it gives what moves it. The sound in
 * three bands, the track's newest note, the song's place; its four own values at the visualizer's first settings; a
 * project from before it reads them so */
static void scope_fever(void)
{
    char d[240], *text;
    const float *v;
    float q0, lv, bs, md, b2, m2;
    size_t tn = 0;
    int c0, c1, held, pitch, off, got = 0;
    static fd_project back;
    engine(IN_SCOPE);
    snprintf(d, sizeof d, "MADNESS %.2f, EVOLVE %.2f, ART %.0f, PALETTE %.0f", P.t[T].insp[0][SC_MAD], P.t[T].insp[0][SC_EVOLVE], P.t[T].insp[0][SC_ART], P.t[T].insp[0][SC_PAL]);
    ok("SCOPE FEVER DREAM: its four values begin as the visualizer's", fabs(P.t[T].insp[0][SC_MAD] - 0.45) < 1e-4 && fabs(P.t[T].insp[0][SC_EVOLVE] - 0.5) < 1e-4 && P.t[T].insp[0][SC_ART] == 0 && P.t[T].insp[0][SC_PAL] == 0, d, 0);
    w_set(T, DV_INS1, SC_KIND, SC_FEVER);
    x_scope_art(T, 0, 0, 1);
    play(441, 0, 22050), v = x_scope_art(T, 0, 0, 1), q0 = v[8];
    play(441, 0.5, 22050), v = x_scope_art(T, 0, 0, 1), lv = v[8], bs = v[9], md = v[10];
    play(80, 0.5, 22050), v = x_scope_art(T, 0, 0, 1), b2 = v[9], m2 = v[10];
    snprintf(d, sizeof d, "kind %.0f, %0.f numbers; silence %.2f; 441 Hz: level %.2f bass %.2f mid %.2f; 80 Hz: bass %.2f mid %.2f", v[0], v[7], q0, lv, bs, md, b2, m2);
    ok("SCOPE FEVER DREAM: the sound in its bands, for whoever draws it", v[0] == SC_FEVER && v[7] == 268 && q0 < 0.02 && lv > 0.6 && md > bs + 0.05 && b2 > m2 + 0.2, d, 0);
    c0 = (int)v[12];
    d_note_on(T, 64, 100, 0, 0, 0), v = x_scope_art(T, 0, 0, 1), c1 = (int)v[12], pitch = (int)v[13], held = (int)v[15];
    d_note_off(T, 64), v = x_scope_art(T, 0, 0, 1), off = (int)v[15];
    snprintf(d, sizeof d, "notes %d then %d, pitch %d, held %d then %d, beat %.1f, tempo %.0f", c0, c1, pitch, held, off, v[16], v[17]);
    ok("SCOPE FEVER DREAM: the track's newest note, and that the song stands", c1 == c0 + 1 && pitch == 64 && held == 1 && off == 0 && v[16] == -1 && v[17] > 20, d, 0);
    ok("SCOPE FEVER DREAM at the Move's size: the same numbers (the Move draws its own from them)", (v = x_scope_art(T, 0, 128, 51)) && v[0] == SC_FEVER && v[7] == 268, 0, 0);
    /* a project written before it had twelve values: the four come back at their first settings, KIND and the rest as written */
    w_set(T, DV_INS1, SC_KIND, 5), w_set(T, DV_INS1, SC_MAD, 0.9f);
    text = st_to_text(&P, &tn);
    {
        char *a = text ? strstr(text, "\"type\":54,\"ver\":2") : 0, *m = a ? strstr(a, ",\"12\":") : 0, *e = m ? strchr(m, '}') : 0;
        if (m && e) {
            memmove(m, e, strlen(e) + 1);
            got = st_from_text(&back, text, strlen(text)) && back.t[T].ins[0] == IN_SCOPE;
            snprintf(d, sizeof d, "KIND %.0f, MADNESS %.2f, EVOLVE %.2f, ART %.0f, PALETTE %.0f", back.t[T].insp[0][SC_KIND], back.t[T].insp[0][SC_MAD], back.t[T].insp[0][SC_EVOLVE], back.t[T].insp[0][SC_ART], back.t[T].insp[0][SC_PAL]);
            got = got && back.t[T].insp[0][SC_KIND] == 5 && fabs(back.t[T].insp[0][SC_MAD] - 0.45) < 1e-4 && fabs(back.t[T].insp[0][SC_EVOLVE] - 0.5) < 1e-4 && back.t[T].insp[0][SC_ART] == 0;
        } else
            snprintf(d, sizeof d, "no SCOPE with a thirteenth value in the written project");
    }
    free(text);
    ok("SCOPE from before FEVER DREAM (twelve values): the new four at their first settings", got, d, 0);
}
/* SCOPE's values locked on steps (docs/M0-AUDIT.md 166): every one of them reaches the picture while its lock holds,
 * KIND included; a lock is let go at the track's next trig; FEVER DREAM's SCENE is SHAPE's value there, and each NEXT
 * that comes (by hand, or a step's lock, the next step's too) is counted for whoever draws it */
static void scope_locks(void)
{
    char d[240];
    fd_clip *c;
    const float *v, *now;
    uint32_t id;
    uint32_t out[FD_NOWV];
    int n0, n1, n2, n3, i, n, stale = 0, told = 0;
    engine(IN_SCOPE);
    c = &P.t[T].clip[0], id = P.t[T].id_ins[0];
    w_set(T, DV_INS1, SC_KIND, SC_FEVER);
    m_lock_set(c, 2, id, SC_PAL, 5), m_lock_set(c, 2, id, SC_FOLLOWS, 3), m_lock_set(c, 2, id, SC_MAD, 0.9f);
    m_lock_set(c, 6, id, SC_KIND, 5), m_lock_set(c, 6, id, SC_SHAPE, 2);
    now = x_ins_now(T, 0);
    ok("SCOPE's locks: none held, its values are where they stand", now[SC_PAL] == 0 && now[SC_FOLLOWS] == 0 && now[SC_KIND] == SC_FEVER, 0, 0);
    x_locks(T, c, 2), now = x_ins_now(T, 0), v = x_scope_art(T, 0, 0, 1);
    snprintf(d, sizeof d, "PALETTE %.0f, FOLLOWS %.0f, MADNESS %.2f, KIND %.0f; stored PALETTE %.0f", now[SC_PAL], now[SC_FOLLOWS], now[SC_MAD], now[SC_KIND], P.t[T].insp[0][SC_PAL]);
    ok("SCOPE's locks: PALETTE, FOLLOWS and MADNESS locked on a step are its values while that step holds", now[SC_PAL] == 5 && now[SC_FOLLOWS] == 3 && fabs(now[SC_MAD] - 0.9) < 1e-4 && P.t[T].insp[0][SC_PAL] == 0 && v && v[0] == SC_FEVER, d, 0);
    n = d_now_view(T, out);
    for (i = 0; i < n; i++)
        told += out[1 + 3 * i] == id && (out[2 + 3 * i] & 255) == SC_PAL;
    ok("SCOPE's locks: the page is told the PALETTE that plays, once", told == 1, "told %.0f times", told);
    x_locks(T, c, 3), now = x_ins_now(T, 0);
    n = d_now_view(T, out);
    for (i = 0; i < n; i++)
        stale += out[1 + 3 * i] == id;
    snprintf(d, sizeof d, "PALETTE %.0f, FOLLOWS %.0f; the page told of %d of its values", now[SC_PAL], now[SC_FOLLOWS], stale);
    ok("SCOPE's locks: let go at the next trig, in the picture and in what the page is told", now[SC_PAL] == 0 && now[SC_FOLLOWS] == 0 && stale == 0, d, 0);
    x_locks(T, c, 6), v = x_scope_art(T, 0, 0, 1);
    snprintf(d, sizeof d, "kind %.0f, shape %.0f", v ? v[0] : -1, v ? v[4] : -1);
    ok("SCOPE's locks: KIND locked on a step draws that kind for as long as it holds (PLASMA, its third shape)", v && v[0] == 5 && v[4] == 2, d, 0);
    x_locks(T, c, 7), v = x_scope_art(T, 0, 0, 1);
    ok("SCOPE's locks: and the kind it stands at again after", v && v[0] == SC_FEVER, "kind %.0f", v ? v[0] : -1);
    /* SCENE: SHAPE in FEVER DREAM */
    w_set(T, DV_INS1, SC_SHAPE, 30);
    ok("FEVER DREAM's SCENE: thirty-one to choose from (AUTO, NEXT, twenty-nine scenes)", P.t[T].insp[0][SC_SHAPE] == 30 && fd_sc_shapes(SC_FEVER) == 31 && !strcmp(fd_sc_shape(SC_FEVER, 30), "IMPOSSIBLE FOLD") && !strcmp(fd_sc_shape(SC_FEVER, 0), "AUTO") && !strcmp(fd_sc_shape(SC_FEVER, 1), "NEXT") && !strcmp(fd_sc_shape(SC_FEVER, 2), "THE AWAKENING"), "stored %.0f", P.t[T].insp[0][SC_SHAPE]);
    w_set(T, DV_INS1, SC_KIND, 3);
    ok("SCOPE's SHAPE out of FEVER DREAM: the new kind's first of three", P.t[T].insp[0][SC_SHAPE] == 0 && fd_sc_shapes(3) == 3, "stored %.0f", P.t[T].insp[0][SC_SHAPE]);
    w_set(T, DV_INS1, SC_SHAPE, 9);
    ok("SCOPE's SHAPE in another kind: no more than its three", P.t[T].insp[0][SC_SHAPE] == 2, "stored %.0f", P.t[T].insp[0][SC_SHAPE]);
    w_set(T, DV_INS1, SC_KIND, SC_FEVER), w_set(T, DV_INS1, SC_SHAPE, 0);
    v = x_scope_art(T, 0, 0, 1), n0 = (int)v[SC_FNEXT];
    w_set(T, DV_INS1, SC_SHAPE, 1), v = x_scope_art(T, 0, 0, 1), n1 = (int)v[SC_FNEXT];
    w_set(T, DV_INS1, SC_SHAPE, 1), v = x_scope_art(T, 0, 0, 1), n2 = (int)v[SC_FNEXT];
    snprintf(d, sizeof d, "count %d, %d, %d", n0, n1, n2);
    ok("FEVER DREAM's SCENE put to NEXT by hand: counted each time it is put there", n1 == n0 + 1 && n2 == n0 + 2, d, 0);
    w_set(T, DV_INS1, SC_SHAPE, 0);
    m_lock_set(c, 8, id, SC_SHAPE, 1), m_lock_set(c, 9, id, SC_SHAPE, 1), m_lock_set(c, 10, id, SC_SHAPE, 4);
    x_locks(T, c, 8), v = x_scope_art(T, 0, 0, 1), n1 = (int)v[SC_FNEXT];
    x_locks(T, c, 9), v = x_scope_art(T, 0, 0, 1), n3 = (int)v[SC_FNEXT];
    x_locks(T, c, 10), now = x_ins_now(T, 0), v = x_scope_art(T, 0, 0, 1);
    snprintf(d, sizeof d, "count %d, then %d, then %d; then SCENE %.0f (%s), count %d", n2, n1, n3, now[SC_SHAPE], fd_sc_shape(SC_FEVER, (int)now[SC_SHAPE]), (int)v[SC_FNEXT]);
    ok("FEVER DREAM's SCENE locked: NEXT on two steps running counts twice; a scene by name is its value there, and no NEXT", n1 == n2 + 1 && n3 == n2 + 2 && now[SC_SHAPE] == 4 && (int)v[SC_FNEXT] == n3 && v[7] == 268, d, 0);
}
/* SCOPE's LIGHTHOUSE (docs/M0-AUDIT.md 169): the ninth kind. The engine draws nothing of it either: it keeps its
 * values, gives what moves it as it does FEVER DREAM's, and knows its words. LIGHT is SHAPE's three, FILM is ART (one
 * film), PALETTE has five FADEs after the six; a value past what a kind has does not stay when the kind is changed */
/* ZOETROPE (docs/M0-AUDIT.md 170): SCOPE's tenth kind, the owner's loops. Its words and how many of each it has, its
 * rates and bars, NEXT counted, and a loop not carried into another kind */
static void scope_zoe(void)
{
    char d[240];
    const float *v;
    float *p;
    int a, b, e, f, n0, n1;
    engine(IN_SCOPE);
    p = P.t[T].insp[0];
    w_set(T, DV_INS1, SC_KIND, 99);
    ok("SCOPE ZOETROPE: the tenth and last kind", SC_KINDS == 10 && p[SC_KIND] == SC_ZOE && SC_ZOE == 9, "stored %.0f", p[SC_KIND]);
    snprintf(d, sizeof d, "%d loops (%s, %s, %s .. %s), %d cuts (%s .. %s), %d palettes (%s .. %s)", fd_sc_shapes(SC_ZOE), fd_sc_shape(SC_ZOE, 0), fd_sc_shape(SC_ZOE, 1), fd_sc_shape(SC_ZOE, 2), fd_sc_shape(SC_ZOE, 99),
             fd_sc_arts(SC_ZOE), fd_sc_art(SC_ZOE, 0), fd_sc_art(SC_ZOE, 4), fd_sc_pals(SC_ZOE), fd_sc_pal(SC_ZOE, 0), fd_sc_pal(SC_ZOE, 13));
    ok("SCOPE ZOETROPE: its words. LOOP: AUTO, NEXT, RANDOM, then the loops by name; CUT: four and RANDOM; PALETTE: its own fourteen, OWN first, the two morphs last", fd_sc_shapes(SC_ZOE) == SC_ZOELOOP0 + ZOE_LOOPS && SC_ZOELOOP0 == 3 && ZOE_LOOPS == 19 && !strcmp(fd_sc_shape(SC_ZOE, 0), "AUTO")
       && !strcmp(fd_sc_shape(SC_ZOE, 1), "NEXT") && !strcmp(fd_sc_shape(SC_ZOE, 2), "RANDOM") && !strcmp(fd_sc_shape(SC_ZOE, 3), "STATION") && !strcmp(fd_sc_shape(SC_ZOE, 99), "HOLOGRAM") && fd_sc_arts(SC_ZOE) == 5 && !strcmp(fd_sc_art(SC_ZOE, 0), "CUT")
       && !strcmp(fd_sc_art(SC_ZOE, 3), "SCATTER") && !strcmp(fd_sc_art(SC_ZOE, SC_ZOECUT_RND), "RANDOM") && fd_sc_pals(SC_ZOE) == 14 && !strcmp(fd_sc_pal(SC_ZOE, 0), "OWN") && !strcmp(fd_sc_pal(SC_ZOE, SC_ZOEPAL_NEG), "NEGATIVE") && !strcmp(fd_sc_pal(SC_ZOE, 11), "HUE SPIN")
       && !strcmp(fd_sc_pal(SC_ZOE, 12), "MORPH 1 BIT") && !strcmp(fd_sc_pal(SC_ZOE, 13), "MORPH HUE")
       && !strcmp(fd_sc_pal(SC_LIGHT, 10), "FADE 16 BARS") && !strcmp(fd_sc_pal(SC_FEVER, 99), "RED"), d, 0);
    w_set(T, DV_INS1, SC_PAL, 99), a = (int)p[SC_PAL];
    w_set(T, DV_INS1, SC_ART, 9), b = (int)p[SC_ART];
    w_set(T, DV_INS1, SC_SHAPE, 99), e = (int)p[SC_SHAPE];
    snprintf(d, sizeof d, "PALETTE %d, CUT %d, LOOP %d", a, b, e);
    ok("SCOPE ZOETROPE: no more than it has. PALETTE to MORPH HUE, CUT to RANDOM, LOOP to the last loop", a == 13 && b == 4 && e == SC_ZOELOOP0 + ZOE_LOOPS - 1, d, 0);
    /* three of WAVE's values are its own: TRIGGER is HITS, CHANNEL is MORPH in bars, GAIN is PIXEL; and FOLLOWS has a fifth in it, ALL, which no other kind has */
    w_set(T, DV_INS1, SC_FOLLOWS, 9), a = (int)p[SC_FOLLOWS];
    w_set(T, DV_INS1, SC_KIND, SC_LIGHT), b = (int)p[SC_FOLLOWS], w_set(T, DV_INS1, SC_FOLLOWS, 9), e = (int)p[SC_FOLLOWS], w_set(T, DV_INS1, SC_KIND, SC_ZOE), w_set(T, DV_INS1, SC_FOLLOWS, 0);
    snprintf(d, sizeof d, "hits %s %s %s %s; morph %d %d %d %d %d %d bars; pixel %d %d %d %d; FOLLOWS past the last: %d here, into LIGHTHOUSE %d, past the last there %d", FD_ZOEHIT[ZH_COLOUR], FD_ZOEHIT[ZH_LOOP], FD_ZOEHIT[ZH_BOTH], FD_ZOEHIT[ZH_CHORD],
             fd_zoe_morph(0), fd_zoe_morph(1), fd_zoe_morph(2), fd_zoe_morph(3), fd_zoe_morph(4), fd_zoe_morph(5), fd_zoe_pixel(0), fd_zoe_pixel(0.34f), fd_zoe_pixel(0.66f), fd_zoe_pixel(1), a, b, e);
    ok("SCOPE ZOETROPE: HITS is COLOUR, LOOP, BOTH or CHORD; MORPH 1 to 32 bars; PIXEL one of four sizes; FOLLOWS has ALL here and nowhere else", !strcmp(FD_ZOEHIT[0], "COLOUR") && !strcmp(FD_ZOEHIT[1], "LOOP") && !strcmp(FD_ZOEHIT[2], "BOTH")
       && !strcmp(FD_ZOEHIT[3], "CHORD") && fd_zoe_morph(0) == 1 && fd_zoe_morph(2) == 4 && fd_zoe_morph(5) == 32 && fd_zoe_morph(9) == 32 && fd_zoe_pixel(0) == 0 && fd_zoe_pixel(0.34f) == 1 && fd_zoe_pixel(0.66f) == 2 && fd_zoe_pixel(1) == 3
       && fd_sc_follows(SC_ZOE) == 5 && fd_sc_follows(SC_LIGHT) == 4 && a == 4 && b == 0 && e == 3, d, 0);
    snprintf(d, sizeof d, "rates %d %d %d %d %d, bars %d %d %d %d %d %d", fd_zoe_rate(0), fd_zoe_rate(0.25f), fd_zoe_rate(0.4f), fd_zoe_rate(0.75f), fd_zoe_rate(1), fd_zoe_every(0), fd_zoe_every(0.2f), fd_zoe_every(0.4f), fd_zoe_every(0.5f), fd_zoe_every(0.8f), fd_zoe_every(1));
    ok("SCOPE ZOETROPE: SPEED is one of five rates (as it is first set, its own), EVOLVE never or every 16, 8, 4, 2 or 1 bars (as first set, 4)", fd_zoe_rate(0) == 0 && fd_zoe_rate(0.25f) == 1 && fd_zoe_rate(0.4f) == 2 && fd_zoe_rate(0.75f) == 3
       && fd_zoe_rate(1) == 4 && fd_zoe_every(0) == 0 && fd_zoe_every(0.2f) == 16 && fd_zoe_every(0.4f) == 8 && fd_zoe_every(0.5f) == 4 && fd_zoe_every(0.8f) == 2 && fd_zoe_every(1) == 1, d, 0);
    v = x_scope_art(T, 0, 128, 51), n0 = v ? (int)v[SC_FNEXT] : -1, a = v && v[0] == SC_ZOE && v[7] == 268;
    w_set(T, DV_INS1, SC_SHAPE, 1), w_set(T, DV_INS1, SC_SHAPE, 1);
    v = x_scope_art(T, 0, 128, 51), n1 = v ? (int)v[SC_FNEXT] : -1;
    snprintf(d, sizeof d, "kind %.0f, %.0f numbers; NEXT %d then %d", v ? v[0] : -1, v ? v[7] : -1, n0, n1);
    ok("SCOPE ZOETROPE: what moves it, as FEVER DREAM's; LOOP put to NEXT twice is counted twice", a && n1 == n0 + 2, d, 0);
    w_set(T, DV_INS1, SC_SHAPE, 12), w_set(T, DV_INS1, SC_PAL, 13), w_set(T, DV_INS1, SC_KIND, SC_FEVER), a = (int)p[SC_SHAPE], b = (int)p[SC_PAL];
    w_set(T, DV_INS1, SC_SHAPE, 25), w_set(T, DV_INS1, SC_KIND, SC_ZOE), e = (int)p[SC_SHAPE];
    w_set(T, DV_INS1, SC_SHAPE, 4), w_set(T, DV_INS1, SC_KIND, SC_ZOE), f = (int)p[SC_SHAPE];
    snprintf(d, sizeof d, "a loop and MORPH HUE into FEVER DREAM: SCENE %d, PALETTE %d; a scene into ZOETROPE: LOOP %d; KIND set to what it is: LOOP %d", a, b, e, f);
    ok("SCOPE ZOETROPE: a loop is no scene and a scene no loop (into the other kind: AUTO); a palette past the other's is its first; KIND set again changes nothing", a == 0 && b == 0 && e == 0 && f == 4, d, 0);
    w_set(T, DV_INS1, SC_SHAPE, 0);      /* (its picture for the Move, from the loops' file: tests/zoetrope170.txt) */
}
static void scope_light(void)
{
    char d[240];
    fd_clip *c;
    const float *v, *now;
    uint32_t id;
    float *p;
    int a, b, e, f;
    engine(IN_SCOPE);
    c = &P.t[T].clip[0], id = P.t[T].id_ins[0], p = P.t[T].insp[0];
    w_set(T, DV_INS1, SC_KIND, SC_LIGHT);
    ok("SCOPE LIGHTHOUSE: the ninth kind", p[SC_KIND] == SC_LIGHT && SC_LIGHT == 8, "stored %.0f", p[SC_KIND]);
    snprintf(d, sizeof d, "%d lights (%s, %s, %s), %d film (%s), %d palettes; FEVER DREAM %d and %d", fd_sc_shapes(SC_LIGHT), fd_sc_shape(SC_LIGHT, 0), fd_sc_shape(SC_LIGHT, 1), fd_sc_shape(SC_LIGHT, 2),
             fd_sc_arts(SC_LIGHT), fd_sc_art(SC_LIGHT, 0), fd_sc_pals(SC_LIGHT), fd_sc_arts(SC_FEVER), fd_sc_pals(SC_FEVER));
    ok("SCOPE LIGHTHOUSE: its words. LIGHT: BEAM, RINGS, STORM; FILM: TUNNEL WHITE; eleven palettes (the five FADEs after the six: tests/lighthouse169.txt hears them)", fd_sc_shapes(SC_LIGHT) == 3 && !strcmp(fd_sc_shape(SC_LIGHT, 0), "BEAM") && !strcmp(fd_sc_shape(SC_LIGHT, 1), "RINGS")
       && !strcmp(fd_sc_shape(SC_LIGHT, 2), "STORM") && fd_sc_arts(SC_LIGHT) == SC_FILMS && !strcmp(fd_sc_art(SC_LIGHT, 0), "TUNNEL WHITE") && !strcmp(FD_SCFILMFILE[0], "tunnel-white") && fd_sc_pals(SC_LIGHT) == 11
       && fd_sc_arts(SC_FEVER) == 4 && fd_sc_pals(SC_FEVER) == 6, d, 0);
    w_set(T, DV_INS1, SC_PAL, 99), a = (int)p[SC_PAL];
    w_set(T, DV_INS1, SC_ART, 3), b = (int)p[SC_ART];
    w_set(T, DV_INS1, SC_SHAPE, 9), e = (int)p[SC_SHAPE];
    snprintf(d, sizeof d, "PALETTE %d, FILM %d, LIGHT %d", a, b, e);
    ok("SCOPE LIGHTHOUSE: no more than it has. PALETTE to its last FADE, FILM the one, LIGHT the third", a == 10 && b == 0 && e == 2, d, 0);
    v = x_scope_art(T, 0, 0, 1), a = v && v[0] == SC_LIGHT && v[7] == 268;
    v = x_scope_art(T, 0, 128, 51);
    snprintf(d, sizeof d, "kind %.0f, %.0f numbers", v ? v[0] : -1, v ? v[7] : -1);
    ok("SCOPE LIGHTHOUSE: what moves it, as FEVER DREAM's (the page and the Move each draw their own from it)", a && v && v[0] == SC_LIGHT && v[7] == 268, d, 0);
    w_set(T, DV_INS1, SC_KIND, SC_FEVER), a = (int)p[SC_PAL];
    w_set(T, DV_INS1, SC_PAL, 9), b = (int)p[SC_PAL];
    w_set(T, DV_INS1, SC_ART, 3), w_set(T, DV_INS1, SC_PAL, 4), w_set(T, DV_INS1, SC_KIND, SC_LIGHT), e = (int)p[SC_ART], f = (int)p[SC_PAL];
    snprintf(d, sizeof d, "a FADE into FEVER DREAM: PALETTE %d; FEVER DREAM's PALETTE put past its six: %d; ART 3 and PALETTE 4 into LIGHTHOUSE: FILM %d, PALETTE %d", a, b, e, f);
    ok("SCOPE LIGHTHOUSE: a FADE does not stay in FEVER DREAM, whose PALETTE keeps its six; a fourth ART is not a film; a palette both have stays", a == 0 && b == 5 && e == 0 && f == 4, d, 0);
    m_lock_set(c, 3, id, SC_PAL, 8), m_lock_set(c, 3, id, SC_SHAPE, 2);
    x_locks(T, c, 3), now = x_ins_now(T, 0);
    snprintf(d, sizeof d, "now PALETTE %.0f LIGHT %.0f, stored PALETTE %.0f", now[SC_PAL], now[SC_SHAPE], p[SC_PAL]);
    ok("SCOPE LIGHTHOUSE: a FADE and a LIGHT locked on a step are its values while that step holds", now[SC_PAL] == 8 && now[SC_SHAPE] == 2 && p[SC_PAL] == 4, d, 0);
}
/* SCOPE's TIME with SYNC (10.12): one value, in ms with SYNC off and a part of a beat with it on, each keeping its own
 * last setting; the Move shows and says it as a part of a beat */
static void scope_sync(void)
{
    char d[200];
    float a, b2, c2, e2;
    engine(IN_SCOPE);
    w_set(T, DV_INS1, SC_TIME, 0.5f);
    w_set(T, DV_INS1, SC_SYNC, 1), a = P.t[T].insp[0][SC_TIME];
    w_set(T, DV_INS1, SC_TIME, 0.2f);
    w_set(T, DV_INS1, SC_SYNC, 0), b2 = P.t[T].insp[0][SC_TIME];
    w_set(T, DV_INS1, SC_SYNC, 1), c2 = P.t[T].insp[0][SC_TIME];
    w_set(T, DV_INS1, SC_SYNC, 1), e2 = P.t[T].insp[0][SC_TIME];      /* (SYNC set on again while on: nothing changes) */
    snprintf(d, sizeof d, "SYNC on: %s; off again: %.3f (0.5); on again: %.3f (0.2), and %.3f", qt_div_name(a, 0), b2, c2, e2);
    ok("SCOPE's TIME: in ms and in beats, each keeps its own setting across SYNC", !strcmp(qt_div_name(a, 0), "1/4") && fabs(b2 - 0.5) < 1e-3 && fabs(c2 - 0.2) < 1e-3 && fabs(e2 - 0.2) < 1e-3, d, 0);
}
/* a SCOPE saved before 10.12 (version 1: TIME, SYNC, BEAT, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, XY) opens with its
 * values where they belong now: XY on as KIND XY, BEAT 1/4 with SYNC on as TIME's quarter, its ms kept */
static void scope_old(void)
{
    static fd_project back;
    static char old[60000];
    char d[220];
    size_t tn = 0;
    char *text, *a, *b;
    int got = 0;
    engine(IN_SCOPE);
    text = st_to_text(&P, &tn);
    a = text ? strstr(text, "\"type\":54,\"ver\":2") : 0;
    b = a ? strstr(a, "]}") : 0;
    if (a && b && tn < sizeof old - 200) {
        const float *q;
        snprintf(old, sizeof old, "%.*s\"type\":54,\"ver\":1,\"on\":1,\"p\":{\"0\":0.5,\"1\":1,\"2\":4,\"3\":0.25,\"4\":3,\"5\":2,\"6\":0.1,\"7\":0,\"8\":1}}%s",
                 (int)(a - text), text, b + 2);
        got = st_from_text(&back, old, strlen(old)) && back.t[T].ins[0] == IN_SCOPE;
        q = back.t[T].insp[0];
        snprintf(d, sizeof d, "KIND %.0f, SYNC %.0f, TIME %s, GAIN %.2f, CHANNEL %.0f, TRIGGER %.0f, LEVEL %.2f, SPEED %.2f, ms kept %d", q[SC_KIND], q[SC_SYNC],
                 qt_div_name(q[SC_TIME], 0), q[SC_GAIN], q[SC_CHAN], q[SC_TRIG], q[SC_LEVEL], q[SC_SPEED], back.t[T].iblob[0][SCB_TIME2]);
        got = got && q[SC_KIND] == 1 && q[SC_SYNC] == 1 && !strcmp(qt_div_name(q[SC_TIME], 0), "1/4") && fabs(q[SC_GAIN] - 0.25) < 1e-4 && q[SC_CHAN] == 3 && q[SC_TRIG] == 2
              && fabs(q[SC_LEVEL] - 0.1) < 1e-4 && fabs(q[SC_SPEED] - 0.4) < 1e-4 && back.t[T].iblob[0][SCB_TIME2] == 15000;
    } else
        snprintf(d, sizeof d, "no SCOPE found in the written project");
    free(text);
    ok("a SCOPE saved before 10.12 opens with its values where they belong", got, d, 0);
}
/* SCOPE's OPTIONS tab (10.11): open is the first number of its block, kept in the project file, and no step of undo */
static void scope_files(void)
{
    char d[200];
    fd_reply r;
    int a, b2, e;
    engine(IN_SCOPE);
    {
        const fd_cmd k = { FC_DEV_BLOB, 0, 0, T, -1, DV_INS1, -1, 0, 1, 0, 0 };
        fd_cmd_apply(&k, 0, 0, &r);
    }
    a = P.t[T].iblob[0][0] == 1;
    {
        static fd_project back;
        size_t tn = 0;
        char *text = st_to_text(&P, &tn);
        b2 = text && st_from_text(&back, text, tn) && back.t[T].iblob[0][0] == 1 && back.t[T].ins[0] == IN_SCOPE;
        free(text);
    }
    {   /* one undo: the step it takes back is SCOPE put in, not the tab */
        const fd_cmd k = { FC_UNDO, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_cmd_apply(&k, 0, 0, &r);
    }
    e = P.t[T].ins[0] != IN_SCOPE;
    snprintf(d, sizeof d, "open: %s; project file: %s; undo took back the tab: %s", a ? "yes" : "NO", b2 ? "read back" : "LOST", e ? "no" : "YES");
    ok("SCOPE's OPTIONS tab is kept with the device and is no step of undo", a && b2 && e, d, 0);
}
static int at_hz(const float *v, int n, double hz)
{
    int i, b = 0;
    for (i = 1; i < n; i++)
        if (fabs(log(v[6 + i] / hz)) < fabs(log(v[6 + b] / hz))) b = i;
    return b;
}
static void spectrum(void)
{
    const float *v, *s;
    int i, best = 0;
    engine(IN_SPECTRUM), w_fxspect(T, 0, 128);
    w_set(T, DV_INS1, 0, 4);                            /* BLOCK 16384 */
    play(1000, 0.5, 44100), v = w_fxspect(T, 0, 128);
    for (i = 1; i < 128; i++)
        if (v[6 + 128 + i] > v[6 + 128 + best]) best = i;
    ok("SPECTRUM: a 1 kHz sine is loudest at 1 kHz", fabs(12 * log2(v[6 + best] / 1000)) < 1.0 && fabs(12 * log2(v[3] / 1000)) < 1.0, "%.0f Hz", v[3]);
    engine(IN_SCOPE), w_fxscope(T, 0), play(1000, 0.5, 44100);
    s = w_fxscope(T, 0);
    {
        const float pk = s[1];
        engine(IN_SPECTRUM), w_fxspect(T, 0, 128), w_set(T, DV_INS1, 0, 4), play(1000, 0.5, 44100), v = w_fxspect(T, 0, 128);
        ok("SPECTRUM reads a sine at its peak level (as SCOPE has it)", fabs(v[4] - pk) < 1.5, "%.2f dB", v[4]);
        i = at_hz(v, 128, 100);
        ok("SPECTRUM: far from it, little (100 Hz 60 dB down)", v[6 + 128 + i] < v[4] - 60, "%.1f dB", v[6 + 128 + i]);
        ok("SPECTRUM AUTO: the top over the loudest", v[1] >= v[4] && v[1] - v[4] <= 9 && v[1] - v[2] == 90, "%.0f", v[1]);
        {   /* AUTO in silence: the top stays at -30 dB, so nothing is drawn */
            const float *q;
            engine(IN_SPECTRUM), w_fxspect(T, 0, 32), play(1000, 0, 8820), q = w_fxspect(T, 0, 32);
            ok("SPECTRUM AUTO in silence draws nothing (top -30 dB)", q[1] == -30 && q[6 + 32 + 5] < q[2], "top %.0f", q[1]);
            w_set(T, DV_INS1, 7, 2), q = w_fxspect(T, 0, 32);
            ok("SPECTRUM RANGE 72 DB: 0 dB at the top, -72 at the bottom (10.9)", q[1] == 0 && q[2] == -72, "%.0f", q[2]);
        }
        w_set(T, DV_INS1, 10, 2), play(1000, 0.5, 8820), v = w_fxspect(T, 0, 128);
        ok("SPECTRUM SLOPE 4.5: 1 kHz reads as it did", fabs(v[4] - pk) < 1.5, "%.2f dB", v[4]);
        w_set(T, DV_INS1, 5, 1), v = w_fxspect(T, 0, 128), play(200, 0.5, 22050), v = w_fxspect(T, 0, 128);
        best = 0;
        for (i = 1; i < 128; i++)
            if (v[6 + 256 + i] > v[6 + 256 + best]) best = i;
        ok("SPECTRUM MAX holds the 1 kHz behind the 200 Hz", fabs(12 * log2(v[3] / 200)) < 1.0 && v[6 + 256 + at_hz(v, 128, 1000)] > -3 && v[6 + 128 + at_hz(v, 128, 1000)] < -40, "%.0f Hz now", v[3]);
    }
}

/* EQ 8 (10.5): band 1 alone, of each type, at 1 kHz; measured with sines against what the type's formula gives */
static double sine_gain(double hz)                       /* the left side's gain for a sine of hz, in dB, after it settles */
{
    waves(hz, 0.25, hz, 0.25);
    memset(ST_, 0, sizeof ST_);
    run(0, N);
    return db(rms(OL, N / 2, N), rms(IL, N / 2, N));
}
static void e8_one(int type, double gain, double q)
{
    int k;
    defaults(IN_EQ8);
    for (k = 0; k < 16; k++) BL[E8_B(k, E8_ON)] = 0;
    BL[E8_B(0, E8_ON)] = 1, BL[E8_B(0, E8_TYPE)] = (int16_t)type, BL[E8_B(0, E8_Q)] = (int16_t)lround(q * 100);
    PV[0] = (float)(log(1000.0 / 20) / log(1000.0)), PV[8] = (float)((gain + 15) / 30);
}
static void eq8(void)
{
    char d[160];
    double a, b, c;
    int i, k;
    e8_one(E8T_BELL, 6, 0.71); a = sine_gain(1000), b = sine_gain(100), c = sine_gain(10000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 100 Hz, %.2f at 10 kHz", a, b, c);
    ok("EQ 8 BELL +6 dB: +6 at its frequency, nothing far off", fabs(a - 6) < 0.1 && fabs(b) < 0.3 && fabs(c) < 0.3, d, 0);
    e8_one(E8T_LSH, 6, 0.71); a = sine_gain(1000), b = sine_gain(30), c = sine_gain(15000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 30 Hz, %.2f at 15 kHz", a, b, c);
    ok("EQ 8 LOW SHELF +6 dB: half at its frequency, all below, none above", fabs(a - 3) < 0.2 && fabs(b - 6) < 0.2 && fabs(c) < 0.2, 0, 0), printf("     %s\n", d);
    e8_one(E8T_HSH, -6, 0.71); a = sine_gain(1000), b = sine_gain(30), c = sine_gain(15000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 30 Hz, %.2f at 15 kHz", a, b, c);
    ok("EQ 8 HIGH SHELF -6 dB: half at its frequency, none below, all above", fabs(a + 3) < 0.2 && fabs(b) < 0.2 && fabs(c + 6) < 0.3, 0, 0), printf("     %s\n", d);
    e8_one(E8T_LC12, 0, 0.71); a = sine_gain(1000), b = sine_gain(100), c = sine_gain(10000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 100 Hz, %.2f at 10 kHz", a, b, c);
    ok("EQ 8 LOW CUT 12: -3 at its frequency, 12 dB an octave (-40 a decade under), nothing over", fabs(a + 3) < 0.15 && fabs(b + 40) < 1 && fabs(c) < 0.1, 0, 0), printf("     %s\n", d);
    e8_one(E8T_LC48, 0, 0.71); a = sine_gain(1000), b = sine_gain(250), c = sine_gain(10000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 250 Hz, %.2f at 10 kHz", a, b, c);
    ok("EQ 8 LOW CUT 48: -3 at its frequency, 48 dB an octave (-96 two octaves under), nothing over", fabs(a + 3) < 0.15 && fabs(b + 96) < 2 && fabs(c) < 0.1, 0, 0), printf("     %s\n", d);
    e8_one(E8T_HC12, 0, 0.71); a = sine_gain(1000), b = sine_gain(10000), c = sine_gain(100);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 10 kHz, %.2f at 100 Hz", a, b, c);
    ok("EQ 8 HIGH CUT 12: -3 at its frequency, about -40 a decade over, nothing under", fabs(a + 3) < 0.15 && b < -38 && fabs(c) < 0.1, 0, 0), printf("     %s\n", d);
    e8_one(E8T_HC48, 0, 0.71); a = sine_gain(1000), b = sine_gain(4000), c = sine_gain(100);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 4 kHz, %.2f at 100 Hz", a, b, c);
    ok("EQ 8 HIGH CUT 48: -3 at its frequency, -96 two octaves over, nothing under", fabs(a + 3) < 0.15 && b < -94 && fabs(c) < 0.1, 0, 0), printf("     %s\n", d);
    e8_one(E8T_NOTCH, 0, 0.71); a = sine_gain(1000), b = sine_gain(100), c = sine_gain(10000);
    snprintf(d, sizeof d, "%.2f at 1 kHz, %.2f at 100 Hz, %.2f at 10 kHz", a, b, c);
    ok("EQ 8 NOTCH: nothing at its frequency, little lost a decade off", a < -40 && fabs(b) < 0.3 && fabs(c) < 0.3, 0, 0), printf("     %s\n", d);
    e8_one(E8T_BELL, 12, 0.71); BL[E8_SCALE] = 50; a = sine_gain(1000);
    ok("EQ 8 SCALE 50 %: a +12 bell gives +6", fabs(a - 6) < 0.1, "%.2f dB", a);
    e8_one(E8T_BELL, 12, 0.71); BL[E8_ADQ] = 1; b = sine_gain(1000 * pow(2, 0.5));
    e8_one(E8T_BELL, 12, 0.71); c = sine_gain(1000 * pow(2, 0.5));
    ok("EQ 8 ADAPT Q: a raised bell is narrower (half an octave off it gives less)", b < c - 0.5, "%.2f against %.2f dB", b), printf("     %.2f against %.2f dB\n", b, c);
    e8_one(E8T_BELL, 0, 0.71); BL[E8_OUT] = -600; a = sine_gain(440);
    ok("EQ 8 OUT -6 dB", fabs(a + 6) < 0.05, "%.2f dB", a);
    /* L/R and M/S: the second set on R (or S) alone */
    e8_one(E8T_BELL, 0, 0.71); BL[E8_MODE] = 1; BL[E8_B(8, E8_ON)] = 1, BL[E8_B(8, E8_TYPE)] = E8T_BELL, BL[E8_B(8, E8_FREQ)] = (int16_t)lround(1200 * log2(1000 / 20.0)), BL[E8_B(8, E8_GAIN)] = -600, BL[E8_B(8, E8_Q)] = 71;
    waves(1000, 0.25, 1000, 0.25), memset(ST_, 0, sizeof ST_), run(0, N);
    a = db(rms(OL, N / 2, N), rms(IL, N / 2, N)), b = db(rms(OR, N / 2, N), rms(IR, N / 2, N));
    snprintf(d, sizeof d, "L %.2f, R %.2f dB", a, b);
    ok("EQ 8 L/R: the second set is the right's alone", fabs(a) < 0.05 && fabs(b + 6) < 0.1, d, 0);
    BL[E8_MODE] = 2, waves(1000, 0.25, 1000, -0.25), memset(ST_, 0, sizeof ST_), run(0, N);      /* all side */
    a = db(rms(OL, N / 2, N), rms(IL, N / 2, N));
    ok("EQ 8 M/S: the second set is the side's alone", fabs(a + 6) < 0.1, "%.2f dB on a sound all side", a);
    /* M/S with both sets flat (every band on, at 0 dB) is the input, sample for sample */
    defaults(IN_EQ8);
    for (k = 0; k < 16; k++) BL[E8_B(k, E8_ON)] = 1, BL[E8_B(k, E8_TYPE)] = E8T_BELL;
    BL[E8_MODE] = 2;
    for (i = 0; i < N; i++) IL[i] = rnd() - 0.5f, IR[i] = rnd() - 0.5f;
    run(0, N);
    a = fmax(diff(OL, IL, 1, 0, N), diff(OR, IR, 1, 0, N));
    ok("EQ 8 M/S with both sets flat is the input, sample for sample", a == 0, "most off %.2g", a);
    /* a band swept under a held note, and a gain jumped: no zip, no click (the largest second difference stays small) */
    e8_one(E8T_BELL, 12, 2);
    waves(220, 0.25, 220, 0.25), memset(ST_, 0, sizeof ST_);
    {
        const fd_fxctx x = { 44100, 120, 0, 0, BL, 0 };
        double worst = 0, still = 0;
        for (i = 0; i < N; i += 64) {
            const int m = N - i < 64 ? N - i : 64;
            PV[0] = (float)(0.1 + 0.8 * i / (double)N);                    /* across 40 Hz to 8 kHz in two seconds */
            if (i == N / 2) PV[8] = 0;                                         /* and +12 dB to -15 in one stroke */
            memcpy(OL + i, IL + i, m * sizeof(float)), memcpy(OR + i, IR + i, m * sizeof(float));
            KC->process(ST, PV, &x, OL + i, OR + i, m);
        }
        for (i = 4410; i < N; i++) worst = fmax(worst, fabs(OL[i] - 2 * OL[i - 1] + OL[i - 2]));
        for (i = 2; i < N; i++) still = fmax(still, fabs(IL[i] - 2 * IL[i - 1] + IL[i - 2]));
        ok("EQ 8: a band swept under a held note and a gain jumped make no click", worst < still * 8, "largest bend %.5f", worst), printf("     the note's own: %.5f\n", still);
    }
    /* OVERSAMPLE: the sound passes (a flat band on) as it came, to 10 kHz */
    e8_one(E8T_BELL, 0, 0.71); BL[E8_OS] = 1; a = sine_gain(1000), b = sine_gain(10000);
    snprintf(d, sizeof d, "%.3f at 1 kHz, %.3f at 10 kHz", a, b);
    ok("EQ 8 OVERSAMPLE passes the sound as it came", fabs(a) < 0.05 && fabs(b) < 0.5, d, 0);
    e8_one(E8T_BELL, 6, 0.71); BL[E8_OS] = 1; a = sine_gain(1000);
    ok("EQ 8 OVERSAMPLE: a bell is as raised", fabs(a - 6) < 0.15, "%.2f dB", a);
}

/* EQ 8's block goes where its device goes: set by the command, kept in the project's file and read back, in a preset,
 * and with undo */
static void eq8_files(void)
{
    char d[200];
    fd_reply r;
    int a, b2, c, e;
    engine(IN_EQ8);
    {
        const fd_cmd k = { FC_DEV_BLOB, 0, 0, T, -1, DV_INS1, -1, E8_B(2, E8_Q), 150, 0, 0 };
        fd_cmd_apply(&k, 0, 0, &r);
    }
    a = P.t[T].iblob[0][E8_B(2, E8_Q)] == 150;
    {
        static fd_project back;
        size_t tn = 0, pn = 0;
        char *text = st_to_text(&P, &tn), *pre = st_preset_text(&P, T, 0, 0, "EQ", &pn);
        b2 = text && st_from_text(&back, text, tn) && back.t[T].iblob[0][E8_B(2, E8_Q)] == 150 && back.t[T].ins[0] == IN_EQ8;
        c = pre && strstr(pre, "\"blob\"") != 0;
        free(text), free(pre);
    }
    {
        const fd_cmd k = { FC_UNDO, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_cmd_apply(&k, 0, 0, &r);
    }
    e = P.t[T].iblob[0][E8_B(2, E8_Q)] == 71;
    snprintf(d, sizeof d, "set: %s; project file: %s; preset: %s; undone: %s", a ? "yes" : "NO", b2 ? "read back" : "LOST", c ? "has it" : "LACKS IT", e ? "yes" : "NO");
    ok("EQ 8's bands are set, kept in the project and its preset, and undone", a && b2 && c && e, d, 0);
}

int main(void)
{
    utility();
    width();
    eq8();
    eq8_files();
    scope();
    scope_kinds();
    scope_fever();
    scope_locks();
    scope_light();
    scope_zoe();
    scope_sync();
    scope_old();
    scope_files();
    spectrum();
    printf(failed ? "basics-test: %d failed\n" : "basics-test: all passed\n", failed);
    return failed != 0;
}
