/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* JUNE as a hand turns it (docs/DEVICES-PLAN.md 9.11): six notes held, each smooth value moved as a knob or a drag
 * moves it, a step of STEP every 735 samples (60 a second), from 0.2 to 0.8 and back. For each value: the largest
 * break, as the largest second difference of the output (a click is a sudden bend), against the same notes with
 * nothing turned. Run: build it as the lead's probes are built, then ./june-knob [STEP] */
#include "scenes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void C(int op, int t, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, (uint8_t)t, 0, 0, -1, -1, -1, a, b, d, v };
    fd_reply rp;
    fd_cmd_apply(&k, 0, 0, &rp);
}
static void start(void)
{
    int n = 0, k;
    w_init(), w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0);
    w_engine(0, EN_JUNE, 0);
    for (k = 0; k < 6; k++)                             /* six held */
        C(FC_PAD, 0, 48 + k * 4, 100, 0, 0);
    while (n < 22050)
        w_render(128), n += 128;
}
/* id < 0: nothing turned. Returns the largest bend over the run */
static double run(int id, float step)
{
    float p1 = 0, p2 = 0, v = 0.2f, dir = 1;
    double bend = 0;
    int n, i, at = 0;
    for (n = 0; n < 2 * 44100; n += 105) {
        const float *o;
        if (id >= 0 && n >= at) {
            C(FC_PARAM_SET, 0, id, -2, (int)P.t[0].id_src, v);
            v += dir * step;
            if (v > 0.8f) v = 0.8f, dir = -1;
            if (v < 0.2f) v = 0.2f, dir = 1;
            at += 735;
        }
        o = w_render(105);
        for (i = 0; i < 105; i++) {
            const double k = fabs(o[i] - 2 * p1 + p2);
            if (n > 400 && k > bend)
                bend = k;
            p2 = p1, p1 = o[i];
        }
    }
    return bend;
}
int main(int argc, char **argv)
{
    const float step = argc > 1 ? (float)atof(argv[1]) : 0.03f;
    const fd_dev *dv = dev_engine(EN_JUNE);
    double b0;
    int j;
    start();
    b0 = run(-1, 0);
    printf("six notes held, nothing turned: largest bend %.5f\n", b0);
    for (j = 0; j < dv->npar; j++) {
        const fd_param *p = &dv->par[j];
        double bb, lo, hi, base;
        if (p->kind != K_CONT)
            continue;
        start();                                        /* (held still at each end: how much bend its brightness alone makes) */
        C(FC_PARAM_SET, 0, p->id, -2, (int)P.t[0].id_src, 0.2f);
        lo = run(-1, 0);
        start();
        C(FC_PARAM_SET, 0, p->id, -2, (int)P.t[0].id_src, 0.8f);
        hi = run(-1, 0);
        base = lo > hi ? lo : hi;
        base = base > b0 ? base : b0;
        start();
        C(FC_PARAM_SET, 0, p->id, -2, (int)P.t[0].id_src, 0.2f);
        bb = run(p->id, step);
        printf("%s %-24s turned %.5f, held at its ends %.5f (x%.1f)\n", bb > 2 * base ? "BREAK" : "     ", p->name, bb, base, bb / base);
    }
    return 0;
}
