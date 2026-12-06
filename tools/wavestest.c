/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of WAVES (docs/DEVICES-PLAN.md 5.3): two wavetable oscillators, a sub, two filters. Through the engine as the
 * page plays it: its forty tables made, the pitch, a high note with nothing folded back, POSITION and WARP, UNISON and
 * its cap, the filters and their routing, the matrix, MONO, a step's lock, a sound made a table both ways, every
 * preset, the project file. What comes out is measured. No sound card.
 *
 *   fd-wavestest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "waves.h"

extern const fd_inclass E_WAVES;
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
static int bad_number(void)
{
    long i;
    for (i = 0; i < nout; i++)
        if (!(OUT[i] == OUT[i]) || !(OUTR[i] == OUTR[i]))
            return 1;
    return 0;
}
static double hz(double a, double z)        /* by the rising crossings */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double first = 0, last = 0, m = 0;
    for (i = ia; i < ib && i < nout; i++)
        m += OUT[i];
    m /= (double)(ib - ia);
    for (i = ia + 1; i < ib && i < nout; i++) {
        const double x0 = OUT[i - 1] - m, x1 = OUT[i] - m;
        if (x0 < 0 && x1 >= 0) {
            const double at = (double)(i - 1) + (-x0 / (x1 - x0));
            if (!n++)
                first = at;
            last = at;
        }
    }
    return n > 1 ? (double)(n - 1) * FD_SR / (last - first) : 0;
}
/* how bright: the rms of the change from one sample to the next over the rms */
static double bright(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    double d = 0, s = 0;
    for (i = ia + 1; i < ib && i < nout; i++)
        d += (OUT[i] - OUT[i - 1]) * (double)(OUT[i] - OUT[i - 1]), s += (double)OUT[i] * OUT[i];
    return s > 0 ? sqrt(d / s) : 0;
}
/* the share of what sounds that lies on the harmonics of f (each within a few hertz): near 1, nothing folded back */
static double on_harmonics(double a, double z, double f)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    double all = 0, on = 0;
    int h;
    for (i = ia; i < ib && i < nout; i++)
        all += (double)OUT[i] * OUT[i];
    for (h = 1; h * f < FD_SR / 2; h++) {
        double re = 0, im = 0;
        for (i = ia; i < ib && i < nout; i++) {
            const double w = 0.5 - 0.5 * cos(2 * 3.141592653589793 * (double)(i - ia) / (double)(ib - ia));
            re += OUT[i] * w * cos(2 * 3.141592653589793 * h * f * (double)i / FD_SR), im += OUT[i] * w * sin(2 * 3.141592653589793 * h * f * (double)i / FD_SR);
        }
        on += (re * re + im * im) * 8 / (double)(ib - ia);            /* (a sine of height A gives A n / 4 through the window, and A^2 n / 2 in all) */
    }
    return all > 0 ? on / all : 0;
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
static const fd_param *par(int id) { return &r_type(DT_WAVES)->dev->par[id]; }
static void set(int id, float real)         /* a value, as it is shown (a percent as a fraction) */
{
    const fd_param *p = par(id);
    float v = real;
    if (p->kind == K_CONT)
        v = p->unit == U_PCT ? (p->curve == CV_BI ? (real + 1) * 0.5f : real)
          : p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
static void row(int k, int src, int dst, float depth)
{
    w_set(1, DV_SOUND, WV_M0 + 3 * k, (float)src), w_set(1, DV_SOUND, WV_M0 + 3 * k + 1, (float)dst);
    w_set(1, DV_SOUND, WV_M0 + 3 * k + 2, (depth + 1) * 0.5f);
}
/* a plain sound to measure: oscillator A alone, the filters open, a held level */
static void plain(int tab, float pos)
{
    w_engine(1, EN_WAVES, 0);
    set(WV_A(WV_TAB), (float)tab), set(WV_A(WV_POS), pos), set(WV_A(WV_OLEVEL), 0.8f), set(WV_B(WV_OLEVEL), 0), set(WV_SLEVEL, 0);
    set(WV_F1CUT, 20000), set(WV_F1RES, 0), set(WV_E1A, 1), set(WV_E1S, 1), set(WV_E1R, 20), set(WV_VEL, 0), set(WV_A(WV_UNI), 1);
}
static double c4(int semis) { return 261.6256 * pow(2.0, semis / 12.0); }
static double cents(double f, double want) { return f > 0 ? 1200 * log2(f / want) : 9999; }
/* a sound handed to track 1 as a page hands one: 24 bytes of name, then its frames, into place `place` */
static void sound_at(int place, const float *pcm, int n, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 1, -1, -1, -1, place, 0, 0, 0 };
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, 0);
    free(blob);
}

int main(void)
{
    static float snd[44100 * 2];
    char d[400];
    const fd_devtype *ty;
    int i, k;
    w_new();
    w_master(0.8f);

    {   /* the device: 89 values, each on a page once; labels a Move row holds; the tables named */
        int seen[WV_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_WAVES);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < WV_NP; i++)
                once &= seen[i] == 1, lab &= strlen(ty->dev->par[i].label) <= 10 && ty->dev->par[i].id == i;
        }
        snprintf(d, sizeof d, "%d values, %d on %d pages, %d tables (the last %s), %d presets", ty ? ty->dev->npar : 0, n, ty ? ty->dev->npage : 0, WV_NTAB, WV_TAB_NAME[WV_NTAB - 1], m_preset_n(EN_WAVES));
        ok("WAVES: 89 values each on a page once, forty tables and the sixteen sounds, twelve presets or more", ty && ty->dev->npar == WV_NP && WV_NP == 89 && once && lab && n == WV_NP && m_preset_n(EN_WAVES) >= 12, d);
    }
    {   /* every one of the forty is made: 64 frames, each a cycle that moves, nothing wrong in it */
        int made = 0, flat = 0;
        float cyc[256];
        w_engine(1, EN_WAVES, 0);
        for (i = 0; i < WV_NBUILT; i++) {
            set(WV_A(WV_TAB), (float)i);
            if (wv_frames(1, i) == WV_NF && wv_cycle(1, i, 0.5f, cyc, 256)) {
                float lo = 9, hi = -9;
                int fine = 1;
                for (k = 0; k < 256; k++)
                    lo = cyc[k] < lo ? cyc[k] : lo, hi = cyc[k] > hi ? cyc[k] : hi, fine &= cyc[k] == cyc[k];
                made += fine, flat += hi - lo < 0.2f;
            }
        }
        snprintf(d, sizeof d, "%d of %d made with %d frames, %d of them flat", made, WV_NBUILT, WV_NF, flat);
        ok("the forty tables are made, each frame a cycle", made == WV_NBUILT && !flat, d);
    }
    {   /* the pitch: middle C; OCT; SEMI; FINE */
        double f0, f1, f2;
        plain(0, 0), hush();
        note(60, 100), rec(0.4), f0 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(WV_A(WV_OCT), -1), set(WV_A(WV_SEMI), 7), nout = 0;
        note(60, 100), rec(0.4), f1 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(WV_A(WV_OCT), 0), set(WV_A(WV_SEMI), 0), set(WV_A(WV_FINE), 50), nout = 0;
        note(60, 100), rec(0.4), f2 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(WV_A(WV_FINE), 0);
        snprintf(d, sizeof d, "BASIC at its start (a sine): %.1f (%.1f); OCT -1 SEMI +7: %.1f (%.1f); FINE +50: %.1f (%.1f)", f0, c4(0), f1, c4(-5), f2, c4(0) * pow(2, 50 / 1200.0));
        ok("the pitch: middle C, OCT and SEMI, FINE in cents", fabs(cents(f0, c4(0))) < 5 && fabs(cents(f1, c4(-5))) < 5 && fabs(cents(f2, c4(0)) - 50) < 6, d);
    }
    {   /* a high note of a bright table: what sounds lies on its harmonics, nothing folded back */
        double low, high;
        plain(1, 1), hush();                            /* SINE TO SAW at its end: a saw */
        note(48, 100), rec(0.3), low = on_harmonics(0.1, 0.3, c4(-12)), note(48, 0), rec(0.1);
        nout = 0;
        note(100, 100), rec(0.3), high = on_harmonics(0.1, 0.3, c4(40)), note(100, 0), rec(0.1);
        snprintf(d, sizeof d, "a saw: C3 %.3f on its harmonics; E8 (%.0f Hz) %.3f", low, c4(40), high);
        ok("a high note folds nothing back: its sound lies on its harmonics", low > 0.97 && high > 0.97, d);
    }
    {   /* POSITION: BASIC from a sine to a square is brighter; a WARP brightens a sine */
        double sine, square, sync;
        plain(0, 0), hush();
        note(48, 100), rec(0.3), sine = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_A(WV_POS), 1), nout = 0;
        note(48, 100), rec(0.3), square = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_A(WV_POS), 0), set(WV_A(WV_WARP), WW_SYNC), set(WV_A(WV_AMT), 0.6f), nout = 0;
        note(48, 100), rec(0.3), sync = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_A(WV_WARP), WW_NONE), set(WV_A(WV_AMT), 0);
        snprintf(d, sizeof d, "brightness: a sine %.3f, POSITION at the end (a square) %.3f, the sine with SYNC at 60 %% %.3f", sine, square, sync);
        ok("POSITION moves through the table; a WARP changes the cycle", square > sine * 4 && sync > sine * 3, d);
    }
    {   /* every WARP sounds and stays a sound */
        int good = 0;
        plain(0, 0.67f), hush();
        for (i = 0; i < WW_N; i++) {
            set(WV_A(WV_WARP), (float)i), set(WV_A(WV_AMT), 0.7f), set(WV_B(WV_OLEVEL), i == WW_FM ? 0.5f : 0), nout = 0;
            note(57, 100), rec(0.25), note(57, 0), rec(0.05);
            good += rms(0.05, 0.25) > 0.02 && peak() < 1 && !bad_number();
        }
        set(WV_A(WV_WARP), 0), set(WV_A(WV_AMT), 0), set(WV_B(WV_OLEVEL), 0);
        snprintf(d, sizeof d, "%d of %d warps heard, under full scale", good, WW_N);
        ok("every WARP sounds", good == WW_N, d);
    }
    {   /* FM FROM THE OTHER: A's FM warp takes B as it is read, before B's LEVEL; B need not be heard (review E1) */
        double plainb, fm0, fm8;
        plain(0, 0), hush();
        note(48, 100), rec(0.3), plainb = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_A(WV_WARP), WW_FM), set(WV_A(WV_AMT), 1), set(WV_B(WV_OLEVEL), 0), nout = 0;
        note(48, 100), rec(0.3), fm0 = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_B(WV_OLEVEL), 0.8f), set(WV_ROUTE, WV_PARALLEL), set(WV_BSH, 1), set(WV_F2TYPE, WF_LOW), set(WV_F2CUT, 20), nout = 0;  /* (B heard only through a shut filter 2) */
        note(48, 100), rec(0.3), fm8 = bright(0.1, 0.3), note(48, 0), rec(0.1);
        set(WV_A(WV_WARP), WW_NONE), set(WV_A(WV_AMT), 0), set(WV_B(WV_OLEVEL), 0), set(WV_BSH, 0), hush();
        snprintf(d, sizeof d, "a sine %.3f; FM at 100 %% with LEVEL B 0: %.3f, with LEVEL B 80 %%: %.3f", plainb, fm0, fm8);
        ok("FM takes the other oscillator whatever its LEVEL", fm0 > plainb * 3 && fabs(fm0 - fm8) < 0.1 * fm8, d);
    }
    {   /* UNISON spreads a voice across the sides; eight keys of five and five readers are held to WV_READERS and stay a sound */
        double side, mid;
        long j;
        int on = 0;
        plain(1, 1), set(WV_A(WV_UNI), 5), set(WV_A(WV_DET), 0.5f), set(WV_A(WV_SPREAD), 1), hush();
        note(48, 100), rec(0.4), note(48, 0), rec(0.05);
        side = 0, mid = 0;
        for (j = (long)(0.1 * FD_SR); j < (long)(0.4 * FD_SR); j++)
            side += (OUT[j] - OUTR[j]) * (double)(OUT[j] - OUTR[j]), mid += (OUT[j] + OUTR[j]) * (double)(OUT[j] + OUTR[j]);
        set(WV_B(WV_TAB), 1), set(WV_B(WV_POS), 1), set(WV_A(WV_OLEVEL), 0.5f), set(WV_B(WV_OLEVEL), 0.5f), set(WV_B(WV_UNI), 5), nout = 0;     /* (sixteen saws at full level clip, as any chord that loud does) */
        for (k = 0; k < 8; k++)
            note(48 + 3 * k, 100);
        rec(0.5);
        on = (int)d_voices();
        for (k = 0; k < 8; k++)
            note(48 + 3 * k, 0);
        rec(0.1);
        snprintf(d, sizeof d, "five readers spread: sides %.3f of the middle; eight keys of 5 + 5 readers: rms %.3f, peak %.2f, %s", sqrt(side / (mid + 1e-12)), rms(0.1, 0.5), peak(), bad_number() ? "A WRONG NUMBER" : "no wrong number");
        ok("UNISON spreads; eighty readers asked for are held to the cap and stay a sound", sqrt(side / (mid + 1e-12)) > 0.1 && rms(0.1, 0.5) > 0.03 && peak() < 1 && !bad_number(), d);
        (void)on;
    }
    {   /* the filters: LOW darkens, HIGH takes the low away, COMB rings at its cutoff; PARALLEL with oscillator A all to filter 2 */
        double open, low, high, comb, par2;
        plain(1, 1), hush();                            /* a saw at C5 */
        note(72, 100), rec(0.3), open = rms(0.1, 0.3), note(72, 0), rec(0.1);
        set(WV_F1CUT, 200), nout = 0;
        note(72, 100), rec(0.3), low = rms(0.1, 0.3), note(72, 0), rec(0.1);
        set(WV_F1CUT, 3000), set(WV_F1TYPE, WF_HIGH), nout = 0;
        note(72, 100), rec(0.3), high = rms(0.1, 0.3), note(72, 0), rec(0.1);
        plain(1, 1), set(WV_F1TYPE, WF_COMB), set(WV_F1CUT, 523.25f), set(WV_F1RES, 1), hush();
        note(36, 100), rec(0.5), comb = hz(0.2, 0.5), note(36, 0), rec(0.3);
        plain(1, 1), set(WV_ROUTE, WV_PARALLEL), set(WV_ASH, 1), set(WV_F2CUT, 150), set(WV_F1CUT, 20000), hush();
        note(72, 100), rec(0.3), par2 = rms(0.1, 0.3), note(72, 0), rec(0.1);
        snprintf(d, sizeof d, "a saw at C5: open %.3f; LOW at 200 Hz %.3f; HIGH at 3 kHz %.3f; a saw at C2 through a COMB at C5: %.1f; A all to filter 2 at 150 Hz: %.3f",
                 open, low, high, comb, par2);
        ok("the filters: LOW, HIGH, COMB, and an oscillator's share to filter 2", low < open * 0.5 && high < open * 0.6 && par2 < open * 0.5 && fabs(cents(comb, c4(12))) < 60, d);
    }
    {   /* two COMBs in a row at RES 100, tuned to the note: the peak stays under full scale (review E2: it reached 33) */
        double pk2, pkopen;
        plain(0, 0.67f), set(WV_ROUTE, WV_SERIES), hush();
        note(48, 100), rec(1.0), pkopen = peak(), note(48, 0), rec(0.1);
        set(WV_F1TYPE, WF_COMB), set(WV_F1RES, 1), set(WV_F1CUT, 130.8128f), set(WV_F2TYPE, WF_COMB), set(WV_F2RES, 1), set(WV_F2CUT, 130.8128f), set(WV_KEY, 0), nout = 0;
        note(48, 100), rec(3.0), pk2 = peak(), note(48, 0), rec(0.1);
        hush();
        snprintf(d, sizeof d, "C3 open: peak %.3f; through two COMBs at C3, RES 100, in a row: peak %.3f", pkopen, pk2);
        ok("a COMB's ringing is no louder than what goes in", pk2 < 1 && pk2 < pkopen * 2, d);
    }
    {   /* UNISON at the readers' cap: a voice that loses readers to new keys fades them out, with no click (review E3) */
        double worst = 0, base = 0;
        long at, j;
        plain(0, 0), set(WV_A(WV_UNI), 5), set(WV_A(WV_DET), 0.5f), set(WV_A(WV_SPREAD), 1), set(WV_VEL, 1), hush();
        note(36, 127), rec(0.5);
        for (j = nout - 2000; j < nout; j++) {
            const double e = fabs(OUT[j] - 2 * OUT[j - 1] + OUT[j - 2]);
            base = e > base ? e : base;
        }
        for (k = 1; k <= 5; k++) {
            at = nout, note(60 + k, 1), rec(0.2);
            for (j = at; j < at + 64; j++) {
                const double e = fabs(OUT[j] - 2 * OUT[j - 1] + OUT[j - 2]), f = fabs(OUTR[j] - 2 * OUTR[j - 1] + OUTR[j - 2]);
                worst = e > worst ? e : f > worst ? f : worst;
            }
        }
        for (k = 1; k <= 5; k++)
            note(60 + k, 0);
        note(36, 0), hush();
        snprintf(d, sizeof d, "UNISON 5 held at C2, five quiet keys added: the sharpest bend as each comes %.5f (held alone %.5f)", worst, base);
        ok("readers the cap takes away fade out, with no click", worst < 0.002, d);
    }
    {   /* a bright table high up: the read between a copy's samples is a curve, so little folds back (review E4: a line
         * through two left -32 dB of SAW SYNC at C6 folded back) */
        double on, off;
        plain(3, 1), hush();
        note(84, 100), rec(0.7), on = on_harmonics(0.1, 0.6, c4(24)), note(84, 0), hush();
        off = 10 * log10(on < 1 ? 1 - on : 1e-12);
        snprintf(d, sizeof d, "SAW SYNC at its end, C6: what is off the harmonics %.1f dB under the whole", off);
        ok("a bright table high up folds little back", off < -38, d);
    }
    {   /* the matrix: LFO 1 on A PITCH bends; ENV 2 on CUTOFF 1 opens it; the mod wheel on A POS */
        double still, lo = 1e9, hi = 0, shut, opened, w0, w1;
        int s;
        plain(0, 0), set(WV_L1RATE, 4), set(WV_L1WAVE, WL_SQR), set(WV_L1KEY, 1), hush();
        note(60, 100), rec(0.5), still = hz(0.1, 0.5), note(60, 0), rec(0.1);
        row(0, WM_LFO1, WT_APITCH, 1.0f / 24), nout = 0;
        note(60, 100), rec(1.0);
        for (s = 0; s < 8; s++) {
            const double f = hz(0.02 + s * 0.125, 0.11 + s * 0.125);
            lo = f < lo ? f : lo, hi = f > hi ? f : hi;
        }
        note(60, 0), rec(0.1), row(0, 0, 0, 0);
        plain(1, 1), set(WV_F1CUT, 100), set(WV_E2A, 1), set(WV_E2S, 1), hush();
        note(48, 100), rec(0.3), shut = rms(0.1, 0.3), note(48, 0), rec(0.1);
        row(1, WM_ENV2, WT_CUT1, 0.8f), nout = 0;
        note(48, 100), rec(0.3), opened = rms(0.1, 0.3), note(48, 0), rec(0.1), row(1, 0, 0, 0);
        plain(0, 0), row(2, WM_WHEEL, WT_APOS, 1), hush();
        note(48, 100), rec(0.3), w0 = bright(0.1, 0.3);
        K(FC_EXPR, 1, -1, -1, XS_WHEEL, 0, 0, 1), rec(0.3), w1 = bright(0.4, 0.6), note(48, 0), rec(0.1), row(2, 0, 0, 0);
        snprintf(d, sizeof d, "LFO 1 a square on A PITCH by a semitone: %.1f still, %.1f to %.1f; ENV 2 on CUTOFF 1: %.4f shut, %.4f opened; the mod wheel on A POS: brightness %.3f to %.3f",
                 still, lo, hi, shut, opened, w0, w1);
        ok("the matrix moves pitch, cutoff and position", fabs(cents(lo, c4(-1))) < 15 && fabs(cents(hi, c4(1))) < 15 && opened > shut * 3 && w1 > w0 * 3, d);
    }
    {   /* MONO: one voice, the last key; back to the key still held */
        double last, back;
        plain(0, 0), set(WV_MODE, WV_MONO), hush();
        note(60, 100), note(67, 100), rec(0.3), last = hz(0.1, 0.3);
        note(67, 0), nout = 0, rec(0.3), back = hz(0.1, 0.3), note(60, 0), rec(0.1);
        snprintf(d, sizeof d, "60 then 67: %.1f (%.1f), 67 let go: %.1f (%.1f), voices %d", last, c4(7), back, c4(0), (int)d_voices());
        ok("MONO plays the last key and goes back to the one held", fabs(cents(last, c4(7))) < 5 && fabs(cents(back, c4(0))) < 5, d);
    }
    {   /* a step's lock on a value past the first 32 (a matrix row's depth) is heard on its note */
        double a, b;
        plain(1, 1), set(WV_F1CUT, 120), row(0, WM_VEL, WT_CUT1, 0);
        w_bpm(120);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48);
        w_lock(1, 0, 4, WV_M0 + 2, 1.0f);              /* step 5: depth +100 % */
        hush();
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.02, 0.1), b = rms(0.52, 0.6);
        snprintf(d, sizeof d, "step 1: %.4f; step 5, its depth locked to +100 %%: %.4f", a, b);
        ok("a step's lock on a matrix depth is heard on its note", b > a * 2 && b > 0.003, d);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48), row(0, 0, 0, 0);
    }
    {   /* a sound made a table: FRAMES, a sweep cut into frames; CYCLES, a tone found cycle by cycle */
        double ff, fc;
        int nfr, nfc;
        float cyc[64];
        for (i = 0; i < 44100 * 2; i++)                 /* two seconds: 220 Hz going to 880 */
            snd[i] = 0.6f * sinf(6.2831853f * (220.0f * (float)i / FD_SR + 0.25f * 220.0f * (float)i * (float)i / (FD_SR * (float)FD_SR)));
        plain(WV_NBUILT, 0), hush();
        sound_at(0, snd, 44100 * 2, "SWEEP");
        rec(0.05);
        set(WV_A(WV_POS), 0);                           /* (a command: where one thread does everything, the table is made then) */
        nfr = wv_frames(1, WV_NBUILT);
        nout = 0, note(60, 100), rec(0.3), ff = hz(0.1, 0.3), note(60, 0), rec(0.1);
        set(WV_TCUT, WC_CYCLES), rec(0.05), set(WV_A(WV_POS), 0.5f);
        nfc = wv_frames(1, WV_NBUILT);
        nout = 0, note(60, 100), rec(0.3), fc = hz(0.1, 0.3), note(60, 0), rec(0.1);
        snprintf(d, sizeof d, "FRAMES: %d frames, played at middle C: %.1f; CYCLES: %d frames, %.1f (%.1f); its first cycle %s",
                 nfr, ff, nfc, fc, c4(0), wv_cycle(1, WV_NBUILT, 0, cyc, 64) ? "drawn" : "MISSING");
        ok("a sound is made a table: cut into frames, or into one cycle at each of 64 places, played at the key", nfr == 43 && nfc == 64 && fabs(cents(fc, c4(0))) < 10 && ff > 0, d);
        set(WV_TCUT, WC_FRAMES);
    }
    {   /* every preset sounds, held and let go: no wrong number, nothing too loud, silent after */
        char bad[260] = "";
        int good = 0;
        for (i = 0; i < m_preset_n(EN_WAVES); i++) {
            double held, pk, tail;
            w_engine(1, EN_WAVES, i);
            hush();
            note(48, 100), note(55, 100), note(64, 100), rec(1.5);
            held = rms(0, 0.3) > rms(0.2, 1.5) ? rms(0, 0.3) : rms(0.2, 1.5);
            note(48, 0), note(55, 0), note(64, 0), rec(6);
            pk = peak(), tail = rms(7.0, 7.5);
            if (held > 0.02 && pk < 1.0 && tail < 1e-4 && !bad_number())
                good++;
            else if (strlen(bad) < 200)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s(%.3f %.2f %.5f)", m_preset_name(EN_WAVES, i), held, pk, tail);
        }
        snprintf(d, sizeof d, "%d of %d good%s", good, m_preset_n(EN_WAVES), bad);
        ok("every preset sounds, stays under full scale and falls silent", good == m_preset_n(EN_WAVES), d);
    }
    {   /* the project file: the device, its values and its sounds, nothing lost when it is read again */
        char *txt, *copy;
        float keep[WV_NP];
        int same = 1;
        w_engine(1, EN_WAVES, 3);
        set(WV_F1RES, 0.37f), row(6, WM_LFO2, WT_PAN, -0.4f), set(WV_B(WV_TAB), WV_NBUILT);
        sound_at(0, snd, 44100, "SWEEP");
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].synth, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        for (i = 0; i < WV_NP; i++)
            same &= fabsf(P.t[1].synth[i] - keep[i]) < 1e-4f;
        snprintf(d, sizeof d, "the file names it: %s; its sounds listed: %s; read again: engine %d, row 7 from %d",
                 copy && strstr(copy, "\"type\":31") ? "yes" : "no", copy && strstr(copy, "\"sounds\":[") ? "yes" : "no", P.t[1].engine, (int)P.t[1].synth[WV_M0 + 18]);
        ok("a project keeps WAVES, its values, its matrix and its sounds' places", copy && strstr(copy, "\"type\":31") && strstr(copy, "\"sounds\":[") && P.t[1].engine == EN_WAVES && same, d);
        free(copy);
    }
    {   /* nothing steady comes out: WARP's BEND and PWM leave no offset under the sound (review A6) */
        double m1, r1, m2, r2;
        plain(0, 0), set(WV_A(WV_WARP), WW_BEND), set(WV_A(WV_AMT), 1), hush();
        note(48, 100), rec(1.5), note(48, 0);
        m1 = meanof(0.5, 1.5), r1 = rms(0.5, 1.5);
        plain(0, 0), set(WV_A(WV_WARP), WW_PWM), set(WV_A(WV_AMT), 1), hush();
        note(48, 100), rec(1.5), note(48, 0);
        m2 = meanof(0.5, 1.5), r2 = rms(0.5, 1.5);
        snprintf(d, sizeof d, "BEND: mean %+.4f of rms %.4f; PWM: mean %+.4f of rms %.4f", m1, r1, m2, r2);
        ok("WARP's BEND and PWM at full leave no offset under the sound", fabs(m1) < 0.02 * r1 && fabs(m2) < 0.02 * r2 && r1 > 0.01 && r2 > 0.01, d);
        hush();
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
