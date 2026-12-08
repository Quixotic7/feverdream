/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the sampler (docs/M0-AUDIT.md 69): where it starts and ends, its two modes, its loop, its filter, played
 * backwards, and that a sampler written before all that is read as it sounded. No sound card: a pad of a kit is
 * struck, what comes out is kept in memory, and that is measured. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

#define PI 3.14159265358979
#define NS 22050                /* the test sounds: half a second */
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static int C(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
static void sound(const float *pcm, int n, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 0, -1, -1, -1, 0, 0, 0, 0 };
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, 0);
    free(blob);
}
#define NOUT (44100 * 4)
static float OUT[NOUT];
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout++] = o[k];
    }
}
static float peak(double a, double b)       /* the loudest frame between two times, in seconds */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    float p = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++)
        if (fabsf(OUT[i]) > p)
            p = fabsf(OUT[i]);
    return p;
}
static float step(double a, double b)       /* the largest step between two frames */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    float p = 0;
    for (i = ia < 1 ? 1 : ia; i < ib && i < nout; i++)
        if (fabsf(OUT[i] - OUT[i - 1]) > p)
            p = fabsf(OUT[i] - OUT[i - 1]);
    return p;
}
static float bin(double hz, double a, double b)        /* how much of one frequency there is between two times: a steady sine of that frequency gives its peak */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    double re = 0, im = 0;
    for (i = ia; i < ib && i < nout; i++)
        re += OUT[i] * cos(2 * PI * hz * i / FD_SR), im += OUT[i] * sin(2 * PI * hz * i / FD_SR);
    return ib > ia ? (float)(2 * sqrt(re * re + im * im) / (double)(ib - ia)) : 0;
}
static int cross(double a, double b)         /* how often the sound comes up through nothing between two times */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    int n = 0;
    for (i = ia < 1 ? 1 : ia; i < ib && i < nout; i++)
        n += OUT[i - 1] <= 0 && OUT[i] > 0;
    return n;
}
static int moves(double a, double b)         /* how many frames differ from the one before */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    int n = 0;
    for (i = ia < 1 ? 1 : ia; i < ib && i < nout; i++)
        n += OUT[i] != OUT[i - 1];
    return n;
}
static float sway(double a, double b)        /* the loudest hundredth of a second between two times, over the quietest */
{
    float lo = 1e9f, hi = 0;
    double t;
    for (t = a; t + 0.01 <= b; t += 0.01) {
        const float p = peak(t, t + 0.01);
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    return lo > 0 ? hi / lo : 1e9f;
}
static float *V(void) { return P.t[0].slot[0].p; }      /* pad 1's values, set where they lie: a note reads them as it starts */
/* a new project, the sound on pad 1, every value as a new pad has it; then the note struck, held for `held` seconds and
 * what comes out kept for `all` */
static void fresh(const float *pcm, const char *name)
{
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.5f);
    sound(pcm, NS, name);
}
static void play(double held, double all)
{
    nout = 0;
    d_note_on(0, 36, 100, 0, 0, 0);
    rec(held);
    d_note_off(0, 36);
    rec(all - held);
}
#define KATT ((float)(log(4000.0) / log(20000.0)))     /* a time on the attack's old knob (to 4 s), along its new one (to 20 s) */
#define KDR ((float)(log(1600.0) / log(12000.0)))      /* .. and on the decay's and the release's (to 8 s; to 60 s now) */
static float hz(float f) { return (float)(log(f / 60.0) / log(20000.0 / 60.0)); }       /* a frequency as the filter's knob has it */

static float TONE[NS], RISE[NS], LOW[NS], HIGH[NS], MID[NS];
int main(void)
{
    char d[400];
    float a, b, c, e;
    int i;
    for (i = 0; i < NS; i++) {
        TONE[i] = 0.5f * (float)sin(2 * PI * 441.0 * i / FD_SR);
        RISE[i] = TONE[i] * (float)i / NS;              /* quiet at its start, loud at its end */
        LOW[i] = 0.5f * (float)sin(2 * PI * 100.0 * i / FD_SR);
        MID[i] = 0.5f * (float)sin(2 * PI * 1000.0 * i / FD_SR);
        HIGH[i] = 0.5f * (float)sin(2 * PI * 5000.0 * i / FD_SR);
    }

    /* the two modes */
    fresh(TONE, "TONE");
    play(0.01, 0.8);
    a = peak(0.05, 0.1), b = peak(0.4, 0.45), c = peak(0.6, 0.8);
    snprintf(d, sizeof d, "let go after 10 ms: %.4f early, %.4f at 0.4 s, %.6f after its half second", (double)a, (double)b, (double)c);
    ok("1-SHOT plays the sound out, whatever the hand does, and ends with it", a > 0.01f && b > a * 0.9f && c < 1e-5f, d);
    V()[SM_FIN] = 0.6f, V()[SM_FOUT] = 0.6f;            /* its own two values: a fade in, and a fade out over the last of it (145 ms each) */
    play(0.01, 0.8);
    b = peak(0.0, 0.01), c = peak(0.2, 0.3), e = peak(0.46, 0.5);
    V()[SM_ATT] = 0.9f, V()[SM_DEC] = 0.1f, V()[SM_SUS] = 0, V()[SM_FIN] = 0, V()[SM_FOUT] = 0;     /* .. and the envelope's are not its */
    play(0.01, 0.8);
    snprintf(d, sizeof d, "faded: %.4f in its first 10 ms, %.4f in the middle, %.4f in its last 40 ms; with the envelope's values set instead: %.4f at 0.4 s", (double)b, (double)c, (double)e, (double)peak(0.4, 0.45));
    ok("1-SHOT has a fade in and a fade out of its own, and the envelope's attack, decay and sustain do nothing to it", b < a * 0.3f && c > a * 0.95f && e < a * 0.3f && peak(0.4, 0.45) > a * 0.9f, d);
    V()[SM_ATT] = 0, V()[SM_DEC] = 1, V()[SM_SUS] = 1;
    {   /* the two fades do not cross: the fade in comes first, and the fade out has what is left of the sound */
        float in_only, both, room;
        V()[SM_FIN] = 0.5f, V()[SM_FOUT] = 0;           /* a fade in of 63 ms */
        play(0.01, 0.8), in_only = peak(0.44, 0.47);
        V()[SM_FOUT] = 0.9f;                            /* .. and a fade out of 1.7 s, on half a second of sound: it has the 437 ms after the fade in, and no more */
        play(0.01, 0.8), both = peak(0.044, 0.064), room = peak(0.25, 0.27);
        snprintf(d, sizeof d, "with a fade in alone %.4f near the end; with a fade out longer than the sound as well: %.4f just after the fade in (it starts down from there), %.4f at the middle", (double)in_only,
                 (double)both, (double)room);
        ok("a fade out longer than what the fade in leaves begins where the fade in ends, and not before", in_only > a * 0.9f && both > a * 0.8f && room > a * 0.3f && room < a * 0.7f, d);
        V()[SM_FIN] = 0, V()[SM_FOUT] = 0;
    }
    {   /* where it is reading, for a picture: nowhere when silent, on its way through while it sounds */
        float p0, p1, p2;
        nout = 0, rec(0.3);
        p0 = d_smp_pos(0, 0);
        d_note_on(0, 36, 100, 0, 0, 0), rec(0.1), p1 = d_smp_pos(0, 0), rec(0.2), p2 = d_smp_pos(0, 0);
        d_note_off(0, 36), rec(0.5);
        snprintf(d, sizeof d, "silent %.2f; 0.1 s into half a second of sound %.3f, 0.3 s in %.3f; after it has ended %.2f", (double)p0, (double)p1, (double)p2, (double)d_smp_pos(0, 0));
        ok("the engine says where a sampler is reading its sound, and that it is not when it is silent", p0 < 0 && fabsf(p1 - 0.2f) < 0.02f && fabsf(p2 - 0.6f) < 0.02f && d_smp_pos(0, 0) < 0, d);
    }
    V()[SM_MODE] = 1, V()[SM_REL] = 0;
    play(0.2, 0.8);
    a = peak(0.1, 0.19), b = peak(0.26, 0.4);
    snprintf(d, sizeof d, "held 0.2 s: %.4f while held, %.6f from 60 ms after it was let go", (double)a, (double)b);
    ok("CLASSIC sounds while the note is held and falls away by its release when let go", a > 0.01f && b < a * 0.01f, d);
    V()[SM_SUS] = 0.5f, V()[SM_DEC] = 0.2f;
    play(0.4, 0.5);
    b = peak(0.3, 0.39);
    snprintf(d, sizeof d, "at full %.4f; settled at %.4f with a sustain of half", (double)a, (double)b);
    ok("and settles at its sustain after its decay", fabsf(b / a - 0.5f) < 0.03f, d);
    V()[SM_SUS] = 1;
    play(0.7, 0.8);
    c = peak(0.55, 0.7);
    snprintf(d, sizeof d, "held past the sound's end with no loop: %.6f", (double)c);
    ok("held past the end of the sound with no loop, it is silent", c < 1e-5f, d);

    /* the start and the end */
    fresh(TONE, "TONE");
    V()[SM_START] = 0.5f, V()[SM_END] = 0.75f;
    play(0.01, 0.5);
    a = peak(0.02, 0.1), b = peak(0.16, 0.5);
    snprintf(d, sizeof d, "from half to three quarters of half a second: %.4f in its first tenth, %.6f after 0.16 s", (double)a, (double)b);
    ok("it plays from its start to its end, each a place in the sound", a > 0.01f && b < 1e-5f, d);
    V()[SM_START] = 0.75f, V()[SM_END] = 0.25f;
    play(0.01, 0.3);
    ok("an end before the start plays next to nothing, and nothing breaks", peak(0.01, 0.3) < 1e-5f, "");

    /* snap: a start in the middle of a wave begins where the sound comes up through nothing instead */
    {
        float off, on, seam_off, seam_on;
        fresh(TONE, "TONE");
        play(0.01, 0.3);                                /* (once for nothing: a new project's master comes up over its first frames) */
        V()[SM_START] = 11025.0f / 22048.0f;            /* frame 11025 of a wave 100 frames long: its very top */
        play(0.01, 0.3), off = fabsf(OUT[0]);
        V()[SM_SNAP] = 1;
        play(0.01, 0.3), on = fabsf(OUT[0]);
        V()[SM_START] = 0, V()[SM_MODE] = 1, V()[SM_REL] = 0, V()[SM_LOOP] = 1, V()[SM_LSTART] = 0.2f, V()[SM_LEND] = 0.2f + 0.0125f;      /* a loop of two waves and three quarters: it does not meet */
        play(0.6, 0.7), seam_on = step(0.05, 0.55) / peak(0.05, 0.55);
        V()[SM_SNAP] = 0;
        play(0.6, 0.7), seam_off = step(0.05, 0.55) / peak(0.05, 0.55);
        snprintf(d, sizeof d, "started at the top of a wave: its first frame %.4f; with snap %.5f. A loop two and three quarter waves long: the largest step at its seam %.3f of its height, with snap %.3f (a clean wave: 0.063)",
                 (double)off, (double)on, (double)seam_off, (double)seam_on);
        ok("snap begins the sound, and ends a loop, where the sound comes up through nothing", off > 0.005f && on < off * 0.1f && seam_on < 0.07f && seam_on <= seam_off + 0.001f, d);
    }

    /* the loop */
    fresh(TONE, "TONE");
    V()[SM_MODE] = 1, V()[SM_REL] = 0, V()[SM_LOOP] = 1, V()[SM_LSTART] = 0.25f, V()[SM_LEND] = 0.5f + 0.0113f;     /* a loop that does not come round to where it began */
    play(1.5, 1.7);
    a = peak(0.1, 0.2), b = peak(1.2, 1.45), c = step(0.05, 1.45) / a, e = peak(1.58, 1.7);
    snprintf(d, sizeof d, "half a second of sound held 1.5 s: %.4f early, %.4f at 1.2 s; the largest step %.3f of its height (a clean wave of this pitch: 0.063); %.6f after it was let go",
             (double)a, (double)b, (double)c, (double)e);
    ok("the loop goes round for as long as the note is held, its seam faded, and stops when let go", b > a * 0.9f && c < 0.09f && e < a * 0.01f, d);
    {   /* .. and the reading place goes round with it, between the loop's two ends */
        float lo = 2, hi = -1;
        int k;
        d_note_on(0, 36, 100, 0, 0, 0), rec(0.4);
        for (k = 0; k < 40; k++) {
            const float q = d_smp_pos(0, 0);
            rec(0.02);
            lo = q < lo ? q : lo, hi = q > hi ? q : hi;
        }
        d_note_off(0, 36), rec(0.3);
        snprintf(d, sizeof d, "over 0.8 s of a held loop from 0.25 to 0.51 of the sound, it read between %.3f and %.3f", (double)lo, (double)hi);
        ok("a looping sound's reading place stays between the loop's two ends", lo >= 0.249f && hi <= 0.512f && hi - lo > 0.15f, d);
    }
    V()[SM_START] = 0.2f, V()[SM_END] = 0.6f, V()[SM_LSTART] = 0, V()[SM_LEND] = 1;      /* the loop's ends are places between the start and the end */
    play(1.0, 1.1);
    b = peak(0.8, 0.95);
    snprintf(d, sizeof d, "the whole of a start-to-end stretch looped: %.4f at 0.8 s", (double)b);
    ok("the loop's ends are measured between the start and the end", b > a * 0.9f, d);
    V()[SM_MODE] = 0;
    play(1.0, 1.1);
    ok("1-SHOT has no loop: it plays out and ends", peak(0.3, 1.0) < 1e-5f, "");
    V()[SM_MODE] = 1, V()[SM_REV] = 1;
    play(1.0, 1.1);
    b = peak(0.8, 0.95), c = step(0.05, 0.95) / a;
    snprintf(d, sizeof d, "backwards: %.4f at 0.8 s, the largest step %.3f", (double)b, (double)c);
    ok("played backwards the loop goes round the other way, its seam faded", b > a * 0.9f && c < 0.09f, d);

    /* backwards */
    fresh(RISE, "RISE");
    play(0.01, 0.6);
    a = peak(0.0, 0.05), b = peak(0.42, 0.48);
    V()[SM_REV] = 1;
    play(0.01, 0.6);
    c = peak(0.0, 0.05), e = peak(0.42, 0.48);
    snprintf(d, sizeof d, "a sound that grows: forwards %.4f then %.4f; backwards %.4f then %.4f", (double)a, (double)b, (double)c, (double)e);
    ok("REVERSE plays the sound from its end to its start", b > a * 4 && c > e * 4, d);

    /* the filter */
    {
        float off[3], lp[3], hp[3], bp[3], ring;
        const float *snd[3] = { LOW, MID, HIGH };
        const char *nm[3] = { "LOW", "MID", "HIGH" };
        for (i = 0; i < 3; i++) {
            fresh(snd[i], nm[i]);
            V()[SM_CUT] = hz(1000);                     /* a frequency set, and no filter: nothing is filtered */
            play(0.01, 0.4), off[i] = peak(0.1, 0.3);
            V()[SM_FILT] = 1, V()[SM_RES] = 0.3f, play(0.01, 0.4), lp[i] = peak(0.1, 0.3);
            V()[SM_FILT] = 2, play(0.01, 0.4), hp[i] = peak(0.1, 0.3);
            V()[SM_FILT] = 3, play(0.01, 0.4), bp[i] = peak(0.1, 0.3);
        }
        fresh(MID, "MID");
        V()[SM_CUT] = hz(1000), V()[SM_FILT] = 1, V()[SM_RES] = 0.9f, play(0.01, 0.4), ring = peak(0.1, 0.3);
        snprintf(d, sizeof d, "at 1 kHz, of 100 Hz / 1 kHz / 5 kHz: no filter %.3f %.3f %.3f; low-pass %.3f %.3f %.3f; high-pass %.3f %.3f %.3f; band-pass %.3f %.3f %.3f; a low-pass ringing hard at its own note %.3f",
                 (double)off[0], (double)off[1], (double)off[2], (double)lp[0], (double)lp[1], (double)lp[2], (double)hp[0], (double)hp[1], (double)hp[2], (double)bp[0], (double)bp[1],
                 (double)bp[2], (double)ring);
        ok("with no filter chosen its frequency does nothing", fabsf(off[0] - off[2]) < off[0] * 0.02f && fabsf(off[0] - off[1]) < off[0] * 0.02f, d);
        ok("the low-pass lets the lows through, the high-pass the highs, the band-pass what lies at its frequency",
           lp[0] > off[0] * 0.9f && lp[2] < off[2] * 0.1f && hp[2] > off[2] * 0.9f && hp[0] < off[0] * 0.05f && bp[1] > bp[0] * 3 && bp[1] > bp[2] * 3, "");
        ok("and its resonance lifts what lies at its frequency", ring > off[1] * 2, "");
    }

    /* a sampler written before this, read as it sounded */
    {
        static fd_project q;
        char *text, *at;
        size_t n = 0;
        int left = -1, okp;
        fresh(TONE, "TONE");
        V()[SM_START] = 0.2f, V()[1] = 0.5f, V()[SM_CUT] = 0.5f, V()[SM_MODE] = 1, V()[SM_DEC] = 0.4f, V()[SM_SUS] = 0.3f, V()[SM_REL] = 0.9f, V()[SM_LOOP] = 1;
        P.t[0].slot[1].p[SM_DEC] = 1;                   /* (an untouched pad's decay stood at the top of its knob then: none) */
        text = st_kit_text(&P, 0, "OLD", &n, 0);
        okp = text && st_kit_parse(text, n, &q, &left);
        snprintf(d, sizeof d, "as written now: end %.3f, sustain %.3f, loop %g", (double)q.t[0].slot[0].p[SM_END], (double)q.t[0].slot[0].p[SM_SUS], (double)q.t[0].slot[0].p[SM_LOOP]);
        ok("a kit written now is read back value for value", okp && q.t[0].slot[0].p[SM_END] == 0.5f && q.t[0].slot[0].p[SM_SUS] == 0.3f && q.t[0].slot[0].p[SM_LOOP] == 1, d);
        for (at = text; text && (at = strstr(at, "\"type\":21,\"ver\":4")); at++)        /* the same text, as the first version of the sampler wrote it */
            at[16] = '1';
        okp = text && st_kit_parse(text, n, &q, &left);
        {
            const float *o = q.t[0].slot[0].p, *u = q.t[0].slot[1].p;
            snprintf(d, sizeof d, "a start of 0.2 and a length of 0.5: end %.3f; a frequency turned down: filter %g; its second mode with a decay of 0.4: sustain %g, release %.3f; loop %g. An untouched pad: end %g, filter %g",
                     (double)o[SM_END], (double)o[SM_FILT], (double)o[SM_SUS], (double)o[SM_REL], (double)o[SM_LOOP], (double)u[SM_END], (double)u[SM_FILT]);
            ok("a sampler written before this is read so that it sounds as it did: its length an end, its filter on if it was turned down, its second mode a held note",
               okp && fabsf(o[SM_END] - 0.6f) < 1e-5f && o[SM_FILT] == 1 && o[SM_RES] == 0 && o[SM_SUS] == 1 && fabsf(o[SM_REL] - 0.4f * KDR) < 1e-5f && o[SM_LOOP] == 0 && o[SM_LEND] == 1
               && u[SM_END] == 1 && u[SM_FILT] == 0, d);
        }
        free(text);
    }
    /* .. and one that played out with an attack and a decay, which are the envelope's now */
    {
        static fd_project q;
        static float one[44100], two[44100];
        char *text, *at;
        size_t n = 0;
        int left = -1, okp;
        long k, same = 1;
        fresh(TONE, "TONE");
        V()[SM_ATT] = 0.3f, V()[SM_DEC] = 0.4f;         /* pad 1: a rise and a fall, played out */
        P.t[0].slot[1].p[SM_ATT] = 0.3f, P.t[0].slot[1].p[SM_DEC] = 1;      /* pad 2: a rise only (its decay at the top of its knob, as it stood then: none) */
        text = st_kit_text(&P, 0, "OLD", &n, 0);
        for (at = text; text && (at = strstr(at, "\"type\":21,\"ver\":4")); at++)
            at[16] = '2';
        okp = text && st_kit_parse(text, n, &q, &left);
        {
            const float *o = q.t[0].slot[0].p, *u = q.t[0].slot[1].p;
            snprintf(d, sizeof d, "with a decay: mode %g, sustain %g, decay %.2f, release %.2f, attack %.2f; with none: mode %g, fade in %.2f", (double)o[SM_MODE], (double)o[SM_SUS], (double)o[SM_DEC],
                     (double)o[SM_REL], (double)o[SM_ATT], (double)u[SM_MODE], (double)u[SM_FIN]);
            ok("a sound that played out with a decay is read as CLASSIC with no sustain and that release; one with only an attack keeps it as its fade in",
               okp && o[SM_MODE] == 1 && o[SM_SUS] == 0 && fabsf(o[SM_DEC] - 0.4f * KDR) < 1e-5f && fabsf(o[SM_REL] - 0.4f * KDR) < 1e-5f && fabsf(o[SM_ATT] - 0.3f * KATT) < 1e-5f && u[SM_MODE] == 0
               && u[SM_FIN] == 0.3f, d);
            memcpy(V(), o, sizeof(float) * SM_NP);
            V()[SM_ATT] = 0;                            /* (with a slow attack a note let go while it still rises now begins to fall from there: see section 70) */
        }
        play(0.01, 0.9);                                /* (once for nothing: a new project's master comes up over its first frames) */
        play(0.01, 0.9), memcpy(one, OUT, sizeof one);  /* let go at once, or held throughout: the same sound, frame for frame, as when it played out */
        play(0.85, 0.9), memcpy(two, OUT, sizeof two);
        for (k = 0; k < 44100 * 8 / 10; k++)
            same &= one[k] == two[k];
        snprintf(d, sizeof d, "let go after 10 ms and held 850 ms: %s; %.4f at its loudest, %.5f after 0.6 s", same ? "the same frames" : "DIFFERENT", (double)peak(0, 0.3), (double)peak(0.6, 0.8));
        ok("and falls away at the one rate whether the note is held or let go, as it did", same && peak(0, 0.3) > 0.01f, d);
        free(text);
    }
    /* the envelope's times as version 3 had them, on knobs that ended sooner: the same times now */
    {
        static fd_project q;
        char *text, *at;
        size_t n = 0;
        int left = -1, okp;
        fresh(TONE, "TONE");
        V()[SM_MODE] = 1, V()[SM_ATT] = 0.5f, V()[SM_DEC] = 0.5f, V()[SM_REL] = 0.5f, V()[SM_FIN] = 0.5f;
        text = st_kit_text(&P, 0, "V3", &n, 0);
        for (at = text; text && (at = strstr(at, "\"type\":21,\"ver\":4")); at++)
            at[16] = '3';
        okp = text && st_kit_parse(text, n, &q, &left);
        {
            const float *o = q.t[0].slot[0].p;
            const double att = pow(20000.0, o[SM_ATT]), dec = 5 * pow(12000.0, o[SM_DEC]), rel = 5 * pow(12000.0, o[SM_REL]);
            snprintf(d, sizeof d, "half way along the old knobs was an attack of 63 ms and a decay and release of 200 ms; read now: %.1f ms, %.1f ms, %.1f ms; the fade in, whose knob did not change, %.2f", att, dec, rel,
                     (double)o[SM_FIN]);
            ok("an attack, a decay and a release set before their knobs went to 20 and 60 seconds are the same times now", okp && fabs(att - 63.25) < 0.2 && fabs(dec - 200.0) < 0.5 && fabs(rel - 200.0) < 0.5 && o[SM_FIN] == 0.5f, d);
        }
        V()[SM_ATT] = 1, V()[SM_DEC] = 1, V()[SM_REL] = 1;
        snprintf(d, sizeof d, "%s", "");
        free(text);
    }
    /* a pad's send into the track's effects */
    {
        float full, none, half, dry;
        fresh(TONE, "TONE");
        play(0.01, 0.3), dry = peak(0.05, 0.25);
        C(FC_INSERT_SET, 0, -1, 0, IN_FILTER, 0, 0);    /* a filter on the track, shut down far below the tone */
        P.t[0].insp[0][0] = 0.05f, P.t[0].insp[0][1] = 0;
        play(0.01, 0.3), full = peak(0.05, 0.25);
        P.t[0].slot[0].strip[PS_FX] = 0;
        play(0.01, 0.3), none = peak(0.05, 0.25);
        P.t[0].slot[0].strip[PS_FX] = 0.5f;
        play(0.01, 0.3), half = peak(0.05, 0.25);
        snprintf(d, sizeof d, "the tone with no effect %.4f; through a filter shut below it: all of it sent %.4f, none %.4f, half %.4f", (double)dry, (double)full, (double)none, (double)half);
        ok("a pad sends as much of itself into the track's effects as it is set to, and the rest goes past them", full < dry * 0.2f && fabsf(none - dry) < dry * 0.02f && fabsf(half - dry * 0.5f) < dry * 0.12f, d);
    }
    /* a value turned while the note sounds (docs/M0-AUDIT.md 77) */
    {
        float open, shut, loud, soft, click, lo = 1, hi = 0, gone, cut;
        fresh(TONE, "TONE");
        V()[SM_MODE] = 1, V()[SM_SUS] = 1, V()[SM_LOOP] = 1, V()[SM_LSTART] = 0.2f, V()[SM_LEND] = 0.8f, V()[SM_FILT] = 1, V()[SM_CUT] = 1;
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.3);
        V()[SM_CUT] = hz(60), rec(0.3), d_note_off(0, 36);
        open = peak(0.2, 0.3), shut = peak(0.5, 0.6);
        snprintf(d, sizeof d, "a held tone of 441 Hz: %.4f; its low-pass turned down to 60 Hz while it sounds: %.4f", (double)open, (double)shut);
        ok("a filter turned while a note sounds is heard at once, and not at the next note", open > 0.01f && shut < open * 0.1f, d);

        fresh(TONE, "TONE");
        V()[SM_MODE] = 1, V()[SM_SUS] = 1, V()[SM_LOOP] = 1, V()[SM_LSTART] = 0.2f, V()[SM_LEND] = 0.8f;
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.3);
        click = step(0.1, 0.3);
        V()[SM_LEVEL] *= 0.5f, rec(0.3);
        loud = peak(0.2, 0.3), soft = peak(0.5, 0.6);
        snprintf(d, sizeof d, "its level halved while it sounds: %.4f, then %.4f; the largest step between frames %.4f before and %.4f across the change", (double)loud, (double)soft, (double)click, (double)step(0.3, 0.4));
        ok("its level turned while it sounds is come to, not stepped to", fabsf(soft / loud - 0.25f) < 0.02f && step(0.3, 0.4) <= click * 1.05f, d);
        V()[SM_LSTART] = 0.25f, V()[SM_LEND] = 0.5f, rec(0.05);
        for (i = 0; i < 400; i++) {
            const float at = d_smp_pos(0, 0);
            w_render(128);
            if (at >= 0 && at < lo) lo = at;
            if (at > hi) hi = at;
        }
        d_note_off(0, 36);
        snprintf(d, sizeof d, "a loop from 0.2 to 0.8 moved to 0.25 and 0.5 under the held note: it then read between %.3f and %.3f", (double)lo, (double)hi);
        ok("a loop's ends moved while it sounds are where it goes round from then on", lo >= 0.249f && hi <= 0.512f && hi - lo > 0.15f, d);

        fresh(TONE, "TONE");                            /* a step's lock is the step's: the knob does not take it back under the note */
        {
            fd_clip *k = &P.t[0].clip[0];
            const fd_lock lk = { 0, SM_CUT, m_src_inst(&P.t[0], 0), hz(60) };
            V()[SM_FILT] = 1, V()[SM_CUT] = hz(60);
            k->l[0] = lk, k->nl = 1;
            nout = 0, d_note_on(0, 36, 100, k, 0, 0), rec(0.1);
            V()[SM_CUT] = 1, rec(0.1), cut = peak(0.12, 0.2);
            V()[SM_LEVEL] *= 0.5f, rec(0.1), soft = peak(0.25, 0.3);
            k->nl = 0;
            V()[SM_CUT] = 1;
            nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.2), open = peak(0.12, 0.2);
            snprintf(d, sizeof d, "a note whose step locked its low-pass at 60 Hz, the knob then opened: %.4f, against %.4f open; its level, not locked, then halved: %.4f", (double)cut, (double)open, (double)soft);
            ok("a value a step locked stays as the step said while its note sounds; the others still follow the knobs", cut < open * 0.1f && fabsf(soft / cut - 0.25f) < 0.05f, d);
        }

        fresh(TONE, "TONE");                            /* the end drawn in before the place it is reading */
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.3);
        click = step(0.1, 0.3);
        V()[SM_END] = 0.3f, rec(0.2);
        gone = peak(0.4, 0.5);
        snprintf(d, sizeof d, "the end moved to 0.3 with the sound at 0.6: %.6f a tenth of a second later, the largest step %.4f against %.4f in the sound itself", (double)gone, (double)step(0.3, 0.4), (double)click);
        ok("an end moved back past the place a sound is at lets it go without a click", gone < 1e-4f && step(0.3, 0.4) <= click * 1.05f, d);
    }
    /* a kit's pads muted and soloed (docs/M0-AUDIT.md 77) */
    {
        static fd_project q;
        float heard, muted, after, over, alone, back;
        char *text;
        size_t n = 0;
        int okp, moved;
        fresh(TONE, "TONE");
        play(0.01, 0.3), heard = peak(0.05, 0.25);
        C(FC_PAD_MUTE, 0, -1, 0, 1, 0, 0);
        play(0.01, 0.3), muted = peak(0.05, 0.3);  /* (past the few milliseconds in which the note before it is let go) */
        C(FC_PAD_MUTE, 0, -1, 0, 0, 0, 0);
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.1);
        C(FC_PAD_MUTE, 0, -1, 0, 1, 0, 0), rec(0.2), after = peak(0.15, 0.3);
        snprintf(d, sizeof d, "pad 1 heard %.4f; muted, struck again %.6f; muted while it sounds, 50 ms on %.6f, the largest step %.4f", (double)heard, (double)muted, (double)after, (double)step(0.1, 0.15));
        ok("a muted pad plays nothing, and what it was sounding is let go without a click", heard > 0.01f && muted < 1e-6f && after < 1e-4f && step(0.1, 0.15) < 0.01f, d);
        C(FC_PAD_MUTE, 0, -1, 0, 0, 0, 0), C(FC_PAD_SOLO, 0, -1, 1, 1, 0, 0);
        play(0.01, 0.3), over = peak(0, 0.3);
        C(FC_PAD_SOLO, 0, -1, 0, 1, 0, 0);
        play(0.01, 0.3), alone = peak(0.05, 0.25);
        text = st_to_text(&P, &n);
        okp = text && st_from_text(&q, text, n) && q.t[0].psolo == 3 && q.t[0].pmute == 0;
        free(text);
        C(FC_PAD_SOLO, 0, -1, 1, 0, 0, 0), C(FC_PAD_SWAP, 0, -1, 0, 5, 0, 0);
        moved = P.t[0].psolo == 1u << 5;
        C(FC_PAD_SWAP, 0, -1, 0, 5, 0, 0), C(FC_PAD_SOLO, 0, -1, 0, 0, 0, 0);
        play(0.01, 0.3), back = peak(0.05, 0.25);
        snprintf(d, sizeof d, "pad 2 soloed: pad 1 %.6f; pad 1 soloed too: %.4f; the project read back with both soloed: %s; pad 1 moved to pad 6, its solo with it: %s; no solo left: %.4f; a synth track asked: %d", (double)over, (double)alone, okp ? "yes" : "no", moved ? "yes" : "no", (double)back, C(FC_PAD_MUTE, 1, -1, 0, 1, 0, 0));
        ok("with a pad soloed only the soloed pads play; it is kept in the project, goes with its pad, and only a kit has it", over < 1e-6f && fabsf(alone - heard) < heard * 0.02f && okp && moved && fabsf(back - heard) < heard * 0.02f && C(FC_PAD_MUTE, 1, -1, 0, 1, 0, 0) == -1000, d);
    }
    /* the sampler's effect, its LFO and its pitch envelope (docs/M0-AUDIT.md 79) */
    {
        float plain, tone, x, y, z;
        int n0, n1, n2, okp;
        fresh(TONE, "TONE");
        play(0.01, 0.8), plain = peak(0.2, 0.3), tone = bin(441, 0.1, 0.4), n0 = cross(0.2, 0.3);

        V()[SM_FX] = SFX_PUNCH, V()[SM_FXA] = 1, V()[SM_FXB] = 0.3f;
        play(0.01, 0.8), x = peak(0, 0.005), y = peak(0.3, 0.4);
        snprintf(d, sizeof d, "plain %.4f; with PUNCH full, over 17 ms: %.4f in its first 5 ms, %.4f at 0.3 s", (double)plain, (double)x, (double)y);
        ok("PUNCH makes the front of the sound louder and leaves the rest as it was", x > plain * 2.5f && fabsf(y - plain) < plain * 0.02f, d);

        V()[SM_FX] = SFX_8BIT, V()[SM_FXA] = 1, V()[SM_FXB] = 1;
        play(0.01, 0.8), n1 = moves(0.1, 0.2), x = peak(0.1, 0.3);
        V()[SM_FX] = SFX_OFF;
        play(0.01, 0.8), n2 = moves(0.1, 0.2);
        snprintf(d, sizeof d, "frames that differ from the one before in a tenth of a second: %d plain, %d read at 400 a second in two bits; its peak then %.4f", n2, n1, (double)x);
        ok("8-BIT holds each frame it reads and keeps few levels", n2 > 4000 && n1 > 8 && n1 < 60 && x > plain * 0.5f, d);

        V()[SM_FX] = SFX_RING, V()[SM_FXA] = 1, V()[SM_FXB] = (float)(log(50.0) / log(250.0));       /* times a sine of 1 kHz */
        play(0.01, 0.8), x = bin(441, 0.1, 0.4), y = bin(1441, 0.1, 0.4);
        snprintf(d, sizeof d, "a tone of 441 Hz: %.4f of it plain; times a sine of 1 kHz: %.4f at 441 Hz, %.4f at 1441 Hz", (double)tone, (double)x, (double)y);
        ok("RING MOD moves the sound to either side of its sine's frequency", x < tone * 0.05f && y > tone * 0.4f, d);

        V()[SM_FX] = SFX_SUB, V()[SM_FXA] = 0.7f, V()[SM_FXB] = (float)(log(50.0 / 30.0) / log(200.0 / 30.0));
        play(0.01, 0.8), x = bin(50, 0.1, 0.4), y = bin(441, 0.1, 0.4), z = peak(0.6, 0.8);
        snprintf(d, sizeof d, "a sub of 50 Hz at 0.7: %.4f at 50 Hz, the tone still %.4f; after the sound has ended %.6f", (double)x, (double)y, (double)z);
        ok("SUB OSC puts a low sine under the sound, for as long as the sound lasts", x > tone * 0.5f && fabsf(y - tone) < tone * 0.1f && z < 1e-5f, d);

        V()[SM_FX] = SFX_NOISE, V()[SM_FXA] = 1, V()[SM_FXB] = 1;
        play(0.01, 0.8), x = bin(3000, 0.1, 0.4) + bin(5200, 0.1, 0.4) + bin(7700, 0.1, 0.4), z = peak(0.6, 0.8);
        V()[SM_FX] = SFX_OFF;
        play(0.01, 0.8), y = bin(3000, 0.1, 0.4) + bin(5200, 0.1, 0.4) + bin(7700, 0.1, 0.4);
        snprintf(d, sizeof d, "at 3, 5.2 and 7.7 kHz together: %.6f plain, %.6f with NOISE full and bright; after the sound has ended %.6f", (double)y, (double)x, (double)z);
        ok("NOISE puts noise with the sound, and none after it", x > y * 20 && x > 0.001f && z < 1e-5f, d);

        V()[SM_FX] = SFX_FM, V()[SM_FXA] = 1, V()[SM_FXB] = (float)(log(100.0) / log(4000.0));
        play(0.01, 0.8), x = bin(441, 0.1, 0.3);
        snprintf(d, sizeof d, "the tone at 441 Hz: %.4f plain, %.4f with its pitch bent by a sine of 100 Hz", (double)tone, (double)x);
        ok("FM bends the pitch with a sine, and the tone is spread", x < tone * 0.7f, d);

        V()[SM_FX] = SFX_PITCH, V()[SM_FXA] = 1, V()[SM_FXB] = (float)(log(10.0) / log(400.0));      /* from two octaves up, home in 50 ms */
        play(0.01, 0.8), n1 = cross(0, 0.01), n2 = cross(0.2, 0.21);
        V()[SM_FX] = SFX_OFF, V()[SM_PENV] = 0.75f, V()[SM_PDEC] = (float)(log(10.0) / log(1000.0)); /* the same from the envelope of its own */
        play(0.01, 0.8), okp = cross(0, 0.01);
        snprintf(d, sizeof d, "times it comes up through nothing in 10 ms: %d plain at 0.2 s; PITCH ENV from two octaves up: %d at its start, %d at 0.2 s; the pitch envelope of its own: %d at its start", n0 / 10, n1, n2, okp);
        ok("PITCH ENV, and the sampler's own pitch envelope, begin the note off its pitch and bring it home", n1 >= 12 && n2 >= 4 && n2 <= 5 && okp >= 12, d);
        V()[SM_PENV] = 0.5f;

        V()[SM_FX] = SFX_STRETCH, V()[SM_FXA] = 0.5f, V()[SM_FXB] = 0.5f;       /* 2.75 times as long */
        play(0.01, 2.0), x = peak(1.0, 1.2), y = peak(1.6, 2.0), n1 = cross(0.5, 0.6);
        snprintf(d, sizeof d, "half a second of tone made 2.75 times as long: %.4f at 1.1 s, %.6f after 1.6 s; it comes up through nothing %d times in a tenth of a second, %d plain", (double)x, (double)y, n1, n0);
        ok("STRETCH makes the sound longer and keeps its pitch", x > plain * 0.5f && y < 1e-5f && abs(n1 - n0) <= n0 / 8, d);

        fresh(RISE, "RISE");
        play(0.01, 0.8), x = peak(0.4, 0.45);
        V()[SM_FX] = SFX_LOOP, V()[SM_FXA] = 0.2f, V()[SM_FXB] = 0.3f;
        play(0.01, 0.8), y = peak(0.4, 0.45), z = peak(0.55, 0.8);
        snprintf(d, sizeof d, "a sound that grows, at 0.4 s: %.4f plain, %.4f going round a short loop near its start; after its half second %.6f", (double)x, (double)y, (double)z);
        ok("LOOP goes round a short stretch of the sound for as long as the sound would have lasted, and ends", y > 0.001f && y < x * 0.5f && z < 1e-5f, d);

        fresh(TONE, "TONE");                            /* the LFO: at 10 Hz */
        V()[SM_LRATE] = (float)(log(100.0) / log(300.0)), V()[SM_LVOL] = 1;
        play(0.01, 0.8), x = sway(0.05, 0.45);
        V()[SM_LVOL] = 0, V()[SM_LPITCH] = 1;
        play(0.01, 0.8), n1 = cross(0.02, 0.03), n2 = cross(0.07, 0.08);
        V()[SM_LPITCH] = 0, V()[SM_FILT] = 1, V()[SM_CUT] = hz(441), V()[SM_LFILT] = 1;
        play(0.01, 0.8), y = sway(0.05, 0.45);
        V()[SM_LFILT] = 0;
        play(0.01, 0.8), z = sway(0.05, 0.45);
        snprintf(d, sizeof d, "the loudest hundredth of a second over the quietest: %.1f with the LFO on the level, %.2f on a low-pass at the tone, %.2f on nothing; on the pitch it comes up through nothing %d times in 10 ms a quarter of the way round and %d three quarters", (double)x, (double)y, (double)z, n1, n2);
        ok("the LFO moves the level, the pitch and the filter, each by its own amount, and nothing when they are at nothing", x > 5 && n1 > n2 + 2 && y > 1.5f && z < 1.05f, d);

        fresh(TONE, "TONE");                            /* the kind of effect is a step's to lock */
        {
            fd_clip *k = &P.t[0].clip[0];
            static fd_project q;
            const fd_lock lk = { 0, SM_FX, m_src_inst(&P.t[0], 0), SFX_PUNCH };
            char *text;
            size_t n = 0;
            int left = -1;
            V()[SM_FXA] = 1, V()[SM_FXB] = 0.3f;
            okp = C(FC_PARAM_SET, 0, 0, SM_FX, 0, (int)m_src_inst(&P.t[0], 0), SFX_RING) >= 0 && k->nl == 1 && (int)k->l[0].v == SFX_RING;     /* as a page sends it: step 0 of clip 0 */
            k->l[0] = lk, k->nl = 1;
            nout = 0, d_note_on(0, 36, 100, k, 0, 0), rec(0.7), x = peak(0, 0.005);        /* (played out before the next, so that the two are not heard together) */
            nout = 0, d_note_on(0, 36, 100, k, 1, 0), rec(0.3), y = peak(0, 0.005);
            V()[SM_FX] = SFX_SUB;
            text = st_kit_text(&P, 0, "FX", &n, 0);
            okp = okp && text && st_kit_parse(text, n, &q, &left) && q.t[0].slot[0].p[SM_FX] == SFX_SUB && q.t[0].slot[0].p[SM_FXA] == 1;
            free(text);
            snprintf(d, sizeof d, "the first 5 ms of a note whose step locks the effect to PUNCH: %.4f; of the next step's, with none: %.4f; a lock of the kind taken as a command, and the kind kept in a saved kit: %s", (double)x, (double)y, okp ? "yes" : "no");
            ok("which effect a note has can be locked on its step, and the effect is kept with the kit", x > y * 2.5f && okp, d);
        }
    }
    /* values that follow a source: what the hand does, a device's random sources, a kit's macros (docs/M0-AUDIT.md 80) */
    {
#define MAPB(layer, src, what) ((layer) + 16 * (src) + 1024 * (what))
        const int id = (int)m_src_inst(&P.t[0], 0);
        float plain, x, y, lo = 1e9f, hi = 0, same_lo = 1e9f, same_hi = 0;
        int n0, n1, n2, i, okp, r1, r2, r3, late_max = 0, late_min = 1 << 30;
        fresh(TONE, "TONE");
        V()[SM_LEVEL] = 0.5f;
        nout = 0, d_note_on(0, 36, 127, 0, 0, 0), rec(0.3), plain = peak(0.1, 0.2);
        r1 = C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_EXP, XS_VEL, 0), id, 0.5f);
        nout = 0, d_note_on(0, 36, 127, 0, 0, 0), rec(0.3), x = peak(0.1, 0.2);
        nout = 0, d_note_on(0, 36, 64, 0, 0, 0), rec(0.3), y = peak(0.1, 0.2);
        snprintf(d, sizeof d, "level at a half, struck full: %.4f; with how hard it is struck mapped half way up the level: %.4f struck full (four times as loud is %.4f), %.4f struck half as hard", (double)plain, (double)x, (double)plain * 4, (double)y);
        ok("how hard a note is struck moves a value mapped to it, from where its knob stands", r1 >= 0 && fabsf(x / plain - 4) < 0.1f && y < x * 0.2f && V()[SM_LEVEL] == 0.5f, d);

        fresh(TONE, "TONE");                            /* the pitch wheel, moved under a sounding note */
        r1 = C(FC_MAP, 0, -1, SM_TUNE, MAPB(ML_EXP, XS_BEND, 0), id, 0.25f);    /* a quarter of the tune knob's four octaves: an octave at the wheel's end */
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.1), n0 = cross(0.02, 0.1);
        C(FC_EXPR, 0, -1, XS_BEND, 0, 0, 1.0f), rec(0.1), n1 = cross(0.12, 0.2);
        C(FC_EXPR, 0, -1, XS_BEND, 0, 0, 0.5f), rec(0.1), n2 = cross(0.22, 0.3);
        snprintf(d, sizeof d, "times the tone comes up through nothing in 80 ms: %d with the wheel at rest, %d with it pushed to its end, %d let go again", n0, n1, n2);
        ok("the pitch wheel moves a value mapped to it while the note sounds, and lets it back", r1 >= 0 && abs(n1 - 2 * n0) <= 2 && abs(n2 - n0) <= 1, d);

        fresh(TONE, "TONE");                            /* a random source: a new number each note */
        for (i = 0; i < 12; i++) {
            nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.2), x = peak(0.1, 0.15);
            same_lo = x < same_lo ? x : same_lo, same_hi = x > same_hi ? x : same_hi;
        }
        V()[SM_LEVEL] = 1;
        r1 = C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_RND, 1, 0), id, -0.8f);
        for (i = 0; i < 12; i++) {
            nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.2), x = peak(0.1, 0.15);
            lo = x < lo ? x : lo, hi = x > hi ? x : hi;
        }
        r2 = C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_RND, 1, 3), id, 0);            /* switched off: the knob's own again */
        nout = 0, d_note_on(0, 36, 100, 0, 0, 0), rec(0.2), y = peak(0.1, 0.15);
        snprintf(d, sizeof d, "twelve notes with nothing mapped: %.4f to %.4f; with a random source mapped down the level: %.4f to %.4f; switched off: %.4f", (double)same_lo, (double)same_hi, (double)lo, (double)hi, (double)y);
        ok("a random source gives a mapped value a new place each note, never past its reach, and none when switched off", r1 >= 0 && r2 >= 0 && same_hi - same_lo < 1e-5f && hi > lo * 2 && hi <= y * 1.001f && lo >= y * 0.2f * 0.2f * 0.99f, d);

        C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_RND, 1, 4), id, 0);                /* how hard and how late, of the note itself */
        okp = P.t[0].nmap == 0;
        r1 = C(FC_MAP, 0, -1, MP_VEL, MAPB(ML_RND, 0, 0), id, -1.0f);
        lo = 1e9f, hi = 0;
        for (i = 0; i < 12; i++) {
            nout = 0, d_note_on(0, 36, 127, 0, 0, 0), rec(0.2), x = peak(0.1, 0.15);
            lo = x < lo ? x : lo, hi = x > hi ? x : hi;
        }
        r2 = C(FC_MAP, 0, -1, MP_TIME, MAPB(ML_RND, 2, 0), id, 1.0f);
        for (i = 0; i < 40; i++) {
            const int late = md_late(0, 36);
            late_min = late < late_min ? late : late_min, late_max = late > late_max ? late : late_max;
        }
        r3 = C(FC_MAP, 0, -1, MP_TIME, MAPB(ML_EXP, XS_WHEEL, 0), id, 1.0f);    /* (the hand's sources do not move a note in time) */
        snprintf(d, sizeof d, "struck full twelve times with a random source mapped down its velocity: %.4f to %.4f; forty notes thrown late: %d to %d ticks, where 40 ms at 120 a minute is %d; the mod wheel asked to: %d", (double)lo, (double)hi, late_min, late_max, (int)(0.04 * 2 * 4 * FD_STEP), r3);
        ok("a random source can move how hard a note is struck and how late it falls", okp && r1 >= 0 && r2 >= 0 && hi > lo * 2 && late_min >= 0 && late_max > 100 && late_max <= (int)(0.04 * 2 * 4 * FD_STEP) + 1 && r3 == -1000, d);

        fresh(TONE, "TONE");                            /* a kit's macro takes a value over */
        {
            static fd_project q;
            const int sid = (int)P.t[0].slot[0].sid;
            char *text, *blob;
            size_t n = 0;
            int left = -1, held, freed, kitok, projok, loaded, refused, count;
            V()[SM_LEVEL] = 0.2f;
            r1 = C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_MAC, 0, 0), id, 0.6f);       /* from where it stands, 0.2, to 0.8 */
            r2 = C(FC_MAP, 0, -1, PS_S1, MAPB(ML_MAC, 0, 0), sid, 0.5f);        /* and the pad's send to return A, from nothing to a half */
            C(FC_MACRO, 0, -1, 0, 0, 0, 1.0f);
            x = V()[SM_LEVEL], y = P.t[0].slot[0].strip[PS_S1];
            C(FC_MACRO, 0, -1, 0, 0, 0, 0.5f);
            held = fabsf(x - 0.8f) < 1e-4f && fabsf(y - 0.5f) < 1e-4f && fabsf(V()[SM_LEVEL] - 0.5f) < 1e-4f && fabsf(P.t[0].slot[0].strip[PS_S1] - 0.25f) < 1e-4f;
            refused = C(FC_PARAM_SET, 0, -1, SM_LEVEL, -1, id, 0.9f) == -1000 && fabsf(V()[SM_LEVEL] - 0.5f) < 1e-4f;
            C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_MAC, 0, 2), id, 0.4f);           /* its MAX drawn in: it stands half way between 0.2 and 0.4 */
            held = held && fabsf(V()[SM_LEVEL] - 0.3f) < 1e-4f;
            text = st_to_text(&P, &n);
            projok = text && st_from_text(&q, text, n) && q.t[0].nmap == 2 && q.t[0].nmac == 8 && fabsf(q.t[0].mac[0] - 0.5f) < 1e-3f && q.t[0].map[0].inst == (uint32_t)id && fabsf(q.t[0].map[0].b - 0.4f) < 1e-3f;
            free(text);
            text = st_kit_text(&P, 0, "MAC", &n, 0);
            kitok = text && st_kit_parse(text, n, &q, &left) && q.t[0].nmap == 2 && (q.t[0].map[0].inst & FD_MAP_PLACE) && q.t[0].map[1].inst == (FD_MAP_PLACE | 1u << 8);
            C(FC_MAP, 0, -1, SM_LEVEL, MAPB(ML_MAC, 0, 3), id, 0);              /* switched off: back at its MIN, and the hand's */
            freed = fabsf(V()[SM_LEVEL] - 0.2f) < 1e-4f && C(FC_PARAM_SET, 0, -1, SM_LEVEL, -1, id, 0.9f) >= 0 && fabsf(V()[SM_LEVEL] - 0.9f) < 1e-4f;
            count = C(FC_MACRO, 0, -1, 0, 1, 3, 0) == -1000 && C(FC_MACRO, 0, -1, 0, 1, 16, 0) >= 0 && P.t[0].nmac == 16 && C(FC_MAP, 0, -1, PS_S2, MAPB(ML_MAC, 15, 0), sid, 0.5f) >= 0
                && C(FC_MACRO, 0, -1, 0, 1, 8, 0) >= 0 && m_map_find(&P.t[0], (uint32_t)sid, PS_S2, ML_MAC) < 0;
            C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);      /* the kit into a new project: its macros come with it and hold the new devices */
            blob = text;
            {
                const fd_cmd k = { FC_KIT_LOAD, 0, 0, 0, -1, -1, -1, 0, 0, 0, 0 };
                fd_reply rr;
                loaded = blob && fd_cmd_apply(&k, blob, (int)n, &rr) && P.t[0].nmap == 2 && P.t[0].map[0].inst == P.t[0].slot[0].id && P.t[0].map[1].inst == P.t[0].slot[0].sid
                    && fabsf(P.t[0].slot[0].p[SM_LEVEL] - 0.3f) < 1e-3f;
            }
            free(text);
            C(FC_MACRO, 0, -1, 0, 0, 0, 0);
            loaded = loaded && fabsf(P.t[0].slot[0].p[SM_LEVEL] - 0.2f) < 1e-3f && fabsf(P.t[0].slot[0].strip[PS_S1]) < 1e-3f;
            snprintf(d, sizeof d, "mapped: %d %d; the macro full, then at a half, then its MAX drawn in: %s; set by hand while held: %s; kept in the project: %s; in the kit, by place: %s; switched off: %s; the count: %s; the kit loaded into a new project: %s",
                     r1, r2, held ? "as told" : "NOT", refused ? "refused" : "TAKEN", projok ? "yes" : "NO", kitok ? "yes" : "NO", freed ? "back at its MIN and free" : "NOT", count ? "as told" : "NOT", loaded ? "its macro holds the new pad" : "NOT");
            ok("a kit's macro takes a value over, a pad's send among them; it is kept with the project and with the kit", r1 >= 0 && r2 >= 0 && held && refused && projok && kitok && freed && count && loaded, d);
        }

        fresh(TONE, "TONE");                            /* what may be mapped */
        r1 = C(FC_MAP, 0, -1, SM_FX, MAPB(ML_EXP, XS_VEL, 0), id, 0.5f);        /* a choice */
        r2 = C(FC_MAP, 1, -1, SY_CUT, MAPB(ML_MAC, 0, 0), (int)P.t[1].id_src, 0.5f);       /* a macro on a synth: every track has macros since devices group 4 */
        r3 = C(FC_MAP, 1, -1, SY_CUT, MAPB(ML_EXP, XS_VEL, 0), (int)P.t[1].id_src, 0.5f);  /* a synth's cutoff from how hard */
        C(FC_PAD_COPY, 0, -1, 0, 20, 0, 0);
        okp = C(FC_MAP, 0, -1, SM_TUNE, MAPB(ML_RND, 0, 0), id, 0.2f) >= 0 && C(FC_MAP, 0, -1, SM_TUNE, MAPB(ML_RND, 0, 5), id, 1) >= 0 && (P.t[0].map[0].flags & MF_BI);
        C(FC_PAD_COPY, 0, -1, 0, 21, 0, 0);
        okp = okp && m_map_find(&P.t[0], P.t[0].slot[21].id, SM_TUNE, ML_RND) >= 0 && m_map_find(&P.t[0], P.t[0].slot[20].id, SM_TUNE, ML_RND) < 0;
        snprintf(d, sizeof d, "a choice mapped: %d; a macro on a synth track: %d; a synth's cutoff from how hard it is struck: %d (track 2 is of type %d); a source made to reach both ways, and a pad copied with its mapping: %s", r1, r2, r3, P.t[1].type, okp ? "yes" : "NO");
        ok("only a smooth value can be mapped, a synth has macros too, a synth's values can follow the hand, and a copied pad follows what the first follows", r1 == -1000 && (P.t[1].type != TY_SYNTH || r2 >= 0) && (P.t[1].type != TY_SYNTH || r3 >= 0) && okp, d);
#undef MAPB
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
