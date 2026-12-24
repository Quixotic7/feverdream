/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The device interface, draft 1: effects, instruments and MIDI effects, the engine's own and those made outside it
 * (docs/M0-AUDIT.md 22, 806; devices/README.md).
 *
 * This is what a kind of effect is to the engine, and all it is: a block of state of a known size, and a few calls
 * that are handed that state. An effect so written knows nothing of tracks, projects, files or threads, and the
 * engine knows nothing of what is inside it. Every built-in effect is written to this (core/fx.c), which is the
 * test of it: the day an effect made elsewhere is loaded, it is given the same calls and nothing more.
 *
 * It is a draft, and stays one until the first device written outside the engine runs on it; after that it is kept
 * stable and FD_DEVICE_API says when it changes. Draft 1 (FD_DEVICE_API 1) over draft 0: an instrument from outside
 * may have up to FD_NINSTV values and may be a kit pad's sound (FD_DEV_PAD); a device says its own version
 * (fd_devdesc.version), which a project keeps beside its uid; a device may be written in C++ (devices/build.sh). Added to
 * draft 1 at its ends, so that what was built before still loads: MIDI effects (FD_DEV_MIDI, fd_miclass).
 *
 * The rules a kind of effect keeps:
 *   - Its state is plain memory. All zeros is a fresh one: the engine makes one by clearing it, and never calls a
 *     constructor. It holds no pointer to anything that must be freed.
 *   - process is called by the thread that makes the sound. It takes no lock, takes no memory, reads no file, and
 *     returns after an amount of work that depends only on n.
 *   - It is told nothing of where it sits. Its values come in as a row of numbers, by the ids its table gives them
 *     (core.h, fd_param): 0..1 for a continuous one, the choice's number for the rest. */
#ifndef FD_DEVICE_H
#define FD_DEVICE_H

#include <stdint.h>

#define FD_DEVICE_API 1
#define FD_NVAL 16              /* the most values one device has */

typedef struct {
    float rate;                 /* frames a second */
    float bpm;                  /* the tempo now */
    double beats;               /* the clock at this stretch's first frame, in quarter notes since play began */
    int wet_only;               /* it sits on a return: give back only what it makes of the sound, not the sound it was given */
    const int16_t *blob;        /* the engine's own effects only: the numbers it keeps beside its values (EQ 8's bands); 0 none */
    /* Added to draft 1 at its end (docs/mockups/fx/NOTES.md, RINGS' KEYS): a device made before it never reads it. 0
     * means none, so a context made with only the five above has none */
    int keynote;                /* the track's newest note plus one (61: middle C), on a track that plays notes on its own instrument; 0: none yet, a kit, a return */
    /* Added after RINGS' KEYS, for an effect that listens to another sound (DUCK's and COMP's KEY, SPECTRUM's PRE).
     * All 0 in a context made without them: the effect then listens to its own sound, as before */
    int self;                   /* where it sits, as a key is chosen: 1..8 a track, 9 and 10 the returns; 0 not said */
    /* the sound of key `which` (1..8 a track after its chain, before its fader; 9, 10 a return after its effect),
     * side ch (0 left, 1 right), n frames as this stretch's; 0: none (0, the place itself, or out of range). A track
     * played later in this stretch, or a return, gives the stretch before's: a key may be one stretch late */
    const float *(*key)(int which, int ch);
    const float *pre[2];        /* the place's sound before its chain, left and right; 0 none */
} fd_fxctx;

typedef struct fd_fxclass {
    uint16_t type;              /* its kind (core.h, DT_*) */
    uint32_t state_size;        /* bytes of state one of it needs */
    /* n frames, left and right, changed where they lie. v: its values, FD_NVAL of them */
    void (*process)(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n);
    /* 0, or: what it would show of itself, 0..1 (how much a compressor lets through, how far a gate is open) */
    float (*meter)(const void *state);
} fd_fxclass;

/* ------------------------------------------------------------------ instruments (docs/M0-AUDIT.md 23)
 * A kind of instrument is, like a kind of effect, a size of state and calls that are handed it. It is given notes
 * and makes sound. The same rules hold: all zeros is a fresh one; the calls are made by the thread that makes the
 * sound and take no lock, no memory and no file. */
#define FD_NINSTV 128           /* the most values an instrument has (the first 32 can be told by a bit of lockmask; all of them by lockw) */
#define FD_NEACH 80             /* the places of nbend and npress: 0 to 63 the MIDI effects', 64 to 79 the sequencer's (docs/M0-AUDIT.md 809), which only an instrument that says FD_DEV_SHAPE is sent.
                                   Read the place a note came on, and never size a device's own memory by this number */

typedef struct {
    float rate;                 /* frames a second: the engine's own rate, the same on the Move, the desk host and in a page */
    float bpm;
    double beats;               /* the clock, as for an effect */
    const float *v;             /* its values, by id: FD_NINSTV of them */
    const float *ain[2];        /* the track's audio input this block, left and right (an instrument that takes it in, as QUARTET's INST IN: 9.17 #16); 0: none */
    int playing;                /* the song runs: beats is its clock (QUARTET's ARP / SEQ locks to it, 9.17 #13); 0: stopped, beats 0 */
    float press;                /* how hard the track's pads are pressed now, 0..1, the hardest of them; pressure that comes in by MIDI too (docs/M0-AUDIT.md 594). Put at
                                   the end, so a device built before it loads as it did; beta 22 and before do not give it (FD_DEV_PRESS) */
    /* The bend, and each note's own bend and pressure (docs/M0-AUDIT.md 807): only for an instrument that says FD_DEV_EACH; without it nothing here is to be read.
     * bend: the track's, in semitones, 0 at rest. nbend, npress: a row a channel, FD_NEACH of them; a voice reads the place its note came on (fd_noteon.chan), again
     * each call: it sounds at its pitch + bend + nbend[chan], and is pressed as hard as the harder of press and npress[chan]. Place 0 is always 0 */
    float bend;
    const float *nbend, *npress;
} fd_inctx;

/* A note beginning. A step's locks on this instrument come with it: a bit a value in lockmask, and what each is locked
 * at in lockv. The note keeps them for as long as it sounds; the values themselves are not changed. An instrument
 * with more than 32 values reads lockw, which the engine always gives: bit i of lockw[i / 32] for value i.
 * On a kit's pad (FD_DEV_PAD) a note is the pad struck: pitch is 60 moved by the pad's own PITCH, vel how hard. */
typedef struct {
    int pitch;                  /* 60 is middle C */
    int vel;                    /* 1..127 */
    int slide;                  /* it bends from the note sounding, with no new attack, where the instrument can */
    uint32_t lockmask;
    const float *lockv;         /* FD_NINSTV of them, by id; only those with their bit set mean anything */
    const uint32_t *lockw;      /* the same told for every value: bit i of lockw[i / 32], FD_NINSTV bits. lockmask is its first word. (The engine's own instruments may be handed 0) */
    int chan;                   /* its place in fd_inctx's nbend and npress, 0..FD_NEACH - 1; 0: it has no bend or pressure of its own. Only for an instrument that says FD_DEV_EACH; 0..63
                                   without FD_DEV_SHAPE */
} fd_noteon;

typedef struct fd_inclass {
    uint16_t type;
    uint32_t state_size;
    void (*note_on)(void *state, const fd_inctx *x, const fd_noteon *n);
    void (*note_off)(void *state, const fd_inctx *x, int pitch);
    void (*all_off)(void *state);                       /* every note let go; what sounds may ring out */
    /* n frames added to l and r; returns how many voices are sounding, 0 once nothing is heard: a note that glides on to the next chord is then struck there (docs/M0-AUDIT.md 809) */
    int (*render)(void *state, const fd_inctx *x, float *l, float *r, int n);
    /* 0, or: a step with locks and no note; the notes sounding take the values */
    void (*lock)(void *state, uint32_t lockmask, const float *lockv);
    /* 0, or: something of its newest voice, for a picture. what: 0 a value as that voice has it (id in *out going in;
     * a filter's cutoff as the voice hears it, its envelope and key and modulators in it, in the cutoff's own measure),
     * 1 its filter envelope, 2 its level envelope: the stage is returned (-1: nothing sounds) and the level put in *out;
     * 3 and 4 (docs/DEVICES-PLAN.md 9.5): the id of its first and second filter's cutoff, or -1 for none;
     * 5 and 6 (9.6): its first and second LFO's phase now, 0..1 of a turn, in *out (the newest voice's, where each
     * voice has its own): 1 if given, else 0 or less */
    int (*peek)(const void *state, const fd_inctx *x, int what, float *out);
    /* 0, or `lock` for an instrument with more than 32 values: bits as fd_noteon's lockw. Where it is given, lock is not called */
    void (*lockw)(void *state, const uint32_t *bits, const float *lockv);
} fd_inclass;

/* ------------------------------------------------------------------ MIDI effects (docs/M0-AUDIT.md 806)
 * A kind of MIDI effect stands between a track's notes and its instrument: it is given them, and what it gives back goes
 * on, to the next MIDI effect, the instrument and out as MIDI. It makes no sound. The same rules hold: all zeros is a
 * fresh one; the calls are made by the thread that makes the sound and take no lock, no memory and no file. */
typedef struct {
    uint8_t st, d1, d2;         /* a MIDI message as MIDI writes it, its channel always 0 (but with FD_TAKE_EACH, below): 0x90 a note begins (d2 1..127), 0x80 it ends, 0xE0 the bend (d1 the
                                   low seven bits, d2 the high: 8192 at rest), 0xD0 pressure (d1), 0xB0 a controller (d1 its number, 0..119, d2 its value);
                                   0xFA play, 0xF8 a clock pulse, 24 a quarter note while it plays, 0xFC stop */
    uint8_t slide;              /* a note: it slides from the one sounding, with no new attack, where the instrument can */
    int32_t tag;                /* where a note came from, in the engine's own numbers: a step, a hand, another track. A note made from another is given that
                                   one's tag: what the step locks on the instrument then comes with it, and another track's note goes no further than it would have.
                                   0: from none, the device made it up itself */
} fd_midiev;

typedef struct {
    float rate;                 /* frames a second */
    float bpm;
    double beats;               /* the clock at this call's start, in quarter notes: since play began; stopped, it runs on by itself */
    const float *v;             /* its values, by id: FD_NVAL of them */
    int n;                      /* how many frames of time this call stands for: a stretch is short (32 today), read it */
    int playing;                /* the song runs */
} fd_mictx;

enum {                          /* fd_miclass.takes: what it is given besides notes */
    FD_TAKE_BEND = 1, FD_TAKE_PRESS = 2,        /* the track's pitch bend; how hard its pads are pressed, the hardest of them */
    FD_TAKE_CC = 4,             /* controllers that come in by MIDI, the mod wheel (1) and expression (11) among them */
    FD_TAKE_CLOCK = 8,          /* 0xF8, 0xFA, 0xFC. Only told: they never go on */
    FD_TAKE_EACH = 16           /* each note's own bend and pressure, as MPE has them (docs/M0-AUDIT.md 807): the low four bits of st are a channel, both ways. 1 to 15 is a
                                   note's own, 0 the track's. Every note is given on a channel of its own (with more than 15 at once, the one longest unused is shared), and
                                   0xD0 on it is how hard that note's pad or key is pressed, 0xE0 its bend, where a device before this one bent it. A note put out on
                                   channel 1 to 15 follows the bend and the pressure put out on that channel; they stay as they are until changed, so they are put out before
                                   the note. A note's bend is 48 semitones either way, 8192 at rest, on top of the track's. An end ends its pitch, whatever its channel */
};

typedef struct fd_miclass {
    uint32_t state_size;
    uint32_t takes;             /* FD_TAKE_*. What it does not ask for goes past it unchanged; what it asks for goes on only if it gives it back */
    /* a stretch of time, whether or not anything came: `in`, the nin messages that came in it, oldest first. What it puts out it writes to `out`, in order,
     * cap at the most, and returns how many. Every note it begins is its own to end, once for each time it began it */
    int (*run)(void *state, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap);
    /* its notes have been ended for it (stopped, switched off, the song changed): what it holds or waits to play is let go. 0: its state is cleared,
     * which a state of more than 64 kilobytes may not ask for */
    void (*reset)(void *state);
} fd_miclass;

/* ------------------------------------------------------------------ a device describes itself (docs/M0-AUDIT.md 25)
 * A device made outside the engine is a library that gives one thing: fd_device(i), its devices by number, 0 past the
 * last. Each is described here: what a project calls it, its name, its values and how each is shown, and its calls.
 * The engine reads the description once, when the library is loaded, and from then on the device is in every list
 * a built-in one is in. Everything a description points at must stay where it is for as long as the library is loaded. */
enum { FD_V_CONT, FD_V_INT, FD_V_CHOICE, FD_V_TOGGLE };         /* a value's kind: a continuous one is kept 0..1; the rest are whole numbers min..max */
enum { FD_C_LIN, FD_C_EXP, FD_C_BI, FD_C_GAIN };                /* how 0..1 is laid over min..max: evenly, by ratio, about the middle, as a fader */
enum { FD_U_NONE, FD_U_HZ, FD_U_MS, FD_U_DB, FD_U_PCT, FD_U_SEMI };    /* what is written after it */

typedef struct {
    uint8_t id;                 /* its place in the row of values: 0..FD_NVAL-1 for an effect or a MIDI effect, 0..FD_NINSTV-1 for an instrument. It is what a project file keeps: never renumber */
    const char *name;           /* "Wobble Rate": what is said */
    const char *label;          /* "RATE": at most ten capitals */
    uint8_t kind;               /* FD_V_* */
    float min, max;             /* what it means, shown and said; for a choice, 0 and the last choice's number */
    float def;                  /* what a new one starts at: 0..1 for a continuous one, else the number itself */
    uint8_t curve, unit;        /* FD_C_*, FD_U_* */
    const char *const *choices; /* a choice's words, max + 1 of them */
} fd_valdesc;

enum {                          /* fd_devdesc.flags */
    FD_DEV_PAD = 1,             /* an instrument that may also be a kit pad's sound, one of it a pad */
    FD_DEV_PRESS = 2,           /* an instrument that reads fd_inctx's press: a Feverdream too old to give it does not load the device, where without this flag it would
                                   load it and hand it a number that means nothing. Not needed to be given it */
    FD_DEV_MIDI = 4,            /* a MIDI effect: `mi`, at the end of its description, is there; fx and in are 0. A Feverdream before these does not load it */
    FD_DEV_EACH = 8,            /* it has to do with each note's own bend and pressure: a MIDI effect that takes FD_TAKE_EACH, or an instrument that reads fd_noteon's chan and
                                   fd_inctx's bend, nbend and npress (which it must say to be given them; it then bends as the engine's own do). Beta 29 and before do not load it */
    FD_DEV_SHAPE = 16           /* with FD_DEV_EACH, an instrument that takes a note on any of the FD_NEACH places, 64 to 79 too: those are the notes with a shape (docs/M0-AUDIT.md 809). One
                                   that does not say so was made for 64: a note with a shape reaches it with chan 0, its bend not heard, how hard it is pressed told in press,
                                   and one that would glide to the next chord ends, and the next is struck. Beta 30 and before do not load one that says it */
};

typedef struct fd_devdesc {
    uint32_t api;               /* FD_DEVICE_API: a library made for another draft is not loaded */
    const char *uid;            /* "author.wobble": what a project file calls it. Small letters, digits, dot, dash; at most 31 */
    const char *name;           /* "WOBBLE": at most twelve capitals */
    const char *say;            /* "Wobble filter" */
    uint8_t cost;               /* its author's word for it: 1 light, 2 medium, 3 heavy */
    uint8_t nval;               /* how many values: at most FD_NVAL for an effect or a MIDI effect, FD_NINSTV for an instrument */
    const fd_valdesc *val;
    const fd_fxclass *fx;       /* an effect's calls; or .. */
    const fd_inclass *in;       /* .. an instrument's */
    uint32_t version;           /* its own version, 1 and up (0 is taken as 1): a project keeps it beside the uid ("ver"), so a later
                                   build of the device knows which of its versions wrote the values it is reading */
    uint32_t flags;             /* FD_DEV_*: 0 none */
    const fd_miclass *mi;       /* a MIDI effect's calls. Read only where flags holds FD_DEV_MIDI: a device built before it has nothing here */
} fd_devdesc;

/* A library written in C++ gives it as extern "C" (devices/build.sh builds it with no exceptions and no RTTI; its calls
 * use nothing of the C++ library on the thread that makes the sound) */
#ifdef __cplusplus
extern "C" {
#endif
const fd_devdesc *fd_device(int i);
#ifdef __cplusplus
}
#endif

#endif
