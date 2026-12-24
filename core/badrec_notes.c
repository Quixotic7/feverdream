/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION between the tracks (docs/M0-AUDIT.md 808): what each station is, its note hits, and NOTES, which plays one
 * track's notes again in another's beat. The sequencer calls it (core/seq.c) and only while a track holds a radio: every
 * note a clip starts comes by here first (rx_takes), every note that reaches an instrument after (rx_struck), and before
 * each stretch's notes the radios make their choices (rx_before).
 *
 * NOTES: while a cell of time has one station's tune in another's beat, and the tune's track is heard only through the
 * radio, that track's own notes are withheld whole and its notes of the half bar are dealt out on the beat's hits. A dealt
 * note is started through the sequencer's queue, with its end, and every way out of NOTES ends the track's first (leave):
 * no note can hang. */
#include <string.h>

#include "core.h"
#include "device.h"
#include "badrec.h"

#define NS RX_NS
#define QUARTER (FD_STEP / 4)   /* notes this near each other are one hit, and a hit this little before a sixteenth is that sixteenth's */
#define HALF (FD_STEP * 8)
#define BAR (FD_STEP * 16)
#define AHEAD (HALF + BAR)      /* how far each station's notes are looked up: the half bar, and a bar more for the gap after its last hit */
#define NLOG 64                 /* notes of a track's clip that are kept as they pass */
#define NPLAN 128
#define NHOLD 12

unsigned rx_all;
void (*rx_tap)(int k, double at, float v, float len, float gap, int pitch);
static unsigned HEARS[FD_NT];
static int64_t g_from = -1, g_now;                      /* where Play began, as last seen; and the stretch at hand's beginning */
static int64_t g_hb, g_bar;                             /* the half bar at hand, and the bar */
static struct { int on, t, quiet, len; int64_t tick; } CUR;     /* the note being started (fire) */
/* a track's notes: what its clip played last; what it would be holding now; the half bar at hand; its last hit; what deals it */
static struct { uint32_t n; rx_note q[NLOG]; } LOG[FD_NT];
static struct { int n; rx_note q[NHOLD]; } HOLD[FD_NT];
typedef struct { int64_t at; int first, n, len; uint8_t vel, pitch; } group;        /* one hit: a chord, or a kit's pads together */
static struct { int ok, clip, n, ng; int64_t hb, t0; rx_note q[NPLAN]; group g[NPLAN]; } PLAN[FD_NT];
static struct { int64_t at, half; float v, len, gap; int on, n, before; unsigned dealt; } LAST[FD_NT];     /* (n: hits this half bar; before: in the last one) */
static struct { int by, r, clip; int64_t t0, last; } D[FD_NT];  /* by: the radio that deals it, and one; 0 none */
static struct { float env, was[16]; int k; int64_t hit, heard; } AIR[FD_NT];       /* each track's sound, for an audio track's hits and for what is alive */
static float BV[FD_NT][16], BP[FD_NT][16];              /* the bar's hits, for the picture */

/* ------------------------------------------------------------------ what each station is */
static unsigned radios(void) { unsigned m = 0; int t; for (t = 0; t < FD_NT; t++) m |= rx_is(t) ? 1u << t : 0; return m; }
/* The tracks a radio may listen to: not itself, no other radio, and none its own sound goes to, by a route, by a track that
 * takes its input from it, or through a radio on a lower track. So no sound can go round */
static unsigned hears(int t)
{
    unsigned h[FD_NT] = { 0 };
    const unsigned all = radios();
    int i, u, k;
    for (i = 0; i <= t; i++) {
        unsigned seen = 1u << i, todo = seen;
        if (!(all >> i & 1))
            continue;
        while (todo) {
            for (u = 0; !(todo >> u & 1); u++)
                ;
            todo &= ~(1u << u);
            {
                unsigned to = P.t[u].outs & 0xffu;
                for (k = 0; k < FD_NT; k++)
                    to |= (P.t[k].afrom == AF_TRACK + u || h[k] >> u & 1) ? 1u << k : 0;
                todo |= to & ~seen, seen |= to;
            }
        }
        h[i] = 0xffu & ~seen & ~all;
    }
    return h[t];
}
unsigned rx_hears(int t) { return HEARS[t & (FD_NT - 1)]; }
static int filled(int k, int c)                         /* clip c of track k's has something in it */
{
    const fd_clip *q = &P.t[k].clip[c];
    return P.t[k].type == TY_AUDIO ? q->au != 0 : P.t[k].seq == SQ_TUMBLE ? q->tn != 0 : q->nn != 0;
}
static int stands_on(int k)                             /* the clip it plays; the clock standing and none chosen: the first it could. -1 none */
{
    int c = Q.tr[k].clip;
    if (!Q.playing && (c < 0 || c >= FD_NCA))
        for (c = 0; c < FD_NCA && !filled(k, c); c++)
            ;
    return c >= 0 && c < FD_NCA ? c : -1;
}
static int alive(int k)                                 /* it has something to play, or has sounded within the last bar */
{
    const int c = P.t[k].type == TY_EMPTY || P.t[k].off & OFF_SEQ ? -1 : stands_on(k);
    if (P.t[k].type == TY_EMPTY)
        return 0;
    if (c >= 0 && filled(k, c))
        return 1;
    return AIR[k].heard > 0 && Q.tick - AIR[k].heard < BAR;
}
int rx_is_to(int t, int k)
{
    return k == t ? RXS_SELF : rx_is(k) ? RXS_RADIO : !(hears(t) >> k & 1) ? RXS_INTO : !q_plays(k) || !alive(k) ? RXS_EMPTY : RXS_LIVE;
}
static int by_itself(const fd_track *k)                 /* one of its MIDI effects plays notes of its own: an arp, a repeat, one from outside */
{
    int s;
    for (s = 0; s < FD_NMFX; s++) {
        const fd_devtype *y = k->mfx[s] != MZ_NONE && !(k->moff >> s & 1) ? r_type_mfx(k->mfx[s]) : 0;
        if (r_miclass(k->mfx[s]) || (y && y->mfx && y->mfx->tick))
            return 1;
    }
    return 0;
}
int rx_why_not(int t, int k)
{
    const fd_track *q = &P.t[k & (FD_NT - 1)];
    const int c = Q.tr[k].clip;
    int u;
    if (q->type == TY_AUDIO)
        return RXW_AUDIO;
    if (d_sounds(k))
        return RXW_HEARD;
    if (!q_shut(k) && ((q->evs & ~(1u << k) & 0xffu) || q->mo))
        return RXW_SENT;
    if (q->off & (OFF_SEQ | OFF_SOUND))
        return RXW_OFF;
    if (q->seq == SQ_TUMBLE || by_itself(q))
        return RXW_PLAYS;
    if (c < 0 || c >= FD_NCA || !q->clip[c].nn)
        return RXW_NOCLIP;
    for (u = 0; u < t; u++) {
        rx_now w;
        if ((rx_all >> u & 1) && rx_now_of(u, &w) && w.way == RXH_NOTES && w.m == k)
            return RXW_TAKEN;
    }
    return RXW_CAN;
}

/* ------------------------------------------------------------------ a station's notes, known ahead */
static void half_now(int64_t at)                        /* the half bar that tick lies in, counted as the song's sixteenths are */
{
    int t;
    long off = 0, s;
    for (t = 0; t < FD_NT; t++)
        if (rx_all >> t & 1) {
            rx_now w;
            if (rx_now_of(t, &w))
                off = w.off;
            break;
        }
    s = (long)((at - g_from + QUARTER) / FD_STEP) + off;
    g_hb = g_from + (int64_t)((s >= 0 ? s / 8 : -((7 - s) / 8)) * 8 - off) * FD_STEP;
    g_bar = g_from + (int64_t)((s >= 0 ? s / 16 : -((15 - s) / 16)) * 16 - off) * FD_STEP;
}
static int half_of(int64_t at) { return at + QUARTER >= g_hb && at + QUARTER < g_hb + HALF; }
static void add(int k, const rx_note *e)                /* into the plan, by when */
{
    int i = PLAN[k].n;
    if (i >= NPLAN)
        return;
    for (; i > 0 && PLAN[k].q[i - 1].tick > e->tick; i--)
        PLAN[k].q[i] = PLAN[k].q[i - 1];
    PLAN[k].q[i] = *e, PLAN[k].n++;
}
static void plan(int k)                                 /* station k's hits from this half bar's beginning on, looked up once in it */
{
    static rx_note far[NPLAN];
    const fd_play *p = &Q.tr[k];
    uint32_t j;
    int i, n;
    if (PLAN[k].ok && PLAN[k].hb == g_hb && PLAN[k].clip == p->clip && PLAN[k].t0 == p->t0)
        return;
    PLAN[k].ok = 1, PLAN[k].hb = g_hb, PLAN[k].clip = p->clip, PLAN[k].t0 = p->t0, PLAN[k].n = PLAN[k].ng = 0;
    for (j = LOG[k].n > NLOG ? LOG[k].n - NLOG : 0; j < LOG[k].n; j++) {        /* what has passed */
        const rx_note *e = &LOG[k].q[j % NLOG];
        if (e->tick + QUARTER >= g_hb && e->clip == p->clip)
            add(k, e);
    }
    n = q_ahead(k, g_hb + AHEAD, far, NPLAN);
    for (i = 0; i < n; i++)
        add(k, &far[i]);
    for (i = 0; i < PLAN[k].n; i++) {
        const rx_note *e = &PLAN[k].q[i];
        group *g = PLAN[k].ng ? &PLAN[k].g[PLAN[k].ng - 1] : 0;
        if (P.t[k].type == TY_KIT && e->pitch >= 36 && !m_pad_heard(&P.t[k], e->pitch - 36))       /* (a pad that is muted strikes nothing) */
            continue;
        if (!g || e->tick - g->at >= QUARTER) {
            g = &PLAN[k].g[PLAN[k].ng++];
            memset(g, 0, sizeof *g), g->at = e->tick, g->first = i;
        }
        g->n = i - g->first + 1, g->vel = e->vel > g->vel ? e->vel : g->vel, g->pitch = e->pitch > g->pitch ? e->pitch : g->pitch, g->len = e->len > g->len ? e->len : g->len;
    }
    for (i = g_hb > g_bar ? 8 : 0; i < 16; i++)
        BV[k][i] = BP[k][i] = 0;
    for (i = 0; i < PLAN[k].ng; i++) {
        const group *g = &PLAN[k].g[i];
        const int64_t s = (g->at - g_bar + QUARTER) / FD_STEP;
        if (g->at + QUARTER >= g_bar && s < 16 && (float)g->vel / 127.0f > BV[k][s])
            BV[k][s] = (float)g->vel / 127.0f, BP[k][s] = g->pitch;
    }
}
static int in_half(int k, int *first)                   /* its hits in the half bar at hand: how many, and which is the first */
{
    int i, n = 0;
    for (i = 0, *first = 0; i < PLAN[k].ng; i++)
        if (half_of(PLAN[k].g[i].at) && !n++)
            *first = i;
    return n;
}
static const group *group_at(int k, int64_t tick)       /* the hit of station k's own that a note at that tick belongs to */
{
    int i;
    for (i = 0; i < PLAN[k].ng; i++)
        if (tick - PLAN[k].g[i].at < QUARTER && PLAN[k].g[i].at - tick < QUARTER)
            return &PLAN[k].g[i];
    return 0;
}
int rx_bar(int k, float *vel, float *pitch)
{
    int i, any = 0;
    k &= FD_NT - 1;
    if (Q.playing && rx_all) {
        memcpy(vel, BV[k], sizeof BV[k]), memcpy(pitch, BP[k], sizeof BP[k]);
        return 1;
    }
    {                                                   /* the clock stands: the first bar of the clip that Play would play */
        const int c = stands_on(k);
        const fd_clip *q = c >= 0 && P.t[k].type != TY_AUDIO && P.t[k].seq != SQ_TUMBLE ? &P.t[k].clip[c] : 0;
        for (i = 0; q && i < q->nn; i++) {
            const int at = q->n[i].step - m_clip_start(q), s = at < 0 || at >= q->len ? 99 : at * q_step_ticks(q, 0) / FD_STEP;
            if (s < 16 && (float)q->n[i].vel / 127.0f > vel[s])
                vel[s] = (float)q->n[i].vel / 127.0f, pitch[s] = q->n[i].pitch, any = 1;
        }
    }
    return any;
}

/* ------------------------------------------------------------------ NOTES */
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
/* a hit of the beat's: one of the tune's notes of this half bar, or a chord, is played at tick `at`, for `l` sixteenths */
static void deal(int k, int r, int64_t at, float v, float l)
{
    const rx_note *q;
    group one;
    const group *g = 0;
    int a0, b0, na, nb, i, j, n;
    if (D[k].last && at - D[k].last < QUARTER)          /* (a chord of the beat's deals once) */
        return;
    plan(k), plan(r);
    na = in_half(k, &a0), nb = in_half(r, &b0), i = LAST[r].half == g_hb ? LAST[r].n - 1 : 0;
    if (nb) {
        for (i = 0; i + 1 < nb && PLAN[r].g[b0 + i + 1].at - at < QUARTER; i++)
            ;
    } else                                              /* a beat that is not looked up (an audio track's, a hand's): as many as the last half bar had */
        nb = LAST[r].before > i + 1 ? LAST[r].before : i + 1;
    i = i < 0 ? 0 : i;
    if (na)
        g = &PLAN[k].g[a0 + (na <= nb ? i % na : i * na / nb)], q = &PLAN[k].q[g->first], n = g->n;
    else {                                              /* the tune rests in this half bar: the last note it played */
        static rx_note was[NHOLD];
        uint32_t e = LOG[k].n;
        for (n = 0; e > 0 && LOG[k].n - e < NLOG && n < NHOLD; e--) {
            const rx_note *w = &LOG[k].q[(e - 1) % NLOG];
            if (w->clip != Q.tr[k].clip || w->tick + QUARTER >= g_hb)
                continue;
            if (n && was[0].tick - w->tick >= QUARTER)
                break;
            was[n++] = *w;
        }
        memset(&one, 0, sizeof one), q = was;
    }
    if (!n)
        return;
    D[k].last = at;
    q_let_go(k);
    for (j = 0; j < n; j++) {
        const float vel = (float)q[j].vel * (0.5f + 0.5f * v) * (1 + 0.6f * clampf(1 - l, 0, 1));
        const int len = (int)(l * 0.96f * FD_STEP);
        q_deal(k, at, q[j].clip, q[j].step, q[j].pitch, (int)clampf(vel + 0.5f, 1, 127), len < 12 ? 12 : len);
    }
}
static float length_of(int by, float own, float gap)    /* LENGTH, as OPEN has it (badrec.c, strike) */
{
    rx_now w;
    float len;
    if (!rx_now_of(by, &w))
        return own;
    len = w.length, own = own < gap ? own : gap;
    return len < 0.5f ? (own > 0.35f ? own : 0.35f) * (0.25f + 1.5f * len) : own + (gap - own) * (len * 2 - 1);
}
static void leave(int k, int again)                     /* its dealt notes end now. again: what its clip would be holding is struck again, if a sixteenth or more of it is left */
{
    int i;
    q_let_go(k);
    D[k].by = 0, D[k].last = 0;
    for (i = 0; again && i < HOLD[k].n; i++) {
        const rx_note *e = &HOLD[k].q[i];
        if (e->tick + e->len - g_now >= FD_STEP)
            q_deal(k, g_now, e->clip, e->step, e->pitch, e->vel, (int)(e->tick + e->len - g_now));
    }
}

/* ------------------------------------------------------------------ hits */
static unsigned near_all(void)                          /* the stations whose hits a radio has a use for: they are looked up */
{
    unsigned m = 0;
    int t;
    for (t = 0; t < FD_NT; t++) {
        rx_now w;
        if ((rx_all >> t & 1) && rx_now_of(t, &w))
            m |= w.near;
    }
    return m;
}
static void hit(int k, int64_t tick, int pitch, float v, float len)
{
    const double at = Q.playing ? (double)(tick - g_from) / FD_STEP : -1;
    const group *g = 0;
    float gap = 16;
    int i;
    AIR[k].heard = Q.tick;
    if (rx_all >> k & 1)
        return;
    if (Q.playing) {
        const int one = LAST[k].on && tick - LAST[k].at < QUARTER && LAST[k].at - tick < QUARTER;      /* (another note of the same hit) */
        if (near_all() >> k & 1) {
            plan(k), g = group_at(k, tick);
            for (i = 0; i < PLAN[k].ng; i++)
                if (PLAN[k].g[i].at - tick >= QUARTER) {
                    gap = (float)(PLAN[k].g[i].at - tick) / FD_STEP;
                    break;
                }
        }
        if (g)
            v = (float)g->vel / 127.0f > v ? (float)g->vel / 127.0f : v, len = (float)g->len / FD_STEP > len ? (float)g->len / FD_STEP : len, pitch = g->pitch > pitch ? g->pitch : pitch;
        if (LAST[k].half != g_hb)
            LAST[k].before = LAST[k].half == g_hb - HALF ? LAST[k].n : 0, LAST[k].n = 0, LAST[k].half = g_hb;
        if (!one)
            LAST[k].n++, LAST[k].at = tick, LAST[k].dealt = 0;
        LAST[k].on = 1, LAST[k].v = v, LAST[k].len = len, LAST[k].gap = gap;
        rx_tell(k, at, v, len, gap, pitch);
        if (rx_tap)
            rx_tap(k, at, v, len, gap, pitch);
        for (i = 0; i < FD_NT; i++)
            if (D[i].by && D[i].r == k && !(LAST[k].dealt >> i & 1) && !rx_early(D[i].by - 1, at))
                LAST[k].dealt |= 1u << i, deal(i, k, tick, v, length_of(D[i].by - 1, len, gap));
    } else
        rx_tell(k, at, v, len, gap, pitch);
}
int rx_takes(int type, int t, int64_t tick, int clip, int step, int pitch, int vel, int len, int slide)
{
    const rx_note e = { tick, len, (int16_t)step, (int8_t)clip, (uint8_t)pitch, (uint8_t)(vel ? vel : 1) };
    int i;
    CUR.on = 1, CUR.t = t, CUR.quiet = type != 1, CUR.len = len, CUR.tick = tick;
    if (type != 1)                                      /* dealt, or struck again: it is played, and is no hit */
        return 0;
    if (clip >= 0 && !(rx_all >> t & 1)) {
        LOG[t].q[LOG[t].n++ % NLOG] = e;
        for (i = 0; i < HOLD[t].n; i++)                 /* what is over goes, and the same note again takes its place */
            if (slide || HOLD[t].q[i].pitch == pitch || HOLD[t].q[i].tick + HOLD[t].q[i].len <= tick)
                HOLD[t].q[i--] = HOLD[t].q[--HOLD[t].n];
        if (HOLD[t].n < NHOLD)
            HOLD[t].q[HOLD[t].n++] = e;
    }
    if (!D[t].by || clip < 0)
        return 0;
    CUR.on = 0;
    if (P.t[t].type != TY_KIT || pitch < 36 || m_pad_heard(&P.t[t], pitch - 36))
        hit(t, tick, pitch, (float)e.vel / 127.0f, (float)len / FD_STEP);
    return 1;
}
void rx_given(void) { CUR.on = 0; }
void rx_struck(int t, int pitch, int vel)
{
    if (CUR.on && CUR.t == t && CUR.quiet)
        return;
    if (P.t[t].type == TY_KIT && pitch >= 36 && !m_pad_heard(&P.t[t], pitch - 36))
        return;
    hit(t, CUR.on ? CUR.tick : Q.tick, pitch, (float)vel / 127.0f, CUR.on ? (float)CUR.len / FD_STEP : 1);
}
/* A track's sound as it leaves its effects (core/dsp.c): what is alive; and an audio track, which has no notes, is struck
 * where its sound rises by 6 dB or more within 10 ms, as hard as it rises, at most once a thirty-second */
void rx_level(int t, const float *l, const float *r, int n)
{
    float pk = 0, old;
    int i;
    for (i = 0; i < n; i++) {
        const float a = l[i] < 0 ? -l[i] : l[i], b = r[i] < 0 ? -r[i] : r[i], c = a > b ? a : b;
        pk = c > pk ? c : pk;
    }
    AIR[t].env = AIR[t].env * 0.976f > pk ? AIR[t].env * 0.976f : pk;    /* (it falls by 9 dB in 32 ms: a low note's own waves are no hits) */
    if (AIR[t].env > 0.003f)
        AIR[t].heard = Q.tick;
    AIR[t].was[AIR[t].k++ & 15] = AIR[t].env;
    if (P.t[t].type != TY_AUDIO)
        return;
    old = AIR[t].was[(AIR[t].k + 1) & 15], old = old > 0.004f ? old : 0.004f;       /* (14 stretches of 32 back) */
    if (AIR[t].env >= 2 * old && Q.tick - AIR[t].hit >= FD_STEP / 2) {
        AIR[t].hit = Q.tick;
        hit(t, Q.tick, 0, clampf(__builtin_log2f(AIR[t].env / old) / 4, 0.3f, 1), 1);
    }
}

/* ------------------------------------------------------------------ before a stretch's notes */
static void anew(void)                                  /* the clock began or stopped: nothing is withheld, and what was told is over */
{
    int t;
    memset(LOG, 0, sizeof LOG), memset(HOLD, 0, sizeof HOLD), memset(LAST, 0, sizeof LAST), memset(D, 0, sizeof D), memset(BV, 0, sizeof BV), memset(BP, 0, sizeof BP);
    for (t = 0; t < FD_NT; t++)
        PLAN[t].ok = 0, AIR[t].heard = AIR[t].hit = 0, AIR[t].env = 0, memset(AIR[t].was, 0, sizeof AIR[t].was);
    CUR.on = 0, g_from = -1;
    rx_epoch();
}
void rx_notes_stop(void) { anew(); }
void rx_look(void)
{
    const unsigned all = radios();
    int t;
    if (!all && !rx_all)
        return;
    g_now = Q.tick;
    for (t = 0; t < FD_NT; t++) {
        HEARS[t] = all >> t & 1 ? hears(t) : 0;
        if (D[t].by && !(all >> (D[t].by - 1) & 1))     /* its radio is gone */
            leave(t, 1);
    }
    if (!rx_all)
        anew();
    rx_all = all;
}
void rx_clock(void)                                      /* the song began, or jumped: before any note of the stretch, a radio's own among them */
{
    if (Q.playing && g_from != Q.tick - q_song_tick())
        anew(), g_from = Q.tick - q_song_tick();
}
void rx_before(int64_t t0, int64_t t1)
{
    int by[FD_NT] = { 0 }, r[FD_NT] = { 0 }, fresh = 0, t, k;
    g_now = t0;
    if (!Q.playing) {
        for (k = 0; k < FD_NT; k++)
            if (D[k].by)
                leave(k, 0);
        return;
    }
    for (t = 0; t < FD_NT; t++) {
        rx_now w;
        if (!(rx_all >> t & 1) || !q_plays(t))
            continue;
        d_rx_brain(t);
        if (!rx_now_of(t, &w))
            continue;
        fresh |= w.fresh;
        if (w.way == RXH_NOTES && !by[w.m])
            by[w.m] = t + 1, r[w.m] = w.r;
    }
    half_now(t1 - 1);
    for (k = 0; k < FD_NT; k++) {
        const fd_play *p = &Q.tr[k];
        const int was = D[k].by, old = D[k].r, moved = was && (D[k].clip != p->clip || D[k].t0 != p->t0);
        if (moved)
            HOLD[k].n = 0;
        if (was && (!by[k] || moved))
            leave(k, !moved && rx_why_not(was - 1, k) == RXW_CAN);
        if (!by[k])
            continue;
        if (!was || moved)                              /* its own notes that sound end here */
            q_let_go(k), D[k].last = 0;
        D[k].by = by[k], D[k].r = r[k], D[k].clip = p->clip, D[k].t0 = p->t0;
        if (LAST[r[k]].on && !(LAST[r[k]].dealt >> k & 1)) {
            const double at = (double)(LAST[r[k]].at - g_from) / FD_STEP;
            const float gone = (float)(t0 - LAST[r[k]].at) / FD_STEP, len = LAST[r[k]].len, gap = LAST[r[k]].gap;
            if (fresh && gone < 0.3f && at + 0.25 >= (double)(long)((double)(t1 - g_from) / FD_STEP))      /* struck a little before the cell it belongs to */
                LAST[r[k]].dealt |= 1u << k, deal(k, r[k], t0, LAST[r[k]].v, length_of(by[k] - 1, len, gap));
            else if (!fresh && (!was || old != r[k]) && gone < len)      /* a hand has moved the needle in the middle: the beat's note that is on is played now */
                LAST[r[k]].dealt |= 1u << k, deal(k, r[k], t0, LAST[r[k]].v, clampf(gap - gone, 0.5f, 16));
        }
    }
    k = (int)((t0 - g_hb) / (t1 > t0 ? t1 - t0 : 1));    /* the others, for the picture: one a stretch */
    if (k >= 0 && k < FD_NT && !(rx_all >> k & 1) && P.t[k].type != TY_AUDIO)
        plan(k);
}
