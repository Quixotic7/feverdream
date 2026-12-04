/* The sound, phase 1. TEMPORARY: a very basic subtractive synth and a very basic sampler, there so that the
 * instrument can be played while its real devices are designed. Both sit behind the calls in core.h (d_*), read
 * their values from the parameter tables in devices.c, and take a step's locks as a voice's own copy of a value. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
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
    float lv[SY_NP];
} syn_voice;

typedef struct {
    syn_voice v[NSV];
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
    double gb[2];                                       /* STRETCH: where each of its two grains began reading */
    float gph, glen;                                    /* .. how far through the first grain is (the second is half a grain on), and a grain's frames */
    float pun, punc;                                    /* PUNCH: how much louder it is now, and what is left of that a frame later */
    float shc, shr, shv, shq;                           /* 8-BIT: its clock, the clock's step, the frame it holds, and how many levels a side */
    float fph, fdp;                                     /* FM, RING MOD, SUB OSC: its oscillator's place in its turn, and the step */
    float fol, nlp, nlc;                                /* SUB OSC, NOISE: how loud the sound is now; the noise's filter and how far it lets through */
    float lph, lrnd;                                    /* the LFO: its place in its turn, and the level RANDOM holds */
} smp_voice;

typedef struct { smp_voice v[NMV]; uint32_t age; } smp_t;

static smp_t SMP[FD_NT];
static sample_t SAM[FD_NT][FD_NSLOT];
static sample_t BUILT[FD_NBUILTIN];
static float g_meter[FD_NT + 1], g_gl[FD_NT], g_gr[FD_NT];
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
    for (k = 0; k < NSV; k++) {
        syn_voice *v = &s->v[k];
        float fa, fd, fs, fr, aa, ad, as, ar, cut, res, g, kq, a1, a2, a3, amp, mix, sub, noise, det, pw, glide, pitchmod;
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
        kq = 2.0f - 1.94f * res;
        a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
        amp = SP(SY_LEVEL) * SP(SY_LEVEL) * (1 - SP(SY_VEL) + SP(SY_VEL) * v->vel) * 0.5f;
        for (i = 0; i < n; i++) {
            float f, dt, x, v1, v2, v3;
            v->freq += (v->target - v->freq) * glide;
            f = v->freq * pitchmod;
            dt = f / FD_SR;
            v->ph1 += dt;
            if (v->ph1 >= 1) v->ph1 -= 1;
            x = osc(w1, v->ph1, dt, pw) * (1 - mix);
            {
                const float dt2 = dt * det * (oct2 >= 0 ? (float)(1 << oct2) : 1.0f / (float)(1 << -oct2));
                v->ph2 += dt2;
                if (v->ph2 >= 1) v->ph2 -= 1;
                x += osc(w2, v->ph2, dt2, pw) * mix;
            }
            if (sub > 0) {
                v->phs += dt * 0.5f;
                if (v->phs >= 1) v->phs -= 1;
                x += (v->phs < 0.5f ? 1.0f : -1.0f) * sub;
            }
            if (noise > 0)
                x += frand() * noise;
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
            x = v2 * v->aenv * amp;
            l[i] += x;
            r[i] += x;
        }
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
            v->target = f, v->pitch = pitch, v->gate = 1;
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
    memset(v, 0, sizeof *v);
    v->on = 1, v->gate = 1, v->pitch = pitch, v->vel = (float)vel / 127.0f, v->age = ++s->age;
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
                if (s->v[k].on)
                    s->v[k].mask |= 1u << i, s->v[k].lv[i] = lv[i];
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
    if (!best)
        return -1;
    *out = what == 2 ? best->aenv : best->fenv;
    return what == 2 ? best->astage : best->fstage;
}
static const fd_inclass C_SUB = { DT_SUB, sizeof(syn_t), syn_on, syn_off, syn_all_off, syn_run, syn_lock, syn_peek, 0 };
extern const fd_inclass E_FM, E_PLUCK, E_MULTI, E_TONE, E_ELASTI;
void mu_bind(void *state, int t);
void mu_unbind(void *state);
void mu_tick(void);

/* ------------------------------------------------------------------ a track's instrument
 * A synth track holds one instrument, and its state is that device's own: it is found by the device's id, so another
 * instrument put on the track is another state, taken from memory made ready by another thread (pool.c). Until it has
 * come the track is silent. The Drum Rack, the sampler and the loop player are the engine's own and are not here. */
typedef struct { uint32_t id; const fd_inclass *cls; void *st; } in_at;
static in_at PLT[FD_NT];
static const fd_inclass *class_of(const fd_track *k) { return k->type != TY_SYNTH ? 0 : k->engine >= EN_N ? r_inclass(k->engine) : k->engine == EN_FM ? &E_FM : k->engine == EN_PLUCK ? &E_PLUCK : k->engine == EN_TONE ? &E_TONE : k->engine == EN_ELASTI ? &E_ELASTI : k->engine == EN_MULTI ? &E_MULTI : &C_SUB; }
void (*d_drop_hook)(const fd_inclass *c, void *state);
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
        if (d_drop_hook)
            d_drop_hook(q->cls, q->st);
        d_trash(q->st), q->st = 0;
    }
    q->cls = c, q->id = k->id_src;
    if (c && !q->st)
        q->st = pool_take(pool_of(c->state_size));
    if (c == &E_MULTI && q->st)
        mu_bind(q->st, t);                              /* which track's instrument it plays: MULTI's recordings are the track's, not the state's */
    if (c == &E_ELASTI && q->st)
        el_bind(q->st, t);                              /* .. and whose sound an ELASTICAT reads */
    return q;
}
int d_plan(void)
{
    int t, waiting = 0;
    for (t = 0; t < FD_NT; t++) {
        const in_at *q = inst(t);
        waiting |= q->cls && !q->st;
    }
    return waiting;
}
int d_states(void)                                      /* how many instruments hold state now */
{
    int t, n = 0;
    for (t = 0; t < FD_NT; t++)
        n += PLT[t].st != 0;
    return n;
}
int d_waiting(void)                                     /* 1: an instrument's memory has not come yet. Only looks: any thread may ask */
{
    int t, w = 0;
    for (t = 0; t < FD_NT; t++)
        w |= PLT[t].cls && !PLT[t].st;
    return w;
}
static fd_inctx ctx_of(int t)
{
    const fd_inctx x = { FD_SR, P.bpm, 0, P.t[t].synth };
    return x;
}
/* a step's locks on one device: a bit a value, and what each is locked at */
static uint32_t locks_of(const fd_clip *c, int step, uint32_t id, float *lv, uint32_t w[FD_NINSTV / 32])
{
    int i, any = 0;
    memset(w, 0, sizeof(uint32_t) * (FD_NINSTV / 32));
    for (i = 0; c && i < c->nl; i++)
        if (c->l[i].step == step && c->l[i].inst == id && c->l[i].param < FD_NINSTV)
            w[c->l[i].param >> 5] |= 1u << (c->l[i].param & 31), lv[c->l[i].param] = c->l[i].v, any = 1;
    (void)any;
    return w[0];                                        /* the first 32 as one word; all of them are in w */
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
static void smp_render(int t, float *l, float *r, int n)
{
    smp_t *s = &SMP[t];
    const int kit = P.t[t].type == TY_KIT;
    int k, i;
    for (k = 0; k < NMV; k++) {
        smp_voice *v = &s->v[k];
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
            float p[SM_NP], lv[SM_NP];
            uint32_t lm;
            int j, turned = 0;
            memcpy(lv, v->mo, sizeof lv);               /* .. and what follows a source: the note's own part, and where the hand has the wheels now */
            lm = (P.t[t].nmap ? md_live(t, m_src_inst(&P.t[t], v->slot), lv, SM_NP) : 0) | v->mm;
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
        for (i = 0; i < n; i++) {
            const int ip = (int)v->pos;
            float x, y = 0;
            v->vel += (v->velt - v->vel) * 0.004f, v->gl += (v->glt - v->gl) * 0.004f, v->gr += (v->grt - v->gr) * 0.004f;
            if (ip < v->start || ip >= v->end - 1 || (v->life > 0 && (v->life -= 1) <= 0)) {
                v->on = 0;
                break;
            }
            if (v->fx != SFX_STRETCH) {
                const float fr = (float)(v->pos - ip);
                x = sm->d[ip] + (sm->d[ip + 1] - sm->d[ip]) * fr;
                if (sr)
                    y = sr[ip] + (sr[ip + 1] - sr[ip]) * fr;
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
                        v->gb[gi] = v->pos;
                    rd = v->gb[gi] + (v->rev ? -1.0 : 1.0) * (double)(ph * v->glen) * gstep;
                    rd = rd < 0 ? 0 : rd > sm->n - 2 ? sm->n - 2 : rd, ir = (int)rd;
                    x += (sm->d[ir] + (sm->d[ir + 1] - sm->d[ir]) * (float)(rd - ir)) * (1.0f - fabsf(2 * ph - 1));
                    if (sr)
                        y += (sr[ir] + (sr[ir + 1] - sr[ir]) * (float)(rd - ir)) * (1.0f - fabsf(2 * ph - 1));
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
                    const float z = sm->d[iq] + (sm->d[iq + 1] - sm->d[iq]) * (float)(q - iq);
                    x += (z - x) * f;
                    if (sr)
                        y += (sr[iq] + (sr[iq + 1] - sr[iq]) * (float)(q - iq) - y) * f;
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
    if (c)
        for (i = 0; i < c->nl; i++)
            if (c->l[i].step == step && c->l[i].inst == m_src_inst(tr, slot) && c->l[i].param < SM_NP)
                p[c->l[i].param] = c->l[i].v, mask |= 1u << c->l[i].param;
    mm = md_offs(mo, SM_NP);                            /* what follows a source (docs/M0-AUDIT.md 80): the note's own part is kept with the voice, the hand's is asked again each stretch */
    memcpy(lv, mo, sizeof lv);
    lm = mm | md_live(t, m_src_inst(tr, slot), lv, SM_NP);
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
    v->on = 1, v->gate = 1, v->slot = slot, v->pitch = pitch, v->age = ++s->age, v->mask = mask;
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
typedef struct {
    lp_head h[2];
    int clip, slot, armed, c, n;
    double end, tpf, last;
} lp_t;
static lp_t LP[FD_NT];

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
    const float *v = P.t[t].synth;
    const float level = v[LP_LEVEL] * v[LP_LEVEL] * 1.5625f;
    const fd_clip *c = z->armed && z->c >= 0 ? &P.t[t].clip[z->c] : 0;
    const int slot = c ? c->au - 1 : -1;
    const sample_t *sm = slot >= 0 && slot < FD_NPAD ? &SAM[t][slot] : 0;
    int i, k;
    if (sm && sm->d && sm->n > 16 && c->len > 0) {
        const int mode = (int)(v[LP_MODE] + 0.5f) % LM_N, rev = v[LP_REV] > 0.5f;
        const double a = c->as < 0 ? 0 : c->as > 0.999f ? 0.999f : c->as, b = c->ae <= a ? 1 : c->ae > 1 ? 1 : c->ae;
        const double s = a * sm->n, e = b * sm->n, len = e - s > 8 ? e - s : 8;
        const double loop = (double)c->len * FD_SPEED_TICKS[c->speed & 7];
        const double t1 = z->end, t0 = t1 - z->n * z->tpf > 0 ? t1 - z->n * z->tpf : 0;
        const double nat = (double)sm->rate / FD_SR * pow(2.0, (double)lroundf(v[LP_PITCH]) / 12.0);
        const int fresh = z->clip != z->c || z->slot != slot || t1 < z->last;
        lp_head *h = &z->h[0];
        if (mode == LM_REPITCH) {                       /* the stretch lasts the clip's length, whatever that does to its pitch */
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
            if (h->on && h->dg >= 0 && (h->left > 1e17 || h->rev != rev))     /* REPITCH's head, or one read the other way: let down */
                lp_down(z);
            for (; u * st < t1; u += 1) {
                const double at = fmod(u * st, loop) / loop * len;
                int wait = (int)((u * st - t0) / z->tpf);
                wait = wait < 0 ? 0 : wait >= z->n ? z->n - 1 : wait;
                lp_start(z, slot, s, e, rev, at, nat, (mode == LM_FREE ? len : st / loop * len) * gate, wait);
            }
        }
        z->clip = z->c, z->slot = slot, z->last = t1;
    } else
        lp_down(z);
    z->armed = 0;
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
            y *= h->g * level * edge;
            l[i] += y, r[i] += y;
            h->pos += h->inc, h->left -= h->inc;
            if (h->left <= LP_DOWN * h->inc && h->dg >= 0)      /* its piece is nearly played: down before the next one's sound is reached */
                h->dg = -1.0f / LP_DOWN;
        }
    }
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
static float strip_now(int t, const fd_slot *ps, int id, const fd_clip *c, int step)
{
    float v = ps->strip[id], add[PS_NP] = { 0 };
    int i;
    for (i = 0; c && i < c->nl; i++)
        if (c->l[i].step == step && c->l[i].inst == ps->sid && c->l[i].param == id)
            return c->l[i].v < 0 ? 0 : c->l[i].v > 1 ? 1 : c->l[i].v;
    if (P.t[t].nmap && (md_live(t, ps->sid, add, PS_NP) >> id & 1u))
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
static void lay_one(int t, int slot, int pitch, int vel, float share, const fd_clip *c, int step)
{
    const fd_track *tr = &P.t[t];
    g_lhits[t][slot]++;
    md_note(t, slot, tr->slot[slot].id, &vel);
    if (tr->slot[slot].src == SRC_DRUM) e_drum(t, slot, vel, share, c, step);
    else smp_on(t, slot, pitch, vel, share, c, step);
}
/* the pad's own pitch as this hit finds it: what its step locked, else where it stands. Semitones */
static float pad_semis(const fd_slot *ps, const fd_clip *c, int step)
{
    float v = ps->strip[PS_PITCH];
    int i;
    for (i = 0; c && i < c->nl; i++)
        if (c->l[i].step == step && c->l[i].inst == ps->sid && c->l[i].param == PS_PITCH)
            v = c->l[i].v;
    return v < -48 ? -48 : v > 48 ? 48 : v;
}
static void kit_hit(int t, int pad, int pitch, int vel, const fd_clip *c, int step, int only);
/* only: under 0, the pad as it is played; else that one of its layers by itself, whole, whatever the mode */
static void kit_on(int t, int pad, int pitch, int vel, const fd_clip *c, int step, int only)
{
    const float was = fd_kit_semis;
    fd_kit_semis += pad_semis(&P.t[t].slot[pad], c, step);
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
    if (group)                                          /* its choke group's other pads fall silent */
        smp_choke(t, group, pad), e_choke(t, group, pad), sq_drop(t, (pad + 1) * 64 + (group & 63));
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

void d_note_on(int t, int pitch, int vel, const fd_clip *c, int step, int slide)
{
    const fd_track *tr = &P.t[t];
    if (tr->type == TY_AUDIO || tr->type == TY_EMPTY)   /* no notes: its clips are sound already. Or no instrument to play them */
        return;
    if (tr->type == TY_SYNTH) {
        const in_at *q = inst(t);
        if (q->st) {
            float lv[FD_NINSTV], add[FD_NINSTV];
            uint32_t lw[FD_NINSTV / 32], lm = locks_of(c, step, tr->id_src, lv, lw), mm;
            int i;
            md_note(t, 0, tr->id_src, &vel);            /* what follows a source lands where the source puts it, for this note (docs/M0-AUDIT.md 80): as a lock would, and a step's own lock comes first */
            if (tr->engine == EN_TONE || tr->engine == EN_ELASTI) {     /* more values than 32: a bit for each of them. (Only a value that turns smoothly is mapped, and those are kept 0..1 here as everywhere) */
                uint32_t mw[FD_NINSTV / 32];
                md_wide(t, tr->id_src, add, FD_NINSTV, mw);
                for (i = 0; i < FD_NINSTV; i++)
                    if (((mw[i >> 5] & ~lw[i >> 5]) >> (i & 31)) & 1u) {
                        const float v = tr->synth[i] + add[i];
                        lv[i] = v < 0 ? 0 : v > 1 ? 1 : v, lw[i >> 5] |= 1u << (i & 31);
                    }
                lm = lw[0];
            } else {
                mm = md_offs(add, SY_NP), mm |= md_live(t, tr->id_src, add, SY_NP);
                for (i = 0; i < SY_NP && mm; i++)
                    if (((mm & ~lm) >> i) & 1u) {
                        const float v = tr->synth[i] + add[i];
                        lv[i] = v < 0 ? 0 : v > 1 ? 1 : v, lm |= 1u << i;
                    }
                lw[0] = lm;
            }
            {
                const fd_noteon on = { pitch, vel, slide, lm, lv, lw };
                const fd_inctx x = ctx_of(t);
                q->cls->note_on(q->st, &x, &on);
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
    if (P.t[t].type == TY_SYNTH) {
        const in_at *q = inst(t);
        const fd_inctx x = ctx_of(t);
        if (q->st)
            q->cls->note_off(q->st, &x, pitch);
    } else
        smp_off(t, pitch);
}

void d_all_off(int t)
{
    int k;
    if (PLT[t].st)                                      /* whatever instrument holds state for the track, even one about to give way */
        PLT[t].cls->all_off(PLT[t].st);
    lp_down(&LP[t]);
    sq_drop(t, -1);
    x_lock_clear(t);                                    /* nothing a step locked on its effects outlives the notes */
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

/* a step that holds locks and no note: the sounding voices take the values, where the instrument can */
void d_trigless(int t, const fd_clip *c, int step)
{
    const in_at *q = inst(t);
    float lv[FD_NINSTV];
    uint32_t m, lw[FD_NINSTV / 32];
    if (P.t[t].type == TY_KIT) {                        /* a kit: each lock goes to the sampler voices its pad or layer is sounding, and is theirs until they end */
        int i, k;
        for (i = 0; i < c->nl; i++) {
            if (c->l[i].step != step || c->l[i].param >= SM_NP || c->l[i].param == SM_MODE || c->l[i].param == SM_REV)
                continue;
            for (k = 0; k < NMV; k++) {
                smp_voice *v = &SMP[t].v[k];
                const int pad = v->on ? m_slot_pad(&P.t[t], v->slot) : -1;
                float p[SM_NP];
                int j, struck = 0;
                if (pad < 0 || m_src_inst(&P.t[t], v->slot) != c->l[i].inst)
                    continue;
                for (j = 0; j < c->nn && !struck; j++)
                    struck = c->n[j].step == step && c->n[j].pitch == 36 + pad;
                if (struck)
                    continue;                           /* (its pad has a note here: that note takes the lock) */
                memcpy(p, v->p, sizeof p);
                p[c->l[i].param] = c->l[i].v, v->mask |= 1u << c->l[i].param;
                smp_set(v, &SAM[t][v->slot], p, 0);
            }
        }
        return;
    }
    if (!q->st || (!q->cls->lock && !q->cls->lockw))
        return;
    m = locks_of(c, step, P.t[t].id_src, lv, lw);
    if (q->cls->lockw) {
        if (locks_any(lw))
            q->cls->lockw(q->st, lw, lv);
    } else if (m)
        q->cls->lock(q->st, m, lv);
}

float d_live(int t, int id)
{
    const in_at *q = inst(t);
    const fd_inctx x = ctx_of(t);
    float v = (float)id;
    if (!q->st || !q->cls->peek || !q->cls->peek(q->st, &x, 0, &v))    /* only an instrument that shows its newest voice is read back */
        return dev_get(t, DV_SOUND, id);
    return v;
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
void d_scope(int t, float out[FD_SCOPE])
{
    int i;
    for (i = 0; i < FD_SCOPE; i++)
        out[i] = g_scope[t][(g_sw + i) & (FD_SCOPE - 1)];
}
int d_voices(void) { return g_voices; }
static float g_click_lv = 0.35f;
void d_click_level(int which) { g_click_lv = which <= 0 ? 0.14f : which == 1 ? 0.35f : 0.7f; }
void d_click(int accent) { g_click = 1300, g_click_acc = accent; }

/* Routes between tracks (docs/M0-AUDIT.md 17). A track's sound goes to the master, or into another track's sound
 * input, before that track's effects. What plays is g_out: where each track's sound is going now. When the project
 * says somewhere else, the track's sound is first let down over ROUTE_FADE samples where it is, then moved, then
 * let up again, so a route changed while playing does not click. The order the tracks are made in follows g_out:
 * a track is made before the one it feeds. All of it is bounded: eight tracks, a fixed set of buffers. */
#define ROUTE_FADE 128
static float IN[FD_NT][2][MAXN], g_rf[FD_NT] = { 1, 1, 1, 1, 1, 1, 1, 1 };
static uint8_t g_out[FD_NT], g_order[FD_NT] = { 0, 1, 2, 3, 4, 5, 6, 7 }, g_fed[FD_NT];
static int want_out(int t) { const int o = P.t[t].out_to; return o > 0 && o <= FD_NT && o - 1 != t ? o : 0; }
static void order_make(void)                            /* the deepest first: a track before whatever its sound passes through */
{
    int depth[FD_NT], t, u, g, d, n = 0;
    for (t = 0; t < FD_NT; t++)
        for (depth[t] = 0, u = t, g = FD_NT; g_out[u] && g--; u = g_out[u] - 1)
            depth[t]++;
    for (d = FD_NT; d >= 0; d--)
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
void d_render(float *l, float *r, int n)
{
    float tl[MAXN], tr[MAXN];
    int t, i, oi, moved = 0;
    if (n > MAXN)
        n = MAXN;
    for (t = 0; t < FD_NT; t++)                         /* a track whose sound has been let all the way down goes its new way now */
        if (g_out[t] != want_out(t) && g_rf[t] <= 0)
            g_out[t] = (uint8_t)want_out(t), moved = 1;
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
        const int quiet = !q_open(t), leaving = g_out[t] != want_out(t);
        float *const ol = g_out[t] ? IN[g_out[t] - 1][0] : l, *const orr = g_out[t] ? IN[g_out[t] - 1][1] : r;
        const float g = quiet ? 0 : (k->level * 1.25f) * (k->level * 1.25f);
        const float wl = g * cosf(k->pan * PI * 0.5f) * 1.414f, wr = g * sinf(k->pan * PI * 0.5f) * 1.414f;
        const float dl = (wl - g_gl[t]) / (float)n, dr = (wr - g_gr[t]) / (float)n;
        float pk = 0;
        memset(tl, 0, sizeof(float) * (size_t)n);
        memset(tr, 0, sizeof(float) * (size_t)n);
        if (k->type == TY_KIT) {
            memset(KB, 0, sizeof KB);
            g_padgain[t] = g;                           /* what a pad's own send is scaled by: the track's fader */
        }
        if (k->type == TY_SYNTH) {                      /* its instrument, handed its state and its values */
            const in_at *q = inst(t);
            const fd_inctx x = ctx_of(t);
            if (q->st)
                g_voices += q->cls->render(q->st, &x, tl, tr, n);
        } else if (k->type == TY_AUDIO)
            lp_render(t, tl, tr, n);
        else
            smp_render(t, tl, tr, n);
        if (k->type == TY_KIT)
            g_voices += e_render(t, tl, tr, n);         /* its pads' drum synths */
        if (g_fed[t])                                   /* what other tracks send into this one: in before its effects */
            for (i = 0; i < n; i++)
                tl[i] += IN[t][0][i], tr[i] += IN[t][1][i];
        if (k->ain) {                                   /* the sound coming in from outside, let into this track the same way: to be heard through its effects */
            const float *il, *ir;
            if (rc_in(&il, &ir)) {
                const float *a = k->ain == 3 ? ir : il, *b = k->ain == 2 ? il : ir;
                for (i = 0; i < n; i++)
                    tl[i] += a[i], tr[i] += b[i];
            }
        }
        if (k->type == TY_KIT) {                        /* the chain once, each entry point's pads let in at their place */
            int s;
            for (i = 0; i < n; i++)
                tl[i] += KB[0][0][i], tr[i] += KB[0][1][i];
            for (s = 0; s < FD_NINS; s++) {
                x_insert_one(t, s, tl, tr, n);
                for (i = 0; i < n; i++)
                    tl[i] += KB[s + 1][0][i], tr[i] += KB[s + 1][1][i];
            }
        } else
            x_insert(t, tl, tr, n);
        for (i = 0; i < n; i++) {
            const float a = tl[i] * (g_gl[t] += dl), b = tr[i] * (g_gr[t] += dr);
            const float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
            if (m > pk)
                pk = m;
            tl[i] = a, tr[i] = b;
            if (!leaving && g_rf[t] >= 1)
                ol[i] += a, orr[i] += b;
            else {                                      /* on its way to another place, or just arrived: let down, or let up */
                g_rf[t] += leaving ? -1.0f / ROUTE_FADE : 1.0f / ROUTE_FADE;
                g_rf[t] = g_rf[t] < 0 ? 0 : g_rf[t] > 1 ? 1 : g_rf[t];
                ol[i] += a * g_rf[t], orr[i] += b * g_rf[t];
            }
        }
        if (g_out[t])
            g_fed[g_out[t] - 1] = 1;
        for (i = 0; i < n; i += 2)                      /* for the pictures: before the fader, so a quiet track still shows */
            g_scope[t][(g_sw + i / 2) & (FD_SCOPE - 1)] = g_gl[t] + g_gr[t] > 0.001f ? (tl[i] + tr[i]) / (g_gl[t] + g_gr[t]) : 0;
        for (i = 0; i < 2; i++)                         /* after the fader, to return A and return B */
            x_send(i, tl, tr, k->send[i], n);
        g_meter[t] = pk > g_meter[t] ? pk : g_meter[t] * 0.985f;
    }
    x_mix(l, r, n);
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
        const float mg = (P.master * 1.25f) * (P.master * 1.25f);
        float pk = 0;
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
            /* the way out: a soft ceiling. The limiter the design asks for is still to do */
            a = a > 1 ? 1 : a < -1 ? -1 : a;
            b = b > 1 ? 1 : b < -1 ? -1 : b;
            a = 1.5f * a - 0.5f * a * a * a;
            b = 1.5f * b - 0.5f * b * b * b;
            l[i] = a, r[i] = b;
        }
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

void d_init(void)
{
    el_setup();
    tn_setup();                                         /* FM TONE's values are described from its engine's tables, once */
    {
        int t;
        for (t = 0; t < FD_NT; t++)                     /* not on the thread that makes the sound: an instrument's state is simply freed */
            free(PLT[t].st);
        memset(PLT, 0, sizeof PLT);
        pool_of(sizeof(syn_t)), pool_of(E_FM.state_size), pool_of(E_PLUCK.state_size), pool_of(E_TONE.state_size), pool_of(E_ELASTI.state_size);
    }
    memset(SMP, 0, sizeof SMP);
    md_init();
    memset(LP, 0, sizeof LP);
    memset(g_miss, 0, sizeof g_miss);
    memset(g_gl, 0, sizeof g_gl), memset(g_gr, 0, sizeof g_gr), memset(g_meter, 0, sizeof g_meter);     /* the faders come up from nothing, as at the very first start: an engine begun again sounds as one begun once */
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
    if (p[SM_SNAP] > 0.5f)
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
    if (frames > (long)rate * 60)
        frames = (long)rate * 60;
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

/* a WAV file: PCM 8, 16, 24 or 32 bits or 32-bit float, any channels, folded to one. At most a minute is kept. Or
 * an AIFF file (above) */
int d_sample_load(int t, int slot, const char *path)
{
    FILE *f;
    uint8_t h[12], ck[8], fmt[40];
    sample_t s, old;
    int fmt_tag = 0, ch = 0, bits = 0, rate = 0, have = 0;
    const char *base;
    char file[520];
    if (!strncmp(path, "builtin:", 8)) {
        d_sample_builtin(t, slot, atoi(path + 8));
        return 1;
    }
    memset(&s, 0, sizeof s);
    if (!fd_host_file(path, file, sizeof file) || !(f = fopen(file, "rb")))      /* the file its reference means, if this host has one */
        return 0;
    if (fread(h, 1, 12, f) != 12) {
        fclose(f);
        return 0;
    }
    if (!memcmp(h, "FORM", 4) && (!memcmp(h + 8, "AIFF", 4) || !memcmp(h + 8, "AIFC", 4))) {
        if (!load_aiff(f, h[11] == 'C', &s, P.t[t].type != TY_AUDIO))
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
            if (frames > (long)rate * 60)
                frames = (long)rate * 60;
            if (frames < 2 || (fmt_tag != 1 && fmt_tag != 3) || ch > 8 || rate < 1000)
                break;
            raw = malloc((size_t)frames * (size_t)(ch * bps));
            keep2 = ch >= 2 && P.t[t].type != TY_AUDIO;       /* two channels kept as two, but for an audio track's clip, which plays one */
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
float d_sample_peak_in(int t, int slot, int i, int n, float from, float to)
{
    const sample_t *s = &SAM[t][slot];
    float pk = 0;
    int a, b, k, stp, f0, f1;
    if (!s->d || n < 1)
        return 0;
    from = from < 0 ? 0 : from > 1 ? 1 : from, to = to < from ? from : to > 1 ? 1 : to;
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
