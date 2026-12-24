/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the routes to and from outside the engine (docs/M0-AUDIT.md 31): a track's notes out as MIDI, notes from
 * outside into the tracks that listen, and the sound from outside let into a track. No MIDI port and no sound card:
 * the notes that would go out are taken from the engine's queue as a host takes them, and the input is a wave made
 * here. The notes going out are also how a check here sees which track played a note that came in. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
/* a new project with every track and strip on its session: these checks press Play as the page does and hear the clips, as before the tracks
 * followed their arrangement (the design session's answer 13, docs/M0-AUDIT.md 517) */
#undef w_new
#define w_new() (K(FC_PROJECT_NEW, -1, -1, -1, 0, 0, 0, 0), K(FC_ARR_MODE, -1, -1, -1, 0, 0, 0, 0))
#include "../core/device.h"
#include "../core/view.h"

float *w_in(void);
const uint32_t *w_snow(int s);

static int failed;
static char d[700];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[64];
static int sxlock(int s, int step, int dv, int id, float v)     /* a lock on a strip's step (docs/M0-AUDIT.md 230) */
{
    const fd_cmd q = { FC_SLOCK, 0, 0, -1, -1, (int16_t)dv, -1, s, step, id, v };
    fd_reply rr;
    return fd_cmd_apply(&q, 0, 0, &rr);
}
static int sxset(int dv, int a, float v)        /* a strip's MIX value, by its device number (docs/M0-AUDIT.md 227) */
{
    const fd_cmd q = { FC_PARAM_SET, 0, 0, 0, -1, (int16_t)dv, -1, a, -1, 0, v };
    fd_reply rr;
    return fd_cmd_apply(&q, 0, 0, &rr);
}
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
#define OUT(t, on, ch) C(FC_ROUTE, -1, -1, FD_PORT(t, PT_EV_OUT), PT_MIDI_OUT, on, (float)(ch))
#define KEYS(t, on, ch) C(FC_ROUTE, -1, -1, PT_MIDI_IN, FD_PORT(t, PT_EV_IN), on, (float)(ch))
#define HEAR(t, on, side) C(FC_ROUTE, -1, -1, PT_AUDIO_IN, FD_PORT(t, PT_AU_IN), on, (float)(side))
#define NOTE(chosen, st, pitch, vel) C(FC_MIDI_IN, chosen, -1, st, pitch, vel, 0)

/* what went out as MIDI, each with the frame it fell on since the engine began; and what came out as sound, as it
 * stood before the master's level and ceiling */
typedef struct { long at; int st, d1, d2; } mev;
static mev EV[4000];
static int nev;
#define NOUT (44100 * 12)
static float *PRE, *INL, *INR;
static long nout, g_frame;
static int g_feed;
static double g_mg = 1;
static double unceil(double y)  /* the way out was a curve once; under -1 dB it is the mix as it is now (docs/DEVICES-PLAN.md 7.5) */
{
    return y;
}
static void take(void)
{
    fd_mev e[64];
    int n, i;
    while ((n = q_midi_out_take(e, 64)) > 0)
        for (i = 0; i < n && nev < 4000; i++)
            EV[nev].at = g_frame + e[i].frame, EV[nev].st = e[i].st, EV[nev].d1 = e[i].d1, EV[nev].d2 = e[i].d2, nev++;
}
static void run(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks; i++) {
        const float *o;
        if (g_feed) {
            float *in = w_in();
            for (k = 0; k < 128; k++) {
                in[k] = 0.3f * (float)sin((double)(g_frame + k) / 9.0), in[128 + k] = 0.2f * (float)sin((double)(g_frame + k) / 23.0);
                if (nout + k < NOUT)
                    INL[nout + k] = in[k], INR[nout + k] = in[128 + k];
            }
        }
        take();                                         /* what a command put in the queue before this block falls on its first frame */
        o = w_render(128);
        for (k = 0; k < 128 && nout < NOUT; k++)
            PRE[nout++] = (float)((unceil(o[k]) + unceil(o[128 + k])) * 0.5 / g_mg);
        take();
        g_frame += 128;
    }
}
static void fresh(void)
{
    int s, t;
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    g_mg = (double)(P.master * 1.25f) * (double)(P.master * 1.25f);
    for (t = 1; t < 6; t++) {
        C(FC_TRACK_TYPE, t, -1, TY_SYNTH, 0, 0, 0);
        w_set(t, DV_MIX, MX_S1, 0), w_set(t, DV_MIX, MX_S2, 0);
    }
    C(FC_TRACK_TYPE, 7, -1, TY_AUDIO, 0, 0, 0);
    for (s = 0; s < 16; s += 4)
        w_toggle(1, 0, s, 40 + s);
    nev = 0, nout = 0, g_frame = 0, g_feed = 0;
    take(), nev = 0;
}
static int count(int st, int from) { int i, n = 0; for (i = from; i < nev; i++) n += EV[i].st == st; return n; }


/* ---- DRY/WET (docs/mockups/move-screen 35; docs/M0-AUDIT.md 233): one effect alone, on a stretch of sound */
#define DWN 22050
static float DIL[DWN], DIR[DWN];
static void dw_input(void)
{
    uint32_t z = 12345;
    int i;
    for (i = 0; i < DWN; i++) {
        z = z * 1664525u + 1013904223u;
        DIL[i] = 0.3f * (float)sin(i / 9.0) + 0.1f * ((float)(z >> 9) / 8388608.0f - 1);
        DIR[i] = 0.2f * (float)sin(i / 23.0) + (i % 4410 < 200 ? 0.4f : 0);
    }
}
static void dw_run(int kind, const float *v, const int16_t *blob, int wet_only, float *ol, float *or_)
{
    static unsigned char st[1 << 23];
    const fd_fxclass *k = fx_class(kind);
    const fd_fxctx x = { FD_SR, 120, 0, wet_only, blob, 0 };
    int i;
    memset(st, 0, k->state_size < sizeof st ? k->state_size : sizeof st);
    memcpy(ol, DIL, sizeof DIL), memcpy(or_, DIR, sizeof DIR);
    for (i = 0; i < DWN; i += 128)
        k->process(st, v, &x, ol + i, or_ + i, DWN - i < 128 ? DWN - i : 128);
}
static int dw_wetlabel(const fd_param *q) { return q->kind == K_CONT && (!strcmp(q->label, "MIX") || !strcmp(q->label, "WET") || !strcmp(q->label, "DRY/WET")); }
/* return A's first place holding `kind` (or, classic >= 0, its own delay, reverb or chorus) with its MIX at m and the
 * return's level at lv, as a project from before had it; brought over; what it gave and gives, the most apart, over
 * the most it gave */
static double dw_return(int classic, int kind, float m, float lv, char *why, size_t wn)
{
    static float ol[DWN], or_[DWN], nl[DWN], nr[DWN];
    static int16_t ob[FD_MBLOB];
    float row[FD_INSP];
    double most = 0, pk = 0, go, gn;
    int i, ok_kind;
    w_new();
    P.rnone = 0, P.xoff = 0, memset(P.xk, 0, sizeof P.xk);
    memset(row, 0, sizeof row);
    if (classic >= 0) {
        static const int LVL[3] = { FX_DL_LEVEL, FX_RV_LEVEL, FX_CH_LEVEL }, BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE };
        P.ret_ins[0] = 0, P.ret[0] = (uint8_t)classic, P.ret[1] = (uint8_t)((classic + 1) % 3), P.ret_ins[1] = 0;
        P.fx[LVL[classic]] = m;
        memcpy(row, P.fx + BASE[classic], sizeof(float) * (classic == 2 ? 3 : 5));
        if (classic == 2)
            row[3] = P.fx[FX_CH_VOICE], row[4] = P.fx[FX_CH_FDBK], row[5] = P.fx[FX_CH_TONE], row[6] = P.fx[FX_CH_WIDTH];
        else if (classic == 1)
            m_reverb_old(row);                          /* (a return's own REVERB is the one from before the rooms: 780) */
        kind = classic == 0 ? IN_DELAY : classic == 1 ? IN_REVERB : IN_CHORUS;
        memset(ob, 0, sizeof ob);
    } else {
        const fd_dev *dd = dev_insert(kind);
        P.ret_ins[0] = (uint8_t)kind;
        memset(P.retp[0], 0, sizeof P.retp[0]);
        dev_defaults(dd, P.retp[0], FD_INSP);
        for (i = 0; i < dd->npar; i++)
            if (dd->par[i].id < FD_INSP && dw_wetlabel(&dd->par[i]))
                P.retp[0][dd->par[i].id] = m;
        memcpy(row, P.retp[0], sizeof row);
        memset(ob, 0, sizeof ob), x_blob_init(kind, ob);
        memcpy(P.xblob[0][0], ob, sizeof ob);
    }
    P.rlv[0] = lv;
    dw_run(kind, row, ob, 1, ol, or_);                  /* as it was: only what it made, its MIX (or RETURN) how loud */
    go = (lv * 1.25) * (lv * 1.25);
    m_dw_convert(&P);
    ok_kind = P.ret_ins[0] == kind;
    dw_run(P.ret_ins[0], P.retp[0], P.xblob[0][0], 0, nl, nr);     /* as it is: a track's, its level carried */
    gn = (P.rlv[0] * 1.25) * (P.rlv[0] * 1.25);
    for (i = 0; i < DWN; i++) {
        const double a = fabs(ol[i] * go - nl[i] * gn), b = fabs(or_[i] * go - nr[i] * gn);
        most = a > most ? a : most, most = b > most ? b : most;
        pk = fabs(ol[i] * go) > pk ? fabs(ol[i] * go) : pk;
    }
    snprintf(why, wn, "%s at %.0f%%, level %.2f -> %.2f: %.2g of %.2g", FD_INSERT_NAME[kind], m * 100, lv, P.rlv[0], most, pk);
    return !ok_kind ? 1e9 : pk > 0 ? most / pk : most;
}
int main(void)
{
    PRE = malloc(sizeof(float) * NOUT), INL = calloc(NOUT, sizeof(float)), INR = calloc(NOUT, sizeof(float));

    /* ---- a track's notes out as MIDI */
    {
        long at0, worst = 0;
        int i, k, ons, offs, paired = 1, inblock = 1, a;
        fresh();
        OUT(1, 1, 3);
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
        at0 = g_frame;
        run(4.0);                                       /* two bars: eight notes, a quarter note apart */
        ons = count(0x92, 0), offs = count(0x82, 0);
        for (i = 0, k = 0; i < nev; i++)
            if (EV[i].st == 0x92) {
                const long want = at0 + (long)(k * 22050.0), e = labs(EV[i].at - want);
                int j, found = 0;
                worst = e > worst ? e : worst;
                paired &= EV[i].d1 == 40 + (k % 4) * 4 && EV[i].d2 == 100;
                for (j = i + 1; j < nev && !found; j++)
                    found = EV[j].st == 0x82 && EV[j].d1 == EV[i].d1 && EV[j].at > EV[i].at;
                paired &= found || k == ons - 1;
                k++;
            }
        for (i = 0; i < nev; i++)
            inblock &= (EV[i].at % 128) % 32 == 0;      /* the engine looks at its clock every 32 frames: a note falls on one of those */
        snprintf(d, sizeof d, "%d notes began and %d ended on channel 3 in two bars; each at its pitch and velocity, and ended after it began: %s; the furthest from its quarter note %ld frames; nothing on another channel: %s",
                 ons, offs, paired ? "yes" : "NO", worst, nev == ons + offs ? "yes" : "NO");
        ok("a track's notes go out as MIDI on its channel, each where the clock puts it", ons == 8 && offs >= 7 && paired && worst <= 32 && inblock && nev == ons + offs, d);
        a = nev;
        w_play(0);
        run(0.05);
        snprintf(d, sizeof d, "on stopping: %d more notes ended, and the message that ends every note on channel 3 was sent %d time(s)", count(0x82, a), count(0xB2, a));
        ok("stopped, every note out there is ended", count(0x82, 0) == 8 && count(0xB2, a) >= 1 && EV[nev - 1].st == 0xB2 && EV[nev - 1].d1 == 123, d);
        a = nev;
        C(FC_TRACK_MUTE, 1, -1, 1, 0, 0, 0);
        w_play(1);
        run(2.0);
        i = count(0x92, a);
        C(FC_TRACK_MUTE, 1, -1, 0, 0, 0, 0);
        C(FC_DEVICE_POWER, 1, -1, 1, 0, 0, 0);          /* its instrument off: a track that only sends */
        a = nev, nout = 0;
        run(2.0);
        {
            float pk = 0;
            long q;
            for (q = 4000; q < nout; q++)
                pk = fabsf(PRE[q]) > pk ? fabsf(PRE[q]) : pk;
            snprintf(d, sizeof d, "muted: %d notes out in a bar; unmuted with its instrument switched off: %d out, and the engine's own sound at %.5f", i, count(0x92, a), pk);
            ok("a muted track sends nothing; one with its instrument off sends its notes and makes no sound", i == 0 && count(0x92, a) == 4 && pk < 1e-4f, d);
        }
        C(FC_DEVICE_POWER, 1, -1, 1, 1, 0, 0);
        a = nev;
        OUT(1, 1, 11);                                  /* moved to another channel while it plays */
        run(1.0);
        snprintf(d, sizeof d, "moved to channel 11 while playing: channel 3 was told to end its notes (%d), and %d notes began on 11, %d on 3", count(0xB2, a), count(0x9A, a), count(0x92, a));
        ok("moved to another channel, the old one is ended and the new one plays", count(0xB2, a) >= 1 && count(0x9A, a) >= 1 && count(0x92, a) == 0, d);
        a = nev;
        OUT(1, 0, 0);
        run(1.0);
        snprintf(d, sizeof d, "%d notes out in the next second", count(0x9A, a) + count(0x92, a));
        ok("and taken away, nothing more goes out", count(0x9A, a) + count(0x92, a) == 0 && P.t[1].mo == 0, d);
    }

    /* ---- notes from outside, to the tracks that listen: each track sends on its own channel, to show who played */
    {
        int a, r1, r2, r3, r4, r5, v0, v1;
        fresh();
        OUT(2, 1, 5), OUT(4, 1, 9), OUT(5, 1, 13);
        take(), nev = 0;
        v0 = d_voices();
        NOTE(2, 0x90, 60, 99);
        run(0.05);
        v1 = d_voices();
        r1 = count(0x94, 0) == 1 && count(0x98, 0) == 0 && EV[0].d1 == 60 && EV[0].d2 == 99;
        NOTE(2, 0x80, 60, 0);
        run(0.02);
        snprintf(d, sizeof d, "a note for the chosen track 3: it sounds there (voices %d then %d) and goes on out of that track's channel 5; ended: %d", v0, v1, count(0x84, 0));
        ok("a note from outside plays the chosen track, and goes on where that track's notes go", r1 && v1 > v0 && count(0x84, 0) == 1, d);
        KEYS(4, 1, 7);                                  /* track 5 hears channel 7, always: its monitor IN (as Live's) */
        C(FC_AUDIO_FROM, 4, -1, -1, MON_IN, 0, 0);
        a = nev;
        NOTE(2, 0x96, 62, 80);                          /* channel 7, the chosen track being 3: both play it */
        run(0.02);
        r2 = count(0x94, a) == 1 && count(0x98, a) == 1;
        NOTE(2, 0x86, 62, 0);
        a = nev;
        NOTE(2, 0x90, 64, 80);                          /* channel 1: only the chosen track */
        run(0.02);
        r3 = count(0x94, a) == 1 && count(0x98, a) == 0;
        NOTE(2, 0x80, 64, 0);
        a = nev;
        NOTE(-1, 0x96, 65, 80);                         /* nothing chosen: only the listener */
        run(0.02);
        r4 = count(0x94, a) == 0 && count(0x98, a) == 1;
        NOTE(-1, 0x86, 65, 0);
        KEYS(5, 1, 0);                                  /* track 6 hears every channel, always */
        C(FC_AUDIO_FROM, 5, -1, -1, MON_IN, 0, 0);
        a = nev;
        NOTE(-1, 0x93, 67, 80);
        run(0.02);
        r5 = count(0x9C, a) == 1 && count(0x98, a) == 0 && count(0x94, a) == 0 && P.t[5].mi == 0 && P.t[5].mon == MON_IN && P.t[4].mi == 7;
        NOTE(-1, 0x83, 67, 0);
        snprintf(d, sizeof d, "channel 7 with track 3 chosen: the chosen and the listener %s; channel 1: the chosen alone %s; channel 7, nothing chosen: the listener alone %s; channel 4 to one that listens to all: it alone %s",
                 r2 ? "yes" : "NO", r3 ? "yes" : "NO", r4 ? "yes" : "NO", r5 ? "yes" : "NO");
        ok("a track that listens for a channel plays it whether chosen or not, and one that listens for all plays all", r2 && r3 && r4 && r5, d);
        KEYS(4, 0, 0), KEYS(5, 0, 0);                   /* taken away: every channel again, heard only while chosen (monitor AUTO) */
        C(FC_AUDIO_FROM, 4, -1, -1, MON_AUTO, 0, 0), C(FC_AUDIO_FROM, 5, -1, -1, MON_AUTO, 0, 0);
        a = nev;
        NOTE(-1, 0x96, 65, 80);
        run(0.02);
        v0 = d_voices();
        NOTE(7, 0x90, 60, 100);                         /* the audio track chosen: it has no notes to play */
        run(0.02);
        snprintf(d, sizeof d, "its route taken away, channel 7 plays nothing more of track 5 (%d out); the audio track chosen: voices %d then %d", count(0x98, a), v0, d_voices());
        ok("taken away, a track listens only while it is chosen; an audio track plays no notes", count(0x98, a) == 0 && count(0x9C, a) == 0 && P.t[4].mi == 0 && d_voices() == v0, d);
    }

    /* ---- the sound from outside, let into a track */
    {
        static const char *const SIDE[] = { "both sides", "the left as both", "the right as both" };
        const int T = 3;
        int side;
        float g;
        for (side = 0; side < 3; side++) {
            long i;
            double num = 0, den = 0, worst = 0;
            fresh();
            g_feed = 1;
            g = (P.t[T].level * 1.25f) * (P.t[T].level * 1.25f);
            run(1.5), nout = 0;                         /* the notes written into the clip were sounded as they were entered: let them ring out */
            run(0.1);
            {
                float pk = 0;
                for (i = 0; i < nout; i++)
                    pk = fabsf(PRE[i]) > pk ? fabsf(PRE[i]) : pk;
                if (side == 0) {
                    snprintf(d, sizeof d, "loudest %.6f while the input runs and no track hears it", pk);
                    ok("the input is heard nowhere until a track is told to hear it", pk < 1e-6f, d);
                }
            }
            HEAR(T, 1, side);
            nout = 0;
            run(0.3);
            for (i = 2000; i < nout; i++) {
                const long j = i - FD_OUT_LATE;         /* (the way out is FD_OUT_LATE frames behind the way in) */
                const double want = side == 0 ? ((double)INL[j] + INR[j]) * 0.5 : side == 1 ? INL[j] : INR[j], e = fabs((double)PRE[i] - want * g);
                num += (double)PRE[i] * want, den += want * want, worst = e > worst ? e : worst;
            }
            snprintf(d, sizeof d, "%s: what comes out is %.4f of the input (the track's fader is %.4f); the furthest frame %.2g off", SIDE[side], den > 0 ? num / den : 0, g, worst);
            ok(side == 0 ? "let into a track it comes out through that track, at its fader" : side == 1 ? "its left side alone, as both" : "its right side alone, as both",
               den > 0 && fabs(num / den - g) < 0.002 && worst < 0.002 && P.t[T].ain == side + 1, d);
        }
        {
            float a, b, c2;
            long i;
            C(FC_TRACK_MUTE, T, -1, 1, 0, 0, 0);
            run(0.1), nout = 0, run(0.1);
            for (a = 0, i = 0; i < nout; i++) a = fabsf(PRE[i]) > a ? fabsf(PRE[i]) : a;
            C(FC_TRACK_MUTE, T, -1, 0, 0, 0, 0);
            w_insadd(T, -1, IN_DRIVE), w_set(T, DV_INS1, 5, 0);     /* (AUTO off: the drive as loud as it makes it, to tell it worked) */
            run(0.1), nout = 0, run(0.1);
            for (b = 0, i = 0; i < nout; i++) b = fabsf(PRE[i]) > b ? fabsf(PRE[i]) : b;
            HEAR(T, 0, 0);
            run(0.1), nout = 0, run(0.1);
            for (c2 = 0, i = 0; i < nout; i++) c2 = fabsf(PRE[i]) > c2 ? fabsf(PRE[i]) : c2;
            snprintf(d, sizeof d, "the track muted: %.6f; unmuted with a drive on it: %.4f (the input alone would reach %.4f); the route taken away: %.6f", a, b, 0.2 * 0.81, c2);
            ok("a muted track lets none of it out, the track's effects work on it, and taken away it is gone", a < 1e-5f && b > 0.05f && fabsf(b - 0.162f) > 0.01f && c2 < 1e-5f && P.t[T].ain == 0, d);
        }
    }

    /* ---- what is refused, and the project file */
    {
        char w1[64], w2[64], w3[64], w4[64];
        static fd_project back;
        size_t n, n0;
        char *text, *bare;
        int r1, r2, r3, r4, same;
        fresh();
        bare = st_to_text(&P, &n0);
        r1 = OUT(7, 1, 1), snprintf(w1, sizeof w1, "%s", g_why);
        r2 = KEYS(7, 1, 1), snprintf(w2, sizeof w2, "%s", g_why);
        r3 = C(FC_ROUTE, -1, -1, PT_AUDIO_IN, FD_PORT(2, PT_EV_IN), 1, 0), snprintf(w3, sizeof w3, "%s", g_why);
        r4 = C(FC_ROUTE, -1, -1, FD_PORT(2, PT_AU_OUT), PT_MIDI_OUT, 1, 1), snprintf(w4, sizeof w4, "%s", g_why);
        snprintf(d, sizeof d, "%s / %s / %s / %s", w1, w2, w3, w4);
        ok("what cannot be routed is refused in words", r1 == -1000 && r2 == -1000 && r3 == -1000 && r4 == -1000, d);
        text = st_to_text(&P, &n);
        same = n == n0 && !memcmp(text, bare, n) && !strstr(text, "\"mo\"");
        free(text);
        OUT(2, 1, 6), KEYS(4, 1, 9), HEAR(7, 1, 2);
        text = st_to_text(&P, &n);
        st_from_text(&back, text, n);
        snprintf(d, sizeof d, "with none, the file is the same %zu bytes as before and names none; with three, track 3 says %s; read back: out on %d, track 5 hears channel %d, the audio track hears side %d",
                 n0, strstr(text, "\"mo\":6") ? "\"mo\":6" : "nothing", back.t[2].mo, back.t[4].mi, back.t[7].ain);
        ok("the routes are the project's: saved where there are any, and read back", same && strstr(text, "\"mo\":6,\"mi\":0,\"ain\":0") && back.t[2].mo == 6 && back.t[4].mi == 9 && back.t[7].ain == 3 && back.t[1].mo == 0, d);
        C(FC_TRACK_TYPE, 2, -1, TY_AUDIO, 0, 0, 0);
        snprintf(d, sizeof d, "made an audio track, track 3 sends on %d and listens for %d", P.t[2].mo, P.t[2].mi);
        ok("a track made an audio track lets go of its notes' routes", P.t[2].mo == 0 && P.t[2].mi == 0, d);
        free(text), free(bare);
    }

    /* ---- a return holds any kind of effect a track's chain can (core.h, ret_ins). A synth plays four notes a bar
     * with its send to return A up; what comes out is kept whole and laid against what comes out with nothing sent */
    {
        static float DRY[44100 * 2], WET[44100 * 2];
        const long N = 689 * 128;                       /* two seconds, in whole blocks */
        double e_dry = 0, e_drive = 0, e_verb = 0, e_tail = 0, e_tail_dry = 0, dmax, d0, dlev, dchg, dboth;
        long i;
        int base, st_drive, st_verb, st_both, st_back, wait_any = 0, k, r1;
        uint32_t id;
#define RET_PLAY(setup) do { fresh(); setup; C(FC_LAUNCH, 1, 0, 0, 0, 0, 0); w_play(1); run(2.0); } while (0)
#define RET_DIFF(out) do { for (out = 0, i = 0; i < N; i++) out = fabs((double)PRE[i] - (double)DRY[i]) > out ? fabs((double)PRE[i] - (double)DRY[i]) : out; } while (0)
        RET_PLAY((void)0);                              /* nothing sent: the sound itself */
        base = x_states();
        memcpy(DRY, PRE, sizeof(float) * (size_t)N);
        for (i = 0; i < N; i++) e_dry += (double)DRY[i] * DRY[i];
        w_play(0), C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0), run(0.5), nout = 0, run(1.0);
        for (i = 0; i < nout; i++) e_tail_dry += (double)PRE[i] * PRE[i];

        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), r1 = C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0)));     /* the engine's own DRIVE on return A */
        st_drive = x_states(), wait_any |= x_waiting();
        memcpy(WET, PRE, sizeof(float) * (size_t)N);
        for (i = 0; i < N; i++) e_drive += (double)PRE[i] * PRE[i];
        RET_DIFF(dmax);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0)));              /* .. and with nothing sent to it */
        RET_DIFF(d0);
        snprintf(d, sizeof d, "two seconds: energy %.3f with nothing sent, %.3f with DRIVE on return A and the send up (the furthest frame %.4f apart); DRIVE there and nothing sent: %.2g apart", e_dry, e_drive, dmax, d0);
        ok("an effect of a chain's kind on a return is fed by the sends and added to the mix; with nothing sent it adds nothing", r1 != -1000 && e_dry > 1 && dmax > 0.01 && e_drive > e_dry * 1.05 && d0 < 1e-6 && st_drive == base, d);

        /* its values, by the device's id: LEVEL at nothing and the return adds nothing; DRIVE turned and it sounds another way */
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0), id = P.id_fx[0],
                  K(FC_PARAM_SET, 0, -1, -1, 3, -1, (int)id, 0)));
        RET_DIFF(dlev);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0), id = P.id_fx[0],
                  K(FC_PARAM_SET, 0, -1, -1, 0, -1, (int)id, 1.0f)));
        for (dchg = 0, i = 0; i < N; i++) dchg = fabs((double)PRE[i] - (double)WET[i]) > dchg ? fabs((double)PRE[i] - (double)WET[i]) : dchg;
        snprintf(d, sizeof d, "its LEVEL set to nothing by its id: %.2g from the sound with nothing sent; its DRIVE set to full: %.4f from what it was", dlev, dchg);
        ok("a value set by the device's id changes what the return adds", dlev < 1e-6 && dchg > 0.005, d);

        /* Elasticat's reverb: it rings on after the notes, which the sound itself does not */
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0), sxset(DV_SMIX0, 0, 0.8f)));     /* (the return at unity: a new project's stand at 64 since part 35, 233) */
        st_verb = x_states(), wait_any |= x_waiting();
        for (i = 0; i < N; i++) e_verb += (double)PRE[i] * PRE[i];
        RET_DIFF(dmax);
        w_play(0), C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0), run(0.5), nout = 0, run(1.0);
        for (i = 0; i < nout; i++) e_tail += (double)PRE[i] * PRE[i];
        snprintf(d, sizeof d, "CAT VERB on return A: energy %.3f against %.3f, the furthest frame %.4f apart; from half a second after the stop, a second holds %.5f of it, and %.2g with nothing sent", e_verb, e_dry, dmax, e_tail, e_tail_dry);
        ok("one of Elasticat's on a return: a reverb that rings on after the notes", dmax > 0.005 && e_tail > 1e-4 && e_tail > e_tail_dry * 50 && st_verb == base, d);

        /* both returns the same kind: each its own device with its own memory */
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0), C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_ECF + 1, 0, 0)));
        memcpy(WET, PRE, sizeof(float) * (size_t)N);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), w_set(1, DV_MIX, MX_S2, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0), C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_ECF + 1, 0, 0)));
        st_both = x_states(), wait_any |= x_waiting();
        for (dboth = 0, i = 0; i < N; i++) dboth = fabs((double)PRE[i] - (double)WET[i]) > dboth ? fabs((double)PRE[i] - (double)WET[i]) : dboth;
        snprintf(d, sizeof d, "CAT VERB on both, ids %u and %u: %d effects hold state (%d with the delay and the reverb); sending to return B as well moves the furthest frame %.4f", (unsigned)P.id_fx[0], (unsigned)P.id_fx[1], st_both, base, dboth);
        ok("both returns hold the same kind, and each works on its own bus", st_both == base && P.id_fx[0] != P.id_fx[1] && dboth > 0.005, d);

        /* put in and taken out three hundred times: every state is given back, and the last one in still works */
        fresh();
        w_set(1, DV_MIX, MX_S1, 0.8f);
        for (k = 0; k < 300; k++) {
            static const int WHAT[6] = { FD_RET_INS + IN_DRIVE, FD_RET_INS + IN_ECF + 1, 2, FD_RET_INS + IN_LOFI, FD_RET_INS + IN_ECF + 6, 0 };
            C(FC_RETURN_SET, -1, -1, k & 1, WHAT[k % 6], 0, 0);
            if (k % 7 == 0)
                run(0.01);
        }
        C(FC_RETURN_SET, -1, -1, 0, 0, 0, 0), C(FC_RETURN_SET, -1, -1, 1, 1, 0, 0);
        run(0.05);
        st_back = x_states(), wait_any |= x_waiting();
        C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0);
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), nout = 0, run(1.0);
        for (dmax = 0, i = 0; i < nout && i < N; i++) dmax = fabs((double)PRE[i]) > dmax ? fabs((double)PRE[i]) : dmax;
        for (e_drive = 0, i = 0; i < nout; i++) e_drive += (double)PRE[i] * PRE[i];
        snprintf(d, sizeof d, "after 300 changes and the delay and the reverb back: %d effects hold state (%d at the start), %s waits; DRIVE put on return A then: %d, and a second of it holds energy %.3f", st_back, base, wait_any || x_waiting() ? "something" : "nothing", x_states(), e_drive);
        ok("three hundred effects put on the returns and taken off leave nothing behind", st_back == base && !wait_any && !x_waiting() && x_states() == base && e_drive > e_dry * 0.3, d);
    }

    /* ---- the returns and the master as strips (docs/mockups/move-screen 34; docs/M0-AUDIT.md 227): four places each, a
     * return's level, pan and mute. A synth plays with its send to return A up, the delay there as in a new project */
    {
        static float RA[44100 * 2], RA2[44100 * 2], DRY[44100 * 2];
        const long N = 689 * 128;
        double dm, dl, doff, dmute, dlv0, dmast, dback;
        long i;
        int base, k, nA, add1, add4, add5, ok_file = 0, kept;
#define SX(op, s, b, dd, v) C(FC_STRIP_FX, -1, -1, s, b, dd, v)
#define SXSET(dv, a, v) sxset(dv, a, v)
#define SX_DIFF(A, out) do { for (out = 0, i = 0; i < N; i++) out = fabs((double)PRE[i] - (double)(A)[i]) > out ? fabs((double)PRE[i] - (double)(A)[i]) : out; } while (0)
        RET_PLAY((void)0);                              /* nothing sent: the sound itself */
        memcpy(DRY, PRE, sizeof(float) * (size_t)N);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f)));      /* return A: the delay alone, at unity */
        base = x_states();
        memcpy(RA, PRE, sizeof(float) * (size_t)N);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SXSET(DV_SMIX0, 0, 0.64f), SXSET(DV_SMIX0, 1, 0.5f)));     /* (set to where a new project's stand: 64 since part 35, 233) */
        SX_DIFF(RA, dl);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), add1 = SX(0, 0, 0, IN_LOFI, 0)));     /* LO-FI after it, in its second place */
        memcpy(RA2, PRE, sizeof(float) * (size_t)N), nA = m_sx_n(&P, 0);
        SX_DIFF(RA, dm);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SX(0, 0, 0, IN_LOFI, 0), SX(0, 0, 3, 1, 0)));      /* .. switched off */
        SX_DIFF(RA, doff);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SX(0, 0, 4, 0, 1)));                   /* return A muted */
        SX_DIFF(DRY, dmute);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SXSET(DV_SMIX0, 0, 0)));              /* its level at nothing */
        SX_DIFF(DRY, dlv0);
        snprintf(d, sizeof d, "return A's level and pan set to where they stand: %.2g from before; LO-FI in its second place: %d effects, %.3f apart; switched off: %.2g; muted: %.2g from nothing sent; level at nothing: %.2g",
                 dl, nA, dm, doff, dmute, dlv0);
        ok("a return's second place is fed by its first; its level, pan and mute are its own", add1 == 1 && nA == 2 && dl < 1e-6 && dm > 0.005 && doff < 1e-6 && dmute < 1e-6 && dlv0 < 1e-6, d);
        {   /* its first place switched off passes what it is given, as a track's effect switched off and its other places do (review 2) */
            static float OFF1[44100 * 2];
            double d1, d2;
            RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SX(0, 0, 3, 0, 1)));              /* DELAY, its first, off: the send itself comes back */
            memcpy(OFF1, PRE, sizeof(float) * (size_t)N);
            SX_DIFF(DRY, d1);
            RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), SX(0, 0, 3, 0, 1), SX(0, 0, 0, IN_LOFI, 0)));     /* .. and LO-FI after it works on that */
            SX_DIFF(OFF1, d2);
            snprintf(d, sizeof d, "first place off: %.3f from nothing sent; LO-FI after it: %.3f from that", d1, d2);
            ok("a return's first place switched off passes the send on, as its other places do", d1 > 0.005 && d2 > 0.005, d);
        }
        RET_PLAY((C(FC_RETURN_SET, -1, -1, 0, 0, 0, 0), SX(0, 2, 0, IN_DRIVE, 0)));    /* DRIVE on the master, nothing sent */
        SX_DIFF(DRY, dmast);
        RET_PLAY((SX(0, 2, 0, IN_DRIVE, 0), SX(0, 2, 1, 0, 0)));                        /* .. and taken out */
        SX_DIFF(DRY, dback);
        add4 = 0;
        fresh();
        for (k = 0; k < 4; k++) add4 += SX(0, 2, 0, IN_DRIVE + k, 0) >= 0;
        add5 = SX(0, 2, 0, IN_DRIVE, 0);
        snprintf(d, sizeof d, "DRIVE on the master: %.3f from the sound itself; taken out: %.2g; four put in: %d, a fifth: %s", dmast, dback, add4, add5 == -1000 ? g_why : "taken");
        ok("the master's four places work on the whole mix, and a fifth is refused", dmast > 0.005 && dback < 1e-6 && add4 == 4 && add5 == -1000, d);
        {   /* kept in the file and read back; a project that uses none of it writes the same file as before */
            static fd_project back;
            char *text, *bare;
            size_t tn, n0;
            fresh();
            bare = st_to_text(&P, &n0);
            SX(0, 0, 0, IN_LOFI, 0), SX(0, 0, 0, IN_CHORUS, 0), SX(0, 2, 0, IN_COMP, 0), SX(0, 0, 3, 2, 0), SX(0, 1, 4, 0, 1);
            SXSET(DV_SMIX0 + 1, 1, 0.25f);
            SX(0, 0, 2, 0, 2);                         /* the delay moved to the third place: LO-FI, CHORUS, DELAY */
            text = st_to_text(&P, &tn);
            ok_file = st_from_text(&back, text, tn) && m_sx_n(&back, 0) == 3 && m_sx_kind(&back, 0, 0) == IN_LOFI && m_sx_kind(&back, 0, 2) == IN_DELAY
                && m_sx_kind(&back, 2, 0) == IN_COMP && m_sx_off(&back, 0, 1) && (back.rmute & 2) && fabsf(back.rpn[1] - 0.25f) < 1e-3f && back.xid[0][1] == P.xid[0][1]
                && !strstr(bare, "sfx");     /* (a new project's returns stand at 64 since part 35: its file names their levels, 233) */
            snprintf(d, sizeof d, "return A read back: %d places, first %d, third %d; the master's first %d; B muted %d, its pan %.2f; a new project's file names no strip place: %s",
                     m_sx_n(&back, 0), m_sx_kind(&back, 0, 0), m_sx_kind(&back, 0, 2), m_sx_kind(&back, 2, 0), back.rmute >> 1 & 1, (double)back.rpn[1], !strstr(bare, "sfx") ? "yes" : "no");
            ok("the strips' places, their order, a place switched off, a mute and a pan are kept in the file", ok_file, d);
            free(text), free(bare);
        }
        fresh();                                        /* put in and taken out two hundred times: every state is given back */
        for (k = 0; k < 200; k++) {
            SX(0, k % 3, 0, IN_DRIVE + k % 5, 0);
            if (k % 3 == 2)
                SX(0, k % 3, 1, 0, 0);
            if (k % 5 == 0)
                run(0.01);
            if (k % 9 == 0)
                while (m_sx_n(&P, 0) > 1) SX(0, 0, 1, 1, 0);
        }
        for (k = 0; k < 3; k++)
            while (m_sx_n(&P, k) > (k < 2)) SX(0, k, 1, m_sx_n(&P, k) - 1, 0);
        run(0.05);
        kept = x_states();
        snprintf(d, sizeof d, "after 200 changes and the strips emptied but the returns' first places: %d effects hold state (%d at the start)", kept, base);
        ok("effects put on the strips and taken off leave nothing behind", kept == base && !x_waiting(), d);
    }

    /* ---- the strips' clips of locks (docs/mockups/move-screen 34 E; docs/M0-AUDIT.md 230): return A's clip locks its level
     * to nothing on every step, and is launched; then a scene launches it with the tracks' */
    {
        static float RA[44100 * 2], DRY[44100 * 2];
        const long N = 689 * 128;
        double dl, dsc, dnone;
        long i;
        int st, st2, lk, k, ok_file, ok_undo;
#define SC(op, s, dd, v) C(FC_SCLIP, -1, -1, s, op, dd, v)
        RET_PLAY((void)0);
        memcpy(DRY, PRE, sizeof(float) * (size_t)N);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f)));
        memcpy(RA, PRE, sizeof(float) * (size_t)N);
        fresh();
        w_set(1, DV_MIX, MX_S1, 0.8f);
        lk = 0;
        for (k = 0; k < 16; k++)
            lk += sxlock(0, k, DV_SMIX0, 0, 0) == 1;
        SC(0, 0, 0, 0);                                 /* launched: it begins with Play */
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), run(2.0);
        SX_DIFF(DRY, dl);
        st = Q.sx[0].clip;
        w_play(0), run(0.2);
        fresh();                                        /* the same clip in scene 3: the scene launches it */
        w_set(1, DV_MIX, MX_S1, 0.8f);
        C(FC_SCLIP, -1, -1, 0, 2, 2, 0);
        for (k = 0; k < 16; k++)
            sxlock(0, k, DV_SMIX0, 0, 0);
        C(FC_SCLIP, -1, -1, 0, 2, 0, 0);
        w_play(1), C(FC_SCENE, -1, -1, 2, 0, 0, 0);
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), run(4.5);
        {
            double e = 0;
            for (i = nout - N; i < nout; i++) e += fabs((double)PRE[i] - (double)DRY[i - (nout - N)]);
            dsc = e;
        }
        st2 = Q.sx[0].clip;
        w_play(0), run(0.2);
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_SCLIP, -1, -1, 0, 1, 0, 0)));      /* nothing launched: as before */
        SX_DIFF(RA, dnone);
        snprintf(d, sizeof d, "16 locks of its level at nothing: %d taken; launched and played: %.2g from the sound with nothing sent, clip %d playing; a scene: the row's clip %d (%.2g off the dry sound over its last two seconds); no clip: %.2g from before",
                 lk, dl, st, st2, dsc, dnone);
        ok("a return's clip of locks plays with the tracks: launched, or by a scene, its locks hold its level", lk == 16 && dl < 1e-6 && st == 0 && st2 == 2 && dnone < 1e-6, d);
        {   /* kept in the file, and a step of undo */
            static fd_project back;
            char *text;
            size_t tn;
            fresh();
            sxlock(2, 4, DV_SMIX0 + 2, 1, 0.5f);
            text = st_to_text(&P, &tn);
            ok_file = st_from_text(&back, text, tn) && back.sclip[2][0].nl == 1 && back.sclip[2][0].l[0].step == 4 && back.sclip[2][0].l[0].inst == SX_MIX_INST(2);
            free(text);
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            ok_undo = P.sclip[2][0].nl == 0;
            C(FC_UNDO, -1, -1, 1, 0, 0, 0);
            ok_undo &= P.sclip[2][0].nl == 1;
            ok("a strip's clip is kept in the file, and its lock is a step of undo", ok_file && ok_undo, ok_file ? (ok_undo ? "kept and undone" : "not undone") : "not kept");
        }
    }

    /* ---- DRY/WET, a return's first place brought over, every kind (docs/M0-AUDIT.md 233) */
    {
        char why[200], worst[200] = "", bad[700] = "";
        double w, top = 0;
        int k, c, nb = 0;
        const float MS[3] = { 0.3f, 0.6f, 1.0f };
        dw_input();
        for (c = 0; c < 3; c++)
            for (k = 0; k < 3; k++) {
                w = dw_return(c, 0, MS[k], 0.7f, why, sizeof why);
                if (w > top) top = w, snprintf(worst, sizeof worst, "own %s", why);
                if (w > 1e-4 && nb++ < 4) snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "own %s; ", why);
            }
        for (k = 1; k < IN_N; k++)
            for (c = 0; c < 3; c++) {
                w = dw_return(-1, k, MS[c], 0.7f, why, sizeof why);
                if (w > top) top = w, snprintf(worst, sizeof worst, "%s", why);
                if (w > 1e-4 && nb++ < 6) snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s; ", why);
            }
        snprintf(d, sizeof d, "%d apart; the most apart: %s %s", nb, worst, bad);
        ok("every kind in a return's first place, brought over to a track's way, sounds as it did", nb == 0, d);
    }
    /* ---- DRY/WET on a track: the balance of sound to effect kept, (1 - w) as loud */
    {
        static float a0l[DWN], a0r[DWN], a1l[DWN], a1r[DWN], awl[DWN], awr[DWN];
        static const int KIND[3] = { IN_DELAY, IN_REVERB, IN_CHORUS };
        const float MS[4] = { 0.25f, 0.5f, 0.8f, 1.0f };
        char rep[600] = "";
        double top = 0;
        int k, j, i;
        dw_input();
        for (k = 0; k < 3; k++) {
            snprintf(rep + strlen(rep), sizeof rep - strlen(rep), "%s%s:", k ? "; " : "", FD_INSERT_NAME[KIND[k]]);
            for (j = 0; j < 4; j++) {
                const fd_dev *dd = dev_insert(KIND[k]);
                float v[FD_INSP];
                const float m = MS[j], w = m_dw_of_mix(KIND[k], m), r = m * m;     /* (the old effect's gain over the new full one's: m^2 for the three) */
                double most = 0, pk = 0;
                memset(v, 0, sizeof v), dev_defaults(dd, v, FD_INSP);
                v[m_dw_param(KIND[k])] = 0, dw_run(KIND[k], v, 0, 0, a0l, a0r);
                v[m_dw_param(KIND[k])] = 1, dw_run(KIND[k], v, 0, 0, a1l, a1r);
                v[m_dw_param(KIND[k])] = w, dw_run(KIND[k], v, 0, 0, awl, awr);
                for (i = 0; i < DWN; i++) {     /* as it was: the sound, and the effect at r of its full; now the same, level and balance */
                    const double ol = a0l[i] + r * a1l[i], orr = a0r[i] + r * a1r[i];
                    const double e = fabs(awl[i] - ol) > fabs(awr[i] - orr) ? fabs(awl[i] - ol) : fabs(awr[i] - orr);
                    most = e > most ? e : most, pk = fabs(ol) > pk ? fabs(ol) : pk;
                }
                top = most / pk > top ? most / pk : top;
                snprintf(rep + strlen(rep), sizeof rep - strlen(rep), " MIX %.0f -> %.1f%%", m * 100, w * 100);
            }
        }
        printf("     DRY/WET on a track, MIX before -> DRY/WET now (as loud as before): %s\n", rep);
        snprintf(d, sizeof d, "the most apart %.2g of the loudest", top);
        ok("DELAY, REVERB and CHORUS on a track sound as they did, level and balance, their old MIX as DRY/WET", top < 1e-4, d);
    }
    /* ---- what points at an old MIX or RETURN moves with it; brought over once (233) */
    {
        static fd_project back, again;
        char *text, *at;
        size_t tn;
        int ok1, ok2, ok3, ok4;
        w_new();
        P.ret_ins[0] = 0, P.ret[0] = 0, P.ret_ins[1] = 0, P.ret[1] = 1, P.fx[FX_DL_LEVEL] = 0.6f, P.rlv[0] = 0.8f;
        m_insert_set(&P.t[1], 0, IN_DELAY), P.t[1].insp[0][4] = 0.5f, m_ids_fix(&P);
        P.t[1].clip[0].used = 1;
        m_lock_set(&P.t[1].clip[0], 2, P.id_fx[0], FX_DL_LEVEL, 0.4f);      /* a lock on return A's RETURN */
        m_lock_set(&P.t[1].clip[0], 3, P.id_fx[0], FX_DL_FB, 0.7f);         /* .. on its FEEDBACK */
        m_lock_set(&P.t[1].clip[0], 4, P.t[1].id_ins[0], 4, 0.8f);          /* .. on track 2's DELAY's MIX */
        text = st_to_text(&P, &tn);
        if ((at = strstr(text, ",\n\"dw\":1")))       /* as a file from before had it */
            memmove(at, at + 8, strlen(at + 8) + 1), tn -= 8;
        ok1 = st_from_text(&back, text, tn);
        free(text);
        {
            const fd_lock *a = m_lock_get(&back.t[1].clip[0], 2, SX_MIX_INST(0), 0), *b = m_lock_get(&back.t[1].clip[0], 3, back.id_fx[0], 1), *c = m_lock_get(&back.t[1].clip[0], 4, back.t[1].id_ins[0], 4);
            ok2 = a && fabsf(a->v - 0.8f * 0.4f) < 1e-5f && b && fabsf(b->v - 0.7f) < 1e-6f && c && fabsf(c->v - m_dw_of_mix(IN_DELAY, 0.8f)) < 1e-6f;
            ok3 = back.ret_ins[0] == IN_DELAY && fabsf(back.rlv[0] - 0.8f * 0.6f) < 1e-4f && fabsf(back.t[1].insp[0][4] - m_dw_of_mix(IN_DELAY, 0.5f)) < 1e-6f;
            snprintf(d, sizeof d, "RETURN's lock -> the return's level %.3f; FEEDBACK's -> %s; MIX 80's -> DRY/WET %.3f; return A %s at level %.3f; the track's MIX 50 -> %.3f",
                     a ? a->v : -1, b ? "its place in the chain's row" : "lost", c ? c->v : -1, back.ret_ins[0] == IN_DELAY ? "the chain's DELAY" : "?", back.rlv[0], back.t[1].insp[0][4]);
        }
        text = st_to_text(&back, &tn);                  /* written, read again: as it is, not brought over twice */
        ok4 = strstr(text, "\"dw\":1") && st_from_text(&again, text, tn) && fabsf(again.t[1].insp[0][4] - back.t[1].insp[0][4]) < 1e-4f && fabsf(again.rlv[0] - back.rlv[0]) < 1e-4f;     /* (as the file writes them) */
        free(text);
        ok("an old project brought over: what pointed at RETURN and MIX moves with them, and only once", ok1 && ok2 && ok3 && ok4, d);
    }
    {   /* the strips' effects: put in, moved, switched, their bands set and a return's swapped are each a step of undo (docs/M0-AUDIT.md 234) */
        const fd_cmd band = { FC_DEV_BLOB, 0, 0, 0, -1, (int16_t)DV_SFX(2, 0), -1, E8_B(2, E8_ON), 0, 0, 0 };
        fd_reply rr;
        int k1, k2, k3, k4, k5, k6, b0;
        w_new();
        C(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0);                    /* LO-FI after return A's DELAY */
        C(FC_STRIP_FX, -1, -1, 0, 2, 1, 0);                          /* moved before it */
        C(FC_STRIP_FX, -1, -1, 0, 3, 0, 0);                          /* switched off */
        C(FC_STRIP_FX, -1, -1, 2, 0, IN_EQ8, 0);                     /* EQ 8 on the master, a band of it off */
        b0 = P.xblob[2][0][E8_B(2, E8_ON)];
        fd_cmd_apply(&band, 0, 0, &rr);
        C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_DRIVE, 0, 0);    /* return B: DRIVE for its REVERB */
        k1 = P.ret_ins[1] == IN_DRIVE;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k2 = P.ret_ins[1] == IN_REVERB;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k3 = P.xblob[2][0][E8_B(2, E8_ON)] == b0 && b0 != 0;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k4 = m_sx_n(&P, 2) == 0;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k5 = !m_sx_off(&P, 0, 0);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k6 = m_sx_kind(&P, 0, 0) == IN_DELAY && m_sx_kind(&P, 0, 1) == IN_LOFI;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), k6 &= m_sx_n(&P, 0) == 1;
        C(FC_UNDO, -1, -1, 1, 0, 0, 0), k6 &= m_sx_n(&P, 0) == 2;     /* redone */
        snprintf(d, sizeof d, "return B's swap undone %s; the band %s; EQ 8 put in %s; switched off %s; moved %s; LO-FI put in, undone and redone %s",
                 k1 && k2 ? "yes" : "NO", k3 ? "back on" : "NOT", k4 ? "undone" : "NOT", k5 ? "undone" : "NOT", k6 ? "undone" : "NOT", k6 ? "yes" : "NO");
        ok("the strips' effects put in, moved, switched, their bands and a return's swap are steps of undo", k1 && k2 && k3 && k4 && k5 && k6, d);
        {   /* undoing an effect put on return A takes back that alone: a later turn on return B's effect and the master's DRIVE stay, as undoing
             * a track's effect leaves another track's knobs (review) */
            float fb, dr;
            fresh(), u_clear();
            C(FC_STRIP_FX, -1, -1, 1, 0, IN_LOFI, 0);   /* LO-FI on return B */
            C(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE, 0);  /* DRIVE on return A: the step to undo */
            w_set(0, DV_SFX(1, 1), 0, 0.77f);            /* then return B's LO-FI turned, and the master's DRIVE */
            sxset(DV_SMIX0 + 2, 1, 0.42f);
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            fb = P.xp[1][1][0], dr = P.fx[FX_MS_DRIVE];
            snprintf(d, sizeof d, "after undo: return A holds %d, return B's LO-FI %.2f, the master's DRIVE %.2f", m_sx_n(&P, 0), fb, dr);
            ok("undoing a strip's effect leaves the other strips' later turns as they are", m_sx_n(&P, 0) == 1 && fabsf(fb - 0.77f) < 1e-6f && fabsf(dr - 0.42f) < 1e-6f, d);
        }
    }
    {   /* a strip's SCOPE as a track's: FEVER DREAM's SCENE put to NEXT by hand is counted; SHAPE kept to what its KIND has (234) */
        const float *v;
        int kd, n0, n1, n2, top, clamp;
        w_new();
        C(FC_STRIP_FX, -1, -1, 2, 0, IN_SCOPE, 0);
        for (kd = 0; kd < SC_KINDS && fd_sc_shapes(kd) <= 3; kd++)
            ;
        sxset(DV_SFX(2, 0), SC_KIND, (float)kd);
        x_scope_art(FD_PT_STRIP(2), 0, 0, 1), run(0.1);
        v = x_scope_art(FD_PT_STRIP(2), 0, 0, 1), n0 = v ? (int)v[SC_FNEXT] : -1;
        sxset(DV_SFX(2, 0), SC_SHAPE, 1), sxset(DV_SFX(2, 0), SC_SHAPE, 1);
        v = x_scope_art(FD_PT_STRIP(2), 0, 0, 1), n1 = v ? (int)v[SC_FNEXT] : -1;
        top = fd_sc_shapes(kd) - 1;
        sxset(DV_SFX(2, 0), SC_SHAPE, 200), clamp = (int)lroundf(P.xp[2][0][SC_SHAPE]) == top;
        n2 = n1;
        snprintf(d, sizeof d, "kind %d: NEXT counted %d, then %d after two; SHAPE past its last kept at %d (%s)", kd, n0, n1, top, clamp ? "yes" : "NO");
        ok("a SCOPE on the master: NEXT by hand counted, SHAPE kept to its KIND, as on a track", kd < SC_KINDS && n0 >= 0 && n1 == n0 + 2 && clamp && n2 == n1, d);
    }
    {   /* an ELASTICAT's slices moved by hand and its sounds past the first come back from the file (they were read before its
         * instrument was, and lost: docs/M0-AUDIT.md 235) */
        static fd_project back;
        char *text;
        size_t tn;
        int okc;
        w_new();
        m_engine_set(&P.t[6], EN_ELASTI, 0);
        P.t[6].cut[0] = 0.25f, P.t[6].cut[1] = 0.5f;
        snprintf(P.t[6].slot[0].path, sizeof P.t[6].slot[0].path, "builtin:3"), snprintf(P.t[6].slot[1].path, sizeof P.t[6].slot[1].path, "builtin:5");
        text = st_to_text(&P, &tn);
        okc = st_from_text(&back, text, tn) && back.t[6].engine == EN_ELASTI && fabsf(back.t[6].cut[0] - 0.25f) < 1e-4f && fabsf(back.t[6].cut[1] - 0.5f) < 1e-4f && !strcmp(back.t[6].slot[1].path, "builtin:5");
        free(text);
        snprintf(d, sizeof d, "read back: cuts %.3f and %.3f, its second sound \"%s\"", back.t[6].cut[0], back.t[6].cut[1], back.t[6].slot[1].path);
        ok("an ELASTICAT's slices moved by hand and its second sound come back from the file", okc, d);
    }
    {   /* a lock on an effect in a strip's place is heard: return A's DELAY locked to DRY/WET 0 on every step of its clip sounds
         * as the DELAY set there, and not as it does unlocked (docs/M0-AUDIT.md 236) */
        static float UN[44100 * 2], SET[44100 * 2];
        const long N = 689 * 128;
        double dun = 0, dset = 0;
        long i;
        int k, lk = 0;
        fresh(), w_set(1, DV_MIX, MX_S1, 0.8f);
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), run(2.0), memcpy(UN, PRE + nout - N, sizeof(float) * (size_t)N), w_play(0), run(0.2);
        fresh(), w_set(1, DV_MIX, MX_S1, 0.8f), sxset(DV_RETA, 4, 0);
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), run(2.0), memcpy(SET, PRE + nout - N, sizeof(float) * (size_t)N), w_play(0), run(0.2);
        fresh(), w_set(1, DV_MIX, MX_S1, 0.8f);
        for (k = 0; k < 16; k++)
            lk += sxlock(0, k, DV_RETA, 4, 0) == 1;
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), run(2.0);     /* (not launched: its first clip plays from the start, as a track's) */
        for (i = 0; i < N; i++) {
            const double v = PRE[nout - N + i];
            dun = fabs(v - UN[i]) > dun ? fabs(v - UN[i]) : dun, dset = fabs(v - SET[i]) > dset ? fabs(v - SET[i]) : dset;
        }
        w_play(0), run(0.2);
        snprintf(d, sizeof d, "16 locks of its DELAY's DRY/WET at 0: %d taken; played: %.3g from it set there by hand, %.3g from it unlocked", lk, dset, dun);
        ok("a lock on a return's effect, in its clip, is heard as that value", lk == 16 && dset < 1e-5 && dun > 0.01, d);
    }
    {   /* what moves, as the Move sends it to a page over the link, holds the strips' 24 numbers after the tracks' (their
         * clips, meters, levels): the page showed no strip's clip without them (docs/M0-AUDIT.md 240) */
        static uint8_t buf[1 << 17];
        float f[212];
        int n;
        w_new();
        sxlock(1, 3, DV_RETB, 0, 0.4f);        /* return B's clip 1 holds a lock */
        n = w_tele(0, 0, 0, 0, 0, buf, (int)sizeof buf);
        memcpy(f, buf + 4, sizeof f);
        snprintf(d, sizeof d, "%d bytes; return A's level %.2f, return B's clips that hold something %g", n, f[188 + 5], f[188 + 8 + 4]);
        ok("the Move's telemetry carries the strips: their levels and their clips", n > 0 && fabsf(f[188 + 5] - 0.64f) < 1e-4f && (int)f[188 + 8 + 4] == 1, d);
    }
    {   /* a strip's steps as a track's (part 37; docs/M0-AUDIT.md 242): an on step holds its lock for its LENGTH and then lets
         * go; CHANCE 0 keeps it from playing; a 1:2 CONDITION plays it on every other time round. Read as the strip's MIX
         * plays it (x_smix_now), a 16-step clip at 120: a step is 5512 frames, the clip two seconds */
        double a0, a1, a2, b0, c0, c1;
        const fd_cmd len2 = { FC_SSTEP, 0, 0, -1, -1, -1, -1, 0, 0, 1, 48 }, ch0 = { FC_SSTEP, 0, 0, -1, -1, -1, -1, 0, 0, 3, 0 }, cd12 = { FC_SSTEP, 0, 0, -1, -1, -1, -1, 0, 0, 4, 1 };
        fd_reply rr;
#define AT(sec) (run(sec), (double)x_smix_now(0, 0))
        fresh(); sxlock(0, 0, DV_SMIX0, 0, 0); fd_cmd_apply(&len2, 0, 0, &rr);       /* step 1 on, its LEVEL locked to nothing, two steps long */
        w_play(1); a0 = AT(0.05); a1 = AT(0.125); a2 = AT(0.125); w_play(0), run(0.2);       /* (0.05 s: in step 1; 0.175: in step 2; 0.3: in step 3) */
        fresh(); sxlock(0, 0, DV_SMIX0, 0, 0); fd_cmd_apply(&ch0, 0, 0, &rr);
        w_play(1); b0 = AT(0.05); w_play(0), run(0.2);
        fresh(); sxlock(0, 0, DV_SMIX0, 0, 0); fd_cmd_apply(&cd12, 0, 0, &rr);
        w_play(1); c0 = AT(0.05); c1 = AT(2.0); w_play(0), run(0.2);
#undef AT
        snprintf(d, sizeof d, "LENGTH 2: %.2f in step 1, %.2f in step 2, %.2f in step 3; CHANCE 0: %.2f; 1:2 the first time %.2f, the second %.2f", a0, a1, a2, b0, c0, c1);
        ok("a strip's step plays its locks for its length, by its chance and its condition, as a track's", a0 < 1e-6 && a1 < 1e-6 && fabs(a2 - 0.64) < 1e-4 && fabs(b0 - 0.64) < 1e-4 && c0 < 1e-6 && fabs(c1 - 0.64) < 1e-4, d);
        {   /* a project opened: each strip plays its chosen clip, saved, and nothing of the last project's play heads (review 7);
             * a track's playing clip at the same time is as the project opener leaves it */
            const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply rr;
            size_t tn;
            char *txt;
            int c1, c2, pos2;
            fresh();
            C(FC_SCLIP, -1, -1, 0, 2, 1, 0);           /* return A's clip 2 chosen, a lock of its LEVEL there */
            sxlock(0, 0, DV_SMIX0, 0, 0.3f);
            txt = st_to_text(&P, &tn);
            fresh();
            C(FC_SCLIP, -1, -1, 0, 2, 0, 0), C(FC_SCLIP, -1, -1, 0, 0, 0, -1);      /* another project playing clip 1, half way along */
            w_play(1); run(0.4); w_play(0); run(0.1);
            fd_cmd_apply(&ld, txt, (int)tn, &rr);
            c1 = Q.sx[0].clip, pos2 = Q.sx[0].pos;
            w_play(1); run(0.05);
            c2 = (int)lroundf(x_smix_now(0, 0) * 100);
            w_play(0); run(0.2);
            free(txt);
            snprintf(d, sizeof d, "opened: return A plays clip %d from step %d; its LEVEL heard %d %%", c1 + 1, pos2 + 1, c2);
            ok("a project opened plays each strip's saved chosen clip from its start", c1 == 1 && pos2 == 0 && c2 == 30, d);
        }
        {   /* a strip's MIX locks go to the page with its effects' (w_snow), as a track's mixer's do, so its MIX knobs follow them; and the
             * strip's locked values go with a page's telemetry even with no picture asked for (review 9) */
            static uint8_t tb[1 << 16];
            const uint32_t *sn;
            int found = 0, n2, j2;
            float lv = 0;
            fresh(); sxlock(0, 0, DV_SMIX0, 0, 0.3f);
            w_play(1); run(0.05);
            sn = (const uint32_t *)w_snow(0);
            for (j2 = 0; j2 < (int)sn[0]; j2++)
                if (sn[1 + 3 * j2] == SX_MIX_INST(0) && sn[2 + 3 * j2] == 0)
                    found = 1, memcpy(&lv, &sn[3 + 3 * j2], 4);
            n2 = w_tele_fx(FD_PT_STRIP(0), 0, 0, 0, tb, (int)sizeof tb);
            w_play(0); run(0.2);
            snprintf(d, sizeof d, "return A's LEVEL lock %s, %.2f; with no pictures asked for, %d bytes go", found ? "sent" : "not sent", lv, n2);
            ok("a strip's MIX locks reach the page as a track's mixer's, pictures asked for or not", found && fabsf(lv - 0.3f) < 1e-6f && n2 >= 4 + 4 * FD_NOWV, d);
        }
        {   /* a strip's lock held to its value, as a track's (review 11): a value its device has not is refused; one past its range held
             * to it; a file's too */
            static fd_project T2;
            size_t tn;
            char *txt;
            int bad, okv;
            float v1, v2;
            fresh();
            bad = sxlock(0, 0, DV_RETA, 30, 0.5f);              /* (DELAY has no value 30) */
            okv = sxlock(0, 1, DV_RETA, 1, 5.0f);               /* FEEDBACK, 0..1: 5 */
            v1 = P.sclip[0][0].nl ? P.sclip[0][0].l[P.sclip[0][0].nl - 1].v : -1;
            P.sclip[0][0].l[P.sclip[0][0].nl - 1].v = 7.0f;     /* a file with a lock past its range */
            txt = st_to_text(&P, &tn);
            st_from_text(&T2, txt, tn), free(txt);
            v2 = T2.sclip[0][0].nl ? T2.sclip[0][0].l[T2.sclip[0][0].nl - 1].v : -1;
            snprintf(d, sizeof d, "a value DELAY has not: %s; FEEDBACK at 5: %.2f; read from a file at 7: %.2f", bad ? "taken" : "refused", v1, v2);
            ok("a strip's lock is held to its value as a track's: refused where there is none, held to its range, in a file too", !bad && okv && v1 == 1.0f && v2 == 1.0f, d);
        }
        {   /* the loader (review 12): a strip place after an empty one moves up with its data and its off bit, as its values do; return B
             * holding the same kind of its own as return A is read, whatever A holds */
            static fd_project T3;
            size_t tn;
            char *txt;
            int k3, b3, off3, bk, bid;
            fresh();
            C(FC_STRIP_FX, -1, -1, 2, 0, IN_EQ8, 0);            /* EQ 8 on the master, its first place: a band of its own, switched off */
            P.xblob[2][0][7] = 1234, P.xoff |= 1u << 8;
            P.xk[2][2] = P.xk[2][0], P.xid[2][2] = P.xid[2][0], memcpy(P.xp[2][2], P.xp[2][0], sizeof P.xp[2][0]), memcpy(P.xblob[2][2], P.xblob[2][0], sizeof P.xblob[2][0]);
            P.xk[2][0] = 0, P.xid[2][0] = 0, memset(P.xblob[2][0], 0, sizeof P.xblob[2][0]), P.xoff = (uint16_t)((P.xoff & ~(1u << 8)) | 1u << 10);      /* .. as a file with it in the third place, the first empty */
            P.ret[0] = P.ret[1] = 0, P.ret_ins[0] = P.ret_ins[1] = 0, P.rnone = 1;     /* both returns their own DELAY, A empty */
            txt = st_to_text(&P, &tn);
            st_from_text(&T3, txt, tn), free(txt);
            k3 = T3.xk[2][0], b3 = T3.xblob[2][0][7], off3 = T3.xoff >> 8 & 1;
            bk = T3.ret_ins[1] ? T3.ret_ins[1] : -1 - T3.ret[1], bid = T3.id_fx[1] != 0;
            snprintf(d, sizeof d, "the master's EQ 8 moved up: kind %d, its band %d, off %d; return B: %d, its id %s", k3, b3, off3, bk, bid ? "kept" : "lost");
            ok("a strip place moved up keeps its data and its off bit, and return B keeps its own kind beside an empty return A", k3 == IN_EQ8 && b3 == 1234 && off3 && bid && bk == -1, d);
        }
        {   /* a strip's macros and modulators, as a track's (part 37; docs/M0-AUDIT.md 248): an LFO on return A moves its MIX's LEVEL while
             * the clock runs, as an LFO on track 2 moves its mixer's LEVEL; a macro on return A holds its DELAY's FEEDBACK; both kept in the
             * file; a modulator put on a strip is a step of undo */
            static fd_project T4;
            const int SA = FD_NT + 0;
            float lo = 1, hi = 0, tlo = 1, thi = 0, fb;
            int slot, tslot, j3, okfile, und, n0;
            size_t tn;
            char *txt;
            fresh(), u_clear();
            slot = C(FC_MOD, SA, -1, 1, -1, MO_LFO, 0);                      /* an LFO on return A .. */
            C(FC_MAP, SA, -1, 0, ML_MOD | 0 << 4, (int)SX_MIX_INST(0), 0.5f);   /* .. on its LEVEL, half way */
            tslot = C(FC_MOD, 1, -1, 1, -1, MO_LFO, 0);                      /* the same on track 2's mixer */
            C(FC_MAP, 1, -1, MX_LEVEL, ML_MOD | 0 << 4, (int)P.t[1].id_mix, 0.5f);
            w_play(1);
            for (j3 = 0; j3 < 40; j3++) {
                float v, tv;
                const float *mv;
                float row[MX_NP];
                run(0.05);
                v = x_smix_now(0, 0);
                memcpy(row, &P.t[1].level, sizeof row), md_mod(1, P.t[1].id_mix, row, MX_NP), tv = row[MX_LEVEL];
                (void)mv;
                lo = v < lo ? v : lo, hi = v > hi ? v : hi, tlo = tv < tlo ? tv : tlo, thi = tv > thi ? tv : thi;
            }
            w_play(0), run(0.2);
            C(FC_MAP, SA, -1, 1, ML_MAC | 0 << 4, (int)P.id_fx[0], 0.3f);     /* macro 1 on DELAY's FEEDBACK, 0.3 further */
            C(FC_MACRO, SA, -1, 0, 0, 0, 1.0f);
            fb = P.retp[0][1];
            n0 = mm_mod_n(&P.sxm[0]);
            txt = st_to_text(&P, &tn);
            okfile = st_from_text(&T4, txt, tn) && T4.sxm[0].nmap == P.sxm[0].nmap && mm_mod_n(&T4.sxm[0]) == 1 && T4.sxm[0].mod[0] == MO_LFO && fabsf(T4.sxm[0].mac[0] - 1.0f) < 1e-4f
                     && strstr(txt, "\"smm\"") && strstr(txt, "\"smod\"");
            free(txt);
            C(FC_MOD, SA, -1, 1, -1, MO_ENV, 0);                              /* another, then undone */
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            und = mm_mod_n(&P.sxm[0]) == n0;
            snprintf(d, sizeof d, "return A's LEVEL under its LFO %.2f..%.2f, track 2's %.2f..%.2f (slots %d, %d); DELAY FEEDBACK under macro 1: %.2f; in the file %s; undo %s",
                     lo, hi, tlo, thi, slot, tslot, fb, okfile ? "yes" : "NO", und ? "yes" : "NO");
            ok("a strip's LFO moves its MIX as a track's moves its mixer; its macro holds its effect's value; both kept, and undone",
               slot == 0 && tslot == 0 && hi - lo > 0.2f && thi - tlo > 0.2f && fabsf((hi - lo) - (thi - tlo)) < 0.15f && fabsf(fb - (0.45f + 0.3f)) < 0.02f && okfile && und, d);
        }
        {   /* a strip's random sources (248): a new number on each on step, read by its own device as a track's device no note carries
             * reads the track's */
            const int SA = FD_NT + 0;
            const fd_cmd on0 = { FC_SSTEP, 0, 0, -1, -1, -1, -1, 0, 0, 0, 1 }, on4 = { FC_SSTEP, 0, 0, -1, -1, -1, -1, 0, 4, 0, 1 };
            fd_reply rr;
            float row[FD_INSP], a1, a2, base;
            int mk;
            fresh();
            fd_cmd_apply(&on0, 0, 0, &rr), fd_cmd_apply(&on4, 0, 0, &rr);
            mk = C(FC_MAP, SA, -1, 1, ML_RND | 0 << 4, (int)P.id_fx[0], 0.5f);       /* RANDOM 1 on DELAY's FEEDBACK, half way */
            base = P.retp[0][1];
            w_play(1); run(0.06);
            memcpy(row, P.retp[0], sizeof row), md_mod(SA, P.id_fx[0], row, FD_INSP), a1 = row[1];
            run(0.5);
            memcpy(row, P.retp[0], sizeof row), md_mod(SA, P.id_fx[0], row, FD_INSP), a2 = row[1];
            w_play(0), run(0.2);
            snprintf(d, sizeof d, "mapped %s; FEEDBACK %.2f, at step 1 %.3f, at step 5 %.3f", mk != -1000 ? "yes" : g_why, base, a1, a2);
            ok("a strip's random source takes a new number on each on step, and its device follows it", mk != -1000 && a1 != a2 && a1 >= base && a2 >= base && a1 <= base + 0.5f && a2 <= base + 0.5f, d);
        }
        {   /* RETRIGGER begins the strips' clips again with the tracks' (review 4): 0.2 s after it, a track and a strip are each where
             * 0.2 s after Play puts them */
            int pt0, ps0, pt, ps;
            long nt0, ns0, nt, ns;
            fresh(); sxlock(0, 0, DV_SMIX0, 0, 0.3f);
            w_play(1); run(0.2);
            pt0 = Q.tr[0].pos, ps0 = Q.sx[0].pos, nt0 = (long)(Q.tr[0].next - Q.tick), ns0 = (long)(Q.sx[0].next - Q.tick);
            w_play(0), run(0.2);
            fresh(); sxlock(0, 0, DV_SMIX0, 0, 0.3f);
            w_play(1); run(0.33);
            q_retrigger(); run(0.2);
            pt = Q.tr[0].pos, ps = Q.sx[0].pos, nt = (long)(Q.tr[0].next - Q.tick), ns = (long)(Q.sx[0].next - Q.tick);
            w_play(0), run(0.2);
            snprintf(d, sizeof d, "after Play: track 1 step %d (+%ld), return A step %d (+%ld); after Retrigger: %d (+%ld), %d (+%ld)", pt0 + 1, nt0, ps0 + 1, ns0, pt + 1, nt, ps + 1, ns);
            ok("Retrigger begins a strip's clip again with the tracks', as a track's", pt == pt0 && labs(nt - nt0) <= 2 && ps == ps0 && labs(ns - ns0) <= 2, d);     /* (Retrigger falls inside a block: a tick either way) */
        }
    }
    {   /* a lock on an Elasticat effect's MIX on a return did nothing (it played at full): it goes; another of its values stays */
        static fd_project back;
        char *text, *at;
        size_t tn;
        int ok1, mixid = -1, other = -1, j;
        const fd_dev *ed;
        w_new();
        C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_ECF + 5, 0, 0);    /* an Elasticat effect on return A: its MIX, and another value */
        ed = dev_insert(P.ret_ins[0]);
        for (j = 0; j < ed->npar; j++)
            if (!strcmp(ed->par[j].label, "MIX")) mixid = ed->par[j].id;
            else if (other < 0 && ed->par[j].kind == K_CONT) other = ed->par[j].id;
        P.retp[0][mixid] = 0.4f;
        P.t[1].clip[0].used = 1;
        m_lock_set(&P.t[1].clip[0], 2, P.id_fx[0], mixid, 0.1f), m_lock_set(&P.t[1].clip[0], 3, P.id_fx[0], other, 0.7f);
        text = st_to_text(&P, &tn);
        if ((at = strstr(text, ",\n\"dw\":1")))
            memmove(at, at + 8, strlen(at + 8) + 1), tn -= 8;
        ok1 = st_from_text(&back, text, tn);
        free(text);
        snprintf(d, sizeof d, "kind %d (%s), param of the lock left %d, retp %.2f %.2f %.2f %.2f; %d lock left: %s; its MIX %.2f; taken away %d", back.ret_ins[0], FD_INSERT_NAME[back.ret_ins[0]], back.t[1].clip[0].nl ? back.t[1].clip[0].l[0].param : -1, back.retp[0][0], back.retp[0][1], back.retp[0][2], back.retp[0][3], back.t[1].clip[0].nl, back.t[1].clip[0].nl == 1 && back.t[1].clip[0].l[0].param == other ? "the other's" : "?", back.retp[0][mixid], g_dw_gone);
        ok("a lock on an Elasticat effect's MIX on a return, which did nothing, goes; its other locks stay", ok1 && mixid >= 0 && back.t[1].clip[0].nl == 1 && back.t[1].clip[0].l[0].param == other && back.retp[0][mixid] == 1 && g_dw_gone == 1, d);
    }
    {   /* a preset from before DRY/WET: its MIX as DRY/WET; one written since, as it says (233) */
        static const char OLD[] = "{\"feverdream-preset\":1,\"name\":\"E\",\"device\":{\"type\":40,\"ver\":1,\"p\":{\"4\":0.5}}}";
        static const char NEW[] = "{\"feverdream-preset\":1,\"dw\":1,\"name\":\"E\",\"device\":{\"type\":40,\"ver\":1,\"p\":{\"4\":0.5}}}";
        float vo[FD_NSYNV], vn[FD_NSYNV];
        const void *ty;
        int pre, a1, a2;
        char why[80];
        a1 = st_preset_parse(OLD, sizeof OLD - 1, &ty, vo, &pre, 0, 0, why, sizeof why);
        a2 = st_preset_parse(NEW, sizeof NEW - 1, &ty, vn, &pre, 0, 0, why, sizeof why);
        snprintf(d, sizeof d, "DELAY's MIX 50 in an old preset: DRY/WET %.3f; in one written since: %.3f", vo[4], vn[4]);
        ok("a DELAY preset from before DRY/WET keeps its balance; one written since is as it says", a1 && a2 && fabsf(vo[4] - m_dw_of_mix(IN_DELAY, 0.5f)) < 1e-6f && vn[4] == 0.5f, d);
    }
    {   /* the conversion to DRY/WET and what points at the old MIX (review 8): a macro's MIN and MAX are values; a modulator's, the
         * randomizer's and the expression mapper's depth, signed, is the change it made, made again from where DRY/WET stands; a
         * kit's maps that name its effect by place are converted as a project's are */
        static fd_project T;
        const int mp = m_dw_param(IN_DELAY);
        fd_track *k;
        float f5, f8, f3, f2, mac_a, mac_b, mod_a, rnd_a, kit_a;
        fresh();
        T = P, k = &T.t[0];
        k->ins[0] = IN_DELAY, k->id_ins[0] = 0x51u, k->insp[0][mp] = 0.5f;
        k->nmap = 4;
        memset(k->map, 0, sizeof k->map[0] * 4);
        k->map[0].inst = 0x51u, k->map[0].param = (uint8_t)mp, k->map[0].layer = ML_MAC, k->map[0].a = 0.2f, k->map[0].b = 0.8f;
        k->map[1].inst = 0x51u, k->map[1].param = (uint8_t)mp, k->map[1].layer = ML_MOD, k->map[1].a = 0.3f;
        k->map[2].inst = 0x51u, k->map[2].param = (uint8_t)mp, k->map[2].layer = ML_RND, k->map[2].a = -0.2f;
        k->map[3].inst = FD_MAP_PLACE | 2u << 8 | 0u, k->map[3].param = (uint8_t)mp, k->map[3].layer = ML_MAC, k->map[3].a = 0.2f, k->map[3].b = 0.8f;
        m_dw_convert(&T);
        f5 = m_dw_of_mix(IN_DELAY, 0.5f), f8 = m_dw_of_mix(IN_DELAY, 0.8f), f3 = m_dw_of_mix(IN_DELAY, 0.3f), f2 = m_dw_of_mix(IN_DELAY, 0.2f);
        mac_a = k->map[0].a, mac_b = k->map[0].b, mod_a = k->map[1].a, rnd_a = k->map[2].a, kit_a = k->map[3].a;
        snprintf(d, sizeof d, "macro %.3f..%.3f; modulator depth %.3f (wants %.3f); random depth %.3f (wants %.3f); a kit's by place %.3f", mac_a, mac_b, mod_a, f8 - f5, rnd_a, f3 - f5, kit_a);
        ok("DRY/WET's conversion: a macro's ends as values, a source's signed depth as the change it made, a kit's maps by place too",
           fabsf(mac_a - f2) < 1e-6f && fabsf(mac_b - f8) < 1e-6f && fabsf(mod_a - (f8 - f5)) < 1e-6f && fabsf(rnd_a - (f3 - f5)) < 1e-6f && rnd_a < 0 && fabsf(kit_a - f2) < 1e-6f, d);
    }

    /* ---- live pictures and EQ 8's bands on a strip (docs/mockups/move-screen 35; docs/M0-AUDIT.md 232): SCOPE and SPECTRUM
     * on return A show what reaches them; EQ 8 on the master reads its own bands; the bands are kept in the file */
    {
        const float *sv, *sp, *ev;
        double pk = 0, sm = 0, e_on = 0, e_off = 0;
        long i;
        int ok_file = 0, kk;
        fresh();
        w_set(1, DV_MIX, MX_S1, 0.8f);
        C(FC_STRIP_FX, -1, -1, 0, 0, IN_SCOPE, 0), C(FC_STRIP_FX, -1, -1, 0, 0, IN_SPECTRUM, 0), C(FC_STRIP_FX, -1, -1, 2, 0, IN_EQ8, 0);
        x_scope_view(FD_PT_STRIP(0), 1), x_spectrum_view(FD_PT_STRIP(0), 2, 32);    /* (asked for: they keep the sound from now) */
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), w_play(1), run(1.5);
        sv = x_scope_view(FD_PT_STRIP(0), 1), sp = x_spectrum_view(FD_PT_STRIP(0), 2, 32), ev = x_eq8_view(FD_PT_STRIP(2), 0, 64);
        pk = sv ? sv[1] : 0;
        for (kk = 0; sp && kk < 32; kk++)
            sm = sp[6 + kk] > sm ? sp[6 + kk] : sm;
        snprintf(d, sizeof d, "SCOPE on return A: %s, its peak %.1f dB; SPECTRUM: %s, its highest %.3f; EQ 8 on the master: %s", sv ? "a picture" : "none", pk, sp ? "a picture" : "none", sm, ev ? "its curve" : "none");
        ok("SCOPE and SPECTRUM on a return show the sound that reaches them, and EQ 8 on the master its curve", sv && pk > -60 && sp && sm > 0 && ev, d);
        w_play(0), run(0.3);
        {   /* EQ 8 on the master, band 4 a bell on the tone (780 Hz) lifted 15 dB: on, then switched off in its bands (its data, not its values) */
            const int dv = DV_SFX(2, 0);
            const fd_cmd on = { FC_DEV_BLOB, 0, 0, 0, -1, (int16_t)dv, -1, E8_B(3, E8_ON), 1, 0, 0 }, off = { FC_DEV_BLOB, 0, 0, 0, -1, (int16_t)dv, -1, E8_B(3, E8_ON), 0, 0, 0 };
            const fd_cmd bell = { FC_DEV_BLOB, 0, 0, 0, -1, (int16_t)dv, -1, E8_B(3, E8_TYPE), E8T_BELL, 0, 0 };
            fd_reply rr;
            sxset(dv, 3, 0.53f), sxset(dv, 11, 1.0f), fd_cmd_apply(&bell, 0, 0, &rr), fd_cmd_apply(&on, 0, 0, &rr);
            nout = 0, w_play(1), run(1.0);
            for (i = nout / 2; i < nout; i++) e_on += (double)PRE[i] * PRE[i];
            w_play(0), run(0.3);
            fd_cmd_apply(&off, 0, 0, &rr);
            nout = 0, w_play(1), run(1.0);
            for (i = nout / 2; i < nout; i++) e_off += (double)PRE[i] * PRE[i];
            w_play(0), run(0.3);
            fd_cmd_apply(&on, 0, 0, &rr);
            {
                static fd_project back;
                char *text;
                size_t tn;
                text = st_to_text(&P, &tn);
                ok_file = st_from_text(&back, text, tn) && back.xblob[2][0][E8_B(3, E8_ON)] == 1 && back.xk[2][0] == IN_EQ8;
                fd_cmd_apply(&off, 0, 0, &rr);
                free(text);
                text = st_to_text(&P, &tn);
                ok_file &= st_from_text(&back, text, tn) && back.xblob[2][0][E8_B(3, E8_ON)] == 0;
                free(text);
            }
        }
        snprintf(d, sizeof d, "band 4 up 15 dB on the tone, on: %.3g; switched off in its bands: %.3g; kept in the file: %s", e_on, e_off, ok_file ? "yes" : "no");
        ok("EQ 8 on the master reads its own bands, and they are kept in the file", e_on > e_off * 1.25 && e_off > 0 && ok_file, d);
    }

    /* ---- projects from before: the returns hold what they held */
    {
        static const char *const FILE_OF[3] = { "tests/fixtures/demo.v1.json", "tests/fixtures/everything.v1.json", "tests/fixtures/chorus.v2.json" };
        static fd_project back;
        fd_inst in[4];
        int f, good = 0, n;
        char *text;
        size_t tn;
        d[0] = 0;
        for (f = 0; f < 3; f++) {
            FILE *fp = fopen(FILE_OF[f], "rb");
            long len;
            if (!fp)
                continue;
            fseek(fp, 0, SEEK_END), len = ftell(fp), fseek(fp, 0, SEEK_SET);
            text = malloc((size_t)len + 1);
            len = (long)fread(text, 1, (size_t)len, fp), text[len] = 0;
            fclose(fp);
            n = st_from_text(&back, text, (size_t)len) ? r_list(&back, -1, in, 4) : 0;
            good += n == 3 && back.ret_ins[0] == IN_DELAY && back.ret_ins[1] == IN_REVERB && back.retp[0][4] == 1 && back.retp[1][4] == 1 && in[2].ty == r_type(DT_MASTER);     /* (the chain's, fully wet, since part 35: 233) */
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s: %s and %s; ", strrchr(FILE_OF[f], '/') + 1, n > 0 ? in[0].ty->dev->name : "?", n > 1 ? in[1].ty->dev->name : "?");
            free(text);
        }
        fresh();
        text = st_to_text(&P, &tn);
        n = st_from_text(&back, text, tn) && strstr(text, "\"dw\":1") ? r_list(&back, -1, in, 4) : 0;
        good += n == 3 && back.ret_ins[0] == IN_DELAY && back.ret_ins[1] == IN_REVERB && back.retp[0][4] == 1 && back.retp[1][4] == 1;
        snprintf(d + strlen(d), sizeof d - strlen(d), "a new project's own file: %s and %s", n > 0 ? in[0].ty->dev->name : "?", n > 1 ? in[1].ty->dev->name : "?");
        free(text);
        ok("projects written before a return could hold anything else open with the delay and the reverb, the chain's now, fully wet", good == 4, d);
    }

    /* ---- a flood: notes are dropped whole, never left sounding */
    {
        int i, ons, offs;
        fresh();
        OUT(1, 1, 1);
        take(), nev = 0;
        for (i = 0; i < 900; i++)
            C(FC_PAD, 1, -1, 30 + i % 60, 100, 0, 0);
        for (i = 0; i < 900; i++)
            C(FC_PAD, 1, -1, 30 + i % 60, 0, 0, 0);
        take();
        ons = count(0x90, 0), offs = count(0x80, 0);
        snprintf(d, sizeof d, "900 notes begun and ended with nobody taking them: %d beginnings were kept and %d endings, of room for %d; %u were dropped and counted", ons, offs, FD_NMO, (unsigned)Q.dropped);
        /* (a key struck again while it sounds ends first: one key, one note, docs/DEVICES-PLAN.md 1.1. So endings come
         * between the beginnings too; beginnings stop at three quarters of the queue, and there is room for the end of each that went out. Every beginning
         * refused is counted; the end of a note that never went out is not owed, so not counted: review G, 153) */
        ok("when nobody takes the notes the queue keeps room for endings", ons > 200 && ons < 900 && offs == ons && ons + offs <= FD_NMO && (int)Q.dropped >= 900 - ons, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
