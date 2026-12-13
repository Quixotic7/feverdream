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

float *w_in(void);

static int failed;
static char d[700];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[64];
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
        RET_PLAY((w_set(1, DV_MIX, MX_S1, 0.8f), C(FC_RETURN_SET, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0)));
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
            good += n == 3 && !back.ret_ins[0] && !back.ret_ins[1] && in[0].ty == r_type(DT_DELAY) && in[1].ty == r_type(DT_REVERB) && in[0].p == back.fx && in[2].ty == r_type(DT_MASTER);
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s: %s and %s; ", strrchr(FILE_OF[f], '/') + 1, n > 0 ? in[0].ty->dev->name : "?", n > 1 ? in[1].ty->dev->name : "?");
            free(text);
        }
        fresh();
        text = st_to_text(&P, &tn);
        n = st_from_text(&back, text, tn) && !strstr(text, "retp") ? r_list(&back, -1, in, 4) : 0;
        good += n == 3 && !back.ret_ins[0] && !back.ret_ins[1] && in[0].ty == r_type(DT_DELAY) && in[1].ty == r_type(DT_REVERB);
        snprintf(d + strlen(d), sizeof d - strlen(d), "a new project's own file: %s and %s", n > 0 ? in[0].ty->dev->name : "?", n > 1 ? in[1].ty->dev->name : "?");
        free(text);
        ok("projects written before a return could hold anything else open with the delay and the reverb", good == 4, d);
    }

    /* ---- a flood: notes are dropped whole, never left sounding */
    {
        int i, ons, offs;
        fresh();
        OUT(1, 1, 1);
        take(), nev = 0;
        for (i = 0; i < 300; i++)
            C(FC_PAD, 1, -1, 30 + i % 60, 100, 0, 0);
        for (i = 0; i < 300; i++)
            C(FC_PAD, 1, -1, 30 + i % 60, 0, 0, 0);
        take();
        ons = count(0x90, 0), offs = count(0x80, 0);
        snprintf(d, sizeof d, "300 notes begun and ended with nobody taking them: %d beginnings were kept and %d endings, of room for 192; %u were dropped and counted", ons, offs, (unsigned)Q.dropped);
        /* (a key struck again while it sounds ends first: one key, one note, docs/DEVICES-PLAN.md 1.1. So endings come
         * between the beginnings too; beginnings stop at three quarters of the queue, endings fill the rest. Every beginning
         * refused is counted; the end of a note that never went out is not owed, so not counted: review G, 153) */
        ok("when nobody takes the notes the queue keeps room for endings", ons <= 144 && offs >= 48 && ons + offs == 192 && (int)Q.dropped >= 300 - ons, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
