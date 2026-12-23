/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* PING: an example of an instrument made outside the engine (devices/README.md).
 *
 * A struck tone: a sine and one partial above it, both dying away. Eight notes at once. Everything it needs of
 * Feverdream is core/device.h. A note comes with whatever a step locked on it already found: the mask says which of
 * its values, and the note keeps those for as long as it sounds. (With five values the first word of the locks,
 * lockmask, is all of them; devices/modal reads every word, lockw, for its forty.) */
#include <math.h>
#include <string.h>

#include "device.h"

#define PI 3.14159265358979f
#define NV 8

enum { P_DECAY, P_PARTIAL, P_BRIGHT, P_RELEASE, P_LEVEL, P_N };
static const char *const PARTIALS[] = { "OCTAVE", "TWELFTH", "BELL" };
static const float RATIO[] = { 2.0f, 3.0f, 2.756f };

typedef struct { int on, held, pitch; uint32_t age, mask; float ph, ph2, dt, env, vel, lv[P_N]; } voice;
typedef struct { voice v[NV]; uint32_t age; } ping_t;

#define VAL(i) ((v->mask >> (i)) & 1u ? v->lv[i] : x->v[i])    /* a value as this note has it: locked on its step, or the instrument's own */

static void ping_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    ping_t *z = state;
    voice *v = &z->v[0];
    int k, i;
    for (k = 0; k < NV; k++) {                          /* a voice that is silent, else the oldest */
        if (!z->v[k].on) { v = &z->v[k]; break; }
        if (z->v[k].age < v->age) v = &z->v[k];
    }
    memset(v, 0, sizeof *v);
    v->on = v->held = 1, v->pitch = q->pitch, v->age = ++z->age, v->env = 1;
    v->vel = (float)q->vel / 127.0f;
    v->dt = 440.0f * powf(2.0f, (float)(q->pitch - 69) / 12.0f) / x->rate;
    v->mask = q->lockmask & ((1u << P_N) - 1);
    for (i = 0; i < P_N; i++)
        if ((v->mask >> i) & 1u)
            v->lv[i] = q->lockv[i];
}
static void ping_off(void *state, const fd_inctx *x, int pitch)
{
    ping_t *z = state;
    int k;
    (void)x;
    for (k = 0; k < NV; k++)
        if (z->v[k].on && z->v[k].held && z->v[k].pitch == pitch)
            z->v[k].held = 0;
}
static void ping_all_off(void *state)
{
    ping_t *z = state;
    int k;
    for (k = 0; k < NV; k++)
        z->v[k].held = 0;
}
static int ping_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    ping_t *z = state;
    int k, i, live = 0;
    for (k = 0; k < NV; k++) {
        voice *v = &z->v[k];
        if (!v->on)
            continue;
        live++;
        {
            const int part = (int)(VAL(P_PARTIAL) + 0.5f);
            const float ratio = RATIO[part < 0 ? 0 : part > 2 ? 2 : part], bright = VAL(P_BRIGHT) * 0.6f, level = VAL(P_LEVEL) * VAL(P_LEVEL) * v->vel * 0.5f;
            const float ms = v->held ? 50.0f * powf(80.0f, VAL(P_DECAY)) : 10.0f * powf(100.0f, VAL(P_RELEASE));      /* how long it takes to die away */
            const float fall = expf(-6.9f / (ms * 0.001f * x->rate));
            for (i = 0; i < n; i++) {
                const float s = (sinf(2 * PI * v->ph) + bright * v->env * sinf(2 * PI * v->ph2)) * v->env * level;
                l[i] += s, r[i] += s;
                if ((v->ph += v->dt) >= 1) v->ph -= 1;
                if ((v->ph2 += v->dt * ratio) >= 1) v->ph2 -= 1;
                v->env *= fall;
            }
        }
        if (v->env < 0.0003f)
            v->on = 0;
    }
    return live;
}

static const fd_inclass PING = { 0, sizeof(ping_t), ping_on, ping_off, ping_all_off, ping_render, 0, 0, 0 };
static const fd_valdesc VALUES[P_N] = {
    { P_DECAY, "Decay", "DECAY", FD_V_CONT, 50, 4000, 0.6f, FD_C_EXP, FD_U_MS, 0 },
    { P_PARTIAL, "Partial", "PARTIAL", FD_V_CHOICE, 0, 2, 2, 0, 0, PARTIALS },
    { P_BRIGHT, "Brightness", "BRIGHT", FD_V_CONT, 0, 100, 0.5f, FD_C_LIN, FD_U_PCT, 0 },
    { P_RELEASE, "Release", "RELEASE", FD_V_CONT, 10, 1000, 0.5f, FD_C_EXP, FD_U_MS, 0 },
    { P_LEVEL, "Level", "LEVEL", FD_V_CONT, 0, 100, 0.8f, FD_C_LIN, FD_U_PCT, 0 },
};
/* version 1: a project keeps it beside the uid. flags 0: a synth track's instrument only, not a kit pad's sound */
static const fd_devdesc DEVICE = { FD_DEVICE_API, "feverdream.ping", "PING", "Ping, a struck tone", 1, P_N, VALUES, 0, &PING, 1, 0, 0 };

const fd_devdesc *fd_device(int i) { return i == 0 ? &DEVICE : 0; }
