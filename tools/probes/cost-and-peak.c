/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "scenes.h"
static int C(int op, int t, int c, int a, int b, int dd, float v)
{ const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v }; fd_reply r; return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000; }
static const char *EN[] = {"SUB","FM","PLUCK","MULTI","TONE","ELASTI","ZONES","JUNE","QUARTET","WAVES","STRUM","EVIL"};
int main(void)
{
    int e, i, j;
    for (e = 0; e < EN_N; e++) {
        double pk = 0, worst = 0, tot = 0; int over = 0; const int NBK = 3445;
        w_init(); w_new(); w_bpm(120);
        C(FC_TRACK_TYPE, 0, -1, TY_SYNTH, 0, 0, 0); C(FC_ENGINE, 0, -1, e, 0, 0, 0);
        for (i = 0; i < 6; i++) C(FC_PAD, 0, -1, 2 + i * 3, 110, 0, 0);
        for (i = 0; i < NBK; i++) {
            struct timespec a, b; float *o; double d;
            clock_gettime(CLOCK_MONOTONIC, &a); o = w_render(128); clock_gettime(CLOCK_MONOTONIC, &b);
            d = (b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3; tot += d; if (d > worst) worst = d;
            for (j = 0; j < 256; j++) { if (fabs(o[j]) > pk) pk = fabs(o[j]); if (fabs(o[j]) >= 0.999) over++; }
        }
        printf("%-8s six notes held 10 s: mean %5.1f us a block (%4.1f %% of 2902 us), worst %6.0f us, peak %.3f, samples at full scale %d\n", EN[e], tot / NBK, tot / NBK / 29.02, worst, pk, over);
    }
    return 0;
}
