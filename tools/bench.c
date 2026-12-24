/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The block-time benchmark (docs/M0-AUDIT.md, M0b). It plays each scene of tools/scenes.h through the engine, with
 * no sound card, and times every block of 128 frames. A block lasts 2902 microseconds at 44.1 kHz, which is all the
 * time the audio thread has to make it; the design's proposed gate is the 99th percentile under 70% of that.
 *
 *   fd-bench [--seconds N] [--ftz] [--core N]          every scene, a process each
 *   fd-bench SCENE [--seconds N] [--ftz] [--core N]    one scene, in this process
 *
 *   --seconds N   how long each scene is played (default 30; `tail` always plays its own length)
 *   --ftz         flush tiny numbers to zero, as an audio thread usually asks the processor to (the Move host does
 *                 not yet): compare with and without to see what fading tails cost
 *   --core N      Linux only: stay on that processor core
 *
 *   fd-bench --devices [--scale X]                     what one of each kind of device costs, and its cost class
 *   fd-bench --instruments [--seconds N] [--ftz]       each instrument alone, eight keys held at its defaults: its blocks'
 *                                                      mean, p99 and longest, and how many were over the block's time
 *                                                      (docs/DEVICES-PLAN.md 7.5: which instrument is over its budget)
 *   fd-bench --stretch [--scale X] [--spread N]        what an audio clip's modes and ELASTICAT's warps cost; N WARP
 *                                                      searches a block done early (2; 0 for each when due)
 *
 *   fd-bench --shapes [--seconds N]                    what notes with a bend of their own cost, sixty-four at a time (809)
 *
 *   A kind's cost is measured against the same session without it: an instrument holding eight notes, a kit's
 *   sixteen pads all struck, four of an effect on a track that is sounding. --scale multiplies the times before
 *   they are classed: run on a desk, 15 is about what the Move is slower by (docs/M0-AUDIT.md 11); run on the Move,
 *   leave it at 1. Classes: light under 0.5% of a block for one, medium under 2%, heavy from there. The class each
 *   kind carries in the registry (core/devices.c) is printed beside the one measured.
 *
 * This measures the engine's arithmetic only. It runs at ordinary priority, so on a busy machine the longest block
 * includes whatever else the system did; the percentiles are the honest figures. The SPI transfer, the screen and
 * the control thread of the real host are not in it. */
#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sched.h>
#endif
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

#include "scenes.h"
#include "quartet.h"
#include "waves.h"
#include "strum.h"
#include "evil.h"
#include "brackish.h"
#include "device.h"
#include "glide.h"
extern const fd_inclass E_BRACKISH;
#include "evilhash.h"
#include "elasti.h"

#define BLOCK_US (128.0 * 1e6 / FD_SR)

static void flush_to_zero(void)
{
#if defined(__aarch64__)
    uint64_t v;
    __asm__ volatile("mrs %0, fpcr" : "=r"(v));
    v |= (uint64_t)1 << 24;
    __asm__ volatile("msr fpcr, %0" : : "r"(v));
#elif defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}

static int cmp(const void *a, const void *b) { return *(const float *)a < *(const float *)b ? -1 : *(const float *)a > *(const float *)b; }

static int one(const fd_scene *sc, double seconds, int ftz, int core)
{
    const double secs = sc->mid ? sc->seconds : seconds;
    const long blocks = (long)(secs * FD_SR / 128), warm = FD_SR / 128, mid = (long)(sc->mid_at * FD_SR / 128);
    float *us = malloc(sizeof(float) * (size_t)blocks);
    double sum = 0;
    long i, n = 0, over70 = 0, over100 = 0;
    int voices = 0;
    float peak = 0;
    if (!us)
        return 2;
#ifdef __linux__
    if (core >= 0) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(core, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0)
            perror("fd-bench: --core");
    }
#else
    (void)core;
#endif
    if (ftz)
        flush_to_zero();
    w_init();
    sc->start();
    for (i = 0; i < blocks; i++) {
        double t0, t1;
        const float *o;
        int k;
        if (sc->mid && i == mid)
            sc->mid();
        t0 = now_us();
        o = w_render(128);
        t1 = now_us();
        for (k = 0; k < 256; k++)
            if (fabsf(o[k]) > peak)
                peak = fabsf(o[k]);
        if (d_voices() > voices)
            voices = d_voices();
        if (i < warm)                                   /* the first second: caches and first notes, not counted */
            continue;
        us[n++] = (float)(t1 - t0);
        sum += t1 - t0;
        over70 += t1 - t0 > BLOCK_US * 0.7;
        over100 += t1 - t0 > BLOCK_US;
    }
    qsort(us, (size_t)n, sizeof(float), cmp);
    printf("%-11s %s %6ld %7.0f %7.0f %7.0f %7.0f %7.0f %6.1f%% %6ld %6ld %5d %6.3f\n", sc->name, ftz ? "ftz" : "   ", n,
           sum / (double)n, (double)us[n / 2], (double)us[n * 99 / 100], (double)us[n * 999 / 1000], (double)us[n - 1],
           (double)us[n * 99 / 100] / BLOCK_US * 100.0, over70, over100, voices, (double)peak);
    free(us);
    return 0;
}

/* ------------------------------------------------------------------ each instrument, eight keys held (7.5) */
static int instruments(double seconds)
{
    static const struct { int en; const char *name; } EN[] = {
        { EN_SUB, "SUB" }, { EN_FM, "FM" }, { EN_PLUCK, "PLUCK" }, { EN_TONE, "FM TONE" }, { EN_ELASTI, "ELASTICAT" },
        { EN_JUNE, "JUNE" }, { EN_QUARTET, "QUARTET" }, { EN_WAVES, "WAVES" }, { EN_STRUM, "STRUM" }, { EN_EVIL, "EVIL GENIUS" },
        { EN_BRACKISH, "BRACKISH" }, { EN_BADREC, "BAD RECEPT" },
    };
    static const int KEYS[8] = { 48, 52, 55, 59, 62, 64, 67, 71 };
    const long blocks = (long)(seconds * FD_SR / 128);
    float *us = malloc(sizeof(float) * (size_t)blocks);
    int e, k, over_any = 0;
    printf("a block lasts %.0f us; each instrument alone on track 2, eight keys held at velocity 110, %.0f s\n", BLOCK_US, seconds);
    printf("%-12s %8s %8s %8s %8s %6s %6s\n", "instrument", "mean", "p99", "longest", "of block", ">70%", "late");
    for (e = 0; e < (int)(sizeof EN / sizeof EN[0]); e++) {
        long i, n70 = 0, late = 0;
        double m = 0;
        w_init(), w_new(), w_master(0.3f);
        K(FC_TRACK_TYPE, 1, -1, -1, TY_SYNTH, 0, 0, 0);
        K(FC_ENGINE, 1, -1, -1, EN[e].en, 0, 0, 0);
        for (k = 0; k < 8; k++)
            K(FC_PAD, 1, -1, -1, KEYS[k], 110, 0, 0);
        for (i = 0; i < 100; i++)                       /* (past the attacks' first blocks and the first touch of memory) */
            w_render(128);
        for (i = 0; i < blocks; i++) {
            const double t0 = now_us();
            w_render(128);
            us[i] = (float)(now_us() - t0);
            m += us[i];
            n70 += us[i] > BLOCK_US * 0.7;
            late += us[i] > BLOCK_US;
        }
        m /= (double)blocks;
        qsort(us, (size_t)blocks, sizeof(float), cmp);
        printf("%-12s %8.1f %8.1f %8.1f %7.1f%% %6ld %6ld\n", EN[e].name, m, (double)us[blocks * 99 / 100], (double)us[blocks - 1],
               100 * (double)us[blocks * 99 / 100] / BLOCK_US, n70, late);
        over_any |= late > 0;
    }
    free(us);
    return over_any;
}

/* ------------------------------------------------------------------ one of each kind of device */
static double g_p99, g_max;                             /* the last timing's 99th percentile and slowest block, for what must not be late */
static double block_us(long blocks, void (*each)(long))
{
    float *us = malloc(sizeof(float) * (size_t)blocks);
    double m;
    long i, n = 0;
    for (i = 0; i < blocks + 300; i++) {
        double t0;
        if (each)
            each(i);
        t0 = now_us();
        w_render(128);
        if (i >= 300)
            us[n++] = (float)(now_us() - t0);
    }
    qsort(us, (size_t)n, sizeof(float), cmp);
    g_p99 = n ? (double)us[n * 99 / 100] : 0;
    g_max = n ? (double)us[n - 1] : 0;
    /* the mean of the quicker four fifths: finer than the clock's own step, and */
    for (i = 0, m = 0; i < n * 4 / 5; i++)              /* without the blocks the rest of the machine got in the way of */
        m += (double)us[i];
    m /= (double)(n * 4 / 5);
    free(us);
    return m;
}
static int g_t, g_n, g_base;                            /* which track is played, how many notes, from which pitch */
static void strike(long i)                              /* the notes pressed again every 32 blocks, let go half way */
{
    int k;
    if (i % 32 == 0 || i % 32 == 16)
        for (k = 0; k < g_n; k++)
            K(FC_PAD, g_t, -1, -1, g_base + (g_t == 0 ? k : k * 3), i % 32 ? 0 : 100, 0, 0);
}
static void session(int t, int n, int base)
{
    w_init();
    w_new();
    w_master(0.3f);
    g_t = t, g_n = n, g_base = base;
}
/* what the strips' places cost (docs/M0-AUDIT.md 227): a synth holding four notes with both sends up, then three more
 * effects on each return and four on the master, every one of the dearer kinds, against the Move's budget of 70% */
static int strips(double scale)
{
    static const int MORE[10] = { IN_REVERB, IN_ECF + 12, IN_ECF + 9, IN_ECF + 6, IN_ECF + 15, IN_ECF + 9, IN_COMP, IN_EQ, IN_REVERB, IN_ECF + 16 };     /* REVERB, TAPE ECHO, PHASER; BLACK HOLE, RINGS, PHASER; COMP, EQ, REVERB, LIMIT */
    const long blocks = 6000;
    double before, after, p99a, p99b;
    int k, put = 0;
    session(1, 4, 48);
    w_set(1, DV_MIX, MX_S1, 0.8f), w_set(1, DV_MIX, MX_S2, 0.8f);
    before = block_us(blocks, strike), p99b = g_p99;
    session(1, 4, 48);
    w_set(1, DV_MIX, MX_S1, 0.8f), w_set(1, DV_MIX, MX_S2, 0.8f);
    for (k = 0; k < 10; k++)
        put += K(FC_STRIP_FX, -1, -1, -1, k < 3 ? 0 : k < 6 ? 1 : 2, 0, MORE[k], 0) >= 0;
    after = block_us(blocks, strike), p99a = g_p99;
    printf("the strips: %d effects put on (three on each return, four on the master)\n", put);
    printf("block, mean of the quicker four fifths: %.1f us before, %.1f us after: %.1f us more, %.2f%% of a block%s\n", before, after, after - before,
           100 * (after - before) * scale / BLOCK_US, scale != 1 ? " (scaled)" : "");
    printf("99th percentile: %.1f us before (%.1f%%), %.1f us after (%.1f%%)%s; the Move's budget is 70%%\n", p99b, 100 * p99b * scale / BLOCK_US, p99a, 100 * p99a * scale / BLOCK_US,
           scale != 1 ? ", scaled" : "");
    return put != 10;
}
static int devices(double scale)
{
    static const char *const CLASS[4] = { "none", "light", "medium", "heavy" };
    const long blocks = 4000;
    double quiet, chord;
    int i, j, k, differ = 0;
    session(1, 0, 48);
    quiet = block_us(blocks, strike);                  /* an empty project: the returns and the master run all the time */
    session(1, 4, 48);
    chord = block_us(blocks, strike);                  /* a sub synth holding four notes: what an effect is given to work on */
    printf("a block lasts %.0f us. Times are for one device, on this machine%s\n", BLOCK_US, scale != 1 ? ", then scaled" : "");
    printf("%-13s %-10s %9s %9s %8s  %-7s %s\n", "device", "kind", "us", "scaled", "of block", "class", "registry");
    for (i = 0; i < r_type_n(); i++) {
        const fd_devtype *y = r_type_at(i);
        double us = -1;
        int cls;
        if (y->category == CAT_INSTRUMENT && y->kind == EN_QUARTET) {       /* one voice of four oscillators, timed whole, every one of its sixteen cables at audio rate (docs/DEVICES-PLAN.md 5.2) */
            static const int CAB[16][2] = { { QO_FOUT1, QI_FIN2 }, { QO_FOUT2, QI_CUT1 }, { QO_OSC1, QI_FM2 }, { QO_OSC2, QI_FM3 }, { QO_OSC3, QI_FM4 }, { QO_OSC4, QI_PWM1 },
                { QO_MIX, QI_PWM2 }, { QO_L1NOISE, QI_A1IN }, { QO_OSC1, QI_A1CV }, { QO_ATT1, QI_MX2 }, { QO_FOUT1, QI_DT1 }, { QO_FOUT2, QI_DFB2 },
                { QO_OSC2, QI_A2IN }, { QO_ATT2, QI_CUT2 }, { QO_L2TRI, QI_P2 }, { QO_FOUT2, QI_DIN2 } };
            session(1, 4, 48);
            w_engine(1, y->kind, 0);
            w_set(1, DV_SOUND, QT_MODE, QT_PARA), w_set(1, DV_SOUND, QT_DMIX, 0.4f);
            for (k = 0; k < 16; k++)
                w_set(1, DV_SOUND, QT_C0 + 3 * k, (float)CAB[k][0]), w_set(1, DV_SOUND, QT_C0 + 3 * k + 1, (float)CAB[k][1]), w_set(1, DV_SOUND, QT_C0 + 3 * k + 2, 0.7f);
            us = block_us(blocks, strike) - quiet;
            session(1, 4, 48);
            w_engine(1, y->kind, 0);
            printf("(QUARTET with no cable: %.1f us; with all sixteen at audio rate: %.1f us)\n", block_us(blocks, strike) - quiet, us);
        } else if (y->category == CAT_INSTRUMENT && y->kind == EN_WAVES) {  /* eight keys as it comes (six voices sound); then its worst: both oscillators at UNISON 5 (held to WV_READERS), FM and FOLD, both filters with the comb, the matrix busy (docs/DEVICES-PLAN.md 5.3) */
            double plain;
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            plain = block_us(blocks, strike) - quiet;
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            w_set(1, DV_SOUND, WV_A(WV_UNI), 5), w_set(1, DV_SOUND, WV_B(WV_UNI), 5), w_set(1, DV_SOUND, WV_B(WV_OLEVEL), 0.7f);
            w_set(1, DV_SOUND, WV_A(WV_WARP), WW_FM), w_set(1, DV_SOUND, WV_A(WV_AMT), 0.5f), w_set(1, DV_SOUND, WV_B(WV_WARP), WW_FOLD), w_set(1, DV_SOUND, WV_B(WV_AMT), 0.5f);
            w_set(1, DV_SOUND, WV_ROUTE, WV_PARALLEL), w_set(1, DV_SOUND, WV_BSH, 1), w_set(1, DV_SOUND, WV_F1SLOPE, 1);
            w_set(1, DV_SOUND, WV_F2TYPE, WF_COMB), w_set(1, DV_SOUND, WV_F2SLOPE, 1), w_set(1, DV_SOUND, WV_F2RES, 0.6f), w_set(1, DV_SOUND, WV_F1DRIVE, 0.5f);
            for (k = 0; k < 8; k++) {
                static const int ROW[8][2] = { { WM_LFO1, WT_APOS }, { WM_LFO2, WT_BPOS }, { WM_ENV2, WT_CUT1 }, { WM_ENV3, WT_CUT2 }, { WM_LFO1, WT_PAN }, { WM_VEL, WT_AAMT }, { WM_KEY, WT_BAMT }, { WM_RAND, WT_APITCH } };
                w_set(1, DV_SOUND, WV_M0 + 3 * k, (float)ROW[k][0]), w_set(1, DV_SOUND, WV_M0 + 3 * k + 1, (float)ROW[k][1]), w_set(1, DV_SOUND, WV_M0 + 3 * k + 2, 0.7f);
            }
            us = (block_us(blocks, strike) - quiet) / 8;
            printf("(WAVES, eight keys: %.1f us as it comes; %.1f us at its worst, UNISON 5 on both, which the cap holds to %d readers)\n", plain, us * 8, WV_READERS);
        } else if (y->category == CAT_INSTRUMENT && y->kind == EN_STRUM) {  /* the whole instrument: six strings always worked once one rings with SYMPATHY up; at its worst the chord strummed again every 32 blocks, SYMPATHY full, the body loud, the amp driven (docs/DEVICES-PLAN.md 5.4) */
            double plain;
            session(1, 1, STP_ALL);
            w_engine(1, y->kind, 0);
            w_set(1, DV_SOUND, ST_CHORD, (float)st_chord(0, STC_MAJ7));
            plain = block_us(blocks, strike) - quiet;
            session(1, 1, STP_ALL);
            w_engine(1, y->kind, 0);
            w_set(1, DV_SOUND, ST_CHORD, (float)st_chord(0, STC_MAJ7)), w_set(1, DV_SOUND, ST_SYMP, 1), w_set(1, DV_SOUND, ST_BODYMIX, 1);
            w_set(1, DV_SOUND, ST_AMP, 1), w_set(1, DV_SOUND, ST_DRIVE, 1), w_set(1, DV_SOUND, ST_STIFF, 1), w_set(1, DV_SOUND, ST_DECAY, 1);
            us = block_us(blocks, strike) - quiet;
            printf("(STRUM, the chord strummed over and over: %.1f us as it comes; %.1f us at its worst, sympathy, body and amp full)\n", plain, us);
        } else if (y->category == CAT_INSTRUMENT && y->kind == EN_BRACKISH) {        /* the whole instrument: eight tanks struck again every 32 blocks, as it comes; then its worst: CRACK full and boiling, six eels and six stones a tank on a rolling road, in the rain, each strike with five ripples (docs/BRACKISH-SPEC.md 2.3) */
            double plain;
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            plain = block_us(blocks, strike) - quiet;
            {                                           /* on the instrument itself, its notes timed with the block they fall in; the same playing nine times and each block's least time kept, so that the longest is its own and not something else the computer did */
                static float least[2000], v[FD_NINSTV], l[128], r[128];
                static const float WORST[][2] = { { BK_WATER, 0.7f }, { BK_SPLASH, 1 }, { BK_NERVES, 1 }, { BK_CREATURE, 5 }, { BK_COUNT, 6 }, { BK_STONES, 3 }, { BK_MANY, 6 }, { BK_MOTION, 6 }, { BK_SPEED, 4 }, { BK_FORCE, 1 }, { BK_CRACK, 1 }, { BK_HEAT, 1 }, { BK_RAIN, 1 }, { BK_RUB, 1 }, { BK_RING, 1 }, { BK_RIPPLE, 5 } };
                const long n = blocks < 2000 ? blocks : 2000;
                long i;
                for (i = 0; i < n; i++)
                    least[i] = 1e9f;
                bk_preset(0, v);
                for (k = 0; k < (int)(sizeof WORST / sizeof WORST[0]); k++)
                    v[(int)WORST[k][0]] = WORST[k][1];
                for (j = 0; j < 9; j++) {
                    void *z = calloc(1, E_BRACKISH.state_size);
                    for (i = 0; i < n; i++) {
                        const fd_inctx x = { FD_SR, 120, (double)i * 128 / FD_SR * 2, v, { 0, 0 }, 1, 0 };
                        const double t0 = now_us();
                        float t;
                        for (k = 0; k < 8 && i % 32 == 16; k++)
                            E_BRACKISH.note_off(z, &x, 48 + 3 * k);
                        for (k = 0; k < 8 && i % 32 == 0; k++) {
                            const fd_noteon q = { 48 + 3 * k, 100, 0, 0, 0, 0 };
                            E_BRACKISH.note_on(z, &x, &q);
                        }
                        E_BRACKISH.render(z, &x, l, r, 128), t = (float)(now_us() - t0);
                        least[i] = t < least[i] ? t : least[i];
                    }
                    free(z);
                }
                for (i = 0, us = 0; i < n; i++)
                    us += (double)least[i] / (double)n;
                qsort(least, (size_t)n, sizeof(float), cmp);
                printf("(BRACKISH, eight tanks struck over and over: %.1f us as it comes; %.1f us at its worst, 99 blocks in 100 under %.1f us, the longest %.1f us)\n", plain, us, (double)least[n * 99 / 100], (double)least[n - 1]);
            }
        } else if (y->category == CAT_INSTRUMENT && y->kind == EN_EVIL) {   /* eight keys, a chip each, as it comes; then its worst: UNISON 8 (every chip on, whatever is held), all three oscillators on with sync and ring, the filter on all three as the notch, the 8580, the frames at 200 a second with all three PAL modulators moving (docs/DEVICES-PLAN.md 5.5) */
            const uint32_t h = ev_selftest(0), h26 = ev_selftest(ev_preset_n() > 26 ? 26 : 1);
            double plain;
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            plain = (block_us(blocks, strike) - quiet) / 8;
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            w_set(1, DV_SOUND, EV_UNISON, EV_NV), w_set(1, DV_SOUND, EV_CLOCK, EVC_X4), w_set(1, DV_SOUND, EV_CHIP, 1);
            for (k = 0; k < 3; k++)
                w_set(1, DV_SOUND, EV_OSC(k, EVO_WAVE), EVOW_PTS), w_set(1, DV_SOUND, EV_OSC(k, EVO_MOD), EVM_BOTH);
            w_set(1, DV_SOUND, EV_MODE, EVF_LP | EVF_HP), w_set(1, DV_SOUND, EV_IN, 7), w_set(1, DV_SOUND, EV_FREQ, 900), w_set(1, DV_SOUND, EV_RES, 12), w_set(1, DV_SOUND, EV_FENV, 0.8f);
            w_set(1, DV_SOUND, EV_PAL(0, EVP_TO), EVT_WALL), w_set(1, DV_SOUND, EV_PAL(1, EVP_TO), EVT_FREQ), w_set(1, DV_SOUND, EV_PAL(2, EVP_TO), EVT_PITCH);
            for (k = 0; k < 3; k++)
                w_set(1, DV_SOUND, EV_PAL(k, EVP_SPEED), 0), w_set(1, DV_SOUND, EV_PAL(k, EVP_DEPTH), 0.8f);
            us = (block_us(blocks, strike) - quiet) / 8;
            printf("(EVIL GENIUS, eight keys: %.1f us as it comes; %.1f us at its worst, every chip on, 200 frames a second. Its sound %s: %08x %08x, the build's %08x %08x)\n",
                   plain * 8, us * 8, h == EV_HASH_INIT && h26 == EV_HASH_P26 ? "agrees" : "DIFFERS", (unsigned)h, (unsigned)h26, EV_HASH_INIT, EV_HASH_P26);
        } else if (y->category == CAT_INSTRUMENT && y->kind >= 0) {
            session(1, 8, 48);
            w_engine(1, y->kind, 0);
            us = (block_us(blocks, strike) - quiet) / 8;
        } else if (y->type == DT_SAMPLER) {
            session(3, 8, 48);
            us = (block_us(blocks, strike) - quiet) / 8;
        } else if (y->type == DT_LOOP) {                /* every track an audio track, each a two-second sound cut into 32nds: two heads crossing most of the time */
            const int n = 88200;
            char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
            float *pcm = (float *)(void *)(blob + 24);
            uint32_t z = 12345;
            session(1, 0, 48);
            for (k = 0; k < n; k++)
                z = z * 1664525u + 1013904223u, pcm[k] = ((float)(z >> 8) / 8388608.0f - 1.0f) * 0.2f;
            snprintf(blob, 24, "NOISE");
            for (k = 0; k < FD_NT; k++) {
                const fd_cmd up = { FC_PAD_SAMPLE, FD_CF_CONT, 0, (int16_t)k, -1, -1, -1, 0, 0, 0, 0 };
                K(FC_TRACK_TYPE, k, -1, -1, TY_AUDIO, 0, 0, 0);
                fd_cmd_apply(&up, blob, 24 + (int)sizeof(float) * n, 0);
                K(FC_AUDIO_CLIP, k, 0, -1, 0, 0, 0, 0);
                K(FC_PARAM_SET, k, -1, -1, LP_MODE, -1, (int)P.t[k].id_src, LM_SLICE);
                K(FC_PARAM_SET, k, -1, -1, LP_GRID, -1, (int)P.t[k].id_src, 3);
                K(FC_LAUNCH, k, 0, -1, 0, 0, 0, 0);
            }
            free(blob);
            w_play(1);
            us = (block_us(blocks, 0) - quiet) / FD_NT;
        } else if (y->category == CAT_PAD) {
            session(0, 16, 36);
            for (k = 0; k < 16; k++)
                w_padsrc(0, k, y->type == DT_DRUM ? SRC_DRUM : SRC_SAMPLE, k % 8);
            us = (block_us(blocks, strike) - quiet) / 16;
        } else if (y->category == CAT_FX) {
            session(1, 4, 48);
            for (k = 0; k < FD_NINS; k++) {
                w_insadd(1, -1, y->kind);
                if (y->type == DT_LOFI) {               /* as it comes it does the least it can: timed with everything in it at work */
                    static const float BUSY[8] = { 12, 1.0f, 0.5f, 0.3f, 0.6f, 1.0f, 0.5f, 0 };
                    int id;
                    for (id = 0; id < 8; id++)
                        w_set(1, DV_OF_SLOT(k), id, BUSY[id]);
                }
            }
            us = (block_us(blocks, strike) - chord) / FD_NINS;
        } else if (y->category == CAT_MIDI) {           /* four of a kind before the sub synth's four notes (docs/DEVICES-PLAN.md 1.1) */
            session(1, 4, 48);
            for (k = 0; k < FD_NMFX; k++) {
                K(FC_MIDI_FX, 1, -1, -1, 1, -1, y->kind, 0);
                if (y->kind == MZ_HARMONIZE)            /* its work alone: no notes added, which would time the synth */
                    for (j = 1; j <= 7; j++)
                        K(FC_PARAM_SET, 1, -1, -1, j, -1, (int)P.t[1].id_mfx[k], 0);
                if (y->kind == MZ_CHORD)                /* the same: BALANCE 0 plays the note alone */
                    K(FC_PARAM_SET, 1, -1, -1, 2, -1, (int)P.t[1].id_mfx[k], 0);
            }
            if (m_mfx_n(&P.t[1]) != FD_NMFX)
                printf("(%s: only %d of %d were put in)\n", y->dev->name, m_mfx_n(&P.t[1]), FD_NMFX);
            us = (block_us(blocks, strike) - chord) / FD_NMFX;
            us = us < 0 ? 0 : us;                       /* (under the noise of the measure: nothing to count) */
        } else if (y->category == CAT_MOD) {            /* eight of a kind on the sub synth's track, each moving the next one's DEPTH and the last the cutoff (docs/DEVICES-PLAN.md 1.2) */
            const int dep = y->kind == MO_ENV ? 7 : 5;
            session(1, 4, 48);
            for (k = 0; k < FD_NMOD; k++)
                K(FC_MOD, 1, -1, -1, 1, -1, y->kind, 0);
            for (k = 0; k + 1 < FD_NMOD; k++)
                K(FC_MAP, 1, -1, -1, dep, ML_MOD + 16 * k, (int)P.t[1].id_mod[k + 1], 0.2f);
            K(FC_MAP, 1, -1, -1, SY_CUT, ML_MOD + 16 * (FD_NMOD - 1), (int)P.t[1].id_src, 0.3f);
            if (m_mod_n(&P.t[1]) != FD_NMOD)
                printf("(%s: only %d of %d were put in)\n", y->dev->name, m_mod_n(&P.t[1]), FD_NMOD);
            us = (block_us(blocks, strike) - chord) / FD_NMOD;
            us = us < 0 ? 0 : us;
        }
        if (us < 0) {
            printf("%-13s %-10s %9s %9s %8s  %-7s %s\n", y->dev->name, y->category == CAT_RETURN ? "return" : y->category == CAT_SEQ ? "sequencer" : "-", "-", "-", "-",
                   "-", CLASS[y->cost & 3]);
            continue;
        }
        us = us < 0 ? 0 : us;
        cls = us * scale < BLOCK_US * 0.005 ? 1 : us * scale < BLOCK_US * 0.02 ? 2 : 3;
        if ((y->category == CAT_MIDI || y->category == CAT_MOD) && us * scale < BLOCK_US * 0.001)
            cls = 0;                                    /* a MIDI effect's few comparisons a note: nothing counted against the budget */
        differ += cls != y->cost;
        printf("%-13s %-10s %9.2f %9.1f %7.2f%%  %-7s %s%s\n", y->dev->name, y->category == CAT_FX ? "effect" : y->category == CAT_PAD ? "pad" : y->category == CAT_MIDI ? "midi" : y->category == CAT_MOD ? "modulator" : "instrument",
               us, us * scale, us * scale / BLOCK_US * 100.0, CLASS[cls], CLASS[y->cost & 3], cls != y->cost ? "   <- differs" : "");
    }
    printf("an empty project costs %.2f us a block: the returns and the master, which always run\n", quiet);
    if (differ)
        printf("%d kinds are classed differently in the registry (core/devices.c)\n", differ);
    return 0;
}

/* ------------------------------------------------------------------ what stretching costs (docs/M0-AUDIT.md 128)
 * An audio clip in each of its four modes, eight tracks of it at a tempo that is not the sound's, and one ELASTICAT
 * holding a note in each of its fourteen warps. A figure is one clip's or one ELASTICAT's, over the empty project */
extern fd_param EL_PAR[];
static void hold(long i)
{
    if (i == 0)
        K(FC_PAD, 1, -1, -1, 48, 100, 0, 0);
}
static int stretch(double scale)
{
    static const char *const LM[LM_N] = { "REPITCH", "SLICE", "FREE", "WARP" };
    const long blocks = 6000;
    const int n = 88200;
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    float *pcm = (float *)(void *)(blob + 24);
    double quiet;
    uint32_t z = 12345;
    int k, m;
    for (k = 0; k < n; k++)                             /* a tone with a click on every beat of 120, and a little noise: something to find beats in */
        z = z * 1664525u + 1013904223u, pcm[k] = 0.2f * sinf((float)k * 0.05f) + (k % 22050 < 400 ? 0.5f : 0.0f) * sinf((float)k * 0.9f) + ((float)(z >> 8) / 8388608.0f - 1.0f) * 0.02f;
    snprintf(blob, 24, "TONE");
    session(1, 0, 48);
    quiet = block_us(blocks, 0);
    printf("a block lasts %.0f us. Times are for one, on this machine%s\n", BLOCK_US, scale != 1 ? ", then scaled" : "");
    printf("%-22s %9s %9s %8s %10s %10s\n", "what", "us", "scaled", "of block", "p99 of 8", "worst");
    for (m = 0; m < LM_N; m++) {
        double us;
        session(1, 0, 48);
        w_bpm(97);
        for (k = 0; k < FD_NT; k++) {
            const fd_cmd up = { FC_PAD_SAMPLE, FD_CF_CONT, 0, (int16_t)k, -1, -1, -1, 0, 0, 0, 0 };
            K(FC_TRACK_TYPE, k, -1, -1, TY_AUDIO, 0, 0, 0);
            fd_cmd_apply(&up, blob, 24 + (int)sizeof(float) * n, 0);
            K(FC_AUDIO_CLIP, k, 0, -1, 0, 0, 0, 0);
            K(FC_PARAM_SET, k, -1, -1, LP_MODE, -1, (int)P.t[k].id_src, (float)m);
            K(FC_LAUNCH, k, 0, -1, 0, 0, 0, 0);
        }
        w_play(1);
        us = (block_us(blocks, 0) - quiet) / FD_NT;
        printf("audio clip %-11s %9.2f %9.1f %7.2f%% %9.0f %10.0f\n", LM[m], us, us * scale, us * scale / BLOCK_US * 100.0, g_p99 * scale, g_max * scale);
    }
    for (m = 0; m < EL_NWARP; m++) {
        double us;
        session(1, 1, 48);
        w_bpm(97);
        w_engine(1, EN_ELASTI, 0);
        w_set(1, DV_SOUND, EL_MODE, (float)m);
        us = block_us(blocks, hold) - quiet;
        printf("ELASTICAT %-12s %9.2f %9.1f %7.2f%% %9.0f %10.0f\n", EL_PAR[EL_MODE].choices[m], us, us * scale, us * scale / BLOCK_US * 100.0, g_p99 * scale, g_max * scale);
    }
    free(blob);
    printf("an empty project costs %.2f us a block. The last two columns are the whole engine's slowest block in a hundred and its slowest (for the clips, all eight)\n", quiet);
    return 0;
}

/* A clip moved within its track while the history is full: three steps of undo (both slots and the timeline), where a command is applied, on
 * the audio thread on the Move (BETA-18-REVIEW-6 Q12 e, docs/M0-AUDIT.md 391). Measured, not gated */
static int moves(double scale)
{
    enum { N = 2000 };
    static float us[N];
    double sum = 0;
    int i, k;
    fd_reply r;
    w_init();
    for (k = 0; k < 64; k++) {                          /* a note on every step of four bars */
        const fd_cmd n = { FC_NOTE_PUT, 0, 0, 1, 0, -1, -1, k, 48 + k % 24, 100, 0 };
        fd_cmd_apply(&n, 0, 0, &r);
    }
    {
        const fd_cmd a = { FC_ARR_LAY, 0, 0, 1, -1, -1, -1, 0, 16, 0, 0 };
        fd_cmd_apply(&a, 0, 0, &r);
    }
    for (i = 0; i < N; i++) {
        const fd_cmd m = { FC_CLIP_MOVE, 0, 0, 1, (int16_t)(i & 1 ? 5 : 0), -1, -1, 1, i & 1 ? 0 : 5, 0, 0 };
        const double t0 = now_us();
        fd_cmd_apply(&m, 0, 0, &r);
        us[i] = (float)(now_us() - t0);
        sum += us[i];
    }
    qsort(us, N, sizeof us[0], cmp);
    printf("a clip of 64 notes with a timeline item moved within its track %d times, the history full (three steps of undo each), on this machine%s:\n", N, scale != 1 ? ", then scaled" : "");
    printf("mean %.1f us, p99 %.1f us, longest %.1f us; scaled: mean %.1f us, %.2f%% of a block (%.0f us); longest %.2f%%\n", sum / N, (double)us[N * 99 / 100], (double)us[N - 1],
           sum / N * scale, 100.0 * sum / N * scale / BLOCK_US, BLOCK_US, 100.0 * us[N - 1] * scale / BLOCK_US);
    return 0;
}

/* ------------------------------------------------------------------ notes that bend (docs/M0-AUDIT.md 809): eight tracks with a chord of eight, held */
static void wheels(long i)                              /* every track's own wheel on its way, as a hand moves it */
{
    int t;
    for (t = 0; t < FD_NT; t++)
        K(FC_EXPR, t, -1, -1, 1, 0, 0, 0.5f + 0.4f * sinf((float)i * 0.02f));
}
static int shapes(double seconds)
{
    static const struct { int en; const char *name; } EN[] = { { EN_SUB, "SUB" }, { EN_FM, "FM" }, { EN_TONE, "FM TONE" }, { EN_JUNE, "JUNE" }, { EN_WAVES, "WAVES" }, { EN_EVIL, "EVIL GENIUS" } };
    static const int KEYS[8] = { 48, 52, 55, 59, 62, 64, 67, 71 };
    const long blocks = (long)(seconds * FD_SR / 128);
    int e, w, t, k, r;
    printf("a block lasts %.0f us; eight tracks, a chord of eight notes on each, in us a block: the notes plain; the tracks' wheels moving; each note with a shape of its own, START, END and CURVE; each gliding to the next chord all its length\n", BLOCK_US);
    printf("%-12s %8s %8s %8s %8s   %s\n", "instrument", "plain", "wheels", "shaped", "gliding", "of that, the places' own sums and their rows");
    for (e = 0; e < (int)(sizeof EN / sizeof EN[0]); e++) {
        double us[4] = { 1e9, 1e9, 1e9, 1e9 }, own = 1e9;
        for (r = 0; r < 12; r++) {                      /* (three goes each, one after another, and the quickest: the machine's own ups and downs left out) */
            w = r & 3;
            w_init(), w_new(), w_master(0.3f);
            for (t = 0; t < FD_NT; t++) {
                K(FC_TRACK_TYPE, t, -1, -1, TY_SYNTH, 0, 0, 0), K(FC_ENGINE, t, -1, -1, EN[e].en, 0, 0, 0);
                K(FC_CLIP_OP, t, 0, -1, 0, 0, 0, 0), K(FC_CLIP_LEN, t, 0, -1, 16, 0, 0, 0);
                for (k = 0; k < 8; k++) {
                    K(FC_NOTE_PUT, t, 0, -1, 0, KEYS[k], 100, 8 * FD_SUB), K(FC_NOTE_PUT, t, 0, -1, 8, KEYS[k] + 3, 100, 8 * FD_SUB);
                }
                for (k = 0; k < 16; k += 8) {
                    if (w == 2)
                        K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_START, -7), K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_END, 5),
                        K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_CURVE, 40);
                    if (w == 3)
                        K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_NEXT, 1), K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_OUT, 100), K(FC_NOTE_SHAPE, t, 0, -1, k, -1, SH_CURVE, 40);
                }
                K(FC_LAUNCH, t, 0, -1, 1, 0, 0, 0);
            }
            w_play(1);
            {
                const double m = block_us(blocks, w == 1 ? wheels : 0);
                us[w] = m < us[w] ? m : us[w];
            }
            if (w == 3) {
                const double t0 = now_us();
                for (k = 0; k < 40000; k++)
                    gl_run(Q.tick, (double)Q.tick + Q.frac, 0);
                own = fmin(own, (now_us() - t0) / 10000);        /* (four stretches a block) */
            }
        }
        printf("%-12s %8.2f %8.2f %8.2f %8.2f   %.2f\n", EN[e].name, us[0], us[1], us[2], us[3], own);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const fd_scene *sc = 0;
    double seconds = 30;
    double scale = 1;
    int ftz = 0, core = -1, i, worst = 0, devs = 0;
    char opts[128] = "";
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--ftz"))
            ftz = 1;
        else if (!strcmp(argv[i], "--stretch"))
            devs = 2;
        else if (!strcmp(argv[i], "--devices"))
            devs = 1;
        else if (!strcmp(argv[i], "--strips"))
            devs = 4;
        else if (!strcmp(argv[i], "--moves"))
            devs = 5;
        else if (!strcmp(argv[i], "--instruments"))
            devs = 3;
        else if (!strcmp(argv[i], "--shapes"))
            devs = 6;
        else if (!strcmp(argv[i], "--spread") && i + 1 < argc)
            d_wp_each(atoi(argv[++i]));
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = atof(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--core") && i + 1 < argc)
            core = atoi(argv[++i]);
        else if (!(sc = scene_named(argv[i]))) {
            fprintf(stderr, "usage: fd-bench [SCENE] [--seconds N] [--ftz] [--core N]\n");
            return 2;
        }
    }
    if (devs) {
        if (ftz)
            flush_to_zero();
        return devs == 6 ? shapes(seconds > 10 ? 5 : seconds) : devs == 5 ? moves(scale) : devs == 4 ? strips(scale) : devs == 3 ? instruments(seconds < 2 ? 2 : seconds > 60 ? 60 : seconds) : devs == 2 ? stretch(scale) : devices(scale);
    }
    if (seconds < 2)
        seconds = 2;
    if (sc)
        return one(sc, seconds, ftz, core);
    printf("a block lasts %.0f us; the gate proposed is p99 under 70%% of it (%.0f us)\n", BLOCK_US, BLOCK_US * 0.7);
    printf("%-11s %s %6s %7s %7s %7s %7s %7s %7s %6s %6s %5s %6s\n", "scene", "   ", "blocks", "mean", "median", "p99",
           "p99.9", "longest", "p99", ">70%", ">100%", "voice", "peak");
    snprintf(opts, sizeof opts, "--seconds %.0f%s", seconds, ftz ? " --ftz" : "");
    if (core >= 0)
        snprintf(opts + strlen(opts), sizeof opts - strlen(opts), " --core %d", core);
    for (i = 0; i < FD_NSCENES; i++) {                  /* a scene a process: a fresh engine each time */
        char cmd[1024];
        int rc;
        snprintf(cmd, sizeof cmd, "'%s' %s %s", argv[0], FD_SCENES[i].name, opts);
        fflush(stdout);
        rc = system(cmd);
        rc = rc == -1 ? 2 : (rc >> 8) & 0xFF;
        if (rc > worst)
            worst = rc;
    }
    return worst;
}
