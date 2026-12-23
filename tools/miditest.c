/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of MIDI effects made outside the engine (core/device.h, fd_miclass; docs/M0-AUDIT.md 806): the example, built
 * as a library by itself, and devices described inside this program that write down what they are given and answer
 * what they are told to. What leaves the zone is taken from the engine's queue of MIDI out, as a host takes it.
 *   fd-miditest cost   how long the heaviest track count takes with four of them on each, and stops
 *   fd-miditest song   what a short song puts out through NOTE DELAY, for tests/fixtures/notedelay.txt: the page's engine is held to the same (web/test.mjs) */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"
#include "device.h"

static int failed;
static char d[1200];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[80];
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
#define ADD(tr, kind) C(FC_MIDI_FX, tr, -1, 1, -1, kind, 0)
#define SETV(tr, place, id, v) C(FC_PARAM_SET, tr, -1, id, -1, (int)P.t[tr].id_mfx[place], v)
#define PAD(tr, p, v) C(FC_PAD, tr, -1, p, v, 0, 0)
#define IN(st, d1, d2) C(FC_MIDI_IN, 0, -1, (st) | 15, d1, d2, 0)      /* from outside, on the control channel: the chosen track, the first */

/* ------------------------------------------------------------------ what goes out as MIDI */
typedef struct { int st, d1, d2; long at; } mev;
static mev EV[20000];
static int nev, unbegun, tally[16][128];
static long g_now;                                      /* frames made */
static float g_pk, OUT[44100 * 12];
static long nout;
static void take(void)
{
    fd_mev e[64];
    int n, i;
    while ((n = q_midi_out_take(e, 64)) > 0)
        for (i = 0; i < n; i++) {
            int *c = &tally[e[i].st & 15][e[i].d1 & 127];
            const int k = e[i].st & 0xF0;
            if (k == 0x90 && e[i].d2) ++*c;
            else if ((k == 0x80 || k == 0x90) && --*c < 0) unbegun++, *c = 0;
            else if (k == 0xB0 && e[i].d1 == 123) {
                memset(tally[e[i].st & 15], 0, sizeof tally[0]);        /* (all notes off: what a hush says last) */
                continue;
            }
            if (nev < 20000)
                EV[nev].st = e[i].st, EV[nev].d1 = e[i].d1, EV[nev].d2 = e[i].d2, EV[nev].at = g_now + e[i].frame, nev++;
        }
}
static void run(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int j;
    for (i = 0; i < blocks; i++) {
        const float *o = w_render(128);
        for (j = 0; j < 256; j++)
            g_pk = fabsf(o[j]) > g_pk ? fabsf(o[j]) : g_pk;
        if (nout + 128 <= (long)(sizeof OUT / sizeof OUT[0]))
            memcpy(OUT + nout, o, sizeof(float) * 128), nout += 128;
        take(), g_now += 128;
    }
}
static int left(void)                                   /* notes out there that have not ended */
{
    int i, n = 0;
    for (i = 0; i < 16 * 128; i++)
        n += tally[i / 128][i % 128];
    return n;
}
static const char *seen(int from)                       /* "+60:100 -60 b8192 p0 c74:3" */
{
    static char s[900];
    int i, at = 0;
    s[0] = 0;
    for (i = from; i < nev && at < 860; i++) {
        const mev *e = &EV[i];
        const int k = e->st & 0xF0;
        if (k == 0x90 && e->d2) at += snprintf(s + at, sizeof s - (size_t)at, "%s+%d:%d", at ? " " : "", e->d1, e->d2);
        else if (k == 0x80 || k == 0x90) at += snprintf(s + at, sizeof s - (size_t)at, "%s-%d", at ? " " : "", e->d1);
        else if (k == 0xE0) at += snprintf(s + at, sizeof s - (size_t)at, "%sb%d", at ? " " : "", e->d2 << 7 | e->d1);
        else if (k == 0xD0) at += snprintf(s + at, sizeof s - (size_t)at, "%sp%d", at ? " " : "", e->d1);
        else if (k == 0xB0) at += snprintf(s + at, sizeof s - (size_t)at, "%sc%d:%d", at ? " " : "", e->d1, e->d2);
    }
    return s;
}
static void fresh(void)
{
    int t;
    w_init(), w_new(), w_bpm(120), w_master(0.5f);
    for (t = 0; t < FD_NT; t++)
        C(FC_TRACK_TYPE, t, -1, TY_SYNTH, 0, 0, 0);
    C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 1, 1.0f);       /* the first track's notes out on channel 1 */
    run(0.05);
    nev = 0, unbegun = 0, memset(tally, 0, sizeof tally), nout = 0;
}

/* ------------------------------------------------------------------ devices described here */
enum { M_PASS, M_SWALLOW, M_NOISE, M_FLOOD, M_BEND, M_CC, M_TAGLESS };
typedef struct { int runs, notes, resets; uint32_t rng; } probe_t;
typedef struct { uint8_t st, d1, d2, slide, playing; int32_t tag; int n; double beats; } heard_t;
static heard_t LG[20000];
static int nlg, g_mode, g_badcount, g_resets, g_lastnotes;
static float g_v0;
static uint32_t rn(probe_t *z) { z->rng = z->rng * 1664525u + 1013904223u + (z->rng == 0); return z->rng >> 8; }
static int probe(void *st, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    probe_t *z = st;
    int i, o = 0;
    z->runs++, g_v0 = x->v[0];
    for (i = 0; i < nin; i++) {
        if (nlg < 20000) {
            heard_t *h = &LG[nlg++];
            h->st = in[i].st, h->d1 = in[i].d1, h->d2 = in[i].d2, h->slide = in[i].slide, h->tag = in[i].tag, h->beats = x->beats, h->n = x->n, h->playing = (uint8_t)x->playing;
        }
        z->notes += in[i].st == 0x90;
        if (in[i].st < 0xF0 && g_mode != M_SWALLOW && g_mode != M_NOISE && o < cap) {
            out[o] = in[i];
            if (g_mode == M_TAGLESS)
                out[o].tag = 0;
            o++;
        }
    }
    g_lastnotes = z->notes;
    if (g_mode == M_NOISE) {
        const int n = (int)(rn(z) % 12);
        for (i = 0; i < n; i++)
            out[i].st = (uint8_t)rn(z), out[i].d1 = (uint8_t)rn(z), out[i].d2 = (uint8_t)rn(z), out[i].slide = (uint8_t)rn(z), out[i].tag = (int32_t)(rn(z) << 12 ^ rn(z));
        if (rn(z) % 50 == 0)                            /* .. and a count that is not one */
            return g_badcount++ & 1 ? -5 : 1000000;
        return n;
    }
    if (g_mode == M_FLOOD)
        for (i = 0; i < 64 && o < cap; i++, o++)
            out[o] = (fd_midiev){ (uint8_t)(z->runs & 1 ? 0x90 : 0x80), (uint8_t)(i + 32), 90, 0, 0 };
    if (g_mode == M_BEND && z->runs == 1 && o + 2 <= cap)
        out[o++] = (fd_midiev){ 0xE0, 127, 127, 0, 0 };
    if (g_mode == M_CC && nin && in[0].st == 0x90)
        out[o++] = (fd_midiev){ 0xB3, 74, 10, 0, 0 }, out[o++] = (fd_midiev){ 0xB0, 74, 20, 0, 0 }, out[o++] = (fd_midiev){ 0xB0, 1, 64, 0, 0 }, out[o++] = (fd_midiev){ 0xB0, 123, 0, 0, 0 },
        out[o++] = (fd_midiev){ 0xF8, 0, 0, 0, 0 }, out[o++] = (fd_midiev){ 0xD0, 99, 5, 0, 0 };
    return o;
}
static int g_flood;                                     /* a device that floods the next one with one pitch, then ends another (1); then ends them all (3) */
static int flood(void *st, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    int o = 0, i;
    (void)st, (void)x, (void)in, (void)nin, (void)cap;
    if (g_flood == 1)
        out[o++] = (fd_midiev){ 0x90, 61, 100, 0, 0 };
    if (g_flood == 1 || g_flood == 3)
        for (i = 0; i < 250; i++)
            out[o++] = (fd_midiev){ (uint8_t)(g_flood == 1 ? 0x90 : 0x80), 60, 100, 0, 0 };
    if (g_flood == 1)
        out[o++] = (fd_midiev){ 0x80, 61, 0, 0, 0 };
    g_flood += o > 0;
    return o;
}
static void probe_reset(void *st) { ((probe_t *)st)->resets++, g_resets++; }
static const fd_valdesc PV[1] = { { 0, "Amount", "AMOUNT", FD_V_CONT, 0, 100, 0.25f, FD_C_LIN, FD_U_PCT, 0 } };
#define ALL (FD_TAKE_BEND | FD_TAKE_PRESS | FD_TAKE_CC | FD_TAKE_CLOCK)
static const fd_miclass CALL = { sizeof(probe_t), ALL, probe, probe_reset }, CNONE = { sizeof(probe_t), 0, probe, 0 }, CBEND = { sizeof(probe_t), FD_TAKE_BEND, probe, probe_reset };
#define DESC(uid, name, cls, cost) { FD_DEVICE_API, uid, name, "A probe", cost, 1, PV, 0, 0, 1, FD_DEV_MIDI, cls }
static int untag(void *st, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)      /* passes everything, and says of nothing where it came from */
{
    int i;
    (void)st, (void)x;
    for (i = 0; i < nin && i < cap; i++)
        out[i] = in[i], out[i].tag = 0;
    return i;
}
static const fd_miclass CUNTAG = { 16, 0, untag, 0 };
static const fd_devdesc DUNTAG = DESC("test.untag", "UNTAG", &CUNTAG, 1);
static const fd_devdesc DALL = DESC("test.all", "ALL", &CALL, 1), DNONE = DESC("test.none", "NONE", &CNONE, 1), DBEND = DESC("test.bend", "BENDS", &CBEND, 1);

static int count(int st)
{
    int i, n = 0;
    for (i = 0; i < nlg; i++)
        n += LG[i].st == st;
    return n;
}
static const char *heard(int from)
{
    static char s[900];
    int i, at = 0;
    s[0] = 0;
    for (i = from; i < nlg && at < 860; i++)
        at += snprintf(s + at, sizeof s - (size_t)at, "%s%02x:%d:%d", at ? " " : "", LG[i].st, LG[i].d1, LG[i].d2);
    return s;
}
static int reg(const fd_devdesc *q, char *why) { return r_register(q, why, 160); }
static int cmpd(const void *a, const void *b) { return *(const double *)a < *(const double *)b ? -1 : *(const double *)a > *(const double *)b; }
static double period(long a, long b)                    /* the middle distance between upward crossings of nothing */
{
    static double w[4000];
    long i;
    double last = -1;
    int n = 0;
    for (i = a + 1; i < b && i < nout && n < 4000; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)i - (double)OUT[i] / (double)(OUT[i] - OUT[i - 1]);
            if (last >= 0) w[n++] = at - last;
            last = at;
        }
    qsort(w, (size_t)n, sizeof w[0], cmpd);
    return n ? w[n / 2] : 0;
}
static int cost(int kind)
{
    struct timespec a, b;
    double us[2];
    int pass, i, t;
    for (pass = 0; pass < 2; pass++) {
        fresh();
        for (t = 0; t < FD_NT; t++) {
            for (i = 0; i < 16; i += 2)
                w_toggle(t, 0, i, 48 + t + i);
            for (i = 0; i < FD_NMFX && pass; i++)
                ADD(t, kind);
            K(FC_LAUNCH, t, 0, -1, 0, 0, 0, 0);
        }
        w_play(1), run(1);
        clock_gettime(CLOCK_MONOTONIC, &a);
        for (i = 0; i < 344 * 20; i++)
            w_render(128), take();
        clock_gettime(CLOCK_MONOTONIC, &b);
        us[pass] = ((double)(b.tv_sec - a.tv_sec) * 1e6 + (double)(b.tv_nsec - a.tv_nsec) / 1e3) / (344 * 20);
    }
    printf("eight synth tracks playing: %.2f us a block of 2902; with 32 NOTE DELAYs %.2f us\n", us[0], us[1]);
    return 0;
}

/* a bar through NOTE DELAY, as web/test.mjs plays it too: every message out, and the frame it goes at */
static const char *song(int kind)
{
    static const int at[5] = { 0, 3, 6, 10, 14 }, len[5] = { 1, 2, 3, 1, 4 };
    static char s[4000];
    int i, n = 0;
    w_init(), w_new(), w_bpm(120), w_master(0.5f);
    C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), PT_MIDI_OUT, 1, 1);
    for (i = 0; i < 5; i++)
        w_toggle(1, 0, at[i], 48 + 3 * i), K(FC_NOTE_SET, 1, 0, -1, at[i], 48 + 3 * i, 60 + 10 * i, (float)len[i]);
    ADD(1, kind), SETV(1, 0, 0, 0), SETV(1, 0, 1, 0.5f);
    for (i = 0; i < 344 * 2; i++)
        w_render(128), take();
    nev = 0, g_now = 0;
    K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0);
    for (i = 0; i < 700; i++)
        w_render(128), take(), g_now += 128;
    for (i = 0; i < nev && n < 3900; i++)
        n += snprintf(s + n, sizeof s - (size_t)n, "%ld %02x %d %d\n", EV[i].at, EV[i].st, EV[i].d1, EV[i].d2);
    return s;
}

int main(int argc, char **argv)
{
    const fd_devtype *nd;
    char why[12][160];
    int all, none, bend, base, i, t, n;
    fd_devices_load("build/devices", 0);
    nd = r_type_uid("feverdream.notedelay");
    if (argc > 1 && !strcmp(argv[1], "cost"))
        return cost(nd->kind);
    if (argc > 1 && !strcmp(argv[1], "song"))
        return fputs(song(nd->kind), stdout) < 0;

    /* ---- loaded, and refused */
    snprintf(d, sizeof d, "kind %d of %d, %d values, cost %d", nd ? nd->kind : -1, r_mfxs(), nd ? nd->dev->npar : 0, nd ? nd->cost : -1);
    ok("the example is loaded from its library and is a MIDI effect like any other", nd && nd->category == CAT_MIDI && nd->kind >= MZ_N && r_type_mfx(nd->kind) == nd && dev_mfx(nd->kind) == nd->dev && nd->ev_in && nd->ev_out
       && !nd->audio_in && !nd->audio_out && nd->dev->npar == 3 && nd->lock && !strcmp(nd->dev->name, "NOTE DELAY"), d);
    {
        size_t cn = 0;
        char *cat = r_catalog(&cn);
        const char *at = cat ? strstr(cat, "\"name\":\"NOTE DELAY\"") : 0;
        ok("the page's catalog lists it as a MIDI effect, with its uid, its values and their words", at && strstr(cat, "\"cat\":\"midi\",\"name\":\"NOTE DELAY\"") && strstr(at, "\"uid\":\"feverdream.notedelay\"") && strstr(at, "\"choices\":[\"1/16\",\"1/8\",\"1/4\"]"), "");
        free(cat);
    }
    {
        static const fd_fxclass FX = { 0, 16, 0, 0 };
        static const fd_miclass NORUN = { 8, 0, 0, 0 }, NOSIZE = { 0, 0, probe, 0 }, HUGE_ = { 40u << 20, 0, probe, probe_reset }, BIGNR = { 70000, 0, probe, 0 }, ODD = { 8, 64, probe, 0 };
        fd_devdesc q[8];
        int r[8], good = 1;
        for (i = 0; i < 8; i++)
            q[i] = DALL, q[i].uid = "test.bad";
        q[0].mi = 0, q[1].fx = &FX, q[2].mi = &NORUN, q[3].mi = &NOSIZE, q[4].mi = &HUGE_, q[5].mi = &BIGNR, q[6].mi = &ODD, q[7].nval = 17;
        for (i = 0; i < 8; i++)
            why[i][0] = 0, r[i] = reg(&q[i], why[i]), good &= !r[i] && why[i][0];
        snprintf(d, sizeof d, "%s / %s / %s / %s / %s", why[0], why[2], why[5], why[6], why[7]);
        ok("one that will not do is refused, in words: no calls, two kinds at once, no run, no size, too large, no reset for a large one, an unknown wish, too many values", good && !r_type_uid("test.bad"), d);
    }
    {   /* a description from before MIDI effects ends at its flags; what lies after it is not read */
        static struct { fd_devdesc q; uint8_t past[64]; } old;
        static const fd_devtype *y;
        extern const fd_fxclass OLDFX;
        memset(&old, 0xFF, sizeof old);
        old.q.api = FD_DEVICE_API, old.q.uid = "test.old", old.q.name = "OLD", old.q.say = "Old", old.q.cost = 1, old.q.nval = 0, old.q.val = 0, old.q.fx = &OLDFX, old.q.in = 0, old.q.version = 1, old.q.flags = 0;
        i = reg(&old.q, why[0]), y = r_type_uid("test.old");
        ok("a device built before there were MIDI effects loads as it did: what lies past its description is not read", i && y && y->category == CAT_FX && !r_miclass(MZ_N + y->type - 1000), i ? "" : why[0]);
    }
    reg(&DALL, why[0]), reg(&DNONE, why[1]), reg(&DBEND, why[2]);
    all = r_type_uid("test.all")->kind, none = r_type_uid("test.none")->kind, bend = r_type_uid("test.bend")->kind;

    /* ---- NOTE DELAY: notes, later and softer, with their ends */
    fresh(), base = x_states();
    ADD(0, nd->kind);
    run(0.01);
    PAD(0, 60, 100), run(0.1), PAD(0, 60, 0), run(0.5);
    {
        const long gap = nev > 2 ? EV[2].at - EV[0].at : 0, held = nev > 3 ? EV[3].at - EV[2].at : 0;
        snprintf(d, sizeof d, "%s; the second %ld frames after the first (11025 is an eighth at 120), held %ld (the key %ld)", seen(0), gap, held, nev > 1 ? EV[1].at - EV[0].at : 0);
        ok("a note comes out of it at once and again an eighth later, softer, each with its end", !strcmp(seen(0), "+60:100 -60 +60:60 -60") && labs(gap - 11025) <= 64 && labs(held - (EV[1].at - EV[0].at)) <= 64 && !left() && x_states() == base + 1, d);
    }
    nev = 0, SETV(0, 0, 0, 2), SETV(0, 0, 1, 0.3f);
    PAD(0, 60, 100), run(0.1), PAD(0, 60, 0), run(0.7);
    snprintf(d, sizeof d, "%s, %ld frames later", seen(0), nev > 2 ? EV[2].at - EV[0].at : 0);
    ok("its values reach it: a quarter note later, softer yet", !strcmp(seen(0), "+60:100 -60 +60:30 -60") && labs(EV[2].at - EV[0].at - 22050) <= 64, d);

    /* ---- nothing is left on */
    {
        static const char *const HOW[] = { "switched off", "taken out", "swapped for another", "moved", "stopped", "undone", "a track made audio" };
        int bad = 0, at = 0;
        d[0] = 0;
        for (i = 0; i < 7; i++) {
            fresh();
            ADD(0, nd->kind), ADD(0, MZ_TRANSPOSE);
            SETV(0, 0, 0, 1);
            w_toggle(0, 0, 0, 64), C(FC_NOTE_SET, 0, 0, 0, 64, 100, 8);
            K(FC_LAUNCH, 0, 0, -1, 0, 0, 0, 0), w_play(1);
            run(0.3);                                   /* the note and its echo both sound */
            n = left();
            if (i == 0) C(FC_MIDI_FX, 0, -1, 3, 0, 0, 0);
            else if (i == 1) C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0);
            else if (i == 2) C(FC_MIDI_FX, 0, -1, 0, 0, none, 0);
            else if (i == 3) C(FC_MIDI_FX, 0, -1, 2, 0, 1, 0);
            else if (i == 4) w_play(0);
            else if (i == 5) C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            else C(FC_TRACK_TYPE, 0, -1, TY_AUDIO, 0, 0, 0);
            w_play(0), run(1);
            if (n < 1 || left() || unbegun)
                bad++, at += snprintf(d + at, sizeof d - (size_t)at, "%s: %d sounded, %d left, %d ends too many; ", HOW[i], n, left(), unbegun);
        }
        ok("its notes end when it is switched off, taken out, swapped, moved, stopped or undone, or its track is made audio", !bad, d);
    }

    /* ---- what it is told */
    fresh(), g_mode = M_PASS;
    ADD(0, all), run(0.01), nlg = 0, nev = 0;
    PAD(0, 60, 100), PAD(0, 60, 90), PAD(0, 60, 0), run(0.01), PAD(0, 60, 0), run(0.01);
    {
        int depth = 0, ord = 1;
        for (i = 0; i < nlg; i++)
            if (LG[i].st == 0x90) ord &= depth++ == 0;
            else if (LG[i].st == 0x80) ord &= --depth == 0;
        snprintf(d, sizeof d, "it was told %s", heard(0));
        ok("the same key twice is told as a note, its end, a note: never two of a pitch at once", ord && depth == 0 && count(0x90) == 2 && !left(), d);
    }
    fresh(), ADD(0, all), run(0.01), nlg = 0, nev = 0;
    IN(0xE0, 0, 96), run(0.05), IN(0xD0, 50, 0), IN(0xB0, 1, 64), IN(0xB0, 11, 30), IN(0xB0, 74, 7), IN(0xB0, 123, 0), run(0.01);
    {
        const heard_t *b = 0;
        int cc = 0;
        for (i = 0; i < nlg; i++) {
            if (LG[i].st == 0xE0) b = &LG[i];
            cc += LG[i].st == 0xB0 && ((LG[i].d1 == 1 && LG[i].d2 == 64) || (LG[i].d1 == 11 && LG[i].d2 == 30) || (LG[i].d1 == 74 && LG[i].d2 == 7));
        }
        snprintf(d, sizeof d, "the bend ends at %d (12288 sent), pressure %d time, %d controllers of 3; the instrument hears %.4f, %.4f, %.4f, %.4f; out: %s", b ? b->d2 << 7 | b->d1 : -1, count(0xD0), count(0xB0), md_expr(0, XS_BEND), md_expr(0, XS_PRESS),
                 md_expr(0, XS_WHEEL), md_cc11(0), seen(nev > 8 ? nev - 8 : 0));
        ok("it is told the bend, the pressure and every controller; given back, the instrument hears them as they were", b && (b->d2 << 7 | b->d1) == 12288 && count(0xD0) == 1 && cc == 3 && count(0xB0) == 3 && fabsf(md_expr(0, XS_BEND) - 0.75f) < 1e-4f
           && fabsf(md_expr(0, XS_PRESS) - 50 / 127.0f) < 1e-4f && fabsf(md_expr(0, XS_WHEEL) - 64 / 127.0f) < 1e-4f && fabsf(md_cc11(0) - 30 / 127.0f) < 1e-4f, d);
        n = 0;
        for (i = 0; i < nev; i++)
            n |= (EV[i].st == 0xE0 && (EV[i].d2 << 7 | EV[i].d1) == 12288) | (EV[i].st == 0xD0 && EV[i].d1 == 50) << 1 | (EV[i].st == 0xB0 && EV[i].d1 == 74 && EV[i].d2 == 7) << 2 | (EV[i].st == 0xB0 && EV[i].d1 == 1 && EV[i].d2 == 64) << 3;
        ok(".. and as it put them out itself they go out as MIDI too, on the track's channel", n == 15, d);
    }
    w_play(1), run(0.05), i = nev, w_play(0), run(0.02);
    {
        int j, bz = 0, pz = 0;
        for (j = i; j < nev; j++)
            bz |= EV[j].st == 0xE0 && EV[j].d2 == 64 && EV[j].d1 == 0, pz |= EV[j].st == 0xD0 && EV[j].d1 == 0;
        snprintf(d, sizeof d, "out: %s; then the hand still holds the bend, so it is told again: the instrument hears %.4f", seen(i), md_expr(0, XS_BEND));
        ok("stopped, the bend out there goes to the middle and the pressure to nothing, and a hand still on it is told afresh", bz && pz && fabsf(md_expr(0, XS_BEND) - 0.75f) < 1e-3f, d);
    }
    C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0), run(0.01);
    ok("taken out, the instrument hears the hand itself again", md_expr(0, XS_BEND) == md_hand(0, XS_BEND) && md_expr(0, XS_PRESS) == md_hand(0, XS_PRESS) && md_hand(0, XS_PRESS) > 0.3f, "");
    i = nev, IN(0xE0, 0, 80), IN(0xD0, 9, 0), run(0.05);
    snprintf(d, sizeof d, "out: %s", seen(i));
    ok("with no such device a hand's bend and pressure stay in, as they did", !seen(i)[0], d);

    fresh(), ADD(0, bend), g_mode = M_SWALLOW, run(0.01), nlg = 0, nev = 0;
    IN(0xE0, 0, 96), IN(0xD0, 50, 0), IN(0xB0, 1, 64), IN(0xB0, 74, 7), run(0.05);
    snprintf(d, sizeof d, "it was told %s; the instrument hears bend %.3f, pressure %.3f, wheel %.3f; the hand's bend is %.3f; out: %s", heard(0), md_expr(0, XS_BEND), md_expr(0, XS_PRESS), md_expr(0, XS_WHEEL), md_hand(0, XS_BEND), seen(0));
    ok("one that asks for the bend alone, and keeps it: the bend stops there, what it did not ask for goes past it", count(0xE0) > 0 && !count(0xD0) && !count(0xB0) && md_expr(0, XS_BEND) == 0.5f && fabsf(md_hand(0, XS_BEND) - 0.75f) < 1e-4f
       && fabsf(md_expr(0, XS_PRESS) - 50 / 127.0f) < 1e-4f && fabsf(md_expr(0, XS_WHEEL) - 64 / 127.0f) < 1e-4f && !seen(0)[0], d);

    fresh(), ADD(0, none), g_mode = M_CC, run(0.01), nev = 0;
    PAD(0, 60, 100), run(0.02);
    snprintf(d, sizeof d, "out: %s; the wheel is heard at %.3f, the pressure at %.3f", seen(0), md_expr(0, XS_WHEEL), md_expr(0, XS_PRESS));
    ok("what it makes itself goes out once a stretch, the newest of each; a channel message of its own, a clock or an all-notes-off does not", !strcmp(seen(0), "+60:100 p99 c1:64 c74:20") && fabsf(md_expr(0, XS_WHEEL) - 64 / 127.0f) < 1e-4f
       && fabsf(md_expr(0, XS_PRESS) - 99 / 127.0f) < 1e-4f, d);
    PAD(0, 60, 0);

    /* ---- the bend it makes bends the instrument */
    {
        double p[2];
        float st = 0;
        for (i = 0; i < 2; i++) {
            fresh(), g_mode = i ? M_BEND : M_PASS;
            ADD(0, none), run(0.02);
            PAD(0, 57, 100), run(0.2), nout = 0, run(0.4);
            p[i] = period(0, nout), md_bend_for(0), st = md_st[1], md_bend_for(-1);
            PAD(0, 57, 0);
        }
        snprintf(d, sizeof d, "a wave every %.2f frames, and %.2f with the bend all the way up: %.2f semitones by the ear, %.3f by the engine (the track's range is %d)", p[0], p[1], 12 * log2(p[0] / p[1]), st, m_bend_range(&P.t[0]));
        ok("a bend it makes bends the track's synth by the track's range", st == (float)m_bend_range(&P.t[0]) && fabs(12 * log2(p[0] / p[1]) - st) < 0.2, d);
    }

    /* ---- the clock */
    fresh(), g_mode = M_PASS, ADD(0, all), run(0.3), nlg = 0;
    w_play(1), run(2.0), w_play(0), run(0.1);
    {
        int fa = -1, fc = -1, last = -1, f8 = 0, mono = 1, off = 0;
        for (i = 0; i < nlg; i++) {
            if (LG[i].st == 0xFA) fa = fa < 0 ? i : -9;
            if (LG[i].st == 0xFC) fc = i;
            if (LG[i].st == 0xF8) {
                off += fabs(LG[i].beats * 24 - f8) > 1.0;       /* (told at the start of the stretch it falls in) */
                f8++, last = i, mono &= LG[i].playing;
            }
        }
        snprintf(d, sizeof d, "play %s first, %d pulses in two seconds at 120 (96 and the one it starts on), %d of them out of place, then stop; the clock at the first %.4f", fa == 0 ? "told" : "NOT told", f8, off, nlg ? LG[0].beats : -1);
        ok("play, twenty-four pulses a quarter note, stop", fa == 0 && fc > last && f8 >= 96 && f8 <= 97 && mono && !off && fabs(LG[0].beats) < 0.001, d);
    }

    /* ---- a step's lock goes through it to the instrument, and a passing device changes nothing */
    {
        static float ref[3][44100 * 3];
        long diff1 = 0, diff2 = 0;
        for (i = 0; i < 3; i++) {
            fresh(), g_mode = i == 2 ? M_TAGLESS : M_PASS;
            if (i) ADD(0, all);
            for (n = 0; n < 16; n += 2)
                w_toggle(0, 0, n, 45 + n);
            w_lock(0, 0, 4, 3, 0.9f), w_lock(0, 0, 8, 3, 0.1f), w_lock(0, 0, 8, 5, 0.9f);
            w_trig(0, 0, 6, 5, 1);
            run(1.5);
            K(FC_LAUNCH, 0, 0, -1, 0, 0, 0, 0), w_play(1);
            nout = 0, run(3), memcpy(ref[i], OUT, sizeof ref[i]);
        }
        for (n = 0; n < 44100 * 3; n++)
            diff1 += ref[0][n] != ref[1][n], diff2 += ref[0][n] != ref[2][n];
        snprintf(d, sizeof d, "%ld of 132300 frames differ through it; %ld when it drops the tags", diff1, diff2);
        ok("a song with locked steps sounds the same to the last bit through a device that passes everything; without the tags its locks are lost", diff1 == 0 && diff2 > 10000, d);
    }

    /* ---- in a chain */
    fresh(), g_mode = M_PASS;
    ADD(0, MZ_TRANSPOSE), ADD(0, nd->kind), ADD(0, nd->kind), ADD(0, MZ_TRANSPOSE);
    SETV(0, 0, 0, 12), SETV(0, 3, 1, 0), SETV(0, 3, 0, 5), run(0.01), nev = 0;
    PAD(0, 60, 100), run(0.05), PAD(0, 60, 0), run(0.8);
    {
        int at[4], k = 0;
        for (i = 0; i < nev; i++)
            if (EV[i].st == 0x90 && EV[i].d2 && k < 4)
                at[k++] = (int)EV[i].at;
        for (; k < 4; k++)
            at[k] = 0;
        snprintf(d, sizeof d, "%s, at %d, %d, %d frames", seen(0), at[1] - at[0], at[2] - at[0], at[3] - at[0]);
        ok("two of them between two of the engine's own: transposed, delayed twice, transposed again", nev == 8 && EV[0].d1 == 77 && EV[6].d1 == 77 && EV[6].d2 == 36 && labs(at[1] - at[0] - 11025) <= 64 && labs(at[2] - at[0] - 11025) <= 64 && labs(at[3] - at[0] - 22050) <= 96 && !left() && !unbegun, d);
    }
    fresh(), ADD(0, none), C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 1), ADD(1, all), g_mode = M_PASS, run(0.01), nlg = 0;
    PAD(0, 60, 100), run(0.01), PAD(0, 60, 0), run(0.01);
    snprintf(d, sizeof d, "the second track's device was told %s", heard(0));
    ok("what leaves it reaches the tracks its notes also play, and their devices", count(0x90) >= 1 && count(0x80) >= 1, d);

    /* ---- its state goes with it, and comes back */
    fresh(), g_mode = M_PASS;
    ADD(0, all), ADD(0, MZ_TRANSPOSE), run(0.01);
    PAD(0, 60, 100), run(0.01), PAD(0, 60, 0), run(0.01);
    n = g_lastnotes, C(FC_MIDI_FX, 0, -1, 2, 0, 1, 0), run(0.01);
    snprintf(d, sizeof d, "it had counted %d notes before it was moved and %d after; %d states held (%d without it)", n, g_lastnotes, x_states(), base);
    ok("moved in the zone it keeps what it knows", n >= 1 && g_lastnotes == n && x_states() == base + 1, d);
    C(FC_MIDI_FX, 0, -1, 0, 1, 0, 0), run(0.01), i = x_states(), C(FC_UNDO, -1, -1, 0, 0, 0, 0), run(0.01);
    snprintf(d, sizeof d, "%d states without it, %d after undo", i, x_states());
    ok("taken out its state is given back; undo brings one back", i == base && x_states() == base + 1, d);
    for (i = 0; i < 300; i++) {
        ADD(i % FD_NT, i & 1 ? all : nd->kind), run(0.003), C(FC_MIDI_FX, i % FD_NT, -1, 0, m_mfx_n(&P.t[i % FD_NT]) - 1, 0, 0);
        run(0.003);
    }
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0), run(0.01);
    snprintf(d, sizeof d, "%d states held", x_states());
    ok("three hundred put in and taken out, and a new project, leave nothing behind", x_states() == base && !x_waiting(), d);
    {   /* its memory comes from another thread: its notes pass it until then */
        fd_prep p;
        fd_reply r;
        int waited, rounds = 0, passed;
        fresh();
        for (i = 0; i < 4; i++) {
            const fd_cmd k = { FC_MIDI_FX, 0, 0, 0, -1, -1, -1, 1, -1, nd->kind, 0 };
            fd_cmd_prepare(&k, 0, 0, &p), fd_cmd_apply2(&k, 0, 0, &p, &r);
        }
        run(0.01), waited = x_waiting(), nev = 0;
        {
            const fd_cmd on = { FC_PAD, 0, 0, 0, -1, -1, -1, 60, 100, 0, 0 };
            fd_cmd_prepare(&on, 0, 0, &p), fd_cmd_apply2(&on, 0, 0, &p, &r);
        }
        run(0.01), passed = nev > 0 && EV[0].st == 0x90;
        while (x_waiting() && rounds < 20)
            x_provide(), run(0.01), rounds++;
        PAD(0, 60, 0), run(3);
        snprintf(d, sizeof d, "%s waited at first; the note went through; all had it after %d turns of the other thread; %d left on, %d ends too many", waited ? "some" : "NONE", rounds, left(), unbegun);
        ok("one whose memory has not come lets the notes pass, and a note begun before it came still ends", waited && passed && !x_waiting() && !left() && !unbegun, d);
    }

    /* ---- the file */
    {
        static fd_project a, b;
        size_t na = 0, nb = 0, nc = 0;
        char *ta, *tb, *tc, *u;
        int on;
        fresh(), ADD(2, MZ_ARP), ADD(2, nd->kind), SETV(2, 1, 1, 0.42f), C(FC_MIDI_FX, 2, -1, 3, 1, 0, 0);
        a = P, ta = st_to_text(&a, &na), i = st_from_text(&b, ta, na), tb = st_to_text(&b, &nb);
        on = i && na == nb && !memcmp(ta, tb, na) && b.t[2].mfx[1] == nd->kind && fabsf(b.t[2].mfxp[1][1] - 0.42f) < 1e-4f && b.t[2].id_mfx[1] == a.t[2].id_mfx[1] && (b.t[2].moff & 2) && strstr(ta, "\"uid\":\"feverdream.notedelay\"");
        for (u = ta; (u = strstr(u, "feverdream.notedelay")); u += 20)
            memcpy(u, "nobody.elsewhere.not", 20);
        i = st_from_text(&b, ta, na), tc = st_to_text(&b, &nc);
        snprintf(d, sizeof d, "opened with it: %s; without it the track has %d MIDI effect and %d bytes are kept aside; the file still names it: %s", on ? "the same file again" : "NOT the same", m_mfx_n(&b.t[2]), b.nattic, strstr(tc, "nobody.elsewhere.not") ? "yes" : "NO");
        ok("a project keeps it by its uid, its values and its switch; where it is not installed it is kept aside and written back", on && i && m_mfx_n(&b.t[2]) == 1 && b.t[2].mfx[0] == MZ_ARP && b.nattic > 0 && !st_lost() && strstr(tc, "\"uid\":\"nobody.elsewhere.not\""), d);
        free(ta), free(tb), free(tc);
    }
    /* ---- its values move: a step's lock on the device itself */
    fresh(), g_mode = M_PASS, ADD(0, all), w_toggle(0, 0, 0, 60), w_toggle(0, 0, 8, 62);
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, 0, -1, -1, 0, 8, (int32_t)P.t[0].id_mfx[0], 0.9f };
        float a, b;
        fd_cmd_apply(&k, 0, 0, 0), run(1);              /* (a step's lock is sounded once as it is entered) */
        K(FC_LAUNCH, 0, 0, -1, 0, 0, 0, 0), w_play(1), run(0.5), a = g_v0, run(0.8), b = g_v0;
        snprintf(d, sizeof d, "%.2f on the first step's note, %.2f on the ninth's", a, b);
        ok("a step can lock one of its values", fabsf(a - 0.25f) < 1e-4f && fabsf(b - 0.9f) < 1e-4f, d);
    }

    /* ---- baked after the MIDI effects */
    fresh(), g_mode = M_PASS, ADD(0, all), ADD(0, nd->kind);
    w_toggle(0, 0, 0, 60), C(FC_NOTE_SET, 0, 0, 0, 60, 100, 1), run(0.01);
    PAD(0, 50, 100), run(0.02), PAD(0, 50, 0), run(0.5);
    {
        const int was = g_lastnotes, states = x_states();
        const fd_clip *c = &P.t[0].clip[0];
        int s0 = 0, s2 = 0, v2 = 0;
        nlg = 0, i = C(FC_BAKE, 0, 0, 1, 1, 0, 0);
        for (n = 0; n < c->nn; n++)
            s0 += c->n[n].pitch == 60 && c->n[n].step == 0, s2 += c->n[n].pitch == 60 && c->n[n].step == 2, v2 = c->n[n].step == 2 ? c->n[n].vel : v2;
        snprintf(d, sizeof d, "%d notes: %d on the first step, %d on the third (velocity %d); it was told play %d time and %d pulses; both are switched off: %s", c->nn, s0, s2, v2, count(0xFA), count(0xF8), (P.t[0].moff & 3) == 3 ? "yes" : "NO");
        ok("baked, what they play is written as steps", i != -1000 && c->nn == 2 && s0 == 1 && s2 == 1 && v2 == 60 && count(0xFA) == 1 && count(0xF8) >= 96 && count(0xF8) <= 97 && (P.t[0].moff & 3) == 3, d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), run(0.01), PAD(0, 50, 100), run(0.01), PAD(0, 50, 0), run(0.01);
        snprintf(d, sizeof d, "it had counted %d notes, and counts on to %d; %d states before, %d after", was, g_lastnotes, states, x_states());
        ok(".. on a state of its own: what the device knew as it played is as it was", g_lastnotes == was + 1 && x_states() == states, d);
    }

    /* ---- what must not break it */
    fresh(), g_mode = M_FLOOD, ADD(0, all), g_pk = 0, run(2), C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0), run(0.5);
    snprintf(d, sizeof d, "%d messages out, %u dropped, %d left on, %d ends too many", nev, (unsigned)Q.dropped, left(), unbegun);
    ok("sixty-four notes a stretch, for two seconds: nothing is left on", !left() && !unbegun, d);
    {
        uint32_t rng = 7;
        int nans = 0, worst;
        fresh(), g_mode = M_NOISE;
        for (t = 0; t < FD_NT; t++) {
            C(FC_ROUTE, -1, -1, FD_PORT(t, PT_EV_OUT), PT_MIDI_OUT, 1, 1.0f + (float)t);
            for (i = 0; i < FD_NMFX; i++)
                ADD(t, i & 1 ? all : none);
            for (i = 0; i < 16; i += 3)
                w_toggle(t, 0, i, 40 + t + i);
            K(FC_LAUNCH, t, 0, -1, 0, 0, 0, 0);
        }
        nev = 0, unbegun = 0, memset(tally, 0, sizeof tally);
        w_play(1);
        for (i = 0; i < 4000; i++) {
            const float *o;
            rng = rng * 1664525u + 1013904223u;
            t = (int)(rng >> 10 & 7);
            switch (rng >> 24 & 31) {
            case 0: C(FC_MIDI_FX, t, -1, 0, (int)(rng >> 14 & 3), 0, 0); break;
            case 1: ADD(t, rng >> 14 & 1 ? all : MZ_ARP); break;
            case 2: C(FC_MIDI_FX, t, -1, 2, (int)(rng >> 14 & 3), (int)(rng >> 16 & 3), 0); break;
            case 3: C(FC_MIDI_FX, t, -1, 3, (int)(rng >> 14 & 3), (int)(rng >> 16 & 1), 0); break;
            case 4: C(FC_UNDO, -1, -1, 0, 0, 0, 0); break;
            case 5: w_play((int)(rng >> 14 & 1)); break;
            case 6: C(FC_BAKE, t, 0, 1, 1, 0, 0); break;
            case 7: C(FC_TRACK_TYPE, t, -1, rng >> 14 & 1 ? TY_SYNTH : TY_KIT, 0, 0, 0); break;
            default: PAD(t, (int)(rng >> 14 & 127), (int)(rng >> 21 & 1) * 100); break;
            }
            o = w_render(128), take();
            for (n = 0; n < 256; n++)
                nans += !(o[n] == o[n]) || fabsf(o[n]) > 8;
        }
        worst = left();
        g_mode = M_SWALLOW, w_play(1), run(0.01), w_play(0), run(3);
        snprintf(d, sizeof d, "4000 blocks, %d bad counts, %d notes sounding at the end of it, then %d left on, %d voices, %d ends too many, %d samples that are no sound", g_badcount, worst, left(), d_voices(), unbegun, nans);
        ok("thirty-two devices that answer nonsense, while the zone is changed, baked, stopped and undone: it plays on, and nothing is left on", g_badcount > 100 && !left() && !d_voices() && !unbegun && !nans, d);
        w_new(), run(0.01);
        ok(".. and nothing is held after", x_states() == base, "");
    }
    /* what the review of 23 December found */
    {   /* the example: TIME turned while a note is held, and locked on a step */
        const int nk = r_type_uid("feverdream.notedelay")->kind;
        int l1, u1;
        fresh(), ADD(0, nk), SETV(0, 0, 0, 2), run(0.02), nev = 0;
        PAD(0, 60, 100), run(0.1), SETV(0, 0, 0, 0), run(0.05), PAD(0, 60, 0), run(2);
        l1 = left() + d_voices(), u1 = unbegun;
        snprintf(d, sizeof d, "%s", seen(0));
        fresh(), ADD(0, nk), run(0.02);
        for (i = 0; i < 300; i++) {                     /* many keys at once, TIME turned all the while */
            const int k = i * 7 % 60;                   /* (each key down, then up the next time round) */
            PAD(0, 30 + k, i / 60 & 1 ? 0 : 90), SETV(0, 0, 0, (float)(i % 3)), run(0.004);
        }
        for (i = 0; i < 60; i++) PAD(0, 30 + i, 0);
        run(2);
        snprintf(d + strlen(d), sizeof d - strlen(d), "; then %d left on, %d ends too many, %d voices, %d messages; first: %d, %d", left(), unbegun, d_voices(), nev, l1, u1);
        ok("the example ends every note it repeats, whatever becomes of TIME while the note is held", !l1 && !u1 && !left() && !unbegun && !d_voices(), d);
    }
    {   /* a flood in front of a device: the real ends still come */
        static const fd_miclass CF = { 16, 0, flood, 0 };
        static const fd_devdesc DF = DESC("test.flood", "FLOODER", &CF, 1);
        reg(&DF, why[0]);
        fresh(), g_mode = M_PASS;
        ADD(0, r_type_uid("test.flood")->kind), ADD(0, none), run(0.02), nev = 0, g_flood = 1;
        run(0.02), i = tally[0][61], g_flood = 3, run(0.5);
        snprintf(d, sizeof d, "note 61 on after its end: %d; left at last: %d", i, left());
        ok("a flood of one pitch in front of a device does not lose another note's end", !i && g_flood == 4 && !left() && !unbegun, d);
    }
    {   /* two tracks that play each other; the same with a device that gives no tags; and one track into another that goes out */
        int over[3], first[3], m;
        for (m = 0; m < 3; m++) {
            fresh(), g_mode = m == 1 ? M_TAGLESS : M_PASS;
            ADD(0, none), ADD(1, m == 2 ? MZ_REPEAT : none);
            C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 1);
            C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 1);
            C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), PT_MIDI_OUT, 1, 2.0f);
            run(0.02), nev = 0;
            PAD(0, 60, 100), run(0.1), first[m] = d_voices(), PAD(0, 60, 0), run(1);
            nev = 0, run(1), over[m] = nev + left() + d_voices();
        }
        snprintf(d, sizeof d, "still at it a second later: %d, without tags %d, with the engine's REPEAT on the other %d; voices while it was held %d, %d, %d", over[0], over[1], over[2], first[0], first[1], first[2]);
        ok("two tracks that play each other, a device on each: the note ends, and with tags both tracks play it", !over[0] && !over[1] && !over[2] && first[0] == 2 && first[1] >= 1, d);
        reg(&DUNTAG, why[0]);
        for (m = 0; m < 3; m++) {                       /* chains: one without tags and one that passes on; the same with the example; CHORALROOT, which strikes again as a key ends */
            const int a = m < 2 ? r_type_uid("test.untag")->kind : MZ_CROOT, b = m == 1 ? nd->kind : none;
            fresh(), g_mode = M_PASS;
            ADD(0, a), ADD(0, b), ADD(1, a), ADD(1, b);
            C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 1);
            C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 1);
            C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), PT_MIDI_OUT, 1, 2.0f);
            run(0.02), nev = 0;
            PAD(0, 60, 100), run(0.5);
            if (m == 2) PAD(1, 60, 100), run(0.1);
            PAD(0, 60, 0), run(0.1);
            if (m == 2) PAD(1, 60, 0);
            run(1.5), first[m] = nev, nev = 0, run(1), over[m] = nev + left() + d_voices();
        }
        snprintf(d, sizeof d, "still at it a second later: %d, %d, %d; messages before that %d, %d, %d", over[0], over[1], over[2], first[0], first[1], first[2]);
        ok(".. and with two devices a track, one of them without tags, or CHORALROOT before one", !over[0] && !over[1] && !over[2] && first[0] < 40 && first[1] < 40 && first[2] < 40, d);
        for (m = 0; m < 2; m++) {
            fresh(), g_mode = M_PASS;
            if (m) ADD(1, none);
            C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 0, 0);
            C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 1);
            C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), PT_MIDI_OUT, 1, 2.0f);
            run(0.02), nev = 0;
            PAD(0, 60, 100), run(0.1), first[m] = d_voices(), PAD(0, 60, 0), run(0.5), over[m] = nev;
            PAD(1, 64, 100), run(0.1), PAD(1, 64, 0), run(0.5), over[m] = over[m] * 10 + nev;
        }
        snprintf(d, sizeof d, "messages out from the first track's note, then its own: %02d without a device, %02d with one; voices %d, %d", over[0], over[1], first[0], first[1]);
        ok("another track's note goes no further through a device than without it: played, not sent out", over[0] == 2 && over[1] == 2 && first[0] == first[1], d);
    }
    {   /* thirty-two of them in a song that is opened: how many turns of the other thread until all have their memory */
        fd_prep p;
        fd_reply r;
        int turns = 0;
        fresh();
        for (i = 0; i < FD_NT * FD_NMFX; i++) {
            const fd_cmd k = { FC_MIDI_FX, 0, 0, (int16_t)(i / FD_NMFX), -1, -1, -1, 1, -1, none, 0 };
            fd_cmd_prepare(&k, 0, 0, &p), fd_cmd_apply2(&k, 0, 0, &p, &r);
        }
        for (; turns < 60; turns++) {
            w_render(128);
            if (!x_waiting()) break;
            x_provide();
        }
        snprintf(d, sizeof d, "%d turns", turns);
        ok("thirty-two of them have their memory in a few turns", x_states() >= 32 && turns <= 10, d);
    }
    {   /* no room for the bend's way back: it is said when there is */
        int n = 0, last = -1;
        fresh(), g_mode = M_PASS, ADD(0, all), run(0.02);
        IN(0xE0, 0, 127), run(0.05);
        while (q_ctl_out(0, 0xB0, 20, n & 127, 1) && n < 4000) n++;
        C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0);
        nev = 0, run(0.2);
        for (i = 0; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0xE0) last = EV[i].d2 << 7 | EV[i].d1;
        snprintf(d, sizeof d, "%d messages filled the queue; the last bend out %d", n, last);
        ok("the queue of MIDI out full as it is taken out: the bend out there still goes to rest", n > 10 && n < 4000 && last == 8192, d);
        fresh(), g_mode = M_PASS, ADD(0, all), run(0.02);
        IN(0xE0, 0, 96), run(0.05);
        for (n = 0; q_ctl_out(0, 0xB0, 20, n & 127, 1) && n < 4000; n++) ;
        C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 1, 5.0f);
        nev = 0, run(0.2);
        for (i = 0, n = last = -1; i < nev; i++) {
            if (EV[i].st == 0xE0) n = EV[i].d2 << 7 | EV[i].d1;
            if (EV[i].st == 0xE4) last = EV[i].d2 << 7 | EV[i].d1;
        }
        snprintf(d, sizeof d, "channel 1 at %d, channel 5 at %d", n, last);
        ok(".. and moved to another channel meanwhile, the last one goes to rest and the new one is bent", n == 8192 && last == 12288, d);
    }
    {   /* no device from outside: a stretch goes as it did before there were any (the frames are those of beta 28) */
        fresh(), ADD(0, MZ_ARP), run(0.1);
        C(FC_MAP, 0, -1, 5, ML_EXP | XS_BEND << 4, (int)P.t[0].id_mfx[0], 0.5f);
        nev = 0, g_now = 0;
        PAD(0, 60, 100), PAD(0, 64, 100);
        for (i = 0; i < 24; i++) IN(0xE0, (i * 37) & 127, (64 + (i * 29) % 64) & 127), run(0.043);
        for (i = 0, d[0] = 0; i < nev; i++) snprintf(d + strlen(d), sizeof d - strlen(d), "%ld%s%d ", EV[i].at, (EV[i].st & 0xF0) == 0x90 ? "+" : "-", EV[i].d1);
        ok("with none of them in the song, a bend moves an arp's gate at the frames it did", !strcmp(d, "4480+60 15520+64 24384-60 26528+72 29120-64 37568+76 "), d);
    }
    {   /* the same notes at the same frames as the page's engine, where the device is WebAssembly */
        static char want[4000];
        FILE *f = fopen("tests/fixtures/notedelay.txt", "r");
        size_t got = f ? fread(want, 1, sizeof want - 1, f) : 0;
        if (f) fclose(f);
        ok("a bar through it puts out what tests/fixtures/notedelay.txt has, message for message and frame for frame: web/test.mjs holds the page's engine to the same", got > 100 && !strcmp(want, song(r_type_uid("feverdream.notedelay")->kind)), "");
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
static void oldrun(void *st, const float *v, const fd_fxctx *x, float *l, float *r, int n) { (void)st, (void)v, (void)x, (void)l, (void)r, (void)n; }
const fd_fxclass OLDFX = { 0, 16, oldrun, 0 };
