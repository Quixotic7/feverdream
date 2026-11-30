/* The starter effects. A track has two inserts, each one of DRIVE, CRUSH or FILTER; the project has three returns fed
 * by the tracks' sends (a delay in time with the tempo, a reverb, a chorus) and a master with drive and glue. Their
 * values come from the tables in devices.c. Nothing here allocates. */
#include <math.h>
#include <string.h>

#include "core.h"

#define MAXN 64
#define PI 3.14159265358979f
#define DLN (1 << 18)           /* the delay: six seconds a side */
#define NCOMB 8
#define CMAX 2600
#define PREN 8820               /* the reverb's predelay: up to 200 ms */
#define CHN 2048

static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }

typedef struct { float ic1[2], ic2[2], hold[2], ph, lp[2], env, gain, bq[3][2][2]; } ins_t;
static ins_t INS[FD_NT][FD_NINS];
/* values held by locks: which of an effect's values (a bit each) and what they are held at */
static float LKV[FD_NT][FD_NINS][FD_INSP];
static uint8_t LKM[FD_NT][FD_NINS];
static float g_bus[2][2][MAXN];                         /* return A's and return B's */
static float g_dl[2][DLN], g_dlp[2], g_dtime;
static int g_dw;
static float g_comb[2][NCOMB][CMAX], g_clp[2][NCOMB], g_ap[2][2][600], g_pre[PREN];
static int g_ci[2][NCOMB], g_api[2][2], g_prew;
/* a chorus: its line of sound a side, where it writes, where its slow wave is. One is the return's; a track's
 * effects each have their own */
typedef struct { float buf[2][CHN], ph; int w; } chor_t;
static chor_t g_chr, CHP[FD_NT][FD_NINS];
static float g_env, g_gain = 1;

void x_init(void)
{
    memset(INS, 0, sizeof INS);
    memset(LKM, 0, sizeof LKM);
    memset(g_dl, 0, sizeof g_dl), memset(g_comb, 0, sizeof g_comb), memset(g_ap, 0, sizeof g_ap);
    memset(g_pre, 0, sizeof g_pre), memset(&g_chr, 0, sizeof g_chr), memset(CHP, 0, sizeof CHP);
    g_dtime = 0, g_env = 0;
}

float x_gain(void) { return g_gain; }
static double g_beats;                                  /* the clock at this stretch's start, in quarter notes (the pulse gate keeps time by it) */
void x_clock(double beats) { g_beats = beats; }
void x_insert_reset(int t) { memset(INS[t], 0, sizeof INS[t]), memset(LKM[t], 0, sizeof LKM[t]), memset(CHP[t], 0, sizeof CHP[t]); }      /* after the chain is reordered: no old tails */
void x_lock_clear(int t) { memset(LKM[t], 0, sizeof LKM[t]); }
/* a trig on step `step` of clip c: what the last trig held is let go, and this step's locks on the track's effects
 * are held from now. A lock finds its effect by its id, wherever in the chain it now sits. */
void x_locks(int t, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    int i, s;
    memset(LKM[t], 0, sizeof LKM[t]);
    for (i = 0; i < c->nl; i++) {
        const fd_lock *k = &c->l[i];
        if (k->step != step || k->param >= FD_INSP)
            continue;
        for (s = 0; s < FD_NINS; s++)
            if (tr->ins[s] != IN_NONE && tr->id_ins[s] == k->inst)
                LKM[t][s] |= (uint8_t)(1u << k->param), LKV[t][s][k->param] = k->v;
    }
}
float x_insert_gain(int t, int slot)                    /* .. and what a pulse gate there is letting through */
{
    const int s = slot & (FD_NINS - 1), k = P.t[t].ins[s];
    return k == IN_COMP ? INS[t][s].gain : k == IN_GATE ? INS[t][s].env : 1;
}

/* the equaliser's three filters (Robert Bristow-Johnson's forms), each as b0 b1 b2 a1 a2 with a0 divided out */
static void bq_shelf(float f0, float db, int high, float *c)
{
    const float A = powf(10.0f, db / 40.0f), w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) * 0.5f * 1.41421356f, sq = 2 * sqrtf(A) * al, s = high ? -1.0f : 1.0f;
    const float a0 = (A + 1) + s * (A - 1) * cs + sq;
    c[0] = A * ((A + 1) - s * (A - 1) * cs + sq) / a0, c[1] = s * 2 * A * ((A - 1) - s * (A + 1) * cs) / a0, c[2] = A * ((A + 1) - s * (A - 1) * cs - sq) / a0;
    c[3] = -s * 2 * ((A - 1) + s * (A + 1) * cs) / a0, c[4] = ((A + 1) + s * (A - 1) * cs - sq) / a0;
}
static void bq_peak(float f0, float db, float q, float *c)
{
    const float A = powf(10.0f, db / 40.0f), w = 2 * PI * f0 / FD_SR, cs = cosf(w), al = sinf(w) / (2 * q), a0 = 1 + al / A;
    c[0] = (1 + al * A) / a0, c[1] = -2 * cs / a0, c[2] = (1 - al * A) / a0, c[3] = -2 * cs / a0, c[4] = (1 - al / A) / a0;
}

void x_begin(int n) { memset(g_bus, 0, sizeof g_bus); (void)n; }

void x_send_gain(int bus, const float *l, const float *r, float gain, int n)
{
    int i;
    if (gain < 0.000001f)
        return;
    for (i = 0; i < n; i++)
        g_bus[bus][0][i] += l[i] * gain, g_bus[bus][1][i] += r[i] * gain;
}
void x_send(int bus, const float *l, const float *r, float amount, int n)
{
    const float g = amount * amount;
    int i;
    if (amount < 0.001f)
        return;
    for (i = 0; i < n; i++)
        g_bus[bus][0][i] += l[i] * g, g_bus[bus][1][i] += r[i] * g;
}

/* ------------------------------------------------------------------ a track's inserts */
/* two taps a side that drift against each other, added to l and r. The sound it copies may be l and r themselves */
static void chorus_run(chor_t *z, const float *il, const float *ir, float *l, float *r, float rate, float depth, float gain, int n)
{
    int i, c;
    for (i = 0; i < n; i++) {
        z->ph += rate / FD_SR;
        if (z->ph >= 1) z->ph -= 1;
        z->buf[0][z->w] = il[i], z->buf[1][z->w] = ir[i];
        for (c = 0; c < 2; c++) {
            const float d = 400.0f + depth * (1 + sinf(2 * PI * (z->ph + (float)c * 0.25f))), rp = (float)z->w - d + CHN;
            const int i0 = (int)rp;
            const float fr = rp - (float)i0, y = z->buf[c][i0 & (CHN - 1)] + (z->buf[c][(i0 + 1) & (CHN - 1)] - z->buf[c][i0 & (CHN - 1)]) * fr;
            (c ? r : l)[i] += y * gain;
        }
        z->w = (z->w + 1) & (CHN - 1);
    }
}

void x_insert(int t, float *l, float *r, int n)
{
    int s;
    for (s = 0; s < FD_NINS; s++)
        x_insert_one(t, s, l, r, n);
}
void x_insert_one(int t, int s, float *l, float *r, int n)
{
    const fd_track *tr = &P.t[t];
    int i, c;
    {
        const float *p = tr->insp[s];
        ins_t *z = &INS[t][s];
        float *ch[2], held[FD_INSP];
        ch[0] = l, ch[1] = r;
        if (LKM[t][s]) {                                /* a step's locks hold some of its values */
            for (i = 0; i < FD_INSP; i++)
                held[i] = (LKM[t][s] >> i) & 1u ? LKV[t][s][i] : p[i];
            p = held;
        }
        if (tr->off & (OFF_INS << s))                   /* switched off: the sound passes */
            return;
        switch (tr->ins[s]) {
        case IN_DRIVE: {                                /* DRIVE, TONE, MIX, LEVEL */
            const float g = 1.0f + p[0] * p[0] * 40.0f, norm = 1.0f / tanhf(g > 4 ? 4 : g);
            const float tc = 1.0f - expf(-2 * PI * expmap(400, 20000, p[1]) / FD_SR), out = p[3] * p[3] * 1.5625f;
            for (c = 0; c < 2; c++)
                for (i = 0; i < n; i++) {
                    const float x = ch[c][i], y = tanhf(x * g) * norm;
                    z->lp[c] += (y - z->lp[c]) * tc;
                    ch[c][i] = (x + (z->lp[c] - x) * p[2]) * out;
                }
            break;
        }
        case IN_CRUSH: {                                /* BITS, RATE, MIX */
            const float q = powf(2.0f, 1.0f + 15.0f * (1.0f - p[0])), step = expmap(1.0f, 0.01f, p[1]);
            for (i = 0; i < n; i++) {
                z->ph += step;
                if (z->ph >= 1) {
                    z->ph -= 1;
                    z->hold[0] = floorf(l[i] * q + 0.5f) / q, z->hold[1] = floorf(r[i] * q + 0.5f) / q;
                }
                l[i] += (z->hold[0] - l[i]) * p[2], r[i] += (z->hold[1] - r[i]) * p[2];
            }
            break;
        }
        case IN_FILTER: {                               /* CUTOFF, RESONANCE, TYPE: low, band, high */
            const float g = tanf(PI * expmap(30, 18000, p[0]) / FD_SR), kq = 2.0f - 1.94f * p[1];
            const float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
            const int type = (int)p[2];
            for (c = 0; c < 2; c++) {
                for (i = 0; i < n; i++) {
                    const float x = ch[c][i], v3 = x - z->ic2[c], v1 = a1 * z->ic1[c] + a2 * v3, v2 = z->ic2[c] + a2 * z->ic1[c] + a3 * v3;
                    z->ic1[c] = 2 * v1 - z->ic1[c], z->ic2[c] = 2 * v2 - z->ic2[c];
                    ch[c][i] = type == 0 ? v2 : type == 1 ? v1 : x - kq * v1 - v2;
                }
                if (!(z->ic1[c] == z->ic1[c]) || fabsf(z->ic1[c]) > 100.0f)
                    z->ic1[c] = z->ic2[c] = 0;
            }
            break;
        }
        case IN_COMP: {                                 /* THRESH, RATIO, RELEASE, GAIN: both sides held back together */
            const float thr = 0.004f * powf(250.0f, p[0]), slope = 1.0f / (p[1] < 1 ? 1 : p[1]) - 1.0f, makeup = powf(16.0f, p[3]);
            const float att = expf(-1.0f / (0.004f * FD_SR)), rel = expf(-1.0f / (0.001f * expmap(20, 1000, p[2]) * FD_SR));
            for (i = 0; i < n; i++) {
                const float a = fabsf(l[i]), b = fabsf(r[i]), pk = a > b ? a : b;
                float gn = 1;
                z->env = pk + (z->env - pk) * (pk > z->env ? att : rel);
                if (z->env > thr)
                    gn = powf(z->env / thr, slope);
                z->gain = gn;
                l[i] *= gn * makeup, r[i] *= gn * makeup;
            }
            if (!(z->env == z->env))
                z->env = 0;
            break;
        }
        case IN_EQ: {                                   /* LOW, MID, FREQ, HIGH */
            float cf[3][5];
            int b;
            bq_shelf(150.0f, (p[0] - 0.5f) * 30.0f, 0, cf[0]);
            bq_peak(expmap(200, 6000, p[2]), (p[1] - 0.5f) * 30.0f, 0.9f, cf[1]);
            bq_shelf(5000.0f, (p[3] - 0.5f) * 30.0f, 1, cf[2]);
            for (c = 0; c < 2; c++)
                for (b = 0; b < 3; b++) {
                    float s1 = z->bq[b][c][0], s2 = z->bq[b][c][1];
                    for (i = 0; i < n; i++) {
                        const float x = ch[c][i], y = cf[b][0] * x + s1;
                        s1 = cf[b][1] * x - cf[b][3] * y + s2, s2 = cf[b][2] * x - cf[b][4] * y;
                        ch[c][i] = y;
                    }
                    if (!(s1 == s1) || fabsf(s1) > 1e6f)
                        s1 = s2 = 0;
                    z->bq[b][c][0] = s1, z->bq[b][c][1] = s2;
                }
            break;
        }
        case IN_CHORUS:                                 /* RATE, DEPTH, MIX: the copies beside the sound itself */
            chorus_run(&CHP[t][s], l, r, l, r, expmap(0.05f, 6, p[0]), p[1] * 300.0f, p[2] * p[2], n);
            break;
        case IN_GATE: {                                 /* RATE, DEPTH, WIDTH, SMOOTH: open for WIDTH of every pulse, by the clock */
            static const float PER[6] = { 1, 2, 3, 4, 6, 8 };       /* pulses a quarter note */
            const float per = PER[(int)(p[0] + 0.5f) % 6], depth = p[1], width = 0.05f + 0.9f * p[2];
            const float co = 1.0f - expf(-1.0f / (FD_SR * (0.0003f + 0.03f * p[3] * p[3])));
            const double inc = (double)P.bpm / 60.0 / FD_SR * per;
            double ph = g_beats * per;
            ph -= floor(ph);
            for (i = 0; i < n; i++) {
                z->env += ((ph < width ? 1.0f : 1.0f - depth) - z->env) * co;
                l[i] *= z->env, r[i] *= z->env;
                if ((ph += inc) >= 1)
                    ph -= 1;
            }
            break;
        }
        case IN_TREM: {                                 /* RATE, DEPTH, SPREAD: the right side up to half a turn behind the left */
            const float inc = expmap(0.2f, 24.0f, p[0]) / FD_SR, depth = p[1] * 0.5f, spread = p[2] * 0.5f;
            for (i = 0; i < n; i++) {
                l[i] *= 1.0f - depth * (1.0f - cosf(2 * PI * z->ph));
                r[i] *= 1.0f - depth * (1.0f - cosf(2 * PI * (z->ph + spread)));
                z->ph += inc;
                if (z->ph >= 1)
                    z->ph -= 1;
            }
            break;
        }
        default: break;
        }
    }
}

/* ------------------------------------------------------------------ the returns and the master */
static const float DL_STEPS[9] = { 0.5f, 2.0f / 3.0f, 1, 4.0f / 3.0f, 2, 3, 4, 6, 8 };       /* in 16th notes */
static const int COMB[NCOMB] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, AP[2] = { 556, 441 };

/* The three effects a return can hold. Each takes the bus it is given and adds what it makes of it to l and r. */
static void ret_delay(float (*bus)[MAXN], float *l, float *r, int n)
{
    const float *f = P.fx;
    int i;
    {                                                   /* the delay: one side feeds the other as WIDTH opens */
        const int ti = (int)f[FX_DL_TIME];
        const float want = DL_STEPS[ti < 0 ? 0 : ti > 8 ? 8 : ti] * 15.0f / P.bpm * FD_SR;
        const float fb = f[FX_DL_FB] * 0.95f, tc = 1.0f - expf(-2 * PI * expmap(300, 18000, f[FX_DL_TONE]) / FD_SR);
        const float w = f[FX_DL_WIDTH], lvl = f[FX_DL_LEVEL] * f[FX_DL_LEVEL] * 1.5625f;
        if (g_dtime < 1)
            g_dtime = want;
        for (i = 0; i < n; i++) {
            float a, b, d;
            int i0;
            g_dtime += (want - g_dtime) * 0.0004f;      /* a change of time bends, never clicks */
            d = g_dtime > DLN - 4 ? DLN - 4 : g_dtime;
            i0 = (g_dw - (int)d + DLN) & (DLN - 1);
            a = g_dl[0][i0], b = g_dl[1][i0];
            g_dlp[0] += (a - g_dlp[0]) * tc, g_dlp[1] += (b - g_dlp[1]) * tc;
            g_dl[0][g_dw] = bus[0][i] + (g_dlp[0] * (1 - w) + g_dlp[1] * w) * fb;
            g_dl[1][g_dw] = bus[1][i] * (1 - w) + (g_dlp[1] * (1 - w) + g_dlp[0] * w) * fb;
            g_dw = (g_dw + 1) & (DLN - 1);
            l[i] += a * lvl, r[i] += b * lvl;
        }
    }
}
static void ret_reverb(float (*bus)[MAXN], float *l, float *r, int n)
{
    const float *f = P.fx;
    int i, c, k;
    {                                                   /* the reverb: eight combs a side into two all-passes */
        const float size = 0.6f + 0.9f * f[FX_RV_SIZE], fb = 0.72f + 0.265f * f[FX_RV_DECAY], damp = 0.05f + 0.8f * f[FX_RV_DAMP];
        const int pre = 1 + (int)(f[FX_RV_PRE] * (PREN - 2));
        const float lvl = f[FX_RV_LEVEL] * f[FX_RV_LEVEL] * 1.5625f * 0.12f;
        for (i = 0; i < n; i++) {
            const float in = g_pre[(g_prew - pre + PREN) % PREN];
            g_pre[g_prew] = (bus[0][i] + bus[1][i]) * 0.5f;
            g_prew = (g_prew + 1) % PREN;
            for (c = 0; c < 2; c++) {
                float out = 0;
                for (k = 0; k < NCOMB; k++) {
                    const int len = (int)((float)(COMB[k] + c * 23) * size) < CMAX ? (int)((float)(COMB[k] + c * 23) * size) : CMAX - 1;
                    float *b = g_comb[c][k];
                    const float y = b[g_ci[c][k] % len];
                    g_clp[c][k] = y * (1 - damp) + g_clp[c][k] * damp;
                    b[g_ci[c][k] % len] = in + g_clp[c][k] * fb;
                    g_ci[c][k] = (g_ci[c][k] + 1) % len;
                    out += y;
                }
                for (k = 0; k < 2; k++) {
                    float *b = g_ap[c][k];
                    const int len = AP[k] + c * 23;
                    const float y = b[g_api[c][k]];
                    b[g_api[c][k]] = out + y * 0.5f;
                    g_api[c][k] = (g_api[c][k] + 1) % len;
                    out = y - out;
                }
                (c ? r : l)[i] += out * lvl;
            }
        }
    }
}
static void ret_chorus(float (*bus)[MAXN], float *l, float *r, int n)
{
    const float *f = P.fx;
    chorus_run(&g_chr, bus[0], bus[1], l, r, expmap(0.05f, 6, f[FX_CH_RATE]), f[FX_CH_DEPTH] * 300.0f, f[FX_CH_LEVEL] * f[FX_CH_LEVEL] * 1.5625f, n);
}
void x_return_reset(int kind)
{
    if (kind == 0) memset(g_dl, 0, sizeof g_dl), g_dlp[0] = g_dlp[1] = 0;
    else if (kind == 1) memset(g_comb, 0, sizeof g_comb), memset(g_ap, 0, sizeof g_ap), memset(g_pre, 0, sizeof g_pre), memset(g_clp, 0, sizeof g_clp);
    else memset(&g_chr, 0, sizeof g_chr);
}

void x_mix(float *l, float *r, int n)
{
    const float *f = P.fx;
    int i, bus;
    for (bus = 0; bus < 2; bus++) {                     /* return A, then return B: whichever effect each holds */
        if (P.ret[bus] == 0) ret_delay(g_bus[bus], l, r, n);
        else if (P.ret[bus] == 1) ret_reverb(g_bus[bus], l, r, n);
        else ret_chorus(g_bus[bus], l, r, n);
    }
    {                                                   /* the master: DRIVE into the ceiling, GLUE holding the peaks */
        const float drive = 1.0f + f[FX_MS_DRIVE] * f[FX_MS_DRIVE] * 8.0f, glue = f[FX_MS_GLUE];
        const float thr = 1.0f - 0.8f * glue, makeup = 1.0f + glue * 1.2f;
        for (i = 0; i < n; i++) {
            float a = l[i] * drive, b = r[i] * drive, pk, gain = 1;
            if (drive > 1.01f)
                a = tanhf(a) * (1.0f / tanhf(drive > 2.5f ? 2.5f : drive)) * 0.9f, b = tanhf(b) * (1.0f / tanhf(drive > 2.5f ? 2.5f : drive)) * 0.9f;
            pk = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
            g_env += (pk - g_env) * (pk > g_env ? 0.01f : 0.0002f);
            if (glue > 0.001f && g_env > thr)
                gain = powf(thr / g_env, 0.75f);        /* four to one above the line */
            l[i] = a * gain * makeup, r[i] = b * gain * makeup;
            g_gain = gain;
        }
    }
}
