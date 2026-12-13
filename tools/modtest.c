/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the modulators (docs/DEVICES-PLAN.md 1.2, 3): a track's eight slots, LFO, RANDOM and ENVELOPE, the
 * values that follow them (MAP's layer 3), what follows them when a slot is added, moved or taken out, their file,
 * their undo, and that what follows one is heard. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

char *w_save(void);
static int failed;
static char d[900];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[120];
static int C(int op, int t, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
static int CB(int op, int t, int a, int b, const char *text)
{
    fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, a, b, 0, 0 };
    fd_reply r;
    const int done = fd_cmd_apply(&k, (const uint8_t *)text, (int)strlen(text), &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
#define ADD(tr, kind) C(FC_MOD, tr, 1, -1, kind, 0)
#define SETV(tr, slot, id, v) C(FC_PARAM_SET, tr, id, -1, (int)P.t[tr].id_mod[slot], v)
#define MAP(tr, inst, param, slot, depth) C(FC_MAP, tr, param, ML_MOD + 16 * (slot), (int)(inst), depth)
#define PAD(tr, p, v) C(FC_PAD, tr, p, v, 0, 0)

static float g_pk;                                      /* the loudest sample of the last run */
static void run(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int j;
    g_pk = 0;
    for (i = 0; i < blocks; i++) {
        const float *o = w_render(128);
        for (j = 0; j < 256; j++)
            g_pk = fabsf(o[j]) > g_pk ? fabsf(o[j]) : g_pk;
    }
}
/* the least and the most a slot gives over a time */
static void span(int t, int s, double seconds, float *lo, float *hi)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    *lo = 2, *hi = -2;
    for (i = 0; i < blocks; i++) {
        float v;
        w_render(128);
        v = mods_out(t, s);
        *lo = v < *lo ? v : *lo, *hi = v > *hi ? v : *hi;
    }
}
static void fresh(void)
{
    int t;
    w_init();
    w_new();
    w_bpm(120);
    for (t = 0; t < 4; t++)
        C(FC_TRACK_TYPE, t, TY_SYNTH, 0, 0, 0);
    run(0.05);
}
static int nmod_maps(int t)
{
    int i, n = 0;
    for (i = 0; i < P.t[t].nmap; i++)
        n += P.t[t].map[i].layer == ML_MOD;
    return n;
}

int main(void)
{
    float lo, hi;
    int r;

    /* ---- slots */
    fresh();
    r = ADD(0, MO_LFO);
    ok("an LFO is added to a track's first slot, with an id of its own", r == 0 && P.t[0].mod[0] == MO_LFO && P.t[0].id_mod[0] != 0, g_why);
    ADD(0, MO_RANDOM), ADD(0, MO_ENV);
    snprintf(d, sizeof d, "%d %d %d", P.t[0].mod[0], P.t[0].mod[1], P.t[0].mod[2]);
    ok("three kinds in three slots, in order", m_mod_n(&P.t[0]) == 3 && P.t[0].mod[1] == MO_RANDOM && P.t[0].mod[2] == MO_ENV, d);
    for (r = 0; r < 5; r++)
        ADD(0, MO_LFO);
    r = ADD(0, MO_LFO);
    ok("eight at the most", r == -1000 && m_mod_n(&P.t[0]) == FD_NMOD, g_why);
    ok("a kind that is not one is refused", C(FC_MOD, 1, 1, -1, 9, 0) == -1000, g_why);

    /* ---- LFO */
    fresh();
    ADD(0, MO_LFO), SETV(0, 0, 1, 0);                   /* FREE, at 1 Hz */
    span(0, 0, 1.05, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("an LFO's SINE at 1 Hz goes from -1 to 1 within a second", lo < -0.97f && hi > 0.97f, d);
    SETV(0, 0, 9, 1);                                   /* UP ONLY */
    span(0, 0, 1.05, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("UP ONLY: 0 to 1", lo > -0.01f && lo < 0.03f && hi > 0.97f, d);
    SETV(0, 0, 9, 0), SETV(0, 0, 5, 0.25f);             /* DEPTH 25 % */
    span(0, 0, 1.05, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("DEPTH 25 %: a quarter of the way each way", fabsf(lo + 0.25f) < 0.02f && fabsf(hi - 0.25f) < 0.02f, d);
    SETV(0, 0, 5, 1), SETV(0, 0, 1, 1), SETV(0, 0, 3, 10);     /* CLOCK, 1/8: 4 cycles a second at 120 */
    {
        int crossings = 0;
        long i;
        float was = mods_out(0, 0);
        for (i = 0; i < (long)(FD_SR / 128); i++) {
            float v;
            w_render(128);
            v = mods_out(0, 0);
            crossings += was < 0 && v >= 0;
            was = v;
        }
        snprintf(d, sizeof d, "%d upward crossings in a second", crossings);
        ok("CLOCK at 1/8 and 120 BPM: four cycles a second", crossings == 4, d);
    }
    SETV(0, 0, 1, 0), SETV(0, 0, 0, 4);                 /* FREE, SQUARE */
    span(0, 0, 1.05, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("SQUARE: only the two ends", lo == -1 && hi == 1, d);
    C(FC_MOD, 0, 3, 0, 0, 0);
    span(0, 0, 0.2, &lo, &hi);
    ok("switched off, it gives nothing", lo == 0 && hi == 0, "");
    C(FC_MOD, 0, 3, 0, 1, 0);
    SETV(0, 0, 0, 0), SETV(0, 0, 7, 1), SETV(0, 0, 2, 0.0f);   /* SINE, RETRIGGER NOTE, at its slowest (0.02 Hz) */
    run(2.0);
    PAD(0, 60, 100), run(0.01);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("RETRIGGER NOTE: a note begins its wave again (a sine starts at nothing)", fabsf(mods_out(0, 0)) < 0.02f, d);
    PAD(0, 60, 0), run(0.05);

    /* ---- what follows it is heard */
    fresh();
    ADD(0, MO_LFO), SETV(0, 0, 1, 0), SETV(0, 0, 0, 4), SETV(0, 0, 2, 0.0f);   /* FREE, SQUARE, 0.02 Hz: one way for 25 s */
    r = MAP(0, P.t[0].id_mix, MX_LEVEL, 0, -1.0f);
    ok("the track's fader follows its LFO", r != -1000 && nmod_maps(0) == 1, g_why);
    PAD(0, 60, 100), run(0.05), run(0.3);               /* (past the block the fader slides down in) */
    {
        const float a = g_pk;
        float v[MX_NP];
        memcpy(v, &P.t[0].level, sizeof v);
        md_mod(0, P.t[0].id_mix, v, MX_NP);
        snprintf(d, sizeof d, "LFO %.2f, fader %.2f to %.2f, loudest %.4f", mods_out(0, 0), P.t[0].level, v[MX_LEVEL], a);
        ok("the LFO at its top and a depth of -100 %: the fader held at nothing, and the note is not heard", mods_out(0, 0) > 0.99f && v[MX_LEVEL] == 0 && a < 0.001f, d);
        MAP(0, P.t[0].id_mix, MX_LEVEL, 0, 0.01f * 0);  /* (under a hundredth: taken away) */
        run(0.3);
        snprintf(d, sizeof d, "%.4f, %d left", g_pk, nmod_maps(0));
        ok("the mapping taken away: the note is heard again", g_pk > 0.01f && nmod_maps(0) == 0, d);
    }
    PAD(0, 60, 0), run(0.1);
    /* a synth's cutoff, an effect's and a MIDI effect's values */
    {
        float v[FD_NSYNV], e[FD_INSP];
        C(FC_INSERT_SET, 0, 0, IN_FILTER, 0, 0);
        run(0.02);
        r = MAP(0, P.t[0].id_src, SY_CUT, 0, -0.5f);
        run(0.01);
        memcpy(v, P.t[0].synth, sizeof v);
        md_mod(0, P.t[0].id_src, v, FD_NSYNV);
        snprintf(d, sizeof d, "%.3f to %.3f (%s)", P.t[0].synth[SY_CUT], v[SY_CUT], g_why);
        ok("a synth's cutoff follows it: half way down at the top of the wave, held at nothing", r != -1000 && fabsf(v[SY_CUT] - fmaxf(0, P.t[0].synth[SY_CUT] - 0.5f * mods_out(0, 0))) < 0.01f, d);
        r = MAP(0, P.t[0].id_ins[0], 0, 0, 0.3f);
        run(0.01);
        memcpy(e, P.t[0].insp[0], sizeof e);
        md_mod(0, P.t[0].id_ins[0], e, FD_INSP);
        snprintf(d, sizeof d, "%.3f to %.3f (%s)", P.t[0].insp[0][0], e[0], g_why);
        ok("an effect's value follows it", r != -1000 && e[0] != P.t[0].insp[0][0], d);
        r = MAP(0, P.t[0].id_seq, 0, 0, 0.3f);
        ok("the sequencer's values do not", r == -1000 && strstr(g_why, "reaches"), g_why);
    }

    /* ---- one modulator moved by another, and the slots' order */
    fresh();
    ADD(0, MO_LFO), ADD(0, MO_RANDOM), ADD(0, MO_ENV);
    r = MAP(0, P.t[0].id_mod[2], 7, 0, 0.5f);           /* the LFO moves the ENVELOPE's DEPTH */
    ok("a modulator moves one below it", r != -1000, g_why);
    r = MAP(0, P.t[0].id_mod[0], 5, 2, 0.5f);           /* the ENVELOPE would move the LFO's DEPTH */
    ok("not one above it, and says why", r == -1000 && !strcmp(g_why, "A modulator is moved only by one above it"), g_why);
    r = MAP(0, P.t[0].id_mod[1], 5, 1, 0.5f);
    ok("nor itself", r == -1000 && !strcmp(g_why, "A modulator cannot move itself"), g_why);
    MAP(0, P.t[0].id_mix, MX_PAN, 2, 0.4f);             /* the ENVELOPE moves the pan */
    C(FC_MOD, 0, 2, 2, 0, 0);                           /* the ENVELOPE to the top */
    {
        int pan = -1, dep = -1, i;
        for (i = 0; i < P.t[0].nmap; i++)
            if (P.t[0].map[i].layer == ML_MOD && P.t[0].map[i].inst == P.t[0].id_mix)
                pan = P.t[0].map[i].src;
            else if (P.t[0].map[i].layer == ML_MOD)
                dep = P.t[0].map[i].src;
        snprintf(d, sizeof d, "%d %d %d; pan from slot %d; the depth's %d", P.t[0].mod[0], P.t[0].mod[1], P.t[0].mod[2], pan, dep);
        ok("moved to the top, what follows it goes with it, and the LFO no longer moves the one now above it", P.t[0].mod[0] == MO_ENV && pan == 0 && dep == -1, d);
    }
    C(FC_MOD, 0, 0, 0, 0, 0);                           /* the ENVELOPE taken out */
    snprintf(d, sizeof d, "%d modulators, %d of their mappings", m_mod_n(&P.t[0]), nmod_maps(0));
    ok("taken out, what followed it goes with it", m_mod_n(&P.t[0]) == 2 && P.t[0].mod[0] == MO_LFO && nmod_maps(0) == 0, d);
    C(FC_UNDO, -1, 0, 0, 0, 0);
    snprintf(d, sizeof d, "%d modulators, %d mappings", m_mod_n(&P.t[0]), nmod_maps(0));
    ok("undone: it is back, and what followed it", m_mod_n(&P.t[0]) == 3 && P.t[0].mod[0] == MO_ENV && nmod_maps(0) == 1, d);
    {
        int i, n = 0;
        ADD(1, MO_LFO), ADD(1, MO_LFO), ADD(1, MO_LFO), ADD(1, MO_LFO), ADD(1, MO_LFO);
        for (i = 0; i < 5; i++)
            n += MAP(1, P.t[1].id_src, SY_CUT, i, 0.1f) != -1000;
        ok("four modulators on one value at the most", n == 4 && strstr(g_why, "four"), g_why);
    }

    /* ---- ENVELOPE */
    fresh();
    ADD(0, MO_ENV);                                     /* ADSR 10 ms, 300 ms, sustain 50 %, 500 ms; UP ONLY */
    run(0.1);
    ok("an envelope at rest gives nothing", mods_out(0, 0) == 0, "");
    PAD(0, 60, 100), run(0.012);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("a note: up to its top in its ATTACK", mods_out(0, 0) > 0.95f, d);
    run(0.5);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("held: down to its SUSTAIN", fabsf(mods_out(0, 0) - 0.5f) < 0.01f, d);
    PAD(0, 60, 0), run(0.55);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("let go: down to nothing in its RELEASE", mods_out(0, 0) < 0.001f, d);
    SETV(0, 0, 0, 1), SETV(0, 0, 3, 0.465f);            /* AHR, hold 100 ms */
    PAD(0, 60, 100), run(0.005), PAD(0, 60, 0), run(0.08);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("AHR runs through whatever the key does: still at its top after the key", mods_out(0, 0) > 0.99f, d);
    run(0.7);
    SETV(0, 0, 0, 2), SETV(0, 0, 3, 1);                 /* ADHSR with its HOLD at the top: held while the key is */
    PAD(0, 60, 100), PAD(0, 60, 0), run(2.0);           /* struck and let go in one stretch, with no sound between */
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("ADHSR held: a note let go as soon as struck still falls away", mods_out(0, 0) < 0.001f, d);
    SETV(0, 0, 0, 0), SETV(0, 0, 9, 1);                 /* ADSR, LEGATO */
    PAD(0, 60, 100), run(0.5);
    PAD(0, 64, 100), run(0.012);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("LEGATO: a note over one held does not begin it again", fabsf(mods_out(0, 0) - 0.5f) < 0.01f, d);
    PAD(0, 60, 0), PAD(0, 64, 0), run(0.6);
    SETV(0, 0, 9, 2), SETV(0, 0, 10, 0);                /* LOOP, BOTH WAYS */
    span(0, 0, 2.0, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("LOOP: with no note it runs again and again, and BOTH WAYS rests at -1", lo < -0.99f && hi > 0.99f, d);
    SETV(0, 0, 9, 0), SETV(0, 0, 10, 1), SETV(0, 0, 8, 1);     /* NOTE, UP ONLY, VEL 100 % */
    run(1.5);
    PAD(0, 60, 64), run(0.012);
    snprintf(d, sizeof d, "%.3f", mods_out(0, 0));
    ok("VEL: a note at half strength, half as high", fabsf(mods_out(0, 0) - 64.0f / 127) < 0.03f, d);
    PAD(0, 60, 0), run(0.6);

    /* ---- RANDOM */
    fresh();
    ADD(0, MO_RANDOM), SETV(0, 0, 3, 7);                /* STEP on the CLOCK at 1/4: a new value each half second at 120 */
    {
        int changes = 0;
        long i;
        float was = mods_out(0, 0);
        for (i = 0; i < (long)(2.1 * FD_SR / 128); i++) {
            w_render(128);
            changes += mods_out(0, 0) != was;
            was = mods_out(0, 0);
        }
        snprintf(d, sizeof d, "%d changes in 2 s", changes);
        ok("STEP at 1/4: four new values in a little over two seconds, held between", changes == 4, d);
    }
    SETV(0, 0, 6, 0.3f);                                /* SPREAD 30 % */
    run(0.6);                                           /* (the value held from before goes at the next step) */
    span(0, 0, 4.0, &lo, &hi);
    snprintf(d, sizeof d, "%.3f .. %.3f", lo, hi);
    ok("SPREAD 30 %: never further than that from the middle", lo >= -0.3f && hi <= 0.3f && hi - lo > 0.1f, d);
    SETV(0, 0, 6, 1), SETV(0, 0, 7, 42);                /* SEED 42 */
    {
        float a[8], b[8];
        int i, same = 1;
        q_play(1);
        for (i = 0; i < 8; i++)
            run(0.5), a[i] = mods_out(0, 0);
        q_play(0), run(0.1), q_play(1);
        for (i = 0; i < 8; i++)
            run(0.5), b[i] = mods_out(0, 0), same &= fabsf(a[i] - b[i]) < 1e-6f;
        q_play(0);
        snprintf(d, sizeof d, "%.3f %.3f %.3f / %.3f %.3f %.3f", a[0], a[1], a[2], b[0], b[1], b[2]);
        ok("SEED 42: the same run each time Play starts", same, d);
    }
    SETV(0, 0, 0, 3);                                   /* NOTE */
    {
        float x, y;
        run(0.2), x = mods_out(0, 0), run(0.6);
        ok("NOTE: still, with no note", mods_out(0, 0) == x, "");
        PAD(0, 60, 100), run(0.02), y = mods_out(0, 0), PAD(0, 60, 0), run(0.02);
        snprintf(d, sizeof d, "%.3f then %.3f", x, y);
        ok(".. a new value with each", y != x, d);
    }

    /* ---- the file and a preset */
    fresh();
    ADD(2, MO_LFO), ADD(2, MO_ENV), SETV(2, 1, 1, 0.75f), C(FC_MOD, 2, 3, 0, 0, 0);
    MAP(2, P.t[2].id_mix, MX_PAN, 1, -0.6f);
    {
        size_t tn = 0, pn = 0;
        static fd_project q;                            /* (a project is megabytes: not on the stack) */
        char *text = st_to_text(&P, &tn), *pre;
        const int okread = text && st_from_text(&q, text, tn);
        int i, m = -1;
        for (i = 0; okread && i < q.t[2].nmap; i++)
            if (q.t[2].map[i].layer == ML_MOD)
                m = i;
        snprintf(d, sizeof d, "%d %d, attack %.2f, off %d, mapping %d", okread ? q.t[2].mod[0] : -1, okread ? q.t[2].mod[1] : -1, okread ? q.t[2].modp[1][1] : -1, okread ? q.t[2].modoff : -1, m);
        ok("its modulators, their values, which is off, and what follows them are kept in the project's file",
           okread && q.t[2].mod[0] == MO_LFO && q.t[2].mod[1] == MO_ENV && fabsf(q.t[2].modp[1][1] - 0.75f) < 1e-4f && q.t[2].modoff == 1 && m >= 0
               && q.t[2].map[m].src == 1 && fabsf(q.t[2].map[m].a + 0.6f) < 1e-4f && q.t[2].map[m].inst == q.t[2].id_mix, d);
        free(text);
        pre = st_preset_text(&P, 2, FD_PLACE_MOD + 1, 0, "SLOW ENV", &pn);
        r = pre ? CB(FC_PRESET_LOAD, 3, -1, 0, pre) : -1000;
        snprintf(d, sizeof d, "%d, %d, attack %.2f (%s)", r, P.t[3].mod[0], P.t[3].modp[0][1], g_why);
        ok("a modulator's preset, loaded onto another track", r == FD_PLACE_MOD + 0 && P.t[3].mod[0] == MO_ENV && fabsf(P.t[3].modp[0][1] - 0.75f) < 1e-4f, d);
        free(pre);
    }

    /* ---- what undo and a kit loaded do to the mappings (the second reader's, audit 143) */
    fresh();
    ADD(0, MO_LFO);
    C(FC_INSERT_SET, 0, 0, IN_FILTER, 0, 0);            /* a step of undo .. */
    C(FC_MAP, 0, SY_CUT, ML_RND, (int)P.t[0].id_src, 0.4f);      /* .. then a random source on the cutoff, which is none */
    MAP(0, P.t[0].id_mix, MX_PAN, 0, 0.3f);
    C(FC_UNDO, -1, 0, 0, 0, 0);
    {
        int i, rnd = 0;
        for (i = 0; i < P.t[0].nmap; i++)
            rnd += P.t[0].map[i].layer == ML_RND;
        snprintf(d, sizeof d, "%d random mappings, %d modulator mappings, %d effects", rnd, nmod_maps(0), m_insert_n(&P.t[0]));
        ok("undoing an effect leaves a random source's mapping made since; the modulator's stay", rnd == 1 && nmod_maps(0) == 1 && m_insert_n(&P.t[0]) == 0, d);
    }
    C(FC_TRACK_TYPE, 3, TY_KIT, 0, 0, 0);
    ADD(3, MO_LFO), ADD(3, MO_LFO);
    MAP(3, P.t[3].id_mix, MX_PAN, 0, 0.5f);
    MAP(3, P.t[3].slot[0].id, 0, 0, 0.5f);              /* a pad's first value, which goes with the kit */
    {
        size_t n = 0;
        char *text = st_kit_text(&P, 3, "MODS", &n, 0);
        const fd_cmd k = { (uint16_t)FC_KIT_LOAD, 0, 0, 2, -1, -1, -1, -1, 0, 0, 0 };
        fd_reply r;
        int i, lone = 0;
        snprintf(d, sizeof d, "%s", text && strstr(text, ",3,0,") ? "the text names a modulator" : "none in the text");
        ok("a kit's text holds no modulator's mapping", text && !strstr(text, ",3,0,"), d);
        C(FC_TRACK_TYPE, 2, TY_KIT, 0, 0, 0);
        if (text) fd_cmd_apply(&k, (const uint8_t *)text, (int)n, &r);
        for (i = 0; i < P.t[2].nmap; i++)
            lone += P.t[2].map[i].layer == ML_MOD;
        snprintf(d, sizeof d, "%d modulator mappings on the track with none", lone);
        ok("a kit loaded on a track with no modulators brings none of their mappings", lone == 0, d);
        if (text) {
            const fd_cmd k3 = { (uint16_t)FC_KIT_LOAD, 0, 0, 3, -1, -1, -1, -1, 0, 0, 0 };
            fd_cmd_apply(&k3, (const uint8_t *)text, (int)n, &r);
        }
        snprintf(d, sizeof d, "%d modulators, %d of their mappings", m_mod_n(&P.t[3]), nmod_maps(3));
        ok("a kit loaded keeps what the modulators move on the mix", m_mod_n(&P.t[3]) == 2 && nmod_maps(3) == 1 && m_map_find_mod(&P.t[3], P.t[3].id_mix, MX_PAN, 0) >= 0, d);
        free(text);
    }

    /* ---- a rack (docs/DEVICES-PLAN.md 1.3): a synth's chain with its MIDI effect, modulators and macros, and every
     * mapping between them, each device by its place */
    fresh();
    C(FC_INSERT_SET, 0, 0, IN_FILTER, 0, 0);
    C(FC_MIDI_FX, 0, 1, -1, MZ_TRANSPOSE, 0);
    C(FC_MIDI_FX, 0, 1, -1, MZ_CHORD, 0);
    P.t[0].mblob[1][0] = 5, P.t[0].mblob[1][1] = 9;     /* a chord of its own, beside its values */
    ADD(0, MO_LFO), ADD(0, MO_RANDOM);
    MAP(0, P.t[0].id_src, SY_CUT, 0, 0.4f);            /* the LFO on the cutoff */
    MAP(0, P.t[0].id_mod[1], 5, 0, 0.3f);               /* .. and on the RANDOM's depth */
    C(FC_MACRO, 0, 0, 1, 4, 0);                         /* four macros, the second at 70 % holding the LFO's depth */
    C(FC_MACRO, 0, 1, 0, 0, 0.7f);
    C(FC_MAP, 0, 5, ML_MAC + 16 * 1, (int)P.t[0].id_mod[0], 0.5f);
    {
        size_t n = 0;
        char *text = st_kit_text(&P, 0, "RACK", &n, 1);
        const fd_cmd k = { (uint16_t)FC_PRESET_LOAD, 0, 0, 1, -1, -1, -1, -1, 1, 0, 0 };
        fd_reply r;
        int took = 0, undone;
        memset(&r, 0, sizeof r);
        took = text && strstr(text, "\"rack\":1") && fd_cmd_apply(&k, (const uint8_t *)text, (int)n, &r);
        snprintf(d, sizeof d, "loaded %d (%s): MIDI effect %d, %d modulators, %d macros (the second %.2f), cutoff %d, depth %d, macro %d, %d effects", took, r.err, P.t[1].mfx[0], m_mod_n(&P.t[1]), P.t[1].nmac, P.t[1].mac[1],
                 m_map_find_mod(&P.t[1], P.t[1].id_src, SY_CUT, 0), m_map_find_mod(&P.t[1], P.t[1].id_mod[1], 5, 0), m_map_find(&P.t[1], P.t[1].id_mod[0], 5, ML_MAC), m_insert_n(&P.t[1]));
        ok("a synth's rack brings its MIDI effect, modulators, macros and what they map onto another synth track", took && P.t[1].mfx[0] == MZ_TRANSPOSE && m_mod_n(&P.t[1]) == 2 && P.t[1].nmac == 4 && fabsf(P.t[1].mac[1] - 0.7f) < 1e-3f
           && m_map_find_mod(&P.t[1], P.t[1].id_src, SY_CUT, 0) >= 0 && m_map_find_mod(&P.t[1], P.t[1].id_mod[1], 5, 0) >= 0 && m_map_find(&P.t[1], P.t[1].id_mod[0], 5, ML_MAC) >= 0 && m_insert_n(&P.t[1]) == 1, d);
        snprintf(d, sizeof d, "%d %d %d", P.t[1].mfx[1], P.t[1].mblob[1][0], P.t[1].mblob[1][1]);
        ok(".. a MIDI effect's own data with it", P.t[1].mfx[1] == MZ_CHORD && P.t[1].mblob[1][0] == 5 && P.t[1].mblob[1][1] == 9, d);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        undone = P.t[1].mfx[0] == MZ_NONE && m_mod_n(&P.t[1]) == 0 && P.t[1].nmac == 8 && P.t[1].nmap == 0;
        snprintf(d, sizeof d, "MIDI effect %d, %d modulators, %d macros, %d mappings", P.t[1].mfx[0], m_mod_n(&P.t[1]), P.t[1].nmac, P.t[1].nmap);
        ok("undo takes the rack off whole", undone, d);
        if (text) {                                     /* a chain saved before racks were: the track's MIDI effects and modulators stay, with what they move on what stays */
            char *rk = strstr(text, "\"rack\":1");
            const fd_cmd k2 = { (uint16_t)FC_PRESET_LOAD, 0, 0, 2, -1, -1, -1, -1, 1, 0, 0 };
            if (rk)
                memcpy(rk, "\"rock\"", 6);
            ADD(2, MO_ENV);
            MAP(2, P.t[2].id_mix, MX_PAN, 0, 0.5f);
            C(FC_MAP, 2, MX_LEVEL, ML_MAC, (int)P.t[2].id_mix, 0.5f);      /* .. and its own macro on the fader, which stays as well */
            fd_cmd_apply(&k2, (const uint8_t *)text, (int)n, &r);
            snprintf(d, sizeof d, "modulator %d, %d of its mappings, MIDI effect %d, cutoff %d, %d effects", P.t[2].mod[0], nmod_maps(2), P.t[2].mfx[0], m_map_find_mod(&P.t[2], P.t[2].id_src, SY_CUT, 0), m_insert_n(&P.t[2]));
            ok("an older chain leaves the track's modulators, MIDI effects and macros, and brings its effects", m_mod_n(&P.t[2]) == 1 && P.t[2].mod[0] == MO_ENV && nmod_maps(2) == 1 && P.t[2].mfx[0] == MZ_NONE
               && m_map_find_mod(&P.t[2], P.t[2].id_src, SY_CUT, 0) < 0 && m_insert_n(&P.t[2]) == 1 && m_map_find(&P.t[2], P.t[2].id_mix, MX_LEVEL, ML_MAC) >= 0, d);
        }
        free(text);
    }
    C(FC_TRACK_TYPE, 3, TY_KIT, 0, 0, 0);               /* a kit's rack: its modulator on a pad */
    C(FC_TRACK_TYPE, 2, TY_KIT, 0, 0, 0);
    ADD(3, MO_LFO);
    MAP(3, P.t[3].slot[0].id, 0, 0, 0.5f);
    {
        size_t n = 0;
        char *text = st_kit_text(&P, 3, "KRACK", &n, 1);
        const fd_cmd k = { (uint16_t)FC_KIT_LOAD, 0, 0, 2, -1, -1, -1, -1, 1, 0, 0 };
        fd_reply r;
        if (text)
            fd_cmd_apply(&k, (const uint8_t *)text, (int)n, &r);
        snprintf(d, sizeof d, "%d modulators, pad %d", m_mod_n(&P.t[2]), m_map_find_mod(&P.t[2], P.t[2].slot[0].id, 0, 0));
        ok("a kit's rack brings its modulator and what it moves on a pad", m_mod_n(&P.t[2]) == 1 && m_map_find_mod(&P.t[2], P.t[2].slot[0].id, 0, 0) >= 0, d);
        free(text);
    }
    {   /* a value a macro holds stays where the macro says after undo, and after a preset of the same instrument (review A4) */
        float u, pl;
        size_t pn = 0;
        char *pre;
        fresh();
        C(FC_PARAM_SET, 0, SY_CUT, -1, (int)P.t[0].id_src, 0.2f);
        C(FC_MAP, 0, SY_CUT, ML_MAC + 16 * 0, (int)P.t[0].id_src, 0.6f);      /* macro 1: cutoff 0.2 to 0.8 */
        C(FC_MACRO, 0, 0, 0, 0, 0.0f);
        C(FC_INSERT_SET, 0, 0, IN_FILTER, 0, 0);        /* a step of undo, kept with the macro at 0 */
        C(FC_MACRO, 0, 0, 0, 0, 1.0f);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        u = P.t[0].synth[SY_CUT];
        fresh();
        C(FC_PARAM_SET, 0, SY_CUT, -1, (int)P.t[0].id_src, 0.33f);
        pre = st_preset_text(&P, 0, -1, 0, "CUT33", &pn);
        C(FC_PARAM_SET, 0, SY_CUT, -1, (int)P.t[0].id_src, 0.2f);
        C(FC_MAP, 0, SY_CUT, ML_MAC + 16 * 0, (int)P.t[0].id_src, 0.6f);
        C(FC_MACRO, 0, 0, 0, 0, 1.0f);
        if (pre)
            CB(FC_PRESET_LOAD, 0, -1, 0, pre);
        pl = P.t[0].synth[SY_CUT];
        free(pre);
        snprintf(d, sizeof d, "macro at 1.00 holding cutoff 0.2 to 0.8: after undo %.3f, after a preset %.3f", u, pl);
        ok("a value a macro holds is where the macro says after undo and after a preset of the same instrument", fabsf(u - 0.8f) < 1e-4f && fabsf(pl - 0.8f) < 1e-4f, d);
    }
    {   /* RETRIGGER BAR follows the song's bars, counted from Play, though the clock ran on while it was stopped (review B1) */
        float o0, o1;
        fresh();
        ADD(0, MO_LFO), SETV(0, 0, 3, 3), SETV(0, 0, 7, 2), SETV(0, 0, 0, 3);        /* 1 BAR, BAR, RAMP */
        run(0.7);
        w_play(1), w_render(128);
        o0 = mods_out(0, 0);
        run(2.0 - 128.0 / FD_SR), w_render(128);
        o1 = mods_out(0, 0);
        w_play(0);
        snprintf(d, sizeof d, "a rising ramp a bar long: at Play %.3f, a block into the second bar %.3f", o0, o1);
        ok("RETRIGGER BAR begins the LFO at Play and at each of the song's bars", o0 < -0.98f && o1 < -0.98f, d);
    }
    {   /* a track copied: its modulators are its own, with ids of their own, and its mappings follow them (review B2) */
        fd_inst in;
        fresh();
        ADD(0, MO_LFO), ADD(0, MO_ENV);
        MAP(0, P.t[0].id_mod[1], 7, 0, 0.3f);
        C(FC_TRACK_COPY, 1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "track 1's modulators %u %u, the copy's %u %u; the copy's mapping onto %u", P.t[0].id_mod[0], P.t[0].id_mod[1], P.t[1].id_mod[0], P.t[1].id_mod[1], P.t[1].nmap ? P.t[1].map[0].inst : 0);
        ok("a track copied gives its modulators new ids, and its mappings follow them", P.t[1].id_mod[0] && P.t[1].id_mod[1] && P.t[1].id_mod[0] != P.t[0].id_mod[0] && P.t[1].id_mod[1] != P.t[0].id_mod[1]
           && P.t[1].nmap == 1 && P.t[1].map[0].inst == P.t[1].id_mod[1] && r_find(&P, 1, P.t[1].id_mod[0], &in), d);
    }
    {   /* a seeded DRIFT is the same run whatever the size of the blocks (review B3) */
        float o[2];
        int k2, bs;
        for (k2 = 0; k2 < 2; k2++) {
            long f;
            bs = k2 ? 48 : 128;
            fresh();
            ADD(0, MO_RANDOM), SETV(0, 0, 0, 2), SETV(0, 0, 7, 42), SETV(0, 0, 3, 13);
            w_play(1);
            for (f = 0; f < 344 * 384; f += bs)          /* (the same frames in all: 3 s, near enough) */
                w_render(bs);
            o[k2] = mods_out(0, 0);
            w_play(0);
        }
        snprintf(d, sizeof d, "after 3 s in blocks of 128: %.5f; of 48: %.5f", o[0], o[1]);
        ok("a seeded DRIFT gives the same run in blocks of any size", fabsf(o[0] - o[1]) < 1e-4f, d);
    }
    {   /* a modulator taken out and brought back by undo brings back a macro's mapping onto it too (review B4) */
        int had, back;
        fresh();
        ADD(0, MO_LFO), ADD(0, MO_ENV);
        MAP(0, P.t[0].id_mix, MX_PAN, 0, 0.3f);
        C(FC_MAP, 0, 5, ML_MAC, (int)P.t[0].id_mod[0], -0.5f);       /* macro 1 holds the LFO's depth */
        had = P.t[0].nmap;
        C(FC_MOD, 0, 0, 0, 0, 0);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        back = m_map_find(&P.t[0], P.t[0].id_mod[0], 5, ML_MAC);
        snprintf(d, sizeof d, "%d mappings before, %d after the LFO was taken out and undone; the macro's onto its depth: %s", had, P.t[0].nmap, back >= 0 ? "back" : "lost");
        ok("undo of a modulator taken out brings back a macro's mapping onto it", had == 2 && P.t[0].nmap == 2 && back >= 0, d);
    }
    {   /* RANDOM and EXPRESSION reach what a modulator reaches: an effect, the mix (docs/DEVICES-PLAN.md 1.2, review B6) */
        float mx[MX_NP], fx[FD_INSP], was;
        int okw, okr, m1, m2;
        fresh();
        C(FC_INSERT_SET, 0, 0, IN_FILTER, 0, 0);
        m1 = C(FC_MAP, 0, MX_PAN, ML_EXP + 16 * XS_WHEEL, (int)P.t[0].id_mix, 0.4f);          /* the mod wheel moves the pan */
        m2 = C(FC_MAP, 0, 0, ML_RND + 16 * 0, (int)P.t[0].id_ins[0], 0.5f);                    /* RND 1 moves the filter's first value */
        C(FC_MAP, 0, SY_CUT, ML_RND + 16 * 0, (int)P.t[0].id_src, 0.5f);                       /* .. and the instrument's cutoff */
        md_expr_set(0, XS_WHEEL, 1.0f);
        PAD(0, 60, 100), run(0.05), PAD(0, 60, 0), run(0.05);
        memcpy(mx, &P.t[0].level, sizeof mx);
        was = mx[MX_PAN];
        okw = md_mod(0, P.t[0].id_mix, mx, MX_NP) && fabsf(mx[MX_PAN] - (was + 0.4f > 1 ? 1 : was + 0.4f)) < 1e-4f;
        memcpy(fx, P.t[0].insp[0], sizeof fx);
        okr = md_mod(0, P.t[0].id_ins[0], fx, FD_INSP) && fabsf(fx[0] - P.t[0].insp[0][0] - 0.5f * md_far_rnd(0, 0)) < 1e-4f && md_far_rnd(0, 0) == md_rolled(0, 0)[0];
        md_expr_set(0, XS_WHEEL, 0);
        snprintf(d, sizeof d, "mapped: %d %d; pan %.2f with the wheel up (was %.2f); the filter's value %.3f (was %.3f), RND 1 %.3f for the effect and %.3f for the instrument",
                 m1, m2, mx[MX_PAN], was, fx[0], P.t[0].insp[0][0], md_far_rnd(0, 0), md_rolled(0, 0)[0]);
        ok("the mod wheel moves the mix, and a random source an effect, with the instrument's number for the note", m1 != -1000 && m2 != -1000 && okw && okr, d);
    }
    {   /* a project's file: a macro's name of twelve letters, and its mappings held to what may be made here (review B6) */
        char *txt, *copy = 0, *at, extra[200];
        const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        int was;
        fresh();
        ADD(0, MO_LFO);
        C(FC_MACRO, 0, 0, 2, 0, 0);
        CB(FC_MACRO, 0, 0, 2, "TWELVELETTER");
        MAP(0, P.t[0].id_src, SY_CUT, 0, 0.5f);
        C(FC_MAP, 0, SY_RES, ML_MAC + 16 * 0, (int)P.t[0].id_src, 0.5f);
        was = P.t[0].nmap;
        txt = w_save();
        snprintf(extra, sizeof extra, "[99999,%d,2,0,0,0,1],[%u,%d,3,6,0,0.5,0],[%u,%d,2,40,0,0,1],[%u,%d,1,9,0,0.5,0],[%u,%d,2,0,0,0,1],",
                 SY_CUT, P.t[0].id_src, SY_CUT, P.t[0].id_src, SY_CUT, P.t[0].id_src, SY_CUT, P.t[0].id_src, SY_RES);
        if (txt && (at = strstr(txt, "\"maps\":[")) && (copy = malloc(strlen(txt) + sizeof extra))) {
            at += 8;
            memcpy(copy, txt, (size_t)(at - txt)), strcpy(copy + (at - txt), extra), strcat(copy, at);
            w_new();
            fd_cmd_apply(&k2, (const uint8_t *)copy, (int)strlen(copy), &r);
        }
        snprintf(d, sizeof d, "%d mappings made, %d read back with five bad ones added (onto no device, from no modulator, from macro 41, from no hand, one twice); the macro's name \"%s\"",
                 was, P.t[0].nmap, P.t[0].macname[0]);
        ok("a project's mappings are held to what may be made when it is read, and a macro's name keeps its twelve letters", copy && was == 2 && P.t[0].nmap == 2
           && m_map_find_mod(&P.t[0], P.t[0].id_src, SY_CUT, 0) >= 0 && m_map_find(&P.t[0], P.t[0].id_src, SY_RES, ML_MAC) >= 0 && !strcmp(P.t[0].macname[0], "TWELVELETTER"), d);
        free(copy);
    }
    {   /* CLEAR in a macro's list: it lets go of all it holds, each value back at its MIN as when one is taken away (audit
         * 80), and another macro's stay (review B6) */
        float cut, lo;
        int n0, cleared;
        fresh();
        C(FC_MACRO, 0, 0, 0, 0, 0.8f);
        C(FC_MAP, 0, SY_CUT, ML_MAC + 16 * 0, (int)P.t[0].id_src, 0.5f);
        C(FC_MAP, 0, SY_RES, ML_MAC + 16 * 0, (int)P.t[0].id_src, 0.5f);
        C(FC_MAP, 0, SY_ENV, ML_MAC + 16 * 1, (int)P.t[0].id_src, 0.5f);
        cut = P.t[0].synth[SY_CUT], n0 = P.t[0].nmap, lo = P.t[0].map[m_map_find(&P.t[0], P.t[0].id_src, SY_CUT, ML_MAC)].a;
        cleared = C(FC_MACRO, 0, 0, 3, 0, 0);
        snprintf(d, sizeof d, "%d mappings, %d after CLEAR (%d); cutoff %.3f before, %.3f after (its MIN %.3f); %s", n0, P.t[0].nmap, cleared, cut, P.t[0].synth[SY_CUT], lo, g_why);
        ok("CLEAR takes a macro's mappings away, each value back at its MIN, and leaves another macro's mappings be", cleared != -1000 && n0 == 3 && P.t[0].nmap == 1
           && m_map_find(&P.t[0], P.t[0].id_src, SY_ENV, ML_MAC) >= 0 && cut > lo + 0.1f && fabsf(P.t[0].synth[SY_CUT] - lo) < 1e-5f, d);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
