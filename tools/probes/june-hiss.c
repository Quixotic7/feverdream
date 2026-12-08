/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scenes.h"
static int C(int op, int t, int c, int a, int b, int dd, float v)
{ const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v }; fd_reply r; return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000; }
static int idof(const char *lab){ const fd_dev *d = dev_engine(EN_JUNE); int k; for(k=0;k<d->npar;k++) if(!strcmp(d->par[k].label,lab)) return d->par[k].id; return -1; }
#define NB 700
static float A[NB*128], B[NB*128];
static void go(float hiss, int ch, int vel, float *o)
{
    int i; w_init(); w_new(); w_bpm(120);
    C(FC_TRACK_TYPE, 0, -1, TY_SYNTH, 0, 0, 0); C(FC_ENGINE, 0, -1, EN_JUNE, 0, 0, 0);
    C(FC_PARAM_SET, 0, -1, idof("CHORUS"), -2, (int)P.t[0].id_src, (float)ch);
    C(FC_PARAM_SET, 0, -1, idof("HISS"), -2, (int)P.t[0].id_src, hiss);
    C(FC_PAD, 0, -1, 5, vel, 0, 0);
    for (i = 0; i < NB; i++) memcpy(o + i*128, w_render(128), 128*sizeof(float));
}
int main(void)
{
    int ch, vel, i; float h;
    printf("CHORUS id %d HISS id %d\n", idof("CHORUS"), idof("HISS"));
    for (ch = 1; ch <= 3; ch++) for (vel = 100; vel >= 30; vel -= 70) for (h = 0.2f; h <= 1.01f; h += 0.8f) {
        double s = 0, n = 0; go(0, ch, vel, A); go(h, ch, vel, B);
        for (i = NB*64; i < NB*128; i++) { s += A[i]*(double)A[i]; n += (B[i]-A[i])*(double)(B[i]-A[i]); }
        printf("chorus %d vel %3d hiss %3.0f%%: note rms %.4f (%.1f dBFS), hiss rms %.5f (%.1f dBFS), hiss is %.1f dB under the note\n", ch, vel, h*100, sqrt(s/(NB*64)), 10*log10(s/(NB*64)), sqrt(n/(NB*64)), 10*log10(n/(NB*64)+1e-30), 10*log10(s/(n+1e-30)));
    }
    return 0;
}
