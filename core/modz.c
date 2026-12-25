/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The modulators (docs/DEVICES-PLAN.md 1.2, 3): each track's eight slots of devices that make a number, moved on
 * each stretch of the clock in slot order, so a later one may follow an earlier one. A value mapped to one
 * (ML_MOD) is what its knob says plus the mapping's depth times the number now, held in 0..1 (md_mod). One number
 * for the track, not one a voice: an instrument's own envelopes and LFOs stay its own.
 *
 *   LFO       a wave: SINE, TRIANGLE, SAW (falling), RAMP (rising), SQUARE (BEND its width), S&H (a new value
 *             each cycle), SMOOTH (sliding to a new value each cycle). FREE in Hz or on the CLOCK in note values;
 *             begun again by each note or each bar; FADE IN from each new beginning
 *   RANDOM    a line that moves by chance: STEP (a new value each period), GLIDE (sliding to it), DRIFT (a slow
 *             walk), NOTE (a new value each note). SMOOTH rounds its corners; SPREAD is how far from the middle it
 *             goes; SEED 1 to 99 makes the same run each time Play starts, 0 a new one
 *   ENVELOPE  run by the track's notes: ADSR, AHR (no sustain: it runs through whatever the key does), ADHSR
 *             (held at the sustain level for HOLD, then released; HOLD at its top waits for the key). TRIGGER
 *             NOTE each note, LEGATO only a note after silence, LOOP again each time it ends
 *
 * All of it is the audio thread's: nothing here takes memory or a lock. */
#include <math.h>
#include <string.h>

#include "core.h"

#define PI2 6.28318530718f
typedef struct {
    uint8_t kind;               /* the kind its state is of: another kind begins again */
    double ph;                  /* LFO, RANDOM: where in its cycle, 0..1 */
    float a, b, s;              /* S&H and SMOOTH's value and the next; RANDOM's from, to and smoothed */
    float fade;                 /* LFO: how far faded in, 0..1 */
    float lvl, from, amp;       /* ENVELOPE: its level, where its stage began, how loud the note made it */
    float t;                    /* ENVELOPE: seconds into its stage */
    uint8_t stage, trig, rel;   /* ENVELOPE: stage (EN_*); a note began; the keys were let go */
    float out;                  /* what it gives now, -1..1, after DEPTH and POLARITY */
    uint32_t rng;
    uint32_t fr;                /* RANDOM's DRIFT: frames toward its next step, which come on a grid of their own */
} mstate;
enum { EN_IDLE, EN_A, EN_D, EN_H, EN_S, EN_R };
/* 0..7 the tracks, 8..10 the strips (return A, B, the master: part 37, docs/M0-AUDIT.md 248), each its own piece (fd_mm) */
#define NX (FD_NT + 3)
static mstate M[NX][FD_NMOD];
static uint8_t g_any[NX], g_held[NX], g_vel[NX];
static uint8_t g_far[NX];                               /* the hand or a random source reaches a device of the track no note carries (a strip: none) */
static int64_t g_bar[NX];
static const fd_mm *MM(int t) { return t < FD_NT ? &P.t[t].mm : &P.sxm[(t - FD_NT) % 3]; }
static int g_was_playing;

/* the slots of a track moved (model.c): each one's state goes with it; a slot that receives none starts afresh */
void mods_slots(const fd_mm *k, const int *where)
{
    mstate o[FD_NMOD];
    int t, s;
    for (t = 0; t < NX && MM(t) != k; t++)
        ;
    if (t == NX)
        return;
    memcpy(o, M[t], sizeof o);
    for (s = 0; s < FD_NMOD; s++) {
        memset(&M[t][s], 0, sizeof M[t][s]);
        M[t][s].rng = 0x9E3779B9u ^ (uint32_t)(t * 131 + s * 7919);
    }
    for (s = 0; s < FD_NMOD; s++)
        if (where[s] >= 0 && where[s] < FD_NMOD)
            M[t][where[s]] = o[s];
}
void mods_reset(void)
{
    int t, s;
    memset(M, 0, sizeof M), memset(g_any, 0, sizeof g_any), memset(g_held, 0, sizeof g_held), memset(g_vel, 0, sizeof g_vel);
    for (t = 0; t < NX; t++)
        for (s = 0; s < FD_NMOD; s++)
            M[t][s].rng = 0x9E3779B9u ^ (uint32_t)(t * 131 + s * 7919);
    for (t = 0; t < NX; t++)
        g_bar[t] = -1;
    g_was_playing = 0;
}
static float rnd(uint32_t *r)                           /* -1..1 */
{
    *r ^= *r << 13, *r ^= *r >> 17, *r ^= *r << 5;
    return (float)(*r >> 8) * (2.0f / 16777216.0f) - 1.0f;
}
static float real(int kind, int id, float v) { const fd_param *p = dev_param(dev_mod(kind), id); return p ? par_real(p, v) : v; }
/* a period's cycles a second: FREE its Hz, CLOCK its note value at the tempo */
static float hz_of(int kind, const float *v)
{
    static const float QPC[17] = { 32, 16, 8, 4, 2, 4.0f / 3, 1.5f, 1, 2.0f / 3, 0.75f, 0.5f, 1.0f / 3, 0.375f, 0.25f, 1.0f / 6, 0.125f, 0.0625f };
    int r;
    if ((int)lroundf(v[1]) == 0)
        return real(kind, 2, v[2]);
    r = (int)lroundf(v[3]);
    r = r < 0 ? 0 : r > 16 ? 16 : r;
    return P.bpm / 60.0f / QPC[r];
}
static float polar(float y, const float *v, int id_pol, int id_depth)
{
    if ((int)lroundf(v[id_pol]) == 1)
        y = (y + 1) * 0.5f;                             /* UP ONLY: 0..1 */
    y *= v[id_depth];
    return y < -1 ? -1 : y > 1 ? 1 : y;
}

static float lfo(mstate *m, const float *v, float dt, int newbar)
{
    const int shape = (int)lroundf(v[0]), rt = (int)lroundf(v[7]);
    const float bend = v[6] * 2 - 1, fadet = real(MO_LFO, 8, v[8]) * 0.001f;
    float p, y;
    if ((rt == 1 && m->trig) || (rt == 2 && newbar))
        m->ph = 0, m->fade = 0;
    else if (rt == 0 && m->trig == 2)                   /* FREE: a note after silence fades it in again */
        m->fade = 0;
    m->trig = 0;
    m->ph += (double)(hz_of(MO_LFO, v) * dt);
    if (m->ph >= 1) {
        m->ph -= floor(m->ph);
        m->a = m->b, m->b = rnd(&m->rng);               /* S&H and SMOOTH: the next value */
    }
    m->fade = fadet > 0.0005f ? (m->fade + dt / fadet > 1 ? 1 : m->fade + dt / fadet) : 1;
    p = (float)m->ph + v[4];                            /* PHASE: 0..1 of a turn */
    p -= floorf(p);
    if (shape != 4 && bend != 0)                        /* BEND: the wave pulled early (up) or late (down) */
        p = powf(p, powf(4.0f, -bend));
    switch (shape) {
    default: y = sinf(PI2 * p); break;
    case 1: y = p < 0.5f ? 4 * p - 1 : 3 - 4 * p; break;
    case 2: y = 1 - 2 * p; break;
    case 3: y = 2 * p - 1; break;
    case 4: y = p < 0.5f + 0.45f * bend ? 1 : -1; break;
    case 5: y = m->a; break;
    case 6: y = m->a + (m->b - m->a) * (1 - cosf(3.14159265f * p)) * 0.5f; break;
    }
    return polar(y * m->fade, v, 9, 5);
}

#define DRIFT_Q 32u
static float random_line(mstate *m, const float *v, float dt, int started)
{
    const int mode = (int)lroundf(v[0]), seed = (int)lroundf(v[7]);
    const float spread = v[6], hz = hz_of(MO_RANDOM, v), sm = v[4];
    float y;
    if (started && seed > 0)                            /* SEED: the same run from each start */
        m->rng = 0x2545F491u * (uint32_t)seed + 1, m->ph = 0, m->a = m->b = m->s = 0, m->fr = 0;
    m->ph += (double)(hz * dt);
    if (mode == 3) {                                    /* NOTE: a new value each note */
        if (m->trig)
            m->a = m->b, m->b = rnd(&m->rng) * spread;
        y = m->b;
    } else if (mode == 2) {                             /* DRIFT: a walk, about as far each period as STEP would jump */
        /* (a step every DRIFT_Q frames, however the time comes in stretches: a seeded run is the same run whatever
         * the size of the blocks, review B3) */
        m->fr += (uint32_t)lroundf(dt * (float)FD_SR);
        for (; m->fr >= DRIFT_Q; m->fr -= DRIFT_Q) {
            m->b += rnd(&m->rng) * sqrtf(hz * (float)DRIFT_Q / (float)FD_SR) * 0.7f * (spread > 0.01f ? spread : 0.01f);
            if (m->b > spread) m->b = 2 * spread - m->b;
            if (m->b < -spread) m->b = -2 * spread - m->b;
        }
        y = m->b;
    } else {
        if (m->ph >= 1) {
            m->ph -= floor(m->ph);
            m->a = m->b, m->b = rnd(&m->rng) * spread;
        }
        y = mode == 1 ? m->a + (m->b - m->a) * (float)m->ph : m->b;
    }
    if (m->ph >= 1)
        m->ph -= floor(m->ph);
    m->trig = 0;
    if (sm > 0.001f && hz > 0) {                        /* SMOOTH: a corner rounded over as much as a period */
        const float tau = sm / hz;
        m->s += (y - m->s) * (1 - expf(-dt / tau));
    } else
        m->s = y;
    return polar(m->s, v, 8, 5);
}

static float curve(float x, float c)                    /* x 0..1 along a slope; CURVE -1..1 bends it */
{
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    return c == 0 ? x : powf(x, powf(4.0f, -c));
}
static float envelope(mstate *m, const float *v, float dt, int vel, int keys)
{
    const int type = (int)lroundf(v[0]), trig = (int)lroundf(v[9]);
    const float at = real(MO_ENV, 1, v[1]) * 0.001f, de = real(MO_ENV, 2, v[2]) * 0.001f, ho = real(MO_ENV, 3, v[3]) * 0.001f;
    const float su = v[4], re = real(MO_ENV, 5, v[5]) * 0.001f, c = v[6] * 2 - 1;
    const int held = v[3] >= 0.999f && trig != 2;       /* HOLD at its top: until the key is let go */
    if (trig == 2 && m->stage == EN_IDLE)
        m->trig = 1;                                    /* LOOP: it runs by itself */
    if (m->trig && (trig != 1 || m->trig == 2 || m->stage == EN_IDLE)) {
        m->stage = EN_A, m->t = 0, m->from = m->lvl, m->rel = 0;
        m->amp = 1 - v[8] * (1 - (float)vel / 127.0f);
    }
    m->trig = 0;
    if (m->rel && trig != 2 && (m->stage == EN_A || m->stage == EN_D || m->stage == EN_S || (m->stage == EN_H && held)) && type != 1 && !(type == 2 && !held))
        m->stage = EN_R, m->t = 0, m->from = m->lvl;   /* the key let go: ADSR (and ADHSR held) release from where they are */
    m->rel = 0;
    m->t += dt;
    switch (m->stage) {
    case EN_A:
        m->lvl = m->from + (1 - m->from) * curve(m->t / (at > 0.0005f ? at : 0.0005f), -c);
        if (m->t >= at)
            m->t = 0, m->from = 1, m->stage = type == 1 ? EN_H : EN_D;
        break;
    case EN_D:
        m->lvl = 1 + (su - 1) * curve(m->t / (de > 0.0005f ? de : 0.0005f), c);
        if (m->t >= de)
            m->t = 0, m->from = m->lvl = su, m->stage = type == 0 ? (trig == 2 ? EN_R : keys ? EN_S : EN_R) : held ? EN_S : EN_H;
        break;
    case EN_H:                                          /* AHR at the top, ADHSR at the sustain level, for HOLD */
        if (m->t >= ho)
            m->t = 0, m->from = m->lvl, m->stage = EN_R;
        break;
    case EN_S:
        m->lvl = su;
        if (!keys && trig != 2)                         /* no key down (one let go in the same stretch it was struck in): away */
            m->t = 0, m->from = su, m->stage = EN_R;
        break;
    case EN_R:
        m->lvl = m->from * (1 - curve(m->t / (re > 0.0005f ? re : 0.0005f), c));
        if (m->t >= re)
            m->lvl = 0, m->stage = EN_IDLE, m->t = 0;
        break;
    default:
        m->lvl = 0;
        break;
    }
    return polar(m->lvl * m->amp * 2 - 1, v, 10, 7);       /* (UP ONLY: the level itself; BOTH WAYS: from -1 at rest to 1 at the top) */
}

static int any_map(const fd_mm *k)
{
    int i;
    for (i = 0; i < k->nmap; i++)
        if (k->map[i].layer == ML_MOD && !(k->map[i].flags & MF_OFF))
            return 1;
    return 0;
}
static int any_rnd(const fd_mm *k)                      /* a strip's random source mapped (248) */
{
    int i;
    for (i = 0; i < k->nmap; i++)
        if (k->map[i].layer == ML_RND && !(k->map[i].flags & MF_OFF))
            return 1;
    return 0;
}
static int any_far(const fd_track *k)                   /* the hand or a random source on a device no note carries (review B6) */
{
    int i;
    for (i = 0; i < k->nmap; i++)
        if ((k->map[i].layer == ML_EXP || k->map[i].layer == ML_RND) && !(k->map[i].flags & MF_OFF) && m_map_far(k, k->map[i].inst))
            return 1;
    return 0;
}
void mods_tick(int n)
{
    const float dt = (float)n / (float)FD_SR;
    const int started = Q.playing && !g_was_playing;
    int t, s;
    g_was_playing = Q.playing;
    for (t = 0; t < NX; t++) {
        const fd_mm *k = MM(t);
        int newbar = 0;
        g_far[t] = (uint8_t)(t < FD_NT ? any_far(&P.t[t]) : any_rnd(k));     /* (a strip: its random sources, rolled by its on steps; no expression: 248) */
        if (k->mod[0] == MO_NONE) {
            g_any[t] = g_far[t];
            continue;
        }
        if (Q.playing) {                                /* the song's bars, counted from where Play began (the clock runs on while it is stopped: review B1); Play itself begins one */
            const int64_t st = q_song_tick(), bar = st < 0 ? 0 : st / FD_BAR;
            newbar = bar != g_bar[t] && (g_bar[t] >= 0 || started);
            g_bar[t] = bar;
        } else
            g_bar[t] = -1;
        g_any[t] = (uint8_t)(any_map(k) | g_far[t]);
        for (s = 0; s < FD_NMOD && k->mod[s] != MO_NONE; s++) {
            mstate *m = &M[t][s];
            float v[FD_INSP];
            if (m->kind != k->mod[s]) {                 /* another kind there: it begins with nothing */
                const uint32_t r = m->rng;
                memset(m, 0, sizeof *m);
                m->kind = k->mod[s], m->rng = r ? r : 0x9E3779B9u;
            }
            if (k->modoff >> s & 1) {
                m->out = 0;
                continue;
            }
            memcpy(v, k->modp[s], sizeof v);
            if (g_any[t])
                md_mod(t, k->id_mod[s], v, FD_INSP);    /* (moved by the ones above it, done already this stretch) */
            switch (k->mod[s]) {
            case MO_LFO: m->out = lfo(m, v, dt, newbar); break;
            case MO_RANDOM: m->out = random_line(m, v, dt, started); break;
            case MO_ENV: m->out = envelope(m, v, dt, g_vel[t], g_held[t]); break;
            default: m->out = 0; break;
            }
        }
        for (; s < FD_NMOD; s++)
            M[t][s].out = 0;
    }
}

void mods_key(int t, int vel, int held)
{
    int s;
    if (t < 0 || t >= NX)
        return;
    if (vel > 0) {
        const int after_silence = g_held[t] == 0;
        g_vel[t] = (uint8_t)(vel > 127 ? 127 : vel);
        for (s = 0; s < FD_NMOD; s++)
            M[t][s].trig = (uint8_t)(after_silence ? 2 : 1);
    }
    g_held[t] = (uint8_t)(held < 0 ? 0 : held > 255 ? 255 : held);
    if (!g_held[t])
        for (s = 0; s < FD_NMOD; s++)
            M[t][s].rel = 1;
}
void mods_hush(int t) { mods_key(t, 0, 0); }

float mods_out(int t, int s) { return t >= 0 && t < NX && s >= 0 && s < FD_NMOD && MM(t)->mod[s] != MO_NONE ? M[t][s].out : 0; }

int md_mod(int t, uint32_t inst, float *v, int np)
{
    const fd_mm *k;
    float press = -1;
    int i, any = 0, base;
    if (t < 0 || t >= NX || !inst)
        return 0;
    base = t < FD_NT && d_tl_base(t, inst, v, np);      /* the arrangement's lane of a value first, as its knob turned (answer 9): what is mapped adds to that */
    if (!g_any[t])
        return base;
    k = MM(t);
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        if (m->inst != inst || (m->flags & MF_OFF) || m->param >= np)
            continue;
        if (m->layer == ML_MOD && m->src < FD_NMOD)
            v[m->param] += m->a * M[t][m->src].out, any = 1;
        else if (g_far[t] && t >= FD_NT && m->layer == ML_RND) {     /* a strip's random source on its own device (248) */
            v[m->param] += m->a * (m->flags & MF_BI ? 2 * md_far_rnd(t, m->src) - 1 : md_far_rnd(t, m->src)), any = 1;
        } else if (g_far[t] && t < FD_NT && (m->layer == ML_EXP || m->layer == ML_RND) && m_map_far(&P.t[t], inst)) {   /* the hand and the random sources on a device no note carries (review B6) */
            if (m->src == XS_PRESS && m->layer == ML_EXP && press < 0)
                press = fmaxf(md_expr(t, XS_PRESS), z_each_top(t));
            const float s = m->layer == ML_RND ? (m->flags & MF_BI ? 2 * md_far_rnd(t, m->src) - 1 : md_far_rnd(t, m->src))
                          : m->src == XS_BEND ? 2 * md_expr(t, XS_BEND) - 1 : m->src == XS_PRESS ? press : md_expr(t, m->src);
            v[m->param] += m->a * s, any = 1;
        }
    }
    if (any)                                            /* they add, then the value is held in its range */
        for (i = 0; i < k->nmap; i++) {
            const fd_map *m = &k->map[i];
            if ((m->layer == ML_MOD || m->layer == ML_EXP || m->layer == ML_RND) && m->inst == inst && m->param < np)
                v[m->param] = v[m->param] < 0 ? 0 : v[m->param] > 1 ? 1 : v[m->param];
        }
    return any | base;
}

int mods_view(int t, int s, uint8_t *o)
{
    const mstate *m;
    memset(o, 0, FD_MOVIEW);
    if (t < 0 || t >= NX || s < 0 || s >= FD_NMOD || MM(t)->mod[s] == MO_NONE)
        return 0;
    m = &M[t][s];
    o[0] = (uint8_t)lroundf((m->out + 1) * 127.5f);
    o[1] = m->stage;
    o[2] = (uint8_t)(m->ph * 255.0);
    o[3] = (uint8_t)lroundf((m->lvl < 0 ? 0 : m->lvl > 1 ? 1 : m->lvl) * 255.0f);
    return 1;
}
