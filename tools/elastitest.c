/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of ELASTICAT (docs/M0-AUDIT.md 103): Elasticat's engine as an instrument of this engine. It is put on a track
 * by the commands the page sends, given a sound as a sampler is, played through the engine's own calls, and what comes
 * out is measured. No sound card.
 *
 *   fd-elastitest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "elasti.h"
#include "elasti_fx.h"
#define EC_TRACKS 1
#include "third_party/elasticat/ec_dsp.h"

extern fd_param EL_PAR[EL_NP];
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
char *w_save(void);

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
static double hz(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double first = 0, last = 0;
    for (i = ia + 1; i < ib && i < nout; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)(i - 1) + (double)(-OUT[i - 1] / (OUT[i] - OUT[i - 1]));
            if (!n++)
                first = at;
            last = at;
        }
    return n > 1 ? (double)(n - 1) * FD_SR / (last - first) : 0;
}
/* how long the sound lasts between a and z: from the first to the last millisecond louder than a tenth of the loudest */
static double sounding(double a, double z)
{
    long ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), i, first = -1, last = -1;
    double top = 0;
    const int W = FD_SR / 1000;
    if (ib > nout)
        ib = nout;
    for (i = ia; i + W <= ib; i += W)
        if (rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR) > top)
            top = rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR);
    for (i = ia; i + W <= ib; i += W)
        if (rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR) > top * 0.1) {
            if (first < 0)
                first = i;
            last = i + W;
        }
    return first < 0 ? 0 : (double)(last - first) / FD_SR;
}
/* how many separate bursts are in what was recorded: stretches louder than a twentieth of the loudest half millisecond,
 * four milliseconds of quiet between one and the next */
static int bursts(void)
{
    const int W = FD_SR / 2000, GAP = 8;
    long i;
    double top = 0;
    int n = 0, quiet = GAP;
    for (i = 0; i + W <= nout; i += W)
        if (rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR) > top)
            top = rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR);
    for (i = 0; i + W <= nout; i += W) {
        if (rmsof(OUT, (double)i / FD_SR, (double)(i + W) / FD_SR) > top * 0.05) {
            n += quiet >= GAP;
            quiet = 0;
        } else
            quiet++;
    }
    return n;
}
static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static void hush(void)
{
    int i;
    w_play(0);
    for (i = 0; i < 4; i++)
        nout = 0, rec(0.5);
    nout = 0;
}
static void set(int id, float real)         /* a value, as it is shown */
{
    const fd_param *p = &EL_PAR[id];
    float v = real;
    if (p->kind == K_CONT)
        v = p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
/* a sound handed to track 1 as a page hands one: 24 bytes of name, then its frames. place: which of its sixteen */
static void sound_at(int place, const float *pcm, int n, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 1, -1, -1, -1, place, 0, 0, 0 };
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, 0);
    free(blob);
}
static void sound(const float *pcm, int n, const char *name) { sound_at(0, pcm, n, name); }
#define SN 88200
static float TONE[SN], STAIR[SN];
static float stair_hz(int i) { return 200.0f + 50.0f * (float)i; }

/* what sounds now, as keys, of a sound whose middle C is a sine at 220 Hz: a bit a semitone from key 41 up, for each at
 * least a fifth as loud as the loudest; none when all but silent. How loud each is stays in HEARD */
static double HEARD[43];
static uint64_t keys_heard(double secs)
{
    double *a = HEARD, top = 0;
    uint64_t got = 0;
    int k;
    long i;
    nout = 0, rec(secs);
    for (k = 0; k < 43; k++) {
        const double w = 6.283185307179586 * 220.0 * pow(2, (k - 19) / 12.0) / FD_SR;
        double c = 0, q = 0;
        for (i = 0; i < nout; i++) {
            const double g = OUT[i] * (0.5 - 0.5 * cos(6.283185307179586 * (double)i / (double)nout));
            c += g * cos(w * (double)i), q += g * sin(w * (double)i);
        }
        a[k] = 2 * sqrt(c * c + q * q) / (double)nout;
        top = a[k] > top ? a[k] : top;
    }
    for (k = 0; k < 43 && top > 0.0005; k++)
        got |= (uint64_t)(a[k] > top * 0.2) << k;
    return got;
}
/* how strong what was heard is about a key: with its neighbour on either side */
static double about(int key) { const double *a = HEARD + key - 41; return a[-1] * a[-1] + a[0] * a[0] + a[1] * a[1]; }
#define KEYB(key) (1ull << ((key) - 41))
static void keys_say(char *d, size_t n, uint64_t want, uint64_t got)
{
    int k;
    snprintf(d, n, "wanted");
    for (k = 0; k < 43; k++)
        if (want >> k & 1) snprintf(d + strlen(d), n - strlen(d), " %d", k + 41);
    snprintf(d + strlen(d), n - strlen(d), ", heard");
    for (k = 0; k < 43; k++)
        if (got >> k & 1) snprintf(d + strlen(d), n - strlen(d), " %d", k + 41);
}
/* chords on TRIG (docs/M0-AUDIT.md 710, 711): every held key at its own pitch, by what is heard */
static void test_chords(void)
{
    static const int CH[][9] = {                /* in the order they are pressed; the first below, on and above middle C */
        { 2, 57, 58 }, { 2, 57, 59 }, { 2, 57, 60 }, { 2, 57, 61 }, { 2, 57, 62 }, { 2, 57, 64 }, { 2, 57, 66 }, { 2, 57, 69 },
        { 2, 60, 67 }, { 2, 60, 53 }, { 2, 62, 69 }, { 2, 64, 57 }, { 2, 72, 60 },
        { 3, 57, 60, 64 }, { 3, 60, 64, 67 }, { 3, 65, 62, 57 },
        { 8, 57, 59, 60, 62, 64, 65, 67, 69 }, { 8, 60, 53, 55, 57, 64, 67, 69, 72 }, { 8, 67, 72, 53, 57, 62, 60, 64, 55 },
    };
    static const int WARPS[] = { 0, 2, 3, 12, 13 };
    char d[300] = "";
    int i, k, bad, n;
    uint64_t want, got;
    w_new(), w_master(0.8f), w_engine(1, EN_ELASTI, 0), sound(TONE, SN, "TONE");
    set(EL_MACH, ELM_TRIG), set(EL_LEVEL, 12);
    for (bad = i = n = 0; i < (int)(sizeof CH / sizeof *CH); i++) {
        int gap;
        for (gap = 0; gap < 2; gap++) {                 /* at once, and a tenth of a second apart */
            uint64_t first;
            hush();
            for (want = 0, k = 1; k <= CH[i][0]; k++) {
                note(CH[i][k], 100), want |= KEYB(CH[i][k]);
                if (gap) rec(0.1);
            }
            rec(0.3), got = keys_heard(0.5), n++;
            if (got != want && !bad++) keys_say(d, sizeof d, want, got);
            first = KEYB(CH[i][1]);
            note(CH[i][1], 0), rec(0.6), got = keys_heard(0.5), n++;    /* the first let go first */
            if (got != (want & ~first) && !bad++) keys_say(d, sizeof d, want & ~first, got);
            for (k = 2; k <= CH[i][0]; k++) note(CH[i][k], 0);
        }
    }
    if (!bad) snprintf(d, sizeof d, "%d chords", n);
    else snprintf(d + strlen(d), sizeof d - strlen(d), " (the first of %d of %d)", bad, n);
    ok("TRIG: chords of two, three and eight keys, each key at its own pitch, and still when the first is let go", !bad, d);
    {   /* keys come and go by chance, up to eight at once */
        uint32_t r = 710;
        d[0] = 0;
        hush();
        for (want = 0, bad = i = 0; i < 120; i++) {
            int key, on;
            r = r * 1664525u + 1013904223u, key = 53 + (int)((r >> 16) % 20);
            on = !(want & KEYB(key));
            if (on && __builtin_popcountll(want) >= 8) continue;
            note(key, on ? 100 : 0), want ^= KEYB(key);
            rec(0.5), got = keys_heard(0.5);
            if (got != want && !bad++) keys_say(d, sizeof d, want, got), snprintf(d + strlen(d), sizeof d - strlen(d), " at move %d", i);
        }
        for (; want; want &= want - 1) note(41 + __builtin_ctzll(want), 0);
        snprintf(d + strlen(d), sizeof d - strlen(d), "%s%d of 120 wrong", bad ? "; " : "", bad);
        ok("TRIG: keys come and go in any order, and every key held is heard at its own pitch", !bad, d);
    }
    for (bad = 0, d[0] = 0, i = 0; i < 5; i++) {       /* (a warp's grains spread a sine over its neighbours: about the key, against about where 710 put it) */
        double right, wrong, first;
        w_set(1, DV_SOUND, EL_MODE, (float)WARPS[i]);
        hush(), note(57, 100), rec(0.2), note(57, 0);      /* (a note for the change of warp to fade across) */
        hush();
        note(57, 100), note(69, 100), rec(0.3), keys_heard(0.8), note(57, 0), note(69, 0);
        right = about(69), wrong = about(66), first = about(57);
        snprintf(d + strlen(d), sizeof d - strlen(d), "%swarp %d: %.0f to 1", i ? ", " : "", WARPS[i], right / (wrong + 1e-9));
        bad += !(right > 4 * wrong && first > 4 * wrong);
    }
    w_set(1, DV_SOUND, EL_MODE, 0);
    ok("TRIG: a chord is right on the warps too", !bad, d);
    {   /* PITCH: once for every key, set before the chord and turned under it */
        uint64_t a, b;
        set(EL_PITCH, 5), hush();
        note(57, 100), note(64, 100), rec(0.3), a = keys_heard(0.5);
        set(EL_PITCH, -2), rec(0.3), b = keys_heard(0.5);
        note(57, 0), note(64, 0), set(EL_PITCH, 0);
        keys_say(d, sizeof d, KEYB(62) | KEYB(69), a), snprintf(d + strlen(d), sizeof d - strlen(d), "; turned: "), keys_say(d + strlen(d), sizeof d - strlen(d), KEYB(55) | KEYB(62), b);
        ok("TRIG: PITCH moves every key of a chord by the same", a == (KEYB(62) | KEYB(69)) && b == (KEYB(55) | KEYB(62)), d);
    }
    {   /* the machine turned to LOOP under a chord: the loop goes to its own pitch, the chord key stays where it is */
        hush();
        note(57, 100), note(64, 100), rec(0.3), w_play(1), w_set(1, DV_SOUND, EL_MACH, ELM_LOOP), rec(0.4), got = keys_heard(0.5);
        w_play(0), note(57, 0), note(64, 0), w_set(1, DV_SOUND, EL_MACH, ELM_TRIG);
        keys_say(d, sizeof d, KEYB(60) | KEYB(64), got);
        ok("TRIG: a chord note held as the machine is turned to LOOP keeps its pitch", got == (KEYB(60) | KEYB(64)), d);
    }
    hush();
}

int main(void)
{
    char d[200];
    float view[EL_VIEW];
    const fd_devtype *ty;
    int i, k;
    for (i = 0; i < SN; i++) {
        const int seg = i / (SN / 16);
        TONE[i] = 0.5f * sinf(6.2831853f * 220.0f * (float)i / FD_SR);
        STAIR[i] = 0.5f * sinf(6.2831853f * stair_hz(seg) * (float)(i % (SN / 16)) / FD_SR);       /* sixteen stretches, each its own tone */
    }
    el_setup();
    w_new();
    w_master(0.8f);

    {   /* the device: its name, its values, each on a page once, labels a Move row can hold */
        int seen[EL_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_ELASTI);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < EL_NP; i++)
                once &= seen[i] == 1, lab &= strlen(EL_PAR[i].label) <= 9 && EL_PAR[i].id == i;
        }
        snprintf(d, sizeof d, "%s, %d values on %d pages", ty ? ty->dev->name : "?", n, ty ? ty->dev->npage : 0);
        ok("ELASTICAT is a device with 116 values, each on a page once, and labels of nine letters at the most", ty && ty->dev->npar == EL_NP && EL_NP == 116 && once && lab && n == EL_NP, d);
        snprintf(d, sizeof d, "the engine asks %zu bytes, a state has %u", ec_dsp_mem_size(), (unsigned)E_ELASTI.state_size);
        ok("a state has room for an engine of one track", ec_dsp_mem_size() + 4096 < E_ELASTI.state_size, d);
    }

    w_engine(1, EN_ELASTI, 0);
    rec(0.05);
    {   /* no sound yet: silent, and nothing falls over */
        note(60, 100), rec(0.3), note(60, 0), rec(0.1);
        snprintf(d, sizeof d, "rms %.5f", rms(0, 0.4));
        ok("with no sound to read it is silent", rms(0, 0.4) < 1e-5 && P.t[1].engine == EN_ELASTI, d);
    }

    sound(TONE, SN, "TONE");
    hush();
    {   /* TRIG: the stretch at the note's pitch, for as long as the key is held */
        double f0, f1, on, off;
        set(EL_MACH, ELM_TRIG);
        note(60, 100), rec(0.5), f0 = hz(0.1, 0.45), on = rms(0.1, 0.45);
        note(60, 0), rec(0.4), off = rms(0.7, 0.9);
        nout = 0, note(72, 100), rec(0.5), f1 = hz(0.1, 0.45), note(72, 0), rec(0.3);
        snprintf(d, sizeof d, "middle C: %.1f Hz at %.3f, then %.5f; an octave up: %.1f Hz", f0, on, off, f1);
        ok("TRIG plays the sound at the note's pitch and stops when the key is let go", fabs(f0 - 220) < 2 && fabs(f1 - 440) < 4 && on > 0.05 && off < 0.002, d);
    }
    hush();
    {   /* more keys at once: chord notes */
        double one, two;
        note(60, 100), rec(0.4), one = rms(0.1, 0.4);
        note(67, 100), rec(0.4), two = rms(0.5, 0.8);
        el_view(1, view);
        note(60, 0), note(67, 0), rec(0.5);
        snprintf(d, sizeof d, "one %.3f, two %.3f, then %.5f", one, two, rms(1.1, 1.3));
        ok("TRIG: a second key held is a chord note", two > one * 1.15 && rms(1.1, 1.3) < 0.002, d);
    }
    hush();
    sound(STAIR, SN, "STAIR");
    hush();
    {   /* SLICE: a note is a slice */
        double f[3];
        set(EL_MACH, ELM_SLICE);
        note(60, 100), rec(0.1), f[0] = hz(0.01, 0.09), note(60, 0), rec(0.3);
        nout = 0, note(63, 100), rec(0.1), f[1] = hz(0.01, 0.09), note(63, 0), rec(0.3);
        nout = 0, note(60 + 16 + 5, 100), rec(0.1), f[2] = hz(0.01, 0.09), note(60 + 16 + 5, 0), rec(0.3);
        snprintf(d, sizeof d, "middle C %.0f Hz (%.0f), three up %.0f (%.0f), twenty-one up %.0f (%.0f)", f[0], stair_hz(0), f[1], stair_hz(3), f[2], stair_hz(5));
        ok("SLICE: middle C is the first slice, each key up the next, and round again past the last", fabs(f[0] - stair_hz(0)) < 6 && fabs(f[1] - stair_hz(3)) < 6 && fabs(f[2] - stair_hz(5)) < 6, d);
    }
    hush();
    {   /* S.POLY: two at once */
        int v2;
        set(EL_MACH, ELM_POLY), set(EL_POLY, 1);
        note(60, 100), note(64, 100), rec(0.05);
        el_view(1, view), v2 = (int)view[4];
        note(60, 0), note(64, 0), rec(0.4);
        snprintf(d, sizeof d, "%d voices", v2);
        ok("S.POLY sounds two slices at once", v2 == 2, d);
        set(EL_POLY, 0);
    }
    hush();
    sound(TONE, SN, "TONE");
    hush();
    {   /* LOOP: with the transport; a note opens it */
        double before, after, stopped, held, let;
        w_new(), w_master(0.8f), w_engine(1, EN_ELASTI, 0), sound(TONE, SN, "TONE");
        hush();
        set(EL_MACH, ELM_LOOP);
        w_play(1);
        rec(0.3), before = rms(0.05, 0.3);
        note(60, 100), rec(0.1), note(60, 0), rec(0.5), after = rms(0.6, 0.9);
        w_play(0);
        rec(0.5), stopped = rms(1.2, 1.4);
        nout = 0, note(60, 100), rec(0.3), held = rms(0.1, 0.3), note(60, 0), rec(0.4), let = rms(0.5, 0.7);
        snprintf(d, sizeof d, "playing, before a note %.5f, after it %.3f; stopped %.5f; then a key held %.3f, let go %.5f", before, after, stopped, held, let);
        ok("LOOP: playing, it runs once a note has opened it, and stops with the transport; stopped, a key plays it while held",
           held > 0.05 && let < 0.002 && before < 1e-4 && after > 0.05 && stopped < 0.002, d);
    }
    hush();
    {   /* every warp makes sound */
        char bad[120] = "";
        int good = 0;
        set(EL_MACH, ELM_TRIG);
        for (i = 0; i < EL_NWARP; i++) {
            double r;
            w_set(1, DV_SOUND, EL_MODE, (float)i);
            nout = 0, rec(0.3);
            nout = 0, note(60, 100), rec(0.6), r = rms(0.2, 0.6), note(60, 0), rec(0.4);
            if (r > 0.01 && r < 1.5)
                good++;
            else
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s %.4f", EL_PAR[EL_MODE].choices[i], r);
        }
        w_set(1, DV_SOUND, EL_MODE, 0);
        snprintf(d, sizeof d, "%d of %d sound%s%s", good, EL_NWARP, bad[0] ? "; not:" : "", bad);
        ok("each of the fourteen warps makes sound", good == EL_NWARP && EL_NWARP == 14, d);
    }
    hush();
    {   /* STRTCH, the clean stretch: the tempo sets how long the sound lasts and PITCH how high it is, and neither moves
         * the other. A sound of two seconds, sixteen steps long: at 120 it lasts what it lasts */
        static float BURST[SN], CLICK[SN];
        static float TAPE_OUT[2 * FD_SR];
        const int STR = EL_NWARP - 1, PITCHW = 5;
        const int at[8] = { 1764, 12789, 23814, 37044, 45864, 59094, 68355, 79380 };    /* eight clicks, none on the sound's first frame */
        double len0, f0, len7, f7, len2, f2, corr, diff;
        int n05, n15, p05, p15;
        for (i = 0; i < SN; i++) {                      /* a tone of three harmonics from a tenth of the way to six tenths */
            const double ph = 6.283185307 * 220.0 * (double)i / FD_SR;
            const int in = i - SN / 10, out = SN * 6 / 10 - i;
            const float g = in < 0 || out < 0 ? 0 : in < 220 ? (float)in / 220 : out < 220 ? (float)out / 220 : 1;
            BURST[i] = g * (float)(0.4 * sin(ph) + 0.12 * sin(2 * ph) + 0.06 * sin(3 * ph));
            CLICK[i] = 0;
        }
        for (k = 0; k < 8; k++)                         /* a click: four milliseconds of 3 kHz dying away */
            for (i = 0; i < 180; i++)
                CLICK[at[k] + i] = 0.7f * sinf(6.2831853f * 3000.0f * (float)i / FD_SR) * expf(-(float)i / 40.0f);
        w_new(), w_master(0.8f), w_engine(1, EN_ELASTI, 0);
        set(EL_MACH, ELM_TRIG);
        /* (1) and (2): how long the tone lasts and how high it is */
#define PLAY(secs) (hush(), note(60, 100), rec(secs), note(60, 0))
        sound(BURST, SN, "BURST");
        hush();
        w_bpm(120);
        w_set(1, DV_SOUND, EL_MODE, (float)STR);
        PLAY(2.0), len0 = sounding(0, 2.0), f0 = hz(0.4, 1.0);
        set(EL_PITCH, 7);
        PLAY(2.0), len7 = sounding(0, 2.0), f7 = hz(0.4, 1.0);
        set(EL_PITCH, 0);
        w_bpm(240);
        PLAY(1.0), len2 = sounding(0, 1.0), f2 = hz(0.2, 0.5);
        w_bpm(120);
        snprintf(d, sizeof d, "at 120: %.4f s at %.2f Hz; PITCH +7: %.4f s (%+.2f%%) at %.2f Hz (%.2f wanted, %+.2f%%)", len0, f0, len7, 100 * (len7 / len0 - 1), f7,
                 f0 * pow(2, 7.0 / 12), 100 * (f7 / (f0 * pow(2, 7.0 / 12)) - 1));
        ok("STRTCH: PITCH up seven semitones raises the tone by a fifth and leaves how long it lasts alone",
           fabs(len0 - 1.0) < 0.01 && fabs(f0 - 220) < 2.2 && fabs(len7 / len0 - 1) < 0.01 && fabs(f7 / (f0 * pow(2, 7.0 / 12)) - 1) < 0.01, d);
        snprintf(d, sizeof d, "at 240: %.4f s (half is %.4f, %+.2f%%) at %.2f Hz (%+.2f%%)", len2, len0 / 2, 100 * (len2 / (len0 / 2) - 1), f2, 100 * (f2 / f0 - 1));
        ok("STRTCH: twice the tempo halves how long it lasts and leaves the pitch alone", fabs(len2 / (len0 / 2) - 1) < 0.01 && fabs(f2 / f0 - 1) < 0.01, d);
        /* (3): eight clicks in, eight out, at half speed and at one and a half times; PITCH's own count beside it */
        sound(CLICK, SN, "CLICK");
        hush();
        w_bpm(60), PLAY(3.96), n05 = bursts();
        w_bpm(180), PLAY(1.32), n15 = bursts();
        w_set(1, DV_SOUND, EL_MODE, (float)PITCHW);
        w_bpm(60), PLAY(3.96), p05 = bursts();
        w_bpm(180), PLAY(1.32), p15 = bursts();
        w_bpm(120);
        snprintf(d, sizeof d, "eight clicks: at half speed %d, at one and a half times %d (the PITCH warp: %d and %d)", n05, n15, p05, p15);
        ok("STRTCH: a click is heard once, at half speed and at one and a half times", n05 == 8 && n15 == 8, d);
        /* (4): at the sound's own speed and pitch it is TAPE */
        sound(STAIR, SN, "STAIR");
        hush();
        w_set(1, DV_SOUND, EL_MODE, 0);
        PLAY(0.3);                                      /* (a note for the change of warp to fade across: MODE FADE) */
        PLAY(1.9), memcpy(TAPE_OUT, OUT, sizeof TAPE_OUT);
        w_set(1, DV_SOUND, EL_MODE, (float)STR);
        PLAY(0.3);
        PLAY(1.9);
        {
            double sab = 0, saa = 0, sbb = 0, sd = 0;
            long j;
            for (j = 0; j < nout; j++)
                sab += (double)OUT[j] * TAPE_OUT[j], saa += (double)OUT[j] * OUT[j], sbb += (double)TAPE_OUT[j] * TAPE_OUT[j], sd += (double)(OUT[j] - TAPE_OUT[j]) * (OUT[j] - TAPE_OUT[j]);
            corr = sab / sqrt(saa * sbb + 1e-30), diff = sqrt(sd / (sbb + 1e-30));
        }
        w_set(1, DV_SOUND, EL_MODE, 0);
#undef PLAY
        snprintf(d, sizeof d, "against TAPE over 1.9 s: correlation %.5f, the difference %.2f%% of TAPE's level", corr, 100 * diff);
        ok("STRTCH: at the sound's own speed and pitch it gives what TAPE gives", corr > 0.99 && diff < 0.02, d);
        w_new(), w_master(0.8f), w_engine(1, EN_ELASTI, 0), sound(TONE, SN, "TONE");
        set(EL_MACH, ELM_TRIG);
    }
    hush();
    {   /* values: level, pitch, the filter */
        double full, half, f, open, shut;
        note(60, 100), rec(0.4), full = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_LEVEL, 40);
        nout = 0, note(60, 100), rec(0.4), half = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_LEVEL, 78.74f), set(EL_PITCH, 12);
        nout = 0, note(60, 100), rec(0.4), f = hz(0.1, 0.4), open = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_CUT, 60);
        nout = 0, note(60, 100), rec(0.4), shut = rms(0.2, 0.4), note(60, 0), rec(0.3);
        set(EL_CUT, 20000), set(EL_PITCH, 0);
        snprintf(d, sizeof d, "level 79: %.3f, 40: %.3f; pitch +12: %.1f Hz; cutoff open %.3f, at 60 Hz %.4f", full, half, f, open, shut);
        ok("LEVEL, PITCH and CUTOFF do what they say", half < full * 0.6 && half > full * 0.4 && fabs(f - 440) < 4 && shut < open * 0.2, d);
    }
    hush();
    {   /* a value past the thirty-second, undone and done again */
        fd_reply r;
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, DV_SOUND, -1, EL_M3, -1, 0, 0.6f };
        const float was = P.t[1].synth[EL_M3];
        float is, un;
        fd_cmd_apply(&k, 0, 0, &r), is = P.t[1].synth[EL_M3];
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0), un = P.t[1].synth[EL_M3];
        K(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
        snprintf(d, sizeof d, "MACRO 3 (value %d): %.2f, set %.2f, undone %.2f, again %.2f", EL_M3, was, is, un, P.t[1].synth[EL_M3]);
        ok("a value past the thirty-second is set, undone and done again", fabsf(is - 0.6f) < 1e-4f && fabsf(P.t[1].synth[EL_M3] - 0.6f) < 1e-4f, d);
    }
    {   /* a step's lock is the track's value from its note to the next */
        double a, b;
        w_set(1, DV_SOUND, EL_MACH, ELM_TRIG);
        w_bpm(120);
        w_toggle(1, 0, 0, 60), w_toggle(1, 0, 4, 60);
        w_lock(1, 0, 4, EL_LEVEL, 0.2f);
        hush();
        rec(1.5), nout = 0;
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.02, 0.1), b = rms(0.52, 0.6);
        snprintf(d, sizeof d, "step 1 %.3f, step 5 with LEVEL locked at 20: %.3f", a, b);
        ok("a step's lock on LEVEL is heard on its note", a > 0.05 && b < a * 0.45 && b > a * 0.1, d);
        w_toggle(1, 0, 0, 60), w_toggle(1, 0, 4, 60);
    }
    hush();
    {   /* sixteen sounds, and SAMPLE says which it reads (docs/M0-AUDIT.md 110) */
        static float HI[SN];
        double f1, f2, f5, fb;
        char *txt;
        int named;
        for (i = 0; i < SN; i++)
            HI[i] = 0.5f * sinf(6.2831853f * 440.0f * (float)i / FD_SR);
        for (i = 0; i < EL_NP; i++)
            w_set(1, DV_SOUND, i, EL_PAR[i].def);
        set(EL_MACH, ELM_TRIG);
        sound(TONE, SN, "TONE"), sound_at(1, HI, SN, "HI");
        hush();
        nout = 0, note(60, 100), rec(0.5), f1 = hz(0.1, 0.45), note(60, 0), rec(0.3);
        set(EL_SAMPLE, 2);
        nout = 0, note(60, 100), rec(0.5), f2 = hz(0.1, 0.45), note(60, 0), rec(0.3);
        set(EL_SAMPLE, 5);                              /* a place that holds nothing: what it read goes on */
        nout = 0, note(60, 100), rec(0.5), f5 = hz(0.1, 0.45), note(60, 0), rec(0.3);
        set(EL_SAMPLE, 1);
        nout = 0, note(60, 100), rec(0.5), fb = hz(0.1, 0.45), note(60, 0), rec(0.3);
        snprintf(d, sizeof d, "SAMPLE 1: %.1f Hz; 2: %.1f Hz; 5, which holds nothing: %.1f Hz; 1 again: %.1f Hz", f1, f2, f5, fb);
        ok("it holds sixteen sounds and SAMPLE says which it reads; a place that holds nothing leaves it the one it read", fabs(f1 - 220) < 2 && fabs(f2 - 440) < 4 && fabs(f5 - 440) < 4 && fabs(fb - 220) < 2, d);
        snprintf(P.t[1].slot[1].path, sizeof P.t[1].slot[1].path, "proj:hi-00000001.wav");
        txt = w_save(), named = txt && strstr(txt, "proj:hi-00000001.wav") != 0;
        {
            fd_reply r;
            const fd_cmd kc = { FC_SOUNDS_CLEAN, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            memset(&r, 0, sizeof r);
            fd_cmd_apply(&kc, 0, 0, &r);
        }
        snprintf(d, sizeof d, "the file names its second sound: %s; after a clean its second place holds %s", named ? "yes" : "no", P.t[1].slot[1].path);
        ok("a project names every sound of its sixteen, and a clean leaves them", named && !strcmp(P.t[1].slot[1].path, "proj:hi-00000001.wav"), d);
        set(EL_SAMPLE, 1);
        {   /* a step locks which: that step plays it, the next plays the track's own */
            const double bar = 240.0 / P.bpm;
            double fa, fb2;
            w_toggle(1, 5, 0, 60), w_toggle(1, 5, 8, 60);
            K(FC_PARAM_SET, 1, 5, DV_SOUND, EL_SAMPLE, 0, 0, 2.0f);
            hush();
            K(FC_LAUNCH, 1, 5, -1, 0, 0, 0, 0), w_play(1);
            nout = 0, rec(bar), fa = hz(0.01, 0.01 + bar / 20), fb2 = hz(bar / 2 + 0.01, bar / 2 + 0.01 + bar / 20);
            w_play(0);
            snprintf(d, sizeof d, "the step locked to its second sound: %.1f Hz; the next step: %.1f Hz (%d locks)", fa, fb2, P.t[1].clip[5].nl);
            ok("a step that locks SAMPLE plays that sound, and the step after it the track's own", fabs(fa - 440) < 8 && fabs(fb2 - 220) < 4, d);
        }
    }
    hush();
    {   /* the project file: the device, all its values, and nothing lost when it is read again */
        char *txt = w_save(), *copy = txt ? strdup(txt) : 0;
        float keep[EL_NP];
        int same = 1;
        set(EL_GSIZE, 120), set(EL_MODE, 3), w_set(1, DV_SOUND, EL_MOD0 + 3, 9);
        txt = w_save(), free(copy), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].synth, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k, copy, (int)strlen(copy), &r);
        }
        for (i = 0; i < EL_NP; i++)
            same &= fabsf(P.t[1].synth[i] - keep[i]) < 1e-4f;
        snprintf(d, sizeof d, "the file names it: %s; read again: engine %d, WARP %d, MOD 2 SRC %d", copy && strstr(copy, "\"type\":27") ? "yes" : "no", P.t[1].engine,
                 (int)P.t[1].synth[EL_MODE], (int)P.t[1].synth[EL_MOD0 + 3]);
        ok("a project keeps ELASTICAT and its 116 values", copy && strstr(copy, "\"type\":27") && P.t[1].engine == EN_ELASTI && same, d);
        free(copy);
    }
    {   /* Elasticat's effect machines as effects (elasti_fx.c): each on a track that holds a note of SUB's */
        static float DRY[44100];
        int bad = 0, quiet = 0, same = 0, mixbad = 0, longn = 0, k2, st0, st1, st2;
        char who[120] = "", whomix[120] = "";
        double dry;
        for (k2 = -1; k2 < ECF_N; k2++) {
            const fd_devtype *y = k2 < 0 ? 0 : r_type_ins(IN_ECF + k2);
            double wet, diff = 0, zero = 0, mixed;
            long j;
            w_new();
            for (i = 0; i < FD_NT; i++)
                w_set(i, DV_MIX, MX_S1, 0), w_set(i, DV_MIX, MX_S2, 0);
            if (k2 >= 0) {
                if (!y || y->type != DT_ECF + k2 || strlen(y->dev->name) > 9) { bad++; continue; }
                for (i = 0; i < y->dev->npar; i++)
                    longn += strlen(y->dev->par[i].label) > 9;
                w_insadd(1, -1, IN_ECF + k2);
                if (k2 == 10) w_set(1, DV_INS1, 1, 0);          /* DJ EQ is flat until a band is moved: MID all the way down */
                if (k2 == 16) w_set(1, DV_INS1, 0, 1);          /* LIMIT lets a quiet sound by until GAIN pushes it */
            }
            nout = 0;
            rec(0.3);                                           /* its memory comes from another thread's hands, and the machine fades in */
            note(48, 100);
            nout = 0;
            rec(1.0);
            if (k2 < 0) { memcpy(DRY, OUT, sizeof DRY); dry = rms(0.2, 1.0); continue; }
            wet = rms(0.2, 1.0);
            for (j = 8820; j < 44100; j++) {
                if (!(OUT[j] == OUT[j]) || fabsf(OUT[j]) > 4) zero = 1e9;
                diff += (double)(OUT[j] - DRY[j]) * (OUT[j] - DRY[j]);
            }
            diff = sqrt(diff / (44100 - 8820));
            if (zero > 0 || wet < dry * 0.02) quiet++, snprintf(who + strlen(who), sizeof who - strlen(who), " %s(%.3f)", y->dev->name, wet);
            else if (diff < dry * 0.02) same++, snprintf(who + strlen(who), sizeof who - strlen(who), " %s=dry", y->dev->name);
            note(48, 0);
            for (i = 0; i < y->dev->npar && strcmp(y->dev->par[i].label, "MIX"); i++)
                ;
            w_set(1, DV_INS1, y->dev->par[i < y->dev->npar ? i : y->dev->npar - 1].id, 0);     /* MIX at nothing: the sound as it came */
            rec(0.6);
            note(48, 100);
            nout = 0;
            rec(1.0);
            mixed = rms(0.2, 1.0);
            if (fabs(mixed - dry) > dry * 0.08) mixbad++, snprintf(whomix + strlen(whomix), sizeof whomix - strlen(whomix), " %s(%.3f)", y->dev->name, mixed);
        }
        snprintf(d, sizeof d, "%d of 17 missing or misnamed, %d labels too long for the Move", bad, longn);
        ok("Elasticat's seventeen effect machines are effects in the list, each named in nine letters or fewer", !bad && !longn, d);
        snprintf(d, sizeof d, "dry %.3f; silent or not a number:%s%s; no different from dry:%s", dry, quiet ? "" : " none", quiet ? who : "", same ? who : " none");
        ok("each makes sound of the sound it is given, and changes it", !quiet && !same, d);
        snprintf(d, sizeof d, "not the dry level:%s", mixbad ? whomix : " none");
        ok("with MIX at nothing each gives back the sound as it came", !mixbad, d);
        w_new();
        st0 = x_states();
        for (k2 = 0; k2 < 4; k2++)
            w_insadd(1, -1, IN_ECF + 4 * k2);
        rec(0.5);
        st1 = x_states();
        for (k2 = 3; k2 >= 0; k2--)
            K(FC_INSERT_SET, 1, -1, -1, k2, 0, 0, 0);
        rec(0.3);
        st2 = x_states();
        snprintf(d, sizeof d, "large states: %d before, %d with four of them, %d after, %d still waited for", st0, st1, st2, x_waiting());
        ok("four in one chain each get their memory, and give it back when they go", st1 == st0 + 4 && st2 == st0 && !x_waiting(), d);
        {
            char *txt, *copy;
            float keep;
            w_new();
            w_insadd(2, -1, IN_ECF + 12);
            w_set(2, DV_INS1, 2, 0.75f);
            keep = P.t[2].insp[0][2];
            txt = w_save(), copy = txt ? strdup(txt) : 0;
            w_new();
            if (copy) {
                const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
                fd_reply r;
                fd_cmd_apply(&kk, copy, (int)strlen(copy), &r);
            }
            snprintf(d, sizeof d, "the file names it: %s; read again: kind %d, WOW %.2f (was %.2f)", copy && strstr(copy, "\"type\":92") ? "yes" : "no", P.t[2].ins[0], P.t[2].insp[0][2], keep);
            ok("a project keeps one of them and its values", copy && strstr(copy, "\"type\":92") && P.t[2].ins[0] == IN_ECF + 12 && fabsf(P.t[2].insp[0][2] - keep) < 1e-4f && fabsf(keep - 0.75f) < 1e-4f, d);
            free(copy);
        }
    }
    test_chords();
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
