/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The three test devices as one WebAssembly module (docs/M0-AUDIT.md 24). A module's memory is its own, so the state,
 * the values and the sound all lie inside it, and the host copies a block of sound in and out around each call. */
#include <string.h>

#include "../../core/device.h"

extern const fd_fxclass SPIKE_DRIVE, SPIKE_DELAY;
extern const fd_inclass SPIKE_SYNTH;
#define EXPORT __attribute__((used, visibility("default")))

static float L[128], R[128], V[32];
static union { char b[600000]; double align; } ST[3];
EXPORT float *w_l(void) { return L; }
EXPORT float *w_r(void) { return R; }
EXPORT float *w_v(void) { return V; }
EXPORT void w_reset(void) { memset(ST, 0, sizeof ST); }
EXPORT void w_fx(int which, int n, float bpm)
{
    const fd_fxctx x = { 44100, bpm, 0, 0, 0 };
    (which ? &SPIKE_DELAY : &SPIKE_DRIVE)->process(ST[which ? 1 : 0].b, V, &x, L, R, n);
}
EXPORT void w_note(int pitch, int vel)
{
    const fd_inctx x = { 44100, 120, 0, V };
    const fd_noteon q = { pitch, vel, 0, 0, V };
    if (vel) SPIKE_SYNTH.note_on(ST[2].b, &x, &q); else SPIKE_SYNTH.note_off(ST[2].b, &x, pitch);
}
EXPORT int w_synth(int n)
{
    const fd_inctx x = { 44100, 120, 0, V };
    return SPIKE_SYNTH.render(ST[2].b, &x, L, R, n);
}
