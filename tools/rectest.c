/* SPDX-License-Identifier: MPL-2.0 */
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
static double unceil(double y)  /* the ceiling is y = 1.5 a - 0.5 a^3 for a within one: found again by Newton's way */
{
    double a = y;
    int i;
    for (i = 0; i < 40; i++)
        a -= (1.5 * a - 0.5 * a * a * a - y) / (1.5 - 1.5 * a * a + 1e-12);
    return a;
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
        for (k = 0; k < 128 && nout < NOUT; k++)
            PRE[nout++] = (float)((unceil(o[k]) + unceil(o[128 + k])) * 0.5 / g_mg);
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
        for (i = 0; i < n && began + i < landed; i++) {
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
            for (i = 0; i < n && same; i++)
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
        r5 = REC(1, 9, 0), snprintf(w5, sizeof w5, "%s", g_why);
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
