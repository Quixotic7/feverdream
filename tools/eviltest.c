/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of EVIL GENIUS (docs/DEVICES-PLAN.md 5.5): a whole SID chip a voice, with three PAL modulators that step on
 * the frame. Through the engine as the page plays it: the device; a note in tune; a chord on PITCH giving its
 * semitones exactly, a frame each; FREE counting the device's frames and NOTE the note's; ONCE ending on its last
 * note; HOLD holding; X2 and X4 halving and quartering a step; a shape of one's own played, looped from LOOP, ended at
 * LENGTH, kept in the project and undone; the wave, mode and IN bits each changing the sound and kept by the file; the
 * same samples whatever the blocks; every preset. The chip's registers are read as the picture has them. No sound card.
 *
 *   fd-eviltest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "evil.h"
#include "evilhash.h"

char *w_save(void);
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}

#define NOUT (44100 * 8)
static float OUT[NOUT], OUTR[NOUT];
static long nout;
static long clock_n;                                    /* samples rendered since the device was put on */
static void rec_n(long n)                               /* n samples, in blocks of at most bs */
{
    while (n > 0) {
        const int m = n > 128 ? 128 : (int)n;
        const float *o = w_render(m);
        int k;
        for (k = 0; k < m && nout < NOUT; k++)
            OUT[nout] = o[k], OUTR[nout++] = o[128 + k];
        n -= m, clock_n += m;
    }
}
static void rec(double seconds) { rec_n((long)(seconds * FD_SR + 0.5)); }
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
static double pitch(double a, double z)                 /* by where the sound best matches itself a period later */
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
        if (c > bv * 1.0001 && c > 0.8) {
            if (bv > 0.8 && lag > best * 1.5)
                break;
            bv = c, best = lag;
        }
    }
    if (!best)
        return 0;
    {
        double cm = 0, c0 = 0, cp = 0;
        for (i = 0; i < n; i++)
            cm += (double)OUT[ia + i] * OUT[ia + i + best - 1], c0 += (double)OUT[ia + i] * OUT[ia + i + best], cp += (double)OUT[ia + i] * OUT[ia + i + best + 1];
        {
            const double den = cm - 2 * c0 + cp, dd = den != 0 ? 0.5 * (cm - cp) / den : 0;
            return FD_SR / ((double)best + dd);
        }
    }
}
static double cents(double f, double want) { return f > 0 ? 1200 * log2(f / want) : 9999; }
static double mtof(int m) { return 440.0 * pow(2.0, (m - 69) / 12.0); }

static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static void setv(int id, float stored) { w_set(1, DV_SOUND, id, stored); }
static void setbi(int id, float x) { setv(id, 0.5f + x * 0.5f); }
static void fresh(int preset)                           /* a device of its own, its clocks at 0 */
{
    w_engine(1, EN_SUB, 0);
    rec_n(128);
    w_engine(1, EN_EVIL, preset);
    nout = 0, clock_n = 0;
}
static void plain(void)
{
    fresh(0);
    setv(EV_ENV(0, EVE_A), 0), setv(EV_ENV(0, EVE_D), 0), setv(EV_ENV(0, EVE_S), 15), setv(EV_ENV(0, EVE_R), 0);
}
/* oscillator 1's FREQ register now, as the picture reads it; and what a note's is */
static float VIEW[EV_VIEW];
static int freq1(void) { ev_view(1, VIEW); return (int)VIEW[EVV_REGS + 0] | (int)VIEW[EVV_REGS + 1] << 8; }
static int reg_of(float semis) { return (int)ev_freq_reg(semis); }
static int semis_of(int reg, int root)                  /* the semitone above root this register is (-99: none) */
{
    int s;
    for (s = -24; s <= 48; s++)
        if (reg_of((float)(root + s)) == reg)
            return s;
    return -99;
}
/* the semitones oscillator 1 plays at each of n frames (frame 0 is the one the note began in): read half way through each */
static void frames_of(int root, int n, double frame, int *out)
{
    int f;
    const long start = clock_n;
    for (f = 0; f < n; f++) {
        const long at = start + (long)(frame * f + frame / 2);
        rec_n(at - clock_n);
        out[f] = semis_of(freq1(), root);
    }
}
static void seq_s(const int *s, int n, char *out, int cap)
{
    int i;
    out[0] = 0;
    for (i = 0; i < n; i++)
        snprintf(out + strlen(out), (size_t)cap - strlen(out), "%s%d", i ? " " : "", s[i]);
}
static uint32_t hash_out(void)
{
    uint32_t h = 2166136261u;
    long i;
    for (i = 0; i < nout; i++) {
        union { float f; uint32_t u; } a = { OUT[i] }, b = { OUTR[i] };
        h = (h ^ a.u) * 16777619u, h = (h ^ b.u) * 16777619u;
    }
    return h;
}

int main(void)
{
    char d[700], a[200], b[200];
    const fd_devtype *ty;
    int i, k;
    w_new();
    w_master(0.8f);

    {   /* the device: its values each on a page once, labels a Move row holds, presets, its shapes kept beside */
        int seen[EV_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_EVIL);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    if (ty->dev->page[i].ids[k] != EV_CLOCK)
                        seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < EV_NP; i++)
                once &= i == EV_CLOCK || seen[i] == 1 || (i == EV_DETUNE && seen[i] == 3), lab &= strlen(ty->dev->par[i].label) <= 10 && ty->dev->par[i].id == i;
        }
        snprintf(d, sizeof d, "%d values on %d pages (CLOCK on each PAL page, DETUNE on each OSC page), %d presets, %d numbers kept beside", ty ? ty->dev->npar : 0,
                 ty ? ty->dev->npage : 0, m_preset_n(EN_EVIL), ty ? ty->blob : 0);
        ok("EVIL GENIUS: 72 values each on a page, twenty-four presets or more, its own shapes kept beside", ty && ty->dev->npar == EV_NP && EV_NP == 72 && once && lab
           && m_preset_n(EN_EVIL) >= 25 && ty->blob == EV_BLOB, d);
    }
    {   /* a note in tune: a pulse, A3 and A4 */
        double c1, c2, l1;
        plain();
        note(57, 110), rec(0.4), c1 = cents(pitch(0.1, 0.3), mtof(57)), l1 = rms(0.1, 0.3), note(57, 0), rec(0.2);
        nout = 0, note(69, 110), rec(0.4), c2 = cents(pitch(0.1, 0.3), mtof(69)), note(69, 0), rec(0.2);
        snprintf(d, sizeof d, "A3 %.2f cents, A4 %.2f cents (the chip's FREQ register is 16 bits at 985 248 Hz); level %.3f", c1, c2, l1);
        ok("a note in tune", fabs(c1) < 3 && fabs(c2) < 3 && l1 > 0.02, d);
    }
    {   /* a chord on PITCH: its semitones exactly, one a frame; UP 2 climbs two octaves; DOWN from the top */
        int s[12], t[8], u[8];
        static const int W1[12] = { 0, 4, 7, 0, 4, 7, 0, 4, 7, 0, 4, 7 }, W2[8] = { 0, 4, 7, 12, 16, 19, 0, 4 }, W3[8] = { 19, 16, 12, 7, 4, 0, 19, 16 };
        plain();
        setv(EV_PAL(0, EVP_WAVE), EVW_MAJ), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f);
        note(48, 100), frames_of(48, 12, 882, s), note(48, 0), rec(0.1);
        setbi(EV_PAL(0, EVP_DEPTH), 0.5f);
        note(48, 100), frames_of(48, 8, 882, t), note(48, 0), rec(0.1);
        setbi(EV_PAL(0, EVP_DEPTH), -0.5f);
        note(48, 100), frames_of(48, 8, 882, u), note(48, 0), rec(0.1);
        seq_s(s, 12, a, sizeof a), seq_s(t, 8, b, sizeof b);
        snprintf(d, sizeof d, "MAJ UP 1: %s; UP 2: %s; DOWN 2:", a, b);
        seq_s(u, 8, a, sizeof a), snprintf(d + strlen(d), sizeof d - strlen(d), " %s", a);
        ok("a chord on PITCH gives its semitones exactly, a frame each", !memcmp(s, W1, sizeof W1) && !memcmp(t, W2, sizeof W2) && !memcmp(u, W3, sizeof W3), d);
    }
    {   /* FREE counts the device's frames: a note begun 300 samples into one moves on at the device's next, 582 later;
         * NOTE counts from the note: a whole frame */
        long cf, cn;
        int was;
        plain();
        setv(EV_PAL(0, EVP_WAVE), EVW_OCT), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f);
        setv(EV_PAL(0, EVP_TRIG), EVG_FREE);
        rec_n(882 * 4 + 300 - clock_n);
        note(48, 100), rec_n(1), was = freq1();
        for (cf = 1; cf < 2000 && freq1() == was; cf++)
            rec_n(1);
        note(48, 0), rec(0.2);
        setv(EV_PAL(0, EVP_TRIG), EVG_NOTE);
        rec_n(882 - clock_n % 882 + 300);
        note(48, 100), rec_n(1), was = freq1();
        for (cn = 1; cn < 2000 && freq1() == was; cn++)
            rec_n(1);
        note(48, 0), rec(0.2);
        snprintf(d, sizeof d, "FREE: the first step %ld samples long (the device's frame ends 582 in); NOTE: %ld (a whole frame, 882)", cf, cn);
        ok("FREE keeps the device's frames, NOTE the note's own", cf == 582 && cn == 882, d);
    }
    {   /* two notes FREE: in step, whenever each began */
        int s1[6], s2[6], same = 1;
        plain();
        setv(EV_VMODE, EVV_POLY);
        setv(EV_PAL(0, EVP_WAVE), EVW_MAJ), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f), setv(EV_PAL(0, EVP_TRIG), EVG_FREE);
        note(48, 100), rec_n(882 * 2 + 400);            /* the second begun part way into the third frame */
        note(55, 100);
        {
            const long base = clock_n - clock_n % 882 + 882;
            for (i = 0; i < 6; i++) {
                rec_n(base + 882 * i + 441 - clock_n);
                s2[i] = semis_of(freq1(), 55);          /* (the newest voice: the second note) */
                s1[i] = (int)((clock_n / 882) % 3);
                same &= (s2[i] == (s1[i] == 0 ? 0 : s1[i] == 1 ? 4 : 7));
            }
        }
        note(48, 0), note(55, 0), rec(0.2);
        seq_s(s2, 6, a, sizeof a);
        snprintf(d, sizeof d, "the second note's steps at the device's frames: %s (the device's frame count mod 3 says 0 4 7 in turn)", a);
        ok("FREE keeps two notes in step", same, d);
    }
    {   /* ONCE ends on the last note; HOLD holds */
        int s[8], h[6], held = 1;
        static const int W[8] = { 0, 4, 7, 7, 7, 7, 7, 7 };
        plain();
        setv(EV_PAL(0, EVP_WAVE), EVW_MAJ), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f), setv(EV_PAL(0, EVP_TRIG), EVG_ONCE);
        note(48, 100), frames_of(48, 8, 882, s), note(48, 0), rec(0.1);
        setv(EV_PAL(0, EVP_WAVE), EVW_TRI), setv(EV_PAL(0, EVP_TRIG), EVG_HOLD), setv(EV_PAL(0, EVP_SPEED), 3), setbi(EV_PAL(0, EVP_DEPTH), 0.25f);
        rec_n(882 * 5 + 77);
        note(48, 100);
        {
            int f0;
            rec_n(441), f0 = freq1();
            for (i = 0; i < 6; i++)
                rec_n(882), h[i] = freq1(), held &= h[i] == f0;
        }
        note(48, 0), rec(0.1);
        seq_s(s, 8, a, sizeof a);
        snprintf(d, sizeof d, "ONCE: %s; HOLD: the register %s over six frames", a, held ? "the same" : "MOVED");
        ok("ONCE ends on the last note, HOLD holds", !memcmp(s, W, sizeof W) && held, d);
    }
    {   /* X2 and X4: a step half and a quarter as long */
        long len[3];
        int c;
        for (c = 0; c < 3; c++) {
            int was;
            plain();
            setv(EV_CLOCK, (float)c);
            setv(EV_PAL(0, EVP_WAVE), EVW_OCT), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f), setv(EV_PAL(0, EVP_SPEED), 1);
            note(48, 100), rec_n(1), was = freq1();
            for (len[c] = 1; len[c] < 4000 && freq1() == was; len[c]++)
                rec_n(1);
            note(48, 0), rec(0.1);
        }
        snprintf(d, sizeof d, "a step of SPEED 2 frames: %ld samples at 50, %ld at X2, %ld at X4", len[0], len[1], len[2]);
        ok("X2 and X4 halve and quarter a step", len[0] == 1764 && len[1] == 882 && labs(len[2] - 441) <= 1, d);
    }
    {   /* a step of the tempo follows the tempo on NOTE as on FREE: 1/16 at 150 is a tenth of a second, five frames */
        long len[2];
        int g;
        K(FC_TEMPO, -1, -1, -1, 0, 0, 0, 150);
        for (g = 0; g < 2; g++) {
            int was;
            plain();
            setv(EV_PAL(0, EVP_WAVE), EVW_OCT), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.2f);
            setv(EV_PAL(0, EVP_SPEED), EVS_T16), setv(EV_PAL(0, EVP_TRIG), g ? EVG_FREE : EVG_NOTE);
            note(48, 100), rec_n(1), was = freq1();
            for (len[g] = 1; len[g] < 12000 && freq1() == was; len[g]++)
                rec_n(1);
            if (g)                                      /* FREE starts where the device's frames are: its first step is part of one; time the next */
                for (was = freq1(), len[g] = 0; len[g] < 12000 && freq1() == was; len[g]++)
                    rec_n(1);
            note(48, 0), rec(0.1);
        }
        K(FC_TEMPO, -1, -1, -1, 0, 0, 0, 120);
        snprintf(d, sizeof d, "a step of 1/16 at 150: %ld samples on NOTE, %ld on FREE (4410 is a tenth of a second)", len[0], len[1]);
        ok("a step of the tempo follows the tempo, on NOTE as on FREE", len[0] == 4410 && len[1] == 4410, d);
    }
    {   /* OWN: its steps, round again from LOOP, ended at LENGTH; kept in the project; undone */
        static const int16_t ST[4] = { 0, 50, 29, 13 }; /* 0, 12, 7, 3 semitones (a semitone is 100 / 24) */
        static const int W[10] = { 0, 12, 7, 3, 12, 7, 3, 12, 7, 3 };
        int s[10], o[4];
        char *txt, *copy;
        int16_t keep[EV_BLOB];
        int same, undone;
        plain();
        setv(EV_PAL(0, EVP_WAVE), EVW_OWN), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 1);
        for (i = 0; i < 4; i++)
            K(FC_DEV_BLOB, 1, -1, DV_SOUND, i, ST[i], 0, 0);
        K(FC_DEV_BLOB, 1, -1, DV_SOUND, EV_OLEN, 4, 0, 0);
        K(FC_DEV_BLOB, 1, -1, DV_SOUND, EV_OLOOP, 2, 0, 0);
        note(48, 100), frames_of(48, 10, 882, s), note(48, 0), rec(0.1);
        setv(EV_PAL(0, EVP_TRIG), EVG_ONCE);
        note(48, 100), frames_of(48, 4, 882, o), rec_n(882 * 3), i = semis_of(freq1(), 48), note(48, 0), rec(0.1);
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].sblob, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        same = !memcmp(keep, P.t[1].sblob, sizeof keep) && P.t[1].engine == EN_EVIL;
        {
            const fd_cmd ke = { FC_DEV_BLOB, 0, 0, 1, -1, DV_SOUND, -1, 5, 77, 0, 0 }, ku = { FC_UNDO, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            const int16_t was = P.t[1].sblob[5];
            fd_reply r;
            fd_cmd_apply(&ke, 0, 0, &r);
            undone = P.t[1].sblob[5] == 77;
            fd_cmd_apply(&ku, 0, 0, &r);
            undone &= P.t[1].sblob[5] == was;
        }
        seq_s(s, 10, a, sizeof a), seq_s(o, 4, b, sizeof b);
        snprintf(d, sizeof d, "LENGTH 4, LOOP 2: %s; ONCE: %s then %d; the file %s it, read again %s; undone: %s", a, b, i,
                 copy && strstr(copy, "\"blob\":[0,50,29,13") ? "keeps" : "DROPS", same ? "the same" : "CHANGED", undone ? "yes" : "NO");
        ok("a shape of one's own: its steps, looped from LOOP, ended at LENGTH, kept and undone", !memcmp(s, W, sizeof W) && o[3] == 3 && i == 3 && same && undone
           && copy && strstr(copy, "\"blob\":[0,50,29,13"), d);
        free(copy);
    }
    {   /* OWN chosen first: the chord sounding is copied into it */
        int16_t own[EV_OWNN];
        float v[EV_NP];
        memcpy(v, P.t[1].synth, sizeof v);
        v[EV_PAL(1, EVP_WAVE)] = EVW_MIN, v[EV_PAL(1, EVP_TO)] = EVT_PITCH, v[EV_PAL(1, EVP_DEPTH)] = 0.5f + 0.25f, v[EV_PAL(1, EVP_PHASE)] = 0;
        ev_own_seed(v, P.t[1].sblob, 1, own);
        snprintf(d, sizeof d, "MIN UP 2 as steps: %d %d %d %d %d %d, LENGTH %d, LOOP %d", own[0], own[1], own[2], own[3], own[4], own[5], own[EV_OLEN], own[EV_OLOOP]);
        ok("OWN chosen first takes the chord sounding", own[EV_OLEN] == 6 && own[0] == 0 && own[1] == 13 && own[2] == 29 && own[3] == 50 && own[4] == 63 && own[5] == 79 && own[EV_OLOOP] == 1, d);
    }
    {   /* OWN chosen by hand, for the first time: the engine copies the chord in and DEPTH goes to 100 %; once drawn, never again (a value turned is
         * no step of undo, and this is part of turning it) */
        const int16_t *o = P.t[1].sblob + 2 * EV_OWNN;
        int first, again, past;
        fresh(0);
        setbi(EV_PAL(2, EVP_DEPTH), 0.5f);              /* PAL 3: MAJ on PITCH, UP 2 */
        setv(EV_PAL(2, EVP_WAVE), EVW_OWN);
        first = o[0] == 0 && o[1] == 17 && o[2] == 29 && o[3] == 50 && o[4] == 67 && o[5] == 79 && o[EV_OLEN] == 6 && o[EV_OLOOP] == 1
                && P.t[1].synth[EV_PAL(2, EVP_DEPTH)] == 1.0f;
        snprintf(d, sizeof d, "first: %d %d %d %d %d %d LENGTH %d DEPTH %.2f", o[0], o[1], o[2], o[3], o[4], o[5], o[EV_OLEN], (double)P.t[1].synth[EV_PAL(2, EVP_DEPTH)]);
        setv(EV_PAL(2, EVP_WAVE), EVW_MIN);             /* on past OWN, as a stepped knob turns: DEPTH back as it was */
        past = P.t[1].synth[EV_PAL(2, EVP_DEPTH)] == 0.75f;
        snprintf(d + strlen(d), sizeof d - strlen(d), "; on past it: DEPTH %.2f", (double)P.t[1].synth[EV_PAL(2, EVP_DEPTH)]);
        setv(EV_PAL(2, EVP_DEPTH), 0.75f), setv(EV_PAL(2, EVP_WAVE), EVW_OWN);
        again = o[1] == 17 && P.t[1].synth[EV_PAL(2, EVP_DEPTH)] == 0.75f;
        snprintf(d + strlen(d), sizeof d - strlen(d), "; chosen again: %s", again ? "kept as drawn" : "COPIED AGAIN");
        ok("OWN chosen by hand the first time takes the chord in, at DEPTH 100 %, and only the first time; turned on past, DEPTH comes back", first && again && past, d);
    }
    {   /* the bits: each wave, the filter's mode, its IN, changes the sound; the file keeps them */
        double base, b72, w2, w3, md, in, pw;
        uint32_t h1, h2;
        char *txt, *copy;
        int kept;
        plain();
        note(48, 100), rec(0.3), base = rms(0.05, 0.3), h1 = hash_out(), note(48, 0), rec(0.2);
        nout = 0, setv(EV_OSC(0, EVO_WAVE), EVOW_SAW), note(48, 100), rec(0.3), w2 = hash_out() != h1, note(48, 0), rec(0.2);
        nout = 0, setv(EV_OSC(0, EVO_WAVE), EVOW_PS), note(48, 100), rec(0.3), h2 = hash_out(), w3 = h2 != h1, note(48, 0), rec(0.2);
        nout = 0, setv(EV_OSC(0, EVO_WAVE), EVOW_PUL), note(72, 100), rec(0.3), b72 = rms(0.05, 0.3), note(72, 0), rec(0.2);
        nout = 0, setv(EV_FREQ, 200), setv(EV_MODE, EVF_LP), note(72, 100), rec(0.3), md = rms(0.05, 0.3), note(72, 0), rec(0.2);
        nout = 0, setv(EV_IN, 0), note(72, 100), rec(0.3), in = rms(0.05, 0.3), note(72, 0), rec(0.2);
        nout = 0, setv(EV_OSC(0, EVO_WAVE), EVOW_PUL), setv(EV_OSC(0, EVO_WIDTH), 0.1f), note(48, 100), rec(0.3), pw = rms(0.05, 0.3), note(48, 0), rec(0.2);
        setv(EV_OSC(1, EVO_WAVE), EVOW_PT), setv(EV_OSC(1, EVO_MOD), EVM_RING), setv(EV_IN, 5);
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        kept = P.t[1].engine == EN_EVIL && (int)P.t[1].synth[EV_OSC(1, EVO_WAVE)] == EVOW_PT && (int)P.t[1].synth[EV_OSC(1, EVO_MOD)] == EVM_RING
               && (int)P.t[1].synth[EV_IN] == 5 && (int)P.t[1].synth[EV_MODE] == EVF_LP && (int)P.t[1].synth[EV_FREQ] == 200;
        free(copy);
        snprintf(d, sizeof d, "pulse %.3f; saw %s; pulse+saw %s; C5 %.3f, through LP at 200 %.3f; nothing IN, round the filter %.3f; width 10 %% %.3f; the file keeps them: %s", base,
                 w2 ? "differs" : "THE SAME", w3 ? "differs" : "THE SAME", b72, md, in, pw, kept ? "yes" : "NO");
        ok("the wave, mode and IN bits each change the sound, and the file keeps them", w2 && w3 && md < b72 * 0.6 && in > md * 1.5 && fabs(pw - base) > 0.005 && kept, d);
    }
    {   /* the same samples whatever the blocks: a chord on PITCH and the filter's envelope, in 128s and in odd pieces */
        uint32_t h[2];
        int pass;
        for (pass = 0; pass < 2; pass++) {
            plain();
            setv(EV_PAL(0, EVP_WAVE), EVW_MI7), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setbi(EV_PAL(0, EVP_DEPTH), 0.5f);
            setv(EV_PAL(1, EVP_WAVE), EVW_SIN), setv(EV_PAL(1, EVP_TO), EVT_W1), setbi(EV_PAL(1, EVP_DEPTH), 0.4f), setv(EV_PAL(1, EVP_TRIG), EVG_FREE);
            setv(EV_MODE, EVF_LP), setv(EV_FREQ, 600), setbi(EV_FENV, 0.3f), setv(EV_FD, 0.4f);
            note(50, 100);
            if (!pass)
                rec_n(44100);
            else {
                long left = 44100, n = 1;
                while (left > 0) {
                    const long m = n > left ? left : n;
                    rec_n(m), left -= m, n = n * 7 % 127 + 1;
                }
            }
            note(50, 0), rec_n(4410);
            h[pass] = hash_out();
        }
        snprintf(d, sizeof d, "in 128s %08x, in pieces of 1 to 127 %08x", h[0], h[1]);
        ok("the same samples whatever the blocks", h[0] == h[1], d);
    }
    {   /* a note's samples on a device of its own: the hash the page's check and the Move's bench give too */
        const uint32_t h0 = ev_selftest(0), h1 = ev_selftest(ev_preset_n() > 26 ? 26 : 1), again = ev_selftest(0);
        snprintf(d, sizeof d, "INIT %08x, %s %08x (the same again: %s); the page's check and fd-bench on the Move are to give these", h0,
                 m_preset_name(EN_EVIL, ev_preset_n() > 26 ? 26 : 1), h1, again == h0 ? "yes" : "NO");
        ok("a note's samples, hashed, for the page and the Move to give the same", again == h0 && h0 == EV_HASH_INIT && h1 == EV_HASH_P26, d);
    }
    {   /* every preset: a chord sounds, stays under full scale, ends, and no number goes bad */
        char bad[400] = "";
        int good = 0;
        for (i = 0; i < m_preset_n(EN_EVIL); i++) {
            double held, pk, tail;
            fresh(i);
            note(60, 110), note(64, 100), note(67, 100), rec(0.6);
            held = rms(0.0, 0.6), pk = peak();
            note(60, 0), note(64, 0), note(67, 0), rec(6.0);
            tail = rms(6.4, 6.6);
            if (held > 0.004 && pk < 1.0 && tail < 2e-4 && !bad_number())
                good++;
            else if (strlen(bad) < 320)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s(%.4f %.2f %.5f)", m_preset_name(EN_EVIL, i), held, pk, tail);
        }
        snprintf(d, sizeof d, "%d of %d good%s", good, m_preset_n(EN_EVIL), bad);
        ok("every preset sounds, stays under full scale and ends", good == m_preset_n(EN_EVIL), d);
    }
    {   /* PAL on FREE with a FADE moves once a frame, on the device's frames, not again on the note's own (review F4) */
        int was, now, changes = 0, i2;
        fresh(0);
        setv(EV_PAL(0, EVP_WAVE), EVW_SAW), setv(EV_PAL(0, EVP_TO), EVT_PITCH), setv(EV_PAL(0, EVP_SPEED), 15);
        setbi(EV_PAL(0, EVP_DEPTH), 0.5f), setbi(EV_PAL(0, EVP_FADE), 0.6f), setv(EV_PAL(0, EVP_TRIG), EVG_FREE);
        rec_n(300);                                     /* (the device's frames and the note's apart) */
        note(60, 100), rec_n(64), was = freq1();
        for (i2 = 0; i2 < FD_SR / 16; i2++) {
            rec_n(16), now = freq1();
            changes += now != was, was = now;
        }
        note(60, 0), rec(0.3);
        snprintf(d, sizeof d, "a saw on PITCH, FREE, fading out over 3 s, a second held: the register changed %d times (50 frames)", changes);
        ok("PAL on FREE with FADE moves once a frame", changes <= 51 && changes >= 40, d);
    }
    {   /* a new EVIL rests its hard restart at 2 ms, as the firmware does, so a key struck again in the release begins at once
         * (at 0 the chip's own envelope fault holds the attack back 8 to 33 ms; review F6) */
        float hr;
        w_engine(1, EN_SUB, 0), rec_n(128), w_engine(1, EN_EVIL, 0);
        hr = P.t[1].synth[EV_RESTART];
        snprintf(d, sizeof d, "RESTART %.0f ms", (double)hr);
        ok("a new EVIL's RESTART is 2 ms", hr == 2.0f, d);
    }
    {   /* UNISON takes chips a whole note at a time: a note whose chips were taken keeps none, not part of its stack (review F5) */
        double during, after;
        plain();
        setv(EV_UNISON, 3);
        note(48, 100), rec(0.05), note(52, 100), rec(0.05), note(55, 100), rec(0.1);
        during = rms(0.12, 0.2);
        note(52, 0), note(55, 0), rec(0.3);
        after = rms(0.35, 0.5);
        note(48, 0), rec(0.3);
        snprintf(d, sizeof d, "UNISON 3, three keys held: rms %.4f; the last two let go, C2 still held but its chips taken: rms %.5f (none)", during, after);
        ok("UNISON never leaves a part stack", during > 0.01 && after < 1e-4, d);
    }
    {   /* RELEASE 0: the voice's end is no step, and a key struck after it begins with none (review F3: the chip's last
         * sample, 13 % of the note's height, was cut to nothing; the next note began where the chip had been) */
        long j, e = -1, st = -1, at;
        double pk;
        fresh(0);
        note(48, 100), rec(0.3), note(48, 0), rec(0.3);
        pk = peak();
        for (j = 0; j < nout; j++)
            if (OUT[j] != 0)
                e = j;
        at = nout, rec(0.05), note(48, 100), rec(0.05), note(48, 0);
        for (j = at; j < nout && st < 0; j++)
            if (OUT[j] != 0)
                st = j;
        snprintf(d, sizeof d, "INIT, RELEASE 0: the note's peak %.3f; its last sample %+.5f; struck again, its first %+.5f", pk, e >= 0 ? OUT[e] : 0, st >= 0 ? OUT[st] : 0);
        ok("a voice ends and begins with no step", e >= 0 && st >= 0 && fabs(OUT[e]) < 0.0003 && fabs(OUT[st]) < 0.0003, d);
        rec(0.3);
    }
    {   /* FADE is a time, in or out, as the plan has it, not a percent (review F2) */
        const fd_param *fp = &r_type(DT_EVIL)->dev->par[EV_PAL(0, EVP_FADE)];
        char num[16], unit[16], sp[64], n2[16], u2[16], s2[64];
        par_text(fp, 0.25f, num, unit, sp), par_text(fp, 0.5f, n2, u2, s2);
        snprintf(d, sizeof d, "FADE a quarter of the way: \"%s %s\" (%s); in the middle: \"%s\"", num, unit, sp, n2);
        ok("FADE is shown as a time in or out", !strcmp(num, "IN 2.5") && !strcmp(unit, "S") && !strcmp(n2, "OFF"), d);
    }
    {   /* a shape's edge falls on its frame at every SPEED in frames, its steps summed a frame at a time as the voice sums
         * them (review F1: at SPEED 3, 5, 6, 7 and 9 to 15 some edges came a frame early or late) */
        float vv[FD_NINSTV];
        int sp, bad = 0, worst = 0;
        memset(vv, 0, sizeof vv);
        vv[EV_PAL(0, EVP_WAVE)] = EVW_SQR;
        for (sp = 1; sp <= 15; sp++) {
            double st = 0;
            float was = ev_shape_at(vv, 0, 0, 0, 0, 0);
            long f, last = 0;
            for (f = 1; f < 6000; f++) {
                float now;
                st += 1.0 / sp;
                now = ev_shape_at(vv, 0, 0, st, 0, 0);
                if (now != was) {
                    if (f - last != 4 * sp && last)
                        bad++, worst = worst ? worst : sp;
                    last = f, was = now;
                }
            }
        }
        snprintf(d, sizeof d, "%d edges of a square off their frame%s", bad, worst ? " (first at a SPEED of so many frames:" : "");
        if (worst)
            snprintf(d + strlen(d), sizeof d - strlen(d), " %d)", worst);
        ok("a shape's edges fall on their frames at every SPEED", bad == 0, d);
    }
    {   /* the room's numbers (docs/DEVICES-PLAN.md 7.3): the newest notes' pitches, when each began and ended in frames, the
         * frame clock and the beat, moving as notes are played and as Play runs */
        float c0, held[3], let[3], chord[6], fps, beat0, beat1, frac, fpb;
        int n1, n3;
        K(FC_TEMPO, -1, -1, -1, 0, 0, 0, 120);
        plain();
        ev_view(1, VIEW), c0 = VIEW[EVV_RUN];
        note(48, 100), rec_n(882 * 3);
        ev_view(1, VIEW), n1 = (int)VIEW[EVV_RUN + 5];
        memcpy(held, VIEW + EVV_NOTES, sizeof held);
        note(48, 0), rec_n(882 * 2);
        ev_view(1, VIEW), memcpy(let, VIEW + EVV_NOTES, sizeof let);
        note(55, 100), note(60, 100), rec_n(441);
        ev_view(1, VIEW), n3 = (int)VIEW[EVV_RUN + 5], memcpy(chord, VIEW + EVV_NOTES, sizeof chord);
        fps = VIEW[EVV_RUN + 1], beat0 = VIEW[EVV_RUN + 2];
        snprintf(d, sizeof d, "clock %.2f to %.2f frames, %.0f a second; held: %d note, %.0f begun %.2f ago, ended %.0f; let go: begun %.2f ago, ended %.2f ago;"
                 " a chord of two after it: %d notes, the newest %.0f and %.0f, begun %.2f and %.2f ago, ended %.0f; stopped, the beat %.0f",
                 (double)c0, (double)VIEW[EVV_RUN], (double)fps, n1, (double)held[0], (double)held[1], (double)held[2], (double)let[1], (double)let[2],
                 n3, (double)chord[0], (double)chord[3], (double)chord[1], (double)chord[4], (double)chord[2], (double)beat0);
        ok("the view gives the newest notes' pitches, their starts and ends in frames, and the frame clock",
           n1 == 1 && held[0] == 48 && fabsf(held[1] - 3) < 0.01f && held[2] == -1 && fabsf(let[1] - 5) < 0.01f && fabsf(let[2] - 2) < 0.01f
           && n3 == 3 && ((chord[0] == 60 && chord[3] == 55) || (chord[0] == 55 && chord[3] == 60)) && fabsf(chord[1] - 0.5f) < 0.01f && chord[2] == -1
           && fabsf(VIEW[EVV_RUN] - c0 - 5.5f) < 0.01f && fps == 50 && beat0 == -1, d);
        note(55, 0), note(60, 0);
        w_play(1), rec(0.6);
        ev_view(1, VIEW), beat1 = VIEW[EVV_RUN + 2], frac = VIEW[EVV_RUN + 3], fpb = VIEW[EVV_RUN + 4];
        w_play(0), rec(0.1);
        snprintf(d, sizeof d, "0.6 s into Play at 120: beat %.0f and %.2f of the next, %.1f frames a beat", (double)beat1, (double)frac, (double)fpb);
        ok("the view gives the beat while Play runs", beat1 == 1 && frac > 0.1f && frac < 0.3f && fabsf(fpb - 25) < 0.01f, d);
    }
    {   /* the room (7.3), worked out from the view alone: the agent on the newest note, at its height among the notes lately
         * played, running while it is held; let go, a somersault, higher the longer the gap was; a chord's top note his, its
         * others lines under it; nothing played, by the lift; a bolt that lands where he still is catches him */
        float w[EV_VIEW], r[EVR_HEAD + EVR_NP * EVR_PLAT], r2[EVR_HEAD + EVR_NP * EVR_PLAT];
        float lift_x, one_x, one_h, lo_h, hi_h, arc_short, arc_long, chord_h, chord_p, o1, o2, zap_fast, zap_slow;
        int lift_pose, one_pose, nplat;
        float *R = w + EVV_RUN, *N = w + EVV_NOTES;
        memset(w, 0, sizeof w);
        R[0] = 130, R[1] = 50, R[2] = -1, R[3] = 0, R[4] = 25, R[5] = 0;      /* stopped: a bar is 100 frames, now 30 into it */
        ev_room(w, r), lift_x = r[0], lift_pose = (int)r[3];
        R[5] = 1, N[0] = 60, N[1] = 10, N[2] = -1;                           /* one note, held, begun 10 frames ago */
        ev_room(w, r), one_x = r[0], one_h = r[1], one_pose = (int)r[3], nplat = (int)r[8];
        snprintf(d, sizeof d, "nothing played: at %.2f, pose %d; a note held: at %.2f, height %.2f, pose %d, %d platform from %.2f to %.2f, lit %.0f",
                 (double)lift_x, lift_pose, (double)one_x, (double)one_h, one_pose, nplat, (double)r[9], (double)r[10], (double)r[12]);
        ok("the room: by the lift with nothing played; on a held note, where now is, running", lift_x == 1 && lift_pose == EVR_STAND && one_h > 0.2f && fabsf(one_x - 0.3f) < 1e-4f
           && one_pose >= EVR_RUN1 && one_pose <= EVR_RUN3 && nplat == 1 && fabsf(r[9] - 0.2f) < 1e-4f && fabsf(r[10] - 0.3f) < 1e-4f && r[12] == 1, d);
        R[5] = 2, N[0] = 72, N[1] = 8, N[2] = -1, N[3] = 48, N[4] = 30, N[5] = 20;     /* a low note, then a high one held */
        ev_room(w, r), hi_h = r[1];
        N[0] = 48, N[3] = 72;                                                /* the other way round */
        ev_room(w, r), lo_h = r[1];
        arc_short = arc_long = 0;                                            /* the leap's top: a note held 4 frames, 8 frames after the note before; then 48 */
        for (i = 0; i < 400; i++) {
            const float e = (float)i * 0.25f;
            N[0] = 60, N[1] = e + 4, N[2] = e, N[3] = 55, N[4] = e + 4 + 8, N[5] = e + 8;
            ev_room(w, r), arc_short = r[2] > arc_short ? r[2] : arc_short;
            N[4] = e + 4 + 48, N[5] = e + 48;
            ev_room(w, r), arc_long = r[2] > arc_long ? r[2] : arc_long;
        }
        R[5] = 3, N[0] = 64, N[1] = 6, N[2] = -1, N[3] = 72, N[4] = 6, N[5] = -1, N[6] = 67, N[7] = 6, N[8] = -1;   /* a chord */
        ev_room(w, r), chord_h = r[1], chord_p = r[EVR_HEAD + 2], o1 = r[EVR_HEAD + 4], o2 = r[EVR_HEAD + 5];
        R[5] = 2, N[0] = 60, N[1] = 1, N[2] = -1, N[3] = 62, N[4] = 3, N[5] = 2;      /* a note 2 frames after the one before */
        ev_room(w, r), zap_fast = r[5];
        N[4] = 30, N[5] = 20;                                                          /* .. and 29 after it */
        ev_room(w, r2), zap_slow = r2[5];
        snprintf(d, sizeof d, "C3 then C5 held: height %.2f; C5 then C3: %.2f; the top of a leap after a note 8 frames after the one before: %.2f of his height, "
                 "48 after: %.2f; a chord of E, G and C: height %.2f, the others at %.2f and %.2f; a bolt %.2f s old where he was 2 frames ago: caught %.0f, 29 ago: %.0f",
                 (double)hi_h, (double)lo_h, (double)arc_short, (double)arc_long, (double)chord_h, (double)o1, (double)o2, (double)r[6], (double)zap_fast, (double)zap_slow);
        ok("the room follows the notes: a height by pitch, a higher leap for a longer gap, a chord's top note, a bolt where he still is",
           hi_h > 0.99f && fabsf(lo_h - 0.2f) < 0.01f && arc_short > 0 && arc_long > arc_short && fabsf(chord_h - chord_p) < 1e-4f && o1 >= 0 && o1 < chord_h && o2 >= 0 && o2 < chord_h
           && r[6] >= 0 && zap_fast == 1 && zap_slow == 0, d);
    }
    {   /* the room through the engine: a note held, the agent on it and moving along with the clock; a higher note after it, higher */
        float x0, x1, h0, h1;
        plain();
        note(48, 100), rec_n(882 * 6), ev_view(1, VIEW), x0 = VIEW[EVV_ROOM], h0 = VIEW[EVV_ROOM + 1];
        rec_n(882 * 4), ev_view(1, VIEW), x1 = VIEW[EVV_ROOM];
        note(48, 0), rec_n(882 * 3), note(67, 100), rec_n(882 * 6), ev_view(1, VIEW), h1 = VIEW[EVV_ROOM + 1];
        note(67, 0), rec(0.3);
        snprintf(d, sizeof d, "C3 held: at %.3f, then %.3f four frames on (a bar is %.0f frames); height %.2f; G4 after it: %.2f", (double)x0, (double)x1,
                 (double)(4 * VIEW[EVV_RUN + 4]), (double)h0, (double)h1);
        ok("through the engine, the agent runs along a held note and a higher note stands him higher", x1 > x0 && fabsf(x1 - x0 - 4 / (4 * VIEW[EVV_RUN + 4])) < 0.002f && h1 > h0, d);
    }
    {   /* EVIL's peek (docs/DEVICES-PLAN.md 7.2): a value as its newest voice has it, its PAL modulators applied; its envelopes */
        float f[48], base, held_l, rel_l, fl;
        int changes = 0, i2, st_held, st_rel, fst, none;
        plain();
        setv(EV_MODE, EVF_LP), setv(EV_FREQ, 1000);
        setv(EV_PAL(0, EVP_WAVE), EVW_TRI), setv(EV_PAL(0, EVP_TO), EVT_FREQ), setv(EV_PAL(0, EVP_SPEED), 0), setbi(EV_PAL(0, EVP_DEPTH), 0.3f);
        rec_n(882), base = d_live(1, EV_FREQ);
        note(48, 100);
        for (i2 = 0; i2 < 48; i2++) {
            rec_n(128), f[i2] = d_live(1, EV_FREQ);
            changes += i2 && f[i2] != f[i2 - 1];
        }
        st_held = d_env(1, 1, &held_l), fst = d_env(1, 0, &fl);
        note(48, 0), rec_n(64), st_rel = d_env(1, 1, &rel_l);
        rec(0.5), none = d_env(1, 1, &rel_l);
        snprintf(d, sizeof d, "FREQ 1000, PAL 1 a triangle on it: nothing sounding %.0f; a note: %.0f %.0f %.0f %.0f .., %d changes in 48 blocks; the level envelope's stage held %d (%.2f), let go %d, ended %d; the filter's %d",
                 (double)base, (double)f[0], (double)f[10], (double)f[20], (double)f[30], changes, st_held, (double)held_l, st_rel, none, fst);
        ok("EVIL's peek: a value as its newest voice has it, PAL applied, moving block to block; its envelopes' stages", base == 1000 && changes >= 4 && f[20] != 1000
           && st_held >= 0 && st_held <= 1 && held_l > 0 && st_rel == 2 && none == -1 && fst >= 0, d);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
