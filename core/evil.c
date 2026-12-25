/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* EVIL GENIUS, a whole SID chip a voice (docs/DEVICES-PLAN.md 5.5). An instrument written to the device interface
 * (device.h): eight voices, each one chip (core/third_party/sid: FM-1 SID's model of the 6581 and the 8580, BSD-2),
 * with its three oscillators, its three envelopes and its filter, and three PAL modulators inside each voice.
 *
 * Ported from the owner's SID TONE (EvilGenius core/voice/quad/quad_voice.c): how a voice writes its chip's registers,
 * its gate edge and hard restart, its software filter envelope, its arpeggios and shapes. What is new here is that
 * every PAL modulator steps on the frame: a C64 tune's player runs once a television frame and writes the chip then
 * and at no other time, so a chord is one voice jumping through its notes a frame at a time.
 *
 * Time is counted in samples, so two runs give the same samples whatever the blocks: a frame is rate / (50 x CLOCK)
 * samples (kept in 256ths: 882 at 44.1 kHz and CLOCK 50, 220.5 at X4); the voices' other controls (the filter's
 * envelope, the glide, a hard restart) every SUBN samples of the device's own count. FREE counts the device's frames,
 * so every note is in step; NOTE, ONCE and HOLD count frames from the note, so a chord's first note is a whole frame
 * long. A voice's chip is run up to the next of these and its registers written there; a note starts on the sample it
 * is played. Nothing here takes memory, and the work depends only on how many frames and voices there are. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "evil.h"
#include "third_party/sid/sid.c"                        /* the chip (BSD-2-Clause, core/third_party/sid/LICENSE) */

#define SUBN 32                 /* samples between the controls' updates */
#define CHUNK 256               /* the chip is run at most this many samples at a time */
#define FREG(q) ((uint32_t)(q))
#define STEP_EPS 1e-7          /* steps are summed a frame at a time, 1 / (frames a step) each, which is not exact (60 / 150): a whole step can come out a hair short. A frame is never less than 1/2400 of a step */

/* ------------------------------------------------------------------ the lists */
const char *const EV_CLOCK_NAME[EVC_N] = { "50", "X2", "X4" };
const char *const EV_WAVE_NAME[EVW_N] = { "TRI", "SIN", "SAW", "SQR", "S&H", "EXP", "RMP", "OWN",
                                          "OCT", "5TH", "MAJ", "MIN", "SUS", "7", "MI7", "MA7", "DIM" };
const char *const EV_WAVE_SAY[EVW_N] = { "triangle", "sine", "saw", "square", "sample and hold", "exponential", "ramp", "own shape",
                                         "chord octave", "chord fifth", "chord major", "chord minor", "chord sus", "chord seventh",
                                         "chord minor seventh", "chord major seventh", "chord diminished" };
const char *const EV_TO_NAME[EVT_N] = { "OFF", "PITCH", "PITCH 1", "PITCH 2", "PITCH 3", "WIDTH 1", "WIDTH 2", "WIDTH 3",
                                        "WIDTH ALL", "FREQ", "RES", "FILTER ENV", "DETUNE", "LEVEL" };
const char *const EV_SPEED_NAME[EVS_N] = { "1 FRAME", "2 FRAMES", "3 FRAMES", "4 FRAMES", "5 FRAMES", "6 FRAMES", "7 FRAMES",
                                           "8 FRAMES", "9 FRAMES", "10 FRAMES", "11 FRAMES", "12 FRAMES", "13 FRAMES",
                                           "14 FRAMES", "15 FRAMES", "16 FRAMES", "1/64", "1/32", "1/16", "1/8", "1/4",
                                           "1/2", "1 BAR" };
const char *const EV_TRIG_NAME[EVG_N] = { "FREE", "NOTE", "ONCE", "HOLD" };
const char *const EV_OWAVE_NAME[EVOW_N] = { "OFF", "TRI", "SAW", "PUL", "NOI", "TRI+SAW", "PUL+TRI", "PUL+SAW", "PUL+T+S" };
const char *const EV_OWAVE_SAY[EVOW_N] = { "off", "triangle", "saw", "pulse", "noise", "triangle and saw", "pulse and triangle",
                                           "pulse and saw", "pulse, triangle and saw" };
const char *const EV_OMOD_NAME[4] = { "OFF", "SYNC", "RING", "SYNC+RING" };
const char *const EV_MODE_NAME[8] = { "OFF", "LP", "BP", "LP+BP", "HP", "NOTCH", "BP+HP", "ALL" };
const char *const EV_IN_NAME[8] = { "NONE", "1", "2", "1+2", "3", "1+3", "2+3", "ALL" };
const uint8_t EV_OWAVE_BITS[EVOW_N] = { 0, 1, 2, 4, 8, 3, 5, 6, 7 };
int ev_owave_of_bits(int bits)
{
    int w;
    if (bits & 8)
        return EVOW_NOI;                                /* (noise does not combine: it puts the others out) */
    for (w = 0; w < EVOW_N; w++)
        if (EV_OWAVE_BITS[w] == (bits & 7))
            return w;
    return EVOW_OFF;
}
int ev_to_pitch(int to) { return to >= EVT_PITCH && to <= EVT_P3; }
static const int8_t CHORD[EVW_N - EVW_OCT][5] = {      /* (their count, then the semitones) */
    { 2, 0, 12, 0, 0 }, { 2, 0, 7, 0, 0 }, { 3, 0, 4, 7, 0 }, { 3, 0, 3, 7, 0 }, { 3, 0, 5, 7, 0 },
    { 4, 0, 4, 7, 10 }, { 4, 0, 3, 7, 10 }, { 4, 0, 4, 7, 11 }, { 4, 0, 3, 6, 9 } };
int ev_chord(int w, const int8_t **semis)
{
    if (w < EVW_OCT || w >= EVW_N)
        return 0;
    if (semis)
        *semis = CHORD[w - EVW_OCT] + 1;
    return CHORD[w - EVW_OCT][0];
}
int ev_range(float d)
{
    const float a = d < 0 ? -d : d;
    const int r = a >= 0.665f ? 3 : a >= 0.335f ? 2 : a > 0.001f ? 1 : 0;
    return d < 0 ? -r : r;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static int ival(const float *v, int id, int lo, int hi) { return clampi((int)lroundf(v[id]), lo, hi); }
static float bi(const float *v, int id) { return clamp01(v[id]) * 2 - 1; }      /* a CV_BI value: -1..1 */
/* 2^x by a polynomial (SID TONE's ex2, about 0.001 %): the sound's path calls no maths library, so a note gives the
 * same samples on the Move, in the page and here */
static float ex2f(float x)
{
    int i = (int)(x >= 0.f ? x : x - 1.f);
    float f = x - (float)i, r;
    union { float f; uint32_t u; } u;
    r = 1.f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013334f))));
    if (i < -126)
        return 0.f;
    if (i > 127)
        i = 127;
    u.f = r;
    u.u += (uint32_t)i << 23;
    return u.f;
}
static uint32_t hash(uint32_t x)
{
    x ^= x >> 16, x *= 0x7FEB352Du, x ^= x >> 15, x *= 0x846CA68Bu, x ^= x >> 16;
    return x;
}

/* ------------------------------------------------------------------ PAL: a modulator's shape */
static float shape(int w, double u, uint32_t r)          /* u 0..1; -1..1 (EXP 1..0) */
{
    switch (w) {
    case EVW_TRI: return (float)(u < 0.5 ? 4 * u - 1 : 3 - 4 * u);
    case EVW_SIN: {                                      /* a parabola each half, as the firmware's */
        const double h = u < 0.5 ? 2 * u : 2 * u - 1, y = 4 * h * (1 - h);
        return (float)(u < 0.5 ? y : -y);
    }
    case EVW_SAW: return (float)(1 - 2 * u);
    case EVW_SQR: return u < 0.5 ? 1.0f : -1.0f;
    case EVW_SH: return (float)(hash(r) >> 8) / 8388608.0f - 1;
    case EVW_EXP: return (float)((1 - u) * (1 - u) * (1 - u));
    case EVW_RMP: return (float)(2 * u - 1);
    default: return 0;
    }
}
float ev_shape_at(const float *v, const int16_t *blob, int k, double steps, int once, uint32_t rnd)
{
    const int w = ival(v, EV_PAL(k, EVP_WAVE), 0, EVW_N - 1), pitch = ev_to_pitch(ival(v, EV_PAL(k, EVP_TO), 0, EVT_N - 1));
    const double ph = clamp01(v[EV_PAL(k, EVP_PHASE)]);
    if (w < EVW_OWN) {                                   /* a shape: its cycle eight steps, read every frame */
        double s = steps + ph * 8 + STEP_EPS, u;        /* (as the others: an edge that falls on a frame lands on it, review F1) */
        if (once && s >= 8)
            s = 8 - 1e-6;                                /* ONCE: on its last */
        u = s / 8 - floor(s / 8);
        return shape(w, u, rnd * 0x9E3779B9u + (uint32_t)(int64_t)floor(s / 8 + STEP_EPS));
    }
    if (w == EVW_OWN) {                                  /* drawn by hand: its steps, then round from LOOP */
        static const int16_t none[EV_OWNN];
        const int16_t *o = blob ? blob + k * EV_OWNN : none;
        const int len = ev_own_len(o), lp = ev_own_loop(o);
        const int64_t i = (int64_t)floor(steps + ph * len + STEP_EPS);
        const int idx = once || i < len ? (int)(i < len ? i : len - 1) : lp - 1 + (int)((i - len) % (len - lp + 1));
        const float x = (float)clampi(o[idx < 0 ? 0 : idx], -100, 100) / 100.0f;
        return pitch ? roundf(x * 24) : x;
    }
    {                                                    /* a chord: its notes one after another */
        const int8_t *c;
        const int n = ev_chord(w, &c);
        const float d = bi(v, EV_PAL(k, EVP_DEPTH));
        const int r = ev_range(d), oct = pitch ? (r < 0 ? -r : r) : 1, tot = n * (oct ? oct : 1);
        int64_t i = (int64_t)floor(steps + ph * tot + STEP_EPS);
        if (once && i >= tot)
            i = tot - 1;
        i %= tot;
        if (d < 0)
            i = tot - 1 - i;                             /* DOWN: from the top */
        {
            const int semis = c[i % n] + 12 * (int)(i / n);
            return pitch ? (float)semis : (float)semis / 12.0f;
        }
    }
}
/* what a modulator gives now: semitones on a pitch, else -1..1, with DEPTH and FADE (secs since the note) */
static float pal_final(const float *v, int k, float raw, float secs)
{
    const int to = ival(v, EV_PAL(k, EVP_TO), 0, EVT_N - 1), w = ival(v, EV_PAL(k, EVP_WAVE), 0, EVW_N - 1);
    const float d = bi(v, EV_PAL(k, EVP_DEPTH)), fd = bi(v, EV_PAL(k, EVP_FADE));
    float f = 1;
    if (to == EVT_OFF)
        return 0;
    if (w >= EVW_OCT && ev_to_pitch(to))
        return ev_range(d) ? raw : 0;                    /* a chord on a pitch: its semitones exactly, no fade */
    if (fd < -0.001f)                                    /* IN: the depth grows over up to 5 s; OUT: it dies away */
        f = secs >= -fd * 5 ? 1 : secs / (-fd * 5);
    else if (fd > 0.001f)
        f = secs >= fd * 5 ? 0 : 1 - secs / (fd * 5);
    if (ev_to_pitch(to))
        return raw * (w == EVW_OWN ? 1.0f : 24.0f) * d * f;
    return raw * d * f;
}
/* frames a step: 1..16, or a division of the tempo (a step at least a frame) */
static double fps_of(int s, int mult, float bpm)
{
    static const double Q[EVS_N - EVS_FRAMES] = { 1 / 16.0, 1 / 8.0, 1 / 4.0, 1 / 2.0, 1, 2, 4 };      /* quarters */
    double f;
    if (s < EVS_FRAMES)
        return s + 1;
    f = Q[clampi(s - EVS_FRAMES, 0, EVS_N - EVS_FRAMES - 1)] * 60.0 / (bpm > 1 ? bpm : 120) * 50.0 * mult;
    return f < 1 ? 1 : f;
}
void ev_own_seed(const float *v, const int16_t *blob, int k, int16_t *own)
{
    const int w = ival(v, EV_PAL(k, EVP_WAVE), 0, EVW_N - 1), pitch = ev_to_pitch(ival(v, EV_PAL(k, EVP_TO), 0, EVT_N - 1));
    float d = bi(v, EV_PAL(k, EVP_DEPTH)), tmp[EV_NP];
    int i, n;
    memset(own, 0, sizeof(int16_t) * EV_OWNN);
    memcpy(tmp, v, sizeof tmp);
    tmp[EV_PAL(k, EVP_PHASE)] = 0;
    if (fabsf(d) < 0.005f) {                             /* nothing moving at DEPTH 0: the shape as it would go, so there is something to bend (a chord up an octave, a shape on a pitch an octave each way) */
        d = w >= EVW_OCT ? 0.25f : pitch ? 0.5f : 1.0f;
        tmp[EV_PAL(k, EVP_DEPTH)] = 0.5f + d * 0.5f;
    }
    if (w >= EVW_OCT) {                                  /* a chord: its notes, a step each */
        const int8_t *c;
        const int r = ev_range(d), cn = ev_chord(w, &c);
        n = cn * (pitch ? (r < 0 ? -r : r ? r : 1) : 1);
        n = n > EV_OWNSTEPS ? EV_OWNSTEPS : n;
        for (i = 0; i < n; i++) {
            const float s = ev_shape_at(tmp, blob, k, i, 0, 0);
            own[i] = (int16_t)clampi((int)lroundf(pitch ? s * 100.0f / 24.0f : s * d * 100.0f), -100, 100);
        }
    } else if (w == EVW_OWN) {
        memcpy(own, blob + k * EV_OWNN, sizeof(int16_t) * EV_OWNN);
        return;
    } else {                                             /* a shape: its cycle as eight steps, DEPTH in it */
        n = 8;
        for (i = 0; i < n; i++)                         /* (S&H holds one value a cycle: a cycle a step, so its eight are eight) */
            own[i] = (int16_t)clampi((int)lroundf(ev_shape_at(tmp, blob, k, w == EVW_SH ? 8.0 * i : i, 0, 1) * d * 100.0f), -100, 100);
    }
    own[EV_OLEN] = (int16_t)(n < 1 ? 1 : n), own[EV_OLOOP] = 1;
}

/* ------------------------------------------------------------------ the instrument */
typedef struct {
    sid_t chip;
    int on, gate, pitch, slid, model, uni, nuni, gated, esync, hr, fstage;
    uint32_t age, serial, nid, frames, fpos, mask[(FD_NINSTV + 31) / 32];
    float lv[EV_NP];
    float vel, semi, target, gstep, fenv, gl, gr;
    float vg, vgt;                                       /* the voice's own level and where it goes: up over 64 samples from off, down over
                                                          * 256 when it falls silent, so neither its end nor its start is a step (review F3) */
    double steps[3];                                     /* NOTE and ONCE: steps since the note */
    float hold[3], raw[3], pal[3];                       /* HOLD's value from the key; each modulator's shape now, and what it gives */
    uint8_t rage[EVV_NREG];                              /* frames since each register changed */
    int ch;                                              /* the place its note's own bend is at (core.h, md_ch: 807), 0 none; and where that is now, in semitones */
    uint32_t hid;                                        /* its note's number (core.h, md_nid); 0 once it has gone on to another key */
    float nb;
} ev_voice;
typedef struct {
    ev_voice v[EV_NV];
    int track, ready, rate;
    float bend;                                          /* the bend, in semitones, where the registers were last written (794) */
    uint32_t age, serial, nid, notes, tick, dpos, dframes;
    int held, stack[16], nstack;
    float last;
    double fsteps[3];                                    /* FREE: steps of the device's own frames */
    float wav[2 * EVV_WAVE], peak;                       /* the newest voice's sound, every fourth sample */
    uint32_t wp, wclk;                                   /* (unsigned: they wrap after days, harmlessly) */
    float bpm;                                           /* the tempo of the last block, for steps of the tempo */
    uint32_t L;                                          /* a frame of the device's clock, in 256ths of a sample, as the last block had it */
    struct { float pitch; double s, e; } log[EVV_NN];    /* the newest keys, for the room under the machine: when each began and ended
                                                          * on the device's clock, in frames (e < 0: still held) */
    uint32_t nlog;
} evil_t;
static evil_t *ES[FD_NT];

void ev_bind(void *state, int t) { evil_t *z = state; z->track = t + 1; ES[t & (FD_NT - 1)] = z; }
void ev_unbind(void *state)
{
    evil_t *z = state;
    if (z->track && ES[(z->track - 1) & (FD_NT - 1)] == z)
        ES[(z->track - 1) & (FD_NT - 1)] = 0;
}
void ev_forget(void) { memset(ES, 0, sizeof ES); }
static const int16_t *blob_of(const evil_t *z) { return z->track ? P.t[(z->track - 1) & (FD_NT - 1)].sblob : 0; }
/* the device's clock now, in frames and a fraction of one; and the room's log of keys: one begun, one let go */
static double clock_of(const evil_t *z) { return (double)z->dframes + (z->L ? (double)z->dpos / (double)z->L : 0); }
static void log_on(evil_t *z, int pitch)
{
    const uint32_t i = z->nlog++ % EVV_NN;
    z->log[i].pitch = (float)pitch, z->log[i].s = clock_of(z), z->log[i].e = -1;
}
static void log_off(evil_t *z, int pitch)                /* (pitch -1: every key held) */
{
    uint32_t k;
    for (k = 0; k < EVV_NN && k < z->nlog; k++) {
        const uint32_t i = (z->nlog - 1 - k) % EVV_NN;
        if (z->log[i].e < 0 && (pitch < 0 || z->log[i].pitch == (float)pitch)) {
            z->log[i].e = clock_of(z);
            if (pitch >= 0)
                return;
        }
    }
}

static void settle(sid_t *c)                            /* the chip at rest, its volume up and its output's coupling settled there (no step) */
{
    sid_write(c, SID_MODE_VOL, 15);
    c->hp_x1 = c->mixer_dc * 15 * 32 / 1024, c->hp_y1 = 0;
}
static void chip_init(ev_voice *v, int model, int rate)
{
    sid_init(&v->chip, model ? SID_8580 : SID_6581, SID_CLOCK_PAL, (uint32_t)rate);
    settle(&v->chip);
    v->model = model;
}
/* CHIP turned while a voice sounds: the same chip goes on as the other model, its oscillators and envelopes where they
 * were. The two rest at different levels (the DAC's zero, the 6581's mixer offset), so what that moves is put into the
 * filter's low pass and the output's coupling too: the wave changes, its level does not step */
static void chip_model(ev_voice *v, int model)
{
    sid_t *c = &v->chip;
    const int32_t dz = (model ? 0x800 : 0x380) - c->voice_zero, filt = c->res_filt & 7;
    const int mute3 = (c->mode_vol & SID_3OFF) && !(filt & 4);
    int32_t dry = (model ? 0 : -12000) - c->mixer_dc, fin = 0;
    int j;
    for (j = 0; j < 3; j++) {
        const int32_t dv = -(dz * (int32_t)c->v[j].env >> 5);
        if (filt >> j & 1)
            fin += dv;
        else if (j < 2 || !mute3)
            dry += dv;
    }
    if (filt) {
        c->ic2 += fin;                                   /* (at rest the low pass's state is its input) */
        if (c->mode_vol & SID_LP)
            dry += fin;
    }
    c->model = (uint8_t)model, c->voice_zero = model ? 0x800 : 0x380, c->mixer_dc = model ? 0 : -12000;
    c->hp_x1 += dry * (int32_t)(c->mode_vol & 15u) * 32 >> 10;
    filter_coefs(c);
    v->model = model;
}
static void ready(evil_t *z, float rate)
{
    const int r = (int)lroundf(rate > 0 ? rate : (float)FD_SR);
    int k;
    if (z->ready && z->rate == r)
        return;
    for (k = 0; k < EV_NV; k++)
        chip_init(&z->v[k], z->v[k].model, r);
    z->rate = r, z->ready = 1;
}
#define SP(i) ((v->mask[(i) >> 5] >> ((i) & 31)) & 1u ? v->lv[i] : b[i])
static void values(const ev_voice *v, const float *b, float *vb)
{
    int i;
    for (i = 0; i < EV_NP; i++)
        vb[i] = SP(i);
}
static void locks(ev_voice *v, const fd_noteon *q)
{
    int i;
    memset(v->mask, 0, sizeof v->mask);
    if (q->lockw) {
        memcpy(v->mask, q->lockw, sizeof v->mask);
        for (i = 0; i < EV_NP; i++)
            if ((q->lockw[i >> 5] >> (i & 31)) & 1u)
                v->lv[i] = q->lockv[i];
    } else if (q->lockmask) {
        v->mask[0] = q->lockmask;
        for (i = 0; i < 32; i++)
            if ((q->lockmask >> i) & 1u)
                v->lv[i] = q->lockv[i];
    }
}
static int mult_of(const float *b) { return 1 << ival(b, EV_CLOCK, 0, EVC_N - 1); }
static uint32_t frame_q8(float rate, int mult) { return (uint32_t)lround((double)rate * 256.0 / (50.0 * mult)); }

/* a register written, and when it last changed */
static void wr(ev_voice *v, int reg, uint32_t val)
{
    if (reg < EVV_NREG && v->chip.reg[reg] != (uint8_t)val)
        v->rage[reg] = 0;
    sid_write(&v->chip, (uint32_t)reg, val);
}
uint32_t ev_freq_reg(float semis)
{
    const float hz = 440.0f * ex2f((semis - 69) / 12), r = hz * (16777216.0f / 985248.0f);
    return r < 0 ? 0u : r > 65535 ? 65535u : (uint32_t)r;
}
/* every modulator's value now (a frame): FREE at the device's steps fs, the rest at the voice's own */
static void pal_now(const evil_t *z, ev_voice *v, const float *vb, const double *fs, int dframe)
{
    const int16_t *blob = blob_of(z);
    const float secs = (float)v->frames / (50.0f * (float)mult_of(vb));
    int k;
    for (k = 0; k < 3; k++) {
        const int tr = ival(vb, EV_PAL(k, EVP_TRIG), 0, EVG_N - 1);
        if (tr == EVG_FREE && !dframe)
            continue;                                    /* FREE moves on the device's frames alone, its FADE with it: not again on the note's (review F4) */
        v->raw[k] = tr == EVG_FREE ? ev_shape_at(vb, blob, k, fs[k], 0, 0x51D + (uint32_t)k)
                  : tr == EVG_HOLD ? v->hold[k] : ev_shape_at(vb, blob, k, v->steps[k], tr == EVG_ONCE, v->serial * 3u + (uint32_t)k);
        v->pal[k] = pal_final(vb, k, v->raw[k], secs);
    }
}
/* the chip's registers for now (ported from SID TONE's registers()) */
/* what the three modulators give each thing they move, now */
static void moves(const ev_voice *v, const float *vb, float *d)
{
    int k;
    memset(d, 0, sizeof(float) * EVT_N);
    for (k = 0; k < 3; k++)
        d[ival(vb, EV_PAL(k, EVP_TO), 0, EVT_N - 1)] += v->pal[k];
}
/* the filter's cutoff register, 0..2047: FREQ, its envelope, the key and the modulators */
static int cutoff(const ev_voice *v, const float *vb, const float *d)
{
    const int cut = ival(vb, EV_FREQ, 0, 2047) + (int)lroundf((bi(vb, EV_FENV) + d[EVT_FENV]) * v->fenv * 2047.0f) +
                    (int)lroundf((float)(v->pitch - 60) * clamp01(vb[EV_KEY]) * 16.0f) + (int)lroundf(d[EVT_FREQ] * 2047.0f);
    return clampi(cut, 0, 2047);
}
static void regs(const evil_t *z, ev_voice *v, const float *vb)
{
    float d[EVT_N];
    const int hr = v->hr > 0, modeb = ival(vb, EV_MODE, 0, 7);
    float base, det;
    int n, cut, res, mode;
    moves(v, vb, d);
    base = v->semi + d[EVT_PITCH] + z->bend + v->nb;
    if (v->nuni > 1)
        base += ((float)(2 * v->uni) / (float)(v->nuni - 1) - 1) * clamp01(vb[EV_UDET]) * 0.5f;
    det = clamp01(clamp01(vb[EV_DETUNE]) + d[EVT_DETUNE]);
    for (n = 0; n < 3; n++) {
        const int w = ival(vb, EV_OSC(n, EVO_WAVE), 0, EVOW_N - 1), bits = EV_OWAVE_BITS[w];
        const int e = n && ival(vb, n == 1 ? EV_LINK2 : EV_LINK3, 0, 1) ? 0 : n;
        const int a = ival(vb, EV_ENV(e, EVE_A), 0, 15), dd = ival(vb, EV_ENV(e, EVE_D), 0, 15);
        const int s = ival(vb, EV_ENV(e, EVE_S), 0, 15), r = ival(vb, EV_ENV(e, EVE_R), 0, 15);
        const int m = ival(vb, EV_OSC(n, EVO_MOD), 0, 3);
        float semis = base + (float)ival(vb, EV_OSC(n, EVO_COARSE), -24, 24) + bi(vb, EV_OSC(n, EVO_FINE)) + d[EVT_P1 + n];
        uint32_t fr, pw;
        uint8_t ctrl;
        if (n == 1)
            semis += det * 0.4f;
        else if (n == 2)
            semis -= det * 0.4f;
        fr = ev_freq_reg(semis);
        pw = (uint32_t)clampi((int)lroundf((clamp01(vb[EV_OSC(n, EVO_WIDTH)]) + d[EVT_W1 + n] + d[EVT_WALL]) * 4095.0f), 8, 4087);
        wr(v, 7 * n + SID_FREQ_LO, fr & 255u);
        wr(v, 7 * n + SID_FREQ_HI, fr >> 8);
        wr(v, 7 * n + SID_PW_LO, pw & 255u);
        wr(v, 7 * n + SID_PW_HI, pw >> 8);
        if (hr) {                                        /* hard restart: the envelope's rates all 0 while the gate is off */
            wr(v, 7 * n + SID_AD, 0);
            wr(v, 7 * n + SID_SR, 0);
        } else {
            wr(v, 7 * n + SID_AD, (uint32_t)(a << 4 | dd));
            wr(v, 7 * n + SID_SR, (uint32_t)(s << 4 | r));
        }
        ctrl = (uint8_t)((bits & 1 ? SID_TRI : 0) | (bits & 2 ? SID_SAW : 0) | (bits & 4 ? SID_PULSE : 0) | (bits & 8 ? SID_NOISE : 0));
        if (ctrl) {
            ctrl |= (uint8_t)((m & 1 ? SID_SYNC : 0) | (m & 2 ? SID_RING : 0));
            if (v->gate && !hr && v->gated) {
                if (!(v->chip.v[n].ctrl & 0xF0u))
                    v->chip.v[n].rate_cnt = 0;           /* (an oscillator switched on in a held note: its attack from now, no ADSR delay) */
                ctrl |= SID_GATE;
            }
            else if (v->gate && !hr) {                   /* the edge: off, then on */
                if (v->esync)
                    v->chip.v[n].rate_cnt = 0;           /* (a fresh voice's counter from 0: no ADSR delay, as SID TONE) */
                wr(v, 7 * n + SID_CTRL, ctrl);
                ctrl |= SID_GATE;
            }
        }
        wr(v, 7 * n + SID_CTRL, ctrl);
    }
    v->gated = v->gate && !hr;
    if (v->gated)
        v->esync = 0;
    /* the filter: its cutoff from the register, the envelope, the key and the modulators */
    cut = cutoff(v, vb, d);
    res = clampi(ival(vb, EV_RES, 0, 15) + (int)lroundf(d[EVT_RES] * 15.0f), 0, 15);
    mode = (modeb & EVF_LP ? SID_LP : 0) | (modeb & EVF_BP ? SID_BP : 0) | (modeb & EVF_HP ? SID_HP : 0);
    wr(v, SID_FC_LO, (uint32_t)cut & 7u);
    wr(v, SID_FC_HI, (uint32_t)cut >> 3);
    wr(v, SID_RES_FILT, (uint32_t)(res << 4 | (mode ? ival(vb, EV_IN, 0, 7) : 0)));
    wr(v, SID_MODE_VOL, (uint32_t)(mode | 15));
    {   /* its level and its place left to right */
        const float db = -24 + clamp01(vb[EV_LEVEL]) * 36, vr = clamp01(vb[EV_VEL]);
        float g = ex2f(db * 0.16609640f) * (1 - vr * (1 - v->vel)) * (0.5f / 32768.0f), p = 0;
        g *= 1 + d[EVT_LEVEL] < 0 ? 0 : 1 + d[EVT_LEVEL] > 2 ? 2 : 1 + d[EVT_LEVEL];
        if (v->nuni > 1)
            g /= sqrtf((float)v->nuni), p = ((float)(2 * v->uni) / (float)(v->nuni - 1) - 1) * clamp01(vb[EV_SPREAD]);
        v->gl = g * sqrtf(1 - p), v->gr = g * sqrtf(1 + p);       /* (the same power across) */
    }
    (void)z;
}
/* the filter's envelope and the glide, a SUBN's worth: times 1 ms .. 4 s, squared (SID TONE's) */
static void controls(evil_t *z, ev_voice *v, const float *vb)
{
    const float dt = (float)SUBN * 1000.0f / (float)z->rate;
    const float s = clamp01(vb[EV_FS]);
#define TIME(x) (1.0f + 4000.0f * clamp01(x) * clamp01(x))
    if (!v->gate && v->fstage < 3)
        v->fstage = 3;
    switch (v->fstage) {
    case 0:
        if ((v->fenv += dt / TIME(vb[EV_FA])) >= 1)
            v->fenv = 1, v->fstage = 1;
        break;
    case 1:                                              /* (SUSTAIN turned above where the decay is: it goes there, not at a jump) */
        if (v->fenv <= s)
            v->fstage = 2;
        else if ((v->fenv -= dt / TIME(vb[EV_FD])) <= s)
            v->fenv = s, v->fstage = 2;
        break;
    case 2:                                              /* SUSTAIN turned: there in about 5 ms */
        v->fenv = fabsf(s - v->fenv) < 1e-5f ? s : v->fenv + (s - v->fenv) * 0.15f;
        break;
    case 3:
        if ((v->fenv -= dt / TIME(vb[EV_FR])) <= 0)
            v->fenv = 0, v->fstage = 4;
        break;
    default: v->fenv = 0; break;
    }
#undef TIME
    if (v->semi != v->target) {                          /* the glide: the same time whatever the interval */
        const float gap = v->target - v->semi, st = v->gstep > 0 ? v->gstep : 1000;
        v->semi += gap > st ? st : gap < -st ? -st : gap;
    }
    if (v->hr > 0)
        v->hr--;
}
static int silent(const ev_voice *v, const float *vb)    /* let go, and every oscillator that sounds has fallen to 0 */
{
    int n;
    if (v->gate || v->hr)
        return 0;
    for (n = 0; n < 3; n++)
        if (EV_OWAVE_BITS[ival(vb, EV_OSC(n, EVO_WAVE), 0, EVOW_N - 1)] && v->chip.v[n].env)
            return 0;
    return 1;
}

/* ------------------------------------------------------------------ notes */
static void push(evil_t *z, int pitch)
{
    int k;
    for (k = 0; k < z->nstack; k++)
        if (z->stack[k] == pitch)
            memmove(&z->stack[k], &z->stack[k + 1], sizeof(int) * (size_t)(--z->nstack - k)), k--;
    if (z->nstack == 16)
        memmove(&z->stack[0], &z->stack[1], sizeof(int) * 15), z->nstack--;
    z->stack[z->nstack++] = pitch;
}
static void unstack(evil_t *z, int pitch)
{
    int k;
    for (k = 0; k < z->nstack; k++)
        if (z->stack[k] == pitch)
            memmove(&z->stack[k], &z->stack[k + 1], sizeof(int) * (size_t)(--z->nstack - k)), k--;
}
static int nuni_of(const float *b) { return ival(b, EV_UNISON, 1, EV_NV); }
/* a voice begins (retrig), or goes on to another key (legato); it glides from `from` where PORTA says */
static void start(evil_t *z, ev_voice *v, const float *b, const fd_noteon *q, int pitch, int uni, int nuni, float from, int retrig, int legato)
{
    float vb[EV_NP];
    const int sounding = v->on;
    int k;
    v->ch = q ? q->chan : md_each_of(z->track - 1, pitch), v->hid = q ? md_nid : 0, v->nb = md_ch[v->ch].st[1];
    if (q) {
        v->vel = (float)q->vel / 127.0f;
        locks(v, q);
    }
    values(v, b, vb);
    if (retrig && (!sounding || v->model != ival(vb, EV_CHIP, 0, 1)) && v->model != ival(vb, EV_CHIP, 0, 1))
        chip_init(v, ival(vb, EV_CHIP, 0, 1), z->rate); /* (the other chip: a fresh one) */
    if (!sounding)
        v->vg = 0;
    v->vgt = 1;
    v->on = 1, v->gate = 1, v->pitch = pitch, v->target = (float)pitch, v->slid = 0, v->uni = uni, v->nuni = nuni;
    v->age = ++z->age;
    {
        const float pv = vb[EV_PORTA];
        const int glide = pv > 0.001f && from >= 0 && (ival(vb, EV_GLIDE, 0, 1) == EVGL_ALL || legato);
        if (glide) {
            const float ms = 5.0f * ex2f(clamp01(pv) * 9.9657843f), ticks = ms * (float)z->rate / 1000.0f / (float)SUBN;
            v->semi = from;
            v->gstep = fabsf((float)pitch - from) / (ticks < 1 ? 1 : ticks);
        } else
            v->semi = (float)pitch, v->gstep = 0;
    }
    if (retrig) {
        const int hr = ival(vb, EV_RESTART, 0, 127);
        v->serial = ++z->serial;
        v->hr = sounding && hr ? (int)ceilf((float)hr * (float)z->rate / 1000.0f / (float)SUBN) : 0;
        v->gated = 0;
        v->esync = !sounding || hr != 0;
        v->frames = 0, v->fpos = 0, v->fenv = 0, v->fstage = 0;
        for (k = 0; k < 3; k++) {
            v->steps[k] = 0;
            v->hold[k] = ev_shape_at(vb, blob_of(z), k, z->fsteps[k], 0, 0x51D + (uint32_t)k);
        }
        pal_now(z, v, vb, z->fsteps, 1);
        z->notes++;
    }
    regs(z, v, vb);
}
static ev_voice *newest(evil_t *z, int held)
{
    ev_voice *best = 0;
    int k;
    for (k = 0; k < EV_NV; k++)
        if (z->v[k].on && (!held || z->v[k].gate) && (!best || z->v[k].age > best->age))
            best = &z->v[k];
    return best;
}
static void let_go(evil_t *z, ev_voice *v, const float *b)
{
    float vb[EV_NP];
    v->gate = 0;
    values(v, b, vb);
    regs(z, v, vb);                                      /* (the release begins on this sample) */
}
static void ev_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    evil_t *z = state;
    const float *b = x->v;
    const int pitch = q->pitch, nuni = nuni_of(b), mono = ival(b, EV_VMODE, 0, 1) == EVV_MONO;
    float from;
    int k, j;
    ready(z, x->rate);
    if (!z->L)
        z->L = frame_q8(x->rate > 0 ? x->rate : (float)FD_SR, mult_of(b));
    if (q->slide && newest(z, 1)) {                      /* a slide: the sounding note goes on to this one, no new attack */
        const int was = newest(z, 1)->pitch;
        for (k = 0; k < EV_NV; k++)
            if (z->v[k].on && z->v[k].gate && z->v[k].pitch == was)
                z->v[k].pitch = pitch, z->v[k].target = (float)pitch, z->v[k].slid = 1, z->v[k].ch = q->chan, z->v[k].hid = 0;
        push(z, pitch);
        log_off(z, was), log_on(z, pitch);
        z->last = (float)pitch, z->held++;
        return;
    }
    z->held++;
    log_on(z, pitch);
    from = z->nstack ? (float)z->stack[z->nstack - 1] : z->last > 0 ? z->last : -1;
    push(z, pitch);
    if (mono) {                                          /* one note: the first UNISON voices; a key over a held one goes on legato */
        const int legato = z->held > 1 && z->v[0].on && z->v[0].gate;
        for (j = 0; j < nuni; j++)
            start(z, &z->v[j], b, q, pitch, j, nuni, z->v[j].on ? z->v[j].semi : from, !legato, legato), z->v[j].nid = 0;
        z->last = (float)pitch;
        return;
    }
    {
        /* chips are taken whole notes at a time, as Live steals a whole voice: a note never keeps part of its stack (review F5).
         * Free chips first; short of them, the oldest note let go gives all its chips, else the oldest held note */
        uint32_t pool = 0, taken = 0;
        const uint32_t id = ++z->nid;
        int nfree = 0;
        for (k = 0; k < EV_NV; k++)
            if (!z->v[k].on)
                pool |= 1u << k, nfree++;
        while (nfree < nuni) {
            ev_voice *o = 0;
            for (k = 0; k < EV_NV; k++)
                if (!(pool >> k & 1) && !z->v[k].gate && (!o || z->v[k].age < o->age))
                    o = &z->v[k];
            if (!o)
                for (k = 0; k < EV_NV; k++)
                    if (!(pool >> k & 1) && (!o || z->v[k].age < o->age))
                        o = &z->v[k];
            if (!o)
                break;
            for (k = 0; k < EV_NV; k++)
                if (!(pool >> k & 1) && z->v[k].on && z->v[k].nid == o->nid)
                    pool |= 1u << k, nfree++;
        }
        for (j = 0; j < nuni; j++) {                     /* from the pool: a chip at rest, else the oldest */
            ev_voice *v = 0;
            for (k = 0; k < EV_NV; k++)
                if ((pool >> k & 1) && !(taken >> k & 1) && (!v || (v->on && !z->v[k].on) || (v->on == z->v[k].on && z->v[k].age < v->age)))
                    v = &z->v[k];
            if (!v)
                break;
            taken |= 1u << (v - z->v);
            start(z, v, b, q, pitch, j, nuni, z->last > 0 ? z->last : -1, 1, 0);
            v->nid = id;
        }
        for (k = 0; k < EV_NV; k++)                      /* the rest of a stolen note's chips fade out */
            if ((pool >> k & 1) && !(taken >> k & 1) && z->v[k].on)
                z->v[k].gate = 0, z->v[k].vgt = 0;
    }
    z->last = (float)pitch;
}
static void ev_off(void *state, const fd_inctx *x, int pitch)
{
    evil_t *z = state;
    int k;
    if (z->held > 0)
        z->held--;
    unstack(z, pitch);
    log_off(z, pitch);
    if (ival(x->v, EV_VMODE, 0, 1) == EVV_MONO && z->v[0].on && z->v[0].gate && z->v[0].pitch == pitch) {
        if (z->nstack) {                                 /* back to the key still held, legato */
            const int top = z->stack[z->nstack - 1];
            log_off(z, top), log_on(z, top);             /* (sounding again from here) */
            for (k = 0; k < EV_NV; k++)
                if (z->v[k].on && z->v[k].gate && z->v[k].pitch == pitch)
                    start(z, &z->v[k], x->v, 0, top, z->v[k].uni, z->v[k].nuni, z->v[k].semi, 0, 1);
            return;
        }
    }
    for (k = 0; k < EV_NV; k++)
        if (z->v[k].on && z->v[k].gate && z->v[k].pitch == pitch)
            let_go(z, &z->v[k], x->v);
}
/* the note struck at that key still sounds, its key held, and some oscillator of its chip has not run out (dsp.c d_held: 809). In MONO any key on the stack is held by the one voice */
int ev_held(const void *state, int key)
{
    const evil_t *z = state;
    int k, n, mono = 0;
    for (k = 0; k < z->nstack && z->track; k++)
        mono |= z->stack[k] == key && ival(P.t[z->track - 1].synth, EV_VMODE, 0, 1) == EVV_MONO;
    for (k = 0; k < EV_NV; k++) {
        const ev_voice *v = &z->v[k];
        if (!v->on || !v->gate || (v->pitch != key && !mono))
            continue;
        if (!v->gated)                                   /* (its attack is still to come: RESTART) */
            return 1;
        for (n = 0; n < 3; n++)
            if ((v->chip.v[n].ctrl & SID_GATE) && !v->chip.v[n].hold_zero)
                return 1;
    }
    return 0;
}
static void ev_all_off(void *state)
{
    evil_t *z = state;
    int k;
    for (k = 0; k < EV_NV; k++)
        if (z->v[k].on && z->v[k].gate)
            z->v[k].gate = 0;                            /* (its gate is written off at the next control) */
    z->held = 0, z->nstack = 0;
    log_off(z, -1);
}
static void ev_lockw(void *state, const uint32_t *bits, const float *lv)
{
    evil_t *z = state;
    int k, i;
    for (k = 0; k < EV_NV; k++)                          /* a step with locks and no note: the notes sounding take them */
        if (z->v[k].on && md_lk(z->v[k].pitch, z->v[k].ch, z->v[k].hid))
            for (i = 0; i < EV_NP; i++)
                if ((bits[i >> 5] >> (i & 31)) & 1u) {
                    if (md_free(lv[i])) z->v[k].mask[i >> 5] &= ~(1u << (i & 31));
                    else z->v[k].mask[i >> 5] |= 1u << (i & 31), z->v[k].lv[i] = lv[i];
                }
}

/* a value as its newest voice has it (docs/DEVICES-PLAN.md 7.2): the track's value (its macros and modulators already in
 * it), the step's lock where the voice took one, and what PAL adds where a modulator moves something with a value of its
 * own: FREQ as the cutoff the chip is given (its envelope and the key with it), RES, the filter envelope's depth, DETUNE,
 * a width, LEVEL, and an oscillator's COARSE by the semitones a pitch is moved. Its envelopes: 1 the filter's (a
 * software one), 2 the chip's own, oscillator 1's or the first that sounds; their stage as d_env has it (0 attack, 1
 * decay and sustain, 2 release; -1 nothing sounds) and their level 0..1 */
static int ev_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const evil_t *z = state;
    const float *b = x->v;
    const ev_voice *v = 0;
    float vb[EV_NP];
    int k;
    for (k = 0; k < EV_NV; k++)
        if (z->v[k].on && (!v || z->v[k].age > v->age))
            v = &z->v[k];
    if (what == 0) {
        const int id = (int)*out;
        float d[EVT_N];
        if (id < 0 || id >= EV_NP)
            return 0;
        if (!v) {
            *out = b[id];
            return 1;
        }
        values(v, b, vb);
        moves(v, vb, d);
        *out = vb[id];
        if (id == EV_FREQ)
            *out = (float)cutoff(v, vb, d);
        else if (id == EV_RES)
            *out = (float)clampi(ival(vb, EV_RES, 0, 15) + (int)lroundf(d[EVT_RES] * 15.0f), 0, 15);
        else if (id == EV_FENV)
            *out = clamp01((bi(vb, EV_FENV) + d[EVT_FENV]) * 0.5f + 0.5f);
        else if (id == EV_DETUNE)
            *out = clamp01(clamp01(vb[EV_DETUNE]) + d[EVT_DETUNE]);
        else if (id == EV_LEVEL && d[EVT_LEVEL] != 0) {  /* (the voice's gain times 1 + LEVEL's move, as a change of its decibels, 36 the knob's width) */
            const float m = 1 + d[EVT_LEVEL] < 0 ? 0 : 1 + d[EVT_LEVEL] > 2 ? 2 : 1 + d[EVT_LEVEL];
            *out = m <= 0 ? 0 : clamp01(clamp01(vb[EV_LEVEL]) + 20.0f * log10f(m) / 36.0f);
        } else
            for (k = 0; k < 3; k++) {
                if (id == EV_OSC(k, EVO_WIDTH))
                    *out = clamp01(clamp01(vb[id]) + d[EVT_W1 + k] + d[EVT_WALL]);
                else if (id == EV_OSC(k, EVO_COARSE))
                    *out = (float)clampi((int)lroundf((float)ival(vb, id, -24, 24) + d[EVT_PITCH] + d[EVT_P1 + k]), -24, 24);
            }
        return 1;
    }
    if (what >= 3)
        return what == 3 ? EV_FREQ : -1;
    if (!v)
        return -1;
    if (what == 1) {
        *out = v->fenv;
        return v->fstage >= 4 ? -1 : v->fstage == 3 ? 2 : v->fstage ? 1 : 0;
    }
    {
        int n = 0;
        values(v, b, vb);
        for (k = 0; k < 3; k++)
            if (EV_OWAVE_BITS[ival(vb, EV_OSC(k, EVO_WAVE), 0, EVOW_N - 1)]) {
                n = k;
                break;
            }
        *out = (float)v->chip.v[n].env / 255.0f;
        return v->chip.v[n].state == ENV_ATTACK ? 0 : v->chip.v[n].state == ENV_DECAY ? 1 : 2;
    }
}

/* ------------------------------------------------------------------ the sound */
enum { EV_TICK = 1, EV_DFRAME = 2, EV_VFRAME = 4 };
/* one voice over n samples: its chip run up to each control, frame and note frame, its registers written there */
static void run_voice(evil_t *z, ev_voice *v, const float *b, float *l, float *r, int n, uint32_t L, const double *fpsb, int newest_one)
{
    int32_t buf[CHUNK];
    uint32_t tk = z->tick, dp = z->dpos;
    int i = 0, dj = 0;
    if (v->fpos >= L)
        v->fpos %= L;
    while (i < n && v->on) {
        const uint32_t a = SUBN - tk, dd = (L - dp + 255) / 256, vd = (L - v->fpos + 255) / 256;
        uint32_t m = (uint32_t)(n - i), j;
        int ev = 0;
        m = m < a ? m : a, m = m < dd ? m : dd, m = m < vd ? m : vd, m = m < CHUNK ? m : CHUNK;
        sid_render(&v->chip, buf, m);
        if (v->vg == v->vgt && v->vg == 1)
            for (j = 0; j < m; j++) {
                const float s = (float)buf[j];
                l[i + (int)j] += s * v->gl, r[i + (int)j] += s * v->gr;
            }
        else
            for (j = 0; j < m; j++) {
                float s;
                v->vg = v->vg < v->vgt ? (v->vg + 1.0f / 64 > v->vgt ? v->vgt : v->vg + 1.0f / 64) : v->vg > v->vgt ? (v->vg - 1.0f / 256 < v->vgt ? v->vgt : v->vg - 1.0f / 256) : v->vg;
                s = (float)buf[j] * v->vg;
                l[i + (int)j] += s * v->gl, r[i + (int)j] += s * v->gr;
            }
        if (newest_one)                                  /* (the newest voice's sound, for the picture's monitor) */
            for (j = 0; j < m; j++) {
                const float s = (float)buf[j] * (1.0f / 32768.0f);
                if (fabsf(s) > z->peak)
                    z->peak = fabsf(s);
                if (!(z->wclk++ & 3))
                    z->wav[z->wp++ & (2 * EVV_WAVE - 1)] = s;
            }
        i += (int)m, tk += m, dp += 256 * m, v->fpos += 256 * m;
        if (tk >= SUBN)
            tk -= SUBN, ev |= EV_TICK;
        if (dp >= L)
            dp -= L, dj++, ev |= EV_DFRAME;
        if (v->fpos >= L)
            v->fpos -= L, ev |= EV_VFRAME;
        {
            float vb[EV_NP];
            int k;
            values(v, b, vb);
            if (ival(vb, EV_CHIP, 0, 1) != v->model)
                chip_model(v, ival(vb, EV_CHIP, 0, 1));
            if (ev & EV_VFRAME) {                        /* the note's own frame: its steps on */
                const int mult = mult_of(vb);
                v->frames++;
                for (k = 0; k < 3; k++)
                    v->steps[k] += 1.0 / fps_of(ival(vb, EV_PAL(k, EVP_SPEED), 0, EVS_N - 1), mult, z->bpm);
                for (k = 0; k < EVV_NREG; k++)
                    v->rage[k] = (uint8_t)(v->rage[k] < 255 ? v->rage[k] + 1 : 255);
            }
            if (ev & (EV_DFRAME | EV_VFRAME)) {          /* a frame: PAL moves */
                double fs[3];
                for (k = 0; k < 3; k++)
                    fs[k] = z->fsteps[k] + (double)dj / fpsb[k];
                pal_now(z, v, vb, fs, (ev & EV_DFRAME) != 0);
            }
            if (ev & EV_TICK)
                controls(z, v, vb);
            z->bend = md_st[0] + (md_st[1] - md_st[0]) * (float)i / (float)n;
            v->nb = md_ch[v->ch].st[0] + (md_ch[v->ch].st[1] - md_ch[v->ch].st[0]) * (float)i / (float)n;
            regs(z, v, vb);
            if ((ev & EV_TICK) && silent(v, vb))
                v->vgt = 0;                              /* silent: faded out, then it is done */
            if (v->vgt == 0 && v->vg <= 0)
                v->on = 0;
        }
    }
}
static int ev_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    evil_t *z = state;
    const float *b = x->v;
    const int mult = mult_of(b);
    const uint32_t L = frame_q8(x->rate > 0 ? x->rate : (float)FD_SR, mult);
    const ev_voice *nv;
    double fpsb[3];
    int k, count = 0;
    ready(z, x->rate);
    z->bpm = x->bpm, z->L = L;
    nv = newest(z, 0);
    for (k = 0; k < 3; k++)
        fpsb[k] = fps_of(ival(b, EV_PAL(k, EVP_SPEED), 0, EVS_N - 1), mult, x->bpm);
    if (z->dpos >= L)
        z->dpos %= L;
    z->peak *= 0.9f;
    for (k = 0; k < EV_NV; k++)
        if (z->v[k].on) {
            run_voice(z, &z->v[k], b, l, r, n, L, fpsb, &z->v[k] == nv);
            count++;
        }
    z->bend = md_st[1];
    {   /* the device's own clocks on: the controls' count, its frames, FREE's steps */
        uint32_t rem = (uint32_t)n;
        for (;;) {
            const uint32_t m = (L - z->dpos + 255) / 256;
            if (m > rem) {
                z->dpos += 256 * rem;
                break;
            }
            rem -= m, z->dpos = z->dpos + 256 * m - L, z->dframes++;
            for (k = 0; k < 3; k++)
                z->fsteps[k] += 1.0 / fpsb[k];
        }
        z->tick = (z->tick + (uint32_t)n) % SUBN;
    }
    return count;
}
const fd_inclass E_EVIL = { DT_EVIL, sizeof(evil_t), ev_on, ev_off, ev_all_off, ev_run, 0, ev_peek, ev_lockw };
/* a note of preset k on a device of its own, held a second and let ring half of one, at 44.1 kHz: its samples' hash.
 * The tests here, in the page and on the Move compare it (docs/DEVICES-PLAN.md 5.5: the same samples everywhere) */
uint32_t ev_selftest(int k)
{
    static evil_t z;
    static float v[FD_NINSTV], l[128], r[128];
    const fd_inctx x = { 44100.0f, 120.0f, 0, v, { 0, 0 }, 0, 0, 0, 0, 0 };
    const fd_noteon q = { 50, 100, 0, 0, 0, 0, 0 };
    uint32_t h = 2166136261u;
    int b, i;
    memset(&z, 0, sizeof z), memset(v, 0, sizeof v);
    ev_preset(k, v, 0);
    ev_on(&z, &x, &q);
    for (b = 0; b < 517; b++) {
        if (b == 345)
            ev_off(&z, &x, 50);
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        ev_run(&z, &x, l, r, 128);
        for (i = 0; i < 128; i++) {
            union { float f; uint32_t u; } a = { l[i] }, c = { r[i] };
            h = (h ^ a.u) * 16777619u, h = (h ^ c.u) * 16777619u;
        }
    }
    return h;
}

/* ------------------------------------------------------------------ for the pictures */
int ev_view(int t, float *out)
{
    const evil_t *z;
    const ev_voice *nv = 0;
    const float *b;
    int k, i;
    t &= FD_NT - 1;
    z = ES[t];
    memset(out, 0, sizeof(float) * EV_VIEW);
    if (P.t[t].type != TY_SYNTH || P.t[t].engine != EN_EVIL)
        return 0;
    b = P.t[t].synth;
    if (z)
        for (k = 0; k < EV_NV; k++)
            if (z->v[k].on && (!nv || z->v[k].age > nv->age))
                nv = &z->v[k];
    out[0] = nv != 0, out[1] = z ? (float)z->dframes : 0, out[2] = z ? (float)z->notes : 0;
    out[3] = (float)ival(b, EV_CLOCK, 0, EVC_N - 1), out[4] = nv ? (float)nv->pitch : -1, out[5] = nv && nv->gate;
    out[6] = z ? z->peak : 0;
    for (k = 0; k < 3; k++) {                            /* each modulator's frames, from the start of the window that holds now */
        float *o = out + EVV_HEAD + k * EVV_MODN;
        const int tr = ival(b, EV_PAL(k, EVP_TRIG), 0, EVG_N - 1), mult = 1 << (int)out[3];
        const double fps = fps_of(ival(b, EV_PAL(k, EVP_SPEED), 0, EVS_N - 1), mult, z ? z->bpm : 0);
        const uint32_t now = !z ? 0 : tr == EVG_FREE ? z->dframes : nv ? nv->frames : 0;
        const uint32_t w0 = now - now % EVV_FR;
        o[0] = (tr == EVG_FREE && z) || nv ? (float)(now % EVV_FR) : -1;
        o[1] = (float)ev_to_pitch(ival(b, EV_PAL(k, EVP_TO), 0, EVT_N - 1)), o[2] = (float)fps;
        o[3] = (float)ival(b, EV_PAL(k, EVP_WAVE), 0, EVW_N - 1);
        for (i = 0; i < EVV_FR; i++) {
            const uint32_t f = w0 + (uint32_t)i;
            const double st = tr == EVG_FREE ? (z ? z->fsteps[k] : 0) + ((double)f - (double)now) / fps : (double)f / fps;
            const float raw = tr == EVG_HOLD && nv ? nv->hold[k] : ev_shape_at(b, P.t[t].sblob, k, st, tr == EVG_ONCE, tr == EVG_FREE ? 0x51D + (uint32_t)k : 7u);
            const float y = pal_final(b, k, raw, (float)f / (50.0f * (float)mult));
            o[4 + i] = o[1] > 0 ? y : y < -1 ? -1 : y > 1 ? 1 : y;
        }
    }
    if (nv)
        for (i = 0; i < EVV_NREG; i++)
            out[EVV_REGS + i] = nv->chip.reg[i], out[EVV_REGS + EVV_NREG + i] = nv->rage[i];
    else
        for (i = 0; i < EVV_NREG; i++)
            out[EVV_REGS + EVV_NREG + i] = 255;
    if (z)
        for (i = 0; i < EVV_WAVE; i++)
            out[EVV_WAV + i] = z->wav[(z->wp - EVV_WAVE + (uint32_t)i) & (2 * EVV_WAVE - 1)];
    {   /* the room's numbers: the clocks, then the newest keys, newest first, in frames before now */
        float *r = out + EVV_RUN;
        const int64_t tk = q_song_tick();
        const double now = z ? clock_of(z) : 0;
        uint32_t k2, n = 0;
        r[0] = (float)now, r[1] = 50.0f * (float)(1 << (int)out[3]);
        if (tk >= 0) {
            const double bt = (double)tk / (FD_STEP * 4.0);
            r[2] = (float)floor(bt), r[3] = (float)(bt - floor(bt));
        } else
            r[2] = -1, r[3] = 0;
        r[4] = 60.0f / (P.bpm > 1 ? P.bpm : 120) * r[1];
        for (k2 = 0; z && k2 < EVV_NN && k2 < z->nlog; k2++) {
            const uint32_t j = (z->nlog - 1 - k2) % EVV_NN;
            float *o = out + EVV_NOTES + 3 * n++;
            o[0] = z->log[j].pitch, o[1] = (float)(now - z->log[j].s), o[2] = z->log[j].e < 0 ? -1 : (float)(now - z->log[j].e);
        }
        r[5] = (float)n;
    }
    ev_room(out, out + EVV_ROOM);
    return nv != 0;
}

/* ------------------------------------------------------------------ the room under the machine (docs/DEVICES-PLAN.md 7.3)
 * Worked out from the view's numbers alone, so the page and the Move draw the same room. After EvilGenius's own room (the
 * owner's, MPL-2.0: evilgenius/core/ui/ui_room.c, rm_agent) with the keys played in place of a page's steps: the girder is
 * a bar at the tempo (the bar Play is in; stopped, bars of the frame clock), and a key is a platform from where it began to
 * where it was let go, as high as its pitch among the notes lately played. The agent is where now is: on the newest note
 * for as long as it is held, running; let go, he somersaults towards the next, the higher the longer the gap before this
 * note was (the gap he expects), and lands on the girder if nothing comes. Nothing for half a bar more, he runs on to the
 * lift at the right and waits there, looking over his shoulder now and then. A bolt from under the computer on each new
 * note lands where he was at the note before (as ui_idle.c's, behind him): where notes come that fast he is still there,
 * and it catches him. */
typedef struct { float top, s, e, o[3]; int held, no; } ev_grp;
#define RM_LAND 0.1f            /* seconds of landing on a note, from where the leap had him */
#define RM_BOLT 0.24f           /* seconds a bolt is lit (ui_idle.c's BOLT_ON) */
#define RM_CATCH 0.06f          /* how near along the girder a bolt catches him */
static float rm_wrap(float x) { return x - floorf(x); }
static float rm_gap(const ev_grp *g, int ng, int k, float fpb)   /* frames from group k's end to the next note, as the gap before it says: a sixteenth .. two bars */
{
    const float e = k + 1 < ng ? g[k + 1].s - g[k].s - (g[k].s - g[k].e) : fpb;
    return e < fpb / 4 ? fpb / 4 : e > 8 * fpb ? 8 * fpb : e;
}
/* group k's leap, el frames after it was let go from height h: the height under him, his arc in his own heights (rm_agent's
 * J: 4 dots and 3 a sixteenth, at most 15, of a 16-dot agent), how far through it; 1 while he somersaults */
static int rm_leap(const ev_grp *g, int ng, int k, float el, float fpb, float h, float *base, float *arc, float *u)
{
    const float E = rm_gap(g, ng, k, fpb), st = E / (fpb / 4), J = 4 + 3 * st > 15 ? 15 : 4 + 3 * st;
    *u = el / E;
    if (*u >= 1) {
        *base = 0, *arc = 0;
        return 0;
    }
    *base = h * (1 - *u), *arc = J / 16 * 4 * *u * (1 - *u);
    return st >= 0.9f && *u > 0.2f && *u < 0.8f;
}
void ev_room(const float *v, float *r)
{
    static const int RUN[4] = { EVR_RUN1, EVR_RUN2, EVR_RUN3, EVR_RUN2 };
    const float *R = v + EVV_RUN, *N = v + EVV_NOTES;
    const float clk = R[0], fps = R[1] > 0 ? R[1] : 50, fpb = R[4] > 0 ? R[4] : fps / 2, bar = 4 * fpb;
    const float now = (R[2] >= 0 ? (fmodf(R[2], 4) + R[3]) * fpb : fmodf(clk, bar)) / bar;
    const int nn = clampi((int)R[5], 0, EVV_NN), run = RUN[(int)(clk / fps * 10) & 3];
    ev_grp g[EVV_NN];
    float lo = 1e9f, hi = -1e9f, span, low;
    int ng = 0, i, j;
    memset(r, 0, sizeof(float) * (EVR_HEAD + EVR_NP * EVR_PLAT));
    for (i = 0; i < nn; i++) {                           /* the keys in groups: those begun together (a chord) are one */
        const float p = N[3 * i], s = N[3 * i + 1], e = N[3 * i + 2];
        ev_grp *c = &g[ng - (ng > 0)];
        lo = p < lo ? p : lo, hi = p > hi ? p : hi;
        if (ng && fabsf(s - c->s) <= 0.03f * fps) {
            if (c->no < 3)
                c->o[c->no++] = p < c->top ? p : c->top;
            c->top = p > c->top ? p : c->top;
        } else {
            c = &g[ng++];
            c->top = p, c->s = s, c->e = 1e9f, c->held = 0, c->no = 0;
        }
        if (e < 0)
            c->held = 1, c->e = 0;
        else if (!c->held && e < c->e)
            c->e = e;
    }
    span = hi - lo < 12 ? 12 : hi - lo, low = (lo + hi - span) / 2;
#define RM_H(p) (0.2f + 0.8f * ((p) - low) / span)     /* (0 is the girder itself: the lowest note stands a little above it) */
    r[0] = 1, r[3] = EVR_STAND, r[4] = fmodf(clk / fps, 5) < 4, r[6] = -1;
    if (ng) {
        const ev_grp *a = &g[0];
        float x = now, base, arc = 0, u = 0;
        int pose = run, lift = 0, flip;
        if (a->held)
            base = RM_H(a->top);
        else if ((flip = rm_leap(g, ng, 0, a->e, fpb, RM_H(a->top), &base, &arc, &u)) || u < 1)
            pose = flip ? EVR_FLIP : u < 0.5f ? EVR_RUN1 : EVR_RUN3;
        else {                                           /* on the girder; then on to the lift */
            const float idle = a->e - rm_gap(g, ng, 0, fpb) - bar / 2;
            if (idle > 0 && (x = rm_wrap(now - idle / bar) + idle / bar) >= 1)
                x = 1, pose = EVR_STAND, lift = 1;
        }
        if (a->s < RM_LAND * fps && !lift) {             /* landing: from where the leap before had him, with a hop */
            const float f = a->s / (RM_LAND * fps);
            float pb = 0, pa = 0, pu;
            if (ng > 1) {
                if (g[1].held || g[1].e >= a->s)
                    pb = RM_H(g[1].top);
                else
                    rm_leap(g, ng, 1, a->s - g[1].e, fpb, RM_H(g[1].top), &pb, &pa, &pu);
            }
            base = pb + (base - pb) * f, arc = pa * (1 - f) + arc * f + 0.25f * sinf(3.14159265f * f);
        }
        r[0] = x, r[1] = base, r[2] = arc, r[3] = (float)pose, r[4] = lift ? r[4] : 0;
        if (a->s < RM_BOLT * fps) {                      /* a new note's bolt, where he was at the note before */
            r[6] = a->s / fps;
            r[7] = ng > 1 ? rm_wrap(now - g[1].s / bar) : rm_wrap(now - a->s / bar - 0.12f);
            r[5] = fabsf(r[7] - x) < RM_CATCH;
        }
    }
    for (i = 0, j = 0; i < ng && j < EVR_NP; i++) {      /* the platforms in this bar */
        const float x0 = now - g[i].s / bar, x1 = now - g[i].e / bar;
        float *q = r + EVR_HEAD + j * EVR_PLAT;
        int k;
        if (x1 <= 0)
            continue;
        q[0] = x0 < 0 ? 0 : x0, q[1] = x1, q[2] = RM_H(g[i].top), q[3] = (float)g[i].held;
        for (k = 0; k < 3; k++)
            q[4 + k] = k < g[i].no ? RM_H(g[i].o[k]) : -1;
        j++;
    }
    r[8] = (float)j;
#undef RM_H
}

/* ------------------------------------------------------------------ presets
 * The firmware's own sounds (EvilGenius 0.1.2, quad_voice.c), all of them but its words: their values written as the
 * firmware writes them, over its defaults, and read across into this device's (fw_to). An LFO there is a PAL
 * modulator here; its smooth shapes now step on the frame. What the firmware has and this device does not (DRIVE and
 * CRUSH, which are effects here; PAN; the modulation slots but the filter envelope's onto the cutoff) is left out. */
enum {                                                   /* the firmware's value ids (quad_voice.h), its order */
    Q_W1, Q_C1, Q_F1, Q_PW1, Q_M1, Q_W2, Q_C2, Q_F2, Q_PW2, Q_M2, Q_W3, Q_C3, Q_F3, Q_PW3, Q_M3, Q_DETUNE,
    Q_EATK, Q_EDEC, Q_ESUS, Q_EREL, Q_E2A, Q_E2D, Q_E2S, Q_E2R, Q_E2LINK, Q_E3A, Q_E3D, Q_E3S, Q_E3R, Q_E3LINK, Q_HR,
    Q_FREQ, Q_RESO, Q_FTYPE, Q_FROUTE, Q_FDEPTH, Q_FKTRK, Q_FATK, Q_FDEC, Q_FSUS, Q_FREL, Q_CHIP,
    Q_LEVEL, Q_VEL, Q_DRIVE, Q_DRPRE, Q_BITS, Q_SRR, Q_CRPOST, Q_PORT, Q_PTIM, Q_PSLOPE,
    Q_WORD, Q_ROOT, Q_VSTART, Q_VEND, Q_VLOOP, Q_DBITS, Q_DHOLD, Q_DBOOST, Q_DLVL,
    Q_LFO0, Q_MOD0 = Q_LFO0 + 3 * 8, Q_VMODE = Q_MOD0 + 3 * 8, Q_UNI, Q_UDET, Q_USPR, Q_VPRIO, Q_NP };
enum { QL_SPEED, QL_MULT, QL_FADE, QL_DEST, QL_WAVE, QL_PHASE, QL_TRIG, QL_DEPTH };
enum { QM_SRC, QM_DST, QM_DEPTH };
enum { MS_OFF, MS_VEL, MS_KEY, MS_MW, MS_AT, MS_PB, MS_BR, MS_RAND, MS_FENV };
enum { PORT_OFF, PORT_ON, PORT_LEGATO };
enum { QF_OFF, QF_LP, QF_BP, QF_HP, QF_NOTCH, QF_LPBP, QF_BPHP, QF_ALL };
enum { SW_OFF, SW_TRI, SW_SAW, SW_PUL, SW_NOI, SW_TS, SW_PT, SW_PS, SW_PTS };
enum { LW_TRI, LW_SINE, LW_SAW, LW_SQR, LW_SH, LW_EXP, LW_RAMP, LW_ARP0, LW_AOCT = LW_ARP0, LW_A5TH, LW_AMAJ, LW_AMIN,
       LW_ASUS, LW_ADOM7, LW_AMIN7, LW_AMAJ7, LW_ADIM };
enum { LT_FREE, LT_TRIG, LT_HOLD, LT_ONE, LT_HALF };
enum { D_OFF, D_PITCH, D_CUT, D_RES, D_PW1, D_PW2, D_PW3, D_PWALL, D_P1, D_P2, D_P3, D_LEVEL, D_PAN, D_DRIVE, D_BITS,
       D_SRR, D_FENV, D_WPOS, D_VOXP, D_DETUNE };
#define Q_LFO(k, f) (Q_LFO0 + (k) * 8 + (f))
#define Q_MOD(k, f) (Q_MOD0 + (k) * 3 + (f))
#define LF(k, f) Q_LFO(k, QL_##f)
typedef struct { uint8_t id; int16_t v; } fw_kv;
static const fw_kv P_SAWLEAD[] = {{Q_FTYPE, QF_LP}, {Q_FREQ, 1100}, {Q_RESO, 6}, {Q_W2, SW_SAW},
                                 {Q_F2, 70}, {Q_EDEC, 9}, {Q_ESUS, 10}, {Q_EREL, 6},
                                 {Q_LFO(0, QL_DEST), D_PITCH}, {Q_LFO(0, QL_SPEED), 72}, {Q_LFO(0, QL_DEPTH), 66}, {Q_LFO(0, QL_FADE), 40},
                                 {Q_LFO(0, QL_TRIG), LT_TRIG}};
static const fw_kv P_PWMBASS[] = {{Q_W1, SW_PUL}, {Q_PW1, 40}, {Q_FTYPE, QF_LP}, {Q_FREQ, 500},
                                 {Q_RESO, 10}, {Q_FDEPTH, 100}, {Q_FDEC, 30}, {Q_EDEC, 8},
                                 {Q_ESUS, 6}, {Q_EREL, 4}, {Q_LFO(0, QL_DEST), D_PW1}, {Q_LFO(0, QL_SPEED), 45},
                                 {Q_LFO(0, QL_DEPTH), 84}};
static const fw_kv P_SYNC[] = {{Q_W1, SW_SAW}, {Q_C1, 12}, {Q_M1, 1}, {Q_W3, SW_OFF},
                              {Q_EDEC, 10}, {Q_ESUS, 11}, {Q_EREL, 8}, {Q_LFO(0, QL_DEST), D_P1},
                              {Q_LFO(0, QL_WAVE), LW_RAMP}, {Q_LFO(0, QL_TRIG), LT_ONE}, {Q_LFO(0, QL_SPEED), 40}, {Q_LFO(0, QL_DEPTH), 100}};
static const fw_kv P_BELL[] = {{Q_W1, SW_TRI}, {Q_M1, 2}, {Q_C3, 19}, {Q_EDEC, 10}, {Q_ESUS, 0},
                              {Q_EREL, 10}};
static const fw_kv P_PAD[] = {{Q_W2, SW_SAW}, {Q_F2, 72}, {Q_DETUNE, 30}, {Q_FTYPE, QF_LP},
                             {Q_FREQ, 300}, {Q_RESO, 13}, {Q_EATK, 10}, {Q_EDEC, 8}, {Q_ESUS, 12},
                             {Q_EREL, 10}, {Q_LFO(0, QL_DEST), D_CUT}, {Q_LFO(0, QL_SPEED), 30}, {Q_LFO(0, QL_DEPTH), 80}};
static const fw_kv P_ORGAN[] = {{Q_W1, SW_PS}, {Q_W2, SW_TRI}, {Q_C2, 12}, {Q_EDEC, 0},
                               {Q_ESUS, 15}, {Q_EREL, 4}};
static const fw_kv P_BPSWEEP[] = {{Q_FTYPE, QF_BP}, {Q_RESO, 15}, {Q_FREQ, 300}, {Q_FDEPTH, 114},
                                 {Q_FATK, 60}, {Q_FDEC, 80}, {Q_FSUS, 0}, {Q_EDEC, 9}, {Q_ESUS, 9}};
static const fw_kv P_ZAP[] = {{Q_W1, SW_PUL}, {Q_PW1, 30}, {Q_EDEC, 9}, {Q_ESUS, 0}, {Q_EREL, 8},
                             {Q_LFO(0, QL_DEST), D_PITCH}, {Q_LFO(0, QL_WAVE), LW_EXP}, {Q_LFO(0, QL_TRIG), LT_ONE},
                             {Q_LFO(0, QL_SPEED), 66}, {Q_LFO(0, QL_DEPTH), 127}};
static const fw_kv P_BUZZ[] = {{Q_W2, SW_PUL}, {Q_C2, -12}, {Q_PW2, 30}, {Q_FTYPE, QF_LP},
                              {Q_FREQ, 400}, {Q_RESO, 8}, {Q_FDEPTH, 110}, {Q_FDEC, 24},
                              {Q_EDEC, 7}, {Q_ESUS, 8}, {Q_EREL, 3}};
static const fw_kv P_CHOIR[] = {{Q_W1, SW_TRI}, {Q_W2, SW_TRI}, {Q_W3, SW_TRI}, {Q_C3, 12},
                               {Q_DETUNE, 60}, {Q_EATK, 8}, {Q_ESUS, 13}, {Q_EREL, 9},
                               {Q_LFO(0, QL_DEST), D_PITCH}, {Q_LFO(0, QL_SPEED), 66}, {Q_LFO(0, QL_DEPTH), 66}};
static const fw_kv P_WOBBLE[] = {{Q_W2, SW_SAW}, {Q_C2, -12}, {Q_FTYPE, QF_LP}, {Q_FREQ, 350},
                                {Q_RESO, 12}, {Q_ESUS, 14}, {Q_LFO(0, QL_DEST), D_CUT}, {Q_LFO(0, QL_MULT), 3},
                                {Q_LFO(0, QL_DEPTH), 110}, {Q_LFO(0, QL_TRIG), LT_TRIG}, {Q_LEVEL, 85}};
static const fw_kv P_WIND[] = {{Q_W1, SW_NOI}, {Q_FTYPE, QF_BP}, {Q_FREQ, 600}, {Q_RESO, 14},
                              {Q_EATK, 9}, {Q_ESUS, 14}, {Q_EREL, 11}, {Q_LFO(0, QL_DEST), D_CUT},
                              {Q_LFO(0, QL_SPEED), 25}, {Q_LFO(0, QL_DEPTH), 110}};
/* ---- 0.2: the second set. Written with these (an oscillator's wave and coarse; the three envelopes, 2 and 3 with
 * their LINK off: an oscillator's own level and length; the filter and its envelope; an LFO by SPEED or by MULT; a
 * modulation slot). An ARP wave's SPEED 127 is a note a PAL frame, 119 two, 111 three; its DEPTH 65 the chord up, 63
 * down, +-30 two octaves, +-50 three */
#define OSC(n, w, c) {Q_W1 + 5 * ((n) - 1), SW_##w}, {Q_C1 + 5 * ((n) - 1), c}
#define AMP(a, d, s_, r) {Q_EATK, a}, {Q_EDEC, d}, {Q_ESUS, s_}, {Q_EREL, r}
#define EN2(a, d, s_, r) {Q_E2LINK, 0}, {Q_E2A, a}, {Q_E2D, d}, {Q_E2S, s_}, {Q_E2R, r}
#define EN3(a, d, s_, r) {Q_E3LINK, 0}, {Q_E3A, a}, {Q_E3D, d}, {Q_E3S, s_}, {Q_E3R, r}
#define FLT(t, f, r) {Q_FTYPE, QF_##t}, {Q_FREQ, f}, {Q_RESO, r}
#define FEN(a, d, s_, r) {Q_FATK, a}, {Q_FDEC, d}, {Q_FSUS, s_}, {Q_FREL, r}
#define LFO(k, dst, wav, trg, spd, dep)                                                                               \
    {LF(k, DEST), D_##dst}, {LF(k, WAVE), LW_##wav}, {LF(k, TRIG), LT_##trg}, {LF(k, SPEED), spd},           \
        {LF(k, DEPTH), dep}
#define LFM(k, dst, wav, trg, mul, dep)                                                                               \
    {LF(k, DEST), D_##dst}, {LF(k, WAVE), LW_##wav}, {LF(k, TRIG), LT_##trg}, {LF(k, MULT), mul},            \
        {LF(k, DEPTH), dep}
#define MOD(k, src, dst, dep)                                                                                         \
    {Q_MOD(k, QM_SRC), MS_##src}, {Q_MOD(k, QM_DST), D_##dst}, {Q_MOD(k, QM_DEPTH), dep}
#define VIB(k) LFO(k, PITCH, SINE, TRIG, 86, 65), {LF(k, FADE), 6}   /* a vibrato that comes in */
/* BASS */
static const fw_kv N_BUNKER[] = {{Q_W1, SW_PUL}, {Q_PW1, 50}, LFO(0, PW1, TRI, FREE, 52, 76), FLT(LP, 640, 8),
                                MOD(0, FENV, CUT, 28), FEN(0, 26, 0, 20), AMP(0, 8, 7, 3), {Q_LEVEL, 110}};
static const fw_kv N_ACID[] = {FLT(LP, 560, 15), MOD(0, FENV, CUT, 36), MOD(1, VEL, CUT, 24), FEN(0, 22, 0, 16),
                              AMP(0, 9, 9, 2), {Q_VMODE, 1}, {Q_PORT, PORT_LEGATO}, {Q_PTIM, 30}};
static const fw_kv N_TRISUB[] = {OSC(1, TRI, 0), OSC(2, SAW, 0), EN2(0, 5, 0, 0), FLT(LP, 700, 2), {Q_FROUTE, 2},
                                AMP(0, 8, 13, 4), {Q_LEVEL, 115}};
static const fw_kv N_OCTRUN[] = {{Q_W1, SW_PUL}, {Q_PW1, 34}, LFM(0, PITCH, AOCT, TRIG, 2, 65),
                                FLT(LP, 760, 6), MOD(0, FENV, CUT, 20), FEN(0, 30, 20, 20), AMP(0, 8, 10, 3)};
static const fw_kv N_RUBBER[] = {{Q_CHIP, 1}, {Q_W1, SW_PS}, {Q_PW1, 70}, FLT(LP, 90, 11),
                                MOD(0, FENV, CUT, 22), FEN(0, 18, 0, 14), AMP(0, 7, 8, 3), {Q_LEVEL, 120}};
static const fw_kv N_SYNCBASS[] = {OSC(1, SAW, 7), {Q_M1, 1}, LFO(0, P1, EXP, ONE, 70, 96), FLT(LP, 900, 4),
                                  AMP(0, 8, 9, 3), {Q_LEVEL, 127}};
static const fw_kv N_TRIPLE[] = {OSC(2, SAW, 0), OSC(3, SAW, -12), {Q_DETUNE, 46}, FLT(LP, 720, 5),
                                MOD(0, FENV, CUT, 18), FEN(0, 34, 30, 24), AMP(0, 9, 11, 4), {Q_LEVEL, 75}};
static const fw_kv N_DIRTY[] = {{Q_W1, SW_PUL}, {Q_PW1, 50}, OSC(2, PUL, -12), {Q_PW2, 20},
                               {Q_DRIVE, 70}, {Q_BITS, 30}, FLT(LP, 820, 10), MOD(0, FENV, CUT, 24),
                               FEN(0, 24, 10, 16), AMP(0, 7, 9, 2), {Q_LEVEL, 75}};
static const fw_kv N_FIFTH[] = {LFO(0, PITCH, A5TH, TRIG, 127, 65), {Q_DRIVE, 40}, FLT(LP, 800, 6),
                               AMP(0, 8, 10, 3), {Q_LEVEL, 120}};
/* LEAD */
static const fw_kv N_HERO[] = {{Q_W1, SW_PUL}, {Q_PW1, 40}, LFO(0, PW1, TRI, FREE, 58, 80), VIB(1),
                              AMP(0, 7, 11, 5)};
static const fw_kv N_GLIDE[] = {OSC(2, SAW, 0), {Q_DETUNE, 24}, FLT(LP, 1250, 5), {Q_VMODE, 1},
                               {Q_PORT, PORT_ON}, {Q_PTIM, 45}, VIB(0), AMP(0, 8, 12, 4), {Q_LEVEL, 90}};
static const fw_kv N_SCREAM[] = {OSC(1, SAW, 12), {Q_M1, 1}, LFO(0, P1, TRI, FREE, 38, 88), MOD(0, MW, P1, 60),
                                AMP(0, 8, 12, 6), {Q_LEVEL, 115}};
static const fw_kv N_RINGSOLO[] = {{Q_W1, SW_TRI}, {Q_M1, 2}, {Q_C3, 7}, OSC(2, PUL, 0), {Q_PW2, 30},
                                  EN2(0, 8, 7, 5), VIB(0), AMP(0, 8, 13, 5)};
static const fw_kv N_FLUTE[] = {{Q_W1, SW_TRI}, OSC(2, NOI, 24), EN2(0, 3, 0, 0), VIB(0), AMP(3, 8, 12, 5),
                               {Q_LEVEL, 115}};
static const fw_kv N_BRASS[] = {{Q_CHIP, 1}, OSC(2, SAW, 0), {Q_DETUNE, 14}, FLT(LP, 60, 3),
                               MOD(0, FENV, CUT, 40), FEN(34, 50, 70, 30), AMP(2, 8, 12, 5), {Q_LEVEL, 90}};
static const fw_kv N_POWER5[] = {OSC(2, SAW, 7), OSC(3, PUL, -12), {Q_PW3, 40}, {Q_DETUNE, 10},
                                FLT(LP, 1150, 4), {Q_DRIVE, 30}, AMP(0, 8, 12, 5), {Q_LEVEL, 70}};
static const fw_kv N_SQUELCH[] = {{Q_W1, SW_PUL}, MOD(0, FENV, PW1, -55), FEN(0, 36, 0, 30), VIB(0),
                                 AMP(0, 8, 12, 5)};
static const fw_kv N_MAJ50[] = {{Q_W1, SW_PUL}, {Q_PW1, 48}, LFO(0, PITCH, AMAJ, TRIG, 127, 65),
                               LFO(1, PW1, TRI, FREE, 50, 76), AMP(0, 8, 11, 5)};
static const fw_kv N_MIN50[] = {{Q_W1, SW_PUL}, {Q_PW1, 30}, LFO(0, PITCH, AMIN, TRIG, 127, 65),
                               LFO(1, PW1, TRI, FREE, 44, 74), AMP(0, 8, 11, 5)};
static const fw_kv N_DUET[] = {{Q_W1, SW_TRI}, OSC(2, PUL, 12), {Q_PW2, 28}, LFM(0, P2, AMAJ, TRIG, 2, 65),
                              EN2(0, 8, 9, 5), AMP(0, 8, 12, 5)};
/* KEYS, PLUCK */
static const fw_kv N_CLAVI[] = {{Q_W1, SW_PUL}, {Q_PW1, 10}, FLT(LP, 900, 6), MOD(0, FENV, CUT, 40),
                               MOD(1, VEL, CUT, 20), FEN(0, 24, 0, 18), AMP(0, 7, 0, 4), {Q_LEVEL, 120}};
static const fw_kv N_MARIMBA[] = {{Q_W1, SW_TRI}, OSC(2, TRI, 24), EN2(0, 2, 0, 1), AMP(0, 6, 0, 6),
                                 {Q_VEL, 90}, {Q_LEVEL, 120}};
static const fw_kv N_HARPSI[] = {{Q_W1, SW_PUL}, {Q_PW1, 8}, OSC(2, SAW, 12), EN2(0, 7, 0, 5),
                                AMP(0, 9, 0, 6), {Q_LEVEL, 95}};
static const fw_kv N_EPIANO[] = {{Q_W1, SW_TRI}, OSC(2, PUL, 0), {Q_PW2, 24}, EN2(0, 7, 2, 6),
                                {Q_DETUNE, 12}, LFO(0, PAN, SINE, FREE, 62, 84), AMP(0, 10, 3, 7), {Q_VEL, 100},
                                {Q_LEVEL, 110}};
static const fw_kv N_FPLUCK[] = {OSC(2, PUL, 0), {Q_PW2, 50}, {Q_DETUNE, 18}, FLT(LP, 480, 10),
                                MOD(0, FENV, CUT, 55), FEN(0, 22, 0, 22), AMP(0, 8, 0, 7), {Q_LEVEL, 85}};
static const fw_kv N_CHIME[] = {OSC(1, TRI, 12), {Q_M1, 2}, {Q_C3, 26}, OSC(2, TRI, 24), EN2(0, 5, 0, 5),
                               AMP(0, 10, 0, 10), {Q_LEVEL, 115}};
static const fw_kv N_MBOX[] = {OSC(1, TRI, 12), OSC(2, TRI, 31), EN2(0, 4, 0, 3), AMP(0, 8, 0, 8), {Q_VEL, 100},
                              {Q_LEVEL, 120}};
static const fw_kv N_SYNCPL[] = {OSC(1, PUL, 5), {Q_PW1, 40}, {Q_M1, 1}, LFO(0, P1, EXP, ONE, 74, 104),
                                AMP(0, 7, 0, 6)};
static const fw_kv N_LADDER[] = {{Q_W1, SW_PUL}, {Q_PW1, 30}, LFM(0, PITCH, AOCT, TRIG, 1, 114),
                                FLT(LP, 1300, 6), AMP(0, 9, 0, 8)};
static const fw_kv N_CASCADE[] = {OSC(2, PUL, 12), {Q_PW2, 30}, EN2(0, 6, 0, 4), LFM(0, PITCH, AMIN7, TRIG, 2, 34),
                                 FLT(LP, 1100, 7), MOD(0, FENV, CUT, 25), FEN(0, 45, 20, 30), AMP(0, 10, 6, 8), {Q_LEVEL, 85}};
static const fw_kv N_DOM7[] = {OSC(2, SAW, 0), {Q_DETUNE, 20}, LFO(0, PITCH, ADOM7, TRIG, 127, 65),
                              FLT(LP, 1000, 8), MOD(0, FENV, CUT, 35), FEN(0, 30, 0, 20), AMP(0, 7, 0, 6), {Q_LEVEL, 90}};
/* PAD */
static const fw_kv N_STRINGS[] = {{Q_W1, SW_PUL}, {Q_PW1, 40}, OSC(2, PUL, 0), {Q_PW2, 70},
                                 OSC(3, PUL, 12), {Q_PW3, 30}, {Q_DETUNE, 40}, LFO(0, PWALL, TRI, FREE, 48, 78),
                                 LFO(1, PW2, SINE, FREE, 37, 74), FLT(LP, 1350, 2), AMP(9, 8, 13, 10),
                                 {Q_LEVEL, 55}};
static const fw_kv N_CATHEDRAL[] = {{Q_W1, SW_TRI}, OSC(2, SAW, -12), OSC(3, PUL, 12), {Q_DETUNE, 20},
                                   EN2(10, 8, 10, 10), FLT(LP, 1000, 4), LFO(0, CUT, SINE, FREE, 28, 72),
                                   AMP(10, 8, 14, 11), {Q_LEVEL, 75}};
static const fw_kv N_GLASSPAD[] = {{Q_W1, SW_TRI}, {Q_M1, 2}, {Q_C3, 12}, OSC(2, TRI, 0), {Q_F2, 70},
                                  LFO(0, P3, SINE, FREE, 25, 65), AMP(9, 8, 13, 11)};
static const fw_kv N_NOTCH[] = {OSC(2, SAW, 0), OSC(3, SAW, 0), {Q_DETUNE, 60}, FLT(NOTCH, 1000, 8),
                               LFO(0, CUT, TRI, FREE, 24, 90), AMP(8, 8, 13, 10), {Q_LEVEL, 75}};
static const fw_kv N_HOLLOW[] = {{Q_W1, SW_PUL}, OSC(2, TRI, -12), OSC(3, PUL, 0), {Q_PW3, 56},
                                {Q_DETUNE, 25}, FLT(BP, 1100, 3), {Q_FROUTE, 5}, LFO(0, PAN, SINE, FREE, 40, 90),
                                AMP(9, 8, 13, 10), {Q_LEVEL, 90}};
static const fw_kv N_DARK[] = {OSC(1, SAW, -12), OSC(2, SAW, -12), OSC(3, PUL, -24), {Q_PW3, 50},
                              {Q_DETUNE, 35}, FLT(LP, 420, 11), MOD(0, FENV, CUT, 40), FEN(100, 90, 60, 70),
                              AMP(11, 8, 14, 11), {Q_LEVEL, 75}};
static const fw_kv N_SHIMMER[] = {OSC(1, TRI, 12), OSC(2, PUL, 0), {Q_PW2, 40}, LFO(0, P1, ASUS, FREE, 111, 94),
                                 LFO(1, PW2, TRI, FREE, 45, 78), AMP(9, 8, 13, 10), {Q_LEVEL, 85}};
static const fw_kv N_DREAM[] = {{Q_W1, SW_TRI}, OSC(2, TRI, 12), EN2(8, 8, 8, 10),
                               LFM(0, PITCH, AMAJ7, FREE, 2, 65), AMP(6, 9, 12, 10), {Q_LEVEL, 110}};
/* DRUMS (made to be played at C4) */
static const fw_kv N_SQKICK[] = {OSC(1, PUL, -24), LFO(0, PITCH, EXP, ONE, 76, 112), OSC(2, NOI, 12), EN2(0, 1, 0, 0),
                                AMP(0, 7, 0, 5), {Q_LEVEL, 120}, {Q_HR, 3}};
static const fw_kv N_TRITOM[] = {OSC(1, TRI, -12), LFO(0, PITCH, EXP, ONE, 70, 84), OSC(2, NOI, 0), EN2(0, 2, 0, 1),
                                AMP(0, 8, 0, 7), {Q_LEVEL, 127}, {Q_HR, 3}};
static const fw_kv N_SYNTOM[] = {OSC(1, PUL, -12), LFO(0, PITCH, EXP, ONE, 62, 100), LFO(1, PW1, RAMP, ONE, 62, 90),
                                AMP(0, 8, 0, 8), {Q_HR, 3}};
static const fw_kv N_PSNARE[] = {OSC(1, NOI, 18), OSC(2, PUL, -5), EN2(0, 4, 0, 3), LFO(0, P2, EXP, ONE, 80, 96),
                                FLT(HP, 600, 0), {Q_FROUTE, 1}, AMP(0, 6, 0, 6), {Q_LEVEL, 115}, {Q_HR, 3}};
static const fw_kv N_RIM[] = {OSC(1, TRI, 19), {Q_M1, 2}, {Q_C3, 24}, {Q_F3, 100}, OSC(2, PUL, 12),
                             EN2(0, 1, 0, 1), AMP(0, 3, 0, 3), {Q_LEVEL, 127}, {Q_HR, 3}};
static const fw_kv N_COWBELL[] = {OSC(1, PUL, 14), OSC(2, PUL, 20), {Q_F2, 80}, FLT(BP, 1050, 6), AMP(0, 6, 0, 6),
                                 {Q_LEVEL, 115}, {Q_HR, 3}};
static const fw_kv N_MHAT[] = {OSC(1, TRI, 29), {Q_M1, 2}, {Q_C3, 22}, {Q_F3, 100}, OSC(2, NOI, 24),
                              EN2(0, 2, 0, 2), FLT(HP, 1700, 4), AMP(0, 3, 0, 2), {Q_LEVEL, 120}, {Q_HR, 3}};
static const fw_kv N_SHAKER[] = {OSC(1, NOI, 24), FLT(HP, 1500, 3), AMP(3, 3, 0, 3), {Q_LEVEL, 110}};
static const fw_kv N_CRASH[] = {OSC(1, NOI, 24), OSC(2, TRI, 23), {Q_M2, 2}, EN2(0, 9, 0, 9), FLT(HP, 1400, 5),
                               AMP(0, 10, 0, 10), {Q_HR, 3}};
static const fw_kv N_BLIP[] = {OSC(1, PUL, 24), AMP(0, 2, 0, 1), {Q_HR, 3}, {Q_LEVEL, 120}};
/* FX */
static const fw_kv N_LASER[] = {OSC(1, PUL, 12), {Q_PW1, 30}, LFO(0, PITCH, SAW, TRIG, 104, 112), AMP(0, 8, 10, 6)};
static const fw_kv N_SIREN[] = {{Q_W1, SW_PUL}, {Q_PW1, 50}, OSC(2, PUL, 0), {Q_F2, 72},
                               LFO(0, PITCH, TRI, FREE, 52, 76), FLT(LP, 1200, 8), AMP(2, 8, 14, 6), {Q_LEVEL, 50}};
static const fw_kv N_DATABANK[] = {OSC(1, PUL, 12), LFM(0, PITCH, SH, TRIG, 1, 104), LFM(1, PW1, SH, TRIG, 2, 90),
                                  AMP(0, 8, 13, 2)};
static const fw_kv N_EXPLODE[] = {OSC(1, NOI, -6), OSC(2, NOI, 6), LFO(0, PITCH, EXP, ONE, 48, 100), FLT(LP, 500, 6),
                                 LFO(1, CUT, EXP, ONE, 44, 110), {Q_DRIVE, 60}, AMP(0, 11, 0, 11),
                                 {Q_LEVEL, 105}};
static const fw_kv N_RISER[] = {OSC(1, NOI, 12), OSC(2, SAW, 0), OSC(3, SAW, 0), {Q_DETUNE, 80}, FLT(BP, 1000, 13),
                               LFO(0, CUT, RAMP, ONE, 30, 96), LFO(1, PITCH, RAMP, ONE, 30, 96), AMP(8, 8, 15, 5), {Q_LEVEL, 85}};
static const fw_kv N_PWRDOWN[] = {OSC(2, PUL, -12), {Q_PW2, 50}, LFO(0, PITCH, SAW, ONE, 36, 124),
                                 LFO(1, SRR, RAMP, ONE, 36, 100), AMP(0, 8, 13, 6), {Q_LEVEL, 80}};
static const fw_kv N_STATIC[] = {OSC(1, NOI, 24), FLT(BP, 1300, 12), LFO(0, CUT, SH, FREE, 100, 100),
                                LFO(1, LEVEL, SH, FREE, 108, 90), AMP(0, 8, 14, 3)};
static const fw_kv N_MODEM[] = {{Q_W1, SW_PUL}, OSC(2, PUL, 7), LFM(0, P1, SH, TRIG, 1, 90),
                               LFM(1, P2, SH, TRIG, 1, 84), {Q_LFO(1, QL_PHASE), 64}, {Q_BITS, 40}, AMP(0, 8, 14, 2), {Q_LEVEL, 60}};
static const fw_kv N_PANIC[] = {OSC(1, PUL, 12), {Q_PW1, 20}, LFO(0, PITCH, ADIM, TRIG, 119, 14), AMP(0, 8, 13, 3)};
static const fw_kv N_LIFTUP[] = {OSC(1, PUL, -12), {Q_PW1, 40}, LFO(0, PITCH, A5TH, ONE, 111, 114),
                                AMP(0, 8, 12, 4)};
static const fw_kv N_LIFTDN[] = {OSC(1, PUL, -12), {Q_PW1, 40}, LFO(0, PITCH, A5TH, ONE, 111, 14),
                                AMP(0, 8, 12, 4)};
#undef LF
static const struct { const char *name; const fw_kv *kv; int n; } PRE[] = {
#define P(nm, a) { nm, a, (int)(sizeof(a) / sizeof(a[0])) }
    { "INIT", 0, 0 },
    P("SAW LEAD", P_SAWLEAD), P("PWM BASS", P_PWMBASS), P("SYNC LEAD", P_SYNC), P("RING BELL", P_BELL),
    P("RESO PAD", P_PAD), P("P+S ORGAN", P_ORGAN), P("BP SWEEP", P_BPSWEEP), P("ZAP", P_ZAP),
    P("BUZZ BASS", P_BUZZ), P("CHIP CHOIR", P_CHOIR), P("WOBBLE", P_WOBBLE), P("WIND", P_WIND),
    P("BUNKER BASS", N_BUNKER), P("ACID 6581", N_ACID), P("TRI SUB", N_TRISUB), P("OCTAVE RUN", N_OCTRUN),
    P("RUBBER 8580", N_RUBBER), P("SYNC BASS", N_SYNCBASS), P("TRIPLE SAW", N_TRIPLE), P("DIRTY PULSE", N_DIRTY),
    P("FIFTH DRIVE", N_FIFTH),
    P("HERO LEAD", N_HERO), P("GLIDE SAW", N_GLIDE), P("SCREAMER", N_SCREAM), P("RING SOLO", N_RINGSOLO),
    P("TRI FLUTE", N_FLUTE), P("BRASS 8580", N_BRASS), P("POWER FIFTH", N_POWER5), P("PW SQUELCH", N_SQUELCH),
    P("MAJOR 50HZ", N_MAJ50), P("MINOR 50HZ", N_MIN50), P("DUET ARP", N_DUET),
    P("CLAVI PULSE", N_CLAVI), P("TRI MARIMBA", N_MARIMBA), P("HARPSI", N_HARPSI), P("E PIANO", N_EPIANO),
    P("FILTER PLUCK", N_FPLUCK), P("GLASS CHIME", N_CHIME), P("MUSIC BOX", N_MBOX), P("SYNC PLUCK", N_SYNCPL),
    P("OCT LADDER", N_LADDER), P("MIN7 CASCADE", N_CASCADE), P("DOM7 STAB", N_DOM7),
    P("PWM STRINGS", N_STRINGS), P("CATHEDRAL", N_CATHEDRAL), P("GLASS PAD", N_GLASSPAD), P("NOTCH DRIFT", N_NOTCH),
    P("HOLLOW PAD", N_HOLLOW), P("DARK TOWER", N_DARK), P("SUS SHIMMER", N_SHIMMER), P("MAJ7 DREAM", N_DREAM),
    P("SQUARE KICK", N_SQKICK), P("TRI TOM", N_TRITOM), P("SYN TOM", N_SYNTOM), P("PULSE SNARE", N_PSNARE),
    P("RIMSHOT", N_RIM), P("COWBELL", N_COWBELL), P("METAL HAT", N_MHAT), P("SHAKER", N_SHAKER),
    P("CRASH", N_CRASH), P("BLIP", N_BLIP),
    P("LASER GUN", N_LASER), P("TOWER SIREN", N_SIREN), P("DATA BANK", N_DATABANK), P("EXPLOSION", N_EXPLODE),
    P("RISER", N_RISER), P("POWER DOWN", N_PWRDOWN), P("RADIO STATIC", N_STATIC), P("MODEM", N_MODEM),
    P("DIM PANIC", N_PANIC), P("LIFT UP", N_LIFTUP), P("LIFT DOWN", N_LIFTDN),
#undef P
};
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))
int ev_preset_n(void) { return NPRE; }
const char *ev_preset_name(int i) { return PRE[(i % NPRE + NPRE) % NPRE].name; }

static void fw_defaults(int16_t *p)                     /* the firmware's own defaults (quad_voice.c val()) */
{
    int k;
    memset(p, 0, sizeof(int16_t) * Q_NP);
    p[Q_W1] = SW_SAW, p[Q_F1] = p[Q_F2] = p[Q_F3] = 64, p[Q_PW1] = p[Q_PW2] = p[Q_PW3] = 64;
    p[Q_EDEC] = p[Q_E2D] = p[Q_E3D] = 8, p[Q_ESUS] = p[Q_E2S] = p[Q_E3S] = 12, p[Q_EREL] = p[Q_E2R] = p[Q_E3R] = 5;
    p[Q_E2LINK] = p[Q_E3LINK] = 1, p[Q_HR] = 2;
    p[Q_FREQ] = 1024, p[Q_FROUTE] = 15, p[Q_FDEPTH] = 64, p[Q_FDEC] = 40, p[Q_FREL] = 40;
    p[Q_LEVEL] = 100, p[Q_VEL] = 64, p[Q_PTIM] = 40, p[Q_UNI] = 1, p[Q_UDET] = 20, p[Q_USPR] = 64;
    for (k = 0; k < 3; k++)
        p[Q_LFO(k, QL_SPEED)] = 60, p[Q_LFO(k, QL_FADE)] = 64, p[Q_LFO(k, QL_DEPTH)] = 64;
}
static float bival(float x) { return clamp01(0.5f + x * 0.5f); }   /* -1..1 as a CV_BI value keeps it */
/* a step of so many quarter notes: the nearest division SPEED has */
static int speed_of_quarters(double q)
{
    static const double Q[EVS_N - EVS_FRAMES] = { 1 / 16.0, 1 / 8.0, 1 / 4.0, 1 / 2.0, 1, 2, 4 };
    int i, best = 0;
    for (i = 1; i < EVS_N - EVS_FRAMES; i++)
        if (fabs(log(q / Q[i])) < fabs(log(q / Q[best])))
            best = i;
    return EVS_FRAMES + best;
}
/* the firmware's sound read across into this device's values */
static void fw_to(const int16_t *p, float *v)
{
    static const int8_t TO[D_DETUNE + 1] = { EVT_OFF, EVT_PITCH, EVT_FREQ, EVT_RES, EVT_W1, EVT_W2, EVT_W3, EVT_WALL, EVT_P1, EVT_P2,
                                             EVT_P3, EVT_LEVEL, EVT_OFF, EVT_OFF, EVT_OFF, EVT_OFF, EVT_FENV, EVT_OFF, EVT_OFF, EVT_DETUNE };
    static const int8_t MODE[8] = { 0, EVF_LP, EVF_BP, EVF_HP, EVF_LP | EVF_HP, EVF_LP | EVF_BP, EVF_BP | EVF_HP, 7 };
    static const double QUARTERS[12] = { 0, 0.125, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 0.0625, 0.03125 };
    float fenv = (float)(p[Q_FDEPTH] - 64) * 2.0f;       /* (the cutoff's units at the envelope's top) */
    int n, k;
    v[EV_CLOCK] = EVC_50;
    for (n = 0; n < 3; n++) {
        v[EV_OSC(n, EVO_WAVE)] = (float)clampi(p[Q_W1 + 5 * n], 0, EVOW_N - 1);
        v[EV_OSC(n, EVO_COARSE)] = (float)clampi(p[Q_C1 + 5 * n], -24, 24);
        v[EV_OSC(n, EVO_FINE)] = bival((float)(p[Q_F1 + 5 * n] - 64) / 64.0f);
        v[EV_OSC(n, EVO_WIDTH)] = clamp01((float)p[Q_PW1 + 5 * n] * 32.0f / 4095.0f);
        v[EV_OSC(n, EVO_MOD)] = (float)clampi(p[Q_M1 + 5 * n], 0, 3);
    }
    v[EV_DETUNE] = clamp01((float)p[Q_DETUNE] / 127.0f);
    for (k = 0; k < 4; k++)
        v[EV_ENV(0, k)] = (float)clampi(p[Q_EATK + k], 0, 15), v[EV_ENV(1, k)] = (float)clampi(p[Q_E2A + k], 0, 15),
        v[EV_ENV(2, k)] = (float)clampi(p[Q_E3A + k], 0, 15);
    v[EV_LINK2] = (float)(p[Q_E2LINK] != 0), v[EV_LINK3] = (float)(p[Q_E3LINK] != 0);
    v[EV_RESTART] = (float)clampi(p[Q_HR], 0, 127);
    v[EV_FREQ] = (float)clampi(p[Q_FREQ], 0, 2047), v[EV_RES] = (float)clampi(p[Q_RESO], 0, 15);
    v[EV_MODE] = (float)MODE[clampi(p[Q_FTYPE], 0, 7)], v[EV_IN] = (float)(p[Q_FROUTE] & 7);
    for (k = 0; k < 8; k++)                              /* the filter envelope's slot onto the cutoff is its reach here */
        if (p[Q_MOD(k, QM_SRC)] == MS_FENV && p[Q_MOD(k, QM_DST)] == D_CUT)
            fenv += (float)p[Q_MOD(k, QM_DEPTH)] / 127.0f * 2048.0f;
    v[EV_FENV] = bival(fenv / 2047.0f), v[EV_KEY] = clamp01((float)p[Q_FKTRK] / 127.0f);
    v[EV_FA] = clamp01((float)p[Q_FATK] / 127.0f), v[EV_FD] = clamp01((float)p[Q_FDEC] / 127.0f);
    v[EV_FS] = clamp01((float)p[Q_FSUS] / 127.0f), v[EV_FR] = clamp01((float)p[Q_FREL] / 127.0f);
    v[EV_CHIP] = (float)(p[Q_CHIP] != 0);
    v[EV_VMODE] = (float)(p[Q_VMODE] != 0), v[EV_UNISON] = (float)clampi(p[Q_UNI], 1, EV_NV);
    v[EV_UDET] = clamp01((float)p[Q_UDET] / 127.0f), v[EV_SPREAD] = clamp01((float)p[Q_USPR] / 127.0f);
    if (p[Q_PORT] == PORT_OFF)
        v[EV_PORTA] = 0, v[EV_GLIDE] = EVGL_ALL;
    else {                                               /* its glide's time for an octave */
        const float ms = 192.0f / (float)(1 + (127 - p[Q_PTIM]) / 8) * (32.0f * 1000.0f / 44100.0f);
        v[EV_PORTA] = clamp01(logf((ms < 5 ? 5 : ms) / 5.0f) / logf(1000.0f));
        v[EV_PORTA] = v[EV_PORTA] < 0.002f ? 0.002f : roundf(v[EV_PORTA] * 10000) / 10000;      /* (kept to four places: a maths library's last bit is not the same everywhere) */
        v[EV_GLIDE] = p[Q_PORT] == PORT_LEGATO ? EVGL_LEGATO : EVGL_ALL;
    }
    v[EV_VEL] = clamp01((float)p[Q_VEL] / 127.0f);
    {
        const float db = 20.0f * log10f((float)(p[Q_LEVEL] < 1 ? 1 : p[Q_LEVEL]) / 100.0f);
        v[EV_LEVEL] = roundf(clamp01((db + 24.0f) / 36.0f) * 10000) / 10000;
    }
    for (k = 0; k < 3; k++) {                            /* the LFOs as PAL modulators */
        const int d = p[Q_LFO(k, QL_DEST)], w = p[Q_LFO(k, QL_WAVE)], mu = p[Q_LFO(k, QL_MULT)], tr = p[Q_LFO(k, QL_TRIG)];
        const int arp = w >= LW_ARP0, fade = p[Q_LFO(k, QL_FADE)] - 64;
        int sp;
        v[EV_PAL(k, EVP_TO)] = (float)(d >= 0 && d <= D_DETUNE ? TO[d] : EVT_OFF);
        v[EV_PAL(k, EVP_WAVE)] = (float)(arp ? EVW_OCT + (w - LW_ARP0) : clampi(w, 0, EVW_RMP));
        if (mu > 0 && mu < 12)                           /* by the tempo: a chord's step, or a shape's cycle of eight steps */
            sp = speed_of_quarters(arp ? QUARTERS[mu] : QUARTERS[mu] / 8);
        else if (arp)
            sp = clampi((127 - p[Q_LFO(k, QL_SPEED)]) / 8, 0, EVS_FRAMES - 1);
        else {
            const double hz = 0.05 * pow(2.0, p[Q_LFO(k, QL_SPEED)] * 10.0 / 127.0), frames = 6.25 / hz;     /* (only which step it is: a whole number) */
            sp = frames <= 16.5 ? clampi((int)lround(frames) - 1, 0, EVS_FRAMES - 1) : speed_of_quarters(1.0 / (8 * hz) * 2);
        }
        v[EV_PAL(k, EVP_SPEED)] = (float)sp;
        v[EV_PAL(k, EVP_DEPTH)] = bival((float)(p[Q_LFO(k, QL_DEPTH)] - 64) / 64.0f);
        v[EV_PAL(k, EVP_PHASE)] = clamp01((float)p[Q_LFO(k, QL_PHASE)] / 128.0f);
        {
            const float secs = (float)(fade < 0 ? -fade : fade) * 8.0f * 32.0f / 44100.0f;
            v[EV_PAL(k, EVP_FADE)] = bival((fade < 0 ? -1.0f : 1.0f) * (secs > 5 ? 1 : secs / 5));
        }
        v[EV_PAL(k, EVP_TRIG)] = (float)(tr == LT_FREE ? EVG_FREE : tr == LT_HOLD ? EVG_HOLD : tr == LT_ONE || tr == LT_HALF ? EVG_ONCE : EVG_NOTE);
    }
}
void ev_preset(int i, float *v, int16_t *blob)
{
    const int k = (i % NPRE + NPRE) % NPRE;
    int16_t p[Q_NP];
    int j;
    dev_defaults(dev_engine(EN_EVIL), v, EV_NP);
    if (blob)
        memset(blob, 0, sizeof(int16_t) * EV_BLOB);
    if (!PRE[k].kv)
        return;                                          /* INIT: the device's own values at rest */
    fw_defaults(p);
    for (j = 0; j < PRE[k].n; j++)
        if (PRE[k].kv[j].id < Q_NP)
            p[PRE[k].kv[j].id] = PRE[k].kv[j].v;
    fw_to(p, v);
}
