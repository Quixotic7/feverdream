/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of LOFI (core/fx.c, docs/M0-AUDIT.md 35): a steady wave is let into a track that holds one, and what each of
 * its eight values does to the wave is measured. Nothing here is heard: whether it sounds good is not checked. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

float *w_in(void);

static int failed;
static char d[600];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
#define T 6
#define SEC 4
#define N (44100 * SEC)
#define F0 (44100.0 / (2 * M_PI * 9.0))                 /* the wave let in: 779.9 Hz */
static float OUT[N];
static long g_frame;

/* a fresh engine with the wave coming into track 7 on both sides alike, and, with lofi, a LOFI in its chain set to
 * change nothing */
static void fresh(int lofi)
{
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    C(FC_ROUTE, -1, -1, PT_AUDIO_IN, FD_PORT(T, PT_AU_IN), 1, 2);        /* the left side of the input, to both sides of the track */
    w_set(T, DV_MIX, MX_S1, 0), w_set(T, DV_MIX, MX_S2, 0);
    if (lofi) {
        int i;
        w_insadd(T, -1, IN_LOFI);
        for (i = 0; i < 8; i++)
            w_set(T, DV_INS1, i, 0);
        w_set(T, DV_INS1, 7, 4);                        /* FRZ TIME: 1/16 */
    }
    g_frame = 0;
}
static void run(void)
{
    long n = 0;
    int k;
    while (n < N) {
        float *in = w_in();
        const float *o;
        for (k = 0; k < 128; k++)
            in[k] = in[128 + k] = 0.3f * (float)sin((double)(g_frame + k) / 9.0);
        o = w_render(128);
        for (k = 0; k < 128 && n < N; k++)
            OUT[n++] = o[k];
        g_frame += 128;
    }
}
static double level_at(double hz, long from, long to)   /* how much of that pitch is in it (Goertzel), as an amplitude */
{
    const double w = 2 * M_PI * hz / 44100.0, c = 2 * cos(w);
    double s1 = 0, s2 = 0;
    long i;
    for (i = from; i < to; i++) {
        const double s = OUT[i] + c * s1 - s2;
        s2 = s1, s1 = s;
    }
    return 2 * sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / (double)(to - from);
}
static double peak(void) { long i; double m = 0; for (i = 4410; i < N; i++) m = fabs(OUT[i]) > m ? fabs(OUT[i]) : m; return m; }
static double rms(void) { long i; double m = 0; for (i = 4410; i < N; i++) m += (double)OUT[i] * OUT[i]; return sqrt(m / (N - 4410)); }
static int cmpf(const void *a, const void *b) { return *(const float *)a < *(const float *)b ? -1 : *(const float *)a > *(const float *)b; }
static int levels(void)                                 /* how many different values the sound takes */
{
    static float S[N];
    long i;
    int n = 1;
    memcpy(S, OUT, sizeof S);
    qsort(S + 4410, N - 4410, sizeof S[0], cmpf);
    for (i = 4411; i < N; i++)
        n += S[i] - S[i - 1] > 1e-6f;
    return n;
}
static double held(void)                                /* how many frames in a row the sound stays as it is, on average */
{
    long i, runs = 1;
    for (i = 4411; i < N; i++)
        runs += OUT[i] != OUT[i - 1];
    return (double)(N - 4410) / (double)runs;
}

/* the share of the time the sound is silent, and how many holes that is: a hole is 200 frames and more of nothing (a
 * wave's own crossing of nothing is one frame) */
static double silent(int *holes)
{
    long i, run = 0, n = 0;
    *holes = 0;
    for (i = 4410; i < N; i++) {
        run = fabsf(OUT[i]) < 1e-5f ? run + 1 : 0;
        n += run >= 200;
        *holes += run == 200;
    }
    return (double)n / (N - 4410);
}

int main(void)
{
    static float REF[N], AGAIN[N];
    const fd_devtype *y;
    double a, b, c2;
    long i, n;
    int holes, k;

    fresh(0);
    run();
    memcpy(REF, OUT, sizeof REF);
    fresh(1);
    run();
    for (n = 0, a = 0, i = 0; i < N; i++)
        n += OUT[i] != REF[i], a = fabs((double)OUT[i] - REF[i]) > a ? fabs((double)OUT[i] - REF[i]) : a;
    y = r_type_ins(IN_LOFI);
    snprintf(d, sizeof d, "the wave comes out at %.4f with it and without; %ld of %d frames differ, by at most %.1g. In the catalog: %s, %d values, cost class %d, picture \"%s\"", peak(), n, N, a,
             y ? y->dev->name : "(not there)", y ? y->dev->npar : 0, y ? y->cost : -1, y ? y->panel : "");
    ok("with every value at nothing and 16 bits, LOFI changes nothing", peak() > 0.05 && n == 0 && y && y->dev->npar == 8 && y->lock, d);

    fresh(1);
    w_set(T, DV_INS1, 0, 12);                           /* BITS: 4 */
    run();
    k = levels();
    w_set(T, DV_INS1, 0, 15);                           /* 1 */
    run();
    snprintf(d, sizeof d, "at 4 bits the wave takes %d different values; at 1 bit %d, and is still a wave (its level %.2f)", k, levels(), rms());
    ok("BITS leaves the sound fewer levels to be at, and one bit is a square, not silence", k >= 4 && k <= 17 && levels() <= 3 && rms() > 0.1, d);

    fresh(1);
    a = held();
    w_set(T, DV_INS1, 2, 0.5f);                         /* REDUX */
    run();
    b = held();
    w_set(T, DV_INS1, 2, 1.0f);
    run();
    snprintf(d, sizeof d, "with REDUX at half a value is held for %.1f frames on average, at full for %.1f (one in a hundred frames is kept)", b, held());
    ok("REDUX keeps fewer samples and holds each", b > 8 && b < 12 && held() > 80 && held() < 110, d);
    (void)a;

    fresh(1);
    run();
    a = peak() / rms();
    w_set(T, DV_INS1, 1, 1.0f);                         /* DRIVE */
    run();
    b = peak() / rms();
    snprintf(d, sizeof d, "the wave's peak is %.2f times its average level as it comes in (a sine's is 1.41), and %.2f driven hard (a square's is 1)", a, b);
    ok("DRIVE flattens the wave's tops", a > 1.38 && a < 1.45 && b < 1.12, d);

    fresh(1);
    w_set(T, DV_INS1, 4, (float)(log(200.0) / log(4000.0)));    /* MOD RATE: 200 Hz */
    w_set(T, DV_INS1, 5, 1.0f);                         /* MOD DEPTH: all of it */
    run();
    a = level_at(F0, 4410, N), b = level_at(F0 - 200, 4410, N), c2 = level_at(F0 + 200, 4410, N);
    snprintf(d, sizeof d, "multiplied by a 200 Hz sine, the wave's own pitch (%.0f Hz) is at %.5f and the two beside it, 200 Hz below and above, at %.4f and %.4f", F0, a, b, c2);
    ok("MOD RATE and MOD DEPTH put the sound's pitches beside where they were", a < 0.002 && b > 0.02 && c2 > 0.02 && fabs(b - c2) < 0.01, d);

    fresh(1);
    w_set(T, DV_INS1, 3, 0.5f);                         /* DROP */
    run();
    a = silent(&holes);
    w_set(T, DV_INS1, 3, 1.0f);
    run();
    b = silent(&k);
    snprintf(d, sizeof d, "at half, %d holes in four seconds, silent %.0f%% of the time; at full, %d holes, silent %.0f%% of the time", holes, a * 100, k, b * 100);
    ok("DROP cuts holes in the sound, more and longer as it is turned up", holes >= 3 && holes < 40 && a > 0.01 && a < 0.5 && k > holes && b > a * 1.5 && b < 0.97, d);

    fresh(1);
    w_set(T, DV_INS1, 6, 1.0f);                         /* FREEZE, pieces a sixteenth long: 5512 frames at this tempo */
    run();
    for (n = 0, i = 4410 + 5512; i < N; i++)            /* a frozen piece is the same again 5512 frames on; the wave itself is turned over there */
        n += fabsf(OUT[i]) > 0.02f && OUT[i] == OUT[i - 5512];
    a = (double)n / (N - 4410);
    memcpy(AGAIN, OUT, sizeof AGAIN);
    fresh(1);
    w_set(T, DV_INS1, 6, 1.0f);
    run();
    for (k = 0, i = 0; i < N; i++)
        k += OUT[i] != AGAIN[i];
    for (holes = 0, i = 0; i < N; i++)
        holes += OUT[i] != REF[i];
    snprintf(d, sizeof d, "%.0f%% of the four seconds is a piece of a sixteenth played again; made a second time from the start, %d frames differ from the first", a * 100, k);
    ok("FREEZE plays a piece of what just went by again, FRZ TIME long by the clock, and the same way each time", a > 0.1 && k == 0 && holes > 1000, d);

    fresh(1);
    w_set(T, DV_INS1, 6, 1.0f);
    w_set(T, DV_INS1, 7, 0);                            /* FRZ TIME: by chance */
    run();
    {
        static const int LEN[7] = { 1378, 2756, 3675, 5512, 7350, 11025, 22050 };
        int seen = 0;
        for (k = 0; k < 7; k++) {
            for (n = 0, i = 4410 + LEN[k]; i < N; i++)
                n += fabsf(OUT[i]) > 0.02f && OUT[i] == OUT[i - LEN[k]];
            seen += n > 400;
        }
        snprintf(d, sizeof d, "pieces of %d different lengths were played again in four seconds", seen);
        ok("with FRZ TIME at RANDOM the pieces are of different lengths", seen >= 3, d);
    }

    {
        int c0, c1;
        w_init();
        w_new();
        c0 = rm_get()->cost;
        w_insadd(1, -1, IN_LOFI);
        c1 = rm_get()->cost;
        snprintf(d, sizeof d, "a LOFI adds %.1f percent of a block on the Move to what a project is reckoned at (measured there at 0.58 with everything in it at work: its class's upper edge is what is reckoned)", (c1 - c0) / 10.0);
        ok("it is reckoned in a project's cost as a medium device", c1 - c0 == 20, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
