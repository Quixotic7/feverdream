/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Can FM TONE play FM's sounds the same? Each of FM's five sounds (core/model.c FM_INIT) is turned into the nearest
 * FM TONE sound this tool can make, then both are played at C2, C4 and C6, velocities 100 and 40, 1.0 s held and
 * 0.5 s let go, on each instrument's own calls with a state of its own (as tools/insttest.c own()), and the two are
 * compared, mono (L + R):
 *
 *   time   10 log10( sum (fm - tone)^2 / sum fm^2 ), the same start sample, the whole 1.5 s
 *   spec   the same on magnitude spectra: Hann windows of 2048 at seven places (attack, body, release), the
 *          difference of |FFT| against |FFT| of FM, summed over the windows. A difference of phase alone is not in it
 *
 * The goal asked: every sound at least 40 dB under on both, at every note and velocity. A line a sound: its worst
 * of the six on each measure, and where. Nothing is changed in the engine; nothing is heard. Exit 0 always.
 *
 * The conversion. FM is a carrier with two modulators side by side on it: M1 (RATIO, FINE, INDEX, FEEDBACK, the
 * index envelope) and M2 (RATIO 2, INDEX 2, the index envelope squared). FM TONE's algorithm 1 is the same shape:
 * A (with feedback) into C, and B1 into C (B2 into B1, held silent by B LEV <= 43), MIX all X (C alone heard). So:
 * A = M1, B1 = M2, ENV A = the index envelope, ENV B = its square, FM TONE's amp envelope = FM's by the nearest
 * times in quad_times.h; an index of b radians is an operator level of b / 4 pi (QM: full level is two turns). The
 * amp's velocity, which FM TONE fixes at half, and M2 having none in FM, are made up with two modulation slots
 * (VEL -> LEVEL, VEL -> B LEV); FM's vibrato is LFO 1 on PITCH. Then a small search per sound (coordinate descent
 * over the levels, the envelopes' steps, feedback, velocity and key scaling, the slots' depths) brings the mean of
 * the two measures down.
 *
 *   fd-fmtonetest            the table
 *   fd-fmtonetest -v         .. and each sound's values before and after the search, and all six renders */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "tone.h"
#include "third_party/fmtone/voice/quad/quad_voice.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-const-variable"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
#include "third_party/fmtone/voice/quad/quad_times.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern const fd_inclass E_FM, E_TONE;

#define SR 44100.0
#define BLK 64
#define NHELD (689 * BLK)               /* 1.0 s */
#define NREL (344 * BLK)                /* 0.5 s */
#define NT (NHELD + NREL)
#define NR 6                            /* renders a sound: three notes, two velocities */
static const int KEYS[3] = { 36, 60, 84 }, VELS[2] = { 100, 40 };
static const char *const KEYN[3] = { "C2", "C4", "C6" };

/* (eng_quad.c's own numbers, not in its header: the LFO / modulation destinations, the waves, the trigger modes) */
enum { QD_PITCH_ = 1, QD_ALEV_ = 15, QD_BLEV_ = 16, QD_LEVEL_ = 38 };
enum { QW_SINE_ = 1, QT_TRIG_ = 1, QMULT_F8 = 15 };

/* ------------------------------------------------------------------ playing */
static void play(const fd_inclass *c, const float *vals, int key, int vel, float *out)
{
    const fd_inctx x = { FD_SR, 120, 0, vals, { 0, 0 }, 0, 0 };
    const fd_noteon q = { key, vel, 0, 0, 0, 0 };
    void *st = calloc(1, c->state_size);
    float l[BLK], r[BLK];
    int n, i;
    c->note_on(st, &x, &q);
    for (n = 0; n < NT; n += BLK) {
        if (n == NHELD)
            c->note_off(st, &x, key);
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        c->render(st, &x, l, r, BLK);
        for (i = 0; i < BLK; i++)
            out[n + i] = l[i] + r[i];
    }
    free(st);
}

/* ------------------------------------------------------------------ measuring */
#define NF 2048
static void fft(double *re, double *im)
{
    int i, j, len;
    for (i = 1, j = 0; i < NF; i++) {
        int bit = NF >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i];
            re[i] = re[j], re[j] = t, t = im[i], im[i] = im[j], im[j] = t;
        }
    }
    for (len = 2; len <= NF; len <<= 1) {
        const double a = -2 * M_PI / len, wr = cos(a), wi = sin(a);
        for (i = 0; i < NF; i += len) {
            double cr = 1, ci = 0;
            for (j = 0; j < len / 2; j++) {
                const double ur = re[i + j], ui = im[i + j];
                const double vr = re[i + j + len / 2] * cr - im[i + j + len / 2] * ci, vi = re[i + j + len / 2] * ci + im[i + j + len / 2] * cr;
                const double nr = cr * wr - ci * wi;
                re[i + j] = ur + vr, im[i + j] = ui + vi, re[i + j + len / 2] = ur - vr, im[i + j + len / 2] = ui - vi;
                ci = cr * wi + ci * wr, cr = nr;
            }
        }
    }
}
static double time_db(const float *a, const float *b)
{
    double e = 0, s = 0;
    int i;
    for (i = 0; i < NT; i++)
        e += (double)(a[i] - b[i]) * (a[i] - b[i]), s += (double)a[i] * a[i];
    return 10 * log10((e + 1e-30) / (s + 1e-30));
}
static const int WAT[7] = { 0, 2048, 8192, 22050, NHELD - NF, NHELD, NHELD + 6144 };
static double spec_db(const float *a, const float *b)
{
    static double ar[NF], ai[NF], br[NF], bi[NF];
    double e = 0, s = 0;
    int w, i;
    for (w = 0; w < 7; w++) {
        for (i = 0; i < NF; i++) {
            const double h = 0.5 - 0.5 * cos(2 * M_PI * i / NF);
            ar[i] = a[WAT[w] + i] * h, br[i] = b[WAT[w] + i] * h, ai[i] = bi[i] = 0;
        }
        fft(ar, ai), fft(br, bi);
        for (i = 1; i < NF / 2; i++) {
            const double ma = hypot(ar[i], ai[i]), mb = hypot(br[i], bi[i]);
            e += (ma - mb) * (ma - mb), s += ma * ma;
        }
    }
    return 10 * log10((e + 1e-30) / (s + 1e-30));
}

/* ------------------------------------------------------------------ FM TONE's values: whole numbers, as the engine counts them */
static int16_t MN[TN_NP], MX[TN_NP];
static void kept(const int16_t *p, float *v)          /* as the engine keeps them (tone.c tn_kept) */
{
    int i;
    memset(v, 0, sizeof(float) * FD_NINSTV);
    for (i = 0; i < TN_NP; i++)
        v[i] = MX[i] - MN[i] + 1 > 255 ? (float)(p[i] - MN[i]) / (float)(MX[i] - MN[i]) : (float)p[i];
}
static int nearest(const uint32_t *tab, int n, double want)   /* the step of a time table nearest a per-tick figure, by ratio */
{
    int i, b = 0;
    for (i = 1; i < n; i++)
        if (fabs(log((double)tab[i] / want)) < fabs(log((double)tab[b] / want)))
            b = i;
    return b;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }
static double coef(double ms) { return 1.0 - exp(-3.0 / (ms * 0.001 * SR)); }            /* synths.c env_coef */
static double per_tick(double c, double k) { return (1.0 - pow(1.0 - c, 32.0 * k)) * 16777216.0; }   /* a per-sample share, over a tick (k times as fast) */
static int rcb(float r) { return r < 1 ? (int)lroundf(r * 4) - 1 : (int)lroundf(r) + 2; }   /* QUAD_RCB: 0.25 0.5 0.75 1 2 .. 16 */
static int32_t fbq(int32_t f) { return (f * 4237 + ((f * f * 537) >> 6)) >> 5; }         /* eng_quad.c quad_fbq */

static const float RATIO[13] = { 0.5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14 };   /* synths.c */

/* FM's values (FM_*, 0..1 as kept) -> an FM TONE patch, by structure alone */
static void convert(const float *f, int16_t *p)
{
    const float r1 = RATIO[clampi((int)f[FM_RATIO], 0, 12)], r2 = RATIO[clampi((int)f[FM_RATIO2], 0, 12)];
    const double cents = (f[FM_FINE] * 2 - 1) * 50.0;
    const double idx = f[FM_INDEX] * f[FM_INDEX] * 9.0, idx2 = f[FM_INDEX2] * f[FM_INDEX2] * 6.0;
    const double ia = f[FM_IENV], is = f[FM_ISUS], id = coef(expmap(5, 6000, f[FM_IDEC]));
    int i, best;
    qd_quad_preset_patch(0, p);                     /* INIT, then: */
    p[QD_QP_ALGO] = 1, p[QD_QP_MIX] = -64;          /* A (fb) > C, B2 > B1 > C; C alone heard */
    p[QD_QP_RC] = 3, p[QD_QP_OFSC] = 0;             /* C 1.00 */
    p[QD_QP_RA] = (int16_t)clampi((int)lroundf(r1 * 4) - 1, 0, 63);
    p[QD_QP_OFSA] = (int16_t)clampi((int)lround(r1 * (pow(2.0, cents / 1200) - 1) * 100), -100, 100);
    p[QD_QP_RB1] = (int16_t)rcb(r2), p[QD_QP_RB2] = 3, p[QD_QP_OFSB1] = 0;
    p[QD_QP_HARM] = 0, p[QD_QP_DTUN] = 0, p[QD_QP_PHRT] = 1;
    /* feedback: FM's phase is 1.4 FB x its averaged last output; FM TONE's fbq x 2 pi / 16384 x the mean of its last two */
    for (best = 0, i = 1; i < 128; i++)
        if (fabs(fbq((i * 120 + 63) / 127) * 2 * M_PI / 16384 - 1.4 * f[FM_FB]) < fabs(fbq((best * 120 + 63) / 127) * 2 * M_PI / 16384 - 1.4 * f[FM_FB]))
            best = i;
    p[QD_QP_FDBK] = (int16_t)best;
    /* M1: level (ALEV / 127)^2 = index / 4 pi; ENV A from 1 to the index envelope's rest, at its speed */
    p[QD_QP_ALEV] = (int16_t)clampi((int)lround(127 * sqrt(idx / (4 * M_PI))), 0, 127);
    p[QD_QP_AATK] = 0, p[QD_QP_ADLY] = 0;
    p[QD_QP_ADEC] = (int16_t)nearest(QUAD_T_ODEC, 127, per_tick(id, 1));
    p[QD_QP_AEND] = (int16_t)clampi((int)lround(128 * (1 - ia + ia * is)), 0, 127);
    /* M2: B LEV <= 43 is B1's share alone (B2 silent), level (BLEV / 43)^2; ENV B the index envelope squared */
    p[QD_QP_BLEV] = (int16_t)clampi((int)lround(43 * sqrt(idx2 / (4 * M_PI))), 0, 43);
    p[QD_QP_BATK] = 0, p[QD_QP_BDLY] = 0;
    p[QD_QP_BDEC] = (int16_t)nearest(QUAD_T_ODEC, 127, per_tick(id, 2));
    p[QD_QP_BEND] = (int16_t)clampi((int)lround(128 * is * is), 0, 127);
    p[QD_QP_VEL] = (int16_t)lroundf(f[FM_VELIDX] * 127);   /* FM TONE's VEL: the operators' level x (1 - VEL (1 - v)), as FM's index */
    p[QD_QP_AKEY] = p[QD_QP_B1KEY] = p[QD_QP_B2KEY] = 0;
    /* the amp: FM's attack reaches 1 at ln 6 / 3 of its time; decay and release by their per-tick share */
    p[QD_QP_EATK] = (int16_t)nearest(QUAD_T_AATK, 128, 16777216.0 * 0.7256 / (expmap(1, 8000, f[FM_AA]) * log(6.0) / 3));
    p[QD_QP_EDEC] = (int16_t)(f[FM_AS] >= 0.999f ? 127 : nearest(QUAD_T_ADEC, 127, per_tick(coef(expmap(1, 8000, f[FM_AD])), 1)));
    p[QD_QP_ESUS] = (int16_t)clampi((int)lround(128 * f[FM_AS]), 0, 127);
    p[QD_QP_EREL] = (int16_t)nearest(QUAD_T_ADEC, 127, per_tick(coef(expmap(1, 8000, f[FM_AR])), 1));
    p[QD_QP_AMOD] = 0;
    /* the level: FM's LEVEL^2 x 0.8 against FM TONE's (2 LEVEL^2 / 32768) x 0.6 x 24000 / 32768 (tone.c TN_GAIN) */
    p[QD_QP_LEVEL] = (int16_t)clampi((int)lround(sqrt(f[FM_LEVEL] * f[FM_LEVEL] * 0.8 / (0.6 * 24000.0 / 32768 / 16384))), 0, 127);
    /* the amp's velocity: FM TONE's is 1 - (1 - v) / 2; FM's 1 - VEL (1 - v): a slot VEL -> LEVEL, its depth searched */
    p[QD_QP_MOD(0, QD_QM_SRC)] = QD_MS_VEL, p[QD_QP_MOD(0, QD_QM_DST)] = QD_LEVEL_, p[QD_QP_MOD(0, QD_QM_DEPTH)] = 0;
    /* M2 has no velocity in FM; FM TONE's VEL scales B1 too: a slot VEL -> B LEV to undo it, its depth searched */
    p[QD_QP_MOD(1, QD_QM_SRC)] = QD_MS_VEL, p[QD_QP_MOD(1, QD_QM_DST)] = QD_BLEV_, p[QD_QP_MOD(1, QD_QM_DEPTH)] = 0;
    /* no filter, no base-width, no drive */
    p[QD_QP_FTYPE] = 0, p[QD_QP_FDEPTH] = 0, p[QD_QP_BASE] = 0, p[QD_QP_WIDTH] = 127, p[QD_QP_DRIVE] = 0;
    p[QD_QP_BITS] = 0, p[QD_QP_SRR] = 0;
    for (i = 0; i < 3; i++)
        p[QD_QP_LFO(i, QD_QL_DEPTH)] = 0, p[QD_QP_LFO(i, QD_QL_DEST)] = 0;
    if (f[FM_LPITCH] > 0) {                         /* FM's vibrato: 2^(sin x LPITCH^2 / 2) octaves; LFO 1 on PITCH, 64.00 an octave */
        const double hz = expmap(0.1f, 12, f[FM_LRATE]);    /* F8: SPEED x 8 / 128 x 120 / 240 Hz */
        p[QD_QP_LFO(0, QD_QL_SPEED)] = (int16_t)clampi((int)lround(hz * 32 * 100), -6400, 6399);
        p[QD_QP_LFO(0, QD_QL_MULT)] = QMULT_F8, p[QD_QP_LFO(0, QD_QL_FADE)] = 0, p[QD_QP_LFO(0, QD_QL_DEST)] = QD_PITCH_;
        p[QD_QP_LFO(0, QD_QL_WAVE)] = QW_SINE_, p[QD_QP_LFO(0, QD_QL_PHASE)] = 0, p[QD_QP_LFO(0, QD_QL_TRIG)] = QT_TRIG_;
        p[QD_QP_LFO(0, QD_QL_DEPTH)] = (int16_t)clampi((int)lround(f[FM_LPITCH] * f[FM_LPITCH] * 0.5 * 6400), -6400, 6399);
    }
    p[QD_QP_UNI] = 1, p[QD_QP_VMODE] = 0, p[QD_QP_PORT] = 0;
}

/* ------------------------------------------------------------------ one sound: both played, both measured */
static float FMOUT[NR][NT], TNOUT[NT];
static double TD[NR], SD[NR];
static void render_fm(const float *f)
{
    static float v[FD_NINSTV];
    int k;
    memset(v, 0, sizeof v), memcpy(v, f, sizeof(float) * FM_NP);
    for (k = 0; k < NR; k++)
        play(&E_FM, v, KEYS[k / 2], VELS[k % 2], FMOUT[k]);
}
static double measure(const int16_t *p)              /* the six renders; the search's cost: the mean of both measures */
{
    static float v[FD_NINSTV];
    double c = 0;
    int k;
    kept(p, v);
    for (k = 0; k < NR; k++) {
        play(&E_TONE, v, KEYS[k / 2], VELS[k % 2], TNOUT);
        TD[k] = time_db(FMOUT[k], TNOUT), SD[k] = spec_db(FMOUT[k], TNOUT);
        c += (TD[k] + SD[k]) / (2 * NR);
    }
    return c;
}

/* the values the search moves, with their ranges */
static const struct { int id, lo, hi; } SV[] = {
    { QD_QP_LEVEL, 0, 127 }, { QD_QP_MOD(0, QD_QM_DEPTH), -127, 127 }, { QD_QP_ALEV, 0, 127 }, { QD_QP_AEND, 0, 127 },
    { QD_QP_ADEC, 0, 126 }, { QD_QP_BLEV, 0, 43 }, { QD_QP_BEND, 0, 127 }, { QD_QP_BDEC, 0, 126 },
    { QD_QP_MOD(1, QD_QM_DEPTH), -127, 127 }, { QD_QP_FDBK, 0, 127 }, { QD_QP_VEL, 0, 127 }, { QD_QP_AKEY, 0, 127 },
    { QD_QP_B1KEY, 0, 127 }, { QD_QP_EATK, 0, 127 }, { QD_QP_EDEC, 0, 127 }, { QD_QP_ESUS, 0, 127 }, { QD_QP_EREL, 0, 126 },
    { QD_QP_OFSA, -100, 100 },
};
#define NSV ((int)(sizeof SV / sizeof SV[0]))
static double search(int16_t *p)
{
    static const int STEP[] = { 8, 4, 2, 1 };
    double best = measure(p);
    int s, k, pass, moved;
    for (s = 0; s < 4; s++)
        for (pass = 0; pass < 4; pass++) {
            moved = 0;
            for (k = 0; k < NSV; k++) {
                const int id = SV[k].id;
                int dir;
                for (dir = -1; dir <= 1; dir += 2) {
                    int go = 1;
                    while (go) {
                        const int16_t was = p[id];
                        const int to = clampi(was + dir * STEP[s], SV[k].lo, SV[k].hi);
                        double c;
                        if (to == was)
                            break;
                        p[id] = (int16_t)to;
                        c = measure(p);
                        if (c < best - 1e-4)
                            best = c, moved = 1;
                        else
                            p[id] = was, go = 0;
                    }
                }
            }
            if (!moved)
                break;
        }
    return best;
}

static void show(const char *what, const int16_t *p)
{
    static const int ID[] = { QD_QP_ALGO, QD_QP_RA, QD_QP_OFSA, QD_QP_RB1, QD_QP_FDBK, QD_QP_ALEV, QD_QP_ADEC, QD_QP_AEND, QD_QP_BLEV, QD_QP_BDEC,
        QD_QP_BEND, QD_QP_VEL, QD_QP_AKEY, QD_QP_B1KEY, QD_QP_EATK, QD_QP_EDEC, QD_QP_ESUS, QD_QP_EREL, QD_QP_LEVEL,
        QD_QP_MOD(0, QD_QM_DEPTH), QD_QP_MOD(1, QD_QM_DEPTH), QD_QP_LFO(0, QD_QL_SPEED), QD_QP_LFO(0, QD_QL_DEPTH) };
    static const char *const NM[] = { "ALGO", "RA", "OFSA", "RB1", "FDBK", "ALEV", "ADEC", "AEND", "BLEV", "BDEC", "BEND", "VEL", "AKEY",
        "B1KEY", "EATK", "EDEC", "ESUS", "EREL", "LEVEL", "VEL>LEV", "VEL>BLEV", "L1SPD", "L1DEP" };
    int i;
    printf("    %-7s", what);
    for (i = 0; i < (int)(sizeof ID / sizeof ID[0]); i++)
        printf(" %s %d", NM[i], p[ID[i]]);
    printf("\n");
}

int main(int argc, char **argv)
{
    const int verbose = argc > 1 && !strcmp(argv[1], "-v");
    static fd_track t;
    int s, k, i;
    tn_setup();
    for (i = 0; i < TN_NP; i++) {
        int16_t df;
        qd_quad_value_range(i, &MN[i], &MX[i], &df);
    }
    printf("FM -> FM TONE: each FM sound against the nearest FM TONE sound made of it (structural mapping, then a\n"
           "coordinate-descent search on the mean of both measures). C2 C4 C6 x vel 100 40, 1.0 s held + 0.5 s release.\n"
           "Worst of the six renders, dB of the difference under the sound (goal: -40 or lower on both)\n\n");
    printf("%-8s %9s %-9s %9s %-9s %9s %9s\n", "sound", "time dB", "(at)", "spec dB", "(at)", "map time", "map spec");
    for (s = 0; s < 5; s++) {
        int16_t p0[TN_NP], p[TN_NP];
        double wt0 = -999, ws0 = -999, wt = -999, ws = -999;
        int at_t = 0, at_s = 0;
        char a1[16], a2[16];
        m_engine_set(&t, EN_FM, s);
        render_fm(t.synth);
        convert(t.synth, p0);
        memcpy(p, p0, sizeof p);
        measure(p0);
        for (k = 0; k < NR; k++)
            wt0 = TD[k] > wt0 ? TD[k] : wt0, ws0 = SD[k] > ws0 ? SD[k] : ws0;
        search(p);
        measure(p);
        for (k = 0; k < NR; k++) {
            if (TD[k] > wt)
                wt = TD[k], at_t = k;
            if (SD[k] > ws)
                ws = SD[k], at_s = k;
        }
        snprintf(a1, sizeof a1, "%s v%d", KEYN[at_t / 2], VELS[at_t % 2]);
        snprintf(a2, sizeof a2, "%s v%d", KEYN[at_s / 2], VELS[at_s % 2]);
        printf("%-8s %9.1f %-9s %9.1f %-9s %9.1f %9.1f\n", m_preset_name(EN_FM, s), wt, a1, ws, a2, wt0, ws0);
        if (verbose) {
            show("mapped", p0);
            show("found", p);
            for (k = 0; k < NR; k++)
                printf("    %s v%-3d time %6.1f  spec %6.1f\n", KEYN[k / 2], VELS[k % 2], TD[k], SD[k]);
        }
        fflush(stdout);
    }
    printf("\n(time: same start sample, whole render; spec: |FFT| differences over 7 Hann windows of 2048.\n"
           " 'map' columns: the structural mapping before the search.)\n");
    return 0;
}
