/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: steps, the pads' notes, the clipboard, mappings, the host's settings.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "brackish.h"
#include "badrec.h"

/* ------------------------------------------------------------------ steps */
int kit_pitch(void) { return 36 + (T()->pad_sel & (FD_NPAD - 1)); }

int c_step_on(int t, const fd_clip *c, int s)
{
    int idx[FD_CHORD], n = m_step_notes(c, s, idx), i;
    if (t >= FD_NT || P.t[t].type != TY_KIT)            /* (a strip's: as a synth's, 255) */
        return n > 0;
    for (i = 0; i < n; i++)
        if (c->n[idx[i]].pitch == 36 + (P.t[t].pad_sel & (FD_NPAD - 1)))
            return 1;
    return 0;
}

static int in_scope(const fd_note *n) { return LT()->type != TY_KIT || n->pitch == kit_pitch(); }

void grow(int s)                                 /* a step went in: the clip reaches it (7.4) */
{
    const fd_clip *c = c_clip();
    const int page = s / 16, pages = page >= c->pages ? page + 1 : -1, len = page > m_clip_end(c) ? page * 16 + m_clip_tail(c) - m_clip_start(c) : -1;
    const int lo = c_lo();
    if (C.arr)                                          /* come from the arranger: a step launches nothing, for a launch takes the track off its arrangement (654) */
        ;
    else if (lo >= FD_NT) {                             /* a strip's: its clip plays, as a track's (255) */
        if (Q.sx[lo - FD_NT].clip < 0 && Q.sx[lo - FD_NT].queued < 0)
            cmd(FC_LAUNCH, lo, c_lo_sel(lo), 2, 0, 0, 0);     /* (the track's launch on its address, 275) */
    } else if (Q.tr[C.trk].clip < 0 && Q.tr[C.trk].queued < 0)     /* a step into a stopped track: its clip plays */
        cmd(FC_LAUNCH, C.trk, T()->clip_sel, 2, 0, 0, 0);
    if (pages >= 0 || len >= 0)
        clip(FC_CLIP_SPAN, -1, len, pages, 0);
    if (page == C.spage[lo])
        C.ghost = 0;
}

void set_last(const fd_clip *c, int s)
{
    int idx[FD_CHORD], n = m_step_notes(c, s, idx), i, k = 0;
    if (c_lo() >= FD_NT)                                /* (a strip's step has no pitch to remember: 256) */
        return;
    for (i = 0; i < n; i++)
        if (in_scope(&c->n[idx[i]]))
            C.last[C.trk][k] = c->n[idx[i]].pitch, C.lastv[C.trk][k] = c->n[idx[i]].vel, k++;
    if (k)
        C.nlast[C.trk] = (uint8_t)k;
}

int c_step_semis(int t, const fd_clip *c, int s, int pad)
{
    const fd_lock *l = m_lock_get(c, s, P.t[t].slot[pad & (FD_NPAD - 1)].sid, PS_PITCH);
    return l ? (int)lroundf(l->v) : 0;
}
/* a kit's pad on a step: so many semitones off its pitch, as a lock of the pad's own pitch; none: no lock */
void step_semis(int s, int pad, int semis)
{
    const int t = C.trk, sid = (int)T()->slot[pad & (FD_NPAD - 1)].sid;
    if (semis) cmdq(FC_PARAM_SET, t, c_lo_sel(t), -1, PS_PITCH, s, sid, (float)semis, 0, 0);
    else if (m_lock_get(c_clip(), s, (uint32_t)sid, PS_PITCH)) cmdq(FC_PARAM_UNLOCK, t, c_lo_sel(t), -1, PS_PITCH, s, sid, 0, 0, 0);
}
void last_default(void)
{
    const int t = C.trk;
    if (T()->type == TY_KIT) {                          /* the chosen pad, as hard and as far off its pitch as it was last struck (docs/M0-AUDIT.md 92) */
        const int same = C.nlast[t] == 1 && C.last[t][0] == kit_pitch();
        C.last[t][0] = (uint8_t)kit_pitch(), C.lastv[t][0] = (uint8_t)(same && C.lastv[t][0] ? C.lastv[t][0] : 100), C.nlast[t] = 1;
        if (!same)
            C.lastsemi[t] = 0;
    } else if (!C.nlast[t]) {
        C.last[t][0] = (uint8_t)clampi(36 + 12 * T()->oct + m_t_scale_pitch(T(), 0) + 12, 0, 127);
        C.lastv[t][0] = 100, C.nlast[t] = 1;
    }
}

void ctl_step_fill(int s, const uint8_t *pitch, const uint8_t *vel, int n)
{
    int i;
    for (i = 0; i < n; i++)                             /* a step with nothing on it takes the track's own trig values first: the command's doing */
        clip(FC_NOTE_PUT, s, pitch[i], vel[i], 0);
    if (LT()->type == TY_KIT && n == 1)                  /* a kit's pad: at the pitch it was last struck at */
        step_semis(s, pitch[0] - 36, C.last[C.trk][0] == pitch[0] ? C.lastsemi[C.trk] : 0);
    grow(s);
}

/* a click on a step with notes: cleared, its values and its locks with it. A kit's step is its chosen pad's: the pad's
 * note and the pad's own locks, by the command the page's click sends (cmd.c, FC_NOTE_TOGGLE; docs/M0-AUDIT.md 171) */
void step_unfill(int s)
{
    if (LT()->type != TY_KIT)                           /* (a strip's: as a synth's, 256) */
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
    else if (c_step_on(C.trk, c_clip(), s))
        clip(FC_NOTE_TOGGLE, s, kit_pitch(), 0, 0);
}

static float trig_get(const fd_clip *c, int s, int id)
{
    int idx[FD_CHORD];
    const int n = m_step_notes(c, s, idx);
    fd_trig tg;
    const fd_trig *g = m_trig_eff(LT(), c, s, &tg);     /* (a kit under LANES: the chosen pad's; a strip's as a synth's, 257) */
    switch (id) {
    case TG_MICRO: return n ? c->n[idx[0]].micro : 0;
    case TG_RATCH: return g->ratch;
    case TG_CHANCE: return g->chance;
    case TG_COND: return g->cond;
    case TG_FUNC: return g->func;
    case TG_AMOUNT: return g->amt;
    case TG_LENGTH: return n ? c->n[idx[0]].len : LT()->deflen;
    default: return (g->flags & TF_SLIDE) != 0;
    }
}

void trig_set(int s, int id, int v)
{
    const fd_clip *c = c_clip();
    int i;
    switch (id) {
    case TG_MICRO:
    case TG_LENGTH:
        for (i = 0; i < c->nn; i++)
            if (c->n[i].step == s && in_scope(&c->n[i]))
                clip(FC_NOTE_EDIT, s, c->n[i].pitch, id == TG_MICRO ? 3 : 1, (float)v);
        break;
    case TG_RATCH: clip(FC_TRIG_SET, s, 2, v, 0); break;
    case TG_CHANCE: clip(FC_TRIG_SET, s, 0, v, 0); break;
    case TG_COND: clip(FC_TRIG_SET, s, 1, v, 0); break;
    case TG_FUNC: clip(FC_TRIG_SET, s, 3, v, 0); break;
    case TG_AMOUNT: clip(FC_TRIG_SET, s, 4, v, 0); break;
    default: clip(FC_TRIG_SET, s, 5, v != 0, 0); break;
    }
}

const char *c_idle(const fd_target *g, const char **why)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read; never idle (258) */
        return 0;
    const fd_track *tr = &P.t[g->track];
    const fd_slot *sl = &tr->slot[m_cur_slot(tr)], *ps = &tr->slot[tr->type == TY_KIT ? tr->pad_sel & (FD_NPAD - 1) : 0];     /* the chosen layer's device; the pad's own place, which keeps its routing */
    const char *w = 0, *s = 0;
    if (g->trig)
        ;
    else if (g->dv == DV_ZONE) {                        /* ZONES with no zones: nothing to set yet (second reader 147) */
        if (!tr->nzone) w = "NO ZONES", s = "There are no zones yet: press the front to add a sound";
    } else if (g->dv == DV_CRP) {                      /* CHORALROOT's numbers: each belongs to a perform mode */
        const int sl = crp_slot(g->p->id), i = (g->p->id - CRB) % 8, pf = sl >= 0 && sl < FD_NMFX ? (int)lroundf(tr->mfxp[sl][9]) : 0;
        static const uint8_t uses[CRB_N] = { 1 << 2, 1 << 3 | 1 << 4, 1 << 4, 1 << 4, 1 << 3, 1 << 3 | 1 << 4 };     /* SLOP 2, ARP 3, PATTERN 4 */
        static const char *const why[CRB_N] = { "AMOUNT is SLOP's: how uneven", "SWING is ARP's and PATTERN's", "PATTERN is the PATTERN mode's", "ROTATE is the PATTERN mode's",
                                                "HOLD is ARP's: it goes on with no key down", "RETRIG is ARP's and PATTERN's: a new root starts it again" };
        if (i >= 0 && i < CRB_N && !(uses[i] >> pf & 1)) w = "NOT USED", s = why[i];
    } else if (g->dv == DV_SHAPE) {                    /* STRUM's shape: there must be a chord, and the string */
        if (!shape_chord(g->track)) w = "NO CHORD", s = "The strings are open: choose a chord first";
        else if (g->p->id < SHP_KEEP && g->p->id - SHP >= st_strings((int)lroundf(tr->synth[ST_TUNING]))) w = "NO STRING", s = "The bass has four strings";
        else if (g->p->id == SHP_KEEP && st_edited(tr->sblob, tr->synth, shape_chord(g->track)) < 0) w = "FOUND", s = "Turn a string's fret to make the shape yours";
    } else if (g->d == dev_insert(IN_REVERB)) {        /* (780) */
        if (g->p->id > RVB_MODE && c_verb_classic(g)) w = "CLASSIC", s = "Classic is the old reverb: this is for the rooms";
        else if (g->p->id == RVB_RELEASE && dev_get(g->track >= 0 && g->track < FD_NT ? g->track : 0, g->dv, RVB_DUCK) < 0.005f) w = "DUCK 0", s = "Duck is at 0";
    } else if (g->dv == DV_STRIP) {
        const int mode = (int)(ps->strip[PS_MODE] + 0.5f);
        if (g->p->id == KP + PS_FX) {                   /* how much goes into the effects: there must be effects, and the pad must enter them */
            if (!m_insert_n(tr)) w = "NO EFFECTS", s = "The track has no effects";
            else if ((int)(ps->strip[PS_ENTRY] + 0.5f) >= m_insert_n(tr)) w = "DRY", s = "The pad goes past the effects";
        } else if (g->p->id >= KP + PS_MODE && m_lay_n(tr, tr->pad_sel & (FD_NPAD - 1)) < 2)       /* how its layers share a hit: there must be more than one */
            w = "1 LAYER", s = "The pad has one layer";
        else if (g->p->id == KP + PS_MORPH && mode != PM_MORPH) w = FD_PM_NAME[mode % PM_N], s = "Morph is for Morph mode";
        else if (g->p->id == KP + PS_FADE && mode != PM_VEL) w = FD_PM_NAME[mode % PM_N], s = "Fade is for Velocity mode";
        else if (g->p->id == KP + PS_NOREP && mode != PM_RANDOM) w = FD_PM_NAME[mode % PM_N], s = "No repeat is for Random mode";
    } else if (g->dv == DV_SOUND && (tr->type == TY_SAMPLER || (tr->type == TY_KIT && sl->src == SRC_SAMPLE))) {
        const int classic = sl->p[SM_MODE] > 0.5f;
        switch (g->p->id) {
        case SM_CUT: case SM_RES:
            if (sl->p[SM_FILT] < 0.5f) w = "FILTER OFF", s = "The filter is off";
            break;
        case SM_LOOP: case SM_LSTART: case SM_LEND:
            if (!classic) w = "1-SHOT", s = "The loop is for Classic mode";
            else if (g->p->id != SM_LOOP && sl->p[SM_LOOP] < 0.5f) w = "LOOP OFF", s = "The loop is off";
            break;
        case SM_ATT: case SM_DEC: case SM_SUS: case SM_REL:
            if (!classic) w = "1-SHOT", s = "The envelope is for Classic mode";
            break;
        case SM_FIN: case SM_FOUT:
            if (classic) w = "CLASSIC", s = "The fades are for 1-Shot mode";
            break;
        default: break;
        }
    } else if (g->dv == DV_SOUND && c_brackish(g->track))
        w = c_bk_idle(g->track, g->p->id, &s);
    else if (g->dv == DV_SOUND && c_radio(g->track))
        w = c_rx_idle(g->track, g->p->id, &s);
    else if (g->dv == DV_PADS)
        w = c_bend_idle(g->track, g->p->id, &s);
    if (why)
        *why = s;
    return w;
}
static float target_get(const fd_target *g);
/* a clip's own value (its speed, its length, an audio clip's) is read from the clip the track has chosen: with an item's own clip open
 * (c_oclip, 622) that one stands in for it while it is read */
float c_target_get(const fd_target *g)
{
    const int t = g->track, own = t >= 0 && t < FD_NT && c_oclip(t) >= 0;
    const uint8_t was = own ? P.t[t].clip_sel : 0;
    float v;
    if (own) P.t[t].clip_sel = (uint8_t)c_lo_sel(t);
    v = target_get(g);
    if (own) P.t[t].clip_sel = was;
    return v;
}
static float target_get(const fd_target *g)
{
    int hs[16];
    const int nh = c_held_steps(hs);
    if (g->dv == DV_MACRO)
        return m_mm(&P, g->track)->mac[g->p->id & (FD_NMAC - 1)];     /* (a track's, or a strip's: 248) */
    if (g->dv == DV_STRIP) {
        const fd_slot *ps = &P.t[g->track].slot[P.t[g->track].pad_sel & (FD_NPAD - 1)];
        const fd_lock *l = nh ? m_lock_get(c_clip(), hs[0], ps->sid, g->p->id - KP) : 0;      /* a held step's lock on it */
        return l ? l->v : ps->strip[(g->p->id - KP) % PS_NP];
    }
    if (g->dv == DV_ROUTE)
        return route_get(g->track, g->p->id);
    if (g->dv == DV_ZONE)
        return zone_get(g->track, g->p->id);
    if (g->dv == DV_SHAPE)
        return shape_get(g->track, g->p->id);
    if (g->dv == DV_CRP)
        return (float)crp_get(g->track, g->p->id);
    if (nh && g->trig)
        return trig_get(c_clip(), hs[0], g->p->id);
    if (nh && c_lo() >= FD_NT) {                        /* a strip's page: the held step's lock in the strip's clip, by its device's id, as a track's shows its own (238; 270) */
        const fd_lock *l = m_lock_get(c_clip(), hs[0], sx_inst(c_lo() - FD_NT, g->dv), g->p->id);
        return l ? l->v : dev_get(g->track, g->dv, g->p->id);
    }
    if (nh) {
        const int slot = DV_INS_SLOT(g->dv);           /* a lock is on a device: the track's sound, or the effect in that place */
        const fd_lock *l = m_lock_get(c_clip(), hs[0], slot >= 0 ? P.t[g->track].id_ins[slot] : DV_MFX_SLOT(g->dv) >= 0 ? P.t[g->track].id_mfx[DV_MFX_SLOT(g->dv)] : g->dv == DV_MIX ? P.t[g->track].id_mix : m_src_inst(&P.t[g->track], m_cur_slot(&P.t[g->track])), g->p->id);     /* (its MIX's too, 262) */
        if (l)
            return l->v;
    }
    if (c_tumble_dev(g->d))                           /* TUMBLE's shape: the sequencer's own values */
        return P.t[g->track].seqp[g->p->id % TB_NP];
    if (g->dv == DV_SEQ && g->p->id >= LN_LEN) {        /* the chosen pad's lane: 0 is "as the clip has it" */
        const fd_lane *l = &c_clip()->lane[P.t[g->track].pad_sel & (FD_NLANE - 1)];
        return g->p->id == LN_LEN ? l->len : g->p->id == LN_SPEED ? l->speed : l->dir;
    }
    if (!nh && !g->trig && g->dv == DV_SOUND && c_brackish(g->track) && g->p->id >= 0 && g->p->id < BK_NP)
        return bk_heard(g->track, g->p->id);            /* BRACKISH: while something thrown is heard, that, and a knob turned goes on from it, as in the page (760) */
    if (!nh && !g->trig && g->dv == DV_SOUND && c_radio(g->track) && g->p->id >= 0 && g->p->id < RX_NP)
        return rx_heard(g->track, g->p->id);            /* .. and a BAD RECEPTION (808) */
    return dev_get(g->track, g->dv, g->p->id);
}

/* the edits a held step takes from Volume, the wheel, Plus / Minus and Left / Right (7.2). what: 0 velocity,
 * 1 length, 2 pitch, 3 micro */
void edit_steps(const int *hs, int nh, int what, int d)
{
    static const char *const NAME[4] = { "VELOCITY", "LENGTH", "NOTE", "MICRO" };
    const fd_clip *c = c_clip();
    char num[16] = "-", unit[8] = "", nm[16] = "-";
    float bar = 0;
    int i, j, k, first = 1, went = 0;
    if (what == 2 && LT()->type == TY_KIT)
        return;
    if (c_lo() >= FD_NT && (what == 0 || what == 2)) {  /* a strip's step plays no note: it has no pitch and no velocity to change (257) */
        lo_refuse(what ? "NO NOTE" : "NO VELOCITY", what ? "Its steps play no notes to move" : "Its steps play no notes to strike");
        return;
    }
    keep_once(NAME[what]);
    for (k = 0; k < nh; k++) {                          /* each note by itself, to what it becomes */
        int at[FD_CHORD], m = 0;
        for (i = 0; i < c->nn && m < FD_CHORD; i++)
            if (c->n[i].step == hs[k] && in_scope(&c->n[i]))
                at[m++] = i;
        if (what == 2)                                  /* pitches move from the far end, so that no note lands on one still to move */
            for (i = 1; i < m; i++)
                for (j = i; j > 0 && (d > 0 ? c->n[at[j]].pitch > c->n[at[j - 1]].pitch : c->n[at[j]].pitch < c->n[at[j - 1]].pitch); j--) {
                    const int w = at[j];
                    at[j] = at[j - 1], at[j - 1] = w;
                }
        for (i = 0; i < m; i++) {
            const fd_note *n = &c->n[at[i]];
            const int to = what == 0 ? clampi(n->vel + d, 1, 127) : what == 1 ? clampi(n->len + d, 3, 64 * FD_SUB)
                           : what == 2 ? clampi(n->pitch + d, 0, 127) : clampi(n->micro + d, -23, 23), was = n->pitch;
            if (clip(FC_NOTE_EDIT, hs[k], n->pitch, what == 3 ? 3 : what, (float)to) && what == 2 && was + 1 == C.nb_sel)
                went = to + 1;
        }
    }
    if (went)                                           /* BEND: the choice goes with the note it is on, and not to the one that comes to its pitch (809) */
        C.nb_sel = went;
    for (k = 0; k < nh; k++)
        for (i = 0; i < c->nn; i++) {
            const fd_note *n = &c->n[i];
            if (n->step != hs[k] || !in_scope(n))
                continue;
            if (!first)
                continue;
            first = 0;
            if (what == 0) snprintf(num, sizeof num, "%d", n->vel), bar = (float)n->vel / 127.0f;
            else if (what == 1) {
                if (n->len % FD_SUB == 0) snprintf(num, sizeof num, "%d", n->len / FD_SUB);
                else snprintf(num, sizeof num, "%.2f", (double)n->len / FD_SUB);
                strcpy(unit, "STEPS"), bar = (float)n->len / (16.0f * FD_SUB);
            } else if (what == 2) c_note_name(C.trk, n->pitch, 0, num, sizeof num), c_note_name(C.trk, n->pitch, 1, nm, sizeof nm), bar = (float)n->pitch / 127.0f;
            else snprintf(num, sizeof num, "%+d", n->micro), strcpy(unit, "/384"), bar = (float)(n->micro + 23) / 46.0f;
        }
    if (first)
        return;
    pop_text(NAME[what], num, unit, clampf(bar, 0, 1));
    say("%s: %s %s", what == 0 ? "Velocity" : what == 1 ? "Length" : what == 2 ? "Note" : "Micro timing", what == 2 ? nm : num,
        what == 1 ? "steps" : "");
    if (nh)
        set_last(c, hs[0]);
}

/* ------------------------------------------------------------------ the pads' notes (6.3) */
int c_pad_pitch(int t, int pad)
{
    static const int8_t WHITE[8] = { 0, 2, 4, 5, 7, 9, 11, 12 }, BLACK[8] = { -1, 1, 3, -1, 6, 8, 10, -1 };
    const fd_track *k = &P.t[t];
    const int r = pad / 8;
    int c = pad % 8, p;
    if (k->type == TY_AUDIO)                            /* .. and no notes: its pads have no job until Sampling Mode gives them one */
        return -1;
    if (k->type == TY_KIT) {                            /* (docs/M0-AUDIT.md 50) */
        if (m_kit_both(k))                              /* every pad a pad: bank 1 on the left, bank 2 on the right */
            return 36 + (c < 4 ? 0 : 16) + r * 4 + (c & 3);
        return c < 4 ? 36 + (k->pad_sel & 16) + r * 4 + c : 36 + (k->pad_sel & (FD_NPAD - 1));     /* the chosen pad's bank, and that pad at sixteen strengths */
    }
    if (k->layout == LY_STRUM && k->type == TY_SYNTH && k->engine == EN_STRUM)        /* STRUM's strings: the bottom row; the rows above are its chords (c_strum_pad) */
        return r ? -1 : c == 0 ? STP_MUTE : c == 7 ? STP_ALL : STP_S1 + c - 1;
    if (k->layout == LY_TANKS && k->type == TY_SYNTH && k->engine == EN_BRACKISH) {      /* BRACKISH's: a column a tank, from the bottom struck at its own note, shaken, fed, dropped (brackish.h, BKN_*) */
        p = r ? (r - 1) * 8 + c : 60 + 12 * k->oct + m_t_scale_pitch(k, c);
        return p > 127 ? -1 : p;
    }
    if (k->layout == LY_RADIO && k->type == TY_SYNTH && k->engine == EN_BADREC)       /* BAD RECEPTION's: a column a station, from the bottom its kept moments (no notes), its bits, its beat, tuned to (badrec.h) */
        return r == 0 ? -1 : r == 3 ? 60 + c : (r - 1) * 8 + c;
    if (m_pad_bend(k) && --c < 0)                       /* PAD BEND: the left column bends, and the notes stand one pad to the right, the last column's gone (793) */
        return -1;
    switch (k->layout) {
    case LY_CHROM: p = 36 + 12 * k->oct + m_t_root(k) + c + 5 * r; break;
    case LY_KEYS:
        if ((r & 1) && BLACK[c] < 0)
            return -1;
        p = 48 + 12 * k->oct + 12 * (r / 2) + ((r & 1) ? BLACK[c] : WHITE[c]);
        break;
    case LY_OCT4: p = 36 + 12 * k->oct + 12 * r + m_t_scale_pitch(k, c); break;      /* a row an octave of the scale */
    default: p = 36 + 12 * k->oct + m_t_scale_pitch(k, c + 3 * r); break;
    }
    return p < 0 || p > 127 ? -1 : p;
}

/* STRUM's chord pads (docs/DEVICES-PLAN.md 5.4): the three rows above the strings, the scale's seven degrees across.
 * The lowest row each degree's own triad (major, minor or diminished, as the scale has it), the next its seventh, the
 * top a sus (a fourth where the scale's fourth above is perfect, else a second). The eighth column: OPEN strings,
 * CAPO down, CAPO up. A CHORD value, or SPAD_OPEN, SPAD_DOWN, SPAD_UP; -1: not one of them */
int c_strum_pad(int t, int pad)
{
    const fd_track *k = &P.t[t];
    const int r = pad / 8, c = pad % 8;
    if (k->type != TY_SYNTH || k->engine != EN_STRUM || k->layout != LY_STRUM || r < 1 || r > 3)
        return -1;
    if (c == 7)
        return r == 1 ? SPAD_OPEN : r == 2 ? SPAD_DOWN : SPAD_UP;
    {
        const int p0 = m_t_scale_pitch(k, c), third = m_t_scale_pitch(k, c + 2) - p0, fifth = m_t_scale_pitch(k, c + 4) - p0;
        const int four = m_t_scale_pitch(k, c + 3) - p0, sev = m_t_scale_pitch(k, c + 6) - p0;
        const int minor = third == 3, dim = minor && fifth == 6;
        const int col = r == 1 ? (dim ? STC_DIM : minor ? STC_MIN : STC_MAJ)
                      : r == 2 ? (dim ? STC_M7B5 : minor ? STC_MIN7 : sev == 11 ? STC_MAJ7 : STC_7)
                      : four == 5 ? STC_SUS4 : STC_SUS2;
        return st_chord(p0, col);
    }
}

/* ------------------------------------------------------------------ the clipboard (7.7) */
/* A kit (the owner's, docs/M0-AUDIT.md 164: "on both move and the GUI it should take only the pad"): a step is copied,
 * cut and pasted for the chosen pad alone, as the page does it (web/js/view.js, stepsTake, stepsCut, stepsPut). The
 * pad's note and its own locks are the pad's; the step's values (chance, ratchet and the rest) are every pad's on
 * that step, so they come along and go only where no other pad has a note there.
 * pad_owns: that device is the pad's own: what it holds, its routing, one of its layers */
static int pad_owns(const fd_track *k, int pad, uint32_t inst)
{
    return m_inst_pad(k, inst) == pad;
}

static int pad_others(const fd_clip *c, int s, int pitch)   /* another pad has a note on that step */
{
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == s && c->n[i].pitch != pitch)
            return 1;
    return 0;
}

/* the chosen pad's own off a step: all of the step when nobody else is on it. -> another pad is */
static int ctl_pad_off(int s)
{
    const fd_clip *c = c_clip();
    const int pad = T()->pad_sel & (FD_NPAD - 1), pitch = kit_pitch();
    uint32_t done[8];
    int i, j, nd = 0;
    if (!pad_others(c, s, pitch)) {
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
        return 0;
    }
    for (i = 0; i < c->nl; i++) {                       /* its devices with a lock there, found before anything is taken off */
        if (c->l[i].step != s || !pad_owns(T(), pad, c->l[i].inst))
            continue;
        for (j = 0; j < nd && done[j] != c->l[i].inst; j++)
            ;
        if (j == nd && nd < 8)
            done[nd++] = c->l[i].inst;
    }
    for (i = 0; i < c->nn && !(c->n[i].step == s && c->n[i].pitch == pitch); i++)
        ;
    if (i < c->nn)
        clip(FC_NOTE_DEL, s, pitch, 0, 0);
    for (j = 0; j < nd; j++)                            /* every lock that device has on the step */
        clip(FC_PARAM_UNLOCK, -1, s, (int)done[j], 0);
    return 1;
}

void cb_take(const fd_clip *c, int s, cb_step *o)
{
    int i;
    memset(o, 0, sizeof *o);
    o->pad = -1;
    o->trig = c->t[s];
    for (i = 0; i < c->nn && o->n < FD_CHORD; i++)
        if (c->n[i].step == s)
            o->note[o->n++] = c->n[i];
    for (i = 0; i < c->nl && o->nl < 8; i++)
        if (c->l[i].step == s)
            o->lock[o->nl++] = c->l[i];
    o->has = 1;
}

static void cb_take_here(const fd_clip *c, int s, cb_step *o)   /* as the track has it: a kit's for the chosen pad alone */
{
    const int pad = LT()->pad_sel & (FD_NPAD - 1);
    int i;
    if (LT()->type != TY_KIT) {                         /* (a strip's: as a synth's, 255) */
        cb_take(c, s, o);
        return;
    }
    memset(o, 0, sizeof *o);
    o->pad = (int8_t)pad;
    o->trig = c->t[s];
    for (i = 0; i < c->nn && !o->n; i++)
        if (c->n[i].step == s && c->n[i].pitch == kit_pitch())
            o->note[o->n++] = c->n[i];
    for (i = 0; i < c->nl && o->nl < 8; i++)
        if (c->l[i].step == s && pad_owns(T(), pad, c->l[i].inst))
            o->lock[o->nl++] = c->l[i];
    o->has = 1;
}

static void cb_trig(int s, const fd_trig *g)
{
    clip(FC_TRIG_SET, s, 0, g->chance, 0);
    clip(FC_TRIG_SET, s, 1, g->cond, 0);
    clip(FC_TRIG_SET, s, 2, g->ratch, 0);
    clip(FC_TRIG_SET, s, 3, g->func, 0);
    clip(FC_TRIG_SET, s, 4, g->amt, 0);
    clip(FC_TRIG_SET, s, 5, (g->flags & TF_SLIDE) != 0, 0);
    clip(FC_TRIG_SET, s, 6, (g->flags & TF_MUTE) != 0, 0);
}

/* notes put in whole on a step, their shapes with them (NOTE_GROUP a 4, docs/M0-AUDIT.md 809). A kit's and a strip's have none: put in one by one */
static void cb_notes(int s, const cb_step *o)
{
    uint8_t b[FD_CHORD * (9 + FD_SHBYTES)], *w = b;
    int i;
    for (i = 0; i < o->n && (LT()->type == TY_KIT || c_lo() >= FD_NT); i++) {
        clip(FC_NOTE_PUT, s, o->note[i].pitch, o->note[i].vel, (float)o->note[i].len);
        if (o->note[i].micro)
            clip(FC_NOTE_EDIT, s, o->note[i].pitch, 3, (float)o->note[i].micro);
    }
    if (i || !o->n)
        return;
    for (i = 0; i < o->n; i++, w += 9 + FD_SHBYTES) {
        const fd_note *n = &o->note[i];
        const fd_shape q = m_shape_of(n);
        w[0] = (uint8_t)s, w[1] = (uint8_t)n->micro, w[2] = n->pitch, w[3] = n->vel, w[4] = (uint8_t)(n->len & 255), w[5] = (uint8_t)(n->len >> 8);
        w[6] = w[7] = w[8] = 0;                         /* (a kit's pad's own chance, condition and ratchet: nothing here) */
        m_sh_bytes(&q, w + 9);
    }
    if (!cmdq(FC_NOTE_GROUP, c_lo(), c_lo_sel(c_lo()), -1, 4, 0, 0, 0, b, (int)(w - b)))
        refused();
}
static int g_dropped;                                   /* locks a paste could not carry (261) */
void cb_put(int s, const cb_step *o)
{
    int i;
    if (o->pad >= 0 && LT()->type == TY_KIT) {          /* taken for a pad: onto the chosen pad, the others on the step left alone */
        const int others = ctl_pad_off(s), same = (T()->pad_sel & (FD_NPAD - 1)) == o->pad;
        if (o->n) {
            clip(FC_NOTE_PUT, s, kit_pitch(), o->note[0].vel, (float)o->note[0].len);
            if (o->note[0].micro)
                clip(FC_NOTE_EDIT, s, kit_pitch(), 3, (float)o->note[0].micro);
            if (!others)
                cb_trig(s, &o->trig);
        }
        for (i = 0; same && i < o->nl; i++) {          /* its locks name that pad's devices: only onto the pad they were taken from; on another kit, the same kind's (261) */
            uint32_t in;
            int pa;
            if (!r_lock_carry(&P, C.cb_clip / FD_NC, c_lo(), o->lock[i].inst, o->lock[i].param, &in, &pa)
                || !cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, pa, s, (int)in, o->lock[i].v, 0, 0))
                g_dropped++;
        }
        grow(s);
        return;
    }
    if (!clip(FC_STEP_CLEAR, s, 0, 0, 0) && g_hush)
        return;                                         /* (refused: nothing more of the step: 465) */
    cb_notes(s, o);
    cb_trig(s, &o->trig);                               /* after the notes: the first of them gave the step the track's own */
    for (i = 0; i < o->nl; i++) {                       /* a lock: onto the same kind of device on the lane owner it is pasted to, or dropped (261) */
        uint32_t in;
        int pa;
        if (!r_lock_carry(&P, C.cb_clip / FD_NC, c_lo(), o->lock[i].inst, o->lock[i].param, &in, &pa)
            || !cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, pa, s, (int)in, o->lock[i].v, 0, 0))     /* (the lane owner's: a strip's too, 255) */
            g_dropped++;
    }
    grow(s);
}

void cb_paste(int s)
{
    int i;
    if (!C.cb_n)
        return;
    keep_once("PASTE");
    g_dropped = 0;
    for (i = 0; i < C.cb_n && !g_hush; i++)
        if (s + C.cb[i].off < FD_NS && s + C.cb[i].off >= 0)
            cb_put(s + C.cb[i].off, &C.cb[i]);
    if (g_hush)                                         /* refused: said once, nothing pasted said, and Copy still armed (465) */
        return;
    if (g_dropped) {                                    /* locks whose kind of device the target has not: said, and counted (261) */
        char a[20], b[24];
        snprintf(a, sizeof a, "STEP %d PASTED", s % 16 + 1);
        snprintf(b, sizeof b, "%d LOCK%s DROPPED", g_dropped, g_dropped == 1 ? "" : "S");
        toast(a, b);
        say("Step %d pasted, %d lock%s dropped", s % 16 + 1, g_dropped, g_dropped == 1 ? "" : "s");
    } else {
        say("Step %d pasted", s % 16 + 1);
        shown("STEP", s % 16 + 1, "PASTED");
    }
    C.edit_open = 0;
    C.cb_armed = 0;                                     /* any paste uses up "Copy let go: the next step pastes once" (273): it never waits on to paste over a
                                                           step pressed much later, on another track or return */
}

void marks_clear(void)
{
    memset(C.cb_mark, 0, sizeof C.cb_mark);
    C.cb_armed = 0;
}

void step_copy(int s)
{
    const fd_clip *c = c_clip();
    if (LT()->type == TY_KIT ? !c_step_on(C.trk, c, s) : !m_step_any(c, s)) {     /* an empty step (a kit: the chosen pad's): the clipboard pasted there */
        cb_paste(s);
        return;
    }
    if (!C.cb_hold) {                                   /* the first of this hold: a new group */
        C.cb_n = 0;
        marks_clear();
        C.cb_hold = 1;
    }
    if (C.cb_n < 16) {
        cb_take_here(c, s, &C.cb[C.cb_n]);
        C.cb[C.cb_n].off = (int8_t)(C.cb_n ? s - C.cb_trk : 0);
        if (!C.cb_n)
            C.cb_trk = s;
        C.cb_n++;
        C.cb_mark[s / 32] |= 1u << (s % 32);
        C.cb_clip = c_lo() * FD_NC + c_lo_sel(c_lo());     /* (the lane owner's: a strip's at FD_NT + s, 256) */
    }
    say("Step %d copied", s % 16 + 1);
    shown("STEP", s % 16 + 1, "COPIED");
}

void step_delete(int s)
{
    const fd_clip *c = c_clip();
    if (C.cb_cut) {                                     /* right after a cut: pasted here, over what was on it */
        cb_paste(s);
        C.cb_cut = 0;
        return;
    }
    if (LT()->type == TY_KIT ? !c_step_on(C.trk, c, s) : !m_step_any(c, s)) {
        cb_paste(s);
        return;
    }
    keep_once("CUT STEP");
    marks_clear();
    cb_take_here(c, s, &C.cb[0]);
    C.cb[0].off = 0, C.cb_n = 1, C.cb_trk = s;
    C.cb_clip = c_lo() * FD_NC + c_lo_sel(c_lo());     /* (whose: where its locks' devices are, 261) */
    if (LT()->type == TY_KIT)                           /* the pad's own: the other pads on the step keep theirs */
        ctl_pad_off(s);
    else
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
    C.cb_cut = 1;
    C.edit_open = 0;
    say("Step %d cut", s % 16 + 1);
    shown("STEP", s % 16 + 1, "CUT");
}

/* ------------------------------------------------------------------ mappings and macros on the knobs (docs/M0-AUDIT.md 80, 99)
 * What the page does with a drag from a source onto a knob, the Move does with a view: a source is chosen (a random
 * one of the device's, something the hand does, one of the kit's macros), and while the view is up each knob sets how
 * far its value follows that source instead of setting the value. A press of the wheel is the next source */
/* whose mappings a knob's target is under: its track's, or FD_NT + s for a strip's device, MACROS or modulator (248) */
int g_owner(const fd_target *g)
{
    const int s = DV_RET_BUS(g->dv) >= 0 ? DV_RET_BUS(g->dv) : DV_SFX_S(g->dv) >= 0 ? DV_SFX_S(g->dv) : DV_SMIX_S(g->dv) >= 0 ? DV_SMIX_S(g->dv) : DV_SMOD_S(g->dv);
    return s >= 0 ? FD_NT + s : g->dv == DV_MACRO && g->track >= FD_NT ? g->track : g->track;
}
int c_tgt_owner(const fd_target *g) { return g_owner(g); }
int c_mm_owner(void) { return c_sx_strip() >= 0 ? FD_NT + c_sx_strip() : C.trk; }
/* the device a knob's target is of, and the value, as a mapping names them; 0: none a mapping can name */
static uint32_t map_inst(const fd_target *g, int *param, int layer)
{
    const fd_track *k = &P.t[g->track < FD_NT ? g->track : 0];
    const int slot = DV_INS_SLOT(g->dv), s = g_owner(g) - FD_NT;
    *param = g->p->id;
    if (g->trig || (g->p->kind != K_CONT && layer != ML_MAC))  /* a macro takes a value that moves in steps too, as the page's does (7.4) */
        return 0;
    if (g->p->kind != K_CONT && !(g->p->max > g->p->min))
        return 0;
    if (s >= 0 && s < 3) {                              /* a strip's: its effects, its MIX, its modulators (248) */
        if (DV_RET_BUS(g->dv) >= 0) return P.id_fx[s];
        if (DV_SFX_S(g->dv) >= 0) return P.xid[s][DV_SFX_I(g->dv)];
        if (DV_SMIX_S(g->dv) >= 0) return SX_MIX_INST(s);
        if (DV_SMOD_S(g->dv) >= 0) return P.sxm[s].id_mod[DV_SMOD_I(g->dv)];
        return 0;
    }
    if (DV_MFX_SLOT(g->dv) >= 0)                        /* a MIDI effect's values: any source's to move (docs/DEVICES-PLAN.md 1.2, 1.3; review B6) */
        return k->id_mfx[DV_MFX_SLOT(g->dv)];
    if (DV_MOD_SLOT(g->dv) >= 0)                        /* .. and a modulator's: another's, one below it (the engine says so if not), or any other source's */
        return k->id_mod[DV_MOD_SLOT(g->dv)];
    if (g->dv == DV_STRIP) {
        *param = g->p->id - KP;
        return k->slot[k->pad_sel & (FD_NPAD - 1)].sid;
    }
    if (g->dv == DV_SOUND) return k->type == TY_KIT ? k->slot[m_cur_slot(k)].id : k->id_src;
    if (slot >= 0) return k->id_ins[slot];
    if (g->dv == DV_MIX) return k->id_mix;
    return 0;
}
/* the macro that holds a knob's value, or -1 */
int c_mac_held(const fd_target *g)
{
    int param;
    const uint32_t inst = g->p ? map_inst(g, &param, ML_MAC) : 0;
    const fd_map *m = inst ? (g_owner(g) >= FD_NT ? mm_map_held(m_mm(&P, g_owner(g)), inst, param) : m_map_held(&P.t[g->track], inst, param)) : 0;
    return m ? m->src : -1;
}
/* a knob's value as it is heard now, where a modulator moves it (review B5: its light shows that; docs/DEVICES-PLAN.md
 * 7.2: its pictures too): the engine's d_live_at for the sound (an instrument's newest voice, a pad's), an effect, a
 * MIDI effect, a modulator and the mix; a pad's strip with what the track's modulators add to it */
static int live_dv(int dv) { return dv == DV_SOUND || dv == DV_MIX || DV_INS_SLOT(dv) >= 0 || DV_MFX_SLOT(dv) >= 0 || DV_MOD_SLOT(dv) >= 0; }
float c_target_live(const fd_target *g)
{
    float v = c_target_get(g), a[256];
    int param;
    uint32_t inst;
    if (live_dv(g->dv))
        return d_live_at(g->track, g->dv, g->p->id);
    if (DV_SMIX_S(g->dv) >= 0)                          /* a strip's MIX, and its effects: as they play, its clip's locks over them, as a track's (239) */
        return x_smix_now(DV_SMIX_S(g->dv), g->p->id);
    if (DV_SFX_S(g->dv) >= 0)
        return x_ins_now(FD_PT_STRIP(DV_SFX_S(g->dv)), DV_SFX_I(g->dv))[g->p->id & (FD_INSP - 1)];
    if (DV_RET_BUS(g->dv) >= 0)
        return x_ins_now(FD_PT_STRIP(DV_RET_BUS(g->dv)), 0)[g->p->id & (FD_INSP - 1)];
    if (g->p->kind != K_CONT || !(inst = map_inst(g, &param, ML_MOD)) || param < 0 || param >= 256)
        return v;
    a[param] = v;
    if (!md_mod(g_owner(g), inst, a, param + 1))
        return v;
    return a[param] < 0 ? 0 : a[param] > 1 ? 1 : a[param];
}
#define MMO() m_mm(&P, c_mm_owner())                  /* (the chosen track's, or the strip's on whose page: 248) */
static int map_nsrc(int layer) { return layer == ML_MOD ? (mm_mod_n(MMO()) ? mm_mod_n(MMO()) : 1) : layer == ML_MAC ? (MMO()->nmac ? MMO()->nmac : 2) : layer == ML_EXP ? XS_N : FD_NRND; }
void map_src_name(int layer, int src, char *out, int cap)
{
    if (layer == ML_MOD) snprintf(out, (size_t)cap, "%s %d", FD_MOD_NAME[MMO()->mod[src & (FD_NMOD - 1)] % MO_N], src + 1);
    else if (layer == ML_RND) snprintf(out, (size_t)cap, "RANDOM %d", src + 1);
    else if (layer == ML_EXP) snprintf(out, (size_t)cap, "%s", FD_XS_NAME[src % XS_N]);
    else if (MMO()->macname[src % FD_NMAC][0]) snprintf(out, (size_t)cap, "%.12s", MMO()->macname[src % FD_NMAC]);
    else snprintf(out, (size_t)cap, "MACRO %d", src + 1);
}
void c_map_title(char *out, int cap)
{
    char b[24];
    const int layer = C.mapv ? C.mapv - 1 : 0;
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    snprintf(out, (size_t)cap, "FOLLOW: %s", b);
}
int c_map_amount(int enc, float *amt)
{
    const int layer = C.mapv - 1;
    const fd_map *m;
    fd_target g;
    uint32_t inst;
    int param;
    *amt = 0;
    if (!C.mapv || !c_target(enc, &g) || !(inst = map_inst(&g, &param, layer)))
        return 0;
    if (layer == ML_MOD) {                              /* a modulator's: one of up to four on the value, found by its slot */
        const int i = mm_map_find_mod(m_mm(&P, g_owner(&g)), inst, param, C.map_src[layer]);
        m = i >= 0 ? &m_mm(&P, g_owner(&g))->map[i] : 0;
    } else {
        const int i = mm_map_find(m_mm(&P, g_owner(&g)), inst, param, layer);
        m = i >= 0 ? &m_mm(&P, g_owner(&g))->map[i] : 0;
    }
    if (m && m->src == C.map_src[layer] && !(m->flags & MF_OFF))
        *amt = layer == ML_MAC ? m->b - m->a : m->a;
    return 1;
}
static const char *map_on(int t)                       /* what is being mapped on: the chosen device, or the strip's box (248) */
{
    const int o = c_mm_owner() - FD_NT;
    return o >= 0 ? (sxb_ok(o, C.sxsel[o]) ? sxb_dev(o, C.sxsel[o])->say : "Mix") : c_dev_say(t);
}
void map_enter(int layer)
{
    const int t = C.trk;
    char b[24];
    if (c_mm_owner() >= FD_NT && layer == ML_EXP) {     /* (a strip: nothing plays it, so nothing for the hand to move: 248) */
        toast("NO EXPRESSION", c_mm_owner() >= FD_NT + 2 ? "ON THE MASTER" : "ON A RETURN");     /* (the owner's words, 260) */
        say("A return or the master has no expression: nothing plays it");
        return;
    }
    if (layer == ML_MAC && c_mm_owner() < FD_NT && T()->type == TY_EMPTY) {
        toast("EMPTY TRACK", "NO MACROS");
        say("An empty track has no macros");
        return;
    }
    C.mapv = layer + 1, C.trig_view = C.pads_view = C.tset = 0;
    if (c_mm_owner() < FD_NT) {                         /* (a track: into the chosen device; a strip: on the page it is in, 248) */
        C.indev[t] = 1;
        if (C.page[t][C.dev[t]] < 0)
            C.page[t][C.dev[t]] = 0;
    }
    C.map_src[layer] = clampi(C.map_src[layer], 0, map_nsrc(layer) - 1);
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    if (layer == ML_MOD)
        say("Mapping %s. Go to a device and turn a knob: how far it moves that value. The wheel walks the devices; a press of it, the next modulator. Back ends it", b);
    else if (layer == ML_MAC)
        say("Mapping %s, on %s. Each knob sets how far its value follows the macro. The wheel walks the devices; a press of it, the next macro. Delete and a knob's touch lets a value go. Back ends it", b, map_on(t));
    else
        say("Mapping, %s. Each knob sets how far its value follows %s. Press the wheel for the next source. Delete and a knob's touch lets a value go. Back leaves", map_on(t), b);
}
void map_next(int d)
{
    const int layer = C.mapv - 1, n = map_nsrc(layer);
    char b[24];
    C.map_src[layer] = ((C.map_src[layer] + d) % n + n) % n;
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    say("%s", b);
}
void map_turn(int i, int d)
{
    const int layer = C.mapv - 1, src = C.map_src[layer];
    fd_target g;
    uint32_t inst;
    int param;
    float cur, nv;
    char b[24], num[12];
    if (!c_target(i, &g))
        return;
    if (!(inst = map_inst(&g, &param, layer))) {
        toast("NOT ONE", "TO MAP");
        say("%s", layer == ML_MOD && g.dv == DV_SEQ ? "A modulator does not reach the sequencer" : g.dv == DV_ZONE ? "A zone's numbers cannot follow a source: ZONES' own values can" : g.dv == DV_SHAPE ? "A chord's shape cannot follow a source" : g.dv == DV_CRP ? "CHORALROOT's perform numbers cannot follow a source" : layer != ML_MAC && g.trig == 0 && g.p && g.p->kind != K_CONT ? "Only a macro takes a value that moves in steps" : "Only a value that turns smoothly can follow a source");
        return;
    }
    c_map_amount(i, &cur);
    if (layer == ML_MAC && g.p && g.p->kind != K_CONT && g.p->max > g.p->min) {
        /* a macro on a value that moves in steps (docs/DEVICES-PLAN.md 9.8): its depth is a span of steps, from where the
         * value stands to a far end the knob moves one step at a time (four clicks a step), both ends in its own words */
        const int mi = mm_map_find(m_mm(&P, g_owner(&g)), inst, param, ML_MAC);
        const fd_map *m = mi >= 0 ? &m_mm(&P, g_owner(&g))->map[mi] : 0;
        const int n = (int)lroundf(g.p->max - g.p->min);
        const float from = m && m->src == src ? m->a : (dev_get(g.track, g.dv, g.p->id) - g.p->min) / (float)n;
        const int f0 = (int)lroundf(from * (float)n);
        int k, far;
        char n0[16], n1[16], un[8], s0[64], s1[64], both[40];
        C.acc[i] += d;
        k = C.acc[i] / 4;
        C.acc[i] -= k * 4;
        if (!k)
            return;
        far = clampi(f0 + (int)lroundf(cur * (float)n) + k, 0, n);
        nv = (float)(far - f0) / (float)n;
        if (nv == cur || !cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src, (int)inst, nv))
            return;
        map_src_name(layer, src, b, sizeof b);
        par_text(g.p, g.p->min + (float)f0, n0, un, s0), par_text(g.p, g.p->min + (float)far, n1, un, s1);
        snprintf(both, sizeof both, "%s>%s", n0, n1);
        pop_text(g.p->label, nv == 0 ? "OFF" : both, "", (float)far / (float)n);
        if (nv == 0) say("%s no longer follows %s", g.p->name, b);
        else say("%s follows %s from %s to %s", g.p->name, b, s0, s1);
        return;
    }
    nv = clampf(cur + (float)d * (c_shift() ? 0.005f : 0.02f), -1, 1);
    if (fabsf(nv) < 0.012f)
        nv = 0;
    if (nv == cur || !cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src, (int)inst, nv))
        return;
    map_src_name(layer, src, b, sizeof b);
    snprintf(num, sizeof num, "%+d", (int)lroundf(nv * 100.0f));
    pop_text(g.p->label, num, "%", (nv + 1) / 2);
    if (nv == 0) say("%s no longer follows %s", g.p->name, b);
    else if (layer == ML_MOD) say("%s to %s, %d percent", b, g.p->name, (int)lroundf(nv * 100.0f));
    else say("%s follows %s by %d percent", g.p->name, b, (int)lroundf(nv * 100.0f));
}
void map_drop(int i)                             /* Delete and a knob's touch: its value follows the source no longer */
{
    const int layer = C.mapv - 1, src = C.map_src[layer];
    fd_target g;
    uint32_t inst;
    int param;
    float cur;
    char b[24];
    if (!c_target(i, &g) || !(inst = map_inst(&g, &param, layer)) || !c_map_amount(i, &cur) || cur == 0)
        return;
    C.del.used = 1;
    if (!cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src + 1024 * 4, (int)inst, 0))
        return;
    map_src_name(layer, src, b, sizeof b);
    toast(g.p->label, "LET GO");
    say("%s no longer follows %s", g.p->name, b);
}
/* how many macros the kit shows. One that goes takes with it what it held, which Undo does not bring back: so fewer
 * are refused while any of those to go holds a value, and the person is told to take the mappings off first */
void mac_count(int n)
{
    fd_track *t = T();
    int i;
    n = clampi(n & ~1, 2, FD_NMAC);
    if (n == t->nmac) {
        say("%d macros, the %s", n, n == 2 ? "fewest" : "most");
        return;
    }
    for (i = 0; i < t->nmap && n < t->nmac; i++)
        if (t->map[i].layer == ML_MAC && t->map[i].src >= n) {
            toast("MACRO HOLDS", "A VALUE");
            say("Macro %d holds a value. Take its mappings off first", t->map[i].src + 1);
            return;
        }
    if (!cmd(FC_MACRO, C.trk, -1, 0, 1, n, 0))
        return;
    if (C.map_src[ML_MAC] >= n)
        C.map_src[ML_MAC] = 0;
    C.page[C.trk][DV_MACS] = clampi(C.page[C.trk][DV_MACS], 0, (n - 1) / 8);
    say("Count: %d macros", n);
}
void mac_enter(void)
{
    if (T()->type == TY_EMPTY) {
        toast("EMPTY TRACK", "NO MACROS");
        say("An empty track has no macros");
        return;
    }
    C.dev[C.trk] = DV_MACS, C.indev[C.trk] = 0, C.page[C.trk][DV_MACS] = 0;     /* their place on the belt */
    C.mapv = 0, C.belt_until = 0, C.trig_view = C.pads_view = C.tset = 0;
    say_view();
}

/* ------------------------------------------------------------------ the host's own settings (docs/M0-AUDIT.md 99) */
const uint8_t FD_PROJ_RGB[16][3] = { { 40, 40, 40 }, { 255, 0, 0 }, { 255, 70, 0 }, { 255, 140, 0 }, { 255, 220, 0 }, { 140, 255, 0 }, { 0, 255, 0 }, { 0, 255, 120 },
                                     { 0, 255, 255 }, { 0, 140, 255 }, { 0, 0, 255 }, { 90, 0, 255 }, { 170, 0, 255 }, { 255, 0, 200 }, { 255, 60, 110 }, { 255, 255, 255 } };
const char *const FD_PROJ_COL[16] = { "NONE", "RED", "ORANGE", "AMBER", "YELLOW", "LIME", "GREEN", "MINT", "CYAN", "SKY", "BLUE", "INDIGO", "PURPLE", "PINK", "ROSE", "WHITE" };
const char *const GRAB_NAME[4] = { "1 BAR", "2 BARS", "4 BARS", "8 BARS" }, *const METRO_NAME[3] = { "QUIET", "NORMAL", "LOUD" };
int setup_do(int row) { return row >= ST_PAGE; }  /* a row a press does something on, not a choice: the page, SAVE REPORT, the version, EXIT */
const char *const COUNT_NAME[3] = { "OFF", "1", "2" };
void fd_page_addr(const char *s) { snprintf(C.page_addr, sizeof C.page_addr, "%s", s ? s : ""); }
int c_more_pack(void) { return (C.set_grab & 3) | (C.set_recq & 1) << 2 | (C.set_metro & 3) << 3 | (C.set_count & 3) << 5 | (C.set_clock & 1) << 7 | 1 << 8 | (C.set_fm1 & 1) << 9 | (C.set_wheel & 1) << 10 | (C.set_song & 1) << 11 | (C.set_own & 1) << 12; }
void c_more_set(int v)
{
    if (v < 0 || !(v >> 8 & 1))
        v = 2 | 1 << 3 | 1 << 8;                        /* four bars, notes as played, the metronome as it was */
    C.set_grab = v & 3, C.set_recq = v >> 2 & 1, C.set_metro = (v >> 3 & 3) % 3, C.set_count = (v >> 5 & 3) % 3, C.set_clock = v >> 7 & 1, C.set_fm1 = v >> 9 & 1, C.set_wheel = v >> 10 & 1, C.set_song = v >> 11 & 1, C.set_own = v >> 12 & 1;
    q_rec_quant(C.set_recq), d_click_level(C.set_metro), q_count_in(C.set_count), q_clock_out(C.set_clock), fd_host_fm1 = C.set_fm1;
}
int setup_read(int row) { return row == ST_BATTERY || row == ST_ABOUT || row == ST_BETA || (row == ST_SOUND && !fd_sound_held()); }     /* only a reading (SOUND while nothing keeps the Move quiet: a press then lets nothing go) */
int setup_n(int row) { return row == ST_SPEECH || row == ST_METRO || row == ST_COUNT ? 3 : row == ST_SOUND || row == ST_RECQ || row == ST_CLOCK || row == ST_FM1 || row == ST_WHEEL ? 2 : row == ST_GRAB ? 4 : 0; }
int setup_get(int row) { return row == ST_SPEECH ? P.speech % 3 : row == ST_SOUND ? fd_sound_held() != 0 : row == ST_METRO ? C.set_metro : row == ST_RECQ ? C.set_recq : row == ST_GRAB ? C.set_grab : row == ST_COUNT ? C.set_count : row == ST_CLOCK ? C.set_clock : row == ST_FM1 ? C.set_fm1 : row == ST_WHEEL ? C.set_wheel : 0; }
static void setup_say2(int row, int changed);
void setup_say(int row) { setup_say2(row, 0); }
/* changed: the value was just turned. Only the Speech setting's own change is said with speech off (core/say.c '!'):
 * landing on its row is not, or opening Shift + step 2 spoke with speech off (the owner, 7 December 2026) */
static void setup_say2(int row, int changed)
{
    if (row == ST_SPEECH) say(changed ? "!Speech %s" : "Speech %s", P.speech == SP_OFF ? "off" : P.speech == SP_ON ? "on" : "jog wheel");
    else if (row == ST_BATTERY) {                       /* (713) */
        const int b = fd_battery();
        if (b < 0) say("Battery: not known yet. The Move says it when it changes");
        else say("Battery: %d percent%s", b, fd_power() == 2 ? ", charging" : fd_power() ? ", plugged in" : "");
    } else if (row == ST_METRO) say("Metronome level: %s", C.set_metro == 0 ? "quiet" : C.set_metro == 2 ? "loud" : "normal");
    else if (row == ST_RECQ) say(C.set_recq ? "Record quantize: on. Notes recorded go on their steps exactly" : "Record quantize: off. Notes recorded stay where they were played");
    else if (row == ST_GRAB) say("Grab takes the last %s", C.set_grab == 0 ? "bar" : C.set_grab == 1 ? "2 bars" : C.set_grab == 2 ? "4 bars" : "8 bars");
    else if (row == ST_COUNT) say(C.set_count ? "Count in: %d bar%s. With Record on, Play is counted in" : "Count in: off", C.set_count, C.set_count == 1 ? "" : "s");
    else if (row == ST_CLOCK) say(C.set_clock ? "Clock out: on. The clock is sent as MIDI" : "Clock out: off");
    else if (row == ST_WHEEL) say(C.set_wheel ? "Wheel: all devices. Inside a device, the wheel goes on to the next device's pages" : "Wheel: one device");
    else if (row == ST_FM1) say(C.set_fm1 ? "FM-1: on. Fever Dream looks for an FM-1 on Wi-Fi to play it from" : "FM-1: off");
    else if (row == ST_PAGE) say(C.page_addr[0] ? "Page: the page in a browser is at %s, while the Move is on Wi-Fi" : "Page: this one serves no page", C.page_addr);
    else if (row == ST_REPORT) say("Save report: one file of this project and the log, to attach to a report of a fault. Press to save it");
    else if (row == ST_ABOUT) {                         /* the version, and the commit a letter at a time, as it is read out to someone */
        char sp[40] = "";
        const char *c = fd_commit();
        int i, k = 0;
        for (i = 0; c[i] && k < (int)sizeof sp - 3; i++)
            sp[k++] = c[i] == '+' ? '-' : c[i], sp[k++] = ' ';
        sp[k ? k - 1 : 0] = 0;
        say(strcmp(c, "unknown") ? "Version %s, built from commit %s%s" : "Version %s%s%s", fd_version(), strcmp(c, "unknown") ? sp : "", strchr(c, '+') ? ", with changes not committed" : "");
    } else if (row == ST_SOUND) {                       /* what keeps the Move's own sound quiet, if anything; a press lets it go */
        const int h = fd_sound_held();
        if (h == 1) say("Sound out: the test mode keeps it at %d percent. Press to turn the test mode off", fd_host_test_vol ? fd_host_test_vol() : 0);
        else say(h == 2 ? "Sound out: browser" : "Sound out: Move");
    } else if (row == ST_BETA) {                        /* which beta: "4", or "4+" for changes made after beta 4 */
        const char *b = fd_beta();
        if (!b[0]) say("Beta: none. This build is from before the first beta");
        else say("Beta %.*s%s", (int)strcspn(b, "+"), b, strchr(b, '+') ? ", with changes made after it" : "");
    } else say("EXIT TO MOVE");
}
void setup_put(int row, int v)
{
    if (!setup_n(row) || v == setup_get(row))
        return;
    if (row == ST_SOUND) {                              /* to the Move: at once, and until LISTEN is clicked in a page. To a browser: only that click does it (docs/M0-AUDIT.md 213) */
        if (!v) {
            if (fd_sound_held() == 2)                   /* the page stops playing too: one click on LISTEN brings it back (docs/M0-AUDIT.md 215) */
                fd_listen_drop();
            fd_sound_free();
        }
        setup_say(ST_SOUND);
        return;
    }
    if (row == ST_SPEECH) cmd(FC_SPEECH, -1, -1, v, 0, 0, 0);
    else if (row == ST_METRO) C.set_metro = v, cmd(FC_HOST_SET, -1, -1, 1, v, 0, 0);
    else if (row == ST_RECQ) C.set_recq = v, cmd(FC_HOST_SET, -1, -1, 0, v, 0, 0);
    else if (row == ST_COUNT) C.set_count = v, cmd(FC_HOST_SET, -1, -1, 2, v, 0, 0);
    else if (row == ST_CLOCK) C.set_clock = v, cmd(FC_HOST_SET, -1, -1, 3, v, 0, 0);
    else if (row == ST_FM1) C.set_fm1 = v, cmd(FC_HOST_SET, -1, -1, 4, v, 0, 0);
    else if (row == ST_WHEEL) C.set_wheel = v, cmd(FC_HOST_SET, -1, -1, 5, v, 0, 0);
    else C.set_grab = v;
    setup_say2(row, 1);
}
/* RECORD (Shift + Record, docs/BETA19-SPEC.md 6): built as the settings list is. KNOBS INTO is the project's REC_LANES; REC QUANT and COUNT IN are
 * the settings' own rows, the same values, not copies */
int recm_row(int row) { return row == RM_QUANT ? ST_RECQ : row == RM_COUNT ? ST_COUNT : -1; }
int c_on_session(void)
{
    int h, n = 0;
    for (h = 0; h < FD_NT + 3; h++)
        n += !(P.afol >> h & 1);
    return n;
}
int recm_get(int row) { return row == RM_SONG ? C.set_song : row == RM_TRACKS ? !c_on_session() : recm_row(row) >= 0 ? setup_get(recm_row(row)) : P.rlanes != 0; }
int recm_n(int row) { return recm_row(row) >= 0 ? setup_n(recm_row(row)) : 2; }
void recm_say(int row)
{
    if (row == RM_TRACKS) {
        const int n = c_on_session();
        if (!n) say("Every track plays the arrangement");
        else say("%d track%s %s session. Press to take %s back to the arrangement", n, n == 1 ? "" : "s", n == 1 ? "plays its" : "play their", n == 1 ? "it" : "them");
    } else if (row == RM_SONG)
        say(C.set_song ? "Song: write what the session plays" : "Song: off. Record in Session Mode writes nothing onto the timeline");
    else if (recm_row(row) >= 0)
        setup_say(recm_row(row));
    else
        say(P.rlanes ? "Knob moves recorded into the arrangement's lanes" : "Knob moves recorded into the clips");
}
void recm_put(int row, int v)
{
    if (row == RM_TRACKS) {                             /* back to the arrangement, all of them, as the page's button (599); there is no other way to turn it: a clip launched takes its track off */
        if (c_on_session() && cmd(FC_ARR_BACK, -1, -1, 0, 0, 0, 0))
            toast("TRACKS", "ARRANGE");
        recm_say(row);
        return;
    }
    if (v == recm_get(row))
        return;
    if (row == RM_SONG) {                               /* (624) */
        C.set_song = v != 0;
        recm_say(row);
        return;
    }
    if (recm_row(row) >= 0) {
        setup_put(recm_row(row), v);
        return;
    }
    if (cmd(FC_REC_LANES, -1, -1, v != 0, 0, 0, 0))
        recm_say(row);
}
void c_report_done(int ok, const char *name)
{
    if (ok) {
        toast("REPORT SAVED", "IN REPORTS");
        say("Report saved, as %s, in the reports folder beside the projects. The page opened from the Move hands it over: the Feverdream menu, the Move's newest report", name);
    } else {
        toast("SAVE REPORT", "NOT SAVED");
        say("The report could not be saved");
    }
}
/* The track's own list (a press of the wheel on its settings, docs/M0-AUDIT.md 99): what can be done with the track whole */
const char *const TR_ROW[TR_N] = { "NAME", "COPY TO", "CLEAR", "REMOVE", "ADD", "PRESETS", "LOAD RACK", "SAVE RACK", "SAVE FX RACK", "COLOUR" };
/* how many audio effects track or strip t has: an effects rack is saved only of one that has some (281) */
int fx_count(int t)
{
    int i, n = 0;
    if (t >= FD_NT)
        return m_sx_n(&P, (t - FD_NT) % 3);
    for (i = 0; i < FD_NINS; i++)
        n += P.t[t].ins[i] != IN_NONE;
    return n;
}
int trkto_at(int row) { return row < C.trk ? row : row + 1; }        /* the list of the other tracks: the track a row is */
/* The places of a track's sound or notes, a row each, each on or off (docs/M0-AUDIT.md 137): the knob on ROUTES picks
 * one place; this list, a wheel press there, adds and takes away one at a time */
int rt_on(int row)
{
    const fd_track *k = T();
    const int u = C.rt_row[row % (FD_NT + 1)];
    if (C.rt_notes)
        return u && (k->evs >> (u - 1) & 1);
    return u ? (k->outs >> (u - 1) & 1) : !k->nomst || !(k->outs & ~(1u << C.trk));
}
