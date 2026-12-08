/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* EVIL GENIUS, a whole SID chip a voice with PAL modulators (docs/DEVICES-PLAN.md 5.5): its values by id, its lists,
 * its own shapes kept beside the values, and its picture. The engine (evil.c), its description (devices.c), the Move
 * (ctl.c, ui.c, leds.c), the picture (view.c) and the page read these. */
#ifndef FD_EVIL_H
#define FD_EVIL_H
#include <stdint.h>

#define EV_NV 8                 /* voices: a chip each */
/* a PAL modulator's seven values, three of them; an oscillator's five, three of them */
enum { EVP_WAVE, EVP_TO, EVP_SPEED, EVP_DEPTH, EVP_PHASE, EVP_FADE, EVP_TRIG, EVP_N };
enum { EVO_WAVE, EVO_COARSE, EVO_FINE, EVO_WIDTH, EVO_MOD, EVO_N };
enum { EVE_A, EVE_D, EVE_S, EVE_R, EVE_N };
enum { EV_CLOCK,
       EV_PAL0,                                         /* EV_PAL(k, f) */
       EV_OSC0 = EV_PAL0 + 3 * EVP_N,                   /* EV_OSC(n, f) */
       EV_DETUNE = EV_OSC0 + 3 * EVO_N,
       EV_ENV0,                                         /* EV_ENV(n, f): the chip's three envelopes, 0..15 each */
       EV_LINK2 = EV_ENV0 + 3 * EVE_N, EV_LINK3, EV_RESTART,
       EV_FREQ, EV_RES, EV_MODE, EV_IN, EV_FENV, EV_KEY,
       EV_FA, EV_FD, EV_FS, EV_FR,                      /* the filter's envelope, a software one */
       EV_CHIP,
       EV_VMODE, EV_UNISON, EV_UDET, EV_SPREAD, EV_PORTA, EV_GLIDE, EV_VEL, EV_LEVEL,
       EV_NP };
#define EV_PAL(k, f) (EV_PAL0 + (k) * EVP_N + (f))
#define EV_OSC(n, f) (EV_OSC0 + (n) * EVO_N + (f))
#define EV_ENV(n, f) (EV_ENV0 + (n) * EVE_N + (f))

enum { EVC_50, EVC_X2, EVC_X4, EVC_N };                 /* CLOCK: frames a second, 50, 100, 200 */
/* a PAL modulator's WAVE: the eight shapes (OWN drawn by hand), then the nine chords */
enum { EVW_TRI, EVW_SIN, EVW_SAW, EVW_SQR, EVW_SH, EVW_EXP, EVW_RMP, EVW_OWN,
       EVW_OCT, EVW_5TH, EVW_MAJ, EVW_MIN, EVW_SUS, EVW_7, EVW_MI7, EVW_MA7, EVW_DIM, EVW_N };
#define EVW_NSHAPE EVW_OCT
/* what it moves */
enum { EVT_OFF, EVT_PITCH, EVT_P1, EVT_P2, EVT_P3, EVT_W1, EVT_W2, EVT_W3, EVT_WALL, EVT_FREQ, EVT_RES, EVT_FENV,
       EVT_DETUNE, EVT_LEVEL, EVT_N };
/* SPEED: 1..16 frames a step, then a step of 1/64 .. 1 bar of the tempo */
#define EVS_FRAMES 16
enum { EVS_T64 = EVS_FRAMES, EVS_T32, EVS_T16, EVS_T8, EVS_T4, EVS_T2, EVS_BAR, EVS_N };
enum { EVG_FREE, EVG_NOTE, EVG_ONCE, EVG_HOLD, EVG_N };
/* an oscillator's WAVE: the chip's four wave bits as the firmware's nine; its MOD: SYNC and RING */
enum { EVOW_OFF, EVOW_TRI, EVOW_SAW, EVOW_PUL, EVOW_NOI, EVOW_TS, EVOW_PT, EVOW_PS, EVOW_PTS, EVOW_N };
enum { EVM_OFF, EVM_SYNC, EVM_RING, EVM_BOTH };
#define EVF_LP 1                /* MODE's bits: LP, BP, HP (LP + HP the notch, none off) */
#define EVF_BP 2
#define EVF_HP 4
enum { EVV_POLY, EVV_MONO };
enum { EVGL_ALL, EVGL_LEGATO };

/* OWN, a shape of one's own for each modulator, kept beside the values (docs/DEVICES-PLAN.md 1.1.2, the track's
 * sblob): EV_OWNN numbers each, its 16 steps (-100..100: percent, or a 24th of two octaves on a pitch, which is a
 * semitone each 100 / 24), its LENGTH (1..16; 0: never drawn) and its LOOP step (1..LENGTH) */
#define EV_OWNSTEPS 16
#define EV_OLEN 16
#define EV_OLOOP 17
#define EV_OWNN 18
#define EV_BLOB (3 * EV_OWNN)
/* OWN's LENGTH and LOOP as everything reads them: a shape never drawn (LENGTH 0) plays all sixteen steps, LOOP 0 is 1 */
static inline int ev_own_len(const int16_t *o) { return o[EV_OLEN] < 1 ? EV_OWNSTEPS : o[EV_OLEN] > EV_OWNSTEPS ? EV_OWNSTEPS : o[EV_OLEN]; }
static inline int ev_own_loop(const int16_t *o) { const int n = ev_own_len(o); return o[EV_OLOOP] < 1 ? 1 : o[EV_OLOOP] > n ? n : o[EV_OLOOP]; }

/* The picture (view.c w_evil): EVV_HEAD numbers, then each modulator's EVV_MODN (its now, whether it moves a pitch,
 * its frames a step, its WAVE, then EVV_FR frames of it from the start of the window that holds now: semitones on a
 * pitch, else -1..1), then the chip's 25 registers as the newest voice last wrote them and how many frames ago each
 * changed, then EVV_WAVE points of the sound leaving the chip */
#define EVV_HEAD 8              /* sounding, the device's frames, notes begun, CLOCK, the newest voice's note, laughing, its level */
#define EVV_FR 48
#define EVV_MODN (4 + EVV_FR)
#define EVV_NREG 25
#define EVV_WAVE 64
#define EVV_REGS (EVV_HEAD + 3 * EVV_MODN)
#define EVV_WAV (EVV_REGS + 2 * EVV_NREG)
/* Then what the room under the machine is drawn from (docs/DEVICES-PLAN.md 7.3): EVV_RUNH numbers (the frame clock now in
 * frames, a fraction of one with them; frames a second; the beat since Play, -1 stopped; how far into it; frames a beat at
 * the tempo; how many notes follow), then the newest EVV_NN notes, newest first, three numbers each: its pitch, how many
 * frames ago it began, how many ago it ended (-1: still held) */
#define EVV_RUN (EVV_WAV + EVV_WAVE)
#define EVV_RUNH 6
#define EVV_NN 12
#define EVV_NOTES (EVV_RUN + EVV_RUNH)
/* Then the room itself, as ev_room works it out from those (the page and the Move draw the same): EVR_HEAD numbers (the
 * agent's place along the girder 0..1, 1 by the lift; the height of what he stands on, 0 the girder, a note 0.2..1; how high his leap has him, in
 * his own heights; his pose, EVR_STAND..EVR_FLIP; 1 facing left; 1 caught by a bolt, to the bone; the bolt's age in seconds,
 * -1 none; where along the girder it lands; how many platforms follow), then EVR_NP platforms, EVR_PLAT numbers each: where
 * it begins and ends along the girder, its height 0.2..1, 1 while it sounds, and a chord's other notes' heights (-1 none) */
#define EVV_ROOM (EVV_NOTES + 3 * EVV_NN)
#define EVR_HEAD 9
#define EVR_NP 8
#define EVR_PLAT 7
enum { EVR_STAND, EVR_RUN1, EVR_RUN2, EVR_RUN3, EVR_FLIP };
#define EV_VIEW (EVV_ROOM + EVR_HEAD + EVR_NP * EVR_PLAT)

extern const char *const EV_CLOCK_NAME[EVC_N];
extern const char *const EV_WAVE_NAME[EVW_N];
extern const char *const EV_WAVE_SAY[EVW_N];
extern const char *const EV_TO_NAME[EVT_N];
extern const char *const EV_SPEED_NAME[EVS_N];
extern const char *const EV_TRIG_NAME[EVG_N];
extern const char *const EV_OWAVE_NAME[EVOW_N];
extern const char *const EV_OWAVE_SAY[EVOW_N];
extern const char *const EV_OMOD_NAME[4];
extern const char *const EV_MODE_NAME[8];
extern const char *const EV_IN_NAME[8];
extern const uint8_t EV_OWAVE_BITS[EVOW_N];             /* the wave bits (1 TRI, 2 SAW, 4 PUL, 8 NOI) of each of the nine */
int ev_owave_of_bits(int bits);                         /* the nine's one for these bits (NOI with others: NOI) */
int ev_to_pitch(int to);                                /* TO moves a pitch */
int ev_chord(int wave, const int8_t **semis);           /* a chord's notes (semitones up) and their count; 0: not a chord */
int ev_range(float depth);                              /* a chord's octaves on a pitch from DEPTH (-1..1): -3..3, 0 OFF */
/* a modulator's value at a step count (steps since its start, phase not added), as a voice has it: semitones when it
 * moves a pitch, else -1..1 before DEPTH. once: it stops on its last step. rnd: its S&H's seed */
float ev_shape_at(const float *v, const int16_t *blob, int k, double steps, int once, uint32_t rnd);
void ev_own_seed(const float *v, const int16_t *blob, int k, int16_t *own);    /* OWN chosen first: the shape or chord sounding, as steps */

const char *ev_preset_name(int i);
int ev_preset_n(void);
void ev_preset(int i, float *v, int16_t *blob);          /* preset i into v (EV_NP values as a track keeps them) and its blob */
void ev_bind(void *state, int t);
uint32_t ev_freq_reg(float semis);                     /* a note's FREQ register (semitones, 69 the A at 440 Hz) */
uint32_t ev_selftest(int preset);                       /* a note's samples' hash: the same in the page, here and on the Move */
int ev_view(int t, float *out);                         /* the picture: 0 if nothing of it sounds */
void ev_room(const float *view, float *room);           /* the room from a view's notes and clocks (EVV_RUN on): EVR_HEAD + EVR_NP * EVR_PLAT numbers */
#endif
