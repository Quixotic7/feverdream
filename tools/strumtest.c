/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of STRUM (docs/DEVICES-PLAN.md 5.4): six strings plucked, struck and strummed. Through the engine as the
 * page plays it: the device, the tunings, chord shapes a guitarist would play, a string in tune with and without a
 * capo, a note in going to the string nearest the hand, a chord in strummed across STRUM TIME and DIRECTION, the
 * strum row (a string, MUTE ALL, STRUM ALL), a note let go, sympathy, the body and the amp, a step's chord, an edited
 * shape and the project file that keeps it, every preset. What comes out is measured. No sound card.
 *
 *   fd-strumtest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "strum.h"

char *w_save(void);
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}

#define NOUT (44100 * 12)
static float OUT[NOUT], OUTR[NOUT];
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout] = o[k], OUTR[nout++] = o[128 + k];
    }
}
static double rms(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double s = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++, n++)
        s += (double)OUT[i] * OUT[i];
    return n ? sqrt(s / (double)n) : 0;
}
static double peak(void)
{
    double p = 0;
    long i;
    for (i = 0; i < nout; i++)
        p = fabs(OUT[i]) > p ? fabs(OUT[i]) : p, p = fabs(OUTR[i]) > p ? fabs(OUTR[i]) : p;
    return p;
}
static int bad_number(void)
{
    long i;
    for (i = 0; i < nout; i++)
        if (!(OUT[i] == OUT[i]) || !(OUTR[i] == OUTR[i]))
            return 1;
    return 0;
}
/* the pitch, by where the sound best matches itself a period later (between 40 and 1000 Hz) */
static double pitch(double a, double z)
{
    const long ia = (long)(a * FD_SR), n = (long)((z - a) * FD_SR) - FD_SR / 40;
    long lag, best = 0, i;
    double bv = -1, e0 = 0;
    for (i = 0; i < n; i++)
        e0 += (double)OUT[ia + i] * OUT[ia + i];
    for (lag = FD_SR / 1000; lag < FD_SR / 40; lag++) {
        double c = 0, e1 = 0;
        for (i = 0; i < n; i++)
            c += (double)OUT[ia + i] * OUT[ia + i + lag], e1 += (double)OUT[ia + i + lag] * OUT[ia + i + lag];
        c /= sqrt(e0 * e1) + 1e-12;
        if (c > bv * 1.0001 && c > 0.8) {               /* (the first lag that matches well is the period, not a multiple of it) */
            if (bv > 0.8 && lag > best * 1.5)
                break;
            bv = c, best = lag;
        }
    }
    if (!best)
        return 0;
    {                                                   /* between samples: a parabola through the three about the best */
        double cm = 0, c0 = 0, cp = 0;
        for (i = 0; i < n; i++)
            cm += (double)OUT[ia + i] * OUT[ia + i + best - 1], c0 += (double)OUT[ia + i] * OUT[ia + i + best], cp += (double)OUT[ia + i] * OUT[ia + i + best + 1];
        {
            const double den = cm - 2 * c0 + cp, d = den != 0 ? 0.5 * (cm - cp) / den : 0;
            return FD_SR / ((double)best + d);
        }
    }
}
static double gz(double a, double z, double f)       /* how strong frequency f is between two times */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    double s1 = 0, s2 = 0, k = 2 * cos(2 * M_PI * f / FD_SR);
    for (i = ia; i < ib && i < nout; i++) { const double s0 = OUT[i] + k * s1 - s2; s2 = s1, s1 = s0; }
    return sqrt(s1 * s1 + s2 * s2 - k * s1 * s2);
}
static double h2(double a, double z, double f) { const double g1 = gz(a, z, f); return g1 > 0 ? gz(a, z, 2 * f) / g1 : 0; }
static double cents(double f, double want) { return f > 0 ? 1200 * log2(f / want) : 9999; }
static double mtof(int m) { return 440.0 * pow(2.0, (m - 69) / 12.0); }
static double bright(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    double d = 0, s = 0;
    for (i = ia + 1; i < ib && i < nout; i++)
        d += (OUT[i] - OUT[i - 1]) * (double)(OUT[i] - OUT[i - 1]), s += (double)OUT[i] * OUT[i];
    return s > 0 ? sqrt(d / s) : 0;
}

static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static double meanof(double a, double z)    /* the average of what is heard between two times: what no capacitor lets through */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double s = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++, n++)
        s += OUT[i];
    return n ? s / (double)n : 0;
}
static void hush(void)
{
    int i;
    w_play(0);
    note(STP_MUTE, 100);
    K(FC_EXPR, 1, -1, -1, XS_BEND, 0, 0, 0.5f), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 0);
    for (i = 0; i < 4; i++)
        nout = 0, rec(0.5);
    note(STP_MUTE, 0);
    nout = 0, rec(0.05), nout = 0;
}
static const fd_param *par(int id) { return &r_type(DT_STRUM)->dev->par[id]; }
static void set(int id, float real)         /* a value, as it is shown (a percent as a fraction) */
{
    const fd_param *p = par(id);
    float v = real;
    if (p->kind == K_CONT)
        v = p->unit == U_PCT ? real : p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
/* the strings as the picture has them */
static float VIEW[ST_VIEW];
static const float *str(int s) { st_view(1, VIEW); return VIEW + 1 + ST_NS + s * ST_VSTR; }
static int sounding(int s) { return str(s)[0] >= 0 && str(s)[2] > 0.002f; }
static void shape_s(int chord, char *out)
{
    int8_t f[ST_NS];
    int s;
    st_find(P.t[1].synth, chord, f);
    for (s = 0; s < ST_NS; s++)
        out[s] = f[s] < 0 ? 'x' : f[s] < 10 ? (char)('0' + f[s]) : (char)('a' + f[s] - 10);
    out[ST_NS] = 0;
}
static void plain(void)
{
    w_engine(1, EN_STRUM, 0);
    set(ST_HUMAN, 0), set(ST_SYMP, 0), set(ST_VEL, 0), set(ST_DECAY, 8000), set(ST_BODYMIX, 0);
}

int main(void)
{
    char d[600];
    const fd_devtype *ty;
    int i, k;
    w_new();
    w_master(0.8f);

    {   /* the device: its values each on a page once, labels a Move row holds, presets */
        int seen[ST_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_STRUM);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < ST_NP; i++)
                once &= seen[i] == 1, lab &= strlen(ty->dev->par[i].label) <= 10 && ty->dev->par[i].id == i;
        }
        snprintf(d, sizeof d, "%d values, %d on %d pages, %d chords (the last %s), %d presets, %d numbers kept beside", ty ? ty->dev->npar : 0, n, ty ? ty->dev->npage : 0,
                 ST_NCHORD, ST_CHORD_NAME[ST_NCHORD - 1], m_preset_n(EN_STRUM), ty ? ty->blob : 0);
        ok("STRUM: its values each on a page once, 121 chords, ten presets or more, its shapes kept beside", ty && ty->dev->npar == ST_NP && once && lab && n == ST_NP && m_preset_n(EN_STRUM) >= 10 && ty->blob == ST_BLOB, d);
    }
    {   /* the tunings */
        float v[ST_NP] = { 0 };
        char a[80] = "";
        int good = 1;
        static const int WANT[3][6] = { { 40, 45, 50, 55, 59, 64 }, { 38, 43, 50, 55, 59, 62 }, { 28, 33, 38, 43, -1, -1 } };
        static const int TU[3] = { STT_STANDARD, STT_OPENG, STT_BASS };
        for (k = 0; k < 3; k++)
            for (i = 0; i < ST_NS; i++)
                good &= st_open(TU[k], v, i) == WANT[k][i];
        for (i = 0; i < ST_NS; i++)
            v[ST_OWN0 + i] = (float)(i * 7);
        for (i = 0; i < ST_NS; i++)
            snprintf(a + strlen(a), sizeof a - strlen(a), "%d ", st_open(STT_OWN, v, i)), good &= st_open(STT_OWN, v, i) == 24 + 7 * i;
        snprintf(d, sizeof d, "STANDARD, OPEN G, BASS as they should be; OWN from its values: %s; BASS has %d strings", a, st_strings(STT_BASS));
        ok("the tunings", good && st_strings(STT_BASS) == 4, d);
    }
    {   /* shapes a guitarist plays: in the open position, and a barre up the neck */
        char c[8], g[8], am[8], e[8], dd[8], f[8], a5[8], bm[8];
        w_engine(1, EN_STRUM, 0);
        shape_s(st_chord(0, STC_MAJ), c), shape_s(st_chord(7, STC_MAJ), g), shape_s(st_chord(9, STC_MIN), am), shape_s(st_chord(4, STC_MAJ), e);
        shape_s(st_chord(2, STC_MAJ), dd), shape_s(st_chord(5, STC_MAJ), f), shape_s(st_chord(11, STC_MIN), bm);
        set(ST_HAND, 5), shape_s(st_chord(9, STC_MAJ), a5), set(ST_HAND, 0);
        snprintf(d, sizeof d, "C %s, G %s, Am %s, E %s, D %s, F %s, Bm %s; A at the fifth fret %s", c, g, am, e, dd, f, bm, a5);
        ok("chords are fretted as a guitarist frets them", !strcmp(c, "x32010") && (!strcmp(g, "320003") || !strcmp(g, "320033")) && !strcmp(am, "x02210") && !strcmp(e, "022100")
           && !strcmp(dd, "xx0232") && !strcmp(f, "133211") && !strcmp(a5, "577655"), d);
    }
    {   /* every chord, at the nut and up the neck: a shape found, its notes the chord's, its root in the bass, four fingers */
        int found = 0, right = 0, rooted = 0, all = 0, h;
        char worst[80] = "";
        w_engine(1, EN_STRUM, 0);
        for (h = 0; h <= 7; h += 7) {
            set(ST_HAND, (float)h);
            for (i = 1; i < ST_NCHORD; i++) {
                int8_t f[ST_NS];
                const int root = (i - 1) / STC_N, col = (i - 1) % STC_N;
                int s, good = 1, bass = -1, mask = 0;
                all++;
                if (!st_find(P.t[1].synth, i, f))
                    continue;
                found++;
                for (s = 0; s < ST_NS; s++)
                    if (f[s] >= 0) {
                        const int pc = (st_open(STT_STANDARD, P.t[1].synth, s) + f[s]) % 12;
                        int in = 0, j;
                        for (j = 0; j < 4; j++)
                            in |= ST_COL_IV[col][j] >= 0 && (root + ST_COL_IV[col][j]) % 12 == pc;
                        good &= in, mask |= 1 << pc;
                        if (bass < 0)
                            bass = pc;
                    }
                right += good, rooted += bass == root;
                if ((!good || bass != root) && !worst[0])
                    snprintf(worst, sizeof worst, " (first not: %s at %d)", ST_CHORD_NAME[i], h);
            }
        }
        set(ST_HAND, 0);
        snprintf(d, sizeof d, "%d of %d found, %d with only the chord's notes, %d with the root in the bass%s", found, all, right, rooted, worst);
        ok("every chord has a shape of its own notes, nearly all with the root in the bass", found == all && right == all && rooted >= all * 9 / 10, d);
    }
    {   /* every chord at every place of the hand, in every tuning of six strings: each note it needs is in its shape (a
         * seventh's fifth may go), where any shape near the hand has them all (review E6: every ADD9 in STANDARD lacked its third) */
        int asked = 0, lack = 0, tu, h;
        char first[96] = "";
        w_engine(1, EN_STRUM, 0);
        for (tu = 0; tu < STT_N; tu++) {
            if (st_strings(tu) != 6)
                continue;
            set(ST_TUNING, (float)tu);
            for (h = 0; h <= 12; h++) {
                set(ST_HAND, (float)h);
                for (i = 1; i < ST_NCHORD; i++) {
                    int8_t f[ST_NS];
                    const int root = (i - 1) / STC_N, col = (i - 1) % STC_N;
                    int s, need = 0, got = 0, j;
                    for (j = 0; j < 4; j++)
                        if (ST_COL_IV[col][j] >= 0)
                            need |= 1 << ((root + ST_COL_IV[col][j]) % 12);
                    if (ST_COL_IV[col][3] >= 0 && ST_COL_IV[col][2] == 7)
                        need &= ~(1 << ((root + 7) % 12));
                    asked++;
                    st_find(P.t[1].synth, i, f);
                    for (s = 0; s < ST_NS; s++)
                        if (f[s] >= 0)
                            got |= 1 << ((st_open(tu, P.t[1].synth, s) + f[s]) % 12);
                    if (need & ~got) {
                        lack++;
                        if (!first[0])
                            snprintf(first, sizeof first, " (first: %s, %s, the hand at %d)", ST_CHORD_NAME[i], ST_TUNING_NAME[tu], h);
                    }
                }
            }
        }
        set(ST_TUNING, STT_STANDARD), set(ST_HAND, 0);
        snprintf(d, sizeof d, "%d chords asked, %d shapes lack a note the chord needs%s", asked, lack, first);
        ok("a chord's shape has every note it needs", lack == 0, d);
    }
    {   /* in tune: string 1 open is E2; with the capo at 2, F#2; string 6, E4; bent up two semitones */
        double f1, f2, f6, fb;
        plain();
        hush(), note(STP_S1, 100), rec(0.6), f1 = pitch(0.2, 0.6);
        set(ST_CAPO, 2);
        hush(), note(STP_S1, 100), rec(0.6), f2 = pitch(0.2, 0.6);
        set(ST_CAPO, 0);
        hush(), note(STP_S1 + 5, 100), rec(0.6), f6 = pitch(0.2, 0.6);
        K(FC_EXPR, 1, -1, -1, XS_BEND, 0, 0, 1.0f), rec(0.4), fb = pitch(0.75, 1.0);
        snprintf(d, sizeof d, "string 1 %.2f Hz (%.1f cents), capo 2 %.2f (%.1f), string 6 %.2f (%.1f), bent %.2f (%.1f)", f1, cents(f1, mtof(40)), f2, cents(f2, mtof(42)),
                 f6, cents(f6, mtof(64)), fb, cents(fb, mtof(66)));
        ok("the strings are in tune, with the capo too, and bend", fabs(cents(f1, mtof(40))) < 8 && fabs(cents(f2, mtof(42))) < 8 && fabs(cents(f6, mtof(64))) < 8 && fabs(cents(fb, mtof(66))) < 15, d);
        hush();
    }
    {   /* a note in goes to the string nearest the hand: E4 is the open first string at the nut, the G string's ninth fret at the seventh */
        int at0 = -1, at7 = -1, f7 = -1;
        plain();
        hush(), note(64, 100), rec(0.1);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i)) at0 = i;
        note(64, 0);
        set(ST_HAND, 7);
        hush(), note(64, 100), rec(0.1);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i) && (int)str(i)[0] == 64) at7 = i, f7 = (int)str(i)[1];
        note(64, 0), set(ST_HAND, 0);
        snprintf(d, sizeof d, "at the nut: string %d; at the seventh fret: string %d, fret %d", at0 + 1, at7 + 1, f7);
        ok("a note goes to the string nearest the hand", at0 == 5 && at7 == 3 && f7 == 9, d);
    }
    {   /* a chord in, strummed: with STRUM TIME 200 ms, down, the low string first and the high last; up, the other way */
        int first_dn = -1, last_dn = -1, first_up = -1, n_dn = 0;
        plain(), set(ST_STIME, 200);
        hush(), note(48, 100), note(52, 100), note(55, 100), note(60, 100), note(64, 100), rec(0.01);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i)) first_dn = i;
        rec(0.3);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i)) n_dn++, last_dn = i;
        for (i = 48; i <= 64; i++) note(i, 0);
        set(ST_DIR, STD_UP);
        hush(), note(48, 100), note(52, 100), note(55, 100), note(60, 100), note(64, 100), rec(0.01);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i) && first_up < 0) first_up = i;
        for (i = 48; i <= 64; i++) note(i, 0);
        snprintf(d, sizeof d, "down: string %d first, %d strings after 300 ms, the last string %d; up: string %d first", first_dn + 1, n_dn, last_dn + 1, first_up + 1);
        ok("a chord in is strummed across STRUM TIME, down or up", first_dn >= 0 && first_dn <= 1 && n_dn == 5 && last_dn >= 4 && first_up >= 4, d);
        set(ST_DIR, STD_DOWN), hush();
    }
    {   /* the strum row: C chosen, STRUM ALL sounds C's five strings, the low E left out; MUTE ALL stops them */
        int n = 0, low = 0, notes_ok = 1;
        double held, muted;
        static const int CNOTE[6] = { -1, 48, 52, 55, 60, 64 };
        plain(), set(ST_CHORD, (float)st_chord(0, STC_MAJ)), set(ST_STIME, 30);
        hush(), note(STP_ALL, 110), rec(0.3);
        for (i = 0; i < ST_NS; i++)
            if (sounding(i)) {
                n++, low |= i == 0;
                notes_ok &= (int)str(i)[0] == CNOTE[i];
            }
        held = rms(0.2, 0.3);
        note(STP_ALL, 0), note(STP_MUTE, 100), rec(0.3), muted = rms(0.5, 0.6), note(STP_MUTE, 0);
        snprintf(d, sizeof d, "%d strings sound, string 1 %s, notes %s; %.4f, and %.6f with MUTE ALL held", n, low ? "SOUNDS" : "left out", notes_ok ? "C E G C E" : "WRONG", held, muted);
        ok("the strum row: STRUM ALL plays the chord's shape, MUTE ALL stops it", n == 5 && !low && notes_ok && held > 0.01 && muted < held / 100, d);
    }
    {   /* a string of the row, plucked into what it is doing: a second pluck while it rings goes on from it, louder, and a
         * chord changed while it rings takes it to the new fret */
        double one, two, f_after;
        plain(), set(ST_CHORD, (float)st_chord(9, STC_MIN));      /* A minor: string 4 at its second fret, A3 */
        hush(), note(STP_S1 + 3, 100), rec(0.4), one = rms(0.3, 0.4);
        note(STP_S1 + 3, 100), rec(0.4), two = rms(0.7, 0.8);
        set(ST_CHORD, (float)st_chord(4, STC_MAJ));                /* E: string 4 at its second fret too, E chord's E3? no: D string, 2nd fret, E3 */
        set(ST_CHORD, (float)st_chord(0, STC_MAJ));                /* C: string 4 open, G3 */
        rec(0.5), f_after = pitch(1.0, 1.3);
        snprintf(d, sizeof d, "once %.4f, plucked again while ringing %.4f; the chord changed to C as it rings: %.2f Hz (G3 %.2f)", one, two, f_after, mtof(55));
        ok("a string plucked again goes on from what it was doing; a new chord takes it to its fret", two > one && fabs(cents(f_after, mtof(55))) < 15, d);
        hush();
    }
    {   /* a note let go: fretted, it stops quickly; an open string rings on */
        double fret_a, fret_b, open_a, open_b;
        plain();
        hush(), note(62, 100), rec(0.3), fret_a = rms(0.2, 0.3), note(62, 0), rec(0.4), fret_b = rms(0.6, 0.7);
        hush(), note(64, 100), rec(0.3), open_a = rms(0.2, 0.3), note(64, 0), rec(0.4), open_b = rms(0.6, 0.7);
        snprintf(d, sizeof d, "D4 fretted: %.4f, let go %.6f; E4 open: %.4f, let go %.4f", fret_a, fret_b, open_a, open_b);
        ok("a fretted note let go stops; an open string rings on", fret_b < fret_a / 30 && open_b > open_a / 4, d);
    }
    {   /* sympathy: A2 played on the low string (locked to it) sets the open A string ringing */
        float with, without;
        plain(), set(ST_STRING, 1);
        set(ST_SYMP, 1), hush(), note(45, 110), rec(1.0), with = str(1)[2], note(45, 0);
        set(ST_SYMP, 0), hush(), note(45, 110), rec(1.0), without = str(1)[2], note(45, 0);
        snprintf(d, sizeof d, "the A string, untouched, rings at %.5f with SYMPATHY full, %.5f with none", with, without);
        ok("sympathy: an open string rings with a note it shares", with > 0.003f && with > without * 20, d);
        set(ST_STRING, 0), hush();
    }
    {   /* the body and the amp: the box is brighter than wood; the body mixed in changes the sound; the amp's drive is held under full scale */
        double wood, box, dry, mixed, amp_pk;
        plain(), set(ST_CHORD, (float)st_chord(7, STC_MAJ)), set(ST_BODYMIX, 1);
        hush(), note(STP_ALL, 100), rec(0.6), wood = bright(0.1, 0.6), note(STP_ALL, 0);
        set(ST_BODY, STB_BOX), hush(), note(STP_ALL, 100), rec(0.6), box = bright(0.1, 0.6), mixed = rms(0.1, 0.6), note(STP_ALL, 0);
        set(ST_BODYMIX, 0), hush(), note(STP_ALL, 100), rec(0.6), dry = rms(0.1, 0.6), note(STP_ALL, 0);
        set(ST_AMP, 1), set(ST_DRIVE, 1), hush(), note(STP_ALL, 127), rec(0.6), amp_pk = peak(), note(STP_ALL, 0);
        snprintf(d, sizeof d, "brightness: WOOD %.3f, BOX %.3f; level dry %.4f, with the body %.4f; the amp at full drive peaks at %.3f%s", wood, box, dry, mixed, amp_pk, bad_number() ? " BAD NUMBER" : "");
        ok("the body colours it, the amp drives it", box != wood && fabs(mixed - dry) > dry * 0.05 && amp_pk < 1.0 && amp_pk > 0.05 && !bad_number(), d);
        hush();
    }
    {   /* a step's chord: STRUM ALL on steps 1 and 5, step 5's CHORD locked to A minor */
        int s1 = -1, s5 = -1, s1b = -1;
        plain(), set(ST_CHORD, (float)st_chord(0, STC_MAJ)), set(ST_STIME, 0);
        w_bpm(120);
        w_toggle(1, 0, 0, STP_ALL), w_toggle(1, 0, 4, STP_ALL);
        w_lock(1, 0, 4, ST_CHORD, (float)st_chord(9, STC_MIN));
        hush();
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(0.2), s1 = (int)str(1)[0];                  /* the A string: C's third fret (C3, 48); A minor's open (A2, 45) */
        rec(0.5), s5 = (int)str(1)[0];
        rec(1.5), s1b = (int)str(1)[0];                 /* the clip round again (16 steps, 2 s): step 1 is C again, not the lock held over the end */
        w_play(0);
        snprintf(d, sizeof d, "the A string: step 1 %d, step 5 (A minor locked) %d, step 1 of the next pass %d", s1, s5, s1b);
        ok("a step's lock on CHORD frets the strings for that strum, and ends with the pass", s1 == 48 && s5 == 45 && s1b == 48, d);
        w_toggle(1, 0, 0, STP_ALL), w_toggle(1, 0, 4, STP_ALL);
        hush();
    }
    {   /* pressed and let go in the same block (a MIDI trig of no length): MUTE ALL is a touch, not held for ever; a note
         * in sounds and is let go; a strum stopped half way is not finished afterwards */
        double after_mute, note_on, note_off, stopped;
        plain(), set(ST_CHORD, (float)st_chord(0, STC_MAJ)), set(ST_STIME, 0);
        hush(), note(STP_MUTE, 100), note(STP_MUTE, 0), rec(0.05), note(STP_ALL, 100), rec(0.4), after_mute = rms(0.1, 0.4), note(STP_ALL, 0);
        hush(), note(62, 100), note(62, 0), rec(0.8), note_on = rms(0.0, 0.1), note_off = rms(0.6, 0.8);
        set(ST_STIME, 1), hush(), note(STP_ALL, 100), rec(0.03), d_all_off(1), rec(0.6), stopped = rms(0.3, 0.6);
        snprintf(d, sizeof d, "STRUM ALL after MUTE ALL touched: %.4f; a note on and off at once: %.4f, then %.6f; a strum stopped at 30 ms of 200: %.6f after", after_mute, note_on, note_off, stopped);
        ok("a note on and off in one block: played, then let go", after_mute > 0.01 && note_on > 0.005 && note_off < note_on / 30 && stopped < 0.0005, d);
        hush();
    }
    {   /* in tune with DAMPING full, high up: the loss filter's delay at the note, not at DC, is taken off the loop */
        double c1, c2, l1, l2;
        plain(), set(ST_DAMP, 1), set(ST_STRING, 6);
        hush(), note(76, 110), rec(0.3), c1 = cents(pitch(0.02, 0.1), mtof(76)), l1 = rms(0.02, 0.1), note(76, 0);
        set(ST_DAMP, 0.7f), set(ST_CAPO, 7), hush(), note(83, 110), rec(0.3), c2 = cents(pitch(0.02, 0.1), mtof(83)), l2 = rms(0.02, 0.1), note(83, 0);     /* (capo 7 and its twelfth fret: B5, under the measure's 1 kHz) */
        snprintf(d, sizeof d, "top string: E5 with DAMPING full %.1f cents (%.4f), B5 with DAMPING 70 %% %.1f cents (%.4f)", c1, l1, c2, l2);
        ok("in tune with DAMPING high, high up", fabs(c1) < 5 && fabs(c2) < 8, d);
        set(ST_STRING, 0), set(ST_CAPO, 0), hush();
    }
    {   /* a shape edited by hand (kept beside the values): C with string 5 at fret 3 (D) instead of 1 (C), what the strum row
         * plays; it is a step of undo, and the project file keeps it */
        char *txt, *copy;
        int16_t keep[FD_MBLOB];
        int8_t f[ST_NS];
        int edited, n_after, same, s5, undone;
        static const int8_t SH[ST_NS] = { -1, 3, 2, 0, 3, 0 };
        plain(), set(ST_CHORD, (float)st_chord(0, STC_MAJ));
        K(FC_DEV_BLOB, 1, -1, DV_SOUND, 1, st_chord(0, STC_MAJ), 0, 0);
        K(FC_DEV_BLOB, 1, -1, DV_SOUND, 2, STT_STANDARD * 16 + 0, 0, 0);
        for (i = 0; i < ST_NS; i++)
            K(FC_DEV_BLOB, 1, -1, DV_SOUND, 3 + i, SH[i], 0, 0);
        K(FC_DEV_BLOB, 1, -1, DV_SOUND, 0, 1, 0, 0);
        st_shape(P.t[1].sblob, P.t[1].synth, st_chord(0, STC_MAJ), f);
        edited = !memcmp(f, SH, sizeof SH);
        hush(), note(STP_S1 + 4, 100), rec(0.2), s5 = (int)str(4)[0], note(STP_S1 + 4, 0);
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].sblob, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        same = !memcmp(keep, P.t[1].sblob, sizeof keep);
        n_after = P.t[1].sblob[0];
        w_engine(1, EN_STRUM, 0);                       /* an edit by hand is a step of undo (here the first of a gesture, not going on with one) */
        {
            const fd_cmd ke = { FC_DEV_BLOB, 0, 0, 1, -1, DV_SOUND, -1, 0, 1, 0, 0 }, ku = { FC_UNDO, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&ke, 0, 0, &r);
            undone = P.t[1].sblob[0] == 1;
            fd_cmd_apply(&ku, 0, 0, &r);
            undone &= P.t[1].sblob[0] == 0;
        }
        snprintf(d, sizeof d, "the shape used: %s; string 5 plays %d (D4 62); the file %s it, read again %s (%d edit); undone: %s", edited ? "the edit" : "NOT THE EDIT", s5,
                 copy && strstr(copy, "\"blob\":[1,") ? "keeps" : "DROPS", same ? "the same" : "CHANGED", n_after, undone ? "yes" : "NO");
        ok("an edited shape is played, kept in the project, and undone", edited && s5 == 62 && same && n_after == 1 && copy && strstr(copy, "\"blob\":[1,") && undone, d);
        free(copy);
    }
    {   /* every preset: a strum sounds, stays under full scale, and MUTE ALL stops it */
        char bad[300] = "";
        int good = 0;
        for (i = 0; i < m_preset_n(EN_STRUM); i++) {
            double held, pk, tail;
            w_engine(1, EN_STRUM, i);
            set(ST_CHORD, (float)st_chord(4, STC_MIN));
            hush();
            note(STP_ALL, 110), rec(1.0), note(STP_ALL, 0);
            note(64, 100), note(57, 100), rec(0.5), note(64, 0), note(57, 0);
            held = rms(0.0, 0.4);
            pk = peak();
            note(STP_MUTE, 100), rec(1.0), tail = rms(2.3, 2.5), note(STP_MUTE, 0);
            if (held > 0.01 && pk < 1.0 && tail < 1e-4 && !bad_number())
                good++;
            else if (strlen(bad) < 220)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s(%.3f %.2f %.5f)", m_preset_name(EN_STRUM, i), held, pk, tail);
        }
        snprintf(d, sizeof d, "%d of %d good%s", good, m_preset_n(EN_STRUM), bad);
        ok("every preset sounds, stays under full scale and stops", good == m_preset_n(EN_STRUM), d);
    }
    {   /* nothing steady comes out: a soft pick leaves no offset under the string (review A6) */
        double m, r;
        plain(), set(ST_PHARD, 0), hush();
        note(40, 127), rec(1.5), note(40, 0);
        m = meanof(0.5, 1.5), r = rms(0.5, 1.5);
        snprintf(d, sizeof d, "PICK HARDNESS 0, key 40: mean %+.4f of rms %.4f", m, r);
        ok("a soft pick leaves no offset under the string", fabs(m) < 0.02 * r && r > 0.001, d);
        hush();
    }
    {   /* FORCE BY (11.4, the lead): VEL strikes by velocity, as before; PRESS strikes the same and, while the key is held,
         * its pressure feeds the string so it swells and sustains; no pressure, no swell */
        double vel_late, pr_late, pr0_late, v_early, p_early;
        plain(), hush();
        note(45, 100), rec(0.2), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 1.0f), rec(3.0), note(45, 0), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 0), rec(0.3);
        v_early = rms(0.02, 0.15), vel_late = rms(2.6, 3.1);
        set(ST_FORCE, STF_PRESS), hush();
        note(45, 100), rec(0.2), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 1.0f), rec(3.0), note(45, 0), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 0), rec(0.3);
        p_early = rms(0.02, 0.15), pr_late = rms(2.6, 3.1);
        hush();
        note(45, 100), rec(3.2), note(45, 0), rec(0.3);
        pr0_late = rms(2.6, 3.1);
        snprintf(d, sizeof d, "A2 held 3 s, pressure full: VEL %.4f at the strike, %.4f late; PRESS %.4f at the strike, %.4f late; PRESS with no pressure %.4f late; peak %.2f",
                 v_early, vel_late, p_early, pr_late, pr0_late, peak());
        ok("FORCE BY PRESS: struck by velocity, then the held key's pressure swells and sustains the string; none, none", fabs(p_early - v_early) < v_early * 0.2 && pr_late > vel_late * 3 && pr0_late < vel_late * 1.5 && peak() < 1 && !bad_number(), d);
        set(ST_FORCE, STF_VEL), hush();
    }
    {   /* a string clicked on the page is plucked where it was clicked (PAD's d). Picked at the middle (the far end of
         * PLACE's range) a string has almost none of its second harmonic; near the bridge it has plenty */
        double near, mid, f0;
        plain(), set(ST_PHARD, 0.2f), hush();
        K(FC_PAD, 1, -1, -1, 0, 100, 3, 0), K(FC_PAD, 1, -1, -1, 0, 0, 0, 0), rec(0.6);
        f0 = pitch(0.1, 0.5), near = h2(0.05, 0.45, f0);
        hush();
        K(FC_PAD, 1, -1, -1, 0, 100, 100, 0), K(FC_PAD, 1, -1, -1, 0, 0, 0, 0), rec(0.6);
        mid = h2(0.05, 0.45, f0);
        hush();
        snprintf(d, sizeof d, "string 1 (%.1f Hz): its second harmonic against its first, picked near the bridge %.3f, at the middle %.3f", f0, near, mid);
        ok("a pluck carried with a place is picked there (mock-up 15: plucked where it is clicked)", f0 > 0 && near > mid * 2, d);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
