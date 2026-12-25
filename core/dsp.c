/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The sound, phase 1. TEMPORARY: a very basic subtractive synth and a very basic sampler, there so that the
 * instrument can be played while its real devices are designed. Both sit behind the calls in core.h (d_*), read
 * their values from the parameter tables in devices.c, and take a step's locks as a voice's own copy of a value. */
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badrec.h"
#include "core.h"
#include "glide.h"
#include "tone.h"
#include "elasti.h"
#include "device.h"

#define NSV 8                   /* synth voices a track */
#define NMV 12                  /* sampler voices a track */
#define PI 3.14159265358979f
#define MAXN 64

static uint32_t g_rng = 22222;
static float frand(void)        /* -1..1 */
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return (float)(int32_t)g_rng / 2147483648.0f;
}

static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }
static float env_coef(float ms) { return 1.0f - expf(-3.0f / (ms * 0.001f * FD_SR)); }

/* ------------------------------------------------------------------ the synth */
typedef struct {
    int on, gate, pitch, fstage, astage;
    uint32_t age, mask;
    float vel, ph1, ph2, phs, freq, target, fenv, aenv, ic1, ic2, cut_live;
    float ic3, ic4, lph, lsh;                           /* SPREAD's right side through a filter of its own; EACH KEY's LFO, from the key going down */
    float lv[SY_NP];
    int fade;                                           /* a voice taken for a new note: the frames left of its fade, 0 none (DEVICES-PLAN 7.5) */
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    uint32_t hid;                                       /* its note's number (core.h, md_nid); 0 once it has slid to another */
} syn_voice;
#define TAKE_FADE 132                   /* 3 ms: a voice taken for a new note fades out over this beside it, so its end is no click */

typedef struct {
    syn_voice v[NSV + 1];                               /* (the last: the voice taken last, fading out) */
    float lfo_ph, lfo, sh, last_freq;
    uint32_t age;
} syn_t;

/* ------------------------------------------------------------------ the sampler */
typedef fd_samp sample_t;                               /* (core.h: d its frames, r the right channel's or 0, n how many, own: the sampler's to let go) */

typedef struct {
    int on, gate, slot, pitch, stage, start, end, rev, mode;
    int loop, ls, le, xf, xa, xb, round, ftype;         /* its loop: on, its two ends in frames, how many frames the seam is faded over, whether there
                                                           is sound to fade with before its start and after its end; has it been round yet; its filter's kind */
    uint32_t age;
    double pos, inc;
    float env, ca, cd, lp1, lp2, lpc, vel, gl, gr;
    float lp1r, lp2r, shvr;                             /* a sound of two channels: the right's own filter, and the frame 8-BIT holds of it */
    float sus, cs, cr, fg, fk;                          /* held (CLASSIC): the level it settles at and how fast, how fast it falls when let go; the filter's two numbers */
    float fo;                                           /* played out (1-SHOT): how many frames of what comes out its end is faded over; 0: none */
    /* What it was last set from (docs/M0-AUDIT.md 77): its sound's values, with the ones its step locked (a bit each
     * in mask) kept at what the step said. A value turned while it sounds is taken at the next stretch; its level
     * and its place between the sides are come to over a few milliseconds (velt, glt, grt), not stepped to */
    uint32_t mask;
    float p[SM_NP], hit, velt, glt, grt;
    uint32_t mm;                                        /* what its note's own sources add to its values (docs/M0-AUDIT.md 80): a bit a value, and how much */
    float mo[SM_NP];
    double key;                                         /* how far the note it was played at moves its pitch: 1 on a kit's pad */
    /* its effect, its LFO and its pitch envelope (docs/M0-AUDIT.md 79) */
    int fx;                                             /* the kind (SFX_*), kept inside what there is */
    long t;                                             /* frames since the note began */
    double life;                                        /* played out with the LOOP effect: frames it has left; 0: it ends where its sound does */
    double gb[2], gx[2];                                /* STRETCH: where each of its two grains began reading; how far the bend has moved it since (794) */
    float gph, glen;                                    /* .. how far through the first grain is (the second is half a grain on), and a grain's frames */
    float pun, punc;                                    /* PUNCH: how much louder it is now, and what is left of that a frame later */
    float shc, shr, shv, shq;                           /* 8-BIT: its clock, the clock's step, the frame it holds, and how many levels a side */
    float fph, fdp;                                     /* FM, RING MOD, SUB OSC: its oscillator's place in its turn, and the step */
    float fol, nlp, nlc;                                /* SUB OSC, NOISE: how loud the sound is now; the noise's filter and how far it lets through */
    float lph, lrnd;                                    /* the LFO: its place in its turn, and the level RANDOM holds */
    float lfv;                                          /* where it stood over the last stretch, -1..1 (d_now_view shows what it moves) */
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
} smp_voice;

typedef struct { smp_voice v[NMV]; uint32_t age; } smp_t;

static smp_t SMP[FD_NT];
static sample_t SAM[FD_NT][FD_NSLOT];
static sample_t BUILT[FD_NBUILTIN];
static float g_meter[FD_NT + 1], g_gl[FD_NT], g_gr[FD_NT];
/* the master's limiter (docs/DEVICES-PLAN.md 7.5): its gain now, and the least it was lately, for the meter */
static float g_lim = 1.0f, g_limshow = 1.0f;
static uint64_t g_miss[FD_NT];                          /* a bit a place: its sound could not be found, a starter sound stands in */
uint32_t d_missing(int t)                               /* a bit a pad: a pad whose further layer lacks its sound is marked as one that lacks its own */
{
    uint32_t m = (uint32_t)g_miss[t &= FD_NT - 1];
    int s;
    for (s = FD_NPAD; s < FD_NSLOT && g_miss[t] >> FD_NPAD; s++)
        if ((g_miss[t] >> s & 1u) && m_slot_pad(&P.t[t], s) >= 0)
            m |= 1u << m_slot_pad(&P.t[t], s);
    return m;
}
int d_slot_missing(int t, int slot) { return (int)(g_miss[t & (FD_NT - 1)] >> (slot & (FD_NSLOT - 1)) & 1u); }
void d_sample_missing(int t, int slot, int on) { g_miss[t] = on ? g_miss[t] | (uint64_t)1 << (slot & (FD_NSLOT - 1)) : g_miss[t] & ~((uint64_t)1 << (slot & (FD_NSLOT - 1))); }
static int g_click, g_click_acc, g_voices;
static float g_scope[FD_NT + 1][FD_SCOPE];
static int g_sw;

const char *const FD_BUILTIN_NAME[FD_NBUILTIN] = { "KICK", "SNARE", "HAT", "OPEN HAT", "CLAP", "RIM", "TOM LO",
                                                   "TOM MID", "TOM HI", "COWBELL", "CRASH", "RIDE", "SHAKER", "CLAVE",
                                                   "KICK LONG", "SNAP", "KEYS" };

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

static float osc(int wave, float t, float dt, float pw)
{
    switch (wave) {
    case 0: return 2 * t - 1 - blep(t, dt);
    case 1: {
        float t2 = t + 1 - pw;
        if (t2 >= 1)
            t2 -= 1;
        return (t < pw ? 1.0f : -1.0f) + blep(t, dt) - blep(t2, dt);
    }
    case 2: return 4 * fabsf(t - 0.5f) - 1;
    default: return sinf(2 * PI * t);
    }
}

#define SP(i) ((v->mask >> (i)) & 1u ? v->lv[i] : base[i])

/* The sub synth, an instrument written to the device interface (device.h): its state is its eight voices and its
 * LFO, handed to it with its values. */
static int syn_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    syn_t *s = state;
    const float *base = x->v;
    const float lrate = expmap(0.05f, 30, base[SY_LRATE]);
    const int lwave = (int)base[SY_LWAVE];
    float lfo;
    int k, i, live = 0;
    /* the LFO, one for the device, a value a block of n frames */
    s->lfo_ph += lrate * (float)n / FD_SR;
    if (s->lfo_ph >= 1) {
        s->lfo_ph -= 1;
        s->sh = frand();
    }
    lfo = lwave == 0 ? sinf(2 * PI * s->lfo_ph) : lwave == 1 ? 4 * fabsf(s->lfo_ph - 0.5f) - 1
          : lwave == 2 ? (s->lfo_ph < 0.5f ? 1.0f : -1.0f) : s->sh;
    s->lfo = lfo;
    const float tm0 = exp2f(md_st[0] / 12), tmd = (exp2f(md_st[1] / 12) - tm0) / (float)n;     /* the bend, from this stretch's first frame to its last (1 and 0 with none: 794) */
    for (k = 0; k <= NSV; k++) {                        /* (and the one fading out) */
        syn_voice *v = &s->v[k];
        const float bm0 = v->ch ? exp2f(md_b0(v->ch) / 12) : tm0, bmd = v->ch ? (exp2f(md_b1(v->ch) / 12) - bm0) / (float)n : tmd;     /* (and its note's own: 807) */
        float fa, fd, fs, fr, aa, ad, as, ar, cut, res, g, kq, a1, a2, a3, amp, mix, sub, noise, det, pw, glide, pitchmod, spread, gl1 = 1, gr1 = 1, gl2 = 1, gr2 = 1;
        int w1, w2, oct2;
        if (!v->on)
            continue;
        live++;
        w1 = (int)SP(SY_WAVE1), w2 = (int)SP(SY_WAVE2), oct2 = (int)SP(SY_OCT2);
        det = powf(2.0f, SP(SY_DETUNE) * 50.0f / 1200.0f);
        mix = SP(SY_MIX), sub = SP(SY_SUB), noise = SP(SY_NOISE);
        pw = 0.05f + 0.9f * SP(SY_PW);
        fa = env_coef(expmap(1, 8000, SP(SY_FA))), fd = env_coef(expmap(1, 8000, SP(SY_FD)));
        fs = SP(SY_FS), fr = env_coef(expmap(1, 8000, SP(SY_FR)));
        aa = env_coef(expmap(1, 8000, SP(SY_AA))), ad = env_coef(expmap(1, 8000, SP(SY_AD)));
        as = SP(SY_AS), ar = env_coef(expmap(1, 8000, SP(SY_AR)));
        glide = SP(SY_GLIDE) > 0.001f ? env_coef(expmap(1, 1000, SP(SY_GLIDE))) : 1.0f;
        if (SP(SY_EACH) >= 0.5f) {                      /* EACH KEY: this key's own LFO, begun when it went down */
            v->lph += lrate * (float)n / FD_SR;
            if (v->lph >= 1)
                v->lph -= 1, v->lsh = frand();
            lfo = lwave == 0 ? sinf(2 * PI * v->lph) : lwave == 1 ? 4 * fabsf(v->lph - 0.5f) - 1 : lwave == 2 ? (v->lph < 0.5f ? 1.0f : -1.0f) : v->lsh;
        } else
            lfo = s->lfo;
        pitchmod = powf(2.0f, lfo * SP(SY_LPITCH) * SP(SY_LPITCH) * 1.0f);
        {
            const float oct = (SP(SY_ENV) * 2 - 1) * v->fenv * 7.0f + SP(SY_KEY) * (float)(v->pitch - 60) / 12.0f
                              + lfo * SP(SY_LCUT) * 3.0f;
            cut = expmap(30, 18000, SP(SY_CUT)) * powf(2.0f, oct);
            cut = cut < 20 ? 20 : cut > 18000 ? 18000 : cut;
            v->cut_live = logf(cut / 30.0f) / logf(600.0f);
        }
        res = SP(SY_RES);
        g = tanf(PI * cut / FD_SR);
        kq = res <= 0.9f ? 2.0f - 1.94f * res : 0.254f - (res - 0.9f) * 2.9f;     /* RESO's last tenth: past the mark the filter rings by itself at its cutoff (held at a level of its own below) */
        spread = SP(SY_SPREAD);
        a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
        amp = SP(SY_LEVEL) * SP(SY_LEVEL) * (1 - SP(SY_VEL) + SP(SY_VEL) * v->vel) * 0.5f;
        if (spread > 0.001f) {                          /* SPREAD: the first oscillator to the left, the second to the right; the sub and the noise in the middle */
            gl1 = cosf((0.5f - spread * 0.5f) * PI * 0.5f) * 1.41421356f, gr1 = sinf((0.5f - spread * 0.5f) * PI * 0.5f) * 1.41421356f;
            gl2 = gr1, gr2 = gl1;
        }
        float bm = bm0;
        for (i = 0; i < n; i++, bm += bmd) {
            float f, dt, x, v1, v2, v3, o1, o2, xr = 0;
            v->freq += (v->target - v->freq) * glide;
            f = v->freq * pitchmod * bm;
            dt = f / FD_SR;
            v->ph1 += dt;
            if (v->ph1 >= 1) v->ph1 -= 1;
            o1 = osc(w1, v->ph1, dt, pw) * (1 - mix);
            {
                const float dt2 = dt * det * (oct2 >= 0 ? (float)(1 << oct2) : 1.0f / (float)(1 << -oct2));
                v->ph2 += dt2;
                if (v->ph2 >= 1) v->ph2 -= 1;
                o2 = osc(w2, v->ph2, dt2, pw) * mix;
            }
            x = o1 + o2;
            if (sub > 0) {
                v->phs += dt * 0.5f;
                if (v->phs >= 1) v->phs -= 1;
                x += (v->phs < 0.5f ? 1.0f : -1.0f) * sub;
            }
            if (noise > 0)
                x += frand() * noise;
            if (spread > 0.001f)                        /* (the two sides: the middle as it is, each oscillator to its side) */
                xr = x + o1 * (gr1 - 1) + o2 * (gr2 - 1), x += o1 * (gl1 - 1) + o2 * (gl2 - 1);
            /* the envelopes */
            if (v->fstage == 0) { v->fenv += (1.2f - v->fenv) * fa; if (v->fenv >= 1) v->fenv = 1, v->fstage = 1; }
            else if (v->fstage == 1) v->fenv += (fs - v->fenv) * fd;
            else v->fenv += (0 - v->fenv) * fr;
            if (v->astage == 0) { v->aenv += (1.2f - v->aenv) * aa; if (v->aenv >= 1) v->aenv = 1, v->astage = 1; }
            else if (v->astage == 1) v->aenv += (as - v->aenv) * ad;
            else v->aenv += (0 - v->aenv) * ar;
            /* the filter: a state variable low pass */
            v3 = x - v->ic2;
            v1 = a1 * v->ic1 + a2 * v3;
            v2 = v->ic2 + a2 * v->ic1 + a3 * v3;
            v->ic1 = 2 * v1 - v->ic1;
            v->ic2 = 2 * v2 - v->ic2;
            if (spread > 0.001f) {                      /* the right side through its own filter */
                float b1 = a1, b2 = a2, b3 = a3, w3, w1, w2;
                if (res > 0.9f) {
                    const float kr = kq + 0.05f * v->ic3 * v->ic3;
                    b1 = 1.0f / (1.0f + g * (g + kr)), b2 = g * b1, b3 = g * b2;
                }
                w3 = xr - v->ic4, w1 = b1 * v->ic3 + b2 * w3, w2 = v->ic4 + b2 * v->ic3 + b3 * w3;
                v->ic3 = 2 * w1 - v->ic3, v->ic4 = 2 * w2 - v->ic4;
                xr = w2 * v->aenv * amp;
            }
            if (res > 0.9f) {                           /* ringing: the more it swings the more it is damped, so it rings on at a level of its own */
                const float kr = kq + 0.05f * v->ic1 * v->ic1;
                a1 = 1.0f / (1.0f + g * (g + kr)), a2 = g * a1, a3 = g * a2;
            }
            x = v2 * v->aenv * amp;
            if (spread <= 0.001f)
                xr = x;
            if (v->fade) {                              /* taken: down to nothing over TAKE_FADE, then silent */
                const float fg = v->fade > 0 ? (float)v->fade-- / TAKE_FADE : 0.0f;
                x *= fg, xr *= fg, v->fade = v->fade ? v->fade : -1;
            }
            l[i] += x;
            r[i] += xr;
        }
        if (v->fade < 0)
            v->on = 0, v->fade = 0;
        if (v->astage == 2 && v->aenv < 0.0004f)
            v->on = 0;
        if (!(v->ic1 == v->ic1) || fabsf(v->ic1) > 100.0f)          /* a filter gone wrong: silence, never a bang */
            v->ic1 = v->ic2 = 0, v->on = 0;
    }
    return live;
}

static void syn_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    syn_t *s = state;
    syn_voice *v = 0;
    const int pitch = q->pitch, vel = q->vel, slide = q->slide;
    const float f = 440.0f * powf(2.0f, (float)(pitch - 69) / 12.0f);
    int k, i;
    if (slide) {                                        /* a slide: the newest voice bends to the note, no new attack */
        for (k = 0; k < NSV; k++)
            if (s->v[k].on && s->v[k].astage < 2 && (!v || s->v[k].age > v->age))
                v = &s->v[k];
        if (v) {
            v->target = f, v->pitch = pitch, v->gate = 1, v->ch = (uint8_t)q->chan, v->hid = 0;
            if (x->v[SY_GLIDE] < 0.3f && !((v->mask >> SY_GLIDE) & 1u))
                v->mask |= 1u << SY_GLIDE, v->lv[SY_GLIDE] = 0.6f;
            s->last_freq = f;
            return;
        }
    }
    for (k = 0; k < NSV && !v; k++)
        if (!s->v[k].on)
            v = &s->v[k];
    if (!v) {
        for (k = 0; k < NSV; k++)
            if (s->v[k].astage == 2 && (!v || s->v[k].age < v->age))
                v = &s->v[k];
    }
    if (!v)
        for (v = &s->v[0], k = 1; k < NSV; k++)
            if (s->v[k].age < v->age)
                v = &s->v[k];
    if (v->on && v->aenv > 0.0005f)                     /* still sounding: it fades out beside the new note, not cut */
        s->v[NSV] = *v, s->v[NSV].fade = TAKE_FADE;
    memset(v, 0, sizeof *v);
    v->on = 1, v->gate = 1, v->pitch = pitch, v->vel = (float)vel / 127.0f, v->age = ++s->age, v->ch = (uint8_t)q->chan, v->hid = md_nid;
    v->target = f;
    v->freq = x->v[SY_GLIDE] > 0.001f && s->last_freq > 0 ? s->last_freq : f;
    v->ph2 = 0.37f;
    s->last_freq = f;
    v->mask = q->lockmask & ((1u << SY_NP) - 1);        /* the step's locks on it: this note's own values */
    for (i = 0; i < SY_NP && v->mask; i++)
        if ((v->mask >> i) & 1u)
            v->lv[i] = q->lockv[i];
}

static void syn_off(void *state, const fd_inctx *x, int pitch)
{
    syn_t *s = state;
    int k;
    (void)x;
    for (k = 0; k < NSV; k++)
        if (s->v[k].on && s->v[k].gate && s->v[k].pitch == pitch)
            s->v[k].gate = 0, s->v[k].astage = 2, s->v[k].fstage = 2;
}
static void syn_all_off(void *state)
{
    syn_t *s = state;
    int k;
    for (k = 0; k < NSV; k++)
        if (s->v[k].on)
            s->v[k].gate = 0, s->v[k].astage = 2, s->v[k].fstage = 2;
}
/* a step that holds locks and no note: the sounding voices take the values */
static void syn_lock(void *state, uint32_t mask, const float *lv)
{
    syn_t *s = state;
    int k, i;
    for (i = 0; i < SY_NP; i++)
        if ((mask >> i) & 1u)
            for (k = 0; k < NSV; k++)
                if (s->v[k].on && md_lk(s->v[k].pitch, s->v[k].ch, s->v[k].hid)) {
                    if (md_free(lv[i])) s->v[k].mask &= ~(1u << i);
                    else s->v[k].mask |= 1u << i, s->v[k].lv[i] = lv[i];
                }
}
static int syn_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const syn_t *s = state;
    const syn_voice *best = 0;
    int k;
    for (k = 0; k < NSV; k++)
        if (s->v[k].on && (!best || s->v[k].age > best->age))
            best = &s->v[k];
    if (what == 0) {                                    /* a value as the newest voice has it; *out comes in holding its id */
        const int id = (int)*out;
        if (id < 0 || id >= SY_NP)
            return 0;
        if (!best)
            *out = x->v[id];
        else if (id == SY_CUT)
            *out = best->cut_live < 0 ? 0 : best->cut_live > 1 ? 1 : best->cut_live;
        else
            *out = (best->mask >> id) & 1u ? best->lv[id] : x->v[id];
        return 1;
    }
    if (what == 5) {
        *out = s->lfo_ph;
        return 1;
    }
    if (what >= 3)
        return what == 3 ? SY_CUT : -1;
    if (!best)
        return -1;
    *out = what == 2 ? best->aenv : best->fenv;
    return what == 2 ? best->astage : best->fstage;
}
static const fd_inclass C_SUB = { DT_SUB, sizeof(syn_t), syn_on, syn_off, syn_all_off, syn_run, syn_lock, syn_peek, 0 };
extern const fd_inclass E_FM, E_PLUCK, E_MULTI, E_TONE, E_ELASTI, E_JUNE, E_QUARTET, E_WAVES, E_STRUM, E_EVIL, E_BRACKISH, E_BADREC;
/* a note struck at that key still sounds, its key held, and it has not died away (d_held) */
#define QUIET_ENV 0.001f        /* an envelope under this has died away: -60 dB */
int fm_held(const void *state, int key), mu_held(const void *state, int key), ju_held(const void *state, int key), qt_held(const void *state, int key), wv_held(const void *state, int key), ev_held(const void *state, int key), tn_held(const void *state, int key);
void bk_bind(void *state, int t);
void bk_unbind(void *state);
void bk_forget(void);
void bk_fresh(void);
void ev_bind(void *state, int t);
void ev_unbind(void *state);
void ev_forget(void);
void st_bind(void *state, int t);
void st_unbind(void *state);
void st_forget(void);
void qt_bind(void *state, int t);
void wv_bind(void *state, int t);
void wv_unbind(void *state);
void wv_forget(void);
void ju_bind(void *state, int t);
void mu_bind(void *state, int t);
void mu_unbind(void *state);
void mu_tick(void);

/* ------------------------------------------------------------------ a track's instrument
 * A synth track holds one instrument, and its state is that device's own: it is found by the device's id, so another
 * instrument put on the track is another state, taken from memory made ready by another thread (pool.c). Until it has
 * come the track is silent. The Drum Rack, the sampler and the loop player are the engine's own and are not here. */
typedef struct { uint32_t id; const fd_inclass *cls; void *st; } in_at;
static in_at PLT[FD_NT];
static int g_said[FD_NT];                               /* how many voices each one said were sounding, as it last rendered; at least one from a note's start */
/* a kit's pads' instruments from outside, a place each (below, xp) */
static in_at XPT[FD_NT][FD_NSLOT];
static uint8_t XPN[FD_NT][FD_NSLOT];                    /* one more than the pitch it was last struck at, while that note is held; 0: none */
static float XPG[FD_NT][FD_NSLOT];                      /* its share of the last hit (a layer's, docs/M0-AUDIT.md 82): how loud it is heard */
static in_at *xp(int t, int s);
static const fd_inclass *class_of(const fd_track *k) { return k->type != TY_SYNTH ? 0 : k->engine >= EN_N ? r_inclass(k->engine) : k->engine == EN_FM ? &E_FM : k->engine == EN_PLUCK ? &E_PLUCK : k->engine == EN_TONE ? &E_TONE : k->engine == EN_ELASTI ? &E_ELASTI : k->engine == EN_JUNE ? &E_JUNE : k->engine == EN_QUARTET ? &E_QUARTET : k->engine == EN_WAVES ? &E_WAVES : k->engine == EN_STRUM ? &E_STRUM : k->engine == EN_EVIL ? &E_EVIL : k->engine == EN_BRACKISH ? &E_BRACKISH : k->engine == EN_BADREC ? &E_BADREC : k->engine == EN_MULTI || k->engine == EN_ZONES ? &E_MULTI : &C_SUB; }
void (*d_drop_hook)(const fd_inclass *c, void *state);
/* An analog synth's output passes a capacitor, which lets no steady offset through. JUNE's, QUARTET's and WAVES'
 * pulses of any width but a half and STRUM's soft pick leave one, as the real things' would before it (review A6):
 * a high-pass at 5 Hz on what each of those instruments makes, a track's own. Its state: the last in and out, left
 * and right */
static float g_dc[FD_NT][4];
static int dc_wanted(int engine) { return engine != EN_JUNE; }        /* every instrument (7.5); JUNE takes its own out, as 7.6 has it */
/* An instrument's level out (docs/DEVICES-PLAN.md 7.5): six notes at velocity 127, at its defaults, peak near -6.5 dB, so
 * a few tracks together leave the master room. Measured on each; those already there are left as they were */
static float out_trim(int engine)
{
    switch (engine) {
    case EN_SUB: return 0.596f;         /* -4.5 dB: six notes were -2.0 */
    case EN_FM: return 0.376f;          /* -8.5 dB: six notes were +1.9 */
    case EN_PLUCK: return 0.708f;       /* -3.0 dB: six notes were -3.4 */
    case EN_TONE: return 0.398f;        /* -8.0 dB: six notes were +1.6 */
    case EN_EVIL: return 0.923f;        /* -0.7 dB: six notes were -5.9 */
    case EN_QUARTET: return 1.585f;     /* +4.0 dB: one voice for all its keys, it was -19.3 */
    case EN_STRUM: return 3.126f;       /* +9.9 dB: six notes were -16.4, the quietest instrument by far (docs/M0-AUDIT.md 173) */
    case EN_BRACKISH: return 0.841f;    /* -1.5 dB: six notes were -5.0 */
    default: return 1.0f;
    }
}
#define RD_BETA 7.0
#define LIM_T 0.891f                    /* -1 dB: where the master's limiter begins */
#define LIM_LA FD_OUT_LATE               /* the limiter looks 1.45 ms ahead: the way out is that late, and a peak is turned down before it gets there */
static float g_lal[LIM_LA], g_lar[LIM_LA], g_lahold = 1.0f;
static int g_laat, g_lacount;
#define LIM_ATT 0.044f                  /* about half a millisecond to turn down */
#define LIM_REL 0.00019f                /* about 120 ms to let go */
static float lim_knee(float x)          /* past -1 dB, bent softly toward 0 dB: never over it, and no corner */
{
    const float ax = fabsf(x), k = 1.0f - LIM_T;
    if (ax <= LIM_T)
        return x;
    return (x < 0 ? -1.0f : 1.0f) * (LIM_T + k * tanhf((ax - LIM_T) / k));
}
static void dc_block(float *z, float *l, float *r, int n)
{
    const float R = 1.0f - 2.0f * PI * 5.0f / FD_SR;
    int i;
    for (i = 0; i < n; i++) {
        const float yl = l[i] - z[0] + R * z[1], yr = r[i] - z[2] + R * z[3];
        z[0] = l[i], z[2] = r[i];
        z[1] = fabsf(yl) < 1e-15f ? 0 : yl, z[3] = fabsf(yr) < 1e-15f ? 0 : yr;
        l[i] = z[1], r[i] = z[3];
    }
}
static void hand_none(int t);
static in_at *inst(int t)
{
    const fd_track *k = &P.t[t];
    const fd_inclass *c = class_of(k);
    in_at *q = &PLT[t];
    if (q->cls == c && q->id == k->id_src && (q->st || !c))
        return q;
    if (q->st && (q->cls != c || q->id != k->id_src)) { /* another device now: the one before gives its state back */
        if (q->cls == &E_MULTI)
            mu_unbind(q->st);                           /* (the rings its voices read the disk through are let go) */
        if (q->cls == &E_ELASTI)
            el_unbind(q->st);
        if (q->cls == &E_WAVES)
            wv_unbind(q->st);                           /* (the tables made of its sounds are put by with it) */
        if (q->cls == &E_STRUM)
            st_unbind(q->st);                           /* (its picture no longer reads it) */
        if (q->cls == &E_EVIL)
            ev_unbind(q->st);
        if (q->cls == &E_BRACKISH)
            bk_unbind(q->st);
        if (q->cls == &E_BADREC)
            rx_unbind(q->st);
        if (d_drop_hook)
            d_drop_hook(q->cls, q->st);
        d_trash(q->st), q->st = 0;
    }
    q->cls = c, q->id = k->id_src;
    hand_none(t);                                       /* (what the notes of the one before had of their own is no value of this one: 811) */
    memset(g_dc[t], 0, sizeof g_dc[t]);                 /* (a new device begins with no offset of the one before held in its blocker) */
    if (c && !q->st)
        q->st = pool_take(pool_of(c->state_size));
    if (c == &E_MULTI && q->st)
        mu_bind(q->st, t);                              /* which track's instrument it plays: MULTI's recordings are the track's, not the state's */
    if (c == &E_ELASTI && q->st)
        el_bind(q->st, t);                              /* .. and whose sound an ELASTICAT reads */
    if (c == &E_JUNE && q->st)
        ju_bind(q->st, t);                              /* .. and whose hand a JUNE reads (docs/DEVICES-PLAN.md 5.1) */
    if (c == &E_QUARTET && q->st)
        qt_bind(q->st, t);                              /* .. and a QUARTET's (its KEYS PRESS, docs/DEVICES-PLAN.md 5.2) */
    if (c == &E_WAVES && q->st)
        wv_bind(q->st, t);                              /* .. and a WAVES': its hand, and its sounds made tables (docs/DEVICES-PLAN.md 5.3) */
    if (c == &E_STRUM && q->st)
        st_bind(q->st, t);                              /* .. and a STRUM's: its pressure and its edited shapes (docs/DEVICES-PLAN.md 5.4) */
    if (c == &E_EVIL && q->st)
        ev_bind(q->st, t);                              /* .. and an EVIL GENIUS's: its own shapes, its picture (docs/DEVICES-PLAN.md 5.5) */
    if (c == &E_BRACKISH && q->st)
        bk_bind(q->st, t);                              /* .. and a BRACKISH's: its seed, its tanks' notes, its pressure (docs/M0-AUDIT.md 751) */
    if (c == &E_BADREC && q->st)
        rx_bind(q->st, t);                              /* .. and a BAD RECEPTION's: which track is itself, its universe, its key (docs/M0-AUDIT.md 808) */
    return q;
}
int d_plan(void)
{
    int t, waiting = 0;
    for (t = 0; t < FD_NT; t++) {
        const in_at *q = inst(t);
        int sl;
        waiting |= q->cls && !q->st;
        for (sl = 0; sl < FD_NSLOT; sl++) {             /* (a kit's pads' instruments from outside) */
            const in_at *x = xp(t, sl);
            waiting |= x->cls && !x->st;
        }
    }
    return waiting;
}
int d_states(void)                                      /* how many instruments hold state now */
{
    int t, n = 0;
    for (t = 0; t < FD_NT; t++) {
        int sl;
        n += PLT[t].st != 0;
        for (sl = 0; sl < FD_NSLOT; sl++)
            n += XPT[t][sl].st != 0;
    }
    return n;
}
int d_waiting(void)                                     /* 1: an instrument's memory has not come yet. Only looks: any thread may ask */
{
    int t, w = 0;
    for (t = 0; t < FD_NT; t++) {
        int sl;
        w |= PLT[t].cls && !PLT[t].st;
        for (sl = 0; sl < FD_NSLOT; sl++)
            w |= XPT[t][sl].cls && !XPT[t][sl].st;
    }
    return w;
}
static const float REST[FD_NEACH];                      /* (each note's own bend and pressure, of an instrument that is not given them) */
static int keeps(int t) { return P.t[t].engine < EN_N && P.t[t].engine != EN_BADREC && P.t[t].engine != EN_BRACKISH; }     /* (one that can tell one note's lock from another's; the others have one set of values) */
static fd_inctx ctx_of(int t)
{
    static float NB[FD_NT][FD_NEACH], NP[FD_NT][FD_NEACH];
    static float G[FD_NT][FD_NSYNV];                    /* a synth's values where the track's modulators have them now (docs/DEVICES-PLAN.md 1.2) */
    fd_inctx x = { FD_SR, P.bpm, 0, P.t[t].synth, { 0, 0 }, q_song_tick() >= 0, md_expr(t, XS_PRESS), 0, REST, REST };
    x.beats = x.playing ? x_beats() : 0;
    if (r_eachin(P.t[t].engine)) {                      /* (807) */
        x.bend = md_each_row(t, NB[t], NP[t]), x.nbend = NB[t], x.npress = NP[t];
        if (!r_shapein(P.t[t].engine))                  /* (a shaped note is at place 0 there: 809) */
            x.press = fmaxf(x.press, z_shape_top(t));
    } else if (P.t[t].engine >= EN_N)                   /* one that knows only the track's: pressed as hard as the hardest of its notes */
        x.press = fmaxf(x.press, z_each_top(t));
    memcpy(G[t], P.t[t].synth, sizeof G[t]);
    if (md_mod(t, P.t[t].id_src, G[t], FD_NSYNV) | md_hand_add(t, P.t[t].id_src, G[t], FD_NSYNV, keeps(t) ? md_expr(t, XS_PRESS) : -1))
        x.v = G[t];
    return x;
}
static fd_lock TLK[FD_NT][FD_NAL];                      /* the timeline's lanes of its devices this block (d_lanes_tl), as locks */
static uint8_t TLN[FD_NT];
int d_tl_base(int t, uint32_t inst, float *v, int np)
{
    int i, any = 0;
    for (i = 0; i < TLN[t]; i++)
        if (TLK[t][i].inst == inst && TLK[t][i].param < np)
            v[TLK[t][i].param] = TLK[t][i].v, any = 1;
    return any;
}
/* a step's locks on one device: a bit a value, and what each is locked at */
static uint32_t locks_of(int t, const fd_clip *c, int step, uint32_t id, float *lv, uint32_t w[FD_NINSTV / 32])
{
    fd_lock ek[FD_NL];
    const int en = d_locks_now(t, c, step, ek);  /* (the step's own, and what the lanes that play by themselves hold here) */
    int i;
    memset(w, 0, sizeof(uint32_t) * (FD_NINSTV / 32));
    for (i = 0; i < en; i++)
        if (ek[i].inst == id && ek[i].param < FD_NINSTV)
            w[ek[i].param >> 5] |= 1u << (ek[i].param & 31), lv[ek[i].param] = ek[i].v;
    return w[0];                                        /* the first 32 as one word; all of them are in w */
}
/* ---- what is played (core.h, d_now_note): sixteen devices a track, the one longest unheard given up for another */
#define NOW_N 16
#define NOW_E 24
typedef struct { uint32_t inst; uint8_t n, par[NOW_E], off[NOW_E]; float v[NOW_E]; } now_rec;
static now_rec NOWT[FD_NT][NOW_N];
static uint8_t g_nowat[FD_NT];
static void now_put(now_rec *r, int par, int off, float v)
{
    int i;
    for (i = 0; i < r->n; i++)
        if (r->par[i] == par) {
            if (!off || r->off[i])                      /* a lock stands over what a source adds */
                r->off[i] = (uint8_t)off, r->v[i] = v;
            return;
        }
    if (r->n < NOW_E)
        r->par[r->n] = (uint8_t)par, r->off[r->n] = (uint8_t)off, r->v[r->n] = v, r->n++;
}
void d_now_note(int t, uint32_t inst, const fd_clip *c, int step, const float *add, int np, int merge)
{
    now_rec *r = 0;
    fd_lock ek[FD_NL];
    const int en = d_locks_now(t &= FD_NT - 1, c, step, ek);
    int i;
    for (i = 0; i < NOW_N && !r; i++)
        if (NOWT[t][i].inst == inst)
            r = &NOWT[t][i];
    if (!r) {                                           /* (a note that moves nothing takes no place from one that does) */
        int any = 0;
        for (i = 0; i < en && !any; i++)
            any = ek[i].inst == inst;
        for (i = 0; add && i < np && !any; i++)
            any = add[i] != 0;
        if (!any)
            return;
        r = &NOWT[t][g_nowat[t]++ % NOW_N], r->inst = inst, r->n = 0;
    }
    if (!merge)
        r->n = 0;
    for (i = 0; i < en; i++)
        if (ek[i].inst == inst && ek[i].param < FD_NINSTV)
            now_put(r, ek[i].param, 0, ek[i].v);
    for (i = 0; add && i < np; i++)
        if (add[i] != 0)
            now_put(r, i, 1, add[i]);
}
int d_now_view(int t, uint32_t *out)
{
    const fd_track *tr = &P.t[t &= FD_NT - 1];
    int n = 0, i, k;
#define NOW_W(id, par, val) do { const float f_ = (val); if (n < (FD_NOWV - 1) / 3) { out[1 + 3 * n] = (id), out[2 + 3 * n] = (uint32_t)(par); memcpy(&out[3 + 3 * n], &f_, 4); n++; } } while (0)
    for (i = 0; i < NOW_N; i++) {
        int fx = 0;                                     /* (an effect's are told below, from what it holds this moment: a step's lock on one is let go at the next trig, 166) */
        for (k = 0; k < FD_NINS && !fx; k++)
            fx = tr->ins[k] != IN_NONE && tr->id_ins[k] == NOWT[t][i].inst;
        for (k = 0; k < NOWT[t][i].n && !fx; k++)
            NOW_W(NOWT[t][i].inst, NOWT[t][i].par[k] | (NOWT[t][i].off[k] ? 256 : 0), NOWT[t][i].v[k]);
    }
    for (i = 0; i < FD_NINS; i++) {                     /* what the last trig holds on its effects */
        const float *v;
        const int m = tr->ins[i] != IN_NONE ? x_lock_held(t, i, &v) : 0;
        for (k = 0; k < FD_INSP && m; k++)
            if ((m >> k) & 1)
                NOW_W(tr->id_ins[i], k, v[k]);
    }
    for (k = 0; k < MX_LMUTE; k++)                      /* its mixer, where a lock or a lane has it (815): 1024 the timeline's lane, which what is mapped adds to, and that is in it */
        if (x_mix_at(t, k) >= 0) {
            const float *v;
            const int held = x_mix_held(t, &v) >> k & 1;
            NOW_W(tr->id_mix, k | (held ? 0 : 1024), d_live_at(t, DV_MIX, k));
        }
    for (i = 0; i < tr->nmap; i++) {                    /* what the hand is doing now: the wheels and pressure, to every value mapped to them */
        const fd_map *m = &tr->map[i];
        if (m->layer != ML_EXP || m->src == XS_VEL || m->src >= XS_N || (m->flags & MF_OFF) || m->param >= FD_NINSTV)
            continue;
        NOW_W(m->inst, m->param | 256 | 1024, m->a * (m->src == XS_BEND ? 2 * md_expr(t, XS_BEND) - 1 : md_expr(t, m->src)));
    }
    for (i = 0; i < tr->nmap; i++) {                    /* what the track's modulators add now, on every device they reach (docs/DEVICES-PLAN.md 7.2) */
        const fd_map *m = &tr->map[i];
        if (m->layer != ML_MOD || m->src >= FD_NMOD || (m->flags & MF_OFF) || m->param >= FD_NINSTV)
            continue;
        NOW_W(m->inst, m->param | 256 | 1024, m->a * mods_out(t, m->src));
    }
    if (tr->type == TY_SYNTH && tr->engine == EN_ELASTI) {      /* ELASTICAT's own matrix, in each value's own measure (ec_dsp.c, ec_filter.c): an octave of pitch, the whole of the cutoff's reach, half the resonance's, the level again, the pan's whole width */
        float m[5];
        if (el_mods(t, m)) {
            const float by[5] = { 12 * m[0], m[1], 0.5f * m[2], tr->synth[EL_LEVEL] * m[3], 0.5f * m[4] };
            static const uint8_t id[5] = { EL_PITCH, EL_CUT, EL_RES, EL_LEVEL, EL_PAN };
            for (i = 0; i < 5; i++)
                if (m[i] != 0)
                    NOW_W(tr->id_src, id[i] | 512 | 1024, by[i]);
        }
    }
    /* an instrument's own LFO, as it moves the values it is sent to (docs/M0-AUDIT.md 113) */
    if (tr->type == TY_SYNTH && PLT[t].st && PLT[t].cls == &C_SUB) {       /* SUB: its cutoff, three octaves either way at the most, of the knob's nine and a bit */
        const syn_t *s = PLT[t].st;
        int on = 0;
        for (k = 0; k < NSV; k++)
            on |= s->v[k].on;
        if (on && tr->synth[SY_LCUT] > 0.001f)
            NOW_W(tr->id_src, SY_CUT | 512 | 1024, s->lfo * tr->synth[SY_LCUT] * 3.0f * 0.693147f / logf(600.0f));
    } else if (tr->type == TY_SYNTH && PLT[t].st && PLT[t].cls == &E_TONE) {       /* FM TONE: its three, each on the value its DEST names, as its own editor shows them */
        uint8_t id[24];
        float v[24];
        const int m = tn_moved(PLT[t].st, id, v, 24);
        for (i = 0; i < m; i++)
            NOW_W(tr->id_src, id[i] | 1024, v[i]);
    } else if (tr->type != TY_SYNTH) {                  /* a sampler, a kit's pads: each sound's newest voice, on its tune, level, pan and filter */
        const smp_voice *nw[FD_NSLOT] = { 0 };
        for (k = 0; k < NMV; k++) {
            const smp_voice *v = &SMP[t].v[k];
            if (v->on && v->slot < FD_NSLOT && (!nw[v->slot] || v->t < nw[v->slot]->t))
                nw[v->slot] = v;
        }
        for (i = 0; i < FD_NSLOT; i++) {
            const smp_voice *v = nw[i];
            const float *q = v ? v->p : 0, lf = v ? v->lfv : 0;
            const uint32_t sid = v ? m_src_inst(tr, i) : 0;
            if (!v)
                continue;
            if (q[SM_LPITCH] > 0.001f)
                NOW_W(sid, SM_TUNE | 512 | 1024, lf * q[SM_LPITCH] * q[SM_LPITCH] * 12.0f / 48.0f);
            if (q[SM_LVOL] > 0.001f)
                NOW_W(sid, SM_LEVEL | 512 | 1024, q[SM_LEVEL] * (sqrtf(1.0f - q[SM_LVOL] * (0.5f - 0.5f * lf)) - 1.0f));
            if (q[SM_LPAN] > 0.001f)
                NOW_W(sid, SM_PAN | 512 | 1024, lf * q[SM_LPAN] * 0.5f);
            if (q[SM_LFILT] > 0.001f)
                NOW_W(sid, SM_CUT | 512 | 1024, lf * q[SM_LFILT] * 0.35f);
        }
    }
#undef NOW_W
    out[0] = (uint32_t)n;
    return n;
}
static int locks_any(const uint32_t *w) { int i, a = 0; for (i = 0; i < FD_NINSTV / 32; i++) a |= w[i] != 0; return a; }

/* ------------------------------------------------------------------ a kit's rack
 * A kit's pads do not all take the same way through the track's effects. Each voice of a kit is made by itself and
 * handed to d_pad_out, which adds it to the buffer of its pad's entry point: KB[0] goes in before the first effect,
 * KB[1] after it, and so on; KB[FD_NINS] passes them all. d_render runs the chain once, letting each buffer in at
 * its place, so pads share the track's effects without one more effect being made, and no pad is heard twice.
 * A pad's own sends leave here too: after the pad's level and pan, and scaled by the track's fader, before any effect. */
static float KB[FD_NINS + 1][2][MAXN], g_one[2][MAXN], g_padgain[FD_NT];
static void d_bake_pad(int t, int pad, const float *l, const float *r, int n);
void d_pad_out(int t, int slot, const float *l, const float *r, int n)
{
    /* a layer goes the way its pad goes (docs/M0-AUDIT.md 82), at the layer's own level, which is taken here so that
     * a level moved while it sounds is heard; the routing is the pad's */
    const fd_track *k = &P.t[t];
    const int pad = m_slot_pad(k, slot);
    const fd_slot *s = &k->slot[pad < 0 ? slot & (FD_NSLOT - 1) : pad];
    const int e = (int)(s->strip[PS_ENTRY] + 0.5f), at = e < 0 ? 0 : e > FD_NINS ? FD_NINS : e;
    const float fx = s->strip[PS_FX], lv = k->slot[slot & (FD_NSLOT - 1)].lay[LA_LEVEL] * 1.25f, g = lv * lv;
    static float lay[2][MAXN];
    int i, b;
    if (g < 0.999f || g > 1.001f) {
        for (i = 0; i < n && i < MAXN; i++)
            lay[0][i] = l[i] * g, lay[1][i] = r[i] * g;
        l = lay[0], r = lay[1];
    }
    d_bake_pad(t, pad, l, r, n);
    if (fx >= 0.999f || at == FD_NINS)                  /* all of it in where it enters (or it enters nowhere: dry) */
        for (i = 0; i < n; i++)
            KB[at][0][i] += l[i], KB[at][1][i] += r[i];
    else                                                /* so much of it into the effects, and the rest past them all */
        for (i = 0; i < n; i++) {
            KB[at][0][i] += l[i] * fx, KB[at][1][i] += r[i] * fx;
            KB[FD_NINS][0][i] += l[i] * (1 - fx), KB[FD_NINS][1][i] += r[i] * (1 - fx);
        }
    for (b = 0; b < 2; b++)
        if (s->strip[PS_S1 + b] > 0.001f)
            x_send_gain(b, l, r, s->strip[PS_S1 + b] * s->strip[PS_S1 + b] * g_padgain[t], n);
}
/* a pad of a choke group sounds: the sampled voices of the group's other pads let go at once */
static void smp_choke(int t, int group, int but);
static void smp_set(smp_voice *v, const sample_t *sm, const float *p, int first);
static void smp_filt(smp_voice *v, int kind, float cut, float res);

/* ------------------------------------------------------------------ the sampler */
/* A sound read between its samples (docs/M0-AUDIT.md 173): by the eight around the place, each weighed as a sound
 * with nothing above half its rate would have it (a windowed sinc, a row of weights for each of 1024 places between two
 * samples, made once). A line between two let a bright sound played off its pitch grow tones of its own at -26 dB and
 * lose 1.5 dB at 10 kHz. On a sample itself the row is that sample alone: a sound at its own pitch is as it was, to the bit */
#define RD_PH 1024
static float RD_W[RD_PH + 1][8];
static void rd_setup(void)
{
    int p, k;
    for (p = 0; p <= RD_PH; p++) {
        double sum = 0, w[8];
        for (k = 0; k < 8; k++) {
            const double x = (double)(k - 3) - (double)p / RD_PH, u = x / 4.0, in = u * u < 1 ? sqrt(1 - u * u) : 0;
            double i0 = 1, t = 1, q = RD_BETA * in / 2, i0b = 1, tb = 1, qb = RD_BETA / 2;
            int j;
            for (j = 1; j < 24; j++)
                t *= q / j, i0 += t * t, tb *= qb / j, i0b += tb * tb;
            w[k] = (fabs(x) < 1e-9 ? 1 : sin(M_PI * x) / (M_PI * x)) * (u * u < 1 ? i0 / i0b : 0), sum += w[k];
        }
        for (k = 0; k < 8; k++)
            RD_W[p][k] = p == 0 ? (k == 3) : p == RD_PH ? (k == 4) : (float)(w[k] / sum);
    }
}
static inline float rd4(const float *d, int n, int ip, float fr)
{
    const float *w = RD_W[(int)(fr * RD_PH + 0.5f)];
    if (ip >= 3 && ip + 4 < n) {
        const float *q = d + ip - 3;
        return q[0] * w[0] + q[1] * w[1] + q[2] * w[2] + q[3] * w[3] + q[4] * w[4] + q[5] * w[5] + q[6] * w[6] + q[7] * w[7];
    } else {                                            /* at the sound's ends: what is past them is the end itself */
        float x = 0;
        int k;
        for (k = 0; k < 8; k++) {
            const int i = ip - 3 + k;
            x += d[i < 0 ? 0 : i >= n ? n - 1 : i] * w[k];
        }
        return x;
    }
}
static void smp_render(int t, float *l, float *r, int n)
{
    smp_t *s = &SMP[t];
    const int kit = P.t[t].type == TY_KIT;
    const double tm0 = kit ? 1 : pow(2.0, (double)md_st[0] / 12.0), tmd = kit ? 0 : (pow(2.0, (double)md_st[1] / 12.0) - tm0) / (double)n;      /* the bend, a sampler's (794): 1 and 0 with none */
    int k, i;
    for (k = 0; k < NMV; k++) {
        smp_voice *v = &s->v[k];
        const double bm0 = kit || !v->ch ? tm0 : pow(2.0, (double)md_b0(v->ch) / 12.0), bmd = kit || !v->ch ? tmd : (pow(2.0, (double)md_b1(v->ch) / 12.0) - bm0) / (double)n;     /* (and its note's own: 807) */
        double bm = bm0;
        const sample_t *sm;
        const float *sr;
        double adv, gstep = 0;                          /* how far its reading place goes a frame over this stretch; under STRETCH, how far a grain's does */
        if (!v->on)
            continue;
        if (kit) {                                      /* a kit's voice by itself, for the rack to route */
            memset(g_one[0], 0, sizeof(float) * (size_t)n), memset(g_one[1], 0, sizeof(float) * (size_t)n);
            l = g_one[0], r = g_one[1];
        }
        sm = &SAM[t][v->slot];
        if (!sm->d || sm->n < 2) {
            v->on = 0;
            continue;
        }
        sr = sm->r;                                     /* two channels (docs/M0-AUDIT.md 85): the right is read where the left is, and goes the same way by itself */
        g_voices++;
        {                                               /* a value turned while it sounds: taken now, but for the ones its step locked */
            const float *base = P.t[t].slot[v->slot & (FD_NSLOT - 1)].p;
            float p[SM_NP], lv[SM_NP], bm[SM_NP];
            uint32_t lm;
            int j, turned = 0;
            memcpy(bm, base, sizeof bm);                /* .. and where the track's modulators have it now (docs/DEVICES-PLAN.md 1.2) */
            if (md_mod(t, m_src_inst(&P.t[t], v->slot), bm, SM_NP))
                base = bm;
            memcpy(lv, v->mo, sizeof lv);               /* .. and what follows a source: the note's own part, and where the hand has the wheels now */
            lm = (P.t[t].nmap ? md_live(t, m_src_inst(&P.t[t], v->slot), lv, SM_NP, v->ch) : 0) | v->mm;
            for (j = 0; j < SM_NP; j++) {
                const float b = (lm >> j) & 1u ? (base[j] + lv[j] < 0 ? 0 : base[j] + lv[j] > 1 ? 1 : base[j] + lv[j]) : base[j];
                if ((p[j] = (v->mask >> j) & 1u ? v->p[j] : b) != v->p[j] && j != SM_MODE && j != SM_REV)
                    turned = 1;
            }
            if (turned)
                smp_set(v, sm, p, 0);
        }
        adv = v->inc;
        {                                               /* what moves it over this stretch: the pitch envelope, the effect's own, and the LFO */
            const float *q = v->p;
            const int lfo = q[SM_LVOL] > 0.001f || q[SM_LPITCH] > 0.001f || q[SM_LPAN] > 0.001f || q[SM_LFILT] > 0.001f;
            float st = 0;                               /* semitones its pitch is moved by */
            if (q[SM_PENV] < 0.499f || q[SM_PENV] > 0.501f)
                st += (q[SM_PENV] * 96.0f - 48.0f) * expf(-(float)v->t / (expmap(5, 5000, q[SM_PDEC]) * 0.001f * FD_SR));
            if (v->fx == SFX_PITCH)                     /* a: from two octaves under to two over; b: how long it takes to come home, 5 ms to 2 s */
                st += (v->p[SM_FXA] * 48.0f - 24.0f) * expf(-(float)v->t / (expmap(5, 2000, v->p[SM_FXB]) * 0.001f * FD_SR));
            if (lfo) {
                const int wave = (int)(q[SM_LWAVE] + 0.5f);
                const float ph = v->lph;
                float lf = wave == 1 ? (ph < 0.5f ? ph * 4 - 1 : 3 - ph * 4) : wave == 2 ? 1 - ph * 2 : wave == 3 ? (ph < 0.5f ? 1.0f : -1.0f)
                           : wave == 4 ? v->lrnd : sinf(2 * PI * ph), pan;
                if (wave == 4 && v->t == 0)
                    lf = v->lrnd = frand();
                v->lfv = lf;
                v->lph += expmap(0.1f, 30, q[SM_LRATE]) * (float)n / FD_SR;
                if (v->lph >= 1)
                    v->lph -= floorf(v->lph), v->lrnd = frand();
                st += lf * q[SM_LPITCH] * q[SM_LPITCH] * 12.0f;
                v->velt = v->hit * q[SM_LEVEL] * q[SM_LEVEL] * 0.9f * (1.0f - q[SM_LVOL] * (0.5f - 0.5f * lf));
                pan = q[SM_PAN] + lf * q[SM_LPAN] * 0.5f, pan = pan < 0 ? 0 : pan > 1 ? 1 : pan;
                v->glt = cosf(pan * PI * 0.5f) * 1.414f, v->grt = sinf(pan * PI * 0.5f) * 1.414f;
                if (q[SM_LFILT] > 0.001f) {
                    const float cut = q[SM_CUT] + lf * q[SM_LFILT] * 0.35f;
                    smp_filt(v, (int)(q[SM_FILT] + 0.5f), cut < 0 ? 0 : cut > 1 ? 1 : cut, q[SM_RES]);
                }
            }
            if (st != 0)
                adv *= pow(2.0, (double)st / 12.0);
            if (v->fx == SFX_STRETCH)                   /* the reading place goes slower; the grains read at the sound's own speed */
                gstep = adv, adv /= 1.0 + (double)(v->p[SM_FXA] * v->p[SM_FXA]) * 7.0;
        }
        const double adv1 = adv;
        for (i = 0; i < n; i++, bm += bmd) {
            const int ip = (int)v->pos;
            float x, y = 0;
            adv = adv1 * bm;
            v->vel += (v->velt - v->vel) * 0.004f, v->gl += (v->glt - v->gl) * 0.004f, v->gr += (v->grt - v->gr) * 0.004f;
            if (v->pos < v->start || ip >= v->end - 1 ||          /* (its place, not ip: backwards past the first sample ip is still 0) */
                (v->life > 0 && (v->life -= 1) <= 0)) {
                v->on = 0;
                break;
            }
            if (v->fx != SFX_STRETCH) {
                const float fr = (float)(v->pos - ip);
                x = rd4(sm->d, sm->n, ip, fr);
                if (sr)
                    y = rd4(sr, sm->n, ip, fr);
            } else {                                    /* two grains, half a grain apart, each rising and falling as the other falls and rises */
                int gi;
                x = 0;
                for (gi = 0; gi < 2; gi++) {
                    float ph = v->gph + 0.5f * (float)gi;
                    double rd;
                    int ir;
                    if (ph >= 1)
                        ph -= 1;
                    if (ph < 1.0f / v->glen)            /* a grain begins: from the reading place as it is now */
                        v->gb[gi] = v->pos, v->gx[gi] = 0;
                    v->gx[gi] += (v->rev ? -gstep : gstep) * (bm - 1);
                    rd = v->gb[gi] + (v->rev ? -1.0 : 1.0) * (double)(ph * v->glen) * gstep + v->gx[gi];
                    rd = rd < 0 ? 0 : rd > sm->n - 2 ? sm->n - 2 : rd, ir = (int)rd;
                    x += rd4(sm->d, sm->n, ir, (float)(rd - ir)) * (1.0f - fabsf(2 * ph - 1));
                    if (sr)
                        y += rd4(sr, sm->n, ir, (float)(rd - ir)) * (1.0f - fabsf(2 * ph - 1));
                }
                if ((v->gph += 1.0f / v->glen) >= 1)
                    v->gph -= 1;
            }
            if (v->loop && v->xf) {                     /* near the loop's seam the sound is faded into what it meets on the other side of it */
                const double far = v->rev ? v->pos - v->ls : v->le - v->pos, near = v->rev ? v->le - v->pos : v->pos - v->ls;
                const int out = v->rev ? v->xb : v->xa;  /* is there sound past the end it is leaving by, to fade with? */
                double q = -1;
                float f = 0;
                if (out && far >= 0 && far < v->xf)     /* leaving: more and more of the sound a loop's length back (played backwards: on) */
                    q = v->rev ? v->pos + (v->le - v->ls) : v->pos - (v->le - v->ls), f = 1 - (float)far / (float)v->xf;
                else if (!out && v->round && near >= 0 && near < v->xf)      /* .. or, where there is none, just come round: less and less of the sound it left */
                    q = v->rev ? v->pos - (v->le - v->ls) : v->pos + (v->le - v->ls), f = 1 - (float)near / (float)v->xf;
                if (q >= 0 && q < sm->n - 1) {
                    const int iq = (int)q;
                    const float z = rd4(sm->d, sm->n, iq, (float)(q - iq));
                    x += (z - x) * f;
                    if (sr)
                        y += (rd4(sr, sm->n, iq, (float)(q - iq)) - y) * f;
                }
            }
            if (v->fx == SFX_FM) {                      /* a sine bends the speed it is read at */
                const double bent = adv * (1.0 + (double)(v->p[SM_FXA] * v->p[SM_FXA] * 0.95f * sinf(2 * PI * v->fph)));
                v->pos += v->rev ? -bent : bent;
                if ((v->fph += v->fdp) >= 1) v->fph -= 1;
            } else
                v->pos += v->rev ? -adv : adv;
            v->t++;
            switch (v->fx) {                            /* what its effect does to the sound itself, before its filter and its envelope */
            case SFX_PUNCH: x *= 1.0f + v->pun, y *= 1.0f + v->pun, v->pun *= v->punc; break;
            case SFX_8BIT:
                if ((v->shc += v->shr) >= 1)
                    v->shc -= 1, v->shv = floorf(x * v->shq + 0.5f) / v->shq, v->shvr = floorf(y * v->shq + 0.5f) / v->shq;
                x = v->shv, y = v->shvr;
                break;
            case SFX_RING:
                y *= 1.0f - v->p[SM_FXA] + v->p[SM_FXA] * sinf(2 * PI * v->fph);
                x *= 1.0f - v->p[SM_FXA] + v->p[SM_FXA] * sinf(2 * PI * v->fph);
                if ((v->fph += v->fdp) >= 1) v->fph -= 1;
                break;
            case SFX_SUB:
            case SFX_NOISE: {
                const float ax = fabsf(x) > fabsf(y) ? fabsf(x) : fabsf(y);
                v->fol = ax > v->fol ? ax : v->fol * 0.9995f;           /* how loud the sound is: up at once, down over some thirty milliseconds */
                if (v->fx == SFX_SUB) {
                    y += sinf(2 * PI * v->fph) * v->fol * v->p[SM_FXA] * v->p[SM_FXA] * 2.0f;
                    x += sinf(2 * PI * v->fph) * v->fol * v->p[SM_FXA] * v->p[SM_FXA] * 2.0f;
                    if ((v->fph += v->fdp) >= 1) v->fph -= 1;
                } else
                    v->nlp += (frand() - v->nlp) * v->nlc, x += v->nlp * v->fol * v->p[SM_FXA] * v->p[SM_FXA] * 1.5f, y += v->nlp * v->fol * v->p[SM_FXA] * v->p[SM_FXA] * 1.5f;
                break;
            }
            default: break;
            }
            if (v->loop) {                              /* round the loop, for as long as it sounds */
                if (!v->rev && v->pos >= v->le) v->pos -= v->le - v->ls, v->round = 1;
                else if (v->rev && v->pos < v->ls) v->pos += v->le - v->ls, v->round = 1;
            }
            if (v->stage == 0) { v->env += (1.2f - v->env) * v->ca; if (v->env >= 1) v->env = 1, v->stage = 1; }
            else if (v->stage == 1) {
                if (v->mode) v->env += (v->sus - v->env) * v->cs;
            } else v->env -= v->env * (v->mode ? v->cr : 0.004f);
            if (v->fo > 0) {                            /* 1-SHOT's fade out: down to nothing over the last of what it plays */
                const double left = v->life > 0 ? v->life : (v->rev ? v->pos - v->start : v->end - 1 - v->pos) / adv;
                if (left < v->fo)
                    x *= left > 0 ? (float)(left / v->fo) : 0, y *= left > 0 ? (float)(left / v->fo) : 0;
            }
            if (!v->ftype) {                            /* none, or a low-pass with no resonance: two plain stages, as it always was */
                v->lp1 += (x - v->lp1) * v->lpc;
                v->lp2 += (v->lp1 - v->lp2) * v->lpc;
                x = v->lp2 * v->env * v->vel;
                if (sr) {
                    v->lp1r += (y - v->lp1r) * v->lpc;
                    v->lp2r += (v->lp1r - v->lp2r) * v->lpc;
                    y = v->lp2r * v->env * v->vel;
                }
            } else {                                    /* one that can ring, and pass the highs or a band (a state variable filter) */
                const float a1 = 1.0f / (1.0f + v->fg * (v->fg + v->fk)), a2 = v->fg * a1, a3 = v->fg * a2;
                const float v3 = x - v->lp2, v1 = a1 * v->lp1 + a2 * v3, v2 = v->lp2 + a2 * v->lp1 + a3 * v3;
                v->lp1 = 2 * v1 - v->lp1, v->lp2 = 2 * v2 - v->lp2;
                x = (v->ftype == 1 ? v2 : v->ftype == 2 ? x - v->fk * v1 - v2 : v1) * v->env * v->vel;
                if (sr) {
                    const float w3 = y - v->lp2r, w1 = a1 * v->lp1r + a2 * w3, w2 = v->lp2r + a2 * v->lp1r + a3 * w3;
                    v->lp1r = 2 * w1 - v->lp1r, v->lp2r = 2 * w2 - v->lp2r;
                    y = (v->ftype == 1 ? w2 : v->ftype == 2 ? y - v->fk * w1 - w2 : w1) * v->env * v->vel;
                }
            }
            l[i] += x * v->gl;
            r[i] += (sr ? y : x) * v->gr;                 /* (one channel: the same sound both sides, placed by its pan. Two: each to its own side, weighed by it) */
        }
        if (v->stage > 0 && v->env < 0.0004f)
            v->on = 0;
        if (kit)
            d_pad_out(t, v->slot, g_one[0], g_one[1], n);
    }
}
static void smp_choke(int t, int group, int but)
{
    int k;
    for (k = 0; k < NMV; k++) {
        smp_voice *v = &SMP[t].v[k];
        const int pad = v->on ? m_slot_pad(&P.t[t], v->slot) : -1;       /* (a layer is of its pad's group) */
        if (pad >= 0 && pad != but && (int)(P.t[t].slot[pad].strip[PS_CHOKE] + 0.5f) == group)
            v->stage = 2, v->mode = 0, v->gate = 0;     /* gone in a few milliseconds, without a click */
    }
}

/* Snap (docs/M0-AUDIT.md 73): the place nearest to `at` where the sound comes up through nothing, within 23 ms either
 * way: a start there makes no click, and a loop whose two ends are both such places meets itself going the same way.
 * No such place near (silence, or a sound that never comes back to nothing): `at` as it was */
static int smp_zero(const sample_t *sm, int at)
{
    const int reach = (int)(sm->rate * 0.023f);
    int k;
    if (at <= 0 || at >= sm->n - 1)
        return at;
    for (k = 0; k <= reach; k++) {
        const int hi = at + k, lo = at - k;
        if (hi >= 1 && hi < sm->n && sm->d[hi - 1] <= 0 && sm->d[hi] > 0)
            return -sm->d[hi - 1] < sm->d[hi] ? hi - 1 : hi;
        if (lo >= 1 && lo < sm->n && sm->d[lo - 1] <= 0 && sm->d[lo] > 0)
            return -sm->d[lo - 1] < sm->d[lo] ? lo - 1 : lo;
    }
    return at;
}
/* the filter: none; a low-pass that does not ring, as two plain stages; or one that can */
static void smp_filt(smp_voice *v, int kind, float cut, float res)
{
    v->lpc = 1.0f, v->ftype = 0;
    if (kind == 1 && res < 0.005f)
        v->lpc = cut > 0.995f ? 1.0f : 1.0f - expf(-2 * PI * expmap(60, 20000, cut) / FD_SR);
    else if (kind >= 1 && kind <= 3) {
        const float hz = expmap(60, 20000, cut);
        v->ftype = kind, v->fg = tanf(PI * (hz > 0.45f * FD_SR ? 0.45f * FD_SR : hz) / FD_SR), v->fk = 2.0f - 1.9f * res;
    }
}
/* a loop between two places of the sound, its seam faded; under a sound the reading place is brought round into it */
static void smp_loop(smp_voice *v, const sample_t *sm, int ls, int le, int first)
{
    const int fade = (int)(sm->rate * 0.008f);
    v->loop = 1, v->ls = ls, v->le = le;
    v->xf = (v->le - v->ls) / 4 < fade ? (v->le - v->ls) / 4 : fade;
    v->xa = v->ls - v->xf >= 0, v->xb = v->le + v->xf + 1 < sm->n;
    if (!v->xa && !v->xb)
        v->xf = 0;
    if (!first && v->le - v->ls >= 16) {                /* the loop moved off the place the sound is at: that place is brought round into it */
        const double len = v->le - v->ls;
        if (!v->rev && v->pos >= v->le) v->pos = v->ls + fmod(v->pos - v->ls, len), v->round = 1;
        else if (v->rev && v->pos < v->ls) v->pos = v->le - 1 - fmod(v->ls - v->pos, len), v->round = 1;
    }
}
/* A voice takes its sound's values: when its note starts (first), and again at any stretch where one of them is no
 * longer what it was set from. Its mode and its direction stay the note's: those are not changed under a sound. */
static void smp_set(smp_voice *v, const sample_t *sm, const float *p, int first)
{
    const int snap = p[SM_SNAP] > 0.5f;
    int ns = (int)(p[SM_START] * (float)(sm->n - 2)), ne = (int)(p[SM_END] * (float)sm->n);
    memcpy(v->p, p, sizeof v->p);
    if (snap)
        ns = smp_zero(sm, ns), ne = smp_zero(sm, ne);
    if (ne > sm->n) ne = sm->n;
    if (ne < ns + 2) ne = ns + 2 > sm->n ? sm->n : ns + 2;
    v->inc = (double)(sm->rate / FD_SR) * pow(2.0, ((double)p[SM_TUNE] * 48.0 - 24.0) / 12.0) * v->key;
    v->velt = v->hit * p[SM_LEVEL] * p[SM_LEVEL] * 0.9f;
    v->glt = cosf(p[SM_PAN] * PI * 0.5f) * 1.414f, v->grt = sinf(p[SM_PAN] * PI * 0.5f) * 1.414f;
    if (first) {
        v->start = ns, v->end = ne;
        v->pos = v->rev ? v->end - 2 : v->start;
        v->vel = v->velt, v->gl = v->glt, v->gr = v->grt;
    } else {                                            /* under a sound: an end is moved only where the sound has not passed it */
        const int ip = (int)v->pos;
        if (v->rev ? ip < ns : ip >= ne - 1) {          /* the place it is at is no longer in the sound: gone in a few milliseconds, without a click */
            v->stage = 2, v->mode = 0, v->gate = 0;
            return;
        }
        if (v->rev || ip >= ns) v->start = ns;
        if (!v->rev || ip < ne - 1) v->end = ne;
    }
    if (v->mode)                                        /* CLASSIC: the envelope's attack. 1-SHOT: its fade in, the same rise, and its fade out */
        v->ca = p[SM_ATT] < 0.001f ? 1.0f : env_coef(expmap(1, 20000, p[SM_ATT]));
    else if (first || v->stage < 2) {                   /* (not one that has been silenced: that falls as fast as it was told to) */
        v->ca = p[SM_FIN] < 0.001f ? 1.0f : env_coef(expmap(1, 4000, p[SM_FIN]));
        v->fo = p[SM_FOUT] < 0.001f ? 0 : expmap(1, 4000, p[SM_FOUT]) * 0.001f * FD_SR;
        if (v->fo > 0) {                                /* the two fades do not cross: the fade in comes first, and the fade out has what is left */
            const float all = (float)((double)(ne - 1 - ns) / v->inc), in = p[SM_FIN] < 0.001f ? 0 : expmap(1, 4000, p[SM_FIN]) * 0.001f * FD_SR;
            if (v->fo > all - in)
                v->fo = all - in > 0 ? all - in : 0;
        }
    }
    v->sus = p[SM_SUS], v->cs = env_coef(expmap(5, 60000, p[SM_DEC])), v->cr = env_coef(expmap(5, 60000, p[SM_REL]));
    {                                                   /* the loop, in CLASSIC only: a sound that plays out has no use for one */
        const int span = ne - ns;
        int ls = ns + (int)(p[SM_LSTART] * (float)span), le = ns + (int)(p[SM_LEND] * (float)span);
        if (snap && ls > ns) ls = smp_zero(sm, ls);     /* (an end of the loop at the sound's own start or end is there already) */
        if (snap && le < ne - 1) le = smp_zero(sm, le);
        v->loop = 0, v->xf = 0;
        if (v->mode && p[SM_LOOP] > 0.5f && le - ls >= 16)
            smp_loop(v, sm, ls, le > ne - 1 ? ne - 1 : le, first);
    }
    {
        const int was = v->ftype;
        smp_filt(v, (int)(p[SM_FILT] + 0.5f), p[SM_CUT], p[SM_RES]);
        if (!first && !was != !v->ftype)                /* one kind of filter's memory means nothing to the other */
            v->lp1 = v->lp2 = v->lp1r = v->lp2r = 0;
    }
    {                                                   /* its effect: what the kind makes of its two values (docs/M0-AUDIT.md 79) */
        const int fx = (int)(p[SM_FX] + 0.5f), was = v->fx;
        const float a = p[SM_FXA], b = p[SM_FXB];
        v->fx = fx < 0 || fx >= SFX_N ? SFX_OFF : fx;
        if (v->fx != was)                               /* another kind: nothing of the last one's is left in it */
            v->shc = 1, v->fph = 0, v->fol = 0, v->nlp = 0, v->pun = 0, v->gph = 0, v->gb[0] = v->gb[1] = v->pos;
        switch (v->fx) {
        case SFX_STRETCH:                               /* a: one to eight times as long, at the same pitch; b: a grain of 5 to 200 ms */
            v->glen = expmap(5, 200, b) * 0.001f * FD_SR;
            break;
        case SFX_LOOP: {                                /* a: where a short loop begins, along the sound; b: its length, 4 to 500 ms. It goes round for as long as the sound would have lasted */
            const int span = ne - ns, len = (int)(expmap(4, 500, b) * 0.001f * sm->rate);
            const int ls = ns + (int)(a * 0.9f * (float)span), le = ls + (len < 16 ? 16 : len);
            if ((le > ne - 1 ? ne - 1 : le) - ls >= 16) {
                smp_loop(v, sm, ls, le > ne - 1 ? ne - 1 : le, first);
                if (!v->mode && v->life <= 0)
                    v->life = (double)span / v->inc - (double)v->t < 1 ? 1 : (double)span / v->inc - (double)v->t;
            }
            break;
        }
        case SFX_PUNCH:                                 /* a: how much louder its front is (to four times); b: how long that takes to fall away, 5 to 300 ms */
            if (first)
                v->pun = a * a * 3.0f;
            v->punc = expf(-1.0f / (expmap(5, 300, b) * 0.001f * FD_SR));
            break;
        case SFX_8BIT:                                  /* a: how few frames a second it is read at (to 400); b: how few levels, from eight bits to two */
            v->shr = expmap(400, FD_SR, 1 - a) / FD_SR, v->shq = powf(2.0f, 7.0f - b * 6.0f);
            break;
        case SFX_FM: v->fdp = expmap(1, 4000, b) / FD_SR; break;            /* a: how far a sine bends its pitch; b: the sine's frequency */
        case SFX_RING: v->fdp = expmap(20, 5000, b) / FD_SR; break;         /* a: how much of it is the sound times a sine; b: the sine's frequency */
        case SFX_SUB: v->fdp = expmap(30, 200, b) / FD_SR; break;           /* a: how much of a low sine goes with it, as loud as the sound is; b: 30 to 200 Hz */
        case SFX_NOISE: v->nlc = 1.0f - expf(-2 * PI * expmap(300, 18000, b) / FD_SR); break;    /* a: how much noise goes with it; b: how bright the noise is */
        default: break;
        }
    }
}
/* slot: on a kit, the place that sounds (a pad's own, or one of its further layers); share: how much of the hit it
 * gets, 1 all of it (docs/M0-AUDIT.md 82) */
static void smp_on(int t, int slot, int pitch, int vel, float share, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    smp_t *s = &SMP[t];
    const sample_t *sm = &SAM[t][slot &= FD_NSLOT - 1];
    smp_voice *v = 0;
    float p[SM_NP], mo[SM_NP], lv[SM_NP];
    uint32_t mask = 0, mm, lm;
    int k, i;
    if (!sm->d || sm->n < 2)
        return;
    memcpy(p, tr->slot[slot].p, sizeof p);
    md_mod(t, m_src_inst(tr, slot), p, SM_NP);          /* where the modulators have it now; a step's lock over that */
    {
        fd_lock ek[FD_NL];
        const int en = d_locks_now(t, c, step, ek);
        for (i = 0; i < en; i++)
            if (ek[i].inst == m_src_inst(tr, slot) && ek[i].param < SM_NP)
                p[ek[i].param] = ek[i].v, mask |= 1u << ek[i].param;
    }
    mm = md_offs(mo, SM_NP);                            /* what follows a source (docs/M0-AUDIT.md 80): the note's own part is kept with the voice, the hand's is asked again each stretch */
    d_now_note(t, m_src_inst(tr, slot), c, step, mo, SM_NP, 0);
    memcpy(lv, mo, sizeof lv);
    lm = mm | md_live(t, m_src_inst(tr, slot), lv, SM_NP, md_each_of(t, pitch));
    for (i = 0; i < SM_NP && lm; i++)
        if (((lm & ~mask) >> i) & 1u)
            p[i] = p[i] + lv[i] < 0 ? 0 : p[i] + lv[i] > 1 ? 1 : p[i] + lv[i];
    for (k = 0; k < NMV; k++)                           /* a kit pad hit again: its last hit gives way */
        if (tr->type == TY_KIT && s->v[k].on && s->v[k].slot == slot && s->v[k].stage < 2)
            s->v[k].stage = 2, s->v[k].mode = 0, s->v[k].gate = 0;
    for (k = 0; k < NMV && !v; k++)
        if (!s->v[k].on)
            v = &s->v[k];
    if (!v)
        for (v = &s->v[0], k = 1; k < NMV; k++)
            if (s->v[k].age < v->age)
                v = &s->v[k];
    memset(v, 0, sizeof *v);
    v->on = 1, v->gate = 1, v->slot = slot, v->pitch = pitch, v->age = ++s->age, v->mask = mask, v->ch = md_each_of(t, pitch);
    v->mm = mm, memcpy(v->mo, mo, sizeof v->mo);
    v->rev = p[SM_REV] > 0.5f, v->mode = p[SM_MODE] > 0.5f;
    v->key = tr->type == TY_KIT ? (fd_kit_semis != 0 ? pow(2.0, (double)fd_kit_semis / 12.0) : 1.0) : pow(2.0, (double)(pitch - 60) / 12.0);
    v->hit = ((float)vel / 127.0f) * ((float)vel / 127.0f) * share;
    v->shc = 1;                                         /* (8-BIT takes its first frame at once) */
    smp_set(v, sm, p, 1);
}

static void smp_off(int t, int pitch)
{
    int k;
    for (k = 0; k < NMV; k++) {
        smp_voice *v = &SMP[t].v[k];
        if (v->on && v->gate && v->pitch == pitch) {
            v->gate = 0;
            if (v->mode)
                v->stage = 2;
        }
    }
}

/* ------------------------------------------------------------------ LOOP: an audio track's player
 * A head reads one of the track's sounds along a stretch of it. Two heads: the one that plays, and the one before it
 * on its way down, so that a seam, a new slice or a launch is a short crossing and never a step in the sound.
 * Where to read is worked out afresh every stretch from the clock the host gives (d_loop_drive): REPITCH follows it
 * frame by frame; SLICE and FREE start a head on each of their beats and let it run at the sound's own speed. */
#define LP_UP 16                /* frames a head takes to come up: a third of a millisecond, so a drum's front is kept */
#define LP_DOWN 96              /* .. and to go down: two milliseconds */
#define LP_EDGE 64              /* frames over which a head is let down before an end it cannot read past */
/* How a head that follows the clock (REPITCH) meets the end of its stretch:
 *   SM_PAST  the sound goes on past the stretch: the head reads on into it while it goes down under the next one
 *   SM_WRAP  there is nothing past it, and the end meets the start (a loop cut to loop): the head goes round, untouched
 *   SM_EDGE  nothing past it and the two do not meet: the head is let down just before the end, so there is no click */
enum { SM_PAST, SM_WRAP, SM_EDGE };
typedef struct { int on, slot, rev, wait, hold, seam; double s, e, pos, inc, left; float g, dg; } lp_head;
/* WARP (docs/M0-AUDIT.md 123): the stretch lasts the clip's length, as REPITCH's does, and keeps its own pitch (or
 * the pitch PITCH gives it). Two grains, each under a raised cosine and half a grain apart, so together they are
 * always whole. A grain reads the sound at the pitch's speed from where the clock says the stretch should be; so
 * the time is the clock's and the pitch is the reading's. What makes it sound whole rather than grainy is where
 * each grain starts: near the clock's place, the spot whose wave is most like what the grain before would have
 * gone on to play (waveform similarity overlap-add). At the sound's own speed and pitch that spot is the very
 * next frame, and the sound comes out as it went in. FOR sets the grain: TONES 1536 frames (35 ms, all WARP had
 * before it), DRUMS half that (17 ms), so a hit is not smeared across a long grain. Each grain keeps the length it
 * began with, so FOR turned while it plays changes the next grain, not one sounding. */
#define WG 1536                                         /* a grain, in frames out: 35 ms (TONES) */
#define WG_DRUMS (WG / 2)                               /* .. DRUMS: 17 ms */
#define WH (WG / 2)
#define WD 256                                          /* how far either side of the clock's place a grain may start: 6 ms */
#define WL 384                                          /* how much wave is compared */
typedef struct { int on, age, len; double pos; } wp_grain;
typedef struct {
    lp_head h[2];
    int clip, slot, armed, c, n;
    double end, tpf, last;
    wp_grain w[2];                                      /* WARP's two grains */
    int won, wfresh, wnext, wk, wslot, wrev, wg;          /* wg: the length the next grain is given (FOR) */
    int wpre;                                           /* a search done early for the next grain (wp_ahead): 1 while it holds */
    double wpre_want, wpre_off, wpre_rate, wpre_ws, wpre_wlen;
    int fmode;                                          /* the mode the block before played in, or -1: FREE takes over where another left off */
    double fcyc;                                        /* FREE: the turn of the clip that has had its head */
    double ws, wlen, wrate, wloop, wt0;
    float level;                                        /* LEVEL as the last block left it */
} lp_t;
static lp_t LP[FD_NT];
static float WHANN[WG];
/* the stretch read at a place along it, round and round; a place between two frames is on the line between them */
static inline float wp_rd(const sample_t *q, const lp_t *z, double pos)
{
    double u = fmod(pos, z->wlen), x;
    int ix, jx;
    if (u < 0)
        u += z->wlen;
    x = z->wrev ? z->ws + z->wlen - 1 - u : z->ws + u;
    ix = (int)x, jx = ix + 1;
    ix = ix < 0 ? 0 : ix >= q->n ? q->n - 1 : ix, jx = jx < 0 ? 0 : jx >= q->n ? q->n - 1 : jx;
    return q->d[ix] + (q->d[jx] - q->d[ix]) * (float)(x - (double)(int)x);
}
/* n places two frames apart, from pos on: as wp_rd reads each, with the place along the stretch found once and
 * stepped, not found again for every one */
static void wp_run(const sample_t *q, const lp_t *z, double pos, float *out, int n)
{
    double u = fmod(pos, z->wlen);
    int j;
    if (u < 0)
        u += z->wlen;
    for (j = 0; j < n; j++) {
        const double x = z->wrev ? z->ws + z->wlen - 1 - u : z->ws + u;
        int ix = (int)x, jx = ix + 1;
        ix = ix < 0 ? 0 : ix >= q->n ? q->n - 1 : ix, jx = jx < 0 ? 0 : jx >= q->n ? q->n - 1 : jx;
        out[j] = q->d[ix] + (q->d[jx] - q->d[ix]) * (float)(x - (double)(int)x);
        u += 2;
        while (u >= z->wlen && z->wlen > 0)
            u -= z->wlen;
    }
}
/* a sum of products, four at a time: on the Move's processor four in one instruction, and elsewhere the same four
 * sums in the same order, so every machine gets the same number (docs/M0-AUDIT.md 128). n is a multiple of four */
static inline float wp_dot(const float *a, const float *b, int n)
{
    int j;
#if defined(__aarch64__)
    float32x4_t s = vdupq_n_f32(0);
    for (j = 0; j < n; j += 4)
        s = vaddq_f32(s, vmulq_f32(vld1q_f32(a + j), vld1q_f32(b + j)));
    return (vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 1)) + (vgetq_lane_f32(s, 2) + vgetq_lane_f32(s, 3));
#else
    float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (j = 0; j < n; j += 4)
        s0 += a[j] * b[j], s1 += a[j + 1] * b[j + 1], s2 += a[j + 2] * b[j + 2], s3 += a[j + 3] * b[j + 3];
    return (s0 + s1) + (s2 + s3);
#endif
}
/* where the next grain starts: within WD of want, the place whose wave is most like the wave at nat, where the
 * grain before it would have gone on. Every second frame is compared: enough to tell, at a quarter of the work.
 * This is the one thing WARP does in a burst, once a grain, and eight clips can do it in the same block: the
 * strength of the wave under the window is carried along from one place to the next, not summed again */
static double wp_find(const sample_t *q, const lp_t *z, double nat, double want)
{
    float ref[WL / 2], cand[WD + WL / 2 + 1], best = -1e30f, e;
    int d, at = 0;
    wp_run(q, z, nat, ref, WL / 2);
    wp_run(q, z, want - WD, cand, WD + WL / 2 + 1);
    e = wp_dot(cand, cand, WL / 2);
    for (d = 0; d <= WD; d++) {
        const float c = wp_dot(ref, cand + d, WL / 2) / sqrtf((e > 0 ? e : 0) + 1e-9f);
        if (c > best)
            best = c, at = d;
        e += cand[d + WL / 2] * cand[d + WL / 2] - cand[d] * cand[d];
    }
    return want - WD + 2 * at;
}

/* The searches spread over blocks (docs/M0-AUDIT.md 129). Every WARP clip starts a grain every WH frames, six
 * blocks, and clips started together search in the same block: eight were 548 us of one block on the Move and
 * nothing in the five after. A grain's start is known before it is due: the clock's place then, and where the grain
 * before will have read to. So a clip whose next grain is due in a later block searches for it now, if this block
 * has not had its two searches already; what it finds is kept as the distance from the clock's place. When the
 * grain is due, a search kept for the same place (the tempo, the pitch and the stretch unchanged) is used; anything
 * else, or none kept, is searched there and then, as before. */
static int g_wpeach = 2, g_wpleft, g_wpdone;          /* searches a block may do early; left this block; done this block */
static void wp_ahead(const sample_t *q, lp_t *z, int n)
{
    const wp_grain *o = &z->w[z->wk];
    const int due = z->wnext > 0 ? z->wnext : 0;
    double want;
    if (z->wpre || !z->won || z->wfresh || !o->on || due < n || o->age + due >= o->len || g_wpleft <= 0)
        return;
    g_wpleft--, g_wpdone++;
    want = fmod(z->wt0 + due * z->tpf, z->wloop) / z->wloop * z->wlen;
    z->wpre_off = wp_find(q, z, o->pos + due * z->wrate, want) - want;
    z->wpre_want = want, z->wpre_rate = z->wrate, z->wpre_ws = z->ws, z->wpre_wlen = z->wlen, z->wpre = 1;
}
/* the next grain's start: the search kept for it when it still fits, else one now */
static double wp_next(const sample_t *q, lp_t *z, double nat, double want)
{
    const int kept = z->wpre && fabs(z->wpre_want - want) < 1 && z->wpre_rate == z->wrate && z->wpre_ws == z->ws && z->wpre_wlen == z->wlen;
    z->wpre = 0;
    g_wpdone += !kept;
    return kept ? want + z->wpre_off : wp_find(q, z, nat, want);
}

/* does the stretch's end meet its start? The step from its last frame to its first is no bigger than the steps the
 * sound takes anyway on either side of the seam */
static int lp_meets(const sample_t *q, double s, double e)
{
    const int a = (int)s, b = (int)e - 1;
    float slope = 0;
    int i;
    if (a < 0 || b >= q->n || b - a < 80)
        return 0;
    for (i = 1; i <= 32; i++)
        slope += fabsf(q->d[a + i] - q->d[a + i - 1]) + fabsf(q->d[b - i + 1] - q->d[b - i]);
    return fabsf(q->d[a] - q->d[b]) <= 3.0f * slope / 64.0f + 1e-4f;
}

static void lp_down(lp_t *z)
{
    if (z->h[0].on && z->h[0].dg >= 0)
        z->h[0].dg = -1.0f / LP_DOWN;
    z->clip = -1;
}

static void lp_start(lp_t *z, int slot, double s, double e, int rev, double pos, double inc, double left, int wait)
{
    lp_head *h = &z->h[0];
    if (h->on) {                                        /* what played goes down from the moment the new one comes up */
        z->h[1] = *h;
        if (z->h[1].dg >= 0)
            z->h[1].dg = -1.0f / LP_DOWN, z->h[1].hold = wait;
    }
    memset(h, 0, sizeof *h);
    h->on = 1, h->slot = slot, h->rev = rev, h->wait = wait, h->s = s, h->e = e, h->pos = pos, h->inc = inc, h->left = left;
    h->dg = 1.0f / LP_UP;
}

void d_loop_drive(int t, int c, double end_ticks, double ticks_per_frame, int n)
{
    lp_t *z = &LP[t];
    z->armed = 1, z->c = c, z->end = end_ticks, z->tpf = ticks_per_frame, z->n = n;
}

float d_loop_pos(int t)
{
    const lp_head *h = &LP[t].h[0];
    const sample_t *sm = &SAM[t][h->slot & (FD_NPAD - 1)];
    if (!h->on || h->dg < 0 || !sm->d || sm->n < 2)
        return -1;
    return (float)((h->rev ? h->e - 1 - h->pos : h->s + h->pos) / sm->n);
}

static void lp_render(int t, float *l, float *r, int n)
{
    lp_t *z = &LP[t];
    const fd_clip *c = z->armed && z->c >= 0 ? &P.t[t].clip[z->c] : 0;
    const float *v = m_au_vals(&P.t[t], z->armed ? z->c : -1);     /* (the clip's own: 574) */
    const float lev0 = z->h[0].on || z->h[1].on || z->w[0].on || z->w[1].on || !c ? z->level : v[LP_LEVEL] * v[LP_LEVEL] * 1.5625f, lev1 = c ? v[LP_LEVEL] * v[LP_LEVEL] * 1.5625f : z->level, levs = (lev1 - lev0) / (float)(n > 0 ? n : 1);     /* from the last block's to this one's, so one clip
                                                                                                                    after another at another LEVEL is no click */
    const int slot = c ? c->au - 1 : -1;
    const sample_t *sm = slot >= 0 && slot < FD_NPAD ? &SAM[t][slot] : 0;
    int i, k;
    if (sm && sm->d && sm->n > 16 && c->len > 0) {
        const int mode = (int)(v[LP_MODE] + 0.5f) % LM_N, rev = v[LP_REV] > 0.5f;
        z->wg = v[LP_FOR] < 0.5f ? WG_DRUMS : WG;
        const double a = c->as < 0 ? 0 : c->as > 0.999f ? 0.999f : c->as, b = c->ae <= a ? 1 : c->ae > FD_AE_MAX ? FD_AE_MAX : c->ae;     /* (past 1: silence after the sound, 565) */
        const double s = a * sm->n, e = b * sm->n, len = e - s > 8 ? e - s : 8;
        const double loop = (double)c->len * FD_SPEED_TICKS[c->speed & 7];
        const double t1 = z->end, t0 = t1 - z->n * z->tpf > 0 ? t1 - z->n * z->tpf : 0;
        const double nat = (double)sm->rate / FD_SR * pow(2.0, (double)lroundf(v[LP_PITCH]) / 12.0);
        const int fresh = z->clip != z->c || z->slot != slot || t1 < z->last;
        lp_head *h = &z->h[0];
        if (mode == LM_WARP) {                          /* as long as the clip, at its own pitch: grains, made below */
            if (h->on && h->dg >= 0)
                lp_down(z);
            if (fresh || !z->won || z->wrev != rev || z->ws != s || z->wlen != len)
                z->wfresh = 1, z->wpre = 0;
            z->won = 1, z->wslot = slot, z->wrev = rev, z->ws = s, z->wlen = len, z->wrate = nat, z->wloop = loop, z->wt0 = t0;
        } else if (mode == LM_REPITCH) {                /* the stretch lasts the clip's length, whatever that does to its pitch */
            z->won = 0;
            const double inc = len * z->tpf / loop, want = fmod(t0, loop) / loop * len;
            if (fresh || !h->on || h->dg < 0 || h->rev != rev || h->left < 1e17 || h->s != s || h->e != e || fabs(h->pos - want) > 16) {
                const double room = rev ? s : sm->n - e;        /* how much of the sound lies past the stretch, the way it is read */
                lp_start(z, slot, s, e, rev, want, inc, 1e18, 0);
                h->seam = room > LP_DOWN * inc + 4 ? SM_PAST : lp_meets(sm, s, e) ? SM_WRAP : SM_EDGE;
            } else
                h->inc = (want + inc * z->n - h->pos) / z->n;       /* on the clock again by the stretch's end: no drift */
        } else {                                        /* a head on every beat of its grid; FREE's only beat is the clip's start */
            const double st = mode == LM_FREE ? loop : FD_STEP * 4.0 / (double)(1 << ((int)(v[LP_GRID] + 0.5f) & 3));
            const double gate = mode == LM_FREE ? 1 : 0.05 + 0.95 * (v[LP_GATE] < 0 ? 0 : v[LP_GATE] > 1 ? 1 : v[LP_GATE]);
            double u = ceil(t0 / st - 1e-9);
            z->won = 0;
            if (mode == LM_FREE) {
                /* FREE's head is started on the clip's first beat, and that alone left a change waiting for the
                 * next turn: another pitch was not heard, and FREE chosen while another mode played was silent,
                 * until the clip came round (docs/M0-AUDIT.md 125). So: its own head takes a new pitch where it
                 * is; and a turn that has no head of FREE's yet is given one now, at the place the head before it
                 * had reached, or with none where the clock puts it */
                const double cyc = floor(t0 / loop + 1e-9);
                const int live = h->on && h->dg >= 0 && !fresh && h->s == s && h->e == e, mine = live && h->left < 1e17 && h->rev == rev && z->fmode == LM_FREE;
                if (mine)
                    h->inc = nat;
                else if (!(u * st < t1) && (z->fmode != LM_FREE || z->fcyc != cyc || fresh || live)) {
                    double at = live ? (h->rev == rev ? h->pos : len - 1 - h->pos)
                        : z->fmode >= 0 && z->fmode != LM_FREE && !fresh ? fmod(t0, loop) / loop * len : fmod(t0, loop) / z->tpf * nat;
                    at = at < 0 ? 0 : at;
                    if (at < len - 64)
                        lp_start(z, slot, s, e, rev, at, nat, len - at, 0);
                    z->fcyc = cyc;
                }
            }
            if (h->on && h->dg >= 0 && (h->left > 1e17 || h->rev != rev))     /* REPITCH's head, or one read the other way: let down */
                lp_down(z);
            for (; u * st < t1; u += 1) {
                const double at = fmod(u * st, loop) / loop * len;
                int wait = (int)((u * st - t0) / z->tpf);
                wait = wait < 0 ? 0 : wait >= z->n ? z->n - 1 : wait;
                lp_start(z, slot, s, e, rev, at, nat, (mode == LM_FREE ? len : st / loop * len) * gate, wait);
                z->fcyc = u;
            }
        }
        z->clip = z->c, z->slot = slot, z->last = t1, z->fmode = mode;
    } else
        lp_down(z), z->won = 0, z->fmode = -1;
    z->armed = 0;
    if (z->won || z->w[0].on || z->w[1].on) {           /* WARP's grains: new ones while it plays, and the last of them out when it stops */
        const sample_t *q = &SAM[t][z->wslot & (FD_NPAD - 1)];
        if (!WHANN[WH])
            for (i = 0; i < WG; i++)
                WHANN[i] = 0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)WG);
        if (!q->d || q->n < 16 || z->wlen < 8)
            z->w[0].on = z->w[1].on = 0;
        else {
            g_voices++;
            wp_ahead(q, z, n);
            for (i = 0; i < n; i++) {
                float y = 0;
                if (z->won && (z->wfresh || z->wnext <= 0)) {
                    wp_grain *o = &z->w[z->wk], *g = &z->w[z->wk ^= 1];
                    const double want = fmod(z->wt0 + i * z->tpf, z->wloop) / z->wloop * z->wlen;
                    /* a first grain starts whole, so the sound's first moment is not faded in; any other where its wave fits */
                    g->pos = z->wfresh || !o->on ? want : wp_next(q, z, o->pos, want);
                    g->len = z->wg ? z->wg : WG, g->age = z->wfresh ? g->len / 2 : 0, g->on = 1;
                    z->wfresh = 0, z->wnext = g->len / 2;
                }
                z->wnext--;
                for (k = 0; k < 2; k++) {
                    wp_grain *g = &z->w[k];
                    if (!g->on)
                        continue;
                    y += WHANN[g->len == WG ? g->age : g->age * (WG / WG_DRUMS)] * wp_rd(q, z, g->pos);
                    g->pos += z->wrate;
                    if (++g->age >= g->len)
                        g->on = 0;
                }
                y *= lev0 + levs * (float)i;
                l[i] += y, r[i] += y;
            }
        }
    }
    for (k = 0; k < 2; k++) {
        lp_head *h = &z->h[k];
        const sample_t *q = &SAM[t][h->slot & (FD_NPAD - 1)];
        if (!h->on)
            continue;
        if (!q->d || q->n < 4) {
            h->on = 0;
            continue;
        }
        g_voices++;
        for (i = 0; i < n; i++) {
            const int lo = h->seam == SM_WRAP ? (int)h->s : 0, hi = h->seam == SM_WRAP ? (int)h->e - 1 : q->n - 1, span = hi - lo + 1;
            double x;
            float y, edge = 1;
            int ix;
            if (h->wait > 0) {
                h->wait--;
                continue;
            }
            if (h->seam == SM_WRAP && h->pos >= h->e - h->s)       /* round the seam: the end meets the start */
                h->pos -= h->e - h->s;
            x = h->rev ? h->e - 1 - h->pos : h->s + h->pos;
            ix = (int)floor(x);
            if (h->seam == SM_EDGE) {                   /* down to nothing by the last frame it can read */
                edge = (float)((h->e - h->s - 1 - h->pos) / (h->inc > 0.01 ? h->inc : 0.01) / LP_EDGE);
                edge = edge > 1 ? 1 : edge;
            }
            if (ix < lo || ix > hi || hi - lo < 4 || edge <= 0) {      /* past the sound's own end */
                h->on = 0;
                break;
            }
            {
#define LPX(j) q->d[h->seam == SM_WRAP ? lo + ((j) - lo + span) % span : (j) < lo ? lo : (j) > hi ? hi : (j)]
                const float f = (float)(x - ix), y0 = LPX(ix - 1), y1 = q->d[ix], y2 = LPX(ix + 1), y3 = LPX(ix + 2);
#undef LPX
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                y = ((c3 * f + c2) * f + c1) * f + y1;
            }
            if (h->hold > 0)
                h->hold--;
            else if (h->dg != 0) {
                h->g += h->dg;
                if (h->g >= 1)
                    h->g = 1, h->dg = 0;
                else if (h->g <= 0) {
                    h->on = 0;
                    break;
                }
            }
            y *= h->g * (lev0 + levs * (float)i) * edge;
            l[i] += y, r[i] += y;
            h->pos += h->inc, h->left -= h->inc;
            if (h->left <= LP_DOWN * h->inc && h->dg >= 0)      /* its piece is nearly played: down before the next one's sound is reached */
                h->dg = -1.0f / LP_DOWN;
        }
    }
    z->level = lev1;
}

/* ------------------------------------------------------------------ the calls */
/* How many times each pad of a kit has been struck, counted round in a byte: for a picture that lights a pad as it
 * sounds, whatever played it (a sequencer, TUMBLE, another track's notes, the keys) */
static uint8_t g_hits[FD_NT][FD_NPAD];
int d_pad_hits(int t, int slot) { return g_hits[t & (FD_NT - 1)][slot & (FD_NPAD - 1)]; }

/* ------------------------------------------------------------------ a kit's pad struck (docs/M0-AUDIT.md 82)
 * A pad holds one layer or several (core.h). Which of them a hit sounds, and how much of each, is worked out here,
 * once a hit; each that sounds is then a note on a device of its own, with its own locks and what follows its own
 * sources, and goes out the pad's way (d_pad_out). A layer that is muted or holds nothing is passed over by every
 * mode. A layer heard alone (soloed) is the other way about: while any is, those sound on every hit, whole, whatever
 * the mode, since that is for listening to a layer and not for playing. */
static uint8_t g_lhits[FD_NT][FD_NSLOT];                /* how many times each place has sounded, counted round in a byte */
static uint8_t g_turn[FD_NT][FD_NPAD];                  /* CYCLE: which of the pad's layers that are there sounds next */
static uint8_t g_was[FD_NT][FD_NPAD];                   /* RANDOM: one more than the layer drawn last; 0: none yet */
static uint8_t g_lvel[FD_NT][FD_NPAD];                  /* how hard the pad was last struck */
static uint32_t g_lrng = 0x2545F491u;
int d_lay_hits(int t, int slot) { return g_lhits[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)]; }
int d_pad_vel(int t, int pad) { return g_lvel[t & (FD_NT - 1)][pad & (FD_NPAD - 1)]; }
void d_lay_rewind(int t) { memset(g_turn[t & (FD_NT - 1)], 0, sizeof g_turn[0]), memset(g_was[t & (FD_NT - 1)], 0, sizeof g_was[0]); }
/* the pad's layers that are there to be played: not muted, and holding something. live: which they are, in order */
static int lay_live(const fd_track *tr, int pad, int *live)
{
    const int n = m_lay_n(tr, pad);
    int i, nl = 0;
    for (i = 0; i < n; i++) {
        const fd_slot *q = &tr->slot[m_lay_slot(tr, pad, i)];
        if (q->lay[LA_MUTE] <= 0.5f && !m_pad_empty(q))
            live[nl++] = i;
    }
    return nl;
}
int d_lay_next(int t, int pad)
{
    const fd_track *tr = &P.t[t & (FD_NT - 1)];
    int live[FD_NLAY];
    const int nl = lay_live(tr, pad &= FD_NPAD - 1, live);
    return nl ? live[g_turn[t & (FD_NT - 1)][pad] % nl] : -1;
}
/* one of the pad's routing's values as this hit finds it: what its step locked, else where it stands with what the
 * hand is doing added (a macro that holds it has already put it where it stands) */
int pad_ch(int t, int slot)                             /* the place of the note of the pad a kit's slot belongs to (md_each: 807) */
{
    const int pad = m_slot_pad(&P.t[t], slot);
    return pad >= 0 ? md_each_of(t, 36 + pad) : 0;
}
static float strip_now(int t, const fd_slot *ps, int id, const fd_clip *c, int step)
{
    float v = ps->strip[id], add[PS_NP] = { 0 }, sv[PS_NP];
    int i;
    memcpy(sv, ps->strip, sizeof sv);
    if (md_mod(t, ps->sid, sv, PS_NP))                  /* where the modulators have it now (docs/DEVICES-PLAN.md 1.2) */
        v = sv[id];
    {
        fd_lock ek[FD_NL];
        const int en = d_locks_now(t, c, step, ek);
        for (i = 0; i < en; i++)
            if (ek[i].inst == ps->sid && ek[i].param == id)
                return ek[i].v < 0 ? 0 : ek[i].v > 1 ? 1 : ek[i].v;
    }
    if (P.t[t].nmap && (md_live(t, ps->sid, add, PS_NP, pad_ch(t, (int)(ps - P.t[t].slot))) >> id & 1u))
        v += add[id];
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
/* SEQUENCE: the layers of a hit that are still to come. Each waits its frames out and then sounds as the hit would
 * have sounded it, at the block its time falls in. A pad silenced, or the track let go, takes its waiting ones along */
#define NSQ 48
static struct { int left; const fd_clip *c; int16_t step; int8_t t, semis; uint8_t slot, pitch, vel; } SQ[NSQ];
static int nsq;
static void sq_drop(int t, int how)                     /* how: -1 all of the track's; -2 those of pads not heard; else those of the other pads of that choke group but pad (how / 64 - 1) */
{
    int i;
    for (i = 0; i < nsq; i++) {
        const int pad = m_slot_pad(&P.t[SQ[i].t], SQ[i].slot);
        if (SQ[i].t != t)
            continue;
        if (how == -1 || pad < 0 || (how == -2 && !m_pad_heard(&P.t[t], pad))
            || (how >= 0 && pad != how / 64 - 1 && (int)(P.t[t].slot[pad].strip[PS_CHOKE] + 0.5f) == how % 64))
            SQ[i--] = SQ[--nsq];
    }
}
static int sq_waits(int t, int pad)
{
    int i, n = 0;
    for (i = 0; i < nsq; i++)
        n += SQ[i].t == t && m_slot_pad(&P.t[t], SQ[i].slot) == pad;
    return n;
}
/* ------------------------------------------------------------------ an instrument from outside on a kit's pad (device.h, FD_DEV_PAD)
 * Each place of a kit that holds one (SRC_EXT) has a state of its own, found by the device's id as a synth track's is,
 * taken from memory made ready by another thread (pool.c) and given back when the place holds another device. A hit is
 * a note on it: 60 moved by the pad's PITCH, with the step's locks on it and what follows a source, as a synth track's
 * note has them; the pad's note ending ends it. What it makes goes out the pad's way (d_pad_out), as a drum synth's. */
static const fd_inclass *xp_class(const fd_track *k, int s) { return k->type == TY_KIT && k->slot[s].src == SRC_EXT ? r_inclass(k->slot[s].eng) : 0; }
static in_at *xp(int t, int s)
{
    const fd_track *k = &P.t[t];
    const fd_inclass *c = xp_class(k, s);
    in_at *q = &XPT[t][s];
    if (q->cls == c && q->id == k->slot[s].id && (q->st || !c))
        return q;
    if (q->st) {                                        /* another device now: the one before gives its state back */
        if (d_drop_hook)
            d_drop_hook(q->cls, q->st);
        d_trash(q->st), q->st = 0;
    }
    q->cls = c, q->id = k->slot[s].id, XPN[t][s] = 0;
    if (c)
        q->st = pool_take(pool_of(c->state_size));
    return q;
}
static fd_inctx xp_ctx(int t, int s)
{
    static float G[FD_NSYNV];                           /* (its values where the track's modulators have them now: good for the one call) */
    const fd_slot *sl = &P.t[t].slot[s];
    fd_inctx x = { FD_SR, P.bpm, 0, sl->x, { 0, 0 }, q_song_tick() >= 0, fmaxf(md_expr(t, XS_PRESS), md_each_press(t, pad_ch(t, s))), 0, REST, REST };        /* (a pad's: its own note's pressure too, 807) */
    x.beats = x.playing ? x_beats() : 0;
    memcpy(G, sl->x, sizeof G);
    if (md_mod(t, sl->id, G, FD_NSYNV) | md_hand_add(t, sl->id, G, FD_NSYNV, pad_ch(t, s) ? fmaxf(md_expr(t, XS_PRESS), md_each_press(t, pad_ch(t, s))) : md_expr(t, XS_PRESS)))
        x.v = G;
    return x;
}
static void xp_on(int t, int s, int vel, float share, const fd_clip *c, int step)
{
    const in_at *q = xp(t, s);
    const fd_slot *sl = &P.t[t].slot[s];
    float lv[FD_NINSTV], add[FD_NINSTV];
    uint32_t lw[FD_NINSTV / 32], mw[FD_NINSTV / 32];
    const int p = 60 + (int)lroundf(fd_kit_semis), pitch = p < 0 ? 0 : p > 127 ? 127 : p;
    int i;
    if (!q->st)
        return;
    locks_of(t, c, step, sl->id, lv, lw);
    md_offs_wide(add, FD_NINSTV), d_now_note(t, sl->id, c, step, add, FD_NINSTV, 0);
    memset(mw, 0, sizeof mw);
    {
        for (i = 0; i < FD_NINSTV; i++)
            mw[i >> 5] |= (uint32_t)(add[i] != 0) << (i & 31);
    }
    const fd_inctx x0 = xp_ctx(t, s);
    for (i = 0; i < FD_NINSTV; i++)                     /* what follows a source lands where the source puts it, for this note; a step's own lock comes first */
        if (((mw[i >> 5] & ~lw[i >> 5]) >> (i & 31)) & 1u) {
            const float v = x0.v[i] + add[i];
            lv[i] = v < 0 ? 0 : v > 1 ? 1 : v, lw[i >> 5] |= 1u << (i & 31);
        }
    {
        const fd_noteon on = { pitch, vel < 1 ? 1 : vel > 127 ? 127 : vel, 0, lw[0], lv, lw, 0 };
        const fd_inctx x = xp_ctx(t, s);
        if (XPN[t][s] && XPN[t][s] - 1 != pitch)        /* (struck again at another pitch: the note before is let go, or nothing would end it) */
            q->cls->note_off(q->st, &x, XPN[t][s] - 1);
        XPG[t][s] = share, XPN[t][s] = (uint8_t)(pitch + 1);
        q->cls->note_on(q->st, &x, &on);
    }
}
static void xp_off(int t, int pad)                      /* the pad's note ends: each of its places' */
{
    int i;
    for (i = 0; i < m_lay_n(&P.t[t], pad); i++) {
        const int s = m_lay_slot(&P.t[t], pad, i);
        const in_at *q = s >= 0 ? &XPT[t][s] : 0;
        if (q && q->st && XPN[t][s]) {
            const fd_inctx x = xp_ctx(t, s);
            q->cls->note_off(q->st, &x, XPN[t][s] - 1);
            XPN[t][s] = 0;
        }
    }
}
/* how: -1 every place of the track's; -2 those of pads not heard; else those of the pads of choke group how % 64 but pad (how / 64 - 1) */
static void xp_hush(int t, int how)
{
    int s;
    for (s = 0; s < FD_NSLOT; s++) {
        const in_at *q = &XPT[t][s];
        const int pad = m_slot_pad(&P.t[t], s);
        if (!q->st)
            continue;
        if (how == -1 || (how == -2 && pad >= 0 && !m_pad_heard(&P.t[t], pad))
            || (how >= 0 && pad >= 0 && pad != how / 64 - 1 && (int)(P.t[t].slot[pad].strip[PS_CHOKE] + 0.5f) == how % 64))
            q->cls->all_off(q->st), XPN[t][s] = 0;
    }
}
static void xp_trigless(int t, const fd_clip *c, int step)       /* a step's locks with no note: what its places are sounding takes them */
{
    int s;
    for (s = 0; s < FD_NSLOT; s++) {
        const in_at *q = &XPT[t][s];
        float lv[FD_NINSTV];
        uint32_t lw[FD_NINSTV / 32], m;
        if (!q->st || (!q->cls->lock && !q->cls->lockw))
            continue;
        m = locks_of(t, c, step, P.t[t].slot[s].id, lv, lw);
        if (q->cls->lockw) {
            if (locks_any(lw))
                q->cls->lockw(q->st, lw, lv);
        } else if (m)
            q->cls->lock(q->st, m, lv);
    }
}
static int xp_render(int t, int n)
{
    static float one[2][MAXN];
    int s, i, live = 0;
    for (s = 0; s < FD_NSLOT; s++) {
        const in_at *q = xp(t, s);                      /* (a place that holds another device now gives its state back here) */
        fd_inctx x;
        if (!q->st)
            continue;
        memset(one[0], 0, sizeof(float) * (size_t)n), memset(one[1], 0, sizeof(float) * (size_t)n);
        x = xp_ctx(t, s);
        live += q->cls->render(q->st, &x, one[0], one[1], n);
        if (XPG[t][s] < 0.999f)
            for (i = 0; i < n; i++)
                one[0][i] *= XPG[t][s], one[1][i] *= XPG[t][s];
        d_pad_out(t, s, one[0], one[1], n);
    }
    return live;
}
static void lay_one(int t, int slot, int pitch, int vel, float share, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    g_lhits[t][slot]++;
    md_note(t, slot, tr->slot[slot].id, &vel);
    if (tr->slot[slot].src == SRC_DRUM) e_drum(t, slot, vel, share, c, step);
    else if (tr->slot[slot].src == SRC_EXT) xp_on(t, slot, vel, share, c, step);
    else smp_on(t, slot, pitch, vel, share, c, step);
}
/* the pad's own pitch as this hit finds it: what its step locked, else what a clip's lane holds, else where it stands, by its knob or by the timeline's lane
 * (to the semitone, as the knob goes: 811). Semitones */
static float pad_semis(int t, const fd_slot *ps, const fd_clip *c, int step)
{
    fd_lock ek[FD_NL];
    float sv[PS_NP], v;
    int i, en;
    memcpy(sv, ps->strip, sizeof sv);
    v = d_tl_base(t, ps->sid, sv, PS_NP) ? roundf(sv[PS_PITCH]) : sv[PS_PITCH];
    en = d_locks_now(t, c, step, ek);
    for (i = 0; i < en; i++)
        if (ek[i].inst == ps->sid && ek[i].param == PS_PITCH)
            v = ek[i].v;
    return v < -48 ? -48 : v > 48 ? 48 : v;
}
static void kit_hit(int t, int pad, int pitch, int vel, const fd_clip *c, int step, int only);
/* only: under 0, the pad as it is played; else that one of its layers by itself, whole, whatever the mode */
static void kit_on(int t, int pad, int pitch, int vel, const fd_clip *c, int step, int only)
{
    const float was = fd_kit_semis;
    fd_kit_semis += pad_semis(t, &P.t[t].slot[pad], c, step);
    kit_hit(t, pad, pitch, vel, c, step, only);
    fd_kit_semis = was;
}
static void kit_hit(int t, int pad, int pitch, int vel, const fd_clip *c, int step, int only)
{
    const fd_track *tr = &P.t[t];
    const fd_slot *ps = &tr->slot[pad];
    const int n = m_lay_n(tr, pad), group = (int)(ps->strip[PS_CHOKE] + 0.5f), mode = (int)(ps->strip[PS_MODE] + 0.5f);
    int live[FD_NLAY], nl, i, solo = 0;
    float sh[FD_NLAY] = { 0 };
    g_hits[t][pad]++, g_lvel[t][pad] = (uint8_t)vel;
    d_now_note(t, ps->sid, c, step, 0, 0, 0);
    if (group)                                          /* its choke group's other pads fall silent */
        smp_choke(t, group, pad), e_choke(t, group, pad), xp_hush(t, (pad + 1) * 64 + (group & 63)), sq_drop(t, (pad + 1) * 64 + (group & 63));
    nl = lay_live(tr, pad, live);
    for (i = 0; i < n; i++)
        solo |= tr->slot[m_lay_slot(tr, pad, i)].lay[LA_SOLO] > 0.5f;
    if (only >= 0) {
        if (only < n)
            sh[only] = 1;
    } else if (solo) {
        for (i = 0; i < n; i++)
            sh[i] = tr->slot[m_lay_slot(tr, pad, i)].lay[LA_SOLO] > 0.5f;
    } else if (!nl)
        ;                                               /* every layer muted or empty: nothing */
    else if (mode == PM_VEL) {
        /* inside its range a layer is whole. Past an end it falls away over the fade (up to 24 strengths either
         * side of the end), so two ranges that meet cross over; an end at the very bottom or top has nothing to
         * cross with and is plain. Ranges may leave a gap, where nothing sounds, or overlap, where both do */
        const float f = strip_now(t, ps, PS_FADE, c, step) * 24.0f;
        for (i = 0; i < nl; i++) {
            const fd_slot *q = &tr->slot[m_lay_slot(tr, pad, live[i])];
            const float lo = q->lay[LA_LO] * 127.0f, hi = q->lay[LA_HI] * 127.0f, v = (float)vel;
            float a = lo <= 1 || f < 0.5f ? (float)(v >= lo - 0.5f) : (v - (lo - f)) / (2 * f), b = hi >= 126.5f || f < 0.5f ? (float)(v <= hi + 0.5f) : (hi + f - v) / (2 * f);
            a = a < 0 ? 0 : a > 1 ? 1 : a, b = b < 0 ? 0 : b > 1 ? 1 : b;
            sh[live[i]] = sqrtf(a * b);                 /* (as loud as the square root of its share: two that cross keep the loudness between them) */
        }
    } else if (mode == PM_CYCLE) {
        const int turn = g_turn[t][pad] % nl;
        sh[live[turn]] = 1;
        g_turn[t][pad] = (uint8_t)((turn + 1) % nl);
    } else if (mode == PM_RANDOM) {
        int pool[FD_NLAY], np = 0, pick;
        float sum = 0, r;
        for (i = 0; i < nl; i++)
            if (tr->slot[m_lay_slot(tr, pad, live[i])].lay[LA_CHANCE] > 0.005f)
                pool[np++] = live[i];
        if (ps->strip[PS_NOREP] > 0.5f && np > 1)      /* never the same twice running, while there is another to draw */
            for (i = 0; i < np; i++)
                if (pool[i] + 1 == g_was[t][pad]) {
                    pool[i] = pool[--np];
                    break;
                }
        for (i = 0; i < np; i++)
            sum += tr->slot[m_lay_slot(tr, pad, pool[i])].lay[LA_CHANCE];
        g_lrng = g_lrng * 1664525u + 1013904223u;
        r = (float)(g_lrng >> 8) / 16777216.0f * sum;
        for (i = 0, pick = np ? pool[np - 1] : -1; i < np; i++)
            if ((r -= tr->slot[m_lay_slot(tr, pad, pool[i])].lay[LA_CHANCE]) <= 0) {
                pick = pool[i];
                break;
            }
        if (pick >= 0)
            sh[pick] = 1, g_was[t][pad] = (uint8_t)(pick + 1);
    } else if (mode == PM_MORPH && nl > 1) {
        const float pos = strip_now(t, ps, PS_MORPH, c, step) * (float)(nl - 1);
        const int i0 = (int)pos > nl - 2 ? nl - 2 : (int)pos;
        const float fr = pos - (float)i0;
        sh[live[i0]] = sqrtf(1 - fr), sh[live[i0 + 1]] = sqrtf(fr);
    } else                                              /* STACK, and MORPH with one layer to stand on */
        for (i = 0; i < nl; i++)
            sh[live[i]] = 1;
    for (i = 0; i < n; i++)
        if (sh[i] > 0.0005f) {
            const int s = m_lay_slot(tr, pad, i);
            const int wait = mode == PM_SEQ && only < 0 && !solo ? (int)(tr->slot[s].lay[LA_AFTER] * FD_LAY_AFTER_S * FD_SR) : 0;
            if (wait >= MAXN && nsq < NSQ) {            /* SEQUENCE: it comes after (a wait shorter than a block is none) */
                SQ[nsq].left = wait, SQ[nsq].c = c, SQ[nsq].step = (int16_t)step, SQ[nsq].t = (int8_t)t, SQ[nsq].semis = (int8_t)fd_kit_semis;
                SQ[nsq].slot = (uint8_t)s, SQ[nsq].pitch = (uint8_t)pitch, SQ[nsq].vel = (uint8_t)vel, nsq++;
            } else
                lay_one(t, s, pitch, vel, sh[i], c, step);
        }
}
/* before a stretch of n frames is made: the waiting layers whose time falls in it sound */
static void sq_run(int n)
{
    int i;
    for (i = 0; i < nsq; i++)
        if ((SQ[i].left -= n) <= 0) {
            const int t = SQ[i].t, slot = SQ[i].slot, pad = m_slot_pad(&P.t[t], slot);
            const float was = fd_kit_semis;
            if (P.t[t].type == TY_KIT && pad >= 0 && !m_pad_empty(&P.t[t].slot[slot]) && P.t[t].slot[slot].lay[LA_MUTE] <= 0.5f) {
                fd_kit_semis = (float)SQ[i].semis;
                lay_one(t, slot, SQ[i].pitch, SQ[i].vel, 1, SQ[i].c, SQ[i].step);
                fd_kit_semis = was;
            }
            SQ[i--] = SQ[--nsq];
        }
}
/* ------------------------------------------------------------------ a pad baked (core.h) */
static struct { float *buf, *bufr; int cap, n, last, quiet, state, t, pad, mode, off, ch, vel, tail, dry; } BK;
static int g_bake_to;
int d_bake_start(int t, int pad, int mode, float *buf, int cap, int ch, int vel, int tail)
{
    if (BK.state || !buf || cap < FD_SR || P.t[t &= FD_NT - 1].type != TY_KIT)
        return 0;
    memset(&BK, 0, sizeof BK);
    BK.buf = buf, BK.ch = ch == 2 ? 2 : 1, BK.bufr = ch == 2 ? buf + cap + 4 : 0, BK.cap = cap, BK.t = t, BK.pad = pad &= FD_NPAD - 1;
    BK.mode = mode != 0, BK.vel = vel < 1 ? 1 : vel > 127 ? 127 : vel, BK.tail = tail, BK.state = 1;
    g_bake_to = 0;
    kit_on(t, pad, 36 + pad, BK.vel, 0, 0, -1);
    return 1;
}
int d_bake(int *t, int *pad, int *mode, const float **buf, int *frames)
{
    if (t) *t = BK.t;
    if (pad) *pad = BK.pad;
    if (mode) *mode = BK.mode;
    if (buf) *buf = BK.buf;
    if (frames) *frames = BK.last ? (BK.last + FD_SR / 20 > BK.n ? BK.n : BK.last + FD_SR / 20) : 0;
    return BK.state;
}
int d_bake_ch(const float **right) { if (right) *right = BK.bufr; return BK.ch ? BK.ch : 1; }
int d_bake_vel(void) { return BK.vel ? BK.vel : 127; }
/* the pad the baked sound is to go to when it is not the pad struck (docs/M0-AUDIT.md 88): kept as one more than it */
void d_bake_dest(int pad) { g_bake_to = pad + 1; }
int d_bake_to(void) { return g_bake_to - 1; }
float *d_bake_take(void)
{
    float *b = BK.buf;
    memset(&BK, 0, sizeof BK);
    return b;
}
/* after the mix of a stretch is made: what the baker is to keep of it is kept. It ends once what it keeps has been
 * silent four tenths of a second with no layer still to come, or its memory is full; and, of the whole mix with a
 * tail asked for, once that many frames have passed since the pad's own sound ended */
static void bake_tap(const float *l, const float *r, int n)
{
    const int m = BK.n + n > BK.cap ? BK.cap - BK.n : n, waits = sq_waits(BK.t, BK.pad);
    float pk = 0;
    int i;
    for (i = 0; i < m; i++) {
        float x, y;
        if (BK.mode && BK.bufr)
            BK.buf[BK.n + i] = l[i], BK.bufr[BK.n + i] = r[i];
        else if (BK.mode)
            BK.buf[BK.n + i] = (l[i] + r[i]) * 0.5f;
        x = fabsf(BK.buf[BK.n + i]), y = BK.bufr ? fabsf(BK.bufr[BK.n + i]) : 0;
        if (x > pk) pk = x;
        if (y > pk) pk = y;
    }
    BK.n += m > 0 ? m : 0;
    if (BK.n >= FD_SR && !BK.off)                       /* a sound that lasts as long as it is held is held a second */
        BK.off = 1, d_note_off(BK.t, 36 + BK.pad);
    if (pk > 0.0001f || waits)
        BK.quiet = 0, BK.last = pk > 0.0001f ? BK.n : BK.last;
    else
        BK.quiet += n;
    if (BK.n >= BK.cap || (BK.quiet > FD_SR * 2 / 5 && !(BK.mode && BK.tail >= 0 && BK.dry)))
        BK.state = 2;                                   /* (a tail of a set length is kept whole, silent stretches and all: an echo may come after one) */
    else if (BK.mode && BK.tail >= 0 && BK.dry && !waits && BK.n >= BK.dry + BK.tail + 256)
        BK.last = BK.n, BK.state = 2;                   /* the tail asked for is in: what still rings is left out */
}
float fd_kit_semis;
void d_pad_pitched(int t, int pad, int semis, int vel)
{
    if (P.t[t &= FD_NT - 1].type != TY_KIT || vel <= 0)
        return;
    fd_kit_semis = (float)semis;
    kit_on(t, pad & (FD_NPAD - 1), 36 + (pad & (FD_NPAD - 1)), vel > 127 ? 127 : vel, 0, 0, -1);
    fd_kit_semis = 0;
}
void d_lay_hear(int t, int pad, int layer, int vel)
{
    if (P.t[t &= FD_NT - 1].type == TY_KIT && vel > 0)
        kit_on(t, pad & (FD_NPAD - 1), 36 + (pad & (FD_NPAD - 1)), vel > 127 ? 127 : vel, 0, 0, layer);
}

/* a synth track's newest note, for a page's envelopes (docs/M0-AUDIT.md 115): the frame it began on and the frame it was let go on */
static uint64_t g_clockf, g_non[FD_NT], g_noff[FD_NT];
static uint8_t g_npitch[FD_NT];
static uint32_t g_lnn[FD_NT];                           /* any track's newest note (d_note_last): how many, which, how hard, held */
static uint8_t g_lnp[FD_NT], g_lnv[FD_NT], g_lnh[FD_NT], g_lnk[FD_NT];      /* (lnk: the key it was struck at, where it is another pitch by now: 809) */
void d_note_went(int t, int key, int pitch)
{
    if (g_lnk[t &= FD_NT - 1] == (uint8_t)key && g_lnh[t])
        g_lnp[t] = (uint8_t)pitch;
}
uint32_t d_note_last(int t, int *pitch, int *vel, int *held)
{
    t &= FD_NT - 1;
    *pitch = g_lnp[t], *vel = g_lnv[t], *held = g_lnh[t];
    return g_lnn[t];
}
float d_note_age(int t, float *rel)
{
    t &= FD_NT - 1;
    *rel = g_noff[t] ? (float)(g_clockf - g_noff[t]) / FD_SR : -1;
    return g_non[t] ? (float)(g_clockf - g_non[t]) / FD_SR : -1;
}
uint64_t d_clock(void) { return g_clockf; }
uint64_t d_note_frame(int t) { return g_non[t & (FD_NT - 1)] ? g_non[t & (FD_NT - 1)] - 1 : 0; }
#define NLT (FD_NLM + 2 * FD_NAL)                         /* a clip's lanes, the timeline's under them, and the timeline's let go (516) */
static struct { uint8_t n, any; int16_t step; uint32_t inst[NLT]; uint8_t par[NLT], act[NLT], tl[NLT]; float v[NLT]; } LNS[FD_NT];
/* The notes that have something of their own on a value: what their velocity and their random sources gave (own), or a pressure of their own. The track's
 * wheels, bend, pressure and modulators are in the values every voice reads (ctx_of); these add their own to that, and are told where it has it whenever that has
 * moved, by a lock for that note alone (md_lk). A value a step locked is the step's to the note's end; one a clip's lane holds is the lane's until it lets go */
#define HN 16
#define HP FD_NINSTV                                    /* (every value may be one of a note's own: one there was no place for would stand still where it was struck) */
typedef struct { uint8_t on, down, pitch, ch, n, par[HP]; float own[HP], last[HP]; uint32_t id; uint64_t at; } hnote;     /* id: the note's number (md_nid), which its voices keep; last: what they were told, NAN: to be told; down: its key is */
static hnote HND[FD_NT][HN];
static uint8_t g_hn[FD_NT];
static uint32_t g_nid;
static void hand_none(int t) { memset(HND[t], 0, sizeof HND[t]), g_hn[t] = 0; }
static int one_a_key(int e) { return e == EN_TONE || e == EN_ELASTI || e == EN_QUARTET || e == EN_STRUM; }      /* (these know a note by its key alone: struck again, it is the new one's) */
int d_locks_now(int t, const fd_clip *c, int step, fd_lock *out)
{
    int j, n = 0;
    if (c)
        return m_locks_at(c, step, out, 1);
    for (j = 0; j < LNS[t].n; j++)
        if (LNS[t].act[j] && !LNS[t].tl[j])
            out[n].step = (uint8_t)(LNS[t].step < 0 ? 0 : LNS[t].step), out[n].inst = LNS[t].inst[j], out[n].param = LNS[t].par[j], out[n++].v = LNS[t].v[j];
    return n;
}
int d_lane_has(int t, int par)                          /* a clip's lane holds that value of the instrument now */
{
    int j;
    for (j = 0; j < LNS[t].n; j++)
        if (LNS[t].act[j] && !LNS[t].tl[j] && LNS[t].inst[j] == P.t[t].id_src && LNS[t].par[j] == par)
            return 1;
    return 0;
}
static void tell(const in_at *q, const uint32_t *lw, const float *lv)
{
    if (q->cls->lockw) q->cls->lockw(q->st, lw, lv);
    else if (q->cls->lock && lw[0]) q->cls->lock(q->st, lw[0], lv);
}
/* A voice may have gone on to another key without beginning again (a slide; in MONO, the key before): what the note it was had of its own is given back, and
 * what the others have is told again, to whichever it is now. but: values that are no business of this (a step holds them) */
static void hand_went(int t, const in_at *q, const hnote *was, const uint32_t *but)
{
    float lv[FD_NINSTV];
    uint32_t lw[FD_NINSTV / 32] = { 0 };
    int i, k;
    for (i = 0; i < was->n; i++) {
        const int p = was->par[i];
        if (!d_lane_has(t, p) && !(but && (but[p >> 5] >> (p & 31) & 1u)))
            lw[p >> 5] |= 1u << (p & 31), lv[p] = NAN;
    }
    md_lkp = MD_BACK;
    tell(q, lw, lv);
    md_lkp = -1;
    for (k = 0; k < HN; k++)
        for (i = 0; i < HND[t][k].n && HND[t][k].on && HND[t][k].id != was->id; i++)
            HND[t][k].last[i] = NAN;
}
static void hand_note(int t, int pitch, int ch, const uint32_t *held, const float *own, const float *lv, const uint32_t *lw)
{
    uint8_t pp[HP];
    float pa[HP];
    hnote *h = 0;
    int i, j, n = 0;
    const int pn = md_own_press(t, P.t[t].id_src, ch, pa, pp, HP);
    uint8_t par[HP];
    for (i = 0; i < FD_NINSTV && n < HP; i++)
        if (own[i] != 0 && !((held[i >> 5] >> (i & 31)) & 1u))
            par[n++] = (uint8_t)i;
    for (j = 0; j < pn; j++) {
        for (i = 0; i < n && par[i] != pp[j]; i++)
            ;
        if (i == n && n < HP && !((held[pp[j] >> 5] >> (pp[j] & 31)) & 1u))
            par[n++] = pp[j];
    }
    for (i = 0; i < HN && !h && one_a_key(P.t[t].engine); i++)
        if (HND[t][i].on && HND[t][i].pitch == pitch)
            h = &HND[t][i];
    if (!n) {
        if (h)
            h->on = 0, g_hn[t]--;
        return;
    }
    for (i = 0; i < HN && !h; i++)
        if (!HND[t][i].on)
            h = &HND[t][i];
    if (!h)                                             /* all taken: the one let go longest ago, else the oldest */
        for (h = &HND[t][0], i = 1; i < HN; i++)
            if (HND[t][i].down < h->down || (HND[t][i].down == h->down && HND[t][i].at < h->at))
                h = &HND[t][i];
    g_hn[t] += !h->on;
    h->on = h->down = 1, h->pitch = (uint8_t)pitch, h->ch = (uint8_t)ch, h->n = (uint8_t)n, h->at = g_clockf, h->id = md_nid;
    for (i = 0; i < n; i++)
        h->par[i] = par[i], h->own[i] = own[par[i]], h->last[i] = d_lane_has(t, par[i]) || !((lw[par[i] >> 5] >> (par[i] & 31)) & 1u) ? NAN : lv[par[i]];
}
static void d_follow(int t, const in_at *q, const fd_inctx *x)     /* every stretch, before the instrument sounds */
{
    int k, i, j;
    if (!g_hn[t])
        return;
    if (!g_said[t]) {                                   /* nothing sounds any more */
        hand_none(t);
        return;
    }
    for (k = 0; k < HN; k++) {
        hnote *h = &HND[t][k];
        float lv[FD_NINSTV], pa[HP];
        uint8_t pp[HP];
        uint32_t lw[FD_NINSTV / 32] = { 0 };
        int pn, any = 0;
        if (!h->on)
            continue;
        pn = md_own_press(t, P.t[t].id_src, h->ch, pa, pp, HP);
        for (i = 0; i < h->n; i++) {
            const int p = h->par[i];
            float v = x->v[p] + h->own[i], pr = 0;
            if (d_lane_has(t, p)) {
                h->last[i] = NAN;
                continue;
            }
            for (j = 0; j < pn; j++)
                pr += pp[j] == p ? pa[j] : 0;
            v += pr;
            if (h->own[i] == 0 && pr == 0 && h->last[i] != h->last[i])     /* (nothing of its own yet: the track's value, unlocked) */
                continue;
            v = v < 0 ? 0 : v > 1 ? 1 : v;
            if (!(fabsf(v - h->last[i]) <= 0.0005f))
                h->last[i] = v, lv[p] = v, lw[p >> 5] |= 1u << (p & 31), any = 1;
        }
        if (!any)
            continue;
        md_lkp = h->pitch, md_lkc = h->ch, md_lki = h->id, md_lkn = 0;
        tell(q, lw, lv);
        md_lkp = -1;
        if (md_lkn)
            continue;
        if (!h->down && g_clockf - h->at > FD_SR)       /* no voice is that note any more (the first second: a strum's string may be still to come) */
            h->on = 0, g_hn[t]--;
        else                                            /* .. or not now, and it is told until one is: the string, or the key a voice goes back to */
            for (i = 0; i < h->n; i++)
                if (lw[h->par[i] >> 5] >> (h->par[i] & 31) & 1u)
                    h->last[i] = NAN;
    }
}
void d_note_on(int t, int pitch, int vel, const fd_clip *c, int step, int slide)
{
    const fd_track *tr = &P.t[t];
    if (tr->type == TY_SYNTH)
        g_non[t] = g_clockf + 1, g_noff[t] = 0, g_npitch[t] = (uint8_t)pitch;
    if (tr->type == TY_AUDIO || tr->type == TY_EMPTY)   /* no notes: its clips are sound already. Or no instrument to play them */
        return;
    g_lnn[t]++, g_lnp[t] = g_lnk[t] = (uint8_t)pitch, g_lnv[t] = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), g_lnh[t] = 1;
    if (tr->type == TY_SYNTH) {
        const in_at *q = inst(t);
        if (q->st) {
            float lv[FD_NINSTV], add[FD_NINSTV], pa[HP];
            uint32_t lw[FD_NINSTV / 32], held[FD_NINSTV / 32] = { 0 };
            uint8_t pp[HP];
            hnote was = { 0 };
            fd_inctx x;
            const int ch = md_each_of(t, pitch);
            int i, pn;
            md_nid = ++g_nid ? g_nid : ++g_nid;
            for (i = 0; i < HN && slide && g_hn[t]; i++)        /* (the note a slide goes on from: the newest) */
                if (HND[t][i].on && (!was.on || HND[t][i].id > was.id))
                    was = HND[t][i];
            {                                           /* (what the step itself locks, apart from what a lane holds there) */
                fd_lock ek[FD_NL];
                const int en = c ? m_locks_at(c, step, ek, 0) : 0;
                for (i = 0; i < en; i++)
                    if (ek[i].inst == tr->id_src && ek[i].param < FD_NINSTV)
                        held[ek[i].param >> 5] |= 1u << (ek[i].param & 31);
            }
            locks_of(t, c, step, tr->id_src, lv, lw);
            md_note(t, 0, tr->id_src, &vel);            /* what follows a source lands where the source puts it, for this note (docs/M0-AUDIT.md 80): as a lock would, and a step's own lock comes first */
            md_offs_wide(add, FD_NINSTV), d_now_note(t, tr->id_src, c, step, add, FD_NINSTV, 0);
            md_bend_for(t);                             /* (a string is struck at the length the bend gives it: 794) */
            x = ctx_of(t);                              /* where every value stands now: the timeline's lanes, the modulators and the track's hand with it */
            pn = keeps(t) ? md_own_press(t, tr->id_src, ch, pa, pp, HP) : 0;
            for (i = 0; i < FD_NINSTV; i++) {           /* only what is this note's own is locked: the rest goes on moving under it */
                float o = add[i];
                int j;
                for (j = 0; j < pn; j++)
                    o += pp[j] == i ? pa[j] : 0;
                if (o != 0 && !((lw[i >> 5] >> (i & 31)) & 1u)) {
                    const float v = x.v[i] + o;
                    lv[i] = v < 0 ? 0 : v > 1 ? 1 : v, lw[i >> 5] |= 1u << (i & 31);
                }
            }
            if (keeps(t))
                hand_note(t, pitch, ch, held, add, lv, lw);
            {
                const fd_noteon on = { pitch, vel, slide, lw[0], lv, lw, ch >= FD_SEQCH && tr->engine >= EN_N && !r_shapein(tr->engine) ? 0 : ch };
                q->cls->note_on(q->st, &x, &on);
                if (slide && keeps(t) && g_hn[t])       /* (a voice that slid has taken none of this note's own yet: it is told, before it sounds) */
                    hand_went(t, q, &was, held);
                md_nid = 0;
                md_bend_for(-1);
                g_said[t] += !g_said[t];                /* (it sounds from now, before it has rendered) */
            }
        }
    } else if (tr->type == TY_KIT) {
        const int pad = (pitch - 36) & (FD_NPAD - 1);
        if (!m_pad_heard(tr, pad))                      /* muted, or another pad is soloed: it plays nothing, chokes nothing and does not light */
            return;
        kit_on(t, pad, pitch, vel, c, step, -1);
    } else {
        md_note(t, 0, tr->id_src, &vel);
        smp_on(t, 0, pitch, vel, 1, c, step);
    }
}

void d_note_off(int t, int pitch)
{
    if (g_lnk[t & (FD_NT - 1)] == (uint8_t)pitch)
        g_lnh[t & (FD_NT - 1)] = 0;
    if (P.t[t].type == TY_SYNTH && g_non[t] && !g_noff[t] && g_npitch[t] == (uint8_t)pitch)
        g_noff[t] = g_clockf + 1;
    if (P.t[t].type == TY_SYNTH) {
        const in_at *q = inst(t);
        const fd_inctx x = ctx_of(t);
        hnote *h = 0;
        int i;
        for (i = 0; i < HN && g_hn[t]; i++)
            if (HND[t][i].on && HND[t][i].down && HND[t][i].pitch == pitch)
                h = &HND[t][i], h->down = 0;
        md_bend_for(t);                                 /* (a voice may go back to a key still down, at its bend) */
        if (q->st)
            q->cls->note_off(q->st, &x, pitch);
        if (h && q->st)
            hand_went(t, q, h, 0);
        md_bend_for(-1);
    } else {
        smp_off(t, pitch);
        if (P.t[t].type == TY_KIT)
            xp_off(t, (pitch - 36) & (FD_NPAD - 1));
    }
}

/* 1: the instrument still sounds the note struck at that key, or cannot say. One it has given up for another, or that has died away while its key is
 * held, is not there to go on as the next (core/glide.c): that one is struck */
int d_held(int t, int key)
{
    const fd_track *k = &P.t[t];
    const in_at *q = inst(t);
    int i;
    if (k->type == TY_SAMPLER) {
        for (i = 0; i < NMV; i++)
            if (SMP[t].v[i].on && SMP[t].v[i].gate && SMP[t].v[i].pitch == key)
                return 1;
        return 0;
    }
    if (k->type != TY_SYNTH || !q->st)
        return 1;
    if (q->cls == &C_SUB) {
        const syn_t *s = q->st;
        for (i = 0; i < NSV; i++)
            if (s->v[i].on && s->v[i].gate && s->v[i].pitch == key && (s->v[i].astage == 0 || s->v[i].aenv > QUIET_ENV))
                return 1;
        return 0;
    }
    return q->cls == &E_FM ? fm_held(q->st, key) : q->cls == &E_MULTI ? mu_held(q->st, key) : q->cls == &E_JUNE ? ju_held(q->st, key) : q->cls == &E_QUARTET ? qt_held(q->st, key)
         : q->cls == &E_WAVES ? wv_held(q->st, key) : q->cls == &E_EVIL ? ev_held(q->st, key) : q->cls == &E_TONE ? tn_held(q->st, key)
         : k->engine < EN_N || g_said[t] > 0;           /* (one from outside says how many voices sound, each time it makes some) */
}
void d_all_off(int t)
{
    int k;
    gl_cut(t);                                          /* what glides ends as well (809) */
    if (PLT[t].st)                                      /* whatever instrument holds state for the track, even one about to give way */
        PLT[t].cls->all_off(PLT[t].st);
    for (k = 0; k < HN; k++)
        HND[t][k].down = 0;
    lp_down(&LP[t]);
    sq_drop(t, -1);
    xp_hush(t, -1);
    x_lock_clear(t);                                    /* nothing a step locked on its effects outlives the notes */
    memset(NOWT[t], 0, sizeof NOWT[t]);
    for (k = 0; k < LNS[t].n && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BADREC; k++)     /* a radio forgets what its clip's lanes told it, as it forgets a step's locks: what is held next is told again, and a lock is the step's own (815) */
        if (LNS[t].inst[k] == P.t[t].id_src && !LNS[t].tl[k])
            LNS[t].act[k] = 0;
    if (g_non[t] && !g_noff[t])
        g_noff[t] = g_clockf + 1;
    for (k = 0; k < NMV; k++)
        if (SMP[t].v[k].on)
            SMP[t].v[k].gate = 0, SMP[t].v[k].stage = 2, SMP[t].v[k].mode = 0;
}

void d_pad_hush(int t)
{
    int k;
    if (P.t[t].type != TY_KIT)
        return;
    for (k = 0; k < NMV; k++)
        if (SMP[t].v[k].on && m_slot_pad(&P.t[t], SMP[t].v[k].slot) >= 0 && !m_pad_heard(&P.t[t], m_slot_pad(&P.t[t], SMP[t].v[k].slot)))
            SMP[t].v[k].gate = 0, SMP[t].v[k].stage = 2, SMP[t].v[k].mode = 0;     /* gone in a few milliseconds, without a click */
    e_hush(t);
    xp_hush(t, -2);
    sq_drop(t, -2);
}

/* the baker's own tap of its pad: each of the pad's voices as it leaves for the effects. Kept when the pad alone is
 * baked (both sides, or the two as one); looked at always, to know when the pad's own sound has ended */
static void d_bake_pad(int t, int pad, const float *l, const float *r, int n)
{
    int i, loud = 0;
    if (BK.state != 1 || t != BK.t || pad != BK.pad)
        return;
    for (i = 0; i < n && BK.n + i < BK.cap; i++) {
        loud |= fabsf(l[i]) > 0.0001f || fabsf(r[i]) > 0.0001f;
        if (BK.mode)
            continue;
        if (BK.bufr)
            BK.buf[BK.n + i] += l[i], BK.bufr[BK.n + i] += r[i];
        else
            BK.buf[BK.n + i] += (l[i] + r[i]) * 0.5f;
    }
    if (loud)
        BK.dry = BK.n + n;
}

static int pad_noted(const fd_clip *c, int step, int pad)       /* that pad has a note on that step */
{
    int j;
    for (j = 0; j < c->nn && !(c->n[j].step == step && c->n[j].pitch == 36 + pad); j++)
        ;
    return j < c->nn;
}
/* a step that holds locks and no note: the sounding voices take the values, where the instrument can */
void d_trigless(int t, const fd_clip *c, int step)
{
    const in_at *q = inst(t);
    float lv[FD_NINSTV];
    uint32_t m, lw[FD_NINSTV / 32];
    fd_lock ek[FD_NL];
    const int en = m_locks_at(c, step, ek, 0);          /* (the step's own: a lane that plays by itself is put by d_lanes) */
    {
        int i;
        for (i = 0; i < en; i++)                        /* what is played (d_now_note): this step's locks are added to what holds */
            if (i == 0 || ek[i - 1].inst != ek[i].inst)
                d_now_note(t, ek[i].inst, c, step, 0, 0, 1);
    }
    if (P.t[t].type != TY_SYNTH) {                      /* a kit: each lock goes to the sampler voices its pad or layer is sounding, and is theirs until they end; a sampler's to all of them */
        int i, k;
        for (i = 0; i < en; i++) {
            for (k = 0; k < FD_NSLOT && P.t[t].type == TY_KIT; k++)     /* (a drum synth's hit too: 811) */
                if (P.t[t].slot[k].id == ek[i].inst && P.t[t].slot[k].src == SRC_DRUM && !pad_noted(c, step, m_slot_pad(&P.t[t], k)))
                    e_lane(t, ek[i].inst, ek[i].param, ek[i].v, 0);
            if (ek[i].param >= SM_NP || ek[i].param == SM_MODE || ek[i].param == SM_REV)
                continue;
            for (k = 0; k < NMV; k++) {
                smp_voice *v = &SMP[t].v[k];
                const int pad = v->on ? P.t[t].type == TY_KIT ? m_slot_pad(&P.t[t], v->slot) : 0 : -1;
                float p[SM_NP];
                if (pad < 0 || m_src_inst(&P.t[t], v->slot) != ek[i].inst || (P.t[t].type == TY_KIT && pad_noted(c, step, pad)))
                    continue;                           /* (its pad has a note here: that note takes the lock) */
                memcpy(p, v->p, sizeof p);
                p[ek[i].param] = ek[i].v, v->mask |= 1u << ek[i].param;
                smp_set(v, &SAM[t][v->slot], p, 0);
            }
        }
        if (P.t[t].type == TY_KIT)
            xp_trigless(t, c, step);
        return;
    }
    if (!q->st || (!q->cls->lock && !q->cls->lockw))
        return;
    m = locks_of(t, c, step, P.t[t].id_src, lv, lw);
    {                                                   /* (.. and no more the notes' own: d_follow) */
        int k, i, j;
        for (k = 0; k < HN && g_hn[t]; k++)
            for (i = 0; i < HND[t][k].n; i++)
                for (j = 0; j < en; j++)
                    if (ek[j].inst == P.t[t].id_src && ek[j].param == HND[t][k].par[i]) {
                        hnote *h = &HND[t][k];
                        h->n--, h->par[i] = h->par[h->n], h->own[i] = h->own[h->n], h->last[i] = h->last[h->n], i--;
                        break;
                    }
    }
    if (q->cls->lockw) {
        if (locks_any(lw))
            q->cls->lockw(q->st, lw, lv);
    } else if (m)
        q->cls->lock(q->st, m, lv);
}

/* The lanes that play by themselves (core.h, LANE_*), every stretch. On the track's effects and its mixer what each holds
 * now is simply kept (x_lanes): they read it as they read a trig's hold. What sounds is told only when a lane's value
 * has moved, or a new step begins (so a note played by hand is no more than a step behind): a synth's voices by its
 * own lock call, a kit's sampler voices one by one. A STEP lane off its steps gives the value back: once, the
 * device's own again */
void d_lanes_tl(int t, const fd_lock *k, int n)
{
    t &= FD_NT - 1, n = n < 0 ? 0 : n > FD_NAL ? FD_NAL : n;
    memcpy(TLK[t], k, sizeof(fd_lock) * (size_t)n), TLN[t] = (uint8_t)n;
}
/* a device of a kit's pad whose lane runs on a playhead of its own (LANES): its lanes are asked at its own steps, as it strikes (m_locks_at), not where the clip's playhead is */
static int own_way(const fd_track *tr, const fd_clip *c, uint32_t inst)
{
    int s;
    if (!c || !inst || !m_lanes_own(tr) || inst == tr->id_mix)
        return 0;
    for (s = 0; s < FD_NSLOT; s++)
        if (tr->slot[s].id == inst || tr->slot[s].sid == inst) {
            const int pad = m_slot_pad(tr, s);
            return pad >= 0 && m_lane_own(tr, c, pad);
        }
    return 0;
}
void d_lanes(int t, const fd_clip *c, int step, float frac)
{
    fd_lock ek[NLT];
    uint8_t rel[NLT], send[NLT], fromtl[NLT];
    float said[NLT];
    const fd_track *tr = &P.t[t &= FD_NT - 1];
    int n = c && c->nlm ? m_lanes_at(c, step, frac, ek, rel) : 0;
    int i, j, any = 0;
    memset(fromtl, 0, sizeof fromtl);
    for (i = 0; i < TLN[t]; i++) {                      /* the timeline's lanes, under the clip's own lanes of the same values (answer 9, 516) */
        for (j = 0; j < n && !(ek[j].inst == TLK[t][i].inst && ek[j].param == TLK[t][i].param); j++)
            ;
        if (j < n && !rel[j])
            continue;
        if (j == n && n < NLT)
            n++;
        if (j < n)
            ek[j] = TLK[t][i], rel[j] = 0, fromtl[j] = 1;
    }
    for (i = j = 0; i < n; i++)                         /* (a value that works on its own steps only, in a lane of an older file: 751; one of a pad that goes its own way) */
        if (!m_own_steps(&P, t, ek[i].inst, ek[i].param) && (fromtl[i] || !own_way(tr, c, ek[i].inst)))
            ek[j] = ek[i], rel[j] = rel[i], fromtl[j] = fromtl[i], j++;
    n = j;
    for (i = 0; i < LNS[t].n; i++)                      /* a timeline's lane no longer held: let go, the device's own value again, unless a clip's lane holds it */
        if (LNS[t].tl[i] && LNS[t].act[i]) {
            for (j = 0; j < n && !(ek[j].inst == LNS[t].inst[i] && ek[j].param == LNS[t].par[i]); j++)
                ;
            if (j == n && n < NLT)
                ek[n].inst = LNS[t].inst[i], ek[n].param = LNS[t].par[i], ek[n].step = (uint16_t)step, ek[n].v = LNS[t].v[i], rel[n] = 1, fromtl[n] = 1, n++;
        }
    if (!n && !LNS[t].any)
        return;
    x_lanes(t, ek, rel, n);
    for (i = 0; i < n; i++) {                           /* which of them what sounds must be told of */
        int was = -1;
        for (j = 0; j < LNS[t].n && was < 0; j++)
            if (LNS[t].inst[j] == ek[i].inst && LNS[t].par[j] == ek[i].param)
                was = j;
        /* (the timeline's lanes are in the values every voice reads (d_tl_base): what a clip's own lane held is given back to them, and that is all they are told) */
        if (rel[i] || fromtl[i])
            send[i] = was >= 0 && LNS[t].act[was] && !LNS[t].tl[was], rel[i] = rel[i] ? 1 : 2;
        else
            send[i] = was < 0 || !LNS[t].act[was] || LNS[t].tl[was] || step != LNS[t].step || fabsf(LNS[t].v[was] - ek[i].v) > 0.0005f;
        said[i] = send[i] || was < 0 ? ek[i].v : LNS[t].v[was];     /* (what was told last: a slow line adds up until it is worth telling) */
        any |= send[i];
    }
    LNS[t].n = (uint8_t)n, LNS[t].any = n > 0, LNS[t].step = (int16_t)step;       /* (before anything is told: a radio asks what a lane holds, 811) */
    for (i = 0; i < n; i++)
        LNS[t].inst[i] = ek[i].inst, LNS[t].par[i] = ek[i].param, LNS[t].act[i] = rel[i] != 1, LNS[t].v[i] = said[i], LNS[t].tl[i] = fromtl[i];
    if (any && tr->type != TY_SYNTH) {
        int k;
        for (i = 0; i < n; i++)
            if (send[i])
                e_lane(t, ek[i].inst, ek[i].param, ek[i].v, rel[i]);
        for (i = 0; i < n; i++) {
            if (!send[i] || ek[i].param >= SM_NP || ek[i].param == SM_MODE || ek[i].param == SM_REV)
                continue;
            for (k = 0; k < NMV; k++) {
                smp_voice *v = &SMP[t].v[k];
                float p[SM_NP];
                if (!v->on || (tr->type == TY_KIT && m_slot_pad(tr, v->slot) < 0) || m_src_inst(tr, v->slot) != ek[i].inst)
                    continue;
                memcpy(p, v->p, sizeof p);
                if (rel[i])
                    p[ek[i].param] = tr->slot[v->slot].p[ek[i].param], v->mask &= ~(1u << ek[i].param);
                else
                    p[ek[i].param] = ek[i].v, v->mask |= 1u << ek[i].param;
                smp_set(v, &SAM[t][v->slot], p, 0);
            }
        }
    } else if (any) {
        const in_at *q = inst(t);
        float lv[FD_NINSTV];
        uint32_t lw[FD_NINSTV / 32] = { 0 };
        for (i = 0; i < n; i++)
            if (send[i] && ek[i].inst == tr->id_src && ek[i].param < FD_NINSTV)
                lw[ek[i].param >> 5] |= 1u << (ek[i].param & 31), lv[ek[i].param] = !rel[i] ? ek[i].v : tr->engine < EN_N ? NAN : ctx_of(t).v[ek[i].param];      /* (let go: the track's value again. One from outside is told a number) */
        if (q->st && locks_any(lw)) {
            if (q->cls->lockw)
                q->cls->lockw(q->st, lw, lv);
            else if (q->cls->lock && lw[0])
                q->cls->lock(q->st, lw[0], lv);
        }
    }
    for (i = 0; i < n; i++) {                           /* what is played (d_now_note): a knob's picture follows its lane */
        now_rec *r = 0;
        if (rel[i] == 1 || ek[i].inst == tr->id_mix)
            continue;
        for (j = 0; j < NOW_N && !r; j++)
            if (NOWT[t][j].inst == ek[i].inst)
                r = &NOWT[t][j];
        if (!r)
            r = &NOWT[t][g_nowat[t]++ % NOW_N], r->inst = ek[i].inst, r->n = 0;
        now_put(r, ek[i].param, 0, ek[i].v);
    }
}

float d_live(int t, int id)
{
    const in_at *q = inst(t);
    const fd_inctx x = ctx_of(t);
    float v = (float)id;
    if (q->st && q->cls->peek && q->cls->peek(q->st, &x, 0, &v))
        return v;
    if (P.t[t].type == TY_SYNTH && id >= 0 && id < FD_NSYNV)     /* no voice to ask: where the track's modulators have it this block (7.2) */
        return x.v[id];
    return dev_get(t, DV_SOUND, id);
}
/* Any value of a track's devices as it is heard now (docs/DEVICES-PLAN.md 7.2), in the measure it is kept in: the
 * instrument's as its newest voice has it (d_live); a kit pad's or a sampler's, an effect's (a held lock first), a MIDI
 * effect's, a modulator's and the mix's where the track's modulators, and the hand and the random sources on a device
 * no note carries, put it this block. A value that moves in steps is where it is kept (a macro moves that). The Move's
 * pictures and knob lights read this; the page reads the same moves from d_now_view */
float d_live_at(int t, int dv, int id)
{
    const fd_track *k = &P.t[t &= FD_NT - 1];
    const fd_dev *d = dev_of(t, dv);
    const fd_param *q = d ? dev_param(d, id) : 0;
    float a[FD_NINSTV];
    uint32_t inst = 0;
    if (dv == DV_SOUND && k->type == TY_SYNTH)
        return d_live(t, id);
    if (!q || q->kind != K_CONT || id < 0 || id >= FD_NINSTV)
        return dev_get(t, dv, id);
    memset(a, 0, sizeof a);
    a[id] = dev_get(t, dv, id);
    if (dv == DV_SOUND && (k->type == TY_KIT || k->type == TY_SAMPLER))
        inst = m_src_inst(k, m_cur_slot(k));
    else if (DV_INS_SLOT(dv) >= 0) {
        const float *hv;
        const int s = DV_INS_SLOT(dv), m = k->ins[s] != IN_NONE ? x_lock_held(t, s, &hv) : 0;
        if (id < FD_INSP && (m >> id & 1))
            a[id] = hv[id];
        if (id < FD_INSP && m && (x_lock_over(t, s) >> id & 1))        /* (a step's lock or a clip's own lane: nothing adds to that; the timeline's lane is where it stands) */
            return a[id];
        inst = k->id_ins[s];
    } else if (DV_MFX_SLOT(dv) >= 0)
        inst = k->id_mfx[DV_MFX_SLOT(dv)];
    else if (DV_MOD_SLOT(dv) >= 0)
        inst = k->id_mod[DV_MOD_SLOT(dv)];
    else if (dv == DV_MIX) {
        const float *hv;
        if (x_mix_held(t, &hv) >> id & 1)               /* a step's lock or a clip's lane on its mixer, over the rest */
            return hv[id];
        if (x_mix_tl(t, &hv) >> id & 1)                 /* .. and the timeline's, where it stands */
            a[id] = hv[id];
        inst = k->id_mix;
    }
    if (inst)
        md_mod(t, inst, a, id + 1);
    return a[id];
}

/* the id of the instrument's first (f 0) or second (f 1) filter's cutoff, -1 none (docs/DEVICES-PLAN.md 9.5) */
int d_filter_id(int t, int f)
{
    const in_at *q = inst(t);
    const fd_inctx x = ctx_of(t);
    float v = 0;
    if (!q->st || !q->cls->peek || f < 0 || f > 1)
        return -1;
    return q->cls->peek(q->st, &x, 3 + f, &v);
}
/* the instrument's first (k 0) or second (k 1) LFO's phase now, 0..1; -1 where it gives none (docs/DEVICES-PLAN.md 9.6) */
float d_lfo_phase(int t, int k)
{
    const in_at *q = inst(t);
    const fd_inctx x = ctx_of(t);
    float v = 0;
    if (!q->st || !q->cls->peek || k < 0 || k > 1 || q->cls->peek(q->st, &x, 5 + k, &v) <= 0)
        return -1;
    return v < 0 ? 0 : v >= 1 ? v - floorf(v) : v;
}
int d_env(int t, int amp, float *lvl)
{
    const in_at *q = inst(t);
    const fd_inctx x = ctx_of(t);
    if (!q->st || !q->cls->peek)
        return -1;
    return q->cls->peek(q->st, &x, amp ? 2 : 1, lvl);
}

float d_meter(int t) { return g_meter[t]; }
float d_limit(void) { return g_limshow; }
void d_scope(int t, float out[FD_SCOPE])
{
    int i;
    for (i = 0; i < FD_SCOPE; i++)
        out[i] = g_scope[t][(g_sw + i) & (FD_SCOPE - 1)];
}
int d_voices(void) { return g_voices; }
int d_wp_searches(void) { return g_wpdone; }
void d_block(void) { g_wpleft = g_wpeach, g_wpdone = 0; }
void d_wp_each(int n) { g_wpeach = n < 0 ? 0 : n; }
static float g_click_lv = 0.35f;
void d_click_level(int which) { g_click_lv = which <= 0 ? 0.14f : which == 1 ? 0.35f : 0.7f; }
void d_click(int accent) { g_click = 1300, g_click_acc = accent; }

/* Routes between tracks (docs/M0-AUDIT.md 17, 136). A track's sound goes to the master, and into the sound input of
 * any of the other tracks, before their effects. Each route has its own level, let up over ROUTE_FADE samples when it
 * is made and down when it is taken away, so a route changed while playing does not click; g_live holds the routes
 * that sound now, those let down until they are all the way down. The order the tracks are made in follows g_live:
 * a track is made before every one it feeds. All of it is bounded: eight tracks, a fixed set of buffers. */
#define ROUTE_FADE 128
static float IN[FD_NT][2][MAXN];
static float g_rg[FD_NT][FD_NT + 1] = { { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 } };     /* each route's level: [0] the master, [1 + u] track u */
static uint16_t g_live[FD_NT] = { 1, 1, 1, 1, 1, 1, 1, 1 }, g_reorder;      /* bit 0 the master, bit 1 + u track u */
static float TAP[FD_NT][2][MAXN];                       /* each track as it left its fader: what a track that takes its input from it reads (docs/M0-AUDIT.md 126) */
static float RI[2][MAXN], g_mg[FD_NT];
static float AIN[2][MAXN];                              /* a track's inputs this block, summed before its instrument (9.17 #16) */                  /* what comes into the track that records; how far each track's own input is let up */
static uint8_t g_af[FD_NT];
static uint8_t g_order[FD_NT] = { 0, 1, 2, 3, 4, 5, 6, 7 }, g_fed[FD_NT];
static unsigned want_outs(int t)                        /* where the project says the track's sound goes: somewhere always */
{
    const fd_track *k = &P.t[t];
    unsigned m = (unsigned)(k->outs & ~(1u << t)) << 1;
    return !k->nomst || !m ? m | 1u : m;
}
static uint8_t g_hears[FD_NT];                          /* the tracks each track's radio listens to (BAD RECEPTION, 808) */
static void order_make(void)                            /* the deepest first: a track before whatever its sound passes through */
{
    int depth[FD_NT] = { 0 }, t, u, g, d, n = 0;
    for (g = 0; g < 2 * FD_NT; g++)                     /* .. and before whatever takes its input from it, so that reads this stretch's sound and not the last one's */
        for (t = 0; t < FD_NT; t++) {
            const int af = P.t[t].afrom;
            if (af >= AF_TRACK && af - AF_TRACK < FD_NT && af - AF_TRACK != t && depth[af - AF_TRACK] <= depth[t] && depth[t] < 2 * FD_NT)
                depth[af - AF_TRACK] = depth[t] + 1;
            for (u = 0; u < FD_NT; u++)
                if (u != t && ((g_live[t] >> (u + 1) & 1) || g_hears[u] >> t & 1) && depth[t] <= depth[u] && depth[u] < 2 * FD_NT)       /* (.. and before a radio that listens to it: 808) */
                    depth[t] = depth[u] + 1;
        }
    for (d = 2 * FD_NT; d >= 0; d--)
        for (t = 0; t < FD_NT; t++)
            if (depth[t] == d && n < FD_NT)
                g_order[n++] = (uint8_t)t;
}

static float *g_pvd;
static int g_pvn, g_pvpos;
void d_preview(float *d, int n)
{
    app_lock();
    if (!d) {                                           /* stop: what is left of it is its last 256 frames */
        if (g_pvd && g_pvn - g_pvpos > 256)
            g_pvn = g_pvpos + 256;
    } else {
        if (g_pvd)
            d_trash(g_pvd);
        g_pvd = d, g_pvn = n, g_pvpos = 0;
    }
    app_unlock();
}
/* The track's mixer as it plays now: level, pan, the sends where they stand (by the timeline's lanes, else by their knobs), what is mapped to them on that
 * (811), and what a step's lock or a clip's lane holds over it; and its mute's lane (g_lmute), which lets the track down at its fader as its own mute does */
static uint8_t g_lmute[FD_NT];
static int mix_now(int t, float *mx)
{
    const float *hv, *tv;
    const int hm = x_mix_held(t, &hv), tm = x_mix_tl(t, &tv);
    int i, any;
    memcpy(mx, &P.t[t].level, sizeof(float) * MX_NP);
    for (i = 0; i < MX_NP; i++)
        if (tm >> i & 1)
            mx[i] = tv[i];
    any = md_mod(t, P.t[t].id_mix, mx, MX_NP);
    for (i = 0; i < MX_NP; i++)
        if (hm >> i & 1)
            mx[i] = hv[i];
    g_lmute[t] = (tm >> MX_LMUTE & 1) && tv[MX_LMUTE] > 0.5f;
    return any | ((hm | tm) & ((1 << MX_NP) - 1));
}
int d_sounds(int t)                                     /* track t gets past its fader, as its modulators and its locks have it (BAD RECEPTION, 808) */
{
    float mx[MX_NP];
    mix_now(t, mx);
    return q_open(t) && !g_lmute[t] && mx[MX_LEVEL] > 0.0005f;
}
void d_rx_clock(int t)
{
    const in_at *q = inst(t);
    if (q->st && q->cls == &E_BADREC) {
        const fd_inctx x = ctx_of(t);
        rx_enter(q->st, &x);
    }
}
void d_rx_brain(int t)                                  /* a radio's choices for the stretch to come, before its notes (808) */
{
    const in_at *q = inst(t);
    if (q->st && q->cls == &E_BADREC) {
        const fd_inctx x = ctx_of(t);
        rx_brain(q->st, &x);
    }
}

static float *g_stems;                                  /* the stems of a render (d_stems): only a page's second engine, which makes a file, asks for them */
static int g_stemn, g_stemat;
void d_stems(float *buf, int frames) { g_stems = buf, g_stemn = frames, g_stemat = 0; }
float *d_stem(int k, int side) { return g_stems && g_stemat < g_stemn ? g_stems + (k * 2 + side) * g_stemn + g_stemat : 0; }

void d_render(float *l, float *r, int n)
{
    float tl[MAXN], tr[MAXN];
    int t, i, oi, moved = 0;
    if (n > MAXN)
        n = MAXN;
    g_clockf += (uint64_t)n;
    for (t = 0; t < FD_NT; t++) {                       /* a route made sounds from now on; one taken away, until it is let all the way down */
        const uint16_t nl = (uint16_t)(g_live[t] | want_outs(t));
        if (nl != g_live[t])
            g_live[t] = nl, moved = 1;
    }
    if (g_reorder)
        g_reorder = 0, moved = 1;
    for (t = 0; t < FD_NT; t++)
        if (g_af[t] != P.t[t].afrom)
            g_af[t] = P.t[t].afrom, moved = 1;
    for (t = 0; t < FD_NT; t++)
        if (g_hears[t] != rx_hears(t))
            g_hears[t] = (uint8_t)rx_hears(t), moved = 1;
    if (moved)
        order_make();
    for (t = 0; t < FD_NT; t++)
        if (g_fed[t])
            memset(IN[t], 0, sizeof IN[t]), g_fed[t] = 0;
    memset(l, 0, sizeof(float) * (size_t)n);
    memset(r, 0, sizeof(float) * (size_t)n);
    g_voices = 0;
    mu_tick();
    sq_run(n);
    x_begin(n);
    for (oi = 0; oi < FD_NT; oi++) {
        const fd_track *k = &P.t[t = g_order[oi]];
        const int quiet = !q_open(t);
        const unsigned want = want_outs(t);
        float mx[MX_NP];                                /* its fader, pan and sends, where the track's modulators have them now (docs/DEVICES-PLAN.md 1.2) */
        const int mxm = mix_now(t, mx);
        const float g0 = (mx[MX_LEVEL] * 1.25f) * (mx[MX_LEVEL] * 1.25f), g = quiet || g_lmute[t] ? 0 : g0;
        const float wl = g * cosf(mx[MX_PAN] * PI * 0.5f) * 1.414f, wr = g * sinf(mx[MX_PAN] * PI * 0.5f) * 1.414f;
        const float ml = g0 * cosf(mx[MX_PAN] * PI * 0.5f) * 1.414f, mr = g0 * sinf(mx[MX_PAN] * PI * 0.5f) * 1.414f;      /* a muted track's meter: what it would sound (docs/M0-AUDIT.md 135) */
        const float dl = (wl - g_gl[t]) / (float)n, dr = (wr - g_gr[t]) / (float)n;
        float pk = 0;
        int ain_taken = 0;
        memset(tl, 0, sizeof(float) * (size_t)n);
        memset(tr, 0, sizeof(float) * (size_t)n);
        if (k->type == TY_KIT) {
            memset(KB, 0, sizeof KB);
            g_padgain[t] = g;                           /* what a pad's own send is scaled by: the track's fader */
        }
        memset(AIN[0], 0, sizeof(float) * (size_t)n), memset(AIN[1], 0, sizeof(float) * (size_t)n);
        {
            /* The track's inputs (docs/M0-AUDIT.md 126), summed apart first (AIN), so an instrument that takes them in
             * (QUARTET's INST IN, docs/DEVICES-PLAN.md 9.17 #16) is handed them and they are not heard beside it too. What other tracks send into it is always heard, in before
             * its effects. Its own input (afrom: the sound from outside, or another track as it left its fader)
             * is heard when its monitor says: always, or while it records. And the track that records what comes
             * into it (RS_TRACK) is handed all of it, heard or not */
            const fd_rec *q = rc_get();
            const int mine = k->type == TY_AUDIO && q->t == t, recs = mine && (q->state == RC_WAIT || q->state == RC_ON || q->state == RC_END);
            const int feed = mine && q->src == RS_TRACK && q->state != RC_IDLE && q->state != RC_DONE;     /* (its last frames still arrive after its end) */
            const int af = k->afrom, tap = af >= AF_TRACK && af - AF_TRACK < FD_NT && af - AF_TRACK != t;
            const float want = (af <= 2 || tap) && (k->mon == MON_IN || (k->mon == MON_AUTO && recs)) ? 1.0f : 0.0f;
            const float *sa = 0, *sb = 0, *il, *ir;
            if (feed)
                memset(RI[0], 0, sizeof(float) * (size_t)n), memset(RI[1], 0, sizeof(float) * (size_t)n);
            if (g_fed[t])
                for (i = 0; i < n; i++) {
                    AIN[0][i] += IN[t][0][i], AIN[1][i] += IN[t][1][i];
                    if (feed)
                        RI[0][i] += IN[t][0][i], RI[1][i] += IN[t][1][i];
                }
            if (tap)
                sa = TAP[af - AF_TRACK][0], sb = TAP[af - AF_TRACK][1];
            else if (af <= 2 && (feed || want > 0 || g_mg[t] > 0) && rc_in(&il, &ir))
                sa = af == 2 ? ir : il, sb = af == 1 ? il : ir;
            /* (the outside sound is left out of the recording where other tracks are sent in and it is not heard:
             * a track sent here to be recorded is then recorded alone, as it sounds, without the microphone) */
            if (sa && feed && (tap || !g_fed[t] || k->mon != MON_OFF))
                for (i = 0; i < n; i++)
                    RI[0][i] += sa[i], RI[1][i] += sb[i];
            if (sa && (want > 0 || g_mg[t] > 0))
                for (i = 0; i < n; i++) {
                    g_mg[t] += want > g_mg[t] ? 1.0f / ROUTE_FADE : want < g_mg[t] ? -1.0f / ROUTE_FADE : 0;
                    g_mg[t] = g_mg[t] < 0 ? 0 : g_mg[t] > 1 ? 1 : g_mg[t];
                    AIN[0][i] += sa[i] * g_mg[t], AIN[1][i] += sb[i] * g_mg[t];
                }
            else
                g_mg[t] = 0;
            if (feed)
                rc_feed(RI[0], RI[1]);
        }
        if (k->type == TY_SYNTH) {                      /* its instrument, handed its state and its values */
            const in_at *q = inst(t);
            fd_inctx x = ctx_of(t);
            if (q->cls == &E_QUARTET)
                x.ain[0] = AIN[0], x.ain[1] = AIN[1], ain_taken = 1;
            if (q->st) {
                md_bend_for(t);
                d_follow(t, q, &x);
                g_voices += g_said[t] = q->cls->render(q->st, &x, tl, tr, n);
                md_bend_for(-1);
                {
                    const float tg = out_trim(k->engine);
                    if (tg != 1.0f)
                        for (i = 0; i < n; i++)
                            tl[i] *= tg, tr[i] *= tg;
                }
                if (dc_wanted(k->engine))
                    dc_block(g_dc[t], tl, tr, n);
                else
                    memset(g_dc[t], 0, sizeof g_dc[t]);
            }
        } else if (k->type == TY_AUDIO)
            lp_render(t, tl, tr, n);
        else
            md_bend_for(t), smp_render(t, tl, tr, n), md_bend_for(-1);
        if (k->type == TY_KIT)
            g_voices += e_render(t, tl, tr, n);         /* its pads' drum synths */
        g_voices += xp_render(t, n);                    /* .. and its pads' instruments from outside (on another kind of track: their states given back) */
        if (!ain_taken)                                 /* the track's inputs, after the instrument and before its effects */
            for (i = 0; i < n; i++)
                tl[i] += AIN[0][i], tr[i] += AIN[1][i];
        if (k->type == TY_KIT) {                        /* the chain once, each entry point's pads let in at their place */
            int s;
            for (i = 0; i < n; i++)
                tl[i] += KB[0][0][i], tr[i] += KB[0][1][i];
            x_pre_put(t, tl, tr, n, 0);                 /* (its sound before any effect, every pad's: SPECTRUM's COMPARE PRE) */
            for (s = 0; s < FD_NINS; s++)
                x_pre_put(t, KB[s + 1][0], KB[s + 1][1], n, 1);
            for (s = 0; s < FD_NINS; s++) {
                x_insert_one(t, s, tl, tr, n);
                for (i = 0; i < n; i++)
                    tl[i] += KB[s + 1][0][i], tr[i] += KB[s + 1][1][i];
            }
        } else {
            x_pre_put(t, tl, tr, n, 0);
            x_insert(t, tl, tr, n);
        }
        if (rx_all)
            rx_level(t, tl, tr, n);                     /* a BAD RECEPTION listens to the tracks (808) */
        x_key_put(t, tl, tr, n);                        /* its sound after its chain, before its fader: a key for another's DUCK or COMP */
        for (i = 0; i < n; i++) {
            const float a = tl[i] * (g_gl[t] += dl), b = tr[i] * (g_gr[t] += dr);
            const float m = quiet ? (fabsf(tl[i] * ml) > fabsf(tr[i] * mr) ? fabsf(tl[i] * ml) : fabsf(tr[i] * mr)) : fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
            if (m > pk)
                pk = m;
            tl[i] = a, tr[i] = b;
        }
        g_gl[t] = wl, g_gr[t] = wr;                     /* (the ramp ends on its level exactly: what it adds up to is a hair off, by an amount the block's size decides) */
        {
            int dd;
            for (dd = 0; dd <= FD_NT; dd++) {           /* to each place it goes: the master, and the tracks it feeds, each route at its own level */
                float *const ol = dd ? IN[dd - 1][0] : l, *const orr = dd ? IN[dd - 1][1] : r, to = want >> dd & 1 ? 1.0f : 0.0f;
                float gg = g_rg[t][dd];
                float *const sl = dd ? 0 : d_stem(t, 0), *const sr = dd ? 0 : d_stem(t, 1);
                const float g1 = gg;
                if (!(g_live[t] >> dd & 1))
                    continue;
                if (gg == to)
                    for (i = 0; gg > 0 && i < n; i++)
                        ol[i] += tl[i] * gg, orr[i] += tr[i] * gg;
                else
                    for (i = 0; i < n; i++) {
                        gg += to > gg ? 1.0f / ROUTE_FADE : -1.0f / ROUTE_FADE;
                        gg = gg < 0 ? 0 : gg > 1 ? 1 : gg;
                        ol[i] += tl[i] * gg, orr[i] += tr[i] * gg;
                    }
                if (sl) {                               /* the track's stem: what it gave the master, the route's fade as it was */
                    float sg = g1;
                    for (i = 0; i < n && g_stemat + i < g_stemn; i++) {
                        if (g1 != to)
                            sg += to > sg ? 1.0f / ROUTE_FADE : -1.0f / ROUTE_FADE, sg = sg < 0 ? 0 : sg > 1 ? 1 : sg;
                        sl[i] = tl[i] * sg, sr[i] = tr[i] * sg;
                    }
                }
                g_rg[t][dd] = gg;
                if (dd)
                    g_fed[dd - 1] = 1;
                if (gg <= 0 && !to)                     /* let all the way down: gone, and the order made again */
                    g_live[t] &= (uint16_t)~(1u << dd), g_reorder = 1;
            }
        }
        memcpy(TAP[t][0], tl, sizeof(float) * (size_t)n), memcpy(TAP[t][1], tr, sizeof(float) * (size_t)n);
        for (i = 0; i < n; i += 2)                      /* for the pictures: before the fader, so a quiet track still shows */
            g_scope[t][(g_sw + i / 2) & (FD_SCOPE - 1)] = g_gl[t] + g_gr[t] > 0.001f ? (tl[i] + tr[i]) / (g_gl[t] + g_gr[t]) : 0;
        for (i = 0; i < 2; i++)                         /* after the fader, to return A and return B */
            x_send(i, tl, tr, mxm ? mx[MX_S1 + i] : k->send[i], n);
        g_meter[t] = pk > g_meter[t] ? pk : g_meter[t] * 0.985f;
    }
    x_mix(l, r, n);
    if (g_stems)
        g_stemat += n;
    {
        const fd_rec *q = rc_get();                     /* a recording made from a track: that track as it left its fader */
        if (q->src > RS_TRACK && q->src <= RS_LAST && q->state != RC_IDLE && q->state != RC_DONE)
            rc_feed(TAP[q->src - RS_OF(0)][0], TAP[q->src - RS_OF(0)][1]);
    }
    rc_tap(l, r, n);
    if (BK.state == 1)
        bake_tap(l, r, n);
    if (g_pvd && g_pvpos < g_pvn)                       /* a sound being heard before it is chosen: into the master, after the recorder's tap, so it is never recorded */
        for (i = 0; i < n && g_pvpos < g_pvn; i++, g_pvpos++) {
            const int left = g_pvn - g_pvpos;
            const float s = g_pvd[g_pvpos] * (left < 256 ? (float)left / 256.0f : 1.0f) * 0.9f;      /* (its last frames let down: a sound cut short does not click) */
            l[i] += s, r[i] += s;
        }                                    /* the recorder: the mix as it stands before the master's level, and the input */
    {
        const float mg = (x_master_now() * 1.25f) * (x_master_now() * 1.25f);     /* (the master's clip may lock its level, docs/M0-AUDIT.md 230) */
        float pk = 0, lo = 1.0f;
        for (i = 0; i < n; i++) {
            float a = l[i] * mg, b = r[i] * mg;
            if (g_click > 0) {                          /* the metronome */
                const float e = (float)g_click / 1300.0f;
                const float c = sinf(2 * PI * (g_click_acc ? 1760.0f : 880.0f) * (float)(1300 - g_click) / FD_SR) * e * e * g_click_lv;
                a += c, b += c;
                g_click--;
            }
            /* the master's meter reads what arrives at the way out, so that more than the ceiling lets through is seen
             * as that: over 1 is over 0 dB, and is being bent or cut (docs/M0-AUDIT.md 53) */
            if (fabsf(a) > pk) pk = fabsf(a);
            if (fabsf(b) > pk) pk = fabsf(b);
            /* the way out: a limiter, not a shaper (docs/DEVICES-PLAN.md 7.5). Under -1 dB nothing is touched; a peak
             * past it turns both sides down together within half a millisecond and lets go over about 120 ms, and what
             * gets past in that half millisecond is bent softly into the last decibel, never cut */
            {
                /* It looks ahead: what comes in now is let out LIM_LA frames later, and the gain is set by what comes in. The
                 * smallest gain wanted is held for as long as that sample takes to get out, and the gain reaches it within
                 * half a millisecond, so a peak meets a gain already down: no overshoot to bend, no crackle on a low note
                 * held over the ceiling (the owner's "Juno Crackl", a JUNE chord). The knee is kept for what still gets by */
                const float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b), want = m > LIM_T ? LIM_T / m : 1.0f;
                float da, db;
                if (want <= g_lahold)
                    g_lahold = want, g_lacount = LIM_LA;
                else if (g_lacount > 0)
                    g_lacount--;
                else
                    g_lahold = want;
                g_lim += (g_lahold - g_lim) * (g_lahold < g_lim ? LIM_ATT * 2.5f : LIM_REL);
                if (g_lim < lo) lo = g_lim;
                da = g_lal[g_laat], db = g_lar[g_laat];
                g_lal[g_laat] = a, g_lar[g_laat] = b, g_laat = (g_laat + 1) % LIM_LA;
                a = lim_knee(da * g_lim), b = lim_knee(db * g_lim);
            }
            l[i] = a, r[i] = b;
        }
        g_limshow = lo < g_limshow ? lo : g_limshow + (1.0f - g_limshow) * 0.06f;
        g_meter[FD_NT] = pk > g_meter[FD_NT] ? pk : g_meter[FD_NT] * 0.985f;
        for (i = 0; i < n; i += 2)
            g_scope[FD_NT][(g_sw + i / 2) & (FD_SCOPE - 1)] = (l[i] + r[i]) * 0.5f;
        g_sw = (g_sw + n / 2) & (FD_SCOPE - 1);
    }
}

/* ------------------------------------------------------------------ the built-in sounds */
static void built(int k, float seconds)
{
    BUILT[k].n = (int)(seconds * FD_SR);
    BUILT[k].d = calloc((size_t)BUILT[k].n + 4, sizeof(float));
    BUILT[k].rate = FD_SR;
    snprintf(BUILT[k].name, sizeof BUILT[k].name, "%s", FD_BUILTIN_NAME[k]);
}

static void gen_drum(int k, float secs, float f0, float f1, float fdecay, float adecay, float noise, float ndecay,
                     float nhp, float tone)
{
    float ph = 0, hp = 0, last = 0;
    int i;
    built(k, secs);
    if (!BUILT[k].d)
        return;
    for (i = 0; i < BUILT[k].n; i++) {
        const float t = (float)i / FD_SR;
        const float f = f1 + (f0 - f1) * expf(-t / fdecay);
        float x, nz = frand();
        ph += f / FD_SR;
        x = sinf(2 * PI * ph) * expf(-t / adecay) * tone;
        hp += (nz - hp) * nhp;                          /* nhp 1: white; small: only the top */
        x += (nhp >= 1 ? nz : nz - hp + (nz - last) * 0.5f) * noise * expf(-t / ndecay);
        last = nz;
        BUILT[k].d[i] = x > 1 ? 1 : x < -1 ? -1 : x;
    }
}

static void gen_metal(int k, float secs, float base, float decay, float amp)
{
    static const float R[6] = { 1.0f, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f };
    float ph[6] = { 0 }, hp = 0;
    int i, j;
    built(k, secs);
    if (!BUILT[k].d)
        return;
    for (i = 0; i < BUILT[k].n; i++) {
        const float t = (float)i / FD_SR;
        float x = 0;
        for (j = 0; j < 6; j++) {
            ph[j] += base * R[j] / FD_SR;
            if (ph[j] >= 1) ph[j] -= 1;
            x += ph[j] < 0.5f ? 1.0f : -1.0f;
        }
        x = x / 6.0f + frand() * 0.3f;
        hp += (x - hp) * 0.35f;
        BUILT[k].d[i] = (x - hp) * expf(-t / decay) * amp;
    }
}

static void gen_all(void)
{
    int i;
    gen_drum(0, 0.45f, 160, 46, 0.035f, 0.16f, 0.25f, 0.004f, 1, 1.0f);       /* kick */
    gen_drum(1, 0.35f, 240, 180, 0.02f, 0.07f, 0.75f, 0.09f, 0.6f, 0.55f);    /* snare */
    gen_metal(2, 0.09f, 5200, 0.022f, 0.9f);                                  /* hat */
    gen_metal(3, 0.6f, 5200, 0.2f, 0.8f);                                     /* open hat */
    built(4, 0.4f);                                                           /* clap: four bursts */
    for (i = 0; BUILT[4].d && i < BUILT[4].n; i++) {
        const float t = (float)i / FD_SR, b = t < 0.03f ? fmodf(t, 0.01f) : t - 0.03f;
        BUILT[4].d[i] = frand() * expf(-b / (t < 0.03f ? 0.004f : 0.07f)) * 0.8f;
    }
    gen_drum(5, 0.08f, 1700, 1700, 1, 0.012f, 0.3f, 0.004f, 1, 0.8f);         /* rim */
    gen_drum(6, 0.5f, 150, 85, 0.06f, 0.2f, 0.05f, 0.01f, 1, 0.9f);           /* toms */
    gen_drum(7, 0.45f, 220, 130, 0.06f, 0.17f, 0.05f, 0.01f, 1, 0.9f);
    gen_drum(8, 0.4f, 320, 190, 0.06f, 0.14f, 0.05f, 0.01f, 1, 0.9f);
    built(9, 0.35f);                                                          /* cowbell: two squares */
    for (i = 0; BUILT[9].d && i < BUILT[9].n; i++) {
        const float t = (float)i / FD_SR;
        BUILT[9].d[i] = ((fmodf(t * 540, 1) < 0.5f ? 0.5f : -0.5f) + (fmodf(t * 800, 1) < 0.5f ? 0.5f : -0.5f))
                        * expf(-t / 0.09f) * 0.6f;
    }
    gen_metal(10, 1.6f, 3900, 0.55f, 0.8f);                                   /* crash */
    gen_metal(11, 1.0f, 6100, 0.33f, 0.5f);                                   /* ride */
    built(12, 0.12f);                                                         /* shaker */
    for (i = 0; BUILT[12].d && i < BUILT[12].n; i++) {
        const float t = (float)i / FD_SR, e = t < 0.02f ? t / 0.02f : expf(-(t - 0.02f) / 0.03f);
        BUILT[12].d[i] = (frand() - (i ? BUILT[12].d[i - 1] : 0) * 0.6f) * e * 0.35f;
    }
    gen_drum(13, 0.07f, 2500, 2500, 1, 0.015f, 0, 1, 1, 0.8f);                /* clave */
    gen_drum(14, 1.4f, 120, 40, 0.05f, 0.55f, 0.15f, 0.003f, 1, 1.0f);        /* a long kick */
    gen_drum(15, 0.15f, 900, 400, 0.01f, 0.01f, 0.8f, 0.03f, 0.3f, 0.3f);     /* snap */
    built(16, 2.5f);                                                          /* keys: an electric piano of sorts, at C3 */
    for (i = 0; BUILT[16].d && i < BUILT[16].n; i++) {
        const float t = (float)i / FD_SR, f = 261.63f;
        const float m = sinf(2 * PI * f * 14 * t) * expf(-t / 0.04f) * 0.6f + sinf(2 * PI * f * t) * expf(-t / 0.5f) * 1.2f;
        BUILT[16].d[i] = sinf(2 * PI * f * t + m) * expf(-t / 0.9f) * 0.7f * (t < 0.002f ? t / 0.002f : 1);
    }
}

/* A new project, or one opened, begins the mix as the engine's start does (the lead's review of 153): the faders come
 * up from nothing, the limiter and the DC blockers hold nothing of the project before, and the noise PLUCK and the drum
 * synths share begins again. The same project then gives the same samples however long the engine has run */
void d_fresh(void)
{
    memset(g_gl, 0, sizeof g_gl), memset(g_gr, 0, sizeof g_gr), memset(g_meter, 0, sizeof g_meter);
    g_lim = g_limshow = g_lahold = 1.0f, g_lacount = g_laat = 0, memset(g_lal, 0, sizeof g_lal), memset(g_lar, 0, sizeof g_lar), memset(g_dc, 0, sizeof g_dc), memset(g_mg, 0, sizeof g_mg);
    e_init();
    bk_fresh();                                         /* (a BRACKISH of the project before may have the same id as this one's: 755) */
    rx_fresh();
}
void d_init(void)
{
    rd_setup();
    el_setup();
    tn_setup();                                         /* FM TONE's values are described from its engine's tables, once */
    {
        int t;
        el_forget();                                    /* first: it frees what the states it knew still hold */
        wv_forget(), st_forget(), ev_forget(), bk_forget(), rx_forget();
        for (t = 0; t < FD_NT; t++) {                   /* not on the thread that makes the sound: an instrument's state is simply freed */
            int sl;
            free(PLT[t].st);
            for (sl = 0; sl < FD_NSLOT; sl++)
                free(XPT[t][sl].st);
        }
        memset(PLT, 0, sizeof PLT), memset(XPT, 0, sizeof XPT), memset(XPN, 0, sizeof XPN);
        pool_of(sizeof(syn_t)), pool_of(E_FM.state_size), pool_of(E_PLUCK.state_size), pool_of(E_TONE.state_size), pool_of(E_ELASTI.state_size), pool_of(E_JUNE.state_size), pool_of(E_QUARTET.state_size), pool_of(E_WAVES.state_size), pool_of(E_STRUM.state_size), pool_of(E_EVIL.state_size), pool_of(E_BRACKISH.state_size), pool_of(E_BADREC.state_size);
    }
    memset(SMP, 0, sizeof SMP);
    md_init();
    mods_reset();
    memset(LP, 0, sizeof LP);
    memset(g_miss, 0, sizeof g_miss);
    memset(g_mg, 0, sizeof g_mg);
    memset(g_gl, 0, sizeof g_gl), memset(g_gr, 0, sizeof g_gr), memset(g_meter, 0, sizeof g_meter);     /* the faders come up from nothing, as at the very first start: an engine begun again sounds as one begun once */
    g_lim = g_limshow = g_lahold = 1.0f, g_lacount = g_laat = 0, memset(g_lal, 0, sizeof g_lal), memset(g_lar, 0, sizeof g_lar), memset(g_dc, 0, sizeof g_dc);
    {
        int t;
        memset(g_rg, 0, sizeof g_rg), memset(g_fed, 1, sizeof g_fed);      /* every track to the master, as at the very first start */
        for (t = 0; t < FD_NT; t++)
            g_rg[t][0] = 1, g_live[t] = 1;
        g_reorder = 1;
    }
    e_init();
    x_init();
    if (!BUILT[0].d)
        gen_all();
}

static void smp_kill(int t, int slot)
{
    int k;
    for (k = 0; k < NMV; k++)
        if (SMP[t].v[k].slot == slot)
            SMP[t].v[k].on = 0;
    for (k = 0; k < 2; k++)                             /* LOOP's heads on it too */
        if (LP[t].h[k].slot == slot)
            LP[t].h[k].on = 0;
}

/* Sounds no pad holds any more. The audio thread may be the one that replaces a sound, and it must not free: it puts
 * the old one here, and a thread that may take the time empties it (d_trash_empty). */
#define NTRASH 64u
static void *g_trash[NTRASH];
static volatile uint32_t g_th, g_tt;
void d_trash(void *d)
{
    const uint32_t h = g_th, n = (h + 1) % NTRASH;
    if (n == __atomic_load_n(&g_tt, __ATOMIC_ACQUIRE)) {        /* 63 replaced and none collected: let it go here, late or not */
        free(d);
        return;
    }
    g_trash[h] = d;
    __atomic_store_n(&g_th, n, __ATOMIC_RELEASE);
}
static volatile int g_trash_busy;                       /* one thread empties at a time; another finds it busy and leaves it */
void d_trash_empty(void)
{
    if (__atomic_exchange_n(&g_trash_busy, 1, __ATOMIC_ACQUIRE))
        return;
    while (g_tt != __atomic_load_n(&g_th, __ATOMIC_ACQUIRE)) {
        free(g_trash[g_tt]);
        __atomic_store_n(&g_tt, (g_tt + 1) % NTRASH, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&g_trash_busy, 0, __ATOMIC_RELEASE);
}
/* A thread that reads a sound off the thread that makes the sound (elasti.c's copy) holds this while it does: nothing
 * put by is freed meanwhile. 0: it is being emptied, or held, now */
int d_trash_hold(void) { return !__atomic_exchange_n(&g_trash_busy, 1, __ATOMIC_ACQUIRE); }
void d_trash_release(void) { __atomic_store_n(&g_trash_busy, 0, __ATOMIC_RELEASE); }

/* a place with no sound in it: a kit's empty pad (docs/M0-AUDIT.md 50). What it held is let go as any other is */
void d_sample_none(int t, int slot)
{
    sample_t old;
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    memset(&SAM[t][slot], 0, sizeof SAM[t][slot]);
    d_sample_missing(t, slot, 0);
    if (old.own)
        d_trash(old.d);
    app_unlock();
}
/* two places of a track change sounds: a kit's pads swapped */
void d_sample_swap(int t, int a, int b)
{
    sample_t x;
    uint8_t h;
    const uint32_t ma = g_miss[t] >> a & 1u, mb = g_miss[t] >> b & 1u;
    app_lock();
    smp_kill(t, a), smp_kill(t, b);
    x = SAM[t][a], SAM[t][a] = SAM[t][b], SAM[t][b] = x;
    h = g_hits[t][a], g_hits[t][a] = g_hits[t][b], g_hits[t][b] = h;
    d_sample_missing(t, a, (int)mb), d_sample_missing(t, b, (int)ma);
    app_unlock();
}
/* A copy of a place's sound for another place. A sound that is the sampler's own to let go is copied whole, into
 * memory the asker took (d_sample_dup, on a thread that may take the time); one that is not (a built-in sound) is
 * simply pointed at again. */
/* where a place's sound starts and ends as its sampler plays it, in frames, and how many it has: as smp_set reckons */
int d_sample_points(int t, int slot, int *ns, int *ne)
{
    const sample_t *sm = &SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)];
    const float *p = P.t[t & (FD_NT - 1)].slot[slot & (FD_NSLOT - 1)].p;
    if (!sm->d || sm->n < 2)
        return 0;
    *ns = (int)(p[SM_START] * (float)(sm->n - 2)), *ne = (int)(p[SM_END] * (float)sm->n);
    if (P.t[t & (FD_NT - 1)].type == TY_SYNTH && P.t[t & (FD_NT - 1)].engine == EN_ELASTI) {       /* an ELASTICAT's sound: the range it reads (docs/M0-AUDIT.md 115) */
        const float *y = P.t[t & (FD_NT - 1)].synth, a = y[EL_RSTART] < y[EL_REND] ? y[EL_RSTART] : y[EL_REND], b = y[EL_RSTART] < y[EL_REND] ? y[EL_REND] : y[EL_RSTART];
        *ns = (int)(a * (float)(sm->n - 2)), *ne = (int)(b * (float)sm->n);
    } else if (p[SM_SNAP] > 0.5f)
        *ns = smp_zero(sm, *ns), *ne = smp_zero(sm, *ne);
    if (*ne > sm->n) *ne = sm->n;
    if (*ns < 0) *ns = 0;
    if (*ne < *ns + 2) *ne = *ns + 2 > sm->n ? sm->n : *ns + 2;
    return sm->n;
}
/* frames a to b of a place's sound, whosever it is, copied into new memory from malloc (two channels: the right's
 * after the left's and four more); 0: none */
float *d_sample_part(int t, int slot, int a, int b, int *ch)
{
    const sample_t *s = &SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)];
    const int n = b - a;
    float *d;
    if (!s->d || a < 0 || b > s->n || n < 2 || !(d = malloc(sizeof(float) * (size_t)(n + 4) * (s->r ? 2 : 1))))
        return 0;
    memcpy(d, s->d + a, sizeof(float) * (size_t)n), memset(d + n, 0, sizeof(float) * 4);
    if (s->r)
        memcpy(d + n + 4, s->r + a, sizeof(float) * (size_t)n), memset(d + 2 * n + 4, 0, sizeof(float) * 4);
    *ch = s->r ? 2 : 1;
    return d;
}
float *d_sample_dup(int t, int slot, int *frames)
{
    const sample_t *s = &SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)];
    float *d;
    *frames = 0;
    if (!s->d || !s->own || s->n < 1 || !(d = malloc(sizeof(float) * (size_t)(s->n + 4) * (s->r ? 2 : 1))))
        return 0;
    memcpy(d, s->d, sizeof(float) * (size_t)s->n);
    memset(d + s->n, 0, sizeof(float) * 4);
    if (s->r)                                           /* its right channel, after the left's frames and four more */
        memcpy(d + s->n + 4, s->r, sizeof(float) * (size_t)s->n), memset(d + 2 * s->n + 4, 0, sizeof(float) * 4);
    *frames = s->n;
    return d;
}
void d_sample_copy2(int t, int a, int tb, int b, float *dup, int frames)       /* .. and from a place of one track to a place of another (a track copied) */
{
    sample_t old;
    app_lock();
    old = SAM[tb][b];
    smp_kill(tb, b);
    SAM[tb][b] = SAM[t][a];
    if (SAM[t][a].own && dup && frames == SAM[t][a].n)
        SAM[tb][b].d = dup, SAM[tb][b].r = SAM[t][a].r ? dup + frames + 4 : 0;       /* its own copy */
    else {
        if (SAM[t][a].own)                              /* no copy came for a sound that needed one: the pad is silent, not sharing */
            memset(&SAM[tb][b], 0, sizeof SAM[tb][b]);
        if (dup)
            d_trash(dup);
    }
    d_sample_missing(tb, b, (int)(g_miss[t] >> a & 1u));
    if (old.own)
        d_trash(old.d);
    app_unlock();
}
void d_sample_copy(int t, int a, int b, float *dup, int frames) { d_sample_copy2(t, a, t, b, dup, frames); }
void d_sample_builtin(int t, int slot, int which)
{
    sample_t old;
    if (which < 0 || which >= FD_NBUILTIN)
        which = 0;
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    SAM[t][slot] = BUILT[which];
    SAM[t][slot].own = 0;
    d_sample_missing(t, slot, 0);
    snprintf(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, "builtin:%d", which);
    if (old.own)
        d_trash(old.d);                                   /* inside the lock: one thread at a time puts a sound by */
    app_unlock();
}

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* An AIFF file, as the Move's own library has beside its WAVs (docs/M0-AUDIT.md 58): PCM 8 to 32 bits, most
 * significant byte first; AIFF-C with no compression, or "sowt" (16 bits, least significant first), or 32-bit float.
 * f stands just past the twelve bytes of its head. 1: s holds it, folded to one channel, at most a minute */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }
static int load_aiff(FILE *f, int aifc, sample_t *s, int keep2)
{
    uint8_t ck[8], comm[26];
    long ssnd = -1, i;
    uint32_t ssnd_n = 0;
    int ch = 0, bits = 0, have = 0, little = 0, isfloat = 0, bps, c;
    double rate = 0;
    long frames = 0;
    uint8_t *raw;
    while (fread(ck, 1, 8, f) == 8) {
        const uint32_t sz = be32(ck + 4);
        if (!memcmp(ck, "COMM", 4)) {
            const size_t n = sz < sizeof comm ? sz : sizeof comm;
            uint64_t mant = 0;
            int e, k;
            if (n < 18 || fread(comm, 1, n, f) != n)
                return 0;
            ch = comm[0] << 8 | comm[1], frames = (long)be32(comm + 2), bits = comm[6] << 8 | comm[7];
            e = ((comm[8] & 0x7F) << 8 | comm[9]) - 16383 - 63;       /* the rate: a ten-byte number of its own kind */
            for (k = 0; k < 8; k++)
                mant = mant << 8 | comm[10 + k];
            rate = ldexp((double)mant, e);
            if (aifc && n >= 22) {
                little = !memcmp(comm + 18, "sowt", 4);
                isfloat = !memcmp(comm + 18, "fl32", 4) || !memcmp(comm + 18, "FL32", 4);
                if (!little && !isfloat && memcmp(comm + 18, "NONE", 4) && memcmp(comm + 18, "twos", 4))
                    return 0;                           /* packed some way this does not read */
            }
            fseek(f, (long)(sz - n) + (long)(sz & 1), SEEK_CUR);
            have = 1;
        } else if (!memcmp(ck, "SSND", 4)) {
            uint8_t off[8];
            if (sz < 8 || fread(off, 1, 8, f) != 8)
                return 0;
            ssnd = ftell(f) + (long)be32(off), ssnd_n = sz - 8 - be32(off);
            fseek(f, (long)(sz - 8) + (long)(sz & 1), SEEK_CUR);
        } else
            fseek(f, (long)sz + (long)(sz & 1), SEEK_CUR);
        if (have && ssnd >= 0)
            break;
    }
    bps = (bits + 7) / 8;
    if (!have || ssnd < 0 || ch < 1 || ch > 8 || bps < 1 || bps > 4 || rate < 1000 || rate > 400000 || (isfloat && bps != 4))
        return 0;
    if (frames > (long)(ssnd_n / (uint32_t)(ch * bps)))
        frames = (long)(ssnd_n / (uint32_t)(ch * bps));
    if (frames > (long)rate * (keep2 ? FD_SND_SECS : FD_SND_SECS_AU))      /* (an audio track's, folded to one, may be longer: 593) */
        frames = (long)rate * (keep2 ? FD_SND_SECS : FD_SND_SECS_AU);
    if (frames < 2 || fseek(f, ssnd, SEEK_SET) != 0)
        return 0;
    raw = malloc((size_t)frames * (size_t)(ch * bps));
    keep2 = keep2 && ch >= 2;                           /* two channels kept as two (docs/M0-AUDIT.md 85): the right's frames after the left's and four more */
    s->d = calloc(((size_t)frames + 4) * (keep2 ? 2 : 1), sizeof(float));
    if (!raw || !s->d) {
        free(raw), free(s->d), s->d = 0;
        return 0;
    }
    s->r = keep2 ? s->d + frames + 4 : 0;
    frames = (long)fread(raw, (size_t)(ch * bps), (size_t)frames, f);
    for (i = 0; i < frames; i++) {
        float x = 0, two[2] = { 0, 0 }, sv;
        for (c = 0; c < ch; c++) {
            const uint8_t *q = raw + (i * ch + c) * bps;
            uint8_t b[4] = { 0, 0, 0, 0 };
            int k;
            for (k = 0; k < bps; k++)                   /* into the most significant bytes, most significant first */
                b[k] = little ? q[bps - 1 - k] : q[k];
            if (isfloat) { const uint32_t u = be32(b); memcpy(&sv, &u, 4); }
            else sv = (float)(int32_t)be32(b) / 2147483648.0f;
            x += sv;
            if (c < 2)
                two[c] = sv;
        }
        if (keep2)
            s->d[i] = two[0], s->r[i] = two[1];
        else
            s->d[i] = x / (float)ch;
    }
    free(raw);
    s->n = (int)frames, s->rate = (float)rate, s->own = 1;
    return frames >= 2;
}

/* a WAV file: PCM 8, 16, 24 or 32 bits or 32-bit float, any channels, folded to one. At most a minute is kept, an audio track's four (593). Or
 * an AIFF file (above) */
static int read_sound(const char *path, int au, sample_t *out)       /* au: for an audio track, folded to one channel */
{
    FILE *f;
    uint8_t h[12], ck[8], fmt[40];
    sample_t s;
    int fmt_tag = 0, ch = 0, bits = 0, rate = 0, have = 0;
    const char *base;
    char file[520];
    memset(&s, 0, sizeof s);
    if (!fd_host_file(path, file, sizeof file) || !(f = fopen(file, "rb")))      /* the file its reference means, if this host has one */
        return 0;
    if (fread(h, 1, 12, f) != 12) {
        fclose(f);
        return 0;
    }
    if (!memcmp(h, "FORM", 4) && (!memcmp(h + 8, "AIFF", 4) || !memcmp(h + 8, "AIFC", 4))) {
        if (!load_aiff(f, h[11] == 'C', &s, !au))
            free(s.d), s.d = 0;
        memset(h, 0, sizeof h);                         /* (the loop below is the WAV's: it finds nothing more here) */
        fseek(f, 0, SEEK_END);
    } else if (memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        fclose(f);
        return 0;
    }
    while (!s.d && fread(ck, 1, 8, f) == 8) {
        const uint32_t sz = rd32(ck + 4);
        if (!memcmp(ck, "fmt ", 4)) {
            const size_t n = sz < sizeof fmt ? sz : sizeof fmt;
            if (fread(fmt, 1, n, f) != n)
                break;
            fmt_tag = fmt[0] | fmt[1] << 8, ch = fmt[2] | fmt[3] << 8, rate = (int)rd32(fmt + 4), bits = fmt[14] | fmt[15] << 8;
            if (fmt_tag == 0xFFFE && n >= 26)
                fmt_tag = fmt[24] | fmt[25] << 8;
            fseek(f, (long)(sz - n) + (long)(sz & 1), SEEK_CUR);
            have = 1;
        } else if (!memcmp(ck, "data", 4) && have) {
            const int bps = bits / 8;
            long frames = ch > 0 && bps > 0 ? (long)(sz / (uint32_t)(ch * bps)) : 0;
            uint8_t *raw;
            long i;
            int c, keep2;
            if (frames > (long)rate * (au ? FD_SND_SECS_AU : FD_SND_SECS))
                frames = (long)rate * (au ? FD_SND_SECS_AU : FD_SND_SECS);
            if (frames < 2 || (fmt_tag != 1 && fmt_tag != 3) || ch > 8 || rate < 1000)
                break;
            raw = malloc((size_t)frames * (size_t)(ch * bps));
            keep2 = ch >= 2 && !au;       /* two channels kept as two, but for an audio track's clip, which plays one */
            s.d = calloc(((size_t)frames + 4) * (keep2 ? 2 : 1), sizeof(float));
            if (!raw || !s.d) {
                free(raw), free(s.d), s.d = 0;
                break;
            }
            s.r = keep2 ? s.d + frames + 4 : 0;
            frames = (long)fread(raw, (size_t)(ch * bps), (size_t)frames, f);
            for (i = 0; i < frames; i++) {
                float x = 0, two[2] = { 0, 0 }, sv;
                for (c = 0; c < ch; c++) {
                    const uint8_t *q = raw + (i * ch + c) * bps;
                    if (fmt_tag == 3 && bps == 4) memcpy(&sv, q, 4);
                    else if (bps == 1) sv = ((float)q[0] - 128.0f) / 128.0f;
                    else if (bps == 2) sv = (float)(int16_t)(q[0] | q[1] << 8) / 32768.0f;
                    else if (bps == 3) sv = (float)((int32_t)((uint32_t)q[0] << 8 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 24) >> 8) / 8388608.0f;
                    else sv = (float)(int32_t)rd32(q) / 2147483648.0f;
                    x += sv;
                    if (c < 2)
                        two[c] = sv;
                }
                if (keep2)
                    s.d[i] = two[0], s.r[i] = two[1];
                else
                    s.d[i] = x / (float)ch;
            }
            free(raw);
            s.n = (int)frames, s.rate = (float)rate, s.own = 1;
            break;
        } else
            fseek(f, (long)sz + (long)(sz & 1), SEEK_CUR);
    }
    fclose(f);
    if (!s.d || s.n < 2) {
        free(s.d);
        return 0;
    }
    base = strrchr(path, '/');
    snprintf(s.name, sizeof s.name, "%s", base ? base + 1 : path);
    if (strrchr(s.name, '.'))
        *strrchr(s.name, '.') = 0;
    if (!strncmp(path, "proj:", 5) && strlen(s.name) > 9 && s.name[strlen(s.name) - 9] == '-')      /* a stored sound's name, without the mark of what it holds */
        s.name[strlen(s.name) - 9] = 0;
    *out = s;
    return 1;
}
int d_sample_read(const char *path, fd_samp *out) { return read_sound(path, 0, out); }         /* a sound's file into memory that is nobody's yet: its two channels, where it has two */
int d_sample_load(int t, int slot, const char *path)
{
    sample_t s, old;
    if (!strncmp(path, "builtin:", 8)) {
        d_sample_builtin(t, slot, atoi(path + 8));
        return 1;
    }
    if (!read_sound(path, P.t[t].type == TY_AUDIO, &s))
        return 0;
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    SAM[t][slot] = s;
    d_sample_missing(t, slot, 0);
    snprintf(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, "%s", path);
    if (old.own)
        d_trash(old.d);                                   /* inside the lock: one thread at a time puts a sound by */
    app_unlock();
    return 1;
}

void d_sample_set(int t, int slot, float *d, int n, float rate, const char *name) { d_sample_set2(t, slot, d, n, 1, rate, name); }
int d_sample_ch(int t, int slot) { const sample_t *s = &SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)]; return !s->d ? 0 : s->r ? 2 : 1; }
const float *d_sample_right(int t, int slot) { return SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)].r; }
void d_sample_out(int t, int slot, fd_samp *out)
{
    app_lock();
    smp_kill(t, slot);
    *out = SAM[t][slot];
    memset(&SAM[t][slot], 0, sizeof SAM[t][slot]);
    app_unlock();
}
void d_sample_in(int t, int slot, const fd_samp *in)
{
    sample_t old;
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    SAM[t][slot] = *in;
    d_sample_missing(t, slot, 0);
    if (old.own)
        d_trash(old.d);
    app_unlock();
}
void d_samp_free(fd_samp *s)
{
    if (s->own && s->d)
        d_trash(s->d);
    memset(s, 0, sizeof *s);
}
void d_sample_set2(int t, int slot, float *d, int n, int ch, float rate, const char *name)
{
    sample_t s, old;
    memset(&s, 0, sizeof s);
    s.d = d, s.r = ch == 2 ? d + n + 4 : 0, s.n = n, s.rate = rate, s.own = 1;
    snprintf(s.name, sizeof s.name, "%s", name);
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    SAM[t][slot] = s;
    d_sample_missing(t, slot, 0);
    if (P.t[t].slot[slot].src == SRC_EXT)
        P.t[t].slot[slot].id = 0;                       /* (an instrument from outside was there: a sampler is another device) */
    P.t[t].slot[slot].src = SRC_SAMPLE;
    snprintf(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, "page:%s", name);
    if (old.own)
        d_trash(old.d);                                   /* inside the lock: one thread at a time puts a sound by */
    app_unlock();
}

void d_sample_lend(int t, int slot, float *d, int n, const char *name)
{
    sample_t s, old;
    memset(&s, 0, sizeof s);
    s.d = d, s.n = n, s.rate = FD_SR, s.own = 0;        /* not the sampler's to let go */
    snprintf(s.name, sizeof s.name, "%s", name);
    app_lock();
    old = SAM[t][slot];
    smp_kill(t, slot);
    SAM[t][slot] = s;
    d_sample_missing(t, slot, 0);
    if (P.t[t].slot[slot].src == SRC_EXT)
        P.t[t].slot[slot].id = 0;                       /* (an instrument from outside was there: a sampler is another device) */
    P.t[t].slot[slot].src = SRC_SAMPLE;
    snprintf(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, "page:%s", name);
    if (old.own)
        d_trash(old.d);
    app_unlock();
}
int d_sample_settle(int t, int slot, const float *lent, float *copy)
{
    sample_t *s = &SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)];
    if (!lent || s->d != lent)
        return 0;
    s->own = 1;
    if (!copy)
        return 2;
    s->d = copy;                                        /* the same sound, frame for frame: what is reading it reads on */
    return 1;
}

const char *d_sample_name(int t, int slot) { return SAM[t][slot].d ? SAM[t][slot].name : "EMPTY"; }
int d_sample_frames(int t, int slot) { return SAM[t][slot].n; }
int d_sample_own(int t, int slot) { return SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)].own != 0; }
long d_sample_bytes(void)
{
    long n = 0;
    int t, s;
    for (t = 0; t < FD_NT; t++)
        for (s = 0; s < FD_NSLOT; s++)
            if (SAM[t][s].d && SAM[t][s].own)
                n += (long)(SAM[t][s].n + 4) * (long)sizeof(float) * (SAM[t][s].r ? 2 : 1);
    return n;
}
const float *d_sample_data(int t, int slot) { return SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)].d; }
double d_sample_secs(int t, int slot) { const sample_t *s = &SAM[t][slot & (FD_NSLOT - 1)]; return s->d && s->rate > 0 ? (double)s->n / (double)s->rate : 0; }
int d_sample_rate(int t, int slot) { return SAM[t & (FD_NT - 1)][slot & (FD_NSLOT - 1)].rate; }

/* where the newest note of a sampler's sound is reading it, 0..1 of the sound; -1: none is sounding */
float d_smp_pos(int t, int slot)
{
    const sample_t *sm = &SAM[t][slot & (FD_NSLOT - 1)];
    const smp_voice *best = 0;
    int k;
    for (k = 0; k < NMV; k++) {
        const smp_voice *v = &SMP[t].v[k];
        if (v->on && v->slot == slot && (!best || v->age > best->age))
            best = v;
    }
    return best && sm->n > 1 ? (float)(best->pos / (double)sm->n) : -1;
}
float d_sample_peak(int t, int slot, int i, int n) { return d_sample_peak_in(t, slot, i, n, 0, 1); }
/* .. or of the stretch of it between two places, 0..1: for a picture that looks at a part of the sound closely */
/* A picture of a sound is asked for column by column, thirty times a second, and each column reads up to 64 frames
 * spread over its part of the sound. For a long sound none of that is in the processor's cache: with a pad of 16
 * seconds chosen and nothing playing, the Move's longest block went from 17% of its time to 55%, the screen drawn
 * under the lock the sound is made under (measured on the Move, docs/M0-AUDIT.md 160). So the columns are kept: the
 * last four pictures asked for, each made whole the first time and after that a sixteenth of it afresh each time it
 * is asked for, so a sound that is still being recorded or baked is all new again within half a second. Asked for
 * only under that lock, or where one thread does everything. */
#define PKN 4
#define PKW 512
static struct { const float *d; int n, cols; float from, to; uint32_t tick, used; float pk[PKW]; uint8_t have[PKW]; } PKC[PKN];
static uint32_t g_pk_used;
static float peak_col(const sample_t *s, int i, int n, float from, float to);
float d_sample_peak_in(int t, int slot, int i, int n, float from, float to)
{
    const sample_t *s = &SAM[t][slot];
    int e, old = 0;
    if (!s->d || n < 1)
        return 0;
    from = from < 0 ? 0 : from > 1 ? 1 : from, to = to < from ? from : to > 1 ? 1 : to;
    if (n > PKW || i < 0 || i >= n)
        return peak_col(s, i, n, from, to);
    for (e = 0; e < PKN; e++) {
        if (PKC[e].d == s->d && PKC[e].n == s->n && PKC[e].cols == n && PKC[e].from == from && PKC[e].to == to)
            break;
        if (PKC[e].used < PKC[old].used)
            old = e;
    }
    if (e == PKN) {                                     /* a picture not kept: in the place of the one longest not asked for */
        e = old;
        PKC[e].d = s->d, PKC[e].n = s->n, PKC[e].cols = n, PKC[e].from = from, PKC[e].to = to, PKC[e].tick = 0;
        memset(PKC[e].have, 0, sizeof PKC[e].have);
    }
    if (i == 0)
        PKC[e].tick++, PKC[e].used = ++g_pk_used;
    if (!PKC[e].have[i] || ((PKC[e].tick + (uint32_t)i) & 15u) == 0)
        PKC[e].pk[i] = peak_col(s, i, n, from, to), PKC[e].have[i] = 1;
    return PKC[e].pk[i];
}
/* A clip's picture in the arranger (docs/M0-AUDIT.md 551) is asked for once and kept by the page: read past the four kept above, so it puts none
 * of them out */
float d_sample_peak_once(int t, int slot, int i, int n)
{
    const sample_t *s = &SAM[t][slot];
    return s->d && n > 0 && i >= 0 && i < n ? peak_col(s, i, n, 0, 1) : 0;
}
/* a sound is another when its memory or its length is: a new one is always made while the one before it still stands */
uint32_t d_sounds_mark(int t)
{
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < 16; i++) {
        const uint64_t a = (uint64_t)(uintptr_t)SAM[t][i].d;
        h = (h ^ (uint32_t)a) * 16777619u, h = (h ^ (uint32_t)(a >> 32)) * 16777619u, h = (h ^ (uint32_t)SAM[t][i].n) * 16777619u;
    }
    return h;
}
static float peak_col(const sample_t *s, int i, int n, float from, float to)
{
    float pk = 0;
    int a, b, k, stp, f0, f1;
    f0 = (int)(from * (float)s->n), f1 = (int)(to * (float)s->n);
    if (f1 - f0 < n)                                    /* closer than a frame a column: as close as that, and no closer */
        f1 = f0 + n > s->n ? s->n : f0 + n, f0 = f1 - n < 0 ? 0 : f1 - n;
    a = f0 + (int)((int64_t)(f1 - f0) * i / n), b = f0 + (int)((int64_t)(f1 - f0) * (i + 1) / n);
    if (b > s->n)
        b = s->n;
    stp = (b - a) / 64 + 1;
    for (k = a; k < b; k += stp)
        if (fabsf(s->d[k]) > pk)
            pk = fabsf(s->d[k]);
    return pk;
}
