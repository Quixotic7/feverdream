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
    float vel, l1ph, l1sh, l2ph, l1sync, l1shp, l1shs; /* l1shp: the sample and hold before, for RANDOM's glide to the next; l1shs: it slewed */
    float ksemi, lastkey;                               /* the newest key as it glides (PITCH's output), and that key, kept when it is let go */
    float opk;                                          /* how loud it has been lately: it rests once this has fallen away */
    int dquiet, begun;                                  /* the delay skipped (MIX at nothing): its line is emptied once; begun: run before */
    ladder f[2];
    float hp[2];                                        /* filter 1 as a high-pass (SERIES, PARALLEL: 9.17): its two states */
    float dsync, dclk;                                  /* the delay's SYNC point a frame ago, and the gap between its last two rising edges, in samples (0 none yet) */
    uint32_t dsince;
    qenv fe, ae;
    float open;                                         /* how far the amplifiers have been open lately: it falls 60 dB in a sixth of a second */
    float out[QO_N];                                    /* the outputs, as they were the frame before */
    float cutk;                                         /* the first filter's cutoff now, in CUTOFF's measure (0..1), for the picture (docs/DEVICES-PLAN.md 9.5) */
    float dl[2][DLN], dlp[2], dtime[2], dcx[2], dcy[2], dfx[2];         /* dcx, dcy: what keeps a steady offset out of the delay's loop (review D4) */
    int dw;
    uint32_t rng, idle, npos;                           /* npos: where in the recorded noise it is */
    uint32_t lockw[(FD_NINSTV + 31) / 32];              /* a step's locks on this note */
    float lv[QT_NP];
    /* ARP / SEQ (docs/DEVICES-PLAN.md 9.12, 9.17 #12, #13) */
    int hk[NKEY], hv[NKEY], nhk;                        /* the keys down now, oldest first, with their velocities */
    int lk[NKEY], lkv[NKEY], nlk;                       /* the keys it plays: those down, or with HOLD the last pressed together */
    int ownp, ownk;                                     /* the note ARP played last, and the key it is of; SEQ: its newest key (own_ch) */
    int aon, amode;                                     /* it ran a frame ago; MODE a frame ago (REC entered: the sequence begins again) */
    int arun;                                           /* it has keys to play: it is stepping */
    double aph;                                         /* free: how far into its step, in steps */
    int64_t abeat;                                      /* with the song: the division it is in */
    float aclk, aoo, arst;                              /* CLK IN, ON/OFF and RESET a frame ago */
    uint32_t asince, astep;                             /* frames since its step began; how long a step is, in frames */
    int apos, acount;                                   /* the arpeggio's place; steps taken (FW/BW's way back) */
    int anote[4], nan;                                  /* the notes it holds down in the voice now */
    int arat, aratk, atie;                              /* the step's ratchets, which one it is on; steps still tied on */
    float acv, avel, agt;                               /* its outputs */
    int rn[4], nrn, rv;                                 /* REC: the notes of the step being played, down together, and the loudest */
} quartet_t;

const char *const QT_MOD_NAME[] = { "KEYS", "LFO 1", "OSC", "MIXER", "FILTERS", "ENVELOPES", "OUTPUT", "DELAY", "ATTEN", "LFO 2", "ARP SEQ", "AUDIO", "MULT" };
const char *const QT_OUT_NAME[QO_N] = { "NONE", "PITCH", "GATE", "VEL", "PRESS", "WAVE", "S&H", "NOISE", "OSC 1", "OSC 2", "OSC 3", "OSC 4",
    "MIX OUT", "FILT 1", "FILT 2", "F ENV", "F END", "A ENV", "A END", "ATT 1", "ATT 2", "ATT 3", "TRI", "SQR",
    "MOD WHL", "OUT L", "OUT R", "DLY OUT L", "DLY OUT R", "EXP", "ARP CV", "ARP VEL", "ARP GATE", "CLK OUT",
    "MULT 1A", "MULT 1B", "MULT 1C", "MULT 1D", "MULT 2A", "MULT 2B", "MULT 2C", "MULT 2D" };
const char *const QT_OUT_SAY[QO_N] = { "nothing", "key pitch", "gate", "velocity", "pressure", "L F O 1 wave", "L F O 1 sample and hold", "noise",
    "oscillator 1", "oscillator 2", "oscillator 3", "oscillator 4", "mixer out", "filter 1 out", "filter 2 out", "filter envelope",
    "filter envelope end", "amp envelope", "amp envelope end", "attenuator 1", "attenuator 2", "attenuator 3", "L F O 2 triangle", "L F O 2 square",
    "mod wheel", "output left", "output right", "delay output left", "delay output right", "expression", "arpeggiator pitch",
    "arpeggiator velocity", "arpeggiator gate", "clock out", "mult 1 A", "mult 1 B", "mult 1 C", "mult 1 D", "mult 2 A", "mult 2 B", "mult 2 C", "mult 2 D" };
const unsigned char QT_OUT_MOD[QO_N] = { 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 4, 4, 5, 5, 5, 5, 8, 8, 8, 9, 9, 0, 11, 11, 7, 7, 0, 10, 10, 10, 10,
    12, 12, 12, 12, 12, 12, 12, 12 };
const char *const QT_IN_NAME[QI_N] = { "NONE", "LFO RATE", "LFO SYNC",
    "PITCH 1", "LIN FM 1", "PWM 1", "PITCH 2", "LIN FM 2", "PWM 2", "PITCH 3", "LIN FM 3", "PWM 3", "PITCH 4", "LIN FM 4", "PWM 4",
    "MIX 1", "MIX 2", "MIX 3", "MIX 4", "MIX NOISE", "FILT IN 1", "FILT IN 2", "CUT 1", "CUT 2", "ENV AMT", "F TRIG", "A TRIG",
    "AMP IN 1", "AMP IN 2", "AMP CV 1", "AMP CV 2", "DLY IN 1", "DLY IN 2", "DLY TIME 1", "DLY TIME 2", "DLY FB 1", "DLY FB 2", "DLY MIX",
    "ATT 1 IN", "ATT 1 CV", "ATT 2 IN", "ATT 2 CV", "ATT 3 IN", "ATT 3 CV", "LFO2 RATE",
    "DLY SYNC", "INST IN", "ARP RATE", "CLK IN", "ON/OFF", "RESET", "MULT 1A", "MULT 1B", "MULT 1C", "MULT 1D", "MULT 2A", "MULT 2B", "MULT 2C", "MULT 2D" };
const char *const QT_IN_SAY[QI_N] = { "nothing", "L F O 1 rate", "L F O 1 sync",
    "oscillator 1 pitch", "oscillator 1 linear F M", "oscillator 1 pulse width", "oscillator 2 pitch", "oscillator 2 linear F M", "oscillator 2 pulse width",
    "oscillator 3 pitch", "oscillator 3 linear F M", "oscillator 3 pulse width", "oscillator 4 pitch", "oscillator 4 linear F M", "oscillator 4 pulse width",
    "mixer 1", "mixer 2", "mixer 3", "mixer 4", "mixer noise", "filter in 1", "filter in 2", "cutoff 1", "cutoff 2", "envelope amount",
    "filter envelope trigger", "amp envelope trigger", "amplifier in 1", "amplifier in 2", "amplifier C V 1", "amplifier C V 2",
    "delay in 1", "delay in 2", "delay time 1", "delay time 2", "delay feedback 1", "delay feedback 2", "delay mix",
    "attenuator 1 in", "attenuator 1 C V", "attenuator 2 in", "attenuator 2 C V", "attenuator 3 in", "attenuator 3 C V", "L F O 2 rate",
    "delay sync", "instrument in", "arpeggiator rate", "clock in", "arpeggiator on off", "arpeggiator reset",
    "mult 1 A", "mult 1 B", "mult 1 C", "mult 1 D", "mult 2 A", "mult 2 B", "mult 2 C", "mult 2 D" };
const unsigned char QT_IN_MOD[QI_N] = { 0, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 5, 5,
    6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 9 ,
    7, 11, 10, 10, 10, 10, 12, 12, 12, 12, 12, 12, 12, 12 };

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
/* QUARTET's waves are the owner's own recordings of a Moog Matriarch (tools/matriarch.py, core/qt_waves.h; 7 December
 * 2026). TRI and SAW are a recorded cycle each, kept at eleven bandwidths an octave apart, so that a note's harmonics
 * stay under half the sample rate; between two the nearer two are mixed. A pulse of any width is two SAWs that far
 * apart (within 4% of the recorded SQR and NARROW). The noise is the recorded noise, played round; LFO 1's SINE, SAW,
 * RAMP and SQR, and LFO 2's SQR, are the recorded LFO's */
#include "qt_waves.h"
#define QT_ML 11
static float g_qwt[2][QT_ML][QT_WN + 1];                /* TRI, SAW: each bandwidth, one sample over for the reading between */
static void qt_fft(float *re, float *im, int n, int inv)
{
    int i, j, len;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j], re[j] = t;
            t = im[i], im[i] = im[j], im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        const double a = (inv ? 2 : -2) * 3.14159265358979323846 / len;
        for (i = 0; i < n; i += len)
            for (j = 0; j < len / 2; j++) {
                const float wr = (float)cos(a * j), wi = (float)sin(a * j);
                const float ur = re[i + j], ui = im[i + j];
                const float vr = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi, vi = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
                re[i + j] = ur + vr, im[i + j] = ui + vi, re[i + j + len / 2] = ur - vr, im[i + j + len / 2] = ui - vi;
            }
    }
}
static void qt_mips(void)                               /* made once, the first time a QUARTET sounds */
{
    static int done;
    static float re[QT_WN], im[QT_WN];
    int w, l, i;
    if (done)
        return;
    for (w = 0; w < 2; w++)
        for (l = 0; l < QT_ML; l++) {
            const int16_t *src = w ? QT_SAW : QT_TRI;
            const int top = (QT_WN / 2) >> l;           /* the highest harmonic kept */
            for (i = 0; i < QT_WN; i++)
                re[i] = src[i] / 32767.0f, im[i] = 0;
            qt_fft(re, im, QT_WN, 0);
            for (i = 1; i < QT_WN; i++)
                if ((i < QT_WN - i ? i : QT_WN - i) > top)
                    re[i] = im[i] = 0;
            qt_fft(re, im, QT_WN, 1);
            for (i = 0; i < QT_WN; i++)
                g_qwt[w][l][i] = re[i] / QT_WN;
            g_qwt[w][l][QT_WN] = g_qwt[w][l][0];
        }
    done = 1;
}
static float qt_read(const float *t, float ph)
{
    const float x = ph * QT_WN;
    int i = (int)x;
    const float f = x - (float)i;
    i &= QT_WN - 1;
    return t[i] + (t[i + 1] - t[i]) * f;
}
static float qt_wt(int w, float ph, float dt)             /* TRI (0) or SAW (1) at phase ph, a step of dt a sample */
{
    const float fl = log2f(QT_WN * fabsf(dt) + 1e-9f);
    int l;
    float fr;
    if (fl < 0)
        return qt_read(g_qwt[w][0], ph);
    l = (int)fl + 1, fr = fl - floorf(fl);
    if (l >= QT_ML - 1)
        return qt_read(g_qwt[w][QT_ML - 1], ph);
    return qt_read(g_qwt[w][l], ph) * (1 - fr) + qt_read(g_qwt[w][l + 1], ph) * fr;
}
/* an oscillator's wave at ph: TRI, SAW, or a pulse pw wide (two SAWs pw apart) */
static float qt_osc(int w, float ph, float pw, float dt)
{
    float p2;
    if (w == QW_TRI)
        return qt_wt(0, ph, dt);
    if (w == QW_SAW)
        return qt_wt(1, ph, dt);
    p2 = ph - pw;
    p2 -= floorf(p2);
    return qt_wt(1, ph, dt) - qt_wt(1, p2, dt);
}
static float qt_lfo(const int16_t *t, float p)          /* a recorded LFO shape at p, 0..1 */
{
    const float x = p * QT_WN;
    const int i = (int)x & (QT_WN - 1), j = (i + 1) & (QT_WN - 1);
    const float f = x - floorf(x);
    return (t[i] + (t[j] - t[i]) * f) / 32767.0f;
}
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
/* a key into the voice: the oscillators take it by MODE and the envelopes start (the keys' own way, and ARP / SEQ's
 * notes' when it plays: 9.12, "joined inside as the keys were") */
static void vo_on(quartet_t *z, const float *b, int pitch, int vel, int slide)
{
    int k;
    for (k = 0; k < z->nkey; k++)
        if (z->keys[k] == pitch)
            memmove(&z->keys[k], &z->keys[k + 1], sizeof(int) * (size_t)(--z->nkey - k)), k--;
    if (z->nkey == NKEY)
        memmove(&z->keys[0], &z->keys[1], sizeof(int) * (NKEY - 1)), z->nkey--;
    z->keys[z->nkey++] = pitch;
    z->lastkey = (float)pitch;
    if (slide && z->gate) {                          /* a slide: the sounding oscillators bend to the key (in 60 ms, if GLIDE is shorter), no new attack */
        if ((int)V(QT_MODE) == QT_PARA)
            z->target[z->pnew & 3] = (float)pitch;
        else
            assign(z, b, 0);
        z->slid = 1;
        z->vel = (float)vel / 127.0f;
        return;
    }
#define QUIET(e) ((e).stage == 3 || ((e).stage == 0 && (e).v == 0))       /* run out, or never begun: a QUARTET never run is all zeros (review D3) */
    if (!z->gate && QUIET(z->fe) && QUIET(z->ae)) {     /* from silence, all four start on the key (PARA too): GLIDE is from a key sounding */
        for (k = 0; k < 4; k++)
            z->semi[k] = z->target[k] = (float)pitch;
        z->ksemi = (float)pitch, z->rr = 0;
    } else if (!z->gate && (int)V(QT_MODE) == QT_PARA) {       /* PARA with no key held, a tail still sounding: all four go to the key, */
        for (k = 0; k < 4; k++)                                 /* gliding from where they were, not the chord before back with it (review D1) */
            z->target[k] = (float)pitch;
        z->rr = 0;
    }
    assign(z, b, 1);
    z->vel = (float)vel / 127.0f;
    if (V(QT_MTRIG) >= 0.5f || z->nkey == 1) {          /* MULTI TRIG on: each key starts the envelopes again; off: only a key pressed with none held (9.17 #4) */
        if (!cabled(z, b, QI_FTRIG))                    /* (but one a cable triggers) */
            z->fe.stage = 0;
        if (!cabled(z, b, QI_ATRIG))
            z->ae.stage = 0;
    }
    z->slid = 0;
    z->gate = 1;
    z->idle = 0;
}
static void vo_off(quartet_t *z, const float *b, int pitch)
{
    int k;
    for (k = 0; k < z->nkey; k++)
        if (z->keys[k] == pitch)
            memmove(&z->keys[k], &z->keys[k + 1], sizeof(int) * (size_t)(--z->nkey - k)), k--;
    if (z->nkey && (int)V(QT_MODE) == QT_PARA) {      /* PARA: the key's oscillators go to the newest key still held, so a key let go */
        for (k = 0; k < 4; k++)                         /* is not heard on under the others (review D1) */
            if (z->target[k] == (float)pitch)
                z->target[k] = (float)z->keys[z->nkey - 1];
    } else if (z->nkey)
        assign(z, b, 0);                                /* back to a key still held */
    else
        z->gate = 0;
}

/* ---- ARP / SEQ (docs/DEVICES-PLAN.md 9.12, 9.17 #12, #13; built from the instrument's published manual and
 * behaviour). It sits after the track's MIDI effects and steps: the notes that reach QUARTET are its keys. PLAY lit
 * (or ON/OFF high, with a cable in it), it plays them; else they go to the voice as they always have */
static int arp_seqi(const quartet_t *z, const float *b) { return (((int)V(QT_AOCT) - 1) % 3 + 3) % 3 * 4 + (((int)V(QT_ASEQ) - 1) % 4 + 4) % 4; }
static fd_track *arp_track(const quartet_t *z) { return z->track > 0 && z->track <= FD_NT ? &P.t[z->track - 1] : 0; }
static void arp_hush(quartet_t *z, const float *b)      /* the notes it holds down, let go */
{
    int k;
    for (k = 0; k < z->nan; k++)                       /* (a count under 0: let go already, between a ratchet's strikes) */
        vo_off(z, b, z->anote[k]);
    z->nan = 0, z->agt = 0;
}
static void key_del(int *kk, int *vv, int *n, int pitch)
{
    int k;
    for (k = 0; k < *n; k++)
        if (kk[k] == pitch)
            memmove(&kk[k], &kk[k + 1], sizeof(int) * (size_t)(*n - k - 1)), memmove(&vv[k], &vv[k + 1], sizeof(int) * (size_t)(*n - k - 1)), (*n)--, k--;
}
static void key_add(int *kk, int *vv, int *n, int pitch, int vel)
{
    key_del(kk, vv, n, pitch);
    if (*n == NKEY)
        memmove(&kk[0], &kk[1], sizeof(int) * (NKEY - 1)), memmove(&vv[0], &vv[1], sizeof(int) * (NKEY - 1)), (*n)--;
    kk[*n] = pitch, vv[*n] = vel, (*n)++;
}
/* REC: a step put into the chosen sequence (n notes; n 0 and rest: a silent step), or the last one tied on (tie) or
 * repeated once more in its step (ratchet). The first put in after REC was entered begins the sequence again */
void qt_rec_put(void *track, int seqi, const int *notes, int n, int vel, int what)
{
    fd_track *k = track;
    fd_qstep *s;
    int j;
    if (!k || seqi < 0 || seqi >= FD_QSEQ)
        return;
    if (k->qfresh >> seqi & 1) {
        if (what == QR_TIE || what == QR_RATCHET)       /* nothing to tie or repeat yet */
            return;
        k->qfresh &= (uint16_t)~(1u << seqi), k->qlen[seqi] = 0;
    }
    if (what == QR_TIE || what == QR_RATCHET) {
        if (!k->qlen[seqi])
            return;
        s = &k->qs[seqi][k->qlen[seqi] - 1];
        if (what == QR_TIE && QS_TIES(s->meta) < 31)
            s->meta = (uint8_t)(s->meta + 4);
        else if (what == QR_RATCHET)                    /* 1, 2, 3, 4 and round again */
            s->meta = (uint8_t)((s->meta & ~3) | ((s->meta + 1) & 3));
        return;
    }
    if (k->qlen[seqi] >= FD_QSTEP)
        return;
    s = &k->qs[seqi][k->qlen[seqi]++];
    memset(s, 0, sizeof *s);
    for (j = 0; j < n && j < 4; j++)
        s->n[j] = (uint8_t)(notes[j] < 1 ? 1 : notes[j] > 127 ? 127 : notes[j]);
    s->vel = (uint8_t)(vel < 1 ? 100 : vel > 127 ? 127 : vel);
    if (what == QR_REST || !n)
        s->meta = QS_REST;
}

static void qt_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    quartet_t *z = state;
    const float *b = x->v;
    int i;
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
    if (V(QT_HOLD) >= 0.5f && !z->nhk)                 /* HOLD: new keys after all were let go take the place of those kept (9.17 #12) */
        z->nlk = 0;
    key_add(z->hk, z->hv, &z->nhk, q->pitch, q->vel);
    key_add(z->lk, z->lkv, &z->nlk, q->pitch, q->vel);
    if ((int)V(QT_AMODE) == QA_REC) {                   /* REC: heard as played; keys down together are one step */
        if (z->nrn < 4)
            z->rn[z->nrn++] = q->pitch;
        z->rv = q->vel > z->rv ? q->vel : z->rv;
    }
    if (!z->aon || (int)V(QT_AMODE) == QA_REC)
        vo_on(z, b, q->pitch, q->vel, q->slide);
}
static void qt_off(void *state, const fd_inctx *x, int pitch)
{
    quartet_t *z = state;
    const float *b = x->v;
    key_del(z->hk, z->hv, &z->nhk, pitch);
    if (V(QT_HOLD) < 0.5f)
        key_del(z->lk, z->lkv, &z->nlk, pitch);
    if ((int)V(QT_AMODE) == QA_REC && !z->nhk && z->nrn) {     /* the step's keys all let go: it is put in */
        qt_rec_put(arp_track(z), arp_seqi(z, b), z->rn, z->nrn, z->rv, QR_NOTE);
        fd_touch_track(z->track - 1);
        z->nrn = 0, z->rv = 0;
    }
    if (!z->aon || (int)V(QT_AMODE) == QA_REC)
        vo_off(z, b, pitch);
}
/* the note struck at that key still sounds, its key held, and the amplifiers have not closed, by the envelopes or a cable (dsp.c d_held: 809). The arpeggio strikes by itself */
int qt_held(const void *state, int key)
{
    const quartet_t *z = state;
    int k, in = 0;
    for (k = 0; k < z->nhk; k++)
        in |= z->hk[k] == key;
    return in && (z->aon || z->ae.stage == 0 || z->open > 0.001f);
}
static void qt_all_off(void *state)
{
    quartet_t *z = state;
    z->nkey = 0, z->gate = 0;
    z->nhk = z->nlk = z->nan = 0, z->nrn = 0, z->arun = 0, z->agt = 0;
}

/* one step begun: what it plays, from the keys (ARP) or the chosen sequence (SEQ) */
static void arp_step(quartet_t *z, const float *b)
{
    const int mode = (int)V(QT_AMODE), dir = (int)V(QT_ADIR);
    int notes[4], nn = 0, vel = 100, k;
    if (z->atie > 0) {                                  /* a tied step: what sounds goes on */
        z->atie--, z->asince = 0, z->arat = 1, z->aratk = 0;
        return;
    }
    arp_hush(z, b);
    z->arat = 1, z->aratk = 0;
    if (mode == QA_SEQ) {
        const fd_track *tk = arp_track(z);
        const int si = arp_seqi(z, b), len = tk ? tk->qlen[si] : 0;
        const fd_qstep *s;
        int first = 0, tr;
        if (len <= 0)
            return;
        if (dir == QD_RND)
            z->rng = z->rng * 1664525u + 1013904223u, z->apos = (int)((z->rng >> 8) % (uint32_t)len);
        else if (dir == QD_FWBW && len > 1) {
            const int c = z->acount % (2 * len - 2);
            z->apos = c < len ? c : 2 * len - 2 - c;
        } else
            z->apos = z->acount % len;
        z->acount++;
        for (k = 0; k < len && !first; k++)             /* the key held moves the sequence from its first note (9.12: a key transposes it) */
            first = tk->qs[si][k].meta & QS_REST ? 0 : tk->qs[si][k].n[0];
        tr = z->nlk && first ? z->lk[z->nlk - 1] - first : 0;
        s = &tk->qs[si][z->apos];
        z->atie = QS_TIES(s->meta), z->arat = QS_RAT(s->meta);
        if (s->meta & QS_REST)
            return;
        for (k = 0; k < 4; k++)
            if (s->n[k]) {
                const int p = s->n[k] + tr;
                if (p >= 0 && p <= 127)
                    notes[nn++] = p;
            }
        vel = s->vel;
    } else {                                            /* ARP: the keys in the order played, FW/BW by pitch up and down, or at random; over OCT octaves */
        int ord[NKEY], ov[NKEY], n = z->nlk, oct = (int)V(QT_AOCT), tot, p, j;
        if (n <= 0)
            return;
        memcpy(ord, z->lk, sizeof(int) * (size_t)n), memcpy(ov, z->lkv, sizeof(int) * (size_t)n);
        if (dir == QD_FWBW)
            for (k = 1; k < n; k++)
                for (j = k; j > 0 && ord[j - 1] > ord[j]; j--) {
                    const int w = ord[j], wv = ov[j];
                    ord[j] = ord[j - 1], ov[j] = ov[j - 1], ord[j - 1] = w, ov[j - 1] = wv;
                }
        oct = oct < 1 ? 1 : oct > 3 ? 3 : oct;
        tot = n * oct;
        if (dir == QD_RND)
            z->rng = z->rng * 1664525u + 1013904223u, p = (int)((z->rng >> 8) % (uint32_t)tot);
        else if (dir == QD_FWBW && tot > 1) {
            const int c = z->acount % (2 * tot - 2);
            p = c < tot ? c : 2 * tot - 2 - c;
        } else
            p = z->acount % tot;
        z->acount++, z->apos = p;
        notes[nn++] = ord[p % n] + 12 * (p / n), vel = ov[p % n];
        z->ownp = notes[0], z->ownk = ord[p % n];
        if (notes[0] > 127)
            return;
    }
    for (k = 0; k < nn; k++)
        vo_on(z, b, notes[k], vel, 0), z->anote[z->nan++] = notes[k];
    z->acv = nn ? (float)(notes[nn - 1] - 60) / 12.0f : z->acv, z->avel = (float)vel / 127.0f, z->agt = nn ? 1.0f : 0;
}
/* a frame of ARP / SEQ: its clock (CLK IN's rising edges; else the song's while it runs, at RATE / DIV; else free at
 * RATE / DIV of the tempo), its steps, gates and ratchets, and its outputs */
static void arp_frame(quartet_t *z, const fd_inctx *x, const float *b, const float *in, const int *has, float sr, int at)
{
    static const float DIV[8] = { 0.125f, 0.25f, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2, 4 };       /* (the delay's SYNC list, in beats: 9.17 #13) */
    const int mode = (int)V(QT_AMODE);
    const int on = (has[QI_AONOFF] ? in[QI_AONOFF] >= 0.5f : V(QT_PLAY) >= 0.5f) && mode != QA_REC;
    const float bpm = x->bpm > 0 ? x->bpm : 120;
    int di = (int)V(QT_ARATE), tick = 0, k;
    float div;
    if (has[QI_ARATE])                                  /* RATE IN: up the list (faster) or down it, four places a unit */
        di -= (int)lrintf(in[QI_ARATE] * 4);
    di = di < 0 ? 0 : di > 7 ? 7 : di;
    div = DIV[di];
    if (on != z->aon) {                                 /* turned on: the keys down go to it; off: they go back to the voice */
        arp_hush(z, b);
        if (on)
            for (k = z->nkey - 1; k >= 0; k--)
                vo_off(z, b, z->keys[k]);
        else
            for (k = 0; k < z->nhk; k++)
                vo_on(z, b, z->hk[k], z->hv[k], 0);
        z->aon = on, z->arun = 0;
    }
    if (mode != z->amode) {                             /* REC entered: the chosen sequence begins again with the first step put in */
        if (mode == QA_REC && arp_track(z))
            arp_track(z)->qfresh |= (uint16_t)(1u << arp_seqi(z, b)), z->nrn = 0, z->rv = 0;
        z->amode = mode;
    }
    if (has[QI_ARESET] && in[QI_ARESET] >= 0.5f && z->arst < 0.5f)     /* RESET: from the first step again */
        z->acount = 0, z->apos = 0, z->atie = 0;
    z->arst = in[QI_ARESET];
    if (has[QI_CLKIN]) {                                /* CLK IN: a step on each rising edge, its length the gap between the last two */
        if (in[QI_CLKIN] >= 0.5f && z->aclk < 0.5f)
            tick = 1, z->astep = z->asince > 0 ? z->asince : z->astep;
        z->aclk = in[QI_CLKIN];
    } else if (x->playing) {                            /* the song's clock: a step where each division begins */
        const double bt = x->beats + (double)at * bpm / 60.0 / sr;
        const int64_t d = (int64_t)floor(bt / div + 1e-9);
        tick = d != z->abeat, z->abeat = d;
        z->astep = (uint32_t)(div * 60.0f / bpm * sr);
    } else {                                            /* free, at RATE / DIV of the tempo */
        z->aph += bpm / 60.0 / sr / div;
        if (z->aph >= 1)
            tick = 1, z->aph -= floor(z->aph);
        z->astep = (uint32_t)(div * 60.0f / bpm * sr);
    }
    if (on && z->nlk && !z->arun) {                     /* keys come: it begins from its first step, at once where it runs free */
        z->arun = 1, z->acount = 0, z->atie = 0;
        if (!has[QI_CLKIN] && !x->playing)
            tick = 1, z->aph = 0;
    } else if (z->arun && (!on || !z->nlk))             /* the keys gone (HOLD keeps them): it stops */
        arp_hush(z, b), z->arun = 0;
    z->asince++;
    if (tick) {
        z->asince = 0;
        if (z->arun)
            arp_step(z, b);
    } else if (z->arun && z->astep > 0) {               /* within a step: each ratchet's gate half its share of the step; a tied step's gate held */
        const uint32_t share = z->astep / (uint32_t)(z->arat > 0 ? z->arat : 1);
        if (z->nan > 0 && !z->atie && share > 1 && z->asince % share == share / 2) {
            const int n2 = z->nan;
            arp_hush(z, b), z->nan = -n2;               /* (gone quiet in its share: the notes kept, as a negative count, for a ratchet to strike again) */
        }
        else if (z->nan < 0 && share > 1 && z->asince % share == 0 && z->asince / share < (uint32_t)z->arat) {
            const int n2 = -z->nan;
            for (k = 0, z->nan = 0; k < n2; k++)
                vo_on(z, b, z->anote[k], (int)(z->avel * 127), 0), z->nan++;
            z->agt = 1;
        }
    }
    z->out[QO_ACV] = z->acv, z->out[QO_AVEL] = z->avel, z->out[QO_AGATE] = z->agt;
    z->out[QO_CLKOUT] = on && z->astep > 0 && z->asince < z->astep / 2 ? 1.0f : 0;
}
static void qt_lockw(void *state, const uint32_t *bits, const float *lv)
{
    quartet_t *z = state;
    int i;
    if (md_lkp >= 0 && (!z->nkey || (md_lkp != MD_BACK && z->keys[z->nkey - 1] != md_lkp)))        /* (one set of values: the newest key's; back at one still held, that one's) */
        return;
    md_lkn++;
    for (i = 0; i < QT_NP; i++)
        if ((bits[i >> 5] >> (i & 31)) & 1u)
            z->lockw[i >> 5] = md_free(lv[i]) ? z->lockw[i >> 5] & ~(1u << (i & 31)) : z->lockw[i >> 5] | 1u << (i & 31), z->lv[i] = md_free(lv[i]) ? z->lv[i] : lv[i];
}

/* the place of the note a key is of (md_ch: 807): what ARP plays has that of the key it is of, some octaves over; every step of SEQ the newest key's, which
 * moves them all. Both keep it as they ring on once the key is up */
static int own_ch(quartet_t *z, float key)
{
    const int p = (int)key;
    if (z->aon && z->amode == QA_SEQ)
        z->ownk = z->nlk ? z->lk[z->nlk - 1] : z->ownk;
    return md_each_of(z->track - 1, z->aon && (z->amode == QA_SEQ || (z->amode == QA_ARP && p == z->ownp)) ? z->ownk : p);
}
static int qt_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    quartet_t *z = state;
    qt_mips();
    const float *b = x->v;
    const float sr = x->rate > 0 ? x->rate : (float)FD_SR;
    const float shslew = 1.0f - expf(-1.0f / (sr * 0.002f));     /* (the sample and hold's slew, per frame) */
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
    if (!z->gate && z->ae.stage == 3 && z->fe.stage == 3 && z->idle > (uint32_t)(sr * 0.5f) && !(z->aon && z->nlk) && (int)V(QT_AMODE) == z->amode  /* silent for half a second, the delay's tail gone too, ARP / SEQ with nothing to play: no work .. */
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
        const int fmode = (int)V(QT_FMODE), l1w = (int)V(QT_L1WAVE);
        const int kch = own_ch(z, z->lastkey);          /* (the newest key's note: 807) */
        const float bend = md_bat(kch, i0 + m, n), press     /* (by the track's BEND RANGE: 794) */ = md_hard(t >= 0 ? md_expr(t, XS_PRESS) : 0, kch);
        const float obend[4] = { md_bat(own_ch(z, z->target[0]), i0 + m, n), md_bat(own_ch(z, z->target[1]), i0 + m, n), md_bat(own_ch(z, z->target[2]), i0 + m, n), md_bat(own_ch(z, z->target[3]), i0 + m, n) };     /* each oscillator's, by the key it plays */
        const float gms = V(QT_GLIDE) * QT_GLIDE_HI, glide = gms > 1 || z->slid ? coef(z->slid && gms < 60 ? 60 : gms, sr / (float)m, 3) : 1;
        /* CUTOFF is filter 2's; SPACING moves filter 1 above or below it (9.17 item 1); RES is filter 1's, RES 2 filter 2's */
        const float cut = expmap(QT_CUT_LO, QT_CUT_HI, V(QT_CUT)), kres = 4.2f * V(QT_RES), kres2 = 4.2f * V(QT_RES2), space = (V(QT_SPACE) * 2 - 1) * 3;
        const int vca = (int)V(QT_SPLIT), syncen = V(QT_SYNCEN) >= 0.5f, ppong = V(QT_PPONG) >= 0.5f;
        const float l1pw = V(QT_L1PW), finec = (V(QT_FINE) * 2 - 1);      /* (FINE TUNE: a semitone either way) */
        const float famt0 = V(QT_FENV) * 2 - 1, key = V(QT_KEY);
        const float fa = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FA)), sr, 1.466f), fd = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FD)), sr, 4.6f), fs = V(QT_FS), fr = coef(expmap(QT_T_LO, QT_T_HI, V(QT_FR)), sr, 4.6f);
        const float aa = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AA)), sr, 1.466f), ad = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AD)), sr, 4.6f), as = V(QT_AS), ar = coef(expmap(QT_T_LO, QT_T_HI, V(QT_AR)), sr, 4.6f);
        const float l1rate = expmap(QT_L1_LO, QT_L1_HI, V(QT_L1RATE)), l2rate = expmap(QT_L2_LO, QT_L2_HI, V(QT_L2RATE));
        const float l1p = V(QT_L1PITCH) * V(QT_L1PITCH), l1c = V(QT_L1CUT) * 4;
        const int asgn = (int)lroundf(V(QT_L1ASGN));
        const float att[3] = { V(QT_AT1) * 2 - 1, V(QT_AT2) * 2 - 1, V(QT_AT3) * 2 - 1 };
        const float lvl = powf(10.0f, ((V(QT_LEVEL) * 2 - 1) * 12) / 20.0f);
        const float dspace = V(QT_DSPACE) * 2 - 1, dfb = V(QT_DFB), dmix = V(QT_DMIX);
        const int dlon = dmix > 0 || has[QI_DMIX] || has[QI_DIN1] || has[QI_DIN2];
        float dtime = expmap(QT_DT_LO, QT_DT_HI, V(QT_DTIME)), fine[4], mixl[5], pw0[4];
        int wave[4], sync[4];
        if (V(QT_DSYNC) >= 0.5f && (x->bpm > 0 || (has[QI_DSYNC] && z->dclk > 0))) {        /* SYNC: the nearest of a 32nd to a bar */
            static const float DIV[8] = { 0.125f, 0.25f, 1.0f / 3, 0.5f, 2.0f / 3, 1, 2, 4 };
            const float beat = has[QI_DSYNC] && z->dclk > 0 ? z->dclk / sr * 1000.0f : 60000.0f / x->bpm;      /* a clock into the SYNC point is the beat in the song's place (9.17 #7) */
            dtime = beat * DIV[qt_div(V(QT_DTIME))];       /* (held to the table, whatever reaches it: review A3) */
            dtime = dtime > 1450 ? 1450 : dtime;
        }
        for (k = 0; k < 4; k++) {
            wave[k] = (int)V(QT_W1 + k) & 3;
            fine[k] = (k ? (V(QT_F2 + k - 1) * 2 - 1) * 7 : 0) + 12 * ((int)V(QT_O1 + k) - 2) + finec;
            sync[k] = k && syncen && V(QT_S2 + k - 1) >= 0.5f;     /* (SYNC ENABLE off: none acts, each keeps its setting) */
            pw0[k] = wave[k] == QW_NARROW ? 0.15f : 0.5f;  /* (NARROW 15% wide, as the recording measures) */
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
            if (has[QI_DSYNC]) {                        /* the delay's clock: the gap between the last two rising edges at its SYNC point */
                if (in[QI_DSYNC] >= 0.5f && z->dsync < 0.5f) {
                    if (z->dsince > 0)
                        z->dclk = (float)z->dsince;
                    z->dsince = 0;
                }
                z->dsince += z->dsince < 0x7fffffffu;
                z->dsync = in[QI_DSYNC];
            }
            arp_frame(z, x, b, in, has, sr, i0 + i);
            /* KEYS: PITCH is the newest key as it glides and bends, kept when it is let go */
            z->out[QO_PITCH] = (z->ksemi + bend - 60) / 12.0f;
            z->out[QO_GATE] = (float)z->gate, z->out[QO_VEL] = z->vel, z->out[QO_PRESS] = press;
            z->out[QO_MODWHL] = t >= 0 ? md_expr(t, XS_WHEEL) : 0;
            z->out[QO_EXP] = t >= 0 ? md_cc11(t) : 0;
            {   /* the MULTs: whatever comes into any of a MULT's four points comes out of each of them (9.17 #10) */
                int m2, p2;
                for (m2 = 0; m2 < 2; m2++) {
                    float sum = 0;
                    for (p2 = 0; p2 < 4; p2++)
                        sum += has[QI_MULT + 4 * m2 + p2] ? in[QI_MULT + 4 * m2 + p2] : 0;
                    for (p2 = 0; p2 < 4; p2++)
                        z->out[QO_MULT + 4 * m2 + p2] = sum;
                }
            }
            /* LFO 1 and 2 */
            if (has[QI_L1SYNC] && in[QI_L1SYNC] >= 0.5f && z->l1sync < 0.5f)
                z->l1ph = 0;
            z->l1sync = in[QI_L1SYNC];
            z->l1ph += l1rate * (has[QI_L1RATE] ? exp2f(in[QI_L1RATE] * 4) : 1) / sr;
            if (z->l1ph >= 1)
                z->l1ph -= (float)(int)z->l1ph, z->l1shp = z->l1sh, z->l1sh = noise(&z->rng);
            z->l1shs += (z->l1sh - z->l1shs) * shslew;  /* the sample and hold's step slewed over about 2 ms, as the instrument's own is: a step into an audio input is not a click (the owner, 7 December 2026) */
            {
                const float p = z->l1ph;
                const float sm = p * p * (3 - 2 * p);   /* (RANDOM: from the last held value to the newest, smoothly over the cycle) */
                z->out[QO_L1WAVE] = l1w == QL_SINE ? qt_lfo(QT_LSIN, p) : l1w == QL_SAW ? qt_lfo(QT_LRAMP, p) : l1w == QL_RAMP ? qt_lfo(QT_LSAW, p) : l1w == QL_SQR ? qt_lfo(QT_LSQR, p)
                    : l1w == QL_STEP ? z->l1shs : z->l1shp + (z->l1sh - z->l1shp) * sm;      /* (the recordings: QT_LRAMP rises, QT_LSAW falls) */
            }
            if (!z->npos)
                z->npos = 1 + (z->rng >> 8);            /* (each voice from its own place in the recording) */
            z->out[QO_L1SH] = z->l1shs, z->out[QO_L1NOISE] = QT_NOISE[z->npos++ & (QT_NOISEN - 1)] * (QT_NOISEPK / 32767.0f);
            z->l2ph += l2rate * (has[QI_L2RATE] ? exp2f(in[QI_L2RATE] * 4) : 1) / sr;
            z->l2ph -= (float)(int)z->l2ph;
            z->out[QO_L2TRI] = 4 * fabsf(z->l2ph - 0.5f) - 1, z->out[QO_L2SQR] = qt_lfo(QT_LSQR, z->l2ph);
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
                    semis = (cab ? 60 + carry : z->semi[k] + obend[k]) + fine[k] + (asgn == 1 || (asgn == 0 ? !(k & 1) : (k & 1)) ? l1p * 12 * z->out[QO_L1WAVE] : 0);      /* (PITCH MOD ASSIGN: 1 & 3, ALL or 2 & 4) */
                    dt = 440.0f * exp2f((semis - 69) / 12.0f) / sr;
                    if (has[QI_FM1 + 3 * k])
                        dt *= 1 + in[QI_FM1 + 3 * k];   /* (doubled at the top, as the plan says: review D2, it tripled) */
                    dt = dt > 0.45f ? 0.45f : dt < -0.45f ? -0.45f : dt;
                    pw = pw0[k] + (has[QI_PWM1 + 3 * k] ? in[QI_PWM1 + 3 * k] * 0.45f : 0) + l1pw * 0.45f * z->out[QO_L1WAVE];       /* (LFO 1's PULSE W: 9.17 #9) */
                    pw = pw < 0.03f ? 0.03f : pw > 0.97f ? 0.97f : pw;
                    if (sync[k]) {                      /* SYNC: it starts again where the one before wrapped, between samples, and each */
                        const float ph0 = z->ph[k], adt = fabsf(dt) < 1e-6f ? 1e-6f : fabsf(dt);   /* jump is smoothed over the sample */
                        float cur = 0, pre = 0, h, f;   /* before and the one after (polyBLEP), so a synced sound does not alias */
                        ph = ph0 + dt;
                        if (wrapped) {
                            float pe = ph0 + dt * (1 - wf);
                            pe -= floorf(pe);
                            h = qt_osc(wave[k], 0, pw, adt) - qt_osc(wave[k], pe, pw, adt), f = wf;
                            pre += h * f * f * 0.5f, cur -= h * (1 - f) * (1 - f) * 0.5f;
                            ph = dt * wf;
                        }                               /* (its own wraps and a pulse's fall: smooth in the tables already) */
                        wrapped = ph >= 1 || ph < 0;
                        wf = !wrapped ? 0 : dt < 0 ? (1 - (ph - floorf(ph))) / adt : (ph - floorf(ph)) / adt;
                        wf = wf > 1 ? 1 : wf;
                        ph -= floorf(ph);
                        z->ph[k] = ph;
                        o = z->sd[k] + pre;
                        z->sd[k] = qt_osc(wave[k], ph, pw, adt) + cur;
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
                    o = qt_osc(wave[k], ph, pw, dt);
                    z->out[QO_OSC1 + k] = o;
                }
            }
            /* the mixer: each channel its source (a cable takes the source's place), pushed levels drive the filters */
            mix = 0;
            for (k = 0; k < 5; k++) {
                const float sv = has[QI_MX1 + k] ? in[QI_MX1 + k] : k < 4 ? z->out[QO_OSC1 + k] : z->out[QO_L1NOISE];
                mix += sv * mixl[k] * mixl[k] * 0.6f;
            }
            mix += has[QI_INST] ? in[QI_INST] : x->ain[0] ? 0.5f * (x->ain[0][i0 + i] + x->ain[1][i0 + i]) : 0;      /* INST IN: the track's input, a sixth channel at full level; a cable takes its place (9.17 #16) */
            mix = sat(mix);
            z->out[QO_MIX] = mix;
            /* the filters: one cutoff, the second SPACING from it; SERIES, PARALLEL or STEREO */
            fenv = z->fe.v;
            famt = famt0 + (has[QI_AMT] ? in[QI_AMT] : 0);
            {   /* CUTOFF is filter 2's: the envelope, the key and LFO 1 move it, and filter 1 SPACING from it; CUT 1 and CUT 2 each their own (9.17) */
                const float ce = famt * 8 * fenv + key * z->out[QO_PITCH] + l1c * z->out[QO_L1WAVE];
                c2 = cut * exp2f(ce + (has[QI_CUT2] ? in[QI_CUT2] * 5 : 0));
                z->cutk = V(QT_CUT) + (ce + (has[QI_CUT2] ? in[QI_CUT2] * 5 : 0)) * (1.0f / 9.9658f);   /* (CUTOFF spans log2(20000 / 20) octaves; a cable into CUT 2 moves it too) */
            }
            c1 = cut * exp2f(famt * 8 * fenv + key * z->out[QO_PITCH] + l1c * z->out[QO_L1WAVE] + space + (has[QI_CUT1] ? in[QI_CUT1] * 5 : 0));
            c1 = c1 < 10 ? 10 : c1 > 0.42f * sr ? 0.42f * sr : c1;
            c2 = c2 < 10 ? 10 : c2 > 0.42f * sr ? 0.42f * sr : c2;
            fin[0] = has[QI_FIN1] ? in[QI_FIN1] : mix;
            {
                float g1 = tanw(PI * c1 / sr), g2 = tanw(PI * c2 / sr);
                if (fmode == QT_STEREO)                 /* STEREO: both low-pass */
                    o1 = ladder_run(&z->f[0], fin[0], g1 / (1 + g1), kres);
                else {                                  /* SERIES, PARALLEL: filter 1 a resonant high-pass (two poles, state variable) */
                    const float gg = g1 > 3 ? 3 : g1, rk = 2.0f - 1.9f * (kres / 4.2f), h = (fin[0] - (rk + gg) * z->hp[0] - z->hp[1]) / (1 + rk * gg + gg * gg);
                    const float bp = gg * h + z->hp[0], lp = gg * bp + z->hp[1];
                    z->hp[0] = gg * h + bp, z->hp[1] = gg * bp + lp;
                    if (!isfinite(z->hp[0]) || !isfinite(z->hp[1]))
                        z->hp[0] = z->hp[1] = 0;
                    o1 = sat(h);
                }
                fin[1] = has[QI_FIN2] ? in[QI_FIN2] : fmode == QT_SERIES ? o1 : mix;
                o2 = ladder_run(&z->f[1], fin[1], g2 / (1 + g2), kres2);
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
            cv[0] = (vca == QV_DRONE ? 1 : vca == QV_SPLIT ? fenv : aenv) + in[QI_CV1], cv[1] = (vca == QV_DRONE ? 1 : aenv) + in[QI_CV2];      /* VCA MODE (9.17 #3) */
            {
                const float o = cv[0] > cv[1] ? cv[0] : cv[1];
                z->open = o > z->open ? o : z->open * 0.99906f;
            }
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
                z->dl[s][z->dw] = sat((has[QI_DIN1 + s] ? in[QI_DIN1 + s] : amp[s]) + (ppong ? z->dfx[s] : z->dcy[s]) * fb);     /* PING PONG: each line fed by the other (9.17 #5) */
                z->dfx[1 - s] = z->dcy[s];
                dout[s] = z->dlp[s];
            }
            z->dw = (z->dw + 1) & (DLN - 1);
            {
                float dm = dmix + (has[QI_DMIX] ? in[QI_DMIX] : 0);
                dm = clamp01(dm);
                wl = (amp[0] * (1 - dm) + dout[0] * dm) * lvl, wr = (amp[1] * (1 - dm) + dout[1] * dm) * lvl;
            }
            z->out[QO_OUTL] = wl, z->out[QO_OUTR] = wr, z->out[QO_DOUTL] = dout[0], z->out[QO_DOUTR] = dout[1];     /* (as points: a cable from them is a frame late, as every cable is) */
            if (!isfinite(wl) || !isfinite(wr)) {       /* (never: but a patch that has gone wrong is put right, not kept or heard) */
                memset(z->f, 0, sizeof z->f), memset(z->dl, 0, sizeof z->dl), memset(z->dlp, 0, sizeof z->dlp), memset(z->dcx, 0, sizeof z->dcx), memset(z->dcy, 0, sizeof z->dcy);
                memset(z->out, 0, sizeof z->out), memset(z->ph, 0, sizeof z->ph), memset(z->sd, 0, sizeof z->sd), memset(z->last, 0, sizeof z->last);
                z->l1ph = z->l2ph = z->l1sh = z->l1shs = z->l1sync = 0, z->fe.v = z->ae.v = 0, z->dtime[0] = z->dtime[1] = -1;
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
        if (id == QT_CUT && (z->gate || z->ae.stage != 3))
            *out = z->cutk < 0 ? 0 : z->cutk > 1 ? 1 : z->cutk;
        return 1;
    }
    if (what == 5 || what == 6) {
        *out = what == 5 ? z->l1ph : z->l2ph;
        return 1;
    }
    if (what >= 3)
        return what == 3 ? QT_CUT : -1;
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
typedef struct { const char *name; qset s[24]; qcab c[6]; int bp; } qt_pre;
/* bp: voiced for the band-pass (docs/DEVICES-PLAN.md 10.10), its values as they are now; without it a preset was made
 * on the filters as they were before 9.17 and is carried as old files are. BP: SERIES, CUTOFF (the low-pass's, the top
 * of the band), SPACING (the high-pass under it, the band's width in octaves), RES (the high-pass's) and RES 2 */
#define END { -1, 0 }
#define BP(cut, space, res, res2) { QT_FMODE, QT_SERIES }, { QT_CUT, cut }, { QT_SPACE, space }, { QT_RES, res }, { QT_RES2, res2 }
static const qt_pre PRE[] = {
    /* INIT answers how hard a key is played, a little (docs/reviews/DECISIONS.md): the amp envelope times the key's velocity,
     * by ATTEN 1, added to both amplifiers' CVs, so a hard key is 2 dB over one at 40; LEVEL down as much as the hardest
     * key adds, so a hard key is as loud as INIT was. Four cables, there to be seen and taken out */
    { "INIT", { BP(1300, -2.5f, 0.15f, 0.15f), { QT_AT1, 100 }, { QT_LEVEL, -3.2f }, END },
        { { QO_AENV, QI_A1IN, 1 }, { QO_VEL, QI_A1CV, 1 }, { QO_ATT1, QI_CV1, 0.45f }, { QO_ATT1, QI_CV2, 0.45f }, { 0, 0, 0 } }, 1 },
    { "BIG UNISON", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_SAW }, { QT_W4, QW_SAW }, { QT_O1, 1 }, { QT_F2, 0.07f }, { QT_F3, -0.06f }, { QT_O4, 3 },
        { QT_M1, 0.75f }, { QT_M2, 0.7f }, { QT_M3, 0.7f }, { QT_M4, 0.55f }, BP(1100, -2.5f, 0.25f, 0.2f), { QT_FENV, 0.45f }, { QT_LEVEL, 1.5f }, END }, { { 0, 0, 0 } }, 1 },
    { "PARA STRINGS", { { QT_MODE, QT_PARA }, { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_SAW }, { QT_W4, QW_SAW }, { QT_M1, 0.6f }, { QT_M2, 0.6f }, { QT_M3, 0.6f }, { QT_M4, 0.6f },
        { QT_CUT, 2600 }, { QT_FENV, 0.2f }, { QT_AA, 400 }, { QT_AR, 1500 }, { QT_AS, 0.9f }, { QT_DMIX, 0.25f }, { QT_DTIME, 380 }, { QT_FMODE, QT_STEREO }, { QT_SPACE, 0.6f }, END }, { { 0, 0, 0 } }, 0 },
    { "DUO LEAD", { { QT_MODE, QT_DUO }, { QT_W1, QW_SAW }, { QT_W2, QW_SQR }, { QT_W3, QW_SAW }, { QT_W4, QW_SQR }, { QT_M1, 0.7f }, { QT_M2, 0.5f }, { QT_M3, 0.7f }, { QT_M4, 0.5f },
        BP(1500, -1.5f, 0.3f, 0.3f), { QT_GLIDE, 60 }, { QT_DMIX, 0.2f }, { QT_LEVEL, 4 }, END }, { { 0, 0, 0 } }, 1 },
    { "SYNC SWEEP", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_S2, 1 }, { QT_M1, 0 }, { QT_M2, 0.8f }, BP(3000, -2, 0.3f, 0.25f), { QT_FENV, 0.2f }, { QT_LEVEL, 4 }, END },
        { { QO_PITCH, QI_P2, 1 }, { QO_FENV, QI_P2, 0.5f }, { 0, 0, 0 } }, 1 },     /* (a cable into PITCH 2 takes it off the key: the key is patched back in) */
    { "SERIES BASS", { { QT_O1, 1 }, { QT_O2, 1 }, { QT_O3, 0 }, { QT_W3, QW_SQR }, { QT_M1, 0.8f }, { QT_M2, 0.6f }, { QT_M3, 0.5f }, BP(320, -2.25f, 0.45f, 0.35f),
        { QT_FENV, 0.55f }, { QT_FD, 250 }, { QT_FS, 0.1f }, { QT_AD, 600 }, { QT_AS, 0.6f }, { QT_AR, 120 }, { QT_LEVEL, 1.5f }, END }, { { 0, 0, 0 } }, 1 },
    { "STEREO SPACE", { { QT_FMODE, QT_STEREO }, { QT_SPACE, 1.5f }, { QT_RES, 0.55f }, { QT_CUT, 600 }, { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_F2, 0.1f }, { QT_L1RATE, 0.3f }, { QT_L1CUT, 0.3f },
        { QT_AA, 200 }, { QT_AR, 1200 }, { QT_DMIX, 0.3f }, END }, { { 0, 0, 0 } }, 0 },
    { "RING BELL", { { QT_W1, QW_TRI }, { QT_W2, QW_TRI }, { QT_O2, 3 }, { QT_F2, 0.7f }, { QT_M1, 1 }, { QT_M2, 0 }, { QT_MN, 0 }, { QT_AT1, 1 }, { QT_LEVEL, 7.5f }, BP(7000, -3, 0.2f, 0.2f), { QT_FENV, 0 },
        { QT_AD, 1400 }, { QT_AS, 0 }, { QT_AR, 1400 }, { QT_DMIX, 0.3f }, END },
        { { QO_OSC1, QI_A1IN, 1 }, { QO_OSC2, QI_A1CV, 1 }, { QO_ATT1, QI_MX1, 1 }, { 0, 0, 0 } }, 1 },
    { "LOOPING PULSE", { { QT_W1, QW_NARROW }, { QT_M1, 1 }, { QT_LEVEL, 7 }, { QT_FA, 5 }, { QT_FD, 180 }, { QT_FS, 0 }, { QT_FR, 180 }, { QT_FENV, 0.6f }, BP(450, -1, 0.5f, 0.45f),
        { QT_DMIX, 0.35f }, { QT_DSYNC, 1 }, { QT_DTIME, 250 }, END },
        { { QO_FEND, QI_FTRIG, 1 }, { 0, 0, 0 } }, 1 },
    { "PWM PAD", { { QT_MODE, QT_PARA }, { QT_W1, QW_SQR }, { QT_W2, QW_SQR }, { QT_W3, QW_SQR }, { QT_W4, QW_SQR }, { QT_M1, 0.6f }, { QT_M2, 0.6f }, { QT_M3, 0.6f }, { QT_M4, 0.6f },
        { QT_L2RATE, 0.7f }, BP(2800, -2.5f, 0.15f, 0.2f), { QT_AA, 600 }, { QT_AR, 2000 }, { QT_DMIX, 0.25f }, { QT_LEVEL, 2.5f }, END },
        { { QO_L2TRI, QI_PWM1, 0.6f }, { QO_L2TRI, QI_PWM2, -0.6f }, { QO_L2TRI, QI_PWM3, 0.5f }, { QO_L2TRI, QI_PWM4, -0.5f }, { 0, 0, 0 } }, 1 },
    { "FM GROWL", { { QT_W1, QW_SAW }, { QT_W2, QW_TRI }, { QT_O2, 3 }, { QT_M1, 0.8f }, { QT_M2, 0 }, { QT_O1, 1 }, { QT_AT2, 1 }, BP(650, -1.5f, 0.45f, 0.35f), { QT_FENV, 0.5f }, { QT_LEVEL, 4 }, END },
        { { QO_OSC2, QI_A2IN, 1 }, { QO_FENV, QI_A2CV, 1 }, { QO_ATT2, QI_FM1, 0.4f }, { 0, 0, 0 } }, 1 },
    { "S&H BURBLE", { { QT_W1, QW_SQR }, { QT_M1, 0.8f }, BP(600, -1.5f, 0.6f, 0.55f), { QT_L1RATE, 7 }, { QT_DMIX, 0.3f }, { QT_LEVEL, 1.5f }, END },
        { { QO_L1SH, QI_CUT1, 0.35f }, { 0, 0, 0 } }, 1 },     /* (the sample and hold moves the high-pass, the band's floor) */
    { "DRONE", { { QT_W1, QW_SAW }, { QT_W2, QW_SAW }, { QT_W3, QW_TRI }, { QT_O1, 0 }, { QT_O2, 1 }, { QT_F2, 0.05f }, { QT_M3, 0.4f }, { QT_AT3, 0.3f }, BP(500, -2, 0.25f, 0.3f), { QT_L1RATE, 0.1f }, { QT_L1CUT, 0.4f },
        { QT_DMIX, 0.4f }, { QT_DFB, 0.6f }, { QT_LEVEL, 4.5f }, END },
        { { QO_ATT3, QI_CV1, 0.5f }, { QO_ATT3, QI_CV2, 0.5f }, { 0, 0, 0 } }, 1 },
};
#undef END
#undef BP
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
/* a sound from before 9.17 carried across (the lead's two rules, docs/DEVICES-PLAN.md 9.17). STEREO, both low-pass then
 * and now: CUTOFF onto filter 2, CUTOFF times 2^SPACING, and SPACING turned round, so each side is where it was.
 * SERIES and PARALLEL, two low-passes then and a high-pass beside a low-pass now: CUTOFF the lower of the two old
 * cutoffs and SPACING four octaves down, or the bottom of its range (three), so the high-pass sits far under the
 * low-pass. RES 2 takes RES's value either way */
static void qt_turn(float *v)
{
    const float oct = (v[QT_SPACE] * 2 - 1) * 3, c = v[QT_FMODE] == QT_STEREO ? v[QT_CUT] + oct / 9.9658f : v[QT_CUT] + (oct < 0 ? oct : 0) / 9.9658f;
    v[QT_CUT] = c < 0 ? 0 : c > 1 ? 1 : c;
    v[QT_SPACE] = v[QT_FMODE] == QT_STEREO ? 1 - v[QT_SPACE] : 0;
    v[QT_RES2] = v[QT_RES];
}
void qt_old(float *v)
{
    qt_turn(v);
    v[QT_L1WAVE] = v[QT_L1WAVE] + 1 > 4 ? 4 : v[QT_L1WAVE] + 1;
}
/* a file from before the instrument's six shapes (version 2: SINE, TRI, SQR, SAW falling, RAMP rising): each to the
 * nearest of SINE, SAW rising, RAMP falling, SQR, STEPPED, RANDOM. TRI, which the instrument has not, to SINE */
void qt_lfo_old(float *v)
{
    static const uint8_t TO[5] = { QL_SINE, QL_SINE, QL_SQR, QL_RAMP, QL_SAW };
    const int w = (int)lroundf(v[QT_L1WAVE]);
    v[QT_L1WAVE] = TO[w < 0 ? 0 : w > 4 ? 4 : w];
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
    if (!q->bp)                                         /* (made by ear on the filters as they were: rewritten as 9.17 has old files) */
        qt_turn(v);
}
