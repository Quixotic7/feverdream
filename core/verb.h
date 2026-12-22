/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* REVERB's rooms (core/verb.c): a feedback network of eight lines, with the early reflections and the colour of each
 * room in a table. All zeros is a fresh one. */
#ifndef FD_VERB_H
#define FD_VERB_H

#include <stdint.h>

#define VB_N 8                  /* lines */
#define VB_ND 4                 /* the spreaders each side goes through before them */
#define VB_NE 8                 /* early reflections a side */
#define VB_LINE 8192            /* a line's room, frames: a power of two, as the others */
#define VB_AP 2048
#define VB_DIF 1024
#define VB_PRE 16384            /* what came in: the predelay (up to 200 ms) and the reflections after it */
#define VB_MAXN 64

#define VB_ROOMS 6               /* MODE's, core.h RVM_*, up to CLASSIC, which is core/fx.c's own */

/* what a room is, worked out for a mode and a size: every length in frames */
typedef struct {
    float line[VB_N], tap[VB_N];                        /* each line's length, and the place inside it that is also heard */
    int ap[VB_N], dif[2][VB_ND], et[2][VB_NE], ed[2][2];  /* the spreaders'; the reflections', the last two of them from the other side; the two short spreaders they go through */
    int pre;                                            /* PREDELAY */
    float apg, difg, eg[2][VB_NE], early, late, soon, inner;  /* how much each spreads; the reflections' levels; the early field, the late one, what is heard at once, the inner taps */
} vb_geo;

typedef struct {
    float mode, size, decay, damp, pre, locut, hicut, mod, bass, early, diffuse, width, duck, release;     /* 0..1, mode a number */
} vb_set;

typedef struct {
    float line[VB_N][VB_LINE], ap[VB_N][VB_AP], dif[2][VB_ND][VB_DIF], ed[2][2][VB_DIF], pre[2][VB_PRE];
    vb_geo a, b;                                        /* the room now, and the one it is turning into */
    float fade;                                         /* how far: 1 there */
    float key[5];                                       /* what b was made for: MODE, SIZE, DIFFUSE, EARLY, PREDELAY */
    float g[VB_N], lo[VB_N], hi[VB_N], gain, wid, sway, hf;     /* each line's gain a turn, its two filters; levels, the wander's width and the highs' shelf, on their way */
    float hp[2][2], lp[2][2], env, dg;                  /* what comes in, filtered; DUCK's */
    float m0[VB_N], m1[VB_N], mt[VB_N];                 /* the lines' slow wander: from, to, how far */
    uint32_t rng;
    int w, on;
} vb_state;

/* n frames (up to VB_MAXN) of l and r in, only the room out */
void vb_run(vb_state *z, const vb_set *s, const float *l, const float *r, float *ol, float *or_, int n);
float vb_seconds(float decay);          /* DECAY as the time the middle takes to fall by 60 dB */
float vb_early(int mode, float size, int k, float *level);     /* for a picture: when the k'th early reflection of the left side comes, ms after the predelay, and how loud, 0..1 */
#endif
