/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A note's shape (docs/M0-AUDIT.md 809): a bend and a pressure of its own over the time it sounds. Its eight values as
 * they are kept, read and set; the line they draw; which note of a chord goes to which of the next one; and what stands
 * in the way, in words. Nothing here plays: core/seq.c does, by these. The numbers are the mock-up's
 * (docs/mockups/note-bends/model.js), and tools/shapetest.c holds the two side by side. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "quartet.h"
#include "strum.h"
#include "waves.h"

const float M_SHAPE_LO[NB_N] = { -24, 5, 5, -24, 0, -100, 0, 0 };
const float M_SHAPE_HI[NB_N] = { 24, 100, 100, 24, 1, 100, 100, 100 };
const float M_SHAPE_PLAIN[NB_N] = { 0, 25, 40, 0, 0, 0, 0, 0 };

/* ------------------------------------------------------------------ the eight values */
int m_sh_any(const fd_shape *s) { return s->a || s->b || s->i || s->o || s->c || s->p || s->q || s->n; }
int m_sh_heard(const fd_shape *s) { return s->a || s->n || s->b || s->p || s->q; }
void m_sh_read(const fd_shape *s, float v[NB_N])
{
    v[NB_START] = (float)s->a / 10.0f, v[NB_IN] = s->i ? s->i : M_SHAPE_PLAIN[NB_IN], v[NB_OUT] = s->o ? s->o : M_SHAPE_PLAIN[NB_OUT];
    v[NB_END] = (float)s->b / 10.0f, v[NB_NEXT] = s->n != 0, v[NB_CURVE] = s->c, v[NB_PRESS0] = s->p, v[NB_PRESS1] = s->q;
}
void m_sh_set(fd_shape *s, int d, float v)
{
    int w;
    if (d < 0) {
        memset(s, 0, sizeof *s);
        return;
    }
    if (d >= NB_N)
        return;
    if (!(v == v))                                      /* (no number: as a plain note has it) */
        v = M_SHAPE_PLAIN[d];
    v = v < M_SHAPE_LO[d] ? M_SHAPE_LO[d] : v > M_SHAPE_HI[d] ? M_SHAPE_HI[d] : v;
    w = (int)lroundf(d == NB_START || d == NB_END ? v * 10 : v);
    switch (d) {
    case NB_START: s->a = (int16_t)w; break;
    case NB_IN: s->i = (uint8_t)(w == (int)M_SHAPE_PLAIN[NB_IN] ? 0 : w); break;       /* (kept as 0 where it is the plain one: all zeros is a plain note) */
    case NB_OUT: s->o = (uint8_t)(w == (int)M_SHAPE_PLAIN[NB_OUT] ? 0 : w); break;
    case NB_END: s->b = (int16_t)w, s->n = 0; break;    /* (an END set by hand: it goes there, and to no note) */
    case NB_NEXT: s->n = v > 0.5f; break;
    case NB_CURVE: s->c = (int8_t)w; break;
    case NB_PRESS0: s->p = (uint8_t)w; break;
    default: s->q = (uint8_t)w; break;
    }
}
_Static_assert(sizeof(fd_note) == 18, "a note is eighteen bytes");       /* (two more are 1.35 MB of every project) */
fd_shape m_shape_of(const fd_note *n)
{
    const fd_shape s = { n->sa, n->sb, n->si, n->so, n->sc, n->sp, n->sq, n->sn };
    return s;
}
void m_shape_give(fd_note *n, const fd_shape *s)
{
    n->sa = s->a, n->sb = s->b, n->si = s->i & 127, n->so = s->o, n->sc = s->c, n->sp = s->p, n->sq = s->q, n->sn = s->n != 0;
}
int m_shaped(const fd_note *n)
{
    const fd_shape s = m_shape_of(n);
    return m_sh_any(&s);
}
void m_shape(const fd_note *n, float v[NB_N])
{
    const fd_shape s = m_shape_of(n);
    m_sh_read(&s, v);
}
void m_shape_set(fd_note *n, int d, float v)
{
    fd_shape s = m_shape_of(n);
    m_sh_set(&s, d, v), m_shape_give(n, &s);
}
void m_sh_bytes(const fd_shape *s, uint8_t b[FD_SHBYTES])
{
    float v[NB_N];
    m_sh_read(s, v);
    b[0] = (uint8_t)(s->a & 255), b[1] = (uint8_t)(s->a >> 8 & 255), b[2] = (uint8_t)((int)v[NB_IN] | (s->n ? 128 : 0)), b[3] = (uint8_t)v[NB_OUT];
    b[4] = (uint8_t)(s->b & 255), b[5] = (uint8_t)(s->b >> 8 & 255), b[6] = (uint8_t)s->c, b[7] = s->p, b[8] = s->q;
}
void m_sh_from(fd_shape *s, const uint8_t b[FD_SHBYTES])
{
    memset(s, 0, sizeof *s);
    m_sh_set(s, NB_START, (float)(int16_t)(b[0] | b[1] << 8) / 10.0f), m_sh_set(s, NB_IN, b[2] & 127), m_sh_set(s, NB_OUT, b[3]);
    m_sh_set(s, NB_END, (float)(int16_t)(b[4] | b[5] << 8) / 10.0f), m_sh_set(s, NB_NEXT, b[2] >> 7), m_sh_set(s, NB_CURVE, (int8_t)b[6]);
    m_sh_set(s, NB_PRESS0, b[7]), m_sh_set(s, NB_PRESS1, b[8]);
}

/* ------------------------------------------------------------------ the line */
float m_sh_curve(float u, float c)                      /* c -1 to 1 */
{
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    return c == 0 ? u : c > 0 ? 1 - powf(1 - u, 1 + 4 * c) : powf(u, 1 - 4 * c);
}
float m_sh_bend(const fd_shape *s, float x, float end, int come)
{
    const float i = (s->i ? s->i : M_SHAPE_PLAIN[NB_IN]) / 100.0f, o = (s->o ? s->o : M_SHAPE_PLAIN[NB_OUT]) / 100.0f, c = (float)s->c / 100.0f;
    float v = 0;
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    if (!come && s->a && x < i)
        v += (float)s->a / 10.0f * (1 - m_sh_curve(x / i, c));
    if (end != 0 && x > 1 - o)
        v += end * m_sh_curve((x - 1 + o) / o, c);
    return v;
}
float m_sh_press(const fd_shape *s, float x)
{
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    return ((float)s->p + (float)(s->q - s->p) * x) / 100.0f;
}
float m_shape_bend(const fd_note *n, float x, float end, int come)
{
    const fd_shape s = m_shape_of(n);
    return m_sh_bend(&s, x, end, come);
}
float m_shape_press(const fd_note *n, float x)
{
    const fd_shape s = m_shape_of(n);
    return m_sh_press(&s, x);
}

/* ------------------------------------------------------------------ who goes to whom */
/* a[0..n) and b[0..m) from the lowest: which of b each of a goes to. No two cross, and the ways are together the shortest
 * there are; with more here than there, several may go to one. Of two answers as short, the lower notes' (as model.js) */
void m_sh_pairs(const uint8_t *a, int n, const uint8_t *b, int m, uint8_t *to)
{
    int cost[FD_CHORD + 1][FD_CHORD + 1], at[FD_CHORD][FD_CHORD + 1], i, j, t;
    n = n > FD_CHORD ? FD_CHORD : n, m = m > FD_CHORD ? FD_CHORD : m;
    if (n < 1 || m < 1)
        return;
    for (j = 0; j <= m; j++)
        cost[n][j] = 0;
    for (i = n - 1; i >= 0; i--)
        for (j = 0; j <= m; j++) {
            cost[i][j] = 1 << 20, at[i][j] = m - 1;
            for (t = j; t < m && !(n <= m && m - t < n - i); t++) {
                const int way = a[i] < b[t] ? b[t] - a[i] : a[i] - b[t], c = way + cost[i + 1][n <= m ? t + 1 : t];
                if (c < cost[i][j])
                    cost[i][j] = c, at[i][j] = t;
            }
        }
    for (i = j = 0; i < n; i++) {
        to[i] = (uint8_t)at[i][j];
        j = n <= m ? at[i][j] + 1 : at[i][j];
    }
}
/* the notes of a step from the lowest, as places in the clip's list: how many */
int m_step_chord(const fd_clip *c, int step, int idx[FD_CHORD])
{
    int i, j, n = m_step_notes(c, step, idx);
    n = n > FD_CHORD ? FD_CHORD : n;
    for (i = 1; i < n; i++) {
        const int x = idx[i];
        for (j = i; j > 0 && c->n[idx[j - 1]].pitch > c->n[x].pitch; j--)
            idx[j] = idx[j - 1];
        idx[j] = x;
    }
    return n;
}
/* the step TO NEXT goes to from step s, for a picture: the next one with notes the way the clip runs, over the steps a
 * triplet page has not and round the loop; s itself where there is no other. gap: how many steps on it is. There and
 * back is drawn as going forward, and RANDOM too. -1: s is not in the loop, or has no notes and there are none */
int m_next_chord(const fd_clip *c, int s, int *gap)
{
    const int n = c->len, a = m_clip_start(c), by = c->dir == DIR_REV ? -1 : 1;
    int i, pos = s - a, went = 0;
    if (gap)
        *gap = 0;
    if (n < 1 || pos < 0 || pos >= n)
        return -1;
    for (i = 0; i < n; i++) {
        pos = ((pos + by) % n + n) % n;
        if (m_dead(c, a + pos))
            continue;
        went++;
        if (m_step_notes(c, a + pos, 0)) {
            if (gap)
                *gap = went;
            return a + pos;
        }
    }
    return -1;
}
int m_pairs(const fd_clip *c, int step, fd_pair out[FD_CHORD], int *to, int *gap)
{
    int ia[FD_CHORD], ib[FD_CHORD], i;
    uint8_t a[FD_CHORD], b[FD_CHORD], w[FD_CHORD];
    const int n = m_step_chord(c, step, ia), s2 = m_next_chord(c, step, gap), m = s2 < 0 ? 0 : m_step_chord(c, s2, ib);
    if (to)
        *to = s2;
    if (!m)
        return 0;
    for (i = 0; i < n; i++)
        a[i] = c->n[ia[i]].pitch;
    for (i = 0; i < m; i++)
        b[i] = c->n[ib[i]].pitch;
    m_sh_pairs(a, n, b, m, w);
    for (i = 0; i < n; i++)
        out[i].from = a[i], out[i].to = b[w[i]];
    return n;
}

/* ------------------------------------------------------------------ what it does on a track */
static int bends_each(const fd_track *k) { return m_bends(k) && (k->type != TY_SYNTH || k->engine < EN_N || r_shapein(k->engine)); }      /* (one from outside may bend, and know nothing of the places a shaped note has) */
int m_shape_has(const fd_track *k)
{
    if (k->type == TY_KIT || k->type == TY_AUDIO)
        return SHH_NONE;
    if (bends_each(k) || k->mo == FD_MPE)               /* (MIDI OUT as MPE: the synth out there bends, whatever plays here) */
        return SHH_BOTH;
    return k->type == TY_SYNTH ? SHH_PRESS : SHH_NONE;
}
const char *m_shape_why(const fd_track *k)
{
    return k->type == TY_KIT ? "A kit's notes do not bend" : k->type == TY_AUDIO ? "An audio track has no notes" : m_shape_has(k) == SHH_BOTH ? 0 : "This instrument does not bend";
}

const char *const FD_NX_WORD[NX_N] = { "", "MIDI FX", "OTHER TRACK", "MIDI OUT", "STRUCK SOUND", "ONE BEND", "TOO FAR" };
const char *const FD_NX_SAY[NX_N] = { "", "a MIDI effect needs the note", "another track plays it", "it goes out as MIDI", "this sound is struck", "this instrument has one bend", "it is more than 48 semitones away" };
int m_next_why(const fd_track *k)
{
    int i;
    for (i = 0; i < FD_NMFX; i++)
        if (k->mfx[i] != MZ_NONE && !(k->moff >> i & 1) && !m_mfx_shows(k->mfx[i]) && r_type_mfx(k->mfx[i]))
            return NX_MIDI_FX;
    if (k->evs)
        return NX_OTHER_TRACK;
    if (k->mo && k->mo != FD_MPE)
        return NX_MIDI_OUT;
    if (k->type == TY_SAMPLER)
        return k->slot[0].p[SM_MODE] < 0.5f ? NX_STRUCK : NX_CARRY;
    if (k->type != TY_SYNTH)
        return NX_CARRY;
    if (k->engine == EN_PLUCK || k->engine == EN_STRUM || k->engine == EN_BRACKISH)
        return NX_STRUCK;
    return k->engine == EN_ELASTI || !bends_each(k) ? NX_ONE_BEND : NX_CARRY;
}
int m_way_why(const fd_track *k, int from, int to)
{
    const int w = m_next_why(k);
    return w ? w : abs(to - from) > FD_NX_FAR ? NX_TOO_FAR : NX_CARRY;
}
int m_note_why(const fd_track *k, const fd_clip *c, int i)
{
    fd_pair p[FD_CHORD];
    int to, gap, j;
    const int n = i >= 0 && i < c->nn ? m_pairs(c, c->n[i].step, p, &to, &gap) : 0;
    for (j = 0; j < n; j++)
        if (p[j].from == c->n[i].pitch)
            return m_way_why(k, p[j].from, p[j].to);
    return m_next_why(k);
}

/* Pressure has to do something (NOTE-BENDS 3.4). JUNE, BRACKISH and BAD RECEPTION hear it as they come. QUARTET, STRUM and WAVES
 * have a place for it and hear it once it is given a job there: a cable FROM PRESS, FORCE BY on PRESS, a row of the MATRIX that
 * PRESSURE moves (810). Any other, and these three without one, play it by a mapping */
static int own_press(const fd_track *k)
{
    int i;
    if (k->type != TY_SYNTH)
        return 0;
    switch (k->engine) {
    case EN_JUNE: case EN_BRACKISH: case EN_BADREC: return 1;
    case EN_STRUM: return k->synth[ST_FORCE] >= 0.5f;                    /* (VEL, PRESS) */
    case EN_QUARTET:
        for (i = 0; i < QT_NCABLE; i++)
            if ((int)(k->synth[QT_C0 + 3 * i] + 0.5f) == QO_PRESS && (int)(k->synth[QT_C0 + 3 * i + 1] + 0.5f) != QI_NONE)
                return 1;
        return 0;
    case EN_WAVES:
        for (i = 0; i < 8; i++)
            if ((int)(k->synth[WV_M0 + 3 * i] + 0.5f) == WM_PRESS && (int)(k->synth[WV_M0 + 3 * i + 1] + 0.5f) != WT_NONE)
                return 1;
        return 0;
    default: return 0;
    }
}
static int is_on(const fd_track *k, uint32_t inst)     /* the track has that device still: a mapping of one that went stays in its list, for undo */
{
    int i, on = inst == k->id_src || inst == k->id_mix || inst == k->id_seq;
    for (i = 0; i < FD_NINS; i++)
        on |= k->ins[i] != IN_NONE && k->id_ins[i] == inst;
    for (i = 0; i < FD_NMFX; i++)
        on |= k->mfx[i] != MZ_NONE && k->id_mfx[i] == inst;
    for (i = 0; i < FD_NMOD; i++)
        on |= k->mod[i] != MO_NONE && k->id_mod[i] == inst;
    return on;
}
const fd_map *m_press_map(const fd_track *k)
{
    int i;
    for (i = 0; i < k->nmap; i++)
        if (k->map[i].layer == ML_EXP && k->map[i].src == XS_PRESS && is_on(k, k->map[i].inst))
            return &k->map[i];
    return 0;
}
int m_press_heard(const fd_track *k)
{
    return m_shape_has(k) == SHH_NONE ? PH_NONE : own_press(k) ? PH_OWN : m_press_map(k) ? PH_MAPPED : PH_NOT_MAPPED;
}
/* the value a first pressure moves: the first the instrument has of CUTOFF, BRIGHTNESS, TONE, the FM amount, LEVEL. Each is
 * looked for by its label and by the name it is spoken by, among the values that turn smoothly, and counts only where it has room for
 * a fifth more as it stands now: a filter that is open has none, so LEVEL is next. One that the wheel or the bend moves is passed over too: it has room for one of
 * the hand's sources, and that would go. -1: it has none */
#define ROOM 0.1999f            /* (a fifth, and a value at 0.8 has it) */
static int by_hand(const fd_track *k, int id)
{
    int i, on = 0;
    for (i = 0; i < k->nmap; i++)
        on |= k->map[i].layer == ML_EXP && k->map[i].inst == k->id_src && k->map[i].param == id;
    return on;
}
int m_press_param(const fd_track *k)
{
    static const char *const WANT[5][4] = { { "CUTOFF", "Cutoff", "Filter Frequency", "CUTOFF 1" }, { "BRIGHTNESS", "BRIGHT", "Brightness", 0 }, { "TONE", "Tone", 0, 0 }, { "INDEX", "Modulation Index", 0, 0 }, { "LEVEL", "Level", 0, 0 } };
    const fd_devtype *ty = k->type == TY_SAMPLER ? r_type(DT_SAMPLER) : k->type == TY_SYNTH ? r_type_engine(k->engine) : 0;
    const float *const now = k->type == TY_SAMPLER ? k->slot[0].p : k->synth;
    int w, i, j;
    if (!ty || !ty->dev)
        return -1;
    for (w = k->type == TY_SAMPLER && k->slot[0].p[SM_FILT] < 0.5f ? 4 : 0; w < 5; w++)        /* (a sampler with its filter off: its LEVEL) */
        for (i = 0; i < ty->dev->npar; i++) {
            const fd_param *q = &ty->dev->par[i];
            for (j = 0; j < 4 && WANT[w][j]; j++)
                if (q->kind == K_CONT && 1 - now[q->id] >= ROOM && (!strcmp(q->label, WANT[w][j]) || !strcmp(q->name, WANT[w][j])) && !by_hand(k, q->id))
                    return q->id;
        }
    return -1;
}
int m_press_any(const fd_track *k)                      /* a note of the track, or its shape for new notes, has a pressure */
{
    int c, i;
    if (k->defshape.p || k->defshape.q)
        return 1;
    for (c = 0; c < FD_NCA; c++)
        for (i = 0; i < k->clip[c].nn; i++)
            if (k->clip[c].n[i].sp || k->clip[c].n[i].sq)
                return 1;
    return 0;
}
