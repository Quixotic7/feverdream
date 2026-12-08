/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* STRUM, six strings plucked, struck and strummed (docs/DEVICES-PLAN.md 5.4): its values by id, its tunings, its
 * chords and their shapes on the neck. The engine (strum.c), its description (devices.c), the Move (ctl.c, ui.c),
 * the picture (view.c) and the page read these. */
#ifndef FD_STRUM_H
#define FD_STRUM_H
#include <stdint.h>

#define ST_NS 6                 /* strings */
enum { ST_TUNING, ST_CAPO,
       ST_DECAY, ST_DAMP, ST_STIFF, ST_PPOS, ST_PHARD,
       ST_SYMP, ST_BODY, ST_SIZE, ST_BODYMIX, ST_AMP, ST_DRIVE,
       ST_STIME, ST_DIR, ST_HUMAN,
       ST_CHORD,                /* the chord the strings are fretted to: 0 open strings, then 1 + ROOT * STC_N + colour */
       ST_HAND,                 /* where the hand is on the neck, frets above the capo: a note in goes to the string nearest it, a chord's shape is found there */
       ST_STRING,               /* the string a note in is given: 0 the nearest the hand, 1..6 that one (low first). Locked on a step, as a guitarist chooses */
       ST_VEL, ST_LEVEL,
       ST_OWN0,                 /* OWN's six notes, low string first: 0 is C0 (24), 60 is C5 (84) */
       ST_FORCE = ST_OWN0 + ST_NS,      /* FORCE BY (docs/DEVICES-PLAN.md 11.4): what the pick's force follows, STF_* */
       ST_NP };
enum { STF_VEL, STF_PRESS };
enum { STT_STANDARD, STT_DROPD, STT_OPENG, STT_OPEND, STT_DADGAD, STT_BARITONE, STT_BASS, STT_OWN, STT_N };
enum { STB_WOOD, STB_STEEL, STB_BOX, STB_N };
enum { STD_DOWN, STD_UP, STD_ALT };
/* a chord's colour: what is built on its root */
enum { STC_MAJ, STC_MIN, STC_DIM, STC_7, STC_MAJ7, STC_MIN7, STC_M7B5, STC_SUS4, STC_SUS2, STC_ADD9, STC_N };
#define ST_NCHORD (1 + 12 * STC_N)
#define ST_OWN_LO 24            /* OWN's lowest note */
#define ST_FRETS 19             /* the highest fret a shape uses: HAND 12, three more if nothing was found there, a span of four */

/* The strum row's notes: a pitch below ST_PAD_TOP is not a note but a pad of the strum row, as the Move's STRUM
 * layout and the page send them and a clip keeps them. 0..5 pluck string 1..6 (low first) at its fret in the chord;
 * 6 lays a hand on all six for as long as it is held; 7 strums all six over STRUM TIME, as DIRECTION says */
enum { STP_S1, STP_MUTE = ST_NS, STP_ALL, STP_N };
#define ST_PAD_TOP 12           /* (no tuning goes below E0, 28) */

/* Shapes a hand has edited are kept beside the values (docs/DEVICES-PLAN.md 1.1.2, the track's sblob): [0] how many,
 * then each in ST_EDITN numbers: the chord, the tuning * 16 + capo it was edited for, its six frets above the capo
 * (-1 a string not played) */
#define ST_EDITN 8
#define ST_NEDIT 31
#define ST_BLOB (1 + ST_EDITN * ST_NEDIT)

/* The picture (view.c w_strum): [0] the chord the strings follow, [1..6] its shape, then for each string ST_VSTR
 * numbers: its note (-1 none), its fret above the capo (-1 muted), how loud it rings 0..1, a pluck just now 1 falling
 * to 0, then ST_VPTS points of the string as it moves; last, ST_VMISS: how many keys in have found no string to play
 * them (counting on), and the last such key, so it can be said (review E7) */
#define ST_VPTS 24
#define ST_VSTR (4 + ST_VPTS)
#define ST_VMISS (1 + ST_NS + ST_NS * ST_VSTR)
#define ST_VIEW (ST_VMISS + 2)

void st_pick_at(int t, int pos);        /* the next pluck on track t's STRUM picked there: 1..100 across PLACE's range (0: PLACE as it is) */
extern const char *const ST_TUNING_NAME[STT_N];
extern const char *const ST_CHORD_NAME[ST_NCHORD];
extern const char *const ST_OWN_NAME[61];
extern const char *const ST_COL_SAY[STC_N];
extern const int8_t ST_COL_IV[STC_N][4];                /* the colours' notes above the root, -1 past the last */
int st_open(int tuning, const float *v, int s);         /* string s's open note, without the capo; -1: this tuning has no such string */
int st_strings(int tuning);                             /* how many strings it has: four for BASS */
/* the frets of a chord on the neck (above the capo; -1 a string not played): an edited one where blob has it, else
 * found as a guitarist would, near the hand. Returns how many strings sound */
int st_shape(const int16_t *blob, const float *v, int chord, int8_t *fret);
int st_find(const float *v, int chord, int8_t *fret);  /* found only, as if none were edited */
int st_edited(const int16_t *blob, const float *v, int chord);  /* where its edit is kept in blob, or -1 */
int st_chord(int root, int colour);                     /* the CHORD value of root (0..11) in that colour */
void st_chord_say(int chord, char *out, int cap);       /* "C minor seventh", "open strings" */

const char *st_preset_name(int i);
int st_preset_n(void);
void st_preset(int i, float *v);
void st_top(int t);                                     /* the track's clip is at its first step: a step's chord ends there */
void st_bind(void *state, int t);                       /* its track, for its pressure and its edited shapes */
int st_view(int t, float *out);                         /* the picture: 0 if the track is not a STRUM that sounds */
#endif
