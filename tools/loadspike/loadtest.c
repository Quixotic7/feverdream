/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What it costs to run a device that was not built into the engine (docs/M0-AUDIT.md 24). The same three devices
 * (devs.c) are run three ways, a block of 128 frames at a time, and each block is timed:
 *   loadtest built            the devices compiled into this program: what a built-in device costs
 *   loadtest so FILE.so       loaded as a native library while the program runs
 *   loadtest wasm FILE.wasm   as a WebAssembly module, run by the wasm3 interpreter (only if built with -DWITH_WASM3)
 * A block of sound lasts 2902 microseconds. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef NO_DLOPEN
#include <dlfcn.h>
#endif

#include "../../core/device.h"
#ifdef WITH_WASM3
#include "wasm3.h"
#endif

#define NBLK 6000
static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}
static int cmp(const void *a, const void *b) { return *(const float *)a < *(const float *)b ? -1 : *(const float *)a > *(const float *)b; }
static float T[NBLK];
static uint32_t g_rng = 777;
static float noise(void) { g_rng = g_rng * 1664525u + 1013904223u; return (float)(int32_t)g_rng / 2147483648.0f * 0.3f; }
static double g_sum;
static void report(const char *how, const char *dev)
{
    double mean = 0;
    int i;
    qsort(T, NBLK, sizeof T[0], cmp);
    for (i = 0; i < NBLK; i++)
        mean += T[i];
    printf("%-6s %-6s  median %8.2f us   p99 %8.2f   longest %9.2f   mean %8.2f   (%.3f%% of a block)   check %.6f\n", how, dev, (double)T[NBLK / 2], (double)T[NBLK * 99 / 100], (double)T[NBLK - 1],
           mean / NBLK, (double)T[NBLK / 2] / 2902.0 * 100.0, g_sum);
}
static const float VAL[32] = { 0.6f, 0.5f, 0.4f, 0.3f };

static void run_native(const char *how, const fd_fxclass *(*fx)(int), const fd_inclass *(*in)(int))
{
    float l[128], r[128];
    int d, b, i;
    for (d = 0; d < 2; d++) {
        const fd_fxclass *c = fx(d);
        const fd_fxctx x = { 44100, 120, 0, 0, 0 };
        void *st = calloc(1, c->state_size);
        g_rng = 777, g_sum = 0;
        for (b = 0; b < NBLK; b++) {
            double t0;
            for (i = 0; i < 128; i++)
                l[i] = noise(), r[i] = noise();
            t0 = now_us();
            c->process(st, VAL, &x, l, r, 128);
            T[b] = (float)(now_us() - t0);
            g_sum += (double)l[5] + (double)r[100];
        }
        report(how, d ? "DELAY" : "DRIVE");
        free(st);
    }
    {
        const fd_inclass *c = in(0);
        const fd_inctx x = { 44100, 120, 0, VAL };
        void *st = calloc(1, c->state_size);
        g_sum = 0;
        for (i = 0; i < 8; i++) {
            const fd_noteon q = { 40 + i * 5, 100, 0, 0, VAL };
            c->note_on(st, &x, &q);
        }
        for (b = 0; b < NBLK; b++) {
            double t0;
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
            t0 = now_us();
            c->render(st, &x, l, r, 128);
            T[b] = (float)(now_us() - t0);
            g_sum += (double)l[5];
        }
        report(how, "SYNTH");
        free(st);
    }
}

#ifdef WITH_WASM3
static int run_wasm(const char *path)
{
    FILE *f = fopen(path, "rb");
    static uint8_t wasm[4 << 20];
    const size_t n = f ? fread(wasm, 1, sizeof wasm, f) : 0;
    IM3Environment env = m3_NewEnvironment();
    IM3Runtime rt = m3_NewRuntime(env, 64 * 1024, 0);
    IM3Module mod;
    IM3Function f_l, f_r, f_v, f_fx, f_note, f_synth, f_reset;
    M3Result e;
    uint32_t ol = 0, or_ = 0, ov = 0;
    size_t msize = 0;
    uint8_t *mem;
    double t0 = now_us();
    int d, b, i;
    if (f) fclose(f);
    if (!n) { printf("wasm: cannot read %s\n", path); return 1; }
    if ((e = m3_ParseModule(env, &mod, wasm, (uint32_t)n)) || (e = m3_LoadModule(rt, mod))) { printf("wasm: %s\n", e); return 1; }
    if ((e = m3_FindFunction(&f_l, rt, "w_l")) || (e = m3_FindFunction(&f_r, rt, "w_r")) || (e = m3_FindFunction(&f_v, rt, "w_v")) || (e = m3_FindFunction(&f_fx, rt, "w_fx"))
        || (e = m3_FindFunction(&f_note, rt, "w_note")) || (e = m3_FindFunction(&f_synth, rt, "w_synth")) || (e = m3_FindFunction(&f_reset, rt, "w_reset"))) { printf("wasm: %s\n", e); return 1; }
    m3_CallV(f_reset);
    m3_CallV(f_l), m3_GetResultsV(f_l, &ol);
    m3_CallV(f_r), m3_GetResultsV(f_r, &or_);
    m3_CallV(f_v), m3_GetResultsV(f_v, &ov);
    printf("wasm: %zu bytes read, parsed and made ready in %.1f ms\n", n, (now_us() - t0) / 1000.0);
    for (d = 0; d < 2; d++) {
        m3_CallV(f_reset);
        g_rng = 777, g_sum = 0;
        for (b = 0; b < NBLK; b++) {
            float *l, *r;
            mem = m3_GetMemory(mod, &msize, 0);
            l = (float *)(void *)(mem + ol), r = (float *)(void *)(mem + or_);
            memcpy(mem + ov, VAL, sizeof VAL);
            for (i = 0; i < 128; i++)
                l[i] = noise(), r[i] = noise();
            t0 = now_us();
            e = m3_CallV(f_fx, d, 128, 120.0f);
            T[b] = (float)(now_us() - t0);
            if (e) { printf("wasm: %s\n", e); return 1; }
            mem = m3_GetMemory(mod, &msize, 0);
            g_sum += (double)((float *)(void *)(mem + ol))[5] + (double)((float *)(void *)(mem + or_))[100];
        }
        report("wasm", d ? "DELAY" : "DRIVE");
    }
    m3_CallV(f_reset);
    mem = m3_GetMemory(mod, &msize, 0);
    memcpy(mem + ov, VAL, sizeof VAL);
    for (i = 0; i < 8; i++)
        m3_CallV(f_note, 40 + i * 5, 100);
    g_sum = 0;
    for (b = 0; b < NBLK; b++) {
        mem = m3_GetMemory(mod, &msize, 0);
        memset(mem + ol, 0, 512), memset(mem + or_, 0, 512);
        t0 = now_us();
        e = m3_CallV(f_synth, 128);
        T[b] = (float)(now_us() - t0);
        if (e) { printf("wasm: %s\n", e); return 1; }
        g_sum += (double)((float *)(void *)(m3_GetMemory(mod, &msize, 0) + ol))[5];
    }
    report("wasm", "SYNTH");
    return 0;
}
#endif

#ifdef BUILT_IN
const fd_fxclass *fd_device_fx(int i);
const fd_inclass *fd_device_in(int i);
#endif

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "built")) {
#ifdef BUILT_IN
        run_native("built", fd_device_fx, fd_device_in);
        return 0;
#else
        printf("built: this program was made without the devices in it\n");
        return 1;
#endif
    }
    if (argc >= 3 && !strcmp(argv[1], "so")) {
#ifndef NO_DLOPEN
        double t0 = now_us();
        void *h = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
        const fd_fxclass *(*fx)(int) = h ? (const fd_fxclass *(*)(int))dlsym(h, "fd_device_fx") : 0;
        const fd_inclass *(*in)(int) = h ? (const fd_inclass *(*)(int))dlsym(h, "fd_device_in") : 0;
        if (!h || !fx || !in) {
            printf("so: could not be loaded: %s\n", dlerror());
            return 1;
        }
        printf("so: loaded in %.2f ms\n", (now_us() - t0) / 1000.0);
        run_native("so", fx, in);
        return 0;
#else
        printf("so: this program was made without a way to load one\n");
        return 1;
#endif
    }
#ifdef WITH_WASM3
    if (argc >= 3 && !strcmp(argv[1], "wasm"))
        return run_wasm(argv[2]);
#endif
    printf("usage: loadtest built | so FILE.so | wasm FILE.wasm\n");
    return 1;
}
