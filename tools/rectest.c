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

/* ---- pads recorded by hand (docs/M0-AUDIT.md 812): what the sequencer strikes on that track, in sixteenths from g_org; the hand's own hits are not among them */
static char g_hits[500];
static int64_t g_org;
static void tap(int t, int p, int v, int64_t k)
{
    (void)v;
    if (t == SY && strlen(g_hits) < sizeof g_hits - 24)
        snprintf(g_hits + strlen(g_hits), 24, " %d@%.2f", p, (double)(k - g_org) / FD_STEP);
}
/* track 2, a synth or a kit, a clip of a bar with pitch 38 on step 5, Record on: Play, and pitch 36 hit `before` seconds before bar 2 and held for `held` (two: 40 with it) */
static void hand_hit(int kit, int arr, double before, double held, int two)
{
    fresh(120);
    C(FC_TRACK_TYPE, SY, -1, kit ? TY_KIT : TY_SYNTH, kit ? 0 : 1, 0, 0), P.t[SY].na = 0;
    m_clip_init(&P.t[SY].clip[0]), P.t[SY].clip[0].used = 1, C(FC_NOTE_PUT, SY, 0, 4, 38, 110, 24);
    P.trk = SY;
    if (arr)
        C(FC_ARR_LAY, SY, -1, 0, 16, 0, 0), C(FC_ARR_LOOP, -1, -1, 0, 1, 0, 0), C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0);
    else
        C(FC_LAUNCH, SY, 0, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    run(0.5), g_org = Q.tick, g_hits[0] = 0, q_tap = tap;
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    run(2.0 - before);
    C(FC_PAD, SY, -1, 36, 110, 0, 0);
    if (two)
        C(FC_PAD, SY, -1, 40, 110, 0, 0);
    run(held);
    C(FC_PAD, SY, -1, 36, 0, 0, 0);
    if (two)
        C(FC_PAD, SY, -1, 40, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    run(3.0 - (2.0 - before) - held);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0), q_tap = 0;
}
/* the strikes of the second round, bar 2's line to its end: 36 (and 40) only where the round after comes round */
static int struck_near(const char *s, int p, double at)
{
    const char *q;
    char w[12];
    int n = 0;
    snprintf(w, sizeof w, " %d@", p);
    for (q = strstr(s, w); q; q = strstr(q + 1, w))
        n += fabs(atof(q + strlen(w)) - at) < 1;
    return n;
}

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

    /* ---- onto the timeline (docs/M0-AUDIT.md 593) */
    {
        fd_tline *const tl = &P.t[AT].tl;
        fd_clip *const cls = P.t[AT].clip;
#define TL(a, src, lat) C(FC_AUDIO_REC, AT, -1, a, src, lat, 0)
#define UNTIL(cond, secs) do { long e_ = nout + (long)((secs) * 44100); while (!(cond) && nout < e_) run(128.0 / 44100); } while (0)
#define SEEK(p) C(FC_ARR_SEEK, -1, -1, p, 0, 1, 0)
        long began, i, bad;
        int it, n, a, b, e;
        const float *pcm;
        fresh(120);                                     /* while it plays: from the timeline's next bar to its next bar */
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        run(0.7);
        a = TL(1, RS_MIX, 0);
        snprintf(d, sizeof d, "place %d, state %d, to begin at sixteenth %d", a, q->state, q->at);
        ok("onto the timeline: asked for while the clock runs it waits for the timeline's next bar, and says which", a == 0 && q->state == RC_WAIT && q->at == 16 && q->c == -1, d);
        UNTIL(q->state != RC_WAIT, 4);
        began = nout - q->n;
        run(2.5);
        TL(0, 0, 0);
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE, 4);
        n = q->sound_n, it = m_arr_at(tl, 20), pcm = snd(0);
        for (i = 0, bad = 0; i < n && began + i < nout - FD_OUT_LATE; i++)
            bad += fabs((double)pcm[i] - (double)PRE[began + i]) > 2e-5;
        snprintf(d, sizeof d, "%d item(s); at %d for %d, clip %d of %d steps; began at frame %ld, %d frames long, %ld differ", tl->na, it >= 0 ? (int)tl->arr[it].at : -1, it >= 0 ? tl->arr[it].len : 0,
                 it >= 0 ? tl->arr[it].clip : -1, it >= 0 ? cls[tl->arr[it].clip].len : 0, began, n, bad);
        ok("ended, it ends at the next bar: two bars, an item of the timeline's own where it was recorded, frame for frame", tl->na == 1 && tl->arr[0].at == 16 && tl->arr[0].len == 32 && tl->arr[0].clip >= FD_NC && cls[tl->arr[0].clip].len == 32
               && cls[tl->arr[0].clip].au == 1 && bad == 0 && n > 176400 - 64 && n < 176400 + 64 && began > 88200 - 33 && began <= 88200 && !P.t[AT].clip[0].au, d);
        run(0.2);
        ok("the playhead past it, nothing of it is heard", Q.tr[AT].clip < 0 && Q.tr[AT].queued < 0 && Q.playing, "");
        w_rec_settle();
        {
            const double el = P.t[AT].tl.arr[0].len;
            float pk = 0;
            SEEK(16);
            run(0.5);
            for (i = nout - 10000; i < nout; i++)
                pk = fabsf(PRE[i]) > pk ? fabsf(PRE[i]) : pk;
            ok("played from there it is heard", Q.tr[AT].clip == tl->arr[0].clip && d_loop_pos(AT) > 0.05f && pk > 0.001f && el == 32, "");
        }
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok("one undo takes it off the timeline, one redo lays it again", tl->na == 0 && (C(FC_UNDO, -1, -1, 1, 0, 0, 0), tl->na == 1) && tl->arr[0].at == 16 && cls[tl->arr[0].clip].au == 1, "");

        fresh(120);                                     /* over an item: silent while it is recorded over, replaced, its rest kept */
        C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        {
            static float wave[44100];
            uint8_t *blob = malloc(24 + sizeof wave);
            const fd_cmd put = { FC_PAD_SAMPLE, 0, 0, AT, -1, -1, -1, 15, 0, 0, 0 };
            for (i = 0; i < 44100; i++)
                wave[i] = 0.5f * (float)sin((double)i * 0.05);
            memset(blob, 0, 24), memcpy(blob + 24, wave, sizeof wave);
            fd_cmd_apply(&put, blob, 24 + (int)sizeof wave, 0);
            free(blob);
        }
        C(FC_AUDIO_CLIP, AT, 0, 0, 15, 0, 0), C(FC_CLIP_LEN, AT, 0, 16, 0, 0, 0), C(FC_ARR_LAY, AT, -1, 0, 64, 0, 0);
        a = tl->na;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), SEEK(0), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        run(0.5);
        b = Q.tr[AT].clip;
        TL(1, RS_MIX, 0);
        UNTIL(q->state == RC_ON, 4);
        run(0.3);
        e = Q.tr[AT].clip;
        TL(0, 0, 0);
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE, 4);
        run(0.2);
        snprintf(d, sizeof d, "before it plays clip %d, while recording %d, after %d; items %d: at 0 for %d, at 16 for %d, at 32 for %d", b, e, Q.tr[AT].clip, tl->na, tl->arr[m_arr_at(tl, 0)].len, tl->arr[m_arr_at(tl, 16)].len, tl->arr[m_arr_at(tl, 40)].len);
        ok("recorded over an item: silent meanwhile, its bar replaced, the rest plays on", a == 1 && b == 0 && e < 0 && tl->na == 3 && Q.tr[AT].clip == 0 && m_arr_at(tl, 16) >= 0 && tl->arr[m_arr_at(tl, 16)].at == 16
               && tl->arr[m_arr_at(tl, 16)].len == 16 && tl->arr[m_arr_at(tl, 40)].at == 32 && tl->arr[m_arr_at(tl, 40)].off == 32, d);
        w_rec_settle();

        fresh(120);                                     /* the loop: its end ends it, and it is heard as the loop comes round */
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_ARR_LOOP, -1, -1, 16, 32, 1, 0), SEEK(16), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        run(0.4);
        TL(1, RS_MIX, 0);
        a = q->at;
        UNTIL(q->state == RC_ON, 4);
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE, 6);
        it = m_arr_at(tl, 40), b = tl->na;
        run(2.5);
        snprintf(d, sizeof d, "to begin at %d; %d item at %d for %d; half a bar into the second bar of the loop it plays clip %d, the sixteenth is %d", a, b, it >= 0 ? (int)tl->arr[it].at : -1, it >= 0 ? tl->arr[it].len : 0, Q.tr[AT].clip, Q.apos);
        ok("with the loop on it ends at the loop's end by itself, and is heard as the loop comes round", a == 32 && b == 1 && it >= 0 && tl->arr[it].at == 32 && tl->arr[it].len == 16 && Q.tr[AT].clip == tl->arr[it].clip && Q.apos >= 32, d);
        w_rec_settle();

        fresh(120);                                     /* the clock standing: it starts, at the playhead; Stop ends it at the nearest sixteenth */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), SEEK(6);
        g_feed = 1;
        a = TL(1, RS_LEFT, 0);
        b = Q.playing, e = q->state;
        run(1.0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        run(0.1);
        for (i = 0, bad = 0; i < 40000; i++)
            bad += fabsf(snd(0)[i] - in_l(i)) > 1e-5f;
        snprintf(d, sizeof d, "playing %d, state %d at once; %d item at %d for %d; %ld frames differ from what came in", b, e, tl->na, tl->na ? (int)tl->arr[0].at : -1, tl->na ? tl->arr[0].len : 0, bad);
        ok("with the clock standing it starts it and records from the playhead; Stop ends it there", a == 0 && b && e == RC_ON && tl->na == 1 && tl->arr[0].at == 6 && tl->arr[0].len == 8 && bad == 0, d);
        w_rec_settle();

        fresh(120);                                     /* Play begun part way into a bar: the timeline's bars, not the clock's */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), SEEK(6), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        run(0.3);
        g_feed = 1;
        TL(1, RS_LEFT, 0);
        UNTIL(q->state == RC_ON, 4);
        began = nout - q->n;
        run(0.5);
        SEEK(64);                                       /* the playhead moved under it: laid where it was */
        run(0.1);
        snprintf(d, sizeof d, "began at frame %ld (ten sixteenths are 55125); %d item at %d for %d; the playhead at %d", began, tl->na, tl->na ? (int)tl->arr[0].at : -1, tl->na ? tl->arr[0].len : 0, Q.apos);
        ok("Play begun part way into a bar: it begins on the timeline's bar; the playhead moved ends it there", began > 55125 - 33 && began <= 55125 && tl->na == 1 && tl->arr[0].at == 16 && tl->arr[0].len == 4 && Q.apos >= 64 && Q.apos < 67, d);
        w_rec_settle();

        fresh(240);                                     /* longer than a clip holds, and than a minute: clips one after another, one sound */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), SEEK(0);
        g_feed = 1;
        TL(1, RS_LEFT, 0);
        run(70.0);
        TL(0, 0, 0);
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE, 4);
        for (i = 0, n = 0; i < tl->na; i++)
            n += tl->arr[i].len;
        b = w_rec_settle();
        e = m_arr_at(tl, 600);
        snprintf(d, sizeof d, "%d items, %d sixteenths in all, %.1f seconds of sound; the third plays from %.4f to %.4f of it", tl->na, n, d_sample_secs(AT, 0), e >= 0 ? cls[tl->arr[e].clip].as : -1, e >= 0 ? cls[tl->arr[e].clip].ae : -1);
        ok("seventy seconds are kept whole, in clips of sixteen bars one after another", tl->na == 5 && n == 1120 + 16 - 1120 % 16 - (1120 % 16 ? 0 : 16) && b == 1 && d_sample_secs(AT, 0) > 69.9 && e >= 0 && tl->arr[e].at == 512 && fabs((double)cls[tl->arr[e].clip].as - 512.0 / n) < 1e-3, d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok("one undo takes them all", tl->na == 0, "");

        fresh(120);                                     /* refused, and called off */
        a = C(FC_AUDIO_REC, SY, -1, 1, RS_IN, 0, 0), b = TL(1, RS_IN, 0);
        ok("not onto a synth's timeline", a == -1000 && b == 0, "");
        TL(2, 0, 0), run(0.1), w_rec_settle();
        ok("dropped, nothing is laid and the track plays on", tl->na == 0 && q->state == RC_IDLE && Q.playing, "");
        run(0.3);
        TL(1, RS_IN, 0), a = q->state, TL(0, 0, 0), run(0.1), w_rec_settle();
        ok("ended while it waits, it is called off", a == RC_WAIT && q->state == RC_IDLE && tl->na == 0, "");
        C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
        ok("not while the session is being written into the arrangement", TL(1, RS_IN, 0) == -1000 && q->state == RC_IDLE, g_why);
        C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
    }

    /* ---- a render (docs/M0-AUDIT.md 805): the loop, once, from its start to its end, as it is heard */
    {
        fd_tline *const tl = &P.t[AT].tl;
        fd_clip *const cls = P.t[AT].clip;
#define RN(t, v) C(FC_AUDIO_REC, t, -1, 1, RS_MIX, 0, v)
        long began, i, bad;
        int a, b, e, n, it;
        double loud;
        const float *pcm;
        fresh(120);                                     /* the clock standing: at once, from the loop's start; then it stands where it stood */
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0), run(0.3), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_ARR_LAY, SY, -1, 0, 64, 0, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        C(FC_ARR_LOOP, -1, -1, 16, 32, 1, 0), SEEK(6);
        run(2.0);
        a = RN(AT, 1), b = q->state, e = Q.apos;
        run(128.0 / 44100);
        began = nout - q->n;
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE || q->state == RC_TAIL, 6);
        n = q->sound_n, pcm = snd(0), it = m_arr_at(tl, 20);
        run(0.2);
        for (i = 0, bad = 0, loud = 0; i < n && began + i < nout - FD_OUT_LATE; i++)
            bad += fabs((double)pcm[i] - (double)PRE[began + i]) > 2e-5, loud = fabs((double)pcm[i]) > loud ? fabs((double)pcm[i]) : loud;
        snprintf(d, sizeof d, "place %d, state %d at once at sixteenth %d; %d item at %d for %d, named %s; %d frames (176400), %ld differ, the loudest %.3f; then playing %d at %d", a, b, e, tl->na, it >= 0 ? (int)tl->arr[it].at : -1,
                 it >= 0 ? tl->arr[it].len : 0, it >= 0 ? cls[tl->arr[it].clip].name : "", n, bad, loud, Q.playing, Q.apos);
        ok("a render with the clock standing: at once from the loop's start to its end, frame for frame, one item named by its bars; then the playhead stands where it stood", a == 0 && b == RC_ON && e == 16 && tl->na == 1 && it >= 0
               && tl->arr[it].at == 16 && tl->arr[it].len == 32 && !strcmp(cls[tl->arr[it].clip].name, "BARS 2-3") && n > 176400 - 64 && n < 176400 + 64 && !bad && loud > 0.01 && !Q.playing && Q.apos == 6, d);
        w_rec_settle();
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), a = tl->na, C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        ok(".. one step of undo, and one to have it back", a == 0 && tl->na == 1 && tl->arr[0].at == 16, "");

        /* what the audio track has there already is heard and is in the render; the clock ran: it runs on, round the loop */
        C(FC_TRACK_MUTE, SY, -1, 1, -2, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0), run(0.4);
        a = RN(AT, 1), e = Q.apos;
        run(0.5), b = Q.tr[AT].clip;
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE || q->state == RC_TAIL, 6);
        n = q->sound_n, pcm = snd(a);
        for (i = 0, loud = 0; i < n; i++)
            loud = fabs((double)pcm[i]) > loud ? fabs((double)pcm[i]) : loud;
        run(0.3);
        snprintf(d, sizeof d, "place %d, from sixteenth %d; meanwhile the track plays clip %d; the loudest %.3f; then playing %d at %d", a, e, b, loud, Q.playing, Q.apos);
        ok(".. with the clock running: from the loop's start again, what its own track holds there heard and in it; then the song plays on round the loop", a > 0 && e == 16 && b >= FD_NC && loud > 0.01 && Q.playing && Q.apos >= 16 && Q.apos < 22 && tl->na == 1, d);
        w_rec_settle();
        C(FC_TRACK_MUTE, SY, -1, 0, -2, 0, 0);

        /* called off, by whatever: nothing laid, nothing to undo of it, the playhead where it stood */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        for (bad = 0, d[0] = 0, e = 0; e < 4; e++) {
            const int na = tl->na, clip = tl->arr[0].clip;
            const uint32_t au = cls[clip].au;
            C(FC_ARR_LOOP, -1, -1, 16, 32, 1, 0), SEEK(9);
            RN(AT, 1), run(0.7);
            if (e == 0) C(FC_AUDIO_REC, AT, -1, 2, 0, 0, 0);
            else if (e == 1) C(FC_PLAY, -1, -1, 0, 0, 0, 0);
            else if (e == 2) SEEK(40);
            else C(FC_ARR_LOOP, -1, -1, 16, 16, 1, 0);
            run(0.2), w_rec_settle();
            if (q->state != RC_IDLE || Q.playing || Q.apos != (e == 2 ? 40 : 9) || tl->na != na || tl->arr[0].clip != clip || cls[clip].au != au) {
                bad++;
                snprintf(d, sizeof d, "way %d: state %d, playing %d at %d, %d items", e, q->state, Q.playing, Q.apos, tl->na);
            }
        }
        ok(".. dropped, stopped, the playhead moved, or the loop changed under it: nothing is laid, the song stands, and the playhead is where it stood or was put", !bad, d);

        fresh(120);                                     /* refused whole: no loop, one too long, no track for sound */
        a = RN(AT, 1), n = q->state;
        snprintf(d, sizeof d, "no loop: %d %s", a, g_why);
        C(FC_ARR_LOOP, -1, -1, 0, 16 * 400, 1, 0);
        b = RN(AT, 1);
        snprintf(d + strlen(d), sizeof d - strlen(d), "; 400 bars: %d %s", b, g_why);
        C(FC_ARR_LOOP, -1, -1, 0, 16, 1, 0);
        e = RN(SY, 1);
        snprintf(d + strlen(d), sizeof d - strlen(d), "; a synth's track: %d %s", e, g_why);
        ok(".. refused with no loop, with one longer than a recording can hold, on a synth's track: nothing begun", a == -1000 && b == -1000 && e == -1000 && n == RC_IDLE && q->state == RC_IDLE && !Q.playing, d);

        fresh(300);                                     /* a clip for every sixteen bars of it: no room for all of them, refused before it plays */
        for (i = 0; i < 62; i++)
            C(FC_ARR_LAY, AT, -1, 1000 + 16 * (int)i, 16, 0, 0);
        C(FC_ARR_LOOP, -1, -1, 0, 16 * 17, 1, 0), n = tl->na;
        a = RN(AT, 1), it = !strcmp(g_why, "No room on the timeline: a track has 64 items") && q->state == RC_IDLE && !Q.playing;
        C(FC_ARR_DEL, AT, -1, 1000 / 16 + 1, 0, 0, 0);
        snprintf(d, sizeof d, "%d items; %d %s", n, a, g_why);
        ok(".. and with room for one of its clips but not for the two it needs", n == 62 && a == -1000 && it, d);

        /* bars cut before, the loop set anew since, the cut undone by a page while it renders: the playhead does not leave the loop, so it comes to its end */
        fresh(240);
        C(FC_LAUNCH, SY, 0, 0, 0, 0, 0), run(0.1), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_ARR_LAY, SY, -1, 0, 128, 0, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        C(FC_ARR_BARS, -1, -1, 1, 0, 64, 0), C(FC_ARR_LOOP, -1, -1, 16, 32, 1, 0);
        RN(AT, 1), run(0.5);
        e = Q.apos;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), b = Q.apos;     /* (the loop's step, or the cut itself: whichever is the newest) */
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        UNTIL(q->state == RC_DONE || q->state == RC_IDLE || q->state == RC_TAIL, 4);
        run(0.2);
        snprintf(d, sizeof d, "at %d, undone %d; state %d, playing %d; %d items", e, b, q->state, Q.playing, tl->na);
        ok(".. a cut undone under it does not carry the playhead out of the loop: it ends", e >= 16 && e < 48 && b >= 16 && b < 48 && !Q.playing && q->state != RC_ON, d);
        w_rec_settle();
    }

    /* ---- a pad hit a little before the step it is written on (812): it sounds under the hand, so the step does not strike it again; the next round does */
    {
        static const struct { double before, held; int two, arr; const char *what; } H[6] = {
            { 0.050, 0.030, 0, 0, "812: a pad hit 50 ms before bar 2 and let go before it is not struck again on bar 2's line" },
            { 0.020, 0.010, 0, 0, ".. nor one hit 20 ms before it" },
            { 0.050, 0.100, 0, 0, ".. nor one held over the line" },
            { 0.050, 0.030, 1, 0, ".. nor two hit together" },
            { 0.050, 0.030, 0, 1, ".. nor where the arrangement's loop comes round there" },
            { 0.050, 0.100, 0, 1, ".. nor held over the loop's line" },
        };
        int i, kit;
        for (i = 0; i < 6; i++) {
            int good = 1;
            for (kit = 0, d[0] = 0; kit < 2; kit++) {
                hand_hit(kit, H[i].arr, H[i].before, H[i].held, H[i].two);
                good &= !struck_near(g_hits, 36, 16) && !struck_near(g_hits, 40, 16) && struck_near(g_hits, 38, 20) == 1;
                snprintf(d + strlen(d), sizeof d - strlen(d), "%s:%s", kit ? "; kit" : "synth", g_hits);
                C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0), g_org = Q.tick, g_hits[0] = 0, q_tap = tap, run(3), q_tap = 0;     /* (written: played again it comes round) */
                good &= struck_near(g_hits, 36, 16) == 1 && struck_near(g_hits, 40, 16) == H[i].two;
                snprintf(d + strlen(d), sizeof d - strlen(d), ", played back%s", g_hits);
            }
            ok(H[i].what, good, d);
        }
    }

    /* ---- a value turned with Record on over an audio track: just turned. An audio clip has no steps to lock (812) */
    {
        static uint8_t b[24 + 4 * 44100];
        float *f = (float *)(void *)(b + 24), held;
        const fd_clip *c = &P.t[AT].clip[0];
        const fd_cmd put = { FC_PAD_SAMPLE, 0, 0, AT, 0, -1, -1, 0, 0, 0, 0 }, turn = { FC_PARAM_SET, 0, 0, AT, -1, DV_MIX, -1, MX_LEVEL, -1, 0, 0.1f };
        fd_reply r;
        int i, had, answer;
        fresh(120);
        memset(b, 0, sizeof b), memcpy(b, "SINE", 4);
        for (i = 0; i < 44100; i++)
            f[i] = 0.4f * sinf((float)i * 0.0627f);
        had = fd_cmd_apply(&put, b, sizeof b, &r);
        C(FC_AUDIO_CLIP, AT, 0, 0, 0, 0, 0), C(FC_LAUNCH, AT, 0, 1, 0, 0, 0), run(2), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        answer = fd_cmd_apply(&turn, 0, 0, &r) ? r.result : -1000, run(0.8), held = P.t[AT].level;
        C(FC_LOCK_REC_END, AT, -1, 0, 0, 0, 0), C(FC_RECORD, -1, -1, 0, 0, 0, 0), run(0.8);
        snprintf(d, sizeof d, "its clip plays %d; the answer %d (2: a lock was recorded); locks %d; LEVEL %.2f while held, %.2f after", Q.tr[AT].clip, answer, c->nl, (double)held, (double)P.t[AT].level);
        ok("812: a value turned with Record on over an audio track is just turned: no lock, and it stays where it was put", had && Q.tr[AT].clip == 0 && answer == 0 && c->nl == 0 && fabsf(held - 0.1f) < 0.001f && fabsf(P.t[AT].level - 0.1f) < 0.001f, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
