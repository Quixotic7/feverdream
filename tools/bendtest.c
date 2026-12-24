/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the pitch bend (docs/M0-AUDIT.md 793 on): every instrument and the sampler, played through the engine's
 * own calls, bent by the hand and measured: in tune at two down, two up and an octave up; smooth over the fastest
 * sweep there is; back where it was when let go; and the bend kept in a clip, played from it. No sound card.
 *
 *   fd-bendtest DIR           DIR: an empty folder, to write MULTI's and ZONES' sound into */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "device.h"
#include "june.h"
#include "multi.h"
#include "scenes.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
#define C(op, t, a, b, d, v) K(op, t, -1, -1, a, b, d, v)
#define KEY 60
#define SAMPLER -1

static const char *DIR;
#define NOUT (44100 * 10)
static float OUT[NOUT];
static long nout;
static void blocks(int n)
{
    int k;
    while (n-- > 0 && nout + 128 <= NOUT) {
        const float *o;
        mu_service();
        o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout++] = o[k] + o[128 + k];
    }
}
static void rec(double seconds) { blocks((int)(seconds * FD_SR / 128 + 0.5)); }

/* a sine at middle C, three seconds of it */
#define SECS 3
static void wav(const char *path)
{
    const int n = FD_SR * SECS, bytes = n * 2;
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
static void sound(int place)
{
    static char blob[24 + 4 * FD_SR * SECS];
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 0, -1, -1, -1, place, 0, 0, 0 };
    fd_reply r;
    int i;
    snprintf(blob, 24, "SINE");
    for (i = 0; i < FD_SR * SECS; i++) {
        const float v = 0.5f * (float)sin(2 * M_PI * 261.6255653 * i / FD_SR);
        memcpy(blob + 24 + 4 * i, &v, 4);
    }
    fd_cmd_apply(&k, blob, (int)sizeof blob, &r);
}
static void src(int id, float v) { K(FC_PARAM_SET, 0, -1, -1, id, -2, (int)P.t[0].id_src, v); }

static void setup(int e)
{
    char p[700], s[900];
    srand(1), w_init(), w_new(), w_bpm(120), nout = 0;
    if (e == SAMPLER) {
        C(FC_TRACK_TYPE, 0, TY_SAMPLER, 0, 0, 0), sound(0);
        return;
    }
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0), C(FC_ENGINE, 0, e, 0, 0, 0);
    snprintf(p, sizeof p, "%s/sine.wav", DIR);
    if (e == EN_ELASTI)
        sound(0);
    if (e == EN_MULTI) {
        fd_reply r;
        FILE *f;
        snprintf(s, sizeof s, "%s/sine.sfz", DIR);
        if ((f = fopen(s, "w")))
            fputs("<region> sample=sine.wav lokey=0 hikey=127 pitch_keycenter=60\n", f), fclose(f);
        {
            const fd_cmd k = { FC_PAD_FILE, 0, 0, 0, -1, -1, -1, 0, 0, 0, 0 };
            fd_cmd_apply(&k, s, (int)strlen(s), &r);
        }
        mu_follow();
    }
    if (e == EN_ZONES) {
        const fd_cmd k = { FC_ZONE, 0, 0, 0, -1, -1, -1, 1, 0, 127, 0 };
        fd_reply r;
        fd_cmd_apply(&k, p, (int)strlen(p), &r);
        C(FC_ZONE, 0, 0, 0, ZF_ROOT, 60);
        mu_follow(), rec(0.05), mu_follow();
    }
    if (e == EN_JUNE)                                   /* (a sound that stands still, so what moves it is the bend) */
        src(JU_CHORUS, 0), src(JU_PWMBY, JU_BY_MAN);
    if (e == EN_BRACKISH)
        src(BK_SLOSH, 0), src(BK_WATER, 0), src(BK_MATERIAL, 3), src(BK_RING, 1), src(BK_CREATURE, 0), src(BK_MOTION, 0), src(BK_RAIN, 0);
    rec(0.1), nout = 0;
}
static void range(int st) { K(FC_PARAM_SET, 0, -1, DV_PADS, PD_RANGE, -1, 0, (float)st); }
static void bend(float to, int ms) { C(FC_EXPR, 0, XS_BEND, ms, 0, to); }

/* the lowest strong tone in 32,768 samples from `at`, in Hz: a spectrum, its lowest peak a quarter as strong as the strongest, read between the bins as a Hann window's own shape gives it */
#define FN 32768
static double RE[FN], IM[FN], MAG[FN / 2];
static double tone(long at)
{
    int i, j, len;
    double top = 0;
    if (at < 0 || at + FN > nout)
        return 0;
    for (i = 0; i < FN; i++)
        RE[i] = OUT[at + i] * (0.5 - 0.5 * cos(2 * M_PI * i / FN)), IM[i] = 0;
    for (i = 1, j = 0; i < FN; i++) {
        int bit = FN >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            const double t = RE[i];
            RE[i] = RE[j], RE[j] = t;
        }
    }
    for (len = 2; len <= FN; len <<= 1)
        for (i = 0; i < FN; i += len)
            for (j = 0; j < len / 2; j++) {
                const double a = -2 * M_PI * j / len, c = cos(a), s = sin(a), x = RE[i + j + len / 2] * c - IM[i + j + len / 2] * s, y = RE[i + j + len / 2] * s + IM[i + j + len / 2] * c;
                RE[i + j + len / 2] = RE[i + j] - x, IM[i + j + len / 2] = IM[i + j] - y, RE[i + j] += x, IM[i + j] += y;
            }
    for (i = 0; i < FN / 2; i++)
        MAG[i] = sqrt(RE[i] * RE[i] + IM[i] * IM[i]);
    for (i = 40; i < 6000; i++)
        top = MAG[i] > top ? MAG[i] : top;
    for (i = 40; i < 6000; i++)
        if (MAG[i] > 0.25 * top && MAG[i] >= MAG[i - 1] && MAG[i] > MAG[i + 1] && MAG[i] >= MAG[i - 2] && MAG[i] >= MAG[i + 2]) {
            const int up = MAG[i + 1] > MAG[i - 1];
            const double a = (up ? MAG[i + 1] : MAG[i - 1]) / MAG[i], d = (2 * a - 1) / (a + 1);
            return (i + (up ? d : -d)) * FD_SR / FN;
        }
    return 0;
}
/* the sharpest corner between two times: the largest second difference, which a click or a step in the pitch's own wave makes */
static double corner(double a, double b)
{
    long i, ia = (long)(a * FD_SR) + 1, ib = (long)(b * FD_SR);
    double m = 0;
    for (i = ia; i < ib && i + 1 < nout; i++) {
        const double x = fabs((double)OUT[i + 1] - 2 * (double)OUT[i] + OUT[i - 1]);
        m = x > m ? x : m;
    }
    return m;
}
static double cents(double f, double g) { return f > 0 && g > 0 ? 1200 * log2(f / g) : 9999; }

/* ------------------------------------------------ the lane BEND: recorded, played, drawn, cleared (796)
 * SUB on track 1, a clip of sixteen steps playing at 120, a step 125 ms long; at `pos` steps from its start */
static int64_t T0;
static void upto(double pos) { while ((double)(Q.tick - T0) < pos * FD_STEP) nout = 0, blocks(1); }
static float at(int step) { const fd_lock *l = m_lock_get(&P.t[0].clip[0], step, P.t[0].id_mix, MX_BEND); return l ? l->v : -1; }
static int nat(void) { int i, k = 0; for (i = 0; i < FD_NS; i++) k += at(i) >= 0; return k; }
static int way(void) { return m_lmode_get(&P.t[0].clip[0], P.t[0].id_mix, MX_BEND); }
static float wheel(void) { return md_expr(0, XS_BEND); }
static const char *lane(char *o)                        /* the lane in words: "4:.50 5:1.00" */
{
    int i, k = 0;
    for (o[0] = 0, i = 0; i < 64 && k < 300; i++)
        if (at(i) >= 0)
            k += sprintf(o + k, "%d:%.2f ", i, (double)at(i));
    return o;
}
static int is(const char *want)                         /* "4 .5, 5 1": those steps and no others */
{
    int s, n = 0;
    float v;
    for (; *want; want += strcspn(want, ",") + (strchr(want, ',') != 0)) {
        if (sscanf(want, " %d %f", &s, &v) != 2 || fabsf(at(s) - v) > 0.02f)
            return 0;
        n++;
    }
    return n == nat();
}
static void clip16(int record)
{
    setup(0);
    w_toggle(0, 0, 0, KEY), K(FC_CLIP_LEN, 0, 0, -1, 16, 0, 0, 0);
    K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0);
    if (record)
        C(FC_RECORD, -1, 1, 0, 0, 0);
    w_play(1);
    T0 = Q.tick;
}
static void put(int step, float v) { K(FC_PARAM_SET, 0, 0, -1, MX_BEND, step, (int)P.t[0].id_mix, v); }
static void lanes(void)
{
    char d[400];
    int i, bad;
    static float A[2048], B[2048];

    clip16(1), upto(4.5), bend(1, 40), upto(8.5), bend(0.5f, -1), upto(12);
    ok("a bend with Record on is kept in the clip, a lock a step, from its first step to where it rests", is("4 .5, 5 1, 6 1, 7 1, 8 1, 9 .62, 10 .5"), lane(d));     /* (let go half a step before 9: 62 of its 80 ms on) */
    ok("its lane plays by itself, in a line", way() == LANE_GLIDE, "");
    for (upto(16), i = 0; Q.tick - T0 < 32 * FD_STEP && i < 2048; i++)
        nout = 0, blocks(1), A[i] = wheel();
    C(FC_RECORD, -1, 0, 0, 0, 0);
    ok("the next time round it is heard: bent, and back", A[(int)(6.5 * i / 16)] > 0.98f && fabsf(A[(int)(2.0 * i / 16)] - 0.5f) < 0.01f && fabsf(A[(int)(12.0 * i / 16)] - 0.5f) < 0.01f, "");
    ok("and nothing more is written by its playing", is("4 .5, 5 1, 6 1, 7 1, 8 1, 9 .62, 10 .5"), lane(d));
    w_play(0), rec(0.2);
    ok("stopped, it rests", fabsf(wheel() - 0.5f) < 0.001f, "");
    C(FC_UNDO, -1, 0, 0, 0, 0);
    ok("one undo takes it all out", nat() == 0 && way() == LANE_TRIG, lane(d));
    C(FC_UNDO, -1, 1, 0, 0, 0);
    ok("and a redo brings it back", nat() > 5 && way() == LANE_GLIDE, lane(d));

    clip16(0), upto(4.5), bend(1, 40), upto(8.5);
    bad = wheel() < 0.99f, bend(0.5f, -1), upto(12);
    ok("without Record a bend is played and gone", !bad && nat() == 0, lane(d));

    clip16(1), upto(4.2), bend(0, 40), upto(4.45), bend(0.5f, -1), upto(12);      /* 31 ms down of 40, and back */
    ok("a bend between two steps is kept, its furthest point on the nearer step, and at rest before and after", is("3 .5, 4 .1, 5 .44, 6 .5"), lane(d));
    clip16(1), upto(4.05), bend(0, 40), upto(4.35), bend(0.5f, -1), upto(12);
    ok(".. early in it too", at(4) >= 0 && at(4) < 0.2f && at(3) == 0.5f && at(5) == 0.5f && nat() == 3, lane(d));

    clip16(1), put(0, 0.75f), put(8, 0.75f), K(FC_LANE_MODE, 0, 0, -1, MX_BEND, LANE_GLIDE, (int)P.t[0].id_mix, 0);
    upto(3.5);
    bad = fabsf(wheel() - 0.75f) > 0.01f;
    bend(0, 40), upto(6.5), bend(0.5f, -1), upto(7.6);
    ok("over a lane that is there the hand is heard, and let go it goes back to the lane, not to rest", !bad && fabsf(wheel() - 0.75f) < 0.01f, "");
    upto(12);
    ok("and only the steps it passed are written over", at(0) == 0.75f && fabsf(at(3) - 0.75f) < 0.01f && at(4) < 0.01f && at(5) < 0.01f && at(6) < 0.01f && fabsf(at(8) - 0.75f) < 0.01f && fabsf(at(7) - 0.58f) < 0.02f, lane(d));

    clip16(1), upto(6.5), bend(1, 40), upto(9.5), C(FC_RECORD, -1, 0, 0, 0, 0), upto(10.5);
    bad = nat(), bend(0.5f, -1), upto(12);
    ok("Record off while it is bent: at rest from the next step", is("6 .5, 7 1, 8 1, 9 1, 10 .5") && bad == nat(), lane(d));
    clip16(1), upto(6.5), bend(1, 40), upto(9.5), w_play(0), rec(0.1), bend(0.5f, -1), rec(0.2);
    ok(".. and the clock stopped", is("6 .5, 7 1, 8 1, 9 1, 10 .5"), lane(d));
    clip16(1), upto(6.5), bend(1, 40), upto(9.5), C(FC_RECORD, -1, 0, 0, 0, 0), C(FC_UNDO, -1, 0, 0, 0, 0), upto(12), bend(0.5f, -1);
    ok(".. and undone at once: nothing comes after it", nat() == 0, lane(d));
    clip16(0), upto(6.2), bend(1, 40), upto(6.9), C(FC_RECORD, -1, 1, 0, 0, 0), upto(8.5), bend(0.5f, -1), upto(12);
    ok("Record on while it is bent: from where it is", at(6) > 0.98f && at(7) > 0.98f && at(8) > 0.98f && at(10) == 0.5f, lane(d));

    clip16(1), upto(14.5), bend(1, 40), upto(18.5), bend(0.5f, -1), upto(24);
    ok("over the loop's end", at(14) == 0.5f && at(15) == 1 && at(0) == 1 && at(1) == 1 && at(2) == 1 && at(4) == 0.5f && at(13) < 0, lane(d));
    clip16(1), upto(4.5), bend(1, 40), upto(16 + 10.5), bend(0.5f, -1), upto(31);
    for (bad = 0, i = 0; i < 16; i++)
        bad += fabsf(at(i) - 1) > 0.02f;
    ok("held for longer than the loop: let go, it is where it was the time before", bad == 0 && fabsf(wheel() - 1) < 0.02f, lane(d));

    clip16(1), upto(2.5);
    for (i = 0; i < 2048 && Q.tick - T0 < 14 * FD_STEP; i++) {
        const double x = (double)(Q.tick - T0) / FD_STEP;
        C(FC_EXPR, 0, XS_BEND, 0, 0, x > 12.5 ? 0.5f : 0.5f + 0.5f * (float)sin(2 * M_PI * (x - 2.5) / 10));
        nout = 0, blocks(1), A[i] = wheel();
    }
    bad = i, C(FC_RECORD, -1, 0, 0, 0, 0), upto(18.5);
    for (i = 0; i < bad; i++)
        nout = 0, blocks(1), B[i] = wheel();
    {
        float m = 0;
        for (i = 0; i < bad; i++)
            m = fabsf(A[i] - B[i]) > m ? fabsf(A[i] - B[i]) : m;
        snprintf(d, sizeof d, "at most %.3f of the wheel's way apart", (double)m);
        ok("a slow bend by a wheel is heard again as it was played, when it was played", m < 0.08f, d);     /* (a line from step to step: a corner between two is cut) */
    }

    clip16(1), upto(4.5);
    K(FC_MIDI_IN, 0, -1, -1, 0xE0, 127, 127, 0), upto(6.5), K(FC_MIDI_IN, 0, -1, -1, 0xE0, 0, 64, 0), upto(9);
    ok("a keyboard's wheel is recorded in the same way", at(4) == 0.5f && at(5) == 1 && at(6) == 1 && at(7) == 0.5f && nat() == 4, lane(d));

    clip16(0), put(4, 1), put(8, 0);
    ok("it is drawn as any lane: a lock on a step", is("4 1, 8 0") && way() == LANE_TRIG, lane(d));
    K(FC_PARAM_UNLOCK, 0, 0, -1, MX_BEND, 4, (int)P.t[0].id_mix, 0);
    ok("and a lock is taken off", is("8 0"), lane(d));
    put(8, 7), put(9, -3);
    ok("kept inside what it can be", is("8 1, 9 0"), lane(d));
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, -1, DV_MIX, -1, MX_BEND, -1, 0, 0.7f };
        fd_reply r;
        bad = fd_cmd_apply(&k, 0, 0, &r);
        ok("without a step it is no value to set", !bad && !strcmp(r.err, "The bend is kept on a clip's steps"), r.err);
    }
    clip16(0), w_toggle(0, 0, 4, KEY), put(4, 1), upto(4.5), bad = wheel() > 0.98f, upto(8);
    ok("TRIG: a step's lock holds until the next note", bad && wheel() > 0.98f, "");
    upto(16.5);
    ok(".. and is let go by it", fabsf(wheel() - 0.5f) < 0.01f, "");
    clip16(0), put(4, 1), put(8, 0), K(FC_LANE_MODE, 0, 0, -1, MX_BEND, LANE_HOLD, (int)P.t[0].id_mix, 0), upto(6);
    bad = wheel() > 0.98f, upto(10);
    ok("HOLD: until the next lock", bad && wheel() < 0.02f, "");
    clip16(0), put(4, 1), K(FC_LANE_MODE, 0, 0, -1, MX_BEND, LANE_STEP, (int)P.t[0].id_mix, 0), upto(4.8);
    bad = wheel() > 0.98f, upto(6);
    ok("STEP: for its own step", bad && fabsf(wheel() - 0.5f) < 0.01f, "");
    clip16(0), put(4, 1), K(FC_LANE_MODE, 0, 0, -1, MX_BEND, LANE_HOLD, (int)P.t[0].id_mix, 0), upto(6), bend(0, 40), upto(7);
    ok("a hand is heard over the lane", wheel() < 0.02f, "");
    K(FC_LAUNCH, 0, -1, -1, 1, 0, 0, 0), bend(0.5f, -1), upto(12);
    ok("the clip stopped: the lane holds nothing", fabsf(wheel() - 0.5f) < 0.01f, "");
    {
        uint32_t oi;
        int op;
        C(FC_TRACK_TYPE, 1, TY_SYNTH, 0, 0, 0);
        ok("a clip copied to another track takes it along", r_lock_carry(&P, 0, 1, P.t[0].id_mix, MX_BEND, &oi, &op) && oi == P.t[1].id_mix && op == MX_BEND && !r_lock_carry(&P, 0, FD_NT, P.t[0].id_mix, MX_BEND, &oi, &op), "");
    }
}

/* A wheel's places, joined (794): told sixty times a second, as a page tells of a finger, the bend never stands still between two of them. Told seldom, it is
 * at each within 10 ms, and waits there */
static void joined(void)
{
    char d[100];
    int k, j, still = 0, late = 0;
    setup(SAMPLER), range(24);
    for (k = 1; k <= 8; k++) {
        bend(0.5f + 0.05f * (float)k, 0);
        for (j = 0; j < 6; j++) {                       /* six blocks: 17 ms */
            const float was = md_expr(0, XS_BEND);
            blocks(1), still += k > 1 && md_expr(0, XS_BEND) <= was;
        }
    }
    snprintf(d, sizeof d, "%d of 42 blocks still", still), ok("a wheel told of sixty times a second is a line, not steps", still == 0, d);
    for (k = 1; k <= 4; k++)
        blocks(40), bend(0.5f - 0.1f * (float)k, 0), blocks(4), late += fabsf(md_expr(0, XS_BEND) - (0.5f - 0.1f * (float)k)) > 1e-4f;
    snprintf(d, sizeof d, "%d of 4 late", late), ok("and one told of seldom is there at once", late == 0, d);
}

/* The two values in a project's file (793): written only when they are not what a new track has, so that a file without them is as it was; read back as they
 * were; a file from before them, and one with a number that is none of theirs, opens with OFF and 2 */
static int kept(const fd_project *p, int t, int on, int range) { return p->t[t].bend == on && p->t[t].brange == range; }
static void saved(void)
{
    static fd_project q;
    static char old[1 << 20];
    size_t n = 0, m = 0;
    char *s, *w;
    FILE *f;
    int t, same = 1;
    w_init();
    s = st_to_text(&P, &n);
    ok("a project that uses neither has no word of them in its file", s && !strstr(s, "\"bend\"") && !strstr(s, "\"brange\""), "");
    free(s);
    K(FC_PARAM_SET, 1, -1, DV_PADS, PD_BEND, -1, 0, 1), K(FC_PARAM_SET, 1, -1, DV_PADS, PD_RANGE, -1, 0, 24), K(FC_PARAM_SET, 2, -1, DV_PADS, PD_RANGE, -1, 0, 7);
    K(FC_TRACK_COPY, 4, -1, -1, 1, 0, 0, 0), t = kept(&P, 4, 1, 24), K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
    ok("a track copied takes both with it, and an undo gives back what was there", t && kept(&P, 4, 0, 2) && kept(&P, 1, 1, 24), "");
    s = st_to_text(&P, &n);
    memset(&q, 0, sizeof q);
    ok("both are read back as they were saved, on and off", s && st_from_text(&q, s, n) == 1 && kept(&q, 1, 1, 24) && kept(&q, 2, 0, 7) && kept(&q, 3, 0, 2), "");
    w = s ? strstr(s, "\"brange\":24") : 0;
    if (w)
        memcpy(w, "\"brange\":99", 11);
    memset(&q, 0, sizeof q);
    ok("a range that is none of the thirteen becomes one of them", w && st_from_text(&q, s, n) == 1 && q.t[1].brange >= 1 && q.t[1].brange <= 24, "");
    free(s);
    f = fopen("tests/fixtures/demo.v1.json", "rb"), m = f ? fread(old, 1, sizeof old, f) : 0;
    if (f)
        fclose(f);
    memset(&q, 1, sizeof q);
    m = m && st_from_text(&q, old, m) == 1;
    for (t = 0; t < FD_NT; t++)
        same &= kept(&q, t, 0, 2);
    ok("a project from before them opens with PAD BEND off and a range of 2 on every track", m && same, "");
}

int main(int argc, char **argv)
{
    char d[400], n[200], p[700];
    int e, i;
    if (argc < 2) {
        fprintf(stderr, "fd-bendtest DIR\n");
        return 2;
    }
    DIR = argv[1];
    snprintf(p, sizeof p, "%s/sine.wav", DIR), wav(p);
    if (argc > 2)                                       /* the lane alone */
        return saved(), joined(), lanes(), failed != 0;
    for (e = SAMPLER; e < EN_N; e++) {
        static const struct { int st, range; float to; } B[] = { { 2, 2, 1 }, { -2, 2, 0 }, { 12, 12, 1 }, { 12, 24, 0.75f }, { -5, 10, 0.25f } };
        const char *const name = e == SAMPLER ? "SAMPLER" : FD_ENGINE_NAME[e];
        for (i = 0; i < 5; i++) {
            double f0, f1;
            const int st = e == EN_BADREC ? 0 : B[i].st;        /* (a radio has no note of its own to bend: it stays where it is, 808) */
            if (e == EN_JUNE && B[i].range > 12)
                continue;
            setup(e), range(B[i].range);                /* the same key struck twice from the same start: left alone, and bent */
            C(FC_PAD, 0, KEY, 100, 0, 0), rec(1.05), f0 = tone((long)(0.3 * FD_SR));
            setup(e), range(B[i].range);
            C(FC_PAD, 0, KEY, 100, 0, 0), rec(0.15), bend(B[i].to, 40), rec(0.9), f1 = tone((long)(0.3 * FD_SR));
            snprintf(n, sizeof n, "%s %+d semitones (range %d)%s", name, B[i].st, B[i].range, e == EN_BADREC ? " do nothing to it" : "");
            snprintf(d, sizeof d, "%.2f Hz, then %.2f: %+.1f cents, %+.2f off", f0, f1, cents(f1, f0), cents(f1, f0) - 100 * st);
            ok(n, fabs(cents(f1, f0) - 100 * st) < 3, d);
        }
    }
    for (e = SAMPLER; e < EN_N; e++) {                  /* the fastest sweep, all the way and back, up and then down: never a sharper corner than the sound has standing still at either end */
        const char *const name = e == SAMPLER ? "SAMPLER" : FD_ENGINE_NAME[e];
        double still = 0, move = 0;
        for (i = 0; i < 2; i++) {
            const float to = i ? 0.0f : 1.0f;
            double a, b;
            setup(e), range(24);
            C(FC_PAD, 0, KEY, 100, 0, 0), rec(0.4);     /* at rest from 0.2 */
            bend(to, 40), rec(0.4);                     /* moving from 0.4 to 0.44; at the end until 0.8 */
            bend(0.5f, -1), rec(0.4);                   /* let go: moving from 0.8 to 0.88 */
            if (getenv("TRACE"))
                for (a = 0.38; a < 0.92; a += 0.004)
                    printf("     %s %.3f %.5f\n", name, a, corner(a, a + 0.004));
            a = corner(0.2, 0.4), b = corner(0.441, 0.8), a = a > b ? a : b;       /* (a string rings brighter the moment it is short: from when it has got there) */
            still = a > still ? a : still;
            b = corner(0.4, 0.441), a = corner(0.8, 0.9), b = a > b ? a : b;
            move = b > move ? b : move;
        }
        snprintf(n, sizeof n, "%s: 24 semitones in 40 ms and back, with no click", name);
        snprintf(d, sizeof d, "the sharpest corner %.6f moving, %.6f standing", move, still);
        ok(n, still > 0 && move < 1.3 * still, d);
    }
    saved(), joined(), lanes();
    printf("%s\n", failed ? "bend: something is wrong" : "bend: all as it should be");
    return failed != 0;
}
