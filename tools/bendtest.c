/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the pitch bend (docs/M0-AUDIT.md 793 on): every instrument and the sampler, played through the engine's
 * own calls, bent by the hand and measured: in tune at two down, two up and an octave up; smooth over the fastest
 * sweep there is; back where it was when let go; and the bend kept in a clip, played from it. No sound card.
 * And each note's own bend and pressure (807), put out by a MIDI effect described here: what the track's does to a lone
 * note, to the bit, and nothing to the note beside it.
 *
 *   fd-bendtest DIR           DIR: an empty folder, to write MULTI's and ZONES' sound into
 *   fd-bendtest DIR lane      the lane alone; each: the notes' own alone */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badrec.h"
#include "brackish.h"
#include "device.h"
#include "evil.h"
#include "june.h"
#include "multi.h"
#include "quartet.h"
#include "scenes.h"
#include "strum.h"
#include "waves.h"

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

/* ------------------------------------------------ each note's own (807)
 * A MIDI effect that gives notes a bend and a pressure: of its own channel, or of another nobody plays on */
static struct { int own, bend, press, pitch, other, now, rest; } E;     /* own: the note goes out on its own channel; pitch: whose (0 all); rest: how hard the others are pressed; other: a channel no note is on has them; now: they are put out at the next run */
typedef struct { uint8_t ch[128]; } each_t;
static int each_run(void *st, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    each_t *z = st;
    int i, o = 0, p;
    (void)x;
#define SAY(c, p) do { const int b_ = E.bend + 8192; \
        out[o++] = (fd_midiev){ (uint8_t)(0xE0 | (c)), (uint8_t)(b_ & 127), (uint8_t)(b_ >> 7), 0, 0 }, out[o++] = (fd_midiev){ (uint8_t)(0xD0 | (c)), (uint8_t)(p), 0, 0, 0 }; } while (0)
    for (i = 0; i < nin && o + 4 < cap; i++) {
        const int c = in[i].st & 15, mine = !E.pitch || in[i].d1 == E.pitch;
        fd_midiev e = in[i];
        if ((e.st & 0xF0) == 0x90) {
            z->ch[e.d1] = (uint8_t)c;
            if (E.other)
                SAY(c == 15 ? 1 : c + 1, E.press);
            else if (E.own && (mine || E.rest) && !E.now)
                SAY(c, mine ? E.press : E.rest);
        }
        if (!E.own)
            e.st &= 0xF0;
        out[o++] = e;
    }
    for (p = 0; p < 128 && E.now == 2; p++)
        if (z->ch[p] && (!E.pitch || p == E.pitch))
            SAY(z->ch[p], E.press);
    E.now = E.now == 2 ? 1 : E.now;
#undef SAY
    return o;
}
static const fd_miclass EACHC = { sizeof(each_t), FD_TAKE_EACH, each_run, 0 };
static const fd_devdesc EACHD = { FD_DEVICE_API, "test.each", "EACH", "Each", 1, 0, 0, 0, 0, 1, FD_DEV_MIDI | FD_DEV_EACH, &EACHC };
static float A1[NOUT], A2[NOUT], A3[NOUT];
static int each_kind(void)
{
    const fd_devtype *y = r_type_uid("test.each");
    char why[160];
    if (!y && r_register(&EACHD, why, sizeof why))
        y = r_type_uid("test.each");
    return y ? y->kind : -1;
}
static void with(int e)                                 /* the instrument, and the MIDI effect before it */
{
    int k;
    memset(&E, 0, sizeof E);
    setup(e), range(12), C(FC_MIDI_FX, 0, 1, -1, each_kind(), 0), rec(0.05);
    if (e == EN_STRUM)
        src(ST_SYMP, 0);                                /* (the track's bend moves the strings that ring along too, a note's own does not) */
    for (k = 0; k < QT_NCABLE && e == EN_QUARTET; k++)
        src(QT_C0 + 3 * k, QO_NONE);                    /* (with a cable it never rests) */
    if (e == EN_QUARTET)
        src(QT_AR, 0), src(QT_FR, 0), C(FC_PAD, 0, KEY, 100, 0, 0), rec(0.05), C(FC_PAD, 0, KEY, 0, 0, 0), rec(4);        /* (its oscillators run free until half a second after a key: from here they stand still until the next) */
}
/* a lone key for most of a second: how: 0 at rest, 1 the track's bend (down 12) and pressure (all the way), 2 the note's own, 3 another note's, 4 the track's, but pressed only as the
 * key is struck. BRACKISH, which is told how hard the hardest of the keys held is pressed (807), is let go by the track's pressure with the key, as the key's own is */
static double g_turns;                                  /* how often JUNE's LFO went round between 0.1 and 0.5 s */
static void lone(int e, int how, int param, int bent, int hard)
{
    with(e), g_turns = 0;
    if (param >= 0)
        C(FC_MAP, 0, param, ML_EXP | XS_PRESS << 4, (int)P.t[0].id_src, 0.5f);
    E.own = 1;
    if (how == 1 && bent) bend(0, 0);
    if (how == 1 && hard) C(FC_EXPR, 0, XS_PRESS, 0, 0, 1);
    if (how == 2 || how == 3) E.bend = bent ? -2048 : 0, E.press = hard ? 127 : 0, E.other = how == 3;
    rec(0.3), nout = 0;
    if (how == 4) C(FC_EXPR, 0, XS_PRESS, 0, 0, 1);
    C(FC_PAD, 0, KEY, 100, 0, 0);
    if (e == EN_JUNE) {
        float was, now;
        int i;
        for (rec(0.1), was = d_lfo_phase(0, 0), i = 0; i < 40; i++, was = now)
            rec(0.01), now = d_lfo_phase(0, 0), g_turns += now - was + (now < was);
        rec(0.1);
    } else
        rec(0.6);
    if (e == EN_BRACKISH) C(FC_EXPR, 0, XS_PRESS, 0, 0, 0);
    C(FC_PAD, 0, KEY, 0, 0, 0), rec(0.2);
}
/* one key, and a second pressed and let go over it, held for a while and let go: how as in lone, both keys' own */
static void over(int e, int id, float v, int how)
{
    with(e);
    if (id >= 0)
        src(id, v), rec(0.05);
    if (e == EN_QUARTET && id == QT_AMODE)
        P.t[0].qlen[0] = 3, P.t[0].qs[0][0] = (fd_qstep){ .n = { 60 }, .vel = 100 }, P.t[0].qs[0][1] = (fd_qstep){ .n = { 67 }, .vel = 100 }, P.t[0].qs[0][2] = (fd_qstep){ .n = { 63 }, .vel = 100 },
        src(QT_PLAY, 1), src(QT_AR, 0.5f), rec(0.05);
    E.own = 1;
    if (how == 1) bend(0, 0);
    if (how == 2) E.bend = -2048;
    rec(0.3), nout = 0;
    C(FC_PAD, 0, KEY, 100, 0, 0), rec(0.4), C(FC_PAD, 0, KEY + 4, 100, 0, 0), rec(0.3), C(FC_PAD, 0, KEY + 4, 0, 0, 0), rec(0.4), C(FC_PAD, 0, KEY, 0, 0, 0), rec(0.4);
}
static double apart(const float *a, const float *b)     /* the most two recordings differ by */
{
    double m = 0;
    long i;
    for (i = 0; i < nout; i++)
        m = fabs((double)a[i] - b[i]) > m ? fabs((double)a[i] - b[i]) : m;
    return m;
}
static double loud(double hz, double from, double secs) /* how much of one frequency is there */
{
    const long a = (long)(from * FD_SR), n = (long)(secs * FD_SR);
    double re = 0, im = 0;
    long i;
    for (i = 0; i < n && a + i < nout; i++) {
        const double w = (0.5 - 0.5 * cos(2 * M_PI * (double)i / (double)n)) * OUT[a + i];
        re += w * cos(2 * M_PI * hz * (double)i / FD_SR), im += w * sin(2 * M_PI * hz * (double)i / FD_SR);
    }
    return 4 * sqrt(re * re + im * im) / (double)n;
}
/* BAD RECEPTION (808): it plays no note, it receives what track 2 holds, and how well is how hard TUNE IN 2 is pressed. how: 0 at rest, 1 the track's pressure and bend, 2 the note's own,
 * 3 another note's; two: TUNE IN 3 is held over it */
static void tuned(int how, int bent, int hard, int two)
{
    with(EN_BADREC), src(RX_RECEP, 0.1f);
    C(FC_TRACK_TYPE, 1, TY_SYNTH, 0, 0, 0), C(FC_TRACK_TYPE, 2, TY_SYNTH, 0, 0, 0), C(FC_PAD, 1, 48, 100, 0, 0), C(FC_PAD, 2, 55, 100, 0, 0);
    E.own = 1;
    if (how == 1 && bent) bend(0, 0);
    if (how == 1 && hard) C(FC_EXPR, 0, XS_PRESS, 0, 0, 1);
    if (how > 1) E.bend = bent ? -2048 : 0, E.press = hard ? 127 : 0, E.other = how == 3;
    if (two) E.pitch = two == 1 ? 61 : 62;
    rec(0.3), nout = 0;
    C(FC_PAD, 0, 61, 40, 0, 0), rec(0.3);
    if (two) C(FC_PAD, 0, 62, 40, 0, 0);
    rec(0.5), C(FC_PAD, 0, 61, 0, 0, 0), rec(0.4), C(FC_PAD, 0, 62, 0, 0, 0), rec(0.2);
}
static void radio(void)
{
    char d[200];
    double moved, own, beside, bent;
    tuned(1, 0, 1, 0), memcpy(A1, OUT, sizeof A1);
    tuned(0, 0, 0, 0), memcpy(A2, OUT, sizeof A2), moved = apart(A1, A2);
    tuned(2, 0, 1, 0), own = apart(A1, OUT);
    tuned(3, 0, 1, 0), beside = apart(A2, OUT);
    tuned(2, 1, 0, 0), bent = apart(A2, OUT);
    snprintf(d, sizeof d, "apart by %g; %g from the note at rest, whose own is apart by %g; bent by itself %g", own, beside, moved, bent);
    ok("BAD RECEPTION: a station is received as well as its note is pressed by itself: as by the track, to the bit; with another pressed as at rest, and a bend does nothing", moved > 0.01 && own == 0 && beside == 0 && bent == 0, d);
    tuned(0, 0, 0, 1), memcpy(A1, OUT, sizeof A1), tuned(2, 0, 1, 1), memcpy(A2, OUT, sizeof A2), own = apart(A1, A2);
    tuned(2, 0, 1, 2), moved = 0, beside = 0;
    for (long i = 0; i < nout; i++) {                   /* until the first is let go (0.8 s) the second one's own is not heard, and then it is */
        const double q = fabs((double)A1[i] - OUT[i]);
        if (i < (long)(0.79 * FD_SR)) beside = q > beside ? q : beside; else moved = q > moved ? q : moved;
    }
    snprintf(d, sizeof d, "the first one's %g; the second one's %g while the first is held, %g after", own, beside, moved);
    ok("BAD RECEPTION: of two held it is the first one's that counts, and the second one's once the first is let go", own > 0.01 && beside == 0 && moved > 0.001, d);
}
/* a value no note carries, a track's effect's (811): it hears the hardest pressed of the notes held. Two keys at once, the lower one let go first: how: 0 at rest, 1 the track pressed as hard as
 * the harder one that is still held, 2 each key pressed by itself */
static void pair(int how, int low, int high)
{
    const int top = low > high ? low : high;
    with(EN_FM), C(FC_INSERT_ADD, 0, -1, IN_FILTER, 0, 0), K(FC_PARAM_SET, 0, -1, DV_INS1, 0, -1, 0, 0.3f), C(FC_MAP, 0, 0, ML_EXP | XS_PRESS << 4, (int)P.t[0].id_ins[0], 0.5f), E.own = 1;
    if (how == 2) E.pitch = KEY, E.press = low, E.rest = high;
    rec(0.3), nout = 0;
    if (how == 1) C(FC_EXPR, 0, XS_PRESS, 0, 0, (float)top / 127.0f);
    C(FC_PAD, 0, KEY, 100, 0, 0), C(FC_PAD, 0, KEY + 7, 100, 0, 0), rec(0.4);
    if (how == 1) C(FC_EXPR, 0, XS_PRESS, 0, 0, (float)high / 127.0f);
    C(FC_PAD, 0, KEY, 0, 0, 0), rec(0.4);
    if (how == 1) C(FC_EXPR, 0, XS_PRESS, 0, 0, 0);
    C(FC_PAD, 0, KEY + 7, 0, 0, 0), rec(0.2);
}
static void hardest(void)
{
    static const int L[3][2] = { { 127, 40 }, { 40, 127 }, { 90, 90 } };
    static const char *const W[3] = { "the first pressed harder, then the second alone", "the second pressed harder", "both as hard" };
    char d[200], n[200];
    int i;
    for (i = 0; i < 3; i++) {
        double moved, own;
        pair(1, L[i][0], L[i][1]), memcpy(A1, OUT, sizeof A1), pair(0, 0, 0), moved = apart(A1, OUT), pair(2, L[i][0], L[i][1]), own = apart(A1, OUT);
        snprintf(n, sizeof n, "a track's effect hears the hardest pressed of the notes held, as it hears the track's pressure, to the bit: %s", W[i]);
        snprintf(d, sizeof d, "apart by %g; from the two at rest by %g", own, moved), ok(n, moved > 0.01 && own == 0, d);
    }
}
static double hz(double pitch) { return 440 * pow(2, (pitch - 69) / 12); }
static void each(void)
{
    char d[600], n[200];
    int e, k;
    ok("the MIDI effect is there", each_kind() >= 0, "");
    for (e = SAMPLER; e < EN_N; e++) {
        const char *const name = e == SAMPLER ? "SAMPLER" : FD_ENGINE_NAME[e];
        double own, beside, moved, turns;
        int npar, hit = 0, off = 0, near = 0, first = -1, chance = 0;
        if (e == EN_BADREC)                             /* (it plays no note of its own: radio(), below) */
            continue;
        lone(e, 1, -1, 1, 0), memcpy(A1, OUT, sizeof A1);
        lone(e, 0, -1, 0, 0), memcpy(A2, OUT, sizeof A2), moved = apart(A1, A2);
        lone(e, 2, -1, 1, 0), own = apart(A1, OUT);
        lone(e, 3, -1, 1, 0), beside = apart(A2, OUT);
        snprintf(n, sizeof n, "%s: a note bent by itself is the note bent by the track, to the bit; with another bent it is the note at rest", name);
        snprintf(d, sizeof d, "apart by %g; %g from the note at rest, whose own is apart by %g", own, moved, beside);
        ok(n, moved > 0.01 && own == 0 && beside == 0, d);
        /* the same for pressure: what the instrument itself makes of it, and through a macro on each value it has */
        with(e), npar = dev_of(0, DV_SOUND)->npar;
        for (k = -1; k < npar; k++) {
            const int id = k < 0 ? -1 : dev_of(0, DV_SOUND)->par[k].id;
            if (k >= 0 && m_map_why(&P, 0, P.t[0].id_src, id, ML_EXP, XS_PRESS))
                continue;                               /* (nothing may be mapped to it) */
            lone(e, 1, id, 0, 1), memcpy(A1, OUT, sizeof A1);
            lone(e, 0, id, 0, 0), memcpy(A2, OUT, sizeof A2), moved = apart(A1, A2);
            if (moved < 1e-4)
                continue;
            lone(e, 1, id, 0, 1);
            if (apart(A1, OUT) != 0) {                  /* (its noise goes on from where the last one left it: no two are the same) */
                chance++;
                continue;
            }
            hit++, turns = g_turns;
            lone(e, 2, id, 0, 1), own = apart(A1, OUT);
            /* a note's own is there as its note is struck, not before. An instrument that goes to a value a while (ELASTICAT's level, STRUM's body) goes there from the strike, as it does for the
             * track's pressed with the key, and that is what it must be, to the bit; one that takes a note's own at once has it as if the track had been pressed long before. Until 811 the
             * track's own was frozen into the note as it was struck, so the two could not differ; it also meant that nothing moved it after that */
            if (own != 0)
                memcpy(A3, OUT, sizeof A3), beside = g_turns, lone(e, 4, id, 0, 1), own = apart(A3, OUT);
            if (own != 0 && e == EN_JUNE && id == JU_LRATE)      /* (one LFO for all six, and it runs on between the notes: it goes round as fast, but it is not where the track's got to) */
                own = fabs(beside / turns - 1) < 0.01 ? 0 : own;
            if (own != 0 && e == EN_BRACKISH && id == BK_WATER)  /* (the surface was moving in the tank before the note: the same to a hundred-thousandth) */
                own = apart(A1, A3) < 1e-5 ? 0 : own;
            off += own != 0;
            if (own != 0 && first < 0) first = id;
            lone(e, 3, id, 0, 1), near += apart(A2, OUT) != 0;
        }
        snprintf(n, sizeof n, "%s: so is its pressure, by itself and on each value it is mapped to", name);
        snprintf(d, sizeof d, "%d of %d are heard; %d not the same (the first %d), %d heard on another note; %d are noise", hit, npar + 1, off, first, near, chance);
        ok(n, hit && !off && !near && chance < 3, d);
    }
    hardest(), radio();
    {   /* a key over a held one, and back: in every way of playing one note at a time, and with QUARTET's ARP and SEQ, whose steps are of the keys held and ring on past them */
        static const struct { int e, id; float v; const char *say; } WAY[] = { { EN_SUB, -1, 0, "SUB" }, { EN_EVIL, EV_VMODE, 1, "EVIL GENIUS in MONO" }, { EN_WAVES, WV_MODE, 1, "WAVES in MONO" }, { EN_WAVES, WV_MODE, 2, "WAVES in LEGATO" },
            { EN_QUARTET, -1, 0, "QUARTET" }, { EN_QUARTET, QT_AMODE, QA_ARP, "QUARTET's ARP" }, { EN_QUARTET, QT_AMODE, QA_SEQ, "QUARTET's SEQ" } };
        for (k = 0; k < (int)(sizeof WAY / sizeof WAY[0]); k++) {
            double moved, own;
            over(WAY[k].e, WAY[k].id, WAY[k].v, 1), memcpy(A1, OUT, sizeof A1);
            over(WAY[k].e, WAY[k].id, WAY[k].v, 0), moved = apart(A1, OUT);
            over(WAY[k].e, WAY[k].id, WAY[k].v, 2), own = apart(A1, OUT);
            snprintf(n, sizeof n, "%s: a key pressed over another and let go, both bent by themselves, is the two bent by the track, to the bit and to the end", WAY[k].say);
            snprintf(d, sizeof d, "apart by %g; from the two at rest by %g", own, moved), ok(n, moved > 0.01 && own == 0, d);
        }
        /* ARP with a key and its octave, the lower bent two semitones: the upper stays, though it is some octaves over a key too */
        with(EN_QUARTET), src(QT_AMODE, QA_ARP), src(QT_ARATE, 5), src(QT_PLAY, 1), E.own = 1, E.pitch = KEY, E.bend = 341, rec(0.1), nout = 0;
        C(FC_PAD, 0, KEY + 12, 100, 0, 0), C(FC_PAD, 0, KEY, 100, 0, 0), rec(4);
        {
            int at, up = 0, up_bent = 0, low = 0, low_bent = 0;         /* stretches in which one is there and the other is not (74 is 62's second harmonic too) */
            for (at = 0; at < 74; at++) {
                const double a = loud(hz(KEY), at * 0.05, 0.2), b = loud(hz(KEY + 2), at * 0.05, 0.2), c = loud(hz(KEY + 12), at * 0.05, 0.2), e2 = loud(hz(KEY + 14), at * 0.05, 0.2);
                low += a > 1e-3 && a > 5 * b, low_bent += b > 1e-3 && b > 5 * a, up += c > 1e-3 && c > 5 * e2, up_bent += e2 > 1e-3 && e2 > 5 * c && b < 1e-3;
            }
            snprintf(d, sizeof d, "of 74 stretches 60 is heard in %d, bent in %d; 72 in %d, bent in %d", low, low_bent, up, up_bent);
            ok("QUARTET's ARP: of a key and its octave one is bent, and only that one", !low && low_bent > 5 && up > 5 && !up_bent, d);
        }
    }
    for (e = SAMPLER; e < EN_N; e++) {                  /* two keys, the lower bent two semitones up a while after it began: it is up there and no more where it was, and the other has not moved */
        const char *const name = e == SAMPLER ? "SAMPLER" : FD_ENGINE_NAME[e];
        double was[4], is[4];
        if (e == EN_ELASTI || e == EN_BADREC)
            continue;
        with(e), E.own = E.now = 1, E.pitch = KEY, E.bend = 341;       /* 341 / 8191 of 48: 2.00 semitones */
        if (e == EN_QUARTET)
            src(QT_MODE, QT_PARA);                      /* (an oscillator a key) */
        rec(0.05), nout = 0;
        C(FC_PAD, 0, KEY, 100, 0, 0), C(FC_PAD, 0, KEY + 7, 100, 0, 0), rec(0.4);
        E.now = 2, rec(0.5);
        for (k = 0; k < 4; k++) {
            static const int AT[4] = { 0, 2, 7, 6 };
            const double f = hz(KEY + AT[k]);
            was[k] = loud(f, 0.08, 0.3), is[k] = loud(f, 0.46, 0.3);
        }
        snprintf(n, sizeof n, "%s: of two keys held, one bends and the other stays", name);
        snprintf(d, sizeof d, "at 60, 62, 67 and 66: %.5f %.5f %.5f %.5f, then %.5f %.5f %.5f %.5f", was[0], was[1], was[2], was[3], is[0], is[1], is[2], is[3]);
        ok(n, was[0] > 1e-3 && was[0] > 5 * was[1] && was[2] > 5 * was[3] && is[1] > 2e-5 && is[1] > 5 * is[0] && is[2] > 5 * is[3] && is[1] > 0.3 * is[2] && is[2] > 0.3 * is[1], d);
    }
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
    if (argc > 2 && !strcmp(argv[2], "each"))
        return each(), failed != 0;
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
    each(), saved(), joined(), lanes();
    printf("%s\n", failed ? "bend: something is wrong" : "bend: all as it should be");
    return failed != 0;
}
