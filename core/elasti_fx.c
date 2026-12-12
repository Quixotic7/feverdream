/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Elasticat's effect machines as effects of this engine's (docs/M0-AUDIT.md 103).
 *
 * Elasticat keeps one slot (ec_fx_t) that runs whichever machine it is asked for, with its delay lines in memory the
 * caller owns. Here a kind of effect is one machine: its state is a slot and that memory, taken whole from the pool
 * (pool.c) and all zeros when it comes; the slot is made ready the first time it runs. Every machine's state is the
 * same size, so one pool serves all seventeen.
 *
 * The values. Elasticat's amounts are 0..127 and it gives the engine 0..1; here an amount is shown as a percentage,
 * kept 0..1 as every value is, and given to the engine as it is kept. Its two-way amounts (0..128, 64 the middle) are -100..100 here. Its times are
 * the same fifteen divisions of a bar. Each kind has the machine's values in the order Elasticat's INSERT page has
 * them, and MIX last: the dry and wet blend, which for the machines that have no blend of their own (DESTROY, DJ EQ,
 * DUCK, MOTION, LIMIT) is Elasticat's WET. */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "elasti_fx.h"
#define EC_TRACKS 1
#include "third_party/elasticat/ec_fx.h"

enum { C_AMT, C_BIP, C_TIME, C_INT, C_BITS, C_HZ };     /* how a value (kept 0..1, or a choice's number) becomes the engine's: as it is, -1..1, a division's beats, a whole number, 1..24 bits, 1..48 kHz */
typedef struct { uint8_t conv; uint16_t off, int_field; } ecf_at;
typedef struct { uint8_t machine, n; ecf_at at[9]; } ecf_kind;
#define F(conv, field) { conv, (uint16_t)offsetof(ec_fx_params_t, field), 0 }
#define FI(field) { C_INT, (uint16_t)offsetof(ec_fx_params_t, field), 1 }

static const float BEATS[16] = { 0.125f, 1.f / 6, 0.25f, 1.f / 3, 0.375f, 0.5f, 2.f / 3, 0.75f, 1.f, 4.f / 3, 1.5f, 2.f, 3.f, 4.f, 8.f, 16.f };
static const char *const W_TIME[16] = { "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 BAR", "2 BAR", "4 BAR" };
static const char *const W_STAGES[] = { "1", "2", "3", "4", "5", "6", "7", "8" };
static const char *const W_EMODE[] = { "STEREO", "PING" };
static const char *const W_SHAPE[] = { "SINE", "TRI", "SQR" };
static const char *const W_RMODE[] = { "RING", "SHIFT" };

#define L PF_LOCK
#define A(id, say, lab, def, pic) { id, say, lab, K_CONT, 0, 100, (def) / 127.0f, CV_LIN, U_PCT, pic, L, 0 }
#define B(id, say, lab, def, pic) { id, say, lab, K_CONT, -100, 100, def, CV_BI, U_PCT, pic, L, 0 }
#define TIME(id, say, mx) { id, say, "TIME", K_CHOICE, 0, mx, 8, 0, 0, PIC_LENGTH, L, W_TIME }
#define MIX(id, def) { id, "Mix", "MIX", K_CONT, 0, 100, def, CV_LIN, U_PCT, PIC_OSCMIX, L, 0 }

static const fd_param P_DELAY[] = { TIME(0, "Delay Time", 14), A(1, "Feedback", "FEEDBACK", 38, PIC_REPEAT), A(2, "Tone", "TONE", 127, PIC_CUTOFF), MIX(3, 0.5f) };
static const fd_param P_REVERB[] = { A(0, "Size", "SIZE", 64, PIC_AD), A(1, "Damping", "DAMP", 64, PIC_CUTOFF), MIX(2, 0.5f) };
static const fd_param P_LOFI[] = {
    { 0, "Bit Depth", "BITS", K_CONT, 1, 24, 1, CV_LIN, U_NUM, PIC_BITS, L, 0 },
    { 1, "Sample Rate", "RATE", K_CONT, 1000, 48000, 1, CV_EXP, U_HZ, PIC_REDUX, L, 0 }, MIX(2, 0.5f) };
static const fd_param P_COMP[] = { A(0, "Threshold", "THRESH", 38, PIC_BAR), A(1, "Ratio", "RATIO", 25, PIC_BAR), A(2, "Attack", "ATTACK", 13, PIC_AA),
    A(3, "Release", "RELEASE", 38, PIC_AR), A(4, "Make-up Gain", "MAKEUP", 0, PIC_LEVEL), MIX(5, 0.5f) };
static const fd_param P_DESTROY[] = { A(0, "Bit Crush", "CRUSH", 0, PIC_BITS), A(1, "Sample Rate Reduction", "SRR", 0, PIC_REDUX), A(2, "Warble", "WARBLE", 0, PIC_LRATE),
    A(3, "Drive", "DRIVE", 38, PIC_DRIVE), A(4, "Fold", "FOLD", 0, PIC_DRIVE), A(5, "Saturation", "SAT", 0, PIC_DRIVE), A(6, "Tone", "TONE", 127, PIC_CUTOFF),
    A(7, "Level", "LEVEL", 70, PIC_LEVEL), MIX(8, 1) };
static const fd_param P_ECHO[] = { TIME(0, "Echo Time", 14), B(1, "Offset between the sides", "OFFSET", 0.5f, PIC_PAN), A(2, "Feedback", "FEEDBACK", 38, PIC_REPEAT),
    { 3, "Mode", "MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, W_EMODE }, A(4, "Tone", "TONE", 127, PIC_CUTOFF), A(5, "Wobble", "WOBBLE", 0, PIC_LRATE), MIX(6, 0.5f) };
static const fd_param P_BHOLE[] = { A(0, "Size", "SIZE", 64, PIC_AD), A(1, "Gravity", "GRAVITY", 64, PIC_AR), A(2, "Modulation", "MOD", 25, PIC_LRATE),
    A(3, "Low Cut", "LOW", 13, PIC_CUTOFF), A(4, "High Damping", "HIGH", 64, PIC_CUTOFF), A(5, "Predelay", "PREDELAY", 13, PIC_BAR), MIX(6, 0.5f) };
static const fd_param P_CHORUS[] = { A(0, "Rate", "RATE", 38, PIC_LRATE), A(1, "Depth", "DEPTH", 38, PIC_BAR), A(2, "Width", "WIDTH", 64, PIC_PAN),
    A(3, "Tone", "TONE", 102, PIC_CUTOFF), MIX(4, 0.5f) };
static const fd_param P_FLANGER[] = { A(0, "Rate", "RATE", 38, PIC_LRATE), A(1, "Depth", "DEPTH", 38, PIC_BAR), B(2, "Feedback", "FEEDBACK", 0.5f, PIC_REPEAT),
    A(3, "Tone", "TONE", 102, PIC_CUTOFF), MIX(4, 0.5f) };
static const fd_param P_PHASER[] = { A(0, "Rate", "RATE", 38, PIC_LRATE), A(1, "Depth", "DEPTH", 38, PIC_BAR), A(2, "Centre", "CENTRE", 64, PIC_CUTOFF),
    { 3, "Stages", "STAGES", K_CHOICE, 0, 7, 3, 0, 0, PIC_MODE, 0, W_STAGES }, A(4, "Feedback", "FEEDBACK", 25, PIC_REPEAT), MIX(5, 0.5f) };
static const fd_param P_DJEQ[] = { B(0, "Low", "LOW", 0.5f, PIC_BAR), B(1, "Mid", "MID", 0.5f, PIC_BAR), B(2, "High", "HIGH", 0.5f, PIC_BAR),
    A(3, "Low Crossover", "X LOW", 38, PIC_CUTOFF), A(4, "High Crossover", "X HIGH", 89, PIC_CUTOFF), MIX(5, 1) };
static const fd_param P_DUCK[] = { A(0, "Amount", "AMOUNT", 76, PIC_BAR), A(1, "Sensitivity", "SENS", 64, PIC_BAR), A(2, "Attack", "ATTACK", 25, PIC_AA),
    A(3, "Release", "RELEASE", 51, PIC_AR), MIX(4, 1) };
static const fd_param P_TAPE[] = { TIME(0, "Echo Time", 14), A(1, "Feedback", "FEEDBACK", 38, PIC_REPEAT), A(2, "Wow", "WOW", 25, PIC_LRATE), A(3, "Flutter", "FLUTTER", 15, PIC_LRATE),
    A(4, "Saturation", "SAT", 30, PIC_DRIVE), A(5, "Tone", "TONE", 127, PIC_CUTOFF), MIX(6, 0.5f) };
static const fd_param P_CASS[] = { A(0, "Wow", "WOW", 25, PIC_LRATE), A(1, "Flutter", "FLUTTER", 15, PIC_LRATE), A(2, "Noise", "NOISE", 10, PIC_NOISE),
    A(3, "Crackle", "CRACKLE", 0, PIC_HOLES), A(4, "Drop-outs", "DROP", 0, PIC_HOLES), A(5, "Tone", "TONE", 80, PIC_CUTOFF), MIX(6, 1) };
static const fd_param P_MOTION[] = { B(0, "Width", "WIDTH", 0.5f, PIC_PAN), { 1, "Rate", "RATE", K_CHOICE, 0, 15, 8, 0, 0, PIC_LENGTH, L, W_TIME },
    A(2, "Tremolo", "TREMOLO", 0, PIC_LEVEL), A(3, "Auto Pan", "PAN", 64, PIC_PAN), { 4, "Shape", "SHAPE", K_CHOICE, 0, 2, 0, 0, 0, PIC_LWAVE, 0, W_SHAPE }, MIX(5, 1) };
static const fd_param P_RINGS[] = { { 0, "Mode", "MODE", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, W_RMODE }, B(1, "Frequency", "FREQ", 0.75f, PIC_TUNE), B(2, "Fine", "FINE", 0.5f, PIC_DETUNE),
    A(3, "Feedback", "FEEDBACK", 0, PIC_REPEAT), A(4, "Tone", "TONE", 102, PIC_CUTOFF), MIX(5, 0.5f) };
static const fd_param P_LIMIT[] = { A(0, "Gain", "GAIN", 0, PIC_LEVEL), A(1, "Ceiling", "CEILING", 124, PIC_BAR), A(2, "Release", "RELEASE", 38, PIC_AR), MIX(3, 1) };

static const fd_page PG[] = { { "MAIN", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "MIX", 1, { 8 } } };
#define N(p) ((int)(sizeof p / sizeof p[0]))
#define DEV(name, say, p) { name, say, p, N(p), PG, N(p) > 8 ? 2 : 1, 0 }
const fd_dev ECF_DEV[ECF_N] = {
    DEV("CAT DELAY", "Elasticat delay", P_DELAY), DEV("CAT VERB", "Elasticat reverb", P_REVERB), DEV("CAT LOFI", "Elasticat lo-fi", P_LOFI),
    DEV("CAT COMP", "Elasticat compressor", P_COMP), DEV("DESTROY", "Destroy", P_DESTROY), DEV("ECHO", "Echo", P_ECHO), DEV("BLACKHOLE", "Black hole reverb", P_BHOLE),
    DEV("CAT CHOR", "Elasticat chorus", P_CHORUS), DEV("FLANGER", "Flanger", P_FLANGER), DEV("PHASER", "Phaser", P_PHASER), DEV("DJ EQ", "D J E Q", P_DJEQ),
    DEV("DUCK", "Duck", P_DUCK), DEV("TAPE ECHO", "Tape echo", P_TAPE), DEV("CASSETTE", "Cassette", P_CASS), DEV("MOTION", "Motion", P_MOTION),
    DEV("RINGS", "Rings", P_RINGS), DEV("LIMIT", "Limiter", P_LIMIT),
};

/* where each value goes, in the order of the tables above; the last is MIX */
static const ecf_kind KIND[ECF_N] = {
    { EC_FX_DELAY, 4, { F(C_TIME, delay_beats), F(C_AMT, delay_feedback), F(C_AMT, delay_tone), F(C_AMT, mix) } },
    { EC_FX_REVERB, 3, { F(C_AMT, reverb_size), F(C_AMT, reverb_damp), F(C_AMT, mix) } },
    { EC_FX_LOFI, 3, { F(C_BITS, lofi_bits), F(C_HZ, lofi_rate), F(C_AMT, mix) } },
    { EC_FX_COMP, 6, { F(C_AMT, comp_thresh), F(C_AMT, comp_ratio), F(C_AMT, comp_attack), F(C_AMT, comp_release), F(C_AMT, comp_makeup), F(C_AMT, mix) } },
    { EC_FX_DESTROY, 9, { F(C_AMT, destroy_crush), F(C_AMT, destroy_srr), F(C_AMT, destroy_warble), F(C_AMT, drive), F(C_AMT, destroy_fold), F(C_AMT, destroy_sat),
                          F(C_AMT, destroy_tone), F(C_AMT, destroy_level), F(C_AMT, wet) } },
    { EC_FX_ECHO, 7, { F(C_TIME, echo_beats), F(C_BIP, echo_offset), F(C_AMT, delay_feedback), FI(echo_mode), F(C_AMT, echo_tone), F(C_AMT, echo_wobble), F(C_AMT, mix) } },
    { EC_FX_BLACKHOLE, 7, { F(C_AMT, reverb_size), F(C_AMT, bh_gravity), F(C_AMT, bh_mod), F(C_AMT, bh_low), F(C_AMT, reverb_damp), F(C_AMT, bh_predelay), F(C_AMT, mix) } },
    { EC_FX_CHORUS, 5, { F(C_AMT, modfx_rate), F(C_AMT, modfx_depth), F(C_AMT, chorus_width), F(C_AMT, modfx_tone), F(C_AMT, mix) } },
    { EC_FX_FLANGER, 5, { F(C_AMT, modfx_rate), F(C_AMT, modfx_depth), F(C_BIP, flanger_feedback), F(C_AMT, modfx_tone), F(C_AMT, mix) } },
    { EC_FX_PHASER, 6, { F(C_AMT, modfx_rate), F(C_AMT, modfx_depth), F(C_AMT, phaser_center), FI(phaser_stages), F(C_AMT, phaser_feedback), F(C_AMT, mix) } },
    { EC_FX_DJ_EQ, 6, { F(C_BIP, eq_low), F(C_BIP, eq_mid), F(C_BIP, eq_high), F(C_AMT, eq_xlow), F(C_AMT, eq_xhi), F(C_AMT, wet) } },
    { EC_FX_DUCK, 5, { F(C_AMT, duck_amount), F(C_AMT, duck_sens), F(C_AMT, duck_attack), F(C_AMT, duck_release), F(C_AMT, wet) } },
    { EC_FX_TAPE_ECHO, 7, { F(C_TIME, echo_beats), F(C_AMT, delay_feedback), F(C_AMT, tape_wow), F(C_AMT, tape_flutter), F(C_AMT, tape_sat), F(C_AMT, echo_tone), F(C_AMT, mix) } },
    { EC_FX_CASSETTE, 7, { F(C_AMT, tape_wow), F(C_AMT, tape_flutter), F(C_AMT, cass_noise), F(C_AMT, cass_crackle), F(C_AMT, cass_drop), F(C_AMT, cass_tone), F(C_AMT, mix) } },
    { EC_FX_MOTION, 6, { F(C_BIP, motion_width), F(C_TIME, motion_beats), F(C_AMT, motion_trem), F(C_AMT, motion_pan), FI(motion_shape), F(C_AMT, wet) } },
    { EC_FX_RINGS, 6, { FI(rings_mode), F(C_BIP, rings_freq), F(C_BIP, rings_fine), F(C_AMT, rings_feedback), F(C_AMT, modfx_tone), F(C_AMT, mix) } },
    { EC_FX_LIMIT, 4, { F(C_AMT, limit_gain), F(C_AMT, limit_ceil), F(C_AMT, limit_release), F(C_AMT, wet) } },
};

typedef struct {
    int ready;
    double beats;                                       /* the clock at the last stretch (MOTION: has it moved since) */
    ec_fx_t fx;
    _Alignas(16) float mem[EC_FX_MEM_FLOATS];
} ecf_state;

static float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void run(int k, void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    const ecf_kind *q = &KIND[k];
    ecf_state *s = state;
    ec_fx_params_t p;
    int i, at;
    if (!s->ready) {                                    /* the first time: the slot is set up in the memory it came with (the pool's, all zeros) */
        ec_fx_init(&s->fx, s->mem, x->rate, 0, 0x9E3779B9u + (uint32_t)k);
        s->ready = 1;
    }
    ec_fx_params_default(&p);
    p.machine = q->machine;
    for (i = 0; i < q->n; i++) {
        void *to = (char *)&p + q->at[i].off;
        const float a = v[i];
        switch (q->at[i].conv) {
        case C_AMT: *(float *)to = unit(a); break;
        case C_BIP: *(float *)to = unit(a) * 2 - 1; break;
        case C_TIME: *(float *)to = BEATS[(int)(a + 0.5f) & 15]; break;
        case C_INT: *(int *)to = (int)(a + 0.5f); break;
        case C_BITS: *(float *)to = 1 + unit(a) * 23; break;
        default: *(float *)to = 1000.0f * powf(48.0f, unit(a)); break;
        }
    }
    if (x->wet_only)                                    /* on a return: only what it makes of the sound */
        p.mix = p.wet = 1;
    for (at = 0; at < n; at += EC_FX_MAX_N) {
        const int m = n - at < EC_FX_MAX_N ? n - at : EC_FX_MAX_N;
        float kl[EC_FX_MAX_N], kr[EC_FX_MAX_N];
        if (q->machine == EC_FX_DUCK) {                 /* DUCK listens to the sound as it came in (here there is no other to listen to: docs/M0-AUDIT.md 103) */
            memcpy(kl, l + at, sizeof(float) * (size_t)m), memcpy(kr, r + at, sizeof(float) * (size_t)m);
            ec_fx_process(&s->fx, &p, x->bpm, kl, kr, l + at, r + at, m);
        } else {
            /* MOTION goes by the song's place, as GATE does, while the clock moves: its cycle then begins where a
             * bar does and falls in the same place every time (it took only the tempo, and its dip landed wherever
             * the device happened to be: docs/M0-AUDIT.md 172). With the clock still it runs on by itself */
            if (q->machine == EC_FX_MOTION && x->beats != s->beats) {
                const double cyc = (x->beats + (double)at * x->bpm / 60.0 / x->rate) / p.motion_beats;
                ec_fx_motion_phase(&s->fx, (float)(cyc - floor(cyc)));
            }
            ec_fx_process(&s->fx, &p, x->bpm, 0, 0, l + at, r + at, m);
        }
    }
    s->beats = x->beats;
}
/* how much a compressor, a ducker or a limiter lets through, 0..1 */
static float meter(const void *state)
{
    const ecf_state *s = state;
    ec_fx_meter_t m;
    float g;
    if (!s->ready)
        return 1;
    ec_fx_meter(&s->fx, &m);
    if (!m.valid || m.key_db < -60)                     /* nothing coming in: nothing held back (the limiter's own word then is all of it) */
        return 1;
    g = m.gr_db < -60 ? -60 : m.gr_db > 0 ? 0 : m.gr_db;
    return 1.0f + g / 24.0f < 0 ? 0 : 1.0f + g / 24.0f;         /* 24 dB taken away: nothing shown */
}

#define RUN(k) static void run##k(void *s, const float *v, const fd_fxctx *x, float *l, float *r, int n) { run(k, s, v, x, l, r, n); }
RUN(0) RUN(1) RUN(2) RUN(3) RUN(4) RUN(5) RUN(6) RUN(7) RUN(8) RUN(9) RUN(10) RUN(11) RUN(12) RUN(13) RUN(14) RUN(15) RUN(16)
#define CLS(k, mt) { DT_ECF + k, sizeof(ecf_state), run##k, mt }
const fd_fxclass ECF_CLASS[ECF_N] = {
    CLS(0, 0), CLS(1, 0), CLS(2, 0), CLS(3, meter), CLS(4, 0), CLS(5, 0), CLS(6, 0), CLS(7, 0), CLS(8, 0), CLS(9, 0), CLS(10, 0), CLS(11, meter),
    CLS(12, 0), CLS(13, 0), CLS(14, 0), CLS(15, 0), CLS(16, meter),
};
