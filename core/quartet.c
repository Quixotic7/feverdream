/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* QUARTET, four oscillators, paraphonic, semi-modular (docs/DEVICES-PLAN.md 5.2). An instrument written to the device
 * interface (device.h): one voice of four oscillators, a mixer, two ladder filters, two envelopes, two LFOs, three
 * attenuators, two amplifiers and a stereo delay, joined inside as the plan's table says, and sixteen cables between
 * its 23 outputs and 44 inputs. A cable is read one frame late (each module's outputs as they were the frame before),
 * so any output can go to any input, a loop included, with no order to settle. Nothing here takes memory, and the
 * work depends only on the frames asked for.
 *
 * Levels: a sound is about ±1; an envelope, a gate, velocity and pressure 0..1; an LFO ±1; PITCH is octaves from
 * middle C. A cable's depth scales its source, -1..1. Into a pitch, 1 is an octave; into a cutoff, 5 octaves. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "quartet.h"

#define PI 3.14159265358979f
#define SUBN 16                 /* frames between the values' readings */
#define DLN 65536               /* the delay's line, each side: 1.48 s */
#define NKEY 8

typedef struct { float s[4]; } ladder;
typedef struct { int stage, was; float v; } qenv;       /* stage: 0 attack, 1 decay and sustain, 2 release, 3 done; was: TRIG high a frame ago */

typedef struct {
    int track;                                          /* t + 1 */
    float ph[4], semi[4], target[4];                    /* each oscillator's phase, where its pitch is and where it goes */
    float sd[4];                                        /* a synced oscillator's sample, given out one late so its reset can be smoothed both sides (review D6) */
    float last[4];                                      /* each oscillator's sound the frame before, for SYNC */
    int keys[NKEY], nkey, rr, gate, slid, pnew;         /* keys held, the last on top; PARA's next oscillator; bending to a slide's key; PARA's oscillator given the newest key */
    float vel, l1ph, l1sh, l2ph, l1sync;
    float ksemi, lastkey;                               /* the newest key as it glides (PITCH's output), and that key, kept when it is let go */
    float opk;                                          /* how loud it has been lately: it rests once this has fallen away */
    int dquiet, begun;                                  /* the delay skipped (MIX at nothing): its line is emptied once; begun: run before */
    ladder f[2];
    qenv fe, ae;
    float out[QO_N];                                    /* the outputs, as they were the frame before */
    float dl[2][DLN], dlp[2], dtime[2], dcx[2], dcy[2];         /* dcx, dcy: what keeps a steady offset out of the delay's loop (review D4) */
    int dw;
    uint32_t rng, idle;
    uint32_t lockw[(FD_NINSTV + 31) / 32];              /* a step's locks on this note */
    float lv[QT_NP];
} quartet_t;

const char *const QT_MOD_NAME[] = { "KEYS", "LFO 1", "OSC", "MIXER", "FILTERS", "ENVELOPES", "OUTPUT", "DELAY", "ATTEN", "LFO 2" };
const char *const QT_OUT_NAME[QO_N] = { "NONE", "PITCH", "GATE", "VEL", "PRESS", "WAVE", "S&H", "NOISE", "OSC 1", "OSC 2", "OSC 3", "OSC 4",
    "MIX OUT", "FILT 1", "FILT 2", "F ENV", "F END", "A ENV", "A END", "ATT 1", "ATT 2", "ATT 3", "TRI", "SQR" };
const char *const QT_OUT_SAY[QO_N] = { "nothing", "key pitch", "gate", "velocity", "pressure", "L F O 1 wave", "L F O 1 sample and hold", "noise",
    "oscillator 1", "oscillator 2", "oscillator 3", "oscillator 4", "mixer out", "filter 1 out", "filter 2 out", "filter envelope",
    "filter envelope end", "amp envelope", "amp envelope end", "attenuator 1", "attenuator 2", "attenuator 3", "L F O 2 triangle", "L F O 2 square" };
const unsigned char QT_OUT_MOD[QO_N] = { 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 4, 4, 5, 5, 5, 5, 8, 8, 8, 9, 9 };
const char *const QT_IN_NAME[QI_N] = { "NONE", "LFO RATE", "LFO SYNC",
    "PITCH 1", "LIN FM 1", "PWM 1", "PITCH 2", "LIN FM 2", "PWM 2", "PITCH 3", "LIN FM 3", "PWM 3", "PITCH 4", "LIN FM 4", "PWM 4",
    "MIX 1", "MIX 2", "MIX 3", "MIX 4", "MIX NOISE", "FILT IN 1", "FILT IN 2", "CUT 1", "CUT 2", "ENV AMT", "F TRIG", "A TRIG",
    "AMP IN 1", "AMP IN 2", "AMP CV 1", "AMP CV 2", "DLY IN 1", "DLY IN 2", "DLY TIME 1", "DLY TIME 2", "DLY FB 1", "DLY FB 2", "DLY MIX",
    "ATT 1 IN", "ATT 1 CV", "ATT 2 IN", "ATT 2 CV", "ATT 3 IN", "ATT 3 CV", "LFO2 RATE" };
const char *const QT_IN_SAY[QI_N] = { "nothing", "L F O 1 rate", "L F O 1 sync",
    "oscillator 1 pitch", "oscillator 1 linear F M", "oscillator 1 pulse width", "oscillator 2 pitch", "oscillator 2 linear F M", "oscillator 2 pulse width",
    "oscillator 3 pitch", "oscillator 3 linear F M", "oscillator 3 pulse width", "oscillator 4 pitch", "oscillator 4 linear F M", "oscillator 4 pulse width",
    "mixer 1", "mixer 2", "mixer 3", "mixer 4", "mixer noise", "filter in 1", "filter in 2", "cutoff 1", "cutoff 2", "envelope amount",
    "filter envelope trigger", "amp envelope trigger", "amplifier in 1", "amplifier in 2", "amplifier C V 1", "amplifier C V 2",
    "delay in 1", "delay in 2", "delay time 1", "delay time 2", "delay feedback 1", "delay feedback 2", "delay mix",
    "attenuator 1 in", "attenuator 1 C V", "attenuator 2 in", "attenuator 2 C V", "attenuator 3 in", "attenuator 3 C V", "L F O 2 rate" };
const unsigned char QT_IN_MOD[QI_N] = { 0, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 5, 5,
    6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 9 };

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, clamp01(v)); }
static float sat(float x)
{
    x = x < -3 ? -3 : x > 3 ? 3 : x;
    return x * (27 + x * x) / (27 + 9 * x * x);
}
static float tanw(float x) { return x * (15 - x * x) / (15 - 6 * x * x); }     /* tan, near enough below 1.35 */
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
/* an oscillator's wave as it is, no smoothing: what a synced one is made from */
static float naive(int w, float ph, float pw) { return w == QW_TRI ? 4 * fabsf(ph - 0.5f) - 1 : w == QW_SAW ? 2 * ph - 1 : ph < pw ? 1.0f : -1.0f; }
static float coef(float ms, float sr, float n) { return 1.0f - expf(-n / (ms * 0.001f * sr)); }
/* a ladder, as JUNE's: the feedback solved for the frame, the drive into it bent */
static float ladder_run(ladder *f, float x, float G, float k)
{
    const float G2 = G * G, G3 = G2 * G, G4 = G3 * G, b = 1 - G;
    const float S = G3 * b * f->s[0] + G2 * b * f->s[1] + G * b * f->s[2] + b * f->s[3];
    const float y = (G4 * x + S) / (1 + k * G4);
    float u = sat(x - k * y);
    int j;
    for (j = 0; j < 4; j++) {
        const float w = (u - f->s[j]) * G;
        u = w + f->s[j];
        f->s[j] = u + w;
    }
    return u;
}
/* an envelope from the keys' GATE: up while a key is held. From a cable in TRIG it is struck instead: a rise starts
 * it, the attack always runs to its top, it holds while TRIG stays high and falls when it is low. So END, high once
 * the envelope has run out, loops it when it is patched back into its own TRIG */
static float env_run(qenv *e, int gate, int struck, float ca, float cd, float s, float cr)
{
    if (struck) {
        if (gate && !e->was)
            e->stage = 0;
        e->was = gate;
        if (!gate && e->stage == 1)
            e->stage = 2;
    } else {
        e->was = gate;
        if (gate && (e->stage == 2 || e->stage == 3))
            e->stage = 0;
        if (!gate && e->stage < 2)
            e->stage = 2;
    }
    if (e->stage == 0) {
        e->v += (1.3f - e->v) * ca;
        if (e->v >= 1)
            e->v = 1, e->stage = struck && !gate ? 2 : 1;
    } else if (e->stage == 1)
        e->v += (s - e->v) * cd;
    else if (e->stage == 2) {
        e->v -= e->v * cr;
        if (e->v < 1e-4f)
            e->v = 0, e->stage = 3;
    }
    return e->v;
}

void qt_bind(void *state, int t) { ((quartet_t *)state)->track = t + 1; }

#define V(i) ((z->lockw[(i) >> 5] >> ((i) & 31)) & 1u ? z->lv[i] : b[i])

/* is a cable plugged into input d? */
static int cabled(const quartet_t *z, const float *b, int d)
{
    int k;
    for (k = 0; k < QT_NCABLE; k++) {
        const int s = (int)V(QT_C0 + 3 * k);
        if (s > QO_NONE && s < QO_N && (int)V(QT_C0 + 3 * k + 1) == d)
            return 1;
    }
    return 0;
}
/* which key each oscillator plays, by MODE */
static void assign(quartet_t *z, const float *b, int fresh)
{
    const int mode = (int)V(QT_MODE);
    int k;
    if (!z->nkey)
        return;
    if (mode == QT_PARA) {
        if (fresh) {                                    /* a new key takes the next oscillator whose key is let go, else the next */
            int j, c = z->rr;
            for (j = 0; j < 4; j++) {
                const int o = (z->rr + j) & 3;
                int held = 0, h;
                for (h = 0; h < z->nkey - 1; h++)
                    held |= (float)z->keys[h] == z->target[o];
                if (!held) {
                    c = o;
                    break;
                }
            }
            z->target[c] = (float)z->keys[z->nkey - 1], z->rr = (c + 1) & 3, z->pnew = c;
        }
        return;
    }
    for (k = 0; k < 4; k++)
        z->target[k] = (float)z->keys[mode == QT_DUO && k >= 2 && z->nkey >= 2 ? z->nkey - 2 : z->nkey - 1];
}
static void qt_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    quartet_t *z = state;
    const float *b = x->v;
    int k, i;
    for (k = 0; k < z->nkey; k++)
        if (z->keys[k] == q->pitch)
            memmove(&z->keys[k], &z->keys[k + 1], sizeof(int) * (size_t)(--z->nkey - k)), k--;
    if (z->nkey == NKEY)
        memmove(&z->keys[0], &z->keys[1], sizeof(int) * (NKEY - 1)), z->nkey--;
    z->keys[z->nkey++] = q->pitch;
    memset(z->lockw, 0, sizeof z->lockw);              /* a step's locks are this note's, until the next */
    if (q->lockw) {
        memcpy(z->lockw, q->lockw, sizeof z->lockw);
        for (i = 0; i < QT_NP; i++)
            if ((q->lockw[i >> 5] >> (i & 31)) & 1u)
                z->lv[i] = q->lockv[i];
    } else if (q->lockmask) {
        z->lockw[0] = q->lockmask;
        for (i = 0; i < 32; i++)
            if ((q->lockmask >> i) & 1u)
                z->lv[i] = q->lockv[i];
    }
    z->lastkey = (float)q->pitch;
    if (q->slide && z->gate) {                          /* a slide: the sounding oscillators bend to the key (in 60 ms, if GLIDE is shorter), no new attack */
        if ((int)V(QT_MODE) == QT_PARA)
            z->target[z->pnew & 3] = (float)q->pitch;
        else
            assign(z, b, 0);
        z->slid = 1;
        z->vel = (float)q->vel / 127.0f;
        return;
    }
#define QUIET(e) ((e).stage == 3 || ((e).stage == 0 && (e).v == 0))       /* run out, or never begun: a QUARTET never run is all zeros (review D3) */
    if (!z->gate && QUIET(z->fe) && QUIET(z->ae)) {     /* from silence, all four start on the key (PARA too): GLIDE is from a key sounding */
        for (k = 0; k < 4; k++)
            z->semi[k] = z->target[k] = (float)q->pitch;
        z->ksemi = (float)q->pitch, z->rr = 0;
    } else if (!z->gate && (int)V(QT_MODE) == QT_PARA) {       /* PARA with no key held, a tail still sounding: all four go to the key, */
        for (k = 0; k < 4; k++)                                 /* gliding from where they were, not the chord before back with it (review D1) */
            z->target[k] = (float)q->pitch;
        z->rr = 0;
    }
    assign(z, b, 1);
    z->vel = (float)q->vel / 127.0f;
    if (!cabled(z, b, QI_FTRIG))                        /* each key starts the envelopes again, but one a cable triggers */
        z->fe.stage = 0;
    if (!cabled(z, b, QI_ATRIG))
        z->ae.stage = 0;
    z->slid = 0;
    z->gate = 1;
    z->idle = 0;
}
static void qt_off(void *state, const fd_inctx *x, int pitch)
{
    quartet_t *z = state;
    const float *b = x->v;
    int k;
    for (k = 0; k < z->nkey; k++)
        if (z->keys[k] == pitch)
            memmove(&z->keys[k], &z->keys[k + 1], sizeof(int) * (size_t)(--z->nkey - k)), k--;
    if (z->nkey && (int)V(QT_MODE) == QT_PARA) {      /* PARA: the key's oscillators go to the newest key still held, so a key let go */
        for (k = 0; k < 4; k++)                         /* is not heard on under the others (review D1) */
            if (z->target[k] == (float)pitch)
                z->target[k] = (float)z->keys[z->nkey - 1];
    } else if (z->nkey)
        assign(z, x->v, 0);                             /* back to a key still held */
    else
        z->gate = 0;
}
static void qt_all_off(void *state)
{
    quartet_t *z = state;
    z->nkey = 0, z->gate = 0;
}
static void qt_lockw(void *state, const uint32_t *bits, const float *lv)
{
    quartet_t *z = state;
    int i;
    for (i = 0; i < QT_NP; i++)
        if ((bits[i >> 5] >> (i & 31)) & 1u)
            z->lockw[i >> 5] |= 1u << (i & 31), z->lv[i] = lv[i];
}

static int qt_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    quartet_t *z = state;
    const float *b = x->v;
    const float sr = x->rate > 0 ? x->rate : (float)FD_SR;
    const int t = z->track - 1;
    float in[QI_N];
    int src[QT_NCABLE], dst[QT_NCABLE], nc = 0, has[QI_N], used[QO_N];
    float dep[QT_NCABLE];
    int i0, k, i;
    if (!z->rng)
        z->rng = 0x51ED270Bu;
    memset(has, 0, sizeof has), memset(used, 0, sizeof used);
    for (k = 0; k < QT_NCABLE; k++) {                   /* the cables in use */
        const int s = (int)V(QT_C0 + 3 * k), d = (int)V(QT_C0 + 3 * k + 1);
        if (s > QO_NONE && s < QO_N && d > QI_NONE && d < QI_N)
            src[nc] = s, dst[nc] = d, dep[nc] = V(QT_C0 + 3 * k + 2) * 2 - 1, has[d] = 1, used[s] = 1, nc++;
    }
    if (!z->gate && z->ae.stage == 3 && z->fe.stage == 3 && z->idle > (uint32_t)(sr * 0.5f)    /* silent for half a second, the delay's tail gone too: no work .. */
        && !has[QI_FTRIG] && !has[QI_ATRIG] && !has[QI_CV1] && !has[QI_CV2] && !has[QI_DIN1] && !has[QI_DIN2] && !has[QI_OIN1] && !has[QI_OIN2]) {   /* .. unless a cable may make it sound with no key */
        z->idle += (uint32_t)n;
        return 0;
    }
    if (!z->begun) {                                    /* (a fresh one: the delay starts at its time, PITCH at middle C if no key yet) */
        z->begun = 1, z->dtime[0] = z->dtime[1] = -1;
        if (!z->lastkey)
            z->ksemi = z->lastkey = 60;
    }
    for (i0 = 0; i0 < n; i0 += SUBN) {
        const int m = n - i0 < SUBN ? n - i0 : SUBN;
        const int fmode = (int)V(QT_FMODE), split = V(QT_SPLIT) >= 0.5f, l1w = (int)V(QT_L1WAVE);
        const float bend = t >= 0 ? (md_expr(t, XS_BEND) * 2 - 1) * 2 : 0, press = t >= 0 ? md_expr(t, XS_PRESS) : 0;
        const float gms = V(QT_GLIDE) * QT_GLIDE_HI, glide = gms > 1 || z->slid ? coef(z->slid && gms < 60 ? 60 : gms, sr / (float)m, 3) : 1;
        const float cut = expmap(QT_CUT_LO, QT_CUT_HI, V(QT_CUT)), kres = 4.2f * V(QT_RES), space = (V(QT_SPACE) * 2 - 1) * 3;
        const float famt0 = V(QT_FENV) * 2 - 1, key = V(QT_KEY);
        const float fa = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FA)), sr, 1.466f), fd = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FD)), sr, 4.6f), fs = V(QT_FS), fr = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FR)), sr, 4.6f);
        const float aa = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AA)), sr, 1.466f), ad = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AD)), sr, 4.6f), as = V(QT_AS), ar = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AR)), sr, 4.6f);
        const float l1rate = expmap(QT_L1_LO, QT_L1_HI, V(QT_L1RATE)), l2rate = expmap(QT_L2_LO, QT_L2_HI, V(QT_L2RATE));
        const float l1p = V(QT_L1PITCH) * V(QT_L1PITCH), l1c = V(QT_L1CUT) * 4;
        const float att[3] = { V(QT_AT1) * 2 - 1, V(QT_AT2) * 2 - 1, V(QT_AT3) * 2 - 1 };
        const float lvl = powf(10.0f, ((V(QT_LEVEL) * 2 - 1) * 12) / 20.0f);
        const float dspace = V(QT_DSPACE) * 2 - 1, dfb = V(QT_DFB), dmix = V(QT_DMIX);
        const int dlon = dmix > 0 || has[QI_DMIX] || has[QI_DIN1] || has[QI_DIN2];
        float dtime = expmap(QT_DT_LO, QT_DT_HI, V(QT_DTIME)), fine[4], mixl[5], pw0[4];
        int wave[4], sync[4];
        if (V(QT_DSYNC) >= 0.5f && x->bpm > 0) {        /* SYNC: the nearest of a 32nd to a bar */
            static const float DIV[8] = { 0.125f, 0.25f, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2, 4 };
            dtime = 60000.0f / x->bpm * DIV[qt_div(V(QT_DTIME))];       /* (held to the table, whatever reaches it: review A3) */
            dtime = dtime > 1450 ? 1450 : dtime;
        }
        for (k = 0; k < 4; k++) {
            wave[k] = (int)V(QT_W1 + k) & 3;
            fine[k] = (k ? (V(QT_F2 + k - 1) * 2 - 1) * 7 : 0) + 12 * ((int)V(QT_O1 + k) - 2);
            sync[k] = k && V(QT_S2 + k - 1) >= 0.5f;
            pw0[k] = wave[k] == QW_NARROW ? 0.1f : 0.5f;
            mixl[k] = V(QT_M1 + k);
            z->semi[k] += (z->target[k] - z->semi[k]) * glide;
        }
        z->ksemi += (z->lastkey - z->ksemi) * glide;
        if (z->slid && fabsf(z->target[0] - z->semi[0]) < 0.01f && fabsf(z->target[1] - z->semi[1]) < 0.01f
            && fabsf(z->target[2] - z->semi[2]) < 0.01f && fabsf(z->target[3] - z->semi[3]) < 0.01f)
            z->slid = 0;
        mixl[4] = V(QT_MN);
        for (i = 0; i < m; i++) {
            float o1, o2, mix, fin[2], famt, c1, c2, fenv, aenv, amp[2], cv[2], dout[2], wl, wr;
            int s;
            memset(in, 0, sizeof in);
            for (k = 0; k < nc; k++)                    /* each input: what its cables bring, as their sources were a frame ago .. */
                in[dst[k]] += z->out[src[k]] * dep[k];
            for (k = 0; k < nc; k++)                    /* .. never more than eight: a loop that feeds itself stays a sound */
                in[dst[k]] = in[dst[k]] > 8 ? 8 : in[dst[k]] < -8 ? -8 : in[dst[k]];
            /* KEYS: PITCH is the newest key as it glides and bends, kept when it is let go */
            z->out[QO_PITCH] = (z->ksemi + bend - 60) / 12.0f;
            z->out[QO_GATE] = (float)z->gate, z->out[QO_VEL] = z->vel, z->out[QO_PRESS] = press;
            /* LFO 1 and 2 */
            if (has[QI_L1SYNC] && in[QI_L1SYNC] >= 0.5f && z->l1sync < 0.5f)
                z->l1ph = 0;
            z->l1sync = in[QI_L1SYNC];
            z->l1ph += l1rate * (has[QI_L1RATE] ? exp2f(in[QI_L1RATE] * 4) : 1) / sr;
            if (z->l1ph >= 1)
                z->l1ph -= (float)(int)z->l1ph, z->l1sh = noise(&z->rng);
            {
                const float p = z->l1ph;
                z->out[QO_L1WAVE] = l1w == QL_TRI ? 4 * fabsf(p - 0.5f) - 1 : l1w == QL_SQR ? (p < 0.5f ? 1.0f : -1.0f) : l1w == QL_SAW ? 1 - 2 * p : 2 * p - 1;
            }
            z->out[QO_L1SH] = z->l1sh, z->out[QO_L1NOISE] = noise(&z->rng);
            z->l2ph += l2rate * (has[QI_L2RATE] ? exp2f(in[QI_L2RATE] * 4) : 1) / sr;
            z->l2ph -= (float)(int)z->l2ph;
            z->out[QO_L2TRI] = 4 * fabsf(z->l2ph - 0.5f) - 1, z->out[QO_L2SQR] = z->l2ph < 0.5f ? 1.0f : -1.0f;
            /* the attenuators: IN (a steady level with none), the knob, CV (with a cable, a ring modulator) */
            for (k = 0; k < 3; k++)
                z->out[QO_ATT1 + k] = (has[QI_A1IN + 2 * k] ? in[QI_A1IN + 2 * k] : 1) * att[k] * (has[QI_A1CV + 2 * k] ? in[QI_A1CV + 2 * k] : 1);
            if (!used[QO_ATT1])
                z->out[QO_ATT2] += z->out[QO_ATT1];
            for (k = 0; k < 3; k++)
                z->out[QO_ATT1 + k] = z->out[QO_ATT1 + k] > 8 ? 8 : z->out[QO_ATT1 + k] < -8 ? -8 : z->out[QO_ATT1 + k];
            /* the oscillators: the key's pitch passed down from 1, unless a cable into PITCH n takes n and those after it */
            {
                float carry = 0;
                int cab = 0, wrapped = 0;
                float wf = 0;                           /* when the one before wrapped: how many samples ago, 0 to 1 */
                for (k = 0; k < 4; k++) {
                    float semis, dt, ph, o, pw;
                    if (has[QI_P1 + 3 * k])
                        carry = in[QI_P1 + 3 * k] * 12, cab = 1;
                    semis = (cab ? 60 + carry : z->semi[k] + bend) + fine[k] + l1p * 12 * z->out[QO_L1WAVE];
                    dt = 440.0f * exp2f((semis - 69) / 12.0f) / sr;
                    if (has[QI_FM1 + 3 * k])
                        dt *= 1 + in[QI_FM1 + 3 * k];   /* (doubled at the top, as the plan says: review D2, it tripled) */
                    dt = dt > 0.45f ? 0.45f : dt < -0.45f ? -0.45f : dt;
                    pw = pw0[k] + (has[QI_PWM1 + 3 * k] ? in[QI_PWM1 + 3 * k] * 0.45f : 0);
                    pw = pw < 0.03f ? 0.03f : pw > 0.97f ? 0.97f : pw;
                    if (sync[k]) {                      /* SYNC: it starts again where the one before wrapped, between samples, and each */
                        const float ph0 = z->ph[k], adt = fabsf(dt) < 1e-6f ? 1e-6f : fabsf(dt);   /* jump is smoothed over the sample */
                        float cur = 0, pre = 0, h, f;   /* before and the one after (polyBLEP), so a synced sound does not alias */
                        ph = ph0 + dt;
                        if (wrapped) {
                            float pe = ph0 + dt * (1 - wf);
                            pe -= floorf(pe);
                            h = naive(wave[k], 0, pw) - naive(wave[k], pe, pw), f = wf;
                            pre += h * f * f * 0.5f, cur -= h * (1 - f) * (1 - f) * 0.5f;
                            ph = dt * wf;
                        } else {
                            if (wave[k] != QW_TRI && ph >= 1)       /* its own wrap */
                                h = wave[k] == QW_SAW ? -2.0f : 2.0f, f = (ph - 1) / adt, f = f > 1 ? 1 : f, pre += h * f * f * 0.5f, cur -= h * (1 - f) * (1 - f) * 0.5f;
                            if (wave[k] >= QW_SQR && ph0 < pw && ph - floorf(ph) >= pw && ph < 1 + pw)      /* a pulse's fall */
                                f = (ph - pw) / adt, f = f > 1 ? 1 : f, pre -= f * f, cur += (1 - f) * (1 - f);
                        }
                        wrapped = ph >= 1 || ph < 0;
                        wf = !wrapped ? 0 : dt < 0 ? (1 - (ph - floorf(ph))) / adt : (ph - floorf(ph)) / adt;
                        wf = wf > 1 ? 1 : wf;
                        ph -= floorf(ph);
                        z->ph[k] = ph;
                        o = z->sd[k] + pre;
                        z->sd[k] = naive(wave[k], ph, pw) + cur;
                        z->out[QO_OSC1 + k] = o;
                        continue;
                    }
                    ph = z->ph[k] + dt;
                    wrapped = ph >= 1 || ph < 0;
                    wf = wrapped ? (ph - floorf(ph)) / (fabsf(dt) < 1e-6f ? 1e-6f : fabsf(dt)) : 0;
                    if (dt < 0 && wrapped)
                        wf = (1 - (ph - floorf(ph))) / -dt;
                    wf = wf > 1 ? 1 : wf;
                    ph -= floorf(ph);
                    z->ph[k] = ph;
                    {
                        const float adt = fabsf(dt) < 1e-6f ? 1e-6f : fabsf(dt);
                        if (wave[k] == QW_TRI)
                            o = 4 * fabsf(ph - 0.5f) - 1;
                        else if (wave[k] == QW_SAW)
                            o = 2 * ph - 1 - blep(ph, adt);
                        else {
                            float p2 = ph - pw;
                            p2 += p2 < 0 ? 1 : 0;
                            o = (ph < pw ? 1.0f : -1.0f) + blep(ph, adt) - blep(p2, adt);
                        }
                    }
                    z->out[QO_OSC1 + k] = o;
                }
            }
            /* the mixer: each channel its source (a cable takes the source's place), pushed levels drive the filters */
            mix = 0;
            for (k = 0; k < 5; k++) {
                const float sv = has[QI_MX1 + k] ? in[QI_MX1 + k] : k < 4 ? z->out[QO_OSC1 + k] : z->out[QO_L1NOISE];
                mix += sv * mixl[k] * mixl[k] * 0.6f;
            }
            mix = sat(mix);
            z->out[QO_MIX] = mix;
            /* the filters: one cutoff, the second SPACING from it; SERIES, PARALLEL or STEREO */
            fenv = z->fe.v;
            famt = famt0 + (has[QI_AMT] ? in[QI_AMT] : 0);
            c1 = cut * exp2f(famt * 8 * fenv + key * z->out[QO_PITCH] + l1c * z->out[QO_L1WAVE] + (has[QI_CUT1] ? in[QI_CUT1] * 5 : 0));
            c2 = c1 * exp2f(space + (has[QI_CUT2] ? in[QI_CUT2] * 5 : 0));
            c1 = c1 < 10 ? 10 : c1 > 0.42f * sr ? 0.42f * sr : c1;
            c2 = c2 < 10 ? 10 : c2 > 0.42f * sr ? 0.42f * sr : c2;
            fin[0] = has[QI_FIN1] ? in[QI_FIN1] : mix;
            {
                float g1 = tanw(PI * c1 / sr), g2 = tanw(PI * c2 / sr);
                o1 = ladder_run(&z->f[0], fin[0], g1 / (1 + g1), kres);
                fin[1] = has[QI_FIN2] ? in[QI_FIN2] : fmode == QT_SERIES ? o1 : mix;
                o2 = ladder_run(&z->f[1], fin[1], g2 / (1 + g2), kres);
            }
            z->out[QO_FOUT1] = o1, z->out[QO_FOUT2] = o2;
            /* the envelopes: GATE, or a cable into TRIG (high is a key held) */
            fenv = env_run(&z->fe, has[QI_FTRIG] ? in[QI_FTRIG] >= 0.5f : z->gate, has[QI_FTRIG], fa, fd, fs, fr);
            aenv = env_run(&z->ae, has[QI_ATRIG] ? in[QI_ATRIG] >= 0.5f : z->gate, has[QI_ATRIG], aa, ad, as, ar);
            z->out[QO_FENV] = fenv, z->out[QO_AENV] = aenv;
            z->out[QO_FEND] = z->fe.stage == 3 ? 1.0f : 0, z->out[QO_AEND] = z->ae.stage == 3 ? 1.0f : 0;
            /* the amplifiers: the filters as the mode says; the amp envelope on both CVs (SPLIT: the filter's on 1) */
            amp[0] = has[QI_OIN1] ? in[QI_OIN1] : fmode == QT_SERIES ? o2 : fmode == QT_PARALLEL ? (o1 + o2) * 0.5f : o1;
            amp[1] = has[QI_OIN2] ? in[QI_OIN2] : fmode == QT_SERIES ? o2 : fmode == QT_PARALLEL ? (o1 + o2) * 0.5f : o2;
            cv[0] = (split ? fenv : aenv) + in[QI_CV1], cv[1] = aenv + in[QI_CV2];
            for (s = 0; s < 2; s++)
                amp[s] *= cv[s] < 0 ? 0 : cv[s] > 1.5f ? 1.5f : cv[s];
            /* the delay: two sides, SPACING between their times, the feedback through a gentle filter. At MIX nothing,
             * with nothing patched into it, it is skipped (its line emptied once) */
            if (!dlon) {
                if (!z->dquiet)
                    memset(z->dl, 0, sizeof z->dl), memset(z->dlp, 0, sizeof z->dlp), memset(z->dcx, 0, sizeof z->dcx), memset(z->dcy, 0, sizeof z->dcy), z->dquiet = 1;
                dout[0] = dout[1] = 0;
            } else
            for (z->dquiet = 0, s = 0; s < 2; s++) {
                const float tm = dtime * exp2f((s ? dspace : 0) + (has[QI_DT1 + s] ? in[QI_DT1 + s] * 2 : 0) + (s && !has[QI_DT2] && has[QI_DT1] ? in[QI_DT1] * 2 : 0));
                float rd, fb, fr0;
                int ri;
                z->dtime[s] += z->dtime[s] < 0 ? tm * 0.001f * sr - z->dtime[s] : (tm * 0.001f * sr - z->dtime[s]) * 0.0005f;      /* a time that moves glides there, as tape does */
                z->dtime[s] = z->dtime[s] < 2 ? 2 : z->dtime[s] > DLN - 4 ? DLN - 4 : z->dtime[s];
                ri = (int)z->dtime[s], fr0 = z->dtime[s] - (float)ri;
                rd = z->dl[s][(z->dw - ri) & (DLN - 1)] * (1 - fr0) + z->dl[s][(z->dw - ri - 1) & (DLN - 1)] * fr0;
                z->dlp[s] += (rd - z->dlp[s]) * 0.35f;
                fb = dfb + (s ? (has[QI_DFB2] ? in[QI_DFB2] : has[QI_DFB1] ? in[QI_DFB1] : 0) : has[QI_DFB1] ? in[QI_DFB1] : 0);       /* FB 1 passed on to 2, as TIME is */
                fb = fb < 0 ? 0 : fb > 1.1f ? 1.1f : fb;         /* (FEEDBACK's top holds the repeats, as Live's 100 % does; a cable may push past it) */
                z->dcy[s] = z->dlp[s] - z->dcx[s] + 0.9995f * z->dcy[s], z->dcx[s] = z->dlp[s];
                if (fabsf(z->dcy[s]) < 1e-20f) z->dcy[s] = 0;
                z->dl[s][z->dw] = sat((has[QI_DIN1 + s] ? in[QI_DIN1 + s] : amp[s]) + z->dcy[s] * fb);
                dout[s] = z->dlp[s];
            }
            z->dw = (z->dw + 1) & (DLN - 1);
            {
                float dm = dmix + (has[QI_DMIX] ? in[QI_DMIX] : 0);
                dm = clamp01(dm);
                wl = (amp[0] * (1 - dm) + dout[0] * dm) * lvl, wr = (amp[1] * (1 - dm) + dout[1] * dm) * lvl;
            }
            if (!isfinite(wl) || !isfinite(wr)) {       /* (never: but a patch that has gone wrong is put right, not kept or heard) */
                memset(z->f, 0, sizeof z->f), memset(z->dl, 0, sizeof z->dl), memset(z->dlp, 0, sizeof z->dlp), memset(z->dcx, 0, sizeof z->dcx), memset(z->dcy, 0, sizeof z->dcy);
                memset(z->out, 0, sizeof z->out), memset(z->ph, 0, sizeof z->ph), memset(z->sd, 0, sizeof z->sd), memset(z->last, 0, sizeof z->last);
                z->l1ph = z->l2ph = z->l1sh = z->l1sync = 0, z->fe.v = z->ae.v = 0, z->dtime[0] = z->dtime[1] = -1;
                wl = wr = 0;
            }
            wl = 4 * sat(wl * 0.25f), wr = 4 * sat(wr * 0.25f);     /* never louder than about four, however it is patched */
            l[i0 + i] += wl * 0.5f, r[i0 + i] += wr * 0.5f;
            {
                const float a = fabsf(wl) > fabsf(wr) ? fabsf(wl) : fabsf(wr);
                z->opk = a > z->opk ? a : z->opk * 0.9999f;
            }
        }
    }
    z->idle = z->gate || z->ae.stage != 3 || z->opk > 1e-5f ? 0 : z->idle + (uint32_t)n;      /* it rests once its sound, the delay's tail too, has fallen away */
    return z->gate || z->ae.stage != 3 ? 1 : 0;
}
static int qt_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const quartet_t *z = state;
    const float *b = x->v;
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= QT_NP)
            return 0;
        *out = V(id);
        return 1;
    }
    {
        const qenv *e = what == 2 ? &z->ae : &z->fe;
        if (e->stage == 3)
            return -1;
        *out = e->v;
        return e->stage;
    }
}
const fd_inclass E_QUARTET = { DT_QUARTET, sizeof(quartet_t), qt_on, qt_off, qt_all_off, qt_run, 0, qt_peek, qt_lockw };

/* ------------------------------------------------------------------ its presets, made by ear
 * Each sets what differs from QUARTET as it starts (its description's defaults), in what the values mean, and its
 * cables: from, to, depth -1..1 */
typedef struct { int id; float v; } qset;
typedef struct { int src, dst; float depth; } qcab;
typedef struct { const char *name; qset s[24]; qcab c[6]; } qt_pre;
#define END { -1, 0 }
static const qt_pre PRE[] = {
    { "INIT", { END }, { { 0, 0, 0 } } },
    { "BIG UNISON", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_SAW }, { QT_W4, QW_SAW }, { QT_O1, 1 }, { QT_F2, 0.07f }, { QT_F3, -0.06f }, { QT_O4, 3 },
        { QT_M1, 0.75f }, { QT_M2, 0.7f }, { QT_M3, 0.7f }, { QT_M4, 0.55f }, { QT_CUT, 900 }, { QT_RES, 0.2f }, { QT_FENV, 0.45f }, END }, { { 0, 0, 0 } } },
    { "PARA STRINGS", { { QT_MODE, QT_PARA }, { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_SAW }, { QT_W4, QW_SAW }, { QT_M1, 0.6f }, { QT_M2, 0.6f }, { QT_M3, 0.6f }, { QT_M4, 0.6f },
        { QT_CUT, 2600 }, { QT_FENV, 0.2f }, { QT_AA, 400 }, { QT_AR, 1500 }, { QT_AS, 0.9f }, { QT_DMIX, 0.25f }, { QT_DTIME, 380 }, { QT_FMODE, QT_STEREO }, { QT_SPACE, 0.6f }, END }, { { 0, 0, 0 } } },
    { "DUO LEAD", { { QT_MODE, QT_DUO }, { QT_W1, QW_SAW }, { QT_W2, QW_SQR }, { QT_W3, QW_SAW }, { QT_W4, QW_SQR }, { QT_M1, 0.7f }, { QT_M2, 0.5f }, { QT_M3, 0.7f }, { QT_M4, 0.5f },
        { QT_CUT, 1800 }, { QT_RES, 0.3f }, { QT_GLIDE, 60 }, { QT_DMIX, 0.2f }, END }, { { 0, 0, 0 } } },
    { "SYNC SWEEP", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_S2, 1 }, { QT_M1, 0 }, { QT_M2, 0.8f }, { QT_CUT, 4000 }, { QT_FENV, 0.2f }, END },
        { { QO_PITCH, QI_P2, 1 }, { QO_FENV, QI_P2, 0.5f }, { 0, 0, 0 } } },     /* (a cable into PITCH 2 takes it off the key: the key is patched back in) */
    { "SERIES BASS", { { QT_O1, 1 }, { QT_O2, 1 }, { QT_O3, 0 }, { QT_W3, QW_SQR }, { QT_M1, 0.8f }, { QT_M2, 0.6f }, { QT_M3, 0.5f }, { QT_CUT, 300 }, { QT_RES, 0.35f },
        { QT_FENV, 0.55f }, { QT_FD, 250 }, { QT_FS, 0.1f }, { QT_AD, 600 }, { QT_AS, 0.6f }, { QT_AR, 120 }, END }, { { 0, 0, 0 } } },
    { "STEREO SPACE", { { QT_FMODE, QT_STEREO }, { QT_SPACE, 1.5f }, { QT_RES, 0.55f }, { QT_CUT, 600 }, { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_F2, 0.1f }, { QT_L1RATE, 0.3f }, { QT_L1CUT, 0.3f },
        { QT_AA, 200 }, { QT_AR, 1200 }, { QT_DMIX, 0.3f }, END }, { { 0, 0, 0 } } },
    { "RING BELL", { { QT_W1, QW_TRI }, { QT_W2, QW_TRI }, { QT_O2, 3 }, { QT_F2, 0.7f }, { QT_M1, 1 }, { QT_M2, 0 }, { QT_MN, 0 }, { QT_AT1, 1 }, { QT_LEVEL, 9 }, { QT_CUT, 9000 }, { QT_FENV, 0 },
        { QT_AD, 1400 }, { QT_AS, 0 }, { QT_AR, 1400 }, { QT_DMIX, 0.3f }, END },
        { { QO_OSC1, QI_A1IN, 1 }, { QO_OSC2, QI_A1CV, 1 }, { QO_ATT1, QI_MX1, 1 }, { 0, 0, 0 } } },
    { "LOOPING PULSE", { { QT_W1, QW_NARROW }, { QT_M1, 1 }, { QT_LEVEL, 6 }, { QT_FA, 5 }, { QT_FD, 180 }, { QT_FS, 0 }, { QT_FR, 180 }, { QT_FENV, 0.6f }, { QT_CUT, 400 }, { QT_RES, 0.4f },
        { QT_DMIX, 0.35f }, { QT_DSYNC, 1 }, { QT_DTIME, 250 }, END },
        { { QO_FEND, QI_FTRIG, 1 }, { 0, 0, 0 } } },
    { "PWM PAD", { { QT_MODE, QT_PARA }, { QT_W1, QW_SQR }, { QT_W2, QW_SQR }, { QT_W3, QW_SQR }, { QT_W4, QW_SQR }, { QT_M1, 0.6f }, { QT_M2, 0.6f }, { QT_M3, 0.6f }, { QT_M4, 0.6f },
        { QT_L2RATE, 0.7f }, { QT_CUT, 3000 }, { QT_AA, 600 }, { QT_AR, 2000 }, { QT_DMIX, 0.25f }, END },
        { { QO_L2TRI, QI_PWM1, 0.6f }, { QO_L2TRI, QI_PWM2, -0.6f }, { QO_L2TRI, QI_PWM3, 0.5f }, { QO_L2TRI, QI_PWM4, -0.5f }, { 0, 0, 0 } } },
    { "FM GROWL", { { QT_W1, QW_SAW }, { QT_W2, QW_TRI }, { QT_O2, 3 }, { QT_M1, 0.8f }, { QT_M2, 0 }, { QT_O1, 1 }, { QT_AT2, 1 }, { QT_CUT, 700 }, { QT_RES, 0.3f }, { QT_FENV, 0.5f }, END },
        { { QO_OSC2, QI_A2IN, 1 }, { QO_FENV, QI_A2CV, 1 }, { QO_ATT2, QI_FM1, 0.4f }, { 0, 0, 0 } } },
    { "S&H BURBLE", { { QT_W1, QW_SQR }, { QT_M1, 0.8f }, { QT_CUT, 500 }, { QT_RES, 0.6f }, { QT_L1RATE, 7 }, { QT_DMIX, 0.3f }, END },
        { { QO_L1SH, QI_CUT1, 0.35f }, { 0, 0, 0 } } },
    { "DRONE", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_TRI }, { QT_O1, 0 }, { QT_O2, 1 }, { QT_F2, 0.05f }, { QT_M3, 0.4f }, { QT_AT3, 0.3f }, { QT_CUT, 500 }, { QT_L1RATE, 0.1f }, { QT_L1CUT, 0.4f },
        { QT_DMIX, 0.4f }, { QT_DFB, 0.6f }, END },
        { { QO_ATT3, QI_CV1, 0.5f }, { QO_ATT3, QI_CV2, 0.5f }, { 0, 0, 0 } } },
};
#undef END
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))
int qt_preset_n(void) { return NPRE; }
/* TIME with SYNC: which of the eight, a 32nd to a bar, and its name shown and said (review D5) */
int qt_div(float v) { return v > 0 ? (v < 1 ? (int)(v * 7.99f) : 7) : 0; }
const char *qt_div_name(float v, int spoken)
{
    static const char *const SHOW[8] = { "1/32", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 BAR" };
    static const char *const SAY[8] = { "a 32nd", "a 16th", "an 8th triplet", "an 8th", "a quarter triplet", "a quarter", "a half", "a bar" };
    return (spoken ? SAY : SHOW)[qt_div(v)];
}
const char *qt_preset_name(int i) { return PRE[(i % NPRE + NPRE) % NPRE].name; }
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
void qt_preset(int i, float *v)
{
    const qt_pre *q = &PRE[(i % NPRE + NPRE) % NPRE];
    const fd_dev *d = dev_engine(EN_QUARTET);
    int k;
    dev_defaults(d, v, QT_NP);
    for (k = 0; k < 24 && q->s[k].id >= 0; k++)
        v[q->s[k].id] = keep(&d->par[q->s[k].id], q->s[k].v);
    for (k = 0; k < 6 && q->c[k].src; k++) {
        v[QT_C0 + 3 * k] = (float)q->c[k].src, v[QT_C0 + 3 * k + 1] = (float)q->c[k].dst;
        v[QT_C0 + 3 * k + 2] = (q->c[k].depth + 1) * 0.5f;
    }
}
