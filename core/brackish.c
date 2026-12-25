/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH, eight tanks of water (brackish.h). The approved sound is tests/brackish/tank.js, which this follows line by
 * line; its numbers and tables are not to be changed here (docs/M0-AUDIT.md 750). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "brackish.h"
#include "core.h"
#include "device.h"
#define BK_TAB_SOUND
#include "brackish_tab.h"

/* ------------------------------------------------------------------ its dice (tests/brackish/throw.js, line by line) */
double bk_hash(int64_t a, int64_t b, int64_t c, int64_t d)
{
    uint32_t x = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2147483647u + (uint32_t)d * 1274126177u;
    x = (x ^ (x >> 13)) * 1274126177u;
    x = (x ^ (x >> 16)) * 2246822519u;
    return (double)(x ^ (x >> 15)) / 4294967296.0;
}
typedef struct { int n, stream, q; } dice_t;            /* one throw's numbers, one after another */
static double next(dice_t *r) { return bk_hash(977, r->n, r->stream, r->q++); }
static float some(dice_t *r, double p, double a, double b, double no) { const double h = next(r), u = next(r); return (float)(h < p ? a + (b - a) * u : no); }
#define PICK(r, ...) ((float)((const int8_t[]){ __VA_ARGS__ })[(int)floor(next(r) * (double)sizeof((const int8_t[]){ __VA_ARGS__ }))])
void bk_throw(int side, float *v)                       /* (in the order the mockup draws them: a value more or less here moves all after it) */
{
    const int k = side & (BK_SIDES - 1);
    dice_t D = { k + BK_SIDES * (BK_DICE[2 * k] - 48), 81, 0 }, *r = &D;       /* a side too quiet to be of use was drawn again: the table says which draw, and its LEVEL */
    v[BK_SHAPE] = (float)next(r);
    v[BK_MATERIAL] = PICK(r, 0, 0, 1, 1, 2, 3, 4);
    v[BK_RING] = some(r, 1, 0.25, 0.8, 0);
    v[BK_DAMP] = some(r, 1, 0.1, 0.7, 0);
    v[BK_CRACK] = some(r, 0.3, 0.1, 0.65, 0);
    v[BK_HARD] = (float)next(r);
    v[BK_RUB] = some(r, 0.4, 0.25, 0.95, 0);
    v[BK_RAIN] = some(r, 0.25, 0.25, 0.8, 0);
    v[BK_WATER] = some(r, 1, 0.1, 0.9, 0);
    v[BK_LIQUID] = PICK(r, 0, 0, 0, 1, 2, 3);
    v[BK_HEAT] = some(r, 0.5, 0, 1, 0.5);
    v[BK_SLOSH] = some(r, 1, 0.1, 0.65, 0);
    v[BK_SPLASH] = some(r, 1, 0, 0.6, 0);
    v[BK_EARX] = (float)next(r);
    v[BK_EARY] = some(r, 1, 0.25, 0.95, 0);
    v[BK_FOCUS] = some(r, 1, 0, 0.95, 0);
    v[BK_MOTION] = (float)floor(next(r) * 12);
    v[BK_FORCE] = some(r, 1, 0.4, 1, 0);
    v[BK_SPEED] = PICK(r, 1, 2, 2, 3);
    v[BK_TILT] = 0.5f;
    v[BK_STONES] = (float)floor(next(r) * 4);
    v[BK_MANY] = PICK(r, 0, 0, 1, 2, 3, 3, 4, 5);
    v[BK_RIPPLE] = PICK(r, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -5, -3, -2, 2, 3, 4);
    v[BK_RTIME] = PICK(r, 1, 2, 2, 4);
    v[BK_CREATURE] = (float)floor(next(r) * 10);
    v[BK_COUNT] = PICK(r, 1, 1, 2, 3);
    v[BK_NERVES] = some(r, 1, 0.3, 0.9, 0);
    v[BK_NOTES] = PICK(r, 2, 2, 2, 1);
    v[BK_GRID] = PICK(r, 0, 3, 3, 5, 1);
    v[BK_OCTAVE] = PICK(r, -1, 0, 0, 0, 1);
    v[BK_SPREAD] = some(r, 1, 0.4, 1, 0);
    v[BK_LEVEL] = (float)(0.25 + 0.75 * (BK_DICE[2 * k + 1] - 48) / 63);
}
int bk_nudge(float *v, int seed)
{
    dice_t D = { seed, 82, 0 }, *r = &D;
    int i, moved = 0;
    for (i = 0; i < BK_NP; i++) {
        const double go = next(r), u = next(r);
        if (i == BK_LEVEL || i == BK_TILT || i == BK_OCTAVE || i == BK_ONHIT || go >= (BK_KIND[i] == 0 ? 0.4 : 0.1))
            continue;
        moved++;
        if (BK_KIND[i] == 0) {
            const double x = (double)v[i] + (u - 0.5) * 0.36;
            v[i] = (float)(x < 0 ? 0 : x > 1 ? 1 : x);
        } else if (BK_KIND[i] == 1) {
            const int x = (int)lroundf(v[i]) + (u < 0.5 ? -1 : 1);
            v[i] = (float)(x < BK_MIN[i] ? BK_MIN[i] : x > BK_MAX[i] ? BK_MAX[i] : x);
        } else
            v[i] = (float)floor(u * (BK_MAX[i] + 1));
    }
    return moved;
}

/* ------------------------------------------------------------------ four at a time: NEON where there is one; the same steps one by one, and the same bits, in the browser and with -DBK_PLAIN */
#if defined(__ARM_NEON) && defined(__aarch64__) && !defined(BK_PLAIN)
#include <arm_neon.h>
typedef float32x4_t v4;
typedef uint32x4_t u4;
#define V4(x) vdupq_n_f32((float)(x))
#define U4(x) vdupq_n_u32((uint32_t)(x))
#define vat(p) vld1q_f32(p)
#define vto(p, a) vst1q_f32(p, a)
#define uat(p) vld1q_u32(p)
#define uto(p, a) vst1q_u32(p, a)
#define vadd(a, b) vaddq_f32(a, b)
#define vsub(a, b) vsubq_f32(a, b)
#define vmul(a, b) vmulq_f32(a, b)
#define vdiv(a, b) vdivq_f32(a, b)
#define vlow(a, b) vminq_f32(a, b)
#define vtop(a, b) vmaxq_f32(a, b)
#define vroot(a) vsqrtq_f32(a)
#define vsize(a) vabsq_f32(a)
#define vlane(a, n) vdupq_laneq_f32(a, n)
#define vsum(a) vaddvq_f32(a)
#define vnear(a) vreinterpretq_u32_s32(vcvtnq_s32_f32(a))           /* the nearest whole number, a half to the even one */
#define vwhole(a) vcvtq_f32_s32(vreinterpretq_s32_u32(a))
#define vbits(a) vreinterpretq_u32_f32(a)
#define vreal(a) vreinterpretq_f32_u32(a)
#define uadd(a, b) vaddq_u32(a, b)
#define usub(a, b) vsubq_u32(a, b)
#define umul(a, b) vmulq_u32(a, b)
#define uxor(a, b) veorq_u32(a, b)
#define uup(a, n) vshlq_n_u32(a, n)
#define udown(a, n) vreinterpretq_u32_s32(vshrq_n_s32(vreinterpretq_s32_u32(a), n))
static inline void vsides(const float *p, v4 *a, v4 *b) { const float32x4x2_t q = vld2q_f32(p); *a = q.val[0], *b = q.val[1]; }       /* four pairs: the first of each, the second */
static inline void vfold(float *p, v4 a) { vst1_f32(p, vadd_f32(vget_low_f32(a), vget_high_f32(a))); }                                 /* one and three, two and four */
#else
typedef struct { float f[4]; } v4;
typedef struct { uint32_t u[4]; } u4;
#define EACH int i; for (i = 0; i < 4; i++)
static inline v4 V4(double x) { v4 r; EACH r.f[i] = (float)x; return r; }
static inline u4 U4(uint32_t x) { u4 r; EACH r.u[i] = x; return r; }
static inline v4 vat(const float *p) { v4 r; EACH r.f[i] = p[i]; return r; }
static inline void vto(float *p, v4 a) { EACH p[i] = a.f[i]; }
static inline u4 uat(const uint32_t *p) { u4 r; EACH r.u[i] = p[i]; return r; }
static inline void uto(uint32_t *p, u4 a) { EACH p[i] = a.u[i]; }
static inline v4 vadd(v4 a, v4 b) { EACH a.f[i] += b.f[i]; return a; }
static inline v4 vsub(v4 a, v4 b) { EACH a.f[i] -= b.f[i]; return a; }
static inline v4 vmul(v4 a, v4 b) { EACH a.f[i] *= b.f[i]; return a; }
static inline v4 vdiv(v4 a, v4 b) { EACH a.f[i] /= b.f[i]; return a; }
static inline v4 vlow(v4 a, v4 b) { EACH a.f[i] = a.f[i] < b.f[i] ? a.f[i] : b.f[i]; return a; }
static inline v4 vtop(v4 a, v4 b) { EACH a.f[i] = a.f[i] > b.f[i] ? a.f[i] : b.f[i]; return a; }
static inline v4 vroot(v4 a) { EACH a.f[i] = sqrtf(a.f[i]); return a; }
static inline v4 vsize(v4 a) { EACH a.f[i] = fabsf(a.f[i]); return a; }
#define vlane(a, n) V4((a).f[n])
static inline float vsum(v4 a) { return (a.f[0] + a.f[1]) + (a.f[2] + a.f[3]); }
static inline u4 vnear(v4 a) { u4 r; EACH r.u[i] = (uint32_t)(int32_t)rintf(a.f[i]); return r; }
static inline v4 vwhole(u4 a) { v4 r; EACH r.f[i] = (float)(int32_t)a.u[i]; return r; }
static inline u4 vbits(v4 a) { u4 r; memcpy(&r, &a, sizeof r); return r; }
static inline v4 vreal(u4 a) { v4 r; memcpy(&r, &a, sizeof r); return r; }
static inline u4 uadd(u4 a, u4 b) { EACH a.u[i] += b.u[i]; return a; }
static inline u4 usub(u4 a, u4 b) { EACH a.u[i] -= b.u[i]; return a; }
static inline u4 umul(u4 a, u4 b) { EACH a.u[i] *= b.u[i]; return a; }
static inline u4 uxor(u4 a, u4 b) { EACH a.u[i] ^= b.u[i]; return a; }
static inline u4 uup(u4 a, int n) { EACH a.u[i] <<= n; return a; }
static inline u4 udown(u4 a, int n) { EACH a.u[i] = (uint32_t)((int32_t)a.u[i] >> n); return a; }
static inline void vsides(const float *p, v4 *a, v4 *b) { EACH a->f[i] = p[2 * i], b->f[i] = p[2 * i + 1]; }
static inline void vfold(float *p, v4 a) { p[0] = a.f[0] + a.f[2], p[1] = a.f[1] + a.f[3]; }
#undef EACH
#endif
static inline v4 vline(double a, double d) { const float p[4] = { (float)a, (float)(a + d), (float)(a + 2 * d), (float)(a + 3 * d) }; return vat(p); }        /* a, and three steps of d on */
static inline v4 vsine(v4 h)                            /* the sine of h half turns (a wave is 2), to a ten-millionth: the nearest whole ones left out, then its series */
{
    const u4 n = vnear(h);
    const v4 r = vsub(h, vwhole(n)), q = vmul(r, r);
    v4 s = vadd(vmul(q, V4(-0.0070341867)), V4(0.0820542259));
    s = vadd(vmul(s, q), V4(-0.5992530991)), s = vadd(vmul(s, q), V4(2.5501634090)), s = vadd(vmul(s, q), V4(-5.1677127681)), s = vadd(vmul(s, q), V4(3.1415926536));
    return vreal(uxor(vbits(vmul(s, r)), uup(n, 31)));
}
static inline v4 vlog2(v4 x)                            /* x over 0 */
{
    const u4 b = vbits(x), e = udown(usub(b, U4(0x3f3504f3)), 23);     /* a power of two, and what is left from 0.71 to 1.41 */
    const v4 m = vreal(usub(b, uup(e, 23))), s = vdiv(vsub(m, V4(1)), vadd(m, V4(1))), q = vmul(s, s);
    v4 p = vadd(vmul(q, V4(0.4121985831)), V4(0.5770780163));
    p = vadd(vmul(p, q), V4(0.9617966939)), p = vadd(vmul(p, q), V4(2.8853900818));
    return vadd(vmul(p, s), vwhole(e));
}
static inline v4 vexp2(v4 x)                            /* 2 to the x, x from -120 to 120 */
{
    const u4 n = vnear(x);
    const v4 r = vsub(x, vwhole(n));
    v4 p = vadd(vmul(r, V4(0.0001540353)), V4(0.0013333558));
    p = vadd(vmul(p, r), V4(0.0096181291)), p = vadd(vmul(p, r), V4(0.0555041087)), p = vadd(vmul(p, r), V4(0.2402265070)), p = vadd(vmul(p, r), V4(0.6931471806)), p = vadd(vmul(p, r), V4(1));
    return vreal(uadd(vbits(p), uup(n, 23)));
}
static double g_win[16];                                /* a blow is a short push, not a corner */
static float g_winf[16];
static double g_hz[128];
static uint32_t g_dm[129], g_da[129];                     /* the noise's next number but n: x times the one and the other */
static void tables(void)
{
    int i;
    for (i = 0; i < 16; i++)
        g_win[i] = (1 - cos(2 * M_PI * (i + 0.5) / 16)) / 16, g_winf[i] = (float)g_win[i];
    for (i = 0; i < 128; i++)
        g_hz[i] = 440 * pow(2, (i - 69) / 12.0);
    for (g_dm[0] = 1, g_da[0] = 0, i = 1; i <= 128; i++)
        g_dm[i] = g_dm[i - 1] * 1664525u, g_da[i] = g_da[i - 1] * 1664525u + 1013904223u;
}
#define DUST(x, n) ((x) * g_dm[n] + g_da[n])            /* n numbers on */
static inline u4 dust4(uint32_t x) { return uadd(umul(U4(x), uat(g_dm + 1)), uat(g_da + 1)); }          /* the four after x */
#define DUSTS(u) (u = uadd(umul(u, U4(g_dm[4])), U4(g_da[4])))
#define GRAINS(u) vmul(vwhole(u), V4(1.0 / 2147483648.0))
static inline double fall(double y)                     /* e to the minus y */
{
    return y < 0.1 && y > -0.1 ? 1 - y * (1 - y * (0.5 - y * (1.0 / 6 - y * (1.0 / 24 - y * (1.0 / 120))))) : exp(-y);
}
typedef struct { v4 z, k, k4; v4 a[4]; } pole_t;       /* z += (x - z) f, four at a time: each from the one before the four, and those between */
static pole_t pole(float z, double f)
{
    const float k = (float)(1 - f), g = (float)f, k2 = k * k, k3 = k2 * k, p[4] = { k, k2, k3, k3 * k }, a[4] = { g, g * k, g * k2, g * k3 }, b[4] = { 0, g, g * k, g * k2 }, c[4] = { 0, 0, g, g * k }, d[4] = { 0, 0, 0, g };
    pole_t r;
    r.z = V4(z), r.k = vat(p), r.k4 = V4(p[3]), r.a[0] = vat(a), r.a[1] = vat(b), r.a[2] = vat(c), r.a[3] = vat(d);
    return r;
}
static inline v4 through(pole_t *p, v4 x)
{
    const v4 q = vadd(vadd(vmul(p->a[0], vlane(x, 0)), vmul(p->a[1], vlane(x, 1))), vadd(vmul(p->a[2], vlane(x, 2)), vmul(p->a[3], vlane(x, 3)))), y = vadd(q, vmul(p->k, p->z));
    p->z = vlane(y, 3);
    return y;
}

/* ------------------------------------------------------------------ what it is made of (tank.js, in its own order and with its own names) */
#define TAU 6.283185307179586
#define NEVER (-1e18)                                   /* a moment that has not been */
enum { TICK = 64, NT = BK_NT, NM = 8, NR = 12, NPING = 24, NBUB = 16, NSONG = 8, MAXC = 6, NST = 6, SOFT = 16, FADE = 4, CFADE = 1,
       NEV = 32, NRAIN = 28, NKNOCK = 96, NFADE = 96, NLATER = 64, NTHROWN = 16, NSRC = 16 };
static const int8_t RK[NR] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 5, 6, 7 }, RA[NR] = { 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1 };      /* a resonator's mode, and which side it stands */
static const uint8_t TURNS[12] = { 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 1, 0 };       /* 1: let go, it ends the movement it is in. 0: let go, it dies away */
static const struct { double asp, r[NM], g[NM]; } SHAPES[5] = {         /* how wide for its height; its modes; how loud each */
    { 0.55, { 1, 2, 3, 4, 5, 6, 7, 8 }, { 1, 0.8, 0.62, 0.5, 0.4, 0.32, 0.26, 0.2 } },
    { 1.15, { 1, 2.83, 5.42, 8.77, 12.86, 17.7, 23.3, 29.7 }, { 1, 0.72, 0.5, 0.34, 0.24, 0.16, 0.1, 0.07 } },
    { 1.45, { 1, 2, 2.4, 3, 4, 5.33, 6.67, 8 }, { 0.75, 1, 0.85, 0.6, 0.62, 0.42, 0.3, 0.24 } },
    { 1.95, { 1, 2.08, 3.41, 3.89, 5, 5.95, 6.82, 8.28 }, { 0.9, 0.95, 0.85, 0.8, 0.65, 0.55, 0.45, 0.38 } },
    { 2.5, { 1, 1.84, 3.16, 3.25, 4, 5.21, 5.4, 6.75 }, { 0.75, 0.9, 0.95, 0.9, 0.85, 0.75, 0.7, 0.6 } } };
/* t seconds its first mode rings (middle C, RING in the middle); p how much sooner the high ones die; b how bright; k a knock's length; drop how far it falls in pitch as it is hit */
typedef struct { double t, p, b, k, split, drop; } mat_t;
static const mat_t MATS[5] = { { 5, 0.62, 0, 1.4, 0.0007, 0 }, { 8, 0.2, 0.22, 1.8, 0.0014, 0 }, { 1.3, 0.85, -0.25, 0.5, 0.0009, 0 }, { 0.55, 1.1, -0.35, 0.3, 0.0003, 0 },
                                                                    { 0.6, 0.75, -0.15, 0.4, 0.0022, 0.75 } };
/* damp how fast its waves die, run how fast they go, dens how it loads the body, loss how it takes the highs, bub its bubbles' size, bend how far a wave bends the note */
typedef struct { double damp, run, dens, loss, bub, bend, grit; } liq_t;
static const liq_t LIQS[4] = { { 0.75, 1, 1, 1, 1, 1, 0 }, { 1.5, 0.45, 1.5, 1.8, 0.5, 1.8, 0 }, { 0.35, 1.5, 7, 0.5, 2, 1.2, 0 }, { 1.1, 0.3, 3, 1.3, 0.25, 2.4, 0.28 } };
static const struct { double r, g, k, hard; int up; } STONE[4] = { { 0, 0, 0, 0, 0 }, { 3, 0.22, 0.8, 0.35, 0 }, { 2.76, 0.8, 0.9, 0.9, 12 }, { 2.4, 0.5, 3, 0.35, 12 } };      /* PEBBLES knock as the tank does; the others bring a ring of their own */
/* the tardigrade's way: down one wall, over the floor, up the other, and back. Sixteen steps, a note each: which wall it stands on (0 the floor), its rung */
static const struct { double x, y; int8_t wall, rung; } WAY[9] = { { 0, 0.9, 3, 6 }, { 0, 0.62, 3, 4 }, { 0, 0.34, 3, 2 }, { 0.2, 0, 0, 0 }, { 0.5, 0, 0, 1 }, { 0.8, 0, 0, 0 }, { 1, 0.34, 1, 2 }, { 1, 0.62, 1, 4 }, { 1, 0.9, 1, 6 } };
static const int8_t LAP[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1 };

typedef struct { double p, a, th; float x, y, l, h, t, s, w, b; int8_t j, r, o, nx; } ev_t;     /* one knock of a movement: p the moment (0..1), j the stone (-1 none), x y where it lands, r the rung, o added to it, a how loud, l how long, h how hard, t its touch;
                                                                                                   s a blow on the body, th a thump, w water thrown, b a swell; nx the stone's next, -1 none */
typedef struct {                                        /* what swims */
    double x0, y0, x1, y1, t0, t1, knock, f, flash, lure, bite, atx, aty;
    int n;
    int8_t kind, dir, turn, rung, runs, updown, m, s, rot, bites;
} cr_t;
typedef struct { double p0, flash, t0, t1; float x, y, x0, x1; int8_t next; } stone_t;
typedef struct { double ang, x, y, z, air, phi, p; int k; } pose_t;
typedef struct {                                        /* what the sound's values and its note make of a tank, worked out again when one of them moves */
    double r[NM], asp, hs, f0, high, w1, w2, ring, norm;       /* how far each mode stands over the note; how wide and high; its note in Hz; what that does to the ear; its two waves; its note's part in how long it rings; how loud a blow is made */
    float g[NM], die[NM];                               /* how loud each mode is; how fast it dies, a second */
    float is[6];                                        /* what it was worked out from */
    int note, deep;
} form_t;
typedef struct {                                        /* a tank */
    float V[BK_NP], base[BK_NP], lock[BK_NP];           /* its values: the device's, or its own copy of what was thrown (bid), and a step's locks over them for as long as the note rings */
    uint32_t lockw[2], bid;
    int i, note, count;
    int8_t locked, held, ghost, up, dry, haspg, hascl, hasfrom, hasbumps;
    double used, loud, vel, s1, v1, s2, v2, side, nz, nl, wet, f, hit, hitx, bubT, lift, land, fallT, shake, fed, fedx, slow, wg, ck, dropE, fc, ed, wetEar, phi, lean, rainT, spl, spa, rip, swell, swellT, px, dr;
    int bubN, rainN, lside;
    float re[NR], im[NR], c[NR], s[NR], ex[NR], eg[NM], pg[4], cl[2], cv[2];     /* (cl, cv: where what CRACK made of it is, and how far it went in its last frame) */
    uint32_t rng;
    double m0, mp, ma, mf, mv, msd, fromT;              /* how it moves */
    int mk, mw, mn, mi, nme;
    pose_t from;
    float bumps[16];
    ev_t me[NEV];
    cr_t c0[MAXC];
    stone_t st[NST];
    struct { double t; int8_t j, r; } slides[NST];
    struct { double t; float x; int n : 31; unsigned hit : 1; } rq[NRAIN];
    int nslides, nrq;
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    double bent, bent0, press;                          /* the bend, its note's own with it, as z->bent was; its note's own pressure */
    form_t sh;
} tank_t;
typedef struct { double t, amp; float l, hard, x, tick, fall; int16_t note; int8_t T, kind, song, c, from; } knock_t;     /* a knock waiting, or a song (song: its kind and one) */
typedef struct { int8_t on, T, kind, hi, off; int note; uint32_t rng; double a, h0, f, fall, age, r1, d[2]; float h1, gl, gr, tn, tl, td, g[2], re[2], im[2], c[2], s[2], tick, lp; } ping_t;
typedef struct { int on, T, kind, end, t, n; double f0, f1, amp, ph, g, e, q; float gl, gr; } song_t;
typedef struct { int on, T, off, life, age; float x, g, gl, gr; double f, ph, a, die, rise, up; } bub_t;     /* ph its place in its wave, in turns */
typedef struct { float re, im, c, s, gl, gr; int16_t n, of; } fade_t;                 /* n ticks left of so many */
typedef struct { double t, vel; float x; int16_t note; int8_t src; } later_t;           /* a ripple's note, waiting. src: whose sound it has, -1 the device's as it is */
typedef struct { float base[BK_NP], lock[BK_NP]; uint32_t lockw[2], bid; int uses; } src_t;
typedef struct { float v[BK_NP]; int side, nudges; uint32_t bid; } thrown_t;

typedef struct {
    int track;                                          /* t + 1 */
    int place;                                          /* where the next strike lands, 1..100 across the tank; 0 not said */
    int ready, playing, was, loose, last, dared;        /* (dared: the dice were thrown by hand, and are heard if nothing plays) */
    double sr, bpm, beats, anchor, now, acted, actAt, press, lv, cf, fl;       /* (cf, fl: what the crack and the wash are smoothed by) */
    int hasact, at, seed;
    int home[NT], hkey, scale;                          /* the eight tanks' own notes; the scale, a bit a note of the twelve, 0 none */
    float v[BK_NP];                                     /* the device's values, as the last stretch had them */
    float plock[BK_NP];                                 /* a step with locks and no note, waiting for the stretch it falls in */
    uint32_t plockw[2], bids;
    struct { int n, k, moved; } did;
    thrown_t thrown[NTHROWN];
    int nthrown, nq, nfade, nlater, noff;
    tank_t T[NT];
    ping_t pings[NPING];
    bub_t bubs[NBUB];
    song_t songs[NSONG];
    knock_t q[NKNOCK];
    fade_t fades[NFADE];
    later_t later[NLATER];
    src_t src[NSRC];
    struct { double t; int i, n; } offs[NLATER];
    float L[TICK], R[TICK];
} brack_t;
static brack_t *BST[FD_NT];

#define VV(id) ((double)V[id])
#define VI(id) ((int)lroundf(V[id]))
static double clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double lerp(double a, double b, double u) { return a + (b - a) * u; }
static double hz(int n) { return n >= 0 && n < 128 ? g_hz[n] : 440 * pow(2, (n - 69) / 12.0); }
static double rnd(double x) { return floor(x + 0.5); }                  /* to the nearest whole number, a half up, as JavaScript's */
static double sq(double x) { return x * x; }
static int key(const tank_t *T) { return T->note + 12 * (int)lroundf(T->V[BK_OCTAVE]); }
static double cold_of(const tank_t *T) { return fmax(0, 0.5 - (double)T->V[BK_HEAT]) * 2; }
static double load_of(const liq_t *q, double water, int j) { return 1 / sqrt(1 + q->dens * (2.0 / (j + 1)) * pow(water, 4 + 2 * j)); }
static void form_note(const tank_t *T, form_t *f, int note, int deep)  /* the part its note has in it */
{
    const liq_t *q = &LIQS[(int)lroundf(T->V[BK_LIQUID])];
    const double cold = cold_of(T), w = T->V[BK_WATER];
    f->note = note, f->deep = deep, f->f0 = hz(note), f->ring = 1 / (pow(261.6 / f->f0, 0.45) * (1 + 3 * cold + (deep ? 300 * (cold - 0.8) : 0))), f->high = pow(f->f0 / 261.6, 0.55);
    {
        const double W = clamp(0.3 * sqrt(261.6 / f->f0), 0.12, 0.6) * sqrt(f->asp / 1.15), h = fmax(0.01, w * W * 1.2);
        f->w1 = q->run * q->run * M_PI / W * tanh(M_PI * h / W), f->w2 = q->run * q->run * 2 * M_PI / W * tanh(2 * M_PI * h / W);
    }
}
static tank_t LOOK;                                     /* (the tank looked at for a picture, a copy: too large for the stack of a small machine) */
static const form_t *form(tank_t *T)
{
    form_t *f = &T->sh;
    const float *V = T->V, is[6] = { V[BK_SHAPE], V[BK_MATERIAL], V[BK_RING], V[BK_WATER], V[BK_LIQUID], V[BK_HEAT] };
    const int note = key(T), deep = T->held && cold_of(T) > 0.8;
    int i, k;
    if (memcmp(is, f->is, sizeof is) || !(f->asp > 0)) {
        const int beside = T == &LOOK ? 0 : NT;         /* (a copy has no others beside it) */
        for (i = 0; i < beside && memcmp(is, T[i - T->i].sh.is, sizeof is); i++)
            ;
        if (i < beside && T[i - T->i].sh.asp > 0)           /* another tank is made of the same: as a rule all eight are */
            *f = T[i - T->i].sh;
        else {
            const mat_t *m = &MATS[(int)lroundf(V[BK_MATERIAL])];
            const liq_t *q = &LIQS[(int)lroundf(V[BK_LIQUID])];
            const double p = clamp(V[BK_SHAPE], 0, 1) * 4, u = p - (i = p >= 3 ? 3 : (int)p), cold = cold_of(T), w = V[BK_WATER], l0 = load_of(q, w, 0), t = m->t * pow(24, (double)V[BK_RING] - 0.55);
            double sum = 0;
            memcpy(f->is, is, sizeof is), f->asp = lerp(SHAPES[i].asp, SHAPES[i + 1].asp, u), f->hs = fmin(1.25, sqrt(1.15 / f->asp));
            for (k = 0; k < NM; k++) {
                const double lr = lerp(log(SHAPES[i].r[k]), log(SHAPES[i + 1].r[k]), u), g = lerp(SHAPES[i].g[k], SHAPES[i + 1].g[k], u) * exp(lr * m->b);
                f->r[k] = exp(lr) * load_of(q, w, k) / l0 * (1 + 0.012 * k * sq(cold)), f->g[k] = (float)g, sum += g;
                f->die[k] = (float)(6.907755278982137 * (1 + q->loss * w * w * (0.6 + 1.0 * k) * (1 - cold)) / (t * exp(-lr * m->p * (1 - 0.5 * cold))));
            }
            f->norm = 1.75 / pow(sum, 0.9);
        }
        form_note(T, f, note, deep);
    } else if (f->note != note || f->deep != deep)
        form_note(T, f, note, deep);
    return f;
}

/* ------------------------------------------------------------------ a tank's values, and what was thrown over the device's */
static const float *heard(const brack_t *z) { return z->nthrown ? z->thrown[z->nthrown - 1].v : z->v; }
static uint32_t heard_id(const brack_t *z) { return z->nthrown ? z->thrown[z->nthrown - 1].bid : 0; }
static void look(const brack_t *z, tank_t *T)           /* the values it has now */
{
    int i;
    memcpy(T->V, T->bid ? T->base : z->v, sizeof T->V);
    for (i = 0; T->locked && i < BK_NP; i++)
        if (T->lockw[i >> 5] >> (i & 31) & 1)
            T->V[i] = T->lock[i];
}
static void over(const brack_t *z, tank_t *T, const uint32_t *w, const float *lock, const float *base, uint32_t bid)
{
    T->bid = bid;
    if (bid && base != T->base)
        memcpy(T->base, base, sizeof T->base);
    T->lockw[0] = w ? w[0] : 0, T->lockw[1] = w ? w[1] & 1 : 0;
    if (w && lock != T->lock)
        memcpy(T->lock, lock, sizeof T->lock);
    T->locked = (T->lockw[0] | T->lockw[1]) != 0;
    look(z, T);
}
static void own(brack_t *z, int ring)                   /* back to the player's own sound. ring: what rings now takes it too */
{
    int i;
    z->nthrown = 0;
    for (i = 0; ring && i < NT; i++)
        over(z, &z->T[i], z->T[i].locked ? z->T[i].lockw : 0, z->T[i].lock, 0, 0);
}
static void lay(brack_t *z, int k, float v)             /* a value turned lies over everything thrown */
{
    int i;
    for (i = 0; i < z->nthrown; i++)
        z->thrown[i].v[k] = v;
    for (i = 0; i < NT; i++)
        z->T[i].base[k] = v;
    for (i = 0; i < NSRC; i++)
        z->src[i].base[k] = v;
}
static void hand(brack_t *z, const float *v)            /* values turned: they count at once, over anything thrown */
{
    int i, k;
    for (k = 0; k < BK_NP; k++) {
        if (z->v[k] == v[k])
            continue;
        z->v[k] = v[k];
        if (k != BK_ONHIT)
            lay(z, k, v[k]);
    }
    for (i = 0; i < NT; i++)
        look(z, &z->T[i]);
}
static double place_of(const brack_t *z)                /* where the song is, in quarter notes: the timeline's place where the track follows it, else the clock since Play */
{
    float pos;
    const int t = z->track - 1;
    return t >= 0 && (P.afol >> t & 1) && q_arr_pos(&pos) ? (double)pos / 4 : z->beats;
}
static int in_hand(const brack_t *z)                    /* a tank is held, by more than a ripple or the dice's own strike, which let go by themselves */
{
    int i, k, n = 0;
    for (i = 0; i < NT; i++) {
        for (k = 0; k < z->noff && !(z->offs[k].i == i && z->offs[k].n == z->T[i].count); k++)
            ;
        n += z->T[i].held && k == z->noff;
    }
    return n;
}
void bk_own(int t) { if (BST[t & (FD_NT - 1)]) own(BST[t & (FD_NT - 1)], 0); }
static void act(brack_t *z, int k)                      /* ON HIT: the sound nudged, the dice thrown, or one of those taken back. It lies over the player's own values and never changes them */
{
    const thrown_t *top = z->nthrown ? &z->thrown[z->nthrown - 1] : 0;
    thrown_t q;
    int n, moved = 0;
    if (k <= BKA_OFF || k > BKA_UNDO)
        return;
    if (!z->playing) {                                  /* (a chord throws once) */
        if (z->now - z->acted < 0.12 * 60 / z->bpm * z->sr)
            return;
        z->acted = z->now, n = --z->loose;
    } else {
        const double at = place_of(z), gone = z->hasact ? at - z->actAt : 1;
        if (gone >= 0 && gone < 0.12)
            return;
        z->actAt = at, z->hasact = 1, z->acted = -1e9, n = 1 + (int)floor(at * 8 + 0.27);
    }
    if (k == BKA_UNDO)
        z->nthrown -= z->nthrown > 0;
    else {
        memcpy(q.v, heard(z), sizeof q.v);
        q.side = top ? top->side : 0, q.nudges = top ? top->nudges : 0;
        if (k == BKA_DICE) {
            const int side = (int)floor(bk_hash(z->seed, n, 71, 0) * BK_SIDES);
            bk_throw(side, q.v), q.side = side + 1, q.nudges = 0;
        } else
            moved = bk_nudge(q.v, (int)floor(bk_hash(z->seed, n, 72, 0) * 1e6)), q.nudges++;
        q.v[BK_ONHIT] = z->v[BK_ONHIT], q.bid = ++z->bids ? z->bids : ++z->bids;
        if (z->nthrown == NTHROWN)
            memmove(z->thrown, z->thrown + 1, sizeof z->thrown[0] * (NTHROWN - 1)), z->nthrown--;
        z->thrown[z->nthrown++] = q;
    }
    z->did.n++, z->did.k = k, z->did.moved = moved;
}

/* ------------------------------------------------------------------ a new tank, a new instrument */
static void fresh(brack_t *z, int i)
{
    tank_t *T = &z->T[i];
    int k;
    memset(T, 0, sizeof *T);
    T->i = i, T->note = z->home[i], T->used = -1, T->vel = 0.8, T->side = 1, T->hitx = 0.5, T->land = T->fed = -1, T->fedx = 0.5, T->slow = 1, T->fc = 9000, T->ed = -0.4, T->dry = 1;
    T->mw = (int)lroundf(z->v[BK_MOTION]), T->mp = T->mv = T->msd = 1, T->spl = T->rip = T->hit = NEVER;
    for (k = 0; k < NST; k++)
        T->st[k].x = 0.16 + 0.136 * k + 0.06 * bk_hash(z->seed, i, k, 21), T->st[k].flash = NEVER, T->st[k].next = -1;
    for (k = 0; k < MAXC; k++) {
        cr_t *c = &T->c0[k];
        c->x0 = c->x1 = 0.3 + 0.4 * bk_hash(z->seed, i, k, 1), c->y0 = c->y1 = 0.35 + 0.3 * bk_hash(z->seed, i, k, 2);
        c->dir = 1, c->flash = c->lure = c->bite = NEVER, c->m = c->s = -1;
    }
    over(z, T, 0, 0, 0, 0);
}
static void anew(brack_t *z)
{
    int i;
    z->now = z->anchor = 0, z->at = TICK, z->lv = -1, z->nq = z->nfade = z->nlater = z->noff = 0;
    for (i = 0; i < NT; i++)
        fresh(z, i);
    memset(z->pings, 0, sizeof z->pings), memset(z->bubs, 0, sizeof z->bubs), memset(z->songs, 0, sizeof z->songs), memset(z->src, 0, sizeof z->src);
    memset(z->L, 0, sizeof z->L), memset(z->R, 0, sizeof z->R);
}
#define STILL 0.00003                                   /* a tank this quiet is still */
/* Play: all that is counted begins again, so that a song is the same each time it is played. Silent, it is a new instrument to the bit. Else what
 * still rings, rings on from where it is, and the rest is new */
static void begin(brack_t *z)
{
    int i, silent = !z->nfade;
    double t0 = z->now;
    for (i = 0; i < NT; i++) silent &= !(z->T[i].held || z->T[i].loud >= STILL);
    for (i = 0; i < NPING; i++) silent &= !z->pings[i].on;
    for (i = 0; i < NSONG; i++) silent &= !z->songs[i].on;
    for (i = 0; i < NBUB; i++) silent &= !z->bubs[i].on;
    own(z, 0), z->hasact = 0, z->acted = -1e9, z->loose = 0;
    if (silent) {
        anew(z);
        return;
    }
    z->nq = z->nlater = z->noff = 0, z->now = 0, memset(z->src, 0, sizeof z->src);
    for (i = 0; i < NT; i++) {
        static tank_t O;                                /* (one thread makes the sound; too large for its stack on a small machine) */
        tank_t *T = &z->T[i];
        O = *T, fresh(z, i);
        if (!(O.held || O.loud >= STILL))
            continue;
        memcpy(T->re, O.re, sizeof T->re), memcpy(T->im, O.im, sizeof T->im), memcpy(T->c, O.c, sizeof T->c), memcpy(T->s, O.s, sizeof T->s), memcpy(T->ex, O.ex, sizeof T->ex), memcpy(T->eg, O.eg, sizeof T->eg);
        memcpy(T->pg, O.pg, sizeof T->pg), memcpy(T->cl, O.cl, sizeof T->cl), memcpy(T->cv, O.cv, sizeof T->cv), T->haspg = O.haspg, T->hascl = O.hascl, T->rng = O.rng;
        T->loud = O.loud, T->note = O.note, T->held = O.held, T->vel = O.vel, T->s1 = O.s1, T->v1 = O.v1, T->s2 = O.s2, T->v2 = O.v2, T->nz = O.nz, T->nl = O.nl, T->wet = O.wet, T->wg = O.wg, T->ck = O.ck;
        T->dropE = O.dropE, T->ed = O.ed, T->wetEar = O.wetEar, T->fc = O.fc, T->dry = O.dry, T->phi = O.phi, T->lean = O.lean, T->lside = O.lside, T->lift = O.lift, T->up = O.up, T->used = O.used - t0, T->ch = O.ch, T->bent = O.bent, T->bent0 = O.bent0, T->press = O.press;
        over(z, T, O.locked ? O.lockw : 0, O.lock, O.base, O.bid);
    }
}

void bk_bind(void *state, int t) { brack_t *z = state; z->track = t + 1; BST[t & (FD_NT - 1)] = z; }
static struct { uint32_t id; int n; uint64_t at[BK_NP]; bk_sound s[BK_NPAST]; } PAST[FD_NT];      /* (at: when a value was turned last, and one; 0 not since anything else was kept) */
static void past_sweep(void);
void bk_unbind(void *state)                             /* (another instrument now: the picture no longer reads this one) */
{
    const brack_t *z = state;
    if (z->track && BST[(z->track - 1) & (FD_NT - 1)] == z)
        BST[(z->track - 1) & (FD_NT - 1)] = 0;
    past_sweep();                                       /* (and its history goes with it) */
}
void bk_forget(void) { memset(BST, 0, sizeof BST), memset(PAST, 0, sizeof PAST); }    /* the engine begun again: every state is freed */
void bk_fresh(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (BST[t]) {
            const int track = BST[t]->track;
            memset(BST[t], 0, sizeof *BST[t]), BST[t]->track = track;
        }
    memset(PAST, 0, sizeof PAST);
}
void bk_place_at(int t, int place) { brack_t *z = BST[t & (FD_NT - 1)]; if (z) z->place = place < 0 ? 0 : place > 100 ? 100 : place; }
static int is_brackish(int t) { return t >= 0 && t < FD_NT && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BRACKISH; }
static int home_of(int t, int i)                        /* the note tank i has of its own: the track's scale, up from the C in the middle */
{
    const int p = 60 + 12 * P.t[t].oct + m_t_scale_pitch(&P.t[t], i);
    return p < BK_NOTE_TOP ? BK_NOTE_TOP : p > 127 ? 127 : p;
}

/* ------------------------------------------------------------------ the body, the ear, the notes a knock may be */
static int kinds(const tank_t *T) { const int n = (int)lroundf(T->V[BK_COUNT]); return T->V[BK_CREATURE] > 0.5f ? n < 0 ? 0 : n > MAXC ? MAXC : n : 0; }
static double lift(const brack_t *z, const tank_t *T)   /* a step's own LEVEL, or a thrown one, over the device's */
{
    const double a = T->V[BK_LEVEL], b = z->v[BK_LEVEL];
    return a == b ? 1 : fmin(400, sq(a / fmax(0.05, b)));
}
/* the ear: how loud it hears a frequency in this tank, as deep as it is now */
typedef struct { float fc, a, b, c; } ear_t;
static ear_t ear(const tank_t *T)
{
    const double q = T->V[BK_FOCUS], wet = T->wetEar;
    return (ear_t){ (float)(1 / T->fc), (float)(wet * 0.92 * q * q), (float)(wet * q * (0.7 + 2.1 * q)), (float)(1 / (0.8 - 0.62 * q)) };
}
static inline v4 hears(v4 f, v4 fc, v4 a, v4 b, v4 c)
{
    const v4 x = vmul(f, fc), x2 = vmul(x, x), o = vlog2(x), lp = vdiv(V4(1), vroot(vadd(V4(1), vmul(x2, x2)))), e = vmul(o, c);
    return vadd(vmul(lp, vsub(V4(1), vmul(a, vlow(V4(1), vtop(V4(0), vsub(V4(0), o)))))), vmul(b, vexp2(vtop(V4(-120), vmul(vmul(e, e), V4(-1.4426950409))))));
}
static float hear(const tank_t *T, double f)
{
    const ear_t e = ear(T);
    float o[4];
    vto(o, hears(V4(f), V4(e.fc), V4(e.a), V4(e.b), V4(e.c)));
    return o[0];
}
static void picks(const tank_t *T, float *p)            /* a mode has its own places: how loud the ear hears each from where it is across the tank */
{
    const double c = cos(M_PI * (double)T->V[BK_EARX]);
    double a = 1, b = c;
    int k;
    for (k = 0; k < NM; k++) {
        const double q = fabs(b), n = 2 * c * b - a;
        p[k] = (float)(k ? 0.08 + 0.92 * q : 0.35 + 0.65 * q), a = b, b = n;
    }
}
static int chord(const brack_t *z, const tank_t *T)     /* what is held, a bit a note of the twelve */
{
    int i, m = 1 << T->note % 12;
    for (i = 0; i < NT; i++)
        if ((z->T[i].held && !z->T[i].ghost) || z->T[i].loud > 0.02)
            m |= 1 << z->T[i].note % 12;
    return m;
}
static int notes_of(const brack_t *z, const tank_t *T) { const int n = (int)lroundf(T->V[BK_NOTES]); return n == 2 && !z->scale ? 1 : n; }        /* (with the track's scale off, SCALE is as CHORD) */
static int kind_iv(int iv) { return iv != 1 && iv != 6 && iv != 11; }   /* (without what rubs against the note: a semitone, a tritone, a major seventh) */
static int rungs(const brack_t *z, const tank_t *T, int *out)          /* the notes a knock may be, low to high up the glass: how many, 9 at most */
{
    const int n = T->note, o = 12 * (int)lroundf(T->V[BK_OCTAVE]), way = notes_of(z, T);
    int p, c = 0;
    if (way == 1) {
        const int m = chord(z, T);
        if (m & (m - 1)) {
            for (p = n; p <= n + 26 && c < 8; p++)
                if (m >> p % 12 & 1)
                    out[c++] = p + o;
            return c;
        }
    }
    if (way == 2) {
        for (p = n; p <= n + 24 && c < 9; p++)
            if (kind_iv((p - n) % 12) && (z->scale >> p % 12 & 1))
                out[c++] = p + o;
        if (!c)                                         /* (a note with none of the scale over it: itself) */
            out[c++] = n + o;
        return c;
    }
    out[0] = n + o, out[1] = n + 12 + o, out[2] = n + 19 + o, out[3] = n + 24 + o;
    return 4;
}
static int walk(const brack_t *z, const tank_t *T, int p, int up)      /* the next note a ripple comes to */
{
    const int way = notes_of(z, T), m = way == 1 ? chord(z, T) : 0;
    int q;
    for (q = p + up; q > 12 && q < 115; q += up) {
        const int iv = ((q - T->note) % 12 + 12) % 12;
        if (way == 0 ? iv == 0 || iv == 7 : way == 1 ? m >> q % 12 & 1 : kind_iv(iv) && (z->scale >> q % 12 & 1))
            return q;
    }
    return p;
}
/* a blow on the body, added to what it is doing */
static void strike(brack_t *z, tank_t *T, double amp, double hard, double vel, double x)
{
    static const double CS[4] = { 1, 0.9210609940028851, 0.6967067093471654, 0.3623577544766736 }, SN[4] = { 0, 0.3894183423086505, 0.7173560908995228, 0.9320390859672263 };       /* of 0, 0.4, 0.8 and 1.2 */
    const form_t *b = form(T);
    const double tc = 2 * b->f0 * 0.0021 * exp(-4.135166556742356 * hard) * (1.45 - 0.8 * vel), c0 = cos(0.6 + 0.9 * (x - 0.5)), s0 = sin(0.6 + 0.9 * (x - 0.5));
    int j;
    amp *= b->norm;
    for (j = 0; j < NR; j++) {
        const int k = RK[j];
        const double a = amp * b->g[k] / (1 + sq(b->r[k] * tc));
        if (b->f0 * b->r[k] > z->sr * 0.45)
            continue;
        T->ex[j] += (float)(k < 4 ? a * (RA[j] ? s0 * CS[k] + c0 * SN[k] : c0 * CS[k] - s0 * SN[k]) : a);
    }
}
static void fade(brack_t *z, float re, float im, float c, float s, double gl, double gr, int n)
{
    if (z->nfade < NFADE)
        z->fades[z->nfade++] = (fade_t){ re, im, c, s, (float)gl, (float)gr, (int16_t)n, (int16_t)n };
}

/* ------------------------------------------------------------------ knocks, songs, bubbles */
static knock_t *queued(brack_t *z, tank_t *T, double off)                /* a place in the queue, for its moment; 0: it is full */
{
    knock_t *q = z->nq < NKNOCK ? &z->q[z->nq++] : 0;
    if (q)
        memset(q, 0, sizeof *q), q->t = z->now + fmax(0, rnd(off)), q->T = (int8_t)T->i;
    return q;
}
static void ping(brack_t *z, tank_t *T, int note, double amp, double l, double hard, double off, double x, double tick, double fall, int kind)
{
    knock_t *q = queued(z, T, off);
    if (q)
        q->note = (int16_t)note, q->amp = amp, q->l = (float)l, q->hard = (float)hard, q->x = (float)x, q->tick = (float)tick, q->fall = (float)fall, q->kind = (int8_t)kind;
}
/* the whale (1): one long note that glides to its pitch. The eel (0): a crackle at the note, all sidebands. The axolotl (2): a short call that scoops up to it */
static void sing(brack_t *z, tank_t *T, int kind, int note, double amp, double secs, double x, int from)
{
    song_t *p = 0;
    int i;
    for (i = 0; i < NSONG && !p; i++)
        if (!z->songs[i].on)
            p = &z->songs[i];
    if (!p)                                             /* so many at once is a choir already */
        return;
    memset(p, 0, sizeof *p);
    p->on = 1, p->kind = kind, p->T = T->i, p->f1 = hz(note), p->f0 = hz(note + from), p->amp = amp, p->n = (int)rnd(fmin(8, secs) * z->sr), p->g = hear(T, p->f1), p->q = 1;
    {
        const double pan = clamp(0.5 + (x - 0.5) * (double)T->V[BK_SPREAD], 0, 1), up = lift(z, T);
        p->gl = (float)(up * cos(pan * M_PI / 2)), p->gr = (float)(up * sin(pan * M_PI / 2));
    }
}
static void turn(const brack_t *z, ping_t *p)
{
    const double falls = p->fall != 0 && p->age < 0.6 ? 1 + p->fall * exp(-p->age / 0.028) : 1;
    int i;
    for (i = 0; i < 2; i++) {
        const double w = TAU * fmin(p->f * (i ? p->r1 : 1) * falls * (1 + z->T[p->T].bent), z->sr * 0.45) / z->sr;
        p->c[i] = (float)(p->d[i] * cos(w)), p->s[i] = (float)(p->d[i] * sin(w));
    }
}
/* a knock: a small ring of two partials at its own note, and the touch itself */
static void sound(brack_t *z, const knock_t *q, int off)
{
    tank_t *T = &z->T[q->T];
    const float *V = T->V;
    const double sr = z->sr;
    const int Q = q->kind;
    ping_t *p = 0, *low = 0;
    int i;
    if (q->song) {
        cr_t *c = &T->c0[q->c];
        c->flash = q->t, c->atx = c->x1, c->aty = c->y1;
        sing(z, T, q->song - 1, q->note, q->amp, q->l, q->x, q->from);
        return;
    }
    for (i = 0; i < NPING; i++) {
        ping_t *v = &z->pings[i];
        if (!v->on) {
            if (!p)
                p = v;
        } else if (v->T == T->i && v->note == q->note && v->kind == Q && v->fall == 0 && q->fall == 0) {
            p = v;
            break;
        } else if (!low || v->a < low->a)
            low = v;
    }
    if (!p) {                                           /* all in use: the quietest is let go softly, or the new one, if that is quieter still */
        if (low->a > q->amp)
            return;
        p = low;
        for (i = 0; i < 2; i++)
            fade(z, p->re[i], p->im[i], p->c[i], p->s[i], p->gl * p->g[i], p->gr * p->g[i], FADE);
        p->on = 0;
    }
    const double hard = Q ? fmin(1, q->hard + STONE[Q].hard) : q->hard, f = fmin(hz(q->note), sr * 0.4), tc = 0.0032 * pow(0.045, hard),
                 t = fmax(0.04, 0.75 * (Q ? STONE[Q].k : MATS[VI(BK_MATERIAL)].k) * q->l * pow(4, VV(BK_RING) - 0.55) * pow(523 / f, 0.35)), r1 = Q ? STONE[Q].r : form(T)->r[1], amp = q->amp;
    if (!p->on) {                                       /* a place that rings already is struck again where it is; a new one starts here */
        const double pan = clamp(0.5 + ((double)q->x - 0.5) * VV(BK_SPREAD), 0, 1), up = lift(z, T);
        memset(p, 0, sizeof *p);
        p->on = 1, p->T = (int8_t)T->i, p->note = q->note, p->kind = (int8_t)Q, p->g[0] = hear(T, f), p->g[1] = hear(T, f * r1), p->gl = (float)(up * cos(pan * M_PI / 2)), p->gr = (float)(up * sin(pan * M_PI / 2));
        p->rng = (uint32_t)(q->note * 7919 + T->i * 104729 + (int)((int64_t)z->now & 0xffff));
    }
    p->f = f, p->fall = q->fall, p->d[0] = fall(6.907755278982137 / (t * sr)), p->d[1] = fall(6.907755278982137 / (t * (Q ? 0.7 : 0.4) * sr)), p->r1 = r1;
    turn(z, p);
    p->h0 = amp, p->h1 = f * r1 > sr * 0.45 ? 0 : (float)(amp * (Q ? STONE[Q].g : 0.3) / (1 + sq(2 * f * r1 * tc))), p->hi = 0, p->off = (int8_t)off, p->a = fmax(p->a, amp);
    {
        const double h = fmin(1, VV(BK_HARD) * 1.8);    /* (a soft hand: the touch is felt, not heard) */
        p->tn = (float)(q->tick * amp * (0.12 + 0.88 * h * h)), p->tl = (float)(0.1 + 0.3 * h);
    }
    p->td = (float)fall(1 / ((0.0016 + 0.008 * q->tick) * sr));
    strike(z, T, amp * 0.12, q->hard, 0.5, q->x);
}
static void bubble(brack_t *z, tank_t *T, double after, double amp, double h, int up)
{
    bub_t *p = 0;
    double f, r, d;
    int i, R[9], n;
    for (i = 0; i < NBUB && !p; i++)
        if (!z->bubs[i].on)
            p = &z->bubs[i];
    if (!p)
        return;
    n = rungs(z, T, R);
    const double big = LIQS[(int)lroundf(T->V[BK_LIQUID])].bub;
    f = hz(R[(int)floor(h * n * 0.999)] + up);
    while (f < 650 * big) f *= 2;
    while (f > 4200 * big) f /= 2;
    r = 3.26 / f, d = 0.13 / r + 0.0072 * pow(r, -1.5);
    p->on = 1, p->age = 0, p->off = p->life = (int)fmax(0, rnd(after * z->sr)), p->f = f, p->ph = 0, p->a = amp * 0.3, p->die = d * 0.6 / z->sr, p->rise = d * 0.035 / z->sr, p->up = 1, p->x = (float)(0.2 + 0.6 * h), p->T = T->i, p->g = hear(T, f);
    {
        const double pan = 0.5 + ((double)p->x - 0.5) * (double)T->V[BK_SPREAD], lv = lift(z, T);
        p->gl = (float)(lv * cos(pan * M_PI / 2)), p->gr = (float)(lv * sin(pan * M_PI / 2));
    }
}

/* ------------------------------------------------------------------ what swims */
static double top_of(const tank_t *T) { return clamp(T->V[BK_WATER], 0.06, 1); }        /* the surface, 0 the floor, 1 the rim */
static double eased(double u) { return (1 - exp(-2.2 * u)) / (1 - exp(-2.2)); }
static void where(const brack_t *z, cr_t *c)            /* its place now, made its place to leave from */
{
    const double e = eased(c->t1 > c->t0 ? clamp((z->now - c->t0) / (c->t1 - c->t0), 0, 1) : 1);
    c->x0 = c->x0 + (c->x1 - c->x0) * e, c->y0 = c->y0 + (c->y1 - c->y0) * e, c->t0 = c->t1 = z->now, c->x1 = c->x0, c->y1 = c->y0;
}
static double snap(const brack_t *z, const tank_t *T, double t, double least)          /* the first line of the grid at or after t (never sooner than least from now) */
{
    const double g = BK_GRIDB[(int)lroundf(T->V[BK_GRID])] * 60 / z->bpm * z->sr;
    if (!(g > 0))
        return rnd(t);
    return rnd(z->anchor + ceil((fmax(t - g * 0.5, z->now + least) - z->anchor) / g - 1e-6) * g);
}
static double gap(const brack_t *z, const tank_t *T) { const double g = BK_GRIDB[(int)lroundf(T->V[BK_GRID])]; return g > 0 ? fmin(0.5, g) * 60 / z->bpm : 0.17; }       /* from one call of the axolotl to the next */
enum { GOLDFISH = 1, MINNOWS, JELLYFISH, CRAB, EEL, WHALE, ANGLER, BEAR, AXOLOTL };
static void leg(brack_t *z, tank_t *T, cr_t *c, int k, int fright)     /* where it goes next, and when it will be there */
{
    const int kind = (int)lroundf(T->V[BK_CREATURE]), n = c->n++;
    const double sr = z->sr, now = z->now, slow = pow(2, k * 0.13) * T->slow, top = top_of(T);
    const int fed = T->fed >= 0 && now < T->fed, seed = z->seed * 131 + T->i;
    int R[9], nr, go;
#define H(q) bk_hash(seed, k, n, (q))
    c->kind = (int8_t)kind;
    if (kind == CRAB) {                                 /* a step at a time along the floor */
        const double step = 0.075 + 0.05 / fmax(0.15, c->f);
        double x;
        go = c->f > 0.12;
        if (fright)
            c->dir = H(1) < 0.5 ? -1 : 1;
        x = c->x0 + c->dir * 0.09, c->turn = 0;
        if (x > 0.93 || x < 0.07)
            c->dir = (int8_t)-c->dir, x = c->x0 + c->dir * 0.09, c->turn = 1;
        c->y1 = 0.02, c->x1 = go ? x : c->x0, c->knock = go ? (0.3 + 0.5 * c->f) * (c->turn ? 1.5 : n & 1 ? 0.7 : 1) : 0, c->t0 = now, c->t1 = snap(z, T, now + (go ? step * slow : 0.4) * sr, 0.05 * sr);
        return;
    }
    if (kind == JELLYFISH) {                            /* a squeeze, a rise, a sinking */
        const double per = (0.9 + 0.35 * k) * (1.4 - 0.7 * c->f) * T->slow;
        go = c->f > 0.05;
        c->x1 = clamp(c->x0 + (H(1) - 0.5) * 0.25, 0.2, 0.8), c->y1 = clamp(c->y0 > top * 0.7 ? c->y0 - 0.12 : c->y0 + 0.16, 0.12, top * 0.8);
        c->knock = go ? 0.35 + 0.65 * c->f : 0, c->t0 = now, c->t1 = snap(z, T, now + per * sr, 0.35 * sr);
        return;
    }
    if (kind == WHALE) {                                /* a long drift, and a song on the way */
        const double per = (2.6 + 1.1 * H(4)) * (1.3 - 0.5 * c->f) * slow;
        go = c->f > 0.05, nr = rungs(z, T, R);
        c->x1 = c->x0 < 0.5 ? 0.62 + 0.2 * H(1) : 0.18 + 0.2 * H(1), c->y1 = clamp((0.25 + 0.5 * H(2)) * top, 0.1, top - 0.08), c->knock = 0, c->t0 = now, c->t1 = snap(z, T, now + per * sr, 0.8 * sr);
        if (go)
            sing(z, T, 1, R[(int)floor(H(3) * (nr < 5 ? nr : 5) * 0.999)], (0.3 + 0.7 * c->f) * 0.15, (c->t1 - c->t0) / sr * 0.8, (c->x0 + c->x1) / 2, H(5) < 0.5 ? -5 : 7), c->flash = now, c->atx = c->x0, c->aty = c->y0;
        return;
    }
    if (kind == ANGLER) {                               /* it hangs low and swings its lamp, three times. Then it bites */
        go = c->f > 0.08 || fed;
        if (fright || !go)
            c->m = -1;
        c->m = (int8_t)(go ? (c->m + 1) % 4 : -1), c->bites = go && (c->m == 3 || fed), c->t0 = now;
        if (!go) {
            c->knock = 0, c->x1 = 0.3 + 0.4 * H(1), c->y1 = clamp(top * (0.25 + 0.3 * H(2)), 0.05, top), c->t1 = rnd(now + (1.8 + 1.6 * H(4)) * T->slow * sr);
            return;
        }
        c->knock = 0.35 + 0.65 * c->f;
        if (c->bites)
            c->x1 = c->x0 < 0.5 ? 0.92 : 0.08, c->y1 = clamp(top * (0.3 + 0.45 * H(3)), 0.05, top), c->t1 = snap(z, T, now + 0.17 * slow * sr, 0.09 * sr);
        else
            c->x1 = clamp(c->x0 + (c->x0 < 0.5 ? -0.06 : 0.06) + (H(1) - 0.5) * 0.08, 0.15, 0.85), c->y1 = clamp(top * (0.25 + 0.2 * H(2)), 0.05, top), c->t1 = snap(z, T, now + (0.19 + 0.26 * (1 - c->f)) * slow * sr, 0.1 * sr);
        return;
    }
    if (kind == BEAR) {                                 /* the tardigrade: a step, and a step, and a step. Cold is nothing to it */
        go = c->f > 0.06;
        if (c->s < 0) c->s = (int8_t)(k * 5 % 16);
        if (go) c->s = (int8_t)((c->s + 1) % 16);
        c->dir = c->s && c->s <= 8 ? 1 : -1, c->x1 = WAY[LAP[c->s]].x, c->y1 = WAY[LAP[c->s]].y, c->rot = WAY[LAP[c->s]].wall, c->rung = WAY[LAP[c->s]].rung;
        c->knock = go ? 0.4 + 0.6 * c->f : 0, c->t0 = now, c->t1 = snap(z, T, now + (go ? 0.15 + 0.13 * (1 - c->f) : 0.4) * sr, 0.06 * sr);
        return;
    }
    if (kind == AXOLOTL) {                              /* over to the glass, and there it sings */
        go = c->f > 0.05 || fed, nr = rungs(z, T, R);
        c->t0 = now, c->knock = go ? 0.4 + 0.6 * c->f : 0, c->rung = (int8_t)floor(H(1) * (nr < 5 ? nr : 5) * 0.999);
        c->x1 = go ? (c->x0 < 0.5 ? 0.92 : 0.08) : 0.25 + 0.5 * H(2), c->y1 = clamp(top * (0.3 + 0.5 * H(3)), 0.05, top);
        c->t1 = go ? snap(z, T, now + fmax((0.45 + 0.9 * (1 - c->f)) * slow, 4.4 * gap(z, T)) * sr, 0.3 * sr) : rnd(now + (1.7 + 1.5 * H(4)) * T->slow * sr);
        return;
    }
    {                                                   /* the goldfish, the minnows, the eel: from side to side */
        const int school = kind == MINNOWS;
        const double dur = 0.115 * (school ? 1.7 : kind == EEL ? 1.5 : 1) * slow / fmax(0.05, c->f);
        int rung, mid;
        go = c->f > 0.13 || fed, nr = rungs(z, T, R), rung = (int)floor(H(1) * nr * 0.999);
        c->t0 = now;
        if (!go) {
            c->knock = 0, c->x1 = 0.22 + 0.56 * H(2), c->y1 = clamp((0.2 + 0.6 * H(3)) * top, 0.05, top - 0.04), c->t1 = rnd(now + (1.6 + 1.8 * H(4)) * T->slow * sr);
            return;
        }
        c->x1 = c->x0 < 0.5 ? 0.96 : 0.04;
        if (H(5) < 0.18)                                /* now and then the floor or the surface, not a side */
            c->x1 = 0.3 + 0.4 * H(6);
        mid = c->x1 > 0.05 && c->x1 < 0.95, c->rung = (int8_t)(fed ? nr - 1 - rung % 2 : rung);
        c->y1 = clamp((c->rung + 0.5) / nr * top, 0.05, top - 0.03);
        if (mid)
            c->y1 = c->rung > nr / 2.0 ? top : 0.03;
        if (fed)
            c->x1 = clamp(T->fedx + (H(6) - 0.5) * 0.2, 0.06, 0.94), c->y1 = top;
        c->knock = 0.25 + 0.75 * c->f, c->runs = (int8_t)(school ? 3 + n % 2 : 1), c->updown = H(7) < 0.5 ? -1 : 1;
        c->t1 = snap(z, T, now + (fed ? 0.2 : dur) * sr, 0.07 * sr);
    }
#undef H
}
static int within(int v, int n) { return v < 0 ? 0 : v >= n ? n - 1 : v; }
static void swell(tank_t *T, double how) { T->swell = fmax(T->swell, how), T->swellT = 0; }
static void arrive(brack_t *z, tank_t *T, cr_t *c, int k)              /* it is there: the knock */
{
    const float *V = T->V;
    const int kind = c->kind, note = key(T), side = c->x1 > 0.5 ? 1 : -1;
    const double off = c->t1 - z->now;
    int R[9], nr, q;
    c->x0 = c->x1, c->y0 = c->y1;
    if (c->knock > 0) {
        if (kind != AXOLOTL && !(kind == ANGLER && !c->bites))
            c->flash = c->t1, c->atx = c->x1, c->aty = c->y1;
        nr = rungs(z, T, R);
        if (kind == ANGLER && !c->bites) {
            static const int8_t LAMP[3] = { 0, 2, 1 };
            c->lure = c->t1;
            q = nr - 1 - LAMP[c->m % 3];
            ping(z, T, R[q < 0 ? 0 : q] + (note < 66 ? 12 : 0), 0.085 * c->knock, 2, 0.12, off, c->x1, 0.02, 0, 0);
        } else if (kind == ANGLER) {
            c->bite = c->t1;
            ping(z, T, note - 12 < 28 ? 28 : note - 12, 0.27 * c->knock, 0.55, 0.3, off, c->x1, 0.2, 0.9, 0), ping(z, T, note, 0.1 * c->knock, 0.35, 0.7, off, c->x1, 0.3, 0, 0);
            T->v1 += side * 1.6, T->v2 += 2.2, T->wet = fmax(T->wet, 0.35 * VV(BK_SPLASH));
            for (q = 0; q < 2 && VV(BK_HEAT) > 0.15; q++)
                bubble(z, T, off / z->sr + 0.05 + 0.08 * q, 0.2 * VV(BK_SPLASH), bk_hash(z->seed, T->i, c->n * 4 + q, 61), 12);
        } else if (kind == BEAR)
            ping(z, T, R[c->rung < nr - 1 ? c->rung : nr - 1], 0.2 * c->knock, 0.42, 0.14, off, c->x1, 0.04, 0.3, 0);
        else if (kind == AXOLOTL) {
            const double g = gap(z, T);
            for (q = 0; q < 4; q++) {
                const int up = c->rung + (q & 1 ? 2 : 0);
                knock_t *w = queued(z, T, off + q * g * z->sr);
                if (w)
                    w->song = 3, w->c = (int8_t)k, w->note = (int16_t)R[up < nr - 1 ? up : nr - 1], w->amp = 0.15 * c->knock * (0.3 + 0.7 * q / 3), w->l = (float)fmin(0.34, g * 1.25), w->x = (float)c->x1, w->from = -4;
            }
        } else if (kind == JELLYFISH)
            swell(T, c->knock), T->v2 += 0.8;
        else if (kind == CRAB)
            ping(z, T, note + (c->turn ? 0 : c->n & 1 ? 12 : 7) + (note < 54 ? 12 : 0), 0.2 * c->knock, 0.2, 0.6, off, c->x1, 0.16, 0, 0);
        else if (kind == EEL)
            sing(z, T, 0, R[within(c->rung, nr)] + (note < 50 ? 12 : 0), 0.085 * (0.4 + 0.6 * c->knock), 0.09 + 0.16 * bk_hash(z->seed, T->i, c->n, 41), c->x1, 0), T->v2 += 1.5;
        else {
            for (q = 0; q < c->runs; q++)
                ping(z, T, R[within(c->rung + q * c->updown, nr)] + (kind == MINNOWS ? 12 : 0), (kind == MINNOWS ? 0.075 : 0.17) * c->knock * (1 - 0.12 * q), kind == MINNOWS ? 0.4 : 1, kind == MINNOWS ? 0.6 : 0.3 + 0.3 * c->knock, off + q * 0.034 * z->sr, c->x1, 0.06, 0, 0);
            T->v1 += side * 0.5 * c->knock;
            if (c->y1 >= top_of(T) - 0.01)
                T->wet = fmax(T->wet, 0.25 * VV(BK_SPLASH));
        }
    }
    if (kind == JELLYFISH && c->f < 0.05)
        c->knock = 0;
    leg(z, T, c, k, 0);
}

/* ------------------------------------------------------------------ how the tank moves */
static pose_t pose(tank_t *T, double t, int bare, double sr)           /* where the tank is at a moment. ang: turned (right is more). x, y: moved, in tank heights. z: near 1, far 0. phi: which way is up for the water. air: how weightless */
{
    const int k = T->mk ? T->mk : (int)lroundf(T->V[BK_MOTION]);
    const double A = T->mk ? T->ma : 0, V = pow(A, 0.6), sd = T->msd, p = T->mk ? clamp((t - T->m0) / T->mp, 0, 1) : 0, w = TAU * p;
    pose_t P = { 0, 0, 0, 1, 0, 0, p, k };
    switch (k) {
    case 1: P.ang = sd * V * 0.3 * sin(w), P.x = sd * V * 0.1 * sin(w), P.phi = -P.ang; break;
    case 2: P.ang = sd * V * 0.5 * sin(w), P.x = -1.55 * sin(P.ang), P.y = 1.55 * (1 - cos(P.ang)), P.phi = -0.4 * P.ang; break;
    case 3:
        P.y = 0.24;
        if (A > 0) {
            const double a = p < 0.5 ? 0 : p < 0.75 ? 0.5 : p < 0.875 ? 0.75 : 0.875, b = p < 0.5 ? 0.5 : p < 0.75 ? 0.25 : 0.125, u = clamp((p - a) / b, 0, 1);
            P.y += V * 1.05 * b * b * 4 * 4 * u * (1 - u), P.ang = sd * V * 0.1 * sin(TAU * u / 2) * b * 2, P.air = 0.35 * V * sin(M_PI * u) * b * 2;
        }
        P.phi = -P.ang;
        break;
    case 4: {
        const double u = p * 2;
        P.y = 0.1;
        if (A > 0 && u < 1)
            P.y += V * 1.3 * 4 * u * (1 - u), P.ang = sd * V * 0.35 * sin(TAU * u), P.air = sin(M_PI * fmin(1, u * 1.02));
        else if (A > 0 && p < 0.625) {
            const double q = (p - 0.5) * 8;
            P.y += V * 0.22 * q * (1 - q);
        }
        P.phi = -P.ang * (1 - P.air);
        break;
    }
    case 5: P.y = 0.32, P.ang = sd * (w - 0.35 * sin(2 * w) * 0.5), P.phi = -P.ang; break;
    case 6:
        P.y = 0.2;
        if (T->hasbumps && A > 0) {
            double g[2] = { 0, 0 };
            int i, q;
            for (q = 0; q < 2; q++)
                for (i = 0; i < 16; i++) {
                    const double d = fabs(fmod(fmod(16 * p - 3.2 * q - i, 16) + 24, 16) - 8);
                    g[q] = fmax(g[q], (double)T->bumps[i] * fmax(0, 1 - d / 0.7));
                }
            P.y += V * 0.12 * (g[0] + g[1]), P.ang = -V * 0.2 * (g[0] - g[1]);
        }
        P.phi = -P.ang;
        break;
    case 7: P.z = T->mk ? 0.5 + 0.5 * cos(w) : 1, P.x = sd * 0.72 * sin(w), P.y = 0.12 + 0.42 * (1 - P.z), P.ang = sd * V * 0.22 * sin(w), P.phi = -0.4 * P.ang; break;
    case 8: P.y = 0.18, P.ang = 0.05 * V * sin(w); break;
    case 9: P.y = 0.12, P.x = V * 0.11 * sin(w * 4), P.ang = V * 0.09 * sin(w * 4 + 1), P.phi = -2 * P.ang; break;
    case 10: {                                          /* over on its side about the corner it stands on, and back */
        const form_t *f = form(T);
        const double W = f->asp * f->hs / 2, H = f->hs / 2,
                     a = p < 0.625 ? 0.8 * pow(p / 0.625, 1.6) : p < 0.75 ? 0.8 + (M_PI / 2 - 0.8) * sq((p - 0.625) * 8) : p < 0.875 ? M_PI / 2 - 0.12 * sin(M_PI * fmin(1, (p - 0.75) * 16)) : M_PI / 2 * (0.5 + 0.5 * cos(M_PI * (p - 0.875) * 8)), c = cos(a), s = sin(a);
        if (A > 0)
            P.ang = sd * a, P.x = sd * (W - W * c + H * s - 0.55 * fmin(1, a)), P.y = -H + W * s + H * c;
        P.phi = -P.ang;
        break;
    }
    case 11: {
        const double L = TAU * (T->mn + p);
        P.y = 0.25 + V * (0.3 + 0.14 * sin(L * 2)), P.x = V * 0.45 * sin(L), P.ang = V * 0.45 * sin(L * 0.5), P.air = clamp(A * 2.5, 0, 1), P.phi = -P.ang * 0.3;
        break;
    }
    }
    if (T->lift != 0)
        P.y += T->lift * 0.5;
    if (T->hasfrom && !bare) {
        const double e = exp(-(t - T->fromT) / (0.085 * sr));
        if (e > 0.004)
            P.ang += T->from.ang * e, P.x += T->from.x * e, P.y += T->from.y * e, P.z += T->from.z * e, P.air += T->from.air * e, P.phi += T->from.phi * e;
    }
    if (T->lean != 0)                                   /* TILT: leant by hand, under whatever motion it has */
        P.ang += T->lean, P.phi -= T->lean, P.y += fabs(sin(T->lean)) * 0.28;
    return P;
}
static void ease(brack_t *z, tank_t *T, pose_t was)
{
    const pose_t is = pose(T, z->now, 1, z->sr);
    pose_t *f = &T->from;
    f->ang = was.ang - is.ang, f->x = was.x - is.x, f->y = was.y - is.y, f->z = was.z - is.z, f->air = was.air - is.air, f->phi = was.phi - is.phi;
    f->ang -= TAU * rnd(f->ang / TAU), f->phi -= TAU * rnd(f->phi / TAU), T->hasfrom = 1, T->fromT = z->now;
}
static void rest(brack_t *z, tank_t *T)
{
    const pose_t was = pose(T, z->now, 0, z->sr);
    int i;
    T->mk = 0, T->ma = 0, ease(z, T, was);
    for (i = 0; i < NST; i++)
        T->st[i].next = -1;
}
static double span(const brack_t *z, const tank_t *T, int k)           /* how long one movement takes. LAUNCH: the harder the hit, the longer the flight */
{
    return fmax(TICK * 4, rnd(BK_BEATS[k] * BK_SPEEDK[(int)lroundf(T->V[BK_SPEED])] * (k == 4 ? T->mv >= 0.7 ? 1 : T->mv >= 0.4 ? 0.5 : 0.25 : 1) * 60 / z->bpm * z->sr));
}
typedef struct { ev_t *e; int n, many; double pair; } plan_t;
typedef struct { double x, y, a, l, h, t, s, th, w, b; int r, o; } hit_t;
static ev_t *put(plan_t *q, double p, int j)
{
    ev_t *e;
    if (q->n >= NEV)
        return 0;
    e = &q->e[q->n++], memset(e, 0, sizeof *e), e->p = p, e->j = (int8_t)j, e->nx = -1;
    return e;
}
static void add(plan_t *q, double p, int j, hit_t o)    /* MANY: fewer than three leave some out, more than three land in pairs */
{
    const int out = j >= q->many;
    ev_t *e;
    if (j >= 0 && out && !(o.s > 0 || o.th > 0 || o.w > 0 || o.b > 0))
        return;
    if ((e = put(q, p, j < 0 || out ? -1 : j)))
        e->x = (float)o.x, e->y = (float)o.y, e->r = (int8_t)o.r, e->o = (int8_t)o.o, e->a = j >= 0 && out ? 0 : o.a, e->l = (float)o.l, e->h = (float)o.h, e->t = (float)o.t, e->s = (float)o.s, e->th = o.th, e->w = (float)o.w, e->b = (float)o.b;
    if (j >= 0 && !out && o.a > 0 && j + 3 < q->many && (e = put(q, fmin(0.9998, p + q->pair), j + 3)))
        e->x = (float)clamp(o.x + (o.x > 0.5 ? -0.14 : 0.14), 0.04, 0.96), e->y = (float)o.y, e->r = (int8_t)(o.r + 2), e->o = (int8_t)o.o, e->a = o.a * 0.6, e->l = (float)o.l, e->h = (float)o.h, e->t = (float)o.t;
}
/* one movement's knocks, in the order they fall: how many. bumps: the road's, where it is a road (0: not wanted) */
static int events(const brack_t *z, const tank_t *T, int k, int n, double mp, ev_t *ev, float *bumps)
{
    const int seed = z->seed * 977 + T->i;
    plan_t q = { ev, 0, (int)lroundf(T->V[BK_MANY]), 60 / z->bpm * z->sr / 8 / mp };
    int R[9], nr, i, j;
#define H(x) bk_hash(seed, k, n, (x))
#define Z(x) bk_hash(seed, k, 0, (x) + 100)
#define ON(p, j, ...) add(&q, (p), (j), (hit_t){ __VA_ARGS__ })
    nr = rungs(z, T, R);
    switch (k) {
    case 1:
        ON(0.25, -1, .b = 0.8), ON(0.75, -1, .b = 0.8), ON(0.25, 0, .x = 0.96, .r = 2, .a = 0.07, .l = 1.3, .h = 0.1), ON(0.28, 1, .x = 0.9), ON(0.75, 0, .x = 0.04, .r = 1, .a = 0.07, .l = 1.3, .h = 0.1), ON(0.78, 1, .x = 0.1);
        break;
    case 2: {
        const int a = 2 + (int)floor(Z(1) * 3), b = (int)floor(Z(2) * 3), up = n % 4 == 3;
        ON(0.25, 0, .x = 0.97, .r = a + up, .a = 0.17, .l = 1, .h = 0.35, .w = 0.3), ON(0.3125, 1, .x = 0.88, .r = a + 2, .a = 0.1, .l = 0.8, .h = 0.35);
        ON(0.75, 0, .x = 0.03, .r = b + up, .a = 0.15, .l = 1, .h = 0.35, .w = 0.3), ON(0.8125, 1, .x = 0.12, .r = b + 2, .a = 0.09, .l = 0.8, .h = 0.35);
        break;
    }
    case 3: {
        static const double AT[4] = { 0.5, 0.75, 0.875, 0.9995 }, HOW[4] = { 1, 0.62, 0.4, 0.3 };
        static const int RU[4] = { 0, 2, 3, 4 };
        for (i = 0; i < 4; i++)
            ON(AT[i], i % 3, .x = 0.15 + 0.7 * H(i), .r = RU[i], .a = 0.15 * HOW[i], .l = 0.6, .h = 0.45, .s = 0.5 * HOW[i], .th = 0.2 * HOW[i], .w = 0.5 * HOW[i]);
        break;
    }
    case 4:
        for (i = 0; i < 3; i++)
            ON(0.125 + 0.0625 * i, i, .x = 0.2 + 0.3 * i, .y = 0.93, .r = 3 + i * 2, .a = 0.07, .l = 1.3, .h = 0.3);
        ON(0, -1, .w = 0.5), ON(0.5, -1, .s = 1, .th = 0.5, .w = 1);
        for (i = 0; i < 5; i++)
            ON(0.5 + 0.0625 * i, i % 3, .x = 0.1 + 0.8 * H(i), .r = 6 - i, .a = 0.2 * (1 - 0.14 * i), .l = 0.9, .h = 0.5);
        break;
    case 5:
        for (j = 0; j < 4; j++) {
            const int top = nr - 1 - (int)floor(H(j) * 3);
            const double side = j & 1 ? 0.04 : 0.96;
            for (i = 0; i < 3; i++)
                ON(fmin(0.9995, (j + 0.5 + i * 0.25) / 4), i, .x = fabs(side - i * 0.12), .r = top - i * 2, .a = 0.17 - 0.025 * i, .l = 0.75, .h = 0.5, .w = i ? 0 : 0.3);
        }
        break;
    case 6:
        for (i = 0; i < 16; i++) {
            const double b = i == 6 || i == 10 || i == 0 || Z(i) < 0.3 ? 0.35 + 0.65 * Z(i + 20) : 0;
            if (bumps)
                bumps[i] = (float)b;
            if (b > 0 && (i || n))
                ON(i / 16.0, i % 3, .x = 0.1 + 0.8 * Z(i + 40), .r = (int)floor(b * 6), .a = 0.17 * b, .l = 0.45, .h = 0.6, .s = 0.22 * b, .w = 0.3 * b, .t = 0.12);
        }
        break;
    case 7: {
        static const int RU[8] = { 0, 2, 3, 5, 7, 5, 3, 2 };
        for (i = n ? 0 : 1; i < 8; i++)
            ON(i / 8.0, i % 3, .x = 0.5 + 0.46 * sin(TAU * i / 8), .y = 0.05, .r = RU[i], .a = 0.13 + 0.05 * cos(TAU * i / 8), .l = 0.9, .h = 0.35);
        break;
    }
    case 8:
        for (i = 0; i < 4; i++) {
            const int turn = 2 * nr - 2 > 0 ? 2 * nr - 2 : 1, step = (n * 4 + i) % turn;
            ON(i / 4.0, i % 3, .x = 0.5 + 0.46 * sin(TAU * i / 4), .y = 0.1 + 0.4 * step / (2 * nr), .r = step < nr ? step : 2 * nr - 2 - step, .o = 12, .a = 0.1, .l = 0.3, .h = 0.3);
        }
        break;
    case 9: {
        static const double HOW[4] = { 1, 0.4, 0.7, 0.45 };
        for (i = 0; i < 4; i++)
            for (j = 0; j < 2; j++)
                if (!j || H(i) < 0.35)
                    ON((i + j * 0.5) / 4, (i + j) % 3, .x = (i + j) & 1 ? 0.05 : 0.95, .y = 0.2 * H(i + 8), .r = (int)floor(H(i * 2 + j + 16) * nr), .o = 12, .a = 0.11 * HOW[i] * (j ? 0.6 : 1), .l = 0.15, .h = 0.7, .t = 0.35, .w = 0.25 * HOW[i]);
        break;
    }
    case 10: {
        static const int UP[9] = { 4, 8, 12, 15, 18, 20, 21, 22, 23 };
        for (i = 0; i < 9; i++)
            ON(UP[i] / 32.0, i % 3, .x = 0.96 - 0.1 * (i % 3), .r = i, .a = 0.06 + 0.012 * i, .l = 0.6, .h = 0.3 + 0.03 * i);
        ON(0.75, -1, .s = 1, .th = 0.55, .w = 1);
        for (i = 0; i < 5; i++)
            ON((24 + i) / 32.0, i % 3, .x = 0.1 + 0.8 * H(i), .r = 7 - i * 2, .a = 0.2 * (1 - 0.13 * i), .l = 0.8, .h = 0.5);
        ON(0.9995, 0, .s = 0.25, .x = 0.3);
        break;
    }
    case 11:
        for (i = 0; i < 5; i++)
            ON((1 + 3 * i + floor(H(i) * 2)) / 16, i % 3, .x = H(i + 5) < 0.5 ? 0.05 : 0.95, .y = 0.2 + 0.6 * H(i + 10), .r = (int)floor(H(i + 15) * nr), .o = 12, .a = 0.075, .l = 1.8, .h = 0.12);
        break;
    }
#undef ON
#undef H
#undef Z
    for (i = 1; i < q.n; i++) {                         /* in time, those at one moment as they were put */
        const ev_t e = ev[i];
        for (j = i; j > 0 && ev[j - 1].p > e.p; j--)
            ev[j] = ev[j - 1];
        ev[j] = e;
    }
    return q.n;
}
static void plan(brack_t *z, tank_t *T)
{
    int i;
    T->nme = events(z, T, T->mk, T->mn, T->mp, T->me, T->bumps), T->hasbumps |= T->mk == 6, T->mi = 0;
    for (i = 0; i < NST; i++)
        T->st[i].p0 = 0, T->st[i].next = -1;
    for (i = T->nme - 1; i >= 0; i--)
        if (T->me[i].j >= 0)
            T->me[i].nx = T->st[T->me[i].j].next, T->st[T->me[i].j].next = (int8_t)i;
}
static void move(brack_t *z, tank_t *T, int hit)        /* a note, or another motion chosen: it begins */
{
    const int k = (int)lroundf(T->V[BK_MOTION]), on = k > 0 && (hit || T->held);
    const pose_t was = pose(T, z->now, 0, z->sr);
    T->mf = (double)T->V[BK_FORCE] * (0.45 + 0.55 * T->mv), T->mw = k;
    if (on && !TURNS[k] && T->mk == k && T->ma > 0.1)   /* pushed again, a swing keeps its time */
        return;
    T->mk = on && (double)T->V[BK_FORCE] > 0.01 ? k : 0, T->m0 = z->now, T->mn = 0, T->ma = k == 1 || k == 8 || k == 11 ? 0.05 : T->mf;
    if (T->mk)
        T->mp = span(z, T, k), plan(z, T);
    ease(z, T, was);
}
static void fire(brack_t *z, tank_t *T, int at, double off)
{
    const ev_t e = T->me[at];
    const float *V = T->V;
    const double A = 1.55 * pow(T->ma, 0.7), when = z->now + off;
    const int Q = VI(BK_STONES), note = key(T);
    int q, n;
    if (e.j >= 0) {
        stone_t *s = &T->st[e.j];
        s->x = e.x, s->y = e.y, s->p0 = e.p, s->next = e.nx;
        if (e.a > 0) {
            int R[9];
            s->flash = when, n = rungs(z, T, R);
            ping(z, T, R[within(e.r, n)] + (Q && STONE[Q].up > e.o ? STONE[Q].up : e.o), e.a * A * (Q ? 0.8 : 1), e.l, e.h, off, clamp(e.x + T->px, 0, 1), e.t > 0 ? e.t : 0.05, 0, Q);
        }
    }
    if (e.s > 0)
        strike(z, T, 0.3 * e.s * A * 0.7, VV(BK_HARD), e.s, 0.5), T->hit = when, T->dropE = fmax(T->dropE, e.s), T->v1 += T->side * e.s * 3, T->side = -T->side;
    if (e.th > 0)
        q = note - (e.th > 0.4 ? 24 : 12), ping(z, T, q < 28 ? 28 : q, e.th * A * 0.6, 0.7, 0.02, off, 0.5, 0.05, 1.4, 0);
    if (e.b > 0)
        swell(T, e.b * T->ma * 1.5);
    if (e.w > 0) {
        T->wet = fmax(T->wet, e.w * VV(BK_SPLASH) * fmin(1, A)), T->v2 += e.w * 3 * T->ma * (T->mn & 1 ? -1 : 1);
        if (e.w >= 0.3f)
            T->spl = when, T->spa = e.w * T->ma;
        n = e.w > 0.45f && VV(BK_HEAT) > 0.15 ? (int)rnd(VV(BK_SPLASH) * 6 * e.w * fmin(1, VV(BK_WATER) * 2.5)) : 0;
        for (q = 0; q < n; q++)
            bubble(z, T, 0.05 + 0.3 * bk_hash(z->seed, T->i, T->mn * 16 + q, 31), 0.2 * e.w, bk_hash(z->seed, T->i, T->mn * 16 + q, 32), 14);
    }
}

/* ------------------------------------------------------------------ what is played */
static void retune(brack_t *z, tank_t *T, int note)     /* a tank lent to another note: what it was ringing is let go softly, and what CRACK made of it, from where that is */
{
    const double mix = T->hascl ? fmin(1, 4 * T->ck) : 0;
    int j;
    T->note = note;
    for (j = 0; j < NR && T->haspg && mix < 1; j++)
        if (fabsf(T->re[j]) + fabsf(T->im[j]) > 0.00003f)
            fade(z, T->re[j], T->im[j], T->c[j], T->s[j], (1 - mix) * T->pg[RA[j] ? 2 : 0] * T->eg[RK[j]], (1 - mix) * T->pg[RA[j] ? 3 : 1] * T->eg[RK[j]], FADE);
    for (j = 0; j < 2 && T->haspg && mix > 0; j++)      /* (it goes on from its place at the speed it had, or the ear hears the corner: a wave of 0.31 a frame, about 2.2 kHz) */
        fade(z, (float)(T->cv[j] / 0.3050586), T->cl[j], 0.9523336f, 0.3050586f, mix * T->pg[2 * j], mix * T->pg[2 * j + 1], CFADE);
    memset(T->re, 0, sizeof T->re), memset(T->im, 0, sizeof T->im), memset(T->ex, 0, sizeof T->ex), memset(T->cl, 0, sizeof T->cl), memset(T->cv, 0, sizeof T->cv);
}
static tank_t *tank_for(brack_t *z, int note, int ghost)               /* the tank whose own note it is comes first */
{
    tank_t *best = 0, *T;
    int i;
    for (i = 0; i < NT && z->home[i] != note; i++)
        ;
    if (i < NT && (z->T[i].note == note ? !(ghost && z->T[i].held) : !z->T[i].held)) {
        if (z->T[i].note != note)
            retune(z, &z->T[i], note);
        return &z->T[i];
    }
    for (T = z->T; T < z->T + NT; T++)
        if (T->note == note && !(ghost && T->held))
            return T;
    for (T = z->T; T < z->T + NT; T++)
        if (!T->held && (!best || T->used < best->used))
            best = T;
    if (!best && ghost)                                 /* a ripple never takes a tank from a finger */
        return 0;
    for (T = z->T; !best && T < z->T + NT; T++) {
        tank_t *a = z->T, *b;
        for (b = z->T + 1; b < z->T + NT; b++)
            if (b->ghost > a->ghost || (b->ghost == a->ghost && b->used < a->used))
                a = b;
        best = a;
    }
    retune(z, best, note);
    return best;
}
static int source(brack_t *z, const tank_t *T)          /* whose sound a ripple has, kept while its notes wait: -1 the device's as it is; -2 no room */
{
    int i, j;
    if (!T->locked && !T->bid)
        return -1;
    for (i = 0; i < NSRC; i++) {                        /* (many ripples of one sound share a place) */
        const src_t *s = &z->src[i];
        for (j = 0; s->uses && j < BK_NP && (!(T->lockw[j >> 5] >> (j & 31) & 1) || s->lock[j] == T->lock[j]); j++)
            ;
        if (s->uses && j == BK_NP && s->bid == T->bid && s->lockw[0] == T->lockw[0] && s->lockw[1] == T->lockw[1] && (!s->bid || !memcmp(s->base, T->base, sizeof s->base)))
            return i;
    }
    for (i = 0; i < NSRC && z->src[i].uses; i++)
        ;
    if (i == NSRC)
        return -2;
    memcpy(z->src[i].base, T->base, sizeof T->base), memcpy(z->src[i].lock, T->lock, sizeof T->lock), z->src[i].lockw[0] = T->lockw[0], z->src[i].lockw[1] = T->lockw[1], z->src[i].bid = T->bid;
    return i;
}
static void tap(brack_t *z, tank_t *T, double vel, double x)
{
    const float *V = T->V;
    const double v = 0.3 + 0.7 * vel;
    int i, k, still = !z->playing, n;
    for (i = 0; i < NT; i++)
        still &= z->T[i].f < 0.02 && z->T[i].loud < 0.002;
    if (still)                                          /* stopped, the grid begins at the first touch */
        z->anchor = z->now;
    T->used = z->now, T->count++, T->vel = vel, T->dropE = vel, z->last = T->i;
    strike(z, T, 0.32 * v * (1 - 0.9 * VV(BK_RUB)), VV(BK_HARD), vel, x);
    T->v1 += T->side * (0.5 + vel) * 5.5, T->v2 += (0.4 + vel) * 3 * (bk_hash(z->seed, T->i, T->count, 5) - 0.3), T->side = -T->side;
    T->f = fmin(1, T->f * 0.4 + (0.25 + 0.75 * vel) * (0.15 + 0.85 * VV(BK_NERVES)) * (V[BK_NERVES] > 0 ? 1 : 0));
    T->wet = fmax(T->wet, vel * VV(BK_SPLASH)), T->hit = z->now, T->hitx = x, T->mv = vel, T->msd = x <= 0.5 ? 1 : -1, move(z, T, 1);
    n = (int)rnd(VV(BK_SPLASH) * (1 + 5 * vel) * fmin(1, VV(BK_WATER) * 2.5) * (VV(BK_HEAT) < 0.15 ? 0 : 1));       /* what the blow throws up falls back */
    for (k = 0; k < n; k++)
        bubble(z, T, 0.05 + 0.32 * bk_hash(z->seed, T->i, T->count * 16 + k, 6), 0.16 + 0.2 * vel, bk_hash(z->seed, T->i, T->count * 16 + k, 7), 14);
    for (k = 0, n = kinds(T); k < n; k++)
        where(z, &T->c0[k]), T->c0[k].f = T->f * (0.75 + 0.25 * bk_hash(z->seed, T->i, k, 8)), leg(z, T, &T->c0[k], k, 1);
    n = VI(BK_RIPPLE);
    if (n && !T->ghost) {
        const int up = n > 0 ? 1 : -1, src = source(z, T);
        const double dt = BK_RTIMEB[VI(BK_RTIME)] * 60 / z->bpm * z->sr;
        int p = T->note;
        T->rip = z->now;
        for (k = 1; k <= abs(n) && src > -2 && z->nlater < NLATER; k++) {
            p = walk(z, T, p, up);
            z->later[z->nlater++] = (later_t){ z->now + k * dt, vel * pow(0.84, k), (float)x, (int16_t)p, (int8_t)src };
            if (src >= 0)
                z->src[src].uses++;
        }
    }
}
static int note_on(brack_t *z, int note, double vel, const uint32_t *w, const float *lock, double x, int ghost, const float *base, uint32_t bid)       /* vel 0..1; x under 0: at 0.3 and 0.7 in turn, unless the pad said where */
{
    tank_t *T;
    if (x < 0)
        T = tank_for(z, note, ghost), x = T && T->count & 1 ? 0.7 : 0.3;
    if (!ghost)
        act(z, (int)lroundf(w && (w[1] & 1) ? lock[BK_ONHIT] : z->v[BK_ONHIT]));
    if (!(T = tank_for(z, note, ghost)))
        return -1;
    if (ghost)
        over(z, T, w, lock, base, bid);
    else
        over(z, T, w, lock, heard(z), heard_id(z));
    T->held = 1, T->ghost = ghost, T->ch = 0, tap(z, T, vel, x);
    return T->i;
}
static void shake(brack_t *z, tank_t *T, int down, double v)
{
    T->shake = down ? 0.35 + 0.65 * v : 0;
    if (down) {
        T->used = z->now;
        if (T->loud < 0.02)
            strike(z, T, 0.12 * v, T->V[BK_HARD], v, 0.5);
    }
}
static void feed(brack_t *z, tank_t *T, double v, double x)
{
    int k;
    T->fed = z->now + rnd((1 + 2 * v) * z->sr), T->fedx = x, T->used = z->now;
    for (k = 0; k < kinds(T); k++)
        where(z, &T->c0[k]), T->c0[k].f = fmax(T->c0[k].f, 0.45), leg(z, T, &T->c0[k], k, 0);
}
static void drop(brack_t *z, tank_t *T, int down)
{
    const int grid = (int)lroundf(T->V[BK_GRID]);
    const double g = (grid ? BK_GRIDB[grid] : z->playing ? 0.5 : 0) * 60 / z->bpm * z->sr, t = z->now + 0.12 * z->sr;
    if (down)
        T->up = 1, T->land = -1, T->used = z->now;
    else if (T->up)
        T->up = 0, T->fallT = z->now, T->land = rnd(g > 0 ? z->anchor + ceil((t - z->anchor) / g) * g : t);
}
static void calm(brack_t *z)                            /* everything let go: what swims in a tank no hand holds is calm, and a song still going fades in a second */
{
    int i, k, n = 0;
    for (i = 0; i < NT; i++)
        for (k = 0, z->T[i].f = z->T[i].held ? z->T[i].f : 0; k < MAXC && !z->T[i].held; k++)
            z->T[i].c0[k].f = z->T[i].c0[k].knock = 0;
    for (i = 0; i < z->nq; i++)
        if (z->T[z->q[i].T].held)
            z->q[n++] = z->q[i];
    z->nq = n;
    for (i = 0; i < NSONG; i++)
        if (z->songs[i].on && !z->T[z->songs[i].T].held)
            z->songs[i].end = 1;
}
static void hush(brack_t *z)                            /* STOP */
{
    int i;
    for (i = 0; i < NT; i++) {
        z->T[i].held = z->T[i].up = 0, z->T[i].shake = 0;
        if (z->T[i].mk)                                 /* (its motion ends too, or it would stir what swims there to go on) */
            rest(z, &z->T[i]);
    }
    for (i = 0; i < NSRC; i++)
        z->src[i].uses = 0;
    z->nlater = z->noff = 0, calm(z), own(z, 0);
}
static void step_lock(brack_t *z, const uint32_t *w, const float *lock)                /* a step with locks and no note: what is held takes them, and what it threw */
{
    const int k = w[1] & 1 ? (int)lroundf(lock[BK_ONHIT]) : 0;
    int i, j;
    act(z, k);
    for (i = 0; i < NT; i++) {
        tank_t *T = &z->T[i];
        uint32_t m[2] = { w[0], w[1] & 1 };
        float lv[BK_NP];
        if (!T->held)
            continue;
        memcpy(lv, T->lock, sizeof lv);
        for (j = 0; j < BK_NP; j++)
            if (w[j >> 5] >> (j & 31) & 1)
                lv[j] = lock[j];
        if (T->locked)
            m[0] |= T->lockw[0], m[1] |= T->lockw[1];
        over(z, T, m, lv, k ? heard(z) : T->base, k ? heard_id(z) : T->bid);
    }
}

/* ------------------------------------------------------------------ a tick: 64 frames */
static void clock_tick(brack_t *z)                      /* a ripple's notes, and their ends */
{
    const double end = z->now + TICK;
    int i, n = 0, m = z->nlater;
    for (i = 0; i < z->noff; i++) {
        if (z->offs[i].t >= end)
            z->offs[n++] = z->offs[i];
        else if (z->T[z->offs[i].i].count == z->offs[i].n)
            z->T[z->offs[i].i].held = 0;
    }
    z->noff = n;
    for (i = n = 0; i < m; i++) {
        const later_t q = z->later[i];
        src_t *s = q.src >= 0 ? &z->src[q.src] : 0;
        int k;
        if (q.t >= end) {
            z->later[n++] = q;
            continue;
        }
        k = note_on(z, q.note, q.vel, s ? s->lockw : 0, s ? s->lock : 0, q.x, 1, s ? s->base : z->v, s ? s->bid : 0);
        if (s)
            s->uses--;
        if (k >= 0 && z->noff < NLATER)
            z->offs[z->noff].t = z->now + 15 / z->bpm * z->sr * 1.5, z->offs[z->noff].i = k, z->offs[z->noff++].n = z->T[k].count;
    }
    z->nlater = n;
}
static inline void arc(double a, double *c, double *s)  /* the cosine and the sine of an angle from 0 to a quarter turn (its halves' series, put together) */
{
    const double h = a * 0.5, q = h * h, sn = h * (1 - q * (1.0 / 6 - q * (1.0 / 120 - q * (1.0 / 5040 - q * (1.0 / 362880 - q * (1.0 / 39916800)))))), cs = 1 - q * (1.0 / 2 - q * (1.0 / 24 - q * (1.0 / 720 - q * (1.0 / 40320 - q * (1.0 / 3628800)))));
    *s = 2 * sn * cs, *c = 1 - 2 * sn * sn;
}
static void rings(tank_t *T, float *S, const float *cs, const float *sn, const float *de)      /* the body: its twelve rings, turned on by 64. S: its two sides in turn */
{
    v4 re[3], im[3], c[3], s[3], x[3], e[3], d[3];
    int i, j;
    for (j = 0; j < 3; j++) {
        const float e4[4] = { T->eg[RK[4 * j]], T->eg[RK[4 * j + 1]], T->eg[RK[4 * j + 2]], T->eg[RK[4 * j + 3]] }, d4[4] = { de[RK[4 * j]], de[RK[4 * j + 1]], de[RK[4 * j + 2]], de[RK[4 * j + 3]] };
        re[j] = vat(T->re + 4 * j), im[j] = vat(T->im + 4 * j), c[j] = vat(cs + 4 * j), s[j] = vat(sn + 4 * j), x[j] = vat(T->ex + 4 * j), e[j] = vat(e4), d[j] = vat(d4);
    }
#define TURN(j) (a = vsub(vmul(re[j], c[j]), vmul(im[j], s[j])), im[j] = vadd(vmul(re[j], s[j]), vmul(im[j], c[j])), re[j] = a, o = vmul(im[j], e[j]), e[j] = vadd(e[j], d[j]), o)
    for (i = 0; i < TICK; i++) {
        v4 a, o, sum;
        if (i < SOFT) {
            const v4 w = V4(g_winf[i]);
            re[0] = vadd(re[0], vmul(x[0], w)), re[1] = vadd(re[1], vmul(x[1], w)), re[2] = vadd(re[2], vmul(x[2], w));
        }
        sum = TURN(0), sum = vadd(sum, TURN(1)), sum = vadd(sum, TURN(2)), vfold(S + 2 * i, sum);
    }
#undef TURN
    for (j = 0; j < 3; j++)
        vto(T->re + 4 * j, re[j]), vto(T->im + 4 * j, im[j]);
    memcpy(T->c, cs, sizeof T->c), memcpy(T->s, sn, sizeof T->s), memset(T->ex, 0, sizeof T->ex);
}
static void crackle(const brack_t *z, tank_t *T, float *S, double ck0)  /* cracked: pressed flat, then folded over, and past a point it rattles */
{
    const uint32_t x = T->rng ? T->rng : (uint32_t)(12345 + T->i * 777 + z->seed);
    const double dc = (T->ck - ck0) / TICK, g0 = 0.22 / (1 + 0.9 * ck0), dg = (0.22 / (1 + 0.9 * T->ck) - g0) / TICK;
    pole_t p[2] = { pole(T->hascl ? T->cl[0] : 0, z->cf), pole(T->hascl ? T->cl[1] : 0, z->cf) };
    u4 n[2] = { dust4(x), dust4(DUST(x, TICK)) };
    v4 c = vline(ck0, dc), g = vline(g0, dg), last[2] = { V4(0), V4(0) };
    int i, k;
    for (i = 0; i < TICK; i += 4) {
        const v4 cc = vmul(c, c), push = vadd(V4(1), vmul(V4(70), cc)), folds = vadd(V4(0.5), vmul(V4(1.7), cc)), mix = vlow(V4(1), vmul(V4(4), c)), dry = vsub(V4(1), mix), rattle = vmul(V4(0.24), vtop(V4(0), vsub(c, V4(0.5))));
        v4 o[2];
        float t[2][4];
        vsides(S + 2 * i, &o[0], &o[1]);
        for (k = 0; k < 2; k++) {
            const v4 q = vmul(o[k], push), s = vdiv(q, vroot(vadd(V4(1), vmul(q, q)))), y = vsine(vmul(s, folds)), r = vmul(vmul(GRAINS(n[k]), rattle), vtop(V4(0), vsub(vsize(s), V4(0.5))));
            DUSTS(n[k]), last[k] = through(&p[k], vadd(vmul(y, g), r)), o[k] = vadd(vmul(o[k], dry), vmul(mix, last[k])), vto(t[k], o[k]);
        }
        for (k = 0; k < 4; k++)
            S[2 * (i + k)] = t[0][k], S[2 * (i + k) + 1] = t[1][k];
        c = vadd(c, V4(4 * dc)), g = vadd(g, V4(4 * dg));
    }
    for (k = 0; k < 2; k++) {
        float y[4];
        vto(y, last[k]), T->cl[k] = y[3], T->cv[k] = y[3] - y[2];
    }
    T->rng = DUST(x, 2 * TICK), T->hascl = 1;
}
static void tank_tick(brack_t *z, tank_t *T)
{
    const float *V = T->V;
    const int m = VI(BK_MATERIAL), lq = VI(BK_LIQUID), many = kinds(T), hasn = V[BK_NERVES] > 0;
    const form_t *sh = form(T);
    const double sr = z->sr, now = z->now, dt = TICK / sr, w = VV(BK_WATER), heat = VV(BK_HEAT), splash = VV(BK_SPLASH), nerves = VV(BK_NERVES), cold = fmax(0, 0.5 - heat) * 2, hot = fmax(0, heat - 0.5) * 2, ice = 1 - cold * cold;
    const double f0 = sh->f0;
    int i, j, k, n;
    T->slow = fmin(12, 1 / fmax(0.08, 1 - 0.95 * cold)), T->dropE *= fall(dt / 0.04);
    if (T->land >= 0 && T->land < now + TICK)           /* it was dropped, and is down */
        T->land = -1, tap(z, T, 1, 0.5), T->v1 *= 1.8, T->wet = fmax(T->wet, splash), T->f = hasn, ping(z, T, key(T) - 12, 0.22, 0.5, 0.05, 0, 0.5, 0.3, 0, 0), T->lift = 0;
    if (T->up)
        T->lift += (1 - T->lift) * dt * 5;
    else if (T->land >= 0)
        T->lift = fmax(0, 1 - sq((now - T->fallT) / fmax(1, T->land - T->fallT)));
    /* the water: two standing waves, let ring down */
    const double g = T->up || T->land >= 0 ? 0.6 : 9.81, w1 = g * sh->w1, w2 = g * sh->w2;
    /* the motion: its path, its knocks, and which way it throws the water */
    if (T->mw != VI(BK_MOTION))
        move(z, T, 0);
    if (T->mk) {
        if (T->held)
            T->mf = VV(BK_FORCE) * (0.45 + 0.55 * T->mv), T->ma += (T->mf - T->ma) * (1 - fall(dt / (T->mk == 1 || T->mk == 8 || T->mk == 11 ? 0.3 : 0.05)));
        else if (!TURNS[T->mk])
            T->ma *= fall(dt / clamp(0.7 * T->mp / sr, 0.45, 1.3));
        const double mp = span(z, T, T->mk);
        if (mp != T->mp)                                /* another speed: it goes on from where it is */
            T->m0 = now - (now - T->m0) / T->mp * mp, T->mp = mp;
        for (i = 0; T->mk && i < 4; i++) {
            while (T->mi < T->nme && T->m0 + T->me[T->mi].p * T->mp < now + TICK)
                k = T->mi++, fire(z, T, k, fmax(0, T->m0 + T->me[k].p * T->mp - now));
            if (T->m0 + T->mp >= now + TICK)
                break;
            if (T->held || !TURNS[T->mk])
                T->m0 += T->mp, T->mn++, plan(z, T);
            else
                rest(z, T);
        }
        if (T->mk && T->ma < 0.05 && !T->held)
            rest(z, T);
    }
    /* TILT: the hand's lean. Past a little of it the loose stones slide to the low side, each heard as it arrives */
    {
        const double to = (VV(BK_TILT) - 0.5) * 2, lean = fabs(to) < 0.02 ? 0 : to * 0.95;
        int side;
        T->lean += (lean - T->lean) * (1 - fall(dt / 0.05));
        if (fabs(T->lean) < 1e-4)
            T->lean = 0;
        side = T->lean > 0.1 ? 1 : T->lean < -0.1 ? -1 : 0;
        if (side && side != T->lside) {
            if (!T->mk && (T->held || T->loud > 0.0003)) {
                int R[9];
                const int nr = rungs(z, T, R), ns = VI(BK_MANY), gr = VI(BK_GRID);
                T->nslides = 0;
                for (j = 0; j < ns && j < NST; j++) {
                    stone_t *s = &T->st[j];
                    const double t = snap(z, T, now + (0.1 + 0.055 * j) / sqrt(fabs(T->lean)) * sr, 0.04 * sr) + (gr ? j * BK_GRIDB[gr] * 60 / z->bpm * sr : 0);
                    s->x0 = s->x, s->t0 = now, s->t1 = t, s->x1 = side > 0 ? 0.96 - 0.11 * j : 0.04 + 0.11 * j;
                    T->slides[T->nslides].t = t, T->slides[T->nslides].j = j, T->slides[T->nslides++].r = side > 0 ? j * 2 % nr : (nr - 1 - j * 2 + nr * 2) % nr;
                }
            }
            T->lside = side;
        }
        for (i = n = 0; i < T->nslides; i++) {
            const double t = T->slides[i].t;
            stone_t *s = &T->st[T->slides[i].j];
            int R[9], nr;
            if (t >= now + TICK) {
                T->slides[n++] = T->slides[i];
                continue;
            }
            nr = rungs(z, T, R), k = VI(BK_STONES);
            s->x = s->x1, s->y = 0, s->flash = t, s->t1 = 0;
            ping(z, T, R[within(T->slides[i].r, nr)] + STONE[k].up, 0.15 * (0.5 + 0.5 * fabs(T->lean)), 0.9, 0.4, fmax(0, t - now), s->x, 0.05, 0, k);
        }
        T->nslides = n;
    }
    const pose_t P = pose(T, now + TICK, 0, sr);
    const double mA = T->mk ? T->ma : 0;
    T->dr = 0.55 * sin(P.phi) * (1 - P.air), T->px = clamp(P.x * 0.35, -0.4, 0.4);
    if (T->shake > 0) {
        T->v1 += T->shake * 60 * dt * (T->v1 < 0 ? -1 : 1), T->f = fmax(T->f, T->shake * 0.8 * hasn);
        for (k = 0; k < many; k++)
            if (T->c0[k].f < T->f * 0.6)
                where(z, &T->c0[k]), T->c0[k].f = T->f, leg(z, T, &T->c0[k], k, 0);
        T->wet = fmax(T->wet, 0.6 * splash);
    }
    {
        const double dead = 60 * pow(cold, 4), damp = LIQS[lq].damp;
        T->v1 += (-w1 * (T->s1 - T->dr) - (damp + 2 * mA + dead) * T->v1) * dt, T->s1 += T->v1 * dt, T->v2 += (-w2 * T->s2 - (damp * 1.7 + dead) * T->v2) * dt, T->s2 += T->v2 * dt;
        T->s1 = clamp(T->s1, -1.2, 1.2), T->v1 = clamp(T->v1, -14, 14), T->s2 = clamp(T->s2, -1.5, 1.5);
    }
    const double b1 = T->s1 * (1 + 2 * mA), tm = now / sr,
                 glide = P.k == 4 && P.air > 0 && mA > 0 ? 0.022 * mA * (1 - 4 * P.p) : P.k == 7 && mA > 0 ? -0.006 * mA * sin(TAU * P.p) * T->msd : P.k == 11 ? 0.004 * mA * sin(TAU * P.p * 4) : 0,
                 shiver = hot * hot * (0.0045 * sin(TAU * 7.1 * tm + T->i * 2) + 0.0035 * sin(TAU * 11.3 * tm + T->i)),
                 bend = sq(VV(BK_SLOSH)) * 0.085 * LIQS[lq].bend * ice * clamp(0.12 + 2.4 * w * w * w / (1 + 2 * w * w * w * w), 0, 1);        /* water near the rim moves the note; a dry tank stands still */
    /* the ear: how deep it is under the surface as it leans and rolls, and so how much of the high sound is left */
    {
        const double ex = VV(BK_EARX), ey = VV(BK_EARY);
        T->phi = P.phi + clamp(T->s1 - T->dr, -1, 1) * (P.k == 8 ? 0.15 : 0.38) * ice;
        const double slope = tan(clamp(T->phi, -1.15, 1.15)), ball = sqrt(w / M_PI) - hypot(ex - 0.5, ey - 0.5),
                     deep = w < 0.02 ? -1 : lerp(w - slope * (ex - 0.5) * sh->asp + 0.07 * T->s2 * ice * cos(TAU * ex) * fmin(1, w * 3) - ey, ball, P.air);
        T->ed += (clamp(deep, -1, 1) - T->ed) * 0.35, T->wetEar = 0.5 + 0.5 * tanh((T->ed + 0.02) / 0.05);
        T->fc = 2700 * exp2(-(1.9 * tanh(T->ed / 0.07) + 2.4 * clamp(T->ed, 0, 1))) * sh->high;
    }
    /* the creatures */
    const double calmer = fall(dt / (0.7 + 1.8 * nerves));
    for (k = 0; k < many; k++) {
        cr_t *c = &T->c0[k];
        c->f = fmax(fmax(T->held ? nerves * (0.42 + 0.4 * hot) : 0, nerves * 0.45 * mA), c->f * calmer);
        if (c->kind != VI(BK_CREATURE)) {               /* another creature put in: it begins from where the last one was */
            where(z, c);
            if (VI(BK_CREATURE) == CRAB)
                c->y0 = 0.02;
            leg(z, T, c, k, 0);
        }
        if (c->t1 <= c->t0)
            leg(z, T, c, k, 0);
        for (i = 0; c->t1 < now + TICK && i < 4; i++)
            arrive(z, T, c, k);
    }
    T->f *= calmer;
    /* boiling: bubbles while the tank sounds, each let go so that it reaches the top on the grid. Freezing: now and then the ice cracks */
    if (hot > 0.03 && w > 0.03 && (T->held || T->loud > 0.004) && T->bubT <= now) {
        const double t = snap(z, T, now + (0.5 + bk_hash(z->seed, T->i, n = T->bubN++, 9)) / (0.6 + 15 * hot * hot) * sr, 0.03 * sr);
        bubble(z, T, (t - now) / sr, 0.2 + 0.2 * bk_hash(z->seed, T->i, n, 10), bk_hash(z->seed, T->i, n, 11), 24), T->bubT = t;
    }
    if (cold > 0.5 && T->held && T->bubT <= now) {
        n = T->bubN++;
        if (n) {
            int R[9];
            rungs(z, T, R);
            ping(z, T, R[0] + 36 + (int)floor(bk_hash(z->seed, T->i, n, 9) * 12), 0.02 * cold, 0.2, 1, 0, bk_hash(z->seed, T->i, n, 10), 0.3, 0, 0);
        }
        T->bubT = now + (0.4 + 1.6 * bk_hash(z->seed, T->i, n, 11)) * sr;
    }
    /* rain: drops on the glass, each a small blow on two or three of its modes */
    if (VV(BK_RAIN) > 0.01 && (T->held || T->loud > 0.003)) {
        T->rainT = fmax(T->rainT, now);
        while (T->rainT < now + TICK) {
            double t = now - log(1 - 0.98 * bk_hash(z->seed, T->i, n = T->rainN++, 51)) / (1.5 * pow(2, VV(BK_RAIN) * 5.4)) * sr;
            if (VV(BK_RAIN) < 0.6)
                t = fmax(t, snap(z, T, t, 0.02 * sr));
            if (T->held && T->nrq < NRAIN)
                T->rq[T->nrq].t = t + 0.12 * sr, T->rq[T->nrq].x = (float)bk_hash(z->seed, T->i, n, 52), T->rq[T->nrq].n = n, T->rq[T->nrq++].hit = 0;
            T->rainT = fmax(now + 8, t);
            if (T->nrq > 24)
                break;
        }
    }
    for (i = n = 0; i < T->nrq; i++) {
        if (T->rq[i].t < now - 0.1 * sr)
            continue;
        if (!T->rq[i].hit && T->rq[i].t < now + TICK) {
            const int d = T->rq[i].n;
            const double a = (0.035 + 0.075 * bk_hash(z->seed, T->i, d, 53)) * (0.55 + 0.45 * T->vel) * (1.25 - 0.55 * VV(BK_RAIN)) * (1 - 0.3 * VV(BK_RUB));
            T->rq[i].hit = 1;
            for (k = 0; k < 3; k++) {
                j = (int)floor(bk_hash(z->seed, T->i, d, 54 + k) * NR);
                if (f0 * sh->r[RK[j]] < sr * 0.45)
                    T->ex[j] += (float)(a * sqrt((double)sh->g[RK[j]]) * (k ? 0.6 : 1));
            }
            if (w > 0.05 && ice > 0.3 && bk_hash(z->seed, T->i, d, 57) < 0.25 * splash)
                bubble(z, T, 0.02, 0.1, T->rq[i].x, 24);
        }
        T->rq[n++] = T->rq[i];
    }
    T->nrq = n;
    /* the body */
    const double rel = T->held ? 0 : 6.907755278982137 / (fmax(0.05, 6 * pow(1 - VV(BK_DAMP), 3)) * sr), rub = T->held ? fmin(1, VV(BK_RUB) + 0.6 * fmax(z->press, T->press)) : 0;
    double loud = 0, want = rub * 0.13 * (0.45 + 0.55 * T->vel), rise = 0.02 + 0.3 * sq(VV(BK_RUB));
    if (T->swell > 0) {
        T->swellT += dt;
        if (T->swellT > 0.55)
            T->swell = 0;
        else {
            const double e = sin(M_PI * clamp(T->swellT / 0.55, 0, 1));
            if (0.16 * T->swell * e > want)
                want = 0.16 * T->swell * e, rise = 0.06;
        }
    }
    for (j = 0; j < NR; j++)
        loud += fabsf(T->re[j]) + fabsf(T->im[j]);
    T->loud = loud;
    for (j = 0; j < NR; j++)
        loud += fabsf(T->ex[j]);
    const double up = lift(z, T), near = up * (P.k == 7 ? 0.5 + 0.5 * P.z : P.k == 8 ? 1 - 0.45 * mA * (0.5 - 0.5 * cos(TAU * P.p)) : 1), px = T->px + (VV(BK_EARX) - 0.5) * 0.24,
                 pa = clamp(0.5 + (0.32 + px) * VV(BK_SPREAD), 0, 1) * M_PI / 2, pb = clamp(0.5 + (px - 0.32) * VV(BK_SPREAD), 0, 1) * M_PI / 2, ck0 = T->ck, ck = T->ck + (fmax(VV(BK_CRACK), LIQS[lq].grit * w) - T->ck) * 0.3;
    const float pg[4] = { (float)(near * cos(pa)), (float)(near * sin(pa)), (float)(near * cos(pb)), (float)(near * sin(pb)) };
    float p0[4];
    memcpy(p0, T->haspg ? T->pg : pg, sizeof p0), T->ck = ck < 0.0005 ? 0 : ck;
    if (loud > 0.00002 || want > 0.0005) {
        float S[2 * TICK], eg[NM], de[NM], cs[NR], sn[NR];     /* (its two sides in turn) */
        const ear_t e = ear(T);
        const double air = 1 / ((1 + 0.8 * P.air) * sr) * sh->ring, soft = want > 0.0005 ? 0.0011 * exp(-2.8134107167600364 * VV(BK_HARD)) : 0, grow = 1 - exp(-dt / rise),
                     turnA = 1 + glide + shiver + MATS[m].drop * T->dropE * T->dropE, turnB = turnA - 2 * shiver, bendA = bend * (b1 + 0.2 * T->s2), bendB = bend * (0.75 * b1 - 0.5 * T->s2);
        picks(T, eg);
        for (k = 0; k < NM; k += 4) {
            const double fb = f0 * (1 + T->bent);
            const float hzs[4] = { (float)(fb * sh->r[k]), (float)(fb * sh->r[k + 1]), (float)(fb * sh->r[k + 2]), (float)(fb * sh->r[k + 3]) };
            vto(eg + k, vmul(vat(eg + k), hears(vlow(vat(hzs), V4(sr * 0.45)), V4(e.fc), V4(e.a), V4(e.b), V4(e.c))));
        }
        if (T->dry)                                     /* (from silence: heard at once from where the ear is) */
            memcpy(T->eg, eg, sizeof eg);
        T->dry = 0;
        for (k = 0; k < NM; k++)
            de[k] = (eg[k] - T->eg[k]) / TICK;
        for (j = 0; j < NR; j++) {
            const int ab = RA[j];
            k = RK[j];
            const double fr = f0 * sh->r[k] * ((ab ? turnB : turnA) + (ab ? -1 : 1) * MATS[m].split * (1 + 0.7 * k) + (ab ? bendB : bendA) * (k ? 0.6 : 1)) * (1 + T->bent);
            if (fr > sr * 0.45) {
                T->re[j] = T->im[j] = T->ex[j] = cs[j] = sn[j] = 0;
                continue;
            }
            double d = fall(sh->die[k] * air + rel);
            if (want > 0.0005) {                        /* rubbed: what the ring loses is given back, and a little more until it is as loud as the finger wants */
                const double x = fr * soft, have = sqrt((double)T->re[j] * T->re[j] + (double)T->im[j] * T->im[j]), need = want * sh->g[k] * (k ? 1 / (1 + x * sqrt(x)) : 1) * (ab ? 0.8 : 1);
                if (have < need * 0.03)
                    T->ex[j] += (float)(need * 0.03);
                else if (have < need) {                 /* (the 64th root of 1 + q) */
                    const double q = fmin(0.2, (need - have) / have * grow), v = q / (2 + q), v2 = v * v;
                    d *= fall(-(2.0 / TICK) * v * (1 + v2 * (1.0 / 3 + v2 * (1.0 / 5 + v2 * (1.0 / 7)))));
                }
            }
            {
                double c, q;
                arc(M_PI * fr / sr, &c, &q), cs[j] = (float)(d * (1 - 2 * q * q)), sn[j] = (float)(d * 2 * c * q);
            }
        }
        rings(T, S, cs, sn, de);
        memcpy(T->eg, eg, sizeof eg);
        if (ck0 > 0 || T->ck > 0)
            crackle(z, T, S, ck0);
        else
            T->hascl = 0;
        {
            v4 g0 = vline(p0[0] + (pg[0] - p0[0]) / TICK, (pg[0] - p0[0]) / TICK), g1 = vline(p0[1] + (pg[1] - p0[1]) / TICK, (pg[1] - p0[1]) / TICK), g2 = vline(p0[2] + (pg[2] - p0[2]) / TICK, (pg[2] - p0[2]) / TICK), g3 = vline(p0[3] + (pg[3] - p0[3]) / TICK, (pg[3] - p0[3]) / TICK);
            const v4 d0 = V4((pg[0] - p0[0]) / (TICK / 4)), d1 = V4((pg[1] - p0[1]) / (TICK / 4)), d2 = V4((pg[2] - p0[2]) / (TICK / 4)), d3 = V4((pg[3] - p0[3]) / (TICK / 4));
            for (i = 0; i < TICK; i += 4) {
                v4 a, b;
                vsides(S + 2 * i, &a, &b);
                vto(z->L + i, vadd(vat(z->L + i), vadd(vmul(a, g0), vmul(b, g2)))), vto(z->R + i, vadd(vat(z->R + i), vadd(vmul(a, g1), vmul(b, g3))));
                g0 = vadd(g0, d0), g1 = vadd(g1, d1), g2 = vadd(g2, d2), g3 = vadd(g3, d3);
            }
        }
    } else
        T->dry = 1, memset(T->re, 0, sizeof T->re), memset(T->im, 0, sizeof T->im), memset(T->ex, 0, sizeof T->ex);
    memcpy(T->pg, pg, sizeof pg), T->haspg = 1;
    /* the water heard: what washes against the glass, and steam */
    T->wet *= fall(dt / 0.16);
    const double wash = ((splash * splash * 0.02 * fmin(1.5, fabs(T->v1) * 0.16 + mA * 0.4) * (w > 0.05 ? 1 : 0) * ice + hot * hot * hot * 0.012 * splash) * clamp(T->loud * 30, 0, 1) + T->wet * 0.035 * ice) * up;
    if (wash > 0.00005 || T->wg > 0.00005) {
        const double dw = (wash - T->wg) / TICK;
        const uint32_t x = T->rng ? T->rng : (uint32_t)(12345 + T->i * 777 + z->seed);
        pole_t nz = pole((float)T->nz, 1 - exp(-TAU * fmin(T->fc, (700 + 900 * fabs(T->s1)) * (0.6 + 0.4 * LIQS[lq].run)) / sr)), nl = pole((float)T->nl, z->fl);
        v4 gw = vline(T->wg, dw);
        u4 n4 = dust4(x);
        for (i = 0; i < TICK; i += 4) {
            const v4 a = through(&nz, GRAINS(n4)), o = vmul(vsub(a, through(&nl, a)), gw);
            DUSTS(n4), gw = vadd(gw, V4(4 * dw));
            vto(z->L + i, vadd(vat(z->L + i), o)), vto(z->R + i, vadd(vat(z->R + i), o));
        }
        T->wg = wash, T->nz = vsum(nz.z) / 4, T->nl = vsum(nl.z) / 4, T->rng = DUST(x, TICK);
    }
    if (!T->held && T->loud < STILL && T->f < 0.02 && !T->mk) {
        T->note = z->home[T->i];                        /* a tank lent to another note goes home when it is still */
        if (T->locked || T->bid != heard_id(z))
            over(z, T, 0, 0, heard(z), heard_id(z));    /* still, it shows the sound the next note will have */
    }
}
static void pings(brack_t *z)                          /* the knocks that ring, four at a time */
{
    ear_t e[NT];
    v4 SL[TICK], SR[TICK];
    int on[NPING + 3], n = 0, i, k, q;
    for (i = 0; i < NPING; i++)
        if (z->pings[i].on)
            on[n++] = i;
    if (!n)
        return;
    for (i = 0; i < NT; i++)
        e[i] = ear(&z->T[i]);
    for (i = 0; i < TICK; i++)
        SL[i] = SR[i] = V4(0);
    for (q = 0; q < n; q += 4) {
        const int m = n - q < 4 ? n - q : 4;
        float W[TICK][4], G[22][4] = { { 0 } };
        uint32_t X[4] = { 0 };
        int first = TICK, last = 0;
        v4 r0, i0, r1, i1, c0, s0, c1, s1, h0, h1, tn, tl, td, tk, lp, a0, a1, d0, d1, gl, gr;
        u4 x;
        for (k = 0; k < 4; k++)                         /* (a place left over does nothing, and hears nothing out of the way) */
            G[18][k] = G[19][k] = 1, G[20][k] = 1;
        for (k = 0; k < m; k++) {
            ping_t *p = &z->pings[on[q + k]];
            if (p->fall != 0)
                turn(z, p), p->age += TICK / z->sr;
            else if (z->T[p->T].bent != 0 || z->T[p->T].bent0 != 0)
                turn(z, p);
            G[0][k] = p->re[0], G[1][k] = p->im[0], G[2][k] = p->re[1], G[3][k] = p->im[1], G[4][k] = p->c[0], G[5][k] = p->s[0], G[6][k] = p->c[1], G[7][k] = p->s[1], G[8][k] = (float)p->h0, G[9][k] = p->h1, G[10][k] = p->tn, G[11][k] = p->tl,
            G[12][k] = p->td, G[13][k] = p->tick, G[14][k] = p->lp, G[15][k] = p->g[0], G[16][k] = p->g[1], G[17][k] = p->gl, G[21][k] = p->gr, X[k] = p->rng;
            G[18][k] = (float)p->f, G[19][k] = (float)(p->f * p->r1), G[20][k] = e[p->T].fc;
            if (p->hi < SOFT) {                         /* its blow falls in these 64 */
                if (first == TICK)
                    memset(W, 0, sizeof W), first = TICK - 1;
                for (i = p->off; i < TICK && p->hi < SOFT; i++)
                    W[i][k] = g_winf[(int)p->hi++], last = i + 1 > last ? i + 1 : last;
                first = p->off < first ? p->off : first, p->off = 0;
            }
        }
        r0 = vat(G[0]), i0 = vat(G[1]), r1 = vat(G[2]), i1 = vat(G[3]), c0 = vat(G[4]), s0 = vat(G[5]), c1 = vat(G[6]), s1 = vat(G[7]), h0 = vat(G[8]), h1 = vat(G[9]), tn = vat(G[10]), tl = vat(G[11]), td = vat(G[12]), tk = vat(G[13]), lp = vat(G[14]), a0 = vat(G[15]), a1 = vat(G[16]), gl = vat(G[17]), gr = vat(G[21]);
        {
            float A[3][4] = { { 0 } };
            v4 n0, n1;
            for (k = 0; k < m; k++)
                A[0][k] = e[z->pings[on[q + k]].T].a, A[1][k] = e[z->pings[on[q + k]].T].b, A[2][k] = e[z->pings[on[q + k]].T].c;
            n0 = hears(vat(G[18]), vat(G[20]), vat(A[0]), vat(A[1]), vat(A[2])), n1 = hears(vat(G[19]), vat(G[20]), vat(A[0]), vat(A[1]), vat(A[2]));
            vto(G[15], n0), vto(G[16], n1);
            d0 = vmul(vsub(n0, a0), V4(1.0 / TICK)), d1 = vmul(vsub(n1, a1), V4(1.0 / TICK));
        }
        x = uat(X);
        for (i = 0; i < TICK; i++) {
            v4 a, o;
            if (i >= first && i < last) {
                const v4 w = vat(W[i]);
                r0 = vadd(r0, vmul(h0, w)), r1 = vadd(r1, vmul(h1, w)), tk = vadd(tk, vmul(tn, w));
            }
            a = vsub(vmul(r0, c0), vmul(i0, s0)), i0 = vadd(vmul(r0, s0), vmul(i0, c0)), r0 = a, a = vsub(vmul(r1, c1), vmul(i1, s1)), i1 = vadd(vmul(r1, s1), vmul(i1, c1)), r1 = a;
            x = uadd(umul(x, U4(1664525u)), U4(1013904223u)), tk = vmul(tk, td), lp = vadd(lp, vmul(vsub(vmul(GRAINS(x), tk), lp), tl)), a0 = vadd(a0, d0), a1 = vadd(a1, d1);
            o = vadd(vadd(vmul(i0, a0), vmul(i1, a1)), lp), SL[i] = vadd(SL[i], vmul(o, gl)), SR[i] = vadd(SR[i], vmul(o, gr));
        }
        vto(G[0], r0), vto(G[1], i0), vto(G[2], r1), vto(G[3], i1), vto(G[13], tk), vto(G[14], lp), uto(X, x);
        for (k = 0; k < m; k++) {
            ping_t *p = &z->pings[on[q + k]];
            const double a = fabsf(G[0][k]) + fabsf(G[1][k]) + fabsf(G[2][k]) + fabsf(G[3][k]);
            p->re[0] = G[0][k], p->im[0] = G[1][k], p->re[1] = G[2][k], p->im[1] = G[3][k], p->tick = G[13][k], p->lp = G[14][k], p->g[0] = G[15][k], p->g[1] = G[16][k], p->rng = X[k];
            p->a = p->hi < SOFT ? fmax(a, p->h0) : a;
            if (p->hi >= SOFT && a < 0.00004)
                p->on = 0;
        }
    }
    for (i = 0; i < TICK; i++)
        z->L[i] += vsum(SL[i]), z->R[i] += vsum(SR[i]);
}
static void fades(brack_t *z)                           /* what was let go of softly, four at a time */
{
    int i, k, q, n = 0;
    for (q = 0; q < z->nfade; q += 4) {
        const int m = z->nfade - q < 4 ? z->nfade - q : 4;
        float G[8][4] = { { 0 } };
        v4 re, im, c, s, gl, gr, g, d;
        for (k = 0; k < m; k++) {
            const fade_t *f = &z->fades[q + k];
            G[0][k] = f->re, G[1][k] = f->im, G[2][k] = f->c, G[3][k] = f->s, G[4][k] = f->gl, G[5][k] = f->gr, G[6][k] = (float)f->n / f->of, G[7][k] = 1.0f / (TICK * f->of);
        }
        re = vat(G[0]), im = vat(G[1]), c = vat(G[2]), s = vat(G[3]), gl = vat(G[4]), gr = vat(G[5]), g = vat(G[6]), d = vat(G[7]);
        for (i = 0; i < TICK; i++) {
            const v4 a = vsub(vmul(re, c), vmul(im, s)), o = vmul(im = vadd(vmul(re, s), vmul(im, c)), g);
            re = a, g = vsub(g, d), z->L[i] += vsum(vmul(o, gl)), z->R[i] += vsum(vmul(o, gr));
        }
        vto(G[0], re), vto(G[1], im);
        for (k = 0; k < m; k++)
            z->fades[q + k].re = G[0][k], z->fades[q + k].im = G[1][k];
    }
    for (i = 0; i < z->nfade; i++)
        if (--z->fades[i].n > 0)
            z->fades[n++] = z->fades[i];
    z->nfade = n;
}
static void song_tick(brack_t *z, song_t *p)
{
    const tank_t *T = &z->T[p->T];
    const double sr = z->sr;
    int i;
    if (p->end) {
        p->q *= fall(TICK / sr / 0.3);
        if (p->q < 0.001) {
            p->on = 0;
            return;
        }
    }
    const double g1 = p->q * hear(T, p->f1 * (p->kind ? 1 : 2)), u = (double)p->t / p->n, bent = 1 + sq((double)T->V[BK_SLOSH]) * 0.04 * T->s1;
    double e1, f;
    if (p->kind == 2) {
        const double v = fmin(1, u * 3.2);
        e1 = u < 1 ? pow(sin(M_PI * pow(u, 0.7)), 0.8) : 0, f = (v < 1 ? p->f0 * pow(p->f1 / p->f0, v * v * (3 - 2 * v)) : p->f1) * (1 - 0.03 * fmax(0, u - 0.7) / 0.3) * bent;
    } else if (p->kind) {
        const double v = fmin(1, u * 2.2);
        e1 = pow(fmax(0, sin(M_PI * fmin(1, u))), 1.4), f = (v < 1 ? p->f0 * pow(p->f1 / p->f0, v * v * (3 - 2 * v)) : p->f1) * (1 + 0.006 * sin(TAU * 5.2 * p->t / sr) * u) * bent;
    } else {
        const double v = fmod(fmin(1, u) * 4, 1);
        e1 = u < 1 ? (0.35 + 0.65 * sq(1 - v)) * (1 - 0.7 * u) : 0, f = p->f1 * bent;
    }
    {
        const double w = 2 * f * (1 + T->bent) / sr, de = (e1 - p->e) / TICK, dg = (g1 - p->g) / TICK;         /* (its place in its wave, ph, in half turns and kept under four: the eel hears half of it) */
        const v4 gl = V4(p->gl * p->amp), gr = V4(p->gr * p->amp);
        v4 h = vline(p->ph + w, w), e = vline(p->e + de, de), a = vline(p->g + dg, dg);
        for (i = 0; i < TICK; i += 4) {
            v4 o;
            if (p->kind == 2)
                o = vmul(V4(0.75), vadd(vadd(vsine(h), vmul(vadd(V4(0.2), vmul(V4(0.45), e)), vsine(vadd(h, h)))), vmul(vmul(V4(0.3), vmul(e, e)), vsine(vmul(h, V4(3))))));
            else if (p->kind)
                o = vmul(V4(0.8), vadd(vadd(vsine(h), vmul(V4(0.28), vsine(vadd(h, h)))), vmul(vmul(V4(0.12), e), vsine(vmul(h, V4(3))))));
            else
                o = vsine(vadd(h, vmul(e, vadd(vmul(V4(5.5 / M_PI), vsine(vmul(h, V4(0.5)))), vmul(V4(2.6 / M_PI), vsine(vmul(h, V4(3))))))));
            o = vmul(vmul(o, e), a), vto(z->L + i, vadd(vat(z->L + i), vmul(o, gl))), vto(z->R + i, vadd(vat(z->R + i), vmul(o, gr)));
            h = vadd(h, V4(4 * w)), e = vadd(e, V4(4 * de)), a = vadd(a, V4(4 * dg));
        }
        p->ph = fmod(p->ph + w * TICK, 4), p->e = e1, p->g = g1;
    }
    p->t += TICK;
    if (p->t > p->n + TICK * 2)
        p->on = 0;
}
static void bub_tick(brack_t *z, bub_t *p)              /* a sine that rises as it dies */
{
    const int from = p->off < TICK ? p->off : TICK, n = TICK - from;
    const float g1 = hear(&z->T[p->T], p->f);
    int i = from & ~3;
    if (n) {
        const double w = 2 * p->f * (1 + z->T[p->T].bent) / z->sr, k = i + 1 - from, dg = (g1 - p->g) / TICK;          /* k: how many it has sounded for at the first of the four, under 1 before it begins */
        const float a4[4] = { (float)(p->a * fall(p->die * k)), (float)(p->a * fall(p->die * (k + 1))), (float)(p->a * fall(p->die * (k + 2))), (float)(p->a * fall(p->die * (k + 3))) };
        const v4 d = V4(fall(4 * p->die)), up = V4(w * (p->up - p->rise / 2)), rise = V4(w * p->rise / 2), ph = V4(p->ph), age = V4(p->age), gl = V4(p->gl), gr = V4(p->gr), g0 = V4(p->g), dg4 = V4(dg);
        v4 m = vline(k, 1), a = vat(a4);
        for (; i < TICK; i += 4) {
            const v4 h = vadd(ph, vmul(m, vadd(up, vmul(rise, m)))), e = vlow(V4(1), vmul(vtop(V4(0), vadd(age, m)), V4(1.0 / 40))), o = vmul(vmul(vsine(h), a), vmul(e, vadd(g0, vmul(dg4, m))));
            vto(z->L + i, vadd(vat(z->L + i), vmul(o, gl))), vto(z->R + i, vadd(vat(z->R + i), vmul(o, gr)));
            m = vadd(m, V4(4)), a = vmul(a, d);
        }
        p->ph = fmod(p->ph + w * (p->up * n + p->rise * n * (n - 1) / 2), 2), p->up += p->rise * n, p->a *= fall(p->die * n), p->age += n;
    }
    p->off -= from, p->g = g1;
    if (p->a < 0.00003)
        p->on = 0, p->age = 0;
}
static void tick(brack_t *z)
{
    int i, n;
    clock_tick(z);
    memset(z->L, 0, sizeof z->L), memset(z->R, 0, sizeof z->R);
    for (i = 0; i < NT; i++)
        tank_tick(z, &z->T[i]);
    for (i = n = 0; i < z->nq; i++) {                   /* the knocks whose moment it is, in the order they came (a song or a knock puts no other in the queue) */
        const knock_t q = z->q[i];
        if (q.t < z->now + TICK)
            sound(z, &q, (int)fmax(0, q.t - z->now));
        else
            z->q[n++] = q;
    }
    z->nq = n;
    pings(z), fades(z);
    for (i = 0; i < NSONG; i++)
        if (z->songs[i].on)
            song_tick(z, &z->songs[i]);
    for (i = 0; i < NBUB; i++)
        if (z->bubs[i].on)
            bub_tick(z, &z->bubs[i]);
    {
        const double lvl = sq(z->v[BK_LEVEL]) * 1.7, l0 = z->lv < 0 ? lvl : z->lv, dl = (lvl - l0) * 0.12 / TICK;
        v4 lv = vline(l0, dl);
        for (i = 0; i < TICK; i += 4) {
            const v4 a = vmul(vat(z->L + i), lv), b = vmul(vat(z->R + i), lv);
            vto(z->L + i, vdiv(a, vroot(vadd(V4(1), vmul(vmul(a, a), V4(1.1)))))), vto(z->R + i, vdiv(b, vroot(vadd(V4(1), vmul(vmul(b, b), V4(1.1))))));
            lv = vadd(lv, V4(4 * dl));
        }
        z->lv = l0 + dl * TICK;
    }
    z->now += TICK;
}

/* ------------------------------------------------------------------ the class */
static void homes(brack_t *z)                           /* the tanks' own notes and the scale, read again when the track's change */
{
    const int t = z->track > 0 ? (z->track - 1) & (FD_NT - 1) : 0;
    const fd_track *k = &P.t[t];
    const int now = 1 + (k->oct + 8) + 32 * (m_t_scale(k) + 1) + 4096 * m_t_root(k);
    int i;
    if (z->hkey == now)
        return;
    z->hkey = now, z->scale = 0;
    for (i = 0; i < NT; i++)
        z->home[i] = home_of(t, i);
    for (i = 0; i < 12 && m_t_scale(k) >= 0; i++)
        z->scale |= m_t_in_scale(k, 60 + i) ? 1 << i : 0;
}
static void enter(brack_t *z, const fd_inctx *x)        /* every call that has the clock: where the song is, what was turned, a step's locks that waited */
{
    const int fresh_one = !z->ready;
    int i;
    float v[BK_NP];
    for (i = 0; i < BK_NP; i++)                         /* (whatever a file or a modulator puts there: within its limits, and a whole one whole) */
        v[i] = !(x->v[i] > BK_MIN[i]) ? BK_MIN[i] : x->v[i] > BK_MAX[i] ? BK_MAX[i] : BK_KIND[i] ? (float)lroundf(x->v[i]) : x->v[i];
    homes(z);
    if (fresh_one) {
        tables();
        z->ready = 1, z->sr = x->rate > 0 ? x->rate : FD_SR, z->seed = 7 + 101 * (z->track > 0 ? (z->track - 1) & 7 : 0), z->acted = -1e9, z->bpm = x->bpm > 1 ? x->bpm : 120;
        memcpy(z->v, v, sizeof v), z->cf = 1 - exp(-TAU * 5200 / z->sr), z->fl = 1 - exp(-TAU * 260 / z->sr), anew(z);
    }
    {                                                   /* the song's clock */
        const double bpm = x->bpm > 1 ? x->bpm : 120, spb = 60 / bpm * z->sr;
        if (x->playing && (!z->was || x->beats < z->beats))            /* Play, or Play from the top */
            begin(z);
        if (!x->playing && z->was)
            own(z, 0);
        if (x->playing) {                               /* the grid is the song's. (TICK - at: frames of the tick made last that are not given yet) */
            const double a = z->now - (TICK - z->at) - x->beats * spb;
            if (!z->was || fabs(a - z->anchor) > 0.01)
                z->anchor = a;
        }
        z->playing = z->was = x->playing != 0, z->beats = x->beats, z->bpm = bpm;
    }
    z->press = clamp(x->press, 0, 1);
    if (memcmp(z->v, v, sizeof v))
        hand(z, v);
    if (z->plockw[0] | z->plockw[1]) {
        const uint32_t w[2] = { z->plockw[0], z->plockw[1] };
        z->plockw[0] = z->plockw[1] = 0;
        step_lock(z, w, z->plock);
    }
}
static int locks_in(const uint32_t *w, const float *lv, uint32_t *m, float *out)       /* a step's locks, within their limits; 0: none */
{
    int i;
    m[0] = w[0], m[1] = w[1] & 1;
    for (i = 0; i < BK_NP; i++)
        if (m[i >> 5] >> (i & 31) & 1)
            out[i] = !(lv[i] > BK_MIN[i]) ? BK_MIN[i] : lv[i] > BK_MAX[i] ? BK_MAX[i] : BK_KIND[i] ? (float)lroundf(lv[i]) : lv[i];
    return (m[0] | m[1]) != 0;
}
static void bk_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    brack_t *z = state;
    const uint32_t one[2] = { n->lockmask, 0 };
    const double v = (n->vel < 1 ? 1 : n->vel > 127 ? 127 : n->vel) / 127.0;
    uint32_t w[2];
    float lv[BK_NP] = { 0 };
    int at, has;
    enter(z, x);
    has = locks_in(n->lockw ? n->lockw : one, n->lockv, w, lv), at = z->place, z->place = 0;
    if (n->pitch >= BK_NOTE_TOP) {
        const int k = note_on(z, n->pitch, v, has ? w : 0, lv, at ? at / 100.0 : -1, 0, 0, 0);
        if (k >= 0)
            z->T[k].ch = n->chan;
        return;
    }
    if (has && (w[1] & 1))                              /* the three rows act only by their own step */
        act(z, (int)lroundf(lv[BK_ONHIT]));
    if (n->pitch >= BKN_DROP)
        drop(z, &z->T[n->pitch & 7], 1);
    else if (n->pitch >= BKN_FEED)
        feed(z, &z->T[n->pitch & 7], v, at ? at / 100.0 : 0.3 + 0.4 * bk_hash(z->seed, n->pitch & 7, (int64_t)z->now >> 6, 61));
    else if (n->pitch >= 0)
        shake(z, &z->T[n->pitch & 7], 1, v);
}
static void bk_off(void *state, const fd_inctx *x, int pitch)
{
    brack_t *z = state;
    int i;
    enter(z, x);
    for (i = 0; i < NT && pitch >= BK_NOTE_TOP; i++)
        if (z->T[i].held && z->T[i].note == pitch)
            z->T[i].held = 0;
    if (pitch >= 0 && pitch < BKN_FEED)
        shake(z, &z->T[pitch], 0, 0);
    else if (pitch >= BKN_DROP && pitch < BK_NOTE_TOP)
        drop(z, &z->T[pitch & 7], 0);
}
static void bk_all_off(void *state)
{
    brack_t *z = state;
    if (z->ready)
        hush(z), z->plockw[0] = z->plockw[1] = 0;
}
static void bk_lockw(void *state, const uint32_t *bits, const float *lockv)            /* (it is not told the time here: they wait for the stretch they fall in) */
{
    brack_t *z = state;
    uint32_t w[2] = { bits[0], bits[1] };
    int i, k;
    for (i = 0; i < BK_NP; i++)                         /* (a lane that lets go: the tanks have the device's again) */
        if (w[i >> 5] >> (i & 31) & 1 && md_free(lockv[i])) {
            w[i >> 5] &= ~(1u << (i & 31)), z->plockw[i >> 5] &= ~(1u << (i & 31));
            for (k = 0; k < NT; k++)
                if (z->T[k].lockw[i >> 5] >> (i & 31) & 1)
                    z->T[k].lockw[i >> 5] &= ~(1u << (i & 31)), z->T[k].locked = (z->T[k].lockw[0] | z->T[k].lockw[1]) != 0, look(z, &z->T[k]);
        }
    bits = (uint32_t[2]){ w[0], w[1] };
    if (z->ready && locks_in(bits, lockv, w, z->plock))
        z->plockw[0] |= w[0], z->plockw[1] |= w[1];
}
static void show(brack_t *z)                            /* the dice thrown by hand, nothing playing and no tank held: the tank struck last is struck once, and let go after 260 ms. No note: nothing records it, no ON HIT */
{
    tank_t *T = &z->T[z->last];
    z->dared = 0;
    if (z->playing || in_hand(z) || z->noff >= NLATER)
        return;
    over(z, T, 0, T->lock, heard(z), heard_id(z));
    T->held = 1, T->ghost = 0, T->ch = 0, tap(z, T, 100 / 127.0, 0.5);
    z->offs[z->noff].t = z->now + 0.26 * z->sr, z->offs[z->noff].i = z->last, z->offs[z->noff++].n = T->count;
}
static void bends(brack_t *z)                           /* where every tank's bend is at the tick that comes (794): the track's, and its note's own (807) */
{
    const double all = md_st[1] != 0 ? exp2(md_st[1] / 12) - 1 : 0;
    int i;
    for (i = 0; i < NT; i++) {
        tank_t *T = &z->T[i];
        const float b = md_b1(T->ch);
        T->bent0 = T->bent, T->bent = !T->ch ? all : b != 0 ? exp2(b / 12) - 1 : 0, T->press = md_ch[T->ch].press;
    }
}
static int bk_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    brack_t *z = state;
    int i, live = 0;
    enter(z, x);
    if (z->dared)
        show(z);
    for (i = 0; i < n; i++) {
        if (z->at >= TICK)
            bends(z), tick(z), z->at = 0;
        l[i] += z->L[z->at], r[i] += z->R[z->at++];
    }
    for (i = 0; i < NT; i++)
        live += z->T[i].held || z->T[i].loud > 0.0005;
    return live;
}
static int bk_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const brack_t *z = state;
    const tank_t *T = z->ready && (z->T[z->last].held || z->T[z->last].loud > 0.0005) ? &z->T[z->last] : 0;       /* the tank struck last, while it sounds */
    const int id = (int)*out;
    if (!what) {
        if (id < 0 || id >= BK_NP)
            return 0;
        *out = T ? T->V[id] : x->v[id];
        return 1;
    }
    if (!T || what != 2)
        return -1;
    *out = (float)fmin(1, T->loud);
    return 1;
}
const fd_inclass E_BRACKISH = { DT_BRACKISH, sizeof(brack_t), bk_on, bk_off, bk_all_off, bk_run, 0, bk_peek, bk_lockw };

/* ------------------------------------------------------------------ presets and its name */
int bk_preset_n(void) { return BK_NPRE; }
const char *bk_preset_name(int i) { return BK_PRE[(i % BK_NPRE + BK_NPRE) % BK_NPRE].name; }
void bk_preset(int i, float *v) { memcpy(v, BK_PRE[(i % BK_NPRE + BK_NPRE) % BK_NPRE].v, sizeof BK_PRE[0].v); }
void bk_title(int t, int heard, char *out, int cap)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const brack_t *z = BST[t & (FD_NT - 1)];
    const thrown_t *q = heard && z && z->ready && z->nthrown ? &z->thrown[z->nthrown - 1] : 0;
    const int thrown = q && q->side, side = thrown ? q->side : k->sblob[BKB_SIDE], more = thrown ? q->nudges : k->sblob[BKB_NUDGES] + (q ? q->nudges : 0);
    int n;
    if (k->dname[0] && !thrown) n = snprintf(out, (size_t)cap, "%s", k->dname);
    else if (side > 0 && side <= BK_SIDES) n = snprintf(out, (size_t)cap, "DICE %d", side - 1);
    else n = snprintf(out, (size_t)cap, "%s", bk_preset_name(k->preset));
    if (more > 0 && n >= 0 && n < cap)
        snprintf(out + n, (size_t)(cap - n), " +%d", more);
}

/* ------------------------------------------------------------------ the hand's: NUDGE, DICE, UNDO, KEEP and its own history (docs/M0-AUDIT.md 756)
 * The history is the project side's and only commands write it: by the instrument's id, so it goes where its track goes.
 * In memory alone: no project has it. Another instrument, another project: forgotten */
static void as_is(const fd_track *k, bk_sound *s)       /* what a track's is now */
{
    memset(s, 0, sizeof *s);
    memcpy(s->v, k->synth, sizeof s->v), memcpy(s->blob, k->sblob, sizeof s->blob), s->preset = k->preset, memcpy(s->name, k->dname, sizeof s->name);
}
static int alike(const bk_sound *a, const bk_sound *b)  /* the same sound, whatever it is called. (ON HIT is the player's setting, and no part of it) */
{
    int i;
    for (i = 0; i < BK_NP && (i == BK_ONHIT || a->v[i] == b->v[i]); i++)
        ;
    return i == BK_NP;
}
static void past_sweep(void)                            /* what is no track's any more is forgotten */
{
    int i, t;
    for (i = 0; i < FD_NT; i++) {
        for (t = 0; t < FD_NT && !(PAST[i].id && is_brackish(t) && P.t[t].id_src == PAST[i].id); t++)
            ;
        if (t == FD_NT)
            PAST[i].id = 0, PAST[i].n = 0;
    }
}
static int past_of(int t)                               /* the history of track t's, -1: it has none yet */
{
    int i;
    for (i = 0; i < FD_NT && !(P.t[t].id_src && PAST[i].id == P.t[t].id_src); i++)
        ;
    return i < FD_NT ? i : -1;
}
static void past_add(int t)
{
    int h = past_of(t);
    bk_sound now;
    if (h < 0) {
        past_sweep();
        for (h = 0; h < FD_NT - 1 && PAST[h].id; h++)   /* (eight tracks, eight places, and this one has none: one is free) */
            ;
        memset(&PAST[h], 0, sizeof PAST[h]), PAST[h].id = P.t[t].id_src;
    }
    as_is(&P.t[t], &now);
    if (PAST[h].n && !memcmp(&PAST[h].s[PAST[h].n - 1], &now, sizeof now))
        return;
    if (PAST[h].n == BK_NPAST)
        memmove(PAST[h].s, PAST[h].s + 1, sizeof PAST[h].s[0] * (BK_NPAST - 1)), PAST[h].n--;
    PAST[h].s[PAST[h].n++] = now;
}
void bk_keep(int t)
{
    int h;
    if (!is_brackish(t))
        return;
    past_add(t), h = past_of(t);
    if (h >= 0)
        memset(PAST[h].at, 0, sizeof PAST[h].at);
}
void bk_turn(int t, int id, float v)
{
    const uint64_t now = d_clock() + 1;
    brack_t *z = BST[t & (FD_NT - 1)];
    int h, i;
    if (!is_brackish(t) || id < 0 || id >= BK_NP || id == BK_ONHIT)
        return;
    if (P.t[t].synth[id] == v) {                        /* turned to where the player had it already: no change in the project, but what was thrown over it gives way as to any other (760) */
        if (z && z->ready && z->nthrown)
            for (lay(z, id, v), i = 0; i < NT; i++)
                look(z, &z->T[i]);
        return;
    }
    h = past_of(t);
    if (h < 0 || !PAST[h].at[id] || now - PAST[h].at[id] >= (uint64_t)(0.6 * FD_SR))      /* (the same value again within 600 ms is the same turn) */
        past_add(t), h = past_of(t);
    if (h >= 0)
        PAST[h].at[id] = now;
}
static int past_back(int t, bk_sound *to)               /* how many steps back the last other sound is; 0 none */
{
    const int h = past_of(t);
    bk_sound now;
    int i;
    if (h < 0)
        return 0;
    as_is(&P.t[t], &now);
    for (i = PAST[h].n; i > 0 && alike(&PAST[h].s[i - 1], &now); i--)
        ;
    if (i > 0 && to)
        *to = PAST[h].s[i - 1], to->v[BK_ONHIT] = now.v[BK_ONHIT];
    return i > 0 ? PAST[h].n - i + 1 : 0;
}
static int past_steps(int t)                            /* how many UNDOs would do something */
{
    const int h = past_of(t);
    bk_sound now;
    int i, n = 0;
    if (h < 0)
        return 0;
    as_is(&P.t[t], &now);
    for (i = PAST[h].n - 1; i >= 0; i--)
        if (!alike(&PAST[h].s[i], &now))
            now = PAST[h].s[i], n++;
    return n;
}
int bk_change(int t, int act, int b, bk_sound *to)
{
    const brack_t *z = is_brackish(t) ? BST[t] : 0;
    const thrown_t *q = z && z->ready && z->nthrown ? &z->thrown[z->nthrown - 1] : 0;
    const float hit = P.t[t].synth[BK_ONHIT];
    int i, r = 1;
    if (!is_brackish(t))
        return -1;
    if (act == BKA_UNDO)
        return past_back(t, to) > 0;
    as_is(&P.t[t], to);
    if (act == BKA_KEEP && !q)
        return 0;
    if (q && act != BKA_DICE) {                         /* what is heard. (A value no step moved is the player's own to the bit, and not where a modulator has it now) */
        for (i = 0; i < BK_NP; i++)
            if (q->v[i] != z->v[i])
                to->v[i] = q->v[i];
        if (q->side)
            to->name[0] = 0, to->blob[BKB_SIDE] = (int16_t)q->side, to->blob[BKB_NUDGES] = 0;
        to->blob[BKB_NUDGES] = (int16_t)(to->blob[BKB_NUDGES] + q->nudges);
    }
    if (act == BKA_NUDGE)
        r = bk_nudge(to->v, b >= 0 ? b : (int)(bk_hash((int64_t)d_clock(), t, 73, 1) * BK_SEEDS)), to->blob[BKB_NUDGES]++;
    if (act == BKA_DICE) {
        r = b >= 0 ? b : (int)(bk_hash((int64_t)d_clock(), t, 73, 0) * BK_SIDES);
        bk_throw(r, to->v), memset(to->name, 0, sizeof to->name), to->blob[BKB_SIDE] = (int16_t)(r + 1), to->blob[BKB_NUDGES] = 0;
    }
    to->v[BK_ONHIT] = hit;
    return r;
}
void bk_change_to(int t, int act, const bk_sound *to)
{
    fd_track *k = &P.t[t];
    brack_t *z = BST[t];
    int h;
    if (act == BKA_UNDO) {
        if ((h = past_of(t)) >= 0)
            PAST[h].n -= past_back(t, 0), memset(PAST[h].at, 0, sizeof PAST[h].at);
    } else
        bk_keep(t);
    memcpy(k->synth, to->v, sizeof to->v), memcpy(k->sblob, to->blob, sizeof to->blob), k->preset = to->preset, memcpy(k->dname, to->name, sizeof to->name);
    if (z)
        own(z, 1), z->dared = act == BKA_DICE;
}

/* ------------------------------------------------------------------ the picture (brackish.h, BKV_* and BKT_*) */
static float ago(double t, double sr) { return (float)fmin(BK_NEVER, t / sr); }         /* seconds, not over 99. What is still to come is under 0 */
static const brack_t *seen(int t) { const brack_t *z = BST[t & (FD_NT - 1)]; return z && z->ready ? z : 0; }
/* a tank whole. T is a copy: to look is to change nothing. z 0: it has made no sound yet, and is as its values have it */
static void tank_view(const brack_t *z, int t, int i, tank_t *T, const float *v, float *o)
{
    int k;
    memset(o, 0, sizeof(float) * BK_VTANK);
    if (!z) {
        o[BKT_NOTE] = (float)home_of(t, i), o[BKT_Z] = 1, o[BKT_FC] = 9000;
        o[BKT_SPL] = o[BKT_RIP] = o[BKT_HIT] = BK_NEVER;
    } else {
        const double now = z->now, sr = z->sr, ice = 1 - sq(cold_of(T));
        const pose_t P = pose(T, now, 0, sr);
        const form_t *q = form(T);
        const int many = (int)clamp(T->V[BK_MANY], 0, NST), fish = kinds(T);
        o[BKT_NOTE] = (float)T->note, o[BKT_HELD] = T->held != 0, o[BKT_LOUD] = (float)T->loud, o[BKT_LOCKED] = T->locked && (T->held || T->loud > 0.001);
        o[BKT_ANG] = (float)P.ang, o[BKT_UP] = (float)P.phi, o[BKT_X] = (float)P.x, o[BKT_Y] = (float)P.y, o[BKT_Z] = (float)P.z, o[BKT_AIR] = (float)clamp(P.air, 0, 1);
        o[BKT_K] = (float)P.k, o[BKT_P] = (float)P.p, o[BKT_A] = T->mk ? (float)T->ma : 0, o[BKT_N] = (float)T->mn;
        o[BKT_PHI] = (float)(P.phi + clamp(T->s1 - T->dr, -1, 1) * (P.k == 8 ? 0.15 : 0.38) * ice), o[BKT_S2] = (float)(T->s2 * ice);
        o[BKT_SPL] = ago(now - T->spl, sr), o[BKT_SPA] = (float)T->spa, o[BKT_SPN] = (float)T->mn, o[BKT_RIP] = ago(now - T->rip, sr), o[BKT_HIT] = ago(now - T->hit, sr);
        o[BKT_ASP] = (float)q->asp, o[BKT_HS] = (float)q->hs, o[BKT_UNDER] = (float)T->wetEar, o[BKT_FC] = (float)T->fc;
        o[BKT_RUB] = T->held ? (float)fmin(1, (double)T->V[BK_RUB] + 0.6 * fmax(z->press, T->press)) : 0, o[BKT_NST] = (float)many, o[BKT_NFISH] = (float)fish;
        for (k = 0; k < many; k++) {
            const stone_t *c = &T->st[k];
            double x = c->x, y = c->y, up = 0;
            if (c->next >= 0 && T->mk) {                /* on its way to where it knocks next: it slides, or hops */
                const ev_t *e = &T->me[c->next];
                const double go = fmax(c->p0, e->p - 0.32 * sr / T->mp), u = clamp((P.p - go) / fmax(1e-6, e->p - go), 0, 1);
                x += ((double)e->x - x) * u, y += ((double)e->y - y) * u, up = 0.22 * 4 * u * (1 - u) * fmin(1, 0.4 + T->ma);
            } else if (c->t1 > now)
                x = (double)c->x0 + ((double)c->x1 - (double)c->x0) * sq(clamp((now - c->t0) / (c->t1 - c->t0), 0, 1));
            o[BKT_ST + 3 * k] = (float)x, o[BKT_ST + 3 * k + 1] = (float)clamp(y + up, 0, 1), o[BKT_ST + 3 * k + 2] = ago(now - c->flash, sr);
        }
        for (k = 0; k < fish; k++) {
            const cr_t *c = &T->c0[k];
            const double u = c->t1 > c->t0 ? clamp((now - c->t0) / (c->t1 - c->t0), 0, 1) : 1, e = (1 - exp(-2.2 * u)) / (1 - exp(-2.2));
            float *b = o + BKT_FISH + 13 * k;
            b[0] = (float)(c->x0 + (c->x1 - c->x0) * e), b[1] = (float)(c->y0 + (c->y1 - c->y0) * e), b[2] = (float)(c->kind == 8 ? c->dir : c->x1 >= c->x0 ? 1 : -1);
            b[3] = (float)c->f, b[4] = (float)u, b[5] = ago(now - c->flash, sr), b[6] = (float)c->atx, b[7] = (float)c->aty, b[8] = c->runs ? c->runs : 1, b[9] = c->rot;
            b[10] = c->kind == 8 ? (float)(c->n + (c->knock > 0 ? u : 0)) : 0;
            b[11] = c->lure == NEVER ? -1 : ago(now - c->lure, sr), b[12] = c->bite == NEVER ? -1 : ago(now - c->bite, sr);
        }
        v = T->V;
    }
    o[BKT_SHAPE] = v[BK_SHAPE], o[BKT_WATER] = v[BK_WATER], o[BKT_LIQUID] = v[BK_LIQUID], o[BKT_MATERIAL] = v[BK_MATERIAL], o[BKT_CREATURE] = v[BK_CREATURE];
    o[BKT_HEAT] = v[BK_HEAT], o[BKT_CRACK] = v[BK_CRACK], o[BKT_EARX] = v[BK_EARX], o[BKT_EARY] = v[BK_EARY], o[BKT_STONES] = v[BK_STONES];
}
/* what only the tank in front shows: the marks along its movement, the rain, the bubbles, the road's bumps */
static void tank_more(const brack_t *z, tank_t *T, float *o)
{
    const int k = T->mk ? T->mk : (int)lroundf(T->V[BK_MOTION]);
    static ev_t ev[NEV];
    float *b = o + 1;
    int i, n, m = 0;
    n = k ? events(z, T, k, T->mk ? T->mn : 0, span(z, T, k), ev, o + BK_VMORE - BK_VBUMPS) : 0;      /* (the road is there at rest too) */
    for (i = 0; i < n && m < BK_VMARKS; i++)
        if ((ev[i].j >= 0 && ev[i].a > 0) || ev[i].s > 0)
            b[2 * m] = (float)ev[i].p, b[2 * m++ + 1] = (float)clamp(fmax(ev[i].s, ev[i].a * 4.5), 0.15, 1);
    b[-1] = (float)m, b += 2 * BK_VMARKS + 1;
    for (m = i = 0; i < T->nrq && m < BK_VRAIN; i++, m++)
        b[3 * m] = T->rq[i].x, b[3 * m + 1] = ago(z->now - T->rq[i].t, z->sr), b[3 * m + 2] = (float)T->rq[i].n;
    b[-1] = (float)m, b += 3 * BK_VRAIN + 1;
    for (m = i = 0; i < NBUB && m < BK_VBUBS; i++)
        if (z->bubs[i].on && z->bubs[i].T == T->i)
            b[3 * m] = z->bubs[i].x, b[3 * m + 1] = z->bubs[i].off > 0 ? 1 - (float)z->bubs[i].off / (float)(z->bubs[i].life > 1 ? z->bubs[i].life : 1) : 1, b[3 * m++ + 2] = z->bubs[i].off <= 0;
    b[-1] = (float)m;
}
void bk_modes(float shape, float r[NM], float g[NM])
{
    const double p = clamp(shape, 0, 1) * 4;
    const int i = p >= 3 ? 3 : (int)p;
    int k;
    for (k = 0; k < NM; k++)
        r[k] = (float)exp(lerp(log(SHAPES[i].r[k]), log(SHAPES[i + 1].r[k]), p - i)), g[k] = (float)lerp(SHAPES[i].g[k], SHAPES[i + 1].g[k], p - i);
}
float bk_heard(int t, int id)                           /* a value as it is heard: what a step threw, else the player's own. The player's too where it was just turned, which is laid over what was thrown at the next block, or where a modulator moves it */
{
    const brack_t *z = seen(t);
    const float own = P.t[t].synth[id];
    return z && z->nthrown && id != BK_ONHIT && z->v[id] == own ? heard(z)[id] : own;
}
void bk_length(int motion, int speed, char *out, int cap)       /* how long one movement takes, as the mockup's long() writes it */
{
    const double b = BK_BEATS[motion < 0 ? 0 : motion > 11 ? 11 : motion] * BK_SPEEDK[speed < 0 ? 0 : speed > 4 ? 4 : speed];
    if (b >= 4) snprintf(out, (size_t)cap, b > 4 ? "%g BARS" : "%g BAR", b / 4);
    else if (b >= 1) snprintf(out, (size_t)cap, b > 1 ? "%g BEATS" : "%g BEAT", b);
    else snprintf(out, (size_t)cap, "1/%d", (int)lround(4 / b));
}
int bk_view(int t, int front, float *o)
{
    const brack_t *z;
    const float *v;
    int i, k;
    if (!is_brackish(t))
        return 0;
    z = seen(t), v = z ? heard(z) : P.t[t].synth;
    memset(o, 0, sizeof(float) * BK_VIEW);
    o[BKV_LAYOUT] = 1, o[BKV_FRONT] = (float)(front >= 1 && front <= BK_NT ? front - 1 : z ? z->last : 0);
    o[BKV_UNDO] = (float)past_steps(t);
    o[BKV_SIDE] = o[BKV_OWNSIDE] = P.t[t].sblob[BKB_SIDE], o[BKV_NUDGES] = o[BKV_OWNNUDGES] = P.t[t].sblob[BKB_NUDGES];
    if (z) {
        o[BKV_DID] = (float)z->did.n, o[BKV_WHAT] = (float)z->did.k, o[BKV_MOVED] = (float)z->did.moved;
        if (z->nthrown) {                               /* (nudged with no dice before: the player's own side, and its nudges with these added) */
            const thrown_t *q = &z->thrown[z->nthrown - 1];
            o[BKV_THROWN] = 1, o[BKV_SIDE] = q->side ? (float)q->side : o[BKV_OWNSIDE], o[BKV_NUDGES] = (float)q->nudges + (q->side ? 0 : o[BKV_OWNNUDGES]);
        }
    }
    memcpy(o + BKV_VAL, v, sizeof(float) * BK_NP);
    for (i = 0; i < BK_NT; i++) {
        float *b = o + BKV_TANKS + i * BK_VBRIEF;
        const tank_t *T = z ? &z->T[i] : 0;
        b[0] = (float)(T ? T->note : home_of(t, i)), b[4] = b[5] = b[6] = BK_NEVER;
        if (!T)
            continue;
        b[1] = T->held != 0, b[2] = (float)T->loud, b[3] = T->locked && (T->held || T->loud > 0.001), b[4] = ago(z->now - T->hit, z->sr);
        for (k = 0; k < kinds(T); k++)
            if (T->c0[k].flash <= z->now)
                b[5] = fminf(b[5], ago(z->now - T->c0[k].flash, z->sr));
        if (T->used >= 0)
            b[6] = ago(z->now - T->used, z->sr);
    }
    if (z)
        LOOK = z->T[(int)o[BKV_FRONT]];
    tank_view(z, t, (int)o[BKV_FRONT], &LOOK, P.t[t].synth, o + BKV_WHOLE);
    if (z)
        tank_more(z, &LOOK, o + BKV_WHOLE + BK_VTANK);
    return BK_VIEW;
}
int bk_view_all(int t, float *o)
{
    const brack_t *z;
    int i;
    if (!is_brackish(t))
        return 0;
    for (z = seen(t), i = 0; i < BK_NT; i++) {
        if (z)
            LOOK = z->T[i];
        tank_view(z, t, i, &LOOK, P.t[t].synth, o + i * BK_VTANK);
    }
    return BK_VIEW_ALL;
}
