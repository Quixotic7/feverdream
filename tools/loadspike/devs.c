/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Three devices written the way someone outside Feverdream would write them: against core/device.h and the C maths
 * library, and nothing else of the engine. They are here to measure what it costs to run a device that was not
 * built into the engine (docs/M0-AUDIT.md 24), each in a different kind of work:
 *   DRIVE   a maths call for every sample (tanhf), then two filters: the processor's arithmetic
 *   DELAY   a second of delay a side with feedback and a filter: memory
 *   SYNTH   eight voices of a saw through a filter with an envelope: what a small instrument does */
#include <math.h>
#include <string.h>

#include "../../core/device.h"

#define PI 3.14159265358979f

typedef struct { float lp[2], ic1[2], ic2[2]; } drive_t;
static void drive_run(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    drive_t *z = state;
    float *ch[2];
    const float g = 1.0f + v[0] * v[0] * 40.0f, norm = 1.0f / tanhf(g > 4 ? 4 : g), tc = 0.2f + 0.7f * v[1];
    const float f = tanf(PI * (200.0f + 8000.0f * v[2]) / x->rate), kq = 1.2f, a1 = 1.0f / (1.0f + f * (f + kq)), a2 = f * a1, a3 = f * a2;
    int i, c;
    ch[0] = l, ch[1] = r;
    for (c = 0; c < 2; c++)
        for (i = 0; i < n; i++) {
            const float in = ch[c][i], y = tanhf(in * g) * norm;
            float v1, v2, v3;
            z->lp[c] += (y - z->lp[c]) * tc;
            v3 = z->lp[c] - z->ic2[c], v1 = a1 * z->ic1[c] + a2 * v3, v2 = z->ic2[c] + a2 * z->ic1[c] + a3 * v3;
            z->ic1[c] = 2 * v1 - z->ic1[c], z->ic2[c] = 2 * v2 - z->ic2[c];
            ch[c][i] = v2;
        }
}

#define DLN 65536
typedef struct { float dl[2][DLN], lp[2]; int w; } delay_t;
static void delay_run(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    delay_t *z = state;
    const int d = (int)((0.05f + 0.9f * v[0]) * x->rate) & (DLN - 1);
    const float fb = v[1] * 0.9f, tc = 0.1f + 0.8f * v[2];
    int i;
    for (i = 0; i < n; i++) {
        const int at = (z->w - d + DLN) & (DLN - 1);
        const float a = z->dl[0][at], b = z->dl[1][at];
        z->lp[0] += (a - z->lp[0]) * tc, z->lp[1] += (b - z->lp[1]) * tc;
        z->dl[0][z->w] = l[i] + z->lp[1] * fb, z->dl[1][z->w] = r[i] + z->lp[0] * fb;
        z->w = (z->w + 1) & (DLN - 1);
        l[i] += a * 0.5f, r[i] += b * 0.5f;
    }
}

#define NV 8
typedef struct { int on, gate, pitch; float ph, dt, env, ic1, ic2; } voice;
typedef struct { voice v[NV]; int next; } synth_t;
static void synth_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    synth_t *z = state;
    voice *v = &z->v[z->next++ % NV];
    memset(v, 0, sizeof *v);
    v->on = v->gate = 1, v->pitch = q->pitch, v->dt = 440.0f * powf(2.0f, (float)(q->pitch - 69) / 12.0f) / x->rate;
}
static void synth_off(void *state, const fd_inctx *x, int pitch)
{
    synth_t *z = state;
    int k;
    (void)x;
    for (k = 0; k < NV; k++)
        if (z->v[k].on && z->v[k].pitch == pitch)
            z->v[k].gate = 0;
}
static void synth_all_off(void *state)
{
    synth_t *z = state;
    int k;
    for (k = 0; k < NV; k++)
        z->v[k].gate = 0;
}
static int synth_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    synth_t *z = state;
    int k, i, live = 0;
    for (k = 0; k < NV; k++) {
        voice *v = &z->v[k];
        const float f = tanf(PI * (300.0f + 6000.0f * x->v[0] * v->env + 200.0f) / x->rate), kq = 2.0f - 1.8f * x->v[1];
        const float a1 = 1.0f / (1.0f + f * (f + kq)), a2 = f * a1, a3 = f * a2;
        if (!v->on)
            continue;
        live++;
        for (i = 0; i < n; i++) {
            float s, v1, v2, v3;
            v->ph += v->dt;
            if (v->ph >= 1) v->ph -= 1;
            s = 2 * v->ph - 1;
            v->env += ((v->gate ? 1.0f : 0.0f) - v->env) * (v->gate ? 0.01f : 0.0005f);
            v3 = s - v->ic2, v1 = a1 * v->ic1 + a2 * v3, v2 = v->ic2 + a2 * v->ic1 + a3 * v3;
            v->ic1 = 2 * v1 - v->ic1, v->ic2 = 2 * v2 - v->ic2;
            s = v2 * v->env * 0.1f;
            l[i] += s, r[i] += s;
        }
        if (!v->gate && v->env < 0.0005f)
            v->on = 0;
    }
    return live;
}

const fd_fxclass SPIKE_DRIVE = { 900, sizeof(drive_t), drive_run, 0 }, SPIKE_DELAY = { 901, sizeof(delay_t), delay_run, 0 };
const fd_inclass SPIKE_SYNTH = { 902, sizeof(synth_t), synth_on, synth_off, synth_all_off, synth_run, 0, 0 };
/* what a host that loads this asks for, by name */
const fd_fxclass *fd_device_fx(int i) { return i == 0 ? &SPIKE_DRIVE : i == 1 ? &SPIKE_DELAY : 0; }
const fd_inclass *fd_device_in(int i) { return i == 0 ? &SPIKE_SYNTH : 0; }
