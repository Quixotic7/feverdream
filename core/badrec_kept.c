/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION's kept sounds (docs/M0-AUDIT.md 808): a station may play a sound of its own instead of a track: a sample, the last
 * bars that were heard (GRAB) or a scene. They lie in the first eight of the track's sound places, station n's in place n.
 *
 * Where each one is struck is found in the sound itself, as an audio track's hits are (badrec_notes.c, rx_level), once, when it
 * comes. That takes milliseconds, so it is never done where the sound is made: the sound's thread asks (ASK, between two counts of
 * ASKSEQ), rx_serve finds them on a thread that may take the time and leaves them in NEW, and the sound's thread takes them. Where
 * one thread does everything, rx_settle does it at once. As WAVES makes its tables (waves.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "badrec.h"

#define NS RX_NS
#define WIN 32                  /* the sound is looked at in stretches of 32 frames, as a track's is */

int d_trash_hold(void);
void d_trash_release(void);

typedef struct { const float *d, *r; int n, code; float rate; } ask_t;
static rx_kept *KEPT[FD_NT][NS];                        /* what the sound's thread reads, and what it asked for last */
static ask_t ASKED[FD_NT][NS];
static ask_t ASK[FD_NT][NS];                            /* between the threads */
static uint32_t ASKSEQ[FD_NT][NS];
static rx_kept *NEW[FD_NT][NS];

static int same(const ask_t *a, const ask_t *b) { return a->d == b->d && a->r == b->r && a->n == b->n && a->code == b->code && a->rate == b->rate; }
/* ------------------------------------------------------------------ how long it is: one number of the project's
 * 1 to 128: so many sixteenths, the whole of the sound. Past that it was longer than eight bars at the tempo it was kept at: that
 * tempo, in tenths of a beat, and 128; its first eight bars are played */
int rx_kept_code(int frames, float rate, float bpm)
{
    const double six = (double)frames / (15 / (double)bpm * (double)rate);
    return six >= RX_MAXSTEPS + 0.5 ? RX_MAXSTEPS + (int)lround((double)bpm * 10) : six < 1.5 ? 1 : (int)lround(six);
}
int rx_kept_is(int code) { return code > 0 && (code <= RX_MAXSTEPS || (code >= RX_MAXSTEPS + 200 && code <= RX_MAXSTEPS + 3000)); }
int rx_kept_len(int t, int k)
{
    const int c = t >= 0 && t < FD_NT && k >= 0 && k < NS && rx_is(t) ? P.t[t].sblob[RXB_KEPT + k] : 0;
    return c <= 0 ? 0 : c > RX_MAXSTEPS ? RX_MAXSTEPS : c;
}
int rx_scene_bars(int t, int scene)                     /* how long a scene is, in bars: its longest clip, to the bar line after it, eight at most. 0: no clip in it but track t's own */
{
    int64_t most = 0;
    int i;
    for (i = 0; scene >= 0 && scene < FD_NC && i < FD_NT; i++) {
        const fd_clip *c = &P.t[i].clip[scene];
        const int64_t n = i == t || !c->used || m_clip_empty(c) ? 0 : (int64_t)c->len * q_step_ticks(c, 0);
        most = n > most ? n : most;
    }
    most = (most + FD_BAR - FD_BAR / 100) / FD_BAR;
    return most > RX_MAXSTEPS / 16 ? RX_MAXSTEPS / 16 : (int)most;
}
int rx_any_kept(int t)
{
    int k, n = 0;
    for (k = 0; k < NS; k++)
        n += rx_kept_len(t, k) > 0;
    return n;
}
int rx_kept_gone(int t, int k)                          /* its sound is not there: the station is a gap, and never something else instead */
{
    return d_slot_missing(t, k) || !d_sample_data(t, k) || d_sample_frames(t, k) < 2 * WIN || !strncmp(P.t[t].slot[k].path, "builtin:16", 11);
}

/* ------------------------------------------------------------------ the hits */
static float peak(const rx_kept *K, int at)             /* the loudest of 32 frames */
{
    float pk = 0;
    int i;
    for (i = at; i < at + WIN; i++) {
        const float a = fabsf(K->d[i]), b = K->r ? fabsf(K->r[i]) : 0, c = a > b ? a : b;
        pk = c > pk ? c : pk;
    }
    return pk;
}
static int arrived(const rx_kept *K, int from, int to)  /* a slow note is dealt from where its sound has arrived, or a short beat would have only its beginning */
{
    const int w = (int)(K->rate * 0.01f), most = from + (int)(0.45f * K->rate) < to ? from + (int)(0.45f * K->rate) : to;
    float top = 0, e[46];
    int n = 0, i, j;
    for (i = from; i + w <= most && n < 46; i += w) {
        float q = 0;
        for (j = i; j < i + w; j += 4)
            q += K->d[j] * K->d[j] + (K->r ? K->r[j] * K->r[j] : K->d[j] * K->d[j]);
        e[n++] = sqrtf(q), top = e[n - 1] > top ? e[n - 1] : top;
    }
    for (i = 0; i < n && e[i] <= top * 0.5f; i++)
        ;
    return i > 2 && i < n ? i * w : 0;
}
static rx_kept *find(const ask_t *a, int ok(const ask_t *, void *), void *o)
{
    rx_kept *K = malloc(sizeof *K);
    float *env;
    double ms = 0;
    int i, j, nw, nm = 0, last = -(1 << 30);
    if (!K)
        return 0;
    memset(K, 0, sizeof *K);
    K->d = a->d, K->r = a->r, K->n = a->n, K->code = a->code, K->rate = a->rate, K->len = a->code > RX_MAXSTEPS ? RX_MAXSTEPS : a->code;
    K->use = a->code > RX_MAXSTEPS ? (int)(RX_MAXSTEPS * 150 / (double)(a->code - RX_MAXSTEPS) * (double)a->rate) : a->n;
    K->use = K->use > K->n || K->use < 2 * WIN ? K->n : K->use, K->per = (double)K->use / K->len, nw = K->use / WIN;
    if (!(env = malloc(sizeof *env * (size_t)nw))) {
        free(K);
        return 0;
    }
    for (i = 0; i < nw; i++) {
        const float pk = peak(K, i * WIN), was = i ? env[i - 1] * 0.976f : 0;       /* (9 dB in 32 ms: a low note's own waves are no hits) */
        float e = 0;
        env[i] = pk > was ? pk : was;
        for (j = i * WIN; j < (i + 1) * WIN; j++)
            e += K->d[j] * K->d[j] + (K->r ? K->r[j] * K->r[j] : K->d[j] * K->d[j]);
        if (e / (2 * WIN) > 1e-5f)
            ms += (double)(e / (2 * WIN)), nm++;
        if (!(i & 1023) && !ok(a, o)) {                 /* (the place holds another sound by now) */
            free(env), free(K);
            return 0;
        }
    }
    K->mg = nm ? (float)sqrt(0.0092 / (ms / nm)) : 1, K->mg = K->mg < 0.25f ? 0.25f : K->mg > 4 ? 4 : K->mg;      /* (as loud as every station: badrec.c, EVEN) */
    for (i = 0; i < nw && K->nh < RX_NKHIT; i++) {      /* a rise of 6 dB or more within 10 ms, at most one a thirty-second */
        const float old = i >= 14 && env[i - 14] > 0.004f ? env[i - 14] : 0.004f;
        rx_khit *h = &K->h[K->nh];
        float top = env[i];
        if (env[i] < 2 * old || i * WIN - last < K->per / 2)
            continue;
        for (j = i; j < nw && j < i + 14; j++)
            top = env[j] > top ? env[j] : top;
        last = h->frame = i * WIN, h->at = h->frame / K->per, h->v = log2f(top / old) / 4, h->v = h->v < 0.3f ? 0.3f : h->v > 1 ? 1 : h->v;
        K->nh++;
    }
    for (i = 0; i < K->nh; i++) {
        rx_khit *h = &K->h[i];
        const int end = i + 1 < K->nh ? K->h[i + 1].frame : K->use, w0 = h->frame / WIN, w1 = end / WIN < nw ? end / WIN : nw;
        float top = 0;
        h->gap = (float)((i + 1 < K->nh ? K->h[i + 1].at : K->len + K->h[0].at) - h->at);
        for (j = w0; j < w1; j++)
            top = env[j] > top ? env[j] : top;
        for (j = w1; j > w0 + 1 && env[j - 1] < top / 8; j--)     /* it lasts until it is 18 dB down */
            ;
        h->len = (float)((j - w0) * WIN / K->per), h->skip = arrived(K, h->frame, end);
    }
    free(env);
    return K;
}

/* ------------------------------------------------------------------ asked for, found and taken */
/* ASK is written and read piece by piece, each piece whole: what is read while it is written is thrown away (its count has moved), but may be read */
static void ask_copy(ask_t *to, const ask_t *a)
{
#define PIECE(m) do { __typeof__(a->m) x; __atomic_load(&a->m, &x, __ATOMIC_RELAXED), __atomic_store(&to->m, &x, __ATOMIC_RELAXED); } while (0)
    PIECE(d); PIECE(r); PIECE(n); PIECE(code); PIECE(rate);
#undef PIECE
}
static void wanted(int t, int k, ask_t *a)              /* what station k is to play: nothing, or the sound in its place */
{
    memset(a, 0, sizeof *a);
    if (rx_kept_len(t, k) && !rx_kept_gone(t, k))
        a->d = d_sample_data(t, k), a->r = d_sample_right(t, k), a->n = d_sample_frames(t, k), a->code = P.t[t].sblob[RXB_KEPT + k], a->rate = d_sample_rate(t, k) > 0 ? d_sample_rate(t, k) : FD_SR;
}
void rx_kept_look(int t, int k)                         /* the sound's thread: is what was found still of the sound in the place? */
{
    ask_t now;
    rx_kept *got;
    wanted(t, k, &now);
    if (!same(&now, &ASKED[t][k])) {
        const uint32_t seq = ASKSEQ[t][k];
        __atomic_store_n(&ASKSEQ[t][k], seq + 1, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        ask_copy(&ASK[t][k], &now);
        __atomic_store_n(&ASKSEQ[t][k], seq + 2, __ATOMIC_RELEASE);
        ASKED[t][k] = now;
        if (KEPT[t][k])
            d_trash(KEPT[t][k]), KEPT[t][k] = 0;
    }
    if (!__atomic_load_n(&NEW[t][k], __ATOMIC_ACQUIRE) || !(got = __atomic_exchange_n(&NEW[t][k], (rx_kept *)0, __ATOMIC_ACQ_REL)))
        return;
    {
        const ask_t of = { got->d, got->r, got->n, got->code, got->rate };
        if (!same(&of, &now)) {
            d_trash(got);
            return;
        }
    }
    if (KEPT[t][k])
        d_trash(KEPT[t][k]);
    KEPT[t][k] = got;
}
const rx_kept *rx_kept_of(int t, int k)                 /* 0: there is none, or its hits are not found yet */
{
    const rx_kept *K = KEPT[t & (FD_NT - 1)][k & (NS - 1)];
    return K && rx_kept_len(t, k) && K->d == d_sample_data(t, k) && K->n == d_sample_frames(t, k) && K->code == P.t[t].sblob[RXB_KEPT + k] && !d_slot_missing(t, k) ? K : 0;
}
static int still(const ask_t *a, void *o) { const int *q = o; return d_sample_data(q[0], q[1]) == a->d && d_sample_frames(q[0], q[1]) == a->n && d_sample_right(q[0], q[1]) == a->r; }
static void serve(int all)                              /* one a call, but where one thread does everything */
{
    static uint32_t done[FD_NT][NS];
    int q[2];
    if (!d_trash_hold())                                /* sounds are being freed, or another thread is here: the next time round */
        return;
    for (q[0] = 0; q[0] < FD_NT; q[0]++)
        for (q[1] = 0; q[1] < NS; q[1]++) {
            const uint32_t seq = __atomic_load_n(&ASKSEQ[q[0]][q[1]], __ATOMIC_ACQUIRE);
            ask_t a;
            rx_kept *mk, *old;
            if ((seq & 1u) || seq == done[q[0]][q[1]])
                continue;
            ask_copy(&a, &ASK[q[0]][q[1]]);
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            if (__atomic_load_n(&ASKSEQ[q[0]][q[1]], __ATOMIC_RELAXED) != seq)
                continue;
            if (!a.d) {
                done[q[0]][q[1]] = seq;
                continue;
            }
            if (!still(&a, q) || !(mk = find(&a, still, q)))
                continue;
            done[q[0]][q[1]] = seq;
            if ((old = __atomic_exchange_n(&NEW[q[0]][q[1]], mk, __ATOMIC_ACQ_REL)))
                free(old);
            if (!all) {
                d_trash_release();
                return;
            }
        }
    d_trash_release();
}
void rx_serve(void) { serve(0); }
void rx_settle(void)
{
    int t, k, i, any = 0;
    for (i = 0; i < 2; i++) {
        for (t = 0; t < FD_NT; t++)
            for (k = 0; k < NS; k++)
                if (KEPT[t][k] || ASKED[t][k].d || rx_kept_len(t, k))
                    rx_kept_look(t, k), any = 1;
        if (!any)
            return;
        if (!i)
            serve(1);
    }
}
void rx_kept_drop(int t, int now)                       /* track t's radio is gone. now: the engine begins again, and nothing else runs */
{
    int k;
    for (k = 0; k < NS; k++) {
        if (KEPT[t][k]) {
            if (now) free(KEPT[t][k]); else d_trash(KEPT[t][k]);
        }
        KEPT[t][k] = 0, memset(&ASKED[t][k], 0, sizeof ASKED[t][k]);
        if (now)
            free(__atomic_exchange_n(&NEW[t][k], (rx_kept *)0, __ATOMIC_ACQ_REL));
    }
}

/* ------------------------------------------------------------------ its hits in the song: it goes round and round, as long as it is */
double rx_kept_next(const rx_kept *K, double p, int *i) /* the first hit at or after sixteenth p of the song: when, and which */
{
    const double c = floor(p / K->len), l = p - c * K->len;
    int a = 0, b = K->nh;
    if (!K->nh) {
        *i = -1;
        return 1e18;
    }
    while (a < b) {
        const int m = (a + b) / 2;
        if (K->h[m].at < l) a = m + 1; else b = m;
    }
    *i = a < K->nh ? a : 0;
    return (a < K->nh ? c : c + 1) * K->len + K->h[*i].at;
}
double rx_kept_last(const rx_kept *K, double p, int *i) /* .. the last before it; -1e18: it has none */
{
    double at = rx_kept_next(K, p, i);
    if (*i < 0)
        return -1e18;
    at -= K->h[*i].at;
    if (--*i < 0)
        *i = K->nh - 1, at -= K->len;
    return at + K->h[*i].at;
}
int rx_kept_half(const rx_kept *K, long s, int *which, double *when, int cap)  /* its hits in the half bar that sixteenth s of the song lies in, in their order: how many */
{
    const double from = (double)(s >= 0 ? s / 8 * 8 : -((7 - s) / 8) * 8) - 0.25;      /* (a hit a little before a sixteenth is that sixteenth's) */
    double at;
    int i, n = 0;
    for (at = rx_kept_next(K, from, &i); at < from + 8 && n < cap; n++) {
        which[n] = i, when[n] = at;
        if (++i == K->nh)
            i = 0, at += K->len - K->h[K->nh - 1].at + K->h[0].at;
        else
            at += K->h[i].at - K->h[i - 1].at;
    }
    return n;
}
int rx_kept_which(const rx_kept *K, long s, double at, int *n)  /* which of the hits of the half bar that sixteenth s is in the one at `at` is */
{
    int which[32], i;
    double when[32];
    *n = rx_kept_half(K, s, which, when, 32);
    for (i = 0; i + 1 < *n && when[i + 1] <= at + 1e-6; i++)
        ;
    return i;
}
static float BAR[FD_NT][NS][16];                        /* the bar at hand, for the picture: worked out where the sound is made, which alone may read the hits, and read by whoever draws */
const float *rx_kept_bar(int t, int k) { return BAR[t & (FD_NT - 1)][k & (NS - 1)]; }
void rx_kept_draw(int t, int k, long s)                 /* how hard it is struck at the sixteen sixteenths from s on */
{
    const rx_kept *K = rx_kept_of(t, k);
    float vel[16] = { 0 };
    double at;
    int i;
    if (!K) {
        memset(BAR[t][k], 0, sizeof BAR[t][k]);
        return;
    }
    for (at = rx_kept_next(K, (double)s - 0.25, &i); at < (double)s + 15.75; ) {
        const int q = (int)(at + 0.25 - (double)s);
        if (q >= 0 && q < 16 && K->h[i].v > vel[q])
            vel[q] = K->h[i].v;
        if (++i == K->nh)
            i = 0, at += K->len - K->h[K->nh - 1].at + K->h[0].at;
        else
            at += K->h[i].at - K->h[i - 1].at;
    }
    memcpy(BAR[t][k], vel, sizeof vel);
}
