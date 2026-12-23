/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* WOBBLE: an example of a device made outside the engine (devices/README.md).
 *
 * It is a low-pass filter whose cutoff swings up and down in time with the clock. Everything it needs of Feverdream
 * is core/device.h: it is built by itself into a library, and the engine loads it and finds out from fd_device what
 * it is called and what its values are. Nothing here is the engine's. */
#include <math.h>

#include "device.h"

#define PI 3.14159265358979f

typedef struct { float ic1[2], ic2[2], open; } wobble_t;

enum { W_RATE, W_DEPTH, W_CUTOFF, W_RES, W_NV };
static const char *const RATES[] = { "1 BAR", "1/2", "1/4", "1/8", "1/16" };
static const float PER_BEAT[] = { 0.25f, 0.5f, 1, 2, 4 };       /* swings a quarter note */

static void wobble_run(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    wobble_t *z = state;
    float *ch[2];
    const int rate = (int)(v[W_RATE] + 0.5f);
    const double ph = x->beats * PER_BEAT[rate < 0 ? 0 : rate > 4 ? 4 : rate];
    const float swing = 0.5f - 0.5f * cosf(2 * PI * (float)(ph - floor(ph)));        /* 0 at the start of each swing, 1 at its middle */
    const float open = v[W_CUTOFF] * (1.0f - v[W_DEPTH] * swing);                    /* how far open the filter is now, 0..1 */
    const float hz = 60.0f * powf(18000.0f / 60.0f, open < 0 ? 0 : open > 1 ? 1 : open);
    const float g = tanf(PI * hz / x->rate), kq = 2.0f - 1.9f * v[W_RES];
    const float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
    int i, c;
    ch[0] = l, ch[1] = r;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < n; i++) {
            const float in = ch[c][i], v3 = in - z->ic2[c], v1 = a1 * z->ic1[c] + a2 * v3, v2 = z->ic2[c] + a2 * z->ic1[c] + a3 * v3;
            z->ic1[c] = 2 * v1 - z->ic1[c], z->ic2[c] = 2 * v2 - z->ic2[c];
            ch[c][i] = v2;
        }
        if (!(z->ic1[c] == z->ic1[c]) || fabsf(z->ic1[c]) > 100.0f)       /* a filter gone wrong: silence, never a bang */
            z->ic1[c] = z->ic2[c] = 0;
    }
    z->open = open < 0 ? 0 : open > 1 ? 1 : open;
}
static float wobble_meter(const void *state) { return ((const wobble_t *)state)->open; }

static const fd_fxclass WOBBLE = { 0, sizeof(wobble_t), wobble_run, wobble_meter };
static const fd_valdesc VALUES[W_NV] = {
    { W_RATE, "Wobble Rate", "RATE", FD_V_CHOICE, 0, 4, 2, 0, 0, RATES },
    { W_DEPTH, "Wobble Depth", "DEPTH", FD_V_CONT, 0, 100, 0.7f, FD_C_LIN, FD_U_PCT, 0 },
    { W_CUTOFF, "Cutoff", "CUTOFF", FD_V_CONT, 60, 18000, 0.8f, FD_C_EXP, FD_U_HZ, 0 },
    { W_RES, "Resonance", "RESONANCE", FD_V_CONT, 0, 100, 0.4f, FD_C_LIN, FD_U_PCT, 0 },
};
static const fd_devdesc DEVICE = { FD_DEVICE_API, "feverdream.wobble", "WOBBLE", "Wobble filter", 1, W_NV, VALUES, &WOBBLE, 0, 1, 0, 0 };  /* version 1, no flags, not a MIDI effect */

const fd_devdesc *fd_device(int i) { return i == 0 ? &DEVICE : 0; }
