/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What moves a note's values (docs/M0-AUDIT.md 80): a device's random sources, given new numbers by each note, and
 * what the hand does to a track (how hard a note is struck, the two wheels, pressure). The mappings themselves are
 * the project's (core.h, fd_map); this is the part that reads them as a note starts and as it sounds. A kit's macros
 * are not here: a macro writes the values it holds (model.c, m_mac_apply), so a voice hears them as it hears a knob.
 *
 * All of it is the audio thread's. Nothing here takes memory or a lock. */
#include <string.h>

#include "core.h"
#include "device.h"

static float g_x[FD_NT][XS_N];                          /* what the hand is doing on each track, 0..1; the pitch wheel rests at a half */
static float g_roll[FD_NT][FD_NSLOT][FD_NRND];           /* each device's random sources as its newest note found them */
static float g_froll[FD_NT + 3][FD_NRND];               /* the track's random sources as its newest note found them, for the devices no note carries (review B6); FD_NT + s a strip's, by its newest on step (248) */
static uint8_t g_pre[FD_NT][FD_NSLOT];                   /* its sources were given numbers for a note that has yet to sound (md_late) */
static uint32_t g_rng;
static struct { int t; uint32_t inst; const float *roll; float vel; } g_cur;     /* the note md_note was last told of */

static float rnd01(void)
{
    g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5;
    return (float)(g_rng >> 8) * (1.0f / 16777216.0f);
}

void md_init(void)
{
    int t;
    memset(g_x, 0, sizeof g_x), memset(g_roll, 0, sizeof g_roll), memset(g_pre, 0, sizeof g_pre), memset(g_froll, 0, sizeof g_froll);
    for (t = 0; t < FD_NT; t++)
        g_x[t][XS_BEND] = 0.5f;
    g_rng = 0x9E3779B9u;
    memset(&g_cur, 0, sizeof g_cur);
    g_cur.roll = g_roll[0][0];
}

static float g_cc11[FD_NT];
float md_cc11(int t) { return t >= 0 && t < FD_NT ? g_cc11[t] : 0; }
void md_cc11_set(int t, float v) { if (t >= 0 && t < FD_NT) g_cc11[t] = v < 0 ? 0 : v > 1 ? 1 : v; }
void md_expr_set(int t, int src, float v)
{
    if (t >= 0 && t < FD_NT && src > XS_VEL && src < XS_N)
        g_x[t][src] = v < 0 ? 0 : v > 1 ? 1 : v;
}
float md_expr(int t, int src) { return t >= 0 && t < FD_NT && src >= 0 && src < XS_N ? g_x[t][src] : 0; }
float md_far_rnd(int t, int src) { return t >= 0 && t < FD_NT + 3 && src >= 0 && src < FD_NRND ? g_froll[t][src] : 0; }
void md_strip_roll(int s)                               /* a strip's on step: its random sources given new numbers, where any is mapped (part 37; 248) */
{
    const fd_mm *k = &P.sxm[s % 3];
    int i, any = 0;
    for (i = 0; i < k->nmap && !any; i++)
        any = k->map[i].layer == ML_RND && !(k->map[i].flags & MF_OFF);
    for (i = 0; i < FD_NRND && any; i++)
        g_froll[FD_NT + s % 3][i] = rnd01();
}
const float *md_rolled(int t, int slot) { return g_roll[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)]; }

/* a random source as a mapping reads it: 0..1, or both ways about nothing */
static float rsrc(const fd_map *m, const float *roll)
{
    const float r = roll[m->src & (FD_NRND - 1)];
    return m->flags & MF_BI ? 2 * r - 1 : r;
}
static int on_rnd(const fd_map *m, uint32_t inst) { return m->inst == inst && m->layer == ML_RND && !(m->flags & MF_OFF); }

void md_note(int t, int slot, uint32_t inst, int *vel)
{
    const fd_track *k = &P.t[t];
    int i, any = 0, far = 0;
    slot &= FD_NSLOT - 1;
    for (i = 0; i < k->nmap && !far; i++)               /* a random source on a device no note carries: the same number there, each note (review B6) */
        far = k->map[i].layer == ML_RND && !(k->map[i].flags & MF_OFF) && m_map_far(k, k->map[i].inst);
    for (i = 0; i < k->nmap && !any; i++)
        any = on_rnd(&k->map[i], inst);
    if ((any || far) && !g_pre[t][slot])
        for (i = 0; i < FD_NRND; i++)
            g_roll[t][slot][i] = rnd01();
    if (far)
        memcpy(g_froll[t], g_roll[t][slot], sizeof g_froll[t]);
    g_pre[t][slot] = 0;
    g_cur.t = t, g_cur.inst = inst, g_cur.roll = g_roll[t][slot];
    for (i = 0; i < k->nmap && any; i++)
        if (on_rnd(&k->map[i], inst) && k->map[i].param == MP_VEL) {       /* how hard: from nothing to twice as hard */
            const float f = (float)*vel * (1 + k->map[i].a * rsrc(&k->map[i], g_cur.roll));
            *vel = f < 1 ? 1 : f > 127 ? 127 : (int)(f + 0.5f);
        }
    g_cur.vel = g_x[t][XS_VEL] = (float)*vel / 127.0f;
}

/* w: 0, or a bit for every value (FD_NINSTV of them) where the first 32 are not enough */
static uint32_t offs(float *add, int np, uint32_t *w)
{
    const fd_track *k = &P.t[g_cur.t];
    uint32_t mask = 0;
    int i;
    memset(add, 0, sizeof(float) * (size_t)np);
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        float by;
        if (m->inst != g_cur.inst || (m->flags & MF_OFF) || m->param >= np || m->param >= (w ? FD_NINSTV : 32))
            continue;
        if (m->layer == ML_RND)
            by = m->a * rsrc(m, g_cur.roll);
        else if (m->layer == ML_EXP && m->src == XS_VEL)
            by = m->a * g_cur.vel;
        else
            continue;
        add[m->param] += by;
        if (m->param < 32)
            mask |= 1u << m->param;
        if (w)
            w[m->param >> 5] |= 1u << (m->param & 31);
    }
    return mask;
}

static uint32_t live(int t, uint32_t inst, float *add, int np, uint32_t *w)
{
    const fd_track *k = &P.t[t];
    uint32_t mask = 0;
    int i;
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        if (m->inst != inst || m->layer != ML_EXP || m->src == XS_VEL || m->src >= XS_N || (m->flags & MF_OFF) || m->param >= np || m->param >= (w ? FD_NINSTV : 32))
            continue;
        add[m->param] += m->a * (m->src == XS_BEND ? 2 * g_x[t][XS_BEND] - 1 : g_x[t][m->src]);
        if (m->param < 32)
            mask |= 1u << m->param;
        if (w)
            w[m->param >> 5] |= 1u << (m->param & 31);
    }
    return mask;
}

uint32_t md_offs(float *add, int np) { return offs(add, np, 0); }
uint32_t md_live(int t, uint32_t inst, float *add, int np) { return live(t, inst, add, np, 0); }
void md_offs_wide(float *add, int np) { uint32_t w[FD_NINSTV / 32] = { 0 }; offs(add, np, w); }
void md_wide(int t, uint32_t inst, float *add, int np, uint32_t *w)
{
    memset(w, 0, sizeof(uint32_t) * (FD_NINSTV / 32));
    offs(add, np, w), live(t, inst, add, np, w);
}

int md_late(int t, int pitch)
{
    const fd_track *k = &P.t[t];
    const int slot = k->type == TY_KIT ? (pitch - 36) & (FD_NPAD - 1) : 0;
    const uint32_t inst = m_src_inst(k, slot);
    int i;
    for (i = 0; i < k->nmap; i++)
        if (on_rnd(&k->map[i], inst) && k->map[i].param == MP_TIME) {
            float ms;
            int j;
            for (j = 0; j < FD_NRND; j++)
                g_roll[t][slot][j] = rnd01();
            g_pre[t][slot] = 1;                         /* the note takes these when it sounds, so what follows the same source moves with its timing */
            ms = k->map[i].a * rsrc(&k->map[i], g_roll[t][slot]) * FD_LATE_MS;
            return ms <= 0 ? 0 : (int)(ms * 0.001f * P.bpm / 60.0f * 4.0f * FD_STEP + 0.5f);     /* a throw the early way lands on time: a note cannot sound before it is asked for */
        }
    return 0;
}
