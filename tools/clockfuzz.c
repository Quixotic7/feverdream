/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The clock against a simple reference (docs/M0-AUDIT.md 812): make clock-fuzz.
 *
 * From fixed seeds: two synths under STEP and a kit under LANES, each with up to three clips of any length, speed and direction, their notes nudged either way,
 * with ratchets, conditions, step functions, QUANTISE, STRUM and SWING, pads on lengths of their own, any FOLLOW and any LAUNCH AT; the clips laid on the
 * timeline end to end, with gaps, cut and entered part way, under a loop. Then things happen, most of them just before a line: launches, stops, scenes,
 * STOP ALL, a click on the ruler and a jump that waits, Play while it runs, From the top, stop and Play, back to the arrangement, a loop, another tempo, the
 * session written into the arrangement, a pad recorded by hand, a look ahead as BAD RECEPTION takes it.
 *
 * The reference is what a player would write down: which clip each track plays from when, how far into it (the commands and the timeline, a chunk of the clock
 * at a time), and from that, step by step, when each note belongs. Then every strike is held against it:
 *   lost      a note of a step that was played was not struck
 *   extra     a strike that belongs to no step, or a second one of the same (a note struck early whose step was then taken away by the hand is none: nobody
 *             could know)
 *   when      a note is struck where it is nudged to; an early one is struck on its step's line only where that step could not be known before
 *   look      what a look ahead told is what was then struck
 *   hanging   a note sounds longer than any of its track's, or on after the clock has stopped; one of a clip that gave way sounds on after that (815)
 *   arp       in every third seed an ARP stands before each of the three: it strikes no key that no clip holds down (815)
 *
 * `fd-clockfuzz n first`: n seeds from seed first. A seed that fails is played again with its steps taken out one at a time, while it fails, and shown. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scenes.h"

#define NSEED 25
#define NACT 26
#define NT 3                                            /* tracks 2 to 4: two synths, and a kit */
#define T0 1
#define NC 3
#define SLACK 24                                        /* more ticks than a chunk of the clock has at the fastest tempo */
#define FAR INT64_MAX

static uint32_t g_r;
static int pick(int n) { g_r ^= g_r << 13, g_r ^= g_r >> 17, g_r ^= g_r << 5; return (int)(g_r % (uint32_t)n); }
static int one(const int *v, int n) { return v[pick(n)]; }
#define ONE(...) one((const int[]){ __VA_ARGS__ }, (int)(sizeof((const int[]){ __VA_ARGS__ }) / sizeof(int)))

/* ------------------------------------------------------------------ the engine */
static int C(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
#define NON 60000
static struct { int64_t tick; uint8_t t, p, used; } ON[NON];
static int non;
static int64_t DOWN[3][128], UPTO[3][128];              /* the clips' keys: when each went down last, and when it is up again at the latest */
static void down(int t, int p, int64_t k);
static void tap(int t, int p, int v, int64_t k)
{
    (void)v;
    if (t >= T0 && t < T0 + NT)
        down(t - T0, p, k);
    if (non < NON && t >= T0 && t < T0 + NT)
        ON[non].tick = k, ON[non].t = (uint8_t)(t - T0), ON[non].p = (uint8_t)p, ON[non].used = 0, non++;
}

/* ------------------------------------------------------------------ what the reference knows of a clip */
static fd_clip *CL(int t, int c) { return &P.t[T0 + t].clip[c]; }
static int ticks(const fd_clip *c) { return FD_SPEED_TICKS[c->speed & 7] * (c->feel ? 4 : 3) / 3; }
static int start(const fd_clip *c) { return c->la * 16 + c->lo; }
static int dead(const fd_clip *c, int s) { return c->feel && s % 4 == 3; }
static int64_t loop_ticks(const fd_clip *c)
{
    int s, n = 0;
    for (s = 0; s < c->len; s++)
        n += !dead(c, start(c) + s);
    return (int64_t)(n ? n : 1) * ticks(c);
}
static int funcs(const fd_clip *c) { int s, n = 0; for (s = 0; s < c->len; s++) n += c->t[start(c) + s].func != FN_NONE; return n; }
/* a playhead walked by hand: the next step it comes to, and when */
typedef struct { int pos, dir, rep, reps, passed; uint32_t cyc; int64_t T; } head;
static void go(head *h, const fd_clip *c, int by, int pend)
{
    int guard = 5;
    h->pos += h->dir * by;
    do {
        if (h->pos >= c->len) {
            if (pend) h->dir = -1, h->pos = c->len > 1 ? c->len - 2 : 0;
            else h->pos %= c->len;
            h->cyc++;
        } else if (h->pos < 0) {
            if (pend) h->dir = 1, h->pos = c->len > 1 ? 1 : 0;
            else h->pos = (h->pos % c->len + c->len) % c->len;
            h->cyc++;
        }
    } while (guard-- && dead(c, start(c) + h->pos) && (h->pos += h->dir, 1));
}
static head begin(const fd_clip *c, int64_t at) { return (head){ c->dir == DIR_REV ? c->len - 1 : 0, c->dir == DIR_REV ? -1 : 1, 0, 0, 1, 0, at }; }
static int cond(int k, uint32_t cyc, int passed)
{
    int a, b, n = 1;
    switch (k) {
    case 0: case CD_NFILL: return 1;
    case CD_FILL: return 0;
    case CD_PRE: return passed;
    case CD_NPRE: return !passed;
    case CD_1ST: return cyc == 0;
    case CD_N1ST: return cyc != 0;
    }
    for (b = 2; b <= 8; b++)
        for (a = 1; a <= b; a++, n++)
            if (n == k)
                return (int)(cyc % (uint32_t)b) == a - 1;
    return 1;
}
static void settle(head *h, const fd_clip *c) { int g = 4; while (g-- && dead(c, start(c) + h->pos)) h->pos = (h->pos + 1) % c->len; }
static void on(head *h, const fd_clip *c)               /* .. and on from there */
{
    const int s = start(c) + h->pos, plays = cond(c->t[s].cond, h->cyc, h->passed), fn = c->t[s].func, amt = c->t[s].amt, mag = amt < 0 ? -amt : amt, pend = c->dir == DIR_PEND, was = h->pos;
    h->passed = plays, h->T += ticks(c);
    if (h->rep > 0) { h->rep--, h->reps++; return; }
    if (h->reps > 0 || !plays || fn == FN_NONE) { h->reps = 0, go(h, c, 1, pend); return; }
    switch (fn) {
    case FN_RESTART: h->pos = 0, h->cyc++; break;
    case FN_REVERSE: h->dir = -1, go(h, c, 1, pend); break;
    case FN_FLIP: h->dir = -h->dir, go(h, c, 1, pend); break;
    case FN_JUMP: h->pos = ((mag ? mag : 1) - 1) % c->len; if (h->pos == was) h->pos = 0; break;
    case FN_REPEAT: h->rep = (mag ? mag : 1) - 1, h->reps = 1; break;
    default: go(h, c, 1, pend); break;
    }
    if ((fn == FN_RESTART || fn == FN_JUMP) && h->pos == was && c->len > 1)
        go(h, c, 1, pend);
    settle(h, c);
}

/* ------------------------------------------------------------------ which clip plays from when */
typedef struct { int clip, luck; int64_t at, off, end; } seg;     /* luck: a FOLLOW's dice chose it */
#define NSEG 6000
static seg SG[NT][NSEG];
static int nsg[NT];
static struct { int clip, q; int64_t t0, qt, qo; int luck; } H[NT];
static int64_t OVER[NT];                                /* a clip gave way in this chunk: when, -1 none */
static int g_play, g_fol, g_apos, g_jpos, g_arec;
static int64_t g_org, g_next, g_jat;
#define NCMD 400
static int64_t CMD[NCMD], CUT[NCMD];                    /* when the hand did something to the clock; when all that waited was thrown away */
static int ncmd, ncut;
static int hand_in(int64_t a, int64_t b) { int i; for (i = 0; i < ncmd; i++) if (CMD[i] > a && CMD[i] <= b) return 1; return 0; }

static void end_seg(int t, int64_t at) { if (nsg[t] && SG[t][nsg[t] - 1].end == FAR) SG[t][nsg[t] - 1].end = at; }
static void begin_seg(int t, int clip, int64_t at, int64_t off, int luck)
{
    end_seg(t, at);
    H[t].clip = clip, H[t].t0 = at, H[t].q = -1, H[t].qo = 0, H[t].luck = 0;
    if (clip >= 0 && nsg[t] < NSEG)
        SG[t][nsg[t]++] = (seg){ clip, luck, at, off, FAR };
}
static const fd_arr *item(int t, int pos)
{
    const fd_tline *k = &P.t[T0 + t].tl;
    int i;
    for (i = 0; i < k->na; i++)
        if (pos >= (int)k->arr[i].at && pos < (int)k->arr[i].at + k->arr[i].len)
            return &k->arr[i];
    return 0;
}
static int64_t into(const fd_arr *i, int pos) { return i ? (int64_t)(pos - (int)i->at + i->off) * FD_STEP : 0; }
static void line(int64_t at, int force)                 /* the timeline comes to a sixteenth */
{
    int t;
    for (t = 0; t < NT; t++) {
        const fd_arr *i = item(t, g_apos);
        const int want = i ? i->clip : -1;
        if (!(g_fol >> t & 1) || (want < 0 && H[t].clip < 0 && H[t].q == -1))
            continue;
        if (force || want != H[t].clip || (i && (int)i->at == g_apos))
            H[t].q = want < 0 ? -2 : want, H[t].qt = at, H[t].qo = into(i, g_apos), H[t].luck = 0;
    }
}
static int64_t quant(int64_t now, int when)
{
    const int64_t b = when == LAT_BEAT ? FD_STEP * 4 : FD_BAR;
    return when == LAT_ONCE ? now : g_org + (now - g_org + b - 1) / b * b;
}
static void m_seek(int64_t now, int pos) { g_jat = -1, g_apos = pos; if (g_play) line(now, 1), g_next = now + FD_STEP; }
static void m_play(int64_t now)
{
    const int jump = g_jat >= 0;
    int t;
    g_org = now;
    if (g_jat >= 0)
        g_apos = g_jpos, g_jat = -1;
    for (t = 0; t < NT; t++) {
        const fd_arr *i = item(t, g_apos);
        if (H[t].q != -1 || (jump && (g_fol >> t & 1) && (i || H[t].clip >= 0)))      /* (with nothing that waits, what sounds goes on: 812) */
            OVER[t] = now;
        if (g_fol >> t & 1)
            H[t].clip = i ? i->clip : -1, H[t].q = -1, H[t].qo = into(i, g_apos);
        else
            H[t].clip = H[t].q == -1 ? H[t].clip : H[t].q == -2 ? -1 : H[t].q, H[t].qo = 0;
        begin_seg(t, H[t].clip, now, H[t].qo, 0);
    }
    g_next = now + FD_STEP, g_play = 1;
}
static void m_cut(int64_t now) { if (ncut < NCMD) CUT[ncut++] = now; }
static void m_waits(void) { int t; for (t = 0; t < NT; t++) if (!(g_fol >> t & 1) && H[t].q != -1) H[t].clip = H[t].q == -2 ? -1 : H[t].q, H[t].q = -1; }
static void m_stop(int64_t now)
{
    int t;
    if (g_jat >= 0)
        g_apos = g_jpos, g_jat = -1;
    m_cut(now), g_play = 0;
    for (t = 0; t < NT; t++)
        end_seg(t, now), H[t].clip = H[t].q == -1 ? H[t].clip : H[t].q == -2 ? -1 : H[t].q, H[t].q = -1;
}
static void m_top(int64_t now)
{
    int t;
    if (!g_play) {
        if (!g_arec)
            g_jat = -1, g_apos = P.loop_n ? (int)P.loop_a : 0;
        m_play(now);
        return;
    }
    m_cut(now), g_org = now;
    if (g_arec) {
        if (g_jat >= 0)
            m_seek(now, g_jpos);
        m_waits();
        for (t = 0; t < NT; t++) {
            const int q = H[t].q;
            const int64_t qt = H[t].qt, qo = H[t].qo;
            begin_seg(t, H[t].clip, now, 0, 0), H[t].q = q, H[t].qt = qt, H[t].qo = qo;
        }
        return;
    }
    m_waits(), m_seek(now, P.loop_n ? (int)P.loop_a : 0);
    for (t = 0; t < NT; t++)
        if (!(g_fol >> t & 1))
            begin_seg(t, H[t].clip, now, 0, 0);
}
static void m_launch(int64_t now, int t, int c, int when)
{
    if (!g_play) {
        H[t].clip = c, H[t].q = -1;
        return;
    }
    H[t].q = c < 0 ? -2 : c, H[t].qo = 0, H[t].qt = quant(now, when), H[t].luck = 0;
}
static int holds(int t, int k) { return CL(t, k)->used && CL(t, k)->nn; }
static void m_follow(int t, int64_t t1)
{
    const fd_clip *c;
    int k, n = 0, list[NC], me = -1, to, luck = 0;
    int64_t at;
    if ((g_fol >> t & 1) || H[t].clip < 0 || H[t].q != -1)
        return;
    c = CL(t, H[t].clip);
    if (c->fol == CF_NONE || (at = H[t].t0 + (c->after < 1 ? 1 : c->after) * loop_ticks(c)) >= t1)
        return;
    for (k = 0; k < NC; k++)
        if (holds(t, k))
            me = k == H[t].clip ? n : me, list[n++] = k;
    switch (c->fol) {
    case CF_STOP: to = -2; break;
    case CF_AGAIN: to = H[t].clip; break;
    case CF_NEXT: to = list[(me + 1) % n]; break;
    case CF_PREV: to = list[(me + n - 1) % n]; break;
    case CF_FIRST: to = list[0]; break;
    case CF_LAST: to = list[n - 1]; break;
    case CF_ANY: luck = n > 1, to = luck ? Q.tr[T0 + t].clip : list[0]; break;     /* (the dice are the engine's: what they said) */
    default:
        if (n < 2) { H[t].t0 = at; return; }
        luck = n > 2, to = luck ? Q.tr[T0 + t].clip : list[me == 0];
        break;
    }
    H[t].q = to, H[t].qt = at, H[t].qo = 0, H[t].luck = luck;
}
static void m_chunk(int64_t t1)                         /* the clock went on to t1 */
{
    int t;
    if (!g_play)
        return;
    if (g_jat >= 0 && g_jat < t1) {
        const int64_t at = g_jat;
        g_apos = g_jpos, g_jat = -1, line(at, 1), g_next = at + FD_STEP;
    }
    if (g_next < t1) {
        g_apos++;
        if (P.loop_n && g_apos == (int)(P.loop_a + P.loop_n))
            g_apos = (int)P.loop_a, line(g_next, 1);
        else
            line(g_next, 0);
        g_next += FD_STEP;
    }
    for (t = 0; t < NT; t++) {
        m_follow(t, t1);
        if (H[t].q != -1 && H[t].qt < t1)
            OVER[t] = H[t].qt, begin_seg(t, H[t].q == -2 ? -1 : H[t].q, H[t].qt, H[t].qo, H[t].luck);
    }
}

/* ------------------------------------------------------------------ what should have been struck */
typedef struct { int64_t lo, hi, before; uint8_t p, must; } want;     /* must 0: once at the most; before: .. and only while the hand had not taken it away (a command came after it, by then; -1: whether or not) */
#define NW 60000
static want W[NW];
static int nw;
static struct { int t, clip, pitch; int64_t when, skip; } REC[NACT];  /* a pad recorded: when, and the step's tick it was played for (-1: the one just gone) */
static int nrec;
static void put(int64_t lo, int64_t hi, int64_t T, int p, int must, int64_t before)
{
    int i;
    for (i = 0; i < ncut; i++)                          /* thrown away before its time, or perhaps so */
        if (CUT[i] > T && CUT[i] <= hi) {
            if (CUT[i] <= lo)
                return;
            must = 0;
        }
    if (nw < NW)
        W[nw++] = (want){ lo, hi, before, (uint8_t)p, (uint8_t)must };
}
/* the notes of a step at T. known: from when it is sure to come (its early notes are then struck early), -1: only on its line; sure 0: known only perhaps */
static void step(int t, int cl, int s, int64_t T, const head *h, int64_t known, int sure, int64_t before, int maybe)     /* (h 0: in any round) */
{
    const fd_clip *c = CL(t, cl);
    const int kit = P.t[T0 + t].type == TY_KIT, dur = ticks(c);
    int i, k, r;
    for (i = 0; i < c->nn; i++) {
        const fd_note *n = &c->n[i];
        const int early = n->micro < 0, ratch = kit ? NOTE_RATCH(n) : c->t[s].ratch < 1 ? 1 : c->t[s].ratch, gone = before != FAR;
        int64_t off = (int64_t)n->micro * FD_MICRO, lo, hi;
        int rank = 0, no = 0;
        if (n->step != s || (gone && !early) || (kit && m_lane_own(&P.t[T0 + t], c, n->pitch - 36)))
            continue;
        if (h && !cond(kit ? n->cond : c->t[s].cond, h->cyc, h->passed))
            continue;
        for (k = 0; k < nrec; k++)                      /* recorded by hand: not there before, and sounding already on the step it was played for */
            no |= REC[k].t == t && REC[k].clip == cl && REC[k].pitch == n->pitch && (T < REC[k].when || T == REC[k].skip);
        if (no)
            continue;
        for (k = 0; k < nrec; k++)
            maybe |= REC[k].t == t && REC[k].when == T;
        for (k = 0; k < c->nn; k++)
            rank += c->n[k].step == s && c->n[k].pitch < n->pitch;
        for (k = 0; k < c->nf; k++) {
            const int a = c->fn[k].amt;
            if (c->fn[k].kind == LF_QUANT) off = off * (100 - a) / 100;
            else if (c->fn[k].kind == LF_STRUM) off += (int64_t)rank * a * dur / 200;
            else if (c->fn[k].kind == LF_SWING && (s & 1)) off += (int64_t)a * dur / 300;
        }
        hi = T + off > T ? T + off : T, lo = T + off < T ? T - SLACK : T + off;
        if (early && known >= 0) {
            lo = T + off < known ? known - SLACK : T + off;
            if (sure)
                hi = T + off < known ? known : T + off;
        }
        for (r = 0; r < ratch; r++)
            put(lo + (int64_t)r * dur / ratch, hi + (int64_t)r * dur / ratch, T, n->pitch, !gone && !maybe, before);
    }
}
static void lanes(int t, const seg *g)                  /* the pads of a kit that go their own way: on their lines, never early */
{
    const fd_clip *c = CL(t, g->clip);
    int i, r;
    for (i = 0; i < c->nn; i++) {
        const fd_note *n = &c->n[i];
        const int l = n->pitch - 36, len = m_lane_len(c, l), st = FD_SPEED_TICKS[m_lane_speed(c, l)], dir = m_lane_dir(c, l), ratch = NOTE_RATCH(n);
        int pos = dir == DIR_REV ? len - 1 : 0, by = dir == DIR_REV ? -1 : 1, k;
        uint32_t cyc = 0;
        int64_t T;
        if (!m_lane_own(&P.t[T0 + t], c, l))
            continue;
        for (T = g->at - g->off; T < g->end && T < Q.tick; T += st) {
            if (T >= g->at && n->step == pos && cond(n->cond, cyc, 1)) {
                int64_t off = 0;
                for (k = 0; k < c->nf; k++)
                    off = c->fn[k].kind == LF_QUANT ? off * (100 - c->fn[k].amt) / 100 : off + (c->fn[k].kind == LF_SWING && (pos & 1) ? (int64_t)c->fn[k].amt * st / 300 : 0);
                for (r = 0; r < ratch; r++)
                    put(T + off + (int64_t)r * st / ratch - (off || r ? 0 : SLACK), T + off + (int64_t)r * st / ratch, T, n->pitch, g->end == FAR || T <= g->end - SLACK, FAR);
            }
            if (dir == DIR_PEND && len > 1) {
                pos += by;
                if (pos >= len) pos = len - 2, by = -1;
                else if (pos < 0) pos = 1, by = 1;
            } else
                pos = (pos + by + len) % len;
            cyc += pos == 0 || (dir == DIR_REV && pos == len - 1);
        }
    }
}
/* the early notes of a step that was to come in another round, by its clip's FOLLOW, a launch or a jump, before the hand took that away */
static void again(int t, const seg *g, int s, int64_t T, int64_t known)
{
    const fd_clip *c = CL(t, g->clip);
    head h = begin(c, T);
    const int64_t every = (c->after < 1 ? 1 : c->after) * loop_ticks(c);
    settle(&h, c);
    if (hand_in(known, T))
        step(t, g->clip, s, T, 0, known, 0, T, 1);
    else if (c->fol != CF_NONE && s == start(c) + h.pos && T > g->at && (T - g->at) % every == 0)
        step(t, g->clip, s, T, &h, known, 0, T, 1);
}
static void wants(int t)
{
    int j, was_s = -1, was_clip = -1, was_c = 0;        /* the step the clip before would have come to next, and since when that was known */
    int64_t was_T = -1, was_lo = 0;
    head was_h = { 0 };
    nw = 0;
    for (j = 0; j < nsg[t]; j++) {
        const seg *g = &SG[t][j];
        const fd_clip *c = CL(t, g->clip);
        head h = begin(c, g->at - g->off);
        int64_t lo;
        int s;
        settle(&h, c);
        while (h.T < g->at)
            on(&h, c);
        s = start(c) + h.pos;
        const int same = was_clip == g->clip && was_T == h.T && was_s == s;     /* (its clip comes to the step it was coming to) */
        lo = same ? was_lo : g->at;
        if (was_clip >= 0)                              /* what was struck early of a step that the hand then took away, or made another round of (PRE, where a clip is entered part way: a guess) */
            step(t, was_clip, was_s, was_T, &was_h, was_lo, 0, g->off && (c->t[s].cond == CD_PRE || c->t[s].cond == CD_NPRE) ? -1 : g->at, 1), again(t, &SG[t][j - 1], was_s, was_T, was_lo);
        for (; h.T < g->end && h.T < Q.tick; on(&h, c)) {
            s = start(c) + h.pos;
            if (h.T == g->at || (same && h.T == was_T)) {
                const int pre = g->off && (c->t[s].cond == CD_PRE || c->t[s].cond == CD_NPRE), sure = !g->luck && !hand_in(was_lo, h.T) && !(g->off && funcs(c)) && !pre, brief = g->end != FAR && h.T > g->end - SLACK;
                step(t, g->clip, s, h.T, &h, same ? was_lo : -1, sure, FAR, brief || (same && (pre || (!sure && (was_c != cond(c->t[s].cond, h.cyc, h.passed) || c->t[s].cond)))));
            } else
                again(t, g, s, h.T, lo), step(t, g->clip, s, h.T, &h, lo, !hand_in(lo, h.T), FAR, g->end != FAR && h.T > g->end - SLACK);     /* (a step in the last chunk before another clip comes is left out) */
            lo = h.T;
        }
        if (P.t[T0 + t].type == TY_KIT)
            lanes(t, g);
        was_clip = g->end == FAR ? -1 : g->clip, was_s = start(c) + h.pos, was_T = h.T, was_lo = lo, was_h = h, was_c = cond(c->t[was_s].cond, h.cyc, h.passed);
        if (was_clip >= 0 && (j + 1 == nsg[t] || SG[t][j + 1].at != g->end)) {     /* (it stopped there) */
            step(t, was_clip, was_s, was_T, &was_h, was_lo, 0, g->end, 1), again(t, g, was_s, was_T, was_lo);
            was_clip = -1;
        }
    }
}

/* ------------------------------------------------------------------ a run */
enum { A_LAUNCH, A_STOP, A_SCENE, A_STOPALL, A_SEEK, A_JUMP, A_PLAY, A_STOPPLAY, A_TOP, A_BACK, A_AT, A_LOOP, A_TEMPO, A_AREC, A_LOOK, A_PAD, A_REST, A_N };
static const char *const A_NAME[A_N] = { "LAUNCH", "LAUNCH -1 (stop)", "SCENE", "STOP_ALL", "ARR_SEEK", "ARR_SEEK that waits", "PLAY 1", "PLAY 0, and on", "PLAY 2 (from the top)", "ARR_BACK", "LAUNCH_AT",
    "ARR_LOOP", "TEMPO", "ARR_REC", "a look ahead", "a pad recorded", "nothing" };
typedef struct { uint8_t kind, how; int16_t x, t, c, a; } act;        /* first: how 0 x ticks go by, 1 to x ticks before the session's bar, 2 .. its beat, 3 .. the timeline's bar */
static struct { int t, n; int64_t now, until; rx_note e[64]; } LK[NACT];
static int nlk;
static struct { int t, p; int64_t off; } g_down;
static int g_mdown[NT][128], g_hang;
static int64_t g_since[NT][128];
static int g_long[NT];
static char g_why[400];
static int g_arp;                                       /* an ARP stands before each track */
static void down(int t, int p, int64_t k)
{
    DOWN[t][p] = k, UPTO[t][p] = k + g_long[t];
}
/* a clip gave way: its keys are up, but for the early notes of the step the new one begins on */
static int early_one(int t, int p, int64_t since)
{
    const fd_clip *c = H[t].clip >= 0 ? CL(t, H[t].clip) : 0;
    int i;
    for (i = 0; c && i < c->nn; i++)
        if (c->n[i].pitch == p && c->n[i].micro < 0 && since >= OVER[t] + (int64_t)c->n[i].micro * FD_MICRO - 2 * SLACK)
            return 1;
    return 0;
}
static int g_bt, g_bp;                                  /* .. and whose note, about when */
static int64_t g_ba;

static void chunk(void)
{
    fd_mev e[FD_NMO];
    const int64_t was = Q.tick;
    int i, n, t, p;
    if (g_down.p && Q.tick >= g_down.off)
        C(FC_PAD, T0 + g_down.t, -1, g_down.p, 0, 0, 0), C(FC_RECORD, -1, -1, 0, 0, 0, 0), g_down.p = 0;
    w_render(32);
    m_chunk(Q.tick);
    n = q_midi_out_take(e, FD_NMO);
    for (i = 0; i < n; i++) {
        t = (e[i].st & 15) - T0, p = e[i].d1 & 127;
        if (t < 0 || t >= NT)
            continue;
        if ((e[i].st & 0xF0) == 0x90 && e[i].d2) {
            g_mdown[t][p]++, g_since[t][p] = Q.tick;
            if (g_arp && p < 100 && !g_hang && was > (OVER[t] >= 0 && DOWN[t][p] < OVER[t] && !early_one(t, p, DOWN[t][p]) ? OVER[t] : UPTO[t][p]) + SLACK)
                g_hang = 1, snprintf(g_why, sizeof g_why, "arp: track %d strikes pitch %d at %.3f, its key up since %.3f", T0 + t + 1, p, (double)(Q.tick - g_org) / FD_STEP, (double)(UPTO[t][p] - g_org) / FD_STEP);
        }
        else if ((e[i].st & 0xF0) == 0x80) g_mdown[t][p] -= g_mdown[t][p] > 0;
        else if ((e[i].st & 0xF0) == 0xB0 && e[i].d1 == 123) memset(g_mdown[t], 0, sizeof g_mdown[t]);
    }
    for (t = 0; t < NT; t++) {                          /* where a clip gave way, nothing of it is left on */
        for (p = 0; p < 100 && OVER[t] >= 0; p++) {
            if (DOWN[t][p] < OVER[t] && UPTO[t][p] > OVER[t] && !early_one(t, p, DOWN[t][p]))
                UPTO[t][p] = OVER[t];
            if (!g_arp && !g_hang && g_mdown[t][p] && g_since[t][p] <= was && !early_one(t, p, g_since[t][p]))
                g_hang = 1, snprintf(g_why, sizeof g_why, "hanging: track %d pitch %d since %.3f, its clip gone at %.3f", T0 + t + 1, p, (double)(g_since[t][p] - g_org) / FD_STEP, (double)(OVER[t] - g_org) / FD_STEP);
        }
        OVER[t] = -1;
    }
    for (t = 0; t < NT && !g_hang; t++)
        for (p = 0; p < 128; p++)
            if (g_mdown[t][p] && !(g_down.p == p && g_down.t == t) && Q.tick - g_since[t][p] > g_long[t] + 2 * SLACK)
                g_hang = 1, snprintf(g_why, sizeof g_why, "hanging: track %d pitch %d since %.3f, still at %.3f (its longest note is %d ticks)", T0 + t + 1, p, (double)(g_since[t][p] - g_org) / FD_STEP, (double)(Q.tick - g_org) / FD_STEP, g_long[t]);
}
static void until(int64_t to) { while (Q.tick < to) chunk(); }
static void setup(int seed)
{
    int t, c, i, k;
    g_r = (uint32_t)seed * 2654435761u + 12345u;
    for (i = 0; i < 8; i++) pick(2);
    g_arp = seed % 3 == 1;
    for (t = 0; t < NT; t++)
        for (OVER[t] = -1, i = 0; i < 128; i++)
            DOWN[t][i] = UPTO[t][i] = INT64_MIN / 4;
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_TEMPO, -1, -1, 0, 0, 0, (float)ONE(70, 120, 137, 174, 240, 300));
    P.rnone = 3;                                        /* (nothing on the returns: quicker) */
    P.launch = (uint8_t)ONE(LAT_BAR, LAT_BAR, LAT_BEAT, LAT_ONCE);
    for (t = 0; t < NT; t++) {
        fd_track *T = &P.t[T0 + t];
        const int kit = t == 2;
        C(FC_TRACK_TYPE, T0 + t, -1, kit ? 2 : 0, kit ? 0 : 1, 0, 0);
        if (kit)
            C(FC_SEQ_TYPE, T0 + t, -1, SQ_LANES, 0, 0, 0);
        if (g_arp && (i = C(FC_MIDI_FX, T0 + t, -1, 1, -1, MZ_ARP, 0)) >= 0)
            T->mfxp[i][2] = 9, T->mfxp[i][3] = 1, T->mfxp[i][5] = 0.2f;        /* (sixteenths, one octave, short) */
        T->na = 0, T->mo = (uint8_t)(T0 + t + 1), T->off |= OFF_SOUND;     /* (its notes go out as MIDI, and nothing is made to sound: quicker, and their ends are seen) */
        g_long[t] = 0;
        for (c = 0; c < NC; c++) {
            fd_clip *q = CL(t, c);
            int p = (kit ? 36 : 40) + c * 10;
            m_clip_init(q);
            if (c && !pick(4))
                continue;
            q->used = 1, q->mode = CM_TRIGGER, q->speed = (uint8_t)ONE(5, 5, 5, 5, 3, 4, 6, 7), q->feel = !pick(7), q->dir = (uint8_t)ONE(0, 0, 0, 0, 0, 1, 2), q->lo = (uint8_t)(pick(5) ? 0 : pick(6));
            q->len = (uint16_t)ONE(16, 16, 16, 16, 8, 4, 1, 2, 3, 5, 7, 13, 17, 32), q->pages = 3;
            for (i = k = 0; i < q->len; i++) k += !dead(q, start(q) + i);
            if (!k) q->feel = 0;                        /* (no step of it would play) */
            q->lat = (uint8_t)(pick(4) ? CL_PROJ : 1 + pick(3)), q->fol = (uint8_t)(pick(3) ? CF_NONE : 1 + pick(CF_N - 1)), q->after = (uint8_t)(1 + pick(3));
            for (k = 1 + pick(6), i = 0; i < k; i++) {
                const int s = start(q) + (i ? pick(q->len) : pick(8) ? 0 : q->len - 1), a = m_note_add(q, s, p + i, 100, 1 + pick(40), ONE(0, 0, -12, -23, -3, -1, 9, 23, -(1 + pick(23))));
                if (a >= 0 && kit)
                    q->n[a].cond = (uint8_t)(pick(4) ? 0 : ONE(1, 2, 5, CD_1ST, CD_N1ST)), q->n[a].nrt = (uint8_t)(pick(6) ? 0 : 1 + pick(3));
                else if (a >= 0 && !pick(4))
                    q->t[s].cond = (uint8_t)ONE(1, 2, 5, CD_1ST, CD_N1ST, CD_PRE, CD_NPRE);
                if (a >= 0 && !kit && !pick(6))
                    q->t[s].ratch = (uint8_t)(2 + pick(3));
                if (a >= 0 && !pick(9))
                    q->t[s].func = (uint8_t)ONE(FN_RESTART, FN_REVERSE, FN_FLIP, FN_JUMP, FN_REPEAT), q->t[s].amt = (int8_t)(1 + pick(6));
                if (kit && a >= 0 && !pick(5))
                    q->lane[p + i - 36].len = (uint8_t)(1 + pick(7)), q->lane[p + i - 36].speed = (uint8_t)(pick(3) ? 0 : 1 + 4 + pick(4)), q->lane[p + i - 36].dir = (uint8_t)(pick(3) ? 0 : 1 + pick(3));
                if (a >= 0 && (int)q->n[a].len * 192 + 96 > g_long[t])     /* (a pad of its own way may be as slow as the slowest) */
                    g_long[t] = (int)q->n[a].len * 192 + 96;
            }
            for (i = pick(4) ? 0 : 1 + pick(2); i > 0; i--)
                q->fn[q->nf].kind = (uint8_t)ONE(LF_QUANT, LF_STRUM, LF_SWING), q->fn[q->nf].amt = (int8_t)(10 + pick(91)), q->nf++;
        }
        for (i = pick(10), k = 0; i < 96 && k < 20; k++) {
            const int n = ONE(16, 16, 16, 8, 4, 32, 3, 5, 20), cl = pick(NC);
            if (CL(t, cl)->used)
                C(FC_ARR_LAY, T0 + t, -1, i, n, cl, (float)(pick(3) ? 0 : pick(4) ? pick(40) : pick(400)));
            i += n + (pick(4) ? 0 : pick(12));
        }
    }
    if (pick(3)) {
        const int a = ONE(0, 0, 16, 8, 5, 32), n = ONE(16, 16, 32, 8, 4, 1, 7);
        C(FC_ARR_LOOP, -1, -1, a, n, 1, 0);
    }
    memset(H, 0, sizeof H), memset(nsg, 0, sizeof nsg), memset(g_mdown, 0, sizeof g_mdown), memset(&g_down, 0, sizeof g_down);
    g_play = g_apos = g_arec = ncmd = ncut = nrec = nlk = g_hang = 0, g_jat = -1, g_why[0] = 0;
    for (t = 0; t < NT; t++)
        H[t].clip = Q.tr[T0 + t].clip = -1, H[t].q = Q.tr[T0 + t].queued = -1;
    g_fol = pick(3) ? 7 : 0;
    C(FC_ARR_MODE, -1, -1, g_fol != 0, 0, 0, 0);
    C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    q_tap = tap;
}
static void make(act *a, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        a[i].kind = (uint8_t)ONE(A_LAUNCH, A_LAUNCH, A_LAUNCH, A_LAUNCH, A_STOP, A_SCENE, A_STOPALL, A_SEEK, A_JUMP, A_PLAY, A_STOPPLAY, A_TOP, A_BACK, A_BACK, A_AT, A_LOOP, A_TEMPO, A_AREC, A_LOOK, A_LOOK, A_LOOK, A_PAD, A_PAD, A_PAD, A_REST, A_REST);
        a[i].how = (uint8_t)pick(4), a[i].x = (int16_t)(a[i].how ? ONE(pick(1300), pick(300), 2 + pick(20)) : pick(3) ? pick(9000) : pick(30000));
        a[i].t = (int16_t)pick(NT), a[i].c = (int16_t)pick(NC), a[i].a = (int16_t)pick(1000);
    }
}
static void rec_pad(int t, int64_t now, int held)       /* a pad hit with Record on: where it was written, and the step it was meant for */
{
    const int cl = H[t].clip, p = 100 + nrec;
    const seg *g = nsg[t] ? &SG[t][nsg[t] - 1] : 0;
    const fd_clip *c = cl >= 0 ? CL(t, cl) : 0;
    head h;
    int64_t last = -1, skip = -1;
    int i;
    if (g_down.p || !g_play || (g_fol >> t & 1) || t == 2 || !c || !g || g->end != FAR || (H[t].q != -1 && H[t].qt <= now))
        return;
    for (h = begin(c, g->at - g->off), settle(&h, c); h.T < now; on(&h, c))
        last = h.T;
    if (last < g->at)
        return;
    if (now - last > ticks(c) / 2)
        skip = h.T;
    P.trk = (uint8_t)(T0 + t);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0), C(FC_PAD, T0 + t, -1, p, 100, 0, 0);
    g_down.t = t, g_down.p = p, g_down.off = now + held;
    if (held + 300 > g_long[t])                         /* (as long as it was held) */
        g_long[t] = held + 300;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].pitch == p) {
            REC[nrec].t = t, REC[nrec].clip = cl, REC[nrec].pitch = p, REC[nrec].when = now, REC[nrec].skip = skip, nrec++;
            break;
        }
}
static void doit(const act *a)
{
    const int64_t now0 = Q.tick, b = a->how == 1 ? FD_BAR : FD_STEP * 4;
    int64_t to = now0 + a->x, now;
    int t = a->t, c = CL(a->t, a->c)->used ? a->c : 0, i;
    if (a->how == 1 || a->how == 2)
        to = g_org + (now0 - g_org + a->x + b) / b * b - a->x;
    else if (a->how == 3)
        to = g_next + (int64_t)(15 - (g_apos & 15)) * FD_STEP - a->x;
    until(to);
    now = Q.tick;
    if (a->kind != A_LOOK && a->kind != A_PAD && a->kind != A_REST && a->kind != A_TEMPO && ncmd < NCMD)
        CMD[ncmd++] = now;
    switch (a->kind) {
    case A_LAUNCH: case A_STOP: {
        const int k = a->kind == A_STOP ? -1 : c, at = k >= 0 && CL(t, k)->lat != CL_PROJ ? CL(t, k)->lat - 1 : P.launch;
        g_fol &= ~(1 << t), m_launch(now, t, k, a->a % 5 ? at : LAT_ONCE);
        if (k >= 0 && !g_play)
            m_play(now);
        C(FC_LAUNCH, T0 + t, k, a->a % 5 == 0, 0, 0, 0);
        break;
    }
    case A_SCENE: case A_STOPALL:
        for (g_fol = 0, i = 0; i < NT; i++) {
            const int k = a->kind == A_SCENE && holds(i, a->c) ? a->c : -1;
            m_launch(now, i, k, P.launch);
            if (k >= 0 && !g_play)
                m_play(now);
        }
        C(a->kind == A_SCENE ? FC_SCENE : FC_STOP_ALL, -1, -1, a->c, 0, 0, 0);
        break;
    case A_SEEK: m_seek(now, a->a % 100), C(FC_ARR_SEEK, -1, -1, a->a % 100, 0, 1, 0); break;
    case A_JUMP:
        if (!g_play || P.launch == LAT_ONCE)
            m_seek(now, a->a % 100);
        else
            g_jat = quant(now, P.launch), g_jpos = a->a % 100;
        C(FC_ARR_SEEK, -1, -1, a->a % 100, 1, 1, 0);
        break;
    case A_PLAY: m_play(now), C(FC_PLAY, -1, -1, 1, 0, 0, 0); break;
    case A_TOP: m_top(now), C(FC_PLAY, -1, -1, 2, 0, 0, 0); break;
    case A_STOPPLAY:
        m_stop(now), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        until(now + 200 + a->a), now = Q.tick;
        if (a->a & 1)
            m_play(now), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        else
            m_top(now), C(FC_PLAY, -1, -1, 2, 0, 0, 0);
        break;
    case A_BACK:
        for (i = 0; i < NT; i++)
            if ((a->a % 3 || i == t) && !(g_fol >> i & 1)) {
                const fd_arr *q = item(i, g_apos);
                g_fol |= 1 << i;
                H[i].q = q ? q->clip : -2, H[i].qt = now, H[i].qo = q ? into(q, g_apos) + (now - (g_next - FD_STEP)) : 0, H[i].luck = 0;
                if (H[i].qo < 0)
                    H[i].qo = 0;
            }
        C(FC_ARR_BACK, a->a % 3 ? -1 : T0 + t, -1, 0, 0, 0, 0);
        break;
    case A_AT: C(FC_LAUNCH_AT, -1, -1, a->a % 3, 0, 0, 0); break;
    case A_LOOP: C(FC_ARR_LOOP, -1, -1, a->a % 60, a->c ? 1 + a->a % 23 : 0, 1, 0); break;
    case A_TEMPO: C(FC_TEMPO, -1, -1, 0, 0, 0, (float)(60 + a->a % 240)); break;
    case A_AREC: g_arec = !g_arec, C(FC_ARR_REC, -1, -1, g_arec, 0, 0, 0); break;
    case A_LOOK:
        if (g_play)
            LK[nlk].t = t, LK[nlk].now = now, LK[nlk].until = now + 200 + a->a * 4, LK[nlk].n = q_ahead(T0 + t, LK[nlk].until, LK[nlk].e, 64), nlk++;
        break;
    case A_PAD: rec_pad(t, now, 10 + a->a * 2); break;
    }
}
static int bad(const char *what, int t, int p, int64_t a, int64_t b)
{
    char s[80] = "";
    int i, c = 0, st = -1;
    g_bt = t, g_bp = p, g_ba = a;
    for (c = 0; c < NC && st < 0; c++)
        for (i = 0; i < CL(t, c)->nn && st < 0; i++)
            if (CL(t, c)->n[i].pitch == p)
                st = i, snprintf(s, sizeof s, "clip %d step %d nudge %d", c + 1, CL(t, c)->n[i].step + 1, CL(t, c)->n[i].micro);
    snprintf(g_why, sizeof g_why, "%s: track %d pitch %d (%s) at %.3f%s%.3f sixteenths from the last start (tick %lld)", what, T0 + t + 1, p, s, (double)(a - g_org) / FD_STEP, a == b ? " = " : " to ", (double)(b - g_org) / FD_STEP, (long long)a);
    return 1;
}
/* strikes and wants paired off, each strike with one want (g_of: the want's strike) */
static int g_of[NW], g_saw[NW], g_turn;
static int fits(int t, int i, int k)
{
    return ON[i].t == t && W[k].p == ON[i].p && ON[i].tick >= W[k].lo && ON[i].tick <= W[k].hi && (W[k].before == FAR || W[k].before < 0 || hand_in(ON[i].tick, W[k].before));
}
static int pair(int t, int i, int musts)                /* strike i finds a want, others moving over for it */
{
    int k;
    for (k = 0; k < nw; k++) {
        if (g_saw[k] == g_turn || (musts && !W[k].must) || !fits(t, i, k))
            continue;
        g_saw[k] = g_turn;
        if (g_of[k] < 0 || pair(t, g_of[k], musts))
            return g_of[k] = i, ON[i].used = 1;
    }
    return 0;
}
static int judge(void)                                  /* every strike held against what was wanted */
{
    int t, i, k, r;
    if (g_hang)
        return 5;
    for (t = 0; t < NT; t++) {
        wants(t);
        for (k = 0; k < nw; k++)
            g_of[k] = -1, g_saw[k] = 0;
        for (g_turn = 0, r = 1; r >= 0; r--)            /* first what must be, then what may be */
            for (i = 0; i < non; i++)
                if (ON[i].t == t && !ON[i].used)
                    g_turn++, pair(t, i, r);
        for (k = 0; k < nw; k++)
            if (W[k].must && g_of[k] < 0) {
                for (i = 0; i < non; i++)               /* (struck, but not where it should be?) */
                    if (ON[i].t == t && ON[i].p == W[k].p && !ON[i].used && llabs(ON[i].tick - W[k].lo) < FD_STEP * 5 / 2)
                        return bad("when", t, W[k].p, W[k].lo, ON[i].tick), 3;
                return bad("lost", t, W[k].p, W[k].lo, W[k].hi), 1;
            }
        for (i = 0; i < non; i++)
            if (ON[i].t == t && !ON[i].used)
                return bad("extra", t, ON[i].p, ON[i].tick, ON[i].tick), 2;
    }
    for (k = 0; k < nlk; k++) {
        int a = 0, b = 0, j, skip = hand_in(LK[k].now - 1, LK[k].until) || LK[k].until >= Q.tick || LK[k].n >= (int)(sizeof LK[k].e / sizeof LK[k].e[0]);     /* (a full list tells no more) */
        t = LK[k].t;
        for (i = 0; i < nsg[t]; i++)
            skip |= (SG[t][i].at >= LK[k].now && SG[t][i].at < LK[k].until + (SG[t][i].luck ? FD_STEP : 0)) || (SG[t][i].end >= LK[k].now && SG[t][i].end < LK[k].until) || (SG[t][i].at <= LK[k].now && SG[t][i].end > LK[k].now && ticks(CL(t, SG[t][i].clip)) < FD_STEP);     /* (a fast clip's early notes are held back to the step before) */
        for (i = 0; i < nrec; i++)
            skip |= REC[i].t == t && REC[i].when >= LK[k].now && REC[i].when < LK[k].until;
        if (skip)
            continue;
        for (i = 0; i < non; i++)
            if (ON[i].t == t && ON[i].tick >= LK[k].now && ON[i].tick < LK[k].until) {
                for (a++, j = 0; j < LK[k].n && !(LK[k].e[j].tick == ON[i].tick && LK[k].e[j].pitch == ON[i].p); j++)
                    ;
                if (j == LK[k].n)
                    return bad("look: not told", t, ON[i].p, LK[k].now, ON[i].tick), 4;
            }
        for (j = 0; j < LK[k].n; j++)
            b += LK[k].e[j].tick < LK[k].until;
        if (a != b)
            return snprintf(g_why, sizeof g_why, "look: track %d told %d notes from tick %lld to %lld, %d were struck", T0 + t + 1, b, (long long)LK[k].now, (long long)LK[k].until, a), 4;
    }
    return 0;
}
static int run(int seed, const act *a, int n)           /* 0, or what is wrong (g_why) */
{
    int i, t, p;
    setup(seed), non = 0;
    CMD[ncmd++] = Q.tick, m_play(Q.tick), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
    for (i = 0; i < n; i++)
        doit(&a[i]);
    until(Q.tick + 30000);
    CMD[ncmd++] = Q.tick, m_stop(Q.tick), C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    if (g_down.p)
        g_down.off = 0;
    until(Q.tick + 100);
    for (t = 0; t < NT; t++)
        for (p = 0; p < 128; p++)
            if (g_mdown[t][p] && !g_hang)
                g_hang = 1, snprintf(g_why, sizeof g_why, "hanging: track %d pitch %d sounds on after the clock has stopped", T0 + t + 1, p);
    return judge();
}
static void show(int seed, const act *a, int n)
{
    int i, t, c, k;
    g_ba = -1;
    run(seed, a, n);
    printf("  %.0f bpm, LAUNCH AT %d, the loop %u for %u, following %s\n", (double)P.bpm, P.launch, (unsigned)P.loop_a, (unsigned)P.loop_n, P.afol ? "yes" : "no");
    for (t = 0; t < NT; t++) {
        for (c = 0; c < NC; c++) {
            const fd_clip *q = CL(t, c);
            if (!q->used)
                continue;
            printf("  track %d clip %d: from %d, %d steps of %d ticks, dir %d, FOLLOW %d after %d, at %d;", T0 + t + 1, c + 1, start(q) + 1, q->len, ticks(q), q->dir, q->fol, q->after, q->lat);
            for (k = 0; k < q->nf; k++) printf(" fn %d %d;", q->fn[k].kind, q->fn[k].amt);
            for (k = 0; k < q->nn; k++) {
                const fd_trig *g = &q->t[q->n[k].step];
                printf(" [%d: step %d nudge %d cond %d/%d ratchet %d/%d func %d %d%s]", q->n[k].pitch, q->n[k].step + 1, q->n[k].micro, g->cond, q->n[k].cond, g->ratch, NOTE_RATCH(&q->n[k]), g->func, g->amt, t == 2 && m_lane_own(&P.t[T0 + t], q, q->n[k].pitch - 36) ? " own way" : "");
            }
            printf("\n");
        }
        printf("  track %d items:", T0 + t + 1);
        for (k = 0; k < P.t[T0 + t].na; k++) printf(" %u+%u clip %d off %u;", (unsigned)P.t[T0 + t].arr[k].at, (unsigned)P.t[T0 + t].arr[k].len, P.t[T0 + t].arr[k].clip + 1, (unsigned)P.t[T0 + t].arr[k].off);
        printf("\n");
    }
    for (i = 0; i < n; i++)
        printf("   %2d. %s (how %d, x %d, track %d, clip %d, %d) at tick %lld\n", i + 1, A_NAME[a[i].kind], a[i].how, a[i].x, T0 + a[i].t + 1, a[i].c + 1, a[i].a, i + 1 < ncmd ? (long long)CMD[i + 1] : -1LL);
    if (g_ba < 0)
        return;
    for (wants(g_bt), i = 0; i < nsg[g_bt]; i++)
        if (SG[g_bt][i].end > g_ba - 3 * FD_STEP && SG[g_bt][i].at < g_ba + 3 * FD_STEP)
            printf("  clip %d from tick %lld (%lld in) to %lld%s\n", SG[g_bt][i].clip + 1, (long long)SG[g_bt][i].at, (long long)SG[g_bt][i].off, SG[g_bt][i].end == FAR ? -1LL : (long long)SG[g_bt][i].end, SG[g_bt][i].luck ? " (dice)" : "");
    for (i = 0; i < nw; i++)
        if (W[i].p == g_bp && W[i].hi > g_ba - 3 * FD_STEP && W[i].lo < g_ba + 3 * FD_STEP)
            printf("  %s from %lld to %lld\n", W[i].must ? "due" : "perhaps", (long long)W[i].lo, (long long)W[i].hi);
    for (i = 0; i < non; i++)
        if (ON[i].t == g_bt && ON[i].p == g_bp && llabs(ON[i].tick - g_ba) < 3 * FD_STEP)
            printf("  struck at %lld\n", (long long)ON[i].tick);
}
int main(int argc, char **argv)
{
    static act a[NACT];
    const int nseed = argc > 1 ? atoi(argv[1]) : NSEED, first = argc > 2 ? atoi(argv[2]) : 1;
    const clock_t c0 = clock();
    int seed, fails = 0;
    long strikes = 0;
    for (seed = first; seed < first + nseed; seed++) {
        int n = NACT, w, i, more = 1;
        g_r = (uint32_t)seed * 40503u + 977u, make(a, NACT);
        w = run(seed, a, n), strikes += non;
        if (!w)
            continue;
        fails++;
        printf("FAIL seed %d: %s\n", seed, g_why);
        while (more)                                    /* the fewest steps that still fail so */
            for (more = 0, i = n - 1; i >= 0; i--) {
                act b[NACT];
                memcpy(b, a, sizeof b), memmove(&b[i], &b[i + 1], sizeof b[0] * (size_t)(n - 1 - i));
                if (run(seed, b, n - 1) == w)
                    memcpy(a, b, sizeof b), n--, more = 1;
            }
        show(seed, a, n), printf("  with these %d steps: %s\n", n, g_why);
        if (fails >= 20)
            break;
    }
    printf("%s clock-fuzz: %d seeds of %d steps, %ld strikes, %d failing, %.1f s\n", fails ? "FAIL" : "ok  ", seed - first, NACT, strikes, fails, (double)(clock() - c0) / CLOCKS_PER_SEC);
    return fails ? 1 : 0;
}
