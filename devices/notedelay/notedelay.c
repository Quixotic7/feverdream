/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* NOTE DELAY: an example of a MIDI effect made outside the engine (devices/README.md). Each note goes on at once, and
 * again after TIME, at VELOCITY of how hard it was struck. The pitch bend goes on at BEND of what it was. */
#include <string.h>
#include "device.h"

#define NQ 256                  /* half for the beginnings; the other half is always there for the ends, one a pitch at the most */
typedef struct { double at; fd_midiev e; } late;
typedef struct {
    late q[NQ];                 /* what waits, oldest first */
    int n;
    double wait[128];           /* how long the note of each pitch waits, for its end to wait as long: TIME may be turned while it is held. 0: none */
    double now;                 /* a clock of its own, in quarter notes: it runs on whether or not the song plays */
} nd_t;

enum { V_TIME, V_SOFT, V_BEND, V_NV };
static const char *const TIMES[] = { "1/16", "1/8", "1/4" };
static const double BEATS[] = { 0.25, 0.5, 1 };

static int nd_run(void *state, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    nd_t *z = state;
    const double wait = BEATS[(int)(x->v[V_TIME] + 0.5f)];
    int i, o = 0;
    for (i = 0; i < nin; i++) {
        fd_midiev e = in[i];
        const int k = e.st & 0xF0;
        if (k == 0xE0) {                                /* the bend: 8192 is at rest */
            const int b = 8192 + (int)((float)((e.d2 << 7 | e.d1) - 8192) * x->v[V_BEND]);
            e.d1 = (uint8_t)(b & 127), e.d2 = (uint8_t)(b >> 7);
        }
        if (o < cap)
            out[o++] = e;                               /* straight on: with its tag, so that its step's locks go with it */
        if (k == 0x90)
            z->wait[e.d1] = z->n < NQ / 2 ? wait : 0;
        if ((k == 0x90 || k == 0x80) && z->wait[e.d1] > 0) {
            if (k == 0x90) {
                const int soft = (int)((float)e.d2 * x->v[V_SOFT] + 0.5f);
                e.d2 = (uint8_t)(soft < 1 ? 1 : soft);
            }
            e.slide = 0;
            z->q[z->n].at = z->now + z->wait[e.d1], z->q[z->n].e = e, z->n++;
            if (k == 0x80)
                z->wait[e.d1] = 0;
        }
    }
    for (i = 0; i < z->n && o < cap;)                   /* what is due */
        if (z->q[i].at <= z->now) {
            out[o++] = z->q[i].e;
            memmove(z->q + i, z->q + i + 1, sizeof z->q[0] * (size_t)(--z->n - i));
        } else
            i++;
    z->now += (double)x->n / x->rate * x->bpm / 60;
    return o;
}

static const fd_miclass ND = { sizeof(nd_t), FD_TAKE_BEND, nd_run, 0 };        /* no reset of its own: its state is cleared for it */
static const fd_valdesc VALUES[] = {
    { V_TIME, "Delay Time", "TIME", FD_V_CHOICE, 0, 2, 1, 0, 0, TIMES },
    { V_SOFT, "Echo Velocity", "VELOCITY", FD_V_CONT, 0, 100, 0.6f, FD_C_LIN, FD_U_PCT, 0 },
    { V_BEND, "Bend Amount", "BEND", FD_V_CONT, 0, 100, 1, FD_C_LIN, FD_U_PCT, 0 },
};
static const fd_devdesc DEVICE = {
    FD_DEVICE_API, "feverdream.notedelay", "NOTE DELAY", "Note delay", 1, V_NV, VALUES,
    0, 0,                       /* neither an effect nor an instrument: */
    1, FD_DEV_MIDI, &ND         /* version 1, a MIDI effect, and its calls */
};
const fd_devdesc *fd_device(int i) { return i == 0 ? &DEVICE : 0; }
