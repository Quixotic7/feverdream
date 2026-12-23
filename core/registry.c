#define _GNU_SOURCE
/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Devices as instances (core.h, docs/M0-AUDIT.md 5.4). The kinds of device there are live in devices.c's table; this
 * is the other half: which devices a project holds. A track still keeps its devices' values where it always has
 * (fd_track's own fields); an instance is a view of one of them, made on asking: its id, its kind, where on the
 * track it sits, and where its values are. Everything that must not care where a device sits goes through here:
 * the project file, a lock finding its device, a command naming a device by its id.
 *
 * Also here: the catalog, which is the registry as text for a client. With it and its own copy of the project a
 * client can name, draw and word every device's values without asking the engine. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "tone.h"
#include "verb.h"

/* the mix's five values are five numbers side by side in a track: one row, read by parameter id */
_Static_assert(offsetof(fd_track, pan) == offsetof(fd_track, level) + sizeof(float), "the mix's values are not side by side");
_Static_assert(offsetof(fd_track, send) == offsetof(fd_track, level) + 2 * sizeof(float), "the mix's values are not side by side");
_Static_assert(MX_NP == 4, "the mix is level, pan and two sends");

_Static_assert(FD_NPINST >= 2 + 1 + 3 * FD_NINS + 3 * FD_NMOD, "the project's list has room for every device r_list puts in it");
_Static_assert(FD_NPINST <= FD_NINST, "a list of FD_NINST holds the project's devices");
static int put(fd_inst *o, int n, int max, uint32_t id, const fd_devtype *ty, int role, int at, int on, float *p, int np)
{
    if (n >= max || !ty)
        return n;
    o[n].id = id, o[n].ty = ty, o[n].role = (uint8_t)role, o[n].at = (uint8_t)at, o[n].on = (uint8_t)(on != 0), o[n].p = p, o[n].np = np, o[n].blob = 0;
    return n + 1;
}

/* what a kit's place holds: a drum synth, a sampler, or an instrument from outside (core.h, SRC_EXT), and its values */
static const fd_devtype *pad_type(const fd_slot *s) { return s->src == SRC_DRUM ? r_type(DT_DRUM) : s->src == SRC_EXT ? (r_padable(s->eng) ? r_type_engine(s->eng) : 0) : r_type(DT_PADSMP); }
static float *pad_vals(fd_slot *s) { return s->src == SRC_DRUM ? s->d : s->src == SRC_EXT ? s->x : s->p; }
static int pad_np(const fd_slot *s) { return s->src == SRC_DRUM ? DR_NP : s->src == SRC_EXT ? FD_NSYNV : SM_NP; }
int r_list(fd_project *p, int t, fd_inst *o, int max)
{
    fd_track *k;
    int n = 0, i;
    if (t < 0) {                                        /* the project's: what return A holds, what return B holds, the master; their values one row */
        for (i = 0; i < 2; i++)
            if (p->rnone >> i & 1)                      /* (its first place empty: nothing there, docs/M0-AUDIT.md 227) */
                continue;
            else if (p->ret_ins[i]) {                        /* a chain's kind of effect on the return: that kind of device, with its own row of values */
                n = put(o, n, max, p->id_fx[i], r_type_ins(p->ret_ins[i]), RL_FX, i, !(p->xoff >> (i * 4) & 1), p->retp[i], FD_INSP);
                if (n && o[n - 1].id == p->id_fx[i])
                    o[n - 1].blob = p->xblob[i][0];     /* (its data beside its values: EQ 8's bands, 232) */
            }
            else
                n = put(o, n, max, p->id_fx[i], r_type(DT_DELAY + p->ret[i] % 3), RL_FX, i, !(p->xoff >> (i * 4) & 1), p->fx, FX_NP);
        n = put(o, n, max, p->id_fx[3], r_type(DT_MASTER), RL_FX, 3, 1, p->fx, FX_NP);
        for (i = 0; i < 3 * FD_NINS; i++)               /* the strips' further places: a return's second to fourth, the master's four (docs/M0-AUDIT.md 227) */
            if (p->xk[i / FD_NINS][i % FD_NINS]) {
                n = put(o, n, max, p->xid[i / FD_NINS][i % FD_NINS], r_type_ins(p->xk[i / FD_NINS][i % FD_NINS]), RL_SFX, i, !(p->xoff >> i & 1), p->xp[i / FD_NINS][i % FD_NINS], FD_INSP);
                if (n && o[n - 1].id == p->xid[i / FD_NINS][i % FD_NINS])
                    o[n - 1].blob = p->xblob[i / FD_NINS][i % FD_NINS];
            }
        for (i = 0; i < 3 * FD_NMOD; i++)               /* the strips' modulators, at 8 s + slot (part 37; 248) */
            if (p->sxm[i / FD_NMOD].mod[i % FD_NMOD] != MO_NONE)
                n = put(o, n, max, p->sxm[i / FD_NMOD].id_mod[i % FD_NMOD], r_type_mod(p->sxm[i / FD_NMOD].mod[i % FD_NMOD]), RL_SMOD, i, !(p->sxm[i / FD_NMOD].modoff >> (i % FD_NMOD) & 1),
                        p->sxm[i / FD_NMOD].modp[i % FD_NMOD], FD_INSP);
        return n;
    }
    if (t >= FD_NT + 3)
        return 0;
    if (t >= FD_NT) {                                   /* a strip's own (part 37; docs/M0-AUDIT.md 248): its places, its MIX, its modulators, as a track's effects, mix and modulators */
        static fd_devtype smix[2];
        const int s = t - FD_NT;
        const fd_mm *mm = &p->sxm[s];
        for (i = 0; i < m_sx_n(p, s); i++) {
            const int first = s < 2 && i == 0;
            const uint32_t id = first ? p->id_fx[s] : p->xid[s][i];
            n = put(o, n, max, id, r_type_ins(m_sx_kind(p, s, i)), first ? RL_FX : RL_SFX, first ? s : s * 4 + i, !(p->xoff >> (s * 4 + i) & 1), first ? p->retp[s] : p->xp[s][i], FD_INSP);
            if (n && o[n - 1].id == id)                 /* (only where this one was put: a list too short keeps the one before as it was, BETA-18-REVIEW C4) */
                o[n - 1].blob = p->xblob[s][i];
        }
        if (!smix[s == 2].dev)
            smix[s == 2] = *r_type(DT_MIX), smix[s == 2].dev = dev_of(0, DV_SMIX0 + s);
        n = put(o, n, max, SX_MIX_INST(s), &smix[s == 2], RL_SMIX, s, 1, 0, s < 2 ? 4 : 3);
        for (i = 0; i < FD_NMOD; i++)
            if (mm->mod[i] != MO_NONE)
                n = put(o, n, max, mm->id_mod[i], r_type_mod(mm->mod[i]), RL_SMOD, s * 8 + i, !(mm->modoff >> i & 1), (float *)mm->modp[i], FD_INSP);
        return n;
    }
    k = &p->t[t];
    n = put(o, n, max, k->id_seq, r_type_seq(k->seq), RL_SEQ, 0, !(k->off & OFF_SEQ), k->seq == SQ_TUMBLE ? k->seqp : 0, k->seq == SQ_TUMBLE ? TB_NP : 0);
    for (i = 0; i < FD_NMFX; i++)                       /* its MIDI effects, which a note passes before the instrument (docs/DEVICES-PLAN.md 1.1) */
        if (k->mfx[i] != MZ_NONE) {
            const int was = n;
            n = put(o, n, max, k->id_mfx[i], r_type_mfx(k->mfx[i]), RL_MFX, i, !(k->moff >> i & 1), k->mfxp[i], FD_INSP);
            if (n > was && o[was].ty->blob)
                o[was].blob = k->mblob[i];              /* and its numbers beside them (1.1.2) */
        }
    if (k->type == TY_SYNTH) {
        const int was = n;
        n = put(o, n, max, k->id_src, r_type_engine(k->engine), RL_SRC, 0, !(k->off & OFF_SOUND), k->synth, FD_NSYNV);
        if (n > was && o[was].ty->blob)
            o[was].blob = k->sblob;                     /* (an instrument's numbers beside its values: STRUM's edited shapes) */
    }
    else if (k->type == TY_AUDIO)
        n = put(o, n, max, k->id_src, r_type(DT_LOOP), RL_SRC, 0, !(k->off & OFF_SOUND), k->synth, LP_NP);
    else if (k->type == TY_SAMPLER)
        n = put(o, n, max, k->id_src, r_type(DT_SAMPLER), RL_SRC, 0, !(k->off & OFF_SOUND), k->slot[0].p, SM_NP);
    else if (k->type == TY_EMPTY)
        ;                                               /* no instrument yet: nothing between its sequencer and its effects */
    else {
        n = put(o, n, max, k->id_src, r_type(DT_KIT), RL_SRC, 0, !(k->off & OFF_SOUND), 0, 0);
        for (i = 0; i < FD_NPAD; i++) {
            if (!m_pad_listed(k, i))
                continue;
            n = put(o, n, max, k->slot[i].id, pad_type(&k->slot[i]), RL_PAD, i, 1, pad_vals(&k->slot[i]), pad_np(&k->slot[i]));
            n = put(o, n, max, k->slot[i].sid, r_type(DT_PADSTRIP), RL_STRIP, i, 1, k->slot[i].strip, PS_NP);      /* the pad's routing: its own, whatever it holds */
        }
        for (i = 0; i < FD_NPAD; i++) {                 /* the pads' further layers, pad by pad in their order: each a device as a pad's is (docs/M0-AUDIT.md 82) */
            int j;
            for (j = 1; j < m_lay_n(k, i); j++) {
                const int s = m_lay_slot(k, i, j);
                n = put(o, n, max, k->slot[s].id, pad_type(&k->slot[s]), RL_LAY, s, 1, pad_vals(&k->slot[s]), pad_np(&k->slot[s]));
            }
        }
    }
    for (i = 0; i < FD_NINS; i++)
        if (k->ins[i] != IN_NONE) {
            const int was = n;
            n = put(o, n, max, k->id_ins[i], r_type_ins(k->ins[i]), RL_INS, i, !(k->off & (OFF_INS << i)), k->insp[i], FD_INSP);
            if (n > was && o[was].ty->blob)
                o[was].blob = k->iblob[i];              /* (an effect's numbers beside its values: EQ 8's bands) */
        }
    n = put(o, n, max, k->id_mix, r_type(DT_MIX), RL_MIX, 0, 1, &k->level, MX_NP);
    for (i = 0; i < FD_NMOD; i++)                       /* its modulators, last (docs/DEVICES-PLAN.md 1.2) */
        if (k->mod[i] != MO_NONE)
            n = put(o, n, max, k->id_mod[i], r_type_mod(k->mod[i]), RL_MOD, i, !(k->modoff >> i & 1), k->modp[i], FD_INSP);
    return n;
}

/* A lock carried to another lane owner (the owner's rule, docs/M0-AUDIT.md 261): a step pasted, or a clip copied, onto
 * another track, return or the master keeps each lock whose device the target has in the same kind. The source's nth
 * device of a type, counted along its chain, gives the target's nth of that type, the same value. A lock on the MIX goes
 * to the target's MIX for a value both have: level, pan, mute, the sends, DRIVE, GLUE, by what each is. from and to:
 * a track, or FD_NT + s a strip. 1: carried, its device and value in *oi, *op; 0: dropped, the target has none */
enum { MS_LEVEL, MS_PAN, MS_SA, MS_SB, MS_MUTE, MS_DRIVE, MS_GLUE, MS_BEND, MS_N };
static int mix_sem(int lo, int param)                  /* a MIX value by what it is */
{
    static const int8_t TR[5] = { MS_LEVEL, MS_PAN, MS_SA, MS_SB, -1 }, RET[4] = { MS_LEVEL, MS_PAN, -1, -1 }, MST[3] = { MS_LEVEL, MS_DRIVE, MS_GLUE };     /* (a mute is not carried: no lock, 265) */
    if (lo < FD_NT) return param == MX_BEND ? MS_BEND : param >= 0 && param <= MX_LMUTE ? TR[param] : -1;     /* (the lane BEND is a track's, and only a track's: 796) */
    if (lo < FD_NT + 2) return param >= 0 && param < 4 ? RET[param] : -1;
    return param >= 0 && param < 3 ? MST[param] : -1;
}
static int mix_param(int lo, int sem)                  /* .. and back: that value's number on lo's MIX, -1: it has none */
{
    int i;
    if (sem == MS_BEND)
        return lo < FD_NT ? MX_BEND : -1;
    for (i = 0; i <= MX_LMUTE; i++)
        if (sem >= 0 && mix_sem(lo, i) == sem)
            return i;
    return -1;
}
int r_lock_carry(fd_project *p, int from, int to, uint32_t inst, int param, uint32_t *oi, int *op)
{
    fd_inst a[FD_NINST], b[FD_NINST];
    int na, nb, i, k = 0, at = -1;
    *oi = inst, *op = param;
    if (from == to || r_find(p, to, inst, 0) || (r_find(p, -1, inst, 0) && !(from >= FD_NT && from < FD_NT + 3 && r_find(p, from, inst, 0))))
        return 1;                                       /* (the target's own device, or one of the project's: as it is. A return's first effect is kept among the
                                                           project's devices, and is the return's own: carried by its kind as the others are, 274) */
    if (from < 0 || from >= FD_NT + 3 || to < 0 || to >= FD_NT + 3)
        return 0;
    na = r_list(p, from, a, FD_NINST);
    for (i = 0; i < na && a[i].id != inst; i++)
        ;
    if (i == na)
        return 0;                                       /* (its device has gone since) */
    if (a[i].role == RL_MIX || a[i].role == RL_SMIX) {
        const int tp = mix_param(to, mix_sem(from, param));
        if (tp < 0)
            return 0;
        *oi = to < FD_NT ? p->t[to].id_mix : SX_MIX_INST(to - FD_NT), *op = tp;
        return 1;
    }
    for (at = 0; at < i; at++)                          /* which of its type along the source's chain */
        k += a[at].ty == a[i].ty && a[at].role != RL_MIX && a[at].role != RL_SMIX;
    nb = r_list(p, to, b, FD_NINST);
    for (at = 0; at < nb; at++)
        if (b[at].ty == a[i].ty && b[at].role != RL_MIX && b[at].role != RL_SMIX && !k--) {
            *oi = b[at].id;
            return 1;
        }
    return 0;
}

/* A held clip's lock, by its device as it was when held (BETA-18-REVIEW-6 Q11 a, docs/M0-AUDIT.md 389): what r_lock_carry would go by, taken then */
void r_lock_kind(fd_project *p, int from, uint32_t inst, int param, fd_lkind *k)
{
    fd_inst a[FD_NINST];
    int na, i, at;
    k->ty = 0, k->how = 3, k->nth = 0, k->sem = -1;
    if (r_find(p, -1, inst, 0) && !(from >= FD_NT && from < FD_NT + 3 && r_find(p, from, inst, 0))) {
        k->how = 0;                                     /* (the project's own device: as r_lock_carry keeps it) */
        return;
    }
    if (from < 0 || from >= FD_NT + 3)
        return;
    na = r_list(p, from, a, FD_NINST);
    for (i = 0; i < na && a[i].id != inst; i++)
        ;
    if (i == na)
        return;
    if (a[i].role == RL_MIX || a[i].role == RL_SMIX) {
        k->how = 1, k->sem = (int8_t)mix_sem(from, param);
        return;
    }
    for (at = 0; at < i; at++)
        k->nth += a[at].ty == a[i].ty && a[at].role != RL_MIX && a[at].role != RL_SMIX;
    k->how = 2, k->ty = a[i].ty;
}
/* .. and placed on track or strip `to` as it is now: its own device still there, as it is; else the same kind's nth, the MIX's same value; 0: it does
 * not fit (a lock naming a device `to` does not hold is never pasted) */
int r_lock_place(fd_project *p, int from, int to, const fd_lkind *k, uint32_t inst, int param, uint32_t *oi, int *op)
{
    fd_inst b[FD_NINST];
    int nb, at, n = k->nth;
    *oi = inst, *op = param;
    if (to < 0 || to >= FD_NT + 3)
        return 0;
    if (r_find(p, to, inst, 0))
        return 1;
    if (k->how == 0)
        return r_find(p, -1, inst, 0);
    if (to == from)                                     /* onto the track it was held from: its own device gone, it is not pasted, never moved to another (397) */
        return 0;
    if (k->how == 1) {
        const int tp = mix_param(to, k->sem);
        if (tp < 0)
            return 0;
        *oi = to < FD_NT ? p->t[to].id_mix : SX_MIX_INST(to - FD_NT), *op = tp;
        return 1;
    }
    if (k->how != 2)
        return 0;
    nb = r_list(p, to, b, FD_NINST);
    for (at = 0; at < nb; at++)
        if (b[at].ty == k->ty && b[at].role != RL_MIX && b[at].role != RL_SMIX && !n--) {
            *oi = b[at].id;
            return 1;
        }
    return 0;
}

int r_find(fd_project *p, int t, uint32_t id, fd_inst *out)
{
    fd_inst list[FD_NINST];
    const int n = id ? r_list(p, t, list, FD_NINST) : 0;
    int i;
    for (i = 0; i < n; i++)
        if (list[i].id == id) {
            if (out)
                *out = list[i];
            return 1;
        }
    return 0;
}

int r_dv(const fd_inst *in)
{
    switch (in->role) {
    case RL_SEQ: return DV_SEQ;
    case RL_SRC: case RL_PAD: case RL_LAY: return DV_SOUND;
    case RL_INS: return DV_OF_SLOT(in->at);
    case RL_MIX: return DV_MIX;
    case RL_STRIP: return -1;
    case RL_MFX: return DV_MFX1 + in->at;                           /* no place among the DV_*: it is reached by its id alone */
    case RL_MOD: return DV_MOD1 + in->at;
    case RL_SFX: return DV_SFX(in->at / 4, in->at % 4);
    case RL_SMIX: return DV_SMIX0 + in->at;
    case RL_SMOD: return DV_SMOD0 + in->at;
    default: return in->ty->category == CAT_FX ? DV_RETA + (in->at & 1) : DV_DELAY + in->ty->kind;        /* a return or the master, by what it is; a chain's kind of effect on a return, by which return */
    }
}

/* ------------------------------------------------------------------ the catalog */
static void names(FILE *f, const char *key, const char *const *list, int n)
{
    int i;
    fprintf(f, ",\n\"%s\":[", key);
    for (i = 0; i < n; i++)
        fprintf(f, "%s\"%s\"", i ? "," : "", list[i]);
    fprintf(f, "]");
}

char *r_catalog(size_t *n)
{
    static const char *const CATS[CAT_N] = { "sequencer", "instrument", "pad", "effect", "return", "mix", "strip", "midi", "modulator" };
    char *b = 0;
    FILE *f = open_memstream(&b, n);
    int i, j, k, nt = 0;
    if (!f)
        return 0;
    fprintf(f, "{\"catalog\":1,\"types\":[");
    for (i = 0; i < r_type_n(); i++) {
        const fd_devtype *y = r_type_at(i);
        const fd_dev *d = y->dev;
        if (y->category == CAT_FX && y->kind < IN_N && r_retired(y->kind))
            continue;                                   /* retired after the review of the effects: an old project opens it as what replaced it (core/store.c) */
        fprintf(f, "%s\n{\"type\":%d,\"ver\":%d,\"cat\":\"%s\",\"name\":\"%s\",\"say\":\"%s\",\"panel\":\"%s\",\"lock\":%d,\"cost\":%d,\"voices\":%d,\"kind\":%d,",
                nt++ ? "," : "", y->type, y->version, CATS[y->category % CAT_N], d->name, d->say, y->panel, y->lock, y->cost, y->voices, y->kind);
        if (r_uid(y))                                   /* it came from outside the engine: what it is called, its own version, and whether it may be a kit pad's sound */
            fprintf(f, "\"uid\":\"%s\",\"dver\":%u,\"pad\":%d,", r_uid(y), (unsigned)r_ver(y), y->category == CAT_INSTRUMENT && r_padable(y->kind));
        fprintf(f, "\"ports\":[%d,%d,%d,%d],\"params\":[", y->ev_in, y->ev_out, y->audio_in, y->audio_out);
        for (j = 0; j < d->npar; j++) {
            const fd_param *q = &d->par[j];
            fprintf(f, "%s\n {\"id\":%d,\"name\":\"%s\",\"label\":\"%s\",\"kind\":%d,\"min\":%g,\"max\":%g,\"def\":%g,\"curve\":%d,\"unit\":%d,\"pic\":%d,\"lock\":%d",
                    j ? "," : "", q->id, q->name, q->label, q->kind, (double)q->min, (double)q->max, (double)q->def, q->curve, q->unit, q->picto,
                    (q->flags & PF_LOCK) && y->lock ? 1 : 0);
            if (q->kind == K_INT && q->choices) {       /* a whole number with words for some of what it counts: by the number */
                int first = 1;
                fprintf(f, ",\"texts\":{");
                for (k = (int)q->min; k <= (int)q->max; k++)
                    if (q->choices[k - (int)q->min])
                        fprintf(f, "%s\"%d\":\"%s\"", first ? "" : ",", k, q->choices[k - (int)q->min]), first = 0;
                fprintf(f, "}");
            }
            if (q->kind == K_CONT && (q->flags & PF_TOP) && q->choices)     /* a word for its top (ENVELOPE's HOLD: HELD) */
                fprintf(f, ",\"top\":\"%s\"", q->choices[0]);
            if (q->kind == K_CONT && (q->flags & PF_BOT) && q->choices)     /* .. for its bottom (JUNE's PORTA: OFF) */
                fprintf(f, ",\"bot\":\"%s\"", q->choices[0]);
            if (q->kind == K_CHOICE && q->choices) {
                fprintf(f, ",\"choices\":[");
                for (k = 0; k <= (int)q->max; k++)
                    fprintf(f, "%s\"%s\"", k ? "," : "", q->choices[k]);
                fprintf(f, "]");
            }
            fprintf(f, "}");
        }
        fprintf(f, "],\"pages\":[");
        for (j = 0; j < d->npage && d->npar; j++) {     /* a page lists only values the device has */
            int first = 1;
            fprintf(f, "%s{\"name\":\"%s\",\"ids\":[", j ? "," : "", d->page[j].name);
            for (k = 0; k < d->page[j].n; k++)
                if (dev_param(d, d->page[j].ids[k]))
                    fprintf(f, "%s%d", first ? "" : ",", d->page[j].ids[k]), first = 0;
            fprintf(f, "]}");
        }
        fprintf(f, "]}");
    }
    fprintf(f, "]");
    for (i = 0; i < r_engines(); i++) {                 /* each instrument's presets, by its engine's number (a number that is no instrument's has none) */
        fprintf(f, "%s[", i ? "," : ",\n\"presets\":[");
        for (j = 0; j < (i >= EN_N && !r_inclass(i) ? 0 : m_preset_n(i)); j++)
            fprintf(f, "%s\"%s\"", j ? "," : "", m_preset_name(i, j));
        fprintf(f, "]");
    }
    fprintf(f, "],\n\"fxpresets\":[");                  /* the effects' factory presets (ECHO's CAT DELAY): each one's kind, name and values by id */
    for (i = 1, k = 0; i < IN_N; i++)
        for (j = 0; j < dev_fx_preset_n(i); j++) {
            float v[FD_INSP];
            const fd_dev *d = dev_insert(i);
            int m;
            dev_fx_preset(i, j, v, FD_INSP);
            fprintf(f, "%s\n{\"kind\":%d,\"name\":\"%s\",\"p\":{", k++ ? "," : "", i, dev_fx_preset_name(i, j));
            for (m = 0; m < d->npar; m++)
                fprintf(f, "%s\"%d\":%g", m ? "," : "", d->par[m].id, (double)v[d->par[m].id]);
            fprintf(f, "}}");
        }
    fprintf(f, "],\n\"rooms\":[");                      /* REVERB's rooms, for its picture: each one's first reflections, ms at half SIZE and how loud (780) */
    for (i = 0; i < VB_ROOMS; i++)
        for (j = 0; j < VB_NE; j++) {
            float lv;
            const float ms = vb_early(i, 0.5f, j, &lv);
            fprintf(f, "%s[%.1f,%.2f]%s", j ? "," : i ? ",[" : "[", (double)ms, (double)lv, j == VB_NE - 1 ? "]" : "");
        }
    fprintf(f, "],\n\"ptags\":[");                      /* FM TONE's sounds, each one's kind ("" where it has none): docs/M0-AUDIT.md 107 */
    for (i = 0; i < tn_preset_n(); i++)
        fprintf(f, "%s\"%s\"", i ? "," : "", tn_preset_tag(i));
    fprintf(f, "],\n\"drums\":[");
    for (i = 0; i < m_drum_preset_n(); i++)
        fprintf(f, "%s\"%s\"", i ? "," : "", m_drum_preset_name(i));
    fprintf(f, "]");
    names(f, "builtin", FD_BUILTIN_NAME, FD_NBUILTIN);
    names(f, "speeds", FD_SPEED_NAME, FD_NSPEED);
    fprintf(f, ",\n\"conds\":[");
    for (i = 0; i < FD_NCOND; i++) {
        char cb[8];
        fprintf(f, "%s\"%s\"", i ? "," : "", fd_cond_name(i, cb));
    }
    fprintf(f, "],\"limits\":{\"tracks\":%d,\"clips\":%d,\"effects\":%d,\"locks\":%d,\"steps\":%d}}\n", FD_NT, FD_NC, FD_NINS, FD_NL, FD_NS);
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}
