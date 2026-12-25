/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* JUNE against the JUNE it was (docs/M0-AUDIT.md 814). core/june.c may be made lighter only if that does not change its sound, so the old one is kept
 * (tools/june_old.c) and both are given the same life here: notes, locks, knobs, the hand, bends, silence, by chance from a seed. Every sample, every
 * answer (ju_peek, the voices left, the keys held) and every byte round what they write must be the same, BIT FOR BIT.
 *
 * In this one program JUNE is there six times, all from the Makefile:
 *   old_s  new_s  plain_s     with no fused multiply-adds, as every check here is built: these must be the same to the last bit. "plain" is the present
 *                             one with -DJU_PLAIN: its loops one by one, as the browser has them, where there is a faster way for this processor
 *   old_f  new_f  plain_f     as the compiler builds the app itself, where it may fuse a multiply and an add: these may differ by rounding
 *
 *   fd-junesame [SEED] [--lives N] [--songs N]         so many lives and so many songs through the whole engine; 1 if anything differs
 *   fd-junesame SEED --life N [-v]                     that one life again; -v: everything that happens in it
 *   fd-junesame [SEED] --db [--lives N] [--songs N]    the _f ones: how loud the difference is against the sound, and nothing fails. Beside it what fusing alone
 *                                                      does to the old one: no change can be asked to stay under that. With --life N -v: as it grows
 *   fd-junesame --time [--blocks N] [--repeats N] [--strict]     what a block of 128 frames costs, the three in turns, 0 to 6 notes held; the _f ones, as the
 *                                                      app is built, or with --strict the _s ones
 *   --jobs N: the lives shared out among N processes (up to 4 on a computer, 1 on the Move). --core N (Linux): stay on that processor core. --ftz: tiny
 *   numbers flushed to nothing while timing (a quarter of the lives are always so)
 *
 * It makes no sound. On the Move: make june-same-move, copy build/move/fd-junesame there and run it. */
#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sched.h>
#endif
#ifndef __EMSCRIPTEN__
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

#include "scenes.h"
#include "device.h"
#include "june.h"

#define KINDS(X) X(old_s) X(new_s) X(plain_s) X(old_f) X(new_f) X(plain_f)
#define DECL(k) extern const fd_inclass E_JUNE_##k; void ju_bind_##k(void *, int), ju_preset_##k(int, float *); int ju_held_##k(const void *, int), ju_preset_n_##k(void); const char *ju_preset_name_##k(int);
#define ROW(k) { #k, &E_JUNE_##k, ju_bind_##k, ju_held_##k, ju_preset_n_##k, ju_preset_name_##k, ju_preset_##k },
KINDS(DECL)
typedef struct {
    const char *name;
    const fd_inclass *c;
    void (*bind)(void *, int);
    int (*held)(const void *, int), (*pn)(void);
    const char *(*pname)(int);
    void (*pre)(int, float *);
} kind;
static const kind KIND[] = { KINDS(ROW) };
enum { K_OLDS, K_NEWS, K_PLAINS, K_OLDF, K_NEWF, K_PLAINF };
#define NSET 4                                          /* as many as are compared at a time: the first is the old one, the measure */
static const int STRICT[NSET] = { K_OLDS, K_NEWS, K_PLAINS, -1 }, FUSED[NSET] = { K_OLDF, K_NEWF, K_PLAINF, K_OLDS };
static const int *SET = STRICT;
static int NS = 3, g_db, g_say;                         /* how many of SET; --db; -v */
#define EACHK(k) for (k = 0; k < NS; k++)
#define KD(k) (&KIND[SET[k]])
#define SAY(...) do { if (g_say) printf("%s %6ld  ", w->seat ? "  other" : "       ", w->at), printf(__VA_ARGS__), printf("\n"); } while (0)

static const float REST[FD_NEACH];
static const fd_param *PAR;                             /* JUNE's values, their kinds and ends (core/devices.c) */
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }
static int same(float a, float b) { return fbits(a) == fbits(b) || (a != a && b != b); }
static int32_t g_seed = 814;

static void flush_to_zero(int on)
{
#if defined(__aarch64__)
    uint64_t v;
    __asm__ volatile("mrs %0, fpcr" : "=r"(v));
    v = on ? v | (uint64_t)1 << 24 : v & ~((uint64_t)1 << 24);
    __asm__ volatile("msr fpcr, %0" : : "r"(v));
#elif defined(__x86_64__)
    _mm_setcsr(on ? _mm_getcsr() | 0x8040 : _mm_getcsr() & ~0x8040u);
#else
    (void)on;
#endif
}

/* ------------------------------------------------------------------ a life */
enum { EV_ON, EV_OFF, EV_ALLOFF, EV_LOCK, EV_TURN, EV_JUMP, EV_FLIP, EV_HAND, EV_EACH, EV_PRESET, EV_RATE, EV_MOVE, EV_FRESH, EV_N };
/* what sort of life: each is there for a part of JUNE that chance alone would seldom reach */
enum { PL_PLAY, PL_WAVES, PL_ANY, PL_RESTLESS, PL_ONE, PL_AFTER, PL_QUIET, PL_WILD, PL_CROWD, PL_N };
static const char *const PLAN[PL_N] = { "a preset played", "waves alone and together", "any values", "restless", "one voice, slides", "high pass and chorus", "silence and back", "out of range", "a crowd of keys" };
static const int RATE[PL_N][EV_N] = {                   /* how likely each thing is before a block, in thousandths */
    /*              on  off  all  lock turn jump flip hand each pre rate move fresh */
    [PL_PLAY] =   { 60,  50,   2,  20,  40,   8,   4, 120,  60,  0,   0,   4,   0 },
    [PL_WAVES] =  { 40,  25,   0,   0,  25,   0,   0,  30,   0,  0,   0,   0,   0 },
    [PL_ANY] =    { 80,  60,   3,  30,  60,  40,  10, 100,  40,  5,   2,   4,   1 },
    [PL_RESTLESS]={ 200, 180, 10, 250, 300, 500,  60, 400, 200, 40,   6,  10,   3 },
    [PL_ONE] =    { 130, 110,  4,  50,  60,  15,  12, 120, 120,  0,   0,   4,   0 },
    [PL_AFTER] =  { 50,  35,   2,  60,  60,  30, 150,  40,  20,  0,   3,   0,   0 },
    [PL_QUIET] =  { 120, 60,   0,  15,  30,  15,  25,  30,  10,  0,   0,   4,   0 },
    [PL_WILD] =   { 90,  60,   3, 100,  60, 150,  30, 200, 100,  4,   2,   4,   0 },
    [PL_CROWD] =  { 450, 330,  6,  40,  30,  10,  25,  40,  40,  2,   0,   4,   1 },
};
#define KEYS 64
#define GUARD 16                                        /* floats before and after what is written, looked at after each block */
#define MOST 128
typedef struct {
    uint32_t rng;
    char *mem[NSET];
    void *st[NSET];                                     /* the same life's JUNE, one of each kind */
    int life, seat, plan, sub, t, how, steady, vi;            /* t: its track, -1 nobody's; how: its blocks' lengths; vi: which of the two rows its values are in now */
    float rate, v[2][FD_NINSTV], bend, wheel, press, to[FD_NEACH];
    fd_each row[FD_NEACH];
    uint32_t id[KEYS], nid;                             /* the keys' notes by their numbers (core.h, md_nid) */
    int key[KEYS], ch[KEYS], nkey, most, keys, pslide, plock, pch, wild, hush, ftz, again;
    struct { int id, left; float to; } turn[3];
    long at, end, blocks;
    double s2, d2[NSET];
    int bad[NSET], vd[NSET], nan, top;
} world;
typedef struct { long frames, blocks; int bad, nan, top; double s2, d2[NSET]; int vd[NSET]; long with[7], len[MOST + 1]; int of[PL_N]; } sums;     /* of: the lives that failed, by their sort; with: blocks by how many voices sound after them; len: by how long they are */
static double db(double d2, double s2) { return d2 <= 0 ? -999 : s2 <= 0 ? 0 : 10 * log10(d2 / s2); }
static uint32_t rnd(world *w) { w->rng ^= w->rng << 13, w->rng ^= w->rng >> 17, w->rng ^= w->rng << 5; return w->rng; }
static int pick(world *w, int n) { return (int)((rnd(w) >> 8) % (uint32_t)n); }
static float fr(world *w) { return (float)(rnd(w) >> 8) * (1.0f / 16777215.0f); }     /* 0 to 1, both in it */
static int chance(world *w, int p) { return pick(w, 1000) < p; }
#define VAL(w) ((w)->v[(w)->vi])

/* a value for one of its knobs: anywhere in its range, at its ends, a hair from where it is, and on each side of every number june.c asks about */
static float value(world *w, int id)
{
    static const float EDGE[] = { -0.0f, 1e-42f, 1.2e-38f, 1e-20f, 1e-7f, 9.9e-7f, 0.00099999993f, 0.001f, 0.0010000002f, 0.5f / 127, 1.5f / 127, 0.49999997f, 0.5f, 0.50000006f, 0.99999994f };
    static const float WILD[] = { -1e-3f, -0.25f, -1, 1.0000001f, 1.3f, 2, 1e-30f, -30, 7, 40, 1000, 1e6f, -1e6f, 1e12f };
    static const float PART[] = { 0.25f, 0.49999997f, 0.5f, 0.75f, 0.99999994f };
    const fd_param *p = &PAR[id];
    const int how = pick(w, 20);
    float v;
    if (p->kind != K_CONT) {
        v = p->min + (float)pick(w, (int)(p->max - p->min) + 1);
        return how < 2 && v < p->max ? v + PART[pick(w, 5)] : v;     /* (between two of its steps too: a command may say so, and the engine keeps it) */
    }
    if (w->wild && how > 14)                            /* (what no knob gives. The width, the resonance and these others at a hundred times theirs leave the old one's filter with no
                                                           number at all, which is no sound to compare: a little past their ends is as far as they go) */
        return WILD[pick(w, id == JU_PWM || id == JU_RES || id == JU_VEL || id == JU_S || id == JU_LEVEL || id == JU_DLFO || id == JU_MODLFO ? 7 : (int)(sizeof WILD / sizeof WILD[0]))];
    if (how < 3)
        return (float)(how > 0);
    if (how == 3)
        return EDGE[pick(w, (int)(sizeof EDGE / sizeof EDGE[0]))];
    if (how == 4)
        return v = VAL(w)[id] + (fr(w) - 0.5f) * 0.02f, v < 0 ? 0 : v > 1 ? 1 : v;
    return fr(w);
}
static void hear(const world *w)                        /* the hand's wheels and the notes' own bends are this life's from now */
{
    if (w->t >= 0)
        md_out(w->t, 1, w->bend, w->wheel, w->press, 0), memcpy(P.t[w->t].synth, VAL(w), sizeof(float) * JU_NP);
    md_ch = w->row;
}
static fd_inctx ctx(const world *w)
{
    fd_inctx x = { w->rate, 120, 0, VAL(w), { 0, 0 }, 0, w->press, 0, REST, REST };
    return x;
}
static void failed(world *w, int k, const char *what)
{
    if (!w->bad[k]++)
        printf("FAIL  life %d (%s): %s is not %s: %s. At frame %ld, block %ld, %.0f Hz, %d keys held.  Again: fd-junesame %d --life %d%s\n", w->life, PLAN[w->plan], KD(k)->name, KD(0)->name, what,
               w->at, w->blocks, (double)w->rate, w->nkey, g_seed, w->life, g_say ? "" : " -v");
}
static uint32_t some(world *w)                          /* which values are locked: a few, now and then all of them */
{
    static const uint8_t OFTEN[] = { JU_HPF, JU_CHORUS, JU_HISS, JU_LEVEL, JU_LRATE, JU_LDELAY, JU_FREQ, JU_RES, JU_PWM, JU_SUB, JU_NOISE, JU_PORTA };
    uint32_t m = 0;
    int i, n = 1 + pick(w, 4);
    if (!pick(w, 12))
        return (1u << JU_NP) - 1;
    for (i = 0; i < n; i++)
        m |= 1u << (pick(w, 2) ? pick(w, JU_NP) : OFTEN[pick(w, (int)sizeof OFTEN)]);
    return m;
}
static void locks(world *w, uint32_t m, float *lv, int free)     /* their values; what is not locked is no number, for it means nothing (device.h). free: some are given back */
{
    int i;
    for (i = 0; i < FD_NINSTV; i++)
        lv[i] = i < JU_NP && (m >> i & 1u) && !(free && pick(w, 3) == 0) ? value(w, i) : NAN;
}
static void strike(world *w)
{
    static const int8_t FEW[6] = { 48, 52, 55, 60, 60, 67 }, END[6] = { 0, 1, 11, 116, 126, 127 };
    float lv[FD_NINSTV];
    const int how = w->keys < 0 ? pick(w, 4) : w->keys, pitch = how == 0 ? FEW[pick(w, 6)] : how == 1 ? 36 + pick(w, 49) : how == 2 ? pick(w, 128) : END[pick(w, 6)];
    fd_noteon q = { pitch, 1 + pick(w, 127), chance(w, w->pslide), chance(w, w->plock) ? some(w) : 0, lv, 0, chance(w, w->pch) ? 1 + pick(w, FD_NEACH - 1) : 0 };
    const fd_inctx x = ctx(w);
    int k;
    if (w->nkey >= w->most || w->nkey >= KEYS)
        return;
    if (!pick(w, 8))
        q.vel = pick(w, 2) ? 127 : 1;
    locks(w, q.lockmask, lv, 0);
    if (w->t >= 0)
        md_each_on(w->t, pitch, q.chan);
    md_nid = ++w->nid;
    SAY("key %d down, velocity %d, %s, locks %08x, place %d, note %u", pitch, q.vel, q.slide ? "slides" : "struck", q.lockmask, q.chan, md_nid);
    EACHK(k)
        hear(w), KD(k)->c->note_on(w->st[k], &x, &q);
    w->key[w->nkey] = pitch, w->id[w->nkey] = md_nid, w->ch[w->nkey++] = q.chan;
    w->top = w->nkey > w->top ? w->nkey : w->top;
}
static void let_go(world *w)
{
    const fd_inctx x = ctx(w);
    const int at = w->nkey ? pick(w, 3) ? pick(w, w->nkey) : 0 : -1, pitch = at < 0 || !pick(w, 40) ? pick(w, 128) : w->key[at];
    int k;
    SAY("key %d up", pitch);
    EACHK(k)
        hear(w), KD(k)->c->note_off(w->st[k], &x, pitch);
    if (at >= 0 && w->key[at] == pitch)
        w->nkey--, memmove(&w->key[at], &w->key[at + 1], sizeof(int) * (size_t)(w->nkey - at)), memmove(&w->id[at], &w->id[at + 1], sizeof w->id[0] * (size_t)(w->nkey - at)),
            memmove(&w->ch[at], &w->ch[at + 1], sizeof(int) * (size_t)(w->nkey - at));
}
static void all_off(world *w)
{
    int k;
    SAY("every key up");
    EACHK(k)
        KD(k)->c->all_off(w->st[k]);
    w->nkey = 0;
}
static void lock(world *w)                              /* a step's locks and no note, or a note's own on it alone (dsp.c d_follow) */
{
    float lv[FD_NINSTV];
    const uint32_t m = some(w);
    const int at = w->nkey && pick(w, 2) ? pick(w, w->nkey) : -1, other = !pick(w, 6);      /* (other: the same key at another place, which is another note) */
    const int back = at < 0 && !pick(w, 4), again = at >= 0 && !pick(w, 4);      /* (for the voices gone on to another key; the same key and place, struck again since: 811) */
    int k, n = 0;
    locks(w, m, lv, 1);
    SAY("locks %08x on %d%s", m, at < 0 ? -1 : w->key[at], back ? ", those gone on to another key" : again ? ", struck again since" : "");
    EACHK(k) {
        md_lkp = back ? MD_BACK : at < 0 ? -1 : w->key[at], md_lki = at < 0 ? 0 : w->id[at] + (uint32_t)again, md_lkc = at < 0 ? 0 : w->ch[at] + other, md_lkn = 0;
        hear(w), KD(k)->c->lock(w->st[k], m, lv);
        if (!k)
            n = md_lkn;
        else if (n != md_lkn && !g_db)
            failed(w, k, "a lock found another number of voices");
        md_lkp = -1;
    }
}
static void set(world *w, int id, float v)
{
    SAY("%s %.9g", PAR[id].name, (double)v);
    VAL(w)[id] = v;
}
static void preset(world *w, int i)
{
    SAY("preset %d", i);
    KD(0)->pre(i, VAL(w));
}
static void state_new(world *w, int move)               /* a fresh state, all zeros; or the same one lying somewhere else, for it holds no address of its own */
{
    const size_t gap = (size_t)(16 * (1 + pick(w, 8)));
    int k;
    EACHK(k) {
        const size_t n = KD(k)->c->state_size;
        char *mem = malloc(n + 512);
        if (!mem)
            exit(2);
        memset(mem, 0xA5, n + 512);
        if (move)
            memcpy(mem + gap, w->st[k], n), memset(w->mem[k], 0xFF, n), free(w->mem[k]);
        else
            memset(mem + gap, 0, n), free(w->mem[k]);
        w->mem[k] = mem, w->st[k] = mem + gap;
        if (!move)
            KD(k)->bind(w->st[k], w->t);
    }
    w->nkey = move ? w->nkey : 0;
}
static void state_edges(world *w)
{
    int k;
    EACHK(k) {
        const size_t n = KD(k)->c->state_size;
        const char *a = w->mem[k], *b = (const char *)w->st[k] + n;
        for (; a < (const char *)w->st[k] && *a == (char)0xA5; a++)
            ;
        for (; b < w->mem[k] + n + 512 && *b == (char)0xA5; b++)
            ;
        if (a != w->st[k] || b != w->mem[k] + n + 512)
            printf("FAIL  life %d: %s wrote past its state\n", w->life, KD(k)->name), w->bad[k ? k : 1]++;
    }
}
static void happens(world *w, int ev)
{
    static const uint8_t FLIP[] = { JU_HPF, JU_HPF, JU_CHORUS, JU_CHORUS, JU_ASSIGN, JU_VCABY, JU_PWMBY, JU_RANGE, JU_PULSE, JU_SAW, JU_FSTEP };
    static const float HAND[] = { 0, 1, 0.5f, 0.5f, 0.75f, 1e-6f }, TO[] = { 0, 0, 12, -12, 48, -48, 0.5f, 1e-5f }, HZ[] = { 44100, 48000, 44100, 48000, 22050, 32000, 96000, 0 };
    int i, id;
    switch (ev) {
    case EV_ON: if (!w->hush) strike(w); break;
    case EV_OFF: if (w->nkey || !pick(w, 10)) let_go(w); break;
    case EV_ALLOFF: all_off(w); break;
    case EV_LOCK: lock(w); break;
    case EV_TURN:                                       /* a knob that goes on turning for a while, a little each block */
        for (i = 0; i < 3 && w->turn[i].left; i++)
            ;
        id = pick(w, JU_NP);
        if (i < 3 && PAR[id].kind == K_CONT)
            w->turn[i].id = id, w->turn[i].left = 1 + pick(w, 60), w->turn[i].to = value(w, id);
        break;
    case EV_JUMP: id = pick(w, JU_NP), set(w, id, value(w, id)); break;
    case EV_FLIP: id = FLIP[pick(w, (int)sizeof FLIP)], set(w, id, value(w, id)); break;
    case EV_HAND:
        i = pick(w, 3);
        *(i == 0 ? &w->bend : i == 1 ? &w->wheel : &w->press) = pick(w, 3) ? fr(w) : HAND[pick(w, 6)];
        SAY("the hand: bend %g, wheel %g, pressure %g", (double)w->bend, (double)w->wheel, (double)w->press);
        break;
    case EV_EACH:                                       /* a note's own bend and pressure, on its way (glide.c), or anybody's */
        i = w->nkey && pick(w, 4) ? w->ch[pick(w, w->nkey)] : 1 + pick(w, FD_NEACH - 1);
        if (i)
            w->to[i] = pick(w, 3) ? (fr(w) - 0.5f) * 48 : TO[pick(w, 8)], w->row[i].press = pick(w, 3) ? fr(w) : (float)pick(w, 2);
        if (i && w->wild && !pick(w, 4))
            w->to[i] = pick(w, 2) ? 900 : -2500;        /* (the pitch past every end: its step held at 0.45, or so small that it is nothing) */
        SAY("place %d: to %g semitones, pressed %g", i, (double)w->to[i], (double)w->row[i].press);
        break;
    case EV_PRESET: preset(w, pick(w, KD(0)->pn())); break;
    case EV_RATE: w->rate = HZ[pick(w, w->wild || w->plan == PL_ANY ? 8 : 4)]; SAY("%g Hz", (double)w->rate); break;
    case EV_MOVE: state_new(w, 1); SAY("its state lies elsewhere"); break;
    case EV_FRESH: state_edges(w), state_new(w, 0); SAY("a fresh state"); break;
    }
}

static world *born(int life, int seat)
{
    static const float HZ[] = { 44100, 44100, 44100, 48000, 48000 };
    world *w = calloc(1, sizeof *w);
    float *v;
    int i;
    if (!w)
        exit(2);
    w->rng = ((uint32_t)g_seed * 2654435761u) ^ ((uint32_t)(life + 1) * 40503u * 65537u) ^ ((uint32_t)seat * 0x5bd1e995u);
    w->rng += !w->rng;
    for (i = 0; i < 8; i++)
        rnd(w);
    w->life = life, w->seat = seat, w->plan = (life + seat * 4) % PL_N, w->sub = life / PL_N;
    w->t = pick(w, 12) ? pick(w, 4) + 4 * seat : -1, w->rate = HZ[pick(w, 5)], w->bend = 0.5f, w->ftz = life % 4 == 1;
    w->how = pick(w, 6), w->steady = 1 + pick(w, 128);
    w->most = 1 + pick(w, 8), w->keys = pick(w, 5) - 1, w->pslide = 60, w->plock = 150, w->pch = 300;
    w->end = (long)((0.35f + 0.3f * fr(w)) * 44100);
    v = VAL(w);
    for (i = JU_NP; i < FD_NINSTV; i++)
        w->v[0][i] = w->v[1][i] = NAN;                  /* (JUNE has no such values, and reads none) */
    KD(0)->pre(0, v);
    switch (w->plan) {
    case PL_PLAY:
        KD(0)->pre(w->sub, v), w->how = w->sub % 3;
        if (v[JU_A] > 0.6f)                             /* (a slow pad is heard at all) */
            v[JU_A] = 0.45f;
        break;
    case PL_WAVES: {                                    /* each of the four alone and with each other; the width by each source; each high pass; each chorus */
        const int s = w->sub, f = (s * 7 + 1) % 16;
        v[JU_PULSE] = (float)(f & 1), v[JU_SAW] = (float)(f >> 1 & 1), v[JU_SUB] = f >> 2 & 1 ? s % 5 ? fr(w) : 1 : 0, v[JU_NOISE] = f >> 3 & 1 ? s % 3 ? fr(w) : 1 : 0;
        v[JU_PWMBY] = (float)(s % 3), v[JU_PWM] = fr(w), v[JU_HPF] = (float)((s + s / 4) % 4), v[JU_CHORUS] = (float)(s % 4), v[JU_FREQ] = 0.3f + 0.7f * fr(w), v[JU_RES] = pick(w, 2) ? fr(w) : 0;
        v[JU_VCABY] = (float)(s % 2), v[JU_LRATE] = 0.5f + 0.5f * fr(w), v[JU_KEY] = fr(w), v[JU_S] = 1, w->most = 1 + s % 6, w->keys = 1, w->pslide = 0, w->plock = 0;
        break;
    }
    case PL_WILD: case PL_ANY:
        w->wild = w->plan == PL_WILD;
        for (i = 0; i < JU_NP; i++)
            v[i] = value(w, i);
        v[JU_ASSIGN] = (float)(w->sub % 3), v[JU_A] = v[JU_A] > 0.5f ? 0.5f * fr(w) : v[JU_A];
        break;
    case PL_ONE:
        KD(0)->pre(pick(w, 15), v), v[JU_ASSIGN] = (float)(w->sub % 4 == 3 ? JU_POLY1 : w->sub % 4 == 2 ? JU_POLY2 : JU_UNISON), v[JU_PORTA] = w->sub % 3 ? 0.7f * fr(w) : 0;
        w->pslide = 400, w->most = 3 + pick(w, 3), v[JU_A] *= 0.5f;
        break;
    case PL_AFTER:
        KD(0)->pre(pick(w, 15), v), v[JU_HISS] = w->sub % 3 ? fr(w) : 0, v[JU_CHORUS] = (float)(w->sub % 4), v[JU_HPF] = (float)(w->sub % 4), v[JU_A] = 0.1f, w->most = 3;
        break;
    case PL_QUIET:
        KD(0)->pre(pick(w, 15), v), v[JU_A] = 0.1f, v[JU_D] = 0.3f * fr(w), v[JU_R] = 0.25f * fr(w), v[JU_HISS] = w->sub % 2 ? 0 : fr(w), v[JU_CHORUS] = (float)(w->sub % 4), w->most = 3, w->end *= 3;
        break;
    case PL_CROWD:
        KD(0)->pre(pick(w, 15), v), v[JU_ASSIGN] = (float)(w->sub % 3), v[JU_A] = 0.1f, v[JU_R] = 0.5f * fr(w), w->most = 7 + pick(w, 20), w->keys = pick(w, 2);
        break;
    }
    state_new(w, 0);
    for (i = pick(w, 3); i >= 0 && w->plan != PL_QUIET; i--)     /* (most begin with keys down) */
        strike(w);
    if (w->plan == PL_WAVES)
        while (w->nkey < w->most)
            strike(w);
    if (w->plan == PL_CROWD && w->sub % 2)              /* (more than the sixteen it keeps in order) */
        for (w->most = 20; w->nkey < 19; )
            strike(w);
    return w;
}
static void dies(world *w)
{
    int k;
    state_edges(w);
    EACHK(k)
        free(w->mem[k]);
    free(w);
}
static void answers(world *w)                           /* what it says of itself: the pictures, the lights, whether a key's note still sounds */
{
    const fd_inctx x = ctx(w);
    const int all = w->blocks % 8 == 0, i0 = all ? -1 : pick(w, JU_NP);
    int k, i;
    for (i = i0; i <= (all ? JU_NP : i0 + 1); i++) {
        float a = (float)i, b;
        const int ra = KD(0)->c->peek(w->st[0], &x, 0, &a);
        for (k = 1; k < NS; k++)
            if (b = (float)i, KD(k)->c->peek(w->st[k], &x, 0, &b) != ra || !same(a, b))
                failed(w, k, "a value as the newest voice has it");
    }
    for (i = 1; i < 8; i++) {
        float a = -7, b;
        const int ra = KD(0)->c->peek(w->st[0], &x, i, &a);
        for (k = 1; k < NS; k++)
            if (b = -7, KD(k)->c->peek(w->st[k], &x, i, &b) != ra || !same(a, b))
                failed(w, k, i == 5 ? "the LFO's phase" : "the envelope a picture shows");
    }
    for (i = all ? 0 : pick(w, 128); i < 128; i += all ? 1 : 64) {
        const int ra = KD(0)->held(w->st[0], i);
        for (k = 1; k < NS; k++)
            if (KD(k)->held(w->st[k], i) != ra)
                failed(w, k, "whether a key is held");
    }
}
static void block(world *w, sums *q)
{
    static const int ODD[] = { 1, 3, 7, 15, 16, 17, 31, 32, 33, 37, 63, 64, 65, 100, 127, 128 };
    static float in[2][MOST], buf[NSET][2][MOST + 2 * GUARD + 4];
    float *o[NSET][2];
    int n, i, k, ch, ret[NSET];
    fd_inctx x;
    for (i = 0; i < EV_N; i++)
        if (chance(w, RATE[w->plan][i]))
            happens(w, i);
    for (i = 0; i < 3; i++)
        if (w->turn[i].left) {
            float *v = &VAL(w)[w->turn[i].id];
            *v += (w->turn[i].to - *v) / (float)w->turn[i].left--;
        }
    if (w->plan == PL_QUIET && w->again-- <= 0) {       /* played a while, then nothing for up to a second: past the quarter second it goes on for, and back */
        w->hush = !w->hush, w->again = w->hush ? 40 + pick(w, 300) : 20 + pick(w, 60);
        if (w->hush)
            all_off(w);
    }
    if (!pick(w, 4)) {                                  /* the engine hands its values over in one of two places (dsp.c ctx_of) */
        memcpy(w->v[!w->vi], VAL(w), sizeof w->v[0]);
        for (i = 0; i < FD_NINSTV; i++)
            VAL(w)[i] = NAN;
        w->vi = !w->vi;
    }
    for (i = 1; i < FD_NEACH; i++)
        w->row[i].st[0] = w->row[i].st[1], w->row[i].st[1] += fabsf(w->to[i] - w->row[i].st[1]) < 0.01f || w->to[i] > 100 || w->to[i] < -100 ? w->to[i] - w->row[i].st[1] : (w->to[i] - w->row[i].st[1]) * 0.2f;
    n = w->hush ? 128 : w->how == 0 ? 32 : w->how == 1 ? 128 : w->how == 2 ? 1 + pick(w, 128) : w->how == 3 ? w->steady : w->how == 4 ? ODD[pick(w, 16)] : 1 + pick(w, 24);
    for (i = 0, k = pick(w, 6); i < n; i++)             /* what is there already is added to */
        in[0][i] = k ? 0 : fr(w) - 0.5f, in[1][i] = k ? 0 : fr(w) - 0.5f;
    x = ctx(w);
    ch = pick(w, 4);
    EACHK(k) {
        for (i = 0; i < 2; i++) {
            float *b = buf[k][i];
            int j;
            for (j = 0; j < GUARD + 4; j++)
                b[j] = 7777, b[GUARD + ch + n + (j < GUARD ? j : 0)] = 7777;
            o[k][i] = b + GUARD + ch, memcpy(o[k][i], in[i], sizeof(float) * (size_t)n);
        }
        hear(w), ret[k] = KD(k)->c->render(w->st[k], &x, o[k][0], o[k][1], n);
    }
    for (i = 0; i < n; i++)
        if (!w->nan && (!(fabsf(o[0][0][i]) < 1e30f) || !(fabsf(o[0][1][i]) < 1e30f))) {
            w->nan = 1;
            SAY("from here on the old one gives no number");
        }
    for (k = 1; k < NS; k++) {
        for (i = 0; i < 2; i++) {
            int j, p = o[k][i][n] != 7777;
            for (j = 0; j < GUARD; j++)
                p |= buf[k][i][j] != 7777 || o[k][i][n + j] != 7777;
            if (p)
                failed(w, k, "it wrote where it was not asked to");
            if (g_db)
                for (j = 0; j < n; j++)
                    w->d2[k] += (double)(o[k][i][j] - o[0][i][j]) * (o[k][i][j] - o[0][i][j]);
            else if (memcmp(o[k][i], o[0][i], sizeof(float) * (size_t)n))
                for (j = 0; j < n; j++)
                    if (!same(o[k][i][j], o[0][i][j])) {
                        char s[160];
                        snprintf(s, sizeof s, "frame %d of %d, %s: %08x (%.9g), was %08x (%.9g), %.0f dB under it", j, n, i ? "right" : "left", fbits(o[k][i][j]), (double)o[k][i][j], fbits(o[0][i][j]),
                                 (double)o[0][i][j], -20 * log10(fabs((double)o[k][i][j] - o[0][i][j]) / (fabs((double)o[0][i][j]) + 1e-30) + 1e-30));
                        failed(w, k, s);
                        break;
                    }
        }
        w->vd[k] += ret[k] != ret[0];
        if (ret[k] != ret[0] && !g_db)
            failed(w, k, "how many voices are left");
    }
    if (g_db && w->blocks % 32 == 0)
        SAY("the difference so far: %.1f dB, %.1f, %.1f", db(w->d2[1], w->s2), db(w->d2[2], w->s2), db(w->d2[3], w->s2));
    if (g_db)
        for (i = 0; i < n; i++)
            w->s2 += (double)(o[0][0][i] - in[0][i]) * (o[0][0][i] - in[0][i]) + (double)(o[0][1][i] - in[1][i]) * (o[0][1][i] - in[1][i]);
    else
        answers(w);
    w->at += n, w->blocks++, q->len[n]++, q->with[ret[0] < 0 || ret[0] > 6 ? 0 : ret[0]]++;
}

static int g_from, g_to, g_jobs = 1;
static float *g_lev;                                    /* the difference of each life from g_from on, NSET of them, in dB */
static void live(int life, sums *q)                     /* every fourth is two at once, block by block in turns: what one leaves lying about must not reach the other */
{
    world *w[2] = { born(life, 0), life % 4 == 3 ? born(life, 1) : 0 };
    int s, k;
    if (g_say)
        printf("life %d: %s\n", life, PLAN[w[0]->plan]);
    flush_to_zero(w[0]->ftz);
    while (w[0]->at < w[0]->end || (w[1] && w[1]->at < w[1]->end))
        for (s = 0; s < 2; s++)
            if (w[s] && w[s]->at < w[s]->end)
                block(w[s], q);
    for (s = 0; s < 2; s++)
        if (w[s]) {
            all_off(w[s]);
            for (k = 0; k < 20; k++)
                block(w[s], q);
        }
    flush_to_zero(0);
    for (s = 0; s < 2; s++)
        if (w[s]) {
            world *const u = w[s];
            state_edges(u);
            if (u->nan && !u->wild)
                printf("FAIL  life %d (%s): the old JUNE gave no number\n", life, PLAN[u->plan]), q->bad++;
            q->frames += u->at, q->blocks += u->blocks, q->nan += u->nan, q->top = u->top > q->top ? u->top : q->top, q->s2 += u->wild ? 0 : u->s2;
            for (k = 1; k < NS; k++) {
                q->bad += u->bad[k] > 0, q->vd[k] += u->vd[k], q->d2[k] += u->wild ? 0 : u->d2[k];
                if (!s)
                    g_lev[(life - g_from) * NSET + k] = u->nan ? -999 : (float)db(u->d2[k], u->s2);
            }
            for (k = 1; k < NS && !u->bad[k]; k++)
                ;
            q->of[u->plan] += k < NS;
            dies(u);
        }
}

/* n jobs done, each in a process of its own: what one leaves behind in the engine never reaches the next, and a crash is one failure and not the end. In a browser's
 * engine there is one process: one after another. Returns how many did not come to their end */
static int apart(int n, void (*job)(int))
{
    int i, bad = 0;
#ifdef __EMSCRIPTEN__
    for (i = 0; i < n; i++)
        job(i);
#else
    fflush(stdout);
    for (i = 0; i < n; i++) {
        const pid_t p = fork();
        if (p < 0)
            bad++;
        if (!p)
            job(i), fflush(stdout), _exit(0);
    }
    for (i = 0; i < n; i++) {
        int st = 0;
        if (wait(&st) < 0 || !WIFEXITED(st) || WEXITSTATUS(st))
            bad++;
    }
    if (bad)
        printf("FAIL  %d of %d processes did not come to their end\n", bad, n);
#endif
    return bad;
}
static void *shared(size_t n)                           /* room, all zeros, that those processes write into and this one reads */
{
#ifdef __EMSCRIPTEN__
    void *p = calloc(1, n);
#else
    void *p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    p = p == MAP_FAILED ? 0 : p;
#endif
    if (!p)
        exit(2);
    return p;
}
static sums *g_part;
static void lives_of(int j)
{
    int i;
    for (i = g_from + j; i < g_to; i += g_jobs)
        live(i, &g_part[j]);
}
static void all_lives(int from, int to, sums *q)
{
    int j, k;
    g_lev = shared(sizeof(float) * NSET * (size_t)(to - from + 1)), g_from = from, g_to = to, g_jobs = g_jobs > to - from ? to - from : g_jobs, g_jobs = g_jobs < 1 ? 1 : g_jobs, g_part = shared(sizeof(sums) * (size_t)g_jobs);
    if (g_jobs > 1)
        q->bad += apart(g_jobs, lives_of);
    else
        lives_of(0);
    for (j = 0; j < g_jobs; j++) {
        const sums *p = &g_part[j];
        q->frames += p->frames, q->blocks += p->blocks, q->bad += p->bad, q->nan += p->nan, q->top = p->top > q->top ? p->top : q->top, q->s2 += p->s2;
        for (k = 0; k < NSET; k++)
            q->d2[k] += p->d2[k], q->vd[k] += p->vd[k];
        for (k = 0; k < 7; k++)
            q->with[k] += p->with[k];
        for (k = 0; k <= MOST; k++)
            q->len[k] += p->len[k];
        for (k = 0; k < PL_N; k++)
            q->of[k] += p->of[k];
    }
}

/* ------------------------------------------------------------------ through the whole engine
 * The engine's JUNE here is this one: it stands for whichever is asked for, or for all of them side by side, each given what the engine gives */
#define ROOM 32768                                      /* the most a JUNE's state may take: the engine's own pools want one size */
static int g_as = -1;                                   /* which of SET plays; -1: all, compared, and the old one is heard */
typedef struct { long on, slide, off, lock, run, most, bad; double s2, d2[NSET]; float out[]; } heard;
static heard *g_h;                                      /* what went on in the song, and what the master gave */
#define g_g (*g_h)
#define PART(st, k) ((void *)((char *)(st) + (size_t)(g_as < 0 ? (k) : 0) * ROOM))
#define EACHP(k) for (k = g_as < 0 ? 0 : g_as; k < (g_as < 0 ? NS : g_as + 1); k++)
static void pr_bad(const char *what, int k)
{
    if (!g_g.bad++)
        printf("FAIL  in the engine: %s is not %s: %s\n", KD(k)->name, KD(0)->name, what);
}
static void pr_on(void *st, const fd_inctx *x, const fd_noteon *q)
{
    int k;
    g_g.on++, g_g.slide += q->slide != 0;
    EACHP(k) KD(k)->c->note_on(PART(st, k), x, q);
}
static void pr_off(void *st, const fd_inctx *x, int pitch)
{
    int k;
    g_g.off++;
    EACHP(k) KD(k)->c->note_off(PART(st, k), x, pitch);
}
static void pr_all_off(void *st)
{
    int k;
    EACHP(k) KD(k)->c->all_off(PART(st, k));
}
static void pr_lock(void *st, uint32_t m, const float *lv)
{
    const int n0 = md_lkn;
    int k, n = 0;
    g_g.lock++;
    EACHP(k) {
        md_lkn = n0, KD(k)->c->lock(PART(st, k), m, lv);
        if (g_as >= 0 || !k)
            n = md_lkn;
        else if (md_lkn != n && !g_db)
            pr_bad("a lock found another number of voices", k);
    }
    md_lkn = n;
}
static int pr_run(void *st, const fd_inctx *x, float *l, float *r, int n)
{
    static float o[NSET][2][256];
    int k, i, ret[NSET] = { 0 };
    g_g.run++;
    if (g_as >= 0)
        return KD(g_as)->c->render(st, x, l, r, n);
    EACHP(k) {
        memcpy(o[k][0], l, sizeof(float) * (size_t)n), memcpy(o[k][1], r, sizeof(float) * (size_t)n);
        ret[k] = KD(k)->c->render(PART(st, k), x, o[k][0], o[k][1], n);
        for (i = 0; i < n && g_db; i++)
            g_g.d2[k] += (double)(o[k][0][i] - o[0][0][i]) * (o[k][0][i] - o[0][0][i]) + (double)(o[k][1][i] - o[0][1][i]) * (o[k][1][i] - o[0][1][i]);
        if (k && !g_db && (memcmp(o[k][0], o[0][0], sizeof(float) * (size_t)n) || memcmp(o[k][1], o[0][1], sizeof(float) * (size_t)n)))
            pr_bad("its sound", k);
        if (k && !g_db && ret[k] != ret[0])
            pr_bad("how many voices are left", k);
        for (i = 1; i < 6 && k && !g_db; i++) {
            float a = 0, b = 0;
            if (KD(0)->c->peek(PART(st, 0), x, i, &a) != KD(k)->c->peek(PART(st, k), x, i, &b) || !same(a, b))
                pr_bad("what a picture shows", k);
        }
    }
    for (i = 0; i < n; i++)
        g_g.s2 += (double)o[0][0][i] * o[0][0][i] + (double)o[0][1][i] * o[0][1][i];
    g_g.most = ret[0] > g_g.most ? ret[0] : g_g.most;
    memcpy(l, o[0][0], sizeof(float) * (size_t)n), memcpy(r, o[0][1], sizeof(float) * (size_t)n);
    return ret[0];
}
static int pr_peek(const void *st, const fd_inctx *x, int what, float *out) { return KD(g_as < 0 ? 0 : g_as)->c->peek(st, x, what, out); }
const fd_inclass E_JUNE = { DT_JUNE, NSET * ROOM, pr_on, pr_off, pr_all_off, pr_run, pr_lock, pr_peek, 0 };
void ju_bind(void *st, int t)
{
    int k;
    EACHP(k) KD(k)->bind(PART(st, k), t);
}
int ju_held(const void *st, int key)
{
    const int a = KD(g_as < 0 ? 0 : g_as)->held(st, key);
    int k;
    EACHP(k)
        if (KD(k)->held(PART(st, k), key) != a && !g_db)
            pr_bad("whether a key is held", k);
    return a;
}
int ju_preset_n(void) { return KD(1)->pn(); }
const char *ju_preset_name(int i) { return KD(1)->pname(i); }
void ju_preset(int i, float *v) { KD(1)->pre(i, v); }

#define SONGS 4                                         /* seconds of a song */
#define TRACKS 4
#define NOUT (FD_SR * SONGS / 128)
static uint32_t song_begins(world *w, int song)         /* tracks of JUNE and what a song does with them: chords TO NEXT, slides, bends, locks, lanes, modulators, a mapped hand */
{
    int t, s, c, i;
    memset(w, 0, sizeof *w), w->rng = (uint32_t)g_seed * 7919u + (uint32_t)song * 104729u + 1;
    for (i = 0; i < 8; i++)
        rnd(w);
    w_init(), w_new(), w_master(0.3f), w_bpm((float)(90 + pick(w, 90)));
    for (t = 0; t < TRACKS; t++) {
        K(FC_TRACK_TYPE, t, -1, -1, TY_SYNTH, 0, 0, 0), w_engine(t, EN_JUNE, (song * TRACKS + t) % 15);
        w_set(t, DV_SOUND, JU_ASSIGN, (float)(t % 3)), w_set(t, DV_SOUND, JU_PORTA, t % 2 ? 0.3f : 0);
        for (c = 0; c < 2; c++)
            for (s = 0; s < 16; s += 1 + pick(w, 4)) {
                const int root = 36 + pick(w, 36);
                for (i = pick(w, 5); i >= 0; i--)
                    K(FC_NOTE_PUT, t, c, -1, s, root + 4 * i, 1 + pick(w, 127), (float)(6 + pick(w, 90)));
                if (!pick(w, 3)) K(FC_NOTE_SHAPE, t, c, -1, s, -1, NB_NEXT, 1);
                else if (!pick(w, 2)) K(FC_NOTE_SHAPE, t, c, -1, s, -1, pick(w, 2) ? NB_START : NB_END, (float)(pick(w, 24) - 12)), K(FC_NOTE_SHAPE, t, c, -1, s, -1, NB_PRESS1, (float)pick(w, 100));
                if (!pick(w, 4)) w_trig(t, c, s, 5, 1);
                if (!pick(w, 2)) i = pick(w, JU_NP), w_lock(t, c, s, i, value(w, i));
            }
        K(FC_LANE_MODE, t, 0, DV_SOUND, JU_FREQ, 3, (int)P.t[t].id_src, 0);
        K(FC_MAP, t, -1, -1, JU_RES, 1 + 16 * 3, (int)P.t[t].id_src, 0.5f), K(FC_MAP, t, -1, -1, JU_SUB, 1 + 16 * 2, (int)P.t[t].id_src, 0.6f), K(FC_MAP, t, -1, -1, JU_PWM, 0, (int)P.t[t].id_src, 0.4f);
        K(FC_MOD, t, -1, -1, 1, -1, 1, 0), K(FC_MAP, t, -1, -1, JU_FREQ, 3, (int)P.t[t].id_src, 0.3f);
    }
    w_play(1), w_scene(0);
    return 0;
}
static void song_goes_on(world *w)                      /* before each block, now and then: what hands do (no undo: its steps outlive w_init, so a song played again would not be the same song) */
{
    const int t = pick(w, TRACKS), key = 40 + pick(w, 40);
    int i;
    switch (pick(w, 90)) {
    case 0: case 1: case 2: K(FC_PAD, t, -1, -1, w->key[t] = key, 1 + pick(w, 127), 0, 0); break;
    case 3: case 4: case 5: if (w->key[t]) K(FC_PAD, t, -1, -1, w->key[t], 0, 0, 0); break;
    case 6: case 7: case 8: K(FC_EXPR, t, -1, -1, 1 + pick(w, 3), 0, 0, pick(w, 4) ? fr(w) : 0.5f); break;
    case 9: case 10: case 11: i = pick(w, JU_NP), w_set(t, DV_SOUND, i, value(w, i)); break;
    case 12: K(FC_LAUNCH, t, pick(w, 2), -1, pick(w, 2), 0, 0, 0); break;
    case 13: if (!pick(w, 5)) w_engine(t, EN_JUNE, pick(w, 15)); break;
    case 14: if (!pick(w, 4)) K(FC_TRACK_MUTE, t, -1, -1, pick(w, 2), 0, 0, 0); break;
    case 15: if (!pick(w, 6)) w_play(0); break;
    case 16: w_play(1); break;
    }
}
#ifdef __EMSCRIPTEN__
#define HOW "side by side"
#else
#define HOW "each by itself and all side by side"
#endif
static heard *g_pass[NSET];
static int g_song;
static void pass(int k)                                 /* the song by one of them; the last pass, or a browser's only one: with all side by side, each compared at every call */
{
    static world W;
    long b;
    g_h = g_pass[k], g_as = k < NS && !g_db ? k : -1;
#ifdef __EMSCRIPTEN__
    g_as = -1;
#endif
    song_begins(&W, g_song);
    for (b = 0; b < NOUT; b++) {
        const float *o;
        const int m = pick(&W, 6) ? 128 : 1 + pick(&W, 128);
        song_goes_on(&W);
        o = w_render(m), memcpy(&g_g.out[b * 256], o, sizeof(float) * (size_t)m), memcpy(&g_g.out[b * 256 + 128], o + 128, sizeof(float) * (size_t)m);
    }
}
static int songs(int n, heard *all)
{
    const size_t room = sizeof(heard) + sizeof(float) * NOUT * 256;
#ifdef __EMSCRIPTEN__
    const int np = 1;
#else
    const int np = g_db ? 1 : NS + 1;
#endif
    int s, k, bad = 0;
    long i;
    EACHK(k)
        if (KD(k)->c->state_size > ROOM)
            return printf("FAIL  %s's state is %u bytes: more than this check has room for (ROOM)\n", KD(k)->name, KD(k)->c->state_size), 1;
    for (k = 0; k < np; k++)
        g_pass[k] = shared(room);
    for (s = 0; s < n; s++) {
        for (k = 0; k < np; k++)
            memset(g_pass[k], 0, room);
        g_song = s, bad += apart(np, pass);
        for (k = 1; k < np; k++)
            for (i = 0; i < NOUT * 256; i++)
                if (!same(g_pass[k]->out[i], g_pass[0]->out[i])) {
                    printf("FAIL  song %d of seed %d: with %s the master is not what it is with %s, from %.2f s\n", s, g_seed, k < NS ? KD(k)->name : "all side by side", KD(0)->name, (double)(i / 256) * 128 / FD_SR);
                    bad++;
                    break;
                }
        {
            const heard *h = g_pass[np - 1];
            all->on += h->on, all->slide += h->slide, all->lock += h->lock, all->run += h->run, all->most = h->most > all->most ? h->most : all->most, all->s2 += h->s2, bad += h->bad > 0;
            for (k = 0; k < NSET; k++)
                all->d2[k] += h->d2[k];
        }
    }
    return bad;
}
static int presets(void)                                /* .. and the presets it says it has */
{
    int k, i, j, bad = 0;
    for (k = 1; k < NS; k++)
        for (i = -3; i < 40; i++) {
            float a[JU_NP], b[JU_NP];
            KD(0)->pre(i, a), KD(k)->pre(i, b);
            bad += strcmp(KD(0)->pname(i), KD(k)->pname(i)) != 0 || KD(0)->pn() != KD(k)->pn();
            for (j = 0; j < JU_NP; j++)
                bad += !same(a[j], b[j]);
        }
    return printf("%s the presets, their names and their values\n", bad ? "FAIL" : "ok  "), bad > 0;
}

/* ------------------------------------------------------------------ what it costs */
static double now_us(void)
{
    struct timespec t;
#ifdef __APPLE__
    clock_gettime(CLOCK_UPTIME_RAW, &t);                /* (its CLOCK_MONOTONIC counts whole microseconds) */
#else
    clock_gettime(CLOCK_MONOTONIC, &t);
#endif
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}
static int cmpf(const void *a, const void *b) { return *(const float *)a < *(const float *)b ? -1 : *(const float *)a > *(const float *)b; }
enum { TM_PLAIN, TM_CHORUS, TM_GLIDE, TM_WAVES, TM_MOVING, TM_N };
static const char *const TIMED[TM_N] = { "plain", "chorus", "gliding", "all waves", "moving" };
/* one block of the script, for one of them: the engine hands a block over in four calls of 32 frames (seq.c CHUNK), and so is it here. What happens in block b is
 * the same each time it is asked for. Returns what the four calls took */
static double timed(const kind *q, void *st, int sort, int notes, int b, float *v, fd_each *row)
{
    static const int KEY[6] = { 48, 52, 55, 59, 62, 64 };
    static float l[128], r[128], lv[FD_NINSTV];
    const fd_inctx x = { FD_SR, 120, 0, v, { 0, 0 }, 0, 0, 0, REST, REST };
    double t0, us = 0;
    int i, j;
    if (b == 0) {
        KIND[K_OLDS].pre(0, v), v[JU_S] = 0.9f;
        if (sort == TM_PLAIN || sort == TM_GLIDE) v[JU_PULSE] = 0, v[JU_CHORUS] = JU_CH_OFF, v[JU_HISS] = 0;
        if (sort == TM_GLIDE) v[JU_PORTA] = 0.8f;
        if (sort == TM_WAVES || sort == TM_MOVING)
            v[JU_SUB] = 1, v[JU_NOISE] = 0.5f, v[JU_PWMBY] = JU_BY_LFO, v[JU_PWM] = 0.6f, v[JU_RES] = 0.6f, v[JU_FLFO] = 0.2f, v[JU_FENV] = 0.6f, v[JU_DLFO] = 0.2f, v[JU_CHORUS] = JU_CH_BOTH, v[JU_KEY] = 0.5f;
        memset(st, 0, q->c->state_size), q->bind(st, 1), memset(row, 0, sizeof(fd_each) * FD_NEACH);
    }
    md_ch = row, md_out(1, 1, 0.5f, 0, 0, 0);
    for (j = 0; j < 4; j++) {
        for (i = 0; i < notes; i++) {
            const int k0 = KEY[i] + (sort == TM_GLIDE ? (b / 40 % 3) * 5 : 0), k1 = KEY[i] + (sort == TM_GLIDE ? ((b / 40 + 2) % 3) * 5 : 0);
            const fd_noteon on = { k0, 100, sort == TM_GLIDE && b > 0, 0, lv, 0, 1 + i };
            if (j == 0 && (b == 0 || (sort == TM_GLIDE && b % 40 == 0) || (sort == TM_MOVING && (b + i * 5) % 30 == 0))) {
                if (sort == TM_MOVING && b)
                    q->c->note_off(st, &x, k0);
                q->c->note_on(st, &x, &on);
                if (sort == TM_GLIDE && b)
                    q->c->note_off(st, &x, k1);
            }
            if (sort == TM_GLIDE || sort == TM_MOVING)
                row[1 + i].st[0] = row[1 + i].st[1], row[1 + i].st[1] = 0.02f * (float)((b * 4 + j + i * 9) % 100);
        }
        if (sort == TM_MOVING) {                        /* every knob on its way, and a lock on every voice */
            for (i = 0; i < JU_NP; i++)
                if (PAR[i].kind == K_CONT && i != JU_A && i != JU_S && i != JU_PORTA)
                    v[i] += 0.001f * (float)((b * 4 + j) % 200 < 100 ? 1 : -1), v[i] = v[i] < 0 ? 0 : v[i] > 1 ? 1 : v[i];
            if (b % 8 == 1 && j == 0)
                lv[JU_FREQ] = 0.5f + 0.02f * (float)(b % 16), lv[JU_RES] = 0.4f, lv[JU_PWM] = 0.3f, q->c->lock(st, 1u << JU_FREQ | 1u << JU_RES | 1u << JU_PWM, lv);
        }
        t0 = now_us();
        q->c->render(st, &x, l + 32 * j, r + 32 * j, 32);
        us += now_us() - t0;
    }
    for (i = 0; i < 128; i++)
        l[i] = r[i] = 0;
    return us;
}
static int timing(const int *set, int blocks, int repeats)
{
    enum { WARM = 30 };
    static fd_each row[3][FD_NEACH];
    static float v[3][FD_NINSTV];
    void *st[3];
    float *best[3];
    double clock = 1e9, all[3] = { 0 };
    int s, h, b, k, r;
    for (k = 0; k < 3; k++)
        st[k] = calloc(1, ROOM), best[k] = malloc(sizeof(float) * (size_t)(blocks + WARM));
    for (r = 0; r < 2000; r++) {                        /* what looking at the clock costs is taken off */
        const double t0 = now_us(), d = now_us() - t0;
        clock = d < clock ? d : clock;
    }
    printf("a block of 128 frames in microseconds (it lasts %.0f), in four calls as the engine makes; %d blocks, each the best of %d times; looking at the clock, %.2f a call, taken off\n", 128e6 / FD_SR, blocks, repeats, clock);
    printf("%-10s %5s  %27s  %27s  %27s   %s\n", "", "notes", KIND[set[0]].name, KIND[set[1]].name, KIND[set[2]].name, "of the old one's");
    printf("%-10s %5s  %8s %8s %9s  %8s %8s %9s  %8s %8s %9s   %6s %6s %6s\n", "", "", "mean", "99th", "worst", "mean", "99th", "worst", "mean", "99th", "worst", "mean", "worst", "plain");
    for (s = 0; s < TM_N; s++)
        for (h = 0; h <= 6; h++) {
            double m[3] = { 0 };
            for (k = 0; k < 3; k++)
                for (b = 0; b < blocks + WARM; b++)
                    best[k][b] = 1e9f;
            for (r = 0; r < repeats; r++)
                for (b = 0; b < blocks + WARM; b++) {
                    int j;
                    for (j = 0; j < 3; j++) {           /* in turns: old, new, plain, then plain, new, old, and each goes first */
                        const int a = (b / 2 + r + (b & 1 ? 2 - j : j)) % 3;
                        const double us = timed(&KIND[set[a]], st[a], s, h, b, v[a], row[a]) - 4 * clock;
                        if (us < (double)best[a][b])
                            best[a][b] = us < 0 ? 0 : (float)us;
                    }
                }
            printf("%-10s %5d", h ? "" : TIMED[s], h);
            for (k = 0; k < 3; k++) {
                for (b = 0; b < blocks; b++)
                    m[k] += (double)best[k][WARM + b] / blocks;
                qsort(best[k] + WARM, (size_t)blocks, sizeof(float), cmpf);
                printf("  %8.2f %8.2f %9.2f", m[k], (double)best[k][WARM + blocks * 99 / 100], (double)best[k][WARM + blocks - 1]);
                all[k] += h ? m[k] : 0;
            }
            printf("   %6.3f %6.3f %6.3f\n", m[1] / m[0], (double)best[1][WARM + blocks - 1] / (double)best[0][WARM + blocks - 1], m[2] / m[0]);
            fflush(stdout);
        }
    printf("one to six notes together: %s %.3f of the old one's, %s %.3f\n", KIND[set[1]].name, all[1] / all[0], KIND[set[2]].name, all[2] / all[0]);
    for (k = 0; k < 3; k++)
        free(st[k]), free(best[k]);
    return 0;
}

int main(int argc, char **argv)
{
    int i, k, lives = 135, nsongs = 1, only = -1, tm = 0, strict = 0, blocks = 200, repeats = 12, core = -1, ftz = 0, bad = 0;
    sums *q = calloc(1, sizeof *q);
    heard *h = calloc(1, sizeof *h);
#ifndef __EMSCRIPTEN__
    g_jobs = (int)sysconf(_SC_NPROCESSORS_ONLN), g_jobs = g_jobs > 4 ? 4 : g_jobs;
#if defined(__linux__) && defined(__aarch64__)
    g_jobs = 1;                                         /* (the Move: an app of its own is on its cores) */
#endif
#endif
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *b = i + 1 < argc ? argv[i + 1] : "0";
        if (!strcmp(a, "--lives")) lives = atoi(b), i++;
        else if (!strcmp(a, "--songs")) nsongs = atoi(b), i++;
        else if (!strcmp(a, "--life")) only = atoi(b), i++;
        else if (!strcmp(a, "--blocks")) blocks = atoi(b), i++;
        else if (!strcmp(a, "--repeats")) repeats = atoi(b), i++;
        else if (!strcmp(a, "--core")) core = atoi(b), i++;
        else if (!strcmp(a, "--jobs")) g_jobs = atoi(b), i++;
        else if (!strcmp(a, "--db")) g_db = 1, SET = FUSED, NS = 4;
        else if (!strcmp(a, "--time")) tm = 1;
        else if (!strcmp(a, "--strict")) strict = 1;
        else if (!strcmp(a, "--ftz")) ftz = 1;
        else if (!strcmp(a, "-v")) g_say = 1;
        else if (a[0] >= '0' && a[0] <= '9') g_seed = atoi(a);
        else return printf("%s: not known. See the top of tools/junesame.c\n", a), 2;
    }
#ifdef __linux__
    if (core >= 0) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(core, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0)
            perror("fd-junesame: --core");
    }
#else
    (void)core;
#endif
    if (!q || !h)
        return 2;
    w_init();
    PAR = r_type(DT_JUNE)->dev->par;
    if (tm)
        return flush_to_zero(ftz), timing(strict ? STRICT : FUSED, blocks < 1 ? 1 : blocks, repeats < 1 ? 1 : repeats);
    all_lives(only < 0 ? 0 : only, only < 0 ? lives : only + 1, q);
    if (only < 0 && !g_db)
        bad += presets();
    if (g_db) {
        printf("how loud the difference is against the sound of the same life, in dB: of each sort the middle life and the worst (its number); then what is in range together\n%-28s", "");
        for (k = 1; k < NS; k++)
            printf("%26s", KD(k)->name);
        printf("\n");
        for (i = 0; i < PL_N; i++) {
            printf("%-28s", PLAN[i]);
            for (k = 1; k < NS; k++) {
                float *v = calloc((size_t)(g_to - g_from + 1), sizeof(float)), most = -1000;
                int n = 0, j, at = 0;
                for (j = g_from; v && j < g_to; j++)
                    if (j % PL_N == i) {
                        v[n++] = g_lev[(j - g_from) * NSET + k];
                        if (v[n - 1] > most)
                            most = v[n - 1], at = j;
                    }
                if (n)
                    qsort(v, (size_t)n, sizeof(float), cmpf);
                !n ? printf("%26s", "-") : most <= -999 ? printf("%26s", "the same") : printf("%9.1f %8.1f (%5d)", (double)v[n / 2], (double)most, at);
                free(v);
            }
            printf("\n");
        }
        printf("%-28s", "all of them");
        for (k = 1; k < NS; k++)
            db(q->d2[k], q->s2) <= -999 ? printf("%26s", "the same") : printf("%9.1f%17s", db(q->d2[k], q->s2), "");
        printf("\n%-28s", "blocks with other voices");
        for (k = 1; k < NS; k++)
            printf("%26d", q->vd[k]);
        printf("\n");
        if (nsongs && only < 0) {
            songs(nsongs, h);
            printf("%-28s", "in the engine");
            for (k = 1; k < NS; k++)
                db(h->d2[k], h->s2) <= -999 ? printf("%26s", "the same") : printf("%9.1f%17s", db(h->d2[k], h->s2), "");
            printf("\n(%s is the old one without fused multiply-adds against itself with them: what the compiler does by itself)\n", KD(3)->name);
        }
        return free(q), free(h), 0;
    }
    bad += q->bad;
    printf("%s JUNE is what it was, bit for bit: seed %d, %s%d, %ld blocks, %.1f s of sound; at most %d keys down; %s and %s\n", q->bad ? "FAIL" : "ok  ", g_seed, only < 0 ? "lives " : "life ", only < 0 ? lives : only, q->blocks,
           (double)q->frames / FD_SR, q->top, KD(1)->name, KD(2)->name);
    for (i = k = 0; i <= MOST; i++)
        k += q->len[i] > 0;
    printf("     voices sounding, 0 to 6, in so many blocks of a hundred:");
    for (i = 0; i < 7; i++)
        printf(" %.0f", 100.0 * (double)q->with[i] / (double)(q->blocks ? q->blocks : 1));
    printf("; blocks of %d different lengths from 1 to %d frames\n", k, MOST);
    for (i = k = 0; i < PL_N; i++)
        if (q->of[i])
            printf("%s %s %d", k++ ? "," : "     lives that failed, by their sort:", PLAN[i], q->of[i]);
    if (k)
        printf("%s\n", q->of[PL_WILD] ? ". (Out of range: values no knob, lock or project can give. Read what it says, but they are no song)" : "");
    if (q->nan)
        printf("     (%d of the lives out of range ended with no number in the old one: compared as such)\n", q->nan);
    if (only < 0 && nsongs) {
        const int s = songs(nsongs, h);
        printf("%s .. and through the whole engine: %d of %d seconds, %s: %ld notes struck, %ld slid, %ld locks, %ld calls, up to %ld voices\n", s ? "FAIL" : "ok  ", nsongs, SONGS, HOW, h->on,
               h->slide, h->lock, h->run, h->most);
        bad += s;
    }
    free(q), free(h);
    if (bad)
        printf("%d FAILED\n", bad);
    return bad > 0;
}
