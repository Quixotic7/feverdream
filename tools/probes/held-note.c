/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* the whole engine: a pad held on each synth, each value turned mid-note; which leave the held note as it was */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scenes.h"
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
#define NB 160
static float A[NB*128], B[NB*128];
static const char *EN[] = {"SUB","FM","PLUCK","MULTI","TONE","ELASTI","ZONES","JUNE","QUARTET","WAVES","STRUM","EVIL"};
static float cur;
static void go(int e, int id, int up, float *o)
{
    int i; const fd_dev *d = dev_engine(e);
    srand(1); w_init(); w_new(); w_bpm(120);
    C(FC_TRACK_TYPE, 0, -1, TY_SYNTH, 0, 0, 0); C(FC_ENGINE, 0, -1, e, 0, 0, 0);
    C(FC_PAD, 0, -1, 5, 100, 0, 0);
    for (i = 0; i < NB/2; i++) memcpy(o + i*128, w_render(128), 128*sizeof(float));
    if (id >= 0) {
        const fd_param *p = dev_param(d, id); float v;
        if (p->kind == K_CONT) v = up ? 0.9f : 0.1f; else v = up ? p->max : p->min;
        C(FC_PARAM_SET, 0, -1, id, -2, (int)P.t[0].id_src, v);
    }
    for (i = NB/2; i < NB; i++) memcpy(o + i*128, w_render(128), 128*sizeof(float));
}
static double diff(void){ double s=0,e=0; int i; for(i=NB*64;i<NB*128;i++){ s+=(A[i]-B[i])*(double)(A[i]-B[i]); e+=A[i]*(double)A[i]; } return e>0? sqrt(s/e): (s>0?99:0); }
int main(void)
{
    int e, k;
    for (e = 0; e < EN_N; e++) {
        const fd_dev *d = dev_engine(e); double base, en = 0; int dead = 0, i;
        if (!d) continue;
        go(e, -1, 0, A); go(e, -1, 0, B); base = diff();
        for (i = NB*64; i < NB*128; i++) en += A[i]*(double)A[i];
        printf("== %s: %d values, held rms %.4f, run-to-run %.4f\n   unheard on the held note:", EN[e], d->npar, sqrt(en/(NB*64)), base);
        if (en == 0) { printf(" (silent)\n"); continue; }
        for (k = 0; k < d->npar; k++) {
            const fd_param *p = &d->par[k]; double g1, g2;
            go(e, p->id, 1, B); g1 = diff(); go(e, p->id, 0, B); g2 = diff();
            if (g1 <= base * 1.5 + 1e-6 && g2 <= base * 1.5 + 1e-6) printf(" %s", p->label), dead++;
        }
        printf("\n   %d of %d\n", dead, d->npar);
    }
    return 0;
}
