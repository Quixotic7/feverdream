/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The clip commands in random order (docs/REFACTOR-SPEC.md, phase 2, 2.6): make clip-fuzz.
 *
 * From fixed seeds, a random sequence of REC_CLIP (start, end at the bar, end now), the transport's Record on and off,
 * LAUNCH, a track's stop and STOP_ALL, CLIP_MOVE, CLIP_COPY, CLIP_HOLD and CLIP_PUT, CLIP_OP 0, SCENE_OP 0 to 3, UNDO,
 * REDO and time passing (blocks of q_process, as the page renders them), on the demo project with timeline items and
 * own clips laid on two tracks by the test. After every step the rules below are checked; on a failure, the seed and
 * the shortest sequence that still fails (steps taken out one at a time while it fails). `fd-clipfuzz n first`: n seeds
 * from seed first; CLIPFUZZ_DUMP=folder writes the two texts an undo failure compared there.
 *
 * The rules:
 *   player    every track's player: its clip and queued launch is none (-1; -2 a stop waits) or a used slot; or its clip
 *             is an emptied slot while anything waits on its launch time (queued not -1: a stop, or another clip; a
 *             move to another track, a delete or a paste lets the track play on to that time, by design: the design
 *             session's answers to F2 and G1, 17 December 2026). A strip's player always holds its chosen clip, used
 *             or not: it is not launched, and is not checked
 *   chosen    every track's chosen clip (clip_sel) is a used slot
 *   item      every timeline item names a used clip
 *   src       every used own clip's src is a session slot (0..15) or 255
 *   recslot   the recording's slot is a slot of the session
 *   refusal   a refused command changed nothing: the project (its text), the journal's depths, the recording
 *             (q_rec_clip, q_rec_slot and its wait, q_rec_sel0, q_rec_ending) and the players
 *   undo      an UNDO then a REDO gives the project's text back exactly. Checked after every step while no REC_CLIP
 *             recording runs (an undo that reaches its clip ends it first, on purpose: RC_ENDS). Undo and redo give a
 *             track's chosen clip back as the command found or left it (audit 454, answer B): where a LAUNCH came after
 *             the step undone, the chosen clips are left out of the comparison (G3). When each step was made is kept
 *             by the test beside the journal, from its depths (a push onto a full journal is taken to be any clip
 *             command, REC_CLIP or row command that took, or time that made a step)
 *
 * Expected failures: what today's engine breaks on purpose, before Builder E's 2.2 to 2.5 (the owner's answers 3, 4, 6),
 * the owner's later decision on an own clip deleted while items play it (emptied, kept a clip), and this test's
 * findings F1, F3 and F4 (docs/M0-AUDIT.md 502), each under its own name.
 * A rule's failure is let pass only on the track of the step that broke it, only when that step is the command the
 * answer is about, and only for as long as it stays broken; or broken again by a later command on a track and slot
 * where it was let pass before in the same run (finding G2). After Builder E's merge nothing is let pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"

int u_depth(void);
int u_redo_depth(void);

#define NSEED 200
#define NSTEP 60

enum { S_REC_START, S_REC_BAR, S_REC_NOW, S_RECORD_ON, S_RECORD_OFF, S_LAUNCH, S_STOP, S_STOP_ALL, S_MOVE, S_COPY, S_HOLD,
       S_PUT, S_DELETE, S_SCENE, S_UNDO, S_REDO, S_TIME, S_N };
static const char *const S_NAME[S_N] = { "REC_CLIP", "RECORD 2 (end at the bar)", "RECORD 0 (end now)", "RECORD 1", "RECORD 0",
    "LAUNCH", "LAUNCH -1 (stop)", "STOP_ALL", "CLIP_MOVE", "CLIP_COPY", "CLIP_HOLD", "CLIP_PUT", "CLIP_OP 0", "SCENE_OP",
    "UNDO", "REDO", "time" };
typedef struct { uint8_t kind; int8_t t, c, a, b; int16_t n; } step;

enum { R_PLAYER, R_CHOSEN, R_ITEM, R_SRC, R_RECSLOT, R_REFUSAL, R_UNDO, R_N };
static const char *const R_NAME[R_N] = { "player", "chosen", "item", "src", "recslot", "refusal", "undo" };

/* ------------------------------------------------------------------ expected failures (removed by 2.8) */
typedef struct { const char *name; int rule; int kind; int across, own, paste; } expect;     /* own: 1 only a session clip, 2 only an own clip; paste: SCENE_OP b 1, on any track */
static const expect EXPECTED[] = {
    { "Q3: a delete leaves the track's chosen clip on the emptied slot", R_CHOSEN, S_DELETE, 0, 0, 0 },
    { "Q3: a move to another track leaves the track's chosen clip on the emptied slot", R_CHOSEN, S_MOVE, 1, 0, 0 },
    { "Q4: a delete of the playing clip leaves its player on the emptied slot", R_PLAYER, S_DELETE, 0, 0, 0 },
    { "Q6: a delete leaves the timeline's items of the clip on the emptied slot", R_ITEM, S_DELETE, 0, 1, 0 },
    /* not Q6: the owner's decision (17 December 2026), made real by Builder E's 2.3: the own clip is emptied and kept a clip */
    { "an item names an own clip that CLIP_OP 0 emptied", R_ITEM, S_DELETE, 0, 2, 0 },
    { "Q6: a move to another track leaves the timeline's items of the clip on the emptied slot", R_ITEM, S_MOVE, 1, 0, 0 },
    /* clip-fuzz's own findings, made engine work by the design session (17 December 2026): */
    { "F1: a scene paste empties a slot that the timeline's items play (Builder E's 2.4)", R_ITEM, S_SCENE, 0, 0, 1 },
    { "F3: UNDO then REDO of a clip REC_CLIP recorded leaves the chosen clip the one before the recording (2.5)", R_UNDO, -1, 0, 0, 0 },
    { "F4: UNDO then REDO of a row put in, the chosen clip on it, loses the chosen clip and its empty clip (2.5)", R_UNDO, -1, 0, 0, 0 },
};
enum { E_F3 = 7, E_F4 = 8 };                           /* the two above, by their place */
#define NEXPECT ((int)(sizeof EXPECTED / sizeof EXPECTED[0]))
static int expect_used[NEXPECT + 1];

/* ------------------------------------------------------------------ the engine */
static fd_reply R;
static int C(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    return fd_cmd_apply(&k, 0, 0, &R) ? 1 : 0;
}
static char *text(void)
{
    size_t n;
    return st_to_text(&P, &n);
}
static int same(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static int used(int t, int c) { return c >= 0 && c < FD_NCA && P.t[t].clip[c].used; }

static void setup(void)
{
    int i;
    w_init();
    w_demo();
    /* clips with notes on two tracks that have no items yet, items of them on the timeline, and an own clip of each */
    for (i = 0; i < 4; i++)
        w_toggle(5, 1, i * 4, 60 + i), w_toggle(6, 1, i * 2, 48 + i), w_toggle(6, 2, i, 55 + i);
    C(FC_ARR_PUT, 5, -1, 0, 2, 0, 0);
    C(FC_ARR_PUT, 5, -1, 2, 2, 1, 0);
    C(FC_ARR_PUT, 6, -1, 0, 1, 1, 0);
    C(FC_ARR_PUT, 6, -1, 1, 2, 2, 0);
    C(FC_ARR_PUT, 6, -1, 4, 1, 0, 0);
    C(FC_ARR_EDIT, 5, -1, 32, 6, 0, 0);                 /* the item at bar 3 made its own */
    C(FC_ARR_EDIT, 6, -1, 16, 6, 0, 0);                 /* the item at bar 2 made its own */
    /* today a copied scene outlives the project (Q8): every run copies the same row first, so each is the same */
    C(FC_SCENE_OP, -1, -1, FD_NC - 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
}
static void pass_time(int blocks)
{
    int i;
    for (i = 0; i < blocks; i++)
        w_render(128);
}

/* what a refusal must leave as it was, beside the project's text and the journal */
typedef struct { int rc[FD_NT], rs[FD_NT], rw[FD_NT], sel0[FD_NT], ending; fd_play tr[FD_NT], sx[3]; } rec_state;
static void rec_take(rec_state *s)
{
    int t;
    memset(s, 0, sizeof *s);
    for (t = 0; t < FD_NT; t++)
        s->rc[t] = q_rec_clip(t), s->rs[t] = q_rec_slot(t, &s->rw[t]), s->sel0[t] = q_rec_sel0(t);
    s->ending = q_rec_ending();
    memcpy(s->tr, Q.tr, sizeof s->tr), memcpy(s->sx, Q.sx, sizeof s->sx);
}

static int apply(const step *s)
{
    switch (s->kind) {
    case S_REC_START: return C(FC_REC_CLIP, s->t, s->c, 0, 0, 0, 0);
    case S_REC_BAR: return C(FC_RECORD, -1, -1, 2, 0, 0, 0);
    case S_REC_NOW: case S_RECORD_OFF: return C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    case S_RECORD_ON: return C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    case S_LAUNCH: return C(FC_LAUNCH, s->t, s->c, s->a, 0, 0, 0);
    case S_STOP: return C(FC_LAUNCH, s->t, -1, s->a, 0, 0, 0);
    case S_STOP_ALL: return C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0);
    case S_MOVE: return C(FC_CLIP_MOVE, s->t, s->c, s->a, s->b, 0, 0);
    case S_COPY: return C(FC_CLIP_COPY, s->t, s->c, s->a, s->b, 0, 0);
    case S_HOLD: return C(FC_CLIP_HOLD, s->t, s->c, 0, 0, 0, 0);
    case S_PUT: return C(FC_CLIP_PUT, s->t, s->c, 0, 0, 0, 0);
    case S_DELETE: return C(FC_CLIP_OP, s->t, s->c, 0, 0, 0, 0);
    case S_SCENE: return C(FC_SCENE_OP, -1, -1, s->a, s->b, 0, 0);
    case S_UNDO: return C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    case S_REDO: return C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    case S_TIME: pass_time(s->n); return 1;
    }
    return 1;
}

/* the rules a state must keep: for each rule, a bit a track that breaks it (bit 8: something not of a track) */
static char g_why[R_N][FD_NT][200];                    /* how each track breaks each rule, said */
static uint8_t g_slot[R_N][FD_NT][FD_NCA];              /* .. and the slots it breaks it on */
static void broken(unsigned out[R_N])
{
    int t, i;
    memset(out, 0, sizeof(unsigned) * R_N), memset(g_slot, 0, sizeof g_slot);
#define SLOT(r, c) ((c) >= 0 && (c) < FD_NCA ? (void)(g_slot[r][t][c] = 1) : (void)0)
#define NOTE(r, bit, ...) ((out[r] & (bit) ? 0 : snprintf(g_why[r][t], sizeof g_why[r][t], __VA_ARGS__)), (void)(out[r] |= (bit)))
    for (t = 0; t < FD_NT; t++) {
        const fd_play *p = &Q.tr[t];
        const int sel = P.t[t].clip_sel, rc = q_rec_clip(t), rs = q_rec_slot(t, 0);
        if ((p->clip != -1 && !used(t, p->clip) && p->queued == -1) || (p->queued != -1 && p->queued != -2 && !used(t, p->queued)))
            NOTE(R_PLAYER, 1u << t, "track %d plays clip %d, queued %d (used %d, %d)", t + 1, p->clip, p->queued, used(t, p->clip), used(t, p->queued)),
            SLOT(R_PLAYER, p->clip), SLOT(R_PLAYER, p->queued);
        if (!used(t, sel))
            NOTE(R_CHOSEN, 1u << t, "track %d's chosen clip %d is not used", t + 1, sel), SLOT(R_CHOSEN, sel);
        for (i = 0; i < P.t[t].na; i++)
            if (!used(t, P.t[t].arr[i].clip))
                NOTE(R_ITEM, 1u << t, "track %d's item %d (sixteenth %u) names clip %d, not used", t + 1, i, (unsigned)P.t[t].arr[i].at, P.t[t].arr[i].clip),
                SLOT(R_ITEM, P.t[t].arr[i].clip);
        for (i = FD_NC; i < FD_NCA; i++)
            if (P.t[t].clip[i].used && P.t[t].clip[i].src >= FD_NC && P.t[t].clip[i].src != 255)
                NOTE(R_SRC, 1u << t, "track %d's own clip %d has src %d", t + 1, i, P.t[t].clip[i].src), SLOT(R_SRC, i);
        if ((rc != -1 && (rc < 0 || rc >= FD_NC)) || (rs != -1 && (rs < 0 || rs >= FD_NC)))
            NOTE(R_RECSLOT, 1u << t, "track %d records into clip %d (slot %d)", t + 1, rc, rs);
    }
#undef NOTE
#undef SLOT
}

/* one run of a sequence on a fresh engine. Returns the index of the step after which a rule failed, or -1; *rule the
 * rule, why its detail. A failure let pass as expected is counted in expect_used */
static int run(const step *seq, int n, int *rule, char *why, size_t nwhy, int count_expected)
{
    unsigned tol[R_N], was[R_N], now[R_N];
    static uint8_t ever[R_N][FD_NT][FD_NCA];            /* the slots a failure was let pass on, track by track */
    int recorded[FD_NT] = { 0 }, inserted = 0;          /* REC_CLIP took on that track in this run; a row was put in */
    int ust[64], nu = 0, rst[64], nr = 0, chose = -1;   /* the step each journal step was made by (undo, redo); the last LAUNCH */
    int i, r;
    setup();
    memset(tol, 0, sizeof tol), memset(ever, 0, sizeof ever);
    nu = u_depth(), nr = u_redo_depth();
    for (r = 0; r < nu; r++)
        ust[r] = -1;
    broken(was);
    for (r = 0; r < R_N; r++)
        if (was[r]) {
            *rule = r, snprintf(why, nwhy, "before the first step: %s", g_why[r][0]);
            return 0;
        }
    for (i = 0; i < n; i++) {
        const step *s = &seq[i];
        char *before = 0, *after;
        rec_state r0, r1;
        int d0 = 0, rd0 = 0, took, recording = 0, t;
        if (s->kind != S_TIME)
            before = text(), rec_take(&r0);
        d0 = u_depth(), rd0 = u_redo_depth();
        took = apply(s);
        {   /* the journal's mirror: which step made each of its steps */
            const int d1 = u_depth(), rd1 = u_redo_depth();
            int k;
            if (s->kind == S_UNDO)
                for (k = 0; k < d0 - d1 && nu > 0; k++)
                    rst[nr++] = ust[--nu];
            else if (s->kind == S_REDO)
                for (k = 0; k < d1 - d0 && nr > 0; k++)
                    ust[nu++] = rst[--nr];
            else if (d1 != d0 || rd1 != rd0 || (took && d0 == d1 && rd1 == 0 && (s->kind == S_MOVE || s->kind == S_COPY || s->kind == S_PUT
                     || s->kind == S_DELETE || s->kind == S_REC_START || (s->kind == S_SCENE && s->b))))
            {
                int add = d1 - d0 + (d0 == d1 ? 1 : 0), drop;
                if (d1 < d0)
                    add = 0;
                nr = 0;
                drop = nu + add - d1;                   /* steps that left the journal's far end */
                if (drop > 0)
                    memmove(ust, ust + drop, sizeof(int) * (size_t)(nu - drop)), nu -= drop;
                for (k = 0; k < add && nu < 64; k++)
                    ust[nu++] = i;
                while (nu > d1)
                    memmove(ust, ust + 1, sizeof(int) * (size_t)--nu);
            }
            if (took && s->kind == S_LAUNCH)
                chose = i;
        }
        if (took && s->kind == S_REC_START)
            recorded[s->t] = 1;
        if (took && s->kind == S_SCENE && s->b == 2)
            inserted = 1;
        if (!took) {
            after = text(), rec_take(&r1);
            if (!same(before, after) || u_depth() != d0 || u_redo_depth() != rd0 || memcmp(&r0, &r1, sizeof r0)) {
                *rule = R_REFUSAL;
                snprintf(why, nwhy, "refused \"%s\" (code %d): project %s, depth %d to %d, redo depth %d to %d, recording and players %s", R.err, R.code,
                         same(before, after) ? "unchanged" : "CHANGED", d0, u_depth(), rd0, u_redo_depth(), memcmp(&r0, &r1, sizeof r0) ? "CHANGED" : "unchanged");
                free(before), free(after);
                return i;
            }
            free(after);
        }
        free(before);
        /* the state's rules, the expected failures let pass */
        broken(now);
        for (r = 0; r < R_N; r++) {
            unsigned fresh = now[r] & ~was[r], bad;
            int e;
            tol[r] &= now[r];                           /* a failure let pass stays let pass only while it lasts */
            for (e = 0; e < NEXPECT; e++)
                if (took && EXPECTED[e].rule == r && EXPECTED[e].kind == s->kind && EXPECTED[e].paste && s->b == 1 && fresh) {
                    tol[r] |= fresh;
                    if (count_expected)
                        expect_used[e]++;
                } else if (took && EXPECTED[e].rule == r && EXPECTED[e].kind == s->kind && !EXPECTED[e].paste && s->t >= 0 && s->t < FD_NT
                    && (fresh & (1u << s->t)) && (!EXPECTED[e].across || s->a != s->t) && (!EXPECTED[e].own || (EXPECTED[e].own == 2) == (s->c >= FD_NC))) {
                    tol[r] |= 1u << s->t;
                    if (count_expected)
                        expect_used[e]++;
                }
            /* G2: broken again by a later command on a track and slot where it was let pass before */
            {
                int tt, c;
                for (tt = 0; tt < FD_NT; tt++)
                    if ((fresh & ~tol[r] & (1u << tt))) {
                        int all = 1;
                        for (c = 0; c < FD_NCA; c++)
                            all &= !g_slot[r][tt][c] || ever[r][tt][c];
                        if (all) {
                            tol[r] |= 1u << tt;
                            if (count_expected)
                                expect_used[NEXPECT]++;
                        }
                    }
                for (tt = 0; tt < FD_NT; tt++)          /* the slots let pass remembered, also as they move with rows */
                    if (tol[r] & now[r] & (1u << tt))
                        for (c = 0; c < FD_NCA; c++)
                            ever[r][tt][c] |= g_slot[r][tt][c];
            }
            bad = now[r] & ~tol[r];
            if (bad) {
                int tt;
                for (tt = 0; tt < FD_NT - 1 && !(bad & (1u << tt)); tt++)
                    ;
                *rule = r, snprintf(why, nwhy, "%s", g_why[r][tt]);
                return i;
            }
            was[r] = now[r];
        }
        /* an UNDO then a REDO gives the text back exactly, while no REC_CLIP recording runs */
        for (t = 0; t < FD_NT; t++)
            recording |= q_rec_clip(t) >= 0;
        if (!recording) {
            char *a = text(), *b;
            int sel[FD_NT];
            uint8_t used0[FD_NT][FD_NC];
            for (t = 0; t < FD_NT; t++) {
                int c;
                sel[t] = P.t[t].clip_sel;
                for (c = 0; c < FD_NC; c++)
                    used0[t][c] = P.t[t].clip[c].used;
            }
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            C(FC_UNDO, -1, -1, 1, 0, 0, 0);
            b = text();
            if (!same(a, b) && nu > 0 && chose > ust[nu - 1]) {
                /* G3: a LAUNCH came after the step undone: the chosen clips left out of the comparison */
                int moved = 0, now[FD_NT];
                char *c2;
                for (t = 0; t < FD_NT; t++)
                    if ((now[t] = P.t[t].clip_sel) != sel[t])
                        P.t[t].clip_sel = (uint8_t)sel[t], moved = 1;
                if (moved && same(a, c2 = text()))
                    free(b), b = c2;
                else if (moved) {                       /* more than the chosen clips differ: as it was, for F4 below */
                    free(c2);
                    for (t = 0; t < FD_NT; t++)
                        P.t[t].clip_sel = (uint8_t)now[t];
                }
            }
            if (!same(a, b)) {
                /* F3 and F4: what each changes put back as it was (as the engine will after 2.5); let pass only if the
                 * text is then exact. F3: the chosen clip alone, on a track REC_CLIP recorded on in this run (and, where Q3 had left
                 * the chosen clip on an empty slot, that slot's used mark). F4, after a
                 * row was put in in this run: the chosen clip, and the empty clip it was on (lost, or found a row
                 * further on) given back its used mark as it was */
                int e = -1, ok3 = 1, ok4 = inserted, any = 0;
                for (t = 0; t < FD_NT; t++)
                    if (P.t[t].clip_sel != sel[t]) {
                        const fd_clip *was = &P.t[t].clip[sel[t]];
                        any = 1;
                        ok3 &= recorded[t] && was->used == used0[t][sel[t]];
                        ok4 &= sel[t] < FD_NC && P.t[t].clip_sel < FD_NC && !was->nn;
                    }
                if (any && (ok3 || ok4)) {
                    char *c2;
                    for (t = 0; t < FD_NT; t++)
                        if (P.t[t].clip_sel != sel[t]) {
                            if (ok3) {                 /* F3 on a chosen clip Q3 left on an empty slot: that undo marked it a clip */
                                fd_clip *now = &P.t[t].clip[P.t[t].clip_sel];
                                if (!now->nn && P.t[t].clip_sel < FD_NC && ever[R_CHOSEN][t][P.t[t].clip_sel])
                                    now->used = used0[t][P.t[t].clip_sel];
                            } else {
                                fd_clip *now = &P.t[t].clip[P.t[t].clip_sel];
                                if (!now->nn)
                                    now->used = used0[t][P.t[t].clip_sel];
                                P.t[t].clip[sel[t]].used = used0[t][sel[t]];
                            }
                            P.t[t].clip_sel = (uint8_t)sel[t];
                        }
                    c2 = text();
                    if (same(a, c2))
                        e = ok3 ? E_F3 : E_F4;
                    free(c2);
                }
                if (e >= 0) {
                    if (count_expected)
                        expect_used[e]++;
                    free(a), free(b);
                    continue;
                }
            }
            if (!same(a, b)) {
                const char *dump = getenv("CLIPFUZZ_DUMP");      /* a folder: the two texts written there, to be compared */
                if (dump) {
                    char path[400];
                    FILE *f;
                    snprintf(path, sizeof path, "%s/before.txt", dump);
                    if ((f = fopen(path, "w")))
                        fputs(a, f), fclose(f);
                    snprintf(path, sizeof path, "%s/after.txt", dump);
                    if ((f = fopen(path, "w")))
                        fputs(b, f), fclose(f);
                }
                *rule = R_UNDO, snprintf(why, nwhy, "UNDO then REDO after it did not give the project's text back");
                free(a), free(b);
                return i;
            }
            free(a), free(b);
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ the sequences */
static uint32_t rng;
static uint32_t rnd(void) { rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5; return rng; }
static int pick(int n) { return (int)(rnd() % (uint32_t)n); }
static int slot(void) { return pick(8) ? pick(4) : pick(FD_NC); }   /* mostly the first rows, where the clips are */
static void make(int seed, step *seq, int n)
{
    int i;
    rng = 0x9e3779b9u ^ (uint32_t)seed * 2654435761u;
    if (!rng)
        rng = 1;
    for (i = 0; i < n; i++) {
        step *s = &seq[i];
        const int w = pick(100);
        memset(s, 0, sizeof *s);
        s->t = (int8_t)pick(FD_NT), s->c = (int8_t)slot();
        if (w < 7) s->kind = S_REC_START, s->c = (int8_t)(2 + pick(6));
        else if (w < 10) s->kind = S_REC_BAR;
        else if (w < 13) s->kind = S_REC_NOW;
        else if (w < 15) s->kind = S_RECORD_ON;
        else if (w < 17) s->kind = S_RECORD_OFF;
        else if (w < 25) s->kind = S_LAUNCH, s->a = (int8_t)(pick(2));
        else if (w < 28) s->kind = S_STOP, s->a = (int8_t)(pick(2));
        else if (w < 29) s->kind = S_STOP_ALL;
        else if (w < 41) s->kind = S_MOVE, s->a = (int8_t)(pick(2) ? s->t : pick(FD_NT)), s->b = (int8_t)slot();
        else if (w < 49) {
            s->kind = S_COPY, s->a = (int8_t)(pick(2) ? s->t : pick(FD_NT)), s->b = (int8_t)slot();
            if (!pick(6))
                s->c = (int8_t)(FD_NC + pick(2));       /* an own clip as the source */
        } else if (w < 53) s->kind = S_HOLD;
        else if (w < 57) s->kind = S_PUT;
        else if (w < 64) {
            s->kind = S_DELETE;
            if (!pick(6))
                s->c = (int8_t)(FD_NC + pick(2));       /* an own clip */
        } else if (w < 70) s->kind = S_SCENE, s->a = (int8_t)slot(), s->b = (int8_t)pick(4);
        else if (w < 77) s->kind = S_UNDO;
        else if (w < 81) s->kind = S_REDO;
        else s->kind = S_TIME, s->n = (int16_t)(1 + pick(pick(4) ? 40 : 400));
    }
}
static void show(const step *s)
{
    switch (s->kind) {
    case S_REC_START: case S_HOLD: case S_PUT: case S_DELETE: printf("%s t %d c %d", S_NAME[s->kind], s->t, s->c); break;
    case S_LAUNCH: printf("%s t %d c %d a %d", S_NAME[s->kind], s->t, s->c, s->a); break;
    case S_STOP: printf("%s t %d a %d", S_NAME[s->kind], s->t, s->a); break;
    case S_MOVE: case S_COPY: printf("%s t %d c %d a %d b %d", S_NAME[s->kind], s->t, s->c, s->a, s->b); break;
    case S_SCENE: printf("%s a %d b %d", S_NAME[s->kind], s->a, s->b); break;
    case S_TIME: printf("%s: %d blocks of 128", S_NAME[s->kind], s->n); break;
    default: printf("%s", S_NAME[s->kind]);
    }
}

/* the shortest sequence that still fails the same rule: steps taken out one at a time while it fails; then each
 * stretch of time made as short as it can be while it fails */
static int fails_as(const step *seq, int n, int rule, int *at)
{
    int r;
    char why[600];
    *at = run(seq, n, &r, why, sizeof why, 0);
    return *at >= 0 && r == rule;
}
static int shrink(step *seq, int n, int rule)
{
    int i, again = 1, at;
    while (again) {
        again = 0;
        for (i = n - 1; i >= 0; i--) {
            step keep[NSTEP];
            memcpy(keep, seq, sizeof(step) * (size_t)n);
            memmove(&seq[i], &seq[i + 1], sizeof(step) * (size_t)(n - i - 1));
            if (fails_as(seq, n - 1, rule, &at))
                n = at + 1, again = 1;
            else
                memcpy(seq, keep, sizeof(step) * (size_t)n);
            if (i > n)
                i = n;
        }
    }
    for (i = 0; i < n; i++)
        while (seq[i].kind == S_TIME && seq[i].n > 1) {
            const int was = seq[i].n;
            seq[i].n = (int16_t)(was / 2);
            if (!fails_as(seq, n, rule, &at) || at != n - 1) {
                seq[i].n = (int16_t)was;
                break;
            }
        }
    return n;
}

int main(int argc, char **argv)
{
    static step seq[NSTEP];
    const int nseed = argc > 1 ? atoi(argv[1]) : NSEED, first = argc > 2 ? atoi(argv[2]) : 1;     /* how many seeds, from which */
    const clock_t c0 = clock();
    int seed, fails = 0, e;
    for (seed = first; seed < first + nseed; seed++) {
        int rule, k, n, i;
        char why[600];
        make(seed, seq, NSTEP);
        k = run(seq, NSTEP, &rule, why, sizeof why, 1);
        if (k < 0)
            continue;
        fails++;
        printf("FAIL seed %d: rule %s after step %d (%s)\n", seed, R_NAME[rule], k + 1, why);
        n = shrink(seq, k + 1, rule);
        k = run(seq, n, &rule, why, sizeof why, 0);
        printf("  shortest sequence (%d steps), on the demo project with the test's items, Play on:\n", n);
        for (i = 0; i < n; i++)
            printf("   %2d. ", i + 1), show(&seq[i]), printf("\n");
        printf("  fails after step %d: rule %s: %s\n", k + 1, R_NAME[rule], why);
        if (fails >= 200)
            break;
    }
    for (e = 0; e < NEXPECT; e++)
        printf("expected failure, let pass %d times: %s\n", expect_used[e], EXPECTED[e].name);
    printf("expected failure, let pass %d times: any of them broken again by a later command on a track and slot where it was let pass (G2)\n", expect_used[NEXPECT]);
    printf("%s clip-fuzz: %d seeds of %d steps, %d failing, %.1f s\n", fails ? "FAIL" : "ok  ", seed - first, NSTEP, fails,
           (double)(clock() - c0) / CLOCKS_PER_SEC);
    return fails ? 1 : 0;
}
