/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Three devices for the checks alone (docs/M0-AUDIT.md 807), a library like any made outside the engine: a MIDI effect that
 * gives each note a bend and a pressure of its own, an instrument that reads them, and the same one saying that it takes a
 * shaped note too (809). tools/miditest.c loads it as a
 * native library and web/test.mjs as WebAssembly; both are held to tests/fixtures/each.txt. */
#include <math.h>
#include <string.h>
#include "device.h"

/* EACH NOTE: a key of the first half of an octave begins AMOUNT below its pitch, one of the second above it, and comes to its pitch over a quarter note;
 * its pressure grows as it does. What its own pad's pressure is, is passed on once it is there */
typedef struct { uint8_t on, pitch, chan; float t; int bend, press; } note_t;
typedef struct { note_t n[16]; } each_t;
static int each_run(void *state, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    each_t *z = state;
    int i, c, o = 0;
    for (i = 0; i < nin; i++) {
        const int k = in[i].st & 0xF0;
        c = in[i].st & 15;
        if (k == 0x90 && c) {
            note_t *q = &z->n[c];
            memset(q, 0, sizeof *q);
            q->on = 1, q->pitch = in[i].d1, q->chan = (uint8_t)c, q->bend = -1, q->press = -1;
        }
        if (k == 0x80 && c && z->n[c].pitch == in[i].d1)
            z->n[c].on = 0;
    }
    for (c = 1; c < 16; c++) {                          /* the bends first: a note put out begins where its channel is */
        note_t *q = &z->n[c];
        if (q->on && q->t <= 1 && o + 2 < cap) {
            const float away = q->t >= 1 ? 0 : 1 - q->t, semis = (q->pitch % 12 < 6 ? -1.0f : 1.0f) * x->v[0] * 48 * away;
            const int b = 8192 + (int)(semis / 48.0f * 8191.0f), p = (int)(127.0f * (1 - away));
            if (b != q->bend)
                out[o].st = (uint8_t)(0xE0 | c), out[o].d1 = (uint8_t)(b & 127), out[o].d2 = (uint8_t)(b >> 7), out[o].slide = 0, out[o].tag = 0, o++, q->bend = b;
            if (p != q->press)
                out[o].st = (uint8_t)(0xD0 | c), out[o].d1 = (uint8_t)p, out[o].d2 = 0, out[o].slide = 0, out[o].tag = 0, o++, q->press = p;
            q->t = q->t >= 1 ? 2 : fminf(1, q->t + (float)x->n / x->rate * x->bpm / 60);
        }
    }
    for (i = 0; i < nin && o < cap; i++)
        if ((in[i].st & 0xF0) != 0xD0 || (in[i].st & 15) == 0 || z->n[in[i].st & 15].t > 1)
            out[o++] = in[i];
    return o;
}
static const fd_miclass EACH = { sizeof(each_t), FD_TAKE_EACH, each_run, 0 };
static const fd_valdesc AMOUNT[] = { { 0, "Amount", "AMOUNT", FD_V_CONT, 0, 48, 0.25f, FD_C_LIN, FD_U_SEMI, 0 } };

/* EACH SINE: a sine a note, at its pitch, the track's bend and its own, as loud as it is pressed */
typedef struct { int on, held, pitch, chan; float ph; } voice;
typedef struct { voice v[16]; int next; } sine_t;
static void sine_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    sine_t *z = state;
    voice *v = &z->v[z->next++ & 15];
    (void)x;
    v->on = v->held = 1, v->pitch = q->pitch, v->chan = q->chan, v->ph = 0;
}
static void sine_off(void *state, const fd_inctx *x, int pitch)
{
    sine_t *z = state;
    int k;
    (void)x;
    for (k = 0; k < 16; k++)
        if (z->v[k].pitch == pitch)
            z->v[k].on = 0;
}
static void sine_all_off(void *state) { memset(state, 0, sizeof(sine_t)); }
static int sine_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    sine_t *z = state;
    int k, i, live = 0;
    for (k = 0; k < 16; k++) {
        voice *v = &z->v[k];
        const float dt = 440.0f * powf(2.0f, ((float)(v->pitch - 69) + x->bend + x->nbend[v->chan]) / 12.0f) / x->rate, a = 0.02f + 0.3f * fmaxf(x->press, x->npress[v->chan]);
        if (!v->on)
            continue;
        live++;
        for (i = 0; i < n; i++) {
            const float s = a * sinf(6.2831853f * v->ph);
            l[i] += s, r[i] += s;
            v->ph += dt, v->ph -= floorf(v->ph);
        }
    }
    return live;
}
static const fd_inclass SINE = { 0, sizeof(sine_t), sine_on, sine_off, sine_all_off, sine_render, 0, 0, 0 };

static const fd_devdesc DEVICE[3] = {
    { FD_DEVICE_API, "test.eachnote", "EACH NOTE", "Each note", 1, 1, AMOUNT, 0, 0, 1, FD_DEV_MIDI | FD_DEV_EACH, &EACH },
    { FD_DEVICE_API, "test.eachsine", "EACH SINE", "Each sine", 1, 0, 0, 0, &SINE, 1, FD_DEV_EACH, 0 },
    { FD_DEVICE_API, "test.shapesine", "SHAPE SINE", "Shape sine", 1, 0, 0, 0, &SINE, 1, FD_DEV_EACH | FD_DEV_SHAPE, 0 },
};
const fd_devdesc *fd_device(int i) { return i >= 0 && i < 3 ? &DEVICE[i] : 0; }
