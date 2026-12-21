/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The Elasticat effects' controls added after the review of the effects (docs/mockups/fx/NOTES.md): each effect is
 * run alone on waves made here, as tools/fxfixtest.c does it, and what each new control does is measured; then an
 * old project's BLACKHOLE, PHASER, RINGS, DESTROY and CASSETTE are read back to see that they keep their sound.
 * Nothing is heard. */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "../core/device.h"
#include "elasti_fx.h"
#include "june.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("no-tree-vectorize")              /* (as tools/fxfixtest.c: the Move's compiler and wide loops) */
#endif

char *w_save(void);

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
#define N (44100 * 9)
static float IL[N], IR[N], OL[N], OR[N], KL[N], KR[N];
static double ST_[1 << 19];
#define ST ((void *)ST_)
static float PV[FD_NVAL];
static const fd_fxclass *KC;
static int KIND_;

static void defaults(int k)                             /* an Elasticat effect as it comes: k in ECF_DEV's order */
{
    const fd_dev *d = dev_insert(IN_ECF + k);
    int i;
    memset(PV, 0, sizeof PV);
    for (i = 0; i < d->npar; i++)
        PV[d->par[i].id] = d->par[i].def;
    KC = fx_class(IN_ECF + k), KIND_ = k;
    memset(ST_, 0, sizeof ST_);
}
static int BLK = 64;
static void run(int from, int to)                       /* the input from..to through it, in blocks of 64 (BLK), at 120, the clock moving */
{
    int i;
    for (i = from; i < to; i += BLK) {
        const int n = to - i < BLK ? to - i : BLK;
        const fd_fxctx x = { 44100, 120, i / SR * 2, 0, 0, 0 };
        memcpy(OL + i, IL + i, n * sizeof(float)), memcpy(OR + i, IR + i, n * sizeof(float));
        KC->process(ST, PV, &x, OL + i, OR + i, n);
    }
}
static void silence(void) { memset(IL, 0, sizeof IL), memset(IR, 0, sizeof IR); }
static void note(double hz, double a, int from, int to)  /* a sine on both sides that swells and fades (no edge to click) */
{
    int i;
    for (i = from; i < to; i++)
        IL[i] = IR[i] = (float)(a * sin(2 * M_PI * hz * i / SR) * (0.5 - 0.5 * cos(2 * M_PI * (i - from) / (to - from))));
}
static void sines(double fl, double al, double fr, double ar, int from, int to)
{
    int i;
    for (i = from; i < to; i++)
        IL[i] = (float)(al * sin(2 * M_PI * fl * i / SR)), IR[i] = (float)(ar * sin(2 * M_PI * fr * i / SR));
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
static double db(double a, double b) { return 20 * log10((a + 1e-12) / (b + 1e-12)); }
static double hash(const float *a, int from, int to)    /* what of it lies over 4 kHz: a 24 dB high-pass, then its level */
{
    const double w = 2 * M_PI * 4000 / SR, cs = cos(w), al = sin(w) * 0.70710678, a0 = 1 + al;
    const double b0 = (1 + cs) * 0.5 / a0, b1 = -(1 + cs) / a0, a1 = -2 * cs / a0, a2 = (1 - al) / a0;
    double s[4] = { 0, 0, 0, 0 }, sum = 0;
    int i, k;
    for (i = from - 2000; i < to; i++) {
        double v = a[i];
        for (k = 0; k < 2; k++) {
            const double y = b0 * v + s[k * 2];
            s[k * 2] = b1 * v - a1 * y + s[k * 2 + 1], s[k * 2 + 1] = b0 * v - a2 * y;
            v = y;
        }
        if (i >= from)
            sum = fmax(sum, fabs(v));
    }
    return sum;
}
#define S(sec) ((int)((sec) * SR))

/* 1. ECHO's FREEZE */
static void freeze(void)
{
    double a, b, after, h, d = 0;
    int i;
    defaults(5), PV[0] = 8, PV[2] = 0.5f, PV[6] = 1;    /* 1/4 (half a second), FEEDBACK 50 %, MIX 100 % */
    silence(), note(200, 0.5, 0, S(0.1));
    run(0, S(1.1)), PV[7] = 1, run(S(1.1), S(6.3)), PV[7] = 0, run(S(6.3), N);
    memcpy(KL, OL, sizeof OL), memcpy(KR, OR, sizeof OR);
    a = rms(OL, S(1.5), S(2.5)), b = rms(OL, S(5.2), S(6.2)), after = rms(OL, S(8), S(9));
    ok("ECHO's FREEZE holds the repeats at their level for 5 s", fabs(db(b, a)) < 0.1 && a > 0.01, "%.4f then %.4f, %.2f dB", a, b, db(b, a));
    ok("ECHO's FREEZE let go: the repeats die away again", db(after, b) < -10, "two seconds after: %.1f dB", db(after, b));
    h = fmax(fmax(hash(KL, S(1.05), S(1.25)), hash(KL, S(6.25), S(6.45))), hash(KL, S(3), S(3.5)));
    ok("ECHO's FREEZE comes and goes without a click", db(h, peak(KL, S(1), S(7))) < -60, "nothing over 4 kHz louder than %.0f dB under the echoes", db(h, peak(KL, S(1), S(7))));
    defaults(5), PV[0] = 8, PV[2] = 0.5f, PV[6] = 1;    /* again, a loud sound coming in while it holds */
    silence(), note(200, 0.5, 0, S(0.1)), sines(1000, 0.8, 1500, 0.8, S(1.2), S(6.2));
    run(0, S(1.1)), PV[7] = 1, run(S(1.1), S(6.3));
    for (i = S(1.15); i < S(6.3); i++)
        d = fmax(d, fmax(fabs(OL[i] - KL[i]), fabs(OR[i] - KR[i])));
    ok("ECHO's FREEZE lets nothing new in", d < 1e-6, "a loud sound while it holds changes the echoes by %.2g", d);
}

/* 2. TAPE ECHO's loop, measured against ecf_tape_loop */
static void tape(void)
{
    static const float FS[4][2] = { { 38 / 127.f, 30 / 127.f }, { 0.6f, 0.5f }, { 0.5f, 1 }, { 0.9f, 0 } };
    double worst = 0;
    char d[200] = "";
    int k;
    for (k = 0; k < 4; k++) {
        double e2, e3, m, f;
        defaults(12), PV[0] = 8, PV[1] = FS[k][0], PV[2] = PV[3] = 0, PV[4] = FS[k][1], PV[6] = 1;
        silence(), sines(1000, 0.003, 1000, 0.003, 0, S(0.05));
        run(0, S(1.7));
        e2 = rms(OL, S(1.0) + 400, S(1.05)), e3 = rms(OL, S(1.5) + 400, S(1.55));
        m = e3 / e2, f = ecf_tape_loop(FS[k][0], FS[k][1]);
        worst = fmax(worst, fabs(db(m, f)));
        snprintf(d + strlen(d), sizeof d - strlen(d), " %.2f/%.2f", m, f);
    }
    ok("TAPE ECHO's loop gain is what ecf_tape_loop says", worst < 0.5, "measured/said:%s, the furthest %.2f dB", d, worst);
    ok("TAPE ECHO's runaway: where ecf_tape_loop passes 1", ecf_tape_loop(0.95f, 30 / 127.f) > 1 && ecf_tape_loop(0.5f, 30 / 127.f) < 1,
       "at SAT as it comes, FEEDBACK 50 %% %.2f, 95 %% %.2f", ecf_tape_loop(0.5f, 30 / 127.f), ecf_tape_loop(0.95f, 30 / 127.f));
}

/* 3. CAT VERB's PRE and LOCUT */
static int onset(const float *a, double over)
{
    int i;
    for (i = 0; i < N && fabs(a[i]) < over; i++)
        ;
    return i;
}
static void catverb(void)
{
    int a, b;
    double lo0, lo1, hi0, hi1;
    defaults(1), PV[2] = 1;
    silence(), IL[S(0.5)] = IR[S(0.5)] = 1, run(0, S(1)), a = onset(OL, 1e-5);     /* (after the fade it comes in with) */
    defaults(1), PV[2] = 1, PV[3] = 0.5f;
    run(0, S(1)), b = onset(OL, 1e-5);
    ok("CAT VERB's PRE holds the room back", fabs((b - a) / SR * 1000 - 50) < 1, "PRE 50 ms: the room comes %.1f ms later", (b - a) / SR * 1000);
    defaults(1), PV[2] = 1, sines(100, 0.3, 100, 0.3, 0, N), run(0, S(2)), lo0 = rms(OL, S(1), S(2));
    defaults(1), PV[2] = 1, PV[4] = 1, run(0, S(2)), lo1 = rms(OL, S(1), S(2));
    defaults(1), PV[2] = 1, sines(5000, 0.3, 5000, 0.3, 0, N), run(0, S(2)), hi0 = rms(OL, S(1), S(2));
    defaults(1), PV[2] = 1, PV[4] = 1, run(0, S(2)), hi1 = rms(OL, S(1), S(2));
    ok("CAT VERB's LOCUT at 1 kHz takes the lows out of the room and leaves the highs", db(lo1, lo0) < -20 && fabs(db(hi1, hi0)) < 1, "100 Hz %.1f dB, 5 kHz %.2f dB", db(lo1, lo0), db(hi1, hi0));
}

/* 4. BLACKHOLE's CROSS and its short GRAVITY */
static double decay_s(double gravity, double fall)      /* seconds for a short sound's tail to fall by fall dB from its loudest */
{
    double top = 0;
    int i, at = 0;
    defaults(6), PV[1] = (float)gravity, PV[6] = 1, PV[5] = 0;
    silence(), sines(300, 0.5, 300, 0.5, 0, S(0.05)), run(0, N);
    for (i = 0; i + 2205 <= N; i += 2205)
        if (rms(OL, i, i + 2205) > top)
            top = rms(OL, i, i + 2205), at = i;
    for (i = at; i + 2205 <= N && db(rms(OL, i, i + 2205), top) > -fall; i += 2205)
        ;
    return (i - at) / SR;
}
static void blackhole(void)
{
    double l0, r0, l1, r1, t0, t1, t2;
    defaults(6), PV[6] = 1;
    silence(), sines(300, 0.5, 300, 0, 0, S(0.05)), run(0, S(3));
    l0 = rms(OL, S(0.5), S(3)), r0 = rms(OR, S(0.5), S(3));
    defaults(6), PV[6] = 1, PV[7] = 1, run(0, S(3));
    l1 = rms(OL, S(0.5), S(3)), r1 = rms(OR, S(0.5), S(3));
    ok("BLACKHOLE's CROSS at 100 % rings a left sound on the right too", r0 < 1e-6 && db(r1, l1) > -6, "right against left: CROSS 0 %.0f dB, 100 %% %.1f dB", db(r0, l0), db(r1, l1));
    t0 = decay_s(0, 60), t1 = decay_s(ECF_GRAV_SHORT, 30) * 2, t2 = decay_s(1, 20);
    ok("BLACKHOLE's GRAVITY at 0 gives a short tail, about a second", t0 > 0.6 && t0 < 1.6 && t1 > 5, "60 dB down: %.2f s at 0, %.1f s at the old least (25 %%; 30 dB taken twice), 20 dB down at full: %.1f s", t0, t1, t2);
}

/* 5. FLANGER's CNTR and SPREAD, PHASER's STAGES and SPREAD */
static double late_ms(float ctr)                        /* FLANGER at its least DEPTH, wet only: how late a click comes out */
{
    int i, at = S(0.5);
    defaults(8), PV[1] = 0, PV[2] = 0.5f, PV[3] = 1, PV[4] = 1, PV[5] = ctr;
    silence(), IL[S(0.5)] = IR[S(0.5)] = 1, run(0, S(1));
    for (i = S(0.5); i < S(0.6); i++)
        if (fabs(OL[i]) > fabs(OL[at]))
            at = i;
    return (at - S(0.5)) / SR * 1000;
}
static double lr_off(void) { double d = 0; int i; for (i = S(0.5); i < S(2); i++) d = fmax(d, fabs(OL[i] - OR[i])); return d; }
static void sweeps(void)
{
    const float c2 = (float)(log(20.0) / log(100.0));   /* CNTR 2 ms */
    double a, b, s0, s1, p0, p1, p2, p3;
    const fd_dev *ph = dev_insert(IN_ECF + 9);
    a = late_ms(dev_insert(IN_ECF + 8)->par[5].def), b = late_ms(c2);
    ok("FLANGER's CNTR sets where the sweep sits (at its least DEPTH it goes 0.2 ms up from there)", a >= 0.55 && a <= 0.85 && b >= 1.95 && b <= 2.25,
       "as it comes %.2f ms late (0.6 to 0.8 as it was), at 2 ms %.2f ms", a, b);
    defaults(8), sines(500, 0.3, 500, 0.3, 0, N), run(0, S(2)), s0 = lr_off();
    defaults(8), PV[6] = 0.5f, run(0, S(2)), s1 = lr_off();
    defaults(9), run(0, S(2)), p0 = lr_off();
    defaults(9), PV[6] = 0.5f, run(0, S(2)), p1 = lr_off();
    ok("FLANGER's and PHASER's SPREAD put the sides apart (and at 0 they are one)", s0 == 0 && p0 == 0 && s1 > 0.02 && p1 > 0.02, "FLANGER %.2g then %.3f, PHASER %.2g then %.3f", s0, s1, p0, p1);
    defaults(9), PV[3] = 0, run(0, S(2)), memcpy(KL, OL, sizeof OL), p2 = rms(OL, S(1), S(2));
    defaults(9), PV[3] = 3, run(0, S(2)), p3 = rms(OL, S(1), S(2));
    ok("PHASER's STAGES are 2, 4, 6, 8, and MIX comes at 100 %", !strcmp(ph->par[3].choices[0], "2") && ph->par[3].max == 3 && ph->par[5].def == 1 && fabs(p2 - p3) > 1e-3,
       "2 stages %.3f, 8 stages %.3f", p2, p3);
}

/* 6. CASSETTE's HISS GATE and DROP */
static void cassette(void)
{
    double g, a, least = 9;
    int i;
    defaults(13), PV[0] = PV[1] = 0;
    silence(), run(0, S(2)), g = peak(OL, S(1), S(2)) + peak(OR, S(1), S(2));
    defaults(13), PV[0] = PV[1] = 0, PV[7] = 0, run(0, S(2)), a = rms(OL, S(1), S(2));
    ok("CASSETTE's HISS GATE gives silence for silence (ALWAYS hisses on)", g == 0 && a > 1e-4, "GATE %.2g, ALWAYS %.5f", g, a);
    defaults(13), PV[0] = PV[1] = PV[2] = 0, sines(440, 0.25, 440, 0.25, 0, N), run(0, S(2)), a = rms(OL, S(1), S(2));
    ok("CASSETTE's HISS GATE lets the hiss by while sound passes", fabs(db(a, rms(IL, S(1), S(2)))) < 1.5, 0);
    defaults(13), PV[0] = PV[1] = PV[2] = 0, PV[4] = 1;
    run(0, N);
    for (i = S(0.5); i + 441 <= N; i += 441)
        least = fmin(least, rms(OL, i, i + 441));
    ok("CASSETTE's DROP at full reaches silence", db(least, 0.177) < -60, "the quietest 10 ms in 8.5 s: %.0f dB", db(least, 0.177));
}

/* CASSETTE's crackle and HISS GATE (docs/M0-AUDIT.md 712). The sound coming in is one the tape does not let by (5 Hz,
 * far under its 60 Hz filter), so what comes out is the crackle; many runs one after another, or what
 * chance does with forty clicks a second is all that would be measured */
#define CRF 30
static double CRL[90];                                  /* how loud the crackle is in each tenth of a second of the run, over all of them */
static void crackle(int gate, float amt, float noise, double off, double on)      /* the sound: from the start to off, and from on */
{
    int i, q;
    memset(CRL, 0, sizeof CRL);
    defaults(13), PV[0] = PV[1] = 0, PV[2] = noise, PV[3] = amt, PV[7] = (float)gate;
    for (i = 0; i < N; i++)
        IL[i] = IR[i] = i < S(off) || i >= S(on) ? (float)(0.02 * sin(2 * M_PI * 5 * i / SR)) : 0;
    for (q = 0; q < CRF; q++) {
        run(0, N);
        for (i = 0; i < 90; i++)
            CRL[i] += rms(OL, S(i * 0.1), S(i * 0.1 + 0.1)) * rms(OL, S(i * 0.1), S(i * 0.1 + 0.1)) / CRF;
    }
}
static double crl(double a, double z)                   /* its level from a to z seconds */
{
    double e = 0;
    int i, n = 0;
    for (i = (int)(a * 10 + 0.5); i < (int)(z * 10 + 0.5); i++, n++)
        e += CRL[i];
    return sqrt(e / n);
}
static void crackles(void)
{
    static float KEEP[N];
    double in, a, b, c, fade[2][5];
    int k, i, d;
    crackle(1, 1, 0, 1.0, 9.0);
    in = crl(0.2, 1), a = crl(1, 2), b = crl(3, 4), c = crl(7, 9);
    ok("CASSETTE's crackle on GATE: there with sound in, and as loud for a second after it", in > 0.002 && fabs(db(a, in)) < 1.5, "%.4f with sound, %.4f the second after", in, a);
    ok(".. then it fades: lower at each second, and gone, to nothing, 6 seconds after the sound", db(crl(2, 3), in) < -0.5 && db(b, crl(2, 3)) < -1.5 && db(crl(4, 5), b) < -3 && c == 0,
       "%.1f, %.1f, %.1f, %.1f dB, then %.2g", db(crl(2, 3), in), db(b, in), db(crl(4, 5), in), db(crl(5, 6), in), c);
    crackle(1, 0.1f, 0, 1.0, 9.0);                      /* four clicks a second: the gaps between them are no end */
    ok(".. and with few clicks it lasts as long", crl(1, 2) > 0 && fabs(db(crl(1, 2), crl(0.2, 1))) < 3 && crl(2, 4) > 0 && crl(7, 9) == 0, "%.5f with sound, %.5f the second after, %.5f, then %.2g", crl(0.2, 1), crl(1, 2), crl(2, 4), crl(7, 9));
    crackle(1, 0.1f, 0, 1.0, 1.5), memcpy(KEEP, OL, sizeof OL);
    crackle(1, 0.1f, 0, 9.0, 9.0);
    for (i = d = 0; i < N; i++)
        d += fabsf(OL[i] - KEEP[i]) > 0.002f;
    ok(".. a gap of half a second changes no click", d == 0, "%d frames differ", d);
    crackle(1, 1, 0, 1.0, 8.0);
    ok(".. and it is back within a tenth of a second of the sound", crl(7, 8) == 0 && fabs(db(crl(8.1, 9), in)) < 1.5, "%.2g before, %.4f from a tenth after it on", crl(7, 8), crl(8.1, 9));
    crackle(0, 1, 0, 1.0, 9.0), a = crl(5, 9), crackle(0, 0.1f, 0, 1.0, 9.0), b = crl(5, 9), c = crl(0.2, 1);
    ok(".. on ALWAYS it goes on without sound, few clicks or many", fabs(db(a, in)) < 1.5 && fabs(db(b, c)) < 3, "%.4f; few: %.5f, %.5f with sound", a, b, c);
    for (k = 0; k < 2; k++) {
        BLK = k ? 441 : 32;
        crackle(1, 1, 0, 1.0, 9.0);
        for (i = 0; i < 5; i++)
            fade[k][i] = crl(1 + i, 2 + i);
        fade[k][4] = crl(6.1, 9);
    }
    BLK = 64;
    ok(".. the same in blocks of 32 and of 441", fabs(db(fade[0][0], fade[1][0])) < 1.5 && fabs(db(fade[0][1], fade[1][1])) < 1.5 && fabs(db(fade[0][2], fade[1][2])) < 2 && fabs(db(fade[0][3], fade[1][3])) < 3 && fade[0][4] == 0 && fade[1][4] == 0,
       "%.4f %.4f %.4f %.4f and %.4f %.4f %.4f %.4f", fade[0][0], fade[0][1], fade[0][2], fade[0][3], fade[1][0], fade[1][1], fade[1][2], fade[1][3]);
    {   /* what comes in is judged by its loudness: noise that never ends, a tail that dies away, a quiet passage */
        static const double LV[4] = { -80, 0, -45, 0 };     /* (0: the tail, 2 dB a second from -30; the last on ALWAYS, whose clicks are the same ones) */
        double e[4][24], g[24], whole;
        uint32_t rnd = 712;
        int q, sec, step = 1;
        memset(e, 0, sizeof e);
        for (k = 0; k < 4; k++)
            for (q = 0; q < CRF; q++) {
                defaults(13), PV[0] = PV[1] = PV[2] = 0, PV[3] = 1, PV[7] = k < 3;
                for (sec = -1; sec < (k & 1 ? 24 : 12); sec++) {       /* (a loud second first) */
                    for (i = 0; i < S(1); i++) {
                        const double t = sec + i / SR, l = sec < 0 ? -30 : k & 1 ? -30 - 2 * t : LV[k];
                        double v = sqrt(2) * pow(10, l / 20) * sin(2 * M_PI * 5 * i / SR);
                        if (k == 0 && sec >= 0) {               /* noise at -80, a peak at -64 ten times a second */
                            rnd = rnd * 1664525u + 1013904223u;
                            v = i % 4410 == 99 ? pow(10, -64 / 20.0) : pow(10, l / 20) * sqrt(3) * ((double)(rnd >> 8) / 8388608.0 - 1);
                        }
                        IL[i] = IR[i] = (float)v;
                    }
                    run(0, S(1));
                    if (sec >= 0) e[k][sec] += rms(OL, 0, S(1)) * rms(OL, 0, S(1)) / CRF;
                }
            }
        for (k = 0; k < 4; k++)
            for (i = 0; i < 24; i++) e[k][i] = sqrt(e[k][i]);
        for (i = 0; i < 24; i++) g[i] = e[1][i] / e[3][i];
        whole = in;
        ok(".. noise at -80 dBFS that never ends, its peaks at -64, does not hold it", e[0][0] > whole * 0.8 && e[0][7] < 2e-4 && e[0][11] < 2e-4, "%.4f the first second of it, %.5f the eighth, %.5f the twelfth", e[0][0], e[0][7], e[0][11]);
        for (i = 1; i < 24; i++)                            /* a sixth of the whole a second is even */
            step &= g[i] <= g[i - 1] + 0.01 && g[i - 1] - g[i] < 0.2;
        ok(".. a tail from -30 to -70 dBFS takes it down with it, evenly", step && g[8] > 0.99 && fabs(g[12] - 0.58) < 0.06 && g[18] < 1e-3,
           "at -30 %.2f of it; -46 %.2f, -48 %.2f, -50 %.2f, -52 %.2f, -54 %.2f, -56 %.2f, -58 %.2f, -60 %.2f, -62 %.2f, -66 %.2f", g[0], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15], g[16], g[18]);
        ok(".. a quiet passage at -45 dBFS keeps it whole", fabs(db(e[2][3], whole)) < 2 && fabs(db(e[2][11], whole)) < 2, "%.4f, then %.4f; loud %.4f", e[2][3], e[2][11], whole);
    }
    for (k = 0; k < 2; k++) {                           /* JUNE's chorus hisses for ever: on the master CASSETTE's crackle stops all the same */
        double e[2] = { 0, 0 };
        int b2;
        w_new(), w_engine(1, EN_JUNE, 0);
        K(FC_STRIP_FX, -1, -1, -1, 2, 0, IN_ECF + 13, 0);
        K(FC_PARAM_SET, 0, -1, DV_SFX(2, 0), 3, -1, 0, 1), K(FC_PARAM_SET, 0, -1, DV_SFX(2, 0), 2, -1, 0, 0);
        w_set(1, DV_SOUND, JU_CHORUS, 1), w_set(1, DV_SOUND, JU_R, 0);
        if (k) K(FC_PAD, 1, -1, -1, 60, 100, 0, 0);
        for (b2 = 0; b2 < 345; b2++) w_render(128);
        if (k) K(FC_PAD, 1, -1, -1, 60, 0, 0, 0);
        for (b2 = 0; b2 < 345 * 12; b2++) {             /* the third second, and from the eighth to the twelfth */
            const float *o = w_render(128);
            const int w = b2 >= 345 * 1 && b2 < 345 * 2 ? 0 : b2 >= 345 * 8 ? 1 : -1;
            for (i = 0; i < 256 && w >= 0; i++) e[w] = fmax(e[w], fabs(o[i]));
        }
        ok(k ? ".. under JUNE's hiss, a note played and gone, no click is left" : ".. under JUNE's hiss with no note played there is no click", (k ? e[0] > 0.01 : e[0] < 0.002) && e[1] < 0.002 && e[1] > 1e-6,
           "peaks %.5f, later %.6f", e[0], e[1]);
    }
    for (k = 0; k < 3; k++) {                           /* in the engine: on a track, on return A, on the master */
        static const char *const AT[] = { "a track", "a return", "the master" };
        double e[3] = { 0, 0, 0 };
        int b2;
        w_new();
        if (k == 0) w_insadd(1, -1, IN_ECF + 13);
        if (k == 1) K(FC_RETURN_SET, -1, -1, -1, 0, FD_RET_INS + IN_ECF + 13, 0, 0), w_set(1, DV_MIX, MX_S1, 0.8f);
        if (k == 2) K(FC_STRIP_FX, -1, -1, -1, 2, 0, IN_ECF + 13, 0);
        if (k == 0) w_set(1, DV_INS1, 3, 1);
        else K(FC_PARAM_SET, 0, -1, k == 1 ? DV_RETA : DV_SFX(2, 0), 3, -1, 0, 1);
        K(FC_PAD, 1, -1, -1, 48, 100, 0, 0);
        for (b2 = 0; b2 < 345; b2++) w_render(128);
        K(FC_PAD, 1, -1, -1, 48, 0, 0, 0);
        for (b2 = 0; b2 < 345 * 12; b2++) {             /* twelve seconds: the third, the last two */
            const float *o = w_render(128);
            const int w = b2 >= 345 * 2 && b2 < 345 * 3 ? 0 : b2 >= 345 * 10 ? 1 : 2;
            for (i = 0; i < 256; i++) e[w] = fmax(e[w], fabs(o[i]));
        }
        ok(".. it goes quiet by itself wherever it sits", e[0] > 1e-3 && e[1] == 0, "on %s: %.4f in the third second after the note, %.2g in the last two of twelve", AT[k], e[0], e[1]);
    }
    w_new();
    /* the effect asleep, and HISS turned to ALWAYS: it hisses, with nothing in */
    silence(), defaults(13), run(0, S(2)), a = peak(OL, S(1), S(2)), PV[7] = 0, run(S(2), S(4)), b = rms(OL, S(3), S(4));
    ok(".. and HISS turned from GATE to ALWAYS in silence hisses at once", a == 0 && b > 1e-4, "%.2g, then %.5f", a, b);
}

/* 7. MOTION's SPREAD and FREE */
static double dip(const float *a, int from, int to)     /* where the level is least, in seconds */
{
    double least = 9;
    int i, at = from;
    for (i = from; i + 128 < to; i += 16)
        if (peak(a, i, i + 128) < least)
            least = peak(a, i, i + 128), at = i + 64;
    return at / SR;
}
static void motion(void)
{
    double l, r, t0, t1, hz;
    defaults(14), PV[1] = 8, PV[2] = 1, PV[3] = 0, PV[6] = 1;    /* a beat a cycle (half a second), TREMOLO full, SPREAD 100 % */
    sines(1000, 0.5, 1000, 0.5, 0, N), run(0, S(3));
    l = dip(OL, S(2), S(2.5)), r = dip(OR, S(2), S(2.5));
    r = fmod(r - l + 0.5, 0.5);
    ok("MOTION's SPREAD at 100 % puts the right side's cycle half of one behind", fabs(r - 0.25) < 0.01, "%.3f s apart in a cycle of 0.5 s", r);
    defaults(14), PV[1] = 8, PV[2] = 1, PV[3] = 0, PV[7] = 1, PV[8] = 0.5f;
    run(0, S(3));
    t0 = dip(OL, S(1), S(1) + S(0.5)), t1 = dip(OL, S(1) + S(0.45), S(1) + S(0.95));
    hz = 1 / (t1 - t0);
    ok("MOTION's FREE runs at RATE in Hz (as TREMOLO's: 0.2 to 24 along a curve)", fabs(hz / (0.2 * sqrt(120)) - 1) < 0.03, "RATE at half: %.2f Hz (%.2f asked)", hz, 0.2 * sqrt(120));
}

/* 8. RINGS out to 8 kHz, its feedback held under full */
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
static void rings(void)
{
    double f, p0, p1;
    int i;
    defaults(15), PV[1] = 1, PV[4] = 1, PV[5] = 1;     /* FREQ at the top, TONE open, MIX 100 % */
    for (i = 0; i < N; i++)
        IL[i] = IR[i] = 0.5f;
    run(0, S(1)), f = zero_hz(OL, S(0.5), S(1));
    ok("RINGS' FREQ runs out to 8 kHz", fabs(f / 8000 - 1) < 0.01, "at the top %.0f Hz (2000 before)", f);
    defaults(15), PV[3] = 0, PV[5] = 1, sines(300, 0.95, 300, 0.95, 0, N), run(0, S(2)), p0 = peak(OL, S(0.5), S(2));
    defaults(15), PV[3] = 1, PV[5] = 1, run(0, S(2)), p1 = peak(OL, S(0.5), S(2));
    ok("RINGS' FDBK at full stays under full level", p1 < 1, "a loud sound's peak: %.3f without it, %.3f at full", p0, p1);
}

/* 9. DESTROY's AUTO */
static void destroy(void)
{
    double lo = 99, hi = -99, olo = 99, ohi = -99;
    int k, a;
    for (a = 0; a < 2; a++)
        for (k = 0; k <= 4; k++) {
            double v;
            defaults(4), PV[3] = k / 4.0f, PV[9] = (float)a;
            sines(440, 0.25, 440, 0.25, 0, N), run(0, S(1));
            v = db(rms(OL, S(0.5), S(1)), rms(IL, S(0.5), S(1)));
            if (a)
                lo = fmin(lo, v), hi = fmax(hi, v);
            else
                olo = fmin(olo, v), ohi = fmax(ohi, v);
        }
    ok("DESTROY's AUTO keeps its level as DRIVE goes 0 to 100 %", hi - lo < 4 && fabs(hi) < 4 && fabs(lo) < 4, "%.1f to %+.1f dB against the input (AUTO off: %+.1f to %+.1f)", lo, hi, olo, ohi);
}

/* 10. an old project's values, read back */
static float ins_after_load(const char *txt)
{
    const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    char *copy = strdup(txt);
    fd_cmd_apply(&kk, copy, (int)strlen(copy), &r);
    free(copy);
    return 0;
}
static char *as_old(int k, const float *vals, int n)    /* a project holding one of them, version 1, with these values (-1: not written) */
{
    static char out[1 << 16];
    char *txt, *at, p[400] = "";
    char find[40];
    int i;
    w_new(), w_insadd(1, -1, IN_ECF + k);
    txt = w_save();
    snprintf(find, sizeof find, "\"type\":%d,\"ver\":", 80 + k);
    at = txt ? strstr(txt, find) : 0;
    if (!at)
        return 0;
    for (i = 0; i < n; i++)
        if (vals[i] >= 0)
            snprintf(p + strlen(p), sizeof p - strlen(p), "%s\"%d\":%.9g", p[0] ? "," : "", i, vals[i]);
    {   /* the version made 1, and "p" put back with the old values only */
        const char *ver = at + strlen(find), *pp = strstr(ver, "\"p\":{"), *pend = pp ? strchr(pp, '}') : 0;
        if (!pp || !pend)
            return 0;
        snprintf(out, sizeof out, "%.*s1%.*s\"p\":{%s}%s", (int)(ver - txt), txt, (int)(pp - (ver + 1)), ver + 1, p, pend + 1);
    }
    return out;
}
static void old_projects(void)
{
    static const float BH[7] = { 0.5f, 0.2f, 0.2f, 0.1f, 0.5f, 0.1f, 0.6f }, PH[6] = { 0.3f, 0.3f, 0.5f, 6, 0.2f, -1 };
    static const float RG[6] = { 0, 0.9f, 0.5f, 0, 0.8f, 1 };
    float want, got[6];
    double hz;
    char *t;
    int i;
    t = as_old(6, BH, 7);
    ins_after_load(t ? t : "");
    got[0] = P.t[1].insp[0][1], got[1] = P.t[1].insp[0][7];
    want = ECF_GRAV_SHORT + (1 - ECF_GRAV_SHORT) * 0.2f;
    ok("an old BLACKHOLE's GRAVITY moves up past the short end and keeps its sound", t && P.t[1].ins[0] == IN_ECF + 6 && fabsf(got[0] - want) < 1e-6f && got[1] == 0,
       "20 %% then is %.2f now, CROSS %.0f", got[0], got[1]);
    t = as_old(9, PH, 6);
    ins_after_load(t ? t : "");
    got[0] = P.t[1].insp[0][3], got[1] = P.t[1].insp[0][5];
    ok("an old PHASER: 7 stages are 8 now, and one that kept no MIX keeps its 50 %", t && got[0] == 3 && got[1] == 0.5f, "STAGES %.0f, MIX %.2f", got[0], got[1]);
    t = as_old(15, RG, 6);
    ins_after_load(t ? t : "");
    defaults(15);
    for (i = 0; i < 6; i++)
        PV[i] = P.t[1].insp[0][i];
    for (i = 0; i < N; i++)
        IL[i] = IR[i] = 0.5f;
    run(0, S(1)), hz = zero_hz(OL, S(0.5), S(1));
    want = (float)pow(2000, (0.8 - 0.001) / 0.999);    /* what 90 % (+0.8) was then, in Hz */
    ok("an old RINGS keeps its FREQ in Hz", fabs(hz / want - 1) < 0.002, "%.1f Hz (%.1f then)", hz, want);
    {
        static const float D[9] = { 0, 0, 0, 0.5f, 0, 0, 1, 0.5f, 1 }, C[7] = { 0.2f, 0.1f, 0.1f, 0, 0, 0.6f, 1 };
        t = as_old(4, D, 9), ins_after_load(t ? t : ""), got[0] = P.t[1].insp[0][9];
        t = as_old(13, C, 7), ins_after_load(t ? t : ""), got[1] = P.t[1].insp[0][7];
        w_new(), w_insadd(1, -1, IN_ECF + 4), w_insadd(1, -1, IN_ECF + 13);
        ok("an old DESTROY has AUTO off and an old CASSETTE hisses ALWAYS; new ones come with AUTO on and GATE", got[0] == 0 && got[1] == 0 && P.t[1].insp[0][9] == 1 && P.t[1].insp[1][7] == 1,
           "old %.0f and %.0f, new %.0f and %.0f", got[0], got[1], P.t[1].insp[0][9], P.t[1].insp[1][7]);
    }
}

int main(void)
{
    w_new();
    freeze();
    tape();
    catverb();
    blackhole();
    sweeps();
    cassette();
    crackles();
    motion();
    rings();
    destroy();
    old_projects();
    printf(failed ? "ecfx-test: %d failed\n" : "ecfx-test: all passed\n", failed);
    return failed != 0;
}
