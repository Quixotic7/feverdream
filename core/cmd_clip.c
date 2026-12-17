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
static int chosen_after(int t, int c)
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
static void chosen_set(int t, int c, int sel)
{
    if (sel == c)
        P.t[t].clip[c].used = 1;                        /* (a track's chosen clip is always one of its clips) */
    if (P.t[t].clip_sel != sel)
        P.t[t].clip_sel = (uint8_t)sel;
    cx_touch_track(t), cx_touch_clip(t, c);
}

/* ------------------------------------------------------------------ a clip that leaves its track (the owner's answers 4 and 6) */

/* what plays slot c of track or strip t, the slot emptied: a launch waiting on it is dropped; if it plays and nothing else waits, the track stops at its
 * launch time (Q8, 387) */
static void player_leave(int t, int c)
{
    fd_play *const p = SXT(t) ? &Q.sx[t - FD_NT] : &Q.tr[t];
    if (p->queued == c)
        p->queued = -1;
    if (p->clip == c && p->queued == -1)
        cx_launch_at(t, -1, q_when(t, -1));
}
/* the timeline's hold on session clip c of track t, which is about to leave it: how many items play it, how many own clips name it (src) */
typedef struct { int items, owns, own; } tl_hold;
static tl_hold tl_hold_of(int t, int c)
{
    tl_hold h = { 0, 0, -1 };
    int i;
    if (SXT(t) || c < 0 || c >= FD_NC)
        return h;
    for (i = 0; i < P.t[t].na; i++)
        h.items += P.t[t].arr[i].clip == c;
    for (i = FD_NC; i < FD_NCA; i++)
        h.owns += P.t[t].clip[i].used && P.t[t].clip[i].src == c;
    if (h.items)
        h.own = m_own_slot(&P.t[t]);                    /* the slot m_own_copy will take */
    return h;
}
static const char *const NO_OWN_ROOM = "No room on the timeline for its copy: take an own clip out";
/* the items become one own clip holding the notes clip c has now; own clips that named it keep their notes, their session clip none (255). Called
 * before c is emptied; the steps of undo (the timeline, the own slot) are already pushed */
static void tl_let_go(int t, int c, const tl_hold *h)
{
    fd_track *const tr = &P.t[t];
    int i, own = -1;
    if (h->items) {
        own = m_own_copy(tr, c);
        tr->clip[own].src = 255;                        /* (its session clip is leaving: none) */
        for (i = 0; i < tr->na; i++)
            if (tr->arr[i].clip == c)
                tr->arr[i].clip = (uint8_t)own;
        cx_touch_clip(t, own);
    }
    for (i = FD_NC; i < FD_NCA; i++)
        if (i != own && tr->clip[i].used && tr->clip[i].src == c)
            tr->clip[i].src = 255, cx_touch_clip(t, i);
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
    if (cx_audio_cross(t, a))
        return cx_refuse(r, "An audio track's clips are sound, and stay on their own track");
    if (rec_rule(k) == RR_REFUSE)                       /* from or onto a slot being recorded into, either kind (497) */
        return cx_refuse_code(r, FD_E_REC_BUSY, "That slot is being recorded into. Nothing moves to or from it");
    if (a == t && b == c)
        return 1;
    if (!sx && a != t) {                                /* to another track: the timeline's items of it become an own clip (the owner's answer 6) */
        h = tl_hold_of(t, c);
        if (h.items && h.own < 0)
            return cx_refuse(r, NO_OWN_ROOM);
    }
    /* ---- what it will write */
    p = sx ? &Q.sx[t - FD_NT] : &Q.tr[t];
    sel_before = sx ? P.ssel[t - FD_NT] : P.t[t].clip_sel;
    if (!sx && a == t)                                  /* within its track the items and own clips follow it */
        for (i = 0; i < P.t[t].na; i++)
            h.items += P.t[t].arr[i].clip == c;
    if (!sx && a == t)
        for (i = FD_NC; i < FD_NCA; i++)
            h.owns += P.t[t].clip[i].used && P.t[t].clip[i].src == c;
    /* ---- the steps of undo, one group: the slot it goes to, the slot it leaves, the timeline, the own clip (at most 4) */
    src = *cx_clip(t, c);
    u_group_begin(nm);
    if (sx)
        cx_sx_keep(nm, a - FD_NT, b), cx_sx_keep(nm, t - FD_NT, c);
    else {
        u_push(nm, a, b), cx_kept(a, b);
        u_push(nm, t, c), cx_kept(t, c);
        if (h.items || h.owns)
            u_push_arr(nm, t);
        if (a != t && h.items)
            u_push(nm, t, h.own), cx_kept(t, h.own);
    }
    u_group_end();
    /* ---- the writes */
    if (!sx && a != t)
        tl_let_go(t, c, &h);                            /* (the own clip copied from the clip before it leaves) */
    r->result = cx_clip_into(&src, t, a, b, 0, 0);
    m_clip_init(cx_clip(t, c));
    cx_touch_clip(t, c), cx_touch_clip(a, b);
    if (a == t) {                                       /* within its track: the player, the chosen clip, the items and own clips follow it */
        if (p->clip == c)
            p->clip = (int8_t)b;                        /* (its step and its start kept: it plays on) */
        if (p->queued == c)
            p->queued = (int8_t)b;
        if (sx) {
            if (P.ssel[t - FD_NT] == c)
                P.ssel[t - FD_NT] = (uint8_t)b, cx_touch_project();
        } else {
            if (P.t[t].clip_sel == c)
                P.t[t].clip_sel = (uint8_t)b, cx_touch_track(t);
            for (i = 0; i < P.t[t].na; i++)
                if (P.t[t].arr[i].clip == c)
                    P.t[t].arr[i].clip = (uint8_t)b;
            for (i = FD_NC; i < FD_NCA; i++)
                if (P.t[t].clip[i].used && P.t[t].clip[i].src == c)
                    P.t[t].clip[i].src = (uint8_t)b, cx_touch_clip(t, i);
            if (h.items || h.owns)
                cx_touch_arr(t);
        }
        sel_after = sx ? P.ssel[t - FD_NT] : P.t[t].clip_sel;
        u_mark_move(t, c, b, sel_before, sel_after);   /* (an undo or redo of it: the player follows the clip, C2, 380; the chosen clip as before the move and as
                                                           it left it, 454) */
    } else {                                            /* to another: a wait dropped, the track it left stopped as a deleted clip's is */
        player_leave(t, c);
        if (!sx && P.t[t].clip_sel == c) {              /* the chosen clip: the nearest above, else below (the owner's answer 3); undo gives it back */
            chosen_set(t, c, chosen_after(t, c));
            u_mark_sel(t, c, P.t[t].clip_sel);
        }
    }
    return 1;
}
