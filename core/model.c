/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The project: tracks, clips, notes, locks, and the edits on them (docs/ARCHITECTURE.md 5). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core.h"
#include "tone.h"
#include "june.h"
#include "quartet.h"
#include "waves.h"
#include "strum.h"
#include "evil.h"
#include "badrec.h"
#include "brackish.h"

fd_project P;

const int FD_SPEED_TICKS[FD_NSPEED] = { 18432, 9216, 4608, 2304, 1536, 1152, 768, 576 };
const char *const FD_SPEED_NAME[FD_NSPEED] = { "1/16X", "1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X" };
const char *const FD_SPEED_SAY[FD_NSPEED] = { "one sixteenth", "one eighth", "one quarter", "one half",
                                              "three quarters", "one times", "one and a half times", "two times" };
const char *const FD_FUNC_NAME[FN_N] = { "NONE", "RESTART", "REVERSE", "FORWARD", "FLIP", "RANDOM", "RND FN", "LEAP",
                                         "JUMP", "JUMP PG", "REPEAT" };
const char *const FD_DIR_NAME[DIR_N] = { "FORWARD", "REVERSE", "PENDULUM", "RANDOM" };
const char *const FD_TYPE_NAME[TY_N] = { "SYNTH", "SAMPLER", "KIT", "AUDIO", "EMPTY" };
const char *const FD_LAYOUT_NAME[LY_N] = { "ISO KEY", "ISO CHROM", "2 OCTAVES", "4 OCTAVES", "STRUM", "TANKS", "RADIO" };
const char *const FD_NOTE_NAME[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char *const FD_SCALE_NAME[FD_NSCALE] = { "MAJOR", "MINOR", "DORIAN", "MIXOLYD", "LYDIAN", "PHRYGIAN", "LOCRIAN",
                                               "HARM MIN", "MEL MIN", "MAJ PENT", "MIN PENT", "BLUES" };
static const int8_t SCALE[FD_NSCALE][8] = {
    { 0, 2, 4, 5, 7, 9, 11, -1 }, { 0, 2, 3, 5, 7, 8, 10, -1 }, { 0, 2, 3, 5, 7, 9, 10, -1 }, { 0, 2, 4, 5, 7, 9, 10, -1 },
    { 0, 2, 4, 6, 7, 9, 11, -1 }, { 0, 1, 3, 5, 7, 8, 10, -1 }, { 0, 1, 3, 5, 6, 8, 10, -1 }, { 0, 2, 3, 5, 7, 8, 11, -1 },
    { 0, 2, 3, 5, 7, 9, 11, -1 }, { 0, 2, 4, 7, 9, -1 }, { 0, 3, 5, 7, 10, -1 }, { 0, 3, 5, 6, 7, 10, -1 } };
/* warm for 1-4, cool for 5-8 (docs/DESIGN.md 3.2): orange, amber, yellow, chartreuse; turquoise, sky, periwinkle, purple */
const uint8_t FD_TRACK_COL[FD_NTCOL] = { 3, 8, 40, 9, 15, 16, 21, 23 };
const uint8_t FD_TRACK_DIM[FD_NTCOL] = { 69, 79, 77, 81, 93, 95, 105, 109 };
const uint8_t FD_TRACK_RGB[FD_NTCOL][3] = { { 255, 110, 20 }, { 255, 170, 0 }, { 255, 230, 30 }, { 150, 235, 40 },
                                         { 30, 220, 190 }, { 60, 170, 255 }, { 130, 130, 255 }, { 180, 90, 255 } };
const char *const FD_TRACK_COLNAME[FD_NTCOL] = { "ORANGE", "AMBER", "YELLOW", "CHARTREUSE", "TURQUOISE", "SKY", "PERIWINKLE", "PURPLE" };
int m_track_colour_of(const fd_track *k, int t) { return k->col ? (k->col - 1) % FD_NTCOL : t % FD_NTCOL; }
int m_track_colour(int t) { return m_track_colour_of(&P.t[t & (FD_NT - 1)], t & (FD_NT - 1)); }
uint8_t m_track_col(int t) { return FD_TRACK_COL[m_track_colour(t)]; }
uint8_t m_track_dim(int t) { return FD_TRACK_DIM[m_track_colour(t)]; }
const uint8_t *m_track_rgb(int t) { return FD_TRACK_RGB[m_track_colour(t)]; }

static int scale_n(void)
{
    int n = 0;
    while (n < 8 && SCALE[P.scale % FD_NSCALE][n] >= 0)
        n++;
    return n;
}

int m_scale_pitch(int degree)
{
    const int n = scale_n();
    int oct = degree / n, i = degree % n;
    if (i < 0)
        i += n, oct--;
    return P.root + 12 * oct + SCALE[P.scale % FD_NSCALE][i];
}

int m_in_scale(int pitch)
{
    const int pc = ((pitch - P.root) % 12 + 12) % 12, n = scale_n();
    int i;
    for (i = 0; i < n; i++)
        if (SCALE[P.scale % FD_NSCALE][i] == pc)
            return 1;
    return 0;
}

int m_scale_iv(int scale, int8_t *out)
{
    const int8_t *q = SCALE[((scale % FD_NSCALE) + FD_NSCALE) % FD_NSCALE];
    int i;
    for (i = 0; i < 8 && q[i] >= 0; i++)
        out[i] = q[i];
    return i;
}
int m_scale_deg(int scale, int pc)
{
    const int8_t *q = SCALE[((scale % FD_NSCALE) + FD_NSCALE) % FD_NSCALE];
    int i, best = 0;
    for (i = 0; i < 8 && q[i] >= 0; i++)
        if (q[i] <= pc)
            best = q[i];
    return best;
}

int m_scale_near(int scale, int pc)
{
    const int8_t *q = SCALE[((scale % FD_NSCALE) + FD_NSCALE) % FD_NSCALE];
    int i, dn = 0, up = 12;
    for (i = 0; i < 8 && q[i] >= 0; i++) {
        if (q[i] <= pc)
            dn = q[i];
        if (q[i] >= pc && q[i] < up)
            up = q[i];
    }
    return pc - dn <= up - pc ? dn : up;
}

int m_t_root(const fd_track *t) { return t->ssrc == SS_TRACK ? t->sroot % 12 : P.root; }
int m_t_scale(const fd_track *t) { return t->ssrc == SS_NONE ? -1 : t->ssrc == SS_TRACK ? t->sscale % FD_NSCALE : P.scale % FD_NSCALE; }
int m_t_scale_pitch(const fd_track *t, int degree)
{
    const int sc = m_t_scale(t), root = m_t_root(t);
    int n = 0, oct, i;
    if (sc < 0)
        return root + degree;
    while (n < 8 && SCALE[sc][n] >= 0)
        n++;
    oct = degree / n, i = degree % n;
    if (i < 0)
        i += n, oct--;
    return root + 12 * oct + SCALE[sc][i];
}
int m_t_in_scale(const fd_track *t, int pitch)
{
    const int sc = m_t_scale(t), pc = ((pitch - m_t_root(t)) % 12 + 12) % 12;
    int i;
    if (sc < 0)
        return 1;
    for (i = 0; i < 8 && SCALE[sc][i] >= 0; i++)
        if (SCALE[sc][i] == pc)
            return 1;
    return 0;
}

void m_note_name(int pitch, char out[8]) { snprintf(out, 8, "%s%d", FD_NOTE_NAME[pitch % 12], pitch / 12 - 2); }

void m_trig_default(fd_trig *t)
{
    t->chance = 100, t->cond = 0, t->ratch = 1, t->func = FN_NONE, t->amt = 1, t->flags = 0;
    t->gvel = 0, t->gmicro = 0, t->glen = 0;
}

void m_clip_init(fd_clip *c)
{
    int i;
    memset(c, 0, sizeof *c);
    c->speed = 5, c->pages = 1, c->len = 16;
    c->ae = 1;
    c->mode = CM_TRIGGER, c->lat = CL_PROJ, c->fol = CF_NONE, c->after = 1;     /* a new clip: TRIGGER (docs/mockups/session/NOTES.md, answer 1) */
    for (i = 0; i < FD_NS; i++)
        m_trig_default(&c->t[i]);
}

void m_au_fresh(fd_clip *c)
{
    if (!c->au && !c->lpon)
        memset(c->lp, 0, sizeof c->lp), dev_defaults(dev_loop(), c->lp, LP_NP), c->lpon = 1;
}
const float *m_au_vals(const fd_track *k, int c) { return c >= 0 && c < FD_NCA && k->clip[c].lpon ? k->clip[c].lp : k->synth; }

static const float SYN_INIT[4][SY_NP] = {
    /* bass */ { 0, 1, -1, 0.12f, 0.35f, 0.5f, 0, 0, 0.38f, 0.25f, 0.72f, 0.5f, 0, 0.32f, 0.1f, 0.2f, 0, 0.4f, 0.7f, 0.18f, 0.6f, 0.7f, 0.4f, 0, 0, 0, 0.5f },
    /* lead */ { 0, 0, 0, 0.2f, 0.5f, 0, 0, 0.1f, 0.6f, 0.3f, 0.65f, 0.5f, 0, 0.4f, 0.4f, 0.3f, 0, 0.45f, 0.8f, 0.3f, 0.6f, 0.65f, 0.55f, 0, 0.05f, 0, 0.5f },
    /* pad */ { 0, 1, 0, 0.25f, 0.5f, 0.2f, 0, 0, 0.5f, 0.15f, 0.6f, 0.5f, 0.45f, 0.6f, 0.6f, 0.55f, 0.45f, 0.6f, 0.85f, 0.55f, 0.4f, 0.6f, 0.3f, 0, 0, 0.15f, 0.4f },
    /* pluck */ { 1, 0, 1, 0.08f, 0.4f, 0, 0, 0, 0.45f, 0.35f, 0.8f, 0.6f, 0, 0.28f, 0, 0.25f, 0, 0.33f, 0, 0.3f, 0.7f, 0.7f, 0.4f, 0, 0, 0, 0.3f } };

/* the starter presets, in the order of each engine's values (core.h FM_*, PL_*, DR_*) */
static const char *const SUB_PRE[4] = { "BASS", "LEAD", "PAD", "PLUCK" };
static const char *const FM_PRE[5] = { "E PIANO", "BELL", "FM BASS", "ORGAN", "BRASS" };
static const float FM_INIT[5][FM_NP] = {
    { 1, 0.5f, 0.42f, 0, 0.8f, 0.4f, 0.15f, 12, 0.3f, 0.6f, 0, 0.6f, 0, 0.35f, 0.7f, 0.7f, 0.5f, 0 },
    { 7, 0.52f, 0.5f, 0, 0.6f, 0.62f, 0.3f, 3, 0.2f, 0.4f, 0, 0.72f, 0, 0.6f, 0.6f, 0.65f, 0.5f, 0 },
    { 1, 0.5f, 0.6f, 0.3f, 0.9f, 0.3f, 0.1f, 0, 0.3f, 0.5f, 0, 0.42f, 0.6f, 0.15f, 0.6f, 0.75f, 0.5f, 0 },
    { 2, 0.5f, 0.3f, 0.2f, 0, 0.3f, 1, 3, 0.15f, 0, 0.05f, 0.3f, 1, 0.12f, 0.2f, 0.62f, 0.55f, 0.2f },
    { 1, 0.5f, 0.5f, 0.35f, 0.7f, 0.5f, 0.6f, 1, 0, 0.6f, 0.2f, 0.4f, 0.8f, 0.2f, 0.6f, 0.7f, 0.5f, 0.12f } };
static const char *const PL_PRE[5] = { "NYLON", "STEEL", "HARP", "MUTED", "KOTO" };
static const float PL_INIT[5][PL_NP] = {      /* (its five sounds: WIDTH and V>TONE 0, as they were) */
    { 0.5f, 0.55f, 0.5f, 0.3f, 0, 0.1f, 0.3f, 0, 0.7f, 0.75f },
    { 0.85f, 0.85f, 0.65f, 0.15f, 0.3f, 0.08f, 0.35f, 0, 0.7f, 0.7f },
    { 0.4f, 0.7f, 0.75f, 0.5f, 0, 0.1f, 0.6f, 0, 0.6f, 0.75f },
    { 0.6f, 0.3f, 0.25f, 0.2f, 0, 0.1f, 0.1f, 0.2f, 0.7f, 0.8f },
    { 0.9f, 0.75f, 0.45f, 0.08f, 0.5f, 0.15f, 0.3f, 0.3f, 0.7f, 0.7f } };
#define NDRUM 8
static const char *const DR_PRE[NDRUM] = { "SYN KICK", "SYN SNARE", "SYN HAT", "SYN OPEN", "SYN CLAP", "SYN TOM", "SYN BELL", "SYN ZAP" };
static const float DR_INIT[NDRUM][DR_NP] = {
    { 0, 36, 0.6f, 0.35f, 0.45f, 0.03f, 0.05f, 0.2f, 0.2f, 0.5f, 0.85f },
    { 1, 50, 0.25f, 0.2f, 0.22f, 0.6f, 0.35f, 0.6f, 0.1f, 0.5f, 0.8f },
    { 3, 96, 0, 0.1f, 0.08f, 0.7f, 0.12f, 0.95f, 0, 0.5f, 0.6f },
    { 3, 96, 0, 0.1f, 0.4f, 0.7f, 0.5f, 0.95f, 0, 0.5f, 0.55f },
    { 0, 60, 0, 0.1f, 0.02f, 1, 0.33f, 0.7f, 0.1f, 0.5f, 0.75f },
    { 0, 45, 0.3f, 0.4f, 0.4f, 0.03f, 0.05f, 0.3f, 0.1f, 0.5f, 0.8f },
    { 3, 67, 0, 0.1f, 0.4f, 0, 0.1f, 0.5f, 0, 0.5f, 0.6f },
    { 0, 60, 1, 0.55f, 0.3f, 0, 0.1f, 0.5f, 0.3f, 0.5f, 0.7f } };

int m_preset_n(int engine) { return engine == EN_TONE ? tn_preset_n() : engine == EN_JUNE ? ju_preset_n() : engine == EN_QUARTET ? qt_preset_n() : engine == EN_WAVES ? wv_preset_n() : engine == EN_STRUM ? st_preset_n() : engine == EN_EVIL ? ev_preset_n() : engine == EN_BRACKISH ? bk_preset_n() : engine == EN_BADREC ? rx_preset_n() : engine >= EN_N || engine == EN_MULTI || engine == EN_ELASTI || engine == EN_ZONES ? 1 : engine == EN_SUB ? 4 : 5; }        /* an instrument from outside has the one sound its description gives */
const char *m_preset_name(int engine, int i)
{
    i = (i % m_preset_n(engine) + m_preset_n(engine)) % m_preset_n(engine);
    return engine == EN_TONE ? tn_preset_name(i) : engine == EN_JUNE ? ju_preset_name(i) : engine == EN_QUARTET ? qt_preset_name(i) : engine == EN_WAVES ? wv_preset_name(i) : engine == EN_STRUM ? st_preset_name(i) : engine == EN_EVIL ? ev_preset_name(i) : engine == EN_BRACKISH ? bk_preset_name(i) : engine == EN_BADREC ? rx_preset_name(i) : engine >= EN_N || engine == EN_ELASTI ? "INIT" : engine == EN_MULTI ? "MULTI" : engine == EN_ZONES ? "ZONES" : engine == EN_FM ? FM_PRE[i] : engine == EN_PLUCK ? PL_PRE[i] : SUB_PRE[i];
}
void m_engine_set(fd_track *t, int engine, int preset)
{
    engine = engine < 0 || (engine >= EN_N && !r_inclass(engine)) ? EN_SUB : engine;       /* one of the engine's own, or an instrument from outside */
    preset = (preset % m_preset_n(engine) + m_preset_n(engine)) % m_preset_n(engine);
    const int same = engine == t->engine;
    int16_t kept[RX_BLOB];
    if (!same)
        t->id_src = 0;                                  /* another instrument is another device: m_ids_fix gives it its id */
    if (engine == EN_ZONES && t->engine != EN_ZONES)    /* ZONES begins with none, its groups as they come */
        m_zones_clear(t);
    t->engine = (uint8_t)engine, t->preset = (uint8_t)preset;
    memset(t->synth, 0, sizeof t->synth), memset(t->cut, 0, sizeof t->cut);
    memcpy(kept, t->sblob, sizeof kept);
    memset(t->sblob, 0, sizeof t->sblob);              /* (its data beside its values: a preset is a whole sound, edits and all) */
    if (engine == EN_TONE) tn_preset(preset, t->synth);                 /* FIZZ's own sounds, from its engine */
    else if (engine == EN_JUNE) ju_preset(preset, t->synth);           /* JUNE's, made by ear (june.c) */
    else if (engine == EN_QUARTET) qt_preset(preset, t->synth);        /* QUARTET's, patches and all (quartet.c) */
    else if (engine == EN_WAVES) wv_preset(preset, t->synth);          /* WAVES', matrix and all (waves.c) */
    else if (engine == EN_STRUM) st_preset(preset, t->synth);          /* STRUM's (strum.c) */
    else if (engine == EN_EVIL) ev_preset(preset, t->synth, t->sblob);   /* EVIL GENIUS's, from the firmware's own (evil.c) */
    else if (engine == EN_BRACKISH) bk_preset(preset, t->synth);       /* BRACKISH's, the approved mockup's (brackish_tab.h): its side of the dice and its nudges are none again */
    else if (engine == EN_BADREC) {                                    /* BAD RECEPTION's (badrec_tab.h), its universe with it; the stations and the moments kept in it stay (808) */
        if (same)
            memcpy(t->sblob, kept, sizeof kept);
        rx_preset(preset, t->synth, t->sblob);
    }
    else if (engine >= EN_N || engine == EN_MULTI || engine == EN_ELASTI || engine == EN_ZONES) dev_defaults(dev_engine(engine), t->synth, FD_NSYNV);         /* what its own description says each value starts at */
    else if (engine == EN_FM) memcpy(t->synth, FM_INIT[preset], sizeof FM_INIT[0]);
    else if (engine == EN_PLUCK) memcpy(t->synth, PL_INIT[preset], sizeof PL_INIT[0]);
    else memcpy(t->synth, SYN_INIT[preset], sizeof SYN_INIT[0]);
}
void m_engine_layout(fd_track *t, int was)
{
    static const struct { uint8_t engine, layout; } OWN[] = { { EN_STRUM, LY_STRUM }, { EN_BRACKISH, LY_TANKS }, { EN_BADREC, LY_RADIO } };      /* an instrument with pads of its own brings them, and takes them along as it goes */
    size_t i;
    for (i = 0; i < sizeof OWN / sizeof OWN[0]; i++)
        if (t->engine != OWN[i].engine && t->layout == OWN[i].layout)
            t->layout = LY_INKEY;
    for (i = 0; i < sizeof OWN / sizeof OWN[0]; i++)
        if (t->engine == OWN[i].engine && was != OWN[i].engine)
            t->layout = OWN[i].layout;
}
/* The bend (docs/M0-AUDIT.md 793): what bends, whether the pads' left column does it, and how far */
int m_bends(const fd_track *k) { return k->type == TY_SAMPLER || (k->type == TY_SYNTH && ((k->engine < EN_N && k->engine != EN_BADREC) || r_eachin(k->engine))); }   /* (a BAD RECEPTION has no note of its own to bend: 808) */
int m_own_layout(const fd_track *k)
{
    return k->type == TY_SYNTH && ((k->engine == EN_STRUM && k->layout == LY_STRUM) || (k->engine == EN_BRACKISH && k->layout == LY_TANKS) || (k->engine == EN_BADREC && k->layout == LY_RADIO));
}
/* the layout its pads really have: an instrument's own, on a track that does not have that instrument any more, is the one in key (c_pad_pitch, ctl_steps.c) */
int m_layout(const fd_track *k) { return k->layout >= LY_STRUM && !m_own_layout(k) ? LY_INKEY : k->layout; }
int m_pad_bend(const fd_track *k) { return k->bend && m_bends(k) && !m_own_layout(k); }
int m_bend_range(const fd_track *k)
{
    if (k->type == TY_SYNTH && k->engine == EN_JUNE)
        return (int)lroundf(k->synth[JU_BEND]);
    return k->brange < 1 ? 2 : k->brange > 12 ? FD_BEND_TOP : k->brange;
}
/* ZONES (docs/DEVICES-PLAN.md 4): a zone as a new one is, over the keys lo to hi, played as recorded at root */
static int zclamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void m_zone_default(float *z, int lo, int hi, int root)
{
    memset(z, 0, sizeof(float) * ZF_N);
    z[ZF_LO] = (float)zclamp(lo, 0, 127), z[ZF_HI] = (float)zclamp(hi < lo ? lo : hi, 0, 127), z[ZF_ROOT] = (float)zclamp(root, 0, 127);
    z[ZF_VLO] = 1, z[ZF_VHI] = 127, z[ZF_END] = 1, z[ZF_LE] = 1;
}
void m_zones_clear(fd_track *t)
{
    int i;
    t->nzone = t->zsel = 0;
    memset(t->zone, 0, sizeof t->zone), memset(t->zgrp, 0, sizeof t->zgrp);
    for (i = 0; i < FD_NZONE; i++)
        t->slot[i].path[0] = 0;
}
/* a zone's number kept in its range: keys and strengths whole, the rest as far as each may go */
float m_zone_clamp(int f, float v)
{
    static const float LO[ZF_N] = { 0, 0, 0, 1, 1, 0, 0, 0, -48, -60, -1, 0, 0, 0, 0 }, HI[ZF_N] = { 127, 127, 127, 127, 127, FD_NZGRP - 1, 1, 1, 48, 12, 1, 1, 1, 1, 1 };
    if (f < 0 || f >= ZF_N || !(v == v))
        return 0;
    v = v < LO[f] ? LO[f] : v > HI[f] ? HI[f] : v;
    return f <= ZF_LOOP ? (float)(int)(v + (v < 0 ? -0.5f : 0.5f)) : v;
}
int m_drum_preset_n(void) { return NDRUM; }
const char *m_drum_preset_name(int i) { return DR_PRE[(i % NDRUM + NDRUM) % NDRUM]; }
void m_drum_preset(fd_slot *s, int i)
{
    i = (i % NDRUM + NDRUM) % NDRUM;
    if (s->src != SRC_DRUM)
        s->id = 0;                                      /* the pad holds another device now */
    s->src = SRC_DRUM;
    memcpy(s->d, DR_INIT[i], sizeof s->d);
    snprintf(s->path, sizeof s->path, "drum:%d", i);
}
/* (the decay 8 s and the release 46 ms, as they were when their knobs ended at 8 s: see m_sampler_old) */
#define SM_K_ATT 0.837488f      /* a time on the old attack knob (1 ms to 4 s) is this much of the way along the new one (to 20 s) */
#define SM_K_DR 0.785481f       /* .. and on the old decay and release knobs (5 ms to 8 s), of the new ones (to 60 s) */
static const float SM_DEF[SM_NP] = { 0, 1, 0.5f, 0, SM_K_DR, 1, 0.5f, 0.8f, 0, 0, 1, 0.3f * SM_K_DR, 0, 0, 1, 0, 0, 0, 0, 0,
                                      0, 0.5f, 0.5f, 0.403677f, 0, 0, 0, 0, 0, 0.5f, 0.534026f };     /* no effect; the LFO at 1 Hz, moving nothing; the pitch not moved, over 200 ms */
/* A sampler's values as a file of version 1 has them, made what they mean now, so that it sounds as it did: its
 * second value was a length, of what was left after the start; its filter was there whenever its frequency was
 * turned down; and its second mode held at full while the note was down and fell away by its decay when let go */
void m_sampler_old(float *p, int ver)
{
    if (ver < 2) {
        p[SM_END] = p[SM_START] + p[SM_END] * (1 - p[SM_START]);
        p[SM_FILT] = p[SM_CUT] > 0.995f ? 0 : 1, p[SM_RES] = 0;
        p[SM_SUS] = 1, p[SM_REL] = p[SM_MODE] > 0.5f ? p[SM_DEC] : SM_DEF[SM_REL];
        p[SM_LOOP] = 0, p[SM_LSTART] = 0, p[SM_LEND] = 1;
    }
    /* Until version 3 a sound that played out had an attack and a decay; now it has a fade in and a fade out, and the
     * envelope is CLASSIC's (docs/M0-AUDIT.md 70). One with a decay becomes CLASSIC with no sustain and a release as
     * long as its decay: it falls away at the one rate whether the note is held or let go, which is what it did. One
     * with none stays as it is, its attack its fade in: the same rise */
    if (ver < 3) {
        p[SM_FIN] = 0, p[SM_FOUT] = 0;
        if (p[SM_MODE] < 0.5f) {
            if (p[SM_DEC] <= 0.995f) p[SM_MODE] = 1, p[SM_SUS] = 0, p[SM_REL] = p[SM_DEC];
            else p[SM_FIN] = p[SM_ATT];
        }
    }
    /* Until version 4 the attack's knob ended at 4 s and the decay's and the release's at 8 s; they end at 20 s and at
     * 60 s now (docs/M0-AUDIT.md 72). A value is moved along its knob to where the same time lies */
    p[SM_ATT] *= SM_K_ATT, p[SM_DEC] *= SM_K_DR, p[SM_REL] *= SM_K_DR;
}
/* a pad's routing as a new pad has it: no choke group, into the effects before the first, nothing to the returns, all of it into the effects */
void m_strip_new(float *strip) { memset(strip, 0, sizeof(float) * PS_NP), strip[PS_FX] = 1, strip[PS_NOREP] = 1; }
const char *const FD_PM_NAME[PM_N] = { "STACK", "VELOCITY", "CYCLE", "RANDOM", "MORPH", "SEQUENCE" };
/* a layer's own values as a new one has them: as loud as it is made, every strength, as likely as any, heard */
static void lay_new(float *lay) { memset(lay, 0, sizeof(float) * LA_NP), lay[LA_LEVEL] = FD_LAY_UNITY, lay[LA_HI] = 1, lay[LA_CHANCE] = 1; }
int m_pad_heard(const fd_track *t, int pad)
{
    const uint32_t bit = 1u << (pad & (FD_NPAD - 1));
    return !(t->pmute & bit) && (!t->psolo || (t->psolo & bit));
}
int m_pad_empty(const fd_slot *s) { return s->src == SRC_SAMPLE && !s->path[0]; }
void m_pad_clear(fd_slot *s)
{
    memset(s, 0, sizeof *s);
    m_strip_new(s->strip);
    s->src = SRC_SAMPLE;
    memcpy(s->p, SM_DEF, sizeof SM_DEF);
    memcpy(s->d, DR_INIT[0], sizeof s->d);
    lay_new(s->lay);
}
int m_pad_listed(const fd_track *t, int pad) { return pad < 16 || !m_pad_empty(&t->slot[pad & (FD_NPAD - 1)]) || t->lay[pad & (FD_NPAD - 1)][0]; }

/* ------------------------------------------------------------------ a pad's layers (core.h, docs/M0-AUDIT.md 82) */
int m_lay_n(const fd_track *t, int pad)
{
    const uint8_t *l = t->lay[pad & (FD_NPAD - 1)];
    int n = 0;
    while (t->type == TY_KIT && n < FD_NLAY - 1 && l[n])
        n++;
    return n + 1;
}
int m_lay_slot(const fd_track *t, int pad, int i)
{
    pad &= FD_NPAD - 1;
    return i == 0 ? pad : i > 0 && i < m_lay_n(t, pad) ? t->lay[pad][i - 1] : -1;
}
int m_slot_pad(const fd_track *t, int slot)
{
    slot &= FD_NSLOT - 1;
    return slot < FD_NPAD ? slot : t->slot[slot].of ? (t->slot[slot].of - 1) & (FD_NPAD - 1) : -1;
}
int m_slot_lay(const fd_track *t, int slot)
{
    const int pad = m_slot_pad(t, slot);
    int i;
    slot &= FD_NSLOT - 1;
    if (slot < FD_NPAD)
        return 0;
    for (i = 0; pad >= 0 && i < FD_NLAY - 1; i++)
        if (t->lay[pad][i] == slot)
            return i + 1;
    return -1;
}
int m_cur_slot(const fd_track *t)
{
    const int pad = t->pad_sel & (FD_NPAD - 1), s = t->type == TY_KIT ? m_lay_slot(t, pad, t->lay_sel) : 0;
    return t->type != TY_KIT ? 0 : s < 0 ? pad : s;
}
void m_lay_fix(fd_track *t)
{
    uint8_t used[FD_NSLOT] = { 0 };
    int pad, i, n;
    for (i = FD_NPAD; i < FD_NSLOT; i++)
        t->slot[i].of = 0;
    for (pad = 0; pad < FD_NPAD; pad++) {
        uint8_t *l = t->lay[pad];
        for (i = 0, n = 0; i < FD_NLAY - 1; i++) {
            const int s = l[i];
            if (t->type == TY_KIT && s >= FD_NPAD && s < FD_NSLOT && !used[s])
                used[s] = 1, l[n++] = (uint8_t)s, t->slot[s].of = (uint8_t)(pad + 1);
        }
        while (n < FD_NLAY - 1)
            l[n++] = 0;
    }
    if (t->type != TY_KIT || t->lay_sel >= m_lay_n(t, t->pad_sel))
        t->lay_sel = 0;
}
int m_lay_add(fd_track *t, int pad)
{
    const int n = m_lay_n(t, pad);
    int s;
    pad &= FD_NPAD - 1;
    if (t->type != TY_KIT || n >= FD_NLAY)
        return -1;
    for (s = FD_NPAD; s < FD_NSLOT && t->slot[s].of; s++)
        ;
    if (s >= FD_NSLOT)
        return -2;
    m_pad_clear(&t->slot[s]);
    t->lay[pad][n - 1] = (uint8_t)s;
    t->slot[s].of = (uint8_t)(pad + 1);
    return s;
}
void m_lay_del(fd_track *t, int pad, int i)
{
    const int n = m_lay_n(t, pad), s = m_lay_slot(t, pad, i);
    int j;
    pad &= FD_NPAD - 1;
    if (i < 1 || s < FD_NPAD)
        return;
    for (j = i; j < n - 1; j++)
        t->lay[pad][j - 1] = t->lay[pad][j];
    t->lay[pad][n - 2] = 0;
    m_pad_clear(&t->slot[s]);
    if (pad == (t->pad_sel & (FD_NPAD - 1)) && t->lay_sel >= i && t->lay_sel > 0)
        t->lay_sel--;                                   /* the one shown stays the one shown, or its neighbour if it was this one */
}
int m_lay_there(const fd_track *t, int pad, int i)
{
    const int n = m_lay_n(t, pad), s = m_lay_slot(t, pad, i);
    int j, solo = 0;
    if (s < 0 || t->slot[s].lay[LA_MUTE] > 0.5f)
        return 0;
    for (j = 0; j < n; j++)
        solo |= t->slot[m_lay_slot(t, pad, j)].lay[LA_SOLO] > 0.5f;
    return !solo || t->slot[s].lay[LA_SOLO] > 0.5f;
}
void m_slot_swap(fd_slot *a, fd_slot *b)
{
    fd_slot x = *a;
    memcpy(a->path, b->path, sizeof a->path), memcpy(a->p, b->p, sizeof a->p), memcpy(a->d, b->d, sizeof a->d), memcpy(a->lay, b->lay, sizeof a->lay);
    a->src = b->src, a->id = b->id, a->eng = b->eng, memcpy(a->x, b->x, sizeof a->x);
    memcpy(b->path, x.path, sizeof b->path), memcpy(b->p, x.p, sizeof b->p), memcpy(b->d, x.d, sizeof b->d), memcpy(b->lay, x.lay, sizeof b->lay);
    b->src = x.src, b->id = x.id, b->eng = x.eng, memcpy(b->x, x.x, sizeof b->x);
}
int m_pad_ext(fd_slot *s, int engine)
{
    if (!r_padable(engine))
        return 0;
    if (s->src == SRC_EXT && s->eng == engine)
        return 1;
    s->id = 0;                                          /* the pad holds another device now */
    s->src = SRC_EXT, s->eng = (uint8_t)engine, s->path[0] = 0;
    memset(s->x, 0, sizeof s->x);
    dev_defaults(dev_engine(engine), s->x, FD_NSYNV);
    return 1;
}
void m_pad_sample(fd_slot *s)
{
    if (s->src == SRC_SAMPLE)
        return;
    s->src = SRC_SAMPLE, s->id = 0;                     /* another device: nothing of the drum synth's is left under it */
    memcpy(s->p, SM_DEF, sizeof SM_DEF);
}
void m_insert_set(fd_track *t, int slot, int kind)
{
    kind = kind < 0 || !r_type_ins(kind) ? IN_NONE : kind;      /* a kind the engine has, its own or one from outside */
    slot = slot < 0 ? 0 : slot >= FD_NINS ? FD_NINS - 1 : slot;
    if (kind != t->ins[slot])
        t->id_ins[slot] = 0;                            /* another kind of effect is another device */
    t->ins[slot] = (uint8_t)kind;
    memset(t->insp[slot], 0, sizeof t->insp[0]);
    dev_defaults(dev_insert(kind), t->insp[slot], FD_INSP);
    x_blob_init(kind, t->iblob[slot]);                  /* its numbers beside its values, as a new one has them (EQ 8's bands) */
}
/* the chain of effects: packed from the front, so a place in it is a place in the signal's path */
int m_insert_n(const fd_track *t)
{
    int n = 0;
    while (n < FD_NINS && t->ins[n] != IN_NONE)
        n++;
    return n;
}
static void ins_copy(fd_track *t, int to, int from)
{
    const int bit = (t->off >> from) & OFF_INS ? 1 : 0;
    t->ins[to] = t->ins[from], t->id_ins[to] = t->id_ins[from];
    memcpy(t->insp[to], t->insp[from], sizeof t->insp[0]), memcpy(t->iblob[to], t->iblob[from], sizeof t->iblob[0]);
    t->off = (uint8_t)((t->off & ~(OFF_INS << to)) | (bit ? OFF_INS << to : 0));
}
void m_insert_pack(fd_track *t)
{
    int i, n = 0;
    for (i = 0; i < FD_NINS; i++)
        if (t->ins[i] != IN_NONE) {
            if (i != n)
                ins_copy(t, n, i);
            n++;
        }
    for (i = n; i < FD_NINS; i++)
        t->ins[i] = IN_NONE, t->id_ins[i] = 0, t->off = (uint8_t)(t->off & ~(OFF_INS << i));
}
int m_insert_add(fd_track *t, int at, int kind)
{
    int n, i;
    m_insert_pack(t);
    n = m_insert_n(t);
    if (n >= FD_NINS || kind <= IN_NONE || !r_type_ins(kind))
        return -1;
    at = at < 0 || at > n ? n : at;
    for (i = n; i > at; i--)
        ins_copy(t, i, i - 1);
    t->off = (uint8_t)(t->off & ~(OFF_INS << at));
    t->ins[at] = IN_NONE, t->id_ins[at] = 0;            /* a new device, whatever stood there */
    m_insert_set(t, at, kind);
    return at;
}
void m_insert_del(fd_track *t, int at)
{
    if (at < 0 || at >= FD_NINS)
        return;
    t->ins[at] = IN_NONE;
    m_insert_pack(t);
}
void m_insert_move(fd_track *t, int from, int to)
{
    const int n = m_insert_n(t);
    uint8_t kind;
    uint32_t id;
    float par[FD_INSP];
    static int16_t blob[FD_MBLOB];
    int off, i;
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return;
    kind = t->ins[from], id = t->id_ins[from], off = (t->off >> from) & OFF_INS;
    memcpy(par, t->insp[from], sizeof par), memcpy(blob, t->iblob[from], sizeof blob);
    if (from < to)
        for (i = from; i < to; i++)
            ins_copy(t, i, i + 1);
    else
        for (i = from; i > to; i--)
            ins_copy(t, i, i - 1);
    t->ins[to] = kind, t->id_ins[to] = id;
    memcpy(t->insp[to], par, sizeof par), memcpy(t->iblob[to], blob, sizeof blob);
    t->off = (uint8_t)((t->off & ~(OFF_INS << to)) | (off ? OFF_INS << to : 0));
}
/* ------------------------------------------------------------------ the MIDI effects (docs/DEVICES-PLAN.md 1.1)
 * The same as the effects' chain, a zone of FD_NMFX packed from the front, its places switched off in moff */
void m_mfx_set(fd_track *t, int slot, int kind)
{
    kind = kind <= MZ_NONE || !r_type_mfx(kind) ? MZ_NONE : kind;      /* (one of the engine's own, or one from outside) */
    slot = slot < 0 ? 0 : slot >= FD_NMFX ? FD_NMFX - 1 : slot;
    if (kind != t->mfx[slot])
        t->id_mfx[slot] = 0;                            /* another kind is another device */
    t->mfx[slot] = (uint8_t)kind;
    memset(t->mfxp[slot], 0, sizeof t->mfxp[0]);
    dev_defaults(dev_mfx(kind), t->mfxp[slot], FD_INSP);
    z_blob_init(kind, t->mblob[slot]);                  /* its numbers beside its values, as a new one has them (1.1.2) */
}
int m_mfx_n(const fd_track *t)
{
    int n = 0;
    while (n < FD_NMFX && t->mfx[n] != MZ_NONE)
        n++;
    return n;
}
static void mfx_copy(fd_track *t, int to, int from)
{
    const int bit = (t->moff >> from) & 1;
    t->mfx[to] = t->mfx[from], t->id_mfx[to] = t->id_mfx[from];
    memcpy(t->mfxp[to], t->mfxp[from], sizeof t->mfxp[0]);
    memcpy(t->mblob[to], t->mblob[from], sizeof t->mblob[0]);
    t->moff = (uint8_t)((t->moff & ~(1u << to)) | (unsigned)bit << to);
}
void m_mfx_pack(fd_track *t)
{
    int i, n = 0;
    for (i = 0; i < FD_NMFX; i++)
        if (t->mfx[i] != MZ_NONE) {
            if (i != n)
                mfx_copy(t, n, i);
            n++;
        }
    for (i = n; i < FD_NMFX; i++)
        t->mfx[i] = MZ_NONE, t->id_mfx[i] = 0, t->moff = (uint8_t)(t->moff & ~(1u << i));
}
int m_mfx_add(fd_track *t, int at, int kind)
{
    int n, i;
    m_mfx_pack(t);
    n = m_mfx_n(t);
    if (n >= FD_NMFX || kind <= MZ_NONE || !r_type_mfx(kind))
        return -1;
    at = at < 0 || at > n ? n : at;
    for (i = n; i > at; i--)
        mfx_copy(t, i, i - 1);
    t->moff = (uint8_t)(t->moff & ~(1u << at));
    t->mfx[at] = MZ_NONE, t->id_mfx[at] = 0;
    m_mfx_set(t, at, kind);
    return at;
}
void m_mfx_del(fd_track *t, int at)
{
    if (at < 0 || at >= FD_NMFX)
        return;
    t->mfx[at] = MZ_NONE;
    m_mfx_pack(t);
}
void m_mfx_move(fd_track *t, int from, int to)
{
    const int n = m_mfx_n(t);
    uint8_t kind;
    uint32_t id;
    float par[FD_INSP];
    int16_t blob[FD_MBLOB];
    int off, i;
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return;
    kind = t->mfx[from], id = t->id_mfx[from], off = (t->moff >> from) & 1;
    memcpy(par, t->mfxp[from], sizeof par), memcpy(blob, t->mblob[from], sizeof blob);
    if (from < to)
        for (i = from; i < to; i++)
            mfx_copy(t, i, i + 1);
    else
        for (i = from; i > to; i--)
            mfx_copy(t, i, i - 1);
    t->mfx[to] = kind, t->id_mfx[to] = id;
    memcpy(t->mfxp[to], par, sizeof par), memcpy(t->mblob[to], blob, sizeof blob);
    t->moff = (uint8_t)((t->moff & ~(1u << to)) | (unsigned)off << to);
}
/* ------------------------------------------------------------------ the modulators (docs/DEVICES-PLAN.md 1.2)
 * Eight slots packed from the front, switched off in modoff. A mapping to one names its slot (fd_map.src), so the
 * mappings move with the slots; one that would leave a modulator moved by itself or one below it is let go */
void mm_mod_set(fd_mm *t, int slot, int kind)
{
    kind = kind <= MO_NONE || kind >= MO_N || !r_type_mod(kind) ? MO_NONE : kind;
    slot = slot < 0 ? 0 : slot >= FD_NMOD ? FD_NMOD - 1 : slot;
    if (kind != t->mod[slot])
        t->id_mod[slot] = 0;
    t->mod[slot] = (uint8_t)kind;
    memset(t->modp[slot], 0, sizeof t->modp[0]);
    dev_defaults(dev_mod(kind), t->modp[slot], FD_INSP);
}
int mm_mod_n(const fd_mm *t)
{
    int n = 0;
    while (n < FD_NMOD && t->mod[n] != MO_NONE)
        n++;
    return n;
}
static void mm_mod_copy(fd_mm *t, int to, int from)
{
    const int bit = (t->modoff >> from) & 1;
    t->mod[to] = t->mod[from], t->id_mod[to] = t->id_mod[from];
    memcpy(t->modp[to], t->modp[from], sizeof t->modp[0]);
    t->modoff = (uint8_t)((t->modoff & ~(1u << to)) | (unsigned)bit << to);
}
/* the slots renumbered: old slot i is now where[i] (-1: gone). Each mapping follows; the ones left wrong go */
__attribute__((weak)) void mods_slots(const fd_mm *t, const int *where) { (void)t, (void)where; }
static void mm_mod_remap(fd_mm *t, const int *where)
{
    int i, j;
    mods_slots(t, where);                               /* what each was doing (its phase, its stage) goes with it to its new slot */
    for (i = t->nmap - 1; i >= 0; i--) {
        fd_map *m = &t->map[i];
        if (m->layer != ML_MOD)
            continue;
        if (m->src >= FD_NMOD || where[m->src] < 0) {
            mm_map_del(t, i);
            continue;
        }
        m->src = (uint8_t)where[m->src];
    }
    for (i = t->nmap - 1; i >= 0; i--)                  /* (a modulator is moved only by one above it) */
        if (t->map[i].layer == ML_MOD)
            for (j = 0; j < FD_NMOD; j++)
                if (t->mod[j] != MO_NONE && t->id_mod[j] && t->id_mod[j] == t->map[i].inst && t->map[i].src >= j) {
                    mm_map_del(t, i);
                    break;
                }
}
void mm_mod_pack(fd_mm *t)
{
    int i, n = 0, where[FD_NMOD];
    for (i = 0; i < FD_NMOD; i++)
        if (t->mod[i] != MO_NONE) {
            where[i] = n;
            if (i != n)
                mm_mod_copy(t, n, i);
            n++;
        } else
            where[i] = -1;
    for (i = n; i < FD_NMOD; i++)
        t->mod[i] = MO_NONE, t->id_mod[i] = 0, t->modoff = (uint8_t)(t->modoff & ~(1u << i));
    mm_mod_remap(t, where);
}
int mm_mod_add(fd_mm *t, int at, int kind)
{
    int n, i, where[FD_NMOD];
    mm_mod_pack(t);
    n = mm_mod_n(t);
    if (n >= FD_NMOD || kind <= MO_NONE || kind >= MO_N || !r_type_mod(kind))
        return -1;
    at = at < 0 || at > n ? n : at;
    for (i = n; i > at; i--)
        mm_mod_copy(t, i, i - 1);
    for (i = 0; i < FD_NMOD; i++)
        where[i] = i < at ? i : i + 1 < FD_NMOD ? i + 1 : -1;
    t->modoff = (uint8_t)(t->modoff & ~(1u << at));
    t->mod[at] = MO_NONE, t->id_mod[at] = 0;
    mm_mod_set(t, at, kind);
    mm_mod_remap(t, where);
    return at;
}
void mm_mod_del(fd_mm *t, int at)
{
    int i;
    if (at < 0 || at >= FD_NMOD || t->mod[at] == MO_NONE)
        return;
    for (i = t->nmap - 1; i >= 0; i--)                  /* what moved its own values goes with it */
        if (t->id_mod[at] && t->map[i].inst == t->id_mod[at])
            mm_map_del(t, i);
    t->mod[at] = MO_NONE;
    mm_mod_pack(t);
}
void mm_mod_move(fd_mm *t, int from, int to)
{
    const int n = mm_mod_n(t);
    uint8_t kind;
    uint32_t id;
    float par[FD_INSP];
    int off, i, where[FD_NMOD];
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return;
    for (i = 0; i < FD_NMOD; i++)
        where[i] = i == from ? to : from < to && i > from && i <= to ? i - 1 : to < from && i >= to && i < from ? i + 1 : i;
    kind = t->mod[from], id = t->id_mod[from], off = (t->modoff >> from) & 1;
    memcpy(par, t->modp[from], sizeof par);
    if (from < to)
        for (i = from; i < to; i++)
            mm_mod_copy(t, i, i + 1);
    else
        for (i = from; i > to; i--)
            mm_mod_copy(t, i, i - 1);
    t->mod[to] = kind, t->id_mod[to] = id;
    memcpy(t->modp[to], par, sizeof par);
    t->modoff = (uint8_t)((t->modoff & ~(1u << to)) | (unsigned)off << to);
    mm_mod_remap(t, where);
}
/* ------------------------------------------------------------------ the arrangement */
int m_arr_at(const fd_tline *t, int pos)
{
    int i;
    for (i = 0; i < t->na; i++)
        if (pos >= (int)t->arr[i].at && pos < (int)t->arr[i].at + t->arr[i].len)
            return i;
    return -1;
}
void m_arr_del(fd_tline *t, int idx)
{
    if (idx < 0 || idx >= t->na)
        return;
    memmove(&t->arr[idx], &t->arr[idx + 1], sizeof(fd_arr) * (size_t)(t->na - idx - 1));
    t->na--;
}
void m_arr_clear(fd_tline *t, int at, int len)
{
    int i;
    for (i = t->na - 1; i >= 0; i--) {
        fd_arr *a = &t->arr[i];
        const int ae = (int)a->at + a->len, end = at + len;
        if (ae <= at || (int)a->at >= end)
            continue;
        if ((int)a->at < at && ae > end) {              /* cut round: the part after keeps what it played */
            const fd_arr b = *a;
            a->len = (uint16_t)(at - (int)a->at);
            m_arr_lay(t, end, ae - end, b.clip, b.off + end - (int)b.at);
            i = t->na;                                  /* (the list changed: look again) */
        } else if ((int)a->at < at)
            a->len = (uint16_t)(at - (int)a->at);
        else if (ae > end)
            a->off = (uint16_t)(a->off + end - (int)a->at), a->len = (uint16_t)(ae - end), a->at = (uint32_t)end;
        else
            m_arr_del(t, i);
    }
}
int m_arr_lay(fd_tline *t, int at, int len, int clip, int off)
{
    int i, end;
    if (at < 0 || at > FD_ARR_END || len < 1 || clip < 0 || clip >= FD_NCA)
        return -1;
    len = len > 999 * 16 ? 999 * 16 : len;
    off = off < 0 ? 0 : off > 65535 ? 65535 : off;
    end = at + len;
    for (i = t->na - 1; i >= 0; i--) {                  /* what it covers gives way */
        fd_arr *a = &t->arr[i];
        const int ae = (int)a->at + a->len;
        if (ae <= at || (int)a->at >= end)
            continue;
        if ((int)a->at < at)
            a->len = (uint16_t)(at - (int)a->at);       /* its start stays, cut where the new one begins */
        else if (ae > end)
            a->off = (uint16_t)(a->off + end - (int)a->at), a->len = (uint16_t)(ae - end), a->at = (uint32_t)end;      /* (its later part keeps what it played) */
        else
            m_arr_del(t, i);
    }
    if (t->na >= FD_NARR)
        return -1;
    t->arr[t->na].at = (uint32_t)at, t->arr[t->na].len = (uint16_t)len, t->arr[t->na].clip = (uint8_t)clip, t->arr[t->na].off = (uint16_t)off;
    return t->na++;
}
int m_arr_fits(const fd_tline *t, int at, int len)     /* whether m_arr_lay would find a place for an item there: those it covers whole leave theirs (617) */
{
    int i, n = 0;
    for (i = 0; i < t->na; i++)
        n += (int)t->arr[i].at < at || (int)t->arr[i].at + t->arr[i].len > at + len;
    return n < FD_NARR;
}
int m_arr_put(fd_tline *t, int at, int len, int clip) { return m_arr_lay(t, at, len, clip, 0); }
/* Own clips (docs/mockups/arranger/NOTES.md 1): slots FD_NC and on, each played by an item. One is in use while an
 * item plays it, and only then (m_own_drop keeps that so): an item taken out, or linked to its session clip again,
 * lets its own clip go, and undo, which puts the item back, takes it up again with what it held */
int m_own_refs(const fd_tline *t, int c)
{
    int i, n = 0;
    for (i = 0; i < t->na; i++)
        n += t->arr[i].clip == c;
    return n;
}
void m_own_drop(const fd_tline *t, fd_clip *cl)
{
    int c;
    for (c = FD_NC; c < FD_NCA; c++)
        cl[c].used = (uint8_t)(m_own_refs(t, c) > 0);
}
int m_own_slot(const fd_tline *t, const fd_clip *cl)
{
    int c;
    for (c = FD_NC; c < FD_NCA; c++)
        if (!cl[c].used && !m_own_refs(t, c))
            return c;
    return -1;
}
int m_own_copy(fd_tline *t, fd_clip *cl, int from)
{
    const int c = m_own_slot(t, cl);
    if (c < 0 || from < 0 || from >= FD_NCA)
        return -1;
    {                                                   /* (what the slot held, for undo: whose clips these are is not told here) */
        int h;
        for (h = 0; h < FD_NT + 3 && m_tclips(&P, h) != cl; h++)
            ;
        u_own_keep(h, c);
    }
    cl[c] = cl[from];
    cl[c].used = 1;
    cl[c].src = (uint8_t)(from < FD_NC ? from : cl[from].src);
    if (!cl[c].name[0])                                 /* it keeps the name it had */
        snprintf(cl[c].name, sizeof cl[c].name, "CLIP %d", cl[c].src + 1);
    return c;
}
fd_tline *m_tl(fd_project *p, int t) { return t >= FD_NT ? &p->stl[(t - FD_NT) % 3] : &p->t[t & (FD_NT - 1)].tl; }
fd_clip *m_tclips(fd_project *p, int t) { return t >= FD_NT ? p->sclip[(t - FD_NT) % 3] : p->t[t & (FD_NT - 1)].clip; }

void m_fx_init(fd_project *p)
{
    int dv;
    for (dv = DV_DELAY; dv <= DV_MASTER; dv++)
        dev_defaults(dev_fx(dv), p->fx, FX_NP);
}

/* ------------------------------------------------------------------ what a return holds (core.h) */
int m_return_holds(const fd_project *p, int kind) { return (!p->ret_ins[0] && p->ret[0] == kind) || (!p->ret_ins[1] && p->ret[1] == kind); }
int m_return_dv(const fd_project *p, int bus) { return p->ret_ins[bus & 1] ? DV_RETA + (bus & 1) : DV_DELAY + p->ret[bus & 1] % 3; }
const fd_dev *m_return_dev(const fd_project *p, int bus) { return p->ret_ins[bus & 1] ? dev_insert(p->ret_ins[bus & 1]) : dev_fx(DV_DELAY + p->ret[bus & 1] % 3); }
int m_return_can(const fd_project *p, int bus, int kind, const char **why)
{
    const char *no = 0;
    if (bus < 0 || bus > 1)
        no = "No such return";
    else if (kind >= FD_RET_INS ? kind - FD_RET_INS <= IN_NONE || kind - FD_RET_INS > 255 || !r_type_ins(kind - FD_RET_INS) : kind < 0 || kind > 2)
        no = "No such effect to put on a return";
    else if (kind < FD_RET_INS && !p->ret_ins[1 - bus] && p->ret[1 - bus] == kind)
        no = "The other return already holds that one";        /* the three keep their values in one row, the project's: one of each */
    if (why)
        *why = no;
    if (no)
        return 0;
    return (kind >= FD_RET_INS ? p->ret_ins[bus] == kind - FD_RET_INS : !p->ret_ins[bus] && p->ret[bus] == kind) ? 2 : 1;
}
static void ret_chainify(fd_project *p, int b);
void m_return_set(fd_project *p, int bus, int kind)
{
    if (!m_return_can(p, bus, kind, 0))
        return;
    p->id_fx[bus] = 0;                                  /* another device, with its first values and nothing ringing in it */
    p->rnone = (uint8_t)(p->rnone & ~(1u << bus));     /* (an emptied first place holds this now: docs/M0-AUDIT.md 227) */
    if (kind < FD_RET_INS) {
        p->ret_ins[bus] = 0, p->ret[bus] = (uint8_t)kind;
        if (p->ret[1 - bus] == kind)                    /* (the other holds an effect of a chain's kind: its number here only has to differ) */
            p->ret[1 - bus] = (uint8_t)((kind + 1) % 3);
        dev_defaults(dev_fx(DV_DELAY + kind), p->fx, FX_NP);
        ret_chainify(p, bus);                           /* a return's own delay, reverb or chorus is no longer a device (part 35): the chain's,
                                                           with the old one's first values, fully wet; its RETURN at its first, 80, was unity */
        if (kind == 1)                                  /* (a new REVERB: the rooms, docs/M0-AUDIT.md 780) */
            dev_defaults(dev_insert(IN_REVERB), p->retp[bus], FD_INSP);
        p->retp[bus][m_dw_param(p->ret_ins[bus])] = 1;
        memset(p->xblob[bus][0], 0, sizeof p->xblob[bus][0]);
        x_blob_init(p->ret_ins[bus], p->xblob[bus][0]);
    } else {
        const int in = kind - FD_RET_INS;
        const fd_dev *d = dev_insert(in);
        int i;
        p->ret_ins[bus] = (uint8_t)in;
        memset(p->xblob[bus][0], 0, sizeof p->xblob[bus][0]);
        x_blob_init(in, p->xblob[bus][0]);              /* (EQ 8's bands, 232) */
        memset(p->retp[bus], 0, sizeof p->retp[bus]);
        dev_defaults(d, p->retp[bus], FD_INSP);
        /* All of it wet: a return's sound is added to the mix, where the sound itself already is. A value called MIX
         * or WET goes to full. The engine's own delay, reverb and chorus give only their echoes on a return, and their
         * MIX is then how loud, by the returns' law: it starts where the returns' own start, at no gain */
        for (i = 0; i < d->npar; i++)                   /* (DRY/WET too: fully wet, 233) */
            if (d->par[i].id < FD_INSP && d->par[i].kind == K_CONT && (!strcmp(d->par[i].label, "MIX") || !strcmp(d->par[i].label, "WET") || !strcmp(d->par[i].label, "DRY/WET")))
                p->retp[bus][d->par[i].id] = 1.0f;
    }
}

/* ------------------------------------------------------------------ the strips (docs/mockups/move-screen 34, docs/M0-AUDIT.md 227)
 * A return's first place is ret / ret_ins / retp / id_fx, as it was; its others xk[s][1..3]; the master's xk[2][0..3] */
static const int CLASSIC_IN[3] = { IN_DELAY, IN_REVERB, IN_CHORUS };
typedef struct { int kind, off; uint32_t id; float v[FD_INSP]; int16_t b[FD_MBLOB]; } sx_place;     /* (b: its data beside its values, 232) */
int m_sx_n(const fd_project *p, int s)
{
    int n = 0, i = 0;
    if (s < 0 || s > 2)
        return 0;
    if (s < 2) {
        if (p->rnone >> s & 1)
            return 0;
        n = i = 1;
    }
    for (; i < FD_NINS && p->xk[s][i]; i++)
        n++;
    return n;
}
int m_sx_kind(const fd_project *p, int s, int i)
{
    if (i < 0 || i >= m_sx_n(p, s))
        return 0;
    if (s < 2 && i == 0)
        return p->ret_ins[s] ? p->ret_ins[s] : CLASSIC_IN[p->ret[s] % 3];
    return p->xk[s][i];
}
int m_sx_dv(const fd_project *p, int s, int i) { return s < 2 && i == 0 ? m_return_dv(p, s) : DV_SFX(s, i); }
const fd_dev *m_sx_dev(const fd_project *p, int s, int i) { return s < 2 && i == 0 ? m_return_dev(p, s) : dev_insert(m_sx_kind(p, s, i)); }
int m_sx_off(const fd_project *p, int s, int i) { return (p->xoff >> (s * 4 + i) & 1) != 0; }
/* a return's own delay, reverb or chorus made a chain's kind of effect with the same values, as the engine plays it
 * (core/fx.c x_mix: the kind's own row, nothing after it): it sounds the same, and can then move among the places */
static void ret_chainify(fd_project *p, int b)
{
    float row[FD_INSP];
    const int k = p->ret[b] % 3;
    if (p->ret_ins[b] || (p->rnone >> b & 1))
        return;
    memset(row, 0, sizeof row);
    if (k == 0) memcpy(row, p->fx + FX_DL_TIME, sizeof(float) * 5);
    else if (k == 1) memcpy(row, p->fx + FX_RV_SIZE, sizeof(float) * 5), m_reverb_old(row);      /* (from before the rooms: CLASSIC, as it sounded) */
    else {
        memcpy(row, p->fx + FX_CH_RATE, sizeof(float) * 3);
        row[3] = p->fx[FX_CH_VOICE], row[4] = p->fx[FX_CH_FDBK], row[5] = p->fx[FX_CH_TONE], row[6] = p->fx[FX_CH_WIDTH];
    }
    p->ret_ins[b] = (uint8_t)CLASSIC_IN[k];
    memcpy(p->retp[b], row, sizeof row);
}
void m_reverb_old(float *row)
{
    row[RVB_LOCUT] = row[RVB_MOD] = 0;
    row[RVB_MODE] = RVM_CLASSIC, row[RVB_HICUT] = 0.7334f, row[RVB_BASS] = 0.4534f, row[RVB_EARLY] = 0.5f, row[RVB_DIFFUSE] = 0.75f, row[RVB_WIDTH] = 0.5f, row[RVB_DUCK] = 0, row[RVB_RELEASE] = 0.4f;
}
int16_t *m_sx_blob(fd_project *p, int s, int i) { return p->xblob[s % 3][i & (FD_NINS - 1)]; }
float *m_sx_vals(fd_project *p, int s, int i) { return s < 2 && i == 0 ? p->retp[s] : p->xp[s % 3][i & (FD_NINS - 1)]; }
void m_sx_chainify(fd_project *p, int s) { if (s >= 0 && s < 2) ret_chainify(p, s); }

/* ------------------------------------------------------------------ DRY/WET (docs/mockups/move-screen 35; docs/M0-AUDIT.md 233)
 * DELAY, REVERB and CHORUS once added their effect on top of the sound (MIX the effect's level: m^2 times 1.5625, the
 * chorus m^2 on a track), and a return's first place gave only the effect. Now their MIX is DRY/WET, a straight
 * crossfade, and a return's places are a track's. m_dw_convert brings a project from before over once, so it sounds
 * the same: a track's keeps its balance of sound to effect (it comes out (1 - w) as loud); a return's first place
 * goes fully wet and what it gave is carried into the return's level */
int m_dw_param(int kind) { return kind == IN_DELAY || kind == IN_REVERB ? 4 : kind == IN_CHORUS ? 2 : -1; }
/* DRY/WET: the sound at full to 50, fading out by 100; the effect rising to full by 50 (fx.c), full the old MIX 100's
 * (DELAY, REVERB) or the old MIX 100's on a track (CHORUS: m^2). So an old MIX m on a track is DRY/WET m^2 / 2: the sound
 * and the effect as loud as they were, level and balance (docs/M0-AUDIT.md 233) */
float m_dw_of_mix(int kind, float m) { (void)kind; return m <= 0 ? 0 : m >= 1 ? 0.5f : m * m * 0.5f; }
/* what a return's first place gave at MIX (or RETURN) m, over what the chain's gives fully wet: DELAY and REVERB m^2, the
 * CHORUS 1.5625 m^2 (on a return its effect was louder than on a track) */
static float dw_ret_ratio(int kind, float m) { return kind == IN_CHORUS ? m * m * 1.5625f : m * m; }
static int dw_crossfade(int kind) { return kind == IN_RESON || kind == IN_PITCH; }   /* (on a return these gave their effect times MIX) */
/* a return's first place, as it was: what it gave, over what it gives at full; and its values made a track's */
static float dw_ret(fd_project *p, int b, uint32_t *was_id, int *was_kind, int *lvl_param)
{
    const fd_dev *d;
    float r = 1;
    int i;
    *was_id = p->id_fx[b], *was_kind = p->ret_ins[b] ? p->ret_ins[b] : -1 - p->ret[b] % 3, *lvl_param = -1;
    if (p->rnone >> b & 1)
        return 1;
    if (!p->ret_ins[b]) {                               /* its own delay, reverb or chorus: the chain's, its values kept */
        static const int LVL[3] = { FX_DL_LEVEL, FX_RV_LEVEL, FX_CH_LEVEL };
        const float m = p->fx[LVL[p->ret[b] % 3]];
        *lvl_param = LVL[p->ret[b] % 3];
        ret_chainify(p, b);
        r = dw_ret_ratio(p->ret_ins[b], m);
        p->retp[b][m_dw_param(p->ret_ins[b])] = 1;
        memset(p->xblob[b][0], 0, sizeof p->xblob[b][0]);
        x_blob_init(p->ret_ins[b], p->xblob[b][0]);
        return r;
    }
    if (m_dw_param(p->ret_ins[b]) >= 0) {
        const float m = p->retp[b][m_dw_param(p->ret_ins[b])];
        *lvl_param = m_dw_param(p->ret_ins[b]);
        r = dw_ret_ratio(p->ret_ins[b], m);
        p->retp[b][*lvl_param] = 1;
        return r;
    }
    d = dev_insert(p->ret_ins[b]);
    for (i = 0; i < d->npar; i++)                       /* a MIX or WET: full, as the return made it play */
        if (d->par[i].id < FD_INSP && d->par[i].kind == K_CONT && (!strcmp(d->par[i].label, "MIX") || !strcmp(d->par[i].label, "WET"))) {
            if (dw_crossfade(p->ret_ins[b]))           /* RESONATOR, PITCH: it gave the effect times MIX */
                r = p->retp[b][d->par[i].id], *lvl_param = d->par[i].id, p->retp[b][d->par[i].id] = 1;
            else if (x_wet_full(p->ret_ins[b]))         /* the Elasticat effects: it played their MIX at full whatever it said */
                p->retp[b][d->par[i].id] = 1;
        }
    return r;
}
/* What one bringing over is doing, its own: each call of m_dw_convert has its own, so a project read or made on one thread
 * (a file parsed before it is taken, a scratch project for an effects rack) never meets another's (BETA-18-REVIEW C2, B4, 294) */
typedef struct {
    struct { uint32_t id; int kind, lp, bus; float k, lv; } r[2];     /* (an Elasticat effect's MIX or WET on a return did nothing there: what points at it goes; lv: its level before) */
    struct { uint32_t id; int kind; float m; } t[FD_NT * FD_NINS + 16 + FD_NINS];     /* (m: its MIX before; FD_NINS more: a kit's or chain's effects named by place, review 8) */
    int nt, gone;
} dw_ctx;
int g_dw_gone;                                          /* (the last bringing over's count, for the checks) */
static int dw_ref(dw_ctx *x, fd_project *p, uint32_t *inst, uint8_t *param, float *v, int nv)    /* 1: it is to go */
{
    int i, j;
    (void)p;
    for (i = 0; i < 2; i++)                             /* a return's first place */
        if (x->r[i].id && *inst == x->r[i].id) {
            if (x->r[i].kind > 0 && x_wet_full(x->r[i].kind)) {     /* an Elasticat effect's MIX or WET: it did nothing there, so it goes, and the project sounds the same */
                const fd_dev *d = dev_insert(x->r[i].kind);
                for (j = 0; j < d->npar; j++)
                    if (d->par[j].id == *param && d->par[j].kind == K_CONT && (!strcmp(d->par[j].label, "MIX") || !strcmp(d->par[j].label, "WET")))
                        return 1;
                return 0;
            }
            if (x->r[i].kind < 0 && *param != x->r[i].lp) {      /* its own kind's other values: their places in the chain's row */
                static const int BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE };
                const int kd = -1 - x->r[i].kind;
                *param = (uint8_t)(kd == 2 && *param >= FX_CH_VOICE ? 3 + *param - FX_CH_VOICE : *param - BASE[kd]);
                return 0;
            }
            if (*param == x->r[i].lp) {                 /* what it gave: the return's level, the nearest that sounds the same */
                for (j = 0; j < nv; j++) {
                    const int kd = x->r[i].kind < 0 ? (x->r[i].kind == -3 ? IN_CHORUS : IN_DELAY) : x->r[i].kind;
                    const float m = v[j], gl = m_dw_param(kd) >= 0 ? dw_ret_ratio(kd, m) : m;
                    v[j] = x->r[i].lv * sqrtf(gl);
                    v[j] = v[j] > 1 ? 1 : v[j] < 0 ? 0 : v[j];
                }
                *inst = SX_MIX_INST(i), *param = 0;
            }
            return 0;
        }
    for (i = 0; i < x->nt; i++)                        /* a track's (or a strip's further place's) DELAY, REVERB or CHORUS: its MIX to DRY/WET */
        if (*inst == x->t[i].id && *param == m_dw_param(x->t[i].kind)) {
            if (nv < 0) {                               /* -nv depths of a source (a modulator, the randomizer, the expression mapper), signed: each the change it made from where
                                                           the MIX stood, made again from where DRY/WET stands (review 8) */
                const float m = x->t[i].m;
                for (j = 0; j < -nv; j++) {
                    const float to = m + v[j] < 0 ? 0 : m + v[j] > 1 ? 1 : m + v[j];
                    v[j] = m_dw_of_mix(x->t[i].kind, to) - m_dw_of_mix(x->t[i].kind, m);
                }
                return 0;
            }
            for (j = 0; j < nv; j++)
                v[j] = m_dw_of_mix(x->t[i].kind, v[j]);
            return 0;
        }
    return 0;
}

/* the value a lock on strip s names (review 11): its MIX's (a level, a pan or DRIVE, GLUE, a mute: 0..1), or a value of the
 * effect in its place with that id. 0: none */
const fd_param *m_sx_param(const fd_project *p, int s, uint32_t inst, int param)
{
    static const fd_param MIXQ = { 0, "Mix", "MIX", K_CONT, 0, 1, 0, 0, 0, 0, 0, 0 };
    int pl;
    s %= 3;
    if (inst == SX_MIX_INST(s))
        return param >= 0 && param < 3 && (s < 2 ? param < 2 : 1) ? &MIXQ : 0;     /* (a return's level and pan, the master's level, DRIVE and GLUE; a mute is no lock: the owner, 265) */
    for (pl = 0; pl < FD_NINS; pl++)
        if (inst && (s < 2 && pl == 0 ? p->id_fx[s] : p->xid[s][pl]) == inst) {
            const int kind = s < 2 && pl == 0 ? p->ret_ins[s] : p->xk[s][pl];
            const fd_dev *d = kind ? dev_insert(kind) : 0;
            return d ? dev_param(d, param) : 0;
        }
    return 0;
}
float m_lock_clamp(const fd_param *pr, float v)        /* a lock's value held to what its value may be, as locks_fix holds a track's */
{
    if (!(v == v))
        v = pr->def;
    return pr->kind == K_CONT ? (v < 0 ? 0 : v > 1 ? 1 : v) : v < pr->min ? pr->min : v > pr->max ? pr->max : v;
}

void m_dw_convert(fd_project *p)
{
    static const dw_ctx none;
    dw_ctx x0 = none, *x = &x0;                         /* (its own, on this call's stack: 294) */
    int t, i, c, b;
    for (t = 0; t < FD_NT; t++)
        for (i = 0; i < FD_NINS; i++)
            if (m_dw_param(p->t[t].ins[i]) >= 0) {
                fd_track *k = &p->t[t];
                x->t[x->nt].id = k->id_ins[i], x->t[x->nt].m = k->insp[i][m_dw_param(k->ins[i])], x->t[x->nt++].kind = k->ins[i];
                if (t == 0)                             /* (a kit's or a chain's maps name its effects by place: review 8) */
                    x->t[x->nt] = x->t[x->nt - 1], x->t[x->nt++].id = FD_MAP_PLACE | 2u << 8 | (uint32_t)i;
                k->insp[i][m_dw_param(k->ins[i])] = m_dw_of_mix(k->ins[i], k->insp[i][m_dw_param(k->ins[i])]);
            }
    for (b = 0; b < 3; b++)                             /* the strips' further places played as a track's (227) */
        for (i = b < 2 ? 1 : 0; i < FD_NINS; i++)
            if (m_dw_param(p->xk[b][i]) >= 0) {
                x->t[x->nt].id = p->xid[b][i], x->t[x->nt].m = p->xp[b][i][m_dw_param(p->xk[b][i])], x->t[x->nt++].kind = p->xk[b][i];
                p->xp[b][i][m_dw_param(p->xk[b][i])] = m_dw_of_mix(p->xk[b][i], p->xp[b][i][m_dw_param(p->xk[b][i])]);
            }
    for (b = 0; b < 2; b++) {
        uint32_t id;
        int kind, lp;
        const float r = dw_ret(p, b, &id, &kind, &lp);
        x->r[b].id = id, x->r[b].kind = kind, x->r[b].lp = lp, x->r[b].bus = b;
        x->r[b].k = r, x->r[b].lv = p->rlv[b];
        p->rlv[b] = p->rlv[b] * sqrtf(r);               /* (the returns' law is the square of the level: what it gave, carried in) */
        p->rlv[b] = p->rlv[b] > 1 ? 1 : p->rlv[b];
    }
    for (t = 0; t < FD_NT + 3; t++) {                   /* what points at those values: the clips' locks and lanes, the tracks' maps */
        fd_clip *cl = t < FD_NT ? p->t[t].clip : p->sclip[t - FD_NT];
        const int nc = FD_NCA;                          /* (a strip's timeline's own clips too: 515) */
        for (c = 0; c < nc; c++) {
            for (i = cl[c].nl - 1; i >= 0; i--)
                if (dw_ref(x, p, &cl[c].l[i].inst, &cl[c].l[i].param, &cl[c].l[i].v, 1))
                    memmove(&cl[c].l[i], &cl[c].l[i + 1], (size_t)(cl[c].nl - i - 1) * sizeof cl[c].l[0]), cl[c].nl--, x->gone++;
            for (i = cl[c].nlm - 1; i >= 0; i--) {
                float none = 0;
                if (dw_ref(x, p, &cl[c].lm[i].inst, &cl[c].lm[i].param, &none, 0))
                    memmove(&cl[c].lm[i], &cl[c].lm[i + 1], (size_t)(cl[c].nlm - i - 1) * sizeof cl[c].lm[0]), cl[c].nlm--;
            }
        }
        if (t < FD_NT)
            for (i = p->t[t].nmap - 1; i >= 0; i--) {
                float ab[2] = { p->t[t].map[i].a, p->t[t].map[i].b };
                const int depth = p->t[t].map[i].layer != ML_MAC;      /* (a macro's ends are values; the others' a is a signed depth: review 8) */
                if (dw_ref(x, p, &p->t[t].map[i].inst, &p->t[t].map[i].param, ab, depth ? -1 : 2)) {
                    memmove(&p->t[t].map[i], &p->t[t].map[i + 1], (size_t)(p->t[t].nmap - i - 1) * sizeof p->t[t].map[0]), p->t[t].nmap--, x->gone++;
                    continue;
                }
                p->t[t].map[i].a = ab[0];
                if (!depth)
                    p->t[t].map[i].b = ab[1];
            }
    }
    g_dw_gone = x->gone;
}

static int sx_get(fd_project *p, int s, sx_place *L)
{
    const int n = m_sx_n(p, s);
    int i;
    if (s < 2 && n)
        ret_chainify(p, s);
    for (i = 0; i < n; i++) {
        L[i].off = m_sx_off(p, s, i);
        if (s < 2 && i == 0)
            L[i].kind = p->ret_ins[s], L[i].id = p->id_fx[s], memcpy(L[i].v, p->retp[s], sizeof L[i].v);
        else
            L[i].kind = p->xk[s][i], L[i].id = p->xid[s][i], memcpy(L[i].v, p->xp[s][i], sizeof L[i].v);
        memcpy(L[i].b, p->xblob[s][i], sizeof L[i].b);
    }
    return n;
}
static void sx_put(fd_project *p, int s, const sx_place *L, int n)
{
    int i;
    p->xoff = (uint16_t)(p->xoff & ~(15u << (s * 4)));
    for (i = 0; i < FD_NINS; i++) {
        if (!(s < 2 && i == 0))
            p->xk[s][i] = 0, p->xid[s][i] = 0, memset(p->xp[s][i], 0, sizeof p->xp[s][i]);
        memset(p->xblob[s][i], 0, sizeof p->xblob[s][i]);
    }
    for (i = 0; i < n; i++)
        memcpy(p->xblob[s][i], L[i].b, sizeof L[i].b);
    if (s < 2) {
        if (n == 0)
            p->rnone = (uint8_t)(p->rnone | 1u << s);
        else
            p->rnone = (uint8_t)(p->rnone & ~(1u << s)), p->ret_ins[s] = (uint8_t)L[0].kind, p->id_fx[s] = L[0].id, memcpy(p->retp[s], L[0].v, sizeof p->retp[s]);
    }
    for (i = s < 2 ? 1 : 0; i < n; i++)
        p->xk[s][i] = (uint8_t)L[i].kind, p->xid[s][i] = L[i].id, memcpy(p->xp[s][i], L[i].v, sizeof p->xp[s][i]);
    for (i = 0; i < n; i++)
        if (L[i].off)
            p->xoff = (uint16_t)(p->xoff | 1u << (s * 4 + i));
}
/* a return made a copy of the other whole, as a track is of another (FC_TRACK_COPY, docs/M0-AUDIT.md 276): its effects with
 * their values, data and switches, its MIX (level, pan, mute), its macros, mappings and modulators, and its clips. Its
 * devices are its own: each is given a new id, and the clips' locks, their lanes' ways of playing and the mappings follow
 * them. Returns how many ids were followed */
int m_sx_copy(fd_project *p, int from, int to)
{
    sx_place L[FD_NINS];
    uint32_t was[FD_NINS + FD_NMOD + 1], now[FD_NINS + FD_NMOD + 1];
    int n, i, j, c, nw = 0;
    if (from < 0 || from > 1 || to < 0 || to > 1 || from == to)
        return -1;
    n = sx_get(p, from, L);
    for (i = 0; i < n; i++)
        was[nw++] = L[i].id, L[i].id = 0;
    sx_put(p, to, L, n);
    p->sxm[to] = p->sxm[from];
    for (j = 0; j < FD_NMOD; j++)
        was[nw++] = p->sxm[to].id_mod[j], p->sxm[to].id_mod[j] = 0;
    was[nw++] = SX_MIX_INST(from);
    m_ids_fix(p);
    n = sx_get(p, to, L), nw = 0;
    for (i = 0; i < n; i++)
        now[nw++] = L[i].id;
    for (j = 0; j < FD_NMOD; j++)
        now[nw++] = p->sxm[to].id_mod[j];
    now[nw++] = SX_MIX_INST(to);
    p->rlv[to] = p->rlv[from], p->rpn[to] = p->rpn[from];
    p->rmute = (uint8_t)((p->rmute & ~(1u << to)) | ((p->rmute >> from & 1u) << to));
    p->stl[to] = p->stl[from];                          /* (its timeline and its own clips, as a track copied: 515) */
    for (c = 0; c < FD_NCA; c++) {
        fd_clip *cl = &p->sclip[to][c];
        *cl = p->sclip[from][c];
        for (i = 0; i < cl->nl; i++)
            for (j = 0; j < nw; j++)
                if (was[j] && cl->l[i].inst == was[j]) {
                    cl->l[i].inst = now[j];
                    break;
                }
        for (i = 0; i < cl->nlm; i++)
            for (j = 0; j < nw; j++)
                if (was[j] && cl->lm[i].inst == was[j]) {
                    cl->lm[i].inst = now[j];
                    break;
                }
    }
    for (i = 0; i < p->stl[to].nal; i++)               /* its timeline's lanes of its effects follow them (516) */
        for (j = 0; j < nw; j++)
            if (was[j] && p->stl[to].al[i].inst == was[j]) {
                p->stl[to].al[i].inst = now[j];
                break;
            }
    p->ssel[to] = p->ssel[from];
    for (i = 0; i < p->sxm[to].nmap; i++)
        for (j = 0; j < nw; j++)
            if (was[j] && p->sxm[to].map[i].inst == was[j]) {
                p->sxm[to].map[i].inst = now[j];
                break;
            }
    return nw;
}
/* An effects rack (docs/M0-AUDIT.md 281) is written and read as a track's: strip s's effects as a track's effects, with their
 * values, data, switches and ids, and its macros, modulators and mappings as the track's (the ids the same, so a mapping
 * still names its device) */
void m_sx_as_track(fd_project *p, int s, fd_track *out)
{
    sx_place L[FD_NINS];
    const int n = sx_get(p, s, L);
    int i;
    memset(out->ins, 0, sizeof out->ins), memset(out->id_ins, 0, sizeof out->id_ins);
    out->off = (uint8_t)(out->off & ~(15u * OFF_INS));
    for (i = 0; i < n; i++) {
        out->ins[i] = (uint8_t)L[i].kind, out->id_ins[i] = L[i].id;
        memcpy(out->insp[i], L[i].v, sizeof out->insp[i]), memcpy(out->iblob[i], L[i].b, sizeof out->iblob[i]);
        if (L[i].off)
            out->off = (uint8_t)(out->off | OFF_INS << i);
    }
    out->mm = p->sxm[s];
}
/* .. and loaded on strip s: the rack's effects in place of its own, new devices here (their ids 0 until m_ids_fix), and the
 * rack's macros and modulators in place of its own, their mappings left to the caller. Returns how many effects */
int m_sx_from_track(fd_project *p, int s, const fd_track *rk)
{
    sx_place L[FD_NINS];
    int i, n = 0, j;
    for (i = 0; i < FD_NINS; i++)
        if (rk->ins[i] != IN_NONE) {
            L[n].kind = rk->ins[i], L[n].id = 0, L[n].off = (rk->off >> i & OFF_INS) != 0;
            memcpy(L[n].v, rk->insp[i], sizeof L[n].v), memcpy(L[n].b, rk->iblob[i], sizeof L[n].b);
            n++;
        }
    sx_put(p, s, L, n);
    p->sxm[s].nmac = rk->nmac, memcpy(p->sxm[s].mac, rk->mac, sizeof rk->mac), memcpy(p->sxm[s].macname, rk->macname, sizeof rk->macname);
    memcpy(p->sxm[s].mod, rk->mod, sizeof rk->mod), memcpy(p->sxm[s].modp, rk->modp, sizeof rk->modp), p->sxm[s].modoff = rk->modoff;
    for (j = 0; j < FD_NMOD; j++)
        p->sxm[s].id_mod[j] = 0;
    p->sxm[s].nmap = 0;
    return n;
}
/* the id strip s's effect at place i has, 0 for none (an effects rack's mappings find their devices by it) */
uint32_t m_sx_id(fd_project *p, int s, int i)
{
    sx_place L[FD_NINS];
    const int n = sx_get(p, s, L);
    return i >= 0 && i < n ? L[i].id : 0;
}
/* a new effect's first values; on a return all of it wet, as m_return_set gives one */
static void sx_fresh(int s, int kind, float *v)
{
    const fd_dev *d = dev_insert(kind);
    int i;
    memset(v, 0, sizeof(float) * FD_INSP);
    dev_defaults(d, v, FD_INSP);
    if (s < 2)                                          /* on a return, in any of its places: fully wet (233) */
        for (i = 0; i < d->npar; i++)
            if (d->par[i].id < FD_INSP && d->par[i].kind == K_CONT && (!strcmp(d->par[i].label, "MIX") || !strcmp(d->par[i].label, "WET") || !strcmp(d->par[i].label, "DRY/WET")))
                v[d->par[i].id] = 1.0f;
}
int m_sx_add(fd_project *p, int s, int kind)
{
    sx_place L[FD_NINS];
    int n;
    if (s < 0 || s > 2 || kind <= IN_NONE || kind > 255 || !r_type_ins(kind))
        return 0;
    n = sx_get(p, s, L);
    if (n >= FD_NINS)
        return 0;
    L[n].kind = kind, L[n].id = 0, L[n].off = 0;
    memset(L[n].b, 0, sizeof L[n].b);
    x_blob_init(kind, L[n].b);                          /* its numbers beside its values, as a new one on a track has them (EQ 8's bands, 232) */
    sx_fresh(s, kind, L[n].v);                          /* (on a return fully wet in any place, as every place passes its sound alike: 233) */
    sx_put(p, s, L, n + 1);
    m_ids_fix(p);
    return 1;
}
int m_sx_del(fd_project *p, int s, int i)
{
    sx_place L[FD_NINS];
    int n = sx_get(p, s, L), j;
    if (i < 0 || i >= n)
        return 0;
    for (j = i; j + 1 < n; j++)
        L[j] = L[j + 1];
    sx_put(p, s, L, n - 1);
    return 1;
}
int m_sx_move(fd_project *p, int s, int from, int to)
{
    sx_place L[FD_NINS], m;
    int n = sx_get(p, s, L), j;
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return 0;
    m = L[from];
    if (from < to) for (j = from; j < to; j++) L[j] = L[j + 1];
    else for (j = from; j > to; j--) L[j] = L[j - 1];
    L[to] = m;
    sx_put(p, s, L, n);
    return 1;
}

void m_track_init(fd_track *t, int idx, int type)
{
    static const char *const SYN_NAME[4] = { "BASS", "LEAD", "PAD", "PLUCK" };
    int i;
    memset(t, 0, sizeof *t);
    t->type = (uint8_t)type;
    t->dev_sel = 1;
    t->seq = type == TY_AUDIO ? SQ_AUDIO : type == TY_KIT ? SQ_LANES : SQ_STEP;     /* LANES is the same as STEP until a lane is given a length, rate or direction of its own */
    dev_defaults(dev_tumble(), t->seqp, TB_NP);         /* TUMBLE's shape, for when it is chosen */
    t->level = 0.72f, t->pan = 0.5f, t->send[0] = t->send[1] = 0;
    t->layout = LY_INKEY, t->brange = 2;
    t->nal = 0;                                         /* its lanes on the timeline: none until one is added (516) */
    /* as Live's: a track with notes hears MIDI from every device and channel while it is chosen (its monitor AUTO), and
     * takes no sound from outside until one is chosen for it; an audio track takes the input, heard only when asked */
    t->mon = type == TY_AUDIO ? MON_OFF : MON_AUTO, t->afrom = type == TY_AUDIO ? 0 : AF_NONE;
    t->oct = type == TY_SYNTH && idx % 4 == 1 ? 0 : 1;
    memcpy(t->synth, SYN_INIT[idx % 4 == 1 ? 0 : idx % 4 == 2 ? 1 : idx % 4 == 3 ? 3 : 2], sizeof SYN_INIT[0]);
    if (type == TY_AUDIO)
        memset(t->synth, 0, sizeof t->synth), dev_defaults(dev_loop(), t->synth, FD_NSYNV);
    snprintf(t->name, sizeof t->name, "%s", type == TY_KIT ? "KIT" : type == TY_SAMPLER ? "KEYS" : type == TY_AUDIO ? "AUDIO"
             : SYN_NAME[idx % 4 == 1 ? 0 : idx % 4 == 2 ? 1 : idx % 4 == 3 ? 3 : 2]);
    if (type == TY_EMPTY)
        snprintf(t->name, sizeof t->name, "TRACK %d", idx + 1);
    t->preset = (uint8_t)(idx % 4 == 1 ? 0 : idx % 4 == 2 ? 1 : idx % 4 == 3 ? 3 : 2);
    for (i = FD_NPAD; i < FD_NSLOT; i++)                /* the places its pads' further layers go: nobody's yet */
        m_pad_clear(&t->slot[i]);
    for (i = 0; i < FD_NPAD; i++) {
        memcpy(t->slot[i].p, SM_DEF, sizeof SM_DEF);
        m_strip_new(t->slot[i].strip);
        lay_new(t->slot[i].lay);
        memcpy(t->slot[i].d, DR_INIT[i % NDRUM], sizeof t->slot[i].d);
        if (i < 16 && type != TY_EMPTY)                 /* a kit's first bank has the starter sounds; its second is empty until something is put there */
            snprintf(t->slot[i].path, sizeof t->slot[i].path, "builtin:%d", type == TY_KIT ? i : 16);
        if (type == TY_SAMPLER)
            t->slot[i].p[SM_MODE] = 1, t->slot[i].p[SM_DEC] = 0.6f * SM_K_DR, t->slot[i].p[SM_REL] = 0.6f * SM_K_DR;
    }
    t->nmac = 8;                                        /* a track's macros, as many as a rack shows at first */
    m_trig_default(&t->deftrig);
    t->deflen = FD_SUB;
    for (i = 0; i < FD_NCA; i++)
        m_clip_init(&t->clip[i]);
    t->clip[0].used = 1;
}

int m_track_type(fd_track *t, int idx, int type)
{
    int i;
    if (type < 0 || type >= TY_N || t->type == type)
        return 0;
    if (type == TY_KIT || t->type == TY_KIT)
        t->layout = 0;                                  /* a kit's pad layouts are its own: neither kind keeps the other's */
    t->dname[0] = 0;                                    /* another instrument: what the last one held has no name here */
    t->type = (uint8_t)type;
    t->seq = type == TY_AUDIO ? SQ_AUDIO : type == TY_KIT ? SQ_LANES : SQ_STEP;
    t->id_seq = t->id_src = 0;                          /* other devices than the ones it had: new ids (m_ids_fix) */
    t->off &= (uint8_t)~(OFF_SEQ | OFF_SOUND);
    memset(t->lay, 0, sizeof t->lay), t->lay_sel = 0;   /* a pad's further layers were the kit's: neither kind keeps them */
    for (i = FD_NPAD; i < FD_NSLOT; i++)
        m_pad_clear(&t->slot[i]);
    for (i = 0; i < FD_NPAD; i++)
        lay_new(t->slot[i].lay);
    if (type == TY_SYNTH)
        m_engine_set(t, EN_SUB, 0);
    else if (type == TY_AUDIO) {
        memset(t->synth, 0, sizeof t->synth), dev_defaults(dev_loop(), t->synth, FD_NSYNV);
        if (t->afrom == AF_NONE && t->mon == MON_AUTO)   /* (a track that had notes, as it was made: an audio track's own way) */
            t->afrom = 0, t->mon = MON_OFF, t->ain = 0;
        memset(t->mfx, 0, sizeof t->mfx), memset(t->id_mfx, 0, sizeof t->id_mfx), t->moff = 0;     /* an audio track has no notes: no MIDI effects (docs/DEVICES-PLAN.md 1.1) */
    }
    for (i = 0; i < FD_NPAD && (type == TY_KIT || type == TY_SAMPLER); i++) {  /* the starter sounds, as a new track of that kind has; a kit's second bank empty */
        if (i < 16) snprintf(t->slot[i].path, sizeof t->slot[i].path, "builtin:%d", type == TY_KIT ? i : 16);
        else t->slot[i].path[0] = 0, t->slot[i].id = t->slot[i].sid = 0, m_strip_new(t->slot[i].strip);
        t->slot[i].src = SRC_SAMPLE;
        t->slot[i].p[SM_MODE] = type == TY_SAMPLER, t->slot[i].p[SM_DEC] = type == TY_SAMPLER ? 0.6f * SM_K_DR : SM_DEF[SM_DEC], t->slot[i].p[SM_REL] = type == TY_SAMPLER ? 0.6f * SM_K_DR : SM_DEF[SM_REL];
    }
    for (i = 0; i < FD_NPAD && type == TY_EMPTY; i++)   /* no instrument: it names no sounds */
        t->slot[i].path[0] = 0, t->slot[i].id = t->slot[i].sid = 0, t->slot[i].src = SRC_SAMPLE;
    snprintf(t->name, sizeof t->name, "%s", type == TY_SAMPLER ? "KEYS" : FD_TYPE_NAME[type]);
    if (type == TY_EMPTY)
        snprintf(t->name, sizeof t->name, "TRACK %d", idx + 1);
    return 1;
}

/* Instance ids. Whatever makes a device (a new project, an effect added, an instrument or a pad's device swapped)
 * leaves its id at 0; this gives each such device the project's next id, always in the same order, so the same
 * commands make the same ids. An id is never given twice in a project. */
static uint32_t new_id(fd_project *p) { return p->next_id < 1 ? (p->next_id = 2, 1u) : p->next_id++; }
void m_ids_fix(fd_project *p)
{
    int t, i;
    for (t = 0; t < FD_NT; t++) {
        fd_track *k = &p->t[t];
        if (k->type == TY_AUDIO) k->seq = SQ_AUDIO, k->id_seq = 0;      /* an audio track has no sequencer device */
        else if (k->seq == SQ_AUDIO) k->seq = SQ_STEP;
        if (!k->id_seq && k->type != TY_AUDIO) k->id_seq = new_id(p);
        if (k->type == TY_EMPTY) k->id_src = 0;         /* no instrument: no device there */
        else if (!k->id_src) k->id_src = new_id(p);
        for (i = 0; i < FD_NPAD && k->type == TY_KIT; i++) {
            if (!m_pad_listed(k, i))                    /* an empty pad of the second bank is no device, and has no id */
                continue;
            if (!k->slot[i].id) k->slot[i].id = new_id(p);
            if (!k->slot[i].sid) k->slot[i].sid = new_id(p);
        }
        for (i = 0; i < FD_NPAD && k->type == TY_KIT; i++) {   /* its pads' further layers, pad by pad in their order */
            int j;
            for (j = 1; j < m_lay_n(k, i); j++)
                if (!k->slot[k->lay[i][j - 1] & (FD_NSLOT - 1)].id) k->slot[k->lay[i][j - 1] & (FD_NSLOT - 1)].id = new_id(p);
        }
        for (i = 0; i < FD_NINS; i++) {
            if (k->ins[i] == IN_NONE) k->id_ins[i] = 0;
            else if (!k->id_ins[i]) k->id_ins[i] = new_id(p);
        }
        for (i = 0; i < FD_NMFX; i++) {
            if (k->mfx[i] == MZ_NONE) k->id_mfx[i] = 0;
            else if (!k->id_mfx[i]) k->id_mfx[i] = new_id(p);
        }
        for (i = 0; i < FD_NMOD; i++) {
            if (k->mod[i] == MO_NONE) k->id_mod[i] = 0;
            else if (!k->id_mod[i]) k->id_mod[i] = new_id(p);
        }
        if (!k->id_mix) k->id_mix = new_id(p);
    }
    for (i = 0; i < 4; i++)
        if (i != 2 && !p->id_fx[i]) p->id_fx[i] = new_id(p);       /* return A, return B, the master */
    for (i = 0; i < 12; i++) {                          /* the strips' further places (docs/M0-AUDIT.md 227) */
        uint32_t *id = &p->xid[i / 4][i % 4];
        if (!p->xk[i / 4][i % 4]) *id = 0;
        else if (!*id) *id = new_id(p);
    }
    for (i = 0; i < 3 * FD_NMOD; i++) {                 /* the strips' modulators (248) */
        fd_mm *m = &p->sxm[i / FD_NMOD];
        if (m->mod[i % FD_NMOD] == MO_NONE) m->id_mod[i % FD_NMOD] = 0;
        else if (!m->id_mod[i % FD_NMOD]) m->id_mod[i % FD_NMOD] = new_id(p);
    }
}

/* ------------------------------------------------------------------ mappings (core.h, docs/M0-AUDIT.md 80) */
const char *const FD_XS_NAME[XS_N] = { "VELOCITY", "PITCH BEND", "MOD WHEEL", "PRESSURE" };

int mm_map_find(const fd_mm *t, uint32_t inst, int param, int layer)
{
    int i;
    for (i = 0; i < t->nmap; i++)
        if (t->map[i].inst == inst && t->map[i].param == param && t->map[i].layer == layer)
            return i;
    return -1;
}
int mm_map_find_mod(const fd_mm *t, uint32_t inst, int param, int src)
{
    int i;
    for (i = 0; i < t->nmap; i++)
        if (t->map[i].inst == inst && t->map[i].param == param && t->map[i].layer == ML_MOD && t->map[i].src == src)
            return i;
    return -1;
}

int m_map_stays(const fd_track *t, uint32_t inst)     /* is it of a device a kit or a chain loaded does not replace: the mix, a MIDI effect, a modulator */
{
    int i;
    if (inst && inst == t->id_mix)
        return 1;
    for (i = 0; i < FD_NMFX; i++)
        if (inst && inst == t->id_mfx[i])
            return 1;
    for (i = 0; i < FD_NMOD; i++)
        if (inst && inst == t->id_mod[i])
            return 1;
    return 0;
}
/* a device of the track that no note carries: an effect, a MIDI effect, the mix, a modulator, a kit pad's routing. RANDOM and EXPRESSION
 * reach these as the modulators do (docs/DEVICES-PLAN.md 1.2, review B6), read once a block, where an instrument or a
 * pad has them with each note */
int m_map_far(const fd_track *k, uint32_t inst)
{
    int i;
    if (!inst)
        return 0;
    if (inst == k->id_mix)
        return 1;
    for (i = 0; i < FD_NINS; i++)
        if (k->id_ins[i] == inst)
            return 1;
    for (i = 0; i < FD_NMFX; i++)
        if (k->id_mfx[i] == inst)
            return 1;
    for (i = 0; i < FD_NMOD; i++)
        if (k->id_mod[i] == inst)
            return 1;
    for (i = 0; i < FD_NPAD && k->type == TY_KIT; i++)  /* (a kit pad's routing) */
        if (k->slot[i].sid == inst)
            return 1;
    return 0;
}
/* a track's or a strip's mappings, macros and modulators: t 0..7 a track, FD_NT + s a strip (part 37; docs/M0-AUDIT.md 248) */
fd_mm *m_mm(fd_project *p, int t) { return t >= FD_NT ? &p->sxm[(t - FD_NT) % 3] : &p->t[t < 0 ? 0 : t].mm; }
/* a value that works on its own steps only: BRACKISH's ON HIT, and BAD RECEPTION's. A lane that plays by itself puts its value again on every step, which would
 * throw the dice on every one; so its lane is always a step's own (LANE_TRIG), and no timeline's lane and no macro holds it (docs/M0-AUDIT.md 751) */
const char *const M_OWN_STEPS = "ON HIT works on its own steps only";
int m_own_steps(const fd_project *p, int t, uint32_t inst, int param)
{
    return inst && t >= 0 && t < FD_NT && p->t[t].id_src == inst && p->t[t].type == TY_SYNTH && ((param == BK_ONHIT && p->t[t].engine == EN_BRACKISH) || (param == RX_ONHIT && p->t[t].engine == EN_BADREC));
}
const char *const M_MAP_MAC_REACH = "A macro reaches the instrument, its pads, the effects, the MIDI effects, the mix and the modulators";
const char *m_map_why(fd_project *p, int t, uint32_t inst, int param, int layer, int src)
{
    const fd_track *k = t < FD_NT ? &p->t[t] : 0;      /* (a strip has no track: what is a track's alone is not asked of it) */
    const fd_mm *mm = m_mm(p, t);
    const fd_param *q;
    fd_inst in;
    if (layer < 0 || layer >= ML_N)
        return "No such kind of mapping";
    if (!k && layer == ML_EXP)
        return "A return or the master has no expression: nothing plays it";
    if (src < 0 || src >= (layer == ML_RND ? FD_NRND : layer == ML_EXP ? XS_N : layer == ML_MOD ? mm_mod_n(mm) : mm->nmac))
        return layer == ML_MOD ? "No modulator in that slot" : "No such source";
    if (!r_find(p, t, inst, &in))
        return "That device is no longer there";
    if (layer == ML_MOD) {                              /* a modulator (docs/DEVICES-PLAN.md 1.2): any value that turns smoothly on the track, but the sequencer's */
        int i, n = 0;
        if (in.role == RL_SEQ || (!in.p && in.role != RL_SMIX))
            return "A modulator reaches the instrument, its pads, the effects, the MIDI effects, the mix and other modulators";
        if (k && in.role == RL_SRC && k->type == TY_AUDIO)
            return "A modulator does not reach an audio track's player: its effects and its mix it does";
        if ((in.role == RL_MOD || in.role == RL_SMOD) && in.at % 8 <= src)
            return in.at % 8 == src ? "A modulator cannot move itself" : "A modulator is moved only by one above it";
        for (i = 0; i < mm->nmap; i++)
            n += mm->map[i].layer == ML_MOD && mm->map[i].inst == inst && mm->map[i].param == param && mm->map[i].src != src;
        if (n >= 4)
            return "That value has four modulators on it already";
    } else if (layer == ML_MAC) {                              /* a macro: anything on the track but its sequencer (docs/DEVICES-PLAN.md 1.3) */
        if (k && k->type == TY_EMPTY)
            return "An empty track has no macros";
        if ((!in.p && in.role != RL_SMIX) || in.role == RL_SEQ)
            return M_MAP_MAC_REACH;
    } else if (!k) {                                    /* a strip's RANDOM: its effects, its MIX, its modulators (248) */
        if (param == MP_VEL || param == MP_TIME)
            return "How hard and how late are a note's: a return and the master play none";
    } else if (in.role != RL_PAD && !(in.role == RL_SRC && in.p && k->type != TY_AUDIO)) {   /* RANDOM and EXPRESSION: the instrument, and what a modulator reaches besides (review B6) */
        if (!in.p || (in.role != RL_INS && in.role != RL_MIX && in.role != RL_MFX && in.role != RL_MOD && in.role != RL_STRIP))
            return layer == ML_RND ? "A random source reaches the instrument, its pads, the effects, the MIDI effects, the mix and the modulators"
                                   : "The hand reaches the instrument, its pads, the effects, the MIDI effects, the mix and the modulators";
        if (layer == ML_RND && (param == MP_VEL || param == MP_TIME))
            return "How hard and how late are a note's: only an instrument has those";
    }
    if (layer == ML_RND && (param == MP_VEL || param == MP_TIME))
        return 0;                                       /* a note's own: how hard, how late */
    q = dev_param(in.ty->dev, param);
    if (!q || q->id >= in.np)
        return "No such value on that device";
    if (q->kind != K_CONT && layer != ML_MAC)          /* a macro takes a stepped value too, step by step, as Live's do (7.4) */
        return "Only a value that turns smoothly can be mapped";
    if (m_own_steps(p, t, inst, param))
        return M_OWN_STEPS;
    if (q->kind != K_CONT && !(q->max > q->min))
        return "That value has only one setting";
    return 0;
}
/* a macro's MIN and MAX are kept as 0..1 of the value's own range: a stepped value as its nearest step (7.4) */
float m_par_norm(const fd_param *q, float stored)
{
    return !q || q->kind == K_CONT || !(q->max > q->min) ? stored : (stored - q->min) / (q->max - q->min);
}
float m_par_stored(const fd_param *q, float n)
{
    n = n < 0 ? 0 : n > 1 ? 1 : n;
    return !q || q->kind == K_CONT || !(q->max > q->min) ? n : q->min + roundf(n * (q->max - q->min));
}

void mm_map_del(fd_mm *t, int i)
{
    if (i < 0 || i >= t->nmap)
        return;
    memmove(&t->map[i], &t->map[i + 1], sizeof t->map[0] * (size_t)(t->nmap - 1 - i));
    t->nmap--;
}

void m_map_prune(fd_project *p, int t)
{
    fd_mm *k = m_mm(p, t);
    fd_inst list[FD_NINST];
    const int n = r_list(p, t, list, FD_NINST);
    int i, j;
    for (i = k->nmap - 1; i >= 0; i--) {
        for (j = 0; j < n && list[j].id != k->map[i].inst; j++)
            ;
        if (j == n || (k->map[i].layer == ML_MAC && k->map[i].src >= k->nmac))
            mm_map_del(k, i);
    }
}

int m_map_put(fd_project *p, int t, uint32_t inst, int param, int layer, int src)
{
    fd_mm *k = m_mm(p, t);
    int i = layer == ML_MOD ? mm_map_find_mod(k, inst, param, src) : mm_map_find(k, inst, param, layer);
    fd_map *m;
    if (i < 0) {
        if (k->nmap >= FD_NMAP)
            m_map_prune(p, t);
        if (k->nmap >= FD_NMAP)
            return -1;
        i = k->nmap++;
        m = &k->map[i];
        memset(m, 0, sizeof *m);
        m->inst = inst, m->param = (uint8_t)param, m->layer = (uint8_t)layer;
    }
    k->map[i].src = (uint8_t)src;
    return i;
}

const fd_map *mm_map_held(const fd_mm *t, uint32_t inst, int param)
{
    const int i = mm_map_find(t, inst, param, ML_MAC);
    return i >= 0 && !(t->map[i].flags & MF_OFF) && t->map[i].src < t->nmac ? &t->map[i] : 0;
}
const fd_map *m_map_held(const fd_track *t, uint32_t inst, int param)
{
    return t->type != TY_EMPTY ? mm_map_held(&t->mm, inst, param) : 0;     /* (every track has macros: docs/DEVICES-PLAN.md 1.3) */
}

void m_mac_apply(fd_project *p, int t, int macro)
{
    const fd_mm *k = m_mm(p, t);
    fd_inst list[FD_NINST];
    const int n = t >= FD_NT || p->t[t].type != TY_EMPTY ? r_list(p, t, list, FD_NINST) : 0;
    int i, j;
    for (i = 0; i < k->nmap && n; i++) {
        const fd_map *m = &k->map[i];
        if (m->layer != ML_MAC || (m->flags & MF_OFF) || m->src >= k->nmac || (macro >= 0 && m->src != macro))
            continue;
        for (j = 0; j < n; j++)
            if (list[j].id == m->inst && (list[j].p || list[j].role == RL_SMIX) && m->param < list[j].np) {
                const float v = m_par_stored(dev_param(list[j].ty->dev, m->param), m->a + (m->b - m->a) * k->mac[m->src]);
                if (list[j].p)
                    list[j].p[m->param] = v;
                else if (p == &P)                       /* a strip's MIX: its values are not one row (248) */
                    dev_set(0, DV_SMIX0 + list[j].at, m->param, v);
                break;
            }
    }
}

const char *m_mac_name(const fd_track *t, int i, char buf[12]) { return mm_mac_name(&t->mm, i, buf); }
const char *mm_mac_name(const fd_mm *t, int i, char buf[12])
{
    if (i >= 0 && i < FD_NMAC && t->macname[i][0])
        return t->macname[i];
    snprintf(buf, 12, "MACRO %d", i + 1);
    return buf;
}

void m_map_copy(fd_project *p, int t, uint32_t from, uint32_t to)
{
    fd_mm *k = m_mm(p, t);
    const int n = k->nmap;
    int i;
    if (!from || !to || from == to)
        return;
    for (i = 0; i < n; i++)
        if (k->map[i].inst == from) {
            const int j = m_map_put(p, t, to, k->map[i].param, k->map[i].layer, k->map[i].src);
            if (j >= 0)
                k->map[j].flags = k->map[i].flags, k->map[j].a = k->map[i].a, k->map[j].b = k->map[i].b;
        }
}

/* ------------------------------------------------------------------ routes (core.h) */
const char *m_route_why(const fd_project *p, int from, int to)
{
    static char why[64];
    const int ft = from / 4, fk = from % 4, tt = to / 4, tk = to % 4;
    int t, guard;
    if (from == PT_MIDI_IN || from == PT_AUDIO_IN) {    /* from outside the engine: notes into a track's notes, sound into a track's sound */
        if (to < 0 || to >= PT_MASTER || tk != (from == PT_MIDI_IN ? PT_EV_IN : PT_AU_IN))
            return from == PT_MIDI_IN ? "Notes from outside go into a track's notes" : "Sound from outside goes into a track's sound";
        return from == PT_MIDI_IN && p->t[tt].type == TY_AUDIO ? "An audio track plays sound, not notes" : 0;
    }
    if (to == PT_MIDI_OUT) {                            /* out of the engine: a track's notes */
        if (from < 0 || from >= PT_MASTER || fk != PT_EV_OUT)
            return "Only a track's notes go out as MIDI";
        return p->t[ft].type == TY_AUDIO ? "An audio track has no notes to send" : 0;
    }
    if (from < 0 || from >= PT_MASTER || (fk != PT_EV_OUT && fk != PT_AU_OUT))
        return "A route starts at a track's output: its notes or its sound";
    if (fk == PT_EV_OUT && p->t[ft].type == TY_AUDIO)
        return "An audio track has no notes to send";
    if (to == PT_SEND_A || to == PT_SEND_B)
        return "A return is fed by a track's send, not by a route";
    if (to == PT_MASTER)
        return fk == PT_AU_OUT ? 0 : "Notes cannot go to the master: it takes sound";
    if (to < 0 || to > PT_SEND_B || (tk != PT_EV_IN && tk != PT_AU_IN))
        return "A route ends at a track's input, or at the master";
    if (fk == PT_EV_OUT && tk == PT_AU_IN)
        return "A track's notes cannot go into a sound input";
    if (fk == PT_AU_OUT && tk == PT_EV_IN)
        return "A track's sound cannot go into a note input";
    if (ft == tt)
        return "A track cannot feed itself";
    if (tk == PT_EV_IN && p->t[tt].type == TY_AUDIO)
        return "An audio track plays sound, not notes";
    if (fk == PT_AU_OUT) {                              /* sound: wherever the far track's sound goes, by any of its routes, it must never come back here */
        unsigned seen = 0, todo = 1u << tt;
        for (guard = 0; todo && guard < 4 * FD_NT; guard++) {
            for (t = 0; !(todo >> t & 1); t++)
                ;
            todo &= ~(1u << t), seen |= 1u << t;
            if (p->t[t].outs >> ft & 1) {
                snprintf(why, sizeof why, "That would make a loop: %.11s already feeds %.11s", p->t[tt].name, p->t[ft].name);
                return why;
            }
            todo |= p->t[t].outs & ~seen & ~(1u << t);
        }
    }
    return 0;
}
void m_route_fix(fd_track *k, int self)
{
    k->outs &= (uint8_t)~(1u << self), k->evs &= (uint8_t)~(1u << self);
    if (!k->outs)
        k->nomst = 0;
}
int m_route_first(uint8_t mask)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (mask >> t & 1)
            return t + 1;
    return 0;
}
uint32_t m_src_inst(const fd_track *t, int pad) { return t->type == TY_KIT ? t->slot[pad & (FD_NSLOT - 1)].id : t->id_src; }

void m_project_init(fd_project *p)
{
    static const uint8_t TYPE[FD_NT] = { TY_KIT, TY_SYNTH, TY_SYNTH, TY_SAMPLER, TY_KIT, TY_SYNTH, TY_SYNTH, TY_SYNTH };
    int i;
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "FEVERDREAM");
    for (i = 0; i < 3; i++)
        p->sxm[i].nmac = 8;                             /* a strip's macros, as many as a track shows at first (248) */
    p->bpm = 120, p->master = 0.8f, p->root = 0, p->scale = 1, p->speech = SP_OFF, p->ctlch = 16;
    p->launch = LAT_BAR;
    p->agrid = 0, p->azoom = 1, p->arm = 0;
    p->afol = FD_AFOL_ALL;                              /* every track and strip follows its arrangement, empty or not (pure Live: answer 10, 517) */
    p->ret[0] = 0, p->ret[1] = 1;                       /* return A the delay, return B the reverb */
    p->rlv[0] = p->rlv[1] = 0.8f, p->rpn[0] = p->rpn[1] = 0.5f;     /* the returns at unity, in the middle (docs/M0-AUDIT.md 227) */
    {
        int s2, c2;
        for (s2 = 0; s2 < 3; s2++) {                    /* the strips' clips, empty (230), and their timelines (515) */
            for (c2 = 0; c2 < FD_NCA; c2++)
                m_clip_init(&p->sclip[s2][c2]);
        }
    }
    m_fx_init(p);
    for (i = 0; i < FD_NT; i++)
        m_track_init(&p->t[i], i, TYPE[i]);
    m_dw_convert(p);                                    /* the returns: the chain's DELAY and REVERB, fully wet, as a new project sounded (233) */
    dev_defaults(dev_insert(IN_REVERB), p->retp[1], FD_INSP), p->retp[1][RVB_WET] = 1;     /* (its REVERB a new one: the rooms, 780) */
    p->next_id = 1;
    m_ids_fix(p);
}

void m_project_blank(fd_project *p)
{
    int i;
    m_project_init(p);
    for (i = 0; i < FD_NT; i++)
        m_track_init(&p->t[i], i, TY_EMPTY);
    memset(p->id_fx, 0, sizeof p->id_fx);
    p->next_id = 1;
    m_ids_fix(p);
}

/* ------------------------------------------------------------------ steps */
int m_step_notes(const fd_clip *c, int step, int idx[FD_CHORD])
{
    int i, n = 0;
    for (i = 0; i < c->nn && n < FD_CHORD; i++)
        if (c->n[i].step == step) {
            if (idx)
                idx[n] = i;
            n++;
        }
    return n;
}

int m_step_locks(const fd_clip *c, int step)
{
    int i, n = 0;
    for (i = 0; i < c->nl; i++)
        n += c->l[i].step == step;
    return n;
}

int m_step_any(const fd_clip *c, int step)
{
    return m_step_notes(c, step, 0) || m_step_locks(c, step) || c->t[step].func != FN_NONE;
}

void m_note_del(fd_clip *c, int idx)
{
    if (idx < 0 || idx >= c->nn)
        return;
    memmove(&c->n[idx], &c->n[idx + 1], (size_t)(c->nn - idx - 1) * sizeof c->n[0]);
    c->nn--;
}

void m_step_clear(fd_clip *c, int step)
{
    int i;
    for (i = c->nn - 1; i >= 0; i--)
        if (c->n[i].step == step)
            m_note_del(c, i);
    for (i = c->nl - 1; i >= 0; i--)
        if (c->l[i].step == step) {
            memmove(&c->l[i], &c->l[i + 1], (size_t)(c->nl - i - 1) * sizeof c->l[0]);
            c->nl--;
        }
    m_trig_default(&c->t[step]);
}

int m_inst_pad(const fd_track *k, uint32_t inst)
{
    int i;
    if (!inst)
        return -1;
    for (i = 0; i < FD_NPAD; i++)
        if (k->slot[i].id == inst || k->slot[i].sid == inst)
            return i;
    for (i = FD_NPAD; i < FD_NSLOT; i++)
        if (k->slot[i].of && k->slot[i].id == inst)
            return k->slot[i].of - 1;
    return -1;
}

/* A kit under LANES (docs/mockups/lanes/NOTES.md): a pad's step has its own ratchet, chance and condition, kept with
 * its note there; FUNCTION and its amount stay the step's */
int m_lanes_own(const fd_track *k) { return k->type == TY_KIT && k->seq == SQ_LANES; }
int m_pad_note(const fd_clip *c, int s, int pad)
{
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == s && c->n[i].pitch == 36 + pad)
            return i;
    return -1;
}
const fd_trig *m_trig_eff(const fd_track *k, const fd_clip *c, int s, fd_trig *tmp)
{
    int i;
    if (!m_lanes_own(k) || s < 0 || s >= FD_NS)
        return &c->t[s & (FD_NS - 1)];
    *tmp = c->t[s];                                     /* (the chosen pad has no note there: the step's own, which a note put there takes) */
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == s && c->n[i].pitch == 36 + k->pad_sel) {
            tmp->chance = (uint8_t)NOTE_CHANCE(&c->n[i]), tmp->cond = c->n[i].cond, tmp->ratch = (uint8_t)NOTE_RATCH(&c->n[i]);
            break;
        }
    return tmp;
}
void m_trig_to_notes(fd_clip *c)
{
    int i;
    for (i = 0; i < c->nn; i++) {
        const fd_trig *g = &c->t[c->n[i].step];
        c->n[i].nch = (uint8_t)(100 - g->chance), c->n[i].cond = g->cond, c->n[i].nrt = (uint8_t)(g->ratch - 1);
    }
}
void m_notes_to_trig(fd_clip *c)
{
    int i, low[FD_NS];
    for (i = 0; i < FD_NS; i++)
        low[i] = -1;
    for (i = 0; i < c->nn; i++)
        if (low[c->n[i].step] < 0 || c->n[i].pitch < c->n[low[c->n[i].step]].pitch)
            low[c->n[i].step] = i;
    for (i = 0; i < FD_NS; i++)
        if (low[i] >= 0) {
            const fd_note *n = &c->n[low[i]];
            c->t[i].chance = (uint8_t)NOTE_CHANCE(n), c->t[i].cond = n->cond, c->t[i].ratch = (uint8_t)NOTE_RATCH(n);
        }
}
int m_note_add(fd_clip *c, int step, int pitch, int vel, int len, int micro)
{
    fd_note *n;
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == step && c->n[i].pitch == pitch) {       /* the same note again: its new velocity */
            c->n[i].vel = (uint8_t)vel;
            return i;
        }
    if (c->nn >= FD_NN || m_step_notes(c, step, 0) >= FD_CHORD)
        return -1;
    n = &c->n[c->nn];
    memset(n, 0, sizeof *n);                            /* (plain: whoever puts a note in by hand gives it the track's shape, 809) */
    n->step = (uint8_t)step, n->pitch = (uint8_t)pitch, n->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    n->len = (uint16_t)(len < 1 ? 1 : len), n->micro = (int8_t)micro;
    n->nch = (uint8_t)(100 - c->t[step].chance), n->cond = c->t[step].cond, n->nrt = (uint8_t)(c->t[step].ratch - 1);      /* its step's chance, condition and ratchet, its own under LANES */
    c->used = 1;
    return c->nn++;
}
/* a note put in by hand, or made by a clip tool: a new one takes track k's shape for new notes (809). A kit's do not bend */
int m_note_new(const fd_track *k, fd_clip *c, int step, int pitch, int vel, int len, int micro)
{
    const int was = c->nn, i = m_note_add(c, step, pitch, vel, len, micro);
    if (i >= 0 && c->nn > was && k->type != TY_KIT && k->type != TY_AUDIO)
        m_shape_give(&c->n[i], &k->defshape);
    return i;
}

const fd_lock *m_lock_get(const fd_clip *c, int step, uint32_t inst, int param)
{
    int i;
    for (i = 0; i < c->nl; i++)
        if (c->l[i].step == step && c->l[i].inst == inst && c->l[i].param == param)
            return &c->l[i];
    return 0;
}

int m_lock_set(fd_clip *c, int step, uint32_t inst, int param, float v)
{
    fd_lock *l = (fd_lock *)m_lock_get(c, step, inst, param);
    if (!l) {
        if (c->nl >= FD_NL)
            return 0;
        l = &c->l[c->nl++];
        memset(l, 0, sizeof *l);                        /* no stray bytes: a clip is compared by its bytes for undo */
        l->step = (uint8_t)step, l->param = (uint8_t)param, l->inst = inst;
    }
    l->v = v;
    c->used = 1;
    return 1;
}

void m_lock_del(fd_clip *c, int step, uint32_t inst, int param)
{
    int i;
    for (i = c->nl - 1; i >= 0; i--)
        if (c->l[i].step == step && c->l[i].inst == inst && c->l[i].param == param) {
            memmove(&c->l[i], &c->l[i + 1], (size_t)(c->nl - i - 1) * sizeof c->l[0]);
            c->nl--;
        }
}

/* ---- a timeline's lanes (core.h, fd_alane, fd_apt; audit 516) */
/* A lane of a device's value (docs/ARRANGER-STRIPS-SPEC.md 5, the design session's answer 9): any value PARAM_SET would lock, of the track's
 * instrument, a kit pad's device or its routing, an effect; a strip's effects. The mixer's are inst 0 (its own numbers), not this */
const fd_param *m_lane_param(fd_project *p, int t, uint32_t inst, int param)
{
    fd_inst in;
    const fd_param *q;
    if (!inst || m_own_steps(p, t, inst, param))
        return 0;
    if (t >= FD_NT) {
        const int s = (t - FD_NT) % 3;
        int pl, mine = 0;
        for (pl = 0; pl < FD_NINS; pl++)
            mine |= (s < 2 && pl == 0 ? p->id_fx[s] : p->xid[s][pl]) == inst;
        if (!mine || !r_find(p, -1, inst, &in) || param >= FD_INSP)
            return 0;
    } else {
        if (!r_find(p, t, inst, &in))
            return 0;
        if (!(in.role == RL_SRC || in.role == RL_INS || in.role == RL_PAD || in.role == RL_LAY || in.role == RL_STRIP) || (in.role == RL_SRC && p->t[t].type == TY_KIT))
            return 0;
    }
    q = in.ty && in.ty->dev ? dev_param(in.ty->dev, param) : 0;
    return q && (q->flags & PF_LOCK) && in.ty->lock ? q : 0;
}
void m_lane_fix(fd_project *p)
{
    int t, i;
    for (t = 0; t < FD_NT + 3; t++) {
        fd_tline *tl = m_tl(p, t);
        for (i = 0; i < tl->nal; i++)
            if (tl->al[i].inst) {
                const fd_param *q = m_lane_param(p, t, tl->al[i].inst, tl->al[i].param);
                if (q)                                  /* (a lane asleep keeps what it had) */
                    tl->al[i].jump = (uint8_t)(q->kind != K_CONT);
            } else
                tl->al[i].jump = (uint8_t)(tl->al[i].param == MX_LMUTE);
    }
}
int m_al_find(const fd_tline *t, uint32_t inst, int param)
{
    int i;
    for (i = 0; i < t->nal && i < FD_NAL; i++)
        if (t->al[i].inst == inst && t->al[i].param == param)
            return i;
    return -1;
}
int m_al_add(fd_tline *t, uint32_t inst, int param)
{
    int i = m_al_find(t, inst, param);
    if (i >= 0)
        return i;
    if (t->nal >= FD_NAL || param < 0 || param > 255)
        return -1;
    i = t->nal++;
    memset(&t->al[i], 0, sizeof t->al[i]);
    t->al[i].inst = inst, t->al[i].param = (uint8_t)param, t->al[i].h = FD_ALH_MIN, t->al[i].jump = (uint8_t)(!inst && param == MX_LMUTE);
    return i;
}
void m_al_del(fd_tline *t, int lane)
{
    int i, n = 0;
    if (lane < 0 || lane >= t->nal)
        return;
    for (i = 0; i < t->napt; i++)                       /* its points go; the later lanes' points follow their lanes down */
        if (t->apt[i].lane != lane) {
            t->apt[n] = t->apt[i];
            if (t->apt[n].lane > lane)
                t->apt[n].lane--;
            n++;
        }
    memset(&t->apt[n], 0, (size_t)(t->napt - n) * sizeof t->apt[0]);
    t->napt = (uint16_t)n;
    memmove(&t->al[lane], &t->al[lane + 1], (size_t)(t->nal - lane - 1) * sizeof t->al[0]);
    t->nal--;
    memset(&t->al[t->nal], 0, sizeof t->al[0]);
}
int m_apt_set(fd_tline *t, int pos, int lane, float v)
{
    int i;
    if (lane < 0 || lane >= t->nal || pos < 0 || pos > 65535 || !(v == v))
        return 0;
    if (!t->al[lane].inst)                              /* (a mixer's value 0..1; a device's as its lock keeps it: under nothing too, a TUNE or a pad's PITCH, 811) */
        v = v < 0 ? 0 : v > 1 ? 1 : v;
    for (i = 0; i < t->napt; i++)
        if (t->apt[i].pos == pos && t->apt[i].lane == lane) {
            t->apt[i].v = v;
            return 1;
        }
    if (t->napt >= FD_NAPT)
        return 0;
    memset(&t->apt[t->napt], 0, sizeof t->apt[0]);
    t->apt[t->napt].pos = (uint16_t)pos, t->apt[t->napt].lane = (uint8_t)lane, t->apt[t->napt].v = v;
    t->napt++;
    return 1;
}
void m_apt_clear(fd_tline *t, int lane, int from, int to)
{
    int i, n = 0;
    for (i = 0; i < t->napt; i++)
        if (!((lane < 0 || t->apt[i].lane == lane) && t->apt[i].pos >= from && t->apt[i].pos < to))
            t->apt[n++] = t->apt[i];
    memset(&t->apt[n], 0, (size_t)(t->napt - n) * sizeof t->apt[0]);
    t->napt = (uint16_t)n;
}
/* A value moves in a line from point to point, and stays at the first before it and at the last after it; jump: it stays at each point
 * till the next (the mute, a value that moves in steps) */
float m_apt_value(const fd_tline *t, int lane, float pos, int jump, int *has)
{
    const fd_apt *prev = 0, *next = 0;
    int i;
    for (i = 0; i < t->napt; i++) {
        const fd_apt *q = &t->apt[i];
        if (q->lane != lane)
            continue;
        if ((float)q->pos <= pos) {
            if (!prev || q->pos > prev->pos)
                prev = q;
        } else if (!next || q->pos < next->pos)
            next = q;
    }
    *has = jump ? prev != 0 : prev || next;
    if (!*has)
        return 0;
    if (jump || !next)
        return prev->v;
    if (!prev)
        return next->v;
    return prev->v + (next->v - prev->v) * (pos - (float)prev->pos) / (float)(next->pos - prev->pos);
}
int m_apt_all(const fd_tline *t, float pos, float *v)
{
    int i, m = 0, has;
    for (i = 0; i < t->nal; i++)
        if (!t->al[i].inst && t->al[i].param <= MX_LMUTE) {
            const float x = m_apt_value(t, i, pos, t->al[i].param == MX_LMUTE, &has);
            if (has)
                v[t->al[i].param] = x, m |= 1 << t->al[i].param;
        }
    return m;
}

/* ---- lanes: how one value's locks play (core.h, LANE_*) */
int m_lmode_get(const fd_clip *c, uint32_t inst, int param)
{
    int i;
    for (i = 0; i < c->nlm && i < FD_NLM; i++)
        if (c->lm[i].inst == inst && c->lm[i].param == param)
            return c->lm[i].mode % LANE_NWAY;
    return LANE_TRIG;
}
int m_lmode_set(fd_clip *c, uint32_t inst, int param, int mode)
{
    int i, j;
    mode = mode < 0 || mode >= LANE_NWAY ? LANE_TRIG : mode;
    for (i = 0; i < c->nlm && i < FD_NLM; i++)
        if (c->lm[i].inst == inst && c->lm[i].param == param)
            break;
    if (i >= c->nlm && mode == LANE_TRIG)
        return 1;
    if (i >= c->nlm && c->nlm >= FD_NLM) {              /* full: a lane whose locks are all gone gives its place up */
        for (i = 0; i < FD_NLM; i++) {
            for (j = 0; j < c->nl; j++)
                if (c->l[j].inst == c->lm[i].inst && c->l[j].param == c->lm[i].param)
                    break;
            if (j >= c->nl)
                break;
        }
        if (i >= FD_NLM)
            return 0;
        memmove(&c->lm[i], &c->lm[i + 1], (size_t)(c->nlm - i - 1) * sizeof c->lm[0]);
        memset(&c->lm[--c->nlm], 0, sizeof c->lm[0]);
        i = c->nlm;
    }
    if (mode == LANE_TRIG) {                              /* TRIG is not kept: the clip's bytes are as if the lane never played by itself */
        memmove(&c->lm[i], &c->lm[i + 1], (size_t)(c->nlm - i - 1) * sizeof c->lm[0]);
        memset(&c->lm[--c->nlm], 0, sizeof c->lm[0]);
        return 1;
    }
    if (i >= c->nlm)
        memset(&c->lm[c->nlm++], 0, sizeof c->lm[0]);
    c->lm[i].inst = inst, c->lm[i].param = (uint8_t)param, c->lm[i].mode = (uint8_t)mode;
    c->used = 1;
    return 1;
}
int m_lanes_at(const fd_clip *c, int step, float frac, fd_lock *out, uint8_t *rel)
{
    const int a = m_clip_start(c), n = c->len < 1 ? 1 : c->len;
    int i, j, k = 0;
    frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
    for (i = 0; i < c->nlm && i < FD_NLM; i++) {
        const fd_lmode *m = &c->lm[i];
        const fd_lock *prev = 0, *next = 0;
        int dp = n + 1, dn = n + 1, r = 0;              /* steps back to the lock at or before here, and on to the one after, round the loop */
        float v;
        if (m->mode == LANE_TRIG || m->mode >= LANE_NWAY)
            continue;
        for (j = 0; j < c->nl; j++) {
            const fd_lock *l = &c->l[j];
            int d;
            if (l->inst != m->inst || l->param != m->param || l->step < a || l->step >= a + n)
                continue;
            d = ((step - l->step) % n + n) % n;
            if (d < dp)
                dp = d, prev = l;
            d = d ? n - d : n;                          /* (the lock on this very step is a whole round ahead) */
            if (d < dn)
                dn = d, next = l;
        }
        if (!prev)
            continue;                                   /* no lock in the loop: the lane holds nothing */
        if (m->mode == LANE_STEP)
            v = dp ? 0 : prev->v, r = dp != 0;
        else if (m->mode == LANE_HOLD || prev == next)
            v = prev->v;
        else
            v = prev->v + (next->v - prev->v) * ((float)dp + frac) / (float)(dp + dn);
        memset(&out[k], 0, sizeof out[k]);
        out[k].step = (uint8_t)step, out[k].param = m->param, out[k].inst = m->inst, out[k].v = v;
        if (rel)
            rel[k] = (uint8_t)r;
        k++;
    }
    return k;
}
int m_locks_at(const fd_clip *c, int step, fd_lock *out, int lanes)
{
    fd_lock lk[FD_NLM];
    uint8_t rel[FD_NLM];
    int i, n = 0, nk;
    for (i = 0; i < c->nl && n < FD_NL; i++)
        if (c->l[i].step == step && (!c->nlm || m_lmode_get(c, c->l[i].inst, c->l[i].param) == LANE_TRIG))
            out[n++] = c->l[i];
    nk = lanes && c->nlm ? m_lanes_at(c, step, 0, lk, rel) : 0;
    for (i = 0; i < nk && n < FD_NL; i++)
        if (!rel[i])
            out[n++] = lk[i];
    return n;
}

/* ------------------------------------------------------------------ pages and the loop */
int m_clip_end(const fd_clip *c) { return (m_clip_start(c) + (c->len < 1 ? 1 : c->len) - 1) / 16; }     /* (from a step mid-page: 531) */
/* How many steps the loop's last page has, 1 to 16. It is the clip's own, kept as the loop is moved: whichever page the
 * loop ends on is that long (the owner's: 4 pages with a last page of 3 steps, page 2 looped alone is 3 steps, and
 * the whole clip again ends on a page 4 of 3). */
int m_clip_tail(const fd_clip *c) { return c->len < 1 ? 16 : (m_clip_start(c) + c->len - 1) % 16 + 1; }
int m_clip_lastlen(const fd_clip *c) { return (c->len - 1) % 16 + 1; }

/* ------------------------------------------------------------------ a clip's live functions
 * what each does to a note as it is played, and how its amount is counted:
 *   QUANTIZE  pulls a note's micro timing towards its step: 100 is on the step
 *   STRUM     the notes of a chord one after another, low to high; under 0, high to low
 *   HUMANIZE  each note a little late and a little louder or softer, by chance
 *   SWING     every second step late: 100 is a triplet
 *   TRANSPOSE semitones up or down (a kit is left alone: its pads are its notes)
 *   VELOCITY  louder or softer, in percent
 *   LENGTH    the note's length, in percent of what was written */
const fd_fninfo FD_LF[LF_N] = {
    { "NONE", "NONE", 0, 0, 0 }, { "QUANTIZE", "QUANT", 0, 100, 100 }, { "STRUM", "STRUM", -100, 100, 20 }, { "HUMANIZE", "HUMAN", 0, 100, 15 },
    { "SWING", "SWING", 0, 100, 40 }, { "TRANSPOSE", "TRANSP", -24, 24, 12 }, { "VELOCITY", "VELO", -100, 100, -25 }, { "LENGTH", "LENGTH", 10, 400, 50 },
};
int m_fn_add(fd_clip *c, int kind)
{
    if (c->nf >= FD_NFN || kind <= LF_NONE || kind >= LF_N)
        return -1;
    c->fn[c->nf].kind = (uint8_t)kind, c->fn[c->nf].off = 0, c->fn[c->nf].amt = FD_LF[kind].def;
    c->used = 1;
    return c->nf++;
}
void m_fn_del(fd_clip *c, int i)
{
    if (i < 0 || i >= c->nf)
        return;
    memmove(&c->fn[i], &c->fn[i + 1], sizeof(fd_fn) * (size_t)(c->nf - i - 1));
    c->nf--;
}
void m_fn_move(fd_clip *c, int from, int to)
{
    fd_fn f;
    int i;
    if (from < 0 || from >= c->nf || to < 0 || to >= c->nf || from == to)
        return;
    f = c->fn[from];
    if (from < to)
        for (i = from; i < to; i++)
            c->fn[i] = c->fn[i + 1];
    else
        for (i = from; i > to; i--)
            c->fn[i] = c->fn[i - 1];
    c->fn[to] = f;
}
void m_fn_set(fd_clip *c, int i, int amt)
{
    const fd_fninfo *q;
    if (i < 0 || i >= c->nf)
        return;
    q = &FD_LF[c->fn[i].kind % LF_N];
    c->fn[i].amt = (int16_t)(amt < q->min ? q->min : amt > q->max ? q->max : amt);
}

/* ------------------------------------------------------------------ a kit's lanes */
int m_lane_own(const fd_track *t, const fd_clip *c, int lane)
{
    const fd_lane *l = &c->lane[lane & (FD_NLANE - 1)];
    return t->type == TY_KIT && t->seq == SQ_LANES && (l->len || l->speed || l->dir);
}
int m_lane_len(const fd_clip *c, int lane)
{
    const int n = c->lane[lane & (FD_NLANE - 1)].len;
    return n ? n : c->len > FD_LANE_MAX ? FD_LANE_MAX : c->len;
}
int m_lane_speed(const fd_clip *c, int lane) { const int v = c->lane[lane & (FD_NLANE - 1)].speed; return v ? (v - 1) & 7 : c->speed & 7; }
int m_lane_dir(const fd_clip *c, int lane) { const int v = c->lane[lane & (FD_NLANE - 1)].dir; return v ? (v - 1) % DIR_N : c->dir; }
void m_lane_euclid(fd_clip *c, int lane, int hits, int vel, int notelen)
{
    const int len = m_lane_len(c, lane), pitch = 36 + (lane & (FD_NLANE - 1));
    int i;
    hits = hits < 0 ? 0 : hits > len ? len : hits;
    for (i = c->nn - 1; i >= 0; i--)                    /* the lane's own steps are cleared; what lies past its length stays */
        if (c->n[i].pitch == pitch && c->n[i].step < len)
            m_note_del(c, i);
    for (i = 0; i < len; i++)
        if ((i * hits) % len < hits)
            m_note_add(c, i, pitch, vel, notelen, 0);
    c->used = 1;
}

/* one guard for every clip put into the project whole (undo, redo, CLIP_SPAN, the project read): its loop within the clip's 256 steps, its
 * pages reaching the loop's end and no further than 16 (BETA-18-REVIEW-6, docs/M0-AUDIT.md 395) */
void m_clip_bound(fd_clip *c)
{
    int end;
    if (c->la >= FD_NPAGE)
        c->la = FD_NPAGE - 1;
    if (c->lo > 15 || c->au)                            /* (an audio clip's loop stays on pages: 531) */
        c->lo = c->lo > 15 && !c->au ? 15 : 0;
    if (c->len < 1)
        c->len = 1;
    if (c->au) {                                        /* an audio clip: its len is its sound's stretch, which it plays whole: never cut; its loop's first page, which
                                                           the sound does not use, comes down until it fits (462) */
        if (c->len > FD_NS)
            c->len = FD_NS;
        while (c->la > 0 && m_clip_start(c) + c->len > FD_NS)
            c->la--;
    } else if (m_clip_start(c) + c->len > FD_NS)
        c->len = (uint16_t)(FD_NS - m_clip_start(c));
    end = (m_clip_start(c) + c->len + 15) / 16;
    if (c->pages < end)
        c->pages = (uint16_t)end;
    if (c->pages > FD_NPAGE)
        c->pages = FD_NPAGE;
    m_clip_fit(c);
}
void m_clip_fit(fd_clip *c)
{
    if (c->pages < m_clip_end(c) + 1)
        c->pages = (uint16_t)(m_clip_end(c) + 1);
}

int m_page_has(const fd_clip *c, int page)
{
    int s;
    for (s = page * 16; s < page * 16 + 16; s++)
        if (m_step_any(c, s))
            return 1;
    return 0;
}

int m_clip_empty(const fd_clip *c) { return c->nn == 0 && c->nl == 0 && c->tn == 0 && c->au == 0; }     /* no notes, no locks, nothing in the polygon, no sound */

/* ------------------------------------------------------------------ the step tools (core.h) */
static uint32_t tool_hash(uint32_t x)
{
    x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
    return x;
}
int m_tool(const fd_track *k, fd_clip *c, int tool, int pitch, int amt, int vel, int notelen)
{
    return m_tool_span(k, c, tool, pitch, amt, vel, notelen, -1, 0);
}
/* .. over steps a0 to a0 + n0 alone (one page of the clip: the owner's, a tool on the page shown); a0 under 0: the loop */
int m_tool_span(const fd_track *k, fd_clip *c, int tool, int pitch, int amt, int vel, int notelen, int a0, int n0)
{
    const int lane = a0 < 0 && k->type == TY_KIT && pitch >= 36 && pitch < 36 + FD_NLANE && m_lane_own(k, c, pitch - 36);
    const int a = a0 >= 0 ? a0 : lane ? 0 : m_clip_start(c), n = a0 >= 0 ? n0 : lane ? m_lane_len(c, pitch - 36) : c->len;     /* a lane with a length of its own is worked over that length */
    int i, s;
#define TO(st) (tool == TL_ROTATE ? a + ((((st) - a + amt) % n) + n) % n : tool == TL_SHIFT ? ((st) + amt >= a && (st) + amt < a + n ? (st) + amt : -1) : a + n - 1 - ((st) - a))
#define MINE(q) ((q).step >= a && (q).step < a + n && (pitch < 0 || (q).pitch == pitch))
    if (n < 1 || tool < 0 || tool >= TL_N)
        return 0;
    switch (tool) {
    case TL_EUCLID:
    case TL_INVERT:
        if (pitch < 0 || pitch > 127)
            return 0;
        if (tool == TL_EUCLID) {
            const int hits = amt < 0 ? 0 : amt > n ? n : amt;
            for (i = c->nn - 1; i >= 0; i--)
                if (MINE(c->n[i]))
                    m_note_del(c, i);
            for (i = 0; i < n; i++)
                if ((i * hits) % n < hits && !m_dead(c, a + i))
                    m_note_new(k, c, a + i, pitch, vel, notelen, 0);
        } else
            for (s = a; s < a + n; s++) {               /* a step that had the note loses it; one that had none gets it */
                int had = 0;
                for (i = c->nn - 1; i >= 0; i--)
                    if (c->n[i].step == s && c->n[i].pitch == pitch)
                        m_note_del(c, i), had = 1;
                if (!had && !m_dead(c, s))
                    m_note_new(k, c, s, pitch, vel, notelen, 0);
            }
        break;
    case TL_ROTATE:
    case TL_SHIFT:
    case TL_REVERSE:
        for (i = c->nn - 1; i >= 0; i--)
            if (MINE(c->n[i])) {
                const int to = TO(c->n[i].step);
                if (to < 0) m_note_del(c, i);
                else c->n[i].step = (uint8_t)to;
            }
        if (pitch < 0) {                                /* whole steps move: their trigs and locks with them */
            static fd_trig tmp[FD_NS];
            for (s = 0; s < n; s++)
                m_trig_default(&tmp[s]);
            for (s = a; s < a + n; s++)
                if (TO(s) >= 0)
                    tmp[TO(s) - a] = c->t[s];
            memcpy(&c->t[a], tmp, sizeof(fd_trig) * (size_t)n);
            for (i = c->nl - 1; i >= 0; i--)
                if (c->l[i].step >= a && c->l[i].step < a + n) {
                    const int to = TO(c->l[i].step);
                    if (to < 0) {
                        memmove(&c->l[i], &c->l[i + 1], (size_t)(c->nl - i - 1) * sizeof c->l[0]);
                        c->nl--;
                    } else
                        c->l[i].step = (uint8_t)to;
                }
        }
        break;
    default: {                                          /* density: amt percent of the notes stay; past 100, empty steps fill */
        const uint32_t salt = (uint32_t)c->nn * 2654435761u;       /* another draw each time, the same draw for the same clip */
        if (amt < 100) {
            for (i = c->nn - 1; i >= 0; i--)
                if (MINE(c->n[i]) && (int)(tool_hash(salt ^ ((uint32_t)c->n[i].step << 8) ^ c->n[i].pitch) % 100u) >= (amt < 0 ? 0 : amt))
                    m_note_del(c, i);
        } else {
            if (pitch < 0 || pitch > 127)
                return 0;
            for (s = a; s < a + n; s++)
                if (!m_dead(c, s) && (int)(tool_hash(salt ^ ((uint32_t)s << 8) ^ (uint32_t)pitch) % 100u) < amt - 100) {
                    int has = 0;
                    for (i = 0; i < c->nn; i++)
                        has |= c->n[i].step == s && c->n[i].pitch == pitch;
                    if (!has)
                        m_note_new(k, c, s, pitch, vel, notelen, 0);
                }
        }
        break;
    }
    }
#undef TO
#undef MINE
    c->used = 1;
    return 1;
}

int m_dead(const fd_clip *c, int step) { return c->feel && step % 4 == 3; }

/* the loop twice as long, what is in it copied after it (Shift + Step 15) */
void m_clip_double(fd_clip *c)
{
    const int a = m_clip_start(c), n = c->len;
    int i, nn = c->nn, nl = c->nl, s;
    if (a + 2 * n > FD_NS)
        return;
    for (s = a + n; s < a + 2 * n; s++)
        m_step_clear(c, s);
    nn = c->nn, nl = c->nl;
    for (i = 0; i < nn; i++)
        if (c->n[i].step >= a && c->n[i].step < a + n && c->nn < FD_NN) {
            c->n[c->nn] = c->n[i];
            c->n[c->nn++].step = (uint8_t)(c->n[i].step + n);
        }
    for (i = 0; i < nl; i++)
        if (c->l[i].step >= a && c->l[i].step < a + n && c->nl < FD_NL) {
            c->l[c->nl] = c->l[i];
            c->l[c->nl++].step = (uint8_t)(c->l[i].step + n);
        }
    for (s = a; s < a + n; s++)
        c->t[s + n] = c->t[s];
    c->len = (uint16_t)(2 * n);
    m_clip_fit(c);
}

/* clip s cropped to its loop, into d (not s): what lies in the loop moved to the clip's start, the rest taken out: the notes on its steps (their
 * micro-offsets and lengths kept), the locks and the step values on them. The loop then starts at step 0, the clip has ceil(len / 16) pages, its
 * length as it was; its name, speed, feel, direction and the rest kept. A kit lane under LANES with a length of its own (m_lane_own: k its track,
 * 0 a strip's) does not follow the loop: its notes are left as they are (docs/BETA19-SPEC.md 5, answer 9, audit 532) */
void m_clip_crop(const fd_track *k, const fd_clip *s, fd_clip *d)
{
    const int s0 = m_clip_start(s), n = s->len < 1 ? 1 : s->len;
    int i;
    *d = *s;
    d->nn = 0, d->nl = 0;
    for (i = 0; i < s->nn; i++) {
        const fd_note *q = &s->n[i];
        if (k && q->pitch >= 36 && q->pitch < 36 + FD_NLANE && m_lane_own(k, s, q->pitch - 36))
            d->n[d->nn++] = *q;
        else if (q->step >= s0 && q->step < s0 + n) {
            d->n[d->nn] = *q;
            d->n[d->nn++].step = (uint8_t)(q->step - s0);
        }
    }
    for (i = 0; i < s->nl; i++)
        if (s->l[i].step >= s0 && s->l[i].step < s0 + n) {
            d->l[d->nl] = s->l[i];
            d->l[d->nl++].step = (uint8_t)(s->l[i].step - s0);
        }
    memset(d->n + d->nn, 0, sizeof d->n[0] * (size_t)(FD_NN - d->nn));     /* (no stray bytes: a clip is compared by its bytes for undo) */
    memset(d->l + d->nl, 0, sizeof d->l[0] * (size_t)(FD_NL - d->nl));
    for (i = 0; i < FD_NS; i++)
        if (i < n)
            d->t[i] = s->t[s0 + i];
        else
            m_trig_default(&d->t[i]);
    d->la = 0, d->lo = 0, d->len = (uint16_t)n, d->pages = (uint16_t)((n + 15) / 16);
}

/* ------------------------------------------------------------------ undo */
#define NUNDO FD_NUNDO                /* (twelve until a move of clips over every row, eleven steps joined, could leave one other: 599) */
/* a track's chain of devices: which they are, their values, their ids. A kit's pads are not in it. */
typedef struct { uint8_t engine, preset, off, seq, ins[FD_NINS]; float insp[FD_NINS][FD_INSP], synth[FD_NSYNV], seqp[TB_NP]; uint32_t id_seq, id_src, id_ins[FD_NINS]; char path[160], dname[12];
                 uint8_t mfx[FD_NMFX], moff; float mfxp[FD_NMFX][FD_INSP]; uint32_t id_mfx[FD_NMFX]; int16_t mblob[FD_NMFX][FD_MBLOB], sblob[FD_MBLOB], iblob[FD_NINS][FD_MBLOB];
                 uint8_t mod[FD_NMOD], modoff, nmap; float modp[FD_NMOD][FD_INSP]; uint32_t id_mod[FD_NMOD]; fd_map map[FD_NMAP];
                 uint8_t nzone, zsel; float zone[FD_NZONE][ZF_N], zgrp[FD_NZGRP][ZG_N]; char zpath[FD_NZONE][160]; } fd_chain;      /* (and ZONES's zones with their sounds' names: docs/DEVICES-PLAN.md 4) */      /* (its modulators, and its mappings, which follow their slots: 1.2) */      /* (and its MIDI effects: docs/DEVICES-PLAN.md 1.1) */     /* path, dname: the instrument a MULTI plays, and what it is called; of any other instrument, nothing */
typedef struct { uint8_t na, nal; fd_arr arr[FD_NARR]; uint16_t napt; fd_alane al[FD_NAL]; fd_apt apt[FD_NAPT]; uint8_t src[FD_NCO]; } fd_tl;     /* (its lanes too: a lane added or taken out is a step, 516) */      /* (a strip's too, t FD_NT + s: 515) */      /* a track's timeline, kept for undo; src: each own clip's session clip, which a clip moved within its track changes with its items (docs/M0-AUDIT.md 369) */
/* the strips' effects, kept for undo (docs/M0-AUDIT.md 234): what each place holds, its values, its id, its data beside them */
typedef struct { uint8_t ret[2], ret_ins[2], xk[3][FD_NINS], rnone; uint16_t xoff; float retp[2][FD_INSP], xp[3][FD_NINS][FD_INSP], fx[FX_NP];
                 uint32_t id_fx[4], xid[3][FD_NINS]; int16_t xblob[3][FD_NINS][FD_MBLOB]; fd_mm sxm[3]; } fd_strips;
static struct { uint32_t id; fd_map hmap; char what[24]; int8_t t, c, ps, pb, qs, kv, ts, mt, mf, mto, msel, msela, rcsel, scb[FD_NT], sca[FD_NT]; uint8_t j, hm, rshape, psel[FD_NT], asel[FD_NT]; uint16_t rp, kept[FD_NT + 3], nrows; int nat, nby, nl[7]; char non[24]; float bpm; fd_clip snap; fd_chain chain; fd_tl tl; fd_strips st; } U[NUNDO];       /* (c -7: the tempo, as bpm: a TAP's, docs/DEVICES-PLAN.md 9.17 #13) */       /* c -1: the chain, not a clip; -2: a kit's pad, kept by cmd.c as its ps; -3: a pad's step given up, which does nothing; -4: pads ps and pb changed places; -6: a place's sound kept as ps, and clip pb given it (docs/M0-AUDIT.md 132) */
__attribute__((weak)) void u_pads_swap(int t, int a, int b) { (void)t, (void)a, (void)b; }
__attribute__((weak)) void u_pad_swap(int ps) { (void)ps; }
__attribute__((weak)) void u_pad_drop(int ps) { (void)ps; }
__attribute__((weak)) void u_type_swap(int ts) { (void)ts; }
__attribute__((weak)) void u_type_drop(int ts) { (void)ts; }
__attribute__((weak)) void u_row_swap(int rs) { (void)rs; }
__attribute__((weak)) void u_row_drop(int rs) { (void)rs; }
static void sxn_free(int k);
/* A clip of a timeline's own lies in a slot that is free once no item plays it; the journal's steps name the slot, not what was in it. So what a slot held is kept
 * when another clip is about to be put in it, if a step could bring back an item that plays it: with the step that puts the other there, and undone and redone with
 * that step (docs/M0-AUDIT.md 595). With no place left the oldest steps go, so no step is left that would give back the wrong notes.
 * There is a place for every slot there is: one command can need them all (a hundred and more clips copied at once), and must never push out steps of its own, which
 * left half of it undone (599; found by GitHub's run of clip-test) */
#define NOWNK ((FD_NT + 3) * (FD_NCA - FD_NC))
static struct { uint32_t id; int8_t t; int16_t c; uint8_t on; fd_clip was; } g_ownk[NOWNK];      /* id: the step it goes with; 0: this command's, not known yet */
static uint32_t g_uid, g_ucmd;                          /* g_ucmd: the newest step when this command began */
uint64_t u_own_moved[FD_NT + 3];                        /* the slots the last undo or redo changed, a bit each from FD_NC on: for who tells the pages */
uint64_t u_own_put[FD_NT + 3];                          /* .. and those this command puts a clip in */
static void ownk_free(uint32_t id)
{
    int i;
    for (i = 0; i < NOWNK; i++)
        if (g_ownk[i].on && g_ownk[i].id == id)
            g_ownk[i].on = 0;
}
static void u_gone(int i)
{
    ownk_free(U[i].id);
    if (U[i].c == -2 || U[i].c == -6) u_pad_drop(U[i].ps), U[i].c = -3;
    else if (U[i].c == -5) u_type_drop(U[i].ps), U[i].c = -3;
    else if (U[i].c == -1 && U[i].ts) u_type_drop(U[i].ts - 1), U[i].ts = 0, U[i].c = -3;
    else if (U[i].c == -9) u_row_drop(U[i].ps), U[i].c = -3;
    else if (U[i].c == -14) sxn_free(U[i].ps), U[i].c = -3;     /* (-14: a strip whole, its clips in one of a few places: 276) */    /* (-9: a scene's row copied, put in or taken out, kept by cmd.c as its ps) */   /* (-5: a track as it was before it became another kind, kept by cmd.c as its ps: a few at a time) */
}      /* a step leaves the journal: what a pad's step kept is let go */
static int u_n, u_r;
static fd_clip u_tmp;
int u_was_chain, u_was_track;
unsigned u_turns;                                       /* how many undos and redos there were, whoever asked for them */
const char *u_was_what = "";                           /* what the last undo or redo was of, by the name it was kept under */
/* .. and of a change to the timeline, what the arranger's strip says of it and shows (802): the clip or the clips it was of, or where, and what it moved out of the way or
 * back: from sixteenth u_was_at on, the rows of u_was_rows by u_was_by (as this undo or redo moved them) */
char u_was_on[24];
int u_was_at = -1, u_was_by, u_was_rows;
void u_note(const char *on, int at, int by, unsigned rows)
{
    if (!u_n)
        return;
    snprintf(U[u_n - 1].non, sizeof U[u_n - 1].non, "%s", on ? on : "");
    U[u_n - 1].nat = at, U[u_n - 1].nby = by, U[u_n - 1].nrows = (uint16_t)rows;
}
/* .. and where bars went in or out, the loop and the playhead before it (a0, n0, p0) and now: undo gives them back where they still are as it left them (803). goes: a playhead later
 * on went with what it stood on; u_was_looped is 2 then, else 1 */
int u_was_loop[6], u_was_looped;
void u_note_loop(int a0, int n0, int p0, int goes)
{
    int *const q = U[u_n > 0 ? u_n - 1 : 0].nl;
    if (u_n)
        q[0] = a0, q[1] = n0, q[2] = p0, q[3] = (int)P.loop_a, q[4] = (int)P.loop_n, q[5] = Q.apos, q[6] = goes;
}
static void u_note_none(void) { u_was_on[0] = 0, u_was_at = -1, u_was_by = u_was_rows = u_was_looped = 0; }
static void u_note_was(int i, int way)
{
    if (!U[i].non[0] && U[i].nat < 0)
        return;
    snprintf(u_was_on, sizeof u_was_on, "%s", U[i].non);
    u_was_at = U[i].nat, u_was_by = way * U[i].nby, u_was_rows = U[i].nrows;
    if (U[i].nl[0] >= 0) {
        const int *const q = U[i].nl, k = way < 0 ? 3 : 0;      /* (from what it left, to what was before; redone, the other way) */
        int j;
        for (j = 0; j < 3; j++)
            u_was_loop[j] = q[k + j], u_was_loop[3 + j] = q[3 - k + j];
        u_was_looped = U[i].nl[6] ? 2 : 1;
    }
}

static void chain_take(const fd_track *k, fd_chain *o)
{
    o->engine = k->engine, o->preset = k->preset, o->off = k->off, o->seq = k->seq, o->id_seq = k->id_seq, o->id_src = k->id_src;
    memcpy(o->ins, k->ins, sizeof o->ins), memcpy(o->insp, k->insp, sizeof o->insp);
    memcpy(o->synth, k->synth, sizeof o->synth), memcpy(o->id_ins, k->id_ins, sizeof o->id_ins);
    memcpy(o->seqp, k->seqp, sizeof o->seqp);
    memcpy(o->mfx, k->mfx, sizeof o->mfx), memcpy(o->mfxp, k->mfxp, sizeof o->mfxp), memcpy(o->id_mfx, k->id_mfx, sizeof o->id_mfx), o->moff = k->moff;
    memcpy(o->mblob, k->mblob, sizeof o->mblob), memcpy(o->sblob, k->sblob, sizeof o->sblob), memcpy(o->iblob, k->iblob, sizeof o->iblob);
    memcpy(o->mod, k->mod, sizeof o->mod), memcpy(o->modp, k->modp, sizeof o->modp), memcpy(o->id_mod, k->id_mod, sizeof o->id_mod), o->modoff = k->modoff;
    memcpy(o->map, k->map, sizeof o->map), o->nmap = k->nmap;
    o->path[0] = o->dname[0] = 0;
    if (k->type == TY_SYNTH && (k->engine == EN_MULTI || k->engine == EN_ELASTI))
        memcpy(o->path, k->slot[0].path, sizeof o->path), memcpy(o->dname, k->dname, sizeof o->dname);
    if (k->type == TY_SYNTH && (k->engine == EN_BRACKISH || k->engine == EN_BADREC))
        memcpy(o->dname, k->dname, sizeof o->dname);    /* (the dice take a BRACKISH's own name off it, and the undo gives it back: 756) */
    o->nzone = 0;
    if (k->type == TY_SYNTH && k->engine == EN_ZONES) {
        int i;
        o->nzone = k->nzone, o->zsel = k->zsel;
        memcpy(o->zone, k->zone, sizeof o->zone), memcpy(o->zgrp, k->zgrp, sizeof o->zgrp);
        for (i = 0; i < FD_NZONE; i++)
            memcpy(o->zpath[i], k->slot[i].path, sizeof o->zpath[i]);
        memcpy(o->dname, k->dname, sizeof o->dname);
    }
    if (k->type == TY_SYNTH && k->engine == EN_ELASTI) {        /* ELASTICAT's places past the first: their sounds too (review C1) */
        int i;
        for (i = 1; i < FD_NZONE; i++)
            memcpy(o->zpath[i], k->slot[i].path, sizeof o->zpath[i]);
    }
}
static int mod_has(const uint32_t *ids, uint32_t id)
{
    int i;
    for (i = 0; i < FD_NMOD && id; i++)
        if (ids[i] == id)
            return 1;
    return 0;
}
static void chain_put(fd_track *k, const fd_chain *o)
{
    const int was = k->engine;
    k->engine = o->engine, k->preset = o->preset, k->off = o->off, k->seq = o->seq, k->id_seq = o->id_seq, k->id_src = o->id_src;
    memcpy(k->ins, o->ins, sizeof o->ins), memcpy(k->insp, o->insp, sizeof o->insp);
    memcpy(k->synth, o->synth, sizeof o->synth), memcpy(k->id_ins, o->id_ins, sizeof o->id_ins);
    memcpy(k->seqp, o->seqp, sizeof o->seqp);
    memcpy(k->mfx, o->mfx, sizeof o->mfx), memcpy(k->mfxp, o->mfxp, sizeof o->mfxp), memcpy(k->id_mfx, o->id_mfx, sizeof o->id_mfx), k->moff = o->moff;
    memcpy(k->mblob, o->mblob, sizeof o->mblob), memcpy(k->sblob, o->sblob, sizeof o->sblob), memcpy(k->iblob, o->iblob, sizeof o->iblob);
    if (k->type == TY_SYNTH && k->engine != was)
        m_engine_layout(k, was);                        /* STRUM's own pad layout comes and goes with it */
    if (memcmp(k->id_mod, o->id_mod, sizeof o->id_mod) || memcmp(k->mod, o->mod, sizeof o->mod)) {
        /* the step changed the modulators: their mappings as they were, which follow their slots; every other mapping
         * as it is now, since a mapping is no step of undo. Else every mapping stays as it is */
        /* .. and a macro's or another source's mapping onto a modulator comes and goes with that modulator (review B4) */
        fd_map keep[FD_NMAP];
        int i, n = 0;
        for (i = 0; i < k->nmap; i++)
            if (k->map[i].layer != ML_MOD && !(mod_has(k->id_mod, k->map[i].inst) && !mod_has(o->id_mod, k->map[i].inst)))
                keep[n++] = k->map[i];
        for (i = 0; i < o->nmap && n < FD_NMAP; i++)
            if (o->map[i].layer == ML_MOD || (mod_has(o->id_mod, o->map[i].inst) && !mod_has(k->id_mod, o->map[i].inst)))
                keep[n++] = o->map[i];
        memcpy(k->map, keep, sizeof keep[0] * (size_t)n), k->nmap = (uint8_t)n;
    }
    memcpy(k->mod, o->mod, sizeof o->mod), memcpy(k->modp, o->modp, sizeof o->modp), memcpy(k->id_mod, o->id_mod, sizeof o->id_mod), k->modoff = o->modoff;
    if (k->type == TY_SYNTH && (o->engine == EN_MULTI || o->engine == EN_ELASTI))
        memcpy(k->slot[0].path, o->path, sizeof o->path), memcpy(k->dname, o->dname, sizeof o->dname);
    if (k->type == TY_SYNTH && (o->engine == EN_BRACKISH || o->engine == EN_BADREC))
        memcpy(k->dname, o->dname, sizeof o->dname);
    if (k->type == TY_SYNTH && o->engine == EN_ELASTI) {
        int i;
        for (i = 1; i < FD_NZONE; i++)
            memcpy(k->slot[i].path, o->zpath[i], sizeof o->zpath[i]);
    }
    if (k->type == TY_SYNTH && o->engine == EN_ZONES) {
        int i;
        k->nzone = o->nzone, k->zsel = o->zsel;
        memcpy(k->zone, o->zone, sizeof o->zone), memcpy(k->zgrp, o->zgrp, sizeof o->zgrp);
        for (i = 0; i < FD_NZONE; i++)
            memcpy(k->slot[i].path, o->zpath[i], sizeof o->zpath[i]);
        memcpy(k->dname, o->dname, sizeof o->dname);
    }
}
/* an undo group (docs/REFACTOR-SPEC.md 2.2, docs/M0-AUDIT.md 498): every step pushed between u_group_begin and u_group_end is one, under the group's
 * name: the first unjoined, the rest joined to it, so undo, redo and the journal's limit take it whole. At most twenty-seven steps, a row each and sixteen sounds (ARR_GROUP, 604); the command that
 * opens one knows its count before it writes */
static const char *u_gname;
static int u_gn;
void u_own_keep(int t, int c)                           /* slot c of track (or strip) t is about to be written over */
{
    int i, k, hit = 0;
    if (t < 0 || t >= FD_NT + 3 || c < FD_NC || c >= FD_NCA)
        return;
    u_own_put[t] |= 1ull << (c - FD_NC);
    for (i = u_n - 1; i >= 0 && (int32_t)(U[i].id - g_ucmd) > 0; i--)      /* (this command has kept the slot itself as a step of its own: cmd_clip.c's do) */
        if ((U[i].t == t && U[i].c == c) || (t >= FD_NT && U[i].c == -12 && U[i].t == t - FD_NT && U[i].ps == c))
            return;
    for (i = 0; i < u_n && !hit; i++)
        for (k = 0; U[i].c == -10 && U[i].t == t && k < U[i].tl.na && !hit; k++)
            hit = U[i].tl.arr[k].clip == c;
    if (!hit)
        return;
    for (i = 0; i < NOWNK; i++)                         /* (kept already in this command: what it held before the command is what counts) */
        if (g_ownk[i].on && !g_ownk[i].id && g_ownk[i].t == t && g_ownk[i].c == c)
            return;
    for (;;) {
        for (i = 0; i < NOWNK && g_ownk[i].on; i++)
            ;
        if (i < NOWNK)
            break;
        if (!u_n || (int32_t)(U[0].id - g_ucmd) > 0)
            return;                                     /* (no step left that could ask for it; this command's own are never let go) */
        for (k = 1; k < u_n && U[k].j; k++)
            ;
        for (i = 0; i < k; i++)
            u_gone(i);
        memmove(&U[0], &U[k], sizeof U[0] * (size_t)(NUNDO - k));
        u_n -= k;
    }
    g_ownk[i].on = 1, g_ownk[i].id = 0, g_ownk[i].t = (int8_t)t, g_ownk[i].c = (int16_t)c, g_ownk[i].was = m_tclips(&P, t)[c];
}
int u_newest_clip(int t, int c)                         /* 1: the newest step is of clip c of track (or strip) t */
{
    return u_n > 0 && (t < FD_NT ? U[u_n - 1].t == t && U[u_n - 1].c == c : U[u_n - 1].c == -12 && U[u_n - 1].t == t - FD_NT && U[u_n - 1].ps == c);
}
void u_own_seal(int done)                               /* the command is over: what it kept goes with its newest step; refused, or no step kept, it is let go */
{
    int i;
    for (i = 0; i < NOWNK; i++)
        if (g_ownk[i].on && !g_ownk[i].id) {
            if (done && u_n)
                g_ownk[i].id = U[u_n - 1].id;
            else
                g_ownk[i].on = 0;
        }
    g_ucmd = g_uid;
}
/* What an own clip was made from (src) is in a timeline's step too, for all its slots. A step swapped after a kept clip came back took that clip's for the other's, and a
 * redo gave it to the wrong one: so the last that gave a slot its clip says it, once the whole group is done (599) */
static int16_t g_src[FD_NT + 3][FD_NCA - FD_NC];       /* one more than the src; 0: not given back in this group */
static void src_begin(void) { memset(g_src, 0, sizeof g_src); }
static void src_is(int t, int c, int src) { if (t >= 0 && t < FD_NT + 3 && c >= FD_NC && c < FD_NCA) g_src[t][c - FD_NC] = (int16_t)(src + 1); }
static void src_end(void)
{
    int t, c;
    for (t = 0; t < FD_NT + 3; t++)
        for (c = 0; c < FD_NCA - FD_NC; c++)
            if (g_src[t][c])
                m_tclips(&P, t)[c + FD_NC].src = (uint8_t)(g_src[t][c] - 1);
}
static void ownk_swap(uint32_t id)
{
    int i;
    for (i = 0; i < NOWNK; i++)
        if (g_ownk[i].on && g_ownk[i].id == id) {
            fd_clip *const live = &m_tclips(&P, g_ownk[i].t)[g_ownk[i].c];
            u_tmp = *live, *live = g_ownk[i].was, g_ownk[i].was = u_tmp;
            src_is(g_ownk[i].t, g_ownk[i].c, live->src);
            u_own_moved[g_ownk[i].t] |= 1ull << (g_ownk[i].c - FD_NC);
            m_own_drop(m_tl(&P, g_ownk[i].t), m_tclips(&P, g_ownk[i].t));
        }
}
void u_group_begin(const char *name) { u_gname = name ? name : "EDIT", u_gn = 0; }
void u_group_end(void) { u_gname = 0, u_gn = 0; }
int u_group_on(void) { return u_gname != 0; }
static int u_room(const char *what, int t, int c)
{
    int i;
    for (i = u_n; i < u_n + u_r && i < NUNDO; i++)       /* what could be redone can be no longer */
        u_gone(i);
    if (u_n == NUNDO) {                                 /* the oldest step leaves, and the steps joined to it with it: never half a move (Q10, docs/M0-AUDIT.md 388) */
        int k = 1;
        while (k < u_n && U[k].j)
            k++;
        for (i = 0; i < k; i++)
            u_gone(i);
        memmove(&U[0], &U[k], sizeof U[0] * (size_t)(NUNDO - k));
        u_n -= k;
    }
    snprintf(U[u_n].what, sizeof U[u_n].what, "%s", u_gname ? u_gname : what);
    U[u_n].id = ++g_uid ? g_uid : ++g_uid;
    U[u_n].t = (int8_t)t, U[u_n].c = (int8_t)c, U[u_n].ts = 0, U[u_n].j = (uint8_t)(u_gname && u_gn++ > 0 && u_n > 0), U[u_n].rp = 0, U[u_n].mt = -1, U[u_n].msel = -1, U[u_n].msela = -1, U[u_n].rcsel = -1, memset(U[u_n].scb, -1, sizeof U[u_n].scb), memset(U[u_n].kept, 0, sizeof U[u_n].kept);
    U[u_n].non[0] = 0, U[u_n].nat = -1, U[u_n].nby = 0, U[u_n].nrows = 0, U[u_n].nl[0] = -1, U[u_n].hm = 0;
    for (i = 0; i < FD_NT; i++)                         /* every track's chosen clip as the step found it (H2, 501) */
        U[u_n].psel[i] = U[u_n].asel[i] = P.t[i].clip_sel;
    U[u_n].rshape = (uint8_t)(c >= 0 && c < FD_NCA && t >= 0 && t < FD_NT && q_rec_clip(t) == c);      /* kept while REC_CLIP records into it: its shape is the recording's (453) */
    return u_n;
}
void u_push(const char *what, int t, int c)
{
    U[u_room(what, t, c)].snap = P.t[t].clip[c];
    u_n++, u_r = 0;
}
/* A Record pass (docs/mockups/arm/NOTES.md): clip c of track t as it was before the pass first wrote into it. Every
 * clip one pass writes into is one step of undo with the others: a step joined to the one before it if that one is
 * this pass's too (j), so undo and redo take them all at once */
void u_push_rec(int t, int c, int pass)
{
    const int join = u_n > 0 && !u_r && U[u_n - 1].rp == (uint16_t)pass && pass;
    const int i = u_room("RECORD", t, c);
    U[i].snap = P.t[t].clip[c], U[i].rp = (uint16_t)pass, U[i].j = (uint8_t)(join && i > 0);
    u_n++, u_r = 0;
}
static void tl_take(int t, fd_tl *o);
/* .. and track t's timeline as it was before the pass made an item of it its own (615): a step of the pass, joined as the clips are */
void u_push_arr_rec(int t, int pass)
{
    const int join = u_n > 0 && !u_r && U[u_n - 1].rp == (uint16_t)pass && pass;
    const int i = u_room("RECORD", t, -10);
    tl_take(t, &U[i].tl), U[i].rp = (uint16_t)pass, U[i].j = (uint8_t)(join && i > 0);
    u_n++, u_r = 0;
}
/* the newest step is REC_CLIP's own: its undo stops what plays the slot and gives back the chosen clip sel0 (395) */
void u_mark_rec(int sel0) { if (u_n && !u_r) U[u_n - 1].rcsel = (int8_t)sel0; }
int u_rc_t = -1, u_rc_c, u_rc_sel;
int u_depth(void) { return u_n; }
int u_redo_depth(void) { return u_r; }                  /* .. and redone (467's checks) */                      /* the steps that can be undone (461's checks) */
void u_clear(void)
{
    int i;
    for (i = 0; i < u_n + u_r && i < NUNDO; i++)
        u_gone(i);
    u_n = u_r = 0;
}
void u_push_pad(const char *what, int t, int ps)
{
    const int i = u_room(what, t, -2);
    U[i].ps = (int8_t)ps;
    u_n++, u_r = 0;
}
void u_push_tempo(const char *what)
{
    U[u_room(what, 0, -7)].bpm = P.bpm;
    u_n++, u_r = 0;
}
void u_push_launch(const char *what)                    /* -8: the project's LAUNCH AT, kept as ps */
{
    U[u_room(what, 0, -8)].ps = (int8_t)P.launch;
    u_n++, u_r = 0;
}
void u_push_mix(const char *what, int t, int id)        /* -11: a value of track t's mixer: which, as ps, and what it was, as bpm (docs/mockups/move-screen 19) */
{
    const int i = u_room(what, t, -11);
    U[i].ps = (int8_t)id, U[i].bpm = dev_get(t, DV_MIX, id);
    u_n++, u_r = 0;
}
void u_push_colour(const char *what, int t)             /* -15: track t's colour, kept as ps (548) */
{
    U[u_room(what, t, -15)].ps = (int8_t)P.t[t].col;
    u_n++, u_r = 0;
}
static void pads_take(int i, const fd_track *k)
{
    U[i].ps = (int8_t)k->layout, U[i].pb = (int8_t)((k->bend != 0) | k->brange << 1);
    U[i].bpm = k->type == TY_SYNTH && k->engine == EN_JUNE ? k->synth[JU_BEND] : -1;
}
void u_push_pads(const char *what, int t)               /* -16: how track t's pads are laid out: their layout, PAD BEND and BEND RANGE (793), as ps and pb, and a JUNE's own BEND as bpm */
{
    pads_take(u_room(what, t, -16), &P.t[t]);
    u_n++, u_r = 0;
}
static void tl_take(int t, fd_tl *o)                   /* t: a track, or FD_NT + s a strip (515) */
{
    const fd_tline *k = m_tl(&P, t);
    const fd_clip *cl = m_tclips(&P, t);
    int i;
    o->na = k->na, memcpy(o->arr, k->arr, sizeof o->arr), o->napt = k->napt, memcpy(o->apt, k->apt, sizeof o->apt);
    o->nal = k->nal, memcpy(o->al, k->al, sizeof o->al);
    for (i = 0; i < FD_NCO; i++)
        o->src[i] = cl[FD_NC + i].src;
}
static void tl_put(int t, const fd_tl *o)
{
    fd_tline *k = m_tl(&P, t);
    fd_clip *cl = m_tclips(&P, t);
    int i;
    k->na = o->na, memcpy(k->arr, o->arr, sizeof o->arr), k->napt = o->napt, memcpy(k->apt, o->apt, sizeof o->apt);
    {   /* its lanes as kept; how each shows (shown, height) as it is now, where it is still there: the view is no step (516) */
        fd_alane now[FD_NAL];
        const int nn = k->nal;
        int j;
        memcpy(now, k->al, sizeof now);
        k->nal = o->nal, memcpy(k->al, o->al, sizeof k->al);
        for (i = 0; i < k->nal; i++)
            for (j = 0; j < nn; j++)
                if (now[j].inst == k->al[i].inst && now[j].param == k->al[i].param)
                    k->al[i].show = now[j].show, k->al[i].h = now[j].h;
    }
    for (i = 0; i < FD_NCO; i++)
        cl[FD_NC + i].src = o->src[i];
    m_own_drop(k, cl);
}
static void st_take(const fd_project *p, fd_strips *o)
{
    memcpy(o->ret, p->ret, sizeof o->ret), memcpy(o->ret_ins, p->ret_ins, sizeof o->ret_ins), memcpy(o->xk, p->xk, sizeof o->xk);
    o->rnone = p->rnone, o->xoff = p->xoff;
    memcpy(o->retp, p->retp, sizeof o->retp), memcpy(o->xp, p->xp, sizeof o->xp), memcpy(o->fx, p->fx, sizeof o->fx);
    memcpy(o->id_fx, p->id_fx, sizeof o->id_fx), memcpy(o->xid, p->xid, sizeof o->xid), memcpy(o->xblob, p->xblob, sizeof o->xblob);
    memcpy(o->sxm, p->sxm, sizeof o->sxm);
}
/* strip s's parts of a snapshot put back, and nothing of the other two strips' (review: undo of return A's effect took
 * back later turns on return B and the master's DRIVE and GLUE). The master's DRIVE and GLUE and a return's old row of
 * values are knobs, not its effects: they stay as they are */
static void st_put_one(fd_project *p, const fd_strips *o, int s)
{
    const uint16_t m = (uint16_t)(15u << (s * 4));
    s %= 3;
    if (s < 2)
        p->ret[s] = o->ret[s], p->ret_ins[s] = o->ret_ins[s], p->rnone = (uint8_t)((p->rnone & ~(1u << s)) | (o->rnone & 1u << s)),
        memcpy(p->retp[s], o->retp[s], sizeof p->retp[s]), p->id_fx[s] = o->id_fx[s];
    p->xoff = (uint16_t)((p->xoff & ~m) | (o->xoff & m));
    memcpy(p->xk[s], o->xk[s], sizeof p->xk[s]), memcpy(p->xp[s], o->xp[s], sizeof p->xp[s]), memcpy(p->xid[s], o->xid[s], sizeof p->xid[s]);
    memcpy(p->xblob[s], o->xblob[s], sizeof p->xblob[s]);
    p->sxm[s] = o->sxm[s];                              /* (its macros, mappings and modulators: 248) */
}
void u_push_strips(const char *what, int s)             /* -13: strip s's effects, as they were (docs/M0-AUDIT.md 234) */
{
    st_take(&P, &U[u_room(what, s % 3, -13)].st);
    u_n++, u_r = 0;
}
static fd_strips g_sthold;
void u_strips_hold(void) { st_take(&P, &g_sthold); }   /* as they are before a command that may be refused .. */
void u_strips_keep(const char *what, int s)             /* .. and kept as a step of undo once it was not: strip s's */
{
    U[u_room(what, s % 3, -13)].st = g_sthold;
    u_n++, u_r = 0;
}
/* -14: strip s whole, as it was before it became a copy of the other (276): its effects, macros and modulators as -13's,
 * and in one of a few places its clips, the one it has chosen, its level, pan and mute. Two at a time: a third drops the
 * oldest such step, which then does nothing, as a track's whole copy does (NTSN) */
#define NSXN 2
static struct { uint8_t used; fd_clip c[FD_NCA]; fd_tline tl; uint8_t ssel, mute; float lv, pn; } SXN[NSXN];     /* (its timeline and own clips too: 515) */
static void sxn_swap(int k, int s)
{
    static fd_clip tmp;
    int c;
    uint8_t m;
    float f;
    s %= 3;
    static fd_tline tl;
    for (c = 0; c < FD_NCA; c++)
        tmp = P.sclip[s][c], P.sclip[s][c] = SXN[k].c[c], SXN[k].c[c] = tmp;
    tl = P.stl[s], P.stl[s] = SXN[k].tl, SXN[k].tl = tl;
    m = P.ssel[s], P.ssel[s] = SXN[k].ssel, SXN[k].ssel = m;
    if (s < 2) {
        f = P.rlv[s], P.rlv[s] = SXN[k].lv, SXN[k].lv = f;
        f = P.rpn[s], P.rpn[s] = SXN[k].pn, SXN[k].pn = f;
        m = (uint8_t)(P.rmute >> s & 1u), P.rmute = (uint8_t)((P.rmute & ~(1u << s)) | (SXN[k].mute & 1u) << s), SXN[k].mute = m;
    }
}
static void sxn_free(int k) { SXN[k % NSXN].used = 0; }
static const char *u_swap(int i);
void u_undo_drop(void)                                  /* the newest step put back and forgotten: a command refused after keeping it (276) */
{
    if (u_n <= 0)
        return;
    u_swap(u_n - 1);
    u_gone(u_n - 1);
    u_n--, u_r = 0;
}
void u_push_strip_whole(const char *what, int s)
{
    int k, i, c;
    for (k = 0; k < NSXN && SXN[k].used; k++)
        ;
    for (i = 0; k == NSXN && i < u_n + u_r && i < NUNDO; i++)      /* the oldest such step lets its place go */
        if (U[i].c == -14) {
            k = U[i].ps, SXN[k].used = 0, U[i].c = -3;
            break;
        }
    if (k >= NSXN)
        k = 0;
    s %= 3;
    SXN[k].used = 1;
    for (c = 0; c < FD_NCA; c++)
        SXN[k].c[c] = P.sclip[s][c];
    SXN[k].tl = P.stl[s];
    SXN[k].ssel = P.ssel[s], SXN[k].mute = s < 2 ? (uint8_t)(P.rmute >> s & 1u) : 0;
    SXN[k].lv = s < 2 ? P.rlv[s] : 0, SXN[k].pn = s < 2 ? P.rpn[s] : 0;
    i = u_room(what, s, -14);
    st_take(&P, &U[i].st), U[i].ps = (int8_t)k;
    u_n++, u_r = 0;
}
void u_push_sclip(const char *what, int s, int ci)     /* -12: strip s's clip ci, as it was (docs/M0-AUDIT.md 230) */
{
    const int i = u_room(what, s, -12);
    ci = ci < 0 || ci >= FD_NCA ? 0 : ci;               /* (its timeline's own clips too, 16 to 79: 515) */
    U[i].ps = (int8_t)ci, U[i].snap = P.sclip[s % 3][ci];
    u_n++, u_r = 0;
}
/* the newest step, with the steps joined to it, is a clip moved within track (or strip) t from slot from to slot to: an undo or redo of it
 * says so (u_mv_*), so the player follows the clip (C2, docs/M0-AUDIT.md 380) */
int u_mv_t = -1, u_mv_from, u_mv_to, u_mv_sel = -1, u_mv_sela = -1;
/* a group changed track t's chosen clip from sel (before it, as undone) to sela (after it, as done): an undo of it gives back sel, a redo sela
 * (u_sc_*, one a track), where the chosen clip is still as the other left it (a clip moved to another track or deleted: the owner's answer 3, 498;
 * what an undo or a redo itself chose: F3, H2, 501) */
int u_sc_sel[FD_NT], u_sc_sela[FD_NT];
static void u_sc_none(void) { int t; for (t = 0; t < FD_NT; t++) u_sc_sel[t] = -1; }
void u_sel_redo(int t, int sel, int sela)               /* the group just undone (the first that a redo takes): its redo gives sela again where it is still sel */
{
    int i = u_n;
    if (t < 0 || t >= FD_NT || !u_r)
        return;
    for (; i < u_n + u_r && i < NUNDO; i++) {
        if (i > u_n && !U[i].j)
            break;
        U[i].scb[t] = (int8_t)sel, U[i].sca[t] = (int8_t)sela;
    }
}
void u_mark_sel(int t, int sel, int sela)               /* the newest group (just done, or just redone) */
{
    int i = u_n - 1;
    if (t < 0 || t >= FD_NT)
        return;
    while (i >= 0) {
        U[i].scb[t] = (int8_t)sel, U[i].sca[t] = (int8_t)sela;
        if (!U[i].j)
            break;
        i--;
    }
}
void u_mark_move(int t, int from, int to, int sel, int sela)     /* sel, sela: the chosen clip before the move and as the move left it (454) */
{
    int i = u_n - 1;
    while (i >= 0) {
        U[i].mt = (int8_t)t, U[i].mf = (int8_t)from, U[i].mto = (int8_t)to, U[i].msel = (int8_t)sel, U[i].msela = (int8_t)sela;
        if (!U[i].j)
            break;
        i--;
    }
}
/* the steps the next undo (or redo) takes, those joined with it among them: does one of them change clip c of track t, or the track whole (its
 * kind changed or cleared, -5)? A clip of it kept with a pad's sound (-6) or with its chain (a bake after the MIDI effects) counts. A scene's row
 * (-9) is cmd.c's to see to (BETA-18-REVIEW-6 Q6, docs/M0-AUDIT.md 385) */
int u_reaches(int redo, int t, int c)
{
    int i = redo ? u_n : u_n - 1;
    if (redo ? !u_r : !u_n)
        return 0;
    for (;;) {
        if (U[i].t == t && (U[i].c == c || U[i].c == -5 || (U[i].c == -6 && U[i].pb == c) || (U[i].c == -1 && U[i].ps == c + 1)))
            return 1;
        if (redo) {
            if (++i >= u_n + u_r || i >= NUNDO || !U[i].j)
                return 0;
        } else if (!U[i].j || i-- == 0)
            return 0;
    }
}
void u_push_arr(const char *what, int t)                /* -10: track t's timeline (FD_NT + s: a strip's, 515) */
{
    tl_take(t, &U[u_room(what, t, -10)].tl);
    u_n++, u_r = 0;
}
/* .. as one step with the newest, where that is a sound put in a place of the same track (565): both undone, both redone */
void u_push_arr_on(const char *what, int t)
{
    const int on = u_last_place(t) >= 0 && U[u_n - 1].c == -2;
    if (on)
        snprintf(U[u_n - 1].what, sizeof U[u_n - 1].what, "%s", what);
    u_push_arr(what, t);
    if (on && u_n > 1)
        U[u_n - 1].j = 1;
}
/* .. and with d 1 on AUDIO_LAY, the step before those, where it is track t made another kind (an audio track made for a render): all one step, named what (724) */
int u_join_type(int t, const char *what)
{
    int i = u_n - 1;
    if (u_r || i < 1)
        return 0;
    while (i > 0 && U[i].j)                             /* (the first of the newest group) */
        i--;
    if (i < 1 || U[i - 1].c != -5 || U[i - 1].t != t)
        return 0;
    U[i].j = 1;
    snprintf(U[i - 1].what, sizeof U[i - 1].what, "%s", what);
    return 1;
}
void u_push_row(const char *what, int rs)               /* -9: a scene's row, kept by cmd.c as rs */
{
    U[u_room(what, 0, -9)].ps = (int8_t)rs;
    u_n++, u_r = 0;
}
void u_push_swap(const char *what, int t, int a, int b)
{
    const int i = u_room(what, t, -4);
    U[i].ps = (int8_t)a, U[i].pb = (int8_t)b;
    u_n++, u_r = 0;
}
int u_pad_oldest(void)
{
    int i;
    for (i = 0; i < u_n + u_r && i < NUNDO; i++)
        if (U[i].c == -2 || U[i].c == -6) {
            const int ps = U[i].ps, c = U[i].c == -6 ? U[i].pb : -3;
            u_gone(i);
            U[i].c = (int8_t)c;                         /* (a clip given that place's sound: its own step still) */
            return ps;
        }
    return -1;
}
/* The newest step, if it is a place's sound of track t kept by cmd.c and nothing waits to be redone: its number, else
 * -1. A sound put in the same place again goes on in that step (docs/M0-AUDIT.md 132) */
void u_redo_gone(void)                                  /* what waits to be redone: let go, as the next step would (a render called off leaves nothing, 805) */
{
    int i;
    for (i = u_n; i < u_n + u_r && i < NUNDO; i++)
        u_gone(i);
    u_r = 0;
}
int u_newest_is(const char *what, int t)
{
    return u_n && !u_r && U[u_n - 1].t == t && !strcmp(U[u_n - 1].what, what);
}
int u_last_place(int t)
{
    return u_n && !u_r && U[u_n - 1].t == t && (U[u_n - 1].c == -2 || U[u_n - 1].c == -6) ? U[u_n - 1].ps : -1;
}
/* .. and clip c of that track given the sound just put there: the clip as it is joins the step, so one undo gives the
 * clip back what it played and the place what it held */
int u_join_clip(int c, const char *what)
{
    if (!u_n || u_r || U[u_n - 1].c != -2 || c < 0 || c >= FD_NCA)
        return 0;
    if (what)                                           /* (the clip's change names it: CLIP SOUND, GRAB) */
        snprintf(U[u_n - 1].what, sizeof U[u_n - 1].what, "%s", what);
    U[u_n - 1].c = -6, U[u_n - 1].pb = (int8_t)c;
    U[u_n - 1].snap = P.t[U[u_n - 1].t].clip[c];
    return 1;
}
/* the newest step, if it is of that clip, goes by another name: a later change found the clip as that step kept it,
 * so it is the later change the step will undo */
void u_rename(const char *what, int t, int c)
{
    if (u_n && U[u_n - 1].t == t && U[u_n - 1].c == c)
        snprintf(U[u_n - 1].what, sizeof U[u_n - 1].what, "%s", what);
}
/* A track is about to become another kind (docs/M0-AUDIT.md 89): the steps that are of its devices (its chain, its
 * pads) do nothing from now on, since the devices are others; its clips' steps stay. An earlier such change stays
 * too (docs/M0-AUDIT.md 93): a few tracks are kept aside, so an instrument taken out and another added are two steps */
/* step i is of track t's devices: its chain (-1), a pad (-2), pads swapped (-4), a place's sound (-6). Not its clips (c 0 and up), its
 * timeline (-10), its mixer's values (-11), an earlier change of its kind (-5: undone in order, each finds the track it left); nor a strip's
 * steps (-12 to -14, t its strip) or the project's (-7 tempo, -8 LAUNCH AT, -9 scene rows, t 0), whose t is no track's (BETA-18-REVIEW-2
 * R5, docs/M0-AUDIT.md 308) */
static int u_of_devices(int i, int t) { return U[i].t == t && (U[i].c == -1 || U[i].c == -2 || U[i].c == -4 || U[i].c == -6); }
static void u_devices_gone(int t, int to)                /* .. of the first `to` steps */
{
    int i;
    for (i = 0; i < to && i < NUNDO; i++)
        if (u_of_devices(i, t)) {
            const int c = U[i].c == -6 ? U[i].pb : -3;          /* (a clip given a place's sound: the clip's part stays) */
            u_gone(i);
            U[i].c = (int8_t)c;
        }
}
void u_track_devices_gone(int t) { u_devices_gone(t, u_n + u_r); }
void u_type_oldest_gone(void)
{
    int i;
    for (i = 0; i < u_n + u_r && i < NUNDO; i++)
        if (U[i].c == -5 || (U[i].c == -1 && U[i].ts)) {
            if (i < u_n)                                /* (the steps before it are of the devices it would have given back: 808) */
                u_devices_gone(U[i].t, i);
            u_gone(i);
            return;
        }
}
void u_push_type(const char *what, int t, int ts)
{
    U[u_room(what, t, -5)].ps = (int8_t)ts;
    u_n++, u_r = 0;
}
/* QUARTET's sequences with a chain's step of undo (the lead's Phase 1 ruling): 18 KB a track, so a few kept places
 * are shared by the journal's steps; a step whose place was needed by a newer one keeps the chain without them.
 * U[].qs: -1 not kept; -2 the track had none; else the place */
#define NQS 4
static struct { uint16_t qlen[FD_QSEQ], qfresh; fd_qstep qs[FD_QSEQ][FD_QSTEP]; } QSN[NQS], qs_tmp;
static int qs_any(const fd_track *k)
{
    int i;
    for (i = 0; i < FD_QSEQ; i++)
        if (!(k->qfresh >> i & 1) && k->qlen[i])
            return 1;
    return 0;
}
static int qs_slot(void)                                /* a place no step of the journal holds, or -1 */
{
    int i, used = 0;
    for (i = 0; i < u_n + u_r && i < NUNDO; i++)
        if (U[i].c == -1 && U[i].qs >= 0)
            used |= 1 << U[i].qs;
    for (i = 0; i < NQS; i++)
        if (!(used >> i & 1))
            return i;
    return -1;
}
static void qs_copy_out(const fd_track *k, int q)
{
    memcpy(QSN[q].qlen, k->qlen, sizeof k->qlen), QSN[q].qfresh = k->qfresh, memcpy(QSN[q].qs, k->qs, sizeof k->qs);
}
static void qs_clear(fd_track *k) { memset(k->qlen, 0, sizeof k->qlen), k->qfresh = 0; }
static void qs_swap(int i)                              /* the track's sequences and the step's change places */
{
    fd_track *k = &P.t[U[i].t];
    const int q = U[i].qs, now = qs_any(k);
    if (q == -1)
        return;
    if (q == -2) {                                      /* it had none: they go, kept for a redo if there is room */
        const int to = now ? qs_slot() : -2;
        if (to >= 0)
            qs_copy_out(k, to);
        qs_clear(k), U[i].qs = (int8_t)(to == -1 ? -2 : to);
        return;
    }
    if (!now) {
        memcpy(k->qlen, QSN[q].qlen, sizeof k->qlen), k->qfresh = QSN[q].qfresh, memcpy(k->qs, QSN[q].qs, sizeof k->qs);
        U[i].qs = -2;
        return;
    }
    memcpy(qs_tmp.qlen, k->qlen, sizeof k->qlen), qs_tmp.qfresh = k->qfresh, memcpy(qs_tmp.qs, k->qs, sizeof k->qs);
    memcpy(k->qlen, QSN[q].qlen, sizeof k->qlen), k->qfresh = QSN[q].qfresh, memcpy(k->qs, QSN[q].qs, sizeof k->qs);
    QSN[q] = qs_tmp;
}

/* A kit's swap between STEP and LANES (the owner, audit 183): one undo takes back the sequencer and every value the
 * swap copied, its clips' steps' and notes' chance, condition and ratchet. Kept in a few places shared by the
 * journal's steps, as QUARTET's sequences are; a step whose place a newer one needed takes back the sequencer alone.
 * U[].kv: -1 none; else the place */
#define NKV 4
static struct { uint8_t nv[FD_NCA][FD_NN][3], tv[FD_NCA][FD_NS][3]; } KVN[NKV];
static void kv_xchg(uint8_t *a, uint8_t *b) { const uint8_t x = *a; *a = *b, *b = x; }
static void kv_swap(int i)                              /* the track's values and the place's change places */
{
    fd_track *k = &P.t[U[i].t];
    const int q = U[i].kv;
    int c, j;
    if (q < 0)
        return;
    for (c = 0; c < FD_NCA; c++) {
        for (j = 0; j < FD_NN; j++)
            kv_xchg(&k->clip[c].n[j].nch, &KVN[q].nv[c][j][0]), kv_xchg(&k->clip[c].n[j].cond, &KVN[q].nv[c][j][1]), kv_xchg(&k->clip[c].n[j].nrt, &KVN[q].nv[c][j][2]);
        for (j = 0; j < FD_NS; j++)
            kv_xchg(&k->clip[c].t[j].chance, &KVN[q].tv[c][j][0]), kv_xchg(&k->clip[c].t[j].cond, &KVN[q].tv[c][j][1]), kv_xchg(&k->clip[c].t[j].ratch, &KVN[q].tv[c][j][2]);
    }
}
void u_join_kit_values(void)                            /* the newest step, a chain's: the kit's values as they are join it */
{
    int i, q, used = 0;
    fd_track *k;
    if (!u_n || u_r || U[u_n - 1].c != -1)
        return;
    for (i = 0; i < u_n - 1; i++)
        if (U[i].c == -1 && U[i].kv >= 0)
            used |= 1 << U[i].kv;
    for (q = 0; q < NKV && used >> q & 1; q++)
        ;
    if (q == NKV) {                                     /* every place is held: the oldest step that holds one lets it go */
        for (i = 0; i < u_n - 1; i++)
            if (U[i].c == -1 && U[i].kv >= 0) {
                q = U[i].kv, U[i].kv = -1;
                break;
            }
        if (q == NKV)
            return;
    }
    k = &P.t[U[u_n - 1].t];
    {
        int c, j;
        for (c = 0; c < FD_NCA; c++) {
            for (j = 0; j < FD_NN; j++)
                KVN[q].nv[c][j][0] = k->clip[c].n[j].nch, KVN[q].nv[c][j][1] = k->clip[c].n[j].cond, KVN[q].nv[c][j][2] = k->clip[c].n[j].nrt;
            for (j = 0; j < FD_NS; j++)
                KVN[q].tv[c][j][0] = k->clip[c].t[j].chance, KVN[q].tv[c][j][1] = k->clip[c].t[j].cond, KVN[q].tv[c][j][2] = k->clip[c].t[j].ratch;
        }
    }
    U[u_n - 1].kv = (int8_t)q;
}

void u_push_chain_clip(const char *what, int t, int c)
{
    u_push_chain(what, t);
    U[u_n - 1].ps = (int8_t)(c + 1), U[u_n - 1].snap = P.t[t].clip[c];
}
void u_push_chain(const char *what, int t)
{
    const int i = u_room(what, t, -1);
    chain_take(&P.t[t], &U[i].chain);
    U[i].qs = -1, U[i].ps = 0, U[i].kv = -1;            /* (ps: one more than a clip kept with the chain, or 0) */
    if (P.t[t].type == TY_SYNTH && (P.t[t].engine == EN_QUARTET || qs_any(&P.t[t]))) {    /* QUARTET's sequences go with the step (Phase 1 ruling) */
        const int q = qs_any(&P.t[t]) ? qs_slot() : -2;
        if (q >= 0)
            qs_copy_out(&P.t[t], q);
        U[i].qs = (int8_t)(q == -1 ? -1 : q);
    }
    u_n++, u_r = 0;
}
void u_chain_sounds(int ts) { if (u_n && U[u_n - 1].c == -1) U[u_n - 1].ts = (int8_t)(ts + 1); }

/* A mapping made with a clip's edit, a note's first pressure (NOTE_SHAPE, 809): taken out with the step, and made again with it.
 * U[].hm: 0 none; 1 made, hmap which; 2 taken out by the undo, hmap as it was then; 3 it was gone already, and stays so */
void u_join_map(int t, int c, const fd_map *m)
{
    if (u_n && !u_r && u_newest_clip(t, c))
        U[u_n - 1].hm = 1, U[u_n - 1].hmap = *m;
}
void u_push_map(const char *what, int t, const fd_map *m)      /* -17: .. or by itself, on track t: a step of its own */
{
    const int i = u_room(what, t, -17);
    U[i].hm = 1, U[i].hmap = *m;
    u_n++, u_r = 0;
}
static void map_turn(int i)
{
    fd_mm *const mm = &P.t[U[i].t].mm;
    fd_inst in;
    if (U[i].hm == 1) {
        const int at = mm_map_find(mm, U[i].hmap.inst, U[i].hmap.param, ML_EXP), it = at >= 0 && mm->map[at].src == U[i].hmap.src;
        if (it)
            U[i].hmap = mm->map[at], mm_map_del(mm, at);
        U[i].hm = it ? 2 : 3;
    } else if (U[i].hm) {
        if (U[i].hm == 2 && mm->nmap < FD_NMAP && r_find(&P, U[i].t, U[i].hmap.inst, &in) && mm_map_find(mm, U[i].hmap.inst, U[i].hmap.param, ML_EXP) < 0)
            mm->map[mm->nmap++] = U[i].hmap;
        U[i].hm = 1;
    }
}
static const char *u_swap(int i)
{
    u_was_chain = U[i].c < 0 && U[i].c != -7 && U[i].c != -8 && U[i].c != -9 && U[i].c != -10 && U[i].c != -11 && U[i].c != -12 && U[i].c != -13 && U[i].c != -14 && U[i].c != -15 && U[i].c != -16 && U[i].c != -17, u_was_track = U[i].t;
    u_was_what = U[i].what;
    ownk_swap(U[i].id);
    if (U[i].mt >= 0)
        u_mv_t = U[i].mt, u_mv_from = U[i].mf, u_mv_to = U[i].mto, u_mv_sel = U[i].msel, u_mv_sela = U[i].msela;
    if (U[i].rcsel >= 0)
        u_rc_t = U[i].t, u_rc_c = U[i].c, u_rc_sel = U[i].rcsel;
    {
        int t;
        for (t = 0; t < FD_NT; t++)
            if (U[i].scb[t] >= 0)
                u_sc_sel[t] = U[i].scb[t], u_sc_sela[t] = U[i].sca[t];
    }
    if (U[i].c == -3)
        ;
    else if (U[i].c == -7) {                            /* the tempo */
        const float w = P.bpm;
        P.bpm = U[i].bpm, U[i].bpm = w;
    }
    else if (U[i].c == -8) {                            /* the project's LAUNCH AT */
        const int8_t w = (int8_t)P.launch;
        P.launch = (uint8_t)U[i].ps, U[i].ps = w;
    }
    else if (U[i].c == -11) {                           /* a value of a track's mixer */
        const float w = dev_get(U[i].t, DV_MIX, U[i].ps);
        dev_set(U[i].t, DV_MIX, U[i].ps, U[i].bpm), U[i].bpm = w;
    }
    else if (U[i].c == -15) {                           /* a track's colour (548) */
        const int8_t w = (int8_t)P.t[U[i].t].col;
        P.t[U[i].t].col = (uint8_t)U[i].ps, U[i].ps = w;
    }
    else if (U[i].c == -16) {                           /* how a track's pads are laid out (793) */
        fd_track *k = &P.t[U[i].t];
        const int8_t ps = U[i].ps, pb = U[i].pb;
        const float jb = U[i].bpm;
        pads_take(i, k);
        k->layout = (uint8_t)ps, k->bend = pb & 1, k->brange = (uint8_t)(pb >> 1);
        if (jb >= 0 && k->type == TY_SYNTH && k->engine == EN_JUNE)
            k->synth[JU_BEND] = jb;
    }
    else if (U[i].c == -17)                             /* a mapping made by itself (809) */
        map_turn(i);
    else if (U[i].c == -9)
        u_row_swap(U[i].ps);
    else if (U[i].c == -13) {                           /* the strips' effects (234) */
        static fd_strips now;
        st_take(&P, &now), st_put_one(&P, &U[i].st, U[i].t), U[i].st = now;     /* (that strip's alone) */
    }
    else if (U[i].c == -14) {                           /* a strip whole (276): its effects as -13, its clips, level, pan and mute */
        static fd_strips now;
        st_take(&P, &now), st_put_one(&P, &U[i].st, U[i].t), U[i].st = now;
        sxn_swap(U[i].ps % NSXN, U[i].t);
    }
    else if (U[i].c == -12) {                           /* a strip's clip (230) */
        fd_clip *live = &P.sclip[U[i].t % 3][U[i].ps < 0 || U[i].ps >= FD_NCA ? 0 : U[i].ps];
        u_tmp = *live, *live = U[i].snap, U[i].snap = u_tmp;
        src_is(FD_NT + U[i].t % 3, U[i].ps, live->src);
        m_clip_bound(live);
    }
    else if (U[i].c == -10) {                           /* a track's timeline */
        static fd_tl now;
        tl_take(U[i].t, &now), tl_put(U[i].t, &U[i].tl), U[i].tl = now;
    }
    else if (U[i].c == -2)
        u_pad_swap(U[i].ps);
    else if (U[i].c == -6) {                            /* a place's sound, and the clip that was given it */
        fd_clip *live = &P.t[U[i].t].clip[U[i].pb];
        u_pad_swap(U[i].ps);
        u_tmp = *live, *live = U[i].snap, U[i].snap = u_tmp;
        m_clip_bound(live);
    }
    else if (U[i].c == -4)
        u_pads_swap(U[i].t, U[i].ps, U[i].pb);
    else if (U[i].c == -5)
        u_type_swap(U[i].ps);
    else if (U[i].c < 0) {
        fd_chain now;
        chain_take(&P.t[U[i].t], &now);
        if (U[i].ts)                                    /* the places it kept, with their sounds: before the values, which may name places too (a ZONES') */
            u_type_swap(U[i].ts - 1);
        chain_put(&P.t[U[i].t], &U[i].chain);
        U[i].chain = now;
        qs_swap(i);
        kv_swap(i);
        if (U[i].ps > 0) {                              /* a clip changed with the chain: a bake after the MIDI effects (docs/mockups/midifx/NOTES.md 1) */
            fd_clip *live = &P.t[U[i].t].clip[U[i].ps - 1];
            u_tmp = *live, *live = U[i].snap, U[i].snap = u_tmp;
            m_clip_bound(live);
        }
    } else {
        fd_clip *live = &P.t[U[i].t].clip[U[i].c];
        u_tmp = *live;
        *live = U[i].snap;
        U[i].snap = u_tmp;
        src_is(U[i].t, U[i].c, live->src);
        if (U[i].rshape)                                /* kept while REC_CLIP recorded into it: its content as kept, its shape as it is now, all three together, so the take's
                                                           length and its playhead's phase stay; the other side keeps the live clip whole (453) */
            live->la = u_tmp.la, live->lo = u_tmp.lo, live->len = u_tmp.len, live->pages = u_tmp.pages;
        m_clip_bound(live);                             /* (a clip put back is within its bounds, whatever it was kept as: 395) */
        map_turn(i);
    }
    return U[i].what;
}

/* An item an undo or a redo brought back plays a clip that is there: a session slot of its row that is no longer in use, its clip never recorded or gone since
 * the item went, is an empty clip again, as one emptied under its items is (500, 520). That is no step of its own: the other way takes the mark back, where the
 * slot is still empty and no item plays it (689). i: the first step of the group just turned */
static void u_items_kept(int i)
{
    int h, c;
    for (h = 0; h < FD_NT + 3; h++) {
        fd_clip *const cl = m_tclips(&P, h);
        const fd_tline *const tl = m_tl(&P, h);
        const int sel = h < FD_NT ? P.t[h].clip_sel : P.ssel[h - FD_NT];
        for (c = 0; U[i].kept[h] && c < FD_NC; c++)
            if ((U[i].kept[h] >> c & 1) && c != sel && !m_own_refs(tl, c) && fd_clip_blank(&cl[c]))
                cl[c].used = 0;
        U[i].kept[h] = 0;
        for (c = 0; c < tl->na; c++)
            if (tl->arr[c].clip < FD_NC && !cl[tl->arr[c].clip].used)
                cl[tl->arr[c].clip].used = 1, U[i].kept[h] |= (uint16_t)(1u << tl->arr[c].clip);
    }
}
const char *u_undo(void)
{
    const char *w;
    uint8_t now[FD_NT];
    int t;
    u_mv_t = -1, u_rc_t = -1, u_sc_none(), u_note_none();
    if (!u_n)
        return 0;
    for (t = 0; t < FD_NT; t++)
        now[t] = P.t[t].clip_sel;
    src_begin();
    do                                                  /* (a step joined to the one before it goes with it) */
        u_n--, u_r++, w = u_swap(u_n), u_note_was(u_n, -1);
    while (u_n && U[u_n].j);
    src_end();
    u_items_kept(u_n);
    memcpy(U[u_n].asel, now, sizeof now);               /* (the chosen clips as the undo found them: what its redo is to compare with, 501) */
    u_turns++;
    return w;
}
/* the chosen clip of track t before the group the last undo took (redo 0), or as the undo of the group the last redo took found it (redo 1) (H2, 501) */
int u_sel_before(int redo, int t)
{
    int i = u_n - 1;
    if (t < 0 || t >= FD_NT)
        return -1;
    if (!redo)
        return u_r ? U[u_n].psel[t] : -1;
    if (i < 0)
        return -1;
    while (i > 0 && U[i].j)
        i--;
    return U[i].asel[t];
}

const char *u_redo(void)
{
    const int first = u_n;
    const char *w;
    u_mv_t = -1, u_rc_t = -1, u_sc_none(), u_note_none();
    if (!u_r)
        return 0;
    src_begin();
    do
        u_note_was(u_n, 1), u_r--, w = u_swap(u_n++);
    while (u_r && U[u_n].j);
    src_end();
    u_items_kept(first);
    u_turns++;
    return w;
}

/* a track's (its macros' and modulators' piece, fd_mm, as a strip's: part 37, docs/M0-AUDIT.md 248) */
void m_mod_set(fd_track *t, int slot, int kind) { mm_mod_set(&t->mm, slot, kind); }
int m_mod_n(const fd_track *t) { return mm_mod_n(&t->mm); }
int m_mod_add(fd_track *t, int at, int kind) { return mm_mod_add(&t->mm, at, kind); }
void m_mod_del(fd_track *t, int at) { mm_mod_del(&t->mm, at); }
void m_mod_move(fd_track *t, int from, int to) { mm_mod_move(&t->mm, from, to); }
void m_mod_pack(fd_track *t) { mm_mod_pack(&t->mm); }
int m_map_find(const fd_track *t, uint32_t inst, int param, int layer) { return mm_map_find(&t->mm, inst, param, layer); }
int m_map_find_mod(const fd_track *t, uint32_t inst, int param, int src) { return mm_map_find_mod(&t->mm, inst, param, src); }
void m_map_del(fd_track *t, int i) { mm_map_del(&t->mm, i); }
