/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The recording rules, in one place (docs/REFACTOR-SPEC.md 2.1, docs/M0-AUDIT.md 497).
 *
 * What a recording does to a command: a REC_CLIP recording (a new clip, `q_rec_clip`) or the transport's Record writing
 * into the clip that plays (`q_rec_slot`, which is either kind). Every command declares a class in cmd.def; rec_rule
 * answers from that class and the recording as it is now, and changes nothing:
 *   RR_ALLOW    nothing of a recording stands in its way
 *   RR_REFUSE   refused, code 2 (FD_E_REC_BUSY), in the command's own words
 *   RR_NOTHING  it would change nothing of the clip being recorded: taken, nothing done
 *   RR_END      a REC_CLIP recording it reaches ends first, cut to its bars (rec_rule_end does that)
 * "Being recorded into" is q_rec_slot for a move (from and onto) and for a copy's and a paste's slot they go onto (the
 * owner's answer 1, 17 December 2026); q_rec_clip, REC_CLIP's alone, for every other class, as before. A copy from a
 * clip being recorded is taken: the clip as it is at that moment. */
#include <math.h>
#include <string.h>

#include "cmd.h"
#include "core.h"

void span_do(fd_clip *cl, const fd_cmd *k);            /* cmd.c: CLIP_SPAN's and CLIP_LEN's change of a clip's shape */
void len_do(fd_clip *cl, const fd_cmd *k);
void loop_do(fd_clip *cl, const fd_cmd *k);

int fd_cmd_rec_class(int op)
{
    switch (op) {
#define FD_CMD(name, num, needs, rc, doc) case num: return rc;
#include "cmd.def"
#undef FD_CMD
    default: return RC_NONE;
    }
}

static int track(int t) { return t >= 0 && t < FD_NT; }
static int recorded(int t, int c) { return track(t) && c >= 0 && q_rec_slot(t, 0) == c; }     /* either kind */

/* the shape f would give the clip, by the command's own code on a copy, against the shape it has (467) */
static int shape_same(const fd_clip *cl, void (*f)(fd_clip *, const fd_cmd *), const fd_cmd *k)
{
    static fd_clip tmp;                                 /* (a clip is large: the file's own temporary, 391) */
    tmp = *cl;
    f(&tmp, k);
    return tmp.la == cl->la && tmp.lo == cl->lo && tmp.len == cl->len && tmp.pages == cl->pages;
}
/* PARAM_SET of the clip's own SPEED, FEEL, LENGTH or DIRECTION: would it change clip c? v as the sequencer's value takes it */
static int seq_changes(int t, int c, int id, float v)
{
    const fd_clip *cl = &P.t[t].clip[c];
    const fd_param *p = dev_param(dev_of(t, DV_SEQ), id);
    int iv;
    if (p && v == v) {
        if (p->kind == K_CONT)
            v = v < 0 ? 0 : v > 1 ? 1 : v;
        else
            v = v < p->min ? p->min : v > p->max ? p->max : v;
    }
    iv = (int)lroundf(v);
    switch (id) {
    case CL_SPEED: return cl->speed != (uint8_t)iv;
    case CL_FEEL: return cl->feel != (uint8_t)iv;
    case CL_DIR: return cl->dir != (uint8_t)iv;
    case CL_LEN: return cl->len != (uint16_t)(iv > FD_NS - m_clip_start(cl) ? FD_NS - m_clip_start(cl) : iv);
    default: return 0;
    }
}
/* does the undo (or redo) reach a clip a REC_CLIP recording is recording into? (Q6, 385) */
static int undo_reaches(const fd_cmd *k, int t)
{
    const int rc = q_rec_clip(t);
    return rc >= 0 && u_reaches(k->a != 0, t, rc);
}

int rec_rule(const fd_cmd *k)
{
    const int t = k->t, c = k->c, rc = q_rec_clip(k->t);
    int i;
    switch (fd_cmd_rec_class(k->op)) {
    case RC_CLIP:
        if (!track(t) || c < 0 || c >= FD_NCA || rc != c)
            return RR_ALLOW;
        if (k->op == FC_LANE_SET && k->b == 4)          /* (b 4 is its pad's pitch: the track's, not the clip's: 469) */
            return RR_ALLOW;
        if (k->op == FC_CAPTURE && k->a == 1)           /* (a 1 only forgets what was played: no clip changes) */
            return RR_ALLOW;
        return RR_REFUSE;
    case RC_SHAPE:
        if (!track(t) || c < 0 || c >= FD_NCA || rc != c)
            return RR_ALLOW;
        return shape_same(&P.t[t].clip[c], k->op == FC_CLIP_SPAN ? span_do : k->op == FC_CLIP_LOOP ? loop_do : len_do, k) ? RR_NOTHING : RR_REFUSE;
    case RC_PARAM:                                      /* (PARAM_SET's three sites ask with the device and value they found: cmd.c) */
        if (!track(t) || rc < 0)
            return RR_ALLOW;
        if (c >= 0 && c < FD_NCA && k->b >= 0 && k->b < FD_NS)     /* a lock by hand on a step of clip c (461, 466) */
            return c == rc ? RR_REFUSE : RR_ALLOW;
        if (k->dv == DV_SEQ && k->a >= CL_SPEED && k->a <= CL_DIR && rc == (c >= 0 && c < FD_NC ? c : P.t[t].clip_sel))
            return seq_changes(t, rc, k->a, k->v) ? RR_REFUSE : RR_NOTHING;     /* (its own SPEED .. DIRECTION: 461; to the value it has: 467) */
        return RR_ALLOW;
    case RC_MOVE:                                       /* from it or onto it */
        return recorded(t, c) || recorded(k->a, k->b) ? RR_REFUSE : RR_ALLOW;
    case RC_COPY:                                       /* onto it; from it is taken (the owner's answer 1) */
        return recorded(k->a, k->b) ? RR_REFUSE : RR_ALLOW;
    case RC_PUT:
        return recorded(t, c) ? RR_REFUSE : RR_ALLOW;
    case RC_ENDS:
        switch (k->op) {
        case FC_UNDO:                                   /* an undo or redo that reaches a new clip being recorded (Q6, 385) */
            for (i = 0; i < FD_NT; i++)
                if (undo_reaches(k, i))
                    return RR_END;
            return RR_ALLOW;
        case FC_SCENE_OP:                               /* row a's clips replaced (1) or taken out (3); a row put in moves the recording with its row (383) */
            if (k->b != 1 && k->b != 3)
                return RR_ALLOW;
            for (i = 0; i < FD_NT; i++)
                if (q_rec_clip(i) >= 0 && q_rec_clip(i) == k->a)
                    return RR_END;
            return RR_ALLOW;
        case FC_CLIP_OP:                                /* its clip (383); 4 and 5, crop and the loop into a new clip: refused on a clip being recorded into, either
                                                           kind, and end nothing (the design session's answer 8, 532) */
            if (k->a == 4 || k->a == 5)
                return recorded(t, c) || (track(t) && rc >= 0 && rc == c) ? RR_REFUSE : RR_ALLOW;
            return track(t) && rc >= 0 && rc == c ? RR_END : RR_ALLOW;
        default:                                        /* REC_CLIP on its track (a second recording there: 383), and the commands that change or keep
                                                           the whole track (B2, 392): a recording on it */
            return track(t) && rc >= 0 ? RR_END : RR_ALLOW;
        }
    default:
        return RR_ALLOW;
    }
}

void rec_rule_end(const fd_cmd *k)
{
    int i;
    if (rec_rule(k) != RR_END)
        return;
    switch (k->op) {
    case FC_UNDO:
        for (i = 0; i < FD_NT; i++)
            if (undo_reaches(k, i))
                q_rec_cut(i, 1);
        break;
    case FC_SCENE_OP:
        for (i = 0; i < FD_NT; i++)
            if (q_rec_clip(i) >= 0 && q_rec_clip(i) == k->a)
                q_rec_cut(i, 1);
        break;
    case FC_REC_CLIP:                                   /* the first ends at once, cut to its bars; Record stays on (383) */
        q_rec_cut(k->t, 0);
        break;
    default:                                            /* cut, and Record goes off with it (383) */
        q_rec_cut(k->t, 1);
        break;
    }
}
