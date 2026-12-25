/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What moves a note's values (docs/M0-AUDIT.md 80): a device's random sources, given new numbers by each note, and
 * what the hand does to a track (how hard a note is struck, the two wheels, pressure). The mappings themselves are
 * the project's (core.h, fd_map); this is the part that reads them as a note starts and as it sounds. A kit's macros
 * are not here: a macro writes the values it holds (model.c, m_mac_apply), so a voice hears them as it hears a knob.
 *
 * All of it is the audio thread's. Nothing here takes memory or a lock. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "device.h"

static float g_x[FD_NT][XS_N];                          /* what the hand is doing on each track, 0..1; the pitch wheel rests at a half */
static float g_out[FD_NT][XS_N], g_out11[FD_NT];        /* .. and what the track hears of it past its MIDI effects, where one from outside is at work (md_out, 806) */
static uint8_t g_outs[FD_NT];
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

/* The bend (docs/M0-AUDIT.md 794). The pitch wheel's place is moved here, a stretch of sound at a time, so nothing that hears it jumps: a hand on the pads
 * sets where it goes and how fast, a keyboard's wheel is a hand that is there in WHEEL_MS, a hand let go lets it spring back, and with no hand on it it
 * is where the clip's lane BEND has it, or at rest. g_x[t][XS_BEND] is always where it is now */
#define WHEEL_MS 10.0f          /* from one of a wheel's places to the next: as long as they are apart, from this .. */
#define WHEEL_FAR 30.0f         /* .. to this (a page tells of a finger sixty times a second), so that it neither stops between two nor steps */
#define SPRING_MS 80.0f         /* let go: back in so long, from wherever it was */
#define LANE_MS 6.0f            /* a lane's own step: from an end to the other in so long */
static struct { float to, rate, from, st; int left, since; uint8_t hand; } g_b[FD_NT];     /* rate: a frame, of 0..1; left: frames still to go, where the time is what is set; since: how long ago a wheel's last place came; from, st: in semitones, as this stretch begins and as it ends */
float md_st[2];
/* each note's own bend and pressure (docs/M0-AUDIT.md 807): the rows, where each bend is on its way to, and which place each pitch last began at */
static fd_each g_e[FD_NT][FD_NEACH];
static float g_eto[FD_NT][FD_NEACH];
static uint8_t g_eon[FD_NT], g_ekey[FD_NT][128];        /* on: something in the track's row is not at rest: 1 among the MIDI effects' places, 2 among the sequencer's (FD_SEQCH on, 809) */
static const fd_each E0[FD_NEACH];
const fd_each *md_ch = E0;
void md_each(int t, int ch, float semis, float press)
{
    if (t < 0 || t >= FD_NT || ch < 1 || ch >= FD_NEACH)
        return;
    g_eto[t][ch] = semis, g_e[t][ch].press = press, g_eon[t] |= ch < FD_SEQCH ? 1 : 2;
}
void md_each_seq(int t, unsigned which, const float semis[], const float press[])
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (which >> i & 1)
            g_eto[t][FD_SEQCH + i] = semis[i], g_e[t][FD_SEQCH + i].press = press[i];
    g_eon[t] |= 2;
}
void md_each_on(int t, int pitch, int ch)
{
    ch = ch > 0 && ch < FD_NEACH ? ch : 0;
    g_ekey[t][pitch & 127] = (uint8_t)ch;
    if (ch)                                             /* (it begins where its bend is, it does not come there from the last note's) */
        g_e[t][ch].st[0] = g_e[t][ch].st[1] = g_eto[t][ch];
}
int md_each_of(int t, int pitch) { return t >= 0 && t < FD_NT ? g_ekey[t][pitch & 127] : 0; }
float md_each_row(int t, float *nb, float *np)
{
    int c;
    for (c = 0; c < FD_NEACH; c++)
        nb[c] = g_eon[t] ? g_e[t][c].st[1] : 0, np[c] = g_eon[t] ? g_e[t][c].press : 0;
    return g_b[t].st;
}
float md_each_press(int t, int ch) { return t >= 0 && t < FD_NT && ch > 0 && ch < FD_NEACH ? g_e[t][ch].press : 0; }
void md_each_rest(int t)
{
    int c;
    memset(g_ekey[t], 0, sizeof g_ekey[t]);
    for (c = 0; c < FD_SEQCH && g_eon[t]; c++)          /* (a shaped note's stays where it is for what rings on: core/glide.c) */
        g_eto[t][c] = 0, g_e[t][c].press = 0;
}
void md_bend_go(int t, float to, float ms, int how)
{
    if (t < 0 || t >= FD_NT)
        return;
    to = to < 0 ? 0 : to > 1 ? 1 : to;
    g_b[t].hand = how != BEND_FREE, g_b[t].to = to;
    if (how == BEND_PAD)                                /* so fast that it takes ms from rest to an end */
        g_b[t].left = 0, g_b[t].rate = 0.5f / ((ms < 1 ? 1 : ms) * 0.001f * (float)FD_SR);
    else
        g_b[t].left = (int)((ms > 0 ? ms : how == BEND_FREE ? SPRING_MS : WHEEL_MS) * 0.001f * (float)FD_SR);
}
int md_bend_hand(int t) { return t >= 0 && t < FD_NT && g_b[t].hand; }
/* What track t hears of its bend, wheel, pressure and controller 11 is this from now, said by its MIDI effects (core/midifx.c); on 0: the hand's again */
void md_out(int t, int on, float bend, float wheel, float press, float cc11)
{
    g_outs[t] = on != 0;
    g_out[t][XS_BEND] = bend, g_out[t][XS_WHEEL] = wheel, g_out[t][XS_PRESS] = press, g_out11[t] = cc11;
}
void md_bend_run(int n)
{
    int t;
    for (t = 0; t < FD_NT; t++) {
        float now = g_x[t][XS_BEND], to = g_b[t].to, lane, by;
        if (!g_b[t].hand)
            to = x_bend_held(t, &lane) ? (lane < 0 ? 0 : lane > 1 ? 1 : lane) : 0.5f;
        if (now != to) {
            if (g_b[t].left > 0)
                by = g_b[t].left > n ? fabsf(to - now) * (float)n / (float)g_b[t].left : 1;
            else
                by = (float)n * (g_b[t].hand ? g_b[t].rate : 1.0f / (LANE_MS * 0.001f * (float)FD_SR));
            g_x[t][XS_BEND] = fabsf(to - now) <= by ? to : to > now ? now + by : now - by;
        }
        g_b[t].left = g_b[t].left > n ? g_b[t].left - n : 0;
        g_b[t].since += g_b[t].since < FD_SR ? n : 0;
    }
}
void md_bend_out(void)
{
    int t;
    for (t = 0; t < FD_NT; t++) {
        const fd_track *k = &P.t[t];
        g_b[t].from = g_b[t].st;
        g_b[t].st = m_bends(k) ? (2 * md_expr(t, XS_BEND) - 1) * (float)m_bend_range(k) : 0;
        if (g_eon[t]) {
            int c, h, on = 0;
            for (h = 1; h < 3; h++) {                   /* (each half by itself: a place that sounds costs its own half's and no more) */
                int any = 0;
                for (c = h == 1 ? 1 : FD_SEQCH; c < (h == 1 ? FD_SEQCH : FD_NEACH) && (g_eon[t] & h); c++) {
                    fd_each *e = &g_e[t][c];
                    e->st[0] = e->st[1], e->st[1] = g_eto[t][c];
                    any |= e->st[0] != 0 || e->st[1] != 0 || e->press != 0;
                }
                on |= any ? h : 0;
            }
            g_eon[t] = (uint8_t)on;
        }
    }
}
void md_bend_for(int t)
{
    md_st[0] = t >= 0 && t < FD_NT ? g_b[t].from : 0, md_st[1] = t >= 0 && t < FD_NT ? g_b[t].st : 0;
    md_ch = t >= 0 && t < FD_NT && g_eon[t] && m_bends(&P.t[t]) ? g_e[t] : E0;
}

void md_init(void)
{
    int t;
    memset(g_b, 0, sizeof g_b), memset(md_st, 0, sizeof md_st);
    memset(g_outs, 0, sizeof g_outs);
    memset(g_e, 0, sizeof g_e), memset(g_eto, 0, sizeof g_eto), memset(g_eon, 0, sizeof g_eon), memset(g_ekey, 0, sizeof g_ekey), md_ch = E0;
    memset(g_x, 0, sizeof g_x), memset(g_roll, 0, sizeof g_roll), memset(g_pre, 0, sizeof g_pre), memset(g_froll, 0, sizeof g_froll);
    for (t = 0; t < FD_NT; t++)
        g_x[t][XS_BEND] = 0.5f;
    g_rng = 0x9E3779B9u;
    memset(&g_cur, 0, sizeof g_cur);
    g_cur.roll = g_roll[0][0];
}

static float g_cc11[FD_NT];
float md_cc11(int t) { return t < 0 || t >= FD_NT ? 0 : g_outs[t] ? g_out11[t] : g_cc11[t]; }
float md_hand11(int t) { return t >= 0 && t < FD_NT ? g_cc11[t] : 0; }
void md_cc11_set(int t, float v) { if (t >= 0 && t < FD_NT) g_cc11[t] = v < 0 ? 0 : v > 1 ? 1 : v; }
void md_expr_set(int t, int src, float v)
{
    if (src == XS_BEND) {                               /* a wheel, or a page's strip: held while it is away from the middle */
        const float ms = t >= 0 && t < FD_NT ? (float)g_b[t].since * 1000.0f / (float)FD_SR : 0;
        md_bend_go(t, v, ms > WHEEL_MS && ms <= WHEEL_FAR ? ms : WHEEL_MS, v == 0.5f ? BEND_FREE : BEND_WHEEL);
        if (t >= 0 && t < FD_NT)
            g_b[t].since = 0;
    } else if (t >= 0 && t < FD_NT && src > XS_VEL && src < XS_N)
        g_x[t][src] = v < 0 ? 0 : v > 1 ? 1 : v;
}
float md_expr(int t, int src) { return t < 0 || t >= FD_NT || src < 0 || src >= XS_N ? 0 : g_outs[t] && src != XS_VEL ? g_out[t][src] : g_x[t][src]; }
float md_hand(int t, int src) { return t >= 0 && t < FD_NT && src >= 0 && src < XS_N ? g_x[t][src] : 0; }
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

static uint32_t live(int t, uint32_t inst, float *add, int np, uint32_t *w, int ch)     /* ch: the note's place, for its own pressure (807) */
{
    const fd_track *k = &P.t[t];
    uint32_t mask = 0;
    int i;
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        if (m->inst != inst || m->layer != ML_EXP || m->src == XS_VEL || m->src >= XS_N || (m->flags & MF_OFF) || m->param >= np || m->param >= (w ? FD_NINSTV : 32))
            continue;
        add[m->param] += m->a * (m->src == XS_BEND ? 2 * md_expr(t, XS_BEND) - 1 : m->src == XS_PRESS ? fmaxf(md_expr(t, XS_PRESS), md_each_press(t, ch)) : md_expr(t, m->src));
        if (m->param < 32)
            mask |= 1u << m->param;
        if (w)
            w[m->param >> 5] |= 1u << (m->param & 31);
    }
    return mask;
}

int md_lkp = -1, md_lkc, md_lkn;
uint32_t md_nid, md_lki;
int md_hand_add(int t, uint32_t inst, float *v, int np, float press)
{
    const fd_track *k = &P.t[t];
    int i, any = 0;
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        if (m->inst != inst || m->layer != ML_EXP || m->src == XS_VEL || m->src >= XS_N || (m->flags & MF_OFF) || m->param >= np)
            continue;
        if (m->src == XS_PRESS && press < 0)            /* (every key is looked at for it: once, and only where it is asked for) */
            press = fmaxf(md_expr(t, XS_PRESS), z_each_top(t));
        v[m->param] += m->a * (m->src == XS_BEND ? 2 * md_expr(t, XS_BEND) - 1 : m->src == XS_PRESS ? press : md_expr(t, m->src)), any = 1;
    }
    for (i = 0; i < k->nmap && any; i++)
        if (k->map[i].inst == inst && k->map[i].layer == ML_EXP && k->map[i].param < np)
            v[k->map[i].param] = v[k->map[i].param] < 0 ? 0 : v[k->map[i].param] > 1 ? 1 : v[k->map[i].param];
    return any;
}
int md_own_press(int t, uint32_t inst, int ch, float *add, uint8_t *par, int max)
{
    const fd_track *k = &P.t[t];
    const float tr = md_expr(t, XS_PRESS), own = ch ? md_each_press(t, ch) : 0, more = own > tr ? own - tr : 0;
    int i, n = 0;
    for (i = 0; i < k->nmap && ch && n < max; i++) {
        const fd_map *m = &k->map[i];
        if (m->inst == inst && m->layer == ML_EXP && m->src == XS_PRESS && !(m->flags & MF_OFF) && m->param < FD_NINSTV)
            par[n] = (uint8_t)m->param, add[n++] = m->a * more;
    }
    return n;
}
uint32_t md_offs(float *add, int np) { return offs(add, np, 0); }
uint32_t md_live(int t, uint32_t inst, float *add, int np, int ch) { return live(t, inst, add, np, 0, ch); }
void md_offs_wide(float *add, int np) { uint32_t w[FD_NINSTV / 32] = { 0 }; offs(add, np, w); }
void md_wide(int t, uint32_t inst, float *add, int np, uint32_t *w, int ch)
{
    memset(w, 0, sizeof(uint32_t) * (FD_NINSTV / 32));
    offs(add, np, w), live(t, inst, add, np, w, ch);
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
