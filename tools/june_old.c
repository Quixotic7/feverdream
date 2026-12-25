/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* KEPT AS IT WAS (docs/M0-AUDIT.md 814): core/june.c of commit f4335c1, to the letter from the next comment on. JUNE was then made lighter, which was
 * allowed only if it does not change the sound; this is what it is held against, sample for sample (tools/junesame.c, make june-same). Nothing
 * else uses it. Its names from outside are changed by the Makefile (E_JUNE is E_JUNE_old_s, and so on), so it stands beside the present one in one
 * program. It is not mended or tidied: a change of JUNE's sound that is meant ends the comparison, or is made here too. Made here too so far: a voice
 * knows its note by a number (811). */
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
} ju_voice;

typedef struct { float b0, a1, a2, k, p; } ju_lpc;   /* the chorus's low-pass: a biquad (b0 · 1, 2, 1) and a one-pole */
typedef struct { float s1, s2, x1, y1; } ju_lp;

typedef struct {
    ju_voice v[NJV];
    int track;                                          /* whose hand it reads, t + 1; 0: nobody's */
    uint32_t age, frames, idle;
    int held, stack[16], nstack, rr;                    /* keys held; the same in order, the last on top (UNISON's); (rr: no longer used) */
    float last;                                         /* the key struck last: POLY 2 slides from it */
    float lph, ldel, lin;                               /* the LFO's phase; how far through its DELAY; how much of it is let in */
    struct {                                            /* what falls away when nothing sounds (made nothing when tiny) */
        float ds[2][5];                                 /* down from the doubled rate: each path's last in, then each allpass's last out */
        float hp, mx, my;                               /* the HPF; the 0.35 Hz high-pass on the six together: last in and out (7.6 item 2) */
        ju_lp pre, post[2], npre[2];                    /* the chorus's low-pass before the line, after each side's read, and each side's
                                                           noise's own "before" */
        float hn[2][6];                                 /* each side's noise: under 20 kHz (in, out), the shelf, the swish (in, out, low-pass) */
    } q;
    float cph, cfade;                                   /* the chorus's LFO; how far in it is (0 the dry alone) */
    float sm[JU_NP];                                    /* the values as the voices hear them: a knob's, a macro's, a modulator's, through a 15 ms smoother (9.11) */
    int smset, hpm, hpold;                              /* sm begun; the HIGH PASS sounding now (and one: 0 none yet); the one fading out */
    float hpfade, hp2;                                  /* a HIGH PASS change: how much of the one before is still heard, and its own filter */
    int cmode;                                          /* the chorus as it sounds now (a change goes through the dry alone) */
    float line[CHN];
    int wp;
    uint32_t rng, hrng[2];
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
static float sat(float x)                               /* tanh, near enough, and cheap */
{
    x = x < -3 ? -3 : x > 3 ? 3 : x;
    return x * (27 + x * x) / (27 + 9 * x * x);
}
static float noise(uint32_t *r)
{
    *r = *r * 1664525u + 1013904223u;
    return (float)(int32_t)*r / 2147483648.0f;
}
/* What a jump of one leaves near it, s steps away (0..2), on the side before it; on the side after it is less this
 * (7.6 item 6). Two steps either way: the jump made of the integral of a cubic B-spline, four steps wide, whose
 * spectrum falls away fast, so at the doubled rate almost nothing folds back under 20 kHz */
static float bq(float s)
{
    if (s < 1)
        return 0.5f - (4 * s - 2 * s * s * s + 0.75f * s * s * s * s) * (1 / 6.0f);
    s = 2 - s, s *= s;
    return s * s * (1 / 24.0f);
}
/* down from the doubled rate: a half-band of two paths of four first-order allpasses each (the elliptic kind), flat to
 * 21 kHz and 100 dB down from 24 kHz. st: the path's last input, then each allpass's last output */
static const float DS0[4] = { 0.040633461f, 0.300757056f, 0.609524315f, 0.849223810f };
static const float DS1[4] = { 0.150505129f, 0.460774505f, 0.738503841f, 0.949742784f };
static float ap4(float *st, const float *c, float x)
{
    int j;
    for (j = 0; j < 4; j++) {
        const float y = c[j] * (x - st[j + 1]) + st[j];
        st[j] = x, x = y;
    }
    st[4] = x;
    return x;
}
/* the chorus (7.6 item 7): I and II triangles, I+II a sine, about 3.3 ms; their rates (Hz) and how far either way (ms) */
static const float CRATE[4] = { 0, 0.514f, 0.842f, 7.85f }, CDEP[4] = { 0, 2.13f, 1.71f, 0.236f };
static float tap(const float *line, int wp, float d)    /* d frames back in the line, read by a cubic through the four nearest */
{
    const int n = (int)d, i = wp - n + CHN;
    const float f = d - (float)n;
    const float x0 = line[(i + 1) & (CHN - 1)], x1 = line[i & (CHN - 1)], x2 = line[(i - 1) & (CHN - 1)], x3 = line[(i - 2) & (CHN - 1)];
    const float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2 * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * f + c2) * f + c1) * f + x1;
}
static float lp_run(ju_lp *f, const ju_lpc *c, float x)
{
    const float y = c->b0 * x + f->s1, o = c->k * (y + f->x1) + c->p * f->y1;
    f->s1 = 2 * c->b0 * x - c->a1 * y + f->s2;
    f->s2 = c->b0 * x - c->a2 * y;
    f->x1 = y, f->y1 = o;
    return o;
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
    int i;
    for (i = 0; i < JU_NP; i++) {
        float w;
        if (!((only >> i) & 1u))
            continue;
        w = from[i];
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
static int ju_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    june_t *z = state;
    const float *const raw = x->v, *b = z->sm;          /* (b: the values as the voices hear them, through the control smoother) */
    const float sr = x->rate > 0 ? x->rate : (float)FD_SR, sr2 = 2 * sr;
    const int steps = raw[JU_FSTEP] >= 0.5f;
    const float sma = 1.0f - expf(-(float)SUBN / (0.015f * sr));      /* (15 ms) */
    const ju_voice *const nv = (smooth(z->sm, raw, ~0u, 0, steps, !z->smset), z->smset = 1, newest_on(z));     /* (the values that move in steps, as they are) */
    const int t = z->track - 1, assign = (int)b[JU_ASSIGN], chorus = (int)BP(JU_CHORUS), hpf = (int)BP(JU_HPF);
    const float bend = t >= 0 ? 2 * md_expr(t, XS_BEND) - 1 : 0;
    const float lever0 = t >= 0 ? (md_expr(t, XS_WHEEL) > md_expr(t, XS_PRESS) ? md_expr(t, XS_WHEEL) : md_expr(t, XS_PRESS)) : 0;
    const float gain = JU_OUT * powf(10.0f, ((BP(JU_LEVEL) * 2 - 1) * JU_LEVEL_DB) / 20.0f) * (assign == JU_UNISON ? 0.55f : 1.0f);
    const float hpa = 1.0f - expf(-2 * PI * (hpf == 0 ? 120.0f : hpf == 2 ? 240.0f : 720.0f) / sr);
    const float hpst = 1.0f / (0.005f * sr);
    float hpb;
    if (!z->hpm)                                        /* HIGH PASS changed: the one before fades out over 5 ms as the new one comes in (9.11) */
        z->hpm = hpf + 1;
    else if (z->hpm - 1 != hpf)
        z->hpold = z->hpm - 1, z->hp2 = z->q.hp, z->hpfade = 1, z->hpm = hpf + 1;
    hpb = 1.0f - expf(-2 * PI * (z->hpold == 0 ? 120.0f : z->hpold == 2 ? 240.0f : 720.0f) / sr);
    const float mhc = expf(-2 * PI * 0.35f / sr);
    /* the voices at twice the rate: the 1.6 Hz high-passes, the cutoff's smoother (0.52 ms) and the gain's (0.687 ms),
     * the last two moved once a frame */
    const float hpc = expf(-2 * PI * 1.6f / sr2), gsc = 1.0f - expf(-1.0f / (0.00052f * sr)), vcc = 1.0f - expf(-1.0f / (0.000687f * sr));
    /* the chorus: its low-pass (7.6 item 7), a change's 5 ms, the line's middle in frames; the hiss (item 8), at 20 % the
     * machine's and scaled by HISS from there, against the voices' own level (JU_OUT); its shelf's low-pass at 6 kHz
     * (so the shelf turns up from 3 kHz), the swish's band 800 Hz to 4 kHz */
    const float hiss = BP(JU_HISS) * (1 / 0.2f) * JU_OUT, fst = 1.0f / (0.005f * sr), cmid = 3.30f * 0.001f * sr;
    const float k6 = tanf(PI * 6000.0f / sr) / (1 + tanf(PI * 6000.0f / sr)), p6 = 1 - 2 * k6, chp = expf(-2 * PI * 800.0f / sr), c4 = 1.0f - expf(-2 * PI * 4000.0f / sr);
    ju_lpc lc;
    float mono[SUBN], mono2[2 * SUBN];
    int i0, k, voices = 0;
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
    {   /* the chorus's low-pass, the same before the line and after it: a second-order Butterworth at 9.66 kHz and a
         * one-pole at 20 kHz, both by the bilinear transform; the two together -0.4 dB at 5 kHz, -7 at 10, -29 at 15 */
        const float K = tanf(PI * 9660.0f / sr), K2 = tanf(PI * (sr > 44000 ? 20000.0f : 0.45f * sr) / sr), nn = 1 / (1 + K * 1.41421356f + K * K);
        lc.b0 = K * K * nn, lc.a1 = 2 * (K * K - 1) * nn, lc.a2 = (1 - K * 1.41421356f + K * K) * nn;
        lc.k = K2 / (1 + K2), lc.p = (1 - K2) / (1 + K2);
    }
    for (i0 = 0; i0 < n; i0 += SUBN) {
        const int m = n - i0 < SUBN ? n - i0 : SUBN;
        float tri;
        int i, any = 0;
        smooth(z->sm, raw, ~0u, sma, steps, 0);          /* (the control smoother, a step of it each control frame) */
        for (k = 0; k < NJV; k++)
            for (i = 0; i < JU_NP && z->v[k].on && z->v[k].fol; i++)
                if (z->v[k].fol >> i & 1u)
                    z->v[k].lv[i] = raw[i];
        for (k = 0; k < NJV; k++)
            if (z->v[k].on && z->v[k].mask)
                smooth(z->v[k].ls, z->v[k].lv, z->v[k].mask, sma, steps, 0);
        z->lph += expmap(JU_RATE_LO, JU_RATE_HI, BP(JU_LRATE)) * (float)m / sr;     /* one LFO for all six, a triangle */
        z->lph -= (float)(int)z->lph;
        tri = 4 * fabsf(z->lph - 0.5f) - 1;
        if (z->held) {
            const float dl = BP(JU_LDELAY) * JU_DELAY_HI * 0.001f * sr;
            z->ldel = dl < 1 ? 1 : z->ldel + (float)m / dl;
            z->ldel = z->ldel > 1 ? 1 : z->ldel;
        }
        z->lin = z->ldel < 0.5f ? 0 : (z->ldel - 0.5f) * 2;   /* nothing for the first half of DELAY, then it comes in */
        memset(mono2, 0, sizeof mono2);
        for (k = 0; k < NJV; k++) {
            ju_voice *const v = &z->v[k];
            float dt, pw, fc, g, G, G2, G3, G4, kres, kc, ca, cd, cr, sus, glide, amp, oct, mix_s, mix_p, mix_sub, mix_n;
            int gate_vca;
            if (!v->on)
                continue;
            any = 1;
            {                                           /* the pitch: the key, sliding; the range; the wheel; the LFO */
                const float porta = SP(JU_PORTA), lever = md_hard(lever0, v->ch);        /* (its note's own pressure with it, and below its own bend, in semitones whatever BEND is: 807) */
                const float vib = 12 * SP(JU_DLFO) * SP(JU_DLFO) * z->lin + 12 * SP(JU_MODLFO) * SP(JU_MODLFO) * lever;
                glide = porta > 0.001f ? coef(expmap(JU_PORTA_LO, JU_PORTA_HI, porta), sr / (float)m)
                      : v->slid ? coef(60.0f, sr / (float)m) : 1;                   /* a slide bends even with PORTA off: 60 ms */
                if (v->slid && fabsf(v->target - v->semi) < 0.01f)
                    v->slid = 0;
                v->semi += (v->target - v->semi) * glide;
                dt = 440.0f * powf(2.0f, (v->semi - 69 + 12 * (SP(JU_RANGE) - 1) + bend * SP(JU_BEND) + md_ch[v->ch].st[1] + vib * tri + VDET[k] * 0.01f) / 12.0f) / sr;
                dt = dt > 0.45f ? 0.45f : dt;
            }
            {                                           /* the pulse's width: 0 a square, the top narrowest */
                const int by = (int)SP(JU_PWMBY);
                const float a = SP(JU_PWM), src = by == JU_BY_MAN ? 1 : by == JU_BY_ENV ? v->env : 0.5f + 0.5f * tri * z->lin;  /* LFO DELAY holds its swing back here too */
                pw = 0.5f - 0.45f * a * src;
            }
            if (v->dts <= 0)                            /* (a voice's first frames: its controls start where they are) */
                v->dts = dt, v->pws = pw;
            oct = (SP(JU_FENV) * 2 - 1) * 9 * v->env + SP(JU_FLFO) * 4 * tri * z->lin + SP(JU_KEY) * (v->semi - 60) / 12.0f
                  + SP(JU_BENDF) * 4 * bend + VCUT[k];
            fc = expmap(JU_FREQ_LO, JU_FREQ_HI, SP(JU_FREQ)) * powf(2.0f, oct);
            v->cutk = SP(JU_FREQ) + oct * (1.0f / 10.9658f);        /* (FREQ spans log2(40000 / 20) octaves) */
            fc = fc < 8 ? 8 : fc > 0.85f * sr ? 0.85f * sr : fc;   /* up to 0.85 of the doubled rate's half: 37.5 kHz (7.6 item 5) */
            g = tanf(PI * fc / sr2);
            if (v->gs <= 0)
                v->gs = g;
            kres = 4.3f * SP(JU_RES);
            /* the amplifier that feeds the resonance back also takes the input in, so the resonance costs the bass little:
             * about 2.5 dB at 50 %, 3.3 dB at full (7.6 item 5) */
            kc = kres * JU_RESIN;
            ca = coef_n(expmap(JU_A_LO, JU_A_HI, SP(JU_A)) * VENV[k], sr, 1.466f);      /* the top reached at ATTACK's time */
            cd = coef_n(expmap(JU_A_LO, JU_DR_HI, SP(JU_D)) * VENV[k], sr, 4.6f);       /* DECAY and RELEASE: a hundredth left at theirs */
            cr = coef_n(expmap(JU_A_LO, JU_DR_HI, SP(JU_R)) * VENV[k], sr, 4.6f);
            sus = SP(JU_S);
            gate_vca = (int)SP(JU_VCABY) == 1;
            amp = 0.5f * ((1 - SP(JU_VEL)) + SP(JU_VEL) * v->vel);
            mix_s = SP(JU_SAW) >= 0.5f ? 0.25f : 0, mix_p = SP(JU_PULSE) >= 0.5f ? 0.25f : 0, mix_sub = 0.25f * SP(JU_SUB);
            mix_n = 0.25f * 1.41421356f * SP(JU_NOISE);     /* (noise made at the doubled rate: half its power is above the band, given back) */
            {
            const float dt0 = v->dts, pw0 = v->pws, ddt = (dt - dt0) / (float)m, dpw = (pw - pw0) / (float)m;
            /* (what runs twice a frame kept at hand for the frames of this pass, and put back after) */
            float ph = v->ph, sb = v->sub, s0 = v->s[0], s1 = v->s[1], s2 = v->s[2], s3 = v->s[3], hx0 = v->hx[0], hy0 = v->hy[0], hx1 = v->hx[1], hy1 = v->hy[1];
            uint32_t rng = v->rng;
            for (i = 0; i < m; i++) {
                const float dtc = dt0 + ddt * (float)(i + 1), pwc = pw0 + dpw * (float)(i + 1), d2 = dtc * 0.5f, id2 = 1 / d2, w2 = 2 * d2;   /* pitch and width move every frame (7.6 item 3) */
                float a0, a1, a2, a3, yin, inv, gq;
                int h;
                v->gs += (g - v->gs) * gsc;             /* the cutoff through a smoother of 0.52 ms */
                G = v->gs / (1 + v->gs), G2 = G * G, G3 = G2 * G, G4 = G3 * G;
                a3 = 1 - G, a2 = G * a3, a1 = G2 * a3, a0 = G3 * a3, inv = 1 / (1 + kres * G4), yin = G4 * (1 + kc) * inv, gq = G * (1 / 0.35f);
                /* the envelope, and the gate */
                if (v->stage == 0) {
                    v->env += (1.3f - v->env) * ca;
                    if (v->env >= 1)
                        v->env = 1, v->stage = 1;
                } else if (v->stage == 1) {
                    v->env += (sus - v->env) * cd;
                    v->env = fabsf(v->env - sus) < 1e-7f ? sus : v->env;     /* arrived: held there, not crept toward for ever */
                } else
                    v->env -= v->env * cr;
                v->gatev += ((v->gate ? 1.0f : 0.0f) - v->gatev) * 0.02f;
                if (v->kill > 0)
                    v->kill *= 0.993f;
                v->vca += (amp * (gate_vca ? v->gatev : v->env) * (v->kill > 0 ? v->kill : 1) - v->vca) * vcc;     /* the gain through 0.687 ms */
                for (h = 0; h < 2; h++) {               /* the oscillators and the filter twice a frame (7.6 items 5 and 6) */
                    float o = 0, y, u, w, qa, qb;
                    ph += d2;
                    if (ph >= 1)
                        ph -= 1, sb = -sb;
                    qa = ph < w2 ? bq(ph * id2) : 0;    /* a turn just gone, or just coming */
                    qb = 1 - ph < w2 ? bq((1 - ph) * id2) : 0;
                    if (mix_s)
                        o += mix_s * (2 * ph - 1 - 2 * (qb - qa));
                    if (mix_p) {                        /* centred at every width: no steady offset however narrow (7.6 item 2) */
                        float p2 = ph - pwc, ra, rb;
                        p2 += p2 < 0 ? 1 : 0;
                        ra = p2 < w2 ? bq(p2 * id2) : 0, rb = 1 - p2 < w2 ? bq((1 - p2) * id2) : 0;
                        o += mix_p * ((ph < pwc ? 1.0f : -1.0f) + 2 * (qb - qa) - 2 * (rb - ra) - (2 * pwc - 1));
                    }
                    if (mix_sub)
                        o += mix_sub * sb * (1 - 2 * (qa + qb));
                    o += mix_n ? mix_n * noise(&rng) : 1e-5f * noise(&rng);     /* (a breath of noise, as there always is: the filter sings with nothing else) */
                    hy0 = hpc * (hy0 + o - hx0), hx0 = o, o = hy0;     /* 1.6 Hz before the filter */
                    /* the ladder: the feedback solved for this step, then the four in turn. What bends is the feedback and
                     * each stage's step from its input to its output, not what comes in (7.6 item 1) */
                    o *= 0.142f;                        /* the filter's own level: in at 0.142, where a full oscillator leaves it near a line */
                    y = yin * o + (a0 * s0 + a1 * s1 + a2 * s2 + a3 * s3) * inv;
                    u = o - kres * sat((y - JU_RESIN * o) * (1 / 0.142f)) * 0.142f;
                    w = sat((u - s0) * 0.35f) * gq, u = w + s0, s0 = u + w;
                    w = sat((u - s1) * 0.35f) * gq, u = w + s1, s1 = u + w;
                    w = sat((u - s2) * 0.35f) * gq, u = w + s2, s2 = u + w;
                    w = sat((u - s3) * 0.35f) * gq, u = w + s3, s3 = u + w;
                    u *= 1 / 0.142f;
                    hy1 = hpc * (hy1 + u - hx1), hx1 = u, u = hy1;     /* and 1.6 Hz after it */
                    mono2[2 * i + h] += u * v->vca;
                }
            }
            v->ph = ph, v->sub = sb, v->s[0] = s0, v->s[1] = s1, v->s[2] = s2, v->s[3] = s3, v->hx[0] = hx0, v->hy[0] = hy0, v->hx[1] = hx1, v->hy[1] = hy1, v->rng = rng;
            v->dts = dt, v->pws = pw;
            }
            if (!v->gate && v->vca < 1e-4f && ((gate_vca ? v->gatev : v->env) < 1e-4f || (v->kill > 0 && v->kill < 1e-3f)))
                v->on = 0, v->kill = 0;
        }
        z->idle = any ? 0 : z->idle + (uint32_t)m;
        for (i = 0; i < m; i++)                         /* the six together, down to the rate once (a half-band of two allpass paths) */
            mono[i] = 0.5f * (ap4(z->q.ds[0], DS0, mono2[2 * i + 1]) + ap4(z->q.ds[1], DS1, mono2[2 * i]));
        for (i = 0; i < m; i++) {                       /* after the voices: the high-pass, LEVEL, the chorus */
            float s = mono[i];
            z->q.my = mhc * (z->q.my + s - z->q.mx), z->q.mx = s, s = z->q.my;      /* 0.35 Hz: the six together, no offset (7.6 item 2) */
            {
                const float s0 = s;
                z->q.hp += (s - z->q.hp) * hpa;
                s = hpf == 0 ? s + 0.8f * z->q.hp : hpf == 1 ? s : s - z->q.hp;
                if (z->hpfade > 0) {
                    float so;
                    z->hp2 += (s0 - z->hp2) * hpb;
                    so = z->hpold == 0 ? s0 + 0.8f * z->hp2 : z->hpold == 1 ? s0 : s0 - z->hp2;
                    s += (so - s) * z->hpfade;
                    z->hpfade -= hpst;
                }
            }
            s *= gain;                                  /* (nothing bends the six together: 7.6 item 1) */
            z->line[z->wp] = lp_run(&z->q.pre, &lc, s); /* the line and its filters run always, so they are full when the chorus comes in */
            /* a change of mode goes out to the dry alone over 5 ms and comes in as the new one over 5 ms; on and off the same */
            if (z->cmode != chorus) {
                z->cfade -= fst;
                if (z->cfade <= 0)
                    z->cfade = 0, z->cmode = chorus;
            } else if (chorus != JU_CH_OFF)
                z->cfade = z->cfade + fst > 1 ? 1 : z->cfade + fst;
            if (z->cmode == JU_CH_OFF) {
                l[i0 + i] += s, r[i0 + i] += s;
            } else {
                /* two reads of the one line, moved opposite ways about 3.3 ms by one LFO: I and II triangles, I+II a sine.
                 * Each side's own noise goes in where the line does, so it has the line's low-pass on both sides of it */
                const float dep = CDEP[z->cmode] * 0.001f * sr;
                float lfo, w[2];
                int s2;
                z->cph += CRATE[z->cmode] / sr;
                z->cph -= z->cph >= 1 ? 1 : 0;
                lfo = z->cmode == JU_CH_BOTH ? sinf(2 * PI * z->cph) : 4 * fabsf(z->cph - 0.5f) - 1;
                w[0] = tap(z->line, z->wp, cmid + dep * lfo), w[1] = tap(z->line, z->wp, cmid - dep * lfo);
                for (s2 = 0; s2 < 2 && hiss > 0; s2++) {
                    float *const hn = z->q.hn[s2];
                    const float a = noise(&z->hrng[s2]), c = noise(&z->hrng[s2]);
                    const float pos = s2 ? 0.5f - 0.5f * lfo : 0.5f + 0.5f * lfo;   /* how long this side's line is now, 0..1 */
                    float st, sw;
                    st = lc.k * (a + hn[0]) + lc.p * hn[1];                          /* white, under 20 kHz */
                    hn[2] = k6 * (st + hn[1]) + p6 * hn[2], hn[0] = a, hn[1] = st;    /* the shelf: twice it less a low-pass at */
                    st = 2 * st - hn[2];                                             /* 6 kHz, +6 dB above, turning up from 3 kHz */
                    hn[4] = chp * (hn[4] + c - hn[3]), hn[3] = c;                    /* the swish: 800 Hz up */
                    hn[5] += (hn[4] - hn[5]) * c4, sw = hn[5];                        /* to 4 kHz */
                    w[s2] += lp_run(&z->q.npre[s2], &lc, hiss * (JU_HISS_ST * st + JU_HISS_SW * CDEP[z->cmode] * (0.013f + 0.987f * pos) * sw));
                }
                w[0] = lp_run(&z->q.post[0], &lc, w[0]), w[1] = lp_run(&z->q.post[1], &lc, w[1]);
                {
                    const float dry = 1 - (1 - 0.863f) * z->cfade, wet = 1.257f * z->cfade;     /* dry 0.863, each delayed side 1.257 */
                    l[i0 + i] += dry * s + wet * w[0], r[i0 + i] += dry * s + wet * w[1];
                }
            }
            z->wp = (z->wp + 1) & (CHN - 1);
        }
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
