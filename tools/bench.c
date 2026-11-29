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

int main(int argc, char **argv)
{
    const fd_scene *sc = 0;
    double seconds = 30;
    int ftz = 0, core = -1, i, worst = 0;
    char opts[128] = "";
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--ftz"))
            ftz = 1;
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--core") && i + 1 < argc)
            core = atoi(argv[++i]);
        else if (!(sc = scene_named(argv[i]))) {
            fprintf(stderr, "usage: fd-bench [SCENE] [--seconds N] [--ftz] [--core N]\n");
            return 2;
        }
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
