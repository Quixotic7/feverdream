/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Feverdream's core, phase 1: the model, the parameter tables, the sound, the sequencer, the control layer, the
 * screen, the lights and the words. Portable C, no operating system below app.c (docs/ARCHITECTURE.md 2).
 *
 * Two contexts (app.c): the audio thread runs q_process; the control thread runs everything else. One mutex with
 * priority inheritance keeps them apart for now; nothing done under it allocates, logs or touches a file.
 * ARCHITECTURE.md 3 asks for lock-free queues and a playable copy instead: that is still to do. */
#ifndef FD_CORE_H
#define FD_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "gfx.h"

#define FD_VERSION "0.1.0"
const char *fd_version(void);                           /* version.c: FD_VERSION, and the commit this build was made from ("unknown" where none was given) */
const char *fd_commit(void);
const char *fd_beta(void);                              /* the beta it is: "4", "4+" (changes after beta 4), or "" (none) */
#define FD_NT 8                 /* tracks */
#define FD_NC 16                /* clips a track in the session, which is also the scenes */
#define FD_NCO 64               /* clips a track of their own: an item's on the timeline, in no session slot (docs/mockups/arranger/NOTES.md 1) */
#define FD_NCA (FD_NC + FD_NCO) /* every clip a track has: the session's, then the own ones */
#define FD_NPAGE 16             /* pages a clip, of 16 steps */
#define FD_NS 256
#define FD_NN 768               /* notes a clip */
#define FD_NL 256               /* parameter locks a clip (a recorded move is a lock a step it passed) */
#define FD_CHORD 8              /* notes a step */
#define FD_SR 44100
#define FD_STEP 1152            /* master ticks in a 16th note: every speed and the triplet feel divide it whole */
#define FD_BAR (16 * FD_STEP)
#define FD_SUB 24               /* a note's length is counted in 24ths of its clip's step */
#define FD_MICRO 48             /* master ticks in one micro unit: 1/384 of a whole note */
#define FD_CLEAR_MS 180u        /* a step that is on is cleared only by a click shorter than this: a slow press, short of a hold, changes nothing */
#define FD_HOLD_MS 300u         /* the hold window, and .. */
#define FD_DOUBLE_MS 300u       /* .. the double-click window (docs/DESIGN.md 1.1): the only copies */

/* ------------------------------------------------------------------ the surface (schwung docs/API.md) */
enum { N_KNOB_TOUCH0 = 0, N_VOL_TOUCH = 8, N_JOG_TOUCH = 9, N_STEP0 = 16, N_PAD0 = 68 };
enum { CC_JOG_CLICK = 3, CC_JOG = 14, CC_STEP_ICON0 = 16, CC_TRACK4 = 40, CC_TRACK1 = 43, CC_SHIFT = 49, CC_MODE = 50,
       CC_BACK = 51, CC_CAPTURE = 52, CC_MINUS = 54, CC_PLUS = 55, CC_UNDO = 56, CC_LOOP = 58, CC_COPY = 60,
       CC_LEFT = 62, CC_RIGHT = 63, CC_KNOB1 = 71, CC_VOLUME = 79, CC_PLAY = 85, CC_REC = 86, CC_MUTE = 88,
       CC_SAMPLE = 118, CC_DELETE = 119 };
/* the LED palette's entries used (schwung src/shared/constants.mjs) */
enum { C_OFF = 0, C_DGREY = 124, C_GREY = 119, C_LGREY = 118, C_WHITE = 120, C_GREEN = 126, C_DGREEN = 85,
       C_RED = 127, C_DRED = 65, C_BLUE = 125, C_DBLUE = 97, C_AMBER = 38, C_PINK = 25 };

/* ------------------------------------------------------------------ parameters (ARCHITECTURE.md 4) */
enum { K_CONT, K_INT, K_CHOICE, K_TOGGLE };
enum { CV_LIN, CV_EXP, CV_BI, CV_GAIN };
enum { U_NONE, U_HZ, U_MS, U_DB, U_PCT, U_SEMI, U_STEPS, U_CENT, U_BPM, U_LEN, U_MICRO, U_COND, U_PAN, U_X, U_RPM, U_NUM, U_HUND, U_DBV, U_FADE, U_TIMES,
       U_BSHAPE, U_BHARD, U_BHEAT, U_BEAR, U_BTILT, U_BRIP, U_BOCT, U_WAYS,
       U_RTUNE, U_ROFF, U_RPACE, U_RSLIP, U_RFAR, U_ROCT, U_RLEV };       /* BRACKISH's, which say words (brackish.h): TUBE+, MALLET, ICY, R94, L40, UP 3, +1 (and 0, where another device says +0) */
/* U_R..: BAD RECEPTION's (badrec.h): 91.8, OFF or a percentage, 11 BARS, 1.6 BEATS, NEXT, 2.0 OCT, OFF or decibels */
/* U_WAYS: semitones both ways (BEND RANGE): "2 ST", with no plus */
/* U_DBV: a value that is decibels already (ZONES' zone level), where U_DB is a gain; U_FADE: ms, IN below 0, OUT above (EVIL's FADE); U_TIMES: X1, X2.5 (SCOPE's GAIN) */
/* each parameter's icon (core/icons.c, docs/DESIGN.md 3.1): what it does, drawn */
enum { PIC_BAR, PIC_CUTOFF, PIC_RES, PIC_ENVAMT, PIC_KEYTRK, PIC_FA, PIC_FD, PIC_FS, PIC_FR, PIC_AA, PIC_AD, PIC_AS,
       PIC_AR, PIC_WAVE1, PIC_WAVE2, PIC_LWAVE, PIC_OCT2, PIC_OCTAVE, PIC_DETUNE, PIC_OSCMIX, PIC_SUB, PIC_NOISE,
       PIC_GLIDE, PIC_VEL, PIC_LEVEL, PIC_LRATE, PIC_LPITCH, PIC_LCUT, PIC_PW, PIC_START, PIC_SLEN, PIC_TUNE, PIC_PAN,
       PIC_MODE, PIC_REV, PIC_LAYOUT, PIC_KEY, PIC_SCALE, PIC_MICRO, PIC_RATCH, PIC_CHANCE, PIC_COND, PIC_FUNC,
       PIC_AMOUNT, PIC_LENGTH, PIC_SLIDE, PIC_SPEED, PIC_FEEL, PIC_LOOPLEN, PIC_DIR, PIC_MIXLEVEL, PIC_SEND1,
       PIC_SEND2, PIC_SEND3, PIC_BITS, PIC_REDUX, PIC_DRIVE, PIC_HOLES, PIC_REPEAT, PIC_ENTER, PIC_CHOKE,
       PIC_RT_OUT, PIC_RT_NOTES, PIC_RT_MOUT, PIC_RT_MIN, PIC_RT_IN, PIC_KITLAY, PIC_LOOPON, PIC_LOOPA, PIC_LOOPB, PIC_FTYPE, PIC_FADEIN, PIC_FADEOUT, PIC_PADFX, PIC_SNAP, PIC_QWAVE, PIC_WCYCA, PIC_WCYCB, PIC_WLWAVE, PIC_WFTYPE, PIC_WSLOPE, PIC_SCHORD, PIC_SPICK, PIC_STUNE, PIC_SSTRING, PIC_SCAPO, PIC_SHAND,
       PIC_EVPAL1, PIC_EVPAL2, PIC_EVPAL3, PIC_EVOWAVE, PIC_EVOMOD, PIC_EVMODE, PIC_EVCHIP, PIC_EVIN, PIC_EVLINK, PIC_EVVMODE, PIC_EVHR, PIC_EVUNI, PIC_N };
enum { PF_LOCK = 1, PF_TOP = 2, PF_BOT = 4 };    /* PF_BOT: a word for its bottom, choices[0] (JUNE's PORTA: OFF) */    /* PF_TOP: a K_CONT value with a word for its top, choices[0] (ENVELOPE's HOLD: HELD) */

typedef struct {
    uint8_t id;                 /* stable: saved in projects and locks */
    const char *name;           /* "Filter Frequency": what is said */
    const char *label;          /* "CUTOFF": at most ten characters, one large line */
    uint8_t kind;
    float min, max, def;        /* K_CONT: the value is kept 0..1 and min..max is what it means; def is 0..1 */
    uint8_t curve, unit, picto, flags;
    const char *const *choices;
} fd_param;

typedef struct { const char *name; uint8_t n; uint8_t ids[8]; } fd_page;
typedef struct {
    const char *name;           /* "SUB" */
    const char *say;            /* "Sub synth" */
    const fd_param *par;
    int npar;
    const fd_page *page;
    int npage;
    int front;                  /* it has a front item before its pages */
} fd_dev;

enum { DV_PADS, DV_SEQ, DV_SOUND, DV_MIX, DV_N };
/* past the chain the Move walks: a track's two insert effects, then the three returns and the master, which are the
 * project's and answer for any track. The page shows these; the Move's screen does not yet. */
enum { DV_INS1 = DV_N, DV_INS2, DV_DELAY, DV_REVERB, DV_CHORUS, DV_MASTER, DV_INS3, DV_INS4, DV_ALL };
/* a track's effects are a chain of up to FD_NINS, kept packed from the front; these turn a device id into a place in
 * it and back (-1: not an effect) */
#define DV_INS_SLOT(dv) ((dv) == DV_INS1 ? 0 : (dv) == DV_INS2 ? 1 : (dv) == DV_INS3 ? 2 : (dv) == DV_INS4 ? 3 : -1)
#define DV_OF_SLOT(s) ((s) < 2 ? DV_INS1 + (s) : DV_INS3 + (s) - 2)
/* a return that holds one of a chain's kinds of effect in place of the delay, the reverb or the chorus (fd_project.ret_ins):
 * return A's and return B's. They stand past the Move's own knob targets (ctl.h: DV_ALL + 1 to + 3), so no number a
 * client already sends means anything else than it did */
enum { DV_RETA = DV_ALL + 4, DV_RETB };
#define DV_RET_BUS(dv) ((dv) == DV_RETA ? 0 : (dv) == DV_RETB ? 1 : -1)
/* the strips' places past a return's first (which is DV_RETA / DV_DELAY .. as before), and their MIX (docs/M0-AUDIT.md 227):
 * past every number the Move's controls give a device or a knob's target */
#define DV_SFX0 40
#define DV_SFX(s, i) (DV_SFX0 + (s) * 4 + (i))
#define DV_SFX_S(dv) ((dv) >= DV_SFX0 && (dv) < DV_SFX0 + 12 ? ((dv) - DV_SFX0) / 4 : -1)
#define DV_SFX_I(dv) (((dv) - DV_SFX0) % 4)
#define DV_SMIX0 (DV_SFX0 + 12)
#define SX_MIX_INST(s) (0xFFFFFF00u + (uint32_t)(s))
#define DV_SMIX_S(dv) ((dv) >= DV_SMIX0 && (dv) < DV_SMIX0 + 3 ? (dv) - DV_SMIX0 : -1)
/* a strip's SEQ (part 37, docs/M0-AUDIT.md 243): the track SEQ's own values a strip's step has (TRIG: LENGTH, MICRO, CHANCE,
 * CONDITION, FUNCTION, AMOUNT; CLIP: SPEED, LOOP LEN, DIRECTION), no note, velocity, ratchet or slide */
#define DV_SSEQ0 56
/* a strip's modulators (part 37; docs/M0-AUDIT.md 248): 64 + 8 s + slot, as a track's DV_MOD1 + slot */
#define DV_SMOD0 64
#define DV_SMOD(s, i) (DV_SMOD0 + 8 * (s) + (i))
#define DV_SMOD_S(dv) ((dv) >= DV_SMOD0 && (dv) < DV_SMOD0 + 24 ? ((dv) - DV_SMOD0) / 8 : -1)
#define DV_SMOD_I(dv) (((dv) - DV_SMOD0) % 8)
#define DV_SSEQ_S(dv) ((dv) >= DV_SSEQ0 && (dv) < DV_SSEQ0 + 3 ? (dv) - DV_SSEQ0 : -1)
/* a track's MIDI effects, the zone between its sequencer and its instrument (docs/DEVICES-PLAN.md 1.1): past the
 * returns, so no number a client already sends means anything else */
#define FD_NMFX 4
#define FD_MBLOB 256            /* numbers a MIDI effect may keep beside its values (docs/DEVICES-PLAN.md 1.1.2): 512 bytes */
#define FD_QSEQ 12              /* QUARTET's sequences (docs/DEVICES-PLAN.md 9.12): four a bank, three banks */
#define FD_QSTEP 256            /* .. and the most steps one holds */
/* a step of one: up to four notes (0: none; a chord goes to the oscillators as held keys do), its velocity, and meta:
 * QS_REST a silent step, the low two bits its ratchet less one (it plays 1 to 4 times in its step), bits 2 to 6 how
 * many steps are tied on after it */
typedef struct { uint8_t n[4], vel, meta; } fd_qstep;
#define QS_REST 0x80
#define QS_RAT(m) (((m) & 3) + 1)
#define QS_TIES(m) (((m) >> 2) & 31)
#define FD_PLACE_MFX 64         /* a MIDI effect's place, said where an effect's would be: this much more (a preset's text, PRESET_LOAD) */
enum { DV_MFX1 = DV_RETB + 1, DV_MFX4 = DV_MFX1 + FD_NMFX - 1 };
#define DV_MFX_SLOT(dv) ((dv) >= DV_MFX1 && (dv) <= DV_MFX4 ? (dv) - DV_MFX1 : -1)
/* a track's modulators (docs/DEVICES-PLAN.md 1.2): eight slots of devices that make a number, not sound or notes,
 * which the track's values follow (ML_MOD). Past the MIDI effects, so no number a client sends means anything else */
#define FD_NMOD 8
#define FD_PLACE_MOD 96         /* a modulator's place, said where an effect's would be: this much more (a preset's text, PRESET_LOAD) */
enum { DV_MOD1 = DV_MFX4 + 2, DV_MOD8 = DV_MOD1 + FD_NMOD - 1 };
#define DV_MOD_SLOT(dv) ((dv) >= DV_MOD1 && (dv) <= DV_MOD8 ? (dv) - DV_MOD1 : -1)
enum { MO_NONE, MO_LFO, MO_RANDOM, MO_ENV, MO_N };

/* the temporary synth's parameters */
enum { SY_WAVE1, SY_WAVE2, SY_OCT2, SY_DETUNE, SY_MIX, SY_SUB, SY_NOISE, SY_GLIDE, SY_CUT, SY_RES, SY_ENV, SY_KEY,
       SY_FA, SY_FD, SY_FS, SY_FR, SY_AA, SY_AD, SY_AS, SY_AR, SY_VEL, SY_LEVEL, SY_LRATE, SY_LWAVE, SY_LPITCH,
       SY_LCUT, SY_PW, SY_SPREAD, SY_EACH, SY_NP };    /* (SY_SPREAD: the two oscillators apart across the sides; SY_EACH: an LFO a key, begun as it goes down. docs/mockups/instruments/NOTES.md) */
/* The sampler's, a set for each of a kit's pads (docs/M0-AUDIT.md 69). Where it starts and where it ends are each a
 * place in the sound, 0..1; the loop's two ends are places between those two. Its mode: 0 plays the sound out
 * (1-SHOT), 1 sounds while the note is held (CLASSIC), with a sustain and a release and, switched on, the loop.
 * SM_FILT: 0 no filter, then low-pass, high-pass, band-pass. (Until version 2 the second value was a length.) */
enum { SM_START, SM_END, SM_TUNE, SM_ATT, SM_DEC, SM_CUT, SM_PAN, SM_LEVEL, SM_MODE, SM_REV, SM_SUS, SM_REL, SM_LOOP, SM_LSTART, SM_LEND,
       SM_FILT, SM_RES, SM_FIN, SM_FOUT, SM_SNAP,                /* (each mode has its own: 1-SHOT a fade in and a fade out, CLASSIC the envelope's four) */
       /* (docs/M0-AUDIT.md 79) one effect of its own, of a kind (SFX_*) with two values whose meaning is the kind's; an LFO,
        * begun afresh by each note, and how far it moves the level, the pitch, the place between the sides and the
        * filter; and a fall of the pitch at the note's start: how far from, and how long it takes */
       SM_FX, SM_FXA, SM_FXB, SM_LRATE, SM_LWAVE, SM_LVOL, SM_LPITCH, SM_LPAN, SM_LFILT, SM_PENV, SM_PDEC, SM_NP };
enum { SFX_OFF, SFX_STRETCH, SFX_LOOP, SFX_PITCH, SFX_PUNCH, SFX_8BIT, SFX_FM, SFX_RING, SFX_SUB, SFX_NOISE, SFX_N };
extern const char *const FD_SFX_AB[SFX_N][4];           /* what an effect's two values are called, kind by kind (devices.c) */
void m_sampler_old(float *p, int ver);                  /* model.c: a sampler's values as an earlier version wrote them, made what they mean now */
enum { PD_LAYOUT, PD_ROOT, PD_SCALE, PD_OCT, PD_SRC, PD_BEND, PD_RANGE, PD_NP };       /* PD_BEND: the left column bends; PD_RANGE: how far the track bends, in semitones (docs/M0-AUDIT.md 793) */
#define FD_BEND_TOP 24          /* BEND RANGE's last place, after 12 */
/* where a track's pads take their scale from (docs/M0-AUDIT.md 89): the project's; none, every semitone; or the track's own */
enum { SS_GLOBAL, SS_NONE, SS_TRACK, SS_N };
enum { TG_MICRO, TG_RATCH, TG_CHANCE, TG_COND, TG_FUNC, TG_AMOUNT, TG_LENGTH, TG_SLIDE, CL_SPEED, CL_FEEL, CL_LEN,
       CL_DIR, SQ_NP };
enum { MX_LEVEL, MX_PAN, MX_S1, MX_S2, MX_NP };      /* the two sends: to return A and to return B */
#define MX_LMUTE MX_NP          /* the mixer's mute as a step locks it (1: muted). Only ever a lock: the mute itself is the track's */
#define MX_BEND (MX_NP + 1)     /* the pitch wheel as a clip's lane BEND keeps it, 0..1, a half at rest: only ever a lock, on the track's mixer because every track has one (docs/M0-AUDIT.md 796) */
/* the starter sounds. A synth track's engine chooses which of these its values (fd_track.synth) mean */
enum { EN_SUB, EN_FM, EN_PLUCK, EN_MULTI, EN_TONE, EN_ELASTI, EN_ZONES, EN_JUNE, EN_QUARTET, EN_WAVES, EN_STRUM, EN_EVIL, EN_BRACKISH, EN_BADREC, EN_N };
/* MULTI's values (multi.c, docs/M0-AUDIT.md 101): its level; semitones up or down; time added to every region's attack;
 * every region's release made shorter or longer (the middle leaves it); a low-pass over them all (full: none) and its
 * resonance; how much the strength of a note matters; how many voices it may sound at once */
enum { MU_LEVEL, MU_TUNE, MU_ATT, MU_REL, MU_CUT, MU_RES, MU_VEL, MU_VOICES, MU_NP };
/* ZONES (docs/DEVICES-PLAN.md 4), the multisampler built by hand: MULTI's eight, then the level's decay and sustain,
 * how far that envelope opens the filter, how long a note slides from the last, and one LFO: its rate and how far it
 * moves the pitch and the filter */
enum { ZN_DEC = MU_NP, ZN_SUS, ZN_FENV, ZN_GLIDE, ZN_LRATE, ZN_LPITCH, ZN_LFILT, ZN_NP };
/* A ZONES track's zones (fd_track.zone), packed from the front, zone n's sound named in slot[n].path. Each is these
 * numbers: its keys LO to HI and the key it plays as recorded; its strengths VLO to VHI (1..127); its group (0..7);
 * WHEN 0 on the press, 1 on the release; LOOP 0 off, 1 on; TUNE in semitones (-48..48, cents as the fraction); LEVEL
 * in dB (-60..12); PAN -1..1; START, END, LOOP START and LOOP END as parts of the sound (0..1) */
#define FD_NZONE 64
#define FD_NZGRP 8
enum { ZF_LO, ZF_HI, ZF_ROOT, ZF_VLO, ZF_VHI, ZF_GRP, ZF_WHEN, ZF_LOOP, ZF_TUNE, ZF_LEVEL, ZF_PAN, ZF_START, ZF_END, ZF_LS, ZF_LE, ZF_N };
/* a group's: how its zones are chosen when more than one fits (ZT_*), how far VELOCITY's neighbours blend (0..1), and
 * how fast a release zone falls the longer its key was held (seconds to silence, 0..10; 0: it does not fall) */
enum { ZG_TRIG, ZG_XFADE, ZG_RFADE, ZG_N };
enum { ZT_STACK, ZT_VEL, ZT_RR, ZT_RAND, ZT_CYCLE, ZT_N };
extern const char *const FD_ZT_NAME[ZT_N];
extern const char *const FD_ZF_NAME[ZF_N];
enum { FM_RATIO, FM_FINE, FM_INDEX, FM_FB, FM_IENV, FM_IDEC, FM_ISUS, FM_RATIO2, FM_INDEX2, FM_VELIDX, FM_AA, FM_AD, FM_AS,
       FM_AR, FM_VEL, FM_LEVEL, FM_LRATE, FM_LPITCH, FM_NP };
/* (PL_WIDTH: how far the second string sits from the first across the two sides; PL_VTONE: how much a hard key
 * brightens the pick. docs/mockups/instruments/NOTES.md) */
enum { PL_TONE, PL_DAMP, PL_DECAY, PL_POS, PL_UNISON, PL_DETUNE, PL_RELEASE, PL_DRIVE, PL_VEL, PL_LEVEL, PL_WIDTH, PL_VTONE, PL_NP };
/* a kit pad holds a sample or a drum synth; the drum synth's pitch is its own, whatever pad it is on. Or an instrument
 * from outside that says it may be a pad's sound (device.h, FD_DEV_PAD): its engine's number in fd_slot.eng, its
 * values in fd_slot.x */
enum { SRC_SAMPLE, SRC_DRUM, SRC_EXT };
/* (DR_SDIR: the sweep falls to the note, DOWN 0, or rises to it, UP 1; DR_CLICK: a click at the very start of the hit,
 * 0 none. docs/mockups/instruments/NOTES.md) */
enum { DR_WAVE, DR_PITCH, DR_SWEEP, DR_SWEEPT, DR_DECAY, DR_NOISE, DR_NDECAY, DR_NTONE, DR_DRIVE, DR_PAN, DR_LEVEL, DR_SDIR, DR_CLICK, DR_NP };
/* effects: two inserts a track, each of a kind with up to four values; three returns and the master for the project */
/* REVERB's values (0..6 as they always were), and MODE's rooms (core/verb.c). CLASSIC is the REVERB from before the rooms, to the
 * bit: what a project saved then opens as (docs/M0-AUDIT.md 780) */
enum { RVB_SIZE, RVB_DECAY, RVB_DAMP, RVB_PRE, RVB_WET, RVB_LOCUT, RVB_MOD, RVB_MODE, RVB_HICUT, RVB_BASS, RVB_EARLY, RVB_DIFFUSE, RVB_WIDTH, RVB_DUCK, RVB_RELEASE, RVB_NP };
enum { RVM_HALL, RVM_ROOM, RVM_PLATE, RVM_CHAMBER, RVM_STUDIO, RVM_CLOUD, RVM_CLASSIC, RVM_N };
void m_reverb_old(float *row);                          /* a REVERB's values, all but its first five as it was before the rooms had them */
enum { IN_NONE, IN_DRIVE, IN_CRUSH, IN_FILTER, IN_COMP, IN_EQ, IN_TREM, IN_CHORUS, IN_GATE, IN_DELAY, IN_REVERB, IN_LOFI,
       IN_ECF,                  /* seventeen from here: Elasticat's effect machines (elasti_fx.h) */
       IN_UTIL = IN_ECF + 17, IN_WIDTH, IN_SCOPE, IN_SPECTRUM, IN_EQ8,     /* docs/DEVICES-PLAN.md 10: the basics */
       IN_LGATE, IN_STUTTER, IN_RESON, IN_PITCH,        /* the four the review of the effects asked for (docs/mockups/fx/NOTES.md, New effects) */
       IN_N };
enum { OFF_SEQ = 1, OFF_SOUND = 2, OFF_INS = 4 };
/* the MIDI effects there are (docs/DEVICES-PLAN.md 2): a track's zone holds up to FD_NMFX, each of one of these */
enum { MZ_NONE, MZ_MONITOR, MZ_TRANSPOSE, MZ_SCALE, MZ_CHANCE, MZ_MONO, MZ_HARMONIZE, MZ_ARP, MZ_REPEAT, MZ_CHORD, MZ_RANDOM, MZ_SELECT,
       MZ_CROOT, MZ_RAKE, MZ_GRIII, MZ_HSCOPE, MZ_N };     /* (HARMONOSCOPE: docs/HARMONOSCOPE.md) */     /* (the last three: devices group 5, docs/DEVICES-PLAN.md 2.4, 2.7, 2.8) */
extern const char *const FD_MFX_NAME[MZ_N];
#define FD_NINS 4
#define FD_INSP 32              /* values an effect has room for: device.h's FD_NVAL for one made outside, more for the
                                   engine's own (SCOPE's 1 SHOT is its seventeenth). A power of two: an id is masked by it */
/* EQ 8 (docs/DEVICES-PLAN.md 10.5, 10.7): its values are the first set's eight FREQs (0..7) and eight GAINs (8..15), the
 * sixteen a macro or a modulator can reach. The rest is in its block (fd_track iblob): each of sixteen bands (0..7 the
 * first set, 8..15 the second) as ON, TYPE, FREQ (cents over 20 Hz), GAIN (hundredths of a dB), Q (hundredths); a first
 * set's FREQ and GAIN there are unused (its values are); then the device's switches */
enum { E8_ON, E8_TYPE, E8_FREQ, E8_GAIN, E8_Q, E8_NF };
#define E8_B(b, f) ((b) * E8_NF + (f))
enum { E8_MODE = 80, E8_EDIT, E8_SCALE, E8_OUT, E8_ADQ, E8_OS, E8_SPEC, E8_BAND, E8_N };     /* MODE 0 STEREO 1 L/R 2 M/S; EDIT 0 L or M, 1 R or S; SCALE %; OUT hundredths of a dB; SPECTRUM 0 OFF 1 PRE 2 POST; BAND the chosen, 0..7 */
enum { E8T_LC12, E8T_LC24, E8T_LC48, E8T_LSH, E8T_BELL, E8T_NOTCH, E8T_HSH, E8T_HC12, E8T_HC24, E8T_HC48, E8T_N };     /* (the 24s since version 2: an older file's kinds are moved, core/store.c) */
extern const char *const FD_E8_TYPE[E8T_N];
void x_blob_init(int kind, int16_t *blob);              /* an effect's block as a new one has it (core/fx.c) */
float x_ret_meter(int b);                               /* a return's output, for its meter (docs/M0-AUDIT.md 228) */
const float *x_eq8_view(int t, int s, int npts);        /* EQ 8's picture: the curves and the spectrum behind (core/fx.c) */
enum { FX_DL_TIME, FX_DL_FB, FX_DL_TONE, FX_DL_WIDTH, FX_DL_LEVEL, FX_RV_SIZE, FX_RV_DECAY, FX_RV_DAMP, FX_RV_PRE,
       FX_RV_LEVEL, FX_CH_RATE, FX_CH_DEPTH, FX_CH_LEVEL, FX_MS_DRIVE, FX_MS_GLUE,
       FX_CH_VOICE, FX_CH_FDBK, FX_CH_TONE, FX_CH_WIDTH,   /* the chorus's four added after the review of the effects (docs/mockups/fx/NOTES.md) */
       FX_NP };
extern const char *const FD_ENGINE_NAME[EN_N];
extern const char *const FD_INSERT_NAME[IN_N];
/* what DUCK's and COMP's KEY listens to (core/fx.c, the keys): THIS (its own sound), a track T1..T8, a return R1 R2 */
#define FD_KEY_N 11
extern const char *const FD_KEY_NAME[FD_KEY_N];
#define FD_NCUT 31              /* the lines between an ELASTICAT's slices: one fewer than the most slices */
#define FD_NSYNV 128            /* the room a track has for its instrument's values: FM TONE has 115 (docs/M0-AUDIT.md 102) */
#define FD_NPAR 32              /* the most parameters a sound has (the size of a voice's own copy) */

enum { FN_NONE, FN_RESTART, FN_REVERSE, FN_FORWARD, FN_FLIP, FN_RANDOM, FN_RNDFN, FN_LEAP, FN_JUMP, FN_JUMPPG,
       FN_REPEAT, FN_N };
#define FD_NCOND 44             /* none, 1:2 .. 8:8, FILL, !FILL, PRE, !PRE, NEI, !NEI, 1ST, !1ST */
enum { CD_FILL = 36, CD_NFILL, CD_PRE, CD_NPRE, CD_NEI, CD_NNEI, CD_1ST, CD_N1ST };
enum { DIR_FWD, DIR_REV, DIR_PEND, DIR_RND, DIR_N };
#define FD_NSPEED 8
extern const int FD_SPEED_TICKS[FD_NSPEED];             /* master ticks a step at each speed */
extern const char *const FD_SPEED_NAME[FD_NSPEED];
extern const char *const FD_SPEED_SAY[FD_NSPEED];
extern const char *const FD_FUNC_NAME[FN_N];
extern const char *const FD_DIR_NAME[DIR_N];
#define FD_NSCALE 12
extern const char *const FD_SCALE_NAME[FD_NSCALE];
extern const char *const FD_NOTE_NAME[12];

/* ------------------------------------------------------------------ the model (ARCHITECTURE.md 5) */
/* TY_AUDIO: an audio track (docs/M0-AUDIT.md 20). It has no notes and no sequencer of its own: its clips each hold
 * a stretch of a sound, and its one source device, LOOP, plays the launched clip's in time with the clock. */
/* TY_EMPTY: a track with no instrument yet (docs/M0-AUDIT.md 93). It has its sequencer, its effects and its mix, so
 * its notes can play another track or go out as MIDI and other tracks' sound can pass through it; it makes no sound
 * of its own until a device is added, which is the track becoming one of the other kinds */
enum { TY_SYNTH, TY_SAMPLER, TY_KIT, TY_AUDIO, TY_EMPTY, TY_N };
/* LOOP's values (kept where a synth's would be, fd_track.synth). MODE: 0 REPITCH, the stretch is played at whatever
 * speed makes it last the clip's length, so its pitch follows the tempo; 1 SLICE, it is cut on a grid and each piece
 * starts on its beat at its own pitch; 2 FREE, it starts with the clip and runs at its own speed */
enum { LP_MODE, LP_GRID, LP_PITCH, LP_GATE, LP_REV, LP_LEVEL, LP_FOR, LP_NP };     /* LP_FOR: WARP's grain, DRUMS short or TONES long (dsp.c) */
enum { LM_REPITCH, LM_SLICE, LM_FREE, LM_WARP, LM_N };      /* (WARP: as long as the clip and at its own pitch, docs/M0-AUDIT.md 123) */
/* a row an octave of the scale, four octaves up the pads: LY_OCT4 (docs/M0-AUDIT.md 89) */
/* STRUM's own (docs/DEVICES-PLAN.md 5.4): the bottom row its strings, the three above its chords: LY_STRUM */
/* BRACKISH's own (docs/M0-AUDIT.md 751): a column a tank, from the bottom struck, shaken, fed, dropped: LY_TANKS */
/* BAD RECEPTION's own (docs/M0-AUDIT.md 808): a column a station, from the bottom the kept moments, bits, beat, tune in: LY_RADIO */
enum { LY_INKEY, LY_CHROM, LY_KEYS, LY_OCT4, LY_STRUM, LY_TANKS, LY_RADIO, LY_N };
/* A kit's pads have two layouts of their own, kept in the same place (docs/M0-AUDIT.md 50): the left sixteen the shown
 * bank's pads and the right sixteen the chosen pad at sixteen strengths; or all thirty-two the kit's pads, bank 1 on
 * the left and bank 2 on the right. */
/* LK_PITCH: the right sixteen are the chosen pad at sixteen pitches, a semitone a pad upward from a lowest one that Plus and Minus move by octaves (docs/M0-AUDIT.md 89) */
enum { LK_VEL, LK_BOTH, LK_LAYERS, LK_PITCH, LK_N };
#define m_kit_pitch(k) ((k)->type == TY_KIT && (k)->layout == LK_PITCH)
#define m_kit_both(k) ((k)->type == TY_KIT && (k)->layout == LK_BOTH)
#define m_kit_lays(k) ((k)->type == TY_KIT && (k)->layout == LK_LAYERS)       /* the right sixteen are the chosen pad's layers: the lower two rows choose one, the upper two play one alone (docs/M0-AUDIT.md 82) */
extern const char *const FD_TYPE_NAME[TY_N];
extern const char *const FD_LAYOUT_NAME[LY_N];

#define FD_MIDI_DEV 24                                  /* a MIDI device's name, as a track keeps it (mfrom, mto) */
#define FD_MIDI_MOVE "MOVE"                             /* the name that means the Move's own USB socket */
#define FD_MIDI_FM1 "FM-1 MIDI IN"                      /* the FM-1 control surface's MIDI jack (core/fm1.h): heard only by a track that names it (the owner's decision 9) */
/* nch, cond, nrt: a kit's pad's own chance (100 less it), condition and ratchet (less one) on its step, which a kit
 * under LANES plays by (docs/mockups/lanes/NOTES.md); all 0 is a plain step. A note takes its step's when put */
/* sa to sn: the note's shape, a bend and a pressure of its own over the time it sounds (docs/M0-AUDIT.md 809): START and END in
 * tenths of a semitone, IN and OUT in per cent of the note, CURVE -100 to 100, PRESS START and PRESS END in per cent, TO NEXT.
 * (Eighteen bytes with nothing between them, IN and TO NEXT in one: a project has room for 675,840 notes.)
 * All zeros is a plain note; IN and OUT kept as 0 are 25 and 40. In the note, so whatever copies a note carries it. Read and
 * set only by m_shape and m_shape_set (core/shape.c), which know what the zeros mean */
typedef struct { uint8_t step; int8_t micro; uint8_t pitch, vel; uint16_t len; uint8_t nch, cond, nrt, si : 7, sn : 1; int16_t sa, sb; uint8_t so; int8_t sc; uint8_t sp, sq; } fd_note;
typedef struct { int16_t a, b; uint8_t i, o; int8_t c; uint8_t p, q, n; } fd_shape;    /* a shape by itself, kept the same way: a track's for new notes */
/* a shape's eight values in their one order: NOTE_SHAPE's and SHAPE_DEF's d, the file's, the knobs' */
enum { NB_START, NB_IN, NB_OUT, NB_END, NB_NEXT, NB_CURVE, NB_PRESS0, NB_PRESS1, NB_N };
#define NOTE_CHANCE(n) (100 - (n)->nch)
#define NOTE_RATCH(n) (1 + (n)->nrt)
enum { TF_SLIDE = 1, TF_MUTE = 2 };
/* (gvel, gmicro, glen: a ghost step's own velocity, offset and length: drawn on a step with no note, they play nothing,
 * and a note put on the step takes them. 0: none. Not a new step's: deftrig's are always 0. docs/M0-AUDIT.md 156) */
typedef struct { uint8_t chance, cond, ratch, func; int8_t amt; uint8_t flags; uint8_t gvel; int8_t gmicro; uint16_t glen; } fd_trig;
/* A lock: on that step, that parameter of that device is this value. inst is the device's instance id (below), so
 * a lock follows its device when the chain is reordered and is never pointed at another one. A lock whose device is
 * gone is kept, plays nothing, and is shown as unresolved. */
typedef struct { uint8_t step, param; uint32_t inst; float v; } fd_lock;
/* How the locks of one value of one device play in a clip: its lane (docs/mockups/32-seq-automation.png). TRIG, as
 * ever: a lock is taken by its step's notes, or by what sounds when its step has none, and held to the next trig.
 * The other three play by themselves, whatever the notes do: STEP for its own step only, HOLD until the next lock,
 * GLIDE in a line from each lock to the next and from the loop's last round to its first. A clip keeps a way only
 * for the lanes that are not TRIG */
enum { LANE_TRIG, LANE_STEP, LANE_HOLD, LANE_GLIDE, LANE_NWAY };
#define FD_NLM 16               /* lanes a clip that play by themselves */
typedef struct { uint32_t inst; uint8_t param, mode, z0, z1; } fd_lmode;
/* A kit's lanes. A lane is one pad's row of a clip. Under the LANES sequencer a lane may keep its own length, rate
 * and direction, and then runs on its own playhead beside the clip's: 0 in a field means "the clip's". */
#define FD_NPAD 32              /* a kit's pads: two banks of sixteen (docs/M0-AUDIT.md 50). The first is notes 36 to 51, the second 52 to 67 */
#define FD_NLANE FD_NPAD        /* a lane a pad */
#define FD_LANE_MAX 64
typedef struct { uint8_t len, speed, dir; } fd_lane;    /* len 1..FD_LANE_MAX; speed and dir are one more than the value */
enum { SQ_STEP, SQ_LANES, SQ_TUMBLE, SQ_AUDIO, SQ_N };     /* SQ_AUDIO: an audio track's, which is the host itself driving LOOP; not a device */
/* TUMBLE: a clip's notes dropped into a turning polygon, each sounding when it strikes a wall. Its shape is the
 * sequencer's own four values (a track's seqp); which notes are in it is the clip's (tn, tp). */
enum { TB_SIDES, TB_SPIN, TB_GRAV, TB_BOUNCE, TB_GRID, TB_NP };      /* TB_GRID: OFF, or the note value each strike waits for (tumble.c) */
#define FD_NBALL 12
#define FD_EVCAP 96             /* the most notes a track's sequencer may start in one block: the rest are dropped and counted */
/* A clip's live functions: a chain that changes its notes as they are played, in order, each by an amount. The notes
 * stay as they were written; switch a function off or take it out and they play as written again. */
#define FD_NFN 6
enum { LF_NONE, LF_QUANT, LF_STRUM, LF_HUMAN, LF_SWING, LF_TRANS, LF_VEL, LF_LEN, LF_N };
typedef struct { uint8_t kind, off; int16_t amt; } fd_fn;      /* off: it is switched off */
typedef struct { const char *name, *label; int16_t min, max, def; } fd_fninfo;
extern const fd_fninfo FD_LF[LF_N];

typedef struct {
    uint8_t used, speed, feel, dir;
    uint16_t pages;             /* how many pages the clip has */
    uint16_t la;                /* the loop's first page */
    uint16_t len;               /* the loop's length in steps: its last page may be short */
    uint8_t lo;                 /* the loop's first step within its first page, 0..15: it starts at step la * 16 + lo (m_clip_start; beta 19, 531) */
    uint16_t nn, nl;
    fd_note n[FD_NN];
    fd_trig t[FD_NS];
    fd_lock l[FD_NL];
    uint8_t nlm;                /* its lanes that play by themselves */
    fd_lmode lm[FD_NLM];
    fd_lane lane[FD_NLANE];
    char name[12];              /* what its maker called it; empty: it goes by its number */
    uint8_t nf;                 /* live functions in its chain */
    fd_fn fn[FD_NFN];
    /* what TUMBLE plays of this clip: the notes in the polygon, and a seed for how they are thrown in. It lies
     * beside the steps, so swapping a track's sequencer loses neither */
    uint8_t tn, tp[FD_NBALL];
    uint16_t tseed;
    /* what an audio track plays of this clip: one of the track's sixteen sounds (au: one more than its place, 0 none)
     * and the stretch of it between two points, each 0..1 of the sound. The clip's loop length is how long that
     * stretch lasts. ae may lie past the sound's end, up to FD_AE_MAX: silence, so a sound that lasts no whole
     * number of steps is played at its own speed (565) */
    uint8_t au;
    float as, ae;
    uint8_t lpon;               /* an audio clip has LOOP's values of its own, lp (574); 0: it plays by the track's, as every clip did before */
    float lp[LP_NP];
    /* how it launches (docs/mockups/session/NOTES.md 2): mode CM_*; lat when, CL_* (CL_PROJ: as the project's
     * launch); fol what follows it, CF_*, once it has gone round `after` times (1..64) since it was launched */
    uint8_t mode, lat, fol, after;
    uint8_t src;                /* an own clip: the session clip it was made from, which LINK IT TO ITS CLIP AGAIN goes back to */
} fd_clip;
#define FD_AE_MAX 64.0f
enum { CM_TRIGGER, CM_GATE, CM_TOGGLE, CM_N };
enum { CL_PROJ, CL_ONCE, CL_BEAT, CL_BAR, CL_N };       /* (the project's own: LAT_*, CL_* less one) */
enum { LAT_ONCE, LAT_BEAT, LAT_BAR, LAT_N };
enum { CF_NONE, CF_STOP, CF_AGAIN, CF_NEXT, CF_PREV, CF_FIRST, CF_LAST, CF_ANY, CF_OTHER, CF_N };

/* A kit's pad as the rack routes it (docs/M0-AUDIT.md 16): its choke group (0: none; a pad that sounds silences the
 * others of its group), where its sound enters the track's effects (0: before them all; 1: after the first; a place
 * past the last effect is the dry way out), and what it sends to the two returns by itself. */
/* (PS_FX: how much of the pad goes into the effects where it enters them; the rest goes past them all. The last four
 * are how the pad's layers share a hit, below) */
enum { PS_CHOKE, PS_ENTRY, PS_S1, PS_S2, PS_FX, PS_MODE, PS_MORPH, PS_FADE, PS_NOREP, PS_PITCH, PS_NP };
/* Layers (docs/M0-AUDIT.md 82). A kit's pad holds one device, in the pad's own place (slot[pad]). It may hold up to
 * FD_NLAY: the others are kept in places past the pads' (slot[FD_NPAD] on), a pool of FD_NXL that the kit's pads
 * share. A pad's list (fd_track.lay[pad]) names the places of its second layer on, in order, with no gaps; 0: no more.
 * Every layer is a device of its own, a sampler or a drum synth, with its own id, values, locks and mappings. The
 * routing stays the pad's: one choke group, one way into the effects, one pair of sends, one mute and one solo.
 * How a hit is shared out is the pad's routing's (PS_MODE, one of PM_*):
 *   PM_STACK   every layer sounds
 *   PM_VEL     a layer sounds when the hit's strength lies in its range (LA_LO..LA_HI). PS_FADE: how far past an end
 *              it still sounds, falling away, so that two ranges that meet cross over instead of switching
 *   PM_CYCLE   one layer a hit, in their order, round and round
 *   PM_RANDOM  one layer a hit, drawn by chance, each as likely as its LA_CHANCE. PS_NOREP: never the same twice running
 *   PM_MORPH   the layers lie evenly along PS_MORPH in their order, and the two it stands between sound, each as loud
 *              as it is near
 *   PM_SEQ     every layer sounds, each so long after the hit as its LA_AFTER says (docs/M0-AUDIT.md 84): one, then
 *              the next. A layer that waits begins at the block its time falls in
 * Whatever the mode, a layer that is muted or holds nothing is passed over. A layer soloed is heard alone: while any of
 * the pad's is, those sound on every hit, whole, and the mode waits. A layer's own values (fd_slot.lay): its level, its range of strengths, its chance, muted, soloed. */
#define FD_NLAY 8               /* layers a pad, at the most */
#define FD_NXL 32               /* places for layers past each pad's first, a kit */
#define FD_NSLOT (FD_NPAD + FD_NXL)
enum { PM_STACK, PM_VEL, PM_CYCLE, PM_RANDOM, PM_MORPH, PM_SEQ, PM_N };
enum { LA_LEVEL, LA_LO, LA_HI, LA_CHANCE, LA_MUTE, LA_SOLO, LA_AFTER, LA_NP };
#define FD_LAY_AFTER_S 5.0f     /* SEQUENCE: how long after the hit a layer sounds with LA_AFTER at 1, in seconds */
#define FD_LAY_UNITY 0.8f       /* a layer's level as a new one has it: as loud as it is made (the track fader's curve, CV_GAIN) */
extern const char *const FD_PM_NAME[PM_N];
/* id: the device a kit pad holds (a sampler, a drum synth, an instrument from outside); sid: the pad's own routing, a
 * device of its own kind. of: a layer's place only: one more than the pad whose layer it is; 0: nobody's (m_lay_fix
 * keeps it). eng, x: an instrument from outside's (SRC_EXT): its engine's number (EN_N and up) and its values by id */
typedef struct { char path[160]; float p[SM_NP]; uint8_t src; float d[DR_NP]; uint32_t id; float strip[PS_NP]; uint32_t sid; float lay[LA_NP]; uint8_t of;
                 uint8_t eng; float x[FD_NSYNV]; } fd_slot;

/* the arrangement: a track's clips laid along a timeline counted in sixteenths, sixteen to a bar
 * (docs/mockups/arranger/NOTES.md 3). An item is one of the track's clips, from a sixteenth, for a number of them; the
 * clip loops inside it, counted from the item's start, and `off` sixteenths into it there (a left edge moved keeps
 * what is heard). A track's items never overlap. */
#define FD_NARR 64
#define FD_ATTIC 4096
#define FD_ARR_END (9999 * 16)  /* the timeline's last sixteenth */
typedef struct { uint32_t at; uint16_t len, off; uint8_t clip; } fd_arr;
/* A track's lanes on the timeline (docs/mockups/33-seq-record-buttons.png): its mixer's moves, written while the
 * session is recorded into the arrangement, and played when the arrangement plays. A point is a value of one of the
 * mixer's (MX_LEVEL, MX_PAN, MX_S1, MX_S2, or MX_LMUTE) at a sixteenth of the timeline, sixteen to a bar. A value
 * moves in a line from point to point, and stays at the first before it and at the last after it; the mute jumps */
#define FD_NAPT 2048            /* a timeline's points, all its lanes together (512 before: docs/ARRANGER-STRIPS-SPEC.md 5, audit 516) */
#define FD_NAL 16               /* a timeline's lanes */
#define FD_ALH_MIN 18           /* a lane's height on the timeline, in dots */
#define FD_ALH_MAX 432
#define FD_ARH_MIN 14           /* a row's own height (docs/ARRANGER-FEEDBACK-SPEC.md 4, docs/M0-AUDIT.md 550): the least a page draws a small one; FD_ALH_MAX the most */
/* A lane (audit 516): any of the mixer's values (inst 0: the timeline's own mixer, whatever its id; param by the track's numbers, MX_LEVEL,
 * MX_PAN, MX_S1, MX_S2, MX_LMUTE; a strip's MX_LEVEL, a return's MX_PAN and MX_LMUTE), or any lockable value of one of its devices, named by
 * the device's instance id and the value's id, as a lock names it. A lane whose device is gone stays, and plays nothing: it wakes if the
 * device comes back. shown: under the item row; h: its height */
typedef struct { uint32_t inst; uint8_t param, show, jump, z; uint16_t h; } fd_alane;     /* jump: its value moves in steps (not K_CONT): held from point to point (m_lane_fix) */
typedef struct { uint16_t pos; uint8_t lane, z; float v; } fd_apt;     /* a point: lane, its place in the timeline's lanes */
/* A timeline: its items, its lanes' points and how they show. A track has one (its fields, and `tl`), and so has each
 * strip (P.stl: return A, return B, the master; docs/ARRANGER-STRIPS-SPEC.md 2, docs/M0-AUDIT.md 515) */
#define FD_TL_FIELDS \
    uint8_t na;                 /* items in its arrangement */ \
    fd_arr arr[FD_NARR]; \
    uint16_t napt;              /* the points of its lanes on the timeline */ \
    uint8_t nal, alfold;        /* its lanes, packed from the front, and whether they are folded away */ \
    uint16_t ah;                /* its row's height in dots, or 0: small, as the page works it out (550) */ \
    fd_alane al[FD_NAL]; \
    fd_apt apt[FD_NAPT];
typedef struct { FD_TL_FIELDS } fd_tline;

/* Mappings (docs/M0-AUDIT.md 80): a value of one of a track's devices follows a source. Three layers of them.
 *   ML_RND  a random source of the device's own, one of FD_NRND, given a new number by each note: the value lands at
 *           what its knob says plus a times that number (0..1; with MF_BI, -1..1)
 *   ML_EXP  what the hand does (XS_*): how hard the note was struck, the pitch wheel (-1..1), the mod wheel, pressure.
 *           The value is what its knob says plus a times that
 *   ML_MOD  one of the track's modulators (src: its slot; docs/DEVICES-PLAN.md 1.2): the value is what its knob says
 *           plus a times the modulator's number now (-1..1), read each block. Up to four on one value; they add
 *   ML_MAC  one of a kit's macros (0..1). This one takes the value over: it is a at the macro's nothing and b at its
 *           full turn, the device's own value is written from it, and the value is not set by hand while it is held.
 *           Where a lane of the arrangement stands, it moves the value by as much from there (seq.c, mac_on: 811)
 * A device is named by its instance id, as a lock names it, so a mapping follows its device about and is never
 * pointed at another; one whose device is gone does nothing and is dropped when the room is wanted. A value follows
 * one source a layer. Only a continuous value can be mapped; and of a note's own, how hard it is struck and how late
 * it falls (MP_VEL, MP_TIME, the random layer's alone). */
#define FD_NMAP 128             /* mappings a track holds */
#define FD_NRND 4               /* a device's random sources */
#define FD_NMAC 16              /* a kit's macros, at the most; it has an even number of them, two or more */
enum { ML_RND, ML_EXP, ML_MAC, ML_MOD, ML_N };
enum { XS_VEL, XS_BEND, XS_WHEEL, XS_PRESS, XS_N };
enum { MP_VEL = 240, MP_TIME = 241 };
enum { MF_OFF = 1, MF_BI = 2 };                        /* it is switched off; its random source reaches both ways */
#define FD_MAP_PLACE 0x80000000u /* in a kit's own text read by itself, a mapping's device by place: this, 256 times what it is (0 a pad's device or the instrument, 1 its routing, 2 an effect, 3 a pad's further layer; in a rack, docs/DEVICES-PLAN.md 1.3, 4 a MIDI effect, 5 a modulator, 6 the mix), and where */
#define FD_MAP_WHAT(i) ((int)((i) >> 8) & 7)
#define FD_LATE_MS 40.0f        /* a note thrown all the way late */
typedef struct { uint32_t inst; uint8_t param, layer, src, flags; float a, b; } fd_map;
extern const char *const FD_XS_NAME[XS_N];
/* A track's mappings, macros and modulators (docs/DEVICES-PLAN.md 1.2, 1.3), as one piece a strip has too (part 37;
 * docs/M0-AUDIT.md 245): a track has them as its own fields and as `mm`, the same memory */
#define FD_MM_FIELDS \
    uint8_t nmap, nmac;                         /* its mappings, and its macros: how many it shows */ \
    fd_map map[FD_NMAP]; \
    float mac[FD_NMAC];                         /* where each macro stands */ \
    char macname[FD_NMAC][13];                  /* what each is called, empty: MACRO n (twelve capitals: docs/DEVICES-PLAN.md 1.3, review B6) */ \
    uint8_t mod[FD_NMOD], modoff;               /* its modulators, packed from the front: each one's kind (MO_*); modoff a bit a slot switched off */ \
    float modp[FD_NMOD][FD_INSP];               /* their values */ \
    uint32_t id_mod[FD_NMOD];                   /* their ids */
typedef struct { FD_MM_FIELDS } fd_mm;

typedef struct {
    uint8_t type, layout, mute, solo, pad_sel, clip_sel;
    uint8_t dev_sel;            /* its chosen device: 0 the sequencer, 1 the sound, 2..5 the effect in that place, 6 MIX, then its MIDI effects and its modulators; last FD_DEV_MACROS, the macros */
#define FD_DEV_MACROS (7 + FD_NMFX + FD_NMOD)
    uint8_t engine, preset;     /* a synth track's engine (EN_*) and the preset last loaded into it */
    uint8_t ins[FD_NINS];       /* its insert effects (IN_*) */
    uint8_t off;                /* devices switched off: OFF_SEQ, OFF_SOUND, and OFF_INS << the effect's place */
    uint8_t seq;                /* its sequencer (SQ_*): LANES lets a kit's lanes go their own way */
    float seqp[TB_NP];          /* that sequencer's own values, when it has any (TUMBLE's shape) */
    float insp[FD_NINS][FD_INSP];
    int8_t oct;
    uint8_t ssrc, sroot, sscale;        /* its pads' scale: where from (SS_*), and the track's own root and scale, used with SS_TRACK */
    uint8_t bend, brange;       /* PAD BEND: the pads' left column bends; BEND RANGE: how many semitones the whole track bends either way, 1 to 12 or 24 (a JUNE's is its own BEND: m_bend_range). docs/M0-AUDIT.md 793 */
    uint8_t col;                /* its colour: 0 its number's, else 1 + one of the eight (m_track_colour; docs/M0-AUDIT.md 548) */
    char name[12];
    char dname[12];             /* what its instrument holds is called, where that has a name of its own (docs/M0-AUDIT.md 64): the kit
                                   a Drum Rack was loaded or saved as, a synth's preset of a person's own. Empty: none */
    float level, pan;           /* 0..1 */
    float send[2];              /* 0..1, to return A and return B */
    /* Routes (docs/M0-AUDIT.md 17, 136). Where the track's sound goes: the master unless nomst, and into the sound
     * input of each track whose bit is set in outs (bit n: track n), before that track's effects; somewhere always, so
     * nomst is set only with a bit in outs. Where its notes also go: the instrument of each track whose bit is set in
     * evs. Each is checked when set: no loops. */
    uint8_t outs, nomst, evs;
    /* Routes to and from outside the engine (docs/M0-AUDIT.md 31), as Live's MIDI From and MIDI To. mo: its notes
     * also go out as MIDI, on that channel (1..16); 0: they do not. mto: to which device: "" every output there is,
     * FD_MIDI_MOVE the Move's own USB socket, else a device of the page's computer by the name it gives. mi: which
     * channel from outside it hears: 0 every one, 1..16 that one; mfrom: from which device, "" all of them. It hears
     * them as its monitor says (mon): IN always, AUTO while it is the chosen track, OFF never. Apart from that the
     * project's control channel (ctlch) plays the chosen track. ain: the sound coming in from outside is let into
     * it, before its effects: 0 not, 1 both sides, 2 the left as both, 3 the right */
    uint8_t mo, mi, ain;
    char mfrom[FD_MIDI_DEV], mto[FD_MIDI_DEV];
    /* Where its own input comes from and when that is heard, as Live's Audio From and Monitor (docs/M0-AUDIT.md 126).
     * afrom: 0 the sound from outside, both sides; 1 its left as both; 2 its right; AF_MIX the engine's own mix
     * (recorded, never heard through the track); AF_TRACK + n track n's sound as it leaves its fader, which goes on
     * where it went as well. mon: MON_OFF not heard, MON_IN always, MON_AUTO while this track records. What it
     * records (RS_TRACK) is that input whether heard or not, with whatever other tracks send into it (outs),
     * which is always heard. ain is kept as it was for what reads it: the outside sound heard always. */
    uint8_t afrom, mon;
    /* A kit's pads silenced and heard alone (docs/M0-AUDIT.md 77), a bit a pad. A muted pad's notes play nothing;
     * with any pad soloed, only the soloed ones play. The notes stay written, and a pad's lights and lane are as
     * they were: this is the mixer's, as a track's own mute and solo are */
    uint32_t pmute, psolo;
    /* its mappings, macros and modulators (FD_MM_FIELDS) */
    union { fd_mm mm; struct { FD_MM_FIELDS }; };
    float synth[FD_NSYNV];
    float cut[FD_NCUT];         /* an ELASTICAT's slices moved by hand (docs/M0-AUDIT.md 116): where the line after slice i + 1 lies, 0..1 along the loop; 0: where the count puts it */
    fd_slot slot[FD_NSLOT];     /* a kit's pads, and past them its pads' further layers; a sampler's one sound; an audio track's sixteen sounds */
    uint8_t lay[FD_NPAD][FD_NLAY - 1];  /* each pad's layers past its first, by place, in order; 0: no more */
    uint8_t lay_sel;            /* which of the chosen pad's layers is shown and edited: 0 its first */
    fd_trig deftrig;            /* what a new step gets */
    uint16_t deflen;
    fd_shape defshape;          /* .. and the shape a new note gets when it is put in by hand (SHAPE_DEF, 809) */
    fd_clip clip[FD_NCA];
    /* its timeline (FD_TL_FIELDS): as `tl`, the same memory, the piece a strip has too (P.stl) */
    union { fd_tline tl; struct { FD_TL_FIELDS }; };
    /* its devices' instance ids: the sequencer, the sound (a kit's is its rack; each pad's device has its own, in
     * its slot), each effect, the mix. 0: not given yet (m_ids_fix), or no device there */
    uint32_t id_seq, id_src, id_mix, id_ins[FD_NINS];
    /* its MIDI effects (docs/DEVICES-PLAN.md 1.1), in the order a note passes them, packed from the front as the
     * effects are: each one's kind (MZ_*), its values, its id; moff a bit a place switched off */
    uint8_t mfx[FD_NMFX], moff;
    float mfxp[FD_NMFX][FD_INSP];
    uint32_t id_mfx[FD_NMFX];
    int16_t mblob[FD_NMFX][FD_MBLOB];   /* each one's data beside its values (docs/DEVICES-PLAN.md 1.1.2): the arp's patterns, a chord of its own */
    int16_t iblob[FD_NINS][FD_MBLOB];   /* each effect's data beside its values, where its kind keeps some: EQ 8's bands (docs/DEVICES-PLAN.md 10.7) */
    int16_t sblob[FD_MBLOB];    /* its instrument's data beside its values, where its kind keeps some (1.1.2): STRUM's edited shapes */
    /* (its modulators are with its mappings above, in `mm`) */
    /* ZONES's zones and their groups (above): nzone in use, packed from the front; zsel the chosen one (the last that
     * sounded, or the one the hand chose) */
    uint8_t nzone, zsel;
    float zone[FD_NZONE][ZF_N];
    float zgrp[FD_NZGRP][ZG_N];
    /* QUARTET's ARP / SEQ sequences (docs/DEVICES-PLAN.md 9.12), recorded only: qlen steps each; qfresh a bit a
     * sequence that REC has been entered on and nothing yet put in: the first step put in begins it again */
    uint16_t qlen[FD_QSEQ], qfresh;
    fd_qstep qs[FD_QSEQ][FD_QSTEP];
} fd_track;

typedef struct fd_project {
    char name[24];
    float bpm, master;
    uint8_t root, scale, metro, speech;
    uint8_t arm;                /* tracks armed as well, a bit a track (docs/mockups/arm/NOTES.md): the chosen track is always armed besides */
    uint8_t agrid, azoom;       /* the arrange view's GRID (0 BAR, 1 HALF BAR, 2 BEAT, 3 1/8, 4 1/16) and zoom (0 to 3, 1 the first): the project's (the owner, audit 183) */
    uint8_t launch;             /* when a clip, a scene, a track's stop and STOP ALL take effect: LAT_* (docs/mockups/session/NOTES.md 1) */
    uint8_t ctlch;              /* the control channel, 1..16: MIDI from outside on it plays the chosen track, whatever the tracks' MIDI From says */
    uint8_t col;                /* its colour, 0 to 15 (FD_PROJ_RGB), for a host that shows projects in colours (docs/M0-AUDIT.md 99) */
    uint8_t trk;                /* the chosen track: the one every client and the Move's own controls show (docs/M0-AUDIT.md 49) */
    float fx[FX_NP];            /* the returns and the master, 0..1 or a choice's number */
    uint32_t loop_a, loop_n;    /* the arrangement's loop: its first sixteenth and how many; 0: no loop */
    char scene[FD_NC][12];      /* the scenes' names; empty: a scene goes by its number */
    uint32_t next_id;           /* the next instance id: given once in a project, never again */
    uint8_t ret[2];             /* what return A and return B hold: 0 the delay, 1 the reverb, 2 the chorus. Never the same twice */
    uint32_t id_fx[4];          /* return A's device, return B's, a place no longer used, the master's */
    /* A return may hold any kind of effect a track's chain can (IN_*, or one from outside) in place of its own three.
     * ret_ins: which, a return each; 0: none, and ret says which of the three it holds. Its values are its own row here,
     * as an effect's in a chain are the track's (insp), and not among fx. While a return holds one, its ret is only a
     * number kept different from the other return's: it holds none of the three */
    uint8_t ret_ins[2];
    float retp[2][FD_INSP];
    /* The two returns and the master as strips (docs/mockups/move-screen 34; docs/M0-AUDIT.md 227): strip s 0 return A,
     * 1 return B, 2 the master; each up to FD_NINS effects, packed from the front. A return's first place is what it held
     * before (ret, ret_ins, retp, id_fx above, so a file or a page from before reads it as it did), and its other three
     * are xk[s][1..3]; the master's four are xk[2][0..3]. xoff: a place switched off, a bit s * 4 + place. A return's
     * level (the tracks' law, 0.8 unity) and pan, and whether it is muted; rnone: a return whose first place is empty */
    uint8_t xk[3][FD_NINS];
    float xp[3][FD_NINS][FD_INSP];
    int16_t xblob[3][FD_NINS][FD_MBLOB];  /* each strip place's data beside its values, a return's first place too: EQ 8's bands, SCOPE's (docs/M0-AUDIT.md 232) */
    uint32_t xid[3][FD_NINS];
    uint16_t xoff;
    float rlv[2], rpn[2];
    uint8_t rmute, rnone;
    /* the strips' clips (docs/mockups/move-screen 34 E; docs/M0-AUDIT.md 230): sixteen each, of locks only, and the one
     * each has chosen. A lock on a strip's MIX names the strip by SX_MIX_INST; its params 0 the level, 1 a return's pan or
     * the master's DRIVE, 2 the master's GLUE, 3 a return's mute */
    fd_clip sclip[3][FD_NCA];   /* (16 to 79: its timeline-only clips, as a track's: 515) */
    uint8_t ssel[3];
    fd_tline stl[3];            /* the strips' timelines, as a track's (docs/ARRANGER-STRIPS-SPEC.md 2, 515) */
    uint8_t rlanes;             /* knob moves recorded go into the timeline's lanes (1) or into the playing clip as locks (0): the project's, the Move's knobs
                                   follow it too (docs/ARRANGER-STRIPS-SPEC.md 7, audit 518) */
    uint16_t afol;              /* which follow their arrangement, a bit a track, FD_NT + s a strip (docs/ARRANGER-STRIPS-SPEC.md 6, 517): the rest play their session. A
                                   launch or a scene takes its tracks off (cmd.c), ARR_BACK puts every one back */
    fd_mm sxm[3];               /* the strips' own mappings, macros and modulators, as a track's (part 37; docs/M0-AUDIT.md 248) */
    uint8_t tsec;               /* TIME: the Move's readings of places in the song in minutes and seconds (1) or in bars and beats (0): the project's, read by the Move alone
                                   (docs/mockups/arranger-move/NOTES.md, decided 6; audit 610) */
    uint16_t nattic;            /* devices of kinds this version does not know, kept as they were read so that */
    char attic[FD_ATTIC];       /* saving does not lose them: each a byte of track, two of length, then its text */
    fd_track t[FD_NT];
} fd_project;

extern fd_project P;
/* The eight track colours (docs/ARRANGER-FEEDBACK-SPEC.md 2, docs/M0-AUDIT.md 548), track n's default the n-th: each as the Move's palette has it,
 * bright and dim, and as red, green and blue, for a light given an exact colour. Whoever colours a track asks m_track_*, never these by its number */
#define FD_NTCOL 8
extern const uint8_t FD_TRACK_COL[FD_NTCOL], FD_TRACK_DIM[FD_NTCOL];
extern const uint8_t FD_TRACK_RGB[FD_NTCOL][3];
extern const char *const FD_TRACK_COLNAME[FD_NTCOL];
int m_track_colour_of(const fd_track *k, int t);        /* .. of a track of any project's, the t-th of it */
int m_track_colour(int t);                              /* track t's colour, 0 to FD_NTCOL - 1: its own, or its number's */
uint8_t m_track_col(int t);
uint8_t m_track_dim(int t);
const uint8_t *m_track_rgb(int t);

void m_project_init(fd_project *p);
void m_project_blank(fd_project *p);                   /* the same, every track empty: what a person's new project is */
void m_demo(void);                                      /* the demo project, into an empty one (demo.c) */
void m_track_init(fd_track *t, int idx, int type);
void m_clip_init(fd_clip *c);
void m_au_fresh(fd_clip *c);                            /* an audio clip given its first sound: LOOP's values its own, as a new player's (574) */
const float *m_au_vals(const fd_track *k, int c);       /* LOOP's values as clip c plays by them: its own, else the track's */
/* the starter presets. An engine's are counted and named; loading one sets the track's engine and all its values */
int m_preset_n(int engine);
const char *m_preset_name(int engine, int i);
void m_engine_set(fd_track *t, int engine, int preset);
int m_bends(const fd_track *k);                         /* its sound bends: a sampler's and every instrument's of the engine's own but a BAD RECEPTION's; not a kit's, an audio track's or an outside device's (793) */
int m_pad_bend(const fd_track *k);                      /* PAD BEND is on and the layout has the column */
int m_bend_range(const fd_track *k);                    /* BEND RANGE in semitones, a JUNE's its own BEND */
int m_own_layout(const fd_track *k);                    /* the pads are laid out as the instrument's own (STRUM, TANKS): the left column has a job */
int m_layout(const fd_track *k);                        /* the layout its pads really have (LY_*): not a kit's */
void m_engine_layout(fd_track *t, int was);            /* STRUM brings its own pad layout, and another instrument after it leaves it */
void m_zone_default(float *z, int lo, int hi, int root);       /* ZONES: a new zone's numbers */
void m_zones_clear(fd_track *t);                       /* .. and a track with none */
float m_zone_clamp(int f, float v);                    /* a zone's number ZF_f kept in its range */
int m_drum_preset_n(void);
const char *m_drum_preset_name(int i);
void m_drum_preset(fd_slot *s, int i);                  /* makes the pad a drum synth with that sound */
void m_strip_new(float *strip);                         /* a pad's routing as a new pad has it */
void m_pad_clear(fd_slot *s);                           /* the pad holds nothing: a sampler with no sound, a new one's values, no routing, no ids */
int m_pad_heard(const fd_track *t, int pad);            /* 1: that kit pad's notes are to sound: it is not muted, and no other pad is soloed over it */
int m_pad_empty(const fd_slot *s);                      /* 1: a kit's pad that holds nothing: a sampler with no sound named */
int m_pad_listed(const fd_track *t, int pad);           /* 1: that pad is among the track's devices: any of the first bank, and one of the second that holds something */
void m_pad_sample(fd_slot *s);                          /* makes the pad a drum sampler, with a sampler's first values, if it was not one */
int m_pad_ext(fd_slot *s, int engine);                  /* makes the pad that instrument from outside, at its first values, if it was not it already; 0: it may not be a pad's sound */
/* a pad's layers (above). A place is a number into fd_track.slot: under FD_NPAD a pad's own, which is its first layer */
int m_lay_n(const fd_track *t, int pad);                /* how many that pad has: one at the least */
int m_lay_slot(const fd_track *t, int pad, int i);      /* the place of its layer i (0: the pad's own); -1: it has no such layer */
int m_slot_pad(const fd_track *t, int slot);            /* the pad a place belongs to; -1: a layer's place that is nobody's */
int m_slot_lay(const fd_track *t, int slot);            /* which of its pad's layers a place is, 0 the first; -1: nobody's */
int m_cur_slot(const fd_track *t);                      /* the place shown and edited: on a kit the chosen pad's chosen layer, else 0 */
int m_lay_add(fd_track *t, int pad);                    /* one more layer on that pad, last, holding nothing: its place. -1: it has FD_NLAY; -2: the kit has no place left */
void m_lay_del(fd_track *t, int pad, int i);            /* its layer i (1 or more) is no layer: its place is nobody's, and holds nothing. Its sound is the caller's to let go */
void m_lay_fix(fd_track *t);                            /* the lists made sound (no gaps, no place twice, none out of range) and every place's `of` set from them */
int m_lay_there(const fd_track *t, int pad, int i);     /* 1: that layer is there to be drawn for: not muted, and not left out by another one's solo */
void m_slot_swap(fd_slot *a, fd_slot *b);               /* two places change what they hold: device, values, sound's name, the layer's own values. Routing and owner stay */
/* A track becomes another kind (TY_*). Its clips, effects, mix and sounds are kept; its sequencer and its sound
 * begin afresh, as new devices. 0: it was that kind already */
int m_track_type(fd_track *t, int idx, int type);
void m_insert_set(fd_track *t, int slot, int kind);     /* an insert's kind, with that kind's first values */
int m_insert_n(const fd_track *t);                      /* how many effects the chain holds */
int m_insert_add(fd_track *t, int at, int kind);        /* a new effect at that place; the later ones move up. -1: full */
void m_insert_del(fd_track *t, int at);
void m_insert_move(fd_track *t, int from, int to);
void m_insert_pack(fd_track *t);                        /* no gaps: after loading an older project */
/* the same for its MIDI effects (docs/DEVICES-PLAN.md 1.1): a kind (MZ_*) with its first values; -1: full or no such kind */
void m_mfx_set(fd_track *t, int slot, int kind);
int m_mfx_n(const fd_track *t);
int m_mfx_add(fd_track *t, int at, int kind);
void m_mfx_del(fd_track *t, int at);
void m_mfx_move(fd_track *t, int from, int to);
void m_mfx_pack(fd_track *t);
/* and its modulators (docs/DEVICES-PLAN.md 1.2). Their mappings name a slot: a slot removed or moved moves them with
 * it, and one that would then be moved by a modulator below its own is let go */
extern const char *const FD_MOD_NAME[MO_N];
/* the same on a track's or a strip's piece (fd_mm; part 37, docs/M0-AUDIT.md 248) */
void mm_mod_set(fd_mm *t, int slot, int kind);
int mm_mod_n(const fd_mm *t);
int mm_mod_add(fd_mm *t, int at, int kind);
void mm_mod_del(fd_mm *t, int at);
void mm_mod_move(fd_mm *t, int from, int to);
void mm_mod_pack(fd_mm *t);
int mm_map_find(const fd_mm *t, uint32_t inst, int param, int layer);
int mm_map_find_mod(const fd_mm *t, uint32_t inst, int param, int src);
void mm_map_del(fd_mm *t, int i);
void m_mod_set(fd_track *t, int slot, int kind);
int m_mod_n(const fd_track *t);
int m_mod_add(fd_track *t, int at, int kind);
void m_mod_del(fd_track *t, int at);
void m_mod_move(fd_track *t, int from, int to);
void m_mod_pack(fd_track *t);
void m_fx_init(fd_project *p);
/* What a return holds, said as one number. 0..2: the delay, the reverb, the chorus. FD_RET_INS and up: that much more
 * than a chain's kind of effect (IN_*, or one from outside). m_return_can: 0, that return may not hold that, and why
 * is in words; 2: it holds it already; 1: it may. m_return_set puts it in, fresh: its first values, all of it wet (the
 * sound itself is in the mix already), and a new device (its id is 0 until m_ids_fix) */
#define FD_RET_INS 16
int m_return_can(const fd_project *p, int bus, int kind, const char **why);
void m_return_set(fd_project *p, int bus, int kind);
int m_return_holds(const fd_project *p, int kind);      /* 1: one of the returns holds that one of the three */
/* a strip's places (docs/M0-AUDIT.md 227): how many hold an effect; the kind in place i (IN_*, a return's own three as
 * IN_DELAY, IN_REVERB, IN_CHORUS); the DV_* that answers for it; its device; switched off. Adding, taking out and moving
 * keep them packed; 0: not done */
int m_sx_n(const fd_project *p, int s);
int m_sx_kind(const fd_project *p, int s, int i);
int m_sx_dv(const fd_project *p, int s, int i);
const fd_dev *m_sx_dev(const fd_project *p, int s, int i);
int m_sx_off(const fd_project *p, int s, int i);
int m_sx_add(fd_project *p, int s, int kind);
int m_sx_del(fd_project *p, int s, int i);
int m_sx_move(fd_project *p, int s, int from, int to);
int m_sx_copy(fd_project *p, int from, int to);          /* return `to` made a copy of return `from` whole (276) */
void m_sx_as_track(fd_project *p, int s, fd_track *out);    /* strip s's effects, macros and modulators as a track's (an effects rack, 281) */
int m_sx_from_track(fd_project *p, int s, const fd_track *rk);  /* .. and a track's effects, macros and modulators put on strip s */
uint32_t m_sx_id(fd_project *p, int s, int i);           /* the id of strip s's effect at place i */
int m_dw_param(int kind);                                /* DELAY's, REVERB's, CHORUS's DRY/WET value, else -1 (233) */
float m_dw_of_mix(int kind, float m);                   /* an old MIX on a track as DRY/WET, its balance kept */
void m_dw_convert(fd_project *p);
extern int g_dw_gone;                                   /* locks and maps the last bringing over took away (233) */                       /* a project from before DRY/WET brought over, once (233) */
int x_wet_full(int kind);
int16_t *m_sx_blob(fd_project *p, int s, int i);         /* a strip place's data beside its values (232) */
float *m_sx_vals(fd_project *p, int s, int i);           /* .. and its values */
void m_sx_chainify(fd_project *p, int s);               /* a return's own delay, reverb or chorus made the chain's kind, its values kept (sounds the same) */
int m_return_dv(const fd_project *p, int bus);          /* the DV_* that answers for what that return holds */
const fd_dev *m_return_dev(const fd_project *p, int bus);       /* its name, values and pages */
/* a track's (0..7) or a strip's (FD_NT + s) timeline and clips (515): a strip's clips 0..15 are its session's, 16..79 its timeline's own */
fd_tline *m_tl(fd_project *p, int t);
fd_clip *m_tclips(fd_project *p, int t);                /* its FD_NCA clips */
int m_arr_at(const fd_tline *t, int pos);               /* the item that covers a sixteenth, or -1 */
const fd_param *m_lane_param(fd_project *p, int t, uint32_t inst, int param);     /* a device's value a lane of track (or strip) t can be of: one a step could lock (answer 9); 0 none, or no such device now */
void m_lane_fix(fd_project *p);                         /* every lane's jump set from its value, as the devices are now (a project read, a lane made) */
int m_al_find(const fd_tline *t, uint32_t inst, int param);    /* its lane of that value, or -1 */
int m_al_add(fd_tline *t, uint32_t inst, int param);    /* .. made if it has none, last, empty and not shown: its number; -1: it has FD_NAL */
void m_al_del(fd_tline *t, int lane);                   /* a lane taken out with its points; the later ones move down one */
int m_apt_set(fd_tline *t, int pos, int lane, float v); /* a point of lane `lane` (its number); 0: no room, or no such lane */
void m_apt_clear(fd_tline *t, int lane, int from, int to);      /* its points from `from` up to (not at) `to`; lane -1: of every lane */
float m_apt_value(const fd_tline *t, int lane, float pos, int jump, int *has);     /* what lane holds at pos: in a line from point to point, or (jump) held from each */
int m_apt_all(const fd_tline *t, float pos, float *v);  /* what its mixer's lanes (inst 0) hold at pos: a bit a value (MX_*), and each in v, MX_LMUTE + 1 of them */
int m_arr_put(fd_tline *t, int at, int len, int clip);  /* lays an item down (sixteenths), trimming what it covers. -1: full */
int m_arr_lay(fd_tline *t, int at, int len, int clip, int off);     /* .. and `off` sixteenths into its clip */
int m_own_slot(const fd_tline *t, const fd_clip *cl);   /* a slot for a clip of its own: an empty one, else one no item plays; -1 none */
int m_own_refs(const fd_tline *t, int c);               /* how many items play clip c */
int m_own_copy(fd_tline *t, fd_clip *cl, int from);     /* a clip of its own, a copy of clip `from`: its slot, or -1 */
void m_own_drop(const fd_tline *t, fd_clip *cl);        /* own clips no item plays are let go (a project read or written) */
void m_arr_del(fd_tline *t, int idx);
void m_arr_clear(fd_tline *t, int at, int len);         /* nothing lies on those sixteenths: an item over them is cut round them, keeping what is heard */
int m_step_notes(const fd_clip *c, int step, int idx[FD_CHORD]);
int m_step_locks(const fd_clip *c, int step);
int m_step_any(const fd_clip *c, int step);             /* notes, locks or a function on it */
void m_step_clear(fd_clip *c, int step);
int m_inst_pad(const fd_track *k, uint32_t inst);   /* the pad of a kit that device is the own of (what it holds, its routing, a layer of it), or -1 */
int m_note_add(fd_clip *c, int step, int pitch, int vel, int len, int micro);      /* its place, -1: no room. A new one is plain (809) .. */
int m_note_new(const fd_track *k, fd_clip *c, int step, int pitch, int vel, int len, int micro);     /* .. and with track k's shape for new notes, when a hand puts it in */
int m_lanes_own(const fd_track *k);                     /* a kit under LANES: each pad's step has its own ratchet, chance and condition */
int m_pad_note(const fd_clip *c, int s, int pad);       /* pad's note on step s, or -1 */
const fd_trig *m_trig_eff(const fd_track *k, const fd_clip *c, int s, fd_trig *tmp);      /* a step's values as shown and edited: the chosen pad's under LANES */
void m_trig_to_notes(fd_clip *c);                       /* STEP to LANES: every pad on a step takes the step's values */
void m_notes_to_trig(fd_clip *c);                       /* LANES to STEP: each step takes the values of the lowest pad with a note there */   /* -1: full */
void m_note_del(fd_clip *c, int idx);

/* ---- a note's shape (core/shape.c, docs/M0-AUDIT.md 809) ----
 * v: the eight values as they are read, by NB_*: START and END in semitones, IN, OUT and both pressures in per cent, CURVE
 * -100 (slow first) to 100 (fast first), TO NEXT 0 or 1. The same units as the commands' v */
extern const float M_SHAPE_LO[NB_N], M_SHAPE_HI[NB_N], M_SHAPE_PLAIN[NB_N];       /* what each can be, and a plain note's */
int m_shaped(const fd_note *n);                         /* 0: a plain note */
void m_shape(const fd_note *n, float v[NB_N]);
void m_shape_set(fd_note *n, int d, float v);           /* value d (NB_*) brought in and set; -1 all back to plain. NB_END switches TO NEXT off */
fd_shape m_shape_of(const fd_note *n);                  /* the note's shape by itself .. */
void m_shape_give(fd_note *n, const fd_shape *s);       /* .. and given to a note */
int m_sh_any(const fd_shape *s);                        /* the same three of a shape by itself: a track's defshape */
void m_sh_read(const fd_shape *s, float v[NB_N]);
void m_sh_set(fd_shape *s, int d, float v);
#define FD_SHBYTES 9            /* a shape in NOTE_GROUP a 4, after the note's nine bytes: START low byte first, IN (128 more: TO NEXT), OUT, END low byte first, CURVE, both pressures */
void m_sh_bytes(const fd_shape *s, uint8_t b[FD_SHBYTES]);
void m_sh_from(fd_shape *s, const uint8_t b[FD_SHBYTES]);           /* .. each value brought in */
int m_sh_heard(const fd_shape *s);                      /* 0: it draws no line and presses nothing (plain, or only its IN, OUT or CURVE set) */
/* the line, x the place in the note, 0 to 1. end: the way to its end in semitones: its END (v[NB_END]), or with TO NEXT the
 * pitch it goes to less its own (m_pairs). come: another note glided here, so START and IN are not used */
float m_shape_bend(const fd_note *n, float x, float end, int come);
float m_shape_press(const fd_note *n, float x);         /* 0 to 1 */
float m_sh_bend(const fd_shape *s, float x, float end, int come);
float m_sh_press(const fd_shape *s, float x);
float m_sh_curve(float u, float c);                     /* c -1 to 1 */
/* the pairs of a step: which of its notes goes to which pitch of the next chord, the lowest first; TO NEXT or not. Result:
 * how many (0: no next chord). *to: the step it is on, -1 none; *gap: how many steps on */
typedef struct { uint8_t from, to; } fd_pair;
int m_pairs(const fd_clip *c, int step, fd_pair out[FD_CHORD], int *to, int *gap);
int m_next_chord(const fd_clip *c, int step, int *gap); /* that step alone */
int m_step_chord(const fd_clip *c, int step, int idx[FD_CHORD]);     /* a step's notes from the lowest, as places in c->n: how many */
void m_sh_pairs(const uint8_t *a, int n, const uint8_t *b, int m, uint8_t *to);      /* .. of two chords' pitches, each from the lowest */
/* what a note's shape does on a track: SHH_NONE nothing (a kit, an audio track), SHH_PRESS its pressure alone (BAD RECEPTION, an
 * instrument from outside that does not take a shaped note: device.h, FD_DEV_SHAPE), SHH_BOTH. m_shape_why: why it does not bend, in words, or 0 */
enum { SHH_NONE, SHH_PRESS, SHH_BOTH };
int m_shape_has(const fd_track *k);
const char *m_shape_why(const fd_track *k);
/* why TO NEXT strikes the next chord on that track in place of carrying on, or NX_CARRY. The player asks the same function. Shown
 * under STRIKES: FD_NX_WORD; said after "Strikes the next chord: ": FD_NX_SAY */
enum { NX_CARRY, NX_MIDI_FX, NX_OTHER_TRACK, NX_MIDI_OUT, NX_STRUCK, NX_ONE_BEND, NX_TOO_FAR, NX_N };
extern const char *const FD_NX_WORD[NX_N], *const FD_NX_SAY[NX_N];
int m_next_why(const fd_track *k);
static inline int m_mfx_shows(int kind) { return kind == MZ_MONITOR || kind == MZ_HSCOPE; }      /* a MIDI effect that only shows what passes: no reason to strike */
#define FD_NX_FAR 48            /* the semitones a voice can be bent from the pitch it was struck at */
int m_way_why(const fd_track *k, int from, int to);     /* the same for a way between two pitches: the track's reason first, else NX_TOO_FAR where it is longer than that, or NX_CARRY. The player asks this one too, from
                                                         * where the voice was struck: one that has glided on for several chords may be too far although its written way is not */
int m_note_why(const fd_track *k, const fd_clip *c, int i);         /* .. for note i of a clip (its place in c->n), from its written pitch to the one m_pairs gives it. Whether its TO NEXT is on is not asked */
/* what hears a note's pressure on that track: nothing can (PH_NONE), the instrument by itself, a mapping, or nothing yet */
enum { PH_NONE, PH_OWN, PH_MAPPED, PH_NOT_MAPPED };
int m_press_heard(const fd_track *k);
const fd_map *m_press_map(const fd_track *k);           /* the first mapping by which pressure moves something the track still has. 0: none */
int m_press_param(const fd_track *k);                   /* the value of its instrument a first pressure would be mapped to as it stands now, by its id: the first of CUTOFF, BRIGHTNESS,
                                                         * TONE, the FM amount, LEVEL with room for a fifth more; -1: none has. (What it was mapped to: NOTE_SHAPE's result, or the mapping) */
#define FD_SEQCH 64             /* the sequencer's places in the notes' row (device.h, FD_NEACH), after the MIDI effects' sixteen each: a shaped note sounds on one of these .. */
#define FD_NSEQCH 16            /* .. sixteen a track */
int m_press_any(const fd_track *k);                     /* a note of it, or its shape for new notes, has a pressure */
/* What sounds now, for a picture (core/glide.c): the shaped notes of track t, up to sixteen, how many. clip, step, pitch: the note as it is
 * written (clip -1: a TUMBLE's strike). now: the pitch the track says it plays; to: the pitch it glides to, 255 none, and tstep, the step
 * that is on (-1). x: how far along, 0 to 1, over its length, or up to its landing. bend: semitones from `now`; press: 0 to 1. come: it glided here.
 * place: 0 to 15, the same for as long as the voice sounds */
typedef struct { int8_t clip; int16_t step, tstep; uint8_t pitch, now, to, come, place; float x, bend, press; } fd_shnow;
int q_shapes(int t, fd_shnow out[FD_NSEQCH]);

const fd_lock *m_lock_get(const fd_clip *c, int step, uint32_t inst, int param);
int m_lmode_get(const fd_clip *c, uint32_t inst, int param);          /* LANE_* */
int m_lmode_set(fd_clip *c, uint32_t inst, int param, int mode);      /* 0: sixteen lanes already play by themselves */
/* the lanes that play by themselves, where the playhead is: `frac` of the way (0..1) from `step` to the one after.
 * A lock a lane, FD_NLM at most, into out; rel[i] 1: that lane holds nothing here (a STEP lane off its steps), and
 * the value is the device's own again. Returns how many */
int m_lanes_at(const fd_clip *c, int step, float frac, fd_lock *out, uint8_t *rel);
/* the locks that count on a step, FD_NL at most, into out: the TRIG lanes' locks on it, and with `lanes` what each
 * lane that plays by itself holds as the step begins. Returns how many */
int m_locks_at(const fd_clip *c, int step, fd_lock *out, int lanes);
int m_lock_set(fd_clip *c, int step, uint32_t inst, int param, float v);
void m_lock_del(fd_clip *c, int step, uint32_t inst, int param);
void m_ids_fix(fd_project *p);                          /* every device without an instance id is given one */
/* mappings (docs/M0-AUDIT.md 80) */
int m_map_find(const fd_track *t, uint32_t inst, int param, int layer);     /* its place among the track's, or -1 */
int m_map_find_mod(const fd_track *t, uint32_t inst, int param, int src);
int m_map_stays(const fd_track *t, uint32_t inst);   /* 1: a mapping on that device survives a kit or a chain loaded (the mix, a MIDI effect, a modulator) */   /* the same for a modulator's (ML_MOD), which is one a slot */
const char *m_map_why(fd_project *p, int t, uint32_t inst, int param, int layer, int src);     /* 0: that value may follow that source; or why not, in words */
int m_own_steps(const fd_project *p, int t, uint32_t inst, int param);      /* a value no lane that plays by itself and no macro may hold: BRACKISH's ON HIT (751), BAD RECEPTION's */
extern const char *const M_OWN_STEPS;                   /* .. and the words that say so */
extern const char *const M_MAP_MAC_REACH;               /* m_map_why's "A macro reaches ...": the same pointer, so a caller tells it apart without its words (496) */
int m_map_put(fd_project *p, int t, uint32_t inst, int param, int layer, int src);       /* its place, made if it was not there; -1: no room */
void m_map_del(fd_track *t, int i);
void m_map_prune(fd_project *p, int t);                 /* the ones whose device or macro is gone are let go */
const fd_map *m_map_held(const fd_track *t, uint32_t inst, int param);      /* the macro's mapping that holds that value, or 0 */
void m_mac_apply(fd_project *p, int t, int macro);      /* every value that macro holds (-1: any macro) is written from where it stands */
const char *m_mac_name(const fd_track *t, int i, char buf[12]);
const char *mm_mac_name(const fd_mm *t, int i, char buf[12]);
const fd_map *mm_map_held(const fd_mm *t, uint32_t inst, int param);
fd_mm *m_mm(fd_project *p, int t);                     /* a track's (0..7) or a strip's (FD_NT + s) mappings, macros and modulators (248) */
void m_map_copy(fd_project *p, int t, uint32_t from, uint32_t to);          /* a device copied: the copy follows what the first follows */
uint32_t m_src_inst(const fd_track *t, int pad);        /* the device a note sounds: a kit's pad, else the track's sound */
static inline int m_clip_start(const fd_clip *c) { return c->la * 16 + c->lo; }     /* the loop's first step (531) */
int m_clip_end(const fd_clip *c);                       /* the loop's last page */
int m_clip_tail(const fd_clip *c);                      /* how many steps that page has, 1 to 16: kept as the loop is moved */
int m_fn_add(fd_clip *c, int kind);                     /* at the end of the chain, with its usual amount. -1: full */
void m_fn_del(fd_clip *c, int i);
void m_fn_move(fd_clip *c, int from, int to);
void m_fn_set(fd_clip *c, int i, int amt);
int m_lane_own(const fd_track *t, const fd_clip *c, int lane);      /* the lane runs on its own playhead */
int m_lane_len(const fd_clip *c, int lane);
int m_lane_speed(const fd_clip *c, int lane);
int m_lane_dir(const fd_clip *c, int lane);
void m_lane_euclid(fd_clip *c, int lane, int hits, int vel, int notelen);   /* the lane's steps, spread evenly */
int m_clip_lastlen(const fd_clip *c);                   /* steps in that page */
void m_clip_fit(fd_clip *c);
int m_clip_empty(const fd_clip *c);
/* Ports, for routes. A track has four: notes in, notes out, sound in, sound out. The project has the master and the
 * two returns. A route goes from an output to an input of the same kind; m_route_why says in words why one may not
 * be made, or gives 0 when it may. */
enum { PT_EV_IN, PT_EV_OUT, PT_AU_IN, PT_AU_OUT, PT_MASTER = 4 * FD_NT, PT_SEND_A, PT_SEND_B,
       PT_MIDI_OUT, PT_MIDI_IN, PT_AUDIO_IN };          /* the three ends outside the engine: notes out, notes in, sound in */
#define FD_PORT(t, k) ((t) * 4 + (k))
const char *m_route_why(const fd_project *p, int from, int to);
void m_route_fix(fd_track *k, int self);               /* its routes made whole: none to itself, and its sound somewhere (docs/M0-AUDIT.md 136) */
int m_route_first(uint8_t mask);                        /* the first track in a mask of routes, plus one; 0 for none */
/* the step tools: 0 euclid (amt hits), 1 rotate by amt steps, 2 shift by amt (what passes the end is lost), 3 reverse,
 * 4 invert, 5 density (amt percent of what is there; over 100 fills). pitch: the notes it works on, -1 all of them,
 * and then the steps' trigs and locks go with them. 0: that tool needs a pitch */
enum { TL_EUCLID, TL_ROTATE, TL_SHIFT, TL_REVERSE, TL_INVERT, TL_DENSITY, TL_N };
int m_tool(const fd_track *k, fd_clip *c, int tool, int pitch, int amt, int vel, int notelen);
int m_tool_span(const fd_track *k, fd_clip *c, int tool, int pitch, int amt, int vel, int notelen, int a0, int n0);     /* .. over n0 steps from a0 alone */
int m_page_has(const fd_clip *c, int page);
void m_clip_double(fd_clip *c);
int m_dead(const fd_clip *c, int step);                 /* a triplet page's fourth steps */
void m_trig_default(fd_trig *t);
int m_scale_pitch(int degree);                          /* a scale degree from the project's root, 0 = the root in octave 0 */
int m_in_scale(int pitch);
/* .. and as a track's pads have it, by its source: the project's, none (every semitone is a degree) or its own */
int m_t_root(const fd_track *t);
int m_t_scale(const fd_track *t);                       /* the scale it uses; -1: none */
int m_t_scale_pitch(const fd_track *t, int degree);
int m_t_in_scale(const fd_track *t, int pitch);
int m_scale_iv(int scale, int8_t *out);                 /* a scale's notes as semitones from its root, low to high (eight at most): how many */
int m_scale_near(int scale, int pc);                    /* that scale's nearest note to pc, up or down (a tie goes down; 12: its root an octave up) */
int m_scale_deg(int scale, int pc);                     /* that scale's nearest note at or under pc (0..11 from its root), as semitones from its root */
void m_note_name(int pitch, char out[8]);

/* undo: a journal of clips as they were before an edit, each with a name for its message; and of a track's chain
 * of devices (its sequencer's kind, its instrument, its effects, their ids) as it was before one was added, taken
 * out, swapped or moved */
void u_push(const char *what, int t, int c);
void u_push_rec(int t, int c, int pass);              /* a Record pass's clip as it was: the pass's clips are one step of undo (docs/mockups/arm/NOTES.md) */
void u_push_chain(const char *what, int t);
void u_join_kit_values(void);                           /* a kit's STEP/LANES swap: its values join the chain's step just kept (audit 183) */
void u_push_chain_clip(const char *what, int t, int c); /* .. and clip c with it, one step */
void u_push_tempo(const char *what);                    /* the tempo kept, as one step of undo */
void q_slaunch(int s, int c, int when);                  /* a strip's clip launched (c >= 0) or stopped (-1), at LAT_* (230) */
void x_slocks(int s, const fd_clip *c, int step);       /* a strip's step: its locks hold from here (230) */
void x_slock_clear(int s);
void x_slanes(int s, const fd_lock *k, const uint8_t *rel, int n);     /* a strip's lanes that play by themselves, every stretch (271) */
void x_stlanes(int s, const fd_lock *k, int n);         /* .. and its timeline's lanes of its effects' values, under them (516, 811) */
float x_master_now(void);                               /* the master's level as it plays: a lock over P.master (230) */
void u_push_strips(const char *what, int s);                  /* the strips' effects, a step of undo (234) */
void u_strips_hold(void);                              /* .. as they are now, kept by if the command goes through */
void u_strips_keep(const char *what, int s);
void u_push_sclip(const char *what, int s, int ci);
void u_push_strip_whole(const char *what, int s);       /* a strip whole, as it was: a step of undo (276) */
void u_undo_drop(void);                                 /* the newest step put back and forgotten (276) */     /* a strip's clip, as it was: a step of undo (230) */
void u_push_mix(const char *what, int t, int id);      /* one value of track t's mixer (MX_LEVEL ..), as one step of undo */
void u_push_pads(const char *what, int t);            /* track t's pads as they are laid out, their bend and its range too, as one step of undo (793) */
void u_push_colour(const char *what, int t);          /* track t's colour kept, as one step of undo (548) */
void u_push_launch(const char *what);                   /* the project's LAUNCH AT kept, as one step of undo */
void u_push_row(const char *what, int rs);              /* a scene's row as cmd.c keeps it (rs), as one step of undo */
void u_group_begin(const char *name);                   /* the steps pushed until u_group_end are one step of undo, named name (docs/M0-AUDIT.md 498) */
void u_group_end(void);
void u_mark_sel(int t, int sel, int sela);              /* the newest group changed track t's chosen clip from sel to sela: undo gives back sel, redo sela (498) */
extern int u_sc_sel[FD_NT], u_sc_sela[FD_NT];
int u_sel_before(int redo, int t);                      /* track t's chosen clip before the group the last undo took, or as the undo found the group the last redo took (501) */
void u_sel_redo(int t, int sel, int sela);              /* the group just undone: its redo gives track t's chosen clip sela again, where it is still sel (501) */
/* (u_sc_sel[t] -1: the last undo or redo said nothing of track t's chosen clip) */                 /* .. said by the last undo or redo, u_sc_t -1 when none */
#define U_GROUP_MAX (FD_NT + 3)                         /* .. of at most this many steps: a row each (ARR_GROUP) */
#define FD_NUNDO 32                                     /* the journal's steps */
void u_mark_move(int t, int from, int to, int sel, int sela);       /* the newest step (and those joined to it): clip from of track or strip t moved to slot to (380); sel, sela the chosen clip before the move and as it left it (454) */
extern int u_mv_sel, u_mv_sela;
void u_mark_rec(int sel0);                              /* the newest step is REC_CLIP's own; sel0 the chosen clip before it (395) */
int clip_held_from(int t, int c);                       /* the clip held by CLIP_HOLD is that one (599) */
int q_touch_full(void);                                 /* 1, once: a value held for the lanes was not written: the row's points are all used (599) */
void u_own_keep(int t, int c);                          /* before a clip is put in slot c (FD_NC on) of t's timeline's own: what it held goes with the step (595) */
int u_newest_clip(int t, int c);
void u_own_seal(int done);                              /* after each command */
extern uint64_t u_own_moved[FD_NT + 3], u_own_put[FD_NT + 3];
extern int u_rc_t, u_rc_c, u_rc_sel;                    /* the last undo or redo took back REC_CLIP's own step: its track, slot, the chosen clip before; u_rc_t -1 none */
void m_clip_crop(const fd_track *k, const fd_clip *s, fd_clip *d);     /* s cropped to its loop, into d: CLIP_OP 4 and 5 (532) */
void m_clip_bound(fd_clip *c);                          /* its loop within its 256 steps, its pages reaching the loop's end (395) */
int u_redo_depth(void);                                 /* the steps that can be redone now */
int u_depth(void);                                      /* the steps that can be undone now */
int u_reaches(int redo, int t, int c);                  /* would the next undo (redo 1: redo) change clip c of track t, or the whole track? (BETA-18-REVIEW-6 Q6, 385) */
extern int u_mv_t, u_mv_from, u_mv_to;                  /* the last undo or redo was of such a move: its track or strip, -1 none (380) */                                 /* the newest step joined to the one before it: one step for undo and redo */
void u_push_arr_rec(int t, int pass);                   /* track t's timeline before a Record pass made an item its own: a step of the pass (615) */
void u_push_arr(const char *what, int t);               /* track t's timeline, its items and its lanes' points, as one step of undo */
/* .. and of a kit's pad as it was (docs/M0-AUDIT.md 85): what it held is kept by cmd.c under a number, ps, and the
 * journal asks cmd.c to put it back (u_pad_swap) or to let it go when the step is given up (u_pad_drop) */
void u_push_pad(const char *what, int t, int ps);
int u_group_on(void);                                  /* a group of steps is open */
int u_pad_oldest(void);                                 /* the oldest step that is a pad is given up: its number, or -1 */
void u_redo_gone(void);                                 /* what waits to be redone is let go (805) */
int u_newest_is(const char *what, int t);                /* 1: the newest step of undo is of track t and named what, with nothing to redo (docs/M0-AUDIT.md 133) */
int u_last_place(int t);                                /* the newest step, when it is a place's sound of track t: its number, else -1 */
int u_place_newest(int t, int slot);                    /* 1: the newest step of undo is what place slot of track t held (docs/M0-AUDIT.md 132) */
void u_push_arr_on(const char *what, int t);            /* as u_push_arr, one step with a place's sound put just before (565) */
int u_join_type(int t, const char *what);              /* .. and the track made another kind just before, as AUDIO_LAY d 1 asks (724): 1 if it did */
int u_join_clip(int c, const char *what);               /* .. and clip c, given that sound, joins it, named what if not 0: 1 if it did */
void u_pad_swap(int ps);
void u_pad_drop(int ps);
/* .. and of two pads that changed places (docs/M0-AUDIT.md 87): undone and done again by changing them again */
void u_push_swap(const char *what, int t, int a, int b);
void u_pads_swap(int t, int a, int b);
/* .. and of a track as it was before it became another kind (docs/M0-AUDIT.md 89): cmd.c keeps the one track, with the
 * sounds the change replaced, and changes it with the live one (u_type_swap) or lets it go (u_type_drop) */
void u_track_devices_gone(int t);
void u_push_type(const char *what, int t, int ts);      /* ts: which of the tracks kept aside it is */
void u_chain_sounds(int ts);                            /* the newest step, a chain's, is undone and redone with the places kept aside as ts (cmd.c chain_keep, 808) */
void u_type_swap(int ts);
void u_type_drop(int ts);
void u_type_oldest_gone(void);                          /* the earliest such step still in the journal does nothing from now on: its track is let go */
void u_rename(const char *what, int t, int c);          /* the newest step, if it is of that clip, is called that from now on */
void u_join_map(int t, int c, const fd_map *m);         /* .. and a mapping just made goes and comes back with it (809) */
void u_push_map(const char *what, int t, const fd_map *m);      /* a mapping just made on track t is a step of its own */
void u_clear(void);                                     /* the journal is emptied */
extern int u_was_chain, u_was_track;                    /* what the last u_undo or u_redo put back */
const char *u_undo(void);                               /* the name of what was undone, or 0 */
extern unsigned u_turns;                                /* how many undos and redos there were, whoever asked for them: the Move, a page, the FM-1 (809) */
extern const char *u_was_what;                          /* the name the last undone or redone step was kept under */
extern char u_was_on[24];                               /* .. and, of a change to the timeline, the clip or clips it was of ("SUB 1", "3 CLIPS"); where it was, -1 where that says nothing; */
extern int u_was_at, u_was_by, u_was_rows;              /* how far this undo or redo moved the rows of u_was_rows from there on (802) */
void u_note(const char *on, int at, int by, unsigned rows);      /* the newest step's */
extern int u_was_loop[6], u_was_looped;                 /* the loop's start and length and the playhead, as that step left them and as they are to be (803) */
void u_note_loop(int a0, int n0, int p0, int goes);     /* .. the newest step's: as they were before it; as they are now it takes itself */
int fd_held_item(int i, int *row, int *off, int *len, int *clip, const char **nm);      /* what ARR_GROUP 3 holds, one by one: its row, how far from the first, its length, its clip, its clip's name; 0: no more (804) */
int fd_held_span(void);                                 /* .. how long all of it is, in whole bars, in sixteenths */
const char *u_redo(void);

/* ------------------------------------------------------------------ devices */
/* The registry: every kind of device there is (devices.c). A type id is given once and never reused: it is what a
 * project file says a device is. */
enum { CAT_SEQ, CAT_INSTRUMENT, CAT_PAD, CAT_FX, CAT_RETURN, CAT_MIX, CAT_STRIP, CAT_MIDI, CAT_MOD, CAT_N };
enum { DT_STEP = 1, DT_LANES = 2, DT_TUMBLE = 3, DT_SUB = 16, DT_FM = 17, DT_PLUCK = 18, DT_SAMPLER = 19, DT_KIT = 20, DT_PADSMP = 21,
       DT_DRUM = 22, DT_PADSTRIP = 23, DT_LOOP = 24, DT_MULTI = 25, DT_TONE = 26, DT_ELASTI = 27, DT_ZONES = 28, DT_JUNE = 29, DT_QUARTET = 30, DT_WAVES = 31, DT_DRIVE = 32, DT_CRUSH = 33, DT_FILTER = 34, DT_COMP = 35, DT_EQ = 36, DT_TREM = 37, DT_CHORUS_INS = 38, DT_GATE = 39, DT_DELAY_INS = 40, DT_REVERB_INS = 41, DT_LOFI = 42, DT_STRUM = 43, DT_EVIL = 44, DT_BRACKISH = 45, DT_BADREC = 46, DT_UTIL = 52, DT_WIDTH = 53, DT_SCOPE = 54, DT_SPECTRUM = 55, DT_EQ8 = 56, DT_LGATE = 57, DT_STUTTER = 58, DT_RESON = 59, DT_PITCH = 60, DT_DELAY = 48,
       DT_REVERB = 49, DT_CHORUS = 50, DT_MASTER = 51, DT_MIX = 64,
       DT_ECF = 80,             /* 80..96: Elasticat's effects, in its machines' order */
       DT_MONITOR = 112, DT_TRANSPOSE = 113, DT_SCALE = 114, DT_CHANCE = 115, DT_MONO = 116, DT_HARMONIZE = 117,
       DT_ARP = 118, DT_REPEAT = 119, DT_CHORD = 120, DT_RANDOM = 121, DT_SELECT = 122, DT_CROOT = 123, DT_RAKE = 124, DT_GRIII = 125, DT_HSCOPE = 126,
       DT_LFO = 128, DT_MRANDOM = 129, DT_ENV = 130 };  /* modulators (docs/DEVICES-PLAN.md 3) */      /* MIDI effects (docs/DEVICES-PLAN.md 2) */
typedef struct {
    uint16_t type;              /* DT_* */
    uint8_t version;            /* of its parameters' meaning: a file says which it was written with */
    uint8_t category;           /* CAT_* */
    const fd_dev *dev;          /* its name, parameters and pages */
    uint8_t ev_in, ev_out, audio_in, audio_out;         /* ports: events and stereo pairs */
    uint8_t cost;               /* 0 none, 1 light, 2 medium, 3 heavy: from fd-bench --devices */
    uint8_t voices;             /* the most it sounds at once */
    uint8_t lock;               /* its lockable parameters can be locked on a step */
    int8_t kind;                /* what the track holds for it: an engine (EN_*), an effect (IN_*), a sequencer (SQ_*) */
    const char *panel;          /* the page's own picture of it; "": none drawn yet, so the page makes a plain one */
    const struct fd_seqops *seq;    /* a sequencer's: how the host runs it (below) */
    const struct fd_mfxops *mfx;    /* a MIDI effect's: how the zone runs it (below) */
    uint16_t blob;              /* a MIDI effect's or an instrument's numbers kept beside its values (FD_MBLOB at most); 0: none */
} fd_devtype;
/* The sequencer contract (docs/M0-AUDIT.md 5.5, 15). A sequencer is a device that turns a clip into notes. The host
 * (seq.c) owns the clock, the launching, the queue of notes and every note's end; a sequencer only says which notes
 * start, through q_emit, when the host asks it to. So whatever a sequencer does, it cannot leave a note sounding,
 * start more than FD_EVCAP notes in a block, or be heard while its track is muted or switched off.
 *   launch   the track's clip (Q.tr[t].clip) starts at that tick: begin again from the start
 *   advance  emit every note that starts before `until`; frames is how much sound that stretch is. It must come
 *            back after a bounded amount of work whatever the clip holds
 *   step     the step its playhead is on, for the page and the Move's lights; -1 when it has none */
typedef struct fd_seqops {
    void (*launch)(int t, int64_t at);
    void (*advance)(int t, int64_t until, int frames);
    int (*step)(int t);
} fd_seqops;
extern const fd_seqops Q_STEP, Q_LANES, Q_TUMBLE, Q_AUDIO;
/* The MIDI effect contract (docs/DEVICES-PLAN.md 1.1), the sequencer's turned round. A note comes into a device and
 * it puts out none, one or several through z_put, each going on to the next place of the zone and at last to the
 * instrument, the tracks the notes also play and the notes out as MIDI. The zone (core/midifx.c) keeps which notes
 * each note put out, and ends them when that note ends: a device that changes or adds pitches need not end them
 * itself. A note's end comes in too (vel 0), for a device that keeps count; one it puts out ends that pitch. tick:
 * when, in the clock's ticks; len 0: held, its end comes later. from: where it began (ZF_*). Nothing allocates; a
 * device's state is the zone's fixed room for it (FD_ZST bytes), zeroed by reset. */
enum { ZF_CLIP, ZF_PAD, ZF_MIDI, ZF_TRACK = 8, ZF_SLOT = 32 };      /* ZF_TRACK + n: track n's notes also play this one; ZF_SLOT + s: made by the effect in place s */
typedef struct { int64_t tick; int32_t len; int16_t step; int8_t clip; uint8_t pitch, vel, slide, from; } fd_znote;
typedef struct fd_zout fd_zout;
void z_put(fd_zout *o, const fd_znote *n);
#define FD_ZST 2048
typedef struct fd_mfxops {
    void (*note)(void *st, const float *v, const fd_znote *in, fd_zout *out);
    void (*tick)(void *st, const float *v, int64_t from, int64_t to, fd_zout *out);  /* each stretch of the clock, for what plays by itself; 0: none */
    void (*reset)(void *st);
    int (*view)(const void *st, uint8_t *out);          /* what it is doing, FD_ZVIEW bytes (z_view); 0: none */
} fd_mfxops;
/* the zone's way in: from seq.c, for every note of a track's instrument. own: the track's instrument plays it; fars:
 * the tracks its notes also play (a bit a track); out: it goes out as MIDI. A track whose zone is empty or all off
 * passes notes as it always did. */
int z_active(int t);
void z_on(int t, int pitch, int vel, int clip, int step, int slide, int from, int own, unsigned fars, int out);
void z_off(int t, int pitch, unsigned fars);           /* a clip's note ends: its key goes up, unless a hand or another track has it down yet (815) */
void z_off_hand(int t, int pitch, int from, unsigned fars);    /* .. a hand's (ZF_PAD, ZF_MIDI) */
int z_midi_down(int t, int pitch);                      /* whether MIDI in has that key down on t (815) */
void z_off_far(int t, int pitch, int from);             /* a note another track (from) sent here ends */
void z_slid(int t, int pitch, unsigned fars);  /* a note slid away from, ended after the slide began (its voice has bent on) */
void z_hush(int t);                                     /* its notes out of the zone end, everywhere they went, and its devices begin again */
void z_reset(void);                                     /* every track's */
/* what a MONITOR shows (docs/DEVICES-PLAN.md 2.6), for a page or the Move: FD_ZMON bytes. 0 4 bytes the milliseconds
 * now, 4 how many events (0..64), 8 notes a second, 12 the clock runs, 16 sixteen bytes of the pitches sounding at
 * this place, a bit each, 32 the events newest first, twelve bytes each: the clock's tick as int32 (from where Play
 * began), the length in ticks as int32 (-1 held), pitch, velocity (0: an end, shown only with SHOW ALL), where it
 * came from (ZF_*), the milliseconds it came at modulo 256 */
#define FD_ZMONEV 64
#define FD_ZMON (32 + 12 * FD_ZMONEV)
int z_monitor(int t, int slot, uint8_t *out);           /* 0: no MONITOR there */
void z_monitor_clear(int t, int slot);
void z_blob_init(int kind, int16_t *b);                 /* a new MIDI effect's numbers beside its values (FD_MBLOB) */
void z_tick(int64_t from, int64_t to, int n);           /* n: the frames of it */
/* MIDI effects from outside (docs/M0-AUDIT.md 806). z_plan: every one in the project given its state, one no longer there gives its back; 1: one waits for
 * its memory. z_cc: a controller from outside but for 1 and 11 (the hand's: mod.c), 1: a device of the track takes them. z_bake: track t's play on states of
 * their own meanwhile */
struct fd_miclass;
int z_plan(void);
int z_waiting(void);
int z_states(void);
int z_ctl_sent(int t);                                  /* its own bend or pressure is out there, not at rest */
int z_cc(int t, int num, int val);
void z_bake(int t, int on);
extern void (*z_drop_hook)(const struct fd_miclass *c, void *state);
#define FD_MPE 17                                       /* fd_track.mo: out as MPE, each note on a channel of its own (docs/M0-AUDIT.md 807) */
void q_mpe_new(int t);                                  /* what it goes to is told so again before its next note */
int q_ctl_out(int t, int st, int d1, int d2, int must); /* a bend, a pressure or a controller out as MIDI on the track's channel (seq.c). 0: no room for it now */
int q_ctl_at(int t, int ch, int st, int d1, int d2, int must);  /* .. on channel ch, 1 to 16; any other is none */
double q_beats(void);                                   /* the clock in quarter notes, as x_clock is told it */
void z_tick_one(int t, int64_t from, int64_t to, int n);       /* .. of one track alone (a bake after the MIDI effects) */
void q_route(int t, int *own, unsigned *fars, int *out);      /* where what a track's MIDI effects play by themselves goes (seq.c) */
int64_t q_grid0(void);                                  /* the tick the clock's lines count from: where Play began, or 0 stopped */                  /* each stretch of the clock: the MIDI effects that play by themselves (seq.c) */
/* what a MIDI effect that plays by itself is doing, for a page or the Move (FD_ZVIEW bytes): an arp's step, its keys
 * in the order they play; a SELECT's lane just taken. 0: nothing to show there */
#define FD_ZVIEW 52                                     /* (the last 4 are the zone's own: a device writes 0..47. 48: its last CHANCE roll, 1 hit 2 miss, 0 none; 49: how many rolls, modulo 256) */
int z_view(int t, int slot, uint8_t *out);
/* CHORALROOT's chord by name, "FMAJ7": the root's letter, the type as it sounds (kind 0 DIM .. 6 MIN4; -1 a single note:
 * the letter alone), the extension keys (keys >> 4). The page's crName is the same rule (web/js/devices.js chordName) */
void z_chord_name(int keys, int root, int kind, char *out, int cap);
/* HARMONOSCOPE's names (core/hscope.c, docs/HARMONOSCOPE.md): pitch classes (12 bits) and the bass, named in a key.
 * Strings hold HS_FLAT, HS_SHARP, HS_HALF (o-slash) and HS_DIM (degree sign) for signs the 5x7 face lacks (g_texta) */
enum { HS_FLAT = 1, HS_SHARP = 2, HS_HALF = 3, HS_DIM = 4 };
typedef struct {
    int ok, root, bass, tmpl, n, out;                   /* out: its root is outside the key */
    int pc[12];                                         /* its notes from the bass up, as pitch classes */
    char deg[12][6], note[12][6], solf[12][4];          /* each one's degree (R, b3), spelled name, syllable */
    char name[48], shortn[20], roman[20], words[72], rwords[96];   /* Dm7b5, the history's form, iio7, said aloud */
} hs_chord;
void hs_name(int mask, int bass, int keyroot, int keyscale, int fixed_do, hs_chord *c);
const fd_devtype *r_type_mfx(int kind);                 /* a MIDI effect's (MZ_*) */
const fd_devtype *r_type_mod(int kind);                 /* a modulator's (MO_*) */
extern const fd_mfxops Z_OPS[MZ_N];
const fd_dev *dev_mfx(int kind);
const fd_dev *dev_mod(int kind);
/* The modulators' numbers (core/modz.c, docs/DEVICES-PLAN.md 3), the audio thread's:
 *   mods_tick   each stretch, after the notes of it have begun: every modulator of every track moves on by n frames,
 *             in slot order (a later one may be moved by an earlier one)
 *   mods_key    a note of track t begins (vel) or ends (vel 0), as it leaves the track's MIDI effects
 *   mods_out    slot s of track t now, after its DEPTH and POLARITY: -1..1 (0 if none or switched off)
 *   md_mod    what the track's modulators add to a device's values now, each held in 0..1: the values given are
 *             changed in place. 0: nothing was mapped there (and nothing changed)
 *   mods_view   for a picture: FD_MOVIEW bytes: 0 the number now (0..255 for -1..1), 1 an envelope's stage, 2 an LFO's
 *             or RANDOM's place in its cycle (0..255), 3 an envelope's level (0..255) */
#define FD_MOVIEW 4
void mods_reset(void);
void mods_tick(int n);
void mods_key(int t, int vel, int held);                  /* (held: how many pitches the track sounds after it) */
float mods_out(int t, int s);
int md_mod(int t, uint32_t inst, float *v, int np);
void md_strip_roll(int s);                             /* a strip's on step: its random sources rolled (248) */
int mods_view(int t, int s, uint8_t *out);
void mods_slots(const fd_mm *k, const int *where);    /* slots moved: old s is now where[s] (-1 gone); each one's state follows */
void mods_hush(int t);                                    /* its notes all ended (the zone hushed): no key is held */
/* Baking (docs/M0-AUDIT.md 52): a track's sequencer run over clip c for that many bars with no sound and no clock,
 * and every note it would have started given back: when, counted in ticks from the clip's launch, and for how long.
 * The playing is left exactly as it was. The audio thread's, like everything of the sequencer's. */
typedef struct { int64_t tick; int32_t len; uint8_t pitch, vel; } fd_bk;
int q_bake(int t, int c, int bars, fd_bk *out, int cap);
int q_bake_fx(int t, int ci, int bars, fd_bk *out, int cap);      /* .. after the MIDI effects that are switched on */
void q_tumble_keep(int t, int put);                     /* tumble.c: track t's polygon put aside (0) and brought back (1) */
const fd_devtype *r_type_seq(int kind);                 /* a sequencer's (SQ_*) */
int r_type_n(void);
const fd_devtype *r_type_at(int i);
const fd_devtype *r_type(int type);                     /* 0: this version does not know it */
const fd_devtype *r_type_ins(int kind);                 /* an effect's (IN_*) */
/* An effect retired after the review of the effects (docs/mockups/fx/NOTES.md): CAT DELAY, CAT LOFI, CAT COMP, CAT
 * CHOR, TREMOLO. It is in no list a person adds from, and an old project opens it as what replaced it (core/store.c);
 * its code is kept, so that the two can be played against each other. 0: not retired */
int r_retired(int kind);
/* An effect's factory presets (ECHO's CAT DELAY): how many, each one's name, its values by id into out (cap of
 * them), and as a preset's text, for FC_PRESET_LOAD (core/store.c; 0: none, else from malloc) */
int dev_fx_preset_n(int kind);
const char *dev_fx_preset_name(int kind, int i);
int dev_fx_preset(int kind, int i, float *out, int cap);
char *st_fx_preset_text(int kind, int i, size_t *n);
const fd_devtype *r_type_engine(int engine);
/* Devices from outside (docs/M0-AUDIT.md 25). A library's device is registered once, before any sound, and is then a
 * kind like any other: listed, drawn, saved. Its number is given when it is registered and is good only for this run:
 * a project file calls it by its uid. r_register gives 0 and says why when the description will not do. */
struct fd_devdesc;
struct fd_fxclass;
#define FD_NEXT 24              /* the most kinds of device from outside */
int r_register(const struct fd_devdesc *d, char *why, int cap);
const fd_devtype *r_type_uid(const char *uid);          /* 0: no such device is loaded */
const char *r_uid(const fd_devtype *y);                 /* 0: it is one of the engine's own */
uint32_t r_ver(const fd_devtype *y);                    /* the version a project keeps beside it: one from outside says its own (device.h), else its type's */
int r_eachin(int engine);                               /* 1: that instrument from outside bends, and reads each note's own bend and pressure (FD_DEV_EACH: 807) */
int r_shapein(int engine);                              /* 1: .. at the sequencer's places too, so a note's shape is heard on it (FD_DEV_SHAPE: 809) */
int r_padable(int engine);                              /* 1: that instrument from outside may be a kit pad's sound (device.h, FD_DEV_PAD) */
const struct fd_fxclass *fx_class(int kind);            /* the engine's own kind of effect (core/fx.c), for the checks */
const struct fd_fxclass *r_fxclass(int kind);           /* the calls of an effect from outside, by its kind */
struct fd_inclass;
const struct fd_inclass *r_inclass(int engine);         /* the calls of an instrument from outside, by its engine's number; 0: none there */
int r_engines(void);
struct fd_miclass;
const struct fd_miclass *r_miclass(int kind);           /* the calls of a MIDI effect from outside, by its kind; 0: none there, or one of the engine's own */
int r_mfxs(void);
int r_is_engine(int e);                                /* 1: that number is an instrument a synth track can hold */
extern void (*d_drop_hook)(const struct fd_inclass *c, void *state);    /* 0, or: told of an instrument's state about to be let go */
/* every library in that folder loaded and its devices registered (load.c; hosts that can load one). Returns how many
 * devices; each line of what happened is handed to log, when there is one */
int fd_devices_load(const char *dir, void (*log)(const char *line));
/* An instance: one device in a project. This is a view of it, made on asking: where it sits and where its values
 * are kept. p is its values by parameter id, or 0 when they are not plain numbers (the sequencer's). */
/* (RL_LAY: a pad's layer past its first, a device as a pad's is; at: its place, FD_NPAD or more) */
enum { RL_SEQ, RL_SRC, RL_PAD, RL_INS, RL_MIX, RL_FX, RL_STRIP, RL_LAY, RL_MFX, RL_MOD, RL_SFX, RL_SMIX, RL_SMOD };     /* RL_SMIX, RL_SMOD: a strip's MIX (at the strip; its values are not one row: p is 0, dev_get/dev_set reach them) and its modulators (at 8 s + slot): listed as a strip's own, r_list(p, FD_NT + s) (248) */      /* RL_SFX: a strip's further place, at s * 4 + place (docs/M0-AUDIT.md 227) */      /* RL_MFX: a MIDI effect, at its place in the zone */
typedef struct { uint32_t id; const fd_devtype *ty; uint8_t role, at, on; float *p; int np; int16_t *blob; } fd_inst;      /* blob: its numbers beside its values, ty->blob of them; 0: none */
#define FD_NINST (16 + 2 * FD_NPAD + FD_NXL + FD_NINS + FD_NMFX + FD_NMOD)
/* the project's own devices at most (r_list with t -1): both returns' first places and the master, the strips' further
 * places (all three strips' four), and the strips' modulators. The file's writer lists them all (BETA-18-REVIEW A2, 285) */
#define FD_NPINST (3 + 3 * FD_NINS + 3 * FD_NMOD)
int r_list(fd_project *p, int t, fd_inst *out, int max);        /* a track's, in the order the sound passes them; t -1: the returns and the master */
/* a lock's device as it was when its clip was held (CLIP_HOLD): how 0 the project's own, as it is; 1 the MIX, by what value (sem); 2 a device of a
 * kind (ty), the nth of that kind along the chain; 3 none (its device had gone already). Placed on a track or strip when pasted (389) */
typedef struct { const fd_devtype *ty; int8_t how, nth, sem; } fd_lkind;
void r_lock_kind(fd_project *p, int from, uint32_t inst, int param, fd_lkind *k);
int r_lock_place(fd_project *p, int from, int to, const fd_lkind *k, uint32_t inst, int param, uint32_t *oi, int *op);      /* 0: it does not fit there */
int r_lock_carry(fd_project *p, int from, int to, uint32_t inst, int param, uint32_t *oi, int *op);    /* a lock carried to another track or strip: the same kind's nth, the MIX's same value; 0 dropped (261) */
int r_find(fd_project *p, int t, uint32_t id, fd_inst *out);    /* 1: found on that track (t -1: among the project's) */
int r_dv(const fd_inst *in);                                    /* the DV_* that answers for it */
char *r_catalog(size_t *n);                                     /* every type, as JSON text from malloc: what a client is sent once */

const fd_dev *dev_of(int track, int dv);
const fd_dev *dev_pads_keys(int track);                 /* the pads' values as a track with notes has them, whatever the track (793) */
const fd_dev *dev_engine(int engine);
const fd_dev *dev_insert(int kind);
const fd_dev *dev_drum(void);
const fd_dev *dev_tumble(void);
const fd_dev *dev_loop(void);
const fd_dev *dev_fx(int dv);
void dev_defaults(const fd_dev *d, float *out, int cap);
const fd_param *dev_param(const fd_dev *d, int id);
extern const fd_param M_BEND_LANE;                      /* the lane BEND's value, MX_BEND (796) */
float m_par_norm(const fd_param *q, float stored);   /* model.c: a value as 0..1 of its range (a macro's MIN and MAX), and back */
float m_par_stored(const fd_param *q, float n);
float dev_get(int track, int dv, int id);
void dev_set(int track, int dv, int id, float v);
/* a value as text: num is the number or word, unit what follows it small, spoken the whole of it in words */
void par_text(const fd_param *p, float v, char *num, char *unit, char *spoken);
float par_norm(const fd_param *p, float v);             /* 0..1, for a pictogram */
float par_real(const fd_param *p, float v);             /* what a K_CONT value means */
const char *fd_cond_name(int c, char buf[8]);

/* ------------------------------------------------------------------ the sound */
void d_init(void);
void d_fresh(void);                                     /* a new project's mix: the faders, limiter, DC blockers and shared noise begun again */
void d_note_on(int t, int pitch, int vel, const fd_clip *c, int step, int slide);   /* c: locks of that step, or 0 */
void d_note_off(int t, int pitch);
void d_all_off(int t);
void d_pad_hush(int t);                                 /* a kit's pads that are not to be heard hold no sound: what they were sounding is let go */
void d_trigless(int t, const fd_clip *c, int step);
/* the lanes of clip c that play by themselves, put where the playhead is (m_lanes_at): on the track's effects, its
 * mixer and what its instrument is sounding. c 0: the track plays no clip, and nothing is held. Every stretch */
void d_lanes(int t, const fd_clip *c, int step, float frac);
void d_lanes_tl(int t, const fd_lock *k, int n);       /* what the timeline's lanes of its devices hold now, under its clip's lanes (516): d_lanes takes them in */
/* What is played, not what is kept (docs/M0-AUDIT.md 112): the values the newest note of each of a track's devices was
 * given that are not where their knobs stand. d_now_note is told of a note (add: what its own sources add to each of np
 * values, or 0; merge: a step with locks and no note, which adds to what holds). d_now_view writes them as words: how
 * many, then for each the device's id, the value's id (and 256 where the number is to be added to where the knob
 * stands, not put in its place; 512 where it is added to whatever is played, a lock too; 1024 where it is worked out
 * afresh, and so holds whether the clock runs or not: the hand, a modulator, an instrument's own LFO, 7.2), and the number as a float's bits. FD_NOWV words at most. */
#define FD_NOWV 289
void d_now_note(int t, uint32_t inst, const fd_clip *c, int step, const float *add, int np, int merge);
int d_now_view(int t, uint32_t *out);
void d_render(float *l, float *r, int n);
enum { FD_NSTEM = FD_NT + 2 };                          /* a song's stems: what each track, then return A and B, puts into the master, before the master's DRIVE, GLUE, effects and level (docs/M0-AUDIT.md 580) */
void d_stems(float *buf, int frames);                   /* where they are written from the next d_render on: FD_NSTEM times the left's `frames` and the right's; 0: nowhere, which costs nothing */
float *d_stem(int k, int side);                         /* stem k's place for the block being made, or 0 (core/dsp.c, core/fx.c) */
void d_click(int accent);
float d_live(int t, int id);                            /* a sound parameter as the newest voice has it, 0..1 */
int d_filter_id(int t, int f);
float d_lfo_phase(int t, int k);                         /* the instrument's LFO k's phase now, 0..1; -1 none (9.6) */                          /* the instrument's first (0) or second (1) filter's cutoff id; -1 none (9.5) */
float d_live_at(int t, int dv, int id);                 /* any value of the track's devices as it is heard now (7.2), as it is kept */
uint64_t d_clock(void);                                 /* frames made since the engine began */
/* FEVER DREAM for the Move's screen (core/fever.c, docs/M0-AUDIT.md 165): W by H levels, 0 (dark) .. 16 (lit), rows
 * from the top, to be dithered four by four. key: which SCOPE (another begins the dream again); v: what x_scope_art
 * gave for kind SC_FEVER; p: that SCOPE's values. It moves by the clock since it was last asked */
const uint8_t *fever_levels(int key, int W, int H, const float *v, const float *p);
/* a track's newest note of any kind (a kit's hit too): how many it has had (it only counts up), its pitch, how hard, and
 * whether it is still held. For pictures that move with the notes (SCOPE's FEVER DREAM) */
uint32_t d_note_last(int t, int *pitch, int *vel, int *held);
uint64_t d_note_frame(int t);                           /* the frame a synth track's newest note began on (0: none yet) */
/* the basics' pictures (docs/DEVICES-PLAN.md 10), worked out where they are asked for, never in the sound's thread.
 * t, s: a track's effect slot, or t FD_NT + 0 or 1 for a return. 0: no SCOPE (or SPECTRUM) there */
#define FD_SCOPEW 256
#define FD_SCOPEV (4 + 4 * FD_SCOPEW)
#define FD_SPECW 256
#define FD_SPECV (6 + 4 * FD_SPECW)        /* (the fourth row: COMPARE's second trace, x_spectrum_view) */
const float *x_scope_view(int t, int s);
const float *x_scope_art(int t, int s, int w, int h);  /* SCOPE's five kinds for looks (10.11), at w by h (fx.c says what comes back) */
/* SCOPE's art drawn finer than the Move's screen (the FM-1's VIEW, docs/M0-AUDIT.md 186): while wv > 0, x_scope_art,
 * fever_levels, lhouse_levels and zoe_levels draw their W by H dots as the Move's wv by hv seen finer (the same
 * picture, more dots), and work out only columns c0 .. c1 - 1. Set it, draw, and set it back to all 0 */
typedef struct { float wv, hv; int c0, c1; } fd_artfine_t;
extern fd_artfine_t fd_artfine;
/* SCOPE's sixteen (10.11, 10.12; the last four are FEVER DREAM's own, docs/M0-AUDIT.md 165: how far the picture warps,
 * how fast one picture becomes the next, which of the visualizer's four ways of drawing, which of its six palettes) */
enum { SC_TIME, SC_SYNC, SC_GAIN, SC_CHAN, SC_TRIG, SC_LEVEL, SC_FREEZE, SC_KIND, SC_SPEED, SC_REACT, SC_FOLLOWS, SC_SHAPE, SC_MAD, SC_EVOLVE, SC_ART, SC_PAL,
       SC_ONESHOT,              /* 1 SHOT (docs/mockups/fx/NOTES.md): the next trigger draws one sweep, and the picture holds it until pressed again */
       SC_N };
/* what a kind calls a value whose meaning it changes (SPEED, REACT, SHAPE ..): its own label there, or 0 for the value's own */
const char *fd_sc_label(int kind, int id);
#define SC_KINDS 10             /* WAVE, XY, the five for looks, FEVER DREAM, LIGHTHOUSE, ZOETROPE */
#define SC_FEVER 7
/* LIGHTHOUSE (docs/M0-AUDIT.md 169): a film of the owner's (made with his Dreamloop), travelled through and lit. Its
 * SHAPE is its LIGHT (BEAM, RINGS, STORM), its ART its FILM (one of FD_SCFILM), and PALETTE has five more: FADE, in 1, 2, 4, 8 or 16 bars */
#define SC_LIGHT 8
#define SC_FILMS 1
extern const char *const FD_SCFILM[SC_FILMS];                   /* the films' names; FD_SCFILMFILE their files in the page's film folder, without the ending */
extern const char *const FD_SCFILMFILE[SC_FILMS];
/* ZOETROPE (docs/M0-AUDIT.md 170): the owner's short loops (made with his Dreamloop, in full colour), one playing at
 * a time; what FOLLOWS hears changes which, by chance. Its SHAPE is its LOOP (AUTO, NEXT, then each by name: zoe_tab.h,
 * written by tools/loops_bake.py), its ART its CUT (how one loop gives way to the next), its PALETTE its own fourteen
 * (the loops' OWN colours, then others put in their place, the last two morphing by themselves), SPEED one of five
 * rates and EVOLVE how often it changes by itself, in bars (fd_zoe_rate, fd_zoe_every); SYNC keeps a loop's bars the
 * song's. Two of the values only WAVE and XY use are its own here: TRIGGER is HITS (what a hit changes: FD_ZOEHIT) and
 * CHANNEL is MORPH (the bars a morphing palette takes from one colouring to the next: fd_zoe_morph). FOLLOWS has a
 * fifth in it, ALL: the track's notes and the sound's bass and highs together. And GAIN is PIXEL: how large its
 * pixels are, 1, 2, 4 or 8 of the loops' own (fd_zoe_pixel) */
#define SC_ZOE 9
#include "zoe_tab.h"
#define SC_ZOECUTS 5
#define SC_ZOECUT_RND 4                                         /* RANDOM: one of the four, by chance, each time */
#define SC_ZOEPALS 14
#define SC_ZOELOOP0 3                                           /* LOOP's first loop by name, after AUTO, NEXT and RANDOM */
enum { ZH_COLOUR, ZH_LOOP, ZH_BOTH, ZH_CHORD };                 /* HITS: a hit changes the colour; the loop (as first set); both; a note the colour and a chord the loop */
#define SC_ZOEPAL_NEG 10                                        /* NEGATIVE: the one of them the Move's screen can show */
extern const char *const FD_ZOELOOP[SC_ZOELOOP0 + ZOE_LOOPS];
extern const char *const FD_ZOEHIT[4];
int fd_zoe_pixel(float gain);                                   /* PIXEL (GAIN as it is kept, 0..1) -> which of the four: 1, 2, 4, 8 */
int fd_zoe_morph(float chan);                                   /* MORPH (CHANNEL as it is kept, 0..5) -> bars: 1, 2, 4, 8, 16, 32 */
int fd_sc_follows(int kind);                                    /* how many FOLLOWS has in that kind (ZOETROPE: five, the fifth ALL) */
extern const char *const FD_ZOECUT[SC_ZOECUTS];
extern const char *const FD_ZOEPAL[SC_ZOEPALS];
int fd_zoe_rate(float speed);                                   /* SPEED as it is kept, 0..1 -> which of the five: 1/4, 1/2, 1, 2, 4 times */
int fd_zoe_every(float evolve);                                 /* EVOLVE as it is kept -> bars between its own changes: 0 never, 16, 8, 4, 2, 1 */
const char *fd_sc_pal(int kind, int i);                         /* PALETTE's word in that kind, i held to what the kind has */
/* ZOETROPE on the Move's screen (zoe.c): sixteen greys, W by H, as lhouse_levels; 0: its loops are not there */
const uint8_t *zoe_levels(int key, int W, int H, const float *v, const float *p);
void zoe_dir(const char *dir);
int fd_sc_arts(int kind);                                       /* how many ART has in that kind (LIGHTHOUSE: its films; ZOETROPE: its cuts) */
int fd_sc_pals(int kind);                                       /* and PALETTE (LIGHTHOUSE: the six and the five FADEs; ZOETROPE: its twelve) */
const char *fd_sc_art(int kind, int i);                         /* ART's word in that kind, i held to what the kind has */
/* LIGHTHOUSE on the Move's screen (lhouse.c): sixteen greys, W by H (to 128 by 64), row after row, as fever_levels;
 * 0: its film is not there. lhouse_dir: the folder its films are in */
const uint8_t *lhouse_levels(int key, int W, int H, const float *v, const float *p);
void lhouse_dir(const char *dir);
extern const char *const FD_SCSHAPE[SC_KINDS][3];               /* SCOPE's SHAPE, the words for each KIND but FEVER DREAM */
/* FEVER DREAM's SHAPE is its SCENE (docs/M0-AUDIT.md 166): AUTO (it wanders by itself), NEXT (it leaves for another
 * scene, once each time NEXT comes: set by hand, or a step's lock), then the visualizer's scenes by their own names */
#define SC_SCENES 29
#define SC_SHAPEMAX (1 + SC_SCENES)
extern const char *const FD_SCSCENE[2 + SC_SCENES];
const char *fd_sc_shape(int kind, int i);                       /* SHAPE's word in that kind, i held to what the kind has */
int fd_sc_shapes(int kind);                                     /* how many SHAPE has in that kind */
/* an effect's values as they play now: where they stand, with what a step's lock or a lane holds put over that. For
 * what draws an effect (a SCOPE's picture follows its locks). t: a track; s: its place in the chain */
#define FD_PT_STRIP(s) (FD_NT + 2 + (s))     /* a strip's places, for their pictures: x_ins_now, x_scope_view, x_spectrum_view, x_eq8_view, x_fx_view, x_scope_art (232) */
const float *x_ins_now(int t, int s);
float x_smix_now(int s, int id);
float x_mix_at(int h, int id);
void x_snow(int s, uint32_t *m, int cap);               /* a strip's locked values now, for a page (239) */                        /* a strip's MIX value as it plays now (239) */
void x_scope_next(int t, int s);                                /* a SCOPE's SHAPE has been brought to NEXT by hand: counted, as a lock's is */
#define SC_FNEXT 18                                             /* where FEVER DREAM's picture numbers carry that count (after x_scope_art's eight) */
enum { SCB_OPEN, SCB_TIME2 };                           /* SCOPE's block: OPTIONS open; TIME's other setting, times 30000 */
const float *x_spectrum_view(int t, int s, int npts);
const float *x_fx_view(int t, int s, int n);              /* any of the four's live picture for its panel, its length first */
int x_plan_current(void);                                 /* 1: the effects' states are the project's as it stands (core/fx.c) */
void x_view_freeze(int on);                               /* the engine's own side, while it holds the lock the sound is made under: a picture asked for is the last one worked out, and is noted (core/fx.c) */
int x_view_wants(void);                                   /* how many pictures were noted */
void x_view_wants_clear(void);
void x_view_prime(void);                                  /* those worked out afresh: with that lock given back */
void x_view_asker(int a);                                 /* who asks for pictures in this thread: 0 the engine's own side, 1 a host's server for a page beside it. Each has its own picture of a device (core/fx.c VA) */
float d_note_age(int t, float *rel);                    /* a synth track's newest note: seconds since it began (-1: none yet), and since it was let go (-1: still held) */
int d_env(int t, int amp, float *lvl);                  /* the newest voice's envelope: its stage (0 attack,
                                                           1 decay and sustain, 2 release) and level, or -1 */
float d_meter(int t);                                   /* FD_NT: the master */
float d_limit(void);                                    /* the master's limiter: 1 when it does nothing, less as it turns the sound down */
int d_voices(void);
void d_block(void);                                     /* a whole block begins, however many pieces it is rendered in */
int d_wp_searches(void);                                /* WARP's splice searches in the last block (docs/M0-AUDIT.md 129) */
void d_wp_each(int n);                                  /* how many a block may do early; 2, or 0 for none (tests) */
int d_pad_hits(int t, int slot);                        /* how many times that pad of a kit has been struck, counted round in a byte */
/* a pad's layers as they are played (dsp.c, docs/M0-AUDIT.md 82) */
int d_lay_hits(int t, int slot);                        /* how many times that place (a pad's own, or a further layer's) has sounded, counted round in a byte */
int d_pad_vel(int t, int pad);                          /* how hard that pad was last struck, 1 to 127; 0: not yet */
int d_lay_next(int t, int pad);                         /* CYCLE: which of the pad's layers sounds at its next hit; -1: none is there to */
void d_lay_rewind(int t);                               /* CYCLE begins again at each pad's first layer, and RANDOM forgets what it drew: the transport starts */
void d_preview(float *d, int n);                       /* a sound played once into the master: the engine takes d (malloc'd), and lets go of the one before. 0: stop */
/* A pad baked (docs/M0-AUDIT.md 84, 85): struck once, and what it sounds written into buf (cap frames,
 * cleared, the baker's from here) until it has been silent a while. mode 0: the pad's own sound, its layers together,
 * before any effect, as the pad's pan and its layers' leave them. 1: the whole mix before the master's level, effects and returns and master effects in it.
 * d_bake_start: 0 when one is going. d_bake(): 0 idle, 1 going, 2 done and waiting to be put away; the rest say what
 * and how much. d_bake_take: the memory back, the caller's to let go, and the baker free */
/* (ch 2: buf is the left's cap frames and four more, then the right's. vel: how hard, 1 to 127. tail: with mode 1, how
 * many frames are kept after the pad's own sound has ended; under 0: until the mix is silent) */
int d_bake_start(int t, int pad, int mode, float *buf, int cap, int ch, int vel, int tail);
int d_bake(int *t, int *pad, int *mode, const float **buf, int *frames);
int d_bake_ch(const float **right);
int d_bake_vel(void);
void d_bake_dest(int pad);
int d_bake_to(void);
int d_sample_points(int t, int slot, int *ns, int *ne);
float *d_sample_part(int t, int slot, int a, int b, int *ch);
/* the host's own sample library written to (docs/M0-AUDIT.md 88): only the person's own place, 0. 1 done; 0 not; -1 there is one of that name already */
int so_lib_mkdir(const char *rel);
int so_lib_rename(const char *rel, const char *newname);
int so_lib_put(const char *rel, const void *data, size_t n);                                   /* how hard it was struck */                     /* 1 or 2, and the right channel's memory */
float *d_bake_take(void);
extern float fd_kit_semis;                              /* a kit pad struck off its own pitch by so many semitones, while d_pad_pitched() strikes it; 0 at every other time */
void d_pad_pitched(int t, int pad, int semis, int vel); /* the pad, whole, so many semitones off its own pitch: played by hand. Not a note: nothing records it */
void d_lay_hear(int t, int pad, int layer, int vel);    /* that one layer of the pad by itself, whole, whatever the pad's mode: to listen to it. Not a note: nothing records it */
int d_slot_missing(int t, int slot);                    /* 1: the sound that place names could not be found */
/* samples. The file is read by the caller's thread, outside the lock; d_sample_swap takes the lock itself */
int d_sample_load(int t, int slot, const char *path);
void d_sample_builtin(int t, int slot, int which);
void d_sample_none(int t, int slot);
void d_sample_swap(int t, int a, int b);                /* two places of a track change sounds */
float *d_sample_dup(int t, int slot, int *frames);      /* a place's own sound copied into new memory, from malloc; 0: it has none of its own to copy */
void d_sample_copy2(int t, int a, int tb, int b, float *dup, int frames);       /* the same from a place of track t to a place of track tb */
void d_click_level(int which);                          /* the metronome: 0 quiet, 1 as it was, 2 loud */
void d_sample_copy(int t, int a, int b, float *dup, int frames);        /* place b sounds as place a does; dup: the copy d_sample_dup made, which becomes b's own */                    /* nothing in that place: a kit's empty pad */
int d_sample_rate(int t, int slot);
const char *d_sample_name(int t, int slot);
int d_sample_frames(int t, int slot);
int d_sample_own(int t, int slot);                     /* 1: that place's sound is its own memory (not a built-in one, nor the recorder's) */
const float *d_sample_data(int t, int slot);            /* its frames, one channel: for a page that keeps a copy of what was recorded */
double d_sample_secs(int t, int slot);                 /* how long it lasts at its own speed */
float d_smp_pos(int t, int slot);                       /* where a sampler's newest note is reading its sound, 0..1; -1: none sounds */
float d_sample_peak(int t, int slot, int i, int n);     /* its waveform in n columns */
float d_sample_peak_once(int t, int slot, int i, int n);  /* .. asked for once: not kept among the pictures asked for over and over (551) */
uint32_t d_sounds_mark(int t);                         /* another number once any of an audio track's sixteen sounds is another (551) */
float d_sample_peak_in(int t, int slot, int i, int n, float from, float to);    /* .. of the stretch between two places in it, 0..1 */
uint32_t d_missing(int t);                                   /* a bit a place: the sound the project names there could not be found, and a starter sound stands in */
void d_sample_missing(int t, int slot, int on);
#define FD_NBUILTIN 17
extern const char *const FD_BUILTIN_NAME[FD_NBUILTIN];

/* what the engine costs (meter.c, docs/M0-AUDIT.md 32): measured block by block, and reckoned from the project */
typedef struct {
    float load, p50, p99, worst;        /* shares of a block's time over the last window of ten seconds: the mean, the middle, the 99th of a hundred, the longest */
    float worst_ever;                   /* the longest since the engine began */
    uint32_t over70, over100, blocks, windows;      /* blocks past 70% of their time and past all of it, of how many; windows measured */
    int voices_peak;                    /* the most voices that sounded in the last window */
    float mem_mb;                       /* the sound the tracks hold, in megabytes */
    uint32_t dropped;                   /* notes dropped whole: past a track's cap, or past a queue */
    int cost, budget;                   /* the project reckoned, and the most this host lets it be (0: no limit), in tenths of a percent of a block on the Move */
} fd_res;
const fd_res *rm_get(void);                             /* by the thread that makes the sound: the project's cost is reckoned afresh if it changed */
const fd_res *rm_peek(void);                            /* by any thread: the figures as they stand */
void rm_block(unsigned us, unsigned block_us);          /* the host, after each block it makes */
void rm_budget(int tenths);                             /* the host, once: past this a device is refused. The Move's is FD_BUDGET_MOVE */
int rm_cost(const fd_project *p);
void rm_dirty(void);                                    /* the project changed: its cost is reckoned afresh when next asked for */
void rm_reset(void);
int rm_park(fd_project *p);                             /* past the budget: effects switched off, last first, until it fits. Returns how many */
int rm_class_cost(int cls, int pad);                    /* what one device of that cost class adds; a kit's pad a quarter of it */
#define FD_BUDGET_MOVE 700                              /* 70% of a block: the design's gate for the 99th percentile */
long d_sample_bytes(void);                              /* the sound every track holds for itself, in bytes */

/* the recorder (rec.c, docs/M0-AUDIT.md 29): sound written into an audio track's clip as it arrives */
enum { RC_IDLE, RC_WAIT, RC_ON, RC_END, RC_TAIL, RC_DONE };     /* nothing; waiting for its bar; recording; ending at the coming bar; in its clip, its last frames still arriving; whole, to be put away */
enum { AF_MIX = 3, AF_TRACK = 4, AF_NONE = AF_TRACK + FD_NT };       /* AF_NONE: no input of its own (what is sent in is still heard and recorded) */
enum { MON_OFF, MON_IN, MON_AUTO };
#define RS_OF(n) (RS_TRACK + 1 + (n))                     /* track n as it leaves its fader (docs/M0-AUDIT.md 127) */
enum { RS_IN, RS_LEFT, RS_RIGHT, RS_MIX, RS_N, RS_TRACK = RS_N, RS_LAST = RS_N + FD_NT };       /* RS_TRACK: what comes into the track (its afrom, and what is sent to it) */
void rc_feed(const float *l, const float *r);          /* .. handed over by dsp.c for the stretch being made */
                /* the input, both sides as one; its left; its right; the engine's own mix before the master's level */
typedef struct {
    volatile int state;
    int t, c, slot, src, lat, quant, dead;      /* c -1: onto track t's timeline (593) */
    int at;                     /* .. from this sixteenth of it; while it waits, the one it is to begin at */
    int go;                     /* .. and it begins as the clock starts, which was standing */
    int cap, n, sound_n;        /* frames: its memory; written so far; the sound as its clip holds it */
    int64_t start, end;         /* the bars it began and ended on, in ticks; end -1: it ended where it was told */
    float *buf;
    char name[24];
    int rn, ln, was, back;      /* a render (805): 1, or 2 onto a track made for it; the loop's sixteenths; whether the clock ran before it, and where the playhead stood */
    float bpm;                  /* .. and the tempo it began at */
    int sc;                     /* a scene for a station of a BAD RECEPTION (808): the scene and one; t is the radio, slot the station, c the scene, ln, was, back and bpm as a render's */
} fd_rec;
void rc_render(int rn, int n, int was, int back);       /* the recording just begun is a render of the loop */
void rc_render_over(int laid);                          /* it has ended, laid or not: the clock and the playhead as before it */
/* A scene for a station of a BAD RECEPTION on the Move (808), played as a render plays the loop: once from its start, out loud and at once, without the radio's own track. */
int rc_scene(int t, int scene, int slot, int n, float *buf, int cap);   /* n sixteenths of it; 0: something is being recorded */
void rc_scene_over(int kept);                           /* what played before is there again: it runs on where the scene was kept and the clock ran, else it stands */
int rc_scene_on(void);                                  /* 1: it plays. No track follows its arrangement meanwhile */
int rc_scene_out(int t);                                /* 1: it plays, and track t is the radio it is for: as if muted */
int rc_scenes(int more);                                /* how many were kept; more: one more is */
void rc_scene_lost(const char *brief, const char *why); /* the last one was whole and could not be kept: why, in eleven letters and in words */
const char *rc_scene_why(const char **brief);           /* .. asked; "": it was kept, or called off */
int rc_rendered(int *at, int *n);                       /* how many renders have been laid; the last one's place and length, in sixteenths */
void fd_bars_name(int a, int e, char *out, int cap);    /* a stretch of the timeline, its first and last sixteenth, as a clip made of it is named: BARS 17-24 */
void rc_ring(float *mem, int frames);                   /* the host: memory for two channels of that many frames, in which what the engine plays is always kept (Grab). None given: nothing is kept */
int rc_grab(int bars, float **pcm, int *frames);        /* the last bars kept, copied out as a sound of two channels; how many bars, 0 none */
void rc_free(void);             /* the recording just begun keeps no bars: it runs from now until it is told to end (a kit's pad) */
const fd_rec *rc_get(void);
void rc_input(const float *l, const float *r);          /* the host: the input for the block about to be made, as long as the block. Not given: silence */
float rc_in_peak(void);
int rc_start(int t, int c, int slot, int src, int lat, float *buf, int cap);
int rc_start_tl(int t, int slot, int src, int lat, float *buf, int cap);      /* onto the timeline (593) */
int rc_tl(int t);               /* 1: track t is being recorded onto its timeline now, its items silent */
int rc_tl_go(void);             /* 1: such a recording waits for the clock to start */
void rc_tl_began(void);         /* seq.c: the clock has started; it begins where the playhead stands */
int rc_tl_on(void);             /* 1: one is recording */
int rc_cut(void);               /* 1: one is recording, and is to be landed now, whatever bar it was to end on: the playhead is about to move */
#define FD_SND_SECS 60          /* the longest sound a place holds; an audio track's, longer: what is recorded onto a timeline, and a song's own tracks (593) */
#define FD_SND_SECS_AU 240
int rc_stop(void);
void rc_drop(void);
void rc_landed(int sound_n);
float *rc_take(void);
int rc_internal(void);                                  /* 1 while the recorder itself is giving its land command */
void rc_step(int64_t t1, int at);                       /* seq.c: before each stretch of frames */
void rc_tap(const float *l, const float *r, int n);     /* dsp.c: the mix of each stretch */
void rc_block_end(void);
int rc_in(const float **l, const float **r);
void rc_jack_set(int which, int v);                     /* the host: which 0 the way out (1 a jack is in, 0 its own speaker), 1 the way in (1 a line, 0 its own microphone); v -1 not known */
int rc_jack(int which);            /* the input for the stretch being made: 0 when the host gave none */
/* Notes on their way out of the engine (seq.c): a note of a track whose notes go out as MIDI, with the frame of the
 * block it falls in. The host takes them after each block and sends them where it can */
#define FD_OUT_LATE 64                  /* frames the engine's way out is late: its master limiter looks that far ahead (core/dsp.c) */
typedef struct { uint16_t frame; uint8_t st, d1, d2; int8_t t; } fd_mev;      /* t: the track it is from; -1 the clock */
#define FD_NMO 768                      /* the most that wait: eight tracks that each strike eight shaped notes at once as MPE are up to 430, each with an end before it and its bend and pressure (809) */
int q_midi_out_take(fd_mev *out, int max);              /* up to max of them, oldest first; what is left waits for the next call */
int q_midi_page_take(fd_mev *out, int max);             /* the pages' share, on a host that splits (q_midi_split): for a device of a page's computer */
void q_midi_split(int on);                              /* the host has a socket of its own and pages beside it: MIDI To splits between them */
void q_midi_pages(int on);                              /* a page is there to take its share */
void q_midi_in(int chosen, int st, int d1, int d2, const char *src);     /* a note from outside, from device src: played by the tracks that hear it (fd_track.mfrom, mi, mon; the control channel) */

/* What moves a note's values (mod.c, docs/M0-AUDIT.md 80), all the audio thread's.
 *   md_note   a note begins on device inst of track t (slot: its kit pad, else 0): its random sources take new
 *             numbers, unless md_late gave them a moment ago; *vel is changed by what is mapped to it
 *   md_offs   what that note's own sources (the random ones, how hard it was struck) add to each of the device's
 *             values, for as long as it sounds: a bit a value that has something added
 *   md_live   what the hand's sources add now (the wheels, pressure): the same, asked again each stretch
 *   md_late   a sequencer is about to start a note of that pitch: how many ticks late its timing is thrown */
void md_init(void);
void md_note(int t, int slot, uint32_t inst, int *vel);
uint32_t md_offs(float *add, int np);
void md_offs_wide(float *add, int np);         /* the same, for a device with more values than 32 */
uint32_t md_live(int t, uint32_t inst, float *add, int np, int ch);     /* ch: the place of the note asked for, its own pressure in it (md_each; 0 none) */
/* both at once, for an instrument with more than 32 values: w is given a bit for each value moved, FD_NINSTV bits */
void md_wide(int t, uint32_t inst, float *add, int np, uint32_t *w, int ch);
int md_late(int t, int pitch);
float md_cc11(int t);                                   /* MIDI expression (controller 11) as it last arrived on track t, 0..1; 0 none (9.17 #14) */
void md_cc11_set(int t, float v);
void md_expr_set(int t, int src, float v);              /* XS_BEND (0.5: at rest), XS_WHEEL, XS_PRESS: where the hand has it, 0..1 */
/* The bend (docs/M0-AUDIT.md 794): track t's pitch wheel moved smoothly. how: BEND_PAD to `to` at the speed that takes ms from rest to an end; BEND_WHEEL there
 * in ms (0: a wheel's); BEND_FREE the hand let go, back to rest (or to the lane BEND) in ms (0: 80) */
enum { BEND_FREE, BEND_WHEEL, BEND_PAD };
void md_bend_go(int t, float to, float ms, int how);
int md_bend_hand(int t);                                /* a hand is on it */
void md_bend_run(int n);                                /* every track's, n frames on: before its MIDI effects are given it */
void md_bend_out(void);                                 /* .. and what its instruments hear of it: after them, before they are rendered */
/* The hand's bend, wheel, pressure and controller 11 are what a track hears (md_expr, md_cc11), unless a MIDI effect from outside is at work on it
 * (docs/M0-AUDIT.md 806): then what comes out past its MIDI effects is, and the hand's own is md_hand's and md_hand11's: what a recording writes and a pad shows */
void md_out(int t, int on, float bend, float wheel, float press, float cc11);
float md_hand(int t, int src);
float md_hand11(int t);
extern int md_lkp, md_lkc, md_lkn;                      /* whose note a lock is for (dsp.c d_follow): its key and its place, -1 every note's; .. and how many voices were it */
extern uint32_t md_nid, md_lki;                         /* the note that begins now, by a number of its own, which a voice keeps; and the one a lock is for: the same key struck again is another note, and the one before rings on */
#define MD_BACK 255                                     /* (as md_lkp: for a voice that has gone on to another key without beginning again, whose number is then 0) */
#define md_lk(p, c, id) (md_lkp < 0 || (md_lkp == MD_BACK ? !(id) : ((p) == md_lkp && (c) == md_lkc && (!(id) || (id) == md_lki) && ++md_lkn)))
#define md_lk1(p, c) (md_lkp < 0 || ((p) == md_lkp && (c) == md_lkc && ++md_lkn))        /* .. for one that knows its notes by their keys alone */
#define md_free(v) ((v) != (v))                         /* a lock at NAN: the value is given back, the track's again */
int md_hand_add(int t, uint32_t inst, float *v, int np, float press);        /* what the track's wheels, bend and pressure add to a device's values now, held in range; 1: something is mapped. press under 0: as hard as the hardest of its notes */
int md_own_press(int t, uint32_t inst, int ch, float *add, uint8_t *par, int max);     /* how much harder the note at place ch is pressed than the track, on each value pressure is mapped to: how many, which */
int d_locks_now(int t, const fd_clip *c, int step, fd_lock *out);     /* what a note that begins now is locked at: its step's and its clip's lanes, or for one of no step what the clip's lanes hold */
int d_lane_has(int t, int par);                         /* 1: a lane of the clip that plays holds that value of the track's instrument now */
int d_tl_base(int t, uint32_t inst, float *v, int np);  /* the timeline's lanes of a device's values laid over them: as a knob turned (516, answer 9) */
void md_bend_for(int t);                                /* md_st and md_ch are track t's from now; -1: no track's */
extern float md_st[2];                                  /* the bend of the track being rendered, in semitones: at this stretch's first frame, and at the next one's */
/* Each note's own bend and pressure (docs/M0-AUDIT.md 807), put out by a MIDI effect from outside. A note sounds at a place of the track's row (0: it has none of
 * its own); a voice keeps its note's place, reads the row as long as it sounds, and adds what is there to md_st. The row of the track being rendered: */
typedef struct { float st[2], press; } fd_each;         /* st: in semitones, as md_st; press 0..1 */
extern const fd_each *md_ch;
static inline float md_b0(int ch) { return md_st[0] + md_ch[ch].st[0]; }        /* a voice's bend at this stretch's first frame .. */
static inline float md_b1(int ch) { return md_st[1] + md_ch[ch].st[1]; }        /* .. and at the next one's */
static inline float md_bat(int ch, int at, int n) { return md_b0(ch) + (md_b1(ch) - md_b0(ch)) * (float)at / (float)n; }       /* .. and between, at frame `at` of n */
static inline float md_hard(float press, int ch) { return md_ch[ch].press > press ? md_ch[ch].press : press; }  /* the harder of the track's pressure and the note's */
void md_each(int t, int ch, float semis, float press);  /* a place's bend and pressure from now */
void md_each_seq(int t, unsigned which, const float semis[], const float press[]);        /* .. the sequencer's sixteen places' (FD_SEQCH on), those with their bit in which (809) */
void md_each_on(int t, int pitch, int ch);              /* a note of that pitch is about to begin at that place */
int pad_ch(int t, int slot);                            /* .. and the one of the pad a kit's slot belongs to (dsp.c) */
int md_each_of(int t, int pitch);                       /* the place the track's newest note of that pitch began at; 0 none */
float md_each_press(int t, int ch);
float md_each_row(int t, float *nb, float *np);         /* the whole row as an instrument from outside is given it (FD_NEACH each), and the track's own bend */
void md_each_rest(int t);                               /* every place at rest */
int z_each(int t);                                      /* track t has a MIDI effect that takes each note by itself (midifx.c) */
void z_key_press(int t, int pitch, int v);              /* how hard the key of a hand's note is pressed, 0..127: for such a track, whose pads' pressure is not the track's */
int z_each_at(int t, int ch, int *bend, int *press);    /* what place ch was last told, as MIDI has it (8192 and 0 at rest); 0: no such place */
float z_each_top(int t);                                /* the hardest of the notes sounding, 0..1 */
float z_shape_top(int t);                               /* .. of those with a shape */
int x_bend_held(int t, float *v);                       /* 1: a step's lock or the lane BEND holds track t's pitch wheel, at *v (fx.c) */
void x_bend_lane(int t, int held, float v);             /* what the lane BEND holds it at instead, said each stretch by the one who records it: 1 at v, 0 nowhere, -1 as the lane has it (796) */
float md_expr(int t, int src);
const float *md_rolled(int t, int slot);                /* that device's random sources as its newest note found them, FD_NRND of them */
float md_far_rnd(int t, int src);                      /* the track's random source as its newest note found it, for a device no note carries (review B6) */
int m_map_far(const fd_track *k, uint32_t inst);         /* 1: an effect, a MIDI effect, the mix or a modulator of the track: a device no note carries */

/* the starter engines past the sub synth and the sampler (synths.c): FM, the plucked string, a kit pad's drum synth */
void e_init(void);
void e_lane(int t, uint32_t inst, int param, float v, int rel);      /* a drum synth pad's voices take a lane's value, or give it back */
void e_drum(int t, int slot, int vel, float share, const fd_clip *c, int step);  /* share: how much of the hit that place gets, 1 all of it */
int e_render(int t, float *l, float *r, int n);         /* a rack's drum voices, each routed by itself; returns how many sound */
/* the effects (fx.c). A block: x_begin, each track's x_insert and x_send, then x_mix adds the returns and the master */
void x_init(void);
void x_begin(int n);
void x_insert(int t, float *l, float *r, int n);
void x_insert_one(int t, int s, float *l, float *r, int n);     /* the effect at one place of the chain */
/* a track's sound for the effects that listen to it: after its chain, before its fader (its key: DUCK's and COMP's
 * KEY), and before its chain (SPECTRUM's COMPARE PRE; add 1: more of it, a kit's pads that come in further on) */
const float *x_key_at(int t, int side);                 /* that sound, this stretch's, for the instrument played after it; 0: not yet played */
void x_key_put(int t, const float *l, const float *r, int n);
void x_pre_put(int t, const float *l, const float *r, int n, int add);
void x_send_gain(int bus, const float *l, const float *r, float gain, int n);
/* a kit pad's voice, made: into the track's chain at the pad's entry point, and to the returns by the pad's own sends */
void d_pad_out(int t, int slot, const float *l, const float *r, int n);
void e_hush(int t);                                     /* .. and those of the pads that are not to be heard (d_pad_hush) */
void e_choke(int t, int group, int but);                /* the drum synths of that choke group fall silent, but that pad's */
void x_send(int bus, const float *l, const float *r, float amount, int n);
void x_mix(float *l, float *r, int n);
/* a sample handed over already decoded (the page's files): d is the caller's malloc and becomes the sampler's */
void d_sample_set(int t, int slot, float *d, int n, float rate, const char *name);
/* the same, of one channel or two (docs/M0-AUDIT.md 85). Two: d is the left's n frames and four more, then the right's
 * the same, in one piece of memory. A sampler and a kit's pad play both; an audio track's clip plays the left */
void d_sample_set2(int t, int slot, float *d, int n, int ch, float rate, const char *name);
int d_sample_ch(int t, int slot);                       /* 1 or 2; 0: the place holds no sound */
const float *d_sample_right(int t, int slot);           /* its right channel's frames; 0: it has one channel */
/* A sound as a place holds it, for whoever keeps one aside (a step of undo). d: its frames (the left's); r: the
 * right's, inside the same memory, or 0; own: the memory is the sampler's to let go */
typedef struct { float *d, *r; int n, own; float rate; char name[24]; } fd_samp;
int d_sample_read(const char *path, fd_samp *out);      /* a sound's file read, for no place yet: 0 it could not be */
void d_sample_out(int t, int slot, fd_samp *out);       /* the place's sound taken out of it, not let go: the place holds none */
void d_sample_in(int t, int slot, const fd_samp *in);   /* .. and put into a place, whose own is let go */
void d_samp_free(fd_samp *s);                           /* one kept aside is wanted no more */
/* a recording into its place (rec.c): the memory stays the recorder's, lent, and replacing the sound does not let
 * it go. d_sample_settle ends the loan, if the place still holds it: with a copy to take its place (1: the lent
 * memory is free to go), or with none (2: the sampler keeps the lent memory for its own). 0: the place holds
 * something else by now */
void d_sample_lend(int t, int slot, float *d, int n, const char *name);
int d_sample_settle(int t, int slot, const float *lent, float *copy);
/* A sound that a pad no longer holds is not freed where it is replaced, which may be the audio thread: it is put by,
 * and freed here, by a thread that may take the time. Safe to call from any thread but the audio thread. */
void d_trash_empty(void);
void d_trash(void *p);                                  /* memory the thread that makes the sound lets go: put by for d_trash_empty */
/* effects' states (fx.c): the large ones are made ready off the thread that makes the sound; where one thread does
 * everything, x_settle gives every device its state at once */
void x_provide(void);
void x_settle(void);
int x_waiting(void);
extern void (*x_drop_hook)(const struct fd_fxclass *c, void *state);
int d_states(void);
int d_waiting(void);
int d_plan(void);                                       /* every track's instrument brought up to the project; 1: one waits for its memory */
int pool_of(size_t size);                               /* pool.c: blocks of memory made ready off the thread that makes the sound */
void *pool_take(int pool);
void pool_wants_clear(void);
void pool_provide(void);
int x_states(void);
/* LOOP, an audio track's player (dsp.c). The host tells it, before each stretch of n frames, where the clock will be
 * at the stretch's end, counted in ticks from the clip's launch; from that and the clip's length it works out where
 * in the sound to be, so it cannot drift from the clock. c -1: nothing plays, and what sounds is let down. */
void d_loop_drive(int t, int c, double end_ticks, double ticks_per_frame, int n);
float d_loop_pos(int t);                                /* where it is reading, 0..1 of the sound; -1: silent */
int x_gate_step(int t, int s);                           /* the step of PATTERN a PULSE GATE is on now, 0..15 */
double x_beats(void);                                   /* .. and that clock, read */
void fd_touch_track(int t);                             /* track t changed by the engine itself (a QUARTET recording a sequence): sent again to clients */
void fd_touch_clip(int t, int c);                       /* .. and a clip of it (a new clip grown or cut as it is recorded: 365) */
void fd_rec_off(void);                                  /* Record has gone off by itself, at a bar line: the knobs' recorded locks end as RECORD 0 ends them */
void x_clock(double beats);                             /* the clock at the block's start, in quarter notes, for effects that keep time */
/* what a picture of the sound is drawn from: a track's last FD_SCOPE samples (FD_NT: the master's), every second one
 * kept, oldest first; and how hard the master's glue is holding, 1 for not at all */
#define FD_SCOPE 512
void d_scope(int t, float out[FD_SCOPE]);
float x_gain(void);
void x_insert_reset(int t);
/* locks on a track's effects: a trig's hold until the track's next trig, which puts the set values back unless it
 * carries locks of its own */
void x_locks(int t, const fd_clip *c, int step);
void x_lock_clear(int t);
void x_lanes(int t, const fd_lock *k, const uint8_t *rel, int n);     /* what the lanes that play by themselves hold on its effects and its mixer now; n 0: nothing */
void x_tlanes(int t, const fd_lock *k, int n);           /* what a track's timeline lanes hold on its effects now (516): under a step's lock and a clip's lane */
void x_smix_arr(int s, int mask, const float *v);      /* .. a strip's (515): by the track's lanes, MX_LEVEL, a return's MX_PAN and MX_LMUTE */
void x_mix_arr(int t, int mask, const float *v);       /* what its lanes on the timeline hold on its mixer now: under a step's lock and a clip's lane; mask 0: nothing */
int x_mix_held(int t, const float **v);                /* a bit a value a step or a clip's lane holds on its mixer (MX_*), and what at */
int x_mix_tl(int t, const float **v);                  /* .. and where the timeline's lanes have it (MX_*, MX_LMUTE), as a fader moved */
int x_lock_over(int t, int slot);                      /* those of x_lock_held a step or a clip's own lane holds: nothing mapped adds to them */
int x_lock_held(int t, int slot, const float **v);     /* a bit a value the last trig holds on the effect in that place, and what at */
float x_insert_gain(int t, int slot);                  /* what a compressor in that place is letting through now: 1 is all of it */

/* ------------------------------------------------------------------ the sequencer */
typedef struct {
    int8_t clip;                /* the clip this track plays, -1: none */
    int8_t queued;              /* -1: nothing waits; -2: a stop; else a clip */
    int64_t qtick;              /* when the queued thing happens */
    int pos;                    /* the step the playhead is on, counted from the loop's start */
    int dir, rep, reps, started;
    int64_t next;               /* when its next step begins */
    uint32_t cycle;
    uint8_t passed;             /* the last step's condition passed */
    int64_t t0;                 /* when the clip it plays was launched: its FOLLOW counts from here */
    int64_t qoff;               /* the queued clip begins this many ticks into itself (an item entered part way) */
} fd_play;

typedef struct {
    int playing, rec, fill;
    int arr, apos;              /* the arrangement plays (not the session's launches); the sixteenth it is on */
    int arec;                   /* what the session plays is being written into the arrangement, bar by bar */
    uint16_t touched_arr;       /* a bit a track (FD_NT + s: a strip's, 515): the sequencer itself changed its arrangement (cmd.c reports it) */
    uint32_t dropped;           /* notes a sequencer asked for past the cap, or past the queue: never started */
    uint16_t peak_ev;           /* the most notes any one track's sequencer started in a block */
    int64_t tick;
    double frac;
    fd_play tr[FD_NT];
    fd_play sx[3];              /* the strips' clips playing (docs/M0-AUDIT.md 230) */
    int sxcur[3];               /* .. the step each is on, -1 none */
    uint32_t rng;
    uint16_t heard[FD_NT];      /* a count a track, moved each time MIDI from outside comes in for it: the page's light */
} fd_seq;
extern fd_seq Q;

void q_init(void);
void q_play(int on);
void q_count_in(int bars);                              /* with Record on, Play is counted in by so many bars (0, 1 or 2) of the metronome */
int q_counting(void);                                   /* the beats still to come of a count-in; 0: none runs */
void q_clock_out(int on);                               /* the clock goes out as MIDI: 24 to the quarter note, with Start and Stop */
extern volatile int fd_fm1_link;                        /* the host's link to it: 0 none, 1 looking, 2 connecting, 3 connected (plat/fm1/fm1link.c), for the page */
extern volatile int fd_host_fm1;                        /* the host looks for an FM-1 control surface (Setup's FM-1 row, HOST_SET a 4; core/fm1.h) */
void q_retrigger(void);
void q_from_top(void);                                  /* .. and the arrangement from the loop's start, or bar 1 (567) */
void q_sx_home(void);
const fd_param *m_sx_param(const fd_project *p, int s, uint32_t inst, int param);     /* the value a lock on a strip names, or 0 (review 11) */
float m_lock_clamp(const fd_param *pr, float v);                                  /* a project opened or made: each strip plays its chosen clip from its start (review 7) */
void q_launch(int t, int c, int now);                   /* c -1: stop the track */
int m_arr_fits(const fd_tline *t, int at, int len);     /* whether a timeline has room for one more item there (617) */
int q_rec_lost(void);                                   /* how many Record passes had notes that could not be recorded, their track having no room for another clip of its
                                                           own: once a pass (617); a REC_TL that waited and came to nothing (681, 682); and the session written into a row of the timeline that is full (813). It goes up; who
                                                           shows it keeps the last it saw (the page has its low three bits in w_state 8) */
enum { RL_ROOM, RL_SESSION, RL_LOOP, RL_ITEMS };        /* why: no room for another clip of its own; the REC_TL that waited had its track go to its session; the loop no longer
                                                           reaches its bar; or the session was being written into a row that has its 64 items (813) */
int q_rec_lost_why(void);                               /* .. the last one's reason, set before the count goes up (691; the page has it in w_state 15, bits 12 and 13) */
int q_own_gone(int t);                                  /* track t still plays a slot of its timeline's own that is no longer in use: nothing is recorded into it (687) */
int q_rtl_start(int t);                                 /* REC_TL on track t: notes recorded onto its timeline (616); the slot of its clip, -1 none free */
void q_rtl_end(void);                                   /* .. ended at once where it got to, Record as it is */
int q_rtl_track(void);                                  /* the track notes are being recorded onto the timeline of (waiting or begun), -1 none */
void q_rtl_now(float *o);                               /* .. four numbers for a page (view.c, w_rtl: 721) */
int q_rtl_clip(void);                                   /* .. the slot of the clip it grows, once begun; -1 none */
void fd_own_name(int t, int cl);                        /* a new clip of the timeline's own named CLIP n, from 17 up (cmd.c, 613) */
void q_arr_jump(int pos);                               /* the playhead to sixteenth pos on the launch quantize's next line while playing, else at once (ARR_SEEK b 1, 611) */
int q_arr_jump_wait(int *pos);                          /* 1: such a jump waits; pos its place (or -1), for the Move's blinking step */
void q_launch_at(int t, int c, int when);               /* .. at LAT_ONCE, LAT_BEAT or LAT_BAR */
int q_when(int t, int c);                               /* when a launch of clip c of track t alone takes effect (c -1: a stop): LAT_* */
int64_t q_loop_ticks(const fd_clip *c);                 /* how long the clip takes to go round once */
void q_arr_mode(int on);                                /* every track and strip to its arrangement (1: as ARR_BACK), or to its session (0), playing on what it has (517) */
void q_arr_resync(int h);
/* Touch (docs/ARRANGER-STRIPS-SPEC.md 7, audit 518): a value of track (or strip) h held by the hand while knob moves go into the lanes. While it is
 * held its lane is written where the playhead is, a point each sixteenth at the value it has, and the points it passes taken out; let go, the
 * lane plays what it had. inst 0: its mixer's value. on 0: let go */
void q_touch(int h, uint32_t inst, int param, float v, int on);
void q_touch_end(void);                                 /* every value let go */
float q_mac_off(int h, uint32_t inst, int param, float v);      /* what a lane has to say for v to be heard, under the macro that holds the value: v less the macro's share (815) */
int q_touching(int h, uint32_t inst, int param);                               /* a following track's (or strip's) player at once to its timeline under the playhead (517) */
void q_arr_follow(int h, int on);                       /* track h (FD_NT + s a strip) follows its arrangement, or plays its session (517) */
#define FD_AFOL_ALL ((uint16_t)((1u << (FD_NT + 3)) - 1))
void q_arr_seek(int bar);
void q_arr_seek16(int pos);                             /* the timeline's playhead to that sixteenth */
float q_arr_frac(void);
void q_arr_rec(int on);                                 /* write what the session plays into the arrangement from the bar it is on */                                 /* how far through its bar the arrangement is, 0..1 */
void q_process(float *l, float *r, int frames);
int q_step(int t);                                      /* the playhead's step in its clip, or -1 */
void q_arr_landed(int h);                               /* a recording onto h's timeline has just been laid behind the playhead: nothing of it is started there (593) */
int64_t q_arr_bar(int *at);                             /* the tick the timeline's next bar begins at, or its loop's first sixteenth if that comes sooner; now, if it is on one. at: its sixteenth */
int64_t q_arr_wrap(int64_t t1);                         /* the tick before t1 at which the timeline goes back to its loop's start; -1: none */
int q_arr_pos(float *pos);                              /* the timeline's clock in sixteenths from its start; 0: neither playing nor being written */
int q_lane_step(int t, int lane);                       /* a lane's own playhead, or the clip's when it has none */
int q_page(int t);
void q_pad_semis(int t, int pad, int semis, int vel);     /* a kit's pad struck so many semitones off its pitch: sounds, and is recorded so while Record is on */
int q_capture_take(int t, int c, uint8_t *out, int max);   /* the notes played by hand on track t and not recorded, taken out as records of eight bytes worked out for its clip c; how many */
int q_capture_write(int t, int c, const uint8_t *in, int n);    /* such records written into the clip; how many notes */
int q_capture_n(int t);                                 /* how many are kept for it */
void q_capture_clear(void);                             /* all of them forgotten */
int q_armed(int t);                                     /* track t is armed: the chosen one, or one armed as well (docs/mockups/arm/NOTES.md) */
void q_rec_pass(void);                                  /* Record goes on: a new pass, one step of undo for every clip it writes into */
void q_rec_new(int t, int c, int sel0, int was, int wq, int used0);        /* clip c of track t is a new clip being recorded: it grows, and is cut when Record ends (REC_CLIP, docs/M0-AUDIT.md 365); sel0 the chosen clip before, was the clip its player held */
int fd_clip_blank(const fd_clip *cl);                   /* a slot holding nothing a person made, as REC_CLIP takes one (cmd.c) */
int q_rec_begun(int t);                                 /* .. and it has begun: its wait is over (552) */
int q_rec_clip(int t);                                  /* the new clip track t is recording, -1 none (383) */
int q_rec_sel0(int t);
void q_rec_moved(int t, int from, int to);
void q_rec_gone(int t, int c);                          /* .. clip c left it: a wait the recording keeps on it is dropped (519) */              /* a clip moved within track t while it records a new clip: what the recording keeps follows it (517) */                                  /* .. and the track's chosen clip before it */
void q_rec_cut(int t, int off);                         /* track t's ends at once, cut to the bars begun (empty if none began); off 1: Record goes off with it, and every other (383) */
void q_rec_shift(int t, int from, int by);              /* a row moved: the recording on track t of row from or below follows its clip by `by` rows (383) */
int q_count_on(void);                                   /* a count-in is under way, its end perhaps reached and the clock not yet started (G, 392) */
int q_rec_ending(void);                                 /* RECORD 2's end waits for its bar line (384) */
void q_rec_forget(void);                                /* a project made or opened: every recording forgotten (384) */
void q_rec_end(int at_bar);                             /* Record ends: at once (0), or at the coming bar line (1, RECORD a 2) */
int q_rec_slot(int t, int *waits);                      /* the slot of track t being recorded into, -1 none; *waits: its end waits for the bar line */
void q_rec_quant(int on);                               /* notes recorded and captured are put on their steps exactly */
void q_pad(int t, int pitch, int vel);                  /* a pad: sounds, and is recorded while Record is on */
/* a sequencer's way to start a note: at that tick, for len ticks. clip and step say whose locks it takes (-1: none) */
void q_emit(int t, int64_t tick, int clip, int step, int pitch, int vel, int len, int slide);
extern void (*q_tap)(int t, int pitch, int vel, int64_t tick);     /* for the checks: called as each sequenced note starts */
extern void (*q_tap_land)(int t, int pitch, int64_t tick);       /* .. and one that a gliding note goes on as, which is not struck (809) */
void q_stop_now(int h);                                 /* a track's play head, or a strip's at FD_NT + s, stopped now with nothing waiting (307) */
void q_hush(int t);                                     /* the track's notes end now and none waits: after a mute, a swap, a switch off */
void q_restart(int t);                                  /* its sequencer begins its clip again from now */
int q_shut(int t);                                      /* muted, or left out by another track's solo (docs/M0-AUDIT.md 219) */
int q_heard(int t);                                     /* its notes are to sound: not muted, not out-soloed, its instrument on */
int q_plays(int t);                                     /* its instrument plays its notes, heard or not: on (docs/M0-AUDIT.md 135) */
int q_open(int t);                                      /* its sound passes: it and every track its sound goes through are unmuted, and solo lets it by */
const float *q_tumble(int t);                           /* TUMBLE's picture: angle, how many, then x, y, pitch, sounding for each of FD_NBALL */
void q_audition(int t, const fd_clip *c, int step, int pitch);
int q_step_ticks(const fd_clip *c, int step);
int64_t q_song_tick(void);                              /* the clock's tick from where Play began; -1: it is stopped */
uint32_t q_ms(void);                                    /* milliseconds of sound made since the engine began */
int64_t q_quant(void);                                  /* the next launch point */

/* ------------------------------------------------------------------ the words (docs/DESIGN.md 3.4) */
enum { SP_OFF, SP_ON, SP_JOG };
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void say_view(void);                                    /* the page as it is now, whole */
int say_take(char *out, int cap);                       /* for the platform: the next thing to speak; 0: none, 2: said whatever the setting */
int say_open(void);                                     /* may words be spoken now: the Speech setting, and in Jog mode the wheel touched */

/* ------------------------------------------------------------------ the control layer, the screen, the lights */
void c_init(void);
void c_midi(const uint8_t pkt[4]);
void c_tick(uint32_t now);
int c_leave(void);                                      /* the player asked for Move back */
void c_describe(char *out, int cap);
void ui_draw(gfx *s, uint32_t now);
void ui_words(char *out, int cap);                      /* the page's words: every page has them */
void leds_update(uint32_t now);
void led_rgb(int is_cc, int n, int r, int g, int b);    /* app.c: an exact colour for a light, each part 0..255 */
void led_send(int is_cc, int n, int colour);            /* app.c: queued for the surface, only when it changes */
void led_reset(void);

/* ------------------------------------------------------------------ the store */
void st_set_dir(const char *dir);
int st_save(const fd_project *p);                       /* app.c calls these on a copy, outside the lock */
int st_load(fd_project *p);
int st_loaded_from(void);                               /* after st_load: 0 the project's own file, 1 the one kept from the save before, 2 the old place, -1 none */
char *st_to_text(const fd_project *p, size_t *n);        /* the project as its file's text, from malloc */
int st_from_text(fd_project *p, const char *s, size_t n);   /* 0: it was not a project, and p is untouched */
int st_lost(void);                                      /* devices of kinds unknown here that the last read could not keep */
int st_notes(void);                                     /* about the last read. 4: it had a third return, whose sends became a chorus on each track; 8: and not all of them could be kept */
int st_missing(const fd_project *p, int t, const char *role, int at, char *out, int cap);  /* devices of track t (-1: the project's) not loaded here, kept as text, of that role ("src", "pad", "layer"; 0 any) and place (-1 any): how many; the first's label in out, "NEEDS MYCELIUM (mycelium.engine v1)" */
char *st_check(const char *s, size_t n, int *counts);   /* a project's text read, written back and compared (tools/check.c): the report, from malloc. counts[4]: left out, changed, devices missing, not a project */
int st_list_samples(char names[][160], int max);
/* listen.c: the host's whole output, for pages that ask to hear it (docs/M0-AUDIT.md 59) */
void fd_listen_tap(int16_t *stereo, int frames);        /* the audio thread: the block as it goes out; silenced for the host while a listener asks */
void fd_listen_set(int listeners, int mute);            /* the server's thread */
void fd_listen_drop(void);                              /* MOVE chosen in SOUND OUT: every page stops listening, and is told (docs/M0-AUDIT.md 215) */
int fd_listen_drops(void);                               /* .. how many times, for the server's thread */
void fd_listen_click(void);                             /* .. LISTEN was clicked in a page: the host may be quiet for it (docs/M0-AUDIT.md 213) */
extern int (*fd_host_test_vol)(void);                   /* the host's test mode, if it has one: its output in percent (100: off) */
extern void (*fd_host_test_off)(void);                  /* .. and turning it off: full output, the hook closed (the control thread) */
int fd_battery(void);                                   /* the battery, 0..100 percent; -1 not known (713) */
int fd_power(void);                                     /* its cable: 0 none, or not known; 1 plugged in; 2 charging (801) */
int fd_sound_held(void);                                /* what keeps the host's own sound quiet: 0 nothing, 1 its test mode, 2 a page that listens */
void fd_sound_free(void);                               /* let both go (the settings' SOUND OUT row) */
int fd_listen_read(int16_t *dst, int frames);           /* .. that many frames of it, or 0 when fewer wait */
void fd_listen_stats(uint32_t *tapped, uint32_t *dropped, int *on, int *mute);
/* sounds.c, on a host with files: the two sample libraries (docs/M0-AUDIT.md 58), read only */
char *st_movekit_text(const char *abl, size_t n, const char *name, int (*find)(const char *rel, char *out, int cap), size_t *out_n, int *left);     /* store.c: one of the Move's own kits, as a kit's text (section 64) */
char *so_movekit_read(const char *rel, char *name, int ncap, size_t *out_n, int *left);           /* sounds.c: .. read from its place among the Move's kits, by folder and name */
void st_text_name(const char *text, size_t n, char *out, int cap);      /* store.c: the name a preset's or a kit's text gives itself */
int st_text_rack(const char *text, size_t n);                          /* .. and whether it is a rack, a chain with its MIDI effects, modulators and macros (docs/DEVICES-PLAN.md 1.3) */
int so_lib_sound(const char *name);
int so_lib_path(int place, const char *rel, char *out, int cap);
char *so_lib_list(int place, const char *rel);
char *so_lib_list2(int place, const char *rel, int inst);
int so_lib_dir(int place, const char *rel, char names[][160], uint8_t *kind, int max);
int so_lib_dir2(int place, const char *rel, char names[][160], uint8_t *kind, int max, int inst);
int so_lib_where(int place, const char *path, char *rel, int cap, char *name, int ncap);
char *st_preset_text(const fd_project *p, int t, int place, int pad, const char *name, size_t *n);   /* one device as a preset's text, from malloc; place under 0: the instrument */
fd_project *st_fx_rack_prep(void);                     /* a return's effects rack in three parts, the long ones outside the audio lock (294): a scratch project made ready, from malloc .. */
void st_fx_rack_take(fd_project *tmp, const fd_project *p, int s);     /* .. strip s copied into it, under the lock .. */
char *st_fx_rack_from(fd_project *tmp, const char *name, size_t *n);   /* .. and its text, from malloc; the scratch freed */
char *st_kit_text(const fd_project *p, int t, const char *name, size_t *n, int chain);     /* chain: with the track's effects (docs/M0-AUDIT.md 138); 3: an effects rack of track or strip t (281) */
/* the person's own presets and kits on this host's disk (core/store.c): sub is a folder under the data folder */
int st_lib_dir(const char *sub, char *out, int cap);
int st_lib_list(const char *sub, int dirs, char names[][160], int max);
int st_lib_free(const char *sub, int dirs, const char *base, char *out, int cap);
int st_lib_write(const char *sub, const char *name, const char *text, size_t n);
char *st_lib_read(const char *sub, const char *name, size_t *n);
int st_lib_remove(const char *sub, const char *name, int kit);
int st_report_write(const char *text, size_t n, char *name, int cap);     /* SAVE REPORT's file, under a name of its own in the data folder's reports/; name: what it was called */
char *st_report_newest(void);                           /* .. the newest of them, its text from malloc; 0: none */
int so_copy_out(const char *ref, const char *todir);
int so_copy_in(const char *fromdir);
int so_copy_file(const char *from, const char *to);
int so_copy_wavs(const char *fromdir, const char *todir);
int so_copy_named(const char *fromdir, const char *todir, const char *text);       /* .. only those a project's text names */
int st_setting_speech(void);                            /* the host's own speech mode as it is kept, 0 to 2; -1: not kept yet */
int st_setting_pads(void);                              /* how the pads answer the hand, packed (ctl.h, c_padfn_pack); -1: not kept yet */
int st_project_colour(const char *name);                /* a project's colour, 0 to 15, from its file; 0: none */
int st_project_colour_kept(const char *name, int file_col);     /* .. given the colour its file had: the open one's is the project's own (under the lock) */
int st_project_colour_file(const char *name);           /* .. what its file says, whichever is open (any thread: no lock needed) */
int st_setting_more(void);                              /* the host's further settings, packed (ctl.h, c_more_pack); -1: not kept yet */
int st_settings_keep(int mode, int pads, int more);     /* all written, whole */
/* the projects (core/store.c): a folder each under the data folder's projects/, by the folder's name */
const char *st_project_name(void);                      /* the open one's */
int st_project_named(const char *name);                 /* 1: that is a name a project's folder can have */
int st_project_list(char names[][160], int max);
int st_project_list_of(char names[][160], int max, const char *open_name);     /* .. with the open project's name given: no state of the control thread read (docs/M0-AUDIT.md 483) */
int st_project_free(const char *base, char *out, int cap);
int st_project_open(const char *name, int whole);
char *st_project_text(const char *name, size_t *n);
char *st_project_opened_text(const char *name, size_t *n);     /* .. its safety copy's, project.json.opened (docs/M0-AUDIT.md 607) */
int st_project_has_opened(const char *name);
int st_project_safe_free(const char *name, char *out, int cap);     /* the name its safety copy is opened under: NAME_SAFE, NAME_SAFE_1 .. */
int st_project_dir(const char *name, char *out, int cap);
int st_project_keep_opened(void);                      /* the open project's file kept as its safety copy, as it is on the disk now: called as it is opened */
int st_project_copy(const char *to);
int st_project_rename(const char *to);                  /* the open project's folder under another name; 0: the name is taken, or it could not be moved */
int st_project_exists(const char *name);
int st_project_remove(const char *name);
void st_mark(void);                                     /* the project changed: saved a few seconds later */
int st_dirty(uint32_t now);

/* A host's part in a project's sounds (core/sounds.c, where the host has files; the core has versions of its own
 * that do nothing, for where it has none). None is called by the thread that makes the sound.
 *   fd_host_file   the file a sound's reference means; 0: none here (a starter sound, a page's, a way out of the folder)
 *   fd_host_keep   a sound with no source of its own is stored with the project; ref: what the project calls it
 *   fd_host_clean  the project's stored sounds that none of those names is are deleted; returns how many */
int fd_host_file(const char *ref, char *out, int cap);
int fd_host_keep(const char *name, const float *pcm, int frames, char *ref, int cap);
int fd_host_keep2(const char *name, const float *pcm, const float *pcmr, int frames, char *ref, int cap);    /* of two channels when pcmr is the right's */
int fd_host_clean(char (*names)[64], int n);
void so_set_dir(const char *dir);                       /* the project's folder: project.json and sounds/ */
const char *so_dir(void);

void fd_host_log(const char *line);                     /* a line for the host's log; the core's own does nothing */
const char *fd_host_log_path(void);                     /* where the host keeps its log, for SAVE REPORT; the core's own: none (0) */

int app_proj_list(char names[][160], uint8_t *cols, int max);  /* the Move's Projects list: the projects there are, sorted, and each one's colour from its file,
                                                           read with the lock given back (core/app.c, docs/M0-AUDIT.md 484) */
void app_lock(void);
void app_unlock(void);

#endif
