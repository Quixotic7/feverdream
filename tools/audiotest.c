/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of audio tracks and the pulse gate (docs/M0-AUDIT.md 20). No sound card: every check plays into memory and
 * measures what came out: how fast the sound was read, where its pieces began, how big the largest step between two
 * frames was, whether the player is where the clock says. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

#define PI 3.14159265358979
#define NSND 88200              /* the test sounds: two seconds, which is one bar at 120 */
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
static char g_why[64];
static int refused(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return !done;
}
static int set(int t, uint32_t inst, int id, float v)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, -1, -1, -1, id, -1, (int32_t)inst, v };
    return fd_cmd_apply(&k, 0, 0, 0);
}
static int g_waits;                                     /* the host still reads a sound (565) */
int fd_host_slot_waiting(int t, int slot) { (void)t, (void)slot; return g_waits; }
static void sound(int t, int slot, const float *pcm, int n, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, (int16_t)t, -1, -1, -1, slot, 0, 0, 0 };
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, 0);
    free(blob);
}

/* what came out, left side */
#define NOUT (44100 * 700)
static float *OUT;
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout++] = o[k];                 /* the left side: the two sides lie one after the other */
    }
}
static float peak(long a, long b)
{
    float p = 0;
    long i;
    for (i = a < 0 ? 0 : a; i < b && i < nout; i++)
        if (fabsf(OUT[i]) > p)
            p = fabsf(OUT[i]);
    return p;
}
static float maxstep(long a, long b)
{
    float p = 0;
    long i;
    for (i = a < 1 ? 1 : a; i < b && i < nout; i++)
        if (fabsf(OUT[i] - OUT[i - 1]) > p)
            p = fabsf(OUT[i] - OUT[i - 1]);
    return p;
}
static int cmpd(const void *a, const void *b) { return *(const double *)a < *(const double *)b ? -1 : *(const double *)a > *(const double *)b; }
/* the middle length of a wave, in frames: from one upward crossing of nothing to the next */
static double period(long a, long b)
{
    static double d[200000];
    double last = -1;
    int n = 0;
    long i;
    for (i = a + 1; i < b && i < nout && n < 200000; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)i - (double)OUT[i] / (double)(OUT[i] - OUT[i - 1]);
            if (last >= 0)
                d[n++] = at - last;
            last = at;
        }
    if (!n)
        return 0;
    qsort(d, (size_t)n, sizeof d[0], cmpd);
    return d[n / 2];
}
/* where sound begins after at least `gap` frames of quiet, from a on: up to max of them */
static int onsets(long a, long b, float thr, int gap, long *out, int max)
{
    long i, quiet = gap;
    int n = 0;
    for (i = a; i < b && i < nout && n < max; i++) {
        if (fabsf(OUT[i]) > thr) {
            if (quiet >= gap)
                out[n++] = i;
            quiet = 0;
        } else
            quiet++;
    }
    return n;
}

static float SINE[NSND], ODD[NSND], TICKS[NSND];
static void sounds(void)
{
    int i, k;
    for (i = 0; i < NSND; i++) {
        SINE[i] = 0.25f * (float)sin(2 * PI * 441.0 * i / FD_SR);       /* 882 whole waves: it loops without a seam */
        ODD[i] = 0.25f * (float)sin(2 * PI * 440.3 * i / FD_SR + 1.0);  /* this one does not */
    }
    for (k = 0; k < 4; k++)                             /* a short burst on each quarter of the two seconds */
        for (i = 0; i < 600; i++)
            TICKS[k * 22050 + i] = 0.25f * (float)(sin(2 * PI * 2000.0 * i / FD_SR) * exp(-i / 120.0));
}
#define AT 3                    /* the track the checks make an audio track */
static void fresh(float bpm)
{
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.5f);
    C(FC_TEMPO, -1, -1, 0, 0, 0, bpm);
    C(FC_TRACK_TYPE, AT, -1, TY_AUDIO, 0, 0, 0);
    sound(AT, 0, SINE, NSND, "SINE");
    sound(AT, 1, TICKS, NSND, "TICKS");
    sound(AT, 2, ODD, NSND, "ODD");
    C(FC_AUDIO_CLIP, AT, 0, 0, 0, 0, 0);
    nout = 0;
}
static void go(void) { K(FC_LAUNCH, AT, 0, -1, 0, 0, 0, 0), w_play(1); }
static uint32_t src(void) { return P.t[AT].id_src; }
/* where LOOP should be reading by the clock, 0..1 of the sound, for a clip that began at tick t0 */
static double want_pos(int64_t t0, int c)
{
    const fd_clip *q = &P.t[AT].clip[c];
    const double loop = (double)q->len * FD_SPEED_TICKS[q->speed & 7];
    return q->as + fmod((double)(Q.tick - t0) + Q.frac, loop) / loop * (q->ae - q->as);
}

int main(void)
{
    char d[200];
    long on[64];
    float amp;
    int i, n;
    OUT = malloc(sizeof(float) * NOUT);
    sounds();

    /* ---- REPITCH */
    fresh(120);
    go();
    rec(8);
    amp = peak(44100, 88200);
    snprintf(d, sizeof d, "a wave every %.3f frames (100 as recorded), level %.3f", period(4410, nout), amp);
    ok("REPITCH at the sound's own tempo plays it as recorded", fabs(period(4410, nout) - 100.0) < 0.02 && amp > 0.02f, d);
    snprintf(d, sizeof d, "largest step %.4f of the level, a sine's own is 0.0628", maxstep(200, nout) / amp);
    ok("and the seam of a loop cut to loop cannot be heard: no step there, no dip", maxstep(200, nout) / amp < 0.064f && peak(88200 - 50, 88200 + 50) > amp * 0.98f, d);

    fresh(90);
    go();
    rec(8);
    snprintf(d, sizeof d, "a wave every %.3f frames at 90, want 133.333", period(4410, nout));
    ok("REPITCH at another tempo reads it slower by exactly that much", fabs(period(4410, nout) - 133.3333) < 0.03, d);

    {
        int64_t t0;
        double worst = 0, e;
        fresh(133.7f);
        t0 = Q.tick;
        go();
        for (i = 0; i < 600; i++) {                     /* ten minutes of clock, looked at once a second */
            int k;
            for (k = 0; k < 345; k++)
                w_render(128);
            e = fabs((double)d_loop_pos(AT) - want_pos(t0, 0)) * NSND;
            e = e > NSND / 2 ? NSND - e : e;
            if (e > worst)
                worst = e;
        }
        snprintf(d, sizeof d, "furthest from the clock in ten minutes at 133.7: %.2f frames", worst);
        ok("LOOP does not drift from the clock", worst < 2.0, d);
        C(FC_TEMPO, -1, -1, 0, 0, 0, 71.3f);            /* the tempo moved while it plays */
        for (i = 0; i < 400; i++)
            w_render(128);
        e = fabs((double)d_loop_pos(AT) - want_pos(t0, 0)) * NSND;
        e = e > NSND / 2 ? NSND - e : e;
        snprintf(d, sizeof d, "%.2f frames off after the tempo went from 133.7 to 71.3", e);
        ok("nor when the tempo changes under it", e < 2.0, d);
    }

    fresh(120);
    C(FC_AUDIO_CLIP, AT, 0, 0, 2, 0, 0);                /* the sound that does not meet itself at the seam */
    go();
    rec(8);
    amp = peak(44100, 88200);
    snprintf(d, sizeof d, "largest step %.3f of the level; cut straight it would be %.2f", maxstep(200, nout) / amp,
             fabs(sin(1.0) - sin(2 * PI * 440.3 * 2 + 1.0)));
    ok("a seam that does not meet is crossed, not jumped", maxstep(200, nout) / amp < 0.2f, d);

    /* ---- SLICE */
    fresh(90);
    set(AT, src(), LP_MODE, LM_SLICE);
    set(AT, src(), LP_GRID, 2);
    go();
    rec(8);
    snprintf(d, sizeof d, "a wave every %.3f frames at 90, the tempo it was not recorded at", period(4410, nout));
    ok("SLICE keeps the sound's own pitch at another tempo", fabs(period(4410, nout) - 100.0) < 0.05, d);

    fresh(90);
    C(FC_AUDIO_CLIP, AT, 0, 0, 1, 0, 0);
    set(AT, src(), LP_MODE, LM_SLICE);
    set(AT, src(), LP_GRID, 0);
    go();
    rec(8);
    n = onsets(0, nout, peak(0, nout) * 0.2f, 2000, on, 64);
    {
        long worst = 0;
        for (i = 0; i < n; i++) {
            const long e = labs(on[i] - FD_OUT_LATE - (long)(i * 29400.0 + 0.5));     /* (the way out is FD_OUT_LATE frames late) */
            worst = e > worst ? e : worst;
        }
        for (i = 0; i < n && getenv("FD_DEBUG"); i++)
            printf("  onset %d at %ld\n", i, on[i]);
        snprintf(d, sizeof d, "%d bursts, the furthest %ld frames from its beat (a beat at 90 is 29400)", n, worst);
        ok("SLICE starts each piece on its beat", n >= 11 && worst <= 40, d);
    }
    set(AT, src(), LP_PITCH, 12);
    nout = 0;
    rec(4);
    {
        long a[8];
        const int m = onsets(0, nout, peak(0, nout) * 0.2f, 2000, a, 8);
        snprintf(d, sizeof d, "a wave every %.2f frames inside a burst, an octave up of 22.05", m ? period(a[1], a[1] + 250) : 0);
        ok("PITCH moves a slice's pitch and not its beat", m > 3 && fabs(period(a[1], a[1] + 250) - 11.025) < 0.4 && labs((a[2] - a[1]) - 29400) <= 40, d);
    }

    /* ---- FREE */
    fresh(90);
    set(AT, src(), LP_MODE, LM_FREE);
    go();
    rec(8);
    {
        const long bar = (long)(4 * 60.0 / 90 * FD_SR);  /* 117600 frames; the sound is 88200 */
        snprintf(d, sizeof d, "a wave every %.3f frames; level %.4f after its end, %.4f once the clip comes round", period(4410, 80000),
                 peak(89000, bar - 500), peak(bar + 500, bar + 5000));
        ok("FREE plays the sound once at its own speed each time the clip comes round",
           fabs(period(4410, 80000) - 100.0) < 0.02 && peak(89000, bar - 500) < 1e-4f && peak(bar + 500, bar + 5000) > 0.02f, d);
    }

    /* a change is heard at once, not when the clip comes round (docs/M0-AUDIT.md 125) */
    fresh(90);
    set(AT, src(), LP_MODE, LM_FREE);
    go();
    rec(0.5);
    set(AT, src(), LP_PITCH, 12);
    rec(0.5);
    snprintf(d, sizeof d, "a wave every %.3f frames before PITCH was turned, %.3f in the half second after", period(4410, 20000), period(24000, 40000));
    ok("FREE takes another pitch where it is playing", fabs(period(4410, 20000) - 100.0) < 0.05 && fabs(period(24000, 40000) - 50.0) < 0.05, d);
    fresh(90);
    set(AT, src(), LP_MODE, LM_REPITCH);
    go();
    rec(0.5);
    set(AT, src(), LP_MODE, LM_FREE);
    rec(0.5);
    snprintf(d, sizeof d, "REPITCH for half a second, then FREE: its level in the next half second %.4f, a wave every %.3f frames", (double)peak(24000, 40000), period(24000, 40000));
    ok("FREE chosen while the clip plays goes on from where it was", peak(24000, 40000) > 0.02f && fabs(period(24000, 40000) - 100.0) < 0.05, d);

    /* ---- WARP (docs/M0-AUDIT.md 123): the clip's length and the sound's own pitch */
    fresh(90);
    set(AT, src(), LP_MODE, LM_WARP);
    go();
    rec(8);
    {
        float lo = 1e9f, hi = 0;
        long w;
        for (w = 8820; w + 4410 < nout; w += 4410) {    /* its level, a tenth of a second at a time: no holes between the grains */
            const float p = peak(w, w + 4410);
            lo = p < lo ? p : lo, hi = p > hi ? p : hi;
        }
        snprintf(d, sizeof d, "a wave every %.3f frames at 90, the tempo it was not recorded at; its level between %.3f and %.3f", period(4410, nout), (double)lo, (double)hi);
        ok("WARP keeps the sound's own pitch at another tempo, with no holes", fabs(period(4410, nout) - 100.0) < 0.3 && lo > 0.8f * hi && hi > 0.02f, d);
    }
    set(AT, src(), LP_PITCH, 12);
    nout = 0;
    rec(4);
    snprintf(d, sizeof d, "a wave every %.3f frames, an octave up of 100", period(8820, nout));
    ok("and PITCH moves its pitch without moving its time", fabs(period(8820, nout) - 50.0) < 0.3, d);
    fresh(120);
    set(AT, src(), LP_MODE, LM_WARP);
    go();
    rec(4);
    {
        float lo = 1e9f, hi = 0;
        long w;
        for (w = 8820; w + 4410 < nout; w += 4410) {
            const float p = peak(w, w + 4410);
            lo = p < lo ? p : lo, hi = p > hi ? p : hi;
        }
        snprintf(d, sizeof d, "at its own tempo: a wave every %.4f frames, its level between %.4f and %.4f", period(4410, nout), (double)lo, (double)hi);
        ok("at the tempo it was recorded at WARP plays the sound as it is", fabs(period(4410, nout) - 100.0) < 0.01 && lo > 0.97f * hi, d);
    }
    fresh(90);
    C(FC_AUDIO_CLIP, AT, 0, 0, 1, 0, 0);                /* the bursts */
    set(AT, src(), LP_MODE, LM_WARP);
    go();
    rec(8);
    n = onsets(0, nout, peak(0, nout) * 0.2f, 2000, on, 64);
    {
        long worst = 0;
        for (i = 0; i < n; i++) {
            const long e = labs(on[i] - FD_OUT_LATE - (long)(i * 29400.0 + 0.5));     /* (the way out is FD_OUT_LATE frames late) */
            worst = e > worst ? e : worst;
        }
        snprintf(d, sizeof d, "%d bursts, the furthest %ld frames from its beat (a beat at 90 is 29400; a grain may start 256 either side)", n, worst);
        ok("WARP keeps each beat of the sound on the clip's beat", n >= 11 && worst <= 700, d);
    }
    {                                                   /* FOR: DRUMS' short grain smears a hit less far than TONES' long one (docs/reviews/DECISIONS.md) */
        double late[2];
        int f;
        for (f = 0; f < 2; f++) {                       /* of each burst's sound, how much comes more than 600 frames (14 ms) after it starts: the burst itself is gone by then */
            double sum = 0;
            int cnt = 0;
            long j;
            fresh(90);
            C(FC_AUDIO_CLIP, AT, 0, 0, 1, 0, 0);
            set(AT, src(), LP_MODE, LM_WARP), set(AT, src(), LP_FOR, f ? 1 : 0);
            go();
            rec(8);
            n = onsets(0, nout, peak(0, nout) * 0.2f, 2000, on, 64);
            for (i = 0; i < n && on[i] + 6000 < nout; i++) {
                double all = 0, after = 0;
                for (j = on[i] > 200 ? on[i] - 200 : 0; j < on[i] + 6000; j++)     /* (from the first frame at most: before it is not the recording's, M0-AUDIT 505) */
                    all += (double)OUT[j] * OUT[j], after += j > on[i] + 600 ? (double)OUT[j] * OUT[j] : 0;
                sum += after / all, cnt++;
            }
            late[f] = cnt ? 10 * log10(sum / cnt + 1e-12) : 0;
        }
        snprintf(d, sizeof d, "at 90 (the sound is 120): the sound of a hit later than 14 ms after it starts, %.1f dB of the hit with DRUMS, %.1f dB with TONES", late[0], late[1]);
        ok("WARP FOR DRUMS smears a hit less far than TONES does", late[0] < late[1] - 3, d);
    }
    {                                                   /* TONES is the grain WARP always had: a project's LOOP sounds as it did */
        fresh(120);
        ok("LOOP's FOR comes as TONES, the grain WARP had before", P.t[AT].synth[LP_FOR] == 1, "");
    }

    /* the searches of eight WARP clips spread over blocks, and the sound the same as when each searches when due
     * (docs/M0-AUDIT.md 129) */
    {
        static float first[44100 * 8];
        int most[2] = { 0, 0 }, pass, t;
        long w, nfirst = 0;
        float diff = 0;
        for (pass = 0; pass < 2; pass++) {
            fresh(90);
            d_wp_each(pass ? 2 : 0);
            for (t = 0; t < FD_NT; t++) {
                if (t != AT) {
                    C(FC_TRACK_TYPE, t, -1, TY_AUDIO, 0, 0, 0);
                    sound(t, 0, TICKS, NSND, "TICKS");
                    C(FC_AUDIO_CLIP, t, 0, 0, 0, 0, 0);
                }
                C(FC_AUDIO_CLIP, t, 0, 0, 1, 0, 0);
                set(t, P.t[t].id_src, LP_MODE, LM_WARP);
                K(FC_LAUNCH, t, 0, -1, 0, 0, 0, 0);
            }
            w_play(1);
            for (w = 0; w < 44100 * 8 / 128; w++) {
                const float *o = w_render(128);
                int k;
                most[pass] = d_wp_searches() > most[pass] ? d_wp_searches() : most[pass];
                for (k = 0; k < 128; k++) {
                    if (!pass)
                        first[nfirst++] = o[k];
                    else if (fabsf(o[k] - first[w * 128 + k]) > diff)
                        diff = fabsf(o[k] - first[w * 128 + k]);
                }
            }
        }
        d_wp_each(2);
        snprintf(d, sizeof d, "the most searches in one block: %d each when due, %d spread; the two differ by at most %.6f", most[0], most[1], (double)diff);
        ok("eight WARP clips search in different blocks and sound the same", most[0] >= 8 && most[1] <= 2 && diff < 1e-4f, d);
    }

    /* ---- the stretch */
    fresh(120);
    C(FC_AUDIO_CLIP, AT, 0, 0, 1, 0, 0);
    C(FC_AUDIO_CLIP, AT, 0, 1, 0, 0, 0.5f);
    C(FC_CLIP_LEN, AT, 0, 8, 0, 0, 0);                  /* its second half, as half a bar */
    go();
    rec(4);
    n = onsets(0, nout, peak(0, nout) * 0.2f, 2000, on, 64);
    snprintf(d, sizeof d, "%d bursts in four seconds, the first at %ld, the next %ld later", n, n ? on[0] : -1, n > 1 ? on[1] - on[0] : -1);
    ok("a clip plays only the stretch between its two points", n == 8 && on[0] - FD_OUT_LATE < 40 && labs(on[1] - on[0] - 22050) <= 40, d);
    C(FC_AUDIO_CLIP, AT, 0, 1, 0, 0, 0.7f);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(d, sizeof d, "moved to 0.7, undone: it starts at %.3f again", (double)P.t[AT].clip[0].as);
    ok("moving the stretch is a step of undo", fabsf(P.t[AT].clip[0].as - 0.5f) < 1e-6f, d);
    ok("the stretch's ends cannot cross", (C(FC_AUDIO_CLIP, AT, 0, 2, 0, 0, 0.2f), P.t[AT].clip[0].ae > P.t[AT].clip[0].as), "");

    /* ---- silence without clicks */
    fresh(120);
    go();
    rec(1.3);
    amp = peak(22050, 44100);
    {
        long a = nout;
        w_play(0);
        rec(0.5);
        snprintf(d, sizeof d, "silent %ld frames after the stop; largest step on the way %.3f of the level", ({ long j = nout; while (j > a && fabsf(OUT[j - 1]) < 1e-5f) j--; j - a; }), maxstep(a, nout) / amp);
        ok("stopping lets the sound down in two milliseconds, without a click", peak(a + 400, nout) < 1e-5f && maxstep(a, nout) / amp < 0.09f, d);
    }
    fresh(120);
    C(FC_AUDIO_CLIP, AT, 1, 0, 2, 0, 0);
    go();
    rec(1.0);
    amp = peak(22050, 44100);
    {
        long a = nout;
        K(FC_LAUNCH, AT, 1, -1, 0, 0, 0, 0);
        rec(4);
        snprintf(d, sizeof d, "largest step from the launch on %.3f of the level", maxstep(a, nout) / amp);
        ok("another clip launched crosses over from the one playing", maxstep(a, nout) / amp < 0.2f && Q.tr[AT].clip == 1, d);
    }
    {
        int64_t t0;
        double e;
        long a;
        fresh(101);
        t0 = Q.tick;
        go();
        rec(1.7);
        a = nout;
        C(FC_TRACK_MUTE, AT, -1, 1, 0, 0, 0);
        rec(1.1);
        snprintf(d, sizeof d, "level %.5f while muted; %d voices sounding", peak(a + 200, nout), d_voices());
        ok("a muted audio track is silent, and plays on unheard so its meter moves", peak(a + 200, nout) < 1e-5f && d_voices() > 0, d);    /* (docs/M0-AUDIT.md 135) */
        C(FC_TRACK_MUTE, AT, -1, 0, 0, 0, 0);
        rec(0.3);
        e = fabs((double)d_loop_pos(AT) - want_pos(t0, 0)) * NSND;
        snprintf(d, sizeof d, "%.2f frames from the clock", e);
        ok("and heard again it comes in where the clock is", e < 2 && peak(nout - 4000, nout) > 0.02f, d);
        C(FC_DEVICE_POWER, AT, -1, 1, 0, 0, 0);
        a = nout;
        rec(0.9);
        snprintf(d, sizeof d, "level %.5f once let down", peak(a + 400, nout));
        ok("LOOP switched off falls silent", peak(a + 400, nout) < 1e-5f, d);
        C(FC_DEVICE_POWER, AT, -1, 1, 1, 0, 0);
        rec(0.7);
        e = fabs((double)d_loop_pos(AT) - want_pos(t0, 0)) * NSND;
        snprintf(d, sizeof d, "%.2f frames from the clock", e);
        ok("and switched on again comes in where the clock is", e < 2 && peak(nout - 4000, nout) > 0.02f, d);
    }

    /* ---- scenes */
    fresh(120);
    C(FC_SCENE, -1, -1, 0, 0, 0, 0);
    w_play(1);
    rec(1);
    snprintf(d, sizeof d, "level %.3f; the track plays clip %d", peak(0, nout), Q.tr[AT].clip);
    ok("a scene launches a clip that holds only sound", Q.tr[AT].clip == 0 && peak(0, nout) > 0.02f, d);

    /* ---- the project file */
    {
        static fd_project a, b;
        size_t na = 0, nb = 0;
        char *ta, *tb;
        int same;
        fresh(120);
        C(FC_AUDIO_CLIP, AT, 2, 0, 1, 0, 0);
        C(FC_AUDIO_CLIP, AT, 2, 1, 0, 0, 0.125f);
        C(FC_AUDIO_CLIP, AT, 2, 2, 0, 0, 0.625f);
        set(AT, src(), LP_MODE, LM_SLICE);
        set(AT, src(), LP_PITCH, -5);
        K(FC_INSERT_ADD, AT, -1, -1, -1, IN_GATE, 0, 0);
        a = P;
        ta = st_to_text(&a, &na);
        same = st_from_text(&b, ta, na);
        tb = st_to_text(&b, &nb);
        snprintf(d, sizeof d, "%zu bytes; clip 2: sound %d, %.3f to %.3f; LOOP %s, pitch %d; place 1 holds \"%s\"", na, b.t[AT].clip[2].au - 1,
                 (double)b.t[AT].clip[2].as, (double)b.t[AT].clip[2].ae, (int)b.t[AT].clip[0].lp[LP_MODE] == LM_SLICE ? "SLICE" : "?", (int)b.t[AT].clip[0].lp[LP_PITCH], b.t[AT].slot[1].path);
        ok("an audio track is saved and opened as it was", same && na == nb && !memcmp(ta, tb, na) && b.t[AT].type == TY_AUDIO && b.t[AT].clip[2].au == 2
           && fabsf(b.t[AT].clip[2].as - 0.125f) < 1e-6f && fabsf(b.t[AT].clip[2].ae - 0.625f) < 1e-6f && b.t[AT].clip[0].lpon && (int)b.t[AT].clip[0].lp[LP_MODE] == LM_SLICE
           && (int)b.t[AT].clip[0].lp[LP_PITCH] == -5 && (int)b.t[AT].clip[2].lp[LP_PITCH] == 0 && (int)b.t[AT].synth[LP_PITCH] == 0 && !strcmp(b.t[AT].slot[1].path, "page:TICKS") && b.t[AT].ins[0] == IN_GATE && b.t[AT].id_seq == 0, d);
        free(ta), free(tb);
    }

    /* ---- a sound laid on the timeline (AUDIO_LAY, docs/M0-AUDIT.md 565) */
    {
        fd_tline *const tl = &P.t[AT].tl;
        fd_clip *const q = P.t[AT].clip;
        static float LONG[44100 * 40];
        static fd_project b;
        char *ta;
        size_t na = 0;
        int u0;
        double per;
        for (i = 0; i < 44100 * 40; i++)
            LONG[i] = 0.25f * (float)sin(2 * PI * 441.0 * i / FD_SR);
        fresh(130);                                     /* two seconds are 17.33 sixteenths */
        C(FC_PAD_BUILTIN, AT, -1, 3, 0, 0, 0);          /* (something in place 3 before) */
        u0 = u_depth();
        sound(AT, 3, SINE, NSND, "SINE ON THE LINE");
        K(FC_AUDIO_LAY, AT, -1, -1, 32, 3, 0, 0);
        snprintf(d, sizeof d, "%d item(s): at %u, %d long, clip %d \"%s\", %d steps, its stretch to %.4f; %d step(s) of undo", tl->na, (unsigned)tl->arr[0].at, tl->arr[0].len, tl->arr[0].clip, q[16].name, q[16].len, (double)q[16].ae, u_depth() - u0);
        ok("a sound let go on the timeline is a clip of its own there, as long as the sound", tl->na == 1 && tl->arr[0].at == 32 && tl->arr[0].len == 18 && tl->arr[0].clip == 16 && q[16].used && q[16].au == 4
           && q[16].len == 18 && fabsf(q[16].ae - 18 / 17.33333f) < 1e-4f && !strcmp(q[16].name, "SINE ON THE"), d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "undone: %d item(s), place 3 holds \"%s\"", tl->na, d_sample_name(AT, 3));
        ok("one undo takes the clip and its sound away, what the place held back in it", tl->na == 0 && !q[16].used && strcmp(d_sample_name(AT, 3), "SINE ON THE LINE"), d);
        C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        ok(".. and one redo brings both back", tl->na == 1 && q[16].used && q[16].au == 4 && !strcmp(d_sample_name(AT, 3), "SINE ON THE LINE"), d_sample_name(AT, 3));
        C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        nout = 0;
        w_play(1);
        rec(8);                                         /* bar 3 begins at 3.69 s; the sound ends at 5.69 */
        per = period(44100 * 4, 44100 * 5);
        snprintf(d, sizeof d, "a wave every %.3f frames (100 as recorded); level %.3f before, %.3f in it, %.4f after it ends", per, peak(0, 44100 * 3.6), peak(44100 * 4, 44100 * 5), peak(44100 * 5.75, nout));
        ok("it plays at the sound's own speed, though it lasts no whole number of steps, and is silent after", fabs(per - 100) < 0.02 && peak(0, 44100 * 3.6) < 1e-4f && peak(44100 * 4, 44100 * 5) > 0.02f && peak(44100 * 5.75, nout) < 1e-3f, d);
        w_play(0);
        ta = st_to_text(&P, &na);
        ok("the stretch past the sound's end is kept with the project", st_from_text(&b, ta, na) && fabsf(b.t[AT].clip[16].ae - q[16].ae) < 1e-5f, "");
        free(ta);
        fresh(120);                                     /* 40 seconds: twenty bars, more than a clip can be */
        sound(AT, 4, LONG, 44100 * 40, "LONG");
        u0 = u_depth();
        K(FC_AUDIO_LAY, AT, -1, -1, 0, 4, 0, 0);
        snprintf(d, sizeof d, "%d items: %d and %d long, the second at %u, its stretch %.3f to %.3f", tl->na, tl->arr[0].len, tl->arr[1].len, (unsigned)tl->arr[1].at, (double)q[17].as, (double)q[17].ae);
        ok("a sound longer than a clip is laid as several, one after the other", tl->na == 2 && tl->arr[0].len == 256 && tl->arr[1].at == 256 && tl->arr[1].len == 64 && fabsf(q[17].as - 0.8f) < 1e-6f && q[17].ae == 1, d);
        nout = 0;
        w_play(1);
        rec(41);
        snprintf(d, sizeof d, "the largest step near the seam %.4f of the level (one clip crosses over to another within 0.13); a wave every %.3f", maxstep(44100 * 31, 44100 * 33) / peak(44100 * 30, 44100 * 31), period(44100 * 33, 44100 * 39));
        ok("and the seam between two cannot be heard", maxstep(44100 * 31, 44100 * 33) / peak(44100 * 30, 44100 * 31) < 0.13f && fabs(period(44100 * 33, 44100 * 39) - 100) < 0.02, d);
        w_play(0);
        fresh(130);                                     /* into a clip: as long as the sound, in the session (571) as on the timeline */
        K(FC_AUDIO_LAY, AT, 5, -1, 0, 0, 0, 0);
        K(FC_AUDIO_LAY, AT, -1, -1, 0, 0, 0, 0);
        K(FC_AUDIO_LAY, AT, tl->arr[0].clip, -1, 0, 1, 0, 0);
        snprintf(d, sizeof d, "clip 6: sound %d, %d steps, %.2f to %.2f; the timeline's: sound %d, %d steps, the item %d long", q[5].au, q[5].len, (double)q[5].as, (double)q[5].ae, q[16].au, q[16].len, tl->arr[0].len);
        ok("a sound into a clip: the sound's own length, in the session and in a timeline's clip, its item as it was", q[5].used && q[5].au == 1 && q[5].len == 18 && fabsf(q[5].ae - 18 / 17.33333f) < 1e-4f && q[16].au == 2 && q[16].len == 18 && tl->na == 1 && tl->arr[0].len == 18, d);
        {                                               /* a length given by hand: the sound fills it (571) */
            float x2, x1, e16, u;
            C(FC_CLIP_LEN, AT, 5, 36, 0, 0, 0), x2 = q[5].ae;
            C(FC_CLIP_LEN, AT, 5, 18, 0, 0, 0), x1 = q[5].ae;
            C(FC_CLIP_LEN, AT, 5, 16, 0, 0, 0), e16 = q[5].ae;
            C(FC_UNDO, -1, -1, 0, 0, 0, 0), u = q[5].ae;
            snprintf(d, sizeof d, "its stretch ends at %.4f twice as long, %.4f half of that, %.4f at 16 steps; undone %.4f and %d steps", (double)x2, (double)x1, (double)e16, (double)u, q[5].len);
            ok("given a length by hand the sound fills it; twice and half as long are twice and half the speed", x2 > 1.03f && x1 > 1.03f && e16 == 1 && u > 1.03f && q[5].len == 18, d);
            sound(AT, 6, LONG, 44100 * 40, "LONG");
            K(FC_AUDIO_LAY, AT, 6, -1, 0, 6, 0, 0);
            snprintf(d, sizeof d, "%d steps, its stretch to %.4f", q[6].len, (double)q[6].ae);
            ok("a sound longer than a clip, in the session: its first 256 steps, at its own speed", q[6].len == 256 && fabsf(q[6].ae - 256 / (40 * 130 / 15.0f)) < 1e-4f, d);
        }
        {
            const fd_cmd k = { FC_AUDIO_LAY, 0, 0, AT, -1, -1, -1, 64, 0, 0, 0 };
            fd_reply r;
            const int d1 = u_depth(), done = (g_waits = 1, fd_cmd_apply(&k, 0, 0, &r));
            g_waits = 0;
            ok("a place whose sound is not read yet: not refused, 0 clips, nothing changed", done && r.result == 0 && tl->na == 1 && u_depth() == d1, "");
        }
        d_sample_missing(AT, 1, 1);
        ok("one whose file is missing is refused", refused(FC_AUDIO_LAY, AT, -1, 0, 1, 0, 0), g_why);
        d_sample_missing(AT, 1, 0);
        ok("a place there is not is refused", refused(FC_AUDIO_LAY, AT, -1, 0, 16, 0, 0), g_why);
        ok("and a track of another kind", refused(FC_AUDIO_LAY, 2, -1, 0, 0, 0, 0), g_why);
    }

    /* ---- LOOP's values are the clip's (docs/M0-AUDIT.md 574) */
    {
        fd_tline *const tl = &P.t[AT].tl;
        fd_clip *const q = P.t[AT].clip;
        static fd_project b;
        const char *why = 0;
        char *ta;
        size_t na = 0;
        double p1, p2;
        (void)why;
        fresh(120);
        K(FC_AUDIO_LAY, AT, -1, -1, 0, 0, 0, 0);        /* a sine of a hundred frames a wave, one bar */
        K(FC_ARR_EDIT, AT, -1, -1, 0, 4, 0, 0);         /* duplicated after itself */
        snprintf(d, sizeof d, "%d items, clips %d and %d", tl->na, tl->arr[0].clip, tl->arr[1].clip);
        ok("a timeline's audio clip duplicated is another clip", tl->na == 2 && tl->arr[0].clip != tl->arr[1].clip && q[tl->arr[1].clip].lpon, d);
        {
            const fd_cmd k = { FC_PARAM_SET, 0, 0, AT, (int16_t)tl->arr[1].clip, DV_SOUND, -1, LP_MODE, -1, (int32_t)src(), LM_WARP }, k2 = { FC_PARAM_SET, 0, 0, AT, (int16_t)tl->arr[1].clip, DV_SOUND, -1, LP_PITCH, -1, (int32_t)src(), 12 };
            fd_cmd_apply(&k, 0, 0, 0), fd_cmd_apply(&k2, 0, 0, 0);
        }
        nout = 0;
        w_play(1);
        rec(4);
        p1 = period(22050, 66150), p2 = period(110250, 154350);
        snprintf(d, sizeof d, "PITCH 12 on the second alone: a wave every %.2f frames in the first, %.2f in the second; the chosen clip and the track %.0f %.0f", p1, p2, (double)q[0].lp[LP_PITCH], (double)P.t[AT].synth[LP_PITCH]);
        ok("and its LOOP is its own: the first plays on as it was", fabs(p1 - 100) < 0.05 && fabs(p2 - 50) < 0.5 && P.t[AT].synth[LP_PITCH] == 0 && P.t[AT].clip_sel == 0, d);
        w_play(0);
        ta = st_to_text(&P, &na);
        ok("kept with the project, a clip at a time", st_from_text(&b, ta, na) && b.t[AT].clip[tl->arr[1].clip].lp[LP_PITCH] == 12 && b.t[AT].clip[tl->arr[0].clip].lp[LP_PITCH] == 0, "");
        free(ta);
        fresh(120);                                     /* a project from before: its clips play by the track's values until one is turned */
        q[0].lpon = 0, q[3] = q[0], P.t[AT].synth[LP_MODE] = LM_FREE, P.t[AT].synth[LP_PITCH] = -7;
        ok("a clip of an older project plays by the track's values", m_au_vals(&P.t[AT], 0)[LP_PITCH] == -7 && m_au_vals(&P.t[AT], 3)[LP_PITCH] == -7, "");
        set(AT, src(), LP_PITCH, 5);
        ok("one turned takes them all with it and leaves the others", q[0].lpon && q[0].lp[LP_PITCH] == 5 && q[0].lp[LP_MODE] == LM_FREE && m_au_vals(&P.t[AT], 3)[LP_PITCH] == -7, "");
    }

    /* ---- a LOOP value turned is a step of undo of its own, the clip and its sound stay (docs/M0-AUDIT.md 589); the stretch trimmed, its length with it (590) */
    {
        fd_tline *const tl = &P.t[AT].tl;
        fd_clip *const q = P.t[AT].clip;
        double p1, p2;
        int own;
        fresh(120);
        K(FC_AUDIO_LAY, AT, 0, -1, 0, 0, 0, 0);
        {
            const fd_cmd a = { FC_PARAM_SET, 0, 0, AT, 0, DV_SOUND, -1, LP_MODE, -1, (int32_t)src(), LM_WARP }, b = { FC_PARAM_SET, 0, 0, AT, 0, DV_SOUND, -1, LP_LEVEL, -1, (int32_t)src(), 0.3f },
                         b2 = { FC_PARAM_SET, FD_CF_CONT, 0, AT, 0, DV_SOUND, -1, LP_LEVEL, -1, (int32_t)src(), 0.2f };
            fd_cmd_apply(&a, 0, 0, 0), fd_cmd_apply(&b, 0, 0, 0), fd_cmd_apply(&b2, 0, 0, 0);
        }
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        p1 = q[0].lp[LP_LEVEL];
        snprintf(d, sizeof d, "LEVEL %.2f, MODE %d, sound %d", p1, (int)q[0].lp[LP_MODE], q[0].au);
        ok("undo takes back a turn of LOOP's LEVEL, all of it", fabs(p1 - 0.8) < 0.01 && (int)q[0].lp[LP_MODE] == LM_WARP && q[0].au == 1, d);
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        ok(".. then MODE, and the clip keeps its sound", (int)q[0].lp[LP_MODE] == LM_REPITCH && q[0].au == 1 && q[0].used, "");
        K(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
        ok(".. and redo puts it on again", (int)q[0].lp[LP_MODE] == LM_WARP && q[0].au == 1, "");

        fresh(120);
        K(FC_AUDIO_LAY, AT, -1, -1, 0, 0, 0, 0);        /* a bar of a hundred frames a wave, then another item a bar later */
        K(FC_ARR_LAY, AT, -1, -1, 32, 16, tl->arr[0].clip, 0);
        own = tl->arr[m_arr_at(tl, 0)].clip;
        {
            const fd_cmd tr = { FC_AUDIO_CLIP, 0, 0, AT, (int16_t)own, -1, -1, 3, 16777216, 12, 0.25f };
            fd_cmd_apply(&tr, 0, 0, 0);
        }
        nout = 0;
        w_play(1);
        rec(2);
        p1 = period(4000, 60000), p2 = period(8000, 40000);
        snprintf(d, sizeof d, "a wave every %.2f frames; the clip %d steps, its item %d", p1, q[own].len, tl->arr[m_arr_at(tl, 0)].len);
        ok("a quarter trimmed off the front: the pitch stays, the clip and its item are twelve steps", fabs(p1 - 100) < 0.05 && fabs(p2 - 100) < 0.05 && q[own].len == 12 && tl->arr[m_arr_at(tl, 0)].len == 12 && fabsf(q[own].as - 0.25f) < 1e-6f, d);
        w_play(0);
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "clip %d steps, item %d, from %.2f", q[own].len, tl->na ? tl->arr[m_arr_at(tl, 0)].len : -1, (double)q[own].as);
        ok(".. one undo gives both back", tl->na == 2 && q[own].len == 16 && tl->arr[m_arr_at(tl, 0)].len == 16 && q[own].as == 0, d);
        K(FC_AUDIO_CLIP, AT, own, -1, 3, (int)(3.0 * 16777216), 48, 0);
        snprintf(d, sizeof d, "clip %d steps, item %d", q[own].len, tl->arr[m_arr_at(tl, 0)].len);
        ok(".. made longer, its item stops at the next one", q[own].len == 48 && tl->arr[m_arr_at(tl, 0)].len == 32, d);
        ok("a stretch that ends before it starts is refused", refused(FC_AUDIO_CLIP, AT, own, 3, 1000, 4, 0.5f), g_why);
    }

    /* ---- a track's kind */
    {
        uint32_t was, next;
        int notes, fx;
        w_init();
        C(FC_PROJECT_DEMO, -1, -1, 0, 0, 0, 0);
        notes = P.t[1].clip[0].nn, fx = P.t[1].ins[0], was = P.t[1].id_src, next = P.next_id;
        C(FC_TRACK_TYPE, 1, -1, TY_AUDIO, 0, 0, 0);
        snprintf(d, sizeof d, "%d notes and effect %d kept; its sound was device %u and is %u", P.t[1].clip[0].nn, P.t[1].ins[0], (unsigned)was, (unsigned)P.t[1].id_src);
        ok("a track made an audio track keeps its clips, effects and mix, and gets a new device", P.t[1].type == TY_AUDIO && P.t[1].clip[0].nn == notes && notes > 0
           && P.t[1].ins[0] == fx && P.t[1].id_src >= next && P.t[1].id_seq == 0, d);
        ok("its notes cannot be sent on, and none can be sent to it", refused(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(2, PT_EV_IN), 1, 0)
           && refused(FC_ROUTE, -1, -1, FD_PORT(2, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 1, 0), g_why);
        ok("a clip of another kind of track holds no sound", refused(FC_AUDIO_CLIP, 2, 0, 0, 0, 0, 0), g_why);
        C(FC_TRACK_TYPE, 1, -1, TY_SYNTH, 0, 0, 0);
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        nout = 0;
        rec(2);
        snprintf(d, sizeof d, "level %.3f with its %d notes", peak(0, nout), P.t[1].clip[0].nn);
        ok("made a synth again it plays its notes", P.t[1].type == TY_SYNTH && P.t[1].seq == SQ_STEP && P.t[1].id_seq && peak(0, nout) > 0.01f, d);
    }

    /* ---- the pulse gate */
    fresh(120);
    {
        long a;
        float open, shut;
        int k, edges = 0;
        long first = -1, lastedge = 0, worst = 0;
        K(FC_INSERT_ADD, AT, -1, -1, -1, IN_GATE, 0, 0);
        set(AT, P.t[AT].id_ins[0], 0, 6);               /* 1/16 (the sixth since the dotted lengths came into its list) */
        set(AT, P.t[AT].id_ins[0], 1, 1);
        set(AT, P.t[AT].id_ins[0], 2, 0.5f);
        set(AT, P.t[AT].id_ins[0], 3, 0);
        go();
        rec(8);
        a = 0;
        /* the level over each 100 frames (one wave): where it rises through half is a pulse opening */
        for (k = 1; k * 100 + 100 < nout; k++) {
            const float p0 = peak((k - 1) * 100, k * 100), p1 = peak(k * 100, k * 100 + 100);
            if (p0 < 0.03f && p1 >= 0.03f) {
                const long at = k * 100, e = labs(at - (long)(floor(at / 5512.5 + 0.5) * 5512.5));
                edges++, worst = e > worst ? e : worst, lastedge = at;
                if (first < 0)
                    first = at;
            }
        }
        open = peak(5512 + 600, 5512 + 2400), shut = peak(5512 + 3200, 5512 + 5300);
        (void)a, (void)lastedge;
        snprintf(d, sizeof d, "%d pulses in 8 seconds (64 wanted), the furthest %ld frames from its 16th; open %.3f, shut %.5f", edges, worst, open, shut);
        ok("the pulse gate opens on every 16th, by the clock", edges >= 62 && edges <= 64 && worst <= 200 && open > 0.05f && shut < 0.002f, d);
        C(FC_TEMPO, -1, -1, 0, 0, 0, 150);
        nout = 0;
        rec(4);
        edges = 0;
        for (k = 1; k * 100 + 100 < nout; k++)
            if (peak((k - 1) * 100, k * 100) < 0.03f && peak(k * 100, k * 100 + 100) >= 0.03f)
                edges++;
        snprintf(d, sizeof d, "%d pulses in 4 seconds at 150 (40 wanted)", edges);
        ok("and follows the tempo", edges >= 39 && edges <= 41, d);
        set(AT, P.t[AT].id_ins[0], 1, 0);
        nout = 0;
        rec(2);
        snprintf(d, sizeof d, "lowest level over a wave %.3f, highest %.3f", ({ float lo = 9; for (k = 100; k * 100 + 100 < nout; k++) { const float p = peak(k * 100, k * 100 + 100); lo = p < lo ? p : lo; } lo; }), peak(10000, nout));
        ok("at no depth it lets everything through", ({ float lo = 9; for (k = 100; k * 100 + 100 < nout; k++) { const float p = peak(k * 100, k * 100 + 100); lo = p < lo ? p : lo; } lo; }) > peak(10000, nout) * 0.97f, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
