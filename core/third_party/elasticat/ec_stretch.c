/* SPDX-License-Identifier: MPL-2.0 */
/* Written for Feverdream (not from Elasticat FM-1): the fourteenth warp, CLEAN STRETCH. */
/*
 * ec_stretch.c -- warp mode 14: the region at the tempo's speed and at PITCH's pitch, neither moving the other.
 *
 * The PITCH warp reads the sound at the tempo's speed and mends the pitch afterwards in a delay line, four grains at
 * a time, which smears a drum and buzzes on a held note. This one never reads at the wrong pitch. A head reads the
 * sound itself at the pitch's rate (a plain cubic read, as TAPE's), and a clock runs through the region at the tempo's
 * rate. The two rates differ, so the head drifts from the clock; every half window it is looked at, and if it has
 * drifted it is crossfaded to a new head nearer the clock. That is WSOLA (waveform similarity overlap-add), with the
 * resampling done first, by the heads, so that no second stage is needed. Three things make it clean:
 *
 *   the match    the new head is put where the sound is most like what the old head was about to play: the best
 *                normalised cross-correlation over the search (WANDER) each way, tried on a mono, thinned copy of the
 *                sound and then on the sound itself a few frames each way. A held note keeps its phase across the
 *                join. A head that is where it should be is left alone: at the sound's own speed and pitch nothing is
 *                joined at all, and what comes out is what TAPE would give.
 *   the onsets   the sound ahead is searched for onsets (a block of 1.5 ms three times louder than any of the 36 ms
 *                before it, in the whole band or in its top; and a held sound cut off, which is kept in time the same
 *                way). No join may fade an onset out or in, none may land
 *                where an onset would be played twice or left out, and when the clock comes to an onset a head is
 *                there to the sample and plays through it untouched. So a drum is heard once, whole, and on time; the
 *                stretching is done in what lies between the hits.
 *   the seam     the same is done at the region's end: if the region begins with a hit, a head is at its start to the
 *                sample when the clock is; if it does not, the join is matched as any other.
 *
 * Positions are kept in play order: y = frame going forward, minus the frame in reverse, so that y always rises.
 * Nothing here allocates, locks or loops without a bound; the looks' scratch is the engine's (one track at a time).
 */
#include "ec_internal.h"

enum { STC_OFF = 0, STC_IN = 1, STC_PLAY = 2, STC_OUT = 3 };

#define STC_LOOKBACK 27        /* an onset is measured against blocks 27 .. 3 before it (36 ms) */
#define STC_GAP 3
#define STC_RISE 3.f           /* .. and is three times any of them */

typedef struct {
    ec_dsp_t *d;
    ec_stretch_t *z;
    const ec_sample_t *s;
    ec_stretch_scratch_t *m;
    int    sgn, mono, bi;
    long   fmax;
    double y0, y1, w;          /* the region in play order, its width (frames) */
    double r, v, du;           /* a head's rate and the clock's (frames a sample); the clock's in region widths */
    double u;                  /* the clock, 0..1 in play order */
    double hs, xf, xe, xmin, xr;   /* samples out: between looks, a join, a join before an onset, the shortest, a restart */
    double S, B, lead, post, hold, tol;   /* frames of the sound */
    double aim;                /* from where a head must be whole before an onset to the onset itself (the middle of its block) */
    double useam, useam_a, useam_b;   /* the clock's place at which the seam's join begins: now; for a held sound; for a hit */
    double stop;               /* the last look's: the next onset ahead of the head, or the region's end */
} stc_t;

typedef struct {
    int    c1, has_first, has_ev;
    double zone_end, lo_ok, p_first, p_ev, played;
} stc_look_t;

static double stc_pitch_ratio(const ec_track_t *t)
{
    return ec_clampd(ec_midiratio(t->pitch_lag + ec_clampf(t->mods[EC_MOD_PITCH], -1.f, 1.f) * 12.f + t->bend),
                     1.0 / 32.0, 32.0);
}

void ec_stretch_stop(ec_stretch_t *z)
{
    for (int h = 0; h < EC_ST_HEADS; ++h) z->h[h].st = STC_OFF;
    z->cur = -1;
    z->ev_on = 0;
    z->seam_done = 0;
    z->jump = 1;
    z->cnt = 0;
    z->hold_y = -1e300;
}

double ec_stretch_pos(const ec_track_t *t)
{
    return t->lo + t->w3.st.ph * (t->hi - t->lo);
}

void ec_stretch_reset(ec_track_t *t, double phase)
{
    ec_stretch_t *z = &t->w3.st;
    phase -= floor(phase);
    if (t->p.loop_reverse && phase <= 0.0) phase = 1.0;        /* phase 0 == 1: in reverse the region begins at its end */
    double nom = t->lo + phase * (t->hi - t->lo);
    /* the same place again (a region edited under a playhead that stays): the heads are left as they are */
    if (z->cur < 0 || fabs(nom - z->nom) * t->frames >= 0.5) z->jump = 1;
    z->ph = phase;
    z->nom = nom;
}

/* the sound in play order, mono, frames clamped to the sound */
static inline float stc_mono(const stc_t *c, long iy)
{
    long f = c->sgn > 0 ? iy : -iy;
    if (f < 0) f = 0;
    else if (f > c->fmax) f = c->fmax;
    const int16_t *p = c->s->data + 2 * f;
    return c->mono ? (float)p[0] : 0.5f * ((float)p[0] + (float)p[1]);
}

/* A join is a raised cosine in and its complement out, scaled so that the power of the two together stays level for
 * two sounds as alike as rho says (1: the same, their sum is level; 0: nothing alike, their powers add) */
static inline float stc_gain(const ec_dsp_t *d, const ec_sth_t *h)
{
    if (h->st == STC_PLAY) return 1.f;
    if (h->st == STC_OFF) return 0.f;
    const float a = ec_hann_lerp(d->hann, h->x * 0.5f), b = 1.f - a;
    const float n = 1.f / sqrtf(a * a + b * b + 2.f * h->rho * a * b);
    return h->st == STC_IN ? a * n : h->amp * b * n;
}

/* a new head at y, faded in over x samples; the one that was carrying on fades out over the same */
static void stc_splice(stc_t *c, double y, double x, float rho)
{
    ec_stretch_t *z = c->z;
    float inc = (float)(1.0 / (x < 4.0 ? 4.0 : x));
    int nh = -1;
    float low = 2.f;
    if (z->cur >= 0 && z->h[z->cur].st != STC_OFF) {
        ec_sth_t *o = &z->h[z->cur];
        o->amp = stc_gain(c->d, o);           /* (it may itself still be fading in: it goes from where it is) */
        o->st = STC_OUT; o->x = 0.f; o->inc = inc; o->rho = rho;
    }
    for (int k = 0; k < EC_ST_HEADS; ++k) {   /* a free head; else the quietest gives way */
        float g = z->h[k].st == STC_OFF ? -1.f : stc_gain(c->d, &z->h[k]);
        if (g < low) { low = g; nh = k; }
    }
    ec_sth_t *h = &z->h[nh];
    h->pos = (double)c->sgn * y;
    h->dir = c->sgn;
    h->x = 0.f; h->inc = inc; h->amp = 1.f; h->rho = rho;
    h->st = STC_IN;
    z->cur = nh;
}

static inline double stc_cur_y(const stc_t *c)
{
    const ec_stretch_t *z = c->z;
    return (double)z->h[z->cur].dir * z->h[z->cur].pos;
}

/* one block's energy, whole band and top, as a look measures it */
static void stc_block(const stc_t *c, long iy, float *f, float *dd)
{
    const int se = c->bi >= 64 ? c->bi / 32 : 1;
    float prev = stc_mono(c, iy), sf = 0.f, sd = 0.f;
    for (int q = 0; q < c->bi; q += se) {
        float x = stc_mono(c, iy + q), dx = x - prev;
        prev = x;
        sf += x * x;
        sd += dx * dx;
    }
    *f = sf;
    *dd = sd;
}

/* The onsets about the head (at nat) and the clock (at yn): which bind the next join, and which is waited for */
static void stc_look(stc_t *c, double nat, double yn, double tgt, stc_look_t *o)
{
    float *ef = c->m->ef, *ed = c->m->ed;
    const double B = c->B;
    double ya = fmin(fmin(tgt, nat - (c->hs + c->xf) * c->r) - c->S, nat) - c->post - 4.0 * B;
    double yb = fmax(fmax(tgt + c->S, nat) + (c->hs + c->xf) * c->r, yn + (c->hs + c->xe) * c->v) + c->lead + 2.0 * B;
    o->c1 = o->has_first = o->has_ev = 0;
    o->zone_end = 0.0;
    o->lo_ok = o->played = -1e300;
    o->p_first = o->p_ev = 0.0;
    if (ya < c->y0 - c->post - 4.0 * B) ya = c->y0 - c->post - 4.0 * B;
    if (yb > c->y1 + B) yb = c->y1 + B;
    if (!(yb > ya)) return;
    long j0 = (long)floor(ya / B) - STC_LOOKBACK;
    long nbl = (long)floor(yb / B) + 1 - j0;
    int nb = nbl > EC_ST_NB ? EC_ST_NB : (int)nbl;     /* (past what a look holds, the far end is not seen) */
    if (nb <= STC_LOOKBACK) return;
    const int se = c->bi >= 64 ? c->bi / 32 : 1, nq = (c->bi + se - 1) / se;   /* about 32 frames of a block are read */
    for (int k = 0; k < nb; ++k) stc_block(c, (j0 + k) * (long)c->bi, &ef[k], &ed[k]);
    const float flo_f = (float)nq * 9663.f, flo_d = (float)nq * 1074.f;    /* -50 dB and -60 dB of full scale */
    int k = STC_LOOKBACK;
    while (k < nb) {
        int run = 0, kk = k;
        for (; kk < nb; ++kk) {
            float mf = 0.f, md = 0.f, nf = 1e30f;
            for (int q = kk - STC_LOOKBACK; q <= kk - STC_GAP; ++q) {
                if (ef[q] > mf) mf = ef[q];
                if (ed[q] > md) md = ed[q];
                if (ef[q] < nf) nf = ef[q];
            }
            /* an onset; or a sound that held for those 36 ms cut off (a gate's end is kept in time as a hit is) */
            if (!(ef[kk] > STC_RISE * mf + flo_f || ed[kk] > STC_RISE * md + flo_d ||
                  (nf > STC_RISE * flo_f && ef[kk] * STC_RISE < nf))) break;
            run = 1;
        }
        if (!run) { ++k; continue; }
        double p = (double)(j0 + k) * B, pe = (double)(j0 + kk) * B, P = p - c->lead;
        k = kk;
        if (p >= c->y1) break;                         /* past the region's end: the seam comes first */
        if (pe <= c->y0) continue;
        if (p <= nat && pe + c->post > o->played) o->played = pe + c->post;
        if (pe + c->post > nat && P < nat + c->xmin * c->r) {   /* the head is in it, or all but: no join now */
            o->c1 = 1;
            if (pe + c->post > o->zone_end) o->zone_end = pe + c->post;
        } else if (pe + c->post <= nat) {
            if (pe + c->post > o->lo_ok) o->lo_ok = pe + c->post;
        } else if (!o->has_first) {
            o->has_first = 1;
            o->p_first = P;
        }
        if (!o->has_ev && P > nat + c->tol && P + c->aim > yn) { o->has_ev = 1; o->p_ev = P + c->aim; }
    }
}

/* Where between nat + kmin and nat + kmax (whole frames from nat) the sound is most like the cs frames from nat on.
 * kc: the place wished for. Returns the offset; *score the likeness there, 1 the same */
static long stc_match(stc_t *c, double nat, long kmin, long kmax, double kc, double cs, float *score)
{
    float *ref = c->m->ref, *cand = c->m->cand, *fr = c->m->fr;
    const long i0 = (long)floor(nat), span = kmax - kmin;
    long D = 1;
    if ((long)ceil(cs / EC_ST_NP) > D) D = (long)ceil(cs / EC_ST_NP);
    if ((span + EC_ST_NL - 2) / (EC_ST_NL - 1) > D) D = (span + EC_ST_NL - 2) / (EC_ST_NL - 1);
    int np = (int)(cs / (double)D);
    if (np > EC_ST_NP) np = EC_ST_NP;
    int nl = (int)(span / D) + 1;
    if (nl > EC_ST_NL) nl = EC_ST_NL;
    *score = 0.f;
    if (np < 16) return (long)floor(kc + 0.5);         /* too short a join to match by */
    const long sub = D >= 16 ? D / 8 : 1;              /* a point is the sum of up to 15 frames */
    float er = 1e-3f;
    for (int j = 0; j < np; ++j) {
        float a = 0.f;
        for (long q = 0; q < D; q += sub) a += stc_mono(c, i0 + (long)j * D + q);
        ref[j] = a;
        er += a * a;
    }
    for (int j = 0; j < np + nl - 1; ++j) {
        float a = 0.f;
        for (long q = 0; q < D; q += sub) a += stc_mono(c, i0 + kmin + (long)j * D + q);
        cand[j] = a;
    }
    float en = 1e-3f, best = -2.f, bs = 0.f;
    int lb = 0;
    const float bias = (float)(0.08 / (c->S > 1.0 ? c->S : 1.0));
    for (int j = 0; j < np; ++j) en += cand[j] * cand[j];
    for (int l = 0; l < nl; ++l) {
        const float *q = cand + l;
        float a0 = 0.f, a1 = 0.f, a2 = 0.f, a3 = 0.f;  /* four sums: the adds do not wait for each other */
        int j = 0;
        for (; j + 4 <= np; j += 4) {
            a0 += ref[j] * q[j]; a1 += ref[j + 1] * q[j + 1];
            a2 += ref[j + 2] * q[j + 2]; a3 += ref[j + 3] * q[j + 3];
        }
        for (; j < np; ++j) a0 += ref[j] * q[j];
        float sc = (a0 + a1 + a2 + a3) / sqrtf(en * er);
        /* of two as alike, the one nearer the wished place */
        float off = (float)fabs((double)(kmin + (long)l * D) - kc);
        float bsc = sc > 0.f ? sc * (1.f - bias * off) : sc;
        if (bsc > best) { best = bsc; bs = sc; lb = l; }
        en += q[np] * q[np] - q[0] * q[0];
        if (en < 1e-3f) en = 1e-3f;
    }
    long kb = kmin + (long)lb * D;
    *score = bs;
    if (bs <= 0.f) { *score = 0.f; return (long)floor(kc + 0.5); }      /* nothing alike: the wished place */
    if (D > 1) {                                       /* .. and to the frame, on the sound itself */
        int m = cs < (double)EC_ST_NF ? (int)cs : EC_ST_NF;
        long stp = (long)(cs / (double)m), fst = D >= 16 ? D / 8 : 1;
        if (stp < 1) stp = 1;
        float e0 = 1e-3f, fb = -2.f;
        long kf = kb;
        for (int j = 0; j < m; ++j) { fr[j] = stc_mono(c, i0 + (long)j * stp); e0 += fr[j] * fr[j]; }
        for (long k = kb - D + 1; k <= kb + D - 1; k += fst) {
            if (k < kmin || k > kmax) continue;
            float a0 = 0.f, a1 = 0.f, e1 = 1e-3f, e2 = 0.f;
            int j = 0;
            for (; j + 2 <= m; j += 2) {
                float x0 = stc_mono(c, i0 + k + (long)j * stp), x1 = stc_mono(c, i0 + k + (long)(j + 1) * stp);
                a0 += fr[j] * x0; a1 += fr[j + 1] * x1;
                e1 += x0 * x0; e2 += x1 * x1;
            }
            float sc = (a0 + a1) / sqrtf((e1 + e2) * e0);
            if (sc > fb) { fb = sc; kf = k; }
        }
        if (fb > -2.f) { kb = kf; *score = fb; }
    }
    return kb;
}

/* A look, every hs samples: has the head drifted from the clock, and may it be joined to one nearer? arm_only: a head
 * has just been started where the clock is, and only the onsets ahead are asked about */
static void stc_decide(stc_t *c, int arm_only)
{
    ec_stretch_t *z = c->z;
    stc_look_t o;
    const double nat = stc_cur_y(c), yn = c->y0 + c->u * c->w;
    /* (half a hop's drift behind where the clock is, so that over the hop the head is as often ahead as behind) */
    const double tgt = yn - 0.5 * c->hs * (c->r - c->v);
    z->cnt = (int)c->hs;
    stc_look(c, nat, yn, tgt, &o);
    c->stop = o.has_first ? fmin(o.p_first, c->y1) : c->y1;
    z->ev_on = o.has_ev && z->seam_done != 1;
    z->ev_p = o.p_ev;
    if (o.played > z->hold_y) z->hold_y = o.played;    /* (kept from look to look: a later one may not see so far back) */
    if (z->hold_y > o.lo_ok && z->hold_y <= nat) o.lo_ok = z->hold_y;
    if (o.c1) {                                        /* in an onset: looked at again once it is through */
        double left = (o.zone_end - nat) / c->r + 1.0;
        z->cnt = (int)ec_clampd(left, 64.0, c->hs);
        return;
    }
    if (arm_only || z->seam_done == 1) return;

    const double tF = (1.0 - c->u) / c->du;            /* samples until the clock is at the region's end */
    double xfe = c->xf, lo, hi, ctr;
    /* the join must be over before the old head comes to an onset or to the region's end, and before a head is
     * started for either */
    if (o.has_first) {
        double tP = (o.p_first + c->aim - yn) / c->v;
        xfe = fmin(xfe, fmin((o.p_first - nat) / c->r, tP - c->aim / c->r - c->xe));
    }
    xfe = fmin(xfe, fmin((c->y1 - nat) / c->r, tF - (1.0 - c->useam) / c->du));
    if (fabs(tgt - nat) > 3.0 * c->hs * fmax(c->r, c->v) + c->S) {
        /* far from the clock (a fence moved, a dense run of onsets held it): to the clock, whatever is there */
        if (xfe < c->xmin) xfe = c->xmin;
        z->hold_y = -1e300;
        lo = fmax(c->y0, tgt - c->S);
        hi = fmin(tgt + c->S, c->y1 - xfe * c->r);
        if (hi < lo) lo = hi = ec_clampd(tgt, c->y0, c->y1);
        ctr = ec_clampd(tgt, lo, hi);
    } else {
        if (xfe < c->xmin) return;
        /* the new head may not play an onset before the clock is there, nor pass the region's end: it lands where,
         * left alone, it would come to either on time or later, or far enough back to be joined once more first */
        double hi_ok = c->y1 - c->r * fmin(tF, c->hs + c->xf), lo_ok = fmax(o.lo_ok, c->y0);
        double hi_tight = c->y1 - c->r * fmin(tF, 3.0 * c->xmin);
        if (o.has_first) {
            /* (it is the onset itself that must be on time, not the place a little before it where the head is whole) */
            double pa = o.p_first + c->aim, tP = (pa - yn) / c->v;
            if (tP < 0.0) tP = 0.0;
            hi_ok = fmin(hi_ok, pa - c->r * fmin(tP, c->hs + c->xf));
            hi_tight = fmin(hi_tight, pa - c->r * fmin(tP, 3.0 * c->xmin + c->aim / c->r));
        }
        /* (onsets too close for a whole hop between them: a short one, and the next look sooner) */
        if (lo_ok > hi_ok) hi_ok = hi_tight;
        if (lo_ok > hi_ok) return;
        ctr = ec_clampd(tgt, lo_ok, hi_ok);
        if (nat >= lo_ok - c->tol && nat <= hi_ok + c->tol && fabs(ctr - nat) < 2.0 * c->tol) return;   /* where it should be */
        lo = fmax(lo_ok, ctr - c->S);
        hi = fmin(hi_ok, ctr + c->S);
    }
    long kmin = (long)ceil(lo - nat), kmax = (long)floor(hi - nat);
    double a = ctr;
    float score = 0.f;
    if (kmax >= kmin) {
        long kb = stc_match(c, nat, kmin, kmax, ctr - nat, xfe * c->r, &score);
        if (kb < kmin) kb = kmin;
        if (kb > kmax) kb = kmax;
        if (kb == 0) return;                           /* the old head's own way is the best: no join */
        a = nat + (double)kb;
    } else if (fabs(a - nat) < c->tol) return;
    stc_splice(c, a, xfe, ec_clampf(score, 0.f, 1.f));
}

/* The clock is a join's length from an onset: a head is started so as to be at the onset when the clock is */
static void stc_onset(stc_t *c)
{
    ec_stretch_t *z = c->z;
    const double yn = c->y0 + c->u * c->w, pa = z->ev_p, P = pa - c->aim, ycur = stc_cur_y(c);
    double tta = (pa - yn) / c->v;                     /* samples until the clock is at the onset */
    z->ev_on = 0;
    if (tta < 0.0) tta = 0.0;
    if (ycur <= P - c->tol) {                          /* (a head already at it or past it plays on) */
        double a = pa - tta * c->r;
        if (a < ycur) {                                /* back: never so far that the last onset is played again */
            double floor_y = z->hold_y < ycur ? z->hold_y : ycur;
            if (a < floor_y) a = floor_y;
        }
        if (fabs(a - ycur) >= c->tol) stc_splice(c, a, ec_clampd(tta - c->aim / c->r, 32.0, c->xe), 0.f);
    }
    /* .. and is left alone until it is through the onset */
    double through = (pa + c->hold - stc_cur_y(c)) / c->r;
    z->cnt = (int)ec_clampd(through, 64.0, 4.0 * c->hs);
}

/* The seam. Does the region begin with a hit: an onset, heard after the region's last 36 ms? */
static int stc_seam_hit(const stc_t *c)
{
    const int se = c->bi >= 64 ? c->bi / 32 : 1, nq = (c->bi + se - 1) / se;
    const float flo_f = (float)nq * 9663.f, flo_d = (float)nq * 1074.f;
    float af = 0.f, ad = 0.f, mf = 0.f, md = 0.f, f, dd;
    const long s0 = (long)floor(c->y0), s1 = (long)floor(c->y1);
    for (int b = 0; b < 2; ++b) {
        stc_block(c, s0 + (long)b * c->bi, &f, &dd);
        if (f > af) af = f;
        if (dd > ad) ad = dd;
    }
    for (int b = 1; b <= STC_LOOKBACK - STC_GAP; ++b) {
        stc_block(c, s1 - (long)b * c->bi, &f, &dd);
        if (f > mf) mf = f;
        if (dd > md) md = dd;
    }
    return af > STC_RISE * mf + flo_f || ad > STC_RISE * md + flo_d;
}

/* .. it does: tta samples before the clock is at the region's end a head is started so as to be at the region's
 * start to the sample when the clock is. It fades in on what lies before the start, and the loop's first hit is whole */
static void stc_seam_exact(stc_t *c, double tta)
{
    stc_splice(c, c->y0 - tta * c->r, tta < 8.0 ? 8.0 : tta, 0.f);
}

/* .. it does not (a held sound): a join's length before the end, the new head goes in about the start where it best
 * carries on what the old one is playing, as at any other join. A loop of a held note keeps its phase round the seam */
static void stc_seam_alike(stc_t *c, double tta)
{
    const double x = tta < 8.0 ? 8.0 : tta, a0 = c->y0 - tta * c->r, nat = stc_cur_y(c);
    long kmin = (long)ceil(a0 - c->S - nat), kmax = (long)floor(c->y0 + 2.0 * c->S - nat);
    float score = 0.f;
    long kb = stc_match(c, nat, kmin, kmax, a0 - nat, x * c->r, &score);
    if (kb < kmin) kb = kmin;
    if (kb > kmax) kb = kmax;
    stc_splice(c, nat + (double)kb, x, ec_clampf(score, 0.f, 1.f));
}

void ec_stretch_process(ec_dsp_t *d, ec_track_t *t, double cps, double run, double dir, float *L, float *R, int n)
{
    ec_stretch_t *z = &t->w3.st;
    const ec_track_params_t *p = &t->p;
    const ec_sample_t *s = &t->smp;
    const double fs = d->fs, F = t->frames, rate = s->rate > 0.f ? s->rate : fs;
    stc_t c;
    c.d = d; c.z = z; c.s = s; c.m = &d->w3s.st;
    c.sgn = dir < 0.0 ? -1 : 1;
    c.mono = s->channels == 1;
    c.fmax = (long)s->frames - 1;
    c.w = (t->hi - t->lo) * F;
    if (c.w < 4.0) c.w = 4.0;
    c.y0 = c.sgn > 0 ? t->lo * F : -(t->lo * F + c.w);
    c.y1 = c.y0 + c.w;
    c.r = t->brs * stc_pitch_ratio(t);
    c.du = cps / fs;
    if (c.du < 1e-12) c.du = 1e-12;
    c.v = c.w * c.du;
    /* OLA WIN is the window: a look every half of it, a join as long. WANDER is the search each way */
    c.hs = floor(0.5 * (double)ec_clampf(p->wsola_window, 0.02f, 0.12f) * fs);
    c.xf = c.hs;
    c.xe = floor(0.008 * fs);
    c.xmin = floor(0.004 * fs);
    c.xr = (double)ec_clampf(p->xfade, 0.0005f, 0.25f) * fs;   /* a restart fades in over XFADE, as TAPE's */
    c.S = (double)ec_clampf(p->wsola_search, 0.001f, 0.025f) * rate;
    c.bi = (int)(rate * 0.0015 + 0.5);
    if (c.bi < 8) c.bi = 8;
    c.B = (double)c.bi;
    c.lead = 2.0 * c.B;
    c.aim = c.lead + 0.5 * c.B;
    c.post = 0.004 * rate;
    c.hold = 0.010 * rate;
    c.tol = 0.0005 * rate;
    /* the seam's join: a join's length before the clock is at the region's end for a held sound, 8 ms for a hit; less
     * in a region too short for either */
    c.useam_a = 1.0 - fmin(c.xf, 0.25 / c.du) * c.du;
    c.useam_b = 1.0 - fmin(c.xe, 0.25 / c.du) * c.du;
    c.useam = z->seam_done == 2 ? c.useam_b : c.useam_a;
    c.stop = c.y1;
    c.u = c.sgn > 0 ? z->ph : 1.0 - z->ph;
    if (c.sgn != z->sgn) { z->sgn = c.sgn; z->jump = 1; }      /* turned round: the heads' places mean nothing now */
    if (z->cur < 0) z->jump = 1;
    const int going = run > 0.0 && t->has_smp;
    const double fmx = (double)c.fmax;
    const double utrig_k = (c.xe + c.aim / c.r) * c.du;

    for (int i = 0; i < n; ++i) {
        if (going) {
            if (z->jump) {                             /* the clock was moved: a head where it is, now */
                z->jump = 0;
                z->hold_y = -1e300;
                /* after a rest (the gate shut, the track not run) the old heads hold a sound long over: none of it,
                 * and the new one whole at once (the track's gate is what fades it in, as it does TAPE's) */
                const int rested = d->clock - z->last > 0.03 * fs;
                if (rested)
                    for (int k = 0; k < EC_ST_HEADS; ++k) z->h[k].st = STC_OFF;
                z->seam_done = 0;
                stc_splice(&c, c.y0 + c.u * c.w, c.xr, 0.f);
                if (rested) z->h[z->cur].st = STC_PLAY;
                stc_decide(&c, 1);
            } else {
                if (z->ev_on && c.u >= (z->ev_p - c.y0) / c.w - utrig_k) stc_onset(&c);
                if (z->seam_done != 1 && c.u >= c.useam) {
                    double tta = (1.0 - c.u) / c.du;
                    if (z->seam_done == 0 && c.u < c.useam_b && stc_seam_hit(&c)) {
                        z->seam_done = 2;              /* a hit: its head is started later, nearer the end */
                        c.useam = c.useam_b;
                    } else {
                        if (z->seam_done == 2 || z->cur < 0 || c.u >= c.useam_b) stc_seam_exact(&c, tta);
                        else stc_seam_alike(&c, tta);
                        z->seam_done = 1;
                        z->hold_y = -1e300;
                        z->ev_on = 0;
                        z->cnt = (int)tta + 2;
                    }
                }
                if (--z->cnt <= 0) {
                    stc_decide(&c, 0);
                    /* a head that would come to an onset or to the region's end within the hop is looked at again
                     * when half its room is left */
                    if (z->seam_done != 1 && z->cur >= 0) {
                        double half = 0.5 * (c.stop - stc_cur_y(&c)) / c.r;
                        if (half < (double)z->cnt && half > c.xmin) z->cnt = (int)fmax(half, 2.0 * c.xmin);
                    }
                }
            }
        }
        float ml = 0.f, mr = 0.f;
        for (int k = 0; k < EC_ST_HEADS; ++k) {
            ec_sth_t *h = &z->h[k];
            if (h->st == STC_OFF) continue;
            float a, b, g = stc_gain(d, h);
            if (h->pos >= 0.0 && h->pos <= fmx) {      /* (off either end of the sound there is silence, not its last frame held) */
                ec_peek_clamp(s, h->pos, &a, &b);
                ml += a * g;
                mr += b * g;
            }
            if (going) h->pos += (double)h->dir * c.r;
            if (h->st == STC_IN) {
                h->x += h->inc;
                if (h->x >= 1.f) h->st = STC_PLAY;
            } else if (h->st == STC_OUT) {
                h->x += h->inc;
                if (h->x >= 1.f) h->st = STC_OFF;
            }
        }
        L[i] = ml * EC_S16_SCALE;
        R[i] = mr * EC_S16_SCALE;
        if (going) {
            c.u += c.du;
            if (c.u >= 1.0) {
                c.u -= floor(c.u);
                if (z->seam_done != 1) {               /* (its join was not made: the clock was put past it) */
                    stc_splice(&c, c.y0 + c.u * c.w, fmin(c.xe, c.xr), 0.f);
                    z->hold_y = -1e300;
                    z->cnt = 1;
                }
                z->seam_done = 0;
                c.useam = c.useam_a;
                z->ev_on = 0;
            }
        }
    }
    if (going) z->last = d->clock;
    z->ph = c.sgn > 0 ? c.u : 1.0 - c.u;
    z->nom = t->lo + z->ph * (t->hi - t->lo);
}
