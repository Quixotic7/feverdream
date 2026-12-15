/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* ZOETROPE on the Move's screen (docs/M0-AUDIT.md 170): SCOPE's tenth kind. The owner's short loops (made with his
 * Dreamloop, in full colour, one to eight bars each), one playing at a time, round and round. The page plays them in
 * colour from one film of them all (web/js/zoetrope.js); here it is the Move's own small copy (web/loops/loops.fdz, by
 * tools/loops_bake.py: 128 across, sixteen greys, six frames a second, each loop's greys spread over dark to light).
 *   - which loop (LOOP, SCOPE's SHAPE): AUTO, a hit of what FOLLOWS hears changes it for another, by chance, none
 *     coming twice before all have come; REACT is how readily (at full every hit, lower a hit only after a while, at
 *     nothing never). EVOLVE changes it by itself every so many bars. NEXT goes to the one after, each time NEXT
 *     comes (by hand or a step's lock). RANDOM is AUTO, and each time the loop comes round to its start another plays
 *     in its place, by chance. A loop named stays
 *   - what a hit changes (HITS, WAVE's TRIGGER): the COLOUR, the LOOP, BOTH; or CHORD, where one note of the track's
 *     changes the colour and two or more together the loop (the notes are heard whatever FOLLOWS is; a chord's are
 *     waited for, a twentieth of a second). On this screen of one colour a change of colour turns light and dark about
 *   - what is heard (FOLLOWS): the level, the bass, the highs, the track's notes, or ALL: its notes, and the bass and
 *     the highs each for themselves, the bass pulling the picture nearer and the highs tearing it
 *   - how it gives way (CUT, SCOPE's ART): CUT at once, DISSOLVE dot by dot, BLINDS in upright strips, SCATTER in
 *     blocks; RANDOM, one of the four each time, by chance
 *   - SPEED: a quarter, half, its own, double, four times. With SYNC a loop's bars are the song's (the song stopped,
 *     its tempo's); without, its own twelve frames a second
 *   - MADNESS: a hit pulls the picture nearer and tears rows of it sideways; past the middle a hit may turn the loop
 *     to run backward (the next such turns it back), and near the top a hard one shows it in negative for a moment
 *   - PIXEL (WAVE's GAIN): its pixels 1, 2, 3 or 4 dots of this screen across (the page's 1, 2, 4, 8 of the loops' own)
 *   - PALETTE is the page's (this screen has one colour) but NEGATIVE, which is shown
 * It is given back as sixteen greys; whoever shows it dithers them. */
#include "core.h"
#include "fd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ZO_MAXW 320                     /* (the FM-1's VIEW asks 301 by 120: fd_artfine) */
#define ZO_MAXH 128
static struct { uint8_t *d; int w, h, n, loops, tried; float fps; int start[ZOE_LOOPS], frames[ZOE_LOOPS], bars[ZOE_LOOPS]; } F;
static struct {
    int key, on;
    int cur, prev;                      /* the loop that plays; the one it came from */
    float run;                          /* how far it has played since it began or last came round, in its frames, whichever way it runs */
    float pos, ppos;                    /* where in it, in its own frames (twelve a second); where the one before stopped */
    float trans;                        /* how far the new has taken the old's place: 1 wholly */
    float t, avg[2], last[2], env, quiet;       /* its own time; what is heard (ALL: the bass, the highs): its slow mean, a frame ago; a note's fall; seconds since a hit */
    float punch, inv, since;            /* a hit's pull; seconds in negative; beats since the loop last changed */
    float cw;                           /* CHORD: seconds left of the wait for a chord's other notes (0: no note waited on) */
    int pal;                            /* PALETTE as it was last seen */
    int cn, flip, way, lap, lapset;     /* the notes come in that wait; light and dark turned about by a change of colour; this change's cut; which time round the loop is (SYNC) */
    double bars;                        /* its own count of bars, the song stopped */
    int rev, nx, every, slot, primed;   /* backward; NEXTs seen; EVOLVE's bars and which of them this is */
    uint32_t notes, rng, seen, tear, cut;       /* notes seen; chance; the loops that have come; a hit's tear; a change's scatter */
    uint64_t clk;
} Z;
static char DIR[700] = "web/loops";
static uint8_t OUT[ZO_MAXW * ZO_MAXH];

void zoe_dir(const char *dir) { snprintf(DIR, sizeof DIR, "%s", dir); free(F.d), F.d = 0, F.tried = 0; }

static uint32_t rnd(void) { return Z.rng = Z.rng * 1664525u + 1013904223u; }
static float frnd(void) { return (float)(rnd() >> 8) / 16777216.0f; }
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static uint32_t mix(uint32_t a, uint32_t b, uint32_t c) { uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du; h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12; return h; }

/* the loops, read once: 1 they are here */
static int loops(void)
{
    char path[800];
    uint8_t head[18], row[4];
    const char *env = getenv("FD_LOOPS");
    FILE *f;
    size_t size;
    int i, at = 0, ok = 0;
    if (F.tried)
        return F.d != 0;
    F.tried = 1;
    snprintf(path, sizeof path, "%s/loops.fdz", env && *env ? env : DIR);
    if (!(f = fopen(path, "rb")))
        return 0;
    if (fread(head, 1, 18, f) == 18 && !memcmp(head, "FDLOOPS1", 8)) {
        F.w = head[8] | head[9] << 8, F.h = head[10] | head[11] << 8, F.loops = head[12] | head[13] << 8, F.fps = (float)(head[14] | head[15] << 8) / 100.0f, F.n = head[16] | head[17] << 8;
        ok = F.w >= 16 && F.w <= 512 && !(F.w & 1) && F.h >= 16 && F.h <= 512 && F.loops >= 1 && F.loops <= ZOE_LOOPS && F.fps > 0 && F.n >= F.loops;
        for (i = 0; ok && i < F.loops; i++) {
            if (fread(row, 1, 4, f) != 4) { ok = 0; break; }
            F.start[i] = at, F.frames[i] = row[0] | row[1] << 8, F.bars[i] = row[2] | row[3] << 8, at += F.frames[i];
            ok = F.frames[i] >= 1 && F.bars[i] >= 1 && at <= F.n;
        }
        size = (size_t)F.w * F.h / 2 * F.n;
        if (ok && (F.d = malloc(size)) && fread(F.d, 1, size, f) != size)
            free(F.d), F.d = 0;
    }
    fclose(f);
    return F.d != 0;
}
/* a dot of loop l at pos (its frames, twelve a second), 0..15: between the two small frames it falls in, the edge's beyond the edge */
static float dot(int l, float pos, int x, int y)
{
    const int n = F.frames[l];
    const float at = pos * F.fps / 12.0f, fl = floorf(at), f = at - fl;
    const int a = (((int)fl % n) + n) % n, b = (a + 1) % n;
    const uint8_t *fa = F.d + (size_t)(F.start[l] + a) * F.w * F.h / 2, *fb = F.d + (size_t)(F.start[l] + b) * F.w * F.h / 2;
    uint8_t ba, bb;
    float ga, gb;
    x = x < 0 ? 0 : x >= F.w ? F.w - 1 : x, y = y < 0 ? 0 : y >= F.h ? F.h - 1 : y;
    ba = fa[(y * F.w + x) >> 1], bb = fb[(y * F.w + x) >> 1];
    ga = (float)(x & 1 ? ba & 15 : ba >> 4), gb = (float)(x & 1 ? bb & 15 : bb >> 4);
    return ga + (gb - ga) * f;
}
/* another loop, by chance: none twice before all have come */
static int pick(void)
{
    int i, left = 0, k;
    for (i = 0; i < F.loops; i++)
        left += i != Z.cur && !((Z.seen >> i) & 1u);
    if (!left)
        Z.seen = 0, left = F.loops - 1;
    if (left < 1)
        return Z.cur;
    k = (int)(rnd() >> 8) % left;
    for (i = 0; i < F.loops; i++)
        if (i != Z.cur && !((Z.seen >> i) & 1u) && !k--)
            return i;
    return Z.cur;
}
static void change(int to, int cut)
{
    if (to == Z.cur || to < 0 || to >= F.loops)
        return;
    Z.way = cut == SC_ZOECUT_RND ? (int)(rnd() >> 8) % 4 : cut;
    Z.prev = Z.cur, Z.ppos = Z.pos, Z.cur = to, Z.pos = 0, Z.seen |= 1u << to, Z.trans = Z.way ? 0 : 1, Z.since = 0, Z.cut = rnd(), Z.lapset = 0, Z.run = 0;
}
/* a hit, s strong. what: 1 it may change the loop, 2 the colour (HITS says which) */
static void hit(float s, int what, int free_, float react, float mad, int cut)
{
    const float hold = 8 * (1 - react) * (1 - react);  /* beats a loop stays at the least */
    Z.punch = s > Z.punch ? s : Z.punch, Z.quiet = 0, Z.tear = rnd();
    if (mad > 0.4f && frnd() < (mad - 0.4f) * 0.8f)
        Z.rev = !Z.rev;
    if (mad > 0.66f && s > 0.8f)
        Z.inv = 0.07f;
    if ((what & 2) && react > 0.02f)
        Z.flip = !Z.flip;
    if ((what & 1) && free_ && react > 0.02f && Z.since >= hold)
        change(pick(), cut);
}
/* band k of the sound, at d now: how strong a hit it is at this moment (0: none): well over its own mean, and rising */
static float onset(int k, float d, float dt)
{
    const float s = d - Z.avg[k] > 0.1f && d > Z.last[k] + 0.03f && Z.quiet > 0.09f ? clamp01((d - Z.avg[k]) * 3) + 0.001f : 0;
    Z.avg[k] += (d - Z.avg[k]) * (1 - expf(-dt * 1.5f)), Z.last[k] = d;
    return s;
}

const uint8_t *zoe_levels(int key, int W, int H, const float *v, const float *p)
{
    static const uint8_t BAY4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    static const float RATE[5] = { 0.25f, 0.5f, 1, 2, 4 };
    static const uint8_t WHAT[4] = { 2, 1, 3, 0 };      /* HITS: COLOUR, LOOP, BOTH; CHORD's notes are told apart below, and the sound's hits change nothing in it */
    const uint64_t now = d_clock();
    const int frozen = p[SC_FREEZE] > 0.5f, follows = (int)(p[SC_FOLLOWS] + 0.5f), sh = (int)(p[SC_SHAPE] + 0.5f), cut0 = (int)(p[SC_ART] + 0.5f), cut = cut0 < 0 ? 0 : cut0 >= SC_ZOECUTS ? SC_ZOECUTS - 1 : cut0;
    const int sync = p[SC_SYNC] > 0.5f, neg = (int)(p[SC_PAL] + 0.5f) == SC_ZOEPAL_NEG, every = fd_zoe_every(p[SC_EVOLVE]), nx = (int)v[SC_FNEXT];
    const int hits0 = (int)(p[SC_TRIG] + 0.5f), hits = hits0 < 0 ? 0 : hits0 > 3 ? 3 : hits0, free_ = sh < SC_ZOELOOP0, named = sh - SC_ZOELOOP0, notes = follows >= 3 || hits == ZH_CHORD;
    const float rate = RATE[fd_zoe_rate(p[SC_SPEED])], react = clamp01(p[SC_REACT]), mad = clamp01(p[SC_MAD]), beat = v[16], bpm = v[17] > 20 ? v[17] : 120;
    const float bass = clamp01((v[9] - 0.25f) * 1.6f), high = clamp01((v[11] - 0.2f) * 1.8f);
    const uint32_t nn = (uint32_t)v[12];
    float dt, zoom, tear, n12;
    double bars;
    const int pm = 1 + fd_zoe_pixel(p[SC_GAIN]);
    int i, j, y0, round_ = 0;
    W = W < 8 ? 8 : W > ZO_MAXW ? ZO_MAXW : W, H = H < 8 ? 8 : H > ZO_MAXH ? ZO_MAXH : H;
    if (!loops())
        return 0;
    if (!Z.on || Z.key != key) {
        memset(&Z, 0, sizeof Z);
        Z.on = 1, Z.key = key, Z.rng = 0x20E7u + (uint32_t)key * 2654435761u, Z.notes = nn, Z.nx = nx, Z.trans = 1, Z.since = 99;
        Z.cur = !free_ ? (named < F.loops ? named : F.loops - 1) : (int)(rnd() >> 8) % F.loops;
        Z.seen = 1u << Z.cur, Z.every = every;
    }
    dt = Z.clk ? (float)(int64_t)(now - Z.clk) / FD_SR : 0;
    dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
    Z.clk = now;
    if (frozen)
        dt = 0;
    if (beat < 0)
        Z.bars += (double)dt * bpm / 240.0;
    bars = beat >= 0 ? (double)beat / 4.0 : Z.bars;
    /* which loop: one named; or NEXT come again; or a hit, below; or EVOLVE's bars gone by; or RANDOM's loop come round */
    if ((int)(p[SC_PAL] + 0.5f) != Z.pal || hits == ZH_LOOP)   /* a palette chosen is that palette: the hits' changes of colour are let go; and so with HITS at LOOP, which makes none */
        Z.pal = (int)(p[SC_PAL] + 0.5f), Z.flip = 0;
    if (!free_)
        change(named < F.loops ? named : F.loops - 1, cut);
    if (nx != Z.nx) {
        Z.nx = nx;
        if (free_ && dt > 0)
            change((Z.cur + 1) % F.loops, cut);
    }
    if (every != Z.every || !Z.primed)
        Z.every = every, Z.slot = every ? (int)floor(bars / every) : 0, Z.primed = 1;
    else if (every && (int)floor(bars / every) != Z.slot) {
        Z.slot = (int)floor(bars / every);
        if (free_ && dt > 0)
            change(pick(), cut);
    }
    /* the track's notes: each a hit; in CHORD waited on a moment, to tell one from several together */
    if (nn != Z.notes) {
        const int come = (int)((nn - Z.notes) & 0xFFFFu);
        Z.notes = nn;
        if (notes && dt > 0) {
            Z.env = clamp01(v[14] / 127.0f);
            if (hits != ZH_CHORD)
                hit(0.4f + 0.6f * Z.env, WHAT[hits], free_, react, mad, cut);
            else {
                if (Z.cw <= 0)
                    Z.cw = 0.05f, Z.cn = 0;
                Z.cn += come;
            }
        }
    }
    if (Z.cw > 0 && dt > 0 && (Z.cw -= dt) <= 0)
        Z.cw = 0, hit(0.4f + 0.6f * Z.env, Z.cn >= 2 ? 1 : 2, free_, react, mad, cut);
    Z.env = v[15] > 0 && Z.env > 0.35f ? Z.env + (0.35f - Z.env) * (1 - expf(-dt * 4)) : Z.env * expf(-dt * 4);
    if (dt > 0) {
        /* the sound: the one band FOLLOWS names; in ALL the bass and the highs, each for itself */
        float s0 = 0, s1 = 0;
        if (follows == 4)
            s0 = onset(0, bass, dt), s1 = onset(1, high, dt);
        else if (follows != 3)
            s0 = onset(0, follows == 1 ? bass : follows == 2 ? high : clamp01(v[8]), dt);
        if (s0 > 0 || s1 > 0)
            hit(s0 > s1 ? s0 : s1, WHAT[hits], free_, react, mad, cut);
        n12 = (float)F.frames[Z.cur] * 12.0f / F.fps;
        Z.quiet += dt, Z.t += dt, Z.since += dt * bpm / 60.0f;
        Z.punch *= expf(-dt * 6), Z.inv -= dt;
        if (Z.trans < 1)
            Z.trans += dt / 0.22f;
        if (sync) {                                     /* its bars the song's: where the song is says where the loop is */
            const double ph = bars * rate / F.bars[Z.cur], fr = ph - floor(ph);
            Z.pos = (float)(Z.rev ? 1 - fr : fr) * n12;
            if (!Z.lapset)
                Z.lap = (int)floor(ph), Z.lapset = 1;
            else if ((int)floor(ph) != Z.lap)
                Z.lap = (int)floor(ph), round_ = 1;
        } else {
            Z.pos += dt * 12.0f * rate * (Z.rev ? -1.0f : 1.0f);
            Z.run += dt * 12.0f * rate;                 /* (round: it has played its length, forward or backward) */
            if (Z.run >= n12)
                Z.run -= n12, round_ = 1;
        }
        Z.pos -= floorf(Z.pos / n12) * n12;
        if (round_ && sh == 2)                          /* RANDOM: it has come round, another plays */
            change(pick(), cut);
    }
    zoom = 1 + Z.punch * 0.25f * (0.3f + mad) + (follows == 4 ? bass * react * 0.12f : 0);
    tear = Z.punch * mad + (follows == 4 ? high * react * 0.2f : 0);
    /* finer (fd_artfine): the same picture as the Move's WV by HV, each dot the Move's dot it falls in */
    const int fine = fd_artfine.wv > 0, c0 = fine && fd_artfine.c0 > 0 ? fd_artfine.c0 : 0, c1 = fine && fd_artfine.c1 < W ? fd_artfine.c1 : W;
    const int WV = fine ? (int)lroundf(fd_artfine.wv) : W, HV = fine ? (int)lroundf(fd_artfine.hv) : H;
    y0 = (F.h - HV) / 2;                                 /* as wide as the screen; its middle rows where the screen is less tall */
    if (HV > F.h)                                       /* taller than a loop (the Move's whole screen, docs/M0-AUDIT.md 196): nearer, so that it covers the screen, its sides cut */
        zoom *= (float)HV / (float)F.h;
    for (j = 0; j < H; j++) {
        const int vj = fine ? (int)(((float)j + 0.5f) * (float)HV / (float)H) : j;
        const uint32_t th = mix((uint32_t)(vj / 5), Z.tear, 7u);
        const int shift = tear > 0.06f && !(th & 3u) ? (int)lroundf(((float)((th >> 4) % 17u) - 8.0f) * tear * 1.6f) : 0;
        for (i = c0; i < c1; i++) {
            const int vi = fine ? (int)(((float)i + 0.5f) * (float)WV / (float)W) : i;
            const int ci = vi / pm * pm + pm / 2, cj = vj / pm * pm + pm / 2;     /* (the middle of the pixel this dot is in) */
            const int px = (int)lroundf(((float)ci - (float)(WV - 1) * 0.5f) / zoom * (float)F.w / (float)WV + (float)(F.w - 1) * 0.5f) + shift;
            const int py = (int)lroundf(((float)cj - (float)(HV - 1) * 0.5f) / zoom + (float)(HV - 1) * 0.5f) + y0;
            int old = 0;
            float g;
            if (Z.trans < 1)                            /* the one before is still in part of the picture */
                old = Z.way == 1 ? (float)BAY4[(j & 3) * 4 + (i & 3)] >= Z.trans * 16 : Z.way == 2 ? (float)(i & 15) >= Z.trans * 16 : (float)(mix((uint32_t)(vi / 8), (uint32_t)(vj / 8), Z.cut) & 255u) >= Z.trans * 256;
            g = old ? dot(Z.prev, Z.ppos, px, py) : dot(Z.cur, Z.pos, px, py);
            if ((neg != (Z.inv > 0)) != (Z.flip != 0))
                g = 15 - g;
            OUT[j * W + i] = (uint8_t)(g + 0.5f);
        }
    }
    return OUT;
}
