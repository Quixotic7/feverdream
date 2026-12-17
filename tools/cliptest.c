/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The clip operations as they are today (docs/CLIP-OPS-INVENTORY.md, docs/REFACTOR-SPEC.md 0.4): make clip-test.
 *
 * These checks pin what CLIP_MOVE, CLIP_COPY, CLIP_PUT, a clip's delete (CLIP_OP 0) and the scene row commands
 * (SCENE_OP) do now, right or wrong, so that phase 2's rework can be shown to change nothing it does not mean to.
 * A check whose name begins "Q<n>:" pins something the inventory asks about under "Questions": it passes while the
 * engine does what it does today, and is to be changed only by the design session's answer.
 *
 * Each case: the project's text before, the command, its text after, then UNDO, then REDO. Undo must give the text
 * before, and redo the text after, unless a check says otherwise. A refusal must leave the text and the journal's
 * depth as they were. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

int u_depth(void);
int u_redo_depth(void);

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static fd_reply R;
static int C(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    return fd_cmd_apply(&k, 0, 0, &R) ? R.result : -1000;
}
static int lock(int t, int c, int id, int step, float v)     /* a lock on the track's sound, on that step */
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, (int16_t)c, DV_SOUND, -1, id, step, 0, v };
    return fd_cmd_apply(&k, 0, 0, &R);
}
#define UNDO() C(FC_UNDO, -1, -1, 0, 0, 0, 0)
#define REDO() C(FC_UNDO, -1, -1, 1, 0, 0, 0)
static void fresh(void)
{
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
}
static char *text(void)
{
    size_t n;
    return st_to_text(&P, &n);
}
static void play(double seconds)                        /* the engine run for that long, a block at a time, as the page runs it */
{
    long i;
    for (i = 0; i < (long)(seconds * FD_SR / 128); i++)
        w_render(128);
}
static int same(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static void notes(int t, int c, int n)                  /* n notes into the clip, one a step from step 0 */
{
    int i;
    for (i = 0; i < n; i++)
        C(FC_NOTE_TOGGLE, t, c, i, 60 + i, 0, 0);
}
static int nn(int t, int c) { return P.t[t].clip[c].nn; }
static int used(int t, int c) { return P.t[t].clip[c].used; }

/* the command, then undo, then redo: how each compared with the text before and after */
typedef struct { int res, undo_ok, redo_ok, d0, d1; char *before, *after; } turn;
static turn round_trip(int op, int t, int c, int a, int b)
{
    turn o;
    char *u, *rd;
    o.before = text(), o.d0 = u_depth();
    o.res = C(op, t, c, a, b, 0, 0);
    o.after = text(), o.d1 = u_depth();
    UNDO();
    u = text();
    REDO();
    rd = text();
    o.undo_ok = same(u, o.before), o.redo_ok = same(rd, o.after);
    free(u), free(rd);
    return o;
}
static void done(turn *o) { free(o->before), free(o->after); }
/* a refused command: its reply, and nothing changed, the journal's depth included. Its words as a reply holds them: the first 63 characters */
static int refused(int op, int t, int c, int a, int b, const char *words, char *why, size_t nwhy)
{
    char *before = text(), *after;
    const int d0 = u_depth(), res = C(op, t, c, a, b, 0, 0);
    int pass;
    after = text();
    pass = res == -1000 && !strncmp(R.err, words, sizeof R.err - 1) && same(before, after) && u_depth() == d0;
    snprintf(why, nwhy, "result %d, words \"%s\", project %s, depth %d to %d", res, R.err, same(before, after) ? "unchanged" : "CHANGED", d0, u_depth());
    free(before), free(after);
    return pass;
}

/* ------------------------------------------------------------------ CLIP_MOVE */
static void test_move(void)
{
    char why[400];
    turn o;
    /* within a track, onto an empty slot: one step (two joined), undo and redo exact */
    fresh();
    notes(1, 0, 3);
    o = round_trip(FC_CLIP_MOVE, 1, 0, 1, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s; clip 6 %d notes, clip 1 used %d", o.res, o.d0, o.d1,
             o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", nn(1, 5), used(1, 0));
    ok("move within a track onto an empty slot: two joined steps; undo gives the project before, redo the project after", o.res == 0 && o.d1 == o.d0 + 2 && o.undo_ok && o.redo_ok
       && nn(1, 5) == 3 && !used(1, 0), why);
    done(&o);
    /* .. its chosen clip follows it, and so do the player and a timeline item */
    fresh();
    notes(1, 0, 3);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    {
        const int na0 = P.t[1].na;
        int sel1, pl1, it1, sel2, pl2, it2, sel3, pl3;
        C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
        sel1 = P.t[1].clip_sel, pl1 = Q.tr[1].clip, it1 = na0 ? P.t[1].arr[0].clip : -1;
        UNDO();
        sel2 = P.t[1].clip_sel, pl2 = Q.tr[1].clip, it2 = na0 ? P.t[1].arr[0].clip : -1;
        REDO();
        sel3 = P.t[1].clip_sel, pl3 = Q.tr[1].clip;
        snprintf(why, sizeof why, "items %d; after the move: chosen %d, playing %d, item %d; undone: %d, %d, %d; redone: chosen %d, playing %d", na0, sel1, pl1, it1, sel2,
                 pl2, it2, sel3, pl3);
        ok("move within a track: the chosen clip, the player and the timeline's item follow it, and follow it back on undo", sel1 == 5 && pl1 == 5 && sel2 == 0 && pl2 == 0
           && sel3 == 5 && pl3 == 5 && (!na0 || (it1 == 5 && it2 == 0)), why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* across tracks, onto an empty slot */
    fresh();
    notes(1, 0, 3);
    o = round_trip(FC_CLIP_MOVE, 1, 0, 2, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s; track 3 clip 6: %d notes; track 2's chosen clip %d (used %d)", o.res, o.d0, o.d1,
             o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", nn(2, 5), P.t[1].clip_sel + 1, used(1, P.t[1].clip_sel));
    ok("move across tracks onto an empty slot: two joined steps; undo and redo exact", o.res == 0 && o.d1 == o.d0 + 2 && o.undo_ok && o.redo_ok && nn(2, 5) == 3, why);
    ok("Q3: move across tracks leaves the track it left with its chosen clip on the slot it emptied, not used", P.t[1].clip_sel == 0 && !used(1, 0), why);
    done(&o);
    /* .. the track it left, playing it: stopped as a deleted clip's is; undo does not start it again */
    fresh();
    notes(1, 0, 3);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    {
        int pl1, q1, pl2, q2;
        C(FC_CLIP_MOVE, 1, 0, 2, 5, 0, 0);
        pl1 = Q.tr[1].clip, q1 = Q.tr[1].queued;
        play(2.5);
        UNDO();
        pl2 = Q.tr[1].clip, q2 = Q.tr[1].queued;
        snprintf(why, sizeof why, "after the move: playing %d, waiting %d; a second on, undone: playing %d, waiting %d; track 3 playing %d", pl1, q1, pl2, q2, Q.tr[2].clip);
        ok("move across tracks of the clip that plays: its track stops at its launch time; undo brings the clip back but not its playing", pl1 == 0 && q1 == -2 && pl2 == -1
           && q2 == -1, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* onto a full slot: it is replaced, and undo gives it back */
    fresh();
    notes(1, 0, 3), notes(1, 5, 2);
    o = round_trip(FC_CLIP_MOVE, 1, 0, 1, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s; clip 6 %d notes", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS",
             nn(1, 5));
    ok("move onto a full slot replaces it; undo gives back both clips, redo the move", o.res == 0 && o.d1 == o.d0 + 2 && o.undo_ok && o.redo_ok && nn(1, 5) == 3, why);
    done(&o);
    /* onto, and from, the slot being recorded into by REC_CLIP */
    fresh();
    notes(1, 0, 3);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    ok("move onto the slot being recorded into is refused, nothing changed",
       refused(FC_CLIP_MOVE, 1, 0, 1, 4, "That slot is being recorded into. Nothing moves to or from it", why, sizeof why), why);
    ok("move from the slot being recorded into is refused, nothing changed",
       refused(FC_CLIP_MOVE, 1, 4, 1, 9, "That slot is being recorded into. Nothing moves to or from it", why, sizeof why), why);
    fd_cmd_apply(&(fd_cmd){ FC_CLIP_MOVE, 0, 0, 1, 0, -1, -1, 1, 4, 0, 0 }, 0, 0, &R);
    snprintf(why, sizeof why, "refused %d, code %d, words \"%s\", REC_BUSY by fd_cmd_rec_busy %d", R.result == -1, R.code, R.err, fd_cmd_rec_busy(&R));
    ok("Q2: move's refusal on a recorded slot answers code 2 (FD_E_REC_BUSY) and keeps words of its own", R.result == -1 && R.code == FD_E_REC_BUSY && fd_cmd_rec_busy(&R)
       && strncmp(R.err, "That clip is being recorded", 27), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* the plain Record's playing clip (the transport's Record over a clip that was there): a move from it and a copy or paste onto it are refused; a
     * copy from it is taken (the owner's answer 1, 497) */
    fresh();
    notes(1, 0, 3);
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(0.01);
    snprintf(why, sizeof why, "Record %d, playing %d, the slot recorded %d", Q.rec, Q.tr[1].clip, q_rec_slot(1, 0));
    {
        char w2[400];
        const int mv = refused(FC_CLIP_MOVE, 1, 0, 1, 9, "That slot is being recorded into. Nothing moves to or from it", w2, sizeof w2);
        const int cp = C(FC_CLIP_COPY, 1, 0, 1, 9, 0, 0);
        char w3[400], w4[400];
        int onto, ps;
        C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
        ps = refused(FC_CLIP_PUT, 1, 0, 0, 0, "Nothing is pasted onto a slot being recorded into", w3, sizeof w3) && R.code == FD_E_REC_BUSY;
        onto = refused(FC_CLIP_COPY, 1, 9, 1, 0, "Nothing is copied onto a slot being recorded into", w4, sizeof w4) && R.code == FD_E_REC_BUSY;
        snprintf(why + strlen(why), sizeof why - strlen(why), "; move: %s; copy from it %d; paste onto it: %s; copy onto it: %s", w2, cp, w3, w4);
        ok("Q1: the transport's Record into a playing clip: a move from it, a paste onto it and a copy onto it are refused (code 2); a copy from it is taken",
           q_rec_slot(1, 0) == 0 && mv && cp == 0 && nn(1, 9) == 3 && ps && onto, why);
    }
    C(FC_RECORD, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* an audio clip across tracks: refused; within its own track: taken */
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    C(FC_CLIP_NAME, 3, 0, 0, 0, 0, 0);
    ok("move of an audio clip to another track is refused, nothing changed",
       refused(FC_CLIP_MOVE, 3, 0, 2, 5, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    notes(1, 0, 2);
    ok("move of a note clip onto an audio track is refused, nothing changed",
       refused(FC_CLIP_MOVE, 1, 0, 3, 5, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    o = round_trip(FC_CLIP_MOVE, 3, 0, 3, 5);
    snprintf(why, sizeof why, "result %d; undo %s; redo %s", o.res, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("move of an audio clip within its own track is taken; undo and redo exact", o.res == 0 && o.undo_ok && o.redo_ok, why);
    done(&o);
    /* a clip with locks onto a track whose devices differ: how many locks did not fit */
    fresh();
    notes(1, 0, 2);
    lock(1, 0, SY_CUT, 0, 0.3f), lock(1, 0, SY_RES, 1, 0.7f);
    {
        const int nl0 = P.t[1].clip[0].nl;
        o = round_trip(FC_CLIP_MOVE, 1, 0, 0, 5);
        snprintf(why, sizeof why, "locks %d; onto the kit: result %d, %d kept; undo %s; redo %s", nl0, o.res, P.t[0].clip[5].nl, o.undo_ok ? "exact" : "DIFFERS",
                 o.redo_ok ? "exact" : "DIFFERS");
        ok("move of a synth's clip with two sound locks onto a kit: both dropped, the result says 2; undo gives them back", nl0 == 2 && o.res == 2 && P.t[0].clip[5].nl == 0
           && o.undo_ok && o.redo_ok, why);
        done(&o);
        UNDO();
        o = round_trip(FC_CLIP_MOVE, 1, 0, 2, 5);
        snprintf(why, sizeof why, "onto another synth: result %d, %d kept", o.res, P.t[2].clip[5].nl);
        ok("move of the same clip onto another synth: none dropped", o.res == 0 && P.t[2].clip[5].nl == 2 && o.undo_ok && o.redo_ok, why);
        done(&o);
    }
    /* the other refusals */
    fresh();
    ok("move from an empty slot is refused", refused(FC_CLIP_MOVE, 1, 5, 1, 6, "That slot holds no clip to move", why, sizeof why), why);
    ok("move to no such slot is refused", refused(FC_CLIP_MOVE, 1, 0, 1, FD_NC, "No such place to move to", why, sizeof why), why);
    ok("move from an own clip (16 and up) is refused", refused(FC_CLIP_MOVE, 1, FD_NC, 1, 3, "No such place to move to", why, sizeof why), why);
    ok("move of a track's clip onto a return is refused",
       refused(FC_CLIP_MOVE, 1, 0, FD_NT, 3, "Clips move between tracks, or between returns and master", why, sizeof why), why);
    {
        const int d0 = u_depth(), r = C(FC_CLIP_MOVE, 1, 0, 1, 0, 0, 0);
        snprintf(why, sizeof why, "result %d, depth %d to %d", r, d0, u_depth());
        ok("move onto its own slot is taken and does nothing, no step", r == 0 && u_depth() == d0, why);
    }
}

/* ------------------------------------------------------------------ CLIP_COPY */
static void test_copy(void)
{
    char why[400];
    turn o;
    fresh();
    notes(1, 0, 3);
    o = round_trip(FC_CLIP_COPY, 1, 0, 1, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s; clip 6 %d notes, clip 1 %d", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS",
             o.redo_ok ? "exact" : "DIFFERS", nn(1, 5), nn(1, 0));
    ok("copy within a track: one step; undo and redo exact; the clip copied stays", o.res == 0 && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 5) == 3 && nn(1, 0) == 3, why);
    done(&o);
    fresh();
    notes(1, 0, 3);
    o = round_trip(FC_CLIP_COPY, 1, 0, 2, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("copy across tracks: one step; undo and redo exact", o.res == 0 && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(2, 5) == 3, why);
    done(&o);
    fresh();
    notes(1, 0, 3), notes(1, 5, 2);
    o = round_trip(FC_CLIP_COPY, 1, 0, 1, 5);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("copy onto a full slot replaces it; undo gives it back", o.res == 0 && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 5) == 3, why);
    done(&o);
    /* the same copy twice: the second is a step that changes nothing */
    {
        const int d0 = u_depth();
        C(FC_CLIP_COPY, 1, 0, 1, 5, 0, 0);
        snprintf(why, sizeof why, "depth %d to %d", d0, u_depth());
        ok("a copy that gives the slot what it holds already is still a step of undo", u_depth() == d0 + 1, why);
    }
    /* the slot being recorded into */
    fresh();
    notes(1, 0, 3);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    ok("copy onto the slot being recorded into is refused, nothing changed",
       refused(FC_CLIP_COPY, 1, 0, 1, 4, "Nothing is copied onto a slot being recorded into", why, sizeof why), why);
    {   /* (the owner's answer 1, 497: the clip as it is at that moment, the recording going on) */
        const int d0 = u_depth(), r = C(FC_CLIP_COPY, 1, 4, 1, 9, 0, 0);
        snprintf(why, sizeof why, "result %d, depth %d to %d, clip 10 used %d, recording %d", r, d0, u_depth(), used(1, 9), q_rec_clip(1));
        ok("Q1: copy from the slot being recorded into is taken: one step, the recording goes on", r == 0 && u_depth() == d0 + 1 && used(1, 9) && q_rec_clip(1) == 4, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* audio */
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    C(FC_CLIP_NAME, 3, 0, 0, 0, 0, 0);
    ok("copy of an audio clip to another track is refused", refused(FC_CLIP_COPY, 3, 0, 2, 5, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    notes(1, 0, 2);
    ok("copy of a note clip onto an audio track is refused", refused(FC_CLIP_COPY, 1, 0, 3, 5, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    /* locks */
    fresh();
    notes(1, 0, 2);
    lock(1, 0, SY_CUT, 0, 0.3f), lock(1, 0, SY_RES, 1, 0.7f);
    o = round_trip(FC_CLIP_COPY, 1, 0, 0, 5);
    snprintf(why, sizeof why, "result %d, %d kept; undo %s; redo %s", o.res, P.t[0].clip[5].nl, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("copy of a synth's clip with two sound locks onto a kit: both dropped, the result says 2", o.res == 2 && P.t[0].clip[5].nl == 0 && o.undo_ok && o.redo_ok, why);
    done(&o);
    /* the other refusals; onto itself */
    fresh();
    ok("copy to no such slot is refused", refused(FC_CLIP_COPY, 1, 0, 1, FD_NC, "No such place to copy to", why, sizeof why), why);
    ok("copy of a track's clip onto a return is refused",
       refused(FC_CLIP_COPY, 1, 0, FD_NT, 3, "Clips paste between tracks, or between returns and master", why, sizeof why), why);
    {
        const int d0 = u_depth(), r = C(FC_CLIP_COPY, 1, 0, 1, 0, 0, 0);
        snprintf(why, sizeof why, "result %d, depth %d to %d", r, d0, u_depth());
        ok("copy onto its own slot is taken and does nothing, no step", r == 0 && u_depth() == d0, why);
    }
    /* an empty slot copied: taken, the slot it goes to made used */
    fresh();
    notes(1, 5, 2);
    {
        const int r = C(FC_CLIP_COPY, 1, 9, 1, 5, 0, 0);
        snprintf(why, sizeof why, "result %d; clip 6: %d notes, used %d", r, nn(1, 5), used(1, 5));
        ok("copy of an empty slot is taken: the slot it goes to is emptied and marked used", r == 0 && nn(1, 5) == 0 && used(1, 5), why);
    }
}

/* ------------------------------------------------------------------ CLIP_HOLD, CLIP_PUT */
static int paste(int t, int c, int a, int b, turn *o)
{
    C(FC_CLIP_HOLD, t, c, 0, 0, 0, 0);
    *o = round_trip(FC_CLIP_PUT, a, b, 0, 0);
    return o->res;
}
static void test_paste(void)
{
    char why[400];
    turn o;
    fresh();
    notes(1, 0, 3);
    paste(1, 0, 1, 5, &o);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("paste within a track: one step; undo and redo exact", o.res == 0 && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 5) == 3, why);
    done(&o);
    fresh();
    notes(1, 0, 3);
    paste(1, 0, 2, 5, &o);
    snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("paste across tracks: one step; undo and redo exact", o.res == 0 && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(2, 5) == 3, why);
    done(&o);
    fresh();
    notes(1, 0, 3), notes(1, 5, 2);
    paste(1, 0, 1, 5, &o);
    snprintf(why, sizeof why, "result %d; undo %s; redo %s", o.res, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("paste onto a full slot replaces it; undo gives it back", o.res == 0 && o.undo_ok && o.redo_ok && nn(1, 5) == 3, why);
    done(&o);
    /* what is held is the clip as it was held: a change after is not pasted */
    fresh();
    notes(1, 0, 3);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    notes(1, 0, 1);                                     /* (the first note toggled off) */
    C(FC_CLIP_PUT, 1, 5, 0, 0, 0, 0);
    snprintf(why, sizeof why, "the slot now %d notes, pasted %d", nn(1, 0), nn(1, 5));
    ok("paste gives the clip as it was held, not as its slot is now", nn(1, 0) == 2 && nn(1, 5) == 3, why);
    /* the slot being recorded into: onto it refused; held from it before, taken */
    fresh();
    notes(1, 0, 3);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    ok("paste onto the slot being recorded into is refused, nothing changed",
       refused(FC_CLIP_PUT, 1, 4, 0, 0, "Nothing is pasted onto a slot being recorded into", why, sizeof why), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* audio: held from an audio track, pasted onto another; a note clip onto an audio track */
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);
    C(FC_CLIP_NAME, 3, 0, 0, 0, 0, 0);
    C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0);
    ok("paste of an audio clip onto another track is refused", refused(FC_CLIP_PUT, 2, 5, 0, 0, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    notes(1, 0, 2);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    ok("paste of a note clip onto an audio track is refused", refused(FC_CLIP_PUT, 3, 5, 0, 0, "An audio track's clips are sound, and stay on their own track", why, sizeof why), why);
    /* locks */
    fresh();
    notes(1, 0, 2);
    lock(1, 0, SY_CUT, 0, 0.3f), lock(1, 0, SY_RES, 1, 0.7f);
    paste(1, 0, 0, 5, &o);
    snprintf(why, sizeof why, "result %d, %d kept; undo %s; redo %s", o.res, P.t[0].clip[5].nl, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
    ok("paste of a synth's clip with two sound locks onto a kit: both dropped, the result says 2", o.res == 2 && P.t[0].clip[5].nl == 0 && o.undo_ok && o.redo_ok, why);
    done(&o);
    /* the other refusals */
    fresh();
    ok("paste with nothing held is refused", refused(FC_CLIP_PUT, 1, 5, 0, 0, "No clip is copied: copy or cut one first", why, sizeof why), why);
    ok("hold of an empty slot is refused", refused(FC_CLIP_HOLD, 1, 5, 0, 0, "That slot holds no clip to copy", why, sizeof why), why);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    ok("paste onto an own clip (16 and up) is refused", refused(FC_CLIP_PUT, 1, FD_NC, 0, 0, "No such place to paste to", why, sizeof why), why);
    ok("paste of a track's clip onto a return is refused",
       refused(FC_CLIP_PUT, FD_NT, 3, 0, 0, "Clips paste between tracks, or between returns and master", why, sizeof why), why);
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    ok("a new project forgets what was held", refused(FC_CLIP_PUT, 1, 5, 0, 0, "No clip is copied: copy or cut one first", why, sizeof why), why);
}

/* ------------------------------------------------------------------ a clip's delete (CLIP_OP 0) */
static void test_delete(void)
{
    char why[400];
    turn o;
    fresh();
    notes(1, 3, 3);
    C(FC_LAUNCH, 1, 3, 2, 0, 0, 0);                     /* (chosen only) */
    o = round_trip(FC_CLIP_OP, 1, 3, 0, 0);
    snprintf(why, sizeof why, "depth %d to %d; undo %s; redo %s; used %d, chosen %d", o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", used(1, 3),
             P.t[1].clip_sel);
    ok("delete: one step; undo and redo exact", o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && !used(1, 3) && nn(1, 3) == 0, why);
    ok("Q3: delete leaves the track's chosen clip on the slot it emptied, not used", P.t[1].clip_sel == 3 && !used(1, 3), why);
    done(&o);
    /* the clip that plays, deleted: its player is left on the slot */
    fresh();
    notes(1, 0, 3);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
    snprintf(why, sizeof why, "playing %d, waiting %d", Q.tr[1].clip, Q.tr[1].queued);
    ok("Q4: delete of the clip that plays leaves its player on the emptied slot", Q.tr[1].clip == 0 && Q.tr[1].queued == -1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* the slot being recorded into: not refused; the recording ends first and Record goes off */
    fresh();
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    play(0.01);
    {
        const int r = C(FC_CLIP_OP, 1, 4, 0, 0, 0, 0);
        snprintf(why, sizeof why, "result %d; recording %d; Record %d; used %d", r, q_rec_clip(1), Q.rec, used(1, 4));
        ok("delete of the slot being recorded into is taken: the recording ends first, Record off", r == 0 && q_rec_clip(1) == -1 && !Q.rec && !used(1, 4), why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a timeline item of the slot: left pointing at it */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
    snprintf(why, sizeof why, "items %d, the first plays clip %d", P.t[1].na, P.t[1].na ? P.t[1].arr[0].clip : -1);
    ok("delete leaves a timeline item of the slot in place, on the emptied slot", P.t[1].na >= 1 && P.t[1].arr[0].clip == 0, why);
}

/* ------------------------------------------------------------------ the scene row commands (SCENE_OP) */
static void test_rows(void)
{
    char why[400];
    turn o;
    /* PASTE OVER with nothing copied (first, while this program has copied no scene) */
    fresh();
    ok("paste a scene with none copied is refused", refused(FC_SCENE_OP, -1, -1, 4, 1, "No scene is copied yet", why, sizeof why), why);
    /* INSERT (2): the rows below move down; undo and redo exact */
    fresh();
    notes(1, 2, 3), notes(2, 3, 1);
    C(FC_LAUNCH, 1, 2, 2, 0, 0, 0);
    o = round_trip(FC_SCENE_OP, -1, -1, 1, 2);
    snprintf(why, sizeof why, "depth %d to %d; undo %s; redo %s; track 2: clip 3 %d notes, clip 4 %d, chosen %d", o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS",
             o.redo_ok ? "exact" : "DIFFERS", nn(1, 2), nn(1, 3), P.t[1].clip_sel + 1);
    ok("insert a scene: the rows from it move down one, the chosen clip with them; undo and redo exact", o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 2) == 0 && nn(1, 3) == 3
       && P.t[1].clip_sel == 3, why);
    done(&o);
    /* DELETE (3) */
    fresh();
    notes(1, 2, 3), notes(1, 3, 1);
    o = round_trip(FC_SCENE_OP, -1, -1, 2, 3);
    snprintf(why, sizeof why, "depth %d to %d; undo %s; redo %s; track 2 clip 3 %d notes", o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", nn(1, 2));
    ok("delete a scene: the rows below move up one; undo and redo exact", o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 2) == 1, why);
    done(&o);
    /* COPY (0) then PASTE OVER (1) */
    fresh();
    notes(1, 2, 3), notes(2, 5, 2);
    {
        const int d0 = u_depth(), r0 = C(FC_SCENE_OP, -1, -1, 2, 0, 0, 0);
        snprintf(why, sizeof why, "result %d, depth %d to %d", r0, d0, u_depth());
        ok("copy a scene: taken, no step", r0 == 0 && u_depth() == d0, why);
    }
    o = round_trip(FC_SCENE_OP, -1, -1, 5, 1);
    snprintf(why, sizeof why, "depth %d to %d; undo %s; redo %s; row 6: track 2 %d notes, track 3 %d", o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS",
             nn(1, 5), nn(2, 5));
    ok("paste a scene over another: row 6 holds row 3's clips; undo and redo exact", o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok && nn(1, 5) == 3 && nn(2, 5) == 0, why);
    done(&o);
    /* a copied scene outlives its project, as a held clip does not */
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    {
        const int r = C(FC_SCENE_OP, -1, -1, 5, 1, 0, 0);
        snprintf(why, sizeof why, "paste after a new project: result %d \"%s\"; row 6 track 2: %d notes", r, R.err, nn(1, 5));
        ok("Q8: a scene copied is pasted into the next project (a held clip is forgotten with its project)", r == 0 && nn(1, 5) == 3, why);
    }
    /* refusals */
    fresh();
    ok("insert a scene at the sixteenth is refused", refused(FC_SCENE_OP, -1, -1, FD_NC - 1, 2, "Scene 16 is not empty: there is no room to put a scene in", why, sizeof why), why);
    notes(1, FD_NC - 1, 1);
    ok("insert a scene while the sixteenth holds a clip is refused",
       refused(FC_SCENE_OP, -1, -1, 3, 2, "Scene 16 is not empty: there is no room to put a scene in", why, sizeof why), why);
    ok("no such scene operation is refused", refused(FC_SCENE_OP, -1, -1, 3, 4, "No such scene", why, sizeof why), why);
    ok("no such scene is refused", refused(FC_SCENE_OP, -1, -1, FD_NC, 0, "No such scene", why, sizeof why), why);
    /* an own clip's session clip (src): not moved with its row */
    fresh();
    notes(1, 4, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 4, 0);
    {
        int own = C(FC_ARR_EDIT, 1, -1, 0, 6, 0, 0), src0 = -1, src1 = -1, item1 = -1;
        if (own >= FD_NC)
            src0 = P.t[1].clip[own].src;
        C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);             /* a scene put in above it */
        if (own >= FD_NC)
            src1 = P.t[1].clip[own].src;
        item1 = P.t[1].na ? P.t[1].arr[0].clip : -1;
        snprintf(why, sizeof why, "own clip %d, made from clip %d; after a scene put in above: from %d (the session clip is now clip %d), the item plays %d", own, src0, src1, 5, item1);
        ok("Q5: a scene put in above leaves an own clip's session clip (src) where it was, while the session clip moved down", own >= FD_NC && src0 == 4 && src1 == 4
           && nn(1, 5) == 3, why);
    }
    /* move across tracks: the items and own clips of the track it left stay on the emptied slot */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 2, 5, 0, 0);
    snprintf(why, sizeof why, "items %d, the first plays clip %d (used %d)", P.t[1].na, P.t[1].na ? P.t[1].arr[0].clip : -1, used(1, 0));
    ok("Q6: move across tracks leaves the timeline's items of the clip on the emptied slot of the track it left", P.t[1].na >= 1 && P.t[1].arr[0].clip == 0 && !used(1, 0), why);
}

/* ------------------------------------------------------------------ refusals whose words a reply once could not hold whole (Q7: the owner's words, 490) */
static void test_words(void)
{
    static const char *const SHORT[] = {
        "That slot is being recorded into. Nothing moves to or from it",
        "Clips move between tracks, or between returns and master",
        "Clips paste between tracks, or between returns and master",
    };
    char why[400];
    size_t i;
    fresh();
    notes(1, 0, 1);
    C(FC_CLIP_MOVE, 1, 0, FD_NT, 3, 0, 0);
    for (i = 0; i < sizeof SHORT / sizeof SHORT[0]; i++) {
        snprintf(why, sizeof why, "%zu characters; a reply holds %zu", strlen(SHORT[i]), sizeof R.err - 1);
        ok(i == 0 ? "Q7: move's refusal on a recorded slot fits a reply whole" : i == 1
           ? "Q7: move's refusal between a track and a return fits a reply whole" : "Q7: copy's and paste's refusal between a track and a return fits a reply whole",
           strlen(SHORT[i]) <= sizeof R.err - 1, why);
    }
    snprintf(why, sizeof why, "\"%s\"", R.err);
    ok("Q7: the move's words arrive whole", !strcmp(R.err, SHORT[1]), why);
}

/* ------------------------------------------------------------------ the journal's limit: 12 steps, a joined move at its edge */
static void test_limit(void)
{
    char why[400];
    int i, d, undos, at5, at0, n2;
    char *start, *end, *back, *again;
    /* a note and eleven single steps, then a move (two joined): the two oldest steps leave; the move stays whole */
    fresh();
    notes(1, 0, 1);
    start = text();
    for (i = 0; i < 11; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    end = text();
    d = u_depth();
    for (undos = 0; UNDO() == 1; undos++)
        ;
    at0 = used(1, 0), at5 = used(1, 5), n2 = nn(2, 0);
    back = text();
    for (i = 0; i < undos; i++)
        REDO();
    again = text();
    snprintf(why, sizeof why, "depth %d; %d undos to the end; then clip 1 used %d, clip 6 used %d, track 3 %d notes; redone all: %s", d, undos, at0, at5, n2,
             same(again, end) ? "exact" : "DIFFERS");
    ok("twelve steps and a move (two joined): twelve kept, the two oldest steps gone; the move undone whole", d == 12 && undos == 11 && at0 && !at5 && n2 == 1
       && same(again, end) && !same(back, start), why);
    free(start), free(end), free(back), free(again);
    /* a move first, then eleven steps: the move is the oldest and leaves whole, both its steps */
    fresh();
    notes(1, 0, 1);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    for (i = 0; i < 11; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    d = u_depth();
    for (undos = 0; UNDO() == 1; undos++)
        ;
    snprintf(why, sizeof why, "depth %d; %d undos; then clip 1 used %d, clip 6 used %d, track 3 %d notes", d, undos, used(1, 0), used(1, 5), nn(2, 0));
    ok("a move and then eleven steps: the move leaves the journal whole, never half of it", d == 11 && undos == 11 && !used(1, 0) && used(1, 5) && nn(2, 0) == 0, why);
    /* one step, a move, then ten: the twelfth push takes the first step; the next takes the move whole */
    fresh();
    notes(1, 0, 1);
    C(FC_NOTE_TOGGLE, 3, 0, 0, 60, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    for (i = 0; i < 10; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    d = u_depth();
    C(FC_NOTE_TOGGLE, 2, 0, 10, 60, 0, 0);
    snprintf(why, sizeof why, "depth after ten more %d; after one more %d", d, u_depth());
    ok("at the edge a move's two steps leave together: depth 12, then 11", d == 12 && u_depth() == 11, why);
    /* a move within a track that carries a timeline item: three joined steps, at the edge */
    fresh();
    notes(1, 0, 1);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    d = u_depth();
    for (i = 0; i < 9; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    {
        const int d9 = u_depth();
        C(FC_NOTE_TOGGLE, 2, 0, 9, 60, 0, 0);
        snprintf(why, sizeof why, "the move with its item %d steps (after the item's own); after nine more %d; after one more %d", d, d9, u_depth());
        ok("a move with a timeline item is three joined steps, and they leave together", d9 == 12 && u_depth() == 10, why);
    }
}

int main(void)
{
    test_move();
    test_copy();
    test_paste();
    test_delete();
    test_rows();
    test_words();
    test_limit();
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
