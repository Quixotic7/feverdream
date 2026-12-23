/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A clip's move, copy, paste and delete: one home (docs/REFACTOR-SPEC.md phase 2, docs/CLIP-OPS-INVENTORY.md).
 *
 * Each command here first checks every refusal and works out everything it will write (the slots, the player and a
 * waiting launch, the chosen clips, the timeline's items and own clips, the steps of undo it needs, a free own slot);
 * only then does it write, all of it, as one undo group; then it answers. A refusal found after the first write would
 * be a fault: none can be. */
#include <string.h>

#include "cmd_int.h"

/* ------------------------------------------------------------------ the chosen clip (the owner's answer 3) */

/* the track's chosen clip after slot c of track t is emptied: the nearest clip above it, else the nearest below; with none, c itself, which stays
 * marked as a clip (as row_chosen keeps a chosen slot) */
int clip_chosen_after(int t, int c)
{
    int i;
    for (i = c - 1; i >= 0; i--)
        if (P.t[t].clip[i].used)
            return i;
    for (i = c + 1; i < FD_NC; i++)
        if (P.t[t].clip[i].used)
            return i;
    return c;
}
void clip_chosen_set(int t, int c, int sel)
{
    if (sel == c)
        P.t[t].clip[c].used = 1;                        /* (a track's chosen clip is always one of its clips) */
    if (P.t[t].clip_sel != sel)
        P.t[t].clip_sel = (uint8_t)sel;
    cx_touch_track(t), cx_touch_clip(t, c);
}

/* ------------------------------------------------------------------ a clip that leaves its track (the owner's answers 4 and 6) */

/* what plays slot c of track or strip t, the slot emptied: a launch waiting on it is dropped; if it plays and nothing else waits, the track stops at its
 * launch time (Q8, 387). So does a track whose dropped wait was all that let it play on a slot emptied before (clip-fuzz's seeds 394 and 693, 533) */
void clip_player_leave(int t, int c)
{
    fd_play *const p = SXT(t) ? &Q.sx[t - FD_NT] : &Q.tr[t];
    if (!SXT(t))
        q_rec_gone(t, c);                               /* (a wait a new clip's recording keeps on it, too: clip-fuzz's seed 911, 519) */
    if (p->queued == c)
        p->queued = -1;
    if (p->queued == -1 && p->clip >= 0 && (p->clip == c || ((!SXT(t) || p->clip >= FD_NC) && p->clip < FD_NCA && !cx_clip(t, p->clip)->used)))     /* (a strip holds its chosen
                                                           session clip, used or not; an own clip of its timeline is as a track's: clip-fuzz's seed 4569, 554) */
        cx_launch_at(t, -1, q_when(t, -1));
}
/* the timeline's hold on session clip c of track t (or strip, FD_NT + s: 515), which is about to leave it: how many items play it, how many own clips
 * name it (src) */
typedef struct { int items, owns, own; } tl_hold;
static tl_hold tl_hold_of(int t, int c)
{
    tl_hold h = { 0, 0, -1 };
    const fd_tline *tl;
    const fd_clip *cl;
    int i;
    if (c < 0 || c >= FD_NC)
        return h;
    tl = m_tl(&P, t), cl = m_tclips(&P, t);
    for (i = 0; i < tl->na; i++)
        h.items += tl->arr[i].clip == c;
    for (i = FD_NC; i < FD_NCA; i++)
        h.owns += cl[i].used && cl[i].src == c;
    if (h.items)
        h.own = m_own_slot(tl, cl);                     /* the slot m_own_copy will take */
    return h;
}
static const char *const NO_OWN_ROOM = "No room on the timeline for its copy: take an own clip out";
/* the items become one own clip holding the notes clip c has now; own clips that named it keep their notes, their session clip none (255). Called
 * before c is emptied; the steps of undo (the timeline, the own slot) are already pushed */
static void tl_let_go(int t, int c, const tl_hold *h)  /* (a strip's too: 515) */
{
    fd_tline *const tr = m_tl(&P, t);
    fd_clip *const cl = m_tclips(&P, t);
    int i, own = -1;
    if (h->items) {
        own = m_own_copy(tr, cl, c);
        cl[own].src = 255;                              /* (its session clip is leaving: none) */
        for (i = 0; i < tr->na; i++)
            if (tr->arr[i].clip == c)
                tr->arr[i].clip = (uint8_t)own;
        cx_touch_clip(t, own);
    }
    for (i = FD_NC; i < FD_NCA; i++)
        if (i != own && cl[i].used && cl[i].src == c)
            cl[i].src = 255, cx_touch_clip(t, i);
    if (h->items || h->owns)
        cx_touch_arr(t);
}

/* ------------------------------------------------------------------ CLIP_MOVE */

int clip_move(const fd_cmd *k, fd_reply *r)            /* a clip dragged to another slot (docs/PAGE-CLIPS-SPEC.md 1, docs/M0-AUDIT.md 369, 498) */
{
    static fd_clip src;                                 /* (a clip is large: a temporary of the file's, not on the stack of apply, which re-enters: Q12 d, 391) */
    const int t = k->t, c = k->c, a = k->a, b = k->b, sx = SXT(t);
    const char *const nm = cx_name() ? cx_name() : "MOVE CLIP";
    fd_play *p;
    tl_hold h = { 0, 0, -1 };
    int i, sel_before, sel_after;
    /* ---- every refusal */
    if (a < 0 || a >= FD_NT + 3 || b < 0 || b >= FD_NC || c < 0 || c >= FD_NC)
        return cx_refuse(r, "No such place to move to");
    if (!sx != !SXT(a))
        return cx_refuse(r, "Clips move between tracks, or between returns and master");
    if (!cx_clip(t, c)->used)
        return cx_refuse(r, "That slot holds no clip to move");
    if (cx_au_kind(t, a))
        return cx_refuse(r, FD_AU_KIND);
    if (rec_rule(k) == RR_REFUSE)                       /* from or onto a slot being recorded into, either kind (497) */
        return cx_refuse_code(r, FD_E_REC_BUSY, "That slot is being recorded into. Nothing moves to or from it");
    if (a == t && b == c)
        return 1;
    if (a != t) {                                       /* to another track: the timeline's items of it become an own clip (the owner's answer 6; a strip's too, 515) */
        h = tl_hold_of(t, c);
        if (h.items && h.own < 0)
            return cx_refuse(r, NO_OWN_ROOM);
        if (!cx_au_ready(k, 0, 0, r))                   /* an audio clip to another audio track: its sound has a place there (604) */
            return 0;
    }
    /* ---- what it will write */
    p = sx ? &Q.sx[t - FD_NT] : &Q.tr[t];
    sel_before = sx ? P.ssel[t - FD_NT] : P.t[t].clip_sel;
    if (a == t)                                         /* within its track the items and own clips follow it (a strip's too: 515) */
        h = tl_hold_of(t, c), h.own = -1;
    /* ---- the steps of undo, one group: its sound's place there, the slot it goes to, the slot it leaves, the timeline, the own clip (at most 5) */
    src = *cx_clip(t, c);
    u_group_begin(nm);
    cx_au_bring();
    if (sx) {
        cx_sx_keep(nm, a - FD_NT, b), cx_sx_keep(nm, t - FD_NT, c);
        if (h.items || h.owns)
            u_push_arr(nm, t);
        if (a != t && h.items)
            cx_sx_keep(nm, t - FD_NT, h.own);
    } else {
        u_push(nm, a, b), cx_kept(a, b);
        u_push(nm, t, c), cx_kept(t, c);
        if (h.items || h.owns)
            u_push_arr(nm, t);
        if (a != t && h.items)
            u_push(nm, t, h.own), cx_kept(t, h.own);
    }
    u_group_end();
    /* ---- the writes */
    if (a != t)
        tl_let_go(t, c, &h);                            /* (the own clip copied from the clip before it leaves) */
    r->result = cx_clip_into(&src, t, a, b, 0, 0);
    m_clip_init(cx_clip(t, c));
    cx_touch_clip(t, c), cx_touch_clip(a, b);
    if (a == t) {                                       /* within its track: the player, the chosen clip, the items and own clips follow it */
        if (p->clip == c)
            p->clip = (int8_t)b;                        /* (its step and its start kept: it plays on) */
        if (p->queued == c)
            p->queued = (int8_t)b;
        if (!sx)                                        /* (what a new clip's recording keeps of the track before it, too: answer 15, 517) */
            q_rec_moved(t, c, b);
        fd_tline *const tl = m_tl(&P, t);
        fd_clip *const cl = m_tclips(&P, t);
        if (sx) {
            if (P.ssel[t - FD_NT] == c)
                P.ssel[t - FD_NT] = (uint8_t)b, cx_touch_project();
        } else if (P.t[t].clip_sel == c)
            P.t[t].clip_sel = (uint8_t)b, cx_touch_track(t);
        for (i = 0; i < tl->na; i++)                    /* (a strip's items and own clips too: 515) */
            if (tl->arr[i].clip == c)
                tl->arr[i].clip = (uint8_t)b;
        for (i = FD_NC; i < FD_NCA; i++)
            if (cl[i].used && cl[i].src == c)
                cl[i].src = (uint8_t)b, cx_touch_clip(t, i);
        if (h.items || h.owns)
            cx_touch_arr(t);
        sel_after = sx ? P.ssel[t - FD_NT] : P.t[t].clip_sel;
        u_mark_move(t, c, b, sel_before, sel_after);   /* (an undo or redo of it: the player follows the clip, C2, 380; the chosen clip as before the move and as
                                                           it left it, 454) */
    } else {                                            /* to another: a wait dropped, the track it left stopped as a deleted clip's is */
        clip_player_leave(t, c);
        if (!sx && P.t[t].clip_sel == c) {              /* the chosen clip: the nearest above, else below (the owner's answer 3); undo gives it back */
            clip_chosen_set(t, c, clip_chosen_after(t, c));
            u_mark_sel(t, c, P.t[t].clip_sel);
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ CLIP_COPY */

int clip_copy(const fd_cmd *k, fd_reply *r)            /* (from and to a track or a strip, FD_NT + s: 274; 499) */
{
    static fd_clip src;                                 /* (a clip is large: the file's temporary, not apply's stack, which apply re-enters: Q12 d, 391) */
    const int t = k->t, c = k->c;
    if (k->a < 0 || k->a >= FD_NT + 3 || k->b < 0 || k->b >= FD_NC || (SXT(t) && (c < 0 || c >= FD_NC)))
        return cx_refuse(r, "No such place to copy to");
    if (!SXT(t) != !SXT(k->a))                          /* (a return's clip holds locks only: between the returns and the master, a track's between tracks) */
        return cx_refuse(r, "Clips paste between tracks, or between returns and master");
    if (cx_au_kind(t, k->a))
        return cx_refuse(r, FD_AU_KIND);
    if (rec_rule(k) == RR_REFUSE)                       /* onto a slot being recorded into, either kind; from one, taken: the clip as it is now (the owner's answer 1, 497) */
        return cx_refuse_code(r, FD_E_REC_BUSY, "Nothing is copied onto a slot being recorded into");
    if (k->a == t && k->b == c)
        return 1;
    if (!cx_au_ready(k, 0, 0, r))
        return 0;
    src = *cx_clip(t, c);
    u_group_begin(cx_name() ? cx_name() : "EDIT");      /* (one step, if the slot changed since it was last kept) */
    cx_au_bring();
    cx_mark(k->a, k->b);
    u_group_end();
    r->result = cx_clip_into(&src, t, k->a, k->b, 0, 0);
    return 1;
}

/* ------------------------------------------------------------------ CLIP_HOLD, CLIP_PUT: the keys' copy, cut and paste */

static fd_clip g_held;                                  /* CLIP_HOLD's clip, outside the project and its undo (docs/PAGE-CLIPS-SPEC.md 2, 366) */
static int g_held_c = -1;                               /* .. the slot it was held from */
static int g_held_t = -1;                               /* .. and the track or strip it was held from; -1 none */
static fd_lkind g_held_kl[FD_NL], g_held_km[FD_NLM];    /* .. and its locks' and lane modes' devices as they were then (Q11 a, docs/M0-AUDIT.md 389) */
static int g_held_au;                                   /* .. and it was an audio track's clip when held (397) */
void clip_held_forget(void) { g_held_t = -1; }
int clip_held_from(int t, int c) { return g_held_t == t && g_held_c == c; }      /* (the Move's mark on a copied clip: is it still what a paste gives? 599) */
int clip_held_t(void) { return g_held_t; }
int clip_held_au(int t) { return g_held_t == t ? g_held.au : 0; }

int clip_hold(const fd_cmd *k, fd_reply *r)            /* (docs/PAGE-CLIPS-SPEC.md 2, docs/M0-AUDIT.md 366) */
{
    const int t = k->t, c = k->c;
    int i;
    if (SXT(t) ? c < 0 || c >= FD_NC : c < 0 || c >= FD_NCA)
        return cx_refuse(r, "No such clip");
    if (!cx_clip(t, c)->used)
        return cx_refuse(r, "That slot holds no clip to copy");
    g_held = *cx_clip(t, c), g_held_t = t, g_held_c = c, g_held_au = !SXT(t) && P.t[t].type == TY_AUDIO;
    for (i = 0; i < g_held.nl && i < FD_NL; i++)
        r_lock_kind(&P, t, g_held.l[i].inst, g_held.l[i].param, &g_held_kl[i]);
    for (i = 0; i < g_held.nlm && i < FD_NLM; i++)
        r_lock_kind(&P, t, g_held.lm[i].inst, g_held.lm[i].param, &g_held_km[i]);
    cx_held_new(0, 1);
    return 1;
}
int clip_put(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t, c = k->c;
    int au;
    if (g_held_t < 0)
        return cx_refuse(r, "No clip is copied: copy or cut one first");
    if (c < 0 || c >= FD_NC)
        return cx_refuse(r, "No such place to paste to");
    if (!SXT(g_held_t) != !SXT(t))
        return cx_refuse(r, "Clips paste between tracks, or between returns and master");
    if (g_held_au != (!SXT(t) && P.t[t].type == TY_AUDIO))
        return cx_refuse(r, FD_AU_KIND);                /* (by the clip as it was held, 397) */
    if (g_held_au && P.t[g_held_t].type != TY_AUDIO)    /* (its sound was one of that track's) */
        return cx_refuse(r, FD_AU_FROM);
    if (rec_rule(k) == RR_REFUSE)                       /* onto a slot being recorded into, either kind, as a move (the owner's answer 1, 497) */
        return cx_refuse_code(r, FD_E_REC_BUSY, "Nothing is pasted onto a slot being recorded into");
    if (!cx_au_ready(k, 0, 0, r))
        return 0;
    au = cx_held_dest(0, t);                            /* (its sound, where an undo has moved it: 640) */
    u_group_begin(cx_name() ? cx_name() : "EDIT");
    cx_au_bring();
    cx_mark(t, c);
    u_group_end();
    r->result = cx_clip_into(&g_held, g_held_t, t, c, g_held_kl, g_held_km);
    if (au > 0)
        cx_clip(t, c)->au = (uint8_t)au;
    return 1;
}

/* ------------------------------------------------------------------ CLIP_OP 4 and 5: the clip cropped to its loop, or its loop into a new clip
 * (docs/BETA19-SPEC.md 5, the design session's answers 8 and 9, audit 532) */

static const char *const REC_BUSY_LOOP = "That clip is being recorded. Edit it when the recording ends";     /* (cmd.c's REC_BUSY's words) */
/* would cropping change it? Its loop already starts at step 0 and is the whole clip: nothing lies past it that crop would take out */
static int crop_same(const fd_clip *a, const fd_clip *b)
{
    return a->la == b->la && a->lo == b->lo && a->pages == b->pages && a->len == b->len && a->nn == b->nn && a->nl == b->nl
        && !memcmp(a->n, b->n, sizeof a->n[0] * a->nn) && !memcmp(a->l, b->l, sizeof a->l[0] * a->nl) && !memcmp(a->t, b->t, sizeof a->t);
}
static int clip_crop(const fd_cmd *k, fd_reply *r)
{
    static fd_clip out;                                 /* (a clip is large: the file's temporary, 391) */
    const int t = k->t, c = k->c, sx = SXT(t), into = k->a == 5, b = k->b;
    const fd_clip *cl;
    const char *nm;
    /* ---- every refusal */
    if (c < 0 || c >= FD_NCA)
        return cx_refuse(r, "No such clip");
    if (into && (b < 0 || b >= FD_NC))
        return cx_refuse(r, "No such place to copy to");
    cl = cx_clip(t, c);
    if (cl->au || (!sx && P.t[t].type == TY_AUDIO))
        return cx_refuse(r, "An audio clip is sound: its loop is not cut out");
    if (into && cx_clip_blank(cl))                      /* (a slot with nothing in it: the design session's answer 12) */
        return cx_refuse(r, "That slot holds no clip: there is no loop to copy");
    if (rec_rule(k) == RR_REFUSE)                       /* it, or (5) the clip it is taken from, being recorded into, either kind: nothing ends (answer 8) */
        return cx_refuse_code(r, FD_E_REC_BUSY, REC_BUSY_LOOP);
    if (cl->feel && m_clip_start(cl) % 4)
        return cx_refuse(r, "In triplet feel the loop must start on a beat to be cropped");
    if (into && cx_clip(t, b)->used)
        return cx_refuse(r, "That slot holds a clip: the loop goes into an empty slot");
    m_clip_crop(sx ? 0 : &P.t[t], cl, &out);
    if (!into && crop_same(&out, cl))
        return cx_refuse(r, "That clip is its loop already: there is nothing to crop");
    /* ---- the step of undo, then the write */
    nm = cx_name() ? cx_name() : into ? "NEW CLIP FROM LOOP" : "CROP CLIP";
    u_group_begin(nm);
    if (sx)
        cx_sx_keep(nm, t - FD_NT, into ? b : c);
    else
        u_push(nm, t, into ? b : c), cx_kept(t, into ? b : c);
    u_group_end();
    if (into) {
        out.name[0] = 0;                                /* (the slot's own name: CLIP n) */
        out.src = 0;
        r->result = cx_clip_into(&out, t, t, b, 0, 0);
    } else {
        fd_clip *const w = cx_clip(t, c);
        *w = out;                                       /* (what plays it keeps its place in the loop: its playhead counts from the loop's start) */
        cx_touch_clip(t, c);
    }
    return 1;
}

/* ------------------------------------------------------------------ CLIP_OP: a delete (0), doubled (1), notes on their steps (2), emptied kept (3) */

int clip_op(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t, c = k->c, sx = SXT(t);
    fd_clip *const cl = cx_clip(t, c);                  /* (a strip's too, 255) */
    const int del = k->a == 0, session = !sx && c >= 0 && c < FD_NC, tlo = c >= 0 && c < FD_NC;     /* tlo: a session clip, which the timeline's items may play (a strip's too: 515) */
    const int keep = del && c >= FD_NC && m_own_refs(m_tl(&P, t), c) > 0;   /* an own clip items play: emptied, kept a clip (the owner's choice b, 498; a strip's too, 515) */
    const char *const nm = cx_name() ? cx_name() : "EDIT";
    tl_hold h = { 0, 0, -1 };
    int sel = -1, i;
    if (k->a == 4 || k->a == 5)
        return clip_crop(k, r);
    /* ---- every refusal, and what it will write */
    if (del && tlo) {
        h = tl_hold_of(t, c);                           /* the timeline's items of it become an own clip (the owner's answer 6; a strip's too, 515) */
        if (h.items && h.own < 0)
            return cx_refuse(r, NO_OWN_ROOM);
    }
    /* ---- a recording into it ends first (383, 497) */
    if (!sx)
        cx_rec_end_on(k);
    if (del && session && P.t[t].clip_sel == c)        /* the chosen clip after it (the owner's answer 3), the recording cut */
        sel = clip_chosen_after(t, c);
    /* ---- the steps of undo, one group: the clip; with the delete of a session clip, the timeline and the own clip its items will play */
    u_group_begin(nm);
    if (sx && (h.items || h.owns)) {                    /* (a strip's: its own steps, as a strip's clip is kept: 515) */
        cx_sx_keep(nm, t - FD_NT, c);
        u_push_arr(nm, t);
        if (h.items)
            cx_sx_keep(nm, t - FD_NT, h.own);
    } else if (h.items || h.owns || sel >= 0) {         /* (a step of its own, whatever its mark, for the steps joined to it) */
        u_push(nm, t, c), cx_kept(t, c);
        if (h.items || h.owns)
            u_push_arr(nm, t);
        if (h.items)
            u_push(nm, t, h.own), cx_kept(t, h.own);
    } else
        cx_mark(t, c);                                  /* (kept for undo if it changed since it was last kept, as it was) */
    u_group_end();
    /* ---- the writes */
    cx_touch_clip(t, c);
    if (del) {
        if (tlo)
            tl_let_go(t, c, &h);                        /* (the own clip copied from the clip before it is emptied) */
        m_clip_init(cl);
        if (keep)
            cl->used = 1;
        if (session) {
            clip_player_leave(t, c);                    /* its track stops at its launch time, a wait on it dropped (the owner's answer 4) */
            if (sel >= 0) {
                clip_chosen_set(t, c, sel);
                u_mark_sel(t, c, sel);
            }
        }
    } else if (k->a == 1)
        m_clip_double(cl), cl->used = 1;                /* a changed clip is the project's: it is saved */
    else if (k->a == 2)
        for (i = 0; i < cl->nn; i++)
            cl->n[i].micro = 0;
    else if (k->a == 3) {
        const uint8_t used = cl->used;
        m_clip_init(cl);
        cl->used = used;
    }
    return 1;
}
