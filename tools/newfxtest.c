/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The four effects the review of the effects asked for (docs/mockups/fx/NOTES.md, New effects): GATE, STUTTER,
 * RESONATOR and PITCH. Each is run alone on waves made here, as tools/fxctltest.c runs the others, and what it is
 * said to do is measured; then each in a track's chain, for its picture (x_fx_view) and the notes it follows; then
 * the catalog; last, what each costs a block of 128 here, and that times fifteen for the Move (docs/M0-AUDIT.md: the
 * Move is about fifteen times slower for this code; a block lasts 2902 microseconds). Nothing is heard. */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"
#include "../core/device.h"

char *w_save(void);
float *w_in(void);
const float *w_fxview(int t, int s, int n);
const char *w_catalog(void);

static int failed;
static void ok(const char *name, int pass, const char *fmt, ...)
{
    char d[300] = "";
    va_list ap;
    va_start(ap, fmt);
    if (fmt)
        vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, fmt ? "  " : "", d);
    failed += !pass;
}
#define SR 44100.0
#define N (44100 * 8)
#define S(sec) ((int)((sec) * SR))
static float IL[N], IR[N], OL[N], OR[N];
static double ST_[1 << 19];
#define ST ((void *)ST_)
static float PV[FD_INSP];
static const fd_fxclass *KC;
static int g_key;                                       /* the context's keynote: the track's newest note plus one, 0 none */

static void defaults(int kind)                          /* an effect of the chain as it comes (IN_*), fresh */
{
    const fd_dev *d = dev_insert(kind);
    int i;
    memset(PV, 0, sizeof PV);
    for (i = 0; i < d->npar; i++)
        PV[d->par[i].id] = d->par[i].def;
    KC = fx_class(kind), g_key = 0;
    memset(ST_, 0, sizeof ST_);
}
static void run(int from, int to)                       /* the input from..to through it, in blocks of 64, at 120 a minute, the clock moving from 0 */
{
    int i;
    for (i = from; i < to; i += 64) {
        const int n = to - i < 64 ? to - i : 64;
        const fd_fxctx x = { 44100, 120, i / SR * 2, 0, 0, g_key, 0, 0, { 0, 0 } };
        memcpy(OL + i, IL + i, n * sizeof(float)), memcpy(OR + i, IR + i, n * sizeof(float));
        KC->process(ST, PV, &x, OL + i, OR + i, n);
    }
}
static void silence(void) { memset(IL, 0, sizeof IL), memset(IR, 0, sizeof IR); }
static void sine(double hz, double a, int from, int to)
{
    int i;
    for (i = from; i < to; i++)
        IL[i] = IR[i] = (float)(a * sin(2 * M_PI * hz * i / SR));
}
static uint32_t g_rng = 12345;
static float rnd(void) { g_rng = g_rng * 1664525u + 1013904223u; return (float)(g_rng >> 8) / 16777216.0f * 2 - 1; }
static void noise(double a, int from, int to)
{
    int i;
    for (i = from; i < to; i++)
        IL[i] = (float)(a * rnd()), IR[i] = (float)(a * rnd());
}
static double rms(const float *a, int from, int to)
{
    double s = 0;
    int i;
    for (i = from; i < to; i++)
        s += (double)a[i] * a[i];
    return sqrt(s / (to - from));
}
static double peak(const float *a, int from, int to)
{
    double m = 0;
    int i;
    for (i = from; i < to; i++)
        m = fmax(m, fabs(a[i]));
    return m;
}
static double goertzel(const float *a, int from, int n, double hz)     /* the amplitude of hz in a[from..from+n), under a Hann window */
{
    const double w = 2 * M_PI * hz / SR, c = 2 * cos(w);
    double s1 = 0, s2 = 0;
    int i;
    for (i = 0; i < n; i++) {
        const double h = 0.5 - 0.5 * cos(2 * M_PI * i / n), s0 = a[from + i] * h + c * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) * 4 / n;
}
static double zero_hz(const float *a, int from, int to)
{
    int i, n = 0, first = -1, last = 0;
    for (i = from + 1; i < to; i++)
        if (a[i - 1] < 0 && a[i] >= 0) {
            if (first < 0)
                first = i;
            last = i, n++;
        }
    return n > 1 ? (n - 1) * SR / (last - first) : 0;
}
static double peak_hz(const float *a, int from, int n, double lo, double hi)     /* the loudest frequency between lo and hi, to a tenth of a cent */
{
    double best = 0, bf = lo, f, step = 1.0;
    for (f = lo; f <= hi; f *= 1.001)
        if (goertzel(a, from, n, f) > best)
            best = goertzel(a, from, n, f), bf = f;
    for (step = 0.0005; step > 1e-6; step *= 0.5) {
        const double up = goertzel(a, from, n, bf * (1 + step)), dn = goertzel(a, from, n, bf * (1 - step));
        if (up > best) best = up, bf *= 1 + step;
        else if (dn > best) best = dn, bf *= 1 - step;
    }
    return bf;
}
static double cents(double f, double want) { return 1200 * log2(f / want); }
static int g_stepat;                                    /* where maxstep found its largest */
static double maxstep(const float *a, int from, int to)
{
    double m = 0;
    int i;
    for (i = from + 1; i < to; i++)
        if (fabs((double)a[i] - a[i - 1]) > m)
            m = fabs((double)a[i] - a[i - 1]), g_stepat = i;
    return m;
}

/* ------------------------------------------------------------------ GATE */
static void gate(void)
{
    double g[2];
    int i, k, shut = -1, low = -1, closed = -1;
    /* THR -30 dB: a sine 3 dB over it passes whole, one 3 dB under it is silence (FLOOR -INF) */
    for (k = 0; k < 2; k++) {
        defaults(IN_LGATE), silence(), sine(1000, pow(10, (k ? -33 : -27) / 20.0), 0, S(1)), run(0, S(1));
        g[k] = rms(OL, S(0.1), S(1)) / rms(IL, S(0.1), S(1));
    }
    ok("GATE opens at THR (-30 dB): a sine at -27 dB passes whole, one at -33 dB is shut to silence", fabs(g[0] - 1) < 1e-4 && g[1] < 1e-6, "%.5f and %.2g of it", g[0], g[1]);
    /* HOLD and REL: a steady level at -10 dB for half a second, then at -45 dB (under THR). Its gain frame by frame */
    defaults(IN_LGATE);
    for (i = 0; i < S(2); i++)
        IL[i] = IR[i] = i < S(0.5) ? 0.316f : 0.0056f;
    run(0, S(2));
    for (i = S(0.5); i < S(2); i++) {
        const double gn = OL[i] / IL[i];
        if (shut < 0 && gn < 0.9999) shut = i;
        if (low < 0 && gn < 0.5) low = i;
        if (closed < 0 && gn <= 1e-7) closed = i;
    }
    ok("GATE holds HOLD (20 ms) after the sound falls under THR, then shuts over REL (80 ms) to FLOOR (-INF)",
       fabs((shut - S(0.5)) / SR * 1000 - 20) < 3 && fabs((closed - shut) / SR * 1000 - 80) < 0.1 && fabs((low - shut) / SR * 1000 - 40) < 0.1,
       "starts to shut %.2f ms after the fall (the level's own fall included), half shut %.2f ms later, shut %.2f ms after it began", (shut - S(0.5)) / SR * 1000, (low - shut) / SR * 1000, (closed - shut) / SR * 1000);
    /* HOLD 200 ms, REL 500 ms, FLOOR -20 dB */
    defaults(IN_LGATE), PV[1] = 0.4f, PV[2] = (float)(log(100.0) / log(400.0)), PV[3] = 0.75f;
    run(0, S(2));
    for (i = S(0.5), shut = closed = -1; i < S(2); i++) {
        const double gn = OL[i] / IL[i];
        if (shut < 0 && gn < 0.9999) shut = i;
        if (closed < 0 && gn <= 0.1 + 1e-6) closed = i;
    }
    ok("GATE at HOLD 200 ms, REL 500 ms, FLOOR -20 dB: it holds 200, shuts in 500, and stays at -20 dB",
       fabs((shut - S(0.5)) / SR * 1000 - 200) < 3 && fabs((closed - shut) / SR * 1000 - 500) < 0.2 && fabs(OL[S(1.9)] / IL[S(1.9)] - 0.1) < 1e-5,
       "holds %.2f ms, shuts in %.2f ms, then lets through %.4f", (shut - S(0.5)) / SR * 1000, (closed - shut) / SR * 1000, OL[S(1.9)] / IL[S(1.9)]);
    /* opening: in 1 ms, no click. A sine let in at a zero crossing and at a top */
    defaults(IN_LGATE), silence(), sine(1000, 0.5, S(0.25), S(0.5)), run(0, S(0.5));
    ok("GATE opens in 1 ms: a sine at full level let in moves no more from frame to frame than the sine itself does", maxstep(OL, 0, S(0.5)) <= maxstep(IL, 0, S(0.5)) * 1.01,
       "the largest step %.4f, the sine's own %.4f", maxstep(OL, 0, S(0.5)), maxstep(IL, 0, S(0.5)));
}

/* ------------------------------------------------------------------ STUTTER */
static void stutter(void)
{
    const int B = S(1), L = 5513;                       /* the grid at 1 s (two beats): a 1/16 at 120 a minute is 5512.5 frames */
    double d, r1, r2, f1, f2, f0;
    int i, j;
    /* HOLD pressed at 0.98 s: caught at the 1/16 that begins at 1 s, the 1/16 before it, played from then on */
    defaults(IN_STUTTER), noise(0.5, 0, S(3)), run(0, S(0.98)), PV[0] = 1, run(S(0.98), S(2));
    for (d = 0, i = 128; i < L - 128; i++)
        d = fmax(d, fabs(OL[B + i] - IL[B - L + i]));
    for (j = 1; j < 3; j++)                             /* .. and again, a repeat on every 1/16 of the grid (5512 or 5513 frames) */
        for (i = 128; i < L - 128; i++)
            d = fmax(d, fabs(OL[(int)ceil(B + j * 5512.5) + i] / pow(0.8, j) - IL[B - L + i]));
    ok("STUTTER catches exactly LENGTH (1/16, 5513 frames) on the grid, the one before the 1/16 HOLD came in, and repeats it on each 1/16", d < 1e-5,
       "the repeats against the input: %.2g at the most (DECAY 20 %% taken out)", d);
    ok("STUTTER: before the grid the sound passes untouched", memcmp(OL, IL, sizeof(float) * B) == 0, 0);
    /* DECAY 50 %: each repeat half the one before */
    PV[4] = 0.5f, defaults(IN_STUTTER), PV[4] = 0.5f, run(0, S(0.98)), PV[0] = 1, run(S(0.98), S(2));
    r1 = rms(OL, B + 5513 + 200, B + 2 * 5512 - 200) / rms(IL, B - L + 200, B - 200), r2 = rms(OL, B + 2 * 5513 + 200, B + 3 * 5512 - 200) / rms(IL, B - L + 200, B - 200);
    ok("STUTTER DECAY 50 %: the first repeat after the slice at half, the next at a quarter", fabs(r1 - 0.5) < 1e-3 && fabs(r2 - 0.25) < 1e-3, "%.4f and %.4f", r1, r2);
    /* PITCH: each repeat moved by it from the one before */
    defaults(IN_STUTTER), PV[5] = 12, sine(440, 0.5, 0, S(3)), run(0, S(0.98)), PV[0] = 1, run(S(0.98), S(2));
    f0 = zero_hz(OL, B + 200, B + 5300), f1 = zero_hz(OL, B + 5513 + 200, B + 2 * 5512 - 200), f2 = zero_hz(OL, B + 2 * 5513 + 200, B + 3 * 5512 - 200);
    defaults(IN_STUTTER), PV[5] = -7, run(0, S(0.98)), PV[0] = 1, run(S(0.98), S(2));
    r1 = zero_hz(OL, B + 5513 + 200, B + 2 * 5512 - 200);
    ok("STUTTER PITCH +12: the slice at 440 Hz, the repeats at 880 and 1760; PITCH -7: the first repeat at 293.7", fabs(f0 - 440) < 1 && fabs(f1 - 880) < 2 && fabs(f2 - 1760) < 4 && fabs(r1 - 293.66) < 1,
       "%.1f, %.1f, %.1f Hz; %.1f Hz", f0, f1, f2, r1);
    /* no click: a sine through catch, loops and release, at PITCH 0 and at -5; nothing moves from frame to frame much
     * more than the sine itself does (a step at the loop point would be up to its full height, 1.0) */
    {
        double m[3];
        for (j = 0; j < 3; j++) {
            defaults(IN_STUTTER), PV[2] = j == 2 ? 0 : 2, PV[5] = j == 1 ? -5 : 0, sine(440, 0.5, 0, S(3)), run(0, S(0.98)), PV[0] = 1, run(S(0.98), S(1.9)), PV[0] = 0, run(S(1.9), S(3));
            m[j] = maxstep(OL, 0, S(3));
            if (getenv("NEWFX_DEBUG")) printf("  (%d: largest step at frame %d, %.1f frames after 1 s)\n", j, g_stepat, g_stepat - SR);
        }
        d = maxstep(IL, 0, S(3));
        ok("STUTTER loops without a click: in, round each loop point and out, a 440 Hz sine moves no more than 1.3 times its own steepest step",
           m[0] < 1.3 * d && m[1] < 1.3 * d && m[2] < 1.3 * d, "the sine's own %.4f; 1/16 PITCH 0: %.4f, 1/16 PITCH -5: %.4f, 1/4 PITCH 0: %.4f", d, m[0], m[1], m[2]);
        ok("STUTTER let go: the sound comes back within 3 ms", memcmp(OL + S(1.9) + 128, IL + S(1.9) + 128, sizeof(float) * S(1)) == 0, 0);
    }
    /* CHANCE 0 never catches; CHANCE 50 % catches by itself, and lets go */
    defaults(IN_STUTTER), noise(0.5, 0, N), run(0, N);
    ok("STUTTER CHANCE 0 (and HOLD off): eight seconds of noise come out as they went in, to the bit", memcmp(OL, IL, sizeof(float) * N) == 0, 0);
    {
        int caught = 0, free_ = 0, blk;
        defaults(IN_STUTTER), PV[3] = 0.5f, run(0, N);
        for (blk = 0; blk + 5513 < N; blk += 5513) {
            const int same = memcmp(OL + blk + 200, IL + blk + 200, sizeof(float) * 5000) == 0;
            caught += !same, free_ += same;
        }
        ok("STUTTER CHANCE 50 %: it catches by itself now and then, and lets the sound through between", caught > 10 && free_ > 10, "%d sixteenths repeating, %d passing", caught, free_);
    }
}

/* ------------------------------------------------------------------ RESONATOR */
static void resonator(void)
{
    double f[4], a[4];
    int k;
    /* a hit (one frame), then what rings: its pitch, the loudest within four semitones of the note, from the ring alone
     * (TONE 0: the highs gone first), and the fundamental the loudest of all */
    static const double WANT[4] = { 220, 329.628, 659.255, 220 };
    double top[4];
    for (k = 0; k < 4; k++) {
        defaults(IN_RESON), PV[1] = 0, PV[4] = 0, PV[5] = 1, PV[3] = 0.8f, silence(), IL[S(0.1)] = IR[S(0.1)] = 1;
        if (k == 0) PV[0] = 0, PV[2] = 9;               /* KEYS off: C3 + 9, A3: 220 Hz */
        if (k == 1) g_key = 64 + 1;                     /* KEYS, E4: 329.63 Hz */
        if (k == 2) g_key = 64 + 1, PV[2] = 12;         /* .. TUNE +12: 659.26 */
        if (k == 3) g_key = 0, PV[2] = 9;               /* a kit: no note, so TUNE's: C3 + 9 */
        run(0, S(1.5));
        f[k] = peak_hz(OL, S(0.3), S(1), WANT[k] / 1.26, WANT[k] * 1.26), top[k] = peak_hz(OL, S(0.3), S(1), 100, 3000);
    }
    ok("RESONATOR: of what rings, the note itself is the loudest (not a harmonic)", fabs(cents(top[0], 220)) < 3 && fabs(cents(top[1], 329.628)) < 3 && fabs(cents(top[2], 659.255)) < 3 && fabs(cents(top[3], 220)) < 3,
       "%.1f, %.1f, %.1f, %.1f Hz", top[0], top[1], top[2], top[3]);
    ok("RESONATOR rings at the note: KEYS off A3 (C3 + TUNE 9) 220 Hz, KEYS E4 329.63, KEYS E4 + TUNE 12 659.26, a kit (no note) C3 + TUNE 9 220",
       fabs(cents(f[0], 220)) < 3 && fabs(cents(f[1], 329.628)) < 3 && fabs(cents(f[2], 659.255)) < 3 && fabs(cents(f[3], 220)) < 3,
       "%.2f (%+.1f ct), %.2f (%+.1f), %.2f (%+.1f), %.2f (%+.1f)", f[0], cents(f[0], 220), f[1], cents(f[1], 329.628), f[2], cents(f[2], 659.255), f[3], cents(f[3], 220));
    /* the chord: noise through it, the energy at each note's frequency against a note not in it */
    {
        static const double R[5][3] = { { 1, 0, 0 }, { 1, 2, 0 }, { 1, 1.4983, 0 }, { 1, 1.2599, 1.4983 }, { 1, 1.1892, 1.4983 } };
        static const char *const NAME[5] = { "ONE", "OCTAVE", "FIFTH", "MAJOR", "MINOR" };
        char d[200] = "";
        int c, pass = 1;
        for (c = 0; c < 5; c++) {
            double lo = 1e9, off;
            int v;
            defaults(IN_RESON), PV[0] = 0, PV[1] = (float)c, PV[2] = 9, PV[4] = 0.3f, PV[5] = 1, noise(0.3, 0, S(2)), run(0, S(2));
            for (v = 0; v < 3 && R[c][v] > 0; v++)
                lo = fmin(lo, goertzel(OL, S(0.5), S(1), 220 * R[c][v]));
            off = goertzel(OL, S(0.5), S(1), 220 * 1.3348);         /* a fourth over: in no chord */
            pass &= lo > 8 * off;
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s%s %.0fx", c ? ", " : "", NAME[c], lo / off);
        }
        ok("RESONATOR CHORD: every note of it rings (its weakest against a fourth, which is in none)", pass, "%s", d);
    }
    /* it cannot blow up: DECAY 100 %, TONE 100 %, loud noise for 4 s; then it dies away */
    defaults(IN_RESON), PV[0] = 0, PV[1] = 3, PV[3] = 1, PV[4] = 1, PV[5] = 1, silence(), noise(1.0, 0, S(4)), run(0, S(8));
    a[0] = peak(OL, 0, S(4)), a[1] = rms(OL, S(4.1), S(4.6)), a[2] = rms(OL, S(7.4), S(8));
    ok("RESONATOR stays bounded at DECAY 100 % (TONE 100 %, MAJOR, noise at full level), and dies away after (10 s to fall 60 dB)",
       a[0] <= 1.0001 && a[1] > 0.01 && a[2] < a[1] * 0.4, "peak %.3f; after: %.3f, then %.4f 3.3 s later (%.1f dB)", a[0], a[1], a[2], 20 * log10(a[2] / a[1]));
    for (k = 0; k < 2; k++) {                           /* how loud noise comes out as it rings, against what went in: as it comes, and at DECAY 100 % */
        defaults(IN_RESON), PV[0] = 0, PV[5] = 1, PV[3] = k ? 1.0f : 0.6f, noise(0.25, 0, S(2)), run(0, S(2));
        a[k] = 20 * log10(rms(OL, S(1), S(2)) / rms(IL, S(1), S(2)));
    }
    ok("RESONATOR: noise rings about as loud as it went in", fabs(a[0]) < 6 && fabs(a[1]) < 6, "%+.1f dB as it comes, %+.1f dB at DECAY 100 %%", a[0], a[1]);
    {   /* a note coming back into use (a CHORD lock: MAJOR, ONE, MAJOR again) starts empty: from the second MAJOR on,
         * silence in, it is to the bit what ONE then MAJOR gives, whose third and fifth never rang */
        static float ref[N];
        double most = 0, third;
        int i;
        silence(), noise(0.3, 0, S(1));                 /* (the same noise into both) */
        for (k = 0; k < 2; k++) {
            defaults(IN_RESON), PV[0] = 0, PV[2] = 9, PV[3] = 1, PV[5] = 1, PV[1] = k ? 0 : 3;
            run(0, S(1)), PV[1] = 0, run(S(1), S(1.5)), PV[1] = 3, run(S(1.5), S(2.5));
            if (!k)
                memcpy(ref, OL, sizeof ref);
        }
        for (i = S(1.5); i < S(2.5); i++)
            most = fmax(most, fabs(ref[i] - OL[i]));
        third = goertzel(ref, S(1.6), S(2.4), 220 * 1.2599) / goertzel(OL, S(1.6), S(2.4), 220 * 1.2599);
        ok("RESONATOR: a note of the chord coming back into use rings nothing of before (MAJOR, ONE, MAJOR again, silence in: the same to the bit as ONE then MAJOR)",
           most == 0, "most off %.3g; the third against the clean one %.2fx", most, third);
    }
}

/* ------------------------------------------------------------------ PITCH */
static int onset(const float *a, int from, int to, double thr)
{
    int i;
    for (i = from; i < to; i++)
        if (fabs(a[i]) > thr)
            return i;
    return -1;
}
static double g_late[2], g_worst;
static void pitch(void)
{
    double f[3], a[3];
    int k;
    defaults(IN_PITCH), PV[1] = 12, sine(440, 0.5, 0, S(2)), run(0, S(2));
    f[0] = zero_hz(OL, S(0.5), S(2)), a[0] = goertzel(OL, S(0.5), S(1), 880), a[1] = goertzel(OL, S(0.5), S(1), 440);
    defaults(IN_PITCH), PV[0] = 0, PV[1] = 12, run(0, S(2));
    f[1] = zero_hz(OL, S(0.5), S(2));
    ok("PITCH +12 doubles a sine: 440 Hz comes out at 880 (TONES and DRUMS), and nothing is left at 440", fabs(f[0] - 880) < 0.5 && fabs(f[1] - 880) < 0.5 && a[1] < a[0] * 0.01,
       "%.2f and %.2f Hz; 880 at %.3f, 440 at %.4f", f[0], f[1], a[0], a[1]);
    defaults(IN_PITCH), PV[1] = 0, PV[2] = 50, run(0, S(2));
    f[0] = zero_hz(OL, S(0.5), S(2));
    defaults(IN_PITCH), PV[1] = -12, PV[2] = -25, run(0, S(2));
    f[1] = zero_hz(OL, S(0.5), S(2));
    ok("PITCH FINE moves by cents: +50 ct makes 440 Hz 452.89, -12 st -25 ct makes it 216.85", fabs(cents(f[0], 452.893)) < 1 && fabs(cents(f[1], 216.853)) < 1,
       "%.2f Hz (%+.2f ct), %.2f Hz (%+.2f ct)", f[0], cents(f[0], 452.893), f[1], cents(f[1], 216.853));
    /* how late: a click, at sixteen places, through each window at +7; the first frame of it that comes out */
    for (k = 0; k < 2; k++) {
        int c, worst = 0, sum = 0;
        for (c = 0; c < 16; c++) {
            const int at = S(0.2) + c * 997;
            int o;
            defaults(IN_PITCH), PV[0] = (float)k, silence(), IL[at] = IR[at] = 1, run(0, at + 4000);
            o = onset(OL, 0, at + 4000, 0.02) - at;
            worst = o < 0 || o > worst ? (o < 0 ? 99999 : o) : worst, sum += o;
        }
        g_late[k] = sum / 16.0;
        ok(k ? "PITCH TONES (+7): a click comes out within its window (2940 frames, 67 ms)" : "PITCH DRUMS (+7): a click comes out within its window (768 frames, 17 ms), its onset kept",
           worst <= (k ? 2943 : 771), "%.0f frames late on the average (%.1f ms), %d at the most", g_late[k], g_late[k] / 44.1, worst);
    }
    /* FDBK 100 %, an octave up: loud noise for 3 s, then nothing: it stays bounded and dies away */
    defaults(IN_PITCH), PV[1] = 12, PV[3] = 1, silence(), noise(0.7, 0, S(3)), run(0, S(6));
    a[0] = peak(OL, 0, S(6)), a[1] = rms(OL, S(3.2), S(3.4)), a[2] = rms(OL, S(5.5), S(6));
    defaults(IN_PITCH), PV[1] = -5, PV[3] = 1, PV[4] = 0.5f, run(0, S(6));
    a[2] = fmax(a[2], rms(OL, S(5.5), S(6))), a[0] = fmax(a[0], peak(OL, 0, S(6)));
    ok("PITCH FDBK 100 % stays bounded (an octave up, and -5 st with TONE half way) and dies away", a[0] < 3 && a[2] < 1e-3, "peak %.3f; %.4f just after, %.2g 2.5 s later", a[0], a[1], a[2]);
}

/* ------------------------------------------------------------------ in a track's chain */
#define T 6
static long g_frame;
static void engine(int kind)
{
    w_init();
    w_new();
    w_bpm(120);
    w_master(0.8f);
    {
        const fd_cmd k = { FC_ROUTE, 0, 0, -1, -1, -1, -1, PT_AUDIO_IN, FD_PORT(T, PT_AU_IN), 1, 0 };     /* (both sides as they are) */
        fd_reply r;
        fd_cmd_apply(&k, 0, 0, &r);
    }
    w_set(T, DV_MIX, MX_S1, 0), w_set(T, DV_MIX, MX_S2, 0);
    if (kind)
        w_insadd(T, -1, kind);
    g_frame = 0;
}
static void feed(double hz, double amp, int frames)
{
    int k, n = 0;
    while (n < frames) {
        float *in = w_in();
        for (k = 0; k < 128; k++) {
            const double t = (double)(g_frame + k) / SR, a = fmod(t, 0.5) < 0.25 ? amp : amp * 0.01;   /* loud a quarter second, quiet the next */
            in[k] = in[128 + k] = (float)(a * sin(2 * M_PI * hz * t));
        }
        w_render(128);
        g_frame += 128, n += 128;
    }
}
static void chain(void)
{
    const float *v;
    int i, nopen = 0, nshut = 0, lvok = 1;
    engine(IN_LGATE), feed(440, 0.5, S(2.2)), v = w_fxview(T, 0, 0);
    for (i = 0; v && i < 64; i++)
        nopen += v[65 + i] > 0.5f, nshut += v[65 + i] < 0.5f, lvok &= v[1 + i] >= 0 && v[1 + i] <= 1;
    ok("GATE's picture: 64 levels (0..1) then 64 open flags; a sound loud and quiet by turns is open about half the time", v && v[0] == 128 && lvok && nopen > 20 && nshut > 20,
       "%d places open, %d shut", nopen, nshut);
    engine(IN_STUTTER), feed(440, 0.5, S(1)), v = w_fxview(T, 0, 0);
    i = v && v[0] == 18 && v[17] == -1 && v[18] == 0;
    w_set(T, DV_INS1, 0, 1), feed(440, 0.5, S(0.3)), v = w_fxview(T, 0, 0);
    ok("STUTTER's picture: 16 levels, the slice caught (-1 none), repeats playing; HOLD on, it repeats", i && v && v[0] == 18 && v[18] == 1 && v[17] >= 0 && v[17] < 16,
       "the slice caught at %.0f of 16", v ? v[17] : -9);
    /* RESONATOR's notes: a synth track's newest note, and on a kit none (TUNE's) */
    w_init(), w_new(), w_engine(2, EN_SUB, 0), w_insadd(2, -1, IN_RESON), w_insadd(0, -1, IN_RESON), w_set(0, DV_INS1, 2, 7);
    K(FC_PAD, 2, -1, -1, 64, 100, 0, 0), w_render(1024), K(FC_PAD, 2, -1, -1, 64, 0, 0, 0), w_render(256);
    {
        const float *a = w_fxview(2, 0, 0);
        const double a1 = a ? a[1] : -9, a2 = a ? a[2] : -9;
        const float *b = w_fxview(0, 0, 0);
        ok("RESONATOR in a chain: on a synth it follows the newest note (64), on a kit there is none and it rings at C3 + TUNE (7: 55)",
           P.t[0].type == TY_KIT && a1 == 64 && a2 == 64 && b && b[0] == 2 && b[1] == -1 && b[2] == 55, "synth %.0f, %.0f; kit %.0f, %.0f", a1, a2, b ? b[1] : -9, b ? b[2] : -9);
    }
}

static void catalog(void)
{
    static const char *const WANT[4] = { "\"name\":\"GATE\",\"say\":\"Gate\",\"panel\":\"levelgate\"", "\"name\":\"STUTTER\",\"say\":\"Stutter\",\"panel\":\"stutter\"",
                                         "\"name\":\"RESONATOR\",\"say\":\"Resonator\",\"panel\":\"resonator\"", "\"name\":\"PITCH\",\"say\":\"Pitch shifter\",\"panel\":\"pitch\"" };
    const char *c = w_catalog();
    int k, all = c != 0;
    for (k = 0; k < 4 && c; k++)
        all &= strstr(c, WANT[k]) != 0;
    ok("the catalog has the four, with their names, spoken names and panels (levelgate, stutter, resonator, pitch)", all, 0);
    ok("PULSE GATE keeps its panel, under its new name", c && strstr(c, "\"name\":\"PULSE GATE\",\"say\":\"Pulse gate\",\"panel\":\"gate\""), 0);
    {   /* a new one is as the spec has it */
        const fd_dev *g = dev_insert(IN_LGATE), *s = dev_insert(IN_STUTTER), *r = dev_insert(IN_RESON), *p = dev_insert(IN_PITCH);
        const int good = g->npar == 4 && fabs(-80 + 80 * g->par[0].def + 30) < 1e-4 && fabs(500 * g->par[1].def - 20) < 1e-4 && fabs(5 * pow(400, g->par[2].def) - 80) < 0.01 && g->par[3].def == 0
            && s->npar == 7 && s->par[0].def == 0 && s->par[2].def == 2 && s->par[3].def == 0 && fabs(s->par[4].def - 0.2f) < 1e-6 && s->par[5].def == 0 && s->par[6].def == 1
            && r->npar == 6 && r->par[0].def == 1 && r->par[1].def == 2 && r->par[2].def == 0 && fabs(r->par[3].def - 0.6f) < 1e-6 && fabs(r->par[4].def - 0.7f) < 1e-6 && fabs(r->par[5].def - 0.5f) < 1e-6
            && p->npar == 6 && p->par[0].def == 1 && p->par[1].def == 7 && p->par[2].def == 0 && p->par[3].def == 0 && p->par[4].def == 1 && p->par[5].def == 1;
        ok("their values as they come: GATE -30 dB, 20 ms, 80 ms, -INF; STUTTER off, off, 1/16, 0, 20 %, 0, 100 %; RESONATOR on, FIFTH, 0, 60, 70, 50 %; PITCH TONES, +7, 0, 0, 100, 100 %", good, 0);
    }
}

static void cost(void)
{
    static const int KIND[4] = { IN_LGATE, IN_STUTTER, IN_RESON, IN_PITCH };
    static const char *const NAME[4] = { "GATE", "STUTTER", "RESONATOR", "PITCH" };
    char d[300] = "";
    int k;
    noise(0.3, 0, S(2));
    for (k = 0; k < 4; k++) {
        struct timespec a, b;
        double us;
        int j, f;
        defaults(KIND[k]);
        if (KIND[k] == IN_STUTTER) PV[0] = 1, PV[5] = -3;          /* (at its busiest: repeating, at another pitch) */
        if (KIND[k] == IN_RESON) PV[1] = 3;                         /* (three notes ringing) */
        if (KIND[k] == IN_PITCH) PV[3] = 0.5f, PV[4] = 0.5f;        /* (with FDBK and TONE) */
        clock_gettime(CLOCK_MONOTONIC, &a);
        for (j = 0; j < 10; j++)
            for (f = 0; f + 128 <= S(2); f += 128) {
                const fd_fxctx x = { 44100, 120, f / SR * 2, 0, 0, 61, 0, 0, { 0, 0 } };
                memcpy(OL + f, IL + f, 128 * sizeof(float)), memcpy(OR + f, IR + f, 128 * sizeof(float));
                KC->process(ST, PV, &x, OL + f, OR + f, 128);
            }
        clock_gettime(CLOCK_MONOTONIC, &b);
        us = ((b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3) / (10.0 * (S(2) / 128));
        snprintf(d + strlen(d), sizeof d - strlen(d), "%s%s %.2f us (Move ~%.0f us, %.1f %%)", k ? "; " : "", NAME[k], us, us * 15, us * 15 / 2902 * 100);
        if (KIND[k] == IN_PITCH) {                      /* its worst block: one where a reader starts again and is matched (the median of three tries, each block's) */
            double w[3];
            int t3;
            for (t3 = 0; t3 < 3; t3++)
                for (w[t3] = 0, f = 0; f + 128 <= S(2); f += 128) {
                    const fd_fxctx x = { 44100, 120, f / SR * 2, 0, 0, 61, 0, 0, { 0, 0 } };
                    memcpy(OL + f, IL + f, 128 * sizeof(float)), memcpy(OR + f, IR + f, 128 * sizeof(float));
                    clock_gettime(CLOCK_MONOTONIC, &a);
                    KC->process(ST, PV, &x, OL + f, OR + f, 128);
                    clock_gettime(CLOCK_MONOTONIC, &b);
                    w[t3] = fmax(w[t3], (b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3);
                }
            g_worst = w[0] < w[1] ? (w[1] < w[2] ? w[1] : w[0] < w[2] ? w[2] : w[0]) : (w[0] < w[2] ? w[0] : w[1] < w[2] ? w[2] : w[1]);
        }
    }
    ok("what each costs here, a block of 128 (the Move about 15 times that, of a 2902 us block)", 1, "%s", d);
    ok("PITCH's worst block here (a reader matched; TONES, FDBK)", 1, "%.1f us (Move ~%.0f us, %.1f %% of a block)", g_worst, g_worst * 15, g_worst * 15 / 2902 * 100);
    ok("PITCH's lateness", 1, "DRUMS %.0f frames (%.1f ms) on the average, TONES %.0f (%.1f ms)", g_late[0], g_late[0] / 44.1, g_late[1], g_late[1] / 44.1);
}

int main(void)
{
    w_init();
    w_new();
    gate();
    stutter();
    resonator();
    pitch();
    chain();
    catalog();
    cost();
    printf(failed ? "newfx-test: %d failed\n" : "newfx-test: all passed\n", failed);
    return failed != 0;
}
