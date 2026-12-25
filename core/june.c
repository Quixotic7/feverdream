/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* JUNE, the six-voice DCO synth (docs/DEVICES-PLAN.md 5.1). An instrument written to the device interface
 * (device.h): one block of state holding six voices, one LFO they share, the high-pass after them and the chorus.
 *
 * A voice: a saw and a pulse from one phase so they stay locked, a square an octave down flipped at each turn of
 * that phase, noise; a four-pole ladder (four one-poles with feedback around them, solved for the feedback each
 * frame, the drive before it bent so the filter sings without running away); one envelope for the filter and the
 * level, or a gate for the level. Each voice has a small difference of its own (its tuning, its cutoff, its
 * envelope's speed), as the instrument's do: it is what makes UNISON thick. JUNE reads the hand itself (md_expr):
 * the pitch wheel bends, the mod wheel or pressure brings the LFO onto the pitch.
 *
 * The voices' controls are worked out every SUBN frames; the envelope runs each frame, the oscillators and the filter
 * twice a frame, and the six are brought down to the rate together once (docs/DEVICES-PLAN.md 7.6 items 5 and 6).
 * Nothing here takes memory, and the work depends only on how many frames and voices there are. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "june.h"

#define NJV 6                   /* voices */
#define SUBN 16                 /* frames between the controls' updates */
#define CHN 1024                /* the chorus's line: 23 ms, more than it reaches back */
#define PI 3.14159265358979f
#define JU_OUT 0.44f            /* a note's level out: six at velocity 127 peak near -13 dB (7.6 item 9), and 6 dB more room than that, as the
                                 * machine's own output has: its resonant peak lifts a note with harmonics near the cutoff by up to
                                 * about 8 dB, and a chord of such notes reached the master's ceiling (the owner's "Juno Crackl") */
#define JU_RESIN 0.62f          /* how much of the input the resonance's amplifier takes in with what it feeds back (7.6 item 5) */
#define JU_HISS_ST 3.40e-4f     /* the chorus's steady hiss and its swish (per ms of the mode's depth), at HISS 20 % (7.6 item 8) */
#define JU_HISS_SW 1.502e-3f

typedef struct { float x, y; } ju_kept;                /* what a function was asked last, and what it said (KEPT, below) */
enum { K_PITCH, K_FREQ, K_OCT, K_TAN, K_A, K_D, K_R, K_N };

typedef struct {
    int on, gate, pitch, stage, used, slid;             /* stage: 0 attack, 1 decay and sustain, 2 release; slid: bending to a slide's key */
    uint32_t age, mask;
    uint32_t fol;                                       /* values given back: they go to the track's, and stay with it */
    float vel, lv[JU_NP], ls[JU_NP];                    /* a step's locks, and the same as the voice hears them: smoothed (9.11) */
    float ph, sub;                                      /* the phase, 0..1; the sub's sign, ±1 */
    float semi, target;                                 /* where its pitch is, and where it goes (as a key's number) */
    float env, gatev, kill;                             /* the envelope, the gate's own level; kill > 0: being cut short */
    float s[4];                                         /* the ladder's four */
    float hx[2], hy[2];                                 /* the two 1.6 Hz high-passes, before and after the filter: last in and out (7.6 item 2) */
    float gs, dts, pws, vca;                            /* the cutoff's coefficient, the pitch's step, the width, the gain: as they are now, smoothed (7.6 item 3) */
    float cutk;                                         /* the cutoff it plays now, in FREQ's measure (0..1), for the picture (docs/DEVICES-PLAN.md 9.5) */
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    uint32_t hid;                                       /* its note's number (core.h, md_nid); 0 once it has gone on to another key */
    uint32_t freed;                                     /* the frame its key was let go: the voice free longest takes a new note (7.6 item 4) */
    uint32_t rng;
    ju_kept k[K_N];
} ju_voice;

typedef struct { float b0, a1, a2, k, p; } ju_lpc;   /* the chorus's low-pass: a biquad (b0 · 1, 2, 1) and a one-pole */
typedef struct { float s1[2], s2[2], x1[2], y1[2]; } ju_lp;     /* (two of them side by side: a side each) */
typedef struct {                                        /* what depends on the rate alone, worked out when it changes (814): */
    float sr, sma, hpst, hp[3], mhc, hpc, gsc, vcc;     /* the control smoother; the HIGH PASS's; the voices' own (ju_rated) */
    float fst, cmid, k6, p6, chp, c4, turn[4], dep[4];  /* the chorus and its hiss; each mode's step a frame, and how far it goes in frames */
    ju_lpc lc;
} ju_rate;

typedef struct {
    ju_voice v[NJV];
    int track;                                          /* whose hand it reads, t + 1; 0: nobody's */
    uint32_t age, frames, idle;
    int held, stack[16], nstack, rr;                    /* keys held; the same in order, the last on top (UNISON's); (rr: no longer used) */
    float last;                                         /* the key struck last: POLY 2 slides from it */
    float lph, ldel, lin;                               /* the LFO's phase; how far through its DELAY; how much of it is let in */
    struct {                                            /* what falls away when nothing sounds (made nothing when tiny) */
        float ds[5][2];                                 /* down from the doubled rate, two paths side by side: each one's last in, then each allpass's last out */
        float hp, mx, my;                               /* the HPF; the 0.35 Hz high-pass on the six together: last in and out (7.6 item 2) */
        ju_lp pre, post, npre;                          /* the chorus's low-pass before the line (one side of it alone), after each side's read, and
                                                           each side's noise's own "before" */
        float hn[6][2];                                 /* each side's noise: under 20 kHz (in, out), the shelf, the swish (in, out, low-pass) */
    } q;
    float cph, cfade;                                   /* the chorus's LFO; how far in it is (0 the dry alone) */
    float sm[JU_NP];                                    /* the values as the voices hear them: a knob's, a macro's, a modulator's, through a 15 ms smoother (9.11) */
    int smset, hpm, hpold;                              /* sm begun; the HIGH PASS sounding now (and one: 0 none yet); the one fading out */
    float hpfade, hp2;                                  /* a HIGH PASS change: how much of the one before is still heard, and its own filter */
    int cmode;                                          /* the chorus as it sounds now (a change goes through the dry alone) */
    float line[CHN + 3];                                /* (its first three are there again after its end, so four in a row are read as they lie) */
    int wp;
    uint32_t rng, hrng[2];
    ju_rate k;
    ju_kept klfo, kporta, kgain;
} june_t;

/* each voice's own small differences: cents, octaves of cutoff, the envelope's speed */
static const float VDET[NJV] = { 0.0f, 2.3f, -1.9f, 3.4f, -2.8f, 1.2f };
static const float VCUT[NJV] = { 0.0f, 0.012f, -0.01f, 0.017f, -0.014f, 0.007f };
static const float VENV[NJV] = { 1.0f, 1.04f, 0.97f, 1.07f, 0.95f, 1.02f };
static const float VPH[NJV] = { 0.0f, 0.37f, 0.71f, 0.13f, 0.52f, 0.89f };

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, clamp01(v)); }
static float coef(float ms, float sr) { return 1.0f - expf(-3.0f / (ms * 0.001f * sr)); }       /* most of the way there in ms */
static float coef_n(float ms, float sr, float n) { return 1.0f - expf(-n / (ms * 0.001f * sr)); }    /* n time constants in ms */
/* The Move's compiler joins a product to the sum it goes into where it sees them together, rounding once for the two. A voice
 * worked out in another order would be joined in other places, and a pitch a hair beside what it was drifts from it for as
 * long as it sounds. So what the compiler kept apart in the voice as it was first written is kept apart by name, and what it
 * joined is written so that it does (814): the Move's own build gives the same bits as before too */
#if defined(__GNUC__) && !defined(__clang__) && defined(__aarch64__)
static inline float apart(float x) { __asm__("" : "+w"(x)); return x; }
#else
#define apart(x) (x)
#endif

/* ------------------------------------------------------------------ side by side: several voices in one go, and the chorus's two sides (814)
 * NEON where there is one; in the browser and with -DJU_PLAIN the same steps lane by lane, and the same bits. Every step
 * is the ordinary one of its lane: no estimates, nothing joined, so a voice sounds the same whichever lane it is in and
 * whoever is beside it. A vx is six lanes (a ux: whole numbers, or yes and no: all ones or none), and W says how many of them
 * count: 2, 4 or 6, and in the plain way 1 as well. W is a written number wherever it is asked, so the compiler leaves out
 * what does not count.
 *
 * In NEON the six are a four and a two: the Move's processor divides two in half the time of four, so two voices cost no more
 * than they must, and with W 2 the two are the first two. The plain way gains by lanes as well: the filter is mostly waiting for
 * its divisions, and a processor that looks ahead does the other voices' meanwhile */
#define ABREAST 6
#define EVERY static inline __attribute__((always_inline))
#if defined(__ARM_NEON) && defined(__aarch64__) && !defined(JU_PLAIN)
#include <arm_neon.h>
#define WIDE(n) ((n) <= 2 ? 2 : (n) <= 4 ? 4 : 6)       /* the W that n voices take */
#define WIDTHS(GO) GO(2) GO(4) GO(6)
typedef struct { float32x4_t a; float32x2_t b; } vx;
typedef struct { uint32x4_t a; uint32x2_t b; } ux;
#define TWO(name, T, R, qa, qb) EVERY R name(T x, T y) { R r; r.a = qa(x.a, y.a), r.b = qb(x.b, y.b); return r; }
EVERY vx VX(float x) { vx r; r.a = vdupq_n_f32(x), r.b = vget_low_f32(r.a); return r; }
EVERY vx vat(const float *p, int W) { vx r; r.a = W > 2 ? vld1q_f32(p) : vdupq_n_f32(0), r.b = W == 4 ? vdup_n_f32(0) : vld1_f32(W > 4 ? p + 4 : p); return r; }
EVERY ux uat(const uint32_t *p, int W) { ux r; r.a = W > 2 ? vld1q_u32(p) : vdupq_n_u32(0), r.b = W == 4 ? vdup_n_u32(0) : vld1_u32(W > 4 ? p + 4 : p); return r; }
EVERY void vto(float *p, vx x, int W) { if (W > 2) vst1q_f32(p, x.a); if (W != 4) vst1_f32(W > 4 ? p + 4 : p, x.b); }
EVERY void uto(uint32_t *p, ux x, int W) { if (W > 2) vst1q_u32(p, x.a); if (W != 4) vst1_u32(W > 4 ? p + 4 : p, x.b); }
TWO(vadd, vx, vx, vaddq_f32, vadd_f32)
TWO(vsub, vx, vx, vsubq_f32, vsub_f32)
TWO(vmul, vx, vx, vmulq_f32, vmul_f32)
TWO(vdiv, vx, vx, vdivq_f32, vdiv_f32)
TWO(vlow, vx, vx, vminq_f32, vmin_f32)
TWO(vtop, vx, vx, vmaxq_f32, vmax_f32)
TWO(vless, vx, ux, vcltq_f32, vclt_f32)                 /* all ones where x < y (over: x >= y), as C has it: a NAN never is */
TWO(vover, vx, ux, vcgeq_f32, vcge_f32)
TWO(uand, ux, ux, vandq_u32, vand_u32)
TWO(uor, ux, ux, vorrq_u32, vorr_u32)
TWO(uless, ux, ux, vbicq_u32, vbic_u32)                 /* x where y is not */
#define vbits_(x) vreinterpretq_u32_f32(x)
#define vbits2(x) vreinterpret_u32_f32(x)
#define vreal_(x) vreinterpretq_f32_u32(x)
#define vreal2(x) vreinterpret_f32_u32(x)
EVERY ux vother(vx x, vx y) { ux r; r.a = vmvnq_u32(vceqq_f32(x.a, y.a)), r.b = vmvn_u32(vceq_f32(x.b, y.b)); return r; }       /* x != y */
EVERY vx vkeep(ux m, vx x) { x.a = vreal_(vandq_u32(m.a, vbits_(x.a))), x.b = vreal2(vand_u32(m.b, vbits2(x.b))); return x; }   /* x where m, else 0 */
EVERY vx vflip(ux m, vx x)                              /* less x where m, else x */
{
    x.a = vreal_(veorq_u32(vbits_(x.a), vandq_u32(m.a, vdupq_n_u32(0x80000000u)))), x.b = vreal2(veor_u32(vbits2(x.b), vand_u32(m.b, vdup_n_u32(0x80000000u))));
    return x;
}
EVERY vx vpick(ux m, vx x, vx y) { x.a = vbslq_f32(m.a, x.a, y.a), x.b = vbsl_f32(m.b, x.b, y.b); return x; }       /* x where m, else y */
EVERY vx vsize(vx x) { x.a = vabsq_f32(x.a), x.b = vabs_f32(x.b); return x; }
#if defined(__GNUC__) && !defined(__clang__)
EVERY vx vapart(vx x) { __asm__("" : "+w"(x.a)); __asm__("" : "+w"(x.b)); return x; }
#else
#define vapart(x) (x)
#endif
EVERY int uany(ux m, int W)
{
    uint32x2_t r = W > 2 ? vorr_u32(vget_low_u32(m.a), vget_high_u32(m.a)) : m.b;
    if (W > 4)
        r = vorr_u32(r, m.b);
    return vget_lane_u64(vreinterpret_u64_u32(r), 0) != 0;
}
EVERY vx vheld(vx x, int W)                             /* to 3 either way */
{
    ux m;
    m.a = vcagtq_f32(x.a, vdupq_n_f32(3)), m.b = vcagt_f32(x.b, vdup_n_f32(3));
    if (__builtin_expect(uany(m, W), 0))
        x = vtop(vlow(x, VX(3)), VX(-3));
    return x;
}
EVERY vx vnoise(ux *r)                                  /* each lane's next number, -1..1 */
{
    vx y;
    r->a = vmlaq_u32(vdupq_n_u32(1013904223u), r->a, vdupq_n_u32(1664525u)), r->b = vmla_u32(vdup_n_u32(1013904223u), r->b, vdup_n_u32(1664525u));
    y.a = vcvtq_n_f32_s32(vreinterpretq_s32_u32(r->a), 31), y.b = vcvt_n_f32_s32(vreinterpret_s32_u32(r->b), 31);
    return y;
}
EVERY void vfour(const float *l, const int *i, vx *x)   /* four in a row of the chorus's line from each side's place: the first of each, the second .. */
{
    const float32x2_t p = vld1_f32(l + i[0]), q = vld1_f32(l + i[1]), t = vld1_f32(l + i[0] + 2), u = vld1_f32(l + i[1] + 2);
    x[0].a = x[1].a = x[2].a = x[3].a = vdupq_n_f32(0);
    x[0].b = vzip1_f32(p, q), x[1].b = vzip2_f32(p, q), x[2].b = vzip1_f32(t, u), x[3].b = vzip2_f32(t, u);
}
EVERY vx vplace(const float *d, int *n)                 /* two places: their whole part (n), and what is over */
{
    const float32x2_t x = vld1_f32(d);
    const int32x2_t w = vcvt_s32_f32(x);
    vx r;
    vst1_s32(n, w), r.a = vdupq_n_f32(0), r.b = vsub_f32(x, vcvt_f32_s32(w));
    return r;
}
#undef vbits_
#undef vbits2
#undef vreal_
#undef vreal2
#undef TWO
#else
#define WIDE(n) ((n) == 1 ? 1 : (n) <= 2 ? 2 : (n) <= 4 ? 4 : 6)
#define WIDTHS(GO) GO(1) GO(2) GO(4) GO(6)
typedef struct { float f[ABREAST]; } vx;
typedef struct { uint32_t u[ABREAST]; } ux;
/* what it is given, written out for each lane i. No loop: neither compiler keeps the lanes in registers then (gcc never does, and on a Mac a loop that fills is a call), and it
 * all costs from three to twenty times as much */
#define LANE(n, ...) { enum { i = n }; __VA_ARGS__; }
#define EACH(...) LANE(0, __VA_ARGS__) LANE(1, __VA_ARGS__) LANE(2, __VA_ARGS__) LANE(3, __VA_ARGS__) LANE(4, __VA_ARGS__) LANE(5, __VA_ARGS__)
EVERY vx VX(float x) { vx r; EACH(r.f[i] = x) return r; }
EVERY vx vat(const float *p, int W) { vx r; EACH(r.f[i] = i < W ? p[i] : 0) return r; }
EVERY ux uat(const uint32_t *p, int W) { ux r; EACH(r.u[i] = i < W ? p[i] : 0) return r; }
EVERY void vto(float *p, vx x, int W) { EACH(if (i < W) p[i] = x.f[i]) }
EVERY void uto(uint32_t *p, ux x, int W) { EACH(if (i < W) p[i] = x.u[i]) }
EVERY vx vadd(vx x, vx y) { EACH(x.f[i] += y.f[i]) return x; }
EVERY vx vsub(vx x, vx y) { EACH(x.f[i] -= y.f[i]) return x; }
EVERY vx vmul(vx x, vx y) { EACH(x.f[i] *= y.f[i]) return x; }
EVERY vx vdiv(vx x, vx y) { EACH(x.f[i] /= y.f[i]) return x; }
EVERY vx vlow(vx x, vx y) { EACH(x.f[i] = x.f[i] < y.f[i] ? x.f[i] : y.f[i]) return x; }
EVERY ux vless(vx x, vx y) { ux r; EACH(r.u[i] = x.f[i] < y.f[i] ? ~0u : 0) return r; }
EVERY ux vover(vx x, vx y) { ux r; EACH(r.u[i] = x.f[i] >= y.f[i] ? ~0u : 0) return r; }
EVERY ux vother(vx x, vx y) { ux r; EACH(r.u[i] = x.f[i] != y.f[i] ? ~0u : 0) return r; }
EVERY ux uand(ux x, ux y) { EACH(x.u[i] &= y.u[i]) return x; }
EVERY ux uor(ux x, ux y) { EACH(x.u[i] |= y.u[i]) return x; }
EVERY ux uless(ux x, ux y) { EACH(x.u[i] &= ~y.u[i]) return x; }
EVERY vx vkeep(ux m, vx x) { EACH(x.f[i] = m.u[i] ? x.f[i] : 0) return x; }
EVERY vx vflip(ux m, vx x) { EACH(x.f[i] = m.u[i] ? -x.f[i] : x.f[i]) return x; }
EVERY vx vpick(ux m, vx x, vx y) { EACH(x.f[i] = m.u[i] ? x.f[i] : y.f[i]) return x; }
EVERY vx vsize(vx x) { EACH(x.f[i] = fabsf(x.f[i])) return x; }
EVERY vx vheld(vx x, int W) { EACH(if (__builtin_expect(i < W && fabsf(x.f[i]) > 3, 0)) x.f[i] = x.f[i] < 0 ? -3 : 3) return x; }
EVERY vx vapart(vx x) { EACH(x.f[i] = apart(x.f[i])) return x; }
EVERY int uany(ux m, int W) { uint32_t r = 0; EACH(if (i < W) r |= m.u[i]) return r != 0; }
EVERY vx vnoise(ux *q) { vx r; EACH(q->u[i] = q->u[i] * 1664525u + 1013904223u; r.f[i] = (float)(int32_t)q->u[i] * (1 / 2147483648.0f)) return r; }
EVERY void vfour(const float *l, const int *at, vx *x) { int k; for (k = 0; k < 4; k++) x[k] = VX(0), x[k].f[0] = l[at[0] + k], x[k].f[1] = l[at[1] + k]; }
EVERY vx vplace(const float *d, int *n) { vx r = VX(0); n[0] = (int)d[0], n[1] = (int)d[1], r.f[0] = d[0] - (float)n[0], r.f[1] = d[1] - (float)n[1]; return r; }
#undef LANE
#undef EACH
#endif
/* tanh, near enough, and cheap. No preset comes near the 3 it is held to, so that is a question asked aside: the processor
 * guesses no and goes on, and the filter, which waits for every step before, does not wait for the answer. A NAN stays one */
EVERY vx vsat(vx x, int W)
{
    x = vheld(x, W);
    return vdiv(vmul(x, vadd(VX(27), vmul(x, x))), vadd(VX(27), vmul(vmul(VX(9), x), x)));
}
/* What a jump of one leaves near it, s steps away (0..2), on the side before it; on the side after it is less this
 * (7.6 item 6). Two steps either way: the jump made of the integral of a cubic B-spline, four steps wide, whose
 * spectrum falls away fast, so at the doubled rate almost nothing folds back under 20 kHz */
EVERY vx vbq(vx s)
{
    const vx t = vsub(VX(2), s), t2 = vmul(t, t);
    const vx near = vsub(VX(0.5f), vmul(vadd(vsub(vmul(VX(4), s), vapart(vmul(vmul(vmul(VX(2), s), s), s))), vmul(vmul(vmul(vmul(VX(0.75f), s), s), s), s)), VX(1 / 6.0f)));
    return vpick(vless(s, VX(1)), near, vmul(vmul(t2, t2), VX(1 / 24.0f)));
}
/* twice what the jumps at a turn's two ends leave at x (0..1 of a turn; the jump at 1 is the one just coming), 0 where neither is within `wide`, two steps. wide is under
 * half a turn (a step is 0.225 at the most), so only the nearer end can be: one place is worked out where there were two */
EVERY vx vends(vx x, vx wide, vx per, int W)
{
    const vx c = vsub(VX(1), x), t = vlow(x, c);
    const ux is = vless(t, wide);
    if (!uany(is, W))
        return VX(0);
    return vkeep(is, vflip(vless(x, c), vmul(VX(2), vbq(vmul(t, per)))));       /* a turn just gone: less it */
}

/* down from the doubled rate: a half-band of two paths of four first-order allpasses each (the elliptic kind), flat to
 * 21 kHz and 100 dB down from 24 kHz. The path of the first of each two frames, then the second's. st: the path's last input,
 * then each allpass's last output */
static const float DS[4][2] = { { 0.150505129f, 0.040633461f }, { 0.460774505f, 0.300757056f }, { 0.738503841f, 0.609524315f }, { 0.949742784f, 0.849223810f } };
static void halved(float st[5][2], const float *in, float *out, int m)
{
    float o[SUBN][2];
    int i;
    const vx c0 = vat(DS[0], 2), c1 = vat(DS[1], 2), c2 = vat(DS[2], 2), c3 = vat(DS[3], 2);
    vx t0 = vat(st[0], 2), t1 = vat(st[1], 2), t2 = vat(st[2], 2), t3 = vat(st[3], 2), t4 = vat(st[4], 2);
    for (i = 0; i < m; i++) {
        const vx x = vat(in + 2 * i, 2), y0 = vadd(vmul(c0, vsub(x, t1)), t0), y1 = vadd(vmul(c1, vsub(y0, t2)), t1),
                 y2 = vadd(vmul(c2, vsub(y1, t3)), t2), y3 = vadd(vmul(c3, vsub(y2, t4)), t3);
        t0 = x, t1 = y0, t2 = y1, t3 = y2, t4 = y3;
        vto(o[i], y3, 2);
    }
    vto(st[0], t0, 2), vto(st[1], t1, 2), vto(st[2], t2, 2), vto(st[3], t3, 2), vto(st[4], t4, 2);
    for (i = 0; i < m; i++)
        out[i] = 0.5f * (o[i][0] + o[i][1]);
}
/* the chorus (7.6 item 7): I and II triangles, I+II a sine, about 3.3 ms; their rates (Hz) and how far either way (ms). What it does to a side it does to
 * both at once */
static const float CRATE[4] = { 0, 0.514f, 0.842f, 7.85f }, CDEP[4] = { 0, 2.13f, 1.71f, 0.236f };
EVERY vx tap(const float *line, int wp, const float *d) /* d frames back in the line, read by a cubic through the four nearest */
{
    int n[2], i[2];
    vx x[4];
    const vx f = vplace(d, n), half = VX(0.5f);
    i[0] = (wp - n[0] - 2) & (CHN - 1), i[1] = (wp - n[1] - 2) & (CHN - 1);
    vfour(line, i, x);
    {
        const vx x0 = x[3], x1 = x[2], x2 = x[1], x3 = x[0];
        const vx c1 = vmul(half, vsub(x2, x0)), c2 = vsub(vadd(vsub(x0, vmul(VX(2.5f), x1)), vmul(VX(2), x2)), vmul(half, x3)), c3 = vadd(vmul(half, vsub(x3, x0)), vapart(vmul(VX(1.5f), vsub(x1, x2))));
        return vadd(vmul(vadd(vmul(vadd(vmul(c3, f), c2), f), c1), f), x1);
    }
}
typedef struct { vx s1, s2, x1, y1; } ju_lps;           /* the low-pass at hand, for the frames of a pass */
EVERY ju_lps lp_from(const ju_lp *f) { ju_lps r; r.s1 = vat(f->s1, 2), r.s2 = vat(f->s2, 2), r.x1 = vat(f->x1, 2), r.y1 = vat(f->y1, 2); return r; }
EVERY void lp_back(ju_lp *f, const ju_lps *r) { vto(f->s1, r->s1, 2), vto(f->s2, r->s2, 2), vto(f->x1, r->x1, 2), vto(f->y1, r->y1, 2); }
EVERY vx lp_run(ju_lps *f, const ju_lpc *c, vx x)
{
    const vx b0 = VX(c->b0), y = vadd(vmul(b0, x), f->s1), o = vadd(vmul(VX(c->k), vadd(y, f->x1)), vapart(vmul(VX(c->p), f->y1)));
    f->s1 = vadd(vsub(vmul(vmul(VX(2), b0), x), vapart(vmul(VX(c->a1), y))), f->s2);
    f->s2 = vsub(vmul(b0, x), vapart(vmul(VX(c->a2), y)));
    f->x1 = y, f->y1 = o;
    return o;
}
/* m frames through the chorus as it is in one mode: s the sound before it, at line place wp and on; fade how far in it is. Each side's own noise goes in where the line does, so
 * it has the line's low-pass on both sides of it */
static void chorused(june_t *z, const ju_rate *c, int mode, const float *s, const float *fade, int wp, float hiss, float *l, float *r, int m)
{
    const float dep = c->dep[mode], turn = c->turn[mode], sweep = JU_HISS_SW * CDEP[mode];
    float d[SUBN][2], pos[SUBN][2], w[SUBN][2];
    ju_lps post;
    int i;
    for (i = 0; i < m; i++) {                           /* two reads of the one line, moved opposite ways about 3.3 ms by one LFO: I and II triangles, I+II a sine */
        float lfo;
        z->cph += turn;
        z->cph -= z->cph >= 1 ? 1 : 0;
        lfo = mode == JU_CH_BOTH ? sinf(2 * PI * z->cph) : 4 * fabsf(z->cph - 0.5f) - 1;
        d[i][0] = c->cmid + dep * lfo, d[i][1] = c->cmid - dep * lfo;
        pos[i][0] = 0.5f + 0.5f * lfo, pos[i][1] = 0.5f - 0.5f * lfo;       /* how long each side's line is now, 0..1 */
    }
    post = lp_from(&z->q.post);
    for (i = 0; i < m; i++)
        vto(w[i], tap(z->line, wp + i, d[i]), 2);
    if (hiss > 0) {
        float (*const hn)[2] = z->q.hn;
        ju_lps npre = lp_from(&z->q.npre);
        ux rng = uat(z->hrng, 2);
        vx a0 = vat(hn[0], 2), st0 = vat(hn[1], 2), low = vat(hn[2], 2), b0 = vat(hn[3], 2), up = vat(hn[4], 2), sw = vat(hn[5], 2);
        for (i = 0; i < m; i++) {
            const vx a = vnoise(&rng), b = vnoise(&rng), st = vadd(vmul(VX(c->lc.k), vadd(a, a0)), vapart(vmul(VX(c->lc.p), st0)));      /* white, under 20 kHz */
            vx x;
            low = vadd(vmul(VX(c->k6), vadd(st, st0)), vapart(vmul(VX(c->p6), low))), a0 = a, st0 = st;      /* the shelf: twice it less a low-pass at */
            x = vsub(vmul(VX(2), st), low);                                                            /* 6 kHz, +6 dB above, turning up from 3 kHz */
            up = vapart(vmul(VX(c->chp), vsub(vadd(up, b), b0))), b0 = b;                              /* the swish: 800 Hz up */
            sw = vadd(sw, vmul(vsub(up, sw), VX(c->c4)));                                               /* to 4 kHz */
            x = vadd(vmul(VX(JU_HISS_ST), x), vapart(vmul(vmul(VX(sweep), vadd(VX(0.013f), vmul(VX(0.987f), vat(pos[i], 2)))), sw)));
            vto(w[i], lp_run(&post, &c->lc, vadd(vat(w[i], 2), lp_run(&npre, &c->lc, vmul(VX(hiss), x)))), 2);
        }
        lp_back(&z->q.npre, &npre), uto(z->hrng, rng, 2);
        vto(hn[0], a0, 2), vto(hn[1], st0, 2), vto(hn[2], low, 2), vto(hn[3], b0, 2), vto(hn[4], up, 2), vto(hn[5], sw, 2);
    } else
        for (i = 0; i < m; i++)
            vto(w[i], lp_run(&post, &c->lc, vat(w[i], 2)), 2);
    lp_back(&z->q.post, &post);
    for (i = 0; i < m; i++) {
        const float dry = 1 - (1 - 0.863f) * fade[i], wet = 1.257f * fade[i];       /* dry 0.863, each delayed side 1.257 */
        l[i] += dry * s[i] + wet * w[i][0], r[i] += dry * s[i] + wet * w[i][1];
    }
}
/* what is after the voices, m frames of it: the high-pass, LEVEL, the chorus. Each goes over the frames by itself: the processor then has the next frames at hand while one
 * waits for its own filters (814) */
static void after(june_t *z, const ju_rate *c, float *s, int hpf, float gain, int chorus, float hiss, float *l, float *r, int m)
{
    const float hpa = c->hp[hpf == 0 ? 0 : hpf == 2 ? 2 : 1], hpb = c->hp[z->hpold == 0 ? 0 : z->hpold == 2 ? 2 : 1], b0 = c->lc.b0, a1 = c->lc.a1, a2 = c->lc.a2, lk = c->lc.k, lp = c->lc.p, mhc = c->mhc;
    float fade[SUBN], mx = z->q.mx, my = z->q.my, hp = z->q.hp, s1 = z->q.pre.s1[0], s2 = z->q.pre.s2[0], x1 = z->q.pre.x1[0], y1 = z->q.pre.y1[0];
    int mode[SUBN], i, e;
    for (i = 0; i < m; i++) {
        float x = s[i];
        my = mhc * (my + x - mx), mx = x, x = my;       /* 0.35 Hz: the six together, no offset (7.6 item 2) */
        {
            const float x0 = x;
            hp += (x - hp) * hpa;
            x = hpf == 0 ? x + 0.8f * hp : hpf == 1 ? x : x - hp;
            if (z->hpfade > 0) {
                float so;
                z->hp2 += (x0 - z->hp2) * hpb;
                so = z->hpold == 0 ? x0 + 0.8f * z->hp2 : z->hpold == 1 ? x0 : x0 - z->hp2;
                x += (so - x) * z->hpfade;
                z->hpfade -= c->hpst;
            }
        }
        x *= gain, s[i] = x;                            /* (nothing bends the six together: 7.6 item 1) */
        {                                               /* the line and its low-pass run always, so they are full when the chorus comes in */
            const float y = b0 * x + s1, o = lk * (y + x1) + lp * y1;
            const int at = (z->wp + i) & (CHN - 1);
            s1 = 2 * b0 * x - a1 * y + s2, s2 = b0 * x - a2 * y, x1 = y, y1 = o;
            z->line[at] = o;
            if (at < 3)
                z->line[CHN + at] = o;
        }
    }
    z->q.mx = mx, z->q.my = my, z->q.hp = hp, z->q.pre.s1[0] = s1, z->q.pre.s2[0] = s2, z->q.pre.x1[0] = x1, z->q.pre.y1[0] = y1;
    /* a change of mode goes out to the dry alone over 5 ms and comes in as the new one over 5 ms; on and off the same */
    for (i = 0; i < m; i++) {
        if (z->cmode != chorus) {
            z->cfade -= c->fst;
            if (z->cfade <= 0)
                z->cfade = 0, z->cmode = chorus;
        } else if (chorus != JU_CH_OFF)
            z->cfade = z->cfade + c->fst > 1 ? 1 : z->cfade + c->fst;
        fade[i] = z->cfade, mode[i] = z->cmode;
    }
    for (i = 0; i < m; i = e) {                         /* (as a rule all of them in one mode) */
        for (e = i + 1; e < m && mode[e] == mode[i]; e++)
            ;
        if (mode[i] != JU_CH_OFF)
            chorused(z, c, mode[i], s + i, fade + i, z->wp + i, hiss, l + i, r + i, e - i);
        else
            for (; i < e; i++)
                l[i] += s[i], r[i] += s[i];
    }
    z->wp = (z->wp + m) & (CHN - 1);
}

void ju_bind(void *state, int t) { ((june_t *)state)->track = t + 1; }

#define SP(i) ((v->mask >> (i)) & 1u ? v->ls[i] : b[i])
/* a value all six share (the LFO, the high-pass, LEVEL, the chorus): the newest voice's lock on it, if it has one */
#define BP(i) (nv && ((nv->mask >> (i)) & 1u) ? nv->ls[i] : b[i])

/* The control smoother (docs/DEVICES-PLAN.md 9.11): every smooth value that comes from a knob, a macro, a modulator or
 * a lock reaches the voices through about 15 ms, so a turned knob is a glide and never a stair; the machine's own
 * 0.5 ms smoothers stay behind it. The values that move in steps pass as they are. FILTER STEPS ON holds the cutoff and
 * the resonance to 128 places and takes this smoother out for them, so a sweep is a staircase. The envelope, the LFO
 * and key follow are the voice's own and do not pass it. */
#define JU_STEPPED ((1u << JU_RANGE) | (1u << JU_PWMBY) | (1u << JU_PULSE) | (1u << JU_SAW) | (1u << JU_HPF) | (1u << JU_VCABY) | \
                    (1u << JU_CHORUS) | (1u << JU_ASSIGN) | (1u << JU_BEND) | (1u << JU_FSTEP) | \
                    (1u << JU_A) | (1u << JU_D) | (1u << JU_R) | (1u << JU_PORTA) | (1u << JU_LDELAY) | (1u << JU_VEL))      /* (and the times, and VELOCITY: no step
                                                           of theirs is heard as a click, and a note takes them as it begins) */
static float ju_place(float v) { return floorf((v < 0 ? 0 : v > 1 ? 1 : v) * 127.0f + 0.5f) / 127.0f; }   /* one of 128 places */
static void smooth(float *to, const float *from, uint32_t only, float a, int steps, int jump)
{
    if (!steps && !memcmp(to, from, JU_NP * sizeof *to))       /* (all of them there: nothing moves) */
        return;
    for (only &= (1u << JU_NP) - 1; only; only &= only - 1) {
        const int i = __builtin_ctz(only);
        const float w = from[i];
        if ((JU_STEPPED >> i) & 1u)
            to[i] = w;
        else if (steps && (i == JU_FREQ || i == JU_RES))
            to[i] = ju_place(w);
        else
            to[i] = jump || fabsf(w - to[i]) < 1e-6f ? w : to[i] + (w - to[i]) * a;      /* (arrived: exactly, never a subnormal on the way) */
    }
}

/* a voice begins (retrig) or goes on to another key (legato), sliding from `from` when PORTA is on */
static void start(june_t *z, ju_voice *v, const float *b, const fd_noteon *q, int pitch, float from, int retrig)
{
    const int k = (int)(v - z->v);
    int i;
    if (!v->on)                                         /* from complete rest: its oscillator starts where it rests, and its filter from the
                                                           nothing it would have fallen to (a voice at rest is not run). A voice still
                                                           sounding, taken or struck again, keeps its phase, its filter and its envelope's
                                                           level (7.6 item 4) */
        v->ph = VPH[k], v->sub = 1, v->env = 0, v->gatev = 0, v->vca = 0, memset(v->s, 0, sizeof v->s), memset(v->hx, 0, sizeof v->hx), memset(v->hy, 0, sizeof v->hy);
    if (!v->rng)
        v->rng = 0x9E3779B9u * (uint32_t)(k + 1);
    v->on = 1, v->gate = 1, v->pitch = pitch, v->kill = 0, v->slid = 0, v->age = ++z->age;
    v->target = (float)pitch;
    v->semi = b[JU_PORTA] > 0.001f && from >= 0 ? from : (float)pitch;
    v->used = 1;
    if (q) {
        v->ch = q->chan, v->hid = md_nid;
        v->vel = (float)q->vel / 127.0f;
        v->mask = q->lockmask, v->fol = 0;
        for (i = 0; i < JU_NP && q->lockmask; i++)
            if ((q->lockmask >> i) & 1u)
                v->lv[i] = q->lockv[i];
        smooth(v->ls, v->lv, v->mask, 0, b[JU_FSTEP] >= 0.5f, 1);      /* (a note's own locks: where they are from its start) */
    }
    if (retrig)
        v->stage = 0;
}
static ju_voice *newest_held(june_t *z)
{
    ju_voice *best = 0;
    int k;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && z->v[k].gate && (!best || z->v[k].age > best->age))
            best = &z->v[k];
    return best;
}
static void unstack(june_t *z, int pitch)
{
    int k;
    for (k = 0; k < z->nstack; k++)
        if (z->stack[k] == pitch)
            memmove(&z->stack[k], &z->stack[k + 1], sizeof(int) * (size_t)(--z->nstack - k)), k--;
}
static void push(june_t *z, int pitch)
{
    unstack(z, pitch);
    if (z->nstack == 16)
        memmove(&z->stack[0], &z->stack[1], sizeof(int) * 15), z->nstack--;
    z->stack[z->nstack++] = pitch;
}
static void ju_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    june_t *z = state;
    const float *b = x->v;
    const int assign = (int)b[JU_ASSIGN], pitch = q->pitch;
    ju_voice *v = 0;
    float from;
    int k;
    if (q->slide && newest_held(z)) {                   /* a slide: the sounding note goes on to this one, with no new attack */
        if (assign == JU_UNISON) {
            for (k = 0; k < NJV; k++)
                if (z->v[k].on && z->v[k].gate)
                    z->v[k].pitch = pitch, z->v[k].target = (float)pitch, z->v[k].slid = 1, z->v[k].ch = q->chan, z->v[k].hid = 0;
        } else {
            v = newest_held(z);
            v->pitch = pitch, v->target = (float)pitch, v->vel = (float)q->vel / 127.0f, v->slid = 1, v->ch = q->chan, v->hid = 0;
        }
        push(z, pitch);                                 /* (the key slid from is let go after this, by the one who plays it) */
        z->last = (float)pitch;
        z->held++;
        return;
    }
    if (!z->held)
        z->ldel = 0;                                    /* the LFO's DELAY begins again: a key struck with none held */
    z->held++;
    from = z->nstack ? (float)z->stack[z->nstack - 1] : z->last > 0 ? z->last : -1;
    push(z, pitch);                                     /* the keys held, in order, kept whatever ASSIGN is (it may be turned while they are) */
    if (assign == JU_UNISON) {                          /* every voice on the last key */
        for (k = 0; k < NJV; k++)
            start(z, &z->v[k], b, q, pitch, z->v[k].on ? z->v[k].semi : from, 1);
        z->last = (float)pitch;
        return;
    }
    if (assign == JU_POLY2) {                           /* the releases still sounding are cut short; voices in turn */
        for (k = 0; k < NJV; k++)
            if (z->v[k].on && !z->v[k].gate)
                z->v[k].kill = 1;
        for (k = 0; k < NJV && !v; k++)                 /* the lowest voice whose key is up */
            if (!z->v[k].gate)
                v = &z->v[k];
    } else {                                            /* POLY 1: a free voice that last played this key, the latest let go; else the
                                                           voice free longest (one never played counts as free longest of all) */
        for (k = 0; k < NJV; k++)
            if (!z->v[k].gate && z->v[k].used && z->v[k].pitch == pitch && (!v || z->frames - z->v[k].freed < z->frames - v->freed))
                v = &z->v[k];
        if (!v)
            for (k = 0; k < NJV; k++)
                if (!z->v[k].gate && (!v || (z->v[k].used ? z->frames - z->v[k].freed : 0xFFFFFFFFu) > (v->used ? z->frames - v->freed : 0xFFFFFFFFu)))
                    v = &z->v[k];
    }
    if (!v)                                             /* all six held: the seventh key is not sounded; nothing is taken from under a finger (7.6 item 4) */
        return;
    start(z, v, b, q, pitch, assign == JU_POLY2 ? (z->last > 0 ? z->last : -1) : v->used ? v->target : -1, 1);
    z->last = (float)pitch;
}
static void let_go(june_t *z, ju_voice *v)
{
    v->gate = 0, v->stage = 2, v->freed = z->frames;
}
static void ju_off(void *state, const fd_inctx *x, int pitch)
{
    june_t *z = state;
    int k;
    if (z->held > 0)
        z->held--;
    unstack(z, pitch);
    if ((int)x->v[JU_ASSIGN] == JU_UNISON) {
        int top;
        if (z->nstack) {                                /* back to the key still held, with no new attack */
            top = z->stack[z->nstack - 1];
            for (k = 0; k < NJV; k++)
                if (z->v[k].on)
                    z->v[k].pitch = top, z->v[k].target = (float)top, z->v[k].ch = md_each_of(z->track - 1, top), z->v[k].hid = 0;
            return;
        }
        for (k = 0; k < NJV; k++)
            if (z->v[k].on && z->v[k].gate)
                let_go(z, &z->v[k]);
        return;
    }
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && z->v[k].gate && z->v[k].pitch == pitch)
            let_go(z, &z->v[k]);
}
/* the note struck at that key still sounds, its key held (dsp.c d_held: 809). In UNISON any key on the stack is held by all six voices */
int ju_held(const void *state, int key)
{
    const june_t *z = state;
    int k, uni = 0;
    for (k = 0; k < z->nstack && z->track; k++)
        uni |= z->stack[k] == key && (int)P.t[z->track - 1].synth[JU_ASSIGN] == JU_UNISON;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && z->v[k].gate && (z->v[k].pitch == key || uni) && (z->v[k].stage == 0 || z->v[k].env > 0.001f || z->v[k].vca > 0.001f))
            return 1;
    return 0;
}
static void ju_all_off(void *state)
{
    june_t *z = state;
    int k;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && z->v[k].gate)
            let_go(z, &z->v[k]);
    z->held = 0, z->nstack = 0;
}

static const ju_voice *newest_on(const june_t *z)
{
    const ju_voice *best = 0;
    int k;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && (!best || z->v[k].age > best->age))
            best = &z->v[k];
    return best;
}
/* ------------------------------------------------------------------ the voices side by side, for the frames of one pass (814) */
enum { L_PH, L_SUB, L_S0, L_S1, L_S2, L_S3, L_X0, L_Y0, L_X1, L_Y1, L_GS, L_ENV, L_GATE, L_VCA, L_KILL, L_BACK,           /* what goes back to the voice */
       L_DT = L_BACK, L_DDT, L_PW, L_DPW, L_G, L_RES, L_IN, L_AMP, L_SAW, L_PUL, L_SQ, L_NOI, L_TO, L_CO, L_SUS, L_CD, L_KEY, L_KC, L_N };
enum { M_RNG, M_RISE, M_HOLD, M_BYGATE, M_N };          /* the noise; and all ones for: a voice in stage 0, one in stage 1, one whose level is the gate's */
enum { H_SAW = 1, H_PUL = 2, H_SQ = 4, H_MOVE = 8, H_RISE = 16, H_HOLD = 32, H_KILL = 64, H_RES = 128 };      /* one of them, at least, has: a saw, a pulse, the sub, a pitch or a width
                                                           on its way, an envelope in stage 0, one in stage 1; or is being cut short; or has resonance */
typedef struct {
    float f[L_N][ABREAST];
    uint32_t u[M_N][ABREAST];
    int n, has;
    ju_voice *v[ABREAST];
} ju_set;

/* the oscillators as they stand: the phase and the sub, the noise, the 1.6 Hz high-pass; the step and the width they have now */
typedef struct { vx ph, sb, x0, y0, d2, per, wide, pwc, ends, o; ux rng; } ju_wave;
EVERY void wave_pitch(ju_wave *w, vx dt, vx pw) { w->pwc = pw, w->d2 = vmul(dt, VX(0.5f)), w->per = vdiv(VX(1), w->d2), w->wide = vmul(VX(2), w->d2); }
/* they go one step on, in three parts: the phase, and what the jump at its turn leaves; the saw and the pulse; the sub, the noise, the high-pass */
EVERY void wave_turn(ju_wave *w, int has, int W)
{
    ux turn;
    w->ph = vadd(w->ph, w->d2);
    turn = vover(w->ph, VX(1)), w->ph = vsub(w->ph, vkeep(turn, VX(1))), w->sb = vflip(turn, w->sb);
    if (has & (H_SAW | H_PUL | H_SQ))
        w->ends = vends(w->ph, w->wide, w->per, W);
}
EVERY void wave_edges(ju_wave *w, int has, vx saw, vx pul, int W)
{
    w->o = VX(0);
    if (has & H_SAW)
        w->o = vapart(vmul(saw, vsub(vsub(vmul(VX(2), w->ph), VX(1)), w->ends)));
    if (has & H_PUL) {                                  /* centred at every width: no steady offset however narrow (7.6 item 2) */
        vx p2 = vsub(w->ph, w->pwc);
        const ux low = vless(p2, VX(0));
        p2 = vadd(p2, vkeep(low, VX(1)));
        w->o = vadd(w->o, vmul(pul, vsub(vsub(vadd(vflip(low, VX(-1)), w->ends), vends(p2, w->wide, w->per, W)), vsub(vmul(VX(2), w->pwc), VX(1)))));
    }
}
EVERY void wave_rest(ju_wave *w, int has, vx sq, vx noi, float hpc)
{
    vx o = w->o;
    if (has & H_SQ)
        o = vadd(o, vmul(vmul(sq, w->sb), vsub(VX(1), vsize(w->ends))));
    o = vadd(o, vapart(vmul(noi, vnoise(&w->rng))));    /* (a breath of noise, as there always is: the filter sings with nothing else) */
    w->y0 = vapart(vmul(VX(hpc), vsub(vadd(w->y0, o), w->x0))), w->x0 = o;     /* 1.6 Hz before the filter */
    w->o = vmul(w->y0, VX(0.142f));                     /* the filter's own level: in at 0.142, where a full oscillator leaves it near a line */
}
/* the cutoff through a smoother of 0.52 ms, and what the ladder needs of it: in two parts, a division each */
typedef struct { vx gs, g, res, in, G; } ju_cut;
typedef struct { vx a0, a1, a2, a3, inv, yin, gq; } ju_rungs;
EVERY void cut_moves(ju_cut *k, float gsc) { k->gs = vadd(k->gs, vmul(vsub(k->g, k->gs), VX(gsc))), k->G = vdiv(k->gs, vadd(VX(1), k->gs)); }
EVERY void cut_rungs(const ju_cut *k, ju_rungs *c, int has)
{
    const vx one = VX(1), G = k->G;
    c->gq = vmul(G, VX(1 / 0.35f));
    if (has & H_RES) {
        const vx G2 = vmul(G, G), G3 = vmul(G2, G), G4 = vmul(G3, G);
        c->a3 = vsub(one, G), c->a2 = vmul(G, c->a3), c->a1 = vmul(G2, c->a3), c->a0 = vmul(G3, c->a3);
        c->inv = vdiv(one, vadd(one, vmul(k->res, G4))), c->yin = vmul(vmul(G4, k->in), c->inv);
    } else                                              /* (nobody asks) */
        c->a0 = c->a1 = c->a2 = c->a3 = c->inv = c->yin = VX(0);
}
/* the envelope, and the gate. Each lane goes to its stage's end by its stage's step: 1.3, SUSTAIN, 0 */
typedef struct { vx env, gate, vca, kill, to, co, sus, cd, key, kc, amp; ux rise, hold, bygate; } ju_bell;
EVERY int bell_goes(ju_bell *b, int has, int W)         /* is a lane at the top? */
{
    int top = 0;
    b->env = vadd(b->env, vmul(vsub(b->to, b->env), b->co));
    if (has & (H_RISE | H_HOLD))                        /* arrived: held there, not crept toward for ever */
        b->env = vpick(uand(b->hold, vless(vsize(vsub(b->env, b->sus)), VX(1e-7f))), b->sus, b->env);
    if (has & H_RISE) {                                 /* the top: 1, and on to SUSTAIN */
        const ux up = uand(b->rise, vover(b->env, VX(1)));
        if ((top = uany(up, W)) != 0)
            b->env = vpick(up, VX(1), b->env), b->to = vpick(up, b->sus, b->to), b->co = vpick(up, b->cd, b->co), b->rise = uless(b->rise, up), b->hold = uor(b->hold, up);
    }
    return top;
}
EVERY void bell_level(ju_bell *b, int has, float vcc)   /* .. and the gain, through 0.687 ms */
{
    vx lv;
    b->gate = vadd(b->gate, vmul(vsub(b->key, b->gate), VX(0.02f)));
    lv = vmul(b->amp, vpick(b->bygate, b->gate, b->env));
    if (has & H_KILL)
        b->kill = vmul(b->kill, b->kc), lv = vmul(lv, b->kill);
    b->vca = vadd(b->vca, vmul(vsub(vapart(lv), b->vca), VX(vcc)));
}
/* the ladder: the feedback solved for this step, then the four in turn. What bends is the feedback and each stage's step from its
 * input to its output, not what comes in (7.6 item 1). Each of the five in two parts: up to its division, and on from it. With no
 * resonance in any lane there is no feedback, and what would work it out, a division in it, is left out */
EVERY vx back_in(const ju_rungs *c, int has, int W, vx o, vx s0, vx s1, vx s2, vx s3)
{
    vx y;
    if (!(has & H_RES))
        return o;
    y = vadd(vmul(c->yin, o), vmul(vadd(vadd(vadd(vmul(c->a0, s0), vmul(c->a1, s1)), vmul(c->a2, s2)), vmul(c->a3, s3)), c->inv));
    return vsat(vmul(vsub(y, vmul(VX(JU_RESIN), o)), VX(1 / 0.142f)), W);
}
EVERY vx back_out(vx t, int has, vx o, vx res) { return has & H_RES ? vsub(o, vmul(vmul(res, t), VX(0.142f))) : o; }
EVERY vx rung_in(vx u, vx s, int W) { return vsat(vmul(vsub(u, s), VX(0.35f)), W); }
EVERY vx rung_out(vx t, vx gq, vx *s)
{
    const vx w = vapart(vmul(t, gq)), u = vadd(w, *s);
    *s = vadd(u, w);
    return u;
}

/* m frames at twice the rate, for W lanes. own is given each frame's two and then its level, to be added in their order (together).
 *
 * The ladder is one long line of steps, each waiting for the one before, and most of that is waiting for its five divisions. So
 * whatever else there is to do is done meanwhile, written behind a division: a frame's envelope and second oscillators during its
 * first go through the ladder, the next frame's pitch, cutoff and first oscillators during its second. The numbers are the same
 * in any order */
EVERY void lanes(ju_set *q, const ju_rate *K, int m, float (*own)[3][ABREAST], const int W)
{
    const int has = q->has;
    const float gsc = K->gsc, hpc = K->hpc, vcc = K->vcc;
    const vx dt0 = vat(q->f[L_DT], W), ddt = vat(q->f[L_DDT], W), pw0 = vat(q->f[L_PW], W), dpw = vat(q->f[L_DPW], W), res = vat(q->f[L_RES], W),
             saw = vat(q->f[L_SAW], W), pul = vat(q->f[L_PUL], W), sq = vat(q->f[L_SQ], W), noi = vat(q->f[L_NOI], W);
    vx s0 = vat(q->f[L_S0], W), s1 = vat(q->f[L_S1], W), s2 = vat(q->f[L_S2], W), s3 = vat(q->f[L_S3], W), x1 = vat(q->f[L_X1], W), y1 = vat(q->f[L_Y1], W);
    ju_wave w;
    ju_cut k;
    ju_rungs c, next;
    ju_bell b;
    int i, calm, still = 0, moved = has & H_KILL;
    w.ph = vat(q->f[L_PH], W), w.sb = vat(q->f[L_SUB], W), w.x0 = vat(q->f[L_X0], W), w.y0 = vat(q->f[L_Y0], W), w.rng = uat(q->u[M_RNG], W), w.ends = VX(0);
    k.gs = vat(q->f[L_GS], W), k.g = vat(q->f[L_G], W), k.res = res, k.in = vat(q->f[L_IN], W);
    b.env = vat(q->f[L_ENV], W), b.gate = vat(q->f[L_GATE], W), b.vca = vat(q->f[L_VCA], W), b.kill = vat(q->f[L_KILL], W), b.to = vat(q->f[L_TO], W), b.co = vat(q->f[L_CO], W);
    b.sus = vat(q->f[L_SUS], W), b.cd = vat(q->f[L_CD], W), b.key = vat(q->f[L_KEY], W), b.kc = vat(q->f[L_KC], W), b.amp = vat(q->f[L_AMP], W);
    b.rise = uat(q->u[M_RISE], W), b.hold = uat(q->u[M_HOLD], W), b.bygate = uat(q->u[M_BYGATE], W);
    {                                                   /* before the first frame */
        const vx was = k.gs;
        wave_pitch(&w, vadd(dt0, ddt), vadd(pw0, dpw));
        cut_moves(&k, gsc), cut_rungs(&k, &c, has), next = c;
        calm = !uany(vother(k.gs, was), W);             /* (calm: it moved no voice's cutoff by a bit, so none of the others would) */
        wave_turn(&w, has, W), wave_edges(&w, has, saw, pul, W), wave_rest(&w, has, sq, noi, hpc);
    }
    for (i = 0; i < m; i++) {
        const int more = i + 1 < m;
        const vx e0 = b.env, g0 = b.gate, v0 = b.vca;
        vx o = w.o, u, t;
        t = back_in(&c, has, W, o, s0, s1, s2, s3);
        wave_turn(&w, has, W);
        u = back_out(t, has, o, res), t = rung_in(u, s0, W);
        wave_edges(&w, has, saw, pul, W);
        u = rung_out(t, c.gq, &s0), t = rung_in(u, s1, W);
        wave_rest(&w, has, sq, noi, hpc);
        u = rung_out(t, c.gq, &s1), t = rung_in(u, s2, W);
        if (!still)
            moved |= bell_goes(&b, has, W);
        u = rung_out(t, c.gq, &s2), t = rung_in(u, s3, W);
        if (!still) {
            bell_level(&b, has, vcc);
            if (!i && !moved)                           /* (still: the first frame changed none of these) */
                still = !uany(uor(vother(b.env, e0), uor(vother(b.gate, g0), vother(b.vca, v0))), W);
        }
        u = vmul(rung_out(t, c.gq, &s3), VX(1 / 0.142f));
        y1 = vapart(vmul(VX(hpc), vsub(vadd(y1, u), x1))), x1 = u;      /* and 1.6 Hz after it */
        vto(own[i][0], y1, W);

        o = w.o, t = back_in(&c, has, W, o, s0, s1, s2, s3);
        if (more && (has & H_MOVE)) {                   /* pitch and width move every frame (7.6 item 3) */
            const vx at = VX((float)(i + 2));
            wave_pitch(&w, vadd(dt0, vmul(ddt, at)), vadd(pw0, vmul(dpw, at)));
        }
        if (more)
            wave_turn(&w, has, W);
        u = back_out(t, has, o, res), t = rung_in(u, s0, W);
        if (more && !calm)
            cut_moves(&k, gsc);
        u = rung_out(t, c.gq, &s0), t = rung_in(u, s1, W);
        if (more)
            wave_edges(&w, has, saw, pul, W);
        u = rung_out(t, c.gq, &s1), t = rung_in(u, s2, W);
        if (more && !calm)
            cut_rungs(&k, &next, has);
        u = rung_out(t, c.gq, &s2), t = rung_in(u, s3, W);
        if (more)
            wave_rest(&w, has, sq, noi, hpc);
        u = vmul(rung_out(t, c.gq, &s3), VX(1 / 0.142f));
        y1 = vapart(vmul(VX(hpc), vsub(vadd(y1, u), x1))), x1 = u;
        vto(own[i][1], y1, W), vto(own[i][2], b.vca, W);
        c = next;
    }
    vto(q->f[L_PH], w.ph, W), vto(q->f[L_SUB], w.sb, W), vto(q->f[L_S0], s0, W), vto(q->f[L_S1], s1, W), vto(q->f[L_S2], s2, W), vto(q->f[L_S3], s3, W);
    vto(q->f[L_X0], w.x0, W), vto(q->f[L_Y0], w.y0, W), vto(q->f[L_X1], x1, W), vto(q->f[L_Y1], y1, W);
    vto(q->f[L_GS], k.gs, W), vto(q->f[L_ENV], b.env, W), vto(q->f[L_GATE], b.gate, W), vto(q->f[L_VCA], b.vca, W), vto(q->f[L_KILL], b.kill, W);
    uto(q->u[M_RNG], w.rng, W), uto(q->u[M_RISE], b.rise, W);
}
/* the voices in q, m frames, added to out */
static void together(ju_set *q, const ju_rate *K, int m, float *out)
{
    float own[SUBN][3][ABREAST];
    const int n = q->n, W = WIDE(n);
    int j, k;
    for (k = n; k < W; k++) {                           /* a lane with no voice does what the first does, at no level: added, it changes nothing */
        for (j = 0; j < L_N; j++)
            q->f[j][k] = q->f[j][0];
        for (j = 0; j < M_N; j++)
            q->u[j][k] = q->u[j][0];
        q->f[L_AMP][k] = q->f[L_VCA][k] = 0;
    }
#define GO(w) if (W == w) lanes(q, K, m, own, w);
    WIDTHS(GO)
#undef GO
    for (j = 0; j < m; j++) {                           /* added as they always were, the first voice first: the last bit hangs on it */
        float s0 = out[2 * j], s1 = out[2 * j + 1];
#define ADD(k) if (W > k) s0 += own[j][0][k] * own[j][2][k], s1 += own[j][1][k] * own[j][2][k];
        ADD(0) ADD(1) ADD(2) ADD(3) ADD(4) ADD(5)
#undef ADD
        out[2 * j] = s0, out[2 * j + 1] = s1;
    }
}

#define KEPT(q, in, f) ((q)->x == (in) && (q)->y > 0 ? (q)->y : ((q)->x = (in), (q)->y = (f)))      /* what f says of `in`: asked again only when that has moved (814). None of
                                                           those asked is ever 0, so what a fresh state holds is never taken for an answer */
static void ju_rated(june_t *z, float sr)               /* another rate, or the first */
{
    ju_rate *const c = &z->k;
    const float sr2 = 2 * sr;
    int k;
    for (k = 0; k < NJV; k++)
        memset(z->v[k].k, 0, sizeof z->v[k].k);
    c->sr = sr;
    c->sma = 1.0f - expf(-(float)SUBN / (0.015f * sr));     /* (15 ms) */
    c->hpst = 1.0f / (0.005f * sr);
    c->hp[0] = 1.0f - expf(-2 * PI * 120.0f / sr), c->hp[1] = 1.0f - expf(-2 * PI * 720.0f / sr), c->hp[2] = 1.0f - expf(-2 * PI * 240.0f / sr);
    c->mhc = expf(-2 * PI * 0.35f / sr);
    /* the voices at twice the rate: the 1.6 Hz high-passes, the cutoff's smoother (0.52 ms) and the gain's (0.687 ms),
     * the last two moved once a frame */
    c->hpc = expf(-2 * PI * 1.6f / sr2), c->gsc = 1.0f - expf(-1.0f / (0.00052f * sr)), c->vcc = 1.0f - expf(-1.0f / (0.000687f * sr));
    /* the chorus: a change's 5 ms, the line's middle in frames; the hiss's shelf's low-pass at 6 kHz (so the shelf turns up
     * from 3 kHz), the swish's band 800 Hz to 4 kHz */
    c->fst = 1.0f / (0.005f * sr), c->cmid = 3.30f * 0.001f * sr;
    c->k6 = tanf(PI * 6000.0f / sr) / (1 + tanf(PI * 6000.0f / sr)), c->p6 = 1 - 2 * c->k6, c->chp = expf(-2 * PI * 800.0f / sr), c->c4 = 1.0f - expf(-2 * PI * 4000.0f / sr);
    for (k = 0; k < 4; k++)
        c->turn[k] = CRATE[k] / sr, c->dep[k] = CDEP[k] * 0.001f * sr;
    {   /* the chorus's low-pass, the same before the line and after it: a second-order Butterworth at 9.66 kHz and a
         * one-pole at 20 kHz, both by the bilinear transform; the two together -0.4 dB at 5 kHz, -7 at 10, -29 at 15 */
        const float K = tanf(PI * 9660.0f / sr), K2 = tanf(PI * (sr > 44000 ? 20000.0f : 0.45f * sr) / sr), nn = 1 / (1 + K * 1.41421356f + K * K);
        c->lc.b0 = K * K * nn, c->lc.a1 = 2 * (K * K - 1) * nn, c->lc.a2 = (1 - K * 1.41421356f + K * K) * nn;
        c->lc.k = K2 / (1 + K2), c->lc.p = (1 - K2) / (1 + K2);
    }
}
/* how a voice's controls come out for the m frames that begin: its lane in q */
static void ju_controls(june_t *z, int k, ju_set *q, int m, float bend, float lever0, float tri)
{
    ju_voice *const v = &z->v[k];
    const float sr = z->k.sr, sr2 = 2 * sr;
    const float *p = z->sm;                             /* its values: the device's, with its own locks over them */
    float own[JU_NP], dt, pw, fc, g, oct, mix_n;
    const int j = q->n++;
    int i, has = 0;
    if (v->mask) {
        for (i = 0; i < JU_NP; i++)
            own[i] = (v->mask >> i) & 1u ? v->ls[i] : p[i];
        p = own;
    }
    {                                                   /* the pitch: the key, sliding; the range; the wheel; the LFO */
        const float porta = p[JU_PORTA], lever = md_hard(lever0, v->ch);        /* (its note's own pressure with it, and below its own bend, in semitones whatever BEND is: 807) */
        const float vib = apart(12 * p[JU_DLFO] * p[JU_DLFO] * z->lin) + 12 * p[JU_MODLFO] * p[JU_MODLFO] * lever;
        const int slides = v->slid;
        if (v->slid && fabsf(v->target - v->semi) < 0.01f)
            v->slid = 0;
        if (v->semi != v->target) {                     /* (there: nothing to glide) */
            const float glide = porta > 0.001f ? coef(KEPT(&z->kporta, porta, expmap(JU_PORTA_LO, JU_PORTA_HI, porta)), sr / (float)m)
                              : slides ? coef(60.0f, sr / (float)m) : 1;           /* a slide bends even with PORTA off: 60 ms */
            v->semi += (v->target - v->semi) * apart(glide);
        }
        dt = (v->semi - 69 + 12 * (p[JU_RANGE] - 1) + bend * p[JU_BEND] + md_ch[v->ch].st[1] + vib * tri + VDET[k] * 0.01f) / 12.0f;
        dt = 440.0f * KEPT(&v->k[K_PITCH], dt, powf(2.0f, dt)) / sr;
        dt = dt > 0.45f ? 0.45f : dt;
    }
    {                                                   /* the pulse's width: 0 a square, the top narrowest */
        const int by = (int)p[JU_PWMBY];
        const float a = p[JU_PWM], src = by == JU_BY_MAN ? 1 : by == JU_BY_ENV ? v->env : 0.5f + 0.5f * tri * z->lin;  /* LFO DELAY holds its swing back here too */
        pw = 0.5f - 0.45f * a * src;
    }
    if (v->dts <= 0)                                    /* (a voice's first frames: its controls start where they are) */
        v->dts = dt, v->pws = pw;
    oct = apart((p[JU_FENV] * 2 - 1) * 9 * v->env) + p[JU_FLFO] * 4 * tri * z->lin + p[JU_KEY] * (v->semi - 60) / 12.0f
          + p[JU_BENDF] * 4 * bend + VCUT[k];
    fc = KEPT(&v->k[K_FREQ], p[JU_FREQ], expmap(JU_FREQ_LO, JU_FREQ_HI, p[JU_FREQ])) * KEPT(&v->k[K_OCT], oct, powf(2.0f, oct));
    v->cutk = p[JU_FREQ] + oct * (1.0f / 10.9658f);     /* (FREQ spans log2(40000 / 20) octaves) */
    fc = fc < 8 ? 8 : fc > 0.85f * sr ? 0.85f * sr : fc;       /* up to 0.85 of the doubled rate's half: 37.5 kHz (7.6 item 5) */
    g = KEPT(&v->k[K_TAN], fc, tanf(PI * fc / sr2));
    if (v->gs <= 0)
        v->gs = g;
    q->v[j] = v;
    q->f[L_PH][j] = v->ph, q->f[L_SUB][j] = v->sub, q->u[M_RNG][j] = v->rng;
    q->f[L_S0][j] = v->s[0], q->f[L_S1][j] = v->s[1], q->f[L_S2][j] = v->s[2], q->f[L_S3][j] = v->s[3];
    q->f[L_X0][j] = v->hx[0], q->f[L_Y0][j] = v->hy[0], q->f[L_X1][j] = v->hx[1], q->f[L_Y1][j] = v->hy[1];
    q->f[L_GS][j] = v->gs, q->f[L_ENV][j] = v->env, q->f[L_GATE][j] = v->gatev, q->f[L_VCA][j] = v->vca;
    q->f[L_KILL][j] = v->kill > 0 ? v->kill : 1, q->f[L_KC][j] = v->kill > 0 ? 0.993f : 1, has |= v->kill > 0 ? H_KILL : 0;
    q->f[L_DT][j] = v->dts, q->f[L_DDT][j] = (dt - v->dts) / (float)m, has |= dt != v->dts ? H_MOVE : 0;
    if (p[JU_PULSE] >= 0.5f)
        q->f[L_PUL][j] = 0.25f, q->f[L_PW][j] = v->pws, q->f[L_DPW][j] = (pw - v->pws) / (float)m, has |= H_PUL | (pw != v->pws ? H_MOVE : 0);
    else                                                /* (no pulse, and one beside it may have one: any width will do that leaves 0 times it 0) */
        q->f[L_PUL][j] = 0, q->f[L_PW][j] = 0.5f, q->f[L_DPW][j] = 0;
    v->dts = dt, v->pws = pw;
    /* the amplifier that feeds the resonance back also takes the input in, so the resonance costs the bass little:
     * about 2.5 dB at 50 %, 3.3 dB at full (7.6 item 5) */
    q->f[L_G][j] = g, q->f[L_RES][j] = 4.3f * p[JU_RES], has |= q->f[L_RES][j] != 0 ? H_RES : 0, q->f[L_IN][j] = 1 + apart(4.3f * p[JU_RES] * JU_RESIN);
    {                                                   /* the envelope: where the stage it is in goes, and by how much a frame */
        const float sus = p[JU_S], cd = KEPT(&v->k[K_D], p[JU_D], coef_n(expmap(JU_A_LO, JU_DR_HI, p[JU_D]) * VENV[k], sr, 4.6f));       /* DECAY and RELEASE: a hundredth left at theirs */
        q->f[L_SUS][j] = sus, q->f[L_CD][j] = cd;
        q->u[M_RISE][j] = v->stage == 0 ? ~0u : 0, q->u[M_HOLD][j] = v->stage == 1 ? ~0u : 0;
        if (v->stage == 0)                              /* the top reached at ATTACK's time */
            q->f[L_TO][j] = 1.3f, q->f[L_CO][j] = KEPT(&v->k[K_A], p[JU_A], coef_n(expmap(JU_A_LO, JU_A_HI, p[JU_A]) * VENV[k], sr, 1.466f)), has |= H_RISE;
        else if (v->stage == 1)
            q->f[L_TO][j] = sus, q->f[L_CO][j] = cd, has |= H_HOLD;
        else
            q->f[L_TO][j] = 0, q->f[L_CO][j] = KEPT(&v->k[K_R], p[JU_R], coef_n(expmap(JU_A_LO, JU_DR_HI, p[JU_R]) * VENV[k], sr, 4.6f));
    }
    q->f[L_KEY][j] = v->gate ? 1.0f : 0.0f, q->u[M_BYGATE][j] = (int)p[JU_VCABY] == 1 ? ~0u : 0;
    q->f[L_AMP][j] = 0.5f * ((1 - p[JU_VEL]) + p[JU_VEL] * v->vel);
    q->f[L_SAW][j] = p[JU_SAW] >= 0.5f ? 0.25f : 0, q->f[L_SQ][j] = 0.25f * p[JU_SUB];
    has |= (p[JU_SAW] >= 0.5f ? H_SAW : 0) | (q->f[L_SQ][j] != 0 ? H_SQ : 0);
    mix_n = 0.25f * 1.41421356f * p[JU_NOISE];          /* (noise made at the doubled rate: half its power is above the band, given back) */
    q->f[L_NOI][j] = mix_n != 0 ? mix_n : 1e-5f;
    q->has |= has;
}
/* .. and what the pass left of it, put back: is it over? */
static void ju_back(ju_set *q)
{
    int j;
    for (j = 0; j < q->n; j++) {
        ju_voice *const v = q->v[j];
        const int by_gate = q->u[M_BYGATE][j] != 0;
        v->ph = q->f[L_PH][j], v->sub = q->f[L_SUB][j], v->rng = q->u[M_RNG][j];
        v->s[0] = q->f[L_S0][j], v->s[1] = q->f[L_S1][j], v->s[2] = q->f[L_S2][j], v->s[3] = q->f[L_S3][j];
        v->hx[0] = q->f[L_X0][j], v->hy[0] = q->f[L_Y0][j], v->hx[1] = q->f[L_X1][j], v->hy[1] = q->f[L_Y1][j];
        v->gs = q->f[L_GS][j], v->env = q->f[L_ENV][j], v->gatev = q->f[L_GATE][j], v->vca = q->f[L_VCA][j];
        if (v->kill > 0)
            v->kill = q->f[L_KILL][j];
        if (v->stage == 0 && !q->u[M_RISE][j])
            v->stage = 1;
        if (!v->gate && v->vca < 1e-4f && ((by_gate ? v->gatev : v->env) < 1e-4f || (v->kill > 0 && v->kill < 1e-3f)))
            v->on = 0, v->kill = 0;
    }
    q->n = q->has = 0;
}
static int ju_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    june_t *z = state;
    const float *const raw = x->v, *b = z->sm;          /* (b: the values as the voices hear them, through the control smoother) */
    const float sr = x->rate > 0 ? x->rate : (float)FD_SR;
    const int steps = raw[JU_FSTEP] >= 0.5f;
    const ju_voice *const nv = (smooth(z->sm, raw, ~0u, 0, steps, !z->smset), z->smset = 1, newest_on(z));     /* (the values that move in steps, as they are) */
    const int t = z->track - 1, assign = (int)b[JU_ASSIGN], chorus = (int)BP(JU_CHORUS), hpf = (int)BP(JU_HPF);
    const float bend = t >= 0 ? 2 * md_expr(t, XS_BEND) - 1 : 0;
    const float lever0 = t >= 0 ? (md_expr(t, XS_WHEEL) > md_expr(t, XS_PRESS) ? md_expr(t, XS_WHEEL) : md_expr(t, XS_PRESS)) : 0;
    const float level = ((BP(JU_LEVEL) * 2 - 1) * JU_LEVEL_DB) / 20.0f, gain = JU_OUT * KEPT(&z->kgain, level, powf(10.0f, level)) * (assign == JU_UNISON ? 0.55f : 1.0f);
    /* the hiss (item 8), at 20 % the machine's and scaled by HISS from there, against the voices' own level (JU_OUT) */
    const float hiss = BP(JU_HISS) * (1 / 0.2f) * JU_OUT;
    const ju_rate *const c = (z->k.sr != sr ? ju_rated(z, sr) : (void)0, &z->k);
    float mono[SUBN], mono2[2 * SUBN];
    ju_set q;
    int i0, k, voices = 0;
    if (!z->hpm)                                        /* HIGH PASS changed: the one before fades out over 5 ms as the new one comes in (9.11) */
        z->hpm = hpf + 1;
    else if (z->hpm - 1 != hpf)
        z->hpold = z->hpm - 1, z->hp2 = z->q.hp, z->hpfade = 1, z->hpm = hpf + 1;
    if (!z->rng)
        z->rng = 0x2545F491u, z->hrng[0] = 0x6C8E9CF5u, z->hrng[1] = 0x1F83D9ABu;
    for (k = 0; k < NJV; k++)
        voices += z->v[k].on;
    if (!voices)                                        /* (with nothing sounding the values are where they are: a new sound's first note
                                                           starts on them, not on its way to them) */
        smooth(z->sm, raw, ~0u, 0, steps, 1);
    /* nothing sounds and the chorus has emptied: no work, unless the chorus hisses, which it does with notes or none
     * (7.6 item 8) */
    if (!voices && z->idle > (uint32_t)(sr * 0.25f) && (hiss <= 0 || (chorus == JU_CH_OFF && z->cfade <= 0))) {
        z->frames += (uint32_t)n;
        return 0;
    }
    q.n = q.has = 0;
    for (i0 = 0; i0 < n; i0 += SUBN) {
        const int m = n - i0 < SUBN ? n - i0 : SUBN;
        float tri;
        int i, any = 0;
        smooth(z->sm, raw, ~0u, c->sma, steps, 0);       /* (the control smoother, a step of it each control frame) */
        for (k = 0; k < NJV; k++)
            for (i = 0; i < JU_NP && z->v[k].on && z->v[k].fol; i++)
                if (z->v[k].fol >> i & 1u)
                    z->v[k].lv[i] = raw[i];
        for (k = 0; k < NJV; k++)
            if (z->v[k].on && z->v[k].mask)
                smooth(z->v[k].ls, z->v[k].lv, z->v[k].mask, c->sma, steps, 0);
        {                                               /* one LFO for all six, a triangle */
            const float rate = BP(JU_LRATE);
            z->lph += KEPT(&z->klfo, rate, expmap(JU_RATE_LO, JU_RATE_HI, rate)) * (float)m / sr;
        }
        z->lph -= (float)(int)z->lph;
        tri = 4 * fabsf(z->lph - 0.5f) - 1;
        if (z->held) {
            const float dl = BP(JU_LDELAY) * JU_DELAY_HI * 0.001f * sr;
            z->ldel = dl < 1 ? 1 : z->ldel + (float)m / dl;
            z->ldel = z->ldel > 1 ? 1 : z->ldel;
        }
        z->lin = z->ldel < 0.5f ? 0 : (z->ldel - 0.5f) * 2;   /* nothing for the first half of DELAY, then it comes in */
        memset(mono2, 0, sizeof mono2);
        for (k = 0; k < NJV; k++)                       /* the voices' controls, then the voices, as many side by side as there can be */
            if (z->v[k].on) {
                any = 1, ju_controls(z, k, &q, m, bend, lever0, tri);
                if (q.n == ABREAST)
                    together(&q, c, m, mono2), ju_back(&q);
            }
        if (q.n)
            together(&q, c, m, mono2), ju_back(&q);
        z->idle = any ? 0 : z->idle + (uint32_t)m;
        halved(z->q.ds, mono2, mono, m);
        after(z, c, mono, hpf, gain, chorus, hiss, l + i0, r + i0, m);
        if (!any) {                                     /* (the tail falling away: nothing left so small it costs more than it is worth) */
            float *const f = (float *)&z->q;
            for (k = 0; k < (int)(sizeof z->q / sizeof(float)); k++)
                f[k] = fabsf(f[k]) < 1e-15f ? 0 : f[k];
        }
        z->frames += (uint32_t)m;
    }
    for (voices = 0, k = 0; k < NJV; k++)
        voices += z->v[k].on;
    return voices;
}

static void ju_lock(void *state, uint32_t m, const float *lv)
{
    june_t *z = state;
    int k, i;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && md_lk(z->v[k].pitch, z->v[k].ch, z->v[k].hid))
            for (i = 0; i < JU_NP; i++)
                if ((m >> i) & 1u) {
                    if (!((z->v[k].mask >> i) & 1u))    /* (a lock new to the note glides from where the value was: 9.11) */
                        z->v[k].ls[i] = z->sm[i];
                    z->v[k].mask |= 1u << i;
                    if (md_free(lv[i])) z->v[k].fol |= 1u << i;
                    else z->v[k].fol &= ~(1u << i), z->v[k].lv[i] = lv[i];
                }
}
static int ju_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const june_t *z = state;
    const ju_voice *best = 0;
    int k;
    for (k = 0; k < NJV; k++)
        if (z->v[k].on && (!best || z->v[k].age > best->age))
            best = &z->v[k];
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= JU_NP)
            return 0;
        *out = best && ((best->mask >> id) & 1u) ? best->lv[id] : x->v[id];
        if (best && id == JU_FREQ)
            *out = best->cutk < 0 ? 0 : best->cutk > 1 ? 1 : best->cutk;
        return 1;
    }
    if (what == 5) {
        *out = z->lph;
        return 1;
    }
    if (what >= 3)
        return what == 3 ? JU_FREQ : -1;
    if (!best)
        return -1;
    *out = what == 2 && (int)x->v[JU_VCABY] == 1 ? best->gatev : best->env;
    return best->stage;
}
const fd_inclass E_JUNE = { DT_JUNE, sizeof(june_t), ju_on, ju_off, ju_all_off, ju_run, ju_lock, ju_peek, 0 };

/* ------------------------------------------------------------------ its presets, made by ear
 * Each in what it means (Hz, ms, -1..1 for the filter's ENV), turned into what a track keeps */
typedef struct {
    const char *name;
    float rate, delay;
    int range;
    float dlfo, pwm;
    int pwmby, pulse, saw;
    float sub, noise;
    int hpf;
    float freq, res, fenv, flfo, key;
    int vcaby;
    float level, a, d, s, rl;
    int chorus;
    float hiss;
    int assign;
    float porta;
    int bend;
    float bendf, modlfo, vel;
} ju_pre;
static const ju_pre PRE[] = {
    /*            rate  dly  rng dlfo pwm  by  pu sa sub  noi hpf freq   res   fenv  flfo key  vca lvl a     d     s     r     ch hiss as porta bnd bf  mod  vel */
    { "INIT",      4,    0,  1,  0,   0.5f, 0, 1, 1, 0,   0,  1,  2400, 0,    0,    0,   1,   0,  0,  5,    1000, 0.7f, 300,  1, 0.2f, 0, 0,   2, 0,   0.3f, 0.3f },     /* (VEL 30%: a hard key a little louder than a soft one, docs/reviews/DECISIONS.md) */
    { "JUNE PAD",  0.6f, 0,  1,  0,   0.4f, 0, 0, 1, 0.3f, 0, 1,  2200, 0.1f, 0.15f, 0.08f, 0.6f, 0, 0, 450, 2500, 0.8f, 1600, 2, 0.2f, 0, 0,   2, 0,   0.3f, 0.2f },
    { "BRASS",     5,    0,  1,  0,   0.5f, 0, 0, 1, 0.2f, 0, 1,  420,  0.15f, 0.55f, 0, 0.7f, 0, 0,  70,   650,  0.6f, 260,  1, 0.2f, 0, 0,   2, 0,   0.3f, 0.4f },
    { "HOOVER",    5.5f, 0,  0,  0,   0.65f, 0, 1, 1, 0.4f, 0, 1, 3200, 0.2f, 0.1f, 0,   0.6f, 0, -3, 5,   1500, 0.8f, 400,  3, 0.2f, 2, 130, 12, 0,  0.4f, 0 },
    { "SUB BASS",  4,    0,  0,  0,   0,    2, 1, 0, 1,   0,  0,  380,  0.25f, 0.4f, 0,   0.3f, 0, 0,  1.5f, 320,  0.35f, 90, 0, 0.2f, 1, 0,   2, 0,   0.3f, 0.5f },
    { "PWM STRINGS", 1.2f, 0, 1, 0,   0.75f, 0, 1, 0, 0,   0,  1,  4200, 0,    0,    0,   0.8f, 0, 0,  320,  2000, 0.9f, 900,  1, 0.2f, 0, 0,   2, 0,   0.3f, 0.15f },
    { "ORGAN",     6,    0,  1,  0,   0,    2, 1, 0, 0.6f, 0, 2,  5200, 0,    0,    0,   1,   1,  0,  2,    1000, 1,    40,   2, 0.15f, 0, 0,  2, 0,   0.3f, 0 },
    { "PLUCK",     4,    0,  1,  0,   0.5f, 2, 1, 1, 0,   0,  1,  300,  0.3f, 0.7f, 0,   0.7f, 0, 0,  1.5f, 260,  0,    260,  1, 0.2f, 0, 0,   2, 0,   0.3f, 0.6f },
    { "LEAD",      5.5f, 650, 1, 0.12f, 0.5f, 0, 0, 1, 0.3f, 0, 1, 1800, 0.35f, 0.3f, 0,   0.8f, 0, 0,  8,    900,  0.7f, 250,  1, 0.2f, 1, 70,  2, 0,   0.4f, 0.3f },
    { "WHISTLE",   5,    400, 1, 0.06f, 0.5f, 0, 0, 0, 0, 0,  1,  259.9f,  1,    0,    0,   1,   1,  -2, 2,    1000, 1,    120,  1, 0.2f, 1, 40,  2, 0,   0.3f, 0 },
    { "WIND",      0.3f, 0,  1,  0,   0.5f, 0, 0, 0, 0,   1,  2,  180,  0.6f, 0.85f, 0.25f, 0, 0, 0,  2200, 4000, 0.2f, 3000, 2, 0.2f, 0, 0,   2, 0,   0.3f, 0 },
    { "CLAV",      4,    0,  1,  0,   0.8f, 2, 1, 0, 0,   0,  3,  1500, 0.2f, 0.5f, 0,   0.8f, 0, 3,  1.5f, 190,  0.15f, 120, 0, 0.2f, 0, 0,  2, 0,   0.3f, 0.7f },
    { "WARM KEYS", 4,    0,  1,  0,   0.3f, 2, 1, 0, 0.3f, 0, 1,  700,  0.1f, 0.35f, 0,  0.6f, 0, 0,  3,    1600, 0.3f, 600,  1, 0.2f, 0, 0,   2, 0,   0.3f, 0.5f },
    { "SWEEP PAD", 0.25f, 0, 1,  0,   0.5f, 0, 1, 1, 0.2f, 0, 1,  900,  0.5f, 0.1f, 0.3f, 0.5f, 0, 0, 900, 3000, 0.8f, 2500, 2, 0.2f, 0, 0,   2, 0,   0.3f, 0 },
    { "UNISON BASS", 4,  0,  0,  0,   0.5f, 0, 0, 1, 0.5f, 0, 0, 520,  0.2f, 0.45f, 0,  0.4f, 0, -2, 1.5f, 400,  0.3f, 120,  0, 0.2f, 2, 0,   2, 0,   0.3f, 0.4f },
};
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))
int ju_preset_n(void) { return NPRE; }
const char *ju_preset_name(int i) { return PRE[(i % NPRE + NPRE) % NPRE].name; }
static float nexp(float x, float lo, float hi) { return clamp01(logf((x < lo ? lo : x) / lo) / logf(hi / lo)); }
void ju_preset(int i, float *v)
{
    const ju_pre *p = &PRE[(i % NPRE + NPRE) % NPRE];
    v[JU_LRATE] = nexp(p->rate, JU_RATE_LO, JU_RATE_HI), v[JU_LDELAY] = clamp01(p->delay / JU_DELAY_HI);
    v[JU_RANGE] = (float)p->range, v[JU_DLFO] = p->dlfo, v[JU_PWM] = p->pwm, v[JU_PWMBY] = (float)p->pwmby;
    v[JU_PULSE] = (float)p->pulse, v[JU_SAW] = (float)p->saw, v[JU_SUB] = p->sub, v[JU_NOISE] = p->noise, v[JU_HPF] = (float)p->hpf;
    v[JU_FREQ] = nexp(p->freq, JU_FREQ_LO, JU_FREQ_HI), v[JU_RES] = p->res, v[JU_FENV] = clamp01((p->fenv + 1) * 0.5f);
    v[JU_FLFO] = p->flfo, v[JU_KEY] = p->key, v[JU_VCABY] = (float)p->vcaby, v[JU_LEVEL] = clamp01((p->level + JU_LEVEL_DB) / (2 * JU_LEVEL_DB));
    v[JU_A] = nexp(p->a, JU_A_LO, JU_A_HI), v[JU_D] = nexp(p->d, JU_A_LO, JU_DR_HI), v[JU_S] = p->s, v[JU_R] = nexp(p->rl, JU_A_LO, JU_DR_HI);
    v[JU_CHORUS] = (float)p->chorus, v[JU_HISS] = p->hiss, v[JU_ASSIGN] = (float)p->assign;
    v[JU_PORTA] = p->porta > 0 ? (nexp(p->porta, JU_PORTA_LO, JU_PORTA_HI) < 0.01f ? 0.01f : nexp(p->porta, JU_PORTA_LO, JU_PORTA_HI)) : 0;
    v[JU_BEND] = (float)p->bend, v[JU_BENDF] = p->bendf, v[JU_MODLFO] = p->modlfo, v[JU_VEL] = p->vel;
    v[JU_FSTEP] = 0;                                    /* (FILTER STEPS: OFF in every preset of its own) */
}
