/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* LIGHTHOUSE on the Move's screen (docs/M0-AUDIT.md 169): SCOPE's ninth kind. A film of the owner's (made with his
 * Dreamloop: a journey down a tunnel of pictures that become one another, in two tones) is not played but travelled
 * and lit. The page does the same from the whole film (web/js/lighthouse.js); here it is the Move's own small copy of
 * it (web/film/NAME.fdm, by tools/film_bake.py: 128 by 68, sixteen greys, six frames a second).
 *   - the journey: it goes forward by itself at SPEED. What FOLLOWS hears pushes it faster, by REACT; a hit sends it
 *     forward in a rush. It never ends: the film's last frame is joined to its first
 *   - the lamp (LIGHT, SCOPE's SHAPE): the picture is dark but where the light falls.
 *       BEAM   two beams turn about the middle of the picture, once every two bars; the sound widens them
 *       RINGS  each hit sends a ring of light out from the middle
 *       STORM  dark; each hit is lightning over the whole of it, and a hard one turns light and dark about
 *   - MADNESS bends it: a hit pulls the picture toward the viewer, it breathes, it ripples outward from the middle,
 *     and past two thirds it folds into its own mirror every other two bars
 * It is given back as sixteen greys; whoever shows it dithers them, so it stays two tones whatever the light does.
 * Nothing here is random by the clock: the same song draws the same journey. */
#include "core.h"
#include "fd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LH_MAXW 320                     /* (the FM-1's VIEW asks 301 by 120: fd_artfine) */
#define LH_MAXH 128
#define LH_RINGS 4
#define LH_GAIN 1.7f            /* the film is dark, made for a screen of many dots: on this one of few it is lifted, or little of it is seen */
static struct {
    int key, on;
    float pos;                          /* where in the film, in its frames */
    float t;                            /* its own time, seconds */
    float avg, last, env, quiet;        /* what is heard: its slow mean, a frame ago; a note's fall; seconds since a hit */
    float punch, flash, turn, inv;      /* a hit's pull; lightning; the beam's angle with no song; seconds of light and dark turned about */
    float ring[LH_RINGS], rings[LH_RINGS];      /* each ring: how far out (under 0: none), how strong */
    float own;                          /* seconds to the next light of its own, with nothing heard */
    uint32_t notes, rng;
    uint64_t clk;
} L;
static struct { uint8_t *d; int w, h, n, film; float fps; } FILM = { 0, 0, 0, 0, -1, 0 };
static char DIR[600] = "web/film";
static uint8_t OUT[LH_MAXW * LH_MAXH];
static float ANGa[2][LH_MAXW * LH_MAXH], RADa[2][LH_MAXW * LH_MAXH];     /* two sizes kept: the Move's screen and the FM-1's VIEW draw in turn */
static int TW[2], TH[2], TF[2], TN;

void lhouse_dir(const char *dir) { snprintf(DIR, sizeof DIR, "%s", dir); FILM.film = -1; }
void fd_film_dir(const char *dir) { char z[700]; lhouse_dir(dir); snprintf(z, sizeof z, "%s/../loops", dir); zoe_dir(z); }      /* (ZOETROPE's loops are beside the films: web/loops) */

static uint32_t rnd(void) { return L.rng = L.rng * 1664525u + 1013904223u; }
static float frnd(void) { return (float)(rnd() >> 8) / 16777216.0f; }
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float smooth(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }

/* the film asked for, read once: 1 it is here */
static int film(int i)
{
    char path[700];
    uint8_t head[16];
    const char *env = getenv("FD_FILMS");
    FILE *f;
    size_t size;
    i = i < 0 ? 0 : i >= SC_FILMS ? SC_FILMS - 1 : i;
    if (FILM.film == i)
        return FILM.d != 0;
    free(FILM.d), FILM.d = 0, FILM.film = i;
    snprintf(path, sizeof path, "%s/%s.fdm", env && *env ? env : DIR, FD_SCFILMFILE[i]);
    if (!(f = fopen(path, "rb")))
        return 0;
    if (fread(head, 1, 16, f) == 16 && !memcmp(head, "FDFILM1\n", 8)) {
        FILM.w = head[8] | head[9] << 8, FILM.h = head[10] | head[11] << 8, FILM.n = head[12] | head[13] << 8, FILM.fps = (float)(head[14] | head[15] << 8) / 100.0f;
        size = (size_t)FILM.w * FILM.h / 2 * FILM.n;
        if (FILM.w >= 16 && FILM.w <= 512 && !(FILM.w & 1) && FILM.h >= 16 && FILM.h <= 512 && FILM.n >= 2 && FILM.fps > 0 && (FILM.d = malloc(size)) && fread(FILM.d, 1, size, f) != size)
            free(FILM.d), FILM.d = 0;
    }
    fclose(f);
    return FILM.d != 0;
}
/* a frame's dot, 0..15, the edge's beyond the edge */
static int dot(const uint8_t *fr, int x, int y)
{
    uint8_t b;
    x = x < 0 ? 0 : x >= FILM.w ? FILM.w - 1 : x, y = y < 0 ? 0 : y >= FILM.h ? FILM.h - 1 : y;
    b = fr[(y * FILM.w + x) >> 1];
    return x & 1 ? b & 15 : b >> 4;
}
static void hit(float s, int light)
{
    int i, at = 0;
    L.punch = s > L.punch ? s : L.punch, L.quiet = 0;
    if (light == 2) {
        L.flash = s > L.flash ? s : L.flash;
        if (s > 0.8f)
            L.inv = 0.07f;
    }
    for (i = 1; i < LH_RINGS; i++)                      /* a ring: in the place of the one furthest out, or of none */
        if (L.ring[i] < 0 || (L.ring[at] >= 0 && L.ring[i] > L.ring[at]))
            at = i;
    L.ring[at] = 0, L.rings[at] = 0.45f + 0.55f * s;
}

const uint8_t *lhouse_levels(int key, int W, int H, const float *v, const float *p)
{
    const uint64_t now = d_clock();
    const int frozen = p[SC_FREEZE] > 0.5f, follows = (int)(p[SC_FOLLOWS] + 0.5f), light0 = (int)(p[SC_SHAPE] + 0.5f), light = light0 < 0 ? 0 : light0 > 2 ? 2 : light0;
    const float speed = clamp01(p[SC_SPEED]), react = clamp01(p[SC_REACT]), mad = clamp01(p[SC_MAD]), beat = v[16];
    const uint32_t nn = (uint32_t)v[12];
    float dt, drive, ang, wide, zoom, f, cx, cy, sx, fold;
    const uint8_t *fa, *fb;
    int i, j, a, b;
    W = W < 8 ? 8 : W > LH_MAXW ? LH_MAXW : W, H = H < 8 ? 8 : H > LH_MAXH ? LH_MAXH : H;
    if (!film((int)(p[SC_ART] + 0.5f)))
        return 0;
    /* finer (fd_artfine): the same picture as the Move's WV by HV, its dots at fractions of the Move's */
    const int fine = fd_artfine.wv > 0, c0 = fine && fd_artfine.c0 > 0 ? fd_artfine.c0 : 0, c1 = fine && fd_artfine.c1 < W ? fd_artfine.c1 : W;
    const float WV = fine ? fd_artfine.wv : (float)W, HV = fine ? fd_artfine.hv : (float)H, kx = WV / (float)W, ky = HV / (float)H;
    const int tf = fine ? (int)(WV * 16 + HV) : 0;
    int ts = TW[0] == W && TH[0] == H && TF[0] == tf ? 0 : TW[1] == W && TH[1] == H && TF[1] == tf ? 1 : -1;
    if (ts < 0) {                                       /* each dot's angle about the middle, and how far out it is (1: a corner) */
        const float hx = (WV - 1) * 0.5f, hy = (HV - 1) * 0.5f, hd = sqrtf(hx * hx + hy * hy);
        ts = TN, TN ^= 1;
        for (j = 0; j < H; j++)
            for (i = 0; i < W; i++) {
                const float fi = fine ? ((float)i + 0.5f) * kx - 0.5f : (float)i, fj = fine ? ((float)j + 0.5f) * ky - 0.5f : (float)j;
                ANGa[ts][j * W + i] = atan2f(fj - hy, fi - hx), RADa[ts][j * W + i] = sqrtf((fi - hx) * (fi - hx) + (fj - hy) * (fj - hy)) / hd;
            }
        TW[ts] = W, TH[ts] = H, TF[ts] = tf;
    }
    const float *ANG = ANGa[ts], *RAD = RADa[ts];
    if (!L.on || L.key != key) {
        memset(&L, 0, sizeof L);
        L.on = 1, L.key = key, L.rng = 0x11687u + (uint32_t)key * 2654435761u, L.notes = nn, L.own = 1.5f;
        for (i = 0; i < LH_RINGS; i++)
            L.ring[i] = -1;
    }
    dt = L.clk ? (float)(int64_t)(now - L.clk) / FD_SR : 0;
    dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
    L.clk = now;
    if (frozen)
        dt = 0;
    /* what it hears, by FOLLOWS: the level, the bass, the highs, or the track's notes alone */
    if (nn != L.notes) {
        L.notes = nn;
        if (follows == 3 && dt > 0)
            L.env = clamp01(v[14] / 127.0f), hit(0.4f + 0.6f * L.env, light);
    }
    L.env = v[15] > 0 && L.env > 0.35f ? L.env + (0.35f - L.env) * (1 - expf(-dt * 4)) : L.env * expf(-dt * 4);
    drive = follows == 3 ? L.env : follows == 1 ? clamp01((v[9] - 0.25f) * 1.6f) : follows == 2 ? clamp01((v[11] - 0.2f) * 1.8f) : clamp01(v[8]);
    if (dt > 0) {
        if (follows != 3 && drive - L.avg > 0.1f && drive > L.last + 0.03f && L.quiet > 0.09f)      /* a hit: well over its own mean, and rising */
            hit(clamp01((drive - L.avg) * 3), light);
        L.avg += (drive - L.avg) * (1 - expf(-dt * 1.5f)), L.last = drive, L.quiet += dt;
        L.own -= dt;
        if (L.quiet > 2.5f && L.own <= 0) {             /* nothing heard: a light of its own now and then, so it is alive on a silent track */
            const float q = L.quiet;
            hit(0.35f + 0.3f * frnd(), light), L.punch *= 0.3f, L.quiet = q;
            L.own = light == 2 ? 2.0f + 3.5f * frnd() : 2.4f;
        }
        L.t += dt;
        L.pos += dt * FILM.fps * (speed * 2.5f + react * (drive * 2.5f + L.punch * 4));
        L.pos -= floorf(L.pos / (float)FILM.n) * (float)FILM.n;
        L.punch *= expf(-dt * 5), L.flash *= expf(-dt * 7) * (0.8f + 0.2f * frnd()), L.inv -= dt;
        L.turn += dt * (0.25f + 0.9f * speed);
        for (i = 0; i < LH_RINGS; i++)
            if (L.ring[i] >= 0 && (L.ring[i] += dt * (0.45f + 0.9f * speed)) > 1.25f)
                L.ring[i] = -1;
    }
    ang = beat >= 0 ? beat * (6.2831853f / 8.0f) : L.turn;
    wide = 0.22f + 0.5f * react * drive + 0.25f * L.punch;
    zoom = 1 + L.punch * 0.3f * (0.3f + mad) + mad * 0.05f * (1 + sinf(L.t * 0.9f));
    fold = mad > 0.66f && ((beat >= 0 ? (int)floorf(beat / 8) : (int)floorf(L.t / 6)) & 1) ? 1.0f : 0.0f;
    a = (int)floorf(L.pos) % FILM.n, b = (a + 1) % FILM.n, f = L.pos - floorf(L.pos);
    fa = FILM.d + (size_t)a * FILM.w * FILM.h / 2, fb = FILM.d + (size_t)b * FILM.w * FILM.h / 2;
    sx = (float)FILM.w / WV, cx = (WV - 1) * 0.5f, cy = (HV - 1) * 0.5f;       /* as wide as the screen; its middle rows where the screen is less tall */
    for (j = 0; j < H; j++)
        for (i = c0; i < c1; i++) {
            const float r = RAD[j * W + i];
            float q = 1.0f / zoom, x = (fine ? ((float)i + 0.5f) * kx - 0.5f : (float)i) - cx, y = (fine ? ((float)j + 0.5f) * ky - 0.5f : (float)j) - cy, g, m;
            int px, py;
            if (mad > 0.2f)                             /* the ripple, outward */
                q *= 1 + (mad - 0.2f) * 0.09f * sinf(r * 14 - L.t * 3);
            if (fold > 0 && x < 0)
                x = -x;
            px = (int)lroundf(x * q * sx + (float)(FILM.w - 1) * 0.5f), py = (int)lroundf(y * q * sx + (float)(FILM.h - 1) * 0.5f);
            g = (float)dot(fa, px, py), g += ((float)dot(fb, px, py) - g) * f;
            g *= LH_GAIN;
            if (light == 0) {                           /* BEAM: the nearer of the two, and the lamp itself in the middle */
                float d = fabsf(remainderf(ANG[j * W + i] - ang, 3.14159265f)), in = 1 - smooth((d - wide * 0.45f) / (wide * 0.55f));
                const float lamp = 1 - smooth(r / 0.16f);
                in = in > lamp ? in : lamp;
                m = 0.5f + (1.1f + 0.5f * drive * react + 0.6f * L.punch) * in;
            } else if (light == 1) {                    /* RINGS */
                int n;
                m = 0.55f;
                for (n = 0; n < LH_RINGS; n++)
                    if (L.ring[n] >= 0)
                        m += L.rings[n] * 1.5f * (1 - L.ring[n] * 0.5f) * (1 - smooth(fabsf(r - L.ring[n]) / 0.11f));
            } else                                      /* STORM */
                m = 0.45f + 0.12f * drive * react + 1.9f * L.flash;
            g *= m;
            g = g < 0 ? 0 : g > 15 ? 15 : g;
            if (L.inv > 0)
                g = 15 - g;
            OUT[j * W + i] = (uint8_t)(g + 0.5f);
        }
    return OUT;
}
