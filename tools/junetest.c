/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of JUNE (docs/DEVICES-PLAN.md 5.1): the six-voice DCO synth. Some through the engine as the page plays it
 * (pitches, the filter, the chorus, the hand, a lock, the project file), some on the instrument's own calls with a
 * state of its own (how the six voices are given out). What comes out is measured. No sound card.
 *
 *   fd-junetest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "june.h"

extern const fd_inclass E_JUNE;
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
static double rmsof(const float *b, double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double s = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++, n++)
        s += (double)b[i] * b[i];
    return n ? sqrt(s / (double)n) : 0;
}
static double rms(double a, double z) { return rmsof(OUT, a, z); }
static double peak(void)
{
    double p = 0;
    long i;
    for (i = 0; i < nout; i++)
        p = fabs(OUT[i]) > p ? fabs(OUT[i]) : p, p = fabs(OUTR[i]) > p ? fabs(OUTR[i]) : p;
    return p;
}
static double hz(double a, double z)        /* by the rising crossings of a lightly smoothed copy */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double first = 0, last = 0, m = 0, prev = 0;
    for (i = ia; i < ib && i < nout; i++)
        m += OUT[i];
    m /= (double)(ib - ia);
    for (i = ia + 1; i < ib && i < nout; i++) {
        const double x0 = OUT[i - 1] - m, x1 = OUT[i] - m;
        (void)prev;
        if (x0 < 0 && x1 >= 0) {
            const double at = (double)(i - 1) + (-x0 / (x1 - x0));
            if (!n++)
                first = at;
            last = at;
        }
    }
    return n > 1 ? (double)(n - 1) * FD_SR / (last - first) : 0;
}
static int bad_number(void)
{
    long i;
    for (i = 0; i < nout; i++)
        if (!(OUT[i] == OUT[i]) || !(OUTR[i] == OUTR[i]))
            return 1;
    return 0;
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
    K(FC_EXPR, 1, -1, -1, XS_BEND, 0, 0, 0.5f), K(FC_EXPR, 1, -1, -1, XS_WHEEL, 0, 0, 0), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 0);
    for (i = 0; i < 4; i++)
        nout = 0, rec(0.5);
    nout = 0;
}
static const fd_param *par(int id) { return &r_type(DT_JUNE)->dev->par[id]; }
static void set(int id, float real)         /* a value, as it is shown */
{
    const fd_param *p = par(id);
    float v = real;
    if (p->kind == K_CONT)
        v = p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : p->curve == CV_BI ? (real + 100) / 200 : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
/* a plain sound to measure: one saw, the filter open, no chorus, a held level */
static void plain(void)
{
    w_engine(1, EN_JUNE, 0);
    set(JU_PULSE, 0), set(JU_SAW, 1), set(JU_CHORUS, JU_CH_OFF), set(JU_FREQ, 40000), set(JU_KEY, 0), set(JU_S, 100), set(JU_A, 1.5f), set(JU_R, 30);
}
static double c4(int semis) { return 261.6256 * pow(2.0, semis / 12.0); }

/* the instrument's own calls, on a state of its own */
static float V[FD_NINSTV], L[256], R[256];
static int run(void *st, int blocks)
{
    const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
    int i, n = 0;
    for (i = 0; i < blocks; i++)
        memset(L, 0, sizeof L), memset(R, 0, sizeof R), n = E_JUNE.render(st, &x, L, R, 128);
    return n;
}
static void on(void *st, int pitch)
{
    const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
    const fd_noteon q = { pitch, 100, 0, 0, 0, 0 };
    E_JUNE.note_on(st, &x, &q);
}
static void off(void *st, int pitch)
{
    const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
    E_JUNE.note_off(st, &x, pitch);
}
static float peekv(void *st, int what)
{
    const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
    float o = 0;
    E_JUNE.peek(st, &x, what, &o);
    return o;
}

/* ------------------------------------------------------------------ for 7.6 items 5 to 9: JUNE's own calls, measured
 * as the probes measure (tools/probes/): a state of its own for each run, its two sides kept, spectra by Fourier */
#define NG (44100 * 9)
static float GL[NG], GR[NG], HL[NG], HR[NG];
static long ng;
static void *fresh(void) { return calloc(1, E_JUNE.state_size); }
static void grab(void *st, double seconds, float *gl, float *gr)       /* plays on, into gl and gr from the start */
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    for (ng = 0, i = 0; i < blocks && ng + 128 <= NG; i++) {
        run(st, 1);
        memcpy(gl + ng, L, 128 * sizeof(float)), memcpy(gr + ng, R, 128 * sizeof(float));
        ng += 128;
    }
}
/* a plain voice to measure: one saw, the filter open to its top, no resonance, no chorus, no hiss, held at full */
static void base(void)
{
    ju_preset(0, V);
    V[JU_PULSE] = 0, V[JU_SAW] = 1, V[JU_SUB] = 0, V[JU_NOISE] = 0, V[JU_FREQ] = 1, V[JU_RES] = 0, V[JU_KEY] = 0, V[JU_S] = 1, V[JU_A] = 0;
    V[JU_CHORUS] = JU_CH_OFF, V[JU_HISS] = 0, V[JU_HPF] = 1, V[JU_FENV] = 0.5f, V[JU_FLFO] = 0, V[JU_DLFO] = 0, V[JU_VEL] = 0;
    V[JU_LEVEL] = 0.5f, V[JU_ASSIGN] = JU_POLY1, V[JU_PORTA] = 0, V[JU_MODLFO] = 0, V[JU_PWMBY] = JU_BY_MAN;
}
static float hzv(float hz) { return logf(hz / JU_FREQ_LO) / logf(JU_FREQ_HI / JU_FREQ_LO); }
static void fft(double *re, double *im, int n)
{
    int i, j, k, m;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i];
            re[i] = re[j], re[j] = t, t = im[i], im[i] = im[j], im[j] = t;
        }
    }
    for (m = 2; m <= n; m <<= 1)
        for (i = 0; i < m / 2; i++) {
            const double wr = cos(-2 * M_PI * i / m), wi = sin(-2 * M_PI * i / m);
            for (k = i; k < n; k += m) {
                const double xr = re[k + m / 2] * wr - im[k + m / 2] * wi, xi = re[k + m / 2] * wi + im[k + m / 2] * wr;
                re[k + m / 2] = re[k] - xr, im[k + m / 2] = im[k] - xi;
                re[k] += xr, im[k] += xi;
            }
        }
}
#define SEG 4096
static double PS[SEG / 2 + 1];
static void psd(const float *x, long a, long n)  /* the power in each band of 44100/4096 Hz, averaged over windows half over each other */
{
    static double re[SEG], im[SEG];
    long s;
    int i, cnt = 0;
    memset(PS, 0, sizeof PS);
    for (s = a; s + SEG <= a + n; s += SEG / 2, cnt++) {
        for (i = 0; i < SEG; i++)
            re[i] = x[s + i] * (0.5 - 0.5 * cos(2 * M_PI * i / SEG)), im[i] = 0;
        fft(re, im, SEG);
        for (i = 0; i <= SEG / 2; i++)
            PS[i] += re[i] * re[i] + im[i] * im[i];
    }
    for (i = 0; i <= SEG / 2; i++)
        PS[i] /= cnt ? cnt : 1;
}
static double band(double f0, double f1)        /* the power per band between two frequencies, on average, in dB */
{
    int i, n = 0;
    double s = 0;
    for (i = (int)(f0 * SEG / FD_SR + 0.5); i <= (int)(f1 * SEG / FD_SR + 0.5) && i <= SEG / 2; i++, n++)
        s += PS[i];
    return 10 * log10(s / (n ? n : 1) + 1e-30);
}
/* what is not a harmonic of f0 between 20 Hz and 20 kHz, against what is, in dB: its aliases and anything else. One
 * long window of four cosines (Blackman-Harris), so its own leakage lies far under what is measured */
#define AN 65536
static double aliasing(const float *x, long a, double f0)
{
    static double re[AN], im[AN];
    double sig = 0, al = 0;
    int i;
    for (i = 0; i < AN; i++) {
        const double t = 2 * M_PI * i / (AN - 1);
        re[i] = x[a + i] * (0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2 * t) - 0.01168 * cos(3 * t)), im[i] = 0;
    }
    fft(re, im, AN);
    if (f0 <= 0)                                        /* (no pitch given: the loudest there is) */
        for (i = 1, sig = 0; i < AN / 2; i++)
            if (re[i] * re[i] + im[i] * im[i] > sig)
                sig = re[i] * re[i] + im[i] * im[i], f0 = (double)i * FD_SR / AN;
    for (sig = 0, i = 1; i < AN / 2; i++) {
        const double f = (double)i * FD_SR / AN, p = re[i] * re[i] + im[i] * im[i], h = floor(f / f0 + 0.5);
        if (f < 20 || f > 20000)
            continue;
        if (h >= 1 && fabs(f - h * f0) < 8.0 * FD_SR / AN)
            sig += p;
        else
            al += p;
    }
    return 10 * log10(al / (sig + 1e-30) + 1e-30);
}
static double tone(const float *x, long a, double f, int cycles)    /* the amplitude of one frequency over whole cycles of it */
{
    const long n = (long)(cycles * FD_SR / f + 0.5);
    double re = 0, im = 0;
    long i;
    for (i = 0; i < n; i++)
        re += x[a + i] * cos(2 * M_PI * f * i / FD_SR), im -= x[a + i] * sin(2 * M_PI * f * i / FD_SR);
    return 2 * sqrt(re * re + im * im) / (double)n;
}
static double pw(const float *x, long a, long n)          /* power */
{
    double s = 0;
    long i;
    for (i = a; i < a + n; i++)
        s += (double)x[i] * x[i];
    return s / (double)n;
}
static double db(double p) { return 10 * log10(p + 1e-30); }
/* two states the same in all but the chorus, played side by side: what the chorus adds is the one less the other */
static void pair(void *on, void *off, int mode, double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    for (ng = 0, i = 0; i < blocks && ng + 128 <= NG; i++) {
        V[JU_CHORUS] = (float)mode, run(on, 1);
        memcpy(GL + ng, L, 128 * sizeof(float)), memcpy(GR + ng, R, 128 * sizeof(float));
        V[JU_CHORUS] = JU_CH_OFF, run(off, 1);
        memcpy(HL + ng, L, 128 * sizeof(float)), memcpy(HR + ng, R, 128 * sizeof(float));
        ng += 128;
    }
    V[JU_CHORUS] = (float)mode;
}
/* a line's delay through time, by the phase of a low tone (110 Hz) in what the chorus adds against the tone itself:
 * its rate (by crossings), its depth and centre in ms, and how far from a sine it is (its third harmonic, dB) */
static double DL[NG / 64];
static void sweep(const float *wet, const float *dry, long a, long n, double *rate, double *depth, double *mid, double *third)
{
    const double f = 110.0, w = 2 * M_PI * f / FD_SR;
    const long win = (long)(2 * FD_SR / f + 0.5);
    long i, j, nd = 0, first = -1, last = -1, ncross = 0;
    double mx = -1e9, mn = 1e9, m = 0, r3 = 0, i3 = 0, r1 = 0, i1 = 0;
    for (i = a; i + win < a + n; i += 64, nd++) {
        double wr = 0, wi = 0, dr = 0, di = 0, ph;
        for (j = 0; j < win; j++) {
            const double c = cos(w * (double)(i + j)), s = sin(w * (double)(i + j));
            wr += wet[i + j] * c, wi -= wet[i + j] * s, dr += dry[i + j] * c, di -= dry[i + j] * s;
        }
        ph = atan2(di * wr - dr * wi, dr * wr + di * wi);   /* how far the added lags the tone */
        ph = ph < 0 ? ph + 2 * M_PI : ph;
        DL[nd] = ph / w / FD_SR * 1000;
        mx = DL[nd] > mx ? DL[nd] : mx, mn = DL[nd] < mn ? DL[nd] : mn, m += DL[nd];
    }
    m /= (double)(nd ? nd : 1);
    for (i = 1; i < nd; i++)
        if (DL[i - 1] < m && DL[i] >= m)
            last = i, first = first < 0 ? i : first, ncross++;
    *rate = ncross > 1 ? (double)(ncross - 1) * FD_SR / 64.0 / (double)(last - first) : 0;
    *depth = (mx - mn) / 2, *mid = (mx + mn) / 2;
    for (i = first; i < last; i++) {                    /* over whole cycles: the first harmonic and the third */
        const double t = 2 * M_PI * (double)(i - first) / (double)(last - first) * (double)(ncross - 1);
        r1 += DL[i] * cos(t), i1 += DL[i] * sin(t), r3 += DL[i] * cos(3 * t), i3 += DL[i] * sin(3 * t);
    }
    *third = 10 * log10((r3 * r3 + i3 * i3) / (r1 * r1 + i1 * i1 + 1e-30) + 1e-30);
}
/* the hiss alone: two states the same but for HISS, played side by side (the hiss is what one has more) */
static void hissrun(int mode, float hiss, int key, double seconds)
{
    void *a = fresh(), *b = fresh();
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    base(), V[JU_CHORUS] = (float)mode;
    if (key >= 0)
        on(a, key), on(b, key);
    for (ng = 0, i = 0; i < blocks && ng + 128 <= NG; i++) {
        V[JU_HISS] = 0, run(a, 1);
        memcpy(HL + ng, L, 128 * sizeof(float)), memcpy(HR + ng, R, 128 * sizeof(float));
        V[JU_HISS] = hiss, run(b, 1);
        for (int k = 0; k < 128; k++)
            GL[ng + k] = L[k] - HL[ng + k], GR[ng + k] = R[k] - HR[ng + k];
        ng += 128;
    }
    free(a), free(b);
}
/* the hiss's power folded onto its chorus's cycle (sixteen parts): how much it swells, and where on the cycle each side
 * is loudest */
static void swell(const float *x, long a, long n, double rate, double *sw, int *at)
{
    double p[16] = { 0 }, c[16] = { 0 }, mx = 0, mn = 1e30;
    long i;
    int k;
    for (i = a; i < a + n; i++) {
        const double ph = fmod((double)i * rate / FD_SR, 1.0);
        k = (int)(ph * 16) & 15;
        p[k] += (double)x[i] * x[i], c[k]++;
    }
    for (k = 0; k < 16; k++) {
        p[k] /= c[k] ? c[k] : 1;
        if (p[k] > mx)
            mx = p[k], *at = k;
        mn = p[k] < mn ? p[k] : mn;
    }
    *sw = 10 * log10(mx / (mn + 1e-30));
}

int main(void)
{
    char d[600];
    const fd_devtype *ty;
    int i, k;
    w_new();
    w_master(0.8f);

    {   /* the device: thirty-one values (FILTER STEPS the last, 9.11), each on a page once, labels a Move row can hold; twelve presets at least */
        int seen[JU_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_JUNE);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < JU_NP; i++)
                once &= seen[i] == 1, lab &= strlen(ty->dev->par[i].label) <= 10 && ty->dev->par[i].id == i;
        }
        snprintf(d, sizeof d, "%d values, %d on pages, %d presets", ty ? ty->dev->npar : 0, n, m_preset_n(EN_JUNE));
        ok("JUNE is a device of thirty-one values, each on a page once, with twelve presets or more", ty && ty->dev->npar == JU_NP && JU_NP == 31 && once && lab && n == JU_NP && m_preset_n(EN_JUNE) >= 12
           && r_type_engine(EN_JUNE) == ty && !strcmp(FD_ENGINE_NAME[EN_JUNE], "JUNE"), d);
    }
    {   /* words: PORTA's bottom is OFF, LEVEL in decibels, the chorus's steps */
        char num[16], unit[16], sp[64], sp2[64], n2[16], n3[16], sp3[64];
        par_text(par(JU_PORTA), 0, num, unit, sp);
        par_text(par(JU_LEVEL), 0.75f, n2, unit, sp2);
        par_text(par(JU_CHORUS), 3, n3, unit, sp3);
        snprintf(d, sizeof d, "\"%s\" / \"%s\"; \"%s\" / \"%s\"; \"%s\"", num, sp, n2, sp2, n3);
        ok("PORTA at its bottom is OFF, said \"off\"; LEVEL in decibels; CHORUS's fourth step is I+II", !strcmp(num, "OFF") && !strcmp(sp, "Portamento: off") && !strcmp(n2, "+6") && !strcmp(n3, "I+II"), d);
    }

    plain();
    hush();
    {   /* the pitch: middle C at 8', an octave down at 16' and up at 4'; the sub an octave under */
        double f8, f16, f4, fs;
        note(60, 100), rec(0.4), f8 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(JU_RANGE, 0), nout = 0, note(60, 100), rec(0.4), f16 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(JU_RANGE, 2), nout = 0, note(60, 100), rec(0.4), f4 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(JU_RANGE, 1), set(JU_SAW, 0), set(JU_SUB, 100);
        nout = 0, note(60, 100), rec(0.4), fs = hz(0.1, 0.4), note(60, 0), rec(0.2);
        snprintf(d, sizeof d, "8' %.1f, 16' %.1f, 4' %.1f, the sub alone %.1f Hz", f8, f16, f4, fs);
        ok("RANGE: middle C at 8', an octave down at 16', up at 4'; SUB an octave under", fabs(f8 - c4(0)) < 1.5 && fabs(f16 - c4(-12)) < 1 && fabs(f4 - c4(12)) < 3 && fabs(fs - c4(-12)) < 1, d);
    }
    plain();
    hush();
    {   /* the pitch wheel bends by BEND; the mod wheel and pressure bring vibrato by MOD LFO */
        double up, still[2], wob[2], pr[2];
        set(JU_BEND, 7);
        K(FC_EXPR, 1, -1, -1, XS_BEND, 0, 0, 1.0f);
        note(60, 100), rec(0.4), up = hz(0.1, 0.4), note(60, 0);
        hush();
        set(JU_MODLFO, 100), set(JU_LRATE, 2);
        note(60, 100), rec(1.0), still[0] = hz(0.25, 0.5), still[1] = hz(0.5, 0.75);
        K(FC_EXPR, 1, -1, -1, XS_WHEEL, 0, 0, 1.0f), rec(1.0), wob[0] = hz(1.0, 1.25), wob[1] = hz(1.25, 1.5);
        K(FC_EXPR, 1, -1, -1, XS_WHEEL, 0, 0, 0), K(FC_EXPR, 1, -1, -1, XS_PRESS, 0, 0, 1.0f), rec(1.0), pr[0] = hz(2.0, 2.25), pr[1] = hz(2.25, 2.5);
        note(60, 0);
        snprintf(d, sizeof d, "bent up, BEND 7: %.1f Hz (%.1f); still %.1f / %.1f; the mod wheel %.1f / %.1f; pressure %.1f / %.1f", up, c4(7), still[0], still[1], wob[0], wob[1], pr[0], pr[1]);
        ok("the pitch wheel bends by BEND; the mod wheel and pressure each bring the LFO onto the pitch", fabs(up - c4(7)) < 2.5 && fabs(still[0] - still[1]) < 1.5
           && fabs(wob[0] - wob[1]) > 20 && fabs(pr[0] - pr[1]) > 20, d);
    }
    plain();
    hush();
    {   /* LFO DELAY: the vibrato comes in after it, and again only from a key struck with none held */
        double early[2], late[2];
        set(JU_DLFO, 40), set(JU_LRATE, 2), set(JU_LDELAY, 2000);
        note(60, 100), rec(3.0), early[0] = hz(0, 0.25), early[1] = hz(0.25, 0.5), late[0] = hz(2.5, 2.75), late[1] = hz(2.75, 3.0);
        note(60, 0);
        snprintf(d, sizeof d, "first half second %.1f / %.1f; after three seconds %.1f / %.1f", early[0], early[1], late[0], late[1]);
        ok("LFO DELAY: no vibrato at first, vibrato once the delay has passed", fabs(early[0] - early[1]) < 3 && fabs(late[0] - late[1]) > 10, d);
    }
    plain();
    hush();
    {   /* the filter: FREQ darkens; at the top of RES it sings by itself, in tune with KEY at 100 % */
        double open, shut, s60, s72, sing;
        note(48, 100), rec(0.3), open = rms(0.1, 0.3), note(48, 0), rec(0.2);
        set(JU_FREQ, 150), nout = 0, note(48, 100), rec(0.3), shut = rms(0.1, 0.3), note(48, 0), rec(0.2);
        set(JU_SAW, 0), set(JU_RES, 100), set(JU_KEY, 100), set(JU_FREQ, 262), set(JU_VCABY, 1);
        hush();
        note(60, 100), rec(1.0), s60 = hz(0.5, 1.0), sing = rms(0.5, 1.0), note(60, 0), rec(0.2);
        nout = 0, note(72, 100), rec(1.0), s72 = hz(0.5, 1.0), note(72, 0), rec(0.2);
        snprintf(d, sizeof d, "open %.3f, FREQ 150 Hz %.3f; no waves, RES at its top: %.4f, at %.1f Hz, an octave up %.1f Hz", open, shut, sing, s60, s72);
        ok("FREQ darkens; at the top of RES the filter sings alone, and follows the key", shut < open * 0.6 && sing > 0.01 && s60 > 100 && fabs(s72 / s60 - 2) < 0.12, d);
    }
    plain();
    hush();
    {   /* the envelope: a slow ATTACK; VCA BY GATE stops at once where the RELEASE is long */
        double a0, a1, tailenv, tailgate;
        set(JU_A, 800);
        note(60, 100), rec(1.0), a0 = rms(0, 0.05), a1 = rms(0.8, 1.0), note(60, 0), rec(0.2);
        set(JU_A, 1.5f), set(JU_R, 3000);
        nout = 0, note(60, 100), rec(0.3), note(60, 0), rec(0.3), tailenv = rms(0.45, 0.6);
        hush();
        set(JU_VCABY, 1);
        note(60, 100), rec(0.3), note(60, 0), rec(0.3), tailgate = rms(0.45, 0.6);
        snprintf(d, sizeof d, "ATTACK 800 ms: %.4f then %.3f; RELEASE 3 s, after the key %.3f; by GATE %.5f", a0, a1, tailenv, tailgate);
        ok("ATTACK rises; RELEASE rings on; VCA BY GATE ends with the key", a0 < a1 * 0.2 && tailenv > 0.01 && tailgate < 1e-4, d);      /* (0.01: JUNE's level is 6 dB under what it was, JU_OUT) */
    }
    plain();
    hush();
    {   /* the chorus: OFF the same both sides; I, II and I+II differ; with HISS at 0, nothing once nothing sounds (the hiss
         * itself goes on while the chorus is on, notes or none, as the machine's: 7.6 item 8, below) */
        double same = 0, diff[4] = { 0 }, after;
        long j;
        note(57, 100), rec(0.5);
        for (j = 0; j < nout; j++)
            same += fabs(OUT[j] - OUTR[j]);
        note(57, 0);
        for (k = 1; k <= 3; k++) {
            hush(), set(JU_CHORUS, (float)k);
            note(57, 100), rec(0.5);
            for (j = 0; j < nout; j++)
                diff[k] += fabs(OUT[j] - OUTR[j]);
            diff[k] /= (double)nout;
            note(57, 0);
        }
        set(JU_HISS, 0), rec(1.5), after = rms(1.8, 2.0);
        snprintf(d, sizeof d, "OFF: %.6f between the sides; I %.4f, II %.4f, I+II %.4f; a second after the release with HISS at 0: %.6f", same, diff[1], diff[2], diff[3], after);
        ok("CHORUS: OFF is one sound both sides; I, II and I+II make the sides differ; it is quiet once nothing sounds", same < 1e-6 && diff[1] > 0.005 && diff[2] > 0.005 && diff[3] > 0.002 && after < 1e-5, d);
    }
    plain();
    hush();
    {   /* HPF: 3 cuts a low note, 0 lifts it */
        double h0, h1, h3;
        set(JU_RANGE, 0);
        note(36, 100), rec(0.4), h1 = rms(0.1, 0.4), note(36, 0);
        hush(), set(JU_HPF, 3), note(36, 100), rec(0.4), h3 = rms(0.1, 0.4), note(36, 0);
        hush(), set(JU_HPF, 0), note(36, 100), rec(0.4), h0 = rms(0.1, 0.4), note(36, 0);
        snprintf(d, sizeof d, "a low C: HPF 1 %.3f, 3 %.3f, 0 %.3f", h1, h3, h0);
        ok("HPF: 3 cuts the bass, 0 lifts it", h3 < h1 * 0.7 && h0 > h1 * 1.1, d);
    }
    plain();
    hush();
    {   /* PORTA: OFF jumps; on, the second key slides from the first */
        double jump, mid, end;
        note(60, 100), rec(0.3), note(60, 0), nout = 0, note(72, 100), rec(0.6), jump = hz(0.02, 0.1), note(72, 0);
        hush();
        set(JU_PORTA, 400), set(JU_ASSIGN, JU_POLY2);
        note(60, 100), rec(0.3), note(60, 0), nout = 0, note(72, 100), rec(1.2), mid = hz(0.05, 0.12), end = hz(0.9, 1.2), note(72, 0);
        snprintf(d, sizeof d, "OFF: %.1f Hz at once; PORTA 400 ms: %.1f early, %.1f in the end", jump, mid, end);
        ok("PORTA: OFF goes straight to the key; on, the note slides there", fabs(jump - c4(12)) < 4 && mid < c4(12) - 40 && mid > c4(0) && fabs(end - c4(12)) < 4, d);
    }
    {   /* the six voices, on the instrument's own calls */
        void *st = calloc(1, E_JUNE.state_size);
        int seven, uni, back, p2;
        ju_preset(0, V);
        V[JU_CHORUS] = 0;
        ju_bind(st, 1);
        for (i = 0; i < 7; i++)
            on(st, 60 + i);
        seven = run(st, 4);
        for (i = 0; i < 7; i++)
            off(st, 60 + i);
        run(st, 400);
        V[JU_ASSIGN] = JU_UNISON;
        on(st, 60), uni = run(st, 4);
        on(st, 67), run(st, 4);
        off(st, 67), back = run(st, 4);
        off(st, 60), run(st, 400);
        V[JU_ASSIGN] = JU_POLY2, V[JU_R] = 1;  /* a long release: POLY 2 cuts it at the next key */
        on(st, 60), run(st, 4), off(st, 60), run(st, 20);
        on(st, 64), run(st, 400);
        p2 = run(st, 1);
        snprintf(d, sizeof d, "seven keys held: %d voices; UNISON on one key: %d, back to the key still held: %d; POLY 2, a long release and a new key: %d sounding",
                 seven, uni, back, p2);
        ok("six voices at most; UNISON puts all six on the last key and goes back to one still held; POLY 2 cuts a release short", seven == 6 && uni == 6 && back == 6 && p2 == 1, d);
        {   /* POLY 1 keeps a whole release */
            int p1;
            V[JU_R] = 0.3f, off(st, 64), run(st, 400);
            V[JU_ASSIGN] = JU_POLY1, V[JU_R] = 1;
            on(st, 60), run(st, 4), off(st, 60), run(st, 20), on(st, 64), run(st, 100);
            p1 = run(st, 1);
            snprintf(d, sizeof d, "POLY 1, a long release and a new key: %d sounding; the newest's envelope %.2f", p1, peekv(st, 1));
            ok("POLY 1: a new key leaves the release before it sounding", p1 == 2, d);
        }
        {   /* 7.6 item 4: all six held, a seventh key is not sounded and takes nothing from under a finger; in POLY 1 a key
             * struck again takes the voice that last played it, while that voice still sounds its release */
            void *b2 = calloc(1, E_JUNE.state_size);
            static float la[128];
            float diff = 0;
            int j, again;
            off(st, 64), run(st, 400);
            V[JU_ASSIGN] = JU_POLY1, V[JU_R] = 0.3f;
            for (j = 0; j < 6; j++)
                on(st, 60 + j), run(st, 2);
            memcpy(b2, st, E_JUNE.state_size);
            on(st, 72);
            for (j = 0; j < 40; j++) {
                int q;
                run(st, 1), memcpy(la, L, sizeof la), run(b2, 1);
                for (q = 0; q < 128; q++)
                    diff = fabsf(la[q] - L[q]) > diff ? fabsf(la[q] - L[q]) : diff;
            }
            for (j = 0; j < 6; j++)
                off(st, 60 + j);
            run(st, 600);
            V[JU_R] = 1;                                /* a long release: both still sounding when 60 comes again */
            on(st, 60), run(st, 4), off(st, 60), run(st, 4), on(st, 62), run(st, 4), off(st, 62), run(st, 4), on(st, 60), run(st, 4);
            again = run(st, 1);
            snprintf(d, sizeof d, "six held and a seventh: the sound moved by %.6f; 60, 62, then 60 again in their releases: %d sounding", diff, again);
            ok("all six held, a seventh key is not sounded; POLY 1 gives a key struck again the voice that last played it (7.6 item 4)", diff == 0 && again == 2, d);
            off(st, 60), V[JU_R] = 0.3f, run(st, 600);
            free(b2);
        }
        {   /* 7.6 item 3: a glide moves the pitch every frame, not in steps of a few. A saw's slope is its pitch: in steps,
             * the slope's changes gather on one frame in sixteen; moved every frame, they are spread over all of them */
            float r[16] = { 0 }, mx = 0, mean = 0, prev2 = 0, prev1 = 0;
            int j, q, n = 0, quiet = 0;
            off(st, 60), run(st, 600);
            V[JU_ASSIGN] = JU_POLY2, V[JU_PORTA] = 0.4f, V[JU_PULSE] = 0, V[JU_SAW] = 1, V[JU_SUB] = 0, V[JU_NOISE] = 0, V[JU_RES] = 0, V[JU_FREQ] = 1, V[JU_S] = 1, V[JU_HPF] = 1, V[JU_KEY] = 0;
            on(st, 36), run(st, 40), off(st, 36), on(st, 60);
            for (j = 0; j < 20; j++) {
                run(st, 1);
                for (q = 0; q < 128; q++, n++) {
                    const float d2 = fabsf(L[q] - 2 * prev1 + prev2);
                    quiet = d2 > 0.002f ? 0 : quiet + 1;
                    if (n >= 2 && quiet > 24)           /* (not the saw's own fall, nor the filter's ring after it) */
                        r[n & 15] += d2;
                    prev2 = prev1, prev1 = L[q];
                }
            }
            for (j = 0; j < 16; j++)
                mean += r[j] / 16, mx = r[j] > mx ? r[j] : mx;
            snprintf(d, sizeof d, "the slope's changes on the busiest of sixteen frames: %.2f times their average", mean > 0 ? mx / mean : 0);
            ok("a glide moves the pitch every frame, not in steps (7.6 item 3)", mean > 0 && mx < mean * 1.5f, d);
            off(st, 60), run(st, 600);
            ju_preset(0, V), V[JU_CHORUS] = 0;
        }
        {   /* SUSTAIN 0 held: the envelope falls to nothing and stays there, never on numbers so small they cost
             * the processor many times what they are worth (review D9) */
            float e;
            int sub;
            off(st, 64), run(st, 400);
            V[JU_ASSIGN] = JU_POLY1, V[JU_S] = 0, V[JU_D] = 0.7235f;   /* DECAY 1 s */
            on(st, 60), run(st, (int)(30.0 * FD_SR / 128));
            e = peekv(st, 1), sub = e != 0 && fabsf(e) < 1.17549435e-38f;
            snprintf(d, sizeof d, "SUSTAIN 0, DECAY 1 s, a key held 30 s: the envelope %g", (double)e);
            ok("SUSTAIN 0 held leaves the envelope at nothing, not on a subnormal", !sub && e < 1e-6f, d);
            off(st, 60), run(st, 400);
        }
        free(st);
    }
    {   /* every preset sounds, a chord of three, held and let go: no wrong number, nothing too loud, silent after (but for
         * the chorus's hiss, which goes on: HISS is put to 0 to hear the rest fall away) */
        char bad[200] = "";
        int good = 0;
        for (i = 0; i < m_preset_n(EN_JUNE); i++) {
            double held, pk, tail;
            w_engine(1, EN_JUNE, i);
            set(JU_HISS, 0);
            hush();
            note(48, 100), note(55, 100), note(64, 100), rec(1.2);
            held = rms(0, 0.25) > rms(0.2, 1.2) ? rms(0, 0.25) : rms(0.2, 1.2);
            note(48, 0), note(55, 0), note(64, 0), rec(6.5);
            pk = peak(), tail = rms(7.4, 7.7);
            if (held > 0.01 && pk < 1.0 && tail < 1e-4 && !bad_number())      /* (sounds: -40 dB; the master gives no gain since 7.5) */
                good++;
            else if (strlen(bad) < 150)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s(%.3f %.2f %.5f)", m_preset_name(EN_JUNE, i), held, pk, tail);
        }
        snprintf(d, sizeof d, "%d of %d good%s", good, m_preset_n(EN_JUNE), bad);
        ok("every preset sounds a chord, stays under full scale and falls silent", good == m_preset_n(EN_JUNE), d);
    }
    plain();
    hush();
    {   /* a step's lock on FREQ is heard on its note */
        double a, b;
        set(JU_FREQ, 8000);
        w_bpm(120);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48);
        w_lock(1, 0, 4, JU_FREQ, 0.15f);
        hush();
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.05, 0.1), b = rms(0.55, 0.6);
        snprintf(d, sizeof d, "step 1 %.3f, step 5 with FREQ locked low: %.3f", a, b);
        ok("a step's lock on FREQ is heard on its note", a > 0.02 && b < a * 0.6, d);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48);
    }
    {   /* a lock on a value all six share (LEVEL) is heard on its step too, as the newest note's */
        double a, b;
        plain();
        set(JU_FREQ, 8000);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 6, 48);  /* (step 5 still has the lock on FREQ) */
        w_lock(1, 0, 6, JU_LEVEL, 0.0f);
        hush();
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.05, 0.1), b = rms(0.8, 0.85);
        snprintf(d, sizeof d, "step 1 %.3f, step 7 with LEVEL locked to -12 dB: %.3f", a, b);
        ok("a step's lock on LEVEL, which the six share, is heard on its note", a > 0.02 && b < a * 0.4 && b > a * 0.1, d);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 6, 48);
    }
    {   /* a mapping on the last values (past SUB's 27): velocity on VEL is heard */
        double soft[2], loud[2];
        int r, k;
        for (k = 0; k < 2; k++) {
            plain();
            set(JU_VEL, 100);
            r = k ? K(FC_MAP, 1, -1, -1, JU_VEL, ML_EXP + 16 * XS_VEL, (int)P.t[1].id_src, -1.0f) : 0;
            (void)r;
            hush();
            note(60, 20), rec(0.3), note(60, 0), rec(0.3);
            note(60, 127), rec(0.3), note(60, 0), rec(0.3);
            soft[k] = rms(0.1, 0.25), loud[k] = rms(0.7, 0.85);
        }
        snprintf(d, sizeof d, "soft / loud, VEL 100%%: %.3f / %.3f; with velocity taking VEL away: %.3f / %.3f", soft[0], loud[0], soft[1], loud[1]);
        ok("velocity mapped onto VEL (JUNE's thirtieth value) is heard", soft[0] < loud[0] * 0.2 && soft[1] > loud[1] * 0.24, d);
    }
    {   /* ASSIGN turned while a key is held, then back to UNISON: nothing is left sounding */
        void *st = calloc(1, E_JUNE.state_size);
        int left;
        ju_preset(0, V);
        V[JU_CHORUS] = 0, V[JU_R] = 0.2f;
        V[JU_ASSIGN] = JU_UNISON, on(st, 60), run(st, 4);
        V[JU_ASSIGN] = JU_POLY1, off(st, 60), run(st, 400);
        V[JU_ASSIGN] = JU_UNISON, on(st, 62), run(st, 4), off(st, 62), run(st, 400);
        left = run(st, 1);
        snprintf(d, sizeof d, "UNISON, a key held, ASSIGN to POLY 1 and the key let go, back to UNISON and another key played: %d left sounding", left);
        ok("turning ASSIGN while keys are held leaves no note stuck", left == 0, d);
        free(st);
    }
    {   /* a slide with PORTA off still bends, briefly, as SUB's does */
        void *st = calloc(1, E_JUNE.state_size);
        const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0, 0 };
        const fd_noteon q = { 84, 100, 1, 0, 0, 0 };
        double mid, end;
        int i, k;
        ju_preset(0, V);
        V[JU_CHORUS] = 0, V[JU_PORTA] = 0, V[JU_FREQ] = 1, V[JU_S] = 1, V[JU_PULSE] = 0, V[JU_SAW] = 1, V[JU_DLFO] = 0;
        on(st, 72), run(st, 40);
        E_JUNE.note_on(st, &x, &q);
        nout = 0;
        for (i = 0; i < 60; i++) {
            run(st, 1);
            for (k = 0; k < 128; k++)
                OUT[nout++] = L[k];
        }
        mid = hz(0.002, 0.012), end = hz(0.12, 0.16);
        snprintf(d, sizeof d, "slid from 72 to 84 with PORTA off: %.0f Hz in its first 10 ms, %.0f Hz after (%.0f)", mid, end, c4(24));
        ok("a slide bends even with PORTA off", mid < c4(24) * 0.92 && mid > c4(12) * 1.03 && fabs(end - c4(24)) < c4(24) * 0.01, d);
        free(st);
        nout = 0;
    }
    {   /* WHISTLE, the filter singing alone, is in tune */
        double f;
        for (i = 0; i < m_preset_n(EN_JUNE) && strcmp(m_preset_name(EN_JUNE, i), "WHISTLE"); i++)
            ;
        w_engine(1, EN_JUNE, i);
        hush();
        note(60, 100), rec(1.0), note(60, 0);
        f = hz(0.5, 0.95);
        snprintf(d, sizeof d, "WHISTLE on C4: %.1f Hz (%.1f), %.0f cents", f, c4(0), 1200 * log2(f / c4(0)));
        ok("WHISTLE plays in tune", fabs(1200 * log2(f / c4(0))) < 15, d);
        hush();
    }
    {   /* the project file: the device, all its values, and nothing lost when it is read again */
        char *txt, *copy;
        float keep[JU_NP];
        int same = 1;
        w_engine(1, EN_JUNE, 3);
        set(JU_RES, 37), set(JU_ASSIGN, JU_POLY2), set(JU_PORTA, 0);
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].synth, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        for (i = 0; i < JU_NP; i++)
            same &= fabsf(P.t[1].synth[i] - keep[i]) < 1e-4f;
        snprintf(d, sizeof d, "the file names it: %s; read again: engine %d, ASSIGN %d", copy && strstr(copy, "\"type\":29") ? "yes" : "no", P.t[1].engine, (int)P.t[1].synth[JU_ASSIGN]);
        ok("a project keeps JUNE and its thirty values", copy && strstr(copy, "\"type\":29") && P.t[1].engine == EN_JUNE && same, d);
        free(copy);
    }
    {   /* nothing steady comes out: no offset under the sound, as a capacitor keeps from a real one's output (review A6) */
        int i, pi, ok2 = 1;
        char bad[200] = "";
        for (pi = 0; pi < m_preset_n(EN_JUNE); pi++) {
            const char *nm = m_preset_name(EN_JUNE, pi);
            double m, r;
            if (strcmp(nm, "INIT") && strcmp(nm, "PWM STRINGS"))
                continue;
            w_engine(1, EN_JUNE, pi), hush();
            for (i = 48; i <= 60; i += 4)
                note(i, 100);
            rec(2.0);
            for (i = 48; i <= 60; i += 4)
                note(i, 0);
            m = meanof(0.8, 2.0), r = rms(0.8, 2.0);
            if (!(fabs(m) < 0.02 * r && r > 0.01))
                ok2 = 0;
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s mean %+.4f of rms %.4f;", nm, m, r);
        }
        ok("a held chord has no offset under it (INIT, PWM STRINGS)", ok2, bad);
        hush();
    }
    {   /* LFO DELAY holds the LFO back from the pulse's width too, as from the pitch and the filter (review D7) */
        long j, a, z, up;
        double lo = 1, hi = 0, f;
        plain(), set(JU_SAW, 0), set(JU_PULSE, 1), set(JU_PWMBY, JU_BY_LFO), set(JU_PWM, 100), set(JU_LDELAY, 3000), set(JU_LRATE, 8), set(JU_A, 1.5f), hush();
        note(48, 100), rec(1.0), note(48, 0);
        for (j = 0; j < 16; j++) {
            a = (long)((0.1 + j * 0.05) * FD_SR), z = a + (long)(0.05 * FD_SR), up = 0;
            for (long k = a; k < z; k++)
                up += OUT[k] > 0;
            f = (double)up / (double)(z - a), lo = f < lo ? f : lo, hi = f > hi ? f : hi;
        }
        set(JU_PWMBY, JU_BY_MAN), set(JU_PWM, 0), set(JU_LDELAY, 0), hush();
        snprintf(d, sizeof d, "PWM by the LFO at 100 %%, DELAY 3 s: the pulse's duty from 0.1 to 0.9 s stays between %.2f and %.2f", lo, hi);
        ok("LFO DELAY holds the LFO back from the pulse's width", hi - lo < 0.05, d);
    }
    {   /* a new JUNE is its INIT preset (review D8: DECAY, RELEASE and FREQ were not) */
        float P0[FD_NINSTV];
        int bad = -1;
        memset(P0, 0, sizeof P0), ju_preset(0, P0);
        for (i = 0; i < JU_NP; i++)
            if (fabsf(par(i)->def - P0[i]) > 0.002f && bad < 0)
                bad = i;
        snprintf(d, sizeof d, "the first value that differs: %s", bad < 0 ? "none" : par(bad)->name);
        ok("a new JUNE sounds as its INIT preset", bad < 0, d);
    }
    {   /* a time a hair under a second is "1.00 S", not "1000 MS" cut on the page (review H) */
        char num[16], unit[16], sp[64];
        par_text(par(JU_D), logf(999.7f / JU_A_LO) / logf(JU_DR_HI / JU_A_LO), num, unit, sp);
        snprintf(d, sizeof d, "DECAY at 999.7 ms: \"%s %s\"", num, unit);
        ok("a time that rounds to a second is shown in seconds", !strcmp(num, "1.00") && !strcmp(unit, "S"), d);
    }
    {   /* 7.6 item 5: the filter opens. FREQ at its top leaves the audio band flat (noise alone, 14-18 kHz against 1-5
         * kHz); resonance takes about 2.5 dB of a low note's bass at 50 % and 3.3 dB at full; and the filter runs at twice
         * the rate: singing alone at 12 kHz, what its bending makes above (36 kHz and up) is not folded back under 20 kHz */
        void *st;
        double flat, top, a[3], sing, f12 = 0, pk = 0;
        int j;
        base(), V[JU_SAW] = 0, V[JU_NOISE] = 1;
        st = fresh(), on(st, 60), grab(st, 1.6, GL, GR), free(st);
        psd(GL, (long)(0.3 * FD_SR), ng - (long)(0.3 * FD_SR));
        flat = band(14000, 18000) - band(1000, 5000), top = band(18000, 20000) - band(1000, 5000);
        for (j = 0; j < 3; j++) {
            base(), V[JU_FREQ] = hzv(1000), V[JU_RES] = 0.5f * (float)j;
            st = fresh(), on(st, 36), grab(st, 1.5, GL, GR), free(st);
            a[j] = tone(GL, (long)(0.4 * FD_SR), c4(-24), 64);
        }
        base(), V[JU_SAW] = 0, V[JU_RES] = 1, V[JU_FREQ] = hzv(12000);
        st = fresh(), on(st, 60), grab(st, 2.5, GL, GR), free(st);
        psd(GL, (long)(1.0 * FD_SR), (long)(1.4 * FD_SR));
        for (j = 1; j < SEG / 2; j++)                   /* where it sings */
            if (PS[j] > pk)
                pk = PS[j], f12 = (double)j * FD_SR / SEG;
        sing = aliasing(GL, (long)(1.0 * FD_SR), -1);
        snprintf(d, sizeof d, "FREQ at its top, noise: 14-18 kHz %+.2f dB, 18-20 kHz %+.2f dB against 1-5 kHz; RES 50 %% takes %.2f dB of a low C's bass, 100 %% %.2f dB; singing at %.0f Hz, the rest under 20 kHz %.1f dB",
                 flat, top, 20 * log10(a[0] / a[1]), 20 * log10(a[0] / a[2]), f12, sing);
        ok("the filter opens: flat with FREQ at its top, resonance takes little bass, run at twice the rate (7.6 item 5)",
           fabs(flat) < 1.0 && fabs(20 * log10(a[0] / a[1]) - 2.5) < 0.6 && fabs(20 * log10(a[0] / a[2]) - 3.3) < 0.6 && f12 > 9000 && sing < -60, d);
    }
    {   /* 7.6 item 6: the saw and the pulse band-limited: at the top octaves what is not a harmonic stays far under */
        double s7, s8, p7;
        void *st;
        base();
        st = fresh(), on(st, 96), grab(st, 2.0, GL, GR), free(st), s7 = aliasing(GL, (long)(0.3 * FD_SR), c4(36));
        st = fresh(), on(st, 108), grab(st, 2.0, GL, GR), free(st), s8 = aliasing(GL, (long)(0.3 * FD_SR), c4(48));
        base(), V[JU_SAW] = 0, V[JU_PULSE] = 1, V[JU_PWM] = 0.5f;
        st = fresh(), on(st, 96), grab(st, 2.0, GL, GR), free(st), p7 = aliasing(GL, (long)(0.3 * FD_SR), c4(36));
        snprintf(d, sizeof d, "under 20 kHz, not a harmonic: the saw at C7 %.1f dB, at C8 %.1f dB; the pulse at C7 %.1f dB", s7, s8, p7);
        ok("the saw and the pulse do not fold back at the top octaves (7.6 item 6)", s7 < -70 && s8 < -70 && p7 < -70, d);
    }
    {   /* 7.6 item 7: the chorus. Dry 0.86 and wet 1.26 (noise: the part of a side that goes with the dry, and the rest);
         * the wet path's low-pass (5, 10 and 15 kHz); I+II a sine of 7.85 Hz, 0.236 ms either way of 3.3 ms; a change
         * of mode, or on and off, cross-faded over 5 ms */
        void *a = fresh(), *b = fresh();
        double dry, cov = 0, var = 0, lo, f5, f10, f15, rt, dp, md, th, rtI, dpI, mdI, thI;
        long i, s0 = (long)(0.3 * FD_SR);
        static float W[NG];
        base(), V[JU_SAW] = 0, V[JU_NOISE] = 1, V[JU_HISS] = 0;
        on(a, 60), on(b, 60), pair(a, b, JU_CH_BOTH, 2.5);
        for (i = s0; i < ng; i++)
            cov += (double)GL[i] * HL[i], var += (double)HL[i] * HL[i];
        dry = cov / var;
        for (i = 0; i < ng; i++)
            W[i] = GL[i] - (float)dry * HL[i];
        psd(HL, s0, ng - s0);
        {
            double d0[4];
            d0[0] = band(200, 3000), d0[1] = band(4500, 5500), d0[2] = band(9500, 10500), d0[3] = band(14500, 15500);
            psd(W, s0, ng - s0);
            lo = band(200, 3000) - d0[0], f5 = band(4500, 5500) - d0[1] - lo, f10 = band(9500, 10500) - d0[2] - lo, f15 = band(14500, 15500) - d0[3] - lo;
        }
        free(a), free(b);
        base(), V[JU_FREQ] = hzv(160), V[JU_HISS] = 0;     /* a low tone, 110 Hz, near a sine */
        a = fresh(), b = fresh(), on(a, 45), on(b, 45), pair(a, b, JU_CH_BOTH, 2.5);
        for (i = 0; i < ng; i++)
            W[i] = GL[i] - (float)dry * HL[i];
        sweep(W, HL, s0, ng - s0, &rt, &dp, &md, &th);
        free(a), free(b);
        a = fresh(), b = fresh(), on(a, 45), on(b, 45), pair(a, b, JU_CH_I, 4.5);
        for (i = 0; i < ng; i++)
            W[i] = GL[i] - (float)dry * HL[i];
        sweep(W, HL, s0, ng - s0, &rtI, &dpI, &mdI, &thI);
        free(a), free(b);
        snprintf(d, sizeof d, "dry %.3f, wet %.3f; the wet's low-pass %+.1f dB at 5 kHz, %+.1f at 10, %+.1f at 15; I+II %.2f Hz, %.3f ms either way of %.2f, third harmonic %.0f dB; I %.3f Hz, %.2f ms of %.2f, third %.0f dB",
                 dry, pow(10, lo / 20), f5, f10, f15, rt, dp, md, th, rtI, dpI, mdI, thI);
        ok("the chorus: dry 0.86, wet 1.26, a low-pass near 9.7 kHz each side of the line, I+II a 7.85 Hz sine (7.6 item 7)",
           fabs(dry - 0.863) < 0.01 && fabs(pow(10, lo / 20) - 1.257) < 0.03 && fabs(f5 + 0.4) < 0.7 && fabs(f10 + 7) < 1.5 && fabs(f15 + 29) < 3
           && fabs(rt - 7.85) < 0.1 && fabs(dp - 0.236) < 0.03 && fabs(md - 3.3) < 0.15 && th < -30, d);
    }
    {   /* 7.6 item 7: a change of mode or on and off is cross-faded over 5 ms. Off: the two sides come together over 5 ms
         * (not at once); from one mode to another: out to the dry over 5 ms, then in; and nothing jumps */
        void *st = fresh();
        const long s1 = (long)(1.0 * FD_SR) / 128 * 128 + 128, s2 = (long)(1.5 * FD_SR) / 128 * 128 + 128, f5 = (long)(0.005 * FD_SR);   /* (where blocks begin) */
        double own = 0, jump = 0, mid = 0, early = 0, late = 0, dip = 1;
        long i;
        base(), V[JU_FREQ] = hzv(160), V[JU_HISS] = 0, V[JU_CHORUS] = JU_CH_I;
        on(st, 45);
        for (ng = 0; ng + 128 <= (long)(2.0 * FD_SR); ng += 128) {
            V[JU_CHORUS] = ng >= s2 ? JU_CH_OFF : ng >= s1 ? JU_CH_II : JU_CH_I;
            run(st, 1);
            memcpy(GL + ng, L, 128 * sizeof(float)), memcpy(GR + ng, R, 128 * sizeof(float));
        }
        free(st);
        for (i = (long)(0.5 * FD_SR); i < s1; i++)
            own = fabs(GL[i] - GL[i - 1]) > own ? fabs(GL[i] - GL[i - 1]) : own, own = fabs(GR[i] - GR[i - 1]) > own ? fabs(GR[i] - GR[i - 1]) : own;
        for (i = s1; i < s1 + 4 * f5; i++)
            jump = fabs(GL[i] - GL[i - 1]) > jump ? fabs(GL[i] - GL[i - 1]) : jump, jump = fabs(GR[i] - GR[i - 1]) > jump ? fabs(GR[i] - GR[i - 1]) : jump;
        for (i = s2; i < s2 + 4 * f5; i++)
            jump = fabs(GL[i] - GL[i - 1]) > jump ? fabs(GL[i] - GL[i - 1]) : jump, jump = fabs(GR[i] - GR[i - 1]) > jump ? fabs(GR[i] - GR[i - 1]) : jump;
        for (i = s1 + f5 * 8 / 10; i < s1 + f5 * 12 / 10; i++)          /* half way through a change of mode: both sides the dry alone */
            dip = fabs(GL[i] - GR[i]) < dip ? fabs(GL[i] - GR[i]) : dip;
        for (i = s1 - f5; i < s1; i++)
            mid = fabs(GL[i] - GR[i]) > mid ? fabs(GL[i] - GR[i]) : mid;
        for (i = s2 + f5 / 5; i < s2 + f5 / 2; i++)
            early = fabs(GL[i] - GR[i]) > early ? fabs(GL[i] - GR[i]) : early;
        for (i = s2 + f5 * 11 / 10; i < s2 + 4 * f5; i++)
            late = fabs(GL[i] - GR[i]) > late ? fabs(GL[i] - GR[i]) : late;
        snprintf(d, sizeof d, "the most a sample steps: %.4f held, %.4f across the changes; I to II, the sides apart %.4f before, %.5f at 5 ms; off: apart %.4f at 1-2.5 ms, %.6f after 5.5 ms",
                 own, jump, mid, dip, early, late);
        ok("a change of chorus is cross-faded over 5 ms, and nothing jumps (7.6 item 7)", jump < own * 1.5 && dip < mid * 0.05 && early > mid * 0.2 && late < 1e-6, d);
    }
    {   /* 7.6 item 8: HISS as the machine's. Against one full saw, on average over whole cycles: I 46 dB under, II 48,
         * I+II 54; the swish swells I about 12 dB, II about 2 dB less, I+II steady, left and right in turn; the same with
         * no note; each side its own; bright (a shelf from 3 kHz, under the line's low-pass); none with the chorus off;
         * HISS scales it all */
        const double rates[4] = { 0, 0.514, 0.842, 7.85 }, secs[4] = { 0, 8.0, 6.2, 3.0 };
        double under[4] = { 0 }, sw[4] = { 0 }, swr[4] = { 0 }, none = 0, withn = 0, corr, bright, dark, loud, off = 0;
        int atl[4] = { 0 }, atr[4] = { 0 }, m;
        long i, s0 = (long)(0.3 * FD_SR), n;
        /* the note: what goes into the chorus (its level with the chorus off), and the chorus's own gain on top, 0.863 and
         * 1.257 together, +3.7 dB (a saw against itself 3.3 ms later is in no mode's measure) */
        double note;
        hissrun(JU_CH_OFF, 0, 60, 1.5);
        note = (pw(HL, s0, ng - s0) + pw(HR, s0, ng - s0)) / 2 * (0.863 * 0.863 + 1.257 * 1.257);
        for (m = 1; m <= 3; m++) {
            double hiss;
            hissrun(m, 0.2f, 60, secs[m]);
            n = (long)(floor((double)(ng - s0) / FD_SR * rates[m]) / rates[m] * FD_SR);   /* whole cycles */
            hiss = (pw(GL, s0, n) + pw(GR, s0, n)) / 2;
            under[m] = db(note / hiss);
            swell(GL, s0, n, rates[m], &sw[m], &atl[m]), swell(GR, s0, n, rates[m], &swr[m], &atr[m]);
            if (m == 1)
                withn = hiss;
            if (m == 3) {
                double lr = 0, ll = 0, rr = 0;
                for (i = s0; i < ng; i++)
                    lr += (double)GL[i] * GR[i], ll += (double)GL[i] * GL[i], rr += (double)GR[i] * GR[i];
                corr = lr / sqrt(ll * rr + 1e-30);
                psd(GL, s0, ng - s0);
                bright = band(3000, 6000) - band(200, 1000), dark = band(12000, 15000) - band(200, 1000);
                hiss = (pw(GL, s0, ng - s0) + pw(GR, s0, ng - s0)) / 2;
                hissrun(m, 1.0f, 60, 1.5);
                loud = db((pw(GL, s0, ng - s0) + pw(GR, s0, ng - s0)) / 2 / hiss);
            }
        }
        hissrun(JU_CH_I, 0.2f, -1, secs[1]);            /* no note at all */
        n = (long)(floor((double)(ng - s0) / FD_SR * rates[1]) / rates[1] * FD_SR);
        none = (pw(GL, s0, n) + pw(GR, s0, n)) / 2;
        hissrun(JU_CH_OFF, 1.0f, -1, 1.0);
        for (i = 0; i < ng; i++)
            off += fabs(GL[i]) + fabs(GR[i]) + fabs(HL[i]) + fabs(HR[i]);
        snprintf(d, sizeof d, "under one saw: I %.1f dB, II %.1f, I+II %.1f; swell I %.1f/%.1f dB (loudest at %d/%d of 16), II %.1f/%.1f (%d/%d), I+II %.1f/%.1f; with no note %+.2f dB; sides %.3f alike; 3-6 kHz %+.1f dB, 12-15 kHz %+.1f dB against 0.2-1 kHz; HISS 100 %%: %+.1f dB; chorus off %.1g",
                 under[1], under[2], under[3], sw[1], swr[1], atl[1], atr[1], sw[2], swr[2], atl[2], atr[2], sw[3], swr[3], db(none / withn), corr, bright, dark, loud, off);
        ok("HISS as the machine's: I 46 dB under a saw, II 48, I+II 54; the swish swells and turns side to side; with notes or none (7.6 item 8)",
           fabs(under[1] - 46) < 1.5 && fabs(under[2] - 48) < 1.5 && fabs(under[3] - 54) < 1.5 && fabs(sw[1] - 12) < 2 && fabs(swr[1] - 12) < 2
           && fabs(sw[2] - 10.5) < 2 && sw[2] < sw[1] && sw[3] < 1.5 && swr[3] < 1.5 && abs(((atl[1] - atr[1] + 32) % 16) - 8) <= 2
           && fabs(db(none / withn)) < 0.5 && fabs(corr) < 0.05 && bright > 1.5 && bright < 4.5 && dark < -8 && fabs(loud - 14) < 0.5 && off == 0, d);
    }
    {   /* 9.11: a value turned as a hand turns it, a step every 16 ms, is a glide: the largest break turned is no more than
         * twice the largest held still at either end (what its brightness alone makes); with FILTER STEPS on, the cutoff
         * the voice plays stands on 128 places, so a slow sweep is a staircase; HIGH PASS stepped under a held note: no click */
        static const int ids[] = { JU_FREQ, JU_RES, JU_FENV, JU_FLFO, JU_LEVEL, JU_PWM, JU_SUB, JU_NOISE, JU_S, JU_DLFO, JU_KEY };
        double worst = 0;
        char wn[48] = "";
        int a;
        for (a = 0; a < (int)(sizeof ids / sizeof ids[0]); a++) {
            double still = 0, turned = 0;
            int pass;
            for (pass = 0; pass < 3; pass++) {          /* held at 0.2, held at 0.8, turned between them */
                float p1 = 0, p2 = 0, v = 0.2f, dir = 1;
                double mx = 0;
                long n, at = 0;
                w_engine(1, EN_JUNE, 0);
                hush();
                w_set(1, DV_SOUND, ids[a], pass == 1 ? 0.8f : 0.2f);
                note(48, 100), note(55, 100), note(60, 100), note(64, 100);
                nout = 0, rec(0.3);
                for (n = 0; n < (long)(1.2 * FD_SR); n += 128) {
                    const float *o;
                    int k;
                    if (pass == 2 && n >= at) {
                        v += dir * 0.03f;
                        if (v > 0.8f) v = 0.8f, dir = -1;
                        if (v < 0.2f) v = 0.2f, dir = 1;
                        w_set(1, DV_SOUND, ids[a], v), at += 735;
                    }
                    o = w_render(128);
                    for (k = 0; k < 128; k++) {
                        const double b2 = fabs(o[k] - 2 * p1 + p2);
                        if (n + k > 4 && b2 > mx)
                            mx = b2;
                        p2 = p1, p1 = o[k];
                    }
                }
                if (pass < 2) still = mx > still ? mx : still;
                else turned = mx;
                note(48, 0), note(55, 0), note(60, 0), note(64, 0);
            }
            if (turned / still > worst)
                worst = turned / still, snprintf(wn, sizeof wn, "%s", par(ids[a])->name);
        }
        snprintf(d, sizeof d, "four notes held, eleven values each turned 60 steps a second: the most a break grew against the value held still, x%.2f (%s)", worst, wn);
        ok("a value turned as a hand turns it is a glide, not a stair (9.11)", worst < 2, d);
    }
    {   /* FILTER STEPS: the cutoff the voice plays, as the picture reads it, on 128 places while FREQ is swept slowly */
        int on, places[2] = { 0, 0 };
        for (on = 0; on < 2; on++) {
            float was = -1;
            int b;
            w_engine(1, EN_JUNE, 0);
            hush();
            set(JU_FENV, 0), set(JU_FLFO, 0), set(JU_KEY, 0);
            w_set(1, DV_SOUND, JU_FSTEP, (float)on);
            w_set(1, DV_SOUND, JU_FREQ, 0.30f);
            note(60, 100), nout = 0, rec(0.2);
            for (b = 0; b < 400; b++) {                 /* 0.30 to 0.40 over 1.2 s: about thirteen of the 128 places */
                float c;
                w_set(1, DV_SOUND, JU_FREQ, 0.30f + 0.10f * (float)b / 400);
                w_render(128);
                c = d_live(1, JU_FREQ);
                if (fabsf(c - was) > 1e-6f)
                    places[on]++, was = c;
            }
            note(60, 0);
        }
        snprintf(d, sizeof d, "FREQ swept from 0.30 to 0.40 in 400 blocks: the cutoff played took %d different values with FILTER STEPS off, %d with it on", places[0], places[1]);
        ok("FILTER STEPS ON: a slow sweep of the cutoff is a staircase of the 128 places; OFF, a glide (9.11)", places[1] >= 10 && places[1] <= 16 && places[0] > 100, d);
    }
    {   /* HIGH PASS moved a step under a held note: cross-faded, no click (the lead measured 3.2 times the note's largest jump before) */
        double held = 0, moved = 0;
        int pass;
        for (pass = 0; pass < 2; pass++) {
            float p1 = 0;
            double mx = 0;
            long n;
            w_engine(1, EN_JUNE, 0);
            hush();
            note(48, 100), note(60, 100), nout = 0, rec(0.3);
            for (n = 0; n < (long)(1.2 * FD_SR); n += 128) {
                const float *o;
                int k;
                if (pass && (n / 128) % 70 == 0)
                    w_set(1, DV_SOUND, JU_HPF, (float)(((n / 128) / 70) % 4));
                o = w_render(128);
                for (k = 0; k < 128; k++) {
                    const double j = fabs(o[k] - p1);
                    if (n + k > 2 && j > mx)
                        mx = j;
                    p1 = o[k];
                }
            }
            if (pass) moved = mx;
            else held = mx;
            note(48, 0), note(60, 0);
        }
        snprintf(d, sizeof d, "two notes held: the largest jump %.4f untouched, %.4f with HIGH PASS stepped 0, 1, 2, 3 and round again (x%.2f)", held, moved, moved / held);
        ok("HIGH PASS stepped under a held note: no click (9.11)", moved < 1.4 * held, d);
    }
    {   /* INIT answers how hard a key is played, a little; a saved sound keeps its own VELOCITY (docs/reviews/DECISIONS.md) */
        double hard, soft, flat_h, flat_s;
        w_new(), w_master(0.8f);                        /* (a project of its own: what checks before mapped onto VELOCITY goes) */
        w_engine(1, EN_JUNE, 0), set(JU_CHORUS, JU_CH_OFF), hush();      /* (the chorus off: its sweep moves the level more than a key's strength does) */
        note(60, 127), rec(0.6), hard = rms(0.2, 0.5), note(60, 0), hush();
        note(60, 40), rec(0.6), soft = rms(0.2, 0.5), note(60, 0), hush();
        set(JU_VEL, 0), hush();                         /* a sound saved with VELOCITY at 0, as INIT had it */
        note(60, 127), rec(0.6), flat_h = rms(0.2, 0.5), note(60, 0), hush();
        note(60, 40), rec(0.6), flat_s = rms(0.2, 0.5), note(60, 0), hush();
        snprintf(d, sizeof d, "INIT: velocity 127 is %.2f dB over velocity 40 (VEL %.0f%%); at VEL 0, as before, %.2f dB", 20 * log10(hard / soft), 100 * par(JU_VEL)->def, 20 * log10(flat_h / flat_s));
        ok("JUNE's INIT: a hard key a little louder than a soft one (between 1 and 3 dB), and VEL 0 still the same level", hard > soft * pow(10, 1 / 20.0) && hard < soft * pow(10, 3 / 20.0)
           && fabs(20 * log10(flat_h / flat_s)) < 0.05, d);
    }
    {   /* a JUNE saved before: its VELOCITY as it was saved, 0, not the new INIT's */
        size_t n;
        char *txt, *at;
        const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        w_new(), w_engine(1, EN_JUNE, 0), set(JU_VEL, 0);
        txt = st_to_text(&P, &n);
        w_new();
        at = txt ? strstr(txt, "\"type\":29,") : 0;
        if (txt)
            fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        snprintf(d, sizeof d, "VEL read back %.2f; a new JUNE %.2f", P.t[1].synth[JU_VEL], par(JU_VEL)->def);
        ok("a saved JUNE keeps the VELOCITY it was saved with", at && P.t[1].synth[JU_VEL] == 0 && par(JU_VEL)->def > 0.29f, d);
        free(txt);
        w_new(), w_master(0.8f);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
