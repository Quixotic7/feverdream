/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of QUARTET (docs/DEVICES-PLAN.md 5.2): four oscillators, paraphonic, semi-modular. Through the engine as the
 * page plays it: MONO, DUO and PARA, the octaves, the filters, what is joined inside with nothing plugged in and what a
 * cable does to it, the attenuators, an envelope looping, a lock on a cable's depth, every preset, a patch fed back on
 * itself, the project file. What comes out is measured. No sound card.
 *
 *   fd-quartettest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "quartet.h"

extern const fd_inclass E_QUARTET;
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
static const fd_param *par(int id) { return &r_type(DT_QUARTET)->dev->par[id]; }
static void set(int id, float real)         /* a value, as it is shown */
{
    const fd_param *p = par(id);
    float v = real;
    if (p->kind == K_CONT)
        v = p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
static void cable(int k, int src, int dst, float depth)
{
    w_set(1, DV_SOUND, QT_C0 + 3 * k, (float)src), w_set(1, DV_SOUND, QT_C0 + 3 * k + 1, (float)dst);
    w_set(1, DV_SOUND, QT_C0 + 3 * k + 2, (depth + 1) * 0.5f);
}
/* a plain sound to measure: oscillator 1 alone, a saw, the filters open, no delay, a held level */
static void plain(void)
{
    int c;
    w_engine(1, EN_QUARTET, 0);
    for (c = 0; c < QT_NCABLE; c++)                     /* (INIT's own cables, for velocity, out: a plain sound has none) */
        w_set(1, DV_SOUND, QT_C0 + 3 * c, 0), w_set(1, DV_SOUND, QT_C0 + 3 * c + 1, 0);
    set(QT_AT1, 0), set(QT_LEVEL, 0);
    set(QT_W1, QW_SAW), set(QT_M1, 80), set(QT_M2, 0), set(QT_M3, 0), set(QT_M4, 0), set(QT_MN, 0);
    set(QT_CUT, 18000), set(QT_RES, 0), set(QT_RES2, 0), set(QT_FENV, 0), set(QT_KEY, 0), set(QT_AS, 100), set(QT_AA, 1), set(QT_AR, 20), set(QT_DMIX, 0);
    set(QT_FMODE, QT_STEREO);                           /* (both low-pass and open: since 9.17 SERIES is a high-pass into a low-pass) */
}
/* how strong one frequency is between two times (Goertzel), as a level: what a sine of that size would be */
static double tone_at(double a, double z, double f)
{
    long i, ia = (long)(a * FD_SR), iz = (long)(z * FD_SR);
    double s1 = 0, s2 = 0, c = 2 * cos(2 * M_PI * f / FD_SR);
    if (iz > nout) iz = nout;
    for (i = ia; i < iz; i++) {
        const double s0 = OUT[i] + c * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return iz > ia ? 2 * sqrt(fabs(s1 * s1 + s2 * s2 - c * s1 * s2)) / (double)(iz - ia) : 0;
}
static double c4(int semis) { return 261.6256 * pow(2.0, semis / 12.0); }
static double cents(double f, double want) { return f > 0 ? 1200 * log2(f / want) : 9999; }

/* an old STEREO sound is as it was (9.17, SPACING: "add a test that loads an old STEREO preset and compares its render
 * with the old one"). First, before anything else has run: STEREO SPACE, rewritten as the presets are, played as the
 * old engine played it (tests/fixtures/quartet-stereo-space-v1.f32, the same steps in a fresh program). Then a project
 * written by the old engine holding that sound (quartet-stereo-space-v1.json, "ver" 1) opens with the same values:
 * the file keeps four decimals, so it is the values that are compared, not a render that drifts by those decimals. */
static void old_stereo(void)
{
    static float ref[2 * 44032], got[2 * (44032 + 128)], mine[FD_INSP + 128];
    char d[300], *text = 0;
    FILE *fp = fopen("tests/fixtures/quartet-stereo-space-v1.f32", "rb"), *fj = fopen("tests/fixtures/quartet-stereo-space-v1.json", "rb");
    size_t nref = 0;
    double diff = 0, all = 0, worst = 0;
    int j, k, p = -1, loaded = 0, np = 0, wid = -1;
    long len = 0;
    fd_reply rp;
    fd_inst in[8];
    if (fp)
        nref = fread(ref, sizeof(float), 2 * 44032, fp), fclose(fp);
    w_init(), w_new(), w_bpm(120);
    {
        const fd_cmd c = { FC_TRACK_TYPE, 0, 0, 0, -1, -1, -1, TY_SYNTH, 0, 0, 0 };
        fd_cmd_apply(&c, 0, 0, &rp);
    }
    for (j = 0; j < m_preset_n(EN_QUARTET); j++)
        if (!strcmp(m_preset_name(EN_QUARTET, j), "STEREO SPACE"))
            p = j;
    w_engine(0, EN_QUARTET, p);
    for (j = 0; j < 20; j++)
        w_render(128);
    {
        const fd_cmd c = { FC_PAD, 0, 0, 0, -1, -1, -1, 48, 100, 0, 0 };
        fd_cmd_apply(&c, 0, 0, &rp);
    }
    for (j = 0; j < 44032 / 128 + 1; j++) {          /* (a block more: the way out is FD_OUT_LATE frames late, and what was recorded was not) */
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            got[2 * (j * 128 + k)] = o[k], got[2 * (j * 128 + k) + 1] = o[128 + k];
    }
    if (getenv("QT_REWRITE")) {                         /* QT_REWRITE=1: the reference made again from this engine (when the sound is meant to change: the Matriarch's own waves, 7 December 2026) */
        FILE *fw = fopen("tests/fixtures/quartet-stereo-space-v1.f32", "wb");
        if (fw)
            fwrite(got + 2 * FD_OUT_LATE, sizeof(float), 2 * 44032, fw), fclose(fw);
        memcpy(ref, got + 2 * FD_OUT_LATE, sizeof(float) * 2 * 44032), nref = 2 * 44032;
    }
    for (j = 0; j < (int)nref; j++)
        diff += ((double)got[j + 2 * FD_OUT_LATE] - ref[j]) * ((double)got[j + 2 * FD_OUT_LATE] - ref[j]), all += (double)ref[j] * ref[j];
    snprintf(d, sizeof d, "STEREO SPACE, a second of C3: what differs from the old engine's is %.1f dB under it (%.4f rms, %d samples)",
             10 * log10((diff + 1e-30) / (all + 1e-30)), sqrt(all / (nref ? nref : 1)), (int)nref);
    ok("an old STEREO preset sounds as it did: CUTOFF and SPACING carried across (9.17)", p >= 0 && nref == 2 * 44032 && all > 1 && diff < all * 1e-6, d);

    for (j = 0, k = r_list(&P, 0, in, 8); j < k; j++)
        if (in[j].ty == r_type(DT_QUARTET))
            np = in[j].np < (int)(sizeof mine / sizeof *mine) ? in[j].np : 0, memcpy(mine, in[j].p, sizeof(float) * (size_t)np);
    if (fj) {
        fseek(fj, 0, SEEK_END), len = ftell(fj), fseek(fj, 0, SEEK_SET);
        text = malloc((size_t)len + 1);
        len = (long)fread(text, 1, (size_t)len, fj), text[len] = 0, fclose(fj);
        {
            const fd_cmd c = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            loaded = fd_cmd_apply(&c, text, (int)len, &rp) == 1 && !rp.err[0];
        }
        free(text);
    }
    for (j = 0, k = r_list(&P, 0, in, 8); j < k; j++)
        if (in[j].ty == r_type(DT_QUARTET) && in[j].np == np)
            for (wid = 0, p = 0; p < np; p++) {
                const double e = fabs((double)in[j].p[p] - mine[p]) / (1 + fabs((double)mine[p]));
                if (e > worst)
                    worst = e, wid = p;
            }
    snprintf(d, sizeof d, "opened %s; of %d values the furthest from the rewritten preset's is %s, by %.5f", loaded ? "yes" : "NO", np,
             wid >= 0 ? r_type(DT_QUARTET)->dev->par[wid].label : "?", worst);
    ok("a project written before 9.17 opens with its STEREO sound carried across the same way", loaded && np >= QT_NP && wid >= 0 && worst < 1e-3, d);
}

int main(void)
{
    char d[300];
    const fd_devtype *ty;
    int i, k;
    old_stereo();                                       /* first: the old engine's render was made with nothing before it */
    w_new();
    w_master(0.8f);

    {   /* the device: 50 values and 16 cables of three; each of the 50 on a page once, the cables' depths on PATCH */
        int seen[QT_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_QUARTET);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < QT_NP; i++)
                if (i < QT_C0 || i >= QT_RES2)                  /* (the cables' FROM and TO are made on the panel, not on pages) */
                    once &= seen[i] == 1;
            for (i = 0; i < QT_NP; i++)
                lab &= strlen(ty->dev->par[i].label) <= 10 && ty->dev->par[i].id == i;
        }
        snprintf(d, sizeof d, "%d values, %d on pages, %d outputs and %d inputs, %d presets", ty ? ty->dev->npar : 0, n, QO_N - 1, QI_N - 1, m_preset_n(EN_QUARTET));
        ok("QUARTET: 63 values each on a page once, sixteen cables, 99 points (9.17's outputs and inputs, MULT's eight and eight), twelve presets or more", ty && ty->dev->npar == QT_NP && QT_NP == 112 && once && lab
           && QO_N - 1 == 41 && QI_N - 1 == 58 && m_preset_n(EN_QUARTET) >= 12 && r_type_engine(EN_QUARTET) == ty && !strcmp(FD_ENGINE_NAME[EN_QUARTET], "QUARTET"), d);
    }
    {   /* a cable's words: its ends by name, its depth both ways */
        char num[16], unit[16], sp[64], n2[16], sp2[64];
        par_text(par(QT_C0), QO_FENV, num, unit, sp);
        par_text(par(QT_C0 + 1), QI_A1IN, n2, unit, sp2);
        snprintf(d, sizeof d, "\"%s\" / \"%s\"; \"%s\" / \"%s\"", num, sp, n2, sp2);
        ok("a cable's ends are named points", !strcmp(num, "F ENV") && !strcmp(n2, "ATT 1 IN"), d);
    }

    plain();
    hush();
    {   /* MONO: middle C; the octave switch; fine tune of 2 */
        double f8, f16, f2;
        note(60, 100), rec(0.4), f8 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(QT_O1, 1), nout = 0, note(60, 100), rec(0.4), f16 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        set(QT_O1, 2), set(QT_M1, 0), set(QT_M2, 80), set(QT_W2, QW_SAW), set(QT_F2, 7);
        nout = 0, note(60, 100), rec(0.4), f2 = hz(0.1, 0.4), note(60, 0), rec(0.2);
        snprintf(d, sizeof d, "8' %.1f, 16' %.1f; oscillator 2 a fifth up by FINE: %.1f (%.1f)", f8, f16, f2, c4(7));
        ok("the oscillators: middle C at 8', an octave down at 16', FINE up to a fifth", fabs(cents(f8, c4(0))) < 8 && fabs(cents(f16, c4(-12))) < 8 && fabs(cents(f2, c4(7))) < 8, d);
    }
    {   /* MODE: oscillator 2 alone heard, two keys held */
        double mono, duo3, para2;
        plain(), set(QT_M1, 0), set(QT_M2, 80), set(QT_W2, QW_SAW), hush();
        note(60, 100), note(67, 100), rec(0.4), mono = hz(0.1, 0.4), note(60, 0), note(67, 0), rec(0.3);
        set(QT_MODE, QT_DUO), set(QT_M2, 0), set(QT_M3, 80), set(QT_W3, QW_SAW), nout = 0;
        note(60, 100), note(67, 100), rec(0.4), duo3 = hz(0.1, 0.4), note(60, 0), note(67, 0), rec(0.3);
        set(QT_MODE, QT_PARA), set(QT_M3, 0), set(QT_M2, 80), hush();
        note(60, 100), note(64, 100), rec(0.4), para2 = hz(0.1, 0.4), note(60, 0), note(64, 0), rec(0.3);
        snprintf(d, sizeof d, "60 then 67 held: MONO, oscillator 2 %.1f (%.1f); DUO, oscillator 3 %.1f (%.1f); PARA, 60 then 64, oscillator 2 %.1f (%.1f)", mono, c4(7), duo3, c4(0), para2, c4(4));
        ok("MONO: all four on the last key; DUO: 3 and 4 on the key before; PARA: each key the next oscillator",
           fabs(cents(mono, c4(7))) < 8 && fabs(cents(duo3, c4(0))) < 8 && fabs(cents(para2, c4(4))) < 8, d);
        set(QT_MODE, QT_MONO);
    }
    {   /* the filters (9.17 item 1): CUTOFF darkens; in SERIES filter 1 is a high-pass SPACING from CUTOFF (filter 2's), so a
         * low note's fundamental is taken away with filter 1 an octave and a half above it, and comes back with it below */
        double open, shut, hi, lo;
        plain(), hush();
        note(48, 100), rec(0.3), open = rms(0.1, 0.3), note(48, 0), rec(0.2);
        set(QT_CUT, 200), nout = 0, note(48, 100), rec(0.3), shut = rms(0.1, 0.3), note(48, 0), rec(0.2);
        set(QT_FMODE, QT_SERIES), set(QT_CUT, 3000), set(QT_SPACE, -2.6f);            /* filter 1 at 3000 / 2^2.6, about 495 Hz */
        nout = 0, note(48, 100), rec(0.3), hi = tone_at(0.1, 0.3, c4(-12)), note(48, 0), rec(0.2);
        set(QT_SPACE, -3), set(QT_CUT, 600);                                           /* filter 1 at 75 Hz, under the note */
        nout = 0, note(48, 100), rec(0.3), lo = tone_at(0.1, 0.3, c4(-12)), note(48, 0), rec(0.2);
        snprintf(d, sizeof d, "open %.3f, CUTOFF 200 Hz %.3f; SERIES, C3's fundamental with the high-pass at 495 Hz %.4f, at 75 Hz %.4f", open, shut, hi, lo);
        ok("CUTOFF darkens; in SERIES filter 1 is a high-pass SPACING from CUTOFF (9.17)", open > 0.05 && shut < open * 0.5 && hi < lo * 0.3, d);
    }
    {   /* a cable into PITCH 2 takes 2, 3 and 4 from 1's pitch; into PITCH 1, all four */
        double two, one;
        plain(), set(QT_M1, 0), set(QT_M3, 80), set(QT_W3, QW_SAW), hush();
        cable(0, QO_ATT1, QI_P2, 1), set(QT_AT1, 100);          /* (ATT 1 with nothing in IN: a steady level, here +1, an octave) */
        note(60, 100), rec(0.4), two = hz(0.1, 0.4), note(60, 0), rec(0.2);
        cable(0, QO_ATT1, QI_P1, 1), nout = 0, note(60, 100), rec(0.4), one = hz(0.1, 0.4), note(60, 0), rec(0.2);
        cable(0, 0, 0, 1);
        snprintf(d, sizeof d, "ATT 1 (+1) into PITCH 2: oscillator 3 at %.1f (%.1f, middle C an octave up, the key cut off); into PITCH 1: %.1f (%.1f, the key and an octave)", two, c4(12), one, c4(12));
        ok("PITCH passes down the four; a cable into PITCH 2 takes 2 to 4 off the key, into PITCH 1 moves all four", fabs(cents(two, c4(12))) < 10 && fabs(cents(one, c4(12))) < 10, d);
        nout = 0, set(QT_AT1, 100), cable(0, QO_ATT1, QI_P2, 1), note(72, 100), rec(0.4), two = hz(0.1, 0.4), note(72, 0), rec(0.2), cable(0, 0, 0, 1);
        snprintf(d, sizeof d, "the key a C higher, PITCH 2 patched: oscillator 3 still %.1f", two);
        ok("an oscillator patched off the key no longer follows it", fabs(cents(two, c4(12))) < 10, d);
    }
    {   /* a cable into a mixer input takes the source's place; the channel's level then sets it */
        double f;
        plain(), set(QT_M1, 0), set(QT_M2, 80), set(QT_W2, QW_SAW), set(QT_O1, 1), hush();
        cable(0, QO_OSC1, QI_MX2, 1);
        note(60, 100), rec(0.4), f = hz(0.1, 0.4), note(60, 0), rec(0.2);
        cable(0, 0, 0, 1);
        snprintf(d, sizeof d, "oscillator 1 at 16' into MIX 2: %.1f (%.1f)", f, c4(-12));
        ok("a cable into a mixer input replaces what was joined there", fabs(cents(f, c4(-12))) < 10, d);
    }
    {   /* LFO 2 reaches nothing until patched; patched into PITCH 1, vibrato */
        double a, b, c, e;
        plain(), set(QT_L2RATE, 2), hush();
        note(60, 100), rec(1.2), a = hz(0.25, 0.45), b = hz(0.5, 0.7), note(60, 0), rec(0.2);
        cable(0, QO_L2TRI, QI_P1, 0.1f), nout = 0;
        note(60, 100), rec(1.2), c = hz(0.15, 0.3), e = hz(0.4, 0.55), note(60, 0), rec(0.2);
        cable(0, 0, 0, 1);
        snprintf(d, sizeof d, "unpatched %.1f / %.1f; LFO 2 into PITCH 1 at 10%%: %.1f / %.1f", a, b, c, e);
        ok("LFO 2 moves nothing until a cable takes it somewhere", fabs(a - b) < 1 && fabs(c - e) > 4, d);
    }
    {   /* ENV END into the filter envelope's TRIG: it loops while a key is held */
        double late;
        plain(), set(QT_CUT, 150), set(QT_FENV, 100), set(QT_FA, 2), set(QT_FD, 120), set(QT_FS, 0), set(QT_FR, 60), hush();
        note(48, 100), rec(1.5), late = rms(1.1, 1.5), note(48, 0), rec(0.3);
        cable(0, QO_FEND, QI_FTRIG, 1), nout = 0;
        note(48, 100), rec(1.5);
        {
            double l2 = rms(1.1, 1.5);
            note(48, 0), rec(0.3), cable(0, 0, 0, 1);
            snprintf(d, sizeof d, "a short filter envelope, a second in: %.4f; with F END into F TRIG: %.4f", late, l2);
            ok("END into TRIG loops an envelope", l2 > late * 2 && l2 > 0.01, d);
        }
    }
    {   /* an attenuator with a cable in CV is a ring modulator */
        double f;
        plain(), set(QT_M1, 0), set(QT_W1, QW_TRI), set(QT_W2, QW_TRI), set(QT_O2, 2), set(QT_F2, 7), set(QT_AT1, 100), hush();
        cable(0, QO_OSC1, QI_A1IN, 1), cable(1, QO_OSC2, QI_A1CV, 1), cable(2, QO_ATT1, QI_MX1, 1), set(QT_M1, 80);
        note(60, 100), rec(0.5), note(60, 0), rec(0.2);
        f = rms(0.1, 0.45);
        cable(0, 0, 0, 1), cable(1, 0, 0, 1), cable(2, 0, 0, 1);
        snprintf(d, sizeof d, "OSC 1 into ATT 1 IN, OSC 2 into its CV, ATT 1 into MIX 1: %.3f", f);
        ok("an attenuator with a cable in CV rings: one wave times the other is heard", f > 0.02, d);
    }
    {   /* a step's lock on a cable's depth (a value past the first 32) is heard on its note */
        double a, b;
        plain(), set(QT_CUT, 600), set(QT_AT1, 100), cable(0, QO_ATT1, QI_CUT1, 0);
        w_bpm(120);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48);
        w_lock(1, 0, 4, QT_C0 + 2, 1.0f);              /* depth +100 %: five octaves up */
        hush();
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.05, 0.1), b = rms(0.55, 0.6);
        snprintf(d, sizeof d, "step 1, the cable at 0: %.3f; step 5, its depth locked to +100%%: %.3f", a, b);
        ok("a step's lock on a cable's depth is heard on its note", a > 0.003 && b > a * 1.5, d);
        w_toggle(1, 0, 0, 48), w_toggle(1, 0, 4, 48), cable(0, 0, 0, 1);
    }
    {   /* a slide with GLIDE off bends, briefly, as SUB's does: on the instrument's own calls */
        void *st = calloc(1, E_QUARTET.state_size);
        float V[FD_NINSTV], L[128], R[128];
        const fd_inctx x = { FD_SR, 120, 0, V, { 0, 0 }, 0 };
        const fd_noteon q0 = { 72, 100, 0, 0, 0, 0 }, q1 = { 84, 100, 1, 0, 0, 0 };
        double mid, end;
        int j;
        qt_preset(0, V);
        V[QT_W1] = QW_SAW, V[QT_M1] = 0.8f, V[QT_M2] = 0, V[QT_CUT] = 1, V[QT_FENV] = 0.5f, V[QT_AS] = 1, V[QT_DMIX] = 0, V[QT_FMODE] = QT_STEREO;
        E_QUARTET.note_on(st, &x, &q0);
        for (j = 0; j < 40; j++)
            E_QUARTET.render(st, &x, L, R, 128);
        E_QUARTET.note_on(st, &x, &q1);
        nout = 0;
        for (j = 0; j < 60; j++) {
            memset(L, 0, sizeof L), memset(R, 0, sizeof R);
            E_QUARTET.render(st, &x, L, R, 128);
            for (k = 0; k < 128; k++)
                OUT[nout++] = L[k];
        }
        mid = hz(0.002, 0.012), end = hz(0.12, 0.16);
        snprintf(d, sizeof d, "slid from 72 to 84 with GLIDE off: %.0f Hz in its first 10 ms, %.0f Hz after (%.0f)", mid, end, c4(24));
        ok("a slide bends even with GLIDE off", mid < c4(24) * 0.92 && mid > c4(12) * 1.03 && fabs(cents(end, c4(24))) < 10, d);
        free(st);
        nout = 0;
    }
    {   /* patched against itself: the filter's out into its own input and cutoff, 16 cables at audio rate */
        int bad;
        double pk;
        plain(), set(QT_RES, 100), set(QT_MN, 100), hush();
        cable(0, QO_FOUT1, QI_FIN1, 1), cable(1, QO_FOUT1, QI_CUT1, 1), cable(2, QO_FOUT2, QI_FM1, 1), cable(3, QO_OSC1, QI_FM2, 1),
        cable(4, QO_MIX, QI_PWM1, 1), cable(5, QO_ATT2, QI_DT1, 1), cable(6, QO_FOUT2, QI_DFB1, 1), cable(7, QO_L1NOISE, QI_A2IN, 1),
        cable(8, QO_OSC2, QI_A2CV, 1), cable(9, QO_ATT2, QI_OIN1, 1), cable(10, QO_OSC3, QI_P1, 1), cable(11, QO_OSC4, QI_L1RATE, 1),
        cable(12, QO_L1SH, QI_CUT2, -1), cable(13, QO_AEND, QI_ATRIG, 1), cable(14, QO_FOUT1, QI_DIN2, 1), cable(15, QO_AENV, QI_DMIX, 1);
        set(QT_DMIX, 50), set(QT_DFB, 100);
        note(60, 127), note(67, 127), rec(2), note(60, 0), note(67, 0), rec(1);
        bad = bad_number(), pk = peak();
        for (k = 0; k < 16; k++)
            cable(k, 0, 0, 1);
        snprintf(d, sizeof d, "sixteen cables fed back on themselves: peak %.2f, %s", pk, bad ? "A WRONG NUMBER" : "no wrong number");
        ok("a patch fed back on itself stays a sound: no wrong number, under full scale", !bad && pk < 1.0, d);
    }
    {   /* an attenuator fed back on itself, loud, into an amplifier: bounded, no wrong number (docs/M0-AUDIT.md 149, a second reading) */
        int bad;
        double pk;
        plain(), hush();
        set(QT_AT1, 100), cable(0, QO_ATT1, QI_A1IN, 1), cable(1, QO_ATT1, QI_A1IN, 1), cable(2, QO_L2TRI, QI_A1IN, 1), cable(3, QO_ATT1, QI_OIN1, 1);
        note(60, 127), rec(1), note(60, 0), rec(0.3);
        bad = bad_number(), pk = peak();
        for (k = 0; k < 4; k++)
            cable(k, 0, 0, 1);
        set(QT_AT1, 0);
        snprintf(d, sizeof d, "ATT 1 into itself twice and into AMP IN 1: peak %.2f, %s", pk, bad ? "A WRONG NUMBER" : "no wrong number");
        ok("a loop that feeds itself is held to a level: never a wrong number", !bad && pk < 3, d);
    }
    {   /* PARA from silence: every oscillator on the key, not where it was left. Oscillator 3 alone is heard: the
         * chord leaves it on G */
        double one, again;
        w_new(), w_master(0.8f), plain(), set(QT_MODE, QT_PARA);
        for (k = 0; k < 4; k++)
            set(QT_W1 + k, QW_SAW), set(QT_M1 + k, k == 2 ? 80 : 0);
        hush();
        note(62, 100), rec(0.4), one = hz(0.1, 0.4), note(62, 0), rec(0.5);
        note(60, 100), note(64, 100), note(67, 100), note(71, 100), rec(0.3), note(60, 0), note(64, 0), note(67, 0), note(71, 0);
        hush();
        note(62, 100), rec(0.4), again = hz(0.1, 0.4), note(62, 0), rec(0.3);
        snprintf(d, sizeof d, "D alone on a fresh one %.1f, and after a chord has died away %.1f (%.1f)", one, again, c4(2));
        ok("PARA from silence: one key sounds on all four, nothing left from before (oscillator 3 heard)", fabs(cents(one, c4(2))) < 8 && fabs(cents(again, c4(2))) < 8, d);
        set(QT_MODE, QT_MONO);
    }
    {   /* PITCH is kept through the release: an oscillator patched from it does not fall to middle C */
        double rel;
        plain(), set(QT_AR, 1500), hush();
        cable(0, QO_PITCH, QI_P1, 1);
        note(84, 100), rec(0.3), note(84, 0), nout = 0, rec(0.4), rel = hz(0.05, 0.4);
        cable(0, 0, 0, 1);
        snprintf(d, sizeof d, "C6 let go, oscillator 1 patched from PITCH: %.1f in the release (%.1f)", rel, c4(24));
        ok("PITCH stays on the key let go", fabs(cents(rel, c4(24))) < 10, d);
    }
    {   /* the delay's tail is not cut while it is still heard */
        double late;
        plain(), set(QT_DTIME, 1000), set(QT_DFB, 90), set(QT_DMIX, 50), hush();
        note(60, 100), rec(0.2), note(60, 0), rec(4), late = rms(3.2, 3.6);
        set(QT_DMIX, 0);
        snprintf(d, sizeof d, "TIME 1 s, FEEDBACK 90 %%: %.4f three seconds after the key", late);
        ok("a long delay tail rings on past three seconds", late > 0.002, d);
    }
    {   /* every preset sounds, held and let go: no wrong number, nothing too loud, silent after (the delay's tail too).
         * DRONE holds its amplifiers a little open by ATT 3: it goes on sounding with no key, as a drone does. (Its level
         * held, 0.018 to 0.022, moves with what played before it, whose LFOs run on: the floor is 0.015) */
        char bad[220] = "";
        int good = 0;
        for (i = 0; i < m_preset_n(EN_QUARTET); i++) {
            double held, pk, tail;
            w_engine(1, EN_QUARTET, i);
            hush();
            note(48, 100), note(55, 100), note(64, 100), rec(1.2);
            held = rms(0, 0.25) > rms(0.2, 1.2) ? rms(0, 0.25) : rms(0.2, 1.2);
            note(48, 0), note(55, 0), note(64, 0), rec(9.5);
            pk = peak(), tail = rms(10.4, 10.7);
            if (held > 0.015 && pk < 1.0 && (tail < 1e-4 || !strcmp(m_preset_name(EN_QUARTET, i), "DRONE")) && !bad_number())
                good++;
            else if (strlen(bad) < 170)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s(%.3f %.2f %.5f)", m_preset_name(EN_QUARTET, i), held, pk, tail);
        }
        snprintf(d, sizeof d, "%d of %d good%s", good, m_preset_n(EN_QUARTET), bad);
        ok("every preset sounds, stays under full scale and falls silent (DRONE goes on)", good == m_preset_n(EN_QUARTET), d);
    }
    {   /* a project whose step locks the delay's TIME far past its end, SYNC on: the lock is held to its range when the
         * file is read, and playing it reads no table past its end (review A3: it crashed) */
        char *txt, *copy, *at;
        const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        float lv = -1;
        int j;
        w_new(), w_engine(1, EN_QUARTET, 0), plain();
        set(QT_DSYNC, 1), set(QT_DMIX, 50);
        w_toggle(1, 0, 0, 60);
        w_lock(1, 0, 0, QT_DTIME, 0.3125f);
        txt = w_save(), copy = txt ? malloc(strlen(txt) + 32) : 0;
        if (copy && (at = strstr(txt, ",0.3125]"))) {
            memcpy(copy, txt, (size_t)(at - txt)), strcpy(copy + (at - txt), ",10000000.0]"), strcat(copy, at + 8);
            w_new();
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        for (j = 0; j < P.t[1].clip[0].nl; j++)
            if (P.t[1].clip[0].l[j].param == QT_DTIME)
                lv = P.t[1].clip[0].l[j].v;
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(0.6);
        w_play(0);
        snprintf(d, sizeof d, "read %s; the lock read back as %.4f; %s", copy && strstr(copy, "10000000.0") ? "with TIME locked at 1e7" : "NOT EDITED", lv, bad_number() ? "a sample is not a number" : "played");
        ok("a lock past its value's end is held to it when a project is read, and plays", copy && strstr(copy, "10000000.0") && lv == 1.0f && !bad_number(), d);
        free(copy);
    }
    {   /* PARA (review D1): a key struck once all are let go is that key on all four, not the chord before back while a
         * tail still sounds; and a key let go while others are held is not heard on under them */
        double t62, t64, t67, t71, h60, h64, h67;
        plain(), set(QT_MODE, QT_PARA), set(QT_W2, QW_SAW), set(QT_W3, QW_SAW), set(QT_W4, QW_SAW);
        set(QT_M1, 60), set(QT_M2, 60), set(QT_M3, 60), set(QT_M4, 60), set(QT_AR, 1000);
        hush();
        note(60, 100), note(64, 100), note(67, 100), note(71, 100), rec(0.5);
        note(60, 0), note(64, 0), note(67, 0), note(71, 0), rec(1.5);
        nout = 0, note(62, 100), rec(0.5), note(62, 0);
        t62 = tone_at(0.05, 0.5, c4(2)), t64 = tone_at(0.05, 0.5, c4(4)), t67 = tone_at(0.05, 0.5, c4(7)), t71 = tone_at(0.05, 0.5, c4(11));
        hush();
        note(60, 100), note(64, 100), note(67, 100), rec(0.5), note(67, 0), rec(0.2);
        nout = 0, rec(0.5);
        h60 = tone_at(0, 0.5, c4(0)), h64 = tone_at(0, 0.5, c4(4)), h67 = tone_at(0, 0.5, c4(7));
        note(60, 0), note(64, 0), hush();
        snprintf(d, sizeof d, "62 struck 1.5 s after the chord: 62 at %.3f, 64 %.3f, 67 %.3f, 71 %.3f; 60 64 67 held and 67 let go: 60 %.3f, 64 %.3f, 67 %.3f", t62, t64, t67, t71, h60, h64, h67);
        ok("PARA: a key after a chord is that key alone, and a key let go is not heard on", t62 > 0.05 && t64 < t62 * 0.1 && t67 < t62 * 0.1 && t71 < t62 * 0.1 && h67 < h64 * 0.1, d);
    }
    {   /* a QUARTET that has never run (as the page's song export makes one, review D3): its first key is that key, not
         * a glide up from the lowest */
        double f;
        w_new();
        plain(), w_set(1, DV_SOUND, QT_GLIDE, 0.5f);
        nout = 0, note(62, 100), rec(0.3), note(62, 0);
        f = hz(0.02, 0.3);
        hush(), w_set(1, DV_SOUND, QT_GLIDE, 0);
        snprintf(d, sizeof d, "GLIDE at half, the first key on a new QUARTET: %.1f Hz over its first 0.3 s (62 is %.1f)", f, c4(2));
        ok("a new QUARTET's first key starts on its pitch", fabs(cents(f, c4(2))) < 30, d);
    }
    {   /* the delay at FEEDBACK 100 %: its repeats hold and fade as they darken, as Live's do; they do not grow to the
         * clip and ring for ever, and no steady offset is left in the loop (review D4) */
        double r1, r2, m2;
        plain(), set(QT_DMIX, 50), set(QT_DFB, 100), set(QT_DTIME, 300), hush();
        note(48, 100), rec(1.0), note(48, 0), rec(4.0);
        nout = 0, rec(5.0), r1 = rms(0, 5.0);
        for (i = 0; i < 4; i++)
            nout = 0, rec(5.0);
        nout = 0, rec(5.0), r2 = rms(0, 5.0), m2 = meanof(0, 5.0);
        set(QT_DMIX, 0), set(QT_DFB, 35), hush();
        snprintf(d, sizeof d, "FEEDBACK 100 %%: rms %.4f 5 to 10 s after the key, %.4f 30 to 35 s after; the mean then %.5f", r1, r2, m2);
        ok("the delay at FEEDBACK 100 % holds its repeats and lets them fade, with no offset left in it", r2 < r1 * 0.7 && fabs(m2) < 0.002, d);
    }
    {   /* LIN FM at full strength doubles the oscillator's speed, as the plan says (review D2: it tripled it) */
        double f;
        plain(), hush();
        cable(0, QO_GATE, QI_FM1, 1);
        note(60, 100), rec(0.5), note(60, 0);
        f = hz(0.1, 0.5);
        cable(0, QO_NONE, QI_NONE, 0), hush();
        snprintf(d, sizeof d, "C4 with the gate into LIN FM 1 at full: %.1f Hz (an octave up is %.1f)", f, c4(12));
        ok("LIN FM at full doubles the pitch", fabs(cents(f, c4(12))) < 30, d);
    }
    {   /* the project file: the device, its values and its cables, nothing lost when it is read again */
        char *txt, *copy;
        float keep[QT_NP];
        int same = 1;
        w_engine(1, EN_QUARTET, 7);
        set(QT_RES, 37), cable(9, QO_L2SQR, QI_DMIX, -0.4f);
        txt = w_save(), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].synth, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k2 = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k2, copy, (int)strlen(copy), &r);
        }
        for (i = 0; i < QT_NP; i++)
            same &= fabsf(P.t[1].synth[i] - keep[i]) < 1e-4f;
        snprintf(d, sizeof d, "the file names it: %s; read again: engine %d, cable 10 from %d", copy && strstr(copy, "\"type\":30") ? "yes" : "no", P.t[1].engine, (int)P.t[1].synth[QT_C0 + 27]);
        ok("a project keeps QUARTET, its values and its cables", copy && strstr(copy, "\"type\":30") && P.t[1].engine == EN_QUARTET && same, d);
        free(copy);
    }
    {   /* SYNC: oscillator 2 a fifth over 1 and synced to it, heard alone. What is not a multiple of the key is folded
         * back from past half the rate; the restart is smoothed between samples, so little is (review D6) */
        double tot = 0, har = 0, in_db, f0 = c4(0), amp;
        long n0 = (long)(0.5 * FD_SR), n = (long)(floor(1.0 * f0) * FD_SR / f0), j;  /* whole periods: the harmonics land on their bins */
        int h;
        plain(), set(QT_M1, 0), set(QT_M2, 80), set(QT_W2, QW_SAW), set(QT_F2, 7), w_set(1, DV_SOUND, QT_S2, 1), hush();
        note(60, 100), rec(1.6), note(60, 0);
        for (j = n0; j < n0 + n; j++)
            tot += (double)OUT[j] * OUT[j];
        tot /= (double)n;
        for (h = 1; h * f0 < FD_SR / 2; h++)
            amp = tone_at(0.5, 0.5 + (double)n / FD_SR, h * f0), har += amp * amp / 2;
        in_db = 10 * log10((tot > har ? tot - har : 1e-12) / (tot > 0 ? tot : 1));
        w_set(1, DV_SOUND, QT_S2, 0), hush();
        snprintf(d, sizeof d, "SYNC 2 to 1, a fifth over, key 60: what is not a harmonic is %.1f dB under the whole", in_db);
        ok("a synced oscillator does not alias", in_db < -32, d);
    }
    {   /* nothing steady comes out: NARROW's pulse has no offset under it (review A6) */
        double m, r;
        plain(), set(QT_W1, QW_NARROW), hush();
        note(48, 100), rec(1.5), note(48, 0);
        m = meanof(0.5, 1.5), r = rms(0.5, 1.5);
        snprintf(d, sizeof d, "NARROW held: mean %+.4f of rms %.4f", m, r);
        ok("a narrow pulse held has no offset under it", fabs(m) < 0.02 * r && r > 0.01, d);
        hush();
    }
    {   /* ARP / SEQ (9.12, 9.17 #12, #13): PLAY lit, the keys held are played one a step at RATE / DIV of the tempo */
        static const int ORD[6] = { 0, 4, 7, 0, 4, 7 }, FB[8] = { 0, 4, 7, 12, 16, 19, 16, 12 };
        int got[8], good = 0, j;
        char line[120] = "";
        plain(), set(QT_MODE, QT_MONO), w_bpm(120), hush();
        set(QT_PLAY, 1), set(QT_AMODE, QA_ARP), set(QT_ADIR, QD_ORD), set(QT_AOCT, 1), set(QT_ARATE, 3);    /* 1/8: a quarter of a second */
        note(60, 100), note(64, 100), note(67, 100), rec(1.6);
        note(60, 0), note(64, 0), note(67, 0), rec(0.4);
        for (j = 0; j < 6; j++) {
            const double f = hz(j * 0.25 + 0.03, j * 0.25 + 0.11);
            got[j] = f > 0 ? (int)lround(12 * log2(f / c4(0))) : -99;
            good += got[j] == ORD[j];
            snprintf(line + strlen(line), sizeof line - strlen(line), "%d ", got[j]);
        }
        snprintf(d, sizeof d, "C E G held, ORD at 1/8: semitones from C4 a step: %s; after the keys %.4f", line, rms(1.75, 2.0));
        ok("ARP plays the keys held in the order played, a step each 1/8", good == 6 && rms(1.75, 2.0) < 0.003, d);

        set(QT_ADIR, QD_FWBW), set(QT_AOCT, 2), hush(), line[0] = 0, good = 0;
        note(67, 100), note(60, 100), note(64, 100), rec(2.1);
        note(67, 0), note(60, 0), note(64, 0), rec(0.3);
        for (j = 0; j < 8; j++) {
            const double f = hz(j * 0.25 + 0.03, j * 0.25 + 0.11);
            got[j] = f > 0 ? (int)lround(12 * log2(f / c4(0))) : -99;
            good += got[j] == FB[j];
            snprintf(line + strlen(line), sizeof line - strlen(line), "%d ", got[j]);
        }
        snprintf(d, sizeof d, "G C E held, FW/BW over two octaves: %s", line);
        ok("FW/BW goes up the keys by pitch over OCT octaves and back down", good == 8, d);

        set(QT_ADIR, QD_ORD), set(QT_AOCT, 1), set(QT_HOLD, 1), hush();
        note(60, 100), note(64, 100), rec(0.1), note(60, 0), note(64, 0), rec(1.0);
        {
            const double held = rms(0.5, 1.0);
            note(67, 100), rec(0.05), note(67, 0), rec(0.9);
            snprintf(d, sizeof d, "with HOLD, keys let go: still playing %.3f; a new key alone then: %.1f Hz and %.1f Hz (G %.1f)", held, hz(1.28, 1.36), hz(1.53, 1.61), c4(7));
            ok("HOLD keeps the keys after they are let go; new keys take their place (9.17 #12)", held > 0.02 && fabs(cents(hz(1.28, 1.36), c4(7))) < 20 && fabs(cents(hz(1.53, 1.61), c4(7))) < 20, d);
        }
        set(QT_HOLD, 0), set(QT_PLAY, 0), hush();
        note(60, 100), rec(0.5), note(60, 0), rec(0.2);
        snprintf(d, sizeof d, "PLAY off: C4 held is %.1f Hz all through (%.1f Hz late)", hz(0.05, 0.2), hz(0.3, 0.45));
        ok("PLAY off: the keys play as before", fabs(cents(hz(0.05, 0.2), c4(0))) < 10 && fabs(cents(hz(0.3, 0.45), c4(0))) < 10, d);
    }
    {   /* REC: keys put in steps, REST a silent one, TIE lengthens the last; SEQ plays it, a key transposing it */
        fd_track *tk = &P.t[1];
        static const int WANT[8] = { 0, 3, -99, 7, 7, 0, 3, -99 };
        int got[8], good = 0, j, nr;
        char line[120] = "";
        plain(), set(QT_MODE, QT_MONO), w_bpm(120), hush();
        set(QT_AOCT, 1), set(QT_ASEQ, 2), set(QT_AMODE, QA_REC), rec(0.05);
        tk->qlen[1] = 3;                                                  /* (what was there before REC: begun again) */
        note(60, 100), rec(0.05), note(60, 0), rec(0.05);
        note(63, 90), rec(0.05), note(63, 0), rec(0.05);
        { const int none[1] = { 0 }; qt_rec_put(tk, 1, none, 0, 0, QR_REST); }
        note(67, 110), rec(0.05), note(67, 0), rec(0.05);
        qt_rec_put(tk, 1, 0, 0, 0, QR_TIE);
        nr = tk->qlen[1];
        set(QT_AMODE, QA_SEQ), set(QT_PLAY, 1), set(QT_ARATE, 3), hush();
        note(60, 100), rec(2.1), note(60, 0), rec(0.2);
        for (j = 0; j < 8; j++) {
            const double f = hz(j * 0.25 + 0.03, j * 0.25 + 0.11), r0 = rms(j * 0.25 + 0.03, j * 0.25 + 0.11);
            got[j] = r0 < 0.005 ? -99 : f > 0 ? (int)lround(12 * log2(f / c4(0))) : -98;
            good += got[j] == WANT[j];
            snprintf(line + strlen(line), sizeof line - strlen(line), "%d ", got[j]);
        }
        snprintf(d, sizeof d, "recorded %d steps (C, Eb, rest, G tied); played from C4: %s", nr, line);
        ok("REC puts keys, REST and TIE in a sequence; SEQ plays it round (9.12)", nr == 4 && good == 8, d);
        hush(), line[0] = 0, good = 0;
        note(65, 100), rec(0.6), note(65, 0), rec(0.2);
        snprintf(d, sizeof d, "F held: the first two steps %.1f Hz, %.1f Hz (F %.1f, Ab %.1f)", hz(0.03, 0.11), hz(0.28, 0.36), c4(5), c4(8));
        ok("a key held moves the sequence from its first note (9.12)", fabs(cents(hz(0.03, 0.11), c4(5))) < 20 && fabs(cents(hz(0.28, 0.36), c4(8))) < 20, d);
        qt_rec_put(tk, 1, 0, 0, 0, QR_RATCHET), qt_rec_put(tk, 1, 0, 0, 0, QR_RATCHET);   /* the last step (G) three times in its step */
        tk->qs[1][3].meta &= (uint8_t)~(31 << 2);                                            /* (untied, to hear its strikes) */
        set(QT_ARATE, 5), hush();                                                            /* a quarter: half a second a step */
        note(60, 100), rec(2.0), note(60, 0), rec(0.2);
        {
            int strikes = 0, was = 0;
            long i;
            for (i = (long)(1.5 * FD_SR); i < (long)(2.0 * FD_SR); i += 64) {
                double e = 0;
                long q;
                for (q = 0; q < 64; q++)
                    e += OUT[i + q] * OUT[i + q];
                e = sqrt(e / 64);
                if (e > 0.02 && !was)
                    strikes++;
                was = e > 0.02 ? 1 : e < 0.005 ? 0 : was;
            }
            snprintf(d, sizeof d, "G with RATCHET pressed twice: %d strikes in its half second", strikes);
            ok("RATCHET repeats the last step 2, 3, 4 times in its step", strikes == 3, d);
        }
        {   /* kept in the project's file and in a preset's, and read back as they were */
            static fd_project back;
            size_t tn = 0, pn = 0;
            char *text = st_to_text(&P, &tn), *pre = st_preset_text(&P, 1, -1, 0, "SEQS", &pn);
            fd_track *pt = calloc(1, sizeof(fd_track));
            const int a1 = st_from_text(&back, text, tn), a2 = pt && pre && st_preset_qseq(pre, pn, pt);
            const int same = a1 && back.t[1].qlen[1] == tk->qlen[1] && !memcmp(back.t[1].qs[1], tk->qs[1], sizeof(fd_qstep) * tk->qlen[1]);
            const int same2 = a2 && pt->qlen[1] == tk->qlen[1] && !memcmp(pt->qs[1], tk->qs[1], sizeof(fd_qstep) * tk->qlen[1]) && !pt->qlen[0];
            snprintf(d, sizeof d, "project file: %s; preset: %s (%d steps)", same ? "the same" : "DIFFERENT", same2 ? "the same" : "DIFFERENT", tk->qlen[1]);
            ok("the sequences are kept in the project and in the preset (9.12)", same && same2, d);
            {   /* undo of a preset load brings them back, and redo takes them away again (the lead's Phase 1 ruling) */
                static fd_qstep keep[FD_QSTEP];
                const int len = tk->qlen[1];
                const uint16_t fr = tk->qfresh;
                size_t n0 = 0;
                char *pre0;
                int a, b, c2, e;
                fd_reply r;
                fd_cmd k = { FC_PRESET_LOAD, 0, 0, 1, -1, -1, -1, -1, 0, 0, 0 };
                memcpy(keep, tk->qs[1], sizeof keep);
                memset(tk->qlen, 0, sizeof tk->qlen), tk->qfresh = 0;
                pre0 = st_preset_text(&P, 1, -1, 0, "NO SEQS", &n0);
                tk->qlen[1] = (uint16_t)len, tk->qfresh = fr;
                fd_cmd_apply(&k, pre0, (int)n0, &r);
                a = tk->qlen[1] == 0;
                k.op = FC_UNDO, k.t = -1, k.a = 0, fd_cmd_apply(&k, 0, 0, &r);
                b = tk->qlen[1] == len && !memcmp(tk->qs[1], keep, sizeof(fd_qstep) * (size_t)len);
                k.a = 1, fd_cmd_apply(&k, 0, 0, &r);
                c2 = tk->qlen[1] == 0;
                k.a = 0, fd_cmd_apply(&k, 0, 0, &r);
                e = tk->qlen[1] == len && !memcmp(tk->qs[1], keep, sizeof(fd_qstep) * (size_t)len);
                snprintf(d, sizeof d, "loaded: %s; undone: %s; redone: %s; undone again: %s", a ? "none" : "STILL THERE", b ? "back" : "NOT BACK", c2 ? "none" : "STILL THERE", e ? "back" : "NOT BACK");
                ok("undo of a preset load brings QUARTET's sequences back; redo takes them away", a && b && c2 && e, d);
                free(pre0);
            }
            free(text), free(pre), free(pt);
        }
        set(QT_PLAY, 0), set(QT_AMODE, QA_ARP), hush();
    }
    {   /* with the song running it keeps to the song's clock: a key pressed between two divisions waits for the next */
        double on_at = -1;
        long i;
        plain(), set(QT_MODE, QT_MONO), w_bpm(120), hush();
        set(QT_PLAY, 1), set(QT_AMODE, QA_ARP), set(QT_ARATE, 5);      /* a quarter: half a second */
        w_play(1), rec(0.2), note(60, 100), rec(1.0), note(60, 0), w_play(0), rec(0.2);
        for (i = 0; i < nout && on_at < 0; i++)
            if (fabsf(OUT[i]) > 0.05f)
                on_at = (double)i / FD_SR;
        snprintf(d, sizeof d, "Play, a key 0.2 s in: first heard at %.3f s (the next quarter at 0.5)", on_at);
        ok("with the song running, ARP / SEQ steps on the song's divisions (9.17 #13)", on_at > 0.49 && on_at < 0.53, d);
        set(QT_PLAY, 0), hush();
    }
    {   /* CLK IN: a step on each rising edge of what comes in (here LFO 2's square), in place of the tempo */
        int n = 0, was = 0;
        long i;
        plain(), set(QT_MODE, QT_MONO), w_bpm(120), hush();
        set(QT_PLAY, 1), set(QT_AMODE, QA_ARP), set(QT_ARATE, 7);      /* a bar: two seconds, unless the clock comes in */
        set(QT_L2RATE, 4), cable(0, QO_L2SQR, QI_CLKIN, 1);
        note(60, 100), note(67, 100), rec(2.0), note(60, 0), note(67, 0), rec(0.2);
        for (i = 0; i < (long)(2.0 * FD_SR); i += 64) {
            double e = 0;
            long q;
            for (q = 0; q < 64; q++)
                e += OUT[i + q] * OUT[i + q];
            e = sqrt(e / 64);
            if (e > 0.02 && !was)
                n++;
            was = e > 0.02 ? 1 : e < 0.005 ? 0 : was;
        }
        cable(0, 0, 0, 1), set(QT_PLAY, 0), hush();
        snprintf(d, sizeof d, "RATE a bar, LFO 2 at 4 Hz into CLK IN: %d notes struck in two seconds", n);
        ok("CLK IN clocks ARP / SEQ in place of the tempo (9.13)", n >= 7 && n <= 9, d);
    }
    {   /* INIT answers how hard a key is played, a little: the amp envelope times VEL into both amplifiers, by ATTEN 1
         * (docs/reviews/DECISIONS.md). A hard key as loud as INIT was before; one at 40 about 2 dB under it; the end silent */
        double hard, soft, tail, was;
        int c, n = 0;
        w_new(), w_master(0.8f), w_engine(1, EN_QUARTET, 0), hush();
        for (c = 0; c < QT_NCABLE; c++)
            n += P.t[1].synth[QT_C0 + 3 * c] != 0;
        note(48, 127), rec(0.5), hard = rms(0.1, 0.4), note(48, 0), rec(2), tail = rms(2.2, 2.5), hush();
        note(48, 40), rec(0.5), soft = rms(0.1, 0.4), note(48, 0), hush();
        for (c = 0; c < QT_NCABLE; c++)                 /* the same without the four cables, ATTEN and LEVEL as before: INIT as it was */
            w_set(1, DV_SOUND, QT_C0 + 3 * c, 0), w_set(1, DV_SOUND, QT_C0 + 3 * c + 1, 0);
        set(QT_AT1, 0), set(QT_LEVEL, 0), hush();
        note(48, 127), rec(0.5), was = rms(0.1, 0.4), note(48, 0), hush();
        snprintf(d, sizeof d, "%d cables; velocity 127 %.2f dB over 40; a hard key %+.2f dB against INIT before; after the key %.6f", n, 20 * log10(hard / soft), 20 * log10(hard / was), tail);
        ok("QUARTET's INIT: a hard key a little louder than a soft one (1 to 3 dB), as loud as INIT was, silent after",
           n == 4 && hard > soft * pow(10, 1 / 20.0) && hard < soft * pow(10, 3 / 20.0) && fabs(20 * log10(hard / was)) < 0.3 && tail < 1e-4, d);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
