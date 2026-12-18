/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the recorder (core/rec.c, docs/M0-AUDIT.md 29). No sound card and no microphone: the input is a wave made
 * here and handed to the engine as a host would hand it, and what the engine plays is taken from memory. A recording
 * is compared with what went in, or with what came out, frame for frame. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"
/* a new project with every track and strip on its session: these checks press Play as the page does and hear the clips, as before the tracks
 * followed their arrangement (the design session's answer 13, docs/M0-AUDIT.md 517) */
#undef w_new
#define w_new() (K(FC_PROJECT_NEW, -1, -1, -1, 0, 0, 0, 0), K(FC_ARR_MODE, -1, -1, -1, 0, 0, 0, 0))

float *w_in(void);
int w_rec_settle(void);

#define AT 7                    /* the audio track */
#define SY 1                    /* a synth that plays under it */
static int failed;
static char d[400];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[64];
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
#define REC(a, src, lat) C(FC_AUDIO_REC, AT, 0, a, src, lat, 0)

/* what came out, as it stood before the master's level and its soft ceiling: both undone here, a side at a time */
#define NOUT (44100 * 130)
static float *PRE;              /* the two sides as one, as the recorder hears the mix */
static long nout;
static double g_mg = 1;
static double unceil(double y)  /* the way out was a curve once; under -1 dB it is the mix as it is now (docs/DEVICES-PLAN.md 7.5) */
{
    return y;
}
/* the input a host would give: a wave on the left, a slower one on the right, by the frame since the engine began */
static long g_frame;
static int g_feed;
static float in_l(long i) { return 0.4f * (float)sin(2 * 3.14159265358979 * 441.0 * (double)i / 44100.0) * (float)(0.6 + 0.4 * sin((double)i / 3000.0)); }
static float in_r(long i) { return 0.3f * (float)sin(2 * 3.14159265358979 * 147.0 * (double)i / 44100.0); }
static void run(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks; i++) {
        const float *o;
        if (g_feed) {
            float *in = w_in();
            for (k = 0; k < 128; k++)
                in[k] = in_l(g_frame + k), in[128 + k] = in_r(g_frame + k);
        }
        o = w_render(128);
        for (k = 0; k < 128 && nout < NOUT; k++, nout++)     /* (kept at the frame it was made at: the way out is FD_OUT_LATE frames late) */
            if (nout >= FD_OUT_LATE)
                PRE[nout - FD_OUT_LATE] = (float)((unceil(o[k]) + unceil(o[128 + k])) * 0.5 / g_mg);
        g_frame += 128;
    }
}
static void fresh(float bpm)
{
    int s;
    w_init();
    w_new();
    w_bpm(bpm);
    w_master(0.8f);
    g_mg = (double)(P.master * 1.25f) * (double)(P.master * 1.25f);
    C(FC_TRACK_TYPE, AT, -1, TY_AUDIO, 0, 0, 0);
    C(FC_TRACK_TYPE, SY, -1, TY_SYNTH, 0, 0, 0);
    for (s = 0; s < 16; s += 2)
        w_toggle(SY, 0, s, 40 + s);
    nout = 0, g_frame = 0, g_feed = 0;
}
static const float *snd(int slot) { return d_sample_data(AT, slot); }

int main(void)
{
    const fd_rec *q = rc_get();
    PRE = malloc(sizeof(float) * NOUT);

    /* ---- resampling on the bar: what is recorded is what was played, to the frame */
    {
        long began = -1, i, bad = 0, landed;
        int slot, n, steps;
        const float *b;
        double worst = 0;
        fresh(120);
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        run(0.7);
        slot = REC(1, RS_MIX, 999);
        snprintf(d, sizeof d, "place %d of the track's sounds; state %d (1: waiting for its bar); the lateness asked for a mix is %d frames", slot + 1, q->state, q->lat);
        ok("a recording asked for while the clock runs waits for the next bar", slot == 0 && q->state == RC_WAIT && q->lat == 0 && q->n == 0, d);
        while (q->state == RC_WAIT && nout < 44100 * 4)
            run(128.0 / 44100);
        began = nout - q->n;                            /* the frame its first frame was made at */
        run(1.1);
        REC(0, 0, 0);
        snprintf(d, sizeof d, "it began at frame %ld (the bar is at 88200, and the engine looks at its clock every 32 frames); asked to end at frame %ld, state %d (3: ending at the bar)", began, nout, q->state);
        ok("it begins in the stretch of frames the bar falls in, and asked to end it waits for the bar again", began > 88200 - 33 && began <= 88200 && q->state == RC_END && C(FC_AUDIO_REC, AT, 0, 1, RS_MIX, 0, 0) == -1000, d);
        while (q->state == RC_END && nout < 44100 * 7)
            run(128.0 / 44100);
        landed = nout;
        n = q->sound_n, b = snd(slot), steps = P.t[AT].clip[0].len;
        for (i = 0; i < n && began + i < landed - FD_OUT_LATE; i++) {
            const double e = fabs((double)b[i] - (double)PRE[began + i]);
            worst = e > worst ? e : worst, bad += e > 2e-5;
        }
        snprintf(d, sizeof d, "%d frames (a bar is 88200), %d steps, the clip plays [%.4f, %.4f] of it; against what was played: %ld frames differ, the furthest by %.2g",
                 n, steps, P.t[AT].clip[0].as, P.t[AT].clip[0].ae, bad, worst);
        ok("one bar of the engine's own mix is recorded frame for frame", q->state == RC_DONE && n > 88200 - 33 && n < 88200 + 33 && steps == 16 && bad == 0 && P.t[AT].clip[0].au == slot + 1 && P.t[AT].clip[0].as == 0 && P.t[AT].clip[0].ae == 1, d);
        snprintf(d, sizeof d, "the track plays clip %d from the bar it ended on, at step %d; its sound is called %s", Q.tr[AT].clip + 1, q_step(AT), d_sample_name(AT, slot));
        ok("and its clip plays on from that bar without being asked", Q.tr[AT].clip == 0 && q_step(AT) >= 0 && q_step(AT) < 2 && !strcmp(d_sample_name(AT, slot), "REC 1"), d);
        {   /* put away: a copy its own size takes the long memory's place, and the player reads on */
            const float *lent = snd(slot);
            const float pos0 = d_loop_pos(AT);
            const int did = w_rec_settle(), again = w_rec_settle(), same = snd(slot) != lent && d_sample_frames(AT, slot) == n;
            long diff = 0;
            for (i = 0; i < n && same && began + i < landed - FD_OUT_LATE; i++)
                diff += snd(slot)[i] != PRE[began + i] && fabs((double)snd(slot)[i] - (double)PRE[began + i]) > 2e-5;
            run(0.3);
            snprintf(d, sizeof d, "settled %d then %d; the sound moved to memory of its own: %s; %ld frames differ; the player was at %.4f of it and is at %.4f; state %d; the project calls it %s",
                     did, again, same ? "yes" : "no", diff, pos0, d_loop_pos(AT), q->state, P.t[AT].slot[slot].path);
            ok("put away, it is the same sound in memory its own size, and what was playing it plays on", did == 1 && again == 0 && same && diff == 0 && q->state == RC_IDLE && d_loop_pos(AT) > pos0 && d_loop_pos(AT) < pos0 + 0.2f
               && !strcmp(P.t[AT].slot[slot].path, "page:REC 1"), d);
        }
        {   /* the clip plays what was recorded, at the level of its track, in time */
            const float g = (P.t[AT].level * 1.25f) * (P.t[AT].level * 1.25f);
            long a;
            double num = 0, den = 0, dev = 0;
            C(FC_TRACK_MUTE, SY, -1, 1, 0, 0, 0);
            run(2.0);                                   /* to a bar, and the synth's last notes gone */
            while (q_step(AT) != 0 && nout < 44100 * 14)
                run(128.0 / 44100);
            while (q_step(AT) == 0 && nout < 44100 * 14)
                run(128.0 / 44100);
            a = nout;
            run(0.5);
            for (i = 2000; i < 20000; i++) {            /* against the recording, from where the player was */
                const double want = (double)snd(slot)[(long)((double)d_loop_pos(AT) * n) - (nout - (a + i))] * g;
                num += (double)PRE[a + i] * want, den += want * want, dev += fabs((double)PRE[a + i] - want);
            }
            snprintf(d, sizeof d, "what the track plays is %.4f of the recording at the fader's %.3f (1 would be the same); mean difference %.5f", den > 0 ? num / den : 0, g, dev / 18000);
            ok("heard alone, the clip plays the recording", den > 0 && num / den > 0.97 && num / den < 1.03, d);
        }
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "the clip plays place %d", P.t[AT].clip[0].au);
        ok("one undo takes the recording out of its clip", P.t[AT].clip[0].au == 0, d);
    }

    /* ---- the input, while the clock stands: begins and ends when told */
    {
        static const char *const NAME[] = { "both sides as one", "the left", "the right" };
        int src;
        for (src = 0; src < 3; src++) {
            long f0, i, bad = 0;
            int slot, n0, steps, n;
            fresh(120);
            g_feed = 1;
            run(0.2);
            slot = REC(1, src, 0);
            f0 = g_frame;
            run(0.5);
            n0 = q->n;
            steps = REC(0, 0, 0);
            n = q->sound_n;
            for (i = 0; i < n0; i++) {
                const float want = src == RS_LEFT ? in_l(f0 + i) : src == RS_RIGHT ? in_r(f0 + i) : (in_l(f0 + i) + in_r(f0 + i)) * 0.5f;
                bad += snd(slot)[i] != want;
            }
            for (i = n0; i < n; i++)
                bad += snd(slot)[i] != 0;
            snprintf(d, sizeof d, "%s: %d frames in half a second, made %d steps long (%d frames, the rest silence); %ld frames differ from the input; the clock stands and the clip %s",
                     NAME[src], n0, steps, n, bad, Q.tr[AT].clip == 0 ? "was launched" : "waits");
            ok(src == 0 ? "the input is recorded as it was given, from the block it was asked in to the block it was ended in" : src == 1 ? "the left side alone" : "the right side alone",
               slot == 0 && n0 == 22016 && steps == 4 && n == 22050 && bad == 0 && q->state == RC_DONE && !Q.playing && P.t[AT].clip[0].len == 4 && P.t[AT].clip[0].ae == 1, d);
            w_rec_settle();
        }
    }

    /* ---- an input that arrives late */
    {
        long f0, i, bad = 0;
        int slot, n0, n;
        const int LAT = 441;
        fresh(120);
        g_feed = 1;
        run(0.2);
        slot = REC(1, RS_LEFT, LAT);
        f0 = g_frame;
        run(0.5);
        n0 = q->n;
        REC(0, 0, 0);
        n = q->sound_n;
        snprintf(d, sizeof d, "ended with %d frames and state %d (4: its last frames still arriving)", n0, q->state);
        ok("an input said to be late goes on being recorded past its end", q->state == RC_TAIL && w_rec_settle() == 0, d);
        run(0.05);
        for (i = 0; i < n0 + LAT; i++)
            bad += snd(slot)[i] != in_l(f0 + i);
        snprintf(d, sizeof d, "%d frames more; the clip begins %.5f into the sound, which is frame %.1f; %ld frames differ from the input; state %d",
                 q->n - n0, P.t[AT].clip[0].as, (double)P.t[AT].clip[0].as * n, bad, q->state);
        ok("by as much as it is late, and its clip begins that far in", q->n == n0 + LAT && fabs((double)P.t[AT].clip[0].as * n - LAT) < 0.01 && bad == 0 && q->state == RC_DONE && n == LAT + 22050, d);
        w_rec_settle();
    }

    /* ---- on the bar, from the input, with the clock stopped under it */
    {
        int n0, steps;
        fresh(120);
        g_feed = 1;
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        run(0.1);
        REC(1, RS_IN, 0);
        run(0.4);
        w_play(0);
        run(0.1);
        snprintf(d, sizeof d, "state %d after the clock stopped while it waited (5 then 0: dropped and put away); the clip plays place %d", q->state, P.t[AT].clip[0].au);
        ok("the clock stopped before its bar came: nothing is recorded", q->state == RC_DONE && q->dead && w_rec_settle() == 1 && q->state == RC_IDLE && P.t[AT].clip[0].au == 0, d);
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        REC(1, RS_IN, 0);
        run(1.0);
        n0 = q->n;
        w_play(0);
        run(0.1);
        steps = P.t[AT].clip[0].len;
        snprintf(d, sizeof d, "%d frames when the clock stopped; the clip is %d steps (a second is eight) and plays [0, %.4f] of the sound; state %d", n0, steps, P.t[AT].clip[0].ae, q->state);
        ok("the clock stopped under a recording: it ends there, at the nearest whole step", n0 > 44100 && n0 < 44200 && steps == 8 && fabs((double)P.t[AT].clip[0].ae * q->sound_n - 44100) < 1 && q->state == RC_DONE && P.t[AT].clip[0].au == 1 && !Q.playing, d);
        w_rec_settle();
    }

    /* ---- its limits: sixteen bars, a minute */
    {
        int n;
        fresh(300);                                     /* a bar is 0.8 seconds */
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        REC(1, RS_MIX, 0);
        run(14.5);
        n = q->sound_n;
        snprintf(d, sizeof d, "%d frames (sixteen bars at 300 are 564480), %d steps, state %d; the clip plays", n, P.t[AT].clip[0].len, q->state);
        ok("after sixteen bars it ends by itself, which is as long as a clip is", q->state == RC_DONE && abs(n - 564480) < 33 && P.t[AT].clip[0].len == 256 && Q.tr[AT].clip == 0, d);
        w_rec_settle();
        fresh(40);                                      /* a bar is six seconds */
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        REC(1, RS_MIX, 0);
        run(61);
        n = q->sound_n;
        snprintf(d, sizeof d, "%d frames (a minute is 2646000), %d steps, the clip plays [0, %.4f] of it; state %d", n, P.t[AT].clip[0].len, P.t[AT].clip[0].ae, q->state);
        ok("after a minute its memory is full and it ends there", q->state == RC_DONE && n > 2646000 - 200 && n <= 2646000 && P.t[AT].clip[0].len >= 158 && P.t[AT].clip[0].len <= 160, d);
        w_rec_settle();
    }

    /* ---- refusals, dropping, and a project replaced under it */
    {
        char w1[64], w2[64], w3[64], w4[64], w5[64], w6[64];
        int r1, r2, r3, r4, r5, r6, c;
        fresh(120);
        r1 = C(FC_AUDIO_REC, SY, 0, 1, RS_IN, 0, 0), snprintf(w1, sizeof w1, "%s", g_why);
        r2 = REC(0, 0, 0), snprintf(w2, sizeof w2, "%s", g_why);
        r3 = REC(4, 0, 0), snprintf(w3, sizeof w3, "%s", g_why);
        r4 = REC(3, 0, 0), snprintf(w4, sizeof w4, "%s", g_why);
        r5 = REC(1, RS_LAST + 1, 0), snprintf(w5, sizeof w5, "%s", g_why);
        for (c = 0; c < 16; c++)
            C(FC_AUDIO_CLIP, AT, c, 0, c, 0, 0);
        r6 = REC(1, RS_IN, 0), snprintf(w6, sizeof w6, "%s", g_why);
        snprintf(d, sizeof d, "%s / %s / %s / %s / %s / %s", w1, w2, w3, w4, w5, w6);
        ok("what cannot be done is refused in words", r1 == -1000 && r2 == -1000 && r3 == -1000 && r4 == -1000 && r5 == -1000 && r6 == -1000 && q->state == RC_IDLE, d);
        C(FC_AUDIO_CLIP, AT, 3, 0, -1, 0, 0);
        r1 = C(FC_AUDIO_REC, AT, 5, 1, RS_IN, 0, 0);
        run(0.3);
        r2 = REC(2, 0, 0);
        snprintf(d, sizeof d, "it took place %d, the one no clip played; dropped: state %d, clip 6 still plays place %d; put away %d, state %d", r1 + 1, q->state, P.t[AT].clip[5].au, w_rec_settle(), q->state);
        ok("a recording takes a place no clip plays, and dropped it leaves its clip as it was", r1 == 3 && r2 != -1000 && P.t[AT].clip[5].au == 6 && q->state == RC_IDLE, d);
        C(FC_AUDIO_CLIP, AT, 3, 0, -1, 0, 0);
        REC(1, RS_MIX, 0);
        run(0.3);
        w_new();
        run(0.1);
        r1 = q->state, r2 = q->dead, r3 = w_rec_settle();
        run(0.2);
        snprintf(d, sizeof d, "state %d, dropped %d, put away %d, then state %d", r1, r2, r3, q->state);
        ok("a new project under a recording drops it", r1 == RC_DONE && r2 == 1 && r3 == 1 && q->state == RC_IDLE, d);
        fresh(120);
        REC(1, RS_MIX, 0);
        run(0.3);
        REC(0, 0, 0);
        w_new();                                        /* landed, lent to the sampler, and the project goes */
        r3 = w_rec_settle();
        run(0.2);
        snprintf(d, sizeof d, "put away %d, state %d", r3, q->state);
        ok("and a new project over one that has just landed lets its memory go once", r3 == 1 && q->state == RC_IDLE, d);
    }

    /* ---- what comes into the track: its Audio From, and what other tracks send it (docs/M0-AUDIT.md 126) */
    {
        double num = 0, den = 0, num2 = 0, den2 = 0, off = 0, in = 0;
        float pk = 0, pk3 = 0;
        int i, n, n2, n3, r1, r2;
        fresh(120);
        g_feed = 1;
        REC(1, RS_TRACK, 0);
        run(0.25);
        n = q->n;
        for (i = 2000; i < n; i++) {
            const double want = ((double)in_l(i) + in_r(i)) * 0.5;
            num += (double)q->buf[i] * want, den += want * want;
        }
        REC(2, 0, 0), run(0.05), w_rec_settle();
        snprintf(d, sizeof d, "%d frames, %.4f of the input", n, den > 0 ? num / den : 0);
        ok("an audio track records its Audio From: the sound from outside, unless told otherwise", n > 8000 && den > 0 && fabs(num / den - 1) < 0.01, d);
        C(FC_ROUTE, -1, -1, 4 * SY + PT_AU_OUT, 4 * AT + PT_AU_IN, 1, 0);       /* the synth is sent to the audio track, and a note held on it */
        C(FC_PAD, SY, -1, 60, 100, 0, 0);
        run(0.3);
        g_frame = 0;
        r1 = REC(1, RS_TRACK, 0);
        run(0.25);
        n2 = q->n;
        for (i = 2000; i < n2; i++) {
            const double want = ((double)in_l(i) + in_r(i)) * 0.5;
            num2 += (double)q->buf[i] * want, den2 += want * want;
            pk = fabsf(q->buf[i]) > pk ? fabsf(q->buf[i]) : pk;
        }
        REC(2, 0, 0), run(0.05), w_rec_settle();
        snprintf(d, sizeof d, "asked %d: %d frames, loudest %.4f, %.4f of the input in it", r1, n2, (double)pk, den2 > 0 ? num2 / den2 : 0);
        ok("a track sent into it (Audio To) is what it records then, without the outside sound it does not hear", r1 != -1000 && pk > 0.01f && den2 > 0 && fabs(num2 / den2) < 0.05, d);
        C(FC_ROUTE, -1, -1, 4 * SY + PT_AU_OUT, PT_MASTER, 1, 0);
        r1 = C(FC_AUDIO_FROM, AT, -1, AF_TRACK + SY, MON_OFF, 0, 0);
        run(0.2), nout = 0, run(0.2);
        for (i = 0; i < nout; i++) off += (double)PRE[i] * PRE[i];
        r2 = REC(1, RS_TRACK, 0);
        run(0.25);
        n3 = r2 == -1000 ? 0 : q->n;
        for (i = 2000; i < n3; i++) pk3 = fabsf(q->buf[i]) > pk3 ? fabsf(q->buf[i]) : pk3;
        REC(2, 0, 0), run(0.05), w_rec_settle();
        C(FC_AUDIO_FROM, AT, -1, -1, MON_IN, 0, 0);
        run(0.2), nout = 0, run(0.2);
        for (i = 0; i < nout; i++) in += (double)PRE[i] * PRE[i];
        snprintf(d, sizeof d, "asked %d: recorded loudest %.4f; the mix with its monitor off %.5f, on IN %.5f", r1, (double)pk3, off / (nout + 1), in / (nout + 1));
        ok("Audio From another track records that track, which plays on where it did; heard through this one too only when its monitor says", r1 != -1000 && pk3 > 0.01f && in > off * 1.5, d);
        r1 = C(FC_AUDIO_FROM, AT, -1, AF_TRACK + AT, -1, 0, 0);
        r2 = C(FC_ROUTE, -1, -1, 4 * AT + PT_AU_OUT, 4 * SY + PT_AU_IN, 1, 0);
        snprintf(d, sizeof d, "itself: %d; sent to the track it takes its input from: %d (%s)", r1, r2, g_why);
        ok("a track cannot take its own sound, nor be sent to the one it takes its input from", r1 == -1000 && r2 == -1000, d);
        {   /* ---- no input of its own; and a recording made straight from a track (docs/M0-AUDIT.md 127) */
            float pk4 = 0, pk5 = 0;
            double num5 = 0, den5 = 0;
            int n4, n5;
            r1 = C(FC_AUDIO_FROM, AT, -1, AF_NONE, MON_IN, 0, 0);
            g_frame = 0;
            REC(1, RS_TRACK, 0);
            run(0.25);
            n4 = q->n;
            for (i = 2000; i < n4; i++) pk4 = fabsf(q->buf[i]) > pk4 ? fabsf(q->buf[i]) : pk4;
            REC(2, 0, 0), run(0.05), w_rec_settle();
            snprintf(d, sizeof d, "asked %d: %d frames, loudest %.6f, with the outside sound running and a synth playing", r1, n4, (double)pk4);
            ok("with NO INPUT and nothing sent in, a track records silence", r1 != -1000 && n4 > 8000 && pk4 < 1e-6f && P.t[AT].afrom == AF_NONE, d);
            g_frame = 0;
            r2 = REC(1, RS_OF(SY), 0);
            run(0.25);
            n5 = r2 == -1000 ? 0 : q->n;
            for (i = 2000; i < n5; i++) {
                const double want = ((double)in_l(i) + in_r(i)) * 0.5;
                num5 += (double)q->buf[i] * want, den5 += want * want;
                pk5 = fabsf(q->buf[i]) > pk5 ? fabsf(q->buf[i]) : pk5;
            }
            REC(2, 0, 0), run(0.05), w_rec_settle();
            r1 = REC(1, RS_OF(AT) + 20, 0);
            snprintf(d, sizeof d, "asked %d: %d frames, loudest %.4f, %.4f of the input in it; a source there is none of: %d", r2, n5, (double)pk5, den5 > 0 ? num5 / den5 : 0, r1);
            ok("a recording can be made from one track as it leaves its fader, whatever the track's own input is", r2 != -1000 && pk5 > 0.01f && den5 > 0 && fabs(num5 / den5) < 0.05 && r1 == -1000, d);
        }
        C(FC_PAD, SY, -1, 60, 0, 0, 0);
    }

    /* ---- what beginning one costs the thread that asks */
    {
        const fd_cmd k = { FC_AUDIO_REC, 0, 0, AT, 0, -1, -1, 1, RS_IN, 0, 0 };
        fd_prep p;
        struct timespec a, b;
        double ms;
        clock_gettime(CLOCK_MONOTONIC, &a);
        fd_cmd_prepare(&k, 0, 0, &p);
        clock_gettime(CLOCK_MONOTONIC, &b);
        ms = (double)(b.tv_sec - a.tv_sec) * 1000.0 + (double)(b.tv_nsec - a.tv_nsec) / 1e6;
        fd_cmd_finish(&p);
        snprintf(d, sizeof d, "%.2f ms here to take a minute of silent memory (%.1f MB), on the thread that asks", ms, (double)(FD_SR * 60 * 4) / 1048576.0);
        ok("the memory for a recording is taken before it begins, not while it records", p.frames == FD_SR * 60, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
