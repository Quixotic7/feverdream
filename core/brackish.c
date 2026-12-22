/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH, eight tanks of water (brackish.h). The approved sound is tests/brackish/tank.js, which this follows line by
 * line; its numbers and tables are not to be changed here (docs/M0-AUDIT.md 750). Silent as yet: this is what the rest
 * of the engine is told of it. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "brackish.h"
#include "core.h"
#include "device.h"
#define BK_TAB_SOUND
#include "brackish_tab.h"

typedef struct {
    int track;                                          /* t + 1 */
    int place;                                          /* where the next strike lands, 1..100 across the tank; 0 not said */
} brack_t;
static brack_t *BST[FD_NT];

void bk_bind(void *state, int t) { brack_t *z = state; z->track = t + 1; BST[t & (FD_NT - 1)] = z; }
void bk_unbind(void *state)                             /* (another instrument now: the picture no longer reads this one) */
{
    const brack_t *z = state;
    if (z->track && BST[(z->track - 1) & (FD_NT - 1)] == z)
        BST[(z->track - 1) & (FD_NT - 1)] = 0;
}
void bk_forget(void) { memset(BST, 0, sizeof BST); }    /* the engine begun again: every state is freed */
void bk_place_at(int t, int place) { brack_t *z = BST[t & (FD_NT - 1)]; if (z) z->place = place < 0 ? 0 : place > 100 ? 100 : place; }
static int is_brackish(int t) { return t >= 0 && t < FD_NT && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BRACKISH; }
static int home_of(int t, int i)                        /* the note tank i has of its own: the track's scale, up from the C in the middle */
{
    const int p = 60 + 12 * P.t[t].oct + m_t_scale_pitch(&P.t[t], i);
    return p < BK_NOTE_TOP ? BK_NOTE_TOP : p > 127 ? 127 : p;
}

static void bk_on(void *state, const fd_inctx *x, const fd_noteon *n) { brack_t *z = state; (void)x, (void)n; z->place = 0; }
static void bk_off(void *state, const fd_inctx *x, int pitch) { (void)state, (void)x, (void)pitch; }
static void bk_all_off(void *state) { (void)state; }
static int bk_run(void *state, const fd_inctx *x, float *l, float *r, int n) { (void)state, (void)x, (void)l, (void)r, (void)n; return 0; }
static void bk_lockw(void *state, const uint32_t *bits, const float *lockv) { (void)state, (void)bits, (void)lockv; }
static int bk_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const int id = (int)*out;
    (void)state;
    if (what)
        return -1;
    if (id < 0 || id >= BK_NP)
        return 0;
    *out = x->v[id];
    return 1;
}
const fd_inclass E_BRACKISH = { DT_BRACKISH, sizeof(brack_t), bk_on, bk_off, bk_all_off, bk_run, 0, bk_peek, bk_lockw };

/* ------------------------------------------------------------------ its dice (tests/brackish/throw.js, line by line) */
double bk_hash(int64_t a, int64_t b, int64_t c, int64_t d)
{
    uint32_t x = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2147483647u + (uint32_t)d * 1274126177u;
    x = (x ^ (x >> 13)) * 1274126177u;
    x = (x ^ (x >> 16)) * 2246822519u;
    return (double)(x ^ (x >> 15)) / 4294967296.0;
}
typedef struct { int n, stream, q; } dice_t;            /* one throw's numbers, one after another */
static double next(dice_t *r) { return bk_hash(977, r->n, r->stream, r->q++); }
static float some(dice_t *r, double p, double a, double b, double no) { const double h = next(r), u = next(r); return (float)(h < p ? a + (b - a) * u : no); }
#define PICK(r, ...) ((float)((const int8_t[]){ __VA_ARGS__ })[(int)floor(next(r) * (double)sizeof((const int8_t[]){ __VA_ARGS__ }))])
void bk_throw(int side, float *v)                       /* (in the order the mockup draws them: a value more or less here moves all after it) */
{
    const int k = side & (BK_SIDES - 1);
    dice_t D = { k + BK_SIDES * (BK_DICE[2 * k] - 48), 81, 0 }, *r = &D;       /* a side too quiet to be of use was drawn again: the table says which draw, and its LEVEL */
    v[BK_SHAPE] = (float)next(r);
    v[BK_MATERIAL] = PICK(r, 0, 0, 1, 1, 2, 3, 4);
    v[BK_RING] = some(r, 1, 0.25, 0.8, 0);
    v[BK_DAMP] = some(r, 1, 0.1, 0.7, 0);
    v[BK_CRACK] = some(r, 0.3, 0.1, 0.65, 0);
    v[BK_HARD] = (float)next(r);
    v[BK_RUB] = some(r, 0.4, 0.25, 0.95, 0);
    v[BK_RAIN] = some(r, 0.25, 0.25, 0.8, 0);
    v[BK_WATER] = some(r, 1, 0.1, 0.9, 0);
    v[BK_LIQUID] = PICK(r, 0, 0, 0, 1, 2, 3);
    v[BK_HEAT] = some(r, 0.5, 0, 1, 0.5);
    v[BK_SLOSH] = some(r, 1, 0.1, 0.65, 0);
    v[BK_SPLASH] = some(r, 1, 0, 0.6, 0);
    v[BK_EARX] = (float)next(r);
    v[BK_EARY] = some(r, 1, 0.25, 0.95, 0);
    v[BK_FOCUS] = some(r, 1, 0, 0.95, 0);
    v[BK_MOTION] = (float)floor(next(r) * 12);
    v[BK_FORCE] = some(r, 1, 0.4, 1, 0);
    v[BK_SPEED] = PICK(r, 1, 2, 2, 3);
    v[BK_TILT] = 0.5f;
    v[BK_STONES] = (float)floor(next(r) * 4);
    v[BK_MANY] = PICK(r, 0, 0, 1, 2, 3, 3, 4, 5);
    v[BK_RIPPLE] = PICK(r, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -5, -3, -2, 2, 3, 4);
    v[BK_RTIME] = PICK(r, 1, 2, 2, 4);
    v[BK_CREATURE] = (float)floor(next(r) * 10);
    v[BK_COUNT] = PICK(r, 1, 1, 2, 3);
    v[BK_NERVES] = some(r, 1, 0.3, 0.9, 0);
    v[BK_NOTES] = PICK(r, 2, 2, 2, 1);
    v[BK_GRID] = PICK(r, 0, 3, 3, 5, 1);
    v[BK_OCTAVE] = PICK(r, -1, 0, 0, 0, 1);
    v[BK_SPREAD] = some(r, 1, 0.4, 1, 0);
    v[BK_LEVEL] = (float)(0.25 + 0.75 * (BK_DICE[2 * k + 1] - 48) / 63);
}
int bk_nudge(float *v, int seed)
{
    dice_t D = { seed, 82, 0 }, *r = &D;
    int i, moved = 0;
    for (i = 0; i < BK_NP; i++) {
        const double go = next(r), u = next(r);
        if (i == BK_LEVEL || i == BK_TILT || i == BK_OCTAVE || i == BK_ONHIT || go >= (BK_KIND[i] == 0 ? 0.4 : 0.1))
            continue;
        moved++;
        if (BK_KIND[i] == 0) {
            const double x = (double)v[i] + (u - 0.5) * 0.36;
            v[i] = (float)(x < 0 ? 0 : x > 1 ? 1 : x);
        } else if (BK_KIND[i] == 1) {
            const int x = (int)lroundf(v[i]) + (u < 0.5 ? -1 : 1);
            v[i] = (float)(x < BK_MIN[i] ? BK_MIN[i] : x > BK_MAX[i] ? BK_MAX[i] : x);
        } else
            v[i] = (float)floor(u * (BK_MAX[i] + 1));
    }
    return moved;
}

/* ------------------------------------------------------------------ presets and its name */
int bk_preset_n(void) { return BK_NPRE; }
const char *bk_preset_name(int i) { return BK_PRE[(i % BK_NPRE + BK_NPRE) % BK_NPRE].name; }
void bk_preset(int i, float *v) { memcpy(v, BK_PRE[(i % BK_NPRE + BK_NPRE) % BK_NPRE].v, sizeof BK_PRE[0].v); }
void bk_title(int t, int heard, char *out, int cap)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const int side = k->sblob[BKB_SIDE], more = k->sblob[BKB_NUDGES];
    int n;
    (void)heard;
    if (k->dname[0]) n = snprintf(out, (size_t)cap, "%s", k->dname);
    else if (side > 0 && side <= BK_SIDES) n = snprintf(out, (size_t)cap, "DICE %d", side - 1);
    else n = snprintf(out, (size_t)cap, "%s", bk_preset_name(k->preset));
    if (more > 0 && n >= 0 && n < cap)
        snprintf(out + n, (size_t)(cap - n), " +%d", more);
}

/* ------------------------------------------------------------------ the picture (brackish.h, BKV_* and BKT_*) */
static void tank_view(int t, int i, const float *v, float *o)
{
    memset(o, 0, sizeof(float) * BK_VTANK);
    o[BKT_NOTE] = (float)home_of(t, i), o[BKT_Z] = 1;
    o[BKT_SPL] = o[BKT_RIP] = o[BKT_HIT] = BK_NEVER;
    o[BKT_SHAPE] = v[BK_SHAPE], o[BKT_WATER] = v[BK_WATER], o[BKT_LIQUID] = v[BK_LIQUID], o[BKT_MATERIAL] = v[BK_MATERIAL], o[BKT_CREATURE] = v[BK_CREATURE];
    o[BKT_HEAT] = v[BK_HEAT], o[BKT_CRACK] = v[BK_CRACK], o[BKT_EARX] = v[BK_EARX], o[BKT_EARY] = v[BK_EARY], o[BKT_STONES] = v[BK_STONES];
}
int bk_view(int t, int front, float *o)
{
    const float *v;
    int i;
    if (!is_brackish(t))
        return 0;
    v = P.t[t].synth;
    memset(o, 0, sizeof(float) * BK_VIEW);
    o[BKV_LAYOUT] = 1, o[BKV_FRONT] = (float)(front >= 1 && front <= BK_NT ? front - 1 : 0);
    o[BKV_SIDE] = o[BKV_OWNSIDE] = P.t[t].sblob[BKB_SIDE], o[BKV_NUDGES] = o[BKV_OWNNUDGES] = P.t[t].sblob[BKB_NUDGES];
    memcpy(o + BKV_VAL, v, sizeof(float) * BK_NP);
    for (i = 0; i < BK_NT; i++) {
        float *b = o + BKV_TANKS + i * BK_VBRIEF;
        b[0] = (float)home_of(t, i), b[4] = b[5] = b[6] = BK_NEVER;
    }
    tank_view(t, (int)o[BKV_FRONT], v, o + BKV_WHOLE);
    return BK_VIEW;
}
int bk_view_all(int t, float *o)
{
    int i;
    if (!is_brackish(t))
        return 0;
    for (i = 0; i < BK_NT; i++)
        tank_view(t, i, P.t[t].synth, o + i * BK_VTANK);
    return BK_VIEW_ALL;
}
