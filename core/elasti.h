/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* ELASTICAT as an instrument of this engine's (docs/M0-AUDIT.md 103): Elasticat FM-1's sound engine, its files in
 * third_party/elasticat, one track of it to a synth track here. It plays a sound of its track's: one of the first
 * sixteen places, the one its SAMPLE value names, which a step can lock (docs/M0-AUDIT.md 110). A place past the first
 * that holds the starter sound holds nothing: the sound it read before goes on. elasti.c is what stands between: the values, the notes, the sound it reads. */
#ifndef FD_ELASTI_H
#define FD_ELASTI_H

#include <stdint.h>

/* its values. The numbers are what a project file keeps */
enum {
    EL_MACH, EL_PITCH, EL_START, EL_END, EL_REV, EL_XFADE, EL_RSTART, EL_REND,                  /* the source */
    EL_MODE, EL_MACRO, EL_RATE, EL_STEPS, EL_FADE, EL_DIV, EL_RETURN, EL_PORTA,                 /* the warp */
    EL_GSIZE, EL_GDENS, EL_GJIT, EL_GSPEED, EL_GSRAND, EL_GDIR,                                 /* GRAIN */
    EL_CSTEPS, EL_CLEN, EL_CLOOP, EL_CATK, EL_CHOLD, EL_CREL,                                   /* CHOP */
    EL_SCOUNT, EL_SMODE, EL_SREV, EL_SSYNC, EL_SRATE, EL_POLY,                                  /* the slices */
    EL_H1, EL_H2, EL_H3, EL_OWIN, EL_OSRCH, EL_PWIN, EL_PDISP,                                  /* HARM, OLA, PITCH */
    EL_WSIZE, EL_WCYCLE, EL_WRATE, EL_WDEPTH, EL_WSHAPE, EL_FREEZE, EL_BLUR, EL_FORMANT,        /* WTBL, FREEZE, FORMNT */
    EL_FMACH, EL_FTYPE, EL_CUT, EL_RES, EL_FDRIVE, EL_MORPH, EL_BAL, EL_FMIX,                   /* the filter */
    EL_FMM, EL_FEMODE, EL_FATK, EL_FDEC, EL_FSUS, EL_FREL, EL_FHOLD, EL_FDEPTH,                 /* .. and its envelope */
    EL_EMODE, EL_ATK, EL_DEC, EL_SUS, EL_REL, EL_HOLD, EL_LEVEL, EL_PAN,                        /* the amp */
    EL_L1WAVE, EL_L1MODE, EL_L1SPEED, EL_L1DEPTH, EL_L2WAVE, EL_L2MODE, EL_L2SPEED, EL_L2DEPTH, /* two LFOs */
    EL_MATK, EL_MDEC, EL_MSUS, EL_MREL, EL_MDEPTH, EL_VDEPTH,                                   /* the mod envelope, velocity */
    EL_M1, EL_M2, EL_M3, EL_M4,                                                                 /* four macros */
    EL_MOD0,                                                                                    /* eight slots: source, where to, how far */
    EL_SAMPLE = EL_MOD0 + 24,                                                                   /* which of its sixteen sounds it reads (docs/M0-AUDIT.md 110) */
    EL_NP
};
enum { ELM_LOOP, ELM_TRIG, ELM_SLICE, ELM_POLY, ELM_N };       /* EL_MACH: what a note does (elasti.c) */
#define EL_POOL 16             /* the sounds an ELASTICAT can hold */
#define EL_NWARP 14

struct fd_inclass;
struct fd_param_s;
extern const struct fd_inclass E_ELASTI;

void el_forget(void);                           /* the engine begun again: the states it knew are gone */
void el_setup(void);                            /* once, before anything asks: the eight slots' values are named */
void el_bind(void *state, int t);               /* dsp.c: whose sound it reads */
void el_unbind(void *state);
/* A thread that may take the time (never the one that makes the sound): the copy an ELASTICAT has asked for of its
 * track's sound is made, in the form its engine reads. It takes no lock */
void el_serve(void);
void el_settle(void);                          /* where one thread does everything: asked and made at once */
/* What a track's ELASTICAT is doing, for a picture: out[0] sounding (0 or 1), [1] where it reads (0..1 of the sound),
 * [2] [3] the stretch it plays, [4] how many slice voices, [5..12] where each reads (-1: none), [13] how many grains,
 * then for each of 16 grains where, how long, how loud. EL_VIEW numbers in all. 0: no ELASTICAT there */
#define EL_VIEW 62
/* where line k of n slices lies, 0..1 along the loop: 0 the loop's start, n its end, and between them where the
 * hand put it (cut[k - 1], docs/M0-AUDIT.md 116) or where the count does */
float el_cut_at(const float *cut, int n, int k);
int el_view(int t, float *out);
/* what its matrix (the two LFOs, the envelope, the hand) adds now to pitch, cutoff, resonance, level and pan: each -1..1. 0: nothing */
int el_mods(int t, float *m);
/* the place of the track's sixteen its SAMPLE value names, 0 to 15: synth is the track's values */
static inline int el_place(const float *synth) { const int w = synth[EL_SAMPLE] >= 1.5f ? (int)(synth[EL_SAMPLE] + 0.5f) - 1 : 0; return w >= EL_POOL ? EL_POOL - 1 : w; }
const char *el_warp_name(int i);                /* a warp's name in full: "TEMPO VARISPEED" */

#endif
