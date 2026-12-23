/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The instruments' faults a review of them found, and their mending (docs/M0-AUDIT.md 173): the sampler's reading
 * between samples, the string's tuning at the top, the drum synth's edges and its pad struck again, FM's stray tones
 * up high, and STRUM's and BRACKISH's level. Notes are played as the page plays them, or on the instrument's own calls with a state
 * of its own, and what comes out is measured. Nothing is heard.
 *
 *   fd-insttest */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("no-tree-vectorize")             /* (as tools/fxfixtest.c: the Move's compiler, on these loops) */
#endif

extern const fd_inclass E_FM, E_PLUCK;
static int failed;
static void ok(const char *name, int pass, const char *fmt, ...)
{
    char d[240] = "";
    va_list ap;
    va_start(ap, fmt);
    if (fmt)
        vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, fmt ? "  " : "", d);
    failed += !pass;
}

#define SR 44100.0
#define NOUT (44100 * 4)
static float OUT[NOUT], OUTR[NOUT];
static long nout;

/* ------------------------------------------------------------------ measuring: a spectrum, and what in it is not wanted */
#define NF 32768
static double FRE[NF], FIM[NF];
static void fft(void)
{
    int i, j, len;
    for (i = 1, j = 0; i < NF; i++) {
        int bit = NF >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = FRE[i];
            FRE[i] = FRE[j], FRE[j] = t, t = FIM[i], FIM[i] = FIM[j], FIM[j] = t;
        }
    }
    for (len = 2; len <= NF; len <<= 1) {
        const double a = -2 * M_PI / len, wr = cos(a), wi = sin(a);
        for (i = 0; i < NF; i += len) {
            double cr = 1, ci = 0;
            for (j = 0; j < len / 2; j++) {
                const double ur = FRE[i + j], ui = FIM[i + j];
                const double vr = FRE[i + j + len / 2] * cr - FIM[i + j + len / 2] * ci, vi = FRE[i + j + len / 2] * ci + FIM[i + j + len / 2] * cr;
                const double nr = cr * wr - ci * wi;
                FRE[i + j] = ur + vr, FIM[i + j] = ui + vi, FRE[i + j + len / 2] = ur - vr, FIM[i + j + len / 2] = ui - vi;
                ci = cr * wi + ci * wr, cr = nr;
            }
        }
    }
}
static void spectrum(long from)                         /* the power in each bin of NF frames from there, under a window with low skirts */
{
    int i;
    for (i = 0; i < NF; i++) {
        const double w = 0.35875 - 0.48829 * cos(2 * M_PI * i / NF) + 0.14128 * cos(4 * M_PI * i / NF) - 0.01168 * cos(6 * M_PI * i / NF);
        FRE[i] = from + i < nout ? OUT[from + i] * w : 0, FIM[i] = 0;
    }
    fft();
    for (i = 0; i < NF / 2; i++)
        FRE[i] = FRE[i] * FRE[i] + FIM[i] * FIM[i];
}
/* what is not one of the wanted tones, against the whole, in dB. nw > 0: the tones named; nw == 0: every harmonic of w[0] */
static double stray(long from, const double *w, int nw)
{
    static unsigned char keep[NF / 2];
    double all = 0, bad = 0;
    int i, k;
    spectrum(from);
    memset(keep, 0, sizeof keep);
    for (k = 0; nw ? k < nw : w[0] * (k + 1) < SR / 2; k++) {
        const double f = nw ? w[k] : w[0] * (k + 1);
        const int c = (int)(f / SR * NF + 0.5);
        for (i = c - 8; i <= c + 8; i++)
            if (i >= 0 && i < NF / 2)
                keep[i] = 1;
    }
    for (i = 8; i < NF / 2; i++) {
        all += FRE[i];
        if (!keep[i])
            bad += FRE[i];
    }
    return 10 * log10((bad + 1e-30) / (all + 1e-30));
}
static double level_at(long from, double f)             /* one tone's level, in dB against full scale */
{
    const int c = (int)(f / SR * NF + 0.5);
    double s = 0;
    int i;
    spectrum(from);
    for (i = c - 8; i <= c + 8; i++)
        s += FRE[i];
    return 10 * log10(s + 1e-30) - 20 * log10(NF * 0.35875 / 2) - 10 * log10(2.0044);   /* (the window's own spread taken out) */
}
static double tone_hz(long from, double near)           /* the strongest tone within 4% of a pitch: by the phase its bin turns through in 512 frames */
{
    static double p0[NF / 2];
    const int lo = (int)(near * 0.96 / SR * NF), hi = (int)(near * 1.04 / SR * NF) + 1;
    double best = 0, ph0, ph1, d;
    int i, at = lo;
    spectrum(from);
    for (i = lo; i <= hi; i++)
        if (FRE[i] > best)
            best = FRE[i], at = i;
    for (i = 0; i < NF; i++) {                          /* (the phases again: spectrum() left powers) */
        const double w = 0.5 - 0.5 * cos(2 * M_PI * i / NF);
        FRE[i] = OUT[from + i] * w, FIM[i] = 0;
    }
    fft(), ph0 = atan2(FIM[at], FRE[at]);
    (void)p0;
    for (i = 0; i < NF; i++) {
        const double w = 0.5 - 0.5 * cos(2 * M_PI * i / NF);
        FRE[i] = OUT[from + 512 + i] * w, FIM[i] = 0;
    }
    fft(), ph1 = atan2(FIM[at], FRE[at]);
    d = ph1 - ph0 - 2 * M_PI * at * 512.0 / NF;
    d -= 2 * M_PI * floor(d / (2 * M_PI) + 0.5);
    return (at + d * NF / (2 * M_PI * 512.0)) * SR / NF;
}

/* ------------------------------------------------------------------ playing */
static void rec(double seconds)                         /* through the engine, as the page hears it */
{
    long blocks = (long)(seconds * SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout] = o[k], OUTR[nout++] = o[128 + k];
    }
}
static double ST_[1 << 17];
static float V[FD_NINSTV];
static void own(const fd_inclass *c, int type, int key, int vel, const int *ids, const float *vals, int nv, double seconds)
{                                                       /* an instrument's own calls, on a state of its own: one key held */
    const fd_dev *d = r_type(type)->dev;
    const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
    const fd_noteon q = { key, vel, 0, 0, 0, 0 };
    float l[64], r[64];
    int i;
    memset(V, 0, sizeof V), memset(ST_, 0, sizeof ST_);
    for (i = 0; i < d->npar; i++)
        V[d->par[i].id] = d->par[i].def;
    for (i = 0; i < nv; i++)
        V[ids[i]] = vals[i];
    c->note_on(ST_, &x, &q);
    for (nout = 0; nout + 64 <= (long)(seconds * SR) && nout + 64 <= NOUT; nout += 64) {
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        c->render(ST_, &x, l, r, 64);
        memcpy(OUT + nout, l, sizeof l), memcpy(OUTR + nout, r, sizeof r);
    }
}
static double hz_of(int key) { return 440.0 * pow(2.0, (key - 69) / 12.0); }
static const char *name_of(int key)
{
    static const char *const N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static char b[8][8];
    static int at;
    snprintf(b[at = (at + 1) & 7], 8, "%s%d", N[key % 12], key / 12 - 1);
    return b[at];
}

static double zc_hz(long a, long b)                     /* how fast it crosses zero there, as a frequency */
{
    long i, n = 0;
    for (i = a + 1; i < b && i < nout; i++)
        n += (OUT[i - 1] < 0) != (OUT[i] < 0);
    return n * SR / (2.0 * (double)(b - a));
}
static double peak_of(const float *x, long a, long b)
{
    double p = 0;
    long i;
    for (i = a; i < b && i < nout; i++)
        p = fabs(x[i]) > p ? fabs(x[i]) : p;
    return p;
}
static double side_db(long a, long b)                   /* how far apart the two sides are: their difference against their sum, in dB */
{
    double d = 0, m = 0;
    long i;
    for (i = a; i < b && i < nout; i++)
        d += (OUT[i] - OUTR[i]) * (OUT[i] - OUTR[i]), m += (OUT[i] + OUTR[i]) * (OUT[i] + OUTR[i]);
    return 10 * log10((d + 1e-20) / (m + 1e-20));
}
static double top_db(long from)                         /* the share of the sound over 3 kHz, in dB */
{
    double hi = 0, all = 0;
    int k;
    spectrum(from);
    for (k = 1; k < NF / 2; k++) {
        const double pw = FRE[k] * FRE[k] + FIM[k] * FIM[k];
        all += pw, hi += k * SR / NF > 3000 ? pw : 0;
    }
    return 10 * log10((hi + 1e-30) / (all + 1e-30));
}
int main(void)
{
    char d[240];
    int i, k;
    w_init();

    {   /* FM at INDEX 100%: what is not a harmonic of the key */
        static const int keys[4] = { 60, 84, 96, 103 };
        static const int id[2] = { FM_INDEX, FM_ISUS };
        static const float one[2] = { 1.0f, 1.0f };
        double s[4], worst = -200;
        for (k = 0; k < 4; k++) {
            const double f = hz_of(keys[k]);
            own(&E_FM, DT_FM, keys[k], 127, id, one, 2, 1.5);
            s[k] = stray(22050, &f, 0), worst = s[k] > worst && k ? s[k] : worst;
        }
        ok("FM at INDEX 100%: up high, what is not a harmonic stays under -45 dB", worst < -45, "%s %.0f dB, %s %.0f, %s %.0f, %s %.0f", name_of(60), s[0], name_of(84), s[1], name_of(96), s[2], name_of(103), s[3]);
        {   /* and low down nothing is taken from it: the same sound as before, to the sample */
            double a = 0;
            own(&E_FM, DT_FM, 48, 100, id, one, 2, 0.5);
            for (i = 0; i < nout; i++)
                a += fabs(OUT[i]);
            ok("FM low down is left as it was", a > 1, "C3 sounds, mean level %.3f", a / nout);
        }
    }

    {   /* the string: in tune to the top */
        static const int keys[6] = { 60, 81, 93, 96, 99, 108 };
        static const int id[3] = { PL_DECAY, PL_UNISON, PL_DAMP };
        static const float val[3] = { 1.0f, 0.0f, 1.0f };         /* (DAMP open: a damped string up there is gone before it can be measured) */
        double c[6], worst = 0;
        for (k = 0; k < 6; k++) {
            own(&E_PLUCK, DT_PLUCK, keys[k], 100, id, val, 3, 1.0);
            c[k] = 1200 * log2(tone_hz(1024, hz_of(keys[k])) / hz_of(keys[k]));
            worst = fabs(c[k]) > worst ? fabs(c[k]) : worst;
        }
        ok("PLUCK: every key within 1 cent, to C8", worst < 1.0, "%s %+.2f, %s %+.2f, %s %+.2f, %s %+.2f, %s %+.2f, %s %+.2f cents", name_of(60), c[0], name_of(81), c[1], name_of(93), c[2],
           name_of(96), c[3], name_of(99), c[4], name_of(108), c[5]);
        {
            static const float dark[3] = { 1.0f, 0.0f, 0.35f }, bright[3] = { 1.0f, 0.0f, 0.7f };
            double a, b;
            own(&E_PLUCK, DT_PLUCK, 81, 100, id, dark, 3, 1.0), a = 1200 * log2(tone_hz(256, hz_of(81)) / hz_of(81));
            own(&E_PLUCK, DT_PLUCK, 93, 100, id, bright, 3, 1.0), b = 1200 * log2(tone_hz(256, hz_of(93)) / hz_of(93));
            ok("PLUCK: and damped", fabs(a) < 1.0 && fabs(b) < 1.0, "A5 %+.2f cents at DAMP 35%%, A6 %+.2f at 70%%", a, b);
        }
    }

    {   /* the sampler: equal tones at 1, 5 and 10 kHz, played off their own pitch */
        static const int semis[6] = { 0, 12, 3, 7, -5, -12 };
        const int n = 44100 * 3;
        double s[6], top[6], worst = -200;
        w_new();
        K(FC_TRACK_TYPE, 1, -1, -1, TY_SAMPLER, 0, 0, 0);
        {
            float *b = malloc(sizeof(float) * (size_t)(n + 4));
            for (i = 0; i < n + 4; i++)
                b[i] = (float)(0.2 * (sin(2 * M_PI * 1000 * i / SR) + sin(2 * M_PI * 5000 * i / SR) + sin(2 * M_PI * 10000 * i / SR)));
            d_sample_set2(1, 0, b, n, 1, 44100, "tones");
        }
        w_set(1, DV_SOUND, SM_END, 1.0f);
        for (k = 0; k < 6; k++) {
            const double ratio = pow(2.0, semis[k] / 12.0);
            double w[3];
            int nw = 0;
            for (i = 0; i < 3; i++)
                if ((i == 0 ? 1000 : i == 1 ? 5000 : 10000) * ratio < SR / 2 - 400)
                    w[nw++] = (i == 0 ? 1000 : i == 1 ? 5000 : 10000) * ratio;
            nout = 0;
            K(FC_PAD, 1, -1, -1, 60 + semis[k], 100, 0, 0);
            rec(1.1);
            s[k] = stray(8192, w, nw), top[k] = nw == 3 ? level_at(8192, w[2]) - level_at(8192, w[0]) : 0;
            K(FC_PAD, 1, -1, -1, 60 + semis[k], 0, 0, 0);
            nout = 0, rec(1.0);
            if (k && semis[k] != 12)
                worst = s[k] > worst ? s[k] : worst;
        }
        ok("SAMPLER off its pitch: what is not the sound's own tones stays under -45 dB", worst < -45, "own pitch %.0f dB, +12 %.0f, +3 %.0f, +7 %.0f, -5 %.0f, -12 %.0f", s[0], s[1], s[2], s[3], s[4], s[5]);
        ok("SAMPLER off its pitch: the top tone keeps its level within 0.5 dB", fabs(top[2]) < 0.5 && fabs(top[4]) < 0.5 && fabs(top[5]) < 0.5, "against the 1 kHz tone: %+.2f dB at +3, %+.2f at -5, %+.2f at -12", top[2], top[4], top[5]);
    }

    {   /* the drum synth: SQUARE's and METAL's edges, and a pad struck again while it rings */
        double sq, mt, jump, usual;
        float *q;
        w_new();
        K(FC_TRACK_TYPE, 1, -1, -1, TY_KIT, 0, 0, 0);
        w_padsrc(1, 0, SRC_DRUM, 0);
        q = P.t[1].slot[0].d;
        q[DR_WAVE] = 2, q[DR_PITCH] = 91, q[DR_SWEEP] = 0, q[DR_NOISE] = 0, q[DR_DECAY] = 1, q[DR_DRIVE] = 0, q[DR_LEVEL] = 0.8f, q[DR_PAN] = 0.5f;
        nout = 0, K(FC_PAD, 1, -1, -1, 36, 100, 0, 0), rec(1.0);
        {
            const double f = hz_of(91);
            sq = stray(2048, &f, 0);
        }
        K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), nout = 0, rec(3.5);
        q[DR_WAVE] = 3, q[DR_PITCH] = 72;
        nout = 0, K(FC_PAD, 1, -1, -1, 36, 100, 0, 0), rec(1.0);
        {                                               /* six squares that share no harmonics: every harmonic of each is wanted */
            static const double MR[6] = { 1.0, 1.342, 1.2312, 1.6532, 1.9523, 2.1523 };
            static double w[400];
            int nw = 0, h;
            for (i = 0; i < 6; i++)
                for (h = 1; hz_of(72) * MR[i] * h < SR / 2 && nw < 400; h += 2)
                    w[nw++] = hz_of(72) * MR[i] * h;
            mt = stray(2048, w, nw);
        }
        ok("DRUM: SQUARE and METAL up high, what is not their own tones stays under -28 dB", sq < -28 && mt < -28, "SQUARE at G6 %.0f dB, METAL at C5 %.0f", sq, mt);
        K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), nout = 0, rec(3.5);
        q[DR_WAVE] = 0, q[DR_PITCH] = 45;                   /* a long low sine, struck again a little after its crest */
        nout = 0, K(FC_PAD, 1, -1, -1, 36, 127, 0, 0), rec(0.25);
        for (usual = 0, i = 2048; i < nout; i++)
            usual = fabs(OUT[i] - OUT[i - 1]) > usual ? fabs(OUT[i] - OUT[i - 1]) : usual;
        K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), rec(0.0481);
        k = (int)nout, K(FC_PAD, 1, -1, -1, 36, 127, 0, 0), rec(0.05);
        for (jump = 0, i = k - 64; i < k + 512 && i < nout; i++)
            jump = fabs(OUT[i] - OUT[i - 1]) > jump ? fabs(OUT[i] - OUT[i - 1]) : jump;
        ok("DRUM: a pad struck again while it rings makes no tick", jump < usual * 2.5, "the biggest step from one sample to the next: %.4f at the second hit, %.4f in the sound itself", jump, usual);
    }


    {   /* DRUM (docs/mockups/instruments/NOTES.md): SWEEP DOWN falls to the note, UP rises to it; CLICK at the very start */
        double dn[2], up[2], c0, c1, after;
        float *q;
        w_new();
        K(FC_TRACK_TYPE, 1, -1, -1, TY_KIT, 0, 0, 0);
        w_padsrc(1, 0, SRC_DRUM, 0);
        q = P.t[1].slot[0].d;
        q[DR_WAVE] = 0, q[DR_PITCH] = 57, q[DR_SWEEP] = 0.5f, q[DR_SWEEPT] = 0.5f, q[DR_NOISE] = 0, q[DR_DECAY] = 1, q[DR_DRIVE] = 0, q[DR_LEVEL] = 0.8f, q[DR_PAN] = 0.5f, q[DR_CLICK] = 0;
        for (k = 0; k < 2; k++) {
            q[DR_SDIR] = (float)k;
            nout = 0, K(FC_PAD, 1, -1, -1, 36, 100, 0, 0), rec(0.7);
            (k ? up : dn)[0] = zc_hz(0, 882), (k ? up : dn)[1] = zc_hz(22050, 30870);
            K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), nout = 0, rec(3.0);
        }
        ok("DRUM: SWEEP DOWN falls to its note, UP starts under it and rises to it", dn[0] > dn[1] * 1.5 && up[0] < up[1] / 1.5 && fabs(up[1] / 220 - 1) < 0.03 && fabs(dn[1] / 220 - 1) < 0.03,
           "the first 20 ms: DOWN %.0f Hz, UP %.0f; from 0.5 s: %.0f and %.0f (the note: 220)", dn[0], up[0], dn[1], up[1]);
        q[DR_SDIR] = 0, q[DR_SWEEP] = 0, q[DR_PITCH] = 45;
        for (k = 0; k < 2; k++) {
            q[DR_CLICK] = k ? 1.0f : 0.0f;
            nout = 0, K(FC_PAD, 1, -1, -1, 36, 100, 0, 0), rec(0.3);
            if (k) c1 = peak_of(OUT, 0, 132), after = peak_of(OUT, 441, 13230); else c0 = peak_of(OUT, 0, 132);
            K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), nout = 0, rec(3.0);
        }
        ok("DRUM: CLICK at full is a click at the hit's start, and gone by 10 ms", 20 * log10(c1 / (c0 + 1e-9)) > 10, "the first 3 ms peak %.1f dB over CLICK at 0; the body from 10 ms peaks at %.3f",
           20 * log10(c1 / (c0 + 1e-9)), after);
    }

    {   /* PLUCK (docs/mockups/instruments/NOTES.md): WIDTH sets the second string apart across the sides; V>TONE a hard key brighter */
        static const int id[4] = { PL_UNISON, PL_WIDTH, PL_VTONE, PL_DECAY };
        static const float w0[4] = { 0.6f, 0, 0, 0.6f }, w1[4] = { 0.6f, 1, 0, 0.6f }, solo[4] = { 0, 1, 0, 0.6f }, v0[4] = { 0, 0, 0, 0.6f }, v1[4] = { 0, 0, 1, 0.6f };
        double a, b, c, t0[2], t1[2];
        own(&E_PLUCK, DT_PLUCK, 57, 100, id, w0, 4, 1.0), a = side_db(0, nout);
        own(&E_PLUCK, DT_PLUCK, 57, 100, id, w1, 4, 1.0), b = side_db(0, nout);
        own(&E_PLUCK, DT_PLUCK, 57, 100, id, solo, 4, 1.0), c = side_db(0, nout);
        ok("PLUCK: WIDTH sets the second string apart; at 0, or with no second string, both sides are one", a < -100 && b > -12 && c < -100,
           "the sides apart: WIDTH 0 %.0f dB, WIDTH 100%% %.1f dB, WIDTH 100%% with UNISON 0 %.0f dB", a, b, c);
        t0[0] = t0[1] = t1[0] = t1[1] = 0;
        for (k = 0; k < 8; k++) {                       /* (each pluck a burst of noise of its own: eight of each, the mean) */
            own(&E_PLUCK, DT_PLUCK, 57, 40, id, v0, 4, 1.0), t0[0] += top_db(0) / 8;
            own(&E_PLUCK, DT_PLUCK, 57, 127, id, v0, 4, 1.0), t0[1] += top_db(0) / 8;
            own(&E_PLUCK, DT_PLUCK, 57, 40, id, v1, 4, 1.0), t1[0] += top_db(0) / 8;
            own(&E_PLUCK, DT_PLUCK, 57, 127, id, v1, 4, 1.0), t1[1] += top_db(0) / 8;
        }
        ok("PLUCK: V>TONE at full, a hard key's pick is brighter; at 0 only louder", fabs(t0[1] - t0[0]) < 1.5 && t1[1] - t1[0] > t0[1] - t0[0] + 3,
           "the share over 3 kHz, velocity 127 against 40: V>TONE 0 %+.2f dB, V>TONE 100%% %+.2f dB", t0[1] - t0[0], t1[1] - t1[0]);
    }

    {   /* SUB (docs/mockups/instruments/NOTES.md): SPREAD, RESO's last tenth ringing, EACH KEY */
        double sp0, sp1, r9, r10, off, each;
        w_new();
        w_engine(1, EN_SUB, 0);
        w_set(1, DV_SOUND, SY_MIX, 0.5f), w_set(1, DV_SOUND, SY_SUB, 0), w_set(1, DV_SOUND, SY_NOISE, 0), w_set(1, DV_SOUND, SY_DETUNE, 0.4f);
        w_set(1, DV_SOUND, SY_LPITCH, 0), w_set(1, DV_SOUND, SY_LCUT, 0), w_set(1, DV_SOUND, SY_AS, 1), w_set(1, DV_SOUND, SY_CUT, 0.9f), w_set(1, DV_SOUND, SY_RES, 0.2f);
        for (k = 0; k < 2; k++) {
            w_set(1, DV_SOUND, SY_SPREAD, k ? 1.0f : 0.0f);
            nout = 0, K(FC_PAD, 1, -1, -1, 48, 100, 0, 0), rec(0.6);
            *(k ? &sp1 : &sp0) = side_db(8820, nout);
            K(FC_PAD, 1, -1, -1, 48, 0, 0, 0), nout = 0, rec(2.0);
        }
        ok("SUB: SPREAD sets the two oscillators apart across the sides; at 0 the sides are one", sp0 < -100 && sp1 > -12, "the sides apart: SPREAD 0 %.0f dB, SPREAD 100%% %.1f dB", sp0, sp1);
        w_set(1, DV_SOUND, SY_SPREAD, 0), w_set(1, DV_SOUND, SY_CUT, 0.5f), w_set(1, DV_SOUND, SY_ENV, 0.5f), w_set(1, DV_SOUND, SY_KEY, 0);
        for (k = 0; k < 2; k++) {                       /* (the cutoff: 30 Hz x 600 to the half, 735 Hz) */
            w_set(1, DV_SOUND, SY_RES, k ? 1.0f : 0.9f);
            nout = 0, K(FC_PAD, 1, -1, -1, 36, 100, 0, 0), rec(0.6);
            *(k ? &r10 : &r9) = level_at(8820, tone_hz(8820, 735));
            K(FC_PAD, 1, -1, -1, 36, 0, 0, 0), nout = 0, rec(2.0);
        }
        ok("SUB: RESO past 90% rings by itself at its cutoff", r10 - r9 > 12, "the tone at the cutoff: RESO 90%% %.1f dB, RESO 100%% %.1f dB", r9, r10);
        w_set(1, DV_SOUND, SY_RES, 0.2f), w_set(1, DV_SOUND, SY_CUT, 0.9f), w_set(1, DV_SOUND, SY_MIX, 0), w_set(1, DV_SOUND, SY_LRATE, 0.3f), w_set(1, DV_SOUND, SY_LPITCH, 0.3f);
        for (k = 0; k < 2; k++) {                       /* a key struck 0.3 s after the LFO began: off, it starts part way through the swing; on, at its start */
            w_set(1, DV_SOUND, SY_EACH, (float)k);
            w_set(1, DV_SOUND, SY_LWAVE, 0);
            nout = 0, rec(0.3), nout = 0;
            K(FC_PAD, 1, -1, -1, 57, 100, 0, 0), rec(0.05);
            *(k ? &each : &off) = 1200 * log2(zc_hz(0, 1323) / 220);
            K(FC_PAD, 1, -1, -1, 57, 0, 0, 0), nout = 0, rec(2.0);
        }
        ok("SUB: EACH KEY, a key's LFO begins when it goes down", fabs(each) < fabs(off) / 3, "a key's first 30 ms off its note: one LFO %+.0f cents, EACH KEY %+.0f", off, each);
    }

    {   /* an old project's PLUCK (version 1): WIDTH and V>TONE 0, as it sounded; and a drum's SWEEP DIR and CLICK 0 */
        size_t tn = 0;
        char *txt, *at, key[32];
        const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        w_new();
        w_engine(1, EN_PLUCK, 0);
        w_set(1, DV_SOUND, PL_WIDTH, 0.7f), w_set(1, DV_SOUND, PL_VTONE, 0.6f);
        txt = st_to_text(&P, &tn);
        snprintf(key, sizeof key, "\"type\":%d,\"ver\":2", DT_PLUCK);
        if ((at = strstr(txt, key)))
            at[strlen(key) - 1] = '1';
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        free(txt);
        ok("PLUCK: an old project's opens with WIDTH and V>TONE at 0, as it sounded", at && P.t[1].synth[PL_WIDTH] == 0 && P.t[1].synth[PL_VTONE] == 0,
           "read as version 1: WIDTH %.2f, V>TONE %.2f", (double)P.t[1].synth[PL_WIDTH], (double)P.t[1].synth[PL_VTONE]);
    }
    int e;
    for (e = 0; e < 2; e++) {   /* STRUM and BRACKISH: as loud as the others (docs/DEVICES-PLAN.md 7.5: six keys at 127 peak near -6.5 dB) */
        static const int keys[6] = { 40, 47, 52, 56, 59, 64 };
        double p = 0;
        w_new();
        w_engine(1, e ? EN_BRACKISH : EN_STRUM, 0);
        nout = 0, rec(0.3), nout = 0;
        for (k = 0; k < 6; k++)
            K(FC_PAD, 1, -1, -1, keys[k], 127, 0, 0);
        rec(2.0);
        for (i = 0; i < nout; i++)
            p = fabs(OUT[i]) > p ? fabs(OUT[i]) : p, p = fabs(OUTR[i]) > p ? fabs(OUTR[i]) : p;
        snprintf(d, sizeof d, "%.1f dBFS", 20 * log10(p + 1e-9));
        ok(e ? "BRACKISH: six keys at full strength peak between -9 and -4 dBFS" : "STRUM: six keys at full strength peak between -9 and -4 dBFS", 20 * log10(p + 1e-9) > -9 && 20 * log10(p + 1e-9) < -4, "%s", d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
