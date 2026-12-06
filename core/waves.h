/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* WAVES, two wavetable oscillators, a sub, two filters (docs/DEVICES-PLAN.md 5.3): its values by id, what each one's
 * 0..1 means, its tables and what its matrix moves. The ranges are here so the engine (waves.c), its description
 * (devices.c), its presets and the pictures read them from one place. */
#ifndef FD_WAVES_H
#define FD_WAVES_H

#include <stdint.h>

/* an oscillator's twelve values; oscillator B's are A's + WV_OSCN */
enum { WV_TAB, WV_POS, WV_WARP, WV_AMT, WV_OCT, WV_SEMI, WV_FINE, WV_UNI, WV_DET, WV_SPREAD, WV_OLEVEL, WV_OPAN, WV_OSCN };
#define WV_A(i) (i)
#define WV_B(i) (WV_OSCN + (i))
enum {
    WV_SWAVE = 2 * WV_OSCN, WV_SOCT, WV_SLEVEL,                                 /* the sub */
    WV_F1TYPE, WV_F1SLOPE, WV_F1CUT, WV_F1RES, WV_F1DRIVE,                       /* filter 1 */
    WV_F2TYPE, WV_F2SLOPE, WV_F2CUT, WV_F2RES, WV_F2DRIVE,                       /* filter 2 (WV_F1* + 5) */
    WV_ROUTE, WV_ASH, WV_BSH, WV_SSH, WV_KEY,                                   /* SERIES or PARALLEL; each one's share to filter 2; key follow */
    WV_E1A, WV_E1D, WV_E1S, WV_E1R,                                             /* ENV 1, the amp; ENV 2 and 3 are + 4, + 8 */
    WV_E2A, WV_E2D, WV_E2S, WV_E2R,
    WV_E3A, WV_E3D, WV_E3S, WV_E3R,
    WV_L1WAVE, WV_L1RATE, WV_L1KEY, WV_L2WAVE, WV_L2RATE, WV_L2KEY,             /* two LFOs, a voice's own */
    WV_MODE, WV_GLIDE, WV_LEVEL, WV_VEL, WV_TCUT,
    WV_M0,                                                                      /* eight rows of the matrix: source, target, depth */
    WV_NP = WV_M0 + 24
};
#define WV_NROW 8
#define WV_FN 5                 /* a filter's values: filter 2's are filter 1's + WV_FN */

enum { WW_NONE, WW_BEND, WW_MIRROR, WW_SYNC, WW_FOLD, WW_PWM, WW_FM, WW_N };   /* WARP */
enum { WF_LOW, WF_BAND, WF_HIGH, WF_NOTCH, WF_COMB, WF_N };                     /* a filter's TYPE */
enum { WV_SERIES, WV_PARALLEL };                                                /* ROUTE */
enum { WV_POLY, WV_MONO, WV_LEGATO };                                           /* MODE */
enum { WL_SINE, WL_TRI, WL_SAW, WL_SQR, WL_SH, WL_N };                           /* an LFO's WAVE */
enum { WS_SINE, WS_TRI, WS_SQR };                                               /* the sub's WAVE */
enum { WC_FRAMES, WC_CYCLES };                                                  /* TABLE CUT: how a sound is made a table */
/* the matrix's sources and targets */
enum { WM_NONE, WM_ENV1, WM_ENV2, WM_ENV3, WM_LFO1, WM_LFO2, WM_VEL, WM_KEY, WM_WHEEL, WM_PRESS, WM_RAND, WM_SN };
enum { WT_NONE, WT_APOS, WT_AAMT, WT_APITCH, WT_ALEVEL, WT_BPOS, WT_BAMT, WT_BPITCH, WT_BLEVEL, WT_PITCH, WT_SUB,
       WT_CUT1, WT_RES1, WT_CUT2, WT_RES2, WT_PAN, WT_LEVEL, WT_L1RATE, WT_L2RATE, WT_TN };

#define WV_NBUILT 40            /* the tables made by code */
#define WV_NSOUND 16            /* then the track's sixteen sounds, each made a table */
#define WV_NTAB (WV_NBUILT + WV_NSOUND)
#define WV_FRAME 2048           /* a frame's samples, at the top */
#define WV_NF 64                /* a built-in table's frames */
#define WV_MAXF 256             /* a sound's frames at most */
#define WV_NLEV 10              /* the copies of each frame, each with half the harmonics of the one before */

#define WV_CUT_LO 20.0f         /* a filter's CUTOFF, Hz, by ratio */
#define WV_CUT_HI 20000.0f
#define WV_T_LO 1.0f            /* an envelope's times, ms, by ratio */
#define WV_A_HI 10000.0f
#define WV_DR_HI 20000.0f
#define WV_LR_LO 0.05f          /* an LFO's RATE, Hz, by ratio */
#define WV_LR_HI 40.0f
#define WV_GLIDE_LO 5.0f        /* GLIDE, ms, by ratio; 0 is OFF */
#define WV_GLIDE_HI 3000.0f
#define WV_DET_HI 50.0f         /* DETUNE: the outer readers this many cents either side */
#define WV_READERS 16           /* readers sounding at most: UNISON comes down per voice as notes are added (the plan had 32: the Move holds 16 within its share of a block, docs/M0-AUDIT.md 150) */

extern const char *const WV_TAB_NAME[WV_NTAB];
extern const char *const WV_SRC_NAME[WM_SN];
extern const char *const WV_DST_NAME[WT_TN];

const char *wv_preset_name(int i);
int wv_preset_n(void);
void wv_preset(int i, float *v);                       /* preset i into v, WV_NP values as a track keeps them */
void wv_bind(void *state, int t);                      /* dsp.c: whose hand and whose sounds it reads */
void wv_unbind(void *state);
void wv_forget(void);                                  /* the engine begun again: the states it knew are gone */
/* A thread that may take the time (never the one that makes the sound): the tables asked for are made. Where one
 * thread does everything, wv_settle makes those each WAVES' values name at once */
void wv_serve(void);
void wv_settle(void);
/* For a picture: n points of the cycle table `tab` gives at `pos` (0..1), its first copy, -1..1. 0: the table is not
 * made yet (it is asked for), and out is left. t: whose sounds a sound's table is of */
int wv_cycle(int t, int tab, float pos, float *out, int n);
int wv_thumb(int t, int tab, float pos, float *out, int n);      /* wv_cycle, but a built-in table not made yet is not asked for: 0 */
int wv_thumb_built(int id, float u, float *out, int n);           /* a built-in table's frame drawn from its spectrum, with no table made */
/* how many frames table `tab` has (0: not made yet) */
int wv_frames(int t, int tab);
int wv_place_holds(int t, int k);                                 /* does sound place k hold a sound a table can be made of? */
/* What a track's WAVES is doing, for a picture: [0] sounding (0 or 1), then for A and B: the table, where it reads
 * (0..1, the newest voice's, moved by the matrix), how far its WARP is turned (the same), its frames. WV_VIEW in all */
#define WV_VIEW 9
int wv_view(int t, float *out);

#endif
