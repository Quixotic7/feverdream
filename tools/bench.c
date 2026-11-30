/* SPDX-License-Identifier: MPL-2.0 */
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

/* ------------------------------------------------------------------ one of each kind of device */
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
    qsort(us, (size_t)n, sizeof(float), cmp);            /* the mean of the quicker four fifths: finer than the clock's own step, and */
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
static int devices(double scale)
{
    static const char *const CLASS[4] = { "none", "light", "medium", "heavy" };
    const long blocks = 4000;
    double quiet, chord;
    int i, k, differ = 0;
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
        if (y->category == CAT_INSTRUMENT && y->kind >= 0) {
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
        }
        if (us < 0) {
            printf("%-13s %-10s %9s %9s %8s  %-7s %s\n", y->dev->name, y->category == CAT_RETURN ? "return" : y->category == CAT_SEQ ? "sequencer" : "-", "-", "-", "-",
                   "-", CLASS[y->cost & 3]);
            continue;
        }
        us = us < 0 ? 0 : us;
        cls = us * scale < BLOCK_US * 0.005 ? 1 : us * scale < BLOCK_US * 0.02 ? 2 : 3;
        differ += cls != y->cost;
        printf("%-13s %-10s %9.2f %9.1f %7.2f%%  %-7s %s%s\n", y->dev->name, y->category == CAT_FX ? "effect" : y->category == CAT_PAD ? "pad" : "instrument",
               us, us * scale, us * scale / BLOCK_US * 100.0, CLASS[cls], CLASS[y->cost & 3], cls != y->cost ? "   <- differs" : "");
    }
    printf("an empty project costs %.2f us a block: the returns and the master, which always run\n", quiet);
    if (differ)
        printf("%d kinds are classed differently in the registry (core/devices.c)\n", differ);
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
        else if (!strcmp(argv[i], "--devices"))
            devs = 1;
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
        return devices(scale);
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
