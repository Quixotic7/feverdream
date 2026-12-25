/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* WAVES, two wavetable oscillators, a sub, two filters (docs/DEVICES-PLAN.md 5.3). An instrument written to the device
 * interface (device.h): six voices (eight cost the Move too much), each two oscillators of up to five readers, a sub, two filters in SERIES or
 * PARALLEL, three envelopes and two LFOs of its own, and a matrix of eight rows.
 *
 * A table is frames of one cycle each. Forty are made by code (an additive series, a pulse narrowing, a sync, a
 * fold, FM, formants, bits and more), the rest are the track's own sixteen sounds, each cut into frames or into
 * cycles. Each frame is kept ten times, each copy with half the harmonics of the one before, so that a note reads the
 * copy whose harmonics stay under half the sample rate: nothing folds back. The copies are made from each frame's
 * spectrum (a Fourier transform) on a thread that may take the time (wv_serve), when a table is first asked for;
 * where one thread does everything, at once (wv_settle). Until a table is made its oscillator is silent.
 *
 * The voices' controls (envelopes, LFOs, the matrix, the filters' coefficients) are worked out every SUBN frames;
 * the readers, the sub and the filters run each frame. The engine takes no memory: a sound's table is made and
 * freed elsewhere and handed over as ELASTICAT's copies are (elasti.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "waves.h"

#define NWV 6                   /* voices: eight cost the Move too much (docs/M0-AUDIT.md 150) */
#define SUBN 16                 /* frames between the controls' updates */
#define NUNI 5                  /* readers an oscillator has at most */
#define COMBN 2048              /* a comb's line: down to 21.5 Hz */
#define PI 3.14159265358979f

/* ------------------------------------------------------------------ names */
const char *const WV_TAB_NAME[WV_NTAB] = {
    "BASIC", "SINE TO SAW", "PWM", "SAW SYNC", "SQUARE SYNC", "SINE SYNC", "FOLD", "TRI FOLD", "FM 1:1", "FM 2:1",
    "FM 3:1", "FM 1:3", "FEEDBACK FM", "VOWELS", "FORMANT", "ODD HARMS", "EVEN HARMS", "ORGAN", "OCTAVES", "BELL",
    "GLASS", "HARM SWEEP", "COMB", "PHASE DIST", "RESONANT", "RES PULSE", "BIT CRUSH", "STEPS", "BIT PATTERN", "DIGITAL",
    "NOISE CYCLES", "RANDOM WALK", "CHEBYSHEV", "WAVESHAPE", "HALF SINE", "TRI SKEW", "SINE BURST", "TWIN SAW", "DUAL PULSE", "RIPPLE",
    "SOUND 1", "SOUND 2", "SOUND 3", "SOUND 4", "SOUND 5", "SOUND 6", "SOUND 7", "SOUND 8",
    "SOUND 9", "SOUND 10", "SOUND 11", "SOUND 12", "SOUND 13", "SOUND 14", "SOUND 15", "SOUND 16" };
const char *const WV_SRC_NAME[WM_SN] = { "NONE", "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "VELOCITY", "KEY", "MOD WHEEL", "PRESSURE", "RANDOM" };
const char *const WV_DST_NAME[WT_TN] = { "NONE", "A POS", "A AMOUNT", "A PITCH", "A LEVEL", "B POS", "B AMOUNT", "B PITCH", "B LEVEL",
    "PITCH", "SUB LEVEL", "CUTOFF 1", "RES 1", "CUTOFF 2", "RES 2", "PAN", "LEVEL", "LFO 1 RATE", "LFO 2 RATE" };

/* ------------------------------------------------------------------ a table
 * Its frames, ten copies of each: copy L has the harmonics up to 512 >> L, in LEN(L) samples (four or more to the
 * highest harmonic, so reading between two is near enough), one more at the end for the reading past the last. All
 * copies L of the table's frames lie together. Whole numbers, a table's loudest at full scale */
typedef struct {
    int nf;
    float scale;
    int16_t d[];
} wv_tab;
static int LEN(int L) { const int n = 2048 >> L; return n < 64 ? 64 : n; }
static int HARM(int L) { return 512 >> L; }
static long OFF(int nf, int L)                          /* where copy L of frame 0 lies */
{
    long o = 0;
    int j;
    for (j = 0; j < L; j++)
        o += (long)nf * (LEN(j) + 1);
    return o;
}
static long SIZE(int nf) { return OFF(nf, WV_NLEV); }

/* a Fourier transform, in place, n a power of two: sign -1 forward, +1 back (not scaled) */
static void fft(float *re, float *im, int n, int sign)
{
    int i, j, k, len;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        const double a = 2 * 3.14159265358979 / len * sign;
        const float wr = (float)cos(a), wi = (float)sin(a);
        for (i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (k = 0; k < len / 2; k++) {
                const int p = i + k, q = p + len / 2;
                const float tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
                float nr;
                re[q] = re[p] - tr, im[q] = im[p] - ti;
                re[p] += tr, im[p] += ti;
                nr = cr * wr - ci * wi, ci = cr * wi + ci * wr, cr = nr;
            }
        }
    }
}

/* ------------------------------------------------------------------ the forty made by code
 * Each frame is either a spectrum (sr, si: harmonic h is sr[h] cos + si[h] sin ... as x = Re sum S[h] e^(i 2 pi h t),
 * S = sr + i si) or a cycle of WV_FRAME samples, made a spectrum by the transform. u is where the frame lies, 0..1 */
#define NH 1024
static uint32_t lcg(uint32_t *r) { *r = *r * 1664525u + 1013904223u; return *r; }
static float rnd01(uint32_t *r) { return (float)(lcg(r) >> 8) / 16777216.0f; }
static float fr(float x) { return x - floorf(x); }
static float frac1(float x) { x -= floorf(x); return x; }
static float saw(float p) { return 2 * frac1(p) - 1; }
static float sqr(float p) { return frac1(p) < 0.5f ? 1.0f : -1.0f; }
static float tri(float p) { p = frac1(p); return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; }
static float sine(float p) { return sinf(2 * PI * p); }
static float foldt(float x)                             /* folded back into -1..1 as a triangle does */
{
    x = (x + 1) * 0.25f;
    x -= floorf(x);
    return x < 0.5f ? 4 * x - 1 : 3 - 4 * x;
}
static void sinh_(float *sr, float *si, int h, float a) { if (h > 0 && h < NH) si[h] += -a, (void)sr; }     /* a sine of harmonic h, a high */
/* the spectra of the four plain waves, harmonic h */
static float a_saw(int h) { return (h & 1 ? 2.0f : -2.0f) / (PI * (float)h); }
static float a_sqr(int h) { return h & 1 ? 4.0f / (PI * (float)h) : 0; }
static float a_tri(int h) { return h & 1 ? (((h - 1) / 2) & 1 ? -8.0f : 8.0f) / (PI * PI * (float)h * (float)h) : 0; }
/* a formant: how loud harmonic h of 110 Hz is near a peak at f, bandwidth bw */
static float peakat(float hz, float f, float bw) { const float d = (hz - f) / bw; return 1.0f / (1 + d * d); }

static int gen(int id, float u, float *x, float *sr, float *si, int fidx)
{
    const int N = WV_FRAME;
    int n, h;
    uint32_t r;
    memset(sr, 0, sizeof(float) * NH), memset(si, 0, sizeof(float) * NH);
    switch (id) {
    case 0: {                                           /* BASIC: sine, triangle, saw, square, one into the next */
        const float s = u * 3;
        const int seg = s >= 3 ? 2 : (int)s;
        const float w = s - (float)seg;
        for (h = 1; h < NH; h++) {
            const float a0 = seg == 0 ? (h == 1) : seg == 1 ? a_tri(h) : a_saw(h);
            const float a1 = seg == 0 ? a_tri(h) : seg == 1 ? a_saw(h) : a_sqr(h);
            sinh_(sr, si, h, -(a0 * (1 - w) + a1 * w));
        }
        return 1;
    }
    case 1: {                                           /* SINE TO SAW: the saw's harmonics come in, one after another */
        const float top = 1 + u * u * 160;
        for (h = 1; h < NH; h++) {
            const float g = (float)h <= top ? 1 : (float)h < top + 1 ? top + 1 - (float)h : 0;
            if (g > 0)
                sinh_(sr, si, h, -a_saw(h) * g);
        }
        return 1;
    }
    case 15: case 16: {                                 /* ODD and EVEN HARMS: more of them as it goes */
        const float top = 1 + u * 64;
        sinh_(sr, si, 1, -1);
        for (h = 2; h < NH; h++)
            if ((id == 15) == (h & 1) && (float)h <= top * 2)
                sinh_(sr, si, h, -1.0f / (float)h * ((float)h > top * 2 - 2 ? 0.5f : 1));
        return 1;
    }
    case 17: {                                          /* ORGAN: four registrations, one into the next */
        static const int HS[9] = { 1, 2, 3, 4, 5, 6, 8, 10, 12 };
        static const float REG[4][9] = { { 1, 1, 0, 0, 0, 0, 0, 0, 0 }, { 1, 0.8f, 0.6f, 0.5f, 0, 0, 0.3f, 0, 0 }, { 1, 0.6f, 0.8f, 0.4f, 0.5f, 0.4f, 0.5f, 0.3f, 0.3f }, { 0.6f, 1, 0.3f, 0.8f, 0.2f, 0.5f, 0.9f, 0.4f, 0.7f } };
        const float s = u * 3;
        const int seg = s >= 3 ? 2 : (int)s;
        const float w = s - (float)seg;
        for (h = 0; h < 9; h++)
            sinh_(sr, si, HS[h], REG[seg][h] * (1 - w) + REG[seg + 1][h] * w);
        return 1;
    }
    case 18: {                                          /* OCTAVES: 1, 2, 4 .. 64 coming in */
        for (h = 0; h < 7; h++) {
            const float g = u * 7 - (float)h + 1;
            sinh_(sr, si, 1 << h, (g < 0 ? 0 : g > 1 ? 1 : g) / (1 + 0.3f * (float)h));
        }
        return 1;
    }
    case 19: {                                          /* BELL: odd, sparse partials, the high ones rising with it */
        static const int HS[12] = { 1, 3, 5, 7, 11, 13, 17, 19, 23, 29, 37, 47 };
        for (h = 0; h < 12; h++)
            sinh_(sr, si, HS[h], (h < 6 ? 1.0f / (1 + 0.5f * (float)h) : u * (1.2f - 0.07f * (float)h)) * (h == 0 ? 1 : 0.7f));
        return 1;
    }
    case 20: {                                          /* GLASS: a few high partials, weighted upward as it goes */
        static const int HS[7] = { 1, 5, 9, 14, 21, 30, 43 };
        for (h = 0; h < 7; h++)
            sinh_(sr, si, HS[h], h == 0 ? 0.6f : expf(-fabsf((float)h / 6 - u) * 4));
        return 1;
    }
    case 21: {                                          /* HARM SWEEP: one harmonic going up, over the fundamental */
        const float k = 2 + u * 46;
        const int k0 = (int)k;
        sinh_(sr, si, 1, 0.4f);
        sinh_(sr, si, k0, 1 - (k - (float)k0));
        sinh_(sr, si, k0 + 1, k - (float)k0);
        return 1;
    }
    case 22:                                            /* COMB: a saw with notches moving through it */
        for (h = 1; h < NH; h++)
            sinh_(sr, si, h, -a_saw(h) * (0.5f + 0.5f * cosf(2 * PI * (float)h * (0.02f + u * 0.18f))));
        return 1;
    case 13: {                                          /* VOWELS: A E I O U, a voice at 110 Hz */
        static const float F[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
        const float s = u * 4;
        const int seg = s >= 4 ? 3 : (int)s;
        const float w = s - (float)seg;
        for (h = 1; h < 200; h++) {
            const float hz = 110.0f * (float)h;
            float a = 0;
            int k;
            for (k = 0; k < 3; k++) {
                const float f = F[seg][k] * (1 - w) + F[seg + 1][k] * w;
                a += (k == 0 ? 1 : k == 1 ? 0.6f : 0.3f) * peakat(hz, f, 70 + 40 * (float)k);
            }
            sinh_(sr, si, h, a / sqrtf((float)h));
        }
        return 1;
    }
    case 14:                                            /* FORMANT: one peak swept from 200 Hz to 4 kHz over a saw at 110 */
        for (h = 1; h < 200; h++)
            sinh_(sr, si, h, (0.15f + 2 * peakat(110.0f * (float)h, 200 * powf(20, u), 120)) / (float)h * 3);
        return 1;
    case 30: case 39: {                                 /* NOISE CYCLES: random spectra, one into the next. RIPPLE: a saw rippling */
        if (id == 39) {
            for (h = 1; h < NH; h++)
                sinh_(sr, si, h, -a_saw(h) * (1 + 0.9f * sinf(2 * PI * ((float)h / 16 + u))));
            return 1;
        }
        {
            const float s = u * 7;
            const int seg = s >= 7 ? 6 : (int)s;
            const float w = s - (float)seg;
            uint32_t ra = 0x1234567u + 977u * (uint32_t)seg, rb = 0x1234567u + 977u * (uint32_t)(seg + 1);
            for (h = 1; h < 400; h++) {
                const float aa = rnd01(&ra), pa = rnd01(&ra), ab = rnd01(&rb), pb = rnd01(&rb);
                const float re = aa * cosf(2 * PI * pa) * (1 - w) + ab * cosf(2 * PI * pb) * w, im = aa * sinf(2 * PI * pa) * (1 - w) + ab * sinf(2 * PI * pb) * w;
                sr[h] = re / powf((float)h, 0.8f), si[h] = im / powf((float)h, 0.8f);
            }
        }
        return 1;
    }
    }
    /* the rest are cycles */
    r = 0xC0FFEEu + 7919u * (uint32_t)fidx;
    for (n = 0; n < N; n++) {
        const float p = (float)n / (float)N;
        float v = 0;
        switch (id) {
        case 2: v = p < 0.5f - u * 0.48f ? 1.0f : -1.0f; break;                             /* PWM */
        case 3: v = saw(p * (1 + u * 7)); break;                                            /* SAW SYNC */
        case 4: v = sqr(p * (1 + u * 7)); break;                                            /* SQUARE SYNC */
        case 5: v = sine(fr(p * (1 + u * 7))); break;                                       /* SINE SYNC */
        case 6: v = sinf(PI * 0.5f * (1 + u * 9) * sine(p)); break;                         /* FOLD */
        case 7: v = foldt(tri(p) * (1 + u * 7)); break;                                     /* TRI FOLD */
        case 8: v = sinf(2 * PI * p + u * 8 * sine(p)); break;                              /* FM 1:1 */
        case 9: v = sinf(2 * PI * p + u * 6 * sine(2 * p)); break;                          /* FM 2:1 */
        case 10: v = sinf(2 * PI * p + u * 5 * sine(3 * p)); break;                         /* FM 3:1 */
        case 11: v = sinf(6 * PI * p + u * 6 * sine(p)); break;                             /* FM 1:3 */
        case 23: {                                                                          /* PHASE DIST */
            const float d = 0.5f - u * 0.48f, q = p < d ? p * 0.5f / d : 0.5f + (p - d) * 0.5f / (1 - d);
            v = -cosf(2 * PI * q);
            break;
        }
        case 24: v = (1 - p) * sinf(2 * PI * p * (1 + u * 15)); break;                     /* RESONANT */
        case 25: v = (1 - fabsf(2 * p - 1)) * sinf(2 * PI * p * (1 + u * 15)); break;     /* RES PULSE */
        case 26: {                                                                          /* BIT CRUSH */
            const float lv = powf(2, 7 - u * 6.5f);
            v = roundf(sine(p) * lv) / lv;
            break;
        }
        case 27: { const float st = 64 * powf(1.0f / 32, u); v = floorf(p * st) / st * 2 - 1; break; }       /* STEPS */
        case 28: {                                                                          /* BIT PATTERN: 32 bits a frame */
            uint32_t b = 0x9E3779B9u * (uint32_t)(fidx / 4 + 1);
            b ^= b >> 13, b *= 0x5bd1e995u, b ^= b >> 15;
            v = (b >> (int)(p * 32)) & 1u ? 1.0f : -1.0f;
            break;
        }
        case 29: { const int i = n >> 3, k = 1 + fidx / 4; v = (float)(((i * k) ^ (i >> 3)) & 255) / 127.5f - 1; break; }     /* DIGITAL */
        case 31: {                                                                          /* RANDOM WALK: 16 points, one shape into the next */
            const float s = u * 7, w = s - floorf(s), q = p * 16, t = q - floorf(q);
            const int seg = s >= 7 ? 6 : (int)s, i0 = (int)q & 15, i1 = (i0 + 1) & 15;
            float y[2];
            int k;
            for (k = 0; k < 2; k++) {
                uint32_t ra = 0xABCDu + 131u * (uint32_t)(seg + k), j;
                float a = 0, b = 0;
                for (j = 0; j <= (uint32_t)i1 || j <= (uint32_t)i0; j++) {
                    const float vv = rnd01(&ra) * 2 - 1;
                    if (j == (uint32_t)i0) a = vv;
                    if (j == (uint32_t)i1) b = vv;
                }
                y[k] = a + (b - a) * (0.5f - 0.5f * cosf(PI * t));
            }
            v = y[0] * (1 - w) + y[1] * w;
            break;
        }
        case 32: {                                                                          /* CHEBYSHEV: the first orders, more as it goes */
            const float c = cosf(2 * PI * p) * 0.95f, top = 1 + u * 11;
            int k;
            for (k = 1; k <= 12; k++)
                if ((float)k <= top + 1)
                    v += cosf((float)k * acosf(c)) / (float)k * ((float)k > top ? top + 1 - (float)k : 1);
            break;
        }
        case 33: { const float g = 1 + u * 19; v = tanhf(g * sine(p)) / tanhf(g); break; }         /* WAVESHAPE */
        case 34: {                                                                          /* HALF SINE: a sine, made all one side, then half of it */
            const float s = sine(p);
            v = u < 0.5f ? s * (1 - 2 * u) + fabsf(s) * 2 * u : fabsf(s) * (2 - 2 * u) + (s > 0 ? s : 0) * (2 * u - 1) * 2;
            break;
        }
        case 35: { const float k = 0.5f + u * 0.49f; v = p < k ? 2 * p / k - 1 : 1 - 2 * (p - k) / (1 - k); break; }       /* TRI SKEW */
        case 36: { const float w = 1 - u * 0.95f; v = p < w ? sinf(2 * PI * p / w) : 0; break; }  /* SINE BURST */
        case 37: v = 0.6f * (saw(p) + 0.7f * saw(2 * p + u * 0.5f)); break;                 /* TWIN SAW */
        case 38: v = 0.5f * (sqr(p) - sqr(p + u * 0.5f)); break;                            /* DUAL PULSE */
        case 12: {                                                                          /* FEEDBACK FM: run twice round, the second kept */
            static float last;
            if (n == 0) {
                int m;
                last = 0;
                for (m = 0; m < N; m++)
                    last = sinf(2 * PI * (float)m / (float)N + u * 1.6f * last);
            }
            v = last = sinf(2 * PI * p + u * 1.6f * last);
            break;
        }
        default: v = sine(p);
        }
        x[n] = v;
    }
    (void)r;
    return 0;
}

/* a table from its frames' spectra: spec(i, sr, si) fills frame i's. Made as floats, then scaled to whole numbers */
typedef void (*specfn)(void *ctx, int i, float *sr, float *si);
static wv_tab *make(int nf, specfn spec, void *ctx)
{
    const long sz = SIZE(nf);
    wv_tab *t = malloc(sizeof *t + sizeof(int16_t) * (size_t)sz);
    float *f = malloc(sizeof(float) * (size_t)sz), *sr = malloc(sizeof(float) * NH), *si = malloc(sizeof(float) * NH);
    float *re = malloc(sizeof(float) * WV_FRAME), *im = malloc(sizeof(float) * WV_FRAME), pk = 1e-9f;
    long i;
    int k, L;
    if (!t || !f || !sr || !si || !re || !im) {
        free(t), free(f), free(sr), free(si), free(re), free(im);
        return 0;
    }
    for (k = 0; k < nf; k++) {
        spec(ctx, k, sr, si);
        for (L = 0; L < WV_NLEV; L++) {
            const int n = LEN(L), H = HARM(L) < n / 2 ? HARM(L) : n / 2 - 1;
            float *o = f + OFF(nf, L) + (long)k * (n + 1);
            int h, j;
            memset(re, 0, sizeof(float) * (size_t)n), memset(im, 0, sizeof(float) * (size_t)n);
            for (h = 1; h <= H; h++) {
                const float g = h > H * 3 / 4 ? 0.5f + 0.5f * cosf(PI * (float)(h - H * 3 / 4) / (float)(H - H * 3 / 4 + 1)) : 1;     /* the top quarter eased away */
                re[h] = sr[h] * g, im[h] = si[h] * g;
            }
            fft(re, im, n, 1);
            for (j = 0; j < n; j++)
                o[j] = re[j], pk = fabsf(re[j]) > pk ? fabsf(re[j]) : pk;
            o[n] = o[0];
        }
    }
    {   /* every table as loud as another: its fullest copy's frames, on the whole, at the loudness of a saw's 0.5 (a table
         * chosen is as loud as the one before it, a quiet sound's as loud as a loud one's: docs/M0-AUDIT.md 150) */
        double ss = 0;
        const long n0 = (long)nf * (LEN(0) + 1);
        for (i = 0; i < n0; i++)
            ss += (double)f[i] * f[i];
        ss = sqrt(ss / (double)n0);
        t->nf = nf, t->scale = pk / 32000.0f * (ss > 1e-9 ? (float)(0.5 / ss) : 1);
    }
    for (i = 0; i < sz; i++)
        t->d[i] = (int16_t)lrintf(f[i] * 32000.0f / pk);
    free(f), free(sr), free(si), free(re), free(im);
    return t;
}
/* a cycle made a spectrum: x = Re sum S[h] e^(i 2 pi h t) */
static void cyc_spec(const float *x, float *sr, float *si, float *re, float *im)
{
    int h;
    memcpy(re, x, sizeof(float) * WV_FRAME), memset(im, 0, sizeof(float) * WV_FRAME);
    fft(re, im, WV_FRAME, -1);
    for (h = 1; h < NH; h++)
        sr[h] = re[h] * 2.0f / WV_FRAME, si[h] = im[h] * 2.0f / WV_FRAME;
}
typedef struct { int id; float *x, *re, *im; } bctx;
static void built_spec(void *c, int i, float *sr, float *si)
{
    bctx *b = c;
    if (!gen(b->id, (float)i / (WV_NF - 1), b->x, sr, si, i))
        cyc_spec(b->x, sr, si, b->re, b->im);
}
static wv_tab *make_built(int id)
{
    bctx b;
    wv_tab *t;
    b.id = id, b.x = malloc(sizeof(float) * WV_FRAME), b.re = malloc(sizeof(float) * WV_FRAME), b.im = malloc(sizeof(float) * WV_FRAME);
    t = b.x && b.re && b.im ? make(WV_NF, built_spec, &b) : 0;
    free(b.x), free(b.re), free(b.im);
    return t;
}

/* a built-in table's frame at u (0..1) in n points, from its first n / 2 harmonics, its peak at 1: a picture of it
 * with no table made (the page's large view, core/view.c w_wthumbs) */
int wv_thumb_built(int id, float u, float *out, int n)
{
    static float x[WV_FRAME], re[WV_FRAME], im[WV_FRAME], sr[NH], si[NH];
    float pk = 1e-6f;
    int i, h;
    if (id < 0 || id >= WV_NBUILT || n <= 0)
        return 0;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    if (!gen(id, u, x, sr, si, (int)lroundf(u * (float)(WV_NF - 1))))
        cyc_spec(x, sr, si, re, im);
    for (i = 0; i < n; i++) {
        const float p = (float)i / (float)n;
        float v = 0;
        for (h = 1; h <= n / 2 && h < NH; h++)
            v += sr[h] * cosf(2 * PI * (float)h * p) - si[h] * sinf(2 * PI * (float)h * p);
        out[i] = v, pk = fabsf(v) > pk ? fabsf(v) : pk;
    }
    for (i = 0; i < n; i++)
        out[i] /= pk;
    return 1;
}

/* ------------------------------------------------------------------ a sound made a table
 * FRAMES: cut into frames of WV_FRAME (at most WV_MAXF, spread through it if there are more; a sound shorter than one
 * frame is stretched to one). CYCLES: 64 places through it, at each one cycle found (where the sound is most like
 * itself a little later) and stretched to a frame. One channel: a stereo sound's two are added */
typedef struct { const float *d, *r; int n, cut; } sctx;
static float at(const sctx *s, float i)
{
    int a;
    float w;
    i = i < 0 ? 0 : i;                                  /* (before the start is the start: nothing is made up past it) */
    a = (int)i;
    if (a >= s->n - 1)
        return s->r ? 0.5f * (s->d[s->n - 1] + s->r[s->n - 1]) : s->d[s->n - 1];
    w = i - (float)a;
    return s->r ? 0.5f * ((s->d[a] + s->r[a]) * (1 - w) + (s->d[a + 1] + s->r[a + 1]) * w) : s->d[a] * (1 - w) + s->d[a + 1] * w;
}
static int sound_frames(const sctx *s) { return s->cut == WC_CYCLES ? 64 : s->n < 2 * WV_FRAME ? 1 : s->n / WV_FRAME > WV_MAXF ? WV_MAXF : s->n / WV_FRAME; }
/* the length of a cycle about place a: the shortest lag at which the sound is nearly as like itself as anywhere, sought
 * coarsely (every fourth sample) and then exactly */
static float period(const sctx *s, int a)
{
    enum { W = 1024 };
    float best = 0;
    int lag, bl = 0, k;
    float corr[520];
    if (a + 2 * W * 2 > s->n)
        a = s->n - 4 * W > 0 ? s->n - 4 * W : 0;
    for (lag = 8; lag < 512; lag++) {                  /* every fourth sample: lags 32 to 2048 */
        double c = 0, e0 = 0, e1 = 0;
        for (k = 0; k < W; k += 2) {
            const float x0 = at(s, (float)(a + 4 * k)), x1 = at(s, (float)(a + 4 * (k + lag)));
            c += x0 * x1, e0 += x0 * x0, e1 += x1 * x1;
        }
        corr[lag] = e0 > 0 && e1 > 0 ? (float)(c / sqrt(e0 * e1)) : 0;
        best = corr[lag] > best ? corr[lag] : best;
    }
    for (lag = 9; lag < 511; lag++)                     /* the first peak nearly as high as the highest */
        if (corr[lag] >= best * 0.92f && corr[lag] >= corr[lag - 1] && corr[lag] >= corr[lag + 1]) {
            bl = lag;
            break;
        }
    if (!bl || best < 0.3f)
        return WV_FRAME;                                /* no pitch to it: a frame's length */
    {
        float bc = -2;
        int fine = 4 * bl;
        for (lag = 4 * bl - 4; lag <= 4 * bl + 4; lag++) {
            double c = 0, e0 = 0, e1 = 0;
            for (k = 0; k < 2 * W; k++) {
                const float x0 = at(s, (float)(a + k)), x1 = at(s, (float)(a + k + lag));
                c += x0 * x1, e0 += x0 * x0, e1 += x1 * x1;
            }
            if (e0 > 0 && e1 > 0 && c / sqrt(e0 * e1) > bc)
                bc = (float)(c / sqrt(e0 * e1)), fine = lag;
        }
        return (float)fine;
    }
}
typedef struct { sctx s; int nf; float *x, *re, *im; } uctx;
static void sound_spec(void *c, int i, float *sr, float *si)
{
    uctx *u = c;
    const sctx *s = &u->s;
    int j;
    if (s->cut == WC_CYCLES) {
        const int a = s->n > 8192 ? (int)((long)i * (s->n - 8192) / (u->nf - 1)) : 0;
        const float p = period(s, a);
        for (j = 0; j < WV_FRAME; j++)
            u->x[j] = at(s, (float)a + p * (float)j / WV_FRAME);
        for (j = 0; j < 64; j++) {                      /* its ends met: the last 64 eased into what comes before the first */
            const float w = (float)j / 64;
            u->x[WV_FRAME - 64 + j] = u->x[WV_FRAME - 64 + j] * (1 - w) + at(s, (float)a - p * (64 - j) / WV_FRAME) * w;
        }
    } else if (u->nf == 1)
        for (j = 0; j < WV_FRAME; j++)
            u->x[j] = at(s, (float)j * (float)(s->n - 1) / WV_FRAME);
    else {
        const long a = s->n / WV_FRAME > WV_MAXF ? (long)i * (s->n - WV_FRAME) / (u->nf - 1) : (long)i * WV_FRAME;
        for (j = 0; j < WV_FRAME; j++)
            u->x[j] = at(s, (float)(a + j));
    }
    cyc_spec(u->x, sr, si, u->re, u->im);
}
static wv_tab *make_sound(const float *d, const float *r, int n, int cut)
{
    uctx u;
    wv_tab *t;
    u.s.d = d, u.s.r = r, u.s.n = n, u.s.cut = cut, u.nf = sound_frames(&u.s);
    u.x = malloc(sizeof(float) * WV_FRAME), u.re = malloc(sizeof(float) * WV_FRAME), u.im = malloc(sizeof(float) * WV_FRAME);
    t = u.x && u.re && u.im ? make(u.nf, sound_spec, &u) : 0;
    free(u.x), free(u.re), free(u.im);
    return t;
}

/* ------------------------------------------------------------------ the tables, asked for and made
 * The forty made by code are made once, when first asked for, and kept: BT, never freed. A sound's is made again when
 * the sound or TABLE CUT changes, and handed over as ELASTICAT's copies are: the thread that makes the sound asks
 * (ASK, between two counts of ASKSEQ), wv_serve makes it and leaves it in NEW, the thread that makes the sound takes
 * it and puts the one it had by (d_trash) */
static wv_tab *volatile BT[WV_NBUILT];
static volatile int BWANT[WV_NBUILT];
typedef struct { const float *d, *r; int n, cut; } wv_ask;
typedef struct { wv_ask of; wv_tab *t; } wv_snd;
static wv_ask ASK[FD_NT][WV_NSOUND];
static volatile uint32_t ASKSEQ[FD_NT][WV_NSOUND];
static wv_snd *volatile NEW[FD_NT][WV_NSOUND];
static void *WST[FD_NT];
static int sameask(const wv_ask *a, const wv_ask *b) { return a->d == b->d && a->r == b->r && a->n == b->n && a->cut == b->cut; }

int d_trash_hold(void);
void d_trash_release(void);
static int serve_built(int all)                         /* (only ever one thread here: wv_serve holds the bin) */
{
    int i, made = 0;
    for (i = 0; i < WV_NBUILT && (all || !made); i++)
        if (BWANT[i] && !__atomic_load_n(&BT[i], __ATOMIC_ACQUIRE)) {
            wv_tab *t = make_built(i);
            if (t)
                __atomic_store_n(&BT[i], t, __ATOMIC_RELEASE);
            BWANT[i] = 0, made = 1;
        }
    return made;
}
/* Tables are made here. On the Move it is called from more than one thread (the loop that draws the screen, and the one
 * that loads sounds), so holding the bin is what keeps it to one at a time; and it makes one table a call, so the
 * screen is held up by one at most. all: the page's and the tests' one thread, which makes everything asked for */
static void serve(int all)
{
    static uint32_t done[FD_NT][WV_NSOUND];
    int t, k;
    if (!d_trash_hold())                                /* sounds are being freed, or another thread is here: the next time round */
        return;
    if (serve_built(all) && !all) {
        d_trash_release();
        return;
    }
    for (t = 0; t < FD_NT; t++)
        for (k = 0; k < WV_NSOUND; k++) {
            const uint32_t seq = __atomic_load_n(&ASKSEQ[t][k], __ATOMIC_ACQUIRE);
            wv_ask a;
            wv_snd *mk, *old;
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
            if (!(mk = malloc(sizeof *mk)))
                continue;
            mk->of = a, mk->t = make_sound(a.d, a.r, a.n, a.cut);
            if (!mk->t) {
                free(mk);
                continue;
            }
            done[t][k] = seq;
            old = __atomic_exchange_n(&NEW[t][k], mk, __ATOMIC_ACQ_REL);
            if (old)
                free(old->t), free(old);                /* one made before and never taken */
            if (!all) {
                d_trash_release();
                return;
            }
        }
    d_trash_release();
}
void wv_serve(void) { serve(0); }

/* ------------------------------------------------------------------ the instrument */
typedef struct { int stage; float v; } wenv;            /* stage: 0 attack, 1 decay and sustain, 2 release, 3 done */
typedef struct { float ic1, ic2; } svf;
typedef struct {
    int on, gate, pitch, slid;
    uint32_t age, mask[(FD_NINSTV + 31) / 32];
    float vel, rnd, lv[WV_NP];
    float semi, target;
    float ph[2][NUNI], sph, last[2];                    /* each reader's phase; the sub's; each oscillator's sound the frame before (FM) */
    float ugl[2][NUNI], ugr[2][NUNI], udt[2][NUNI];     /* each reader's level on each side as it is now, and its speed: eased, so a reader */
    int ugset;                                          /* the cap takes away fades out, not off (review E3); set once the voice has begun */
    wenv e[3];
    float lph[2], lsh[2], lval[2];                      /* each LFO's phase (KEY), its held step (S&H), where it is now */
    float mod[WT_TN], lmul[2];                          /* what the matrix adds now; the LFOs' rates as it moves them */
    float amp;                                          /* the level at the end of the last block */
    float cutk[2];                                      /* each filter's cutoff now, in CUTOFF's measure (0..1), for the picture (docs/DEVICES-PLAN.md 9.5) */
    svf f[2][2][2];                                     /* filter, stage, side */
    float comb[2][2][COMBN];
    int cw;
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    uint32_t hid;                                       /* its note's number (core.h, md_nid); 0 once it has gone on to another key */
    uint32_t rng;
} wv_voice;
typedef struct {
    wv_voice v[NWV];
    int track;                                          /* t + 1 */
    uint32_t age, idle;
    int stack[16], nstack, held;
    float last;
    float fph[2];                                       /* the LFOs' phase where they run FREE: all voices together */
    wv_tab *snd[WV_NSOUND];                             /* the tables made of its sounds */
    wv_ask asked[WV_NSOUND];
    int8_t turn;
    float view[WV_VIEW];
    uint32_t rng;
} waves_t;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, clamp01(v)); }
static float coef(float ms, float rate) { return 1.0f - expf(-3.0f / (ms * 0.001f * rate)); }
static float coef_n(float ms, float rate, float n) { return 1.0f - expf(-n / (ms * 0.001f * rate)); }
static float sat(float x)
{
    x = x < -3 ? -3 : x > 3 ? 3 : x;
    return x * (27 + x * x) / (27 + 9 * x * x);
}
static float noise(uint32_t *r)
{
    *r = *r * 1664525u + 1013904223u;
    return (float)(int32_t)*r / 2147483648.0f;
}
static float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1;
    }
    if (t > 1 - dt) {
        t = (t - 1) / dt;
        return t * t + t + t + 1;
    }
    return 0;
}

void wv_bind(void *state, int t) { waves_t *z = state; z->track = t + 1; WST[t & (FD_NT - 1)] = z; }
void wv_unbind(void *state)
{
    waves_t *z = state;
    int k;
    if (z->track && WST[(z->track - 1) & (FD_NT - 1)] == z)
        WST[(z->track - 1) & (FD_NT - 1)] = 0;
    for (k = 0; k < WV_NSOUND; k++)
        if (z->snd[k])
            d_trash(z->snd[k]), z->snd[k] = 0;
}
/* the engine begun again (d_init, not on the thread that makes the sound, before the states are freed): the tables
 * each state holds, and those made and never taken, are freed; the states it knew are gone. The forty stay */
void wv_forget(void)
{
    int t, k;
    for (t = 0; t < FD_NT; t++)
        for (k = 0; k < WV_NSOUND; k++) {
            waves_t *z = WST[t];
            wv_snd *g;
            if (z && z->snd[k])
                free(z->snd[k]), z->snd[k] = 0;
            g = __atomic_exchange_n(&NEW[t][k], (wv_snd *)0, __ATOMIC_ACQ_REL);
            if (g)
                free(g->t), free(g);
        }
    memset(WST, 0, sizeof WST);
}

/* the table an oscillator reads: 0 if it is not made yet (it is asked for) */
static const wv_tab *table(waves_t *z, int tab)
{
    if (tab < 0)
        tab = 0;
    if (tab < WV_NBUILT) {
        const wv_tab *t = __atomic_load_n(&BT[tab], __ATOMIC_ACQUIRE);
        if (!t)
            BWANT[tab] = 1;
        return t;
    }
    tab -= WV_NBUILT;
    return tab < WV_NSOUND ? z->snd[tab] : 0;
}
int wv_place_holds(int t, int k)
{
    t &= FD_NT - 1;
    return k >= 0 && k < WV_NSOUND && strcmp(P.t[t].slot[k].path, "builtin:16") && d_sample_data(t, k) && d_sample_frames(t, k) >= 64;
}
/* On the thread that makes the sound: is the sound in place k still the one its table is of? If not, it is asked for;
 * and one that has been made is taken. A place that holds the starter sound holds nothing */
static void sound1(waves_t *z, int k, int cut)
{
    const int t = (z->track - 1) & (FD_NT - 1);
    wv_ask now;
    wv_snd *got;
    memset(&now, 0, sizeof now);
    if (strcmp(P.t[t].slot[k].path, "builtin:16"))     /* (the starter sound a synth track's places are given: nothing, for WAVES, in the first too) */
        now.d = d_sample_data(t, k), now.n = d_sample_frames(t, k);
    if (now.d && now.n >= 64)
        now.r = d_sample_right(t, k), now.cut = cut;
    else
        now.d = 0, now.n = 0;
    if (!sameask(&now, &z->asked[k])) {
        const uint32_t seq = ASKSEQ[t][k];
        __atomic_store_n(&ASKSEQ[t][k], seq + 1, __ATOMIC_RELEASE);
        ASK[t][k] = now;
        __atomic_store_n(&ASKSEQ[t][k], seq + 2, __ATOMIC_RELEASE);
        z->asked[k] = now;
        if (!now.d && z->snd[k])
            d_trash(z->snd[k]), z->snd[k] = 0;
    }
    if (!__atomic_load_n(&NEW[t][k], __ATOMIC_ACQUIRE))
        return;
    got = __atomic_exchange_n(&NEW[t][k], 0, __ATOMIC_ACQ_REL);
    if (!got)
        return;
    if (sameask(&got->of, &z->asked[k])) {
        if (z->snd[k])
            d_trash(z->snd[k]);
        z->snd[k] = got->t;
    } else
        d_trash(got->t);
    d_trash(got);
}
/* the places its two TABLEs name (as the values have them, and as the newest voice's locks do) are looked at, and
 * one more in turn */
static void sounds(waves_t *z, const float *b, int all)
{
    const int cut = (int)b[WV_TCUT];
    int k, want[4] = { (int)b[WV_A(WV_TAB)] - WV_NBUILT, (int)b[WV_B(WV_TAB)] - WV_NBUILT, -1, -1 };
    if (!z->track)
        return;
    {
        const wv_voice *nv = 0;
        for (k = 0; k < NWV; k++)
            if (z->v[k].on && (!nv || z->v[k].age > nv->age))
                nv = &z->v[k];
        if (nv)
            want[2] = (int)nv->lv[WV_A(WV_TAB)] - WV_NBUILT, want[3] = (int)nv->lv[WV_B(WV_TAB)] - WV_NBUILT;
    }
    if (all) {
        for (k = 0; k < WV_NSOUND; k++)
            sound1(z, k, cut);
        return;
    }
    for (k = 0; k < 4; k++)
        if (want[k] >= 0 && want[k] < WV_NSOUND)
            sound1(z, want[k], cut);
    z->turn = (int8_t)((z->turn + 1) & (WV_NSOUND - 1));
    sound1(z, z->turn, cut);
}
/* Where one thread does everything (the page's engine, the checks): after a command each WAVES' tables are asked
 * about and made at once, so the next sound made has them */
void wv_settle(void)
{
    int t, k;
    for (t = 0; t < FD_NT; t++)
        if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_WAVES) {     /* (a WAVES not yet sounded has no state, but its tables are made) */
            const float *b = P.t[t].synth;
            for (k = 0; k < 2; k++) {
                const int tab = (int)b[k * WV_OSCN + WV_TAB];
                if (tab >= 0 && tab < WV_NBUILT)
                    BWANT[tab] = 1;
            }
            if (WST[t])
                sounds(WST[t], b, 1);
        }
    serve(1);
    for (t = 0; t < FD_NT; t++)
        if (WST[t] && P.t[t].engine == EN_WAVES)
            sounds(WST[t], P.t[t].synth, 1);
}

#define SP(i) ((v->mask[(i) >> 5] >> ((i) & 31)) & 1u ? v->lv[i] : b[i])

static void push(waves_t *z, int pitch)
{
    int k;
    for (k = 0; k < z->nstack; k++)
        if (z->stack[k] == pitch)
            memmove(&z->stack[k], &z->stack[k + 1], sizeof(int) * (size_t)(--z->nstack - k)), k--;
    if (z->nstack == 16)
        memmove(&z->stack[0], &z->stack[1], sizeof(int) * 15), z->nstack--;
    z->stack[z->nstack++] = pitch;
}
static void unstack(waves_t *z, int pitch)
{
    int k;
    for (k = 0; k < z->nstack; k++)
        if (z->stack[k] == pitch)
            memmove(&z->stack[k], &z->stack[k + 1], sizeof(int) * (size_t)(--z->nstack - k)), k--;
}
static void locks(wv_voice *v, const fd_noteon *q)
{
    int i;
    memset(v->mask, 0, sizeof v->mask);
    if (q->lockw) {
        memcpy(v->mask, q->lockw, sizeof v->mask);
        for (i = 0; i < WV_NP; i++)
            if ((q->lockw[i >> 5] >> (i & 31)) & 1u)
                v->lv[i] = q->lockv[i];
    } else if (q->lockmask) {
        v->mask[0] = q->lockmask;
        for (i = 0; i < 32; i++)
            if ((q->lockmask >> i) & 1u)
                v->lv[i] = q->lockv[i];
    }
}
/* a voice begins, or goes on to another key (legato: no new attack) */
static void start(waves_t *z, wv_voice *v, const float *b, const fd_noteon *q, int pitch, float from, int retrig)
{
    int k, j;
    if (!v->rng)
        v->rng = 0x9E3779B9u * (uint32_t)(v - z->v + 1);
    if (!v->on) {
        memset(v->f, 0, sizeof v->f), memset(v->comb, 0, sizeof v->comb);
        v->amp = 0, v->last[0] = v->last[1] = 0, v->ugset = 0;
        for (k = 0; k < 2; k++)
            for (j = 0; j < NUNI; j++)
                v->ph[k][j] = j ? (float)(noise(&v->rng) * 0.5f + 0.5f) : 0;
        v->sph = 0;
    }
    v->on = 1, v->gate = 1, v->pitch = pitch, v->slid = 0, v->age = ++z->age;
    v->target = (float)pitch;
    v->semi = from >= 0 && b[WV_GLIDE] > 0.001f ? from : (float)pitch;
    if (q) {
        v->vel = (float)q->vel / 127.0f, v->ch = q->chan, v->hid = md_nid;
        locks(v, q);
    }
    if (retrig) {
        v->rnd = noise(&v->rng);
        for (k = 0; k < 3; k++)
            v->e[k].stage = 0;
        for (k = 0; k < 2; k++)                         /* KEY: each note from the start; FREE: where the LFO is running */
            v->lph[k] = SP(WV_L1KEY + 3 * k) >= 0.5f ? 0 : z->fph[k], v->lsh[k] = noise(&v->rng), v->lmul[k] = 1;
    }
}
static wv_voice *newest_held(waves_t *z)
{
    wv_voice *best = 0;
    int k;
    for (k = 0; k < NWV; k++)
        if (z->v[k].on && z->v[k].gate && (!best || z->v[k].age > best->age))
            best = &z->v[k];
    return best;
}
static void wv_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    waves_t *z = state;
    const float *b = x->v;
    const int mode = (int)b[WV_MODE], pitch = q->pitch;
    wv_voice *v = 0;
    float from;
    int k;
    z->idle = 0;
    if (q->slide && newest_held(z)) {                   /* a slide: the sounding note goes on to this one, no new attack */
        v = newest_held(z);
        v->pitch = pitch, v->target = (float)pitch, v->vel = (float)q->vel / 127.0f, v->slid = 1, v->ch = q->chan, v->hid = 0;
        push(z, pitch);
        z->last = (float)pitch, z->held++;
        return;
    }
    z->held++;
    from = z->nstack ? (float)z->stack[z->nstack - 1] : z->last > 0 ? z->last : -1;
    push(z, pitch);
    if (mode != WV_POLY) {                              /* MONO and LEGATO: one voice; LEGATO starts again only from no key held */
        v = &z->v[0];
        start(z, v, b, q, pitch, v->on ? v->semi : from, mode == WV_MONO || z->held == 1 || !v->gate);
        z->last = (float)pitch;
        return;
    }
    for (k = 0; k < NWV; k++)                           /* a voice at rest, else the oldest let go, else the oldest */
        if (!z->v[k].on && (!v || z->v[k].age < v->age))
            v = &z->v[k];
    if (!v)
        for (k = 0; k < NWV; k++)
            if (!z->v[k].gate && (!v || z->v[k].age < v->age))
                v = &z->v[k];
    if (!v)
        for (v = &z->v[0], k = 1; k < NWV; k++)
            if (z->v[k].age < v->age)
                v = &z->v[k];
    start(z, v, b, q, pitch, z->last > 0 ? z->last : -1, 1);
    z->last = (float)pitch;
}
static void let_go(wv_voice *v)
{
    int k;
    v->gate = 0;
    for (k = 0; k < 3; k++)
        if (v->e[k].stage < 2)
            v->e[k].stage = 2;
}
static void wv_off(void *state, const fd_inctx *x, int pitch)
{
    waves_t *z = state;
    int k;
    if (z->held > 0)
        z->held--;
    unstack(z, pitch);
    if ((int)x->v[WV_MODE] != WV_POLY) {
        wv_voice *v = &z->v[0];
        for (k = 1; k < NWV; k++)                       /* voices started while MODE was POLY: their keys still end them */
            if (z->v[k].on && z->v[k].gate && z->v[k].pitch == pitch)
                let_go(&z->v[k]);
        if (z->nstack) {                                /* back to the key still held, with no new attack */
            v->pitch = z->stack[z->nstack - 1], v->target = (float)v->pitch, v->ch = md_each_of(z->track - 1, v->pitch), v->hid = 0;
            return;
        }
        if (v->on && v->gate)
            let_go(v);
        return;
    }
    for (k = 0; k < NWV; k++)
        if (z->v[k].on && z->v[k].gate && z->v[k].pitch == pitch)
            let_go(&z->v[k]);
}
/* the note struck at that key still sounds, its key held (dsp.c d_held: 809). In MONO and LEGATO any key on the stack is held by the one voice */
int wv_held(const void *state, int key)
{
    const waves_t *z = state;
    int k, mono = 0;
    for (k = 0; k < z->nstack && z->track; k++)
        mono |= z->stack[k] == key && (int)P.t[z->track - 1].synth[WV_MODE] != WV_POLY;
    for (k = 0; k < NWV; k++)
        if (z->v[k].on && z->v[k].gate && (z->v[k].pitch == key || (mono && !k)) && (z->v[k].e[0].stage == 0 || z->v[k].e[0].v > 0.001f))
            return 1;
    return 0;
}
static void wv_all_off(void *state)
{
    waves_t *z = state;
    int k;
    for (k = 0; k < NWV; k++)
        if (z->v[k].on && z->v[k].gate)
            let_go(&z->v[k]);
    z->held = 0, z->nstack = 0;
}
static void wv_lockw(void *state, const uint32_t *bits, const float *lv)
{
    waves_t *z = state;
    int k, i;
    for (k = 0; k < NWV; k++)                           /* a step with locks and no note: the notes sounding take them */
        if (z->v[k].on && md_lk(z->v[k].pitch, z->v[k].ch, z->v[k].hid))
            for (i = 0; i < WV_NP; i++)
                if ((bits[i >> 5] >> (i & 31)) & 1u) {
                    if (md_free(lv[i])) z->v[k].mask[i >> 5] &= ~(1u << (i & 31));
                    else z->v[k].mask[i >> 5] |= 1u << (i & 31), z->v[k].lv[i] = lv[i];
                }
}

/* an envelope over m frames: ca, cd, cr its speeds for that many */
static float env_run(wenv *e, float ca, float cd, float s, float cr)
{
    if (e->stage == 0) {
        e->v += (1.3f - e->v) * ca;
        if (e->v >= 1)
            e->v = 1, e->stage = 1;
    } else if (e->stage == 1)
        e->v += (s - e->v) * cd;
    else if (e->stage == 2) {
        e->v -= e->v * cr;
        if (e->v < 1e-4f)
            e->v = 0, e->stage = 3;
    }
    return e->v;
}
static float lfo_wave(int w, float p, float sh)
{
    switch (w) {
    case WL_TRI: return 4 * fabsf(p - 0.5f) - 1;
    case WL_SAW: return 1 - 2 * p;
    case WL_SQR: return p < 0.5f ? 1.0f : -1.0f;
    case WL_SH: return sh;
    default: return sinf(2 * PI * p);
    }
}
/* a reader's place in its cycle, its WARP done: BEND pushes the cycle toward its start, MIRROR plays it there and back,
 * SYNC restarts it, PWM squeezes its first half; FOLD and FM work on the sound and the phase elsewhere */
static float sinq(float x)                              /* sin(pi / 2 * x), near enough (within 0.1 %) and without sinf: FOLD calls it for every reader */
{
    float p = x * 0.25f, y;
    p -= floorf(p);
    p = p < 0.5f ? p : p - 1;
    y = 8 * p - 16 * p * fabsf(p);
    return y + 0.225f * (y * fabsf(y) - y);
}
static float warp(int w, float a, float p)
{
    switch (w) {
    case WW_BEND: { const float k = a * 15; return (1 + k) * p / (1 + k * p); }
    case WW_MIRROR: { const float m = 1 - a * 0.5f; return p < m ? p / m : (1 - p) / (1 - m); }
    case WW_SYNC: { const float q = p * (1 + a * 7); return q - floorf(q); }
    case WW_PWM: { const float wd = 0.5f - a * 0.49f; return p < wd ? p * 0.5f / wd : 0.5f + (p - wd) * 0.5f / (1 - wd); }
    default: return p;
    }
}
/* how much faster than its pitch a warped cycle is read at its quickest: the copy is chosen for that */
static float warp_speed(int w, float a)
{
    switch (w) {
    case WW_BEND: return 1 + a * 15;
    case WW_MIRROR: {                                   /* the faster of its two halves: the way there and the way back */
        const float m = 1 - a * 0.5f, back = 1 - m > 0.125f ? 1 / (1 - m) : 8;     /* (a back half shorter than an eighth is read as a jump, as SYNC's is) */
        return 1 / m > back ? 1 / m : back;
    }
    case WW_SYNC: return 1 + a * 7;
    case WW_PWM: return 0.5f / (0.5f - a * 0.49f);
    case WW_FOLD: return 1 + a * 3;
    case WW_FM: return 1 + a * 4;
    default: return 1;
    }
}
static int level_of(float dt)                           /* the copy whose harmonics stay under half the rate */
{
    int L = 0;
    while (L < WV_NLEV - 1 && (float)HARM(L) * dt > 0.5f)
        L++;
    return L;
}
static float rd(const int16_t *d, int n, float p)       /* copy of n samples (a power of two), at p 0..1: a curve through four of */
{                                                       /* them, not a line through two, whose corners fold back as noise (review E4) */
    const float i = p * (float)n, t = i - (float)(int)i;
    const int a = (int)i, m = n - 1;
    const float y0 = d[(a - 1) & m], y1 = d[a], y2 = d[a + 1], y3 = d[(a + 2) & m];
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}
static float rd2(const int16_t *d0, const int16_t *d1, float w, int n, float p)  /* between two frames: the four points blended, then one curve */
{
    const float i = p * (float)n, t = i - (float)(int)i;
    const int a = (int)i, m = n - 1, ia = (a - 1) & m, ic = (a + 2) & m;
    const float y0 = d0[ia] + w * (float)(d1[ia] - d0[ia]), y1 = d0[a] + w * (float)(d1[a] - d0[a]);
    const float y2 = d0[a + 1] + w * (float)(d1[a + 1] - d0[a + 1]), y3 = d0[ic] + w * (float)(d1[ic] - d0[ic]);
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}
/* a filter over one frame: TYPE, the stage's coefficients, a comb's line */
typedef struct { int type, two, comb; float a1, a2, a3, k, drive, dg, cd, cfb; } fcoef;
static float svf_run(svf *s, const fcoef *c, float x)
{
    const float v3 = x - s->ic2, v1 = c->a1 * s->ic1 + c->a2 * v3, v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2 * v1 - s->ic1, s->ic2 = 2 * v2 - s->ic2;
    switch (c->type) {
    case WF_BAND: return v1 * c->k;
    case WF_HIGH: return x - c->k * v1 - v2;
    case WF_NOTCH: return x - c->k * v1;
    default: return v2;
    }
}
static float filt(wv_voice *v, int f, int side, const fcoef *c, float x)
{
    if (c->drive > 0)
        x = sat(x * c->dg) / (1 + c->drive);
    if (c->comb) {                                      /* COMB: the line fed back on itself (24: with its sign turned) */
        float *ln = v->comb[f][side];
        const float rp = (float)(v->cw + COMBN) - c->cd;     /* (never below nothing: the index wraps round the line) */
        const int a = (int)rp;
        const float w = rp - (float)a, y0 = ln[a & (COMBN - 1)], y1 = ln[(a + 1) & (COMBN - 1)];
        const float y = x + c->cfb * (y0 + (y1 - y0) * w);
        ln[v->cw & (COMBN - 1)] = y;
        return y * (1 - fabsf(c->cfb));                 /* (its peak no louder than what comes in: two in a row cannot reach 33, review E2) */
    }
    x = svf_run(&v->f[f][0][side], c, x);
    return c->two ? svf_run(&v->f[f][1][side], c, x) : x;
}
static void coefs(fcoef *c, int type, int slope, float hz, float res, float drive, float sr)
{
    const float g = tanf(PI * (hz < 10 ? 10 : hz > 0.45f * sr ? 0.45f * sr : hz) / sr);
    c->type = type, c->two = slope, c->comb = type == WF_COMB;
    c->k = 2 - 1.94f * clamp01(res) * (slope ? 0.8f : 1);
    c->a1 = 1 / (1 + g * (g + c->k)), c->a2 = g * c->a1, c->a3 = g * c->a2;
    c->drive = drive, c->dg = 1 + drive * 8;
    c->cd = sr / (hz < 22 ? 22 : hz), c->cd = c->cd > COMBN - 2 ? COMBN - 2 : c->cd < 2 ? 2 : c->cd;
    c->cfb = clamp01(res) * 0.97f * (slope ? -1 : 1);
}

static int wv_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    waves_t *z = state;
    const float *b = x->v;
    const float sr = x->rate > 0 ? x->rate : (float)FD_SR;
    const int t = z->track - 1;

    const float wheel = t >= 0 ? md_expr(t, XS_WHEEL) : 0, press = t >= 0 ? md_expr(t, XS_PRESS) : 0;
    const wv_tab *tb[2];
    int i0, k, j, voices = 0, readers = 0, cap = NUNI;
    if (!z->rng)
        z->rng = 0x2545F491u;
    sounds(z, b, 0);
    for (k = 0; k < NWV; k++)
        voices += z->v[k].on;
    if (!voices) {
        z->view[0] = 0;
        return 0;
    }
    {   /* readers asked for: each sounding voice's UNISON of each oscillator that can be heard (its LEVEL, or a matrix
         * row on it), as the voice plays it, a step's lock included. More than the Move holds: UNISON comes down for
         * all of them, to the most that keeps the sum within WV_READERS (one a voice and oscillator at the least) */
        int ask[NWV][2], c;
        for (k = 0; k < NWV; k++) {
            const wv_voice *const v = &z->v[k];
            int o, r;
            ask[k][0] = ask[k][1] = 0;
            if (!v->on)
                continue;
            for (o = 0; o < 2; o++) {
                const int B = o * WV_OSCN, u = (int)SP(B + WV_UNI);
                int heard = SP(B + WV_OLEVEL) > 0 || (int)SP((1 - o) * WV_OSCN + WV_WARP) == WW_FM;   /* (read for the other's FM, heard or not) */
                for (r = 0; r < WV_NROW && !heard; r++)
                    heard = (int)SP(WV_M0 + 3 * r) > WM_NONE && (int)SP(WV_M0 + 3 * r + 1) == (o ? WT_BLEVEL : WT_ALEVEL);
                ask[k][o] = heard ? (u < 1 ? 1 : u > NUNI ? NUNI : u) : 0;
                readers += ask[k][o];
            }
        }
        for (cap = NUNI; cap > 1 && readers > WV_READERS; cap--) {
            for (readers = 0, k = 0; k < NWV; k++)
                for (c = 0; c < 2; c++)
                    readers += ask[k][c] < cap - 1 ? ask[k][c] : cap - 1;
        }
    }
    for (k = 0; k < 2; k++)                             /* where a FREE LFO is: a voice starts there */
        z->fph[k] += expmap(WV_LR_LO, WV_LR_HI, b[WV_L1RATE + 3 * k]) * (float)n / sr, z->fph[k] -= floorf(z->fph[k]);
    for (k = 0; k < NWV; k++) {
        wv_voice *const v = &z->v[k];
        int o;
        if (!v->on)
            continue;
        float lrate[2], ec[3][3], gms, gcoef, gslide, lvdb, oscf[2], detf[2][NUNI], ldet[2], hz0[2], kf2, rm = 0;
        for (o = 0; o < 2; o++)
            tb[o] = table(z, (int)SP(o * WV_OSCN + WV_TAB));
        /* What the voice's values alone decide is worked out once a block, not at every SUBN samples: these call exp
         * and pow, which cost the Move most of WAVES' time (docs/M0-AUDIT.md 150) */
        for (o = 0; o < 2; o++) {
            const int B = o * WV_OSCN, nu0 = (int)SP(B + WV_UNI) < 1 ? 1 : (int)SP(B + WV_UNI) > NUNI ? NUNI : (int)SP(B + WV_UNI), nu = nu0 > cap ? cap : nu0;
            const float det = SP(B + WV_DET) * WV_DET_HI;
            lrate[o] = expmap(WV_LR_LO, WV_LR_HI, SP(WV_L1RATE + 3 * o));
            oscf[o] = exp2f((12 * (int)SP(B + WV_OCT) + (int)SP(B + WV_SEMI) + (SP(B + WV_FINE) * 2 - 1)) / 12.0f);
            for (j = 0; j < nu; j++)
                detf[o][j] = exp2f((nu > 1 ? (float)j / (float)(nu - 1) * 2 - 1 : 0) * det / 1200.0f);
            ldet[o] = exp2f(det / 1200.0f);
            hz0[o] = expmap(WV_CUT_LO, WV_CUT_HI, SP(WV_F1CUT + o * WV_FN));
        }
        kf2 = exp2f(SP(WV_KEY) * ((float)v->pitch - 60) / 12.0f);
        const float gsm = 1 - expf(-(float)SUBN / (0.004f * sr));    /* (a reader's level eases over about 4 ms) */
        gms = SP(WV_GLIDE) > 0.001f ? expmap(WV_GLIDE_LO, WV_GLIDE_HI, SP(WV_GLIDE)) : 0;
        lvdb = powf(10, (SP(WV_LEVEL) * 2 - 1) * 12 / 20);
        gcoef = gslide = 0;
        for (i0 = 0; i0 < n; i0 += SUBN) {
            const int m = n - i0 < SUBN ? n - i0 : SUBN;
            const float rate = sr / (float)m;
            if (rate != rm) {                           /* the envelopes' and the slide's steps, at this many samples a step */
                for (o = 0; o < 3; o++) {
                    const int a = WV_E1A + 4 * o;
                    ec[o][0] = coef_n(expmap(WV_T_LO, WV_A_HI, SP(a)), rate, 1.466f), ec[o][1] = coef_n(expmap(WV_T_LO, WV_DR_HI, SP(a + 1)), rate, 4.6f);
                    ec[o][2] = coef_n(expmap(WV_T_LO, WV_DR_HI, SP(a + 3)), rate, 4.6f);
                }
                gcoef = gms > 0 ? coef(gms, rate) : 1, gslide = coef(60, rate), rm = rate;
            }
            float pos[2], amt[2], olv[2], dt0[2][NUNI], gl[2][NUNI], gr[2][NUNI], gl0[2][NUNI], gr0[2][NUNI], fpos[2], subdt, sublv, a0, a1, da, ash, bsh, ssh;
            const int16_t *rd0[2], *rd1[2];
            int rlen[2];
            int uni[2], nrd[2], ramp[2], wv[2], lev[2], f0[2], f1[2], route, sw;
            fcoef fc[2];
            {   /* the LFOs, then the envelopes, then the matrix */
                for (o = 0; o < 2; o++) {
                    v->lph[o] += lrate[o] * v->lmul[o] * (float)m / sr;
                    if (v->lph[o] >= 1)
                        v->lph[o] -= floorf(v->lph[o]), v->lsh[o] = noise(&v->rng);
                    v->lval[o] = lfo_wave((int)SP(WV_L1WAVE + 3 * o), v->lph[o], v->lsh[o]);
                }
                for (o = 0; o < 3; o++) {
                    const int a = WV_E1A + 4 * o;
                    env_run(&v->e[o], ec[o][0], ec[o][1], SP(a + 2), ec[o][2]);
                }
                memset(v->mod, 0, sizeof v->mod);
                for (o = 0; o < WV_NROW; o++) {
                    const int s = (int)SP(WV_M0 + 3 * o), d = (int)SP(WV_M0 + 3 * o + 1);
                    float sv;
                    if (s <= WM_NONE || s >= WM_SN || d <= WT_NONE || d >= WT_TN)
                        continue;
                    sv = s == WM_ENV1 ? v->e[0].v : s == WM_ENV2 ? v->e[1].v : s == WM_ENV3 ? v->e[2].v : s == WM_LFO1 ? v->lval[0] : s == WM_LFO2 ? v->lval[1]
                       : s == WM_VEL ? v->vel : s == WM_KEY ? ((float)v->pitch - 60) / 60.0f : s == WM_WHEEL ? wheel : s == WM_PRESS ? md_hard(press, v->ch) : v->rnd;
                    v->mod[d] += sv * (SP(WV_M0 + 3 * o + 2) * 2 - 1);
                }
                v->lmul[0] = v->mod[WT_L1RATE] != 0 ? exp2f(v->mod[WT_L1RATE] * 4) : 1, v->lmul[1] = v->mod[WT_L2RATE] != 0 ? exp2f(v->mod[WT_L2RATE] * 4) : 1;
            }
            {   /* the pitch: the key, sliding; the wheel; the matrix */
                const float g = gms > 0 ? gcoef : v->slid ? gslide : 1;
                if (v->slid && fabsf(v->target - v->semi) < 0.01f)
                    v->slid = 0;
                v->semi += (v->target - v->semi) * g;
            }
            const float bend = md_bat(v->ch, i0 + m, n);     /* (by the track's BEND RANGE: 794; and its note's own: 807) */
            const float key = 440.0f * exp2f((v->semi + bend + 24 * v->mod[WT_PITCH] - 69) / 12.0f) / sr;     /* the key's speed, bent and moved */
            for (o = 0; o < 2; o++) {                   /* each oscillator: where it reads, how, how many readers and where they sit */
                const int B = o * WV_OSCN, nu0 = (int)SP(B + WV_UNI) < 1 ? 1 : (int)SP(B + WV_UNI) > NUNI ? NUNI : (int)SP(B + WV_UNI);
                const float pm = v->mod[o ? WT_BPITCH : WT_APITCH];
                const float base = key * oscf[o] * (pm != 0 ? exp2f(2 * pm) : 1), spread = SP(B + WV_SPREAD);
                const float p0 = (SP(B + WV_OPAN) * 2 - 1);
                uni[o] = nu0 > cap ? cap : nu0;
                wv[o] = (int)SP(B + WV_WARP);
                pos[o] = clamp01(SP(B + WV_POS) + v->mod[o ? WT_BPOS : WT_APOS]);
                amt[o] = clamp01(SP(B + WV_AMT) + v->mod[o ? WT_BAMT : WT_AAMT]);
                olv[o] = clamp01(SP(B + WV_OLEVEL) + v->mod[o ? WT_BLEVEL : WT_ALEVEL]);
                for (j = 0; j < uni[o]; j++) {
                    const float off = uni[o] > 1 ? (float)j / (float)(uni[o] - 1) * 2 - 1 : 0, pn = p0 + off * spread + v->mod[WT_PAN];
                    const float g = uni[o] > 1 ? 1.0f / sqrtf((float)uni[o]) : nu0 > 1 ? sqrtf(1 - spread * 0.5f + spread * spread / 6) : 1;     /* (held to one by the cap: one in the middle is as loud on each side as the spread ones were) */
                    float dt = base * detf[o][j];
                    dt = dt > 0.45f ? 0.45f : dt;
                    dt0[o][j] = dt;
                    gl[o][j] = g * (pn > 0 ? 1 - (pn > 1 ? 1 : pn) : 1), gr[o][j] = g * (pn < 0 ? 1 + (pn < -1 ? -1 : pn) : 1);
                }
                {   /* each reader's level eased toward where it sits now: one the cap takes away fades out at its own speed */
                    int nr = uni[o];
                    ramp[o] = 0;
                    for (j = 0; j < NUNI; j++) {
                        const float tl = j < uni[o] ? gl[o][j] : 0, tr = j < uni[o] ? gr[o][j] : 0;
                        if (j < uni[o])
                            v->udt[o][j] = dt0[o][j];
                        else
                            dt0[o][j] = v->udt[o][j];
                        if (!v->ugset)
                            v->ugl[o][j] = tl, v->ugr[o][j] = tr;
                        gl0[o][j] = v->ugl[o][j], gr0[o][j] = v->ugr[o][j];
                        v->ugl[o][j] += (tl - v->ugl[o][j]) * gsm, v->ugr[o][j] += (tr - v->ugr[o][j]) * gsm;
                        if (fabsf(v->ugl[o][j] - tl) < 1e-5f && fabsf(v->ugr[o][j] - tr) < 1e-5f)
                            v->ugl[o][j] = tl, v->ugr[o][j] = tr;
                        gl[o][j] = v->ugl[o][j], gr[o][j] = v->ugr[o][j];
                        ramp[o] |= gl0[o][j] != gl[o][j] || gr0[o][j] != gr[o][j];
                        if (j >= uni[o] && (gl0[o][j] != 0 || gr0[o][j] != 0))
                            nr = j + 1;
                    }
                    nrd[o] = nr;
                }
                lev[o] = level_of(base * warp_speed(wv[o], amt[o]) * ldet[o]);
                rlen[o] = LEN(lev[o]), rd0[o] = rd1[o] = 0;
                if (tb[o]) {
                    const int16_t *d = tb[o]->d + OFF(tb[o]->nf, lev[o]);
                    fpos[o] = pos[o] * (float)(tb[o]->nf - 1);
                    f0[o] = (int)fpos[o], f1[o] = f0[o] + 1 < tb[o]->nf ? f0[o] + 1 : f0[o], fpos[o] -= (float)f0[o];
                    rd0[o] = d + (long)f0[o] * (rlen[o] + 1), rd1[o] = d + (long)f1[o] * (rlen[o] + 1);
                } else
                    fpos[o] = 0, f0[o] = f1[o] = 0;
            }
            {   /* the sub: its octave under the key */
                subdt = key * ((int)SP(WV_SOCT) ? 0.25f : 0.5f);
                sublv = clamp01(SP(WV_SLEVEL) + v->mod[WT_SUB]);
                sw = (int)SP(WV_SWAVE);
            }
            {   /* the filters */
                route = (int)SP(WV_ROUTE);
                ash = SP(WV_ASH), bsh = SP(WV_BSH), ssh = SP(WV_SSH);
                for (o = 0; o < 2; o++) {               /* (filter 2 only where something reaches it) */
                    const int F = o * WV_FN;
                    const float cm = v->mod[o ? WT_CUT2 : WT_CUT1], hz = hz0[o] * kf2 * (cm != 0 ? exp2f(6 * cm) : 1);
                    v->cutk[o] = SP(WV_F1CUT + F) + (SP(WV_KEY) * ((float)v->pitch - 60) / 12.0f + 6 * cm) * (1.0f / 9.9658f);
                    if (o == 0 || route == WV_SERIES || ash > 0 || bsh > 0 || ssh > 0)
                        coefs(&fc[o], (int)SP(WV_F1TYPE + F), (int)SP(WV_F1SLOPE + F), hz, SP(WV_F1RES + F) + v->mod[o ? WT_RES2 : WT_RES1], SP(WV_F1DRIVE + F), sr);
                }
            }
            {   /* the level: ENV 1, velocity, LEVEL, the matrix; eased across the block */
                const float vg = 1 - SP(WV_VEL) + SP(WV_VEL) * v->vel;
                float lm = 1 + v->mod[WT_LEVEL];
                lm = lm < 0 ? 0 : lm > 2 ? 2 : lm;
                a0 = v->amp, a1 = v->e[0].v * vg * lvdb * lm * 0.2f;
                da = (a1 - a0) / (float)m, v->amp = a1;
            }
            v->ugset = 1;
            for (j = 0; j < m; j++) {
                float al = 0, ar = 0, bl = 0, br = 0, sv = 0, in1l, in1r, in2l, in2r, ol, orr;
                const float amp = a0 + da * (float)(j + 1);
                for (o = 0; o < 2; o++) {
                    const wv_tab *T = tb[o];
                    const int len = rlen[o], wvo = wv[o];
                    const float a = amt[o], ov = olv[o], fm = wvo == WW_FM ? a * 2 * v->last[1 - o] : 0;
                    float sum = 0, *ol2 = o ? &bl : &al, *or2 = o ? &br : &ar;
                    int u;
                    if (!T || (ov <= 0 && wv[1 - o] != WW_FM)) {    /* (silent, but still read when the other takes FM from it, as from Serum's B) */
                        v->last[o] = 0;
                        continue;
                    }
                    {
                        const int16_t *d0 = rd0[o], *d1 = rd1[o];
                        const float w = fpos[o], sc = T->scale;
                        for (u = 0; u < nrd[o]; u++) {
                            float ph = v->ph[o][u] + dt0[o][u], p, s;
                            ph = ph >= 1 ? ph - 1 : ph;         /* (a step is under half a cycle) */
                            v->ph[o][u] = ph;
                            p = warp(wvo, a, ph);
                            if (fm != 0)
                                p += fm, p -= floorf(p);
                            p = p >= 1 ? 0 : p;
                            s = d1 != d0 && w > 0 ? rd2(d0, d1, w, len, p) : rd(d0, len, p);
                            s *= sc;
                            if (wvo == WW_FOLD) {               /* (FOLD is driven by LEVEL, as it always was) */
                                const float f = sinq(s * ov * (1 + a * 6));
                                sum += ov > 0 ? f / ov : sinq(s * (1 + a * 6)), s = f;
                            } else
                                sum += s, s *= ov;              /* (FM takes it before LEVEL: the other's FM is as deep with LEVEL at 0) */
                            if (ramp[o]) {
                                const float t = (float)(j + 1) / (float)m;
                                *ol2 += s * (gl0[o][u] + (gl[o][u] - gl0[o][u]) * t), *or2 += s * (gr0[o][u] + (gr[o][u] - gr0[o][u]) * t);
                            } else
                                *ol2 += s * gl[o][u], *or2 += s * gr[o][u];
                        }
                    }
                    v->last[o] = sum / (float)uni[o];
                }
                if (sublv > 0) {                        /* the sub */
                    float sp = v->sph + subdt;
                    sp -= floorf(sp);
                    v->sph = sp;
                    sv = sw == WS_TRI ? 4 * fabsf(sp - 0.5f) - 1 : sw == WS_SQR ? (sp < 0.5f ? 1.0f : -1.0f) + blep(sp, subdt) - blep(sp < 0.5f ? sp + 0.5f : sp - 0.5f, subdt) : sinf(2 * PI * sp);
                    sv *= sublv;
                }
                in1l = al * (1 - ash) + bl * (1 - bsh) + sv * (1 - ssh), in1r = ar * (1 - ash) + br * (1 - bsh) + sv * (1 - ssh);
                in2l = al * ash + bl * bsh + sv * ssh, in2r = ar * ash + br * bsh + sv * ssh;
                ol = filt(v, 0, 0, &fc[0], in1l), orr = filt(v, 0, 1, &fc[0], in1r);
                if (route == WV_SERIES)
                    ol = filt(v, 1, 0, &fc[1], ol + in2l), orr = filt(v, 1, 1, &fc[1], orr + in2r);
                else if (ash > 0 || bsh > 0 || ssh > 0)
                    ol += filt(v, 1, 0, &fc[1], in2l), orr += filt(v, 1, 1, &fc[1], in2r);
                v->cw = (v->cw + 1) & (COMBN - 1);      /* (kept small: as a float it stays exact) */
                l[i0 + j] += ol * amp, r[i0 + j] += orr * amp;
            }
            if (!isfinite(v->f[0][0][0].ic1 + v->f[0][1][0].ic1 + v->f[1][0][0].ic1 + v->f[1][1][0].ic1 + v->f[0][0][1].ic1 + v->f[1][0][1].ic1))
                memset(v->f, 0, sizeof v->f), memset(v->comb, 0, sizeof v->comb);
        }
        if (v->e[0].stage == 3)                         /* ENV 1 has run out: the voice is done */
            v->on = 0, v->gate = 0;
    }
    {   /* for the picture: the newest voice */
        const wv_voice *nv = 0;
        for (k = 0; k < NWV; k++)
            if (z->v[k].on && (!nv || z->v[k].age > nv->age))
                nv = &z->v[k];
        z->view[0] = nv ? 1 : 0;
        if (nv) {
            const wv_voice *v = nv;
            int o;
            for (o = 0; o < 2; o++) {
                const int B = o * WV_OSCN;
                const wv_tab *T = table(z, (int)SP(B + WV_TAB));
                z->view[1 + 4 * o] = SP(B + WV_TAB);
                z->view[2 + 4 * o] = clamp01(SP(B + WV_POS) + nv->mod[o ? WT_BPOS : WT_APOS]);
                z->view[3 + 4 * o] = clamp01(SP(B + WV_AMT) + nv->mod[o ? WT_BAMT : WT_AAMT]);
                z->view[4 + 4 * o] = T ? (float)T->nf : 0;
            }
        }
    }
    voices = 0;
    for (k = 0; k < NWV; k++)
        voices += z->v[k].on;
    return voices;
}
static int wv_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const waves_t *z = state;
    const float *b = x->v;
    const wv_voice *v = 0;
    int k;
    for (k = 0; k < NWV; k++)
        if (z->v[k].on && (!v || z->v[k].age > v->age))
            v = &z->v[k];
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= WV_NP || !v)
            return 0;
        *out = SP(id);
        if (id == WV_F1CUT || id == WV_F1CUT + WV_FN)
            *out = v->cutk[id != WV_F1CUT] < 0 ? 0 : v->cutk[id != WV_F1CUT] > 1 ? 1 : v->cutk[id != WV_F1CUT];
        return 1;
    }
    if (what == 5 || what == 6) {                       /* (a voice's own where it has one; with none sounding, the FREE one) */
        *out = v ? v->lph[what - 5] : z->fph[what - 5];
        return 1;
    }
    if (what >= 3)
        return what == 3 ? WV_F1CUT : what == 4 ? WV_F1CUT + WV_FN : -1;
    if (!v)
        return -1;
    {
        const wenv *e = &v->e[what == 2 ? 0 : 1];
        if (e->stage == 3)
            return -1;
        *out = e->v;
        return e->stage;
    }
}
const fd_inclass E_WAVES = { DT_WAVES, sizeof(waves_t), wv_on, wv_off, wv_all_off, wv_run, 0, wv_peek, wv_lockw };

/* ------------------------------------------------------------------ for the pictures */
int wv_view(int t, float *out)
{
    const waves_t *z = WST[t & (FD_NT - 1)];
    if (!z || P.t[t & (FD_NT - 1)].engine != EN_WAVES) {
        memset(out, 0, sizeof(float) * WV_VIEW);
        return 0;
    }
    memcpy(out, z->view, sizeof(float) * WV_VIEW);
    return 1;
}
static const wv_tab *tab_at(int t, int tab, int want)   /* want: a built-in one not made yet is asked for */
{
    if (tab < 0)
        tab = 0;
    if (tab < WV_NBUILT) {
        const wv_tab *q = __atomic_load_n(&BT[tab], __ATOMIC_ACQUIRE);
        if (!q && want)
            BWANT[tab] = 1;
        return q;
    }
    {
        const waves_t *z = WST[t & (FD_NT - 1)];
        return z && tab - WV_NBUILT < WV_NSOUND ? z->snd[tab - WV_NBUILT] : 0;
    }
}
#define tab_of(t, tab) tab_at(t, tab, 1)
int wv_frames(int t, int tab) { const wv_tab *q = tab_of(t, tab); return q ? q->nf : 0; }
static int cycle_of(const wv_tab *q, float pos, float *out, int n);
int wv_cycle(int t, int tab, float pos, float *out, int n) { return cycle_of(tab_of(t, tab), pos, out, n); }
int wv_thumb(int t, int tab, float pos, float *out, int n) { return cycle_of(tab_at(t, tab, 0), pos, out, n); }
static int cycle_of(const wv_tab *q, float pos, float *out, int n)
{
    float fp;
    int f0, f1, i;
    if (!q || n <= 0)
        return 0;
    fp = clamp01(pos) * (float)(q->nf - 1), f0 = (int)fp, f1 = f0 + 1 < q->nf ? f0 + 1 : f0, fp -= (float)f0;
    for (i = 0; i < n; i++) {
        const float p = (float)i / (float)n;
        const float a = rd(q->d + (long)f0 * (WV_FRAME + 1), WV_FRAME, p), b = rd(q->d + (long)f1 * (WV_FRAME + 1), WV_FRAME, p);
        out[i] = (a + (b - a) * fp) * q->scale;
    }
    return 1;
}

/* ------------------------------------------------------------------ its presets, made by ear
 * Each sets what differs from WAVES as it starts (its description's defaults), in what the values mean, and its
 * matrix rows: source, target, depth -1..1 */
typedef struct { int id; float v; } wset;
typedef struct { int src, dst; float depth; } wrow;
typedef struct { const char *name; wset s[24]; wrow m[5]; } wv_pre;
#define END { -1, 0 }
#define A(i) WV_A(i)
#define B(i) WV_B(i)
static const wv_pre PRE[] = {
    { "INIT", { END }, { { 0, 0, 0 } } },
    { "SCAN PAD", { { A(WV_TAB), 1 }, { A(WV_UNI), 3 }, { A(WV_DET), 0.3f }, { A(WV_SPREAD), 0.7f }, { B(WV_TAB), 17 }, { B(WV_OLEVEL), 0.5f }, { B(WV_OCT), 1 },
        { WV_E1A, 700 }, { WV_E1R, 2200 }, { WV_E1S, 0.9f }, { WV_F1CUT, 3500 }, { WV_L1RATE, 0.15f }, END },
        { { WM_LFO1, WT_APOS, 0.45f }, { WM_LFO1, WT_BPOS, -0.3f }, { 0, 0, 0 } } },
    { "VOWEL LEAD", { { A(WV_TAB), 13 }, { WV_MODE, WV_LEGATO }, { WV_GLIDE, 80 }, { WV_F1CUT, 9000 }, { WV_L1RATE, 0.4f }, { WV_E1R, 300 }, END },
        { { WM_WHEEL, WT_APOS, 1 }, { WM_LFO1, WT_APOS, 0.12f }, { WM_ENV2, WT_APOS, 0.3f }, { 0, 0, 0 } } },
    { "FM BELL", { { A(WV_TAB), 8 }, { A(WV_POS), 0.15f }, { B(WV_TAB), 19 }, { B(WV_OLEVEL), 0.35f }, { B(WV_OCT), 1 }, { WV_E1A, 2 }, { WV_E1D, 2500 }, { WV_E1S, 0 }, { WV_E1R, 2500 },
        { WV_E2D, 900 }, { WV_E2S, 0 }, END },
        { { WM_ENV2, WT_APOS, 0.7f }, { WM_VEL, WT_APOS, 0.2f }, { 0, 0, 0 } } },
    { "SYNC LEAD", { { A(WV_TAB), 3 }, { A(WV_WARP), WW_SYNC }, { A(WV_UNI), 2 }, { A(WV_DET), 0.15f }, { WV_MODE, WV_MONO }, { WV_GLIDE, 40 }, { WV_F1CUT, 6000 }, { WV_F1RES, 0.2f },
        { WV_E2D, 500 }, { WV_E2S, 0.2f }, END },
        { { WM_ENV2, WT_AAMT, 0.8f }, { WM_WHEEL, WT_APOS, 1 }, { 0, 0, 0 } } },
    { "PWM STRINGS", { { A(WV_TAB), 2 }, { A(WV_UNI), 3 }, { A(WV_DET), 0.25f }, { A(WV_SPREAD), 0.8f }, { B(WV_TAB), 2 }, { B(WV_OLEVEL), 0.6f }, { B(WV_OCT), -1 }, { B(WV_POS), 0.3f },
        { WV_E1A, 450 }, { WV_E1S, 0.85f }, { WV_E1R, 1500 }, { WV_F1CUT, 4200 }, { WV_L1RATE, 0.25f }, { WV_L2RATE, 0.18f }, END },
        { { WM_LFO1, WT_APOS, 0.35f }, { WM_LFO2, WT_BPOS, 0.3f }, { 0, 0, 0 } } },
    { "GROWL BASS", { { A(WV_TAB), 12 }, { A(WV_OCT), -1 }, { WV_SLEVEL, 0.6f }, { WV_MODE, WV_MONO }, { WV_F1CUT, 700 }, { WV_F1RES, 0.35f }, { WV_F1SLOPE, 1 }, { WV_F1DRIVE, 0.4f },
        { WV_E2D, 320 }, { WV_E2S, 0.1f }, { WV_E1R, 120 }, END },
        { { WM_ENV2, WT_CUT1, 0.45f }, { WM_ENV2, WT_APOS, 0.6f }, { WM_LFO1, WT_APOS, 0.15f }, { 0, 0, 0 } } },
    { "GLASS KEYS", { { A(WV_TAB), 20 }, { A(WV_POS), 0.3f }, { B(WV_TAB), 0 }, { B(WV_OLEVEL), 0.4f }, { WV_E1A, 3 }, { WV_E1D, 1600 }, { WV_E1S, 0.2f }, { WV_E1R, 900 }, { WV_F1CUT, 12000 }, END },
        { { WM_VEL, WT_APOS, 0.5f }, { WM_KEY, WT_APOS, 0.3f }, { 0, 0, 0 } } },
    { "FORMANT PLUCK", { { A(WV_TAB), 14 }, { WV_LEVEL, 6 }, { WV_E1A, 1 }, { WV_E1D, 450 }, { WV_E1S, 0 }, { WV_E1R, 400 }, { WV_E2D, 300 }, { WV_E2S, 0 }, { WV_F1CUT, 8000 }, END },
        { { WM_ENV2, WT_APOS, 0.8f }, { WM_RAND, WT_APOS, 0.15f }, { 0, 0, 0 } } },
    { "DIGITAL ARP", { { A(WV_TAB), 29 }, { A(WV_POS), 0.2f }, { B(WV_TAB), 28 }, { B(WV_OLEVEL), 0.4f }, { B(WV_OCT), 1 }, { WV_E1A, 1 }, { WV_E1D, 250 }, { WV_E1S, 0.1f }, { WV_E1R, 150 },
        { WV_F1CUT, 5000 }, { WV_F1RES, 0.3f }, END },
        { { WM_RAND, WT_APOS, 0.4f }, { WM_RAND, WT_BPOS, 0.4f }, { 0, 0, 0 } } },
    { "WIDE SAW", { { A(WV_TAB), 1 }, { A(WV_POS), 1 }, { A(WV_UNI), 5 }, { A(WV_DET), 0.45f }, { A(WV_SPREAD), 1 }, { WV_F1CUT, 7000 }, { WV_E1R, 600 }, END }, { { 0, 0, 0 } } },
    { "FOLD BASS", { { A(WV_TAB), 0 }, { A(WV_POS), 0.33f }, { A(WV_WARP), WW_FOLD }, { A(WV_OCT), -1 }, { WV_SLEVEL, 0.5f }, { WV_MODE, WV_MONO }, { WV_F1CUT, 2500 },
        { WV_E2D, 400 }, { WV_E2S, 0.1f }, END },
        { { WM_ENV2, WT_AAMT, 0.7f }, { WM_VEL, WT_AAMT, 0.3f }, { 0, 0, 0 } } },
    { "CHOIR", { { A(WV_TAB), 13 }, { A(WV_UNI), 4 }, { A(WV_DET), 0.35f }, { A(WV_SPREAD), 0.9f }, { WV_E1A, 900 }, { WV_E1R, 2500 }, { WV_E1S, 0.95f }, { WV_L1RATE, 0.08f },
        { WV_F1CUT, 6000 }, END },
        { { WM_LFO1, WT_APOS, 0.5f }, { 0, 0, 0 } } },
    { "COMB SWEEP", { { A(WV_TAB), 30 }, { WV_F1TYPE, WF_COMB }, { WV_F1RES, 0.8f }, { WV_F1CUT, 200 }, { WV_E1A, 300 }, { WV_E1R, 1800 }, { WV_E1S, 0.9f }, { WV_L1RATE, 0.12f }, END },
        { { WM_LFO1, WT_CUT1, 0.35f }, { WM_LFO1, WT_APOS, 0.4f }, { 0, 0, 0 } } },
    { "BIT PAD", { { A(WV_TAB), 26 }, { A(WV_UNI), 2 }, { A(WV_DET), 0.2f }, { B(WV_TAB), 27 }, { B(WV_OLEVEL), 0.5f }, { WV_E1A, 600 }, { WV_E1R, 1800 }, { WV_E1S, 0.9f },
        { WV_F1CUT, 5000 }, { WV_L2RATE, 0.1f }, END },
        { { WM_LFO2, WT_APOS, 0.5f }, { WM_LFO2, WT_BPOS, -0.5f }, { 0, 0, 0 } } },
    { "DRONE", { { A(WV_TAB), 31 }, { A(WV_UNI), 3 }, { A(WV_DET), 0.2f }, { B(WV_TAB), 22 }, { B(WV_OLEVEL), 0.6f }, { B(WV_OCT), -1 }, { WV_ROUTE, WV_PARALLEL }, { WV_BSH, 1 },
        { WV_F2TYPE, WF_BAND }, { WV_F2CUT, 800 }, { WV_F2RES, 0.5f }, { WV_E1A, 1500 }, { WV_E1R, 2500 }, { WV_E1S, 1 }, { WV_L1RATE, 0.06f }, { WV_L2RATE, 0.11f }, END },
        { { WM_LFO1, WT_APOS, 0.5f }, { WM_LFO2, WT_CUT2, 0.3f }, { WM_LFO2, WT_BPOS, 0.4f }, { 0, 0, 0 } } },
};
#undef END
#undef A
#undef B
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))
int wv_preset_n(void) { return NPRE; }
const char *wv_preset_name(int i) { return PRE[(i % NPRE + NPRE) % NPRE].name; }
/* a value as it is shown (a percent as a fraction, both ways about nothing as -1..1) into what a track keeps */
static float keep(const fd_param *p, float v)
{
    float n;
    if (p->kind != K_CONT)
        return v < p->min ? p->min : v > p->max ? p->max : v;
    if (p->unit == U_PCT)
        n = p->curve == CV_BI ? (v + 1) * 0.5f : v;
    else if (p->curve == CV_EXP)
        n = logf((v < p->min ? p->min : v) / p->min) / logf(p->max / p->min);
    else
        n = (v - p->min) / (p->max - p->min);
    return clamp01(n);
}
void wv_preset(int i, float *v)
{
    const wv_pre *q = &PRE[(i % NPRE + NPRE) % NPRE];
    const fd_dev *d = dev_engine(EN_WAVES);
    int k;
    dev_defaults(d, v, WV_NP);
    for (k = 0; k < 24 && q->s[k].id >= 0; k++)
        v[q->s[k].id] = keep(&d->par[q->s[k].id], q->s[k].v);
    for (k = 0; k < 5 && q->m[k].src; k++) {
        v[WV_M0 + 3 * k] = (float)q->m[k].src, v[WV_M0 + 3 * k + 1] = (float)q->m[k].dst;
        v[WV_M0 + 3 * k + 2] = (q->m[k].depth + 1) * 0.5f;
    }
}
