/* The starter engines past the sub synth and the sampler (dsp.c): a two-modulator FM voice, a plucked string, and the
 * drum synth a kit pad can hold. Each reads its values from the tables in devices.c and takes a step's locks as the
 * voice's own copy, as the sub synth does. Nothing here allocates. */
#include <math.h>
#include <string.h>

#include "core.h"

#define NEV 8                   /* voices a track, shared by whatever the track's notes start here */
#define PLN 2048                /* a string's delay line: the lowest note it holds in tune is 22 Hz */
#define PI 3.14159265358979f
enum { K_FM, K_PLUCK, K_DRUM };

typedef struct {
    int on, gate, kind, pitch, slot, stage, len;
    uint32_t age, mask;
    float vel, freq, lv[SY_NP];
    float pc, pm, pm2, fbz, ienv, aenv;                 /* FM: three phases, the feedback's last value, the envelopes */
    int wp;                                             /* the string: where it writes */
    float lp[2], peak;
    float t, ph, mph[6], nlp, dp[DR_NP], gl, gr;        /* the drum: its clock, phases, noise filter, values, pan */
    float fade;                                         /* the drum, choked: what is left of it, falling; 0: not choked */
} e_voice;

static e_voice EV[FD_NT][NEV];
static float PLK[FD_NT][NEV][2][PLN];
static float g_lfo[FD_NT];
static uint32_t g_age, g_rng = 9001;

static float frand(void)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return (float)(int32_t)g_rng / 2147483648.0f;
}
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }
static float env_coef(float ms) { return 1.0f - expf(-3.0f / (ms * 0.001f * FD_SR)); }

void e_init(void)
{
    memset(EV, 0, sizeof EV);
    memset(PLK, 0, sizeof PLK);
}

static e_voice *take(int t, int kind, int slot)
{
    e_voice *v = 0;
    int k;
    for (k = 0; k < NEV && kind == K_DRUM; k++)         /* a pad struck again takes its own voice back */
        if (EV[t][k].on && EV[t][k].kind == K_DRUM && EV[t][k].slot == slot)
            v = &EV[t][k];
    for (k = 0; k < NEV && !v; k++)
        if (!EV[t][k].on)
            v = &EV[t][k];
    if (!v)
        for (k = 0; k < NEV; k++)                       /* else one let go, else the oldest */
            if (!EV[t][k].gate && (!v || EV[t][k].age < v->age))
                v = &EV[t][k];
    if (!v)
        for (v = &EV[t][0], k = 1; k < NEV; k++)
            if (EV[t][k].age < v->age)
                v = &EV[t][k];
    memset(v, 0, sizeof *v);
    v->on = 1, v->gate = 1, v->kind = kind, v->slot = slot, v->age = ++g_age;
    return v;
}

#define SP(i) ((v->mask >> (i)) & 1u ? v->lv[i] : base[i])

void e_on(int t, int pitch, int vel, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    const float *base = tr->synth;
    e_voice *v = take(t, tr->engine == EN_PLUCK ? K_PLUCK : K_FM, 0);
    int i;
    v->pitch = pitch, v->vel = (float)vel / 127.0f;
    v->freq = 440.0f * powf(2.0f, (float)(pitch - 69) / 12.0f);
    v->ienv = 1;
    if (c)
        for (i = 0; i < c->nl; i++)
            if (c->l[i].step == step && c->l[i].inst == tr->id_src && c->l[i].param < SY_NP)
                v->mask |= 1u << c->l[i].param, v->lv[c->l[i].param] = c->l[i].v;
    if (v->kind == K_PLUCK) {                           /* the pluck: a burst of noise, as bright as TONE, picked at POS */
        const int k = (int)(v - EV[t]);
        const float tone = 0.04f + 0.96f * SP(PL_TONE) * SP(PL_TONE), amp = 0.25f + 0.75f * v->vel * SP(PL_VEL) + 0.75f * (1 - SP(PL_VEL));
        int s;
        for (s = 0; s < 2; s++) {
            const float f = v->freq * (s ? powf(2.0f, SP(PL_DETUNE) * 40.0f / 1200.0f) : 1.0f);
            const int n = (int)(FD_SR / f) < PLN - 4 ? (int)(FD_SR / f) : PLN - 4;
            const int pos = (int)((0.04f + 0.46f * SP(PL_POS)) * (float)n);
            float *b = PLK[t][k][s] + PLN - n, lp = 0;      /* just behind where the string starts writing */
            memset(PLK[t][k][s], 0, sizeof(float) * PLN);
            for (i = 0; i < n; i++) {
                lp += (frand() - lp) * tone;
                b[i] = lp * amp;
            }
            for (i = n - 1; i >= pos; i--)              /* a comb: the harmonics with a node where it was picked go */
                b[i] -= b[i - pos] * 0.9f;
        }
        v->wp = 0, v->peak = 1;
    }
}

void e_drum(int t, int slot, int vel, const fd_clip *c, int step)
{
    e_voice *v = take(t, K_DRUM, slot);
    int i;
    memcpy(v->dp, P.t[t].slot[slot].d, sizeof v->dp);
    if (c)
        for (i = 0; i < c->nl; i++)
            if (c->l[i].step == step && c->l[i].inst == P.t[t].slot[slot].id && c->l[i].param < DR_NP)
                v->dp[c->l[i].param] = c->l[i].v;
    v->gate = 0;                                        /* a drum is one shot: it is nobody's held note */
    v->vel = ((float)vel / 127.0f) * ((float)vel / 127.0f);
    v->freq = 440.0f * powf(2.0f, (v->dp[DR_PITCH] - 69.0f) / 12.0f);
    v->gl = cosf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f, v->gr = sinf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f;
}

void e_off(int t, int pitch)
{
    int k;
    for (k = 0; k < NEV; k++)
        if (EV[t][k].on && EV[t][k].gate && EV[t][k].pitch == pitch)
            EV[t][k].gate = 0, EV[t][k].stage = 2;
}

void e_all_off(int t)
{
    int k;
    for (k = 0; k < NEV; k++)
        if (EV[t][k].on && EV[t][k].kind != K_DRUM)
            EV[t][k].gate = 0, EV[t][k].stage = 2;
}

/* ------------------------------------------------------------------ FM: carrier, a modulator with feedback, a second above */
static const float RATIO[13] = { 0.5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14 };

static void fm_render(int t, e_voice *v, float *l, float *r, int n)
{
    const float *base = P.t[t].synth;
    const int r1 = (int)SP(FM_RATIO), r2 = (int)SP(FM_RATIO2);
    const float fine = powf(2.0f, (SP(FM_FINE) * 2 - 1) * 50.0f / 1200.0f);
    const float vib = powf(2.0f, g_lfo[t] * SP(FM_LPITCH) * SP(FM_LPITCH) * 0.5f);
    const float dc = v->freq * vib / FD_SR, dm = dc * RATIO[r1 < 0 ? 0 : r1 > 12 ? 12 : r1] * fine, dm2 = dc * RATIO[r2 < 0 ? 0 : r2 > 12 ? 12 : r2];
    const float idx = SP(FM_INDEX) * SP(FM_INDEX) * 9.0f * (1 - SP(FM_VELIDX) + SP(FM_VELIDX) * v->vel);
    const float idx2 = SP(FM_INDEX2) * SP(FM_INDEX2) * 6.0f, fb = SP(FM_FB) * 1.4f, ia = SP(FM_IENV), is = SP(FM_ISUS);
    const float id = env_coef(expmap(5, 6000, SP(FM_IDEC)));
    const float aa = env_coef(expmap(1, 8000, SP(FM_AA))), ad = env_coef(expmap(1, 8000, SP(FM_AD))), as = SP(FM_AS),
                ar = env_coef(expmap(1, 8000, SP(FM_AR)));
    const float amp = SP(FM_LEVEL) * SP(FM_LEVEL) * (1 - SP(FM_VEL) + SP(FM_VEL) * v->vel) * 0.8f;
    int i;
    for (i = 0; i < n; i++) {
        float m, x;
        v->ienv += ((v->stage == 2 ? 0 : is) - v->ienv) * id;
        if (v->stage == 0) { v->aenv += (1.2f - v->aenv) * aa; if (v->aenv >= 1) v->aenv = 1, v->stage = 1; }
        else if (v->stage == 1) v->aenv += (as - v->aenv) * ad;
        else v->aenv += (0 - v->aenv) * ar;
        v->pc += dc, v->pm += dm, v->pm2 += dm2;
        if (v->pc >= 1) v->pc -= 1;
        if (v->pm >= 1) v->pm -= 1;
        if (v->pm2 >= 1) v->pm2 -= 1;
        m = sinf(2 * PI * v->pm + fb * v->fbz);
        v->fbz = (v->fbz + m) * 0.5f;
        x = sinf(2 * PI * v->pc + idx * (1 - ia + ia * v->ienv) * m + idx2 * v->ienv * v->ienv * sinf(2 * PI * v->pm2));
        x *= v->aenv * amp;
        l[i] += x, r[i] += x;
    }
    if (v->stage == 2 && v->aenv < 0.0004f)
        v->on = 0;
}

/* ------------------------------------------------------------------ the plucked string, and a second beside it */
static void pluck_render(int t, e_voice *v, float *l, float *r, int n)
{
    const float *base = P.t[t].synth;
    const int k = (int)(v - EV[t]);
    const float c = 0.3f + 0.7f * SP(PL_DAMP), uni = SP(PL_UNISON), drive = 1.0f + SP(PL_DRIVE) * SP(PL_DRIVE) * 12.0f;
    const float t60 = v->gate ? expmap(0.15f, 14.0f, SP(PL_DECAY)) : expmap(0.03f, 3.0f, SP(PL_RELEASE));
    const float amp = SP(PL_LEVEL) * SP(PL_LEVEL) * 0.85f / (drive > 2 ? sqrtf(drive * 0.5f) : 1.0f);
    float pk = 0;
    int s, i;
    for (s = 0; s < 2; s++) {
        const float f = v->freq * (s ? powf(2.0f, SP(PL_DETUNE) * 40.0f / 1200.0f) : 1.0f);
        const float g = powf(10.0f, -3.0f / (t60 * f)), mixg = s ? uni : 1.0f;
        float d = FD_SR / f - (1 - c) / c, *b = PLK[t][k][s];     /* less the loop filter's own delay, to stay in tune */
        if (s && uni < 0.001f)
            break;
        if (d > PLN - 4) d = PLN - 4;
        if (d < 2) d = 2;
        for (i = 0; i < n; i++) {
            const int w = (v->wp + i) & (PLN - 1);
            const float rp = (float)w - d + PLN;
            const int i0 = (int)rp;
            const float fr = rp - (float)i0, x = b[i0 & (PLN - 1)] + (b[(i0 + 1) & (PLN - 1)] - b[i0 & (PLN - 1)]) * fr;
            float y;
            v->lp[s] += (x - v->lp[s]) * c;
            b[w] = v->lp[s] * g;
            y = drive > 1.01f ? tanhf(x * drive) : x;
            y *= amp * mixg;
            l[i] += y, r[i] += y;
            if (fabsf(x) > pk) pk = fabsf(x);
        }
    }
    v->wp = (v->wp + n) & (PLN - 1);
    v->peak = pk > v->peak ? pk : v->peak * 0.9f + pk * 0.1f;
    if (!v->gate && v->peak < 0.0006f)
        v->on = 0;
    if (++v->len > 344 * 30)                            /* thirty seconds: no string rings for ever */
        v->gate = 0;
}

/* ------------------------------------------------------------------ the drum synth: a swept tone and shaped noise */
static void drum_render(e_voice *v, float *l, float *r, int n)
{
    static const float MR[6] = { 1.0f, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f };
    const float *p = v->dp;
    const int wave = (int)p[DR_WAVE];
    const float ts = expmap(0.003f, 0.4f, p[DR_SWEEPT]), ta = expmap(0.015f, 3.0f, p[DR_DECAY]), tn = expmap(0.004f, 1.5f, p[DR_NDECAY]);
    const float sweep = p[DR_SWEEP] * 4.0f, nz = p[DR_NOISE], ntone = p[DR_NTONE];
    const float nc = 1.0f - expf(-2 * PI * expmap(150, 14000, ntone) / FD_SR), drive = 1.0f + p[DR_DRIVE] * p[DR_DRIVE] * 14.0f;
    const float amp = p[DR_LEVEL] * p[DR_LEVEL] * v->vel * 1.1f;
    float ea = 0, en = 0;
    int i, j;
    for (i = 0; i < n; i++) {
        const float f = v->freq * powf(2.0f, sweep * expf(-v->t / ts));
        float x, w;
        ea = expf(-v->t / ta), en = expf(-v->t / tn);
        v->ph += f / FD_SR;
        if (v->ph >= 1) v->ph -= 1;
        if (wave == 0) x = sinf(2 * PI * v->ph);
        else if (wave == 1) x = 4 * fabsf(v->ph - 0.5f) - 1;
        else if (wave == 2) x = v->ph < 0.5f ? 0.7f : -0.7f;
        else {                                          /* metal: six squares that share no harmonics */
            for (x = 0, j = 0; j < 6; j++) {
                v->mph[j] += f * MR[j] / FD_SR;
                if (v->mph[j] >= 1) v->mph[j] -= 1;
                x += v->mph[j] < 0.5f ? 1.0f : -1.0f;
            }
            x /= 4.0f;
        }
        w = frand();
        v->nlp += (w - v->nlp) * nc;
        w = v->nlp + (w - v->nlp - v->nlp) * ntone;     /* dark at one end, only the top at the other */
        x = x * ea * (1 - nz * 0.8f) + w * en * nz * 1.3f;
        if (drive > 1.01f)
            x = tanhf(x * drive) / tanhf(drive > 3 ? 3 : drive);
        x *= amp;
        if (v->fade > 0) {                              /* choked: gone in a few milliseconds, without a click */
            x *= v->fade;
            v->fade *= 0.996f;
        }
        l[i] += x * v->gl, r[i] += x * v->gr;
        v->t += 1.0f / FD_SR;
    }
    if (v->fade > 0 && v->fade < 0.001f)
        v->on = 0;
    if (ea < 0.0005f && (en < 0.0005f || nz < 0.001f))
        v->on = 0;
}

void e_choke(int t, int group, int but)
{
    int k;
    for (k = 0; k < NEV; k++) {
        e_voice *v = &EV[t][k];
        if (v->on && v->kind == K_DRUM && v->slot != but && v->fade == 0 && (int)(P.t[t].slot[v->slot & 15].strip[PS_CHOKE] + 0.5f) == group)
            v->fade = 1;
    }
}

int e_render(int t, float *l, float *r, int n)
{
    const fd_track *tr = &P.t[t];
    static float ph[FD_NT];
    int k, live = 0;
    if (tr->type == TY_SYNTH && tr->engine == EN_FM) {  /* the vibrato, one for the track, a value a block */
        ph[t] += expmap(0.1f, 12, tr->synth[FM_LRATE]) * (float)n / FD_SR;
        if (ph[t] >= 1) ph[t] -= 1;
        g_lfo[t] = sinf(2 * PI * ph[t]);
    }
    for (k = 0; k < NEV; k++) {
        e_voice *v = &EV[t][k];
        if (!v->on)
            continue;
        live++;
        if (v->kind == K_DRUM) {                        /* by itself, for the rack to route (dsp.c, d_pad_out) */
            static float one[2][64];
            const int m = n > 64 ? 64 : n, slot = v->slot;
            memset(one[0], 0, sizeof(float) * (size_t)m), memset(one[1], 0, sizeof(float) * (size_t)m);
            drum_render(v, one[0], one[1], m);
            d_pad_out(t, slot, one[0], one[1], m);
        }
        else if (v->kind == K_PLUCK) pluck_render(t, v, l, r, n);
        else fm_render(t, v, l, r, n);
    }
    return live;
}
