/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The devices of a track's chain and their parameters, as tables (docs/ARCHITECTURE.md 4). The screen's pictograms
 * and touch views, the encoders, the locks, the words and the project file are all read from these. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "tone.h"
#include "elasti.h"
#include "june.h"
#include "quartet.h"
#include "waves.h"
#include "strum.h"
#include "evil.h"
#include "badrec.h"
#include "brackish.h"
#include "elasti_fx.h"
#include "device.h"

static const char *const WAVES[] = { "SAW", "SQUARE", "TRI", "SINE" };
static const char *const LWAVES[] = { "SINE", "TRI", "SQUARE", "RANDOM" };
static const char *const MODES[] = { "1-SHOT", "CLASSIC" };
static const char *const SFILT[] = { "OFF", "LOWPASS", "HIGHPASS", "BANDPASS" };
static const char *const SFX[] = { "OFF", "STRETCH", "LOOP", "PITCH ENV", "PUNCH", "8-BIT", "FM", "RING MOD", "SUB OSC", "NOISE" };
static const char *const SLFO[] = { "SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM" };
const char *const FD_SFX_AB[SFX_N][4] = {               /* an effect's two values, kind by kind: as drawn, then as said */
    { "FX A", "FX B", "Effect A", "Effect B" }, { "FACTOR", "GRAIN", "Stretch Factor", "Stretch Grain" }, { "OFFSET", "LENGTH", "Loop Offset", "Loop Length" },
    { "AMOUNT", "DECAY", "Pitch Amount", "Pitch Decay" }, { "AMOUNT", "TIME", "Punch Amount", "Punch Time" }, { "RATE", "BITS", "8-Bit Rate", "8-Bit Depth" },
    { "AMOUNT", "FREQ", "FM Amount", "FM Frequency" }, { "AMOUNT", "FREQ", "Ring Mod Amount", "Ring Mod Frequency" }, { "AMOUNT", "FREQ", "Sub Amount", "Sub Frequency" },
    { "AMOUNT", "COLOR", "Noise Amount", "Noise Color" } };
static const char *const KITLAY[LK_N] = { "VELOCITY", "32 PADS", "LAYERS", "PITCHES" };
static const char *const FEELS[] = { "STRAIGHT", "TRIPLET" };
static const char *const RATIOS[] = { "0.5", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "12", "14" };
static const char *const DWAVES[] = { "SINE", "TRI", "SQUARE", "METAL" };
static const char *const FTYPES[] = { "LOW", "BAND", "HIGH", "NOTCH" };
static const char *const DTIMES[] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2", "1 BAR", "2 BAR" };      /* (on to two bars, as the other delays go: docs/mockups/fx/NOTES.md) */
const char *const FD_ENGINE_NAME[EN_N] = { "SUB", "FM", "PLUCK", "MULTI", "FM TONE", "ELASTICAT", "ZONES", "JUNE", "QUARTET", "WAVES", "STRUM", "EVIL GENIUS", "BRACKISH", "BAD RECEPTION" };
const char *const FD_ZT_NAME[ZT_N] = { "STACK", "VELOCITY", "ROUND ROBIN", "RANDOM", "CYCLE" };
const char *const FD_ZF_NAME[ZF_N] = { "LOW", "HIGH", "ROOT", "VEL LOW", "VEL HIGH", "GROUP", "WHEN", "LOOP", "TUNE", "LEVEL", "PAN", "START", "END", "LOOP START", "LOOP END" };
const char *const FD_INSERT_NAME[IN_N] = { "NONE", "DRIVE", "CRUSH", "FILTER", "COMP", "EQ", "TREMOLO", "CHORUS", "PULSE GATE", "DELAY", "REVERB", "LOFI",
    "CAT DELAY", "CAT VERB", "CAT LOFI", "CAT COMP", "DESTROY", "ECHO", "BLACKHOLE", "CAT CHOR", "FLANGER", "PHASER", "DJ EQ", "DUCK", "TAPE ECHO", "CASSETTE", "MOTION", "RINGS", "LIMIT",
    "UTILITY", "WIDTH", "SCOPE", "SPECTRUM", "EQ 8", "GATE", "STUTTER", "RESONATOR", "PITCH" };
static const char *const LMODES[] = { "REPITCH", "SLICE", "FREE", "WARP" };
static const char *const LGRIDS[] = { "1/4", "1/8", "1/16", "1/32" };
static const char *const GRATES[] = { "1/4D", "1/4", "1/8D", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32" };      /* (longest first; the dotted ones since version 2: core/store.c moves an older RATE) */
#define L PF_LOCK

static const char *const SY_EACHW[] = { "OFF", "ON" };       /* SUB's EACH KEY: one LFO for all, or one a key */
static const fd_param SYN_PAR[SY_NP] = {
    { SY_WAVE1, "Oscillator 1 Wave", "WAVE 1", K_CHOICE, 0, 3, 0, 0, 0, PIC_WAVE1, L, WAVES },
    { SY_WAVE2, "Oscillator 2 Wave", "WAVE 2", K_CHOICE, 0, 3, 0, 0, 0, PIC_WAVE2, L, WAVES },
    { SY_OCT2, "Oscillator 2 Octave", "OCTAVE 2", K_INT, -2, 2, 0, 0, U_NONE, PIC_OCT2, L, 0 },
    { SY_DETUNE, "Detune", "DETUNE", K_CONT, 0, 50, 0.1f, CV_LIN, U_CENT, PIC_DETUNE, L, 0 },
    { SY_MIX, "Oscillator Mix", "OSC MIX", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { SY_SUB, "Sub Level", "SUB", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SUB, L, 0 },
    { SY_NOISE, "Noise Level", "NOISE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_NOISE, L, 0 },
    { SY_GLIDE, "Glide", "GLIDE", K_CONT, 1, 1000, 0, CV_EXP, U_MS, PIC_GLIDE, L, 0 },
    { SY_CUT, "Filter Frequency", "CUTOFF", K_CONT, 30, 18000, 0.55f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { SY_RES, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { SY_ENV, "Filter Envelope Amount", "ENV AMT", K_CONT, -100, 100, 0.7f, CV_BI, U_PCT, PIC_ENVAMT, L, 0 },
    { SY_KEY, "Filter Key Tracking", "KEY TRACK", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_KEYTRK, L, 0 },
    { SY_FA, "Filter Attack", "F ATTACK", K_CONT, 1, 8000, 0, CV_EXP, U_MS, PIC_FA, L, 0 },
    { SY_FD, "Filter Decay", "F DECAY", K_CONT, 1, 8000, 0.35f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { SY_FS, "Filter Sustain", "F SUSTAIN", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { SY_FR, "Filter Release", "F RELEASE", K_CONT, 1, 8000, 0.3f, CV_EXP, U_MS, PIC_FR, L, 0 },
    { SY_AA, "Attack", "ATTACK", K_CONT, 1, 8000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },
    { SY_AD, "Decay", "DECAY", K_CONT, 1, 8000, 0.4f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { SY_AS, "Sustain", "SUSTAIN", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { SY_AR, "Release", "RELEASE", K_CONT, 1, 8000, 0.25f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { SY_VEL, "Velocity Amount", "VELOCITY", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { SY_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { SY_LRATE, "LFO Rate", "LFO RATE", K_CONT, 0.05f, 30, 0.4f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { SY_LWAVE, "LFO Wave", "LFO WAVE", K_CHOICE, 0, 3, 0, 0, 0, PIC_LWAVE, L, LWAVES },
    { SY_LPITCH, "LFO to Pitch", "LFO PITCH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { SY_LCUT, "LFO to Filter", "LFO CUTOFF", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LCUT, L, 0 },
    { SY_PW, "Pulse Width", "PULSE W", K_CONT, 5, 95, 0.5f, CV_LIN, U_PCT, PIC_PW, L, 0 },
    { SY_SPREAD, "Oscillator Spread", "SPREAD", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { SY_EACH, "LFO Each Key", "EACH KEY", K_CHOICE, 0, 1, 0, 0, 0, PIC_LRATE, L, SY_EACHW },
};
static const fd_page SYN_PAGE[] = {
    { "MAIN", 8, { SY_CUT, SY_RES, SY_ENV, SY_FD, SY_WAVE1, SY_DETUNE, SY_AR, SY_LEVEL } },
    { "OSC", 8, { SY_WAVE1, SY_WAVE2, SY_OCT2, SY_DETUNE, SY_MIX, SY_SUB, SY_NOISE, SY_GLIDE } },
    { "FILTER", 8, { SY_CUT, SY_RES, SY_ENV, SY_KEY, SY_FA, SY_FD, SY_FS, SY_FR } },
    { "AMP", 7, { SY_AA, SY_AD, SY_AS, SY_AR, SY_VEL, SY_LEVEL, SY_SPREAD } },
    { "LFO", 6, { SY_LRATE, SY_LWAVE, SY_LPITCH, SY_LCUT, SY_PW, SY_EACH } },
};
static const fd_dev SYN_DEV = { "SUB", "Sub synth", SYN_PAR, SY_NP, SYN_PAGE, 5, 0 };

static const fd_param FM_PAR[FM_NP] = {
    { FM_RATIO, "Modulator Ratio", "RATIO", K_CHOICE, 0, 12, 1, 0, 0, PIC_BAR, L, RATIOS },
    { FM_FINE, "Modulator Fine Tune", "FINE", K_CONT, -50, 50, 0.5f, CV_BI, U_CENT, PIC_DETUNE, L, 0 },
    { FM_INDEX, "Modulation Index", "INDEX", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { FM_FB, "Feedback", "FEEDBACK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { FM_IENV, "Index Envelope Amount", "IDX ENV", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_ENVAMT, L, 0 },
    { FM_IDEC, "Index Decay", "IDX DECAY", K_CONT, 5, 6000, 0.35f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { FM_ISUS, "Index Sustain", "IDX SUST", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { FM_RATIO2, "Second Modulator Ratio", "RATIO 2", K_CHOICE, 0, 12, 3, 0, 0, PIC_BAR, L, RATIOS },
    { FM_INDEX2, "Second Modulator Index", "INDEX 2", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { FM_VELIDX, "Velocity to Index", "VEL IDX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { FM_AA, "Attack", "ATTACK", K_CONT, 1, 8000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },
    { FM_AD, "Decay", "DECAY", K_CONT, 1, 8000, 0.5f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { FM_AS, "Sustain", "SUSTAIN", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { FM_AR, "Release", "RELEASE", K_CONT, 1, 8000, 0.3f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { FM_VEL, "Velocity Amount", "VELOCITY", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { FM_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { FM_LRATE, "Vibrato Rate", "VIB RATE", K_CONT, 0.1f, 12, 0.5f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { FM_LPITCH, "Vibrato Depth", "VIBRATO", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
};
static const fd_page FM_PAGE[] = {
    { "MAIN", 8, { FM_RATIO, FM_INDEX, FM_IENV, FM_IDEC, FM_FB, FM_INDEX2, FM_AR, FM_LEVEL } },
    { "TONE", 8, { FM_RATIO, FM_FINE, FM_INDEX, FM_FB, FM_IENV, FM_IDEC, FM_ISUS, FM_VELIDX } },
    { "MOD 2", 2, { FM_RATIO2, FM_INDEX2 } },
    { "AMP", 8, { FM_AA, FM_AD, FM_AS, FM_AR, FM_VEL, FM_LEVEL, FM_LRATE, FM_LPITCH } },
};
static const fd_dev FM_DEV = { "FM", "FM synth", FM_PAR, FM_NP, FM_PAGE, 4, 0 };

static const fd_param PL_PAR[PL_NP] = {
    { PL_TONE, "Pluck Brightness", "TONE", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { PL_DAMP, "String Brightness", "BRIGHT", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { PL_DECAY, "Decay", "DECAY", K_CONT, 0.15f, 14, 0.5f, CV_EXP, U_NONE, PIC_AD, L, 0 },
    { PL_POS, "Pick Position", "POSITION", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { PL_UNISON, "Second String Level", "UNISON", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { PL_DETUNE, "Second String Detune", "DETUNE", K_CONT, 0, 40, 0.1f, CV_LIN, U_CENT, PIC_DETUNE, L, 0 },
    { PL_RELEASE, "Release", "RELEASE", K_CONT, 0.03f, 3, 0.3f, CV_EXP, U_NONE, PIC_AR, L, 0 },
    { PL_DRIVE, "Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { PL_VEL, "Velocity Amount", "VELOCITY", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { PL_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.75f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { PL_WIDTH, "Second String Width", "WIDTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { PL_VTONE, "Velocity to Tone", "V>TONE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
};
static const fd_page PL_PAGE[] = {
    { "MAIN", 8, { PL_TONE, PL_DAMP, PL_DECAY, PL_POS, PL_UNISON, PL_DETUNE, PL_RELEASE, PL_LEVEL } },
    { "PLAY", 4, { PL_DRIVE, PL_VEL, PL_VTONE, PL_WIDTH } },
};
static const fd_dev PL_DEV = { "PLUCK", "Plucked string", PL_PAR, PL_NP, PL_PAGE, 2, 0 };
/* MULTI, the multisample player (multi.c, docs/M0-AUDIT.md 101): eight values, one page, a knob each. Which instrument
 * it plays is not a value: it is a file, named where a sampler's sound is */
static const fd_param MULTI_PAR[MU_NP] = {
    { MU_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { MU_TUNE, "Tune", "TUNE", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { MU_ATT, "Attack", "ATTACK", K_CONT, 1, 2000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },
    { MU_REL, "Release", "RELEASE", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AR, L, 0 },
    { MU_CUT, "Filter Frequency", "CUTOFF", K_CONT, 60, 20000, 1, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { MU_RES, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { MU_VEL, "Velocity", "VELOCITY", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { MU_VOICES, "Voices", "VOICES", K_INT, 4, 24, 16, 0, 0, PIC_BAR, 0, 0 },
};
static const fd_page MULTI_PAGE[] = { { "MAIN", 8, { MU_LEVEL, MU_TUNE, MU_ATT, MU_REL, MU_CUT, MU_RES, MU_VEL, MU_VOICES } } };
/* FM TONE (docs/M0-AUDIT.md 102): FIZZ's voice. Its 115 values are described from the engine's own tables (tone.c,
 * tn_setup); its pages are FIZZ's sound pages, two of FIZZ's four-knob pages to one of eight knobs here */
extern fd_param TN_PAR[TN_NP];
#define TL(k, f) (QP_LFO0 + (k) * 8 + (f))
#define TM(k, f) (QP_MOD0 + (k) * 3 + (f))
enum { QP_ALGO, QP_RC, QP_RA, QP_RB1, QP_HARM, QP_DTUN, QP_FDBK, QP_MIX, QP_OFSC, QP_OFSA, QP_OFSB1, QP_OFSB2, QP_AATK, QP_ADEC, QP_AEND, QP_ALEV, QP_BATK, QP_BDEC, QP_BEND, QP_BLEV,
       QP_ADLY, QP_ATRIG, QP_ARST, QP_PHRT, QP_BDLY, QP_BTRIG, QP_BRST, QP_VEL, QP_AKEY, QP_B1KEY, QP_FATK, QP_FDEC, QP_FSUS, QP_FREL, QP_FREQ, QP_RESO, QP_FTYPE, QP_FDEPTH,
       QP_FDLY, QP_FKTRK, QP_BASE, QP_WIDTH, QP_EATK, QP_EDEC, QP_ESUS, QP_EREL, QP_LEVEL, QP_LFO0, QP_RB2 = QP_LFO0 + 24, QP_B2KEY, QP_DRIVE, QP_AMOD, QP_HOLD, QP_PORT, QP_PTIM,
       QP_PSLOPE, QP_DRPRE, QP_FSHAPE, QP_FGAIN, QP_BWPOST, QP_BITS, QP_SRR, QP_CRPOST, QP_MOD0, QP_VMODE = QP_MOD0 + 24, QP_UNI, QP_UDET, QP_USPR, QP_VPRIO, QP_N };
_Static_assert(QP_N == TN_NP, "FM TONE's values, in the engine's order (quad_voice.h; tools/tonetest.c checks each by name)");
static const fd_page TONE_PAGE[] = {
    { "RATIO", 8, { QP_ALGO, QP_RC, QP_RA, QP_RB1, QP_RB2, QP_HARM, QP_DTUN, QP_FDBK } },
    { "TONE", 7, { QP_MIX, QP_OFSC, QP_OFSA, QP_OFSB1, QP_OFSB2, QP_VEL, QP_LEVEL } },
    { "ENV A", 8, { QP_AATK, QP_ADEC, QP_AEND, QP_ALEV, QP_ADLY, QP_ATRIG, QP_ARST, QP_AKEY } },
    { "ENV B", 8, { QP_BATK, QP_BDEC, QP_BEND, QP_BLEV, QP_BDLY, QP_BTRIG, QP_BRST, QP_B1KEY } },
    { "PLAY", 5, { QP_PHRT, QP_B2KEY, QP_PORT, QP_PTIM, QP_PSLOPE } },
    { "VOICE", 5, { QP_VMODE, QP_UNI, QP_UDET, QP_USPR, QP_VPRIO } },
    { "FILTER", 8, { QP_FREQ, QP_RESO, QP_FTYPE, QP_FDEPTH, QP_FSHAPE, QP_FGAIN, QP_FKTRK, QP_FDLY } },
    { "F ENV", 7, { QP_FATK, QP_FDEC, QP_FSUS, QP_FREL, QP_BASE, QP_WIDTH, QP_BWPOST } },
    { "AMP", 6, { QP_EATK, QP_EDEC, QP_ESUS, QP_EREL, QP_AMOD, QP_HOLD } },
    { "FX", 5, { QP_DRIVE, QP_DRPRE, QP_BITS, QP_SRR, QP_CRPOST } },
    { "LFO 1", 8, { TL(0, 0), TL(0, 1), TL(0, 7), TL(0, 3), TL(0, 4), TL(0, 5), TL(0, 6), TL(0, 2) } },
    { "LFO 2", 8, { TL(1, 0), TL(1, 1), TL(1, 7), TL(1, 3), TL(1, 4), TL(1, 5), TL(1, 6), TL(1, 2) } },
    { "LFO 3", 8, { TL(2, 0), TL(2, 1), TL(2, 7), TL(2, 3), TL(2, 4), TL(2, 5), TL(2, 6), TL(2, 2) } },
    { "MOD 1-2", 6, { TM(0, 0), TM(0, 1), TM(0, 2), TM(1, 0), TM(1, 1), TM(1, 2) } },
    { "MOD 3-4", 6, { TM(2, 0), TM(2, 1), TM(2, 2), TM(3, 0), TM(3, 1), TM(3, 2) } },
    { "MOD 5-6", 6, { TM(4, 0), TM(4, 1), TM(4, 2), TM(5, 0), TM(5, 1), TM(5, 2) } },
    { "MOD 7-8", 6, { TM(6, 0), TM(6, 1), TM(6, 2), TM(7, 0), TM(7, 1), TM(7, 2) } },
};
#undef TL
#undef TM
/* ELASTICAT (docs/M0-AUDIT.md 103): Elasticat's values, a page to each part of its chain. A warp's own values are on
 * the page with its name; the ones a warp does not read are still there */
extern fd_param EL_PAR[];
#define EM(s, k) (EL_MOD0 + 3 * (s) + (k))
static const fd_page ELASTI_PAGE[] = {
    { "SOURCE", 8, { EL_MACH, EL_PITCH, EL_START, EL_END, EL_REV, EL_XFADE, EL_RSTART, EL_REND } },
    { "WARP", 8, { EL_MODE, EL_MACRO, EL_RATE, EL_STEPS, EL_FADE, EL_DIV, EL_RETURN, EL_PORTA } },
    { "GRAIN", 6, { EL_GSIZE, EL_GDENS, EL_GJIT, EL_GSPEED, EL_GSRAND, EL_GDIR } },
    { "CHOP", 6, { EL_CSTEPS, EL_CLEN, EL_CLOOP, EL_CATK, EL_CHOLD, EL_CREL } },
    { "SLICE", 6, { EL_SCOUNT, EL_SMODE, EL_SREV, EL_SSYNC, EL_SRATE, EL_POLY } },
    { "HARMONY", 7, { EL_H1, EL_H2, EL_H3, EL_OWIN, EL_OSRCH, EL_PWIN, EL_PDISP } },
    { "SPECTRAL", 8, { EL_WSIZE, EL_WCYCLE, EL_WRATE, EL_WDEPTH, EL_WSHAPE, EL_FREEZE, EL_BLUR, EL_FORMANT } },
    { "FILTER", 8, { EL_FMACH, EL_FTYPE, EL_CUT, EL_RES, EL_FDRIVE, EL_MORPH, EL_BAL, EL_FMIX } },
    { "F ENV", 8, { EL_FEMODE, EL_FATK, EL_FDEC, EL_FSUS, EL_FREL, EL_FHOLD, EL_FDEPTH, EL_FMM } },
    { "AMP", 8, { EL_EMODE, EL_ATK, EL_DEC, EL_SUS, EL_REL, EL_HOLD, EL_LEVEL, EL_PAN } },
    { "LFO", 8, { EL_L1WAVE, EL_L1MODE, EL_L1SPEED, EL_L1DEPTH, EL_L2WAVE, EL_L2MODE, EL_L2SPEED, EL_L2DEPTH } },
    { "MOD ENV", 6, { EL_MATK, EL_MDEC, EL_MSUS, EL_MREL, EL_MDEPTH, EL_VDEPTH } },
    { "MACRO", 4, { EL_M1, EL_M2, EL_M3, EL_M4 } },
    { "MOD 1-2", 6, { EM(0, 0), EM(0, 1), EM(0, 2), EM(1, 0), EM(1, 1), EM(1, 2) } },
    { "MOD 3-4", 6, { EM(2, 0), EM(2, 1), EM(2, 2), EM(3, 0), EM(3, 1), EM(3, 2) } },
    { "MOD 5-6", 6, { EM(4, 0), EM(4, 1), EM(4, 2), EM(5, 0), EM(5, 1), EM(5, 2) } },
    { "MOD 7-8", 6, { EM(6, 0), EM(6, 1), EM(6, 2), EM(7, 0), EM(7, 1), EM(7, 2) } },
    { "POOL", 1, { EL_SAMPLE } },                       /* which of its sixteen sounds it reads (docs/M0-AUDIT.md 110) */
};
#undef EM
static const fd_dev ELASTI_DEV = { "ELASTICAT", "Elasticat", EL_PAR, EL_NP, ELASTI_PAGE, 18, 1 };
static const fd_dev TONE_DEV = { "FM TONE", "F M Tone", TN_PAR, TN_NP, TONE_PAGE, 17, 1 };

static const fd_dev MULTI_DEV = { "MULTI", "Multisample player", MULTI_PAR, MU_NP, MULTI_PAGE, 1, 1 };
/* ZONES (docs/DEVICES-PLAN.md 4): the multisampler built by hand, MULTI's voices. Its zones are not values: they are
 * kept in the track (fd_track.zone) and changed with ZONE. Its own: MULTI's eight, its envelope whole, the filter's
 * envelope, glide and one LFO */
static const fd_param ZONES_PAR[ZN_NP] = {
    { MU_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { MU_TUNE, "Tune", "TUNE", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { MU_ATT, "Attack", "ATTACK", K_CONT, 1, 2000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },
    { MU_REL, "Release", "RELEASE", K_CONT, 5, 10000, 0.45f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { MU_CUT, "Filter Frequency", "CUTOFF", K_CONT, 60, 20000, 1, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { MU_RES, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { MU_VEL, "Velocity", "VELOCITY", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { MU_VOICES, "Voices", "VOICES", K_INT, 1, 16, 8, 0, 0, PIC_BAR, 0, 0 },
    { ZN_DEC, "Decay", "DECAY", K_CONT, 5, 10000, 0.6f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { ZN_SUS, "Sustain", "SUSTAIN", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { ZN_FENV, "Filter Envelope", "FILTER ENV", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_ENVAMT, L, 0 },
    { ZN_GLIDE, "Glide", "GLIDE", K_CONT, 1, 2000, 0, CV_EXP, U_MS, PIC_GLIDE, L, 0 },
    { ZN_LRATE, "L F O Rate", "LFO RATE", K_CONT, 0.1f, 20, 0.5f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { ZN_LPITCH, "L F O Pitch", "LFO PITCH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { ZN_LFILT, "L F O Filter", "LFO FILTER", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LCUT, L, 0 },
};
static const fd_page ZONES_PAGE[] = {
    { "SOUND", 8, { MU_LEVEL, MU_TUNE, MU_VEL, MU_VOICES, ZN_GLIDE, ZN_LRATE, ZN_LPITCH, ZN_LFILT } },
    { "FILTER", 3, { MU_CUT, MU_RES, ZN_FENV } },
    { "ENVELOPE", 4, { MU_ATT, ZN_DEC, ZN_SUS, MU_REL } },
};
static const fd_dev ZONES_DEV = { "ZONES", "Zones", ZONES_PAR, ZN_NP, ZONES_PAGE, 3, 1 };

/* JUNE (docs/DEVICES-PLAN.md 5.1): the six-voice DCO synth, thirty values. Its ranges are june.h's */
static const char *const JU_RANGEW[] = { "16'", "8'", "4'" };
static const char *const JU_BYW[] = { "LFO", "ENV", "MAN" };
static const char *const JU_HPFW[] = { "0", "1", "2", "3" };
static const char *const JU_VCAW[] = { "ENV", "GATE" };
static const char *const JU_CHW[] = { "OFF", "I", "II", "I+II" };
static const char *const JU_ASW[] = { "POLY 1", "POLY 2", "UNISON" };
static const char *const JU_OFFW[] = { "OFF" };
static const fd_param JU_PAR[JU_NP] = {
    { JU_LRATE, "L F O Rate", "RATE", K_CONT, JU_RATE_LO, JU_RATE_HI, 0.6472f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { JU_LDELAY, "L F O Delay", "DELAY", K_CONT, 0, JU_DELAY_HI, 0, CV_LIN, U_MS, PIC_LENGTH, L, 0 },
    { JU_RANGE, "Range", "RANGE", K_CHOICE, 0, 2, 1, 0, 0, PIC_OCTAVE, L, JU_RANGEW },
    { JU_DLFO, "Vibrato", "LFO", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { JU_PWM, "Pulse Width", "PWM", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PW, L, 0 },
    { JU_PWMBY, "Pulse Width By", "PWM BY", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, L, JU_BYW },
    { JU_PULSE, "Pulse", "PULSE", K_TOGGLE, 0, 1, 1, 0, 0, PIC_WAVE1, L, 0 },
    { JU_SAW, "Saw", "SAW", K_TOGGLE, 0, 1, 1, 0, 0, PIC_WAVE2, L, 0 },
    { JU_SUB, "Sub", "SUB", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SUB, L, 0 },
    { JU_NOISE, "Noise", "NOISE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_NOISE, L, 0 },
    { JU_HPF, "High Pass", "HPF", K_CHOICE, 0, 3, 1, 0, 0, PIC_FTYPE, L, JU_HPFW },
    { JU_FREQ, "Filter Frequency", "FREQ", K_CONT, JU_FREQ_LO, JU_FREQ_HI, 0.6299f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { JU_RES, "Filter Resonance", "RES", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { JU_FENV, "Filter Envelope", "ENV", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_ENVAMT, L, 0 },
    { JU_FLFO, "Filter L F O", "LFO", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LCUT, L, 0 },
    { JU_KEY, "Key Follow", "KEY", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_KEYTRK, L, 0 },
    { JU_VCABY, "Level By", "VCA BY", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, JU_VCAW },
    { JU_LEVEL, "Level", "LEVEL", K_CONT, -JU_LEVEL_DB, JU_LEVEL_DB, 0.5f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 },
    { JU_A, "Attack", "A", K_CONT, JU_A_LO, JU_A_HI, 0.1584f, CV_EXP, U_MS, PIC_AA, L, 0 },
    { JU_D, "Decay", "D", K_CONT, JU_A_LO, JU_DR_HI, 0.7235f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { JU_S, "Sustain", "S", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { JU_R, "Release", "R", K_CONT, JU_A_LO, JU_DR_HI, 0.5895f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { JU_CHORUS, "Chorus", "CHORUS", K_CHOICE, 0, 3, 1, 0, 0, PIC_MODE, L, JU_CHW },
    { JU_HISS, "Chorus Hiss", "HISS", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_NOISE, L, 0 },
    { JU_ASSIGN, "Assign", "ASSIGN", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, JU_ASW },
    { JU_PORTA, "Portamento", "PORTA", K_CONT, JU_PORTA_LO, JU_PORTA_HI, 0, CV_EXP, U_MS, PIC_GLIDE, L | PF_BOT, JU_OFFW },
    { JU_BEND, "Bend Range", "BEND", K_INT, 0, 12, 2, 0, U_SEMI, PIC_TUNE, L, 0 },
    { JU_BENDF, "Bend Filter", "BEND VCF", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { JU_MODLFO, "Mod Wheel Vibrato", "MOD LFO", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { JU_VEL, "Velocity", "VEL", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_VEL, L, 0 },        /* (30% as INIT: a little, docs/reviews/DECISIONS.md; every saved JUNE has its own) */
    { JU_FSTEP, "Filter Steps", "STEPS", K_TOGGLE, 0, 1, 0, 0, 0, PIC_CUTOFF, L, 0 },     /* (9.11: the cutoff and resonance in 128 places, heard as steps) */
};
static const fd_page JU_PAGE[] = {
    { "DCO", 8, { JU_RANGE, JU_PULSE, JU_SAW, JU_PWM, JU_PWMBY, JU_SUB, JU_NOISE, JU_DLFO } },
    { "FILTER", 7, { JU_FREQ, JU_RES, JU_FENV, JU_FLFO, JU_KEY, JU_HPF, JU_FSTEP } },
    { "ENV", 5, { JU_A, JU_D, JU_S, JU_R, JU_VCABY } },
    { "LFO", 2, { JU_LRATE, JU_LDELAY } },
    { "CHORUS", 2, { JU_CHORUS, JU_HISS } },
    { "PLAY", 7, { JU_ASSIGN, JU_PORTA, JU_BEND, JU_BENDF, JU_MODLFO, JU_VEL, JU_LEVEL } },
};
static const fd_dev JUNE_DEV = { "JUNE", "June", JU_PAR, JU_NP, JU_PAGE, 6, 0 };

/* QUARTET (docs/DEVICES-PLAN.md 5.2): four oscillators, paraphonic, semi-modular. Its ranges and points are quartet.h's;
 * a cable's source and target are choices of the points by name */
static const char *const QT_WAVEW[] = { "TRI", "SAW", "SQR", "NARROW" };
static const char *const QT_OCTW[] = { "32'", "16'", "8'", "4'", "2'" };
static const char *const QT_FMODEW[] = { "SERIES", "PARALLEL", "STEREO" };
static const char *const QT_MODEW[] = { "MONO", "DUO", "PARA" };
static const char *const QT_L1W[] = { "SINE", "SAW", "RAMP", "SQR", "STEPPED", "RANDOM" };
static const char *const QT_VCAW[] = { "AMP ENV", "SPLIT", "DRONE" };
static const char *const QT_AMODEW[] = { "ARP", "SEQ", "REC" };
static const char *const QT_ADIRW[] = { "ORD", "FW/BW", "RND" };
static const char *const QT_ADIVW[] = { "1/32", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 BAR" };
static const char *const QT_L1AW[] = { "1 & 3", "ALL", "2 & 4" };
static const fd_param QT_PAR[QT_NP] = {
    { QT_W1, "Oscillator 1 Wave", "WAVE 1", K_CHOICE, 0, 3, 1, 0, 0, PIC_QWAVE, L, QT_WAVEW },
    { QT_W2, "Oscillator 2 Wave", "WAVE 2", K_CHOICE, 0, 3, 1, 0, 0, PIC_QWAVE, L, QT_WAVEW },
    { QT_W3, "Oscillator 3 Wave", "WAVE 3", K_CHOICE, 0, 3, 1, 0, 0, PIC_QWAVE, L, QT_WAVEW },
    { QT_W4, "Oscillator 4 Wave", "WAVE 4", K_CHOICE, 0, 3, 1, 0, 0, PIC_QWAVE, L, QT_WAVEW },
    { QT_O1, "Oscillator 1 Octave", "OCT 1", K_CHOICE, 0, 4, 2, 0, 0, PIC_OCTAVE, L, QT_OCTW },
    { QT_O2, "Oscillator 2 Octave", "OCT 2", K_CHOICE, 0, 4, 2, 0, 0, PIC_OCTAVE, L, QT_OCTW },
    { QT_O3, "Oscillator 3 Octave", "OCT 3", K_CHOICE, 0, 4, 2, 0, 0, PIC_OCTAVE, L, QT_OCTW },
    { QT_O4, "Oscillator 4 Octave", "OCT 4", K_CHOICE, 0, 4, 2, 0, 0, PIC_OCTAVE, L, QT_OCTW },
    { QT_F2, "Oscillator 2 Fine", "FINE 2", K_CONT, -7, 7, 0.5f, CV_BI, U_SEMI, PIC_DETUNE, L, 0 },
    { QT_F3, "Oscillator 3 Fine", "FINE 3", K_CONT, -7, 7, 0.5f, CV_BI, U_SEMI, PIC_DETUNE, L, 0 },
    { QT_F4, "Oscillator 4 Fine", "FINE 4", K_CONT, -7, 7, 0.5f, CV_BI, U_SEMI, PIC_DETUNE, L, 0 },
    { QT_S2, "Oscillator 2 Sync", "SYNC 2", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, L, 0 },
    { QT_S3, "Oscillator 3 Sync", "SYNC 3", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, L, 0 },
    { QT_S4, "Oscillator 4 Sync", "SYNC 4", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, L, 0 },
    { QT_M1, "Mixer 1", "MIX 1", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { QT_M2, "Mixer 2", "MIX 2", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { QT_M3, "Mixer 3", "MIX 3", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { QT_M4, "Mixer 4", "MIX 4", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { QT_MN, "Mixer Noise", "NOISE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_NOISE, L, 0 },
    { QT_CUT, "Cutoff", "CUTOFF", K_CONT, QT_CUT_LO, QT_CUT_HI, 0.62f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { QT_RES, "Resonance", "RES", K_CONT, 0, 100, 0.15f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { QT_SPACE, "Filter Spacing", "SPACING", K_CONT, -3, 3, 0.5f, CV_BI, U_NUM, PIC_DETUNE, L, 0 },
    { QT_FMODE, "Filter Mode", "FILT MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_FTYPE, L, QT_FMODEW },
    { QT_FENV, "Filter Envelope", "ENV AMT", K_CONT, -100, 100, 0.7f, CV_BI, U_PCT, PIC_ENVAMT, L, 0 },
    { QT_KEY, "Key Follow", "KEY", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_KEYTRK, L, 0 },
    { QT_FA, "Filter Attack", "F ATTACK", K_CONT, QT_T_LO, QT_T_HI, 0.15f, CV_EXP, U_MS, PIC_FA, L, 0 },
    { QT_FD, "Filter Decay", "F DECAY", K_CONT, QT_T_LO, QT_T_HI, 0.6f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { QT_FS, "Filter Sustain", "F SUSTAIN", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { QT_FR, "Filter Release", "F RELEASE", K_CONT, QT_T_LO, QT_T_HI, 0.5f, CV_EXP, U_MS, PIC_FR, L, 0 },
    { QT_AA, "Amp Attack", "A ATTACK", K_CONT, QT_T_LO, QT_T_HI, 0.1f, CV_EXP, U_MS, PIC_AA, L, 0 },
    { QT_AD, "Amp Decay", "A DECAY", K_CONT, QT_T_LO, QT_T_HI, 0.6f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { QT_AS, "Amp Sustain", "A SUSTAIN", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { QT_AR, "Amp Release", "A RELEASE", K_CONT, QT_T_LO, QT_T_HI, 0.5f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { QT_SPLIT, "V C A Mode", "VCA MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, L, QT_VCAW },      /* (once SPLIT, off and on: AMP ENV and SPLIT, 9.17 #3) */
    { QT_L1RATE, "L F O 1 Rate", "LFO RATE", K_CONT, QT_L1_LO, QT_L1_HI, 0.45f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { QT_L1WAVE, "L F O 1 Wave", "LFO WAVE", K_CHOICE, 0, 5, 0, 0, 0, PIC_LWAVE, L, QT_L1W },      /* (the instrument's six: 7 December 2026) */
    { QT_L1PITCH, "L F O 1 to Pitch", "LFO PITCH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { QT_L1CUT, "L F O 1 to Cutoff", "LFO CUT", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LCUT, L, 0 },
    { QT_L2RATE, "L F O 2 Rate", "LFO2 RATE", K_CONT, QT_L2_LO, QT_L2_HI, 0.5f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { QT_DTIME, "Delay Time", "TIME", K_CONT, QT_DT_LO, QT_DT_HI, 0.6f, CV_EXP, U_MS, PIC_LENGTH, L, 0 },
    { QT_DSPACE, "Delay Spacing", "SPACING", K_CONT, -1, 1, 0.5f, CV_BI, U_NUM, PIC_DETUNE, L, 0 },
    { QT_DFB, "Delay Feedback", "FEEDBACK", K_CONT, 0, 100, 0.35f, CV_LIN, U_PCT, PIC_REPEAT, L, 0 },
    { QT_DMIX, "Delay Mix", "MIX", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_MIXLEVEL, L, 0 },
    { QT_DSYNC, "Delay Sync", "SYNC", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SNAP, L, 0 },
    { QT_MODE, "Mode", "MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, QT_MODEW },
    { QT_GLIDE, "Glide", "GLIDE", K_CONT, 0, QT_GLIDE_HI, 0, CV_LIN, U_MS, PIC_GLIDE, L, 0 },
    { QT_LEVEL, "Level", "LEVEL", K_CONT, -12, 12, 0.5f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 },
    { QT_AT1, "Attenuator 1", "ATTEN 1", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_AT2, "Attenuator 2", "ATTEN 2", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_AT3, "Attenuator 3", "ATTEN 3", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 0, "Cable 1 From", "FROM 1", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 1, "Cable 1 To", "TO 1", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 2, "Cable 1 Depth", "DEPTH 1", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 3, "Cable 2 From", "FROM 2", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 4, "Cable 2 To", "TO 2", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 5, "Cable 2 Depth", "DEPTH 2", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 6, "Cable 3 From", "FROM 3", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 7, "Cable 3 To", "TO 3", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 8, "Cable 3 Depth", "DEPTH 3", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 9, "Cable 4 From", "FROM 4", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 10, "Cable 4 To", "TO 4", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 11, "Cable 4 Depth", "DEPTH 4", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 12, "Cable 5 From", "FROM 5", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 13, "Cable 5 To", "TO 5", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 14, "Cable 5 Depth", "DEPTH 5", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 15, "Cable 6 From", "FROM 6", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 16, "Cable 6 To", "TO 6", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 17, "Cable 6 Depth", "DEPTH 6", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 18, "Cable 7 From", "FROM 7", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 19, "Cable 7 To", "TO 7", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 20, "Cable 7 Depth", "DEPTH 7", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 21, "Cable 8 From", "FROM 8", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 22, "Cable 8 To", "TO 8", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 23, "Cable 8 Depth", "DEPTH 8", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 24, "Cable 9 From", "FROM 9", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 25, "Cable 9 To", "TO 9", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 26, "Cable 9 Depth", "DEPTH 9", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 27, "Cable 10 From", "FROM 10", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 28, "Cable 10 To", "TO 10", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 29, "Cable 10 Depth", "DEPTH 10", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 30, "Cable 11 From", "FROM 11", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 31, "Cable 11 To", "TO 11", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 32, "Cable 11 Depth", "DEPTH 11", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 33, "Cable 12 From", "FROM 12", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 34, "Cable 12 To", "TO 12", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 35, "Cable 12 Depth", "DEPTH 12", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 36, "Cable 13 From", "FROM 13", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 37, "Cable 13 To", "TO 13", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 38, "Cable 13 Depth", "DEPTH 13", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 39, "Cable 14 From", "FROM 14", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 40, "Cable 14 To", "TO 14", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 41, "Cable 14 Depth", "DEPTH 14", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 42, "Cable 15 From", "FROM 15", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 43, "Cable 15 To", "TO 15", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 44, "Cable 15 Depth", "DEPTH 15", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_C0 + 45, "Cable 16 From", "FROM 16", K_CHOICE, 0, QO_N - 1, 0, 0, 0, PIC_RT_OUT, 0, QT_OUT_NAME },
    { QT_C0 + 46, "Cable 16 To", "TO 16", K_CHOICE, 0, QI_N - 1, 0, 0, 0, PIC_RT_IN, 0, QT_IN_NAME },
    { QT_C0 + 47, "Cable 16 Depth", "DEPTH 16", K_CONT, -100, 100, 1, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { QT_RES2, "Resonance 2", "RES 2", K_CONT, 0, 100, 0.15f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { QT_MTRIG, "Multi Trigger", "MULTI TRIG", K_TOGGLE, 0, 1, 1, 0, 0, PIC_MODE, L, 0 },
    { QT_PPONG, "Ping Pong", "PING PONG", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, L, 0 },
    { QT_SYNCEN, "Sync Enable", "SYNC ON", K_TOGGLE, 0, 1, 1, 0, 0, PIC_MODE, L, 0 },
    { QT_L1PW, "L F O 1 to Pulse Width", "PULSE W", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_PW, L, 0 },
    { QT_FINE, "Fine Tune", "FINE TUNE", K_CONT, -100, 100, 0.5f, CV_BI, U_CENT, PIC_DETUNE, L, 0 },
    { QT_PLAY, "Arp Seq Play", "PLAY", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, 0, 0 },
    { QT_HOLD, "Hold", "HOLD", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, 0, 0 },
    { QT_ARATE, "Arp Seq Rate", "RATE / DIV", K_CHOICE, 0, 7, 1, 0, 0, PIC_SPEED, L, QT_ADIVW },
    { QT_AMODE, "Arp Seq Mode", "MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, QT_AMODEW },
    { QT_ADIR, "Direction", "DIRECTION", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, L, QT_ADIRW },
    { QT_AOCT, "Octaves Or Bank", "OCT / BANK", K_INT, 1, 3, 1, 0, 0, PIC_OCTAVE, L, 0 },
    { QT_ASEQ, "Sequence", "SEQUENCE", K_INT, 1, 4, 1, 0, 0, PIC_MODE, L, 0 },
    { QT_L1ASGN, "L F O 1 Pitch Assign", "PITCH TO", K_CHOICE, 0, 2, 1, 0, 0, PIC_MODE, L, QT_L1AW },
};
static const fd_page QT_PAGE[] = {
    { "OSC", 8, { QT_W1, QT_W2, QT_W3, QT_W4, QT_O1, QT_O2, QT_O3, QT_O4 } },
    { "TUNE", 8, { QT_F2, QT_F3, QT_F4, QT_S2, QT_S3, QT_S4, QT_GLIDE, QT_FINE } },
    { "MIX", 8, { QT_M1, QT_M2, QT_M3, QT_M4, QT_MN, QT_MODE, QT_LEVEL, QT_MTRIG } },
    { "FILTER", 8, { QT_CUT, QT_RES, QT_SPACE, QT_FMODE, QT_FENV, QT_KEY, QT_SPLIT, QT_RES2 } },
    { "ENVS", 8, { QT_FA, QT_FD, QT_FS, QT_FR, QT_AA, QT_AD, QT_AS, QT_AR } },
    { "LFO", 7, { QT_L1RATE, QT_L1WAVE, QT_L1PITCH, QT_L1ASGN, QT_L1CUT, QT_L1PW, QT_L2RATE } },
    { "DELAY", 6, { QT_DTIME, QT_DSPACE, QT_DFB, QT_DMIX, QT_DSYNC, QT_PPONG } },
    { "ATTEN", 4, { QT_AT1, QT_AT2, QT_AT3, QT_SYNCEN } },
    { "ARP SEQ", 7, { QT_PLAY, QT_AMODE, QT_ADIR, QT_AOCT, QT_ASEQ, QT_ARATE, QT_HOLD } },
    { "PATCH", 8, { QT_C0 + 2, QT_C0 + 5, QT_C0 + 8, QT_C0 + 11, QT_C0 + 14, QT_C0 + 17, QT_C0 + 20, QT_C0 + 23 } },
};
static const fd_dev QUARTET_DEV = { "QUARTET", "Quartet", QT_PAR, QT_NP, QT_PAGE, 10, 0 };

/* WAVES (docs/DEVICES-PLAN.md 5.3): two wavetable oscillators, a sub, two filters. Its ranges, tables and matrix are waves.h's */
static const char *const WV_WARPW[] = { "NONE", "BEND", "MIRROR", "SYNC", "FOLD", "PWM", "FM" };
static const char *const WV_FTYPEW[] = { "LOW", "BAND", "HIGH", "NOTCH", "COMB" };
static const char *const WV_SLOPEW[] = { "12 DB", "24 DB" };
static const char *const WV_ROUTEW[] = { "SERIES", "PARALLEL" };
static const char *const WV_SUBW[] = { "SINE", "TRI", "SQUARE" };
static const char *const WV_SOCTW[] = { "-1 OCT", "-2 OCT" };
static const char *const WV_LWAVEW[] = { "SINE", "TRI", "SAW", "SQUARE", "S&H" };
static const char *const WV_LKEYW[] = { "FREE", "KEY" };
static const char *const WV_MODEW[] = { "POLY", "MONO", "LEGATO" };
static const char *const WV_OFFW[] = { "OFF" };
static const char *const WV_TCUTW[] = { "FRAMES", "CYCLES" };
static const fd_param WV_PAR[WV_NP] = {
    { WV_A(WV_TAB), "Oscillator A Table", "TABLE A", K_CHOICE, 0, WV_NTAB - 1, 0, 0, 0, PIC_WCYCA, L, WV_TAB_NAME },
    { WV_A(WV_POS), "Oscillator A Position", "POS A", K_CONT, 0, 100, 0.67f, CV_LIN, U_PCT, PIC_WCYCA, L, 0 },
    { WV_A(WV_WARP), "Oscillator A Warp", "WARP A", K_CHOICE, 0, WW_N - 1, 0, 0, 0, PIC_MODE, L, WV_WARPW },
    { WV_A(WV_AMT), "Oscillator A Warp Amount", "AMOUNT A", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_A(WV_OCT), "Oscillator A Octave", "OCT A", K_INT, -3, 3, 0, 0, 0, PIC_OCTAVE, L, 0 },
    { WV_A(WV_SEMI), "Oscillator A Semitone", "SEMI A", K_INT, -12, 12, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { WV_A(WV_FINE), "Oscillator A Fine", "FINE A", K_CONT, -100, 100, 0.5f, CV_BI, U_CENT, PIC_DETUNE, L, 0 },
    { WV_A(WV_UNI), "Oscillator A Unison", "UNISON A", K_INT, 1, 5, 1, 0, 0, PIC_AMOUNT, L, 0 },
    { WV_A(WV_DET), "Oscillator A Detune", "DETUNE A", K_CONT, 0, 100, 0.25f, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    { WV_A(WV_SPREAD), "Oscillator A Spread", "SPREAD A", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { WV_A(WV_OLEVEL), "Oscillator A Level", "LEVEL A", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_MIXLEVEL, L, 0 },
    { WV_A(WV_OPAN), "Oscillator A Pan", "PAN A", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },
    { WV_B(WV_TAB), "Oscillator B Table", "TABLE B", K_CHOICE, 0, WV_NTAB - 1, 0, 0, 0, PIC_WCYCB, L, WV_TAB_NAME },
    { WV_B(WV_POS), "Oscillator B Position", "POS B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_WCYCB, L, 0 },
    { WV_B(WV_WARP), "Oscillator B Warp", "WARP B", K_CHOICE, 0, WW_N - 1, 0, 0, 0, PIC_MODE, L, WV_WARPW },
    { WV_B(WV_AMT), "Oscillator B Warp Amount", "AMOUNT B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_B(WV_OCT), "Oscillator B Octave", "OCT B", K_INT, -3, 3, 0, 0, 0, PIC_OCTAVE, L, 0 },
    { WV_B(WV_SEMI), "Oscillator B Semitone", "SEMI B", K_INT, -12, 12, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { WV_B(WV_FINE), "Oscillator B Fine", "FINE B", K_CONT, -100, 100, 0.5f, CV_BI, U_CENT, PIC_DETUNE, L, 0 },
    { WV_B(WV_UNI), "Oscillator B Unison", "UNISON B", K_INT, 1, 5, 1, 0, 0, PIC_AMOUNT, L, 0 },
    { WV_B(WV_DET), "Oscillator B Detune", "DETUNE B", K_CONT, 0, 100, 0.25f, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    { WV_B(WV_SPREAD), "Oscillator B Spread", "SPREAD B", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { WV_B(WV_OLEVEL), "Oscillator B Level", "LEVEL B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_MIXLEVEL, L, 0 },
    { WV_B(WV_OPAN), "Oscillator B Pan", "PAN B", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },
    { WV_SWAVE, "Sub Wave", "SUB WAVE", K_CHOICE, 0, 2, 0, 0, 0, PIC_LWAVE, L, WV_SUBW },
    { WV_SOCT, "Sub Octave", "SUB OCT", K_CHOICE, 0, 1, 0, 0, 0, PIC_OCTAVE, L, WV_SOCTW },
    { WV_SLEVEL, "Sub Level", "SUB LEVEL", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SUB, L, 0 },
    { WV_F1TYPE, "Filter 1 Type", "TYPE 1", K_CHOICE, 0, WF_N - 1, 0, 0, 0, PIC_WFTYPE, L, WV_FTYPEW },
    { WV_F1SLOPE, "Filter 1 Slope", "SLOPE 1", K_CHOICE, 0, 1, 0, 0, 0, PIC_WSLOPE, L, WV_SLOPEW },
    { WV_F1CUT, "Filter 1 Cutoff", "CUTOFF 1", K_CONT, WV_CUT_LO, WV_CUT_HI, 0.9f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { WV_F1RES, "Filter 1 Resonance", "RES 1", K_CONT, 0, 100, 0.1f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { WV_F1DRIVE, "Filter 1 Drive", "DRIVE 1", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { WV_F2TYPE, "Filter 2 Type", "TYPE 2", K_CHOICE, 0, WF_N - 1, 0, 0, 0, PIC_WFTYPE, L, WV_FTYPEW },
    { WV_F2SLOPE, "Filter 2 Slope", "SLOPE 2", K_CHOICE, 0, 1, 0, 0, 0, PIC_WSLOPE, L, WV_SLOPEW },
    { WV_F2CUT, "Filter 2 Cutoff", "CUTOFF 2", K_CONT, WV_CUT_LO, WV_CUT_HI, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { WV_F2RES, "Filter 2 Resonance", "RES 2", K_CONT, 0, 100, 0.1f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { WV_F2DRIVE, "Filter 2 Drive", "DRIVE 2", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { WV_ROUTE, "Filter Routing", "ROUTING", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, L, WV_ROUTEW },
    { WV_ASH, "Oscillator A to Filter 2", "A TO F2", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { WV_BSH, "Oscillator B to Filter 2", "B TO F2", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { WV_SSH, "Sub to Filter 2", "SUB TO F2", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { WV_KEY, "Key Follow", "KEY", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_KEYTRK, L, 0 },
    { WV_E1A, "Envelope 1 Attack", "ATTACK 1", K_CONT, WV_T_LO, WV_A_HI, 0.175f, CV_EXP, U_MS, PIC_AA, L, 0 },
    { WV_E1D, "Envelope 1 Decay", "DECAY 1", K_CONT, WV_T_LO, WV_DR_HI, 0.646f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { WV_E1S, "Envelope 1 Sustain", "SUSTAIN 1", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { WV_E1R, "Envelope 1 Release", "RELEASE 1", K_CONT, WV_T_LO, WV_DR_HI, 0.576f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { WV_E2A, "Envelope 2 Attack", "ATTACK 2", K_CONT, WV_T_LO, WV_A_HI, 0.175f, CV_EXP, U_MS, PIC_FA, L, 0 },
    { WV_E2D, "Envelope 2 Decay", "DECAY 2", K_CONT, WV_T_LO, WV_DR_HI, 0.6f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { WV_E2S, "Envelope 2 Sustain", "SUSTAIN 2", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { WV_E2R, "Envelope 2 Release", "RELEASE 2", K_CONT, WV_T_LO, WV_DR_HI, 0.55f, CV_EXP, U_MS, PIC_FR, L, 0 },
    { WV_E3A, "Envelope 3 Attack", "ATTACK 3", K_CONT, WV_T_LO, WV_A_HI, 0.175f, CV_EXP, U_MS, PIC_FA, L, 0 },
    { WV_E3D, "Envelope 3 Decay", "DECAY 3", K_CONT, WV_T_LO, WV_DR_HI, 0.6f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { WV_E3S, "Envelope 3 Sustain", "SUSTAIN 3", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { WV_E3R, "Envelope 3 Release", "RELEASE 3", K_CONT, WV_T_LO, WV_DR_HI, 0.55f, CV_EXP, U_MS, PIC_FR, L, 0 },
    { WV_L1WAVE, "L F O 1 Wave", "LFO1 WAVE", K_CHOICE, 0, WL_N - 1, 0, 0, 0, PIC_WLWAVE, L, WV_LWAVEW },
    { WV_L1RATE, "L F O 1 Rate", "LFO1 RATE", K_CONT, WV_LR_LO, WV_LR_HI, 0.552f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { WV_L1KEY, "L F O 1 Start", "LFO1 KEY", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, WV_LKEYW },
    { WV_L2WAVE, "L F O 2 Wave", "LFO2 WAVE", K_CHOICE, 0, WL_N - 1, 1, 0, 0, PIC_WLWAVE, L, WV_LWAVEW },
    { WV_L2RATE, "L F O 2 Rate", "LFO2 RATE", K_CONT, WV_LR_LO, WV_LR_HI, 0.4f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { WV_L2KEY, "L F O 2 Start", "LFO2 KEY", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, WV_LKEYW },
    { WV_MODE, "Mode", "MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, WV_MODEW },
    { WV_GLIDE, "Glide", "GLIDE", K_CONT, WV_GLIDE_LO, WV_GLIDE_HI, 0, CV_EXP, U_MS, PIC_GLIDE, L | PF_BOT, WV_OFFW },
    { WV_LEVEL, "Level", "LEVEL", K_CONT, -12, 12, 0.5f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 },
    { WV_VEL, "Velocity", "VEL", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { WV_TCUT, "Table Cut", "TABLE CUT", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, WV_TCUTW },
    { WV_M0 + 0, "Matrix 1 Source", "SOURCE 1", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 1, "Matrix 1 Target", "TARGET 1", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 2, "Matrix 1 Depth", "DEPTH 1", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 3, "Matrix 2 Source", "SOURCE 2", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 4, "Matrix 2 Target", "TARGET 2", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 5, "Matrix 2 Depth", "DEPTH 2", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 6, "Matrix 3 Source", "SOURCE 3", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 7, "Matrix 3 Target", "TARGET 3", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 8, "Matrix 3 Depth", "DEPTH 3", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 9, "Matrix 4 Source", "SOURCE 4", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 10, "Matrix 4 Target", "TARGET 4", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 11, "Matrix 4 Depth", "DEPTH 4", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 12, "Matrix 5 Source", "SOURCE 5", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 13, "Matrix 5 Target", "TARGET 5", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 14, "Matrix 5 Depth", "DEPTH 5", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 15, "Matrix 6 Source", "SOURCE 6", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 16, "Matrix 6 Target", "TARGET 6", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 17, "Matrix 6 Depth", "DEPTH 6", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 18, "Matrix 7 Source", "SOURCE 7", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 19, "Matrix 7 Target", "TARGET 7", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 20, "Matrix 7 Depth", "DEPTH 7", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
    { WV_M0 + 21, "Matrix 8 Source", "SOURCE 8", K_CHOICE, 0, WM_SN - 1, 0, 0, 0, PIC_RT_OUT, 0, WV_SRC_NAME },
    { WV_M0 + 22, "Matrix 8 Target", "TARGET 8", K_CHOICE, 0, WT_TN - 1, 0, 0, 0, PIC_RT_IN, 0, WV_DST_NAME },
    { WV_M0 + 23, "Matrix 8 Depth", "DEPTH 8", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_AMOUNT, L, 0 },
};
#define WM(k, j) (WV_M0 + 3 * (k) + (j))
static const fd_page WV_PAGE[] = {
    { "OSC A", 8, { WV_A(WV_TAB), WV_A(WV_POS), WV_A(WV_WARP), WV_A(WV_AMT), WV_A(WV_OCT), WV_A(WV_SEMI), WV_A(WV_FINE), WV_A(WV_OLEVEL) } },
    { "OSC B", 8, { WV_B(WV_TAB), WV_B(WV_POS), WV_B(WV_WARP), WV_B(WV_AMT), WV_B(WV_OCT), WV_B(WV_SEMI), WV_B(WV_FINE), WV_B(WV_OLEVEL) } },
    { "UNISON", 8, { WV_A(WV_UNI), WV_A(WV_DET), WV_A(WV_SPREAD), WV_A(WV_OPAN), WV_B(WV_UNI), WV_B(WV_DET), WV_B(WV_SPREAD), WV_B(WV_OPAN) } },
    { "SUB + MIX", 8, { WV_SWAVE, WV_SOCT, WV_SLEVEL, WV_MODE, WV_GLIDE, WV_VEL, WV_LEVEL, WV_TCUT } },
    { "FILTER 1", 6, { WV_F1TYPE, WV_F1SLOPE, WV_F1CUT, WV_F1RES, WV_F1DRIVE, WV_KEY } },
    { "FILTER 2", 8, { WV_F2TYPE, WV_F2SLOPE, WV_F2CUT, WV_F2RES, WV_F2DRIVE, WV_ROUTE, WV_ASH, WV_BSH } },
    { "ENVS 1-2", 8, { WV_E1A, WV_E1D, WV_E1S, WV_E1R, WV_E2A, WV_E2D, WV_E2S, WV_E2R } },
    { "ENV 3", 5, { WV_E3A, WV_E3D, WV_E3S, WV_E3R, WV_SSH } },
    { "LFOS", 6, { WV_L1WAVE, WV_L1RATE, WV_L1KEY, WV_L2WAVE, WV_L2RATE, WV_L2KEY } },
    { "MATRIX 1-2", 6, { WM(0, 0), WM(0, 1), WM(0, 2), WM(1, 0), WM(1, 1), WM(1, 2) } },
    { "MATRIX 3-4", 6, { WM(2, 0), WM(2, 1), WM(2, 2), WM(3, 0), WM(3, 1), WM(3, 2) } },
    { "MATRIX 5-6", 6, { WM(4, 0), WM(4, 1), WM(4, 2), WM(5, 0), WM(5, 1), WM(5, 2) } },
    { "MATRIX 7-8", 6, { WM(6, 0), WM(6, 1), WM(6, 2), WM(7, 0), WM(7, 1), WM(7, 2) } },
};
#undef WM
static const fd_dev WAVES_DEV = { "WAVES", "Waves", WV_PAR, WV_NP, WV_PAGE, 13, 0 };
/* STRUM (docs/DEVICES-PLAN.md 5.4): six strings, a body and an amp. Its tunings, chords and shapes are strum.h's */
static const char *const ST_BODYW[] = { "WOOD", "STEEL", "BOX" };
static const char *const ST_AMPW[] = { "OFF", "ON" };
static const char *const ST_DIRW[] = { "DOWN", "UP", "ALTERNATE" };
static const char *const ST_STRINGW[] = { "NEAREST", "STRING 1", "STRING 2", "STRING 3", "STRING 4", "STRING 5", "STRING 6" };
static const char *const ST_FORCEW[] = { "VEL", "PRESS" };
static const fd_param ST_PAR[ST_NP] = {
    { ST_TUNING, "Tuning", "TUNING", K_CHOICE, 0, STT_N - 1, 0, 0, 0, PIC_STUNE, L, ST_TUNING_NAME },
    { ST_CAPO, "Capo", "CAPO", K_INT, 0, 12, 0, 0, 0, PIC_SCAPO, L, 0 },
    { ST_DECAY, "String Decay", "DECAY", K_CONT, 300, 20000, 0.55f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { ST_DAMP, "Damping", "DAMPING", K_CONT, 0, 100, 0.35f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { ST_STIFF, "Stiffness", "STIFFNESS", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    { ST_PPOS, "Pick Position", "PICK POS", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_SPICK, L, 0 },
    { ST_PHARD, "Pick Hardness", "HARDNESS", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { ST_SYMP, "Sympathy", "SYMPATHY", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_AMOUNT, L, 0 },
    { ST_BODY, "Body", "BODY", K_CHOICE, 0, STB_N - 1, 0, 0, 0, PIC_MODE, L, ST_BODYW },
    { ST_SIZE, "Body Size", "SIZE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_AMOUNT, L, 0 },
    { ST_BODYMIX, "Body Mix", "BODY MIX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { ST_AMP, "Amp", "AMP", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, ST_AMPW },
    { ST_DRIVE, "Amp Drive", "DRIVE", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { ST_STIME, "Strum Time", "STRUM TIME", K_CONT, 0, 200, 0.2f, CV_LIN, U_MS, PIC_SPEED, L, 0 },
    { ST_DIR, "Strum Direction", "DIRECTION", K_CHOICE, 0, 2, 0, 0, 0, PIC_DIR, L, ST_DIRW },
    { ST_HUMAN, "Human", "HUMAN", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_FEEL, L, 0 },
    { ST_CHORD, "Chord", "CHORD", K_CHOICE, 0, ST_NCHORD - 1, 0, 0, 0, PIC_SCHORD, L, ST_CHORD_NAME },
    { ST_HAND, "Hand Position", "HAND", K_INT, 0, 12, 0, 0, 0, PIC_SHAND, L, 0 },
    { ST_STRING, "String", "STRING", K_CHOICE, 0, ST_NS, 0, 0, 0, PIC_SSTRING, L, ST_STRINGW },
    { ST_VEL, "Velocity", "VELOCITY", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { ST_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { ST_OWN0, "Own Tuning String 1", "OWN 1", K_CHOICE, 0, 60, 16, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_OWN0 + 1, "Own Tuning String 2", "OWN 2", K_CHOICE, 0, 60, 21, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_OWN0 + 2, "Own Tuning String 3", "OWN 3", K_CHOICE, 0, 60, 26, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_OWN0 + 3, "Own Tuning String 4", "OWN 4", K_CHOICE, 0, 60, 31, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_OWN0 + 4, "Own Tuning String 5", "OWN 5", K_CHOICE, 0, 60, 35, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_OWN0 + 5, "Own Tuning String 6", "OWN 6", K_CHOICE, 0, 60, 40, 0, 0, PIC_TUNE, L, ST_OWN_NAME },
    { ST_FORCE, "Force By", "FORCE BY", K_CHOICE, 0, 1, 0, 0, 0, PIC_VEL, L, ST_FORCEW },
};
static const fd_page ST_PAGE[] = {
    { "STRINGS", 8, { ST_TUNING, ST_CAPO, ST_CHORD, ST_HAND, ST_DECAY, ST_DAMP, ST_STIFF, ST_LEVEL } },
    { "PICK", 8, { ST_PPOS, ST_PHARD, ST_VEL, ST_STRING, ST_STIME, ST_DIR, ST_HUMAN, ST_FORCE } },
    { "BODY", 6, { ST_SYMP, ST_BODY, ST_SIZE, ST_BODYMIX, ST_AMP, ST_DRIVE } },
    { "OWN TUNING", 6, { ST_OWN0, ST_OWN0 + 1, ST_OWN0 + 2, ST_OWN0 + 3, ST_OWN0 + 4, ST_OWN0 + 5 } },
};
static const fd_dev STRUM_DEV = { "STRUM", "Strum", ST_PAR, ST_NP, ST_PAGE, 4, 1 };     /* (its front item: the strings, ringing, and the chord) */
/* BRACKISH (docs/M0-AUDIT.md 750, 751): eight tanks of water. Its values, their words and its pages are the approved mockup's,
 * in brackish_tab.h */
#define BK_TAB_VALUES
#include "brackish_tab.h"
static const fd_dev BRACKISH_DEV = { "BRACKISH", "Brackish", BK_PAR, BK_NP, BK_PAGE, 5, 0 };
/* BAD RECEPTION (docs/M0-AUDIT.md 808): a radio whose stations are the song's tracks. Its tables too are the approved mockup's */
#define RX_TAB_VALUES
#include "badrec_tab.h"
static const fd_dev BADREC_DEV = { "BAD RECEPTION", "Bad Reception", RX_PAR, RX_NP, RX_PAGE, 3, 0 };
/* EVIL GENIUS (docs/DEVICES-PLAN.md 5.5): a whole SID chip a voice, with three PAL modulators. Its lists are evil.h's */
static const char *const EV_OFFONW[] = { "OFF", "ON" };
static const char *const EV_CHIPW[] = { "6581", "8580" };
static const char *const EV_VMODEW[] = { "POLY", "MONO" };
static const char *const EV_GLIDEW[] = { "ALL", "LEGATO" };
static const char *const EV_PORTAW[] = { "OFF" };
#define EVPAL(k, n, w, to)                                                                                                  \
    { EV_PAL(k, EVP_WAVE), "PAL " n " Wave", "WAVE", K_CHOICE, 0, EVW_N - 1, w, 0, 0, PIC_EVPAL1 + (k), L, EV_WAVE_NAME },        \
    { EV_PAL(k, EVP_TO), "PAL " n " To", "TO", K_CHOICE, 0, EVT_N - 1, to, 0, 0, PIC_EVPAL1 + (k), L, EV_TO_NAME },              \
    { EV_PAL(k, EVP_SPEED), "PAL " n " Speed", "SPEED", K_CHOICE, 0, EVS_N - 1, 0, 0, 0, PIC_EVPAL1 + (k), L, EV_SPEED_NAME },     \
    { EV_PAL(k, EVP_DEPTH), "PAL " n " Depth", "DEPTH", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_EVPAL1 + (k), L, 0 },         \
    { EV_PAL(k, EVP_PHASE), "PAL " n " Phase", "PHASE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_EVPAL1 + (k), L, 0 },               \
    { EV_PAL(k, EVP_FADE), "PAL " n " Fade", "FADE", K_CONT, -5000, 5000, 0.5f, CV_BI, U_FADE, PIC_EVPAL1 + (k), L, 0 },         \
    { EV_PAL(k, EVP_TRIG), "PAL " n " Trigger", "TRIG", K_CHOICE, 0, EVG_N - 1, EVG_NOTE, 0, 0, PIC_EVPAL1 + (k), L, EV_TRIG_NAME }
#define EVOSC(k, n, w)                                                                                                      \
    { EV_OSC(k, EVO_WAVE), "Oscillator " n " Wave", "WAVE", K_CHOICE, 0, EVOW_N - 1, w, 0, 0, PIC_EVOWAVE, L, EV_OWAVE_NAME }, \
    { EV_OSC(k, EVO_COARSE), "Oscillator " n " Coarse", "COARSE", K_INT, -24, 24, 0, 0, U_SEMI, PIC_OCTAVE, L, 0 },        \
    { EV_OSC(k, EVO_FINE), "Oscillator " n " Fine", "FINE", K_CONT, -100, 100, 0.5f, CV_BI, U_CENT, PIC_DETUNE, L, 0 },    \
    { EV_OSC(k, EVO_WIDTH), "Oscillator " n " Width", "WIDTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PW, L, 0 },        \
    { EV_OSC(k, EVO_MOD), "Oscillator " n " Sync and Ring", "MOD", K_CHOICE, 0, 3, 0, 0, 0, PIC_EVOMOD, L, EV_OMOD_NAME }
#define EVENV(k, n)                                                                                                         \
    { EV_ENV(k, EVE_A), "Envelope " n " Attack", "ATTACK", K_INT, 0, 15, 0, 0, 0, PIC_AA, L, 0 },                         \
    { EV_ENV(k, EVE_D), "Envelope " n " Decay", "DECAY", K_INT, 0, 15, 8, 0, 0, PIC_AD, L, 0 },                           \
    { EV_ENV(k, EVE_S), "Envelope " n " Sustain", "SUSTAIN", K_INT, 0, 15, 12, 0, 0, PIC_AS, L, 0 },                      \
    { EV_ENV(k, EVE_R), "Envelope " n " Release", "RELEASE", K_INT, 0, 15, 5, 0, 0, PIC_AR, L, 0 }
static const fd_param EV_PAR[EV_NP] = {
    { EV_CLOCK, "PAL Clock", "CLOCK", K_CHOICE, 0, EVC_N - 1, 0, 0, 0, PIC_SPEED, 0, EV_CLOCK_NAME },
    EVPAL(0, "1", EVW_TRI, EVT_PITCH), EVPAL(1, "2", EVW_TRI, EVT_WALL), EVPAL(2, "3", EVW_MAJ, EVT_PITCH),
    EVOSC(0, "1", EVOW_PUL), EVOSC(1, "2", EVOW_OFF), EVOSC(2, "3", EVOW_OFF),
    { EV_DETUNE, "Oscillator Detune", "DETUNE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    EVENV(0, "1"), EVENV(1, "2"), EVENV(2, "3"),
    { EV_LINK2, "Envelope 2 Link", "LINK", K_CHOICE, 0, 1, 1, 0, 0, PIC_EVLINK, L, EV_OFFONW },
    { EV_LINK3, "Envelope 3 Link", "LINK", K_CHOICE, 0, 1, 1, 0, 0, PIC_EVLINK, L, EV_OFFONW },
    { EV_RESTART, "Hard Restart", "RESTART", K_INT, 0, 127, 2, 0, U_MS, PIC_EVHR, L, 0 },      /* 2 ms, as the firmware rests it (review F6) */
    { EV_FREQ, "Filter Frequency", "FREQ", K_INT, 0, 2047, 2047, 0, 0, PIC_CUTOFF, L, 0 },
    { EV_RES, "Filter Resonance", "RES", K_INT, 0, 15, 0, 0, 0, PIC_RES, L, 0 },
    { EV_MODE, "Filter Mode", "MODE", K_CHOICE, 0, 7, 0, 0, 0, PIC_EVMODE, L, EV_MODE_NAME },
    { EV_IN, "Filter In", "IN", K_CHOICE, 0, 7, 7, 0, 0, PIC_EVIN, L, EV_IN_NAME },
    { EV_FENV, "Filter Envelope", "ENV", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_ENVAMT, L, 0 },
    { EV_KEY, "Filter Key Tracking", "KEY", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_KEYTRK, L, 0 },
    { EV_FA, "Filter Envelope Attack", "F ATTACK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_FA, L, 0 },
    { EV_FD, "Filter Envelope Decay", "F DECAY", K_CONT, 0, 100, 0.315f, CV_LIN, U_PCT, PIC_FD, L, 0 },
    { EV_FS, "Filter Envelope Sustain", "F SUSTAIN", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_FS, L, 0 },
    { EV_FR, "Filter Envelope Release", "F RELEASE", K_CONT, 0, 100, 0.315f, CV_LIN, U_PCT, PIC_FR, L, 0 },
    { EV_CHIP, "Chip", "CHIP", K_CHOICE, 0, 1, 0, 0, 0, PIC_EVCHIP, L, EV_CHIPW },
    { EV_VMODE, "Voice Mode", "MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_EVVMODE, 0, EV_VMODEW },
    { EV_UNISON, "Unison", "UNISON", K_INT, 1, EV_NV, 1, 0, 0, PIC_EVUNI, 0, 0 },
    { EV_UDET, "Unison Detune", "DETUNE", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    { EV_SPREAD, "Unison Spread", "SPREAD", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { EV_PORTA, "Portamento", "PORTA", K_CONT, 5, 5000, 0, CV_EXP, U_MS, PIC_GLIDE, L | PF_BOT, EV_PORTAW },
    { EV_GLIDE, "Glide", "GLIDE", K_CHOICE, 0, 1, 0, 0, 0, PIC_GLIDE, L, EV_GLIDEW },
    { EV_VEL, "Velocity", "VELOCITY", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_VEL, L, 0 },
    { EV_LEVEL, "Level", "LEVEL", K_CONT, -24, 12, 0.6667f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 },
};
#undef EVPAL
#undef EVOSC
#undef EVENV
#define EVPP(k) { EV_CLOCK, EV_PAL(k, EVP_WAVE), EV_PAL(k, EVP_TO), EV_PAL(k, EVP_SPEED), EV_PAL(k, EVP_DEPTH), EV_PAL(k, EVP_PHASE), EV_PAL(k, EVP_FADE), EV_PAL(k, EVP_TRIG) }
#define EVOP(k) { EV_OSC(k, EVO_WAVE), EV_OSC(k, EVO_COARSE), EV_OSC(k, EVO_FINE), EV_OSC(k, EVO_WIDTH), EV_OSC(k, EVO_MOD), EV_DETUNE }
static const fd_page EV_PAGE[] = {
    { "PAL 1", 8, EVPP(0) }, { "PAL 2", 8, EVPP(1) }, { "PAL 3", 8, EVPP(2) },
    { "OSC 1", 6, EVOP(0) }, { "OSC 2", 6, EVOP(1) }, { "OSC 3", 6, EVOP(2) },
    { "FILTER", 7, { EV_FREQ, EV_RES, EV_MODE, EV_IN, EV_FENV, EV_KEY, EV_CHIP } },
    { "ENV 1", 5, { EV_ENV(0, EVE_A), EV_ENV(0, EVE_D), EV_ENV(0, EVE_S), EV_ENV(0, EVE_R), EV_RESTART } },
    { "ENV 2", 5, { EV_ENV(1, EVE_A), EV_ENV(1, EVE_D), EV_ENV(1, EVE_S), EV_ENV(1, EVE_R), EV_LINK2 } },
    { "ENV 3", 5, { EV_ENV(2, EVE_A), EV_ENV(2, EVE_D), EV_ENV(2, EVE_S), EV_ENV(2, EVE_R), EV_LINK3 } },
    { "FILTER ENV", 4, { EV_FA, EV_FD, EV_FS, EV_FR } },
    { "VOICE", 8, { EV_VMODE, EV_UNISON, EV_UDET, EV_SPREAD, EV_PORTA, EV_GLIDE, EV_VEL, EV_LEVEL } },
};
#undef EVPP
#undef EVOP
static const fd_dev EVIL_DEV = { "EVIL GENIUS", "Evil Genius", EV_PAR, EV_NP, EV_PAGE, 12, 1 };     /* (its front item: the brain in its jar) */
static const char *const DR_SDIRW[] = { "DOWN", "UP" };      /* DRUM's sweep: falling to the note, or rising to it */
static const fd_param DR_PAR[DR_NP] = {
    { DR_WAVE, "Tone Wave", "WAVE", K_CHOICE, 0, 3, 0, 0, 0, PIC_WAVE1, L, DWAVES },
    { DR_PITCH, "Pitch", "PITCH", K_INT, 24, 108, 36, 0, U_NONE, PIC_TUNE, L, 0 },
    { DR_SWEEP, "Pitch Sweep", "SWEEP", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { DR_SWEEPT, "Sweep Time", "SWEEP T", K_CONT, 3, 400, 0.35f, CV_EXP, U_MS, PIC_FD, L, 0 },
    { DR_DECAY, "Decay", "DECAY", K_CONT, 15, 3000, 0.45f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { DR_NOISE, "Noise Level", "NOISE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_NOISE, L, 0 },
    { DR_NDECAY, "Noise Decay", "N DECAY", K_CONT, 4, 1500, 0.3f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { DR_NTONE, "Noise Tone", "N TONE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { DR_DRIVE, "Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { DR_PAN, "Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },
    { DR_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { DR_SDIR, "Sweep Direction", "SWEEP DIR", K_CHOICE, 0, 1, 0, 0, 0, PIC_BAR, L, DR_SDIRW },
    { DR_CLICK, "Click", "CLICK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
};
static const fd_page DR_PAGE[] = {
    { "MAIN", 8, { DR_PITCH, DR_SWEEP, DR_SWEEPT, DR_DECAY, DR_NOISE, DR_NDECAY, DR_NTONE, DR_LEVEL } },
    { "MORE", 5, { DR_WAVE, DR_SDIR, DR_DRIVE, DR_PAN, DR_CLICK } },      /* (SWEEP DIR after WAVE, CLICK after PAN, as on the panel) */
};
static const fd_dev DR_DEV = { "DRUM", "Drum synth", DR_PAR, DR_NP, DR_PAGE, 2, 0 };

static const fd_param SMP_PAR[SM_NP] = {
    { SM_START, "Sample Start", "START", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_START, L, 0 },
    { SM_END, "Sample End", "END", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_SLEN, L, 0 },
    { SM_TUNE, "Tune", "TUNE", K_CONT, -24, 24, 0.5f, CV_BI, U_SEMI, PIC_TUNE, L, 0 },
    { SM_ATT, "Attack", "ATTACK", K_CONT, 1, 20000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },           /* up to twenty seconds; the decay and the release up to sixty (version 4) */
    { SM_DEC, "Decay", "DECAY", K_CONT, 5, 60000, 0.785481f, CV_EXP, U_MS, PIC_AD, L, 0 },
    { SM_CUT, "Filter Frequency", "CUTOFF", K_CONT, 60, 20000, 1, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { SM_PAN, "Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },
    { SM_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { SM_MODE, "Play Mode", "MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, MODES },
    { SM_REV, "Reverse", "REVERSE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REV, L, 0 },
    { SM_SUS, "Sustain", "SUSTAIN", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_AS, L, 0 },
    { SM_REL, "Release", "RELEASE", K_CONT, 5, 60000, 0.235644f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { SM_LOOP, "Loop", "LOOP", K_TOGGLE, 0, 1, 0, 0, 0, PIC_LOOPON, 0, 0 },
    { SM_LSTART, "Loop Start", "LOOP START", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LOOPA, L, 0 },
    { SM_LEND, "Loop End", "LOOP END", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_LOOPB, L, 0 },
    { SM_FILT, "Filter", "FILTER", K_CHOICE, 0, 3, 0, 0, 0, PIC_FTYPE, 0, SFILT },
    { SM_RES, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { SM_FIN, "Fade In", "FADE IN", K_CONT, 1, 4000, 0, CV_EXP, U_MS, PIC_FADEIN, L, 0 },
    { SM_FOUT, "Fade Out", "FADE OUT", K_CONT, 1, 4000, 0, CV_EXP, U_MS, PIC_FADEOUT, L, 0 },
    { SM_SNAP, "Snap", "SNAP", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SNAP, 0, 0 },      /* its start, its end and the loop's ends moved to where the sound crosses nothing (docs/M0-AUDIT.md 73) */
    { SM_FX, "Effect", "FX", K_CHOICE, 0, SFX_N - 1, 0, 0, 0, PIC_MODE, L, SFX },     /* a step can lock which effect its note has (docs/M0-AUDIT.md 79) */
    { SM_FXA, "Effect A", "FX A", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_AMOUNT, L, 0 },
    { SM_FXB, "Effect B", "FX B", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { SM_LRATE, "LFO Rate", "LFO RATE", K_CONT, 0.1f, 30, 0.403677f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { SM_LWAVE, "LFO Wave", "LFO WAVE", K_CHOICE, 0, 4, 0, 0, 0, PIC_LWAVE, 0, SLFO },
    { SM_LVOL, "LFO to Level", "LFO LEVEL", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { SM_LPITCH, "LFO to Pitch", "LFO PITCH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LPITCH, L, 0 },
    { SM_LPAN, "LFO to Pan", "LFO PAN", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { SM_LFILT, "LFO to Filter", "LFO FILTER", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LCUT, L, 0 },
    { SM_PENV, "Pitch Envelope", "P ENV", K_CONT, -48, 48, 0.5f, CV_BI, U_SEMI, PIC_TUNE, L, 0 },
    { SM_PDEC, "Pitch Envelope Decay", "P DECAY", K_CONT, 5, 5000, 0.534026f, CV_EXP, U_MS, PIC_FD, L, 0 },
};
static const fd_page SMP_PAGE[] = {
    /* as 1-SHOT has them. In CLASSIC the fourth and fifth knobs of MAIN are the attack and the decay, and the first two
     * of SHAPE: the Move's own controls change them over with the mode (core/ctl.c, smp_pages) */
    { "MAIN", 8, { SM_START, SM_END, SM_TUNE, SM_FIN, SM_FOUT, SM_CUT, SM_PAN, SM_LEVEL } },
    { "PLAY", 8, { SM_MODE, SM_REV, SM_LOOP, SM_START, SM_END, SM_LSTART, SM_LEND, SM_SNAP } },       /* the start, the end and the loop's two ends, on the one page */
    { "SHAPE", 7, { SM_FIN, SM_FOUT, SM_SUS, SM_REL, SM_FILT, SM_CUT, SM_RES } },
    { "FX", 5, { SM_FX, SM_FXA, SM_FXB, SM_PENV, SM_PDEC } },
    { "LFO", 6, { SM_LRATE, SM_LWAVE, SM_LVOL, SM_LPITCH, SM_LPAN, SM_LFILT } },
};
static const fd_dev SMP_DEV = { "SAMPLER", "Sampler", SMP_PAR, SM_NP, SMP_PAGE, 5, 1 };
static const fd_dev KIT_DEV = { "KIT", "Sample kit", SMP_PAR, SM_NP, SMP_PAGE, 5, 1 };

static const char *const SCALE_SRC[SS_N] = { "GLOBAL", "NONE", "TRACK" };
#define PAD_PARS(lo, hi) { \
    { PD_LAYOUT, "Pad Layout", "LAYOUT", K_CHOICE, 0, LY_N - 1, 0, 0, 0, PIC_LAYOUT, 0, FD_LAYOUT_NAME }, \
    { PD_ROOT, "Key", "KEY", K_CHOICE, 0, 11, 0, 0, 0, PIC_KEY, 0, FD_NOTE_NAME }, \
    { PD_SCALE, "Scale", "SCALE", K_CHOICE, 0, FD_NSCALE - 1, 1, 0, 0, PIC_SCALE, 0, FD_SCALE_NAME }, \
    { PD_OCT, "Octave", "OCTAVE", K_INT, -3, 4, 0, 0, U_NONE, PIC_OCTAVE, 0, 0 }, \
    { PD_SRC, "Scale From", "SCALE OF", K_CHOICE, 0, SS_N - 1, 0, 0, 0, PIC_MODE, 0, SCALE_SRC }, \
    { PD_BEND, "Pad bend", "PAD BEND", K_TOGGLE, 0, 1, 0, 0, 0, PIC_LAYOUT, 0, 0 }, \
    { PD_RANGE, "Bend range", "BEND RANGE", K_INT, lo, hi, 2, 0, U_WAYS, PIC_TUNE, 0, 0 }, \
}
/* (the last two are the pad layouts' list's, not the pads' page's: docs/M0-AUDIT.md 793. A JUNE's range is its own BEND, 0 to 12) */
static const fd_param PAD_PAR[PD_NP] = PAD_PARS(1, FD_BEND_TOP), PADJ_PAR[PD_NP] = PAD_PARS(0, 12);
static const fd_param KITPAD_PAR[1] = {
    { PD_LAYOUT, "Pad Layout", "LAYOUT", K_CHOICE, 0, LK_N - 1, 0, 0, 0, PIC_KITLAY, 0, KITLAY },
};
static const fd_page PAD_PAGE[] = { { "LAYOUT", 5, { PD_LAYOUT, PD_ROOT, PD_SCALE, PD_OCT, PD_SRC } } };
static const fd_page KITPAD_PAGE[] = { { "LAYOUT", 1, { PD_LAYOUT } } };
static const fd_dev PAD_DEV = { "PADS", "Pads", PAD_PAR, PD_NP, PAD_PAGE, 1, 0 };
static const fd_dev PADJ_DEV = { "PADS", "Pads", PADJ_PAR, PD_NP, PAD_PAGE, 1, 0 };
static const fd_dev KITPAD_DEV = { "PADS", "Pads", KITPAD_PAR, 1, KITPAD_PAGE, 1, 0 };

static const fd_param SEQ_PAR[SQ_NP] = {
    { TG_MICRO, "Micro Timing", "MICRO", K_INT, -23, 23, 0, 0, U_MICRO, PIC_MICRO, 0, 0 },
    { TG_RATCH, "Ratchet", "RATCHET", K_INT, 1, 8, 1, 0, U_X, PIC_RATCH, 0, 0 },
    { TG_CHANCE, "Chance", "CHANCE", K_INT, 1, 100, 100, 0, U_PCT, PIC_CHANCE, 0, 0 },
    { TG_COND, "Condition", "CONDITION", K_INT, 0, FD_NCOND - 1, 0, 0, U_COND, PIC_COND, 0, 0 },
    { TG_FUNC, "Function", "FUNCTION", K_CHOICE, 0, FN_N - 1, 0, 0, 0, PIC_FUNC, 0, FD_FUNC_NAME },
    { TG_AMOUNT, "Amount", "AMOUNT", K_INT, -32, 32, 1, 0, U_NONE, PIC_AMOUNT, 0, 0 },
    { TG_LENGTH, "Note Length", "LENGTH", K_INT, 3, 64 * FD_SUB, FD_SUB, 0, U_LEN, PIC_LENGTH, 0, 0 },
    { TG_SLIDE, "Slide", "SLIDE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SLIDE, 0, 0 },
    { CL_SPEED, "Speed", "SPEED", K_CHOICE, 0, FD_NSPEED - 1, 5, 0, 0, PIC_SPEED, 0, FD_SPEED_NAME },
    { CL_FEEL, "Feel", "FEEL", K_CHOICE, 0, 1, 0, 0, 0, PIC_FEEL, 0, FEELS },
    { CL_LEN, "Loop Length", "LOOP LEN", K_INT, 1, FD_NS, 16, 0, U_STEPS, PIC_LOOPLEN, 0, 0 },
    { CL_DIR, "Direction", "DIRECTION", K_CHOICE, 0, DIR_N - 1, 0, 0, 0, PIC_DIR, 0, FD_DIR_NAME },
};
static const fd_page SEQ_PAGE[] = {
    { "TRIG", 8, { TG_MICRO, TG_RATCH, TG_CHANCE, TG_COND, TG_FUNC, TG_AMOUNT, TG_LENGTH, TG_SLIDE } },
    { "CLIP", 4, { CL_SPEED, CL_FEEL, CL_LEN, CL_DIR } },
};
static const fd_dev SEQ_DEV = { "SEQ", "Sequencer", SEQ_PAR, SQ_NP, SEQ_PAGE, 2, 0 };
static const fd_page SXSEQ_PAGE[] = {                  /* a strip's SEQ (243): its step's values, as a track's TRIG page has them less the note's own; its clip's */
    { "TRIG", 6, { TG_LENGTH, TG_MICRO, TG_CHANCE, TG_COND, TG_FUNC, TG_AMOUNT } },
    { "CLIP", 3, { CL_SPEED, CL_LEN, CL_DIR } },
};
static const fd_dev SXSEQ_DEV = { "SEQ", "Sequencer", SEQ_PAR, SQ_NP, SXSEQ_PAGE, 2, 0 };
static const char *const TB_GRIDW[] = { "OFF", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 BAR" };      /* TUMBLE's GRID: a strike sounds at once, or on the next line of that note value */
/* TUMBLE's shape: how many walls, how fast it turns and which way, how hard things fall, how much a wall gives back */
static const fd_param TUM_PAR[TB_NP] = {
    { TB_SIDES, "Sides", "SIDES", K_INT, 3, 8, 5, 0, U_NONE, PIC_BAR, 0, 0 },
    { TB_SPIN, "Spin", "SPIN", K_CONT, -30, 30, 0.62f, CV_BI, U_RPM, PIC_BAR, 0, 0 },
    { TB_GRAV, "Gravity", "GRAVITY", K_CONT, 0, 4, 0.4f, CV_LIN, U_NUM, PIC_BAR, 0, 0 },
    { TB_BOUNCE, "Bounce", "BOUNCE", K_CONT, 50, 100, 0.84f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { TB_GRID, "Grid", "GRID", K_CHOICE, 0, 14, 0, 0, 0, PIC_BAR, 0, TB_GRIDW },
};
static const fd_page TUM_PAGE[] = { { "SHAPE", 5, { TB_SIDES, TB_SPIN, TB_GRAV, TB_BOUNCE, TB_GRID } } };
static const fd_dev TUM_DEV = { "TUMBLE", "Tumble sequencer", TUM_PAR, TB_NP, TUM_PAGE, 1, 0 };

/* a kit pad's routing: its choke group, where it enters the track's effects, its own sends */
static const char *const CHOKES[] = { "OFF", "1", "2", "3", "4", "5", "6", "7", "8" };
static const char *const ENTRIES[] = { "BEFORE FX", "AFTER FX 1", "AFTER FX 2", "AFTER FX 3", "AFTER FX 4" };
/* .. and how its layers share a hit (docs/M0-AUDIT.md 82). MORPH and FADE can be locked on a step, and follow a source */
static const char *const NOYES[] = { "OFF", "ON" };
static const fd_param STRIP_PAR[PS_NP] = {
    { PS_CHOKE, "Choke Group", "CHOKE", K_CHOICE, 0, 8, 0, 0, 0, PIC_CHOKE, 0, CHOKES },
    { PS_ENTRY, "Enters The Effects", "ENTERS", K_CHOICE, 0, FD_NINS, 0, 0, 0, PIC_ENTER, 0, ENTRIES },
    { PS_S1, "Pad Send A", "SEND A", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND1, 0, 0 },
    { PS_S2, "Pad Send B", "SEND B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND2, 0, 0 },
    { PS_FX, "Effects Send", "FX SEND", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_PADFX, 0, 0 },
    { PS_MODE, "Layer Mode", "MODE", K_CHOICE, 0, PM_N - 1, 0, 0, 0, PIC_BAR, 0, FD_PM_NAME },
    { PS_MORPH, "Layer Morph", "MORPH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { PS_FADE, "Velocity Fade", "FADE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { PS_NOREP, "No Repeat", "NO REP", K_TOGGLE, 0, 1, 1, 0, 0, PIC_BAR, 0, NOYES },
    /* the whole pad off its pitch, every layer alike. A step can lock it: that is how a step holds one of the
     * sixteen pitches of the PITCHES layout (docs/M0-AUDIT.md 92) */
    { PS_PITCH, "Pad Pitch", "PITCH", K_INT, -48, 48, 0, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
};
static const fd_page STRIP_PAGE[] = { { "PAD", 6, { PS_CHOKE, PS_ENTRY, PS_S1, PS_S2, PS_FX, PS_PITCH } }, { "LAYERS", 4, { PS_MODE, PS_MORPH, PS_FADE, PS_NOREP } } };
static const fd_dev STRIP_DEV = { "PAD", "Pad routing", STRIP_PAR, PS_NP, STRIP_PAGE, 2, 0 };

static const fd_param MIX_PAR[MX_NP] = {
    { MX_LEVEL, "Track Level", "LEVEL", K_CONT, 0, 1, 0.72f, CV_GAIN, U_DB, PIC_MIXLEVEL, PF_LOCK, 0 },
    { MX_PAN, "Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, PF_LOCK, 0 },
    { MX_S1, "Send A", "SEND A", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND1, PF_LOCK, 0 },
    { MX_S2, "Send B", "SEND B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND2, PF_LOCK, 0 },
};
const fd_param M_BEND_LANE = { MX_BEND, "Bend", "BEND", K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, PIC_LPITCH, PF_LOCK, 0 };     /* a clip's lane BEND: no value of the mixer's, only ever a lock on it (796) */
static const fd_page MIX_PAGE[] = { { "MIX", 4, { MX_LEVEL, MX_PAN, MX_S1, MX_S2 } } };
static const fd_dev MIX_DEV = { "MIX", "Mix", MIX_PAR, MX_NP, MIX_PAGE, 1, 0 };

/* the effects: an insert's values are numbered from 0; the returns' and the master's are the project's (FX_*) */
/* DRIVE (after the review of the effects, docs/mockups/fx/NOTES.md): CURVE chooses the shape (SOFT the one it always
 * had), AUTO holds the level where DRIVE at nothing has it as DRIVE is turned up (version 2: an older one has it off,
 * core/store.c), 2X runs the curve at twice the rate */
static const char *const OFFON[] = { "OFF", "ON" };
/* KEY (DUCK's, COMP's): shown as the page shows it, said in words */
const char *const FD_KEY_NAME[FD_KEY_N] = { "THIS", "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8", "R1", "R2" };
static const char *const KEY_SAY[FD_KEY_N] = { "this track", "track 1", "track 2", "track 3", "track 4", "track 5", "track 6", "track 7", "track 8",
    "return A", "return B" };
static const char *const DCURVES[] = { "SOFT", "HARD", "FOLD" };
static const fd_param DRIVE_PAR[7] = {
    { 0, "Drive", "DRIVE", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { 1, "Tone", "TONE", K_CONT, 400, 20000, 0.8f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 2, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { 3, "Output Level", "LEVEL", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { 4, "Curve", "CURVE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, L, DCURVES },
    { 5, "Auto Level", "AUTO", K_CHOICE, 0, 1, 1, 0, 0, PIC_LEVEL, 0, OFFON },
    { 6, "Oversampling", "2X", K_CHOICE, 0, 1, 0, 0, 0, PIC_REDUX, 0, OFFON },
};
static const fd_page DRIVE_PAGE[] = { { "MAIN", 7, { 0, 1, 2, 3, 4, 5, 6 } } };
static const fd_param CRUSH_PAR[3] = {
    { 0, "Bit Reduction", "BITS", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BITS, L, 0 },
    { 1, "Rate Reduction", "RATE", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_REDUX, L, 0 },
    { 2, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
/* the filter: TYPE (NOTCH added after the review of the effects), SLOPE 12 or 24 dB an octave, DRIVE before it. Its
 * level is held as RESONANCE rises (core/fx.c) */
static const char *const FSLOPES[] = { "12", "24" };
static const fd_param FILT_PAR[5] = {
    { 0, "Filter Frequency", "CUTOFF", K_CONT, 30, 18000, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 1, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { 2, "Filter Type", "TYPE", K_CHOICE, 0, 3, 0, 0, 0, PIC_BAR, L, FTYPES },
    { 3, "Slope", "SLOPE", K_CHOICE, 0, 1, 0, 0, 0, PIC_WSLOPE, L, FSLOPES },
    { 4, "Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
};
/* the compressor: above the threshold the sound is held back by the ratio; GAIN makes up what that costs */
/* .. ATTACK (4 ms as it comes, where it was fixed), KNEE (0 dB: the hard knee it had), MIX, and LOOK, which hears the
 * sound 2 ms before it is let out (core/fx.c). KEY: what it listens to, its own sound (THIS), a track's or a return's */
static const fd_param COMP_PAR[9] = {
    { 0, "Threshold", "THRESH", K_CONT, 0.004f, 1, 0.6f, CV_EXP, U_DB, PIC_BAR, L, 0 },
    { 1, "Ratio", "RATIO", K_INT, 1, 20, 4, 0, U_X, PIC_BAR, L, 0 },
    { 2, "Release", "RELEASE", K_CONT, 20, 1000, 0.4f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { 3, "Makeup Gain", "GAIN", K_CONT, 1, 16, 0.15f, CV_EXP, U_DB, PIC_LEVEL, L, 0 },
    { 4, "Attack", "ATTACK", K_CONT, 0.1f, 100, 0.53402f, CV_EXP, U_MS, PIC_AA, L, 0 },     /* (0.534: 4 ms) */
    { 5, "Knee", "KNEE", K_CONT, 0, 24, 0, CV_LIN, U_DBV, PIC_BAR, L, 0 },
    { 6, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { 7, "Look-ahead", "LOOK", K_CHOICE, 0, 1, 0, 0, 0, PIC_AA, 0, OFFON },
    { 8, "Key", "KEY", K_CHOICE, 0, FD_KEY_N - 1, 0, 0, 0, PIC_RT_IN, 0, FD_KEY_NAME },
};
static const fd_page COMP_PAGE[] = { { "MAIN", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "KEY", 1, { 8 } } };
/* the equaliser: a shelf at each end and a bell between them that can be moved; each from 15 dB down to 15 up */
static const fd_param EQ_PAR[4] = {
    { 0, "Low Gain", "LOW", K_CONT, 0.1778f, 5.623f, 0.5f, CV_EXP, U_DB, PIC_BAR, L, 0 },
    { 1, "Mid Gain", "MID", K_CONT, 0.1778f, 5.623f, 0.5f, CV_EXP, U_DB, PIC_BAR, L, 0 },
    { 2, "Mid Frequency", "FREQ", K_CONT, 200, 6000, 0.5f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 3, "High Gain", "HIGH", K_CONT, 0.1778f, 5.623f, 0.5f, CV_EXP, U_DB, PIC_BAR, L, 0 },
};
/* the tremolo: the level rises and falls; SPREAD sets the two sides against each other */
static const fd_param TREM_PAR[3] = {
    { 0, "Tremolo Rate", "RATE", K_CONT, 0.2f, 24, 0.5f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { 1, "Tremolo Depth", "DEPTH", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Stereo Spread", "SPREAD", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_PAN, L, 0 },
};
/* the chorus as a track's own effect: copies drifting against the sound, mixed in beside it. After the review of the
 * effects (docs/mockups/fx/NOTES.md, CAT CHOR retired into it) four more: VOICE, how many copies a side (1 to 3);
 * FDBK, how much of them goes round again; TONE, a low-pass on them (none at its top); WIDTH, how far the right
 * side's copies run behind the left's (50 %: a quarter of a turn, where it always had them). A new one comes as the
 * mock-up has it (two voices, 8 kHz); an older project's is VOICE 1, FDBK 0, TONE open, WIDTH 50 % (core/store.c) */
#define CH_TONE_8K 0.78699f                             /* (8 kHz, between 400 Hz and 18 kHz) */
static const fd_param CHOI_PAR[7] = {
    { 0, "Chorus Rate", "RATE", K_CONT, 0.05f, 6, 0.3f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { 1, "Chorus Depth", "DEPTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Chorus Dry Wet", "DRY/WET", K_CONT, 0, 100, 0.125f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { 3, "Voices", "VOICE", K_INT, 1, 3, 2, 0, U_NONE, PIC_OSCMIX, L, 0 },
    { 4, "Feedback", "FDBK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_REPEAT, L, 0 },
    { 5, "Tone", "TONE", K_CONT, 400, 18000, CH_TONE_8K, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 6, "Width", "WIDTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
};
static const fd_page CHOI_PAGE[] = { { "MAIN", 7, { 0, 1, 2, 3, 4, 5, 6 } } };     /* (the three it always had where they were) */
/* PULSE GATE (GATE until the review of the effects): the sound is let through in pulses in time with the clock. WIDTH
 * is how much of each pulse is open, DEPTH how far it is shut between them, SMOOTH how soft the edges are. SWING moves
 * every second pulse (50 % straight), SHIFT all of them off the beat by a part of a pulse, and PATTERN is sixteen
 * steps, a pulse each, bit k step k (bit 0 the first): a step whose bit is 0 stays shut. The sixteen go round with the
 * song's place */
static const fd_param GATE_PAR[7] = {
    { 0, "Gate Rate", "RATE", K_CHOICE, 0, 8, 6, 0, 0, PIC_LRATE, L, GRATES },
    { 1, "Gate Depth", "DEPTH", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Gate Width", "WIDTH", K_CONT, 5, 95, 0.5f, CV_LIN, U_PCT, PIC_PW, L, 0 },
    { 3, "Gate Smoothing", "SMOOTH", K_CONT, 0, 100, 0.15f, CV_LIN, U_PCT, PIC_AA, L, 0 },
    { 4, "Swing", "SWING", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_FEEL, L, 0 },
    { 5, "Shift", "SHIFT", K_CONT, -50, 50, 0.5f, CV_BI, U_PCT, PIC_START, L, 0 },
    { 6, "Pattern", "PATTERN", K_INT, 0, 65535, 65535, 0, 0, PIC_RATCH, L, 0 },
};
static const fd_page GATE_PAGE[] = { { "MAIN", 6, { 0, 1, 2, 3, 4, 5 } } };     /* (PATTERN: the step buttons, core/ctl.c) */
/* LOFI: eight ways to spoil a sound, in the order it passes them. FREEZE repeats a piece of what just went by, now
 * and then, FRZ TIME long by the clock; DRIVE overdrives; REDUX keeps fewer samples and BITS fewer levels; MOD RATE
 * and MOD DEPTH multiply it by a sine; DROP cuts holes in it, more and longer as it is turned up. With all but BITS
 * at nothing and BITS at 16 it changes nothing */
static const char *const LOBITS[] = { "16", "15", "14", "13", "12", "11", "10", "9", "8", "7", "6", "5", "4", "3", "2", "1" };
static const char *const LOTIMES[] = { "RAND", "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
static const fd_param LOFI_PAR[8] = {
    { 0, "Bit Depth", "BITS", K_CHOICE, 0, 15, 6, 0, 0, PIC_BITS, L, LOBITS },
    { 1, "Overdrive", "DRIVE", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { 2, "Sample Rate Reduction", "REDUX", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_REDUX, L, 0 },
    { 3, "Drop-outs", "DROP", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_HOLES, L, 0 },
    { 4, "Modulation Rate", "MOD RATE", K_CONT, 1, 4000, 0.5f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { 5, "Modulation Depth", "MOD DEPTH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 6, "Freeze", "FREEZE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_REPEAT, L, 0 },
    { 7, "Freeze Time", "FRZ TIME", K_CHOICE, 0, 7, 4, 0, 0, PIC_LENGTH, L, LOTIMES },
};
static const fd_page LOFI_PAGE[] = { { "MAIN", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } } };
/* the delay and the reverb in a track's own chain: the same two effects the returns hold, each with its own values
 * and its own sound. MIX is how much of the echoes, or of the room, is added to the sound itself */
static const fd_param DELAYI_PAR[5] = {
    { 0, "Delay Time", "TIME", K_CHOICE, 0, 10, 5, 0, 0, PIC_BAR, L, DTIMES },
    { 1, "Delay Feedback", "FEEDBACK", K_CONT, 0, 100, 0.45f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Delay Tone", "TONE", K_CONT, 300, 18000, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 3, "Delay Width", "WIDTH", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { 4, "Delay Dry Wet", "DRY/WET", K_CONT, 0, 100, 0.125f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },      /* DRY/WET (233): 12.5 is the old MIX 50, its level and balance */
};
/* REVERB (docs/M0-AUDIT.md 780). MODE picks the room; DECAY is the time the middle takes to fall by 60 dB, and BASS and
 * DAMP say how long the lows last against it and how much sooner the highs go. LOCUT and HICUT are for what goes in.
 * EARLY is the balance of the first reflections and the tail behind them, DIFFUSE how smooth both are; DUCK holds the
 * room down while the sound plays, RELEASE how soon it comes back. In CLASSIC only the first seven do anything */
static const char *const RVMODE[] = { "HALL", "ROOM", "PLATE", "CHAMBER", "STUDIO", "CLOUD", "CLASSIC" };
static const fd_param REVERBI_PAR[RVB_NP] = {
    { RVB_SIZE, "Reverb Size", "SIZE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { RVB_DECAY, "Reverb Decay", "DECAY", K_CONT, 200, 12000, 0.5857f, CV_EXP, U_MS, PIC_AD, L, 0 },          /* 2.2 s */
    { RVB_DAMP, "Reverb Damping", "DAMP", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { RVB_PRE, "Reverb Predelay", "PREDELAY", K_CONT, 0, 200, 0.11f, CV_LIN, U_MS, PIC_BAR, L, 0 },
    { RVB_WET, "Reverb Dry Wet", "DRY/WET", K_CONT, 0, 100, 0.14f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { RVB_LOCUT, "Low Cut", "LOCUT", K_CONT, 20, 1000, 0.5617f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },             /* 180 Hz */
    { RVB_MOD, "Modulation", "MOD", K_CONT, 0, 100, 0.3f, CV_LIN, U_PCT, PIC_LRATE, L, 0 },
    { RVB_MODE, "Reverb Mode", "MODE", K_CHOICE, 0, RVM_N - 1, 0, 0, 0, PIC_MODE, L, RVMODE },
    { RVB_HICUT, "High Cut", "HICUT", K_CONT, 1000, 20000, 0.7334f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },         /* 9 kHz */
    { RVB_BASS, "Bass Decay", "BASS", K_CONT, 40, 160, 0.4534f, CV_EXP, U_PCT, PIC_BAR, L, 0 },                /* 75 % */
    { RVB_EARLY, "Early Reflections", "EARLY", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { RVB_DIFFUSE, "Diffusion", "DIFFUSE", K_CONT, 0, 100, 0.75f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { RVB_WIDTH, "Reverb Width", "WIDTH", K_CONT, 0, 200, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { RVB_DUCK, "Reverb Duck", "DUCK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { RVB_RELEASE, "Duck Release", "RELEASE", K_CONT, 50, 1500, 0.4f, CV_EXP, U_MS, PIC_AR, L, 0 },
};
static const fd_page REVERBI_PAGE[] = { { "SPACE", 8, { RVB_MODE, RVB_DECAY, RVB_SIZE, RVB_PRE, RVB_LOCUT, RVB_HICUT, RVB_MOD, RVB_WET } },
                                        { "TAIL", 7, { RVB_DAMP, RVB_BASS, RVB_EARLY, RVB_DIFFUSE, RVB_WIDTH, RVB_DUCK, RVB_RELEASE } } };
static const fd_param DELAY_PAR[5] = {
    { FX_DL_TIME, "Delay Time", "TIME", K_CHOICE, 0, 10, 5, 0, 0, PIC_BAR, 0, DTIMES },
    { FX_DL_FB, "Delay Feedback", "FEEDBACK", K_CONT, 0, 100, 0.45f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_DL_TONE, "Delay Tone", "TONE", K_CONT, 300, 18000, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, 0, 0 },
    { FX_DL_WIDTH, "Delay Width", "WIDTH", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_PAN, 0, 0 },
    { FX_DL_LEVEL, "Delay Return", "RETURN", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, 0, 0 },
};
static const fd_param REVERB_PAR[5] = {
    { FX_RV_SIZE, "Reverb Size", "SIZE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_RV_DECAY, "Reverb Decay", "DECAY", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_AD, 0, 0 },
    { FX_RV_DAMP, "Reverb Damping", "DAMP", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_CUTOFF, 0, 0 },
    { FX_RV_PRE, "Reverb Predelay", "PREDELAY", K_CONT, 0, 200, 0.1f, CV_LIN, U_MS, PIC_BAR, 0, 0 },
    { FX_RV_LEVEL, "Reverb Return", "RETURN", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, 0, 0 },
};
/* (the return's chorus is the same one: its four new values, as the insert's, have ids of the project's after the
 * master's, FX_CH_VOICE on) */
static const fd_param CHORUS_PAR[7] = {
    { FX_CH_RATE, "Chorus Rate", "RATE", K_CONT, 0.05f, 6, 0.3f, CV_EXP, U_HZ, PIC_LRATE, 0, 0 },
    { FX_CH_DEPTH, "Chorus Depth", "DEPTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_CH_LEVEL, "Chorus Return", "RETURN", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, 0, 0 },
    { FX_CH_VOICE, "Voices", "VOICE", K_INT, 1, 3, 2, 0, U_NONE, PIC_OSCMIX, 0, 0 },
    { FX_CH_FDBK, "Feedback", "FDBK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_REPEAT, 0, 0 },
    { FX_CH_TONE, "Tone", "TONE", K_CONT, 400, 18000, CH_TONE_8K, CV_EXP, U_HZ, PIC_CUTOFF, 0, 0 },
    { FX_CH_WIDTH, "Width", "WIDTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_PAN, 0, 0 },
};
static const fd_page CHORUS_PAGE[] = { { "MAIN", 7, { FX_CH_RATE, FX_CH_DEPTH, FX_CH_LEVEL, FX_CH_VOICE, FX_CH_FDBK, FX_CH_TONE, FX_CH_WIDTH } } };
static const fd_param MASTER_PAR[2] = {
    { FX_MS_DRIVE, "Master Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_MS_GLUE, "Master Glue", "GLUE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
};
/* UTILITY (docs/DEVICES-PLAN.md 10.4), the channel tool. In the order the sound passes them: the input side (each
 * side's phase, which channels, the plain mid/side width or none, the lows made mono below BASS FREQ, or only those
 * lows heard), then the output side (GAIN, smoothed, from nothing up; BALANCE; MUTE; a 5 Hz high-pass) */
static const char *const UTCHANS[] = { "STEREO", "LEFT", "RIGHT", "SWAP" };
static const char *const UTGAINW[] = { "-INF" };
static const char *const UTPANM[] = { "BAL", "PAN" };
static const fd_param UTIL_PAR[14] = {
    { 0, "Invert Left Phase", "PHASE L", K_TOGGLE, 0, 1, 0, 0, 0, PIC_WAVE1, L, 0 },
    { 1, "Invert Right Phase", "PHASE R", K_TOGGLE, 0, 1, 0, 0, 0, PIC_WAVE1, L, 0 },
    { 2, "Channel Mode", "CHANNEL", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, L, UTCHANS },
    { 3, "Width", "WIDTH", K_CONT, 0, 200, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { 4, "Mono", "MONO", K_TOGGLE, 0, 1, 0, 0, 0, PIC_PAN, L, 0 },
    { 5, "Bass Mono", "BASS MONO", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SUB, L, 0 },
    { 6, "Bass Mono Frequency", "BASS FREQ", K_CONT, 40, 400, 0.5f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 7, "Bass Mono Audition", "AUDITION", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SUB, L, 0 },
    { 8, "Gain", "GAIN", K_CONT, -36, 35, 36.0f / 71.0f, CV_LIN, U_DBV, PIC_LEVEL, L | PF_BOT, UTGAINW },
    { 9, "Balance", "BALANCE", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },
    { 10, "Mute", "MUTE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_LEVEL, L, 0 },
    { 11, "DC Filter", "DC", K_TOGGLE, 0, 1, 0, 0, 0, PIC_CUTOFF, L, 0 },
    { 12, "Pan Mode", "PAN MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, UTPANM },        /* BAL: BALANCE turns one side down, as it always did; PAN: a constant-power pan */
    { 13, "Delay", "DELAY", K_CONT, 0, 50, 0, CV_LIN, U_MS, PIC_LENGTH, L, 0 },          /* both sides late by this, for lining tracks up */
};
static const fd_page UTIL_PAGE[] = { { "INPUT", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "OUTPUT", 6, { 8, 9, 10, 11, 12, 13 } } };
/* WIDTH (10.3), the fuller widener, safe in mono: whatever it does, left plus right is what came in (but for LEVEL).
 * WIDTH is the side against the mid; SPREAD adds a side made from the mid by a short all-pass chain, which cancels
 * in the sum; SIDE TONE tilts the side's highs; BASS MONO takes the side away below its frequency */
static const char *const WDOFFW[] = { "OFF" };
static const fd_param WIDTH_PAR[5] = {
    { 0, "Width", "WIDTH", K_CONT, 0, 200, 0.5f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { 1, "Bass Mono", "BASS MONO", K_CONT, 40, 400, 0, CV_EXP, U_HZ, PIC_SUB, L | PF_BOT, WDOFFW },
    { 2, "Spread", "SPREAD", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_DETUNE, L, 0 },
    { 3, "Side Tone", "SIDE TONE", K_CONT, -12, 12, 0.5f, CV_LIN, U_DBV, PIC_CUTOFF, L, 0 },
    { 4, "Level", "LEVEL", K_CONT, -12, 12, 0.5f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 },
};
static const fd_page WIDTH_PAGE[] = { { "MAIN", 5, { 0, 1, 2, 3, 4 } } };
/* SCOPE (10.1, redrawn in 10.11 and 10.12): a picture of the sound, the sound passing untouched. KIND chooses it: WAVE
 * and XY to look at the sound (TIME is the picture's width, in ms, or with SYNC on a part of a beat from the delay's
 * list, the sweep starting on the beat; GAIN its height only; TRIGGER where it starts: FREE now, RISING and FALLING
 * where the wave crosses LEVEL, NOTE the track's newest note), the other five for looks (SPEED how fast it moves by
 * itself, REACT how much what FOLLOWS hears moves it, SHAPE one of the kind's three, SYNC one cycle a bar). FREEZE
 * holds the picture. Its block: [0] whether its OPTIONS tab is open, [1] TIME's other setting (the one for SYNC off
 * while it is on, and the other way about), kept so each keeps its own */
static const char *const SCCHANS[] = { "L", "R", "L+R", "L AND R", "MID", "SIDE" };
static const char *const SCTRIGS[] = { "FREE", "RISING", "FALLING", "NOTE" };
static const char *const SCLEVW[] = { "0" };
static const char *const SCKINDS[] = { "WAVE", "XY", "FRACTAL", "TUNNEL", "STARFIELD", "PLASMA", "BARS", "FEVER DREAM", "LIGHTHOUSE", "ZOETROPE" };
static const char *const SCARTS[] = { "ONEIRIC", "HYBRID", "CINEMA", "PROCEDURAL", "-" };     /* the visualizer's four ways of drawing, by its own names (the fifth: ZOETROPE has five cuts of its own, FD_ZOECUT) */
/* and its six palettes; the five after them are LIGHTHOUSE's alone (169): its two tones fade from each pair to the next, by themselves, in that many bars */
static const char *const SCPALS[] = { "AMBER", "MONO", "GOLD", "GREEN", "BONE", "RED", "FADE 1 BAR", "FADE 2 BARS", "FADE 4 BARS", "FADE 8 BARS", "FADE 16 BARS", "-", "-", "-" };      /* (past the eleventh: ZOETROPE has fourteen of its own, FD_ZOEPAL) */
/* ZOETROPE's own (170): its loops by name after AUTO and NEXT, how one gives way to the next, and what its colours are put to */
const char *const FD_ZOELOOP[SC_ZOELOOP0 + ZOE_LOOPS] = { "AUTO", "NEXT", "RANDOM", ZOE_NAMES_LIST };
const char *const FD_ZOEHIT[4] = { "COLOUR", "LOOP", "BOTH", "CHORD" };
int fd_zoe_morph(float chan) { const int i = (int)lroundf(chan); return 1 << (i < 0 ? 0 : i > 5 ? 5 : i); }
int fd_sc_follows(int kind) { return kind == SC_ZOE ? 5 : 4; }
int fd_zoe_pixel(float gain) { const int i = (int)lroundf(gain * 3); return i < 0 ? 0 : i > 3 ? 3 : i; }
const char *const FD_ZOECUT[SC_ZOECUTS] = { "CUT", "DISSOLVE", "BLINDS", "SCATTER", "RANDOM" };
const char *const FD_ZOEPAL[SC_ZOEPALS] = { "OWN", "AMBER", "MONO", "GOLD", "GREEN", "BONE", "RED", "HEAT", "ICE", "NEON", "NEGATIVE", "HUE SPIN", "MORPH 1 BIT", "MORPH HUE" };
int fd_zoe_rate(float speed) { const int i = (int)lroundf(speed * 4); return i < 0 ? 0 : i > 4 ? 4 : i; }
int fd_zoe_every(float evolve) { static const int E[6] = { 0, 16, 8, 4, 2, 1 }; const int i = (int)lroundf(evolve * 5); return E[i < 0 ? 0 : i > 5 ? 5 : i]; }
const char *fd_sc_pal(int kind, int i)
{
    i = i < 0 ? 0 : i >= fd_sc_pals(kind) ? fd_sc_pals(kind) - 1 : i;
    return kind == SC_ZOE ? FD_ZOEPAL[i] : SCPALS[i];
}
const char *const FD_SCFILM[SC_FILMS] = { "TUNNEL WHITE" };             /* LIGHTHOUSE's films (169), by the names of the owner's clips */
const char *const FD_SCFILMFILE[SC_FILMS] = { "tunnel-white" };
int fd_sc_arts(int kind) { return kind == SC_LIGHT ? SC_FILMS : kind == SC_ZOE ? SC_ZOECUTS : 4; }
int fd_sc_pals(int kind) { return kind == SC_LIGHT ? 11 : kind == SC_ZOE ? SC_ZOEPALS : 6; }
static const char *const SCFOLLOWS[] = { "LEVEL", "BASS", "HIGHS", "NOTE", "ALL" };      /* (ALL is ZOETROPE's alone: fd_sc_follows) */
const char *const FD_SCSHAPE[SC_KINDS][3] = { { "-", "-", "-" }, { "-", "-", "-" }, { "JULIA", "DRAGON", "DUST" }, { "SQUARE", "ROUND", "DIAMOND" },
                                      { "OUT", "IN", "ACROSS" }, { "SOFT", "BANDS", "RINGS" }, { "BLOCKS", "SOLID", "MIRROR" }, { "-", "-", "-" }, { "BEAM", "RINGS", "STORM" }, { "-", "-", "-" } };
static const char *const SCSHAPES[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30", "31" };      /* (the words are the kind's: fd_sc_shape, c_ev_range) */
const char *const FD_SCSCENE[2 + SC_SCENES] = { "AUTO", "NEXT", "THE AWAKENING", "THOUSAND EYES", "THE HUNGER", "A CHOIR OF TEETH", "DREAM PARASITE", "DEATH MASKS", "GEOMETRY IS A LIE", "THE BLACK CATHEDRAL", "THE SUNKEN DREAM", "THE DOOR BEYOND", "NON-EUCLIDEAN", "THE EVENT HORIZON", "THE BLOOM", "SIGNAL POSSESSION", "THE ORACLE", "WITNESS CROWN", "THE DROWNED", "HYPNAGOGIC SERMON", "THE FIVEFOLD GATE", "ORACLE BLOOM", "KALEIDO TRANCE", "NEURAL MELT", "THE WATCHING SWARM", "DIMENSION RIFT", "LIVING LATTICE", "MANDALA OF TEETH", "FIVEFOLD HYPNOSIS", "INFINITE WITNESS", "IMPOSSIBLE FOLD" };
int fd_sc_shapes(int kind) { return kind == SC_FEVER ? 2 + SC_SCENES : kind == SC_ZOE ? SC_ZOELOOP0 + ZOE_LOOPS : 3; }
const char *fd_sc_shape(int kind, int i)
{
    kind = kind < 0 ? 0 : kind >= SC_KINDS ? SC_KINDS - 1 : kind;
    i = i < 0 ? 0 : i >= fd_sc_shapes(kind) ? fd_sc_shapes(kind) - 1 : i;
    return kind == SC_FEVER ? FD_SCSCENE[i] : kind == SC_ZOE ? FD_ZOELOOP[i] : FD_SCSHAPE[kind][i];
}
const char *fd_sc_art(int kind, int i)
{
    i = i < 0 ? 0 : i >= fd_sc_arts(kind) ? fd_sc_arts(kind) - 1 : i;
    return kind == SC_LIGHT ? FD_SCFILM[i] : kind == SC_ZOE ? FD_ZOECUT[i] : SCARTS[i];
}
/* What a value is called in each kind that gives it a meaning of its own (docs/mockups/fx/NOTES.md, SCOPE: "a knob's
 * name follows the kind"), by kind and then SPEED, REACT, SHAPE, TRIGGER, CHANNEL, GAIN, ART; 0 where it keeps its own
 * label. The Move shows these (ctl.c c_par_label) and the page mirrors fd_sc_label */
static const char *const SCNAMES[SC_KINDS][7] = {
    /*               SPEED     REACT     SHAPE        TRIGGER  CHANNEL  GAIN     ART */
    /* WAVE */      { 0,        0,        0,           0,       0,       0,       0 },
    /* XY */        { 0,        0,        0,           0,       0,       0,       0 },
    /* FRACTAL */   { "DRIFT",  "WARP",   "SET",       0,       0,       0,       0 },
    /* TUNNEL */    { "FLIGHT", "PUSH",   "FORM",      0,       0,       0,       0 },
    /* STARFIELD */ { "FLIGHT", "BOOST",  "DIRECTION", 0,       0,       0,       0 },
    /* PLASMA */    { "FLOW",   "SWIRL",  "PATTERN",   0,       0,       0,       0 },
    /* BARS */      { "FALL",   "HEIGHT", "STYLE",     0,       0,       0,       0 },
    /* FEVER */     { 0,        0,        "SCENE",     0,       0,       0,       0 },
    /* LIGHTHOUSE */{ 0,        0,        "LIGHT",     0,       0,       0,       "FILM" },
    /* ZOETROPE */  { "RATE",   0,        "LOOP",      "HITS",  "MORPH", "PIXEL", "CUT" },
};
const char *fd_sc_label(int kind, int id)
{
    static const uint8_t AT[7] = { SC_SPEED, SC_REACT, SC_SHAPE, SC_TRIG, SC_CHAN, SC_GAIN, SC_ART };
    int i;
    if (kind < 0 || kind >= SC_KINDS)
        return 0;
    for (i = 0; i < 7; i++)
        if (AT[i] == id)
            return SCNAMES[kind][i];
    return 0;
}
static const fd_param SCOPE_PAR[SC_N] = {
    { SC_TIME, "Time", "TIME", K_CONT, 1, 1000, 0.33f, CV_EXP, U_MS, PIC_LENGTH, L, 0 },      /* (with SYNC on, a part of a beat: c_ev_range) */
    { SC_SYNC, "Sync", "SYNC", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SPEED, L, 0 },
    { SC_GAIN, "Gain", "GAIN", K_CONT, 1, 64, 0, CV_EXP, U_TIMES, PIC_LEVEL, L, 0 },        /* (the picture's height, times: X1 in picture 24) */
    { SC_CHAN, "Channel", "CHANNEL", K_CHOICE, 0, 5, 2, 0, 0, PIC_PAN, L, SCCHANS },
    { SC_TRIG, "Trigger", "TRIGGER", K_CHOICE, 0, 3, 1, 0, 0, PIC_MODE, L, SCTRIGS },
    { SC_LEVEL, "Trigger Level", "LEVEL", K_CONT, -60, 0, 0, CV_LIN, U_DBV, PIC_BAR, L | PF_BOT, SCLEVW },    /* (in dB, as picture 24 has it; at the bottom the wave's middle) */
    { SC_FREEZE, "Freeze", "FREEZE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REPEAT, L, 0 },
    { SC_KIND, "Kind", "KIND", K_CHOICE, 0, SC_KINDS - 1, 0, 0, 0, PIC_MODE, L, SCKINDS },
    { SC_SPEED, "Speed", "SPEED", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_SPEED, L, 0 },
    { SC_REACT, "React", "REACT", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { SC_FOLLOWS, "Follows", "FOLLOWS", K_CHOICE, 0, 4, 0, 0, 0, PIC_MODE, L, SCFOLLOWS },
    { SC_SHAPE, "Shape", "SHAPE", K_CHOICE, 0, SC_SHAPEMAX, 0, 0, 0, PIC_MODE, L, SCSHAPES },      /* (three in every kind but FEVER DREAM, whose scenes they are: dev_set holds it) */
    { SC_MAD, "Madness", "MADNESS", K_CONT, 0, 100, 0.45f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },     /* (FEVER DREAM's four: the visualizer's own first values) */
    { SC_EVOLVE, "Evolve", "EVOLVE", K_CONT, 0, 200, 0.5f, CV_LIN, U_PCT, PIC_SPEED, L, 0 },
    { SC_ART, "Art", "ART", K_CHOICE, 0, 4, 0, 0, 0, PIC_MODE, L, SCARTS },
    { SC_PAL, "Palette", "PALETTE", K_CHOICE, 0, 13, 0, 0, 0, PIC_MODE, L, SCPALS },      /* (six in FEVER DREAM, eleven in LIGHTHOUSE: dev_set holds it) */
    { SC_ONESHOT, "One Shot", "1 SHOT", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REPEAT, 0, 0 },     /* (on: the next trigger's sweep is caught and held, x_scope_view) */
};
static const fd_page SCOPE_PAGE[] = { { "SCOPE", 8, { SC_KIND, SC_TIME, SC_GAIN, SC_CHAN, SC_TRIG, SC_LEVEL, SC_FREEZE, SC_SYNC } },
                                      { "MOTION", 8, { SC_KIND, SC_SPEED, SC_REACT, SC_FOLLOWS, SC_SHAPE, SC_MAD, SC_EVOLVE, SC_ART } },
                                      { "DREAM", 8, { SC_KIND, SC_SHAPE, SC_ART, SC_PAL, SC_MAD, SC_EVOLVE, SC_FOLLOWS, SC_FREEZE } },      /* FEVER DREAM's own, together: its SCENE and its PALETTE can be locked from the Move too (166) */
                                      { "1 SHOT", 4, { SC_KIND, SC_ONESHOT, SC_TRIG, SC_LEVEL } } };      /* (catch one sweep and hold it: docs/mockups/fx/NOTES.md) */
/* SPECTRUM (10.2): the frequencies, drawn; the sound passes untouched */
static const char *const SPBLOCKS[] = { "1024", "2048", "4096", "8192", "16384" };
static const char *const SPCHANS[] = { "L", "R", "L+R", "MID", "SIDE" };
static const char *const SPGRAPHS[] = { "LINE", "BARS" };
static const char *const SPSCALES[] = { "LIN", "LOG", "SEMITONES" };
static const char *const SPSLOPES[] = { "0", "3 DB", "4.5 DB" };
static const char *const SPRANGES[] = { "AUTO", "48 DB", "72 DB", "96 DB", "120 DB" };
static const char *const SPCOMP[] = { "OFF", "L R", "PRE" };
static const fd_param SPECT_PAR[11] = {
    { 0, "Block Size", "BLOCK", K_CHOICE, 0, 4, 2, 0, 0, PIC_LENGTH, L, SPBLOCKS },
    { 1, "Channel", "CHANNEL", K_CHOICE, 0, 4, 2, 0, 0, PIC_PAN, L, SPCHANS },
    { 2, "Refresh", "REFRESH", K_CONT, 10, 500, 0.4f, CV_EXP, U_MS, PIC_SPEED, L, 0 },
    { 3, "Average", "AVERAGE", K_INT, 1, 20, 1, 0, 0, PIC_BAR, L, 0 },
    { 4, "Graph", "GRAPH", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, L, SPGRAPHS },
    { 5, "Max", "MAX", K_TOGGLE, 0, 1, 0, 0, 0, PIC_LEVEL, L, 0 },
    { 6, "Scale", "SCALE", K_CHOICE, 0, 2, 1, 0, 0, PIC_SCALE, L, SPSCALES },
    { 7, "Range", "RANGE", K_CHOICE, 0, 4, 0, 0, 0, PIC_BAR, L, SPRANGES },     /* (10.9: one list; the graph's height under 0 dB, or AUTO) */
    { 10, "Slope", "SLOPE", K_CHOICE, 0, 2, 0, 0, 0, PIC_CUTOFF, L, SPSLOPES },
    { 11, "Freeze", "FREEZE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REPEAT, L, 0 },
    { 12, "Compare", "COMPARE", K_CHOICE, 0, 2, 0, 0, 0, PIC_PAN, L, SPCOMP },      /* L R: the left drawn, and the right as a second trace; PRE: the sound before the chain as the second (x_spectrum_view) */
};
static const fd_page SPECT_PAGE[] = { { "SPECTRUM", 6, { 1, 3, 5, 10, 11, 12 } }, { "GRAPH", 5, { 0, 2, 4, 6, 7 } } };
/* EQ 8 (10.5, 10.7): its sixteen values are the first set's eight FREQs and eight GAINs; the rest is in its block
 * (core.h E8_*). The Move: page 1 the chosen band (BAND, ON, TYPE, FREQ, GAIN, Q, SCALE, OUT: ctl.c), 2 the GAINs, 3 the FREQs */
#define E8F(k, f) { k - 1, "Band " #k " Frequency", "FREQ " #k, K_CONT, 20, 20000, f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 }
#define E8G(k) { 7 + k, "Band " #k " Gain", "GAIN " #k, K_CONT, -15, 15, 0.5f, CV_LIN, U_DBV, PIC_LEVEL, L, 0 }
static const fd_param EQ8_PAR[16] = {
    E8F(1, 0.0587f), E8F(2, 0.2330f), E8F(3, 0.3656f), E8F(4, 0.4924f), E8F(5, 0.6250f), E8F(6, 0.7477f), E8F(7, 0.8674f), E8F(8, 0.9677f),     /* 30 Hz .. 16 kHz */
    E8G(1), E8G(2), E8G(3), E8G(4), E8G(5), E8G(6), E8G(7), E8G(8),
};
#undef E8F
#undef E8G
static const fd_page EQ8_PAGE[] = { { "BAND", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "GAINS", 8, { 8, 9, 10, 11, 12, 13, 14, 15 } }, { "FREQS", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } } };
/* The four the review of the effects asked for (docs/mockups/fx/NOTES.md, New effects; core/fx.c has how each works).
 * GATE: a gate by level. It opens when the sound is louder than THRESHOLD, stays open HOLD after it falls under, then
 * shuts over RELEASE down to FLOOR (at its bottom, -INF: silence) */
static const char *const LGFLOORW[] = { "-INF" };
static const fd_param LGATE_PAR[4] = {
    { 0, "Threshold", "THR", K_CONT, -80, 0, 0.625f, CV_LIN, U_DBV, PIC_BAR, L, 0 },           /* (0.625: -30 dB) */
    { 1, "Hold", "HOLD", K_CONT, 0, 500, 0.04f, CV_LIN, U_MS, PIC_LENGTH, L, 0 },               /* (20 ms) */
    { 2, "Release", "REL", K_CONT, 5, 2000, 0.46275f, CV_EXP, U_MS, PIC_AR, L, 0 },            /* (80 ms) */
    { 3, "Floor", "FLOOR", K_CONT, -80, 0, 0, CV_LIN, U_DBV, PIC_LEVEL, L | PF_BOT, LGFLOORW },  /* (its bottom: shut is silence) */
};
static const fd_page LGATE_PAGE[] = { { "MAIN", 4, { 0, 1, 2, 3 } } };
/* STUTTER: a beat repeat. While HOLD is on, the last LENGTH of sound, caught on the song's grid, is played again and
 * again, each repeat DECAY quieter and PITCH semitones from the one before; off, the sound comes back. LATCH keeps
 * HOLD on after one press (the page's button, the Move's pads). CHANCE: it catches by itself, at that chance, on a
 * LENGTH of the grid; MIX: how much of the repeats over the sound */
static const char *const STLENS[] = { "1/4", "1/8", "1/16", "1/32", "1/64" };
static const fd_param STUT_PAR[7] = {
    { 0, "Hold", "HOLD", K_CHOICE, 0, 1, 0, 0, 0, PIC_REPEAT, L, OFFON },
    { 1, "Latch", "LATCH", K_CHOICE, 0, 1, 0, 0, 0, PIC_LOOPON, 0, OFFON },
    { 2, "Length", "LENGTH", K_CHOICE, 0, 4, 2, 0, 0, PIC_LENGTH, L, STLENS },
    { 3, "Chance", "CHANCE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_CHANCE, L, 0 },
    { 4, "Decay", "DECAY", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_AD, L, 0 },
    { 5, "Pitch", "PITCH", K_INT, -12, 12, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { 6, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_page STUT_PAGE[] = { { "MAIN", 7, { 0, 1, 2, 3, 4, 5, 6 } } };
/* RESONATOR: ringing filters tuned to a note. KEYS on: the track's newest note (a kit has none: then, as with KEYS
 * off, C3); TUNE moves it. CHORD: what rings over the note. DECAY: how long it rings; TONE: how bright */
static const char *const RSCHORDS[] = { "ONE", "OCTAVE", "FIFTH", "MAJOR", "MINOR" };
static const fd_param RESO_PAR[6] = {
    { 0, "Keys", "KEYS", K_CHOICE, 0, 1, 1, 0, 0, PIC_KEY, L, OFFON },
    { 1, "Chord", "CHORD", K_CHOICE, 0, 4, 2, 0, 0, PIC_MODE, L, RSCHORDS },
    { 2, "Tune", "TUNE", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { 3, "Decay", "DECAY", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_AD, L, 0 },
    { 4, "Tone", "TONE", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { 5, "Mix", "MIX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_page RESO_PAGE[] = { { "MAIN", 6, { 0, 1, 2, 3, 4, 5 } } };
/* PITCH: the sound moved by PITCH semitones and FINE cents. FOR: the window it is cut in, DRUMS short (a hit stays
 * sharp), TONES long (a chord stays smooth). FDBK feeds the moved sound back in, for spirals; TONE dulls it */
static const char *const PSFOR[] = { "DRUMS", "TONES" };
static const fd_param PSHIFT_PAR[6] = {
    { 0, "For", "FOR", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, L, PSFOR },
    { 1, "Pitch", "PITCH", K_INT, -12, 12, 7, 0, U_SEMI, PIC_TUNE, L, 0 },
    { 2, "Fine", "FINE", K_INT, -50, 50, 0, 0, U_CENT, PIC_DETUNE, L, 0 },
    { 3, "Feedback", "FDBK", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_REPEAT, L, 0 },
    { 4, "Tone", "TONE", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { 5, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_page PSHIFT_PAGE[] = { { "MAIN", 6, { 0, 1, 2, 3, 4, 5 } } };
static const fd_page FX_PAGE[] = { { "MAIN", 5, { 0, 1, 2, 3, 4 } } };
static const fd_dev NONE_DEV = { "NONE", "No effect", 0, 0, FX_PAGE, 0, 0 };
static const fd_dev INS_DEV[IN_N] = {
    { "NONE", "No effect", 0, 0, FX_PAGE, 0, 0 },
    { "DRIVE", "Drive", DRIVE_PAR, 7, DRIVE_PAGE, 1, 0 },
    { "CRUSH", "Crush", CRUSH_PAR, 3, FX_PAGE, 1, 0 },
    { "FILTER", "Filter", FILT_PAR, 5, FX_PAGE, 1, 0 },
    { "COMP", "Compressor", COMP_PAR, 9, COMP_PAGE, 2, 0 },
    { "EQ", "Equaliser", EQ_PAR, 4, FX_PAGE, 1, 0 },
    { "TREMOLO", "Tremolo", TREM_PAR, 3, FX_PAGE, 1, 0 },
    { "CHORUS", "Chorus", CHOI_PAR, 7, CHOI_PAGE, 1, 0 },
    { "PULSE GATE", "Pulse gate", GATE_PAR, 7, GATE_PAGE, 1, 0 },
    { "DELAY", "Delay", DELAYI_PAR, 5, FX_PAGE, 1, 0 },
    { "REVERB", "Reverb", REVERBI_PAR, RVB_NP, REVERBI_PAGE, 2, 0 },
    { "LOFI", "Lo-fi", LOFI_PAR, 8, LOFI_PAGE, 1, 0 },
    [IN_UTIL] = { "UTILITY", "Utility", UTIL_PAR, 14, UTIL_PAGE, 2, 0 },
    [IN_WIDTH] = { "WIDTH", "Width", WIDTH_PAR, 5, WIDTH_PAGE, 1, 0 },
    [IN_SCOPE] = { "SCOPE", "Scope", SCOPE_PAR, SC_N, SCOPE_PAGE, 4, 0 },
    [IN_SPECTRUM] = { "SPECTRUM", "Spectrum", SPECT_PAR, 11, SPECT_PAGE, 2, 0 },
    [IN_EQ8] = { "EQ 8", "EQ Eight", EQ8_PAR, 16, EQ8_PAGE, 3, 0 },
    [IN_LGATE] = { "GATE", "Gate", LGATE_PAR, 4, LGATE_PAGE, 1, 0 },
    [IN_STUTTER] = { "STUTTER", "Stutter", STUT_PAR, 7, STUT_PAGE, 1, 0 },
    [IN_RESON] = { "RESONATOR", "Resonator", RESO_PAR, 6, RESO_PAGE, 1, 0 },
    [IN_PITCH] = { "PITCH", "Pitch shifter", PSHIFT_PAR, 6, PSHIFT_PAGE, 1, 0 },
};
#undef L
#define L 0
/* LOOP, an audio track's player. Which sound and which stretch of it is the clip's; how it is played is the track's */
static const char *const LPFOR[] = { "DRUMS", "TONES" };      /* WARP's grain: DRUMS 17 ms, so a hit is not smeared; TONES 35 ms (all WARP had before), smooth for a held sound */
static const fd_param LOOP_PAR[LP_NP] = {
    { LP_MODE, "Stretch Mode", "MODE", K_CHOICE, 0, LM_N - 1, 0, 0, 0, PIC_MODE, L, LMODES },
    { LP_GRID, "Slice Grid", "GRID", K_CHOICE, 0, 3, 2, 0, 0, PIC_SPEED, L, LGRIDS },
    { LP_PITCH, "Pitch", "PITCH", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { LP_GATE, "Slice Length", "LENGTH", K_CONT, 5, 100, 1.0f, CV_LIN, U_PCT, PIC_SLEN, L, 0 },
    { LP_REV, "Reverse", "REVERSE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REV, L, 0 },
    { LP_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
    { LP_FOR, "Warp For", "FOR", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, L, LPFOR },
};
static const fd_page LOOP_PAGE[] = { { "MAIN", 7, { LP_MODE, LP_GRID, LP_PITCH, LP_GATE, LP_REV, LP_LEVEL, LP_FOR } } };
static const fd_dev LOOP_DEV = { "LOOP", "Loop player", LOOP_PAR, LP_NP, LOOP_PAGE, 1, 0 };
static const fd_dev DELAY_DEV = { "DELAY", "Delay", DELAY_PAR, 5, FX_PAGE, 1, 0 };
static const fd_dev REVERB_DEV = { "REVERB", "Reverb", REVERB_PAR, 5, FX_PAGE, 1, 0 };
static const fd_dev CHORUS_DEV = { "CHORUS", "Chorus", CHORUS_PAR, 7, CHORUS_PAGE, 1, 0 };
static const fd_dev MASTER_DEV = { "MASTER", "Master", MASTER_PAR, 2, FX_PAGE, 1, 0 };
/* a strip's MIX (docs/mockups/move-screen 34): a return's level and pan, the master's level, DRIVE and GLUE. Their ids are
 * their own: 0 the level, 1 a return's pan or the master's DRIVE, 2 the master's GLUE */
static const fd_param RMIX_PAR[2] = {
    { 0, "Return Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_MIXLEVEL, 0, 0 },
    { 1, "Return Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, 0, 0 },
};
static const fd_param MMIX_PAR[3] = {
    { 0, "Master Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_MIXLEVEL, 0, 0 },
    { 1, "Master Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { 2, "Master Glue", "GLUE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
};
static const fd_page RMIX_PAGE[] = { { "MIX", 2, { 0, 1 } } };
static const fd_page MMIX_PAGE[] = { { "MIX", 3, { 0, 1, 2 } } };
static const fd_dev RMIX_DEV = { "MIX", "Mix", RMIX_PAR, 2, RMIX_PAGE, 1, 0 };
static const fd_dev MMIX_DEV = { "MIX", "Mix", MMIX_PAR, 3, MMIX_PAGE, 1, 0 };
#undef L

/* ------------------------------------------------------------------ the registry (core.h)
 * One row a kind of device: type id, version, category, its table, ports (events in and out, stereo pairs in and
 * out), cost class, voices, whether its values can be locked, what the track holds for it, the page's picture.
 * A new device is a row here and its sound in dsp.c, synths.c or fx.c; the page lists it and gives it a plain panel
 * until a picture of it is drawn.
 * Cost classes are from `fd-bench --devices` run on the Move itself on 29 November 2026 (docs/M0-AUDIT.md 18), with
 * the Move's own software running beside it: an instrument's is for one voice. Light is under half a percent of a
 * block for one, medium under two. The returns' are guesses: they are not yet measured apart from each other. */
static const fd_dev STEP_DEV = { "STEP", "Step sequencer", SEQ_PAR, SQ_NP, SEQ_PAGE, 2, 0 };
static const fd_dev LANES_DEV = { "LANES", "Lane sequencer", SEQ_PAR, SQ_NP, SEQ_PAGE, 2, 0 };
static const fd_dev RACK_DEV = { "DRUM RACK", "Drum rack", 0, 0, FX_PAGE, 0, 0 };
static const fd_dev PADSMP_DEV = { "DRUM SAMPLER", "Drum sampler", SMP_PAR, SM_NP, SMP_PAGE, 5, 1 };
/* ------------------------------------------------------------------ MIDI effects (docs/DEVICES-PLAN.md 2, core/midifx.c)
 * Each has CHANCE, how many of the notes it acts on: one that fails the roll goes through as it came (CHANCE's own:
 * it is dropped). Their values are a track's row of FD_INSP, as an effect's are */
const char *const FD_MFX_NAME[MZ_N] = { "", "MONITOR", "TRANSPOSE", "SCALE", "CHANCE", "MONO", "HARMONIZE", "ARP", "REPEAT", "CHORD", "RANDOM NOTE", "SELECT", "CHORALROOT", "RAKE", "GRIII", "HARMONOSCOPE" };
static const char *const MZSHOW[] = { "NOTES", "ALL" };
static const char *const MZFROM[] = { "TRACK", "OWN" };
static const char *const MZPULL[] = { "NEAREST", "DOWN" };       /* SCALE's way to the scale: the nearest note (a tie goes down), or always down (version 1's, which an older project keeps) */
static const char *const MZOFF[49] = { [24] = "OFF" };     /* a harmony's interval: 0 is none */
#define MZ_CH(id) { id, "Chance", "CHANCE", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_CHANCE, PF_LOCK, 0 }
static const fd_param MZ_MON_PAR[] = {
    { 0, "Show", "SHOW", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, MZSHOW },
    { 1, "Hold", "HOLD", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REPEAT, 0, 0 },
};
static const fd_param MZ_TR_PAR[] = {
    { 0, "Semitones", "SEMIS", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
    { 1, "Octave", "OCTAVE", K_INT, -6, 6, 0, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    MZ_CH(2),
};
static const fd_param MZ_SC_PAR[] = {
    { 0, "Scale From", "FROM", K_CHOICE, 0, 1, 0, 0, 0, PIC_SCALE, 0, MZFROM },
    { 1, "Root", "ROOT", K_CHOICE, 0, 11, 0, 0, 0, PIC_KEY, PF_LOCK, FD_NOTE_NAME },
    { 2, "Scale", "SCALE", K_CHOICE, 0, FD_NSCALE - 1, 1, 0, 0, PIC_SCALE, PF_LOCK, FD_SCALE_NAME },
    MZ_CH(3),
    { 4, "Pull", "PULL", K_CHOICE, 0, 1, 0, 0, 0, PIC_SCALE, PF_LOCK, MZPULL },
};
static const fd_param MZ_CH_PAR[] = { MZ_CH(0) };
static const fd_param MZ_MO_PAR[] = { MZ_CH(0) };
#define MZ_HN(id, nm, lb, d) { id, nm, lb, K_INT, -24, 24, d, 0, U_SEMI, PIC_TUNE, PF_LOCK, MZOFF }
static const fd_param MZ_HA_PAR[] = {
    { 0, "Original", "ORIGINAL", K_TOGGLE, 0, 1, 1, 0, 0, PIC_KEY, PF_LOCK, 0 },
    MZ_HN(1, "Note 2", "NOTE 2", 7), MZ_HN(2, "Note 3", "NOTE 3", 12), MZ_HN(3, "Note 4", "NOTE 4", 0), MZ_HN(4, "Note 5", "NOTE 5", 0),
    MZ_HN(5, "Note 6", "NOTE 6", 0), MZ_HN(6, "Note 7", "NOTE 7", 0), MZ_HN(7, "Note 8", "NOTE 8", 0),
    MZ_CH(8),
};
static const fd_page MZ_MON_PAGE[] = { { "MONITOR", 2, { 0, 1 } } };
static const fd_page MZ_TR_PAGE[] = { { "TRANSPOSE", 3, { 0, 1, 2 } } };
static const fd_page MZ_SC_PAGE[] = { { "SCALE", 5, { 0, 1, 2, 4, 3 } } };
static const fd_page MZ_CH_PAGE[] = { { "CHANCE", 1, { 0 } } };
static const fd_page MZ_MO_PAGE[] = { { "MONO", 1, { 0 } } };
static const fd_page MZ_HA_PAGE[] = { { "NOTES", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "CHANCE", 1, { 8 } } };
/* ARP (2.1): its two patterns are its data (1.1.2), sixteen mod steps then sixteen transpose steps */
static const char *const AZMODE[] = { "ON", "1-SHOT", "ONCE", "HOLD" };
static const char *const AZPAT[] = { "UP", "DOWN", "UP DOWN", "DOWN UP", "UP & DOWN", "DOWN & UP", "CONVERGE", "DIVERGE", "CON-DIV", "HI-UP",
    "HI-UP DOWN", "LOW-UP", "LOW-UP DOWN", "RANDOM", "RAND OTHER", "RAND ONCE", "AS PLAYED" };
static const char *const AZRATE[] = { "1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/8", "1/10", "1/12", "1/16", "1/20", "1/24", "1/32", "1/40", "1/48", "1/64" };
static const char *const AZRESET[] = { "NORMAL", "NOTE", "MOD PAT", "TRANSP PAT" };
static const char *const AZQUANT[] = { "OFF", "GLOBAL", "1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/8", "1/10", "1/12", "1/16", "1/20", "1/24", "1/32", "1/40", "1/48", "1/64" };
static const char *const AZVEL[] = { "FIRST", "EACH", "FIXED" };
static const fd_param MZ_AR_PAR[] = {
    { 0, "Mode", "MODE", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, PF_LOCK, AZMODE },
    { 1, "Pattern", "PATTERN", K_CHOICE, 0, 16, 0, 0, 0, PIC_DIR, PF_LOCK, AZPAT },
    { 2, "Rate", "RATE", K_CHOICE, 0, 15, 6, 0, 0, PIC_SPEED, PF_LOCK, AZRATE },
    { 3, "Octaves", "OCTAVES", K_INT, 1, 8, 2, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 4, "Octave Distance", "OCT DIST", K_INT, -24, 24, 12, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
    { 5, "Gate", "GATE", K_CONT, 2, 200, (90.0f - 2) / 198, CV_LIN, U_PCT, PIC_LENGTH, PF_LOCK, 0 },
    { 6, "Swing", "SWING", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_FEEL, PF_LOCK, 0 },
    { 7, "Reset", "RESET", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, 0, AZRESET },
    { 8, "Quantize", "QUANT", K_CHOICE, 0, 17, 1, 0, 0, PIC_SPEED, 0, AZQUANT },
    { 9, "Velocity", "VELOCITY", K_CHOICE, 0, 2, 0, 0, 0, PIC_VEL, PF_LOCK, AZVEL },
    MZ_CH(10),
    { 11, "Mod Length", "MOD LEN", K_INT, 1, 16, 16, 0, U_STEPS, PIC_LOOPLEN, PF_LOCK, 0 },
    { 12, "Transpose Length", "TRANSP LEN", K_INT, 1, 16, 16, 0, U_STEPS, PIC_LOOPLEN, PF_LOCK, 0 },
};
static const fd_page MZ_AR_PAGE[] = { { "ARP", 8, { 0, 1, 2, 3, 5, 6, 10, 9 } }, { "MORE", 5, { 4, 7, 8, 11, 12 } } };
/* REPEAT (2.2): RATE's first is HZ, the rest the arp's */
static const char *const RPRATE[] = { "HZ", "1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/8", "1/10", "1/12", "1/16", "1/20", "1/24", "1/32", "1/40", "1/48", "1/64" };
#define RP_HZ(id, nm, lb) { id, nm, lb, K_CONT, 0.1f, 50, 0.3705f, CV_EXP, U_HZ, PIC_LRATE, PF_LOCK, 0 }
static const fd_param MZ_RP_PAR[] = {
    { 0, "Mode", "MODE", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, PF_LOCK, AZMODE },
    { 1, "Rate", "RATE", K_CHOICE, 0, 16, 7, 0, 0, PIC_SPEED, PF_LOCK, RPRATE },
    RP_HZ(2, "Rate Hz", "RATE HZ"),
    { 3, "Repeats", "REPEATS", K_INT, 1, 64, 4, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 4, "Gate", "GATE", K_CONT, 2, 200, (90.0f - 2) / 198, CV_LIN, U_PCT, PIC_LENGTH, PF_LOCK, 0 },
    { 5, "Quantize", "QUANT", K_CHOICE, 0, 17, 1, 0, 0, PIC_SPEED, 0, AZQUANT },
    { 6, "Fade Velocity", "FADE VEL", K_TOGGLE, 0, 1, 0, 0, 0, PIC_VEL, PF_LOCK, 0 },
    { 7, "Velocity Start", "VEL START", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_VEL, PF_LOCK, 0 },
    { 8, "Velocity End", "VEL END", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_VEL, PF_LOCK, 0 },
    { 9, "Fade Rate", "FADE RATE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_SPEED, PF_LOCK, 0 },
    { 10, "Rate Start", "RATE START", K_CHOICE, 0, 15, 6, 0, 0, PIC_SPEED, PF_LOCK, AZRATE },
    { 11, "Rate End", "RATE END", K_CHOICE, 0, 15, 6, 0, 0, PIC_SPEED, PF_LOCK, AZRATE },
    MZ_CH(12),
    RP_HZ(13, "Hz Start", "HZ START"), RP_HZ(14, "Hz End", "HZ END"),
};
static const fd_page MZ_RP_PAGE[] = { { "REPEAT", 6, { 0, 1, 3, 4, 12, 2 } }, { "FADE", 8, { 6, 7, 8, 9, 10, 11, 13, 14 } }, { "MORE", 1, { 5 } } };
/* CHORD (2.3): the firmware's 37 chords, in its order */
static const char *const CDTYPE[] = { "BASIC", "INTERVAL", "MANUAL" };      /* (MANUAL: CUSTOM's six notes, its own mode: docs/HARMONOSCOPE.md) */
static const char *const CDNAME[] = { "MAJOR", "MINOR", "SUS2", "SUS4", "M B5", "MAJ B5", "MAJ #5", "M9 NO5", "DIM7", "M7 B5", "M B6", "M6",
    "M7", "M MAJ7", "M ADD9", "M7 #5", "M7 B9 NO5", "M9 NO5", "6 ADD4 NO5", "7 B5", "MAJ7 B5", "ADD9 B5", "ADD B5", "6",
    "7", "MAJ7", "ADD9", "7 #5", "7 B9 NO5", "MAJ9 NO5", "MAJ7/6 NO5", "SUS4 ADD#5", "7 SUS4", "SUS4 #5 B9", "FOURTHS", "FIFTH" };
static const char *const CDVOICE[] = { "NONE", "POWER", "SUS2", "SUS4", "SUS24", "+6", "+6+9", "KB11" };
static const fd_param MZ_CD_PAR[] = {
    { 0, "Type", "TYPE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, PF_LOCK, CDTYPE },
    { 1, "Chord", "CHORD", K_CHOICE, 0, 35, 0, 0, 0, PIC_KEY, PF_LOCK, CDNAME },
    { 2, "Balance", "BALANCE", K_INT, 0, 220, 40, 0, 0, PIC_LEVEL, PF_LOCK, 0 },
    { 3, "Scale From", "SCALE FROM", K_CHOICE, 0, 1, 0, 0, 0, PIC_SCALE, 0, MZFROM },
    { 4, "Root", "ROOT", K_CHOICE, 0, 11, 0, 0, 0, PIC_KEY, PF_LOCK, FD_NOTE_NAME },
    { 5, "Scale", "SCALE", K_CHOICE, 0, FD_NSCALE - 1, 0, 0, 0, PIC_SCALE, PF_LOCK, FD_SCALE_NAME },
    { 6, "Notes", "NOTES", K_INT, 1, 4, 3, 0, 0, PIC_KEY, PF_LOCK, 0 },
    { 7, "Degree", "DEGREE", K_INT, 0, 7, 0, 0, 0, PIC_KEY, PF_LOCK, 0 },
    { 8, "Octave", "OCTAVE", K_INT, -2, 2, 0, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 9, "Transpose", "TRANSPOSE", K_INT, -7, 7, 0, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
    { 10, "Spread", "SPREAD", K_INT, -2, 2, 0, 0, 0, PIC_OCT2, PF_LOCK, 0 },
    { 11, "Rotate", "ROTATE", K_INT, 0, 4, 0, 0, 0, PIC_DIR, PF_LOCK, 0 },
    { 12, "Voicing", "VOICING", K_CHOICE, 0, 7, 0, 0, 0, PIC_KEY, PF_LOCK, CDVOICE },
    { 13, "Spread Up Down", "UP DOWN", K_TOGGLE, 0, 1, 0, 0, 0, PIC_OCT2, PF_LOCK, 0 },
    { 14, "Quartal", "QUARTAL", K_TOGGLE, 0, 1, 0, 0, 0, PIC_KEY, PF_LOCK, 0 },
    MZ_CH(15),
};
static const fd_page MZ_CD_PAGE[] = { { "CHORD", 4, { 0, 1, 2, 15 } }, { "INTERVAL", 8, { 6, 7, 8, 9, 10, 11, 12, 3 } }, { "MORE", 4, { 4, 5, 13, 14 } } };
/* RANDOM NOTE (2.5): DELAY's first is OFF, then 1/64 up to 1/1 */
static const char *const RNDEL[] = { "OFF", "1/64", "1/48", "1/40", "1/32", "1/24", "1/20", "1/16", "1/12", "1/10", "1/8", "1/6", "1/5", "1/4", "1/3", "1/2", "1/1" };
static const fd_param MZ_RN_PAR[] = {
    { 0, "Note Down", "NOTE -", K_INT, 0, 12, 0, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
    { 1, "Note Up", "NOTE +", K_INT, 0, 12, 0, 0, U_SEMI, PIC_TUNE, PF_LOCK, 0 },
    { 2, "Octave Down", "OCT -", K_INT, 0, 4, 0, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 3, "Octave Up", "OCT +", K_INT, 0, 4, 0, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 4, "Velocity Down", "VEL -", K_INT, 0, 127, 0, 0, 0, PIC_VEL, PF_LOCK, 0 },
    { 5, "Velocity Up", "VEL +", K_INT, 0, 127, 0, 0, 0, PIC_VEL, PF_LOCK, 0 },
    { 6, "Length", "LENGTH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LENGTH, PF_LOCK, 0 },
    { 7, "Delay Min", "DELAY MIN", K_CHOICE, 0, 16, 0, 0, 0, PIC_SPEED, PF_LOCK, RNDEL },
    { 8, "Delay Max", "DELAY MAX", K_CHOICE, 0, 16, 0, 0, 0, PIC_SPEED, PF_LOCK, RNDEL },
    MZ_CH(9),
};
static const fd_page MZ_RN_PAGE[] = { { "RANDOM", 8, { 0, 1, 2, 3, 4, 5, 6, 9 } }, { "DELAY", 2, { 7, 8 } } };
static const char *const SEMODE[] = { "RANDOM", "UP", "DOWN" };
static const fd_param MZ_SE_PAR[] = {
    { 0, "Mode", "MODE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, PF_LOCK, SEMODE },
    { 1, "Count", "COUNT", K_INT, 1, 3, 2, 0, 0, PIC_LAYOUT, PF_LOCK, 0 },
    MZ_CH(2),
};
static const fd_page MZ_SE_PAGE[] = { { "SELECT", 3, { 0, 1, 2 } } };
/* CHORALROOT (2.4): the owner's chord player. The eight chord keys, which perform values each mode has beyond these
 * and the chord pads are its data (core/midifx.c, CR_*); the values are the chord's and the shared perform ones */
static const char *const CRBASS[] = { "OFF", "-2 OCT", "-1 OCT", "0 OCT", "+1 OCT", "+2 OCT", "+3 OCT", "+4 OCT" };
static const char *const CRKEY[] = { "OFF", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char *const CRMAJ[] = { "MAJ", "MIN" };
static const char *const CRSTYLE[] = { "SIMPLE", "ADVANCED", "FREE" };
static const char *const CREXT[] = { "ADD NOTE", "PLAY CHORD" };
static const char *const CR6TH[] = { "AS PLAYED", "OCTAVE UP" };
static const char *const CRSECRET[] = { "OFF", "SIMPLE", "ALL" };
static const char *const CRPERF[] = { "OFF", "STRUM", "SLOP", "ARP", "PATTERN", "HARP" };
static const char *const CRDIV[] = { "2/1", "1/1", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T" };
static const char *const CRORDER[] = { "UP", "DOWN", "UP DOWN", "DOWN UP", "PLAYED", "RANDOM" };
static const fd_param MZ_CR_PAR[] = {
    { 0, "Lock", "LOCK", K_TOGGLE, 0, 1, 1, 0, 0, PIC_MODE, 0, 0 },
    { 1, "Voicing", "VOICING", K_INT, -12, 12, 0, 0, 0, PIC_KEY, PF_LOCK, 0 },
    { 2, "Bass", "BASS", K_CHOICE, 0, 7, 0, 0, 0, PIC_OCTAVE, PF_LOCK, CRBASS },
    { 3, "Key", "KEY", K_CHOICE, 0, 12, 0, 0, 0, PIC_KEY, PF_LOCK, CRKEY },
    { 4, "Major Or Minor", "MAJ MIN", K_CHOICE, 0, 1, 0, 0, 0, PIC_SCALE, PF_LOCK, CRMAJ },
    { 5, "Style", "STYLE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, CRSTYLE },
    { 6, "Extension", "EXT", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, CREXT },
    { 7, "Sixth", "6TH", K_CHOICE, 0, 1, 0, 0, 0, PIC_KEY, PF_LOCK, CR6TH },
    { 8, "Secret", "SECRET", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, CRSECRET },
    { 9, "Perform", "PERFORM", K_CHOICE, 0, 5, 0, 0, 0, PIC_MODE, PF_LOCK, CRPERF },
    { 10, "Rate", "RATE", K_CONT, 5, 500, 0.4515f, CV_EXP, U_MS, PIC_SPEED, PF_LOCK, 0 },
    { 11, "Division", "DIV", K_CHOICE, 0, 11, 6, 0, 0, PIC_SPEED, PF_LOCK, CRDIV },
    { 12, "Order", "ORDER", K_CHOICE, 0, 5, 0, 0, 0, PIC_DIR, PF_LOCK, CRORDER },
    { 13, "Range", "RANGE", K_INT, 1, 4, 1, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 14, "Gate", "GATE", K_CONT, 10, 120, (70.0f - 10) / 110, CV_LIN, U_PCT, PIC_LENGTH, PF_LOCK, 0 },
    MZ_CH(15),
};
static const fd_page MZ_CR_PAGE[] = { { "CHORD", 8, { 1, 2, 3, 4, 0, 5, 6, 15 } }, { "PERFORM", 8, { 9, 10, 11, 12, 13, 14, 7, 8 } } };
/* RAKE (2.7): the owner's arc script. A pick with momentum goes round a ring of the held chord's notes */
static const char *const RKENG[] = { "STRUM", "WALL", "CHIMES", "WIND" };
static const char *const RKSTYLE[] = { "UP", "DOWN", "UP DOWN", "DOWN UP", "UP & DOWN", "DOWN & UP", "CONVERGE", "DIVERGE", "CON & DIV",
    "PINKY UP", "PINKY UP DN", "THUMB UP", "THUMB UP DN", "CHORD", "RANDOM" };
static const char *const RKSHAPE[] = { "SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SAW UP CH", "SAW DN CH", "SQUARE" };
static const char *const RKQUANT[] = { "OFF", "1/32", "1/16", "1/8", "1/4", "BAR" };
static const fd_param MZ_RK_PAR[] = {
    { 0, "Engine", "ENGINE", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, PF_LOCK, RKENG },
    { 1, "Style", "STYLE", K_CHOICE, 0, 14, 0, 0, 0, PIC_DIR, PF_LOCK, RKSTYLE },
    { 2, "Range", "RANGE", K_INT, 1, 4, 2, 0, 0, PIC_OCTAVE, PF_LOCK, 0 },
    { 3, "Friction", "FRICTION", K_CONT, 0, 100, 0.15f, CV_LIN, U_PCT, PIC_AMOUNT, PF_LOCK, 0 },
    { 4, "Gate", "GATE", K_CONT, 60, 900, 0.6507f, CV_EXP, U_MS, PIC_LENGTH, PF_LOCK, 0 },
    { 5, "Latch", "LATCH", K_TOGGLE, 0, 1, 1, 0, 0, PIC_MODE, 0, 0 },
    { 6, "LFO Shape", "LFO SHAPE", K_CHOICE, 0, 6, 0, 0, 0, PIC_LWAVE, PF_LOCK, RKSHAPE },
    { 7, "LFO Rate", "LFO RATE", K_CONT, 0.1f, 9, 0.5117f, CV_EXP, U_HZ, PIC_LRATE, PF_LOCK, 0 },
    { 8, "LFO Depth", "LFO DEPTH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_AMOUNT, PF_LOCK, 0 },
    { 9, "Quantize", "QUANTIZE", K_CHOICE, 0, 5, 0, 0, 0, PIC_SPEED, PF_LOCK, RKQUANT },
    { 10, "Quantize Amount", "AMOUNT", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_AMOUNT, PF_LOCK, 0 },
    MZ_CH(11),
};
static const fd_page MZ_RK_PAGE[] = { { "RAKE", 8, { 0, 1, 2, 3, 4, 5, 9, 10 } }, { "LFO", 4, { 6, 7, 8, 11 } } };
/* GRIII (2.8, 11.15): four drum voices from two engines, MAPS (Feverdream's own maps, core/griii_maps.h) and EUCLID;
 * each voice's other values are its data (core/midifx.c, GR_*) */
static const char *const GR_MODEW[] = { "MAPS", "EUCLID" };
static const fd_param MZ_GR_PAR[] = {
    { 0, "Kick Density", "KICK", K_INT, 0, 255, 128, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 1, "Snare Density", "SNARE", K_INT, 0, 255, 76, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 2, "Hat Density", "HAT", K_INT, 0, 255, 180, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 3, "Perc Density", "PERC", K_INT, 0, 255, 64, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 4, "Chaos", "CHAOS", K_INT, 0, 255, 0, 0, 0, PIC_CHANCE, PF_LOCK, 0 },
    { 5, "Humanize", "HUMANIZE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_FEEL, PF_LOCK, 0 },
    { 6, "Swing", "SWING", K_CONT, 0, 75, 0, CV_LIN, U_PCT, PIC_FEEL, PF_LOCK, 0 },
    { 7, "Fill", "FILL", K_TOGGLE, 0, 1, 0, 0, 0, PIC_RATCH, PF_LOCK, 0 },
    { 8, "Drop", "DROP", K_INT, 0, 80, 0, 0, 0, PIC_LEVEL, PF_LOCK, 0 },
    { 9, "Scene", "SCENE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_AMOUNT, PF_LOCK, 0 },
    { 10, "Mode", "MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, PF_LOCK, GR_MODEW },        /* (a GRIII saved before it: EUCLID, store.c) */
    { 11, "Map X", "MAP X", K_INT, 0, 255, 128, 0, 0, PIC_AMOUNT, PF_LOCK, 0 },
    { 12, "Map Y", "MAP Y", K_INT, 0, 255, 128, 0, 0, PIC_AMOUNT, PF_LOCK, 0 },
};
static const fd_page MZ_GR_PAGE[] = { { "DENSITY", 8, { 0, 1, 2, 3, 11, 12, 4, 9 } }, { "FEEL", 5, { 10, 5, 6, 7, 8 } } };      /* (MODE first, then HUMANIZE, SWING, FILL, DROP: the lead, 11.15) */
/* HARMONOSCOPE (docs/HARMONOSCOPE.md): names the chord its notes make, and changes none. DO shows only in SOLFEGE */
static const char *const HSFMT[] = { "NAME", "NOTES", "DEGREES", "ROMAN", "SOLFEGE" };
static const char *const HSDO[] = { "MOVABLE", "FIXED" };
static const fd_param MZ_HS_PAR[] = {
    { 0, "Format", "FORMAT", K_CHOICE, 0, 4, 0, 0, 0, PIC_MODE, 0, HSFMT },
    { 1, "Hold", "HOLD", K_TOGGLE, 0, 1, 1, 0, 0, PIC_REPEAT, 0, 0 },
    { 2, "Solfege Do", "DO", K_CHOICE, 0, 1, 0, 0, 0, PIC_KEY, 0, HSDO },
    { 3, "History", "HISTORY", K_INT, 0, 15, 0, 0, 0, PIC_REPEAT, 0, 0 },
    MZ_CH(4),
};
static const fd_page MZ_HS_PAGE[] = { { "HARMONOSCOPE", 4, { 0, 1, 3, 2 } } };
static const fd_dev MFX_DEV[MZ_N] = {
    { "", "", 0, 0, 0, 0, 0 },
    { "MONITOR", "Monitor", MZ_MON_PAR, 2, MZ_MON_PAGE, 1, 1 },
    { "TRANSPOSE", "Transpose", MZ_TR_PAR, 3, MZ_TR_PAGE, 1, 0 },
    { "SCALE", "Scale", MZ_SC_PAR, 5, MZ_SC_PAGE, 1, 0 },
    { "CHANCE", "Chance", MZ_CH_PAR, 1, MZ_CH_PAGE, 1, 0 },
    { "MONO", "Mono", MZ_MO_PAR, 1, MZ_MO_PAGE, 1, 0 },
    { "HARMONIZE", "Harmonize", MZ_HA_PAR, 9, MZ_HA_PAGE, 2, 0 },
    { "ARP", "Arpeggiator", MZ_AR_PAR, 13, MZ_AR_PAGE, 2, 1 },
    { "REPEAT", "Repeat", MZ_RP_PAR, 15, MZ_RP_PAGE, 3, 0 },
    { "CHORD", "Chord", MZ_CD_PAR, 16, MZ_CD_PAGE, 3, 0 },
    { "RANDOM NOTE", "Random Note", MZ_RN_PAR, 10, MZ_RN_PAGE, 2, 0 },
    { "SELECT", "Select", MZ_SE_PAR, 3, MZ_SE_PAGE, 1, 0 },
    { "CHORALROOT", "Choral Root", MZ_CR_PAR, 16, MZ_CR_PAGE, 2, 1 },
    { "RAKE", "Rake", MZ_RK_PAR, 12, MZ_RK_PAGE, 2, 1 },
    { "GRIII", "Gree", MZ_GR_PAR, 13, MZ_GR_PAGE, 2, 1 },        /* (spoken "gree": the owner, 11.15) */
    { "HARMONOSCOPE", "Harmonoscope", MZ_HS_PAR, 5, MZ_HS_PAGE, 1, 1 },
};

/* ------------------------------------------------------------------ modulators (docs/DEVICES-PLAN.md 1.2, 3)
 * A track's numbers that move by themselves: an LFO, a random line, an envelope run by the track's notes. They make
 * no sound and play no note; what follows them is mapped (ML_MOD). Their values are not locked on a step */
const char *const FD_MOD_NAME[MO_N] = { "", "LFO", "RANDOM", "ENVELOPE" };
static const char *const MOSYNC[] = { "FREE", "CLOCK" };
static const char *const MORATE[] = { "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T",
    "1/16.", "1/16", "1/16T", "1/32", "1/64" };
static const char *const MOPOL[] = { "BOTH WAYS", "UP ONLY" };
static const char *const LFSHAPE[] = { "SINE", "TRIANGLE", "SAW", "RAMP", "SQUARE", "S&H", "SMOOTH" };
static const char *const LFRETRIG[] = { "FREE", "NOTE", "BAR" };
#define MO_HZ(id) { id, "Rate", "RATE", K_CONT, 0.02f, 40, 0.5147f, CV_EXP, U_HZ, PIC_LRATE, 0, 0 }     /* (1 Hz) */
#define MO_SRATE(id) { id, "Sync Rate", "SYNC RATE", K_CHOICE, 0, 16, 7, 0, 0, PIC_SPEED, 0, MORATE }
#define MO_DEPTH(id) { id, "Depth", "DEPTH", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_LEVEL, 0, 0 }
static const fd_param MO_LFO_PAR[] = {
    { 0, "Shape", "SHAPE", K_CHOICE, 0, 6, 0, 0, 0, PIC_LWAVE, 0, LFSHAPE },
    { 1, "Sync", "SYNC", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, 0, MOSYNC },
    MO_HZ(2), MO_SRATE(3),
    { 4, "Phase", "PHASE", K_CONT, 0, 360, 0, CV_LIN, U_NONE, PIC_DIR, 0, 0 },
    MO_DEPTH(5),
    { 6, "Shape Bend", "BEND", K_CONT, -100, 100, 0.5f, CV_LIN, U_PCT, PIC_PW, 0, 0 },
    { 7, "Retrigger", "RETRIGGER", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, LFRETRIG },
    { 8, "Fade In", "FADE IN", K_CONT, 0, 8000, 0, CV_LIN, U_MS, PIC_FADEIN, 0, 0 },
    { 9, "Polarity", "POLARITY", K_CHOICE, 0, 1, 0, 0, 0, PIC_DIR, 0, MOPOL },
};
static const fd_page MO_LFO_PAGE[] = { { "LFO", 8, { 0, 1, 2, 3, 5, 4, 6, 7 } }, { "MORE", 2, { 8, 9 } } };
static const char *const RDMODE[] = { "STEP", "GLIDE", "DRIFT", "NOTE" };
static const fd_param MO_RND_PAR[] = {
    { 0, "Mode", "MODE", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, 0, RDMODE },
    { 1, "Sync", "SYNC", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, 0, MOSYNC },
    MO_HZ(2), MO_SRATE(3),
    { 4, "Smooth", "SMOOTH", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_GLIDE, 0, 0 },
    MO_DEPTH(5),
    { 6, "Spread", "SPREAD", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_OCT2, 0, 0 },
    { 7, "Seed", "SEED", K_INT, 0, 99, 0, 0, 0, PIC_CHANCE, 0, 0 },
    { 8, "Polarity", "POLARITY", K_CHOICE, 0, 1, 0, 0, 0, PIC_DIR, 0, MOPOL },
};
static const fd_page MO_RND_PAGE[] = { { "RANDOM", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "MORE", 1, { 8 } } };
static const char *const ENTYPE[] = { "ADSR", "AHR", "ADHSR" };
static const char *const ENTRIG[] = { "NOTE", "LEGATO", "LOOP" };
static const char *const HELDW[] = { "HELD" };
#define MO_T(id, nm, lb, d, pic) { id, nm, lb, K_CONT, 1, 20000, d, CV_EXP, U_MS, pic, 0, 0 }
static const fd_param MO_ENV_PAR[] = {
    { 0, "Type", "TYPE", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, ENTYPE },
    MO_T(1, "Attack", "ATTACK", 0.2325f, PIC_AA),       /* 10 ms */
    MO_T(2, "Decay", "DECAY", 0.576f, PIC_AD),          /* 300 ms */
    { 3, "Hold", "HOLD", K_CONT, 1, 20000, 0.465f, CV_EXP, U_MS, PIC_LENGTH, PF_TOP, HELDW },    /* 100 ms; at its top, HELD: until the key is let go */
    { 4, "Sustain", "SUSTAIN", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_AS, 0, 0 },
    MO_T(5, "Release", "RELEASE", 0.6275f, PIC_AR),     /* 500 ms */
    { 6, "Curve", "CURVE", K_CONT, -100, 100, 0.5f, CV_LIN, U_PCT, PIC_PW, 0, 0 },
    MO_DEPTH(7),
    { 8, "Velocity", "VEL", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_VEL, 0, 0 },
    { 9, "Trigger", "TRIGGER", K_CHOICE, 0, 2, 0, 0, 0, PIC_MODE, 0, ENTRIG },
    { 10, "Polarity", "POLARITY", K_CHOICE, 0, 1, 1, 0, 0, PIC_DIR, 0, MOPOL },
};
static const fd_page MO_ENV_PAGE[] = { { "ENVELOPE", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "MORE", 3, { 8, 9, 10 } } };
static const fd_dev MOD_DEV[MO_N] = {
    { "", "", 0, 0, 0, 0, 0 },
    { "LFO", "LFO", MO_LFO_PAR, 10, MO_LFO_PAGE, 2, 0 },
    { "RANDOM", "Random", MO_RND_PAR, 9, MO_RND_PAGE, 2, 0 },
    { "ENVELOPE", "Envelope", MO_ENV_PAR, 11, MO_ENV_PAGE, 2, 0 },
};
const fd_dev *dev_mod(int kind) { return &MOD_DEV[kind > MO_NONE && kind < MO_N ? kind : 0]; }

static const fd_devtype TYPES[] = {
    { DT_STEP, 1, CAT_SEQ, &STEP_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_STEP, "step", &Q_STEP, 0, 0 },
    { DT_LANES, 1, CAT_SEQ, &LANES_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_LANES, "lanes", &Q_LANES, 0, 0 },
    { DT_TUMBLE, 1, CAT_SEQ, &TUM_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_TUMBLE, "tumble", &Q_TUMBLE, 0, 0 },
    { DT_SUB, 1, CAT_INSTRUMENT, &SYN_DEV, 1, 0, 0, 1, 1, 8, 1, EN_SUB, "sub", 0, 0, 0 },
    { DT_FM, 1, CAT_INSTRUMENT, &FM_DEV, 1, 0, 0, 1, 1, 8, 1, EN_FM, "fm", 0, 0, 0 },
    { DT_PLUCK, 2, CAT_INSTRUMENT, &PL_DEV, 1, 0, 0, 1, 1, 8, 1, EN_PLUCK, "pluck", 0, 0, 0 },
    { DT_MULTI, 1, CAT_INSTRUMENT, &MULTI_DEV, 1, 0, 0, 1, 2, 16, 1, EN_MULTI, "multi", 0, 0, 0 },
    { DT_ZONES, 1, CAT_INSTRUMENT, &ZONES_DEV, 1, 0, 0, 1, 2, 16, 1, EN_ZONES, "zones", 0, 0, 0 },     /* (its cost: MULTI's, until fd-bench says) */
    { DT_JUNE, 1, CAT_INSTRUMENT, &JUNE_DEV, 1, 0, 0, 1, 1, 6, 1, EN_JUNE, "june", 0, 0, 0 },           /* on the Move: INIT 61 us with all six sounding (2.1 % of a block), 82 with the chorus, 117 (4 %) with every value moving (docs/M0-AUDIT.md 814) */
    { DT_QUARTET, 3, CAT_INSTRUMENT, &QUARTET_DEV, 1, 0, 0, 1, 3, 4, 1, EN_QUARTET, "quartet", 0, 0, 0 },        /* fd-bench on the Move: 88 us with no cable, 126 us (4.3 % of a block) with all sixteen at audio rate */
    { DT_WAVES, 1, CAT_INSTRUMENT, &WAVES_DEV, 1, 0, 0, 1, 2, 6, 1, EN_WAVES, "waves", 0, 0, 0 },        /* fd-bench on the Move: 134 us with eight keys as it comes, 301 us (10.4 % of a block) at its worst; six voices, 16 readers */
    { DT_STRUM, 1, CAT_INSTRUMENT, &STRUM_DEV, 1, 0, 0, 1, 2, 6, 1, EN_STRUM, "strum", 0, 0, ST_BLOB },        /* fd-bench on the Move: 45 us as it comes, 55 us (1.9 % of a block) at its worst, the whole instrument */
    { DT_EVIL, 1, CAT_INSTRUMENT, &EVIL_DEV, 1, 0, 0, 1, 2, EV_NV, 1, EN_EVIL, "evil", 0, 0, EV_BLOB },        /* fd-bench on the Move: 130 us with eight keys as it comes, 162 us (5.6 % of a block) at its worst, every chip on */
    { DT_BRACKISH, 1, CAT_INSTRUMENT, &BRACKISH_DEV, 1, 0, 0, 1, 3, 8, 1, EN_BRACKISH, "brackish", 0, 0, BK_BLOB },     /* (on the Move 5.0% of a block as it comes, 7.5% at its worst) */
    { DT_BADREC, 1, CAT_INSTRUMENT, &BADREC_DEV, 1, 0, 0, 1, 3, 1, 1, EN_BADREC, "badrec", 0, 0, RX_BLOB },            /* (on the Move about 2.9% of a block among seven tracks that play, 85 us) */
    { DT_TONE, 1, CAT_INSTRUMENT, &TONE_DEV, 1, 0, 0, 1, 3, 8, 1, EN_TONE, "tone", 0, 0, 0 },          /* (its cost is a guess: not yet measured on the Move) */
    { DT_ELASTI, 1, CAT_INSTRUMENT, &ELASTI_DEV, 1, 0, 0, 1, 3, 9, 1, EN_ELASTI, "elasti", 0, 0, 0 },    /* (its cost is a guess: not yet measured on the Move) */
    { DT_SAMPLER, 4, CAT_INSTRUMENT, &SMP_DEV, 1, 0, 0, 1, 1, 8, 1, -1, "sampler", 0, 0, 0 },
    { DT_KIT, 1, CAT_INSTRUMENT, &RACK_DEV, 1, 0, 0, 1, 0, 0, 0, -1, "rack", 0, 0, 0 },
    { DT_PADSMP, 4, CAT_PAD, &PADSMP_DEV, 1, 0, 0, 1, 1, 1, 1, SRC_SAMPLE, "sampler", 0, 0, 0 },
    { DT_DRUM, 1, CAT_PAD, &DR_DEV, 1, 0, 0, 1, 2, 1, 1, SRC_DRUM, "drum", 0, 0, 0 },
    { DT_PADSTRIP, 1, CAT_STRIP, &STRIP_DEV, 0, 0, 1, 1, 0, 0, 1, -1, "strip", 0, 0, 0 },
    { DT_LOOP, 1, CAT_INSTRUMENT, &LOOP_DEV, 0, 0, 0, 1, 1, 1, 0, -2, "loop", 0, 0, 0 },
    { DT_DRIVE, 2, CAT_FX, &INS_DEV[IN_DRIVE], 0, 0, 1, 1, 2, 0, 1, IN_DRIVE, "drive", 0, 0, 0 },
    { DT_CRUSH, 1, CAT_FX, &INS_DEV[IN_CRUSH], 0, 0, 1, 1, 1, 0, 1, IN_CRUSH, "crush", 0, 0, 0 },
    { DT_FILTER, 1, CAT_FX, &INS_DEV[IN_FILTER], 0, 0, 1, 1, 1, 0, 1, IN_FILTER, "filter", 0, 0, 0 },
    { DT_COMP, 1, CAT_FX, &INS_DEV[IN_COMP], 0, 0, 1, 1, 1, 0, 1, IN_COMP, "comp", 0, 0, 0 },
    { DT_EQ, 1, CAT_FX, &INS_DEV[IN_EQ], 0, 0, 1, 1, 1, 0, 1, IN_EQ, "eq", 0, 0, 0 },
    { DT_TREM, 1, CAT_FX, &INS_DEV[IN_TREM], 0, 0, 1, 1, 1, 0, 1, IN_TREM, "", 0, 0, 0 },
    { DT_CHORUS_INS, 2, CAT_FX, &INS_DEV[IN_CHORUS], 0, 0, 1, 1, 2, 0, 1, IN_CHORUS, "chorusfx", 0, 0, 0 },
    { DT_GATE, 2, CAT_FX, &INS_DEV[IN_GATE], 0, 0, 1, 1, 1, 0, 1, IN_GATE, "gate", 0, 0, 0 },
    { DT_DELAY_INS, 1, CAT_FX, &INS_DEV[IN_DELAY], 0, 0, 1, 1, 1, 0, 1, IN_DELAY, "delayfx", 0, 0, 0 },
    { DT_REVERB_INS, 2, CAT_FX, &INS_DEV[IN_REVERB], 0, 0, 1, 1, 2, 0, 1, IN_REVERB, "reverbfx", 0, 0, 0 },       /* (on the Move HALL 4.1% of a block, CLASSIC 3.5%: dearer than its class, which stays, or a song with many opens with some off: 780) */
    { DT_LOFI, 1, CAT_FX, &INS_DEV[IN_LOFI], 0, 0, 1, 1, 2, 0, 1, IN_LOFI, "lofi", 0, 0, 0 },
    { DT_UTIL, 1, CAT_FX, &INS_DEV[IN_UTIL], 0, 0, 1, 1, 1, 0, 1, IN_UTIL, "utility", 0, 0, 0 },          /* (docs/DEVICES-PLAN.md 10) */
    { DT_WIDTH, 1, CAT_FX, &INS_DEV[IN_WIDTH], 0, 0, 1, 1, 1, 0, 1, IN_WIDTH, "widthfx", 0, 0, 0 },
    { DT_SCOPE, 2, CAT_FX, &INS_DEV[IN_SCOPE], 0, 0, 1, 1, 1, 0, 1, IN_SCOPE, "scope", 0, 0, 2 },        /* (its block: whether the OPTIONS tab is open, TIME's other setting: 10.11, 10.12) */
    { DT_SPECTRUM, 1, CAT_FX, &INS_DEV[IN_SPECTRUM], 0, 0, 1, 1, 1, 0, 1, IN_SPECTRUM, "spectrum", 0, 0, 0 },
    { DT_EQ8, 2, CAT_FX, &INS_DEV[IN_EQ8], 0, 0, 1, 1, 2, 0, 1, IN_EQ8, "eq8", 0, 0, E8_N },      /* (its bands' and switches' numbers beside its values) */      /* (0.58% of a block on the Move with everything in it at work: docs/M0-AUDIT.md 37) */
    /* the four the review asked for (docs/mockups/fx/NOTES.md, New effects). Costs measured here and scaled by 15 for the Move: tools/newfxtest.c */
    { DT_LGATE, 1, CAT_FX, &INS_DEV[IN_LGATE], 0, 0, 1, 1, 1, 0, 1, IN_LGATE, "levelgate", 0, 0, 0 },
    { DT_STUTTER, 1, CAT_FX, &INS_DEV[IN_STUTTER], 0, 0, 1, 1, 1, 0, 1, IN_STUTTER, "stutter", 0, 0, 0 },
    { DT_RESON, 1, CAT_FX, &INS_DEV[IN_RESON], 0, 0, 1, 1, 2, 0, 1, IN_RESON, "resonator", 0, 0, 0 },     /* (fd-bench --devices: 1.9 us here, 28 us on the Move by its factor) */
    { DT_PITCH, 1, CAT_FX, &INS_DEV[IN_PITCH], 0, 0, 1, 1, 2, 0, 1, IN_PITCH, "pitch", 0, 0, 0 },         /* (1.2 us here, 17 us on the Move; its worst block, a match: tools/newfxtest.c) */
    /* Elasticat's effect machines (elasti_fx.c). Their cost is a guess: not yet measured on the Move */
    { DT_ECF + 0, 1, CAT_FX, &ECF_DEV[0], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 0, "ecdelay", 0, 0, 0 },
    { DT_ECF + 1, 1, CAT_FX, &ECF_DEV[1], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 1, "ecverb", 0, 0, 0 },
    { DT_ECF + 2, 1, CAT_FX, &ECF_DEV[2], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 2, "eclofi", 0, 0, 0 },
    { DT_ECF + 3, 1, CAT_FX, &ECF_DEV[3], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 3, "eccomp", 0, 0, 0 },
    { DT_ECF + 4, 2, CAT_FX, &ECF_DEV[4], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 4, "ecdestroy", 0, 0, 0 },
    { DT_ECF + 5, 2, CAT_FX, &ECF_DEV[5], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 5, "ececho", 0, 0, 0 },
    { DT_ECF + 6, 2, CAT_FX, &ECF_DEV[6], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 6, "ecbhole", 0, 0, 0 },
    { DT_ECF + 7, 1, CAT_FX, &ECF_DEV[7], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 7, "ecchorus", 0, 0, 0 },
    { DT_ECF + 8, 1, CAT_FX, &ECF_DEV[8], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 8, "ecflanger", 0, 0, 0 },
    { DT_ECF + 9, 2, CAT_FX, &ECF_DEV[9], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 9, "ecphaser", 0, 0, 0 },
    { DT_ECF + 10, 1, CAT_FX, &ECF_DEV[10], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 10, "ecdjeq", 0, 0, 0 },
    { DT_ECF + 11, 1, CAT_FX, &ECF_DEV[11], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 11, "ecduck", 0, 0, 0 },
    { DT_ECF + 12, 1, CAT_FX, &ECF_DEV[12], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 12, "ectape", 0, 0, 0 },
    { DT_ECF + 13, 2, CAT_FX, &ECF_DEV[13], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 13, "eccass", 0, 0, 0 },
    { DT_ECF + 14, 1, CAT_FX, &ECF_DEV[14], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 14, "ecmotion", 0, 0, 0 },
    { DT_ECF + 15, 2, CAT_FX, &ECF_DEV[15], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 15, "ecrings", 0, 0, 0 },
    { DT_ECF + 16, 1, CAT_FX, &ECF_DEV[16], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 16, "eclimit", 0, 0, 0 },
    { DT_DELAY, 1, CAT_RETURN, &DELAY_DEV, 0, 0, 1, 1, 1, 0, 0, 0, "delay", 0, 0, 0 },
    { DT_REVERB, 1, CAT_RETURN, &REVERB_DEV, 0, 0, 1, 1, 2, 0, 0, 1, "reverb", 0, 0, 0 },
    { DT_CHORUS, 2, CAT_RETURN, &CHORUS_DEV, 0, 0, 1, 1, 1, 0, 0, 2, "chorus", 0, 0, 0 },
    { DT_MASTER, 1, CAT_RETURN, &MASTER_DEV, 0, 0, 1, 1, 1, 0, 0, 3, "master", 0, 0, 0 },
    { DT_MIX, 1, CAT_MIX, &MIX_DEV, 0, 0, 1, 1, 0, 0, 1, -1, "mix", 0, 0, 0 },      /* (a step can lock its level, pan and sends: core.h, LANE_*) */
    /* the MIDI effects: notes in, notes out, no sound. Cost class 0: nothing of theirs is per sample, and fd-bench finds none (docs/M0-AUDIT.md 140) */
    { DT_MONITOR, 1, CAT_MIDI, &MFX_DEV[MZ_MONITOR], 1, 1, 0, 0, 0, 0, 0, MZ_MONITOR, "monitor", 0, &Z_OPS[MZ_MONITOR], 0 },
    { DT_TRANSPOSE, 1, CAT_MIDI, &MFX_DEV[MZ_TRANSPOSE], 1, 1, 0, 0, 0, 0, 1, MZ_TRANSPOSE, "transpose", 0, &Z_OPS[MZ_TRANSPOSE], 0 },
    { DT_SCALE, 2, CAT_MIDI, &MFX_DEV[MZ_SCALE], 1, 1, 0, 0, 0, 0, 1, MZ_SCALE, "scale", 0, &Z_OPS[MZ_SCALE], 0 },
    { DT_CHANCE, 1, CAT_MIDI, &MFX_DEV[MZ_CHANCE], 1, 1, 0, 0, 0, 0, 1, MZ_CHANCE, "chance", 0, &Z_OPS[MZ_CHANCE], 0 },
    { DT_MONO, 1, CAT_MIDI, &MFX_DEV[MZ_MONO], 1, 1, 0, 0, 0, 0, 1, MZ_MONO, "mono", 0, &Z_OPS[MZ_MONO], 0 },
    { DT_HARMONIZE, 1, CAT_MIDI, &MFX_DEV[MZ_HARMONIZE], 1, 1, 0, 0, 0, 0, 1, MZ_HARMONIZE, "harmonize", 0, &Z_OPS[MZ_HARMONIZE], 0 },
    { DT_ARP, 1, CAT_MIDI, &MFX_DEV[MZ_ARP], 1, 1, 0, 0, 0, 0, 1, MZ_ARP, "arp", 0, &Z_OPS[MZ_ARP], 32 },         /* its patterns: 16 mod steps, 16 transpose steps */
    { DT_REPEAT, 1, CAT_MIDI, &MFX_DEV[MZ_REPEAT], 1, 1, 0, 0, 0, 0, 1, MZ_REPEAT, "repeat", 0, &Z_OPS[MZ_REPEAT], 0 },
    { DT_CHORD, 2, CAT_MIDI, &MFX_DEV[MZ_CHORD], 1, 1, 0, 0, 0, 0, 1, MZ_CHORD, "chord", 0, &Z_OPS[MZ_CHORD], 6 },    /* CUSTOM's six offsets */
    { DT_RANDOM, 1, CAT_MIDI, &MFX_DEV[MZ_RANDOM], 1, 1, 0, 0, 0, 0, 1, MZ_RANDOM, "randomnote", 0, &Z_OPS[MZ_RANDOM], 0 },
    { DT_SELECT, 1, CAT_MIDI, &MFX_DEV[MZ_SELECT], 1, 1, 0, 0, 0, 0, 1, MZ_SELECT, "select", 0, &Z_OPS[MZ_SELECT], 0 },
    { DT_CROOT, 1, CAT_MIDI, &MFX_DEV[MZ_CROOT], 1, 1, 0, 0, 0, 0, 1, MZ_CROOT, "choralroot", 0, &Z_OPS[MZ_CROOT], 208 },     /* the chord keys, the modes' own values, 64 chord pads */
    { DT_RAKE, 1, CAT_MIDI, &MFX_DEV[MZ_RAKE], 1, 1, 0, 0, 0, 0, 1, MZ_RAKE, "rake", 0, &Z_OPS[MZ_RAKE], 4 },                 /* the hand's pushes and stops */
    { DT_GRIII, 2, CAT_MIDI, &MFX_DEV[MZ_GRIII], 1, 1, 0, 0, 0, 0, 1, MZ_GRIII, "griii", 0, &Z_OPS[MZ_GRIII], 50 },           /* each voice's values, scene B (its map's X and Y last: 11.15) */
    { DT_HSCOPE, 1, CAT_MIDI, &MFX_DEV[MZ_HSCOPE], 1, 1, 0, 0, 0, 0, 0, MZ_HSCOPE, "harmonoscope", 0, &Z_OPS[MZ_HSCOPE], 0 },
    /* the modulators: no ports, a number a stretch. Cost class 0: a few sums a stretch (docs/DEVICES-PLAN.md 3) */
    { DT_LFO, 1, CAT_MOD, &MOD_DEV[MO_LFO], 0, 0, 0, 0, 0, 0, 0, MO_LFO, "lfo", 0, 0, 0 },
    { DT_MRANDOM, 1, CAT_MOD, &MOD_DEV[MO_RANDOM], 0, 0, 0, 0, 0, 0, 0, MO_RANDOM, "modrandom", 0, 0, 0 },
    { DT_ENV, 1, CAT_MOD, &MOD_DEV[MO_ENV], 0, 0, 0, 0, 0, 0, 0, MO_ENV, "envelope", 0, 0, 0 },
};
#define NTYPES ((int)(sizeof TYPES / sizeof TYPES[0]))

/* ------------------------------------------------------------------ kinds from outside (core.h, device.h)
 * A registered device gets a row like the ones above, made from its own description: its values become a table of
 * the engine's kind, with one page holding them all. An effect's number in a track's chain is IN_N and up, a MIDI
 * effect's in its zone MZ_N and up; its type number is 1000 and up. All are this run's only: what lasts is its uid. */
_Static_assert((int)FD_V_CONT == (int)K_CONT && (int)FD_V_TOGGLE == (int)K_TOGGLE && (int)FD_C_LIN == (int)CV_LIN && (int)FD_C_GAIN == (int)CV_GAIN && (int)FD_U_NONE == (int)U_NONE && (int)FD_U_SEMI == (int)U_SEMI, "device.h and core.h number a value's kind, curve and unit alike");
static fd_devtype EXT[FD_NEXT];
static fd_dev EXTDEV[FD_NEXT];
#define EXT_NPAGE (FD_NINSTV / 8)
static fd_param EXTPAR[FD_NEXT][FD_NINSTV];             /* an effect has up to FD_INSP values, an instrument up to FD_NINSTV: the room a track (or a kit's pad) has for them */
static fd_page EXTPAGE[FD_NEXT][EXT_NPAGE];             /* eight to a page, as the Move's screen shows them */
static char EXTUID[FD_NEXT][32];
static const struct fd_fxclass *EXTFX[FD_NEXT];
static const struct fd_inclass *EXTIN[FD_NEXT];
static const struct fd_miclass *EXTMI[FD_NEXT];
static uint32_t EXTVER[FD_NEXT], EXTFLAGS[FD_NEXT];
_Static_assert(FD_NINSTV <= FD_NSYNV && FD_NINSTV <= 256 && FD_INSP <= FD_NINSTV && FD_NINSTV % 8 == 0, "an instrument's values fit a track's room for them, and an id is a byte");
static int g_next;

static int refuse(char *why, int cap, const char *text)
{
    if (why)
        snprintf(why, (size_t)cap, "%s", text);
    return 0;
}
int r_register(const fd_devdesc *d, char *why, int cap)
{
    const int k = g_next;
    const fd_miclass *mi;
    uint32_t size;
    int i, j;
    if (!d || d->api != FD_DEVICE_API)
        return refuse(why, cap, "it was made for another draft of the device interface");
    mi = d->flags & FD_DEV_MIDI ? d->mi : 0;            /* (a description from before MIDI effects ends at its flags) */
    if (k >= FD_NEXT)
        return refuse(why, cap, "no room: too many devices from outside are loaded");
    if (!d->uid || !d->uid[0] || strlen(d->uid) > 31 || !d->name || !d->name[0] || strlen(d->name) > 12 || !d->say)
        return refuse(why, cap, "it needs a uid of at most 31 characters, a name of at most 12, and words to say");
    for (i = 0; d->uid[i]; i++)
        if (!((d->uid[i] >= 'a' && d->uid[i] <= 'z') || (d->uid[i] >= '0' && d->uid[i] <= '9') || d->uid[i] == '.' || d->uid[i] == '-'))
            return refuse(why, cap, "its uid may hold small letters, digits, dots and dashes only");
    if (r_type_uid(d->uid))
        return refuse(why, cap, "a device of that uid is loaded already");
    if ((d->flags & FD_DEV_MIDI) && (!mi || d->fx || d->in))
        return refuse(why, cap, "a MIDI effect gives its own calls (mi), and is not an effect or an instrument too");
    if (!mi && !d->in == !d->fx)
        return refuse(why, cap, "it must be an effect, an instrument or a MIDI effect, and only one of them");
    if (mi && (!mi->run || mi->state_size < 1 || mi->state_size > 32u * 1024 * 1024))
        return refuse(why, cap, "a MIDI effect needs a run call and a state of 1 byte to 32 megabytes");
    if (mi && !mi->reset && mi->state_size > 65536)
        return refuse(why, cap, "a MIDI effect with a state of more than 64 kilobytes needs a reset call");
    if (mi && (mi->takes & ~(uint32_t)(FD_TAKE_BEND | FD_TAKE_PRESS | FD_TAKE_CC | FD_TAKE_CLOCK | FD_TAKE_EACH)))
        return refuse(why, cap, "it asks to be given something this draft does not know");
    if (d->fx && (!d->fx->process || d->fx->state_size < 1 || d->fx->state_size > 32u * 1024 * 1024))
        return refuse(why, cap, "an effect needs a process call and a state of 1 byte to 32 megabytes");
    if (d->in && (!d->in->note_on || !d->in->note_off || !d->in->all_off || !d->in->render || d->in->state_size < 1 || d->in->state_size > 32u * 1024 * 1024))
        return refuse(why, cap, "an instrument needs its four calls (note on, note off, all off, render) and a state of 1 byte to 32 megabytes");
    if (d->nval > (d->in ? FD_NINSTV : FD_NVAL) || (d->nval && !d->val))
        return refuse(why, cap, d->in ? "an instrument has at most 128 values" : "an effect has at most sixteen values");
    if (d->fx && (d->flags & FD_DEV_EACH))
        return refuse(why, cap, "an effect hears no notes, so it has no use for each note's bend and pressure");
    if ((d->flags & FD_DEV_SHAPE) && (!d->in || !(d->flags & FD_DEV_EACH)))
        return refuse(why, cap, "only an instrument that takes each note's bend and pressure takes a shaped note's");
    if ((d->flags & ~(uint32_t)(FD_DEV_PAD | FD_DEV_PRESS | FD_DEV_MIDI | FD_DEV_EACH | FD_DEV_SHAPE)) || ((d->flags & (FD_DEV_PAD | FD_DEV_PRESS)) && !d->in))
        return refuse(why, cap, "it asks for something this draft does not know, or an effect asks to be a pad's sound");
    for (i = 0; i < d->nval; i++) {
        const fd_valdesc *q = &d->val[i];
        if (q->id >= (d->in ? FD_NINSTV : FD_NVAL) || !q->name || !q->label || !q->label[0] || strlen(q->label) > 10 || q->kind > FD_V_TOGGLE || q->curve > FD_C_GAIN || q->unit > FD_U_SEMI)
            return refuse(why, cap, "a value needs an id inside the row, a name, a label of at most ten, and a kind, curve and unit the engine knows");
        if (!(q->max > q->min) || (q->kind == FD_V_CONT && (q->def < 0 || q->def > 1)) || (q->kind != FD_V_CONT && (q->def < q->min || q->def > q->max)))
            return refuse(why, cap, "a value's max must be above its min, and what it starts at must lie inside");
        if (q->kind == FD_V_CONT && q->curve == FD_C_EXP && !(q->min > 0))
            return refuse(why, cap, "a value laid out by ratio needs a min above nothing");
        if (q->kind == FD_V_CHOICE && (!q->choices || q->min != 0 || q->max > 31))
            return refuse(why, cap, "a choice needs its words, from 0, and at most 32 of them");
        for (j = 0; j < i; j++)
            if (d->val[j].id == q->id)
                return refuse(why, cap, "two of its values have the same id");
    }
    for (i = 0; i < d->nval; i++) {                     /* its description as a table of the engine's own kind */
        const fd_valdesc *q = &d->val[i];
        const fd_param p = { q->id, q->name, q->label, q->kind, q->min, q->max, q->def, q->curve, q->unit, PIC_BAR, PF_LOCK, q->choices };
        EXTPAR[k][i] = p;
        EXTPAGE[k][i / 8].ids[i % 8] = q->id;           /* its values eight to a page, as the Move's screen shows them; the page in a browser shows them all */
        EXTPAGE[k][i / 8].n = (uint8_t)(i % 8 + 1);
    }
    {
        static const char *const PAGE[EXT_NPAGE] = { "MAIN", "PAGE 2", "PAGE 3", "PAGE 4", "PAGE 5", "PAGE 6", "PAGE 7", "PAGE 8",
                                                     "PAGE 9", "PAGE 10", "PAGE 11", "PAGE 12", "PAGE 13", "PAGE 14", "PAGE 15", "PAGE 16" };
        for (i = 0; i < EXT_NPAGE; i++)
            EXTPAGE[k][i].name = PAGE[i];
    }
    size = mi ? mi->state_size : d->in ? d->in->state_size : d->fx->state_size;
    if (pool_of(size) < 0)    /* where its state will come from (pool.c): no room for another size, it cannot have one */
        return refuse(why, cap, "no room: too many sizes of state are in use already");
    EXTDEV[k].name = d->name, EXTDEV[k].say = d->say, EXTDEV[k].par = EXTPAR[k], EXTDEV[k].npar = d->nval, EXTDEV[k].page = EXTPAGE[k], EXTDEV[k].npage = d->nval ? (d->nval + 7) / 8 : 1, EXTDEV[k].front = 0;
    snprintf(EXTUID[k], sizeof EXTUID[k], "%s", d->uid);
    EXTFX[k] = d->fx, EXTIN[k] = d->in, EXTMI[k] = mi;
    EXTVER[k] = d->version ? d->version : 1, EXTFLAGS[k] = d->flags;
    memset(&EXT[k], 0, sizeof EXT[k]);
    EXT[k].type = (uint16_t)(1000 + k), EXT[k].version = 1, EXT[k].dev = &EXTDEV[k];
    EXT[k].cost = (uint8_t)(d->cost < 1 ? 1 : d->cost > 3 ? 3 : d->cost), EXT[k].lock = 1, EXT[k].panel = "";
    if (d->in)                                          /* an instrument: notes in, sound out; the number a synth track knows it by */
        EXT[k].category = CAT_INSTRUMENT, EXT[k].ev_in = 1, EXT[k].audio_out = 1, EXT[k].voices = 8, EXT[k].kind = (int8_t)(EN_N + k);
    else if (mi)                                        /* a MIDI effect: notes in and out. A light one counts for nothing, as the engine's own; the others a class less than an effect */
        EXT[k].category = CAT_MIDI, EXT[k].ev_in = EXT[k].ev_out = 1, EXT[k].cost--, EXT[k].kind = (int8_t)(MZ_N + k);
    else
        EXT[k].category = CAT_FX, EXT[k].audio_in = EXT[k].audio_out = 1, EXT[k].kind = (int8_t)(IN_N + k);
    g_next++;
    return 1;
}
const fd_devtype *r_type_uid(const char *uid)
{
    int i;
    for (i = 0; i < g_next && uid; i++)
        if (!strcmp(EXTUID[i], uid))
            return &EXT[i];
    return 0;
}
const char *r_uid(const fd_devtype *y) { return y >= EXT && y < EXT + g_next ? EXTUID[y - EXT] : 0; }
uint32_t r_ver(const fd_devtype *y) { return y >= EXT && y < EXT + g_next ? EXTVER[y - EXT] : y ? y->version : 0; }
int r_eachin(int engine) { return engine >= EN_N && engine < EN_N + g_next && EXTIN[engine - EN_N] && (EXTFLAGS[engine - EN_N] & FD_DEV_EACH); }
int r_shapein(int engine) { return r_eachin(engine) && (EXTFLAGS[engine - EN_N] & FD_DEV_SHAPE); }
int r_padable(int engine) { return engine >= EN_N && engine < EN_N + g_next && EXTIN[engine - EN_N] && (EXTFLAGS[engine - EN_N] & FD_DEV_PAD); }
const struct fd_fxclass *r_fxclass(int kind) { return kind >= IN_N && kind < IN_N + g_next ? EXTFX[kind - IN_N] : 0; }
const struct fd_inclass *r_inclass(int engine) { return engine >= EN_N && engine < EN_N + g_next ? EXTIN[engine - EN_N] : 0; }
const struct fd_miclass *r_miclass(int kind) { return kind >= MZ_N && kind < MZ_N + g_next ? EXTMI[kind - MZ_N] : 0; }
const fd_dev *dev_mfx(int kind) { return r_miclass(kind) ? &EXTDEV[kind - MZ_N] : &MFX_DEV[kind > MZ_NONE && kind < MZ_N ? kind : 0]; }
int r_mfxs(void) { return MZ_N + g_next; }              /* one past the last number a MIDI effect may have; not every number past the engine's own is one */
int r_engines(void) { return EN_N + g_next; }           /* one past the last number an instrument may have; not every number past the engine's own is one */

int r_type_n(void) { tn_setup(), el_setup(); return NTYPES + g_next; }
const fd_devtype *r_type_at(int i) { return i >= 0 && i < NTYPES ? &TYPES[i] : i >= NTYPES && i < NTYPES + g_next ? &EXT[i - NTYPES] : 0; }
const fd_devtype *r_type(int type)
{
    int i;
    for (i = 0; i < NTYPES + g_next; i++)
        if (r_type_at(i)->type == type)
            return r_type_at(i);
    return 0;
}
const fd_devtype *r_type_ins(int kind)
{
    int i;
    for (i = 0; i < NTYPES + g_next; i++)
        if (r_type_at(i)->category == CAT_FX && r_type_at(i)->kind == kind)
            return r_type_at(i);
    return 0;
}
int r_retired(int kind) { return kind == IN_TREM || kind == IN_ECF + 0 || kind == IN_ECF + 2 || kind == IN_ECF + 3 || kind == IN_ECF + 7; }

/* The effects' factory presets: ECHO's CAT DELAY (docs/mockups/fx/NOTES.md), the retired CAT DELAY as it came, which
 * is ECHO at OFFSET 0, STEREO, WOBBLE 0 to the bit: TIME 1/4, FEEDBACK 30 %, TONE 100 % (18 kHz), MIX 50 %, FREEZE off.
 * Values by id, as the device keeps them */
static const struct { int kind; const char *name; int n; struct { uint8_t id; float v; } v[RVB_NP]; } FXPRE[] = {
    { IN_ECF + 5, "CAT DELAY", 8, { { 0, 8 }, { 1, 0.5f }, { 2, 38 / 127.0f }, { 3, 0 }, { 4, 1 }, { 5, 0 }, { 6, 0.5f }, { 7, 0 } } },
    /* REVERB's (docs/M0-AUDIT.md 780): DRY/WET as a track wants it; on a return the return's own stays (core/cmd.c) */
    { IN_REVERB, "JUST ENOUGH", RVB_NP, { { 0, 0.5f }, { 1, 0.5857f }, { 2, 0.5f }, { 3, 0.11f }, { 4, 0.14f }, { 5, 0.5617f }, { 6, 0.3f }, { 7, 0 }, { 8, 0.7335f }, { 9, 0.4534f }, { 10, 0.5f }, { 11, 0.75f }, { 12, 0.5f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "DRUM GLUE", RVB_NP, { { 0, 0.4f }, { 1, 0.2238f }, { 2, 0.45f }, { 3, 0.02f }, { 4, 0.16f }, { 5, 0.613f }, { 6, 0.1f }, { 7, 1 }, { 8, 0.6726f }, { 9, 0.4037f }, { 10, 0.6f }, { 11, 0.85f }, { 12, 0.45f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "SNARE HEAVEN", RVB_NP, { { 0, 0.55f }, { 1, 0.5079f }, { 2, 0.35f }, { 3, 0.14f }, { 4, 0.2f }, { 5, 0.7087f }, { 6, 0.2f }, { 7, 2 }, { 8, 0.8004f }, { 9, 0.2925f }, { 10, 0.5f }, { 11, 0.9f }, { 12, 0.55f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "SMALL WOODEN ROOM", RVB_NP, { { 0, 0.2f }, { 1, 0.1693f }, { 2, 0.65f }, { 3, 0.01f }, { 4, 0.2f }, { 5, 0.458f }, { 6, 0.05f }, { 7, 1 }, { 8, 0.5691f }, { 9, 0.661f }, { 10, 0.75f }, { 11, 0.6f }, { 12, 0.4f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "BERLIN CONCRETE", RVB_NP, { { 0, 0.85f }, { 1, 0.6772f }, { 2, 0.6f }, { 3, 0.175f }, { 4, 0.2f }, { 5, 0.5151f }, { 6, 0.15f }, { 7, 3 }, { 8, 0.5372f }, { 9, 0.7925f }, { 10, 0.6f }, { 11, 0.55f }, { 12, 0.6f }, { 13, 0.35f }, { 14, 0.5268f } } },
    { IN_REVERB, "RHODES AT MIDNIGHT", RVB_NP, { { 0, 0.6f }, { 1, 0.6069f }, { 2, 0.6f }, { 3, 0.15f }, { 4, 0.22f }, { 5, 0.5886f }, { 6, 0.55f }, { 7, 2 }, { 8, 0.5981f }, { 9, 0.5f }, { 10, 0.5f }, { 11, 0.85f }, { 12, 0.6f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "DIGITAL 1987", RVB_NP, { { 0, 0.6f }, { 1, 0.5079f }, { 2, 0.15f }, { 3, 0.225f }, { 4, 0.2f }, { 5, 0.6456f }, { 6, 0.7f }, { 7, 4 }, { 8, 0.8809f }, { 9, 0.4037f }, { 10, 0.45f }, { 11, 0.5f }, { 12, 0.7f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "JAPANESE AMBIENT", RVB_NP, { { 0, 0.7f }, { 1, 0.8684f }, { 2, 0.55f }, { 3, 0.3f }, { 4, 0.3f }, { 5, 0.613f }, { 6, 0.5f }, { 7, 5 }, { 8, 0.6496f }, { 9, 0.4037f }, { 10, 0.3f }, { 11, 0.9f }, { 12, 0.65f }, { 13, 0.2f }, { 14, 0.677f } } },
    { IN_REVERB, "TOMORROW'S HARVEST", RVB_NP, { { 0, 0.8f }, { 1, 0.7604f }, { 2, 0.8f }, { 3, 0.2f }, { 4, 0.3f }, { 5, 0.5316f }, { 6, 0.9f }, { 7, 0 }, { 8, 0.4456f }, { 9, 0.7297f }, { 10, 0.35f }, { 11, 0.85f }, { 12, 0.55f }, { 13, 0 }, { 14, 0.4001f } } },
    { IN_REVERB, "CATHEDRAL OF GLASS", RVB_NP, { { 0, 1 }, { 1, 0.901f }, { 2, 0.2f }, { 3, 0.275f }, { 4, 0.26f }, { 5, 0.6557f }, { 6, 0.35f }, { 7, 0 }, { 8, 0.904f }, { 9, 0.2925f }, { 10, 0.4f }, { 11, 0.9f }, { 12, 0.65f }, { 13, 0 }, { 14, 0.4001f } } },
};
#define NFXPRE ((int)(sizeof FXPRE / sizeof FXPRE[0]))
static int fxpre_at(int kind, int i)                    /* the i'th of the kind's, in the table; -1: none */
{
    int j;
    for (j = 0; j < NFXPRE; j++)
        if (FXPRE[j].kind == kind && i-- == 0)
            return j;
    return -1;
}
int dev_fx_preset_n(int kind)
{
    int j, n = 0;
    for (j = 0; j < NFXPRE; j++)
        n += FXPRE[j].kind == kind;
    return n;
}
const char *dev_fx_preset_name(int kind, int i) { const int j = fxpre_at(kind, i); return j < 0 ? "" : FXPRE[j].name; }
int dev_fx_preset(int kind, int i, float *out, int cap)
{
    const int j = fxpre_at(kind, i);
    int k;
    if (j < 0)
        return 0;
    dev_defaults(dev_insert(kind), out, cap);           /* (what it does not say: as a new one has it) */
    for (k = 0; k < FXPRE[j].n; k++)
        if (FXPRE[j].v[k].id < cap)                     /* (every one there now was written with DRY/WET, not the MIX before it: 233, 780) */
            out[FXPRE[j].v[k].id] = FXPRE[j].v[k].v;
    return 1;
}

const fd_devtype *r_type_mfx(int kind)
{
    int i;
    if (kind >= MZ_N)
        return r_miclass(kind) ? &EXT[kind - MZ_N] : 0;
    for (i = 0; i < NTYPES; i++)
        if (TYPES[i].category == CAT_MIDI && TYPES[i].kind == kind)
            return &TYPES[i];
    return 0;
}
const fd_devtype *r_type_mod(int kind)
{
    int i;
    for (i = 0; i < NTYPES; i++)
        if (TYPES[i].category == CAT_MOD && TYPES[i].kind == kind)
            return &TYPES[i];
    return 0;
}
const fd_devtype *r_type_seq(int kind)
{
    int i;
    for (i = 0; i < NTYPES; i++)
        if (TYPES[i].category == CAT_SEQ && TYPES[i].kind == kind)
            return &TYPES[i];
    return kind == SQ_AUDIO ? 0 : &TYPES[0];            /* an audio track has no sequencer device */
}
const fd_dev *dev_tumble(void) { return &TUM_DEV; }
/* (an instrument from outside is in the same rows as an effect from outside: only some rows are instruments) */
#define EXT_ENGINE(e) ((e) >= EN_N && (e) < EN_N + g_next && EXTIN[(e) - EN_N])
static const fd_dev NOSRC_DEV = { "ADD DEVICE", "No instrument yet", 0, 0, 0, 0, 0 };  /* an empty track's place for one (docs/M0-AUDIT.md 93) */
const fd_dev *dev_loop(void) { return &LOOP_DEV; }
int r_is_engine(int e) { return (e >= 0 && e < EN_N) || EXT_ENGINE(e); }
const fd_devtype *r_type_engine(int engine) { return EXT_ENGINE(engine) ? &EXT[engine - EN_N] : r_type(engine == EN_FM ? DT_FM : engine == EN_PLUCK ? DT_PLUCK : engine == EN_MULTI ? DT_MULTI : engine == EN_ZONES ? DT_ZONES : engine == EN_TONE ? DT_TONE : engine == EN_ELASTI ? DT_ELASTI : engine == EN_JUNE ? DT_JUNE : engine == EN_QUARTET ? DT_QUARTET : engine == EN_WAVES ? DT_WAVES : engine == EN_STRUM ? DT_STRUM : engine == EN_EVIL ? DT_EVIL : engine == EN_BRACKISH ? DT_BRACKISH : engine == EN_BADREC ? DT_BADREC : DT_SUB); }

/* an engine's or an effect's first values, from its table: what m_engine_set and m_insert_set start from */
void dev_defaults(const fd_dev *d, float *out, int cap)
{
    int i;
    for (i = 0; i < d->npar; i++)
        if (d->par[i].id < cap)
            out[d->par[i].id] = d->par[i].def;
}
const fd_dev *dev_engine(int engine) { tn_setup(), el_setup(); return EXT_ENGINE(engine) ? &EXTDEV[engine - EN_N] : engine == EN_FM ? &FM_DEV : engine == EN_PLUCK ? &PL_DEV : engine == EN_MULTI ? &MULTI_DEV : engine == EN_ZONES ? &ZONES_DEV : engine == EN_TONE ? &TONE_DEV : engine == EN_ELASTI ? &ELASTI_DEV : engine == EN_JUNE ? &JUNE_DEV : engine == EN_QUARTET ? &QUARTET_DEV : engine == EN_WAVES ? &WAVES_DEV : engine == EN_STRUM ? &STRUM_DEV : engine == EN_EVIL ? &EVIL_DEV : engine == EN_BRACKISH ? &BRACKISH_DEV : engine == EN_BADREC ? &BADREC_DEV : &SYN_DEV; }
const fd_dev *dev_insert(int kind) { return kind >= IN_N && kind < IN_N + g_next ? &EXTDEV[kind - IN_N] : kind >= IN_ECF && kind < IN_UTIL ? &ECF_DEV[kind - IN_ECF] : &INS_DEV[kind < 0 || kind >= IN_N ? 0 : kind]; }
const fd_dev *dev_drum(void) { return &DR_DEV; }
const fd_dev *dev_fx(int dv) { return dv == DV_DELAY ? &DELAY_DEV : dv == DV_REVERB ? &REVERB_DEV : dv == DV_CHORUS ? &CHORUS_DEV : dv == DV_MASTER ? &MASTER_DEV : &NONE_DEV; }

const fd_dev *dev_pads_keys(int track) { return P.t[track].type == TY_SYNTH && P.t[track].engine == EN_JUNE ? &PADJ_DEV : &PAD_DEV; }     /* the pads of a track with notes: the list's greyed cards on a kit are of these too (793) */
const fd_dev *dev_of(int track, int dv)
{
    const int ty = P.t[track].type;
    switch (dv) {
    case DV_PADS: return ty == TY_KIT ? &KITPAD_DEV : dev_pads_keys(track);
    case DV_SEQ: return &SEQ_DEV;
    case DV_SOUND:
        if (ty == TY_SYNTH)
            return dev_engine(P.t[track].engine);
        if (ty == TY_KIT)
            return P.t[track].slot[m_cur_slot(&P.t[track])].src == SRC_DRUM ? &DR_DEV : P.t[track].slot[m_cur_slot(&P.t[track])].src == SRC_EXT ? dev_engine(P.t[track].slot[m_cur_slot(&P.t[track])].eng) : &KIT_DEV;
        if (ty == TY_AUDIO)
            return &LOOP_DEV;
        if (ty == TY_EMPTY)
            return &NOSRC_DEV;
        return &SMP_DEV;
    case DV_MIX: return &MIX_DEV;
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4: return dev_insert(P.t[track].ins[DV_INS_SLOT(dv)]);
    case DV_RETA: case DV_RETB: return dev_insert(P.ret_ins[DV_RET_BUS(dv)]);      /* a chain's kind of effect on a return: the project's, whatever the track */
    case DV_SMIX0: case DV_SMIX0 + 1: return &RMIX_DEV;                     /* a return's MIX, the master's (docs/M0-AUDIT.md 227) */
    case DV_SMIX0 + 2: return &MMIX_DEV;
    case DV_SSEQ0: case DV_SSEQ0 + 1: case DV_SSEQ0 + 2: return &SXSEQ_DEV;     /* a strip's SEQ (243) */
    default: return DV_SFX_S(dv) >= 0 ? dev_insert(P.xk[DV_SFX_S(dv)][DV_SFX_I(dv)]) : DV_MFX_SLOT(dv) >= 0 ? dev_mfx(P.t[track].mfx[DV_MFX_SLOT(dv)]) : DV_MOD_SLOT(dv) >= 0 ? dev_mod(P.t[track].mod[DV_MOD_SLOT(dv)]) : DV_SMOD_S(dv) >= 0 ? dev_mod(P.sxm[DV_SMOD_S(dv)].mod[DV_SMOD_I(dv)]) : dev_fx(dv);
    }
}

const fd_param *dev_param(const fd_dev *d, int id)
{
    int i;
    for (i = 0; i < d->npar; i++)
        if (d->par[i].id == id)
            return &d->par[i];
    return 0;
}

static int slot_of(const fd_track *t) { return m_cur_slot(t); }      /* on a kit: the chosen pad's chosen layer (docs/M0-AUDIT.md 82) */

float dev_get(int track, int dv, int id)
{
    const fd_track *t = &P.t[track];
    const fd_clip *c = &t->clip[t->clip_sel];
    switch (dv) {
    case DV_PADS:
        return id == PD_LAYOUT ? (t->type == TY_KIT ? (t->layout < LK_N ? t->layout : LK_VEL) : t->layout) : id == PD_ROOT ? (float)m_t_root(t) : id == PD_SCALE ? (float)(t->ssrc == SS_TRACK ? t->sscale % FD_NSCALE : P.scale) : id == PD_SRC ? (float)(t->ssrc % SS_N)
               : id == PD_BEND ? (float)(t->bend != 0) : id == PD_RANGE ? (float)m_bend_range(t) : (float)t->oct;
    case DV_SEQ:
        switch (id) {
        case TG_MICRO: return 0;
        case TG_RATCH: return t->deftrig.ratch;
        case TG_CHANCE: return t->deftrig.chance;
        case TG_COND: return t->deftrig.cond;
        case TG_FUNC: return t->deftrig.func;
        case TG_AMOUNT: return t->deftrig.amt;
        case TG_LENGTH: return t->deflen;
        case TG_SLIDE: return (t->deftrig.flags & TF_SLIDE) != 0;
        case CL_SPEED: return c->speed;
        case CL_FEEL: return c->feel;
        case CL_LEN: return c->len;
        default: return c->dir;
        }
    case DV_SOUND:
        if (t->type == TY_AUDIO)                        /* the chosen clip's own (574) */
            return id >= 0 && id < LP_NP ? m_au_vals(t, t->clip_sel)[id] : 0;
        if (t->type == TY_SYNTH)
            return t->synth[id % FD_NSYNV];
        if (t->type == TY_KIT && t->slot[slot_of(t)].src == SRC_EXT)
            return t->slot[slot_of(t)].x[id % FD_NSYNV];
        return t->slot[slot_of(t)].src == SRC_DRUM && t->type == TY_KIT ? t->slot[slot_of(t)].d[id % DR_NP] : t->slot[slot_of(t)].p[id % SM_NP];
    case DV_MIX:
        return id == MX_LEVEL ? t->level : id == MX_PAN ? t->pan : t->send[(id - MX_S1) & 1];
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4:
        return t->insp[DV_INS_SLOT(dv)][id & (FD_INSP - 1)];
    case DV_RETA: case DV_RETB:
        return P.retp[DV_RET_BUS(dv)][id & (FD_INSP - 1)];
    case DV_SMIX0: case DV_SMIX0 + 1:
        return id == 0 ? P.rlv[dv - DV_SMIX0] : P.rpn[dv - DV_SMIX0];
    case DV_SMIX0 + 2:
        return id == 0 ? P.master : id == 1 ? P.fx[FX_MS_DRIVE] : P.fx[FX_MS_GLUE];
    case DV_SSEQ0: case DV_SSEQ0 + 1: case DV_SSEQ0 + 2: {       /* a strip's SEQ (243): its chosen clip's; a step's values as a new step has them (a held step's: ctl.c) */
        const fd_clip *sc = &P.sclip[dv - DV_SSEQ0][P.ssel[dv - DV_SSEQ0] % FD_NCA];
        return id == CL_SPEED ? sc->speed : id == CL_LEN ? sc->len : id == CL_DIR ? sc->dir : id == TG_LENGTH ? FD_SUB : id == TG_CHANCE ? 100 : id == TG_AMOUNT ? 1 : 0;
    }
    default:
        if (DV_SFX_S(dv) >= 0)
            return P.xp[DV_SFX_S(dv)][DV_SFX_I(dv)][id & (FD_INSP - 1)];
        if (DV_MFX_SLOT(dv) >= 0)
            return t->mfxp[DV_MFX_SLOT(dv)][id & (FD_INSP - 1)];
        if (DV_MOD_SLOT(dv) >= 0)
            return t->modp[DV_MOD_SLOT(dv)][id & (FD_INSP - 1)];
        if (DV_SMOD_S(dv) >= 0)                         /* a strip's modulator (248) */
            return P.sxm[DV_SMOD_S(dv)].modp[DV_SMOD_I(dv)][id & (FD_INSP - 1)];
        return P.fx[id % FX_NP];
    }
}

/* SCOPE's values as they are set, a track's or a strip's (q its row; t a track, or FD_PT_STRIP and s the place: 234):
 * SHAPE, ART, PALETTE and FOLLOWS as many as its KIND has; FEVER DREAM's SCENE put to NEXT counted */
static float scope_set(float *q, int id, float v, int t, int s)
{
    if (id == SC_SHAPE) {                               /* SCOPE's SHAPE: as many as its KIND has */
        const int top = fd_sc_shapes((int)lroundf(q[SC_KIND])) - 1;
        v = v > (float)top ? (float)top : v;
        if (top > 2 && (int)lroundf(v) == 1)            /* FEVER DREAM's SCENE put to NEXT: it leaves for another, each time it is put there */
            x_scope_next(t, s);
    }
    if (id == SC_KIND && (int)lroundf(v) != (int)lroundf(q[SC_KIND]) && q[SC_SHAPE] > 2)
        q[SC_SHAPE] = 0;                                /* (out of FEVER DREAM with a scene chosen, or ZOETROPE with a loop: the new kind's first shape, which in those two is AUTO) */
    if (id == SC_ART || id == SC_PAL || id == SC_FOLLOWS) {     /* ART, PALETTE and FOLLOWS: as many as its KIND has (169, 170) */
        const int kd = (int)lroundf(q[SC_KIND]), top = (id == SC_ART ? fd_sc_arts(kd) : id == SC_PAL ? fd_sc_pals(kd) : fd_sc_follows(kd)) - 1;
        v = v > (float)top ? (float)top : v;
    }
    if (id == SC_KIND) {                                /* (into a kind with fewer of them: its first) */
        if (q[SC_ART] > (float)(fd_sc_arts((int)lroundf(v)) - 1)) q[SC_ART] = 0;
        if (q[SC_PAL] > (float)(fd_sc_pals((int)lroundf(v)) - 1)) q[SC_PAL] = 0;
        if (q[SC_FOLLOWS] > (float)(fd_sc_follows((int)lroundf(v)) - 1)) q[SC_FOLLOWS] = 0;
    }
    return v;
}
/* REVERB's values as they are set (its row q). A room comes with a length of its own: MODE turned while DECAY still stands
 * at the last room's gives the next room's; a DECAY that was set by hand is left alone */
static void reverb_set(float *q, int id, float v)
{
    static const float START[RVM_N] = { 0.5857f, 0.2879f, 0.5367f, 0.4664f, 0.3674f, 0.8503f, -1 };       /* 2.2, 0.65, 1.8, 1.35, 0.9, 6.5 seconds; CLASSIC has none */
    const int was = (int)lroundf(q[RVB_MODE]), to = (int)lroundf(v);
    if (id == RVB_MODE && was != to && was >= 0 && was < RVM_CLASSIC && to >= 0 && to < RVM_CLASSIC && fabsf(q[RVB_DECAY] - START[was]) < 0.0007f)
        q[RVB_DECAY] = START[to];
}
void dev_set(int track, int dv, int id, float v)
{
    fd_track *t = &P.t[track];
    fd_clip *c = &t->clip[t->clip_sel];
    const int i = (int)lroundf(v);
    switch (dv) {
    case DV_PADS:
        if (id == PD_LAYOUT) t->layout = (uint8_t)(t->type == TY_KIT ? (i < 0 ? 0 : i >= LK_N ? LK_N - 1 : i) : i);
        else if (id == PD_SRC) {                        /* its own begins as what it had: the project's */
            if (i == SS_TRACK && t->ssrc != SS_TRACK)
                t->sroot = P.root, t->sscale = P.scale;
            t->ssrc = (uint8_t)(i < 0 ? 0 : i >= SS_N ? SS_N - 1 : i);
        }
        else if (id == PD_ROOT && t->ssrc == SS_TRACK) t->sroot = (uint8_t)((i % 12 + 12) % 12);       /* the track's own; any other source: the project's, for every track that follows it */
        else if (id == PD_SCALE && t->ssrc == SS_TRACK) t->sscale = (uint8_t)((i % FD_NSCALE + FD_NSCALE) % FD_NSCALE);
        else if (id == PD_ROOT) P.root = (uint8_t)i;
        else if (id == PD_SCALE) P.scale = (uint8_t)i;
        else if (id == PD_BEND) t->bend = i != 0;
        else if (id == PD_RANGE && t->type == TY_SYNTH && t->engine == EN_JUNE) t->synth[JU_BEND] = (float)(i < 0 ? 0 : i > 12 ? 12 : i);     /* (one value in two places: 793) */
        else if (id == PD_RANGE)                        /* 1 to 12, then 24: what lies between is the next place in the way it is turned */
            t->brange = (uint8_t)(i < 1 ? 1 : i <= 12 ? i : i < FD_BEND_TOP && t->brange > 12 ? 12 : FD_BEND_TOP);
        else t->oct = (int8_t)i;
        break;
    case DV_SEQ:
        switch (id) {
        case TG_RATCH: t->deftrig.ratch = (uint8_t)i; break;
        case TG_CHANCE: t->deftrig.chance = (uint8_t)i; break;
        case TG_COND: t->deftrig.cond = (uint8_t)i; break;
        case TG_FUNC: t->deftrig.func = (uint8_t)i; break;
        case TG_AMOUNT: t->deftrig.amt = (int8_t)i; break;
        case TG_LENGTH: t->deflen = (uint16_t)i; break;
        case TG_SLIDE: t->deftrig.flags = (uint8_t)(i ? t->deftrig.flags | TF_SLIDE : t->deftrig.flags & ~TF_SLIDE); break;
        case CL_SPEED: c->speed = (uint8_t)i, c->used = 1; break;
        case CL_FEEL: c->feel = (uint8_t)i, c->used = 1; break;
        case CL_LEN:
            c->len = (uint16_t)(i > FD_NS - m_clip_start(c) ? FD_NS - m_clip_start(c) : i);
            c->used = 1;
            m_clip_fit(c);
            break;
        case CL_DIR: c->dir = (uint8_t)i; break;
        default: break;
        }
        break;
    case DV_SOUND:
        if (t->type == TY_AUDIO) {                      /* into the chosen clip, which from now on has values of its own (574); with no clip there, the track's */
            fd_clip *q = &t->clip[t->clip_sel % FD_NCA];
            if (id < 0 || id >= LP_NP)
                break;
            if (!q->used)
                t->synth[id] = v;
            else {
                if (!q->lpon)
                    memcpy(q->lp, t->synth, sizeof q->lp), q->lpon = 1;
                q->lp[id] = v;
            }
        } else if (t->type == TY_SYNTH) t->synth[id % FD_NSYNV] = v;
        else if (t->type == TY_KIT && t->slot[slot_of(t)].src == SRC_DRUM) t->slot[slot_of(t)].d[id % DR_NP] = v;
        else if (t->type == TY_KIT && t->slot[slot_of(t)].src == SRC_EXT) t->slot[slot_of(t)].x[id % FD_NSYNV] = v;
        else t->slot[slot_of(t)].p[id % SM_NP] = v;
        break;
    case DV_MIX:
        if (id == MX_LEVEL) t->level = v;
        else if (id == MX_PAN) t->pan = v;
        else t->send[(id - MX_S1) & 1] = v;
        break;
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4:
        if (t->ins[DV_INS_SLOT(dv)] == IN_SCOPE)
            v = scope_set(t->insp[DV_INS_SLOT(dv)], id, v, track, DV_INS_SLOT(dv));
        else if (t->ins[DV_INS_SLOT(dv)] == IN_REVERB)
            reverb_set(t->insp[DV_INS_SLOT(dv)], id, v);
        t->insp[DV_INS_SLOT(dv)][id & (FD_INSP - 1)] = v;
        break;
    case DV_RETA: case DV_RETB:
        if (P.ret_ins[DV_RET_BUS(dv)] == IN_SCOPE)      /* (a strip's SCOPE as a track's: 234) */
            v = scope_set(P.retp[DV_RET_BUS(dv)], id, v, FD_PT_STRIP(DV_RET_BUS(dv)), 0);
        else if (P.ret_ins[DV_RET_BUS(dv)] == IN_REVERB)
            reverb_set(P.retp[DV_RET_BUS(dv)], id, v);
        P.retp[DV_RET_BUS(dv)][id & (FD_INSP - 1)] = v;
        break;
    case DV_SMIX0: case DV_SMIX0 + 1:
        if (id == 0) P.rlv[dv - DV_SMIX0] = v;
        else P.rpn[dv - DV_SMIX0] = v;
        break;
    case DV_SMIX0 + 2:
        if (id == 0) P.master = v;
        else if (id == 1) P.fx[FX_MS_DRIVE] = v;
        else P.fx[FX_MS_GLUE] = v;
        break;
    case DV_SSEQ0: case DV_SSEQ0 + 1: case DV_SSEQ0 + 2:     /* (a strip's SEQ is set by its commands, SSTEP and SCLIP: a step of undo each) */
        break;
    default:
        if (DV_SFX_S(dv) >= 0) {
            if (P.xk[DV_SFX_S(dv)][DV_SFX_I(dv)] == IN_SCOPE)
                v = scope_set(P.xp[DV_SFX_S(dv)][DV_SFX_I(dv)], id, v, FD_PT_STRIP(DV_SFX_S(dv)), DV_SFX_I(dv));
            else if (P.xk[DV_SFX_S(dv)][DV_SFX_I(dv)] == IN_REVERB)
                reverb_set(P.xp[DV_SFX_S(dv)][DV_SFX_I(dv)], id, v);
            P.xp[DV_SFX_S(dv)][DV_SFX_I(dv)][id & (FD_INSP - 1)] = v;
            break;
        }
        if (DV_MFX_SLOT(dv) >= 0) t->mfxp[DV_MFX_SLOT(dv)][id & (FD_INSP - 1)] = v;
        else if (DV_MOD_SLOT(dv) >= 0) t->modp[DV_MOD_SLOT(dv)][id & (FD_INSP - 1)] = v;
        else if (DV_SMOD_S(dv) >= 0) P.sxm[DV_SMOD_S(dv)].modp[DV_SMOD_I(dv)][id & (FD_INSP - 1)] = v;
        else P.fx[id % FX_NP] = v;
        break;
    }
}

float par_real(const fd_param *p, float v)
{
    if (p->kind != K_CONT)
        return v;
    if (p->curve == CV_EXP)
        return p->min * powf(p->max / p->min, v);
    if (p->curve == CV_GAIN)
        return (v * 1.25f) * (v * 1.25f);
    return p->min + (p->max - p->min) * v;
}

float par_norm(const fd_param *p, float v)
{
    if (p->kind == K_CONT)
        return v;
    if (p->unit == U_WAYS && p->max > 12)               /* (BEND RANGE: 1 to 12, then 24, thirteen places evenly: 793) */
        return ((v > 12 ? 13 : v) - 1) / 12;
    return p->max > p->min ? (v - p->min) / (p->max - p->min) : 0;
}

const char *fd_cond_name(int c, char buf[8])
{
    static const char *const TAIL[8] = { "FILL", "!FILL", "PRE", "!PRE", "NEI", "!NEI", "1ST", "!1ST" };
    int a, b, k = 1;
    if (c <= 0)
        return "NONE";
    if (c >= CD_FILL)
        return TAIL[(c - CD_FILL) & 7];
    for (b = 2; b <= 8; b++)
        for (a = 1; a <= b; a++, k++)
            if (k == c) {
                snprintf(buf, 8, "%d:%d", a, b);
                return buf;
            }
    return "NONE";
}

static const char *say_step_len(int sub, char *buf, int cap)
{
    if (sub % FD_SUB == 0)
        snprintf(buf, (size_t)cap, "%d step%s", sub / FD_SUB, sub == FD_SUB ? "" : "s");
    else
        snprintf(buf, (size_t)cap, "%.2f steps", (double)sub / FD_SUB);
    return buf;
}

/* EVIL GENIUS's lists as they are said: its bits in words, not spelt ("Filter In: 1 and 2", docs/DEVICES-PLAN.md 5.5) */
static const char *const EV_TO_SAY[EVT_N] = { "off", "pitch", "pitch 1", "pitch 2", "pitch 3", "width 1", "width 2", "width 3",
                                              "width, all", "filter frequency", "resonance", "filter envelope", "detune", "level" };
static const char *const EV_SPEED_SAY[EVS_N - EVS_FRAMES] = { "a 64th", "a 32nd", "a 16th", "an 8th", "a quarter", "a half", "1 bar" };
static const char *const EV_OMOD_SAY[4] = { "off", "sync", "ring", "sync and ring" };
static const char *const EV_MODE_SAY[8] = { "off", "low pass", "band pass", "low and band pass", "high pass", "notch", "band and high pass", "all three" };
static const char *const EV_IN_SAY[8] = { "none", "1", "2", "1 and 2", "3", "1 and 3", "2 and 3", "all three" };
static const char *ev_say(const fd_param *p, int i)
{
    static char fr[16];
    if (p->choices == EV_WAVE_NAME) return EV_WAVE_SAY[i];
    if (p->choices == EV_OWAVE_NAME) return EV_OWAVE_SAY[i];
    if (p->choices == EV_TO_NAME) return EV_TO_SAY[i];
    if (p->choices == EV_OMOD_NAME) return EV_OMOD_SAY[i & 3];
    if (p->choices == EV_MODE_NAME) return EV_MODE_SAY[i & 7];
    if (p->choices == EV_IN_NAME) return EV_IN_SAY[i & 7];
    if (p->choices == EV_SPEED_NAME) {
        if (i >= EVS_FRAMES) return EV_SPEED_SAY[i - EVS_FRAMES];
        snprintf(fr, sizeof fr, "%d frame%s", i + 1, i ? "s" : "");
        return fr;
    }
    return 0;
}

/* BRACKISH's lists, said as words and not spelt: "Creature: goldfish", "Speed: one half". A part of a beat ("1/16") is said as it is written */
static const char *bk_say(const fd_param *p, int i)
{
    static const char *const *const LIST[] = { BK_MATERIAL_W, BK_LIQUID_W, BK_MOTION_W, BK_STONES_W, BK_CREATURE_W, BK_NOTES_W, BK_GRID_W, BK_ONHIT_W };
    static const char *const SPEED[] = { "one quarter", "one half", "one times", "two times", "four times" };
    static char b[16];
    size_t k;
    if (p->choices == BK_SPEED_W)
        return SPEED[i];
    for (k = 0; k < sizeof LIST / sizeof LIST[0]; k++)
        if (p->choices == LIST[k]) {
            const char *w = p->choices[i];
            int j;
            if (*w >= '0' && *w <= '9')
                return 0;
            for (j = 0; w[j] && j < (int)sizeof b - 1; j++)
                b[j] = w[j] >= 'A' && w[j] <= 'Z' ? (char)(w[j] + 32) : w[j];
            b[j] = 0;
            return b;
        }
    return 0;
}
/* .. and its values that slide and yet say words, as the mockup's (tests/brackish/values.js), number for number */
static int half_up(double x) { return (int)floor(x + 0.5); }
static void bk_text(const fd_param *p, float v, char *num, char *spoken)
{
    static const char *const SHAPE[5] = { "TUBE", "BOWL", "BELL", "DISH", "SLAB" }, *const SHAPE_SAY[5] = { "tube", "bowl", "bell", "dish", "slab" };
    const char *w = "", *s = "";
    char a[24];
    int n;
    switch (p->unit) {
    case U_BSHAPE: {
        const double at = (double)v * 4;
        const int i = half_up(at) < 0 ? 0 : half_up(at) > 4 ? 4 : half_up(at), d = half_up((at - i) * 100), off = d > -6 && d < 6;
        snprintf(num, 16, "%s%s", SHAPE[i], off ? "" : d > 0 ? "+" : "-");
        snprintf(spoken, 64, "%s: %s%s", p->name, SHAPE_SAY[i], off ? "" : d > 0 ? ", a little more" : ", a little less");
        return;
    }
    case U_BHARD:
        w = v < 0.2f ? "FINGER" : v < 0.5f ? "MALLET" : v < 0.8f ? "STICK" : "NAIL", s = v < 0.2f ? "finger" : v < 0.5f ? "mallet" : v < 0.8f ? "stick" : "nail";
        break;
    case U_BHEAT:
        w = v < 0.03f ? "FROZEN" : v < 0.3f ? "ICY" : v < 0.44f ? "COLD" : v < 0.56f ? "ROOM" : v < 0.75f ? "WARM" : v < 0.93f ? "HOT" : "BOILING";
        s = v < 0.03f ? "frozen" : v < 0.3f ? "icy" : v < 0.44f ? "cold" : v < 0.56f ? "room" : v < 0.75f ? "warm" : v < 0.93f ? "hot" : "boiling";
        break;
    case U_BEAR:
    case U_BTILT:
        n = half_up(fabs((double)v - 0.5) * 200);
        if (p->unit == U_BEAR ? v >= 0.44f && v <= 0.56f : fabsf(v - 0.5f) < 0.02f) {
            w = p->unit == U_BEAR ? "MIDDLE" : "LEVEL", s = p->unit == U_BEAR ? "middle" : "level";
            break;
        }
        snprintf(num, 16, "%c%d", v < 0.5f ? 'L' : 'R', n);
        snprintf(spoken, 64, "%s: %s %d", p->name, v < 0.5f ? "left" : "right", n);
        return;
    default:                                            /* U_BRIP: how many tanks a strike runs on, up the scale or down */
        n = (int)lroundf(v);
        if (!n) {
            w = "OFF", s = "off";
            break;
        }
        snprintf(num, 16, "%s %d", n > 0 ? "UP" : "DOWN", abs(n));
        snprintf(a, sizeof a, "%s %d tank%s", n > 0 ? "up" : "down", abs(n), abs(n) == 1 ? "" : "s");
        snprintf(spoken, 64, "%s: %s", p->name, a);
        return;
    }
    snprintf(num, 16, "%s", w);
    snprintf(spoken, 64, "%s: %s", p->name, s);
}

/* BAD RECEPTION's, the same way (tests/badrec/values.js) */
static const char *rx_say(const fd_param *p, int i)
{
    static const char *const HOW[] = { "open", "deal", "notes" }, *const GRID[] = { "a sixteenth", "an eighth", "a quarter", "a half", "one bar" }, *const PAT[] = { "one bar", "2 bars", "4 bars", "8 bars" },
                      *const HIT[] = { "off", "nudge", "dice", "undo" }, *const SET[] = { "hi-fi", "kitchen", "car", "pocket", "phone" };
    return p->choices == RX_HOW_W ? HOW[i] : p->choices == RX_GRID_W ? GRID[i] : p->choices == RX_PAT_W ? PAT[i] : p->choices == RX_ONHIT_W ? HIT[i] : p->choices == RX_SET_W ? SET[i] : 0;
}
static void rx_text(const fd_param *p, float v, char *num, char *spoken)
{
    const double x = (double)v;
    const char *s = 0;                                  /* a word; else the number, and what it is called */
    const char *say = " percent";
    double b = floor(x * 100 + 0.5);
    int places = 0;
    char unit[8] = "%";
    switch (p->unit) {
    case U_RTUNE: b = 88 + x * 20, places = 1, unit[0] = 0, say = ""; break;
    case U_RPACE: b = 8 / (0.25 * pow(16, x)), places = b < 10, strcpy(unit, " BARS"), say = " bars", b = places ? b : floor(b + 0.5); break;
    case U_RSLIP:
        b = 0.02 + 3 * x * x, places = 1;
        if (b < 0.05) strcpy(num, "AT ONCE"), s = "at once";
        else if (b < 1) b *= 4, strcpy(unit, " BEATS"), say = " beats";
        else strcpy(unit, " BARS"), say = " bars";
        break;
    case U_ROCT: b = 1 + 2 * x, places = 1, strcpy(unit, " OCT"), say = " octaves"; break;
    case U_RLEV:
        if (x < 0.01) strcpy(num, "OFF"), s = "off";
        else b = 20 * log10(x / 0.8), b = b > -0.05 && b < 0 ? 0 : b, places = 1, strcpy(unit, " DB"), say = " decibels";
        break;
    case U_RFAR:
        if (x < 0.1) strcpy(num, "NEXT"), s = "the next";
        else if (x > 0.9) strcpy(num, "ANYWHERE"), s = "anywhere";
        break;
    default:
        if (x < 0.02) strcpy(num, "OFF"), s = "off";
    }
    if (s)
        snprintf(spoken, 64, "%s: %s", p->name, s);
    else
        snprintf(num, 16, "%.*f%s", places, b, unit), snprintf(spoken, 64, "%s: %.*f%s", p->name, places, b, say);
}

void par_text(const fd_param *p, float v, char *num, char *unit, char *spoken)
{
    const float r = par_real(p, v);
    const int i = (int)lroundf(v);
    char cb[8], lb[24];
    unit[0] = 0;
    if (p->kind == K_CHOICE) {
        snprintf(num, 16, "%s", p->choices[i < 0 ? 0 : i > (int)p->max ? (int)p->max : i]);
        if (p->choices == SPRANGES)                     /* "Range auto", "Range 72 dB" (10.9) */
            snprintf(spoken, 64, i <= 0 ? "Range auto" : "Range %d dB", 24 + 24 * (i > 4 ? 4 : i));
        else if (p->choices == FD_KEY_NAME)             /* "Key: track 2", "Key: return A" */
            snprintf(spoken, 64, "%s: %s", p->name, KEY_SAY[i < 0 ? 0 : i >= FD_KEY_N ? FD_KEY_N - 1 : i]);
        else if (p->id == CL_SPEED && p->choices == FD_SPEED_NAME)
            snprintf(spoken, 64, "%s: %s", p->name, FD_SPEED_SAY[i & 7]);
        else if (i >= 0 && i <= (int)p->max && ev_say(p, i))
            snprintf(spoken, 64, "%s: %s", p->name, ev_say(p, i));
        else if (i >= 0 && i <= (int)p->max && bk_say(p, i))
            snprintf(spoken, 64, "%s: %s", p->name, bk_say(p, i));
        else if (i >= 0 && i <= (int)p->max && rx_say(p, i))
            snprintf(spoken, 64, "%s: %s", p->name, rx_say(p, i));
        else
            snprintf(spoken, 64, "%s: %s", p->name, num);
        return;
    }
    if (p->kind == K_INT && p->choices && i >= (int)p->min && i <= (int)p->max && p->choices[i - (int)p->min]) {     /* a whole number with a word for this one (FM TONE's INF, its ratios) */
        snprintf(num, 16, "%s", p->choices[i - (int)p->min]);
        snprintf(spoken, 64, "%s: %s", p->name, num);
        return;
    }
    if (p->kind == K_CONT && (p->flags & PF_TOP) && p->choices && v >= 0.999f) {      /* a word for its top */
        snprintf(num, 16, "%s", p->choices[0]);
        snprintf(spoken, 64, "%s: %s, while the key is down", p->name, num);
        return;
    }
    if (p->kind == K_CONT && (p->flags & PF_BOT) && p->choices && v <= 0.001f) {      /* a word for its bottom (JUNE's PORTA: OFF) */
        snprintf(num, 16, "%s", p->choices[0]);
        snprintf(spoken, 64, "%s: %s", p->name, p->choices[0]);
        {
            char *c;
            for (c = spoken + strlen(p->name) + 2; *c; c++)     /* the word said, not spelt: "Portamento: off" */
                *c = *c >= 'A' && *c <= 'Z' ? (char)(*c + 32) : *c;
        }
        return;
    }
    if (p->kind == K_TOGGLE) {
        snprintf(num, 16, "%s", i ? "ON" : "OFF");
        snprintf(spoken, 64, "%s: %s", p->name, i ? "on" : "off");
        return;
    }
    switch (p->unit) {
    case U_HZ:
        if (r >= 999.5f) {
            snprintf(num, 16, "%.2f", r / 1000), strcpy(unit, "KHZ");
            snprintf(spoken, 64, "%s: %.2f kilohertz", p->name, r / 1000);
        } else {
            snprintf(num, 16, r < 10 ? "%.2f" : "%.0f", r), strcpy(unit, "HZ");
            snprintf(spoken, 64, r < 10 ? "%s: %.2f hertz" : "%s: %.0f hertz", p->name, r);
        }
        break;
    case U_MS:
        if (r >= 999.5f) {                              /* what would round to "1000 MS" is "1.00 S" */
            snprintf(num, 16, "%.2f", r / 1000), strcpy(unit, "S");
            snprintf(spoken, 64, "%s: %.2f seconds", p->name, r / 1000);
        } else {                                        /* under 10 ms one place after the point ("0.6 MS"): FLANGER's CNTR, a short attack */
            snprintf(num, 16, r < 9.95f ? "%.1f" : "%.0f", r), strcpy(unit, "MS");
            snprintf(spoken, 64, r < 9.95f ? "%s: %.1f milliseconds" : "%s: %.0f milliseconds", p->name, r);
        }
        break;
    case U_DB:
        if (r < 0.0001f) {
            strcpy(num, "-INF"), strcpy(unit, "DB");
            snprintf(spoken, 64, "%s: silent", p->name);
        } else {
            snprintf(num, 16, "%+.1f", 20 * log10f(r)), strcpy(unit, "DB");
            snprintf(spoken, 64, "%s: %.1f decibels", p->name, 20 * log10f(r));
        }
        break;
    case U_FADE: {                                      /* IN over a time, OFF, OUT over a time (review F2: it was a percent) */
        const float a = fabsf(r);
        if (a < 5) {
            strcpy(num, "OFF");
            snprintf(spoken, 64, "%s: off", p->name);
        } else if (a >= 999.5f) {                       /* (short enough for a knob's place) */
            snprintf(num, 16, "%s %.1f", r < 0 ? "IN" : "OUT", a / 1000), strcpy(unit, "S");
            snprintf(spoken, 64, "%s: %s over %.1f seconds", p->name, r < 0 ? "in" : "out", a / 1000);
        } else {
            snprintf(num, 16, "%s %.0f", r < 0 ? "IN" : "OUT", a), strcpy(unit, "MS");
            snprintf(spoken, 64, "%s: %s over %.0f milliseconds", p->name, r < 0 ? "in" : "out", a);
        }
        break;
    }
    case U_DBV:
        snprintf(num, 16, fabsf(r) < 0.5f ? "+0" : "%+.0f", r), strcpy(unit, "DB");     /* (never "-0": UTILITY's GAIN at 0 dB is a hair under) */
        snprintf(spoken, 64, "%s: %.0f decibels", p->name, fabsf(r) < 0.5f ? 0.0f : r);
        break;
    case U_PAN: {
        const int pv = (int)lroundf(r);
        if (pv == 0) strcpy(num, "C");
        else snprintf(num, 16, "%c%d", pv < 0 ? 'L' : 'R', pv < 0 ? -pv : pv);
        snprintf(spoken, 64, pv == 0 ? "%s: centre" : pv < 0 ? "%s: %d left" : "%s: %d right", p->name, pv < 0 ? -pv : pv);
        break;
    }
    case U_SEMI:                                        /* a turned one (QUARTET's FREQ) to a hundredth: tuned finer than a semitone */
        if (p->kind == K_CONT && fabsf(r - roundf(r)) >= 0.005f) {
            snprintf(num, 16, "%+.2f", r), strcpy(unit, "ST");
            snprintf(spoken, 64, "%s: %.2f semitones", p->name, r);
            break;
        }
        snprintf(num, 16, "%+.0f", r), strcpy(unit, "ST");
        snprintf(spoken, 64, "%s: %.0f semitones", p->name, r);
        break;
    case U_WAYS:                                        /* (it goes both ways: no plus) */
        snprintf(num, 16, "%d", i), strcpy(unit, "ST");
        snprintf(spoken, 64, i == 1 ? "%s: %d semitone" : "%s: %d semitones", p->name, i);
        break;
    case U_CENT:
        snprintf(num, 16, "%.0f", r), strcpy(unit, "CT");
        snprintf(spoken, 64, "%s: %.0f cents", p->name, r);
        break;
    case U_PCT:
        snprintf(num, 16, "%.0f", r), strcpy(unit, "%");
        snprintf(spoken, 64, "%s: %.0f%%", p->name, r);
        break;
    case U_STEPS:
        snprintf(num, 16, "%d", i), strcpy(unit, "STEPS");
        snprintf(spoken, 64, "%s: %d steps", p->name, i);
        break;
    case U_LEN:
        if (i % FD_SUB == 0) snprintf(num, 16, "%d", i / FD_SUB);
        else snprintf(num, 16, "%.2f", (double)i / FD_SUB);
        strcpy(unit, "STEPS");
        snprintf(spoken, 64, "%s: %s", p->name, say_step_len(i, lb, sizeof lb));
        break;
    case U_MICRO:
        snprintf(num, 16, "%+d", i), strcpy(unit, "/384");
        snprintf(spoken, 64, i == 0 ? "%s: on the step" : i < 0 ? "%s: %d early" : "%s: %d late", p->name, i < 0 ? -i : i);
        break;
    case U_COND:
        snprintf(num, 16, "%s", fd_cond_name(i, cb));
        snprintf(spoken, 64, "%s: %s", p->name, num);
        break;
    case U_TIMES:                                       /* X1, X2.5, X40: times, the X first (SCOPE's GAIN, picture 24) */
        snprintf(num, 16, r < 9.95f ? "X%.1f" : "X%.0f", r);
        if (r < 9.95f && num[strlen(num) - 1] == '0')
            num[strlen(num) - 2] = 0;
        snprintf(spoken, 64, "%s: times %s", p->name, num + 1);
        break;
    case U_BOCT:
        snprintf(num, 16, i ? "%+d" : "%d", i);
        snprintf(spoken, 64, "%s: %d", p->name, i);
        break;
    case U_BSHAPE: case U_BHARD: case U_BHEAT: case U_BEAR: case U_BTILT: case U_BRIP:
        bk_text(p, v, num, spoken);
        break;
    case U_RTUNE: case U_ROFF: case U_RPACE: case U_RSLIP: case U_RFAR: case U_ROCT: case U_RLEV:
        rx_text(p, v, num, spoken);
        break;
    case U_X:
        snprintf(num, 16, "%d", i), strcpy(unit, "X");
        snprintf(spoken, 64, "%s: %d", p->name, i);
        break;
    case U_RPM:
        snprintf(num, 16, "%+.0f", r), strcpy(unit, "RPM");
        snprintf(spoken, 64, r < 0 ? "%s: %.0f turns a minute, backwards" : "%s: %.0f turns a minute", p->name, r < 0 ? -r : r);
        break;
    case U_HUND: {                                      /* (to the hundredth first: a value a hair under nothing is 0.00, not -0.00) */
        const double h = (double)lroundf(r * 100) / 100;
        snprintf(num, 16, "%.2f", h);
        snprintf(spoken, 64, "%s: %.2f", p->name, h);
        break;
    }
    case U_NUM:
        snprintf(num, 16, "%.1f", r);
        snprintf(spoken, 64, "%s: %.1f", p->name, r);
        break;
    default:
        snprintf(num, 16, p->kind == K_INT && p->min < 0 ? "%+d" : "%d", i);
        snprintf(spoken, 64, "%s: %d", p->name, i);
        break;
    }
}
