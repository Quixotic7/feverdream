/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The starter engines past the sub synth and the sampler (dsp.c): a two-modulator FM voice, a plucked string, and the
 * drum synth a kit pad can hold. FM and the string are instruments written to the device interface (device.h): each
 * is a block of state holding its own eight voices, handed to it with its values; it knows nothing of tracks.
 * The drum synth is the Drum Rack's, and its voices are still kept a track each (the rack is the engine's own).
 * A voice takes a step's locks as its own copy of a value. Nothing here allocates. */
#include <math.h>
#include <string.h>

#include "core.h"
#include "device.h"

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
    float lp[2], peak, amp0, uni0;                      /* (amp0, uni0: its level and the second string's at the last stretch's end) */
    float t, ph, mph[6], nlp, dp[DR_NP], gl, gr;        /* the drum: its clock, phases, noise filter, values, pan */
    float fade;                                         /* the drum, choked: what is left of it, falling; 0: not choked */
    float dl[2], dlc[2], dlf[2];                        /* the string: each line's length, and the damping and pitch it was worked out for */
    int ch;                                             /* the place its note's own bend and pressure are at (core.h, md_ch: 807); 0 none */
    uint32_t hid;                                       /* its note's number (core.h, md_nid); 0 once it has gone on to another key */
    float mo[DR_NP];                                    /* the drum: what this hit's own sources add to its values, how hard and the random ones (a bit each in mm): 811 */
    uint32_t mm;
} e_voice;

typedef struct { e_voice v[NEV]; float lfo, lfo_ph; e_voice gh; int ghn; } ev_t;     /* (gh: an FM voice taken for a new note, fading out over ghn frames more: DEVICES-PLAN 7.5) */
#define TAKE_FADE 132                   /* 3 ms */     /* FM's state: its voices and its vibrato; and the head of the string's and of a rack's drums */
typedef struct { ev_t e; float line[NEV][2][PLN]; } pluck_t;    /* the string's: its voices, and two lines a voice */
static ev_t DRUMS[FD_NT];                               /* the racks' drum voices */
#define NDG 4
static e_voice DGH[FD_NT][NDG];                         /* .. and those a pad struck again took from: each fades out beside the new hit, not cut (docs/M0-AUDIT.md 173) */
static uint32_t g_age, g_rng = 9001;

static float frand(void)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return (float)(int32_t)g_rng / 2147483648.0f;
}
static float expmap(float lo, float hi, float v) { return lo * powf(hi / lo, v < 0 ? 0 : v > 1 ? 1 : v); }
static float env_coef(float ms) { return 1.0f - expf(-3.0f / (ms * 0.001f * FD_SR)); }

void e_init(void) { memset(DRUMS, 0, sizeof DRUMS), memset(DGH, 0, sizeof DGH), g_rng = 9001, g_age = 0; }     /* (the noise begun again too: an engine begun again plucks as one begun once) */

static e_voice *take(ev_t *z, int kind, int slot)
{
    e_voice *v = 0, *const EV = z->v;
    int k;
    for (k = 0; k < NEV && kind == K_DRUM; k++)         /* a pad struck again takes its own voice back */
        if (EV[k].on && EV[k].kind == K_DRUM && EV[k].slot == slot)
            v = &EV[k];
    for (k = 0; k < NEV && !v; k++)
        if (!EV[k].on)
            v = &EV[k];
    if (!v)
        for (k = 0; k < NEV; k++)                       /* else one let go, else the oldest */
            if (!EV[k].gate && (!v || EV[k].age < v->age))
                v = &EV[k];
    if (!v)
        for (v = &EV[0], k = 1; k < NEV; k++)
            if (EV[k].age < v->age)
                v = &EV[k];
    if (kind == K_FM && v->on && v->aenv > 0.0005f)     /* still sounding: it fades out beside the new note, not cut */
        z->gh = *v, z->ghn = TAKE_FADE;
    memset(v, 0, sizeof *v);
    v->on = 1, v->gate = 1, v->kind = kind, v->slot = slot, v->age = ++g_age;
    return v;
}

#define SP(i) ((v->mask >> (i)) & 1u ? v->lv[i] : base[i])

/* a note begins on FM or on the string: a voice, with the step's locks as its own values */
static e_voice *voice_on(ev_t *z, int kind, const fd_noteon *q)
{
    e_voice *v = take(z, kind, 0);
    int i;
    v->pitch = q->pitch, v->vel = (float)q->vel / 127.0f, v->ch = q->chan, v->hid = md_nid;
    v->freq = 440.0f * powf(2.0f, (float)(q->pitch - 69) / 12.0f);
    v->ienv = 1;
    v->mask = q->lockmask;
    for (i = 0; i < SY_NP && q->lockmask; i++)
        if ((q->lockmask >> i) & 1u)
            v->lv[i] = q->lockv[i];
    return v;
}
static void fm_on(void *state, const fd_inctx *x, const fd_noteon *q) { (void)x; voice_on(state, K_FM, q); }
static void pluck_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    pluck_t *z = state;
    const float *base = x->v;
    e_voice *v = voice_on(&z->e, K_PLUCK, q);
    int i;
    {                                                   /* the pluck: a burst of noise, as bright as TONE, picked at POS */
        const int k = (int)(v - z->e.v);
        const float tb = SP(PL_TONE) + SP(PL_VTONE) * v->vel * v->vel * (1 - SP(PL_TONE));      /* V>TONE: a hard key's pick brighter; at 0, as bright as TONE */
        const float tone = 0.04f + 0.96f * tb * tb, amp = 0.25f + 0.75f * v->vel * SP(PL_VEL) + 0.75f * (1 - SP(PL_VEL));
        int s;
        for (s = 0; s < 2; s++) {
            const float f = v->freq * (s ? powf(2.0f, SP(PL_DETUNE) * 40.0f / 1200.0f) : 1.0f) * exp2f(md_b1(v->ch) / 12);     /* (struck while bent: a burst as long as the line is) */
            const int n = (int)(FD_SR / f) < PLN - 4 ? (int)(FD_SR / f) : PLN - 4;
            const int pos = (int)((0.04f + 0.46f * SP(PL_POS)) * (float)n);
            float *b = z->line[k][s] + PLN - n, lp = 0;     /* just behind where the string starts writing */
            memset(z->line[k][s], 0, sizeof(float) * PLN);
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
void e_lane(int t, uint32_t inst, int param, float v, int rel)
{
    int i;
    for (i = 0; i < NEV && param < DR_NP; i++) {
        e_voice *o = &DRUMS[t].v[i];
        if (o->on && o->kind == K_DRUM && P.t[t].slot[o->slot & (FD_NSLOT - 1)].id == inst) {
            if (rel) o->mask &= ~(1u << param);
            else o->dp[param] = v, o->mask |= 1u << param;
        }
    }
}
static void drum_by(e_voice *v, const float *base, const float *add, uint32_t m)     /* its values from where they stand and what is added to those of m, but for the ones a lock holds */
{
    int i;
    for (i = 0; i < DR_NP; i++)
        if (!((v->mask >> i) & 1u)) {
            const float x = (m >> i) & 1u ? base[i] + add[i] : base[i];
            v->dp[i] = !((m >> i) & 1u) ? x : x < 0 ? 0 : x > 1 ? 1 : x;
        }
}
void e_drum(int t, int slot, int vel, float share, const fd_clip *c, int step)
{
    e_voice *v;
    int i;
    for (i = 0; i < NEV; i++) {                         /* the pad's last hit, still sounding: kept to one side, to fade */
        const e_voice *o = &DRUMS[t].v[i];
        if (o->on && o->kind == K_DRUM && o->slot == slot) {
            e_voice *g = &DGH[t][0];
            int j;
            for (j = 1; j < NDG; j++)                   /* in a free place, else the one furthest gone */
                if (g->on && (!DGH[t][j].on || DGH[t][j].fade < g->fade))
                    g = &DGH[t][j];
            *g = *o;
            if (g->fade == 0)
                g->fade = 1;
        }
    }
    v = take(&DRUMS[t], K_DRUM, slot);
    memcpy(v->dp, P.t[t].slot[slot].d, sizeof v->dp);
    md_mod(t, P.t[t].slot[slot].id, v->dp, DR_NP);      /* where the track's modulators have it now; a lock over that */
    {
        fd_lock ek[FD_NL];
        const int en = d_locks_now(t, c, step, ek);
        for (i = 0; i < en; i++)
            if (ek[i].inst == P.t[t].slot[slot].id && ek[i].param < DR_NP)
                v->dp[ek[i].param] = ek[i].v, v->mask |= 1u << ek[i].param;
    }
    {                                                   /* what follows a source lands where the source puts it, for this note (docs/M0-AUDIT.md 80) */
        float add[DR_NP];                               /* .. the hit's own part kept with the voice, the hand's asked again each stretch, as a sample's is (811) */
        v->mm = md_offs(v->mo, DR_NP);
        d_now_note(t, P.t[t].slot[slot].id, c, step, v->mo, DR_NP, 0);
        memcpy(add, v->mo, sizeof add);
        drum_by(v, v->dp, add, v->mm | md_live(t, P.t[t].slot[slot].id, add, DR_NP, pad_ch(t, slot)));
    }
    if (fd_kit_semis != 0)                              /* struck off its pitch by hand: this hit's own, as a lock is */
        v->dp[DR_PITCH] += fd_kit_semis, v->mask |= 1u << DR_PITCH;
    v->gate = 0;                                        /* a drum is one shot: it is nobody's held note */
    v->vel = ((float)vel / 127.0f) * ((float)vel / 127.0f) * share;
    v->freq = 440.0f * powf(2.0f, (v->dp[DR_PITCH] - 69.0f) / 12.0f);
    v->gl = cosf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f, v->gr = sinf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f;
}

static void ev_off(void *state, const fd_inctx *x, int pitch)
{
    e_voice *const EV = ((ev_t *)state)->v;
    int k;
    (void)x;
    for (k = 0; k < NEV; k++)
        if (EV[k].on && EV[k].gate && EV[k].pitch == pitch)
            EV[k].gate = 0, EV[k].stage = 2;
}
/* the note struck at that key still sounds, its key held (dsp.c d_held: 809) */
int fm_held(const void *state, int key)
{
    const e_voice *const EV = ((const ev_t *)state)->v;
    int k;
    for (k = 0; k < NEV; k++)
        if (EV[k].on && EV[k].gate && EV[k].pitch == key && (EV[k].stage == 0 || EV[k].aenv > 0.001f))
            return 1;
    return 0;
}
static void ev_all_off(void *state)
{
    e_voice *const EV = ((ev_t *)state)->v;
    int k;
    for (k = 0; k < NEV; k++)
        if (EV[k].on)
            EV[k].gate = 0, EV[k].stage = 2;
}

/* a step that holds locks and no note: the voices sounding take the values, as the sub synth's do */
static void ev_lock(void *state, uint32_t mask, const float *lv)
{
    e_voice *const EV = ((ev_t *)state)->v;
    int k, i;
    for (i = 0; i < SY_NP; i++)
        if ((mask >> i) & 1u)
            for (k = 0; k < NEV; k++)
                if (EV[k].on && md_lk(EV[k].pitch, EV[k].ch, EV[k].hid))
                    EV[k].mask = md_free(lv[i]) ? EV[k].mask & ~(1u << i) : EV[k].mask | 1u << i, EV[k].lv[i] = md_free(lv[i]) ? EV[k].lv[i] : lv[i];
}

/* ------------------------------------------------------------------ FM: carrier, a modulator with feedback, a second above */
static const float RATIO[13] = { 0.5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14 };
/* the deepest index, no deeper than the one asked for, whose side tones that can be heard are no more than fit: an index
 * of b has about b + 2.4 b^0.27 of them a side (the rest are 40 dB under) */
static float fm_fit(float idx, float fit)
{
    float lo = 0, hi = idx;
    int i;
    if (idx <= 0 || idx + 2.4f * powf(idx, 0.27f) <= fit)
        return idx < 0 ? 0 : idx;
    for (i = 0; i < 10; i++) {
        const float b = (lo + hi) * 0.5f;
        if (b + 2.4f * powf(b, 0.27f) <= fit) lo = b; else hi = b;
    }
    return lo;
}

static void fm_render(const ev_t *z, const float *base, e_voice *v, float *l, float *r, int n)
{
    const int r1 = (int)SP(FM_RATIO), r2 = (int)SP(FM_RATIO2);
    const float fine = powf(2.0f, (SP(FM_FINE) * 2 - 1) * 50.0f / 1200.0f);
    const float vib = powf(2.0f, z->lfo * SP(FM_LPITCH) * SP(FM_LPITCH) * 0.5f);
    const float bend = exp2f(md_b1(v->ch) / 12), b0 = exp2f((md_b0(v->ch) - md_b1(v->ch)) / 12), bd = (1 - b0) / (float)n;      /* the bend: as the stretch ends, and where it began, as a part of that (1, 1 and 0 with none: 794) */
    const float dc = v->freq * vib / FD_SR * bend, dm = dc * RATIO[r1 < 0 ? 0 : r1 > 12 ? 12 : r1] * fine, dm2 = dc * RATIO[r2 < 0 ? 0 : r2 > 12 ? 12 : r2];
    /* Up high a deep index reaches past half the rate, and what is past it comes back as tones of no key (docs/M0-AUDIT.md
     * 173). A modulator's index is held to the deepest whose side tones still fit under it (fm_fit). Low down nothing is
     * held back, and no key's sound steps: the most it may be falls evenly as the key rises */
    const float room = 0.5f - dc;
    const float idx = fm_fit(SP(FM_INDEX) * SP(FM_INDEX) * 9.0f * (1 - SP(FM_VELIDX) + SP(FM_VELIDX) * v->vel), room / dm);
    const float idx2 = fm_fit(SP(FM_INDEX2) * SP(FM_INDEX2) * 6.0f, room / dm2);
    const float fb = SP(FM_FB) * 1.4f, ia = SP(FM_IENV), is = SP(FM_ISUS);
    const float id = env_coef(expmap(5, 6000, SP(FM_IDEC)));
    const float aa = env_coef(expmap(1, 8000, SP(FM_AA))), ad = env_coef(expmap(1, 8000, SP(FM_AD))), as = SP(FM_AS),
                ar = env_coef(expmap(1, 8000, SP(FM_AR)));
    const float amp = SP(FM_LEVEL) * SP(FM_LEVEL) * (1 - SP(FM_VEL) + SP(FM_VEL) * v->vel) * 0.8f;
    float bm = b0;
    int i;
    for (i = 0; i < n; i++, bm += bd) {
        float m, x;
        v->ienv += ((v->stage == 2 ? 0 : is) - v->ienv) * id;
        if (v->stage == 0) { v->aenv += (1.2f - v->aenv) * aa; if (v->aenv >= 1) v->aenv = 1, v->stage = 1; }
        else if (v->stage == 1) v->aenv += (as - v->aenv) * ad;
        else v->aenv += (0 - v->aenv) * ar;
        v->pc += dc * bm, v->pm += dm * bm, v->pm2 += dm2 * bm;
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
static void pluck_render(pluck_t *z, const float *base, e_voice *v, float *l, float *r, int n)
{
    const int k = (int)(v - z->e.v);
    const float c = 0.3f + 0.7f * SP(PL_DAMP), uni = SP(PL_UNISON), drive = 1.0f + SP(PL_DRIVE) * SP(PL_DRIVE) * 12.0f;
    const float t60 = v->gate ? expmap(0.15f, 14.0f, SP(PL_DECAY)) : expmap(0.03f, 3.0f, SP(PL_RELEASE));
    const float amp = SP(PL_LEVEL) * SP(PL_LEVEL) * 0.85f / (drive > 2 ? sqrtf(drive * 0.5f) : 1.0f);
    const float inv = 1.0f / (float)(n > 0 ? n : 1), bend = exp2f(md_b1(v->ch) / 12);     /* (the bend as the stretch ends: each line comes to its length there across it, 794) */
    float pk = 0;
    int s, i;
    if (!v->len)                                        /* the first stretch: the level as it is; after, a turn is come to across a stretch, not stepped */
        v->amp0 = amp, v->uni0 = uni;
    for (s = 0; s < 2; s++) {
        const float f = v->freq * (s ? powf(2.0f, SP(PL_DETUNE) * 40.0f / 1200.0f) : 1.0f) * bend;
        const float g = powf(10.0f, -3.0f / (t60 * f));
        const float m0 = v->amp0 * (s ? v->uni0 : 1.0f), dm = (amp * (s ? uni : 1.0f) - m0) * inv;
        const int quiet = m0 == 0 && dm == 0;               /* (unheard now: it rings on, and adds nothing) */
        /* The line's length is the note's period less what the loop's filter holds the note back by: at the note's own
         * pitch, not at the lowest (they part up high, and the top octave was sharp or flat by it: docs/M0-AUDIT.md 173).
         * And the reading between two places of the line holds a high note back by less than the place says: the place is
         * moved to where the note is held back by just what is wanted */
        const float dwas = v->dlf[s] > 0 && md_b0(v->ch) != md_b1(v->ch) ? v->dl[s] : 0;
        float d, d0, dd, *b = z->line[k][s], gl, gr;
        if (v->dlc[s] != c || v->dlf[s] != f) {             /* (worked out when the damping or the pitch moves, not every stretch) */
            const float om = 2 * PI * f / FD_SR, held = atan2f((1 - c) * sinf(om), 1 - (1 - c) * cosf(om)) / om, want = FD_SR / f - held;
            const float whole = ceilf(want), te = tanf((whole - want) * om), part = te / (sinf(om) + te * (1 - cosf(om)));
            v->dl[s] = om < 1.2f ? whole - part : want, v->dlc[s] = c, v->dlf[s] = f;
        }
        d = v->dl[s];
        {                                               /* WIDTH: the first string to one side, the second to the other; with no second string, both in the middle */
            const float wd = SP(PL_WIDTH) * (uni * 8 > 1 ? 1 : uni * 8), pan = 0.5f + (s ? 0.5f : -0.5f) * wd;
            gl = wd > 0 ? cosf(pan * PI * 0.5f) * 1.41421356f : 1, gr = wd > 0 ? sinf(pan * PI * 0.5f) * 1.41421356f : 1;
        }
        /* (the second string rings at no level too, so that turned up it is heard where the first is: plucked with it) */
        if (d > PLN - 4) d = PLN - 4;
        if (d < 2) d = 2;
        d0 = dwas > 0 ? (dwas > PLN - 4 ? PLN - 4 : dwas < 2 ? 2 : dwas) : d, dd = (d - d0) * inv;
        for (i = 0; i < n; i++) {
            const int w = (v->wp + i) & (PLN - 1);
            const float rp = (float)w - (d0 + dd * (float)(i + 1)) + PLN;
            const int i0 = (int)rp;
            const float fr = rp - (float)i0, x = b[i0 & (PLN - 1)] + (b[(i0 + 1) & (PLN - 1)] - b[i0 & (PLN - 1)]) * fr;
            float y;
            v->lp[s] += (x - v->lp[s]) * c;
            b[w] = v->lp[s] * g;
            if (quiet)                                  /* (and it is not counted in how loud the voice still is) */
                continue;
            if (fabsf(x) > pk) pk = fabsf(x);
            y = drive > 1.01f ? tanhf(x * drive) : x;
            y *= m0 + dm * (float)(i + 1);
            l[i] += y * gl, r[i] += y * gr;
        }
    }
    v->amp0 = amp, v->uni0 = uni;
    v->wp = (v->wp + n) & (PLN - 1);
    v->peak = pk > v->peak ? pk : v->peak * 0.9f + pk * 0.1f;
    if (!v->gate && v->peak < 0.0006f)
        v->on = 0;
    if (++v->len > 344 * 30)                            /* thirty seconds: no string rings for ever */
        v->gate = 0;
}

/* ------------------------------------------------------------------ the drum synth: a swept tone and shaped noise */
/* an edge of a square, smoothed over the two samples it falls between (as the sub synth's are: dsp.c) */
static inline float edge(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}
static inline float square(float ph, float dt)
{
    const float h = ph < 0.5f ? ph + 0.5f : ph - 0.5f;
    return dt < 0.25f ? (ph < 0.5f ? 1.0f : -1.0f) + edge(ph, dt) - edge(h, dt) : sinf(2 * PI * ph);
}
static void drum_render(e_voice *v, float *l, float *r, int n)
{
    static const float MR[6] = { 1.0f, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f };
    const float *p = v->dp;
    const int wave = (int)p[DR_WAVE];
    const float ts = expmap(0.003f, 0.4f, p[DR_SWEEPT]), ta = expmap(0.015f, 3.0f, p[DR_DECAY]), tn = expmap(0.004f, 1.5f, p[DR_NDECAY]);
    const float sweep = p[DR_SWEEP] * 4.0f * (p[DR_SDIR] >= 0.5f ? -1.0f : 1.0f), nz = p[DR_NOISE], ntone = p[DR_NTONE];      /* UP: it starts under the note and rises to it */
    const float click = p[DR_CLICK] * p[DR_CLICK] * 3.0f;     /* CLICK: a pulse of a few milliseconds at the very start, no tone of its own */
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
        else if (wave == 2) x = 0.7f * square(v->ph, f / FD_SR);
        else {                                          /* metal: six squares that share no harmonics */
            for (x = 0, j = 0; j < 6; j++) {
                v->mph[j] += f * MR[j] / FD_SR;
                if (v->mph[j] >= 1) v->mph[j] -= 1;
                x += square(v->mph[j], f * MR[j] / FD_SR);
            }
            x /= 4.0f;
        }
        w = frand();
        v->nlp += (w - v->nlp) * nc;
        w = v->nlp + (w - v->nlp - v->nlp) * ntone;     /* dark at one end, only the top at the other */
        x = x * ea * (1 - nz * 0.8f) + w * en * nz * 1.3f;
        if (click > 0 && v->t < 0.004f)
            x += click * expf(-v->t / 0.0005f);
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

void e_hush(int t)
{
    int k;
    memset(DGH[t], 0, sizeof DGH[t]);
    for (k = 0; k < NEV; k++) {
        e_voice *v = &DRUMS[t].v[k];
        if (v->on && v->kind == K_DRUM && v->fade == 0 && m_slot_pad(&P.t[t], v->slot) >= 0 && !m_pad_heard(&P.t[t], m_slot_pad(&P.t[t], v->slot)))
            v->fade = 1;
    }
}
void e_choke(int t, int group, int but)
{
    int k;
    for (k = 0; k < NEV; k++) {
        e_voice *v = &DRUMS[t].v[k];
        const int pad = v->on && v->kind == K_DRUM ? m_slot_pad(&P.t[t], v->slot) : -1;    /* (a layer is of its pad's group) */
        if (pad >= 0 && pad != but && v->fade == 0 && (int)(P.t[t].slot[pad].strip[PS_CHOKE] + 0.5f) == group)
            v->fade = 1;
    }
}

static int fm_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    ev_t *z = state;
    int k, live = 0;
    z->lfo_ph += expmap(0.1f, 12, x->v[FM_LRATE]) * (float)n / FD_SR;      /* the vibrato, one for the instrument, a value a block */
    if (z->lfo_ph >= 1) z->lfo_ph -= 1;
    z->lfo = sinf(2 * PI * z->lfo_ph);
    for (k = 0; k < NEV; k++)
        if (z->v[k].on)
            live++, fm_render(z, x->v, &z->v[k], l, r, n);
    if (z->ghn > 0 && z->gh.on) {                       /* the voice taken last, fading out */
        float gl[128], gr[128];
        const int m = n < z->ghn ? (n < 128 ? n : 128) : z->ghn;
        memset(gl, 0, sizeof(float) * (size_t)m), memset(gr, 0, sizeof(float) * (size_t)m);
        fm_render(z, x->v, &z->gh, gl, gr, m);
        for (k = 0; k < m; k++) {
            const float f = (float)(z->ghn - k) / TAKE_FADE;
            l[k] += gl[k] * f, r[k] += gr[k] * f;
        }
        z->ghn -= m;
    }
    return live;
}
static int pluck_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    pluck_t *z = state;
    int k, live = 0;
    for (k = 0; k < NEV; k++)
        if (z->e.v[k].on)
            live++, pluck_render(z, x->v, &z->e.v[k], l, r, n);
    return live;
}
/* for a picture (docs/DEVICES-PLAN.md 7.2): a value as the newest voice has it, a step's lock over where the track's
 * modulators have it this block (x->v); and that voice's envelopes */
static int ev_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const ev_t *z = state;
    const e_voice *b = 0;
    int k;
    for (k = 0; k < NEV; k++)
        if (z->v[k].on && (!b || z->v[k].age > b->age))
            b = &z->v[k];
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= SY_NP)
            return 0;
        *out = b && (b->mask >> id & 1u) ? b->lv[id] : x->v[id];
        return 1;
    }
    if (!b || what >= 3)                                /* (no filter) */
        return -1;
    *out = what == 2 ? b->aenv : b->ienv;               /* (FM's second envelope is its brightness's, the modulator's depth) */
    return b->stage;                                    /* 0 rising, 1 to the sustain, 2 let go: as core.h has it */
}
static int pluck_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    if (what == 0)
        return ev_peek(state, x, 0, out);
    return -1;                                          /* a string has no envelope: it rings down by itself */
}
const fd_inclass E_FM = { DT_FM, sizeof(ev_t), fm_on, ev_off, ev_all_off, fm_run, ev_lock, ev_peek, 0 };
const fd_inclass E_PLUCK = { DT_PLUCK, sizeof(pluck_t), pluck_on, ev_off, ev_all_off, pluck_run, ev_lock, pluck_peek, 0 };

/* a rack's drum voices, each made by itself for the rack to route (dsp.c, d_pad_out) */
int e_render(int t, float *l, float *r, int n)
{
    int k, live = 0;
    (void)l, (void)r;
    for (k = 0; k < NEV; k++) {
        e_voice *v = &DRUMS[t].v[k];
        static float one[2][64];
        const int m = n > 64 ? 64 : n, slot = v->slot;
        if (!v->on)
            continue;
        live++;
        memset(one[0], 0, sizeof(float) * (size_t)m), memset(one[1], 0, sizeof(float) * (size_t)m);
        {                                               /* a value turned while it sounds is taken now, but for the ones its step locked (docs/M0-AUDIT.md 77) */
            const float *base = P.t[t].slot[slot & (FD_NSLOT - 1)].d;
            float bm[DR_NP], add[DR_NP];
            uint32_t m = v->mm;
            memcpy(bm, base, sizeof bm);
            if (md_mod(t, P.t[t].slot[slot & (FD_NSLOT - 1)].id, bm, DR_NP))
                base = bm;
            memcpy(add, v->mo, sizeof add);
            if (P.t[t].nmap)
                m |= md_live(t, P.t[t].slot[slot & (FD_NSLOT - 1)].id, add, DR_NP, pad_ch(t, slot & (FD_NSLOT - 1)));
            drum_by(v, base, add, m);
            v->freq = 440.0f * powf(2.0f, (v->dp[DR_PITCH] - 69.0f) / 12.0f);
            v->gl = cosf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f, v->gr = sinf(v->dp[DR_PAN] * PI * 0.5f) * 1.414f;
        }
        drum_render(v, one[0], one[1], m);
        d_pad_out(t, slot, one[0], one[1], m);
    }
    for (k = 0; k < NDG; k++) {                         /* a pad's hit before its last, fading: by the pad's own way out, as it was */
        e_voice *v = &DGH[t][k];
        static float one[2][64];
        const int m = n > 64 ? 64 : n;
        if (!v->on)
            continue;
        live++;
        memset(one[0], 0, sizeof(float) * (size_t)m), memset(one[1], 0, sizeof(float) * (size_t)m);
        drum_render(v, one[0], one[1], m);
        d_pad_out(t, v->slot, one[0], one[1], m);
    }
    return live;
}
