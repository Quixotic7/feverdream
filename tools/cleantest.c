/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A clean sound (docs/DEVICES-PLAN.md 7.5): no steady offset out of any instrument, six notes of each at its default
 * level leave room, the master's way out is a limiter that touches nothing under -1 dB and lets nothing past 0 dB,
 * and a voice taken for a new note, or a key struck again, makes no click. Each instrument at its defaults, played by
 * the commands the page sends, into memory: make clean-test. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && *detail ? "  " : "", detail ? detail : "");
    if (!pass)
        failed++;
}
static int C(int op, int t, int a, int b, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, -1, a, b, 0, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
#define NOTE(t, p, v) C(FC_PAD, t, p, v, 0)

/* the instruments that sound with nothing loaded (MULTI and ZONES play sound files: no sound, no test) */
static const struct { int en; const char *name; } EN[] = {
    { EN_SUB, "SUB" }, { EN_FM, "FM" }, { EN_PLUCK, "PLUCK" }, { EN_TONE, "FM TONE" }, { EN_ELASTI, "ELASTICAT" },
    { EN_JUNE, "JUNE" }, { EN_QUARTET, "QUARTET" }, { EN_WAVES, "WAVES" }, { EN_STRUM, "STRUM" }, { EN_EVIL, "EVIL GENIUS" },
    { EN_BRACKISH, "BRACKISH" }, { EN_BADREC, "BAD RECEPTION" },
};
#define NEN ((int)(sizeof EN / sizeof EN[0]))

static float L[128 * 3445], R[128 * 3445];
static int nfr;
static void render(int blocks)
{
    int i;
    for (i = 0; i < blocks; i++) {
        const float *o = w_render(128);
        if (nfr + 128 <= (int)(sizeof L / sizeof L[0])) {
            memcpy(L + nfr, o, 128 * sizeof(float)), memcpy(R + nfr, o + 128, 128 * sizeof(float));
            nfr += 128;
        }
    }
}
static void fresh(int en)
{
    w_init(), w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0);
    C(FC_ENGINE, 0, en, 0, 0);
    nfr = 0;
}
static float peak(int from, int to)
{
    float p = 0;
    int i;
    for (i = from; i < to; i++) {
        if (fabsf(L[i]) > p) p = fabsf(L[i]);
        if (fabsf(R[i]) > p) p = fabsf(R[i]);
    }
    return p;
}
/* the sharpest corner: the most the step from one sample to the next changes. A sound cut short, or begun at a level
 * not its own, is a corner far sharper than its waves' own; a step alone would not show it under a saw's edges */
static float steep(int from, int to)
{
    float s = 0;
    int i;
    for (i = from + 2; i < to; i++) {
        const float a = fabsf(L[i] - 2 * L[i - 1] + L[i - 2]), b = fabsf(R[i] - 2 * R[i - 1] + R[i - 2]);
        if (a > s) s = a;
        if (b > s) s = b;
    }
    return s;
}
#define CORNER_FLOOR 0.0015f            /* a corner this small (-56 dB) is no click: under it, a sound is its own */
static const int CHORD[10] = { 48, 52, 55, 59, 62, 64, 67, 71, 74, 76 };

int main(void)
{
    char d[1024];
    int e, i;

    /* ---- no steady offset: six notes held three seconds, the last second's mean on each side */
    {
        int bad = 0;
        d[0] = 0;
        for (e = 0; e < NEN; e++) {
            double ml = 0, mr = 0, rms = 0;
            fresh(EN[e].en);
            for (i = 0; i < 6; i++)
                NOTE(0, CHORD[i], 110);
            render(1034);
            for (i = nfr - 44100; i < nfr; i++)
                ml += L[i], mr += R[i], rms += (double)L[i] * L[i];
            ml /= 44100, mr /= 44100, rms = sqrt(rms / 44100);
            if (fabs(ml) > 0.002 || fabs(mr) > 0.002)
                bad++, snprintf(d + strlen(d), sizeof d - strlen(d), "%s %.4f/%.4f (rms %.3f); ", EN[e].name, ml, mr, rms);
        }
        ok("no instrument puts out a steady offset (six notes held, the mean under 0.002)", !bad, bad ? d : "every one");
    }

    /* ---- headroom: six notes at velocity 127, the default level, fader and master: between -18 and -6 dB at the way out */
    {
        int bad = 0;
        d[0] = 0;
        for (e = 0; e < NEN; e++) {
            float p;
            if (EN[e].en == EN_ELASTI || EN[e].en == EN_BADREC)     /* (it plays a sound file, and none is loaded: its level is the file's. A radio's is its stations', and there is none here: tools/badrectest.c) */
                continue;
            fresh(EN[e].en);
            for (i = 0; i < 6; i++)
                NOTE(0, CHORD[i], 127);
            render(689);
            p = peak(0, nfr);
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s %.1f; ", EN[e].name, 20 * log10f(p > 1e-6f ? p : 1e-6f));
            if (p > 0.5012f || p < 0.1259f)
                bad++;
        }
        ok("six notes of each instrument at its defaults peak between -18 and -6 dB (dB)", !bad, d);
    }

    /* ---- under -1 dB the way out is the mix as it is: one SUB note with the master at 0.8 (no gain) and at 0.4 (a
     * quarter): the second is the first at a quarter, sample for sample, as a line and not a curve would have it */
    {
        static float hi[128 * 200];
        float p, worst = 0;
        fresh(EN_SUB);
        NOTE(0, 57, 90);
        render(200);
        memcpy(hi, L, sizeof hi), p = peak(0, nfr);
        fresh(EN_SUB);
        w_master(0.4f);
        NOTE(0, 57, 90);
        render(200);
        for (i = 0; i < nfr; i++)
            if (fabsf(hi[i] * 0.25f - L[i]) > worst) worst = fabsf(hi[i] * 0.25f - L[i]);
        snprintf(d, sizeof d, "peak %.3f; at a quarter of the gain, at most %.5f from a quarter of the sound", p, worst);
        ok("a quiet sound passes the master untouched (no shaping, no gain)", p > 0.05f && p < 0.85f && worst < 1e-4f, d);
    }

    /* ---- the limiter: eight tracks of FM chords, faders and master at the top. Nothing past 0 dB, and its work is shown */
    {
        int t, over = 0;
        float p, worst = 1;
        w_init(), w_new(), w_bpm(120), nfr = 0;
        w_master(1.0f);
        for (t = 0; t < FD_NT; t++) {
            C(FC_TRACK_TYPE, t, TY_SYNTH, 0, 0);
            C(FC_ENGINE, t, EN_FM, 0, 0);
            w_set(t, DV_MIX, MX_LEVEL, 1.0f);
            for (i = 0; i < 6; i++)
                NOTE(t, CHORD[i] + t, 127);
        }
        for (i = 0; i < 400; i++) {
            render(1);
            if (d_limit() < worst) worst = d_limit();
        }
        p = peak(0, nfr);
        for (i = 0; i < nfr; i++)
            over += fabsf(L[i]) > 1.0f || fabsf(R[i]) > 1.0f;
        snprintf(d, sizeof d, "peak %.4f, %d samples past 0 dB; the limiter took %.1f dB at most, and says so", p, over, -20 * log10f(worst));
        ok("eight loud tracks: the limiter lets nothing past 0 dB and shows its work", !over && p <= 1.0f && worst < 0.7f, d);
    }

    /* ---- a voice switched makes no click: ten notes on each (more than any has voices), a new one every 12 ms, then
     * one key struck eight times 25 ms apart. No corner sharper than the same instrument's
     * own steepest, with the notes held and nothing switched (a margin of a quarter) */
    {
        int bad = 0;
        d[0] = 0;
        for (e = 0; e < NEN; e++) {
            float own, sw, sw2;
            int k;
            own = 0;                                    /* its own: six notes begun 12 ms apart and held, nothing taken; the low six, then the high six */
            for (k = 0; k < 2; k++) {
                float o2;
                fresh(EN[e].en);
                for (i = 0; i < 6; i++) {
                    NOTE(0, CHORD[i + 4 * k], 110);
                    render(4);
                }
                render(260);
                o2 = steep(0, nfr);
                own = o2 > own ? o2 : own;
            }
            fresh(EN[e].en);
            for (i = 0; i < 10; i++) {                  /* (12 ms apart: the voice taken is still sounding) */
                NOTE(0, CHORD[i], 110);
                render(4);
            }
            render(40);
            sw = steep(0, nfr);
            fresh(EN[e].en);
            for (i = 0; i < 8; i++) {
                NOTE(0, 60, 110);
                render(9);
            }
            render(40);
            sw2 = steep(0, nfr);
            if (sw > own * 1.25f + CORNER_FLOOR || sw2 > own * 1.25f + CORNER_FLOOR)
                bad++;
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s %.4f/%.4f/%.4f; ", EN[e].name, own, sw, sw2);
        }
        ok("a voice taken or struck again makes no click, on every instrument (own / taken / struck again)", !bad, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
