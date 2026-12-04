/* SPDX-License-Identifier: MPL-2.0 */
/* Written for Feverdream (not from Elasticat FM-1): the fourteenth warp, CLEAN STRETCH. */
/*
 * ec_stretch.h -- state of the clean stretch (internal, included by ec_warp3.h; the functions are declared at the end
 * of ec_internal.h). See ec_stretch.c for what it does.
 */
#ifndef EC_STRETCH_H
#define EC_STRETCH_H

#define EC_ST_HEADS 4      /* the head that carries on, and up to three fading out behind it */
#define EC_ST_NB    448    /* blocks of about 1.5 ms one look for onsets may hold (0.67 s of the sound) */
#define EC_ST_NP    128    /* points of a match, coarse */
#define EC_ST_NL    129    /* places a coarse match may try */
#define EC_ST_NF    256    /* points of a match, fine */

/* a head: a plain read of the sound at the pitch's rate. st: 0 off, 1 fading in, 2 playing, 3 fading out */
typedef struct { double pos; float x, inc, amp, rho; int st, dir; } ec_sth_t;

typedef struct {
    ec_sth_t h[EC_ST_HEADS];
    int    cur;            /* the head that carries on */
    double ph;             /* the tempo's clock: where in the region the sound should be, 0..1 (as sp_ph) */
    double nom;            /* .. as an engine fraction, at the last render or reset (a reset to the same place is none) */
    double ev_p;           /* the next onset: where a head must be when the clock is (play-order frames) */
    double hold_y;         /* no jump back may land before this: the last onset played, and a little */
    double last;           /* the engine's clock when it last ran (a start after a rest takes nothing of the old heads) */
    int    cnt;            /* samples to the next look */
    int    ev_on;          /* an onset is waited for */
    int    seam_done;      /* this pass: 1 the jump to the region's start has been made, 2 it waits (the region begins with a hit) */
    int    jump;           /* the clock was moved: the next sample starts a head where it is */
    int    sgn;            /* the direction the heads were last started in */
} ec_stretch_t;

/* scratch for one look (engine-wide: one track at a time) */
typedef struct {
    float ef[EC_ST_NB], ed[EC_ST_NB];
    float ref[EC_ST_NP], cand[EC_ST_NP + EC_ST_NL];
    float fr[EC_ST_NF];
} ec_stretch_scratch_t;

#endif
