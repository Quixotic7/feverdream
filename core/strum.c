/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* STRUM, six strings plucked, struck and strummed (docs/DEVICES-PLAN.md 5.4). An instrument written to the device
 * interface (device.h).
 *
 * A string is a loop of delay: the wave goes round it once a period, and each time round a loss filter takes some of
 * its top (DAMPING), its level falls by what DECAY says, and an all-pass delays its low partials more than its high
 * ones, so that a stiff string's upper partials are a little sharp (STIFFNESS). The line's length is its pitch, less
 * what the filters themselves delay, read between two samples so it is in tune. A pick puts a triangle into the
 * loop, the string's shape where it was pulled aside at PICK POSITION, rounded off by how soft the pick is (PICK
 * HARDNESS), and the scratch of the pick on top: ADDED to what the string is doing, so a ringing string plucked again
 * goes on from where it was, which is what makes a strum sound like one.
 *
 * The six feed each other through the bridge (SYMPATHY: a string rings when another sounds its notes), each only as
 * much as its own losses let it, so it never runs away. They feed a body of eight resonances (WOOD, STEEL, BOX, as
 * large as SIZE says), then an amp if AMP is on: drive into a speaker's curve.
 *
 * Notes come three ways (DEVICES-PLAN.md 5.4): notes in, each given to the string that can play it nearest the hand
 * (HAND), a chord arriving together strummed across STRUM TIME; the strum row's notes (below ST_PAD_TOP), which pluck
 * the strings as the chord (CHORD) frets them; and the page's, which are the strum row's. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "strum.h"

#define SL 2048                 /* a string's line: down to 21.5 Hz */
#define NB 8                    /* the body's resonances */
#define CH 256                  /* frames worked at once */
#define NQ 16                   /* notes waiting for the next block */
#define PI 3.14159265358979f

const char *const ST_TUNING_NAME[STT_N] = { "STANDARD", "DROP D", "OPEN G", "OPEN D", "DADGAD", "BARITONE", "BASS", "OWN" };
const char *const ST_CHORD_NAME[ST_NCHORD] = {
    "OPEN", "C", "C MIN", "C DIM", "C7", "C MAJ7", "C MIN7", "C M7B5", "C SUS4", "C SUS2", "C ADD9", "C#", "C# MIN",
    "C# DIM", "C#7", "C# MAJ7", "C# MIN7", "C# M7B5", "C# SUS4", "C# SUS2", "C# ADD9", "D", "D MIN", "D DIM", "D7",
    "D MAJ7", "D MIN7", "D M7B5", "D SUS4", "D SUS2", "D ADD9", "D#", "D# MIN", "D# DIM", "D#7", "D# MAJ7",
    "D# MIN7", "D# M7B5", "D# SUS4", "D# SUS2", "D# ADD9", "E", "E MIN", "E DIM", "E7", "E MAJ7", "E MIN7", "E M7B5",
    "E SUS4", "E SUS2", "E ADD9", "F", "F MIN", "F DIM", "F7", "F MAJ7", "F MIN7", "F M7B5", "F SUS4", "F SUS2",
    "F ADD9", "F#", "F# MIN", "F# DIM", "F#7", "F# MAJ7", "F# MIN7", "F# M7B5", "F# SUS4", "F# SUS2", "F# ADD9", "G",
    "G MIN", "G DIM", "G7", "G MAJ7", "G MIN7", "G M7B5", "G SUS4", "G SUS2", "G ADD9", "G#", "G# MIN", "G# DIM",
    "G#7", "G# MAJ7", "G# MIN7", "G# M7B5", "G# SUS4", "G# SUS2", "G# ADD9", "A", "A MIN", "A DIM", "A7", "A MAJ7",
    "A MIN7", "A M7B5", "A SUS4", "A SUS2", "A ADD9", "A#", "A# MIN", "A# DIM", "A#7", "A# MAJ7", "A# MIN7",
    "A# M7B5", "A# SUS4", "A# SUS2", "A# ADD9", "B", "B MIN", "B DIM", "B7", "B MAJ7", "B MIN7", "B M7B5", "B SUS4",
    "B SUS2", "B ADD9"
};
const char *const ST_OWN_NAME[61] = {
    "C0", "C#0", "D0", "D#0", "E0", "F0", "F#0", "G0", "G#0", "A0", "A#0", "B0", "C1", "C#1", "D1", "D#1", "E1",
    "F1", "F#1", "G1", "G#1", "A1", "A#1", "B1", "C2", "C#2", "D2", "D#2", "E2", "F2", "F#2", "G2", "G#2", "A2",
    "A#2", "B2", "C3", "C#3", "D3", "D#3", "E3", "F3", "F#3", "G3", "G#3", "A3", "A#3", "B3", "C4", "C#4", "D4",
    "D#4", "E4", "F4", "F#4", "G4", "G#4", "A4", "A#4", "B4", "C5"
};
const char *const ST_COL_SAY[STC_N] = { "major", "minor", "diminished", "seventh", "major seventh", "minor seventh",
                                        "minor seventh flat five", "suspended fourth", "suspended second", "added ninth" };
const int8_t ST_COL_IV[STC_N][4] = { { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 3, 6, -1 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 },
                                     { 0, 3, 7, 10 }, { 0, 3, 6, 10 }, { 0, 5, 7, -1 }, { 0, 2, 7, -1 }, { 0, 4, 7, 2 } };
static const int8_t TUNE[STT_OWN][ST_NS] = {
    { 40, 45, 50, 55, 59, 64 },                         /* STANDARD: E A D G B E */
    { 38, 45, 50, 55, 59, 64 },                         /* DROP D */
    { 38, 43, 50, 55, 59, 62 },                         /* OPEN G: D G D G B D */
    { 38, 45, 50, 54, 57, 62 },                         /* OPEN D: D A D F# A D */
    { 38, 45, 50, 55, 57, 62 },                         /* DADGAD */
    { 35, 40, 45, 50, 54, 59 },                         /* BARITONE: B E A D F# B */
    { 28, 33, 38, 43, -1, -1 },                         /* BASS: E A D G, four strings */
};

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, clamp01(v)); }
static int ival(const float *v, int id, int lo, int hi) { return clampi((int)lroundf(v[id]), lo, hi); }

int st_strings(int tuning) { return tuning == STT_BASS ? 4 : ST_NS; }
int st_open(int tuning, const float *v, int s)
{
    tuning = clampi(tuning, 0, STT_N - 1);
    if (s < 0 || s >= ST_NS)
        return -1;
    if (tuning == STT_OWN)
        return ST_OWN_LO + ival(v, ST_OWN0 + s, 0, 60);
    return TUNE[tuning][s];
}
int st_chord(int root, int colour) { return 1 + ((root % 12 + 12) % 12) * STC_N + clampi(colour, 0, STC_N - 1); }
void st_chord_say(int chord, char *out, int cap)
{
    static const char *const R[12] = { "C", "C sharp", "D", "D sharp", "E", "F", "F sharp", "G", "G sharp", "A", "A sharp", "B" };
    chord = clampi(chord, 0, ST_NCHORD - 1);
    if (!chord)
        snprintf(out, (size_t)cap, "open strings");
    else
        snprintf(out, (size_t)cap, "%s %s", R[(chord - 1) / STC_N], ST_COL_SAY[(chord - 1) % STC_N]);
}

/* ------------------------------------------------------------------ a chord's shape, as a guitarist finds it
 * Near the hand: frets HAND to HAND + 4 above the capo (a shape spans four), with the open strings where the hand is at
 * the nut. Each
 * string plays a note of the chord there, or is not played. Of every way, the one kept has the most strings and every
 * note of the chord (a seventh's fifth may go), the root in the bass, no string left out between two that sound, and
 * four fingers at most: more fretted notes than that need a barre, one finger across the lowest fret, with no open
 * string under it. */
typedef struct { int n, open[ST_NS], need, opt, root, lo, hand, ok, whole; float best; int8_t cur[ST_NS], out[ST_NS]; } shape_ctx;
static void score(shape_ctx *c)
{
    int s, played = 0, covered = 0, bass = -1, first = -1, last = -1, gaps = 0, fretted = 0, minf = 99, maxf = -1, fingers;
    float sc;
    for (s = 0; s < c->n; s++)
        if (c->cur[s] >= 0) {
            const int pc = (c->open[s] + c->cur[s]) % 12;
            played++, covered |= 1 << pc;
            if (first < 0) first = s, bass = pc;
            last = s;
            if (c->cur[s] > 0) {
                fretted++;
                if (c->cur[s] < minf) minf = c->cur[s];
                if (c->cur[s] > maxf) maxf = c->cur[s];
            }
        }
    if (played < (c->n > 4 ? 3 : 2) || !(covered >> c->root & 1) || (c->whole && (c->need & ~covered)))
        return;                                         /* (whole: every note the chord needs, or not this shape) */
    for (s = first; s <= last; s++)
        gaps += c->cur[s] < 0;
    fingers = fretted;
    if (fretted > 4) {                                  /* a barre at the lowest fret: one finger, if two strings or more are on it and nothing open lies under it */
        int on = 0, low = -1;
        for (s = 0; s < c->n; s++)
            if (c->cur[s] == minf) {
                on++;
                if (low < 0) low = s;
            }
        if (on < 2)
            return;
        for (s = low; s < c->n; s++)
            if (c->cur[s] == 0)
                return;
        fingers = 1;
        for (s = 0; s < c->n; s++)
            fingers += c->cur[s] > minf;
    }
    if (fingers > 4 || (maxf >= 0 && maxf - minf > 3))
        return;
    sc = 3.0f * (float)played - 4.0f * (float)gaps - 0.4f * (float)fretted;
    {
        int miss = c->need & ~covered, k;
        for (k = 0; k < 12; k++)
            if (miss >> k & 1)
                sc -= (c->opt >> k & 1) ? 1.0f : 10.0f;
    }
    if (bass != c->root)
        sc -= 8.0f;                                     /* (a low string left out, before the root is lost from the bass) */
    for (s = 0; s < c->n; s++)                          /* near the hand, a little */
        if (c->cur[s] > 0)
            sc -= 0.15f * fabsf((float)(c->cur[s] - c->hand));
    if (!c->ok || sc > c->best)
        c->ok = 1, c->best = sc, memcpy(c->out, c->cur, sizeof c->out);
}
static void walk(shape_ctx *c, int s)
{
    int f;
    if (s == c->n) {
        score(c);
        return;
    }
    c->cur[s] = -1;
    walk(c, s + 1);
    for (f = c->lo; f <= c->lo + 4; f++)                /* (five frets: a shape spans four of them, score says) */
        if (((c->need | c->opt) >> ((c->open[s] + f) % 12)) & 1) {
            c->cur[s] = (int8_t)f;
            walk(c, s + 1);
        }
}
int st_find(const float *v, int chord, int8_t *fret)
{
    const int tuning = ival(v, ST_TUNING, 0, STT_N - 1), capo = ival(v, ST_CAPO, 0, 12), n = st_strings(tuning);
    shape_ctx c;
    int s, k;
    chord = clampi(chord, 0, ST_NCHORD - 1);
    for (s = 0; s < ST_NS; s++)
        fret[s] = (int8_t)(s < n ? 0 : -1);
    if (!chord)                                         /* open strings */
        return n;
    memset(&c, 0, sizeof c);
    c.n = n, c.root = (chord - 1) / STC_N;
    for (s = 0; s < n; s++)
        c.open[s] = st_open(tuning, v, s) + capo;
    for (k = 0; k < 4; k++)
        if (ST_COL_IV[(chord - 1) % STC_N][k] >= 0)
            c.need |= 1 << ((c.root + ST_COL_IV[(chord - 1) % STC_N][k]) % 12);
    if (ST_COL_IV[(chord - 1) % STC_N][3] >= 0 && ST_COL_IV[(chord - 1) % STC_N][2] == 7)      /* a four-note chord may leave its fifth out */
        c.opt = 1 << ((c.root + 7) % 12), c.need &= ~c.opt;
    c.hand = ival(v, ST_HAND, 0, 12);
    for (c.whole = 1; c.whole >= 0 && !c.ok; c.whole--) /* a shape with every note the chord needs, near the hand; only where there is */
        for (k = 0; k < 4 && !c.ok; k++) {              /* none, the best that leaves one out (review E6). Nothing there: the next frets up */
            c.lo = c.hand + k;
            walk(&c, 0);
        }
    if (!c.ok)
        return 0;
    memcpy(fret, c.out, (size_t)n);
    for (k = 0, s = 0; s < n; s++)
        k += fret[s] >= 0;
    return k;
}
int st_edited(const int16_t *blob, const float *v, int chord)
{
    const int key = ival(v, ST_TUNING, 0, STT_N - 1) * 16 + ival(v, ST_CAPO, 0, 12);
    int e, n;
    if (!blob)
        return -1;
    n = clampi(blob[0], 0, ST_NEDIT);
    for (e = 0; e < n; e++)
        if (blob[1 + ST_EDITN * e] == chord && blob[2 + ST_EDITN * e] == key)
            return 1 + ST_EDITN * e;
    return -1;
}
int st_shape(const int16_t *blob, const float *v, int chord, int8_t *fret)
{
    const int at = st_edited(blob, v, chord), n = st_strings(ival(v, ST_TUNING, 0, STT_N - 1));
    int s, k = 0;
    if (at < 0)
        return st_find(v, chord, fret);
    for (s = 0; s < ST_NS; s++) {
        fret[s] = (int8_t)(s < n ? clampi(blob[at + 2 + s], -1, ST_FRETS) : -1);
        k += fret[s] >= 0;
    }
    return k;
}

/* ------------------------------------------------------------------ the instrument */
typedef struct {
    float b[SL];
    int w;
    float lp, ax, ay;                                   /* the loss filter's, the all-pass's */
    float env, flash;                                   /* how loud it rings; a pluck just now */
    int note, fret;                                     /* what it is fretted to: its note (-1 none) and fret above the capo (-1 muted) */
    int8_t row, held;                                   /* plucked from the strum row (it follows the chord); held by a note in */
    int8_t lay;                                         /* nothing plucked it: it lies under the hand, fretted as the strum row's chord is, and rings with the others */
    float dl;                                           /* its loop's length the block before (0: none), so a new length is gone to across a block */
    float rel;                                          /* a hand laid on it: 0 ringing free, 1 stopped */
    int pat;                                            /* a pluck waiting: at this frame of the block (-1 none) .. */
    float pforce, ppos, phard;                          /* .. how hard, where, with how hard a pick */
    int pdead;                                          /* .. on a string the chord leaves out: a dead thump */
    uint32_t mask;                                      /* a note's locks, which it keeps while it rings */
    float lv[ST_NP];
    float gl, gr;
    int key;                                            /* the key it was struck by (a chord's, a string's, a note's) */
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    float own[CH];                                      /* what it gave the bridge this block */
} st_str;
typedef struct { int pitch, vel, off, ch; uint32_t mask; float lv[ST_NP]; } st_q;     /* off: let go in the same block it came */
typedef struct {
    st_str s[ST_NS];
    int track;                                          /* t + 1 */
    float bridge[CH];                                   /* the six together, the block before: what each hears of the others */
    float bz[NB][2], bc[NB][3], bg[NB];                 /* the body: states, coefficients (b0, a1, a2), gains */
    int bkey;
    float ah[2], al[2][2], ahz[2];                      /* the amp's speaker: high-pass, two low-passes */
    st_q q[NQ];
    int nq;
    int muteall, alt, lkchord, vchord;
    uint32_t brng;                                      /* FORCE BY PRESS: the noise that feeds a held string as its pressure bows it */
    int npos;                                           /* where the next pluck is picked, 1..100 of PLACE's range (a string clicked on the page), 0: PLACE itself */
    int miss, misskey;                                  /* keys in no string could play, counting on; the last of them */
    uint32_t rowheld;                                   /* the strum row's string pads held, a bit each */                  /* MUTE ALL held; the next ALTERNATE strum goes up; a step's chord (-1 none), held until another or the value changes; the value as last seen */
    int chord;
    uint32_t skey;                                    /* the shape the strum row's strings follow, and what it was found for */
    int8_t shape[ST_NS];
    uint32_t rng;
    int ready;
    uint32_t gm;                                        /* the newest note's locks of what the six strings share (LEVEL, the body, the amp, SYMPATHY) */
    float glv[ST_NP];
    int gkey, gch;                                      /* .. and which note that is */
    float plvl, pbm, pdrive;                            /* LEVEL, BODY MIX and DRIVE the block before: a turn is gone to across a block (-1: none yet) */
} strum_t;
static strum_t *SST[FD_NT];

void st_bind(void *state, int t) { strum_t *z = state; z->track = t + 1; SST[t & (FD_NT - 1)] = z; }
void st_pick_at(int t, int pos) { strum_t *z = SST[t & (FD_NT - 1)]; if (z) z->npos = pos < 0 ? 0 : pos > 100 ? 100 : pos; }
/* the clip came round to its first step (seq.c): a step's chord does not carry over the end, so every pass of a loop
 * begins on CHORD as the first one did */
void st_top(int t)
{
    strum_t *z = SST[t & (FD_NT - 1)];
    if (z && z->track == t + 1)
        z->lkchord = -1;
}
void st_unbind(void *state)                             /* (another instrument now: the picture no longer reads this one) */
{
    strum_t *z = state;
    if (z->track && SST[(z->track - 1) & (FD_NT - 1)] == z)
        SST[(z->track - 1) & (FD_NT - 1)] = 0;
}
void st_forget(void) { memset(SST, 0, sizeof SST); }    /* the engine begun again: every state is freed */
static float rnd(strum_t *z) { z->rng = z->rng * 1664525u + 1013904223u; return (float)(z->rng >> 8) / 16777216.0f; }
#define SHARED ((1u << ST_LEVEL) | (1u << ST_BODYMIX) | (1u << ST_DRIVE) | (1u << ST_SYMP) | (1u << ST_AMP) | (1u << ST_BODY) | (1u << ST_SIZE))
#define SP(i) ((xs->mask >> (i)) & 1u ? xs->lv[i] : b[i])     /* a value as string xs has it: its note's lock, else the track's */

/* the strum row's chord as it is now: a step's lock on it, else the value */
static int chord_now(const strum_t *z, const float *b) { return z->lkchord >= 0 ? z->lkchord : ival(b, ST_CHORD, 0, ST_NCHORD - 1); }
static const int16_t *blob_of(const strum_t *z) { return z->track ? P.t[(z->track - 1) & (FD_NT - 1)].sblob : 0; }
/* the shape the strum row follows, found again when the chord, the tuning, the capo, the hand or an edit changes */
static void follow(strum_t *z, const float *b)
{
    const int chord = chord_now(z, b), tuning = ival(b, ST_TUNING, 0, STT_N - 1), capo = ival(b, ST_CAPO, 0, 12);
    const int16_t *bl = blob_of(z);
    uint32_t key = (uint32_t)(chord | tuning << 8 | capo << 12 | ival(b, ST_HAND, 0, 12) << 16);
    int s;
    if (tuning == STT_OWN)
        for (s = 0; s < ST_NS; s++)
            key ^= (uint32_t)ival(b, ST_OWN0 + s, 0, 60) << (s * 4 + 3);
    if (bl) {
        const int at = st_edited(bl, b, chord);
        if (at >= 0)
            for (s = 0; s < ST_NS; s++)
                key ^= (uint32_t)(bl[at + 2 + s] + 2) << (s * 3 + 5);
        key ^= (uint32_t)(at + 1) << 24;
    }
    if (key == z->skey && z->skey)
        return;
    z->skey = key, z->chord = chord;
    st_shape(bl, b, chord, z->shape);
    for (s = 0; s < ST_NS; s++) {                       /* the strings the strum row plucked go to the new frets as they ring; one left out is stopped */
        st_str *x = &z->s[s];
        if (!x->row)
            continue;
        if (z->shape[s] < 0 || st_open(tuning, b, s) < 0)
            x->fret = -1;
        else
            x->fret = z->shape[s], x->note = st_open(tuning, b, s) + capo + z->shape[s];
    }
}
/* a pluck waiting on string s, at frame `at` of the next block */
static void queue(strum_t *z, int s, int at, float force, const float *b, const st_q *q, int row, int note, int fret, int dead)
{
    st_str *x = &z->s[s];
    x->pat = at, x->pforce = force, x->pdead = dead;    /* (one already waiting is passed over: the newer pluck is the one heard) */
    x->row = (int8_t)row, x->held = (int8_t)!row, x->lay = 0;
    x->note = note, x->fret = fret, x->mask = q ? q->mask : 0, x->ch = q ? q->ch : 0;
    if (q)
        memcpy(x->lv, q->lv, sizeof x->lv);
    x->key = q ? q->pitch : -1;
    z->gm = x->mask & SHARED, memcpy(z->glv, x->lv, sizeof z->glv), z->gkey = x->key, z->gch = x->ch;
    x->ppos = (x->mask >> ST_PPOS & 1) ? x->lv[ST_PPOS] : b[ST_PPOS];
    if (z->npos > 0)                                    /* a string clicked: plucked where it was clicked (docs/DEVICES-PLAN.md 5.4, mock-up 15) */
        x->ppos = (float)(z->npos - 1) / 99.0f, z->npos = 0;
    x->phard = (x->mask >> ST_PHARD & 1) ? x->lv[ST_PHARD] : b[ST_PHARD];
}
static float own_of(const st_q *q, const float *b, int id) { return q && (q->mask >> id & 1) ? q->lv[id] : b[id]; }      /* a value as a note that is struck has it: its own lock, else the track's */
static float force_of(const float *b, const st_q *q) { const float k = clamp01(own_of(q, b, ST_VEL)); return (1 - k) + k * (float)clampi(q->vel, 1, 127) / 127.0f; }
/* all six across STRUM TIME, low string first going down, high first going up; HUMAN makes it uneven */
static void strum(strum_t *z, const float *b, const st_q *q, float force, const int *note, const int *fret, const int *on)
{
    const int dir = clampi((int)lroundf(own_of(q, b, ST_DIR)), 0, 2), up = dir == STD_UP || (dir == STD_ALT && z->alt);
    const float hum = clamp01(own_of(q, b, ST_HUMAN));
    const float gap = own_of(q, b, ST_STIME) * 0.2f * FD_SR / (float)(ST_NS - 1);
    float at = hum * rnd(z) * 0.012f * FD_SR;
    int k, began = 0;
    if (dir == STD_ALT)
        z->alt ^= 1;
    for (k = 0; k < ST_NS; k++) {                       /* (the gap is between strings the strum reaches: it begins at the first) */
        const int s = up ? ST_NS - 1 - k : k;
        if (on[s] == -1)
            continue;
        if (began++)
            at += gap * (1 + hum * (rnd(z) - 0.5f));
        if (on[s] >= 0)
            queue(z, s, (int)at, force * (1 - hum * 0.35f * rnd(z)) * (up ? 0.85f : 1.0f), b, q, on[s] == 1, note[s], fret[s], 0);
        else if (on[s] == -2)                           /* a string the chord leaves out: the hand's thump on it */
            queue(z, s, (int)at, force * 0.35f, b, q, 1, note[s], -1, 1);
    }
}
/* the notes that came since the last block: the strum row's, then the notes in, given strings */
static void take(strum_t *z, const float *b)
{
    const int tuning = ival(b, ST_TUNING, 0, STT_N - 1), capo = ival(b, ST_CAPO, 0, 12), ns = st_strings(tuning);
    int i, s, nn = 0, note[ST_NS], fret[ST_NS], on[ST_NS], taken = 0;
    st_q *in[NQ];
    for (i = 0; i < z->nq; i++) {
        st_q *q = &z->q[i];
        if (q->pitch >= ST_PAD_TOP) {
            in[nn++] = q;
            continue;
        }
        if (q->mask >> ST_CHORD & 1)                    /* a step's chord: held from here until another, as a hand holds one */
            z->lkchord = clampi((int)lroundf(q->lv[ST_CHORD]), 0, ST_NCHORD - 1);
        follow(z, b);
        if (q->pitch == STP_MUTE) {
            z->muteall = !q->off;                       /* (pressed and let go in one block: a touch, nothing held) */
            continue;
        }
        if (q->pitch > STP_ALL)
            continue;
        for (s = 0; s < ST_NS; s++) {
            const int open = s < ns ? st_open(tuning, b, s) : -1;
            on[s] = open < 0 ? -1 : z->shape[s] < 0 ? -2 : 1;
            note[s] = open < 0 ? -1 : open + capo + (z->shape[s] < 0 ? 0 : z->shape[s]);     /* (one left out: knocked as it lies open) */
            fret[s] = z->shape[s];
        }
        if (q->pitch == STP_ALL)
            strum(z, b, q, force_of(b, q), note, fret, on);
        else if (q->pitch < ns) {
            s = q->pitch;
            if (!q->off)
                z->rowheld |= 1u << s;                  /* its pad held: pressure on it damps this string */
            if (on[s] == 1)
                queue(z, s, 0, force_of(b, q), b, q, 1, note[s], fret[s], 0);
            else if (on[s] == -2)
                queue(z, s, 0, force_of(b, q) * 0.35f, b, q, 1, note[s], -1, 1);
        }
    }
    if (nn) {                                           /* notes in, low to high, each to a string that can play it nearest the hand (or its own, locked) */
        int got[NQ];
        for (i = 0; i < nn; i++)                        /* (in order of pitch) */
            for (s = i + 1; s < nn; s++)
                if (in[s]->pitch < in[i]->pitch) {
                    st_q *t = in[i];
                    in[i] = in[s], in[s] = t;
                }
        for (s = 0; s < ST_NS; s++)
            on[s] = -1, note[s] = -1, fret[s] = -1;
        for (i = 0; i < nn; i++) {
            const st_q *q = in[i];
            const int want = clampi((int)lroundf(own_of(q, b, ST_STRING)), 0, ST_NS), hand = clampi((int)lroundf(own_of(q, b, ST_HAND)), 0, 12);
            int best = -1;
            float bs = 1e9f;
            for (s = 0; s < ns; s++) {
                const int f = q->pitch - st_open(tuning, b, s) - capo;
                float c;
                if (f < 0 || f > 20 || (taken >> s & 1))
                    continue;
                c = f == 0 ? (hand < 3 ? 0.0f : 2.0f) : fabsf((float)(f - hand)) + (f < hand ? 0.5f : 0.0f);
                if (z->s[s].held && z->s[s].env > 0.01f)
                    c += 3;                             /* a string still held by a note: another, if one will do */
                if (want == s + 1)
                    c -= 100;
                if (c < bs)
                    bs = c, best = s;
            }
            got[i] = best;
            if (best < 0)                               /* below the lowest string, past the twentieth fret, or every string taken: said */
                z->miss++, z->misskey = q->pitch;
            if (best >= 0) {
                taken |= 1 << best;
                note[best] = q->pitch, on[best] = 0, fret[best] = q->pitch - st_open(tuning, b, best) - capo;
            }
        }
        if (nn == 1 || !taken) {                        /* one note: at once */
            for (i = 0; i < nn; i++)
                if (got[i] >= 0)
                    queue(z, got[i], 0, force_of(b, in[i]), b, in[i], 0, in[i]->pitch, fret[got[i]], 0);
        } else {                                        /* a chord: strummed, its strings only, each as hard as its note */
            float f = 0;
            for (i = 0; i < nn; i++)
                f += force_of(b, in[i]);
            strum(z, b, in[0], f / (float)nn, note, fret, on);
            for (i = 0; i < nn; i++)
                if (got[i] >= 0)
                    z->s[got[i]].pforce *= force_of(b, in[i]) / (f / (float)nn);
            for (s = 0; s < ST_NS; s++)
                if (on[s] == 0)
                    for (i = 0; i < nn; i++)
                        if (got[i] == s)
                            z->s[s].mask = in[i]->mask, z->s[s].ch = in[i]->ch, z->s[s].key = in[i]->pitch, memcpy(z->s[s].lv, in[i]->lv, sizeof z->s[s].lv);
        }
        for (i = 0; i < nn; i++)                        /* a note let go in the block it came: it sounds, then its string is let go */
            if (got[i] >= 0 && in[i]->off)
                z->s[got[i]].held = 0;
    }
    z->nq = 0;
}

static void st_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    strum_t *z = state;
    st_q *q;
    int i;
    (void)x;
    if (z->nq >= NQ)
        return;
    q = &z->q[z->nq++];
    q->pitch = n->pitch, q->vel = n->vel, q->off = 0, q->mask = 0, q->ch = n->chan;
    if (n->lockw)
        q->mask = n->lockw[0];
    else
        q->mask = n->lockmask;
    q->mask &= (1u << ST_NP) - 1;
    for (i = 0; i < ST_NP; i++)
        if (q->mask >> i & 1)
            q->lv[i] = n->lockv[i];
}
static void st_off(void *state, const fd_inctx *x, int pitch)
{
    strum_t *z = state;
    int s;
    (void)x;
    for (s = z->nq - 1; s >= 0; s--)                    /* still waiting for the next block: it is played, then let go, in that order */
        if (z->q[s].pitch == pitch && !z->q[s].off) {
            z->q[s].off = 1;
            return;
        }
    if (pitch == STP_MUTE) {
        z->muteall = 0;
        return;
    }
    if (pitch < ST_PAD_TOP) {                           /* (a string of the strum row rings on when its pad is let go, as a plucked string does) */
        if (pitch < ST_NS)
            z->rowheld &= ~(1u << pitch);
        return;
    }
    for (s = 0; s < ST_NS; s++)
        if (z->s[s].held && z->s[s].note == pitch)
            z->s[s].held = 0;
}
static void st_all_off(void *state)
{
    strum_t *z = state;
    int s;
    for (s = 0; s < ST_NS; s++)
        z->s[s].held = 0, z->s[s].row = 0, z->s[s].rel = 1, z->s[s].pat = -1;     /* (and the rest of a strum is not played) */
    z->muteall = 0, z->nq = 0, z->lkchord = -1, z->rowheld = 0;
}
static void st_lock(void *state, uint32_t mask, const float *lv)
{
    strum_t *z = state;
    int s, i;
    mask &= (1u << ST_NP) - 1;
    if (mask >> ST_CHORD & 1)
        z->lkchord = md_free(lv[ST_CHORD]) ? -1 : clampi((int)lroundf(lv[ST_CHORD]), 0, ST_NCHORD - 1);
    if (md_lkp < 0 || (md_lkp == z->gkey && md_lkc == z->gch))
        for (i = 0; i < ST_NP; i++)
            if (mask & SHARED & (1u << i)) {
                if (md_free(lv[i])) z->gm &= ~(1u << i);
                else z->gm |= 1u << i, z->glv[i] = lv[i];
            }
    for (s = 0; s < ST_NS; s++)
        if ((z->s[s].env > 0.0005f || z->s[s].pat >= 0) && md_lk1(z->s[s].key, z->s[s].ch))       /* (one still waiting for its pluck too) */
            for (i = 0; i < ST_NP; i++)
                if (mask >> i & 1) {
                    if (md_free(lv[i])) z->s[s].mask &= ~(1u << i);
                    else z->s[s].mask |= 1u << i, z->s[s].lv[i] = lv[i];
                }
}

/* the pick: the string pulled aside at its position (a triangle), rounded by a soft pick, the scratch of a hard one,
 * added to what the string is doing. A dead one (the chord leaves it out) is a short knock that the hand stops */
static float TMP[SL];
static void pluck(strum_t *z, st_str *x, float d)
{
    const int n0 = (int)d < SL - 4 ? (int)d : SL - 4, n = n0 < 4 ? 4 : n0;     /* (a very short string still takes the pick) */
    const float beta = 0.06f + 0.42f * clamp01(x->ppos), hard = clamp01(x->phard) * (0.55f + 0.45f * x->pforce);
    const float c = 0.06f + 0.9f * hard * hard, amp = x->pforce * (x->pdead ? 0.5f : 0.55f);
    float mean = 0, lp;
    int i;
    for (i = 0; i < n; i++) {
        const float u = ((float)i + 0.5f) / (float)n;
        TMP[i] = u < beta ? u / beta : (1 - u) / (1 - beta);
        mean += TMP[i];
    }
    mean /= (float)n;
    for (lp = 0, i = 0; i < n; i++)                     /* the pick's softness, both ways so the shape stays where it was pulled */
        lp += (TMP[i] - mean - lp) * c, TMP[i] = lp;
    for (lp = 0, i = n - 1; i >= 0; i--)
        lp += (TMP[i] - lp) * c, TMP[i] = lp;
    for (i = 0; i < n / 8 + 1; i++)                     /* the scratch */
        TMP[i] += (rnd(z) - 0.5f) * 0.3f * hard * hard * (1 - (float)i / (float)(n / 8 + 1));
    for (i = 0; i < n; i++) {
        float *p = &x->b[(x->w - n + i) & (SL - 1)];
        *p = *p * 0.55f + TMP[i] * amp;                 /* the pick stops some of what it touches, and adds its own */
    }
    x->flash = 1;
    if (x->pdead)
        x->rel = 1;
    else
        x->rel = 0;
}

/* the body's eight resonances for its kind and size: frequency, Q, gain */
static const float BODY[STB_N][NB][3] = {
    { { 98, 9, 1.0f }, { 196, 12, 0.8f }, { 240, 10, 0.7f }, { 380, 8, 0.5f }, { 520, 7, 0.45f }, { 900, 6, 0.35f }, { 1600, 5, 0.25f }, { 2800, 4, 0.2f } },     /* WOOD */
    { { 110, 8, 0.7f }, { 220, 10, 0.6f }, { 450, 12, 0.6f }, { 700, 10, 0.5f }, { 1200, 9, 0.5f }, { 2200, 8, 0.45f }, { 3400, 7, 0.4f }, { 5000, 6, 0.35f } },    /* STEEL */
    { { 180, 14, 0.9f }, { 330, 12, 0.8f }, { 560, 14, 0.7f }, { 880, 12, 0.6f }, { 1300, 10, 0.5f }, { 1900, 9, 0.4f }, { 2700, 8, 0.3f }, { 4000, 6, 0.25f } },   /* BOX */
};
static void body_set(strum_t *z, const float *b, float rate)
{
    const int kind = ival(b, ST_BODY, 0, STB_N - 1), key = kind * 1000 + (int)(clamp01(b[ST_SIZE]) * 999);
    const float scale = powf(2.0f, (0.5f - clamp01(b[ST_SIZE])) * 1.6f);
    int i;
    if (key == z->bkey)
        return;
    z->bkey = key;
    for (i = 0; i < NB; i++) {
        const float f = BODY[kind][i][0] * scale, w = 2 * PI * (f < rate * 0.45f ? f : rate * 0.45f) / rate, al = sinf(w) / (2 * BODY[kind][i][1]);
        z->bc[i][0] = al / (1 + al), z->bc[i][1] = -2 * cosf(w) / (1 + al), z->bc[i][2] = (1 - al) / (1 + al);
        z->bg[i] = BODY[kind][i][2];
    }
}

static int st_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    strum_t *z = state;
    float bb[ST_NP];
    const float *b = x->v;
    if (ival(b, ST_CHORD, 0, ST_NCHORD - 1) != z->vchord)  /* the value itself changed (a chord pad, the knob): it is the chord again, not a step's. Before what is struck now, which may bring one */
        z->vchord = ival(b, ST_CHORD, 0, ST_NCHORD - 1), z->lkchord = -1;
    if (z->nq)
        take(z, b);                                     /* (what is struck now brings its own LEVEL) */
    if (z->gm) {
        int j;
        for (j = 0; j < ST_NP; j++)
            bb[j] = z->gm >> j & 1 ? z->glv[j] : x->v[j];
        b = bb;
    }
    const int t = z->track ? (z->track - 1) & (FD_NT - 1) : -1;
    const float rate = x->rate > 0 ? x->rate : FD_SR;
    const float tpress = t >= 0 ? md_expr(t, XS_PRESS) : 0;
    const float level = clamp01(b[ST_LEVEL]), lvl1 = level * level * 0.75f, bm1 = clamp01(b[ST_BODYMIX]);
    const int amp = ival(b, ST_AMP, 0, 1);
    const float drive1 = 1 + clamp01(b[ST_DRIVE]) * clamp01(b[ST_DRIVE]) * 30;
    const float symp = clamp01(b[ST_SYMP]);
    /* LEVEL, BODY MIX and DRIVE go from where they were to where they are across the block: a turn is no step */
    const float lvl0 = z->plvl >= 0 ? z->plvl : lvl1, bm0 = z->pbm >= 0 ? z->pbm : bm1, drive0 = z->pdrive >= 1 ? z->pdrive : drive1;
    const float dlvl = (lvl1 - lvl0) / (float)(n > 0 ? n : 1), dbm = (bm1 - bm0) / (float)(n > 0 ? n : 1), ddrive = (drive1 - drive0) / (float)(n > 0 ? n : 1);
    float lvl = lvl0, bm = bm0, drive = drive0, mk = 1.6f / sqrtf(drive0) + 0.25f;
    int off = 0, s, i, live = 0, awake = 0;
    follow(z, b);
    body_set(z, b, rate);
    for (s = 0; s < ST_NS; s++) {                       /* a string no note has fretted lies under the hand, fretted as the chord is (open strings: OPEN), so it can ring
                                                         * with the others (SYMPATHY); turning the tuning, the capo, the chord or the hand takes it to its new note as it rings */
        st_str *xs = &z->s[s];
        const int tuning = ival(b, ST_TUNING, 0, STT_N - 1), open = s < st_strings(tuning) ? st_open(tuning, b, s) : -1;
        if (xs->pat < 0 && (xs->note < 0 || xs->lay || (!xs->row && !xs->held && xs->env < 0.00002f))) {
            xs->lay = 1, xs->ch = 0, xs->fret = open < 0 ? -1 : z->shape[s];
            xs->note = open < 0 ? -1 : open + ival(b, ST_CAPO, 0, 12) + (z->shape[s] > 0 ? z->shape[s] : 0);
        }
        awake |= xs->env > 0.0001f || xs->pat >= 0;
    }
    awake &= symp > 0.001f;                             /* (while anything rings, every string is worked, to hear the others; then all rest) */
    if (!z->ahz[0])
        z->ahz[0] = 1 - expf(-2 * PI * 90 / rate), z->ahz[1] = 1 - expf(-2 * PI * 3800 / rate);
    while (off < n) {
        const int m = n - off < CH ? n - off : CH;
        float bus[CH], dl[CH], dr[CH];
        memset(bus, 0, sizeof(float) * (size_t)m), memset(dl, 0, sizeof(float) * (size_t)m), memset(dr, 0, sizeof(float) * (size_t)m);
        for (s = 0; s < ST_NS; s++) {
            st_str *xs = &z->s[s];
            const float pan = ((float)s - 2.5f) / 2.5f * 0.35f;
            const float bend = md_bat(xs->ch, off + m, n), press = md_hard(tpress, xs->ch);        /* where it is as these end: by the track's BEND RANGE (794), its note's own with it (807) */
            float f, t60, g, c, ap, d, rel, k, pk = 0;
            if (xs->pat < 0 && (xs->note < 0 || (xs->env < 0.00002f && !awake))) {     /* silent, with nothing waiting: passed over */
                xs->env = 0, xs->flash = 0, xs->dl = 0;
                memset(xs->own, 0, sizeof xs->own);
                continue;
            }
            f = 440.0f * exp2f(((float)xs->note + bend - 69) / 12);
            t60 = expmap(0.3f, 20.0f, SP(ST_DECAY)) * powf(110.0f / f, 0.3f);
            rel = xs->rel;                              /* a hand on it: let go of its fret, the chord leaving it out, MUTE ALL, pressure on the strum row */
            if (!xs->row && !xs->held && !xs->lay && xs->fret != 0 && xs->rel < 0.85f)
                rel = 0.85f;
            if ((xs->row || xs->lay) && xs->fret < 0)
                rel = 1;                                /* (a string the chord leaves out: the hand mutes it) */
            if (z->muteall)
                rel = 1;
            if (xs->row && (z->rowheld >> s & 1) && press * 0.95f > rel)
                rel = press * 0.95f;
            if (rel > 0)
                t60 = t60 * powf(0.04f / t60 < 1 ? 0.04f / t60 : 1, rel);
            g = powf(10.0f, -3.0f / (t60 * f));
            /* FORCE BY PRESS (docs/DEVICES-PLAN.md 11.4, the lead's answer): the strike is still by velocity; while
             * the key is held its pressure feeds the string, so it swells and sustains as a bowed string does. No
             * pressure, no swell. bow: how much is fed, toward a ring the pressure sets, never past it */
            float bow = 0;
            if (ival(b, ST_FORCE, 0, 1) == STF_PRESS && press > 0.01f && rel < 0.5f && (xs->held || (xs->row && (z->rowheld >> s & 1)))) {
                const float want = press * 0.3f;
                g = g + (0.9995f - g) * press;          /* (less loss: it sustains) */
                bow = xs->env < want ? (want - xs->env) * 0.02f : 0;
            }
            c = (0.98f - 0.85f * clamp01(SP(ST_DAMP))) * (1 - 0.6f * rel);
            if (c < 0.05f) c = 0.05f;
            ap = -clamp01(SP(ST_STIFF)) * 0.55f * (1.15f - 0.05f * (float)s);
            {                                           /* the loop's length less what the two filters delay at this note (their phase delay, not their delay at DC: with much DAMPING high notes went sharp) */
                const float w = 2 * PI * (f < rate * 0.45f ? f : rate * 0.45f) / rate, sw = sinf(w), cw = cosf(w), a = 1 - c;
                const float dl = atan2f(a * sw, 1 - a * cw) / w, da = (atan2f(sw, ap + cw) - atan2f(ap * sw, 1 + ap * cw)) / w;
                d = rate / f - dl - da;
            }
            d = d < 2 ? 2 : d > SL - 4 ? SL - 4 : d;
            k = clamp01(SP(ST_SYMP)) * 0.18f * (1 - g);     /* what it hears of the others: never more than its losses */
            {                                           /* a new length (a fret moved under it, the tuning, the bend) gone to across the frames, as a finger slides; one plucked here takes it at once */
                const float d0 = xs->dl > 0 && !(xs->pat >= 0 && xs->pat < m) ? xs->dl : d, dd = (d - d0) / (float)m;
                float dc = d0;
                for (i = 0; i < m; i++) {
                    float rp, y, u, ya;
                    int i0;
                    if (xs->pat == i) {
                        pluck(z, xs, d);
                        xs->pat = -1;
                    }
                    rp = (float)(xs->w + SL) - dc;
                    dc += dd;
                    i0 = (int)rp;
                    {
                        const float fr = rp - (float)i0, a0 = xs->b[i0 & (SL - 1)];
                        y = a0 + (xs->b[(i0 + 1) & (SL - 1)] - a0) * fr;
                    }
                    xs->lp += (y - xs->lp) * c;
                    u = xs->lp;
                    ya = ap * u + xs->ax - ap * xs->ay;
                    xs->ax = u, xs->ay = ya;
                    xs->b[xs->w] = ya * g + k * (z->bridge[i] - xs->own[i]);
                    if (bow > 0) {                      /* (a bow's grain: noise, fed in as the pressure asks) */
                        z->brng = z->brng * 1664525u + 1013904223u;
                        xs->b[xs->w] += bow * ((float)(z->brng >> 9) / 4194304.0f - 1);
                    }
                    xs->w = (xs->w + 1) & (SL - 1);
                    xs->own[i] = y;
                    bus[i] += y;
                    dl[i] += y * (0.7071f - pan * 0.7071f), dr[i] += y * (0.7071f + pan * 0.7071f);
                    pk = fabsf(y) > pk ? fabsf(y) : pk;
                }
            }
            xs->dl = d;
            xs->env = pk > xs->env ? pk : xs->env * 0.92f + pk * 0.08f;
            xs->flash *= 0.85f;
            live += xs->env > 0.0005f || xs->pat >= 0;  /* (one still to be plucked too) */
        }
        memcpy(z->bridge, bus, sizeof(float) * (size_t)m);
        for (i = 0; i < m; i++) {                       /* the body, then the amp */
            float bo = 0, ol, or_;
            int j;
            for (j = 0; j < NB; j++) {
                const float y = z->bc[j][0] * bus[i] + z->bz[j][0];
                z->bz[j][0] = -z->bc[j][1] * y + z->bz[j][1];
                z->bz[j][1] = -z->bc[j][0] * bus[i] - z->bc[j][2] * y;
                bo += y * z->bg[j];
            }
            ol = dl[i] * (1 - 0.65f * bm) + bo * bm * 0.9f;
            or_ = dr[i] * (1 - 0.65f * bm) + bo * bm * 0.9f;
            if (amp) {
                float *sv[2] = { &ol, &or_ };
                int h;
                if (ddrive != 0)
                    mk = 1.6f / sqrtf(drive) + 0.25f;
                for (h = 0; h < 2; h++) {
                    float v = *sv[h] * drive;
                    v = v / (1 + fabsf(v)) * mk;
                    z->ah[h] += (v - z->ah[h]) * z->ahz[0];
                    v -= z->ah[h];
                    z->al[h][0] += (v - z->al[h][0]) * z->ahz[1];
                    z->al[h][1] += (z->al[h][0] - z->al[h][1]) * z->ahz[1];
                    *sv[h] = z->al[h][1] * 1.4f;
                }
            }
            l[off + i] += ol * lvl, r[off + i] += or_ * lvl;
            lvl += dlvl, bm += dbm, drive += ddrive;
        }
        for (s = 0; s < ST_NS; s++)                     /* (a pluck waiting is counted from the start of the frames worked next) */
            if (z->s[s].pat >= 0)
                z->s[s].pat -= m;
        off += m;
    }
    z->plvl = lvl1, z->pbm = bm1, z->pdrive = drive1;
    for (i = 0; i < NB; i++)                            /* (rung down to nothing: nothing, not numbers too small to work with quickly) */
        if (fabsf(z->bz[i][0]) + fabsf(z->bz[i][1]) < 1e-15f)
            z->bz[i][0] = z->bz[i][1] = 0;
    for (i = 0; i < 2; i++)
        if (fabsf(z->ah[i]) + fabsf(z->al[i][0]) + fabsf(z->al[i][1]) < 1e-15f)
            z->ah[i] = z->al[i][0] = z->al[i][1] = 0;
    return live;
}

/* all zeros is a fresh one (device.h): it is made ready the first time it is called. Nothing waits, no step's chord */
static void ready(strum_t *z)
{
    int s;
    if (z->ready)
        return;
    z->ready = 1, z->rng = 0x5713u, z->lkchord = -1, z->bkey = -1, z->plvl = z->pbm = z->pdrive = -1;
    for (s = 0; s < ST_NS; s++)
        z->s[s].pat = -1, z->s[s].note = -1, z->s[s].fret = -1;
}
static int st_run0(void *state, const fd_inctx *x, float *l, float *r, int n) { ready(state); return st_run(state, x, l, r, n); }
static void st_on0(void *state, const fd_inctx *x, const fd_noteon *n) { ready(state); st_on(state, x, n); }
/* for a picture (docs/DEVICES-PLAN.md 7.2): a value as the string ringing loudest has it, a step's lock over where the track's
 * modulators have it this block (x->v); and that voice's envelopes */
static int st_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const strum_t *z = state;
    const st_str *b = 0;
    int s;
    for (s = 0; s < ST_NS; s++)
        if (z->s[s].env > 0.0005f && (!b || z->s[s].env > b->env))
            b = &z->s[s];
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= ST_NP)
            return 0;
        *out = b && (b->mask >> id & 1u) ? b->lv[id] : x->v[id];
        return 1;
    }
    if (!b || what != 2)
        return -1;
    *out = b->env;                                      /* (a string rings down: its level, as it falls) */
    return 1;
}
const fd_inclass E_STRUM = { DT_STRUM, sizeof(strum_t), st_on0, st_off, st_all_off, st_run0, st_lock, st_peek, 0 };

/* ------------------------------------------------------------------ for the pictures */
int st_view(int t, float *out)
{
    const strum_t *z;
    const float *b;
    int s, i;
    t &= FD_NT - 1;
    z = SST[t];
    memset(out, 0, sizeof(float) * ST_VIEW);
    if (P.t[t].type != TY_SYNTH || P.t[t].engine != EN_STRUM)
        return 0;
    b = P.t[t].synth;
    {
        int8_t sh[ST_NS];
        const int chord = z && z->lkchord >= 0 ? z->lkchord : ival(b, ST_CHORD, 0, ST_NCHORD - 1);
        st_shape(P.t[t].sblob, b, chord, sh);
        out[0] = (float)chord;
        for (s = 0; s < ST_NS; s++)
            out[1 + s] = sh[s];
    }
    if (z)
        out[ST_VMISS] = (float)z->miss, out[ST_VMISS + 1] = (float)z->misskey;
    for (s = 0; s < ST_NS; s++) {
        float *o = out + 1 + ST_NS + s * ST_VSTR;
        const st_str *x = z ? &z->s[s] : 0;
        if (!x || x->note < 0 || x->env < 0.0005f) {
            o[0] = -1, o[1] = out[1 + s];
            continue;
        }
        o[0] = (float)x->note, o[1] = (float)x->fret, o[2] = x->env > 1 ? 1 : x->env, o[3] = x->flash;
        {
            const int len = (int)(FD_SR / (440.0f * exp2f(((float)x->note - 69) / 12)));
            for (i = 0; i < ST_VPTS; i++)
                o[4 + i] = x->b[(x->w - len + i * len / ST_VPTS + SL) & (SL - 1)];
        }
    }
    return z != 0;
}

/* ------------------------------------------------------------------ presets: K_CONT as 0..1, the rest as they are */
typedef struct { const char *name; struct { int id; float v; } s[16]; } st_pre;
static const st_pre PRE[] = {
    { "ACOUSTIC", { { -1, 0 } } },
    { "NYLON", { { ST_PHARD, 0.15f }, { ST_DAMP, 0.55f }, { ST_PPOS, 0.45f }, { ST_STIFF, 0.08f }, { ST_DECAY, 0.45f }, { ST_SIZE, 0.6f }, { ST_BODYMIX, 0.6f }, { -1, 0 } } },
    { "STEEL BRIGHT", { { ST_BODY, STB_STEEL }, { ST_PHARD, 0.8f }, { ST_DAMP, 0.15f }, { ST_PPOS, 0.15f }, { ST_STIFF, 0.3f }, { ST_SYMP, 0.5f }, { -1, 0 } } },
    { "CLEAN AMP", { { ST_AMP, 1 }, { ST_DRIVE, 0.12f }, { ST_BODYMIX, 0.1f }, { ST_PHARD, 0.6f }, { ST_PPOS, 0.25f }, { ST_DECAY, 0.6f }, { -1, 0 } } },
    { "CRUNCH", { { ST_AMP, 1 }, { ST_DRIVE, 0.6f }, { ST_BODYMIX, 0.05f }, { ST_PHARD, 0.75f }, { ST_PPOS, 0.12f }, { ST_DECAY, 0.65f }, { ST_STIME, 0.12f }, { -1, 0 } } },
    { "BASS", { { ST_TUNING, STT_BASS }, { ST_BODY, STB_BOX }, { ST_SIZE, 0.85f }, { ST_PHARD, 0.35f }, { ST_PPOS, 0.3f }, { ST_DAMP, 0.5f }, { ST_BODYMIX, 0.25f }, { ST_STIME, 0 }, { -1, 0 } } },
    { "TIN BOX", { { ST_BODY, STB_BOX }, { ST_SIZE, 0.25f }, { ST_PHARD, 0.85f }, { ST_DECAY, 0.3f }, { ST_PPOS, 0.08f }, { ST_BODYMIX, 0.75f }, { -1, 0 } } },
    { "OPEN G SLIDE", { { ST_TUNING, STT_OPENG }, { ST_BODY, STB_STEEL }, { ST_PHARD, 0.6f }, { ST_DECAY, 0.75f }, { ST_SYMP, 0.6f }, { -1, 0 } } },
    { "DADGAD DRONE", { { ST_TUNING, STT_DADGAD }, { ST_DECAY, 0.85f }, { ST_SYMP, 0.8f }, { ST_PHARD, 0.3f }, { ST_STIME, 0.45f }, { -1, 0 } } },
    { "BARITONE", { { ST_TUNING, STT_BARITONE }, { ST_SIZE, 0.75f }, { ST_PHARD, 0.45f }, { ST_DECAY, 0.65f }, { -1, 0 } } },
    { "MUTED FUNK", { { ST_AMP, 1 }, { ST_DRIVE, 0.08f }, { ST_DECAY, 0.12f }, { ST_DAMP, 0.6f }, { ST_PHARD, 0.8f }, { ST_STIME, 0.05f }, { ST_DIR, STD_ALT }, { ST_BODYMIX, 0.1f }, { -1, 0 } } },
    { "HARP", { { ST_PHARD, 0.1f }, { ST_PPOS, 0.5f }, { ST_DECAY, 0.8f }, { ST_STIME, 1.0f }, { ST_DIR, STD_UP }, { ST_HUMAN, 0.05f }, { ST_SYMP, 0.6f }, { -1, 0 } } },
};
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))
int st_preset_n(void) { return NPRE; }
const char *st_preset_name(int i) { return PRE[(i % NPRE + NPRE) % NPRE].name; }
void st_preset(int i, float *v)
{
    const st_pre *q = &PRE[(i % NPRE + NPRE) % NPRE];
    int k;
    dev_defaults(dev_engine(EN_STRUM), v, ST_NP);
    for (k = 0; k < 16 && q->s[k].id >= 0; k++)
        v[q->s[k].id] = q->s[k].v;
}
