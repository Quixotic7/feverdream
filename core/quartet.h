/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* QUARTET, four oscillators, paraphonic, semi-modular (docs/DEVICES-PLAN.md 5.2): its values by id, its patch points,
 * and what each value's 0..1 means. The engine (quartet.c), its description (devices.c) and the page read these. */
#ifndef FD_QUARTET_H
#define FD_QUARTET_H

#define QT_NCABLE 16
enum { QT_W1, QT_W2, QT_W3, QT_W4,                      /* each oscillator's wave: TRI, SAW, SQR, NARROW */
       QT_O1, QT_O2, QT_O3, QT_O4,                      /* .. its octave: 32' to 2' */
       QT_F2, QT_F3, QT_F4,                             /* fine tune of 2, 3 and 4, in semitones */
       QT_S2, QT_S3, QT_S4,                             /* SYNC: 2 to 1, 3 to 2, 4 to 3 */
       QT_M1, QT_M2, QT_M3, QT_M4, QT_MN,               /* the mixer's five levels */
       QT_CUT, QT_RES, QT_SPACE, QT_FMODE, QT_FENV, QT_KEY,
       QT_FA, QT_FD, QT_FS, QT_FR, QT_AA, QT_AD, QT_AS, QT_AR, QT_SPLIT,
       QT_L1RATE, QT_L1WAVE, QT_L1PITCH, QT_L1CUT, QT_L2RATE,
       QT_DTIME, QT_DSPACE, QT_DFB, QT_DMIX, QT_DSYNC,
       QT_MODE, QT_GLIDE, QT_LEVEL,
       QT_AT1, QT_AT2, QT_AT3,
       QT_C0,                                           /* cable k: QT_C0 + 3k its source, + 1 its target, + 2 its depth */
       QT_RES2 = QT_C0 + 3 * QT_NCABLE,                  /* the panel's (docs/DEVICES-PLAN.md 9.10 to 9.17), after the cables so older files keep their ids: */
       QT_MTRIG, QT_PPONG, QT_SYNCEN, QT_L1PW, QT_FINE,  /* RES 2; MULTI TRIG; PING PONG; SYNC ENABLE; LFO 1 to pulse width; FINE TUNE */
       QT_PLAY, QT_HOLD, QT_ARATE, QT_AMODE, QT_ADIR, QT_AOCT, QT_ASEQ,      /* ARP / SEQ (9.12) */
       QT_L1ASGN,                                       /* LFO 1's PITCH MOD ASSIGN: 1 & 3, ALL, 2 & 4 (as the instrument's own: the owner, 7 December 2026) */
       QT_NP };
enum { QT_SERIES, QT_PARALLEL, QT_STEREO };            /* FMODE: SERIES high-pass into low-pass, PARALLEL the two summed, STEREO both low-pass, a side each (9.17) */
enum { QV_AMP, QV_SPLIT, QV_DRONE };                   /* VCA MODE (the value once called SPLIT) */
enum { QA_ARP, QA_SEQ, QA_REC };                       /* ARP / SEQ MODE */
enum { QD_ORD, QD_FWBW, QD_RND };                      /* its DIRECTION */
enum { QT_MONO, QT_DUO, QT_PARA };                     /* MODE */
enum { QW_TRI, QW_SAW, QW_SQR, QW_NARROW };            /* an oscillator's wave */
enum { QL_SINE, QL_SAW, QL_RAMP, QL_SQR, QL_STEP, QL_RAND };    /* LFO 1's WAVE, as the instrument's own (the owner, 7 December 2026): SAW rises, RAMP falls; STEPPED and RANDOM from the sample and hold. qt_lfo_old moves a file from before */    /* LFO 1's WAVE out, as its knob chooses (SINE first: 9.17; a file from before is moved up one) */

/* the outputs, a cable's source (0: none) */
enum { QO_NONE, QO_PITCH, QO_GATE, QO_VEL, QO_PRESS, QO_L1WAVE, QO_L1SH, QO_L1NOISE, QO_OSC1, QO_OSC2, QO_OSC3, QO_OSC4,
       QO_MIX, QO_FOUT1, QO_FOUT2, QO_FENV, QO_FEND, QO_AENV, QO_AEND, QO_ATT1, QO_ATT2, QO_ATT3, QO_L2TRI, QO_L2SQR,
       QO_MODWHL, QO_OUTL, QO_OUTR, QO_DOUTL, QO_DOUTR,  /* the back (docs/DEVICES-PLAN.md 9.13): the mod wheel; the instrument's own output; the delay alone */
       QO_EXP, QO_ACV, QO_AVEL, QO_AGATE, QO_CLKOUT,     /* expression (MIDI controller 11); ARP / SEQ's notes and its clock (9.12, 9.13) */
       QO_MULT,                                         /* the two MULTs' four points each, as outputs (9.17 #10) */
       QO_N = QO_MULT + 8 };
/* the inputs, a cable's target (0: none) */
enum { QI_NONE, QI_L1RATE, QI_L1SYNC,
       QI_P1, QI_FM1, QI_PWM1, QI_P2, QI_FM2, QI_PWM2, QI_P3, QI_FM3, QI_PWM3, QI_P4, QI_FM4, QI_PWM4,
       QI_MX1, QI_MX2, QI_MX3, QI_MX4, QI_MXN,
       QI_FIN1, QI_FIN2, QI_CUT1, QI_CUT2, QI_AMT,
       QI_FTRIG, QI_ATRIG,
       QI_OIN1, QI_OIN2, QI_CV1, QI_CV2,
       QI_DIN1, QI_DIN2, QI_DT1, QI_DT2, QI_DFB1, QI_DFB2, QI_DMIX,
       QI_A1IN, QI_A1CV, QI_A2IN, QI_A2CV, QI_A3IN, QI_A3CV,
       QI_L2RATE,
       QI_DSYNC, QI_INST, QI_ARATE, QI_CLKIN, QI_AONOFF, QI_ARESET,          /* the delay's clock; INST IN; ARP / SEQ's RATE IN, CLK IN, ON/OFF, RESET */
       QI_MULT,                                         /* the two MULTs' four points each, as inputs */
       QI_N = QI_MULT + 8 };

#define QT_CUT_LO 20.0f         /* CUTOFF, Hz, by ratio */
#define QT_CUT_HI 20000.0f
#define QT_T_LO 1.0f            /* the envelopes' times, ms, by ratio */
#define QT_T_HI 10000.0f
#define QT_L1_LO 0.05f          /* LFO 1's rate, Hz, by ratio */
#define QT_L1_HI 100.0f
#define QT_L2_LO 0.05f
#define QT_L2_HI 20.0f
#define QT_DT_LO 20.0f          /* the delay's time, ms, by ratio */
#define QT_DT_HI 1000.0f
#define QT_GLIDE_HI 2000.0f

extern const char *const QT_OUT_NAME[QO_N];             /* "FILTER ENV END": a point's name, as the page and the Move show it */
extern const char *const QT_IN_NAME[QI_N];
extern const char *const QT_OUT_SAY[QO_N];              /* "Filter envelope": as it is said */
extern const char *const QT_IN_SAY[QI_N];
extern const unsigned char QT_OUT_MOD[QO_N];            /* which section (module) a point is in, in the patch side's order */
extern const unsigned char QT_IN_MOD[QI_N];
extern const char *const QT_MOD_NAME[];                 /* the sections: KEYS, LFO 1, OSC 1 .. */
int qt_preset_n(void);
int qt_div(float v);                                    /* TIME with SYNC: which of the eight divisions, 1/32 to a bar */
const char *qt_div_name(float v, int spoken);
const char *qt_preset_name(int i);
void qt_preset(int i, float *v);
/* a QUARTET's values as a file from before the panel kept them (version 1), made to sound as they did (9.17): CUTOFF
 * is filter 2's now (old CUTOFF moved by old SPACING), SPACING turned round, RES 2 takes RES, LFO 1's wave a place up */
void qt_old(float *v);
void qt_lfo_old(float *v);                              /* a version 2 file's LFO 1 WAVE onto the six shapes */
enum { QR_NOTE, QR_REST, QR_TIE, QR_RATCHET };          /* what REC puts in (qt_rec_put) */
/* REC: into track k's (an fd_track) sequence seqi (0..11), a step of n notes at vel (QR_NOTE), a silent step (QR_REST), the last
 * step tied on one more (QR_TIE) or repeated once more in its step, 1 to 4 and round (QR_RATCHET) */
void qt_rec_put(void *track, int seqi, const int *notes, int n, int vel, int what);
void qt_bind(void *state, int t);

#endif
