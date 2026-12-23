/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH, eight tanks of water that are struck, moved and lived in (docs/M0-AUDIT.md 750 on): its values by id, its
 * notes, what INST_ACT does to it, its picture. The engine (brackish.c), its description (devices.c), the commands
 * (cmd.c), the Move and the page read these. The tables themselves are brackish_tab.h, made from the approved mockup. */
#ifndef FD_BRACKISH_H
#define FD_BRACKISH_H
#include <stdint.h>

/* five pages of eight; an id is what a project keeps: never renumber */
enum { BK_SHAPE, BK_MATERIAL, BK_RING, BK_DAMP, BK_CRACK, BK_HARD, BK_RUB, BK_RAIN,
       BK_WATER, BK_LIQUID, BK_HEAT, BK_SLOSH, BK_SPLASH, BK_EARX, BK_EARY, BK_FOCUS,
       BK_MOTION, BK_FORCE, BK_SPEED, BK_TILT, BK_STONES, BK_MANY, BK_RIPPLE, BK_RTIME,
       BK_CREATURE, BK_COUNT, BK_NERVES, BK_NOTES, BK_GRID, BK_OCTAVE, BK_SPREAD, BK_LEVEL,
       BK_ONHIT,                /* what a note does before it sounds, BKA_*: a step's own (m_own_steps), never a lane's or a macro's */
       BK_NP };
/* what is done to the sound: ON HIT's choices, and INST_ACT's a (KEEP is a hand's alone) */
enum { BKA_OFF, BKA_NUDGE, BKA_DICE, BKA_UNDO, BKA_KEEP };
#define BK_NT 8                 /* tanks */
#define BK_SIDES 1024           /* the dice's */
#define BK_SEEDS 1000000        /* NUDGE's */

/* its notes: the Move's upper three rows of pads are notes under BK_NOTE_TOP, so they are recorded and a clip plays
 * them. The eight of each row are the tanks */
enum { BKN_SHAKE = 0, BKN_FEED = 8, BKN_DROP = 16, BK_NOTE_TOP = 24 };

/* the numbers beside its values (the track's sblob): the side it was thrown at and one (0: no throw), the nudges since */
enum { BKB_SIDE, BKB_NUDGES, BK_BLOB };

/* The picture, asked for as an effect's is (x_fx_view, w_tele_fx) by two slots of its own (docs/M0-AUDIT.md 751). BK_SLOT,
 * n the tank in front 1..8 or 0 the one struck last: [0] 1 this layout, [1] the tank in front, [2..4] what steps have
 * done: how many times, the last (BKA_*), how many values it moved, [5] something thrown is heard, [6] [7] of what is
 * heard the side and one and the nudges, [8] how many steps UNDO can take, [9] [10] of the player's own sound the side
 * and one and the nudges, [11..43] the values as heard, by id, [44..99] the eight tanks, BK_VBRIEF each, then the tank
 * in front whole: BK_VTANK numbers, a count and BK_VMARKS marks (p, a), a count and BK_VRAIN drops (x, age, n), a count
 * and BK_VBUBS bubbles (x, y, pop), BK_VBUMPS bumps. BK_SLOT_ALL: all eight tanks, BK_VTANK numbers each */
#define BK_SLOT 64
#define BK_SLOT_ALL 65
#define BK_VBRIEF 7             /* note, held, loud, locked, seconds since it was struck, since a creature knocked, since it was used */
#define BK_VMARKS 32
#define BK_VRAIN 28
#define BK_VBUBS 16
#define BK_VBUMPS 16
enum { BKV_LAYOUT, BKV_FRONT, BKV_DID, BKV_WHAT, BKV_MOVED, BKV_THROWN, BKV_SIDE, BKV_NUDGES, BKV_UNDO, BKV_OWNSIDE, BKV_OWNNUDGES,
       BKV_VAL, BKV_TANKS = BKV_VAL + BK_NP, BKV_WHOLE = BKV_TANKS + BK_NT * BK_VBRIEF };
/* a tank whole */
enum { BKT_NOTE, BKT_HELD, BKT_LOUD, BKT_LOCKED, BKT_ANG, BKT_UP, BKT_X, BKT_Y, BKT_Z, BKT_AIR, BKT_K, BKT_P, BKT_A, BKT_N,
       BKT_PHI, BKT_S2, BKT_SPL, BKT_SPA, BKT_SPN, BKT_RIP, BKT_ASP, BKT_HS,
       BKT_SHAPE, BKT_WATER, BKT_LIQUID, BKT_MATERIAL, BKT_CREATURE, BKT_HEAT, BKT_CRACK, BKT_EARX, BKT_EARY, BKT_UNDER, BKT_FC, BKT_STONES, BKT_RUB, BKT_HIT,
       BKT_NST, BKT_NFISH, BKT_ST, BKT_FISH = BKT_ST + 6 * 3, BK_VTANK = BKT_FISH + 6 * 13 };
#define BK_VMORE (1 + 2 * BK_VMARKS + 1 + 3 * BK_VRAIN + 1 + 3 * BK_VBUBS + BK_VBUMPS)     /* what only the tank in front has */
#define BK_VIEW (BKV_WHOLE + BK_VTANK + BK_VMORE)
#define BK_VIEW_ALL (BK_NT * BK_VTANK)
#define BK_NEVER 99.0f          /* an age in seconds is this at most; what never was, this too */

/* what decides everything in it that is left to chance: the mockup's hash of four whole numbers, 0 to 1. The same on every machine */
double bk_hash(int64_t a, int64_t b, int64_t c, int64_t d);
void bk_throw(int side, float *v);                      /* side 0..1023 of its dice: every value but ON HIT, into v */
int bk_nudge(float *v, int seed);                       /* some of v's values moved a little, by the seed; ON HIT, LEVEL, TILT and OCTAVE stay. How many */
int bk_preset_n(void);
const char *bk_preset_name(int i);
void bk_preset(int i, float *v);

void bk_bind(void *state, int t);                       /* the track that holds it: its seed, its scale, its layout */
void bk_unbind(void *state);
void bk_forget(void);
void bk_fresh(void);                                    /* another project: every one there is is a new one */
void bk_own(int t);                                     /* what steps threw on track t's BRACKISH is gone: the player's own sound again. Its notes ring on */
void bk_place_at(int t, int place);                     /* the next strike on track t's BRACKISH lands there: 1..100 across the tank (0: where its own turn says) */
/* the hand's (docs/M0-AUDIT.md 756). The commands call these, and keep the project's own step of undo between the two */
typedef struct { float v[BK_NP]; int16_t blob[BK_BLOB]; uint8_t preset; char name[12]; } bk_sound;      /* a BRACKISH's whole sound: its values, and all its name is made of */
int bk_change(int t, int act, int b, bk_sound *to);     /* what act (BKA_*, b its seed or its side; under 0 it is picked here) would make of track t's. INST_ACT's result; 0 there is nothing to do; -1 it is not that */
void bk_change_to(int t, int act, const bk_sound *to);  /* .. and it is that: kept in its own history, what steps threw gone, what rings and has no locks of a step ringing on as it */
#define BK_NPAST 60             /* steps of a BRACKISH's own history */
void bk_keep(int t);                                    /* track t's sound is about to change: as it is now, into its history */
void bk_turn(int t, int id, float v);                   /* a value of it is about to be turned to v by hand: one step a turn */
float bk_heard(int t, int id);                          /* a value as it is heard: thrown by a step, or the player's own */
void bk_length(int motion, int speed, char *out, int cap);      /* one movement's length: "2 BEATS" */
void bk_modes(float shape, float r[8], float g[8]);     /* its eight modes at that SHAPE: how far over the first, and how loud each rings */
int bk_view(int t, int front, float *out);              /* BK_SLOT's numbers: how many, 0 if the track holds none */
int bk_view_all(int t, float *out);                     /* BK_SLOT_ALL's */
void bk_title(int t, int heard, char *out, int cap);    /* its name: the player's own, DICE 417, or the preset's, and " +2" for two nudges. heard: of what is heard, where a step threw something */
#endif
