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
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

int u_depth(void);
int u_redo_depth(void);
float *w_state(void);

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
    ok("Q3: move across tracks of a track's only clip, chosen: its chosen slot stays, marked as a clip (empty, used)", P.t[1].clip_sel == 0 && used(1, 0) && nn(1, 0) == 0, why);
    done(&o);
    /* .. the chosen clip moved to another track: the nearest clip above becomes the chosen one, else the nearest below (the owner's answer 3, 498) */
    {
        int k, sel[3];
        for (k = 0; k < 3; k++) {
            fresh();
            notes(1, 6, 2);                             /* the clip chosen and moved: slot 7 */
            if (k == 0)
                notes(1, 2, 1), notes(1, 4, 1), notes(1, 9, 1);     /* above at 3 and 5, below at 10: 5 */
            else if (k == 1)
                notes(1, 9, 1), notes(1, 12, 1);        /* none above, below at 10 and 13: 10 */
            C(FC_LAUNCH, 1, 6, 4, 0, 0, 0);             /* (chosen only) */
            if (k > 0)
                C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);        /* (the starter clip on slot 1 out) */
            C(FC_CLIP_MOVE, 1, 6, 2, 5, 0, 0);
            sel[k] = P.t[1].clip_sel;
        }
        snprintf(why, sizeof why, "with clips above at 3 and 5: chosen %d; none above, below at 10: %d; with no other clip: %d (used %d)", sel[0] + 1, sel[1] + 1, sel[2] + 1,
                 used(1, sel[2]));
        ok("Q3: move of the chosen clip to another track: the nearest clip above is chosen, else the nearest below, else its slot, marked as a clip", sel[0] == 4
           && sel[1] == 9 && sel[2] == 6 && used(1, 6), why);
    }
    /* .. and undo gives back the chosen clip as it was before the move, redo as the move left it (498) */
    fresh();
    notes(1, 6, 2), notes(1, 2, 1);
    C(FC_LAUNCH, 1, 6, 4, 0, 0, 0);
    o = round_trip(FC_CLIP_MOVE, 1, 6, 2, 5);
    snprintf(why, sizeof why, "undo %s; redo %s; chosen after the redo %d", o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", P.t[1].clip_sel + 1);
    ok("Q3: undo of a move of the chosen clip to another track gives back the chosen clip, redo the nearest one again", o.undo_ok && o.redo_ok && P.t[1].clip_sel == 2, why);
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
       refused(FC_CLIP_MOVE, 3, 0, 2, 5, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
    notes(1, 0, 2);
    ok("move of a note clip onto an audio track is refused, nothing changed",
       refused(FC_CLIP_MOVE, 1, 0, 3, 5, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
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
    ok("copy of an audio clip to another track is refused", refused(FC_CLIP_COPY, 3, 0, 2, 5, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
    notes(1, 0, 2);
    ok("copy of a note clip onto an audio track is refused", refused(FC_CLIP_COPY, 1, 0, 3, 5, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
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
    ok("paste of an audio clip onto another track is refused", refused(FC_CLIP_PUT, 2, 5, 0, 0, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
    notes(1, 0, 2);
    C(FC_CLIP_HOLD, 1, 0, 0, 0, 0, 0);
    ok("paste of a note clip onto an audio track is refused", refused(FC_CLIP_PUT, 3, 5, 0, 0, "Audio clips go on audio tracks, note clips on the others", why, sizeof why), why);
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
    ok("Q3: delete of the chosen clip: the nearest clip above is chosen (the starter clip on slot 1); undo gives it back", P.t[1].clip_sel == 0 && !used(1, 3), why);
    done(&o);
    /* .. none above: the nearest below; none at all: its slot, marked as a clip (the owner's answer 3, 499) */
    {
        int k, sel[2], u2;
        for (k = 0; k < 2; k++) {
            fresh();
            notes(1, 3, 3);
            if (k == 0)
                notes(1, 8, 1), notes(1, 12, 1);
            C(FC_LAUNCH, 1, 3, 4, 0, 0, 0);
            C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);            /* (the starter clip on slot 1 out) */
            C(FC_CLIP_OP, 1, 3, 0, 0, 0, 0);
            sel[k] = P.t[1].clip_sel;
        }
        u2 = used(1, 3);
        snprintf(why, sizeof why, "below at 9 and 13: chosen %d; no other clip: chosen %d, used %d, %d notes", sel[0] + 1, sel[1] + 1, u2, nn(1, 3));
        ok("Q3: delete of the chosen clip with none above: the nearest below is chosen; with no other clip its slot stays chosen, an empty clip", sel[0] == 8
           && sel[1] == 3 && u2 && nn(1, 3) == 0, why);
    }
    /* the clip that plays, deleted: its track stops at its launch time, as a move to another track stops it (the owner's answer 4, 499) */
    fresh();
    notes(1, 0, 3), notes(1, 5, 1);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    {
        int q1, pl2;
        C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
        q1 = Q.tr[1].queued;
        play(2.5);
        pl2 = Q.tr[1].clip;
        snprintf(why, sizeof why, "after the delete: waiting %d; at its launch time: playing %d", q1, pl2);
        ok("Q4: delete of the clip that plays: its track stops at its launch time", q1 == -2 && pl2 == -1, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. and a launch waiting on the clip deleted is dropped */
    fresh();
    notes(1, 0, 3), notes(1, 5, 1);
    C(FC_LAUNCH, 1, 5, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.01);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    {
        const int q0 = Q.tr[1].queued;
        C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
        snprintf(why, sizeof why, "waiting %d before, %d after; playing %d", q0, Q.tr[1].queued, Q.tr[1].clip);
        ok("Q4: delete of a clip waiting to start: the wait is dropped, the clip that plays plays on", q0 == 0 && Q.tr[1].queued == -1 && Q.tr[1].clip == 5, why);
    }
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
    /* a timeline item of the slot: it plays one new own clip holding the notes, one undo (the owner's answer 6, 499) */
    fresh();
    notes(1, 0, 3), notes(1, 4, 1);
    C(FC_LAUNCH, 1, 4, 4, 0, 0, 0);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    o = round_trip(FC_CLIP_OP, 1, 0, 0, 0);
    {
        const int it = P.t[1].na ? P.t[1].arr[0].clip : -1;
        snprintf(why, sizeof why, "undo %s; redo %s; depth %d to %d; items %d, the first plays clip %d (%d notes, from %d)", o.undo_ok ? "exact" : "DIFFERS",
                 o.redo_ok ? "exact" : "DIFFERS", o.d0, o.d1, P.t[1].na, it, it >= FD_NC ? nn(1, it) : -1, it >= FD_NC ? P.t[1].clip[it].src : -1);
        ok("Q6: delete of a clip items play: they play one new own clip with its notes, from no session clip (255); three steps, one undo", o.undo_ok && o.redo_ok
           && o.d1 == o.d0 + 3 && it >= FD_NC && nn(1, it) == 3 && P.t[1].clip[it].src == 255 && !used(1, 0), why);
    }
    done(&o);
    /* .. with no own slot free: refused, nothing changed */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    {
        int i;
        for (i = FD_NC; i < FD_NCA; i++)
            P.t[1].clip[i].used = 1;
        ok("Q6: delete of a clip items play, with no own slot free: refused, nothing changed",
           refused(FC_CLIP_OP, 1, 0, 0, 0, "No room on the timeline for its copy: take an own clip out", why, sizeof why), why);
    }
    /* an own clip (16 and up) items play, deleted: its notes emptied, it stays a clip they play; one that no item plays: deleted as it was (the owner's
     * choice b, 17 December 2026, 499) */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    {
        const int own = C(FC_ARR_EDIT, 1, -1, 0, 6, 0, 0);
        int r2;
        o = round_trip(FC_CLIP_OP, 1, own, 0, 0);
        snprintf(why, sizeof why, "own clip %d: used %d, %d notes, the item plays %d; depth %d to %d; undo %s; redo %s", own, own >= FD_NC ? used(1, own) : -1,
                 own >= FD_NC ? nn(1, own) : -1, P.t[1].arr[0].clip, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
        ok("Q6: delete of an own clip items play: its notes emptied, it stays a clip (used) they play; one step", own >= FD_NC && used(1, own) && nn(1, own) == 0
           && P.t[1].arr[0].clip == own && o.d1 == o.d0 + 1 && o.undo_ok && o.redo_ok, why);
        done(&o);
        C(FC_ARR_DEL, 1, -1, 0, 0, 0, 0);               /* (no item plays it now) */
        notes(1, own, 2);
        r2 = C(FC_CLIP_OP, 1, own, 0, 0, 0, 0);
        snprintf(why, sizeof why, "result %d; used %d, %d notes", r2, used(1, own), nn(1, own));
        ok("delete of an own clip no item plays: emptied and no longer a clip, as it was", r2 == 0 && !used(1, own) && nn(1, own) == 0, why);
    }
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
    /* a copied scene is forgotten with its project, as a held clip is (the owner's answer 8, 500) */
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    ok("Q8: a scene copied is forgotten when a project is made: a paste is refused, nothing changed",
       refused(FC_SCENE_OP, -1, -1, 5, 1, "No scene is copied yet", why, sizeof why), why);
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
        ok("Q5: a scene put in above moves an own clip's session clip (src) with its row, as the session clip moved down", own >= FD_NC && src0 == 4 && src1 == 5
           && nn(1, 5) == 3, why);
        UNDO();
        snprintf(why, sizeof why, "after the undo: from %d", own >= FD_NC ? P.t[1].clip[own].src : -1);
        ok("Q5: undo of the scene put in gives the own clip's session clip back", own >= FD_NC && P.t[1].clip[own].src == 4, why);
        REDO();
        C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);             /* the scene put in taken out again: it moves back up */
        src1 = own >= FD_NC ? P.t[1].clip[own].src : -1;
        o = round_trip(FC_SCENE_OP, -1, -1, 4, 3);      /* its own row taken out: none */
        snprintf(why, sizeof why, "a scene taken out above: from %d; its own row taken out: from %d; undo %s; redo %s", src1, own >= FD_NC ? P.t[1].clip[own].src : -1,
                 o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
        ok("Q5: a scene taken out above moves it up; its own row taken out leaves it none (255); undo and redo exact", src1 == 4 && own >= FD_NC
           && P.t[1].clip[own].src == 255 && o.undo_ok && o.redo_ok, why);
        done(&o);
        {
            const int lk = refused(FC_ARR_EDIT, 1, -1, 0, 7, "Its session clip is gone: there is nothing to link it to", why, sizeof why);     /* (the item at sixteenth 0) */
            ok("LINK IT TO ITS CLIP AGAIN on an own clip with no session clip (255) is refused, code 1, nothing changed", lk && R.code == FD_E_REFUSED, why);
        }
        {   /* .. and a session clip of none is saved as 255 and read back as 255 */
            size_t n;
            char *x = st_to_text(&P, &n);
            fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            int ld;
            ld = fd_cmd_apply(&k, x, (int)n, &R);
            snprintf(why, sizeof why, "loaded %d; own clip %d from %d", ld, own, own >= FD_NC ? P.t[1].clip[own].src : -1);
            ok("an own clip's session clip of none (255) is saved and read back as none", ld && own >= FD_NC && P.t[1].clip[own].src == 255, why);
            free(x);
        }
    }
    /* a scene pasted over a row whose slot items play, the copied row's slot empty: the slot stays a clip, empty (F1, 500) */
    fresh();
    notes(1, 1, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 1, 0);
    C(FC_SCENE_OP, -1, -1, 5, 0, 0, 0);                 /* (an empty row copied) */
    o = round_trip(FC_SCENE_OP, -1, -1, 1, 1);
    snprintf(why, sizeof why, "undo %s; redo %s; track 2 slot 2: used %d, %d notes; the item plays %d", o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS",
             used(1, 1), nn(1, 1), P.t[1].na ? P.t[1].arr[0].clip : -1);
    ok("F1: a scene pasted over a slot items play, empty in the copied row: it stays a clip, empty, they play; undo and redo exact", o.undo_ok && o.redo_ok
       && used(1, 1) && nn(1, 1) == 0 && P.t[1].arr[0].clip == 1, why);
    done(&o);
    /* move across tracks: the items of the clip on the track it left play one new own clip holding its notes; an own clip made from it keeps its notes, its
     * session clip none (the owner's answer 6, 498) */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0), C(FC_ARR_PUT, 1, -1, 2, 1, 0, 0), C(FC_ARR_PUT, 1, -1, 4, 1, 0, 0);
    {
        const int was = C(FC_ARR_EDIT, 1, -1, 4 * 16, 6, 0, 0);     /* the third item made its own: an own clip whose session clip is 1 */
        int it0, it1, it2, d1;
        notes(1, 3, 1);
        C(FC_LAUNCH, 1, 3, 4, 0, 0, 0);                 /* (another clip chosen: answer 3 has its own checks) */
        C(FC_NOTE_TOGGLE, 1, was, 7, 70, 0, 0);         /* (its notes its own now: 4) */
        o = round_trip(FC_CLIP_MOVE, 1, 0, 2, 5);
        it0 = P.t[1].arr[0].clip, it1 = P.t[1].arr[1].clip, it2 = P.t[1].arr[2].clip;
        snprintf(why, sizeof why, "result %d; depth %d to %d; undo %s; redo %s; items play %d, %d, %d; the new own clip: %d notes, from %d; the own clip made before: %d notes, "
                 "from %d", o.res, o.d0, o.d1, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS", it0, it1, it2, it0 >= FD_NC ? nn(1, it0) : -1,
                 it0 >= FD_NC ? P.t[1].clip[it0].src : -1, was >= FD_NC ? nn(1, was) : -1, was >= FD_NC ? P.t[1].clip[was].src : -1);
        ok("Q6: move across tracks: the items of the clip play one new own clip with its notes, an own clip made from it keeps its own, both from no session clip "
           "(255); one undo", o.res == 0 && o.undo_ok && o.redo_ok && it0 >= FD_NC && it1 == it0 && it2 == was && nn(1, it0) == 3
           && P.t[1].clip[it0].src == 255 && nn(1, was) == 4 && P.t[1].clip[was].src == 255 && !used(1, 0), why);
        d1 = o.d1;
        done(&o);
        UNDO();
        snprintf(why, sizeof why, "after one undo: items play %d, %d, %d; clip 1 %d notes; depth %d to %d", P.t[1].arr[0].clip, P.t[1].arr[1].clip, P.t[1].arr[2].clip, nn(1, 0),
                 d1, u_depth());
        ok("Q6: one undo of it takes four steps, one group, and gives back the clip, its items and the own clip's session clip", d1 - u_depth() == 4
           && P.t[1].arr[0].clip == 0 && P.t[1].arr[1].clip == 0 && P.t[1].arr[2].clip == was && nn(1, 0) == 3 && P.t[1].clip[was].src == 0, why);
    }
    /* .. and with no own slot free for the copy: refused, nothing changed */
    fresh();
    notes(1, 0, 3);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    {
        int i;
        for (i = FD_NC; i < FD_NCA; i++)                /* (every own slot taken) */
            P.t[1].clip[i].used = 1;
        ok("Q6: move across tracks of a clip items play, with no own slot free: refused, nothing changed",
           refused(FC_CLIP_MOVE, 1, 0, 2, 5, "No room on the timeline for its copy: take an own clip out", why, sizeof why), why);
        ok("Q6: .. while a move within its track is taken", C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0) == 0 && P.t[1].arr[0].clip == 5, "");
    }
}

/* ------------------------------------------------------------------ undo then redo exact (refactor phase 2.5, clip-fuzz's F3 and F4, docs/M0-AUDIT.md 501) */
static void test_exact(void)
{
    char why[400];
    char *a, *b;
    int sel;
    /* F3: a clip REC_CLIP recorded, its recording ended: undo takes it out and gives back the chosen clip before it; redo gives back the clip and the
     * chosen clip as the recording left it */
    fresh();
    C(FC_REC_CLIP, 5, 3, 0, 0, 0, 0);
    w_render(128);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    a = text(), sel = P.t[5].clip_sel;
    UNDO();
    REDO();
    b = text();
    snprintf(why, sizeof why, "chosen %d after the recording, %d after undo and redo; the project %s", sel + 1, P.t[5].clip_sel + 1, same(a, b) ? "as it was" : "DIFFERS");
    ok("F3: undo then redo of a clip REC_CLIP recorded gives the project back exactly, its chosen clip as the recording left it", sel == 3 && P.t[5].clip_sel == 3 && same(a, b), why);
    free(a), free(b);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* F4: a row put in, then its empty slot chosen (a clip now): undo then redo gives the chosen clip and that empty clip back */
    fresh();
    C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);
    C(FC_LAUNCH, 2, 2, 0, 0, 0, 0);
    a = text(), sel = P.t[2].clip_sel;
    UNDO();
    REDO();
    b = text();
    snprintf(why, sizeof why, "chosen %d after the launch, %d after undo and redo (used %d); the project %s", sel + 1, P.t[2].clip_sel + 1, used(2, 2),
             same(a, b) ? "as it was" : "DIFFERS");
    ok("F4: undo then redo of a row put in, its slot chosen since, gives the project back exactly", sel == 2 && P.t[2].clip_sel == 2 && used(2, 2) && same(a, b), why);
    free(a), free(b);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. while a clip chosen after the undo stays chosen through the redo */
    fresh();
    notes(2, 9, 1);
    C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);
    C(FC_LAUNCH, 2, 2, 4, 0, 0, 0);
    UNDO();
    C(FC_LAUNCH, 2, 9, 4, 0, 0, 0);                     /* (the clip with a note: on row 10 again while the row put in is undone) */
    REDO();
    snprintf(why, sizeof why, "chosen %d after the redo", P.t[2].clip_sel + 1);
    ok("F4: a clip chosen after the undo of a row put in stays chosen through its redo, moving with its row", P.t[2].clip_sel == 10 && nn(2, 10) == 1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* H3 (F4's family): a row put in, its empty slot chosen (a clip now), then another clip chosen: undo then redo gives the project back exactly */
    fresh();
    C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);
    C(FC_LAUNCH, 0, 2, 0, 0, 0, 0);
    C(FC_LAUNCH, 0, 1, 0, 0, 0, 0);
    a = text();
    UNDO();
    REDO();
    b = text();
    snprintf(why, sizeof why, "slot 3 used %d, chosen %d after undo and redo; the project %s", used(0, 2), P.t[0].clip_sel + 1, same(a, b) ? "as it was" : "DIFFERS");
    ok("H3: undo then redo of a row put in, its empty slot chosen and then another, gives the project back exactly", same(a, b), why);
    free(a), free(b);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* H1: the clip that plays moved to another track, so its track's stop waits; a REC_CLIP on another slot ended before it began: the player is as it
     * was just before the REC_CLIP, its wait (the stop) included (501) */
    {
        int k, pl[2], qd[2], pl2[2];
        for (k = 0; k < 2; k++) {
            fresh();
            notes(6, 1, 3), notes(6, 5, 1);
            C(FC_LAUNCH, 6, 1, 1, 0, 0, 0);
            C(FC_PLAY, -1, -1, 1, 0, 0, 0);
            w_render(128);
            if (k == 0)
                C(FC_CLIP_MOVE, 6, 1, 7, 2, 0, 0);
            else
                C(FC_CLIP_OP, 6, 1, 0, 0, 0, 0);
            C(FC_REC_CLIP, 6, 4, 0, 0, 0, 0);
            C(FC_RECORD, -1, -1, 0, 0, 0, 0);
            pl[k] = Q.tr[6].clip, qd[k] = Q.tr[6].queued;
            play(2.5);
            pl2[k] = Q.tr[6].clip;
            C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        }
        snprintf(why, sizeof why, "after a move: plays %d, waits %d, at its launch time plays %d; after a delete: %d, %d, %d", pl[0], qd[0], pl2[0], pl[1], qd[1], pl2[1]);
        ok("H1: a REC_CLIP ended before it began leaves the player as before it: the stop a move or a delete set still waits, and the track stops", pl[0] == 1
           && qd[0] == -2 && pl2[0] == -1 && pl[1] == 1 && qd[1] == -2 && pl2[1] == -1, why);
    }
    /* H2: a launch waits on a slot a copy filled; the undo of the copy empties it: the wait is dropped, as a move or a delete drops it (501) */
    fresh();
    notes(5, 1, 2), notes(5, 3, 1);
    C(FC_LAUNCH, 5, 3, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    w_render(128);
    C(FC_CLIP_COPY, 5, 1, 5, 7, 0, 0);                  /* (slot 8 was empty) */
    C(FC_LAUNCH, 5, 7, 0, 0, 0, 0);
    {
        const int q0 = Q.tr[5].queued;
        UNDO();
        snprintf(why, sizeof why, "waiting %d before the undo, %d after; slot 8 used %d; playing %d", q0, Q.tr[5].queued, used(5, 7), Q.tr[5].clip);
        ok("H2: an undo that empties a slot a launch waits on drops the wait, and the track stops at its launch time, as a delete's (answer 15, 517; it played on before)",
           q0 == 7 && !used(5, 7) && Q.tr[5].queued == -2 && Q.tr[5].clip == 3, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. and an undo that empties the chosen slot moves the choice as a delete does (answer 3): nearest above, else below; its redo gives it back
     * (clip-fuzz seed 179, 501) */
    fresh();
    notes(5, 1, 2), notes(5, 4, 1);
    C(FC_CLIP_MOVE, 5, 0, 2, 0, 0, 0);                  /* (the starter clip on slot 1 to another track) */
    C(FC_CLIP_COPY, 5, 1, 5, 0, 0, 0);
    C(FC_LAUNCH, 5, 0, 1, 0, 0, 0);
    a = text();
    {
        int s1, u1;
        UNDO();
        s1 = P.t[5].clip_sel, u1 = used(5, 0);
        REDO();
        b = text();
        snprintf(why, sizeof why, "after the undo: chosen %d, slot 1 used %d; after the redo: chosen %d, the project %s", s1 + 1, u1, P.t[5].clip_sel + 1,
                 same(a, b) ? "as it was" : "DIFFERS");
        ok("H2: an undo that empties the chosen slot chooses the nearest clip below (none above); its redo gives the choice back", s1 == 1 && !u1
           && P.t[5].clip_sel == 0 && same(a, b), why);
        free(a), free(b);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* .. but a slot that was chosen before the command undone stays chosen, an empty clip (answer B: the choice as the command found it; the Move's
     * recording undone, tests/sampling.txt, is this case). (Its slot unused while chosen, as the Move's recording leaves it, set by hand) */
    fresh();
    notes(5, 1, 2), notes(5, 4, 1);
    P.t[5].clip_sel = 7;
    C(FC_CLIP_COPY, 5, 1, 5, 7, 0, 0);
    {
        int s1, u1, n1;
        UNDO();
        s1 = P.t[5].clip_sel, u1 = used(5, 7), n1 = nn(5, 7);
        snprintf(why, sizeof why, "after the undo: chosen %d, used %d, %d notes", s1 + 1, u1, n1);
        ok("H2: an undo that empties a slot that was chosen before the command keeps it chosen, an empty clip", s1 == 7 && u1 && n1 == 0, why);
    }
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

/* ------------------------------------------------------------------ the journal's limit: FD_NUNDO steps, a joined move at its edge */
static void test_limit(void)
{
    char why[400];
    int i, d, undos, at5, at0, n2;
    char *start, *end, *back, *again;
    /* a note and eleven single steps, then a move (two joined): the two oldest steps leave; the move stays whole */
    fresh();
    notes(1, 0, 1);
    start = text();
    for (i = 0; i < FD_NUNDO - 1; i++)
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
    ok("as many steps as the journal holds and a move (two joined): as many kept, the two oldest steps gone; the move undone whole", d == FD_NUNDO && undos == FD_NUNDO - 1 && at0 && !at5 && n2 == 1
       && same(again, end) && !same(back, start), why);
    free(start), free(end), free(back), free(again);
    /* a move first, then eleven steps: the move is the oldest and leaves whole, both its steps */
    fresh();
    notes(1, 0, 1);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    for (i = 0; i < FD_NUNDO - 1; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    d = u_depth();
    for (undos = 0; UNDO() == 1; undos++)
        ;
    snprintf(why, sizeof why, "depth %d; %d undos; then clip 1 used %d, clip 6 used %d, track 3 %d notes", d, undos, used(1, 0), used(1, 5), nn(2, 0));
    ok("a move and then one step less than the journal holds: the move leaves the journal whole, never half of it", d == FD_NUNDO - 1 && undos == FD_NUNDO - 1 && !used(1, 0) && used(1, 5) && nn(2, 0) == 0, why);
    /* one step, a move, then ten: the twelfth push takes the first step; the next takes the move whole */
    fresh();
    notes(1, 0, 1);
    C(FC_NOTE_TOGGLE, 3, 0, 0, 60, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    for (i = 0; i < FD_NUNDO - 2; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    d = u_depth();
    C(FC_NOTE_TOGGLE, 2, 0, FD_NUNDO - 2, 60, 0, 0);
    snprintf(why, sizeof why, "depth after ten more %d; after one more %d", d, u_depth());
    ok("at the edge a move's two steps leave together: full, then one less", d == FD_NUNDO && u_depth() == FD_NUNDO - 1, why);
    /* a move within a track that carries a timeline item: three joined steps, at the edge */
    fresh();
    notes(1, 0, 1);
    C(FC_ARR_PUT, 1, -1, 0, 1, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 1, 5, 0, 0);
    d = u_depth();
    for (i = 0; i < FD_NUNDO - 3; i++)
        C(FC_NOTE_TOGGLE, 2, 0, i, 60, 0, 0);
    {
        const int d9 = u_depth();
        C(FC_NOTE_TOGGLE, 2, 0, FD_NUNDO - 3, 60, 0, 0);
        snprintf(why, sizeof why, "the move with its item %d steps (after the item's own); after nine more %d; after one more %d", d, d9, u_depth());
        ok("a move with a timeline item is three joined steps, and they leave together", d9 == FD_NUNDO && u_depth() == FD_NUNDO - 2, why);
    }
}

/* ------------------------------------------------------------------ a move within its track, as it was (refactor phase 2.2, docs/M0-AUDIT.md 498)
 * "Within a track, the move does exactly what it does today": five moves within a track (onto an empty slot; with items and an own clip made from it;
 * chosen and playing, onto a full slot; with a launch waiting; a strip's, playing), each after it, after its undo, after its redo and after a second
 * of play: the project's text, every player's clip and wait, the strips' chosen clips and the journal's depth, hashed. WANT is what the engine gave
 * before CLIP_MOVE left apply() (5f2decf, 2.1). A change of the file's text for another reason changes them too: then they are taken again from an
 * engine before cmd_clip.c, never from this one */
static uint32_t wt_fnv(const char *s, uint32_t h)
{
    for (; s && *s; s++)
        h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}
static void wt_cmd(int op, int t, int c, int a, int b)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, 0, 0 };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
}
static void wt_cmdd(int op, int t, int c, int a, int b, int d)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, 0 };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
}
static uint32_t wt_state(uint32_t h)                    /* the project's text, the players and the depth of the journal */
{
    size_t n;
    char *x = st_to_text(&P, &n), extra[200], *fm;
    int i;
    if ((fm = strstr(x, "\"feverdream\":6")))           /* (the text as format 4 wrote it, whose pins these are: format 5 adds the strips' timelines, 515) */
        fm[13] = '4';
    {   /* .. and a track with no lanes as format 4 wrote it (format 5's lanes, 516: none here) */
        static const char NEW[] = "\"alanes\":[],\"alfold\":0,\"apts\":[],", OLD[] = "\"aview\":[0,0,18,18,18,18,18],";
        char *at;
        while ((at = strstr(x, NEW)))
            memmove(at + sizeof OLD - 1, at + sizeof NEW - 1, strlen(at + sizeof NEW - 1) + 1), memcpy(at, OLD, sizeof OLD - 1);
        {   /* (which follow their arrangement, and where knob moves go: format 5's, 517, 518) */
            static const char *const KEY[2] = { ",\"afol\":", ",\"rlanes\":" };
            int ki;
            for (ki = 0; ki < 2; ki++)
                if ((at = strstr(x, KEY[ki]))) {
                    char *nx = strchr(at + 1, ',');
                    if (!nx)
                        nx = at + strlen(at);
                    memmove(at, nx, strlen(nx) + 1);
                }
        }
    }
    {   /* .. and return B's REVERB as version 1 wrote it, without the rooms' values (780) */
        static const char NEW[] = "\"type\":41,\"ver\":2,", MORE[] = ",\"7\":0.0000,\"8\":0.0000,\"9\":0.0000,\"10\":0.0000,\"11\":0.0000,\"12\":0.0000,\"13\":0.0000,\"14\":0.0000}";
        char *at = strstr(x, NEW), *m = at ? strstr(at, MORE) : 0;
        if (m)
            at[sizeof NEW - 3] = '1', memmove(m, m + sizeof MORE - 2, strlen(m + sizeof MORE - 2) + 1);
    }
    h = wt_fnv(x, h);
    free(x);
    for (i = 0; i < FD_NT; i++) {
        snprintf(extra, sizeof extra, "%d:%d:%d;", i, Q.tr[i].clip, Q.tr[i].queued);
        h = wt_fnv(extra, h);
    }
    for (i = 0; i < 3; i++) {
        snprintf(extra, sizeof extra, "s%d:%d:%d:%d;", i, Q.sx[i].clip, Q.sx[i].queued, P.ssel[i]);
        h = wt_fnv(extra, h);
    }
    snprintf(extra, sizeof extra, "d%d", u_depth());
    return wt_fnv(extra, h);
}
static void wt_play(double seconds)
{
    long i;
    for (i = 0; i < (long)(seconds * FD_SR / 128); i++)
        w_render(128);
}
/* five within-track moves, each: after it, after undo, after redo, and after a second of play (the player following) */
static void within_trace(uint32_t out[5][4])
{
    int s, j;
    for (s = 0; s < 5; s++) {
        w_init();
        wt_cmd(FC_PROJECT_NEW, -1, -1, 0, 0);
        wt_cmd(FC_ARR_MODE, -1, -1, 0, 0);              /* (every track on its session, as before 517: these pins are of then) */
        {                                               /* (and return B's REVERB with the values a new project had then: the rooms' are others, 780) */
            static const float V[5] = { 0.5f, 0.6f, 0.5f, 0.1f, 1 };
            memset(P.retp[1], 0, sizeof P.retp[1]), memcpy(P.retp[1], V, sizeof V);
        }
        for (j = 0; j < 3; j++)
            wt_cmd(FC_NOTE_TOGGLE, 1, 2, j, 60 + j);
        wt_cmd(FC_NOTE_TOGGLE, 1, 7, 0, 50);
        if (s >= 1) {                                   /* its items, and an own clip made from it */
            wt_cmdd(FC_ARR_PUT, 1, -1, 0, 1, 2), wt_cmdd(FC_ARR_PUT, 1, -1, 2, 1, 2), wt_cmdd(FC_ARR_PUT, 1, -1, 4, 1, 7);
            wt_cmd(FC_ARR_EDIT, 1, -1, 2 * 16, 6);
        }
        if (s >= 2) {                                   /* chosen and playing, a launch waiting on another */
            wt_cmd(FC_LAUNCH, 1, 2, 1, 0), wt_cmd(FC_PLAY, -1, -1, 1, 0);
            wt_play(0.3);
            if (s == 3)
                wt_cmd(FC_LAUNCH, 1, 7, 0, 0);
        }
        if (s == 4) {                                   /* a strip's clip within its strip, playing */
            wt_cmd(FC_CLIP_OP, FD_NT, 3, 1, 0);        /* (doubled: a clip of the strip) */
            wt_cmdd(FC_SCLIP, -1, -1, 0, 2, 3);         /* chosen */
            wt_cmdd(FC_SCLIP, -1, -1, 0, 0, 3);         /* launched */
            wt_play(0.2);
            wt_cmd(FC_CLIP_MOVE, FD_NT, 3, FD_NT, 9);
        } else
            wt_cmd(FC_CLIP_MOVE, 1, 2, 1, s == 2 ? 7 : 11);     /* (onto a full slot in the third) */
        out[s][0] = wt_state(2166136261u);
        wt_cmd(FC_UNDO, -1, -1, 0, 0);
        out[s][1] = wt_state(2166136261u);
        wt_cmd(FC_UNDO, -1, -1, 1, 0);
        out[s][2] = wt_state(2166136261u);
        wt_play(1.0);
        out[s][3] = wt_state(2166136261u);
        wt_cmd(FC_PLAY, -1, -1, 0, 0);
    }
}
static void test_within(void)
{
    static const uint32_t WANT[5][4] = {
        { 0x44dd78a1u, 0x3ffab233u, 0x44dd78a1u, 0x44dd78a1u },
        { 0x5f299dc3u, 0xd9e56a9bu, 0x5f299dc3u, 0x5f299dc3u },
        { 0x89446276u, 0xb2d45449u, 0x89446276u, 0x89446276u },
        { 0x87db1227u, 0x08f35d73u, 0x87db1227u, 0x87db1227u },
        { 0xfee8aeccu, 0xad6cd379u, 0xfee8aeccu, 0xfee8aeccu },
    };
    uint32_t got[5][4];
    char why[400];
    int s, same = 1, at = 0;
    within_trace(got);
    for (s = 0; s < 5; s++) {
        same &= !memcmp(got[s], WANT[s], sizeof got[s]);
        at += snprintf(why + at, sizeof why - (size_t)at, "%s%08x %08x %08x %08x", s ? "; " : "", got[s][0], got[s][1], got[s][2], got[s][3]);
    }
    ok("a move within its track does what it did before cmd_clip.c: the project, the players and the journal after it, its undo, its redo and play", same, why);
}

/* ------------------------------------------------------------------ the strips' timelines (docs/ARRANGER-STRIPS-SPEC.md 2, docs/M0-AUDIT.md 515) */
static int CX(int op, int t, int c, int pad, int a, int b, int d, float v)     /* (with pad: ARR_LAY's track the clip is of) */
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, (int16_t)pad, a, b, d, v };
    return fd_cmd_apply(&k, 0, 0, &R) ? R.result : -1000;
}
/* a command with a blob, done, undone and done again: each exact; a refusal changes nothing. 1 done and exact, 0 refused and nothing changed, -1 wrong */
static int group_round(int op, int t, int c, int a, int b, int d, const uint8_t *blob, int n)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, 0 };
    char *before = text(), *after, *u, *rd;
    const int d0 = u_depth(), done = fd_cmd_apply(&k, blob, n, &R);
    int res;
    after = text();
    if (!done)
        return res = same(before, after) && u_depth() == d0 ? 0 : -1, free(before), free(after), res;
    UNDO();
    u = text();
    REDO();
    rd = text();
    res = same(before, u) && same(after, rd) ? 1 : -1;
    free(before), free(after), free(u), free(rd);
    return res;
}
static int put5(uint8_t *b, int n, int t, int at) { b += n * 5, b[0] = (uint8_t)t, b[1] = (uint8_t)at, b[2] = (uint8_t)(at >> 8), b[3] = (uint8_t)(at >> 16), b[4] = 0; return n + 1; }
static int tl_sound(void)                               /* no two items over one sixteenth; an own clip in use when an item plays it, and only then */
{
    int t, i, j, c;
    for (t = 0; t < FD_NT + 3; t++) {
        const fd_tline *tl = m_tl(&P, t);
        for (i = 0; i < tl->na; i++)
            for (j = 0; j < i; j++)
                if (tl->arr[i].at < tl->arr[j].at + tl->arr[j].len && tl->arr[j].at < tl->arr[i].at + tl->arr[i].len)
                    return 0;
        for (c = FD_NC; c < FD_NCA; c++)
            if ((m_tclips(&P, t)[c].used != 0) != (m_own_refs(tl, c) > 0))
                return 0;
    }
    return 1;
}
static uint32_t g_gr = 12345;
static int rnd(int n) { g_gr = g_gr * 1664525u + 1013904223u; return (int)((g_gr >> 8) % (uint32_t)n); }
static int slock(int s, int c, int step, int param, float v)    /* a lock on strip s's MIX, on that step of its clip c */
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)(FD_NT + s), (int16_t)c, -1, -1, param, step, (int32_t)SX_MIX_INST(s), v };
    return fd_cmd_apply(&k, 0, 0, &R);
}
static fd_tline *stl(int s) { return &P.stl[s]; }
/* a command on a strip, then undo, then redo: exact, and one step (or group) */
static int strip_round(int op, int t, int c, int pad, int a, int b, int d, float v, char *why, size_t nwhy)
{
    char *before = text(), *after, *u, *rd;
    const int d0 = u_depth(), res = CX(op, t, c, pad, a, b, d, v);
    int pass;
    after = text();
    UNDO();
    u = text();
    REDO();
    rd = text();
    pass = res != -1000 && !same(before, after) && same(u, before) && same(rd, after) && (u_depth() > d0 || u_depth() == 12);     /* (12: the journal full)*/
    snprintf(why, nwhy, "result %d (%s); undo %s; redo %s; depth %d to %d", res, res == -1000 ? R.err : "", same(u, before) ? "exact" : "DIFFERS", same(rd, after) ? "exact" : "DIFFERS", d0, u_depth());
    free(before), free(after), free(u), free(rd);
    return pass;
}
static void test_strips(void)
{
    char why[400];
    int ok1 = 1, i, a, b;
    static const char *const OPN[8] = { "move", "length", "left edge", "split", "copy after", "delete", "made its own", "linked again" };
    /* every ARR_* command on each strip, a step of undo each, exact */
    for (i = 0; i < 3; i++) {
        fresh();
        slock(i, 0, 0, 0, 0.3f), slock(i, 0, 4, 0, 0.6f);
        ok1 = strip_round(FC_ARR_LAY, FD_NT + i, -1, -1, 0, 32, 0, 0, why, sizeof why);
        ok(i == 0 ? "a return's timeline: ARR_LAY lays its session clip, one step of undo, exact" : i == 1 ? "return B's timeline: ARR_LAY, one step, exact" : "the master's timeline: ARR_LAY, one step, exact",
           ok1 && stl(i)->na == 1 && stl(i)->arr[0].clip == 0, why);
    }
    fresh();
    slock(0, 0, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT, -1, -1, 0, 32, 0, 0);
    for (b = 0; b < 8; b++) {
        int d = b == 0 ? 64 : b == 1 ? 16 : b == 2 ? 8 : b == 3 ? 16 : 0;
        if (b == 7)                                     /* (an own item to link: the one made its own) */
            CX(FC_ARR_EDIT, FD_NT, -1, -1, 0, 6, 0, 0);
        a = strip_round(FC_ARR_EDIT, FD_NT, -1, -1, b == 0 || b == 7 ? 0 : 0, b, d, 0, why, sizeof why);
        {
            char nm[120];
            snprintf(nm, sizeof nm, "ARR_EDIT %d (%s) on a return's item: a step of undo, exact", b, OPN[b]);
            ok(nm, a, why);
        }
        UNDO();
        if (b == 7)
            UNDO();
    }
    slock(2, 0, 0, 0, 0.5f);
    ok("ARR_PUT, ARR_MOVE and ARR_DEL on a strip: each a step, exact", strip_round(FC_ARR_PUT, FD_NT + 2, -1, -1, 4, 2, 0, 0, why, sizeof why)
       && strip_round(FC_ARR_MOVE, FD_NT + 2, -1, -1, 4, 6, 1, 0, why, sizeof why) && strip_round(FC_ARR_DEL, FD_NT + 2, -1, -1, 6, 0, 0, 0, why, sizeof why), why);
    /* lanes: a return's level, pan and mute; the master's level */
    fresh();
    a = strip_round(FC_ARR_LANE, FD_NT + 1, -1, -1, 0, 1, 32, 0.25f, why, sizeof why);
    ok("a return's pan lane: a point, a step of undo, exact", a && stl(1)->napt == 1 && stl(1)->al[stl(1)->apt[0].lane].param == 1 && !stl(1)->al[stl(1)->apt[0].lane].inst, why);
    ok("a return has no send lanes: refused, nothing changed", refused(FC_ARR_LANE, FD_NT, -1, 0, 2, "A return's lanes on the timeline are its level, its pan and its mute", why, sizeof why), why);
    ok("the master's lane is its level alone: its pan refused, nothing changed", refused(FC_ARR_LANE, FD_NT + 2, -1, 0, 1, "The master's lane on the timeline is its level", why, sizeof why), why);
    ok("a strip's lanes shown, folded and their heights (ARR_VIEW): kept, no step of undo", CX(FC_ARR_VIEW, FD_NT + 2, -1, -1, 1, 0, 1, 0) != -1000 && stl(2)->nal == 1 && stl(2)->al[0].show
       && CX(FC_ARR_VIEW, FD_NT + 2, -1, -1, 2, 0, 50, 0) != -1000 && stl(2)->al[0].h == 50 && u_depth() == 1, "");
    {   /* a row's own height (ARR_VIEW 3, 550): tracks and strips, its ends, small again; no step of undo, and an undo of the timeline leaves it; saved and read */
        static fd_project back;
        size_t n = 0;
        char *tx, *t0;
        int a1, a2, a3, a4;
        fresh();
        tx = st_to_text(&P, &n);
        a1 = tx && !strstr(tx, "\"ah\"") && !P.t[3].ah && !stl(1)->ah;
        t0 = tx;
        a2 = CX(FC_ARR_VIEW, 3, -1, -1, 3, 0, 200, 0) == 200 && CX(FC_ARR_VIEW, FD_NT + 1, -1, -1, 3, 0, 5, 0) == FD_ARH_MIN
             && CX(FC_ARR_VIEW, FD_NT + 2, -1, -1, 3, 0, 9999, 0) == FD_ALH_MAX && P.t[3].ah == 200 && stl(1)->ah == FD_ARH_MIN && stl(2)->ah == FD_ALH_MAX && u_depth() == 0;
        tx = st_to_text(&P, &n);
        memset(&back, 0, sizeof back);
        a3 = tx && st_from_text(&back, tx, n) && back.t[3].ah == 200 && back.stl[1].ah == FD_ARH_MIN && back.stl[2].ah == FD_ALH_MAX && !back.t[2].ah && !back.stl[0].ah;
        free(tx);
        CX(FC_ARR_PUT, 3, -1, -1, 4, 1, 0, 0), CX(FC_ARR_VIEW, 3, -1, -1, 3, 0, 90, 0), CX(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        a4 = P.t[3].ah == 90 && !P.t[3].na;
        CX(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
        a4 &= P.t[3].ah == 90 && P.t[3].na == 1;
        CX(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        CX(FC_ARR_VIEW, 3, -1, -1, 3, 0, 0, 0), CX(FC_ARR_VIEW, FD_NT + 1, -1, -1, 3, 0, 0, 0), CX(FC_ARR_VIEW, FD_NT + 2, -1, -1, 3, 0, -4, 0);
        tx = st_to_text(&P, &n);
        snprintf(why, sizeof why, "small %d, set %d, saved and read %d, kept by an undo and a redo %d, small again %d", a1, a2, a3, a4, tx && t0 && !strstr(tx, "\"ah\"") && !strcmp(tx, t0));
        ok("a row's own height, a track's and a strip's (ARR_VIEW 3): kept, no step of undo, written only while not small", a1 && a2 && a3 && a4 && tx && t0 && !strcmp(tx, t0), why);
        free(tx), free(t0);
    }
    /* never between a track and a strip */
    fresh();
    notes(1, 0, 2);
    slock(0, 0, 0, 0, 0.3f);
    {
        char *before = text();
        const int d0 = u_depth(), r1 = CX(FC_ARR_LAY, FD_NT, -1, 1, 0, 16, 0, 0), r2 = CX(FC_ARR_LAY, 1, -1, FD_NT, 0, 16, 0, 0);
        char *after = text();
        snprintf(why, sizeof why, "a track's clip onto a return %d, a return's onto a track %d (\"%s\"); unchanged %d, depth %d to %d", r1, r2, R.err, same(before, after), d0, u_depth());
        ok("an item never goes between a track and a strip: refused with the clips' words, nothing changed", r1 == -1000 && r2 == -1000 && !strcmp(R.err, "Clips paste between tracks, or between returns and master")
           && same(before, after) && u_depth() == d0, why);
        free(before), free(after);
    }
    /* between strips: a clip of the strip's own, its locks carried (the design session's answer 1) */
    a = strip_round(FC_ARR_LAY, FD_NT + 1, -1, FD_NT, 0, 16, 0, 0, why, sizeof why);
    b = stl(1)->na == 1 ? stl(1)->arr[0].clip : -1;
    snprintf(why + strlen(why), sizeof why - strlen(why), "; item plays %d, locks %d, on return B's MIX %d, made from %d", b, b >= 0 ? P.sclip[1][b].nl : -1, b >= 0 && P.sclip[1][b].nl ? P.sclip[1][b].l[0].inst == SX_MIX_INST(1) : 0, b >= 0 ? P.sclip[1][b].src : -1);
    ok("return A's clip laid on return B's timeline: a clip of return B's own, its locks carried onto return B's MIX, made from none of its own (255)", a && b >= FD_NC && P.sclip[1][b].nl == 1 && P.sclip[1][b].l[0].inst == SX_MIX_INST(1) && P.sclip[1][b].src == 255, why);
    ok("answer 6: LINK IT TO ITS CLIP AGAIN on that item is refused, nothing changed", refused(FC_ARR_EDIT, FD_NT + 1, -1, 0, 7, "Its session clip is gone: there is nothing to link it to", why, sizeof why), why);
    ok("answer 5: ARR_LAY of an empty session slot is refused, nothing changed (a strip's)", refused(FC_ARR_LAY, FD_NT + 2, -1, 0, 16, "No such clip, or no length", why, sizeof why), why);
    {
        char *before = text(), *after;
        const int d0 = u_depth(), res = C(FC_ARR_PUT, 1, -1, 0, 1, 9, 0);
        after = text();
        snprintf(why, sizeof why, "track 2's clip 10 used %d; result %d, words \"%s\", project %s, depth %d to %d", used(1, 9), res, R.err, same(before, after) ? "unchanged" : "CHANGED", d0, u_depth());
        ok("answer 5: ARR_PUT of an empty session slot is refused, nothing changed (a track's)", !used(1, 9) && res == -1000 && !strcmp(R.err, "No such clip, or no length") && same(before, after) && u_depth() == d0, why);
        free(before), free(after);
    }
    /* ARR_EDIT 8: an item moved to another track or strip, one step of undo (the design session's answer 3) */
    fresh();
    notes(1, 2, 3), notes(4, 0, 1);
    slock(0, 0, 0, 0, 0.3f);
    CX(FC_ARR_LAY, 1, -1, -1, 16, 32, 2, 0), CX(FC_ARR_LAY, FD_NT, -1, -1, 0, 16, 0, 0);
    a = strip_round(FC_ARR_EDIT, 1, -1, 3, 20, 8, 64, 0, why, sizeof why);
    b = P.t[3].na == 1 ? P.t[3].arr[0].clip : -1;
    snprintf(why + strlen(why), sizeof why - strlen(why), "; track 2's items %d; track 4's %d at %d, clip %d with %d notes", P.t[1].na, P.t[3].na, P.t[3].na ? (int)P.t[3].arr[0].at : -1, b, b >= 0 ? P.t[3].clip[b].nn : -1);
    ok("ARR_EDIT 8: an item moved to another track is laid there as PASTE HERE lays it and taken off its own, one step of undo, exact", a && !P.t[1].na && b >= FD_NC && P.t[3].arr[0].at == 64 && P.t[3].clip[b].nn == 3, why);
    a = strip_round(FC_ARR_EDIT, FD_NT, -1, FD_NT + 2, 0, 8, 32, 0, why, sizeof why);
    b = stl(2)->na == 1 ? stl(2)->arr[0].clip : -1;
    ok("ARR_EDIT 8: a return's item moved to the master: a clip of the master's own, its lock carried, one step, exact", a && !stl(0)->na && b >= FD_NC && P.sclip[2][b].nl == 1 && P.sclip[2][b].l[0].inst == SX_MIX_INST(2), why);
    {
        char *before = text();
        const int d0 = u_depth(), r1 = CX(FC_ARR_EDIT, FD_NT + 2, -1, 1, 32, 8, 0, 0);
        char *after = text();
        snprintf(why, sizeof why, "result %d \"%s\"; unchanged %d, depth %d to %d", r1, R.err, same(before, after), d0, u_depth());
        ok("ARR_EDIT 8 from a strip onto a track: refused with the clips' words, nothing changed", r1 == -1000 && !strcmp(R.err, "Clips paste between tracks, or between returns and master") && same(before, after) && u_depth() == d0, why);
        free(before), free(after);
    }
    {   /* several items at once (ARR_GROUP, docs/M0-AUDIT.md 584) */
        static uint8_t bl[5 * 11 * FD_NARR];
        int n, x, y, z, bad = 0, did = 0, no = 0, sound = 1;
        fresh();
        notes(1, 2, 3), notes(2, 0, 2);
        CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 2, 0), CX(FC_ARR_LAY, 1, -1, -1, 32, 16, 2, 0), CX(FC_ARR_LAY, 2, -1, -1, 16, 16, 0, 0), CX(FC_ARR_LAY, 2, -1, -1, 64, 16, 0, 0);
        n = put5(bl, 0, 1, 0), n = put5(bl, n, 1, 32), n = put5(bl, n, 2, 20);
        x = group_round(FC_ARR_GROUP, -1, -1, 0, 16, 0, bl, n * 5);
        snprintf(why, sizeof why, "%d; track 2 at %u and %u, track 3 %d items", x, P.t[1].arr[0].at, P.t[1].arr[1].at, P.t[2].na);
        ok("ARR_GROUP: three items of two tracks a bar later, over each other's places, none lost; one step of undo, exact", x == 1 && P.t[1].na == 2 && m_arr_at(m_tl(&P, 1), 16) >= 0 && m_arr_at(m_tl(&P, 1), 48) >= 0 && m_arr_at(m_tl(&P, 1), 0) < 0
               && P.t[2].na == 2 && m_arr_at(m_tl(&P, 2), 32) >= 0 && P.t[1].arr[0].clip == 2, why);
        n = put5(bl, 0, 1, 16), n = put5(bl, n, 2, 32);
        x = group_round(FC_ARR_GROUP, -1, -1, 0, 48, 1, bl, n * 5);
        y = m_arr_at(m_tl(&P, 2), 64), z = m_arr_at(m_tl(&P, 3), 80);
        snprintf(why, sizeof why, "%d; track 3's at 64 plays clip %d, track 4's at 80 clip %d", x, y >= 0 ? P.t[2].arr[y].clip : -1, z >= 0 ? P.t[3].arr[z].clip : -1);
        ok(".. a track down: each a clip of its new track's own, what it is laid over gives way", x == 1 && y >= 0 && z >= 0 && P.t[2].arr[y].clip >= FD_NC && P.t[2].clip[P.t[2].arr[y].clip].nn == 3 && P.t[3].clip[P.t[3].arr[z].clip].nn == 2
               && P.t[2].na == 1 && P.t[1].na == 1 && tl_sound(), why);
        x = P.t[2].arr[0].clip;
        n = put5(bl, 0, 2, 64), n = put5(bl, n, 1, 48);
        y = group_round(FC_ARR_GROUP, -1, -1, 1, 64, 0, bl, n * 5);
        ok(".. copied: an own clip's copy has one of its own, a linked one's plays the same clip", y == 1 && P.t[2].na == 2 && P.t[2].arr[1].clip != x && P.t[2].arr[1].clip >= FD_NC && P.t[1].na == 2 && P.t[1].arr[1].clip == 2 && tl_sound(), "");
        x = group_round(FC_ARR_GROUP, -1, -1, 2, 0, 0, bl, n * 5);
        ok(".. taken out", x == 1 && P.t[2].na == 1 && P.t[1].na == 1 && tl_sound(), "");
        n = put5(bl, 0, 1, 112), n = put5(bl, n, 2, 130);
        ok(".. all or none: one named before bar 1 refuses them all, nothing changed", group_round(FC_ARR_GROUP, -1, -1, 0, -120, 0, bl, n * 5) == 0 && !strcmp(R.err, "An item cannot start before bar 1, or past the timeline's end"), R.err);
        ok(".. and one moved off the tracks", group_round(FC_ARR_GROUP, -1, -1, 0, 0, 6, bl, n * 5) == 0, R.err);
        fresh();                                        /* split at one sixteenth (608): the items it lies inside, an own one's second piece with a clip of its own; the rest left */
        notes(1, 2, 3), notes(2, 0, 2);
        CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 2, 0), CX(FC_ARR_LAY, 1, -1, -1, 32, 16, 2, 0), CX(FC_ARR_LAY, 2, -1, -1, 32, 32, 0, 0), CX(FC_ARR_EDIT, 2, -1, -1, 32, 6, 0, 0);
        n = put5(bl, 0, 1, 0), n = put5(bl, n, 1, 32), n = put5(bl, n, 2, 40);
        x = P.t[2].arr[0].clip;
        z = group_round(FC_ARR_GROUP, -1, -1, 5, 0, 40, bl, n * 5);
        UNDO();                                         /* (once more, as sent: its result, and the one step it is) */
        fd_cmd_apply(&(fd_cmd){ FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 5, 0, 40, 0 }, bl, n * 5, &R);
        snprintf(why, sizeof why, "%d (%s), result %d; track 2 %d items, track 3 %d items", z, R.err, R.result, P.t[1].na, P.t[2].na);
        ok("ARR_GROUP 5: two items split at once, one it is not inside left; one step of undo brings all back, redo exact", z == 1 && R.result == 2 && P.t[1].na == 3 && P.t[2].na == 2
               && m_arr_at(m_tl(&P, 1), 0) >= 0 && P.t[1].arr[m_arr_at(m_tl(&P, 1), 0)].len == 16 && P.t[1].arr[m_arr_at(m_tl(&P, 1), 32)].len == 8 && P.t[1].arr[m_arr_at(m_tl(&P, 1), 40)].len == 8
               && P.t[1].arr[m_arr_at(m_tl(&P, 1), 40)].clip == 2 && P.t[2].arr[m_arr_at(m_tl(&P, 2), 32)].clip == x && P.t[2].arr[m_arr_at(m_tl(&P, 2), 40)].clip >= FD_NC
               && P.t[2].arr[m_arr_at(m_tl(&P, 2), 40)].clip != x && P.t[2].arr[m_arr_at(m_tl(&P, 2), 40)].off == 8 && tl_sound(), why);
        n = put5(bl, 0, 1, 0), n = put5(bl, n, 1, 32);
        y = u_depth();
        ok(".. on an item's edge, or outside every one: refused, nothing changed, no step of undo", group_round(FC_ARR_GROUP, -1, -1, 5, 0, 32, bl, n * 5) == 0 && u_depth() == y
               && !strcmp(R.err, "The playhead is not inside the chosen items") && group_round(FC_ARR_GROUP, -1, -1, 5, 0, 100, bl, n * 5) == 0, R.err);
        fresh();
        notes(1, 2, 3);                                 /* held, taken out, and pasted: the clips with them, whatever has come of the timeline since */
        CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 2, 0), CX(FC_ARR_LAY, 1, -1, -1, 32, 16, 2, 0), CX(FC_ARR_EDIT, 1, -1, -1, 32, 6, 0, 0);
        n = put5(bl, 0, 1, 0), n = put5(bl, n, 1, 32);
        ok(".. held: no step of undo", group_round(FC_ARR_GROUP, -1, -1, 3, 0, 0, 0, 0) == 0 && (x = u_depth(), fd_cmd_apply(&(fd_cmd){ FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 }, bl, n * 5, &R)) && u_depth() == x && R.result == 2, R.err);
        x = group_round(FC_ARR_GROUP, -1, -1, 2, 0, 0, bl, n * 5);
        CX(FC_ARR_LAY, 1, -1, -1, 256, 16, 2, 0), CX(FC_ARR_EDIT, 1, -1, -1, 256, 6, 0, 0), C(FC_NOTE_DEL, 1, 16, -1, -1, 0, 0);      /* (the cut item's own slot taken by another, emptied) */
        y = group_round(FC_ARR_GROUP, -1, -1, 4, 64, 0, 0, 0);
        z = m_arr_at(m_tl(&P, 1), 96);
        snprintf(why, sizeof why, "%d %d; %d items; the one at 64 plays clip %d, the one at 96 clip %d with %d notes", x, y, P.t[1].na, P.t[1].arr[m_arr_at(m_tl(&P, 1), 64)].clip, z >= 0 ? P.t[1].arr[z].clip : -1, z >= 0 ? P.t[1].clip[P.t[1].arr[z].clip].nn : -1);
        ok(".. cut, then pasted: the linked one plays its session clip, the other a clip of its own with its notes", x == 1 && y == 1 && P.t[1].na == 3 && z >= 0 && P.t[1].arr[m_arr_at(m_tl(&P, 1), 64)].clip == 2
               && P.t[1].arr[z].clip >= FD_NC && P.t[1].clip[P.t[1].arr[z].clip].nn == 3 && tl_sound(), why);
        x = group_round(FC_ARR_GROUP, -1, -1, 4, 0, 2, 0, 0);
        ok(".. pasted two tracks down: both clips of that track's own", x == 1 && P.t[3].na == 2 && P.t[3].arr[0].clip >= FD_NC && P.t[3].arr[1].clip >= FD_NC && P.t[3].clip[P.t[3].arr[0].clip].nn == 3 && tl_sound(), "");
        fresh();
        ok(".. nothing held once a project is made", group_round(FC_ARR_GROUP, -1, -1, 4, 0, 0, 0, 0) == 0 && !strcmp(R.err, "No clips are copied"), R.err);
        for (x = 0; x < 12000; x++) {                   /* by chance, over every row: three runs of four thousand, each from a start of its own (599: one run missed what another compiler's order of arguments found) */
            if (x % 4000 == 0)
                g_gr = 12345u + (uint32_t)(x / 4000) * 5u * 7919u;
            const int h = rnd(11), all = rnd(4);
            if (x % 400 == 0) {
                fresh();
                for (y = 0; y < 4; y++)
                    notes(y + 1, y, 2), slock(y % 3, y, 0, 0, 0.3f);
            }
            if (P.t[h % 8].na < 40)
                CX(FC_ARR_LAY, h, -1, -1, rnd(40) * 8, 8 + rnd(3) * 8, h < 8 ? rnd(4) : rnd(4), 0);
            n = 0;
            for (y = 0; y < 11; y++)
                for (z = 0; z < m_tl(&P, y)->na; z++)
                    if ((all == 0 || rnd(3) == 0) && (y < 8) == (h < 8))
                        n = put5(bl, n, y, (int)m_tl(&P, y)->arr[z].at + rnd(m_tl(&P, y)->arr[z].len));
            if (!n)
                continue;
            if (rnd(5) == 0) {
                const fd_cmd hold = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 };
                fd_cmd_apply(&hold, bl, n * 5, &R);
            }
            z = rnd(4) == 0 ? group_round(FC_ARR_GROUP, -1, -1, 4, rnd(60) * 8, rnd(3) - 1, 0, 0) : group_round(FC_ARR_GROUP, -1, -1, rnd(8) == 0 ? 2 : rnd(2), (rnd(21) - 8) * 8, rnd(3) - 1, bl, n * 5);
            bad += z < 0, did += z == 1, no += z == 0, sound &= tl_sound();
        }
        snprintf(why, sizeof why, "%d done, %d refused, %d wrong; timelines %s", did, no, bad, sound ? "sound" : "BROKEN");
        ok(".. twelve thousand by chance: undo and redo exact, a refusal changes nothing, no two items over one sixteenth, own clips held by their items alone", !bad && sound && did > 3000 && no > 300, why);
    }
    {   /* a deleted item's own clip after another took its slot (docs/M0-AUDIT.md 595): undone far enough, the item plays its own notes again */
        static uint8_t bl[5 * 11 * FD_NARR];
        static char *T[16];
        int trial, i, n, x, bad = 0, steps = 0, redo = 0, over = 0;
        fresh();
        notes(1, 0, 1), notes(1, 1, 3);
        CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 0, 0), CX(FC_ARR_EDIT, 1, -1, -1, 0, 6, 0, 0), CX(FC_ARR_LAY, 1, -1, -1, 64, 16, 1, 0);
        x = P.t[1].tl.arr[m_arr_at(m_tl(&P, 1), 0)].clip;
        CX(FC_ARR_EDIT, 1, -1, -1, 0, 5, 0, 0), CX(FC_ARR_EDIT, 1, -1, -1, 64, 6, 0, 0);
        i = P.t[1].clip[x].nn;                          /* (its slot holds the other's three notes now) */
        UNDO(), UNDO();
        snprintf(why, sizeof why, "clip %d held %d notes when the other had it; given back with %d", x, i, P.t[1].clip[x].nn);
        ok("an item deleted, another made its own in its place, both undone: its own notes are back", i == 3 && P.t[1].clip[x].nn == 1 && m_arr_at(m_tl(&P, 1), 0) >= 0, why);
        REDO(), REDO();
        ok(".. and redone, the other's", P.t[1].clip[x].nn == 3 && m_arr_at(m_tl(&P, 1), 0) < 0, "");
        for (trial = 0; trial < 1200; trial++) {        /* (three starts: the second and third found what the first did not, 599) */
            if (trial % 400 == 0)
                g_gr = trial ? (uint32_t)trial * 10007u : 1u;
            fresh();
            for (i = 0; i < 3; i++)
                notes(1 + i, i, 1 + i), notes(1 + i, 3, 4), slock(i % 3, i, 0, 0, 0.3f);
            u_clear();
            T[0] = text(), n = 1;
            for (i = 0; i < 60 && n < 12 && u_depth() < 10; i++) {
                const int t = rnd(8) == 0 ? FD_NT + rnd(3) : 1 + rnd(3), at = rnd(8) * 8, d0 = u_depth();
                const fd_tline *tl = m_tl(&P, t);
                char *now;
                switch (rnd(7)) {
                case 0: case 1: CX(FC_ARR_LAY, t, -1, -1, at, 8 + 8 * rnd(2), tl->na && rnd(2) ? tl->arr[rnd(tl->na)].clip : rnd(4), 0); break;
                case 2: case 3: CX(FC_ARR_EDIT, t, -1, -1, at, 3 + rnd(5), at + 4, 0); break;
                case 4: CX(FC_ARR_EDIT, t, -1, t < FD_NT ? 1 + rnd(3) : FD_NT + rnd(3), at, 8, rnd(8) * 8, 0); break;
                case 5: {
                    int m = 0, y, z;
                    for (y = 0; y < FD_NT; y++)
                        for (z = 0; z < m_tl(&P, y)->na; z++)
                            if (rnd(2))
                                m = put5(bl, m, y, (int)m_tl(&P, y)->arr[z].at);
                    if (m) {
                        const fd_cmd gk = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, rnd(3), (rnd(5) - 1) * 8, rnd(3) - 1, 0 };
                        fd_cmd_apply(&gk, bl, m * 5, &R);
                    }
                    break;
                }
                default:
                    if (t < FD_NT && tl->na)
                        C(FC_NOTE_PUT, t, tl->arr[rnd(tl->na)].clip, rnd(16), 40 + rnd(40), 100, 24);
                }
                for (x = 0; x < FD_NT + 3; x++)         /* (a slot written over while a step names it) */
                    over += tl_sound() ? 0 : 1000;
                now = text();
                if (u_depth() == d0) {
                    if (n > 1 && !same(now, T[n - 1]) && same(T[n - 1], T[n - 2])) {    /* (the step before kept the clip and then changed nothing: this edit is that step's) */
                        free(T[n - 1]), T[n - 1] = now;
                        continue;
                    }
                    if (!same(now, T[n - 1]))
                        bad += 1000000;                 /* (changed with no step: not this test's to see) */
                    free(now);
                    continue;
                }
                T[n++] = now;
            }
            x = n - 1;                                  /* (how far back the journal goes: it may not reach the start) */
            for (i = n - 2; i >= 0 && u_depth(); i--) {
                char *now;
                UNDO(), now = text(), steps++, x = i;
                bad += !same(now, T[i]);
                free(now);
            }
            for (i = x + 1; i < n && u_redo_depth(); i++) {
                char *now;
                REDO(), now = text(), redo++;
                bad += !same(now, T[i]);
                free(now);
            }
            for (i = 0; i < n; i++)
                free(T[i]);
        }
        snprintf(why, sizeof why, "%d undone, %d redone, %d not as they were; timelines %s", steps, redo, bad, over ? "BROKEN" : "sound");
        ok("twelve hundred random sessions on the timelines, undone to their start and redone: every project on the way exactly as it was", !bad && !over && steps > 1500 && redo == steps, why);
        {                                               /* more clips held than the hold takes: refused, and what was held before stays */
            int m = 0, y, z;
            fresh();
            notes(1, 0, 1);
            CX(FC_ARR_LAY, 1, -1, -1, 0, 8, 0, 0);
            {
                const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 };
                m = put5(bl, 0, 1, 0);
                fd_cmd_apply(&h, bl, m * 5, &R);
                for (y = 2; y < 5; y++)
                    for (notes(y, 0, 1), z = 0; z < 30; z++)
                        CX(FC_ARR_LAY, y, -1, -1, z * 8, 8, 0, 0), CX(FC_ARR_EDIT, y, -1, -1, z * 8, 6, 0, 0);
                for (m = 0, y = 2; y < 5; y++)
                    for (z = 0; z < 30; z++)
                        m = put5(bl, m, y, z * 8);
                x = fd_cmd_apply(&h, bl, m * 5, &R);
            }
            y = CX(FC_ARR_GROUP, -1, -1, -1, 4, 160, 0, 0);
            ok("ninety clips are more than can be held: refused, and the one held before is still what is pasted", !x && y == 1 && m_arr_at(m_tl(&P, 1), 160) >= 0, R.err);
        }
    }
    {   /* several notes at once (NOTE_GROUP, docs/M0-AUDIT.md 585) */
        static uint8_t bl[3 * FD_NN];
        fd_clip *cl = &P.t[1].clip[0];
        int n = 0, x, y, bad = 0, did = 0, no = 0, sound = 1;
        fresh();
        for (x = 0; x < 4; x++)
            C(FC_NOTE_PUT, 1, 0, x, 60 + x, 100, 24);
        C(FC_NOTE_EDIT, 1, 0, 1, 61, 3, 5), C(FC_TRIG_SET, 1, 0, 3, 0, 40, 0);
        bl[0] = 1, bl[1] = 61, bl[2] = 63, bl[3] = 2, bl[4] = 62, bl[5] = 64, bl[6] = 3, bl[7] = 63, bl[8] = 65, n = 3;
        x = group_round(FC_NOTE_GROUP, 1, 0, 0, 24, 0, bl, n * 3);
        for (y = 0, n = 0; y < cl->nn; y++)
            n += (cl->n[y].step == 2 && cl->n[y].pitch == 63) || (cl->n[y].step == 3 && cl->n[y].pitch == 64) || (cl->n[y].step == 4 && cl->n[y].pitch == 65) || (cl->n[y].step == 0 && cl->n[y].pitch == 60);
        ok("NOTE_GROUP: three notes a step later and two semitones up, over each other's steps; one step of undo, exact", x == 1 && n == 4 && cl->nn == 4, "");
        for (y = 0; y < cl->nn; y++)
            if (cl->n[y].step == 2)
                n = cl->n[y].micro + 100 * cl->n[y].len;
        ok(".. the nudge kept, and a step's own values gone with its note", n % 100 == 5 && cl->t[4].chance == 40, "");
        bl[0] = 2, bl[1] = 63, bl[2] = 60, bl[3] = 3, bl[4] = 64, bl[5] = 61;
        ok(".. onto a note that stays: refused, nothing changed", group_round(FC_NOTE_GROUP, 1, 0, 0, -48, 0, bl, 6) == 0 && !strcmp(R.err, "A note of that pitch is on that step already"), R.err);
        ok(".. out of the clip: refused", group_round(FC_NOTE_GROUP, 1, 0, 0, -72, 0, bl, 6) == 0, R.err);
        bl[2] = 63, bl[5] = 64;
        ok(".. copied, then taken out", group_round(FC_NOTE_GROUP, 1, 0, 1, 24 * 16, 0, bl, 6) == 1 && cl->nn == 6 && group_round(FC_NOTE_GROUP, 1, 0, 2, 0, 0, bl, 6) == 1 && cl->nn == 4, "");
        {                                               /* put in whole, as pasted */
            const uint8_t w[18] = { 20, 250, 60, 90, 30, 0, 25, 2, 1, 0, 0, 60, 33, 12, 0, 0, 0, 0 };
            x = group_round(FC_NOTE_GROUP, 1, 0, 3, 0, 0, w, 18);
            for (y = 0, n = 0; y < cl->nn; y++)
                n += (cl->n[y].step == 20 && cl->n[y].micro == -6 && cl->n[y].vel == 90 && cl->n[y].len == 30 && cl->n[y].nch == 25 && cl->n[y].cond == 2 && cl->n[y].nrt == 1) || (cl->n[y].step == 0 && cl->n[y].vel == 33);
            ok(".. put in with every value of theirs, the one there of that pitch gives way", x == 1 && n == 2 && cl->nn == 5, "");
            {                                           /* into a slot that is no clip: it is one now, and kept with the project (595) */
                static fd_project q2;
                const uint8_t w2[9] = { 3, 0, 60, 100, 24, 0, 25, 200, 250 };
                size_t tn = 0;
                char *tx;
                int was = P.t[1].clip[9].used;
                fd_cmd_apply(&(fd_cmd){ FC_NOTE_GROUP, 0, 0, 1, 9, -1, -1, 3, 0, 0, 0 }, w2, 9, &R);
                tx = st_to_text(&P, &tn);
                y = st_from_text(&q2, tx, tn) ? q2.t[1].clip[9].nn : -1;
                free(tx);
                snprintf(why, sizeof why, "a clip before: %d; after: %d; saved and opened: %d note(s), chance %d, condition %d, ratchet %d", was, P.t[1].clip[9].used, y, 100 - q2.t[1].clip[9].n[0].nch, q2.t[1].clip[9].n[0].cond, q2.t[1].clip[9].n[0].nrt);
                ok(".. into an empty slot they are kept with the project, their values within what a note can have", !was && P.t[1].clip[9].used && y == 1 && P.t[1].clip[9].n[0].cond < FD_NCOND && P.t[1].clip[9].n[0].nrt <= 7 && P.t[1].clip[9].n[0].nch <= 99
                       && P.t[1].clip[9].t[3].chance == P.t[1].deftrig.chance, why);
            }
        }
        for (x = 0; x < 4000; x++) {
            if (x % 500 == 0)
                fresh();
            if (cl->nn < 300)
                C(FC_NOTE_PUT, 1, 0, rnd(64), 48 + rnd(24), 100, 24);
            for (y = 0, n = 0; y < cl->nn; y++)
                if (rnd(3) == 0)
                    bl[n * 3] = cl->n[y].step, bl[n * 3 + 1] = cl->n[y].pitch, bl[n * 3 + 2] = cl->n[y].pitch, n++;
            if (!n)
                continue;
            {
                const int up = rnd(5) - 2, was = cl->nn, op = rnd(10) == 0 ? 2 : rnd(6) == 0;
                for (y = 0; y < n; y++)
                    bl[y * 3 + 2] = (uint8_t)(bl[y * 3 + 2] + up);
                y = group_round(FC_NOTE_GROUP, 1, 0, op, rnd(2) ? 24 * (rnd(17) - 4) : rnd(300) - 60, 0, bl, n * 3);
                if (y == 1 && cl->nn != was + (op == 1 ? n : op == 2 ? -n : 0))
                    sound = 0;
            }
            bad += y < 0, did += y == 1, no += y == 0;
            for (y = 0; y < 64 && sound; y++)
                sound = m_step_notes(cl, y, 0) <= FD_CHORD;
        }
        snprintf(why, sizeof why, "%d done, %d refused, %d wrong", did, no, bad);
        ok(".. four thousand by chance: undo and redo exact, none lost, none refused in part, no step over eight", !bad && sound && did > 500 && no > 100, why);
    }
    /* the owner's answer 6 for a strip: its clip moved to another strip, or deleted, while items play it */
    for (i = 0; i < 2; i++) {
        char nm[160];
        fresh();
        slock(0, 3, 0, 0, 0.3f), slock(0, 3, 2, 0, 0.7f);
        CX(FC_ARR_LAY, FD_NT, -1, -1, 0, 16, 3, 0), CX(FC_ARR_LAY, FD_NT, -1, -1, 32, 16, 3, 0);
        CX(FC_ARR_EDIT, FD_NT, -1, -1, 32, 6, 0, 0);    /* (an own clip made from it: its session clip none after) */
        a = i ? strip_round(FC_CLIP_OP, FD_NT, 3, -1, 0, 0, 0, 0, why, sizeof why) : strip_round(FC_CLIP_MOVE, FD_NT, 3, -1, FD_NT + 1, 5, 0, 0, why, sizeof why);
        b = stl(0)->arr[m_arr_at(stl(0), 0)].clip;
        snprintf(why + strlen(why), sizeof why - strlen(why), "; the item plays %d, %d locks, made from %d; the other own clip made from %d", b, P.sclip[0][b].nl, P.sclip[0][b].src,
                 P.sclip[0][stl(0)->arr[m_arr_at(stl(0), 32)].clip].src);
        snprintf(nm, sizeof nm, "answer 6 for a strip: its clip %s while an item plays it: the item plays one own clip holding its locks, made from none (255); undo and redo exact", i ? "deleted" : "moved to the other return");
        ok(nm, a && b >= FD_NC && P.sclip[0][b].nl == 2 && P.sclip[0][b].src == 255 && P.sclip[0][stl(0)->arr[m_arr_at(stl(0), 32)].clip].src == 255, why);
    }
    fresh();
    slock(2, 3, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT + 2, -1, -1, 0, 16, 3, 0);
    a = strip_round(FC_CLIP_MOVE, FD_NT + 2, 3, -1, FD_NT + 2, 9, 0, 0, why, sizeof why);
    ok("the master's clip moved within the master: its item follows it, undo and redo exact", a && stl(2)->arr[0].clip == 9, why);
    /* a scene's row: a strip's item follows its clip */
    fresh();
    slock(1, 3, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT + 1, -1, -1, 0, 16, 3, 0);
    a = strip_round(FC_SCENE_OP, -1, -1, -1, 1, 2, 0, 0, why, sizeof why);
    ok("a row put in above a strip's clip: its item follows it to the row below, undo and redo exact", a && stl(1)->arr[0].clip == 4, why);
    a = strip_round(FC_SCENE_OP, -1, -1, -1, 4, 3, 0, 0, why, sizeof why);
    ok("its row taken out: the strip's item goes with it, and comes back on undo", a && stl(1)->na == 0, why);
    /* playing: the arrangement drives the strips as it drives the tracks */
    fresh();
    slock(0, 2, 0, 0, 0.3f);
    slock(0, 5, 0, 0, 0.9f);
    CX(FC_ARR_LAY, FD_NT, -1, -1, 16, 16, 2, 0);
    CX(FC_ARR_LAY, FD_NT, -1, -1, 48, 16, 5, 4);
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.2);
    a = Q.sx[0].clip;
    C(FC_ARR_SEEK, -1, -1, 20, 0, 1, 0);
    play(0.05);
    b = Q.sx[0].clip;
    C(FC_ARR_SEEK, -1, -1, 50, 0, 1, 0);
    play(0.05);
    snprintf(why, sizeof why, "at the start (no item) %d; in the first item %d; in the second %d (wanted -1, 2, 5)", a, b, Q.sx[0].clip);
    ok("ARR_MODE 1: a return's player plays what its timeline holds at the playhead, and no clip where it holds none", a == -1 && b == 2 && Q.sx[0].clip == 5, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* its lanes play its mixer */
    fresh();
    CX(FC_ARR_LANE, FD_NT + 2, -1, -1, 0, 0, 0, 0.2f);
    CX(FC_ARR_LANE, FD_NT, -1, -1, 0, 4, 0, 1);
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    snprintf(why, sizeof why, "the master's level as it plays %.3f (its knob %.3f)", (double)x_smix_now(2, 0), (double)P.master);
    ok("a strip's lane plays its value as the arrangement plays: the master's level at its point", x_smix_now(2, 0) > 0.19f && x_smix_now(2, 0) < 0.21f, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* recording the session into the arrangement writes the strips */
    fresh();
    slock(1, 4, 0, 0, 0.3f);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);                 /* (every one on its session: ARR_REC writes those, 517) */
    C(FC_LAUNCH, FD_NT + 1, 4, 1, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.6);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.4f);
    play(0.3);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "return B's items %d, the first plays %d from %d; the master's points %d", stl(1)->na, stl(1)->na ? stl(1)->arr[0].clip : -1, stl(1)->na ? (int)stl(1)->arr[0].at : -1, stl(2)->napt);
    ok("ARR_REC writes what a strip plays onto its timeline, and its mixer's moves as lane points", stl(1)->na >= 1 && stl(1)->arr[0].clip == 4 && stl(1)->arr[0].at == 0 && stl(2)->napt >= 1, why);
    /* the file: format 5 round-trips exactly; a format 4 file reads with empty strip timelines */
    fresh();
    slock(0, 0, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT, -1, -1, 0, 32, 0, 0), CX(FC_ARR_EDIT, FD_NT, -1, -1, 16, 3, 16, 0), CX(FC_ARR_EDIT, FD_NT, -1, -1, 16, 6, 0, 0);
    CX(FC_ARR_LANE, FD_NT + 1, -1, -1, 0, 4, 16, 1), CX(FC_ARR_VIEW, FD_NT + 1, -1, -1, 2, 4, 40, 0);
    {
        char *t1 = text(), *t2, *four;
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        t2 = text();
        a = same(t1, t2) && strstr(t1, "\"feverdream\":6") && strstr(t1, "\"stl\":[");
        snprintf(why, sizeof why, "the same text after reading it back %d; own clip 17 of return A used %d", same(t1, t2), P.sclip[0][FD_NC].used);
        ok("format 5: a project with the strips' timelines and own clips is read back exactly", a && P.sclip[0][FD_NC].used, why);
        fresh();
        free(t1);
        t1 = text();
        four = strdup(t1);
        memcpy(strstr(four, "\"feverdream\":6"), "\"feverdream\":4", 14);
        fd_cmd_apply(&ld, (const uint8_t *)four, (int)strlen(four), &rr);
        free(t2);
        t2 = text();
        ok("a format 4 file is read as before: its strips' timelines empty, written back as format 5 and nothing else changed", same(t1, t2) && !stl(0)->na && !stl(1)->napt, "");
        free(t1), free(t2), free(four);
    }
}

/* ------------------------------------------------------------------ lanes of any value (docs/ARRANGER-STRIPS-SPEC.md 5, answer 9, audit 516) */
static int first_lockable(int t, uint32_t inst, int from)      /* the first value of that device a lane can be of, from `from` */
{
    int p;
    for (p = from; p < 128 && !m_lane_param(&P, t, inst, p); p++)
        ;
    return p < 128 ? p : -1;
}
static float held_fx(int t, int slot, int id)          /* what a track's effect holds now by a lock or a lane (-1: nothing) */
{
    const float *v;
    const int m = x_lock_held(t, slot, &v);
    return m >> id & 1 ? v[id] : -1;
}
static void test_lanes(void)
{
    char why[400];
    int a, b, i, p0, fx, lane, n;
    uint32_t ii;
    /* a lane of an effect's value: added, one step of undo, exact; refused for a value that cannot be locked, nothing changed */
    fresh();
    notes(1, 0, 4);
    fx = C(FC_INSERT_ADD, 1, -1, -1, IN_FILTER, 0, 0);
    ii = P.t[1].id_ins[fx];
    p0 = first_lockable(1, ii, 0);
    a = strip_round(FC_ARR_ALANE, 1, -1, -1, 0, p0, (int)ii, 0, why, sizeof why);
    snprintf(why + strlen(why), sizeof why - strlen(why), "; the filter's value %d: lanes %d, the first of it %d, shown %d, jump %d", p0, P.t[1].nal, P.t[1].nal ? P.t[1].al[0].inst == ii : 0, P.t[1].nal ? P.t[1].al[0].show : 0, P.t[1].nal ? P.t[1].al[0].jump : -1);
    ok("ARR_ALANE: a lane of an effect's value, shown, one step of undo, exact", a && p0 >= 0 && P.t[1].nal == 1 && P.t[1].al[0].inst == ii && P.t[1].al[0].param == p0 && P.t[1].al[0].show, why);
    {
        char *before = text();
        const int d0 = u_depth(), r1 = C(FC_ARR_ALANE, 1, -1, 0, p0, (int)ii, 0);
        char *after = text();
        ok("ARR_ALANE of a value that has a lane: its number, nothing kept, nothing else changed", r1 == 0 && same(before, after) && u_depth() == d0, "");
        free(before), free(after);
    }
    ok("a value no step could lock has no lane: refused, nothing changed", refused(FC_ARR_ALANE, 1, -1, 0, 120, "That value has no lane: it cannot be automated", why, sizeof why), why);
    {
        const fd_cmd k = { FC_ARR_ALANE, 0, 0, 1, -1, -1, -1, 0, 0, (int32_t)P.t[2].id_src, 0 };
        char *before = text();
        const int d0 = u_depth(), r1 = fd_cmd_apply(&k, 0, 0, &R);
        char *after = text();
        snprintf(why, sizeof why, "result %d \"%s\"; unchanged %d", r1 ? R.result : -1000, R.err, same(before, after) && u_depth() == d0);
        ok("another track's device has no lane on this one: refused, nothing changed", !r1 && !strcmp(R.err, "That value has no lane: it cannot be automated") && same(before, after) && u_depth() == d0, why);
        free(before), free(after);
    }
    ok("the master's MIX has a lane of its level alone: its pan refused", refused(FC_ARR_ALANE, FD_NT + 2, -1, 0, MX_PAN, "That value has no lane: it cannot be automated", why, sizeof why), why);
    /* 16 lanes a track: the 17th refused, nothing changed */
    for (i = 0; i <= MX_LMUTE; i++)
        C(FC_ARR_ALANE, 1, -1, 0, i, 0, 0);
    for (b = p0 + 1; P.t[1].nal < FD_NAL && (b = first_lockable(1, ii, b)) >= 0; b++)
        C(FC_ARR_ALANE, 1, -1, 0, b, (int)ii, 0);
    for (b = 0; P.t[1].nal < FD_NAL && (b = first_lockable(1, P.t[1].id_src, b)) >= 0; b++)
        C(FC_ARR_ALANE, 1, -1, 0, b, (int)P.t[1].id_src, 0);
    b = first_lockable(1, P.t[1].id_src, 0);
    while (b >= 0 && m_al_find(&P.t[1].tl, P.t[1].id_src, b) >= 0)
        b = first_lockable(1, P.t[1].id_src, b + 1);
    {
        char *before = text();
        const int d0 = u_depth(), r1 = C(FC_ARR_ALANE, 1, -1, 0, b, (int)P.t[1].id_src, 0);
        char *after = text();
        snprintf(why, sizeof why, "lanes %d; the next: %d \"%s\", unchanged %d", P.t[1].nal, r1, R.err, same(before, after) && u_depth() == d0);
        ok("16 lanes a track: the 17th refused, nothing changed", P.t[1].nal == FD_NAL && r1 == -1000 && !strcmp(R.err, "A track has 16 lanes: delete one first") && same(before, after) && u_depth() == d0, why);
        free(before), free(after);
    }
    /* a lane taken out: its points with it, the later lanes' points follow them, one step of undo */
    {
        const fd_cmd k3 = { FC_ARR_LANE, 0, 0, 1, -1, -1, 3, 0, 0, 16, 0.5f }, k5 = { FC_ARR_LANE, 0, 0, 1, -1, -1, 5, 0, 0, 32, 0.25f };
        fd_reply rr;
        fd_cmd_apply(&k3, 0, 0, &rr), fd_cmd_apply(&k5, 0, 0, &rr);
        a = strip_round(FC_ARR_ALANE, 1, -1, 3, 1, 0, 0, 0, why, sizeof why);
        n = 0;
        for (i = 0; i < P.t[1].napt; i++)
            n += P.t[1].apt[i].lane == 4 && P.t[1].apt[i].pos == 32;
        snprintf(why + strlen(why), sizeof why - strlen(why), "; lanes %d, points %d, the sixth lane's point now the fifth's %d", P.t[1].nal, P.t[1].napt, n);
        ok("ARR_ALANE 1: a lane taken out with its points, the later lanes' points follow them down, one step of undo, exact", a && P.t[1].nal == FD_NAL - 1 && P.t[1].napt == 1 && n == 1, why);
    }
    /* 2,048 points a track, its lanes together: the next refused, nothing changed */
    fresh();
    for (i = 0; i < FD_NAPT; i++) {
        const fd_cmd k = { FC_ARR_LANE, i ? FD_CF_CONT : 0, 0, 2, -1, -1, -1, 0, i % 2 ? MX_PAN : MX_LEVEL, i, 0.5f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    {
        char *before = text();
        const int d0 = u_depth(), r1 = C(FC_ARR_LANE, 2, -1, 0, MX_LEVEL, 60000, 0.5f), r2 = C(FC_ARR_LANE, 2, -1, 0, MX_LEVEL, 0, 0.75f);
        snprintf(why, sizeof why, "points %d; one more %d \"%s\"; a point there moved: %d", P.t[2].napt, r1, r1 == -1000 ? "refused" : "", r2);
        ok("2,048 points a track: one more is refused, nothing changed; a point already there still moves", P.t[2].napt == FD_NAPT && r1 == -1000 && r2 == FD_NAPT && d0 >= 1, why);
        free(before);
    }
    /* playing: the lane sets the effect's value as the arrangement plays; a step's lock on it wins; its device gone, it sleeps, and wakes */
    fresh();
    notes(1, 0, 4);
    fx = C(FC_INSERT_ADD, 1, -1, -1, IN_FILTER, 0, 0);
    ii = P.t[1].id_ins[fx];
    p0 = first_lockable(1, ii, 0);
    while (p0 >= 0 && m_lane_param(&P, 1, ii, p0)->kind != K_CONT)
        p0 = first_lockable(1, ii, p0 + 1);
    lane = C(FC_ARR_ALANE, 1, -1, 0, p0, (int)ii, 0);
    {
        const fd_cmd k1 = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)lane, 0, 0, 0, 0.1f }, k2 = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)lane, 0, 0, 64, 0.9f };
        fd_reply rr;
        fd_cmd_apply(&k1, 0, 0, &rr), fd_cmd_apply(&k2, 0, 0, &rr);
    }
    C(FC_ARR_PUT, 1, -1, 0, 8, 0, 0);
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 32, 0, 1, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.02);
    {
        float ap = 0, h;
        q_arr_pos(&ap);
        h = held_fx(1, fx, p0);
        snprintf(why, sizeof why, "at sixteenth %.2f the filter's value %d holds %.3f (the lane's line there %.3f)", (double)ap, p0, (double)h, (double)(0.1f + 0.8f * ap / 64));
        ok("a lane of an effect's value plays as the arrangement plays: in a line from point to point", h > 0 && fabsf(h - (0.1f + 0.8f * ap / 64)) < 0.02f, why);
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    for (i = 0; i < 16; i++)                            /* a lock on every step of the clip the item plays */
        C(FC_NOTE_TOGGLE, 1, 0, i, 60, 0, 0);
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 0, -1, -1, p0, 0, (int32_t)ii, 0.5f };
        fd_reply rr;
        int s2;
        for (s2 = 0; s2 < 16; s2++) {
            fd_cmd k2 = k;
            k2.b = s2;
            fd_cmd_apply(&k2, 0, 0, &rr);
        }
    }
    C(FC_ARR_SEEK, -1, -1, 32, 0, 1, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05);
    snprintf(why, sizeof why, "the filter's value holds %.3f (the step's lock 0.5, the lane about %.2f)", (double)held_fx(1, fx, p0), 0.5);
    ok("a step's lock on the same value wins over the lane on its step", fabsf(held_fx(1, fx, p0) - 0.5f) < 0.001f, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_INSERT_SET, 1, -1, fx, 0, 0, 0);               /* the filter taken out: its lane stays, asleep */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05);
    a = P.t[1].nal == 1 && P.t[1].al[0].inst == ii;
    b = P.t[1].ins[fx] == IN_NONE;
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    UNDO();                                             /* .. and back: the same device, the same id */
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05);
    snprintf(why, sizeof why, "taken out: the lane kept %d (the filter gone %d); back: its id %d, it holds %.3f", a, b, P.t[1].id_ins[fx] == ii, (double)held_fx(1, fx, p0));
    ok("a lane whose device is taken out stays, asleep, and plays again when the device comes back", a && b && P.t[1].id_ins[fx] == ii && held_fx(1, fx, p0) >= 0, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a copy of the track: its lanes follow its devices' new ids */
    C(FC_TRACK_COPY, 4, -1, 1, 0, 0, 0);
    snprintf(why, sizeof why, "track 5's lane names %u, its filter is %u (track 2's %u)", (unsigned)(P.t[4].nal ? P.t[4].al[0].inst : 0), (unsigned)P.t[4].id_ins[fx], (unsigned)ii);
    ok("TRACK_COPY: a lane of a device follows the copy's own device", P.t[4].nal == 1 && P.t[4].al[0].inst == P.t[4].id_ins[fx] && P.t[4].al[0].inst != ii, why);
    /* a strip's lane of its effect's value plays: told as a lane's (no modulator's flag) */
    fresh();
    ii = P.id_fx[0];
    p0 = first_lockable(FD_NT, ii, 0);
    lane = C(FC_ARR_ALANE, FD_NT, -1, 0, p0, (int)ii, 0);
    {
        const fd_cmd k1 = { FC_ARR_LANE, 0, 0, FD_NT, -1, -1, (int16_t)lane, 0, 0, 0, 0.3f };
        fd_reply rr;
        uint32_t m[64];
        int got = -1;
        fd_cmd_apply(&k1, 0, 0, &rr);
        C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(0.05);
        x_snow(0, m, 64);
        for (i = 0; i < (int)m[0]; i++)
            if (m[1 + 3 * i] == ii && (m[2 + 3 * i] & 1023) == (uint32_t)p0 && !(m[2 + 3 * i] & 1024))
                memcpy(&b, &m[3 + 3 * i], 4), got = i;
        snprintf(why, sizeof why, "return A's value %d told as a lane's: %d", p0, got >= 0);
        ok("a return's lane of its effect's value plays as the arrangement plays", lane == 0 && got >= 0, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* the file: lanes round-trip; a format 4 file's mixer lanes come in as lanes */
    {
        char *t1 = text(), *t2;
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        static const char *const OLD = "\"aview\":[3,0,40,18,18,18,18],\"alane\":[0,0,0.2500,16,0,0.7500,8,4,1.0000],";
        char *four, *at;
        size_t lo;
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        t2 = text();
        ok("format 5: lanes of devices' values and their points read back exactly", same(t1, t2) && P.stl[0].nal == 1, "");
        free(t2);
        fresh();
        free(t1);
        t1 = text();
        lo = strlen(OLD);
        four = malloc(strlen(t1) + lo + 8);
        strcpy(four, t1);
        memcpy(strstr(four, "\"feverdream\":6"), "\"feverdream\":4", 14);
        at = strstr(strstr(four, "\"tracks\""), "\"alanes\":[],\"alfold\":0,\"apts\":[],");
        {
            const size_t ln = strlen("\"alanes\":[],\"alfold\":0,\"apts\":[],");
            memmove(at + lo, at + ln, strlen(at + ln) + 1), memcpy(at, OLD, lo);
        }
        fd_cmd_apply(&ld, (const uint8_t *)four, (int)strlen(four), &rr);
        snprintf(why, sizeof why, "read %d; track 1's lanes %d: %d %d %d / %d %d %d / %d %d %d; points %d", rr.result, P.t[0].nal, P.t[0].al[0].param, P.t[0].al[0].show, P.t[0].al[0].h,
                 P.t[0].al[1].param, P.t[0].al[1].show, P.t[0].al[1].h, P.t[0].al[2].param, P.t[0].al[2].show, P.t[0].al[2].h, P.t[0].napt);
        ok("a format 4 file's lanes come in as the mixer's lanes: shown as its bits said, its heights, its points", P.t[0].nal == 3 && P.t[0].al[0].param == MX_LEVEL && P.t[0].al[0].show && P.t[0].al[0].h == 40
           && P.t[0].al[1].param == MX_PAN && P.t[0].al[1].show && P.t[0].al[2].param == MX_LMUTE && !P.t[0].al[2].show && P.t[0].napt == 3 && P.t[0].al[2].jump, why);
        free(t1), free(four);
    }
}

/* ------------------------------------------------------------------ what plays: each track its arrangement or its session (docs/ARRANGER-STRIPS-SPEC.md 6, answer 10, audit 517) */
static void test_follow(void)
{
    char why[400];
    int a, b, c, d;
    const float *hv;
    /* a new project: every track and strip follows its arrangement; Play plays what the timelines hold, and nothing where they hold none */
    fresh();
    notes(1, 0, 4), notes(2, 0, 4), notes(3, 0, 4);
    C(FC_ARR_PUT, 2, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    snprintf(why, sizeof why, "afol %x; track 2 (clip, no item) plays %d, track 3 (an item) %d", P.afol, Q.tr[1].clip, Q.tr[2].clip);
    ok("a new project: every track and strip follows its arrangement; Play plays the items, and nothing where there is none", P.afol == FD_AFOL_ALL && Q.tr[1].clip == -1 && Q.tr[2].clip == 0, why);
    /* a launch takes its track to its session, and the others play on; only choosing does not */
    C(FC_LAUNCH, 3, 0, 4, 0, 0, 0);
    a = P.afol >> 3 & 1;
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(0.05);
    snprintf(why, sizeof why, "chosen only: track 4 follows %d; launched: track 2 follows %d, plays %d; track 3 follows %d, plays %d", a, P.afol >> 1 & 1, Q.tr[1].clip, P.afol >> 2 & 1, Q.tr[2].clip);
    ok("LAUNCH takes its track to its session and plays the clip; the others follow on; a clip only chosen leaves its track", a && !(P.afol >> 1 & 1) && Q.tr[1].clip == 0 && (P.afol >> 2 & 1) && Q.tr[2].clip == 0, why);
    /* the arrangement goes on under a track on its session: its next item does not take it back */
    C(FC_ARR_PUT, 1, -1, 1, 1, 0, 0);
    C(FC_LAUNCH, 1, 2, 1, 0, 0, 0);                     /* (another slot, empty) */
    play(2.2);
    snprintf(why, sizeof why, "at bar %d track 2 plays %d (its item there plays clip 1)", Q.apos / 16 + 1, Q.tr[1].clip);
    ok("a track on its session is not taken back by an item of its timeline", Q.apos >= 16 && Q.tr[1].clip != 0, why);
    /* BACK TO ARRANGEMENT: every one follows again, from where the playhead is, at once */
    b = C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    play(0.01);
    snprintf(why, sizeof why, "result %x; afol %x; track 2 plays %d at bar %d", b, P.afol, Q.tr[1].clip, Q.apos / 16 + 1);
    ok("ARR_BACK: every track and strip follows its arrangement again, from the playhead's place", b == FD_AFOL_ALL && P.afol == FD_AFOL_ALL && Q.tr[1].clip == 0, why);
    /* a scene and STOP_ALL take every track and strip to its session; a strip's own launch its alone */
    C(FC_SCENE, -1, -1, 0, 0, 0, 0);
    a = P.afol;
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0);
    b = P.afol;
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    C(FC_SCLIP, -1, -1, 2, 0, 3, 0);
    c = P.afol;
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    C(FC_LAUNCH, FD_NT + 1, 2, 0, 0, 0, 0);
    d = P.afol;
    snprintf(why, sizeof why, "after a scene %x, STOP_ALL %x, the master's SCLIP %x, return B's LAUNCH %x", a, b, c, d);
    ok("a scene and STOP_ALL take every track and strip to its session; a strip's launch takes it alone", !a && !b && c == (FD_AFOL_ALL & ~(1u << (FD_NT + 2))) && d == (FD_AFOL_ALL & ~(1u << (FD_NT + 1))), why);
    /* ARR_BACK with a track or a strip given (the arranger on the Move, engine work 3): only that one comes back; the others stay on their session */
    C(FC_SCENE, -1, -1, 0, 0, 0, 0);
    a = C(FC_ARR_BACK, 2, -1, 0, 0, 0, 0);
    b = C(FC_ARR_BACK, FD_NT + 1, -1, 0, 0, 0, 0);
    c = C(FC_ARR_BACK, FD_NT + 3, -1, 0, 0, 0, 0);
    d = P.afol;
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "after a scene: track 3 back %x, return B back %x, past the strips %d (afol %x); none given %x", a, b, c, d, P.afol);
    ok("ARR_BACK with a track brings back that one alone, a strip by FD_NT + s; none given brings back all", a == 1u << 2 && b == (1u << 2 | 1u << (FD_NT + 1)) && d == b && c == -1000 && P.afol == FD_AFOL_ALL, why);
    /* ARR_MODE, kept for old pages: 0 every one to its session, 1 back */
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    a = P.afol;
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);
    ok("ARR_MODE 0 takes every track and strip to its session, 1 back to the arrangement", !a && P.afol == FD_AFOL_ALL, "");
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a timeline's lanes play only while its track follows it */
    fresh();
    notes(1, 0, 4);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 0, 0.2f);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.05);
    a = x_mix_tl(1, &hv) >> MX_LEVEL & 1;
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    play(0.05);
    b = x_mix_tl(1, &hv) >> MX_LEVEL & 1;
    snprintf(why, sizeof why, "following, its level lane holds %d; on its session %d", a, b);
    ok("a track's lanes play while it follows its arrangement, and not while it plays its session", a && !b, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* ARR_REC writes those on their session and leaves the timelines of those that follow as they are */
    fresh();
    notes(1, 0, 4), notes(2, 1, 4);
    C(FC_ARR_PUT, 2, -1, 0, 4, 1, 0);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(1.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "track 2 (its session): %d item(s), clip %d; track 3 (follows): %d item(s), clip %d, %d sixteenths", P.t[1].na, P.t[1].na ? P.t[1].arr[0].clip : -1,
             P.t[2].na, P.t[2].na ? P.t[2].arr[0].clip : -1, P.t[2].na ? P.t[2].arr[0].len : -1);
    ok("ARR_REC writes the tracks on their session; one that follows its arrangement plays it and its timeline stays", P.t[1].na >= 1 && P.t[1].arr[0].clip == 0 && P.t[2].na == 1 && P.t[2].arr[0].clip == 1 && P.t[2].arr[0].len == 64, why);
    /* saved with the project: format 5 keeps the flags; a format 4 file, every one follows */
    {
        char *t1, *t2;
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        t1 = text();
        a = P.afol;
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        t2 = text();
        b = P.afol;
        free(t2);
        memcpy(strstr(t1, "\"feverdream\":6"), "\"feverdream\":4", 14);
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        snprintf(why, sizeof why, "saved %x, read back %x; as format 4 %x", a, b, P.afol);
        ok("which follow their arrangement is saved with a format 5 project; a format 4 file's every one follows", a != FD_AFOL_ALL && a == b && P.afol == FD_AFOL_ALL, why);
        free(t1);
    }
}

/* ------------------------------------------------------------------ knob moves into the lanes, by Touch (docs/ARRANGER-STRIPS-SPEC.md 7, audit 518) */
static int kturn(int t, int dv, int id, float v)         /* a knob turned as Record writes it: b -1, no clip */
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, -1, (int16_t)dv, -1, id, -1, 0, v };
    return fd_cmd_apply(&k, 0, 0, &R);
}
static int touch(int t, int dv, int id, int on)
{
    const fd_cmd k = { FC_LANE_TOUCH, 0, 0, (int16_t)t, -1, (int16_t)dv, -1, on, id, 0, 0 };
    return fd_cmd_apply(&k, 0, 0, &R) ? R.result : -1000;
}
/* a ramp in a lane (ARR_RAMP; the arranger on the Move, decided 5: 612) */
static int ramp(int t, int lane, int a, int d, int bend, float end, const float *start, int flags)
{
    const fd_cmd k = { FC_ARR_RAMP, (uint16_t)flags, 0, (int16_t)t, -1, -1, (int16_t)lane, a, bend, d, end };
    return fd_cmd_apply(&k, start, start ? 4 : 0, &R) ? R.result : -1000;
}
static float lane_at(int t, int lane, float pos)
{
    int has;
    return m_apt_value(m_tl(&P, t), lane, pos, 0, &has);
}
static void test_ramp(void)
{
    char why[600];
    static fd_tline before, after;
    const float zero = 0.0f, half = 0.5f;
    int lane, n0, n1, n2, n3, u0, ex, gone30, r1, r2, r3, r4, r5, ml, sl;
    float straight, early25, early50, late50, late25, mutes[3];
    fresh();
    lane = C(FC_ARR_ALANE, 1, -1, 0, MX_LEVEL, 0, 0);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 0, 0.2f);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 30, 0.9f);       /* (a point inside the ramp, to be replaced) */
    n0 = ramp(1, lane, 16, 48, 0, 1.0f, 0, 0);          /* straight, from what the lane holds at 16 */
    straight = lane_at(1, lane, 32);
    gone30 = 1;
    for (ex = 0; ex < P.t[1].tl.napt; ex++)
        if (P.t[1].tl.apt[ex].pos == 30)
            gone30 = 0;
    snprintf(why, sizeof why, "points %d (0, 16 and 48); at 32 %.4f (0.7867: from 0.5733 at 16, between 0.2 at 0 and 0.9 at 30, to 1); the point at 30 gone %d", n0, (double)straight, gone30);
    ok("ARR_RAMP straight: a point at each end, from what the lane held at its start, the points between replaced", n0 == 3 && fabsf(straight - (0.2f + 0.7f * 16 / 30 + (1.0f - 0.2f - 0.7f * 16 / 30) * 0.5f)) < 1e-4f && gone30, why);
    u0 = u_depth();
    before = P.t[1].tl;
    n1 = ramp(1, lane, 16, 48, 100, 1.0f, &zero, 0);    /* rises early */
    early25 = lane_at(1, lane, 24), early50 = lane_at(1, lane, 32);
    after = P.t[1].tl;
    UNDO();
    ex = !memcmp(&P.t[1].tl, &before, sizeof before);
    REDO();
    ex = ex && !memcmp(&P.t[1].tl, &after, sizeof after);
    n2 = ramp(1, lane, 16, 48, -100, 1.0f, &zero, 0);   /* rises late */
    late25 = lane_at(1, lane, 24), late50 = lane_at(1, lane, 32);
    snprintf(why, sizeof why, "+100: %d points, at a quarter %.4f (0.7071), half %.4f (0.8409); one step %d, undone and redone exactly %d; -100: %d points, at a quarter %.4f (0.0039), half %.4f (0.0625)",
             n1, (double)early25, (double)early50, u_depth() - u0, ex, n2, (double)late25, (double)late50);
    ok("ARR_RAMP bent: a point every sixteenth, x to the power 1/4 at +100 (rises early) and 4 at -100 (rises late); one step of undo, exact both ways",
       n1 == 1 + 33 && fabsf(early25 - 0.70711f) < 1e-3f && fabsf(early50 - 0.84090f) < 1e-3f && ex && u_depth() - u0 == 2
       && n2 == n1 && fabsf(late25 - 0.00391f) < 1e-3f && fabsf(late50 - 0.0625f) < 1e-3f, why);
    /* a falling ramp, the mute's lane (0 or 1), refusals with nothing changed, a strip's lane */
    n3 = ramp(1, lane, 100, 116, 100, 0.0f, &half, 0);
    ml = C(FC_ARR_ALANE, 1, -1, 0, MX_LMUTE, 0, 0);
    ramp(1, ml, 0, 8, 0, 1.0f, &zero, 0);
    {
        int has;
        mutes[0] = m_apt_value(&P.t[1].tl, ml, 7, 1, &has);     /* (the mute jumps: held from each point) */
    }
    before = P.t[1].tl, u0 = u_depth();
    r1 = ramp(1, lane, 48, 48, 0, 1.0f, &zero, 0);
    r2 = ramp(1, lane, 0, 16, 101, 1.0f, &zero, 0);
    r3 = ramp(1, 9, 0, 16, 0, 1.0f, &zero, 0);
    r4 = ramp(1, C(FC_ARR_ALANE, 1, -1, 0, MX_PAN, 0, 0), 0, 16, 0, 1.0f, 0, 0);     /* (an empty lane, no start given) */
    r5 = ramp(1, lane, 0, 3000, 50, 1.0f, &zero, 0);    /* (more points than a track holds) */
    ex = !memcmp(P.t[1].tl.apt, before.apt, sizeof before.apt) && P.t[1].tl.napt == before.napt && u_depth() == u0 + 1;     /* (+1: the PAN lane made) */
    sl = C(FC_ARR_ALANE, FD_NT, -1, 0, MX_LEVEL, 0, 0);
    mutes[1] = (float)ramp(FD_NT, sl, 0, 16, 0, 0.5f, &zero, 0);
    mutes[2] = lane_at(FD_NT, sl, 8);
    snprintf(why, sizeof why, "falling: %d points, at a quarter %.4f; the mute's lane at 7: %.2f; refused: %d %d %d %d %d, nothing changed %d; return A: %.0f points, at 8 %.3f",
             n3, (double)lane_at(1, lane, 104), (double)mutes[0], r1, r2, r3, r4, r5, ex, (double)mutes[1], (double)mutes[2]);
    ok("ARR_RAMP: falls as it rises, the mute's lane 0 or 1, refused whole (no length, BEND past 100, no lane, no start, no room), a strip's lane too",
       fabsf(lane_at(1, lane, 104) - (0.5f - 0.5f * 0.70711f)) < 1e-3f && (mutes[0] == 0.0f || mutes[0] == 1.0f) && r1 == -1000 && r2 == -1000 && r3 == -1000 && r4 == -1000 && r5 == -1000 && ex
       && mutes[1] == 2 && fabsf(mutes[2] - 0.25f) < 1e-4f, why);
}
/* a new empty clip laid on the timeline (ARR_NEW; the arranger on the Move, engine work 4: 613) */
static void test_arr_new(void)
{
    char why[600];
    static fd_tline tl0, tl1;
    static fd_clip c0, c1;
    int a, b, d, u0, ex, na0, sx;
    fresh();
    C(FC_ARR_LAY, 1, -1, 0, 64, 0, 0);                  /* clip 1 over bars 1 to 4 */
    u0 = u_depth();
    tl0 = P.t[1].tl, c0 = P.t[1].clip[FD_NC];
    a = C(FC_ARR_NEW, 1, -1, 16, 16, 0, 0);             /* bar 2, a bar */
    tl1 = P.t[1].tl, c1 = P.t[1].clip[FD_NC];
    na0 = P.t[1].na;
    snprintf(why, sizeof why, "slot %d named %s, %d steps, %d notes, %d pages; items %d: the one at 16 plays %d for %d; steps of undo %d",
             a, a >= 0 ? P.t[1].clip[a].name : "-", a >= 0 ? P.t[1].clip[a].len : -1, a >= 0 ? P.t[1].clip[a].nn : -1, a >= 0 ? P.t[1].clip[a].pages : -1,
             na0, P.t[1].arr[m_arr_at(&P.t[1].tl, 16)].clip, P.t[1].arr[m_arr_at(&P.t[1].tl, 16)].len, u_depth() - u0);
    ok("ARR_NEW: a new empty clip of its own, CLIP 17, as long as what is laid, what it covers giving way as under ARR_LAY; one step of undo",
       a == FD_NC && !strcmp(P.t[1].clip[a].name, "CLIP 17") && P.t[1].clip[a].len == 16 && P.t[1].clip[a].nn == 0 && na0 == 2 && P.t[1].arr[m_arr_at(&P.t[1].tl, 16)].clip == FD_NC && u_depth() - u0 == 1, why);
    UNDO();
    ex = !memcmp(&P.t[1].tl, &tl0, sizeof tl0) && !P.t[1].clip[FD_NC].used;
    REDO();
    ex = ex && !memcmp(&P.t[1].tl, &tl1, sizeof tl1) && !memcmp(&P.t[1].clip[FD_NC], &c1, sizeof c1);
    b = C(FC_ARR_NEW, 1, -1, 128, 512, 0, 0);           /* 32 bars: a clip of 16, looped */
    d = C(FC_ARR_NEW, 1, -1, 640, 16, 0, 0);
    UNDO(), UNDO();
    C(FC_CLIP_NAME, 1, FD_NC, 0, 0, 0, 0);
    sx = C(FC_ARR_NEW, FD_NT + 1, -1, 0, 32, 0, 0);
    snprintf(why, sizeof why, "undone and redone exactly %d; long: slot %d %s, %d steps, its item %d long; the next %s; return B's: slot %d %s; refused: no length %d, before the start %d",
             ex, b, b >= 0 ? P.t[1].clip[b].name : "-", b >= 0 ? P.t[1].clip[b].len : -1, P.t[1].na, d >= 0 ? P.t[1].clip[d].name : "-", sx, sx >= 0 ? P.sclip[1][sx].name : "-",
             C(FC_ARR_NEW, 1, -1, 0, 0, 0, 0), C(FC_ARR_NEW, 1, -1, -1, 16, 0, 0));
    ok("ARR_NEW: exact undo and redo; a long item loops a clip of 256 steps; the next free name, CLIP 18; a strip's timeline too; refused with no length or before the start",
       ex && b == FD_NC + 1 && !strcmp(P.t[1].clip[FD_NC + 1].name, "CLIP 18") && P.t[1].clip[FD_NC + 1].len == FD_NS && d == FD_NC + 2 && sx == FD_NC && !strcmp(P.sclip[1][FD_NC].name, "CLIP 17")
       && C(FC_ARR_NEW, 1, -1, 0, 0, 0, 0) == -1000 && C(FC_ARR_NEW, 1, -1, -1, 16, 0, 0) == -1000, why);
    (void)c0;
}
/* ADD BARS and CUT BARS on every row (ARR_BARS; the arranger on the Move, engine work 7, decided 16: 614) */
static fd_tline g_btl[FD_NT + 3];
static fd_clip g_bcl[FD_NT + 3][FD_NCA];
static void bars_keep(fd_tline *tl, fd_clip (*cl)[FD_NCA])
{
    int h;
    for (h = 0; h < FD_NT + 3; h++)
        tl[h] = *m_tl(&P, h), memcpy(cl[h], m_tclips(&P, h), sizeof cl[h]);
}
static int bars_same(const fd_tline *tl, fd_clip (*cl)[FD_NCA])
{
    int h;
    int c;
    for (h = 0; h < FD_NT + 3; h++) {
        if (memcmp(&tl[h], m_tl(&P, h), sizeof tl[h]))
            return 0;
        for (c = 0; c < FD_NCA; c++)                    /* (a let-go own slot's leftovers are nobody's: 595) */
            if (cl[h][c].used != m_tclips(&P, h)[c].used || (cl[h][c].used && memcmp(&cl[h][c], &m_tclips(&P, h)[c], sizeof cl[h][c])))
                return 0;
    }
    return 1;
}
static int item_of(int t, int at, int *len, int *off)    /* the clip of the item that starts at sixteenth at, its length and offset; -1 none */
{
    const fd_tline *tl = m_tl(&P, t);
    int i;
    for (i = 0; i < tl->na; i++)
        if ((int)tl->arr[i].at == at) {
            *len = tl->arr[i].len, *off = tl->arr[i].off;
            return tl->arr[i].clip;
        }
    return -1;
}
static void bars_song(void)
{
    fresh();
    C(FC_ARR_LAY, 1, -1, 0, 64, 0, 0);                  /* track 2: clip 1 over bars 1 to 4 */
    C(FC_ARR_LAY, 2, -1, 16, 32, 0, 0);                 /* track 3: an item of its own, 16 to 48 */
    C(FC_ARR_EDIT, 2, -1, 16, 6, 0, 0);
    C(FC_SCLIP, -1, -1, 0, 3, 12, 0);                   /* return A: its clip 1 made, an item of it at 40 */
    C(FC_ARR_LAY, FD_NT, -1, 40, 8, 0, 0);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 0, 0.0f);        /* track 2's level: 0 at 0 up to 1 at 64 */
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 64, 1.0f);
    C(FC_ARR_LOOP, -1, -1, 32, 16, 1, 0);               /* the loop over bar 3 */
}
static void test_bars(void)
{
    static fd_tline t0[FD_NT + 3], t1[FD_NT + 3];
    static fd_clip c0[FD_NT + 3][FD_NCA], c1[FD_NT + 3][FD_NCA];
    char why[900];
    int lv = 0, u0, rows, ex, la, lo, l2, o2, own1, own2, sx, lp, cut, pos, refused;
    float v16, v32, v40, v72;
    bars_song();
    lv = m_al_find(&P.t[1].tl, 0, MX_LEVEL);
    bars_keep(t0, c0);
    u0 = u_depth();
    rows = C(FC_ARR_BARS, -1, -1, 0, 0, 0, 0);
    bars_keep(t1, c1);
    v16 = lane_at(1, lv, 16), v32 = lane_at(1, lv, 40), v40 = lane_at(1, lv, 44), v72 = lane_at(1, lv, 72);
    la = item_of(1, 48, &l2, &o2);
    own1 = item_of(2, 16, &lo, &pos), own2 = item_of(2, 48, &lo, &pos);
    sx = item_of(FD_NT, 56, &lo, &pos);
    lp = (int)P.loop_a * 1000 + (int)P.loop_n;
    UNDO();
    ex = bars_same(t0, c0);
    REDO();
    ex = ex && bars_same(t1, c1);
    snprintf(why, sizeof why, "rows %d; track 2's second piece at 48: clip %d, %d long, %d in; track 3's pieces %d and %d (own, apart); return A's item at 56: %d; the lane at 16 %.4f (0.25), across the new bars %.4f %.4f (0.5), at 72 %.4f (0.875); loop %d; rows in the journal %d (one step: joined); undone and redone exactly %d",
             rows, la, l2, o2, own1, own2, sx, (double)v16, (double)v32, (double)v40, (double)v72, lp, u_depth() - u0, ex);
    ok("ADD BARS: empty bars as long as the loop at its start, everything after later, an item across it split (an own one into two own clips), the lanes as before, the loop staying; one step, exact",
       rows == 3 && la == 0 && l2 == 32 && o2 == 32 && own1 >= FD_NC && own2 >= FD_NC && own1 != own2 && sx >= 0 && fabsf(v16 - 0.25f) < 1e-4f && fabsf(v32 - 0.5f) < 1e-4f && fabsf(v40 - 0.5f) < 1e-4f
       && fabsf(v72 - 0.875f) < 1e-4f && lp == 32 * 1000 + 16 && u_depth() - u0 == 3 && ex, why);
    /* CUT BARS */
    bars_song();
    C(FC_ARR_SEEK, -1, -1, 40, 0, 1, 0);
    bars_keep(t0, c0);
    u0 = u_depth();
    cut = C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0);
    bars_keep(t1, c1);
    la = item_of(1, 0, &l2, &o2);
    own1 = item_of(2, 16, &lo, &pos);
    sx = P.stl[0].na;
    v16 = lane_at(1, lv, 16), v32 = lane_at(1, lv, 31), v40 = lane_at(1, lv, 32), v72 = lane_at(1, lv, 40);
    lp = (int)P.loop_n, pos = Q.apos;
    UNDO();
    ex = bars_same(t0, c0);
    REDO();
    ex = ex && bars_same(t1, c1);
    C(FC_ARR_LOOP, -1, -1, 0, 0, 0, 0);
    bars_keep(t0, c0);
    refused = C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0) == -1000 && bars_same(t0, c0);
    snprintf(why, sizeof why, "rows %d; track 2: its item, a round of its clip taken out of it, is one again: clip %d, %d long, %d in; track 3's item cut to 16 long: %d (%d); return A's items %d; the lane at 16 %.4f (0.25), 31 %.4f (0.4844), 32 %.4f (0.75), 40 %.4f (0.875); loop %d; playhead %d; one step %d; exact %d; with no loop refused %d (%s)",
             cut, la, l2, o2, own1, lo, sx, (double)v16, (double)v32, (double)v40, (double)v72, lp, pos, u_depth() - u0, ex, refused, R.err);
    ok("CUT BARS: the loop's bars out of every row, everything after earlier, items cut at the edges, one across the whole cut one again, shorter, the lanes as before, the loop off, the playhead to the cut; one step, exact; refused with no loop",
       cut == 3 && la == 0 && l2 == 48 && o2 == 0 && P.t[1].na == 1 && own1 >= FD_NC && lo == 16 && sx == 0 && fabsf(v16 - 0.25f) < 1e-4f && fabsf(v32 - 31.0f / 64) < 1e-4f && fabsf(v40 - 0.75f) < 1e-4f
       && fabsf(v72 - 0.875f) < 1e-4f && lp == 0 && pos == 32 && u_depth() - u0 == 3 && ex && refused, why);
    /* an item of its own across the whole cut, whole rounds of its clip long: one again, its one clip kept (803) */
    bars_song();
    C(FC_ARR_EDIT, 2, -1, 16, 1, 48, 0);                /* track 3's own item 16 to 64 */
    C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0);
    own1 = item_of(2, 16, &l2, &o2);
    snprintf(why, sizeof why, "clip %d, %d long, %d in; items %d", own1, l2, o2, P.t[2].na);
    ok("CUT BARS: an item of its own across a cut of whole rounds of its clip is one again, shorter, its clip its only one", own1 >= FD_NC && l2 == 32 && o2 == 0 && P.t[2].na == 1, why);
    /* .. across the whole cut, which is no whole round: two pieces, two clips of its own */
    bars_song();
    C(FC_ARR_EDIT, 2, -1, 16, 1, 48, 0);
    C(FC_ARR_LOOP, -1, -1, 32, 8, 1, 0);
    C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0);
    own1 = item_of(2, 16, &l2, &o2), own2 = item_of(2, 32, &lo, &pos);
    snprintf(why, sizeof why, "the left piece clip %d, %d long; the right clip %d, %d long, %d in", own1, l2, own2, lo, pos);
    ok("CUT BARS: an item of its own across a cut of half a round is split and joined up, each piece with a clip of its own", own1 >= FD_NC && own2 >= FD_NC && own1 != own2 && l2 == 16 && lo == 24 && pos == 24, why);
    (void)g_btl, (void)g_bcl, (void)bars_keep;
}
/* ADD and CUT BARS (beta 26: 680, 685, 686): a client that takes only what changed gets the clips they make; nothing is laid past the timeline's end; no loop, a
 * loop from 0, a lane that jumps, while playing and while recording */
static int delta_clip(const char *d, int t, int c)      /* 1: the changes give clip c of track t, whole */
{
    char at[40], in[16];
    const char *p = d, *q;
    snprintf(at, sizeof at, "{\"t\":%d,\"clip\":{\"name\":", t), snprintf(in, sizeof in, "\"i\":%d,", c);
    while (p && (p = strstr(p, at)))
        if ((q = strstr(p, "\"i\":")) && !strncmp(q, in, strlen(in)))
            return 1;
        else
            p++;
    return 0;
}
static void test_bars26(void)
{
    static fd_tline t0[FD_NT + 3], t1[FD_NT + 3];
    static fd_clip c0[FD_NT + 3][FD_NCA], c1[FD_NT + 3][FD_NCA];
    char why[1200], *det = why;
    size_t nd = sizeof why, n = 0;
    int k, bad = 0, i, l, o, l2, o2, own, own2, got, mute, step, ex, u0, a, b, r;
    /* 680: the second pieces' own clips are among what changed */
    for (k = 0; k < 2; k++) {
        char *d;
        fd_dirty dirt;
        fresh();
        C(FC_ARR_LAY, 2, -1, 16, 48, 0, 0);
        C(FC_ARR_EDIT, 2, -1, 16, 6, 0, 0);             /* track 3's item 16 to 64, its own */
        C(FC_SCLIP, -1, -1, 0, 3, 12, 0);
        C(FC_ARR_LAY, FD_NT, -1, 16, 48, 0, 0);
        C(FC_ARR_EDIT, FD_NT, -1, 16, 6, 0, 0);         /* and return A's */
        C(FC_ARR_LOOP, -1, -1, 32, k ? 8 : 16, 1, 0);   /* (cut: half a round of track 3's clip, or it would be one again, 803) */
        fd_dirty_take(&dirt);                           /* (the client has all of it) */
        C(FC_ARR_BARS, -1, -1, k, 0, 0, 0);
        d = fd_delta_text(&n);
        own = item_of(2, k ? 32 : 48, &l, &o), own2 = item_of(FD_NT, k ? 32 : 48, &l2, &o2);
        got = delta_clip(d, 2, own);
        fd_dirty_take(&dirt);
        bad += !(own > FD_NC && own2 > FD_NC && got == 1);
        i = snprintf(det, nd, "%s: track 3's second piece plays clip %d, among the changes %d (1); ", k ? "cut" : "added", own, got);
        det += i, nd -= (size_t)i;
        free(d);
        /* .. a strip's by its own mark */
        C(FC_ARR_LOOP, -1, -1, 32, 16, 1, 0);
        UNDO();
        fd_dirty_take(&dirt);
        C(FC_ARR_BARS, -1, -1, k, 0, 0, 0);
        fd_dirty_take(&dirt);
        own2 = item_of(FD_NT, k ? 32 : 48, &l2, &o2);
        got = own2 >= FD_NC && (dirt.sown[0] >> (own2 - FD_NC) & 1);
        bad += !(got && dirt.project);
        i = snprintf(det, nd, "return A's plays %d, marked %d (1); ", own2, got);
        det += i, nd -= (size_t)i;
    }
    ok("ADD BARS and CUT BARS: the clips made for the second pieces are among what changed, a track's and a strip's, so a client that takes only the changes gets them", !bad, why);
    /* 685: a piece that would begin past the timeline's end: refused, nothing changed */
    fresh();
    C(FC_ARR_LAY, 1, -1, FD_ARR_END - 32, 64, 0, 0);
    C(FC_ARR_LOOP, -1, -1, FD_ARR_END - 8, 16, 1, 0);
    bars_keep(t0, c0), u0 = u_depth();
    r = C(FC_ARR_BARS, -1, -1, 0, 0, 0, 0);
    ex = bars_same(t0, c0) && u_depth() == u0;
    a = item_of(1, FD_ARR_END + 8, &l, &o);
    snprintf(why, sizeof why, "result %d (-1000: %s), nothing changed %d, an item at the end + 8: %d (-1)", r, R.err, ex, a);
    b = r == -1000 && ex && a == -1;
    C(FC_ARR_LOOP, -1, -1, FD_ARR_END - 16, 16, 1, 0);  /* (its second piece at the end itself: as far as ARR_LAY lays one) */
    r = C(FC_ARR_BARS, -1, -1, 0, 0, 0, 0);
    a = item_of(1, FD_ARR_END, &l, &o);
    ok("ADD BARS: refused, nothing changed, where the second piece of an item across the loop's start would begin past the timeline's end; at the end itself it is laid", b && r == 1 && a == 0 && l == 48, why);
    /* no loop, a loop at 0 */
    bars_song();
    C(FC_ARR_LOOP, -1, -1, 0, 0, 0, 0);
    bars_keep(t0, c0), u0 = u_depth();
    a = C(FC_ARR_BARS, -1, -1, 0, 0, 0, 0), i = !strcmp(R.err, "Set the loop over the bars first");
    b = C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0), i += !strcmp(R.err, "Set the loop over the bars first");
    ex = bars_same(t0, c0) && u_depth() == u0;
    snprintf(why, sizeof why, "add %d, cut %d (-1000), its words %d of 2, nothing changed %d", a, b, i, ex);
    ok("ADD BARS and CUT BARS with no loop: refused, nothing changed", a == -1000 && b == -1000 && i == 2 && ex, why);
    for (k = 0, bad = 0, det = why, nd = sizeof why; k < 2; k++) {
        float v0, v1;
        int lv, own1;
        bars_song();
        C(FC_ARR_LOOP, -1, -1, 0, 24, 1, 0);            /* (a bar and a half from the start: across track 3's own item at 16) */
        lv = m_al_find(&P.t[1].tl, 0, MX_LEVEL);
        bars_keep(t0, c0), u0 = u_depth();
        r = C(FC_ARR_BARS, -1, -1, k, 0, 0, 0);
        bars_keep(t1, c1);
        a = item_of(1, k ? 0 : 24, &l, &o), own1 = item_of(2, k ? 0 : 40, &l2, &o2);
        v0 = lane_at(1, lv, k ? 0 : 24), v1 = lane_at(1, lv, k ? 40 : 88);
        UNDO();
        ex = bars_same(t0, c0);
        REDO();
        ex = ex && bars_same(t1, c1);
        bad += !(r == 3 && a == 0 && l == (k ? 40 : 64) && o == (k ? 24 : 0) && own1 >= FD_NC && l2 == (k ? 24 : 32) && o2 == (k ? 8 : 0) && fabsf(v0 - (k ? 0.375f : 0.0f)) < 1e-4f && fabsf(v1 - 1.0f) < 1e-4f
                 && P.t[1].na == 1 && P.t[2].na == 1 && P.stl[0].na == 1 && ex);
        i = snprintf(det, nd, "%s: rows %d; track 2: clip %d, %d long, %d in; track 3: clip %d, %d long, %d in; the lane %.4f and %.4f; exact %d; ", k ? "cut" : "add", r, a, l, o, own1, l2, o2, (double)v0, (double)v1, ex);
        det += i, nd -= (size_t)i;
    }
    ok("ADD BARS and CUT BARS under a loop from the timeline's start: nothing is split by an add, a cut keeps what lies after it, the lanes with them; exact both ways", !bad, why);
    /* a lane that jumps: the mute, and a device's stepped value. Nothing in between comes of an edge */
    for (k = 0, bad = 0, det = why, nd = sizeof why; k < 2; k++) {
        const fd_track *tr;
        uint32_t ii = 0;
        int id = -1, has, w, x, hi = 0;
        float was[96], now;
        fresh();
        tr = &P.t[1];
        for (w = 0; w < 4 && id < 0; w++) {             /* (a synth's first value that steps) */
            const fd_param *q;
            ii = m_src_inst(tr, m_cur_slot(tr));
            for (x = 0; x < 64; x++)
                if ((q = m_lane_param(&P, 1, ii, x)) && q->kind != K_CONT && q->max - q->min >= 1) {
                    id = x, hi = (int)q->max;
                    break;
                }
        }
        mute = C(FC_ARR_ALANE, 1, -1, 0, MX_LMUTE, 0, 0), step = id < 0 ? -1 : C(FC_ARR_ALANE, 1, -1, 0, id, (int)ii, 0);
        for (x = 0; x < 6; x++) {                       /* points at 4, 16, 28, 40, 52, 64: on and off */
            const fd_cmd p0 = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)mute, 0, 0, 4 + 12 * x, (float)(x & 1) };
            const fd_cmd p1 = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)step, 0, 0, 4 + 12 * x, (float)(x & 1 ? hi : 0) };
            fd_cmd_apply(&p0, 0, 0, &R), fd_cmd_apply(&p1, 0, 0, &R);
        }
        for (w = 0, ex = 1; w < 2; w++) {
            const int ln = w ? step : mute;
            int y;
            for (y = 0; y < 96; y++)
                was[y] = m_apt_value(&P.t[1].tl, ln, (float)y, 1, &has) + (has ? 0 : 1000);
            C(FC_ARR_LOOP, -1, -1, 20, 16, 1, 0);
            C(FC_ARR_BARS, -1, -1, k, 0, 0, 0);
            for (y = 0; y < 76; y++) {                  /* before the edge as before; after it what was there, moved; under the new bars what stood at the edge */
                const int from = k ? (y < 20 ? y : y + 16) : y < 20 ? y : y < 36 ? 20 : y - 16;
                now = m_apt_value(&P.t[1].tl, ln, (float)y, 1, &has) + (has ? 0 : 1000);
                if (from < 96 && now != was[from] && ex)
                    ex = 0, i = snprintf(det, nd, "%s lane at %d: %.2f, was %.2f; ", w ? "the stepped" : "the mute's", y, (double)now, (double)was[from]), det += i, nd -= (size_t)i;
            }
            UNDO();
        }
        bad += !(ex && mute >= 0 && step >= 0);
        i = snprintf(det, nd, "%s: lanes %d and %d (value %d, 0 to %d), each sixteenth as it was %d; ", k ? "cut" : "add", mute, step, id, hi, ex);
        det += i, nd -= (size_t)i;
    }
    ok("ADD BARS and CUT BARS with a mute's lane and a stepped one: every sixteenth on both sides plays what it did, nothing in between made at the edges", !bad, why);
    /* while playing, and while recording onto the timeline and into an item */
    for (k = 0, bad = 0, det = why, nd = sizeof why; k < 4; k++) {
        const int cut = k & 1, rec = k >> 1;
        int pos, cl0, cl1, w, want;
        bars_song();                                    /* (track 2: clip 1, 0 to 64; the loop 32 to 48) */
        if (rec)
            C(FC_ARR_EDIT, 1, -1, 0, 6, 0, 0);          /* (an own one, so what is recorded has its place) */
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
        C(FC_ARR_SEEK, -1, -1, 36, 0, 1, 0);
        if (rec)
            C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        play(0.3);
        pos = Q.apos, cl0 = Q.tr[1].clip;
        bars_keep(t0, c0), u0 = u_depth();
        r = C(FC_ARR_BARS, -1, -1, cut, 0, 0, 0);
        bars_keep(t1, c1);
        w = Q.apos;
        play(0.13);
        cl1 = Q.tr[1].clip, i = m_arr_at(&P.t[1].tl, Q.apos), want = i < 0 ? -1 : P.t[1].arr[i].clip;
        ex = cl1 == want && Q.playing && Q.rec == rec && P.loop_n == (uint32_t)(cut ? 0 : 16) && w == (cut ? 32 : pos);
        UNDO();
        ex = ex && bars_same(t0, c0);
        play(0.13);
        i = m_arr_at(&P.t[1].tl, Q.apos);
        ex = ex && Q.tr[1].clip == (i < 0 ? -1 : P.t[1].arr[i].clip);
        REDO();
        ex = ex && bars_same(t1, c1);
        play(0.3);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        bad += !(r == 3 && ex && (cut ? want >= 0 : want == -1));
        l = snprintf(det, nd, "%s, %s: from %d to %d, played %d then %d (%d), exact and followed %d; ", rec ? "recording" : "playing", cut ? "cut" : "add", pos, w, cl0, cl1, want, ex);
        det += l, nd -= (size_t)l;
    }
    ok("ADD BARS and CUT BARS while playing and while recording: the clock and Record go on, a playhead in the cut goes to its place, each player on what the timeline now holds; undone and redone exactly", !bad, why);
    /* .. while REC_TL records: bars added before the bar it is in end it where it got to; nothing is lost, one undo each */
    for (k = 0, bad = 0, det = why, nd = sizeof why; k < 2; k++) {
        static fd_tline w0;
        fresh();
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
        C(FC_ARR_SEEK, -1, -1, 32, 0, 1, 0);
        w0 = P.t[1].tl, u0 = u_depth();
        C(FC_REC_TL, 1, -1, 0, 0, 0, 0);
        play(0.5);
        C(FC_PAD, 1, -1, 60, 100, 0, 0);
        play(0.1);
        C(FC_PAD, 1, -1, 60, 0, 0, 0);
        own = q_rtl_clip();
        C(FC_ARR_LOOP, -1, -1, 0, 16, 1, 0);
        r = C(FC_ARR_BARS, -1, -1, k, 0, 0, 0);
        play(0.3);
        a = item_of(1, k ? 16 : 48, &l, &o), b = q_rtl_track();
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        got = own >= FD_NC ? P.t[1].clip[own].nn : -1;
        UNDO(), UNDO();
        ex = !memcmp(&w0, &P.t[1].tl, sizeof w0) && (own < 0 || !P.t[1].clip[own].used);
        bad += !(r == 1 && a == own && own >= FD_NC && l == 16 && b == -1 && got == 1 && ex);
        i = snprintf(det, nd, "%s: rows %d, its item clip %d (%d), %d long, %d notes, still recording on %d (-1); two undos as before %d; ", k ? "cut" : "add", r, a, own, l, got, b, ex);
        det += i, nd -= (size_t)i;
    }
    ok("ADD BARS and CUT BARS in front of a REC_TL that records: it ends where it got to, its item moved with its notes; a step of undo each", !bad, why);
}
/* Bars put in at a place, and a paste that makes room (720). What each row plays at every sixteenth, by its clip's content and how far into it, and what each lane holds there */
#define SP_N 1400
typedef struct { uint32_t ev[FD_NT + 3][SP_N]; float ln[FD_NT + 3][4][SP_N]; } sp_song;
static uint32_t sp_clip(const fd_clip *c)               /* what is in a clip, whichever slot holds it */
{
    uint32_t h = 2166136261u;
    const uint8_t *p = (const uint8_t *)c->n;
    size_t i;
    for (i = 0; i < sizeof c->n[0] * (size_t)c->nn; i++)
        h = (h ^ p[i]) * 16777619u;
    for (i = 0; i < (size_t)c->nl; i++)                 /* (a lock's step and value: its device is another on another strip) */
        h = (h ^ (uint32_t)(c->l[i].step * 1000 + (int)(c->l[i].v * 997))) * 16777619u;
    return (h ^ (uint32_t)(c->len * 7 + c->au)) * 16777619u;
}
static void sp_take(sp_song *s)
{
    int h, i, l, p;
    memset(s, 0, sizeof *s);
    for (h = 0; h < FD_NT + 3; h++) {
        const fd_tline *tl = m_tl(&P, h);
        for (i = 0; i < tl->na; i++) {
            const uint32_t c = sp_clip(&m_tclips(&P, h)[tl->arr[i].clip]);
            for (p = 0; p < tl->arr[i].len; p++)
                if ((int)tl->arr[i].at + p < SP_N)
                    s->ev[h][tl->arr[i].at + (uint32_t)p] = c + (uint32_t)(tl->arr[i].off + p) * 2654435761u + 1u;
        }
        for (l = 0; l < tl->nal && l < 4; l++)
            for (p = 0; p < SP_N; p++) {
                int has;
                const float v = m_apt_value(tl, l, (float)p, tl->al[l].inst ? tl->al[l].jump : tl->al[l].param == MX_LMUTE, &has);
                s->ln[h][l][p] = has ? v : -9;
            }
    }
}
/* is it now as `was`, with n sixteenths put in at a on the rows of `rows`? g: what was laid in them (its first at a), dr rows from where it was; how many places are wrong */
static int sp_bad(const sp_song *was, uint32_t rows, int a, int n, const sp_song *g, int base, uint32_t names, int dr, char *why, size_t cap)
{
    static sp_song now;
    int h, p, l, bad = 0;
    sp_take(&now);
    for (h = 0; h < FD_NT + 3; h++)
        for (p = 0; p < SP_N; p++) {
            const int on = rows >> h & 1, from = !on || p < a ? p : p < a + n ? -1 : p - n;
            uint32_t want = from < 0 ? 0 : was->ev[h][from];
            if (g && from < 0 && h - dr >= 0 && h - dr < FD_NT + 3 && names >> (h - dr) & 1 && p - a + base < SP_N)
                want = g->ev[h - dr][p - a + base];
            if (now.ev[h][p] != want && ++bad == 1)
                snprintf(why, cap, "row %d at %d plays %08x, not %08x", h, p, now.ev[h][p], want);
            for (l = 0; l < 4; l++) {
                const float v = was->ln[h][l][from < 0 ? a : from];
                if (fabsf(now.ln[h][l][p] - v) > 2e-4f && ++bad == 1)
                    snprintf(why, cap, "row %d's lane %d at %d holds %g, not %g", h, l, p, (double)now.ln[h][l][p], (double)v);
            }
        }
    return bad;
}
/* the command, then undone and redone: exact, but for the loop, which no step of undo has. Each row it changed is a step of the journal, joined to one */
static int sp_round(const fd_cmd *k, char *why, size_t cap)
{
    char *before = text(), *after, *u, *rd;
    const uint32_t a0 = P.loop_a, n0 = P.loop_n;
    const int d0 = u_depth(), res = fd_cmd_apply(k, 0, 0, &R) ? R.result : -1000;
    uint32_t a1, n1;
    int good, rest;
    const int step = res > 0 || u_depth() != d0;        /* (bars put in where nothing follows change no row and are a step all the same, 803) */
    after = text();
    if (res == -1000) {
        good = same(before, after) && u_depth() == d0;
        if (!good)
            snprintf(why, cap, "refused (%s) and something changed", R.err);
        free(before), free(after);
        return good ? -1000 : -2000;
    }
    a1 = P.loop_a, n1 = P.loop_n;
    if (step)
        UNDO();
    rest = d0 < 16 ? u_depth() : d0;                    /* (a full journal let its oldest go) */
    P.loop_a = a0, P.loop_n = n0;
    u = text();
    P.loop_a = a1, P.loop_n = n1;
    if (step)
        REDO();
    rd = text();
    good = rest == d0 && same(before, u) && same(after, rd);
    if (!good)
        snprintf(why, cap, "undone %s, redone %s, the journal %d then %d", same(before, u) ? "exactly" : "OTHERWISE", same(after, rd) ? "exactly" : "OTHERWISE", d0, rest);
    free(before), free(after), free(u), free(rd);
    return good ? res : -2000;
}
static int sp_loop(int a, int n) { return (int)P.loop_a == a && (int)P.loop_n == n; }
static fd_cmd bars_at(int b, int d) { const fd_cmd k = { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, b, d, 0 }; return k; }
static fd_cmd paste_at(int b, int d, int all) { const fd_cmd k = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 6, b, d, (float)all }; return k; }
static void test_place(void)
{
    static sp_song was;
    static const struct { int la, ln, b, d, a1, n1; const char *what; } L[] = {
        { 0, 0, 32, 16, 0, 0, "no loop" }, { 0, 16, 32, 16, 0, 16, "one before it" }, { 16, 16, 32, 16, 16, 16, "one that ends there" }, { 32, 16, 32, 16, 48, 16, "one that begins there" },
        { 64, 16, 32, 16, 80, 16, "one after it" }, { 16, 32, 32, 16, 16, 48, "one across it" }, { 48, 0, 32, 16, 64, 0, "one after it that is off" }, { 16, 0, 32, 16, 16, 0, "one before it that is off" },
        { 0, 16, 0, 32, 32, 16, "one at the start, at 0" }, { 31, 2, 32, 5, 31, 7, "one a sixteenth across it, five sixteenths" } };
    char why[1500] = "", *det = why, w[300] = "";
    size_t nd = sizeof why;
    int i, k, r, bad = 0, u0, a, b, c, d;
    fd_cmd q;
    for (i = 0; i < (int)(sizeof L / sizeof L[0]); i++) {
        bars_song();                                    /* (track 2: clip 1, 0 to 64 and a lane; track 3: an item of its own, 16 to 48; return A: 40 to 48) */
        C(FC_ARR_LOOP, -1, -1, L[i].la, L[i].ln, 1, 0), C(FC_ARR_SEEK, -1, -1, 36, 0, 1, 0);
        sp_take(&was);
        q = bars_at(L[i].b, L[i].d), r = sp_round(&q, w, sizeof w), k = sp_bad(&was, 0x7ff, L[i].b, L[i].d, 0, 0, 0, 0, w, sizeof w);
        if (r != 3 || k || !sp_loop(L[i].a1, L[i].n1) || Q.apos != 36) {
            bad++;
            k = snprintf(det, nd, "%s: rows %d, %d wrong, the loop %d for %d (%d for %d), the playhead %d; %s; ", L[i].what, r, k, (int)P.loop_a, (int)P.loop_n, L[i].a1, L[i].n1, Q.apos, w);
            det += k, nd -= (size_t)k;
        }
    }
    ok("ARR_BARS at a place, with no loop and with one before, after, across, touching or off: every row and lane plays what it did, later from there; the loop goes along; the playhead stays; one step of undo, exact", !bad, why);
    /* the split: an item of a session clip keeps it, one with a clip of its own gets another */
    bars_song();
    q = bars_at(24, 16), r = sp_round(&q, w, sizeof w);
    a = item_of(1, 40, &c, &d), k = a == 0 && c == 40 && d == 24;
    a = item_of(2, 16, &c, &d), b = item_of(2, 40, &c, &d);
    snprintf(why, sizeof why, "rows %d; the first's second piece %d; the other's pieces play %d and %d, the second %d long, %d in", r, k, a, b, c, d);
    ok(".. inside an item: its second piece goes on where it was cut, on the same session clip, or on a clip of its own where it had one", r == 3 && k && a >= FD_NC && b >= FD_NC && a != b && c == 24 && d == 8, why);
    /* the ends of the timeline */
    bars_song();
    sp_take(&was), u0 = u_depth();
    q = bars_at(64, 16), a = sp_round(&q, w, sizeof w), i = sp_bad(&was, 0x7ff, 64, 16, 0, 0, 0, 0, w, sizeof w);      /* (the song's end: the lane's last point alone is at 64) */
    q = bars_at(900, 16), b = sp_round(&q, w, sizeof w), k = u_depth() - u0;
    C(FC_ARR_LAY, 1, -1, FD_ARR_END - 16, 16, 0, 0);
    q = bars_at(FD_ARR_END, 16), c = sp_round(&q, w, sizeof w);
    q = bars_at(0, 16), d = sp_round(&q, w, sizeof w);      /* (its last item to the end itself) */
    r = item_of(1, FD_ARR_END, &(int){ 0 }, &(int){ 0 });
    q = bars_at(0, 1);
    u0 = sp_round(&q, w, sizeof w) == -1000 && !strcmp(R.err, "That does not fit on the timeline");
    snprintf(why, sizeof why, "at the song's end %d (1: the lane), %d wrong; past it %d (0 rows), steps %d (2); at the timeline's end %d (0); the last item to the end %d, there %d; past it refused %d (%s)", a, i, b, k, c, d, r, u0, R.err);
    ok(".. at the song's end, past it, and at the timeline's: nothing there to go later, a step of undo all the same; what would pass the timeline's end refuses it all", a == 1 && !i && b == 0 && k == 2 && c == 0 && d == 3 && r == 0 && u0, why);
    /* the refusals */
    {
        static const struct { fd_cmd k; const char *say; } B[] = {
            { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 1, 16, -16, 0 }, "No such place on the timeline, or no length" }, { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, -1, 16, 0 }, "No such place on the timeline, or no length" },
            { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, 16, -16, 0 }, "No such place on the timeline, or no length" }, { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, FD_ARR_END + 1, 16, 0 }, "No such place on the timeline, or no length" },
            { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, 0, 0x7fffffff, 0 }, "That does not fit on the timeline" }, { { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 0, 600, 999 * 16, 0 }, "That does not fit on the timeline" } };
        bars_song();
        C(FC_ARR_LOOP, -1, -1, 590, 32, 1, 0);          /* (the last: nothing is there but the loop, which would grow past what one can be) */
        for (i = bad = 0; i < 6; i++) {
            r = sp_round(&B[i].k, w, sizeof w);
            if (r != -1000 || strcmp(R.err, B[i].say))
                bad++, snprintf(why, sizeof why, "number %d: %d \"%s\" %s", i, r, R.err, w);
        }
        ok(".. a cut of a length there is none of, a place or a length there is none of, a loop that would be longer than one can be: refused, nothing changed", !bad, bad ? why : "6 of 6");
    }
    /* no room: 64 items, one of them to be split; 64 clips of its own */
    fresh();
    for (i = 0; i < FD_NARR; i++)
        C(FC_ARR_LAY, 1, -1, 16 * i, 16, 0, 0);
    q = bars_at(16 * 5 + 8, 16), a = sp_round(&q, w, sizeof w), b = !strcmp(R.err, "That does not fit on the timeline");
    q = bars_at(16 * 5, 16), c = sp_round(&q, w, sizeof w);
    for (i = 0; i < FD_NARR; i++)
        C(FC_ARR_EDIT, 1, -1, 16 * i + (i > 4 ? 16 : 0), 6, 0, 0);
    C(FC_ARR_DEL, 1, -1, 0, 0, 0, 0), C(FC_ARR_NEW, 1, -1, 0, 16, 0, 0), C(FC_ARR_EDIT, 1, -1, 16, 1, 0, 0);
    snprintf(why, sizeof why, "within an item %d (%d), between two %d; %s", a, b, c, w);
    ok(".. on a row that holds 64 items: refused inside one, done between two", a == -1000 && b && c == 1, why);
    /* the clock running, and Record on: every player on what the timeline holds after it */
    for (k = bad = 0, det = why, nd = sizeof why; k < 6; k++) {
        const int rec = k & 1, b2 = k < 2 ? 16 : k < 4 ? 36 : 56;      /* before the playhead, about at it, after it */
        int pos, want;
        bars_song();
        C(FC_ARR_LOOP, -1, -1, 0, 0, 0, 0);
        if (rec)
            C(FC_ARR_EDIT, 1, -1, 0, 6, 0, 0);
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 36, 0, 1, 0);
        if (rec)
            C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0), play(0.3);
        sp_take(&was), pos = Q.apos;
        q = bars_at(b2, 32), r = sp_round(&q, w, sizeof w), a = sp_bad(&was, 0x7ff, b2, 32, 0, 0, 0, 0, w, sizeof w), b = Q.apos == pos;
        play(0.3);
        i = m_arr_at(&P.t[1].tl, Q.apos), want = i < 0 ? -1 : P.t[1].arr[i].clip;
        if (r != (b2 < 48 ? 3 : 1) || a || !b || !Q.playing || Q.rec != rec || Q.tr[1].clip != want || Q.apos <= pos) {
            bad++, i = snprintf(det, nd, "%s at %d: rows %d, %d wrong, the playhead kept %d, plays %d (%d); %s; ", rec ? "recording" : "playing", b2, r, a, b, Q.tr[1].clip, want, w);
            det += i, nd -= (size_t)i;
        }
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    ok(".. while playing and while recording, before the playhead, at it and after it: the clock and Record go on, the playhead stays, the player on what is there now", !bad, why);
    /* REC_TL: bars put in behind the playhead's take move it; waiting, it waits for its own place */
    fresh();
    C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 32, 0, 1, 0), C(FC_REC_TL, 1, -1, 0, 0, 0, 0), play(0.5);
    C(FC_PAD, 1, -1, 60, 100, 0, 0), play(0.1), C(FC_PAD, 1, -1, 60, 0, 0, 0);
    a = q_rtl_clip(), q = bars_at(0, 16), r = fd_cmd_apply(&q, 0, 0, &R) ? R.result : -1000, play(0.3);
    b = item_of(1, 48, &c, &d), k = q_rtl_track();
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "rows %d; the take, clip %d, is at 48: %d, %d long, %d notes; still recording on %d (-1)", r, a, b, c, a >= 0 ? P.t[1].clip[a].nn : -1, k);
    ok(".. in front of notes being recorded onto the timeline: the take ends where it got to and goes later with its notes", r == 1 && a >= FD_NC && b == a && c == 16 && k == -1 && P.t[1].clip[a].nn == 1, why);
}
static void sp_hold(const int (*it)[2], int n)
{
    uint8_t b[5 * 32];
    const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 };
    int i, m = 0;
    for (i = 0; i < n; i++)
        m = put5(b, m, it[i][0], it[i][1]);
    fd_cmd_apply(&h, b, n * 5, &R);
}
static void test_room(void)
{
    static sp_song was;
    static const struct { const char *what; int it[4][2], n, base, span, b, d, all; uint32_t names; } T[] = {
        { "one item, its row", { { 1, 0 } }, 1, 0, 64, 32, 0, 0, 1u << 1 },
        { "one item, every row", { { 1, 0 } }, 1, 0, 64, 32, 0, 1, 1u << 1 },
        { "one with a clip of its own, a row down", { { 2, 16 } }, 1, 16, 32, 24, 1, 0, 1u << 2 },
        { "two rows, not whole bars", { { 1, 0 }, { 2, 16 } }, 2, 0, 64, 40, 0, 0, 3u << 1 },
        { "two rows a row down, every row", { { 1, 0 }, { 2, 16 } }, 2, 0, 64, 8, 1, 1, 3u << 1 },
        { "a return's onto the master", { { FD_NT, 40 } }, 1, 40, 16, 44, 2, 0, 1u << FD_NT },
        { "a return's onto return B, every row", { { FD_NT, 40 } }, 1, 40, 16, 0, 1, 1, 1u << FD_NT },
        { "one at the song's end", { { 2, 16 } }, 1, 16, 32, 64, 0, 1, 1u << 2 },
    };
    char why[1500] = "", *det = why, w[300] = "";
    size_t nd = sizeof why;
    int i, k, r, bad = 0, a, b, c, u0;
    fd_cmd q;
    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++)
        for (c = 0; c < 2; c++) {                       /* (c 1: cut first, so the clips of their own are only held) */
            uint32_t to = T[i].d >= 0 ? T[i].names << T[i].d : 0;
            static sp_song held;
            bars_song();
            C(FC_ARR_LOOP, -1, -1, 16, 32, 1, 0);
            sp_take(&held), sp_hold(T[i].it, T[i].n);
            if (c) {
                uint8_t bl[20];
                const fd_cmd out = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 2, 0, 0, 0 };
                int m = 0;
                for (k = 0; k < T[i].n; k++)
                    m = put5(bl, m, T[i].it[k][0], T[i].it[k][1]);
                fd_cmd_apply(&out, bl, m * 5, &R);
            }
            sp_take(&was);
            q = paste_at(T[i].b, T[i].d, T[i].all), r = sp_round(&q, w, sizeof w);
            k = sp_bad(&was, T[i].all ? 0x7ff : to, T[i].b, T[i].span, &held, T[i].base, T[i].names, T[i].d, w, sizeof w);
            a = !T[i].all ? sp_loop(16, 32) : T[i].b <= 16 ? sp_loop(16 + T[i].span, 32) : T[i].b < 48 ? sp_loop(16, 32 + T[i].span) : sp_loop(16, 32);
            if (r != T[i].n || k || !a || !tl_sound()) {
                bad++, k = snprintf(det, nd, "%s%s: %d laid, %d wrong, the loop %d for %d (%d), sound %d; %s %s; ", T[i].what, c ? ", cut" : "", r, k, (int)P.loop_a, (int)P.loop_n, a, tl_sound(), w, R.err);
                det += k, nd -= (size_t)k;
            }
        }
    ok("ARR_GROUP 6: what is held laid with room made for it, on its rows or on every one, the same rows or others, copied or cut: nothing lost, all later by whole bars, lanes too; with every row the loop along; one step of undo, exact", !bad, why);
    /* a held span that is not whole bars: rounded up; the gap after it stays empty */
    bars_song();
    C(FC_ARR_LAY, 5, -1, 3, 18, 0, 0), C(FC_ARR_LAY, 5, -1, 40, 4, 0, 0);
    { static const int it[1][2] = { { 5, 3 } }; sp_hold(it, 1); }
    q = paste_at(40, 0, 0), r = sp_round(&q, w, sizeof w), a = item_of(5, 40, &k, &c), b = item_of(5, 72, &c, &u0);
    snprintf(why, sizeof why, "%d laid; at 40 clip %d for %d (18); what was at 40 is at 72: clip %d", r, a, k, b);
    ok(".. eighteen sixteenths make room for two bars", r == 1 && a == 0 && k == 18 && b == 0 && c == 4, why);
    /* the refusals: nothing held, before bar 1, off the rows, another kind, neither 0 nor 1, no room for the pieces, past the end, the loop */
    {
        int no = 0;
        const char *say[9];
        int got[9];
        fresh(), q = paste_at(0, 0, 0), got[0] = sp_round(&q, w, sizeof w), say[0] = "No clips are copied", no += !!strcmp(R.err, say[0]);
        bars_song();
        { static const int it[1][2] = { { 1, 0 } }; sp_hold(it, 1); }
        q = paste_at(-1, 0, 0), got[1] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "An item cannot start before bar 1, or past the timeline's end");
        q = paste_at(0, 7, 0), got[2] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "Clips move between tracks, or between returns and master");
        q = paste_at(0, 0, 2), got[3] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "No such change to items");
        q = paste_at(0, 0, 0), q.v = NAN, got[4] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "No such change to items");
        C(FC_ARR_LAY, 6, -1, FD_ARR_END - 16, 16, 0, 0);
        q = paste_at(0, 0, 1), got[5] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "That does not fit on the timeline");
        q = paste_at(0, 0, 0), got[6] = sp_round(&q, w, sizeof w) == 1 ? -1000 : 0;      /* (that row is not of these: done) */
        C(FC_ARR_LOOP, -1, -1, 0, 999 * 16, 1, 0), C(FC_ARR_DEL, 6, -1, (FD_ARR_END - 16) / 16, 0, 0, 0);
        q = paste_at(8, 0, 1), got[7] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "That does not fit on the timeline");
        fresh();
        for (i = 0; i < FD_NARR - 1; i++)
            C(FC_ARR_LAY, 1, -1, 16 * i, 16, 0, 0);
        { static const int it[1][2] = { { 1, 0 } }; sp_hold(it, 1); }
        q = paste_at(24, 0, 0), got[8] = sp_round(&q, w, sizeof w), no += !!strcmp(R.err, "No room on the timeline: a track has 64 items");     /* (63, a piece more and the one laid) */
        a = sp_round(&(fd_cmd){ FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 6, 32, 0, 0 }, w, sizeof w);      /* (between two: the 64th) */
        for (i = bad = 0; i < 9; i++)
            bad += got[i] != -1000;
        snprintf(why, sizeof why, "%d %d %d %d %d %d %d %d %d; words wrong %d; the 64th item %d; %s", got[0], got[1], got[2], got[3], got[4], got[5], got[6], got[7], got[8], no, a, w);
        ok(".. refused whole, nothing changed: nothing held, before bar 1, off the rows, neither its rows nor every one, no room in the row, past the timeline's end, a loop too long", !bad && !no && a == 1, why);
    }
    /* room for clips of its own: one for the piece the split makes and one for what is laid */
    fresh();
    for (i = 0; i < 31; i++)
        C(FC_ARR_LAY, 1, -1, 32 * i, 32, 0, 0), C(FC_ARR_EDIT, 1, -1, 32 * i, 6, 0, 0);
    for (i = 0; i < 31; i++)
        C(FC_ARR_EDIT, 1, -1, 32 * i, 3, 32 * i + 16, 0);      /* 62 items, 62 clips of their own */
    { static const int it[1][2] = { { 1, 0 } }; sp_hold(it, 1); }
    u0 = P.t[1].na;
    q = paste_at(8, 0, 0), a = sp_round(&q, w, sizeof w), b = tl_sound(), k = P.t[1].na;      /* the two last: 64 */
    q = paste_at(16, 0, 0), c = sp_round(&q, w, sizeof w);
    snprintf(why, sizeof why, "%d items of their own; one more inside another: %d, then %d items, sound %d; the next %d (%s); %s", u0, a, k, b, c, R.err, w);
    ok(".. with 62 clips of its own on the row, the split's and the pasted one's are the last two; the next is refused", u0 == 62 && a == 1 && k == 64 && b && c == -1000, why);
    /* by chance: any song, any hold, any place; the same rule, and the project saved and opened again as it is */
    {
        int done_ = 0, no = 0, files = 0, sound = 1;
        g_gr = 720720u;
        for (i = bad = 0; i < 3000 && bad < 3; i++) {
            static sp_song held;
            static fd_project *other;
            int it[12][2], n = 0, h, t0 = 0, base = 1 << 30, top = 0, all = rnd(2), b2 = rnd(5) ? rnd(60) * 4 : rnd(400), dr = rnd(3) - 1;
            uint32_t names = 0, to = 0;
            const int strips = rnd(4) == 0;
            if (i % 30 == 0) {
                fresh();
                for (h = 0; h < 6; h++)
                    notes(h, h % 3, 1 + h);
                for (h = 0; h < 3; h++)
                    slock(h, 0, h, 0, 0.2f * (float)h), slock(h, 1, 2 * h, 0, 0.7f);
            }
            h = rnd(11);
            CX(FC_ARR_LAY, h, -1, -1, rnd(60) * 4, 4 + rnd(10) * 4, h < 8 ? h % 3 : rnd(2), 0);
            if (rnd(2))
                CX(FC_ARR_EDIT, h, -1, -1, rnd(60) * 4, 6, 0, 0);
            if (rnd(2))
                C(FC_ARR_LANE, h < 8 ? h : rnd(8), -1, 0, rnd(2) ? MX_LEVEL : MX_LMUTE, rnd(70) * 4, 0.1f * (float)rnd(11));
            C(FC_ARR_LOOP, -1, -1, rnd(60) * 4, rnd(4) ? 8 * rnd(12) : 0, 1, 0);
            if (rnd(3) == 0) {                          /* bars at a place */
                const int d = 1 + rnd(48), la = (int)P.loop_a, ln = (int)P.loop_n;
                sp_take(&was), q = bars_at(b2, d), r = sp_round(&q, w, sizeof w);
                if (r >= 0)
                    r = sp_bad(&was, 0x7ff, b2, d, 0, 0, 0, 0, w, sizeof w) || !sp_loop(la >= b2 ? la + d : la, la < b2 && la + ln > b2 ? ln + d : ln) ? -3000 : r;
            } else {
                for (h = strips ? 8 : 0; h < (strips ? 11 : 8); h++)
                    for (k = 0; k < m_tl(&P, h)->na && n < 12; k++)
                        if (rnd(4) == 0 && (int)m_tl(&P, h)->arr[k].at + m_tl(&P, h)->arr[k].len < SP_N) {
                            const fd_arr *q2 = &m_tl(&P, h)->arr[k];
                            it[n][0] = h, it[n++][1] = (int)q2->at, names |= 1u << h;
                            base = (int)q2->at < base ? (int)q2->at : base, top = (int)q2->at + q2->len > top ? (int)q2->at + q2->len : top;
                        }
                if (!n)
                    continue;
                sp_take(&held), memset(&was, 0, sizeof was);
                for (h = 0; h < n; h++) {               /* (what is held alone: the others of its rows are not) */
                    const fd_arr *q2 = &m_tl(&P, it[h][0])->arr[m_arr_at(m_tl(&P, it[h][0]), it[h][1])];
                    memcpy(&was.ev[it[h][0]][it[h][1]], &held.ev[it[h][0]][it[h][1]], 4u * q2->len);
                }
                held = was, sp_hold((const int (*)[2])it, n);
                sp_take(&was), t0 = (top - base + 15) / 16 * 16;
                for (h = 0; h < 11; h++)
                    if (names >> h & 1 && h + dr >= 0)
                        to |= 1u << (h + dr);
                q = paste_at(b2, dr, all), r = sp_round(&q, w, sizeof w);
                if (r >= 0)
                    r = r != n || sp_bad(&was, all ? 0x7ff : to, b2, t0, &held, base, names, dr, w, sizeof w) ? -3000 : r;
            }
            done_ += r >= 0, no += r == -1000, bad += r < -1000, sound &= tl_sound();
            if (r < -1000)
                k = snprintf(det = why, nd = sizeof why, "number %d, at %d, %d rows down, all %d: %d; %s", i, b2, dr, all, r, w);
            if (r >= 0 && i % 20 == 0) {                /* saved and opened */
                char *a1 = text(), *b1;
                size_t len = 0;
                other = other ? other : malloc(sizeof *other);
                if (st_from_text(other, a1, strlen(a1))) {
                    b1 = st_to_text(other, &len), files += same(a1, b1), bad += !same(a1, b1), free(b1);
                    if (!files)
                        snprintf(why, sizeof why, "opened again it is another");
                } else
                    bad++;
                free(a1);
            }
        }
        if (!bad)
            snprintf(why, sizeof why, "%d done, %d refused, %d saved and opened as they were", done_, no, files);
        ok(".. and ARR_BARS at a place, three thousand by chance: every sixteenth of every row and lane as it was or later, undo and redo exact, saved and opened again the same", !bad && sound && done_ > 1000 && files > 40, why);
    }
}
/* bars cut out at a place (803): every sixteenth of every row and lane as it was, those after the cut earlier; how far into its clip each one is counts within the clip's loop */
static void sp_mod(sp_song *s)
{
    int h, i, p;
    sp_take(s);
    for (h = 0; h < FD_NT + 3; h++)
        for (i = 0; i < m_tl(&P, h)->na; i++) {
            const fd_arr *q = &m_tl(&P, h)->arr[i];
            const fd_clip *k = &m_tclips(&P, h)[q->clip];
            const int round = (int)(q_loop_ticks(k) / FD_STEP);
            const uint32_t c = sp_clip(k);
            for (p = 0; p < q->len; p++)
                if ((int)q->at + p < SP_N)
                    s->ev[h][q->at + (uint32_t)p] = c + (uint32_t)((q->off + p) % round) * 2654435761u + 1u;
        }
}
static int sp_cut_bad(const sp_song *was, int a, int n, char *why, size_t cap)
{
    static sp_song now;
    int h, l, p, bad = 0;
    sp_mod(&now);
    for (h = 0; h < FD_NT + 3; h++)
        for (p = 0; p + n < SP_N; p++) {
            const int from = p < a ? p : p + n;
            if (now.ev[h][p] != was->ev[h][from] && ++bad == 1)
                snprintf(why, cap, "row %d at %d plays %08x, not %08x", h, p, now.ev[h][p], was->ev[h][from]);
            for (l = 0; l < 4; l++)
                if (fabsf(now.ln[h][l][p] - was->ln[h][l][from]) > 2e-4f && ++bad == 1)
                    snprintf(why, cap, "row %d's lane %d at %d holds %g, not %g", h, l, p, (double)now.ln[h][l][p], (double)was->ln[h][l][from]);
        }
    return bad;
}
static int cut_at(int x, int a, int n) { return x <= a ? x : x >= a + n ? x - n : a; }
static fd_cmd bars_out(int b, int d) { const fd_cmd k = { FC_ARR_BARS, 0, 0, -1, -1, -1, -1, 1, b, d, 0 }; return k; }
static void test_cut_place(void)
{
    static sp_song was;
    static const struct { int la, ln, b, d, a1, n1, on; const char *what; } L[] = {
        { 0, 0, 32, 16, 0, 0, 1, "no loop" }, { 0, 16, 32, 16, 0, 16, 1, "one before it" }, { 16, 16, 32, 16, 16, 16, 1, "one that ends there" }, { 48, 16, 32, 16, 32, 16, 1, "one that begins at its end" },
        { 64, 16, 32, 16, 48, 16, 1, "one after it" }, { 16, 48, 32, 16, 16, 32, 1, "one across all of it" }, { 16, 24, 32, 16, 16, 16, 1, "one that ends in it" }, { 40, 24, 32, 16, 32, 16, 1, "one that begins in it" },
        { 32, 16, 32, 16, 32, 0, 1, "the same bars" }, { 36, 8, 32, 16, 32, 0, 1, "one inside it" } };
    static const struct { int at, to; const char *what; } H[] = { { 20, 20, "before it" }, { 32, 32, "where it begins" }, { 40, 32, "in it" }, { 48, 32, "at its end" }, { 60, 44, "after it" } };
    char why[1500] = "", *det = why, w[300] = "";
    size_t nd = sizeof why;
    int i, k, r, bad = 0, a, b, c, d, e;
    fd_cmd q;
    for (i = 0; i < (int)(sizeof L / sizeof L[0]); i++) {
        bars_song();
        C(FC_ARR_LOOP, -1, -1, L[i].la, L[i].ln, 1, 0), C(FC_ARR_SEEK, -1, -1, 20, 0, 1, 0);
        sp_mod(&was);
        q = bars_out(L[i].b, L[i].d), r = fd_cmd_apply(&q, 0, 0, &R) ? R.result : -1000, k = sp_cut_bad(&was, L[i].b, L[i].d, w, sizeof w);
        a = sp_loop(L[i].a1, L[i].n1) && Q.apos == 20;
        UNDO();
        a = a && sp_loop(L[i].la, L[i].ln);             /* (undone, the loop is back as it was; redone, as the cut left it) */
        REDO();
        a = a && sp_loop(L[i].a1, L[i].n1);
        UNDO(), C(FC_ARR_LOOP, -1, -1, 8, 8, 1, 0), REDO();
        a = a && sp_loop(8, 8);                         /* (one set since is left alone) */
        if (r != 3 || k || !a) {
            bad++, k = snprintf(det, nd, "%s: rows %d, %d wrong, the loop %d for %d (%d for %d); %s; ", L[i].what, r, k, (int)P.loop_a, (int)P.loop_n, L[i].a1, L[i].n1, w);
            det += k, nd -= (size_t)k;
        }
    }
    ok("ARR_BARS cut at a place: every row and lane plays what it did, what lay after the cut earlier; the loop loses what of it was cut, comes earlier, or is off when all of it was; undone, it is as it was", !bad, why);
    /* the playhead: with what it stands on, standing and running */
    for (i = bad = 0, det = why, nd = sizeof why, *why = 0; i < 5; i++) {
        bars_song();
        C(FC_ARR_LOOP, -1, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, H[i].at, 0, 1, 0);
        q = bars_out(32, 16), fd_cmd_apply(&q, 0, 0, &R), a = Q.apos;
        UNDO();
        b = Q.apos;
        REDO();
        c = Q.apos;
        UNDO();
        C(FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0), play(0.05);
        d = Q.apos, fd_cmd_apply(&q, 0, 0, &R), e = Q.apos;
        play(0.13);
        k = m_arr_at(&P.t[1].tl, Q.apos), r = Q.playing && Q.tr[1].clip == (k < 0 ? -1 : P.t[1].arr[k].clip);
        k = Q.apos;
        UNDO();
        k = Q.apos - k, r = r && k == (d >= 32 ? 16 : 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        if (a != H[i].to || b != H[i].at || c != H[i].to || e != cut_at(d, 32, 16) || !r) {
            bad++, k = snprintf(det, nd, "%s: to %d (%d), undone %d (%d), redone %d; running from %d to %d, followed %d; ", H[i].what, a, H[i].to, b, H[i].at, c, d, e, r);
            det += k, nd -= (size_t)k;
        }
    }
    ok(".. the playhead goes with what it stands on, one in the cut to its place; the clock runs on; undone, it is back", !bad, why);
    /* what plays on as it would have is one; what would not is two: a condition that counts rounds, a cut of no whole round */
    bars_song();
    q = bars_out(16, 32), fd_cmd_apply(&q, 0, 0, &R), a = P.t[1].na;
    bars_song();
    q = bars_out(16, 8), fd_cmd_apply(&q, 0, 0, &R), b = P.t[1].na;
    bars_song();
    P.t[1].clip[0].t[0].cond = 1;
    q = bars_out(16, 16), fd_cmd_apply(&q, 0, 0, &R), c = P.t[1].na;
    bars_song();                                        /* .. bars put into it and cut out again: one, as it was */
    q = bars_at(24, 16), fd_cmd_apply(&q, 0, 0, &R), d = P.t[1].na;
    q = bars_out(24, 16), fd_cmd_apply(&q, 0, 0, &R), e = P.t[1].na;
    k = item_of(1, 0, &i, &r);
    snprintf(why, sizeof why, "two rounds out: %d item (1); half a round: %d (2); a condition that counts the rounds: %d (2); bars in and out again: %d then %d (2, 1), clip %d, %d long, %d in", a, b, c, d, e, k, i, r);
    ok(".. an item across the cut is one again where nothing heard changes, else its two pieces", a == 1 && b == 2 && c == 2 && d == 2 && e == 1 && k == 0 && i == 64 && r == 0, why);
    /* by chance */
    {
        int done_ = 0, no = 0, sound = 1;
        g_gr = 803803u;
        for (i = bad = 0; i < 2000 && bad < 3; i++) {
            int h, n, la, ln, a1, e1;
            if (i % 30 == 0) {
                fresh();
                for (h = 0; h < 6; h++)
                    notes(h, h % 3, 1 + h);
                for (h = 0; h < 3; h++)
                    slock(h, 0, h, 0, 0.2f * (float)h), slock(h, 1, 2 * h, 0, 0.7f);
            }
            h = rnd(11);
            CX(FC_ARR_LAY, h, -1, -1, rnd(60) * 4, 4 + rnd(20) * 4, h < 8 ? h % 3 : rnd(2), 0);
            if (rnd(2))
                CX(FC_ARR_EDIT, h, -1, -1, rnd(60) * 4, 6, 0, 0);
            if (rnd(2))
                C(FC_ARR_LANE, h < 8 ? h : rnd(8), -1, 0, rnd(2) ? MX_LEVEL : MX_LMUTE, rnd(70) * 4, 0.1f * (float)rnd(11));
            C(FC_ARR_LOOP, -1, -1, rnd(60) * 4, rnd(4) ? 8 * (1 + rnd(12)) : 0, 1, 0);
            if (rnd(3))
                continue;
            b = rnd(5) ? rnd(60) * 4 : rnd(300), n = rnd(2) ? 16 * (1 + rnd(3)) : 1 + rnd(48), la = (int)P.loop_a, ln = (int)P.loop_n;
            sp_mod(&was), q = bars_out(b, n), r = sp_round(&q, w, sizeof w);
            a1 = cut_at(la, b, n), e1 = cut_at(la + ln, b, n);
            if (r >= 0 && (sp_cut_bad(&was, b, n, w, sizeof w) || (int)P.loop_n != e1 - a1 || (ln && (int)P.loop_a != a1)))
                r = -3000;
            done_ += r >= 0, no += r == -1000, bad += r < -1000, sound &= tl_sound();
            if (r < -1000)
                snprintf(why, sizeof why, "number %d, %d out at %d: %d; the loop %d for %d was %d for %d; %s", i, n, b, r, (int)P.loop_a, (int)P.loop_n, la, ln, w);
        }
        if (!bad)
            snprintf(why, sizeof why, "%d done, %d refused", done_, no);
        ok(".. and by chance, two thousand rounds: every sixteenth of every row and lane as it was or earlier, the loop along, undo and redo exact", !bad && sound && done_ > 400, why);
    }
}
static void snds(char *out, size_t cap);
static void au_setup(void);
static int plays(int t, int c, const char *name);
static void test_room_sound(void)                       /* an audio item, onto another audio track with room made: its sound with it; a cut undone meanwhile */
{
    static char s0[8000], s1[8000];
    static const int one[1][2] = { { 3, 0 } }, two[2][2] = { { 3, 0 }, { 3, 32 } };
    char why[700], w[300] = "", *a0, *a1;
    int r, r2, c1, c2, c3, k, ex;
    fd_cmd q;
    au_setup();
    C(FC_AUDIO_CLIP, 3, 1, 0, 0, 0, 0);
    C(FC_ARR_PUT, 3, -1, 0, 1, 0, 0), C(FC_ARR_PUT, 3, -1, 2, 1, 1, 0);
    sp_hold(two, 2);
    snds(s0, sizeof s0), a0 = text();
    q = paste_at(16, 1, 1), r = fd_cmd_apply(&q, 0, 0, &R) ? R.result : -1000;
    k = P.t[4].na;
    c1 = k == 2 ? P.t[4].arr[m_arr_at(&P.t[4].tl, 16)].clip : 0, c2 = k == 2 ? P.t[4].arr[m_arr_at(&P.t[4].tl, 48)].clip : 0;
    ex = plays(4, c1, "TWO") && plays(4, c2, "ONE") && m_arr_at(&P.t[3].tl, 80) >= 0 && P.t[3].na == 2;
    UNDO();
    a1 = text(), snds(s1, sizeof s1);
    ex = ex && same(a0, a1) && same(s0, s1);
    REDO();
    ex = ex && plays(4, c1, "TWO") && plays(4, c2, "ONE");
    free(a0), free(a1);
    snprintf(why, sizeof why, "%d laid; track 5 holds %d, clips %d and %d; %d; \"%s\"", r, k, c1, c2, ex, R.err);
    ok("ARR_GROUP 6 with audio items a track down: their sounds with them, one step of undo, sounds and all", r == 2 && ex, why);
    q = paste_at(0, 2, 0), r2 = sp_round(&q, w, sizeof w);
    ok(".. onto a track of another kind: refused, nothing changed", r2 == -1000 && !strcmp(R.err, "Audio clips go on audio tracks, note clips on the others"), R.err);
    {   /* cut, the cut undone and the sound's place emptied of its clip: pasted, it plays the sound it had */
        const uint8_t bl[5] = { 3, 0, 0, 0, 0 };
        const fd_cmd out = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 2, 0, 0, 0 };
        au_setup();
        C(FC_AUDIO_CLIP, 3, 1, 0, 0, 0, 0), C(FC_ARR_PUT, 3, -1, 0, 1, 0, 0), C(FC_LAUNCH, 3, 1, 4, 0, 0, 0);      /* (another clip chosen: a chosen slot stays a clip, empty) */
        sp_hold(one, 1), fd_cmd_apply(&out, bl, 5, &R), C(FC_CLIP_OP, 3, 0, 0, 0, 0, 0), C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0);
        q = paste_at(32, 0, 0), r = fd_cmd_apply(&q, 0, 0, &R) ? R.result : -1000;
        k = m_arr_at(&P.t[3].tl, 32), c3 = k < 0 ? 0 : P.t[3].arr[k].clip;
        snprintf(why, sizeof why, "%d laid; clip %d plays %s; \"%s\"", r, c3, k < 0 || !P.t[3].clip[c3].au ? "nothing" : d_sample_name(3, P.t[3].clip[c3].au - 1), R.err);
        ok(".. an audio item cut, its clip deleted and unused sounds cleaned out, then pasted: a clip of its own with its sound", r == 1 && c3 >= FD_NC && plays(3, c3, "TWO"), why);
    }
}
/* 684: a value without end is no value: refused by the ramp and the lane's points before anything is cleared or kept */
static void test_points_finite(void)
{
    static const float BADV[3] = { INFINITY, -INFINITY, NAN };
    static fd_tline w0;
    char why[900], *det = why;
    size_t nd = sizeof why;
    int i, k, ln, r, u0, bad = 0, ex;
    const float zero = 0.0f;
    fresh();
    ln = C(FC_ARR_ALANE, 1, -1, 0, MX_LEVEL, 0, 0);
    for (i = 0; i < 4; i++)
        C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 16 * i, 0.25f * (float)i);
    w0 = P.t[1].tl, u0 = u_depth();
    for (i = 0; i < 3; i++)
        for (k = 0; k < 6; k++) {                       /* the end, bent and straight; the start, both; a point, by the lane and by the mixer's value */
            const fd_cmd p = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)(k == 5 ? -1 : ln), 0, k == 5 ? MX_PAN : 0, 24, BADV[i] };
            r = k < 2 ? ramp(1, ln, 8, 40, k ? 50 : 0, BADV[i], &zero, 0) : k < 4 ? ramp(1, ln, 8, 40, k == 3 ? 50 : 0, 0.5f, &BADV[i], 0) : fd_cmd_apply(&p, 0, 0, &R) ? R.result : -1000;
            ex = !memcmp(&w0, &P.t[1].tl, sizeof w0) && u_depth() == u0;
            if (r != -1000 || strcmp(R.err, "That is not a number") || !ex) {
                bad++;
                if (nd > 200)
                    r = snprintf(det, nd, "%s %f: result %d (-1000), nothing changed %d; ", k < 2 ? "a ramp to" : k < 4 ? "a ramp from" : "a point at", (double)BADV[i], r, ex), det += r, nd -= (size_t)r;
            }
            while (u_depth() > u0)
                UNDO();
        }
    ok("ARR_RAMP and ARR_LANE: an infinite value, or none, is refused before anything is cleared or kept for undo", !bad, bad ? why : "18 of 18 refused");
}
/* ARR_GROUP 0 with pad 1 (688): items moved, the first named given a start and a length of its own, in one step of undo */
static int shape(int by, int rows, int v, int len, const uint8_t *bl, int n)     /* 1 done, undone and redone exactly, one step; 0 refused, nothing changed; -1 wrong */
{
    const fd_cmd k = { FC_ARR_GROUP, 0, 0, -1, (int16_t)len, -1, 1, 0, by, rows, (float)v };
    char *before = text(), *after, *u, *rd;
    const int d0 = u_depth(), done = fd_cmd_apply(&k, bl, n * 5, &R), named = !done || R.result == n;
    int res;
    after = text();
    if (!done)
        return res = same(before, after) && u_depth() == d0 ? 0 : -1, free(before), free(after), res;
    UNDO();
    u = text();
    REDO();
    rd = text();
    res = same(before, u) && same(after, rd) && named ? 1 : -1;
    free(before), free(after), free(u), free(rd);
    return res;
}
static int heard(int t, int pos)                        /* what row t's timeline plays at a sixteenth: its clip, told by how many notes it has, and the step of its loop; -1 nothing */
{
    const fd_tline *tl = m_tl(&P, t);
    const int i = m_arr_at(tl, pos);
    const fd_clip *c = i < 0 ? 0 : &m_tclips(&P, t)[tl->arr[i].clip];
    return !c ? -1 : 1000 * (c->nn + c->nl) + (int)((tl->arr[i].off + pos - (int)tl->arr[i].at) % (q_loop_ticks(c) / FD_STEP));
}
static void shape_song(void)
{
    fresh();
    notes(1, 0, 1), notes(1, 1, 2), notes(1, 2, 3), notes(2, 0, 4);
    C(FC_ARR_LAY, 1, -1, 16, 64, 0, 0);                 /* track 2: the item, 16 to 80, and neighbours at 112 and 160 */
    C(FC_ARR_LAY, 1, -1, 112, 16, 1, 0);
    C(FC_ARR_LAY, 1, -1, 160, 16, 2, 0);
    C(FC_ARR_LAY, 2, -1, 112, 16, 0, 0);                /* and one on track 3 at 112 */
}
static void test_shape(void)
{
    static uint8_t bl[5 * 11 * FD_NARR];
    static int was[11][420], old[11][64][3];
    char why[900], *det;
    size_t nd;
    int n, x, l, o, l2, o2, a, b, i, p, bad, ex, did = 0, no = 0, over = 0, sound = 1;
    /* a neighbour only the full length would have covered, on the same row and another; both ends at once; one step */
    shape_song();
    n = put5(bl, 0, 1, 40);
    x = shape(64, 0, 80, 24, bl, n);                    /* moved to 80, 80 to 104 of it left: 112 is untouched, though 80 + 64 covers it */
    a = item_of(1, 80, &l, &o), b = item_of(1, 112, &l2, &o2);
    snprintf(why, sizeof why, "%d; from 80: clip %d, %d long, %d in; the neighbour at 112: clip %d, %d long, %d in; items %d", x, a, l, o, b, l2, o2, P.t[1].na);
    ok("ARR_GROUP 0 with pad 1: an item moved and made shorter at once, a neighbour only its old length would have covered untouched; one step of undo, exact", x == 1 && a == 0 && l == 24 && o == 0 && b == 1 && l2 == 16 && o2 == 0 && P.t[1].na == 3, why);
    shape_song();
    x = shape(64, 1, 80, 24, bl, n);
    a = item_of(2, 80, &l, &o), b = item_of(2, 112, &l2, &o2);
    snprintf(why, sizeof why, "%d; from 80: clip %d with %d notes, %d long; the neighbour at 112: clip %d, %d long; track 2 has %d items", x, a, a >= 0 ? P.t[2].clip[a].nn : -1, l, b, l2, P.t[1].na);
    ok(".. on another row the same: a clip of that row's own, its neighbour untouched", x == 1 && a >= FD_NC && P.t[2].clip[a].nn == 1 && l == 24 && b == 0 && l2 == 16 && P.t[1].na == 2 && tl_sound(), why);
    /* both ends set, the left one later and earlier: each sixteenth plays what the move alone gives it */
    for (i = 0, bad = 0, det = why, nd = sizeof why; i < 4; i++) {
        const int by = i == 3 ? 0 : 16, v = i == 0 ? 45 : i == 1 ? 21 : i == 2 ? 3 : 9, len = i == 0 ? 30 : i == 1 ? 80 : i == 2 ? 100 : 20;
        shape_song();
        C(FC_ARR_EDIT, 1, -1, 16, 2, 21, 0);            /* (its left edge brought in first, so it begins inside its clip) */
        x = shape(by, 0, v, len, bl, n);
        a = item_of(1, v, &l, &o);
        for (p = v, ex = 1; p < v + len; p++)           /* (its clip's step 0 was at sixteenth 16; the move carries it on) */
            ex &= heard(1, p) == 1000 + ((p - 16 - by) % 16 + 16) % 16;
        bad += !(x == 1 && a == 0 && l == len && ex);
        l = snprintf(det, nd, "by %d, %d for %d: %d, %d long, %d in, heard the same %d; ", by, v, len, x, l, o, ex);
        det += l, nd -= (size_t)l;
    }
    ok(".. both ends set at once, the left edge brought in or taken out before its clip's start: every sixteenth plays what it did", !bad, why);
    /* two chosen, the first named given a new shape: the other only moves; whichever of the two is named first */
    shape_song();
    n = put5(bl, 0, 1, 112), n = put5(bl, n, 1, 16), n = put5(bl, n, 2, 112);
    x = shape(32, 0, 140, 10, bl, n);
    a = item_of(1, 140, &l, &o), b = item_of(1, 48, &l2, &o2);
    p = item_of(2, 144, &i, &ex);
    snprintf(why, sizeof why, "%d; the first at 140: clip %d, %d long, %d in; the second at 48: clip %d, %d long; the third at 144: clip %d, %d long; the one at 160 left: %d", x, a, l, o, b, l2, p, i, heard(1, 160));
    ok(".. three chosen: the first named has the new shape, the others only move", x == 1 && a == 1 && l == 10 && o == 12 && b == 0 && l2 == 64 && p == 0 && i == 16 && heard(1, 160) == 3000 && P.t[1].na == 3, why);
    /* no move at all; and pad 0 as it was */
    shape_song();
    n = put5(bl, 0, 1, 16);
    x = shape(0, 0, 16, 200, bl, n);
    a = item_of(1, 16, &l, &o);
    ok(".. with no move: made longer in its place, over what lies there", x == 1 && a == 0 && l == 200 && P.t[1].na == 1, "");
    shape_song();
    {
        const fd_cmd k0 = { FC_ARR_GROUP, 0, 0, -1, 9, -1, 0, 0, 64, 0, 3.0f }, k1 = { FC_ARR_GROUP, 0, 0, -1, 9, -1, 1, 1, 200, 0, 3.0f };
        a = fd_cmd_apply(&k0, bl, 5, &R), b = item_of(1, 80, &l, &o);
        n = put5(bl, 0, 1, 80);
        x = fd_cmd_apply(&k1, bl, 5, &R), p = item_of(1, 280, &l2, &o2);
        snprintf(why, sizeof why, "pad 0: %d, clip %d, %d long; a copy with pad 1: %d, clip %d, %d long", a, b, l, x, p, l2);
        ok(".. pad 0, and every other op: as before, the start and the length not read", a && b == 0 && l == 64 && x && p == 0 && l2 == 64, why);
    }
    /* every refusal leaves the project byte for byte */
    shape_song();
    C(FC_TRACK_TYPE, 4, -1, TY_AUDIO, 0, 0, 0);
    for (i = 0; i < 64; i++)
        C(FC_ARR_LAY, 5, -1, 400 + i * 16, 16, 0, 0);
    for (i = 0; i < 64; i++)
        notes(5, 0, 1), C(FC_ARR_LAY, 5, -1, 400 + i * 16, 16, 0, 0);
    {
        static const struct { int by, rows, v, len; const char *w; } NO[] = {
            { 0, 0, 16, 0, "The item would have no length" }, { 0, 0, 16, -3, "The item would have no length" },
            { 0, 0, -1, 8, "An item cannot start before bar 1, or past the timeline's end" }, { 0, 0, FD_ARR_END + 1, 8, "An item cannot start before bar 1, or past the timeline's end" },
            { 0, 0, FD_ARR_END - 7, 8, "That does not fit on the timeline" }, { 0, 0, 0, 999 * 16 + 1, "That does not fit on the timeline" },
            { -17, 0, 16, 8, "An item cannot start before bar 1, or past the timeline's end" }, { 0, 7, 16, 8, "Clips move between tracks, or between returns and master" },
            { 0, 3, 16, 8, 0 }, { 0, 4, 16, 8, "No room on the timeline: a track has 64 items" }, { 16, 0, 100, 29, "Those clips would lie over each other" }, { 0, 0, 170, 100, "Those clips would lie over each other" } };
        static char said[300];
        const fd_cmd nan1 = { FC_ARR_GROUP, 0, 0, -1, 8, -1, 1, 0, 0, 0, NAN };
        char *t0, *t1;
        for (i = 0, bad = 0, said[0] = 0; i < (int)(sizeof NO / sizeof NO[0]); i++) {
            n = put5(bl, 0, 1, 16);
            if (i >= 10)
                n = put5(bl, n, 1, i == 10 ? 112 : 160);
            x = shape(NO[i].by, NO[i].rows, NO[i].v, NO[i].len, bl, n);
            if (x || !R.err[0] || (NO[i].w && strcmp(R.err, NO[i].w)))
                bad++, snprintf(said, sizeof said, "number %d: %d \"%s\"", i, x, R.err);
        }
        n = put5(bl, 0, 1, 90);                         /* (no item there) */
        bad += shape(0, 0, 16, 8, bl, n) != 0;
        n = put5(bl, 0, 1, 16), t0 = text(), a = u_depth();
        bad += fd_cmd_apply(&nan1, bl, 5, &R) != 0, t1 = text(), bad += !same(t0, t1) || u_depth() != a;
        free(t0), free(t1);
        ok(".. refused with nothing changed: no length, before the start, past the end, longer than 999 bars, off the rows, another kind of track, a full row, over another of them, no item, no number", !bad, bad ? said : "14 of 14");
    }
    /* by chance, on tracks and strips, one to a few named: undone and redone exactly; the first where it was put, the others where they were moved, what is heard kept; what lies under none of
     * them as it was, but for the part after them of an item they are laid into, which goes as under any lay */
    g_gr = 688;
    for (i = 0, bad = 0; i < 6000; i++) {
        const int h = rnd(4) == 0 ? FD_NT + rnd(3) : 1 + rnd(3), by = (rnd(21) - 8) * 4, dr = rnd(3) - 1, v = rnd(200), len = 1 + rnd(80);
        int m = 0, y, z, ends[11][64][3], ne[11] = { 0 };
        if (i % 50 == 0) {
            fresh();
            for (y = 0; y < 4; y++)
                for (z = 0; z < 3; z++)
                    notes(y + 1, z, 1 + y * 3 + z), slock(y % 3, z, z, 0, 0.3f), slock(y % 3, z, z + 4 * (y / 3), 0, 0.3f);
        }
        if (m_tl(&P, h)->na < 20)
            CX(FC_ARR_LAY, h, -1, -1, rnd(60) * 4, 4 + rnd(12) * 4, rnd(3), (float)rnd(16));
        for (y = 0; y < 11; y++)
            for (p = 0; p < 420; p++)
                was[y][p] = heard(y, p);
        m = 0;
        for (y = 0; y < 11; y++)
            for (z = 0; z < m_tl(&P, y)->na; z++) {
                const fd_arr q = m_tl(&P, y)->arr[z];
                if ((y < 8) == (h < 8) && rnd(4) == 0) {
                    old[0][m][0] = y, old[0][m][1] = (int)q.at, old[0][m][2] = q.len;
                    m = put5(bl, m, y, (int)q.at);
                }
                if (m > 60)
                    break;
            }
        if (!m)
            continue;
        x = shape(by, dr, v, len, bl, m);
        did += x == 1, no += x == 0, bad += x < 0, over += x == 0 && !strcmp(R.err, "Those clips would lie over each other");
        sound &= tl_sound();
        if (x != 1)
            continue;
        for (z = 0; z < m; z++) {                       /* each named one where it now lies, and what it plays there */
            const int t = old[0][z][0] + dr, s = z ? old[0][z][1] + by : v, e = s + (z ? old[0][z][2] : len);
            ends[t][ne[t]][0] = s, ends[t][ne[t]++][1] = e;
            for (p = s; p < e && p < 420; p++) {
                const int from = p - by, w = from >= 0 && from < 420 && from >= old[0][z][1] && from < old[0][z][1] + old[0][z][2] ? was[old[0][z][0]][from] : -2;
                if (heard(t, p) < 0 || (w != -2 && heard(t, p) != w)) {
                    bad++;
                    break;
                }
            }
            a = m_arr_at(m_tl(&P, t), s);
            bad += a < 0 || (int)m_tl(&P, t)->arr[a].at != s || m_tl(&P, t)->arr[a].len != e - s;
        }
        for (y = 0; y < 11; y++)
            for (p = 0; p < 420; p++) {
                int under = 0, after = 0, named = 0;
                for (z = 0; z < ne[y]; z++)
                    under |= p >= ends[y][z][0] && p < ends[y][z][1], after |= p >= ends[y][z][1];
                for (z = 0; z < m; z++)
                    named |= old[0][z][0] == y && p >= old[0][z][1] && p < old[0][z][1] + old[0][z][2];
                if (!under && heard(y, p) != (named ? -1 : was[y][p]) && !(after && heard(y, p) == -1)) {
                    bad++;
                    break;
                }
            }
    }
    snprintf(why, sizeof why, "%d done, %d refused (%d of them over each other), %d wrong; timelines %s", did, no, over, bad, sound ? "sound" : "BROKEN");
    ok(".. six thousand by chance, tracks and strips: each where it was put with what it played, the rest untouched, undo and redo exact, a refusal changes nothing", !bad && sound && did > 1500 && no > 200 && over > 20, why);
}
static void test_touch(void)
{
    char why[400];
    int a, b, i, fx, lane, d0, nl0, before, inside, after;
    uint32_t ii;
    (void)d0;
    /* the setting: the project's, saved, no step of undo */
    fresh();
    a = C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);
    {
        char *t1 = text();
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        snprintf(why, sizeof why, "result %d; read back %d; journal %d", a, P.rlanes, u_depth());
        ok("REC_LANES: the project's knob moves into the lanes, saved with it, no step of undo", a == 1 && P.rlanes == 1 && strstr(t1, "\"rlanes\":1") && u_depth() == 0, why);
        free(t1);
    }
    /* TIME (610): beats or seconds, the project's, saved only when seconds, no step of undo; a file from before reads as beats */
    fresh();
    {
        char *t0 = text(), *t1;
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        int was, keep, back, wrong;
        was = C(FC_TIME_SHOW, -1, -1, -1, 0, 0, 0);
        a = C(FC_TIME_SHOW, -1, -1, 1, 0, 0, 0);
        keep = C(FC_TIME_SHOW, -1, -1, -1, 0, 0, 0);
        wrong = C(FC_TIME_SHOW, -1, -1, 2, 0, 0, 0);
        t1 = text();
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        b = P.tsec;
        fd_cmd_apply(&ld, (const uint8_t *)t0, (int)strlen(t0), &rr);
        back = P.tsec;
        snprintf(why, sizeof why, "new %d; set %d; asked %d; 2 %d; read back %d; journal %d; a file without it %d (it says tsec: %d)", was, a, keep, wrong, b, u_depth(), back, strstr(t0, "tsec") != 0);
        ok("TIME_SHOW: seconds or beats, the project's, saved with it only when seconds, no step of undo; a file from before reads as beats",
           was == 0 && a == 1 && keep == 1 && wrong == -1000 && b == 1 && strstr(t1, "\"tsec\":1") && !strstr(t0, "tsec") && u_depth() == 0 && back == 0, why);
        free(t0), free(t1);
    }
    /* a value turned and held on a track that follows its arrangement: its lane, a point each sixteenth, no lock; by Touch; one step of undo */
    fresh();
    notes(1, 0, 16);
    fx = C(FC_INSERT_ADD, 1, -1, -1, IN_FILTER, 0, 0);
    ii = P.t[1].id_ins[fx];
    C(FC_ARR_PUT, 1, -1, 0, 8, 0, 0);
    C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);
    lane = C(FC_ARR_ALANE, 1, -1, 0, 0, (int)ii, 0);
    for (i = 0; i < 64; i += 4) {                       /* points there already, every fourth sixteenth of four bars */
        const fd_cmd k = { FC_ARR_LANE, FD_CF_CONT, 0, 1, -1, -1, (int16_t)lane, 0, 0, i, 0.9f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    nl0 = P.t[1].clip[0].nl;
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(2.05);                                         /* (into the second bar) */
    d0 = u_depth();
    {
        char *pre = text();
        int p0, p1;
        p0 = Q.apos;
    touch(1, DV_INS1 + fx, 0, 1);
    a = kturn(1, DV_INS1 + fx, 0, 0.2f);
    play(1.0);                                          /* held half a bar */
    kturn(1, DV_INS1 + fx, 0, 0.3f);
    play(0.5);
    p1 = Q.apos;
    C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0);             /* let go */
    play(1.0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    before = inside = after = 0;
    for (i = 0; i < P.t[1].napt; i++) {
        const fd_apt *q = &P.t[1].apt[i];
        if (q->lane != lane)
            continue;
        if (q->pos < p0) before += q->v > 0.85f;
        else if (q->pos <= p1) inside += q->v < 0.35f;
        else after += q->v > 0.85f;
    }
    snprintf(why, sizeof why, "turned: %d; the clip's locks %d (were %d); held from sixteenth %d to %d; the lane's points before at 0.9: %d of %d; in the take at the hand's: %d of %d; after it at 0.9: %d of %d",
             a, P.t[1].clip[0].nl, nl0, p0, p1, before, (p0 + 3) / 4, inside, p1 - p0 + 1, after, 16 - (p1 + 4) / 4);
    ok("into the lanes, held and turned: a point each sixteenth where the playhead is, the points it passed replaced (Touch); after the let-go the lane plays what it had; no lock",
       a && P.t[1].clip[0].nl == nl0 && before == (p0 + 3) / 4 && inside == p1 - p0 + 1 && after == 16 - (p1 + 4) / 4, why);
    UNDO();
    {
        char *un = text();
        for (i = 0, b = 0; i < P.t[1].napt; i++)
            b += P.t[1].apt[i].lane == lane && P.t[1].apt[i].v < 0.5f;
        snprintf(why, sizeof why, "after one undo: the hand's points %d, points %d, as before the take %d", b, P.t[1].napt, same(un, pre));
        if (!same(un, pre)) {
            size_t at = 0;
            while (un[at] && un[at] == pre[at]) at++;
            snprintf(why + strlen(why), sizeof why - strlen(why), " (part at %zu: %.60s | %.60s)", at, un + (at > 20 ? at - 20 : 0), pre + (at > 20 ? at - 20 : 0));
        }
        ok("a take is one step of undo: its undo takes its points out and gives back the ones it replaced", b == 0 && P.t[1].napt == 16 && same(un, pre), why);
        free(un), free(pre);
    }
    }
    /* a pad's routing goes into its own lane; what no lane can be of, held and turned, makes none and moves nothing of the mixer (811): each was taken for the
     * mixer's value of the same number, so a MIDI effect's knob touched drew a flat line in the track's LEVEL, PAN or SEND */
    fresh();
    C(FC_TRACK_TYPE, 1, -1, TY_KIT, 0, 0, 0);
    C(FC_NOTE_PUT, 1, 0, 0, 36, 100, 24);
    fx = C(FC_MIDI_FX, 1, -1, 0, 0, 1, 0);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(0.2);
    for (i = 0; i < 3; i++)
        touch(1, DV_MFX1, i, 1), touch(1, DV_MOD1, i, 1), touch(1, DV_ALL, i, 1);
    play(0.3);
    b = P.t[1].tl.nal;
    ii = P.t[1].slot[0].sid;
    const float was = P.t[1].slot[0].strip[PS_PITCH];
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, -1, -1, PS_PITCH, -1, (int32_t)ii, 5.0f };
        a = fd_cmd_apply(&k, 0, 0, &R);
    }
    play(0.5);
    lane = m_al_find(&P.t[1].tl, ii, PS_PITCH);
    nl0 = P.t[1].tl.nal;
    C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0);
    for (i = 0, inside = 0; i < P.t[1].tl.napt; i++)
        inside += P.t[1].tl.apt[i].lane == lane && fabsf(P.t[1].tl.apt[i].v - 5.0f) < 1e-6f;
    snprintf(why, sizeof why, "lanes after the touches %d; the pad's PITCH turned: %d, its lane %d of %d with %d points; let go it stands at %.2f (it stood at %.2f); the clip's locks %d", b, a, lane, nl0, inside, (double)P.t[1].slot[0].strip[PS_PITCH], (double)was, P.t[1].clip[0].nl);
    ok("into the lanes, a pad's routing into its own; a MIDI effect's, a modulator's and a pad's by its place into none, the mixer's least of all", b == 0 && a && lane == 0 && nl0 == 1 && inside >= 4 && P.t[1].slot[0].strip[PS_PITCH] == was && was != 5.0f && !P.t[1].clip[0].nl, why);
    /* a value of the mixer turned with no lane: its lane made and shown */
    fresh();
    notes(2, 0, 16);
    C(FC_ARR_PUT, 2, -1, 0, 4, 0, 0);
    C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(0.2);
    kturn(2, DV_MIX, MX_PAN, 0.1f);
    play(0.5);
    C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    lane = m_al_find(&P.t[2].tl, 0, MX_PAN);
    snprintf(why, sizeof why, "the PAN lane %d, shown %d, points %d", lane, lane >= 0 ? P.t[2].al[lane].show : -1, P.t[2].napt);
    ok("a mixer's value turned into the lanes: its lane made, shown, and written", lane >= 0 && P.t[2].al[lane].show && P.t[2].napt >= 3, why);
    /* a track that plays its session records locks into its clip, as today; into the clips, the same */
    fresh();
    notes(1, 0, 16);
    fx = C(FC_INSERT_ADD, 1, -1, -1, IN_FILTER, 0, 0);
    C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0);
    play(0.2);
    kturn(1, DV_INS1 + fx, 0, 0.2f);
    play(0.3);
    C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "on its session: locks %d, lanes %d", P.t[1].clip[0].nl, P.t[1].nal);
    ok("a track on its session records its knob moves as locks into its clip, as before", P.t[1].clip[0].nl >= 1 && P.t[1].nal == 0, why);
    /* ARR_SPAN: a lane's points over a span taken out, one step of undo, exact; a lane it has not, refused */
    fresh();
    for (i = 0; i < 32; i += 2)
        C(FC_ARR_LANE, 3, -1, 0, MX_LEVEL, i, 0.5f);
    {
        const fd_cmd k = { FC_ARR_SPAN, 0, 0, 3, -1, -1, 0, 8, 0, 16, 0 };
        char *b0 = text(), *a0, *u, *rd;
        fd_reply rr;
        const int dd = u_depth();
        fd_cmd_apply(&k, 0, 0, &rr);
        a0 = text();
        UNDO(), u = text(), REDO(), rd = text();
        snprintf(why, sizeof why, "taken out %d, left %d; undo %s, redo %s", rr.result, P.t[3].napt, same(u, b0) ? "exact" : "DIFFERS", same(rd, a0) ? "exact" : "DIFFERS");
        (void)dd;
        ok("ARR_SPAN: a lane's points from a up to d taken out, one step of undo, exact", rr.result == 4 && P.t[3].napt == 12 && same(u, b0) && same(rd, a0), why);
        free(b0), free(a0), free(u), free(rd);
    }
    {
        const fd_cmd k = { FC_ARR_SPAN, 0, 0, 3, -1, -1, 5, 0, 0, 16, 0 };
        fd_reply rr;
        char *b0 = text(), *a0;
        const int r1 = fd_cmd_apply(&k, 0, 0, &rr);
        a0 = text();
        ok("ARR_SPAN of a lane the track has not: refused, nothing changed", !r1 && same(a0, b0), rr.err);
        free(b0), free(a0);
    }
}

/* ------------------------------------------------------------------ lanes on a track's effects are heard (answer 9's order; audit 519) */
static double rms_of(double seconds)                    /* the engine's output, its loudness over that long */
{
    long i, j, n = 0;
    double sum = 0;
    for (i = 0; i < (long)(seconds * FD_SR / 128); i++) {
        const float *f = w_render(128);
        for (j = 0; j < 256; j++, n++)
            sum += (double)f[j] * f[j];
    }
    return n ? sqrt(sum / (double)n) : 0;
}
static void heard_setup(int *fx, uint32_t *ii)
{
    int i;
    fresh();
    for (i = 0; i < 16; i++)
        C(FC_NOTE_TOGGLE, 1, 0, i, 72, 0, 0);
    *fx = C(FC_INSERT_ADD, 1, -1, -1, IN_FILTER, 0, 0);
    *ii = P.t[1].id_ins[*fx];
    {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, DV_INS1, -1, 0, -2, 0, 0.95f };     /* the filter's knob wide open */
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    C(FC_TRACK_SOLO, 1, -1, 1, 0, 0, 0);
}
static void test_heard(void)
{
    char why[400];
    int fx, lane, s;
    uint32_t ii;
    double knob, tl, clipl, both;
    /* the knob alone */
    heard_setup(&fx, &ii);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3);
    knob = rms_of(1.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a timeline lane holding the filter nearly shut, while the track follows its arrangement */
    heard_setup(&fx, &ii);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    lane = C(FC_ARR_ALANE, 1, -1, 0, 0, (int)ii, 0);
    {
        const fd_cmd k = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)lane, 0, 0, 0, 0.02f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3);
    tl = rms_of(1.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* a clip's own lane (its locks played by themselves) holding it nearly shut, the track on its session */
    heard_setup(&fx, &ii);
    for (s = 0; s < 16; s += 8) {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 0, -1, -1, 0, s, (int32_t)ii, 0.02f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    C(FC_LANE_MODE, 1, 0, 0, LANE_GLIDE, (int)ii, 0);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3);
    clipl = rms_of(1.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* both: the clip's own lane (shut) over the timeline's (open) */
    heard_setup(&fx, &ii);
    for (s = 0; s < 16; s += 8) {
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, 0, -1, -1, 0, s, (int32_t)ii, 0.02f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    C(FC_LANE_MODE, 1, 0, 0, LANE_GLIDE, (int)ii, 0);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    lane = C(FC_ARR_ALANE, 1, -1, 0, 0, (int)ii, 0);
    {
        const fd_cmd k = { FC_ARR_LANE, 0, 0, 1, -1, -1, (int16_t)lane, 0, 0, 0, 0.95f };
        fd_reply rr;
        fd_cmd_apply(&k, 0, 0, &rr);
    }
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3);
    both = rms_of(1.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "the loudness: the knob open %.4f; a timeline lane shutting it %.4f; a clip's own lane shutting it %.4f; the clip's (shut) over the timeline's (open) %.4f",
             knob, tl, clipl, both);
    ok("a timeline lane on an effect's value is heard: the filter it shuts makes the track quieter", knob > 0.001 && tl < 0.5 * knob, why);
    ok("a clip's own lane on an effect's value is heard (it was not: 516's finding)", clipl < 0.5 * knob, why);
    ok("a clip's own lane wins over the timeline's lane of the same value", both < 0.5 * knob, why);
}

/* ------------------------------------------------------------------ answers 14 and 15: clip-fuzz's seeds 47, 196 and 171 as pins (audit 519) */
static void test_pins519(void)
{
    char why[400];
    int a, b;
    /* seed 47: a following track whose timeline an undo changed plays what the timeline holds at once, not an own clip the undo let go */
    fresh();
    notes(1, 0, 4);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);                    /* answer 6: its item plays own clip 17 */
    play(0.3);
    a = Q.tr[1].clip;
    UNDO();
    snprintf(why, sizeof why, "after the delete it plays %d; after the undo: plays %d, waits %d, own clip 17 used %d", a, Q.tr[1].clip, Q.tr[1].queued, used(1, FD_NC));
    ok("seed 47 (answer 14): an undo that gives a following track's item its session clip again sets its player to it at once", a == FD_NC
       && (Q.tr[1].queued == 0 || (Q.tr[1].clip == 0 && Q.tr[1].queued == -1)), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* seed 196: a redo that empties the clip a track plays with nothing waiting stops it at its launch time */
    fresh();
    notes(1, 0, 4);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    UNDO();
    REDO();
    a = Q.tr[1].clip, b = Q.tr[1].queued;
    snprintf(why, sizeof why, "after the redo: plays %d (used %d), waits %d", a, a >= 0 ? used(1, a) : -1, b);
    ok("seed 196 (answer 15): after an undo and a redo a track never plays an emptied clip with nothing waiting: it stops at its launch time", !(a >= 0 && !used(1, a) && b == -1), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* seed 171: a clip moved within its track while it records a new clip: the chosen clip the recording gives back follows it */
    fresh();
    notes(1, 0, 4);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_REC_CLIP, 1, 5, 0, 0, 0, 0);                   /* (waits for the bar: nothing recorded yet) */
    C(FC_CLIP_MOVE, 1, 0, 1, 3, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "the chosen clip after the recording ends before it began: %d (the clip moved to 4), slot 1 used %d", P.t[1].clip_sel + 1, used(1, 0));
    ok("seed 171 (answer 15): the chosen clip a recording gives back follows a clip moved within its track", P.t[1].clip_sel == 3, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* seed 911: a recording withdrawn gives back nothing waiting while its track plays a clip a move emptied meanwhile: the track stops */
    fresh();
    notes(1, 0, 4), notes(2, 0, 1);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    C(FC_REC_CLIP, 1, 5, 0, 0, 0, 0);                   /* (to its session; waits for the bar) */
    C(FC_CLIP_MOVE, 1, 0, 2, 3, 0, 0);                  /* the clip it plays moved to another track */
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);                   /* the recording withdrawn before it began */
    a = Q.tr[1].clip, b = Q.tr[1].queued;
    snprintf(why, sizeof why, "plays %d (used %d), waits %d", a, a >= 0 ? used(1, a) : -1, b);
    ok("seed 911: a recording withdrawn leaves no track on an emptied clip with nothing waiting: it stops at its launch time", !(a >= 0 && !used(1, a) && b == -1), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    fresh();                                            /* .. and as clip-fuzz met it: the recording ended by a row pasted over its slot */
    notes(1, 0, 4), notes(2, 0, 1);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.1);
    C(FC_REC_CLIP, 1, 5, 0, 0, 0, 0);
    C(FC_CLIP_MOVE, 1, 0, 2, 3, 0, 0);
    C(FC_SCENE_OP, -1, -1, 15, 0, 0, 0);                /* (row 16, empty, copied and pasted over row 6) */
    C(FC_SCENE_OP, -1, -1, 5, 1, 0, 0);
    a = Q.tr[1].clip, b = Q.tr[1].queued;
    snprintf(why, sizeof why, "plays %d (used %d), waits %d (used %d)", a, a >= 0 ? used(1, a) : -1, b, b >= 0 ? used(1, b) : -1);
    ok("seed 911: .. ended by a row's paste, it gives back no wait on the clip that left", !(a >= 0 && !used(1, a) && b == -1) && !(b >= 0 && !used(1, b)), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    {   /* seed 253: a recording withdrawn before it began, its slot laid on the timeline meanwhile: the slot stays a clip, empty (520) */
        int i, bad = 0;
        fresh();
        notes(1, 0, 4);
        C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_REC_CLIP, 1, 6, 0, 0, 0, 0);
        CX(FC_ARR_LAY, 1, -1, -1, 112, 16, 6, 0);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        for (i = 0; i < P.t[1].na; i++)
            bad += !used(1, P.t[1].arr[i].clip);
        snprintf(why, sizeof why, "items %d, naming an unused clip %d; slot 7 used %d, %d notes", P.t[1].na, bad, used(1, 6), nn(1, 6));
        ok("seed 253: a recording withdrawn before it began leaves a slot that timeline items play a clip, empty", P.t[1].na == 1 && !bad && used(1, 6) && nn(1, 6) == 0, why);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    /* seeds 427, 701: LINK to a session slot a row pasted over emptied is refused, nothing changed (a strip's here) */
    fresh();
    slock(2, 2, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT + 2, -1, -1, 16, 16, 2, 0);
    CX(FC_ARR_EDIT, FD_NT + 2, -1, -1, 16, 6, 0, 0);
    C(FC_SCENE_OP, -1, -1, 0, 0, 0, 0);                 /* row 1 (empty) copied, pasted over row 3 */
    C(FC_SCENE_OP, -1, -1, 2, 1, 0, 0);
    ok("seeds 427, 701: LINK to a slot a row's paste emptied is refused, nothing changed", !P.sclip[2][2].used && refused(FC_ARR_EDIT, FD_NT + 2, -1, 16, 7, "Its session clip is gone: there is nothing to link it to", why, sizeof why), why);
}

/* ------------------------------------------------------------------ answer 17: a strip's timeline-only clip chosen, to be edited (audit 519) */
static void test_sclip_own(void)
{
    char why[400];
    int own, a, b, pl;
    fresh();
    slock(0, 2, 0, 0, 0.3f);
    CX(FC_ARR_LAY, FD_NT, -1, -1, 0, 16, 2, 0);
    own = CX(FC_ARR_EDIT, FD_NT, -1, -1, 0, 6, 0, 0);    /* the item made its own: return A's clip 17 */
    pl = Q.sx[0].clip;
    a = C(FC_SCLIP, -1, -1, 0, 2, own, 0) != -1000;
    b = C(FC_SCLIP, -1, -1, 0, 3, 8, 0) != -1000;      /* its length, as the chosen clip's */
    snprintf(why, sizeof why, "own clip %d; chosen %d (ssel %d); length 8: %d (clip 17's length %d); the strip's player %d (was %d)", own, a, P.ssel[0], b, P.sclip[0][FD_NC].len, Q.sx[0].clip, pl);
    ok("SCLIP 2 chooses a strip's timeline-only clip, its ops then edit that clip, and its player keeps its session clip", own == FD_NC && a && P.ssel[0] == FD_NC && b
       && P.sclip[0][FD_NC].len == 8 && Q.sx[0].clip == pl, why);
    {
        const fd_cmd k = { FC_SCLIP, 0, 0, -1, -1, -1, -1, 0, 2, FD_NC + 5, 0 };
        fd_reply rr;
        char *b0 = text(), *a0;
        const int r1 = fd_cmd_apply(&k, 0, 0, &rr);
        a0 = text();
        ok("SCLIP 2 of a timeline-only slot that holds no clip: refused, nothing changed", !r1 && same(a0, b0) && !strcmp(rr.err, "No such clip"), rr.err);
        free(a0), free(b0);
    }
    {
        char *t1 = text();
        fd_reply rr;
        const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        fd_cmd_apply(&ld, (const uint8_t *)t1, (int)strlen(t1), &rr);
        snprintf(why, sizeof why, "read back: return A's chosen clip %d; its player %d", P.ssel[0] + 1, Q.sx[0].clip);
        ok("a strip's chosen timeline-only clip is saved and read back; opened, its player plays a session clip", P.ssel[0] == FD_NC && Q.sx[0].clip >= -1 && Q.sx[0].clip < FD_NC, why);
        free(t1);
    }
}

/* ------------------------------------------------------------------ 532: crop to the loop (CLIP_OP 4), the loop into a new clip (5) */
static uint32_t g_rng = 12345;
static int rn(int n) { g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5; return (int)(g_rng % (uint32_t)n); }
static fd_bk g_ev0[4096], g_ev1[4096];
/* a random clip c of track t: notes anywhere in its 256 steps (micro-offsets, lengths, conditions, ratchets, mutes), locks, a loop from any step */
static void crop_clip(int t, int c, int feel_ok)
{
    fd_clip *const q = &P.t[t].clip[c];
    const int kit = P.t[t].type == TY_KIT;
    int i, n = 1 + rn(60), start, len;
    m_clip_init(q);
    q->used = 1, q->speed = (uint8_t)(2 + rn(5)), q->dir = (uint8_t)rn(3), q->feel = (uint8_t)(feel_ok && !rn(4));
    snprintf(q->name, sizeof q->name, "SRC");
    for (i = 0; i < n; i++) {
        const int st = rn(FD_NS), at = m_note_add(q, st, kit ? 36 + rn(8) : 48 + rn(24), 1 + rn(127), 1 + rn(4 * FD_SUB), rn(47) - 23);
        if (at >= 0 && !rn(5))
            q->n[at].cond = (uint8_t)(1 + rn(9));       /* (a cycle's condition: the same each run) */
        if (at >= 0 && !rn(6))
            q->n[at].nrt = (uint8_t)rn(3);
    }
    for (i = 0; i < 12; i++)
        m_lock_set(q, rn(FD_NS), P.t[t].id_src, rn(4), (float)rn(100) / 100.f);
    for (i = 0; i < 6; i++) {
        const int st = rn(FD_NS);
        q->t[st].cond = (uint8_t)rn(4), q->t[st].ratch = (uint8_t)(1 + rn(3)), q->t[st].flags = (uint8_t)(rn(5) ? 0 : TF_MUTE);
    }
    start = rn(4) ? rn(FD_NS) : 16 * rn(16);
    if (q->feel)
        start -= start % 4;                             /* (triplet feel crops only from a beat: answer 9) */
    len = 1 + rn(FD_NS - start);
    if (rn(2) && len > 48)
        len = 1 + rn(48);
    q->la = (uint16_t)(start / 16), q->lo = (uint8_t)(start % 16), q->len = (uint16_t)len;
    q->pages = (uint16_t)((start + len + 15) / 16 + rn(3));
    m_clip_bound(q);
}
static int bake_same(int t, int c0, int c1, char *why, size_t nwhy)
{
    const int a = q_bake(t, c0, 8, g_ev0, 4096), b = q_bake(t, c1, 8, g_ev1, 4096);
    int i;
    for (i = 0; i < a && i < b; i++)
        if (g_ev0[i].tick != g_ev1[i].tick || g_ev0[i].pitch != g_ev1[i].pitch || g_ev0[i].vel != g_ev1[i].vel || g_ev0[i].len != g_ev1[i].len)
            break;
    if (a == b && i == a)
        return 1;
    snprintf(why, nwhy, "%d and %d note events; the first that differs, %d: tick %lld pitch %d against tick %lld pitch %d", a, b, i,
             i < a ? (long long)g_ev0[i].tick : -1LL, i < a ? g_ev0[i].pitch : -1, i < b ? (long long)g_ev1[i].tick : -1LL, i < b ? g_ev1[i].pitch : -1);
    return 0;
}
static void test_crop(void)
{
    static fd_clip orig, made;
    char why[300] = "";
    int i, t, bad = 0, runs = 0, refused = 0, notes_heard = 0, own = 0;
    /* the invariant: the cropped clip played from its start gives the note events the original's loop gave, at the same ticks; op 5's clip is
       op 4's result, with its slot's own name; the source of op 5 unchanged */
    fresh();
    C(FC_TRACK_TYPE, 0, -1, 0, 0, 0, 0);
    C(FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0);
    C(FC_SEQ_TYPE, 1, -1, 1, 0, 0, 0);                  /* a kit under LANES: lanes with a length of their own stay as they are (answer 9) */
    for (i = 0; i < 400 && !bad; i++) {
        t = i % 2;
        crop_clip(t, 2, 1);
        if (t == 1 && rn(2)) {                          /* own lengths for a lane or two */
            P.t[t].clip[2].lane[rn(8)].len = (uint8_t)(1 + rn(FD_LANE_MAX));
            P.t[t].clip[2].lane[rn(8)].len = (uint8_t)(1 + rn(FD_LANE_MAX));
            own++;
        }
        m_clip_init(&P.t[t].clip[9]);
        m_clip_init(&P.t[t].clip[3]);
        P.t[t].clip[3] = P.t[t].clip[2];                /* (the original's copy, played beside the cropped one) */
        orig = P.t[t].clip[2];
        if (C(FC_CLIP_OP, t, 9, 5, 0, 0, 0) != -1000 || C(FC_CLIP_OP, t, 2, 5, 9, 0, 0) == -1000) {
            snprintf(why, sizeof why, "run %d: the loop into a new clip refused: %s", i, R.err), bad = 1;
            break;
        }
        made = P.t[t].clip[9];
        if (memcmp(&orig, &P.t[t].clip[2], sizeof orig)) {
            snprintf(why, sizeof why, "run %d: op 5 changed its source", i), bad = 1;
            break;
        }
        if (C(FC_CLIP_OP, t, 2, 4, 0, 0, 0) == -1000) { /* the loop already the whole clip: refused, and the same */
            refused++;
            if (strcmp(R.err, "That clip is its loop already: there is nothing to crop") || memcmp(&orig, &P.t[t].clip[2], sizeof orig)) {
                snprintf(why, sizeof why, "run %d: crop refused: %s", i, R.err), bad = 1;
                break;
            }
            m_clip_crop(t == 1 ? &P.t[t] : 0, &orig, &P.t[t].clip[2]);
        }
        snprintf(made.name, sizeof made.name, "%s", P.t[t].clip[2].name);
        if (memcmp(&made, &P.t[t].clip[2], sizeof made) || P.t[t].clip[9].name[0]) {
            snprintf(why, sizeof why, "run %d (track %d): op 5's clip is not op 4's result (name \"%s\")", i, t + 1, P.t[t].clip[9].name), bad = 1;
            break;
        }
        if (P.t[t].clip[2].la || P.t[t].clip[2].lo || P.t[t].clip[2].len != orig.len || P.t[t].clip[2].pages != (orig.len + 15) / 16) {
            snprintf(why, sizeof why, "run %d: cropped la %d lo %d len %d pages %d (was len %d)", i, P.t[t].clip[2].la, P.t[t].clip[2].lo, P.t[t].clip[2].len, P.t[t].clip[2].pages, orig.len), bad = 1;
            break;
        }
        if (!bake_same(t, 3, 2, why + snprintf(why, sizeof why, "run %d (track %d, loop from %d for %d, feel %d, dir %d): ", i, t + 1, m_clip_start(&orig), orig.len, orig.feel, orig.dir),
                       sizeof why - 80)) {
            bad = 1;
            break;
        }
        notes_heard += q_bake(t, 2, 8, g_ev0, 4096) > 0;
        runs++;
    }
    if (!bad)
        snprintf(why, sizeof why, "%d random clips and loops on a synth and a kit under LANES (%d with lanes of their own length), %d heard, %d already their loop", runs, own, notes_heard, refused);
    ok("532: the cropped clip played from its start gives the original loop's note events at the same ticks; op 5's new clip is op 4's result", !bad && notes_heard > runs / 2, why);

    /* the refusals, in the spec's words, each changing nothing */
    {
        char *a, *b;
        int r1, r2, r3, r4, r5;
        fresh();
        C(FC_TRACK_TYPE, 0, -1, 0, 0, 0, 0);
        crop_clip(0, 2, 0);
        P.t[0].clip[2].la = 0, P.t[0].clip[2].lo = 2, P.t[0].clip[2].len = 20, P.t[0].clip[2].feel = 1;
        m_clip_bound(&P.t[0].clip[2]);
        m_clip_init(&P.t[0].clip[4]);
        P.t[0].clip[4].used = 1;
        m_clip_init(&P.t[0].clip[5]);
        P.t[0].clip[5].used = 1, P.t[0].clip[5].len = 20, P.t[0].clip[5].pages = 2;
        m_note_add(&P.t[0].clip[5], 3, 60, 100, 24, 0);
        a = text();
        r1 = C(FC_CLIP_OP, 0, 2, 4, 0, 0, 0) == -1000 && !strcmp(R.err, "In triplet feel the loop must start on a beat to be cropped");
        r2 = C(FC_CLIP_OP, 0, 2, 5, 9, 0, 0) == -1000 && !strcmp(R.err, "In triplet feel the loop must start on a beat to be cropped");
        P.t[0].clip[2].feel = 0;
        r3 = C(FC_CLIP_OP, 0, 2, 5, 4, 0, 0) == -1000 && !strcmp(R.err, "That slot holds a clip: the loop goes into an empty slot");
        r3 = r3 && C(FC_CLIP_OP, 0, 5, 4, 0, 0, 0) == -1000 && !strcmp(R.err, "That clip is its loop already: there is nothing to crop");
        m_clip_init(&P.t[0].clip[6]);
        r3 = r3 && C(FC_CLIP_OP, 0, 6, 5, 9, 0, 0) == -1000 && !strcmp(R.err, "That slot holds no clip: there is no loop to copy") && !used(0, 9);
        P.t[0].clip[2].feel = 1;
        b = text();
        C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0);            /* an audio track's clip */
        P.t[3].clip[1].used = 1;
        r4 = C(FC_CLIP_OP, 3, 1, 4, 0, 0, 0) == -1000 && !strcmp(R.err, "An audio clip is sound: its loop is not cut out")
          && C(FC_CLIP_OP, 3, 1, 5, 6, 0, 0) == -1000 && !strcmp(R.err, "An audio clip is sound: its loop is not cut out");
        /* recording into it, either kind: refused with code 2, the recording going on */
        P.t[0].clip[2].feel = 0;
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_REC_CLIP, 0, 7, 0, 0, 0, 0);
        play(0.3);
        r5 = C(FC_CLIP_OP, 0, 7, 4, 0, 0, 0) == -1000 && R.code == FD_E_REC_BUSY && q_rec_clip(0) == 7
          && C(FC_CLIP_OP, 0, 7, 5, 10, 0, 0) == -1000 && R.code == FD_E_REC_BUSY && q_rec_clip(0) == 7 && !P.t[0].clip[10].used;
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        C(FC_LAUNCH, 0, 2, 0, 0, 0, 0);                 /* the transport's Record into the clip that plays (from its launch time on) */
        play(2.5);
        C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        play(0.1);
        r5 = r5 && q_rec_slot(0, 0) == 2 && C(FC_CLIP_OP, 0, 2, 4, 0, 0, 0) == -1000 && R.code == FD_E_REC_BUSY
          && C(FC_CLIP_OP, 0, 2, 5, 11, 0, 0) == -1000 && R.code == FD_E_REC_BUSY && !P.t[0].clip[11].used && Q.rec;
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "triplet off the beat %d %d; onto a used slot, the loop already the clip, from an empty slot %d; audio %d; recording %d; nothing changed %d", r1, r2, r3, r4, r5, same(a, b));
        ok("532: crop and the loop into a new clip are refused in the spec's words, changing nothing; on a clip being recorded into with code 2, the recording going on",
           r1 && r2 && r3 && r4 && r5 && same(a, b), why);
        free(a), free(b);
    }

    /* one step of undo each, named; a playing clip keeps its place in the loop */
    {
        int pos0, pos1, plays, u1, u2, names;
        char *a, *b, *c2;
        fresh();
        C(FC_TRACK_TYPE, 0, -1, 0, 0, 0, 0);
        crop_clip(0, 2, 0);
        P.t[0].clip[2].la = 1, P.t[0].clip[2].lo = 4, P.t[0].clip[2].len = 24, P.t[0].clip[2].feel = 0;
        m_clip_bound(&P.t[0].clip[2]);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_LAUNCH, 0, 2, 0, 0, 0, 0);
        play(0.7);
        a = text();
        pos0 = Q.tr[0].pos;
        C(FC_CLIP_OP, 0, 2, 4, 0, 0, 0);
        pos1 = Q.tr[0].pos, plays = Q.tr[0].clip == 2;
        names = u_newest_is("CROP CLIP", 0);
        b = text();
        UNDO();
        c2 = text();
        u1 = same(a, c2);
        REDO();
        free(c2), c2 = text();
        u1 = u1 && same(b, c2);
        free(c2);
        C(FC_CLIP_OP, 0, 2, 5, 12, 0, 0);
        names = names && u_newest_is("NEW CLIP FROM LOOP", 0);
        UNDO();
        u2 = !P.t[0].clip[12].used;
        snprintf(why, sizeof why, "place %d then %d, still playing %d; undo and redo of the crop %d, of the new clip %d; undo names %d", pos0, pos1, plays, u1, u2, names);
        ok("532: a crop and a new clip from the loop are one step of undo each, CROP CLIP and NEW CLIP FROM LOOP; a playing clip keeps its place in the loop",
           pos0 == pos1 && plays && u1 && u2 && names, why);
        free(a), free(b);
    }
}

/* ------------------------------------------------------------------ clip-fuzz's seeds after beta 19's sequences (533, 534, 546) */
static int plays_empty(int t) { const fd_play *p = &Q.tr[t]; return p->clip >= 0 && p->clip < FD_NCA && !used(t, p->clip) && p->queued == -1; }
static void test_pins533(void)
{
    char why[300];
    int a, b;
    /* seed 394: a track plays on a clip moved away while the arrangement's launch waits; that launch's clip deleted, the wait dropped: it stops */
    fresh();
    notes(1, 0, 4), notes(1, 3, 4);
    C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 1, 3, 0, 0, 0, 0);
    play(0.05);
    C(FC_ARR_MODE, -1, -1, 1, 0, 0, 0);                 /* (every track to its arrangement: clip 0 waits) */
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    a = Q.tr[1].clip == 3 && Q.tr[1].queued == 0;
    C(FC_CLIP_MOVE, 1, 3, 2, 1, 0, 0);
    C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);
    b = !plays_empty(1);
    play(2.5);
    snprintf(why, sizeof why, "set up %d; after the delete plays %d (used %d) waits %d; at its launch time plays %d", a, Q.tr[1].clip, Q.tr[1].clip >= 0 ? used(1, Q.tr[1].clip) : -1,
             Q.tr[1].queued, Q.tr[1].clip);
    ok("533, seed 394: a dropped wait that let a track play on an emptied slot stops the track at its launch time", a && b && Q.tr[1].clip == -1, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* seed 693: the same, the wait dropped by its row taken out */
    fresh();
    notes(1, 0, 4), notes(1, 3, 4);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 1, 0, 0, 0, 0, 0);
    play(0.05);
    C(FC_LAUNCH, 1, 3, 2, 0, 0, 0);                     /* (at the bar: it waits) */
    C(FC_CLIP_MOVE, 1, 0, 2, 1, 0, 0);
    a = Q.tr[1].clip == 0 && Q.tr[1].queued == 3 && !used(1, 0);
    C(FC_SCENE_OP, -1, -1, 3, 3, 0, 0);
    b = !plays_empty(1);
    snprintf(why, sizeof why, "set up %d; after row 4 is taken out plays %d (used %d) waits %d", a, Q.tr[1].clip, Q.tr[1].clip >= 0 ? used(1, Q.tr[1].clip) : -1, Q.tr[1].queued);
    ok("533, seed 693: a wait dropped by its row taken out, that let a track play on an emptied slot, stops the track at its launch time", a && b, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}

static void test_pins534(void)
{
    char why[300], *a, *b, *c2;
    int s1, s2, s3, s4, ur;
    /* seed 416: a row's delete undone gives back the chosen clip it took (the chosen clip was the row deleted) */
    fresh();
    notes(3, 2, 2), notes(3, 5, 1);
    C(FC_LAUNCH, 3, 2, 0, 0, 0, 0);
    C(FC_CLIP_MOVE, 3, 2, 3, 1, 0, 0);                  /* (the chosen clip follows it to slot 2) */
    s1 = P.t[3].clip_sel;
    a = text();
    C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);
    s2 = P.t[3].clip_sel;
    UNDO();
    s3 = P.t[3].clip_sel;
    c2 = text();
    ur = same(a, c2);
    free(c2);
    UNDO(), REDO();                                     /* (the move undone and redone: the text as it was) */
    c2 = text();
    ur = ur && same(a, c2);
    free(c2);
    REDO();                                             /* the delete again: as it left the chosen clip */
    s4 = P.t[3].clip_sel;
    snprintf(why, sizeof why, "chosen %d; after the delete %d; after its undo %d, the project as before %d; redone %d", s1 + 1, s2 + 1, s3 + 1, ur, s4 + 1);
    ok("534, seed 416: a row's delete undone gives back the chosen clips as they were before it; redone, as it left them", s1 == 1 && s3 == 1 && ur && s4 == s2, why);
    free(a);
    /* seed 223's start: the first row deleted and undone, every track's chosen clip stays the first */
    fresh();
    notes(1, 0, 2);
    a = text();
    C(FC_SCENE_OP, -1, -1, 0, 3, 0, 0);
    UNDO();
    b = text();
    snprintf(why, sizeof why, "chosen after the undo: tracks %d %d %d %d; the project as before %d", P.t[0].clip_sel + 1, P.t[1].clip_sel + 1, P.t[2].clip_sel + 1,
             P.t[7].clip_sel + 1, same(a, b));
    ok("534, seed 223: the first row deleted and undone leaves every chosen clip where it was", same(a, b) && !P.t[0].clip_sel && !P.t[1].clip_sel && !P.t[7].clip_sel, why);
    free(a), free(b);
    /* a row deleted while a new clip waits to be recorded into it: the recording withdrawn first; undo and redo give back the chosen clips it left */
    fresh();
    notes(1, 0, 2);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_REC_CLIP, 6, 6, 0, 0, 0, 0);                   /* (seed 146: a second recording, on another track and row, withdrawn with it) */
    C(FC_REC_CLIP, 3, 2, 0, 0, 0, 0);
    C(FC_SCENE_OP, -1, -1, 2, 3, 0, 0);
    a = text();
    UNDO(), REDO();
    b = text();
    snprintf(why, sizeof why, "track 4's chosen clip %d; undo and redo give the text back %d", P.t[3].clip_sel + 1, same(a, b));
    ok("534, seed 146: a row deleted while a new clip waits to be recorded into it: its undo and redo give back the chosen clips the withdrawn recording left", same(a, b), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    free(a), free(b);
}

static void test_pins552(void)
{
    char why[400];
    int a, b, c, d;
    /* a new clip waiting for its bar to be recorded, another clip launched in its place, then the new clip launched again before the next stretch: the launch is
     * its own first launch again, and the recording goes on (396's rule; clip-fuzz's seed 2295, whose player was left on an emptied slot with nothing waiting) */
    fresh();
    notes(1, 0, 4), notes(1, 1, 4);
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), play(0.3);
    C(FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
    a = Q.tr[1].queued == 4 && q_rec_clip(1) == 4;
    C(FC_LAUNCH, 1, 1, 0, 0, 0, 0);
    b = Q.tr[1].queued == 1 && q_rec_clip(1) == 4;
    C(FC_LAUNCH, 1, 4, 0, 0, 0, 0);
    c = Q.tr[1].clip == 0 && Q.tr[1].queued == 4 && Q.tr[1].qtick > Q.tick && q_rec_clip(1) == 4;      /* (at its bar, as it waited before) */
    play(2.5);
    d = Q.tr[1].clip == 4 && q_rec_clip(1) == 4 && Q.rec && P.t[1].clip_sel == 4;
    snprintf(why, sizeof why, "waits %d, another in its place %d, its own wait again %d, recorded into from its bar %d (clip %d, queued %d, recording %d)", a, b, c, d, Q.tr[1].clip,
             Q.tr[1].queued, q_rec_clip(1));
    ok("a new clip waiting to be recorded, another clip launched, then it: it waits for its bar again, and is recorded (552)", a && b && c && d, why);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
}
static void test_pins553(void)
{
    char why[400];
    int own, a, b, c, d;
    /* an item's own clip let go by a change of the timeline while its track, playing its session, waits for it, or plays it: as a clip deleted (the owner's
     * answer 4; clip-fuzz's seed 3165): the wait dropped, what plays plays on; played, the track stops at its launch time */
    fresh();
    notes(1, 0, 4), notes(1, 1, 4);
    C(FC_ARR_PUT, 1, -1, 0, 2, 1, 0);
    C(FC_ARR_EDIT, 1, -1, 4, 6, 0, 0), own = P.t[1].arr[0].clip;
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), play(0.3);
    q_launch_at(1, own, LAT_BAR);
    a = own >= FD_NC && used(1, own) && Q.tr[1].clip == 0 && Q.tr[1].queued == own && !(P.afol >> 1 & 1);
    C(FC_ARR_EDIT, 1, -1, 4, 5, 0, 0);
    b = !used(1, own) && Q.tr[1].clip == 0 && Q.tr[1].queued == -1;
    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    q_launch_at(1, own, LAT_ONCE), play(0.1);
    c = used(1, own) && Q.tr[1].clip == own && Q.tr[1].queued == -1;
    C(FC_ARR_EDIT, 1, -1, 4, 5, 0, 0);
    d = !used(1, own) && Q.tr[1].queued == -2;
    play(2.5);
    d &= Q.tr[1].clip == -1;
    snprintf(why, sizeof why, "own clip %d waited for %d, let go with its item, clip 1 plays on %d; played %d, let go, its track stops %d", own, a, b, c, d);
    ok("an item's own clip let go while its track waits for it or plays it in its session: as a clip deleted (553)", a && b && c && d, why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}
static void test_pins554(void)
{
    char why[400];
    int way, res[2] = { 0, 0 }, own;
    /* a return plays its timeline's own clip, which an undo empties while a launch waits; that wait dropped, by its clip moved to the master or its row taken
     * out: the return stops at its launch time, as a track does (533; clip-fuzz's seed 4569) */
    for (way = 0; way < 2; way++) {
        fresh();
        slock(0, 0, 0, 0, 0.3f), slock(0, 3, 0, 0, 0.5f);
        C(FC_ARR_PUT, FD_NT, -1, 0, 2, 0, 0);
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        C(FC_CLIP_MOVE, FD_NT, 0, FD_NT + 2, 11, 0, 0), own = stl(0)->arr[0].clip;
        play(0.1);
        res[way] = own >= FD_NC && Q.sx[0].clip == own;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        C(FC_LAUNCH, FD_NT, 3, 0, 0, 0, 0);
        res[way] &= !P.sclip[0][own].used && Q.sx[0].clip == own && Q.sx[0].queued == 3;
        if (way)
            C(FC_SCENE_OP, -1, -1, 3, 3, 0, 0);
        else
            C(FC_CLIP_MOVE, FD_NT, 3, FD_NT + 2, 1, 0, 0);
        res[way] = res[way] ? Q.sx[0].queued == -2 ? 1 : -1 : 0;
        play(2.5);
        res[way] = res[way] == 1 && Q.sx[0].clip == -1 ? 1 : res[way] == 1 ? -2 : res[way];
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    snprintf(why, sizeof why, "its wait's clip moved away %d, its row taken out %d (1: stops)", res[0], res[1]);
    ok("a return left on an emptied own clip of its timeline stops once the launch it waits for is gone (554)", res[0] == 1 && res[1] == 1, why);
}
/* a track (or strip) that plays its clip 1 and waits to start another, and what a scene's row does to the slot it waits for (643) */
static const fd_play *wplay(int h) { return h < FD_NT ? &Q.tr[h] : &Q.sx[h - FD_NT]; }
static int wstate(int h, int clip, int waits, int then)  /* now it plays `clip` and waits for `waits`; past the next bar it plays `then` */
{
    const int now = wplay(h)->clip == clip && wplay(h)->queued == waits;
    play(2.3);
    return now && wplay(h)->clip == then && wplay(h)->queued == -1;
}
static void wfill(int h, int c, int n)                  /* n steps of clip c hold something */
{
    int i;
    for (i = 0; i < n; i++)
        if (h < FD_NT) C(FC_NOTE_TOGGLE, h, c, i * 2, 60 + i, 0, 0);
        else slock(h - FD_NT, c, i * 2, 0, 0.1f + 0.1f * (float)i);
}
static int wholds(int h, int c) { return !m_tclips(&P, h)[c].used ? 0 : h < FD_NT ? m_tclips(&P, h)[c].nn : m_tclips(&P, h)[c].nl; }
static void wstart(int h, int from)                     /* clips 1 and 2 (two and three steps), scene 6 four steps on its slot; scene `from` copied; clip 1 plays */
{
    fresh();
    C(FC_LAUNCH_AT, -1, -1, LAT_BAR, 0, 0, 0);
    wfill(h, 0, 2), wfill(h, 1, 3), wfill(h, 5, 4);
    C(FC_SCENE_OP, -1, -1, from, 0, 0, 0);
    C(FC_LAUNCH, h, 0, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(0.3);
}
static void test_row_waits(void)
{
    static const struct { int h; const char *name; } W[3] = { { 1, "a track" }, { FD_NT, "a return" }, { FD_NT + 2, "the master" } };
    char why[700], nm[260];
    int i;
    for (i = 0; i < 3; i++) {
        const int h = W[i].h;
        int gone, gundo, gredo, swap, undo, down, up, back, out, ins;
        /* an empty row pasted over it: the wait dropped, clip 1 goes on; undone and redone, the same */
        wstart(h, 9), C(FC_LAUNCH, h, 1, 0, 0, 0, 0);
        gone = wplay(h)->queued == 1;
        C(FC_SCENE_OP, -1, -1, 1, 1, 0, 0);
        gone = gone && !wholds(h, 1) && wstate(h, 0, -1, 0);
        UNDO();
        gundo = wholds(h, 1) == 3 && wstate(h, 0, -1, 0);
        C(FC_LAUNCH, h, 1, 0, 0, 0, 0), REDO();         /* (a launch is no step: the redo is still there) */
        gredo = !wholds(h, 1) && wstate(h, 0, -1, 0);
        /* a row with a clip there: it waits on, and starts that one */
        wstart(h, 5), C(FC_LAUNCH, h, 1, 0, 0, 0, 0);
        C(FC_SCENE_OP, -1, -1, 1, 1, 0, 0);
        swap = wholds(h, 1) == 4 && wstate(h, 0, 1, 1);
        wstart(h, 9);                                   /* .. an empty clip with a name is a clip: the wait stays */
        snprintf(m_tclips(&P, h)[9].name, sizeof m_tclips(&P, h)[9].name, "SILENCE"), m_tclips(&P, h)[9].used = 1;
        C(FC_SCENE_OP, -1, -1, 9, 0, 0, 0), C(FC_LAUNCH, h, 1, 0, 0, 0, 0), C(FC_SCENE_OP, -1, -1, 1, 1, 0, 0);
        swap &= wstate(h, 0, 1, 1);
        /* a clip pasted into an empty slot, launched, the paste undone */
        wstart(h, 5), C(FC_SCENE_OP, -1, -1, 3, 1, 0, 0), C(FC_LAUNCH, h, 3, 0, 0, 0, 0);
        UNDO();
        undo = wstate(h, 0, -1, 0);
        /* a row put in above it, then taken out: the wait follows its clip; undone too */
        wstart(h, 5), C(FC_LAUNCH, h, 1, 0, 0, 0, 0);
        C(FC_SCENE_OP, -1, -1, 0, 2, 0, 0);
        down = wholds(h, 2) == 3 && wplay(h)->queued == 2;
        UNDO();
        back = wholds(h, 1) == 3 && wplay(h)->queued == 1;
        REDO(), C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);
        up = wholds(h, 1) == 3 && wstate(h, 0, 1, 1);
        /* its own row taken out; and a row put in, launched in, the putting in undone */
        wstart(h, 5), C(FC_LAUNCH, h, 1, 0, 0, 0, 0);
        C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);
        out = wstate(h, 0, -1, 0);
        wstart(h, 5), C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0), C(FC_LAUNCH, h, 2, 0, 0, 0, 0);
        UNDO();
        ins = wstate(h, 0, -1, 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        snprintf(why, sizeof why, "an empty row pasted over it %d, undone %d, redone %d; a row with a clip %d; a pasted clip undone %d; a row put in above %d, undone %d, taken out %d; its own row taken out %d; put in, undone %d (1: right)",
                 gone, gundo, gredo, swap, undo, down, back, up, out, ins);
        snprintf(nm, sizeof nm, "643: %s waiting to start a clip: the wait goes with a slot left empty and what plays goes on, stays for a clip put there, and follows a row that moves", W[i].name);
        ok(nm, gone && gundo && gredo && swap && undo && down && back && up && out && ins, why);
    }
}
/* 690: a track plays on a slot emptied under it while another clip waits, and an undo that gives a row back pushes that clip's row off the session: the wait
 * was all that kept it, so it stops at its launch time. One that plays a clip that is there goes on (clip-fuzz's seed 1014 of c38b0fd) */
static void test_row_off(void)
{
    char why[400], *det = why;
    size_t nd = sizeof why;
    int k, bad = 0, i;
    for (k = 0; k < 2; k++) {                           /* 0: the clip that plays moved to another track; 1: there */
        int waits, stops, then;
        wstart(1, 9);
        if (!k)
            C(FC_CLIP_MOVE, 1, 0, 4, 2, 0, 0);
        C(FC_SCENE_OP, -1, -1, 14, 3, 0, 0);
        C(FC_LAUNCH, 1, 15, 0, 0, 0, 0);
        waits = Q.tr[1].queued == 15 && Q.tr[1].clip == 0;
        UNDO();
        stops = Q.tr[1].queued;
        play(2.2);
        then = Q.tr[1].clip;
        bad += !(waits && (k ? stops == -1 && then == 0 : stops == -2 && then == -1));
        i = snprintf(det, nd, "its clip %s: waited %d, then waits for %d, plays %d; ", k ? "there" : "gone", waits, stops, then);
        det += i, nd -= (size_t)i;
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }
    ok("690: a wait pushed off the session by a row an undo gives back: a track left on an emptied slot stops at its launch time, one that plays a clip goes on", !bad, why);
}
/* 689: an item whose clip has gone since it was taken out, brought back by an undo: its slot is an empty clip again; the redo takes that back */
static void test_item_back(void)
{
    char why[500], *det = why;
    size_t nd = sizeof why;
    int k, bad = 0, i;
    for (k = 0; k < 4; k++) {                           /* the item deleted; its bars cut; moved to another row's timeline; a slot chosen meanwhile */
        char *a, *b, *c, *d;
        int back, nn, gone;
        fresh();
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_REC_CLIP, 2, 3, 0, 0, 0, 0);               /* a new clip that waits to be recorded, laid on the timeline */
        C(FC_ARR_LAY, 2, -1, 112, 16, 3, 0);
        if (k == 1)
            C(FC_ARR_LOOP, -1, -1, 112, 16, 1, 0), C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0);
        else if (k == 2) {
            const fd_cmd m = { FC_ARR_EDIT, 0, 0, 2, -1, -1, 3, 112, 8, 32, 0 };
            fd_cmd_apply(&m, 0, 0, &R);
        } else
            C(FC_ARR_EDIT, 2, -1, 112, 5, 0, 0);
        C(FC_RECORD, -1, -1, 0, 0, 0, 0);               /* withdrawn before it began: the slot is no clip again */
        gone = !P.t[2].clip[3].used;
        a = text();
        UNDO();
        i = m_arr_at(m_tl(&P, 2), 112);
        back = i >= 0 && P.t[2].arr[i].clip == 3 && P.t[2].clip[3].used, nn = P.t[2].clip[3].nn;
        b = text();
        if (k == 3)
            C(FC_LAUNCH, 2, 3, 0, 0, 0, 0);
        REDO();
        c = text();
        i = k == 3 ? P.t[2].clip[3].used : same(a, c);  /* (chosen since: it stays one of the track's clips) */
        UNDO();
        d = text();
        bad += !(gone && back && !nn && i && (k == 3 || same(b, d)));
        i = snprintf(det, nd, "%s: gone %d, back with an empty clip %d (%d notes), redone %d, undone again %d; ", k == 0 ? "deleted" : k == 1 ? "cut" : k == 2 ? "moved" : "chosen since", gone, back, nn, i, same(b, d));
        det += i, nd -= (size_t)i;
        free(a), free(b), free(c), free(d);
    }
    ok("689: an undo brings back an item whose clip has gone: its slot is an empty clip again, and the redo takes that back exactly", !bad, why);
}
static void test_pins546(void)
{
    char why[200];
    /* seed 879: a new clip waiting to be recorded, the rows above it taken out until it is where the chosen clip before it was; Record off withdraws it:
       the chosen clip is a clip, marked so */
    fresh();
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    C(FC_REC_CLIP, 7, 2, 0, 0, 0, 0);
    C(FC_SCENE_OP, -1, -1, 1, 3, 0, 0);
    C(FC_SCENE_OP, -1, -1, 0, 3, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    snprintf(why, sizeof why, "recording %d; track 8 chooses clip %d, used %d", q_rec_clip(7), P.t[7].clip_sel + 1, used(7, P.t[7].clip_sel));
    ok("546, seed 879: a recording withdrawn before it began leaves its track's chosen clip one of its clips, whatever rows were taken out", q_rec_clip(7) < 0 && used(7, P.t[7].clip_sel), why);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
}

/* ------------------------------------------------------------------ audio clips across audio tracks (604) */
static void snd(int t, int place, const char *name, int frames, int seed)      /* a sound of the project's own into a place, as a page gives it */
{
    static struct { char name[24]; float f[FD_SR]; } b;
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, (int16_t)t, -1, -1, -1, place, 0, 0, 0 };
    int i;
    memset(&b, 0, sizeof b), snprintf(b.name, sizeof b.name, "%s", name);
    for (i = 0; i < frames; i++)
        b.f[i] = 0.5f * (float)sin((double)i * (0.02 + 0.003 * seed)) * (1.0f - (float)i / (float)frames);
    fd_cmd_apply(&k, &b, 24 + 4 * frames, &R);
}
/* a render onto an audio track made for it (AUDIO_LAY d 1, 724): the track made, the sound put in, the clip laid, one step of undo; without d 1, or with another step between, as before */
static int plays(int t, int c, const char *name);
static void test_render_undo(void)
{
    char why[600];
    int w, res[3], steps[3], back[3];
    for (w = 0; w < 3; w++) {
        char *before, *after;
        const fd_cmd lay = { FC_AUDIO_LAY, 0, 0, 5, -1, -1, -1, 32, 0, w == 1 ? 0 : 1, 0 };
        int d0, k, ty;
        fresh();
        before = text(), d0 = u_depth(), ty = P.t[5].type;
        C(FC_TRACK_TYPE, 5, -1, TY_AUDIO, 0, 0, 0);
        if (w == 2)
            C(FC_TRACK_NAME, 5, -1, 0, 0, 0, 0), C(FC_ARR_NEW, 1, -1, 0, 16, 0, 0);     /* (another step between) */
        snd(5, 0, "RENDER", 20000, 3);
        res[w] = fd_cmd_apply(&lay, 0, 0, &R) ? R.result : -1000;
        for (k = 0; u_depth() > d0 && k < 6; k++)
            UNDO();
        steps[w] = k;
        after = text(), back[w] = same(before, after) || (P.t[5].type == ty && !P.t[5].na), free(after);     /* (a track type's undo gives back the track, not every byte of the text) */
        for (; k > 0; k--)
            REDO();
        back[w] = back[w] && P.t[5].type == TY_AUDIO && P.t[5].na == 1 && plays(5, P.t[5].arr[0].clip, "RENDER");
        free(before);
    }
    snprintf(why, sizeof why, "made, put and laid: %d clip, %d undo, back and redone %d; without d 1: %d, %d undos; with a step between: %d, %d undos", res[0], steps[0], back[0], res[1], steps[1], res[2], steps[2]);
    ok("AUDIO_LAY with d 1 onto a track just made an audio track: the track, the sound and the clip are one step of undo; without it, or with another step between, as before (724)",
       res[0] == 1 && steps[0] == 1 && back[0] && res[1] == 1 && steps[1] == 2 && back[1] && res[2] == 1 && steps[2] == 3 && back[2], why);
}
/* a copied item whose session clip was deleted while it was the chosen one (726): its slot stays a clip with nothing in it, and the paste lays the copy */
static void test_held_gone(void)
{
    static uint8_t bl[15];
    char why[700];
    int w, x, y, k, n, a, bad = 0;
    char *det = why;
    size_t nd = sizeof why;
    for (w = 0; w < 8; w++) {                           /* cut or copied, then pasted by 4 or by 6; one item, or three */
        const int six = w & 1, many = w >> 1 & 1, cut = w < 4, at = 128;
        fresh();
        notes(1, 0, 3);                                 /* (the track's only clip: deleted while chosen, its slot stays a clip) */
        CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 0, 0);
        n = put5(bl, 0, 1, 0);
        if (many)
            CX(FC_ARR_LAY, 1, -1, -1, 16, 16, 0, 0), CX(FC_ARR_LAY, 1, -1, -1, 32, 8, 0, 0), n = put5(bl, n, 1, 16), n = put5(bl, n, 1, 32);
        C(FC_LAUNCH, 1, 0, 4, 0, 0, 0);
        { const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 }; fd_cmd_apply(&h, bl, n * 5, &R); }
        if (cut) { const fd_cmd o = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 2, 0, 0, 0 }; fd_cmd_apply(&o, bl, n * 5, &R); }      /* cut, or only copied */
        C(FC_CLIP_OP, 1, 0, 0, 0, 0, 0);                /* then deleted: chosen, its slot stays a clip, empty */
        a = !cut || (used(1, 0) && P.t[1].clip[0].nn == 0);      /* (copied: the items left play clips of their own now, answer 6) */
        x = group_round(FC_ARR_GROUP, -1, -1, six ? 6 : 4, at, 0, 0, 0);
        for (k = 0, y = 1; k < (many ? 3 : 1); k++) {
            const int i = m_arr_at(&P.t[1].tl, at + 16 * k), c = i < 0 ? -1 : P.t[1].arr[i].clip;
            y &= c >= FD_NC && P.t[1].clip[c].nn == 3;
        }
        if (!(a && x == 1 && y && tl_sound()))
            bad++, k = snprintf(det, nd, "%s%s, %s: slot kept empty %d, round %d (%s), copies played %d; ", cut ? "cut, " : "copied, ", six ? "6" : "4", many ? "three" : "one", a, x, R.err, y), det += k, nd -= (size_t)k;
    }
    ok("726: items cut or copied, their session clip then deleted while chosen, pasted by 4 and by 6, one and several: the copies laid with their notes; one step of undo, exact", !bad, bad ? why : "8 of 8");
    fresh();                                            /* a session clip only changed is still followed */
    notes(1, 2, 3);
    CX(FC_ARR_LAY, 1, -1, -1, 0, 16, 2, 0);
    n = put5(bl, 0, 1, 0);
    { const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 }; fd_cmd_apply(&h, bl, n * 5, &R); }
    C(FC_NOTE_TOGGLE, 1, 2, 9, 70, 0, 0);
    x = group_round(FC_ARR_GROUP, -1, -1, 6, 64, 0, 0, 0), k = m_arr_at(&P.t[1].tl, 64);
    y = group_round(FC_ARR_GROUP, -1, -1, 4, 128, 0, 0, 0), a = m_arr_at(&P.t[1].tl, 128);
    snprintf(why, sizeof why, "by 6: %d, plays clip %d; by 4: %d, plays clip %d; it has %d notes", x, k < 0 ? -1 : P.t[1].arr[k].clip, y, a < 0 ? -1 : P.t[1].arr[a].clip, P.t[1].clip[2].nn);
    ok("726: .. a session clip only changed is played again, its notes as they are now", x == 1 && y == 1 && k >= 0 && a >= 0 && P.t[1].arr[k].clip == 2 && P.t[1].arr[a].clip == 2 && P.t[1].clip[2].nn == 4, why);
}
static void snds(char *out, size_t cap)                 /* every audio track's sounds, as they are: name, length and what they hold */
{
    int t, s, i;
    size_t n = 0;
    out[0] = 0;
    for (t = 0; t < FD_NT; t++)
        for (s = 0; s < 16 && P.t[t].type == TY_AUDIO; s++) {
            const float *d = d_sample_data(t, s);
            uint32_t h = 2166136261u;
            for (i = 0; d && i < d_sample_frames(t, s); i++) {
                uint32_t w;
                memcpy(&w, &d[i], 4), h = (h ^ w) * 16777619u;
            }
            n += (size_t)snprintf(out + n, n < cap ? cap - n : 0, "%d:%d %s %d %08x;", t, s, d ? d_sample_name(t, s) : "-", d_sample_frames(t, s), h);
        }
}
static void au_setup(void)                              /* tracks 4, 5 audio; 4's clip 1 plays half of its second sound, at its own LOOP values */
{
    fresh();
    C(FC_TRACK_TYPE, 3, -1, 3, 0, 0, 0), C(FC_TRACK_TYPE, 4, -1, 3, 0, 0, 0);
    snd(3, 0, "ONE", 20000, 1), snd(3, 1, "TWO", 30000, 2);
    C(FC_AUDIO_CLIP, 3, 0, 0, 1, 0, 0), C(FC_AUDIO_CLIP, 3, 0, 2, 0, 0, 0.5f);
    C(FC_CLIP_NAME, 3, 0, 0, 0, 0, 0);
}
static int plays(int t, int c, const char *name)        /* clip c of track t plays the sound of that name */
{
    const fd_clip *q = &P.t[t].clip[c];
    return q->used && q->au && d_sample_frames(t, q->au - 1) > 0 && !d_slot_missing(t, q->au - 1) && !strcmp(d_sample_name(t, q->au - 1), name);
}
static double au_rms(int t, int c)                      /* two seconds of that clip, alone */
{
    double s = 0;
    long i;
    int j;
    C(FC_STOP_ALL, -1, -1, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    play(1.0);
    C(FC_LAUNCH, t, c, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    for (i = 0; i < 2 * FD_SR / 128; i++) {
        const float *o = w_render(128);
        for (j = 0; j < 256; j++)
            s += (double)o[j] * o[j];
    }
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    return sqrt(s / (2.0 * FD_SR * 2));
}
static void test_audio_across(void)
{
    static char s0[8000], s1[8000], s2[8000], s3[8000];
    static const struct { const char *name; int op, hold, a, b; } W[3] = { { "moved", FC_CLIP_MOVE, 0, 4, 5 }, { "copied", FC_CLIP_COPY, 0, 4, 5 }, { "held and pasted", FC_CLIP_PUT, 1, 0, 0 } };
    char why[900];
    int i, w;
    turn o;
    for (w = 0; w < 3; w++) {
        double a, b;
        int was;
        au_setup();
        a = au_rms(3, 0);
        if (W[w].hold)
            C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0);
        snds(s0, sizeof s0), was = P.t[4].clip[5].used;
        o.before = text(), o.d0 = u_depth();
        o.res = W[w].hold ? C(FC_CLIP_PUT, 4, 5, 0, 0, 0, 0) : C(W[w].op, 3, 0, 4, 5, 0, 0);
        o.after = text();
        snds(s1, sizeof s1);
        UNDO();
        {
            char *u = text(), *rd;
            snds(s2, sizeof s2);
            REDO();
            rd = text(), snds(s3, sizeof s3);
            o.undo_ok = same(u, o.before) && same(s0, s2), o.redo_ok = same(rd, o.after) && same(s1, s3);
            free(u), free(rd);
        }
        b = au_rms(4, 5);
        snprintf(why, sizeof why, "result %d; slot used before %d; plays place %d (%s), %g to %g; heard %.4f there, %.4f before; undo %s, redo %s", o.res, was, P.t[4].clip[5].au,
                 P.t[4].clip[5].au ? d_sample_name(4, P.t[4].clip[5].au - 1) : "", (double)P.t[4].clip[5].as, (double)P.t[4].clip[5].ae, b, a, o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
        {
            char nm[160];
            snprintf(nm, sizeof nm, "604: an audio clip %s to another audio track takes its sound with it and is heard the same; undo and redo are exact, sounds and all", W[w].name);
            ok(nm, o.res == 0 && plays(4, 5, "TWO") && a > 0.001 && fabs(a - b) < a * 0.002 && o.undo_ok && o.redo_ok && (P.t[3].clip[0].au != 0) == (w != 0), why);
        }
        done(&o);
    }
    /* the same sound a second time takes no second place */
    au_setup();
    C(FC_CLIP_COPY, 3, 0, 4, 5, 0, 0), C(FC_CLIP_COPY, 3, 0, 4, 6, 0, 0);
    i = P.t[4].clip[5].au == P.t[4].clip[6].au;
    snprintf(why, sizeof why, "places %d and %d", P.t[4].clip[5].au, P.t[4].clip[6].au);
    ok("604: a second copy of the clip plays the place that holds its sound already", i && plays(4, 6, "TWO"), why);
    /* the track's own LOOP values go with a clip that played by them */
    au_setup();
    P.t[3].clip[0].lpon = 0, P.t[3].synth[LP_PITCH] = -7, P.t[3].synth[LP_LEVEL] = 0.5f;
    C(FC_CLIP_COPY, 3, 0, 4, 5, 0, 0);
    snprintf(why, sizeof why, "own values %d, pitch %g, level %g", P.t[4].clip[5].lpon, (double)P.t[4].clip[5].lp[LP_PITCH], (double)P.t[4].clip[5].lp[LP_LEVEL]);
    ok("604: a clip that played by its track's LOOP values keeps them on the other track", P.t[4].clip[5].lpon && P.t[4].clip[5].lp[LP_PITCH] == -7 && P.t[4].clip[5].lp[LP_LEVEL] == 0.5f, why);
    /* sixteen sounds there, none played but two: one no clip plays gives way, and undo gives it back; all played: refused, nothing changed */
    au_setup();
    for (i = 0; i < 16; i++) {
        char nm[24];
        snprintf(nm, sizeof nm, "S%d", i);
        snd(4, i, nm, 4000 + i, 3 + i);
        if (i != 9)
            C(FC_AUDIO_CLIP, 4, i, 0, i, 0, 0);
    }
    snds(s0, sizeof s0);
    o = round_trip(FC_CLIP_COPY, 3, 0, 4, 9);
    i = plays(4, 9, "TWO") && P.t[4].clip[9].au == 10;
    UNDO();
    snds(s1, sizeof s1);
    snprintf(why, sizeof why, "result %d, plays place %d; undo %s; the sound it replaced %s", o.res, i, o.undo_ok ? "exact" : "DIFFERS", same(s0, s1) ? "back" : "LOST");
    ok("604: with every place full, the sound no clip plays gives way, and undo gives it back", o.res == 0 && i && o.undo_ok && o.redo_ok && same(s0, s1), why);
    done(&o);
    C(FC_AUDIO_CLIP, 4, 9, 0, 9, 0, 0);
    ok("604: with sixteen sounds all played, the clip is refused and nothing changes",
       refused(FC_CLIP_COPY, 3, 0, 4, 2, "That track's sixteen sounds are all in use. Empty a clip there", why, sizeof why), why);
    /* a cut clip pasted on another track: its sound is kept while it is held */
    au_setup();
    C(FC_CLIP_HOLD, 3, 0, 0, 0, 0, 0), C(FC_CLIP_OP, 3, 0, 0, 0, 0, 0), C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0);
    C(FC_CLIP_PUT, 4, 3, 0, 0, 0, 0);
    ok("604: a clip cut from its track and pasted on another plays its sound, unused sounds cleaned between", plays(4, 3, "TWO"), d_sample_name(4, 0));
    C(FC_CLIP_HOLD, 4, 3, 0, 0, 0, 0), C(FC_TRACK_TYPE, 4, -1, 0, 0, 0, 0);
    ok("604: held from a track that is no audio track any more: refused", refused(FC_CLIP_PUT, 3, 8, 0, 0, "The track that sound was on is no longer an audio track", why, sizeof why), why);
    /* the timeline: an item laid, moved, and several at once, and what is held pasted a row down */
    {
        int r1, r2, r3, r4, r5, c1, c2, n3, n4;
        uint8_t nm[10] = { 3, 0, 0, 0, 0, 3, 32, 0, 0, 0 };
        au_setup();
        C(FC_AUDIO_CLIP, 3, 1, 0, 0, 0, 0);
        C(FC_ARR_PUT, 3, -1, 0, 1, 0, 0), C(FC_ARR_PUT, 3, -1, 2, 1, 1, 0);
        {
            const fd_cmd k = { FC_ARR_LAY, 0, 0, 4, -1, -1, 3, 64, 16, 0, 0 };
            r1 = fd_cmd_apply(&k, 0, 0, &R);
        }
        c1 = P.t[4].na == 1 ? P.t[4].arr[0].clip : 0, r1 = r1 && c1 >= FD_NC && plays(4, c1, "TWO");
        snds(s0, sizeof s0), o.before = text();
        {
            const fd_cmd k = { FC_ARR_EDIT, 0, 0, 3, -1, -1, 4, 32, 8, 96, 0 };
            r2 = fd_cmd_apply(&k, 0, 0, &R);
        }
        c2 = P.t[4].na == 2 ? P.t[4].arr[1].clip : 0, r2 = r2 && plays(4, c2, "ONE") && P.t[3].na == 1;
        UNDO();
        o.after = text(), snds(s1, sizeof s1);
        r3 = same(o.before, o.after) && same(s0, s1);
        done(&o);
        au_setup();
        C(FC_AUDIO_CLIP, 3, 1, 0, 0, 0, 0);
        C(FC_ARR_PUT, 3, -1, 0, 1, 0, 0), C(FC_ARR_PUT, 3, -1, 2, 1, 1, 0);
        snds(s0, sizeof s0), o.before = text();
        {
            const fd_cmd k = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 0, 16, 1, 0 };
            r4 = fd_cmd_apply(&k, nm, 10, &R);
        }
        n3 = P.t[3].na, n4 = P.t[4].na;
        r4 = r4 && n3 == 0 && n4 == 2 && plays(4, P.t[4].arr[0].clip, "TWO") && plays(4, P.t[4].arr[1].clip, "ONE");
        UNDO();
        o.after = text(), snds(s1, sizeof s1);
        r4 = r4 && same(o.before, o.after) && same(s0, s1);
        {
            const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 }, k = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 4, 160, 1, 0 };
            fd_cmd_apply(&h, nm, 10, &R);
            r5 = fd_cmd_apply(&k, 0, 0, &R) && P.t[4].na == 2 && plays(4, P.t[4].arr[0].clip, "TWO") && plays(4, P.t[4].arr[1].clip, "ONE") && P.t[3].na == 2;
        }
        done(&o);
        snprintf(why, sizeof why, "laid %d, moved %d, the move undone exactly %d, two moved at once and undone %d (rows then %d, %d), two held and pasted %d; \"%s\"", r1, r2, r3, r4, n3, n4, r5, R.err);
        ok("604: on the timeline an audio track's items are laid, moved, moved together and pasted on another audio track's row, their sounds with them, each one step of undo",
           r1 && r2 && r3 && r4 && r5, why);
    }
}
/* what is copied keeps the sound it had, whatever an undo puts in its place (640) */
static void test_held_undone(void)
{
    static char s0[8000], s1[8000], s2[8000], s3[8000];
    static const char *const W[4] = { "a copied scene", "a held clip", "a held clip, the other track's sixteen places full", "held items" };
    char why[900], nm[200];
    int w;
    for (w = 0; w < 4; w++) {
        turn o;
        double a, b;
        int i, c = 6, au;
        au_setup();
        for (i = 0; i < 16 && w == 2; i++)
            snd(4, i, "OTHER", 9000 + i, 5 + i);
        a = au_rms(3, 0);
        if (w == 3) {                                   /* an item of it laid on track 5, held, the laying undone */
            const uint8_t it[5] = { 4, 32, 0, 0, 0 };
            const fd_cmd lay = { FC_ARR_LAY, 0, 0, 4, -1, -1, 3, 32, 16, 0, 0 }, hold = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 };
            fd_cmd_apply(&lay, 0, 0, &R), fd_cmd_apply(&hold, it, 5, &R);
        } else {
            C(w ? FC_CLIP_COPY : FC_CLIP_MOVE, 3, 0, 4, 5, 0, 0);
            w ? C(FC_CLIP_HOLD, 4, 5, 0, 0, 0, 0) : C(FC_SCENE_OP, -1, -1, 5, 0, 0, 0);
        }
        UNDO();
        snds(s0, sizeof s0), o.before = text();
        o.res = w == 3 ? C(FC_ARR_GROUP, -1, -1, 4, 64, 0, 0) : w ? C(FC_CLIP_PUT, 4, 6, 0, 0, 0, 0) : C(FC_SCENE_OP, -1, -1, 6, 1, 0, 0);
        o.after = text(), snds(s1, sizeof s1);
        UNDO();
        {
            char *u = text(), *rd;
            snds(s2, sizeof s2);
            REDO();
            rd = text(), snds(s3, sizeof s3);
            o.undo_ok = same(u, o.before) && same(s0, s2), o.redo_ok = same(rd, o.after) && same(s1, s3);
            free(u), free(rd);
        }
        if (w == 3)
            i = m_arr_at(&P.t[4].tl, 64), c = i < 0 ? 0 : P.t[4].arr[i].clip;
        au = P.t[4].clip[c].au;
        b = w == 3 ? a : au_rms(4, c);                  /* (an item's own clip is launched from no slot) */
        snprintf(why, sizeof why, "result %d; clip %d plays place %d (%s); heard %.4f, %.4f before; undo %s, redo %s", o.res, c, au, au ? d_sample_name(4, au - 1) : "", b, a,
                 o.undo_ok ? "exact" : "DIFFERS", o.redo_ok ? "exact" : "DIFFERS");
        snprintf(nm, sizeof nm, "640: %s pasted after the undo that emptied its place plays the sound it had; undo and redo are exact, sounds and all", W[w]);
        ok(nm, o.res >= 0 && plays(4, c, "TWO") && a > 0.001 && fabs(a - b) < a * 0.002 && o.undo_ok && o.redo_ok, why);
        done(&o);
    }
    {   /* redone, it is at home: no second place; a sound that is nowhere any more: refused, nothing changed */
        char *x, *y;
        int one, res;
        au_setup();
        C(FC_CLIP_COPY, 3, 0, 4, 5, 0, 0), C(FC_CLIP_HOLD, 4, 5, 0, 0, 0, 0);
        UNDO(), REDO();
        C(FC_CLIP_PUT, 4, 6, 0, 0, 0, 0);
        one = plays(4, 6, "TWO") && P.t[4].clip[6].au == P.t[4].clip[5].au;
        au_setup();
        snd(4, 2, "NEW", 12000, 9), C(FC_AUDIO_CLIP, 4, 5, 0, 2, 0, 0), C(FC_CLIP_HOLD, 4, 5, 0, 0, 0, 0);
        UNDO();
        x = text(), res = C(FC_CLIP_PUT, 4, 6, 0, 0, 0, 0), y = text();
        snprintf(why, sizeof why, "redone, its place kept %d; nowhere: %d (%s), nothing changed %d", one, res, R.err, same(x, y));
        ok("640: undone and redone, a held clip plays its place again; one whose sound the project no longer has is refused, nothing changed", one && res == -1000 && same(x, y), why);
        free(x), free(y);
    }
}
/* CLIP_LOOP past the last step on an audio track's empty clip: the last page, as on a track of notes the last step (641) */
static void test_loop_past(void)
{
    const fd_cmd ld = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    char why[500], *x, *y, *at;
    fd_clip e, s, n, f;
    int kept;
    au_setup();
    C(FC_CLIP_LOOP, 3, 7, 256, 26, 0, 0), e = P.t[3].clip[7];
    C(FC_CLIP_LOOP, 3, 0, 300, 26, 0, 0), s = P.t[3].clip[0];
    C(FC_CLIP_LOOP, 1, 7, 256, 26, 0, 0), n = P.t[1].clip[7];
    C(FC_CLIP_LOOP, 5, 7, 21, 24, 0, 0), C(FC_TRACK_TYPE, 5, -1, TY_AUDIO, 0, 0, 0);      /* (a clip of notes' loop, its track an audio track since) */
    kept = P.t[5].clip[7].lo;
    x = text();                                         /* a file as beta 24 saved one */
    y = malloc(strlen(x) + 100);
    at = strstr(x, "\"la\":15,\"len\":16");
    f = e, f.lo = 99;
    if (at) {
        sprintf(y, "%.*s\"la\":15,\"lo\":15,\"len\":1%s", (int)(at - x), x, at + 16);
        fd_cmd_apply(&ld, y, (int)strlen(y), &R), f = P.t[3].clip[7].la == 15 ? P.t[3].clip[7] : P.t[3].clip[0];
    }
    kept = kept == 5 && P.t[5].clip[7].lo == 5 && P.t[5].clip[7].len == 24;
    snprintf(why, sizeof why, "kept %d; empty: page %d step %d, %d long; with a sound: %d %d, %d; notes: %d %d, %d; opened from a file that has it at step 255: %d %d, %d", kept, e.la, e.lo, e.len, s.la, s.lo, s.len, n.la, n.lo, n.len, f.la, f.lo, f.len);
    ok("641: a loop asked past step 255 begins on the last page of an audio track's clip, empty or not, on the last step of a clip of notes; a file with the broken one opens on its page, any other loop as it was",
       e.la == 15 && !e.lo && e.len == 16 && !s.lo && n.la == 15 && n.lo == 15 && n.len == 1 && f.la == 15 && !f.lo && f.len == 16 && kept, why);
    free(x), free(y);
}
/* a scene's row taken out, another clip chosen, then undo and redo (642) */
static void test_row_last_mark(void)
{
    char why[300], *x, *y;
    int m0, m1;
    fresh();
    C(FC_LAUNCH, 4, 15, 1, 0, 0, 0);                    /* scene 16's empty slot chosen, and so a clip */
    C(FC_SCENE_OP, -1, -1, 15, 3, 0, 0);                /* that row taken out: the slot stays chosen */
    C(FC_LAUNCH, 4, 14, 1, 0, 0, 0);
    x = text(), m0 = P.t[4].clip[15].used;
    UNDO(), REDO();
    y = text(), m1 = P.t[4].clip[15].used;
    snprintf(why, sizeof why, "scene 16's slot a clip %d, after undo and redo %d; the project the same %d", m0, m1, same(x, y));
    ok("642: a scene's row taken out and another clip launched, undo then redo give the project back whole", m0 == 1 && m1 == 1 && same(x, y), why);
    free(x), free(y);
}

/* BAKE of a clip whose first note is early (812): it comes out where it is, once a round, its nudge kept; it stood on the line and again at the end */
static void baked(int bars, const char *want, const char *name)
{
    char s[300] = "";
    const fd_clip *c = &P.t[1].clip[0];
    int i;
    fresh();
    C(FC_NOTE_PUT, 1, 0, 0, 60, 110, 24), C(FC_NOTE_EDIT, 1, 0, 0, 60, 3, -12), C(FC_NOTE_PUT, 1, 0, 4, 64, 110, 24), C(FC_NOTE_PUT, 1, 0, 15, 67, 110, 24), C(FC_NOTE_EDIT, 1, 0, 15, 67, 3, 10);
    C(FC_BAKE, 1, 0, bars, 0, 0, 0);
    for (i = 0; i < c->nn; i++)
        snprintf(s + strlen(s), sizeof s - strlen(s), " %d%+d/%d", c->n[i].step, c->n[i].micro, c->n[i].pitch);
    ok(name, !strcmp(s, want), s);
}
static void test_bake_early(void)
{
    baked(1, " 0-12/60 4+0/64 15+10/67", "812: BAKE keeps an early first note where it is, once");
    baked(2, " 0-12/60 4+0/64 15+10/67 16-12/60 20+0/64 31+10/67", ".. and once a round into two bars");
}
/* a row of the timeline that is full, and the timeline's end (813): what does not fit is refused in words before anything is cut, taken off or made */
static int no813(int op, int t, int pad, int a, int b, int d, float v, const char *words, char *det, size_t nd)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, (int16_t)pad, a, b, d, v };
    char *before = text(), *after;
    const int d0 = u_depth(), done_ = (R.err[0] = 0, fd_cmd_apply(&k, 0, 0, &R));
    int pass;
    after = text();
    pass = !done_ && !strncmp(R.err, words, sizeof R.err - 1) && same(before, after) && u_depth() == d0;
    if (!pass)
        snprintf(det + strlen(det), nd - strlen(det), "%s (pad %d, %d, %d, %d): %s \"%s\"%s; ", fd_cmd_name(op), pad, a, b, d, done_ ? "DONE" : "refused", R.err, same(before, after) && u_depth() == d0 ? "" : ", CHANGED");
    free(before), free(after);
    return !pass;
}
static void fill813(int t, int n, int own)              /* n items: the first four bars long, the others a bar each with a bar free after it */
{
    int i;
    C(FC_ARR_LAY, t, -1, 0, 64, 0, 0);
    for (i = 1; i < n; i++)
        C(FC_ARR_LAY, t, -1, 64 + 32 * i, 16, 0, 0);
    if (own)
        C(FC_ARR_EDIT, t, -1, 0, 6, 0, 0), C(FC_ARR_EDIT, t, -1, 96, 6, 0, 0);
}
static void test_full813(void)
{
    static const char *const FULL = "No room on the timeline: a track has 64 items", *const END = "That does not fit on the timeline";
    char why[700], det[500] = "";
    int bad = 0, n, k, own;
    for (own = 0; own < 2; own++) {                     /* the item split and copied: linked to its session clip, and one of its own (its copy is made last) */
        fresh();
        notes(1, 0, 3), notes(2, 0, 2), notes(1, 1, 1);
        fill813(1, 64, own);
        C(FC_ARR_LAY, 2, -1, 80, 16, 0, 0);
        n = P.t[1].tl.na;
        bad += n != 64;
        bad += no813(FC_ARR_EDIT, 1, -1, 0, 3, 32, 0, FULL, det, sizeof det);       /* a split */
        bad += no813(FC_ARR_EDIT, 1, -1, 96, 4, 0, 0, FULL, det, sizeof det);        /* a copy after it, onto free bars */
        bad += no813(FC_ARR_LAY, 1, -1, 64, 16, 1, 0, FULL, det, sizeof det);       /* laid on free bars */
        bad += no813(FC_ARR_LAY, 1, -1, 16, 16, 1, 0, FULL, det, sizeof det);       /* .. and inside the long item, which it would cut round */
        bad += no813(FC_ARR_LAY, 1, 2, 64, 16, 0, 0, FULL, det, sizeof det);        /* another track's clip */
        bad += no813(FC_ARR_PUT, 1, -1, 4, 1, 1, 0, FULL, det, sizeof det);         /* by bars */
        bad += no813(FC_ARR_EDIT, 2, 1, 80, 8, 64, 0, FULL, det, sizeof det);       /* moved here from another track: it stays there */
    }
    snprintf(why, sizeof why, "%d items; %s", n, bad ? det : "all refused, each item where it was");
    ok("813: a row of 64 items: a split, a copy, a clip laid, laid by bars or moved here from another track refused, nothing changed", !bad, why);
    /* what covers one whole takes no more than there are; and with 63 each is done */
    bad = 0, det[0] = 0;
    fresh(), notes(1, 0, 3), notes(1, 1, 1), notes(2, 0, 2), fill813(1, 64, 0);
    C(FC_ARR_LAY, 2, -1, 80, 16, 0, 0);
    bad += C(FC_ARR_LAY, 1, -1, 96, 16, 1, 0) < 0 || P.t[1].tl.na != 64;
    bad += C(FC_ARR_PUT, 1, -1, 8, 1, 1, 0) < 0 || P.t[1].tl.na != 64;
    bad += C(FC_ARR_EDIT, 1, -1, 160, 0, 176, 0) < 0 || P.t[1].tl.na != 64;      /* moved on its own row */
    n = bad;
    for (k = 0; k < 5; k++) {
        static const int E[5][5] = { { FC_ARR_EDIT, 0, 3, 32, 0 }, { FC_ARR_EDIT, 96, 4, 0, 0 }, { FC_ARR_LAY, 64, 16, 1, 0 }, { FC_ARR_PUT, 4, 1, 1, 0 }, { FC_ARR_EDIT, 80, 8, 64, 1 } };
        const int from = E[k][4] ? 2 : 1;
        fd_cmd c = { (uint16_t)E[k][0], 0, 0, (int16_t)from, -1, -1, -1, E[k][1], E[k][2], E[k][3], 0 };
        c.pad = (int16_t)(E[k][4] ? 1 : -1);
        fresh(), notes(1, 0, 3), notes(1, 1, 1), notes(2, 0, 2), fill813(1, 63, 0);
        C(FC_ARR_LAY, 2, -1, 80, 16, 0, 0);
        if (!fd_cmd_apply(&c, 0, 0, &R) || P.t[1].tl.na != 64)
            bad++, snprintf(det + strlen(det), sizeof det - strlen(det), "%d of 63: %d items \"%s\"; ", k, P.t[1].tl.na, R.err);
    }
    snprintf(why, sizeof why, "on 64 %d wrong of 3, on 63 %d of 5. %s", n, bad - n, det);
    ok("813: .. a clip over one of the 64 whole, and each of them on a row of 63, done", !bad, why);
    /* nothing begins past the timeline's end: an item was taken off its row and laid nowhere */
    bad = 0, det[0] = 0;
    fresh(), notes(1, 0, 3), notes(2, 0, 2);
    C(FC_ARR_LAY, 1, -1, FD_ARR_END - 32, 64, 0, 0), C(FC_ARR_LAY, 2, -1, 0, 16, 0, 0);
    bad += P.t[1].tl.na != 1 || P.t[2].tl.na != 1;
    bad += no813(FC_ARR_EDIT, 1, -1, FD_ARR_END, 0, FD_ARR_END + 1, 0, END, det, sizeof det);
    bad += no813(FC_ARR_EDIT, 1, -1, FD_ARR_END, 2, FD_ARR_END + 8, 0, END, det, sizeof det);
    bad += no813(FC_ARR_EDIT, 1, -1, FD_ARR_END, 3, FD_ARR_END + 8, 0, END, det, sizeof det);
    bad += no813(FC_ARR_EDIT, 1, -1, FD_ARR_END, 4, 0, 0, END, det, sizeof det);
    bad += no813(FC_ARR_EDIT, 2, 1, 0, 8, FD_ARR_END + 16, 0, END, det, sizeof det);
    bad += no813(FC_ARR_LAY, 1, -1, FD_ARR_END + 16, 16, 0, 0, END, det, sizeof det);
    bad += no813(FC_ARR_PUT, 1, -1, FD_ARR_END / 16 + 1, 1, 0, 0, END, det, sizeof det);
    bad += no813(FC_ARR_MOVE, 2, -1, 0, FD_ARR_END / 16 + 1, 1, 0, END, det, sizeof det);
    bad += no813(FC_ARR_PUT, 1, -1, 0, 0, 0, 0, "No such clip, or no length", det, sizeof det);
    bad += no813(FC_ARR_PUT, 1, -1, 0, 1, FD_NCA, 0, "No such clip, or no length", det, sizeof det);
    snprintf(why, sizeof why, "%s", bad ? det : "ten refused, both items where they were");
    ok("813: nothing is moved, split, cut, copied or laid to begin past the timeline's end, nothing changed", !bad, why);
}
/* the session written into a row of the timeline that is full, or fills up while it is written (813) */
static int same_arr(const fd_tline *x, const fd_tline *y) { return x->na == y->na && !memcmp(x->arr, y->arr, sizeof x->arr[0] * x->na); }
static void grid813(int t, int n, int bars)             /* n items one after another, each of `bars` bars, of clips 1 and 2 in turn */
{
    int i;
    for (i = 0; i < n; i++)
        C(FC_ARR_LAY, t, -1, 16 * bars * i, 16 * bars, i & 1, 0);
}
static void perform813(int t, int clip, int from16, double seconds)      /* clip launched, the clock run from from16 with the session written, and stopped */
{
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    C(FC_LAUNCH, t, clip, 1, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, from16, 0, 1, 0);
    C(FC_ARR_REC, -1, -1, 1, 0, 0, 0);
    C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(seconds);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_REC, -1, -1, 0, 0, 0, 0);
}
static void test_full_written813(void)
{
    static fd_tline was, was2;
    char why[700];
    int n0, told, a, b = 0, c, e, i, len, whys, t;
    /* 64 items of four bars, clip 3 performed from bar 2 for five bars: no room to cut the first one round. The row stays whole and it is told once, by its own reason */
    fresh(), notes(1, 0, 1), notes(1, 1, 1), notes(1, 2, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    grid813(1, 64, 4), was = P.t[1].tl, n0 = q_rec_lost();
    perform813(1, 2, 16, 5.2);
    told = q_rec_lost() - n0, whys = q_rec_lost_why(), a = same_arr(&was, &P.t[1].tl);
    snprintf(why, sizeof why, "%d items (64), as they were %d, told %d (1), why %d (3), the page's word for why %d (3)", P.t[1].tl.na, a, told, whys, (int)w_state()[15] >> 12 & 3);
    ok("813: the session performed into the middle of an item of a full row: the row stays as it is, told once, why: a track has 64 items", a && was.na == 64 && told == 1 && whys == 3 && ((int)w_state()[15] >> 12 & 3) == 3, why);
    /* with 63 it is as with 64: cut round, and the clip, are two more; not even its last sixteenth, where one alone would fit, is written over */
    fresh(), notes(1, 0, 1), notes(1, 1, 1), notes(1, 2, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    grid813(1, 63, 4), was = P.t[1].tl, n0 = q_rec_lost();
    perform813(1, 2, 16, 5.2);
    told = q_rec_lost() - n0, a = same_arr(&was, &P.t[1].tl), b = P.t[1].tl.na;
    /* .. and a track at rest, whose silence would cut that item round */
    fresh(), notes(1, 0, 1), notes(1, 1, 1), notes(1, 2, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    grid813(1, 64, 4), was = P.t[1].tl;
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 16, 0, 1, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    play(4.2), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    c = same_arr(&was, &P.t[1].tl);
    snprintf(why, sizeof why, "63 items: as they were %d (%d of them), told %d (1); at rest over 64: as they were %d", a, b, told, c);
    ok("813: .. nor into one of 63 items, nor a track's rest into one of 64, nor the last sixteenth of either", a && b == 63 && told == 1 && c, why);
    /* what fits is written as before: over items one after another where there is one place free; and into a row of 32 */
    fresh(), notes(1, 0, 1), notes(1, 1, 1), notes(1, 2, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    grid813(1, 63, 1), n0 = q_rec_lost();
    perform813(1, 2, 16, 4.0);
    told = q_rec_lost() - n0;
    for (i = 0, a = 0, len = 0; i < P.t[1].tl.na; i++)
        if (P.t[1].tl.arr[i].clip == 2)
            a++, len = P.t[1].tl.arr[i].len, b = (int)P.t[1].tl.arr[i].at;
    c = P.t[1].tl.na;
    fresh(), notes(1, 0, 1), notes(1, 1, 1), notes(1, 2, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    grid813(1, 32, 4), n0 = q_rec_lost();
    perform813(1, 2, 16, 5.0);
    for (i = 0, e = 0; i < P.t[1].tl.na; i++)
        e += P.t[1].tl.arr[i].clip == 2 && P.t[1].tl.arr[i].at == 16 && P.t[1].tl.arr[i].len > 64;
    snprintf(why, sizeof why, "over 63 of a bar: %d of clip 3 (1), from %d (16), %d long, %d items, told %d (0); over 32 of four bars: %d (1), told %d (0)", a, b, len, c, told, e, q_rec_lost() - n0);
    ok("813: .. and what fits is written as ever: over the items of a row with one place free, and into one with room", a == 1 && b == 16 && len >= 48 && c <= 64 && !told && e == 1 && q_rec_lost() == n0, why);
    /* a launch a bar, 80 of them, onto an empty row: 64 items, and the rest told of once; the next launch is asked anew once there is room */
    fresh(), notes(1, 0, 1), notes(1, 1, 1), C(FC_TEMPO, -1, -1, 0, 0, 0, 240), C(FC_LAUNCH_AT, -1, -1, 0, 0, 0, 0);
    n0 = q_rec_lost();
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0), C(FC_ARR_REC, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    for (i = 1; i <= 80; i++)
        play(1.0), C(FC_LAUNCH, 1, i & 1, 1, 0, 0, 0);
    a = P.t[1].tl.na, told = q_rec_lost() - n0, whys = q_rec_lost_why(), was2 = P.t[1].tl;
    for (i = 40; i < 44; i++)
        C(FC_ARR_EDIT, 1, -1, 16 * i, 5, 0, 0);
    b = P.t[1].tl.na;
    C(FC_LAUNCH, 1, 0, 1, 0, 0, 0), play(3.0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    c = P.t[1].tl.na;
    snprintf(why, sizeof why, "%d items (64), told %d (1), why %d (3); four taken out: %d, and what is launched then written: %d (61)", a, told, whys, b, c);
    ok("813: launches written until the row is full, told once; with room again, the next launch is written", a == 64 && told == 1 && whys == 3 && c == b + 1, why);
    /* eight rows found full at one sixteenth: one count (the page has three bits of it) */
    fresh(), C(FC_TEMPO, -1, -1, 0, 0, 0, 240);
    for (t = 0; t < 8; t++)
        notes(t, 0, 1), notes(t, 1, 1), notes(t, 2, 1), grid813(t, 64, 4), C(FC_LAUNCH, t, 2, 1, 0, 0, 0);
    n0 = q_rec_lost(), was = P.t[0].tl;
    perform813(1, 2, 16, 1.0);
    for (t = 0, a = 0; t < 8; t++)
        a += same_arr(&was, &P.t[t].tl);
    told = q_rec_lost() - n0;
    snprintf(why, sizeof why, "%d rows as they were (8), told %d (1)", a, told);
    ok("813: .. eight rows found full at once are one count", a == 8 && told == 1, why);
}

int main(void)
{
    test_full813();
    test_full_written813();
    test_within();
    test_bake_early();
    test_audio_across();
    test_held_undone();
    test_loop_past();
    test_row_last_mark();
    test_move();
    test_copy();
    test_paste();
    test_delete();
    test_rows();
    test_exact();
    test_words();
    test_limit();
    test_strips();
    test_lanes();
    test_follow();
    test_touch();
    test_ramp();
    test_arr_new();
    test_bars();
    test_bars26();
    test_points_finite();
    test_place();
    test_cut_place();
    test_room();
    test_room_sound();
    test_render_undo();
    test_held_gone();
    test_shape();
    test_heard();
    test_pins519();
    test_sclip_own();
    test_crop();
    test_pins533();
    test_pins534();
    test_pins546();
    test_pins552();
    test_pins553();
    test_pins554();
    test_row_waits();
    test_row_off();
    test_item_back();
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
