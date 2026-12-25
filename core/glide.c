/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The notes that bend and press as they sound (core/glide.h, docs/M0-AUDIT.md 809). On the sound's thread, but for the
 * commands that let a track's notes go, which hold the lock. Nothing here allocates, and all of it is bounded: sixteen
 * places a track, and one look through a clip's notes for a place whose note is no longer where it was. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "glide.h"

#define EASE 480                /* frames a place takes over what its line would jump by: 11 ms */
#define STAYS (FD_SR * 12)      /* .. and that a bend stays for what rings on after its note, before its place goes to rest */

enum { GO_NOT, GO_SHAPE, GO_KEY };      /* let go; a shaped note; a plain one struck beside its own key (gl_key) */
typedef struct {
    uint8_t on, air, key, pitch, own, out;              /* own, out: where a note in the air goes (on the ground the far end knows) */
    uint8_t wp, def, come, lost;                        /* come: it glided here, so no START; lost: its note is not in the clip any more */
    uint8_t vel, left_told;                             /* how hard it was struck; in the air: z_left has been told */
    int8_t clip;
    int16_t step, ts, at;                               /* at: where its note was in the clip's list */
    uint8_t next, tw, to;
    int64_t tick;
    int32_t len;
    fd_shape s, kept;                                   /* its shape as it plays, and as the clip had it when that was read */
    /* the shape's line made ready, m_sh_bend's own sum with every division done once (a place is asked for it at the end of every stretch): from a semitones
     * over the first i of the note, to b over what is left from o on, up by c; p0 and p1 its pressure and how far that goes */
    struct { float a, i, per_i, b, o, per_o, up, p0, p1; double per; } l;
    float base, b, p;                                   /* base: from its key to its pitch. b, p: as put last */
    float eb, ep;                                       /* what is being eased away, as it was when that began */
    int left, quiet;                                    /* .. and the frames it still has; frames since it was let go */
    uint32_t age;
} place;
static place G[FD_NT][FD_NSEQCH];
uint8_t gl_on[FD_NT], gl_air[FD_NT];
static uint8_t g_row[FD_NT];                            /* some place of the track's is not at rest, or holds a note */
static uint32_t g_age;

void gl_init(void) { memset(G, 0, sizeof G), memset(gl_on, 0, FD_NT), memset(gl_air, 0, FD_NT), memset(g_row, 0, sizeof g_row), g_age = 0; }

/* what a track's places are put to, all of them handed on at once: which of the sixteen, a bit each */
typedef struct { unsigned which; float b[FD_NSEQCH], p[FD_NSEQCH]; } puts;
static void set(puts *u, place *g, int i, float b, float p)
{
    b = b < -48 ? -48 : b > 48 ? 48 : b, p = p < 0 ? 0 : p > 1 ? 1 : p;
    if (b == g->b && p == g->p)                         /* (the level part of a line: it is there) */
        return;
    g->b = u->b[i] = b, g->p = u->p[i] = p, u->which |= 1u << i;
}
static void put(int t, place *g, float b, float p)
{
    puts u;
    g->b = 99, u.which = 0, set(&u, g, (int)(g - G[t]), b, p), g_row[t] = 1;      /* (one just taken has another's still, and says it is at nothing: put, whatever it says) */
    z_seq_put(t, u.which, u.b, u.p);
}
/* a place's note as the clip has it now, its shape read again: it may be turned, moved or taken away while it sounds */
static fd_shape shape_now(int t, place *g)
{
    fd_shape s = g->s;
    if (g->def)
        g->kept = s = P.t[t].defshape;
    else if (!g->lost) {
        const fd_clip *c = &P.t[t].clip[g->clip];
        int i = g->at;
        if (i >= c->nn || c->n[i].step != g->step || c->n[i].pitch != g->wp)
            for (i = 0; i < c->nn && !(c->n[i].step == g->step && c->n[i].pitch == g->wp); i++)
                ;
        if (i < c->nn)
            g->at = (int16_t)i, g->kept = s = m_shape_of(&c->n[i]);
        else
            g->lost = 1;
    }
    if (s.n && !g->next)                                /* (a hit before its last, or switched on since: it goes nowhere, and END is not in use) */
        s.n = 0, s.b = 0;
    return s;
}
/* it is there still, and as it was: asked of every place at the end of every stretch, so a look at the clip's own numbers and no more */
static int as_it_was(int t, const place *g)
{
    const fd_shape *k = &g->kept;
    const fd_note *n;
    if (g->def)
        return !memcmp(&P.t[t].defshape, k, sizeof *k);
    if (g->lost)
        return 1;
    n = &P.t[t].clip[g->clip].n[g->at];
    return g->at < P.t[t].clip[g->clip].nn && n->step == g->step && n->pitch == g->wp && n->sa == k->a && n->sb == k->b && n->si == k->i && n->sn == k->n && n->so == k->o && n->sc == k->c && n->sp == k->p && n->sq == k->q;
}
static float along(const place *g, double now) { return g->len > 0 ? (float)((now - (double)g->tick) / (double)g->len) : 1; }
static float line_b(const place *g, const fd_shape *s, float x)
{
    return g->base + m_sh_bend(s, x, s->n ? (float)(g->to - g->pitch) : (float)s->b / 10.0f, g->come);
}
static void ready(place *g)                             /* .. of the note it holds and its shape as it is now */
{
    float v[NB_N];
    m_sh_read(&g->s, v);
    g->l.a = g->come ? 0 : v[NB_START], g->l.i = v[NB_IN] / 100, g->l.per_i = 1 / g->l.i;
    g->l.b = g->s.n ? (float)(g->to - g->pitch) : v[NB_END], g->l.o = 1 - v[NB_OUT] / 100, g->l.per_o = 100 / v[NB_OUT];
    g->l.up = v[NB_CURVE] / 100, g->l.p0 = v[NB_PRESS0] / 100, g->l.p1 = v[NB_PRESS1] / 100 - g->l.p0;
    g->l.per = g->len > 0 ? 1 / (double)g->len : 0;
}
static float at_b(const place *g, float x)              /* line_b, by what ready made */
{
    float b = g->base;
    if (g->l.a != 0 && x < g->l.i)
        b += g->l.a * (1 - m_sh_curve(x * g->l.per_i, g->l.up));
    if (g->l.b != 0 && x > g->l.o)
        b += g->l.b * m_sh_curve((x - g->l.o) * g->l.per_o, g->l.up);
    return b;
}
/* the line jumps by so much: it is taken up over EASE frames */
static void ease(place *g, float db, float dp)
{
    const float r = (float)g->left / EASE;
    g->eb = g->eb * r + db, g->ep = g->ep * r + dp;
    g->left = fabsf(g->eb) > 1e-4f || fabsf(g->ep) > 1e-4f ? EASE : 0;
}
static float rest_of(const place *g) { return (float)g->left / EASE; }

static void let(int t, place *g)                        /* it holds no note any more. Its bend stays for what still rings */
{
    if (g->on)
        gl_on[t]--, g->quiet = 0, g->age = ++g_age;
    g->on = GO_NOT;
}
static void lose(int t, place *g)                       /* its note ends now */
{
    const int air = g->air, pitch = g->pitch, key = g->key, own = g->own, out = g->out, next = g->next, told = g->left_told;
    if (!g->on)
        return;
    g->air = 0, gl_air[t] -= air != 0;
    let(t, g);
    if (air && !told)
        z_left(t, pitch);
    if (air)
        z_away(t, pitch, key, own, out);
    else if (next)
        z_off(t, pitch, P.t[t].evs & ~(1u << t) & 0xffu);
}
/* the one let go longest ago; with none free, the oldest, whose note ends */
static place *take(int t)
{
    place *g = 0;
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (!G[t][i].on && (!g || G[t][i].age < g->age))
            g = &G[t][i];
    for (i = 0; i < FD_NSEQCH && !(g && !g->on); i++)
        if (G[t][i].on == GO_SHAPE && (!g || G[t][i].age < g->age))
            g = &G[t][i];
    if (!g)
        return 0;
    if (g->on && !g->next)
        q_cut(t, g->pitch);                             /* (its end waits in the queue) */
    lose(t, g);
    memset(g, 0, sizeof *g);
    g->on = GO_SHAPE, g->age = ++g_age, gl_on[t]++;
    return g;
}
static void now_is(place *g, const gl_note *n)          /* the note a place holds, from here */
{
    g->clip = n->clip, g->step = n->step, g->wp = n->wp, g->def = n->own, g->lost = 0, g->pitch = n->pitch;
    g->next = n->next, g->ts = n->ts, g->tw = n->tw, g->to = n->to;
    g->tick = n->tick, g->len = n->next ? (int32_t)(n->land - n->tick) : n->len;
}
int gl_begin(int t, const gl_note *n, int64_t now)
{
    float x;
    place *g = take(t);
    if (!g)
        return 0;
    now_is(g, n), g->key = n->pitch, g->vel = n->vel;
    g->s = shape_now(t, g), ready(g);
    x = along(g, (double)now);
    put(t, g, line_b(g, &g->s, x), m_sh_press(&g->s, x));
    return FD_SEQCH + (int)(g - G[t]);
}
void gl_begun(int t, int ch, const gl_note *n, int far)
{
    place *g = &G[t][(ch - FD_SEQCH) & (FD_NSEQCH - 1)];
    int own, out, key;
    if (ch < FD_SEQCH || !g->on || !n->next || far || m_way_why(&P.t[t], g->key, n->to))
        return;
    if ((key = z_up(t, n->pitch, &own, &out)) >= 0)
        g->air = 1, gl_air[t]++, g->key = (uint8_t)key, g->own = (uint8_t)own, g->out = (uint8_t)out;
}
static int goes_to(const place *g, const gl_note *n) { return g->on == GO_SHAPE && g->next && g->clip == n->clip && g->ts == n->step && g->tw == n->wp; }
void gl_again(int t, const gl_note *n)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++) {
        place *g = &G[t][i];
        if (g->on == GO_SHAPE && g->air && !g->left_told && g->clip == n->clip && g->ts == n->step) {
            z_left(t, g->pitch), g->left_told = 1;      /* (its landing's step has begun: every one of the chord leaves before the first lands, or one that comes to where another was would end with it) */
            if (g->own && !d_held(t, g->key))           /* .. and one that has died away ends before the first is struck: an instrument with one envelope strikes that only when no key is down */
                lose(t, g);
        }
        if (g->on == GO_SHAPE && g->next && !goes_to(g, n) && ((g->clip == n->clip && g->step == n->step && g->wp == n->wp) || (!g->air && g->pitch == n->pitch)))
            lose(t, g);
    }
}
int gl_due(int t, int clip, int step)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (G[t][i].on && G[t][i].air && G[t][i].clip == clip && G[t][i].ts == step)
            return 1;
    return 0;
}
int gl_from(int t, int clip, int step)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (G[t][i].on == GO_SHAPE && G[t][i].next && G[t][i].clip == clip && G[t][i].step == step)
            return 1;
    return 0;
}
void gl_lose(int t, const gl_note *n)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (goes_to(&G[t][i], n))
            lose(t, &G[t][i]);
}
int gl_comes(int t, const gl_note *n)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (goes_to(&G[t][i], n) && G[t][i].air && llabs(G[t][i].tick + G[t][i].len - n->tick) < FD_STEP / 4)
            return G[t][i].key;
    return -1;
}
void gl_drop(int t, int (*stays)(int t, int pitch, int64_t end))
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (G[t][i].on == GO_SHAPE && G[t][i].next && !(stays && stays(t, G[t][i].pitch, G[t][i].tick + G[t][i].len)))
            lose(t, &G[t][i]);
}
int gl_land(int t, const gl_note *n, int own, unsigned fars, int out)
{
    place *g = 0;
    int i;
    for (i = 0; i < FD_NSEQCH; i++) {                   /* of two that come to one note, the one with the shorter way goes on */
        place *q = &G[t][i];
        if (!goes_to(q, n) || !q->air)
            continue;
        q->s = shape_now(t, q);
        if (!fars && !q->lost && q->s.n && q->own == (own != 0) && q->out == (out != 0) && !m_way_why(&P.t[t], q->key, n->pitch) && (!own || d_held(t, q->key))
            && (!g || abs(q->to - q->pitch) < abs(g->to - g->pitch)))
            g = q;
    }
    for (i = 0; i < FD_NSEQCH; i++)
        if (goes_to(&G[t][i], n) && &G[t][i] != g)
            lose(t, &G[t][i]);
    if (!g)
        return 0;
    {                                                   /* where its line is as it lands: the end of its way, unless it lands early */
        const float x = along(g, (double)n->tick), b = line_b(g, &g->s, x), p = m_sh_press(&g->s, x);
        now_is(g, n), g->come = 1, g->base = (float)(n->pitch - g->key);
        g->s = shape_now(t, g), ready(g);
        ease(g, b - line_b(g, &g->s, 0), p - m_sh_press(&g->s, 0));
    }
    z_down(t, n, g->key, g->own, g->out, g->vel), g->left_told = 0;
    if (n->next && !m_way_why(&P.t[t], g->key, n->to)) {         /* .. and on, at once */
        int o, u;
        if (z_up(t, n->pitch, &o, &u) >= 0)
            return 1;
    }
    g->air = 0, gl_air[t]--;
    return 1;
}
void gl_end(int t, int pitch, int whole)
{
    place *g = 0;
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (G[t][i].on == GO_SHAPE && !G[t][i].next && G[t][i].pitch == pitch && (!g || G[t][i].age < g->age))
            g = &G[t][i];
    if (!g)
        return;
    g->s = shape_now(t, g);
    if (whole)
        put(t, g, line_b(g, &g->s, 1) + g->eb * rest_of(g), m_sh_press(&g->s, 1) + g->ep * rest_of(g));
    let(t, g);
}
void gl_run(int64_t to, double now, int frames)
{
    int t, i;
    for (t = 0; t < FD_NT; t++) {
        int any = 0;
        puts u;
        if (!g_row[t])
            continue;
        u.which = 0;
        for (i = 0; i < FD_NSEQCH; i++) {
            place *g = &G[t][i];
            const float e0 = g->left ? rest_of(g) : 0;
            g->left = g->left > frames ? g->left - frames : 0;
            if (g->on == GO_SHAPE) {
                float x = g->len > 0 ? (float)((now - (double)g->tick) * g->l.per) : 1;
                x = x < 0 ? 0 : x > 1 ? 1 : x;
                if (!as_it_was(t, g)) {                 /* turned while it sounds: on by the new one, from where it is */
                    const fd_shape s = shape_now(t, g);
                    ease(g, line_b(g, &g->s, x) - line_b(g, &s, x), m_sh_press(&g->s, x) - m_sh_press(&s, x));
                    g->s = s, ready(g);
                }
                if (g->left)
                    set(&u, g, i, at_b(g, x) + g->eb * rest_of(g), g->l.p0 + g->l.p1 * x + g->ep * rest_of(g));
                else
                    set(&u, g, i, at_b(g, x), g->l.p0 + g->l.p1 * x);
                if (g->next && g->tick + g->len < to && !q_comes(t, g->clip, g->ts, g->tw))
                    lose(t, g);                         /* nobody came: it ends where it would have landed */
            } else if (g->on == GO_NOT) {
                if (e0 > 0)
                    set(&u, g, i, g->b - g->eb * (e0 - rest_of(g)), g->p - g->ep * (e0 - rest_of(g)));
                g->quiet += g->quiet < STAYS ? frames : 0;
                if (g->quiet >= STAYS && (g->b != 0 || g->p != 0) && d_meter(t) < 0.0005f)
                    g->left = 0, set(&u, g, i, 0, 0);
            }
            any |= g->on || g->b != 0 || g->p != 0;
        }
        if (u.which)
            z_seq_put(t, u.which, u.b, u.p);
        g_row[t] = (uint8_t)any;
    }
}
void gl_cut(int t)
{
    int i;
    for (i = 0; i < FD_NSEQCH && gl_on[t]; i++)
        if (G[t][i].on == GO_SHAPE && G[t][i].next)
            lose(t, &G[t][i]);                          /* (any other goes as its note does: that one's end is on its way, or it is a hand's, struck beside its key) */
}
void gl_rest(int t)
{
    int i;
    gl_cut(t);
    for (i = 0; i < FD_NSEQCH && gl_on[t]; i++)         /* (no note of the track sounds any more: core/midifx.c) */
        if (G[t][i].on)
            let(t, &G[t][i]);
    for (i = 0; i < FD_NSEQCH && g_row[t]; i++)
        G[t][i].left = 0, z_seq_rest(t, FD_SEQCH + i);
}

/* ------------------------------------------------------------------ keys. A note that glided away still holds the key it was
 * struck at, and an instrument ends a note by its key. So a note of that pitch is struck beside it, on the nearest key
 * nobody holds, and its place bends it back. ZONES may have another sound there: only a key all the same zones answer */
static int same_zones(const fd_track *k, int a, int b)
{
    int i;
    for (i = 0; i < k->nzone && k->engine == EN_ZONES; i++)
        if ((a >= (int)k->zone[i][ZF_LO] && a <= (int)k->zone[i][ZF_HI]) != (b >= (int)k->zone[i][ZF_LO] && b <= (int)k->zone[i][ZF_HI]))
            return 0;
    return 1;
}
static int busy(int t, int key, int but)
{
    int i;
    for (i = 0; i < FD_NSEQCH; i++)
        if (G[t][i].on && G[t][i].air && G[t][i].key == key)
            return 1;
    return z_taken(t, key, but);
}
int gl_key(int t, int pitch, int *ch)
{
    place *g;
    int d, k = -1;
    if (!busy(t, pitch, pitch) || (*ch > 0 && *ch < FD_SEQCH))
        return pitch;
    for (d = 1; d <= 24 && k < 0; d++) {
        if (pitch + d < 128 && !busy(t, pitch + d, pitch) && same_zones(&P.t[t], pitch, pitch + d))
            k = pitch + d;
        else if (pitch - d >= 0 && !busy(t, pitch - d, pitch) && same_zones(&P.t[t], pitch, pitch - d))
            k = pitch - d;
    }
    if (k < 0)
        return pitch;
    if (*ch)
        g = &G[t][*ch - FD_SEQCH];
    else {
        if (!(g = take(t)))
            return pitch;
        g->on = GO_KEY, g->pitch = (uint8_t)pitch, *ch = FD_SEQCH + (int)(g - G[t]);
    }
    g->key = (uint8_t)k, g->base += (float)(pitch - k);
    put(t, g, g->b + (float)(pitch - k), g->p);
    return k;
}
void gl_unkey(int t, int ch)
{
    if (ch >= FD_SEQCH && ch < FD_NEACH && G[t][ch - FD_SEQCH].on == GO_KEY)
        let(t, &G[t][ch - FD_SEQCH]);
}
float gl_top(int t)
{
    float top = 0;
    int i;
    for (i = 0; i < FD_NSEQCH && gl_air[t]; i++)
        if (G[t][i].on && G[t][i].air && G[t][i].p > top)
            top = G[t][i].p;
    return top;
}
void gl_said(int t, uint8_t keys[16])
{
    uint8_t was[16];
    int p, i, pass;
    if (t < 0 || t >= FD_NT || !g_row[t])
        return;
    memcpy(was, keys, sizeof was);
#define MOVE(k, p) (pass ? (void)(was[(k) >> 3] >> ((k) & 7) & 1 ? keys[(p) >> 3] |= (uint8_t)(1u << ((p) & 7)) : 0) : (void)(keys[(k) >> 3] &= (uint8_t)~(1u << ((k) & 7))))
    for (pass = 0; pass < 2; pass++) {                  /* every key a note has left goes dark, then where each is now is lit */
        for (p = 0; p < 128; p++) {
            const int k = z_key(t, p);
            if (k >= 0 && k != p)
                MOVE(k, p);
        }
        for (i = 0; i < FD_NSEQCH; i++)
            if (G[t][i].on && G[t][i].air)
                MOVE(G[t][i].key, G[t][i].pitch);
    }
#undef MOVE
}
/* what sounds now, for a picture (core.h) */
int q_shapes(int t, fd_shnow out[FD_NSEQCH])
{
    int i, n = 0;
    for (i = 0; i < FD_NSEQCH && t >= 0 && t < FD_NT && gl_on[t]; i++) {
        const place *g = &G[t][i];
        fd_shnow *o = &out[n];
        float x;
        if (g->on != GO_SHAPE)
            continue;
        x = along(g, (double)Q.tick + Q.frac);
        o->clip = g->clip, o->step = g->step, o->pitch = g->wp, o->now = g->pitch, o->to = g->next && g->s.n ? g->to : 255, o->tstep = g->next ? g->ts : -1;
        o->x = x < 0 ? 0 : x > 1 ? 1 : x, o->bend = g->b - g->base, o->press = g->p, o->come = g->come, o->place = (uint8_t)i;
        n++;
    }
    return n;
}
