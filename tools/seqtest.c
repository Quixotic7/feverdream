/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the sequencers and their host (docs/M0-AUDIT.md, M2c): the spec's tests 2, 5 and 6 and the step tools.
 * No sound card: every check plays into memory and looks at which notes started, and when. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"
#include "glide.h"
#include "view.h"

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
static struct { int64_t tick; uint8_t t, pitch, vel; } ON[NON];
static int non;
static long cnt[FD_NT][128];
static void tap(int t, int pitch, int vel, int64_t tick)
{
    cnt[t][pitch & 127]++;
    if (non < NON)
        ON[non].tick = tick, ON[non].t = (uint8_t)t, ON[non].pitch = (uint8_t)pitch, ON[non].vel = (uint8_t)vel, non++;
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

/* ------------------------------------------------------------------ lanes that play by themselves (core.h, LANE_*)
 * A value's locks in a clip play as its lane says: TRIG as ever, STEP for the step, HOLD to the next lock, GLIDE in a
 * line. Checked on an effect and on the mixer, where what is held can be read: a lock at 0.2 on step 1 and at 1.0 on
 * step 9 of sixteen, one note on step 1 */
static int lock_at(int t, int c, int dv, int id, int step, float v)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, id, step, 0, v };
    return fd_cmd_apply(&k, 0, 0, 0);
}
static float ins_held(int t, int id)                    /* what is held on its first effect's value: -1 nothing */
{
    const float *hv;
    return x_lock_held(t, 0, &hv) >> id & 1 ? hv[id] : -1;
}
static float mix_at(int t, int id)
{
    const float *hv;
    return x_mix_held(t, &hv) >> id & 1 ? hv[id] : -1;
}
static float tl_at(int t, int id)                       /* .. and where its timeline's lane has it, as a fader moved (811) */
{
    const float *hv;
    return x_mix_tl(t, &hv) >> id & 1 ? hv[id] : -1;
}
static void again(void)                                 /* from the top */
{
    w_play(0);
    play(0.05, 0);
    w_play(1);
}
static int near(float a, float b) { return fabsf(a - b) < 0.06f; }
static void test_locklanes(void)
{
    char why[300], *txt;
    float g[3], h[2], s[2], m[2], mu[2], tr[2], off, moff;
    uint32_t id;
    int mode_live, n0, loaded;
    fresh();
    w_bpm(120);                                         /* a step an eighth of a second */
    w_insadd(1, -1, IN_DRIVE);
    id = P.t[1].id_ins[0];
    C(FC_NOTE_PUT, 1, 0, 0, 48, 100, 0);
    lock_at(1, 0, DV_INS1, 0, 0, 0.2f);
    lock_at(1, 0, DV_INS1, 0, 8, 1.0f);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    settle();
    /* TRIG: the note's step, then the step with locks and no note */
    again(), play(0.5, 0), tr[0] = ins_held(1, 0), play(1.0, 0), tr[1] = ins_held(1, 0);
    /* GLIDE: half way up at step 5, the top at 9, half way down again at 13 (the loop's end to its first) */
    C(FC_LANE_MODE, 1, 0, 0, LANE_GLIDE, (int)id, 0);
    again(), play(0.5, 0), g[0] = ins_held(1, 0), play(0.5, 0), g[1] = ins_held(1, 0), play(0.5, 0), g[2] = ins_held(1, 0);
    C(FC_LANE_MODE, 1, 0, 0, LANE_HOLD, (int)id, 0);
    again(), play(0.5, 0), h[0] = ins_held(1, 0), play(1.0, 0), h[1] = ins_held(1, 0);
    C(FC_LANE_MODE, 1, 0, 0, LANE_STEP, (int)id, 0);
    again(), play(0.06, 0), s[0] = ins_held(1, 0), play(0.44, 0), s[1] = ins_held(1, 0);
    snprintf(why, sizeof why, "TRIG %.2f %.2f; GLIDE %.2f %.2f %.2f; HOLD %.2f %.2f; STEP %.2f %.2f", (double)tr[0], (double)tr[1],
             (double)g[0], (double)g[1], (double)g[2], (double)h[0], (double)h[1], (double)s[0], (double)s[1]);
    ok("an effect's lane plays as it is set: TRIG, GLIDE in a line round the loop, HOLD to the next lock, STEP for its step only",
       near(tr[0], 0.2f) && near(tr[1], 1.0f) && near(g[0], 0.6f) && near(g[1], 1.0f) && near(g[2], 0.6f) && near(h[0], 0.2f) && near(h[1], 1.0f)
       && near(s[0], 0.2f) && s[1] < 0, why);
    w_play(0), play(0.05, 0), off = ins_held(1, 0);

    /* the mixer: its level in a line; a mute is no step lock (the owner: only an arranger lane, docs/M0-AUDIT.md 265): refused, never held */
    lock_at(1, 0, DV_MIX, MX_LEVEL, 0, 0.1f);
    lock_at(1, 0, DV_MIX, MX_LEVEL, 8, 0.9f);
    lock_at(1, 0, DV_MIX, MX_LMUTE, 4, 1.0f);
    C(FC_LANE_MODE, 1, 0, MX_LEVEL, LANE_GLIDE, (int)P.t[1].id_mix, 0);
    C(FC_LANE_MODE, 1, 0, MX_LMUTE, LANE_STEP, (int)P.t[1].id_mix, 0);
    again(), play(0.25, 0), mu[0] = mix_at(1, MX_LMUTE), play(0.25, 0), m[0] = mix_at(1, MX_LEVEL), m[1] = d_live_at(1, DV_MIX, MX_LEVEL);
    play(0.03, 0), mu[1] = mix_at(1, MX_LMUTE);
    w_play(0), play(0.05, 0), moff = mix_at(1, MX_LEVEL);
    snprintf(why, sizeof why, "level at step 5: %.2f, as the pictures read it %.2f; mute at step 3: %.0f, at step 5: %.0f; stopped: %.0f and the effect %.0f; the fader itself %.2f",
             (double)m[0], (double)m[1], (double)mu[0], (double)mu[1], (double)moff, (double)off, (double)P.t[1].level);
    ok("the mixer is locked as an effect is: its level in a line; a mute is no lock and is never held; stopped, nothing is held and the fader is where it was",
       near(m[0], 0.5f) && near(m[1], 0.5f) && mu[0] < 0 && mu[1] < 0 && !m_lock_get(&P.t[1].clip[0], 4, P.t[1].id_mix, MX_LMUTE) && moff < 0 && off < 0, why);

    /* a value turned while Record is on and the clip plays: locked on the step it passes, and its lane set to GLIDE */
    w_insadd(1, -1, IN_FILTER);
    n0 = P.t[1].clip[0].nl;
    w_play(1), play(0.3, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    set(1, -1, DV_INS1 + 1, 0, 0.33f);
    mode_live = m_lmode_get(&P.t[1].clip[0], P.t[1].id_ins[1], 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    w_play(0);
    txt = clips_of(1);
    loaded = strstr(txt, "\"lmodes\":[[") != 0;
    snprintf(why, sizeof why, "locks %d then %d; its lane's way %d; the file names the lanes: %d", n0, P.t[1].clip[0].nl, mode_live, loaded);
    ok("a value turned while Record is on is locked where the playhead is and its lane plays in a line; the project file keeps each lane's way",
       P.t[1].clip[0].nl == n0 + 1 && mode_live == LANE_GLIDE && loaded, why);
    free(txt);
    {                                                   /* written and read again: the same lanes */
        size_t n;
        char *all = st_to_text(&P, &n);
        static fd_project q;
        const int nlm = P.t[1].clip[0].nlm;
        const int back = st_from_text(&q, all, n) && q.t[1].clip[0].nlm == nlm && !memcmp(q.t[1].clip[0].lm, P.t[1].clip[0].lm, sizeof q.t[1].clip[0].lm);
        snprintf(why, sizeof why, "%d lanes", nlm);
        ok("a project written and read again has the same lanes", back && nlm == 4, why);
        free(all);
    }
}

/* ------------------------------------------------------------------ a track's lanes on the timeline (core.h, fd_apt)
 * The mixer's moves as points along the arrangement: played when the arrangement plays, in a line from point to point;
 * written when a fader is moved while the session is recorded into the arrangement */
static int alane(int t, int what, int id, int pos, float v) { return C(FC_ARR_LANE, t, -1, what, id, pos, v); }
static void test_timeline(void)
{
    char why[300];
    float lv[2], mu[3], rec_v = -1;
    int n, rec_n, rec_pos = -1, back, i, sess;
    fresh();
    w_bpm(120);                                         /* a bar two seconds, a sixteenth an eighth of a second */
    alane(1, 0, MX_LEVEL, 0, 0.2f);
    alane(1, 0, MX_LEVEL, 16, 1.0f);
    alane(1, 0, MX_LMUTE, 8, 1.0f);
    n = alane(1, 0, MX_LMUTE, 12, 0.0f);
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0);
    w_play(1);
    play(0.5, 0), lv[0] = tl_at(1, MX_LEVEL), mu[0] = tl_at(1, MX_LMUTE);
    play(0.625, 0), mu[1] = tl_at(1, MX_LMUTE);
    play(0.5, 0), mu[2] = tl_at(1, MX_LMUTE);
    play(1.5, 0), lv[1] = tl_at(1, MX_LEVEL);
    w_play(0);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    w_play(1), play(0.3, 0), sess = tl_at(1, MX_LEVEL) < 0 && mix_at(1, MX_LEVEL) < 0;
    w_play(0);
    snprintf(why, sizeof why, "%d points; level at a quarter of bar 1: %.2f, in bar 2: %.2f; mute before its first point %.0f, on it %.0f, after its second %.0f; the session holds nothing: %d",
             n, (double)lv[0], (double)lv[1], (double)mu[0], (double)mu[1], (double)mu[2], sess);
    ok("a track's lanes on the timeline play with the arrangement: its level in a line and then held, its mute from its points; the session is left alone",
       n == 4 && near(lv[0], 0.4f) && near(lv[1], 1.0f) && mu[0] < 0 && mu[1] == 1 && mu[2] == 0 && sess, why);

    /* written: the session recorded into the arrangement, a fader moved a second in */
    alane(1, 2, -1, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
    w_play(1), play(1.0, 0);
    set(1, -1, DV_MIX, MX_LEVEL, 0.31f);
    play(0.5, 0);
    set(1, -1, DV_MIX, MX_PAN, 0.8f);
    C(FC_TRACK_MUTE, 1, -1, 1, 0, 0, 0);
    C(FC_TRACK_MUTE, 1, -1, 0, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
    w_play(0);
    rec_n = P.t[1].napt;
    for (i = 0; i < P.t[1].napt; i++)
        if (P.t[1].al[P.t[1].apt[i].lane].param == MX_LEVEL && !P.t[1].al[P.t[1].apt[i].lane].inst)
            rec_pos = P.t[1].apt[i].pos, rec_v = P.t[1].apt[i].v;
    {
        size_t len;
        char *all = st_to_text(&P, &len);
        static fd_project q;
        back = st_from_text(&q, all, len) && q.t[1].napt == P.t[1].napt && !memcmp(q.t[1].apt, P.t[1].apt, sizeof(fd_apt) * P.t[1].napt);
        free(all);
    }
    snprintf(why, sizeof why, "%d points; the level's at sixteenth %d, %.2f; the fader itself %.2f; read again the same: %d", rec_n, rec_pos, (double)rec_v, (double)P.t[1].level, back);
    ok("a fader, a pan and a mute moved while the session is recorded into the arrangement are points where the clock was, and the project file keeps them",
       rec_n == 3 && rec_pos >= 7 && rec_pos <= 9 && near(rec_v, 0.31f) && back, why);
}

/* ------------------------------------------------------------------ a ghost step's own values (core.h, fd_trig)
 * A velocity, a length and an offset drawn on a step with no note: nothing plays, the project file keeps them, and a
 * note put on the step takes them. A trig value set on an empty step is kept through the note too */
static void test_ghost(void)
{
    char why[300];
    const fd_clip *c;
    const fd_note *n = 0;
    uint32_t h0 = 0, h1 = 0;
    int i, back, kept, gone;
    fresh();
    C(FC_LAUNCH, 0, 0, 1, 0, 0, 0), w_play(1);          /* what the clip sounds like with nothing drawn */
    play(2.0, &h0);
    w_play(0);
    fresh();
    C(FC_NOTE_EDIT, 0, 0, 5, -1, 0, 40);                /* step 6 of the first track's first clip: velocity 40 */
    C(FC_NOTE_EDIT, 0, 0, 5, -1, 1, 48);                /* two steps long */
    C(FC_NOTE_EDIT, 0, 0, 5, -1, 3, 7);                 /* late */
    C(FC_TRIG_SET, 0, 0, 5, 0, 30, 0);                  /* and a chance of 30 */
    c = &P.t[0].clip[0];
    kept = c->t[5].gvel == 40 && c->t[5].glen == 48 && c->t[5].gmicro == 7 && m_step_notes(c, 5, 0) == 0;
    C(FC_LAUNCH, 0, 0, 1, 0, 0, 0), w_play(1);
    play(2.0, &h1);
    w_play(0);
    {
        size_t len;
        char *all = st_to_text(&P, &len);
        static fd_project q;
        back = st_from_text(&q, all, len) && q.t[0].clip[0].t[5].gvel == 40 && q.t[0].clip[0].t[5].glen == 48 && q.t[0].clip[0].t[5].gmicro == 7;
        free(all);
    }
    C(FC_NOTE_PUT, 0, 0, 5, 60, 100, 0);
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == 5)
            n = &c->n[i];
    C(FC_NOTE_EDIT, 0, 0, 5, 60, 0, 90);                /* the note's own velocity now: the ghost of it is gone */
    gone = c->t[5].gvel == 0 && c->t[5].glen == 48;
    snprintf(why, sizeof why, "kept on the empty step: %d; it plays as it did without them: %d; read again from the file: %d; the note put there: velocity %d, length %d, offset %d, chance %d; its velocity edited, the ghost of it gone: %d",
             kept, h0 == h1, back, n ? n->vel : -1, n ? n->len : -1, n ? n->micro : -99, c->t[5].chance, gone);
    ok("a velocity, a length and an offset drawn on a step with no note are the step's own: nothing plays, the file keeps them, and a note put there takes them, with the chance set there",
       kept && h0 == h1 && back && n && n->len == 48 && n->micro == 7 && c->t[5].chance == 30 && gone, why);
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
    ok("jumps on every step and eightfold ratchets stay under the cap and never stall a block", Q.peak_ev <= FD_EVCAP && non > 10000
       && worst < 128.0 * 1e6 / FD_SR && voices <= 200, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(10, 0);
    snprintf(why, sizeof why, "%d voices ten seconds after stop", d_voices());
    ok("and stopped, it falls silent", d_voices() == 0, why);
    {                                                   /* the queue filled by hand, then the storm again: what the sequencers would start finds no
                                                         * room, and is dropped whole and counted. (Until docs/M0-AUDIT.md 83 the count above was
                                                         * above nought only because every note set down played its whole step and so filled the
                                                         * queue before the first block: the storm itself drops nothing.) */
        const unsigned was = Q.dropped;
        for (k = 0; k < 200; k++)
            C(FC_AUDITION, 0, 0, 0, 0, 0, 0);           /* eight notes each time, and no block in between */
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(2, 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        play(10, 0);
        snprintf(why, sizeof why, "%u dropped with the queue full; %d voices ten seconds after stop", (unsigned)(Q.dropped - was), d_voices());
        ok("with the queue full a note is dropped whole, counted, and leaves nothing sounding", Q.dropped > was && d_voices() == 0, why);
    }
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
static float listen(double seconds, float *jump);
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
        if (i == 1 || i == 2) {                         /* muted or out-soloed: it plays on, unheard, so its meter shows it (docs/M0-AUDIT.md 135) */
            const float heard = listen(1.0, 0), m = d_meter(6);
            snprintf(name, sizeof name, "a track %s plays on unheard: its meter moves, nothing of it reaches the master", WHAT[i]);
            snprintf(why, sizeof why, "%d voices before, %d after; %ld notes started since; the master %.6f, its meter %.3f", v0, v1, after - before, heard, m);
            ok(name, v0 >= 4 && v1 >= 4 && after > before && heard < 1e-5f && m > 0.01f, why);
            C(i == 1 ? FC_TRACK_MUTE : FC_TRACK_SOLO, i == 1 ? 6 : 2, -1, 0, 0, 0, 0);
            continue;
        }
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

/* TUMBLE's GRID, its soft strikes, and its push when everything has come to rest (docs/reviews/DECISIONS.md) */
static void tumble_start(int seed)
{
    static const int BALLS[5] = { 48, 55, 60, 63, 67 };
    int i;
    fresh();
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    for (i = 0; i < 5; i++)
        C(FC_TUMBLE, 1, 0, 0, BALLS[i], 0, 0);
    C(FC_TUMBLE, 1, 0, 3, 0, seed, 0);
}
static void tumble_set(int id, float v)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, -1, -1, id, -1, (int32_t)P.t[1].id_seq, v };
    fd_cmd_apply(&k, 0, 0, 0);
}
static void tumble_go(void)
{
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
}
static void test_tumble2(void)
{
    char why[300];
    int i, lo = 127, hi = 0, off = 0, k;
    long n;
    tumble_start(7), tumble_go(), play(120, 0);         /* its first settings, two minutes */
    for (i = 0; i < non; i++)
        lo = ON[i].vel < lo ? ON[i].vel : lo, hi = ON[i].vel > hi ? ON[i].vel : hi, off += ON[i].tick % FD_STEP != 0;
    n = non;
    snprintf(why, sizeof why, "%ld notes, strengths %d to %d, %d off the 1/16 grid", n, lo, hi, off);
    ok("TUMBLE's strikes reach down to soft (under 40) and up to hard, GRID OFF plays them as they strike", n > 300 && lo < 40 && hi > 110 && off > n / 2, why);
    for (k = 1; k <= 14; k++) {                         /* each GRID: every note on a line of it */
        static const int G[15] = { 0, FD_STEP / 2, FD_STEP * 2 / 3, FD_STEP, FD_STEP * 4 / 3, FD_STEP * 3 / 2, FD_STEP * 2, FD_STEP * 8 / 3,
                                   FD_STEP * 3, FD_STEP * 4, FD_STEP * 16 / 3, FD_STEP * 6, FD_STEP * 8, FD_STEP * 12, FD_STEP * 16 };
        static const char *const NM[15] = { "OFF", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 BAR" };
        tumble_start(7), tumble_set(TB_GRID, (float)k), tumble_go(), play(30, 0);
        for (off = 0, i = 0; i < non; i++)
            off += ON[i].tick % G[k] != 0;
        snprintf(why, sizeof why, "GRID %s: %d notes, %d off its lines", NM[k], non, off);
        ok("TUMBLE's GRID: every strike sounds on the next line of the note value", non > (G[k] > FD_STEP * 8 ? 10 : 30) && off == 0, why);
    }
    {                                                   /* the settings at which it went silent for good: SPIN 0, GRAVITY 0, SPIN -30 */
        static const struct { int id; float v; const char *nm; } R[3] = { { TB_SPIN, 0.5f, "SPIN 0" }, { TB_GRAV, 0, "GRAVITY 0" }, { TB_SPIN, 0, "SPIN -30" } };
        for (k = 0; k < 3; k++) {
            int quiet = 0, w;
            long last = 0;
            tumble_start(7), tumble_set(R[k].id, R[k].v), tumble_go();
            for (w = 0; w < 12; w++) {                  /* two minutes, ten seconds at a time */
                const long before = non;
                play(10, 0);
                quiet += non == before && w >= 6;
                last = non - before;
            }
            snprintf(why, sizeof why, "%s: %d notes in two minutes, %ld in the last ten seconds; %d silent ten-second stretches in the second minute", R[k].nm, non, last, quiet);
            ok("TUMBLE never falls silent for good: a small push when every note has come to rest", quiet == 0 && last > 0, why);
        }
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

    fresh();                                            /* a tool on one page alone (v: the page, 1 the first) leaves the other pages as they were */
    C(FC_CLIP_SPAN, 1, 0, 0, 32, 2, 0);
    C(FC_NOTE_DEL, 1, 0, -1, -1, 0, 0);
    C(FC_STEP_TOOL, 1, 0, TL_EUCLID, 50, 4, 0);         /* over the loop's 32 steps: every eighth */
    steps_of(1, 0, 50, a);
    C(FC_STEP_TOOL, 1, 0, TL_EUCLID, 50, 8, 2);         /* page 2: eight in its sixteen */
    steps_of(1, 0, 50, b);
    {
        const fd_clip *q = &P.t[1].clip[0];
        int i, p2 = 0, odd = 0;
        for (i = 0; i < q->nn; i++)
            if (q->n[i].pitch == 50 && q->n[i].step >= 16) p2++, odd += q->n[i].step & 1;
        snprintf(why, sizeof why, "page 1 before %s after %s, page 2 has %d (on odd steps %d)", a, b, p2, odd);
        ok("a tool on page 2 alone works on page 2's steps and leaves page 1", !strcmp(a, "x.......x.......") && !strcmp(a, b) && p2 == 8 && odd == 0, why);
        C(FC_STEP_TOOL, 1, 0, TL_ROTATE, -1, 1, 1);     /* page 1 turned: what passes its end comes round to its start, not onto page 2 */
        steps_of(1, 0, 50, b);
        for (i = 0, p2 = 0; i < q->nn; i++)
            if (q->n[i].pitch == 50 && q->n[i].step >= 16) p2++;
        ok("a page turned keeps its notes on the page", !strcmp(b, ".x.......x......") && p2 == 8, b);
        ok("a tool on a page the clip does not have is refused", C(FC_STEP_TOOL, 1, 0, TL_REVERSE, -1, 0, 3) == -1000 || C(FC_STEP_TOOL, 1, 0, TL_REVERSE, -1, 0, 3) == -1, "");
    }

    fresh();                                            /* a kit's lane with a length of its own is worked over that length */
    C(FC_LANE_SET, 0, 0, 2, 0, 7, 0);
    C(FC_STEP_TOOL, 0, 0, TL_EUCLID, 38, 3, 0);
    steps_of(0, 0, 38, a);
    C(FC_STEP_TOOL, 0, 0, TL_ROTATE, 38, 1, 0);
    steps_of(0, 0, 38, b);
    snprintf(why, sizeof why, "three in seven: %s  one to the right: %s", a, b);
    ok("on a kit's lane the tools work over the lane's own length", !strcmp(a, "x..x.x.........") + !strncmp(a, "x..x.x..", 7) && !strncmp(b, ".x..x.x", 7) && b[7] == '.', why);
}

/* ------------------------------------------------------------------ routes between tracks (docs/M0-AUDIT.md, M3b) */
static int route(int from, int to, int on, char *why)
{
    const fd_cmd k = { FC_ROUTE, 0, 0, -1, -1, -1, -1, from, to, on, 0 };
    fd_reply r;
    const int took = fd_cmd_apply(&k, 0, 0, &r);
    if (why)
        snprintf(why, 64, "%s", r.err);
    return took;
}
#define AU_OUT(t) FD_PORT(t, PT_AU_OUT)
#define AU_IN(t) FD_PORT(t, PT_AU_IN)
#define EV_OUT(t) FD_PORT(t, PT_EV_OUT)
#define EV_IN(t) FD_PORT(t, PT_EV_IN)
/* plays for a while: the loudest sample, and the biggest step from one sample to the next */
static float listen(double seconds, float *jump)
{
    static float last;
    const long blocks = (long)(seconds * FD_SR / 128);
    float pk = 0, j = 0;
    long i;
    int k;
    for (i = 0; i < blocks; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++) {
            if (fabsf(o[k]) > pk) pk = fabsf(o[k]);
            if (fabsf(o[k] - last) > j) j = fabsf(o[k] - last);
            last = o[k];
        }
    }
    if (jump)
        *jump = j;
    return pk;
}
static void sine_held(int t)                            /* a low sine on that track, held for the whole clip, playing */
{
    fresh();
    C(FC_ENGINE, t, -1, EN_SUB, 2, 0, 0);
    set(t, -1, DV_SOUND, SY_WAVE1, 3), set(t, -1, DV_SOUND, SY_WAVE2, 3), set(t, -1, DV_SOUND, SY_CUT, 1), set(t, -1, DV_SOUND, SY_ENV, 0.5f);
    set(t, -1, DV_SOUND, SY_MIX, 0), set(t, -1, DV_SOUND, SY_DETUNE, 0), set(t, -1, DV_SOUND, SY_SUB, 0), set(t, -1, DV_SOUND, SY_NOISE, 0);     /* one oscillator: a steady level */
    set(t, -1, DV_SOUND, SY_AA, 0), set(t, -1, DV_SOUND, SY_AS, 1), set(t, -1, DV_SOUND, SY_AR, 0.2f), set(t, -1, DV_SOUND, SY_LCUT, 0), set(t, -1, DV_SOUND, SY_LPITCH, 0);
    C(FC_NOTE_TOGGLE, t, 0, 0, 45, 0, 0);
    C(FC_NOTE_SET, t, 0, 0, 45, -1, 16);
    settle();
    C(FC_LAUNCH, t, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    listen(2.0, 0);                                     /* a bar: from here every window measured is a whole bar or more */
}
static void test_routes(void)
{
    char w1[64], w2[64], w3[64], w4[64], w5[64], why[260];
    float direct, through, shut, back, calm, jump, moved;
    int ok1, ok2, ok3, ok4, ok5, v;

    fresh();
    ok1 = route(EV_OUT(1), AU_IN(2), 1, w1);            /* notes into a sound input */
    ok2 = route(AU_OUT(1), EV_IN(2), 1, w2);            /* sound into a note input */
    route(AU_OUT(1), AU_IN(2), 1, 0), route(AU_OUT(2), AU_IN(3), 1, 0);
    ok3 = route(AU_OUT(3), AU_IN(1), 1, w3);            /* a loop of three */
    ok4 = route(AU_OUT(4), AU_IN(4), 1, w4);            /* itself */
    ok5 = route(AU_OUT(4), PT_SEND_A, 1, w5);           /* a return is not routed to */
    snprintf(why, sizeof why, "'%s' / '%s' / '%s' / '%s' / '%s'", w1, w2, w3, w4, w5);
    ok("a route of the wrong kind, a loop, a track into itself and a route to a return are each refused in words",
       !ok1 && !ok2 && !ok3 && !ok4 && !ok5 && strstr(w1, "notes") && strstr(w2, "sound") && strstr(w3, "loop") && strstr(w4, "itself") && strstr(w5, "send")
       && P.t[3].outs == 0 && P.t[1].outs == 1u << 2 && P.t[1].nomst && P.t[2].outs == 1u << 3, why);

    sine_held(1);
    direct = listen(2.0, &calm);
    route(AU_OUT(1), AU_IN(2), 1, 0);
    moved = listen(0.25, &jump);                        /* the change itself, while it plays */
    listen(1.75, 0);
    through = listen(2.0, 0);
    set(2, -1, DV_MIX, MX_LEVEL, 0);                    /* the track it passes through, pulled right down */
    listen(0.5, 0);
    shut = listen(1.5, 0);
    set(2, -1, DV_MIX, MX_LEVEL, 0.72f);
    route(AU_OUT(1), AU_IN(2), 0, 0);
    listen(2.0, 0);
    back = listen(2.0, 0);
    snprintf(why, sizeof why, "peak to the master %.4f, through track 3 %.4f, with track 3 down %.6f, back at the master %.4f", direct, through, shut, back);
    ok("a track's sound goes into another track, passes that track's fader, and comes back", direct > 0.005f && through > 0.005f &&     /* (heard: the master puts out what it is given, 7.5) */
       fabsf(through - direct * 0.81f) < direct * 0.02f && shut < 1e-5f
       && fabsf(back - direct) < direct * 0.02f && moved > 0, why);
    snprintf(why, sizeof why, "the biggest step between samples: %.5f while the route changed, %.5f playing steadily", jump, calm);
    ok("changing a route while it plays does not click", jump < calm * 2.0f && calm > 0.0001f, why);

    sine_held(1);                                       /* solo, with a route: the track soloed is heard through the one it feeds */
    C(FC_NOTE_TOGGLE, 4, 0, 0, 36, 0, 0);
    route(AU_OUT(1), AU_IN(2), 1, 0);
    C(FC_TRACK_SOLO, 1, -1, 1, 0, 0, 0);
    listen(0.3, 0);
    through = listen(2.0, 0);
    C(FC_TRACK_SOLO, 1, -1, 0, 0, 0, 0), C(FC_TRACK_SOLO, 5, -1, 1, 0, 0, 0);
    listen(0.5, 0);
    shut = listen(0.5, 0);
    v = d_voices();
    C(FC_TRACK_SOLO, 5, -1, 0, 0, 0, 0), C(FC_TRACK_MUTE, 2, -1, 1, 0, 0, 0);
    listen(2.2, 0);
    snprintf(why, sizeof why, "soloed: %.4f; another track soloed: %.6f, %d voices; the track it feeds muted: %.6f, %d voices", through, shut, v, listen(0.5, 0), d_voices());
    ok("solo and mute follow a route: a soloed track is heard through the one it feeds, and muting that one silences it", through > 0.005f && shut < 1e-5f && v >= 0 && listen(0.3, 0) < 1e-5f, why);      /* (its voices play on, unheard: docs/M0-AUDIT.md 135) */

    {                                                   /* a track that goes to the master and into another as well: soloed, the other is not heard (the owner, 575) */
        int both, only;
        sine_held(1);
        route(AU_OUT(1), AU_IN(2), 1, 0);
        only = (C(FC_TRACK_SOLO, 1, -1, 1, 0, 0, 0), P.t[1].nomst && q_open(1) && q_open(2) && q_shut(2));
        P.t[1].nomst = 0;
        both = q_open(1) && !q_open(2) && !q_open(3);
        C(FC_TRACK_SOLO, 1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "its only way out through track 3: %s; to the master too: track 3 %s", only ? "track 3 carries it" : "NOT heard", both ? "shut, track 2 heard" : "STILL OPEN");
        ok("a soloed track is heard through another only when it has no way of its own to the master", only && both && q_open(2), why);
    }

    sine_held(1);                                       /* notes sent on: track 2's clip plays track 4's sampler as well */
    C(FC_DEVICE_POWER, 1, -1, 1, 0, 0, 0);              /* its own instrument off: it is only a sequencer now */
    listen(0.5, 0);
    shut = listen(0.5, 0);
    ok1 = route(EV_OUT(1), EV_IN(3), 1, 0);
    listen(2.1, 0);                                     /* to the clip's next note */
    through = listen(2.0, 0);
    v = d_voices();
    route(EV_OUT(1), EV_IN(3), 0, 0);
    listen(1.0, 0);
    snprintf(why, sizeof why, "with its instrument off %.6f; its notes sent to the sampler %.4f, %d voices; the route taken away %.6f, %d voices", shut, through, v, listen(0.5, 0), d_voices());
    ok("a track's notes play another track's instrument, and stop when the route goes", ok1 && shut < 1e-5f && through > 0.01f && v > 0 && listen(0.3, 0) < 1e-5f && d_voices() == 0, why);

    {                                                   /* one track's sound into all the others at once (docs/M0-AUDIT.md 136) */
        float low = 1, gone;
        int u, all = 1, loop, last, alone;
        sine_held(1);
        direct = listen(2.0, 0);
        for (u = 0; u < FD_NT; u++)
            if (u != 1)
                all &= route(AU_OUT(1), AU_IN(u), 2, 0);
        listen(1.0, 0);
        through = listen(1.0, 0);
        for (u = 0; u < FD_NT; u++)
            if (u != 1)
                low = fminf(low, d_meter(u));
        loop = route(AU_OUT(5), AU_IN(1), 1, w1);       /* track 6 already takes track 2's sound */
        route(AU_OUT(1), PT_MASTER, 0, 0);              /* not to the master itself: heard through the seven */
        listen(1.0, 0);
        gone = listen(1.0, 0);
        for (u = 0; u < FD_NT; u++)
            if (u != 1)
                route(AU_OUT(1), AU_IN(u), 0, 0);
        last = P.t[1].outs == 0 && !P.t[1].nomst;      /* the last one taken away: back to the master */
        listen(1.0, 0);
        back = listen(1.0, 0);
        alone = route(AU_OUT(1), PT_MASTER, 0, w2);     /* the master is not taken from a track that has nowhere else */
        snprintf(why, sizeof why, "alone %.4f; into all seven %.4f, the quietest of them %.4f; without the master %.4f; back %.4f; '%s' / '%s'", direct, through, low, gone, back, w1, w2);
        ok("one track's sound goes into every other track at once, loops are refused, and with none left it goes to the master",
           all && through > direct * 2 && low > 0.01f && !loop && strstr(w1, "loop") && gone > 0.01f && gone < through && last && back > direct * 0.7f && back < direct * 1.05f && !alone, why);     /* (the sine's start is above its held level) */

        route(EV_OUT(1), EV_IN(2), 2, 0), route(EV_OUT(1), EV_IN(3), 2, 0);
        ok1 = P.t[1].evs == 12;
        route(EV_OUT(1), EV_IN(2), 0, 0);
        ok("a track's notes go to several tracks' instruments, and each can be taken away", ok1 && P.t[1].evs == 8, 0);
    }
}

/* ------------------------------------------------------------------ the two returns */
static void test_returns(void)
{
    char why[200];
    fd_reply r;
    float dry, a, b, c;
    int refused;
    sine_held(1);
    dry = listen(2.0, 0);
    set(1, -1, DV_MIX, MX_S2, 0.9f);                    /* return B: the reverb */
    listen(4.0, 0);
    a = listen(2.0, 0);
    refused = 0, r.err[0] = 0;                          /* (both returns may hold the same since part 35: docs/M0-AUDIT.md 233) */
    (void)refused;
    C(FC_RETURN_SET, -1, -1, 1, 2, 0, 0);               /* return B holds the chorus instead */
    listen(4.0, 0);
    b = listen(2.0, 0);
    C(FC_RETURN_SET, -1, -1, 1, 1, 0, 0);
    listen(4.0, 0);
    c = listen(2.0, 0);
    snprintf(why, sizeof why, "dry %.4f, with the reverb %.4f, the chorus in its place %.4f, the reverb again %.4f; '%s'", dry, a, b, c, r.err);
    ok("a return's effect is swapped for another, and back", fabsf(a - dry) > 0.002f && fabsf(b - a) > 0.001f       /* (a room is no longer ten times as loud as the chorus: 780) */
       && fabsf(b - dry) > 0.002f && fabsf(c - a) < a * 0.25f && P.ret_ins[0] == IN_DELAY && P.ret_ins[1] == IN_REVERB && P.retp[1][4] == 1, why);
}

/* ------------------------------------------------------------------ baking (docs/M0-AUDIT.md 52) */
static void test_bake(void)
{
    static const int STEPS[4] = { 0, 4, 8, 12 }, BALLS[5] = { 48, 55, 60, 63, 67 };
    char why[200];
    uint32_t h1 = 2166136261u, h2 = 2166136261u;
    long played, after, n1, n2;
    double t0, us;
    int i, r, ok1;
    /* STEP, with nothing left to chance: two bars of it are the same notes twice */
    fresh();
    for (i = 0; i < 4; i++)
        C(FC_NOTE_TOGGLE, 1, 0, STEPS[i], 40, 0, 0);
    settle();
    r = C(FC_BAKE, 1, 0, 2, 0, 0, 0);
    ok1 = r == 8 && P.t[1].clip[0].len == 32 && P.t[1].clip[0].nn == 8;
    for (i = 0; i < P.t[1].clip[0].nn; i++)
        ok1 = ok1 && P.t[1].clip[0].n[i].step % 4 == 0 && P.t[1].clip[0].n[i].pitch == 40 && P.t[1].clip[0].n[i].micro == 0;
    snprintf(why, sizeof why, "%d notes written, the clip %d steps long", r, P.t[1].clip[0].len);
    ok("a bar of four steps baked to two bars is the same four, twice, on their steps", ok1, why);
    /* a bake leaves the playing alone: the same sound with a bake of another clip in the middle as without */
    for (r = 0; r < 2; r++) {
        uint32_t *h = r ? &h2 : &h1;
        fresh();
        for (i = 0; i < 4; i++)
            C(FC_NOTE_TOGGLE, 1, 0, STEPS[i], 40, 0, 0), C(FC_NOTE_TOGGLE, 1, 3, STEPS[i] + 1, 43, 0, 0);
        C(FC_PARAM_SET, 1, 0, DV_SEQ, TG_CHANCE, 0, 0);
        settle();
        C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(3.3, h);
        if (r)
            C(FC_BAKE, 1, 3, 4, 0, 0, 0);
        play(5, h);
    }
    snprintf(why, sizeof why, "the sound's hash %08x without, %08x with", h1, h2);
    ok("a bake of another clip while the track plays changes nothing that is heard", h1 == h2, why);
    /* TUMBLE: eight bars of the polygon become steps, the same each time, and STEP then plays what TUMBLE played */
    for (r = 0; r < 2; r++) {
        fresh();
        C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
        for (i = 0; i < 5; i++)
            C(FC_TUMBLE, 1, 0, 0, BALLS[i], 0, 0);
        C(FC_TUMBLE, 1, 0, 3, 0, 7, 0);
        settle();
        if (r == 0) {                                   /* what it plays in eight bars, heard */
            C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
            C(FC_PLAY, -1, -1, 1, 0, 0, 0);
            memset(cnt, 0, sizeof cnt), non = 0;
            play(16, 0);
            played = non;
            C(FC_PLAY, -1, -1, 0, 0, 0, 0);
            settle();
            n1 = C(FC_BAKE, 1, 0, 8, 0, 0, 0);
        } else
            n2 = C(FC_BAKE, 1, 0, 8, 0, 0, 0);
    }
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    memset(cnt, 0, sizeof cnt), non = 0;
    play(16, 0);
    after = non;
    snprintf(why, sizeof why, "TUMBLE started %ld notes in eight bars; baked: %ld notes, and %ld again from the same start; the sequencer is %s, the clip %d steps; STEP then started %ld",
             played, n1, n2, P.t[1].seq == SQ_STEP ? "STEP" : "not STEP", P.t[1].clip[0].len, after);
    ok("eight bars of TUMBLE baked are steps, the same each time, and STEP plays them", n1 > 0 && n1 == n2 && P.t[1].seq == SQ_STEP && P.t[1].clip[0].len == 128 && P.t[1].clip[0].tn == 5
       && n1 >= played * 9 / 10 && n1 <= played && after == n1, why);
    /* undo, twice (the sequencer and the clip are two steps), brings the polygon's track back */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "after two undos the sequencer is %d and the clip holds %d notes over %d steps", P.t[1].seq, P.t[1].clip[0].nn, P.t[1].clip[0].len);
    ok("two undos take a bake of TUMBLE back", P.t[1].seq == SQ_TUMBLE && P.t[1].clip[0].nn == 0 && P.t[1].clip[0].len == 16, why);
    /* what the longest bake costs: sixteen bars of a full polygon at a slow tempo, in one call */
    fresh();
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    for (i = 0; i < FD_NBALL; i++)
        C(FC_TUMBLE, 1, 0, 0, 48 + i, 0, 0);
    C(FC_TEMPO, -1, -1, 0, 0, 0, 60);
    settle();
    t0 = now_us();
    r = C(FC_BAKE, 1, 0, 16, 0, 0, 0);
    us = now_us() - t0;
    snprintf(why, sizeof why, "%.1f ms on this computer for %d notes at %.0f beats a minute (a block is 2.9 ms; it is done between blocks, once)", us / 1000.0, r, (double)P.bpm);
    ok("the longest bake, sixteen bars of twelve notes in the polygon at 60, is timed", r > 0 && us < 250000, why);
    C(FC_BAKE, 3, 0, 1, 0, 0, 0);
    ok("nothing to bake is refused", C(FC_BAKE, 3, 5, 4, 0, 0, 0) == -1000 || P.t[3].clip[5].nn == 0, "");
}

/* ------------------------------------------------------------------ a note in an editor's hand (docs/M0-AUDIT.md 56) */
static const fd_note *note_at(int t, int c, int step, int pitch)
{
    const fd_clip *cl = &P.t[t].clip[c];
    int i;
    for (i = 0; i < cl->nn; i++)
        if (cl->n[i].step == step && cl->n[i].pitch == pitch)
            return &cl->n[i];
    return 0;
}
static void test_hand(void)
{
    char why[200];
    const fd_note *n;
    int r1, r2, r3;
    fresh();
    C(FC_NOTE_PUT, 1, 0, 4, 60, 100, 24);
    C(FC_NOTE_PUT, 1, 0, 8, 60, 90, 24);
    C(FC_PARAM_SET, 1, 0, 0, 0, 0, 0);
    r1 = C(FC_NOTE_MOVE, 1, 0, 4, 60, 6 * 24 + 12, 62);     /* half a step into step 7, two semitones up */
    n = note_at(1, 0, 6, 62);
    snprintf(why, sizeof why, "the note is %s; off its step by %d of 24, velocity %d, length %d; the clip holds %d notes", n ? "on step 7 at pitch 62" : "not there", n ? n->micro : 0, n ? n->vel : 0, n ? n->len : 0, P.t[1].clip[0].nn);
    ok("a note moved goes to its new step, offset and pitch with its velocity and length", r1 != -1000 && n && n->micro == 12 && n->vel == 100 && n->len == 24 && !note_at(1, 0, 4, 60) && P.t[1].clip[0].nn == 2, why);
    r2 = C(FC_NOTE_MOVE, 1, 0, 6, 62, 8 * 24, 60);          /* onto the other note: refused, and nothing moved */
    ok("a note is not moved onto another of its pitch on a step", r2 == -1000 && note_at(1, 0, 6, 62) && note_at(1, 0, 8, 60), "");
    r3 = C(FC_NOTE_EDIT, 1, 0, 6, 62, 4, 5 * 24);           /* its start pulled back to step 6: its end stays */
    n = note_at(1, 0, 5, 62);
    snprintf(why, sizeof why, "it starts on step 6 now, %d parts long (it ended 180 parts in, and still does: %d)", n ? n->len : 0, n ? n->step * 24 + n->micro + n->len : 0);
    ok("a note's start pulled back leaves its end where it was", r3 != -1000 && n && n->micro == 0 && n->len == 60, why);
    C(FC_NOTE_EDIT, 1, 0, 5, 62, 1, 12);                    /* a thirty-second note long */
    C(FC_NOTE_MOVE, 1, 0, 5, 62, 5 * 24 - 4, 62);           /* a little early of step 6: still step 6's note */
    n = note_at(1, 0, 5, 62);
    snprintf(why, sizeof why, "length %d parts; moved 4 parts early it is step 6's note still, off by %d", n ? n->len : 0, n ? n->micro : 0);
    ok("a note can be a thirty-second long, and a little early of its step", n && n->len == 12 && n->micro == -4, why);
}


/* ------------------------------------------------------------------ how clips launch, and a scene's row
 * (docs/mockups/session/NOTES.md): the project's LAUNCH AT, a clip's MODE, LAUNCH AT and FOLLOW, FILL, and a scene's
 * row copied, pasted, put in and taken out. Track 2 (a synth), one note on step 1 of each clip: 60, 62, 64 */
static int first_of(int pitch, int from)                 /* the first note of that pitch from ON[from], or -1 */
{
    int i;
    for (i = from; i < non; i++)
        if (ON[i].t == 1 && ON[i].pitch == pitch)
            return i;
    return -1;
}
static void three_clips(void)
{
    int k;
    fresh();
    for (k = 0; k < 3; k++)
        C(FC_NOTE_TOGGLE, 1, k, 0, 60 + 2 * k, 0, 0);
    settle();
}
static void test_session(void)
{
    char why[300];
    int i, a, b, same = 0, n = 0;
    /* FOLLOW: NEXT CLIP after two times round; the next begins on that same tick */
    three_clips();
    C(FC_CLIP_LAUNCH, 1, 0, 2, CF_NEXT, 0, 0), C(FC_CLIP_LAUNCH, 1, 0, 3, 2, 0, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(10, 0);
    a = first_of(60, 0), b = first_of(62, 0);
    for (i = 0; i < non; i++)
        n += ON[i].t == 1 && ON[i].pitch == 60;
    snprintf(why, sizeof why, "clip 1 played %d times, clip 2 began %lld ticks after clip 1's first note (two bars: %d)", n, a >= 0 && b >= 0 ? (long long)(ON[b].tick - ON[a].tick) : -1LL, 2 * FD_BAR);
    ok("FOLLOW NEXT CLIP after 2: the next clip begins on the tick the second time round ends", n == 2 && a >= 0 && b >= 0 && ON[b].tick - ON[a].tick == 2 * FD_BAR, why);
    /* ANY OTHER CLIP never chooses the clip itself */
    three_clips();
    for (i = 0; i < 3; i++)
        C(FC_CLIP_LAUNCH, 1, i, 2, CF_OTHER, 0, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(60, 0);
    for (i = 1, n = 0, a = -1; i < non; i++)
        if (ON[i].t == 1) {
            if (a >= 0 && ON[a].pitch == ON[i].pitch) same++;
            a = i, n++;
        }
    snprintf(why, sizeof why, "%d clips in a row, %d the same as the one before", n, same);
    ok("FOLLOW ANY OTHER CLIP: never the clip itself", n >= 25 && same == 0, why);
    /* the project's LAUNCH AT: NEXT BEAT and AT ONCE */
    three_clips();
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(0.7, 0);                                       /* (a beat is half a second at 120: between beats two and three) */
    C(FC_LAUNCH_AT, -1, -1, LAT_BEAT, 0, 0, 0);
    {
        const int64_t at = Q.tick;
        C(FC_LAUNCH, 1, 1, 0, 0, 0, 0);
        play(1, 0);
        b = first_of(62, 0);
        snprintf(why, sizeof why, "launched %lld ticks into the song; clip 2's note %lld (a beat is %d)", (long long)(at - q_grid0()), b >= 0 ? (long long)(ON[b].tick - q_grid0()) : -1LL, FD_STEP * 4);
        ok("LAUNCH AT NEXT BEAT: the clip begins on the next beat", b >= 0 && (ON[b].tick - q_grid0()) % (FD_STEP * 4) == 0 && ON[b].tick > at && ON[b].tick - at <= FD_STEP * 4, why);
        C(FC_LAUNCH_AT, -1, -1, LAT_ONCE, 0, 0, 0);
        play(0.13, 0);
        a = non;
        {
            const int64_t at2 = Q.tick;
            C(FC_LAUNCH, 1, 2, 0, 0, 0, 0);
            play(0.2, 0);
            b = first_of(64, a);
            snprintf(why, sizeof why, "launched at tick %lld, its note at %lld", (long long)at2, b >= 0 ? (long long)ON[b].tick : -1LL);
            ok("LAUNCH AT AT ONCE: the clip begins at once", b >= 0 && ON[b].tick - at2 <= 27, why);
        }
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "after one undo it is %d (NEXT BEAT is 1)", P.launch);
        ok("the project's LAUNCH AT is a step of undo", P.launch == LAT_BEAT, why);
    }
    /* a clip's own LAUNCH AT, and a scene still at the project's */
    three_clips();
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    C(FC_CLIP_LAUNCH, 1, 1, 1, CL_ONCE, 0, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(0.7, 0);
    C(FC_LAUNCH, 1, 1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "waits %lld ticks", (long long)(Q.tr[1].qtick - Q.tick));
    ok("a clip's own LAUNCH AT (AT ONCE) over the project's NEXT BAR", Q.tr[1].queued == 1 && Q.tr[1].qtick == Q.tick, why);
    play(0.1, 0);
    C(FC_SCENE, -1, -1, 1, 0, 0, 0);
    snprintf(why, sizeof why, "the scene waits %lld ticks, to %lld into its bar", (long long)(Q.tr[1].qtick - Q.tick), (long long)((Q.tr[1].qtick - q_grid0()) % FD_BAR));
    ok("a scene launches its row at the project's LAUNCH AT, whatever its clips' own", Q.tr[1].qtick > Q.tick && (Q.tr[1].qtick - q_grid0()) % FD_BAR == 0, why);
    /* MODE: TOGGLE, TRIGGER, GATE, through a press (and a release) */
    three_clips();
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(0.3, 0);
    C(FC_CLIP_LAUNCH, 1, 0, 0, CM_TOGGLE, 0, 0);
    C(FC_LAUNCH, 1, 0, 8, 0, 0, 0);
    a = Q.tr[1].queued;
    C(FC_CLIP_LAUNCH, 1, 0, 0, CM_TRIGGER, 0, 0);
    C(FC_LAUNCH, 1, 0, 8, 0, 0, 0);
    b = Q.tr[1].queued;
    C(FC_CLIP_LAUNCH, 1, 1, 0, CM_GATE, 0, 0);
    C(FC_LAUNCH, 1, 1, 8 | 1, 0, 0, 0);
    play(0.1, 0);
    n = Q.tr[1].clip;
    C(FC_LAUNCH, 1, 1, 16 | 1, 0, 0, 0);
    snprintf(why, sizeof why, "TOGGLE's press: waits for %d (-2 a stop); TRIGGER's: %d (itself, from its start); GATE: %d while held, then waits for %d", a, b, n, Q.tr[1].queued);
    ok("MODE: TOGGLE stops it, TRIGGER starts it again, GATE plays while held", a == -2 && b == 0 && n == 1 && Q.tr[1].queued == -2, why);
    /* the clip's settings in the file; a clip from before them opens as TOGGLE */
    {
        char *txt, *at;
        size_t tn = 0;
        const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        C(FC_CLIP_LAUNCH, 1, 2, 1, CL_BEAT, 0, 0), C(FC_CLIP_LAUNCH, 1, 2, 2, CF_LAST, 0, 0), C(FC_CLIP_LAUNCH, 1, 2, 3, 7, 0, 0);
        txt = st_to_text(&P, &tn);
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        snprintf(why, sizeof why, "clip 3 read back: mode %d, launch at %d, follow %d, after %d", P.t[1].clip[2].mode, P.t[1].clip[2].lat, P.t[1].clip[2].fol, P.t[1].clip[2].after);
        ok("a clip's launch settings are saved and read back", P.t[1].clip[2].mode == CM_TRIGGER && P.t[1].clip[2].lat == CL_BEAT && P.t[1].clip[2].fol == CF_LAST && P.t[1].clip[2].after == 7, why);
        while ((at = strstr(txt, "\"mode\":")))         /* a file from before them */
            memmove(at, strchr(at, ',') + 1, strlen(strchr(at, ',') + 1) + 1);
        while ((at = strstr(txt, "\"launch\":")))
            memmove(at, strchr(at, ',') + 1, strlen(strchr(at, ',') + 1) + 1);
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        C(FC_CLIP_OP, 1, 5, 3, 0, 0, 0);                /* (a clip made now) */
        snprintf(why, sizeof why, "an old clip opens as %d, the project at %d; a new clip is %d", P.t[1].clip[0].mode, P.launch, P.t[1].clip[5].mode);
        ok("an old project: its clips TOGGLE, its launch NEXT BAR; a new clip TRIGGER", P.t[1].clip[0].mode == CM_TOGGLE && P.launch == LAT_BAR && P.t[1].clip[5].mode == CM_TRIGGER, why);
        free(txt);
    }
    /* FILL: held, the steps whose condition is FILL play; the page sees it */
    three_clips();
    C(FC_FILL, -1, -1, 1, 0, 0, 0);
    a = ((int)w_state()[8] & 4096) != 0;
    C(FC_FILL, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "held: %d, let go: %d", a, ((int)w_state()[8] & 4096) != 0);
    ok("FILL held lights on every client, let go it is off", a && !((int)w_state()[8] & 4096), why);
    /* a scene's row: COPY, PASTE OVER IT, INSERT A SCENE, DELETE */
    three_clips();
    C(FC_NOTE_TOGGLE, 0, 1, 0, 36, 0, 0);               /* (the kit has a clip in row 2 as well) */
    m_arr_put(&P.t[1].tl, 64, 32, 2);                      /* the arrangement: clip 3 of track 2 at bar 5 */
    C(FC_LAUNCH, 1, 2, 0, 0, 0, 0);
    play(0.3, 0);
    C(FC_SCENE_OP, -1, -1, 0, 0, 0, 0);                 /* row 1 copied, pasted over row 7 */
    C(FC_SCENE_OP, -1, -1, 6, 1, 0, 0);
    a = P.t[1].clip[6].used && P.t[1].clip[6].nn == 1 && P.t[1].clip[6].n[0].pitch == 60 && P.t[0].clip[6].used == P.t[0].clip[0].used;
    C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);                 /* an empty row under row 1 */
    b = !P.t[1].clip[1].used && P.t[1].clip[2].n[0].pitch == 62 && P.t[1].clip[3].n[0].pitch == 64 && P.t[0].clip[2].used && P.t[1].arr[0].clip == 3 && Q.tr[1].clip == 3;
    snprintf(why, sizeof why, "pasted: %d; inserted: %d (clip 3 now 4 and still playing: %d, its item follows: %d)", a, b, Q.tr[1].clip, P.t[1].arr[0].clip);
    ok("PASTE OVER IT copies a row; INSERT A SCENE moves the rows below down, playing on, the arrangement following", a && b, why);
    C(FC_SCENE_OP, -1, -1, 3, 3, 0, 0);                 /* row 4 (the playing clip 64) deleted */
    a = Q.tr[1].clip == -1 && P.t[1].na == 0 && P.t[1].clip[3].n[0].pitch != 64;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    b = P.t[1].clip[3].nn == 1 && P.t[1].clip[3].n[0].pitch == 64 && P.t[1].na == 1 && P.t[1].arr[0].clip == 3 && P.t[1].arr[0].at == 64;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    i = P.t[1].clip[1].nn == 1 && P.t[1].clip[1].n[0].pitch == 62 && !P.t[1].clip[6].used && P.t[1].arr[0].clip == 2;
    snprintf(why, sizeof why, "deleted, stopped and its item gone: %d; one undo brings both back: %d; two more: the row out and the paste undone: %d", a, b, i);
    ok("DELETE takes the row out, its playing clip stopped; each is a step of undo", a && b && i, why);
    C(FC_NOTE_TOGGLE, 3, 15, 0, 50, 0, 0);
    a = C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);
    snprintf(why, sizeof why, "with a clip in row 16: %s; row 2 still clip 62: %d", a == -1000 ? "refused" : "done", P.t[1].clip[1].n[0].pitch);
    ok("INSERT A SCENE is refused while the sixteenth row holds a clip", a == -1000 && P.t[1].clip[1].n[0].pitch == 62 && P.t[3].clip[15].used, why);
}

/* ------------------------------------------------------------------ the timeline by sixteenths (docs/mockups/arranger/NOTES.md 2-4)
 * Track 2, clip 1: sixteen steps, step s playing 60 + s, so a note says where in its clip it was */
static int first_pitch_after(int64_t from)
{
    int i;
    for (i = 0; i < non; i++)
        if (ON[i].t == 1 && ON[i].tick >= from)
            return ON[i].pitch;
    return -1;
}
static int ladder(int at16)                             /* the arrangement played from sixteenth at16: the first note heard */
{
    int64_t from;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    non = 0;
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, at16, 0, 1, 0);
    from = Q.tick;
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3, 0);
    return first_pitch_after(from);
}
static void test_arranger(void)
{
    char why[300];
    int s, a, b, c, d, ok1 = 1;
    fresh();
    for (s = 0; s < 16; s++)
        C(FC_NOTE_TOGGLE, 1, 0, s, 60 + s, 0, 0);
    settle();
    P.t[1].na = 0;
    C(FC_ARR_LAY, 1, -1, 0, 64, 0, 0);                  /* four bars of it from the start */
    a = ladder(21), b = ladder(0);
    snprintf(why, sizeof why, "from sixteenth 22: %d (step 6 is 65); from the start: %d", a, b);
    ok("an item entered part way plays its clip from where the song is", a == 65 && b == 60, why);
    C(FC_ARR_EDIT, 1, -1, 0, 2, 6, 0);                  /* its left edge to sixteenth 7 */
    c = ladder(6), d = ladder(40);
    snprintf(why, sizeof why, "item now at %u, %u into its clip; heard at sixteenth 7: %d (was 66), at 41: %d (was 68)", (unsigned)P.t[1].arr[0].at, P.t[1].arr[0].off, c, d);
    ok("the left edge moved keeps what is heard at every sixteenth", c == 66 && d == 68 && P.t[1].arr[0].off == 6, why);
    C(FC_ARR_EDIT, 1, -1, 30, 3, 24, 0);                /* split at sixteenth 25 */
    a = P.t[1].na, b = ladder(30);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "split: %d items, heard at sixteenth 31: %d (74); one undo: %d item", a, b, P.t[1].na);
    ok("SPLIT changes nothing heard; it is a step of undo", a == 2 && b == 74 && P.t[1].na == 1, why);
    C(FC_ARR_EDIT, 1, -1, 6, 4, 0, 0);                  /* duplicated after itself */
    snprintf(why, sizeof why, "%d items, the second at %u, %u into its clip", P.t[1].na, P.t[1].na > 1 ? (unsigned)P.t[1].arr[1].at : 0, P.t[1].na > 1 ? P.t[1].arr[1].off : 0);
    ok("DUPLICATE lays a copy straight after the item", P.t[1].na == 2 && P.t[1].arr[1].at == 64 && P.t[1].arr[1].off == 6, why);
    {                                                   /* a file from before: bars */
        char *txt, *at;
        size_t tn = 0;
        const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        txt = st_to_text(&P, &tn);
        at = strstr(txt, "\"items\":[");
        while (at) {                                    /* every track's items become the old way: bar, bars, clip */
            char *e = strchr(at, ']');
            const char *rep = strstr(at, "\"items\":[6,58,0,6") == at ? "\"arr\":[1,2,0" : "\"arr\":[";
            memmove(at + strlen(rep), e, strlen(e) + 1);
            memcpy(at, rep, strlen(rep));
            at = strstr(at + 1, "\"items\":[");
        }
        while ((at = strstr(txt, "\"loop\":[")))
            memmove(at, strchr(at, ']') + 2, strlen(strchr(at, ']') + 2) + 1);
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        snprintf(why, sizeof why, "bar 2 for 2 bars reads as sixteenth %u for %u", P.t[1].na ? (unsigned)P.t[1].arr[0].at : 0, P.t[1].na ? P.t[1].arr[0].len : 0);
        ok("a project from before: its items in bars read as the same sixteenths", P.t[1].na == 1 && P.t[1].arr[0].at == 16 && P.t[1].arr[0].len == 32, why);
        free(txt);
    }
    /* the session written to the timeline keeps a launch where it happened, to the sixteenth */
    fresh();
    for (s = 0; s < 16; s++)
        C(FC_NOTE_TOGGLE, 1, 0, s, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 1, s, 62, 0, 0);
    settle();
    P.t[1].na = 0;
    C(FC_LAUNCH_AT, -1, -1, LAT_ONCE, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(2.0 + 10 * 0.125 + 0.03, 0);                    /* a bar and ten sixteenths and a little (a sixteenth is 0.125 s) */
    C(FC_LAUNCH, 1, 1, 0, 0, 0, 0);
    play(1.0, 0);
    C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
    for (s = 0; s < P.t[1].na; s++)
        if (P.t[1].arr[s].clip == 1)
            a = (int)P.t[1].arr[s].at, ok1 = 0;
    snprintf(why, sizeof why, "%d items; clip 2 laid from sixteenth %d (launched in the 27th: 26)", P.t[1].na, ok1 ? -1 : a);
    ok("the session written to the timeline: a launch where it happened, to the sixteenth", !ok1 && a == 26, why);
    /* a lane's point by hand: a step of undo each gesture */
    a = P.t[1].napt;
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 40, 0.5f);
    b = P.t[1].napt;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "points: %d, one put: %d, undone: %d", a, b, P.t[1].napt);
    ok("a lane's point put by hand is a step of undo", b == a + 1 && P.t[1].napt == a, why);
}

/* ------------------------------------------------------------------ own clips (docs/mockups/arranger/NOTES.md 1) */
/* a jump that waits for the launch quantize (ARR_SEEK b 1; the arranger on the Move, decided 12: 611) */
static void test_jump(void)
{
    char why[400];
    int a, b, c, d, e, wait, at, wb;
    int64_t line;
    fresh();
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.5, 0);                                       /* a quarter of the way into bar 1 */
    line = q_quant();
    C(FC_ARR_SEEK, -1, -1, 64, 1, 1, 0);                /* to bar 5, at the next bar */
    a = Q.apos, wait = q_arr_jump_wait(&at);
    play(1.0, 0);                                       /* three quarters in: not yet */
    b = Q.apos;
    play(0.6, 0);                                       /* past the bar line */
    c = Q.apos, wb = q_arr_jump_wait(0);
    snprintf(why, sizeof why, "asked at sixteenth %d: waits %d for %d; later %d; past the line %d (the line at tick %lld; now %lld), waits %d", a, wait, at, b, c, (long long)line, (long long)Q.tick, wb);
    ok("ARR_SEEK b 1 while playing waits for the launch quantize's next line, as a clip launch does", a < 16 && wait && at == 64 && b < 16 && c >= 64 && c < 68 && !wb, why);
    C(FC_LAUNCH_AT, -1, -1, LAT_BEAT, 0, 0, 0);
    play(0.1, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 1, 1, 0);
    a = Q.apos;
    play(0.55, 0);                                      /* a beat is 0.5 s */
    b = Q.apos;
    C(FC_LAUNCH_AT, -1, -1, LAT_ONCE, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 32, 1, 1, 0);
    c = Q.apos;
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 96, 1, 1, 0);
    C(FC_ARR_SEEK, -1, -1, 48, 0, 1, 0);                /* a plain seek: at once, and the wait gone */
    d = Q.apos, wb = q_arr_jump_wait(0);
    C(FC_ARR_SEEK, -1, -1, 80, 1, 1, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);                     /* stopped while it waits: it lands */
    e = Q.apos;
    C(FC_ARR_SEEK, -1, -1, 112, 1, 1, 0);               /* the clock stopped: at once */
    snprintf(why, sizeof why, "by the beat: %d then %d; at once: %d; a plain seek over a wait: %d (waits %d); stopped while waiting: %d; asked while stopped: %d (waits %d)",
             a, b, c, d, wb, e, Q.apos, q_arr_jump_wait(0));
    ok("the jump: by the beat, at once, given way to a plain seek, landed by a stop, and at once with the clock stopped", a > 16 && b < 4 && c == 32 && d == 48 && !wb && e == 80 && Q.apos == 112 && !q_arr_jump_wait(0), why);
}
static void test_own(void)
{
    char why[300];
    int a, b, c, d, own, n0;
    char *txt;
    size_t tn = 0;
    const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    settle();
    P.t[1].na = 0;
    C(FC_ARR_LAY, 1, -1, 0, 16, 0, 0), C(FC_ARR_LAY, 1, -1, 16, 16, 0, 0);       /* two items of clip 1, linked */
    n0 = P.t[1].clip[0].nn;
    own = C(FC_ARR_EDIT, 1, -1, 16, 6, 0, 0);           /* the second made its own, and changed */
    C(FC_NOTE_TOGGLE, 1, own, 8, 67, 0, 0);
    a = ladder(16 + 8) == 67, b = P.t[1].clip[0].nn == n0, c = P.t[1].arr[m_arr_at(&P.t[1].tl, 0)].clip == 0;
    snprintf(why, sizeof why, "own clip in slot %d (17th: the first after the session's sixteen), its note heard: %d; the session clip's notes: %d (were %d); the other item still clip 1: %d", own + 1, a, P.t[1].clip[0].nn, n0, c);
    ok("an item made its own plays a copy that is its alone: the session clip and the other items are as they were", own == FD_NC && a && b && c, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    txt = st_to_text(&P, &tn);
    fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
    free(txt);
    snprintf(why, sizeof why, "read back: slot 17 used %d, %d notes, made from clip %d, named %s", P.t[1].clip[FD_NC].used, P.t[1].clip[FD_NC].nn, P.t[1].clip[FD_NC].src + 1, P.t[1].clip[FD_NC].name);
    ok("an own clip is saved with its item, keeping the name it had", P.t[1].clip[FD_NC].used && P.t[1].clip[FD_NC].nn == n0 + 1 && P.t[1].clip[FD_NC].src == 0 && !strcmp(P.t[1].clip[FD_NC].name, "CLIP 1"), why);
    C(FC_ARR_EDIT, 1, -1, 16, 4, 0, 0);                 /* duplicated: the copy has a clip of its own too */
    a = P.t[1].arr[m_arr_at(&P.t[1].tl, 32)].clip;
    C(FC_ARR_EDIT, 1, -1, 32, 5, 0, 0);                 /* that copy deleted: its own clip let go; undo: back */
    b = P.t[1].clip[a].used;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    c = P.t[1].clip[a].used && P.t[1].clip[a].nn == n0 + 1;
    C(FC_ARR_EDIT, 1, -1, 16, 7, 0, 0);                 /* linked to its clip again */
    d = P.t[1].arr[m_arr_at(&P.t[1].tl, 16)].clip == 0 && !P.t[1].clip[FD_NC].used;
    snprintf(why, sizeof why, "the copy plays slot %d; deleted, its clip in use: %d; undone: back with its notes %d; linked again: plays clip 1, its own let go %d", a + 1, b, c, d);
    ok("a copy of an own item has its own clip; deleting it lets the clip go and undo brings both back; LINK IT TO ITS CLIP AGAIN", a == FD_NC + 1 && !b && c && d, why);

    {   /* PASTE HERE on another track (the owner, audit 183): track 2's clip 1 laid on track 3, an own copy there, notes and all */
        fd_cmd k = { FC_ARR_LAY, 0, 0, 2, -1, -1, 1, 0, 16, 0, 0 };
        int nn1 = P.t[1].clip[0].nn, cl, same, kept, gone, nt2 = P.t[2].na;
        P.t[2].na = 0, nt2 = 0;
        fd_cmd_apply(&k, NULL, 0, &r);
        cl = P.t[2].na ? P.t[2].arr[0].clip : -1;
        same = cl >= FD_NC && P.t[2].clip[cl].used && P.t[2].clip[cl].nn == nn1 && !memcmp(P.t[2].clip[cl].n, P.t[1].clip[0].n, sizeof(fd_note) * (size_t)nn1);
        kept = P.t[1].clip[0].nn == nn1;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        gone = P.t[2].na == nt2 && cl >= FD_NC && !P.t[2].clip[cl].used;
        snprintf(why, sizeof why, "track 3's item plays slot %d; its notes those of track 2's clip 1 (%d of them): %d; track 2's clip as it was: %d; undone, item and copy gone: %d", cl + 1, nn1, same, kept, gone);
        ok("PASTE HERE on another track lays an own copy of the clip there, notes and all; one undo takes both back", same && kept && gone && nn1 > 0, why);
    }
    {   /* GRID and zoom kept by the project (the owner, audit 183); a file from before opens at BAR and the first zoom */
        char *at;
        int g1, z1, g0, z0;
        C(FC_ARR_GRID, -1, -1, 3, 2, 0, 0);
        txt = st_to_text(&P, &tn);
        P.agrid = 0, P.azoom = 0;
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        g1 = P.agrid, z1 = P.azoom;
        if ((at = strstr(txt, "\"agrid\":[3,2],")))
            memmove(at, at + 14, strlen(at + 14) + 1);
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        g0 = P.agrid, z0 = P.azoom;
        free(txt);
        snprintf(why, sizeof why, "saved at 1/8 and the third zoom, read back: grid %d, zoom %d; a file without them: grid %d (BAR 0), zoom %d (the first 1)", g1, z1, g0, z0);
        ok("GRID and zoom are kept with the project; an old project opens at BAR and the first zoom", at && g1 == 3 && z1 == 2 && g0 == 0 && z0 == 1, why);
    }
}

/* ------------------------------------------------------------------ LANES: a pad's step has its own ratchet, chance and condition
 * (docs/mockups/lanes/NOTES.md). Track 1, a kit under LANES: pad 1 (36) and pad 2 (37) both on step 13 */
static int count_pitch(int pitch)
{
    int i, n = 0;
    for (i = 0; i < non; i++)
        n += ON[i].t == 0 && ON[i].pitch == pitch;
    return n;
}
static void kit13(void)
{
    fresh();
    C(FC_SEQ_TYPE, 0, -1, SQ_LANES, 0, 0, 0);
    P.t[0].clip[0].nn = 0;
    C(FC_NOTE_TOGGLE, 0, 0, 12, 36, 0, 0), C(FC_NOTE_TOGGLE, 0, 0, 12, 37, 0, 0);
    settle();
}
static void test_lanes_own(void)
{
    char why[300];
    int a, b, c, d;
    {   /* three or more pads whose own chances add to 100 share one draw (the owner, audit 184); where two sets could, own luck */
        static const int CH[3][4] = { { 20, 30, 50, 0 }, { 30, 70, 50, 0 }, { 30, 70, 40, 60 } };
        int v, p, i, rounds = 200, cnt[3][4], one[3], many[3], none[3];
        for (v = 0; v < 3; v++) {
            const int np = CH[v][3] ? 4 : 3;
            int64_t tk[256];
            int ntk = 0;
            kit13();
            for (p = 2; p < np; p++)
                C(FC_NOTE_TOGGLE, 0, 0, 12, 36 + p, 0, 0);
            for (p = 0; p < np; p++)
                C(FC_PAD_SELECT, 0, -1, p, 0, 0, 0), C(FC_TRIG_SET, 0, 0, 12, 0, CH[v][p], 0);
            C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
            play(2.0 * rounds, 0);
            for (p = 0; p < 4; p++)
                cnt[v][p] = p < np ? count_pitch(36 + p) : 0;
            for (i = 0; i < non; i++)                   /* the rounds by their step's time, and how many of the set played in each */
                if (ON[i].t == 0 && ON[i].pitch >= 36 && ON[i].pitch < 36 + np) {
                    int k;
                    for (k = 0; k < ntk && tk[k] != ON[i].tick; k++)
                        ;
                    if (k == ntk && ntk < 256)
                        tk[ntk++] = ON[i].tick;
                }
            one[v] = many[v] = 0;
            for (i = 0; i < ntk; i++) {
                int k, n = 0, lim = v == 1 ? 2 : np;    /* (30, 70 and 50: the set is the first two) */
                for (k = 0; k < non; k++)
                    n += ON[k].t == 0 && ON[k].tick == tk[i] && ON[k].pitch >= 36 && ON[k].pitch < 36 + lim;
                one[v] += n == 1, many[v] += n > 1;
            }
            none[v] = rounds - ntk;
        }
        snprintf(why, sizeof why, "%d rounds. 20/30/50: %d, %d, %d; rounds with exactly one %d, more %d. 30/70 with 50: %d, %d (set), %d; one of the set %d, both %d. 30/70/40/60, two sets: %d %d %d %d, more than one %d",
                 rounds, cnt[0][0], cnt[0][1], cnt[0][2], one[0], many[0], cnt[1][0], cnt[1][1], cnt[1][2], one[1], many[1], cnt[2][0], cnt[2][1], cnt[2][2], cnt[2][3], many[2]);
        ok("LANES: pads whose own chances add to 100 share one draw, exactly one plays by its chance; a pad outside has its own luck; two sets that could: each its own luck",
           one[0] >= rounds && many[0] == 0 && cnt[0][0] > 20 && cnt[0][0] < 60 && cnt[0][2] > 80 && cnt[0][2] < 120 && many[1] == 0 && cnt[1][2] > 70 && cnt[1][2] < 130 && many[2] > 20, why);
    }
    {   /* two pads whose own chances add to 100: one of them plays each time, as on the Deluge (the owner, audit 183) */
        int ch[2][2] = { { 30, 70 }, { 30, 60 } }, both[2], none[2], n36[2], n37[2], rounds = 200, v, i, j;
        for (v = 0; v < 2; v++) {
            kit13();
            C(FC_PAD_SELECT, 0, -1, 0, 0, 0, 0), C(FC_TRIG_SET, 0, 0, 12, 0, ch[v][0], 0);
            C(FC_PAD_SELECT, 0, -1, 1, 0, 0, 0), C(FC_TRIG_SET, 0, 0, 12, 0, ch[v][1], 0);
            C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
            play(2.0 * rounds, 0);
            n36[v] = count_pitch(36), n37[v] = count_pitch(37), both[v] = 0;
            for (i = 0; i < non; i++)
                if (ON[i].t == 0 && ON[i].pitch == 36)
                    for (j = 0; j < non; j++)
                        if (ON[j].t == 0 && ON[j].pitch == 37 && ON[j].tick == ON[i].tick)
                            both[v]++;
            none[v] = rounds - (n36[v] + n37[v] - both[v]);
        }
        snprintf(why, sizeof why, "%d times round. Chances 30 and 70: pad 1 %d, pad 2 %d, both %d, neither %d. 30 and 60, each its own luck: pad 1 %d, pad 2 %d, both %d, neither %d",
                 rounds, n36[0], n37[0], both[0], none[0], n36[1], n37[1], both[1], none[1]);
        ok("LANES: two pads whose own chances add to 100 on a step: one of them plays, never both or neither; otherwise each on its own luck",
           both[0] == 0 && none[0] == 0 && n36[0] > 40 && n37[0] > 110 && both[1] > 15 && none[1] > 30, why);
    }
    {   /* one undo takes back a STEP/LANES swap and every value it copied (the owner, audit 183) */
        int i, rt0 = -1, rt1 = -1, rt2 = -1, sq2, st2 = -1;
        fresh();
        C(FC_SEQ_TYPE, 0, -1, SQ_STEP, 0, 0, 0);
        P.t[0].clip[0].nn = 0;
        C(FC_NOTE_TOGGLE, 0, 0, 12, 36, 0, 0);
        C(FC_TRIG_SET, 0, 0, 12, 2, 3, 0);              /* under STEP: step 13 RATCHET 3, the note still a plain one */
        for (i = 0; i < P.t[0].clip[0].nn; i++) if (P.t[0].clip[0].n[i].step == 12) rt0 = P.t[0].clip[0].n[i].nrt;
        C(FC_SEQ_TYPE, 0, -1, SQ_LANES, 0, 0, 0);       /* to LANES: the note takes the step's */
        for (i = 0; i < P.t[0].clip[0].nn; i++) if (P.t[0].clip[0].n[i].step == 12) rt1 = P.t[0].clip[0].n[i].nrt;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        sq2 = P.t[0].seq;
        for (i = 0; i < P.t[0].clip[0].nn; i++) if (P.t[0].clip[0].n[i].step == 12) rt2 = P.t[0].clip[0].n[i].nrt;
        C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        for (i = 0; i < P.t[0].clip[0].nn; i++) if (P.t[0].clip[0].n[i].step == 12) st2 = P.t[0].clip[0].n[i].nrt;
        snprintf(why, sizeof why, "the note's own ratchet less one: under STEP %d, swapped to LANES %d, one undo %d (sequencer %s), redone %d", rt0, rt1, rt2, sq2 == SQ_LANES ? "LANES" : "STEP", st2);
        ok("one undo takes back a STEP/LANES swap with every value it copied; redo puts them back", rt0 == 0 && rt1 == 2 && rt2 == 0 && sq2 != SQ_LANES && st2 == 2, why);
    }
    kit13();
    C(FC_PAD_SELECT, 0, -1, 1, 0, 0, 0);                /* pad 2 chosen: its step 13 RATCHET 3 */
    a = C(FC_TRIG_SET, 0, 0, 12, 2, 3, 0);
    C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
    play(8.0, 0);                                       /* four times round */
    snprintf(why, sizeof why, "four times round: pad 1 %d notes, pad 2 %d; the step's own ratchet %d", count_pitch(36), count_pitch(37), P.t[0].clip[0].t[12].ratch);
    ok("LANES: RATCHET 3 on pad 2's step 13 leaves pad 1 on step 13 as it was", a != -1000 && count_pitch(36) == 4 && count_pitch(37) == 12, why);
    kit13();
    C(FC_PAD_SELECT, 0, -1, 1, 0, 0, 0);
    C(FC_TRIG_SET, 0, 0, 12, 1, 1, 0);                  /* pad 2: condition 1:2, the first of every two */
    C(FC_PAD_SELECT, 0, -1, 0, 0, 0, 0);
    C(FC_TRIG_SET, 0, 0, 12, 0, 50, 0);                 /* pad 1: chance 50 */
    C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
    play(200.0, 0);                                     /* a hundred times round */
    snprintf(why, sizeof why, "a hundred times round: pad 1 (chance 50) %d, pad 2 (1:2) %d", count_pitch(36), count_pitch(37));
    ok("LANES: each pad's step its own chance and condition", count_pitch(36) > 35 && count_pitch(36) < 65 && count_pitch(37) == 50, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a lane set free: its own condition, counted round its own length */
    kit13();
    C(FC_LANE_SET, 0, 0, 1, 0, 13, 0);                  /* pad 2's lane 13 steps long */
    C(FC_PAD_SELECT, 0, -1, 1, 0, 0, 0);
    C(FC_TRIG_SET, 0, 0, 12, 1, 1, 0);                  /* 1:2 on its own rounds */
    C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);
    play(2.0 * 13 * 8 / 16 + 0.1, 0);                   /* eight of its rounds */
    snprintf(why, sizeof why, "eight rounds of a 13-step lane: pad 2 (1:2) %d", count_pitch(37));
    ok("LANES: a lane set free keeps its pad's condition on its own rounds", count_pitch(37) == 4, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* an old project: each pad with a note on a step takes the step's values; STEP and LANES swapped */
    {
        char *txt;
        size_t tn = 0;
        const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        kit13();
        P.t[0].clip[0].t[12].ratch = 2, P.t[0].clip[0].t[12].chance = 70;      /* the step's, as a project before had them */
        txt = st_to_text(&P, &tn);
        {                                               /* a file from before: its notes with no values of their own */
            char *at;
            while ((at = strstr(txt, ",100,0,1]")))
                memmove(at, at + 8, strlen(at + 8) + 1);
        }
        fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
        free(txt);
        a = 0;
        for (b = 0; b < P.t[0].clip[0].nn; b++)
            a += NOTE_RATCH(&P.t[0].clip[0].n[b]) == 2 && NOTE_CHANCE(&P.t[0].clip[0].n[b]) == 70;
        C(FC_PAD_SELECT, 0, -1, 1, 0, 0, 0);
        C(FC_TRIG_SET, 0, 0, 12, 2, 4, 0);              /* pad 2 (37) ratchet 4 */
        C(FC_SEQ_TYPE, 0, -1, SQ_STEP, 0, 0, 0);
        c = P.t[0].clip[0].t[12].ratch;                 /* the lowest pad's: pad 1's 2 */
        P.t[0].clip[0].t[12].ratch = 3;
        C(FC_SEQ_TYPE, 0, -1, SQ_LANES, 0, 0, 0);
        d = 0;
        for (b = 0; b < P.t[0].clip[0].nn; b++)
            d += NOTE_RATCH(&P.t[0].clip[0].n[b]) == 3;
        snprintf(why, sizeof why, "an old project: %d of 2 pads took the step's ratchet 2 and chance 70; to STEP the step takes the lowest pad's ratchet: %d; back to LANES %d of 2 take the step's 3", a, c, d);
        ok("an old project plays as it did; STEP keeps the lowest pad's values; LANES gives every pad the step's", a == 2 && c == 2 && d == 2, why);
    }
}

/* ------------------------------------------------------------------ MIDI effects (docs/mockups/midifx/NOTES.md): a bake after
 * them, and one track's notes recorded by another */
static int mfx_add(int t, int kind) { return C(FC_MIDI_FX, t, -1, 1, -1, kind, 0); }
static void mfx_set(int t, int place, int id, float v)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, -1, -1, -1, id, -1, (int)P.t[t].id_mfx[place], v };
    fd_cmd_apply(&k, 0, 0, 0);
}
static void test_bake_fx(void)
{
    char why[400];
    int i, a, n, b, c, d, lo = 127, hi = 0;
    /* refused with words when no MIDI effect is switched on */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 8, 64, 0, 0);
    a = C(FC_BAKE, 1, 0, 1, 1, 0, 0);
    /* TRANSPOSE +7: the clip's two notes come out a fifth up, the effect switched off; one undo: both back */
    mfx_add(1, MZ_TRANSPOSE), mfx_set(1, 0, 0, 7);
    n = C(FC_BAKE, 1, 0, 1, 1, 0, 0);
    b = P.t[1].clip[0].nn == 2 && P.t[1].clip[0].n[0].pitch == 67 && P.t[1].clip[0].n[1].pitch == 71 && (P.t[1].moff & 1);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    c = P.t[1].clip[0].nn == 2 && P.t[1].clip[0].n[0].pitch == 60 && !(P.t[1].moff & 1) && P.t[1].clip[0].len == 16;
    snprintf(why, sizeof why, "with none on: %s; TRANSPOSE +7, a bar: %d notes, %d and %d, the effect off %d; one undo: the notes back %d, the effect on %d",
             a == -1000 ? "refused" : "baked", n, P.t[1].clip[0].nn ? P.t[1].clip[0].n[0].pitch : -1, P.t[1].clip[0].nn > 1 ? P.t[1].clip[0].n[1].pitch : -1, b, c, c);
    ok("BAKE AFTER THE MIDI EFFECTS: what leaves them becomes the clip's notes, the effects switched off; one undo takes both back", a == -1000 && n == 2 && b && c, why);
    /* an ARP on a clip of one long chord: it hears the chord as held keys, as when the clip plays */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 0, 64, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 0, 67, 0, 0);
    for (i = 0; i < P.t[1].clip[0].nn; i++)
        P.t[1].clip[0].n[i].len = 16 * FD_SUB;            /* (held the whole bar) */
    mfx_add(1, MZ_ARP);
    n = C(FC_BAKE, 1, 0, 1, 1, 0, 0);
    for (i = 0; i < P.t[1].clip[0].nn; i++)
        lo = P.t[1].clip[0].n[i].pitch < lo ? P.t[1].clip[0].n[i].pitch : lo, hi = P.t[1].clip[0].n[i].pitch > hi ? P.t[1].clip[0].n[i].pitch : hi;
    d = 0;
    for (i = 0; i < P.t[1].clip[0].nn; i++)
        d += P.t[1].clip[0].n[i].step % 2 == 0;
    snprintf(why, sizeof why, "a C major chord held a bar through ARP: %d notes baked, from %d to %d, %d of them on every other step", n, lo, hi, d);
    ok("BAKE AFTER THE MIDI EFFECTS: an ARP is fed the clip's notes as held keys", n >= 6 && lo == 60 && hi >= 67 && d == n, why);
    /* an early first note: once a round, the first round's on the line (an effect hears it as the clip begins), and none at the end (812) */
    for (a = 1; a <= 2; a++) {
        const fd_clip *q = &P.t[1].clip[0];
        fresh();
        C(FC_NOTE_PUT, 1, 0, 0, 60, 110, 24), C(FC_NOTE_EDIT, 1, 0, 0, 60, 3, -12), C(FC_NOTE_PUT, 1, 0, 4, 64, 110, 24), mfx_add(1, MZ_TRANSPOSE);
        C(FC_BAKE, 1, 0, a, 1, 0, 0);
        for (i = 0, why[0] = 0; i < q->nn; i++)
            snprintf(why + strlen(why), sizeof why - strlen(why), " %d%+d/%d", q->n[i].step, q->n[i].micro, q->n[i].pitch);
        ok(a == 1 ? "BAKE AFTER THE MIDI EFFECTS: an early first note comes out once (812)" : ".. and once a round into two bars", !strcmp(why, a == 1 ? " 0+0/60 4+0/64" : " 0+0/60 4+0/64 16-12/60 20+0/64"), why);
    }
}
static void test_route_rec(void)
{
    char why[300];
    int i, n = 0, ok7 = 1, mine = 0;
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 4, 62, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 8, 64, 0, 0);
    mfx_add(1, MZ_TRANSPOSE), mfx_set(1, 0, 0, 7);      /* track 2's notes a fifth up, out of its MIDI effects */
    C(FC_ROUTE, -1, -1, 1 * 4 + 1, 2 * 4 + 0, 2, 0);    /* .. also play track 3 */
    P.t[2].clip[3].nn = 0;
    settle();
    C(FC_TRACK_CHOOSE, -1, -1, 2, 0, 0, 0);             /* track 3 chosen, recording into its fourth slot */
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), C(FC_LAUNCH, 2, 3, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(2.1, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    for (i = 0; i < P.t[2].clip[3].nn; i++, n++) {
        const fd_note *q = &P.t[2].clip[3].n[i];
        ok7 &= q->pitch == 67 || q->pitch == 69 || q->pitch == 71;
        mine += q->len > 0;
    }
    snprintf(why, sizeof why, "track 3's fourth clip holds %d notes, every one a fifth up (after track 2's TRANSPOSE): %d, each with its length: %d", n, ok7, mine == n);
    ok("one track's notes recorded by another: what leaves its MIDI effects, written as played notes", n >= 3 && ok7 && mine == n, why);
}

/* ------------------------------------------------------------------ record arm for each track (docs/mockups/arm/NOTES.md).
 * Track 2 plays a clip of three notes, routed to tracks 3 and 4; track 1 is chosen. Each is recorded into slot 4 */
static int arm_pass(void)
{
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 4, 62, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 8, 64, 0, 0);
    C(FC_ROUTE, -1, -1, 1 * 4 + 1, 2 * 4 + 0, 2, 0), C(FC_ROUTE, -1, -1, 1 * 4 + 1, 3 * 4 + 0, 2, 0);
    P.t[2].clip[3].nn = 0, P.t[3].clip[3].nn = 0;
    settle();
    return C(FC_TRACK_CHOOSE, -1, -1, 0, 0, 0, 0);
}
static void arm_run(void)
{
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0), C(FC_LAUNCH, 2, 3, 0, 0, 0, 0), C(FC_LAUNCH, 3, 3, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(2.1, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}
/* notes recorded into an item linked to a session clip: the item becomes its own first (the arranger on the Move, engine work 2: 615) */
static void test_rec_own(void)
{
    char why[600];
    static fd_tline tl0, tl1;
    static fd_clip s0, o1;
    int i0, i1, own, nn0, nno, u0, undone, redone, back;
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_LAY, 1, -1, 0, 16, 0, 0);                  /* two items of clip 1, at bar 1 and bar 3 */
    C(FC_ARR_LAY, 1, -1, 32, 16, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    settle();
    tl0 = P.t[1].tl, s0 = P.t[1].clip[0];
    nn0 = P.t[1].clip[0].nn;
    u0 = u_depth();
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.6, 0);                                       /* into the first item */
    C(FC_PAD, 1, -1, 60, 100, 0, 0);
    play(0.2, 0);
    C(FC_PAD, 1, -1, 60, 0, 0, 0);
    play(0.1, 0);
    C(FC_PAD, 1, -1, 64, 100, 0, 0);                    /* a second note in the same item: the same clip of its own */
    play(0.1, 0);
    C(FC_PAD, 1, -1, 64, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    i0 = m_arr_at(&P.t[1].tl, 0), i1 = m_arr_at(&P.t[1].tl, 32);
    own = P.t[1].tl.arr[i0].clip;
    nno = own >= FD_NC ? P.t[1].clip[own].nn : -1;
    tl1 = P.t[1].tl, o1 = own >= FD_NC ? P.t[1].clip[own] : s0;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    undone = !memcmp(&P.t[1].tl, &tl0, sizeof tl0) && !memcmp(&P.t[1].clip[0], &s0, sizeof s0) && (own < FD_NC || !P.t[1].clip[own].used);
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    redone = !memcmp(&P.t[1].tl, &tl1, sizeof tl1) && own >= FD_NC && !memcmp(&P.t[1].clip[own], &o1, sizeof o1);
    back = C(FC_ARR_EDIT, 1, -1, 0, 7, 0, 0);           /* linked again: its session clip is still there */
    snprintf(why, sizeof why, "the first item plays %d with %d notes; the session clip %d notes (was %d); the item at bar 3 plays %d; steps %d; undone exactly %d, redone exactly %d; LINK again %d",
             own, nno, P.t[1].clip[0].nn, nn0, P.t[1].tl.arr[i1].clip, u_depth() - u0, undone, redone, back);
    ok("notes recorded into a linked item: the item becomes its own first, the notes in its own clip, the session clip and the other item untouched; one step of undo, exact both ways",
       own >= FD_NC && nno == nn0 + 2 && P.t[1].clip[0].nn == nn0 && i1 >= 0 && P.t[1].tl.arr[i1].clip == 0 && undone && redone && back >= 0, why);
}
/* notes recorded onto the timeline where it is empty (REC_TL; the arranger on the Move, engine work 1: 616) */
static void until16(int pos)                            /* play until the arrangement's playhead is on sixteenth pos */
{
    int i;
    for (i = 0; i < 20000 && Q.apos != pos; i++)
        play(128.0 / FD_SR, 0);
}
static int item_at(int t, int pos, int *len)
{
    const int i = m_arr_at(&P.t[t].tl, pos);
    if (i < 0)
        return *len = 0, -1;
    *len = (int)P.t[t].tl.arr[i].len;
    return (int)P.t[t].tl.arr[i].at == pos ? P.t[t].tl.arr[i].clip : -2;
}
static void rtl_fresh(void)
{
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    settle();
}
static void test_rec_tl(void)
{
    char why[900];
    static fd_tline tl0, tl1;
    static fd_clip c1;
    int cl, na_wait, it, len, nn, u0, ex, rec, cut, len2, it2, l3, recoff, l4, it4, waited, l5, it5, rec5;
    /* while playing: from the next bar, a bar at a time, the bars begun; one step of undo, exact */
    rtl_fresh();
    C(FC_ARR_LAY, 1, -1, 48, 32, 0, 0);                 /* an item at bar 4, to be grown over */
    tl0 = P.t[1].tl;
    u0 = u_depth();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    cl = C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    na_wait = P.t[1].tl.na;
    until16(20);
    C(FC_PAD, 1, -1, 60, 100, 0, 0);
    play(0.1, 0);
    C(FC_PAD, 1, -1, 60, 0, 0, 0);
    until16(52);                                        /* into bar 4: grown over the item there */
    rec = Q.rec;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    it = item_at(1, 16, &len);
    it2 = item_at(1, 64, &len2);
    nn = cl >= 0 ? P.t[1].clip[cl].nn : -1;
    tl1 = P.t[1].tl, c1 = P.t[1].clip[cl < 0 ? 0 : cl];
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    ex = !memcmp(&P.t[1].tl, &tl0, sizeof tl0) && !P.t[1].clip[cl < 0 ? 0 : cl].used;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    ex = ex && !memcmp(&P.t[1].tl, &tl1, sizeof tl1) && !memcmp(&P.t[1].clip[cl < 0 ? 0 : cl], &c1, sizeof c1);
    snprintf(why, sizeof why, "slot %d; items while it waited %d (1); from 16: clip %d, %d long (48: bars 2 to 4 begun), %s, %d steps, %d notes; the item it grew over now from 64, %d long (16); Record was %d; steps %d; undone and redone exactly %d",
             cl, na_wait, it, len, cl >= 0 ? P.t[1].clip[cl].name : "-", cl >= 0 ? P.t[1].clip[cl].len : 0, nn, len2, rec, u_depth() - u0, ex);
    ok("REC_TL: a new clip of the timeline's own from the next bar, a bar longer as each bar begins, what it grows over giving way; the note in it; one step of undo, exact both ways",
       cl == FD_NC && na_wait == 1 && it == FD_NC && len == 48 && !strcmp(P.t[1].clip[FD_NC].name, "CLIP 17") && P.t[1].clip[FD_NC].len == 48 && nn == 1 && it2 == 0 && len2 == 16 && rec && ex, why);
    /* RECORD 2: at its own next bar line, Record off there */
    rtl_fresh();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(2);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    until16(20);
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    until16(30);
    cut = Q.rec;
    until16(36);
    item_at(1, 16, &l3);
    recoff = Q.rec;
    /* the loop's end ends it; with the clock stopped it starts the clock, from the playhead */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    rtl_fresh();
    C(FC_ARR_LOOP, -1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    until16(64 - 1);
    until16(2);                                         /* round the loop */
    it4 = item_at(1, 16, &l4);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    rtl_fresh();
    C(FC_ARR_SEEK, -1, -1, 8, 0, 1, 0);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    waited = Q.playing && Q.rec;
    until16(30);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    it5 = item_at(1, 8, &l5);
    rec5 = Q.rec;
    snprintf(why, sizeof why, "RECORD 2 at 20: Record on at 30 %d, off at 36 %d; its item %d long (16); the loop's end: clip %d, %d long (48), Record %d; stopped: started %d, from 8: clip %d, %d long (32), Record after the stop %d",
             cut, recoff, l3, it4, l4, Q.rec, waited, it5, l5, rec5);
    ok("REC_TL: RECORD 2 ends it on its next bar line; the loop's end ends it, Record with it; with the clock stopped it starts the clock and records from the playhead; a stop ends it",
       cut && !recoff && l3 == 16 && it4 == FD_NC && l4 == 48 && waited && it5 == FD_NC && l5 == 32 && !rec5, why);
    /* a jump that waited (611) ends it where it lands, Record with it, as a plain move of the playhead does at once */
    rtl_fresh();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    until16(20);
    C(FC_ARR_SEEK, -1, -1, 160, 1, 1, 0);
    cut = Q.rec && q_rtl_track() == 1;
    until16(162);
    recoff = Q.rec, waited = q_rtl_track();
    it = item_at(1, 16, &len);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "while the jump waits it records %d; landed: Record %d, recording on track %d; its item clip %d, %d long (16)", cut, recoff, waited, it, len);
    ok("REC_TL: a jump that waited ends it where it lands, Record with it", cut && !recoff && waited == -1 && it == FD_NC && len == 16, why);
    /* ended before it began: nothing of it; sixteen bars: full, Record off; refusals */
    rtl_fresh();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    until16(24);
    it = P.t[1].tl.na, nn = P.t[1].clip[FD_NC].used;
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    until16(32 + 256 + 8);                              /* (it began at bar 3) */
    it2 = item_at(1, 32, &len2);
    rec = Q.rec;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "ended before it began: items %d, slot used %d; full: clip %d, %d long (256), Record %d; refused: a return %d, an audio track %d",
             it, nn, it2, len2, rec, C(FC_REC_TL, FD_NT, -1, 0, 0, 0, 0), (C(FC_TRACK_TYPE, 6, -1, TY_AUDIO, 0, 0, 0), C(FC_REC_TL, 6, -1, 0, 0, 0, 0)));
    ok("REC_TL: ended before it began, nothing of it; at sixteen bars full, Record off; refused on a return and an audio track",
       it == 0 && !nn && it2 == FD_NC && len2 == 256 && !rec && C(FC_REC_TL, FD_NT, -1, 0, 0, 0, 0) == -1000 && C(FC_REC_TL, 6, -1, 0, 0, 0, 0) == -1000, why);
}
/* a REC_TL ended before it began leaves no step of undo; a full row; notes that found no room, told once a pass (617) */
float *w_state(void);
static void test_rec_lost(void)
{
    char why[900];
    static fd_tline tl0;
    static fd_clip s0;
    int i, d0, d1, d2, r0, r1, same, new0, new1, rtl0, rtl1, d3, n0, n1, n2, n3, bits, laid, nn, k;
    rtl_fresh();
    C(FC_ARR_NEW, 1, -1, 160, 16, 0, 0);
    C(FC_ARR_NEW, 1, -1, 192, 16, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    tl0 = P.t[1].tl, d0 = u_depth(), r0 = u_redo_depth();
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    until16(20);
    d1 = u_depth(), r1 = u_redo_depth(), same = !memcmp(&P.t[1].tl, &tl0, sizeof tl0);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    until16(36);
    d2 = u_depth();                                     /* begun: its two steps, joined */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    same += !memcmp(&P.t[1].tl, &tl0, sizeof tl0);
    snprintf(why, sizeof why, "ended before it began: steps %d then %d, to redo %d then %d; begun: %d; the timeline as it was %d of 2", d0, d1, r0, r1, d2, same);
    ok("REC_TL ended before it began leaves no step of undo, and what could be redone still can; begun, one undo takes it out", d1 == d0 && r0 == 1 && r1 == 1 && d2 == d0 + 2 && same == 2, why);
    /* a row that holds its 64 items: refused, nothing changed, unless what is laid covers one whole */
    rtl_fresh();
    for (i = 0; i < 64; i++)
        C(FC_ARR_LAY, 1, -1, 64 + i * 16, 16, 0, 0);
    tl0 = P.t[1].tl;
    new0 = C(FC_ARR_NEW, 1, -1, 0, 16, 0, 0);
    rtl0 = C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    same = !memcmp(&P.t[1].tl, &tl0, sizeof tl0) && !Q.rec && !Q.playing;
    new1 = C(FC_ARR_NEW, 1, -1, 64, 16, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 80, 0, 1, 0);
    rtl1 = C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    laid = item_at(1, 80, &k);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "in an empty place: ARR_NEW %d, REC_TL %d, nothing changed %d; over an item: ARR_NEW %d, REC_TL %d, its item plays clip %d", new0, rtl0, same, new1, rtl1, laid);
    ok("a row with all its 64 items: ARR_NEW and REC_TL refused where nothing gives way, taken over an item they cover", new0 == -1000 && rtl0 == -1000 && same && new1 == FD_NC && rtl1 == FD_NC + 1 && laid == rtl1, why);
    /* the row filled while REC_TL waits: nothing of it, and that is told */
    rtl_fresh();
    n0 = q_rec_lost();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    for (i = 0; i < 64; i++)
        C(FC_ARR_LAY, 1, -1, 64 + i * 16, 16, 0, 0);
    d0 = u_depth();
    until16(20);
    n1 = q_rec_lost(), d3 = u_depth() == d0 && q_rtl_track() == -1 && P.t[1].na == 64;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a linked item with no slot for its own copy (every slot marked by hand): no note written, told once a pass, and to the page */
    rtl_fresh();
    C(FC_ARR_LAY, 1, -1, 0, 64, 0, 0);
    s0 = P.t[1].clip[0];
    for (i = FD_NC; i < FD_NCA; i++)
        P.t[1].clip[i].used = 1;
    for (k = 0; k < 2; k++) {
        C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        for (i = 0; i < 3; i++)
            play(0.15, 0), C(FC_PAD, 1, -1, 60 + i, 100, 0, 0), play(0.1, 0), C(FC_PAD, 1, -1, 60 + i, 0, 0, 0);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        if (!k)
            n2 = q_rec_lost();
    }
    n3 = q_rec_lost(), nn = memcmp(&P.t[1].clip[0], &s0, sizeof s0) == 0;
    bits = (int)w_state()[8] >> 20 & 7;
    snprintf(why, sizeof why, "told %d; the row filled while it waited %d, nothing laid %d; a pass of three notes %d, another %d; the session clip untouched %d; the page's bits %d", n0, n1, d3, n2, n3, nn, bits);
    ok("notes that found no room for a clip of their own are not written and are told once a Record pass, to the Move and the page", n1 == n0 + 1 && d3 && n2 == n1 + 1 && n3 == n2 + 1 && nn && bits == (n3 & 7), why);
}
float *w_state(void);
/* a REC_TL that waits, and what happens to its track, its bar and its slot meanwhile (beta 26: 681 to 683) */
static int rtl_wait(int from)                           /* playing, REC_TL asked for on track 2 at sixteenth `from`: the times told so far */
{
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(from);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
    return q_rec_lost();
}
static void test_rec_wait(void)
{
    char why[900];
    static fd_tline tl0, tl1;
    static fd_clip c1;
    int i, k, n0, d0, r0, bad = 0, len, it, told, on, ex, cl, key;
    char *det = why;
    size_t nd = sizeof why;
    /* 681: its track taken to its session: nothing of it, no step, told */
    for (k = 0; k < 3; k++) {
        int w;
        rtl_fresh();
        C(FC_ARR_NEW, 1, -1, 160, 16, 0, 0);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);                 /* (something to redo) */
        n0 = rtl_wait(4), d0 = u_depth(), r0 = u_redo_depth(), tl0 = P.t[1].tl;
        if (k == 0)
            C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
        else if (k == 1)
            C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
        else
            C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0);
        until16(20);
        told = q_rec_lost() - n0, ex = !memcmp(&tl0, &P.t[1].tl, sizeof tl0);
        w = snprintf(det, nd, "%s: items as they were %d, its slot in use %d, steps %d (0), to redo %d (%d), told %d (1), waiting on %d (-1), Record %d; ", k == 0 ? "ARR_MODE 0" : k == 1 ? "LAUNCH" : "STOP_ALL",
                     ex, P.t[1].clip[FD_NC].used, u_depth() - d0, u_redo_depth(), r0, told, q_rtl_track(), Q.rec);
        det += w, nd -= (size_t)w;
        bad += !(ex && !P.t[1].clip[FD_NC].used && u_depth() == d0 && u_redo_depth() == r0 && told == 1 && q_rec_lost_why() == RL_SESSION && ((int)w_state()[15] >> 12) == RL_SESSION && q_rtl_track() == -1 && Q.rec);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    ok("a REC_TL that waits, its track taken to its session (ARR_MODE, a launch, STOP_ALL): nothing laid, no step of undo, what could be redone still can, told once, Record as it is", !bad, why);
    /* 682: its bar can no longer come: ended there and told, and it does not begin later by itself */
    rtl_fresh();
    for (i = 0, key = 0; i < 12; i++)
        key |= (m_in_scale(60 + i) != 0) << i;
    n0 = rtl_wait(4), d0 = u_depth();                   /* (for bar 2, sixteenth 16) */
    C(FC_ARR_LOOP, -1, -1, 0, 12, 1, 0);                /* a loop that ends before it */
    until16(6);
    told = q_rec_lost() - n0, on = q_rtl_track();
    C(FC_ARR_LOOP, -1, -1, 0, 0, 0, 0);
    until16(20);
    it = P.t[1].tl.na;
    bad = !(told == 1 && on == -1 && it == 0 && u_depth() == d0 && Q.rec && q_rec_lost() == n0 + 1 && q_rec_lost_why() == RL_LOOP && ((int)w_state()[15] >> 12) == RL_LOOP && ((int)w_state()[15] & 4095) == key);
    C(FC_REC_TL, 1, -1, 0, 0, 0, 0);                    /* asked for again in the same pass, and lost another way: told again, and why */
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    until16(36);
    bad += !(q_rec_lost() == n0 + 2 && q_rec_lost_why() == RL_SESSION && Q.rec);
    det = why, nd = sizeof why;
    i = snprintf(det, nd, "a loop in front of it: told %d (1), waiting on %d (-1); the loop off again: items %d (0), steps %d; ", told, on, it, u_depth() - d0);
    det += i, nd -= (size_t)i;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    rtl_fresh();
    C(FC_ARR_LOOP, -1, -1, 0, 24, 1, 0);
    n0 = rtl_wait(20), d0 = u_depth();                  /* (for the loop's first bar, round its end at 24) */
    C(FC_ARR_LOOP, -1, -1, 32, 16, 1, 0);               /* the loop round another place: 0 does not come again */
    until16(22);
    told = q_rec_lost() - n0, on = q_rtl_track();
    until16(34);
    C(FC_ARR_LOOP, -1, -1, 0, 48, 1, 0);
    until16(4);
    it = P.t[1].tl.na;
    bad += !(told == 1 && on == -1 && it == 0 && u_depth() == d0 && q_rec_lost() == n0 + 1);
    i = snprintf(det, nd, "the loop taken elsewhere: told %d (1), waiting on %d (-1); brought back and gone round: items %d (0); ", told, on, it);
    det += i, nd -= (size_t)i;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. and where the bar still comes, it begins there: a loop set after it, round it, or its own loop made longer */
    for (k = 0; k < 3; k++) {
        const int at = k == 2 ? 0 : 16;
        rtl_fresh();
        if (k == 2)
            C(FC_ARR_LOOP, -1, -1, 0, 24, 1, 0);
        n0 = rtl_wait(k == 2 ? 20 : 4);
        C(FC_ARR_LOOP, -1, -1, k == 0 ? 32 : k == 1 ? 8 : 0, k == 0 ? 16 : k == 1 ? 40 : 32, 1, 0);
        until16(at + 4);
        it = item_at(1, at, &len);
        bad += !(it == FD_NC && len == 16 && q_rec_lost() == n0 && q_rtl_track() == 1);
        i = snprintf(det, nd, "%s: at %d clip %d (16); ", k == 0 ? "a loop after it" : k == 1 ? "a loop round it" : "its loop longer", at, it);
        det += i, nd -= (size_t)i;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    ok("a REC_TL that waits, its bar gone from the playhead's way (the loop set in front of it, or taken elsewhere): it ends there, told once, and does not begin later; where the bar still comes, it begins", !bad, why);
    /* 683: its slot taken while it waits: another free one; only a full track is no room */
    rtl_fresh();
    n0 = rtl_wait(4);
    cl = C(FC_ARR_NEW, 1, -1, 160, 16, 0, 0);
    tl0 = P.t[1].tl, d0 = u_depth();
    until16(20);
    it = item_at(1, 16, &len), told = q_rec_lost() - n0, on = q_rtl_clip();
    C(FC_PAD, 1, -1, 60, 100, 0, 0);
    play(0.1, 0);
    C(FC_PAD, 1, -1, 60, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    tl1 = P.t[1].tl, c1 = P.t[1].clip[FD_NC + 1];
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    ex = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && P.t[1].clip[FD_NC].used && !P.t[1].clip[FD_NC + 1].used;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    ex = ex && !memcmp(&tl1, &P.t[1].tl, sizeof tl1) && !memcmp(&c1, &P.t[1].clip[FD_NC + 1], sizeof c1);
    bad = !(cl == FD_NC && it == FD_NC + 1 && on == FD_NC + 1 && len == 16 && !told && c1.nn == 1 && !strcmp(c1.name, "CLIP 18") && ex);
    det = why, nd = sizeof why;
    i = snprintf(det, nd, "ARR_NEW took slot %d (16); it took %d (17), %d long, called %s, %d notes, told %d (0); undone and redone exactly %d; ", cl, it, len, c1.name, c1.nn, told, ex);
    det += i, nd -= (size_t)i;
    rtl_fresh();
    n0 = rtl_wait(4), d0 = u_depth();
    for (i = FD_NC; i < FD_NCA; i++)
        P.t[1].clip[i].used = 1;                        /* (every slot marked by hand: no command can, 617) */
    until16(20);
    told = q_rec_lost() - n0;
    bad += !(P.t[1].tl.na == 0 && told == 1 && q_rec_lost_why() == RL_ROOM && (int)w_state()[15] < 4096 && q_rtl_track() == -1 && u_depth() == d0);
    snprintf(det, nd, "a full track: items %d (0), told %d (1)", P.t[1].tl.na, told);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    ok("a REC_TL that waits, its slot taken by another clip: it takes the next free one, one step of undo, exact; a track with none free: nothing laid, and told", !bad, why);
}
/* undone while it records, and played and turned on before the track has stopped (687) */
static int owns(int t)                                  /* the timeline's own slots of track t in use */
{
    int c, n = 0;
    for (c = FD_NC; c < FD_NCA; c++)
        n += P.t[t].clip[c].used != 0;
    return n;
}
static void test_rec_undone(void)
{
    char why[700], *det = why;
    size_t nd = sizeof why;
    int k, bad = 0;
    for (k = 0; k < 6; k++) {                           /* a note (k 0, 3), a knob (1, 4), a pad of a kit's own and its knob by its device (2, 5); at once, and after a stretch */
        const int kit = k % 3 == 2;
        static fd_tline tl0;
        static fd_clip was;
        fd_reply r;
        float heard = 0;
        int n0, n1, n2, d0, d1, r0, r1, stands, i, clip, same, turned;
        uint32_t in;
        rtl_fresh();
        if (kit)
            C(FC_TRACK_TYPE, 1, -1, TY_KIT, 0, 0, 0);
        C(FC_ARR_NEW, 1, -1, 160, 16, 0, 0);
        tl0 = P.t[1].tl, n0 = owns(1);
        rtl_wait(4);
        until16(20);
        C(FC_PAD, 1, -1, kit ? 36 : 60, 100, 0, 0);
        play(0.1, 0);
        C(FC_PAD, 1, -1, kit ? 36 : 60, 0, 0, 0);
        until16(34);
        n1 = owns(1);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        if (k >= 3)
            play(0.1, 0);
        clip = Q.tr[1].clip, was = P.t[1].clip[FD_NC + 1], d0 = u_depth(), r0 = u_redo_depth();
        in = kit ? P.t[1].slot[0].sid : 0;
        if (k % 3 != 1) {
            C(FC_PAD, 1, -1, kit ? 36 : 64, 100, 0, 0);
            heard = listen(0.05, 0);
            C(FC_PAD, 1, -1, kit ? 36 : 64, 0, 0, 0);
        }
        turned = 1;
        if (k % 3) {
            const fd_cmd kn = { FC_PARAM_SET, 0, 0, 1, -1, DV_SOUND, (int16_t)(kit ? 0 : -1), 0, -1, (int32_t)in, 0.73f };
            turned = fd_cmd_apply(&kn, 0, 0, &r) && r.result != 2;      /* (2: recorded as a lock) */
        }
        n2 = owns(1), d1 = u_depth(), r1 = u_redo_depth();
        same = !memcmp(&was, &P.t[1].clip[FD_NC + 1], sizeof was);
        until16(60);
        stands = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && owns(1) == n0 && q_rtl_track() == -1;
        C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        i = owns(1) == n1;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        bad += !(clip == FD_NC + 1 && n0 == 1 && n1 == 2 && n2 == 1 && same && turned && stands && i && d1 == d0 && r1 == r0 && (k % 3 == 1 || kit || heard > 0.005f));
        i = snprintf(det, nd, "%d: on slot %d, own slots %d, %d, after %d (1), as it was %d, no lock %d, as loud as %.3f, steps %d to %d, redone %d; ", k, clip, n0, n1, n2, same, turned, (double)heard, d0, d1, i);
        det += i, nd -= (size_t)i;
    }
    ok("REC_TL undone, and a note played or a knob turned before its track has stopped: heard, and written nowhere; the same own slots in use as before the recording, and the redo is whole", !bad, why);
}
/* what else can happen while REC_TL records, or a jump waits (beta 26: 686) */
static void opened(void)                                /* this project written out and opened again, as a client opens one */
{
    size_t n = 0;
    char *txt = st_to_text(&P, &n);
    fd_reply r;
    const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_cmd_apply(&kk, (const uint8_t *)txt, (int)n, &r);
    free(txt);
}
static void test_tl_meanwhile(void)
{
    char why[900];
    static fd_tline tl0, tl1;
    static fd_clip c0, c1;
    int k, bad = 0, it, len, n0, d0, wait, at, a, b, c, d, i, na;
    char *det = why;
    size_t nd = sizeof why;
    /* undo while it records: the item and its clip gone, it ends, and nothing of it comes back by itself; a redo gives what there was */
    rtl_fresh();
    C(FC_ARR_NEW, 1, -1, 160, 16, 0, 0);
    tl0 = P.t[1].tl, d0 = u_depth();
    n0 = rtl_wait(4);
    until16(20);
    C(FC_PAD, 1, -1, 60, 100, 0, 0);
    play(0.1, 0);
    C(FC_PAD, 1, -1, 60, 0, 0, 0);
    until16(36);
    tl1 = P.t[1].tl, c1 = P.t[1].clip[FD_NC + 1];
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && !P.t[1].clip[FD_NC + 1].used;
    until16(50);                                        /* (its track has stopped, at its launch time) */
    C(FC_PAD, 1, -1, 64, 100, 0, 0);                    /* (played on: it lands nowhere) */
    play(0.1, 0);
    C(FC_PAD, 1, -1, 64, 0, 0, 0);
    until16(70);
    b = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && !P.t[1].clip[FD_NC + 1].used && q_rtl_track() == -1;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    c = !memcmp(&tl1, &P.t[1].tl, sizeof tl1) && !memcmp(&c1, &P.t[1].clip[FD_NC + 1], sizeof c1);
    until16(100);
    d = !memcmp(&tl1, &P.t[1].tl, sizeof tl1);
    snprintf(why, sizeof why, "undone at 36: as it was %d; a note played on and two bars more: still %d; redone: as it was recorded %d, and it grows no more %d; steps %d; told %d", a, b, c, d, u_depth() - d0, q_rec_lost() - n0);
    ok("REC_TL undone while it records: its item and clip gone at once, it ends and nothing comes back by itself; a redo gives what was recorded, exactly", a && b && c && d && c1.nn == 1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a project opened while it waits (k 0) and while it records (k 1): the one opened is as it was written, and stays so */
    for (k = 0; k < 2; k++) {
        rtl_fresh();
        n0 = rtl_wait(4);
        if (k)
            until16(20);
        opened();
        a = q_rtl_track(), b = Q.rec, c = Q.playing;
        tl0 = P.t[1].tl, c0 = P.t[1].clip[FD_NC], d0 = u_depth();
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        until16(40);
        d = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && !memcmp(&c0, &P.t[1].clip[FD_NC], sizeof c0) && u_depth() == d0;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        bad += !(a == -1 && !b && !c && d && tl0.na == k && q_rec_lost() == n0);
        i = snprintf(det, nd, "%s: recording on %d (-1), Record %d, playing %d, items %d (%d); played on, unchanged %d; ", k ? "while it recorded" : "while it waited", a, b, c, tl0.na, k, d);
        det += i, nd -= (size_t)i;
    }
    ok("a project opened while REC_TL waits, and while it records: the recording is forgotten, Record off, and nothing is laid in the one opened", !bad, why);
    /* the clips ARR_NEW and REC_TL make, saved and opened again: the same text, the same names, lengths, items and notes */
    rtl_fresh();
    C(FC_ARR_NEW, 1, -1, 160, 48, 0, 0);
    C(FC_ARR_NEW, FD_NT, -1, 32, 16, 0, 0);
    rtl_wait(4);
    until16(20);
    C(FC_PAD, 1, -1, 60, 100, 0, 0);
    play(0.1, 0);
    C(FC_PAD, 1, -1, 60, 0, 0, 0);
    until16(36);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    tl0 = P.t[1].tl, c0 = P.t[1].clip[FD_NC], c1 = P.t[1].clip[FD_NC + 1], tl1 = P.stl[0];
    {
        size_t m = 0;
        char *t0 = st_to_text(&P, &m), *t1;
        opened();
        t1 = st_to_text(&P, &m);
        a = !strcmp(t0, t1);
        free(t0), free(t1);
    }
    b = !memcmp(&tl0, &P.t[1].tl, sizeof tl0) && !memcmp(&tl1, &P.stl[0], sizeof tl1);
    c = !memcmp(&c0, &P.t[1].clip[FD_NC], sizeof c0) && !memcmp(&c1, &P.t[1].clip[FD_NC + 1], sizeof c1);
    it = item_at(1, 16, &len), na = P.t[1].tl.na;
    i = C(FC_ARR_NEW, 1, -1, 300, 16, 0, 0);
    snprintf(why, sizeof why, "the same text %d; timelines the same %d, clips the same %d; %s and %s, %d notes; from 16: clip %d, %d long; %d items; the next is %s", a, b, c, P.t[1].clip[FD_NC].name, P.t[1].clip[FD_NC + 1].name,
             c1.nn, it, len, na, i >= 0 ? P.t[1].clip[i].name : "-");
    ok("a project with an ARR_NEW clip, a return's too, and a REC_TL clip, saved and opened again: the same", a && b && c && c1.nn == 1 && it == FD_NC + 1 && len == 32 && i == FD_NC + 2 && !strcmp(P.t[1].clip[FD_NC + 2].name, "CLIP 19"), why);
    /* a jump that waits: a second in its place, the loop switched under it, a project opened */
    fresh();
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_ARR_SEEK, -1, -1, 64, 1, 1, 0);
    until16(8);
    C(FC_ARR_SEEK, -1, -1, 128, 1, 1, 0);
    wait = q_arr_jump_wait(&at);
    until16(15);
    play(0.2, 0);
    a = Q.apos, b = q_arr_jump_wait(0);
    snprintf(why, sizeof why, "waits %d for %d (128); past the line at %d (128), waits %d", wait, at, a, b);
    ok("a jump that waits, and a second: the second in its place, on the same line, and once", wait == 1 && at == 128 && a >= 128 && a < 131 && !b, why);
    det = why, nd = sizeof why, bad = 0;
    for (k = 0; k < 3; k++) {                           /* the loop on in front of the line, on round the place it goes to, or off */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        fresh();
        C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
        C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
        if (k == 2)
            C(FC_ARR_LOOP, -1, -1, 0, 8, 1, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        until16(4);
        C(FC_ARR_SEEK, -1, -1, 64, 1, 1, 0);
        C(FC_ARR_LOOP, -1, -1, k == 1 ? 64 : 0, k == 0 ? 8 : k == 1 ? 4 : 0, 1, 0);
        play(1.4, 0);                                   /* (from 0.5 s to 1.9: the line is at 2) */
        a = Q.apos;
        play(0.2, 0);
        b = Q.apos;
        play(0.5, 0);
        c = Q.apos;
        d = k == 0 ? a < 8 : a >= 12 && a < 16;
        bad += !(d && b >= 64 && b < 66 && (k == 1 ? c >= 64 && c < 68 : c >= 68 && c < 71) && !q_arr_jump_wait(0));
        i = snprintf(det, nd, "%s: before the line %d, past it %d (64), half a second on %d; ", k == 0 ? "a loop of 0 to 8 set" : k == 1 ? "a loop of 64 to 68 set" : "the loop off", a, b, c);
        det += i, nd -= (size_t)i;
    }
    ok("a jump that waits, the loop switched under it: the loop plays until the line, and the jump lands on it all the same", !bad, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    fresh();
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    until16(4);
    C(FC_ARR_SEEK, -1, -1, 64, 1, 1, 0);
    opened();
    a = q_arr_jump_wait(0), b = Q.apos;
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(2.2, 0);
    snprintf(why, sizeof why, "opened: waits %d (0), the playhead at %d (0); played on past the line: %d (17)", a, b, Q.apos);
    ok("a jump that waits, a project opened: it is the other project's, and is forgotten", !a && b == 0 && Q.apos >= 16 && Q.apos < 20, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}
static void test_arm(void)
{
    char why[600];
    int none3, none4, one3, one4, both3, both4, u3, u4, r3, r4, aud, res, keep1, old1, chosen1, two;
    char *txt, *at;
    size_t tn = 0;
    const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    /* no arm but the chosen track's: tracks 3 and 4 write nothing (as before) */
    arm_pass();
    arm_run();
    none3 = P.t[2].clip[3].nn, none4 = P.t[3].clip[3].nn;
    /* track 3 armed as well: it writes what reaches it, track 4 still nothing */
    arm_pass();
    res = C(FC_TRACK_ARM, 2, -1, 1, 0, 0, 0);
    arm_run();
    one3 = P.t[2].clip[3].nn, one4 = P.t[3].clip[3].nn;
    /* tracks 3 and 4 armed: both write; one undo takes both back, one redo brings both */
    arm_pass();
    C(FC_TRACK_ARM, 2, -1, 1, 0, 0, 0), C(FC_TRACK_ARM, 3, -1, 1, 0, 0, 0);
    arm_run();
    both3 = P.t[2].clip[3].nn, both4 = P.t[3].clip[3].nn;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    u3 = P.t[2].clip[3].nn, u4 = P.t[3].clip[3].nn;
    two = !strcmp(u_was_what, "RECORD");
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    r3 = P.t[2].clip[3].nn, r4 = P.t[3].clip[3].nn;
    /* the arm stays when another track is chosen; taken off with a 0 */
    C(FC_TRACK_CHOOSE, -1, -1, 5, 0, 0, 0);
    chosen1 = q_armed(2) && q_armed(3) && q_armed(5) && !q_armed(0);
    C(FC_TRACK_ARM, 3, -1, 0, 0, 0, 0);
    chosen1 &= !q_armed(3) && q_armed(2);
    /* an audio track is not armed as well */
    C(FC_TRACK_TYPE, 6, -1, TY_AUDIO, 0, 0, 0);
    aud = C(FC_TRACK_ARM, 6, -1, 1, 0, 0, 0);
    /* kept with the project; a file without it opens with none but the chosen track */
    txt = st_to_text(&P, &tn);
    P.arm = 0;
    fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
    keep1 = P.arm;
    if ((at = strstr(txt, "\"arm\":4,")))
        memmove(at, at + 8, strlen(at + 8) + 1);
    fd_cmd_apply(&kk, (const uint8_t *)txt, (int)strlen(txt), &r);
    old1 = P.arm;
    free(txt);
    snprintf(why, sizeof why, "notes written into tracks 3 and 4, chosen track only: %d and %d; track 3 armed as well (result %d): %d and %d; both armed: %d and %d, "
             "one undo (named %s): %d and %d, one redo: %d and %d; arms kept when track 6 is chosen and one taken off: %d; an audio track: %s; "
             "saved and read back: %d; a file without it: %d",
             none3, none4, res, one3, one4, both3, both4, u_was_what, u3, u4, r3, r4, chosen1, aud == -1000 ? "refused" : "armed", keep1, old1);
    ok("RECORD ARM: every armed track writes what reaches it; the rest nothing; one pass, one undo; kept with the project",
       none3 == 0 && none4 == 0 && res == 4 && one3 >= 3 && one4 == 0 && both3 >= 3 && both4 >= 3 && u3 == 0 && u4 == 0 && two && r3 == both3 && r4 == both4
       && chosen1 && aud == -1000 && at && keep1 == 4 && old1 == 0, why);
}

/* ------------------------------------------------------------------ a scene row taken out while the transport runs (BETA-18-REVIEW-2 R4,
 * docs/M0-AUDIT.md 307): a return's clip of that row that plays stops at once, as a track's does, and does not go on as the clip that moved
 * up; a clip of that row only waiting to start, on a return or a track, waits no more, and the clip of another row that plays goes on */
/* a scene row taken out or put in while the arrangement plays a track's own clip (16 and up, the timeline's, no row's): its play head stays
 * on that clip and plays on (BETA-18-REVIEW-3 U4, docs/M0-AUDIT.md 327) */
static int own_playing(void)                            /* track 2: clip 1 a note, four bars of it on the timeline made its own, the arrangement playing */
{
    int own;
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    settle();
    P.t[1].na = 0;
    C(FC_ARR_LAY, 1, -1, 0, 64, 0, 0);
    own = C(FC_ARR_EDIT, 1, -1, 0, 6, 0, 0);
    ladder(0);
    return own;
}
static void test_row_own(void)
{
    char why[400];
    int own, a0, a1, a2, b0, b1, b2, g1, ca1, cb1;
    own = own_playing();
    a0 = own >= FD_NC && Q.tr[1].clip == own;
    C(FC_SCENE_OP, -1, -1, 0, 3, 0, 0);                 /* scene 1 deleted */
    ca1 = Q.tr[1].clip, a1 = ca1 == own;
    play(0.5, 0);
    a2 = Q.tr[1].clip == own;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.1, 0);
    own = own_playing();
    b0 = Q.tr[1].clip == own;
    C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);                 /* a scene put in under scene 1 */
    cb1 = Q.tr[1].clip, b1 = cb1 == own;
    play(0.5, 0);
    b2 = Q.tr[1].clip == own;
    Q.tr[1].queued = (int8_t)own;                       /* (a guard: an own clip waiting, set by hand; the arrangement never makes one wait) */
    C(FC_SCENE_OP, -1, -1, 0, 3, 0, 0);
    g1 = Q.tr[1].queued == own;
    Q.tr[1].queued = -1;
    snprintf(why, sizeof why, "own clip %d playing: %d; scene 1 deleted: plays %d, still 0.5 s on: %d; again, a scene put in under scene 1: plays %d, "
             "still 0.5 s on: %d; an own clip waiting (set by hand), a scene deleted: still waits: %d", own + 1, a0, ca1 + 1, a2, cb1 + 1, b2, g1);
    ok("a scene row taken out or put in leaves a track's play head on its own timeline clip, and an own clip waiting", a0 && a1 && a2 && b0 && b1 && b2 && g1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    play(0.1, 0);
}
/* INSERT A SCENE undone while a track and a return play the row put in (Record on, their empty clips started): both stop, never playing the
 * next row's clip that moves up into its place (BETA-18-REVIEW-3 V1, docs/M0-AUDIT.md 329) */
static void test_row_undo_insert(void)
{
    char why[300];
    uint32_t fb;
    int a1, a2, ct, cs;
    fresh();
    fb = P.id_fx[0];
    C(FC_PARAM_SET, FD_NT, 1, 1, 0, (int)fb, 0.7f), P.sclip[0][1].used = 1;     /* return A: a clip in row 2, a lock */
    C(FC_NOTE_TOGGLE, 0, 1, 0, 48, 0, 0);               /* track 1: one in row 2 */
    C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);                 /* INSERT A SCENE under scene 1: row 2 empty, theirs row 3 now */
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 0, 1, 1, 0, 0, 0), C(FC_LAUNCH, FD_NT, 1, 1, 0, 0, 0);     /* the empty slots of the new row chosen and started */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.5, 0);
    a1 = Q.tr[0].clip == 1 && Q.sx[0].clip == 1;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);                     /* the scene taken out again */
    ct = Q.tr[0].clip, cs = Q.sx[0].clip;
    play(0.5, 0);
    a2 = ct == -1 && cs == -1 && Q.tr[0].clip == -1 && Q.sx[0].clip == -1;
    snprintf(why, sizeof why, "the new row's slots playing: %s; undone: track 1 plays %d, return A plays %d (0 none); 0.5 s on: %d, %d",
             a1 ? "yes" : "NO", ct + 1, cs + 1, Q.tr[0].clip + 1, Q.sx[0].clip + 1);
    ok("INSERT A SCENE undone stops what played the row taken out, a track's and a return's", a1 && a2, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);
}
/* a row deleted under a playing clip while a clip of another row waits to start: the playing one stops, the waiting one still starts at
 * its time, a track's and a return's (BETA-18-REVIEW-3 V2, docs/M0-AUDIT.md 330) */
static void test_row_delete_wait(void)
{
    char why[300];
    uint32_t fb;
    int b1, b2, b3;
    fresh();
    fb = P.id_fx[0];
    C(FC_PARAM_SET, FD_NT, 0, 1, 0, (int)fb, 0.3f), P.sclip[0][0].used = 1;     /* return A: clips in rows 1 and 3 */
    C(FC_PARAM_SET, FD_NT, 2, 1, 0, (int)fb, 0.7f), P.sclip[0][2].used = 1;
    C(FC_NOTE_TOGGLE, 0, 0, 0, 48, 0, 0), C(FC_NOTE_TOGGLE, 0, 2, 0, 50, 0, 0);     /* track 1: the same */
    C(FC_LAUNCH, FD_NT, 2, 1, 0, 0, 0), C(FC_LAUNCH, 0, 2, 1, 0, 0, 0);     /* row 3 playing on both */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.5, 0);
    C(FC_LAUNCH, FD_NT, 0, 0, 0, 0, 0), C(FC_LAUNCH, 0, 0, 0, 0, 0, 0);     /* row 1 waiting for the next bar on both */
    b1 = Q.sx[0].clip == 2 && Q.sx[0].queued == 0 && Q.tr[0].clip == 2 && Q.tr[0].queued == 0;
    C(FC_SCENE_OP, -1, -1, 2, 3, 0, 0);                 /* DELETE row 3 */
    b2 = Q.sx[0].clip == -1 && Q.sx[0].queued == 0 && Q.tr[0].clip == -1 && Q.tr[0].queued == 0;
    snprintf(why, sizeof why, "row 3 playing, row 1 waiting on both: %s; row 3 deleted: return A plays %d waits %d, track 1 plays %d waits %d (0 none)",
             b1 ? "yes" : "NO", Q.sx[0].clip + 1, Q.sx[0].queued + 1, Q.tr[0].clip + 1, Q.tr[0].queued + 1);
    play(2.5, 0);
    b3 = Q.sx[0].clip == 0 && Q.tr[0].clip == 0;
    ok("a row deleted under a playing clip stops it; a clip of another row waiting still starts, a track's and a return's", b1 && b2 && b3, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);
}
/* a return's clip stopped in the middle of a held step: its modulators' key is let go, as at the step's end (an ENVELOPE releases)
 * (BETA-18-REVIEW-3 W1, docs/M0-AUDIT.md 335) */
static void test_strip_mod_key(void)
{
    char why[300];
    float e0, e1, e2, e3;
    uint8_t lv[FD_MOVIEW];
    #define ENVL() (mods_view(FD_NT, 0, lv), (float)lv[3] / 255.0f)     /* (the envelope's level: mods_view's byte 3) */
    fresh();
    C(FC_MOD, FD_NT, -1, 1, -1, MO_ENV, 0);             /* return A: an ENVELOPE, run once before anything keys it */
    play(0.05, 0);
    C(FC_NOTE_PUT, FD_NT, 0, 0, 60, 100, 16 * FD_SUB), P.sclip[0][0].used = 1;     /* its step 1 held the whole bar */
    C(FC_LAUNCH, FD_NT, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05, 0);
    e0 = ENVL();
    play(0.6, 0);
    e1 = ENVL();                            /* held: the envelope up */
    C(FC_LAUNCH, FD_NT, -1, 1, 0, 0, 0);                /* return A's clip stopped at once, in the middle of the held step */
    play(0.1, 0);
    e2 = ENVL();
    play(2.0, 0);
    e3 = ENVL();                            /* let go: released */
    snprintf(why, sizeof why, "the envelope: %.3f at the start, %.3f held, %.3f just after the stop, %.3f two seconds on; return A plays %d",
             e0, e1, e2, e3, Q.sx[0].clip + 1);
    ok("a return's clip stopped in the middle of a held step lets its modulators' key go", e1 > 0.2f && e3 < 0.5f * e1 && Q.sx[0].clip == -1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);
    #undef ENVL
}
/* the transport stopped in the middle of a held step of a return's clip: its modulators' key is let go, as at a clip's stop (an ENVELOPE
 * releases) (BETA-18-REVIEW-4 Z1, docs/M0-AUDIT.md 343). 335's test stops the clip; this one the transport */
static void test_strip_mod_key_transport(void)
{
    char why[300];
    float e1, e3;
    uint8_t lv[FD_MOVIEW];
    #define ENVL() (mods_view(FD_NT, 0, lv), (float)lv[3] / 255.0f)
    fresh();
    C(FC_MOD, FD_NT, -1, 1, -1, MO_ENV, 0);             /* return A: an ENVELOPE */
    play(0.05, 0);
    C(FC_NOTE_PUT, FD_NT, 0, 0, 60, 100, 16 * FD_SUB), P.sclip[0][0].used = 1;     /* its step 1 held the whole bar */
    C(FC_LAUNCH, FD_NT, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.65, 0);
    e1 = ENVL();                                        /* held: the envelope up */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);                     /* the transport stopped, in the middle of the held step */
    play(2.1, 0);
    e3 = ENVL();                                        /* let go: released */
    snprintf(why, sizeof why, "the envelope: %.3f held, %.3f two seconds after the stop; playing %d", e1, e3, Q.playing);
    ok("the transport stopped in the middle of a return's held step lets its modulators' key go", e1 > 0.2f && e3 < 0.5f * e1 && !Q.playing, why);
    #undef ENVL
}
/* W2's known edge, left as it is (the design session's answer (c), BETA-18-REVIEW-3 W2, docs/M0-AUDIT.md 338): a return on its empty
 * chosen clip 16 when a row is put in above stops, its chosen clip stays 16 (now what was row 15's), and nothing reads past its clips */
static void test_row_last_guard(void)
{
    char why[300];
    uint32_t fb;
    int a1, a2;
    fresh();
    fb = P.id_fx[0];
    C(FC_PARAM_SET, FD_NT, 14, 1, 0, (int)fb, 0.4f), P.sclip[0][14].used = 1;     /* return A: a lock in row 15 */
    C(FC_LAUNCH, FD_NT, 15, 4, 0, 0, 0);                /* its empty clip 16 chosen, never made */
    q_sx_home();                                        /* .. and sat on, as when the project is opened */
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);                 /* (on its session: a strip follows its arrangement on a new project, 517) */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3, 0);
    a1 = Q.sx[0].clip == 15 && !P.sclip[0][15].used;
    C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);                 /* a row put in under scene 1 */
    play(0.5, 0);
    a2 = Q.sx[0].clip == -1 && Q.sxcur[0] == -1 && P.ssel[0] == 15 && P.sclip[0][15].nl == 1;
    snprintf(why, sizeof why, "on its empty clip 16: %s; a row put in: plays %d, step %d, chosen %d, which holds %d lock(s)",
             a1 ? "yes" : "NO", Q.sx[0].clip + 1, Q.sxcur[0] + 1, P.ssel[0] + 1, P.sclip[0][15].nl);
    ok("a return on its empty clip 16 when a row is put in above stops, its chosen clip in bounds (a known edge, left)", a1 && a2, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);
}
static void test_row_delete(void)
{
    char why[300];
    uint32_t fb;
    int a1, a2, b1, b2, b3;
    fresh();
    fb = P.id_fx[0];
    C(FC_PARAM_SET, FD_NT, 2, 1, 0, (int)fb, 0.3f), P.sclip[0][2].used = 1;     /* return A: a clip in row 3, a lock */
    C(FC_PARAM_SET, FD_NT, 3, 1, 0, (int)fb, 0.7f), P.sclip[0][3].used = 1;     /* .. and one in row 4, which moves up into row 3 */
    C(FC_LAUNCH, FD_NT, 2, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.5, 0);
    a1 = Q.sx[0].clip == 2;
    C(FC_SCENE_OP, -1, -1, 2, 3, 0, 0);                 /* DELETE row 3 */
    play(2.5, 0);
    a2 = Q.sx[0].clip == -1 && Q.sx[0].queued == -1;
    snprintf(why, sizeof why, "return A played row 3: %s; row 3 deleted, after 2.5 s return A plays clip %d (queued %d)", a1 ? "yes" : "NO", Q.sx[0].clip + 1, Q.sx[0].queued);
    ok("a scene row deleted while its return's clip plays stops that return, the transport running", a1 && a2, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);

    fresh();
    fb = P.id_fx[0];
    C(FC_PARAM_SET, FD_NT, 0, 1, 0, (int)fb, 0.3f), P.sclip[0][0].used = 1;     /* return A: clips in rows 1 and 3 */
    C(FC_PARAM_SET, FD_NT, 2, 1, 0, (int)fb, 0.7f), P.sclip[0][2].used = 1;
    C(FC_NOTE_TOGGLE, 0, 0, 0, 48, 0, 0), C(FC_NOTE_TOGGLE, 0, 2, 0, 50, 0, 0);     /* track 1: the same */
    C(FC_LAUNCH, FD_NT, 0, 1, 0, 0, 0), C(FC_LAUNCH, 0, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.5, 0);
    C(FC_LAUNCH, FD_NT, 2, 0, 0, 0, 0), C(FC_LAUNCH, 0, 2, 0, 0, 0, 0);     /* row 3 waiting for the next bar on both */
    b1 = Q.sx[0].clip == 0 && Q.sx[0].queued == 2 && Q.tr[0].clip == 0 && Q.tr[0].queued == 2;
    C(FC_SCENE_OP, -1, -1, 2, 3, 0, 0);                 /* DELETE row 3 */
    b2 = Q.sx[0].clip == 0 && Q.sx[0].queued == -1 && Q.tr[0].clip == 0 && Q.tr[0].queued == -1;
    play(2.5, 0);
    b3 = Q.sx[0].clip == 0 && Q.tr[0].clip == 0;
    snprintf(why, sizeof why, "row 3 queued on both: %s; deleted: return A plays %d queued %d, track 1 plays %d queued %d; 2.5 s on: return A %d, track 1 %d",
             b1 ? "yes" : "NO", Q.sx[0].clip + 1, Q.sx[0].queued, Q.tr[0].clip + 1, Q.tr[0].queued, Q.sx[0].clip + 1, Q.tr[0].clip + 1);
    ok("a deleted row's clip only waiting to start waits no more; the return's and the track's playing clips go on", b1 && b2 && b3, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.2, 0);
}

/* ------------------------------------------------------------------ a new clip recorded into an empty slot (docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365) */
static double bar_s(void) { return 4.0 * 60.0 / (double)P.bpm; }
static void note(int t, int pitch, double hold)
{
    C(FC_PAD, t, -1, pitch, 100, 0, 0);
    play(hold, 0);
    C(FC_PAD, t, -1, pitch, 0, 0, 0);
}
/* The Move's own recording, as before: Record on, the chosen clip launched, three notes, Record off. The clip it gives must be the same */
static void test_rec_move(void)
{
    char why[300];
    const fd_clip *cl;
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    settle();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 5, 0, 0, 0, 0);     /* (the Move's CC_REC: Record, then the chosen clip from the next bar) */
    play(bar_s() + 0.3, 0);
    note(1, 60, 0.2), play(0.5, 0), note(1, 64, 0.2), play(0.6, 0), note(1, 67, 0.2), play(bar_s(), 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.3, 0);
    cl = &P.t[1].clip[5];
    snprintf(why, sizeof why, "clip 6: used %d, len %d, pages %d, la %d, notes %d, name '%s', steps %d %d %d; Record %d, playing clip %d",
             cl->used, cl->len, cl->pages, cl->la, cl->nn, cl->name, cl->nn > 0 ? cl->n[0].step : -1, cl->nn > 1 ? cl->n[1].step : -1, cl->nn > 2 ? cl->n[2].step : -1, Q.rec, Q.tr[1].clip);
    ok("the Move's recording into the chosen clip gives the clip it gave before (365's guard)", cl->used && cl->len == 16 && cl->pages == 1 && cl->la == 0 && cl->nn == 3
       && !cl->name[0] && cl->n[0].step == 3 && cl->n[1].step == 8 && cl->n[2].step == 15 && !Q.rec && Q.tr[1].clip == 5, why);
    /* .. and with the Move's plain Record on (no REC_CLIP sent: A, docs/M0-AUDIT.md 392): the playing clip copied from; copied onto, pasted onto and
     * moved, refused (the owner's answer 1, 497) */
    {
        int cf, co, po, mf;
        C(FC_NOTE_TOGGLE, 1, 2, 0, 62, 0, 0);
        C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        play(0.1, 0);
        cf = C(FC_CLIP_COPY, 1, 5, 1, 9, 0, 0);
        co = C(FC_CLIP_COPY, 1, 2, 1, 5, 0, 0);
        C(FC_CLIP_HOLD, 1, 2, 0, 0, 0, 0);
        po = C(FC_CLIP_PUT, 1, 5, 0, 0, 0, 0);
        mf = C(FC_CLIP_MOVE, 1, 5, 1, 11, 0, 0);
        snprintf(why, sizeof why, "Record %d, playing clip %d: copy from it %d, copy onto it %d, paste onto it %d, move from it %d", Q.rec, Q.tr[1].clip + 1, cf, co, po, mf);
        ok("the Move's plain Record: the playing clip is copied from; a copy onto it, a paste onto it and a move of it are refused (497)", Q.rec && cf == 0 && co == -1000 && po == -1000
           && mf == -1000, why);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}
/* The Move's Play from a stop with Record on and an empty chosen slot sends REC_CLIP (docs/BETA19-SPEC.md 1, docs/M0-AUDIT.md 535): it starts the
 * clock itself, and with a count-in set it is counted in first, as Play is; the new clip begins with the clock and grows */
static void test_rec_clip_count(void)
{
    char why[400];
    fd_clip *cl;
    int counting, playing0, began, grown;
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    settle();
    C(FC_HOST_SET, -1, -1, 2, 1, 0, 0);                 /* COUNT IN 1 */
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    cl = &P.t[1].clip[5];
    C(FC_REC_CLIP, 1, 5, 0, 0, 0, 0);
    counting = q_counting(), playing0 = Q.playing;
    play(bar_s() + 0.1, 0);
    began = Q.playing && Q.tr[1].clip == 5 && q_rec_clip(1) == 5;
    play(bar_s(), 0);
    grown = cl->len;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "at REC_CLIP: counting %d, playing %d; after the bar counted: began %d; a bar on: len %d; stopped: len %d, recording %d",
             counting, playing0, began, grown, cl->len, q_rec_clip(1));
    ok("REC_CLIP from a stop with Record on is counted in, then records a clip that grows", counting > 0 && !playing0 && began && grown >= 32 && cl->len >= 16 && q_rec_clip(1) < 0, why);
    C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
}
static void test_rec_clip(void)
{
    char why[600];
    fd_clip *cl;
    int w = -1, s0, slot, grown, waits, ron, len0;
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    settle();
    /* 1. three notes over three bars, then RECORD 2 in the third: Record on until the bar line, the clip three bars, playing on from its first step */
    cl = &P.t[1].clip[4];
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    s0 = cl->used && cl->len == 16 && !strcmp(cl->name, "CLIP 5") && Q.rec && Q.playing && Q.tr[1].clip == 4;
    play(0.25, 0), note(1, 60, 0.2), play(bar_s() - 0.45, 0);
    note(1, 62, 0.2), play(bar_s() - 0.2, 0);
    note(1, 64, 0.2), play(bar_s() * 0.5, 0);
    grown = cl->len;
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    slot = q_rec_slot(1, &waits), ron = Q.rec;
    play(bar_s() * 0.5 + 0.03, 0);
    snprintf(why, sizeof why, "made: %d; grown to %d in bar 3; at RECORD 2: slot %d waits %d, Record %d; after the bar line: Record %d, len %d pages %d la %d, notes %d, clip %d, step %d",
             s0, grown, slot + 1, waits, ron, Q.rec, cl->len, cl->pages, cl->la, cl->nn, Q.tr[1].clip + 1, q_step(1));
    ok("a new clip's recording ends on the coming bar line: the whole bars recorded, playing on from its first step", s0 && grown == 64 && slot == 4 && waits && ron && !Q.rec
       && cl->len == 48 && cl->pages == 3 && cl->la == 0 && cl->nn == 3 && Q.tr[1].clip == 4 && q_step(1) >= 0 && q_step(1) <= 1, why);
    /* .. its undo: the pass's notes, then the clip made */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    w = cl->nn;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "one undo: %d notes; two: used %d, name '%s', empty %d", w, cl->used, cl->name, m_clip_empty(cl));
    ok("undo takes back the recording's notes, then the new clip", w == 0 && m_clip_empty(cl) && !cl->name[0], why);
    /* 2. nothing played: the clip is kept, a bar, named, playing */
    cl = &P.t[1].clip[6];
    C(FC_REC_CLIP, 1, 6, 0, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    play(bar_s() * 0.7 + 0.03, 0);
    snprintf(why, sizeof why, "used %d, len %d, name '%s', clip %d, Record %d", cl->used, cl->len, cl->name, Q.tr[1].clip + 1, Q.rec);
    ok("a new clip with nothing played is kept: a bar long, named, playing on", cl->used && cl->len == 16 && !strcmp(cl->name, "CLIP 7") && Q.tr[1].clip == 6 && !Q.rec, why);
    /* 3. ended before its first bar began: empty again */
    cl = &P.t[1].clip[7];
    C(FC_REC_CLIP, 1, 7, 0, 0, 0, 0);
    w = Q.tr[1].queued;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    snprintf(why, sizeof why, "queued %d; after RECORD 0: used %d, name '%s', empty %d, Record %d", w + 1, cl->used, cl->name, m_clip_empty(cl), Q.rec);
    ok("a new clip whose recording ends before its first bar is empty again", w == 7 && !cl->used && !cl->name[0] && m_clip_empty(cl) && !Q.rec, why);
    /* 4. RECORD 0 part way into its second bar: cut at once to the bars reached */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    cl = &P.t[1].clip[3];
    C(FC_REC_CLIP, 1, 3, 0, 0, 0, 0);
    play(bar_s() * 1.5, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    snprintf(why, sizeof why, "len %d pages %d, Record %d, clip %d", cl->len, cl->pages, Q.rec, Q.tr[1].clip + 1);
    ok("Record off part way: the new clip cut at once to the bars reached, as before", cl->len == 32 && cl->pages == 2 && !Q.rec && Q.tr[1].clip == 3, why);
    /* 5. the clock stopped: the same */
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    cl = &P.t[1].clip[2];
    C(FC_REC_CLIP, 1, 2, 0, 0, 0, 0);
    play(bar_s() * 0.5, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "len %d, Record %d, used %d", cl->len, Q.rec, cl->used);
    ok("the clock stopped: the new clip a bar long, Record off", cl->len == 16 && !Q.rec && cl->used, why);
    /* 6. a clip that was there, recorded into from the transport: shown as recording, RECORD 2 ends Record on the bar line, its length kept */
    cl = &P.t[1].clip[0];
    len0 = cl->len;
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(0.05, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 0.4, 0);
    slot = q_rec_slot(1, &waits);
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    ron = Q.rec;
    play(bar_s() * 0.6 + 0.05, 0);
    snprintf(why, sizeof why, "slot %d before; Record %d after RECORD 2, %d after the bar; len %d (was %d), clip %d", slot + 1, ron, Q.rec, cl->len, len0, Q.tr[1].clip + 1);
    ok("Record from the transport over a clip that was there: shown, ended on the bar line, its length kept", slot == 0 && ron && !Q.rec && cl->len == len0 && Q.tr[1].clip == 0, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 7. refusals: an audio track's slot, a slot that holds a clip */
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    snprintf(why, sizeof why, "audio %d, a full slot %d", C(FC_REC_CLIP, 3, 2, 0, 0, 0, 0), C(FC_REC_CLIP, 1, 0, 0, 0, 0, 0));
    ok("REC_CLIP refused on an audio track and on a slot that holds a clip", C(FC_REC_CLIP, 3, 2, 0, 0, 0, 0) == -1000 && C(FC_REC_CLIP, 1, 0, 0, 0, 0, 0) == -1000, why);
}

/* ------------------------------------------------------------------ a clip held by the keys' copy and cut (docs/PAGE-CLIPS-SPEC.md 2, docs/M0-AUDIT.md 366) */
static void test_clip_hold(void)
{
    char why[400];
    int n5, n6, n7, u7, cut, back, refused, gone, held_before;
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 8, 62, 0, 0);
    held_before = C(FC_CLIP_PUT, 1, 9, 0, 0, 0, 0);      /* nothing held yet: refused */
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    C(FC_NOTE_TOGGLE, 1, 0, 4, 64, 0, 0);               /* the slot changed after the copy */
    C(FC_CLIP_PUT, 1, 5, 0, 0, 0, 0), C(FC_CLIP_PUT, 1, 6, 0, 0, 0, 0);
    n5 = P.t[1].clip[5].nn, n6 = P.t[1].clip[6].nn;
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);                    /* .. and deleted */
    C(FC_CLIP_PUT, 1, 7, 0, 0, 0, 0);
    n7 = P.t[1].clip[7].nn;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    u7 = P.t[1].clip[7].used;
    snprintf(why, sizeof why, "before a copy: %d; held with 2 notes, the slot then given a third and deleted: pasted %d, %d, %d; one undo empties the last: used %d",
             held_before, n5, n6, n7, u7);
    ok("a clip copied is held as it was: it pastes as often as wanted, whatever its slot does after", held_before == -1000 && n5 == 2 && n6 == 2 && n7 == 2 && !u7, why);
    /* a cut: held, the slot emptied, one undo brings it back; it pastes */
    C(FC_CLIP_HOLD, 1, 5, 0, 0, 0, 0), C(FC_CLIP_OP, 1, 5, 0, 0, 0, 0);
    cut = P.t[1].clip[5].used;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    back = P.t[1].clip[5].nn;
    C(FC_CLIP_PUT, 1, 9, 0, 0, 0, 0);
    refused = C(FC_CLIP_PUT, FD_NT, 3, 0, 0, 0, 0);     /* a track's clip onto return A */
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    gone = C(FC_CLIP_PUT, 1, 9, 0, 0, 0, 0);
    snprintf(why, sizeof why, "cut: used %d, one undo: %d notes; pasted after: %d notes; onto return A: %d; after a new project: %d", cut, back, P.t[1].clip[9].nn, refused, gone);
    ok("a cut empties the slot in one step of undo; a track's clip is refused on a return; a new project forgets the clip held",
       !cut && back == 2 && refused == -1000 && gone == -1000, why);
}

/* ------------------------------------------------------------------ a clip dragged to another slot (docs/PAGE-CLIPS-SPEC.md 1, docs/M0-AUDIT.md 369) */
static void test_clip_move(void)
{
    char why[600];
    int pos0, pos1, copied, moved, sel5, notes5, empty0, back0, back5, q7, wait_drop, own, src9, it9, it_back, src_back;
    int stop1, other2, notes24, item_left, sxp, sxsel, sx0, sxundo, sxacross, refused_kind, refused_empty, refused_rec, same, one_step;
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 4, 62, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 8, 64, 0, 0);
    /* the ordinary case: ALT's copy, CLIP_COPY, leaves the clip where it was */
    C(FC_CLIP_COPY, 1, 0, 1, 3, 0, 0);
    copied = P.t[1].clip[0].nn == 3 && P.t[1].clip[3].nn == 3;
    C(FC_CLIP_OP, 1, 3, 0, 0, 0, 0);
    /* 1. a playing clip moved within its track: plays on from its new slot, no restart; the chosen clip follows; one undo puts both back */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(bar_s() * 0.4, 0);
    pos0 = Q.tr[1].pos;
    moved = C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    pos1 = Q.tr[1].pos;
    sel5 = P.t[1].clip_sel == 5, notes5 = P.t[1].clip[5].nn, empty0 = !P.t[1].clip[0].used;
    play(0.01, 0);
    snprintf(why, sizeof why, "copy: %s; move: result %d, plays clip %d at pos %d (was %d, then %d), chosen 5: %d, notes in 5: %d, 0 empty: %d",
             copied ? "yes" : "NO", moved, Q.tr[1].clip + 1, pos1, pos0, Q.tr[1].pos, sel5, notes5, empty0);
    ok("a playing clip moved within its track plays on from its new slot without a restart; the slot it left is empty",
       copied && moved == 0 && Q.tr[1].clip == 5 && pos1 == pos0 && Q.tr[1].pos >= pos0 && Q.tr[1].pos > 0 && sel5 && notes5 == 3 && empty0, why);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    back0 = P.t[1].clip[0].nn, back5 = P.t[1].clip[5].used;
    one_step = 0;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    one_step = P.t[1].clip[5].nn == 3 && !P.t[1].clip[0].used;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "after one undo: clip 1 holds %d notes, clip 6 used %d; redo: both moved again %d", back0, back5, one_step);
    ok("one undo puts both slots back; one redo moves it again", back0 == 3 && !back5 && one_step && P.t[1].clip[0].nn == 3, why);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    /* 2. a clip waiting to start, moved within its track: the wait follows */
    C(FC_NOTE_TOGGLE, 1, 2, 0, 67, 0, 0);
    C(FC_LAUNCH, 1, 2, 0, 0, 0, 0);
    C(FC_CLIP_MOVE, 1, 2, 1, 7, 0, 0);
    q7 = Q.tr[1].queued == 7;
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    /* 3. the timeline's items and an own clip's session clip follow within the track; one undo puts them back */
    C(FC_ARR_LAY, 1, -1, 0, 16, 0, 0), C(FC_ARR_LAY, 1, -1, 32, 16, 0, 0);
    own = C(FC_ARR_EDIT, 1, -1, 32, 6, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 9, 0, 0);
    it9 = P.t[1].na >= 1 && P.t[1].arr[0].clip == 9;
    src9 = own >= FD_NC && P.t[1].clip[own].src == 9;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    it_back = P.t[1].arr[0].clip == 0 && P.t[1].clip[0].nn == 3 && !P.t[1].clip[9].used;
    src_back = own >= FD_NC && P.t[1].clip[own].src == 0;
    snprintf(why, sizeof why, "the wait followed to 8: %d; item on clip 10: %d, own clip %d from 10: %d; undo: item on 1 and clip back %d, own from 1 %d",
             q7, it9, own, src9, it_back, src_back);
    ok("a waiting clip's wait, the timeline's items and an own clip's session clip follow a move within the track; undo puts them back",
       q7 && it9 && src9 && it_back && src_back, why);
    /* 4. to another track: the track left stops as DELETE stops it, the other does not start it; its items play an own clip with its notes (the owner's
     * answer 6, 498); a wait is dropped */
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_NOTE_TOGGLE, 1, 3, 0, 69, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 2, 4, 0, 0);
    stop1 = Q.tr[1].queued == -2 || Q.tr[1].clip < 0;
    other2 = Q.tr[2].clip != 4 && Q.tr[2].queued != 4;
    notes24 = P.t[2].clip[4].nn == 3 && !P.t[1].clip[0].used;
    item_left = P.t[1].arr[0].clip >= FD_NC && P.t[1].clip[P.t[1].arr[0].clip].nn == 3 && P.t[1].clip[P.t[1].arr[0].clip].src == 255;
    C(FC_LAUNCH, 1, 3, 0, 0, 0, 0);
    C(FC_CLIP_MOVE, 1, 3, 2, 6, 0, 0);
    wait_drop = Q.tr[1].queued != 3 && Q.tr[1].queued != 6 && Q.tr[2].queued != 6;
    snprintf(why, sizeof why, "track 2 stops: %d (plays %d, queued %d); track 3 not started: %d; clip on track 3 slot 5 with 3 notes, 1 empty: %d; item plays an own clip with its notes: %d; a wait dropped: %d",
             stop1, Q.tr[1].clip + 1, Q.tr[1].queued, other2, notes24, item_left, wait_drop);
    ok("a clip moved to another track: the track it left stops, the other does not start it, its items play an own clip of its notes (498), a wait is dropped",
       stop1 && other2 && notes24 && item_left && wait_drop, why);
    /* 5. a return's clip, within the return and to return B */
    C(FC_LAUNCH, FD_NT, 0, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_CLIP_MOVE, FD_NT, 0, FD_NT, 3, 0, 0);
    sxp = Q.sx[0].clip == 3, sxsel = P.ssel[0] == 3, sx0 = !P.sclip[0][0].used && P.sclip[0][3].used;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    sxundo = P.sclip[0][0].used && !P.sclip[0][3].used;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    C(FC_CLIP_MOVE, FD_NT, 3, FD_NT + 1, 2, 0, 0);
    sxacross = P.sclip[1][2].used && !P.sclip[0][3].used && (Q.sx[0].queued == -2 || Q.sx[0].clip < 0) && Q.sx[1].clip != 2;
    snprintf(why, sizeof why, "return A plays 4: %d, chosen 4: %d, slots: %d; undo: %d; to return B: %d", sxp, sxsel, sx0, sxundo, sxacross);
    ok("a return's clip moves as a track's: within it, one undo, and to the other return", sxp && sxsel && sx0 && sxundo && sxacross, why);
    /* 6. refusals: a track's clip onto a return; an empty slot; a slot being recorded into; onto its own slot nothing changes */
    C(FC_NOTE_TOGGLE, 2, 0, 0, 60, 0, 0);
    refused_kind = C(FC_CLIP_MOVE, 2, 0, FD_NT, 5, 0, 0);
    refused_empty = C(FC_CLIP_MOVE, 2, 11, 2, 12, 0, 0);
    same = C(FC_CLIP_MOVE, 2, 0, 2, 0, 0, 0) == 0 && P.t[2].clip[0].nn == 1;
    C(FC_REC_CLIP, 5, 8, 0, 0, 0, 0);
    refused_rec = C(FC_CLIP_MOVE, 5, 8, 5, 9, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "onto a return %d, an empty slot %d, a recording slot %d; onto itself: kept %d", refused_kind, refused_empty, refused_rec, same);
    ok("a move is refused from a track onto a return, from an empty slot and from a slot being recorded; onto its own slot nothing changes",
       refused_kind == -1000 && refused_empty == -1000 && refused_rec == -1000 && same, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
}

/* ------------------------------------------------------------------ an undo of a clip moved within its track, while it plays (docs/M0-AUDIT.md 380, C2) */
static void test_clip_move_undo(void)
{
    char why[600];
    int i, pos0, posu, heard_moved, heard_other, q_back, sx_back;
    for (int full = 0; full < 2; full++) {
        fresh();
        for (i = 0; i < 16; i += 2)
            C(FC_NOTE_TOGGLE, 1, 0, i, 60, 0, 0);       /* the clip moved: a note on every other step */
        if (full)
            for (i = 0; i < 16; i += 2)
                C(FC_NOTE_TOGGLE, 1, 5, i, 72, 0, 0);   /* the slot it goes to holds another clip */
        C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
        play(bar_s() * 0.3, 0);
        C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
        play(bar_s() * 0.2, 0);
        pos0 = Q.tr[1].pos;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        posu = Q.tr[1].pos;
        memset(cnt, 0, sizeof cnt);
        play(bar_s() * 0.5, 0);
        heard_moved = (int)cnt[1][60], heard_other = (int)cnt[1][72];
        snprintf(why, sizeof why, "slot 6 %s before the move; after the undo: plays clip %d (slot 6 %s), its step %d (was %d), heard %d of the moved clip's notes and %d of the other's",
                 full ? "held another clip" : "was empty", Q.tr[1].clip + 1, P.t[1].clip[5].used ? (P.t[1].clip[5].nn ? "holds the other clip" : "used, empty") : "empty",
                 posu, pos0, heard_moved, heard_other);
        ok(full ? "an undo of a playing clip's move onto another clip: the player follows it back to slot 1, at the same step, the moved clip heard"
                : "an undo of a playing clip's move onto an empty slot: the player follows it back to slot 1, at the same step, the moved clip heard",
           Q.tr[1].clip == 0 && posu == pos0 && heard_moved > 0 && heard_other == 0, why);
        C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        snprintf(why, sizeof why, "after the redo: plays clip %d", Q.tr[1].clip + 1);
        ok(full ? "its redo: the player follows it to slot 6 again (onto another clip)" : "its redo: the player follows it to slot 6 again", Q.tr[1].clip == 5 && P.t[1].clip[5].nn == 8, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* a wait to start on the moved clip follows it back; a return's clip the same */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 2, 0, 62, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_LAUNCH, 1, 2, 0, 0, 0, 0);                     /* clip 3 waits to start */
    C(FC_CLIP_MOVE, 1, 2, 1, 7, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    q_back = Q.tr[1].queued == 2;
    C(FC_LAUNCH, FD_NT, 0, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_CLIP_MOVE, FD_NT, 0, FD_NT, 3, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    sx_back = Q.sx[0].clip == 0 && P.sclip[0][0].used;
    snprintf(why, sizeof why, "the wait after the undo: %d (clip 3 waits: %d); return A plays %d after its undo", Q.tr[1].queued + 1, q_back, Q.sx[0].clip + 1);
    ok("an undo of a move: a wait on the moved clip follows it back; a return's playing clip follows it back too", q_back && sx_back, why);
    /* to another track: the undo starts and stops nothing (as DELETE's undo) */
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(0.05, 0);
    C(FC_CLIP_MOVE, 1, 0, 2, 4, 0, 0);
    play(bar_s() * 1.1, 0);
    const int p1 = Q.tr[1].clip, p2 = Q.tr[2].clip;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "before the undo track 2 plays %d, track 3 %d; after: %d, %d", p1 + 1, p2 + 1, Q.tr[1].clip + 1, Q.tr[2].clip + 1);
    ok("an undo of a move to another track starts and stops nothing", Q.tr[1].clip == p1 && Q.tr[2].clip == p2, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
}

/* ------------------------------------------------------------------ a recording into a new clip and every other thing (BETA-18-REVIEW-6 Q1, Q2, Q9, docs/M0-AUDIT.md 383)
 * One row of the audit's table a check. Track 2 (the chosen one, index 1) has clips in rows 1, 3 and 6, track 3 in row 1, track 4 in row 1; REC_CLIP
 * into row 5 of track 2 with the clock stopped (its clip begins at once), two and a half bars played: three bars begun. Then the row's command */
static fd_clip SNAP[FD_NT][FD_NC];
static int rt_sel0, rt_was;
static void rt_setup(void)
{
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 2, 0, 62, 0, 0), C(FC_NOTE_TOGGLE, 1, 5, 0, 65, 0, 0);
    C(FC_NOTE_TOGGLE, 2, 0, 0, 64, 0, 0), C(FC_NOTE_TOGGLE, 3, 0, 0, 67, 0, 0);
    settle();
    for (int t = 0; t < FD_NT; t++)
        memcpy(SNAP[t], P.t[t].clip, sizeof SNAP[t]);
    rt_sel0 = P.t[1].clip_sel, rt_was = Q.tr[1].clip;
}
static void rt_begin(void)
{
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 2.5, 0);
}
/* every clip but those skipped as it was: rows from `from` on now `by` rows on (a row put in or taken out), row `gone` no longer compared */
static int rt_same(int st, int sc, int st2, int sc2, int from, int by, int gone)
{
    int t, i, j, bad = 0;
    for (t = 0; t < FD_NT; t++)
        for (i = 0; i < FD_NC; i++) {
            if (i == gone)
                continue;
            j = from >= 0 && i >= from ? i + by : i;
            if (j < 0 || j >= FD_NC || (t == st && j == sc) || (t == st2 && j == sc2))
                continue;
            if (memcmp(&SNAP[t][i], &P.t[t].clip[j], sizeof SNAP[t][i]))
                bad++;
        }
    return bad;
}
static int rt_clip(int t, int c, int len)                 /* the recording's clip: kept, named, that long */
{
    const fd_clip *cl = &P.t[t].clip[c];
    return cl->used && cl->len == len && !strncmp(cl->name, "CLIP ", 5);
}
/* the playhead of track t in phase with its clip c: on the step the time since the clip began says, within a step (453) */
static int rt_phase(int t, int c)
{
    const fd_clip *cl = &P.t[t].clip[c];
    const int64_t st = q_step_ticks(cl, 0), n = cl->len;
    if (Q.tr[t].clip != c || !Q.playing || !st || !n)
        return 0;
    {
        const int64_t want = ((Q.tick - Q.tr[t].t0) / st) % n;
        const int got = Q.tr[t].pos;
        const int64_t d = ((got - want) % n + n) % n;
        return d <= 1 || d == n - 1;
    }
}
static char rt_why[1200];
static const char *rt_say(int t, int c, int bad)
{
    static char out[500];
    const fd_clip *cl = &P.t[t].clip[c];
    snprintf(out, sizeof out, "clip %d of track %d: used %d len %d pages %d la %d name '%s'; Record %d, recording slot %d, plays %d, waits %d, chosen %d; other clips changed %d",
             c + 1, t + 1, cl->used, cl->len, cl->pages, cl->la, cl->name, Q.rec, q_rec_slot(t, 0) + 1, Q.tr[t].clip + 1, Q.tr[t].queued, P.t[t].clip_sel + 1, bad);
    return out;
}
static void rt_launched(const char *name, int op, int tt, int cc, int a, int expect_clip, int expect_sel)
{
    int bad;
    rt_begin();
    C(op, tt, cc, a, 0, 0, 0);
    play(bar_s() * 0.6, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok(name, rt_clip(1, 4, 48) && P.t[1].clip[4].pages == 3 && !Q.rec && Q.tr[1].clip == expect_clip && P.t[1].clip_sel == expect_sel && !bad, rt_say(1, 4, bad));
}
static void test_rec_table(void)
{
    int bad, a, b, w, r1, s1;
    /* 1-4: the player leaves it for another clip, a stop, STOP ALL, a scene: cut to the three bars begun when the other takes over, Record off */
    rt_launched("table 1: another clip launched on its track: the recording cut to the 3 bars begun, Record off, the other clip plays and is chosen", FC_LAUNCH, 1, 0, 0, 0, 0);
    rt_launched("table 2: its track stopped: cut to 3 bars, Record off, the track stops", FC_LAUNCH, 1, -1, 0, -1, 4);
    rt_launched("table 3: STOP ALL: cut to 3 bars, Record off", FC_STOP_ALL, -1, -1, 0, -1, 4);
    rt_launched("table 4: a scene launched: cut to 3 bars, Record off, the scene's clip plays and is chosen", FC_SCENE, -1, -1, 0, 0, 0);
    /* 4b. its own row's scene: the clip (a note in it) launched again; the recording goes on, counted from its own start */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(0.25, 0), note(1, 60, 0.2), play(bar_s() * 2.5 - 0.45, 0);
    C(FC_SCENE, -1, -1, 4, 0, 0, 0);
    play(bar_s() * 0.6, 0);
    a = q_rec_slot(1, 0) == 4 && Q.rec;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 4b: its own row's scene: the recording goes on; RECORD 0 then cuts it to the 4 bars begun since its own start", a && rt_clip(1, 4, 64) && !Q.rec && !bad, rt_say(1, 4, bad));
    /* 5. a second REC_CLIP on its track: the first ends at once, cut to 3 bars; the second records; Record stays on */
    rt_begin();
    C(FC_REC_CLIP, 1, 6, 0, 0, 0, 0);
    a = rt_clip(1, 4, 48) && Q.rec && q_rec_slot(1, 0) == 6;
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, 1, 6, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "at once: %d; then clip 5 len %d, clip 7 len %d, Record %d, other clips changed %d", a, P.t[1].clip[4].len, P.t[1].clip[6].len, Q.rec, bad);
    ok("table 5: a second REC_CLIP on its track: the first cut at once to 3 bars, the second records, Record on", a && rt_clip(1, 4, 48) && rt_clip(1, 6, 16) && !Q.rec && !bad, rt_why);
    /* 6. REC_CLIP on another track: both record; RECORD 0 cuts each to its own bars */
    rt_begin();
    C(FC_REC_CLIP, 2, 6, 0, 0, 0, 0);
    a = q_rec_slot(1, 0) == 4 && q_rec_slot(2, 0) == 6 && Q.rec;
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, 2, 6, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "both recording: %d; then track 2's len %d, track 3's len %d, Record %d, other clips changed %d", a, P.t[1].clip[4].len, P.t[2].clip[6].len, Q.rec, bad);
    ok("table 6: REC_CLIP on another track: both record; RECORD 0 cuts each to the bars it began (4 and 1)", a && rt_clip(1, 4, 64) && rt_clip(2, 6, 16) && !Q.rec && !bad, rt_why);
    /* 6b. .. and the second's track launches another clip: it is cut when that one takes over, Record goes off, and the first ends with it */
    rt_begin();
    C(FC_REC_CLIP, 2, 6, 0, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    C(FC_LAUNCH, 2, 0, 0, 0, 0, 0);
    play(bar_s() * 0.6, 0);
    bad = rt_same(1, 4, 2, 6, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "track 2's len %d, track 3's len %d, Record %d, track 3 plays %d, other clips changed %d", P.t[1].clip[4].len, P.t[2].clip[6].len, Q.rec, Q.tr[2].clip + 1, bad);
    ok("table 6b: two recording, one track's clip launched: that one cut to 1 bar when it is left, Record off, the other cut to its 4 bars", rt_clip(1, 4, 64) && rt_clip(2, 6, 16) && !Q.rec && Q.tr[2].clip == 0 && !bad, rt_why);
    /* 7-9. RECORD 0, 1 and 2 with the clock running */
    rt_begin();
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 7: RECORD 0: cut at once to 3 bars, Record off, the clip plays on", rt_clip(1, 4, 48) && !Q.rec && Q.tr[1].clip == 4 && !bad, rt_say(1, 4, bad));
    rt_begin();
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    a = q_rec_slot(1, 0) == 4 && Q.rec;
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 8: RECORD 1 while it records changes nothing; RECORD 0 a bar later cuts it to 4 bars", a && rt_clip(1, 4, 64) && !Q.rec && !bad, rt_say(1, 4, bad));
    rt_begin();
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    play(bar_s() * 0.4, 0);
    a = Q.rec && q_rec_slot(1, &w) == 4 && w;
    b = C(FC_REC_CLIP, 1, 6, 0, 0, 0, 0);               /* (refused while the end waits: 384) */
    play(bar_s() * 0.2, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "before the line: Record and waits %d; REC_CLIP meanwhile %d; %s", a, b, rt_say(1, 4, bad));
    ok("table 9: RECORD 2: Record on to the line, then 3 bars, playing on; a REC_CLIP while the end waits is refused", a && b == -1000 && rt_clip(1, 4, 48) && !Q.rec && Q.tr[1].clip == 4
       && q_step(1) >= 0 && q_step(1) <= 2 && !P.t[1].clip[6].used && !bad, rt_why);
    /* 10. the clock stopped: cut to 3 bars, Record off; then RECORD 1 and 2 with it stopped */
    rt_begin();
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    a = rt_clip(1, 4, 48) && !Q.rec;
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    b = Q.rec && q_rec_slot(1, 0) < 0;
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "stopped: cut and Record off %d; RECORD 1: on, nothing recording %d; RECORD 2: Record %d; other clips changed %d", a, b, Q.rec, bad);
    ok("table 10: the clock stopped: cut to 3 bars, Record off; RECORD 2 with the clock stopped ends Record at once", a && b && !Q.rec && !bad, rt_why);
    /* 11. in a count-in: RECORD 1 changes nothing; RECORD 2 calls the count off; RECORD 0: empty again, what was there plays on */
    for (int how = 0; how < 3; how++) {
        rt_setup();
        C(FC_HOST_SET, -1, -1, 2, 1, 0, 0);
        C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        a = q_counting() > 0 && !Q.playing && q_rec_slot(1, 0) == 4;
        C(FC_RECORD, -1, -1, how, 0, 0, 0);
        if (how == 1) {
            play(bar_s() * 2.5, 0);
            C(FC_RECORD, -1, -1, 0, 0, 0, 0);
            play(0.05, 0);
            bad = rt_same(1, 4, -1, -1, -1, 0, -1);
            snprintf(rt_why, sizeof rt_why, "counting: %d; %s", a, rt_say(1, 4, bad));
            ok("table 11a: RECORD 1 in a count-in changes nothing: the clip begins after the count and records", a && rt_clip(1, 4, 32) && !bad, rt_why);
        } else {
            b = q_counting();
            s1 = Q.playing;
            play(bar_s() * 1.5, 0);
            bad = rt_same(1, 4, -1, -1, -1, 0, -1);
            snprintf(rt_why, sizeof rt_why, "counting: %d; after RECORD %d: counting %d, playing %d; then: slot used %d len %d, Record %d, plays %d (was %d), chosen %d (was %d), other clips changed %d",
                     a, how, b, s1, P.t[1].clip[4].used, P.t[1].clip[4].len, Q.rec, Q.tr[1].clip + 1, rt_was + 1, P.t[1].clip_sel + 1, rt_sel0 + 1, bad);
            ok(how ? "table 11b: RECORD 2 in a count-in: the count called off, Record off, the slot empty again, the chosen clip and the player as before"
                   : "table 11c: RECORD 0 in a count-in: the slot empty again and kept so, Record off, the chosen clip and the player as before",
               a && !P.t[1].clip[4].used && P.t[1].clip[4].len == 16 && !Q.rec && Q.tr[1].clip == rt_was && P.t[1].clip_sel == rt_sel0 && !bad
               && (how == 0 || (!b && !s1 && !Q.playing)), rt_why);
        }
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
    }
    /* 11d. a project made during a count-in: nothing of the recording reaches the new project */
    rt_setup();
    C(FC_HOST_SET, -1, -1, 2, 1, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_NOTE_TOGGLE, 1, 4, 0, 72, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 2.5, 0);
    snprintf(rt_why, sizeof rt_why, "the new project's clip 5 of track 2: used %d, notes %d, len %d; Record %d", P.t[1].clip[4].used, P.t[1].clip[4].nn, P.t[1].clip[4].len, Q.rec);
    ok("table 11d: a project made in a count-in forgets the recording: the new project's clip in that slot is untouched", P.t[1].clip[4].used && P.t[1].clip[4].nn == 1 && P.t[1].clip[4].len == 16 && !Q.rec, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
    /* 12. UNDO and REDO */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(0.25, 0), note(1, 60, 0.2), play(bar_s() - 0.45, 0), note(1, 62, 0.2), play(bar_s() * 0.5, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0 && P.t[1].clip[4].used && P.t[1].clip[4].nn == 0 && P.t[1].clip[4].len == 32 && rt_phase(1, 4);     /* (its notes
                                                                                                    * taken back, its shape the take's: 2 bars, the playhead in phase: 453) */
    play(0.1, 0);
    a = a && rt_phase(1, 4);
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    a = a && rt_phase(1, 4);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "undo: ended and its notes taken back %d; redo: %s", a, rt_say(1, 4, bad));
    ok("table 12a: UNDO while it records ends it first (Record off), takes back its notes and keeps the take's 2 bars, the playhead in phase; REDO the notes back, in phase",
       a && rt_clip(1, 4, 32) && P.t[1].clip[4].nn == 2 && !Q.rec && !bad, rt_why);
    rt_begin();
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = !Q.rec && !P.t[1].clip[4].used && !P.t[1].clip[4].name[0] && Q.tr[1].clip != 4 && Q.tr[1].queued != 4 && P.t[1].clip_sel == rt_sel0;
    s1 = Q.tr[1].clip;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "undo: the slot empty, unplayed, the chosen clip as before, Record off %d (plays %d); redo: %s", a, s1 + 1, rt_say(1, 4, bad));
    ok("table 12b: UNDO of REC_CLIP's own step while it records: ended first, the slot empty and not played, the chosen clip as before; REDO: the clip, 3 bars, not played",
       a && rt_clip(1, 4, 48) && !Q.rec && Q.tr[1].clip != 4 && !bad, rt_why);
    rt_begin();
    C(FC_NOTE_TOGGLE, 3, 2, 0, 70, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    ok("table 12c: UNDO of another track's edit: the recording goes on", q_rec_slot(1, 0) == 4 && Q.rec && !P.t[3].clip[2].nn, rt_say(1, 4, 0));
    rt_setup();
    C(FC_NOTE_TOGGLE, 3, 2, 0, 70, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0), C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    a = !P.t[1].clip[4].used;
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0), C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "called off: empty %d; after two undos the other track's note is there: %d", a, P.t[3].clip[2].nn);
    ok("table 12d: REC_CLIP called off twice on one slot leaves two steps: two undos do not reach the edit before them", a && P.t[3].clip[2].nn == 1, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 13-16. a scene's row put in above it, taken out above it, taken out at its own row, pasted over its row */
    rt_begin();
    C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);                 /* (an empty row under row 2: rows 3 on move down one) */
    a = q_rec_slot(1, 0) == 5 && Q.rec && Q.tr[1].clip == 5;
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 5, -1, -1, 2, 1, -1);
    snprintf(rt_why, sizeof rt_why, "followed to row 6: %d; %s", a, rt_say(1, 5, bad));
    ok("table 13: a row put in above it: the recording follows its clip to row 6 and is cut there (4 bars); no other clip changed", a && rt_clip(1, 5, 64) && !strcmp(P.t[1].clip[5].name, "CLIP 5") && !bad, rt_why);
    rt_begin();
    C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);                 /* (row 2 taken out: rows 3 on move up one) */
    a = q_rec_slot(1, 0) == 3 && Q.rec && Q.tr[1].clip == 3;
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 3, -1, -1, 2, -1, 1);
    snprintf(rt_why, sizeof rt_why, "followed to row 4: %d; %s", a, rt_say(1, 3, bad));
    ok("table 14: a row taken out above it: the recording follows its clip to row 4 and is cut there; no other clip changed", a && rt_clip(1, 3, 64) && !bad, rt_why);
    rt_begin();
    C(FC_SCENE_OP, -1, -1, 4, 3, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0;
    play(bar_s() * 1.0, 0);
    bad = rt_same(-1, -1, -1, -1, 5, -1, 4);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "ended, Record off: %d; other clips changed %d; after the undo: %s", a, bad, rt_say(1, 4, 0));
    ok("table 15: its own row taken out: the recording ends first (cut to 3 bars), the row goes; one undo gives the row back with the clip as cut", a && !bad && rt_clip(1, 4, 48), rt_why);
    rt_begin();
    C(FC_SCENE_OP, -1, -1, 0, 0, 0, 0), C(FC_SCENE_OP, -1, -1, 4, 1, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0 && !memcmp(&P.t[1].clip[4], &SNAP[1][0], sizeof SNAP[1][0]);
    play(bar_s() * 1.0, 0);
    bad = rt_same(-1, -1, -1, -1, -1, 0, 4);
    a = a && !memcmp(&P.t[1].clip[4], &SNAP[1][0], sizeof SNAP[1][0]);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "ended, the row pasted and left as pasted: %d; other clips changed %d; after the undo: %s", a, bad, rt_say(1, 4, 0));
    ok("table 16: a row pasted over its row: the recording ends first, the pasted clip is not touched; one undo gives back the clip as cut", a && !bad && rt_clip(1, 4, 48), rt_why);
    /* 17-19. CLIP_MOVE onto it and from it, CLIP_COPY and CLIP_PUT onto it: refused, the recording goes on; CLIP_COPY from it: taken, the clip as it
     * is (the owner's answer 1, 497) */
    rt_begin();
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    a = C(FC_CLIP_MOVE, 1, 0, 1, 4, 0, 0), b = C(FC_CLIP_MOVE, 1, 4, 1, 7, 0, 0);
    r1 = C(FC_CLIP_COPY, 1, 0, 1, 4, 0, 0);
    w = C(FC_CLIP_PUT, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 0.2, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    s1 = C(FC_CLIP_COPY, 1, 4, 1, 7, 0, 0);
    snprintf(rt_why, sizeof rt_why, "move onto %d, from %d; copy onto %d, from %d (clip 8 used %d); paste onto %d; %s", a, b, r1, s1, P.t[1].clip[7].used, w, rt_say(1, 4, bad));
    ok("table 17-19: CLIP_MOVE onto it and from it, CLIP_COPY and CLIP_PUT onto it are refused, CLIP_COPY from it taken; the recording goes on",
       a == -1000 && b == -1000 && r1 == -1000 && s1 == 0 && P.t[1].clip[7].used && w == -1000 && q_rec_slot(1, 0) == 4 && Q.rec && !bad, rt_why);
    /* 20. CLIP_OP on it: ended first; deleted it stays empty */
    rt_begin();
    C(FC_CLIP_OP, 1, 4, 0, 0, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0;
    play(bar_s() * 1.0, 0);
    b = !P.t[1].clip[4].used && P.t[1].clip[4].len == 16;
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "ended %d, the slot left empty a bar later %d; after the undo: %s", a, b, rt_say(1, 4, bad));
    ok("table 20: CLIP_OP deletes it: the recording ends first and the slot stays empty; one undo gives back the clip as cut", a && b && !bad && rt_clip(1, 4, 48), rt_why);
    rt_begin();
    C(FC_CLIP_OP, 1, 4, 1, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 20b: CLIP_OP doubles it: the recording ends first (3 bars), then doubled to 6 and kept so", rt_clip(1, 4, 96) && !Q.rec && !bad, rt_say(1, 4, bad));
    /* 21-23. TRACK_COPY onto its track and from it, TRACK_TYPE and BAKE on its track */
    rt_begin();
    C(FC_TRACK_COPY, 5, -1, 1, 0, 0, 0);
    a = q_rec_slot(1, 0) == 4 && Q.rec && P.t[5].clip[4].used;
    C(FC_TRACK_COPY, 1, -1, 3, 0, 0, 0);
    b = !Q.rec && q_rec_slot(1, 0) < 0;
    play(bar_s() * 1.0, 0);
    r1 = !memcmp(&P.t[1].clip[4], &SNAP[3][4], sizeof SNAP[3][4]);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "copied from: goes on %d; copied over: ended %d, the copy's slot left as copied %d; its undo: %s", a, b, r1, rt_say(1, 4, 0));
    ok("table 21: TRACK_COPY from its track: the recording goes on; over its track: it ends first (the track kept for undo holds the clip cut, 48) and the copy's clips are left as copied",
       a && b && r1 && rt_clip(1, 4, 48), rt_why);
    rt_begin();
    C(FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 22: TRACK_TYPE on its track: the recording ends first, cut to 3 bars, and is kept so", rt_clip(1, 4, 48) && !Q.rec && !bad, rt_say(1, 4, bad));
    rt_begin();
    C(FC_BAKE, 1, 0, 1, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    bad = rt_same(1, 4, 1, 0, -1, 0, -1);
    ok("table 23: BAKE on its track: the recording ends first, cut to 3 bars, and is kept so", rt_clip(1, 4, 48) && !Q.rec && !bad, rt_say(1, 4, bad));
    /* 24. a project made, and a project refused */
    rt_begin();
    C(FC_CLIP_HOLD, 2, 0, 0, 0, 0, 0);
    a = C(FC_PROJECT_LOAD, -1, -1, 0, 0, 0, 0);
    b = q_rec_slot(1, 0) == 4 && Q.rec && Q.playing && C(FC_CLIP_PUT, 2, 9, 0, 0, 0, 0) == 0;
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    snprintf(rt_why, sizeof rt_why, "a refused load: %d, nothing changed %d; after PROJECT_NEW: slot used %d len %d, Record %d", a, b, P.t[1].clip[4].used, P.t[1].clip[4].len, Q.rec);
    ok("table 24: a load refused changes nothing (the recording, Record, the clock, the clip held); PROJECT_NEW forgets the recording",
       a == -1000 && b && !P.t[1].clip[4].used && P.t[1].clip[4].len == 16 && !Q.rec, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 25. its loop's first page changed while it records: kept; the growth and the cut keep within CLIP_SPAN's limit */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 1.5, 0);
    C(FC_CLIP_SPAN, 1, 4, 1, -1, -1, 0);
    play(bar_s() * 1.0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    bad = rt_same(1, 4, -1, -1, -1, 0, -1);
    ok("table 25: the loop's first page moved to 2 while it records: refused, it records on; RECORD 0 at 2.5 bars gives its 3 bars from page 1 (461)",
       P.t[1].clip[4].la == 0 && rt_clip(1, 4, 48) && P.t[1].clip[4].pages == 3 && !Q.rec && !bad, rt_say(1, 4, bad));
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    C(FC_CLIP_SPAN, 1, 4, 14, -1, -1, 0);
    play(bar_s() * 4.5, 0);
    a = P.t[1].clip[4].la * 16 + P.t[1].clip[4].len;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    snprintf(rt_why, sizeof rt_why, "loop from page 15: it reached step %d while recording; cut: %s", a, rt_say(1, 4, 0));
    ok("table 25b: from page 15 it grows no further than CLIP_SPAN lets a clip reach (step 256), and is cut within it", a <= FD_NS && P.t[1].clip[4].la * 16 + P.t[1].clip[4].len <= FD_NS, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 26. LAUNCH AT the bar, the beat, at once: RECORD 2 ends it on its own clip's bar line */
    for (int lat = 2; lat >= 0; lat--) {
        rt_setup();
        C(FC_LAUNCH_AT, -1, -1, lat, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(bar_s() * 0.3, 0);                         /* the clip begins at 1.0 (bar), 0.5 (beat) or 0.3 (at once) of the clock's bars */
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 2.4, 0);                         /* (the clock at 2.7: its own 1.7, 2.2 or 2.4) */
        C(FC_RECORD, -1, -1, 2, 0, 0, 0);
        play(bar_s() * 0.4, 0);                         /* the clock at 3.1, past its own bar line */
        a = Q.rec;
        play(bar_s() * (lat == 2 ? 0.0 : lat == 1 ? 0.45 : 0.25), 0);       /* past its own line: 4.0 (bar), 3.5 (beat), 3.3 (at once) */
        snprintf(rt_why, sizeof rt_why, "LAUNCH AT %s: Record on past the clock's line %d; then %s", lat == 2 ? "the bar" : lat == 1 ? "the beat" : "once", a, rt_say(1, 4, 0));
        ok(lat == 2 ? "table 26a: LAUNCH AT the bar: RECORD 2 ends it on its own bar line, its whole bars kept"
           : lat == 1 ? "table 26b: LAUNCH AT the beat: RECORD 2 ends it on its own bar line, not the clock's; its whole bars kept"
                      : "table 26c: LAUNCH AT once: RECORD 2 ends it on its own bar line, not the clock's; its whole bars kept",
           (lat == 2 || a) && rt_clip(1, 4, lat == 2 ? 32 : 48) && !Q.rec && Q.tr[1].clip == 4, rt_why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_LAUNCH_AT, -1, -1, 2, 0, 0, 0);
    }
    /* Q9a. REC_CLIP on an empty slot its track's player already runs on (its clip deleted under it), ended before its bar: empty again */
    rt_setup();
    C(FC_NOTE_TOGGLE, 1, 4, 0, 72, 0, 0);
    SNAP[1][4] = P.t[1].clip[4];
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 4, 1, 0, 0, 0);
    play(bar_s() * 1.2, 0);
    C(FC_CLIP_OP, 1, 4, 0, 0, 0, 0);
    a = Q.tr[1].clip == 4;
    play(bar_s() * 0.3, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    b = P.t[1].clip[4].len;
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    snprintf(rt_why, sizeof rt_why, "the player on the emptied slot %d; before its bar the clip was %d steps; after RECORD 0: used %d len %d, Record %d",
             a, b, P.t[1].clip[4].used, P.t[1].clip[4].len, Q.rec);
    ok("table Q9a: REC_CLIP on an empty slot its player runs on, ended before its bar: nothing grown, empty again", a && b == 16 && !P.t[1].clip[4].used && P.t[1].clip[4].len == 16 && !Q.rec, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* Q3. RECORD 2 before its clip began: at the line the slot is empty again, its wait withdrawn, what was playing plays on */
    rt_setup();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    bad = rt_same(-1, -1, -1, -1, -1, 0, -1);
    snprintf(rt_why, sizeof rt_why, "after the line: slot used %d, plays %d, waits %d, chosen %d, Record %d, other clips changed %d",
             P.t[1].clip[4].used, Q.tr[1].clip + 1, Q.tr[1].queued, P.t[1].clip_sel + 1, Q.rec, bad);
    ok("table Q3: RECORD 2 before its clip began: at the line the slot is empty, its wait withdrawn, clip 1 plays on and is the chosen clip",
       !P.t[1].clip[4].used && Q.tr[1].clip == 0 && Q.tr[1].queued == -1 && P.t[1].clip_sel == 0 && !Q.rec && !bad, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* Q12a, Q12b. REC_CLIP is refused on an own clip's slot (16 and up) and on a used clip with nothing in it but its length */
    rt_setup();
    C(FC_CLIP_SPAN, 1, 9, -1, 32, -1, 0);
    a = C(FC_REC_CLIP, 1, 20, 0, 0, 0, 0), b = C(FC_REC_CLIP, 1, 9, 0, 0, 0, 0);
    snprintf(rt_why, sizeof rt_why, "slot 21: %d; a used clip of 32 steps and no notes: %d, now len %d name '%s'; Record %d", a, b, P.t[1].clip[9].len, P.t[1].clip[9].name, Q.rec);
    ok("table Q12: REC_CLIP refused on an own clip's slot and on a used clip with no notes; that clip kept as it was", a == -1000 && b == -1000 && P.t[1].clip[9].len == 32 && !P.t[1].clip[9].name[0] && !Q.rec, rt_why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}

/* ------------------------------------------------------------------ a move's undo and the chosen clip, a wait kept, the history's limit (BETA-18-REVIEW-6 Q7, Q8, Q10, docs/M0-AUDIT.md 386-388) */
static void test_move_more(void)
{
    char why[600];
    int i, sel_u, sel_r, q2, plays2, both, at0, at5, items_r, src_r, own;
    /* Q7: a move within the track undone and redone: the chosen clip goes with the clip */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    C(FC_LAUNCH, 1, 0, 4, 0, 0, 0);                     /* (clip 1 chosen) */
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    sel_u = P.t[1].clip_sel;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    sel_r = P.t[1].clip_sel;
    P.sclip[0][0].used = 1;                             /* .. and a return's: its clip 1 a clip, chosen, moved to 4 (399: a real move) */
    C(FC_LAUNCH, FD_NT, 0, 4, 0, 0, 0);
    i = C(FC_CLIP_MOVE, FD_NT, 0, FD_NT, 3, 0, 0);
    q2 = P.ssel[0] == 3 && P.sclip[0][3].used && !P.sclip[0][0].used;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "chosen after the undo %d (clip 1 back there), after the redo %d; return A's move %d (chosen 4 and moved %d), its chosen after the undo %d",
             sel_u + 1, sel_r + 1, i, q2, P.ssel[0] + 1);
    ok("an undo of a move within a track puts the chosen clip back with the clip, a redo takes it again; a return's the same", sel_u == 0 && sel_r == 5 && i == 0 && q2 && P.ssel[0] == 0, why);
    /* 398 (b): clip 1 moved onto slot 3 while slot 3 (another clip) is chosen: the undo gives back the chosen clip as it was before the move, slot 3 */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 2, 0, 62, 0, 0);
    C(FC_LAUNCH, 1, 2, 4, 0, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 2, 0, 0);
    i = P.t[1].clip_sel;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "chosen 3, clip 1 moved onto it: chosen %d; after the undo: chosen %d, slot 3 holds its own clip again %d", i + 1, P.t[1].clip_sel + 1, P.t[1].clip[2].nn && P.t[1].clip[2].n[0].pitch == 62);
    ok("398 (b): an undo of a move onto the chosen slot gives back the chosen clip as before the move", i == 2 && P.t[1].clip_sel == 2 && P.t[1].clip[2].n[0].pitch == 62, why);
    /* .. the redo of the timeline's items and an own clip's session clip */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    C(FC_ARR_LAY, 1, -1, 0, 16, 0, 0), C(FC_ARR_LAY, 1, -1, 32, 16, 0, 0);
    own = C(FC_ARR_EDIT, 1, -1, 32, 6, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 9, 0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    items_r = P.t[1].na >= 1 && P.t[1].arr[0].clip == 9;
    src_r = own >= FD_NC && P.t[1].clip[own].src == 9;
    snprintf(why, sizeof why, "after the redo: the item plays clip %d, the own clip %d is made from %d", P.t[1].arr[0].clip + 1, own, own >= FD_NC ? P.t[1].clip[own].src + 1 : -1);
    ok("a redo of a move within a track takes the timeline's items and an own clip's session clip with it again", items_r && src_r, why);
    /* Q8: a playing clip moved to another track while another clip of its track waits: the wait is kept */
    fresh();
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 2, 0, 62, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_LAUNCH, 1, 2, 0, 0, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 2, 4, 0, 0);
    q2 = Q.tr[1].queued == 2;
    play(bar_s() * 0.8, 0);
    plays2 = Q.tr[1].clip == 2;
    snprintf(why, sizeof why, "after the move the track waits for %d (clip 3: 2); at the bar it plays %d", Q.tr[1].queued, Q.tr[1].clip + 1);
    ok("a playing clip moved to another track keeps another clip's wait on the track it left; that clip starts at the bar", q2 && plays2, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* Q10: a move at the history's limit: its joined steps leave the history together, never half of it */
    fresh();
    for (i = 0; i < 3; i++)
        C(FC_NOTE_TOGGLE, 1, 0, i * 4, 60 + i, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);                  /* two steps, joined */
    for (i = 0; i < FD_NUNDO - 1; i++)
        C(FC_NOTE_TOGGLE, 3, i % 16, i / 16, 70, 0, 0);      /* one less than it holds: the history overflows by one */
    for (i = 0; i < FD_NUNDO + 2; i++)
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    at0 = P.t[1].clip[0].nn, at5 = P.t[1].clip[5].nn;
    both = at0 && at5;
    snprintf(why, sizeof why, "after every undo: clip 1 holds %d notes, clip 6 %d", at0, at5);
    ok("a move at the history's limit leaves it whole: every undo leaves the clip in one slot, never in both", !both && (at0 == 3) != (at5 == 3), why);
}

/* ------------------------------------------------------------------ the clip held: its locks by the devices as they were, its sound in use; the locks a move or a paste
 * leaves (BETA-18-REVIEW-6 Q11 a, b, S9, docs/M0-AUDIT.md 389-390) */
static void test_held_more(void)
{
    char why[600];
    int r_other, r_same, n_other, n_same, ok_other, slot, m_none, m_kind, nl_none;
    /* Q11a: a clip with a lock on track 2's DRIVE held; DRIVE then swapped for EQ; pasted onto track 3 (a DRIVE) and onto track 2 (none now) */
    fresh();
    w_insadd(1, -1, IN_DRIVE), w_insadd(2, -1, IN_DRIVE);
    C(FC_NOTE_PUT, 1, 0, 0, 48, 100, 0);
    lock_at(1, 0, DV_INS1, 0, 0, 0.2f);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    C(FC_INSERT_SET, 1, -1, 0, IN_EQ, 0, 0);
    r_other = C(FC_CLIP_PUT, 2, 5, 0, 0, 0, 0), n_other = P.t[2].clip[5].nl;
    ok_other = n_other == 1 && P.t[2].clip[5].l[0].inst == P.t[2].id_ins[0];
    r_same = C(FC_CLIP_PUT, 1, 6, 0, 0, 0, 0), n_same = P.t[1].clip[6].nl;
    snprintf(why, sizeof why, "onto track 3 (a DRIVE): answer %d, locks %d, on its DRIVE %d; onto track 2 (its DRIVE now an EQ): answer %d, locks %d (naming %u, its EQ %u)",
             r_other, n_other, ok_other, r_same, n_same, n_same ? P.t[1].clip[6].l[0].inst : 0, P.t[1].id_ins[0]);
    ok("a held clip's locks go by the devices as they were when it was held: onto another track's DRIVE kept; onto its own track, whose DRIVE is gone, not pasted and counted",
       r_other == 0 && ok_other && r_same == 1 && n_same == 0, why);
    /* S9: the answer of a move to another track: the locks that did not fit */
    fresh();
    w_insadd(1, -1, IN_DRIVE), w_insadd(2, -1, IN_DRIVE);
    C(FC_NOTE_PUT, 1, 0, 0, 48, 100, 0), C(FC_NOTE_PUT, 1, 1, 0, 48, 100, 0);
    lock_at(1, 0, DV_INS1, 0, 0, 0.2f), lock_at(1, 0, DV_INS1, 0, 4, 0.4f);
    lock_at(1, 1, DV_INS1, 0, 0, 0.2f);
    m_none = C(FC_CLIP_MOVE, 1, 0, 3, 3, 0, 0), nl_none = P.t[3].clip[3].nl;
    m_kind = C(FC_CLIP_MOVE, 1, 1, 2, 3, 0, 0);
    snprintf(why, sizeof why, "two locks onto track 4 (no DRIVE): answer %d, locks there %d; one onto track 3 (a DRIVE): answer %d", m_none, nl_none, m_kind);
    ok("CLIP_MOVE to another track answers with how many locks did not fit", m_none == 2 && nl_none == 0 && m_kind == 0, why);
    /* Q11b: an audio clip held (cut): its sound's place is in use, a recording does not go over it */
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    P.t[3].clip[0].used = 1, P.t[3].clip[0].au = 1;     /* (as if recorded into the track's first place) */
    C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0), C(FC_CLIP_OP, 3, 0, 0, 0, 0, 0);
    slot = C(FC_AUDIO_REC, 3, 1, 1, RS_IN, 0, 0);
    C(FC_AUDIO_REC, 3, 1, 2, 0, 0, 0);
    snprintf(why, sizeof why, "the held clip plays place 1; a new recording goes into place %d", slot + 1);
    ok("a held audio clip's sound is in use: a recording on its track takes another place", slot >= 1, why);
    /* Q12f: the engine's own growth and cut of a recording, made while it plays and not by a command, reach the clients and the save */
    {
        uint32_t r0, r1, r2, r3;
        int len1, mk;
        fresh();
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        r0 = fd_rev();
        play(bar_s() * 1.5, 0);
        r1 = fd_rev(), len1 = P.t[1].clip[4].len;
        C(FC_RECORD, -1, -1, 2, 0, 0, 0);
        r2 = fd_rev();
        play(bar_s() * 0.6, 0);
        r3 = fd_rev();
        {
            fd_dirty d;
            fd_dirty_take(&d);
            mk = (int)(d.clip[1][0] >> 4 & 1);
        }
        snprintf(why, sizeof why, "the clients' count: %u after REC_CLIP, %u after it grew to %d steps; %u at RECORD 2, %u after its cut to %d; the clip marked changed %d",
                 r0, r1, len1, r2, r3, P.t[1].clip[4].len, mk);
        ok("a recording's growth and its cut at the bar line count as changes of the project: the count moves on and the clip is marked changed",
           r1 > r0 && len1 > 16 && r3 > r2 && P.t[1].clip[4].len == 32 && mk, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
}

/* ------------------------------------------------------------------ the reader's findings on 8977293 (docs/M0-AUDIT.md 392): B a launch of the clip being recorded
 * into, and a restart; C an undo's length; D a bake; E the player and the chosen clip before; F a triplet feel; G RECORD 2 at a count-in's end */
static int KT(int op, int t, int b, const char *text)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, 0, b, 0, 0 };
    fd_reply r;
    return fd_cmd_apply(&k, text, text ? (int)strlen(text) : 0, &r) ? r.result : -1000;
}
static void test_rec_reader(void)
{
    char why[700];
    int a, b, pos0, pos1, q, bad;
    /* B1. its own slot launched, and its row's scene with no note in it yet: nothing changes, no restart */
    for (int note_in = 0; note_in < 2; note_in++) {
        rt_setup();
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        if (note_in)
            play(0.25, 0), note(1, 60, 0.2), play(bar_s() * 2.0 - 0.45, 0);
        else
            play(bar_s() * 2.0, 0);
        pos0 = Q.tr[1].pos;
        C(FC_LAUNCH, 1, 4, 1, 0, 0, 0), C(FC_SCENE, -1, -1, 4, 0, 0, 0), C(FC_LAUNCH, 1, 4, 0, 0, 0, 0);
        q = Q.tr[1].queued;
        play(bar_s() * 1.1, 0);
        pos1 = Q.tr[1].pos;
        a = q_rec_slot(1, 0) == 4 && Q.rec && Q.tr[1].clip == 4;
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        bad = rt_same(1, 4, -1, -1, -1, 0, -1);
        snprintf(why, sizeof why, "%s; after its launch at once, its row's scene and its launch: waits %d; a bar on its step %d (was %d), recording %d; RECORD 0: %s",
                 note_in ? "a note in it" : "nothing in it yet", q, pos1, pos0, a, rt_say(1, 4, bad));
        ok(note_in ? "B1: the clip being recorded into (a note in it) launched, at once and at the bar, and its row's scene: nothing changes, it plays on and records; 4 bars"
                   : "B1: the clip being recorded into (nothing in it yet) launched and its row's scene: nothing changes, not stopped; 4 bars",
           q == -1 && pos1 > pos0 && a && rt_clip(1, 4, 64) && !bad, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* B2. what starts its playhead again ends it first, cut: PLAY a 2, a sequencer put on */
    rt_begin();
    C(FC_PLAY, -1, -1, 2, 0, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0 && rt_clip(1, 4, 48);
    play(bar_s() * 1.0, 0);
    ok("B2: PLAY a 2 (all again from the start) ends the recording first: 3 bars, Record off, kept so", a && rt_clip(1, 4, 48) && !Q.rec, rt_say(1, 4, 0));
    rt_begin();
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    a = !Q.rec && rt_clip(1, 4, 48);
    play(bar_s() * 1.0, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    ok("B2: SEQ_TYPE on its track ends it first: 3 bars, Record off; the sequencer's undo leaves the clip as cut", a && rt_clip(1, 4, 48) && !Q.rec, rt_say(1, 4, 0));
    rt_setup();                                         /* .. and while it waits to begin, where no playhead of its starts again: called off by SEQ_TYPE itself (399) */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    C(FC_SEQ_TYPE, 1, -1, SQ_TUMBLE, 0, 0, 0);
    a = !Q.rec && q_rec_slot(1, 0) < 0 && !P.t[1].clip[4].used;
    play(bar_s() * 1.0, 0);
    snprintf(why, sizeof why, "called off %d; a bar on: slot used %d, plays %d", a, P.t[1].clip[4].used, Q.tr[1].clip + 1);
    ok("B2: SEQ_TYPE while the recording waits to begin calls it off: the slot empty, clip 1 plays on", a && !P.t[1].clip[4].used && Q.tr[1].clip == 0, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. a kit, a synth's chain onto a kit track (conversion), an effects rack: the track kept for undo holds the clip as cut */
    for (int how = 0; how < 3; how++) {
        size_t n;
        char *text;
        int r;
        fresh();
        C(FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0);            /* track 2 a kit, track 3 a synth with an effect */
        C(FC_INSERT_SET, 2, -1, 0, IN_DRIVE, 0, 0);
        text = how == 0 ? st_kit_text(&P, 1, "KIT", &n, 0) : how == 1 ? st_kit_text(&P, 2, "SYN", &n, 1) : st_kit_text(&P, 2, "RACK", &n, 3);
        settle();
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 2.5, 0);
        r = how == 0 ? KT(FC_KIT_LOAD, 1, 0, text) : how == 1 ? KT(FC_PRESET_LOAD, 1, 3, text) : KT(FC_KIT_LOAD, 1, 4, text);
        a = !Q.rec && rt_clip(1, 4, 48);
        play(bar_s() * 1.0, 0);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "loaded: %d; ended, cut, Record off: %d; after its undo: %s", r, a, rt_say(1, 4, 0));
        ok(how == 0 ? "B2: KIT_LOAD on its track ends it first; its undo gives back the track with the clip as cut"
           : how == 1 ? "B2: a synth's chain onto its kit track (the track converted) ends it first; its undo gives back the clip as cut"
                      : "B2: an effects rack onto its track ends it first; its undo gives back the clip as cut",
           r != -1000 && a && rt_clip(1, 4, 48) && !Q.rec, why);
        free(text);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* .. the kit browser's try with the Move's plain Record on: as at 3d12b29 */
    {
        size_t n;
        char *text;
        int r, u, len0;
        fresh();
        C(FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0);
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
        text = st_kit_text(&P, 1, "KIT", &n, 0);
        C(FC_NOTE_TOGGLE, 1, 0, 0, 36, 0, 0);
        settle();
        C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
        C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        play(bar_s() * 1.5, 0);
        len0 = P.t[1].clip[0].len;
        r = KT(FC_KIT_LOAD, 1, 0, text);
        play(0.2, 0);
        {
            const fd_cmd k = { FC_UNDO, 0, 0, 1, -1, -1, -1, 0, 1, 0, 0 };
            fd_reply rr;
            u = fd_cmd_apply(&k, 0, 0, &rr) ? rr.result : -1000;
        }
        play(0.2, 0);
        snprintf(why, sizeof why, "plain Record: loaded %d, tried off %d; Record %d, plays clip %d, its length %d (was %d), notes %d", r, u, Q.rec, Q.tr[1].clip + 1, P.t[1].clip[0].len, len0, P.t[1].clip[0].nn);
        ok("the kit browser's try with the Move's plain Record on is as at 3d12b29: the kit tried and taken off, Record on, the clip playing as it was",
           r >= 0 && u == 1 && Q.rec && Q.tr[1].clip == 0 && P.t[1].clip[0].len == len0 && P.t[1].clip[0].nn == 1, why);
        free(text);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* C. a note in bar 1, UNDO in bar 1: the clip left is a bar (the bars begun), not as far as it had grown; its redo the same length with the note */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(0.2, 0), note(1, 60, 0.15), play(bar_s() * 0.3, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = P.t[1].clip[4].len, b = P.t[1].clip[4].nn;
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    snprintf(why, sizeof why, "after the undo: len %d, notes %d; after the redo: len %d, notes %d; Record %d", a, b, P.t[1].clip[4].len, P.t[1].clip[4].nn, Q.rec);
    ok("C: an undo reaching the recording leaves the clip at the bars begun (16), and its redo brings the note back at that length", a == 16 && b == 0 && P.t[1].clip[4].len == 16 && P.t[1].clip[4].nn == 1 && !Q.rec, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* D. BAKE on its own slot, waiting and begun: the recording ends (or is called off) before anything else, the bake refused (nothing to bake) */
    rt_setup();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 0.3, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    a = C(FC_BAKE, 1, 4, 1, 0, 0, 0);
    b = !Q.rec && !P.t[1].clip[4].used && q_rec_slot(1, 0) < 0;
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 2.0, 0);
    snprintf(why, sizeof why, "waiting: bake %d, called off %d; two bars later the slot used %d len %d", a, b, P.t[1].clip[4].used, P.t[1].clip[4].len);
    ok("D: BAKE on the slot waiting to be recorded: the recording called off first, the slot empty and kept so", a == -1000 && b && !P.t[1].clip[4].used && P.t[1].clip[4].len == 16, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    rt_begin();
    a = C(FC_BAKE, 1, 4, 1, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    snprintf(why, sizeof why, "begun: bake %d; %s", a, rt_say(1, 4, 0));
    ok("D: BAKE on the slot being recorded: ended first, cut to 3 bars, Record off, kept so", a == -1000 && rt_clip(1, 4, 48) && !Q.rec, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    rt_begin();                                         /* 398 (a): the refusals that need no run change nothing: bars out of range, no MIDI effect on */
    a = C(FC_BAKE, 1, 0, 0, 0, 0, 0), b = C(FC_BAKE, 1, 0, 1, 1, 0, 0);
    snprintf(why, sizeof why, "BAKE of 0 bars %d, after the MIDI effects with none on %d; recording %d, Record %d", a, b, q_rec_slot(1, 0) == 4, Q.rec);
    ok("398 (a): a BAKE refused before its run (bars, no MIDI effect) leaves the recording on its track as it was", a == -1000 && b == -1000 && q_rec_slot(1, 0) == 4 && Q.rec, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* E. the player's clip and the chosen clip before REC_CLIP follow their rows: a row put in above them, their own row taken out; in a count-in and running */
    for (int how = 0; how < 3; how++) {
        rt_setup();
        if (how < 2) {                                  /* in a count-in: clip 6 on the player, chosen, the clock stopped */
            C(FC_LAUNCH, 1, 5, 2, 0, 0, 0);
            C(FC_HOST_SET, -1, -1, 2, 1, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        } else {
            C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 5, 1, 0, 0, 0);
            play(bar_s() * 0.3, 0);
        }
        C(FC_REC_CLIP, 1, 1, 0, 0, 0, 0);               /* row 2: above the clip it held */
        C(FC_SCENE_OP, -1, -1, how == 1 ? 5 : 2, how == 1 ? 3 : 2, 0, 0);      /* a row put in under row 3; or row 6 taken out */
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        snprintf(why, sizeof why, "%s: after RECORD 0 the player %d, chosen %d (clip 6's notes now in slot %d)", how == 0 ? "count-in, a row put in" : how == 1 ? "count-in, its row taken out" : "running, a row put in",
                 Q.tr[1].clip + 1, P.t[1].clip_sel + 1, P.t[1].clip[6].nn ? 7 : P.t[1].clip[5].nn ? 6 : 0);
        ok(how == 0 ? "E: in a count-in, a row put in above the player's clip: called off, the player and the chosen clip on that clip in its new row (7)"
           : how == 1 ? "E: in a count-in, the player's clip's own row taken out: called off, the player stopped, the chosen clip where a row's delete leaves it (6)"
                      : "E: running, a row put in above the playing clip: called off, it plays on in row 7 and is chosen",
           how == 1 ? Q.tr[1].clip == -1 && P.t[1].clip_sel == 5 : Q.tr[1].clip == 6 && P.t[1].clip_sel == 6 && P.t[1].clip[6].nn == 1, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
    }
    /* F. a triplet feel: a bar of the clip is its page of 12 live steps. Its FEEL can no longer be set while it records (461), so the feel is put on
     * the clip's data directly, as no command can, to keep the count's own check */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    a = set(1, 4, DV_SEQ, CL_FEEL, 1);
    P.t[1].clip[4].feel = 1;
    play(bar_s() * 2.5, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    play(0.05, 0);
    snprintf(why, sizeof why, "FEEL set while it records: taken %d; a triplet feel, two and a half bars: %s", a, rt_say(1, 4, 0));
    ok("F: FEEL set while it records is refused; with a triplet feel the recording counts its bars by its pages as they play: 3 begun", !a && P.t[1].clip[4].feel && P.t[1].clip[4].len == 48, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* F2. its speed changed while it records: the recording ends first, cut to its bars at the speed it had (2 begun at 1.5 bars), then the speed
     * changes; by a command, and by a change no command made (the engine finds it on its next stretch) */
    for (int how = 0; how < 2; how++) {
        rt_setup();
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 1.5, 0);
        if (how == 0)
            set(1, 4, DV_SEQ, CL_SPEED, 4);
        else
            P.t[1].clip[4].speed = 4;
        play(0.05, 0);
        a = !Q.rec && q_rec_slot(1, 0) < 0;
        play(bar_s() * 1.0, 0);
        snprintf(why, sizeof why, "%s at 1.5 bars: ended %d; a bar on: %s, speed %d", how ? "speed set with no command" : "SPEED set (PARAM_SET)", a, rt_say(1, 4, 0), P.t[1].clip[4].speed);
        if (how)
            ok("F2: its speed changed by no command: ended on the next stretch, cut to the 2 bars begun at the speed it had",
               a && rt_clip(1, 4, 32) && P.t[1].clip[4].pages == 2 && P.t[1].clip[4].speed == 4, why);
        else
            ok("F2: SPEED set while it records is refused (461): it records on at its speed",
               !a && q_rec_slot(1, 0) == 4 && Q.rec && P.t[1].clip[4].speed == 5 && P.t[1].clip[4].len >= 32, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* .. with the Move's plain Record on and no REC_CLIP: a speed change changes Record and the clip as at 3d12b29 */
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
    settle();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(bar_s() * 1.5, 0);
    set(1, 0, DV_SEQ, CL_SPEED, 4);
    play(bar_s() * 1.0, 0);
    snprintf(why, sizeof why, "plain Record: Record %d, plays %d, len %d, speed %d", Q.rec, Q.tr[1].clip + 1, P.t[1].clip[0].len, P.t[1].clip[0].speed);
    ok("F2: with the Move's plain Record a speed change leaves Record on and the clip as it was but its speed, as at 3d12b29", Q.rec && Q.tr[1].clip == 0 && P.t[1].clip[0].len == 16 && P.t[1].clip[0].speed == 4, why);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* G. RECORD 2 in the stretch where the count-in's end is reached and the clock not yet started */
    {
        int found = 0, tries = 0;
        for (int bpm = 120; bpm < 160 && !found; bpm++, tries++) {
            rt_setup();
            w_bpm((float)bpm);
            C(FC_HOST_SET, -1, -1, 2, 1, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
            C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
            for (int k = 0; k < 4000 && !Q.playing; k++) {
                w_render(128);
                if (!Q.playing && q_counting() <= 0) {
                    found = 1;
                    break;
                }
            }
            if (!found)
                C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
        }
        if (found) {
            C(FC_RECORD, -1, -1, 2, 0, 0, 0);
            play(bar_s() * 1.0, 0);
            snprintf(why, sizeof why, "found at the %d-th tempo; after RECORD 2: playing %d, Record %d, slot used %d", tries, Q.playing, Q.rec, P.t[1].clip[4].used);
            ok("G: RECORD 2 at a count-in's very end calls it off: the clock does not start, Record off, the slot empty", !Q.playing && !Q.rec && !P.t[1].clip[4].used, why);
        } else
            ok("G: RECORD 2 at a count-in's very end (the stretch was not reached at any tempo tried)", 0, "not reached");
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_HOST_SET, -1, -1, 2, 0, 0, 0);
    }
}

/* ------------------------------------------------------------------ an audio track's clips across tracks (S10's third part, J, docs/M0-AUDIT.md 393; between audio tracks since 604: cliptest.c) */
static void test_audio_across(void)
{
    char why[900], *t1;
    int cp, pt, mv, onto, within, heard, saved, src_kept, wi_au, left, aa, sp, sm;
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);                /* track 4 audio: its clip 1 plays its first sound place */
    P.t[3].clip[0].used = 1, P.t[3].clip[0].au = 1;
    C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);               /* track 2 a synth, a note in its clip 1 */
    cp = C(FC_CLIP_COPY, 3, 0, 1, 7, 0, 0);             /* audio onto the synth: copy, paste, move */
    C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0);
    pt = C(FC_CLIP_PUT, 1, 8, 0, 0, 0, 0);
    onto = C(FC_CLIP_COPY, 1, 0, 3, 5, 0, 0);           /* the synth's onto the audio track */
    within = C(FC_CLIP_COPY, 3, 0, 3, 4, 0, 0);         /* within the audio track */
    wi_au = P.t[3].clip[4].au;
    left = !P.t[1].clip[7].used && !P.t[1].clip[8].used && !P.t[3].clip[5].used;
    settle();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 7, 1, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    heard = (int)total(1);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    t1 = clips_of(1);
    saved = strstr(t1, "\"au\":[1") != 0;
    free(t1);
    mv = C(FC_CLIP_MOVE, 3, 0, 1, 9, 0, 0);
    src_kept = P.t[3].clip[0].used && P.t[3].clip[0].au == 1;
    C(FC_TRACK_TYPE, 5, -1, 3, 0, 0, 0);                /* another audio track; and the synth's clip pasted and moved onto the audio track (399) */
    aa = C(FC_CLIP_COPY, 3, 0, 5, 2, 0, 0);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    sp = C(FC_CLIP_PUT, 3, 6, 0, 0, 0, 0), sm = C(FC_CLIP_MOVE, 1, 0, 3, 7, 0, 0);
    left = left && P.t[5].clip[2].used && P.t[5].clip[2].au && !P.t[3].clip[6].used && !P.t[3].clip[7].used && P.t[1].clip[0].nn == 1;
    snprintf(why, sizeof why, "audio onto the synth: copy %d (its clip 8 names place %d), paste %d (clip 9 place %d), move %d (the audio track keeps its clip %d); the synth's clip onto the audio track: %d"
             " (clip 6 place %d, notes %d); within the audio track: %d (place %d). The synth's copy played: %d notes heard; saved with its place: %d",
             cp, P.t[1].clip[7].au, pt, P.t[1].clip[8].au, mv, src_kept, onto, P.t[3].clip[5].au, P.t[3].clip[5].nn, within, wi_au, heard, saved);
    snprintf(why + strlen(why), sizeof why - strlen(why), "; onto another audio track %d; the synth's pasted onto audio %d, moved onto audio %d", aa, sp, sm);
    ok("an audio track's clip is copied, pasted and moved within its own track or to another audio track (604), never onto a track of notes; no track's notes go onto an audio track",
       cp == -1000 && pt == -1000 && mv == -1000 && onto == -1000 && aa == 0 && sp == -1000 && sm == -1000 && src_kept && within == 0 && wi_au == 1 && left
       && heard == 0 && !saved, why);
}

/* ------------------------------------------------------------------ the second reader's findings on 8977293..da3b7dc (docs/M0-AUDIT.md 395-399) */
static void test_rec_reader2(void)
{
    char why[800];
    int a, b, c0;
    /* 395 (1): its loop moved to page 16 and back while it records, 5 bars begun, UNDO: the clip put back whole, within 256 steps */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    C(FC_CLIP_SPAN, 1, 4, 15, -1, -1, 0), C(FC_CLIP_SPAN, 1, 4, 0, -1, -1, 0);
    play(bar_s() * 4.5, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = P.t[1].clip[4].la * 16 + P.t[1].clip[4].len;
    snprintf(why, sizeof why, "after the undo: la %d len %d pages %d: it reaches step %d", P.t[1].clip[4].la, P.t[1].clip[4].len, P.t[1].clip[4].pages, a);
    ok("395 (1): an undo reaching the recording puts back a clip whole: its loop within 256 steps, its pages no more than 16", a <= FD_NS && P.t[1].clip[4].pages <= FD_NPAGE && !Q.rec, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 395 (2): REC_CLIP into a used blank slot (track 5's first, as a new track has it), 2.5 bars, nothing played, UNDO: the slot as it was, not played,
     * nothing waits, the chosen clip as before; and REC_CLIP is taken there again */
    rt_setup();
    {
        static fd_clip before;
        const int sel = P.t[4].clip_sel;
        before = P.t[4].clip[0];
        c0 = before.used;
        C(FC_REC_CLIP, 4, 0, 0, 0, 0, 0);
        play(bar_s() * 2.5, 0);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        a = !memcmp(&P.t[4].clip[0], &before, sizeof before) && Q.tr[4].clip != 0 && Q.tr[4].queued == -1 && P.t[4].clip_sel == sel && !Q.rec;
        snprintf(why, sizeof why, "the slot used %d before; after the undo: as it was, stopped, no wait, chosen as before %d (len %d, plays %d, waits %d, chosen %d, was %d, Record %d)",
                 c0, a, P.t[4].clip[0].len, Q.tr[4].clip + 1, Q.tr[4].queued, P.t[4].clip_sel + 1, sel + 1, Q.rec);
        b = C(FC_REC_CLIP, 4, 0, 0, 0, 0, 0);
        snprintf(why + strlen(why), sizeof why - strlen(why), "; REC_CLIP again: %d", b);
        ok("395 (2): the undo of REC_CLIP into a used blank slot puts the slot back exactly, stops it, clears the wait, the chosen clip as before; it records there again",
           c0 && a && b == 0, why);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 453: undo and redo never change the shape of a clip through a step kept while REC_CLIP recorded into it: the take's length stays and its
     * playhead in phase. A note in bar 1 or bar 2 of a 2-bar take, a step toggled, a knob's lock: ended, then undo, redo, undo */
    for (int how = 0; how < 4; how++) {
        int u1l, u1n, r1l, r1n, u2l, ph = 1, want = how < 2 ? 32 : 16;
        rt_setup();
        if (how == 3)
            w_insadd(1, -1, IN_DRIVE);
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        if (how < 2) {
            play(bar_s() * (how ? 1.25 : 0.25), 0), note(1, 60, 0.15);
            play(bar_s() * 1.6 - bar_s() * (how ? 1.25 : 0.25) - 0.15, 0);
        } else {
            play(bar_s() * 0.5, 0);
            if (how == 2)
                C(FC_NOTE_TOGGLE, 1, 4, 2, 64, 0, 0);
            else
                set(1, -1, DV_INS1, 0, 0.3f);           /* a knob turned with Record on: a lock on the step playing */
            play(bar_s() * 0.3, 0);
        }
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), u1l = P.t[1].clip[4].len, u1n = P.t[1].clip[4].nn + P.t[1].clip[4].nl, ph &= rt_phase(1, 4);
        play(0.1, 0), ph &= rt_phase(1, 4);
        C(FC_UNDO, -1, -1, 1, 0, 0, 0), r1l = P.t[1].clip[4].len, r1n = P.t[1].clip[4].nn + P.t[1].clip[4].nl, ph &= rt_phase(1, 4);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), u2l = P.t[1].clip[4].len, ph &= rt_phase(1, 4);
        snprintf(why, sizeof why, "%s; ended at %d steps: undo len %d (notes and locks %d); redo len %d (%d); undo len %d; the playhead in phase throughout %d",
                 how == 0 ? "a note in bar 1" : how == 1 ? "a note in bar 2" : how == 2 ? "a step toggled in bar 1" : "a knob's lock in bar 1", want, u1l, u1n, r1l, r1n, u2l, ph);
        if (how == 2) {                                 /* (a step toggled while it records is refused now, 461: its own check below) */
            C(FC_PLAY, -1, -1, 0, 0, 0, 0);
            continue;
        }
        ok(how == 0 ? "453: a note in bar 1 of a 2-bar take, ended, undone, redone, undone: 32 steps throughout, in phase"
           : how == 1 ? "453: a note in bar 2 of a 2-bar take: 32 steps throughout, in phase"
           : how == 2 ? "453: a step toggled while it records, ended at a bar: undo, redo, undo keep its 16 steps, in phase"
                      : "453: a knob's lock recorded while it records, ended at a bar: undo, redo, undo keep its 16 steps, in phase",
           u1l == want && u1n == 0 && r1l == want && r1n == 1 && u2l == want && ph, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 463: a live undo where the step's clip had grown further than the cut: its first note in bar 2, UNDO at 1.6 bars while it records */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 1.25, 0), note(1, 60, 0.15), play(bar_s() * 0.35 - 0.15, 0);
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    a = P.t[1].clip[4].len == 32 && P.t[1].clip[4].nn == 0 && rt_phase(1, 4) && !Q.rec;
    play(0.1, 0);
    a = a && rt_phase(1, 4);
    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    snprintf(why, sizeof why, "undone while it records: 32 steps, no note, in phase %d; redone: %s, in phase %d", a, rt_say(1, 4, 0), rt_phase(1, 4));
    ok("463: a live undo of a note in bar 2: the take's 2 bars kept (the step had 48), in phase; its redo the same with the note",
       a && P.t[1].clip[4].len == 32 && P.t[1].clip[4].nn == 1 && rt_phase(1, 4), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 453 (b): CLIP_LEN and the clip's LENGTH value while it records: shape commands, the recording ends first */
    for (int how = 0; how < 2; how++) {
        rt_setup();
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 1.5, 0);
        if (how)
            set(1, 4, DV_SEQ, CL_LEN, 24);
        else
            C(FC_CLIP_LEN, 1, 4, 24, 0, 0, 0);
        a = !Q.rec && q_rec_slot(1, 0) < 0;
        play(bar_s() * 1.0, 0);
        snprintf(why, sizeof why, "%s 24 at 1.5 bars: ended %d; a bar on: len %d, recording %d", how ? "LENGTH set" : "CLIP_LEN", a, P.t[1].clip[4].len, q_rec_slot(1, 0) >= 0);
        ok(how ? "461: the clip's LENGTH set while it records is refused: it records on" : "461: CLIP_LEN while it records is refused: it records on",
           !a && P.t[1].clip[4].len >= 32 && q_rec_slot(1, 0) == 4 && Q.rec, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 454: the move's undo reverses only what the move did to the chosen clip */
    for (int how = 0; how < 2; how++) {
        int u, r2, u2;
        fresh();
        C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_TOGGLE, 1, 5, 0, 62, 0, 0), C(FC_NOTE_TOGGLE, 1, 7, 0, 64, 0, 0);
        C(FC_LAUNCH, 1, 5, 4, 0, 0, 0);                 /* clip 6 chosen */
        C(FC_CLIP_MOVE, 1, 0, 1, 2, 0, 0);              /* clip 1 to slot 3: the chosen clip stays 6 */
        C(FC_LAUNCH, 1, how ? 7 : 2, 4, 0, 0, 0);       /* then the moved clip (3), or clip 8, chosen */
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), u = P.t[1].clip_sel;
        C(FC_UNDO, -1, -1, 1, 0, 0, 0), r2 = P.t[1].clip_sel;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), u2 = P.t[1].clip_sel;
        snprintf(why, sizeof why, "clip 6 chosen, clip 1 moved to 3, then %s chosen: undo %d, redo %d, undo %d", how ? "clip 8" : "the moved clip", u + 1, r2 + 1, u2 + 1);
        ok(how ? "454: a clip chosen after the move that it did not touch stays chosen through undo, redo and undo"
               : "454: the moved clip chosen at its new slot follows it back on undo, forth on redo, back again",
           how ? u == 7 && r2 == 7 && u2 == 7 : u == 0 && r2 == 2 && u2 == 0, why);
    }
    /* 455: CLIP_LEN and an audio recording's landing keep the clip within its 256 steps, its loop moved on first */
    fresh();
    C(FC_CLIP_SPAN, 1, 9, 8, -1, -1, 0);
    C(FC_CLIP_LEN, 1, 9, 256, 0, 0, 0);
    a = P.t[1].clip[9].la * 16 + P.t[1].clip[9].len;
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    C(FC_CLIP_SPAN, 3, 2, 8, -1, -1, 0);
    b = C(FC_AUDIO_REC, 3, 2, 1, RS_MIX, 0, 0);
    play(bar_s() * 20.0, 0);
    c0 = C(FC_AUDIO_REC, 3, 2, 0, 0, 0, 0);
    play(bar_s() * 1.0, 0);
    snprintf(why, sizeof why, "CLIP_LEN 256 with the loop from page 9: it reaches step %d, pages %d; an audio recording of 20 bars landed (begun %d, ended %d) in a slot whose loop is from page 9: "
             "la %d len %d, it reaches step %d, pages %d, plays place %d", a, P.t[1].clip[9].pages, b, c0, P.t[3].clip[2].la, P.t[3].clip[2].len,
             P.t[3].clip[2].la * 16 + P.t[3].clip[2].len, P.t[3].clip[2].pages, P.t[3].clip[2].au);
    snprintf(why + strlen(why), sizeof why - strlen(why), "; its sound from %.3f to %.3f of the take", (double)P.t[3].clip[2].as, (double)P.t[3].clip[2].ae);
    ok("455, 462: CLIP_LEN keeps a step clip within 256 steps; an audio landing keeps its whole stretch (256 steps for 20 bars, its sound's span untouched) and brings its loop's page down",
       a <= FD_NS && P.t[1].clip[9].pages <= FD_NPAGE && P.t[3].clip[2].au && P.t[3].clip[2].len == 256 && P.t[3].clip[2].la == 0
       && P.t[3].clip[2].ae > P.t[3].clip[2].as && P.t[3].clip[2].pages <= FD_NPAGE, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 456: REC_CLIP into the chosen used blank slot, called off before it began: the slot as it was, its used mark too */
    rt_setup();
    {
        static fd_clip before;
        C(FC_LAUNCH, 4, 0, 4, 0, 0, 0);
        before = P.t[4].clip[0];
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(bar_s() * 0.3, 0);
        a = C(FC_REC_CLIP, 4, 0, 0, 0, 0, 0);
        b = q_rec_clip(4) == 0;
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "used %d before; REC_CLIP taken %d, recording %d; called off: as it was %d (used %d), chosen %d", before.used, a, b,
                 !memcmp(&P.t[4].clip[0], &before, sizeof before), P.t[4].clip[0].used, P.t[4].clip_sel + 1);
        ok("456: REC_CLIP into the chosen used blank slot, called off before it began: the slot as it was, used, still chosen",
           a == 0 && b && before.used && !memcmp(&P.t[4].clip[0], &before, sizeof before) && P.t[4].clip_sel == 0, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 457: the guard itself, on four bad clips */
    {
        static fd_clip k4[4];
        int good = 0;
        for (int i = 0; i < 4; i++)
            m_clip_init(&k4[i]);
        k4[0].la = 16, k4[1].len = 0, k4[2].la = 15, k4[2].len = 80, k4[3].pages = 24;
        for (int i = 0; i < 4; i++) {
            m_clip_bound(&k4[i]);
            good += k4[i].la < FD_NPAGE && k4[i].len >= 1 && k4[i].la * 16 + k4[i].len <= FD_NS && k4[i].pages <= FD_NPAGE && k4[i].pages * 16 >= k4[i].la * 16 + k4[i].len;
        }
        snprintf(why, sizeof why, "la 16 -> %d; len 0 -> %d; la 15 len 80 -> len %d; pages 24 -> %d: %d of 4 within", k4[0].la, k4[1].len, k4[2].len, k4[3].pages, good);
        ok("457: m_clip_bound brings a loop past page 16, a length of 0, a loop past step 256 and 24 pages within", good == 4, why);
        m_clip_init(&k4[0]);                            /* 462: an audio clip (as an undo would put one back) with its loop from page 9 and a stretch of 256 */
        k4[0].au = 1, k4[0].la = 8, k4[0].len = 256, k4[0].as = 0.1f, k4[0].ae = 0.9f;
        m_clip_bound(&k4[0]);
        snprintf(why, sizeof why, "an audio clip, loop from page 9, stretch 256: la %d len %d, its sound %.1f to %.1f, pages %d", k4[0].la, k4[0].len, (double)k4[0].as, (double)k4[0].ae, k4[0].pages);
        ok("462: m_clip_bound never cuts an audio clip's stretch: its loop's page comes down", k4[0].la == 0 && k4[0].len == 256 && k4[0].ae > 0.89f && k4[0].pages <= FD_NPAGE, why);
    }
    /* 457: 395 (2) with a used blank slot that is not the chosen one: its undo gives the chosen clip back */
    rt_setup();
    {
        static fd_clip before;
        const int sel = P.t[4].clip_sel;
        P.t[4].clip[3].used = 1;
        before = P.t[4].clip[3];
        C(FC_REC_CLIP, 4, 3, 0, 0, 0, 0);
        play(bar_s() * 2.5, 0);
        a = P.t[4].clip_sel == 3;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "chosen 4 while it recorded %d; after the undo: the slot as it was %d, plays %d, chosen %d (was %d)", a, !memcmp(&P.t[4].clip[3], &before, sizeof before),
                 Q.tr[4].clip + 1, P.t[4].clip_sel + 1, sel + 1);
        ok("457: the undo of REC_CLIP into a used blank slot that was not chosen: the slot as it was, stopped, the chosen clip the one before",
           a && !memcmp(&P.t[4].clip[3], &before, sizeof before) && Q.tr[4].clip != 3 && P.t[4].clip_sel == sel, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 461: while it records (waiting to begin, and at 1.5 bars) every command that would change the clip's content or shape is refused, and leaves the
     * clip, the older clip, the chosen clip, Record, the recording and the journal as they were; a CLIP_SPAN to the shape it has is taken; then RECORD 0
     * gives the right bars */
    for (int when = 0; when < 2; when++) {
        static fd_clip cl0, older;
        static const struct { int op, a, b, d; float v; const char *name; } R461[] = {
            { FC_NOTE_TOGGLE, 2, 64, 0, 0, "NOTE_TOGGLE" }, { FC_NOTE_PUT, 2, 64, 100, 0, "NOTE_PUT" }, { FC_NOTE_DEL, -1, -1, 0, 0, "NOTE_DEL" },
            { FC_NOTE_SET, 2, 64, 90, -1, "NOTE_SET" }, { FC_NOTE_EDIT, 2, -1, 0, 50, "NOTE_EDIT" }, { FC_NOTE_MOVE, 2, 64, 48, 0, "NOTE_MOVE" },
            { FC_STEP_CLEAR, 2, 0, 0, 0, "STEP_CLEAR" }, { FC_TRIG_SET, 2, 0, 0, 50, "TRIG_SET" }, { FC_STEP_UNSET, 2, 0, 0, 0, "STEP_UNSET" },
            { FC_STEP_TOOL, 0, 64, 5, 0, "STEP_TOOL" }, { FC_FN, 0, 0, 1, 0, "FN" }, { FC_LANE_SET, 0, 0, 8, 0, "LANE_SET" },
            { FC_LANE_MODE, 0, 1, 7, 0, "LANE_MODE" }, { FC_PARAM_UNLOCK, 0, 2, 0, 0, "PARAM_UNLOCK" }, { FC_CAPTURE, 0, 0, 0, 0, "CAPTURE" },
            { FC_CLIP_SPAN, 1, -1, -1, 0, "CLIP_SPAN" }, { FC_CLIP_LEN, 24, 0, 0, 0, "CLIP_LEN" },
        };
        int bad461 = 0, n = 0, span_same, ended;
        char list[400] = "";
        rt_setup();
        if (when == 0) {
            C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
            play(bar_s() * 0.3, 0);
        }
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        if (when)
            play(bar_s() * 1.5, 0);
        for (size_t i = 0; i < sizeof R461 / sizeof R461[0] + 5; i++) {
            const int sel = P.t[1].clip_sel, rec = Q.rec, rc = q_rec_clip(1), dep = u_depth();
            int res;
            const char *nm;
            cl0 = P.t[1].clip[4], older = P.t[1].clip[0];
            if (i < sizeof R461 / sizeof R461[0])
                res = C(R461[i].op, 1, 4, R461[i].a, R461[i].b, R461[i].d, R461[i].v), nm = R461[i].name;
            else if (i - sizeof R461 / sizeof R461[0] < 4) {
                static const int ID[4] = { CL_SPEED, CL_FEEL, CL_LEN, CL_DIR };
                static const char *const NM[4] = { "SPEED", "FEEL", "LENGTH", "DIRECTION" };
                const int j = (int)(i - sizeof R461 / sizeof R461[0]);
                const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 4, DV_SEQ, -1, ID[j], -1, 0, j == 0 ? 3.0f : j == 2 ? 24.0f : 1.0f };
                fd_reply rr;
                res = fd_cmd_apply(&k, 0, 0, &rr) ? rr.result : -1000, nm = NM[j];
            } else
                res = lock_at(1, 4, DV_MIX, MX_LEVEL, 3, 0.5f) ? 0 : -1000, nm = "a lock put on a step";
            n++;
            if (res != -1000 || memcmp(&P.t[1].clip[4], &cl0, sizeof cl0) || memcmp(&P.t[1].clip[0], &older, sizeof older) || P.t[1].clip_sel != sel || Q.rec != rec
                || q_rec_clip(1) != rc || u_depth() != dep) {
                bad461++;
                snprintf(list + strlen(list), sizeof list - strlen(list), " %s", nm);
            }
        }
        span_same = C(FC_CLIP_SPAN, 1, 4, P.t[1].clip[4].la, P.t[1].clip[4].len, P.t[1].clip[4].pages, 0) != -1000 && q_rec_clip(1) == 4;
        play(bar_s() * (when ? 1.0 : 1.2), 0);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        ended = rt_clip(1, 4, when ? 48 : 16) && !Q.rec;
        snprintf(why, sizeof why, "%s: %d commands, %d not refused or changed something:%s; CLIP_SPAN to its own shape taken %d; RECORD 0 then: %s",
                 when ? "at 1.5 bars" : "waiting to begin", n, bad461, list, span_same, rt_say(1, 4, 0));
        ok(when ? "461: at 1.5 bars every edit of the clip's content or shape is refused and changes nothing; its own shape is taken; it ends with its 3 bars"
                : "461: waiting to begin, every edit of the clip's content or shape is refused and changes nothing; its own shape is taken; it ends with its bar",
           !bad461 && span_same && ended, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 466: a value that cannot be locked, sent with the recording clip and a step (as the page sends every value while a step is chosen): taken, the
     * device's own value set, the clip untouched; a value that can be locked: refused */
    rt_setup();
    w_insadd(1, -1, IN_DRIVE);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 1.5, 0);
    {
        static fd_clip cl466;
        const float auto0 = dev_get(1, DV_INS1, 5);
        cl466 = P.t[1].clip[4];
        a = lock_at(1, 4, DV_INS1, 5, 3, auto0 > 0.5f ? 0.0f : 1.0f);
        b = !memcmp(&P.t[1].clip[4], &cl466, sizeof cl466) && fabsf(dev_get(1, DV_INS1, 5) - auto0) > 0.5f;
        c0 = lock_at(1, 4, DV_INS1, 0, 3, 0.5f);
        snprintf(why, sizeof why, "AUTO (no lock) with a step: taken %d, its value set and the clip untouched %d; DRIVE (a lock) with a step: taken %d; recording %d", a, b, c0, q_rec_slot(1, 0) == 4);
        ok("466: with the recording clip and a step, a value that cannot be locked is set as ever; only a real lock into it is refused", a && b && !c0 && q_rec_slot(1, 0) == 4 && Q.rec, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 467: a command on the recording clip that would change nothing does nothing: no step kept, the redo kept; one whose cast changes it refused */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 1.5, 0);
    C(FC_NOTE_TOGGLE, 3, 2, 0, 70, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);       /* (a redo waiting) */
    {
        static fd_clip cl467;
        const int dep = u_depth(), rdo = u_redo_depth();
        const fd_clip *cl = &P.t[1].clip[4];
        int taken = 0, still;
        cl467 = *cl;
        taken += C(FC_CLIP_SPAN, 1, 4, cl->la, cl->len, cl->pages, 0) != -1000;
        taken += C(FC_CLIP_LEN, 1, 4, cl->len, 0, 0, 0) != -1000;
        taken += set(1, 4, DV_SEQ, CL_SPEED, cl->speed), taken += set(1, 4, DV_SEQ, CL_FEEL, cl->feel);
        taken += set(1, 4, DV_SEQ, CL_LEN, cl->len), taken += set(1, 4, DV_SEQ, CL_DIR, cl->dir);
        still = !memcmp(cl, &cl467, sizeof cl467) && u_depth() == dep && u_redo_depth() == rdo;
        a = C(FC_CLIP_SPAN, 1, 4, -1, 65552, -1, 0), b = C(FC_CLIP_SPAN, 1, 4, -1, 65536, -1, 0);
        snprintf(why, sizeof why, "six commands to its own values: %d taken; clip, undo depth (%d) and redo (%d) unchanged %d; CLIP_SPAN b 65552: %d, b 65536: %d",
                 taken, dep, rdo, still, a, b);
        ok("467: a command to the recording clip's own shape or values does nothing (no step, the redo kept); a length that casts to another is refused",
           taken == 6 && still && a == -1000 && b == -1000 && q_rec_slot(1, 0) == 4, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 471: the cast told apart: a clip grown to 256 steps while it records, CLIP_SPAN b 65552 (an int clamp reads it as 256, the command's cast as 16) */
    rt_setup();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(bar_s() * 16.5, 0);
    a = P.t[1].clip[4].len;
    b = C(FC_CLIP_SPAN, 1, 4, -1, 65552, -1, 0);
    snprintf(why, sizeof why, "grown to %d; CLIP_SPAN b 65552: %d, then len %d", a, b, P.t[1].clip[4].len);
    ok("471: on a clip grown to 256 while it records, CLIP_SPAN b 65552 is judged by the command's own cast: refused, the length kept", a == 256 && b == -1000 && P.t[1].clip[4].len == 256, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 471: 466's other place, a device that keeps its own values named by its id (a kit pad's routing, RL_STRIP): a lockable value with the recording slot
     * and a step refused, the clip, the chosen pad and layer as they were; a value of it that cannot be locked taken */
    {
        static fd_clip clk;
        fd_inst list[FD_NINST];
        int n, i, at = -1, lockable = -1, plain = -1, ra = -1000, rb = -1000, pad0, lay0, same = 0, set_ok = 0;
        rt_setup();
        C(FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0);
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 1.5, 0);
        n = r_list(&P, 1, list, FD_NINST);
        for (i = 0; i < n && at < 0; i++)
            if (list[i].role == RL_STRIP && list[i].at == 3)
                at = i;
        if (at >= 0)
            for (i = 0; i < list[at].ty->dev->npar; i++) {
                const fd_param *q = &list[at].ty->dev->par[i];
                if ((q->flags & PF_LOCK) && list[at].ty->lock && lockable < 0) lockable = q->id;
                if (!(q->flags & PF_LOCK) && q->kind == K_CHOICE && plain < 0) plain = q->id;
            }
        P.t[1].pad_sel = 6, P.t[1].lay_sel = 0;
        pad0 = P.t[1].pad_sel, lay0 = P.t[1].lay_sel;
        clk = P.t[1].clip[4];
        if (at >= 0 && lockable >= 0) {
            const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 4, -1, -1, lockable, 3, (int)list[at].id, 0.3f };
            fd_reply rr;
            ra = fd_cmd_apply(&k, 0, 0, &rr) ? rr.result : -1000;
            same = !memcmp(&P.t[1].clip[4], &clk, sizeof clk) && P.t[1].pad_sel == pad0 && P.t[1].lay_sel == lay0;
        }
        if (at >= 0 && plain >= 0) {
            const fd_param *q = dev_param(list[at].ty->dev, plain);
            const float to = q ? (float)q->max : 1;
            const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 4, -1, -1, plain, 3, (int)list[at].id, to };
            fd_reply rr;
            rb = fd_cmd_apply(&k, 0, 0, &rr) ? rr.result : -1000;
            set_ok = rb != -1000 && !memcmp(&P.t[1].clip[4], &clk, sizeof clk);
        }
        snprintf(why, sizeof why, "pad 4's routing (by its id): a lockable value %d -> %d, the clip, pad and layer kept %d; a value that cannot be locked %d -> %d, the clip untouched %d",
                 lockable, ra, same, plain, rb, set_ok);
        ok("471: 466 at the by-id place: a lock into the recording clip refused, the chosen pad and layer put back; a value that cannot be locked set",
           lockable >= 0 && ra == -1000 && same && (plain < 0 || set_ok), why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 468: an audio take saved with its loop from page 9 and a stretch of 256 (possible at 3d12b29) loads with its whole stretch, its loop's page down */
    {
        size_t n;
        char *text;
        fresh();
        C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
        P.t[3].clip[2].used = 1, P.t[3].clip[2].au = 1, P.t[3].clip[2].as = 0.1f, P.t[3].clip[2].ae = 0.9f;
        P.t[3].clip[2].la = 8, P.t[3].clip[2].len = 256, P.t[3].clip[2].pages = 16;
        text = st_to_text(&P, &n);
        fresh();
        {
            const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply rr;
            a = fd_cmd_apply(&k, text, (int)n, &rr);
        }
        snprintf(why, sizeof why, "loaded %d: la %d len %d au %d, its sound %.1f to %.1f", a, P.t[3].clip[2].la, P.t[3].clip[2].len, P.t[3].clip[2].au, (double)P.t[3].clip[2].as, (double)P.t[3].clip[2].ae);
        ok("468: an audio clip read from a file keeps its stretch (256), its loop's page brought down", a && P.t[3].clip[2].au == 1 && P.t[3].clip[2].len == 256 && P.t[3].clip[2].la == 0, why);
        free(text);
    }
    /* 469: with a note played and a knob's lock recorded in the clip, each edit addressed to them is refused, the Move's form (FD_CF_CONT) too, and
     * the clip's bytes stay; TUMBLE refused; LANE_SET b 4 (its pad's pitch, the track's) taken; CAPTURE of notes held from a stopped clock refused;
     * the note and the lock land */
    {
        static fd_clip cl469;
        int st, pi, ls, bad = 0, n = 0, lane4, capn, capr;
        char list[300] = "";
        rt_setup();
        w_insadd(1, -1, IN_DRIVE);
        C(FC_PAD, 1, -1, 72, 100, 0, 0), play(0.1, 0), C(FC_PAD, 1, -1, 72, 0, 0, 0);     /* (played with the clock stopped: kept for CAPTURE) */
        capn = q_capture_n(1);
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(0.25, 0), note(1, 60, 0.2), set(1, -1, DV_INS1, 0, 0.3f), play(bar_s() * 1.5 - 0.45, 0);
        st = P.t[1].clip[4].nn ? P.t[1].clip[4].n[0].step : 0, pi = P.t[1].clip[4].nn ? P.t[1].clip[4].n[0].pitch : 60;
        ls = P.t[1].clip[4].nl ? P.t[1].clip[4].l[0].step : 0;
        for (int fl = 0; fl < 2; fl++) {
            const struct { int op, a, b, d; float v; const char *name; } R[] = {
                { FC_NOTE_MOVE, st, pi, (st + 2) * 24, 0, "NOTE_MOVE" }, { FC_NOTE_DEL, st, pi, 0, 0, "NOTE_DEL" }, { FC_NOTE_SET, st, pi, 30, -1, "NOTE_SET" },
                { FC_STEP_CLEAR, st, 0, 0, 0, "STEP_CLEAR" }, { FC_STEP_UNSET, st, 7, 0, 0, "STEP_UNSET" }, { FC_NOTE_EDIT, st, pi, 0, 33, "NOTE_EDIT" },
                { FC_TRIG_SET, st, 0, 0, 40, "TRIG_SET" }, { FC_PARAM_UNLOCK, 0, ls, (int)P.t[1].id_ins[0], 0, "PARAM_UNLOCK" }, { FC_TUMBLE, 0, 64, 0, 0, "TUMBLE" },
                { FC_NOTE_TOGGLE, st, pi, 0, 0, "NOTE_TOGGLE" }, { FC_NOTE_PUT, st, pi, 20, 0, "NOTE_PUT" },
            };
            for (size_t i = 0; i < sizeof R / sizeof R[0]; i++) {
                const fd_cmd k = { (uint16_t)R[i].op, (uint16_t)(fl ? FD_CF_CONT : 0), 0, 1, 4, -1, -1, R[i].a, R[i].b, R[i].d, R[i].v };
                fd_reply rr;
                int res;
                cl469 = P.t[1].clip[4];
                res = fd_cmd_apply(&k, 0, 0, &rr) ? rr.result : -1000;
                n++;
                if (res != -1000 || memcmp(&P.t[1].clip[4], &cl469, sizeof cl469)) {
                    bad++;
                    snprintf(list + strlen(list), sizeof list - strlen(list), " %s%s", R[i].name, fl ? "(cont)" : "");
                }
            }
        }
        lane4 = C(FC_LANE_SET, 1, 4, 0, 4, 62, 0);
        capr = C(FC_CAPTURE, 1, 4, 0, 0, 0, 0);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        snprintf(why, sizeof why, "a note on step %d and a lock on step %d; %d edits of them, %d not refused or changed it:%s; LANE_SET b 4 %d; CAPTURE of %d held notes %d; then notes %d locks %d len %d",
                 st, ls, n, bad, list, lane4, capn, capr, P.t[1].clip[4].nn, P.t[1].clip[4].nl, P.t[1].clip[4].len);
        ok("469: edits of a played note and a recorded lock, plain and the Move's form, are refused and leave the clip's bytes; TUMBLE and CAPTURE refused; LANE_SET b 4 taken; the note and lock land",
           P.t[1].clip[4].nn == 1 && P.t[1].clip[4].nl >= 1 && !bad && lane4 != -1000 && capn > 0 && capr == -1000 && P.t[1].clip[4].len == 32, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_CAPTURE, 1, 0, 1, 0, 0, 0);                 /* (what was held for CAPTURE forgotten: the next check starts with none) */
    }
    /* 473: every refusal sentence this branch added or changed reaches the reply whole: within the 63 characters a reply's words hold */
    {
        static const char *const W[6] = { "That clip is being recorded. Edit it when the recording ends", "A new clip is recorded into a slot of the session",
                                          "A recording is ending at the bar", "Nothing is copied onto a slot being recorded into",
                                          "Nothing is pasted onto a slot being recorded into", "Audio clips go on audio tracks, note clips on the others" };
        char got[6][80];
        int whole = 0;
        fd_reply rr;
        memset(got, 0, sizeof got);
        rt_setup();
        C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
        P.t[3].clip[0].used = 1, P.t[3].clip[0].au = 1;
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(bar_s() * 0.3, 0);
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        {
            const fd_cmd k[6] = {
                { FC_NOTE_TOGGLE, 0, 0, 1, 4, -1, -1, 2, 64, 0, 0 }, { FC_REC_CLIP, 0, 0, 1, 20, -1, -1, 0, 0, 0, 0 }, { FC_NOP, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 },
                { FC_CLIP_COPY, 0, 0, 1, 0, -1, -1, 1, 4, 0, 0 }, { FC_CLIP_PUT, 0, 0, 1, 4, -1, -1, 0, 0, 0, 0 }, { FC_CLIP_COPY, 0, 0, 3, 0, -1, -1, 1, 9, 0, 0 },
            };
            C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
            for (int i = 0; i < 6; i++) {
                if (i == 2) {                           /* (a RECORD 2 end waiting, then REC_CLIP on another track) */
                    C(FC_RECORD, -1, -1, 2, 0, 0, 0);
                    {
                        const fd_cmd k2 = { FC_REC_CLIP, 0, 0, 2, 6, -1, -1, 0, 0, 0, 0 };
                        memset(&rr, 0, sizeof rr), fd_cmd_apply(&k2, 0, 0, &rr);
                    }
                } else
                    memset(&rr, 0, sizeof rr), fd_cmd_apply(&k[i], 0, 0, &rr);
                snprintf(got[i], sizeof got[i], "%s", rr.err);
                whole += !strcmp(rr.err, W[i]) && strlen(W[i]) < sizeof rr.err;
            }
        }
        snprintf(why, sizeof why, "%d of 6 whole: '%s' / '%s' / '%s' / '%s' / '%s' / '%s'", whole, got[0], got[1], got[2], got[3], got[4], got[5]);
        ok("473: every refusal this branch added reaches the page and the Move whole (63 characters at most)", whole == 6, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 461: the Move's plain Record, no REC_CLIP: a step toggled, LENGTH, SPEED and Capture on the playing clip as at 3d12b29 */
    {
        int tg, ln, sp, cp;
        fresh();
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
        C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
        settle();
        C(FC_PLAY, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        play(bar_s() * 0.5, 0);
        tg = C(FC_NOTE_TOGGLE, 1, 0, 4, 62, 0, 0);
        set(1, 0, DV_SEQ, CL_LEN, 32), ln = P.t[1].clip[0].len;
        set(1, 0, DV_SEQ, CL_SPEED, 4), sp = P.t[1].clip[0].speed;
        cp = C(FC_CAPTURE, 1, 0, 0, 0, 0, 0);
        snprintf(why, sizeof why, "plain Record: toggle %d (notes %d), LENGTH %d, SPEED %d, Capture %d; Record %d", tg, P.t[1].clip[0].nn, ln, sp, cp, Q.rec);
        ok("461: with the Move's plain Record a step toggled, LENGTH, SPEED and Capture on the playing clip are as at 3d12b29", tg != -1000 && P.t[1].clip[0].nn == 2 && ln == 32 && sp == 4 && cp == -1000 && Q.rec, why);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 396 (a): another clip, or the track's stop, waits on the recording track; a launch of the recording clip, or its row's scene, withdraws that
     * wait and it records on; the scene's other tracks launch as before */
    for (int how = 0; how < 2; how++) {
        int q1, pos0;
        rt_setup();
        C(FC_NOTE_TOGGLE, 3, 4, 0, 69, 0, 0);           /* track 4's row 5 holds a clip; track 3's row 5 nothing */
        C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
        play(bar_s() * 2.5, 0);
        C(FC_LAUNCH, 1, how ? -1 : 0, 0, 0, 0, 0);
        q1 = Q.tr[1].queued;
        pos0 = Q.tr[1].pos;
        if (how)
            C(FC_SCENE, -1, -1, 4, 0, 0, 0);
        else
            C(FC_LAUNCH, 1, 4, 0, 0, 0, 0);
        a = Q.tr[1].queued == -1;
        play(bar_s() * 1.0, 0);
        b = q_rec_slot(1, 0) == 4 && Q.rec && Q.tr[1].clip == 4 && Q.tr[1].pos > pos0 - 16;
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        play(0.05, 0);
        snprintf(why, sizeof why, "%s waited (%d); after %s: withdrawn %d; a bar on: still recording on its clip %d; track 4 plays %d, track 3 plays %d; RECORD 0: len %d",
                 how ? "a stop" : "clip 1", q1, how ? "its row's scene" : "its launch", a, b, Q.tr[3].clip + 1, Q.tr[2].clip + 1, P.t[1].clip[4].len);
        ok(how ? "396 (a): a stop waiting on the recording track: its row's scene withdraws it, it records on; the scene's other tracks launch as before"
               : "396 (a): another clip waiting on the recording track: a launch of the recording clip withdraws it, it records on",
           (how ? q1 == -2 : q1 == 0) && a && b && P.t[1].clip[4].len == 64 && (!how || (Q.tr[3].clip == 4 && Q.tr[2].clip == -1)), why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* 396 (b), 399: a plain launch of the recording clip chooses it, as a choose-only one does; no restart */
    rt_begin();
    C(FC_LAUNCH, 1, 2, 4, 0, 0, 0);                     /* clip 3 chosen only */
    a = P.t[1].clip_sel == 2;
    C(FC_LAUNCH, 1, 4, 0, 0, 0, 0);
    b = P.t[1].clip_sel == 4 && Q.tr[1].queued == -1;
    C(FC_LAUNCH, 1, 2, 4, 0, 0, 0), C(FC_LAUNCH, 1, 4, 4, 0, 0, 0);
    snprintf(why, sizeof why, "clip 3 chosen %d; a launch of the recording clip: chosen, nothing waits %d; a choose-only launch of it: chosen %d; recording %d",
             a, b, P.t[1].clip_sel + 1, q_rec_slot(1, 0) == 4 && Q.rec);
    ok("396 (b): a plain launch of the recording clip chooses it, and so does a choose-only one; it records on", a && b && P.t[1].clip_sel == 4 && q_rec_slot(1, 0) == 4 && Q.rec, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* 397 (a): the held clip's kind is what it was when held */
    {
        int p1, p2, p3, p4;
        fresh();
        C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
        P.t[3].clip[0].used = 1, P.t[3].clip[0].au = 1;
        C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0);
        C(FC_TRACK_TYPE, 3, -1, 0, 0, 0, 0);            /* the audio track made a synth after the hold */
        p1 = C(FC_CLIP_PUT, 1, 7, 0, 0, 0, 0), p2 = C(FC_CLIP_PUT, 3, 7, 0, 0, 0, 0);
        C(FC_NOTE_TOGGLE, 5, 0, 0, 60, 0, 0);
        C(FC_CLIP_HOLD, 5, 0, 0, 0, 0, 0);
        C(FC_TRACK_TYPE, 5, -1, 3, 0, 0, 0);            /* a synth's note clip held, its track then made audio */
        p3 = C(FC_CLIP_PUT, 5, 7, 0, 0, 0, 0), p4 = C(FC_CLIP_PUT, 1, 9, 0, 0, 0, 0);
        snprintf(why, sizeof why, "an audio clip held, its track then a synth: onto a synth %d, onto its own track %d; a note clip held, its track then audio: onto it %d, onto a synth %d",
                 p1, p2, p3, p4);
        ok("397 (a): a held clip is judged as it was held: an audio clip only onto its own track while it is still audio; a note clip never onto an audio track, onto a synth yes",
           p1 == -1000 && p2 == -1000 && p3 == -1000 && p4 == 0 && P.t[1].clip[9].nn == 1, why);
    }
    /* 397 (b): CLEAN UNUSED leaves the sound the held clip plays */
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    snprintf(P.t[3].slot[0].path, sizeof P.t[3].slot[0].path, "proj:held.wav");
    P.t[3].clip[0].used = 1, P.t[3].clip[0].au = 1;
    C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0), C(FC_CLIP_OP, 3, 0, 0, 0, 0, 0);
    C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "after CLEAN UNUSED the place the held clip plays holds '%s'", P.t[3].slot[0].path);
    ok("397 (b): CLEAN UNUSED counts what the held clip plays as in use", !strcmp(P.t[3].slot[0].path, "proj:held.wav"), why);
    /* 397 (c): two DRIVEs, a lock on each on step 1, held; the first DRIVE taken out; pasted onto the same track: the first lock not pasted (counted),
     * never moved onto the second, and never two locks of one step and value */
    fresh();
    w_insadd(1, -1, IN_DRIVE), w_insadd(1, -1, IN_DRIVE);
    C(FC_NOTE_PUT, 1, 0, 0, 48, 100, 0);
    lock_at(1, 0, DV_INS1, 0, 0, 0.2f);
    lock_at(1, 0, DV_INS1 + 1, 0, 0, 0.7f);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    a = P.t[1].clip[0].nl;
    C(FC_INSERT_SET, 1, -1, 0, IN_NONE, 0, 0);
    b = C(FC_CLIP_PUT, 1, 6, 0, 0, 0, 0);
    snprintf(why, sizeof why, "held with %d locks; the first DRIVE out; pasted on its track: answer %d, locks %d, the one kept %.1f on the DRIVE left %d",
             a, b, P.t[1].clip[6].nl, P.t[1].clip[6].nl ? (double)P.t[1].clip[6].l[0].v : -1.0, P.t[1].clip[6].nl && P.t[1].clip[6].l[0].inst == P.t[1].id_ins[0]);
    ok("397 (c): pasted on its own track, a lock whose device is gone is dropped and counted, never moved to the other of its kind",
       a == 2 && b == 1 && P.t[1].clip[6].nl == 1 && fabsf(P.t[1].clip[6].l[0].v - 0.7f) < 1e-4f && P.t[1].clip[6].l[0].inst == P.t[1].id_ins[0], why);
    /* .. and two locks that land on one step, device and value are never both written: a clip holding a lock on its DRIVE and one naming track 3's
     * DRIVE (as a file may), pasted onto track 3: the first is carried onto track 3's DRIVE, the second would be the same lock again */
    fresh();
    w_insadd(1, -1, IN_DRIVE), w_insadd(2, -1, IN_DRIVE);
    C(FC_NOTE_PUT, 1, 0, 0, 48, 100, 0);
    lock_at(1, 0, DV_INS1, 0, 0, 0.2f);
    P.t[1].clip[0].l[1] = P.t[1].clip[0].l[0];
    P.t[1].clip[0].l[1].inst = P.t[2].id_ins[0], P.t[1].clip[0].l[1].v = 0.7f, P.t[1].clip[0].nl = 2;
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    b = C(FC_CLIP_PUT, 2, 6, 0, 0, 0, 0);
    snprintf(why, sizeof why, "pasted onto track 3: answer %d, locks %d", b, P.t[2].clip[6].nl);
    ok("397 (c): a paste never writes two locks of one step, device and value: the second is not pasted, and counted", b == 1 && P.t[2].clip[6].nl == 1, why);
}

/* ------------------------------------------------------------------ the clock, from the faults three songs uncovered (docs/M0-AUDIT.md 812)
 * Track 2, a synth under STEP and then a kit under LANES. A clip of 16 steps: pitch 36 on step 1, half a sixteenth early, 38 on step 5; clip 2: 40 on
 * its step 1. What the sequencer strikes, in sixteenths from Play, is told as " 36@0.00 38@4.00" */
static int64_t g_org;
static char *struck(int t, char *s, size_t n)
{
    int i;
    for (i = 0, s[0] = 0; i < non; i++)
        if (ON[i].t == t)
            snprintf(s + strlen(s), n - strlen(s), " %d@%.2f", ON[i].pitch, (double)(ON[i].tick - g_org) / FD_STEP);
    return s;
}
static void put(int c, int step, int pitch, int micro)
{
    C(FC_NOTE_PUT, 1, c, step, pitch, 110, 24);
    if (micro)
        C(FC_NOTE_EDIT, 1, c, step, pitch, 3, (float)micro);
}
static void blank(int kit)
{
    fresh(), w_bpm(120), C(FC_TRACK_TYPE, 1, -1, kit ? 2 : 0, kit ? 0 : 1, 0, 0), P.t[1].na = 0;
}
static void clips12(int kit) { blank(kit), put(0, 0, 36, -12), put(0, 4, 38, 0), put(1, 0, 40, 0); }
static void lay(int at, int n, int c, int off) { C(FC_ARR_LAY, 1, -1, at, n, c, (float)off); }
static void start(void) { play(0.5, 0), g_org = Q.tick, non = 0, w_play(1); }
static void from16(int at) { C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, at, 0, 1, 0), start(); }     /* the arrangement, from that sixteenth */
static void session(void) { C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), w_play(0), start(); }     /* clip 1 in the session */
static void launch(int c, int once) { C(FC_LAUNCH, 1, c, once, 0, 0, 0); }
/* the same for the synth and for the kit, and what each strikes */
#define BOTH(name, want, ...) do { \
        char s_[2][400], w_[900]; \
        int k_; \
        for (k_ = 0; k_ < 2; k_++) { clips12(k_); __VA_ARGS__; struck(1, s_[k_], sizeof s_[0]); } \
        snprintf(w_, sizeof w_, "synth:%s; kit:%s", s_[0], s_[1]); \
        ok(name, !strcmp(s_[0], want) && !strcmp(s_[1], want), w_); \
    } while (0)
#define ROUND1 " 36@0.00 38@4.00"
#define ROUND2 ROUND1 " 36@15.50 38@20.00"
static void test_early(void)
{
    static const struct { int f; const char *n; } FO[5] = { { CF_AGAIN, "AGAIN" }, { CF_NEXT, "NEXT" }, { CF_FIRST, "FIRST" }, { CF_ANY, "ANY" }, { CF_OTHER, "ANY OTHER" } };
    char why[900], name[200];
    int i, k;
    BOTH("812: an early first note is not struck where its item ends", ROUND1, lay(0, 16, 0, 0), from16(0), play(3, 0));
    BOTH(".. it is, once, where the clip comes round in its item", ROUND2, lay(0, 32, 0, 0), from16(0), play(3.9, 0));
    BOTH(".. and where an item of the same clip follows", ROUND2, lay(0, 16, 0, 0), lay(16, 16, 0, 0), from16(0), play(3.9, 0));
    BOTH(".. not where another clip's item follows", ROUND1 " 40@16.00", lay(0, 16, 0, 0), lay(16, 16, 1, 0), from16(0), play(3.9, 0));
    BOTH(".. on its line where its item begins after another's", " 40@0.00 36@16.00 38@20.00", lay(0, 16, 1, 0), lay(16, 16, 0, 0), from16(0), play(4.5, 0));
    BOTH(".. and after silence", " 36@16.00 38@20.00", lay(16, 16, 0, 0), from16(0), play(4.5, 0));
    BOTH(".. an early note of a step an item is cut before is not struck", " 36@0.00", C(FC_NOTE_EDIT, 1, 0, 0, 36, 3, 0), C(FC_NOTE_EDIT, 1, 0, 4, 38, 3, -12), lay(0, 4, 0, 0), from16(0), play(2, 0));
    BOTH(".. an item that begins on a step with an early note strikes it", " 38@4.00", C(FC_NOTE_EDIT, 1, 0, 4, 38, 3, -12), lay(4, 12, 0, 4), from16(0), play(1.8, 0));
    BOTH(".. so does Play from bar 2 of a long item", ROUND2, lay(0, 64, 0, 0), from16(16), play(3.9, 0));
    BOTH(".. the arrangement's loop round one item: once a round", ROUND2 " 36@31.50 38@36.00", lay(0, 16, 0, 0), C(FC_ARR_LOOP, -1, -1, 0, 1, 0, 0), from16(0), play(5, 0));
    BOTH(".. round bar 2 of a long item, from there", ROUND2 " 36@31.50 38@36.00", lay(0, 64, 0, 0), C(FC_ARR_LOOP, -1, -1, 1, 1, 0, 0), from16(16), play(5, 0));
    BOTH(".. a RATCHET's hits go with it", " 36@0.00 36@0.25 36@0.50 36@0.75 38@4.00", C(FC_TRIG_SET, 1, 0, 0, 2, 4, 0), lay(0, 16, 0, 0), from16(0), play(3, 0));
    BOTH(".. its condition is asked in the round it is struck in: 2:2, two items end to end", " 38@4.00 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, 2, 0), lay(0, 16, 0, 0), lay(16, 16, 0, 0), from16(0), play(3.9, 0));
    BOTH(".. a stop that waits for the bar", ROUND1, session(), play(1, 0), launch(-1, 0), play(2, 0));
    BOTH(".. another clip that waits for it", ROUND1 " 40@16.00", session(), play(1, 0), launch(1, 0), play(1.7, 0));
    BOTH(".. the same clip launched again for it", ROUND2, session(), play(1, 0), launch(0, 0), play(2.2, 0));
    BOTH(".. another clip launched in the last sixteenth, the note sent ahead already", ROUND1 " 40@16.00", session(), play(1.9, 0), launch(1, 0), play(1, 0));
    BOTH(".. launched AT ONCE there", ROUND1 " 40@15.19", session(), play(1.9, 0), launch(1, 1), play(1, 0));
    BOTH(".. the same clip launched AT ONCE there: from its first step, once", ROUND1 " 36@15.19 38@19.19", session(), play(1.9, 0), launch(0, 1), play(1, 0));
    BOTH(".. Play pressed there while it runs", ROUND1 " 36@15.19 38@19.19", session(), play(1.9, 0), w_play(1), play(1, 0));
    BOTH(".. the playhead moved there", ROUND1 " 38@17.19", lay(0, 64, 0, 0), from16(0), play(1.9, 0), C(FC_ARR_SEEK, -1, -1, 34, 0, 1, 0), play(1, 0));
    BOTH(".. back to an empty arrangement there", ROUND1, session(), play(1.9, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), play(1, 0));
    BOTH(".. its FOLLOW is NEXT", ROUND1 " 40@16.00", C(FC_CLIP_LAUNCH, 1, 0, 2, CF_NEXT, 0, 0), session(), play(2.9, 0));
    for (i = 0; i < 5; i++) {
        snprintf(name, sizeof name, ".. its FOLLOW is %s and it is the track's only clip: it plays on", FO[i].n);
        BOTH(name, ROUND2, C(FC_NOTE_TOGGLE, 1, 1, 0, 40, 0, 0), C(FC_CLIP_LAUNCH, 1, 0, 2, FO[i].f, 0, 0), session(), play(2.9, 0));
    }
    BOTH(".. LAUNCH AT the beat: a stop for step 9, whose note is early", " 36@0.00 38@4.00", put(0, 8, 40, -12), C(FC_LAUNCH_AT, -1, -1, LAT_BEAT, 0, 0, 0), session(), play(0.8, 0), launch(-1, 0), play(1, 0));
    BOTH(".. a clip in quarters entered at sixteenth 2: its next step's early note", " 38@2.50", C(FC_NOTE_TOGGLE, 1, 0, 4, 38, 0, 0), put(0, 1, 38, -12), P.t[1].clip[0].speed = 2, lay(0, 32, 0, 0), from16(1), play(1.8, 0));
    BOTH(".. backwards, two items end to end", " 38@11.00 36@15.50 38@27.00", C(FC_NOTE_TOGGLE, 1, 0, 0, 36, 0, 0), put(0, 15, 36, -12), P.t[1].clip[0].dir = DIR_REV, lay(0, 16, 0, 0), lay(16, 16, 0, 0), from16(0), play(3.9, 0), non -= non > 0, memmove(ON, ON + 1, sizeof ON[0] * (size_t)non));
    /* a round, a launch or a loop that changes between the note's sending and its step */
    BOTH(".. on !1ST, launched again in the last sixteenth: that is its first round, so it is not struck", " 38@4.00 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_N1ST, 0), session(), play(1.9, 0), launch(0, 0), play(1, 0));
    BOTH(".. on 1ST: struck, on its line", " 36@0.00 38@4.00 36@16.00 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_1ST, 0), session(), play(1.9, 0), launch(0, 0), play(1, 0));
    BOTH(".. on 2:2, its FOLLOW AGAIN taken back by a stop that waits longer: its second round after all", " 38@4.00 36@8.00 38@12.00", C(FC_TRIG_SET, 1, 0, 0, 1, 2, 0), C(FC_CLIP_LEN, 1, 0, 8, 0, 0, 0), C(FC_CLIP_LAUNCH, 1, 0, 2, CF_AGAIN, 0, 0), session(), play(0.95, 0), launch(-1, 0), play(2, 0));
    BOTH(".. on !1ST, a launch that waits taken back by the arrangement between the note's time and its step: struck after all, on its line", " 38@4.00 36@16.00 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_N1ST, 0), lay(0, 32, 0, 0), from16(0), play(1.9, 0), launch(0, 0), play(0.06, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), play(1, 0));
    BOTH(".. and with a RATCHET, all its hits", " 38@4.00 36@16.00 36@16.25 36@16.50 36@16.75 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_N1ST, 0), C(FC_TRIG_SET, 1, 0, 0, 2, 4, 0), lay(0, 32, 0, 0), from16(0), play(1.9, 0), launch(0, 0), play(0.06, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), play(1, 0));
    clips12(0), put(0, 0, 40, 0), C(FC_TRIG_SET, 1, 0, 0, 1, CD_N1ST, 0), session(), play(1.9, 0), launch(0, 0), play(1, 0);      /* (a kit's pads have each their own condition) */
    ok(".. a synth's step on !1ST with an early note and one on its line, launched again there: neither", !strcmp(struck(1, name, sizeof name), " 38@4.00 38@20.00"), name);
    BOTH(".. on 1ST, a launch that waits: that is its first round again, struck early", " 36@0.00 38@4.00 36@15.50 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_1ST, 0), session(), play(1, 0), launch(0, 0), play(2, 0));
    BOTH(".. a jump that waits for the bar, to another clip's item: not struck", ROUND1 " 40@16.00", lay(0, 32, 0, 0), lay(32, 16, 1, 0), from16(0), play(1, 0), C(FC_ARR_SEEK, -1, -1, 32, 1, 1, 0), play(1.8, 0));
    BOTH(".. its instrument switched off and on between the note's sending and its step: struck, on its line", " 36@0.00 38@4.00 36@16.00 38@20.00", session(), play(1.9, 0), C(FC_DEVICE_POWER, 1, -1, 0, 0, 0, 0), C(FC_DEVICE_POWER, 1, -1, 0, 1, 0, 0), play(1, 0));
    BOTH(".. a RATCHET on !1ST launched again there: none of its hits", " 38@4.00 38@20.00", C(FC_TRIG_SET, 1, 0, 0, 1, CD_N1ST, 0), C(FC_TRIG_SET, 1, 0, 0, 2, 4, 0), session(), play(1.9, 0), launch(0, 0), play(1, 0));
    BOTH(".. its loop made shorter just before: the step that comes, not the one that was to come", " 36@0.00 36@8.00", C(FC_NOTE_EDIT, 1, 0, 0, 36, 3, 0), C(FC_NOTE_TOGGLE, 1, 0, 4, 38, 0, 0), put(0, 8, 38, -12), session(), play(0.9, 0), C(FC_CLIP_LEN, 1, 0, 8, 0, 0, 0), play(0.6, 0));
    BOTH(".. an item's clip carries on where the item before it ends in the middle of a step: once, early", " 38@3.50 38@19.50", C(FC_NOTE_TOGGLE, 1, 0, 0, 36, 0, 0), C(FC_NOTE_TOGGLE, 1, 0, 4, 38, 0, 0), C(FC_CLIP_LEN, 1, 0, 4, 0, 0, 0), put(0, 1, 38, -12), P.t[1].clip[0].speed = 2, lay(0, 3, 0, 0), lay(3, 29, 0, 3), from16(0), play(3.9, 0));
    BOTH(".. triplets backwards, FOLLOW AGAIN: once a round", " 36@0.00 36@15.50", C(FC_NOTE_TOGGLE, 1, 0, 4, 38, 0, 0), P.t[1].clip[0].dir = DIR_REV, P.t[1].clip[0].feel = 1, C(FC_CLIP_LAUNCH, 1, 0, 2, CF_AGAIN, 0, 0), session(), play(3.5, 0));
    /* CHANCE is drawn once a step: its early note and the one on its line come together or not at all, launched again for every bar too (a kit's: the chosen pad's alone) */
    for (i = 0; i < 4; i++) {
        int n[2] = { 0, 0 }, apart = 0, r;
        blank(i & 1), put(0, 0, 36, -12), put(0, 0, 40, 0), C(FC_TRIG_SET, 1, 0, 0, 0, 50, 0), session(), play(0.5, 0);
        for (r = 0; r < 60; r++) {
            int a[2] = { 0, 0 };
            non = 0;
            if (i & 2)
                launch(0, 0);
            play(2, 0);
            for (k = 0; k < non; k++)
                a[ON[k].pitch == 40]++;
            n[0] += a[0], n[1] += a[1], apart += a[0] > 1 || a[1] != (i & 1 ? 1 : a[0]);
        }
        snprintf(why, sizeof why, "of 60 rounds: the early one %d times, the one on the line %d; wrong in %d", n[0], n[1], apart);
        snprintf(name, sizeof name, ".. CHANCE 50, %s%s: drawn once a round", i & 1 ? "on an early pad" : "on a synth's step, an early note and one on its line", i & 2 ? ", launched again for every bar" : "");
        ok(name, !apart && n[0] > 15 && n[0] < 45, why);
    }
    /* STRUM as far as it goes, two early chords on steps 5 and 6: the first chord's later notes come after step 6 has begun */
    for (i = 0; i < 2; i++) {
        blank(0);
        for (k = 0; k < 4; k++)
            put(0, 4, 60 + k, i ? 0 : -2), put(0, 5, 70 + k, i ? 0 : -2);
        k = C(FC_FN, 1, 0, 0, 0, LF_STRUM, 0), C(FC_FN, 1, 0, 3, k, 100, 0), session(), play(1.5, 0);
        snprintf(why, sizeof why, "%d strikes:%s", non, struck(1, name, sizeof name));
        ok(i ? ".. (and two that are not early)" : ".. STRUM loses none of two early chords on steps next to each other", non == 8, why);
    }
}

/* .. and what is heard of it: where the clip begins again with its early first note struck already, the note rings on, as where the clip comes round inside one item (815) */
static void early_scene(int kind, int how)
{
    blank(kind == 5), non = 0;
    if (kind == 1)
        C(FC_ENGINE, 1, -1, EN_JUNE, 0, 0, 0);
    if (kind == 2)
        C(FC_ENGINE, 1, -1, EN_BADREC, 0, 0, 0);
    put(0, 0, 48, -12), put(0, 8, 52, 0), P.t[1].clip[0].n[0].len = (kind == 4 ? 14 : 7) * FD_SUB;
    if (kind == 3)                                      /* a note that goes to the next one, early */
        m_shape_set(&P.t[1].clip[0].n[0], NB_NEXT, 1);
    if (kind == 4) {                                    /* a step that holds a lock on an effect, as its note */
        w_insadd(1, -1, IN_DRIVE);
        lock_at(1, 0, DV_INS1, 0, 0, 0.8f);
    }
    if (how < 3)
        lay(0, how == 0 ? 48 : 16, 0, 0);
    if (how == 1)
        lay(16, 16, 0, 0), lay(32, 16, 0, 0);
    if (how == 2)
        C(FC_ARR_LOOP, -1, -1, 0, 1, 0, 0);
    if (how < 3)
        from16(0);
    else
        session();
}
static void test_early_heard(void)
{
    static const char *const WHAT[6] = { "", "JUNE", "BAD RECEPTION", "going to the next note", "a lock on an effect with it", "a kit under LANES" };
    static const char *const HOW[3] = { "three items end to end", "the arrangement's loop round one item", "launched again for every bar" };
    char why[300], name[200];
    int kind, how, i;
    for (how = 1; how < 4; how++)
        for (kind = 0; kind < 6; kind++) {
            uint32_t h[2] = { 2166136261u, 2166136261u };
            for (i = 0; i < 2; i++) {
                early_scene(kind, i ? how : how == 3 ? 3 : 0);
                play(1.5, &h[i]);
                if (i && how == 3)
                    launch(0, 0);
                play(2.0, &h[i]);
                if (i && how == 3)
                    launch(0, 0);
                play(1.5, &h[i]);
            }
            snprintf(why, sizeof why, "%08x and %08x", h[0], h[1]);
            snprintf(name, sizeof name, "%san early first note rings on where its clip begins again%s%s, %s: to the bit as where it comes round by itself", how == 1 && !kind ? "815: " : ".. ", kind ? ", " : "", WHAT[kind], HOW[how - 1]);
            ok(name, h[0] == h[1], why);
        }
    {                                                   /* the round before still holds a note: that one ends at the line, on a plain track too */
        int a, b;
        blank(0), put(0, 0, 48, -12), put(0, 8, 60, 0), P.t[1].clip[0].n[0].len = 12 * FD_SUB, P.t[1].clip[0].n[1].len = 20 * FD_SUB;
        lay(0, 16, 0, 0), lay(16, 16, 0, 0), from16(0), play(1.95, 0), a = z_key(1, 60) >= 0 && z_key(1, 48) >= 0, play(0.2, 0), b = z_key(1, 60) < 0 && z_key(1, 48) >= 0;
        snprintf(why, sizeof why, "before the line both sound: %s; after it the early one alone: %s", a ? "yes" : "no", b ? "yes" : "no");
        ok(".. and what the round before still holds ends at the line", a && b, why);
    }
}

/* an item entered far in: what lies before is wound on, heard by nobody. A pad on three steps of its own was struck at once for each round left over */
static void test_far_in(void)
{
    static const int BAR[5] = { 1, 9, 17, 65, 257 };
    char why[400] = "", s[200];
    int i, k, bad = 0;
    for (i = 0; i < 5; i++) {
        blank(1);
        for (k = 0; k < 3; k++)
            put(0, k, 36, 0);
        P.t[1].clip[0].lane[0].len = 3;
        lay(0, 5000, 0, 0);
        from16((BAR[i] - 1) * 16), play(0.7, 0);
        snprintf(why + strlen(why), sizeof why - strlen(why), "bar %d: %d; ", BAR[i], non);
        bad += strcmp(struck(1, s, sizeof s), " 36@0.00 36@1.00 36@2.00 36@3.00 36@4.00 36@5.00") != 0;
    }
    ok("812: Play from far into an item strikes a pad of its own length once a step", !bad, why);
}

/* a return's or the master's clip: its step's lock is held for the step, early if it is nudged early. When, in sixteenths */
#define MH (FD_NT + 2)
static void hold_fresh(void)
{
    fd_clip *c = &P.sclip[2][0];
    int i;
    blank(0);
    C(FC_NOTE_PUT, MH, 0, 0, 60, 110, 24);
    for (i = 0; i < c->nn; i++)
        c->n[i].micro = -12;
    c->len = 16, c->used = 1;
    m_lock_set(c, 0, SX_MIX_INST(2), 0, 0.1f);
}
static char *holds(double secs, char *s, size_t n)
{
    long i = lround(secs * FD_SR / 32);
    static int on;
    if (!s[0])
        on = 0;
    while (i-- > 0) {
        const int64_t at = Q.tick;
        const int h = (w_render(32), fabsf(x_smix_now(2, 0) - 0.1f) < 0.02f);
        if (h != on)
            snprintf(s + strlen(s), n - strlen(s), h ? " %.1f" : " to %.1f", (double)(at - g_org) / FD_STEP), on = h;
    }
    return s;
}
static void test_early_strip(void)
{
    char s[300];
    #define HOLDS(name, want, ...) (s[0] = 0, hold_fresh(), __VA_ARGS__, ok(name, !strcmp(s, want), s))
    #define SESS() (C(FC_LAUNCH, MH, 0, 1, 0, 0, 0), w_play(0), start())
    HOLDS("812: the master's early step is not held where its item ends", " 0.0 to 1.0", C(FC_ARR_LAY, MH, -1, 0, 16, 0, 0), from16(0), holds(3, s, sizeof s));
    HOLDS(".. it is where its clip comes round", " 0.0 to 1.0 15.5 to 16.5", C(FC_ARR_LAY, MH, -1, 0, 32, 0, 0), from16(0), holds(3, s, sizeof s));
    HOLDS(".. and where an item of the same clip follows", " 0.0 to 1.0 15.5 to 16.5", C(FC_ARR_LAY, MH, -1, 0, 16, 0, 0), C(FC_ARR_LAY, MH, -1, 16, 16, 0, 0), from16(0), holds(3, s, sizeof s));
    HOLDS(".. Play from bar 2 of a long one holds it", " 0.0 to 1.0", C(FC_ARR_LAY, MH, -1, 0, 32, 0, 0), from16(16), holds(1.5, s, sizeof s));
    HOLDS(".. a stop in the last sixteenth", " 0.0 to 1.0", SESS(), holds(1.9, s, sizeof s), C(FC_LAUNCH, MH, -1, 0, 0, 0, 0), holds(1, s, sizeof s));
    HOLDS(".. its FOLLOW is AGAIN: held once, on over its line", " 0.0 to 1.0 15.5 to 16.5", C(FC_CLIP_LAUNCH, MH, 0, 2, CF_AGAIN, 0, 0), SESS(), holds(3, s, sizeof s));
    HOLDS(".. on !1ST, a launch that waits: not held", "", C(FC_TRIG_SET, MH, 0, 0, 1, CD_N1ST, 0), SESS(), holds(1, s, sizeof s), C(FC_LAUNCH, MH, 0, 0, 0, 0, 0), holds(2, s, sizeof s));
    HOLDS(".. and that launch taken back by the arrangement between the hold's time and its step: held from there", " 15.7 to 16.7", C(FC_TRIG_SET, MH, 0, 0, 1, CD_N1ST, 0), C(FC_ARR_LAY, MH, -1, 0, 32, 0, 0), from16(0), holds(1.9, s, sizeof s), C(FC_LAUNCH, MH, 0, 0, 0, 0, 0), holds(0.06, s, sizeof s), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), holds(1, s, sizeof s));
    HOLDS(".. on !1ST, launched again between them: its first round, not held", "", C(FC_TRIG_SET, MH, 0, 0, 1, CD_N1ST, 0), SESS(), holds(1.9, s, sizeof s), C(FC_LAUNCH, MH, 0, 0, 0, 0, 0), holds(0.4, s, sizeof s));
    HOLDS(".. From the top with its stop waiting: let go there", " 0.0 to 0.4", SESS(), holds(0.03, s, sizeof s), C(FC_LAUNCH, MH, -1, 0, 0, 0, 0), holds(0.02, s, sizeof s), w_play(2), holds(1, s, sizeof s));
    HOLDS(".. on 2:2, its FOLLOW AGAIN taken back by a stop that waits longer: held from its line", " 8.0 to 9.0", C(FC_TRIG_SET, MH, 0, 0, 1, 2, 0), C(FC_CLIP_LEN, MH, 0, 8, 0, 0, 0), C(FC_CLIP_LAUNCH, MH, 0, 2, CF_AGAIN, 0, 0), SESS(), holds(0.95, s, sizeof s), C(FC_LAUNCH, MH, -1, 0, 0, 0, 0), holds(2, s, sizeof s));
    #undef HOLDS
    #undef SESS
}

/* Play and From the top pressed while the clock runs and something waits: the wait is taken at once, a stop as a clip, and all on one grid */
static double loud(double secs)
{
    long i = lround(secs * FD_SR / 128), k = 0;
    double e = 0;
    while (i-- > 0) {
        const float *o = w_render(128);
        int j;
        for (j = 0; j < 256; j++)
            e += (double)o[j] * o[j], k++;
    }
    return 10 * log10(e / (double)(k ? k : 1) + 1e-12);
}
static void long_note(void)                             /* track 2, clip 1: one note as long as its four bars */
{
    blank(0), put(0, 0, 60, 0), C(FC_CLIP_LEN, 1, 0, 64, 0, 0, 0), P.t[1].clip[0].n[0].len = 60 * FD_SUB;
}
static void test_play_waits(void)
{
    char why[500], s[2][300];
    double was, now, ctl;
    int i, c0, c1, t;
    /* a scene whose slots on tracks 2 and 3 are empty waits: Play stops them too */
    for (i = 0; i < 2; i++) {
        fresh(), w_bpm(120);
        for (t = 0; t < 3; t++)
            C(FC_TRACK_TYPE, t, -1, 0, 1, 0, 0), C(FC_NOTE_PUT, t, 0, 0, 60, 100, 24);
        C(FC_NOTE_PUT, 0, 1, 0, 72, 100, 24);
        w_scene(0), play(2.5, 0), i ? C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0) : w_scene(1), w_play(1);
        g_org = Q.tick, non = 0, play(1.9, 0);
        snprintf(why, sizeof why, "track 1:%s; tracks 2 and 3 play %d and %d, %d notes in all", struck(0, s[0], sizeof s[0]), Q.tr[1].clip, Q.tr[2].clip, non);
        ok(i ? ".. STOP ALL waits: every track stops" : "812: Play pressed while it runs, a scene waiting: its clip begins, the tracks it stops are stopped", Q.tr[1].clip == -1 && Q.tr[2].clip == -1 && !strcmp(s[0], i ? "" : " 72@0.00") && non == !i, why);
    }
    /* .. what they held is let go */
    long_note(), launch(0, 1), play(1, 0), ctl = loud(1), launch(-1, 0), w_play(1), play(1.5, 0), now = loud(0.5);
    snprintf(why, sizeof why, "%.0f dB while it sounds, %.0f dB two seconds after", ctl, now);
    ok(".. a stop waiting under a long note: the note ends", ctl > -60 && now < -90 && Q.tr[1].clip == -1, why);
    long_note(), lay(0, 64, 0, 0), C(FC_NOTE_PUT, 1, 1, 60, 60, 1, 1), lay(64, 64, 1, 0), from16(0), play(1, 0), was = loud(0.5);
    C(FC_ARR_SEEK, -1, -1, 64, 1, 1, 0), w_play(1), play(1.5, 0), now = loud(0.5);
    snprintf(why, sizeof why, "%.0f dB while it sounds, %.0f dB two seconds after; the playhead at %d", was, now, Q.apos);
    ok(".. a jump waiting under one: it lands, and the note ends", was > -60 && now < -90 && Q.apos >= 64 + 15 && Q.apos < 64 + 18, why);
    /* a jump that waits lands with the press, on its grid: not at its old line, a part of a sixteenth off the new one */
    for (i = 1; i <= 2; i++) {
        clips12(0), C(FC_NOTE_EDIT, 1, 0, 0, 36, 3, 0), lay(0, 32, 0, 0), lay(32, 32, 1, 0), from16(0), play(0.84, 0), C(FC_ARR_SEEK, -1, -1, 32, 1, 1, 0);
        g_org = Q.tick, non = 0, w_play(i), play(3, 0), struck(1, s[0], sizeof s[0]);
        ok(i == 1 ? ".. a jump that waits: from there, on the bars that begin with the press" : ".. From the top takes a jump that waits back", !strcmp(s[0], i == 1 ? " 40@0.00 40@16.00" : " 36@0.00 38@4.00 36@16.00 38@20.00"), s[0]);
    }
    /* .. and while the session is written into the arrangement, From the top begins the song again without a new grid for the take: the same */
    clips12(0), session(), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), play(1, 0), launch(1, 0), g_org = Q.tick, non = 0, w_play(2), play(0.2, 0), struck(1, s[0], sizeof s[0]);
    ok(".. recording the session, From the top takes the clip that waits at once", !strcmp(s[0], " 40@0.00"), s[0]);
    clips12(0), lay(0, 32, 0, 0), lay(32, 32, 1, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), from16(0), play(0.84, 0), C(FC_ARR_SEEK, -1, -1, 32, 1, 1, 0), g_org = Q.tick, non = 0, w_play(2), play(3, 0), struck(1, s[0], sizeof s[0]);
    ok(".. and a jump that waits", !strcmp(s[0], " 40@0.00 40@16.00"), s[0]);
    /* From the top off the beat, a clip waiting: at once, with the others */
    fresh(), w_bpm(120);
    for (t = 0; t < 2; t++)
        C(FC_TRACK_TYPE, t, -1, 0, 1, 0, 0), C(FC_NOTE_PUT, t, 0, 0, 60, 100, 24);
    C(FC_NOTE_PUT, 0, 1, 0, 72, 100, 24), w_scene(0), play(2.54, 0), C(FC_LAUNCH, 0, 1, 0, 0, 0, 0), g_org = Q.tick, non = 0, w_play(2), play(3, 0);
    snprintf(why, sizeof why, "track 1:%s; track 2:%s", struck(0, s[0], sizeof s[0]), struck(1, s[1], sizeof s[1]));
    ok(".. From the top off the beat, a clip waiting: taken at once, on the others' grid", !strcmp(s[0], " 72@0.00 72@16.00") && !strcmp(s[1], " 60@0.00 60@16.00"), why);
    /* the strips' */
    for (i = 1; i <= 2; i++) {
        hold_fresh(), C(FC_LAUNCH, MH, 0, 1, 0, 0, 0), play(1, 0), C(FC_LAUNCH, MH, -1, 0, 0, 0, 0), c0 = Q.sx[2].clip, w_play(i), c1 = Q.sx[2].clip, play(0.1, 0);
        snprintf(why, sizeof why, "it played %d, then %d; the master's level %.2f", c0, c1, (double)x_smix_now(2, 0));
        ok(i == 1 ? ".. the master's stop waiting, Play: stopped, its lock let go" : ".. and From the top", c0 == 0 && c1 == -1 && fabsf(x_smix_now(2, 0) - 0.1f) > 0.05f, why);
    }
}

/* the session recorded into the arrangement: a track that follows its arrangement plays its items as ever, not one step more at an item's end */
static void test_arec_follow(void)
{
    BOTH("812: while the session is recorded into the arrangement, a following track strikes nothing after its item", " 36@0.00 38@4.00", C(FC_NOTE_EDIT, 1, 0, 0, 36, 3, 0), lay(0, 16, 0, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), from16(0), play(3, 0));
    BOTH(".. nor an early note", ROUND1, lay(0, 16, 0, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), from16(0), play(3, 0));
    BOTH(".. and another clip's item begins on its line", ROUND1 " 40@16.00", lay(0, 16, 0, 0), lay(16, 16, 1, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), from16(0), play(3, 0));
}

/* a kit under LANES: a lane set to STEP, HOLD or GLIDE plays by itself on its effects and its mixer, as under STEP and as on a synth; a pad on steps of its own goes by them */
static float peak(double secs)
{
    long i = lround(secs * FD_SR / 32);
    float p = 0;
    while (i-- > 0) {
        const float *o = w_render(32);
        int k;
        for (k = 0; k < 32; k++)
            p = fabsf(o[k]) > p ? fabsf(o[k]) : p;
    }
    return p;
}
static void test_lanes_ways(void)
{
    static const char *const W[4] = { "TRIG", "STEP", "HOLD", "GLIDE" };
    static const float AT5[4] = { -1, -1, 0.2f, 0.6f }, AT13[4] = { -1, -1, 1, 0.6f }, AT9[4] = { 1, 1, 1, 1 };
    char why[600];
    int m, s, q;
    for (m = LANE_STEP; m <= LANE_GLIDE; m++) {
        int good = 1;
        why[0] = 0;
        for (q = 1; q >= 0; q--) {
            float v[6];
            uint32_t id;
            blank(1), C(FC_SEQ_TYPE, 1, -1, q ? SQ_LANES : SQ_STEP, 0, 0, 0);
            w_insadd(1, -1, IN_DRIVE), id = P.t[1].id_ins[0];
            for (s = 0; s < 16; s += 4)
                put(0, s, 36, 0);
            lock_at(1, 0, DV_INS1, 0, 0, 0.2f), lock_at(1, 0, DV_INS1, 0, 8, 1.0f), lock_at(1, 0, DV_MIX, MX_LEVEL, 0, 0.2f), lock_at(1, 0, DV_MIX, MX_LEVEL, 8, 1.0f);
            C(FC_LANE_MODE, 1, 0, 0, m, (int)id, 0), C(FC_LANE_MODE, 1, 0, MX_LEVEL, m, (int)P.t[1].id_mix, 0);
            session(), play(0.54, 0), v[0] = ins_held(1, 0), v[1] = mix_at(1, MX_LEVEL), play(0.5, 0), v[2] = ins_held(1, 0), v[3] = mix_at(1, MX_LEVEL), play(0.5, 0), v[4] = ins_held(1, 0), v[5] = mix_at(1, MX_LEVEL);
            for (s = 0; s < 2; s++)
                good &= near(v[s], AT5[m]) && near(v[2 + s], AT9[m]) && near(v[4 + s], AT13[m]);
            snprintf(why + strlen(why), sizeof why - strlen(why), "%s: DRIVE %.2f %.2f %.2f, LEVEL %.2f %.2f %.2f; ", q ? "LANES" : "STEP", (double)v[0], (double)v[2], (double)v[4], (double)v[1], (double)v[3], (double)v[5]);
        }
        snprintf(why + strlen(why), sizeof why - strlen(why), "at steps 5, 9 and 13; -1 nothing held");
        {
            char name[200];
            snprintf(name, sizeof name, "%sa kit under LANES plays a lane set to %s on an effect and the mixer, as under STEP", m == LANE_STEP ? "812: " : ".. ", W[m]);
            ok(name, good, why);
        }
    }
    {                                                   /* pad 1 on three steps of its own, its LEVEL held at 1, 0.5 and 0.1 on them: strikes 4 to 9 as 1 to 3 */
        static const float V[3] = { 1.0f, 0.5f, 0.1f };
        float pk[9];
        int good = 1;
        blank(1);
        for (s = 0; s < 3; s++) {
            const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 0, DV_SOUND, 0, SM_LEVEL, s, 0, V[s] };
            put(0, s, 36, 0), fd_cmd_apply(&k, 0, 0, 0);
        }
        P.t[1].clip[0].lane[0].len = 3, C(FC_LANE_MODE, 1, 0, SM_LEVEL, LANE_HOLD, (int)P.t[1].slot[0].id, 0);
        session();
        for (s = 0, why[0] = 0; s < 9; s++)
            pk[s] = peak(0.125), good &= s < 3 || fabsf(pk[s] - pk[s % 3]) < 0.25f * pk[s % 3], snprintf(why + strlen(why), sizeof why - strlen(why), " %.3f", (double)pk[s]);
        ok(".. a pad on three steps of its own, its LEVEL held a step each: every round as the first", good && pk[0] > 1.5f * pk[1] && pk[1] > 2 * pk[2], why);
    }
}

static const struct { const char *name; void (*fn)(void); } TESTS[] = {
    { "arm", test_arm },
    { "hand", test_hand },
    { "bake", test_bake },
    { "swap", test_swap },
    { "lanes", test_lanes },
    { "locklanes", test_locklanes },
    { "timeline", test_timeline },
    { "ghost", test_ghost },
    { "storm", test_storm },
    { "silence", test_silence },
    { "tumble", test_tumble },
    { "tumble2", test_tumble2 },
    { "tools", test_tools },
    { "routes", test_routes },
    { "returns", test_returns },
    { "session", test_session },
    { "arranger", test_arranger },
    { "jump", test_jump },
    { "recown", test_rec_own },
    { "rectl", test_rec_tl },
    { "reclost", test_rec_lost },
    { "recwait", test_rec_wait },
    { "recundo", test_rec_undone },
    { "tlmean", test_tl_meanwhile },
    { "own", test_own },
    { "lanes_own", test_lanes_own },
    { "bake_fx", test_bake_fx },
    { "route_rec", test_route_rec },
    { "row_delete", test_row_delete },
    { "row_own", test_row_own },
    { "row_undo_insert", test_row_undo_insert },
    { "row_delete_wait", test_row_delete_wait },
    { "strip_mod_key", test_strip_mod_key },
    { "strip_mod_key_transport", test_strip_mod_key_transport },
    { "row_last_guard", test_row_last_guard },
    { "rec_move", test_rec_move },
    { "rec_clip", test_rec_clip },
    { "rec_clip_count", test_rec_clip_count },
    { "clip_hold", test_clip_hold },
    { "clip_move", test_clip_move },
    { "clip_move_undo", test_clip_move_undo },
    { "rec_table", test_rec_table },
    { "move_more", test_move_more },
    { "held_more", test_held_more },
    { "rec_reader", test_rec_reader },
    { "audio_across", test_audio_across },
    { "rec_reader2", test_rec_reader2 },
    { "early", test_early },
    { "early_heard", test_early_heard },
    { "far_in", test_far_in },
    { "early_strip", test_early_strip },
    { "play_waits", test_play_waits },
    { "arec_follow", test_arec_follow },
    { "lanes_ways", test_lanes_ways },
};
int main(int argc, char **argv)
{
    for (size_t i = 0; i < sizeof TESTS / sizeof TESTS[0]; i++) {
        int want = argc < 2;
        for (int k = 1; k < argc; k++)
            want |= !strcmp(argv[k], TESTS[i].name);
        if (want)
            TESTS[i].fn();
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
