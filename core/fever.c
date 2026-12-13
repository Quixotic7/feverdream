/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* FEVER DREAM on the Move's screen (docs/M0-AUDIT.md 165). In the page SCOPE's eighth kind is the owner's visualizer
 * itself (web/js/fever.js). The Move cannot run that file, so here are its fifty paintings, baked down for a screen of
 * one colour (fever_art.h, by tools/fever_bake.py), and a walk between them that keeps what makes it one thing and
 * not a list of pictures:
 *   - it wanders by itself: from a painting to one it is joined to, along the visualizer's own pairs, melting from
 *     one into the next; every eight bars it leaves for another part of the dream
 *   - it never stands still: the picture breathes and bends all the time, further with MADNESS
 *   - what the track does moves it: the bass and the level push it, a note or a hard hit sends a ring out from the
 *     middle and turns its look toward the note's pitch, and now and then it has a fit of its own (a third eye opens,
 *     it shakes, it folds into its mirror), on the song's beat
 * ART says how it walks: ONEIRIC along the pairs, HYBRID one of the fourteen first paintings at a time, CINEMA the
 * twelve frames of one of the three moving paintings in a loop. PROCEDURAL has no painting (it is drawn by code in the
 * visualizer, which is not here): it walks as ONEIRIC does.
 * There is one dream on the screen: its state is one, begun again when another SCOPE is looked at. Nothing here is
 * random by the clock, so the same song draws the same dream. */
#include "core.h"
#include "fever_art.h"
#include <math.h>
#include <string.h>

#define FV_MAXW 320                     /* (the FM-1's VIEW asks 301 by 120: fd_artfine) */
#define FV_MAXH 128
static struct {
    int key, on;
    uint8_t a, b, was;                  /* the painting it is, the one it is becoming, the one before */
    float m, dur;                       /* how far between them, and how long this one takes */
    float mo, ev;                       /* its two times: how it moves, how it changes */
    float pulse, ring, gaze, gz;        /* a note's ring: its strength and how far out; where it looks, and where it is looking yet */
    float bass0, beat, scene;           /* the bass a frame ago; the beat when the song stands; the beat it last left for elsewhere */
    int sc, nx;                         /* SCENE as last seen (0 AUTO, 1 NEXT, 2.. a scene by name); how often it had been told NEXT */
    int rit, ritbar;                    /* its fit: 0 none, 1 third eye, 2 shake, 3 mirror; the eight beats it last had one in */
    float ritt;                         /* seconds into the fit */
    uint32_t notes, rng;
    uint64_t clk;
} F;
static uint8_t FVOUT[FV_MAXW * FV_MAXH];
static float SIN[256];

static uint32_t rnd(void) { return F.rng = F.rng * 1664525u + 1013904223u; }
static float frnd(void) { return (float)(rnd() >> 8) / 16777216.0f; }
static float fsin(float x)              /* from a table: x in turns of 2 pi / 256 would do, but the callers have radians */
{
    const float t = x * (256.0f / 6.2831853f);
    const int i = (int)floorf(t);
    const float f = t - (float)i;
    return SIN[i & 255] + (SIN[(i + 1) & 255] - SIN[i & 255]) * f;
}
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float smooth(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }
/* a painting's dot, 0..15, the edge's beyond the edge */
static int dot(int a, int x, int y)
{
    uint8_t b;
    x = x < 0 ? 0 : x >= FV_W ? FV_W - 1 : x, y = y < 0 ? 0 : y >= FV_H ? FV_H - 1 : y;
    b = FV_ART[a][(y * FV_W + x) >> 1];
    return x & 1 ? b & 15 : b >> 4;
}
static float at(int a, float x, float y)        /* between its dots, 0..1 */
{
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    const float fx = x - (float)ix, fy = y - (float)iy;
    const float p = (float)dot(a, ix, iy), q = (float)dot(a, ix + 1, iy), r = (float)dot(a, ix, iy + 1), s = (float)dot(a, ix + 1, iy + 1);
    return ((p + (q - p) * fx) * (1 - fy) + (r + (s - r) * fx) * fy) * (1.0f / 15.0f);
}
/* where it goes from painting a, by ART */
static int next_of(int a, int art, int leave)
{
    int i, n = 0, pick[16];
    if (art == 1) {                                     /* HYBRID: one of the fourteen, another only when it leaves */
        if (!leave)
            return a < 14 ? a : 0;
        do i = (int)(rnd() >> 8) % 14; while (i == a);
        return i;
    }
    if (art == 2) {                                     /* CINEMA: the next of its twelve frames; another of the three when it leaves */
        const int g = a >= 38 ? 2 : a >= 26 ? 1 : a >= 14 ? 0 : (int)(rnd() >> 8) % 3, f = a >= 14 ? (a - 14) % 12 : 0;
        if (leave || a < 14)
            return 14 + 12 * ((g + 1 + (int)(rnd() >> 8) % 2) % 3);
        return 14 + 12 * g + (f + 1) % 12;
    }
    if (leave) {                                        /* ONEIRIC: elsewhere in the dream, one of the first paintings that is not joined to this one's part */
        const int part = a < 4 || (a >= 14 && a < 26) ? 0 : (a >= 4 && a < 10) || (a >= 26 && a < 38) ? 1 : 2;
        do i = (int)(rnd() >> 8) % 14; while ((i < 4 ? 0 : i < 10 ? 1 : 2) == part);
        return i;
    }
    for (i = 0; i < FV_NEDGE && n < 16; i++) {          /* along a pair, and not straight back if there is another way */
        const int o = FV_EDGE[i][0] == a ? FV_EDGE[i][1] : FV_EDGE[i][1] == a ? FV_EDGE[i][0] : -1;
        if (o >= 0 && o != F.was)
            pick[n++] = o;
    }
    return n ? pick[(int)(rnd() >> 8) % n] : F.was < FV_N ? F.was : 0;
}

/* SCENE (SCOPE's SHAPE in this kind, docs/M0-AUDIT.md 166): the visualizer's twenty-nine scenes by name. Each begins
 * at a painting, the one the visualizer itself begins it at (its baseFor): the first eleven at their own, the rest at
 * the face, which is where the file has them too (what sets those apart there is drawn by code, which is not here) */
static int scene_base(int i, int art)
{
    static const uint8_t BASE[11] = { 0, 4, 5, 6, 8, 7, 9, 10, 11, 12, 13 };     /* face, eyes, maw, choir, spiral, masks, geometry, cathedral, swamp, portal, grid */
    const int b = i >= 0 && i < 11 ? BASE[i] : 0;
    return art == 2 ? 14 + 12 * (b < 4 ? 0 : b < 10 ? 1 : 2) : b;      /* (CINEMA: the moving painting of that part) */
}

const uint8_t *fever_levels(int key, int W, int H, const float *v, const float *p)
{
    static const float RITLEN = 4.2f;
    const uint64_t now = d_clock();
    const int art = (int)(p[SC_ART] + 0.5f), frozen = p[SC_FREEZE] > 0.5f, follows = (int)(p[SC_FOLLOWS] + 0.5f);
    const float sens0 = p[SC_REACT] * 1.71f, sens = sens0 < 0.25f ? 0.25f : sens0 > 2.5f ? 2.5f : sens0,       /* (REACT is the visualizer's SENSITIVITY, 25 to 250%, as the page sets it) */
                speed = 2.5f * clamp01(p[SC_SPEED]), evolve = 2 * clamp01(p[SC_EVOLVE]), mad = clamp01(p[SC_MAD]);
    float dt, level, bass, mid, high, drive, z, env = 0, pan, zoom, cx, cy;
    const int sc0 = (int)(p[SC_SHAPE] + 0.5f), sc = sc0 < 0 ? 0 : sc0 > 1 + SC_SCENES ? 1 + SC_SCENES : sc0, nx = (int)v[SC_FNEXT];
    int i, j, leave = 0, go = -1;
    W = W < 8 ? 8 : W > FV_MAXW ? FV_MAXW : W, H = H < 8 ? 8 : H > FV_MAXH ? FV_MAXH : H;
    /* finer (fd_artfine): the same picture as the Move's WV by HV, its dots at fractions of the Move's */
    const int fine = fd_artfine.wv > 0, c0 = fine && fd_artfine.c0 > 0 ? fd_artfine.c0 : 0, c1 = fine && fd_artfine.c1 < W ? fd_artfine.c1 : W;
    const float WV = fine ? fd_artfine.wv : (float)W, HV = fine ? fd_artfine.hv : (float)H, kx = WV / (float)W, ky = HV / (float)H;
    if (!SIN[64])
        for (i = 0; i < 256; i++)
            SIN[i] = sinf((float)i * (6.2831853f / 256.0f));
    if (!F.on || F.key != key) {
        memset(&F, 0, sizeof F);
        F.on = 1, F.key = key, F.rng = 0xFE7E4u + (uint32_t)key * 2654435761u, F.was = 255;
        F.a = art == 2 ? 14 : 0, F.b = (uint8_t)next_of(F.a, art, 0), F.dur = 1.9f, F.ritbar = -1, F.scene = -1;
        F.sc = 0, F.nx = nx;
        if (sc >= 2) F.a = (uint8_t)scene_base(sc - 2, art), F.b = (uint8_t)next_of(F.a, art, 0), F.sc = sc;      /* (begun in a scene chosen by name) */
    }
    if (nx != F.nx) F.nx = nx, leave = 1;               /* told NEXT, by hand or by a step's lock: elsewhere, now */
    if (sc != F.sc) {                                   /* SCENE has changed: to a scene by name it goes there; back to AUTO its eight bars begin again */
        if (sc >= 2) go = scene_base(sc - 2, art);
        else F.scene = -1;
        F.sc = sc;
    }
    if ((art == 1) != (F.a < 14 && F.b < 14) && art == 1) F.b = (uint8_t)next_of(F.a < 14 ? F.a : 0, 1, 1);     /* ART changed under it: it heads where that one lives */
    if (art == 2 && F.b < 14) F.b = (uint8_t)next_of(F.a, 2, 1);
    dt = F.clk && now > F.clk ? (float)(now - F.clk) / FD_SR : 0;
    dt = frozen ? 0 : dt > 0.2f ? 0.2f : dt;
    F.clk = now;
    /* what it hears: the sound's bands, or with FOLLOWS NOTE the notes alone (as the page gives its visualizer) */
    level = follows == 3 ? 0 : clamp01(v[8] * sens), bass = follows < 2 ? clamp01(v[9] * sens) : 0;
    mid = follows == 0 ? clamp01(v[10] * sens) : 0, high = follows == 0 || follows == 2 ? clamp01(v[11] * sens) : 0;
    if (follows == 3 && v[15] > 0.5f) mid = clamp01(v[14] / 127.0f * sens * 0.6f), level = mid;
    if (dt > 0) {
        const uint32_t nn = (uint32_t)v[12];
        float beat;
        int bar8;
        if (follows == 3 ? nn != F.notes && F.notes != 0xFFFFFFFFu : bass - F.bass0 > 0.13f) {      /* a note, or a hard hit: the ring, and the look */
            const float hard = follows == 3 ? v[14] / 127.0f : 1;
            F.pulse = hard, F.ring = 0;
            if (follows == 3) F.gaze = (v[13] - 60) / 18, F.gaze = F.gaze < -1 ? -1 : F.gaze > 1 ? 1 : F.gaze;
            if (hard > 0.9f && !F.rit) F.rit = 1 + (int)(rnd() >> 8) % 3, F.ritt = 0;
        }
        F.notes = nn, F.bass0 = bass;
        F.pulse *= expf(-dt * 3.0f), F.ring += dt * 1.5f, F.gz += (F.gaze - F.gz) * (1 - expf(-dt * 5.0f));
        drive = 0.7f + 0.6f * mid + 0.5f * bass;
        F.mo += dt * speed, F.ev += dt * speed * evolve * drive;
        if (v[16] >= 0) beat = v[16]; else F.beat += dt * (v[17] > 20 ? v[17] : 120) / 60.0f * (speed > 0 ? 1 : 0), beat = F.beat;
        if (F.scene < 0 || beat < F.scene) F.scene = beat;
        if (leave) F.scene = beat;
        if (beat - F.scene >= 32 && speed > 0 && sc < 2) F.scene = beat, leave = 1;  /* every eight bars: elsewhere (a scene chosen by name is stayed in) */
        bar8 = (int)floorf(beat / 8);
        if (bar8 != F.ritbar && beat - 8 * (float)bar8 >= 4 && speed > 0) {          /* a fit of its own, the fifth beat of every eight */
            F.ritbar = bar8;
            if (!F.rit && mad > 0.02f) F.rit = 1 + (int)(rnd() >> 8) % 3, F.ritt = 0;
        }
        if (F.rit && (F.ritt += dt) > RITLEN) F.rit = 0;
        F.m += dt * speed * evolve * drive / (F.dur > 0.1f ? F.dur : 0.1f);
        if (go >= 0) F.was = F.a, F.a = F.m > 0.5f ? F.b : F.a, F.b = (uint8_t)go, F.m = 0, F.dur = 1.0f, leave = 0;
        else if (leave && art != 2) F.was = F.a, F.a = F.m > 0.5f ? F.b : F.a, F.b = (uint8_t)next_of(F.a, art, 1), F.m = 0, F.dur = 1.4f;
        else if (F.m >= 1 || (leave && art == 2)) {
            F.was = F.a, F.a = F.b, F.b = (uint8_t)next_of(F.a, art, leave), F.m = 0;
            F.dur = art == 2 ? 0.4f : art == 1 ? 1.4f : (frnd() < 0.5f ? 0.65f : 1.9f) + 0.85f * frnd();
        }
    }
    if (F.rit) env = fsin(3.14159265f * clamp01(F.ritt / RITLEN));
    z = smooth(F.m);
    pan = (FV_H - HV > 0 ? (float)FV_H - HV : 0) * (0.5f + 0.5f * fsin(F.mo * 0.21f));       /* the painting is taller than the screen: it drifts up and down it */
    zoom = 1 - 0.05f * level - 0.09f * F.pulse;
    cx = WV * 0.5f, cy = HV * 0.5f;
    {
        const float e = F.ev, c = mad * 0.95f * (1 + (F.rit == 3 ? 2 * env : 0)), sx0 = (float)FV_W / WV, t = F.mo;
        const float rr = F.ring * WV * 0.6f, shake = F.rit == 2 ? 2.5f * env * fsin(t * 38) : 0;
        const float eo = F.rit == 1 ? env : 0, ex = cx, ey = HV * 0.3f, ew = WV * 0.13f, eh = HV * 0.2f * eo;
        for (j = 0; j < H; j++) {
            const float fj = fine ? ((float)j + 0.5f) * ky - 0.5f : (float)j, y2 = 2 * fj, rowx = fsin(y2 * 0.087f + e * 0.72f) * 1.8f + mid * fsin(y2 * 0.16f + e * 2) * 2;
            for (i = c0; i < c1; i++) {
                const float fi = fine ? ((float)i + 0.5f) * kx - 0.5f : (float)i, x2 = 2 * fi;
                float x = fi, y = fj, dx, dy, a, b, o, w, d;
                if (F.rit == 3 && x > cx) x = cx - (x - cx) * env + (x - cx) * (1 - env) * (1 - env);      /* the fold into its mirror */
                dx = c * 0.5f * (rowx + fsin(x2 * 0.047f - y2 * 0.058f + e * 0.39f) * 2.3f);
                dy = c * 0.5f * (fsin(x2 * 0.065f + e * 0.51f + 1.5708f) * 1.8f + fsin(x2 * 0.037f + y2 * 0.065f - e * 0.55f) * 1.6f + bass * fsin(x2 * 0.09f + e) * 2);
                x = (cx + (x - cx) * zoom + dx + F.gz * 2.5f) * sx0, y = cy + (y - cy) * zoom + dy + pan + shake;
                a = at(F.a, x, y);
                if (z > 0.001f) {
                    b = at(F.b, x, y);
                    w = clamp01(z + 0.14f * fsin(x2 * 0.06f + y2 * 0.07f + t * 2) * fsin(3.14159265f * z));
                    a += (b - a) * w;
                }
                o = (a - 0.1f) * (1.7f + 0.5f * level) + 0.22f * F.pulse + 0.1f * high * fsin(x2 * 0.9f + y2 * 1.3f + t * 9);
                if (F.pulse > 0.05f) {                  /* the ring going out */
                    const float ddx = (fi - cx), ddy = (fj - cy) * 1.4f;
                    d = sqrtf(ddx * ddx + ddy * ddy) - rr;
                    if (d > -2.5f && d < 2.5f) o += 0.7f * F.pulse * (1 - fabsf(d) / 2.5f);
                }
                if (eo > 0.02f) {                       /* the third eye: an almond, its edge lit, a pupil that looks where it looks */
                    const float u = (fi - ex) / ew, q = eh > 0.5f ? (fj - ey) / eh : 9;
                    const float in = u * u + q * q * (1 + 1.5f * u * u);
                    if (in < 1) {
                        const float pu = (fi - ex - F.gz * ew * 0.4f) / (eh * 0.75f + 0.01f), pv = (fj - ey) / (eh * 0.75f + 0.01f);
                        o = in > 0.72f ? 1 : pu * pu + pv * pv < 0.5f ? 0 : 0.85f;
                    }
                }
                o = o < 0 ? 0 : o > 1 ? 1 : o;
                FVOUT[j * W + i] = (uint8_t)(o * 16.0f + 0.5f);
            }
        }
    }
    return FVOUT;
}
