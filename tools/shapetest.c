/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the notes that bend (docs/M0-AUDIT.md 809): the line against the mock-up's own sums, a shaped note against the
 * same bend by the whole track on every instrument, chords that glide round and round, when they land, where the next
 * chord is struck all the same, everything that can happen in the middle of a glide, the file, every way to copy a note,
 * MIDI out as MPE message for message, and the mapping a first pressure makes. No sound card.
 *
 *   node tools/shapemodel.mjs | fd-shapetest DIR [part ..]     DIR: an empty folder, to write MULTI's and ZONES' sound into.
 *   A part is one of main's PARTS, or `rest`: all but the four that take seconds, which the Makefile runs side by side */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badrec.h"
#include "device.h"
#include "glide.h"
#include "multi.h"
#include "june.h"
#include "scenes.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
#define C(op, t, a, b, d, v) K(op, t, -1, -1, a, b, d, v)
#define CC(op, t, c, a, b, d, v) K(op, t, c, -1, a, b, d, v)
#define SAMPLER -1
static const char *DIR;

/* ------------------------------------------------------------------ what is struck, what lands, and what went out */
#define NHIT 8192
typedef struct { int64_t tick; int t, pitch; } hit;
static hit ST[NHIT], LA[NHIT];
static int nst, nla;
static void tap(int t, int pitch, int vel, int64_t tick)
{
    (void)vel;
    if (nst < NHIT)
        ST[nst++] = (hit){ tick, t, pitch };
}
static float LEFT;                                      /* the furthest any was from its pitch, at the end of the stretch before it landed */
static void tap_land(int t, int pitch, int64_t tick)
{
    fd_shnow o[16];
    const int n = q_shapes(t, o);
    int i;
    for (i = 0; i < n; i++)
        if (o[i].come && o[i].now == pitch && o[i].x < 0.5f && fabsf(o[i].bend) > LEFT)
            LEFT = fabsf(o[i].bend);
    if (nla < NHIT)
        LA[nla++] = (hit){ tick, t, pitch };
}
static int8_t OUTN[FD_NT][16][128];                     /* notes out as MIDI: begun and not ended, by channel and key */
static int nout_bad, nmsg;
static fd_mev MSG[4096];
static void watch_reset(void)
{
    nst = nla = nmsg = nout_bad = 0, LEFT = 0;
    memset(OUTN, 0, sizeof OUTN);
}
static float LOUD;                                      /* the loudest sample since it was put to nothing */
static uint32_t HEARD;                                  /* .. and a sum of all of them, to the last bit */
static void watch(void)
{
    fd_mev m[256];
    int i, k, n;
    while ((n = q_midi_out_take(m, 256)) > 0)
        for (i = 0; i < n; i++) {
            const int st = m[i].st & 0xF0, ch = m[i].st & 15;
            if (m[i].st >= 0xF0)
                continue;
            if (nmsg < 4096)
                MSG[nmsg++] = m[i];
            if (st == 0x90 && m[i].d2)
                nout_bad += OUTN[m[i].t & 7][ch][m[i].d1] != 0, OUTN[m[i].t & 7][ch][m[i].d1] = 1;
            else if (st == 0x90 || st == 0x80)
                OUTN[m[i].t & 7][ch][m[i].d1] = 0;
            else if (st == 0xB0 && m[i].d1 == 123)
                for (k = 0; k < FD_NT; k++)             /* (it ends every note on that channel, whoever's) */
                    memset(OUTN[k][ch], 0, 128);
        }
}
static int outs_on(void)
{
    int n = 0;
    const int8_t *p = &OUTN[0][0][0];
    size_t i;
    for (i = 0; i < sizeof OUTN; i++)
        n += p[i];
    return n;
}
static void frames(int n, int bs)
{
    for (; n > 0; n -= bs) {
        const float *o;
        int i;
        mu_service(), o = w_render(bs);
        for (i = 0; i < bs * 2; i++) {
            uint32_t w;
            memcpy(&w, &o[i], 4), HEARD = (HEARD ^ w) * 16777619u;
            LOUD = fabsf(o[i]) > LOUD ? fabsf(o[i]) : LOUD;
        }
        watch();
    }
}
static int64_t T0;
static double pos(void) { return (double)(Q.tick - T0) / FD_STEP; }
static void upto(double p) { while (pos() < p) frames(32, 32); }

/* ------------------------------------------------------------------ setting a track up */
static void sine(int t)
{
    static char blob[24 + 4 * FD_SR * 3];
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, (int8_t)t, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    int i;
    snprintf(blob, 24, "SINE");
    for (i = 0; i < FD_SR * 3; i++) {
        const float v = 0.5f * (float)sin(2 * M_PI * 261.6255653 * i / FD_SR);
        memcpy(blob + 24 + 4 * i, &v, 4);
    }
    fd_cmd_apply(&k, blob, (int)sizeof blob, &r);
}
static void wav(const char *path)
{
    const int n = FD_SR * 3, bytes = n * 2;
    uint8_t h[44] = "RIFF....WAVEfmt ";
    FILE *f = fopen(path, "wb");
    int i;
    if (!f)
        return;
#define W32(p, v) ((p)[0] = (uint8_t)(v), (p)[1] = (uint8_t)((v) >> 8), (p)[2] = (uint8_t)((v) >> 16), (p)[3] = (uint8_t)((v) >> 24))
    W32(h + 4, 36 + bytes), W32(h + 16, 16), h[20] = 1, h[22] = 1, W32(h + 24, FD_SR), W32(h + 28, FD_SR * 2), h[32] = 2, h[34] = 16;
    memcpy(h + 36, "data", 4), W32(h + 40, bytes);
    fwrite(h, 1, 44, f);
    for (i = 0; i < n; i++) {
        const int16_t v = (int16_t)(16000 * sin(2 * M_PI * 261.6255653 * i / FD_SR));
        fputc(v & 255, f), fputc((v >> 8) & 255, f);
    }
    fclose(f);
}
static void engine(int t, int e)
{
    char p[700], s[900];
    if (e == SAMPLER) {
        C(FC_TRACK_TYPE, t, TY_SAMPLER, 0, 0, 0), sine(t);
        w_set(t, DV_SOUND, SM_MODE, 1), w_set(t, DV_SOUND, SM_LOOP, 1);
        return;
    }
    C(FC_TRACK_TYPE, t, TY_SYNTH, 0, 0, 0), C(FC_ENGINE, t, e, 0, 0, 0);
    if (e == EN_ELASTI)
        sine(t);
    if (e == EN_MULTI) {
        const fd_cmd k = { FC_PAD_FILE, 0, 0, (int8_t)t, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        FILE *f;
        snprintf(s, sizeof s, "%s/sine.sfz", DIR);
        if ((f = fopen(s, "w")))
            fputs("<region> sample=sine.wav lokey=0 hikey=127 pitch_keycenter=60 loop_mode=loop_continuous loop_start=441 loop_end=88199\n", f), fclose(f);
        fd_cmd_apply(&k, s, (int)strlen(s), &r);
        mu_follow(), frames(2048, 128), mu_follow();
    }
    if (e == EN_ZONES) {
        const fd_cmd k = { FC_ZONE, 0, 0, (int8_t)t, -1, -1, -1, 1, 0, 127, 0 };
        fd_reply r;
        snprintf(p, sizeof p, "%s/sine.wav", DIR);
        fd_cmd_apply(&k, p, (int)strlen(p), &r);
        C(FC_ZONE, t, 0, 0, ZF_ROOT, 60), C(FC_ZONE, t, 0, 0, ZF_LOOP, 1), C(FC_ZONE, t, 0, 0, ZF_LE, 1);
        mu_follow(), frames(2048, 128), mu_follow();
    }
    if (e == EN_SUB)                                    /* (a sound that holds as long as its key) */
        w_set(t, DV_SOUND, SY_AS, 1);
}
static void fresh(int e)
{
    srand(1), w_init(), w_new(), w_bpm(120), w_master(0.5f);
    engine(0, e), CC(FC_CLIP_OP, 0, 0, 0, 0, 0, 0), CC(FC_CLIP_LEN, 0, 0, 16, 0, 0, 0);
    q_tap = tap, q_tap_land = tap_land, watch_reset(), LOUD = 0;
}
static void note(int t, int c, int step, int pitch, int len) { CC(FC_NOTE_PUT, t, c, step, pitch, 100, (float)(len * FD_SUB)); }     /* (len: in steps) */
static int shape(int t, int c, int step, int pitch, int d, float v) { return CC(FC_NOTE_SHAPE, t, c, step, pitch, d, v); }
static void next_on(int t, int c, int step) { shape(t, c, step, -1, NB_NEXT, 1); }
static void go(void) { C(FC_LAUNCH, 0, 1, 0, 0, 0), K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0), w_play(1), T0 = q_grid0(), watch_reset(); }
/* a step's chord. p: its pitches, 0 ends it */
static void chord(int step, int a, int b, int c, int len) { note(0, 0, step, a, len); if (b) note(0, 0, step, b, len); if (c) note(0, 0, step, c, len); }

/* everything of track t's is let go: no place holds a note, no pitch sounds; and at rest, nothing told of a bend */
static int g_ring;                                      /* (what rings on keeps its bend some seconds: not asked) */
static const char *left_on(int t)
{
    static char why[200];
    float nb[FD_NEACH], np[FD_NEACH];
    int p, n = 0, c;
    for (p = 0; p < 128; p++)
        n += z_key(t, p) >= 0;
    why[0] = 0;
    if (gl_on[t] || gl_air[t] || n)
        snprintf(why, sizeof why, "track %d: %d places hold a note, %d in the air, %d pitches sound", t + 1, gl_on[t], gl_air[t], n);
    md_each_row(t, nb, np);
    for (c = FD_SEQCH; c < FD_NEACH && !why[0] && !g_ring; c++) {
        int b = 8192, q = 0;
        z_each_at(t, c, &b, &q);
        if (b != 8192 || q)
            snprintf(why, sizeof why, "track %d: place %d is told of a bend of %d, a pressure of %d", t + 1, c, b - 8192, q);
    }
    for (p = 0; p < FD_NMFX && !why[0]; p++) {
        uint8_t o[FD_ZMON];
        for (c = n = 0; c < 16 && z_monitor(t, p, o); c++)
            n += o[16 + c] != 0;
        if (n || (P.t[t].mfx[p] == MZ_HSCOPE && z_view(t, p, o) && (o[1] & 2)))
            snprintf(why, sizeof why, "track %d: its MIDI effect %d still shows a note", t + 1, p + 1);
    }
    return why[0] ? why : 0;
}
static const char *all_off(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (left_on(t))
            return left_on(t);
    if (outs_on() || nout_bad)
        return "a note out as MIDI has no end, or was begun twice";
    return 0;
}

/* ------------------------------------------------------------------ 1: the line and the pairs, against the mock-up's */
static void model(void)
{
    char d[300];
    int n = 0, k, i, bad = 0, badp = 0, badw = 0, chords = 0;
    double worst = 0, wp = 0;
    if (scanf("%d", &n) != 1)
        n = 0;
    for (k = 0; k < n; k++) {
        fd_shape s = { 0 };
        int v[8], na, nb;
        double end;
        uint8_t A[8], B[8], to[8];
        for (i = 0; i < 8; i++)
            if (scanf("%d", &v[i]) != 1)
                return ok("the mock-up's numbers are read", 0, "");
        m_sh_set(&s, NB_START, (float)v[0] / 10), m_sh_set(&s, NB_IN, (float)v[1]), m_sh_set(&s, NB_OUT, (float)v[2]), m_sh_set(&s, NB_END, (float)v[3] / 10);
        m_sh_set(&s, NB_NEXT, (float)v[4]), m_sh_set(&s, NB_CURVE, (float)v[5]), m_sh_set(&s, NB_PRESS0, (float)v[6]), m_sh_set(&s, NB_PRESS1, (float)v[7]);
        if (scanf("%lf %d", &end, &na) != 2)
            return;
        for (i = 0; i < na; i++)
            if (scanf("%hhu", &A[i]) != 1)
                return;
        if (scanf("%d", &nb) != 1)
            return;
        for (i = 0; i < nb; i++)
            if (scanf("%hhu", &B[i]) != 1)
                return;
        m_sh_pairs(A, na, B, nb, to);
        for (i = 0; i < na; i++) {
            int w;
            if (scanf("%d", &w) != 1)
                return;
            chords += i == 0, badw += w != to[i];
        }
        for (i = 0; i < 12; i++) {
            double x, b, p;
            int come;
            if (scanf("%lf %d %lf %lf", &x, &come, &b, &p) != 4)
                return;
            {
                const double eb = fabs((double)m_sh_bend(&s, (float)x, (float)end, come) - b), ep = fabs((double)m_sh_press(&s, (float)x) - p);
                worst = eb > worst ? eb : worst, wp = ep > wp ? ep : wp, bad += eb > 0.01, badp += ep > 0.001;
            }
        }
    }
    snprintf(d, sizeof d, "%d shapes, %d places on them; at most %.5f semitones apart, pressure %.6f", n, n * 12, worst, wp);
    ok("the line is the mock-up's", n >= 2000 && !bad && !badp, d);
    snprintf(d, sizeof d, "%d chords of 1 to 8 notes to another, %d notes go elsewhere", chords, badw);
    ok("who goes to whom is the mock-up's", chords == n && !badw, d);
}

/* ------------------------------------------------------------------ 2: four chords, all to the next, round and round */
static void loop(void)
{
    static const int BS[4] = { 32, 37, 128, 512 };
    static const float BPM[3] = { 90, 141.7f, 300 };
    static const int CH[4][3] = { { 60, 63, 67 }, { 56, 60, 65 }, { 58, 65, 70 }, { 62, 67, 70 } };
    char d[300];
    int b, q, bad = 0, restruck = 0, gap = 0, rounds = 0;
    double drift = 0;
    const char *why = 0;
    for (q = 0; q < 3; q++)
        for (b = 0; b < 4; b++) {
            int k, s, last = -1;
            fresh(EN_SUB), w_bpm(BPM[q]);
            K(FC_CLIP_LEN, 0, 0, -1, 4, 0, 0, 0);
            for (s = 0; s < 4; s++)
                chord(s, CH[s][0], CH[s][1], CH[s][2], 6), next_on(0, 0, s);
            K(FC_DEVICE_POWER, 0, -1, -1, 0, 1, 0, 0);
            go(), LOUD = 0;
            while (pos() < 800) {                       /* 200 times round */
                fd_shnow o[16];
                const double p = pos(), f = p - floor(p);
                const int at = (int)p & 3;
                LOUD = 0, frames(BS[b], BS[b]);
                if (f < 0.4 && p > 1 && (int)p != last) {      /* early in a step: each voice stands on its chord's pitch */
                    float nb[FD_NEACH], np[FD_NEACH];
                    const int n = q_shapes(0, o);
                    int in = 0, j;
                    last = (int)p;
                    if ((int)pos() == (int)p) {
                        gap += LOUD < 0.003f, bad += n != 3;
                        md_each_row(0, nb, np);
                        for (k = 0; k < n; k++)
                            for (j = 0; j < 3; j++)
                                if (o[k].now == CH[at][j])
                                    in |= 1 << j, drift = fmax(drift, o[k].x < 0.55f ? fabs((double)o[k].bend) : 0);
                        bad += in != 7;
                    }
                }
            }
            restruck += nst - 3, rounds += 200;
            w_play(0), frames(FD_SR * 14, 512);
            if (!why)
                why = all_off();
        }
    snprintf(d, sizeof d, "%d rounds in 12 ways: %d struck again, %d silent, %d with other notes, %.5f semitones off", rounds, restruck, gap, bad, drift);
    ok("four chords, all TO NEXT, 200 times round at 3 tempos and in blocks of 32, 37, 128 and 512: three voices for ever, in tune", !restruck && !gap && !bad && drift < 1e-4, d);
    ok("and stopped, nothing hangs", !why, why);
}

/* ------------------------------------------------------------------ 3: when they land. The same clip with plain notes says when: every
 * note it strikes is struck, or landed on, at the same moment and at the same pitch. A clip is written straight into the project here */
static int g_seed;
static int pick(int n) { g_seed = (int)((unsigned)g_seed * 1664525u + 1013904223u); return (int)(((unsigned)g_seed >> 8) % (unsigned)n); }
static fd_clip *CL(void) { return &P.t[0].clip[0]; }
static void afn(int kind, int amt) { CL()->fn[CL()->nf++] = (fd_fn){ (uint8_t)kind, 0, (int16_t)amt }; }
static void off(int step, int parts) { int i; for (i = 0; i < CL()->nn; i++) if (CL()->n[i].step == step) CL()->n[i].micro = (int8_t)parts; }
static void s_plain(void) { }
static void s_nudge(void) { off(4, 11), off(8, -9), off(12, -23); }
static void s_swing(void) { afn(LF_SWING, 60), note(0, 0, 5, 61, 2); }
static void s_strum(void) { afn(LF_STRUM, 40); }
static void s_strumup(void) { afn(LF_STRUM, -70), afn(LF_TRANS, 7); }
static void s_human(void) { afn(LF_HUMAN, 80); }
static void s_trans(void) { afn(LF_TRANS, -24), afn(LF_LEN, 30), afn(LF_QUANT, 50), s_nudge(); }
static void s_triplet(void) { CL()->feel = 1; }
static void s_dead(void) { note(0, 0, 3, 90, 2), note(0, 0, 11, 91, 2), CL()->feel = 1; }
static void s_reverse(void) { CL()->dir = DIR_REV, off(4, 7), off(8, -5); }
static void s_pend(void) { CL()->dir = DIR_PEND; }
static void s_random(void) { CL()->dir = DIR_RND; }
static void s_ratchet(void) { CL()->t[4].ratch = 3, CL()->t[8].ratch = 4; }
static void s_slide(void) { CL()->t[4].flags |= TF_SLIDE, CL()->t[8].flags |= TF_SLIDE; }
static void s_chance(void) { CL()->t[4].chance = 50, CL()->t[12].cond = CD_1ST; }
static void s_mute(void) { CL()->t[8].flags |= TF_MUTE; }
static void s_steps(void) { CL()->t[4].func = FN_JUMP, CL()->t[4].amt = 13, CL()->t[12].func = FN_REPEAT, CL()->t[12].amt = 2; }
static void s_flip(void) { CL()->t[8].func = FN_FLIP, CL()->t[8].amt = 1; }
static void s_one(void) { CC(FC_NOTE_DEL, 0, 0, 4, -1, 0, 0), CC(FC_NOTE_DEL, 0, 0, 8, -1, 0, 0), CC(FC_NOTE_DEL, 0, 0, 12, -1, 0, 0); }
static void s_speed(void) { CL()->speed = 7, CL()->len = 13; }
static void s_grow(void) { CC(FC_NOTE_DEL, 0, 0, 0, 67, 0, 0), CC(FC_NOTE_DEL, 0, 0, 0, 63, 0, 0), note(0, 0, 8, 72, 4), note(0, 0, 8, 75, 4); }
static void s_chance_all(void)                          /* anything at all, by chance */
{
    int i, k;
    CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0);
    CL()->len = (uint16_t)(1 + pick(16)), CL()->dir = (uint8_t)pick(4), CL()->feel = pick(4) == 0, CL()->speed = (uint8_t)(3 + pick(5));
    for (i = 0; i < 1 + pick(6); i++) {
        const int s = pick(CL()->len), n = 1 + pick(5);
        for (k = 0; k < n; k++)
            note(0, 0, s, 48 + pick(30), 1 + pick(8));
        off(s, pick(2) ? pick(47) - 23 : 0);
        if (!pick(3)) CL()->t[s].ratch = (uint8_t)(1 + pick(8));
        if (!pick(4)) CL()->t[s].chance = (uint8_t)pick(101);
        if (!pick(4)) CL()->t[s].flags |= TF_SLIDE;
        if (!pick(4)) CL()->t[s].func = (uint8_t)pick(FN_N), CL()->t[s].amt = (int8_t)(pick(33) - 16);
        if (!pick(5)) CL()->t[s].cond = (uint8_t)pick(CD_1ST + 1);
    }
    for (k = pick(4); k > 0; k--) {
        const int f = 1 + pick(LF_N - 1);
        afn(f, f == LF_TRANS ? pick(25) - 12 : pick(101));
    }
}
static int by_time(const void *a, const void *b)
{
    const hit *x = a, *y = b;
    return x->tick != y->tick ? (x->tick > y->tick ? 1 : -1) : x->pitch - y->pitch;
}
/* the clip plain, then shaped: how many notes differ. some: only some of its notes go on, by chance */
static int against(void (*set)(void), double steps, int seed, int some, int *struck, int *came, char *what)
{
    static hit A[NHIT], B[NHIT];
    int run, na = 0, nb = 0, i, j, bad = 0;
    for (run = 0; run < 2; run++) {
        g_seed = seed, fresh(EN_SUB);
        chord(0, 60, 63, 67, 4), chord(4, 56, 60, 65, 4), chord(8, 58, 65, 70, 4), chord(12, 62, 67, 70, 4);
        set();
        for (i = 0; run && i < CL()->nn; i++)
            if (!some || pick(3)) {
                m_shape_set(&CL()->n[i], NB_NEXT, 1);
                if (pick(2)) m_shape_set(&CL()->n[i], NB_START, (float)(pick(25) - 12)), m_shape_set(&CL()->n[i], NB_OUT, (float)(25 + pick(76)));
            }
        go();
        while (pos() < steps)
            frames(32, 32);
        if (!run)
            na = nst, memcpy(A, ST, sizeof(hit) * (size_t)nst);
    }
    nb = nst, memcpy(B, ST, sizeof(hit) * (size_t)nst);
    for (i = 0; i < nla && nb < NHIT; i++)
        B[nb++] = LA[i];
    *struck = nst, *came = nla;
    qsort(A, (size_t)na, sizeof(hit), by_time), qsort(B, (size_t)nb, sizeof(hit), by_time);
    what[0] = 0;
    for (i = 0; i < na; i++) {
        int k = -1;
        for (j = 0; j < nb; j++)
            if (B[j].pitch == A[i].pitch && B[j].tick == A[i].tick)
                k = j;
        if (k < 0) {
            if (!bad++)
                sprintf(what, "the note %d at %.3f steps is neither struck nor landed on", A[i].pitch, (double)(A[i].tick - T0) / FD_STEP);
        } else
            B[k] = B[--nb];
    }
    if (nb && !bad)
        sprintf(what, "%d more, the first %d at %.3f steps", nb, B[0].pitch, (double)(B[0].tick - T0) / FD_STEP);
    return bad + nb;
}
static void lands(void)
{
    /* glides: 1 most of it glides; 2 and each is where it goes to when it lands (HUMANIZE's luck, a step not played and a jump are not foreseen: the rest of the way is eased) */
    static const struct { const char *name; void (*set)(void); int glides; } W[] = {
        { "on the grid", s_plain, 2 }, { "nudged early and late", s_nudge, 2 }, { "SWING", s_swing, 2 }, { "STRUM", s_strum, 2 }, { "STRUM downwards, TRANSPOSE", s_strumup, 2 },
        { "TRANSPOSE, LENGTH, QUANTIZE", s_trans, 2 }, { "HUMANIZE", s_human, 1 }, { "triplets", s_triplet, 2 }, { "chords on steps a triplet page has not", s_dead, 2 }, { "in reverse", s_reverse, 2 },
        { "there and back", s_pend, 1 }, { "RANDOM", s_random, 0 }, { "ratchets", s_ratchet, 2 }, { "SLIDE on the steps landed on", s_slide, 2 }, { "chance and a condition", s_chance, 0 },
        { "a muted step", s_mute, 1 }, { "JUMP and REPEAT", s_steps, 0 }, { "FLIP", s_flip, 1 }, { "one chord, to itself", s_one, 2 }, { "thirteen steps at twice the rate", s_speed, 2 },
        { "one note, then more than go there", s_grow, 2 } };
    char d[400], w[200];
    int i, bad = 0, struck, came, s = 0, l = 0;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        const int n = against(W[i].set, 70, 5 + i, 0, &struck, &came, w);
        const char *why;
        w_play(0), frames(FD_SR * 14, 512), why = all_off();
        snprintf(d, sizeof d, "%d struck, %d landed, %.2f semitones to go at the most. %s%s", struck, came, (double)LEFT, w, why ? why : "");
        ok(W[i].name, !n && !why && (!W[i].glides || came > struck / 2) && (W[i].glides < 2 || LEFT < 0.5f), d);
    }
    d[0] = 0;
    for (i = 0; i < 160; i++) {
        const int n = against(s_chance_all, 20, 1000 + i, i & 1, &struck, &came, w);
        const char *why;
        w_play(0), g_ring = i % 20 != 0, frames(g_ring ? 512 : FD_SR * 14, 512), why = all_off(), g_ring = 0;
        s += struck, l += came;
        if ((n || why) && !bad++)
            snprintf(d, sizeof d, "clip %d: %s %s. ", i, w, why ? why : "");
    }
    snprintf(d + strlen(d), sizeof d - strlen(d), "%d of 160 clips wrong; %d struck, %d landed", bad, s, l);
    ok("160 clips by chance: directions, triplets, rates, nudges, ratchets, chances, step functions, live functions", !bad && l > 600, d);
}

/* ------------------------------------------------------------------ 4: where the next chord is struck all the same (core/shape.c, m_next_why) */
static void four(void)
{
    chord(0, 60, 63, 67, 4), chord(4, 56, 60, 65, 4), chord(8, 58, 65, 70, 4), chord(12, 62, 67, 70, 4);
    next_on(0, 0, 0), next_on(0, 0, 4), next_on(0, 0, 8), next_on(0, 0, 12);
}
static void route(int from, int to, int how, float v) { K(FC_ROUTE, -1, -1, -1, from, to, how, v); }
static void m_none(void) { }
static void c_mfx(void) { C(FC_MIDI_FX, 0, 1, -1, 2, 0); }
static void m_shows(void) { C(FC_MIDI_FX, 0, 1, -1, MZ_MONITOR, 0), C(FC_MIDI_FX, 0, 1, -1, MZ_HSCOPE, 0); }
static void m_mfxoff(void) { C(FC_MIDI_FX, 0, 1, -1, 2, 0), C(FC_MIDI_FX, 0, 3, 0, 0, 0); }
static void m_other(void) { engine(1, EN_SUB), route(1, 4, 2, 0); }
static void m_midi(void) { route(1, 35, 1, 3); }
static void m_mpe(void) { route(1, 35, 1, FD_MPE); }
static void m_shot(void) { w_set(0, DV_SOUND, SM_MODE, 0); }
static void m_far(void)
{
    CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0);
    note(0, 0, 0, 36, 4), note(0, 0, 4, 60, 4), note(0, 0, 8, 84, 4), note(0, 0, 12, 108, 4);
    next_on(0, 0, 0), next_on(0, 0, 4), next_on(0, 0, 8), next_on(0, 0, 12);
}
static void strikes(void)
{
    static const struct { const char *name; int e; void (*set)(void); int why, n; } W[] = {
        { "SUB, nothing in the way", EN_SUB, m_none, NX_CARRY, 3 }, { "a MIDI effect that is switched off", EN_SUB, m_mfxoff, NX_CARRY, 3 }, { "MIDI OUT as MPE", EN_SUB, m_mpe, NX_CARRY, 3 },
        { "a MONITOR and a HARMONOSCOPE, which only show", EN_SUB, m_shows, NX_CARRY, 3 },
        { "a MIDI effect is on", EN_SUB, c_mfx, NX_MIDI_FX, 24 }, { "the notes play another track", EN_SUB, m_other, NX_OTHER_TRACK, 24 }, { "MIDI OUT on a channel", EN_SUB, m_midi, NX_MIDI_OUT, 24 },
        { "PLUCK", EN_PLUCK, m_none, NX_STRUCK, 24 }, { "STRUM", EN_STRUM, m_none, NX_STRUCK, 24 }, { "BRACKISH", EN_BRACKISH, m_none, NX_STRUCK, 24 },
        { "a sampler in 1-SHOT", SAMPLER, m_shot, NX_STRUCK, 24 }, { "a sampler that holds", SAMPLER, m_none, NX_CARRY, 3 }, { "ELASTICAT", EN_ELASTI, m_none, NX_ONE_BEND, 24 },
        { "BAD RECEPTION", EN_BADREC, m_none, NX_ONE_BEND, 24 }, { "more than 48 semitones from where it was struck", EN_SUB, m_far, NX_CARRY, 4 } };
    int i;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        char d[300];
        const char *why;
        int w;
        fresh(W[i].e), four(), W[i].set(), w = m_next_why(&P.t[0]);
        go(), upto(31.5);
        snprintf(d, sizeof d, "%d struck, %d landed on; \"%s\", \"%s\"", nst, nla, FD_NX_WORD[w], FD_NX_SAY[w]);
        {
            const int all = nst + nla;
            w_play(0), frames(FD_SR * 14, 512), why = all_off();
            ok(W[i].name, w == W[i].why && nst == W[i].n && all == (W[i].set == m_far ? 8 : 24) && !why, why ? why : d);
        }
    }
}

static void fars(void)                                  /* .. and why for one note: the track's reason, or that the way is too long */
{
    char d[300] = "";
    int i, w[4], n;
    fresh(EN_SUB), four(), m_far();
    for (i = 0; i < 4; i++)
        w[i] = m_note_why(&P.t[0], &P.t[0].clip[0], i);
    n = w[0] == NX_CARRY && w[1] == NX_CARRY && w[2] == NX_CARRY && w[3] == NX_TOO_FAR && !strcmp(FD_NX_WORD[NX_TOO_FAR], "TOO FAR") && !strcmp(FD_NX_SAY[NX_TOO_FAR], "it is more than 48 semitones away");
    c_mfx(), i = m_note_why(&P.t[0], &P.t[0].clip[0], 0);
    snprintf(d, sizeof d, "%d %d %d %d; with a MIDI effect %d", w[0], w[1], w[2], w[3], i);
    ok("one note's reason: TOO FAR where its way is, the track's first", n && i == NX_MIDI_FX && m_note_why(&P.t[0], &P.t[0].clip[0], 3) == NX_MIDI_FX, d);
    d[0] = 0;
    for (i = n = 0; i < 4; i++) {                       /* 48 up and down, 49 up and down: the player does what the function says */
        const int way = (i & 1 ? -1 : 1) * (48 + i / 2), a = i & 1 ? 100 : 40;
        int why;
        fresh(EN_SUB), note(0, 0, 0, a, 4), note(0, 0, 8, a + way, 4), shape(0, 0, 0, a, NB_NEXT, 1), why = m_note_why(&P.t[0], &P.t[0].clip[0], 0);
        go(), upto(15);
        n += (why == NX_CARRY) == (nla == 1) && why == (i / 2 ? NX_TOO_FAR : NX_CARRY);
        snprintf(d + strlen(d), sizeof d - strlen(d), "%d semitones: %d, %d landed on. ", way, why, nla);
    }
    ok("the player goes by the same: 48 semitones land, 49 strike", n == 4, d);
}
/* a pitch the MONITOR in track 0's first place shows, that no note is at: neither one that sounds nor one on its way; -1 none */
static int shows_more(void)
{
    uint8_t o[FD_ZMON];
    fd_shnow q[16];
    int p, i, n = q_shapes(0, q);
    for (p = 0; P.t[0].mfx[0] == MZ_MONITOR && z_monitor(0, 0, o) && p < 128; p++)
        if (o[16 + p / 8] >> (p % 8) & 1 && z_key(0, p) < 0) {
            for (i = 0; i < n && q[i].pitch != p; i++)
                ;
            if (i == n)
                return p;
        }
    return -1;
}
/* a MONITOR and a HARMONOSCOPE show the pitch a note is at, and change no sound */
static void shown(void)
{
    char d[400] = "";
    uint32_t h[2] = { 0, 0 };
    int k, i, j, bad = 0, looks = 0;
    for (k = 0; k < 2; k++) {
        fresh(EN_SUB), four();
        if (k)
            m_shows();
        go(), HEARD = 2166136261u;
        for (i = 0; i < 12; i++) {                      /* in the middle of each chord: it is on its way to the next one, and is itself still */
            uint8_t want[16] = { 0 }, at[8], o[FD_ZMON];
            fd_shnow q[16];
            const int s = 4 * (i % 4), n = 3;
            int m;
            upto(4 * i + 2);
            for (j = m = 0; j < P.t[0].clip[0].nn; j++)
                if (P.t[0].clip[0].n[j].step == s)
                    want[P.t[0].clip[0].n[j].pitch >> 3] |= (uint8_t)(1u << (P.t[0].clip[0].n[j].pitch & 7)), at[m++] = P.t[0].clip[0].n[j].pitch;
            if (!k)
                continue;
            looks++;
            if (q_shapes(0, q) != n || !z_monitor(0, 0, o) || memcmp(o + 16, want, 16))
                bad++, snprintf(d + strlen(d) % 300, 90, "chord %d: the MONITOR shows others. ", i + 1);
            for (j = 0; j < 64 && j < o[4]; j++)        /* (its list: what sounds has no length yet, and what does not has one) */
                if ((*(int32_t *)(void *)(o + 32 + 12 * j + 4) < 0) != (j < n) || (j < n && o[32 + 12 * j + 9] != 100))
                    bad++, snprintf(d + strlen(d) % 300, 90, "chord %d: row %d of its list. ", i + 1, j);
            for (j = 0; j < 2 * m; j++)                 /* (lowest first) */
                if (at[j % m] > at[j % m + 1] && j % m < m - 1) {
                    const uint8_t x = at[j % m];
                    at[j % m] = at[j % m + 1], at[j % m + 1] = x;
                }
            if (!z_view(0, 1, o) || o[2] != n || memcmp(o + 3, at, (size_t)n))
                bad++, snprintf(d + strlen(d) % 300, 90, "chord %d: the HARMONOSCOPE holds %d notes, %d %d %d. ", i + 1, o[2], o[3], o[4], o[5]);
        }
        h[k] = HEARD;
        w_play(0), frames(FD_SR * 14, 512);
        if (all_off())
            bad++, snprintf(d + strlen(d) % 300, 90, "%.80s. ", all_off());
    }
    snprintf(d + strlen(d), 90, "%d looks; %s", looks, h[0] == h[1] ? "the same sound to the bit" : "another sound");
    ok("a MONITOR and a HARMONOSCOPE show the chord landed on, and nothing is heard of them", !bad && looks == 12 && h[0] == h[1], d);
    fresh(EN_SUB), m_shows(), CC(FC_CLIP_LEN, 0, 0, 73, 0, 0, 0);       /* one voice over 73 pitches: they keep 64 notes at once, and it is only ever one */
    for (i = 0; i < 73; i++)
        note(0, 0, i, 28 + (36 + i * 7) % 73, 1), i < 72 ? shape(0, 0, i, 28 + (36 + i * 7) % 73, NB_NEXT, 1) : 0;
    go(), upto(72.5);
    snprintf(d, sizeof d, "%d struck, %d landed on", nst, nla);
    ok("a voice that goes over more pitches than they keep notes is one voice to the end", nst == 1 && nla == 72 && shows_more() < 0, d);
}

/* ------------------------------------------------------------------ 5: what goes out as MPE, message for message: two chords, the first gliding to the second */
static void mpe(void)
{
    static const int A[3] = { 60, 63, 67 }, B[3] = { 56, 62, 72 };
    char d[400];
    int i, k, ons = 0, offs = 0, bad = 0, ch[3] = { 0 }, last[16], first[16] = { 0 }, after = 0, press = 0;
    int64_t t2;
    fresh(EN_SUB), route(1, 35, 1, FD_MPE);
    chord(0, 60, 63, 67, 4), chord(8, 56, 62, 72, 4), next_on(0, 0, 0);
    shape(0, 0, 0, -1, NB_START, -2), shape(0, 0, 0, -1, NB_PRESS1, 100), shape(0, 0, 8, -1, NB_PRESS0, 100);
    go(), upto(15.9), t2 = nmsg;
    for (i = 0; i < 16; i++)
        last[i] = 8192;
    for (i = 0; i < (int)t2; i++) {
        const int st = MSG[i].st & 0xF0, c = MSG[i].st & 15, v = MSG[i].d1 | MSG[i].d2 << 7;
        if (st == 0xE0) {
            if (ons >= 3)                               /* down to its pitch and on: never a jump of more than a fifth of a semitone */
                bad += abs(v - last[c]) > 8192 / 48 / 3;
            last[c] = v, after++;
        } else if (st == 0xD0)
            press++;
        else if (st == 0x90 && MSG[i].d2) {
            for (k = 0; k < 3; k++)
                if (MSG[i].d1 == A[k])
                    ch[k] = c, first[k] = last[c];
            ons++;
        } else if (st == 0x80 || st == 0x90)
            offs++, bad += ons != 3 || !(MSG[i].d1 == A[0] || MSG[i].d1 == A[1] || MSG[i].d1 == A[2]);
    }
    for (k = 0; k < 3; k++) {
        const int want = 8192 + (int)lroundf((float)(B[k] - A[k]) * ((B[k] > A[k] ? 8191.0f : 8192.0f) / 48));
        bad += !ch[k] || last[ch[k]] != want || first[k] != 8192 - (int)lroundf(2 * 8192.0f / 48);
    }
    bad += ch[0] == ch[1] || ch[1] == ch[2] || ch[0] == ch[2];
    snprintf(d, sizeof d, "%d notes begun, %d ended at the keys they began on, %d bends, %d pressures, %d wrong", ons, offs, after, press, bad);
    ok("as MPE a glide over two chords is three notes: each begins bent, on a channel of its own, bends to the next chord and ends once", ons == 3 && offs == 3 && !bad && after > 100 && press > 100, d);
    w_play(0), frames(FD_SR * 14, 512);
    ok("and out there nothing is left on, or bent", !all_off(), all_off());
}

/* ------------------------------------------------------------------ 6: a pitch a note glided away from is struck again while that voice still sounds */
static void keys(void)
{
    char d[300];
    float nb[FD_NEACH], np[FD_NEACH];
    int own = 0, n, k60, bad;
    fd_shnow o[16];
    fresh(EN_SUB);
    note(0, 0, 0, 60, 4), note(0, 0, 4, 62, 4), note(0, 0, 8, 62, 4), note(0, 0, 8, 60, 4);
    next_on(0, 0, 0), next_on(0, 0, 4);
    go(), upto(9);
    k60 = z_key(0, 60), md_each_row(0, nb, np), n = q_shapes(0, o);
    own = k60 >= 0 ? md_each_of(0, k60) : 0;
    snprintf(d, sizeof d, "%d struck; 60 is on key %d with a bend of %.3f, 62 on key %d", nst, k60, own ? (double)nb[own] : 0, z_key(0, 62));
    ok("it is struck beside its key and bent back, and the voice that left it sounds on", nst == 2 && k60 != 60 && k60 >= 0 && own >= FD_SEQCH && fabs(k60 + (double)nb[own] - 60) < 1e-4 && z_key(0, 62) == 60 && n == 1
           && d_held(0, 60) && d_held(0, k60), d);
    upto(13);
    bad = left_on(0) != 0 && (gl_on[0] || z_key(0, 60) >= 0 || z_key(0, 62) >= 0);
    ok("both end with their notes", !bad && !d_held(0, 60) && !d_held(0, k60), left_on(0));
    fresh(EN_SUB), note(0, 0, 0, 60, 4), note(0, 0, 8, 72, 4), next_on(0, 0, 0), go(), upto(3);
    C(FC_PAD, 0, 60, 100, 0, 0), frames(1024, 128), k60 = z_key(0, 60), md_each_row(0, nb, np), own = k60 >= 0 ? md_each_of(0, k60) : 0;
    ok("a hand's note there too", k60 > 0 && k60 != 60 && fabs(k60 + (double)nb[own] - 60) < 1e-4, "");
    upto(7), C(FC_PAD, 0, 60, 0, 0, 0), upto(9);
    ok(".. and let go, the glide lands", nla == 1 && nst == 1 && z_key(0, 60) < 0 && z_key(0, 72) == 60, "");
    w_play(0), frames(FD_SR * 14, 512);
    ok("nothing hangs", !all_off(), all_off());
}

/* ------------------------------------------------------------------ 7: steady to the ear. How far what is heard moves in a stretch */
static double heard_step(double until, double *top)     /* the largest step of any sounding place's pitch, from its first stretch on */
{
    float was[FD_NEACH], nb[FD_NEACH], np[FD_NEACH];
    int key[16], c;
    double m = 0;
    for (c = 0; c < 16; c++)
        key[c] = -1;
    while (pos() < until) {
        fd_shnow o[16];
        int n, i, in = 0;
        frames(32, 32), md_each_row(0, nb, np), n = q_shapes(0, o);
        for (i = 0; i < n; i++) {
            const int p = FD_SEQCH + o[i].place;
            in |= 1 << o[i].place;
            if (key[o[i].place] >= 0 && fabs((double)(nb[p] - was[p])) > m)
                m = fabs((double)(nb[p] - was[p])), *top = pos();
            key[o[i].place] = 1, was[p] = nb[p];
        }
        for (c = 0; c < 16; c++)
            if (!(in >> c & 1))
                key[c] = -1;
    }
    return m;
}
/* the played line against the note's own sum, at the end of every stretch */
static void played(void)
{
    char d[200];
    double worst = 0, wp = 0;
    int run, n = 0;
    for (run = 0; run < 12; run++) {
        static const float BPM[3] = { 60, 120, 233 };
        const int next = run & 1;
        fresh(EN_SUB), w_bpm(BPM[run % 3]), note(0, 0, 2, 60, 6), note(0, 0, 11, 55, 1);
        shape(0, 0, 2, 60, NB_START, -7), shape(0, 0, 2, 60, NB_IN, 45), shape(0, 0, 2, 60, NB_OUT, 65), shape(0, 0, 2, 60, NB_CURVE, (float)(run * 15 - 80)), shape(0, 0, 2, 60, NB_PRESS0, 80), shape(0, 0, 2, 60, NB_PRESS1, 10);
        shape(0, 0, 2, 60, next ? NB_NEXT : NB_END, next ? 1 : 9), go(), upto(2.1);
        for (; pos() < (next ? 10.95 : 7.95); n++) {
            const double x = ((double)(Q.tick - T0) + Q.frac - 2 * FD_STEP) / ((next ? 9 : 6) * FD_STEP);
            fd_shnow o[16];
            frames(run & 2 ? 37 : 32, run & 2 ? 37 : 32);
            if (q_shapes(0, o) != 1)
                worst = 99;
            else {
                const double y = ((double)(Q.tick - T0) + Q.frac - 2 * FD_STEP) / ((next ? 9 : 6) * FD_STEP);
                const float want = m_shape_bend(&P.t[0].clip[0].n[0], (float)y, next ? -5 : 9, 0), press = m_shape_press(&P.t[0].clip[0].n[0], (float)y);
                worst = fmax(worst, fabs((double)(o[0].bend - want))), wp = fmax(wp, fabs((double)(o[0].press - press)));
                worst = fmax(worst, y > x && fabs((double)o[0].x - y) < 1e-4 ? 0 : 98);
            }
        }
    }
    snprintf(d, sizeof d, "%d places at 3 tempos: at most %.5f semitones and %.5f of the pressure off", n, worst, wp);
    ok("what is played is the note's own line, at the end of every stretch", n > 5000 && worst < 0.002 && wp < 0.001, d);
}
/* a ratcheted note: each hit has its shape, and only the last goes to the next chord */
static void hits(void)
{
    char d[200];
    int early = 0, last = 0, bad = 0, i, n;
    fd_shnow o[16];
    fresh(EN_SUB), note(0, 0, 0, 60, 4), note(0, 0, 4, 67, 4), shape(0, 0, 0, 60, NB_START, -3), next_on(0, 0, 0), CL()->t[0].ratch = 4, go();
    while (pos() < 3.95) {
        const double was = pos();
        frames(32, 32), n = q_shapes(0, o);
        for (i = 0; i < n; i++)
            if (o[i].to != 255) last++, bad += pos() < 0.75;
            else early++, bad += was > 0.77;
    }
    upto(4.1), snprintf(d, sizeof d, "%d struck, %d landed; %d stretches of hits that go nowhere, %d of one that glides, %d wrong", nst, nla, early, last, bad);
    ok("a ratchet's hits: only the last one goes to the next chord", nst == 4 && nla == 1 && early > 90 && last > 100 && !bad, d);
    /* the pairs are those of the pitches as they sound */
    fresh(EN_SUB), note(0, 0, 0, 60, 4), note(0, 0, 0, 64, 4), note(0, 0, 4, 43, 4), note(0, 0, 4, 61, 4), note(0, 0, 4, 65, 4), next_on(0, 0, 0), afn(LF_TRANS, 24), go(), upto(2), n = q_shapes(0, o);
    for (bad = i = 0; i < n; i++)
        bad += o[i].to - o[i].now != 1;
    ok("transposed, a chord goes where the page draws it", n == 2 && !bad && o[0].now >= 84, "");
    /* a chord that is landed on ends nothing by its SLIDE */
    fresh(EN_SUB), note(0, 0, 0, 60, 4), note(0, 0, 0, 80, 8), note(0, 0, 4, 67, 2), shape(0, 0, 0, 60, NB_NEXT, 1), CL()->t[4].flags |= TF_SLIDE, go(), upto(4.6);
    bad = !(nla == 1 && nst == 2 && z_key(0, 80) == 80 && d_held(0, 80) && z_key(0, 67) == 60), upto(8.5);
    ok("SLIDE on a step that is landed on does nothing more", !bad && z_key(0, 80) < 0, "");
    /* a bent note that has ended in a clip that plays on goes to rest by itself, once nothing of it rings */
    fresh(EN_SUB), CC(FC_CLIP_LEN, 0, 0, 256, 0, 0, 0), note(0, 0, 0, 60, 2), shape(0, 0, 0, 60, NB_END, 5), go(), upto(3);
    {
        const int then = left_on(0) != 0;
        upto(130);
        ok("a bend left where its note ended goes to rest once it is silent", then && !left_on(0) && Q.playing, left_on(0));
    }
}
static void steady(void)
{
    char d[300];
    double m, at = 0;
    const double st = 32.0 * 120 / 60 * 4 / FD_SR;      /* steps a stretch at 120 */
    fresh(EN_SUB), four(), go(), m = heard_step(33, &at);
    snprintf(d, sizeof d, "at most %.4f semitones in a stretch, at %.2f steps; the line's own steepest is %.4f", m, at, 7.0 / (0.4 * 4) * st);
    ok("a glide over four chords moves no faster than its line, over every landing", m < 7.0 / (0.4 * 4) * st * 1.02, d);
    fresh(EN_SUB), note(0, 0, 0, 60, 8), shape(0, 0, 0, 60, NB_END, 0), shape(0, 0, 0, 60, NB_START, 1), go(), upto(7.5);
    shape(0, 0, 0, 60, NB_END, 12), m = heard_step(8, &at);
    snprintf(d, sizeof d, "at most %.3f semitones in a stretch", m);
    ok("END turned while it sounds: the line goes over in 11 ms, not at once", m > 0.1 && m < 11.0 / 14, d);
    fresh(EN_SUB), note(0, 0, 0, 60, 4), note(0, 0, 4, 72, 4), next_on(0, 0, 0), shape(0, 0, 0, 60, NB_OUT, 100), go(), upto(2);
    CC(FC_NOTE_EDIT, 0, 0, 4, 72, 3, -23), m = heard_step(4.5, &at);
    snprintf(d, sizeof d, "at most %.3f semitones in a stretch, %d landed", m, nla);
    ok("the next chord nudged forward while it is on its way: it lands early, eased", nla == 1 && m < 1, d);
    fresh(EN_SUB), note(0, 0, 0, 60, 4), shape(0, 0, 0, 60, NB_START, -7), go(), frames(32, 32);
    {
        float nb[FD_NEACH], np[FD_NEACH];
        md_each_row(0, nb, np);
        for (at = 0; at < 16; at++)
            m = fmin(at == 0 ? 0 : m, (double)nb[FD_SEQCH + (int)at]);
        snprintf(d, sizeof d, "%.3f at the end of its first stretch", m);
        ok("a note begins at its START", m > -7 && m < -6.8, d);
    }
}

/* ------------------------------------------------------------------ 8: every instrument: a shaped note against a plain one with the same bend by the whole track */
static void instruments(void)
{
    static const int E[] = { EN_SUB, EN_FM, EN_PLUCK, EN_MULTI, EN_TONE, EN_ZONES, EN_JUNE, EN_QUARTET, EN_WAVES, EN_STRUM, EN_EVIL, EN_BRACKISH, SAMPLER };
    static const char *const N[] = { "SUB", "FM", "PLUCK", "MULTI", "FM TONE", "ZONES", "JUNE", "QUARTET", "WAVES", "STRUM", "EVIL GENIUS", "BRACKISH", "SAMPLER" };
    enum { NF = FD_SR * 2 };
    static float A[NF + 64], B[NF + 64], Z[NF + 64], BN[NF / 32 + 4];
    int i, run, k, j;
    for (i = 0; i < (int)(sizeof E / sizeof E[0]); i++) {
        double ee = 0, ez = 0, aa = 0, p = 0;
        char d[200];
        for (run = 0; run < 3; run++) {                 /* its shape; plain and the track bent the same; plain */
            float *O = run == 0 ? A : run == 1 ? B : Z;
            int range;
            fresh(E[i]), K(FC_PARAM_SET, 0, -1, DV_PADS, PD_RANGE, -1, 0, 24);
            if (E[i] == EN_JUNE)
                w_set(0, DV_SOUND, JU_BEND, 1e9f);
            range = m_bend_range(&P.t[0]);
            note(0, 0, 1, 60, 8);
            const float from = E[i] == EN_QUARTET ? 0 : range < 7 ? -range : -7;      /* (QUARTET's oscillators run on in silence, bent by the wheel and not by a note to come) */
            if (!run)
                shape(0, 0, 1, 60, NB_START, from), shape(0, 0, 1, 60, NB_IN, 50), shape(0, 0, 1, 60, NB_END, (float)(range < 9 ? range : 9)), shape(0, 0, 1, 60, NB_OUT, 40);
            C(FC_LAUNCH, 0, 1, 0, 0, 0), K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0), w_play(1);
            for (k = 0; k < NF / 32; k++) {
                const float *o;
                float nb[FD_NEACH], np[FD_NEACH];
                if (run == 1)                           /* the wheel is there at the end of the stretch, as the note's own is */
                    md_bend_go(0, BN[k] / (float)(2 * range) + 0.5f, 0.3f, BEND_WHEEL);
                mu_service(), o = w_render(32);
                for (j = 0; j < 32; j++)
                    O[k * 32 + j] = o[j] + o[32 + j];
                md_each_row(0, nb, np);
                if (!run)
                    for (BN[k] = 0, j = FD_SEQCH; j < FD_NEACH; j++)
                        BN[k] += nb[j];
            }
            if (!run)                                   /* (before it is struck the wheel is where the note begins) */
                for (k = 0; k < NF / 32 && BN[k] == 0; k++)
                    BN[k] = E[i] == EN_QUARTET ? 0 : range < 7 ? -range : -7;
        }
        for (k = 0; k < NF; k++)
            ee += (double)(A[k] - B[k]) * (A[k] - B[k]), ez += (double)(A[k] - Z[k]) * (A[k] - Z[k]), aa += (double)A[k] * A[k], p = fabs((double)A[k]) > p ? fabs((double)A[k]) : p;
        snprintf(d, sizeof d, "%.1f dB apart; from a plain one %.1f dB; peak %.2f", 10 * log10(ee / aa + 1e-12), 10 * log10(ez / aa + 1e-12), p);
        ok(N[i], aa > 1e-3 && ee < aa * 0.01 && ez > aa * 0.1, d);
    }
}

/* ------------------------------------------------------------------ 9: something happens in the middle of a glide. Every start has its end, and all comes to rest */
static void a_stop(void) { w_play(0); }
static void a_panic(void) { int t; for (t = 0; t < FD_NT; t++) q_hush(t); }
static void a_mute(void) { C(FC_TRACK_MUTE, 0, 1, 0, 0, 0); }
static void a_solo(void) { C(FC_TRACK_SOLO, 1, 1, 0, 0, 0); }
static void a_seqoff(void) { C(FC_DEVICE_POWER, 0, 0, 0, 0, 0); }
static void a_soundoff(void) { C(FC_DEVICE_POWER, 0, 1, 0, 0, 0); }
static void a_launch(void) { K(FC_LAUNCH, 0, 1, -1, 1, 0, 0, 0); }
static void a_again(void) { K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0); }
static void a_clipstop(void) { K(FC_LAUNCH, 0, -1, -1, 1, 0, 0, 0); }
static void a_scene(void) { C(FC_LAUNCH_AT, -1, 0, 0, 0, 0), w_scene(1); }
static void a_follow(void) { CC(FC_CLIP_LAUNCH, 0, 0, 2, 3, 0, 0), CC(FC_CLIP_LAUNCH, 0, 0, 3, 1, 0, 0); }
static void a_taken(void) { CC(FC_NOTE_DEL, 0, 0, 0, 63, 0, 0); }
static void a_moved(void) { CC(FC_NOTE_MOVE, 0, 0, 0, 63, 24 * 2, 70); }
static void a_all(void) { CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0); }
static void a_goal(void) { CC(FC_NOTE_DEL, 0, 0, 4, -1, 0, 0); }
static void a_goalmoved(void) { CC(FC_NOTE_MOVE, 0, 0, 4, 60, 24 * 6, 60); }
static void a_off(void) { shape(0, 0, 0, -1, NB_NEXT, 0); }
static void a_plain(void) { shape(0, 0, 0, -1, -1, 0); }
static void a_tempo(void) { w_bpm(233); }
static void a_len(void) { K(FC_CLIP_LEN, 0, 0, -1, 3, 0, 0, 0); }
static void a_speed(void) { w_set(0, DV_SEQ, CL_SPEED, 7); K(FC_PARAM_SET, 0, 0, DV_SEQ, CL_SPEED, -1, 0, 7); }
static void a_dir(void) { K(FC_PARAM_SET, 0, 0, DV_SEQ, CL_DIR, -1, 0, DIR_REV); }
static void a_engine(void) { C(FC_ENGINE, 0, EN_JUNE, 0, 0, 0); }
static void a_kit(void) { C(FC_TRACK_TYPE, 0, TY_KIT, 0, 0, 0); }
static void a_empty(void) { C(FC_TRACK_CLEAR, 0, 0, 0, 0, 0); }
static void a_mfx(void) { C(FC_MIDI_FX, 0, 1, -1, 7, 0); }
static void a_route(void) { route(1, 4, 2, 0); }
static void a_midi(void) { route(1, 35, 1, 5); }
static void a_unmidi(void) { route(1, 35, 0, 0); }
static void a_tumble(void) { C(FC_SEQ_TYPE, 0, SQ_TUMBLE, 0, 0, 0); }
static void a_undo(void) { C(FC_UNDO, -1, 0, 0, 0, 0); }
static void a_new(void) { w_new(); }
static void a_copy(void) { CC(FC_CLIP_COPY, 0, 1, 0, 0, 0, 0); }
static void a_wheel(void) { C(FC_EXPR, 0, XS_BEND, 0, 0, 1), frames(4096, 128), C(FC_EXPR, 0, XS_BEND, -1, 0, 0.5f); }
static void a_rec(void) { C(FC_RECORD, -1, 1, 0, 0, 0), C(FC_PAD, 0, 60, 90, 0, 0), frames(4096, 128), C(FC_PAD, 0, 67, 90, 0, 0), frames(4096, 128), C(FC_PAD, 0, 60, 0, 0, 0), C(FC_PAD, 0, 67, 0, 0, 0), C(FC_RECORD, -1, 0, 0, 0, 0); }
static void a_load(void)
{
    size_t n = 0;
    char *t = st_to_text(&P, &n);
    const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    fd_cmd_apply(&k, t, (int)n, &r), free(t);
}
static void middle(void)
{
    /* now: nothing may be in the air just after. land: that many landings of the three voices in the air may still come at step 4, -1 any */
    static const struct { const char *name; void (*act)(void); int now, land; } W[] = {
        { "Stop", a_stop, 1, 0 }, { "every note ended at once", a_panic, 1, 0 }, { "muted", a_mute, 0, 3 }, { "another track soloed", a_solo, 0, 3 }, { "the sequencer switched off", a_seqoff, 1, 0 },
        { "the instrument switched off", a_soundoff, 1, 0 }, { "another clip launched", a_launch, 1, 0 }, { "the same clip again", a_again, 1, 0 }, { "the clip stopped", a_clipstop, 1, 0 },
        { "a scene launched", a_scene, 1, 0 }, { "a clip that is followed by another", a_follow, 0, -1 }, { "a note taken away", a_taken, 0, 2 }, { "a note moved", a_moved, 0, 2 },
        { "every note taken away", a_all, 0, 0 }, { "the next chord taken away", a_goal, 0, 0 }, { "a note of the next chord moved", a_goalmoved, 0, 2 }, { "TO NEXT switched off", a_off, 0, 0 },
        { "made plain", a_plain, 0, 0 }, { "another tempo", a_tempo, 0, 3 }, { "the clip made shorter", a_len, 0, -1 }, { "twice the rate", a_speed, 0, -1 }, { "the clip turned round", a_dir, 0, -1 },
        { "another instrument", a_engine, 1, 0 }, { "made a kit", a_kit, 1, 0 }, { "the track cleared", a_empty, 1, 0 }, { "a MIDI effect put in", a_mfx, 1, 0 }, { "its notes sent to another track", a_route, 1, 0 },
        { "MIDI OUT to a channel", a_midi, 1, 0 }, { "MIDI OUT taken away", a_unmidi, 1, 0 }, { "TUMBLE", a_tumble, 1, 0 }, { "undone", a_undo, 0, -1 }, { "a new project", a_new, 1, -1 },
        { "another clip put in its place", a_copy, 0, -1 }, { "the track bent by hand", a_wheel, 0, 3 }, { "recorded over", a_rec, 0, 3 }, { "the project loaded again", a_load, 1, 0 } };
    int i, m;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        char d[300] = "";
        int bad = 0;
        for (m = 0; m < 3; m++) {                       /* by itself, going out as MPE, and with a MONITOR and a HARMONOSCOPE in its way */
            const char *why;
            int land = 0, j;
            int64_t at;
            fresh(EN_SUB), engine(1, EN_SUB);
            if (m == 1)
                route(1, 35, 1, FD_MPE);
            else if (m)
                m_shows();
            four();
            note(0, 1, 0, 50, 4), note(0, 1, 2, 53, 3), shape(0, 1, 0, 50, NB_NEXT, 1);
            go(), upto(2.5);
            if (gl_air[0] != 3)
                bad++, strcpy(d, "nothing was gliding");
            W[i].act();
            if (W[i].now) {
                frames(64, 32);                         /* (a launch is taken up by the next stretch) */
                fd_shnow o[16];
                const int n = q_shapes(0, o);
                for (j = 0; j < n; j++)                 /* (what a launch began is at its own start) */
                    if (o[j].x > 0.1f)
                        bad++, snprintf(d, sizeof d, "%d still gliding", n);
            }
            at = T0 + 5 * FD_STEP;
            if (!W[i].now && W[i].land >= 0) {          /* those that land nowhere end there, at the latest a step after */
                fd_shnow o[16];
                int n;
                while (Q.tick < at)
                    frames(32, 32);
                n = q_shapes(0, o);
                for (j = 0; j < n; j++)
                    if (o[j].clip == 0 && o[j].step == 0)
                        bad++, snprintf(d, sizeof d, "a voice of the first chord goes on past the second");
            }
            frames(FD_SR * 3 / 2, 32);
            for (j = 0; j < nla; j++)
                land += LA[j].tick < at && LA[j].t == 0 && LA[j].tick >= T0 + 3 * FD_STEP && (LA[j].pitch == 56 || LA[j].pitch == 60 || LA[j].pitch == 65);
            if (W[i].land >= 0 && land != (m == 1 && (W[i].act == a_mute || W[i].act == a_solo) ? 0 : W[i].land))       /* (a track not heard plays on at its fader, 135, and not out there: so its notes end there, and are struck once in here) */
                bad++, snprintf(d, sizeof d, "%d landed on the second chord, not %d", land, W[i].land);
            if (shows_more() >= 0)
                bad++, snprintf(d, sizeof d, "the MONITOR still shows the note %d", shows_more());
            w_play(0), frames(FD_SR * 14, 512), why = all_off();
            if (why || d_voices())
                bad++, snprintf(d, sizeof d, "%s, %d voices", why ? why : "", d_voices());
        }
        ok(W[i].name, !bad, d);
    }
    {   /* the arrangement: an item's end, a jump, its loop */
        char d[300] = "";
        int bad = 0, jump;
        for (jump = 0; jump < 3; jump++) {
            const char *why;
            fresh(EN_SUB), four();
            K(FC_ARR_PUT, 0, -1, -1, 0, 1, 0, 0), K(FC_ARR_PUT, 0, -1, -1, 2, 2, 0, 0);
            if (jump == 0) K(FC_ARR_EDIT, 0, -1, -1, 0, 1, 14, 0);
            if (jump == 2) w_arrloop(0, 1);
            w_arrmode(1), w_arrseek(0), w_play(1), T0 = q_grid0(), watch_reset(), upto(13.5);
            if (gl_air[0] != 3)
                bad++, snprintf(d, sizeof d, "way %d: %d in the air", jump, gl_air[0]);
            if (jump == 1)
                w_arrseek(3), frames(64, 32);
            else
                upto(jump ? 16.05 : 14.05);
            if (nst != (jump ? 6 : 3))
                bad++, snprintf(d, sizeof d, "way %d: %d struck", jump, nst);
            if (jump == 0 && (gl_air[0] || gl_on[0]))
                bad++, snprintf(d, sizeof d, "still gliding after its item");
            frames(FD_SR * 4, 128), w_play(0), frames(FD_SR * 14, 512), why = all_off();
            if (why || d_voices())
                bad++, snprintf(d, sizeof d, "way %d: %s", jump, why ? why : "a voice hangs");
        }
        ok("the arrangement: an item's end, a jump, its loop", !bad, d);
    }
}

/* ------------------------------------------------------------------ 10: TUMBLE: its strikes have the track's shape for new notes */
static void tumbles(void)
{
    fd_shnow o[16];
    char d[200];
    int i, n, k, seen = 0, bad = 0;
    float lo = 0;
    fresh(EN_SUB), C(FC_SHAPE_DEF, 0, 0, 0, NB_START, -5), C(FC_SHAPE_DEF, 0, 0, 0, NB_NEXT, 1);
    C(FC_SEQ_TYPE, 0, SQ_TUMBLE, 0, 0, 0);
    for (i = 0; i < 3; i++)
        CC(FC_TUMBLE, 0, 0, 0, 60 + 5 * i, 0, 0);
    CC(FC_TUMBLE, 0, 0, 3, 0, 7, 0), go();
    for (k = 0; k < 4000; k++) {
        frames(32, 32), n = q_shapes(0, o);
        for (i = 0; i < n; i++)
            seen++, bad += o[i].to != 255 || o[i].come || o[i].clip != -1, lo = o[i].bend < lo ? o[i].bend : lo;
    }
    w_play(0), frames(FD_SR * 14, 512);
    snprintf(d, sizeof d, "%d struck, %d landed on, bent to %.2f", nst, nla, (double)lo);
    ok("TUMBLE's strikes bend by the track's shape and go to no next", nst > 2 && !nla && seen && !bad && lo < -4.5f && !all_off(), d);
}

/* ------------------------------------------------------------------ 11: anything at all, by chance, with shapes about */
static void afresh(int seed, const int *EN)             /* eight tracks, each with three clips that glide from chord to chord */
{
    int t, c, s;
    fresh(EN_SUB), g_seed = seed;
    for (t = 1; t < FD_NT; t++)
        engine(t, EN[(t + seed) % 12]);
    for (t = 0; t < FD_NT; t++)
        for (c = 0; c < 3; c++)
            for (s = 0; s < 16; s += 4)
                note(t, c, s, 40 + pick(40), 4), note(t, c, s, 40 + pick(40), 2), CC(FC_NOTE_SHAPE, t, c, s, -1, NB_NEXT, 1);
    w_play(1);
}
static void chance(void)
{
    static const int EN[12] = { EN_SUB, EN_FM, EN_PLUCK, EN_TONE, EN_ELASTI, EN_JUNE, EN_QUARTET, EN_WAVES, EN_STRUM, EN_EVIL, SAMPLER, EN_JUNE };
    char d[400] = "";
    int k, t, hung = 0, struck = 0, land = 0;
    for (k = 0; k < 20000; k++) {
        int c, s, p, to;
        if (k % 1000 == 0)
            afresh(809 + k, EN);
        c = pick(3), s = pick(16), p = 40 + pick(40), to = pick(FD_NT);
        t = pick(FD_NT);
        switch (pick(46)) {
        case 0: case 1: case 2: case 3: case 4: case 5: note(t, c, s, p, 1 + pick(8)); break;
        case 6: case 7: case 8: case 9: case 10: CC(FC_NOTE_SHAPE, t, c, P.t[t].clip[c].nn ? P.t[t].clip[c].n[pick(P.t[t].clip[c].nn)].step : 0, -1, NB_NEXT, (float)(pick(4) > 0)); break;
        case 11: case 12: CC(FC_NOTE_SHAPE, t, c, P.t[t].clip[c].nn ? P.t[t].clip[c].n[pick(P.t[t].clip[c].nn)].step : 0, -1, pick(8), (float)(pick(200) - 100)); break;
        case 13: C(FC_SHAPE_DEF, t, 0, 0, pick(9) - 1, (float)(pick(48) - 24)); break;
        case 14: CC(FC_NOTE_DEL, t, c, s, -1, 0, 0); break;
        case 15: CC(FC_NOTE_MOVE, t, c, P.t[t].clip[c].nn ? P.t[t].clip[c].n[0].step : 0, P.t[t].clip[c].nn ? P.t[t].clip[c].n[0].pitch : 0, pick(16 * 24), p); break;
        case 16: CC(FC_TRIG_SET, t, c, s, pick(7), pick(9), 0); break;
        case 17: CC(FC_FN, t, c, 0, 0, 1 + pick(LF_N - 1), 0), CC(FC_FN, t, c, 3, 0, pick(50), 0); break;
        case 18: CC(FC_FN, t, c, 1, 0, 0, 0); break;
        case 19: K(FC_CLIP_LEN, t, c, -1, 1 + pick(32), 0, 0, 0); break;
        case 20: case 21: case 22: case 23: K(FC_LAUNCH, t, c, -1, pick(4) > 0, 0, 0, 0); break;
        case 24: K(FC_LAUNCH, t, -1, -1, 1, 0, 0, 0); break;
        case 25: w_scene(c); break;
        case 26: w_play(pick(5) > 0); break;
        case 27: case 28: w_play(1); break;
        case 29: C(FC_TRACK_MUTE, t, pick(2), 0, 0, 0); break;
        case 30: C(FC_TRACK_SOLO, t, pick(4) == 0, 0, 0, 0); break;
        case 31: C(FC_DEVICE_POWER, t, pick(2), pick(4) > 0, 0, 0); break;
        case 32: if (!pick(6)) C(FC_ENGINE, t, EN[pick(12)], 0, 0, 0); break;
        case 33: if (!pick(8)) C(FC_MIDI_FX, t, 1, -1, pick(2) ? 1 + pick(14) : pick(2) ? MZ_MONITOR : MZ_HSCOPE, 0); break;
        case 34: C(FC_MIDI_FX, t, 0, 0, 0, 0); break;
        case 35: route(4 * t + 1, 4 * to, pick(8) ? 0 : 2, 0); break;
        case 36: route(4 * t + 1, 35, pick(2), pick(6) ? FD_MPE : (float)(1 + t)); break;
        case 37: w_bpm((float)(40 + pick(250))); break;
        case 38: case 39: C(FC_PAD, t, p, pick(3) ? 100 : 0, 0, 0); break;
        case 40: C(FC_UNDO, -1, pick(2), 0, 0, 0); break;
        case 41: C(FC_SEQ_TYPE, t, pick(5) ? SQ_STEP : SQ_TUMBLE, 0, 0, 0); break;
        case 42: w_arrmode(pick(4) == 0), w_arrseek(pick(4)); break;
        case 43: K(FC_ARR_PUT, t, -1, -1, pick(4), 1 + pick(2), c, 0); break;
        case 44: K(FC_PARAM_SET, t, c, DV_SEQ, pick(2) ? CL_DIR : CL_SPEED, -1, 0, (float)(pick(4) + 1)); break;
        case 45: C(FC_EXPR, t, XS_BEND, pick(3) - 1, 0, (float)pick(3) / 2); break;
        }
        frames(32 * (1 + pick(40)), pick(3) ? 32 : 37);
        for (t = 0; t < FD_NT; t++) {
            fd_shnow o[16];
            const int n = q_shapes(t, o);
            int i;
            for (i = 0; i < n; i++)
                if (!(o[i].bend == o[i].bend) || fabsf(o[i].bend) > 97 || !(o[i].press >= 0 && o[i].press <= 1))
                    hung++, snprintf(d, sizeof d, "after %d: a bend of %f, a pressure of %f. ", k, (double)o[i].bend, (double)o[i].press);
        }
        struck += nst, land += nla, nst = nla = nmsg = 0;
        if (k % 1000 == 999) {                          /* all of it stopped, and every key let go: silence */
            const char *why;
            w_play(0);
            for (t = 0; t < FD_NT; t++) {
                int q;
                for (q = 40; q < 80; q++)
                    C(FC_PAD, t, q, 0, 0, 0);
                C(FC_EXPR, t, XS_BEND, -1, 0, 0.5f);
            }
            frames(FD_SR * 14, 512), why = all_off();
            if (why && !hung++)
                snprintf(d, sizeof d, "after %d things: %s. ", k + 1, why);
            memset(OUTN, 0, sizeof OUTN), nout_bad = 0;
        }
    }
    snprintf(d + strlen(d), sizeof d - strlen(d), "%d struck, %d landed on", struck, land);
    ok("20,000 things done by chance: nothing hangs, everything comes to rest", !hung && land > 1000, d);
}

/* ------------------------------------------------------------------ 12: a landed step's locks, and its SLIDE */
static void locks(void)
{
    enum { NF = FD_SR * 3 / 2 };
    static float A[NF + 64], B[NF + 64];
    char d[200];
    double before = 0, after = 0, all = 0;
    int run, k, j, at = 0;
    for (run = 0; run < 2; run++) {
        fresh(EN_SUB), four();
        if (run)
            w_lock(0, 0, 4, SY_CUT, 0.1f);
        go();
        for (k = 0; k < NF / 32; k++) {
            const float *o = w_render(32);
            for (j = 0; j < 32; j++)
                (run ? B : A)[k * 32 + j] = o[j];
            if (pos() < 4)
                at = (k + 1) * 32;
        }
    }
    for (k = 0; k < NF; k++)
        *(k < at ? &before : &after) += (double)(A[k] - B[k]) * (A[k] - B[k]), all += k < at ? 0 : (double)A[k] * A[k];
    snprintf(d, sizeof d, "before it %.1e, after it %.1f dB, %d landed", before, 10 * log10(after / all + 1e-12), nla);
    ok("a chord landed on brings its step's locks to the voices that go on", before == 0 && after > all * 0.05 && nla >= 6 && nst == 3, d);
}

/* ------------------------------------------------------------------ 13: the file */
static int same_shape(const fd_note *a, const fd_note *b)
{
    const fd_shape x = m_shape_of(a), y = m_shape_of(b);
    return !memcmp(&x, &y, sizeof x);
}
static fd_project Q1, Q2;
static void file(void)
{
    static const char *const BAD[] = { "[0,0,60,100,24,100,0,1,99,1,400,-99,5,-999,-3,250]", "[4,0,62,100,24,100,0,1,\"x\",\"y\",{},[],false,1e999,-1e999,1e300]", "[8,0,64,100,24,100,0,1,-3.25,40]", "[12,0,65,100,24,100,0,1,0,25,40,0,0,0,0,0]" };
    char d[400], *a, *b;
    size_t na = 0, nb = 0;
    int i, k, bad = 0, shaped = 0;
    fresh(EN_SUB), g_seed = 5;
    for (i = 0; i < 200; i++) {
        const int s = pick(64), p = 30 + pick(60);
        CC(FC_CLIP_LEN, 0, 0, 64, 0, 0, 0), note(0, 0, s, p, 1 + pick(5));
        for (k = pick(5); k > 0; k--)
            shape(0, 0, s, p, pick(8), (float)(pick(4800) - 2400) / 100);
    }
    C(FC_SHAPE_DEF, 3, 0, 0, NB_START, -2.5f), C(FC_SHAPE_DEF, 3, 0, 0, NB_NEXT, 1);
    a = st_to_text(&P, &na), k = st_from_text(&Q1, a, na), b = st_to_text(&Q1, &nb);
    for (i = 0; i < P.t[0].clip[0].nn; i++)
        shaped += m_shaped(&P.t[0].clip[0].n[i]), bad += !same_shape(&P.t[0].clip[0].n[i], &Q1.t[0].clip[0].n[i]);
    snprintf(d, sizeof d, "%d notes, %d shaped, %d differ; the two texts are %d and %d long", P.t[0].clip[0].nn, shaped, bad, (int)na, (int)nb);
    ok("saved, opened and saved again: the same to the letter", k && !bad && shaped > 60 && na == nb && !memcmp(a, b, na) && !memcmp(&P.t[3].defshape, &Q1.t[3].defshape, sizeof(fd_shape)) && m_sh_any(&Q1.t[3].defshape), d);
    free(b);
    {   /* what an older beta reads: a note's first eight numbers. The same notes, plain */
        char *q = malloc(na + 1), *w = q;
        const char *r = a;
        size_t n;
        int depth, commas = 0;
        const char *notes = 0;
        for (; *r; r++) {                               /* within "notes":[[..]..]: from the eighth comma to the bracket is left out */
            if (!notes && !strncmp(r, "\"notes\":[", 9))
                notes = r;
            if (notes && r > notes + 8) {
                depth = *r == '[' ? 1 : *r == ']' ? -1 : 0;
                if (depth == 1) commas = 1;
                else if (depth == -1 && !commas) notes = 0;
                else if (depth == -1) commas = 0;
                else if (*r == ',' && commas) commas++;
                if (commas > 8)
                    continue;
            }
            *w++ = *r;
        }
        *w = 0, n = (size_t)(w - q), k = st_from_text(&Q2, q, n);
        for (i = bad = 0; i < P.t[0].clip[0].nn; i++) {
            fd_note x = P.t[0].clip[0].n[i];
            m_shape_set(&x, -1, 0), bad += memcmp(&x, &Q2.t[0].clip[0].n[i], sizeof x) != 0;
        }
        snprintf(d, sizeof d, "%d of %d notes differ; %d letters less", bad, Q2.t[0].clip[0].nn, (int)(na - n));
        ok("only the first eight numbers of a note read, as before 809: the same notes, plain", k && !bad && n < na && Q2.t[0].clip[0].nn == P.t[0].clip[0].nn, d);
        free(q);
    }
    free(a);
    {   /* numbers out of range, and nonsense */
        char *p, *t;
        size_t n = 0;
        fresh(EN_SUB), note(0, 0, 0, 60, 1);
        t = st_to_text(&P, &n), p = strstr(t, "\"notes\":[[");
        d[0] = 0;
        for (i = 0, bad = !p; p && i < 4; i++) {
            char *u = malloc(n + 200);
            const char *e = strchr(p, ']');
            const int m = (int)(p - t) + 9;
            float v[NB_N];
            const int z = sprintf(u, "%.*s%s%s", m, t, BAD[i], e + 1);
            k = st_from_text(&Q1, u, (size_t)z), free(u);
            if (!k || Q1.t[0].clip[0].nn != 1) {
                bad++, snprintf(d, sizeof d, "line %d was not read", i);
                continue;
            }
            m_shape(&Q1.t[0].clip[0].n[0], v);
            for (k = 0; k < NB_N; k++)
                bad += !(v[k] >= M_SHAPE_LO[k] && v[k] <= M_SHAPE_HI[k]);
            if (i == 0) bad += v[NB_START] != 24 || v[NB_IN] != 5 || v[NB_OUT] != 100 || v[NB_NEXT] != 1 || v[NB_CURVE] != -100 || v[NB_PRESS0] != 0 || v[NB_PRESS1] != 100;
            if (i == 1) bad += v[NB_START] != 0 || v[NB_IN] != 25 || v[NB_OUT] != 40 || v[NB_END] != 0 || v[NB_NEXT] != 0;
            if (i == 2) bad += fabsf(v[NB_START] + 3.3f) > 0.051f || v[NB_IN] != 40 || v[NB_OUT] != 40;
            if (i == 3) bad += m_shaped(&Q1.t[0].clip[0].n[0]);
        }
        free(t);
        ok("numbers out of range are brought in, and nonsense is plain", !bad, d);
    }
}

/* ------------------------------------------------------------------ 14: every way to copy a note */
static int KB(int op, int t, int c, int a, int b, int d, const uint8_t *blob, int n)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, 0 };
    fd_reply r;
    fd_cmd_apply(&k, (const char *)blob, n, &r);
    return r.err[0] ? -1 : r.result;
}
static int w_copy(void) { CC(FC_CLIP_COPY, 0, 0, 1, 2, 0, 0); return 102; }
static int w_hold(void) { CC(FC_CLIP_HOLD, 0, 0, 0, 0, 0, 0), CC(FC_CLIP_PUT, 1, 3, 0, 0, 0, 0); return 103; }
static int w_move(void) { CC(FC_CLIP_MOVE, 0, 0, 1, 1, 0, 0); return 101; }
static int w_track(void) { C(FC_TRACK_COPY, 1, 0, 0, 0, 0); return 100; }
static int w_row(void) { C(FC_SCENE_OP, -1, 0, 0, 0, 0), C(FC_SCENE_OP, -1, 5, 1, 0, 0); return 5; }
static int w_rows(void) { note(0, 1, 0, 50, 1), KB(FC_SCENE_OP, -1, -1, 0, 3, 0, 0, 0), C(FC_UNDO, -1, 0, 0, 0, 0); return 0; }
static int w_double(void) { CC(FC_CLIP_OP, 0, 0, 1, 0, 0, 0); return 1000; }
static int w_loopnew(void) { CC(FC_CLIP_OP, 0, 0, 5, 2, 0, 0); return 2; }
static int w_crop(void) { CC(FC_CLIP_LOOP, 0, 0, 0, 12, 0, 0), CC(FC_CLIP_OP, 0, 0, 4, 0, 0, 0); return 0; }
static int w_rot(void) { CC(FC_STEP_TOOL, 0, 0, TL_ROTATE, -1, 3, 0); return 0; }
static int w_shift(void) { CC(FC_STEP_TOOL, 0, 0, TL_SHIFT, -1, 2, 0); return 0; }
static int w_rev(void) { CC(FC_STEP_TOOL, 0, 0, TL_REVERSE, -1, 0, 0); return 0; }
static int w_exact(void) { CC(FC_CLIP_OP, 0, 0, 2, 0, 0, 0); return 0; }
static int w_drag(void) { CC(FC_NOTE_MOVE, 0, 0, 0, 60, 24 * 5, 70); return 0; }
static int w_pitch(void) { CC(FC_NOTE_EDIT, 0, 0, 0, 60, 2, 72), CC(FC_NOTE_EDIT, 0, 0, 4, 64, 4, 24 * 6); return 0; }
static int w_gmove(void) { static const uint8_t b[] = { 0, 60, 62, 4, 64, 66, 8, 67, 69 }; KB(FC_NOTE_GROUP, 0, 0, 0, 24, 0, b, 9); return 0; }
static int w_gcopy(void) { static const uint8_t b[] = { 0, 60, 62, 4, 64, 66, 8, 67, 69 }; KB(FC_NOTE_GROUP, 0, 0, 1, 24, 0, b, 9); return 1000; }
static int w_gput(void)
{
    uint8_t b[3 * 18];
    int i;
    for (i = 0; i < 3; i++) {
        const fd_note *n = &P.t[0].clip[0].n[i];
        const fd_shape s = m_shape_of(n);
        const uint8_t q[9] = { n->step, (uint8_t)n->micro, n->pitch, n->vel, (uint8_t)n->len, (uint8_t)(n->len >> 8), n->nch, n->cond, n->nrt };
        memcpy(b + 18 * i, q, 9), m_sh_bytes(&s, b + 18 * i + 9);
    }
    KB(FC_NOTE_GROUP, 1, 0, 4, 0, 0, b, 54);
    return 100;
}
static int item(int t, int i) { return 100 * t + (i < P.t[t].na ? P.t[t].arr[i].clip : 99); }     /* the clip of a track's item */
static int w_own(void) { K(FC_ARR_PUT, 0, -1, -1, 0, 2, 0, 0); return K(FC_ARR_EDIT, 0, -1, -1, 0, 6, 0, 0); }
static int w_ownsplit(void) { w_own(), K(FC_ARR_EDIT, 0, -1, -1, 0, 3, 16, 0); return item(0, 1); }
static int w_owncopy(void) { w_own(), K(FC_ARR_EDIT, 0, -1, -1, 0, 4, 0, 0); return item(0, 1); }
static int w_lay(void)
{
    const fd_cmd k = { FC_ARR_LAY, 0, 0, 1, -1, -1, 0, 0, 16, 0, 0 };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
    return item(1, 0);
}
static int w_items(void)
{
    static const uint8_t b[5] = { 0, 0, 0, 0, 0 };
    K(FC_ARR_PUT, 0, -1, -1, 0, 1, 0, 0), KB(FC_ARR_GROUP, -1, -1, 1, 32, 1, b, 5);
    return item(1, 0);
}
static int w_undo(void) { KB(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0, 0), C(FC_UNDO, -1, 0, 0, 0, 0); return 0; }
static int w_file(void) { a_load(); return 0; }
static void copies(void)
{
    /* the act gives where they are after: 100 times the track and the clip, and 1000 where there are twice as many */
    static const struct { const char *name; int (*act)(void); } W[] = {
        { "a clip copied to another track", w_copy }, { "held and put", w_hold }, { "a clip moved", w_move }, { "a track copied", w_track }, { "a scene remembered", w_row }, { "a scene taken out, and undone", w_rows },
        { "a clip doubled", w_double }, { "its loop into a new clip", w_loopnew }, { "cropped to its loop", w_crop }, { "rotated", w_rot }, { "shifted", w_shift }, { "reversed", w_rev },
        { "put on its steps exactly", w_exact }, { "a note dragged", w_drag }, { "a note's pitch and start edited", w_pitch }, { "several notes moved", w_gmove }, { "several notes copied", w_gcopy }, { "several notes put in", w_gput },
        { "an item's own clip", w_own }, { "an own clip split", w_ownsplit }, { "an own clip copied", w_owncopy }, { "a clip laid on another track", w_lay }, { "items copied to another track", w_items },
        { "taken out, and undone", w_undo }, { "saved and opened", w_file } };
    char d[400] = "";
    int i, k, j, bad = 0;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        fd_note was[3];
        const fd_clip *c;
        int at, times;
        fresh(EN_SUB), engine(1, EN_SUB), chord(0, 60, 0, 0, 2), chord(4, 64, 0, 0, 2), chord(8, 67, 0, 0, 2);
        shape(0, 0, 0, 60, NB_START, -3.5f), shape(0, 0, 0, 60, NB_IN, 70), shape(0, 0, 4, 64, NB_NEXT, 1), shape(0, 0, 4, 64, NB_CURVE, -40), shape(0, 0, 8, 67, NB_END, 7), shape(0, 0, 8, 67, NB_PRESS1, 50), shape(0, 0, 8, 67, NB_OUT, 15);
        memcpy(was, P.t[0].clip[0].n, sizeof was);
        at = W[i].act(), times = at >= 1000 ? 2 : 1, at %= 1000;
        c = at >= 0 && at / 100 < FD_NT && at % 100 < FD_NCA ? &P.t[at / 100].clip[at % 100] : &P.t[7].clip[15];
        for (j = 0; j < 3; j++) {
            int n = 0;
            for (k = 0; k < c->nn; k++)
                n += same_shape(&c->n[k], &was[j]) && c->n[k].vel == was[j].vel;
            if (n != times)
                bad++, snprintf(d + strlen(d) % 300, 90, "%s: %d of shape %d, not %d (%d notes). ", W[i].name, n, j, times, c->nn);
        }
    }
    snprintf(d + strlen(d), 60, "%d ways", i);
    ok("every way to copy, move or keep a note brings its shape", !bad, d);

    /* which new notes take the track's shape: those a hand puts in, not those that are played */
    d[0] = 0;
    fresh(EN_SUB), C(FC_SHAPE_DEF, 0, 0, 0, NB_START, -5);
    CC(FC_NOTE_PUT, 0, 0, 0, 60, 100, 24), CC(FC_NOTE_TOGGLE, 0, 0, 1, 62, 0, 0);
    k = P.t[0].clip[0].nn == 2 && P.t[0].clip[0].n[0].sa == -50 && P.t[0].clip[0].n[1].sa == -50;
    ok("a note put in takes the track's shape for new notes", k, "");
    go(), C(FC_RECORD, -1, 1, 0, 0, 0), upto(4.2), C(FC_PAD, 0, 72, 100, 0, 0), frames(6000, 32), C(FC_PAD, 0, 72, 0, 0, 0), frames(3000, 32), C(FC_RECORD, -1, 0, 0, 0, 0);
    for (j = k = 0; j < P.t[0].clip[0].nn; j++)
        if (P.t[0].clip[0].n[j].pitch == 72)
            k += m_shaped(&P.t[0].clip[0].n[j]) ? 100 : 1;
    ok("one that is recorded is plain", k == 1, "");
    for (j = 0; j < 2; j++) {                           /* on the step and the pitch of a shaped one */
        fresh(EN_SUB), CC(FC_CAPTURE, 0, 0, 1, 0, 0, 0), note(0, 0, 2, 72, 1), shape(0, 0, 2, 72, NB_START, -5), shape(0, 0, 2, 72, NB_PRESS1, 40), go(), j ? 0 : C(FC_RECORD, -1, 1, 0, 0, 0);
        upto(j ? 2.2 : 18.2), C(FC_PAD, 0, 72, 77, 0, 0), frames(6000, 32), C(FC_PAD, 0, 72, 0, 0, 0), frames(3000, 32), j ? CC(FC_CAPTURE, 0, 0, 0, 0, 0, 0) : C(FC_RECORD, -1, 0, 0, 0, 0);
        k = P.t[0].clip[0].nn == 1 && P.t[0].clip[0].n[0].vel == 77 && !m_shaped(&P.t[0].clip[0].n[0]);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        ok(j ? "one captured onto a shaped note makes it plain, and undo gives the shape back" : "one recorded onto a shaped note makes it plain, and undo gives the shape back", k && P.t[0].clip[0].nn == 1 && P.t[0].clip[0].n[0].sa == -50 && P.t[0].clip[0].n[0].sq == 40, "");
    }
    fresh(EN_SUB), CC(FC_CAPTURE, 0, 0, 1, 0, 0, 0), C(FC_SHAPE_DEF, 0, 0, 0, NB_START, -5), go(), upto(2.2), C(FC_PAD, 0, 72, 100, 0, 0), frames(6000, 32), C(FC_PAD, 0, 72, 0, 0, 0), frames(3000, 32), k = CC(FC_CAPTURE, 0, 0, 0, 0, 0, 0);
    ok("and one that is captured afterwards", k == 1 && P.t[0].clip[0].nn == 1 && !m_shaped(&P.t[0].clip[0].n[0]), "");
}

/* ------------------------------------------------------------------ 15: the first pressure makes a mapping */
static int one(int op, int t, int a, int b, int d, float v)      /* a command that is a step of undo of its own */
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, op == FC_NOTE_SHAPE ? 0 : -1, -1, -1, a, b, d, v };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
    return r.err[0] ? -1 : r.result;
}
static void presses(void)
{
    static const struct { int e, id; const char *name; } W[] = { { EN_SUB, 8, "SUB" }, { EN_FM, 2, "FM" }, { EN_PLUCK, 1, "PLUCK" }, { EN_MULTI, 0, "MULTI" }, { EN_TONE, -2, "FM TONE" }, { EN_ELASTI, 71, "ELASTICAT" }, { EN_ZONES, 0, "ZONES" }, { EN_EVIL, 71, "EVIL GENIUS" },
        { SAMPLER, 7, "SAMPLER" }, { EN_JUNE, -1, "JUNE" }, { EN_QUARTET, -1, "QUARTET" }, { EN_WAVES, -1, "WAVES" }, { EN_STRUM, -1, "STRUM" }, { EN_BRACKISH, -1, "BRACKISH" }, { EN_BADREC, -1, "BAD RECEPTION" } };
    char d[500] = "";
    int i, bad = 0;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        int r, n0;
        fresh(W[i].e), note(0, 0, 0, 60, 4), note(0, 0, 4, 62, 4), n0 = P.t[0].nmap;
        r = one(FC_NOTE_SHAPE, 0, 0, 60, NB_PRESS1, 60);
        if (r != (W[i].id < 0 ? 0 : W[i].id + 1) || P.t[0].nmap != n0 + (W[i].id >= 0) || m_press_heard(&P.t[0]) != (W[i].id == -2 ? PH_NOT_MAPPED : W[i].id < 0 ? PH_OWN : PH_MAPPED))
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: %d, %d mappings. ", W[i].name, r - 1, P.t[0].nmap - n0);
        if (W[i].id < 0)
            continue;
        {
            const fd_map *m = &P.t[0].map[P.t[0].nmap - 1];
            if (m->layer != ML_EXP || m->src != XS_PRESS || m->param != W[i].id || m->inst != P.t[0].id_src || fabsf(m->a - 0.4f) > 1e-6f || (m->flags & MF_OFF))
                bad++, snprintf(d + strlen(d) % 300, 90, "%s: the mapping is wrong. ", W[i].name);
        }
        one(FC_NOTE_SHAPE, 0, 4, 62, NB_PRESS0, 30);
        if (P.t[0].nmap != n0 + 1)
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: a second one was made. ", W[i].name);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        if (P.t[0].nmap != n0 + 1)
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: undoing the second value took it out. ", W[i].name);
        C(FC_UNDO, -1, 0, 0, 0, 0);
        if (P.t[0].nmap != n0 || m_shaped(&P.t[0].clip[0].n[0]))
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: undone, it is still there. ", W[i].name);
        C(FC_UNDO, -1, 1, 0, 0, 0);
        if (P.t[0].nmap != n0 + 1 || !m_shaped(&P.t[0].clip[0].n[0]))
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: redone, it is not back. ", W[i].name);
        P.t[0].nmap = (uint8_t)n0;                      /* taken away by hand */
        one(FC_NOTE_SHAPE, 0, 4, 62, NB_PRESS0, 80);
        if (P.t[0].nmap != n0)
            bad++, snprintf(d + strlen(d) % 300, 90, "%s: taken away, it came again. ", W[i].name);
    }
    snprintf(d + strlen(d), 40, "%d instruments", i);
    ok("the first pressure is mapped once, undone with its value, and not made again once taken away", !bad, d);
    {   /* the first of them that has room for a fifth more, as it stands: a value set, then the value it goes to */
        static const struct { int e, a; float va; int b; float vb; int id; const char *name; } R[] = {
            { EN_SUB, SY_CUT, 0.8f, SY_LEVEL, 0.5f, SY_CUT, "SUB at 80 %" }, { EN_SUB, SY_CUT, 0.81f, SY_LEVEL, 0.5f, SY_LEVEL, "SUB at 81 %" }, { EN_SUB, SY_CUT, 1, SY_LEVEL, 0.9f, -1, "SUB, all of it open" },
            { EN_MULTI, 4, 0.5f, 0, 0.8f, 4, "MULTI at a half" }, { EN_TONE, 34, 0.5f, 34, 0.5f, 34, "FM TONE at a half" }, { EN_FM, 2, 0.95f, 15, 0.7f, 15, "FM with its INDEX up" }, { EN_ELASTI, 51, 0.3f, 51, 0.3f, 51, "ELASTICAT at 30 %" },
            { SAMPLER, SM_FILT, 1, SM_CUT, 0.5f, SM_CUT, "a sampler's filter on, at a half" }, { SAMPLER, SM_FILT, 1, SM_CUT, 1, SM_LEVEL, "a sampler's filter on, open" }, { SAMPLER, SM_CUT, 0.2f, SM_FILT, 0, SM_LEVEL, "a sampler's filter off" } };
        for (i = bad = 0, d[0] = 0; i < (int)(sizeof R / sizeof R[0]); i++) {
            int q, h;
            fresh(R[i].e), w_set(0, DV_SOUND, R[i].a, R[i].va), w_set(0, DV_SOUND, R[i].b, R[i].vb), note(0, 0, 0, 60, 4), q = m_press_param(&P.t[0]);
            h = one(FC_NOTE_SHAPE, 0, 0, 60, NB_PRESS1, 60);
            if (q != R[i].id || h != R[i].id + 1 || m_press_heard(&P.t[0]) != (R[i].id < 0 ? PH_NOT_MAPPED : PH_MAPPED))
                bad++, snprintf(d + strlen(d) % 300, 90, "%s: value %d, mapped to %d. ", R[i].name, q, h - 1);
        }
        snprintf(d + strlen(d), 40, "%d settings", i);
        ok("pressure is mapped to the first value with room for a fifth more, or to none", !bad, d);
    }
    fresh(EN_SUB), CC(FC_NOTE_PUT, 0, 0, 0, 60, 100, 24), i = one(FC_SHAPE_DEF, 0, 0, 0, NB_PRESS1, 60);
    ok("the track's shape for new notes makes one too", i == 9 && P.t[0].nmap == 1, "");
    one(FC_SHAPE_DEF, 0, 0, 0, NB_PRESS1, 70), C(FC_UNDO, -1, 0, 0, 0, 0), i = P.t[0].nmap == 0 && P.t[0].defshape.q == 70 && P.t[0].clip[0].nn == 1;
    one(FC_SHAPE_DEF, 0, 0, 0, NB_PRESS1, 80), i &= P.t[0].nmap == 0;
    fresh(EN_SUB), CC(FC_NOTE_PUT, 0, 0, 0, 60, 100, 24), one(FC_SHAPE_DEF, 0, 0, 0, NB_PRESS1, 60), C(FC_UNDO, -1, 0, 0, 0, 0), C(FC_UNDO, -1, 1, 0, 0, 0), i &= P.t[0].nmap == 1 && P.t[0].map[0].src == XS_PRESS;
    C(FC_UNDO, -1, 0, 0, 0, 0), C(FC_UNDO, -1, 0, 0, 0, 0), i &= P.t[0].clip[0].nn == 0 && P.t[0].nmap == 0 && P.t[0].defshape.q == 60;
    ok(".. as a step of undo of its own: undone, redone, and the note before it is the next one back", i, "");
    fresh(EN_SUB), note(0, 0, 0, 60, 4), C(FC_TRACK_TYPE, 1, TY_KIT, 0, 0, 0), CC(FC_NOTE_PUT, 1, 0, 0, 36, 100, 24);
    ok("a kit's notes, a strip's steps and a note that is not there refuse", one(FC_NOTE_SHAPE, 1, 0, 36, NB_START, 2) == -1 && one(FC_SHAPE_DEF, 1, 0, 0, NB_START, 2) == -1 && one(FC_NOTE_SHAPE, FD_NT, 0, 60, NB_START, 2) == -1
           && one(FC_NOTE_SHAPE, 0, 3, 60, NB_START, 2) == -1 && one(FC_NOTE_SHAPE, 0, 0, 60, NB_N, 2) == -1, "");
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); int slow; } PARTS[] = { { "model", model, 1 }, { "loop", loop, 1 }, { "lands", lands, 1 }, { "chance", chance, 1 }, { "strikes", strikes, 0 }, { "fars", fars, 0 }, { "shown", shown, 0 }, { "mpe", mpe, 0 }, { "keys", keys, 0 },
        { "steady", steady, 0 }, { "played", played, 0 }, { "hits", hits, 0 }, { "instruments", instruments, 0 }, { "middle", middle, 0 }, { "tumbles", tumbles, 0 }, { "locks", locks, 0 }, { "file", file, 0 }, { "copies", copies, 0 }, { "presses", presses, 0 } };
    int i, k;
    DIR = argc > 1 ? argv[1] : ".";
    for (i = 0; i < (int)(sizeof PARTS / sizeof PARTS[0]); i++) {
        int on = argc < 3;
        for (k = 2; k < argc; k++)
            on |= !strcmp(argv[k], PARTS[i].name) || (!strcmp(argv[k], "rest") && !PARTS[i].slow);
        if (on && !PARTS[i].slow) {                     /* (MULTI's and ZONES' sound) */
            char p[700];
            snprintf(p, sizeof p, "%s/sine.wav", DIR), wav(p);
        }
        if (on)
            PARTS[i].run();
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
