/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The effects' faults a review of them found, and their mending (docs/M0-AUDIT.md 172): each effect is run alone on
 * waves made here, as tools/basicstest.c does it, and what was wrong is measured. Nothing is heard. */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "../core/device.h"

/* The Move's compiler (gcc 12, aarch64) stops with an error of its own in one of this file's measuring loops when it
 * tries to make it wide. This file's loops alone are left narrow; the engine is built as it always is. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("no-tree-vectorize")
#endif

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
#define N 88200
#define SR 44100.0
static float IL[N], IR[N], OL[N], OR[N];
static double ST_[1 << 19];
#define ST ((void *)ST_)
static float PV[FD_NVAL];
static const fd_fxclass *KC;
static int16_t BL[FD_MBLOB];
static double CLOCK;                                    /* the song's place at frame 0, in quarter notes; under 0: the clock stands still */
static void defaults(int kind)
{
    const fd_dev *d = dev_insert(kind);
    int i;
    memset(PV, 0, sizeof PV);
    for (i = 0; i < d->npar; i++)
        PV[d->par[i].id] = d->par[i].def;
    KC = fx_class(kind);
    x_blob_init(kind, BL);
    memset(ST_, 0, sizeof ST_);
    CLOCK = 0;
}
static void run(int from, int to)                       /* the input from..to through it, in blocks of 64, at 120 */
{
    int i;
    for (i = from; i < to; i += 64) {
        const int n = to - i < 64 ? to - i : 64;
        const fd_fxctx x = { 44100, 120, CLOCK < 0 ? 0 : CLOCK + i / SR * 2, 0, BL, 0 };
        memcpy(OL + i, IL + i, n * sizeof(float)), memcpy(OR + i, IR + i, n * sizeof(float));
        KC->process(ST, PV, &x, OL + i, OR + i, n);
    }
}
static void sines(double fl, double al, double fr, double ar)
{
    int i;
    for (i = 0; i < N; i++)
        IL[i] = (float)(al * sin(2 * M_PI * fl * i / SR)), IR[i] = (float)(ar * sin(2 * M_PI * fr * i / SR));
}
static void burst(double al, double ar, int len)        /* a short note at the start, then nothing */
{
    int i;
    sines(440, al, 440, ar);
    for (i = len; i < N; i++)
        IL[i] = IR[i] = 0;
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
        if (fabs(a[i]) > m)
            m = fabs(a[i]);
    return m;
}
static double db(double a, double b) { return 20 * log10((a + 1e-12) / (b + 1e-12)); }
static double hash(const float *a, int from, int to)    /* how much of it lies over 4 kHz: a 24 dB high-pass, then its level */
{
    const double w = 2 * M_PI * 4000 / SR, cs = cos(w), al = sin(w) * 0.70710678, a0 = 1 + al;
    const double b0 = (1 + cs) * 0.5 / a0, b1 = -(1 + cs) / a0, a1 = -2 * cs / a0, a2 = (1 - al) / a0;
    double s[4] = { 0, 0, 0, 0 }, sum = 0;
    int i, k;
    for (i = from; i < to; i++) {
        double v = a[i];
        for (k = 0; k < 2; k++) {
            const double y = b0 * v + s[k * 2];
            s[k * 2] = b1 * v - a1 * y + s[k * 2 + 1], s[k * 2 + 1] = b0 * v - a2 * y;
            v = y;
        }
        if (i >= from + 2000)
            sum += v * v;
    }
    return sqrt(sum / (to - from - 2000));
}
static double gain_at(double hz)                        /* what the device does to a steady sine there, in dB */
{
    memset(ST_, 0, sizeof ST_);
    sines(hz, 0.25, hz, 0.25);
    run(0, N);
    return db(rms(OL, 30000, N), rms(IL, 30000, N));
}

static void crush(void)
{
    double a, b, c, d;
    int i;
    defaults(IN_CRUSH), PV[0] = 1, PV[1] = 0, PV[2] = 1;
    sines(440, 0.25, 440, 0.25), run(0, N), a = rms(OL, 0, N);
    defaults(IN_CRUSH), PV[0] = 0.75f, PV[1] = 0, PV[2] = 1;
    sines(440, 0.01, 440, 0.01), run(0, N), b = rms(OL, 0, N);
    ok("CRUSH does not round a quiet sound away: -12 dBFS at full BITS, -40 dBFS at 75 %", a > 0.1 && b > 0.004, "%.3f and %.4f come out (0 and 0 before)", a, b);
    defaults(IN_CRUSH), PV[0] = 1, PV[1] = 0, PV[2] = 1;
    sines(440, 0, 440, 0), run(0, N), c = peak(OL, 0, N) + peak(OR, 0, N);
    defaults(IN_CRUSH), PV[0] = 0, PV[1] = 0, PV[2] = 1;
    sines(440, 0.5, 660, 0.3), run(0, N);
    for (d = 0, i = 0; i < N; i++)
        d = fmax(d, fabs(OL[i] - IL[i]));
    ok("CRUSH: silence stays silence, and at 0 % BITS the sound is as it came to a sixteenth bit", c == 0 && d < 2e-5, "silence in: %.2g out; most off at 0 %%: %.2g", c, d);
}

static double echoes(double al, double ar)              /* the level of what comes back after a short note */
{
    memset(ST_, 0, sizeof ST_);
    burst(al, ar, 2000);
    run(0, N);
    return sqrt(rms(OL, 5000, 60000) * rms(OL, 5000, 60000) + rms(OR, 5000, 60000) * rms(OR, 5000, 60000));
}
static void delay(void)
{
    double left, right, mid, h;
    int i;
    defaults(IN_DELAY), PV[0] = 2, PV[1] = 0.5f, PV[3] = 1, PV[4] = 1;
    left = echoes(0.5, 0), right = echoes(0, 0.5), mid = echoes(0.5, 0.5);
    ok("DELAY at full WIDTH echoes a sound on the right as it does one on the left", right > 0.005 && fabs(db(right, left)) < 0.5, "left %.4f, right %.4f (0 before), middle %.4f", left, right, mid);
    defaults(IN_DELAY), PV[0] = 2, PV[1] = 0.5f, PV[3] = 0.7f, PV[4] = 1;
    left = echoes(0.5, 0), right = echoes(0, 0.5);
    ok("DELAY at 70 % WIDTH: the two sides' echoes within 3 dB", fabs(db(right, left)) < 3, "right against left %.1f dB (10 under before)", db(right, left));
    defaults(IN_DELAY), PV[0] = 2, PV[1] = 0.3f, PV[4] = 1;
    sines(200, 0.5, 200, 0.5);
    run(0, 22016), PV[0] = 4, run(22016, N);
    h = db(hash(OL, 22016, N), 0.5);
    for (i = 0; i < N; i++)
        OR[i] = IL[i];
    ok("DELAY's TIME turned under a held note bends it: no hash over 4 kHz", h < -75, "%.0f dB under the note (49 before; the note by itself measures %.0f)", -h, -db(hash(OR, 22016, N), 0.5));
}

static void reverb(void)
{
    double still, moved;
    defaults(IN_REVERB), PV[0] = 0.2f, PV[4] = 1, PV[5] = PV[6] = 0, PV[RVB_MODE] = RVM_CLASSIC;      /* (the rooms' SIZE: tools/verbtest.c) */
    sines(220, 0.3, 220, 0.3);
    run(0, 30016), PV[0] = 0.8f, run(30016, N);
    still = db(hash(OL, 8000, 30000), 0.3), moved = db(hash(OL, 30016, 60000), 0.3);
    /* (the denser tail, fx.c RV_DENSE, rings on with more over 4 kHz from the note's sudden start: 73 dB under it at
     * rest where the old tail had 89. What is checked is that the turn adds little to that: 4 dB with either tail) */
    ok("REVERB's SIZE turned under a held note does not click: nothing over 4 kHz comes of the turn", moved < -60 && moved < still + 6, "%.0f dB under the note at rest, %.0f after the turn (38 before)", -still, -moved);
}

static void destroy(void)
{
    double a, b;
    defaults(IN_ECF + 4);
    sines(440, 0, 440, 0), run(0, N), a = peak(OL, N / 2, N) + peak(OR, N / 2, N);
    defaults(IN_ECF + 4), PV[3] = 1;
    run(0, N), b = peak(OL, N / 2, N) + peak(OR, N / 2, N);
    ok("DESTROY gives silence for silence: no steady level out", a < 1e-6 && b < 1e-6, "as it comes %.2g, DRIVE at full %.2g (0.048 and 0.36 before)", a, b);
    defaults(IN_ECF + 4), PV[9] = 0;                    /* (AUTO off: the drive's own level) */
    sines(440, 0.25, 440, 0.25), run(0, N);
    ok("DESTROY still drives a sound", rms(OL, N / 2, N) > 0.25, "a 0.18 sine comes out at %.2f", rms(OL, N / 2, N));
}

static void djeq(void)
{
    double a, b, c, d, e, worst = 0;
    static const double AT[] = { 40, 60, 100, 138, 200, 400, 1000, 2500, 4300, 6000, 10000, 15000 };
    int i;
    defaults(IN_ECF + 10), PV[0] = 0;
    a = gain_at(60), b = gain_at(30), c = gain_at(1000);
    ok("DJ EQ: LOW all the way down kills the lows", a < -24 && b < -40 && fabs(c) < 1, "60 Hz %.0f dB, 30 Hz %.0f dB (-4 and -10 before), 1 kHz %.1f dB", a, b, c);
    defaults(IN_ECF + 10), PV[2] = 0;
    a = gain_at(8000), b = gain_at(16000), c = gain_at(1000);
    ok("DJ EQ: HIGH all the way down kills the highs", a < -18 && b < -35 && fabs(c) < 1, "8 kHz %.0f dB, 16 kHz %.0f dB (-3 and -14 before), 1 kHz %.1f dB", a, b, c);
    defaults(IN_ECF + 10), PV[1] = 0;
    a = gain_at(800), b = gain_at(50), c = gain_at(12000);
    ok("DJ EQ: MID all the way down kills the mids and leaves the rest", a < -24 && fabs(b) < 1.5 && fabs(c) < 1.5, "800 Hz %.0f dB, 50 Hz %.1f dB, 12 kHz %.1f dB", a, b, c);
    defaults(IN_ECF + 10);
    sines(440, 0.5, 6600, 0.3), run(0, N);
    for (d = 0, i = 0; i < N; i++)
        d = fmax(d, fmax(fabs(OL[i] - IL[i]), fabs(OR[i] - IR[i])));
    ok("DJ EQ with every band at unity passes the sound as it came", d < 1e-6, "most off %.2g", d);
    defaults(IN_ECF + 10), PV[0] = PV[1] = PV[2] = 0.25f;
    for (i = 0; i < (int)(sizeof AT / sizeof AT[0]); i++)
        e = gain_at(AT[i]) + 6.02, worst = fabs(e) > fabs(worst) ? e : worst;
    ok("DJ EQ: the three bands add back to the sound: all at half is 6 dB down at every pitch", fabs(worst) < 0.3, "the furthest from it %.2f dB", worst);
}

static double dip_at(double clock)                      /* where in the beat MOTION's tremolo is deepest, 0..1 */
{
    double least = 9;
    int i, at = 0;
    defaults(IN_ECF + 14), PV[1] = 8, PV[2] = 1, PV[3] = 0;
    CLOCK = clock;
    sines(1000, 0.5, 1000, 0.5), run(0, N);
    for (i = 44100; i + 256 < N; i += 32)
        if (peak(OL, i, i + 256) < least)
            least = peak(OL, i, i + 256), at = i + 128;
    return fmod(clock + at / SR * 2, 1.0);
}
static void motion(void)
{
    const double a = dip_at(0), b = dip_at(0.37), c = dip_at(11.81);
    double still;
    ok("MOTION's cycle is on the song's grid: begun anywhere in the bar its dip falls in the same place of the beat", fabs(a - b) < 0.03 && fabs(a - c) < 0.03, "begun on the beat %.2f, 0.37 in %.2f, 11.81 in %.2f (0.25, 0.62 and 0.06 before)", a, b, c);
    defaults(IN_ECF + 14), PV[1] = 8, PV[2] = 1, PV[3] = 0;
    CLOCK = -1;
    sines(1000, 0.5, 1000, 0.5), run(0, N);
    still = peak(OL, 44100, 66150) - peak(OL, 50000, 50256);
    ok("MOTION runs on by itself while the clock stands still", peak(OL, 44100, 66150) > 0.4 && still > 0.05, "its level moves by %.2f in half a second", still);
}

static int first_sound(const float *a)
{
    int i;
    for (i = 0; i < N && fabs(a[i]) < 1e-4; i++)
        ;
    return i;
}
static void limit(void)
{
    static const float REL[3] = { 0, 0.3f, 1 };
    double pk, late = 0, alone, beside, before, least = 9;
    int i, k;
    defaults(IN_ECF + 16), PV[0] = 1, PV[1] = 0.5f;
    sines(1000, 0.5, 1000, 0.5), run(0, N), pk = peak(OL, 4000, N);
    ok("LIMIT holds its ceiling: +18 dB into -6 dB", pk < 0.5012 * 1.0005 && pk > 0.49, "the peak %.4f (the ceiling 0.5012)", pk);
    for (k = 0; k < 3; k++) {
        defaults(IN_ECF + 16), PV[2] = REL[k];
        for (i = 0; i < N; i++)
            IL[i] = IR[i] = i >= 20000 ? (float)(0.3 * sin(2 * M_PI * 1000 * (i - 20000) / SR + 1)) : 0;
        run(0, N);
        late = fmax(late, (first_sound(OL) - 20000) / SR * 1000);
    }
    ok("LIMIT is 1.5 ms late at any RELEASE", late < 2 && late > 0.5, "the latest of three: %.1f ms (200 ms before)", late);
    defaults(IN_ECF + 16), PV[0] = 1, PV[1] = 0.5f;
    sines(1000, 0, 300, 0.02), run(0, N), alone = rms(OR, 30000, N);
    sines(1000, 0.5, 300, 0.02), run(0, N), beside = rms(OR, 30000, N);
    ok("LIMIT holds both sides together: a loud left brings the right down with it", db(beside, alone) < -6, "the right falls %.1f dB (0.0 before)", -db(beside, alone));
    defaults(IN_ECF + 16), PV[0] = 0.5f;
    sines(1000, 0.05, 1000, 0.05);
    run(0, 40000), before = rms(OL, 30000, 40000);
    PV[2] = 0.8f, run(40000, N);
    for (i = 40000; i + 256 < N; i += 128)
        least = fmin(least, rms(OL, i, i + 256));
    ok("LIMIT's RELEASE turned does not dip the sound", db(least, before) > -0.5, "the least after the turn %.2f dB (-12.6 before)", db(least, before));
}

static void echo(void)
{
    double l1, r1, l2, r2;
    defaults(IN_ECF + 5), PV[0] = 8, PV[2] = 0.5f, PV[3] = 1, PV[6] = 1;
    burst(0.5, 0.5, 2000), run(0, N);
    l1 = rms(OL, 22050, 25000), r1 = rms(OR, 22050, 25000), l2 = rms(OL, 44100, 47000), r2 = rms(OR, 44100, 47000);
    ok("ECHO's PING bounces a sound from the middle: the first echo on the left, the second on the right", l1 > 10 * r1 && r2 > 10 * l2 && l1 > 0.05, "first %.3f / %.3f, second %.3f / %.3f (the same on both sides before)", l1, r1, l2, r2);
    defaults(IN_ECF + 5), PV[0] = 8, PV[2] = 0.5f, PV[3] = 0, PV[6] = 1;
    burst(0.5, 0, 2000), run(0, N);
    ok("ECHO in STEREO keeps a side's echoes on that side", rms(OL, 22050, 25000) > 0.05 && rms(OR, 22050, 25000) < 1e-5, 0);
}

static void cassette(void)
{
    double least = 99, at = 0, f;
    for (f = 80; f <= 400; f += 15) {
        double g;
        defaults(IN_ECF + 13), PV[0] = PV[1] = PV[2] = 0, PV[6] = 0.5f;
        g = gain_at(f);
        if (g < least)
            least = g, at = f;
    }
    ok("CASSETTE at 50 % MIX cuts no hole in the lows: the dry sound waits for the tape", least > -3, "the lowest between 80 and 400 Hz: %.1f dB at %.0f Hz (-19.8 at 215 before)", least, at);
    defaults(IN_ECF + 13), PV[0] = PV[1] = PV[2] = 0;
    ok("CASSETTE at 100 % MIX is as it was", fabs(gain_at(1000)) < 1, "1 kHz %.2f dB", gain_at(1000));
}

int main(void)
{
    crush();
    delay();
    reverb();
    destroy();
    djeq();
    motion();
    limit();
    echo();
    cassette();
    printf(failed ? "fxfix-test: %d failed\n" : "fxfix-test: all passed\n", failed);
    return failed != 0;
}
