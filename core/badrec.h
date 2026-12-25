/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION, a radio whose stations are the song's eight tracks (docs/M0-AUDIT.md 808): its values by id, its notes,
 * its picture, and what the rest of the engine calls. The air and the sound are badrec.c, the notes it moves on other
 * tracks badrec_notes.c, its description devices.c; the tables are badrec_tab.h, made from the approved mockup. */
#ifndef FD_BADREC_H
#define FD_BADREC_H
#include <stdint.h>

/* three pages of eight; an id is what a project keeps: never renumber */
enum { RX_TUNE, RX_RECEP, RX_REACH, RX_LOCK, RX_DRIFT, RX_FADE, RX_PACE, RX_SLIP,
       RX_BORROW, RX_HOW, RX_GRID, RX_PAT, RX_LENGTH, RX_BLEED, RX_FAR, RX_ONHIT,       /* (ON HIT: a step's own, m_own_steps) */
       RX_STATIC, RX_PULSE, RX_WHISTLE, RX_RANGE, RX_GLIDE, RX_DIRT, RX_SET, RX_LEVEL, RX_NP };
enum { RXH_OPEN, RXH_DEAL, RXH_NOTES };                 /* HOW, and the way of borrowing at work */
/* what is done to it: ON HIT's choices, and INST_ACT's a. KEEP puts what is heard on KEPT pad b, RECALL brings that back */
enum { RXA_OFF, RXA_NUDGE, RXA_DICE, RXA_UNDO, RXA_KEEP, RXA_RECALL };
#define RX_NS 8                 /* stations, one a track */
#define RX_SIDES 1024           /* universes: 0 is home, the dice throw 1 to 1023 */
#define RX_NKEPT 8
#define RX_MAXSTEPS 128         /* a kept sound's longest, in sixteenths */

/* its notes: under RX_NOTE_TOP a held note is no station but what is done with one; from there up a note tunes in to
 * station (note - 60) mod 8. So the Move's pads are notes: they are recorded and a clip plays them */
enum { RXN_BITS = 0, RXN_BEAT = 8, RX_NOTE_TOP = 24 };
static inline int rx_station(int pitch) { return ((pitch - 60) % RX_NS + RX_NS) % RX_NS; }

/* the numbers beside its values (the track's sblob): the universe, the nudges since, how many sixteenths of kept sound
 * each station plays (0: its track, live; past 128, rx_kept_code), and the eight kept moments: the universe and one (0: empty), its nudges, its
 * values, 0 to 9999 */
#define RX_VMOM (2 + RX_NP)
enum { RXB_UNI, RXB_NUDGES, RXB_KEPT, RXB_MOM = RXB_KEPT + RX_NS, RX_BLOB = RXB_MOM + RX_NKEPT * RX_VMOM };
_Static_assert(RX_BLOB == 218, "what a project keeps of it");

/* what a station is, as the dial and its pad say it */
enum { RXS_LIVE, RXS_KEPT, RXS_SELF, RXS_INTO, RXS_RADIO, RXS_EMPTY, RXS_MISSING };       /* (from RXS_SELF on: a gap) */
/* why NOTES cannot move a station's notes, so that OPEN is at work: 0 it can */
enum { RXW_CAN, RXW_HEARD, RXW_SENT, RXW_NOCLIP, RXW_AUDIO, RXW_PLAYS, RXW_TAKEN, RXW_OFF };

/* The picture, asked for as an effect's is (x_fx_view, w_tele_fx) by a slot of its own. RXV_STEP: where in the bar, 0 to
 * 16. RXV_WAY: the way of borrowing at work, RXH_* and one, 0 none; RXV_WHY: RXW_*. RXV_PLAN: the bar's sixteen cells, six
 * numbers each: whose tune, whose beat, whose bits (-1 none), lost, how hard that beat hits there, and the note of the tune heard
 * there, 0 its lowest of the bar to 1 its highest (a half where it has but one). RXV_NOTE: each station's own note now, the same way.
 * RXV_KEPT: each kept moment, 0 empty, else its TUNE and one */
#define RX_SLOT 66
enum { RXV_LAYOUT, RXV_DID, RXV_WHAT, RXV_MOVED, RXV_THROWN, RXV_UNI, RXV_NUDGES, RXV_UNDO, RXV_OWNUNI, RXV_OWNNUDGES,
       RXV_RUN, RXV_U, RXV_A, RXV_B, RXV_PHI, RXV_M, RXV_R, RXV_C, RXV_LOST, RXV_Q, RXV_STEP, RXV_WA0, RXV_WA1, RXV_WN0, RXV_WN1, RXV_AIR,
       RXV_WAY, RXV_WHY, RXV_LOCKED, RXV_HELD, RXV_BEAT, RXV_BITS,
       RXV_VAL, RXV_HITS = RXV_VAL + RX_NP, RXV_ST = RXV_HITS + RX_NS, RXV_PLACE = RXV_ST + RX_NS, RXV_POW = RXV_PLACE + RX_NS,
       RXV_KEPT = RXV_POW + RX_NS, RXV_PLAN = RXV_KEPT + RX_NKEPT, RXV_NOTE = RXV_PLAN + 16 * 6, RX_VIEW = RXV_NOTE + RX_NS };

/* the air's choices, all drawn from whole numbers: the same on every machine */
double rx_hash(int32_t a, int32_t b, int32_t c);        /* the mockup's hash, 0 to 1 */
typedef struct { int n, order[RX_NS], side[RX_NS]; double place[RX_NS], pow[RX_NS]; } rx_uni;
void rx_universe(int n, rx_uni *u);
void rx_throw(int uni, float *v);                       /* universe 1..1023: every value but TUNE, SLIP, LEVEL and ON HIT, into v */
int rx_nudge(float *v, int seed);                       /* four values moved a little: how many */
int rx_preset_n(void);
const char *rx_preset_name(int i);
void rx_preset(int i, float *v, int16_t *blob);         /* its values, and its universe into blob (what is kept there stays) */

int rx_is(int t);                                       /* track t holds one */
void rx_bind(void *state, int t);
void rx_unbind(void *state);
void rx_forget(void);
void rx_fresh(void);
void rx_own(int t);                                     /* what steps threw on track t's is gone */
typedef struct { float v[RX_NP]; int16_t blob[2]; uint8_t preset; char name[12]; } rx_sound;        /* its whole sound: its values, and all its name is made of */
int rx_change(int t, int act, int b, rx_sound *to);     /* as bk_change: what act would make of track t's. INST_ACT's result; 0 nothing to do; -1 no such thing */
void rx_change_to(int t, int act, int b, const rx_sound *to);
#define RX_NPAST 60             /* steps of its own history */
void rx_keep(int t);                                    /* track t's sound is about to change: as it is now, into its history */
void rx_turn(int t, int id, float v);                   /* a value of it is about to be turned to v by hand */
float rx_heard(int t, int id);                          /* a value as it is heard: thrown by a step, or the player's own */
void rx_blob_loaded(int16_t *b, const int16_t *was);     /* a preset's numbers have come over what the track had: what is the track's own is put back */
void rx_title(int t, int heard, char *out, int cap);    /* the player's own name, DICE 417, or the preset's, and " +2" for two nudges */
int rx_view(int t, float *out);                         /* RX_SLOT's numbers: how many, 0 if the track holds none */
const char *rx_idle(const float *v, int id, const char **why);      /* a value that does nothing as things stand, for the Move's dark box, and why, for the voice; 0: it does something */

/* ---- between it and the sequencer (core/seq.c, core/badrec_notes.c) */
void rx_enter(void *state, const void *inctx);          /* it is told the clock, and no more */
void rx_brain(void *state, const void *inctx);          /* the next 32 frames' choices, if they are to be made: before the stretch's notes, so that both agree */
void rx_tell(int k, double at, float v, float len, float gap, int pitch);       /* station k is struck at that sixteenth of the clock (under 0: it is stopped, now): how hard 0..1, how long it lasts and how long until the next, in sixteenths */
void rx_epoch(void);                                    /* the clock stopped or began: what was told before is over */
/* track t's radio now. way: the way of borrowing at work, RXH_*, -1 one station plays straight, or none. m, r: whose tune, whose beat. fresh: a sixteenth has just begun.
 * off: how many sixteenths the song is ahead of the clock. near: the stations whose hits it has a use for, a bit each. length: its LENGTH, a step's lock or throw in it */
typedef struct { int way, m, r, fresh; long off; unsigned near; float length; } rx_now;
int rx_now_of(int t, rx_now *w);                        /* 0: it is not playing */
int rx_early(int t, double at);                         /* a hit at that sixteenth of the clock belongs to a cell that has not begun */
int rx_now_at(int t, double at, rx_now *w);             /* rx_now_of, in the cell that hit belongs to: way, m and r of one that has not begun */
unsigned rx_hears(int t);                               /* the tracks track t's radio may listen to, a bit each: they are played before it (core/dsp.c, order_make) */

/* what the radio asks of the rest: the check of it alone (tools/badrectest.c) gives its own */
extern const float *(*rx_air)(int k, int side);         /* station k's sound, this stretch's; 0: none */
extern int (*rx_station_is)(int t, int k);              /* what station k is to track t's radio, RXS_* */
extern void (*rx_tap)(int k, double at, float v, float len, float gap, int pitch);       /* 0, or told of every hit while the clock runs */
extern int (*rx_why)(int t, int k);                     /* why that radio cannot move station k's notes, RXW_* */
int rx_is_to(int t, int k);                             /* .. as the song has it (badrec_notes.c) */
int rx_why_not(int t, int k);
int rx_bar(int t, int k, float *vel, float *pitch);     /* station k's hits in track t's radio's bar's sixteen steps, for the picture: how hard (under 0: a note only glides to there, and none is struck), and its highest note */

/* ---- its kept sounds (core/badrec_kept.c). Station k's lies in place k of its track's sounds. All of these but the first three are the sound's thread's */
#define RX_NKHIT 256
typedef struct { double at; float v, len, gap; int frame, skip; } rx_khit;       /* in sixteenths of its own; the frame it begins at, and how many more until a slow note has arrived */
typedef struct { const float *d, *r; int n, code; float rate;                    /* the sound it was found in */
                 int len, use, nh; double per; float mg; rx_khit h[RX_NKHIT]; } rx_kept;       /* sixteenths, and frames, that it plays; frames a sixteenth; how much louder it is made */
int rx_scene_bars(int t, int scene);                    /* how many bars a scene is, for a station of track t's radio: 1 to 8. 0: it holds no clip but the radio's */
int rx_kept_len(int t, int k);                          /* how many sixteenths of kept sound station k plays. 0: its track, live */
int rx_kept_gone(int t, int k);                         /* .. and that sound is missing */
int rx_any_kept(int t);                                 /* how many stations are kept sounds */
int rx_kept_code(int frames, float rate, float bpm);    /* the number a project keeps for a sound that long, kept at that tempo */
int rx_kept_is(int code);                               /* .. and whether a number is one of those */
void rx_kept_look(int t, int k);
const rx_kept *rx_kept_of(int t, int k);                /* 0: none, or its hits are not found yet */
void rx_serve(void);                                    /* hits are found here, off the sound's thread, a sound a call */
void rx_settle(void);                                   /* .. all of them at once, where one thread does everything */
void rx_kept_drop(int t, int now);
double rx_kept_next(const rx_kept *K, double p, int *i);        /* round and round: the first hit at or after sixteenth p of the song */
double rx_kept_last(const rx_kept *K, double p, int *i);        /* .. the last before it */
int rx_kept_half(const rx_kept *K, long s, int *which, double *when, int cap);     /* its hits in the half bar that sixteenth lies in: how many */
int rx_kept_which(const rx_kept *K, long s, double at, int *n);  /* which of them the one at `at` is, and of how many */
void rx_kept_draw(int t, int k, long s);
const float *rx_kept_bar(int t, int k);                 /* how hard it is struck at this bar's sixteen steps, for the picture: any thread may ask */
long rx_bar_of(int t);                                  /* the sixteenth of the song that bar begins at */
void rx_beats(int t, int r, double at, int *i, int *n); /* for track t's radio: a live station's hits in the half bar at hand: how many, and which of them the one at that sixteenth of the clock is (badrec_notes.c) */
extern void (*rx_count)(int t, int r, double at, int *i, int *n);      /* (the check of the radio alone gives its own) */

extern unsigned rx_all;                                 /* the tracks that hold one, a bit each: 0 and nothing here is ever called */
void rx_look(void);                                     /* .. looked up: once a block */
void rx_clock(void);
void rx_before(int64_t t0, int64_t t1);                 /* before a stretch's notes: the choices, and what follows from them for the notes of other tracks */
/* a note as a clip plays it. len: as long as it lasts, so with TO NEXT to where it lands (809). came: the voice of a note before it glides on as it, so it is no strike. The rest is
 * its shape's, as the queue has it: only q_again and q_glides read it */
typedef struct { int64_t tick; int32_t len; int16_t step; int8_t clip; uint8_t pitch, vel, came; uint8_t fl, wp, tw, to; int16_t ts; int64_t land; } rx_note;
int rx_takes(int type, int t, const rx_note *e, int slide);     /* a queued note of track t's is about to start. 1: it is not to: the radio deals that track's */
void rx_given(int came);                                /* .. and has. came: not struck, a note glided to it */
void rx_struck(int t, int pitch, int vel);              /* a note reached track t's instrument */
void rx_level(int t, const float *l, const float *r, int n);     /* track t's sound of this stretch, after its effects */
void rx_notes_stop(void);                               /* the clock stopped: nothing is withheld and nothing waits */
/* what it asks of the sequencer (core/seq.c) and of the mixer (core/dsp.c) */
int q_ahead(int t, int64_t until, rx_note *out, int cap);       /* the notes track t's clip starts from now until then, those that wait among them: how many. A chance counts as if it fell well; nothing is moved by it */
void q_let_go(int t, int (*stays)(int t, int pitch, int64_t end));      /* every note the queue holds down on track t ends now, those that glide among them (809), but those that stay (0: none does) */
int q_glides(int t, const rx_note *a, const rx_note *b);          /* the first of them has TO NEXT, and is to glide on to the other if nothing changes (809) */
int q_waits(int t, int pitch, int64_t until);           /* a note of its clip's, at that pitch, waits to start before then */
void q_deal(int t, int64_t tick, int clip, int step, int pitch, int vel, int len);       /* a note of track t's is started there by the radio. It is plain (809) */
void q_again(int t, int64_t tick, const rx_note *e, int len);   /* .. a note of its clip's is struck there once more, for so long, with its shape from where it is in it */
void d_rx_clock(int t);                                 /* rx_enter, and rx_brain, with the clock as that track's instrument is given it */
void d_rx_brain(int t);
int d_sounds(int t);                                    /* track t gets past its own fader: not muted, by itself, a lane or a solo, and its level over nothing */
#endif
