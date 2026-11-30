/* SPDX-License-Identifier: MPL-2.0 */
/* Checks of the sequencers and their host (docs/M0-AUDIT.md, M2c): the spec's tests 2, 5 and 6 and the step tools.
 * No sound card: every check plays into memory and looks at which notes started, and when. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"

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
static int set(int t, int c, int dv, int id, float v)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, id, -1, 0, v };
    return fd_cmd_apply(&k, 0, 0, 0);
}

/* every note that starts, as the host delivers it */
#define NON 400000
static struct { int64_t tick; uint8_t t, pitch; } ON[NON];
static int non;
static long cnt[FD_NT][128];
static void tap(int t, int pitch, int vel, int64_t tick)
{
    (void)vel;
    cnt[t][pitch & 127]++;
    if (non < NON)
        ON[non].tick = tick, ON[non].t = (uint8_t)t, ON[non].pitch = (uint8_t)pitch, non++;
}
static void fresh(void)
{
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.3f);
    memset(cnt, 0, sizeof cnt);
    non = 0;
    q_tap = tap;
}
static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}
/* plays for that many seconds; returns the longest a block took to make, in microseconds */
static double play(double seconds, uint32_t *hash)
{
    const long blocks = (long)(seconds * FD_SR / 128);
    double worst = 0;
    long i;
    int k;
    for (i = 0; i < blocks; i++) {
        const double t0 = now_us();
        const float *o = w_render(128);
        const double dt = now_us() - t0;
        if (dt > worst)
            worst = dt;
        for (k = 0; hash && k < 256; k++) {
            uint32_t bits;
            memcpy(&bits, &o[k], 4);
            *hash = (*hash ^ bits) * 16777619u;
        }
    }
    return worst;
}
/* a note put in while nothing plays is sounded once, to be heard: let those ring out and forget them */
static void settle(void)
{
    play(0.5, 0);
    memset(cnt, 0, sizeof cnt);
    non = 0;
}
static long total(int t)
{
    long n = 0;
    int p;
    for (p = 0; p < 128; p++)
        n += cnt[t][p];
    return n;
}
/* track t's clips as the project file holds them */
static char *clips_of(int t)
{
    size_t n;
    char *s = st_to_text(&P, &n), *a = s, *out;
    int i;
    for (i = 0; i <= t && a; i++)
        a = strstr(a + 1, "\"clips\":[");
    out = a ? strdup(a) : strdup("");
    if ((a = strstr(out, "\n{\"type\":")))             /* the next track begins: cut there */
        *a = 0;
    free(s);
    return out;
}

/* ------------------------------------------------------------------ spec test 2: swap the sequencer, clips intact */
static void test_swap(void)
{
    static const int STEPS[4] = { 0, 4, 8, 12 }, BALLS[3] = { 60, 64, 67 };
    char *a, *b, *c, why[160];
    long step_notes, tum_notes, stray = 0, back;
    uint32_t id0;
    int i;
    fresh();
    for (i = 0; i < 4; i++)
        C(FC_NOTE_TOGGLE, 1, 0, STEPS[i], 40, 0, 0);
    for (i = 0; i < 3; i++)
        C(FC_TUMBLE, 1, 0, 0, BALLS[i], 0, 0);          /* what TUMBLE will play of the same clip */
    a = clips_of(1);
    id0 = P.t[1].id_seq;
    settle();
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(8, 0);
    step_notes = cnt[1][40];
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    memset(cnt, 0, sizeof cnt);
    play(20, 0);
    tum_notes = total(1);
    for (i = 0; i < 128; i++)
        if (i != 60 && i != 64 && i != 67)
            stray += cnt[1][i];
    b = clips_of(1);
    C(FC_SEQ_TYPE, 1, -1, SQ_STEP, 0, 0, 0);
    memset(cnt, 0, sizeof cnt);
    play(8, 0);
    back = cnt[1][40];
    c = clips_of(1);
    snprintf(why, sizeof why, "STEP played %ld notes in 8 s, TUMBLE %ld in 20 s (%ld not its own), STEP again %ld", step_notes, tum_notes, stray, back);
    ok("STEP to TUMBLE and back: each plays its own notes of the clip", step_notes == 16 && tum_notes > 10 && stray == 0 && back == 16 && total(1) == back, why);
    ok("and the clips are as they were, to the byte", strlen(a) > 40 && !strcmp(a, b) && !strcmp(a, c), "");
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    ok("undoing both swaps brings the first sequencer back, the same device", P.t[1].seq == SQ_STEP && P.t[1].id_seq == id0, "");
    free(a), free(b), free(c);
}

/* ------------------------------------------------------------------ spec test 5: lanes of 16, 7 and 13 for ten minutes */
static void test_lanes(void)
{
    static const struct { int lane, len, speed, nh, hit[4]; } LANE[3] = {
        { 0, 16, 5, 4, { 0, 4, 8, 12 } },               /* the kick: sixteen steps at the clip's rate */
        { 2, 7, 7, 4, { 0, 2, 3, 5 } },                 /* the hat: seven steps, twice as fast */
        { 1, 13, 3, 2, { 4, 10 } } };                   /* the snare: thirteen steps, half as fast */
    char why[200];
    int64_t t0, t1;
    long want[3], got[3], wrong = 0;
    int i, k, n;
    fresh();
    for (i = 0; i < 3; i++) {
        C(FC_LANE_SET, 0, 0, LANE[i].lane, 0, LANE[i].len, 0);
        C(FC_LANE_SET, 0, 0, LANE[i].lane, 1, LANE[i].speed, 0);
        for (k = 0; k < LANE[i].nh; k++)
            C(FC_NOTE_TOGGLE, 0, 0, LANE[i].hit[k], 36 + LANE[i].lane, 0, 0);
    }
    settle();
    C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    t0 = Q.tick;
    play(600, 0);
    t1 = Q.tick;
    for (i = 0; i < 3; i++) {
        const int dur = FD_SPEED_TICKS[LANE[i].speed];
        int64_t s;
        want[i] = 0, got[i] = cnt[0][36 + LANE[i].lane];
        for (s = 0; t0 + s * dur < t1; s++)             /* every time the lane came to one of its hits */
            for (k = 0; k < LANE[i].nh; k++)
                want[i] += s % LANE[i].len == LANE[i].hit[k];
        for (n = 0; n < non; n++)                       /* and each note it started fell exactly on such a step */
            if (ON[n].t == 0 && ON[n].pitch == 36 + LANE[i].lane) {
                const int64_t off = ON[n].tick - t0;
                int hit = 0;
                for (k = 0; k < LANE[i].nh; k++)
                    hit |= (off / dur) % LANE[i].len == LANE[i].hit[k];
                wrong += off % dur != 0 || !hit;
            }
    }
    snprintf(why, sizeof why, "kick %ld of %ld, hat %ld of %ld, snare %ld of %ld; %ld off their step; %d notes; %u dropped", got[0], want[0],
             got[1], want[1], got[2], want[2], wrong, non, (unsigned)Q.dropped);
    ok("lanes of 16, 7 at double rate and 13 at half rate keep their places for ten minutes", got[0] == want[0] && got[1] == want[1] && got[2] == want[2]
       && want[0] > 1000 && !wrong && non < NON && !Q.dropped, why);
}

/* ------------------------------------------------------------------ spec test 6: a storm of jumps and ratchets */
static void test_storm(void)
{
    char why[200];
    double worst;
    unsigned seed = 99;
    int t, s, k, voices;
    fresh();
    C(FC_TEMPO, -1, -1, 0, 0, 0, 300);
    for (t = 0; t < FD_NT; t++) {
        set(t, 0, DV_SEQ, CL_SPEED, 7);                 /* twice the usual rate */
        for (s = 0; s < 16; s++) {
            for (k = 0; k < 8; k++)                     /* eight notes a step */
                C(FC_NOTE_TOGGLE, t, 0, s, (P.t[t].type == TY_KIT ? 36 : 48) + k * (P.t[t].type == TY_KIT ? 1 : 2), 0, 0);
            seed = seed * 1664525u + 1013904223u;
            C(FC_TRIG_SET, t, 0, s, 2, 8, 0);           /* each eight times over */
            C(FC_TRIG_SET, t, 0, s, 3, 1 + (int)((seed >> 8) % (FN_N - 1)), 0);     /* and a function on every step, by chance */
            C(FC_TRIG_SET, t, 0, s, 4, (int)((seed >> 16) % 65) - 32, 0);
        }
        C(FC_LAUNCH, t, 0, 0, 0, 0, 0);
    }
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    worst = play(60, 0);
    voices = d_voices();
    snprintf(why, sizeof why, "the most one track started in a block: %d (cap %d); %u dropped, %d started; longest block %.0f us on this machine; %d voices",
             Q.peak_ev, FD_EVCAP, (unsigned)Q.dropped, non, worst, voices);
    ok("jumps on every step and eightfold ratchets stay under the cap and never stall a block", Q.peak_ev <= FD_EVCAP && Q.dropped > 0 && non > 10000
       && worst < 128.0 * 1e6 / FD_SR && voices <= 200, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(10, 0);
    snprintf(why, sizeof why, "%d voices ten seconds after stop", d_voices());
    ok("and stopped, it falls silent", d_voices() == 0, why);
}

/* ------------------------------------------------------------------ spec test 6: nothing left sounding */
static void held_chord(void)                            /* track 7 holding a long chord in its first clip, playing */
{
    int k;
    fresh();
    C(FC_ENGINE, 6, -1, EN_SUB, 2, 0, 0);
    for (k = 0; k < 4; k++) {
        C(FC_NOTE_TOGGLE, 6, 0, 0, 48 + k * 4, 0, 0);
        C(FC_NOTE_SET, 6, 0, 0, 48 + k * 4, -1, 16);        /* the whole bar long */
    }
    settle();
    C(FC_LAUNCH, 6, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(1.0, 0);
}
static void test_silence(void)
{
    static const char *const WHAT[5] = { "stopped", "muted", "out-soloed by another track", "its sequencer swapped", "its instrument switched off" };
    char name[120], why[120];
    int i;
    for (i = 0; i < 5; i++) {
        long before, after;
        int v0, v1;
        held_chord();
        v0 = d_voices();
        switch (i) {
        case 0: C(FC_PLAY, -1, -1, 0, 0, 0, 0); break;
        case 1: C(FC_TRACK_MUTE, 6, -1, 1, 0, 0, 0); break;
        case 2: C(FC_TRACK_SOLO, 2, -1, 1, 0, 0, 0); break;
        case 3: C(FC_SEQ_TYPE, 6, -1, SQ_TUMBLE, 0, 0, 0); break;      /* a polygon with nothing in it */
        default: C(FC_DEVICE_POWER, 6, -1, 1, 0, 0, 0); break;
        }
        before = total(6);
        play(6.0, 0);                                   /* three more bars: the clip would have played its chord three more times */
        after = total(6), v1 = d_voices();
        snprintf(name, sizeof name, "a track %s leaves no voice sounding and starts none", WHAT[i]);
        snprintf(why, sizeof why, "%d voices before, %d after; %ld notes started since", v0, v1, after - before);
        ok(name, v0 >= 4 && v1 == 0 && after == before, why);
    }
    held_chord();
    C(FC_TRACK_MUTE, 6, -1, 1, 0, 0, 0);
    play(2.0, 0);
    C(FC_TRACK_MUTE, 6, -1, 0, 0, 0, 0);
    {
        const long before = total(6);
        play(2.5, 0);
        snprintf(why, sizeof why, "%ld notes after it was heard again", total(6) - before);
        ok("a track that is heard again plays from its clip's next notes", total(6) - before >= 4, why);
    }
}

/* ------------------------------------------------------------------ TUMBLE plays the same twice */
static uint32_t tumble_run(int seed, long *notes)
{
    static const int BALLS[5] = { 48, 55, 60, 63, 67 };
    uint32_t h = 2166136261u;
    int i;
    fresh();
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    for (i = 0; i < 5; i++)
        C(FC_TUMBLE, 1, 0, 0, BALLS[i], 0, 0);
    C(FC_TUMBLE, 1, 0, 3, 0, seed, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(30, &h);
    for (i = 0; i < non; i++)
        h = (h ^ (uint32_t)ON[i].tick ^ ((uint32_t)ON[i].pitch << 24)) * 16777619u;
    *notes = non;
    return h;
}
static void test_tumble(void)
{
    char why[160];
    long n1, n2, n3;
    const uint32_t a = tumble_run(7, &n1), b = tumble_run(7, &n2), c = tumble_run(8, &n3);
    snprintf(why, sizeof why, "%ld notes and %ld notes, sound and times %08x and %08x; another seed: %ld notes, %08x", n1, n2, (unsigned)a, (unsigned)b, n3, (unsigned)c);
    ok("TUMBLE with the same seed plays the same notes and the same sound twice", a == b && n1 == n2 && n1 > 20 && c != a, why);
    {                                                   /* its shape is its own four values, set by its device's id and saved */
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, -1, -1, TB_SIDES, -1, (int32_t)P.t[1].id_seq, 3 };
        size_t n;
        char *s;
        const int took = fd_cmd_apply(&k, 0, 0, 0);
        s = st_to_text(&P, &n);
        ok("its shape is set through its device and saved with the project", took && P.t[1].seqp[TB_SIDES] == 3 && strstr(s, "\"type\":3,") && strstr(s, "\"tum\":[8,48,55,60,63,67]"), "");
        free(s);
    }
}

/* ------------------------------------------------------------------ the step tools */
static void steps_of(int t, int c, int pitch, char *out)       /* which of the first sixteen steps hold that pitch: "x..x" */
{
    const fd_clip *q = &P.t[t].clip[c];
    int i;
    memset(out, '.', 16), out[16] = 0;
    for (i = 0; i < q->nn; i++)
        if (q->n[i].step < 16 && (pitch < 0 || q->n[i].pitch == pitch))
            out[q->n[i].step] = 'x';
}
static void test_tools(void)
{
    char a[20], b[20], why[200], *t0, *t1;
    int ok1, ok2, n0;
    fresh();
    C(FC_STEP_TOOL, 1, 0, TL_EUCLID, 50, 5, 0);
    steps_of(1, 0, 50, a);
    C(FC_STEP_TOOL, 1, 0, TL_EUCLID, 50, 4, 0);
    steps_of(1, 0, 50, b);
    snprintf(why, sizeof why, "five: %s  four: %s", a, b);
    ok("euclid spreads its hits evenly over the loop", !strcmp(b, "x...x...x...x...") && !strcmp(a, "x...x..x..x..x.."), why);

    C(FC_NOTE_TOGGLE, 1, 0, 1, 62, 0, 0);               /* another pitch, a trig and a lock, to go round with the steps */
    C(FC_TRIG_SET, 1, 0, 4, 2, 3, 0);
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 0, DV_SOUND, -1, SY_CUT, 4, 0, 0.9f };
        fd_cmd_apply(&k, 0, 0, 0);
    }
    t0 = clips_of(1);
    C(FC_STEP_TOOL, 1, 0, TL_ROTATE, -1, 3, 0);
    steps_of(1, 0, -1, a);
    ok1 = P.t[1].clip[0].t[7].ratch == 3 && P.t[1].clip[0].t[4].ratch == 1 && P.t[1].clip[0].l[0].step == 7;
    C(FC_STEP_TOOL, 1, 0, TL_ROTATE, -1, -3, 0);
    t1 = clips_of(1);
    snprintf(why, sizeof why, "three to the right: %s", a);
    ok("rotate takes the steps round with their trigs and locks, and back again restores the clip", !strcmp(a, "...xx..x...x...x") && ok1 && !strcmp(t0, t1), why);
    free(t1);

    C(FC_STEP_TOOL, 1, 0, TL_REVERSE, -1, 0, 0);
    steps_of(1, 0, -1, a);
    C(FC_STEP_TOOL, 1, 0, TL_REVERSE, -1, 0, 0);
    t1 = clips_of(1);
    snprintf(why, sizeof why, "reversed: %s", a);
    ok("reverse turns the loop round, and twice is as it was", !strcmp(a, "...x...x...x..xx") && !strcmp(t0, t1), why);
    free(t1);

    C(FC_STEP_TOOL, 1, 0, TL_INVERT, 50, 0, 0);
    steps_of(1, 0, 50, a);
    C(FC_STEP_TOOL, 1, 0, TL_INVERT, 50, 0, 0);
    steps_of(1, 0, 50, b);
    snprintf(why, sizeof why, "inverted: %s  again: %s", a, b);
    ok("invert swaps a row's notes and gaps, leaving other pitches alone", !strcmp(a, ".xxx.xxx.xxx.xxx") && !strcmp(b, "x...x...x...x...") && P.t[1].clip[0].nn == 5, why);

    C(FC_STEP_TOOL, 1, 0, TL_SHIFT, -1, 5, 0);
    steps_of(1, 0, -1, a);
    snprintf(why, sizeof why, "five to the right: %s", a);
    ok("shift moves the steps along and loses what passes the end", !strcmp(a, ".....xx..x...x.."), why);
    free(t0);

    fresh();
    C(FC_STEP_TOOL, 1, 0, TL_INVERT, 50, 0, 0);         /* all sixteen steps */
    C(FC_STEP_TOOL, 1, 0, TL_DENSITY, 50, 50, 0);
    n0 = P.t[1].clip[0].nn;
    steps_of(1, 0, 50, a);
    C(FC_STEP_TOOL, 1, 0, TL_DENSITY, 50, 160, 0);
    ok2 = P.t[1].clip[0].nn;
    steps_of(1, 0, 50, b);
    snprintf(why, sizeof why, "sixteen thinned to %d: %s  filled to %d: %s", n0, a, ok2, b);
    ok("density thins a row out and fills it in", n0 > 3 && n0 < 13 && ok2 > n0 && ok2 <= 16, why);
    {
        fd_reply r;
        const fd_cmd k = { FC_STEP_TOOL, 0, 0, 1, 0, -1, -1, TL_EUCLID, -1, 4, 0 };
        const int took = fd_cmd_apply(&k, 0, 0, &r);
        ok("a tool that needs a row of notes says so when it is given none", !took && strstr(r.err, "pitch") != 0, r.err);
    }
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    steps_of(1, 0, 50, b);
    ok("a tool is one step of undo", !strcmp(a, b), b);

    fresh();                                            /* a kit's lane with a length of its own is worked over that length */
    C(FC_LANE_SET, 0, 0, 2, 0, 7, 0);
    C(FC_STEP_TOOL, 0, 0, TL_EUCLID, 38, 3, 0);
    steps_of(0, 0, 38, a);
    C(FC_STEP_TOOL, 0, 0, TL_ROTATE, 38, 1, 0);
    steps_of(0, 0, 38, b);
    snprintf(why, sizeof why, "three in seven: %s  one to the right: %s", a, b);
    ok("on a kit's lane the tools work over the lane's own length", !strcmp(a, "x..x.x.........") + !strncmp(a, "x..x.x..", 7) && !strncmp(b, ".x..x.x", 7) && b[7] == '.', why);
}

int main(void)
{
    test_swap();
    test_lanes();
    test_storm();
    test_silence();
    test_tumble();
    test_tools();
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
