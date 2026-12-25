/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION, a radio whose stations are the song's tracks (badrec.h). The approved sound is tests/badrec/radio.js,
 * which this follows sum by sum; its numbers and tables are not to be changed here. What differs is written down in
 * tests/badrec/ref.mjs, the mockup played as this plays (docs/M0-AUDIT.md 808):
 *   - the stations are the tracks' sounds as they come, not recordings; BITS are torn from what was kept of their newest notes;
 *   - all that is slow, and all that is chosen, moves on a grid of 32 frames counted from Play, whatever the blocks are. What
 *     falls on a sixteenth, or on a hit, begins at the line of the grid just before it. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badrec.h"
#include "core.h"
#include "device.h"
#define RX_TAB_SOUND
#include "badrec_tab.h"

#define TICK 32
#define TAU 6.283185307179586
#define NS RX_NS
#define NV 10                   /* pieces of sound at once */
#define SCRAP 12000             /* what is kept of a station's newest note, for its BITS: 0.27 s */
#define NTHROWN 60              /* what steps threw and may take back */
#define NHIT 16                 /* hits a station may have waiting */
#define EVEN 0.0092             /* how loud each station is brought to: the mean square of a side */
#define SCRAP_UNIT 8192.0f      /* a scrap is kept in 16 bits, to four times full */
static const uint8_t GRIDS[] = { 1, 2, 4, 8, 16 }, PATS[] = { 1, 2, 4, 8 };
static const double SETEQ[5][4] = { { 18, 19000, 0, 0 }, { 140, 5200, 3, 900 }, { 70, 7600, 4, 120 }, { 330, 3600, 7, 1500 }, { 420, 2600, 9, 1900 } };     /* low cut, high cut, a bump's dB and its Hz */

static inline double clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static inline double sm(double a, double b, double v) { v = clamp((v - a) / (b - a), 0, 1); return v * v * (3 - 2 * v); }

/* ------------------------------------------------------------------ the air's choices (tests/badrec/radio.js, values.js) */
double rx_hash(int32_t a, int32_t b, int32_t c)
{
    uint32_t h = ((uint32_t)a ^ 0x9e3779b9u) * 0x85ebca6bu ^ ((uint32_t)b + 0x7f4a7c15u) * 0xc2b2ae35u ^ ((uint32_t)c + 0x165667b1u) * 0x27d4eb2fu;
    h ^= h >> 15, h *= 0x2c1b3c6du, h ^= h >> 12, h *= 0x297a2d39u, h ^= h >> 15;
    return (double)h / 4294967296.0;
}
void rx_universe(int n, rx_uni *u)                      /* which station stands where on the dial and how strong it is. 0 is home: in order, all alike */
{
    int i, j, k;
    u->n = n;
    for (i = 0; i < NS; i++)
        u->order[i] = i;
    for (i = NS - 1; n && i > 0; i--)
        j = (int)floor(rx_hash(n, i, 1) * (i + 1)), k = u->order[i], u->order[i] = u->order[j], u->order[j] = k;
    for (k = 0; k < NS; k++) {
        const int s = u->order[k];
        u->place[s] = k + 0.5 + (n ? (rx_hash(n, k, 2) - 0.5) * 0.3 : 0), u->pow[s] = n ? 0.72 + 0.28 * rx_hash(n, k, 3) : 1;
        u->side[s] = k == 0 ? 1 : k == NS - 1 ? -1 : rx_hash(n, k, 4) < 0.5 ? -1 : 1;
    }
}
void rx_throw(int n, float *v)
{
#define H(i) rx_hash(n, i, 99)
#define R(i, a, b) (float)((a) + ((b) - (a)) * H(i))
#define W(i, ...) (float)((const int8_t[]){ __VA_ARGS__ })[(int)floor(H(i) * (double)sizeof((const int8_t[]){ __VA_ARGS__ }))]
    v[RX_RECEP] = R(1, 0.2, 0.55), v[RX_REACH] = R(2, 0.35, 1), v[RX_LOCK] = R(3, 0, 0.6), v[RX_DRIFT] = H(4) < 0.35 ? 0 : R(5, 0.1, 0.8);
    v[RX_FADE] = H(6) < 0.4 ? 0 : R(7, 0.1, 0.7), v[RX_PACE] = R(8, 0.1, 0.8), v[RX_BORROW] = R(9, 0.6, 1), v[RX_GRID] = W(10, 0, 1, 1, 2, 2, 2, 3);
    v[RX_PAT] = W(11, 0, 1, 1, 1, 2), v[RX_LENGTH] = R(12, 0.2, 0.9), v[RX_BLEED] = R(13, 0, 0.6), v[RX_FAR] = (float)H(14), v[RX_DIRT] = R(15, 0, 0.7);
    v[RX_STATIC] = R(16, 0.05, 0.7), v[RX_PULSE] = R(17, 0.4, 1), v[RX_WHISTLE] = H(18) < 0.4 ? 0.1f : R(19, 0.2, 0.7), v[RX_RANGE] = (float)H(20);
    v[RX_GLIDE] = R(21, 0, 0.7), v[RX_SET] = W(22, 0, 0, 0, 1, 2, 2, 3, 4);
#undef W
#undef R
#undef H
}
int rx_nudge(float *v, int n)
{
    static const uint8_t KEY[] = { RX_TUNE, RX_RECEP, RX_REACH, RX_DRIFT, RX_FADE, RX_BORROW, RX_LENGTH, RX_BLEED, RX_FAR, RX_DIRT, RX_STATIC, RX_PULSE, RX_WHISTLE, RX_RANGE, RX_GLIDE };
    uint32_t done = 0;
    int moved = 0, i;
    for (i = 0; moved < 4 && i < 30; i++) {
        const int k = KEY[(int)floor(rx_hash(n, i, 5) * (double)sizeof KEY)];
        const double d = (rx_hash(n, i, 6) < 0.5 ? -1 : 1) * (0.06 + 0.14 * rx_hash(n, i, 7)) * (k == RX_TUNE ? 0.35 : 1), to = clamp((double)v[k] + d, 0, 1);
        if (done >> k & 1 || !(fabs(to - (double)v[k]) > 0.01))
            continue;
        v[k] = (float)to, done |= 1u << k, moved++;
    }
    return moved;
}

/* ------------------------------------------------------------------ the stations' hits: told once, heard by every radio */
typedef struct { double at; float v, len, gap; int16_t pitch; uint32_t epoch; } hit_t;
static struct { uint32_t n; hit_t h[NHIT]; } RING[NS];
static uint32_t EPOCH = 1;
void rx_epoch(void) { EPOCH++; }
void rx_tell(int k, double at, float v, float len, float gap, int pitch)
{
    hit_t *h = &RING[k & (NS - 1)].h[(RING[k & (NS - 1)].n - 1) % NHIT];
    k &= NS - 1;
    if (RING[k].n && h->epoch == EPOCH && at >= 0 && fabs(at - h->at) < 0.25) {        /* within a 64th: one hit, a chord or a kit's pads together */
        h->v = v > h->v ? v : h->v, h->len = len > h->len ? len : h->len, h->gap = gap > h->gap ? gap : h->gap, h->pitch = pitch > h->pitch ? (int16_t)pitch : h->pitch;
        return;
    }
    h = &RING[k].h[RING[k].n % NHIT];
    h->at = at, h->v = v, h->len = len, h->gap = gap, h->pitch = (int16_t)pitch, h->epoch = EPOCH;
    RING[k].n++;
}

/* ------------------------------------------------------------------ the state */
typedef struct { float v[RX_NP]; int uni, nudges, dice; } thrown_t;
typedef struct { double u, q, phi, bad, strong, clear, da, db; int a, b, two; } aim_t;
typedef struct { int m, r, c, lost; } cell_t;
typedef struct { uint8_t on, st, buf, kind; int p, left; float g, to, gl, gr; double at; } piece_t;         /* kind: 0 a hit of a kept sound's, read from frame `at` on; 1 bits, from the scrap, or of a kept sound (buf 2) as well from where it lies */
typedef struct { double at, was, next, told, soon, bits; float g, gw, heard; int on, hit; long turn, stop; uint8_t ends; } kept_t;        /* a kept sound, played straight: badrec.c, kept(). bits: the frame it stood at when it was struck last */
typedef struct {
    int track, ready, was, playing, thought, idle;
    double sr, bpm, beats, step;                        /* step: a sixteenth in frames */
    float v[RX_NP], press;                              /* the player's own values; a choice whole */
    int uni, nthrown;
    thrown_t thrown[NTHROWN];
    struct { int n, k, moved; } did;                    /* the last thing a step did, for the picture */
    double actAt; int hasact, loose;
    uint32_t lk; long lkend; float lv[RX_NP];           /* a step's locks, until its end; a clip's lane's, until it lets go (lk_left) */
    int lklate;                                         /* they came just after their sixteenth's choice was made */
    /* the hands */
    int nheld, held[16]; float heldv[16]; uint8_t heldc[16];    /* the notes held, the oldest first; the place each one's own pressure is at (807), 0 none */
    int beat, bits, bitnow;
    double hand, pull, pullTo;
    /* the clock: frames since Play, or since it stopped; anchor: the frame the song's beginning lies on */
    double now, anchor;
    long off, last;                                     /* off: what the timeline is ahead of the clock, in sixteenths. last: the sixteenth its choices were made for */
    int at, newstep;
    uint32_t epoch, seen[NS];
    rx_uni dial;
    uint8_t is[NS], open[NS];                           /* what each station is (RXS_*); it can be heard */
    aim_t x; cell_t c; int way, why;
    hit_t early[NS]; uint32_t nearly;                   /* hits a little before the sixteenth they belong to */
    float hits[NS];
    hit_t newest[NS];                                   /* each station's last hit */
    /* the sound */
    const rx_kept *kp[NS]; kept_t kv[NS];
    double sg[NS], sg0[NS], mg[NS], pw[NS], gate, gateV, gateHold; int npw[NS];
    piece_t vo[NV];
    double lp, hp, sdec;
    float fl1, fl2, fr1, fr2, hl, hl2, hr, bl, bb, bl2, bb2, nb, nl, pk, pk1, senv, wenv, crl, crr;
    double wf[2], wa[2], wa1[2], wph[2]; int wn[2];
    int crn, any; double bleedOn, avc, slow, on, on0;
    int32_t nseed;
    struct { double dk, drv, ha, la, wid, bf, pf, pg, duck, sf, sp, st, crack, dirtk, lev, w0, w1; int hold, bits; } s;       /* this grid's */
    int hkey; uint32_t scale; int root;                 /* (up to here is what the picture reads) */
    float in[NS][2][TICK], out[2][TICK];
    int recat[NS][2]; uint8_t recbuf[NS];
    int16_t scrap[NS][2][2][SCRAP];                     /* the beginning of each station's two newest notes */
} rad;
static rad *RST[FD_NT];

const float *(*rx_air)(int k, int side) = x_key_at;
int (*rx_station_is)(int t, int k) = rx_is_to;
int (*rx_why)(int t, int k) = rx_why_not;
void (*rx_count)(int t, int r, double at, int *i, int *n) = rx_beats;

int rx_is(int t) { return t >= 0 && t < FD_NT && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BADREC; }
static const thrown_t *top(const rad *z) { return z->nthrown ? &z->thrown[z->nthrown - 1] : 0; }
static inline float val(const rad *z, int k) { return z->lk >> k & 1 ? z->lv[k] : z->nthrown && k != RX_ONHIT ? z->thrown[z->nthrown - 1].v[k] : z->v[k]; }
static inline int pick(const rad *z, int k) { return (int)val(z, k); }
static int uni_of(const rad *z) { return z->nthrown ? z->thrown[z->nthrown - 1].uni : z->uni; }
static float within(int k, float v)                     /* whatever a file or a modulator puts there */
{
    const float hi = RX_MAX[k] ? RX_MAX[k] : 1;
    v = !(v > 0) ? 0 : v > hi ? hi : v;
    return RX_MAX[k] ? (float)lroundf(v) : v;
}

/* ------------------------------------------------------------------ where the needle stands, and what that makes of each cell of time */
static void hands(rad *z)                               /* what is held pulls the needle to it, and lets it go by SLIP */
{
    const double dt = TICK;
    if (z->nheld) {
        const int k = rx_station(z->held[0]), gap = !z->open[k];
        const double press = gap ? 0 : clamp(fmax((double)z->heldv[0], (double)fmaxf(z->press, md_each_press(z->track - 1, z->heldc[0]))), 0, 1);       /* (a gap has nothing to receive) */
        z->pullTo = z->dial.place[k] + z->dial.side[k] * 0.3 * pow(1 - press, 1.5);
        z->pull += (1 - z->pull) * (1 - exp(-dt / (0.012 * z->sr))), z->hand += (press - z->hand) * (1 - exp(-dt / ((press > z->hand ? 0.25 : 0.12) * z->sr)));
    } else if (z->pull > 0 || z->hand > 0) {
        const double sl = val(z, RX_SLIP), k = exp(-dt / ((0.02 + 3 * sl * sl) * 16 * z->step));
        z->pull *= k, z->hand *= k;
        if (z->pull < 0.002)
            z->pull = 0;
    }
}
static void aim(const rad *z, double pos, aim_t *x)     /* pos: in sixteenths of the song */
{
    const rx_uni *U = &z->dial;
    const double T = TAU * (pos / 16) / 8 * (0.25 * pow(16, val(z, RX_PACE))), lock = val(z, RX_LOCK), fade = val(z, RX_FADE), reach = 0.35 + 0.95 * (double)val(z, RX_REACH), rec = val(z, RX_RECEP);
    double u = (double)val(z, RX_TUNE) * NS, sig[NS];
    int k, near = -1, a = -1, b = -1, h0 = -1, h1 = -1;
    for (k = 0; k < NS; k++)
        if (z->open[k] && (near < 0 || fabs(U->place[k] - u) < fabs(U->place[near] - u)))
            near = k;
    if (near >= 0) {                                    /* LOCK: a station nearby pulls the needle in, as the lock on a good set does */
        const double d = u - U->place[near];
        u = U->place[near] + d * (1 - lock * sm(0.5, 0, fabs(d)));
    }
    u += (double)val(z, RX_DRIFT) * 0.45 * (sin(T) + 0.6 * sin(T * 1.618 + 1) + 0.4 * sin(T * 2.7 + 2.2)) / 1.6;
    u += (z->pullTo - u) * z->pull, u = clamp(u, 0, NS);
    x->u = u, x->q = clamp(rec + (1 - rec) * z->hand, 0, 1);
    for (k = 0; k < NS; k++) {
        const double d = fabs(u - U->place[k]), f = fade > 0 ? 1 - fade * (0.5 - 0.5 * cos(T * (0.9 + 0.35 * rx_hash(U->n, k, 5)) + 6.283 * rx_hash(U->n, k, 6))) : 1;
        sig[k] = z->open[k] ? U->pow[k] * f * (1 - sm(0.12, reach, d)) + 0.0005 / (0.05 + d) : 0;
        if (z->open[k] && (a < 0 || sig[k] > sig[a]))
            a = k;
    }
    for (k = 0; k < NS; k++)
        if (z->open[k] && k != a && (b < 0 || sig[k] > sig[b]))
            b = k;
    for (k = 0; k < z->nheld && h1 < 0; k++) {          /* two held: the first one's tune in the second one's beat */
        const int s = rx_station(z->held[k]);
        if (!z->open[s] || s == h0)
            continue;
        if (h0 < 0) h0 = s; else h1 = s;
    }
    x->two = h1 >= 0;
    if (x->two)
        a = h0, b = h1;
    x->a = a, x->b = b, x->phi = x->two ? 0.5 : b < 0 ? 0 : sig[b] / (sig[a] + sig[b]), x->bad = 1 - x->q, x->strong = a < 0 ? 0 : fmin(1, sig[a]);
    x->clear = clamp(x->q * (0.35 + 0.65 * x->strong) + (x->q > 0.98 ? 1 : 0), 0, 1), x->da = a < 0 ? 9 : fabs(u - U->place[a]), x->db = b < 0 ? 9 : fabs(u - U->place[b]);
}
static cell_t cell(const rad *z, long s, const aim_t *x)        /* the choices for the cell of time that sixteenth s of the song lies in */
{
    const int len = GRIDS[pick(z, RX_GRID)], pat = PATS[pick(z, RX_PAT)] * 16, c = (int)(s % pat) / len, seed = z->dial.n * 31 + x->a * 8 + x->b,
              beat = z->beat >= 0 && z->open[z->beat] ? z->beat : -1, bits = z->bits >= 0 && z->open[z->bits] ? z->bits : -1;
    cell_t o = { x->a, x->a, -1, 0 };
#define H(i) rx_hash(seed, c, i)
    if (x->a >= 0 && (x->b >= 0 || beat >= 0)) {
        const double edge = clamp(x->phi * 2 + 0.5 * x->bad - 0.12, 0, 1), pr = x->two || beat >= 0 ? 1 : clamp(edge * 1.25 * x->bad * 1.7, 0, 1) * (double)val(z, RX_BORROW),
                     pm = x->two || x->b < 0 ? 0 : 0.5 * sm(0.55, 1, x->phi * 2) * clamp(x->bad * 2, 0, 1);
        o.m = H(1) < pm ? x->b : x->a, o.r = H(2) < pr ? (beat >= 0 ? beat : o.m == x->a ? x->b : x->a) : o.m;
    }
    if (bits >= 0)
        o.c = bits;
    else if (H(3) < (double)val(z, RX_BLEED) * (0.15 + 0.85 * x->bad)) {       /* a station from along the dial: the nearest first, as far off as FAR lets it be */
        int near[NS], n = 0, i, k;
        for (k = 0; k < NS; k++) {
            const double d = fabs(z->dial.place[k] - x->u);
            if (k == o.m || !z->open[k])
                continue;
            for (i = n++; i > 0 && fabs(z->dial.place[near[i - 1]] - x->u) > d; i--)
                near[i] = near[i - 1];
            near[i] = k;
        }
        if (n) {
            i = (int)floor(H(4) * (1 + (double)val(z, RX_FAR) * (NS - 2)));
            o.c = near[i < n ? i : n - 1];
        }
    }
    o.lost = H(5) < 0.55 * (double)val(z, RX_STATIC) * x->bad * (1 - x->strong);
#undef H
    return o;
}
static int snap(const rad *z, double n)                 /* the key's nearest note */
{
    int best = 0, k;
    double d = 99;
    for (k = (int)floor(n) - 3; k <= n + 3; k++)
        if ((!z->scale || z->scale >> (((k % 12) + 12) % 12) & 1) && fabs(k - n) < d)
            d = fabs(k - n), best = k;
    return best;
}

static double clock_of(const rad *z, double frame) { return (frame - z->anchor) / z->step; }
/* ------------------------------------------------------------------ pieces of sound: torn from a station's newest note */
static void hush(rad *z, int kind) { int i; for (i = 0; i < NV; i++) if (z->vo[i].on && z->vo[i].kind == kind && z->vo[i].left > 0) z->vo[i].left = 0; }
static piece_t *piece_new(rad *z)                       /* a free one, or the one that is nearest its end */
{
    piece_t *q = 0;
    int i;
    for (i = 0; i < NV && !q; i++)
        if (!z->vo[i].on)
            q = &z->vo[i];
    for (i = 1, q = q ? q : &z->vo[0]; q->on && i < NV; i++)
        if (z->vo[i].left < q->left)
            q = &z->vo[i];
    memset(q, 0, sizeof *q);
    return q;
}
static void tear(rad *z, int k, double gain, double len, double pan)
{
    const int b = z->recbuf[k];
    piece_t *q;
    if (z->recat[k][b] < 0)                             /* it has not been struck yet: there is nothing to tear */
        return;
    q = piece_new(z);
    q->on = 1, q->kind = 1, q->st = (uint8_t)k, q->buf = (uint8_t)b, q->to = (float)(gain * z->mg[k]), q->gl = (float)fmin(1, 1 - pan), q->gr = (float)fmin(1, 1 + pan);
    q->left = (int)fmin(len, SCRAP - 560);
    if (z->kp[k])                                       /* (-1: struck on this very line, and not there yet) */
        q->buf = 2, q->at = z->recat[k][b] ? z->kv[k].bits : -1;
}
/* DEAL: the tune's hits of this half bar, in their order, dealt out on the beat's (the mockup's pick). h: the beat's hit, l: for how many sixteenths, gone: how many
 * of them have passed already, because a hand has only now moved the needle here; -1: the beat hits now */
static void deal(rad *z, const hit_t *h, double l, double gain, double gone)
{
    const rx_kept *A = z->kp[z->c.m], *B = z->is[z->c.r] == RXS_KEPT ? z->kp[z->c.r] : 0;
    const double p = gone < 0 ? h->at : clock_of(z, z->now), at = p + (double)z->off;      /* (moved in the middle: this half bar's note, as the mockup has it) */
    const long s = (long)floor(at + (gone < 0 ? 0.25 : 0));
    double when[32];
    int a[32], na, nb = 0, i = 0, j;
    piece_t *q;
    if (!A)
        return;
    na = rx_kept_half(A, s, a, when, 32);
    if (B)
        i = rx_kept_which(B, s, at, &nb);
    else
        rx_count(z->track > 0 ? z->track - 1 : 0, z->c.r, p, &i, &nb);
    nb = nb < 1 ? 1 : nb;
    if (na)
        j = a[na <= nb ? i % na : i * na / nb < na ? i * na / nb : na - 1];
    else
        rx_kept_last(A, (double)(s & ~7L) - 0.25, &j);  /* it rests in this half bar: the last it was struck before */
    hush(z, 0), q = piece_new(z);
    if (j >= 0)
        q->at = A->h[j].skip ? A->h[j].frame + A->h[j].skip : A->h[j].frame > 48 ? A->h[j].frame - 48 : A->h[j].frame, l = gone < 0 ? fmin(l, fmax(1, (double)A->h[j].gap)) : l;
    else                                                /* it is never struck: it is heard where it stands */
        q->at = fmod((double)s, A->len) * A->per, l = fmin(l, 4);
    q->on = 1, q->kind = 0, q->st = (uint8_t)z->c.m, q->to = (float)(gain * z->mg[z->c.m]), q->gl = q->gr = 1, q->left = (int)((l * 0.96 - (gone > 0 ? gone : 0)) * z->step);
}

/* ------------------------------------------------------------------ the choices, made at each line of the grid */
static void stations(rad *z)                            /* what each station is: a gap has no signal at all */
{
    const int t = z->track > 0 ? z->track - 1 : 0;
    int k;
    for (k = 0; k < NS; k++)
        z->is[k] = (uint8_t)rx_station_is(t, k), z->open[k] = z->is[k] < RXS_SELF;
}
static void station_look(rad *z)                        /* .. and on the sound's own thread, its kept sounds asked for */
{
    int k;
    for (stations(z), k = 0; k < NS; k++)
        if (z->is[k] == RXS_KEPT)
            rx_kept_look(z->track > 0 ? z->track - 1 : 0, k);
}
static void kept_look(rad *z)                           /* .. and the sounds that are kept: asked again whenever anything may have changed them */
{
    const int t = z->track > 0 ? z->track - 1 : 0;
    int k;
    for (k = 0; k < NS; k++) {
        const rx_kept *K = z->is[k] == RXS_KEPT ? rx_kept_of(t, k) : 0;
        if (K != z->kp[k])
            z->kp[k] = K, z->kv[k].on = 0;
        if (K)
            z->mg[k] = K->mg;
    }
}
static int way_for(const rad *z, const cell_t *c, int *why)     /* HOW is the wish; what the tune's station allows is done */
{
    const int how = pick(z, RX_HOW);
    *why = RXW_CAN;
    if (c->m == c->r)
        return -1;
    if (how == RXH_OPEN)
        return RXH_OPEN;
    if (z->is[c->m] == RXS_KEPT)
        return RXH_DEAL;
    *why = rx_why(z->track > 0 ? z->track - 1 : 0, c->m);
    return *why == RXW_CAN ? RXH_NOTES : RXH_OPEN;
}
static void way_of(rad *z) { z->way = way_for(z, &z->c, &z->why); }
static uint32_t by_lane(const rad *z, uint32_t bits)    /* those of them a lane of the clip holds now */
{
    uint32_t b = 0;
    int i;
    for (i = 0; i < RX_NP && z->track > 0; i++)
        b |= (bits >> i & 1u && d_lane_has(z->track - 1, i) ? 1u : 0u) << i;
    return b;
}
static uint32_t lk_left(const rad *z, long s) { return s >= z->lkend ? by_lane(z, z->lk) : z->lk; }      /* what is still locked at sixteenth s of the clock: a step's own locks are over with it, what a lane holds is not (811) */
static void whistles(rad *z, const aim_t *x)           /* they move only on a sixteenth, and only to notes of the key */
{
    int k;
    for (k = 0; k < 2; k++) {
        const int n = snap(z, 60 + z->root + 3 + fmin(1, k ? x->db : x->da) * 12 * (1 + 2 * (double)val(z, RX_RANGE)));
        if (n != z->wn[k])
            z->wn[k] = n, z->wenv = 1;
    }
    z->lklate = 0;
}
static void brain(rad *z)
{
    double p0 = clock_of(z, z->now);
    long s = (long)floor(clock_of(z, z->now + TICK) - 1e-7) + z->off;
    aim_t x;
    if (z->dial.n != uni_of(z))
        rx_universe(uni_of(z), &z->dial);
    z->thought = 1, z->newstep = 0;
    if (z->idle && z->on < 0.0005 && !z->playing && (z->nheld || z->beat >= 0 || z->bits >= 0) && z->last < 0)
        z->anchor = z->now, p0 = 0, s = z->off, memset(z->newest, 0, sizeof z->newest);        /* (a pad while the clock stands: kept sounds begin at their beginning) */
    z->idle = !(z->playing || z->nheld || z->beat >= 0 || z->bits >= 0);
    if (z->idle && z->on < 0.0005) {
        z->on = z->pull = z->hand = 0, z->last = -1;
        return;
    }
    if (s != z->last && z->lk)
        z->lk = lk_left(z, s - z->off);
    if (s != z->last || z->last < 0)
        station_look(z);
    hands(z), aim(z, p0 + (double)z->off, &x);
    if (s != z->last) {                                 /* a sixteenth begins */
        z->last = s, z->newstep = 1;
        aim(z, (double)s, &x), z->c = cell(z, s, &x), way_of(z);
        if (z->way != RXH_DEAL)
            hush(z, 0);
        if (z->c.m == z->c.r)
            z->gateHold = 0;
        whistles(z, &x);
    } else {                                            /* a hand or a knob is heard at once, not on the next sixteenth */
        const cell_t c = cell(z, s, &x);
        if (z->lklate)
            whistles(z, &x);
        if (z->bitnow && z->bits >= 0)
            z->bitnow = 0, hush(z, 1), tear(z, z->bits, 0.9, z->step, 0);
        const int was = z->way, moved = c.m != z->c.m || c.r != z->c.r;
        if (moved)
            z->c = c;
        way_of(z);
        if (moved || was != z->way) {
            const hit_t *h = z->c.r >= 0 ? &z->newest[z->c.r] : 0;
            const double gone = h ? p0 - h->at : 99;
            hush(z, 0);
            if (z->way == RXH_DEAL && h && h->epoch == z->epoch && gone >= 0 && gone < (double)h->len)     /* in the middle of a note of the beat's */
                kept_look(z), deal(z, h, fmax(0.5, h->at + (double)h->gap - floor(p0)), 0.5 + 0.5 * (double)h->v, p0 - floor(p0));
        }
    }
    z->x = x;
}
static void strike(rad *z, const hit_t *h)              /* the borrowed beat hits: the tune is let through for as long as LENGTH says */
{
    const double len = val(z, RX_LENGTH), own = fmin((double)h->gap, (double)h->len), l = len < 0.5 ? fmax(0.35, own) * (0.25 + 1.5 * len) : own + ((double)h->gap - own) * (len * 2 - 1);
    if (z->way == RXH_OPEN)
        z->gateV = 0.65 + 0.6 * (double)h->v, z->gateHold = l * z->step * 0.92;
    else if (z->way == RXH_DEAL)
        deal(z, h, l, (0.5 + 0.5 * (double)h->v) * (1 + 0.6 * fmax(0, 1 - l)), -1);
}
static int cell_no(const rad *z, long s) { return (int)(s % (PATS[pick(z, RX_PAT)] * 16)) / GRIDS[pick(z, RX_GRID)]; }
static void struck(rad *z, int k, const hit_t *h, int timed, hit_t *now, uint32_t *got)         /* station k is, on this line of the grid */
{
    const long s = z->last;
    long b = s;
    z->recbuf[k] ^= 1, z->recat[k][z->recbuf[k]] = 0;
    if (z->idle && z->on < 0.0005)
        return;
    z->hits[k] = h->v > z->hits[k] ? h->v : z->hits[k], z->newest[k] = *h;
    if (timed)
        b = (long)floor(h->at + 0.25) + z->off;
    if (k == (z->c.r == z->x.a ? z->x.b : z->x.a)) {    /* the static keeps the beat of the station that is losing */
        z->senv = fmaxf(z->senv, 0.35f + 0.65f * h->v), z->sdec = exp(-1 / ((0.02 + 0.05 * fmin(2, (double)h->len)) * z->sr));
    }
    if (b > s && s >= 0 && cell_no(z, b) != cell_no(z, s))
        z->early[k] = *h, z->nearly |= 1u << k;
    else
        now[k] = *h, *got |= 1u << k;
}
static void hear(rad *z)                                /* the stations' hits up to the grid's next line */
{
    const double p0 = clock_of(z, z->now) + (double)z->off, p1 = clock_of(z, z->now + TICK) - 1e-7;
    const long s = z->last;
    hit_t now[NS];
    uint32_t got = 0, there = 0;
    int k;
    if (z->newstep)
        for (k = 0; k < NS; k++)
            if (z->nearly >> k & 1)
                now[k] = z->early[k], got |= 1u << k, z->nearly &= ~(1u << k);
    for (k = 0; k < NS; k++)
        for (; z->seen[k] != RING[k].n; z->seen[k]++) {
            const hit_t *h;
            if (RING[k].n - z->seen[k] > NHIT)
                z->seen[k] = RING[k].n - NHIT;
            h = &RING[k].h[z->seen[k] % NHIT];
            if (h->epoch != z->epoch)
                continue;
            if (z->playing && h->at >= p1)
                break;
            if (z->is[k] != RXS_KEPT)
                struck(z, k, h, z->playing, now, &got);
        }
    for (k = 0; k < NS && !(z->idle && z->on < 0.0005); k++)    /* .. and a kept sound's own, wherever the song is */
        if (z->kp[k]) {
            kept_t *q = &z->kv[k];
            if (!q->on || fabs(p0 - q->told) > 0.02)
                q->soon = rx_kept_next(z->kp[k], p0 - 1e-6, &q->hit);
            for (q->told = p1 + (double)z->off + 1e-7; q->soon < p1 + (double)z->off; q->soon = rx_kept_next(z->kp[k], q->soon + 1e-6, &q->hit)) {
                const rx_khit *e = &z->kp[k]->h[q->hit];
                const hit_t h = { q->soon - (double)z->off, e->v, e->len, e->gap, 0, z->epoch };
                struck(z, k, &h, 1, now, &got);
            }
        }
    there = got;
    if (z->c.r >= 0 && z->c.m != z->c.r && got >> z->c.r & 1)
        strike(z, &now[z->c.r]);
    if (z->c.c >= 0 && (there >> z->c.c & 1 || z->newstep)) {   /* bits of another station: on its own hits, or on the sixteenth while a pad asks for them */
        const double d = rx_hash(z->dial.n, (int32_t)(s % (PATS[pick(z, RX_PAT)] * 16)), 7);
        const int pad = z->bits >= 0;
        if (there >> z->c.c & 1 || (pad && d < 0.6) || d < 0.12)
            hush(z, 1), tear(z, z->c.c, (0.55 + 0.35 * d) * (pad ? 1.1 : 0.9), (pad ? 0.9 : 0.6 + 1.2 * d) * z->step, (d - 0.5) * 1.4 * 0.8);
    }
}
static void settle(rad *z)                              /* what the next 32 frames are made with */
{
    const aim_t *x = &z->x;
    const double n = TICK, sr = z->sr, bad = x->bad, clr = x->clear, dirt = val(z, RX_DIRT), *set = SETEQ[pick(z, RX_SET)];
    const double hpT = fmax(set[0], 20 + 260 * pow(1 - clr, 2.2)), lpT = fmin(set[1], 2300 * pow(8.2, pow(clr, 0.8)));
    const double gTo = z->gateHold > 0 ? z->gateV : 0, g0 = z->gate, st = (double)val(z, RX_STATIC) * pow(bad, 0.8), pul = val(z, RX_PULSE), wa = (double)val(z, RX_WHISTLE) * pow(bad, 0.7) * 0.075, glide = val(z, RX_GLIDE);
    const double lev = val(z, RX_LEVEL), pos = z->playing ? z->now - z->anchor : z->now, vib = 1 + 0.0035 * sin(pos / sr * TAU * 5.2);
    int k;
    z->gateHold -= n, z->gate += (gTo - g0) * (1 - exp(-n / ((gTo > g0 ? 0.0015 : 0.03) * sr)));
    for (k = 0; k < NS; k++) {
        const int on = z->c.m == k && !z->c.lost && z->is[k] <= RXS_KEPT && (z->c.r == k || z->way == RXH_OPEN || z->way == RXH_NOTES);
        const double to = !on ? 0 : z->way == RXH_OPEN && z->c.r != k ? z->gate : 1, a = z->sg[k];
        double b = a + (to - a) * (1 - exp(-n / (0.004 * sr)));
        if (b < 0.0004 && to == 0)
            b = 0;
        z->sg0[k] = a, z->sg[k] = b;
    }
    z->hp += (hpT - z->hp) * 0.010050506, z->lp += (lpT - z->lp) * 0.010050506;
    z->s.ha = 1 - exp(-TAU * z->hp / sr), z->s.la = 1 - exp(-TAU * z->lp / sr);
    z->s.drv = 1 + 5 * dirt * (0.3 + 0.7 * bad), z->s.dk = 1 / (1 + (z->s.drv - 1) * 0.55), z->s.wid = 0.8 * (0.35 + 0.65 * clr);
    z->s.bf = 2 * sin(M_PI * 1500 / sr), z->s.hold = 1 + (int)floor(1 + 7 * dirt), z->s.pf = set[2] > 0 ? 2 * sin(M_PI * set[3] / sr) : 0, z->s.pg = set[2] > 0 ? pow(10, set[2] / 20) - 1 : 0;
    z->s.sf = st * (1 - 0.85 * pul) * 0.05 * (1.2 - 0.6 * x->strong) + (z->c.lost ? st * 0.05 : 0), z->s.sp = st * pul * 0.2 * (1.25 - 0.5 * x->strong), z->s.st = st, z->s.crack = 0.99985 - 0.0004 * bad, z->s.dirtk = 3 + 5 * dirt;
    for (k = 0; k < 2; k++) {
        const double d = k ? x->db : x->da, to = wa * (k ? 0.7 : 1) * sm(0.05, 0.3, d) * sm(1.2, 0.6, d);
        z->wf[k] += (440 * pow(2, (z->wn[k] - 69) / 12.0) - z->wf[k]) * (1 - exp(-n / ((0.002 + 0.25 * glide * glide) * sr)));
        z->wa1[k] = z->wa[k] + (to - z->wa[k]) * (1 - exp(-n / (0.012 * sr)));
    }
    z->s.w0 = z->wf[0] * vib / sr, z->s.w1 = z->wf[1] * vib / sr;       /* (turns a frame) */
    z->on0 = z->on, z->on += ((z->idle ? 0 : 1) - z->on) * (1 - exp(-n / ((z->idle ? 0.04 : 0.003) * sr)));
    z->s.lev = lev * 1.5 * z->avc, z->s.duck = 1 - 0.35 * z->bleedOn, z->any = 0;
    for (z->s.bits = fabsf(z->bl) + fabsf(z->bb) + fabsf(z->bl2) + fabsf(z->bb2) + fabsf(z->crl) + fabsf(z->crr) > 1e-6f, k = 0; k < NV; k++)
        z->s.bits |= z->vo[k].on && z->vo[k].kind;
    if (!z->s.bits)
        z->bl = z->bb = z->bl2 = z->bb2 = z->crl = z->crr = 0;
    for (k = 0; k < NS; k++)
        z->hits[k] *= (float)exp(-n / (0.09 * sr));
}
/* ------------------------------------------------------------------ the sound, a sample at a time */
static inline float bent(float x)                       /* tanh: right to a millionth, and cheap */
{
    const float y = x > 4.9f ? 4.9f : x < -4.9f ? -4.9f : x, q = y * y;
    return y * (135135 + q * (17325 + q * (378 + q))) / (135135 + q * (62370 + q * (3150 + q * 28)));
}
static inline float wave(float p)                       /* a sine by turns, and a little of its octave: 0.12 of sin 2x. p: from 0 on, as many turns as it likes */
{
    float s, c, q;
    p -= (float)(int)(p + 0.5f), q = p * (float)TAU, q *= q;       /* (-1/2 to 1/2) */
    s = p * (float)TAU * (1 - q * (1.0f / 6) * (1 - q * (1.0f / 20) * (1 - q * (1.0f / 42) * (1 - q * (1.0f / 72) * (1 - q * (1.0f / 110) * (1 - q * (1.0f / 156)))))));
    c = 1 - q * (1.0f / 2) * (1 - q * (1.0f / 12) * (1 - q * (1.0f / 30) * (1 - q * (1.0f / 56) * (1 - q * (1.0f / 90) * (1 - q * (1.0f / 132))))));
    return s + 0.24f * s * c;
}
static void keep(rad *z, int at, int n, int from)       /* the stations as they come: this grid's, and the beginning of each one's newest notes */
{
    int k, b, i;
    for (k = 0; k < NS; k++) {
        const float *l = z->is[k] == RXS_LIVE ? rx_air(k, 0) : 0, *r = l ? rx_air(k, 1) : 0;
        float *a = z->in[k][0] + at, *c = z->in[k][1] + at;
        if (z->kp[k])                                   /* (put there already, by kept) */
            ;
        else if (l && r)
            memcpy(a, l + from, sizeof(float) * (size_t)n), memcpy(c, r + from, sizeof(float) * (size_t)n);
        else
            memset(a, 0, sizeof(float) * (size_t)n), memset(c, 0, sizeof(float) * (size_t)n);
        for (b = 0; b < 2; b++) {
            const int w = z->recat[k][b], m = w < 0 || w >= SCRAP ? 0 : SCRAP - w < n ? SCRAP - w : n;
            int16_t *p = z->scrap[k][b][0] + (w < 0 ? 0 : w), *q = z->scrap[k][b][1] + (w < 0 ? 0 : w);
            for (i = 0; i < m; i++) {
                const float x = a[i] * SCRAP_UNIT, y = c[i] * SCRAP_UNIT;
                p[i] = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x), q[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
            }
            if (m)
                z->recat[k][b] += m;
        }
    }
}
/* ---- a kept sound, played straight: round and round under the song. It keeps its pitch whatever the tempo is, so it is put right at each of
 * its hits; at the tempo it was kept at that is where it stands already, and it runs through untouched */
static inline float read1(const float *d, int n, double at) /* between two frames, as a sound of another rate is read */
{
    const int i = (int)floor(at);
    const float x = (float)(at - i);
    float a, b, c, e;
    if (i < 1 || i + 2 >= n)
        return i < 0 || i >= n ? 0 : d[i];
    a = d[i - 1], b = d[i], c = d[i + 1], e = d[i + 2];
    return b + 0.5f * x * (c - a + x * (2 * a - 5 * b + 4 * c - e + x * (3 * (b - c) + e - a)));
}
static inline void read2(const rx_kept *K, double at, float *l, float *r)
{
    const int i = (int)at;
    if ((double)i == at) {
        *l = i >= 0 && i < K->n ? K->d[i] : 0, *r = K->r ? (i >= 0 && i < K->n ? K->r[i] : 0) : *l;
        return;
    }
    *l = read1(K->d, K->n, at), *r = K->r ? read1(K->r, K->n, at) : *l;
}
static void kept(rad *z)                                /* the grid's 32 frames of each */
{
    const double a = clock_of(z, z->now) + (double)z->off, b = clock_of(z, z->now + TICK) + (double)z->off - 1e-7;
    int k, i;
    for (k = 0; k < NS; k++) {
        const rx_kept *K = z->kp[k];
        kept_t *q = &z->kv[k];
        const double inc = K ? (double)K->rate / z->sr : 1, spf = z->step * inc;     /* the sound's own frames in a sixteenth of the song */
        float *const l = z->in[k][0], *const r = z->in[k][1];
        double at;
        long turn;
        int j;
        if (!K)
            continue;
        if (z->idle && z->on < 0.0005) {
            memset(l, 0, sizeof z->in[k][0]), memset(r, 0, sizeof z->in[k][1]), q->on = 0;
            continue;
        }
        at = rx_kept_last(K, b, &j), turn = (long)floor(b / K->len);
        if (j < 0 || at < (double)turn * K->len)        /* before its first hit: from its beginning */
            at = (double)turn * K->len, j = -1;
        turn = turn * (RX_NKHIT + 1) + j + 1;
        if (!q->on || q->turn != turn || fabs(a - q->next) > 0.02) {
            const int from = j < 0 ? 0 : K->h[j].frame, to = j + 1 < K->nh ? K->h[j + 1].frame : K->use;
            const double here = from + (a - at) * spf, time = ((j + 1 < K->nh ? K->h[j + 1].at : K->len) - (j < 0 ? 0 : K->h[j].at)) * spf;
            if (!q->on || fabs(here - q->at) > 2.5 * inc) {
                q->was = q->at, q->gw = q->on ? q->heard : 0, q->g = 0, q->at = inc == 1 ? floor(here + 0.5) : here;
            }
            q->on = 1, q->turn = turn, q->stop = to, q->ends = j + 1 >= K->nh || time > to - from + 2.5 * inc;       /* (slower: it never runs into its next hit) */
        }
        q->next = b + 1e-7;
        if (!z->recat[k][z->recbuf[k]])
            q->bits = q->at, z->recat[k][z->recbuf[k]] = SCRAP;
        if (z->c.m != k && z->sg[k] == 0) {             /* nobody hears it: it goes on, unread */
            const double left = (double)q->stop - q->at - inc * (TICK - 1);
            q->at += inc * TICK, q->g = q->g + TICK / 24.0f < 1 ? q->g + TICK / 24.0f : 1, q->gw = q->gw > TICK / 128.0f ? q->gw - TICK / 128.0f : 0;
            q->heard = q->g * (!q->ends || left >= 64 ? 1 : left <= 0 ? 0 : (float)(left / 64));
            memset(l, 0, sizeof z->in[k][0]), memset(r, 0, sizeof z->in[k][1]);
            continue;
        }
        for (i = 0; i < TICK; i++) {
            float x, y, g = q->g;
            if (q->ends) {
                const double left = (double)q->stop - q->at;
                g *= left <= 0 ? 0 : left < 64 ? (float)(left / 64) : 1;
            }
            read2(K, q->at, &x, &y), l[i] = x * g, r[i] = y * g, q->heard = g;
            if (q->gw > 0) {
                read2(K, q->was, &x, &y), l[i] += x * q->gw, r[i] += y * q->gw, q->was += inc, q->gw -= 1.0f / 128;
            }
            q->at += inc, q->g = q->g + 1.0f / 24 < 1 ? q->g + 1.0f / 24 : 1;
        }
    }
}
static inline float soft(float v) { return v > 0.7f ? 0.7f + 0.28f * bent((v - 0.7f) / 0.28f) : v < -0.7f ? -0.7f + 0.28f * bent((v + 0.7f) / 0.28f) : v; }
static void piece(rad *z, piece_t *o, float *l, float *r, int n)
{
    const int own = !o->kind || o->buf == 2;            /* of a kept sound */
    const int16_t *a = own ? 0 : z->scrap[o->st][o->buf][0], *b = own ? 0 : z->scrap[o->st][o->buf][1];
    const rx_kept *K = own ? z->kp[o->st] : 0;
    const float gl = o->gl * (o->kind ? 1 : (float)z->s.duck), gr = o->gr * (o->kind ? 1 : (float)z->s.duck);
    const float up = 1.0f / (o->kind ? 60 : 90), dn = 1.0f / (o->kind ? 500 : 900);
    int i;
    for (i = 0; i < n; i++) {
        if (o->left > 0) {
            o->left--;
            if (o->g < o->to)
                o->g = o->g + up < o->to ? o->g + up : o->to;
        } else {
            o->g -= dn;
            if (o->g <= 0 || o->p >= SCRAP) {
                o->on = 0;
                return;
            }
        }
        if (own) {                                      /* read where it lies, round its end */
            float x, y;
            if (!K) {
                o->on = 0;
                return;
            }
            if (o->at < 0)
                o->at = z->kv[o->st].bits;
            read2(K, o->at, &x, &y);
            if (o->kind)                                /* bits: in 16 bits, as a live station's are kept, so that a faint tail is silence for both */
                x = (float)(int)(x * SCRAP_UNIT) / SCRAP_UNIT, y = (float)(int)(y * SCRAP_UNIT) / SCRAP_UNIT;
            l[i] += x * o->g * gl, r[i] += y * o->g * gr, o->at += (double)K->rate / z->sr, o->at -= o->at >= K->use ? K->use : 0;
            continue;
        }
        l[i] += (float)a[o->p] * (1 / SCRAP_UNIT) * o->g * o->gl, r[i] += (float)b[o->p] * (1 / SCRAP_UNIT) * o->g * o->gr, o->p++;
    }
}
static void frames(rad *z, int at, int n)               /* frames at .. at + n of this grid, n 32 at the most. Each part by itself, so that a machine can take four at a time; what is not heard is not made */
{
    float l[TICK] = { 0 }, r[TICK] = { 0 }, a[TICK] = { 0 }, b[TICK] = { 0 }, M[TICK], D[TICK], A[TICK], B[TICK];
    int i, k, over = 0;
    for (k = 0; k < NS; k++) {
        const float g0 = (float)(z->sg0[k] * z->mg[k] * z->s.duck), d = (float)((z->sg[k] - z->sg0[k]) * z->mg[k] * z->s.duck / TICK), *x = z->in[k][0] + at, *y = z->in[k][1] + at;
        if (z->sg0[k] == 0 && z->sg[k] == 0)
            continue;
        for (i = 0; i < n; i++) {
            const float g = g0 + d * (float)(at + i + 1);
            l[i] += x[i] * g, r[i] += y[i] * g;
        }
    }
    for (k = 0; k < NV; k++)
        if (z->vo[k].on)
            piece(z, &z->vo[k], z->vo[k].kind ? a : l, z->vo[k].kind ? b : r, n);
    {
        const float drv = (float)(0.5 * z->s.drv), dk = (float)z->s.dk, dd = (float)(z->s.wid * 0.5 * z->s.dk * fmin(z->s.drv, 2));
        for (i = 0; i < n; i++)
            M[i] = bent((l[i] + r[i]) * drv) * dk, D[i] = (l[i] - r[i]) * dd;
    }
    {                                                   /* the set: its low cut, its high cut, its bump */
        const float ha = (float)z->s.ha, la = (float)z->s.la, pf = (float)z->s.pf, pg = (float)(z->s.pg * 0.9);
        float hl = z->hl, hl2 = z->hl2, hr = z->hr, l1 = z->fl1, l2 = z->fl2, r1 = z->fr1, r2 = z->fr2, pk = z->pk, pk1 = z->pk1;
        for (i = 0; i < n; i++) {
            float m = M[i], d = D[i];
            hl += (m - hl) * ha, m -= hl, hl2 += (m - hl2) * ha, m -= hl2, hr += (d - hr) * ha, d -= hr;
            l1 += (m - l1) * la, l2 += (l1 - l2) * la, r1 += (d - r1) * la, r2 += (r1 - r2) * la;
            M[i] = l2, D[i] = r2;
        }
        for (i = 0; i < n && pf > 0; i++)
            pk += pf * pk1, pk1 += pf * (M[i] - pk - 0.9f * pk1), M[i] += pk1 * pg;
        z->hl = hl, z->hl2 = hl2, z->hr = hr, z->fl1 = l1, z->fl2 = l2, z->fr1 = r1, z->fr2 = r2, z->pk = pk, z->pk1 = pk1;
    }
    for (i = 0; i < n; i++)
        A[i] = M[i] + D[i], B[i] = M[i] - D[i];
    if (z->s.bits) {                                    /* the bits: a narrow band, driven hard, held for a few samples */
        const float bf = (float)z->s.bf, kd = (float)z->s.dirtk;
        float x = z->bl, x1 = z->bb, y = z->bl2, y1 = z->bb2, cl = z->crl, cr = z->crr, p[TICK], q[TICK];
        for (i = 0; i < n; i++) {
            if (++z->crn >= z->s.hold) {
                z->crn = 0, cl = a[i], cr = b[i];
                if (cl != 0 || cr != 0)
                    z->any = 1;
            }
            x += bf * x1, x1 += bf * (cl - x - 0.75f * x1), y += bf * y1, y1 += bf * (cr - y - 0.75f * y1);
            p[i] = x1 * kd, q[i] = y1 * kd;
        }
        for (i = 0; i < n; i++)
            A[i] += bent(p[i]) * 0.42f, B[i] += bent(q[i]) * 0.42f;
        z->bl = x, z->bb = x1, z->bl2 = y, z->bb2 = y1, z->crl = cl, z->crr = cr;
    } else
        z->crn = z->crn + 1 >= z->s.hold ? (n - 1) % z->s.hold : (z->crn + n) % z->s.hold;        /* (counted on, as if it had been played) */
    {                                                   /* the static */
        const float st = (float)(z->s.st * 0.35), sf = (float)(z->s.sf * 2.2), sp = (float)(z->s.sp * 2.2), crack = (float)(z->s.crack * 2147483648.0), sdec = (float)z->sdec;
        float nb = z->nb, nl = z->nl, se = z->senv, N[TICK];
        uint32_t w = (uint32_t)z->nseed;
        for (i = 0; i < n; i++) {
            const float v = (float)(int32_t)(w = w * 1664525u + 1013904223u);
            nb += 0.55f * (v * (1 / 2147483648.0f) - nb), nl += 0.12f * (nb - nl), se *= sdec;
            N[i] = (nb - nl) * (sf + sp * se) + (v > crack || v < -crack ? v * (1 / 2147483648.0f) * st : 0);
        }
        for (i = 0; i < n; i++)
            A[i] += N[i], B[i] += N[i] * 0.96f;
        z->nb = nb, z->nl = nl, z->senv = se, z->nseed = (int32_t)w;
    }
    {                                                   /* the whistles */
        float we[TICK], e = z->wenv;
        for (i = 0; i < n; i++)
            we[i] = 0.55f + 0.45f * e, e *= 0.99988f;
        z->wenv = e;
        for (k = 0; k < 2; k++) {
            const float p = (float)z->wph[k], w = (float)(k ? z->s.w1 : z->s.w0), g = (float)z->wa[k], d = (float)((z->wa1[k] - z->wa[k]) / TICK), x = k ? 0.7f : 1.2f, y = k ? 1.2f : 0.7f;
            if (z->wa[k] < 1e-6 && z->wa1[k] < 1e-6)
                continue;
            for (i = 0; i < n; i++) {
                const float t = (float)(at + i + 1), v = wave(p + w * t) * (g + d * t) * we[i];
                A[i] += v * x, B[i] += v * y;
            }
        }
    }
    {
        const float g = (float)(z->on0 * z->s.lev), e = (float)((z->on - z->on0) * z->s.lev / TICK);
        float *const o = z->out[0] + at, *const q = z->out[1] + at;
        for (i = 0; i < n; i++) {
            const float t = g + e * (float)(at + i + 1);
            o[i] = A[i] * t, q[i] = B[i] * t;
            over |= o[i] > 0.7f || o[i] < -0.7f || q[i] > 0.7f || q[i] < -0.7f;
        }
        for (i = 0; over && i < n; i++)
            o[i] = soft(o[i]), q[i] = soft(q[i]);
    }
}
static float square(const float *a, const float *b) { float e = 0; int i; for (i = 0; i < TICK; i++) e += a[i] * a[i] + b[i] * b[i]; return e; }
static void after(rad *z)                               /* the grid is full: what was heard, measured */
{
    const double lv = val(z, RX_LEVEL);
    int k;
    for (k = 0; k < NS; k++) {                          /* each station's mean since Play, while it sounds; it begins as if it were right */
        const double e = z->kp[k] ? 0 : (double)square(z->in[k][0], z->in[k][1]) / (2 * TICK), from = 0.5 * z->sr / TICK;       /* (a kept sound's is known) */
        if (e > 1e-5)
            z->pw[k] += e, z->npw[k]++, z->mg[k] = clamp(sqrt(EVEN / ((EVEN * from + z->pw[k]) / (from + z->npw[k]))), 0.25, 4);
    }
    if (!z->idle && z->s.lev > 0.001) {                 /* the slow volume */
        const double e = (double)square(z->out[0], z->out[1]) / (2 * TICK * (lv / 0.8) * (lv / 0.8) * z->avc * z->avc), c = 1 - exp(-TICK / (1.2 * z->sr));
        z->slow += (e - z->slow) * c, z->avc += (clamp(pow(sqrt(0.0092 / fmax(1e-5, z->slow)), 0.7), 0.5, 1.6) - z->avc) * c;
    }
    z->bleedOn += (z->any - z->bleedOn) * 0.061916847;
    for (k = 0; k < 2; k++)
        z->wa[k] = z->wa1[k], z->wph[k] += (k ? z->s.w1 : z->s.w0) * TICK, z->wph[k] -= floor(z->wph[k]);
}

/* ------------------------------------------------------------------ the class */
static void own(rad *z) { z->nthrown = 0; }             /* back to the player's own sound */
static void anew(rad *z)                                /* Play: all that is counted begins again, so that a song is the same each time it is played */
{
    int k;
    if (z->on < 0.0005) {
        z->lp = 18000, z->hp = 20, z->wf[0] = 400, z->wf[1] = 600, z->on = z->on0 = 0;
        z->fl1 = z->fl2 = z->fr1 = z->fr2 = z->hl = z->hl2 = z->hr = z->bl = z->bb = z->bl2 = z->bb2 = z->nb = z->nl = z->pk = z->pk1 = z->crl = z->crr = 0;
        z->wa[0] = z->wa[1] = z->wa1[0] = z->wa1[1] = z->wph[0] = z->wph[1] = 0, z->gate = 0, z->bleedOn = 0;
        memset(z->sg, 0, sizeof z->sg), memset(z->sg0, 0, sizeof z->sg0), memset(z->vo, 0, sizeof z->vo);
    }
    z->now = z->anchor = 0, z->at = TICK, z->thought = z->newstep = 0, z->last = -1, z->nseed = 12345, z->senv = 0, z->sdec = 0.999, z->wenv = 0, z->crn = 0, z->wn[0] = z->wn[1] = 0;
    z->gateHold = z->gateV = 0, z->avc = 1, z->slow = 0.01, z->nearly = 0, z->hasact = 0, z->loose = 0, z->lk = 0;
    if (!z->nheld)
        z->pull = z->hand = 0;
    own(z);
    z->epoch = EPOCH;
    for (k = 0; k < NS; k++) {
        z->mg[k] = z->kp[k] ? z->kp[k]->mg : 1, z->kv[k].on = 0, z->pw[k] = 0, z->npw[k] = 0, z->hits[k] = 0, z->recat[k][0] = z->recat[k][1] = -1, z->recbuf[k] = 0;
        z->seen[k] = RING[k].n > NHIT ? RING[k].n - NHIT : 0;
    }
}
static void key_of_track(rad *z)                        /* the key the whistles keep to: the track's own, read again when it changes */
{
    const fd_track *k = &P.t[z->track > 0 ? (z->track - 1) & (FD_NT - 1) : 0];
    const int now = 1 + 32 * (m_t_scale(k) + 1) + 4096 * m_t_root(k);
    int i;
    if (z->hkey == now)
        return;
    z->hkey = now, z->scale = 0, z->root = m_t_root(k);
    for (i = 0; i < 12 && m_t_scale(k) >= 0; i++)
        z->scale |= m_t_in_scale(k, 60 + i) ? 1u << i : 0;
}
static void enter(rad *z, const fd_inctx *x)            /* every call that has the clock: where the song is, and what was turned */
{
    const int t = z->track > 0 ? (z->track - 1) & (FD_NT - 1) : 0;
    int i, j;
    if (!z->ready) {
        z->ready = 1, z->sr = x->rate > 0 ? x->rate : FD_SR, z->beat = z->bits = -1, z->dial.n = -1, z->did.n = 0, z->x.a = z->x.b = -1, z->c.m = z->c.r = z->c.c = -1, z->way = -1;
        for (i = 0; i < RX_NP; i++)
            z->v[i] = within(i, x->v[i]);
        anew(z), station_look(z);
    }
    kept_look(z);                                       /* (before anything asks for them: a command may have let one go) */
    for (i = 0; i < RX_NP; i++) {                       /* a value turned lies over everything thrown */
        const float v = within(i, x->v[i]);
        if (z->v[i] == v)
            continue;
        z->v[i] = v;
        for (j = 0; j < z->nthrown && i != RX_ONHIT; j++)
            z->thrown[j].v[i] = v;
    }
    z->uni = P.t[t].sblob[RXB_UNI] < 0 || P.t[t].sblob[RXB_UNI] >= RX_SIDES ? 0 : P.t[t].sblob[RXB_UNI];
    key_of_track(z);
    z->bpm = x->bpm > 1 ? (double)x->bpm : 120, z->step = 15 / z->bpm * z->sr;
    if (x->playing && (!z->was || x->beats < z->beats || z->epoch != EPOCH))        /* (the last: a key pressed between Play and the first block) */
        anew(z);
    if (!x->playing && z->was)                          /* stopped: it begins again from the top */
        own(z), z->now = z->anchor = 0, z->off = 0, z->last = -1, z->lk = 0, z->nearly = 0, z->epoch = EPOCH;
    if (x->playing) {                                   /* (TICK - at: frames of the grid that are not given yet) */
        const double a = z->now - (z->at < TICK ? TICK - z->at : 0) - x->beats * 4 * z->step;
        float pos;
        if (!z->was || fabs(a - z->anchor) > 0.01)
            z->anchor = a;
        z->off = (P.afol >> t & 1) && !rc_scene_on() && q_arr_pos(&pos) ? lround((double)pos - x->beats * 4) : 0;
    }
    z->playing = z->was = x->playing != 0, z->beats = x->beats, z->press = (float)clamp((double)x->press, 0, 1);
}
static double here(const rad *z) { return clock_of(z, z->at < TICK ? z->now - TICK + z->at : z->now); }        /* the clock now, in sixteenths */
static void act(rad *z, int k)                          /* ON HIT: the sound nudged, a universe thrown, or one of those taken back. It lies over the player's own values and never changes them */
{
    const double at = here(z);
    thrown_t q;
    long s;
    int n, moved = 0;
    if (k <= RXA_OFF || k > RXA_UNDO)
        return;
    if (z->hasact && at >= z->actAt && at - z->actAt < 0.24)    /* (a chord acts once) */
        return;
    z->hasact = 1, z->actAt = at, s = z->playing ? (long)floor(at + 0.25) + z->off : --z->loose;
    n = 1 + (int)floor(rx_hash((int32_t)s, 17, z->uni) * 1023);
    if (k == RXA_UNDO)
        z->nthrown -= z->nthrown > 0;
    else {
        if (z->nthrown)
            q = z->thrown[z->nthrown - 1];
        else
            memcpy(q.v, z->v, sizeof q.v), q.uni = z->uni, q.nudges = q.dice = 0;
        if (k == RXA_DICE)
            memcpy(q.v, z->v, sizeof q.v), rx_throw(n, q.v), q.uni = n, q.dice = 1, q.nudges = 0;
        else
            moved = rx_nudge(q.v, n), q.nudges++;
        if (z->nthrown == NTHROWN)
            memmove(z->thrown, z->thrown + 1, sizeof z->thrown[0] * (NTHROWN - 1)), z->nthrown--;
        z->thrown[z->nthrown++] = q;
    }
    z->did.n++, z->did.k = k, z->did.moved = moved;
}
static void step_lock(rad *z, uint32_t bits, const float *lv)   /* a step's locks: its own, until it is over */
{
    const fd_play *p = &Q.tr[z->track > 0 ? (z->track - 1) & (FD_NT - 1) : 0];
    const fd_track *k = &P.t[z->track > 0 ? (z->track - 1) & (FD_NT - 1) : 0];
    const int c = z->playing ? p->clip : -1, ticks = c >= 0 && c < FD_NCA ? q_step_ticks(&k->clip[c], 0) : FD_STEP;
    int i, moved = 0;
    bits &= (1u << RX_NP) - 1;
    if (!bits)
        return;
    if (bits & ~by_lane(z, bits))                       /* (a lane's makes no step's last longer) */
        z->lkend = (long)floor(here(z) + 0.25) + (ticks > FD_STEP ? (ticks + FD_STEP - 1) / FD_STEP : 1);
    for (i = 0; i < RX_NP; i++)
        if (bits >> i & 1) {
            const float v = within(i, lv[i]);
            moved |= !(z->lk >> i & 1) || z->lv[i] != v;
            z->lv[i] = v;
        }
    z->lk |= bits;
    if (moved)                                          /* (a lane tells the same again at every step: that is no news, or its whistles were other ones than under the knob standing there: 815) */
        z->lklate = z->last >= 0 && here(z) + (double)z->off - (double)z->last < 2 * TICK / z->step;       /* (a step that begins on the last tick of a stretch is played in the next one, and the choice is made by then: 811) */
}
static void rx_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    rad *z = state;
    const uint32_t w = n->lockw ? n->lockw[0] : n->lockmask;
    const float v = (float)(n->vel < 1 ? 1 : n->vel > 127 ? 127 : n->vel) / 127.0f;
    int i;
    enter(z, x);
    step_lock(z, w, n->lockv);
    if (n->pitch >= RX_NOTE_TOP) {
        act(z, pick(z, RX_ONHIT));
        for (i = 0; i < z->nheld && z->held[i] != n->pitch; i++)
            ;
        if (i == z->nheld && i < 16)
            z->held[z->nheld++] = n->pitch;
        if (i < 16)
            z->heldv[i] = v, z->heldc[i] = (uint8_t)n->chan, z->hand = fmax(z->hand, z->open[rx_station(n->pitch)] ? 0.3 : 0);
        return;
    }
    if (w >> RX_ONHIT & 1)                              /* the other rows act only by their own step */
        act(z, pick(z, RX_ONHIT));
    if (n->pitch >= RXN_BEAT && n->pitch < RXN_BEAT + NS)
        z->beat = n->pitch - RXN_BEAT;
    else if (n->pitch >= RXN_BITS && n->pitch < RXN_BITS + NS)
        z->bits = n->pitch - RXN_BITS, z->bitnow = 1;
}
static void rx_off(void *state, const fd_inctx *x, int pitch)
{
    rad *z = state;
    int i;
    enter(z, x);
    for (i = 0; i < z->nheld && z->held[i] != pitch; i++)
        ;
    if (i < z->nheld)
        for (z->nheld--; i < z->nheld; i++)
            z->held[i] = z->held[i + 1], z->heldv[i] = z->heldv[i + 1], z->heldc[i] = z->heldc[i + 1];
    if (pitch == RXN_BEAT + z->beat && z->beat >= 0)
        z->beat = -1;
    if (pitch == RXN_BITS + z->bits && z->bits >= 0)
        z->bits = -1;
}
static void rx_all_off(void *state)
{
    rad *z = state;
    if (z->ready)
        z->nheld = 0, z->beat = z->bits = -1, z->bitnow = 0, z->lk = 0, hush(z, 0), hush(z, 1);
}
static void rx_lockw(void *state, const uint32_t *bits, const float *lockv)
{
    rad *z = state;
    uint32_t back = 0;
    int i;
    if (z->track > 0)
        d_rx_clock(z->track - 1);                       /* (as a note's: the first step's, and a lane's at Play, were wiped when the song began, a moment later: 811) */
    if (!z->ready)
        return;
    for (i = 0; i < RX_NP; i++)
        if (bits[0] >> i & 1 && md_free(lockv[i]))
            back |= 1u << i;
    z->lk &= ~back;
    step_lock(z, bits[0] & ~back, lockv);
    if ((bits[0] & ~back) >> RX_ONHIT & 1)              /* a step with the lock and no note acts too */
        act(z, pick(z, RX_ONHIT));
}
void rx_enter(void *state, const void *inctx) { enter(state, inctx); }
void rx_brain(void *state, const void *inctx)
{
    rad *z = state;
    enter(z, inctx);
    if (z->at >= TICK && !z->thought)
        brain(z);
}
static int rx_run(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    rad *z = state;
    int i = 0, k, m;
    enter(z, x);
    while (i < n) {
        if (z->at >= TICK) {
            if (!z->thought)
                brain(z);
            kept_look(z), hear(z), kept(z), z->thought = 0, z->at = 0, z->now += TICK;
            if (!(z->idle && z->on < 0.0005)) {
                z->now -= TICK, settle(z), z->now += TICK;
            }
        }
        m = TICK - z->at < n - i ? TICK - z->at : n - i;
        keep(z, z->at, m, i);
        if (z->idle && z->on < 0.0005 && z->on0 < 0.0005)
            memset(z->out[0] + z->at, 0, sizeof(float) * (size_t)m), memset(z->out[1] + z->at, 0, sizeof(float) * (size_t)m);
        else
            frames(z, z->at, m);
        for (k = 0; k < m; k++)
            l[i + k] += z->out[0][z->at + k], r[i + k] += z->out[1][z->at + k];
        z->at += m, i += m;
        if (z->at >= TICK)
            after(z);
    }
    return !z->idle || z->on > 0.0005;
}
static int rx_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const rad *z = state;
    const int id = (int)*out;
    if (!what) {
        if (id < 0 || id >= RX_NP)
            return 0;
        *out = z->ready && (z->nthrown || z->lk) && id != RX_ONHIT ? val(z, id) : x->v[id];
        return 1;
    }
    if (what != 2 || !z->ready || z->idle)
        return -1;
    *out = (float)fmin(1, sqrt(z->slow) * 3);
    return 1;
}
const fd_inclass E_BADREC = { DT_BADREC, sizeof(rad), rx_on, rx_off, rx_all_off, rx_run, 0, rx_peek, rx_lockw };
int rx_now_of(int t, rx_now *w)
{
    const rad *z = RST[t & (FD_NT - 1)];
    memset(w, 0, sizeof *w), w->way = -1, w->length = 0.5f;
    if (!z || !z->ready || !z->playing)
        return 0;
    if (z->way >= 0 && z->c.m != z->c.r)
        w->way = z->way;
    w->m = z->c.m, w->r = z->c.r, w->fresh = z->newstep, w->off = z->off, w->length = val(z, RX_LENGTH);
    w->near = (z->x.a >= 0 ? 1u << z->x.a : 0) | (z->x.b >= 0 ? 1u << z->x.b : 0) | (z->beat >= 0 ? 1u << z->beat : 0) | (z->c.r >= 0 ? 1u << z->c.r : 0);
    return 1;
}
int rx_early(int t, double at)
{
    const rad *z = RST[t & (FD_NT - 1)];
    const long b = z ? (long)floor(at + 0.25) + z->off : 0;
    return z && z->last >= 0 && b > z->last && cell_no(z, b) != cell_no(z, z->last);
}
int rx_now_at(int t, double at, rx_now *w)
{
    rad *z = RST[t & (FD_NT - 1)];
    const int is = rx_now_of(t, w);
    if (is && rx_early(t, at)) {                        /* a cell to come: from its numbers, as brain() will make it when it begins, if nobody touches it till then */
        const long b = (long)floor(at + 0.25) + z->off;
        const uint32_t lk = z->lk;
        aim_t x;
        cell_t c;
        int why;
        z->lk = lk_left(z, b - z->off);                 /* (a step's locks may be over by then) */
        aim(z, (double)b, &x), c = cell(z, b, &x), w->way = way_for(z, &c, &why), z->lk = lk;
        w->m = c.m, w->r = c.r;
        if (why == RXW_TAKEN)                           /* (another radio's now: who has it then is for the caller to find) */
            w->way = RXH_NOTES;
    }
    return is;
}

void rx_bind(void *state, int t) { rad *z = state; z->track = t + 1, RST[t & (FD_NT - 1)] = z; }
static struct { uint32_t id; int n; uint64_t at[RX_NP]; rx_sound s[RX_NPAST]; } PAST[FD_NT];      /* (at: when a value was turned last, and one; 0 not since anything else was kept) */
static void past_sweep(void);
void rx_unbind(void *state)
{
    const rad *z = state;
    if (z->track && RST[(z->track - 1) & (FD_NT - 1)] == z)
        RST[(z->track - 1) & (FD_NT - 1)] = 0, rx_kept_drop((z->track - 1) & (FD_NT - 1), 0);
    past_sweep();
}
void rx_forget(void)                                    /* the engine begun again: every state is freed */
{
    int t;
    for (t = 0; t < FD_NT; t++)
        rx_kept_drop(t, 1);
    memset(RST, 0, sizeof RST), memset(PAST, 0, sizeof PAST);
}
void rx_fresh(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (RST[t]) {
            const int track = RST[t]->track;
            memset(RST[t], 0, sizeof *RST[t]), RST[t]->track = track;
        }
    memset(PAST, 0, sizeof PAST), memset(RING, 0, sizeof RING);
}
void rx_own(int t) { if (RST[t & (FD_NT - 1)]) own(RST[t & (FD_NT - 1)]); }

/* ------------------------------------------------------------------ presets and its name */
int rx_preset_n(void) { return RX_NPRE; }
const char *rx_preset_name(int i) { return RX_PRE[(i % RX_NPRE + RX_NPRE) % RX_NPRE].name; }
void rx_preset(int i, float *v, int16_t *blob)
{
    i = (i % RX_NPRE + RX_NPRE) % RX_NPRE;
    memcpy(v, RX_PRE[i].v, sizeof RX_PRE[0].v);
    if (blob)
        blob[RXB_UNI] = (int16_t)RX_PRE[i].uni, blob[RXB_NUDGES] = 0;
}
void rx_blob_loaded(int16_t *b, const int16_t *was)
{
    int i, any = 0;
    for (i = 0; i < RX_NKEPT; i++)
        any |= b[RXB_MOM + i * RX_VMOM] > 0;
    if (!any)
        memcpy(b + RXB_MOM, was + RXB_MOM, sizeof *b * (RX_BLOB - RXB_MOM));
    memcpy(b + RXB_KEPT, was + RXB_KEPT, sizeof *b * RX_NS);
}
void rx_title(int t, int heard, char *out, int cap)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const rad *z = RST[t & (FD_NT - 1)];
    const thrown_t *q = heard && z && z->ready ? top(z) : 0;
    const int thrown = q && q->dice, uni = thrown ? q->uni : k->sblob[RXB_UNI], more = thrown ? q->nudges : k->sblob[RXB_NUDGES] + (q ? q->nudges : 0);
    int n;
    if (k->dname[0] && !thrown) n = snprintf(out, (size_t)cap, "%s", k->dname);
    else if (thrown || uni != RX_PRE[k->preset % RX_NPRE].uni) n = snprintf(out, (size_t)cap, "DICE %d", uni);
    else n = snprintf(out, (size_t)cap, "%s", rx_preset_name(k->preset));
    if (more > 0 && n >= 0 && n < cap)
        snprintf(out + n, (size_t)(cap - n), " +%d", more);
}

/* ------------------------------------------------------------------ the hand's: NUDGE, DICE, UNDO, KEEP and its own history
 * The history is the project side's and only commands write it: by the instrument's id, so it goes where its track goes.
 * In memory alone: no project has it. Another instrument, another project: forgotten. (As BRACKISH's, docs/M0-AUDIT.md 756) */
static void as_is(const fd_track *k, rx_sound *s)       /* what a track's is now */
{
    memset(s, 0, sizeof *s);
    memcpy(s->v, k->synth, sizeof s->v), memcpy(s->blob, k->sblob, sizeof s->blob), s->preset = k->preset, memcpy(s->name, k->dname, sizeof s->name);
}
static int alike(const rx_sound *a, const rx_sound *b)  /* the same sound, whatever it is called. (ON HIT is the player's setting, and no part of it) */
{
    int i;
    for (i = 0; i < RX_NP && (i == RX_ONHIT || a->v[i] == b->v[i]); i++)
        ;
    return i == RX_NP && a->blob[RXB_UNI] == b->blob[RXB_UNI];
}
static void past_sweep(void)                            /* what is no track's any more is forgotten */
{
    int i, t;
    for (i = 0; i < FD_NT; i++) {
        for (t = 0; t < FD_NT && !(PAST[i].id && rx_is(t) && P.t[t].id_src == PAST[i].id); t++)
            ;
        if (t == FD_NT)
            PAST[i].id = 0, PAST[i].n = 0;
    }
}
static int past_of(int t)                               /* the history of track t's, -1: it has none yet */
{
    int i;
    for (i = 0; i < FD_NT && !(P.t[t].id_src && PAST[i].id == P.t[t].id_src); i++)
        ;
    return i < FD_NT ? i : -1;
}
static void past_add(int t)
{
    int h = past_of(t);
    rx_sound now;
    if (h < 0) {
        past_sweep();
        for (h = 0; h < FD_NT - 1 && PAST[h].id; h++)   /* (eight tracks, eight places, and this one has none: one is free) */
            ;
        memset(&PAST[h], 0, sizeof PAST[h]), PAST[h].id = P.t[t].id_src;
    }
    as_is(&P.t[t], &now);
    if (PAST[h].n && !memcmp(&PAST[h].s[PAST[h].n - 1], &now, sizeof now))
        return;
    if (PAST[h].n == RX_NPAST)
        memmove(PAST[h].s, PAST[h].s + 1, sizeof PAST[h].s[0] * (RX_NPAST - 1)), PAST[h].n--;
    PAST[h].s[PAST[h].n++] = now;
}
void rx_keep(int t)
{
    int h;
    if (!rx_is(t))
        return;
    past_add(t), h = past_of(t);
    if (h >= 0)
        memset(PAST[h].at, 0, sizeof PAST[h].at);
}
void rx_turn(int t, int id, float v)
{
    const uint64_t now = d_clock() + 1;
    rad *z = RST[t & (FD_NT - 1)];
    int h, i;
    if (!rx_is(t) || id < 0 || id >= RX_NP || id == RX_ONHIT)
        return;
    if (P.t[t].synth[id] == v) {                        /* turned to where the player had it already: what was thrown over it gives way as to any other */
        for (i = 0; z && z->ready && i < z->nthrown; i++)
            z->thrown[i].v[id] = v;
        return;
    }
    h = past_of(t);
    if (h < 0 || !PAST[h].at[id] || now - PAST[h].at[id] >= (uint64_t)(0.6 * FD_SR))      /* (the same value again within 600 ms is the same turn) */
        past_add(t), h = past_of(t);
    if (h >= 0)
        PAST[h].at[id] = now;
}
static int past_back(int t, rx_sound *to)               /* how many steps back the last other sound is; 0 none */
{
    const int h = past_of(t);
    rx_sound now;
    int i;
    if (h < 0)
        return 0;
    as_is(&P.t[t], &now);
    for (i = PAST[h].n; i > 0 && alike(&PAST[h].s[i - 1], &now); i--)
        ;
    if (i > 0 && to)
        *to = PAST[h].s[i - 1], to->v[RX_ONHIT] = now.v[RX_ONHIT];
    return i > 0 ? PAST[h].n - i + 1 : 0;
}
static int past_steps(int t)                            /* how many UNDOs would do something */
{
    const int h = past_of(t);
    rx_sound now;
    int i, n = 0;
    if (h < 0)
        return 0;
    as_is(&P.t[t], &now);
    for (i = PAST[h].n - 1; i >= 0; i--)
        if (!alike(&PAST[h].s[i], &now))
            now = PAST[h].s[i], n++;
    return n;
}
static void heard_now(int t, rx_sound *to)              /* what is heard: the player's own, and what steps threw over it */
{
    const rad *z = RST[t & (FD_NT - 1)];
    const thrown_t *q = z && z->ready ? top(z) : 0;
    int i;
    as_is(&P.t[t], to);
    if (!q)
        return;
    for (i = 0; i < RX_NP; i++)                         /* (a value no step moved is the player's own to the bit, and not where a modulator has it now) */
        if (q->v[i] != z->v[i] && i != RX_ONHIT)
            to->v[i] = q->v[i];
    if (q->dice)
        to->name[0] = 0, to->blob[RXB_UNI] = (int16_t)q->uni, to->blob[RXB_NUDGES] = 0;
    to->blob[RXB_NUDGES] = (int16_t)(to->blob[RXB_NUDGES] + q->nudges);
}
int rx_change(int t, int act, int b, rx_sound *to)
{
    const rad *z = rx_is(t) ? RST[t] : 0;
    float hit;
    int i, r = 1;
    if (!rx_is(t))
        return -1;
    hit = P.t[t].synth[RX_ONHIT];
    if (act == RXA_UNDO)
        return past_back(t, to) > 0;
    if (act == RXA_RECALL) {
        const int16_t *m = &P.t[t].sblob[RXB_MOM + (b & (RX_NKEPT - 1)) * RX_VMOM];
        if (b < 0 || b >= RX_NKEPT || m[0] <= 0)
            return 0;
        as_is(&P.t[t], to), to->blob[RXB_UNI] = (int16_t)(m[0] - 1), to->blob[RXB_NUDGES] = m[1], to->name[0] = 0;
        for (i = 0; i < RX_NP; i++)
            to->v[i] = within(i, RX_MAX[i] ? (float)m[2 + i] : (float)m[2 + i] / 9999.0f);
        to->v[RX_ONHIT] = hit;
        return b + 1;
    }
    if (act == RXA_DICE)
        as_is(&P.t[t], to);
    else
        heard_now(t, to);
    if (act == RXA_NUDGE)
        r = rx_nudge(to->v, b >= 0 ? b : (int)(rx_hash((int32_t)d_clock(), t, 74) * 1e6)), to->blob[RXB_NUDGES]++;
    if (act == RXA_DICE) {
        r = b > 0 ? b : 1 + (int)(rx_hash((int32_t)d_clock(), t, 73) * (RX_SIDES - 1));
        rx_throw(r, to->v), to->name[0] = 0, to->blob[RXB_UNI] = (int16_t)r, to->blob[RXB_NUDGES] = 0;
    }
    if (act == RXA_KEEP) {
        if (z && z->ready && !z->nheld && !(z->idle && z->on < 0.0005))
            to->v[RX_TUNE] = (float)clamp(z->x.u / NS, 0, 1);
        for (i = 0; b < 0 && i < RX_NKEPT; i++)
            if (P.t[t].sblob[RXB_MOM + i * RX_VMOM] <= 0)
                b = i;
        r = (b < 0 ? RX_NKEPT - 1 : b & (RX_NKEPT - 1)) + 1;
    }
    to->v[RX_ONHIT] = hit;
    return r;
}
void rx_change_to(int t, int act, int b, const rx_sound *to)    /* b: what rx_change gave */
{
    fd_track *k = &P.t[t];
    int h, i;
    if (act == RXA_KEEP) {                              /* on its pad: the sound that plays is as it was */
        int16_t *m = &k->sblob[RXB_MOM + ((b - 1) & (RX_NKEPT - 1)) * RX_VMOM];
        m[0] = (int16_t)(to->blob[RXB_UNI] + 1), m[1] = to->blob[RXB_NUDGES];
        for (i = 0; i < RX_NP; i++)
            m[2 + i] = (int16_t)lroundf(RX_MAX[i] ? to->v[i] : to->v[i] * 9999.0f);
        return;
    }
    if (act == RXA_UNDO) {
        if ((h = past_of(t)) >= 0)
            PAST[h].n -= past_back(t, 0), memset(PAST[h].at, 0, sizeof PAST[h].at);
    } else
        rx_keep(t);
    memcpy(k->synth, to->v, sizeof to->v), memcpy(k->sblob, to->blob, sizeof to->blob), k->preset = to->preset, memcpy(k->dname, to->name, sizeof to->name);
    rx_own(t);
}
float rx_heard(int t, int id)
{
    const rad *z = RST[t & (FD_NT - 1)];
    const float o = P.t[t].synth[id];
    return z && z->ready && z->nthrown && id != RX_ONHIT && z->v[id] == within(id, o) ? top(z)->v[id] : o;
}

/* ------------------------------------------------------------------ what does nothing as things stand, and why: in the rack, the large view and on the Move */
const char *rx_idle(const float *v, int id, const char **why)
{
    static const char *const FULL = "Reception is full";
    const char *w = 0, *l = 0;
    const int full = v[RX_RECEP] >= 0.995f;
    if (id == RX_PACE && v[RX_DRIFT] < 0.02f && v[RX_FADE] < 0.02f) w = "Drift and Fade are off", l = "DRIFT OFF";
    else if (id == RX_FAR && v[RX_BLEED] < 0.02f) w = "Bleed is off", l = "BLEED OFF";
    else if (full && (id == RX_BORROW || (id >= RX_STATIC && id <= RX_GLIDE))) w = FULL, l = "RECEPT 100%";
    else if (id == RX_PULSE && v[RX_STATIC] < 0.02f) w = "Static is off", l = "STATIC OFF";
    else if ((id == RX_RANGE || id == RX_GLIDE) && v[RX_WHISTLE] < 0.02f) w = "Whistle is off", l = "WHISTLE OFF";
    if (why)
        *why = w;
    return l;
}

/* ------------------------------------------------------------------ the picture (badrec.h, RXV_*) */
/* a bar's hits as the picture has them: which of them is heard at sixteenth i, of a station playing by itself (own), or of a tune in another's beat, whose
 * hits are b: the tune's of that half bar dealt out on the beat's (the mockup's pick). -1: it has none. A chord that is only glided to stands under 0: a note of the tune, no hit (809) */
static int seen_note(const float *a, const float *b, int i, int own)
{
    int j, na = 0, nb = 0, n, k = -1, half[8];
    for (j = i & ~7; j < (i | 7) + 1; j++) {
        if (a[j] != 0)
            half[na++] = j;
        nb += b[j] > 0;
    }
    if (!own && na) {
        for (j = i & ~7, n = -1; j <= i; j++)
            n += b[j] > 0;
        n = n < 0 ? 0 : n;
        return half[na <= nb ? n % na : n * na / (nb ? nb : 1)];
    }
    for (j = 0, n = own ? i : i & ~7; j < 16 && k < 0; j++)     /* the last at or before it, round the bar */
        k = a[(n - j) & 15] != 0 ? (n - j) & 15 : -1;
    return k;
}
static float seen_height(const float *a, const float *pitch, int i)
{
    float lo = 999, hi = -1;
    int j;
    for (j = 0; j < 16; j++)
        if (a[j] != 0)
            lo = pitch[j] < lo ? pitch[j] : lo, hi = pitch[j] > hi ? pitch[j] : hi;
    return i < 0 || hi <= lo ? 0.5f : (pitch[i] - lo) / (hi - lo);
}
long rx_bar_of(int t)
{
    const rad *z = RST[t & (FD_NT - 1)];
    const long s = z && z->ready && !(z->idle && z->on < 0.0005) && z->last > 0 ? z->last : 0;
    return s - s % 16;
}
int rx_view(int t, float *o)
{
    static double mem[(offsetof(rad, in) + 7) / 8];
    rad *const N = (rad *)(void *)mem;                  /* (it has made no sound yet, or rests: as its values have it. Its front part only) */
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const rad *z = RST[t & (FD_NT - 1)];
    const thrown_t *q;
    float vel[NS][16] = { { 0 } }, pit[NS][16] = { { 0 } };
    aim_t x;
    long s;
    int i, awake;
    if (!rx_is(t))
        return 0;
    if (!z || !z->ready) {
        memset(N, 0, sizeof mem), N->dial.n = -1, N->track = t + 1, N->beat = N->bits = -1, N->nheld = 0, N->lk = 0, N->off = 0, N->last = -1, N->on = 0, N->idle = 1, N->hand = N->pull = 0, N->way = -1;
        for (i = 0; i < RX_NP; i++)
            N->v[i] = within(i, k->synth[i]);
        N->uni = k->sblob[RXB_UNI], N->step = 15 / (P.bpm > 1 ? (double)P.bpm : 120) * FD_SR, rx_universe(N->uni & (RX_SIDES - 1), &N->dial), stations(N), z = N;
    }
    q = top(z), awake = !(z->idle && z->on < 0.0005);
    if (awake)
        x = z->x, s = z->last < 0 ? 0 : z->last;
    else {                                              /* at rest: where Play would find it */
        if (z != N) {
            memcpy(N, z, offsetof(rad, in)), N->nheld = 0, N->lk = 0, N->pull = N->hand = 0;
            if (N->dial.n != uni_of(z))
                rx_universe(uni_of(z), &N->dial);
            stations(N);
        }
        aim(N, 0, &x), N->c = cell(N, 0, &x), N->x = x, way_of(N), z = N, s = 0, q = top(z);
    }
    memset(o, 0, sizeof(float) * RX_VIEW);
    o[RXV_LAYOUT] = 1, o[RXV_DID] = (float)z->did.n, o[RXV_WHAT] = (float)z->did.k, o[RXV_MOVED] = (float)z->did.moved, o[RXV_THROWN] = q ? (float)(q->dice ? 2 : 1) : 0;
    o[RXV_UNI] = (float)z->dial.n, o[RXV_NUDGES] = q ? (float)(q->nudges + (q->dice ? 0 : k->sblob[RXB_NUDGES])) : k->sblob[RXB_NUDGES], o[RXV_UNDO] = (float)past_steps(t), o[RXV_OWNUNI] = k->sblob[RXB_UNI], o[RXV_OWNNUDGES] = k->sblob[RXB_NUDGES];
    o[RXV_RUN] = (float)awake, o[RXV_U] = (float)x.u, o[RXV_A] = (float)x.a, o[RXV_B] = (float)x.b, o[RXV_PHI] = (float)x.phi, o[RXV_M] = (float)z->c.m, o[RXV_R] = (float)z->c.r, o[RXV_C] = (float)z->c.c, o[RXV_LOST] = (float)z->c.lost, o[RXV_Q] = (float)x.q;
    o[RXV_STEP] = z->playing ? (float)fmod(clock_of(z, z->now) + (double)z->off, 16) : -1, o[RXV_WA0] = (float)z->wa[0], o[RXV_WA1] = (float)z->wa[1], o[RXV_WN0] = (float)z->wn[0], o[RXV_WN1] = (float)z->wn[1], o[RXV_AIR] = z->senv;
    o[RXV_WAY] = (float)(z->way + 1), o[RXV_WHY] = (float)z->why, o[RXV_LOCKED] = z->lk != 0, o[RXV_BEAT] = (float)z->beat, o[RXV_BITS] = (float)z->bits;
    for (i = 0; i < z->nheld; i++)
        o[RXV_HELD] = (float)((int)o[RXV_HELD] | 1 << rx_station(z->held[i]));
    for (i = 0; i < RX_NP; i++)
        o[RXV_VAL + i] = z->lk >> i & 1 ? z->lv[i] : rx_heard(t, i);
    for (i = 0; i < NS; i++) {
        o[RXV_HITS + i] = z->hits[i], o[RXV_ST + i] = (float)rx_station_is(t, i), o[RXV_PLACE + i] = (float)z->dial.place[i], o[RXV_POW + i] = (float)z->dial.pow[i];
        if (o[RXV_ST + i] == RXS_KEPT) {
            memcpy(vel[i], rx_kept_bar(t, i), sizeof vel[i]);
        } else if (o[RXV_ST + i] != RXS_MISSING)
            rx_bar(t, i, vel[i], pit[i]);
    }
    for (i = 0; i < RX_NKEPT; i++) {
        const int16_t *m = &k->sblob[RXB_MOM + i * RX_VMOM];
        o[RXV_KEPT + i] = m[0] > 0 ? 1 + (float)m[2 + RX_TUNE] / 9999.0f : 0;
    }
    for (i = 0; i < 16; i++) {
        const cell_t c = cell(z, s - s % 16 + i, &x);
        float *p = &o[RXV_PLAN + i * 6];
        p[0] = (float)c.m, p[1] = (float)c.r, p[2] = (float)c.c, p[3] = (float)c.lost, p[4] = c.r >= 0 && vel[c.r][i] > 0 ? vel[c.r][i] : 0, p[5] = c.m >= 0 ? seen_height(vel[c.m], pit[c.m], seen_note(vel[c.m], vel[c.r >= 0 ? c.r : c.m], i, c.r == c.m || c.r < 0)) : 0.5f;
    }
    for (i = 0; i < NS; i++)
        o[RXV_NOTE + i] = seen_height(vel[i], pit[i], seen_note(vel[i], vel[i], (int)(s & 15), 1));
    return RX_VIEW;
}
int rx_cells(int uni, const float *v, long s0, int n, char *out)        /* n sixteenths' choices as text, for the check of them (tools/badrectest.c) */
{
    static double mem[(offsetof(rad, in) + 7) / 8];
    rad *const z = (rad *)(void *)mem;
    int i;
    memset(mem, 0, sizeof mem), z->beat = z->bits = -1, memset(z->open, 1, sizeof z->open), memcpy(z->v, v, sizeof z->v), rx_universe(uni, &z->dial);
    for (i = 0; i < n; i++) {
        aim_t x;
        cell_t c;
        aim(z, (double)(s0 + i), &x), c = cell(z, s0 + i, &x);
        out[4 * i] = (char)('0' + c.m), out[4 * i + 1] = (char)('0' + c.r), out[4 * i + 2] = c.c < 0 ? '-' : (char)('0' + c.c), out[4 * i + 3] = (char)('0' + c.lost);
    }
    out[4 * n] = 0;
    return n;
}
