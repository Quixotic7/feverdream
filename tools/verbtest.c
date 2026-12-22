/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* REVERB's rooms (core/verb.c, core/fx.c rvb_run; docs/M0-AUDIT.md 780): how long each takes to die away, where its
 * sound comes from, what a turned knob leaves in it, and what becomes of a project from before them. The effect is run
 * alone on sounds made here; nothing is heard. That every old project still sounds as it did, to the bit, is
 * tools/golden.c's to say (v1reverb and the others). */
#define _GNU_SOURCE
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "../core/device.h"

static int failed;
static void ok(const char *name, int pass, const char *fmt, ...)
{
    char d[300] = "";
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    printf("%s %s  %s\n", pass ? "ok  " : "FAIL", name, d);
    failed += !pass;
}
#define SR 44100.0
#define N (44100 * 14)
#define S(sec) ((int)((sec) * SR))
static float IL[N], IR[N], OL[N], OR[N], KL[N], KR[N], PV[FD_INSP];
static double ST_[1 << 18];
static const fd_fxclass *KC;
static const char *const ROOM[] = { "HALL", "ROOM", "PLATE", "CHAMBER", "STUDIO", "CLOUD", "CLASSIC" };

static float lg(double x, double lo, double hi) { return (float)(log(x / lo) / log(hi / lo)); }
static void fresh(void) { memset(ST_, 0, sizeof ST_); }
static void come(int mode, double sec)                  /* a REVERB as it comes, only the room heard */
{
    KC = fx_class(IN_REVERB);
    dev_defaults(dev_insert(IN_REVERB), PV, FD_INSP);
    PV[RVB_MODE] = (float)mode, PV[RVB_WET] = 1;
    if (sec > 0) PV[RVB_DECAY] = lg(sec, 0.2, 12);
    fresh();
}
static void plain(void) { PV[RVB_DAMP] = 0, PV[RVB_BASS] = lg(100, 40, 160), PV[RVB_LOCUT] = 0, PV[RVB_HICUT] = 1, PV[RVB_MOD] = 0; }      /* every pitch dies alike */
static void run(int from, int to)
{
    int i;
    for (i = from; i < to; i += 64) {
        const int n = to - i < 64 ? to - i : 64;
        const fd_fxctx x = { .rate = 44100, .bpm = 120, .beats = i / SR * 2 };
        memcpy(OL + i, IL + i, sizeof(float) * (size_t)n), memcpy(OR + i, IR + i, sizeof(float) * (size_t)n);
        KC->process(ST_, PV, &x, OL + i, OR + i, n);
    }
}
static void quiet(void) { memset(IL, 0, sizeof IL), memset(IR, 0, sizeof IR); }
static void hit(double l, double r) { quiet(), IL[64] = (float)l, IR[64] = (float)r; }
static uint32_t g_rng = 12345;
static float rnd(void) { g_rng = g_rng * 1664525u + 1013904223u; return (float)(g_rng >> 8) / 16777216.0f * 2 - 1; }
static void burst(double sec, double a) { int i; quiet(); for (i = 0; i < S(sec); i++) IL[i] = (float)(a * rnd()), IR[i] = (float)(a * rnd()); }
static void tone(double hz, double a) { int i; for (i = 0; i < N; i++) IL[i] = IR[i] = (float)(a * sin(2 * M_PI * hz * i / SR)); }
static double rms(const float *a, int from, int to) { double s = 0; int i; for (i = from; i < to; i++) s += (double)a[i] * a[i]; return sqrt(s / (to - from)); }
static double most(const float *a, int from, int to) { double m = 0; int i; for (i = from; i < to; i++) m = fabs(a[i]) > m ? fabs(a[i]) : m; return m; }
static double db(double a, double b) { return 20 * log10((a + 1e-12) / (b + 1e-12)); }
static void band(const float *in, double *out, int n, double hz, double q)      /* a band round hz, twice through */
{
    const double w = 2 * M_PI * hz / SR, al = sin(w) / (2 * q), a0 = 1 + al, a1 = -2 * cos(w) / a0, a2 = (1 - al) / a0, b = al / a0;
    int k, i;
    for (i = 0; i < n; i++) out[i] = in[i];
    for (k = 0; k < 2; k++) {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (i = 0; i < n; i++) {
            const double x = out[i], y = b * (x - x2) - a1 * y1 - a2 * y2;
            x2 = x1, x1 = x, y2 = y1, y1 = y, out[i] = y;
        }
    }
}
/* how long the band round hz takes to fall by 60 dB: a line fitted from 5 to 35 dB down the energy still to come (Schroeder) */
static double t60(const float *a, double hz)
{
    static double b[N];
    double sum = 0, top, sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
    int i;
    band(a, b, N, hz, 1.4);
    for (i = N - 1; i >= 0; i--) sum += b[i] * b[i], b[i] = sum;
    top = b[0];
    for (i = 0; i < N; i += 32) {
        const double e = 10 * log10(b[i] / top + 1e-30), t = i / SR;
        if (e < -5 && e > -35) sx += t, sy += e, sxx += t * t, sxy += t * e, n++;
    }
    return n < 3 ? 0 : -60 / ((n * sxy - sx * sy) / (n * sxx - sx * sx));
}
/* what lies over 6 kHz in a sound that has nothing there: the loudest of it, under the sound itself */
static double click(int from, int to)
{
    const double k = exp(-2 * M_PI * 6000 / SR);
    double y[4] = { 0 }, x[4] = { 0 }, m = 0;
    int i, j;
    for (i = 0; i < to; i++) {
        double v = OL[i];
        for (j = 0; j < 4; j++) { const double o = k * (y[j] + v - x[j]); x[j] = v, y[j] = o, v = o; }
        if (i >= from && fabs(v) > m) m = fabs(v);
    }
    return db(m, rms(OL, from, to));
}

static void lengths(void)
{
    static const double T[3] = { 0.65, 2.2, 6.5 };
    char d[300];
    int m, k, at = 0;
    double worst = 0;
    for (m = 0; m < RVM_CLASSIC; m++)
        for (k = 0; k < 3; k++) {
            double t;
            come(m, T[k]), plain(), hit(1, 1), run(0, N), t = t60(OL, 1000);
            worst = fabs(t / T[k] - 1) > worst ? fabs(t / T[k] - 1) : worst;
            at += snprintf(d + at, sizeof d - (size_t)at, "%s%.2f", k ? " " : m ? ", " : "", t);
        }
    ok("DECAY is the time the middle takes to fall by 60 dB, in every room", worst < 0.15, "0.65, 2.2 and 6.5 s came out as %s: %.1f %% off at most (15 allowed)", d, worst * 100);
    come(0, 2.2), PV[RVB_LOCUT] = 0, PV[RVB_HICUT] = 1, hit(1, 1), run(0, N);
    {
        const double lo = t60(OL, 100), mid = t60(OL, 1000), hi = t60(OL, 9000);
        ok("as it comes the lows and the highs die sooner than the middle", lo < mid * 0.95 && hi < mid * 0.8, "%.2f s at 100 Hz, %.2f at 1 kHz, %.2f at 9 kHz", lo, mid, hi);
    }
    come(0, 2.2), PV[RVB_LOCUT] = 0, PV[RVB_BASS] = 1, hit(1, 1), run(0, N);
    ok("BASS at its top: the lows last longer than the middle", t60(OL, 100) > t60(OL, 1000) * 1.15, "%.2f s against %.2f", t60(OL, 100), t60(OL, 1000));
    {
        double a, b;
        come(0, 2.2), plain(), PV[RVB_SIZE] = 0, hit(1, 1), run(0, N), a = t60(OL, 1000);
        come(0, 2.2), plain(), PV[RVB_SIZE] = 1, hit(1, 1), run(0, N), b = t60(OL, 1000);
        ok("SIZE leaves the length alone", fabs(a / b - 1) < 0.08, "%.2f s in the smallest hall, %.2f in the largest", a, b);
    }
}
static void sides(void)
{
    double l, r, m, a, w0, w1;
    int i;
    come(0, 2.2), hit(1, 0), run(0, N);
    l = db(rms(OL, 0, S(0.08)), rms(OR, 0, S(0.08))), r = db(rms(OL, S(0.5), S(1.5)), rms(OR, S(0.5), S(1.5)));
    ok("a sound on the left has its room on the left, then all round", l > 5 && fabs(r) < 2, "%.1f dB to the left in the first 80 ms, %.1f later", l, r);
    come(0, 2.2), hit(1, 1), run(0, N), m = rms(OL, 0, S(2));
    come(0, 2.2), hit(1, -1), run(0, N), a = rms(OL, 0, S(2));
    ok("two sides against each other are heard as well as two alike", fabs(db(a, m)) < 4, "%.1f dB beside them", db(a, m));
    come(0, 2.2), hit(1, 1), run(0, N);
    for (i = 0; i < N; i++) KL[i] = (OL[i] + OR[i]) * 0.5f;
    ok("in mono the room is still there", db(rms(KL, 0, S(2)), rms(OL, 0, S(2))) > -5, "%.1f dB beside one side", db(rms(KL, 0, S(2)), rms(OL, 0, S(2))));
    come(0, 2.2), PV[RVB_WIDTH] = 0, burst(0.3, 0.3), run(0, S(2));
    for (i = 0; i < S(2); i++) KL[i] = OL[i] - OR[i];
    w0 = rms(KL, 0, S(2));
    come(0, 2.2), PV[RVB_WIDTH] = 1, burst(0.3, 0.3), run(0, S(2));
    for (i = 0; i < S(2); i++) KL[i] = OL[i] - OR[i];
    w1 = rms(KL, 0, S(2));
    ok("WIDTH: nothing between the sides at 0, more at 200 %", w0 < 1e-6 && w1 > 0.01, "%.2g and %.2g", w0, w1);
}
static void drywet(void)
{
    double a;
    int i, same = 1;
    come(0, 2.2), PV[RVB_WET] = 0, burst(2, 0.5), run(0, S(3));
    for (i = 0; i < S(3); i++) same &= OL[i] == IL[i] && OR[i] == IR[i];
    ok("DRY/WET 0: the sound itself, to the bit", same, "%d frames", S(3));
    come(0, 2.2), hit(1, 1), run(0, S(1));
    a = most(OL, 0, 64 + S(0.021));
    ok("DRY/WET 100: none of the sound itself, and PREDELAY's 22 ms are silent", a < 1e-6 && most(OL, 0, S(0.1)) > 0.01, "%.2g until then", a);
    {   /* as it comes on a track, and at each room's full */
        char d[200];
        int m, at = 0;
        double lo = 1e9, hi = -1e9;
        for (m = 0; m < RVM_CLASSIC; m++) {
            double g;
            come(m, 0), burst(6, 0.2), run(0, S(6)), g = db(rms(OL, S(4), S(6)), rms(IL, S(4), S(6)));
            lo = g < lo ? g : lo, hi = g > hi ? g : hi, at += snprintf(d + at, sizeof d - (size_t)at, "%s%s %.1f", m ? ", " : "", ROOM[m], g);
        }
        ok("the rooms are about as loud as each other", hi - lo < 9, "a held noise fully wet against itself, dB: %s", d);
        come(0, 0), PV[RVB_WET] = 0.14f, burst(6, 0.2), run(0, S(6)), a = db(rms(OL, S(4), S(6)), rms(IL, S(4), S(6)));
        ok("put on a track as it comes, it hardly makes it louder", a > 0 && a < 1.5, "%.2f dB (9 before the rooms)", a);
    }
}
static void turned(void)
{
    static const struct { int id; const char *n; double top; } K_[] = { { RVB_SIZE, "SIZE", -40 }, { RVB_DECAY, "DECAY", -40 }, { RVB_DAMP, "DAMP", -40 }, { RVB_PRE, "PREDELAY", -40 }, { RVB_LOCUT, "LOCUT", -40 }, { RVB_HICUT, "HICUT", -40 },
        { RVB_MOD, "MOD", -40 }, { RVB_BASS, "BASS", -40 }, { RVB_EARLY, "EARLY", -40 }, { RVB_DIFFUSE, "DIFFUSE", -40 }, { RVB_WIDTH, "WIDTH", -40 }, { RVB_WET, "DRY/WET", -40 }, { RVB_DUCK, "DUCK", -40 } };
    char d[300];
    int k, i, at = 0, bad = 0;
    tone(440, 0.3);
    for (i = 0; i < S(0.02); i++) IL[i] *= (float)i / S(0.02), IR[i] = IL[i];
    for (k = 0; k < (int)(sizeof K_ / sizeof K_[0]); k++) {
        double c;
        come(0, 2.2);
        for (i = 0; i < S(4); i += 64) {                /* up and down twice a second, by steps of a stretch as an automation lane's are */
            PV[K_[k].id] = 0.5f - 0.5f * (float)cos(2 * M_PI * 2 * i / SR);
            run(i, i + 64);
        }
        c = click(S(1), S(4)), bad += c > K_[k].top, at += snprintf(d + at, sizeof d - (size_t)at, "%s%s %.0f", k ? ", " : "", K_[k].n, c);
    }
    ok("turned under a held note nothing clicks", !bad, "over 6 kHz, dB: %s", d);
    come(0, 2.2);
    for (i = 0; i < S(6); i += 64) PV[RVB_MODE] = (float)((i / 6400) % RVM_CLASSIC), run(i, i + 64);
    ok("MODE turned through its rooms seven times a second does not click", click(S(1), S(6)) < -40, "%.0f dB", click(S(1), S(6)));
    come(0, 2.2), PV[RVB_WET] = 0.5f;
    for (i = 0; i < S(6); i += 64) PV[RVB_MODE] = (i / S(1)) & 1 ? RVM_CLASSIC : 0, run(i, i + 64);
    ok("nor to CLASSIC and back", click(S(1), S(6)) < -40, "%.0f dB", click(S(1), S(6)));
    {   /* CLASSIC reached from a room is the one a CLASSIC from the start is: nothing of the room is left in it */
        const int from = S(0.6);
        int j;
        quiet();
        for (i = from; i < from + S(0.2); i++) IL[i] = IR[i] = 0.3f * rnd();
        come(RVM_CLASSIC, 0), PV[RVB_MOD] = 0, run(0, S(3)), memcpy(KL, OL, sizeof KL), memcpy(KR, OR, sizeof KR);
        come(0, 0), PV[RVB_MOD] = 0;                    /* (MOD's turn begins when CLASSIC does) */
        for (j = 0; j < S(0.2); j++) IL[j] = 0.4f * rnd();
        run(0, 64 * 200), PV[RVB_MODE] = RVM_CLASSIC, run(64 * 200, S(3));
        for (i = from, j = 1; i < S(3); i++) j &= fabsf(OL[i] - KL[i]) < 1e-5f && fabsf(OR[i] - KR[i]) < 1e-5f;
        ok("CLASSIC come to from a room is CLASSIC, with nothing of the room left", j, "%.5f loud", rms(OL, from, S(3)));
    }
}
static void safe(void)
{
    static const double D[3][3] = { { 0, 1, 0 }, { 0, 1, 1 }, { 1, 0, 0.5 } };
    double top = 0, end = 0;
    int m, s, k, fine = 1, i;
    for (m = 0; m < RVM_CLASSIC; m++)
        for (s = 0; s < 2; s++)
            for (k = 0; k < 3; k++) {
                come(m, 12), PV[RVB_SIZE] = (float)s, PV[RVB_DAMP] = (float)D[k][0], PV[RVB_BASS] = (float)D[k][1], PV[RVB_EARLY] = (float)D[k][2];
                PV[RVB_MOD] = PV[RVB_DIFFUSE] = PV[RVB_WIDTH] = PV[RVB_HICUT] = 1, PV[RVB_LOCUT] = 0;
                burst(2, 0.7), run(0, N);
                top = most(OL, 0, N) > top ? most(OL, 0, N) : top, end = rms(OL, N - S(1), N) > end ? rms(OL, N - S(1), N) : end;
                for (i = 0; i < N; i++) fine &= OL[i] == OL[i] && OR[i] == OR[i];
            }
    ok("DECAY at its longest and every other value at an end: it dies away", fine && top < 12 && end < 0.2, "36 ways; the loudest %.1f, the last second %.3f at most", top, end);
    come(1, 0.2), hit(1, 1), run(0, N), end = most(OL, N - S(4), N);
    ok("silence comes of silence, exactly", end == 0, "%.2g", end);
    come(0, 2.2), burst(0.5, 0.5), IL[S(0.2)] = NAN, IR[S(0.3)] = NAN, run(0, S(3));
    burst(0.5, 0.5), run(0, S(3));
    for (i = S(0.1), fine = 1; i < S(3); i++) fine &= OL[i] == OL[i] && OR[i] == OR[i];
    ok("given something that is not a number it is itself again", fine && rms(OL, S(0.1), S(0.5)) > 0.001, "%.4f", rms(OL, S(0.1), S(0.5)));
    {
        double held, after, off, tail;
        come(0, 1.0), tone(300, 0.4);
        for (i = S(2); i < N; i++) IL[i] = IR[i] = 0;
        run(0, S(4)), off = rms(OL, S(1), S(2)), tail = rms(OL, S(2.6), S(2.8));
        come(0, 1.0), PV[RVB_DUCK] = 1, run(0, S(4)), held = rms(OL, S(1), S(2)), after = rms(OL, S(2.6), S(2.8));
        ok("DUCK holds the room down while the sound plays, and lets it up after", db(held, off) < -10 && db(after, tail) > -3, "%.1f dB while it plays, %.1f dB 0.7 s after", db(held, off), db(after, tail));
    }
}

static int load(int t, int a, const char *text)
{
    const fd_cmd k = { FC_PRESET_LOAD, 0, 0, (int16_t)t, -1, -1, -1, a, 0, 0, 0 };
    fd_reply r;
    return fd_cmd_apply(&k, text, (int)strlen(text), &r) ? r.result : -1000;
}
static void projects(void)
{
    static fd_project q, b;
    static char buf[1 << 18];
    FILE *f = fopen("tests/fixtures/reverb.v1.json", "rb");
    const size_t n = f ? fread(buf, 1, sizeof buf, f) : 0;
    size_t m = 0;
    char *s;
    int i, j, good;
    if (f) fclose(f);
    good = n && st_from_text(&q, buf, n);
    ok("a project from before the rooms opens with every REVERB in CLASSIC, its values as they were",
       good && q.t[1].insp[0][RVB_MODE] == RVM_CLASSIC && q.t[2].insp[0][RVB_MODE] == RVM_CLASSIC && q.retp[1][RVB_MODE] == RVM_CLASSIC && fabsf(q.t[1].insp[0][RVB_DECAY] - 0.8f) < 1e-4f
           && fabsf(q.t[1].insp[0][RVB_MOD] - 0.5f) < 1e-4f && q.t[2].insp[0][RVB_LOCUT] == 0 && q.t[2].insp[0][RVB_MOD] == 0 && fabsf(q.t[2].insp[0][RVB_WET] - 0.125f) < 1e-4f && q.retp[1][RVB_WET] == 1,
       "modes %.0f %.0f %.0f, DECAY %.2f", q.t[1].insp[0][RVB_MODE], q.t[2].insp[0][RVB_MODE], q.retp[1][RVB_MODE], q.t[1].insp[0][RVB_DECAY]);
    s = st_to_text(&q, &m), good = s && st_from_text(&b, s, m) && !memcmp(b.t[1].insp[0], q.t[1].insp[0], sizeof q.t[1].insp[0]) && !memcmp(b.retp[1], q.retp[1], sizeof q.retp[1]);
    ok("saved now and opened again it is the same, CLASSIC still", good && b.retp[1][RVB_MODE] == RVM_CLASSIC, "%zu bytes", m);
    free(s);
    w_init(), w_new();
    ok("a new project's return B is a HALL, fully wet, and nothing is sent to it", P.ret_ins[1] == IN_REVERB && P.retp[1][RVB_MODE] == RVM_HALL && P.retp[1][RVB_WET] == 1 && fabsf(P.retp[1][RVB_LOCUT] - 0.5617f) < 1e-4f && P.t[1].send[1] == 0,
       "DECAY %.4f", P.retp[1][RVB_DECAY]);
    w_insadd(1, 0, IN_REVERB);
    w_set(1, DV_INS1, RVB_MODE, RVM_ROOM);
    good = fabsf(P.t[1].insp[0][RVB_DECAY] - lg(0.65, 0.2, 12)) < 0.001f;
    w_set(1, DV_INS1, RVB_MODE, RVM_CLOUD), good &= fabsf(P.t[1].insp[0][RVB_DECAY] - lg(6.5, 0.2, 12)) < 0.001f;
    w_set(1, DV_INS1, RVB_DECAY, 0.4f), w_set(1, DV_INS1, RVB_MODE, RVM_PLATE);
    ok("a room brings its own length, and a DECAY set by hand is left alone", good && P.t[1].insp[0][RVB_DECAY] == 0.4f, "%.4f", P.t[1].insp[0][RVB_DECAY]);
    w_toggle(1, 0, 0, 60), K(FC_PARAM_SET, 1, 0, DV_INS1, RVB_MODE, 0, 0, RVM_HALL);
    ok("MODE locked on a step moves nothing else", P.t[1].insp[0][RVB_DECAY] == 0.4f && P.t[1].insp[0][RVB_MODE] == RVM_PLATE, "%.0f", P.t[1].insp[0][RVB_MODE]);
    for (i = 0, good = 1, j = dev_fx_preset_n(IN_REVERB); i < j; i++) {
        s = st_fx_preset_text(IN_REVERB, i, &m);
        good &= s && load(FD_NT + 1, 0, s) == 0 && P.retp[1][RVB_WET] == 1 && load(1, 0, s) == 0 && P.t[1].insp[0][RVB_WET] < 0.35f && P.t[1].insp[0][RVB_MODE] < RVM_CLASSIC;
        free(s);
    }
    ok("each factory preset opens on a track and on a return, where DRY/WET stays at 100", good && j == 10, "%d", j);
    s = st_fx_preset_text(IN_REVERB, 0, &m);            /* a preset a person saved before the rooms: the same text with version 1 and seven values */
    if (s) {
        char old[600], *v = strstr(s, "\"ver\":2"), *p7 = strstr(s, "\"p\":{");
        good = v && p7 && p7 - s < 300;
        if (good)
            v[6] = '1', snprintf(old, sizeof old, "%.*s\"p\":{\"0\":0.3,\"1\":0.8,\"2\":0.4,\"3\":0.2,\"4\":0.25,\"5\":0.1,\"6\":0.5}}}", (int)(p7 - s), s);
        good = good && load(1, 0, old) == 0;
        free(s);
        ok("a preset saved before the rooms opens as CLASSIC, its values as they were", good && P.t[1].insp[0][RVB_MODE] == RVM_CLASSIC && fabsf(P.t[1].insp[0][RVB_DECAY] - 0.8f) < 1e-4f && fabsf(P.t[1].insp[0][RVB_MOD] - 0.5f) < 1e-4f,
           "MODE %.0f, DECAY %.2f", P.t[1].insp[0][RVB_MODE], P.t[1].insp[0][RVB_DECAY]);
    }
    s = st_fx_preset_text(IN_REVERB, 0, &m), load(1, 0, s), free(s), dev_defaults(dev_insert(IN_REVERB), PV, FD_INSP);
    for (i = 0, good = 1; i < RVB_NP; i++) if (fabsf(P.t[1].insp[0][i] - PV[i]) > 0.0006f) good = 0, printf("     value %d: %.4f, %.4f as it comes\n", i, P.t[1].insp[0][i], PV[i]);
    ok("JUST ENOUGH is REVERB as it comes", good, "%d values", RVB_NP);
}

int main(void)
{
    lengths(), sides(), drywet(), turned(), safe(), projects();
    printf(failed ? "verb: %d FAILED\n" : "verb: all as it should be\n", failed);
    return failed != 0;
}
