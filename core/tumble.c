/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* TUMBLE, a sequencer (core.h's contract; it was the page's own, in its audio thread, until docs/M0-AUDIT.md 15).
 * A clip's notes are dropped into a polygon that turns. Each falls, bounces off the walls, and sounds when it strikes
 * one hard enough: harder is louder. Nothing in it is left to chance: the same clip, shape and seed play the same
 * notes at the same moments every time.
 *
 * Its time is the sound's own, not the tempo's: the polygon is moved once for every 128 frames of sound, as it was
 * in the page, however the host cuts its blocks. GRID holds each strike to the next line of a note value, so what it
 * plays falls in time. A strike's strength runs from soft (one that barely sounds) to hard. When nothing has struck
 * for REST_STEPS, every note is given a small push, the same for the same clip, shape and seed, so the polygon never
 * falls silent for good. The work a call does is bounded: a fixed number of notes against a
 * fixed number of walls, for as many 128-frame steps as the call covers. */
#include <math.h>
#include <string.h>

#include "core.h"

#define STEP_FRAMES 128
#define DT ((float)STEP_FRAMES / (float)FD_SR)
#define RADIUS 0.07f            /* a note's, the polygon's being 1 */
#define PI 3.14159265358979f
#define REST_STEPS (2 * FD_SR / STEP_FRAMES)     /* two seconds with no strike: everything has come to rest */
#define PUSH 0.6f               /* the push's speed: enough for a soft strike when it reaches a wall */

typedef struct { float x, y, vx, vy; uint8_t pitch; int16_t ring, wait; } ball;
static struct { int n, acc, quiet, pushes; float a; ball b[FD_NBALL]; float view[2 + FD_NBALL * 4]; } TB[FD_NT];

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
    return x;
}
/* where the k-th note starts: near the middle, thrown a little to one side. A seed other than 0 throws each differently */
static void drop(ball *b, int k, int pitch, unsigned seed)
{
    memset(b, 0, sizeof *b);
    b->x = (float)(k % 3 - 1) * 0.2f, b->y = -0.2f, b->vx = 0.4f - (float)(k % 4) * 0.25f;
    if (seed) {
        const uint32_t h = mix(seed * 31u + (uint32_t)k);
        b->vx += ((float)(h % 201u) - 100.0f) * 0.004f, b->vy = ((float)((h >> 8) % 201u) - 100.0f) * 0.002f;
    }
    b->pitch = (uint8_t)pitch;
}

static void launch(int t, int64_t at)
{
    const fd_clip *c = Q.tr[t].clip >= 0 ? &P.t[t].clip[Q.tr[t].clip] : 0;
    int k;
    (void)at;
    TB[t].n = 0, TB[t].acc = 0, TB[t].a = 0, TB[t].quiet = 0, TB[t].pushes = 0;
    for (k = 0; c && k < c->tn && k < FD_NBALL; k++)
        drop(&TB[t].b[TB[t].n++], k, c->tp[k], c->tseed);
}

/* the clip's notes were changed while it plays: a note added is dropped in, one taken out leaves; the rest fall on */
static void follow(int t, const fd_clip *c)
{
    int k, same = TB[t].n == c->tn;
    for (k = 0; same && k < c->tn; k++)
        same = TB[t].b[k].pitch == c->tp[k];
    if (same)
        return;
    for (k = 0; k < c->tn && k < FD_NBALL; k++)
        if (k >= TB[t].n || TB[t].b[k].pitch != c->tp[k])
            drop(&TB[t].b[k], k, c->tp[k], c->tseed);
    TB[t].n = c->tn < FD_NBALL ? c->tn : FD_NBALL;
}

static void advance(int t, int64_t until, int frames)
{
    const fd_track *k = &P.t[t];
    const fd_clip *c = &k->clip[Q.tr[t].clip];
    const int sides = (int)(k->seqp[TB_SIDES] + 0.5f) < 3 ? 3 : (int)(k->seqp[TB_SIDES] + 0.5f) > 8 ? 8 : (int)(k->seqp[TB_SIDES] + 0.5f);
    const float w = (k->seqp[TB_SPIN] - 0.5f) * 2 * PI, grav = k->seqp[TB_GRAV] * 4.0f, bounce = 0.5f + k->seqp[TB_BOUNCE] * 0.5f;
    const float inner = cosf(PI / (float)sides);
    /* a note sounds for 40 of the polygon's steps, in the clock's ticks at this tempo */
    const int len = (int)(40.0 * STEP_FRAMES * (double)P.bpm * (FD_STEP * 4) / 60.0 / FD_SR);
    /* OFF, then shortest to longest: straight, triplet (T) and dotted (D) values, up to a bar of sixteen steps */
    static const int GRID[15] = { 0, FD_STEP / 2, FD_STEP * 2 / 3, FD_STEP, FD_STEP * 4 / 3, FD_STEP * 3 / 2, FD_STEP * 2, FD_STEP * 8 / 3,
                                  FD_STEP * 3, FD_STEP * 4, FD_STEP * 16 / 3, FD_STEP * 6, FD_STEP * 8, FD_STEP * 12, FD_STEP * 16 };
    const int gi = (int)(k->seqp[TB_GRID] + 0.5f), grid = GRID[gi < 0 ? 0 : gi > 14 ? 14 : gi];
    float wx[8], wy[8];
    int i, j, struck;
    follow(t, c);
    TB[t].acc += frames;
    while (TB[t].acc >= STEP_FRAMES) {
        TB[t].acc -= STEP_FRAMES;
        TB[t].a += w * DT;
        if (TB[t].a > 2 * PI) TB[t].a -= 2 * PI;
        else if (TB[t].a < -2 * PI) TB[t].a += 2 * PI;
        for (i = 0; i < sides; i++) {                   /* the walls' inward normals, once a step: the same for every note */
            const float m = TB[t].a + ((float)i + 0.5f) * 2 * PI / (float)sides;
            wx[i] = -cosf(m), wy[i] = -sinf(m);
        }
        struck = 0;
        for (j = 0; j < TB[t].n; j++) {
            ball *b = &TB[t].b[j];
            float sp;
            b->vy += grav * DT;
            b->x += b->vx * DT, b->y += b->vy * DT;
            if (b->ring > 0) b->ring--;
            if (b->wait > 0) b->wait--;
            for (i = 0; i < sides; i++) {
                const float nx = wx[i], ny = wy[i];
                const float d = b->x * nx + b->y * ny + inner;                                                          /* how far inside it */
                float rv;
                if (d >= RADIUS)
                    continue;
                rv = (b->vx + w * b->y) * nx + (b->vy - w * b->x) * ny;     /* its speed into the wall, the wall's own turning taken off */
                b->x += (RADIUS - d) * nx, b->y += (RADIUS - d) * ny;
                if (rv >= 0)
                    continue;
                b->vx -= (1 + bounce) * rv * nx, b->vy -= (1 + bounce) * rv * ny;
                if (b->wait == 0 && -rv > 0.25f) {
                    /* the softest strike that sounds is 12, the hardest 127 (at 1.7 into the wall, as before) */
                    const int vel = (int)(12.5f + (-rv - 0.25f) * (115.0f / 1.45f));
                    int64_t at = until - 1;
                    if (grid)                           /* on the next line of the grid */
                        at = (at + grid - 1) / grid * grid;
                    q_emit(t, at, -1, 0, b->pitch, vel < 12 ? 12 : vel > 127 ? 127 : vel, len < 12 ? 12 : len, 0);
                    b->ring = 40, b->wait = 24;         /* it sounds for 116 ms, and not again for 70 */
                    struck = 1;
                }
            }
            sp = sqrtf(b->vx * b->vx + b->vy * b->vy);
            if (sp > 4)
                b->vx *= 4 / sp, b->vy *= 4 / sp;
            if (!(b->x == b->x) || !(b->y == b->y) || fabsf(b->x) > 4 || fabsf(b->y) > 4)      /* out of the polygon, by whatever arithmetic: back to its start */
                drop(b, j, b->pitch, c->tseed);
        }
        TB[t].quiet = struck || !TB[t].n ? 0 : TB[t].quiet + 1;
        if (TB[t].quiet >= REST_STEPS) {                /* all at rest: each note pushed toward the middle, turned a little, by the seed */
            for (j = 0; j < TB[t].n; j++) {
                ball *b = &TB[t].b[j];
                const uint32_t h = mix(c->tseed * 131u + (uint32_t)TB[t].pushes * 17u + (uint32_t)j);
                const float r = sqrtf(b->x * b->x + b->y * b->y), turn = ((float)(h % 1001u) / 1000.0f - 0.5f) * (PI / 1.5f);
                const float a = (r > 0.05f ? atan2f(-b->y, -b->x) : (float)(h >> 10 & 1023u) / 1024.0f * 2 * PI) + turn;
                b->vx += PUSH * cosf(a), b->vy += PUSH * sinf(a);
            }
            TB[t].pushes++, TB[t].quiet = 0;
        }
    }
}

static int step(int t) { (void)t; return -1; }          /* it has no steps: its picture is q_tumble */
void q_tumble_keep(int t, int put)
{
    static __typeof__(TB[0]) kept;
    if (put) TB[t] = kept;
    else kept = TB[t];
}

const fd_seqops Q_TUMBLE = { launch, advance, step };

const float *q_tumble(int t)
{
    float *v = TB[t & (FD_NT - 1)].view;
    const int on = Q.playing && Q.tr[t].clip >= 0 && P.t[t].seq == SQ_TUMBLE;
    int j;
    memset(v, 0, sizeof TB[0].view);
    v[0] = on ? TB[t].a : 0, v[1] = (float)(on ? TB[t].n : 0);
    for (j = 0; on && j < TB[t].n; j++)
        v[2 + j * 4] = TB[t].b[j].x, v[3 + j * 4] = TB[t].b[j].y, v[4 + j * 4] = TB[t].b[j].pitch, v[5 + j * 4] = TB[t].b[j].ring;
    return v;
}
