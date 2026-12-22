/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The same input gives the same output: every instrument, the first sound this process makes and the same again after
 * a new project, sample for sample. A new project begins the master's faders, its limiter, its DC blockers and the
 * noise PLUCK and the drum synths share as the engine's start does (core/dsp.c d_fresh), so nothing of the project
 * before is carried into it. The preset hashes and the block-size checks lean on this. make same-test */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

enum { NB = 200 };
static float A[NB * 256], B[NB * 256];
static int C(int op, int t, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, -1, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
/* a new project, the instrument on track 1, a note held for 120 blocks and let go: 200 blocks of the master */
static void run(int e, float *out)
{
    int b;
    w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0);
    C(FC_ENGINE, 0, e, 0, 0, 0);
    C(FC_PAD, 0, 60, 100, 0, 0);
    for (b = 0; b < NB; b++) {
        if (b == 120)
            C(FC_PAD, 0, 60, 0, 0, 0);
        memcpy(out + b * 256, w_render(128), 256 * sizeof(float));
    }
}

int main(int argc, char **argv)
{
    int e, failed = 0;
    if (argc > 1) {                                     /* one instrument, the first thing this process plays: a process each */
        int first = -1, i;
        double d = 0, s = 0;
        e = atoi(argv[1]);
        w_init();
        run(e, A), run(e, B);
        for (i = 0; i < NB * 256; i++) {
            if (A[i] != B[i] && first < 0)
                first = i;
            d += (A[i] - B[i]) * (double)(A[i] - B[i]), s += A[i] * (double)A[i];
        }
        printf("%s %s: %s  (rms %.4f; %s)\n", first < 0 && s > 0 ? "ok  " : "FAIL", FD_ENGINE_NAME[e], "the first sound of the process and the same after a new project",
               sqrt(s / (NB * 256)), first < 0 ? "the same, sample for sample" : "differs");
        if (first >= 0)
            printf("     first at sample %d (block %d), the difference's rms %.2e\n", first, first / 256, sqrt(d / (NB * 256)));
        return first < 0 && s > 0 ? 0 : 1;
    }
    for (e = 0; e < EN_N; e++) {                        /* (MULTI, ELASTICAT and ZONES play a sound they are given: none here) */
        char cmd[600];
        if (e == EN_MULTI || e == EN_ELASTI || e == EN_ZONES || e == EN_BRACKISH)     /* (BRACKISH: silent until its sound is in) */
            continue;
        snprintf(cmd, sizeof cmd, "%s %d", argv[0], e);
        fflush(stdout);
        failed += system(cmd) != 0;
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
