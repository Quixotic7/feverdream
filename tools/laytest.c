/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of a kit pad's layers (docs/M0-AUDIT.md 82): that a pad begins with one and a file without more is as it
 * always was; the five ways a hit is shared out (STACK, VELOCITY, CYCLE, RANDOM, MORPH); a layer's level, mute and
 * solo; that MORPH takes a step's lock and a macro; that the routing stays the pad's; adding and taking away; the
 * limits; a pad cleared, swapped and copied; and the project's and a kit's text read back. No sound card: a pad is
 * struck, what comes out is kept in memory, and how much of each layer's own frequency is in it is measured. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

#define PI 3.14159265358979
#define NS 13230                /* the test sounds: three tenths of a second */
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_err[64];
static int Cd(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_err, sizeof g_err, "%s", done ? "" : r.err);
    return done ? r.result : -1000;
}
/* a sound into a place of track 0: a pad, a layer's place, or 64 more than a pad for one more layer. The place it went to */
static int sound(int place, const float *pcm, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)NS);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 0, -1, -1, -1, place, 0, 0, 0 };
    fd_reply r;
    int done;
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)NS);
    done = fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * NS, &r);
    snprintf(g_err, sizeof g_err, "%s", done ? "" : r.err);
    free(blob);
    return done ? r.result : -1000;
}
#define NOUT (44100 * 2)
static float OUT[NOUT];
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout++] = o[k];
    }
}
static float bin(double hz, double a, double b)        /* how much of one frequency there is between two times */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    double re = 0, im = 0;
    for (i = ia; i < ib && i < nout; i++)
        re += OUT[i] * cos(2 * PI * hz * i / FD_SR), im += OUT[i] * sin(2 * PI * hz * i / FD_SR);
    return ib > ia ? (float)(2 * sqrt(re * re + im * im) / (double)(ib - ia)) : 0;
}
static const double HZ[4] = { 441, 1000, 3000, 150 };
static float TONE[4][NS];
static float g[4];                                      /* how much of each test sound's frequency the last hit had */
static void hear(void) { int i; for (i = 0; i < 4; i++) g[i] = bin(HZ[i], 0.02, 0.2); }
/* pad `pad` of track 0 struck as hard as vel, with step `step` of clip 0's locks (under 0: none), and what comes out measured */
static void hit(int pad, int vel, int step)
{
    nout = 0;
    rec(0.4);                                           /* what rang before is gone */
    nout = 0;
    d_note_on(0, 36 + pad, vel, step < 0 ? 0 : &P.t[0].clip[0], step < 0 ? 0 : step, 0);
    rec(0.25);
    d_note_off(0, 36 + pad);
    hear();
}
#define ON(i) (g[i] > 0.02f)
#define OFF(i) (g[i] < 0.004f)
static fd_track *T0(void) { return &P.t[0]; }
static float *strip(int pad) { return P.t[0].slot[pad].strip; }
/* a new project with pad 1 holding three layers: A (441 Hz), B (1000 Hz), C (3000 Hz), each a steady tone */
static void three(void)
{
    w_init();
    Cd(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    Cd(FC_MASTER, -1, -1, 0, 0, 0, 0.5f);
    sound(0, TONE[0], "A"), sound(64, TONE[1], "B"), sound(64, TONE[2], "C");
}

int main(void)
{
    char d[500];
    int i, s1, s2, a, b;
    size_t n;
    char *text;
    for (i = 0; i < NS; i++) {
        int k;
        for (k = 0; k < 4; k++)
            TONE[k][i] = 0.4f * (float)sin(2 * PI * HZ[k] * i / FD_SR);
    }

    /* ---- a pad begins with one layer */
    w_init();
    Cd(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    Cd(FC_MASTER, -1, -1, 0, 0, 0, 0.5f);
    text = st_to_text(&P, &n);
    for (i = 0, a = 1; i < FD_NPAD; i++)
        a &= m_lay_n(T0(), i) == 1;
    snprintf(d, sizeof d, "every pad of a new kit has 1 layer: %s; the project's text names a layer: %s, a layer's own values: %s", a ? "yes" : "NO", strstr(text, "\"layer\"") ? "YES" : "no",
             strstr(text, "\"lay\"") ? "YES" : "no");
    ok("a pad begins with one layer, and a project without more says nothing of layers", a && !strstr(text, "\"layer\"") && !strstr(text, "\"lay\"") && !strstr(text, "\"laysel\""), d);
    free(text);

    /* ---- adding */
    sound(0, TONE[0], "A");
    s1 = sound(64, TONE[1], "B"), s2 = sound(64, TONE[2], "C");
    snprintf(d, sizeof d, "the second went to place %d, the third to %d; pad 1 has %d layers; the one shown is layer %d; their devices' ids: %u, %u, %u; each place's pad: %d, %d", s1, s2, m_lay_n(T0(), 0),
             T0()->lay_sel + 1, (unsigned)T0()->slot[0].id, (unsigned)T0()->slot[s1].id, (unsigned)T0()->slot[s2].id, m_slot_pad(T0(), s1), m_slot_pad(T0(), s2));
    ok("a sound sent to 64 more than a pad is one more layer on it, a device of its own, and the one shown", s1 == FD_NPAD && s2 == FD_NPAD + 1 && m_lay_n(T0(), 0) == 3 && T0()->lay_sel == 2
       && T0()->slot[s1].id && T0()->slot[s2].id && T0()->slot[s1].id != T0()->slot[0].id && T0()->slot[s1].id != T0()->slot[s2].id && m_slot_pad(T0(), s1) == 0 && m_slot_lay(T0(), s2) == 2, d);

    /* ---- STACK, a layer's level, mute, solo */
    hit(0, 100, -1);
    snprintf(d, sizeof d, "A %.3f, B %.3f, C %.3f", (double)g[0], (double)g[1], (double)g[2]);
    ok("STACK: a hit sounds every layer", ON(0) && ON(1) && ON(2), d);
    {
        const float whole = g[1];
        Cd(FC_LAYER, 0, -1, 0, 3, 1, 0.4f);             /* layer 2 at half its level's knob: a quarter as loud */
        hit(0, 100, -1);
        snprintf(d, sizeof d, "B was %.3f, and with its level at 0.4 of 0.8 is %.3f (a quarter: %.3f); A %.3f", (double)whole, (double)g[1], (double)(whole / 4), (double)g[0]);
        ok("a layer's level is its own", fabsf(g[1] - whole / 4) < whole * 0.03f && ON(0) && ON(2), d);
        Cd(FC_LAYER, 0, -1, 0, 3, 1, FD_LAY_UNITY);
    }
    Cd(FC_LAYER, 0, -1, 0, 7, 2, 1);
    hit(0, 100, -1);
    snprintf(d, sizeof d, "with C muted: A %.3f, B %.3f, C %.4f", (double)g[0], (double)g[1], (double)g[2]);
    ok("a muted layer is passed over", ON(0) && ON(1) && OFF(2), d);
    Cd(FC_LAYER, 0, -1, 0, 8, 2, 1);
    hit(0, 100, -1);
    snprintf(d, sizeof d, "with C soloed (and still muted): A %.4f, B %.4f, C %.3f", (double)g[0], (double)g[1], (double)g[2]);
    ok("a layer heard alone sounds by itself", OFF(0) && OFF(1) && ON(2), d);
    Cd(FC_LAYER, 0, -1, 0, 7, 2, 0), Cd(FC_LAYER, 0, -1, 0, 8, 2, 0);
    nout = 0, rec(0.4), nout = 0;
    Cd(FC_LAYER, 0, -1, 0, 9, 1, 0.8f);                 /* layer 2 by itself, once */
    rec(0.25), hear();
    snprintf(d, sizeof d, "layer 2 asked for by itself: A %.4f, B %.3f, C %.4f; the notes written: %d", (double)g[0], (double)g[1], (double)g[2], P.t[0].clip[0].nn);
    ok("one layer can be listened to by itself, and nothing is written", OFF(0) && ON(1) && OFF(2) && P.t[0].clip[0].nn == 0, d);

    /* ---- VELOCITY */
    three();
    strip(0)[PS_MODE] = PM_VEL, strip(0)[PS_FADE] = 0;
    Cd(FC_LAYER, 0, -1, 0, 5, 0, 42 / 127.0f);          /* A: up to 42 */
    Cd(FC_LAYER, 0, -1, 0, 4, 1, 43 / 127.0f), Cd(FC_LAYER, 0, -1, 0, 5, 1, 84 / 127.0f);   /* B: 43 to 84 */
    Cd(FC_LAYER, 0, -1, 0, 4, 2, 85 / 127.0f);          /* C: 85 up */
    {
        int good = 1, at = 0;
        static const int VEL[3] = { 30, 64, 120 };
        for (i = 0; i < 3; i++) {
            hit(0, VEL[i], -1);
            good &= g[i] > 0.001f && g[(i + 1) % 3] < g[i] * 0.02f && g[(i + 2) % 3] < g[i] * 0.02f;
            at += snprintf(d + at, sizeof d - (size_t)at, "%sstruck at %d: A %.4f, B %.4f, C %.4f", i ? "; " : "", VEL[i], (double)g[0], (double)g[1], (double)g[2]);
        }
        ok("VELOCITY: a hit sounds the layer whose range it falls in", good, d);
    }
    hit(0, 43, -1);
    a = g[0] < g[1] * 0.02f;
    strip(0)[PS_FADE] = 1;                              /* the ranges cross over 24 strengths either side of where they meet */
    hit(0, 43, -1);
    snprintf(d, sizeof d, "at 43, where A's range ends and B's begins, with no fade: only B: %s; with all the fade: A %.4f, B %.4f, C %.5f", a ? "yes" : "NO", (double)g[0], (double)g[1], (double)g[2]);
    ok("FADE: two ranges that meet cross over instead of switching", a && g[0] > g[1] * 0.4f && g[1] > g[0] * 0.4f && g[2] < g[1] * 0.02f, d);
    Cd(FC_LAYER, 0, -1, 0, 4, 0, 0.9f);                 /* an end pushed past the other takes it along */
    snprintf(d, sizeof d, "A's low end set to 0.9 with its high at 0.33: low %.2f, high %.2f", (double)T0()->slot[0].lay[LA_LO], (double)T0()->slot[0].lay[LA_HI]);
    ok("a range's ends never pass each other", T0()->slot[0].lay[LA_HI] >= T0()->slot[0].lay[LA_LO], d);

    /* ---- CYCLE */
    three();
    strip(0)[PS_MODE] = PM_CYCLE;
    {
        int good = 1, at = 0;
        for (i = 0; i < 4; i++) {
            const int want = i % 3, next = d_lay_next(0, 0);
            hit(0, 100, -1);
            good &= next == want && ON(want) && OFF((want + 1) % 3) && OFF((want + 2) % 3);
            at += snprintf(d + at, sizeof d - (size_t)at, "%shit %d (said to be layer %d's): A %.3f B %.3f C %.3f", i ? "; " : "", i + 1, next + 1, (double)g[0], (double)g[1], (double)g[2]);
        }
        ok("CYCLE: one layer a hit, in order, round and round", good, d);
    }
    Cd(FC_LAYER, 0, -1, 0, 7, 0, 1);                    /* A muted: the turns are B's and C's */
    for (i = 0, a = 1; i < 4; i++) {
        hit(0, 100, -1);
        a &= OFF(0) && (ON(1) != ON(2));
    }
    Cd(FC_LAYER, 0, -1, 0, 7, 0, 0);
    hit(0, 100, -1);
    Cd(FC_PLAY, -1, -1, 1, 0, 0, 0), Cd(FC_PLAY, -1, -1, 0, 0, 0, 0);
    b = d_lay_next(0, 0);
    snprintf(d, sizeof d, "with A muted, four hits were B or C alone: %s; after the transport starts, the next is layer %d", a ? "yes" : "NO", b + 1);
    ok("CYCLE passes over a muted layer, and begins at the first when the transport starts", a && b == 0, d);

    /* ---- RANDOM */
    three();
    strip(0)[PS_MODE] = PM_RANDOM, strip(0)[PS_NOREP] = 1;
    {
        int cnt[3] = { 0, 0, 0 }, twice = 0, was = -1, many = 0;
        for (i = 0; i < 300; i++) {
            int h[3], k, now = -1, nh = 0;
            for (k = 0; k < 3; k++)
                h[k] = d_lay_hits(0, m_lay_slot(T0(), 0, k));
            d_note_on(0, 36, 100, 0, 0, 0);
            for (k = 0; k < 3; k++)
                if (d_lay_hits(0, m_lay_slot(T0(), 0, k)) != h[k])
                    now = k, nh++;
            many += nh != 1, twice += now == was, was = now;
            if (now >= 0)
                cnt[now]++;
        }
        snprintf(d, sizeof d, "300 hits: A %d, B %d, C %d; hits that sounded more or fewer than one layer: %d; the same layer twice running: %d", cnt[0], cnt[1], cnt[2], many, twice);
        ok("RANDOM with NO REPEAT: one layer a hit, each in its turn of chance, never the same twice running", !many && !twice && cnt[0] > 60 && cnt[1] > 60 && cnt[2] > 60, d);
        Cd(FC_LAYER, 0, -1, 0, 6, 1, 0), Cd(FC_LAYER, 0, -1, 0, 6, 2, 0.25f);      /* B never; C a quarter as likely as A */
        strip(0)[PS_NOREP] = 0;
        memset(cnt, 0, sizeof cnt);
        for (i = 0; i < 2000; i++) {
            int h[3], k;
            for (k = 0; k < 3; k++)
                h[k] = d_lay_hits(0, m_lay_slot(T0(), 0, k));
            d_note_on(0, 36, 100, 0, 0, 0);
            for (k = 0; k < 3; k++)
                cnt[k] += d_lay_hits(0, m_lay_slot(T0(), 0, k)) != h[k];
        }
        snprintf(d, sizeof d, "2000 hits with B's chance at nothing and C's a quarter of A's: A %d, B %d, C %d (C of A and C: %.1f%%, 20%% asked)", cnt[0], cnt[1], cnt[2], 100.0 * cnt[2] / (cnt[0] + cnt[2] + 1e-9));
        ok("RANDOM: a layer is as likely as its chance", cnt[1] == 0 && cnt[0] + cnt[2] == 2000 && cnt[2] > 300 && cnt[2] < 500, d);
    }

    /* ---- MORPH, a step's lock on it, a macro holding it */
    three();
    strip(0)[PS_MODE] = PM_MORPH;
    {
        float at0[3], at1[3], mid[3], q[3];
        const uint32_t sid = T0()->slot[0].sid;
        int locked, refused, held;
        strip(0)[PS_MORPH] = 0, hit(0, 100, -1), memcpy(at0, g, sizeof at0);
        strip(0)[PS_MORPH] = 1, hit(0, 100, -1), memcpy(at1, g, sizeof at1);
        strip(0)[PS_MORPH] = 0.5f, hit(0, 100, -1), memcpy(mid, g, sizeof mid);
        strip(0)[PS_MORPH] = 0.25f, hit(0, 100, -1), memcpy(q, g, sizeof q);
        snprintf(d, sizeof d, "at 0: A %.3f B %.4f C %.4f; at 1: A %.4f B %.4f C %.3f; at a half: A %.4f B %.3f C %.4f; at a quarter: A %.3f B %.3f C %.4f", (double)at0[0], (double)at0[1], (double)at0[2],
                 (double)at1[0], (double)at1[1], (double)at1[2], (double)mid[0], (double)mid[1], (double)mid[2], (double)q[0], (double)q[1], (double)q[2]);
        ok("MORPH: the layers lie along the knob, and the two it stands between sound, each as loud as it is near",
           at0[0] > 0.02f && at0[1] < 0.004f && at0[2] < 0.004f && at1[2] > 0.02f && at1[0] < 0.004f && at1[1] < 0.004f && mid[1] > 0.02f && mid[0] < 0.004f && mid[2] < 0.004f
           && q[0] > at0[0] * 0.6f && q[0] < at0[0] * 0.8f && q[1] > mid[1] * 0.6f && q[1] < mid[1] * 0.8f && q[2] < 0.004f, d);

        strip(0)[PS_MORPH] = 0;
        {
            const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, 0, -1, -1, PS_MORPH, 4, (int32_t)sid, 1.0f };     /* step 5 locks MORPH at its top */
            fd_reply r;
            locked = fd_cmd_apply(&k, 0, 0, &r);
        }
        hit(0, 100, 4), memcpy(at1, g, sizeof at1);
        hit(0, 100, 2), memcpy(at0, g, sizeof at0);
        snprintf(d, sizeof d, "the lock was taken: %s (the clip's locks: %d); the knob still stands at %.2f; on step 5: A %.4f C %.3f; on step 3: A %.3f C %.4f", locked ? "yes" : "NO", P.t[0].clip[0].nl,
                 (double)strip(0)[PS_MORPH], (double)at1[0], (double)at1[2], (double)at0[0], (double)at0[2]);
        ok("MORPH can be locked on a step: that step's hit is shared out where the lock says, and the knob stays", locked && P.t[0].clip[0].nl == 1 && strip(0)[PS_MORPH] == 0 && at1[2] > 0.02f && at1[0] < 0.004f
           && at0[0] > 0.02f && at0[2] < 0.004f, d);

        Cd(FC_MAP, 0, -1, PS_MORPH, 2, (int)sid, 1.0f);  /* the kit's first macro holds it, from where it stands to the top */
        Cd(FC_MACRO, 0, -1, 0, 0, 0, 0.5f);
        held = fabsf(strip(0)[PS_MORPH] - 0.5f) < 0.001f;
        hit(0, 100, -1), memcpy(mid, g, sizeof mid);
        {
            const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, -1, -1, -1, PS_MORPH, -1, (int32_t)sid, 0.9f };
            const fd_cmd kl = { FC_PARAM_SET, 0, 0, 0, 0, -1, -1, PS_MORPH, 7, (int32_t)sid, 0.9f };
            fd_reply r;
            refused = !fd_cmd_apply(&k, 0, 0, &r) && !fd_cmd_apply(&kl, 0, 0, &r);
        }
        snprintf(d, sizeof d, "the macro at a half puts MORPH at %.2f: B alone: A %.4f B %.3f C %.4f; set by hand, or locked on a step, while the macro holds it: %s", (double)strip(0)[PS_MORPH], (double)mid[0],
                 (double)mid[1], (double)mid[2], refused ? "refused" : "TAKEN");
        ok("a macro can hold MORPH, and what it holds is neither set by hand nor locked", held && mid[1] > 0.02f && mid[0] < 0.004f && mid[2] < 0.004f && refused && fabsf(strip(0)[PS_MORPH] - 0.5f) < 0.001f, d);
    }

    /* ---- every layer a device of its own; the routing the pad's */
    three();
    {
        const int sb = m_lay_slot(T0(), 0, 1);
        const uint32_t idb = T0()->slot[sb].id;
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, -1, -1, -1, SM_TUNE, -1, (int32_t)idb, 0.75f };
        const fd_cmd kl = { FC_PARAM_SET, 0, 0, 0, 0, -1, -1, SM_LEVEL, 3, (int32_t)idb, 0.0f };     /* step 4 locks layer 2's level at nothing */
        fd_reply r;
        const float a0 = T0()->slot[0].p[SM_TUNE];
        int did;
        Cd(FC_PAD_SELECT, 0, -1, 5, 0, 0, 0);
        did = fd_cmd_apply(&k, 0, 0, &r) && fd_cmd_apply(&kl, 0, 0, &r);
        snprintf(d, sizeof d, "set by its id: %s; layer 2's tune %.2f, layer 1's %.2f (was %.2f); the chosen pad is still pad %d, layer %d", did ? "yes" : "NO", (double)T0()->slot[sb].p[SM_TUNE],
                 (double)T0()->slot[0].p[SM_TUNE], (double)a0, T0()->pad_sel + 1, T0()->lay_sel + 1);
        ok("a layer's value is set by its device's id, and no other layer's moves", did && T0()->slot[sb].p[SM_TUNE] == 0.75f && T0()->slot[0].p[SM_TUNE] == a0 && T0()->pad_sel == 5 && T0()->lay_sel == 0, d);
        T0()->slot[sb].p[SM_TUNE] = 0.5f;
        hit(0, 100, 3);
        snprintf(d, sizeof d, "on the step that locks layer 2's level at nothing: A %.3f, B %.4f, C %.3f", (double)g[0], (double)g[1], (double)g[2]);
        ok("a step's lock on one layer's device changes that layer alone", ON(0) && g[1] < 0.004f && ON(2), d);
    }
    sound(1, TONE[3], "LOW");
    strip(0)[PS_CHOKE] = 2, strip(1)[PS_CHOKE] = 2;
    nout = 0, rec(0.4), nout = 0;
    d_note_on(0, 36, 100, 0, 0, 0);
    rec(0.03);
    d_note_on(0, 37, 100, 0, 0, 0);
    rec(0.25);
    g[0] = bin(HZ[0], 0.06, 0.2), g[1] = bin(HZ[1], 0.06, 0.2), g[2] = bin(HZ[2], 0.06, 0.2), g[3] = bin(HZ[3], 0.06, 0.2);
    snprintf(d, sizeof d, "pad 2, of pad 1's choke group, struck 30 ms after it: A %.4f, B %.4f, C %.4f, pad 2's own %.3f", (double)g[0], (double)g[1], (double)g[2], (double)g[3]);
    ok("the routing is the pad's: its choke group silences every layer of it", OFF(0) && OFF(1) && OFF(2) && g[3] > 0.02f, d);
    strip(0)[PS_CHOKE] = 0, strip(1)[PS_CHOKE] = 0;
    Cd(FC_PAD_MUTE, 0, -1, 0, 1, 0, 0);
    hit(0, 100, -1);
    a = OFF(0) && OFF(1) && OFF(2);
    Cd(FC_PAD_MUTE, 0, -1, 0, 0, 0, 0);
    ok("a muted pad's layers all play nothing", a, "");

    /* ---- swapped, copied, cleared */
    three();
    Cd(FC_PAD_SWAP, 0, -1, 0, 9, 0, 0);
    hit(9, 100, -1);
    a = ON(0) && ON(1) && ON(2) && m_lay_n(T0(), 9) == 3 && m_lay_n(T0(), 0) == 1;
    hit(0, 100, -1);
    snprintf(d, sizeof d, "pad 10 now has %d layers and sounds all three: %s; pad 1 has %d and sounds none of them: A %.4f B %.4f", m_lay_n(T0(), 9), a ? "yes" : "NO", m_lay_n(T0(), 0), (double)g[0], (double)g[1]);
    ok("a pad swapped takes its layers with it", a && OFF(0) && OFF(1) && OFF(2), d);
    b = Cd(FC_PAD_COPY, 0, -1, 9, 3, 0, 0);
    hit(3, 100, -1);
    a = ON(0) && ON(1) && ON(2);
    {
        const int s9 = m_lay_slot(T0(), 9, 1), s3 = m_lay_slot(T0(), 3, 1);
        snprintf(d, sizeof d, "layers left out: %d; pad 4 has %d layers and sounds all three: %s; its second layer is in place %d with id %u, pad 10's in place %d with id %u; its sound is a copy of its own: %s", b,
                 m_lay_n(T0(), 3), a ? "yes" : "NO", s3, s3 >= 0 ? (unsigned)T0()->slot[s3].id : 0, s9, s9 >= 0 ? (unsigned)T0()->slot[s9].id : 0,
                 s3 >= 0 && s9 >= 0 && d_sample_data(0, s3) && d_sample_data(0, s3) != d_sample_data(0, s9) ? "yes" : "NO");
        ok("a pad copied is copied with its layers, each a device and a sound of its own", b == 0 && a && m_lay_n(T0(), 3) == 3 && s3 >= FD_NPAD && s3 != s9 && T0()->slot[s3].id && T0()->slot[s3].id != T0()->slot[s9].id
           && d_sample_data(0, s3) && d_sample_data(0, s3) != d_sample_data(0, s9), d);
    }
    {
        const int s3 = m_lay_slot(T0(), 3, 1);
        Cd(FC_PAD_CLEAR, 0, -1, 3, 0, 0, 0);
        hit(3, 100, -1);
        snprintf(d, sizeof d, "pad 4 has %d layer, holds %s, and its second layer's place %d is %s; struck: A %.4f B %.4f C %.4f", m_lay_n(T0(), 3), m_pad_empty(&T0()->slot[3]) ? "nothing" : "SOMETHING", s3,
                 m_slot_pad(T0(), s3) < 0 ? "nobody's" : "STILL A PAD'S", (double)g[0], (double)g[1], (double)g[2]);
        ok("a pad cleared lets go of its layers", m_lay_n(T0(), 3) == 1 && m_pad_empty(&T0()->slot[3]) && m_slot_pad(T0(), s3) < 0 && !d_sample_data(0, s3) && OFF(0) && OFF(1) && OFF(2), d);
    }

    /* ---- taking away */
    three();
    Cd(FC_LAYER, 0, -1, 0, 2, 2, 0);                    /* the third is the one shown */
    Cd(FC_LAYER, 0, -1, 0, 1, 0, 0);                    /* the first is taken away */
    hit(0, 100, -1);
    snprintf(d, sizeof d, "pad 1 has %d layers; its own place now holds %s; the one shown is layer %d, %s; struck: A %.4f B %.3f C %.3f", m_lay_n(T0(), 0), d_sample_name(0, 0), T0()->lay_sel + 1,
             d_sample_name(0, m_cur_slot(T0())), (double)g[0], (double)g[1], (double)g[2]);
    ok("the first layer taken away: the second takes its place, and the one shown stays the one shown", m_lay_n(T0(), 0) == 2 && !strcmp(d_sample_name(0, 0), "B") && !strcmp(d_sample_name(0, m_cur_slot(T0())), "C")
       && OFF(0) && ON(1) && ON(2), d);
    Cd(FC_LAYER, 0, -1, 0, 1, 1, 0), Cd(FC_LAYER, 0, -1, 0, 1, 0, 0);
    for (i = FD_NPAD, a = 0; i < FD_NSLOT; i++)
        a += T0()->slot[i].of != 0 || d_sample_data(0, i) != 0;
    snprintf(d, sizeof d, "pad 1 has %d layer, holding %s; places for further layers still taken or still holding a sound: %d; its routing's id is %u", m_lay_n(T0(), 0), m_pad_empty(&T0()->slot[0]) ? "nothing" : "SOMETHING",
             a, (unsigned)T0()->slot[0].sid);
    ok("the last layer taken away leaves the pad empty, with its routing", m_lay_n(T0(), 0) == 1 && m_pad_empty(&T0()->slot[0]) && !a && T0()->slot[0].sid, d);

    /* ---- the limits */
    w_init();
    Cd(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    for (i = 0, a = 0; i < 9; i++)
        a += Cd(FC_LAYER, 0, -1, 0, 0, 0, 0) >= 0;
    snprintf(d, sizeof d, "nine more asked on pad 1: %d given, the pad has %d; the last was refused with: %s", a, m_lay_n(T0(), 0), g_err);
    ok("a pad holds eight layers", a == 7 && m_lay_n(T0(), 0) == FD_NLAY && g_err[0], d);
    for (i = 1, a = 7; i < FD_NPAD; i++) {
        int j;
        for (j = 0; j < 7; j++)
            a += Cd(FC_LAYER, 0, -1, i, 0, 0, 0) >= 0;
    }
    snprintf(d, sizeof d, "seven more asked on every pad: %d given in all; then refused with: %s", a, g_err);
    ok("a kit holds thirty-two layers past its pads' first, and says so when they are used up", a == FD_NXL && strstr(g_err, "no room"), d);
    Cd(FC_TRACK_TYPE, 0, -1, TY_SYNTH, 0, 0, 0), Cd(FC_TRACK_TYPE, 0, -1, TY_KIT, 0, 0, 0);
    for (i = 0, a = 0; i < FD_NPAD; i++)
        a += m_lay_n(T0(), i) - 1;
    for (i = FD_NPAD; i < FD_NSLOT; i++)
        a += T0()->slot[i].of != 0;
    ok("a track made another kind and a kit again has no layers left over", a == 0, "");

    /* ---- the project's text, and a kit's */
    three();
    strip(0)[PS_MODE] = PM_VEL, strip(0)[PS_FADE] = 0.3f, strip(0)[PS_MORPH] = 0.7f, strip(0)[PS_NOREP] = 0;
    Cd(FC_LAYER, 0, -1, 0, 3, 1, 0.5f), Cd(FC_LAYER, 0, -1, 0, 4, 1, 0.25f), Cd(FC_LAYER, 0, -1, 0, 5, 1, 0.75f), Cd(FC_LAYER, 0, -1, 0, 6, 2, 0.4f), Cd(FC_LAYER, 0, -1, 0, 7, 2, 1);
    Cd(FC_PAD_SOURCE, 0, -1, 64 + 4, SRC_DRUM, 1, 0);   /* pad 5: a drum synth as its second layer */
    Cd(FC_LAYER, 0, -1, 0, 2, 1, 0);                    /* pad 1's second layer is the one shown */
    {
        static fd_project q;
        const fd_track *k = &q.t[0];
        const int sd = m_lay_slot(T0(), 4, 1);
        const float lock_v = 0.33f;
        int same, left = 0;
        char *kit;
        size_t kn;
        m_lock_set(&P.t[0].clip[0], 2, T0()->slot[m_lay_slot(T0(), 0, 2)].id, SM_TUNE, lock_v);
        text = st_to_text(&P, &n);
        a = st_from_text(&q, text, n);
        same = a && m_lay_n(k, 0) == 3 && m_lay_n(k, 4) == 2 && k->lay_sel == 1 && !memcmp(k->lay, T0()->lay, sizeof k->lay);
        for (i = 0; i < FD_NSLOT && same; i++)
            same &= !memcmp(k->slot[i].lay, T0()->slot[i].lay, sizeof k->slot[i].lay) && k->slot[i].of == T0()->slot[i].of && k->slot[i].id == T0()->slot[i].id && k->slot[i].src == T0()->slot[i].src
                && !strcmp(k->slot[i].path, T0()->slot[i].path) && !memcmp(k->slot[i].strip, T0()->slot[i].strip, sizeof k->slot[i].strip);
        snprintf(d, sizeof d, "read back: %s; pad 1 has %d layers, pad 5 has %d, its second a %s in place %d; the one shown: layer %d; pad 1's mode %d, fade %.2f, morph %.2f, no repeat %d; layer 2's level %.2f, range %.2f to %.2f; "
                 "layer 3 muted %d, chance %.2f; every place the same: %s", a ? "yes" : "NO", m_lay_n(k, 0), m_lay_n(k, 4), sd >= 0 && k->slot[sd].src == SRC_DRUM ? "drum synth" : "SAMPLER", sd, k->lay_sel + 1,
                 (int)k->slot[0].strip[PS_MODE], (double)k->slot[0].strip[PS_FADE], (double)k->slot[0].strip[PS_MORPH], (int)k->slot[0].strip[PS_NOREP], (double)k->slot[FD_NPAD].lay[LA_LEVEL],
                 (double)k->slot[FD_NPAD].lay[LA_LO], (double)k->slot[FD_NPAD].lay[LA_HI], (int)k->slot[FD_NPAD + 1].lay[LA_MUTE], (double)k->slot[FD_NPAD + 1].lay[LA_CHANCE], same ? "yes" : "NO");
        ok("the project's text holds a pad's layers, their values and the pad's mode, and reads back the same", same && k->slot[0].strip[PS_MODE] == PM_VEL && sd >= 0 && k->slot[sd].src == SRC_DRUM
           && m_lock_get(&k->clip[0], 2, k->slot[m_lay_slot(k, 0, 2)].id, SM_TUNE) != 0, d);
        free(text);

        kit = st_kit_text(&P, 0, "LAYERED", &kn, 1);
        a = kit && st_kit_parse(kit, kn, &q, &left);
        same = a && !memcmp(k->lay, T0()->lay, sizeof k->lay);
        for (i = 0; i < FD_NSLOT && same; i++)
            same &= !memcmp(k->slot[i].lay, T0()->slot[i].lay, sizeof k->slot[i].lay) && k->slot[i].of == T0()->slot[i].of && k->slot[i].src == T0()->slot[i].src && !strcmp(k->slot[i].path, T0()->slot[i].path);
        snprintf(d, sizeof d, "a kit's text read back: %s, devices left out %d; pad 1 has %d layers, pad 5 has %d; every place the same: %s", a ? "yes" : "NO", left, m_lay_n(k, 0), m_lay_n(k, 4), same ? "yes" : "NO");
        ok("a kit's text holds its pads' layers", same && !left && m_lay_n(k, 0) == 3 && m_lay_n(k, 4) == 2, d);
        if (kit) {                                      /* the kit loaded onto another kit track: its layers are there, as new devices */
            const fd_cmd kl = { FC_KIT_LOAD, 0, 0, 1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            int done;
            Cd(FC_TRACK_TYPE, 1, -1, TY_KIT, 0, 0, 0);
            Cd(FC_MAP, 0, -1, PS_MORPH, 2, (int)T0()->slot[0].sid, 0.2f);
            free(kit), kit = st_kit_text(&P, 0, "LAYERED", &kn, 1);
            done = fd_cmd_apply(&kl, kit, (int)kn, &r);
            for (i = FD_NPAD, b = 0; i < FD_NSLOT; i++)
                b += P.t[1].slot[i].of && (!P.t[1].slot[i].id || P.t[1].slot[i].id == T0()->slot[i].id);
            snprintf(d, sizeof d, "loaded: %s; track 2's pad 1 has %d layers, pad 5 has %d; layers there without an id of their own: %d; its mappings: %d, the first on device %u (pad 1's routing there: %u)", done ? "yes" : "NO",
                     m_lay_n(&P.t[1], 0), m_lay_n(&P.t[1], 4), b, P.t[1].nmap, P.t[1].nmap ? (unsigned)P.t[1].map[0].inst : 0, (unsigned)P.t[1].slot[0].sid);
            ok("a kit loaded brings its layers, as devices of the track it is loaded on", done && m_lay_n(&P.t[1], 0) == 3 && m_lay_n(&P.t[1], 4) == 2 && !b && P.t[1].nmap == 1 && P.t[1].map[0].inst == P.t[1].slot[0].sid, d);
            free(kit);
        }
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
