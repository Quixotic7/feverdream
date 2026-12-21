/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The clip commands in random order (docs/REFACTOR-SPEC.md, phase 2, 2.6): make clip-fuzz.
 *
 * From fixed seeds, a random sequence of REC_CLIP (start, end at the bar, end now), the transport's Record on and off,
 * LAUNCH, a track's stop and STOP_ALL, CLIP_MOVE, CLIP_COPY, CLIP_HOLD and CLIP_PUT, CLIP_OP 0, SCENE_OP 0 to 3, UNDO,
 * REDO and time passing (blocks of q_process, as the page renders them), on the demo project with timeline items and
 * own clips laid on two tracks by the test. The strips are in it too (docs/ARRANGER-STRIPS-SPEC.md 2, docs/M0-AUDIT.md 515): clips of locks on
 * return A and the master, their items and an own clip; every clip command above names a strip (FD_NT + s) as often as a track, and ARR_LAY (from
 * the same track or strip, or another), ARR_EDIT 0 to 8 and ARR_MODE come into the sequences, on tracks and strips alike; CLIP_LOOP and CLIP_SPAN
 * too (a loop from any step: docs/BETA19-SPEC.md 4, audit 531), and CLIP_OP 4 and 5 (crop to the loop, the loop into a new clip: 5, 532); TRACK_COLOUR
 * (548) and a row's height (550); the timeline's lanes, their points, spans and ramps, on tracks and strips (686). After every step the rules below are checked; on a failure, the seed and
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
 *   item      every timeline item names a used clip, a track's and a strip's
 *   src       every used own clip's src is a session slot (0..15) or 255, a track's and a strip's
 *   splayer   a strip's player: what it plays or waits to play, if a clip of its timeline's own (16 to 79), is a used one, unless anything waits
 *             on its launch time (as a track's). Its session clips are not checked: it holds its chosen clip, used or not
 *   recslot   the recording's slot is a slot of the session
 *   loop      every used clip's loop, a track's and a strip's: its step on its first page (lo) 0..15, its length at least 1, its end within
 *             step 256 and within the clip's pages, at most 16 pages; an audio clip's and an audio track's clips' lo 0 (531)
 *   refusal   a refused command changed nothing: the project (its text), the journal's depths, the recording
 *             (q_rec_clip, q_rec_slot and its wait, q_rec_sel0, q_rec_ending) and the players
 *   undo      an UNDO then a REDO gives the project's text back exactly. Checked after every step while no REC_CLIP
 *             recording runs (an undo that reaches its clip ends it first, on purpose: RC_ENDS). Undo and redo give a
 *             track's chosen clip back as the command found or left it (audit 454, answer B): where a LAUNCH came after
 *             the step undone, the chosen clips are left out of the comparison (G3). When each step was made is kept
 *             by the test beside the journal, from its depths (a push onto a full journal is taken to be any clip
 *             command, REC_CLIP or row command that took, or time that made a step). The used marks of the chosen slots
 *             compared there are put back as they were before the undo (547)
 *
 * Before the seeds, the shortest sequences of seeds that once failed by the test's own fault are run (pins, 547).
 *
 * Nothing is let pass. While Builder E's phase 2 was being merged, the rules today's engine broke on purpose (the owner's
 * answers 3, 4 and 6, the own-clip delete) and this test's findings (F1, F3, F4, H1 to H3) were let pass by name; each
 * left the list as its fix came in (docs/M0-AUDIT.md 502 to 504). */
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
       S_PUT, S_DELETE, S_SCENE, S_UNDO, S_REDO, S_TIME, S_LAY, S_EDIT, S_MODE, S_LOOP, S_SPAN, S_CROP, S_NEWLOOP, S_COLOUR, S_HEIGHT, S_NEW, S_BARS, S_ALOOP, S_RECTL, S_LPOINT, S_LSPAN, S_LRAMP, S_LANE, S_PASTE, S_GROUP, S_N };
static const char *const S_NAME[S_N] = { "REC_CLIP", "RECORD 2 (end at the bar)", "RECORD 0 (end now)", "RECORD 1", "RECORD 0",
    "LAUNCH", "LAUNCH -1 (stop)", "STOP_ALL", "CLIP_MOVE", "CLIP_COPY", "CLIP_HOLD", "CLIP_PUT", "CLIP_OP 0", "SCENE_OP",
    "UNDO", "REDO", "time", "ARR_LAY", "ARR_EDIT", "ARR_MODE", "CLIP_LOOP", "CLIP_SPAN", "CLIP_OP 4 (crop)", "CLIP_OP 5 (the loop into a new clip)",
    "TRACK_COLOUR", "ARR_VIEW 3 (the row's height)", "ARR_NEW", "ARR_BARS", "ARR_LOOP", "REC_TL",
    "ARR_LANE", "ARR_SPAN", "ARR_RAMP", "ARR_ALANE", "ARR_GROUP 3, then 6 or 4", "ARR_GROUP 0" };
typedef struct { uint8_t kind; int8_t t, c, a, b; int16_t n; } step;

enum { R_PLAYER, R_CHOSEN, R_ITEM, R_SRC, R_RECSLOT, R_REFUSAL, R_UNDO, R_SPLAYER, R_LOOP, R_SOUND, R_LANE, R_N };
static const char *const R_NAME[R_N] = { "player", "chosen", "item", "src", "recslot", "refusal", "undo", "splayer", "loop", "sound", "lane" };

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
static int used(int t, int c) { return c >= 0 && c < FD_NCA && m_tclips(&P, t)[c].used; }     /* (t FD_NT + s: a strip's) */
static int CP(int op, int t, int c, int pad, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, (int16_t)pad, a, b, d, v };
    return fd_cmd_apply(&k, 0, 0, &R) ? 1 : 0;
}
static void slock(int s, int c, int step, float v)      /* a lock on strip s's MIX level, on that step of its clip c */
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)(FD_NT + s), (int16_t)c, -1, -1, 0, step, (int32_t)SX_MIX_INST(s), v };
    fd_cmd_apply(&k, 0, 0, &R);
}

/* The seeds' second half (604): three audio tracks, so clips go between them by every way there is. Each sounding clip is called what its sound is called, so
 * the rule "sound" can tell, after any edits, undos and redos, that a clip plays the sound it had. Track 5 holds sixteen sounds and plays all but one: what comes
 * to it takes the place of one whose clip has gone, which undo gives back, or is refused */
static int g_au;
static void snd(int t, int place, int no)
{
    static struct { char name[24]; float f[600]; } b;
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, (int16_t)t, -1, -1, -1, place, 0, 0, 0 };
    int i;
    memset(&b, 0, sizeof b), snprintf(b.name, sizeof b.name, "S%d", no);
    for (i = 0; i < 500 + no; i++)
        b.f[i] = 0.2f * (float)((i * (7 + no)) % 97) / 97.0f;
    fd_cmd_apply(&k, &b, 24 + 4 * (500 + no), &R);
}
static void au_clip(int t, int c, int place)
{
    C(FC_AUDIO_CLIP, t, c, 0, place, 0, 0);
    snprintf(P.t[t].clip[c].name, sizeof P.t[t].clip[c].name, "%s", d_sample_name(t, place));
}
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
    /* the strips: clips of locks on return A and the master, their items, an own clip of each (515) */
    for (i = 0; i < 4; i++)
        slock(0, 0, i * 4, 0.2f * (float)i), slock(0, 1, i, 0.5f), slock(2, 2, i * 2, 0.1f * (float)i);
    C(FC_ARR_PUT, FD_NT, -1, 0, 2, 0, 0);
    C(FC_ARR_PUT, FD_NT, -1, 2, 2, 1, 0);
    C(FC_ARR_PUT, FD_NT + 2, -1, 1, 2, 2, 0);
    C(FC_ARR_EDIT, FD_NT, -1, 32, 6, 0, 0);
    C(FC_ARR_EDIT, FD_NT + 2, -1, 16, 6, 0, 0);
    if (g_au) {
        for (i = 2; i < 5; i++)
            C(FC_TRACK_TYPE, i, -1, 4, 0, 0, 0), C(FC_TRACK_TYPE, i, -1, TY_AUDIO, 0, 0, 0);
        for (i = 0; i < 6; i++)
            snd(2, i, i), snd(3, i, 10 + i);
        for (i = 0; i < 16; i++)
            snd(4, i, 20 + i);
        for (i = 0; i < 4; i++)
            au_clip(2, i, i), au_clip(3, i, i);
        for (i = 0; i < 15; i++)
            au_clip(4, i, i);
        C(FC_ARR_PUT, 2, -1, 0, 1, 0, 0), C(FC_ARR_PUT, 3, -1, 1, 2, 1, 0), C(FC_ARR_PUT, 4, -1, 0, 1, 2, 0);
        C(FC_ARR_EDIT, 3, -1, 16, 6, 0, 0);
    }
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

/* the timeline's lanes (686): a point put, taken out, a lane cleared; a span taken out; a ramp; a lane made or taken out. By the mixer's value or by the
 * lane's number, on tracks and strips; now and then of a device's value, past the lanes there are, or no number: refused. g_lstep: it kept a step of undo */
static int g_lstep;
static int lane_edit(const step *s)
{
    const fd_tline *const tl = m_tl(&P, s->t);
    const float v = s->c == 15 ? INFINITY : (float)(s->c % 11) / 10.0f;
    const int nal = tl->nal;
    int ok = 0;
    g_lstep = 1;
    if (s->kind == S_LPOINT) {                          /* a: 0 put (one of three with a second point, one stroke), 1 taken out, 2 the lane cleared. b: the mixer's value, or 5 and up a lane's number */
        fd_cmd k = { FC_ARR_LANE, 0, 0, s->t, -1, -1, (int16_t)(s->b >= 5 ? s->b - 5 : -1), s->a, s->b >= 5 ? 0 : s->b, s->n, v };
        ok = fd_cmd_apply(&k, 0, 0, &R) ? 1 : 0;
        if (ok && !s->a && s->c % 3 == 0) {
            k.flags = FD_CF_CONT, k.d += 4, k.v = 0.5f;
            fd_cmd_apply(&k, 0, 0, &R);
        }
    } else if (s->kind == S_LSPAN)
        ok = CP(FC_ARR_SPAN, s->t, -1, s->b, s->n, 0, s->n + 4 * s->c, 0);
    else if (s->kind == S_LRAMP) {                      /* from what the lane holds (c odd), or a start of its own; bent by a */
        const fd_cmd k = { FC_ARR_RAMP, 0, 0, s->t, -1, -1, s->b, s->n, 25 * s->a, s->n + 1 + 3 * s->c, v };
        const float from = s->c == 14 ? NAN : 0.3f;
        ok = fd_cmd_apply(&k, &from, s->c & 1 ? 0 : 4, &R) ? 1 : 0;
    } else {                                            /* a lane made (a 0: of the mixer's value b, or b 6 and up a value of the track's instrument), or lane b taken out (a 1) */
        const uint32_t in = !s->a && s->b >= 6 && s->t < FD_NT ? m_src_inst(&P.t[s->t], m_cur_slot(&P.t[s->t])) : 0;
        ok = CP(FC_ARR_ALANE, s->t, -1, s->b, s->a, s->b >= 6 ? s->b - 6 : s->b, (int)in, 0);
        g_lstep = tl->nal != nal;                       /* (one that was there is only shown: no step) */
    }
    return ok;
}
/* up to three of a row's items moved at once, two of three times the first given a start and a length of its own (ARR_GROUP 0, pad 1: 688) */
static int group(const step *s)
{
    const fd_tline *const tl = m_tl(&P, s->t);
    uint8_t b[15];
    int i, n = 0;
    fd_cmd k = { FC_ARR_GROUP, 0, 0, -1, (int16_t)(4 * s->c), -1, (int16_t)(s->n % 3 != 0), 0, 8 * s->a, s->b % 3 - 1, (float)(4 * (s->n % 40) - 4) };
    for (i = 0; i < tl->na && n < 1 + s->b / 3; i++, n++) {
        const int at = (int)tl->arr[(i + s->n) % tl->na].at;
        b[n * 5] = (uint8_t)s->t, b[n * 5 + 1] = (uint8_t)at, b[n * 5 + 2] = (uint8_t)(at >> 8), b[n * 5 + 3] = (uint8_t)(at >> 16), b[n * 5 + 4] = 0;
    }
    g_lstep = 1;
    return fd_cmd_apply(&k, b, n * 5, &R) ? 1 : 0;
}
/* up to three of a row's items held, then laid from sixteenth n, a rows from there: with room made on their rows (c 0), on every row and for the loop (1), or over what is there (2) (720) */
static int paste(const step *s)
{
    const fd_tline *const tl = m_tl(&P, s->t);
    const fd_cmd h = { FC_ARR_GROUP, 0, 0, -1, -1, -1, -1, 3, 0, 0, 0 };
    uint8_t b[15];
    int i, n = 0;
    for (i = 0; i < tl->na && n < 1 + s->b; i++, n++) {
        const int at = (int)tl->arr[(i + s->n) % tl->na].at;
        b[n * 5] = (uint8_t)s->t, b[n * 5 + 1] = (uint8_t)at, b[n * 5 + 2] = (uint8_t)(at >> 8), b[n * 5 + 3] = (uint8_t)(at >> 16), b[n * 5 + 4] = 0;
    }
    g_lstep = 1;
    return fd_cmd_apply(&h, b, n * 5, &R) && C(FC_ARR_GROUP, -1, -1, s->c == 2 ? 4 : 6, s->n, s->a, s->c == 1);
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
    case S_COPY: return C(FC_CLIP_COPY, s->t, s->c, g_au && s->c >= FD_NC && !used(s->t, s->c) ? -1 : s->a, s->b, 0, 0);     /* (604: an own clip's slot let go holds what it held, which no one can copy: refused here) */
    case S_HOLD: return C(FC_CLIP_HOLD, s->t, s->c, 0, 0, 0, 0);
    case S_PUT: return C(FC_CLIP_PUT, s->t, s->c, 0, 0, 0, 0);
    case S_DELETE: return C(FC_CLIP_OP, s->t, s->c, 0, 0, 0, 0);
    case S_SCENE: return C(FC_SCENE_OP, -1, -1, s->a, s->b, 0, 0);
    case S_UNDO: return C(FC_UNDO, -1, -1, 0, 0, 0, 0);
    case S_REDO: return C(FC_UNDO, -1, -1, 1, 0, 0, 0);
    case S_TIME: pass_time(s->n); return 1;
    case S_LAY: return CP(FC_ARR_LAY, s->t, -1, s->a, s->n, 16 * (1 + s->b % 3), s->c, 0);     /* (from an empty slot too: refused, the design session's answer 5) */
    case S_EDIT: return CP(FC_ARR_EDIT, s->t, -1, s->a, s->n, s->b, s->b == 8 ? s->n + 16 * (s->c % 4) : s->b == 1 ? 8 + s->c : s->n + 4 + s->c, 0);
    case S_MODE: return C(FC_ARR_MODE, -1, -1, s->a, 0, 0, 0);
    case S_LOOP: return C(FC_CLIP_LOOP, s->t, s->c, s->n, s->a, 0, 0);
    case S_SPAN: return C(FC_CLIP_SPAN, s->t, s->c, s->a, s->n, s->b, 0);
    case S_CROP: return C(FC_CLIP_OP, s->t, s->c, 4, 0, 0, 0);
    case S_NEWLOOP: return C(FC_CLIP_OP, s->t, s->c, 5, s->b, 0, 0);
    case S_COLOUR: return C(FC_TRACK_COLOUR, s->t, -1, s->t < FD_NT ? (m_track_colour(s->t) + 1 + s->a) % FD_NTCOL : s->a, 0, 0, 0);     /* (always another than it has: always a step) */
    case S_HEIGHT: return C(FC_ARR_VIEW, s->t, -1, 3, 0, s->n, 0);
    case S_NEW: return C(FC_ARR_NEW, s->t, -1, s->n, 16 * (1 + s->b), 0, 0);     /* (613) */
    case S_BARS: return C(FC_ARR_BARS, -1, -1, s->a, s->n, 4 * s->b, 0);     /* bars added or cut under the loop (614; with none, refused); b: added at a place (720; cut there, refused) */
    case S_PASTE: return paste(s);
    case S_RECTL: return C(FC_REC_TL, s->t, -1, 0, 0, 0, 0);     /* notes onto the timeline (616) */
    case S_LPOINT: case S_LSPAN: case S_LRAMP: case S_LANE: return lane_edit(s);
    case S_GROUP: return group(s);
    case S_ALOOP: return C(FC_ARR_LOOP, -1, -1, s->n, s->c > 0 ? s->c : 0, 1, 0);     /* the song's loop, or none (no step of undo) */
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
    for (t = 2; t < 5 && g_au; t++)                     /* a clip that has a sound plays the one it is called by (604) */
        for (i = 0; i < FD_NCA; i++) {
            const fd_clip *q = &P.t[t].clip[i];
            if (q->used && q->au && (d_sample_frames(t, q->au - 1) < 500 || strcmp(d_sample_name(t, q->au - 1), q->name)))
                NOTE(R_SOUND, 1u << t, "track %d's clip %d is called %s and plays %s", t + 1, i, q->name, d_sample_name(t, q->au - 1)), SLOT(R_SOUND, i);
        }
    for (t = 0; t < FD_NT + 3; t++)                     /* every clip's loop (531): its step on its page 0..15, within step 256, within its pages; an audio clip's on pages */
        for (i = 0; i < FD_NCA; i++) {
            const fd_clip *q = &m_tclips(&P, t)[i];
            const int e = m_clip_start(q) + q->len, tb = t < FD_NT ? t : FD_NT - 1;
            if (q->used && (q->lo > 15 || q->len < 1 || e > FD_NS || q->pages * 16 < e || q->pages > FD_NPAGE || (q->au && q->lo)
                            || (t < FD_NT && P.t[t].type == TY_AUDIO && q->lo))) {
                const int t0 = t;
                t = tb;
                NOTE(R_LOOP, 1u << tb, "%s %d's clip %d: la %d lo %d len %d pages %d", t0 < FD_NT ? "track" : "strip", t0 < FD_NT ? t0 + 1 : t0 - FD_NT, i, q->la, q->lo, q->len, q->pages);
                t = t0;
            }
        }
    for (t = 0; t < FD_NT + 3; t++) {                   /* every point: of a lane there is, one to a place, a number, the mixer's within 0 to 1; no more than a row holds (686) */
        const fd_tline *const tl = m_tl(&P, t);
        const int t0 = t, tb = t < FD_NT ? t : FD_NT - 1;
        int j, bad = tl->napt > FD_NAPT || tl->nal > FD_NAL ? 0 : -1;
        for (i = 0; i < tl->napt && bad < 0; i++) {
            const fd_apt *const q = &tl->apt[i];
            if (q->lane >= tl->nal || !isfinite(q->v) || (!tl->al[q->lane].inst && (q->v < 0 || q->v > 1)))
                bad = i;
            for (j = 0; j < i && bad < 0; j++)
                if (tl->apt[j].lane == q->lane && tl->apt[j].pos == q->pos)
                    bad = i;
        }
        if (bad >= 0) {
            t = tb;
            NOTE(R_LANE, 1u << tb, "row %d: point %d of %d, lane %d of %d, at %d: %g", t0, bad, tl->napt, tl->apt[bad].lane, tl->nal, tl->apt[bad].pos, (double)tl->apt[bad].v);
            t = t0;
        }
    }
    for (i = 0; i < 3 * FD_NCA; i++) {                 /* the strips' (515): noted on the last track's bit, the strip said */
        const int st = i / FD_NCA, ci = i % FD_NCA, h = FD_NT + st;
        const fd_play *p = &Q.sx[st];
        const fd_tline *tl = &P.stl[st];
        t = FD_NT - 1;
        if (ci < tl->na && !used(h, tl->arr[ci].clip))
            NOTE(R_ITEM, 1u << t, "strip %d's item %d (sixteenth %u) names clip %d, not used", st, ci, (unsigned)tl->arr[ci].at, tl->arr[ci].clip);
        if (ci >= FD_NC && P.sclip[st][ci].used && P.sclip[st][ci].src >= FD_NC && P.sclip[st][ci].src != 255)
            NOTE(R_SRC, 1u << t, "strip %d's own clip %d has src %d", st, ci, P.sclip[st][ci].src);
        if (!ci && ((p->clip >= FD_NC && !used(h, p->clip) && p->queued == -1) || (p->queued >= FD_NC && !used(h, p->queued))))
            NOTE(R_SPLAYER, 1u << t, "strip %d plays clip %d, queued %d (used %d, %d)", st, p->clip, p->queued, used(h, p->clip), used(h, p->queued));
    }
#undef NOTE
#undef SLOT
}

/* a clip copied or moved onto the slot it is in: taken, nothing done and no step kept (seed 83 of 548's sequences) */
static int onto_itself(const step *s) { return (s->kind == S_COPY || s->kind == S_MOVE) && s->t == s->a && s->c == s->b; }

/* one run of a sequence on a fresh engine. Returns the index of the step after which a rule failed, or -1; *rule the
 * rule, why its detail. Nothing is let pass */
static int run(const step *seq, int n, int *rule, char *why, size_t nwhy)
{
    unsigned was[R_N], now[R_N];
    int ust[64], nu = 0, rst[64], nr = 0, chose = -1;   /* the step each journal step was made by (undo, redo); the last LAUNCH */
    int i, r;
    setup();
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
        uint32_t la0, ln0;
        if (s->kind != S_TIME)
            before = text(), rec_take(&r0);
        d0 = u_depth(), rd0 = u_redo_depth();
        la0 = P.loop_a, ln0 = P.loop_n;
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
            else if (d1 != d0 || rd1 != rd0 || (took && d0 == d1 && rd1 == 0 && !onto_itself(s) && (s->kind == S_MOVE || s->kind == S_COPY || s->kind == S_PUT
                     || s->kind == S_DELETE || s->kind == S_CROP || s->kind == S_NEWLOOP || s->kind == S_REC_START || (s->kind == S_SCENE && s->b) || s->kind == S_LAY || s->kind == S_EDIT || s->kind == S_COLOUR || s->kind == S_NEW || s->kind == S_BARS || (s->kind == S_RECTL && q_rtl_clip() >= 0) || (s->kind >= S_LPOINT && s->kind <= S_GROUP && g_lstep))))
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
            if (took && (s->kind == S_LAUNCH || s->kind == S_REC_START))     /* (REC_CLIP chooses its slot as a launch does: answer 14, 517) */
                chose = i;
        }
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
        } else if (s->kind >= S_LPOINT && s->kind <= S_GROUP) {     /* a lane's edit, or items moved (688): one step of undo, which gives the project's text back as it was before it (686) */
            for (t = 0; t < FD_NT; t++)
                recording |= q_rec_clip(t) >= 0;
            if (!recording) {
                if (g_lstep)
                    C(FC_UNDO, -1, -1, 0, 0, 0, 0);
                {                                       /* (the loop goes along with bars put in, and is in no step of undo: compared as it was) */
                    const uint32_t la1 = P.loop_a, ln1 = P.loop_n;
                    P.loop_a = la0, P.loop_n = ln0;
                    after = text();
                    P.loop_a = la1, P.loop_n = ln1;
                }
                r = g_lstep ? same(before, after) : u_depth() == d0;
                if (g_lstep)
                    C(FC_UNDO, -1, -1, 1, 0, 0, 0);
                free(after);
                if (!r) {
                    *rule = R_UNDO, snprintf(why, nwhy, "an UNDO after it did not give the project's text before it back");
                    free(before);
                    return i;
                }
            }
            recording = 0;
        }
        free(before);
        /* the state's rules */
        broken(now);
        for (r = 0; r < R_N; r++)
            if (now[r]) {
                int tt;
                for (tt = 0; tt < FD_NT - 1 && !(now[r] & (1u << tt)); tt++)
                    ;
                *rule = r, snprintf(why, nwhy, "%s", g_why[r][tt]);
                return i;
            }
        /* an UNDO then a REDO gives the text back exactly, while no REC_CLIP recording runs */
        for (t = 0; t < FD_NT; t++)
            recording |= q_rec_clip(t) >= 0;
        if (!recording) {
            static uint8_t um[FD_NT + 3][FD_NCA];       /* every slot's used mark before the undo (547) */
            char *a = text(), *b;
            int sel[FD_NT + 3], ci;
            for (t = 0; t < FD_NT + 3; t++) {           /* (a strip's chosen clip too, as a track's: 515) */
                sel[t] = t < FD_NT ? P.t[t].clip_sel : P.ssel[t - FD_NT];
                for (ci = 0; ci < FD_NCA; ci++)
                    um[t][ci] = m_tclips(&P, t)[ci].used;
            }
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            C(FC_UNDO, -1, -1, 1, 0, 0, 0);
            b = text();
            if (!same(a, b) && nu > 0 && chose > ust[nu - 1]) {
                /* G3: a LAUNCH came after the step undone: the chosen clips left out of the comparison */
                /* .. and the used mark of an empty slot that is or was chosen: the choice's own (row_chosen), not content (the design session's
                 * answer 7, 515): put back as it was before the undo. Not guessed from the slot being empty: an empty clip may be a clip (a copy of one),
                 * and a strip's chosen slot is never marked (clip-fuzz's seeds 933 and 720, 547) */
                int moved = 0, now[FD_NT + 3], mk[FD_NT + 3][2], lk[NSTEP], j;
                char *c2 = 0;
                for (t = 0; t < FD_NT + 3; t++) {
                    uint8_t *const cs = t < FD_NT ? &P.t[t].clip_sel : &P.ssel[t - FD_NT];
                    mk[t][0] = mk[t][1] = -1;
                    if ((now[t] = *cs) != sel[t]) {
                        fd_clip *const q0 = &m_tclips(&P, t)[sel[t] % FD_NCA], *q1 = &m_tclips(&P, t)[now[t] % FD_NCA];
                        *cs = (uint8_t)sel[t], moved = 1;
                        if (m_clip_empty(q1))           /* (the one the redo chose: its mark as it was before) */
                            mk[t][1] = q1->used, q1->used = um[t][now[t] % FD_NCA];
                        if (m_clip_empty(q0))           /* (the one chosen before: its mark as it was) */
                            mk[t][0] = q0->used, q0->used = um[t][sel[t] % FD_NCA];
                    }
                }
                for (j = ust[nu - 1] + 1; j <= i; j++) {     /* .. and of every empty slot a LAUNCH since that step chose and another left (seed 846 of 550's sequences): the
                                                         * choice's own too */
                    fd_clip *const ql = seq[j].kind == S_LAUNCH ? &m_tclips(&P, seq[j].t)[seq[j].c % FD_NCA] : 0;
                    lk[j] = -1;
                    if (ql && m_clip_empty(ql) && ql->used != um[seq[j].t][seq[j].c % FD_NCA])
                        lk[j] = ql->used, ql->used = um[seq[j].t][seq[j].c % FD_NCA], moved = 1;
                }
                if (moved && same(a, c2 = text()))
                    free(b), b = c2, c2 = 0;
                else if (moved) {                       /* more than the chosen clips differ: as it was */
                    for (j = i; j > ust[nu - 1]; j--)
                        if (lk[j] >= 0)
                            m_tclips(&P, seq[j].t)[seq[j].c % FD_NCA].used = (uint8_t)lk[j];
                    for (t = FD_NT + 2; t >= 0; t--) {
                        if (mk[t][0] >= 0)
                            m_tclips(&P, t)[sel[t] % FD_NCA].used = (uint8_t)mk[t][0];
                        if (mk[t][1] >= 0)
                            m_tclips(&P, t)[now[t] % FD_NCA].used = (uint8_t)mk[t][1];
                        *(t < FD_NT ? &P.t[t].clip_sel : &P.ssel[t - FD_NT]) = (uint8_t)now[t];
                    }
                }
                free(c2);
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
        const int w = pick(130);
        memset(s, 0, sizeof *s);
        s->t = (int8_t)(pick(3) ? pick(FD_NT) : FD_NT + pick(3)), s->c = (int8_t)slot();     /* (a strip a third of the time: 515) */
        if (w < 7) s->kind = S_REC_START, s->c = (int8_t)(2 + pick(6));
        else if (w < 10) s->kind = S_REC_BAR;
        else if (w < 13) s->kind = S_REC_NOW;
        else if (w < 15) s->kind = S_RECORD_ON;
        else if (w < 17) s->kind = S_RECORD_OFF;
        else if (w < 25) s->kind = S_LAUNCH, s->a = (int8_t)(pick(2));
        else if (w < 28) s->kind = S_STOP, s->a = (int8_t)(pick(2));
        else if (w < 29) s->kind = S_STOP_ALL;
        else if (w < 41) s->kind = S_MOVE, s->a = (int8_t)(pick(2) ? s->t : s->t >= FD_NT ? FD_NT + pick(3) : pick(FD_NT)), s->b = (int8_t)slot();
        else if (w < 49) {
            s->kind = S_COPY, s->a = (int8_t)(pick(2) ? s->t : s->t >= FD_NT ? FD_NT + pick(3) : pick(FD_NT)), s->b = (int8_t)slot();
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
        else if (w < 85) {                              /* an item laid: of its own row's clips, or another's (now and then of the other kind: refused) */
            s->kind = S_LAY, s->n = (int16_t)(16 * pick(8)), s->b = (int8_t)pick(3);
            s->a = (int8_t)(pick(2) ? -1 : pick(8) ? (s->t >= FD_NT ? FD_NT + pick(3) : pick(FD_NT)) : pick(FD_NT + 3));
            if (!pick(5))
                s->c = (int8_t)(FD_NC + pick(3));
        } else if (w < 89) {                            /* an item changed, by a sixteenth it may cover; 8: moved to another row */
            s->kind = S_EDIT, s->n = (int16_t)(8 * pick(12)), s->b = (int8_t)pick(9);
            s->a = (int8_t)(pick(8) ? (s->t >= FD_NT ? FD_NT + pick(3) : pick(FD_NT)) : pick(FD_NT + 3));
        } else if (w < 90) s->kind = S_MODE, s->a = (int8_t)pick(2);
        else if (w < 93) s->kind = S_LOOP, s->n = (int16_t)(pick(4) ? pick(64) : pick(FD_NS + 8) - 4), s->a = (int8_t)(pick(4) ? 1 + pick(64) : pick(120) - 2);     /* (now and then past the ends) */
        else if (w < 96) s->kind = S_CROP;
        else if (w < 97) s->kind = S_NEWLOOP, s->b = (int8_t)(pick(8) ? slot() : pick(FD_NC + 2) - 1);
        else if (w < 98) s->kind = S_SPAN, s->a = (int8_t)(pick(3) - 1 + (pick(2) ? 0 : pick(16))), s->n = (int16_t)(pick(3) ? 1 + pick(64) : -1), s->b = (int8_t)(pick(3) ? -1 : 1 + pick(16));
        else if (w >= 127) s->kind = S_PASTE, s->a = (int8_t)(pick(3) ? 0 : pick(3) - 1), s->b = (int8_t)pick(3), s->c = (int8_t)pick(3), s->n = (int16_t)(pick(12) ? 4 * pick(40) : -8);     /* held and laid, with room made or without (720) */
        else if (w >= 126) s->kind = S_BARS, s->b = (int8_t)(1 + pick(24)), s->n = (int16_t)(pick(12) ? 4 * pick(40) : -4), s->a = (int8_t)(pick(12) == 0);     /* bars at a place (720) */
        else if (w >= 123) s->kind = S_GROUP, s->a = (int8_t)(pick(12) - 4), s->b = (int8_t)pick(9), s->c = (int8_t)pick(20), s->n = (int16_t)pick(240);
        else if (w >= 118) s->kind = S_LPOINT, s->a = (int8_t)(pick(5) ? 0 : 1 + pick(2)), s->b = (int8_t)pick(9), s->c = (int8_t)pick(16), s->n = (int16_t)(pick(12) ? 4 * pick(32) : -1);     /* the lanes on the timeline (686) */
        else if (w >= 116) s->kind = S_LRAMP, s->a = (int8_t)(pick(3) ? pick(9) - 4 : 0), s->b = (int8_t)pick(3), s->c = (int8_t)pick(16), s->n = (int16_t)(4 * pick(32));
        else if (w >= 115) s->kind = S_LSPAN, s->b = (int8_t)pick(3), s->c = (int8_t)pick(16), s->n = (int16_t)(4 * pick(32));
        else if (w >= 113) s->kind = S_LANE, s->a = (int8_t)(pick(3) == 0), s->b = (int8_t)(s->a ? pick(3) : pick(10));
        else if (w >= 111) s->kind = S_RECTL;           /* notes recorded onto the timeline (616) */
        else if (w >= 109) s->kind = S_ALOOP, s->n = (int16_t)(8 * pick(12)), s->c = (int8_t)(pick(6) ? 8 * (1 + pick(8)) : 0);     /* the loop the bars are added or cut under */
        else if (w >= 107) s->kind = S_BARS, s->a = (int8_t)pick(2);     /* ADD or CUT BARS (614) */
        else if (w >= 105) s->kind = S_NEW, s->n = (int16_t)(8 * pick(16)), s->b = (int8_t)pick(pick(4) ? 2 : 20);      /* a new empty clip of its own (613) */
        else if (w >= 103) s->kind = S_HEIGHT, s->n = (int16_t)(pick(3) ? pick(460) : 0);      /* (a strip's too; no step of undo: 550) */
        else if (w >= 100) s->kind = S_COLOUR, s->a = (int8_t)pick(FD_NTCOL - 1);     /* (a strip has none: refused; 548) */
        else s->kind = S_TIME, s->n = (int16_t)(1 + pick(pick(4) ? 40 : 400));
    }
}
static void show(const step *s)
{
    switch (s->kind) {
    case S_RECTL: printf("%s t %d", S_NAME[s->kind], s->t); break;
    case S_REC_START: case S_HOLD: case S_PUT: case S_DELETE: printf("%s t %d c %d", S_NAME[s->kind], s->t, s->c); break;
    case S_LAUNCH: printf("%s t %d c %d a %d", S_NAME[s->kind], s->t, s->c, s->a); break;
    case S_STOP: printf("%s t %d a %d", S_NAME[s->kind], s->t, s->a); break;
    case S_MOVE: case S_COPY: printf("%s t %d c %d a %d b %d", S_NAME[s->kind], s->t, s->c, s->a, s->b); break;
    case S_SCENE: printf("%s a %d b %d", S_NAME[s->kind], s->a, s->b); break;
    case S_LAY: printf("%s t %d pad %d from %d for %d clip %d", S_NAME[s->kind], s->t, s->a, s->n, 16 * (1 + s->b % 3), s->c); break;
    case S_EDIT: printf("%s t %d at %d op %d (pad %d, c %d)", S_NAME[s->kind], s->t, s->n, s->b, s->a, s->c); break;
    case S_MODE: printf("%s %d", S_NAME[s->kind], s->a); break;
    case S_LOOP: printf("%s t %d c %d from step %d for %d", S_NAME[s->kind], s->t, s->c, s->n, s->a); break;
    case S_SPAN: printf("%s t %d c %d page %d len %d pages %d", S_NAME[s->kind], s->t, s->c, s->a, s->n, s->b); break;
    case S_CROP: printf("%s t %d c %d", S_NAME[s->kind], s->t, s->c); break;
    case S_NEWLOOP: printf("%s t %d c %d into slot %d", S_NAME[s->kind], s->t, s->c, s->b); break;
    case S_COLOUR: printf("%s t %d by %d", S_NAME[s->kind], s->t, s->a); break;
    case S_HEIGHT: printf("%s t %d: %d", S_NAME[s->kind], s->t, s->n); break;
    case S_BARS: printf("%s %s at %d for %d", S_NAME[s->kind], s->a ? "cut" : "add", s->n, 4 * s->b); break;
    case S_LPOINT: case S_LSPAN: case S_LRAMP: case S_LANE: case S_PASTE: case S_GROUP: printf("%s t %d a %d b %d c %d at %d", S_NAME[s->kind], s->t, s->a, s->b, s->c, s->n); break;
    case S_ALOOP: printf("%s from %d for %d", S_NAME[s->kind], s->n, s->c); break;
    case S_NEW: printf("%s t %d from %d for %d", S_NAME[s->kind], s->t, s->n, 16 * (1 + s->b)); break;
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
    *at = run(seq, n, &r, why, sizeof why);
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

/* the shortest sequences of seeds that once failed by the test's own fault, run before the seeds (547): G3's used marks put back as they were
 * (seed 720 of 531's sequences: a strip's chosen slot; 933: an empty clip that is a clip, a copy; 827: the chosen clip after a move and a LAUNCH) */
static const step PIN720[] = { { S_SCENE, 0, 0, 0, 2, 0 }, { S_SPAN, FD_NT, 1, 16, -1, 41 }, { S_MOVE, FD_NT, 1, FD_NT, 14, 0 }, { S_LAUNCH, FD_NT, 1, 0, 0, 0 } };
static const step PIN933[] = { { S_LAUNCH, 5, 3, 1, 0, 0 }, { S_COPY, 5, 0, 5, 2, 0 }, { S_DELETE, 5, 3, 0, 0, 0 }, { S_LAY, 7, 2, 0, 2, 48 }, { S_UNDO, 0, 0, 0, 0, 0 },
                               { S_LAUNCH, 5, 3, 0, 0, 0 } };
static const step PIN827[] = { { S_LAUNCH, 4, 2, 0, 0, 0 }, { S_MOVE, 4, 2, 4, 12, 0 }, { S_LAUNCH, 4, 2, 0, 0, 0 } };
static const step PIN83[] = { { S_MOVE, 2, 2, 2, 0, 0 }, { S_LAUNCH, 2, 2, 1, 0, 0 }, { S_COPY, 5, 3, 5, 3, 0 } };     /* (a copy onto itself taken for a step: 548) */
static const step PIN846[] = { { S_SCENE, 0, 0, 1, 3, 0 }, { S_LAUNCH, 6, 15, 1, 0, 0 }, { S_LAUNCH, 6, 3, 0, 0, 0 } };      /* (an empty slot chosen, then another: 550) */
/* a fault of the engine's (552): a new clip waiting to be recorded, another clip launched in its place, its row moved, then launched itself */
static const step PIN2295[] = { { S_MOVE, 6, 1, 2, 3, 0 }, { S_REC_START, 6, 7, 0, 0, 0 }, { S_LAUNCH, 6, 2, 1, 0, 0 }, { S_SCENE, 0, 0, 0, 3, 0 }, { S_LAUNCH, 6, 6, 0, 0, 0 } };
/* a recording withdrawn gives back a wait on an item's own clip, and the item is taken out (553) */
static const step PIN3165[] = { { S_EDIT, 0, 1, 3, 6, 32 }, { S_REC_START, 0, 3, 0, 0, 0 }, { S_REC_NOW, 0, 0, 0, 0, 0 }, { S_EDIT, 0, 0, 7, 5, 24 } };
/* a return left on its timeline's own clip, emptied by an undo, its wait then moved away (554) */
static const step PIN4569[] = { { S_MOVE, 8, 0, 10, 11, 0 }, { S_TIME, 0, 0, 0, 0, 1 }, { S_UNDO, 0, 0, 0, 0, 0 }, { S_LAUNCH, 8, 3, 1, 0, 0 }, { S_MOVE, 8, 3, 10, 1, 0 } };
/* notes recorded onto the timeline (616) into a slot that held a let-go clip of its own, begun at once on the bar line a cut put the playhead on: its slot was kept twice for undo */
/* a new empty clip laid over an item of its own that its track plays from the session (613): the let-go clip's player stopped with it */
static const step PIN1478[] = { { S_MOVE, 5, 0, 1, 2, 0 }, { S_COPY, 4, 1, 4, 0, 0 }, { S_MODE, 0, 0, 0, 0, 0 }, { S_NEW, 5, 0, 0, 1, 0 } };
static const step PIN46[] = { { S_ALOOP, 0, 32, 0, 0, 32 }, { S_BARS, 0, 0, 1, 0, 0 }, { S_RECTL, 5, 0, 0, 0, 0 } };
/* an undo brings back an item whose clip was withdrawn meanwhile (689) */
static const step PIN3688[] = { { S_REC_START, 2, 3, 0, 0, 0 }, { S_LAY, 2, 3, -1, 0, 112 }, { S_ALOOP, 0, 32, 0, 0, 112 }, { S_BARS, 0, 0, 1, 0, 0 }, { S_REC_NOW, 0, 0, 0, 0, 0 }, { S_UNDO, 0, 0, 0, 0, 0 } };
static const step PIN3688B[] = { { S_REC_START, 2, 3, 0, 0, 0 }, { S_LAY, 2, 3, -1, 0, 112 }, { S_EDIT, 2, 0, 0, 5, 112 }, { S_REC_NOW, 0, 0, 0, 0, 0 }, { S_UNDO, 0, 0, 0, 0, 0 } };
/* a wait pushed off the session by a row an undo gives back, its track on a slot emptied before (690; seed 1014 of the draws of 686) */
static const step PIN1014[] = { { S_MODE, 0, 0, 0, 0, 0 }, { S_LAUNCH, 5, 0, 1, 0, 0 }, { S_TIME, 0, 0, 0, 0, 2 }, { S_MOVE, 5, 0, 6, 9, 0 }, { S_SCENE, 0, 0, 14, 3, 0 }, { S_LAUNCH, 5, 15, 0, 0, 0 }, { S_UNDO, 0, 0, 0, 0, 0 } };
static int pins(void)
{
    static const struct { const char *name; const step *seq; int n; } PIN[] = { { "720", PIN720, 4 }, { "933", PIN933, 6 }, { "827", PIN827, 3 }, { "83", PIN83, 3 }, { "846", PIN846, 3 }, { "2295", PIN2295, 5 }, { "3165", PIN3165, 4 }, { "4569", PIN4569, 5 }, { "46", PIN46, 3 }, { "1478", PIN1478, 4 }, { "3688", PIN3688, 6 }, { "3688 by a delete", PIN3688B, 5 }, { "1014", PIN1014, 7 } };
    int i, k, rule, fails = 0;
    char why[600];
    for (i = 0; i < (int)(sizeof PIN / sizeof PIN[0]); i++)
        if ((k = run(PIN[i].seq, PIN[i].n, &rule, why, sizeof why)) >= 0)
            fails++, printf("FAIL pinned seed %s: rule %s after step %d (%s)\n", PIN[i].name, R_NAME[rule], k + 1, why);
    return fails;
}

int main(int argc, char **argv)
{
    static step seq[NSTEP];
    const int nseed = argc > 1 ? atoi(argv[1]) : NSEED, first = argc > 2 ? atoi(argv[2]) : 1;     /* how many seeds, from which */
    const clock_t c0 = clock();
    int seed, fails = pins();
    for (seed = first; seed < first + nseed; seed++) {
        int rule, k, n, i;
        char why[600];
        g_au = seed >= first + nseed / 2;               /* (604) */
        make(seed, seq, NSTEP);
        if (g_au) {                                     /* (the audio tracks more often than the others) */
            for (i = 0; i < NSTEP; i++) {
                if (seq[i].t < FD_NT && pick(3)) seq[i].t = (int8_t)(2 + pick(3));
                if ((seq[i].kind == S_MOVE || seq[i].kind == S_COPY || seq[i].kind == S_LAY || seq[i].kind == S_EDIT) && seq[i].t < FD_NT && pick(3)) seq[i].a = (int8_t)(2 + pick(3));
            }
        }
        k = run(seq, NSTEP, &rule, why, sizeof why);
        if (k < 0)
            continue;
        fails++;
        printf("FAIL seed %d: rule %s after step %d (%s)\n", seed, R_NAME[rule], k + 1, why);
        n = shrink(seq, k + 1, rule);
        k = run(seq, n, &rule, why, sizeof why);
        printf("  shortest sequence (%d steps), on the demo project with the test's items%s, Play on:\n", n, g_au ? " and its audio tracks" : "");
        for (i = 0; i < n; i++)
            printf("   %2d. ", i + 1), show(&seq[i]), printf("\n");
        printf("  fails after step %d: rule %s: %s\n", k + 1, R_NAME[rule], why);
        if (fails >= 200)
            break;
    }
    printf("%s clip-fuzz: %d seeds of %d steps, %d failing, %.1f s\n", fails ? "FAIL" : "ok  ", seed - first, NSTEP, fails,
           (double)(clock() - c0) / CLOCKS_PER_SEC);
    return fails ? 1 : 0;
}
