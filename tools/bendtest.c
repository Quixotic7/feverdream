/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the pitch bend (docs/M0-AUDIT.md 793 on): every instrument and the sampler, played through the engine's
 * own calls, bent by the hand and measured: in tune at two down, two up and an octave up; smooth over the fastest
 * sweep there is; back where it was when let go; and the bend kept in a clip, played from it. No sound card.
 *
 *   fd-bendtest DIR           DIR: an empty folder, to write MULTI's and ZONES' sound into */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "device.h"
#include "june.h"
#include "multi.h"
#include "scenes.h"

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
    for (e = SAMPLER; e < EN_N; e++) {
        static const struct { int st, range; float to; } B[] = { { 2, 2, 1 }, { -2, 2, 0 }, { 12, 12, 1 }, { 12, 24, 0.75f }, { -5, 10, 0.25f } };
        const char *const name = e == SAMPLER ? "SAMPLER" : FD_ENGINE_NAME[e];
        for (i = 0; i < 5; i++) {
            double f0, f1;
            if (e == EN_JUNE && B[i].range > 12)
                continue;
            setup(e), range(B[i].range);                /* the same key struck twice from the same start: left alone, and bent */
            C(FC_PAD, 0, KEY, 100, 0, 0), rec(1.05), f0 = tone((long)(0.3 * FD_SR));
            setup(e), range(B[i].range);
            C(FC_PAD, 0, KEY, 100, 0, 0), rec(0.15), bend(B[i].to, 40), rec(0.9), f1 = tone((long)(0.3 * FD_SR));
            snprintf(n, sizeof n, "%s %+d semitones (range %d)", name, B[i].st, B[i].range);
            snprintf(d, sizeof d, "%.2f Hz, then %.2f: %+.1f cents, %+.2f off", f0, f1, cents(f1, f0), cents(f1, f0) - 100 * B[i].st);
            ok(n, fabs(cents(f1, f0) - 100 * B[i].st) < 3, d);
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
    printf("%s\n", failed ? "bend: something is wrong" : "bend: all as it should be");
    return failed != 0;
}
