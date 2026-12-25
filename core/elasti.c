/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* ELASTICAT (docs/M0-AUDIT.md 103). Elasticat FM-1's sound engine is in third_party/elasticat as Elasticat has it;
 * here one track of it is given this engine's notes, values and locks, and its sound is added to this engine's.
 *
 * The engine. Each ELASTICAT has an engine of its own, built for one track (elasti_eng.c), inside its state. Of the
 * engine's chain it uses the source, the filter, the amp and the mod section; its effects and sends are left at rest
 * (they are devices of this engine's own: elasti_fx.c).
 *
 * What a note does is the machine's choice, as on Elasticat:
 *   LOOP    the sound runs with the transport, from the moment play begins. A note opens the envelopes. Stopped, a
 *           note plays the loop from its start for as long as it is held.
 *   TRIG    a note plays the stretch from its start, at the note's pitch (middle C: as recorded). More notes held at
 *           once are chord notes, eight at the most.
 *           On both, the notes from C2 up are the loop keys, one a division (docs/M0-AUDIT.md 124): see el_on.
 *   SLICE   a note is a slice: C2 the first, and round again past the last. One at a time.
 *   S.POLY  the same, eight at once.
 *
 * A step's locks are held from its note until the next note: the engine has one set of values a track, so a lock
 * is the track's for that while.
 *
 * The sound. The engine reads whole numbers of two channels; a place of this engine's holds floats. el_serve, on a
 * thread that may take the time, keeps a copy of each ELASTICAT track's sound in the engine's form (EQ). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "elasti.h"
#define EC_TRACKS 1
#include "third_party/elasticat/ec_dsp.h"

_Static_assert(EL_NP <= FD_NINSTV, "an instrument's values");
_Static_assert(EL_NWARP == EC_WARP_COUNT, "the warps, as the engine counts them");

#define EL_GAIN 0.8f
#define EL_MEM ((size_t)13400000)       /* what an engine of one track asks for, and a little (ready() checks it against the engine's own word) */
#define EL_CHUNK 256

/* ------------------------------------------------------------------ the values */
static const char *const W_MACH[] = { "LOOP", "TRIG", "SLICE", "S.POLY" };
static const char *const W_WARP[EL_NWARP] = { "TAPE", "VARI", "DOMINO", "GRAIN", "OLA", "PITCH", "HARM", "WTBL", "FREEZE", "FORMNT", "GSTR", "GSTR2", "CHOP", "STRTCH" };
static const char *const W_WARP_LONG[EL_NWARP] = { "TAPE", "TEMPO VARISPEED", "DOMINO", "GRANULAR", "RANDOM OLA", "PITCH CORRECT", "HARMONIZER", "WAVETABLE",
    "SPECTRAL FREEZE", "FORMANT", "GSTRETCH", "GSTRETCH 2", "CHOPPED", "CLEAN STRETCH" };
static const char *const W_RETURN[] = { "RETURN", "BOOMR", "RESET" };
static const char *const W_CLOOP[] = { "CHOP", "CHOP R", "LOOP", "LOOP R", "PONG", "PONG R", "RUN", "RUN R" };
static const char *const W_SPLAY[] = { "1SHOT", "HOLD", "LOOP", "CONT", "PONG", "CLOOP" };
static const char *const W_WSHAPE[] = { "SINE", "TRI", "SAW", "S&H", "RAND" };
static const char *const W_FILT[] = { "CLASSC", "MORPH", "LADDER", "COMB", "FORMNT", "SVF" };
static const char *const W_FTYPE[] = { "LP", "HP", "BP", "NOTCH" };
static const char *const W_MIXMODE[] = { "STEREO", "M/S" };
static const char *const W_ENVMODE[] = { "ADSR", "AHR" };
static const char *const W_ENV[129] = { [128] = "INF" };       /* an envelope's time, 0..127 on Elasticat's curve; 128 never ends */
static const char *const W_WAVE[] = { "SINE", "TRI", "SAW", "RSAW", "SQR", "RAND" };
static const char *const W_LMODE[] = { "FREE", "TRIG", "ONE", "HOLD" };
static const char *const W_SPEED[] = { "8BAR", "4BAR", "2BAR", "1BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
static const float SPEED_BEATS[10] = { 32, 16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f, 0.0625f };
static const char *const W_MSRC[] = { "OFF", "LFO1", "LFO2", "ENV", "VEL", "AT", "MW", "EXPR", "M1", "M2", "M3", "M4" };
static const char *const W_MDEST[] = { "PITCH", "CUTOFF", "RES", "AMP", "PAN" };

#define L PF_LOCK
#define PCT(id, say, lab, def, pic, fl) { id, say, lab, K_CONT, 0, 100, def, CV_LIN, U_PCT, pic, fl, 0 }
#define BIP(id, say, lab, pic, fl) { id, say, lab, K_CONT, -100, 100, 0.5f, CV_BI, U_PCT, pic, fl, 0 }
#define TOG(id, say, lab, def, pic, fl) { id, say, lab, K_TOGGLE, 0, 1, def, 0, 0, pic, fl, 0 }
#define ENVT(id, say, lab, mx, def, pic) { id, say, lab, K_INT, 0, mx, def, 0, 0, pic, L, W_ENV }
static const fd_param EL_BASE[EL_MOD0] = {
    { EL_MACH, "Machine", "MACHINE", K_CHOICE, 0, ELM_N - 1, 0, 0, 0, PIC_MODE, 0, W_MACH },
    { EL_PITCH, "Pitch", "PITCH", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    PCT(EL_START, "Loop Start", "START", 0, PIC_START, L),
    PCT(EL_END, "Loop End", "END", 1, PIC_SLEN, L),
    TOG(EL_REV, "Reverse", "REVERSE", 0, PIC_REV, L),
    { EL_XFADE, "Crossfade", "XFADE", K_CONT, 0, 250, 0.04f, CV_LIN, U_MS, PIC_FADEIN, L, 0 },
    PCT(EL_RSTART, "Range Start", "RANGE ST", 0, PIC_START, L),
    PCT(EL_REND, "Range End", "RANGE END", 1, PIC_SLEN, L),

    { EL_MODE, "Warp", "WARP", K_INT, 0, EL_NWARP - 1, 0, 0, 0, PIC_MODE, 0, W_WARP },
    PCT(EL_MACRO, "Warp Macro", "MACRO", 0, PIC_AMOUNT, L),
    { EL_RATE, "Warp Rate", "RATE", K_CONT, 0.0625f, 8, 0.5714286f, CV_EXP, U_HUND, PIC_SPEED, L, 0 },
    { EL_STEPS, "Sample Steps", "STEPS", K_INT, 1, 128, 16, 0, U_STEPS, PIC_LENGTH, 0, 0 },
    { EL_FADE, "Mode Fade", "MODE FADE", K_CONT, 1, 250, 0.7085f, CV_EXP, U_MS, PIC_FADEIN, 0, 0 },
    { EL_DIV, "Loop Division", "DIVISION", K_INT, 2, 32, 16, 0, 0, PIC_BAR, 0, 0 },
    { EL_RETURN, "Playhead Return", "RETURN", K_CHOICE, 0, 2, 1, 0, 0, PIC_DIR, 0, W_RETURN },
    TOG(EL_PORTA, "Portamento", "PORTA", 0, PIC_GLIDE, 0),

    { EL_GSIZE, "Grain Size", "SIZE", K_CONT, 2, 500, 0.6681f, CV_EXP, U_MS, PIC_SLEN, L, 0 },
    { EL_GDENS, "Grain Density", "DENSITY", K_INT, 1, 64, 8, 0, 0, PIC_BAR, L, 0 },
    { EL_GJIT, "Grain Spread", "SPREAD", K_CONT, 0, 250, 0.04f, CV_LIN, U_MS, PIC_BAR, L, 0 },
    { EL_GSPEED, "Grain Speed", "SPEED", K_CONT, 0, 4, 0.25f, CV_LIN, U_HUND, PIC_SPEED, L, 0 },
    PCT(EL_GSRAND, "Grain Speed Random", "RANDOM", 0, PIC_CHANCE, L),
    PCT(EL_GDIR, "Grain Direction", "DIRECTION", 1, PIC_DIR, L),

    { EL_CSTEPS, "Chop Steps", "CHOP", K_INT, 1, 64, 16, 0, 0, PIC_BAR, L, 0 },
    { EL_CLEN, "Chop Slice Length", "SLICE LEN", K_CONT, 0.05f, 32, 0.4636f, CV_EXP, U_HUND, PIC_SLEN, L, 0 },
    { EL_CLOOP, "Chop Loop", "LOOP", K_CHOICE, 0, 7, 2, 0, 0, PIC_MODE, L, W_CLOOP },
    { EL_CATK, "Chop Attack", "ATTACK", K_CONT, 0.1f, 200, 0.3941f, CV_EXP, U_MS, PIC_AA, L, 0 },
    PCT(EL_CHOLD, "Chop Gate", "GATE", 0.9f, PIC_LENGTH, L),
    { EL_CREL, "Chop Release", "RELEASE", K_CONT, 0.1f, 200, 0.6059f, CV_EXP, U_MS, PIC_AR, L, 0 },

    { EL_SCOUNT, "Slice Count", "COUNT", K_INT, 1, 32, 16, 0, 0, PIC_BAR, L, 0 },
    { EL_SMODE, "Slice Play", "PLAY", K_CHOICE, 0, 5, 0, 0, 0, PIC_MODE, L, W_SPLAY },
    TOG(EL_SREV, "Slice Reverse", "REVERSE", 0, PIC_REV, L),
    TOG(EL_SSYNC, "Slice Sync", "SYNC", 1, PIC_SNAP, 0),
    { EL_SRATE, "Slice Rate", "RATE", K_CONT, 0.1f, 8, 0.5254670f, CV_EXP, U_HUND, PIC_SPEED, L, 0 },
    TOG(EL_POLY, "Poly", "POLY", 0, PIC_BAR, 0),

    { EL_H1, "Interval 1", "INTRVL 1", K_INT, -24, 24, 7, 0, U_SEMI, PIC_TUNE, L, 0 },
    { EL_H2, "Interval 2", "INTRVL 2", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { EL_H3, "Interval 3", "INTRVL 3", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },
    { EL_OWIN, "O L A Window", "OLA WIN", K_CONT, 5, 500, 0.6021f, CV_EXP, U_MS, PIC_SLEN, L, 0 },
    { EL_OSRCH, "O L A Wander", "WANDER", K_CONT, 0, 100, 0.15f, CV_LIN, U_MS, PIC_BAR, L, 0 },
    { EL_PWIN, "Pitch Window", "PITCH WIN", K_CONT, 5, 2000, 0.6157f, CV_EXP, U_MS, PIC_SLEN, L, 0 },
    PCT(EL_PDISP, "Pitch Dispersion", "DISPERSE", 0, PIC_DETUNE, L),

    { EL_WSIZE, "Table Size", "TABLE", K_INT, 2, 64, 8, 0, 0, PIC_BAR, L, 0 },
    { EL_WCYCLE, "Cycle Width", "CYCLE", K_CONT, 16, 8192, 0.581f, CV_EXP, U_NUM, PIC_SLEN, L, 0 },
    { EL_WRATE, "Table L F O Rate", "LFO RATE", K_CONT, 0.01f, 8000, 0, CV_EXP, U_HZ, PIC_LRATE, L, 0 },
    BIP(EL_WDEPTH, "Table L F O Depth", "LFO DEPTH", PIC_AMOUNT, L),
    { EL_WSHAPE, "Table L F O Shape", "LFO SHAPE", K_CHOICE, 0, 4, 0, 0, 0, PIC_LWAVE, L, W_WSHAPE },
    PCT(EL_FREEZE, "Freeze", "FREEZE", 0, PIC_AMOUNT, L),
    PCT(EL_BLUR, "Spectral Blur", "BLUR", 0, PIC_AMOUNT, L),
    { EL_FORMANT, "Formant Shift", "FORMANT", K_INT, -24, 24, 0, 0, U_SEMI, PIC_TUNE, L, 0 },

    { EL_FMACH, "Filter Machine", "FILTER", K_CHOICE, 0, 5, 0, 0, 0, PIC_MODE, 0, W_FILT },
    { EL_FTYPE, "Filter Type", "TYPE", K_CHOICE, 0, 3, 0, 0, 0, PIC_FTYPE, L, W_FTYPE },
    { EL_CUT, "Filter Frequency", "CUTOFF", K_CONT, 20, 20000, 1, CV_EXP, U_HZ, PIC_CUTOFF, L, 0 },
    PCT(EL_RES, "Filter Resonance", "RESONANCE", 0, PIC_RES, L),
    PCT(EL_FDRIVE, "Filter Drive", "DRIVE", 0, PIC_DRIVE, L),
    PCT(EL_MORPH, "Filter Morph", "MORPH", 0.5f, PIC_AMOUNT, L),
    BIP(EL_BAL, "Filter Balance", "BALANCE", PIC_PAN, L),
    PCT(EL_FMIX, "Filter Mix", "MIX", 1, PIC_OSCMIX, L),

    { EL_FMM, "Filter Mix Mode", "MIX MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, W_MIXMODE },
    { EL_FEMODE, "Filter Envelope Mode", "ENV MODE", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, 0, W_ENVMODE },
    ENVT(EL_FATK, "Filter Attack", "ATTACK", 127, 0, PIC_FA),
    ENVT(EL_FDEC, "Filter Decay", "DECAY", 127, 64, PIC_FD),
    PCT(EL_FSUS, "Filter Sustain", "SUSTAIN", 0.7874f, PIC_FS, L),
    ENVT(EL_FREL, "Filter Release", "RELEASE", 128, 0, PIC_FR),
    ENVT(EL_FHOLD, "Filter Hold", "HOLD", 128, 128, PIC_LENGTH),
    BIP(EL_FDEPTH, "Filter Envelope Depth", "DEPTH", PIC_ENVAMT, L),

    { EL_EMODE, "Envelope Mode", "ENV MODE", K_CHOICE, 0, 1, 1, 0, 0, PIC_MODE, 0, W_ENVMODE },
    ENVT(EL_ATK, "Attack", "ATTACK", 127, 0, PIC_AA),
    ENVT(EL_DEC, "Decay", "DECAY", 127, 64, PIC_AD),
    PCT(EL_SUS, "Sustain", "SUSTAIN", 0.7874f, PIC_AS, L),
    ENVT(EL_REL, "Release", "RELEASE", 128, 128, PIC_AR),
    ENVT(EL_HOLD, "Hold", "HOLD", 128, 128, PIC_LENGTH),
    PCT(EL_LEVEL, "Level", "LEVEL", 0.7874f, PIC_LEVEL, L),
    { EL_PAN, "Pan", "PAN", K_CONT, -100, 100, 0.5f, CV_BI, U_PAN, PIC_PAN, L, 0 },

    { EL_L1WAVE, "L F O 1 Wave", "WAVE 1", K_CHOICE, 0, 5, 0, 0, 0, PIC_LWAVE, 0, W_WAVE },
    { EL_L1MODE, "L F O 1 Mode", "MODE 1", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, 0, W_LMODE },
    { EL_L1SPEED, "L F O 1 Speed", "SPEED 1", K_INT, 0, 9, 3, 0, 0, PIC_LRATE, L, W_SPEED },
    BIP(EL_L1DEPTH, "L F O 1 Depth", "DEPTH 1", PIC_AMOUNT, L),
    { EL_L2WAVE, "L F O 2 Wave", "WAVE 2", K_CHOICE, 0, 5, 0, 0, 0, PIC_LWAVE, 0, W_WAVE },
    { EL_L2MODE, "L F O 2 Mode", "MODE 2", K_CHOICE, 0, 3, 0, 0, 0, PIC_MODE, 0, W_LMODE },
    { EL_L2SPEED, "L F O 2 Speed", "SPEED 2", K_INT, 0, 9, 3, 0, 0, PIC_LRATE, L, W_SPEED },
    BIP(EL_L2DEPTH, "L F O 2 Depth", "DEPTH 2", PIC_AMOUNT, L),

    { EL_MATK, "Mod Attack", "ATTACK", K_CONT, 0.1f, 4000, 0, CV_EXP, U_MS, PIC_AA, L, 0 },
    { EL_MDEC, "Mod Decay", "DECAY", K_CONT, 0.1f, 4000, 0.6901f, CV_EXP, U_MS, PIC_AD, L, 0 },
    PCT(EL_MSUS, "Mod Sustain", "SUSTAIN", 0.7874f, PIC_AS, L),
    { EL_MREL, "Mod Release", "RELEASE", K_CONT, 0.1f, 4000, 0.6901f, CV_EXP, U_MS, PIC_AR, L, 0 },
    BIP(EL_MDEPTH, "Mod Envelope Depth", "DEPTH", PIC_ENVAMT, L),
    BIP(EL_VDEPTH, "Velocity Depth", "VELOCITY", PIC_VEL, L),

    PCT(EL_M1, "Macro 1", "MACRO 1", 0, PIC_AMOUNT, L),
    PCT(EL_M2, "Macro 2", "MACRO 2", 0, PIC_AMOUNT, L),
    PCT(EL_M3, "Macro 3", "MACRO 3", 0, PIC_AMOUNT, L),
    PCT(EL_M4, "Macro 4", "MACRO 4", 0, PIC_AMOUNT, L),
};
#undef L

fd_param EL_PAR[EL_NP];                 /* devices.c describes the device with these */
static char EL_LABEL[24][12], EL_NAME[24][28];
static int g_setup;

void el_setup(void)
{
    static const char *const LAB[3] = { "SRC", "DEST", "DEPTH" }, *const SAY[3] = { "Source", "Destination", "Depth" };
    int i;
    if (g_setup)
        return;
    memcpy(EL_PAR, EL_BASE, sizeof EL_BASE);
    for (i = 0; i < 24; i++) {
        fd_param *p = &EL_PAR[EL_MOD0 + i];
        const int k = i % 3, slot = i / 3 + 1;
        snprintf(EL_LABEL[i], sizeof EL_LABEL[i], "%s %d", LAB[k], slot), snprintf(EL_NAME[i], sizeof EL_NAME[i], "Mod %d %s", slot, SAY[k]);
        p->id = (uint8_t)(EL_MOD0 + i), p->name = EL_NAME[i], p->label = EL_LABEL[i], p->picto = k == 0 ? PIC_RT_OUT : PIC_RT_IN, p->flags = 0;      /* (the signs WAVES draws for its matrix) */
        if (k == 0)
            p->kind = K_INT, p->min = 0, p->max = 11, p->def = 0, p->choices = W_MSRC;
        else if (k == 1)
            p->kind = K_CHOICE, p->min = 0, p->max = 4, p->def = 0, p->choices = W_MDEST;
        else
            p->kind = K_CONT, p->min = -100, p->max = 100, p->def = 0.5f, p->curve = CV_BI, p->unit = U_PCT, p->picto = PIC_AMOUNT;
    }
    {                                                   /* which of its sounds: a step can lock it */
        fd_param *p = &EL_PAR[EL_SAMPLE];
        memset(p, 0, sizeof *p);
        p->id = EL_SAMPLE, p->name = "Sample", p->label = "SAMPLE", p->kind = K_INT, p->min = 1, p->max = EL_POOL, p->def = 1, p->picto = PIC_START, p->flags = PF_LOCK;
    }
    g_setup = 1;
}
const char *el_warp_name(int i) { return W_WARP_LONG[i < 0 ? 0 : i >= EL_NWARP ? EL_NWARP - 1 : i]; }

/* ------------------------------------------------------------------ each track's sound, in the engine's form
 * The engine reads whole numbers; a place holds floats. The copy is made on a thread that may take the time, and no
 * thread but the one that makes the sound takes the engine's lock for it:
 *   - the thread that makes the sound sees that its track's sound is not the one its copy was made of, and asks
 *     (ASK, written between two counts of ASKSEQ so that a reader knows a torn one);
 *   - el_serve, on the other thread, makes the copy in a block of its own and leaves it in NEW;
 *   - the thread that makes the sound takes it from there, and puts the copy it had by (d_trash).
 * While el_serve reads a sound, sounds put by are not freed (d_trash_hold): it first sees that the place still holds
 * the sound that was asked about, so what it reads is there until it is done. */
typedef struct { const float *d, *r; int n; float rate; uint32_t sum; } el_ask;
typedef struct { el_ask of; int16_t q[]; } el_snd;
static el_ask ASK[FD_NT][EL_POOL];              /* a place of the track's sixteen each */
static volatile uint32_t ASKSEQ[FD_NT][EL_POOL];
static el_snd *volatile NEW[FD_NT][EL_POOL];
static void *EST[FD_NT];                /* the state of the track's ELASTICAT, while it has one */

static uint32_t sum_of(const float *d, int n)
{
    uint32_t h = 2166136261u, u;
    int i;
    for (i = 0; i < 64 && n > 0; i++) {
        memcpy(&u, &d[(int)((int64_t)i * (n - 1) / 63)], sizeof u);
        h = (h ^ u) * 16777619u;
    }
    return h;
}
static int16_t q15(float v) { v *= 32767.f; return (int16_t)(v > 32767.f ? 32767 : v < -32767.f ? -32767 : lrintf(v)); }
static int same(const el_ask *a, const el_ask *b) { return a->d == b->d && a->r == b->r && a->n == b->n && a->sum == b->sum; }

int d_trash_hold(void);
void d_trash_release(void);
void el_serve(void)
{
    static uint32_t done[FD_NT][EL_POOL];
    int t, k;
    if (!d_trash_hold())                                /* sounds are being freed, or another thread is here: the next time round */
        return;
    for (t = 0; t < FD_NT; t++)
        for (k = 0; k < EL_POOL; k++) {
            const uint32_t seq = __atomic_load_n(&ASKSEQ[t][k], __ATOMIC_ACQUIRE);
            el_ask a;
            el_snd *mk, *old;
            int i;
            if ((seq & 1u) || seq == done[t][k])
                continue;
            a = ASK[t][k];
            if (__atomic_load_n(&ASKSEQ[t][k], __ATOMIC_ACQUIRE) != seq)
                continue;
            if (!a.d) {
                done[t][k] = seq;
                continue;
            }
            if (d_sample_data(t, k) != a.d || d_sample_frames(t, k) != a.n || d_sample_right(t, k) != a.r)
                continue;                               /* the place holds another sound by now: it will be asked about again */
            if (!(mk = malloc(sizeof *mk + sizeof(int16_t) * 2 * (size_t)a.n)))
                continue;
            mk->of = a;
            for (i = 0; i < a.n; i++)
                mk->q[2 * i] = q15(a.d[i]), mk->q[2 * i + 1] = a.r ? q15(a.r[i]) : mk->q[2 * i];
            done[t][k] = seq;
            old = __atomic_exchange_n(&NEW[t][k], mk, __ATOMIC_ACQ_REL);
            free(old);                                  /* one made before and never taken */
        }
    d_trash_release();
}

/* ------------------------------------------------------------------ the instrument */
#define NHELD 16
#define CH1 9                           /* the engine's chord slots used here, eight from this one: those below it end with the track's next note */
typedef struct {
    _Alignas(16) unsigned char mem[EL_MEM];
    ec_dsp_t *d;
    uint8_t ready, run, mach;
    int8_t t;
    el_snd *snd[EL_POOL];               /* the copies made of its sounds, a place each */
    el_ask asked[EL_POOL];              /* the sound it last asked for a copy of, a place each */
    int8_t use, want, turn;             /* use: the place the engine reads now and one, 0 none. want: the one its SAMPLE value names. turn: the place looked at next */
    float bpm;
    int key;                            /* TRIG: how far the note sounding is from middle C */
    int in;                             /* how much of that is in the pitch the engine has now: a chord note's is counted from it */
    struct { int16_t pitch; uint8_t on, kind; int16_t n; } held[NHELD];        /* kind: 0 the main note, 1 a chord note (n its slot), 2 a slice (n), 3 a loop key (n), 4 the loop played stopped */
    int npitch, nch;                    /* the newest note held, and the place its own bend is at (core.h, md_ch: 807): the engine has one bend for all it plays */
    uint32_t lk[4];                     /* the newest note's locks */
    float lv[EL_NP];
    ec_track_params_t cur;
    float buf[2 * EL_CHUNK];
} el_state;

/* the engine begun again (d_init): every state is freed there, and none is looked at again (docs/M0-AUDIT.md 128) */
/* the engine begun again (d_init, not on the thread that makes the sound, before the states are freed): the copies
 * each state holds and those made and never taken are freed here, or a second set-up leaves them (docs/M0-AUDIT.md
 * 129); then the states it knew are gone */
void el_forget(void)
{
    int t, k;
    for (t = 0; t < FD_NT; t++)
        for (k = 0; k < EL_POOL; k++) {
            el_state *s = EST[t];
            if (s && s->snd[k])
                free(s->snd[k]), s->snd[k] = 0;
            free(__atomic_exchange_n(&NEW[t][k], (el_snd *)0, __ATOMIC_ACQ_REL));
        }
    memset(EST, 0, sizeof EST);
}
void el_bind(void *state, int t) { el_state *s = state; s->t = (int8_t)t; s->use = 0; EST[t & (FD_NT - 1)] = s; }
void el_unbind(void *state)
{
    el_state *s = state;
    if (EST[s->t & (FD_NT - 1)] == s)
        EST[s->t & (FD_NT - 1)] = 0;
    {                                                   /* its engine reads no more: the copies are put by with it */
        int k;
        for (k = 0; k < EL_POOL; k++)
            if (s->snd[k])
                d_trash(s->snd[k]), s->snd[k] = 0;
        s->use = 0;
    }
}
/* the engine reads the copy made of place k (which there is) */
static void give(el_state *s, int k)
{
    ec_sample_t sm;
    const el_snd *g = s->snd[k];
    memset(&sm, 0, sizeof sm);
    sm.data = g->q, sm.frames = (uint32_t)g->of.n, sm.rate = g->of.rate > 0 ? g->of.rate : FD_SR, sm.channels = g->of.r ? 2 : 1;
    ec_dsp_set_sample(s->d, 0, &sm);
    s->use = (int8_t)(k + 1);
}
/* On the thread that makes the sound: is the sound in place k still the one the copy is of? If not a copy is asked
 * for; and one that has been made is taken. A place past the first that holds the starter sound holds nothing */
static void sound1(el_state *s, int k)
{
    const int t = s->t & (FD_NT - 1);
    el_ask now;
    el_snd *got;
    memset(&now, 0, sizeof now);
    if (k == 0 || strcmp(P.t[t].slot[k].path, "builtin:16"))
        now.d = d_sample_data(t, k), now.n = d_sample_frames(t, k);
    if (now.d && now.n >= 4)
        now.r = d_sample_right(t, k), now.rate = (float)d_sample_rate(t, k), now.sum = sum_of(now.d, now.n);
    else
        now.d = 0, now.n = 0;
    if (!same(&now, &s->asked[k])) {
        const uint32_t seq = ASKSEQ[t][k];
        __atomic_store_n(&ASKSEQ[t][k], seq + 1, __ATOMIC_RELEASE);
        ASK[t][k] = now;
        __atomic_store_n(&ASKSEQ[t][k], seq + 2, __ATOMIC_RELEASE);
        s->asked[k] = now;
        if (!now.d && s->snd[k]) {                      /* no sound there any more: the engine is told before the copy goes */
            if (s->d && s->use == k + 1)
                ec_dsp_set_sample(s->d, 0, 0), s->use = 0;
            d_trash(s->snd[k]), s->snd[k] = 0;
        }
    }
    if (!s->d || !__atomic_load_n(&NEW[t][k], __ATOMIC_ACQUIRE))    /* (an engine not yet set up leaves it there for its first sound) */
        return;
    got = __atomic_exchange_n(&NEW[t][k], 0, __ATOMIC_ACQ_REL);
    if (!got)
        return;
    if (same(&got->of, &s->asked[k])) {
        el_snd *old = s->snd[k];
        s->snd[k] = got;
        if (s->use == k + 1)                                /* the one it reads, made anew: it reads the new one before the old goes */
            give(s, k);
        if (old)
            d_trash(old);
    } else
        d_trash(got);                                   /* of a sound the track no longer holds */
}
/* The place it should read is the one its SAMPLE value names; one that holds nothing leaves it reading what it read.
 * all: every place is looked at (where one thread does everything); else the one wanted and one more, in turn, so
 * sixteen sounds cost a block of sound no more than two */
static void sound(el_state *s, int all)
{
    const int w = s->want & (EL_POOL - 1);
    int k;
    if (all)
        for (k = 0; k < EL_POOL; k++)
            sound1(s, k);
    else {
        sound1(s, w);
        s->turn = (int8_t)((s->turn + 1) & (EL_POOL - 1));
        if (s->turn != w)
            sound1(s, s->turn);
    }
    if (s->d && s->snd[w] && s->use != w + 1)
        give(s, w);
    else if (s->d && !s->use)                        /* nothing read yet and the one wanted holds nothing: the first that holds a sound */
        for (k = 0; k < EL_POOL; k++)
            if (s->snd[k]) {
                give(s, k);
                break;
            }
}
/* Where one thread does everything (the page's engine, the checks): after a command each ELASTICAT's sound is asked
 * about and made at once, so the next sound made has it */
void el_settle(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (EST[t])
            sound(EST[t], 1);
    el_serve();
    for (t = 0; t < FD_NT; t++)
        if (EST[t])
            sound(EST[t], 1);
}

static float val(const el_state *s, const fd_inctx *x, int id)
{
    return par_real(&EL_PAR[id], (s->lk[id >> 5] >> (id & 31)) & 1u ? s->lv[id] : x->v[id]);
}
static int vali(const el_state *s, const fd_inctx *x, int id)
{
    const fd_param *p = &EL_PAR[id];
    const int v = (int)lroundf(val(s, x, id));
    return v < (int)p->min ? (int)p->min : v > (int)p->max ? (int)p->max : v;
}
/* the place its SAMPLE value names, 0 to 15 (a project written before it had the value says none: the first) */
static int want_of(const el_state *s, const fd_inctx *x)
{
    const int w = vali(s, x, EL_SAMPLE) - 1;
    return w < 0 ? 0 : w >= EL_POOL ? EL_POOL - 1 : w;
}

/* The slice a key plays, and the event that strikes it (docs/M0-AUDIT.md 124): C2 is always the first and each key up
 * the next, round again past the last. Up to 24 slices, middle C is the first as well, so notes written from there
 * play as they did. A slice with a line moved by hand has its own ends, in the loop's measure (docs/M0-AUDIT.md 116) */
static int slice_ev(const el_state *s, const fd_inctx *x, int pitch, float vel, ec_event_t *e)
{
    const int count = vali(s, x, EL_SCOUNT), from = count <= 24 && pitch >= 60 ? pitch - 60 : pitch - 36, slice = ((from % count) + count) % count + 1;
    const float *cut = P.t[s->t & (FD_NT - 1)].cut;
    const int moved = (slice >= 2 && cut[slice - 2] > 0) || (slice <= count - 1 && slice - 1 < FD_NCUT && cut[slice - 1] > 0);
    memset(e, 0, sizeof *e);
    e->type = EC_EV_SLICE_ON, e->slice = slice, e->velocity = vel, e->pitch = (float)vali(s, x, EL_PITCH);
    e->start = e->end = -1;
    if (moved) {
        const float ls = val(s, x, EL_START) * 1.28f, le = val(s, x, EL_END) * 1.28f;
        float a = el_cut_at(cut, count, slice - 1), b = el_cut_at(cut, count, slice);
        if (b < a + 0.002f)
            b = a + 0.002f;
        e->start = ls + (le - ls) * a, e->end = ls + (le - ls) * b;
    }
    return slice;
}

static void params(el_state *s, const fd_inctx *x)
{
    static const int MACH[ELM_N] = { EC_MACH_LOOP, EC_MACH_LOOP_TRIG, EC_MACH_GRID_SLICE, EC_MACH_SLICE_POLY };
    ec_track_params_t p;
    int i;
#define V(id) val(s, x, id)
#define I(id) vali(s, x, id)
    ec_track_params_default(&p);
    s->mach = (uint8_t)I(EL_MACH);
    p.machine = MACH[s->mach], p.poly = I(EL_POLY);
    {   /* the track's pitch moves with its note, and the engine's chord notes with the track: what they are counted from
         * moves back as far, so each stays at its own key (docs/M0-AUDIT.md 711) */
        const int key = s->mach == ELM_TRIG ? s->key : 0;
        if (key != s->in)
            ec_dsp_chord_shift(s->d, 0, (float)(s->in - key)), s->in = key;
    }
    p.pitch = (float)(I(EL_PITCH) + s->in);
    p.loop_start = V(EL_START) * 1.28f, p.loop_end = V(EL_END) * 1.28f;
    p.range_start = V(EL_RSTART) * 1.28f, p.range_end = V(EL_REND) * 1.28f;
    {                                                   /* STEPS is how long the range lasts (docs/M0-AUDIT.md 111): the engine's own count is for the whole sound */
        const float rf = fabsf(V(EL_REND) - V(EL_RSTART)) / 100;
        p.sample_steps = (float)I(EL_STEPS) / (rf < 0.03125f ? 0.03125f : rf > 1 ? 1 : rf);
    }
    p.loop_reverse = I(EL_REV), p.xfade = V(EL_XFADE) / 1000;
    p.mode = I(EL_MODE) + 1, p.mode_macro = V(EL_MACRO) / 100, p.warp_rate = V(EL_RATE);
    p.mode_switch_fade = V(EL_FADE) / 1000, p.loop_division = I(EL_DIV) & ~1, p.playhead_return = I(EL_RETURN) + 1, p.portamento = I(EL_PORTA);
    p.grain_size = V(EL_GSIZE) / 1000, p.grain_density = (float)I(EL_GDENS), p.grain_jitter = V(EL_GJIT) / 1000;
    p.grain_speed = V(EL_GSPEED), p.grain_speed_rand = V(EL_GSRAND) / 100, p.grain_direction = V(EL_GDIR) / 100;
    p.chop_steps = I(EL_CSTEPS), p.chop_slice_len = V(EL_CLEN), p.chop_loop_mode = I(EL_CLOOP) + 1;
    p.chop_attack = V(EL_CATK) / 1000, p.chop_hold = V(EL_CHOLD) / 100, p.chop_release = V(EL_CREL) / 1000;
    p.slice_count = I(EL_SCOUNT), p.slice_play_mode = I(EL_SMODE) + 1, p.slice_reverse = I(EL_SREV), p.slice_sync = I(EL_SSYNC), p.slice_rate = V(EL_SRATE);
    p.harm_interval[0] = (float)I(EL_H1), p.harm_interval[1] = (float)I(EL_H2), p.harm_interval[2] = (float)I(EL_H3);
    p.wsola_window = V(EL_OWIN) / 1000, p.wsola_search = V(EL_OSRCH) / 1000, p.pv_window = V(EL_PWIN) / 1000, p.pv_dispersion = V(EL_PDISP) / 100;
    p.wt_window = I(EL_WSIZE), p.wt_cycle = V(EL_WCYCLE), p.wt_lfo_rate = V(EL_WRATE) < 0.011f ? 0 : V(EL_WRATE);
    p.wt_lfo_depth = V(EL_WDEPTH) / 100, p.wt_lfo_shape = I(EL_WSHAPE) + 1;
    p.freeze_amount = V(EL_FREEZE) / 100, p.spectral_blur = V(EL_BLUR) / 100, p.formant_shift = (float)I(EL_FORMANT);
    p.filter_machine = I(EL_FMACH) + 1, p.filter_type = I(EL_FTYPE) + 1, p.filter_cutoff = V(EL_CUT);
    p.filter_res = V(EL_RES) / 100, p.filter_drive = V(EL_FDRIVE) / 100, p.filter_morph = V(EL_MORPH) / 100;
    p.filter_balance = V(EL_BAL) / 100, p.filter_mix = V(EL_FMIX) / 100, p.filter_mix_mode = I(EL_FMM) + 1;
    p.filter_env_mode = I(EL_FEMODE) + 1;
    p.filter_env_attack = ec_xf_env_seconds((float)I(EL_FATK), 3), p.filter_env_decay = ec_xf_env_seconds((float)I(EL_FDEC), 3);
    p.filter_env_sustain = V(EL_FSUS) / 100;
    p.filter_env_release = ec_xf_env_seconds((float)I(EL_FREL), 3), p.filter_env_hold = ec_xf_env_seconds((float)I(EL_FHOLD), 3);
    p.filter_env_depth = V(EL_FDEPTH) / 100;
    p.env_mode = I(EL_EMODE) + 1;
    p.env_attack = ec_xf_env_seconds((float)I(EL_ATK), 3), p.env_decay = ec_xf_env_seconds((float)I(EL_DEC), 3), p.env_sustain = V(EL_SUS) / 100;
    p.env_release = ec_xf_env_seconds((float)I(EL_REL), 3), p.env_hold = ec_xf_env_seconds((float)I(EL_HOLD), 3);
    p.amp = V(EL_LEVEL) / 100, p.pan = V(EL_PAN) / 100;
    for (i = 0; i < 2; i++) {
        p.mod.lfo[i].wave = I(EL_L1WAVE + 4 * i), p.mod.lfo[i].mode = I(EL_L1MODE + 4 * i);
        p.mod.lfo[i].beats = SPEED_BEATS[I(EL_L1SPEED + 4 * i)], p.mod.lfo[i].depth = V(EL_L1DEPTH + 4 * i) / 100;
    }
    p.mod.menv_attack = V(EL_MATK) / 1000, p.mod.menv_decay = V(EL_MDEC) / 1000, p.mod.menv_sustain = V(EL_MSUS) / 100;
    p.mod.menv_release = V(EL_MREL) / 1000, p.mod.menv_depth = V(EL_MDEPTH) / 100, p.mod.mvel_depth = V(EL_VDEPTH) / 100;
    for (i = 0; i < 4; i++)
        p.mod.macro_base[i] = V(EL_M1 + i) / 100;
    for (i = 0; i < EC_MOD_SLOTS; i++) {
        p.mod.slot[i].src = I(EL_MOD0 + 3 * i), p.mod.slot[i].bus = I(EL_MOD0 + 3 * i + 1);
        p.mod.slot[i].depth = p.mod.slot[i].src ? V(EL_MOD0 + 3 * i + 2) / 100 : 0;
    }
#undef V
#undef I
    if (memcmp(&p, &s->cur, sizeof p)) {
        const int count = s->cur.slice_count;
        s->cur = p;
        ec_dsp_track_params(s->d, 0, &p);       /* (what sounds follows: the engine's envelopes, slices, grains) */
        if (count != p.slice_count && (s->mach == ELM_SLICE || s->mach == ELM_POLY))
            for (i = 0; i < NHELD; i++)         /* the slice count turned: a key held goes on in the slice it plays now */
                if (s->held[i].on && s->held[i].kind == 2) {
                    ec_event_t e;
                    const int now = slice_ev(s, x, s->held[i].pitch, 1, &e);     /* (its velocity is the voice's own) */
                    if (ec_dsp_slice_move(s->d, 0, s->held[i].n, &e))
                        s->held[i].n = (int16_t)now;
                }
    }
}

static int ready(el_state *s, const fd_inctx *x)
{
    if (s->ready)
        return s->ready == 1;
    el_setup();
    if (ec_dsp_mem_size() > sizeof s->mem) {            /* (tools/elastitest.c says so too) */
        s->ready = 2;
        return 0;
    }
    s->d = ec_dsp_init(s->mem, x->rate);
    s->bpm = 0, s->run = 0, s->in = 0;
    memset(&s->cur, 0, sizeof s->cur);
    s->ready = 1;
    return 1;
}

static void ev(el_state *s, int type, int slice, float value, int flags, float vel, float pitch)
{
    ec_event_t e;
    memset(&e, 0, sizeof e);
    e.type = type, e.slice = slice, e.value = value, e.flags = flags, e.velocity = vel, e.pitch = pitch;
    e.start = e.end = -1;
    ec_dsp_event(s->d, &e);
}

/* the engine's transport: LOOP runs with this engine's; the other machines play whenever a note says */
static void transport(el_state *s)
{
    const int want = s->mach == ELM_LOOP ? Q.playing != 0 : 1;
    if (want == s->run)
        return;
    s->run = (uint8_t)want;
    ec_dsp_transport(s->d, 0, want, want);
}

static int held_n(const el_state *s, int kind)
{
    int i, n = 0;
    for (i = 0; i < NHELD; i++)
        n += s->held[i].on && (kind < 0 || s->held[i].kind == kind);
    return n;
}
static void hold(el_state *s, int pitch, int kind, int n)
{
    int i;
    for (i = 0; i < NHELD; i++)
        if (!s->held[i].on) {
            s->held[i].on = 1, s->held[i].pitch = (int16_t)pitch, s->held[i].kind = (uint8_t)kind, s->held[i].n = (int16_t)n;
            return;
        }
}
static void let_go(el_state *s, int i)
{
    const int kind = s->held[i].kind, n = s->held[i].n;
    s->held[i].on = 0;
    switch (kind) {
    case 0:
        if (held_n(s, 0) || held_n(s, 3))
            break;
        ev(s, EC_EV_NOTE_OFF, 0, 0, 0, 0, 0);
        /* TRIG, and an envelope that holds for ever (AHR, HOLD at INF): nothing of the engine's would end the note, so its
         * gate is shut here, as a step's length shuts it on Elasticat. An envelope with an end is left to end it */
        if (s->mach == ELM_TRIG && s->cur.env_mode == EC_ENV_AHR && s->cur.env_hold >= EC_ENV_INF_SECONDS / 10) {
            ec_event_t e;
            memset(&e, 0, sizeof e);
            e.type = EC_EV_TRIG, e.flags = EC_TF_GHOST, e.length = 1, e.start = e.end = -1;
            ec_dsp_event(s->d, &e);
        }
        break;
    case 1: ev(s, EC_EV_CHORD_OFF, n, 0, 0, 0, 0); break;
    case 2: ev(s, EC_EV_SLICE_OFF, n, 0, 0, 0, 0); break;
    case 3:
        ev(s, EC_EV_LOOP_KEY, n, 0, 0, 0, 0);
        if (!held_n(s, 0) && !held_n(s, 3))
            ev(s, EC_EV_NOTE_OFF, 0, 0, 0, 0, 0);
        break;
    default:
        if (!held_n(s, 4))
            ev(s, EC_EV_LOOP_KEY, 0, 0, EC_TF_AUDITION, 0, 0);
        break;
    }
}

static void el_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    el_state *s = state;
    const float vel = (float)(n->vel < 1 ? 1 : n->vel > 127 ? 127 : n->vel) / 127;
    const int up = n->pitch - 60, kk = n->pitch - 36;   /* (kk: slices and loop keys are counted from C2, note 36) */
    int i;
    if (!ready(s, x))
        return;
    memset(s->lk, 0, sizeof s->lk);
    for (i = 0; i < EL_NP && n->lockw; i++)             /* the step's locks: the track's values until the next note */
        if ((n->lockw[i >> 5] >> (i & 31)) & 1u)
            s->lv[i] = n->lockv[i], s->lk[i >> 5] |= 1u << (i & 31);
    for (i = 0; i < NHELD; i++)                         /* the same key again: the one before is let go first */
        if (s->held[i].on && s->held[i].pitch == n->pitch)
            let_go(s, i);
    s->npitch = n->pitch, s->nch = n->chan;
    s->want = (int8_t)want_of(s, x);     /* the step's sound, where it locks one: before the note */
    sound1(s, s->want);                                 /* (a copy of it made and not yet taken is taken now) */
    if (s->want + 1 != s->use && s->want >= 0 && s->want < EL_POOL && s->snd[s->want])
        give(s, s->want);
    s->mach = (uint8_t)vali(s, x, EL_MACH);
    transport(s);
    /* The loop keys (docs/M0-AUDIT.md 124), as Elasticat's own row of them: from C2 up, a key a division of the loop.
     * Held, the loop plays that division; several held, from the lowest to the highest of them (the engine keeps the
     * span). A key does not start the loop again. While the clock stands a key plays its division for as long as it
     * is held; on TRIG it plays it from its start. The notes above the last loop key are the ones that start the loop, as before */
    if ((s->mach == ELM_LOOP || s->mach == ELM_TRIG) && kk >= 0 && kk < 32 && kk < (vali(s, x, EL_DIV) & ~1)) {
        params(s, x);
        if (s->run && s->mach == ELM_LOOP && !held_n(s, 0) && !held_n(s, 3))      /* nothing sounds yet: the loop is started, once */
            ev(s, EC_EV_TRIG, 0, 0, 0, vel, 0);
        ev(s, EC_EV_LOOP_KEY, kk + 1, 1, s->run ? 0 : EC_TF_AUDITION, vel, 0);
        hold(s, n->pitch, 3, kk + 1);
        ev(s, EC_EV_MOD_TRIG, 0, 0, EC_TF_LFO | EC_TF_MENV, vel, 0);
        return;
    }
    switch (s->mach) {
    case ELM_LOOP:
        params(s, x);
        if (!s->run) {                                  /* stopped: the loop from its start, for as long as a key is held */
            ev(s, EC_EV_LOOP_KEY, 0, 1, EC_TF_AUDITION, vel, 0);
            hold(s, n->pitch, 4, 0);
            break;
        }
        ev(s, EC_EV_TRIG, 0, 0, 0, vel, 0);
        hold(s, n->pitch, 0, 0);
        break;
    case ELM_TRIG:
        if (!held_n(s, 0)) {
            s->key = up;
            params(s, x);
            ev(s, EC_EV_TRIG, 0, 0, EC_TF_JUMP, vel, 0);
            hold(s, n->pitch, 0, 0);
        } else {
            int slot, used = 0;
            params(s, x);
            for (i = 0; i < NHELD; i++)
                if (s->held[i].on && s->held[i].kind == 1)
                    used |= 1 << s->held[i].n;
            for (slot = CH1; slot < CH1 + 8 && (used >> slot & 1); slot++)
                ;
            if (slot >= CH1 + 8)
                break;
            ev(s, EC_EV_CHORD_ON, slot, 0, 0, vel, (float)(up - s->in));      /* (how far from the track's note: the engine adds the track's pitch, PITCH in it) */
            hold(s, n->pitch, 1, slot);
        }
        break;
    default: {
        ec_event_t e;
        params(s, x);
        hold(s, n->pitch, 2, slice_ev(s, x, n->pitch, vel, &e));
        ec_dsp_event(s->d, &e);
        break;
    }
    }
    ev(s, EC_EV_MOD_TRIG, 0, 0, EC_TF_LFO | EC_TF_MENV, vel, 0);
}

static void el_off(void *state, const fd_inctx *x, int pitch)
{
    el_state *s = state;
    int i;
    (void)x;
    if (s->ready != 1)
        return;
    for (i = 0; i < NHELD; i++)
        if (s->held[i].on && s->held[i].pitch == pitch)
            let_go(s, i);
    for (i = 0; i < NHELD && pitch == s->npitch; i++)   /* let go with others held: one of them has it (else it stays as it is, for what still sounds) */
        if (s->held[i].on) {
            s->npitch = s->held[i].pitch, s->nch = md_each_of(s->t, s->npitch);
            break;
        }
}
static void el_all_off(void *state)
{
    el_state *s = state;
    int i;
    if (s->ready != 1)
        return;
    for (i = 0; i < NHELD; i++)
        if (s->held[i].on)
            let_go(s, i);
    ev(s, EC_EV_NOTE_OFF, 0, 0, 0, 0, 0);
    ev(s, EC_EV_RELEASE_ALL, 0, 0, 0, 0, 0);
}

/* a step with locks and no note: the track's values from here to the next note */
static void el_lockw(void *state, const uint32_t *bits, const float *lockv)
{
    el_state *s = state;
    int i;
    int held = 0;
    for (i = 0; i < NHELD && md_lkp == MD_BACK; i++)
        held |= s->held[i].on;
    if (s->ready != 1 || !(held || md_lk1(s->npitch, s->nch)))     /* (one set of values: the newest note's; that let go, one's still held) */
        return;
    for (i = 0; i < EL_NP; i++)
        if ((bits[i >> 5] >> (i & 31)) & 1u)
            s->lv[i] = md_free(lockv[i]) ? s->lv[i] : lockv[i], s->lk[i >> 5] = md_free(lockv[i]) ? s->lk[i >> 5] & ~(1u << (i & 31)) : s->lk[i >> 5] | 1u << (i & 31);
}

static int el_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    el_state *s = state;
    ec_track_status_t st;
    int i = 0, k;
    if (!ready(s, x))
        return 0;
    s->want = (int8_t)want_of(s, x);
    sound(s, 0);                                        /* another sound, or none: before anything is read */
    if (x->bpm != s->bpm)
        ec_dsp_set_tempo(s->d, x->bpm), s->bpm = x->bpm;
    params(s, x);
    transport(s);
    ec_dsp_bend(s->d, 0, md_b1(s->nch));                /* (794) */
    while (i < n) {
        const int m = n - i < EL_CHUNK ? n - i : EL_CHUNK;
        ec_dsp_process(s->d, s->buf, m);
        for (k = 0; k < m; k++)
            l[i + k] += s->buf[2 * k] * EL_GAIN, r[i + k] += s->buf[2 * k + 1] * EL_GAIN;
        i += m;
    }
    ec_dsp_track_status(s->d, 0, &st);
    return st.idle ? 0 : st.voices + st.chord_voices + (st.reader_on ? 1 : 0);
}

float el_cut_at(const float *cut, int n, int k)
{
    if (k <= 0 || n < 1)
        return 0;
    if (k >= n)
        return 1;
    return k - 1 < FD_NCUT && cut[k - 1] > 0 && cut[k - 1] < 1 ? cut[k - 1] : (float)k / (float)n;
}

int el_mods(int t, float *m)
{
    const el_state *s = EST[t & (FD_NT - 1)];
    ec_track_status_t st;
    int i, any = 0;
    if (!s || s->ready != 1)
        return 0;
    ec_dsp_track_status(s->d, 0, &st);
    for (i = 0; i < EC_MOD_NDEST; i++)
        m[i] = st.mod[i] < -1 ? -1 : st.mod[i] > 1 ? 1 : st.mod[i], any |= m[i] > 0.0005f || m[i] < -0.0005f;
    return any;
}

int el_view(int t, float *out)
{
    const el_state *s = EST[t & (FD_NT - 1)];
    ec_track_status_t st;
    ec_grain_view_t g[EC_GRAIN_VIEW_MAX];
    int i, ng;
    memset(out, 0, sizeof(float) * EL_VIEW);
    for (i = 0; i < 8; i++)
        out[5 + i] = -1;
    if (!s || s->ready != 1)
        return 0;
    ec_dsp_track_status(s->d, 0, &st);
    out[0] = (float)(!st.idle && (st.reader_on || st.voices || st.chord_voices));
    out[1] = st.pos_sample, out[2] = st.region_start, out[3] = st.region_end, out[4] = (float)st.voices;
    for (i = 0; i < 8 && i < st.voices; i++)
        out[5 + i] = st.voice_pos[i];
    ng = ec_dsp_grains(s->d, 0, g);
    out[13] = (float)ng;
    for (i = 0; i < ng && i < 16; i++)
        out[14 + 3 * i] = g[i].pos, out[15 + 3 * i] = g[i].len, out[16 + 3 * i] = g[i].level;
    return 1;
}

/* for a picture (docs/DEVICES-PLAN.md 7.2): a value as the newest voice has it, a step's lock over where the track's
 * modulators have it this block (x->v); and that voice's envelopes */
static int el_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const el_state *s = state;
    if (what != 0)
        return -1;
    {
        const int id = (int)*out;
        if (id < 0 || id >= EL_NP)
            return 0;
        *out = (s->lk[id >> 5] >> (id & 31)) & 1u ? s->lv[id] : x->v[id];
        return 1;
    }
}
const fd_inclass E_ELASTI = { DT_ELASTI, sizeof(el_state), el_on, el_off, el_all_off, el_render, 0, el_peek, el_lockw };
