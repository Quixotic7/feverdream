/* The devices of a track's chain and their parameters, as tables (docs/ARCHITECTURE.md 4). The screen's pictograms
 * and touch views, the encoders, the locks, the words and the project file are all read from these. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core.h"
#include "tone.h"
#include "elasti.h"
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
static const char *const FTYPES[] = { "LOW", "BAND", "HIGH" };
static const char *const DTIMES[] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
const char *const FD_ENGINE_NAME[EN_N] = { "SUB", "FM", "PLUCK", "MULTI", "FM TONE", "ELASTICAT" };
const char *const FD_INSERT_NAME[IN_N] = { "NONE", "DRIVE", "CRUSH", "FILTER", "COMP", "EQ", "TREMOLO", "CHORUS", "GATE", "DELAY", "REVERB", "LOFI",
    "CAT DELAY", "CAT VERB", "CAT LOFI", "CAT COMP", "DESTROY", "ECHO", "BLACKHOLE", "CAT CHOR", "FLANGER", "PHASER", "DJ EQ", "DUCK", "TAPE ECHO", "CASSETTE", "MOTION", "RINGS", "LIMIT" };
static const char *const LMODES[] = { "REPITCH", "SLICE", "FREE" };
static const char *const LGRIDS[] = { "1/4", "1/8", "1/16", "1/32" };
static const char *const GRATES[] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
#define L PF_LOCK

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
};
static const fd_page SYN_PAGE[] = {
    { "MAIN", 8, { SY_CUT, SY_RES, SY_ENV, SY_FD, SY_WAVE1, SY_DETUNE, SY_AR, SY_LEVEL } },
    { "OSC", 8, { SY_WAVE1, SY_WAVE2, SY_OCT2, SY_DETUNE, SY_MIX, SY_SUB, SY_NOISE, SY_GLIDE } },
    { "FILTER", 8, { SY_CUT, SY_RES, SY_ENV, SY_KEY, SY_FA, SY_FD, SY_FS, SY_FR } },
    { "AMP", 6, { SY_AA, SY_AD, SY_AS, SY_AR, SY_VEL, SY_LEVEL } },
    { "LFO", 5, { SY_LRATE, SY_LWAVE, SY_LPITCH, SY_LCUT, SY_PW } },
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
};
static const fd_page PL_PAGE[] = {
    { "MAIN", 8, { PL_TONE, PL_DAMP, PL_DECAY, PL_POS, PL_UNISON, PL_DETUNE, PL_RELEASE, PL_LEVEL } },
    { "PLAY", 2, { PL_DRIVE, PL_VEL } },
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
};
static const fd_page DR_PAGE[] = {
    { "MAIN", 8, { DR_PITCH, DR_SWEEP, DR_SWEEPT, DR_DECAY, DR_NOISE, DR_NDECAY, DR_NTONE, DR_LEVEL } },
    { "MORE", 3, { DR_WAVE, DR_DRIVE, DR_PAN } },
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
static const fd_param PAD_PAR[PD_NP] = {
    { PD_LAYOUT, "Pad Layout", "LAYOUT", K_CHOICE, 0, LY_N - 1, 0, 0, 0, PIC_LAYOUT, 0, FD_LAYOUT_NAME },
    { PD_ROOT, "Key", "KEY", K_CHOICE, 0, 11, 0, 0, 0, PIC_KEY, 0, FD_NOTE_NAME },
    { PD_SCALE, "Scale", "SCALE", K_CHOICE, 0, FD_NSCALE - 1, 1, 0, 0, PIC_SCALE, 0, FD_SCALE_NAME },
    { PD_OCT, "Octave", "OCTAVE", K_INT, -3, 4, 0, 0, U_NONE, PIC_OCTAVE, 0, 0 },
    { PD_SRC, "Scale From", "SCALE OF", K_CHOICE, 0, SS_N - 1, 0, 0, 0, PIC_MODE, 0, SCALE_SRC },
};
static const fd_param KITPAD_PAR[1] = {
    { PD_LAYOUT, "Pad Layout", "LAYOUT", K_CHOICE, 0, LK_N - 1, 0, 0, 0, PIC_KITLAY, 0, KITLAY },
};
static const fd_page PAD_PAGE[] = { { "LAYOUT", 5, { PD_LAYOUT, PD_ROOT, PD_SCALE, PD_OCT, PD_SRC } } };
static const fd_page KITPAD_PAGE[] = { { "LAYOUT", 1, { PD_LAYOUT } } };
static const fd_dev PAD_DEV = { "PADS", "Pads", PAD_PAR, PD_NP, PAD_PAGE, 1, 0 };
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
/* TUMBLE's shape: how many walls, how fast it turns and which way, how hard things fall, how much a wall gives back */
static const fd_param TUM_PAR[TB_NP] = {
    { TB_SIDES, "Sides", "SIDES", K_INT, 3, 8, 5, 0, U_NONE, PIC_BAR, 0, 0 },
    { TB_SPIN, "Spin", "SPIN", K_CONT, -30, 30, 0.62f, CV_BI, U_RPM, PIC_BAR, 0, 0 },
    { TB_GRAV, "Gravity", "GRAVITY", K_CONT, 0, 4, 0.4f, CV_LIN, U_NUM, PIC_BAR, 0, 0 },
    { TB_BOUNCE, "Bounce", "BOUNCE", K_CONT, 50, 100, 0.84f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
};
static const fd_page TUM_PAGE[] = { { "SHAPE", 4, { TB_SIDES, TB_SPIN, TB_GRAV, TB_BOUNCE } } };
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
    { MX_LEVEL, "Track Level", "LEVEL", K_CONT, 0, 1, 0.72f, CV_GAIN, U_DB, PIC_MIXLEVEL, 0, 0 },
    { MX_PAN, "Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, 0, 0 },
    { MX_S1, "Send A", "SEND A", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND1, 0, 0 },
    { MX_S2, "Send B", "SEND B", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_SEND2, 0, 0 },
};
static const fd_page MIX_PAGE[] = { { "MIX", 4, { MX_LEVEL, MX_PAN, MX_S1, MX_S2 } } };
static const fd_dev MIX_DEV = { "MIX", "Mix", MIX_PAR, MX_NP, MIX_PAGE, 1, 0 };

/* the effects: an insert's values are numbered from 0; the returns' and the master's are the project's (FX_*) */
static const fd_param DRIVE_PAR[4] = {
    { 0, "Drive", "DRIVE", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_DRIVE, L, 0 },
    { 1, "Tone", "TONE", K_CONT, 400, 20000, 0.8f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 2, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
    { 3, "Output Level", "LEVEL", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
};
static const fd_param CRUSH_PAR[3] = {
    { 0, "Bit Reduction", "BITS", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BITS, L, 0 },
    { 1, "Rate Reduction", "RATE", K_CONT, 0, 100, 0.4f, CV_LIN, U_PCT, PIC_REDUX, L, 0 },
    { 2, "Mix", "MIX", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_param FILT_PAR[3] = {
    { 0, "Filter Frequency", "CUTOFF", K_CONT, 30, 18000, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 1, "Filter Resonance", "RESONANCE", K_CONT, 0, 100, 0.2f, CV_LIN, U_PCT, PIC_RES, L, 0 },
    { 2, "Filter Type", "TYPE", K_CHOICE, 0, 2, 0, 0, 0, PIC_BAR, L, FTYPES },
};
/* the compressor: above the threshold the sound is held back by the ratio; GAIN makes up what that costs */
static const fd_param COMP_PAR[4] = {
    { 0, "Threshold", "THRESH", K_CONT, 0.004f, 1, 0.6f, CV_EXP, U_DB, PIC_BAR, L, 0 },
    { 1, "Ratio", "RATIO", K_INT, 1, 20, 4, 0, U_X, PIC_BAR, L, 0 },
    { 2, "Release", "RELEASE", K_CONT, 20, 1000, 0.4f, CV_EXP, U_MS, PIC_AR, L, 0 },
    { 3, "Makeup Gain", "GAIN", K_CONT, 1, 16, 0.15f, CV_EXP, U_DB, PIC_LEVEL, L, 0 },
};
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
/* the chorus as a track's own effect: two copies drifting against the sound, mixed in beside it */
static const fd_param CHOI_PAR[3] = {
    { 0, "Chorus Rate", "RATE", K_CONT, 0.05f, 6, 0.3f, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    { 1, "Chorus Depth", "DEPTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Chorus Mix", "MIX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
/* the pulse gate: the sound is let through in pulses in time with the clock. WIDTH is how much of each pulse is
 * open, DEPTH how far it is shut between them, SMOOTH how soft the edges are */
static const fd_param GATE_PAR[4] = {
    { 0, "Gate Rate", "RATE", K_CHOICE, 0, 5, 3, 0, 0, PIC_LRATE, L, GRATES },
    { 1, "Gate Depth", "DEPTH", K_CONT, 0, 100, 1.0f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Gate Width", "WIDTH", K_CONT, 5, 95, 0.5f, CV_LIN, U_PCT, PIC_PW, L, 0 },
    { 3, "Gate Smoothing", "SMOOTH", K_CONT, 0, 100, 0.15f, CV_LIN, U_PCT, PIC_AA, L, 0 },
};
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
    { 0, "Delay Time", "TIME", K_CHOICE, 0, 8, 5, 0, 0, PIC_BAR, L, DTIMES },
    { 1, "Delay Feedback", "FEEDBACK", K_CONT, 0, 100, 0.45f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 2, "Delay Tone", "TONE", K_CONT, 300, 18000, 0.6f, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    { 3, "Delay Width", "WIDTH", K_CONT, 0, 100, 0.7f, CV_LIN, U_PCT, PIC_PAN, L, 0 },
    { 4, "Delay Mix", "MIX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_param REVERBI_PAR[5] = {
    { 0, "Reverb Size", "SIZE", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, L, 0 },
    { 1, "Reverb Decay", "DECAY", K_CONT, 0, 100, 0.6f, CV_LIN, U_PCT, PIC_AD, L, 0 },
    { 2, "Reverb Damping", "DAMP", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_CUTOFF, L, 0 },
    { 3, "Reverb Predelay", "PREDELAY", K_CONT, 0, 200, 0.1f, CV_LIN, U_MS, PIC_BAR, L, 0 },
    { 4, "Reverb Mix", "MIX", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 },
};
static const fd_param DELAY_PAR[5] = {
    { FX_DL_TIME, "Delay Time", "TIME", K_CHOICE, 0, 8, 5, 0, 0, PIC_BAR, 0, DTIMES },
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
static const fd_param CHORUS_PAR[3] = {
    { FX_CH_RATE, "Chorus Rate", "RATE", K_CONT, 0.05f, 6, 0.3f, CV_EXP, U_HZ, PIC_LRATE, 0, 0 },
    { FX_CH_DEPTH, "Chorus Depth", "DEPTH", K_CONT, 0, 100, 0.5f, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_CH_LEVEL, "Chorus Return", "RETURN", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, 0, 0 },
};
static const fd_param MASTER_PAR[2] = {
    { FX_MS_DRIVE, "Master Drive", "DRIVE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
    { FX_MS_GLUE, "Master Glue", "GLUE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_BAR, 0, 0 },
};
static const fd_page FX_PAGE[] = { { "MAIN", 5, { 0, 1, 2, 3, 4 } } };
static const fd_dev NONE_DEV = { "NONE", "No effect", 0, 0, FX_PAGE, 0, 0 };
static const fd_dev INS_DEV[IN_N] = {
    { "NONE", "No effect", 0, 0, FX_PAGE, 0, 0 },
    { "DRIVE", "Drive", DRIVE_PAR, 4, FX_PAGE, 1, 0 },
    { "CRUSH", "Crush", CRUSH_PAR, 3, FX_PAGE, 1, 0 },
    { "FILTER", "Filter", FILT_PAR, 3, FX_PAGE, 1, 0 },
    { "COMP", "Compressor", COMP_PAR, 4, FX_PAGE, 1, 0 },
    { "EQ", "Equaliser", EQ_PAR, 4, FX_PAGE, 1, 0 },
    { "TREMOLO", "Tremolo", TREM_PAR, 3, FX_PAGE, 1, 0 },
    { "CHORUS", "Chorus", CHOI_PAR, 3, FX_PAGE, 1, 0 },
    { "GATE", "Pulse gate", GATE_PAR, 4, FX_PAGE, 1, 0 },
    { "DELAY", "Delay", DELAYI_PAR, 5, FX_PAGE, 1, 0 },
    { "REVERB", "Reverb", REVERBI_PAR, 5, FX_PAGE, 1, 0 },
    { "LOFI", "Lo-fi", LOFI_PAR, 8, LOFI_PAGE, 1, 0 },
};
#undef L
#define L 0
/* LOOP, an audio track's player. Which sound and which stretch of it is the clip's; how it is played is the track's */
static const fd_param LOOP_PAR[LP_NP] = {
    { LP_MODE, "Stretch Mode", "MODE", K_CHOICE, 0, LM_N - 1, 0, 0, 0, PIC_MODE, L, LMODES },
    { LP_GRID, "Slice Grid", "GRID", K_CHOICE, 0, 3, 2, 0, 0, PIC_SPEED, L, LGRIDS },
    { LP_PITCH, "Pitch", "PITCH", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { LP_GATE, "Slice Length", "LENGTH", K_CONT, 5, 100, 1.0f, CV_LIN, U_PCT, PIC_SLEN, L, 0 },
    { LP_REV, "Reverse", "REVERSE", K_TOGGLE, 0, 1, 0, 0, 0, PIC_REV, L, 0 },
    { LP_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.8f, CV_LIN, U_PCT, PIC_LEVEL, L, 0 },
};
static const fd_page LOOP_PAGE[] = { { "MAIN", 6, { LP_MODE, LP_GRID, LP_PITCH, LP_GATE, LP_REV, LP_LEVEL } } };
static const fd_dev LOOP_DEV = { "LOOP", "Loop player", LOOP_PAR, LP_NP, LOOP_PAGE, 1, 0 };
static const fd_dev DELAY_DEV = { "DELAY", "Delay", DELAY_PAR, 5, FX_PAGE, 1, 0 };
static const fd_dev REVERB_DEV = { "REVERB", "Reverb", REVERB_PAR, 5, FX_PAGE, 1, 0 };
static const fd_dev CHORUS_DEV = { "CHORUS", "Chorus", CHORUS_PAR, 3, FX_PAGE, 1, 0 };
static const fd_dev MASTER_DEV = { "MASTER", "Master", MASTER_PAR, 2, FX_PAGE, 1, 0 };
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
static const fd_devtype TYPES[] = {
    { DT_STEP, 1, CAT_SEQ, &STEP_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_STEP, "step", &Q_STEP },
    { DT_LANES, 1, CAT_SEQ, &LANES_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_LANES, "lanes", &Q_LANES },
    { DT_TUMBLE, 1, CAT_SEQ, &TUM_DEV, 0, 1, 0, 0, 1, 0, 0, SQ_TUMBLE, "tumble", &Q_TUMBLE },
    { DT_SUB, 1, CAT_INSTRUMENT, &SYN_DEV, 1, 0, 0, 1, 1, 8, 1, EN_SUB, "sub", 0 },
    { DT_FM, 1, CAT_INSTRUMENT, &FM_DEV, 1, 0, 0, 1, 1, 8, 1, EN_FM, "fm", 0 },
    { DT_PLUCK, 1, CAT_INSTRUMENT, &PL_DEV, 1, 0, 0, 1, 1, 8, 1, EN_PLUCK, "pluck", 0 },
    { DT_MULTI, 1, CAT_INSTRUMENT, &MULTI_DEV, 1, 0, 0, 1, 2, 16, 1, EN_MULTI, "multi", 0 },
    { DT_TONE, 1, CAT_INSTRUMENT, &TONE_DEV, 1, 0, 0, 1, 3, 8, 1, EN_TONE, "tone", 0 },          /* (its cost is a guess: not yet measured on the Move) */     /* (its cost is a guess: not yet measured on the Move) */
    { DT_ELASTI, 1, CAT_INSTRUMENT, &ELASTI_DEV, 1, 0, 0, 1, 3, 9, 1, EN_ELASTI, "elasti", 0 },    /* (its cost is a guess: not yet measured on the Move) */
    { DT_SAMPLER, 4, CAT_INSTRUMENT, &SMP_DEV, 1, 0, 0, 1, 1, 8, 1, -1, "sampler", 0 },
    { DT_KIT, 1, CAT_INSTRUMENT, &RACK_DEV, 1, 0, 0, 1, 0, 0, 0, -1, "rack", 0 },
    { DT_PADSMP, 4, CAT_PAD, &PADSMP_DEV, 1, 0, 0, 1, 1, 1, 1, SRC_SAMPLE, "sampler", 0 },
    { DT_DRUM, 1, CAT_PAD, &DR_DEV, 1, 0, 0, 1, 2, 1, 1, SRC_DRUM, "drum", 0 },
    { DT_PADSTRIP, 1, CAT_STRIP, &STRIP_DEV, 0, 0, 1, 1, 0, 0, 1, -1, "strip", 0 },
    { DT_LOOP, 1, CAT_INSTRUMENT, &LOOP_DEV, 0, 0, 0, 1, 1, 1, 0, -2, "loop", 0 },
    { DT_DRIVE, 1, CAT_FX, &INS_DEV[IN_DRIVE], 0, 0, 1, 1, 2, 0, 1, IN_DRIVE, "drive", 0 },
    { DT_CRUSH, 1, CAT_FX, &INS_DEV[IN_CRUSH], 0, 0, 1, 1, 1, 0, 1, IN_CRUSH, "crush", 0 },
    { DT_FILTER, 1, CAT_FX, &INS_DEV[IN_FILTER], 0, 0, 1, 1, 1, 0, 1, IN_FILTER, "filter", 0 },
    { DT_COMP, 1, CAT_FX, &INS_DEV[IN_COMP], 0, 0, 1, 1, 1, 0, 1, IN_COMP, "comp", 0 },
    { DT_EQ, 1, CAT_FX, &INS_DEV[IN_EQ], 0, 0, 1, 1, 1, 0, 1, IN_EQ, "eq", 0 },
    { DT_TREM, 1, CAT_FX, &INS_DEV[IN_TREM], 0, 0, 1, 1, 1, 0, 1, IN_TREM, "", 0 },
    { DT_CHORUS_INS, 1, CAT_FX, &INS_DEV[IN_CHORUS], 0, 0, 1, 1, 2, 0, 1, IN_CHORUS, "chorusfx", 0 },
    { DT_GATE, 1, CAT_FX, &INS_DEV[IN_GATE], 0, 0, 1, 1, 1, 0, 1, IN_GATE, "gate", 0 },
    { DT_DELAY_INS, 1, CAT_FX, &INS_DEV[IN_DELAY], 0, 0, 1, 1, 1, 0, 1, IN_DELAY, "delayfx", 0 },
    { DT_REVERB_INS, 1, CAT_FX, &INS_DEV[IN_REVERB], 0, 0, 1, 1, 2, 0, 1, IN_REVERB, "reverbfx", 0 },
    { DT_LOFI, 1, CAT_FX, &INS_DEV[IN_LOFI], 0, 0, 1, 1, 2, 0, 1, IN_LOFI, "lofi", 0 },      /* (0.58% of a block on the Move with everything in it at work: docs/M0-AUDIT.md 37) */
    /* Elasticat's effect machines (elasti_fx.c). Their cost is a guess: not yet measured on the Move */
    { DT_ECF + 0, 1, CAT_FX, &ECF_DEV[0], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 0, "ecdelay", 0 },
    { DT_ECF + 1, 1, CAT_FX, &ECF_DEV[1], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 1, "ecverb", 0 },
    { DT_ECF + 2, 1, CAT_FX, &ECF_DEV[2], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 2, "eclofi", 0 },
    { DT_ECF + 3, 1, CAT_FX, &ECF_DEV[3], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 3, "eccomp", 0 },
    { DT_ECF + 4, 1, CAT_FX, &ECF_DEV[4], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 4, "ecdestroy", 0 },
    { DT_ECF + 5, 1, CAT_FX, &ECF_DEV[5], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 5, "ececho", 0 },
    { DT_ECF + 6, 1, CAT_FX, &ECF_DEV[6], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 6, "ecbhole", 0 },
    { DT_ECF + 7, 1, CAT_FX, &ECF_DEV[7], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 7, "ecchorus", 0 },
    { DT_ECF + 8, 1, CAT_FX, &ECF_DEV[8], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 8, "ecflanger", 0 },
    { DT_ECF + 9, 1, CAT_FX, &ECF_DEV[9], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 9, "ecphaser", 0 },
    { DT_ECF + 10, 1, CAT_FX, &ECF_DEV[10], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 10, "ecdjeq", 0 },
    { DT_ECF + 11, 1, CAT_FX, &ECF_DEV[11], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 11, "ecduck", 0 },
    { DT_ECF + 12, 1, CAT_FX, &ECF_DEV[12], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 12, "ectape", 0 },
    { DT_ECF + 13, 1, CAT_FX, &ECF_DEV[13], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 13, "eccass", 0 },
    { DT_ECF + 14, 1, CAT_FX, &ECF_DEV[14], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 14, "ecmotion", 0 },
    { DT_ECF + 15, 1, CAT_FX, &ECF_DEV[15], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 15, "ecrings", 0 },
    { DT_ECF + 16, 1, CAT_FX, &ECF_DEV[16], 0, 0, 1, 1, 2, 0, 1, IN_ECF + 16, "eclimit", 0 },
    { DT_DELAY, 1, CAT_RETURN, &DELAY_DEV, 0, 0, 1, 1, 1, 0, 0, 0, "delay", 0 },
    { DT_REVERB, 1, CAT_RETURN, &REVERB_DEV, 0, 0, 1, 1, 2, 0, 0, 1, "reverb", 0 },
    { DT_CHORUS, 1, CAT_RETURN, &CHORUS_DEV, 0, 0, 1, 1, 1, 0, 0, 2, "chorus", 0 },
    { DT_MASTER, 1, CAT_RETURN, &MASTER_DEV, 0, 0, 1, 1, 1, 0, 0, 3, "master", 0 },
    { DT_MIX, 1, CAT_MIX, &MIX_DEV, 0, 0, 1, 1, 0, 0, 0, -1, "mix", 0 },
};
#define NTYPES ((int)(sizeof TYPES / sizeof TYPES[0]))

/* ------------------------------------------------------------------ kinds from outside (core.h, device.h)
 * A registered device gets a row like the ones above, made from its own description: its values become a table of
 * the engine's kind, with one page holding them all. An effect's number in a track's chain is IN_N and up; its type
 * number is 1000 and up. Both are this run's only: what lasts is its uid. */
_Static_assert((int)FD_V_CONT == (int)K_CONT && (int)FD_V_TOGGLE == (int)K_TOGGLE && (int)FD_C_LIN == (int)CV_LIN && (int)FD_C_GAIN == (int)CV_GAIN && (int)FD_U_NONE == (int)U_NONE && (int)FD_U_SEMI == (int)U_SEMI, "device.h and core.h number a value's kind, curve and unit alike");
static fd_devtype EXT[FD_NEXT];
static fd_dev EXTDEV[FD_NEXT];
static fd_param EXTPAR[FD_NEXT][SY_NP];                 /* an effect has up to FD_INSP values, an instrument up to SY_NP: the room a track has for them */
static fd_page EXTPAGE[FD_NEXT][4];
static char EXTUID[FD_NEXT][32];
static const struct fd_fxclass *EXTFX[FD_NEXT];
static const struct fd_inclass *EXTIN[FD_NEXT];
_Static_assert(SY_NP <= 32 && FD_INSP <= SY_NP, "a page of eight values, four pages at most");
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
    int i, j;
    if (!d || d->api != FD_DEVICE_API)
        return refuse(why, cap, "it was made for another draft of the device interface");
    if (k >= FD_NEXT)
        return refuse(why, cap, "no room: too many devices from outside are loaded");
    if (!d->uid || !d->uid[0] || strlen(d->uid) > 31 || !d->name || !d->name[0] || strlen(d->name) > 12 || !d->say)
        return refuse(why, cap, "it needs a uid of at most 31 characters, a name of at most 12, and words to say");
    for (i = 0; d->uid[i]; i++)
        if (!((d->uid[i] >= 'a' && d->uid[i] <= 'z') || (d->uid[i] >= '0' && d->uid[i] <= '9') || d->uid[i] == '.' || d->uid[i] == '-'))
            return refuse(why, cap, "its uid may hold small letters, digits, dots and dashes only");
    if (r_type_uid(d->uid))
        return refuse(why, cap, "a device of that uid is loaded already");
    if (!d->in == !d->fx)
        return refuse(why, cap, "it must be an effect or an instrument, and not both");
    if (d->fx && (!d->fx->process || d->fx->state_size < 1 || d->fx->state_size > 32u * 1024 * 1024))
        return refuse(why, cap, "an effect needs a process call and a state of 1 byte to 32 megabytes");
    if (d->in && (!d->in->note_on || !d->in->note_off || !d->in->all_off || !d->in->render || d->in->state_size < 1 || d->in->state_size > 32u * 1024 * 1024))
        return refuse(why, cap, "an instrument needs its four calls (note on, note off, all off, render) and a state of 1 byte to 32 megabytes");
    if (d->nval > (d->in ? SY_NP : FD_INSP) || (d->nval && !d->val))
        return refuse(why, cap, d->in ? "an instrument has at most twenty-seven values" : "an effect has at most sixteen values");
    for (i = 0; i < d->nval; i++) {
        const fd_valdesc *q = &d->val[i];
        if (q->id >= (d->in ? SY_NP : FD_INSP) || !q->name || !q->label || !q->label[0] || strlen(q->label) > 10 || q->kind > FD_V_TOGGLE || q->curve > FD_C_GAIN || q->unit > FD_U_SEMI)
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
        static const char *const PAGE[4] = { "MAIN", "PAGE 2", "PAGE 3", "PAGE 4" };
        for (i = 0; i < 4; i++)
            EXTPAGE[k][i].name = PAGE[i];
    }
    EXTDEV[k].name = d->name, EXTDEV[k].say = d->say, EXTDEV[k].par = EXTPAR[k], EXTDEV[k].npar = d->nval, EXTDEV[k].page = EXTPAGE[k], EXTDEV[k].npage = d->nval ? (d->nval + 7) / 8 : 1, EXTDEV[k].front = 0;
    snprintf(EXTUID[k], sizeof EXTUID[k], "%s", d->uid);
    EXTFX[k] = d->fx, EXTIN[k] = d->in;
    memset(&EXT[k], 0, sizeof EXT[k]);
    EXT[k].type = (uint16_t)(1000 + k), EXT[k].version = 1, EXT[k].dev = &EXTDEV[k];
    EXT[k].cost = (uint8_t)(d->cost < 1 ? 1 : d->cost > 3 ? 3 : d->cost), EXT[k].lock = 1, EXT[k].panel = "";
    if (d->in)                                          /* an instrument: notes in, sound out; the number a synth track knows it by */
        EXT[k].category = CAT_INSTRUMENT, EXT[k].ev_in = 1, EXT[k].audio_out = 1, EXT[k].voices = 8, EXT[k].kind = (int8_t)(EN_N + k);
    else
        EXT[k].category = CAT_FX, EXT[k].audio_in = EXT[k].audio_out = 1, EXT[k].kind = (int8_t)(IN_N + k);
    pool_of(d->in ? d->in->state_size : d->fx->state_size);     /* where its state will come from (pool.c) */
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
const struct fd_fxclass *r_fxclass(int kind) { return kind >= IN_N && kind < IN_N + g_next ? EXTFX[kind - IN_N] : 0; }
const struct fd_inclass *r_inclass(int engine) { return engine >= EN_N && engine < EN_N + g_next ? EXTIN[engine - EN_N] : 0; }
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
const fd_devtype *r_type_engine(int engine) { return EXT_ENGINE(engine) ? &EXT[engine - EN_N] : r_type(engine == EN_FM ? DT_FM : engine == EN_PLUCK ? DT_PLUCK : engine == EN_MULTI ? DT_MULTI : engine == EN_TONE ? DT_TONE : engine == EN_ELASTI ? DT_ELASTI : DT_SUB); }

/* an engine's or an effect's first values, from its table: what m_engine_set and m_insert_set start from */
void dev_defaults(const fd_dev *d, float *out, int cap)
{
    int i;
    for (i = 0; i < d->npar; i++)
        if (d->par[i].id < cap)
            out[d->par[i].id] = d->par[i].def;
}
const fd_dev *dev_engine(int engine) { tn_setup(), el_setup(); return EXT_ENGINE(engine) ? &EXTDEV[engine - EN_N] : engine == EN_FM ? &FM_DEV : engine == EN_PLUCK ? &PL_DEV : engine == EN_MULTI ? &MULTI_DEV : engine == EN_TONE ? &TONE_DEV : engine == EN_ELASTI ? &ELASTI_DEV : &SYN_DEV; }
const fd_dev *dev_insert(int kind) { return kind >= IN_N && kind < IN_N + g_next ? &EXTDEV[kind - IN_N] : kind >= IN_ECF && kind < IN_N ? &ECF_DEV[kind - IN_ECF] : &INS_DEV[kind < 0 || kind >= IN_N ? 0 : kind]; }
const fd_dev *dev_drum(void) { return &DR_DEV; }
const fd_dev *dev_fx(int dv) { return dv == DV_DELAY ? &DELAY_DEV : dv == DV_REVERB ? &REVERB_DEV : dv == DV_CHORUS ? &CHORUS_DEV : dv == DV_MASTER ? &MASTER_DEV : &NONE_DEV; }

const fd_dev *dev_of(int track, int dv)
{
    const int ty = P.t[track].type;
    switch (dv) {
    case DV_PADS: return ty == TY_KIT ? &KITPAD_DEV : &PAD_DEV;
    case DV_SEQ: return &SEQ_DEV;
    case DV_SOUND:
        if (ty == TY_SYNTH)
            return dev_engine(P.t[track].engine);
        if (ty == TY_KIT)
            return P.t[track].slot[m_cur_slot(&P.t[track])].src == SRC_DRUM ? &DR_DEV : &KIT_DEV;
        if (ty == TY_AUDIO)
            return &LOOP_DEV;
        if (ty == TY_EMPTY)
            return &NOSRC_DEV;
        return &SMP_DEV;
    case DV_MIX: return &MIX_DEV;
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4: return dev_insert(P.t[track].ins[DV_INS_SLOT(dv)]);
    case DV_RETA: case DV_RETB: return dev_insert(P.ret_ins[DV_RET_BUS(dv)]);      /* a chain's kind of effect on a return: the project's, whatever the track */
    default: return dev_fx(dv);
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
        return id == PD_LAYOUT ? (t->type == TY_KIT ? (t->layout < LK_N ? t->layout : LK_VEL) : t->layout) : id == PD_ROOT ? (float)m_t_root(t) : id == PD_SCALE ? (float)(t->ssrc == SS_TRACK ? t->sscale % FD_NSCALE : P.scale) : id == PD_SRC ? (float)(t->ssrc % SS_N) : (float)t->oct;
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
        if (t->type == TY_SYNTH || t->type == TY_AUDIO)
            return t->synth[id % FD_NSYNV];
        return t->slot[slot_of(t)].src == SRC_DRUM && t->type == TY_KIT ? t->slot[slot_of(t)].d[id % DR_NP] : t->slot[slot_of(t)].p[id % SM_NP];
    case DV_MIX:
        return id == MX_LEVEL ? t->level : id == MX_PAN ? t->pan : t->send[(id - MX_S1) & 1];
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4:
        return t->insp[DV_INS_SLOT(dv)][id & (FD_INSP - 1)];
    case DV_RETA: case DV_RETB:
        return P.retp[DV_RET_BUS(dv)][id & (FD_INSP - 1)];
    default:
        return P.fx[id % FX_NP];
    }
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
            c->len = (uint16_t)(i > (FD_NPAGE - c->la) * 16 ? (FD_NPAGE - c->la) * 16 : i);
            c->used = 1;
            m_clip_fit(c);
            break;
        case CL_DIR: c->dir = (uint8_t)i; break;
        default: break;
        }
        break;
    case DV_SOUND:
        if (t->type == TY_SYNTH || t->type == TY_AUDIO) t->synth[id % FD_NSYNV] = v;
        else if (t->type == TY_KIT && t->slot[slot_of(t)].src == SRC_DRUM) t->slot[slot_of(t)].d[id % DR_NP] = v;
        else t->slot[slot_of(t)].p[id % SM_NP] = v;
        break;
    case DV_MIX:
        if (id == MX_LEVEL) t->level = v;
        else if (id == MX_PAN) t->pan = v;
        else t->send[(id - MX_S1) & 1] = v;
        break;
    case DV_INS1: case DV_INS2: case DV_INS3: case DV_INS4:
        t->insp[DV_INS_SLOT(dv)][id & (FD_INSP - 1)] = v;
        break;
    case DV_RETA: case DV_RETB:
        P.retp[DV_RET_BUS(dv)][id & (FD_INSP - 1)] = v;
        break;
    default:
        P.fx[id % FX_NP] = v;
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

void par_text(const fd_param *p, float v, char *num, char *unit, char *spoken)
{
    const float r = par_real(p, v);
    const int i = (int)lroundf(v);
    char cb[8], lb[24];
    unit[0] = 0;
    if (p->kind == K_CHOICE) {
        snprintf(num, 16, "%s", p->choices[i < 0 ? 0 : i > (int)p->max ? (int)p->max : i]);
        if (p->id == CL_SPEED && p->choices == FD_SPEED_NAME)
            snprintf(spoken, 64, "%s: %s", p->name, FD_SPEED_SAY[i & 7]);
        else
            snprintf(spoken, 64, "%s: %s", p->name, num);
        return;
    }
    if (p->kind == K_INT && p->choices && i >= (int)p->min && i <= (int)p->max && p->choices[i - (int)p->min]) {     /* a whole number with a word for this one (FM TONE's INF, its ratios) */
        snprintf(num, 16, "%s", p->choices[i - (int)p->min]);
        snprintf(spoken, 64, "%s: %s", p->name, num);
        return;
    }
    if (p->kind == K_TOGGLE) {
        snprintf(num, 16, "%s", i ? "ON" : "OFF");
        snprintf(spoken, 64, "%s: %s", p->name, i ? "on" : "off");
        return;
    }
    switch (p->unit) {
    case U_HZ:
        if (r >= 1000) {
            snprintf(num, 16, "%.2f", r / 1000), strcpy(unit, "KHZ");
            snprintf(spoken, 64, "%s: %.2f kilohertz", p->name, r / 1000);
        } else {
            snprintf(num, 16, r < 10 ? "%.2f" : "%.0f", r), strcpy(unit, "HZ");
            snprintf(spoken, 64, r < 10 ? "%s: %.2f hertz" : "%s: %.0f hertz", p->name, r);
        }
        break;
    case U_MS:
        if (r >= 1000) {
            snprintf(num, 16, "%.2f", r / 1000), strcpy(unit, "S");
            snprintf(spoken, 64, "%s: %.2f seconds", p->name, r / 1000);
        } else {
            snprintf(num, 16, "%.0f", r), strcpy(unit, "MS");
            snprintf(spoken, 64, "%s: %.0f milliseconds", p->name, r);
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
    case U_PAN: {
        const int pv = (int)lroundf(r);
        if (pv == 0) strcpy(num, "C");
        else snprintf(num, 16, "%c%d", pv < 0 ? 'L' : 'R', pv < 0 ? -pv : pv);
        snprintf(spoken, 64, pv == 0 ? "%s: centre" : pv < 0 ? "%s: %d left" : "%s: %d right", p->name, pv < 0 ? -pv : pv);
        break;
    }
    case U_SEMI:
        snprintf(num, 16, "%+.0f", r), strcpy(unit, "ST");
        snprintf(spoken, 64, "%s: %.0f semitones", p->name, r);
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
